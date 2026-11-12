#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ALIGN_2M (2ULL * 1024ULL * 1024ULL)
/* Raised from 64 MiB once initrds grew past it; kept well under the
 * kernel module's own MAX_CHUNKS*4MiB ceiling (320 MiB) as a sanity bound,
 * not because this value is itself load-bearing anywhere else. */
#define MAX_FILE_SIZE (256ULL * 1024ULL * 1024ULL)
#define MAX_DTB_SIZE (2ULL * 1024ULL * 1024ULL)
#define IO_BUF_SIZE (64U * 1024U)
#define FDT_MAGIC 0xd00dfeedU
#define FDT_BEGIN_NODE 1U
#define FDT_END_NODE 2U
#define FDT_PROP 3U
#define FDT_NOP 4U
#define FDT_END 9U

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} sha256_ctx_t;

static const uint32_t sha256_k[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

static inline uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32U - n)); }

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0; i < 16; ++i) {
        m[i] = ((uint32_t)data[i * 4] << 24) | ((uint32_t)data[i * 4 + 1] << 16) |
               ((uint32_t)data[i * 4 + 2] << 8) | (uint32_t)data[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(m[i - 15], 7) ^ rotr32(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = rotr32(m[i - 2], 17) ^ rotr32(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + sha256_k[i] + m[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(sha256_ctx_t *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667U; ctx->state[1] = 0xbb67ae85U;
    ctx->state[2] = 0x3c6ef372U; ctx->state[3] = 0xa54ff53aU;
    ctx->state[4] = 0x510e527fU; ctx->state[5] = 0x9b05688cU;
    ctx->state[6] = 0x1f83d9abU; ctx->state[7] = 0x5be0cd19U;
}

static void sha256_update(sha256_ctx_t *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final_hex(sha256_ctx_t *ctx, char out_hex[65]) {
    size_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->data[i++] = 0x80;
        while (i < 56) ctx->data[i++] = 0x00;
    } else {
        ctx->data[i++] = 0x80;
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56);
    }
    ctx->bitlen += ctx->datalen * 8ULL;
    for (int j = 0; j < 8; ++j) {
        ctx->data[63 - j] = (uint8_t)((ctx->bitlen >> (j * 8)) & 0xffU);
    }
    sha256_transform(ctx, ctx->data);
    for (int j = 0; j < 8; ++j) {
        snprintf(out_hex + j * 8, 9, "%08x", ctx->state[j]);
    }
    out_hex[64] = '\0';
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        crc ^= buf[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xedb88320U & (uint32_t)(-(int32_t)(crc & 1U)));
        }
    }
    return crc;
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t read_le64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= ((uint64_t)p[i]) << (i * 8);
    return v;
}

static void write_be64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[7 - i] = (uint8_t)((v >> (i * 8)) & 0xffU);
}

typedef struct {
    char sha256[65];
    uint32_t crc32;
    uint64_t len;
} digest_info_t;

static int digest_file(const char *path, digest_info_t *out, uint8_t *head_out, size_t head_cap, size_t *head_got) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "open %s: %s\n", path, strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > MAX_FILE_SIZE) {
        fprintf(stderr, "invalid regular file %s\n", path);
        close(fd);
        return -1;
    }
    uint8_t *buf = malloc(IO_BUF_SIZE);
    if (!buf) {
        close(fd);
        return -1;
    }
    sha256_ctx_t sctx;
    sha256_init(&sctx);
    uint32_t crc = 0xffffffffU;
    uint64_t total = 0;
    if (head_got) *head_got = 0;
    for (;;) {
        ssize_t n = read(fd, buf, IO_BUF_SIZE);
        if (n < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "read %s: %s\n", path, strerror(errno));
            free(buf);
            close(fd);
            return -1;
        }
        if (n == 0) break;
        if (head_out && head_got && *head_got < head_cap) {
            size_t copy = head_cap - *head_got;
            if ((size_t)n < copy) copy = (size_t)n;
            memcpy(head_out + *head_got, buf, copy);
            *head_got += copy;
        }
        sha256_update(&sctx, buf, (size_t)n);
        crc = crc32_update(crc, buf, (size_t)n);
        total += (uint64_t)n;
    }
    free(buf);
    close(fd);
    if (total != (uint64_t)st.st_size) {
        fprintf(stderr, "size changed while reading %s\n", path);
        return -1;
    }
    sha256_final_hex(&sctx, out->sha256);
    out->crc32 = ~crc;
    out->len = total;
    return 0;
}

static int read_small_file(const char *path, uint8_t **out_buf, size_t *out_len, size_t max_len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "open %s: %s\n", path, strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (size_t)st.st_size > max_len) {
        fprintf(stderr, "invalid file size for %s\n", path);
        close(fd);
        return -1;
    }
    size_t len = (size_t)st.st_size;
    uint8_t *buf = malloc(len);
    if (!buf) {
        close(fd);
        return -1;
    }
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, buf + got, len - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf);
            close(fd);
            return -1;
        }
        if (n == 0) {
            free(buf);
            close(fd);
            return -1;
        }
        got += (size_t)n;
    }
    close(fd);
    *out_buf = buf;
    *out_len = len;
    return 0;
}

static int validate_arm64_image(const char *path, digest_info_t *dig, uint64_t *out_footprint) {
    uint8_t hdr[64];
    size_t got = 0;
    if (digest_file(path, dig, hdr, sizeof(hdr), &got) < 0) return -1;
    if (got < 64) {
        fprintf(stderr, "Image truncated (< 64 bytes)\n");
        return -1;
    }
    if (memcmp(hdr + 56, "ARM\x64", 4) != 0) {
        fprintf(stderr, "Image missing ARM64 magic\n");
        return -1;
    }
    uint64_t text_offset = read_le64(hdr + 8);
    uint64_t image_size = read_le64(hdr + 16);
    if (text_offset != 0) {
        fprintf(stderr, "unexpected non-zero Image text_offset=0x%" PRIx64 "\n", text_offset);
        return -1;
    }
    if (image_size == 0 || image_size < dig->len || image_size > 128ULL * 1024ULL * 1024ULL) {
        fprintf(stderr, "invalid ARM64 image_size=0x%" PRIx64 " (file=0x%" PRIx64 ")\n", image_size, dig->len);
        return -1;
    }
    *out_footprint = image_size;
    return 0;
}

static int validate_initrd(const char *path, digest_info_t *dig) {
    uint8_t hdr[6];
    size_t got = 0;
    if (digest_file(path, dig, hdr, sizeof(hdr), &got) < 0) return -1;
    if (got < 6 || (memcmp(hdr, "070701", 6) != 0 && memcmp(hdr, "070702", 6) != 0 && memcmp(hdr, "070707", 6) != 0)) {
        fprintf(stderr, "initrd is not an uncompressed cpio archive\n");
        return -1;
    }
    return 0;
}

static int validate_and_patch_fdt(uint8_t *fdt, size_t len, bool do_patch,
                                  bool require_initrd, uint64_t initrd_start, uint64_t initrd_end) {
    if (len < 40 || len > MAX_DTB_SIZE) {
        fprintf(stderr, "invalid DTB length %zu\n", len);
        return -1;
    }
    if (read_be32(fdt) != FDT_MAGIC) {
        fprintf(stderr, "invalid DTB magic\n");
        return -1;
    }
    uint32_t totalsize = read_be32(fdt + 4);
    uint32_t off_struct = read_be32(fdt + 8);
    uint32_t off_strings = read_be32(fdt + 12);
    uint32_t off_rsvmap = read_be32(fdt + 16);
    uint32_t version = read_be32(fdt + 20);
    uint32_t last_comp = read_be32(fdt + 24);
    uint32_t size_strings = read_be32(fdt + 32);
    uint32_t size_struct = read_be32(fdt + 36);

    if (totalsize != len || version < 16 || last_comp > 17) {
        fprintf(stderr, "invalid DTB header totalsize/version\n");
        return -1;
    }
    if (off_struct < 40 || off_struct > totalsize || (off_struct & 3U) != 0 || size_struct > totalsize - off_struct) {
        fprintf(stderr, "DTB struct block out of bounds\n");
        return -1;
    }
    if (off_strings < 40 || off_strings > totalsize || size_strings > totalsize - off_strings) {
        fprintf(stderr, "DTB strings block out of bounds\n");
        return -1;
    }
    if (off_rsvmap < 40 || off_rsvmap > totalsize || (off_rsvmap & 7U) != 0) {
        fprintf(stderr, "DTB mem_rsvmap out of bounds\n");
        return -1;
    }
    size_t rsv_pos = off_rsvmap;
    bool rsv_terminated = false;
    while (totalsize - rsv_pos >= 16U) {
        uint64_t raddr = ((uint64_t)read_be32(fdt + rsv_pos) << 32) | read_be32(fdt + rsv_pos + 4);
        uint64_t rsize = ((uint64_t)read_be32(fdt + rsv_pos + 8) << 32) | read_be32(fdt + rsv_pos + 12);
        rsv_pos += 16U;
        if (raddr == 0 && rsize == 0) {
            rsv_terminated = true;
            break;
        }
    }
    if (!rsv_terminated) {
        fprintf(stderr, "unterminated DTB mem_rsvmap\n");
        return -1;
    }

    size_t pos = off_struct;
    size_t struct_end = (size_t)off_struct + (size_t)size_struct;
    int depth = 0, chosen_depth = -1;
    bool saw_end = false, found_start = false, found_end = false;

    while (pos < struct_end) {
        if (struct_end - pos < 4U) {
            fprintf(stderr, "truncated FDT token\n");
            return -1;
        }
        uint32_t tag = read_be32(fdt + pos);
        pos += 4U;
        if (tag == FDT_BEGIN_NODE) {
            const uint8_t *nul = memchr(fdt + pos, '\0', struct_end - pos);
            if (!nul) {
                fprintf(stderr, "unterminated FDT node name\n");
                return -1;
            }
            size_t nlen = (size_t)(nul - (fdt + pos)) + 1U;
            size_t adv = (nlen + 3U) & ~3U;
            if (adv > struct_end - pos) {
                fprintf(stderr, "FDT node name padding out of bounds\n");
                return -1;
            }
            if (depth >= 64) {
                fprintf(stderr, "FDT depth exceeded\n");
                return -1;
            }
            const char *name = (const char *)(fdt + pos);
            pos += adv;
            depth++;
            if (depth == 2 && strcmp(name, "chosen") == 0) {
                chosen_depth = depth;
            }
        } else if (tag == FDT_END_NODE) {
            if (depth <= 0) {
                fprintf(stderr, "unbalanced FDT_END_NODE\n");
                return -1;
            }
            if (chosen_depth == depth) chosen_depth = -1;
            depth--;
        } else if (tag == FDT_PROP) {
            if (struct_end - pos < 8U) {
                fprintf(stderr, "truncated FDT_PROP header\n");
                return -1;
            }
            uint32_t plen = read_be32(fdt + pos);
            uint32_t noff = read_be32(fdt + pos + 4);
            pos += 8U;
            if (noff >= size_strings) {
                fprintf(stderr, "FDT_PROP nameoff out of bounds\n");
                return -1;
            }
            const char *pname = (const char *)(fdt + off_strings + noff);
            if (!memchr(pname, '\0', size_strings - noff)) {
                fprintf(stderr, "unterminated FDT property name\n");
                return -1;
            }
            if (plen > struct_end - pos) {
                fprintf(stderr, "FDT_PROP payload out of bounds\n");
                return -1;
            }
            size_t adv = ((size_t)plen + 3U) & ~3U;
            if (adv < (size_t)plen || adv > struct_end - pos) {
                fprintf(stderr, "FDT_PROP aligned payload out of bounds\n");
                return -1;
            }
            if (chosen_depth > 0 &&
                (strcmp(pname, "linux,initrd-start") == 0 || strcmp(pname, "linux,initrd-end") == 0)) {
                if (plen != 8U) {
                    fprintf(stderr, "%s must be 8 bytes (got %u)\n", pname, plen);
                    return -1;
                }
                if (strcmp(pname, "linux,initrd-start") == 0) {
                    found_start = true;
                    if (do_patch) write_be64(fdt + pos, initrd_start);
                } else {
                    found_end = true;
                    if (do_patch) write_be64(fdt + pos, initrd_end);
                }
            }
            pos += adv;
        } else if (tag == FDT_NOP) {
            continue;
        } else if (tag == FDT_END) {
            if (depth != 0) {
                fprintf(stderr, "FDT_END with non-zero node depth\n");
                return -1;
            }
            saw_end = true;
            break;
        } else {
            fprintf(stderr, "unknown FDT tag 0x%x\n", tag);
            return -1;
        }
    }
    if (!saw_end) {
        fprintf(stderr, "missing FDT_END\n");
        return -1;
    }
    if (require_initrd && (!found_start || !found_end)) {
        fprintf(stderr, "missing /chosen linux,initrd-start or linux,initrd-end\n");
        return -1;
    }
    return 0;
}

typedef struct {
    bool present;
    char board[128];
    bool has_image;
    uint64_t image_len;
    char image_sha256[65];
    bool has_initrd;
    uint64_t initrd_len;
    char initrd_sha256[65];
    bool has_dtb;
    uint64_t dtb_len;
    char dtb_sha256[65];
} manifest_t;

static int load_manifest(const char *path, manifest_t *m) {
    memset(m, 0, sizeof(*m));
    m->present = true;
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "open manifest %s: %s\n", path, strerror(errno));
        return -1;
    }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
        if (l == 0 || line[0] == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) {
            fprintf(stderr, "malformed manifest line\n");
            fclose(f);
            return -1;
        }
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        if (strcmp(k, "board") == 0) {
            if (strlen(v) == 0 || strlen(v) >= sizeof(m->board)) { fclose(f); return -1; }
            strcpy(m->board, v);
        } else if (strcmp(k, "image_len") == 0) {
            char *end = NULL;
            m->image_len = strtoull(v, &end, 10);
            if (!*v || *end) { fclose(f); return -1; }
            m->has_image = true;
        } else if (strcmp(k, "image_sha256") == 0) {
            if (strlen(v) != 64) { fclose(f); return -1; }
            strcpy(m->image_sha256, v);
        } else if (strcmp(k, "initrd_len") == 0) {
            char *end = NULL;
            m->initrd_len = strtoull(v, &end, 10);
            if (!*v || *end) { fclose(f); return -1; }
            m->has_initrd = true;
        } else if (strcmp(k, "initrd_sha256") == 0) {
            if (strlen(v) != 64) { fclose(f); return -1; }
            strcpy(m->initrd_sha256, v);
        } else if (strcmp(k, "dtb_len") == 0) {
            char *end = NULL;
            m->dtb_len = strtoull(v, &end, 10);
            if (!*v || *end) { fclose(f); return -1; }
            m->has_dtb = true;
        } else if (strcmp(k, "dtb_sha256") == 0) {
            if (strlen(v) != 64) { fclose(f); return -1; }
            strcpy(m->dtb_sha256, v);
        } else {
            fprintf(stderr, "unknown manifest key %s\n", k);
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    if (!m->board[0] || !m->has_image || !m->image_sha256[0] || !m->has_dtb || !m->dtb_sha256[0]) {
        fprintf(stderr, "manifest missing required fields\n");
        return -1;
    }
    return 0;
}

static int check_board_release(const char *path, const char *expected_substr) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "open board release %s: %s\n", path, strerror(errno));
        return -1;
    }
    char buf[1024];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    if (!strstr(buf, expected_substr)) {
        fprintf(stderr, "board release %s does not match %s\n", path, expected_substr);
        return -1;
    }
    return 0;
}

static int read_stage_info(const char *path, uint64_t *run_pa, uint64_t *run_size,
                            uint64_t *run2_pa, uint64_t *run2_size) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "open %s: %s\n", path, strerror(errno));
        return -1;
    }
    char line[256];
    int got = 0;
    *run2_pa = 0;
    *run2_size = 0;
    while (fgets(line, sizeof(line), f)) {
        unsigned long long v = 0;
        if (sscanf(line, "run_phys : 0x%llx", &v) == 1) { *run_pa = v; got |= 1; }
        if (sscanf(line, "run_size : 0x%llx", &v) == 1) { *run_size = v; got |= 2; }
        if (sscanf(line, "run2_phys      : 0x%llx", &v) == 1) { *run2_pa = v; got |= 4; }
        if (sscanf(line, "run2_size      : 0x%llx", &v) == 1) { *run2_size = v; got |= 8; }
    }
    fclose(f);
    if ((got & 3) != 3) {
        fprintf(stderr, "failed to parse run_phys/run_size from %s\n", path);
        return -1;
    }
    /* run2 fields are optional in older module versions / absent runs; a
     * module that doesn't report them at all just leaves run2_pa/run2_size
     * at 0, same as "no second region available this boot". */
    return 0;
}

static bool overlaps_range(uint64_t a_start, uint64_t a_size, uint64_t b_start, uint64_t b_end) {
    if (a_size == 0) return false;
    uint64_t a_end = a_start + a_size;
    if (a_end < a_start) return true;
    return a_start < b_end && b_start < a_end;
}

static int check_phys_window(uint64_t run_pa, uint64_t run_size) {
    if (run_pa == 0 || run_size == 0 || (run_pa & (ALIGN_2M - 1ULL)) != 0) {
        fprintf(stderr, "run_pa=0x%" PRIx64 " is not 2 MiB aligned\n", run_pa);
        return -1;
    }
    if (run_pa < 0x40000000ULL || run_size > 0x60000000ULL - run_pa) {
        fprintf(stderr, "staging window [0x%" PRIx64 ", +0x%" PRIx64 ") outside RAM [0x40000000, 0x60000000)\n",
                run_pa, run_size);
        return -1;
    }
    static const struct { uint64_t start, end; const char *name; } res[] = {
        { 0x42ff0000ULL, 0x43040000ULL, "ramoops/secmon" },
        { 0x4fc00000ULL, 0x4ffc0000ULL, "wmcpu/wocpu" },
    };
    for (size_t i = 0; i < sizeof(res) / sizeof(res[0]); ++i) {
        if (overlaps_range(run_pa, run_size, res[i].start, res[i].end)) {
            fprintf(stderr, "staging window overlaps reserved %s\n", res[i].name);
            return -1;
        }
    }
    return 0;
}

static int align_up_2m(uint64_t v, uint64_t *out) {
    if (v > UINT64_MAX - (ALIGN_2M - 1ULL)) return -1;
    *out = (v + (ALIGN_2M - 1ULL)) & ~(ALIGN_2M - 1ULL);
    return 0;
}

static int pwrite_all(int fd, const uint8_t *buf, size_t len, off_t off) {
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(fd, buf + done, len - done, off + (off_t)done);
        if (n < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "pwrite offset 0x%llx: %s\n", (unsigned long long)(off + (off_t)done), strerror(errno));
            return -1;
        }
        if (n == 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int pread_exact(int fd, uint8_t *buf, size_t len, off_t off) {
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, buf + done, len - done, off + (off_t)done);
        if (n < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "pread offset 0x%llx: %s\n", (unsigned long long)(off + (off_t)done), strerror(errno));
            return -1;
        }
        if (n == 0) {
            fprintf(stderr, "unexpected EOF reading stage memory at 0x%llx\n",
                    (unsigned long long)(off + (off_t)done));
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int stream_file_to_mem(const char *src_path, int mem_fd, uint64_t off, uint64_t expected_len) {
    int src_fd = open(src_path, O_RDONLY);
    if (src_fd < 0) return -1;
    uint8_t *buf = malloc(IO_BUF_SIZE);
    if (!buf) { close(src_fd); return -1; }
    uint64_t written = 0;
    for (;;) {
        ssize_t n = read(src_fd, buf, IO_BUF_SIZE);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf); close(src_fd); return -1;
        }
        if (n == 0) break;
        if ((uint64_t)n > expected_len - written || pwrite_all(mem_fd, buf, (size_t)n, (off_t)(off + written)) < 0) {
            free(buf); close(src_fd); return -1;
        }
        written += (uint64_t)n;
    }
    free(buf);
    close(src_fd);
    return written == expected_len ? 0 : -1;
}

static int zero_mem_range(int mem_fd, uint64_t off, uint64_t len) {
    if (len == 0) return 0;
    uint8_t *z = calloc(1, IO_BUF_SIZE);
    if (!z) return -1;
    uint64_t done = 0;
    while (done < len) {
        size_t chunk = (len - done) > IO_BUF_SIZE ? IO_BUF_SIZE : (size_t)(len - done);
        if (pwrite_all(mem_fd, z, chunk, (off_t)(off + done)) < 0) {
            free(z);
            return -1;
        }
        done += chunk;
    }
    free(z);
    return 0;
}

static int verify_mem_part(int mem_fd, uint64_t off, uint64_t len, const char *want_sha, uint32_t want_crc, const char *label) {
    uint8_t *buf = malloc(IO_BUF_SIZE);
    if (!buf) return -1;
    sha256_ctx_t sctx;
    sha256_init(&sctx);
    uint32_t crc = 0xffffffffU;
    uint64_t done = 0;
    while (done < len) {
        size_t chunk = (len - done) > IO_BUF_SIZE ? IO_BUF_SIZE : (size_t)(len - done);
        if (pread_exact(mem_fd, buf, chunk, (off_t)(off + done)) < 0) {
            free(buf);
            return -1;
        }
        sha256_update(&sctx, buf, chunk);
        crc = crc32_update(crc, buf, chunk);
        done += chunk;
    }
    free(buf);
    char got_sha[65];
    sha256_final_hex(&sctx, got_sha);
    uint32_t got_crc = ~crc;
    if (strcmp(got_sha, want_sha) != 0 || got_crc != want_crc) {
        fprintf(stderr, "%s readback mismatch: sha=%s (want %s) crc=%08x (want %08x)\n",
                label, got_sha, want_sha, got_crc, want_crc);
        return -1;
    }
    return 0;
}

static int verify_mem_zero_gap(int mem_fd, uint64_t off, uint64_t len, const char *label) {
    if (len == 0) return 0;
    uint8_t *buf = malloc(IO_BUF_SIZE);
    if (!buf) return -1;
    uint64_t done = 0;
    while (done < len) {
        size_t chunk = (len - done) > IO_BUF_SIZE ? IO_BUF_SIZE : (size_t)(len - done);
        if (pread_exact(mem_fd, buf, chunk, (off_t)(off + done)) < 0) {
            free(buf);
            return -1;
        }
        for (size_t i = 0; i < chunk; ++i) {
            if (buf[i] != 0) {
                fprintf(stderr, "non-zero gap byte in %s at offset 0x%" PRIx64 "\n", label, off + done + i);
                free(buf);
                return -1;
            }
        }
        done += chunk;
    }
    free(buf);
    return 0;
}

static void usage(void) {
    fprintf(stderr,
        "usage: pyd1-stage <verify|layout|stage> --image <path> --dtb <path> [options]\n"
        "  --initrd <path>         uncompressed cpio initramfs\n"
        "  --manifest <path>       key=value manifest with expected board/len/sha256\n"
        "  --stage-info <path>     default /proc/pyd1_stage\n"
        "  --stage-mem <path>      default /proc/pyd1_stage_mem (Image+DTB region, run1)\n"
        "  --stage-mem2 <path>     default /proc/pyd1_stage_mem2 (initrd region, run2)\n"
        "  --board-release <path>  default /rom/etc/openwrt_release\n");
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(); return 2; }
    const char *mode = argv[1];
    bool is_verify = strcmp(mode, "verify") == 0;
    bool is_layout = strcmp(mode, "layout") == 0;
    bool is_stage = strcmp(mode, "stage") == 0;
    if (!is_verify && !is_layout && !is_stage) {
        fprintf(stderr, "unknown mode: %s\n", mode);
        return 2;
    }

    const char *image_path = NULL, *initrd_path = NULL, *dtb_path = NULL, *manifest_path = NULL;
    const char *stage_info_path = "/proc/pyd1_stage";
    const char *stage_mem_path = "/proc/pyd1_stage_mem";
    const char *stage_mem2_path = "/proc/pyd1_stage_mem2";
    const char *board_release_path = "/rom/etc/openwrt_release";

    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--image") == 0 && i + 1 < argc) image_path = argv[++i];
        else if (strcmp(argv[i], "--initrd") == 0 && i + 1 < argc) initrd_path = argv[++i];
        else if (strcmp(argv[i], "--dtb") == 0 && i + 1 < argc) dtb_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) manifest_path = argv[++i];
        else if (strcmp(argv[i], "--stage-info") == 0 && i + 1 < argc) stage_info_path = argv[++i];
        else if (strcmp(argv[i], "--stage-mem") == 0 && i + 1 < argc) stage_mem_path = argv[++i];
        else if (strcmp(argv[i], "--stage-mem2") == 0 && i + 1 < argc) stage_mem2_path = argv[++i];
        else if (strcmp(argv[i], "--board-release") == 0 && i + 1 < argc) board_release_path = argv[++i];
        else {
            fprintf(stderr, "unknown or incomplete argument: %s\n", argv[i]);
            return 2;
        }
    }

    if (!image_path || !dtb_path) {
        fprintf(stderr, "--image and --dtb are required\n");
        return 2;
    }

    manifest_t man;
    memset(&man, 0, sizeof(man));
    if (manifest_path) {
        if (load_manifest(manifest_path, &man) < 0) return 1;
        if (man.has_initrd && man.initrd_len > 0 && !initrd_path) {
            fprintf(stderr, "manifest specifies initrd but --initrd not provided\n");
            return 1;
        }
        if (board_release_path && check_board_release(board_release_path, man.board) < 0) return 1;
    } else if (is_stage && board_release_path) {
        if (check_board_release(board_release_path, "GMOBJIO_JIDU6801_") < 0) return 1;
    }

    digest_info_t img_dig, initrd_dig, dtb_dig;
    uint64_t img_footprint = 0;
    if (validate_arm64_image(image_path, &img_dig, &img_footprint) < 0) return 1;

    if (initrd_path) {
        if (validate_initrd(initrd_path, &initrd_dig) < 0) return 1;
    } else {
        memset(&initrd_dig, 0, sizeof(initrd_dig));
    }

    uint8_t *dtb_buf = NULL;
    size_t dtb_len = 0;
    if (read_small_file(dtb_path, &dtb_buf, &dtb_len, MAX_DTB_SIZE) < 0) return 1;
    if (validate_and_patch_fdt(dtb_buf, dtb_len, false, initrd_path != NULL, 0, 0) < 0) {
        free(dtb_buf);
        return 1;
    }
    {
        sha256_ctx_t sctx;
        sha256_init(&sctx);
        sha256_update(&sctx, dtb_buf, dtb_len);
        sha256_final_hex(&sctx, dtb_dig.sha256);
        dtb_dig.crc32 = ~crc32_update(0xffffffffU, dtb_buf, dtb_len);
        dtb_dig.len = dtb_len;
    }

    if (man.present) {
        if (img_dig.len != man.image_len || strcmp(img_dig.sha256, man.image_sha256) != 0) {
            fprintf(stderr, "Image manifest mismatch\n");
            free(dtb_buf);
            return 1;
        }
        if (initrd_path) {
            if (!man.has_initrd || initrd_dig.len != man.initrd_len || strcmp(initrd_dig.sha256, man.initrd_sha256) != 0) {
                fprintf(stderr, "initrd manifest mismatch\n");
                free(dtb_buf);
                return 1;
            }
        } else if (man.has_initrd && man.initrd_len != 0) {
            fprintf(stderr, "manifest requires non-empty initrd\n");
            free(dtb_buf);
            return 1;
        }
        if (dtb_dig.len != man.dtb_len || strcmp(dtb_dig.sha256, man.dtb_sha256) != 0) {
            fprintf(stderr, "DTB manifest mismatch\n");
            free(dtb_buf);
            return 1;
        }
    }

    if (is_verify) {
        printf("verify: Image len=%" PRIu64 " footprint=0x%" PRIx64 " sha256=%s crc32=%08x OK\n",
               img_dig.len, img_footprint, img_dig.sha256, img_dig.crc32);
        if (initrd_path) {
            printf("verify: initrd len=%" PRIu64 " sha256=%s crc32=%08x OK\n",
                   initrd_dig.len, initrd_dig.sha256, initrd_dig.crc32);
        }
        printf("verify: dtb len=%" PRIu64 " sha256=%s crc32=%08x OK\n",
               dtb_dig.len, dtb_dig.sha256, dtb_dig.crc32);
        free(dtb_buf);
        return 0;
    }

    uint64_t run_pa = 0, run_size = 0, run2_pa = 0, run2_size = 0;
    if (read_stage_info(stage_info_path, &run_pa, &run_size, &run2_pa, &run2_size) < 0 ||
        check_phys_window(run_pa, run_size) < 0) {
        free(dtb_buf);
        return 1;
    }

    /*
     * Two-region layout: run1 (run_pa/run_size) holds Image+DTB only, never
     * the initrd. If an initrd is given, it goes entirely in the separate
     * run2 region instead -- the arm64 boot protocol doesn't require the
     * initrd to be physically adjacent to the kernel at all; only the DTB's
     * own /chosen/linux,initrd-start+end properties need to be correct,
     * and those can point anywhere in RAM. This matters once an initrd is
     * larger than any one contiguous span this allocator can reliably find
     * (see kmod/pyd1_handoff's find_contiguous_run()): splitting the much
     * smaller Image+DTB into their own easy-to-find span, and giving the
     * large initrd a full separate span to itself, succeeds in cases where
     * forcing everything into one combined span would not.
     */
    /*
     * The kernel module reports run1/run2 purely by size (run1 >= run2); it
     * has no idea which one we'll want for what. Image+DTB only needs a few
     * MiB; an initrd can be much bigger than either -- whichever of the two
     * found regions happens to be the larger one on a given boot is not
     * reliably run1, so pick by fit, not by which the module happened to
     * call "first".
     */
    bool use_run2_for_initrd = initrd_path != NULL;
    bool regions_swapped = false;
    uint64_t img_slot_size = 0, dtb_off = 0;
    if (align_up_2m(img_footprint, &img_slot_size) < 0) { free(dtb_buf); return 1; }
    uint64_t run1_need = img_slot_size + dtb_dig.len;

    if (use_run2_for_initrd) {
        if (run2_pa == 0 || run2_size == 0) {
            fprintf(stderr, "initrd given but no second contiguous region (run2) is available this boot\n");
            free(dtb_buf);
            return 1;
        }
        bool fits_as_is = run_size >= run1_need && run2_size >= initrd_dig.len;
        bool fits_swapped = run2_size >= run1_need && run_size >= initrd_dig.len;
        if (!fits_as_is && fits_swapped) {
            uint64_t t_pa = run_pa, t_size = run_size;
            run_pa = run2_pa; run_size = run2_size;
            run2_pa = t_pa; run2_size = t_size;
            /*
             * This only relabels which physical span plays which role for
             * the sizing/DTB-patching math above and below. The kernel
             * module's /proc/pyd1_stage_mem is hardwired to its own run1
             * (the physically larger span) and _mem2 to its run2,
             * independent of this relabeling -- so whichever content now
             * belongs in the physically-larger span must be written
             * through stage_mem_path (not stage_mem2_path), and vice
             * versa. regions_swapped tracks that for the write step.
             */
            regions_swapped = true;
        } else if (!fits_as_is && !fits_swapped) {
            fprintf(stderr,
                    "neither region arrangement fits: need >=0x%" PRIx64 " for Image+DTB and >=0x%"
                    PRIx64 " for initrd; have run1=0x%" PRIx64 " run2=0x%" PRIx64 "\n",
                    run1_need, initrd_dig.len, run_size, run2_size);
            free(dtb_buf);
            return 1;
        }
    }
    if (use_run2_for_initrd && check_phys_window(run2_pa, run2_size) < 0) {
        free(dtb_buf);
        return 1;
    }

    dtb_off = img_slot_size;
    if (dtb_off > run_size || dtb_dig.len > run_size - dtb_off) {
        fprintf(stderr, "run1 payload requires 0x%" PRIx64 " bytes, exceeds run_size 0x%" PRIx64 "\n",
                dtb_off + dtb_dig.len, run_size);
        free(dtb_buf);
        return 1;
    }

    uint64_t image_pa = run_pa;
    uint64_t initrd_pa = use_run2_for_initrd ? run2_pa : 0;
    uint64_t dtb_pa = run_pa + dtb_off;
    uint64_t total_len = dtb_off + dtb_dig.len;

    printf("layout: run_pa=0x%" PRIx64 " run_size=0x%" PRIx64 " total=0x%" PRIx64 "\n",
           run_pa, run_size, total_len);
    if (use_run2_for_initrd) {
        printf("layout: run2_pa=0x%" PRIx64 " run2_size=0x%" PRIx64 " initrd_len=0x%" PRIx64 "\n",
               run2_pa, run2_size, initrd_dig.len);
    }
    printf("layout: image_pa=0x%" PRIx64 " initrd_pa=0x%" PRIx64 " dtb_pa=0x%" PRIx64 "\n",
           image_pa, initrd_pa, dtb_pa);

    if (is_layout) {
        free(dtb_buf);
        return 0;
    }

    if (validate_and_patch_fdt(dtb_buf, dtb_len, true, initrd_path != NULL,
                               initrd_pa, initrd_pa + initrd_dig.len) < 0) {
        free(dtb_buf);
        return 1;
    }
    char patched_dtb_sha[65];
    uint32_t patched_dtb_crc;
    {
        sha256_ctx_t sctx;
        sha256_init(&sctx);
        sha256_update(&sctx, dtb_buf, dtb_len);
        sha256_final_hex(&sctx, patched_dtb_sha);
        patched_dtb_crc = ~crc32_update(0xffffffffU, dtb_buf, dtb_len);
    }

    /*
     * image_mem_path/initrd_mem_path pick the proc file that actually
     * corresponds, at the kernel level, to whichever physical span now
     * holds each content -- see the regions_swapped comment above.
     * Without a swap: Image+DTB go through stage_mem_path (kernel's run1)
     * and initrd through stage_mem2_path (kernel's run2), as originally.
     * With a swap: those are reversed, because relabeling run_pa/run2_pa
     * in this process's own variables did not change which proc file the
     * kernel module itself hands out for which physical span.
     */
    const char *image_mem_path = regions_swapped ? stage_mem2_path : stage_mem_path;
    const char *initrd_mem_path = regions_swapped ? stage_mem_path : stage_mem2_path;

    int mem_fd = open(image_mem_path, O_RDWR);
    if (mem_fd < 0) {
        fprintf(stderr, "open %s: %s\n", image_mem_path, strerror(errno));
        free(dtb_buf);
        return 1;
    }
    int mem2_fd = -1;
    if (use_run2_for_initrd) {
        mem2_fd = open(initrd_mem_path, O_RDWR);
        if (mem2_fd < 0) {
            fprintf(stderr, "open %s: %s\n", initrd_mem_path, strerror(errno));
            close(mem_fd);
            free(dtb_buf);
            return 1;
        }
    }

    int rc = 1;
    if (stream_file_to_mem(image_path, mem_fd, 0, img_dig.len) < 0) goto out;
    if (zero_mem_range(mem_fd, img_dig.len, dtb_off - img_dig.len) < 0) goto out;
    if (pwrite_all(mem_fd, dtb_buf, dtb_len, (off_t)dtb_off) < 0) goto out;
    if (use_run2_for_initrd) {
        if (stream_file_to_mem(initrd_path, mem2_fd, 0, initrd_dig.len) < 0) goto out;
    }

    if (verify_mem_part(mem_fd, 0, img_dig.len, img_dig.sha256, img_dig.crc32, "Image") < 0) goto out;
    if (verify_mem_zero_gap(mem_fd, img_dig.len, dtb_off - img_dig.len, "gap1") < 0) goto out;
    if (verify_mem_part(mem_fd, dtb_off, dtb_dig.len, patched_dtb_sha, patched_dtb_crc, "dtb") < 0) goto out;
    if (use_run2_for_initrd) {
        if (verify_mem_part(mem2_fd, 0, initrd_dig.len, initrd_dig.sha256, initrd_dig.crc32, "initrd") < 0) goto out;
    }

    printf("stage: readback SHA256/CRC32 and zero-gap checks PASSED (no jump executed)\n");
    printf("stage: patched_dtb sha256=%s crc32=%08x\n", patched_dtb_sha, patched_dtb_crc);
    rc = 0;

out:
    if (mem2_fd >= 0) close(mem2_fd);
    close(mem_fd);
    free(dtb_buf);
    return rc;
}

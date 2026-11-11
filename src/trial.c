#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fsync_dir(const char *dir) {
    int dfd = open(dir, O_RDONLY | O_DIRECTORY);
    if (dfd < 0) return -1;
    int rc = fsync(dfd);
    close(dfd);
    return rc;
}

static int read_state_file(const char *path, char *buf, size_t cap) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    size_t got = 0;
    while (got + 1 < cap) {
        ssize_t n = read(fd, buf + got, cap - 1 - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            close(fd);
            return -1;
        }
        if (n == 0) break;
        got += (size_t)n;
    }
    close(fd);
    buf[got] = '\0';
    return 0;
}

static int write_durable_json(const char *dir, const char *json, size_t len) {
    if (mkdir(dir, 0700) < 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir %s: %s\n", dir, strerror(errno));
        return -1;
    }
    char tmp_path[512], final_path[512];
    if (snprintf(tmp_path, sizeof(tmp_path), "%s/trial-state.json.tmp", dir) >= (int)sizeof(tmp_path) ||
        snprintf(final_path, sizeof(final_path), "%s/trial-state.json", dir) >= (int)sizeof(final_path)) {
        return -1;
    }
    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        fprintf(stderr, "open %s: %s\n", tmp_path, strerror(errno));
        return -1;
    }
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, json + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(tmp_path);
            return -1;
        }
        off += (size_t)n;
    }
    if (fsync(fd) < 0) {
        close(fd);
        unlink(tmp_path);
        return -1;
    }
    close(fd);
    if (rename(tmp_path, final_path) < 0) {
        unlink(tmp_path);
        return -1;
    }
    if (fsync_dir(dir) < 0) return -1;
    sync();

    char check[1024];
    if (read_state_file(final_path, check, sizeof(check)) < 0 || strcmp(check, json) != 0) {
        fprintf(stderr, "durable readback mismatch on %s\n", final_path);
        return -1;
    }
    return 0;
}

static bool valid_token(const char *s, size_t exact_len) {
    if (!s || !*s) return false;
    size_t n = strlen(s);
    if (exact_len && n != exact_len) return false;
    if (n > 128) return false;
    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) {
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const char *mode = argv[1];
    const char *dir = "/overlay/pyd1";
    const char *trial_id = NULL, *img_sha = NULL, *rd_sha = "none", *dtb_sha = NULL;

    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--dir") == 0 && i + 1 < argc) dir = argv[++i];
        else if (strcmp(argv[i], "--trial-id") == 0 && i + 1 < argc) trial_id = argv[++i];
        else if (strcmp(argv[i], "--image-sha") == 0 && i + 1 < argc) img_sha = argv[++i];
        else if (strcmp(argv[i], "--initrd-sha") == 0 && i + 1 < argc) rd_sha = argv[++i];
        else if (strcmp(argv[i], "--dtb-sha") == 0 && i + 1 < argc) dtb_sha = argv[++i];
        else return 2;
    }

    if (strcmp(mode, "status") == 0) {
        char path[512], buf[1024];
        if (snprintf(path, sizeof(path), "%s/trial-state.json", dir) >= (int)sizeof(path)) return 1;
        if (read_state_file(path, buf, sizeof(buf)) < 0) {
            fprintf(stderr, "no trial state at %s\n", path);
            return 1;
        }
        fputs(buf, stdout);
        return 0;
    }

    bool is_arm = strcmp(mode, "arm") == 0;
    bool is_consume = strcmp(mode, "consume") == 0;
    if (!is_arm && !is_consume) return 2;
    if (!valid_token(trial_id, 0) || !valid_token(img_sha, 64) || !valid_token(dtb_sha, 64) ||
        (strcmp(rd_sha, "none") != 0 && !valid_token(rd_sha, 64))) {
        fprintf(stderr, "invalid trial parameters\n");
        return 2;
    }

    char expected_armed[1024], next_json[1024];
    int n1 = snprintf(expected_armed, sizeof(expected_armed),
        "{\"version\":1,\"trial_id\":\"%s\",\"state\":\"armed\","
        "\"image_sha256\":\"%s\",\"initrd_sha256\":\"%s\",\"dtb_sha256\":\"%s\"}\n",
        trial_id, img_sha, rd_sha, dtb_sha);
    int n2 = snprintf(next_json, sizeof(next_json),
        "{\"version\":1,\"trial_id\":\"%s\",\"state\":\"%s\","
        "\"image_sha256\":\"%s\",\"initrd_sha256\":\"%s\",\"dtb_sha256\":\"%s\"}\n",
        trial_id, is_arm ? "armed" : "attempt-consumed", img_sha, rd_sha, dtb_sha);
    if (n1 <= 0 || n1 >= (int)sizeof(expected_armed) || n2 <= 0 || n2 >= (int)sizeof(next_json)) {
        return 1;
    }

    if (is_consume) {
        char path[512], cur[1024];
        if (snprintf(path, sizeof(path), "%s/trial-state.json", dir) >= (int)sizeof(path)) return 1;
        if (read_state_file(path, cur, sizeof(cur)) < 0 || strcmp(cur, expected_armed) != 0) {
            fprintf(stderr, "refusing consume: trial-state is not armed for this exact payload\n");
            return 1;
        }
    }

    if (write_durable_json(dir, next_json, (size_t)n2) < 0) return 1;
    fputs(next_json, stdout);
    return 0;
}

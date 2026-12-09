/* Read or zero a physical memory range via mmap'd /dev/mem.
 *
 * Needed because plain read()/write() on /dev/mem fails (EFAULT) for
 * reserved-memory regions marked "no-map" in the device tree -- e.g. the
 * WiFi co-processor's shared EMI/data regions (wmcpu-reserved@4fc00000,
 * wo-emi@4fd00000/4fd40000, wo-data@4fd80000). Those are excluded from the
 * kernel's normal direct map, so the ordinary read/write path on /dev/mem
 * (drivers/char/mem.c, valid_phys_addr_range()) refuses them even with
 * CONFIG_STRICT_DEVMEM off. mmap() goes through a different path
 * (remap_pfn_range, treated as device/IO memory) that can still reach them.
 *
 * Read-only by default; only writes anything when given a third argument.
 *
 * Usage:
 *   memzero <phys_addr_hex> <length_hex>          -- dump (read-only)
 *   memzero <phys_addr_hex> <length_hex> zero      -- zero the range
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <phys_addr_hex> <length_hex> [zero]\n", argv[0]);
        return 2;
    }
    uint64_t addr = strtoull(argv[1], NULL, 16);
    uint64_t len = strtoull(argv[2], NULL, 16);
    int do_zero = (argc > 3 && strcmp(argv[3], "zero") == 0);

    long pagesize = sysconf(_SC_PAGESIZE);
    uint64_t aligned_addr = addr & ~(uint64_t)(pagesize - 1);
    uint64_t offset_in_page = addr - aligned_addr;
    uint64_t map_len = len + offset_in_page;
    map_len = (map_len + pagesize - 1) & ~(uint64_t)(pagesize - 1);

    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) { perror("open /dev/mem"); return 1; }

    void *base = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED,
                       fd, (off_t)aligned_addr);
    if (base == MAP_FAILED) { perror("mmap"); close(fd); return 1; }

    unsigned char *p = (unsigned char *)base + offset_in_page;

    if (do_zero) {
        memset(p, 0, len);
        printf("zeroed 0x%llx bytes at phys 0x%llx\n",
               (unsigned long long)len, (unsigned long long)addr);
    } else {
        for (uint64_t i = 0; i < len; i++) {
            if (i % 16 == 0) printf("%016llx:", (unsigned long long)(addr + i));
            printf(" %02x", p[i]);
            if (i % 16 == 15 || i == len - 1) printf("\n");
        }
    }

    munmap(base, map_len);
    close(fd);
    return 0;
}

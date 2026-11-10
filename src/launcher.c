#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define VERSION "0.2.0-inspect"
#define STOCK_PROCD "/rom/sbin/procd"
#define MARKER "/tmp/pyd1-probe.json"
#define SNAPSHOT "/tmp/pyd1-early.txt"
#define SNAPSHOT_BYTES (96 * 1024)
#define SNAPSHOT_BUDGET_US 50000

struct inspection {
    const char *status;
    long elapsed_us;
    size_t bytes;
};

static long monotonic_us(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return -1;
    return now.tv_sec * 1000000L + now.tv_nsec / 1000;
}

static int within_budget(long start)
{
    long now = monotonic_us();
    return now >= start && now - start < SNAPSHOT_BUDGET_US;
}

static struct inspection inspect_early(const char *path, const char *root)
{
    /* Fixed read-only proc/sys files only. No device nodes, recursive walks,
     * mounts, forks, shell commands or persistent writes. Kernel file operations
     * are not forcibly interrupted; the time budget is checked between them. */
    static const struct { const char *path; size_t limit; } inputs[] = {
        { "/proc/sys/kernel/random/boot_id", 128 },
        { "/proc/uptime", 128 },
        { "/proc/meminfo", 8192 },
        { "/proc/iomem", 16384 },
        { "/proc/modules", 16384 },
        { "/proc/mounts", 16384 },
        { "/proc/mtd", 4096 },
        { "/proc/swaps", 1024 },
        { "/sys/devices/system/cpu/online", 128 },
        { "/sys/devices/system/cpu/offline", 128 },
        { "/sys/devices/system/cpu/possible", 128 },
        { "/sys/class/watchdog/watchdog0/state", 128 },
        { "/sys/class/watchdog/watchdog0/timeout", 128 },
        { "/sys/class/watchdog/watchdog0/nowayout", 128 },
        { "/sys/class/watchdog/watchdog0/identity", 128 },
        { "/sys/class/watchdog/watchdog0/status", 128 },
        { "/sys/class/watchdog/watchdog0/bootstatus", 128 },
        { "/sys/class/ubi/ubi0/mtd_num", 128 },
        { "/sys/class/ubi/ubi1/mtd_num", 128 },
        { "/sys/class/ubi/ubi1_0/name", 128 },
        { "/sys/class/ubi/ubi1_0/data_bytes", 128 },
        { "/sys/class/ubi/ubi1_0/reserved_ebs", 128 },
        { "/sys/class/ubi/ubi1_0/usable_eb_size", 128 },
        { "/sys/class/ubi/ubi1_0/corrupted", 128 },
        { "/sys/class/ubi/ubi1_0/upd_marker", 128 },
    };
    static char buffer[SNAPSHOT_BYTES];
    struct inspection result = { "unavailable", 0, 0 };
    long start = monotonic_us();
    if (start < 0) return result;
    int output = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC |
                      O_NOFOLLOW | O_NONBLOCK, 0600);
    if (output < 0) return result;
    size_t used = (size_t)snprintf(buffer, sizeof(buffer),
        "PYD1 early environment version=%s pid=%ld ppid=%ld\n"
        "Limits: total_bytes=%d time_budget_us=%d (checked between operations)\n",
        VERSION, (long)getpid(), (long)getppid(), SNAPSHOT_BYTES, SNAPSHOT_BUDGET_US);
    unsigned missing = 0, limited = 0;
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        /* Keep room for a bounded section header, status and final summary. */
        if (!within_budget(start) || sizeof(buffer) - used < 1024) {
            ++limited;
            break;
        }
        used += (size_t)snprintf(buffer + used, sizeof(buffer) - used,
                                "\n[%s]\n", inputs[i].path);
        char input_path[PATH_MAX];
        int length = snprintf(input_path, sizeof(input_path), "%s%s", root, inputs[i].path);
        int input = length > 0 && (size_t)length < sizeof(input_path) ?
            open(input_path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK) : -1;
        int error = length <= 0 || (size_t)length >= sizeof(input_path) ? ENAMETOOLONG :
                    (input < 0 ? errno : 0);
        struct stat st;
        if (input >= 0 && (fstat(input, &st) < 0 || !S_ISREG(st.st_mode))) {
            error = EINVAL;
            close(input);
            input = -1;
        }
        size_t copied = 0;
        int truncated = 0;
        if (input >= 0) {
            while (copied < inputs[i].limit) {
                if (!within_budget(start) || sizeof(buffer) - used < 1024) {
                    truncated = 1;
                    break;
                }
                size_t count = inputs[i].limit - copied;
                if (count > 1024) count = 1024;
                if (count > sizeof(buffer) - used - 512) count = sizeof(buffer) - used - 512;
                ssize_t n = read(input, buffer + used, count);
                if (n == 0) break;
                if (n < 0) { error = errno; break; }
                copied += (size_t)n;
                used += (size_t)n;
            }
            if (copied == inputs[i].limit) truncated = 1;
            close(input);
        }
        if (error) ++missing;
        if (truncated) ++limited;
        used += (size_t)snprintf(buffer + used, sizeof(buffer) - used,
            "\n[end bytes=%zu errno=%d limited=%d]\n", copied, error, truncated);
    }
    result.status = limited ? "limited" : "complete";
    used += (size_t)snprintf(buffer + used, sizeof(buffer) - used,
        "\n[summary missing_or_failed=%u limited=%u capture_us=%ld]\n",
        missing, limited, monotonic_us() - start);
    size_t written = 0;
    while (written < used && within_budget(start)) {
        ssize_t n = write(output, buffer + written, used - written);
        if (n <= 0) break;
        written += (size_t)n;
    }
    if (written != used) result.status = "write-failed";
    if (close(output) < 0) result.status = "write-failed";
    result.bytes = written;
    result.elapsed_us = monotonic_us() - start;
    return result;
}

static void log_message(const char *fmt, ...)
{
    char message[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd >= 0) {
        dprintf(fd, "<5>PYD1: %s\n", message);
        close(fd);
    }
    /* Serial stderr can be blocking: use kmsg exclusively during boot. */
}

static int watchdog_descriptor(int *cloexec)
{
    const char *value = getenv("WDTFD");
    char *end;
    struct stat st;
    *cloexec = -1;
    if (!value || !*value) return -1;
    for (const char *p = value; *p; ++p)
        if (*p < '0' || *p > '9') return -1;
    errno = 0;
    long n = strtol(value, &end, 10);
    if (errno || *end || n < 3 || n > INT_MAX) return -1;
    int flags = fcntl((int)n, F_GETFD);
    if (flags < 0 || fstat((int)n, &st) < 0) return -1;
#ifndef PYD1_TESTING
    if (!S_ISCHR(st.st_mode)) return -1;
#endif
    *cloexec = !!(flags & FD_CLOEXEC);
    return (int)n;
}

static void write_marker(const char *path, int wdt, int cloexec, int preserved,
                         struct inspection inspection)
{
    /* /tmp only; never write the persistent overlay from PID 1's probe. */
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return;
    dprintf(fd,
        "{\"version\":\"%s\",\"pid\":%ld,\"ppid\":%ld,"
        "\"mode\":\"inspect\",\"watchdog_fd\":%d,"
        "\"watchdog_cloexec_before\":%d,\"watchdog_preserved\":%s,"
        "\"snapshot_status\":\"%s\",\"snapshot_bytes\":%zu,\"snapshot_elapsed_us\":%ld}\n",
        VERSION, (long)getpid(), (long)getppid(), wdt, cloexec,
        preserved ? "true" : "false", inspection.status, inspection.bytes, inspection.elapsed_us);
    close(fd);
}

int main(int argc, char **argv)
{
    int is_pid1 = getpid() == 1;
    const char *stock = STOCK_PROCD;
    const char *marker = MARKER;
    const char *snapshot = SNAPSHOT;
    const char *input_root = "";
#ifdef PYD1_TESTING
    if (getenv("PYD1_TEST_PID1")) is_pid1 = 1;
    if (getenv("PYD1_TEST_STOCK")) stock = getenv("PYD1_TEST_STOCK");
    if (getenv("PYD1_TEST_MARKER")) marker = getenv("PYD1_TEST_MARKER");
    if (getenv("PYD1_TEST_SNAPSHOT")) snapshot = getenv("PYD1_TEST_SNAPSHOT");
    if (getenv("PYD1_TEST_INPUT_ROOT")) input_root = getenv("PYD1_TEST_INPUT_ROOT");
    if (getenv("PYD1_TEST_CLOEXEC") && getenv("WDTFD")) {
        int fd = atoi(getenv("WDTFD"));
        int flags = fcntl(fd, F_GETFD);
        if (flags >= 0) (void)fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
    }
#endif
    /* Diagnostic options must never cause the real PID 1 to exit. */
    if (!is_pid1 && argc == 2 && !strcmp(argv[1], "--version")) {
        puts("pyd1 " VERSION);
        return 0;
    }
    if (!is_pid1 && argc == 2 && !strcmp(argv[1], "--inspect")) {
        int cloexec, wdt = watchdog_descriptor(&cloexec);
        printf("{\"version\":\"%s\",\"pid\":%ld,\"pid1\":false,"
               "\"watchdog_fd\":%d,\"watchdog_cloexec\":%d}\n",
               VERSION, (long)getpid(), wdt, cloexec);
        return 0;
    }

    int cloexec = -1, wdt = -1, preserved = 0;
    if (is_pid1) {
        wdt = watchdog_descriptor(&cloexec);
        if (wdt >= 0) {
            int flags = fcntl(wdt, F_GETFD);
            preserved = flags >= 0 && fcntl(wdt, F_SETFD, flags & ~FD_CLOEXEC) == 0;
        }
        log_message("probe entry pid=%ld watchdog_fd=%d preserved=%d", (long)getpid(), wdt, preserved);
        struct inspection inspection = inspect_early(snapshot, input_root);
        write_marker(marker, wdt, cloexec, preserved, inspection);
        log_message("inspection status=%s bytes=%zu elapsed_us=%ld; exec stock",
                    inspection.status, inspection.bytes, inspection.elapsed_us);
    }

    /* Preserve argv[0], every argument and the environment from stock init. */
    unsigned long failures = 0;
    for (;;) {
        execv(stock, argv);
        int error = errno;
        if (!is_pid1) {
            fprintf(stderr, "PYD1: exec %s failed: %s\n", stock, strerror(error));
            return 127;
        }
        if (failures == 0 || failures % 30 == 0)
            log_message("stock exec failed errno=%d; holding PID 1 and retrying", error);
        ++failures;
        while (waitpid(-1, NULL, WNOHANG) > 0) {}
        /* Best effort only. An inherited watchdog is never opened or closed. */
        if (wdt >= 0) {
            const char heartbeat = '\0';
            ssize_t result = write(wdt, &heartbeat, 1);
            if (result != 1 && (failures == 1 || failures % 30 == 0))
                log_message("watchdog heartbeat failed errno=%d", errno);
        }
        struct timespec delay = { .tv_sec = 1, .tv_nsec = 0 };
        while (nanosleep(&delay, &delay) < 0 && errno == EINTR) {}
    }
}

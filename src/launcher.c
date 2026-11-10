#define _POSIX_C_SOURCE 200809L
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

#define VERSION "0.1.0-probe"
#define STOCK_PROCD "/rom/sbin/procd"
#define MARKER "/tmp/pyd1-probe.json"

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

static void write_marker(const char *path, int wdt, int cloexec, int preserved)
{
    /* /tmp only; never write the persistent overlay from PID 1's probe. */
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return;
    dprintf(fd,
        "{\"version\":\"%s\",\"pid\":%ld,\"ppid\":%ld,"
        "\"mode\":\"probe\",\"watchdog_fd\":%d,"
        "\"watchdog_cloexec_before\":%d,\"watchdog_preserved\":%s}\n",
        VERSION, (long)getpid(), (long)getppid(), wdt, cloexec,
        preserved ? "true" : "false");
    close(fd);
}

int main(int argc, char **argv)
{
    int is_pid1 = getpid() == 1;
    const char *stock = STOCK_PROCD;
    const char *marker = MARKER;
#ifdef PYD1_TESTING
    if (getenv("PYD1_TEST_PID1")) is_pid1 = 1;
    if (getenv("PYD1_TEST_STOCK")) stock = getenv("PYD1_TEST_STOCK");
    if (getenv("PYD1_TEST_MARKER")) marker = getenv("PYD1_TEST_MARKER");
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
        write_marker(marker, wdt, cloexec, preserved);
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

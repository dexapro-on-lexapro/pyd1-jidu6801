#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Linux-only validation helper, never installed as init. No mounts, service
 * changes or real watchdog access. Its child gets a separate PID namespace and
 * a chroot containing the production launcher plus a harmless stock stub. */
int main(int argc, char **argv)
{
    char root[PATH_MAX];
    if (argc != 2 || !realpath(argv[1], root) ||
        strncmp(root, "/tmp/pyd1-sandbox.", 18) != 0) {
        fprintf(stderr, "expected an existing /tmp/pyd1-sandbox.* scratch root\n");
        return 2;
    }
    int fd = open("/dev/null", O_WRONLY);
    if (fd < 3) return 3;
    char value[32];
    snprintf(value, sizeof(value), "%d", fd);
    if (setenv("WDTFD", value, 1) ||
        setenv("PYD1_STUB_OUTPUT", "/tmp/stock-output", 1)) return 4;
    if (unshare(CLONE_NEWPID) < 0) { perror("unshare PID namespace"); return 5; }
    pid_t child = fork();
    if (child < 0) { perror("fork"); return 6; }
    if (child == 0) {
        if (chroot(root) || chdir("/")) { perror("scratch chroot"); _exit(7); }
        char *args[] = { "/sbin/procd", "--sandbox-pass-through", NULL };
        execv(args[0], args);
        perror("scratch launcher exec");
        _exit(8);
    }
    close(fd);
    for (int i = 0; i < 1000; ++i) {
        int status;
        pid_t result = waitpid(child, &status, WNOHANG);
        if (result == child) {
            if (WIFEXITED(status)) return WEXITSTATUS(status);
            fprintf(stderr, "sandbox child terminated by signal\n");
            return 9;
        }
        if (result < 0 && errno != EINTR) { perror("waitpid"); return 10; }
        const struct timespec delay = { .tv_sec = 0, .tv_nsec = 10000000 };
        nanosleep(&delay, NULL);
    }
    kill(child, SIGKILL);
    waitpid(child, NULL, 0);
    fprintf(stderr, "sandbox timed out after ten seconds\n");
    return 124;
}

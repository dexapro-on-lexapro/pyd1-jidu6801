#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    FILE *out = fopen(getenv("PYD1_STUB_OUTPUT"), "wb");
    if (!out) return 2;
    fprintf(out, "%ld%c", (long)getpid(), 0);
    for (int i = 0; i < argc; ++i) fprintf(out, "%s%c", argv[i], 0);
    const char *value = getenv("WDTFD");
    int flags = value ? fcntl(atoi(value), F_GETFD) : -1;
    fprintf(out, "WDTFD=%s;flags=%d%c", value ? value : "", flags, 0);
    fclose(out);
    return 0;
}

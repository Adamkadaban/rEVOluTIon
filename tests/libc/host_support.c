/* Test doubles that need the host C library. Compiled against host headers. */
#include <errno.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jmp_buf abort_env;
static int abort_armed;

void host_fail(const char *file, int line, const char *expr)
{
    fprintf(stderr, "%s:%d: FAILED: %s\n", file, line, expr);
    exit(1);
}

void host_log(const char *s) { fputs(s, stdout); fputc('\n', stdout); }

void host_abort(void)
{
    if (!abort_armed) { fputs("unexpected abort()\n", stderr); exit(1); }
    longjmp(abort_env, 1);
}

int host_aborts(void (*fn)(void *), void *arg)
{
    int hit = 1;
    abort_armed = 1;
    if (!setjmp(abort_env)) { fn(arg); hit = 0; }
    abort_armed = 0;
    return hit;
}

long host_strtol(const char *s, int base, int *used, int *range)
{
    char *end;
    long v;
    errno = 0;
    v = strtol(s, &end, base);
    *used = (int)(end - s);
    *range = errno == ERANGE;
    return v;
}

unsigned long host_strtoul(const char *s, int base, int *used, int *range)
{
    char *end;
    unsigned long v;
    errno = 0;
    v = strtoul(s, &end, base);
    *used = (int)(end - s);
    *range = errno == ERANGE;
    return v;
}

int host_snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

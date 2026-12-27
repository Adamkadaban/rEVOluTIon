/* Test doubles that need the host C library. Compiled against host headers. */
#include <errno.h>
#include <math.h>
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

/* The host's math functions, in the order of the table in host_test.c. */
double host_math(int function, double x, double y)
{
    switch (function) {
    case 0: return sqrt(x);
    case 1: return cbrt(x);
    case 2: return exp(x);
    case 3: return exp2(x);
    case 4: return expm1(x);
    case 5: return log(x);
    case 6: return log2(x);
    case 7: return log10(x);
    case 8: return log1p(x);
    case 9: return sin(x);
    case 10: return cos(x);
    case 11: return tan(x);
    case 12: return asin(x);
    case 13: return acos(x);
    case 14: return atan(x);
    case 15: return sinh(x);
    case 16: return cosh(x);
    case 17: return tanh(x);
    case 18: return asinh(x);
    case 19: return acosh(x);
    case 20: return atanh(x);
    case 21: return erf(x);
    case 22: return erfc(x);
    case 23: return tgamma(x);
    case 24: return lgamma(x);
    case 25: return rint(x);
    case 26: return round(x);
    case 27: return floor(x);
    case 28: return ceil(x);
    case 29: return trunc(x);
    case 30: return pow(x, y);
    case 31: return atan2(x, y);
    case 32: return hypot(x, y);
    case 33: return fmod(x, y);
    case 34: return remainder(x, y);
    case 35: return nextafter(x, y);
    case 36: return fdim(x, y);
    default: return fma(x, y, -x * y);
    }
}

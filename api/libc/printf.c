/* printf family on top of nanoprintf (see nanoprintf.h for its license). */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

/* Build with -DEVO_PRINTF_FLOAT=0 to drop %f, %e and %g. */
#ifndef EVO_PRINTF_FLOAT
#define EVO_PRINTF_FLOAT 1
#endif

#define NANOPRINTF_IMPLEMENTATION
#define NANOPRINTF_VISIBILITY_STATIC
#define NANOPRINTF_USE_FIELD_WIDTH_FORMAT_SPECIFIERS 1
#define NANOPRINTF_USE_PRECISION_FORMAT_SPECIFIERS   1
#define NANOPRINTF_USE_FLOAT_FORMAT_SPECIFIERS       EVO_PRINTF_FLOAT
#define NANOPRINTF_USE_LARGE_FORMAT_SPECIFIERS       1
#define NANOPRINTF_USE_SMALL_FORMAT_SPECIFIERS       1
#define NANOPRINTF_USE_BINARY_FORMAT_SPECIFIERS      0
#define NANOPRINTF_USE_WRITEBACK_FORMAT_SPECIFIERS   0
#define NANOPRINTF_USE_ALT_FORM_FLAG                 1
/* 32 bits of working mantissa give only about nine correct digits. */
#define NANOPRINTF_CONVERSION_FLOAT_TYPE uint64_t
#include "nanoprintf.h"

int vsnprintf(char *__restrict buf, size_t size, const char *__restrict fmt,
              va_list ap)
{
    return npf_vsnprintf(buf, size, fmt, ap);
}

int snprintf(char *__restrict buf, size_t size, const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = npf_vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

int vsprintf(char *__restrict buf, const char *__restrict fmt, va_list ap)
{
    return npf_vsnprintf(buf, SIZE_MAX, fmt, ap);
}

int vasprintf(char **__restrict strp, const char *__restrict fmt, va_list ap)
{
    va_list copy;
    int n;
    char *buf;

    if (!strp) {
        errno = EINVAL;
        return -1;
    }
    *strp = NULL;
    va_copy(copy, ap);
    n = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (n < 0 || (size_t)n == SIZE_MAX) return -1;
    buf = malloc((size_t)n + 1);
    if (!buf) {
        errno = ENOMEM;
        return -1;
    }
    if (vsnprintf(buf, (size_t)n + 1, fmt, ap) < 0) {
        free(buf);
        return -1;
    }
    *strp = buf;
    return n;
}

int asprintf(char **__restrict strp, const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vasprintf(strp, fmt, ap);
    va_end(ap);
    return n;
}

int sprintf(char *__restrict buf, const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = npf_vsnprintf(buf, SIZE_MAX, fmt, ap);
    va_end(ap);
    return n;
}

static void console_out(int c, void *ctx)
{
    (void)ctx;
    __evo_console_putc((char)c);
}

int vprintf(const char *__restrict fmt, va_list ap)
{
    int n = npf_vpprintf(console_out, NULL, fmt, ap);
    __evo_console_end();
    return n;
}

int printf(const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vprintf(fmt, ap);
    va_end(ap);
    return n;
}

static void file_out(int c, void *f)
{
    fputc(c, f);
}

int vfprintf(FILE *__restrict f, const char *__restrict fmt, va_list ap)
{
    if (f == stdout || f == stderr) return vprintf(fmt, ap);
    int n = npf_vpprintf(file_out, f, fmt, ap);
    return ferror(f) ? -1 : n;
}

int fprintf(FILE *__restrict f, const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}

void perror(const char *s)
{
    const char *msg = strerror(errno);
    if (s && *s)
        printf("%s: %s\n", s, msg);
    else
        printf("%s\n", msg);
}

void evo_printf_at(int x, int y, u16 color, int scale, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    npf_vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    evo_api()->draw_text(x, y, buf, color, scale);
}

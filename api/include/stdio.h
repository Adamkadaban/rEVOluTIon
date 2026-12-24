#ifndef EVO_STDIO_H
#define EVO_STDIO_H

#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EOF (-1)

/* nanoprintf-backed: %e and %g use %f formatting, and out-of-range float
 * exponents print "err". There are no FILE streams. */
#define EVO_PRINTF_FMT(f, v) __attribute__((format(printf, f, v)))

int snprintf(char *__restrict buf, size_t size, const char *__restrict fmt, ...)
    EVO_PRINTF_FMT(3, 4);
int vsnprintf(char *__restrict buf, size_t size, const char *__restrict fmt,
              va_list ap) EVO_PRINTF_FMT(3, 0);
int sprintf(char *__restrict buf, const char *__restrict fmt, ...)
    EVO_PRINTF_FMT(2, 3);
int vsprintf(char *__restrict buf, const char *__restrict fmt, va_list ap)
    EVO_PRINTF_FMT(2, 0);
int asprintf(char **__restrict strp, const char *__restrict fmt, ...)
    EVO_PRINTF_FMT(2, 3);
int vasprintf(char **__restrict strp, const char *__restrict fmt, va_list ap)
    EVO_PRINTF_FMT(2, 0);

/* These write to the text console described in evo_runtime.h. There are no
 * FILE streams. */
int printf(const char *__restrict fmt, ...) EVO_PRINTF_FMT(1, 2);
int vprintf(const char *__restrict fmt, va_list ap) EVO_PRINTF_FMT(1, 0);
int puts(const char *s);
int putchar(int c);
void perror(const char *s);

#undef EVO_PRINTF_FMT

#ifdef __cplusplus
}
#endif

#endif

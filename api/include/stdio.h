#ifndef EVO_STDIO_H
#define EVO_STDIO_H

#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EOF (-1)

/* nanoprintf-backed: %e and %g use %f formatting, and out-of-range float
 * exponents print "err". */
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

/* These write to the text console described in evo_runtime.h. */
int printf(const char *__restrict fmt, ...) EVO_PRINTF_FMT(1, 2);
int vprintf(const char *__restrict fmt, va_list ap) EVO_PRINTF_FMT(1, 0);
int puts(const char *s);
int putchar(int c);
void perror(const char *s);

/* Files in the calculator's archive. Names have 1 to 8 letters or digits and
 * start with a letter; case does not matter. Files are always binary.
 *
 * Reading uses the archive directly and needs no RAM. A file that is open for
 * writing is kept in RAM, and stored by fclose(), fflush() or exit(). So check
 * the result of fclose(): ENOSPC means that the archive is full, and the old
 * file is still there. Every changed file that is stored uses new archive space
 * until EVOKER cleans up. An empty file is not stored.
 *
 * stdout and stderr are the text console. There is no stdin. */
typedef struct evo_file FILE;
typedef long fpos_t;

#define FOPEN_MAX 8
#define FILENAME_MAX 9
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

extern FILE *const stdout;
extern FILE *const stderr;
#define stdout stdout
#define stderr stderr

FILE *fopen(const char *__restrict name, const char *__restrict mode);
FILE *freopen(const char *__restrict name, const char *__restrict mode, FILE *__restrict f);
int fclose(FILE *f);
int fflush(FILE *f);
size_t fread(void *__restrict buf, size_t size, size_t count, FILE *__restrict f);
size_t fwrite(const void *__restrict buf, size_t size, size_t count, FILE *__restrict f);
int fgetc(FILE *f);
int getc(FILE *f);
int ungetc(int c, FILE *f);
char *fgets(char *__restrict buf, int size, FILE *__restrict f);
int fputc(int c, FILE *f);
int putc(int c, FILE *f);
int fputs(const char *__restrict s, FILE *__restrict f);
int fprintf(FILE *__restrict f, const char *__restrict fmt, ...) EVO_PRINTF_FMT(2, 3);
int vfprintf(FILE *__restrict f, const char *__restrict fmt, va_list ap) EVO_PRINTF_FMT(2, 0);
int fseek(FILE *f, long offset, int origin);
long ftell(FILE *f);
int fgetpos(FILE *__restrict f, fpos_t *__restrict position);
int fsetpos(FILE *f, const fpos_t *position);
void rewind(FILE *f);
int feof(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
int remove(const char *name);
int rename(const char *from, const char *to);

int sscanf(const char *__restrict s, const char *__restrict fmt, ...)
    __attribute__((format(scanf, 2, 3)));
int vsscanf(const char *__restrict s, const char *__restrict fmt, va_list ap)
    __attribute__((format(scanf, 2, 0)));
int fscanf(FILE *__restrict f, const char *__restrict fmt, ...)
    __attribute__((format(scanf, 2, 3)));
int vfscanf(FILE *__restrict f, const char *__restrict fmt, va_list ap)
    __attribute__((format(scanf, 2, 0)));

#undef EVO_PRINTF_FMT

#ifdef __cplusplus
}
#endif

#endif

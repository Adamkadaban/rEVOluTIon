#ifndef EVO_STDLIB_H
#define EVO_STDLIB_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX     0x7fff

typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef struct { long long quot, rem; } lldiv_t;

int       abs(int v);
long      labs(long v);
long long llabs(long long v);
div_t     div(int num, int den);
ldiv_t    ldiv(long num, long den);
lldiv_t   lldiv(long long num, long long den);

int             atoi(const char *s);
long            atol(const char *s);
long long       atoll(const char *s);
long            strtol(const char *__restrict s, char **__restrict end, int base);
unsigned long   strtoul(const char *__restrict s, char **__restrict end, int base);
long long       strtoll(const char *__restrict s, char **__restrict end, int base);
unsigned long long strtoull(const char *__restrict s, char **__restrict end,
                            int base);

double      atof(const char *s);
double      strtod(const char *__restrict s, char **__restrict end);
float       strtof(const char *__restrict s, char **__restrict end);
long double strtold(const char *__restrict s, char **__restrict end);

int  rand(void);
void srand(unsigned seed);

/* In-place, not stable, no recursion or allocation; O(n log n) worst case. */
void  qsort(void *base, size_t count, size_t size,
            int (*cmp)(const void *, const void *));
void *bsearch(const void *key, const void *base, size_t count, size_t size,
              int (*cmp)(const void *, const void *));

/* Results are 8-byte aligned. malloc(0) returns a unique pointer.
 * realloc(p, 0) frees p and returns NULL. Freeing a pointer that is not a live
 * allocation calls abort() when it is detected. */
void *malloc(size_t size);
void *calloc(size_t count, size_t size);
void *realloc(void *p, size_t size);
void  free(void *p);

/* exit() runs atexit() handlers and destructors; _Exit() and abort() do not.
 * All return control to the loader. abort() uses status 134. */
int  atexit(void (*fn)(void));
int  at_quick_exit(void (*fn)(void));
void exit(int status) __attribute__((noreturn));
void quick_exit(int status) __attribute__((noreturn));
void _Exit(int status) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif

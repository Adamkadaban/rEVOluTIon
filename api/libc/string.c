#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* GCC can turn the loops below into calls to the functions they implement. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("no-tree-loop-distribute-patterns")
#endif

typedef uint32_t __attribute__((may_alias)) word_t;

#define WORD_ALIGNED(p) (((uintptr_t)(p) & 3u) == 0)

void *memcpy(void *__restrict dst, const void *__restrict src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;

    if ((((uintptr_t)d ^ (uintptr_t)s) & 3u) == 0) {
        while (n && !WORD_ALIGNED(d)) { *d++ = *s++; n--; }
        while (n >= 4) {
            *(word_t *)(void *)d = *(const word_t *)(const void *)s;
            d += 4; s += 4; n -= 4;
        }
    }
    while (n--) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    int words = (((uintptr_t)d ^ (uintptr_t)s) & 3u) == 0;

    if ((uintptr_t)d - (uintptr_t)s >= n) {
        /* dst is below src or past its end: ascending order is safe. */
        if (words) {
            while (n && !WORD_ALIGNED(d)) { *d++ = *s++; n--; }
            while (n >= 4) {
                *(word_t *)(void *)d = *(const word_t *)(const void *)s;
                d += 4; s += 4; n -= 4;
            }
        }
        while (n--) *d++ = *s++;
    } else {
        d += n;
        s += n;
        if (words) {
            while (n && !WORD_ALIGNED(d)) { *--d = *--s; n--; }
            while (n >= 4) {
                d -= 4; s -= 4; n -= 4;
                *(word_t *)(void *)d = *(const word_t *)(const void *)s;
            }
        }
        while (n--) *--d = *--s;
    }
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    unsigned char *d = dst;
    uint32_t v = (unsigned char)c * 0x01010101u;

    while (n && !WORD_ALIGNED(d)) { *d++ = (unsigned char)c; n--; }
    while (n >= 4) { *(word_t *)(void *)d = v; d += 4; n -= 4; }
    while (n--) *d++ = (unsigned char)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = a, *q = b;
    for (; n; n--, p++, q++)
        if (*p != *q) return *p - *q;
    return 0;
}

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = s;
    for (; n; n--, p++)
        if (*p == (unsigned char)c) return (void *)(uintptr_t)p;
    return NULL;
}

void *memrchr(const void *s, int c, size_t n)
{
    const unsigned char *p = (const unsigned char *)s + n;
    while (n--)
        if (*--p == (unsigned char)c) return (void *)(uintptr_t)p;
    return NULL;
}

void *memccpy(void *__restrict dst, const void *__restrict src, int c, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    while (n--) {
        unsigned char v = *s++;
        *d++ = v;
        if (v == (unsigned char)c) return d;
    }
    return NULL;
}

void *mempcpy(void *__restrict dst, const void *__restrict src, size_t n)
{
    return (unsigned char *)memcpy(dst, src, n) + n;
}

void *memmem(const void *haystack, size_t haystack_len,
             const void *needle, size_t needle_len)
{
    const unsigned char *h = haystack;
    if (!needle_len) return (void *)(uintptr_t)h;
    if (haystack_len < needle_len) return NULL;
    for (size_t i = 0; i <= haystack_len - needle_len; i++)
        if (!memcmp(h + i, needle, needle_len))
            return (void *)(uintptr_t)(h + i);
    return NULL;
}

void *memrmem(const void *haystack, size_t haystack_len,
              const void *needle, size_t needle_len)
{
    const unsigned char *h = haystack;
    if (!needle_len) return (void *)(uintptr_t)(h + haystack_len);
    if (haystack_len < needle_len) return NULL;
    size_t i = haystack_len - needle_len;
    for (;;) {
        if (!memcmp(h + i, needle, needle_len))
            return (void *)(uintptr_t)(h + i);
        if (!i--) break;
    }
    return NULL;
}

void bzero(void *s, size_t n)
{
    memset(s, 0, n);
}

void swab(const void *__restrict src, void *__restrict dst, ptrdiff_t n)
{
    const unsigned char *s = src;
    unsigned char *d = dst;
    while (n >= 2) {
        unsigned char a = s[0], b = s[1];
        d[0] = b;
        d[1] = a;
        s += 2;
        d += 2;
        n -= 2;
    }
}

size_t strlen(const char *s)
{
    const char *p = s;
    while (*p) p++;
    return (size_t)(p - s);
}

size_t strnlen(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n]) n++;
    return n;
}

char *strcpy(char *__restrict dst, const char *__restrict src)
{
    char *d = dst;
    while ((*d++ = *src++)) { }
    return dst;
}

char *strncpy(char *__restrict dst, const char *__restrict src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = 0;
    return dst;
}

char *stpcpy(char *__restrict dst, const char *__restrict src)
{
    while ((*dst++ = *src++)) { }
    return dst - 1;
}

char *stpncpy(char *__restrict dst, const char *__restrict src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    char *end = dst + i;
    for (; i < n; i++) dst[i] = 0;
    return end;
}

char *strcat(char *__restrict dst, const char *__restrict src)
{
    strcpy(dst + strlen(dst), src);
    return dst;
}

char *strncat(char *__restrict dst, const char *__restrict src, size_t n)
{
    char *d = dst + strlen(dst);
    while (n-- && *src) *d++ = *src++;
    *d = 0;
    return dst;
}

size_t strlcpy(char *__restrict dst, const char *__restrict src, size_t size)
{
    size_t len = strlen(src);
    if (size) {
        size_t n = len < size ? len : size - 1;
        memcpy(dst, src, n);
        dst[n] = 0;
    }
    return len;
}

size_t strlcat(char *__restrict dst, const char *__restrict src, size_t size)
{
    size_t used = strnlen(dst, size);
    return used + strlcpy(dst + used, src, size - used);
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b || !*a) return (unsigned char)*a - (unsigned char)*b;
    return 0;
}

char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c) return (char *)(uintptr_t)s;
        if (!*s) return NULL;
    }
}

char *strrchr(const char *s, int c)
{
    const char *found = NULL;
    do {
        if (*s == (char)c) found = s;
    } while (*s++);
    return (char *)(uintptr_t)found;
}

char *strchrnul(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c || !*s) return (char *)(uintptr_t)s;
    }
}

char *strstr(const char *haystack, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return (char *)(uintptr_t)haystack;
    for (; (haystack = strchr(haystack, *needle)) != NULL; haystack++)
        if (strncmp(haystack, needle, n) == 0) return (char *)(uintptr_t)haystack;
    return NULL;
}

char *strrstr(const char *haystack, const char *needle)
{
    const char *found = NULL, *p = haystack;
    if (!*needle) return (char *)(uintptr_t)(haystack + strlen(haystack));
    while ((p = strstr(p, needle)) != NULL) {
        found = p;
        p++;
    }
    return (char *)(uintptr_t)found;
}

static int fold(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

int strcasecmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int ca = fold((unsigned char)*a), cb = fold((unsigned char)*b);
        if (ca != cb || !ca) return ca - cb;
    }
}

int strncasecmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        int ca = fold((unsigned char)*a), cb = fold((unsigned char)*b);
        if (ca != cb || !ca) return ca - cb;
    }
    return 0;
}

char *strcasestr(const char *haystack, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return (char *)(uintptr_t)haystack;
    for (; *haystack; haystack++)
        if (strncasecmp(haystack, needle, n) == 0)
            return (char *)(uintptr_t)haystack;
    return NULL;
}

int strcoll(const char *a, const char *b)
{
    return strcmp(a, b);
}

size_t strxfrm(char *__restrict dst, const char *__restrict src, size_t n)
{
    return strlcpy(dst, src, n);
}

size_t strspn(const char *s, const char *accept)
{
    size_t n = 0;
    while (s[n] && strchr(accept, s[n])) n++;
    return n;
}

size_t strcspn(const char *s, const char *reject)
{
    size_t n = 0;
    while (s[n] && !strchr(reject, s[n])) n++;
    return n;
}

char *strpbrk(const char *s, const char *accept)
{
    s += strcspn(s, accept);
    return *s ? (char *)(uintptr_t)s : NULL;
}

char *strtok_r(char *__restrict s, const char *__restrict delim,
               char **__restrict save)
{
    char *end;
    if (!s) s = *save;
    if (!s) return NULL;
    s += strspn(s, delim);
    if (!*s) { *save = NULL; return NULL; }
    end = s + strcspn(s, delim);
    if (*end) *end++ = 0;
    else end = NULL;
    *save = end;
    return s;
}

char *strtok(char *__restrict s, const char *__restrict delim)
{
    static char *save;
    return strtok_r(s, delim, &save);
}

char *strsep(char **__restrict s, const char *__restrict delim)
{
    char *start, *end;
    if (!s || !*s) return NULL;
    start = *s;
    end = start + strcspn(start, delim);
    if (*end) {
        *end = 0;
        *s = end + 1;
    } else {
        *s = NULL;
    }
    return start;
}

char *strndup(const char *s, size_t n)
{
    size_t len = strnlen(s, n);
    char *p = malloc(len + 1);
    if (p) {
        memcpy(p, s, len);
        p[len] = 0;
    }
    return p;
}

char *strdup(const char *s)
{
    return strndup(s, strlen(s));
}

char *strerror(int err)
{
    const char *s;
    switch (err) {
    case 0:      s = "No error"; break;
    case ENOENT: s = "No such file"; break;
    case EIO:    s = "I/O error"; break;
    case EBADF:  s = "Bad file handle"; break;
    case ENOMEM: s = "Out of memory"; break;
    case EBUSY:  s = "Busy"; break;
    case EEXIST: s = "File exists"; break;
    case EINVAL: s = "Invalid argument"; break;
    case EMFILE: s = "Too many open files"; break;
    case ENOSPC: s = "No space left"; break;
    case EDOM:   s = "Domain error"; break;
    case ERANGE: s = "Result out of range"; break;
    case ENOSYS: s = "Not supported"; break;
    case EILSEQ: s = "Illegal byte sequence"; break;
    default:     s = "Unknown error"; break;
    }
    return (char *)(uintptr_t)s;
}

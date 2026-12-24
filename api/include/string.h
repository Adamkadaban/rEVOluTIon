#ifndef EVO_STRING_H
#define EVO_STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void  *memcpy(void *__restrict dst, const void *__restrict src, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
void  *memset(void *dst, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
void  *memchr(const void *s, int c, size_t n);
void  *memrchr(const void *s, int c, size_t n);
void  *memccpy(void *__restrict dst, const void *__restrict src, int c, size_t n);
void  *mempcpy(void *__restrict dst, const void *__restrict src, size_t n);
void  *memmem(const void *haystack, size_t haystack_len,
              const void *needle, size_t needle_len);
void  *memrmem(const void *haystack, size_t haystack_len,
               const void *needle, size_t needle_len);
void   bzero(void *s, size_t n);
void   swab(const void *__restrict src, void *__restrict dst, ptrdiff_t n);

size_t strlen(const char *s);
size_t strnlen(const char *s, size_t max);
char  *strcpy(char *__restrict dst, const char *__restrict src);
char  *strncpy(char *__restrict dst, const char *__restrict src, size_t n);
char  *stpcpy(char *__restrict dst, const char *__restrict src);
char  *stpncpy(char *__restrict dst, const char *__restrict src, size_t n);
char  *strcat(char *__restrict dst, const char *__restrict src);
char  *strncat(char *__restrict dst, const char *__restrict src, size_t n);
size_t strlcpy(char *__restrict dst, const char *__restrict src, size_t size);
size_t strlcat(char *__restrict dst, const char *__restrict src, size_t size);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);
char  *strchrnul(const char *s, int c);
char  *strstr(const char *haystack, const char *needle);
char  *strrstr(const char *haystack, const char *needle);
char  *strcasestr(const char *haystack, const char *needle);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
int    strcoll(const char *a, const char *b);
size_t strxfrm(char *__restrict dst, const char *__restrict src, size_t n);
size_t strspn(const char *s, const char *accept);
size_t strcspn(const char *s, const char *reject);
char  *strpbrk(const char *s, const char *accept);
char  *strtok(char *__restrict s, const char *__restrict delim);
char  *strtok_r(char *__restrict s, const char *__restrict delim,
                char **__restrict save);
char  *strsep(char **__restrict s, const char *__restrict delim);
char  *strdup(const char *s);
char  *strndup(const char *s, size_t n);
char  *strerror(int err);

#ifdef __cplusplus
}
#endif

#endif

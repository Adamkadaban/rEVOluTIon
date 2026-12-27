#include <stdint.h>
#include <string.h>
#include <wchar.h>

size_t wcslen(const wchar_t *s) { size_t n = 0; while (s[n]) n++; return n; }

int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b) return *a < *b ? -1 : 1;
        if (!*a) break;
    }
    return 0;
}
int wcscmp(const wchar_t *a, const wchar_t *b) { return wcsncmp(a, b, SIZE_MAX); }

wchar_t *wmemcpy(wchar_t *__restrict to, const wchar_t *__restrict from, size_t n) { return memcpy(to, from, n * sizeof *to); }
wchar_t *wmemmove(wchar_t *to, const wchar_t *from, size_t n) { return memmove(to, from, n * sizeof *to); }
wchar_t *wmemset(wchar_t *s, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) s[i] = c; return s; }
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n)
{
    for (; n; n--, s++) if (*s == c) return (wchar_t *)(uintptr_t)s;
    return NULL;
}
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++) if (*a != *b) return *a < *b ? -1 : 1;
    return 0;
}

wchar_t *wcscpy(wchar_t *__restrict to, const wchar_t *__restrict from) { return wmemcpy(to, from, wcslen(from) + 1); }
wchar_t *wcscat(wchar_t *__restrict to, const wchar_t *__restrict from) { wcscpy(to + wcslen(to), from); return to; }
wchar_t *wcsncpy(wchar_t *__restrict to, const wchar_t *__restrict from, size_t n)
{
    size_t i = 0;
    for (; i < n && from[i]; i++) to[i] = from[i];
    wmemset(to + i, 0, n - i);
    return to;
}
wchar_t *wcschr(const wchar_t *s, wchar_t c) { return wmemchr(s, c, wcslen(s) + 1); }
wchar_t *wcsrchr(const wchar_t *s, wchar_t c)
{
    for (size_t n = wcslen(s) + 1; n--;) if (s[n] == c) return (wchar_t *)(uintptr_t)(s + n);
    return NULL;
}
wchar_t *wcsstr(const wchar_t *s, const wchar_t *part)
{
    size_t n = wcslen(part);
    for (;; s++) {
        if (!wcsncmp(s, part, n)) return (wchar_t *)(uintptr_t)s;
        if (!*s) return NULL;
    }
}
wint_t btowc(int c) { return c >= 0 && c < 128 ? (wint_t)c : WEOF; }
int wctob(wint_t c) { return c < 128 ? (int)c : -1; }

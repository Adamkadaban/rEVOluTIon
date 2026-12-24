#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>

int errno;

int abs(int v)              { return v < 0 ? -v : v; }
long labs(long v)           { return v < 0 ? -v : v; }
long long llabs(long long v) { return v < 0 ? -v : v; }

div_t div(int num, int den)
{
    div_t r;
    r.quot = num / den;
    r.rem = num % den;
    return r;
}

ldiv_t ldiv(long num, long den)
{
    ldiv_t r;
    r.quot = num / den;
    r.rem = num % den;
    return r;
}

lldiv_t lldiv(long long num, long long den)
{
    lldiv_t r;
    r.quot = num / den;
    r.rem = num % den;
    return r;
}

static int digit_value(char c)
{
    int u = (unsigned char)c;
    if (isdigit(u)) return u - '0';
    if (isalpha(u)) return tolower(u) - 'a' + 10;
    return 99;
}

/* Parse sign, prefix and digits. The magnitude saturates at ULLONG_MAX with
 * *overflow set; the caller applies the sign and its own range. */
static unsigned long long parse(const char *s, char **end, int base,
                                int *negative, int *overflow)
{
    const char *p = s, *stop = s;
    unsigned long long v = 0;

    *negative = *overflow = 0;
    if (base < 0 || base == 1 || base > 36) {
        errno = EINVAL;
        goto done;
    }
    while (isspace((unsigned char)*p)) p++;
    if (*p == '-' || *p == '+') *negative = *p++ == '-';

    /* "0x" is a prefix only before a hex digit; otherwise the "0" is the
     * number and parsing stops at the 'x'. */
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] | 32) == 'x' &&
        digit_value(p[2]) < 16) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = *p == '0' ? 8 : 10;
    }

    for (int d; (d = digit_value(*p)) < base; stop = ++p) {
        if (v > (ULLONG_MAX - (unsigned long long)d) / (unsigned long long)base)
            *overflow = 1;
        else
            v = v * (unsigned long long)base + (unsigned long long)d;
    }
    if (*overflow) v = ULLONG_MAX;
done:
    if (end) *end = (char *)(uintptr_t)stop;
    return v;
}

unsigned long long strtoull(const char *__restrict s, char **__restrict end,
                            int base)
{
    int negative, overflow;
    unsigned long long v = parse(s, end, base, &negative, &overflow);
    if (overflow) {
        errno = ERANGE;
        return ULLONG_MAX;
    }
    return negative ? 0ULL - v : v;
}

unsigned long strtoul(const char *__restrict s, char **__restrict end, int base)
{
    int negative, overflow;
    unsigned long long v = parse(s, end, base, &negative, &overflow);
    if (overflow || v > ULONG_MAX) {
        errno = ERANGE;
        return ULONG_MAX;
    }
    unsigned long u = (unsigned long)v;
    return negative ? 0UL - u : u;
}

long long strtoll(const char *__restrict s, char **__restrict end, int base)
{
    int negative, overflow;
    unsigned long long v = parse(s, end, base, &negative, &overflow);
    unsigned long long limit = (unsigned long long)LLONG_MAX +
                               (unsigned long long)negative;
    if (overflow || v > limit) {
        errno = ERANGE;
        return negative ? LLONG_MIN : LLONG_MAX;
    }
    return (long long)(negative ? 0ULL - v : v);
}

long strtol(const char *__restrict s, char **__restrict end, int base)
{
    int negative, overflow;
    unsigned long long v = parse(s, end, base, &negative, &overflow);
    unsigned long long limit = (unsigned long long)LONG_MAX +
                               (unsigned long long)negative;
    if (overflow || v > limit) {
        errno = ERANGE;
        return negative ? LONG_MIN : LONG_MAX;
    }
    return (long)(negative ? 0ULL - v : v);
}

long long atoll(const char *s) { return strtoll(s, NULL, 10); }
long atol(const char *s) { return strtol(s, NULL, 10); }
int atoi(const char *s)  { return (int)strtol(s, NULL, 10); }

intmax_t strtoimax(const char *__restrict s, char **__restrict end, int base)
{
    return (intmax_t)strtoll(s, end, base);
}

uintmax_t strtoumax(const char *__restrict s, char **__restrict end, int base)
{
    return (uintmax_t)strtoull(s, end, base);
}

intmax_t imaxabs(intmax_t v) { return v < 0 ? -v : v; }

imaxdiv_t imaxdiv(intmax_t num, intmax_t den)
{
    imaxdiv_t r;
    r.quot = num / den;
    r.rem = num % den;
    return r;
}

static uint32_t rand_state = 1;

void srand(unsigned seed) { rand_state = seed; }

int rand(void)
{
    rand_state = rand_state * 1103515245u + 12345u;
    return (int)((rand_state >> 16) & RAND_MAX);
}

static void swap_bytes(unsigned char *a, unsigned char *b, size_t n)
{
    while (n--) {
        unsigned char t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

/* Heapsort: needs no extra stack, which is small on the calculator. */
void qsort(void *base, size_t count, size_t size,
           int (*cmp)(const void *, const void *))
{
    unsigned char *a = base;
    size_t start = count / 2, end = count;

    if (count < 2 || !size) return;
    while (end > 1) {
        size_t root, child;
        if (start) {
            start--;                            /* still building the heap */
        } else {
            end--;                              /* move the maximum out */
            swap_bytes(a, a + end * size, size);
        }
        for (root = start; (child = 2 * root + 1) < end; root = child) {
            if (child + 1 < end &&
                cmp(a + child * size, a + (child + 1) * size) < 0)
                child++;
            if (cmp(a + root * size, a + child * size) >= 0) break;
            swap_bytes(a + root * size, a + child * size, size);
        }
    }
}

void *bsearch(const void *key, const void *base, size_t count, size_t size,
              int (*cmp)(const void *, const void *))
{
    const unsigned char *a = base;
    while (count) {
        const unsigned char *mid = a + (count / 2) * size;
        int c = cmp(key, mid);
        if (c == 0) return (void *)(uintptr_t)mid;
        if (c > 0) {
            a = mid + size;
            count -= count / 2 + 1;
        } else {
            count /= 2;
        }
    }
    return NULL;
}

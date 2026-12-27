/* Decimal text to floating point. Up to 15 digits and small exponents are exact;
 * longer numbers can be off in the last place. No hexadecimal floats. */
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static double scale(double v, int exponent)
{
    static const double powers[] = { 1e1, 1e2, 1e4, 1e8, 1e16, 1e32, 1e64, 1e128, 1e256 };
    static const double small[] = {
        1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14,
        1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
    };
    int negative = exponent < 0;
    unsigned e = (unsigned)(negative ? -exponent : exponent);
    if (e <= 22) return negative ? v / small[e] : v * small[e];
    if (e > 400) return negative ? 0.0 : v * __builtin_inf();
    for (unsigned i = 9; i-- > 0;)
        for (; e >= 1u << i; e -= 1u << i) v = negative ? v / powers[i] : v * powers[i];
    return v;
}

static const char *match(const char *s, const char *word)
{
    while (*word) if (tolower((unsigned char)*s++) != *word++) return NULL;
    return s;
}

double strtod(const char *__restrict s, char **__restrict end)
{
    const char *p = s, *stop = s, *rest;
    uint64_t digits = 0;
    int negative = 0, exponent = 0, any = 0, point = 0;
    double v = 0;

    while (isspace((unsigned char)*p)) p++;
    if (*p == '-' || *p == '+') negative = *p++ == '-';
    if ((rest = match(p, "inf"))) {
        const char *longer = match(rest, "inity");
        stop = longer ? longer : rest;
        v = __builtin_inf();
        goto done;
    }
    if ((rest = match(p, "nan"))) {
        stop = rest;
        v = __builtin_nan("");
        goto done;
    }
    for (;; p++) {
        if (isdigit((unsigned char)*p)) {
            any = 1;
            if (digits < UINT64_MAX / 10 - 1) {
                digits = digits * 10 + (unsigned)(*p - '0');
                exponent -= point;
            } else if (!point && exponent < INT_MAX / 2) {
                exponent++;
            }
        } else if (*p == '.' && !point) {
            point = 1;
        } else {
            break;
        }
    }
    if (!any) goto done;
    stop = p;
    if ((*p | 32) == 'e') {
        int down = p[1] == '-', e = 0;
        p += 1 + (down || p[1] == '+');
        if (isdigit((unsigned char)*p)) {
            for (; isdigit((unsigned char)*p); p++) if (e < 100000) e = e * 10 + *p - '0';
            exponent += down ? -e : e;
            stop = p;
        }
    }
    if (digits) {
        v = scale((double)digits, exponent);
        if (v == 0 || v > 1.7976931348623157e308) errno = ERANGE;
    }
done:
    if (end) *end = (char *)(uintptr_t)stop;
    return negative ? -v : v;
}

float strtof(const char *__restrict s, char **__restrict end)
{
    double v = strtod(s, end);
    float f = (float)v;
    if ((f == 0 && v != 0) || (__builtin_isinf(f) && !__builtin_isinf(v))) errno = ERANGE;
    return f;
}

long double strtold(const char *__restrict s, char **__restrict end) { return strtod(s, end); }
double atof(const char *s) { return strtod(s, NULL); }

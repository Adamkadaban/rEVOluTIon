/* Double-precision math. Results are good to a few units in the last place, apart
 * from huge arguments of trigonometric functions and the gamma functions. The float
 * versions of the rarer functions are computed here as well and rounded. */
#include <limits.h>
#include <math.h>
#include <stdint.h>

typedef union { double d; uint64_t u; } bits_t;

#define SIGN 0x8000000000000000ULL
#define LN2_HI 6.93147180369123816490e-01      /* the low 32 bits are zero */
#define LN2_LO 1.90821492927058770002e-10
#define PIO2_1 1.57079632673412561417e+00      /* 33 bits of pi/2, and what is left */
#define PIO2_2 6.07710050630396597660e-11
#define PIO2_3 2.02226624879595063154e-21

double ldexp(double x, int n)
{
    if (x == 0 || !isfinite(x)) return x;
    for (; n > 1023; n -= 1023) { x *= 0x1p1023; if (!isfinite(x)) return x; }
    for (; n < -1022; n += 969) { x *= 0x1p-969; if (x == 0) return x; }
    return x * (bits_t){ .u = (uint64_t)(n + 1023) << 52 }.d;
}

double frexp(double x, int *exponent)
{
    bits_t v = { x };
    *exponent = 0;
    if (x == 0 || !isfinite(x)) return x;
    if (!(v.u << 1 >> 53)) { v.d *= 0x1p54; *exponent = -54; }
    *exponent += (int)(v.u << 1 >> 53) - 1022;
    v.u = (v.u & ~(0x7FFULL << 52)) | 1022ULL << 52;
    return v.d;
}

double scalbn(double x, int n) { return ldexp(x, n); }
double scalbln(double x, long n) { return ldexp(x, n > 10000 ? 10000 : n < -10000 ? -10000 : (int)n); }

int ilogb(double x)
{
    int e;
    if (x == 0 || isnan(x)) return FP_ILOGB0;
    if (isinf(x)) return INT_MAX;
    frexp(x, &e);
    return e - 1;
}

double logb(double x)
{
    if (x == 0) return -INFINITY;
    return isfinite(x) ? ilogb(x) : x * x;
}

/* Rounding. */
double rint(double x)
{
    double t = fabs(x);
    if (!(t < 0x1p52)) return x;
    volatile double shifted = t + 0x1p52;       /* rounds to even */
    return copysign(shifted - 0x1p52, x);
}
double nearbyint(double x) { return rint(x); }
double roundeven(double x) { return rint(x); }
long lrint(double x) { return (long)rint(x); }
long long llrint(double x) { return (long long)rint(x); }
long long llround(double x) { return (long long)round(x); }

double modf(double x, double *whole)
{
    *whole = trunc(x);
    return copysign(isinf(x) ? 0 : x - *whole, x);
}

double nextafter(double x, double y)
{
    bits_t v = { x };
    if (isnan(x) || isnan(y)) return NAN;
    if (x == y) return y;
    if (x == 0) return copysign(0x1p-1074, y);
    if ((x < y) == (x > 0)) v.u++; else v.u--;
    return v.d;
}
double nextup(double x) { return isinf(x) && x > 0 ? x : nextafter(x, INFINITY); }
double nextdown(double x) { return isinf(x) && x < 0 ? x : nextafter(x, -INFINITY); }

float nextafterf(float x, float y)
{
    union { float f; uint32_t u; } v = { x };
    if (isnan(x) || isnan(y)) return NAN;
    if (x == y) return y;
    if (x == 0) return copysignf(0x1p-149f, y);
    if ((x < y) == (x > 0)) v.u++; else v.u--;
    return v.f;
}

double nan(const char *tag) { (void)tag; return NAN; }
double fdim(double x, double y) { return isnan(x) || isnan(y) ? NAN : x > y ? x - y : 0; }

/* Remainder by long division, which is exact. The low bits of the quotient go to *q. */
static double divide(double x, double y, unsigned *q)
{
    int ex, ey;
    bits_t a = { frexp(fabs(x), &ex) }, b = { frexp(fabs(y), &ey) };
    uint64_t r = (a.u & ((1ULL << 52) - 1)) | 1ULL << 52, d = (b.u & ((1ULL << 52) - 1)) | 1ULL << 52;
    unsigned quotient = 0;
    if (x == 0 || ex < ey) { *q = 0; return fabs(x); }
    for (int n = ex - ey;; n--) {
        quotient <<= 1;
        if (r >= d) { r -= d; quotient |= 1; }
        if (!n || !r) { quotient = n < 32 ? quotient << n : 0; break; }
        r <<= 1;
    }
    *q = quotient;
    return ldexp((double)r, ey - 53);
}

double fmod(double x, double y)
{
    unsigned q;
    if (isnan(x) || isnan(y) || isinf(x) || y == 0) return NAN;
    return isinf(y) ? x : copysign(divide(x, y, &q), x);
}
float fmodf(float x, float y) { return (float)fmod(x, y); }

double remquo(double x, double y, int *quotient)
{
    unsigned q = 0;
    *quotient = 0;
    if (isnan(x) || isnan(y) || isinf(x) || y == 0) return NAN;
    if (isinf(y)) return x;
    double r = divide(x, y, &q), size = fabs(y), rest = size - r;
    if (r > rest || (r == rest && (q & 1))) { r = -rest; q++; }
    *quotient = (int)(q & 0x7FFFFFFF);
    if (signbit(x) != signbit(y)) *quotient = -*quotient;
    return signbit(x) ? -r : r;
}
double remainder(double x, double y) { int q; return remquo(x, y, &q); }

/* x * y + z with one rounding: add the rounding errors of the product and the sum. */
double fma(double x, double y, double z)
{
    int ex, ey;
    if (!isfinite(x) || !isfinite(y) || x == 0 || y == 0) return x * y + z;
    if (!isfinite(z)) return z;
    x = frexp(x, &ex);
    y = frexp(y, &ey);
    double c = ldexp(z, -ex - ey), p = x * y;
    if (isinf(c)) return z;
    double a = x * 134217729.0, b = y * 134217729.0;
    double xh = a - (a - x), yh = b - (b - y), xl = x - xh, yl = y - yh;
    double error = ((xh * yh - p) + xh * yl + xl * yh) + xl * yl;
    double sum = p + c, t = sum - p;
    return ldexp(sum + (((p - (sum - t)) + (c - t)) + error), ex + ey);
}

/* Exponentials and logarithms. */
static double exp_small(double r)               /* e^r - 1 for |r| < 0.35 */
{
    double sum = 0;
    for (int n = 14; n > 1; n--) sum = (sum + 1) * r / n;
    return (sum + 1) * r;
}

/* e^(hi + lo) */
static double exp_sum(double hi, double lo)
{
    if (hi > 709.79) return hi > 0 && isinf(hi) ? hi : INFINITY;
    if (hi < -745.14) return 0;
    double k = rint(hi * M_LOG2E);
    return ldexp(1 + exp_small((hi - k * LN2_HI) - k * LN2_LO + lo), (int)k);
}

double exp(double x) { return isnan(x) ? x : exp_sum(x, 0); }
double expm1(double x) { return fabs(x) < 0.35 ? (x == 0 ? x : exp_small(x)) : exp(x) - 1; }

double exp2(double x)
{
    if (isnan(x)) return x;
    if (x >= 1024) return INFINITY;
    if (x < -1080) return 0;
    double k = rint(x);
    return ldexp(1 + exp_small((x - k) * M_LN2), (int)k);
}

/* log(1 + f) for 1 + f between sqrt(1/2) and sqrt(2) */
static double log_near(double f)
{
    double s = f / (2 + f), z = s * s, sum = 0;
    for (int n = 21; n > 1; n -= 2) sum = (sum + 1.0 / n) * z;
    return f - s * (f - 2 * sum);
}

double log(double x)
{
    int e;
    if (isnan(x) || (isinf(x) && x > 0)) return x;
    if (x == 0) return -INFINITY;
    if (x < 0) return NAN;
    double m = frexp(x, &e);
    if (m < M_SQRT1_2) { m *= 2; e--; }
    return e * LN2_HI + (log_near(m - 1) + e * LN2_LO);
}

double log1p(double x)
{
    if (x > -0.29 && x < 0.41) return x == 0 ? x : log_near(x);
    double u = 1 + x;
    return isfinite(u) && u > 0 ? log(u) + (x - (u - 1)) / u : log(u);
}

double log2(double x)
{
    int e;
    if (!(x > 0) || isinf(x)) return log(x);
    double m = frexp(x, &e);
    if (m < M_SQRT1_2) { m *= 2; e--; }
    return e + log_near(m - 1) * M_LOG2E;
}

double log10(double x)
{
    double y = log(x) * M_LOG10E, n = rint(y);
    /* Exact for powers of ten, which people look at. */
    if (n > 0 && n < 23 && fabs(y - n) < 1e-12) {
        double p = 1;
        for (int i = 0; i < (int)n; i++) p *= 10;
        if (p == x) return n;
    }
    return y;
}

double sqrt(double x)
{
    int e;
    if (!(x > 0) || isinf(x)) return x == 0 || isnan(x) || x > 0 ? x : NAN;
    double m = frexp(x, &e) * 2;                /* 1 to 4, with an even exponent */
    if (--e & 1) { m *= 2; e--; }
    /* One bit at a time, and one more than needed for rounding. */
    uint64_t v = (uint64_t)(m * 0x1p52), root = 0, rest = 0;
    for (int i = 0; i < 54; i++) {
        rest = rest << 2 | (i < 27 ? v >> (52 - 2 * i) & 3 : 0);
        root <<= 1;
        if (rest > 2 * root) { rest -= 2 * root + 1; root++; }
    }
    return ldexp((double)((root + 1) >> 1), e / 2 - 52);
}

double cbrt(double x)
{
    int e;
    if (x == 0 || !isfinite(x)) return x;
    double m = frexp(fabs(x), &e);
    while (e % 3) { m *= 0.5; e++; }
    double y = 0.5 + 0.5 * m;
    for (int i = 0; i < 6; i++) y -= (y * y * y - m) / (3 * y * y);
    return copysign(ldexp(y, e / 3), x);
}

double hypot(double x, double y)
{
    int e;
    x = fabs(x); y = fabs(y);
    if (isinf(x) || isinf(y)) return INFINITY;
    if (isnan(x) || isnan(y)) return NAN;
    if (x < y) { double t = x; x = y; y = t; }
    if (y == 0) return x;
    x = frexp(x, &e);
    y = ldexp(y, -e);
    return ldexp(sqrt(x * x + y * y), e);
}

double pow(double x, double y)
{
    double whole = rint(y), size = fabs(x);
    int integer = whole == y, odd = integer && fabs(y) < 0x1p53 && fmod(y, 2) != 0;
    if (y == 0 || x == 1) return 1;
    if (isnan(x) || isnan(y)) return NAN;
    if (isinf(y)) return size == 1 ? 1 : (size > 1) == (y > 0) ? INFINITY : 0;
    if (x < 0 && !integer && isfinite(x)) return NAN;
    double r;
    if (size == 0 || isinf(size)) {
        r = (size == 0) == (y < 0) ? INFINITY : 0;
    } else if (integer && fabs(y) <= 64) {
        double base = size;
        r = 1;
        for (unsigned n = (unsigned)fabs(y); n; n >>= 1, base *= base) if (n & 1) r *= base;
        r = y < 0 ? 1 / r : r;
        if (r == 0 || isinf(r)) goto general;
    } else {
general:;
        /* y * log(x) with the rounding errors of the products */
        int e;
        double m = frexp(size, &e);
        if (m < M_SQRT1_2) { m *= 2; e--; }
        double l = log_near(m - 1), hi = e * LN2_HI + l, lo = (e * LN2_HI - hi) + l + e * LN2_LO;
        double p = y * hi;
        r = fabs(p) > 1000 ? (p > 0 ? INFINITY : 0) : exp_sum(p, fma(y, hi, -p) + y * lo);
    }
    return signbit(x) && odd ? -r : r;
}

/* Trigonometry. */
static double sin_near(double r)
{
    double z = -r * r, sum = 0;
    for (int n = 18; n > 1; n -= 2) sum = (sum + 1) * z / (n * (n + 1));
    return r + r * sum;
}
static double cos_near(double r)
{
    double z = -r * r, sum = 0;
    for (int n = 18; n > 0; n -= 2) sum = (sum + 1) * z / (n * (n - 1));
    return 1 + sum;
}

/* The sine of x + quarter * pi/2 */
static double sine(double x, int quarter)
{
    if (!isfinite(x)) return NAN;
    double k = rint(x * M_2_PI), r = ((x - k * PIO2_1) - k * PIO2_2) - k * PIO2_3;
    int n = ((int)fmod(k, 4) + quarter) & 3;
    double v = n & 1 ? cos_near(r) : sin_near(r);
    return n & 2 ? -v : v;
}
double sin(double x) { return x == 0 ? x : sine(x, 0); }
double cos(double x) { return sine(x, 1); }
double tan(double x) { return x == 0 ? x : sine(x, 0) / sine(x, 1); }

double sinpi(double x)
{
    if (!isfinite(x)) return NAN;
    double k = rint(2 * x), r = (x - k / 2) * M_PI;
    int n = (int)fmod(k, 4) & 3;
    double v = n & 1 ? cos_near(r) : sin_near(r);
    return n & 2 ? -v : v == 0 ? copysign(0, x) : v;
}
double cospi(double x) { return isfinite(x) ? sinpi(fmod(fabs(x), 2) + 0.5) : NAN; }
double tanpi(double x) { return sinpi(x) / cospi(x); }

double atan(double x)
{
    double a = fabs(x), base = 0;
    if (isnan(x) || x == 0) return x;
    if (a > 2.414213562373095) { base = M_PI_2; a = -1 / a; }
    else if (a > 0.4142135623730950) { base = M_PI_4; a = (a - 1) / (a + 1); }
    a /= 1 + sqrt(1 + a * a);                   /* half the angle */
    double z = -a * a, sum = 0;
    for (int n = 25; n > 1; n -= 2) sum = (sum + 1.0 / n) * z;
    return copysign(base + 2 * (a + a * sum), x);
}

double atan2(double y, double x)
{
    if (isnan(x) || isnan(y)) return NAN;
    if (y == 0) return signbit(x) ? copysign(M_PI, y) : y;
    if (isinf(x)) {
        double a = isinf(y) ? M_PI_4 : 0;
        return copysign(x > 0 ? a : M_PI - a, y);
    }
    if (x == 0 || isinf(y)) return copysign(M_PI_2, y);
    double a = atan(fabs(y / x));
    return copysign(x < 0 ? M_PI - a : a, y);
}

double asin(double x) { return fabs(x) <= 1 ? (x == 0 ? x : atan2(x, sqrt((1 - x) * (1 + x)))) : NAN; }
double acos(double x) { return fabs(x) <= 1 ? 2 * atan2(sqrt(1 - x), sqrt(1 + x)) : NAN; }

/* Hyperbolic functions. */
double sinh(double x)
{
    double a = fabs(x);
    if (a > 700) { double h = exp(a / 2); return copysign(h / 2 * h, x); }
    double t = expm1(a);
    return x == 0 ? x : copysign((t + t / (t + 1)) / 2, x);
}
double cosh(double x)
{
    double a = fabs(x);
    if (a > 700) { double h = exp(a / 2); return h / 2 * h; }
    double t = exp(a);
    return (t + 1 / t) / 2;
}
double tanh(double x)
{
    double a = fabs(x);
    if (x == 0 || isnan(x)) return x;
    if (a > 22) return copysign(1, x);
    double t = expm1(2 * a);
    return copysign(t / (t + 2), x);
}
double asinh(double x)
{
    double a = fabs(x);
    if (x == 0 || !isfinite(x)) return x;
    if (a > 1e8) return copysign(log(a) + M_LN2, x);
    return copysign(log1p(a + a * a / (1 + sqrt(1 + a * a))), x);
}
double acosh(double x)
{
    if (!(x >= 1)) return NAN;
    double t = x - 1;
    return x > 1e8 ? log(x) + M_LN2 : log1p(t + sqrt(t * (2 + t)));
}
double atanh(double x)
{
    double a = fabs(x);
    if (!(a <= 1)) return NAN;
    return x == 0 ? x : copysign(a == 1 ? INFINITY : log1p(2 * a / (1 - a)) / 2, x);
}

/* Error and gamma functions. */
double erfc(double x)
{
    if (isnan(x)) return x;
    if (x < 2) return 1 - erf(x);
    if (x > 27.3) return 0;
    double f = 0;                               /* continued fraction */
    for (int n = 80; n > 0; n--) f = n / 2.0 / (x + f);
    return exp_sum(-x * x, -fma(x, x, -x * x)) * (M_2_SQRTPI / 2) / (x + f);
}
double erf(double x)
{
    double a = fabs(x);
    if (x == 0 || isnan(x)) return x;
    if (a >= 2) return copysign(1 - erfc(a), x);
    double term = a, sum = a;
    for (int n = 1; term > sum * 1e-17; n++) sum += term *= 2 * a * a / (2 * n + 1);
    return copysign(M_2_SQRTPI * exp(-a * a) * sum, x);
}

/* log(gamma(x)) for x >= 10 */
static double stirling(double x)
{
    double z = 1 / (x * x);
    double tail = (1.0 / 12 - z * (1.0 / 360 - z * (1.0 / 1260 - z * (1.0 / 1680 - z * (1.0 / 1188 -
                   z * (691.0 / 360360 - z / 156)))))) / x;
    return (x - 0.5) * log(x) - x + 0.91893853320467274178 + tail;
}

double tgamma(double x)
{
    if (isnan(x) || (isinf(x) && x > 0)) return x;
    if (x == 0) return copysign(INFINITY, x);
    if (x < 0 && rint(x) == x) return NAN;
    if (x > 171.7) return INFINITY;
    if (x < 0.5) return M_PI / (sinpi(x) * tgamma(1 - x));
    double product = 1;
    if (rint(x) == x) {
        for (; x > 2; x--) product *= x - 1;
        return product;
    }
    for (; x < 10; x++) product *= x;
    return exp(stirling(x)) / product;
}

double lgamma(double x)
{
    if (!isfinite(x)) return x * x;
    if (x <= 0 && rint(x) == x) return INFINITY;
    if (fabs(x) < 1e-20) return -log(fabs(x));
    if (x < 0.5) return log(M_PI) - log(fabs(sinpi(x))) - lgamma(1 - x);
    if (x == 1 || x == 2) return 0;
    double product = 1;
    for (; x < 10; x++) product *= x;
    return stirling(x) - log(product);
}

#define FLOAT1(name) float name##f(float x) { return (float)name(x); }
#define FLOAT2(name) float name##f(float x, float y) { return (float)name(x, y); }
FLOAT1(acosh) FLOAT1(asinh) FLOAT1(atanh) FLOAT1(cbrt) FLOAT1(cosh) FLOAT1(sinh) FLOAT1(tanh)
FLOAT1(sinpi) FLOAT1(cospi) FLOAT1(tanpi) FLOAT1(erf) FLOAT1(erfc) FLOAT1(expm1) FLOAT1(log1p)
FLOAT1(tgamma) FLOAT1(lgamma) FLOAT1(logb) FLOAT1(rint) FLOAT1(nearbyint) FLOAT1(roundeven)
FLOAT2(fdim) FLOAT2(hypot) FLOAT2(remainder)
float nextupf(float x) { return isinf(x) && x > 0 ? x : nextafterf(x, INFINITY); }
float nextdownf(float x) { return isinf(x) && x < 0 ? x : nextafterf(x, -INFINITY); }
float nexttowardf(float x, long double y) { return x == (double)y ? x : nextafterf(x, y > x ? INFINITY : -INFINITY); }
float nanf(const char *tag) { (void)tag; return NAN; }
float fmaf(float x, float y, float z) { return (float)((double)x * y + z); }
float scalbnf(float x, int n) { return ldexpf(x, n); }
float scalblnf(float x, long n) { return (float)scalbln(x, n); }
float remquof(float x, float y, int *q) { return (float)remquo(x, y, q); }
float modff(float x, float *whole) { double w, r = modf(x, &w); *whole = (float)w; return (float)r; }
int ilogbf(float x) { return ilogb(x); }
long lrintf(float x) { return lrint(x); }
long long llrintf(float x) { return llrint(x); }
long long llroundf(float x) { return llround(x); }

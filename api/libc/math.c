/* Small self-contained float math implementation for the soft-float target. */
#include <math.h>
#include <stdint.h>

typedef union { float f; uint32_t u; } fbits_t;
typedef union { double d; uint64_t u; } dbits_t;

static float nanf_(void) { return __builtin_nanf(""); }

float fabsf(float x) { fbits_t v = { x }; v.u &= 0x7FFFFFFFu; return v.f; }
double fabs(double x) { dbits_t v = { x }; v.u &= 0x7FFFFFFFFFFFFFFFULL; return v.d; }
float copysignf(float x, float y) { fbits_t a = { x }, b = { y };
    a.u = (a.u & 0x7FFFFFFFu) | (b.u & 0x80000000u); return a.f; }
double copysign(double x, double y) { dbits_t a = { x }, b = { y };
    a.u = (a.u & 0x7FFFFFFFFFFFFFFFULL) | (b.u & 0x8000000000000000ULL); return a.d; }
float fminf(float x, float y) { if (isnan(x)) return y; if (isnan(y)) return x; return x < y ? x : y; }
float fmaxf(float x, float y) { if (isnan(x)) return y; if (isnan(y)) return x; return x > y ? x : y; }
double fmin(double x, double y) { if (isnan(x)) return y; if (isnan(y)) return x; return x < y ? x : y; }
double fmax(double x, double y) { if (isnan(x)) return y; if (isnan(y)) return x; return x > y ? x : y; }

float truncf(float x)
{
    if (!isfinite(x) || fabsf(x) >= 8388608.0f) return x;
    return (float)(int32_t)x;
}
double trunc(double x)
{
    if (!isfinite(x) || fabs(x) >= 4503599627370496.0) return x;
    return (double)(int64_t)x;
}
float floorf(float x) { float t = truncf(x); return (t > x) ? t - 1.0f : t; }
double floor(double x) { double t = trunc(x); return (t > x) ? t - 1.0 : t; }
float ceilf(float x) { float t = truncf(x); return (t < x) ? t + 1.0f : t; }
double ceil(double x) { double t = trunc(x); return (t < x) ? t + 1.0 : t; }
float roundf(float x)
{
    float t = truncf(x);
    if (!isfinite(x) || fabsf(x) >= 8388608.0f) return x;
    float d = x - t;
    if (d >= 0.5f) t += 1.0f; else if (d <= -0.5f) t -= 1.0f;
    return t;
}
double round(double x)
{
    double t = trunc(x);
    if (!isfinite(x) || fabs(x) >= 4503599627370496.0) return x;
    double d = x - t;
    if (d >= 0.5) t += 1.0; else if (d <= -0.5) t -= 1.0;
    return t;
}
long lroundf(float x) { return (long)roundf(x); }
long lround(double x) { return (long)round(x); }

float sqrtf(float x)
{
    if (isnan(x) || x < 0.0f) return (x < 0.0f) ? nanf_() : x;
    if (x == 0.0f || isinf(x)) return x;
    fbits_t v = { x };
    v.u = (v.u >> 1) + 0x1FC00000u;
    float y = v.f;
    for (int i = 0; i < 4; i++) y = 0.5f * (y + x / y);
    return y;
}
double sqrt(double x)
{
    if (isnan(x) || x < 0.0) return (x < 0.0) ? (double)nanf_() : x;
    if (x == 0.0 || isinf(x)) return x;
    dbits_t v = { x };
    v.u = (v.u >> 1) + 0x1FF8000000000000ULL;
    double y = v.d;
    for (int i = 0; i < 5; i++) y = 0.5 * (y + x / y);
    return y;
}

float fmodf(float x, float y)
{
    if (isnan(x) || isnan(y) || !isfinite(x) || y == 0.0f) return nanf_();
    if (isinf(y) || fabsf(x) < fabsf(y)) return x;
    while (fabsf(x) >= fabsf(y)) x -= copysignf(floorf(fabsf(x) / fabsf(y)) * fabsf(y), x);
    if (x == 0.0f) x = copysignf(0.0f, x);
    return x;
}
double fmod(double x, double y)
{
    if (isnan(x) || isnan(y) || !isfinite(x) || y == 0.0) return (double)nanf_();
    if (isinf(y) || fabs(x) < fabs(y)) return x;
    double q = trunc(x / y);
    double r = x - q * y;
    if (!isfinite(q)) {
        double ax = fabs(x), ay = fabs(y);
        r = ax;
        while (r >= ay) r -= ay;
        r = copysign(r, x);
    }
    return r;
}

static float sin_poly(float r)
{
    float z = r * r;
    return r + r * z * (-0.166666642f + z * (0.00833274797f + z * -0.000195877728f));
}
static float cos_poly(float r)
{
    float z = r * r;
    return 1.0f - 0.5f * z + z * z * (0.0416666642f + z * (-0.00138882711f + z * 2.45436859e-05f));
}
static void sincos_core(float x, float *s, float *c)
{
    if (!isfinite(x)) { *s = *c = nanf_(); return; }
    float q = x * 0.636619772f;
    int n = (int)(q + (q >= 0.0f ? 0.5f : -0.5f));
    float fn = (float)n;
    float r = ((x - fn * 1.5703125f) - fn * 4.837512969970703125e-4f) - fn * 7.54978995489188216e-8f;
    float sp = sin_poly(r), cp = cos_poly(r);
    switch (n & 3) {
    case 0: *s = sp; *c = cp; break;
    case 1: *s = cp; *c = -sp; break;
    case 2: *s = -sp; *c = -cp; break;
    default: *s = -cp; *c = sp; break;
    }
}
float sinf(float x) { float s, c; sincos_core(x, &s, &c); return s; }
float cosf(float x) { float s, c; sincos_core(x, &s, &c); return c; }
float tanf(float x) { float s, c; sincos_core(x, &s, &c); return s / c; }

static float atan_poly(float t)
{
    float z = t * t;
    return t + t * z * (-0.333332896f + z * (0.199915245f + z * (-0.140284926f + z * 0.0853697732f)));
}
float atanf(float x)
{
    if (isnan(x)) return x;
    if (isinf(x)) return copysignf(M_PI_2, x);
    int neg = signbit(x);
    float a = fabsf(x), r;
    if (a > 2.41421356f) r = M_PI_2 - atan_poly(1.0f / a);
    else if (a > 0.414213562f) r = M_PI_4 + atan_poly((a - 1.0f) / (a + 1.0f));
    else r = atan_poly(a);
    return neg ? -r : r;
}
float atan2f(float y, float x)
{
    if (isnan(x) || isnan(y)) return nanf_();
    if (isinf(x) || isinf(y)) {
        if (isinf(x) && isinf(y)) {
            float r = (x < 0.0f) ? 3.0f * M_PI_4 : M_PI_4;
            return (y < 0.0f) ? -r : r;
        }
        if (isinf(y)) return copysignf(M_PI_2, y);
        return (x < 0.0f) ? copysignf(M_PI, y) : copysignf(0.0f, y);
    }
    if (x == 0.0f) {
        if (y == 0.0f) return signbit(x) ? copysignf(M_PI, y) : y;
        return copysignf(M_PI_2, y);
    }
    float ax = fabsf(x), ay = fabsf(y), a;
    if (ay == 0.0f) a = 0.0f;
    else if (ax >= ay) a = atanf(ay / ax);
    else a = M_PI_2 - atanf(ax / ay);
    if (x < 0.0f) a = M_PI - a;
    return (y < 0.0f) ? -a : a;
}
float asinf(float x)
{
    if (isnan(x) || fabsf(x) > 1.0f) return nanf_();
    if (x == 1.0f) return M_PI_2;
    if (x == -1.0f) return -M_PI_2;
    return atan2f(x, sqrtf(1.0f - x * x));
}
float acosf(float x)
{
    if (isnan(x) || fabsf(x) > 1.0f) return nanf_();
    return atan2f(sqrtf(1.0f - x * x), x);
}

static float exp2_poly(float x)
{
    /* Range reduce to [-0.5, 0.5] and scale by exponent bits. */
    float q = x + (x >= 0.0f ? 0.5f : -0.5f);
    int n = (int)q;
    float f = x - (float)n;
    float p = 1.0f + f * (0.693147182f + f * (0.240226522f + f * (0.0555032715f +
              f * (0.00961799454f + f * (0.00134004315f + f * 0.000154780224f)))));
    if (n > 127) return INFINITY;
    if (n < -126) return p * 0x1p-126f;
    return p * (fbits_t){ .u = (uint32_t)(n + 127) << 23 }.f;
}
float exp2f(float x)
{
    if (isnan(x)) return x;
    if (x > 128.0f) return INFINITY;
    if (x < -150.0f) return 0.0f;
    if (x < -126.0f) return exp2_poly(x + 64.0f) * 0x1p-64f;
    return exp2_poly(x);
}
float expf(float x)
{
    if (isnan(x)) return x;
    if (x > 88.72284f) return INFINITY;
    if (x < -103.97f) return 0.0f;
    return exp2f(x * 1.44269504f);
}
static float log_kernel(float m)
{
    float s = (m - 1.0f) / (m + 1.0f), z = s * s;
    return 2.0f * s + s * z * (0.666666865f + z * (0.399886817f + z * 0.295834333f));
}
float logf(float x)
{
    if (isnan(x)) return x;
    if (x < 0.0f) return nanf_();
    if (x == 0.0f) return -INFINITY;
    if (isinf(x)) return x;
    fbits_t v = { x };
    int e = (int)(v.u >> 23) - 127;
    if (e == -127) { x *= 0x1p23f; v.f = x; e = (int)(v.u >> 23) - 127 - 23; }
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    float m = v.f;
    if (m > 1.41421356f) { m *= 0.5f; e++; }
    return log_kernel(m) + (float)e * 0.6931471805599453f;
}
float log2f(float x) { return logf(x) * 1.4426950408889634f; }
float log10f(float x) { return logf(x) * 0.4342944819032518f; }
float powf(float x, float y)
{
    if (y == 0.0f) return 1.0f;
    if (x == 1.0f) return 1.0f;
    if (x == 0.0f) return (y > 0.0f) ? 0.0f : INFINITY;
    if (x < 0.0f) {
        int iy = (int)y;
        if ((float)iy != y) return nanf_();
        float r = powf(-x, y);
        return (iy & 1) ? -r : r;
    }
    return expf(y * logf(x));
}
float ldexpf(float x, int exp)
{
    if (x == 0.0f || !isfinite(x)) return x;
    while (exp > 0) { int s = exp > 127 ? 127 : exp; x *= (fbits_t){ .u = (uint32_t)(127 + s) << 23 }.f; exp -= s; }
    while (exp < 0) { int s = exp < -126 ? -126 : exp; x *= (fbits_t){ .u = (uint32_t)(127 + s) << 23 }.f; exp -= s; }
    return x;
}
double ldexp(double x, int exp) { return (double)ldexpf((float)x, exp); }
float frexpf(float x, int *exp)
{
    if (x == 0.0f || !isfinite(x)) { if (exp) *exp = 0; return x; }
    fbits_t v = { fabsf(x) };
    int e = (int)(v.u >> 23) - 126;
    v.u = (v.u & 0x007FFFFFu) | 0x3F000000u;
    if (exp) *exp = e;
    return copysignf(v.f, x);
}
double frexp(double x, int *exp) { return (double)frexpf((float)x, exp); }

double sin(double x) { return (double)sinf((float)x); }
double cos(double x) { return (double)cosf((float)x); }
double tan(double x) { return (double)tanf((float)x); }
double atan(double x) { return (double)atanf((float)x); }
double atan2(double y, double x) { return (double)atan2f((float)y, (float)x); }
double asin(double x) { return (double)asinf((float)x); }
double acos(double x) { return (double)acosf((float)x); }
double exp(double x) { return (double)expf((float)x); }
double log(double x) { return (double)logf((float)x); }
double log2(double x) { return (double)log2f((float)x); }
double log10(double x) { return (double)log10f((float)x); }
double pow(double x, double y) { return (double)powf((float)x, (float)y); }

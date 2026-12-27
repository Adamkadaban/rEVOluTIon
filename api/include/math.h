/* Floating-point math. double is computed in software, so prefer the float functions
 * (sinf and so on) where speed matters. errno is not set. */
#ifndef EVO_MATH_H
#define EVO_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef M_E
#define M_E        2.7182818284590452354
#define M_LOG2E    1.4426950408889634074
#define M_LOG10E   0.43429448190325182765
#define M_LN2      0.69314718055994530942
#define M_LN10     2.30258509299404568402
#define M_PI       3.14159265358979323846
#define M_PI_2     1.57079632679489661923
#define M_PI_4     0.78539816339744830962
#define M_1_PI     0.31830988618379067154
#define M_2_PI     0.63661977236758134308
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2    1.41421356237309504880
#define M_SQRT1_2  0.70710678118654752440
#endif

#include <stdint.h>

#define INFINITY  (__builtin_inff())
#define HUGE_VAL  (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define NAN       (__builtin_nanf(""))
#define isnan(x)     __builtin_isnan(x)
#define isinf(x)     __builtin_isinf(x)
#define isfinite(x)  __builtin_isfinite(x)
#define isnormal(x)  __builtin_isnormal(x)
#define signbit(x)   __builtin_signbit(x)
#define fpclassify(x) __builtin_fpclassify(0, 1, 2, 3, 4, (x))
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4

typedef float float_t;
typedef double double_t;
#define FP_ILOGB0   (-0x7fffffff - 1)
#define FP_ILOGBNAN (-0x7fffffff - 1)
#define math_errhandling 0
#define isgreater(x, y)      __builtin_isgreater(x, y)
#define isgreaterequal(x, y) __builtin_isgreaterequal(x, y)
#define isless(x, y)         __builtin_isless(x, y)
#define islessequal(x, y)    __builtin_islessequal(x, y)
#define islessgreater(x, y)  __builtin_islessgreater(x, y)
#define isunordered(x, y)    __builtin_isunordered(x, y)
#define iszero(x)            ((x) == 0)
#define issubnormal(x)       (__builtin_isfinite(x) && !__builtin_isnormal(x) && (x) != 0)

/* long double is the same type as double. */
#define EVO_LONG(name) __asm__(#name)

float fabsf(float x);
double fabs(double x);
long double fabsl(long double x) EVO_LONG(fabs);
float sqrtf(float x);
double sqrt(double x);
long double sqrtl(long double x) EVO_LONG(sqrt);
float floorf(float x);
double floor(double x);
long double floorl(long double x) EVO_LONG(floor);
float ceilf(float x);
double ceil(double x);
long double ceill(long double x) EVO_LONG(ceil);
float truncf(float x);
double trunc(double x);
long double truncl(long double x) EVO_LONG(trunc);
float roundf(float x);
double round(double x);
long double roundl(long double x) EVO_LONG(round);
float rintf(float x);
double rint(double x);
long double rintl(long double x) EVO_LONG(rint);
float nearbyintf(float x);
double nearbyint(double x);
long double nearbyintl(long double x) EVO_LONG(nearbyint);
float roundevenf(float x);
double roundeven(double x);
long double roundevenl(long double x) EVO_LONG(roundeven);
float sinf(float x);
double sin(double x);
long double sinl(long double x) EVO_LONG(sin);
float cosf(float x);
double cos(double x);
long double cosl(long double x) EVO_LONG(cos);
float tanf(float x);
double tan(double x);
long double tanl(long double x) EVO_LONG(tan);
float asinf(float x);
double asin(double x);
long double asinl(long double x) EVO_LONG(asin);
float acosf(float x);
double acos(double x);
long double acosl(long double x) EVO_LONG(acos);
float atanf(float x);
double atan(double x);
long double atanl(long double x) EVO_LONG(atan);
float sinhf(float x);
double sinh(double x);
long double sinhl(long double x) EVO_LONG(sinh);
float coshf(float x);
double cosh(double x);
long double coshl(long double x) EVO_LONG(cosh);
float tanhf(float x);
double tanh(double x);
long double tanhl(long double x) EVO_LONG(tanh);
float asinhf(float x);
double asinh(double x);
long double asinhl(long double x) EVO_LONG(asinh);
float acoshf(float x);
double acosh(double x);
long double acoshl(long double x) EVO_LONG(acosh);
float atanhf(float x);
double atanh(double x);
long double atanhl(long double x) EVO_LONG(atanh);
float sinpif(float x);
double sinpi(double x);
long double sinpil(long double x) EVO_LONG(sinpi);
float cospif(float x);
double cospi(double x);
long double cospil(long double x) EVO_LONG(cospi);
float tanpif(float x);
double tanpi(double x);
long double tanpil(long double x) EVO_LONG(tanpi);
float expf(float x);
double exp(double x);
long double expl(long double x) EVO_LONG(exp);
float exp2f(float x);
double exp2(double x);
long double exp2l(long double x) EVO_LONG(exp2);
float expm1f(float x);
double expm1(double x);
long double expm1l(long double x) EVO_LONG(expm1);
float logf(float x);
double log(double x);
long double logl(long double x) EVO_LONG(log);
float log2f(float x);
double log2(double x);
long double log2l(long double x) EVO_LONG(log2);
float log10f(float x);
double log10(double x);
long double log10l(long double x) EVO_LONG(log10);
float log1pf(float x);
double log1p(double x);
long double log1pl(long double x) EVO_LONG(log1p);
float logbf(float x);
double logb(double x);
long double logbl(long double x) EVO_LONG(logb);
float cbrtf(float x);
double cbrt(double x);
long double cbrtl(long double x) EVO_LONG(cbrt);
float erff(float x);
double erf(double x);
long double erfl(long double x) EVO_LONG(erf);
float erfcf(float x);
double erfc(double x);
long double erfcl(long double x) EVO_LONG(erfc);
float tgammaf(float x);
double tgamma(double x);
long double tgammal(long double x) EVO_LONG(tgamma);
float lgammaf(float x);
double lgamma(double x);
long double lgammal(long double x) EVO_LONG(lgamma);
float nextupf(float x);
double nextup(double x);
long double nextupl(long double x) EVO_LONG(nextup);
float nextdownf(float x);
double nextdown(double x);
long double nextdownl(long double x) EVO_LONG(nextdown);
float copysignf(float x, float y);
double copysign(double x, double y);
long double copysignl(long double x, long double y) EVO_LONG(copysign);
float fminf(float x, float y);
double fmin(double x, double y);
long double fminl(long double x, long double y) EVO_LONG(fmin);
float fmaxf(float x, float y);
double fmax(double x, double y);
long double fmaxl(long double x, long double y) EVO_LONG(fmax);
float fdimf(float x, float y);
double fdim(double x, double y);
long double fdiml(long double x, long double y) EVO_LONG(fdim);
float fmodf(float x, float y);
double fmod(double x, double y);
long double fmodl(long double x, long double y) EVO_LONG(fmod);
float remainderf(float x, float y);
double remainder(double x, double y);
long double remainderl(long double x, long double y) EVO_LONG(remainder);
float powf(float x, float y);
double pow(double x, double y);
long double powl(long double x, long double y) EVO_LONG(pow);
float atan2f(float x, float y);
double atan2(double x, double y);
long double atan2l(long double x, long double y) EVO_LONG(atan2);
float hypotf(float x, float y);
double hypot(double x, double y);
long double hypotl(long double x, long double y) EVO_LONG(hypot);
float nextafterf(float x, float y);
double nextafter(double x, double y);
long double nextafterl(long double x, long double y) EVO_LONG(nextafter);
float fmaf(float x, float y, float z);
double fma(double x, double y, double z);
long double fmal(long double x, long double y, long double z) EVO_LONG(fma);
float ldexpf(float x, int n);
double ldexp(double x, int n);
long double ldexpl(long double x, int n) EVO_LONG(ldexp);
float scalbnf(float x, int n);
double scalbn(double x, int n);
long double scalbnl(long double x, int n) EVO_LONG(scalbn);
float scalblnf(float x, long n);
double scalbln(double x, long n);
long double scalblnl(long double x, long n) EVO_LONG(scalbln);
float frexpf(float x, int *exponent);
double frexp(double x, int *exponent);
long double frexpl(long double x, int *exponent) EVO_LONG(frexp);
float modff(float x, float *whole);
double modf(double x, double *whole);
long double modfl(long double x, long double *whole) EVO_LONG(modf);
float remquof(float x, float y, int *quotient);
double remquo(double x, double y, int *quotient);
long double remquol(long double x, long double y, int *quotient) EVO_LONG(remquo);
int ilogbf(float x);
int ilogb(double x);
int ilogbl(long double x) EVO_LONG(ilogb);
long lrintf(float x);
long lrint(double x);
long lrintl(long double x) EVO_LONG(lrint);
long lroundf(float x);
long lround(double x);
long lroundl(long double x) EVO_LONG(lround);
long long llrintf(float x);
long long llrint(double x);
long long llrintl(long double x) EVO_LONG(llrint);
long long llroundf(float x);
long long llround(double x);
long long llroundl(long double x) EVO_LONG(llround);
float nexttowardf(float x, long double y);
double nexttoward(double x, long double y) EVO_LONG(nextafter);
long double nexttowardl(long double x, long double y) EVO_LONG(nextafter);
float nanf(const char *tag);
double nan(const char *tag);
long double nanl(const char *tag) EVO_LONG(nan);

#undef EVO_LONG

#ifdef __cplusplus
}
#endif

#endif

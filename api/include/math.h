/* Compact floating-point math for Evo apps (float + double wrappers). */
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

float fabsf(float x);
double fabs(double x);
float copysignf(float x, float y);
double copysign(double x, double y);
float fminf(float x, float y);
float fmaxf(float x, float y);
double fmin(double x, double y);
double fmax(double x, double y);
float sqrtf(float x);
double sqrt(double x);
float floorf(float x);
double floor(double x);
float ceilf(float x);
double ceil(double x);
float truncf(float x);
double trunc(double x);
float roundf(float x);
double round(double x);
long lroundf(float x);
long lround(double x);
float fmodf(float x, float y);
double fmod(double x, double y);
float sinf(float x);
float cosf(float x);
float tanf(float x);
float atanf(float x);
float atan2f(float y, float x);
float asinf(float x);
float acosf(float x);
double sin(double x);
double cos(double x);
double tan(double x);
double atan(double x);
double atan2(double y, double x);
double asin(double x);
double acos(double x);
float expf(float x);
float exp2f(float x);
float logf(float x);
float log2f(float x);
float log10f(float x);
float powf(float x, float y);
double exp(double x);
double log(double x);
double log2(double x);
double log10(double x);
double pow(double x, double y);
float ldexpf(float x, int exp);
double ldexp(double x, int exp);
float frexpf(float x, int *exp);
double frexp(double x, int *exp);

#ifdef __cplusplus
}
#endif

#endif

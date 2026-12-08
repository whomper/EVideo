/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/* math.h for VDEC.OVL: what FFmpeg's decoders take of libm, from musl
   1.2.5's (MIT: libm/), the rest FFmpeg's own libavutil/libm.h makes */
#ifndef VDEC_MATH_H
#define VDEC_MATH_H
#define M_PI 3.14159265358979323846
#define M_SQRT2 1.41421356237309504880
#define M_SQRT1_2 0.70710678118654752440
#define M_LN2 0.69314718055994530942
#define M_LN10 2.30258509299404568402
#define M_LOG2_10 3.32192809488736234787
#define M_E 2.7182818284590452354
#define HUGE_VAL (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define signbit(x) __builtin_signbit(x)
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
typedef float float_t;
typedef double double_t;
double sin(double), cos(double), tan(double), asin(double), acos(double), atan(double), atan2(double, double);
double sinh(double), cosh(double), tanh(double);
double exp(double), log(double), log10(double), pow(double, double), sqrt(double);
double floor(double), ceil(double), fabs(double), fmod(double, double), frexp(double, int *), ldexp(double, int);
double scalbn(double, int), modf(double, double *);
float sinf(float), cosf(float), expf(float), logf(float), powf(float, float), sqrtf(float), fabsf(float);
float floorf(float), ceilf(float), atanf(float), atan2f(float, float), log10f(float), ldexpf(float, int);
#endif

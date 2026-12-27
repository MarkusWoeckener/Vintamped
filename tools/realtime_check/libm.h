// Force-included by check.py: C library functions that neither allocate nor block.
#pragma once
#include <cmath>
#include <cstring>

extern "C" {
#define RT_MATH1(f)                                         \
    double f(double) noexcept __attribute__((nonblocking)); \
    float f##f(float) noexcept __attribute__((nonblocking));
#define RT_MATH2(f)                                                 \
    double f(double, double) noexcept __attribute__((nonblocking)); \
    float f##f(float, float) noexcept __attribute__((nonblocking));
RT_MATH1(exp) RT_MATH1(exp2) RT_MATH1(expm1) RT_MATH1(log) RT_MATH1(log2) RT_MATH1(log10) RT_MATH1(log1p)
RT_MATH1(sin) RT_MATH1(cos) RT_MATH1(tan) RT_MATH1(atan) RT_MATH1(sinh) RT_MATH1(cosh) RT_MATH1(tanh) RT_MATH1(asinh)
RT_MATH1(sqrt) RT_MATH1(cbrt) RT_MATH1(fabs) RT_MATH1(floor) RT_MATH1(ceil) RT_MATH1(round) RT_MATH1(rint) RT_MATH1(trunc)
RT_MATH2(pow) RT_MATH2(atan2) RT_MATH2(hypot) RT_MATH2(fmod) RT_MATH2(fmin) RT_MATH2(fmax) RT_MATH2(copysign)
#undef RT_MATH1
#undef RT_MATH2
void* memcpy(void* __restrict, const void* __restrict, size_t) noexcept __attribute__((nonblocking));
void* memmove(void*, const void*, size_t) noexcept __attribute__((nonblocking));
void* memset(void*, int, size_t) noexcept __attribute__((nonblocking));
}

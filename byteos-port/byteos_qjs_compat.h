/*
 * byteos_qjs_compat.h — недостающие для QuickJS функции libc/math/pthread
 * в окружении ByteOS (freestanding).
 *
 * Типы pthread/время берутся из системных заголовков (pthread.h, time.h);
 * здесь — только недостающие функции.
 *
 * Лицензия: MIT. Код ByteOS port.
 */
#ifndef BYTEOS_QJS_COMPAT_H
#define BYTEOS_QJS_COMPAT_H

#include <math.h>
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- недостающая математика --- */
double sin(double x);
double cos(double x);
double tan(double x);
double asin(double x);
double acos(double x);
double atan(double x);
double atan2(double y, double x);
double sinh(double x);
double cosh(double x);
double tanh(double x);
double asinh(double x);
double acosh(double x);
double atanh(double x);
double log(double x);
double log10(double x);
double log1p(double x);
double log2(double x);
double exp(double x);
double expm1(double x);
double cbrt(double x);
double hypot(double x, double y);
double copysign(double x, double y);
double nan(const char *tag);
int    fesetround(int round);
long   lrint(double x);
int    isnan(double x);
int    isinf(double x);
int    isfinite(double x);
int    signbit(double x);

/* --- аллокатор --- */
size_t malloc_usable_size(void *p);
void  *valloc(size_t size);
int    posix_memalign(void **memptr, size_t alignment, size_t size);

/* --- время --- */
int clock_gettime(clockid_t clk_id, struct timespec *tp);

/* --- pthread (реализации в .c; типы — из системного pthread.h) --- */
#include <pthread.h>

#ifdef __cplusplus
}
#endif
#endif /* BYTEOS_QJS_COMPAT_H */
/*
 * byteos_qjs_compat.h — недостающие для QuickJS функции/типы libc,
 * math, pthread и аллокатора в окружении ByteOS.
 *
 * ByteOS компилирует код в freestanding без полноценной glibc. QuickJS
 * ожидает стандартные прототипы и функции. Здесь мы объявляем/дополняем то,
 * чего нет в pkg/tcc/byteos/include/math.h / libc.c:
 *   - тригонометрические и гиперболические функции,
 *   - log/exp/log1p/log2/cbrt/hypot,
 *   - fesetround / lrint,
 *   - malloc_usable_size (поддержка аллокатора QuickJS),
 *   - clock_gettime (монотонное время),
 *   - pthread mutex/cond-заглушки (однопоточный режим).
 *
 * Лицензия: MIT (см. quickjs-2024-01-13/LICENSE). Этот файл — код ByteOS port.
 */
#ifndef BYTEOS_QJS_COMPAT_H
#define BYTEOS_QJS_COMPAT_H

#include <math.h>
#include <stddef.h>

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
int    fesetround(int round);
long   lrint(double x);

/* --- аллокатор --- */
size_t malloc_usable_size(void *p);

/* --- время --- */
#define CLOCK_MONOTONIC 1
typedef long clockid_t;
struct timespec { long tv_sec; long tv_nsec; };
int clock_gettime(clockid_t clk_id, struct timespec *tp);

/* --- pthread: однопоточные заглушки --- */
typedef struct { int v; } pthread_mutex_t;
typedef struct { int v; } pthread_mutexattr_t;
typedef struct { int v; } pthread_cond_t;
typedef struct { int v; } pthread_condattr_t;
#define PTHREAD_MUTEX_INITIALIZER { 0 }
#define PTHREAD_COND_INITIALIZER  { 0 }
int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a);
int pthread_mutex_destroy(pthread_mutex_t *m);
int pthread_mutex_lock(pthread_mutex_t *m);
int pthread_mutex_unlock(pthread_mutex_t *m);
int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a);
int pthread_cond_destroy(pthread_cond_t *c);
int pthread_cond_signal(pthread_cond_t *c);
int pthread_cond_broadcast(pthread_cond_t *c);
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m);
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m,
                           const struct timespec *abstime);

#ifdef __cplusplus
}
#endif
#endif /* BYTEOS_QJS_COMPAT_H */
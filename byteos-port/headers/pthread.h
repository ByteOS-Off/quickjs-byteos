/*
 * byteos pthread.h — минимальный заголовок для QuickJS.
 *
 * QuickJS использует pthread-мьютексы и условные переменные для защиты
 * глобального состояния даже в однопоточном режиме. В ByteOS (freestanding)
 * их нет; реализации — однопоточные no-op в byteos_qjs_compat.c.
 *
 * Лицензия: MIT.
 */
#ifndef _BS_PTHREAD_H
#define _BS_PTHREAD_H

#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uintptr_t v; } pthread_t;
typedef struct { uintptr_t v; } pthread_mutex_t;
typedef struct { uintptr_t v; } pthread_mutexattr_t;
typedef struct { uintptr_t v; } pthread_cond_t;
typedef struct { uintptr_t v; } pthread_condattr_t;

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
#endif /* _BS_PTHREAD_H */
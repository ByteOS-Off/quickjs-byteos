/*
 * byteos stdatomic.h — минимальная эмуляция атомарных операций для QuickJS.
 *
 * QuickJS включает <stdatomic.h> и использует atomic_int/atomic_flag и т.п.
 * В freestanding-окружении ByteOS их нет; сопоставляем с расширениями GCC
 * __atomic_* (доступны в нашем тулчейне). Это честная реализация поверх
 * аппаратных атомиков, а не пустые заглушки.
 *
 * Лицензия: MIT.
 */
#ifndef _BS_STDATOMIC_H
#define _BS_STDATOMIC_H

typedef int volatile atomic_int;
typedef long volatile atomic_long;
typedef unsigned volatile atomic_uint;

#define ATOMIC_FLAG_INIT { 0 }
#define ATOMIC_VAR_INIT(v) (v)

typedef struct { unsigned char _x; } atomic_flag;

#define atomic_flag_test_and_set(p)   __atomic_test_and_set(&(p)->_x, __ATOMIC_SEQ_CST)
#define atomic_flag_clear(p)          __atomic_clear(&(p)->_x, __ATOMIC_SEQ_CST)

#define atomic_load(p)                __atomic_load_n((p), __ATOMIC_SEQ_CST)
#define atomic_store(p, v)            __atomic_store_n((p), (v), __ATOMIC_SEQ_CST)
#define atomic_fetch_add(p, v)        __atomic_fetch_add((p), (v), __ATOMIC_SEQ_CST)
#define atomic_fetch_sub(p, v)        __atomic_fetch_sub((p), (v), __ATOMIC_SEQ_CST)
#define atomic_fetch_or(p, v)         __atomic_fetch_or((p), (v), __ATOMIC_SEQ_CST)
#define atomic_fetch_and(p, v)        __atomic_fetch_and((p), (v), __ATOMIC_SEQ_CST)
#define atomic_fetch_xor(p, v)        __atomic_fetch_xor((p), (v), __ATOMIC_SEQ_CST)
#define atomic_exchange(p, v)         __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
#define atomic_compare_exchange_weak(p, e, v) \
    __atomic_compare_exchange_n((p), (e), (v), 1, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)
#define atomic_compare_exchange_strong(p, e, v) \
    __atomic_compare_exchange_n((p), (e), (v), 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)

#endif /* _BS_STDATOMIC_H */
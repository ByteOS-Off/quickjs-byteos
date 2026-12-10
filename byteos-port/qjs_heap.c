/*
 * qjs_heap.c — аллокатор кучи QuickJS для модуля js.plib (ByteOS).
 *
 * В plib нельзя линковать apps/common/libc.c (он завязан на app-сисколлы
 * и файловую подсистему). Этот файл даёт минимальный, но честный
 * malloc/free/realloc/calloc/malloc_usable_size поверх SYS_ALLOC_PAGES.
 *
 * Реализация: блочный аллокатор с заголовком размера и связным списком
 * свободных блоков (first-fit, слияние соседних при free). Все страницы
 * запрашиваются у ядра пачками; неиспользуемые не возвращаются (процесс
 * браузера живёт весь сеанс).
 *
 * Лицензия: MIT. Код ByteOS port.
 */
#include <stddef.h>
#include <stdint.h>

/* Сисколл: int 0x80, номер в rax, аргументы rbx/rcx/rdx/rsi/rdi. */
static long qjs_sys_alloc(long num, long a)
{
    long r;
    __asm__ volatile ("int $0x80" : "=a"(r) : "a"(num), "b"(a) : "memory");
    return r;
}

#define SYS_ALLOC_PAGES 20   /* должен совпадать с kernel/syscall/syscall.h */

#define HEAP_PAGE      4096u
#define HEAP_CHUNK     (64u * HEAP_PAGE)   /* 256 КиБ за запрос */

typedef struct blk {
    size_t size;            /* размер данных (без заголовка) */
    int    free;            /* 1 = свободен */
    struct blk *next;       /* следующий блок в адресном порядке */
    struct blk *prev;
} blk_t;

static unsigned char *s_pool;     /* начало арены */
static size_t         s_pool_cap; /* всего байт */
static size_t         s_pool_used;
static blk_t         *s_head;

/* Взять новую арену у ядра. 0 при неудаче. */
static int heap_grow(size_t need)
{
    size_t bytes = (need + sizeof(blk_t) + HEAP_CHUNK - 1u) / HEAP_CHUNK * HEAP_CHUNK;
    long addr = qjs_sys_alloc(SYS_ALLOC_PAGES, (long)(bytes / HEAP_PAGE));
    blk_t *b;

    if (addr <= 0) return 0;
    if (!s_pool) { s_pool = (unsigned char *)addr; s_pool_cap = 0; s_pool_used = 0; }
    else {
        /* арены не обязаны быть смежными: держим их как отдельные блоки */
    }
    b = (blk_t *)addr;
    b->size = bytes - sizeof(blk_t);
    b->free = 1;
    b->prev = 0;
    b->next = s_head;
    if (s_head) s_head->prev = b;
    s_head = b;
    return 1;
}

void *malloc(size_t n)
{
    blk_t *b;
    size_t want = (n + 7u) & ~(size_t)7u;

    for (b = s_head; b; b = b->next) {
        if (b->free && b->size >= want) {
            /* отрезаем хвост, если он достаточно велик */
            if (b->size >= want + sizeof(blk_t) + 16u) {
                blk_t *rest = (blk_t *)((unsigned char *)(b + 1) + want);
                rest->size = b->size - want - sizeof(blk_t);
                rest->free = 1;
                rest->next = b->next;
                rest->prev = b;
                if (b->next) b->next->prev = rest;
                b->next = rest;
                b->size = want;
            }
            b->free = 0;
            return (void *)(b + 1);
        }
    }
    if (!heap_grow(want)) return 0;
    return malloc(n);   /* повтор: в новой арене точно есть место */
}

void free(void *p)
{
    blk_t *b;
    if (!p) return;
    b = ((blk_t *)p) - 1;
    b->free = 1;
    /* слияние со следующим */
    if (b->next && b->next->free) {
        b->size += sizeof(blk_t) + b->next->size;
        b->next = b->next->next;
        if (b->next) b->next->prev = b;
    }
    /* слияние с предыдущим */
    if (b->prev && b->prev->free) {
        b->prev->size += sizeof(blk_t) + b->size;
        b->prev->next = b->next;
        if (b->next) b->next->prev = b->prev;
    }
}

void *calloc(size_t a, size_t b)
{
    size_t n = a * b;
    void *p = malloc(n);
    if (p) {
        unsigned char *c = (unsigned char *)p;
        size_t i;
        for (i = 0; i < n; ++i) c[i] = 0;
    }
    return p;
}

void *realloc(void *p, size_t n)
{
    blk_t *b;
    void *np;

    if (!p) return malloc(n);
    if (n == 0) { free(p); return 0; }
    b = ((blk_t *)p) - 1;
    if (b->size >= n) return p;          /* уже достаточно */
    np = malloc(n);
    if (!np) return 0;
    {
        unsigned char *s = (unsigned char *)p, *d = (unsigned char *)np;
        size_t i;
        for (i = 0; i < b->size && i < n; ++i) d[i] = s[i];
    }
    free(p);
    return np;
}

size_t malloc_usable_size(void *p)
{
    blk_t *b;
    if (!p) return 0;
    b = ((blk_t *)p) - 1;
    return b->size;
}
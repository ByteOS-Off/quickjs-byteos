/*
 * byteos malloc.h — минимальный заголовок для QuickJS.
 *
 * QuickJS включает <malloc.h> ради malloc_usable_size() и стандартной
 * группы аллокации. В ByteOS (freestanding) его нет. Ниже — минимальный
 * набор, совместимый с real- заголовком.
 *
 * Лицензия: MIT.
 */
#ifndef _BS_MALLOC_H
#define _BS_MALLOC_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void  *malloc(size_t size);
void  free(void *ptr);
void  *calloc(size_t nmemb, size_t size);
void  *realloc(void *ptr, size_t size);
size_t malloc_usable_size(void *ptr);

void *valloc(size_t size);
int posix_memalign(void **memptr, size_t alignment, size_t size);

#ifdef __cplusplus
}
#endif
#endif /* _BS_MALLOC_H */
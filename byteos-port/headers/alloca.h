/*
 * byteos alloca.h — минимальный заголовок для QuickJS.
 *
 * В freestanding-окружении ByteOS <alloca.h> нет; сопоставляем со встроенным
 * в GCC __builtin_alloca (работает без libc).
 *
 * Лицензия: MIT.
 */
#ifndef _BS_ALLOCA_H
#define _BS_ALLOCA_H

#define alloca(size) __builtin_alloca(size)

#endif /* _BS_ALLOCA_H */
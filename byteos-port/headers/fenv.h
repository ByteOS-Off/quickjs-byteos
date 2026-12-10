/*
 * byteos fenv.h — минимальный заголовок для QuickJS.
 *
 * QuickJS включает <fenv.h> (для управления округлением FPU). В ByteOS
 * (freestanding, без glibc) его нет; функции, которые он обещает
 * (fesetround и т.п.), предоставляет byteos_qjs_compat.c. Здесь — только
 * типы/макросы, достаточные для компиляции.
 *
 * Лицензия: MIT.
 */
#ifndef _BS_FENV_H
#define _BS_FENV_H

typedef int fenv_t;
typedef int fexcept_t;

#define FE_INVALID   1
#define FE_DIVBYZERO 2
#define FE_OVERFLOW  4
#define FE_UNDERFLOW 8
#define FE_INEXACT   16
#define FE_ALL_EXCEPT (FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW | FE_INEXACT)

#define FE_TONEAREST  0
#define FE_DOWNWARD   0x400
#define FE_UPWARD     0x800
#define FE_TOWARDZERO 0xC00

#ifdef __cplusplus
extern "C" {
#endif

int feclearexcept(int excepts);
int fegetexceptflag(fexcept_t *flagp, int excepts);
int feraiseexcept(int excepts);
int fesetexceptflag(const fexcept_t *flagp, int excepts);
int fetestexcept(int excepts);
int fegetround(void);
int fesetround(int rounding_mode);
int fegetenv(fenv_t *envp);
int feholdexcept(fenv_t *envp);
int fesetenv(const fenv_t *envp);
int feupdateenv(const fenv_t *envp);
int feenableexcept(int excepts);
int fedisableexcept(int excepts);

#ifdef __cplusplus
}
#endif
#endif /* _BS_FENV_H */
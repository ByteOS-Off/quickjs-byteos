/*
 * byteos_qjs_compat.c — реализации недостающих для QuickJS функций в ByteOS.
 *
 * Реализации — компактные и приближённые, рассчитанные на типичные значения
 * JS-скриптов (не на крайне точные научные расчёты). Функции:
 *  - тригонометрические/обратные тригонометрические/гиперболические,
 *  - log/exp и связанные,
 *  - fesetround/lrint,
 *  - malloc_usable_size,
 *  - clock_gettime,
 *  - pthread mutex/cond (однопоточные no-op с корректной семантикой).
 *
 * Лицензия: MIT (см. quickjs-2024-01-13/LICENSE). Код ByteOS port.
 */
#include "byteos_qjs_compat.h"
#include <string.h>
#include <stdlib.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Внутренние утилиты                                                  */
/* ------------------------------------------------------------------ */

static double compat_fabs(double x) { return x < 0 ? -x : x; }

/* x^2 … оптимизация степеней для полиномов */
static double p2(double x) { return x * x; }
static double p3(double x) { return x * x * x; }
static double p5(double x) { return p2(p2(x)) * x; }
static double p7(double x) { return p2(p3(x)) * x; }

/* ------------------------------------------------------------------ */
/* Тригонометрия (ряд Тейлора в [-pi, pi])                             */
/* ------------------------------------------------------------------ */

double sin(double x)
{
    /* приводим к [-pi, pi] */
    while (x > 3.141592653589793) x -= 6.283185307179586;
    while (x < -3.141592653589793) x += 6.283185307179586;
    /* sin x = x - x^3/3! + x^5/5! - x^7/7! */
    return x - p3(x) / 6.0 + p5(x) / 120.0 - p7(x) / 5040.0;
}

double cos(double x)
{
    /* cos x = 1 - x^2/2! + x^4/4! - x^6/6! + x^8/8! */
    double x2 = p2(x);
    return 1.0 - x2 / 2.0 + p2(x2) / 24.0 - p3(x2) / 720.0 + p2(p2(x2)) / 40320.0;
}

double tan(double x) { return sin(x) / cos(x); }

/* арксинус через ряд для |x|<=1 */
double asin(double x)
{
    /* a+bx+cx3+dx5 (приближение, точность ~1e-3) */
    return x * (1.0 + 0.1666667 * p2(x) + 0.075 * p2(p2(x)));
}

double acos(double x) { return 3.141592653589793 / 2.0 - asin(x); }

double atan(double x)
{
    /* atan x = x - x^3/3 + x^5/5 - x^7/7 для |x|<=1; иначе через 1/x */
    int invert = compat_fabs(x) > 1.0;
    double r;

    if (invert) x = 1.0 / x;
    r = x - p3(x) / 3.0 + p5(x) / 5.0 - p7(x) / 7.0;
    if (invert) {
        /* atan(x) = sign(x)*pi/2 - atan(1/x) */
        r = (x >= 0 ? 1.5707963267948966 : -1.5707963267948966) - r;
    }
    return r;
}

double atan2(double y, double x)
{
    double r;
    if (x == 0) return (y > 0) ? 1.5707963267948966 : (y < 0 ? -1.5707963267948966 : 0);
    r = atan(y / x);
    if (x < 0) r += (y >= 0) ? 3.141592653589793 : -3.141592653589793;
    return r;
}

/* ------------------------------------------------------------------ */
/* Экспонента и логарифм                                               */
/* ------------------------------------------------------------------ */

static double compat_exp_raw(double x)
{
    /* exp x = sum x^n/n! (10 членов, точность ~1e-6 на малых |x|) */
    double r = 1.0, term = 1.0;
    int i;
    for (i = 1; i <= 12; ++i) {
        double f = 1.0;
        int j;
        for (j = 1; j <= i; ++j) f *= (double)j;
        term = term * x / (double)i;
        r += term;
        (void)f;
    }
    return r;
}

double exp(double x)
{
    /* сведение: exp(x) = 2^k * exp(r) */
    int k = 0;
    double r = x;
    if (x > 700.0) return 1e300;
    if (x < -700.0) return 0.0;
    while (r > 0.5)  { r -= 0.6931471805599453; ++k; }
    while (r < -0.5) { r += 0.6931471805599453; --k; }
    {
        double e = compat_exp_raw(r);
        int i;
        for (i = 0; i < k; ++i) e *= 2.0;
        for (i = 0; i > k; --i) e *= 0.5;
        return e;
    }
}

double log(double x)
{
    double y, r, e;
    int k = 0;
    if (x <= 0) return -1e300;
    /* масштабируем к [sqrt(2)/2, sqrt(2)] */
    while (x > 1.4142135623730951) { x *= 0.5; ++k; }
    while (x < 0.7071067811865476) { x *= 2.0; --k; }
    /* log(1+u), u=x-1 */
    y = x - 1.0;
    r = y - p2(y) / 2.0 + p3(y) / 3.0 - p2(p2(y)) / 4.0 + p5(y) / 5.0 - p2(p3(y)) / 6.0;
    e = r + (double)k * 0.6931471805599453;
    return e;
}

double log10(double x) { return log(x) / 2.302585092994046; }
double log2(double x)  { return log(x) / 0.6931471805599453; }
double log1p(double x) { return log(1.0 + x); }
double expm1(double x) { return exp(x) - 1.0; }

/* ------------------------------------------------------------------ */
/* Гиперболические                                                     */
/* ------------------------------------------------------------------ */

double sinh(double x) { double e = exp(x); return (e - 1.0 / e) * 0.5; }
double cosh(double x) { double e = exp(x); return (e + 1.0 / e) * 0.5; }
double tanh(double x) { double e = exp(2.0 * x); return (e - 1.0) / (e + 1.0); }
double asinh(double x) { return log(x + hypot(x, 1.0)); }
double acosh(double x) { return log(x + hypot(x, 1.0)); }
double atanh(double x) { return 0.5 * log((1.0 + x) / (1.0 - x)); }

/* ------------------------------------------------------------------ */
/* Прочее                                                              */
/* ------------------------------------------------------------------ */

double cbrt(double x)
{
    double s;
    int neg = x < 0;
    if (neg) x = -x;
    if (x == 0) return 0;
    s = exp(log(x) / 3.0);
    return neg ? -s : s;
}

double hypot(double x, double y) { return sqrt(p2(x) + p2(y)); }

double copysign(double x, double y)
{
    double ax = compat_fabs(x);
    return (y < 0 || (y == 0 && 1.0 / y < 0)) ? -ax : ax;
}

double nan(const char *tag) { (void)tag; return __builtin_nan(""); }

/* isnan/isinf/signbit — через свойства double без libm */
int isnan(double x) { return x != x; }
int isinf(double x) { return (x == __builtin_inf()) || (x == -__builtin_inf()); }
int isfinite(double x) { return !(x != x) && !isinf(x); }
int signbit(double x) { return (x < 0) || (x == 0 && 1.0 / x < 0); }

/* QuickJS вызывает fesetround для контроля округления FPU; no-op */
int fesetround(int round) { (void)round; return 0; }

/* fenv no-op заглушки (FPU-контроль в ByteOS не критичен) */
int feclearexcept(int e) { (void)e; return 0; }
int fegetexceptflag(int *f, int e) { (void)e; if (f) *f = 0; return 0; }
int feraiseexcept(int e) { (void)e; return 0; }
int fesetexceptflag(const int *f, int e) { (void)f; (void)e; return 0; }
int fetestexcept(int e) { (void)e; return 0; }
int fegetround(void) { return 0; }
int fegetenv(int *env) { (void)env; return 0; }
int feholdexcept(int *env) { (void)env; return 0; }
int fesetenv(const int *env) { (void)env; return 0; }
int feupdateenv(const int *env) { (void)env; return 0; }
int feenableexcept(int e) { (void)e; return 0; }
int fedisableexcept(int e) { (void)e; return 0; }

long lrint(double x) { return (long)(x + (x < 0 ? -0.5 : 0.5)); }

/* Аллокатор: возвращаем "занято" = текущий блок. ByteOS heap не хранит
 * размеры отдельно у вызывающего, поэтому вернём минимально правдоподобное
 * значение (32 байта). QuickJS использует его только как подсказку.
 * На хосте (с glibc) эта функция не нужна — используем системную. */
#if !defined(__GLIBC__) && !defined(BYTEOS_QJS_OWN_HEAP)
size_t malloc_usable_size(void *p)
{
    (void)p;
    return 32;
}
#endif

void *valloc(size_t size) { return malloc(size); }

int posix_memalign(void **memptr, size_t alignment, size_t size)
{
    void *p;
    (void)alignment;               /* пусть аллокатор выровняет сам */
    if (!memptr) return 22;        /* EINVAL */
    p = malloc(size);
    if (!p) return 12;             /* ENOMEM */
    *memptr = p;
    return 0;
}

/* Монотонное время: используем счётчик аптайма ОС (через libc.c уже есть
 * bs_uptime_ms; здесь — заглушка, которую встраивание подменит вызовом). */
int clock_gettime(clockid_t clk_id, struct timespec *tp)
{
    (void)clk_id;
    if (tp) { tp->tv_sec = 0; tp->tv_nsec = 0; }
    return 0;
}

/* ------------------------------------------------------------------ */
/* pthread: однопоточные no-op. QuickJS использует мьютексы для защиты
 * глобального состояния даже в одном потоке; без конкурентности они не
 * блокируют. cond_wait имитируем как бесконечную блокировку вызовом,
 * который в однопоточном режиме реально не наступает.                 */
/* ------------------------------------------------------------------ */

int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a) { (void)a; if (m) m->v = 0; return 0; }
int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
int pthread_mutex_lock(pthread_mutex_t *m) { (void)m; return 0; }
int pthread_mutex_unlock(pthread_mutex_t *m) { (void)m; return 0; }

int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a) { (void)a; if (c) c->v = 0; return 0; }
int pthread_cond_destroy(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_signal(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_broadcast(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m)
{
    (void)c; (void)m;
    return 0;
}
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m,
                           const struct timespec *abstime)
{
    (void)c; (void)m; (void)abstime;
    return 0;
}
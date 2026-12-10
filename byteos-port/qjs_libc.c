/*
 * qjs_libc.c — минимальный freestanding libc для js.plib (ByteOS).
 *
 * В plib нельзя линковать apps/common/libc.c (он тянет файловую подсистему
 * и app-сисколлы). Здесь — только то, что нужно QuickJS: память, строки,
 * немного stdio (в debug-пути) и strtod/atoi/qsort/abort.
 *
 * Лицензия: MIT. Код ByteOS port.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <time.h>

/* --- память: malloc/free/realloc/calloc/malloc_usable_size — в qjs_heap.c --- */

/* --- строки ------------------------------------------------------------ */

void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *dd = (unsigned char *)d;
    const unsigned char *ss = (const unsigned char *)s;
    while (n--) *dd++ = *ss++;
    return d;
}

void *memmove(void *d, const void *s, size_t n)
{
    unsigned char *dd = (unsigned char *)d;
    const unsigned char *ss = (const unsigned char *)s;
    if (dd == ss || n == 0) return d;
    if (dd < ss) { while (n--) *dd++ = *ss++; }
    else { dd += n; ss += n; while (n--) *--dd = *--ss; }
    return d;
}

void *memset(void *d, int c, size_t n)
{
    unsigned char *dd = (unsigned char *)d;
    while (n--) *dd++ = (unsigned char)c;
    return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    while (n--) { if (*pa != *pb) return (int)*pa - (int)*pb; ++pa; ++pb; }
    return 0;
}

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned char ch = (unsigned char)c;
    while (n--) { if (*p == ch) return (void *)p; ++p; }
    return 0;
}

size_t strlen(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
    while (n && *a && *a == *b) { ++a; ++b; --n; }
    if (!n) return 0;
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) {} return r; }

char *strncpy(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; ++i) d[i] = s[i];
    for (; i < n; ++i) d[i] = '\0';
    return d;
}

char *strcat(char *d, const char *s) { char *r = d; while (*d) ++d; while ((*d++ = *s++)) {} return r; }

char *strncat(char *d, const char *s, size_t n)
{
    char *r = d;
    while (*d) ++d;
    while (n-- && *s) *d++ = *s++;
    *d = '\0';
    return r;
}

char *strchr(const char *s, int c)
{
    char ch = (char)c;
    for (;; ++s) { if (*s == ch) return (char *)s; if (!*s) return 0; }
}

char *strrchr(const char *s, int c)
{
    const char *last = 0;
    char ch = (char)c;
    for (;; ++s) { if (*s == ch) last = s; if (!*s) break; }
    return (char *)last;
}

char *strstr(const char *h, const char *n)
{
    size_t nl = strlen(n);
    if (!nl) return (char *)h;
    for (; *h; ++h) if (!strncmp(h, n, nl)) return (char *)h;
    return 0;
}

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int strcasecmp(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b)) { ++a; ++b; }
    return lower((unsigned char)*a) - lower((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n)
{
    while (n && *a && lower(*a) == lower(*b)) { ++a; ++b; --n; }
    if (!n) return 0;
    return lower((unsigned char)*a) - lower((unsigned char)*b);
}

/* --- утилиты ----------------------------------------------------------- */

int atoi(const char *s)
{
    int sign = 1, v = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n') ++s;
    if (*s == '-') { sign = -1; ++s; } else if (*s == '+') ++s;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); ++s; }
    return sign * v;
}

void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *))
{
    /* простая вставками — QuickJS использует для сортировки внутренних массивов */
    unsigned char *b = (unsigned char *)base;
    size_t i, j;
    unsigned char tmp[64];
    for (i = 1; i < n; ++i) {
        size_t k = 0;
        for (k = 0; k < sz && k < sizeof tmp; ++k) tmp[k] = b[i * sz + k];
        j = i;
        while (j > 0 && cmp(b + (j - 1) * sz, tmp) > 0) {
            size_t m;
            for (m = 0; m < sz && m < sizeof tmp; ++m)
                b[j * sz + m] = b[(j - 1) * sz + m];
            --j;
        }
        for (k = 0; k < sz && k < sizeof tmp; ++k) b[j * sz + k] = tmp[k];
    }
}

void abort(void) { for (;;) {} }

/* --- stdio: в модуле потоков нет; форматы пишем в буфер, вывод — no-op --- */

static char s_printf_buf[1024] = "\x01";

int vsnprintf(char *out, size_t cap, const char *fmt, va_list ap)
{
    size_t o = 0;
    if (!out || cap == 0) return 0;
    while (*fmt) {
        if (*fmt == '%' && fmt[1]) {
            fmt++;
            if (*fmt == 's') {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "(null)";
                while (*s && o + 1 < cap) out[o++] = *s++;
            } else if (*fmt == 'd' || *fmt == 'i') {
                long v = (long)va_arg(ap, int);
                char t[32]; int k = 0; unsigned long u;
                if (v < 0) { if (o + 1 < cap) out[o++] = '-'; u = (unsigned long)(-v); }
                else u = (unsigned long)v;
                do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
                while (k && o + 1 < cap) out[o++] = t[--k];
            } else if (*fmt == 'u') {
                unsigned long u = (unsigned long)va_arg(ap, unsigned);
                char t[32]; int k = 0;
                do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
                while (k && o + 1 < cap) out[o++] = t[--k];
            } else if (*fmt == 'c') {
                if (o + 1 < cap) out[o++] = (char)va_arg(ap, int);
            } else if (*fmt == '%') {
                if (o + 1 < cap) out[o++] = '%';
            } else {
                /* прочие спецификаторы (x, f, ...) — минимально */
                if (o + 1 < cap) out[o++] = *fmt;
            }
            ++fmt;
        } else {
            if (o + 1 < cap) out[o++] = *fmt++;
        }
    }
    out[o] = '\0';
    return (int)o;
}

int snprintf(char *out, size_t cap, const char *fmt, ...)
{
    va_list ap; int r;
    va_start(ap, fmt);
    r = vsnprintf(out, cap, fmt, ap);
    va_end(ap);
    return r;
}

int sprintf(char *out, const char *fmt, ...)
{
    va_list ap; int r;
    va_start(ap, fmt);
    r = vsnprintf(out, 1024, fmt, ap);
    va_end(ap);
    return r;
}

int vsprintf(char *out, const char *fmt, va_list ap) { return vsnprintf(out, 1024, fmt, ap); }

/* В модуле нет консоли: printf/fprintf — пишем в общий буфер, наружу не идём. */
int printf(const char *fmt, ...)
{
    va_list ap; int r;
    va_start(ap, fmt);
    r = vsnprintf(s_printf_buf, sizeof s_printf_buf, fmt, ap);
    va_end(ap);
    return r;
}

int fprintf(FILE *fp, const char *fmt, ...)
{
    va_list ap; int r;
    (void)fp;
    va_start(ap, fmt);
    r = vsnprintf(s_printf_buf, sizeof s_printf_buf, fmt, ap);
    va_end(ap);
    return r;
}

int putchar(int c) { (void)c; return c; }
int fputc(int c, FILE *fp) { (void)fp; return c; }
int puts(const char *s) { (void)s; return 0; }

double strtod(const char *s, char **end)
{
    double v = 0.0, frac = 0.1;
    int sign = 1, neg = 0;
    const char *p = s;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p == '-') { sign = -1; ++p; } else if (*p == '+') ++p;
    while (*p >= '0' && *p <= '9') { v = v * 10.0 + (*p - '0'); ++p; }
    if (*p == '.') {
        ++p;
        while (*p >= '0' && *p <= '9') { v += (*p - '0') * frac; frac *= 0.1; ++p; }
    }
    if (*p == 'e' || *p == 'E') {
        int e = 0, es = 1;
        ++p;
        if (*p == '-') { es = -1; ++p; } else if (*p == '+') ++p;
        while (*p >= '0' && *p <= '9') { e = e * 10 + (*p - '0'); ++p; }
        while (e--) v = es > 0 ? v * 10.0 : v / 10.0;
    }
    (void)neg;
    if (end) *end = (char *)p;
    return sign * v;
}

float strtof(const char *s, char **end) { return (float)strtod(s, end); }

long strtol(const char *s, char **end, int base)
{
    long v = 0; int sign = 1;
    (void)base;
    while (*s == ' ' || *s == '\t') ++s;
    if (*s == '-') { sign = -1; ++s; } else if (*s == '+') ++s;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); ++s; }
    if (end) *end = (char *)s;
    return sign * v;
}

/* --- базовая математика (libm отсутствует; sqrt через аппаратный builtin) --- */
double fabs(double x) { return x < 0 ? -x : x; }
double sqrt(double x) { return __builtin_sqrt(x); }
double trunc(double x) { return (double)(long long)x; }
double floor(double x) { double t = trunc(x); return (x < 0 && t != x) ? t - 1.0 : t; }
double ceil(double x)  { double t = trunc(x); return (x > 0 && t != x) ? t + 1.0 : t; }
double round(double x) { return x < 0 ? -floor(-x + 0.5) : floor(x + 0.5); }
double fmod(double x, double y) { if (y == 0.0) return 0.0; return x - trunc(x / y) * y; }
double fmin(double a, double b) { return a < b ? a : b; }
double fmax(double a, double b) { return a > b ? a : b; }

/* pow: целый показатель — умножением, иначе exp(e*log(b)) из compat */
double pow(double b, double e)
{
    double r = 1.0;
    long long n = (long long)e;
    int neg = 0;
    if ((double)n == e && n > -1000 && n < 1000) {
        if (n < 0) { neg = 1; n = -n; }
        while (n-- > 0) r *= b;
        return neg ? 1.0 / r : r;
    }
    if (b < 0) return 0.0;              /* дробная степень отрицательного */
    return exp(e * log(b));
}

/* --- время: в модуле реальных часов нет; отдаём монотонный ноль --- */
struct timeval { long tv_sec; long tv_usec; };
int gettimeofday(struct timeval *tv, void *tz) { (void)tz; if (tv) { tv->tv_sec = 0; tv->tv_usec = 0; } return 0; }


/* localtime_r: в модуле часов нет; отдаём нулевую дату (1970-01-01) */
struct tm *localtime_r(const time_t *t, struct tm *out)
{
    (void)t;
    if (out) {
        out->tm_sec = 0; out->tm_min = 0; out->tm_hour = 0;
        out->tm_mday = 1; out->tm_mon = 0; out->tm_year = 70;
        out->tm_wday = 4; out->tm_yday = 0; out->tm_isdst = 0;
    }
    return out;
}

/*
 * byteos_qjs.c — адаптер встраивания QuickJS 2024-01-13 в ByteOS.
 *
 * Задача этого файла: дать браузеру/ОС минимальный интерфейс исполнения
 * скриптов, совместимый по духу с прежним js_run_impl, но на движке QuickJS
 * (полноценный ES2020: async/await, классы, Map/Set, генераторы, промисы).
 *
 * Лицензия: MIT, см. quickjs-2024-01-13/LICENSE.
 * Этот файл — новая обвязка ByteOS поверх QuickJS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "quickjs.h"
#ifdef BYTEOS_QJS_USE_COMPAT
#include "byteos_qjs_compat.h"
#endif

/* --- контекст движка: один на процесс -------------------------------- */
static JSRuntime *s_rt;
static JSContext  *s_ctx;

/* Создать контекст QuickJS (вызывается один раз). 0 при неудаче. */
int byteos_qjs_init(void)
{
    if (s_ctx) return 1;               /* уже инициализировано */
    s_rt = JS_NewRuntime();
    if (!s_rt) return 0;
    s_ctx = JS_NewContext(s_rt);
    if (!s_ctx) { JS_FreeRuntime(s_rt); s_rt = 0; return 0; }
    JS_SetMemoryLimit(s_rt, 128u * 1024u * 1024u);   /* страховка от вечных скриптов */
    return 1;
}

/* Очистить контекст (необязательно; обычно живёт всё время процесса). */
void byteos_qjs_destroy(void)
{
    if (s_ctx) JS_FreeContext(s_ctx);
    if (s_rt)  JS_FreeRuntime(s_rt);
    s_ctx = 0; s_rt = 0;
}

/* Выполнить скрипт. Возвращает 0 при успехе; в out (out_cap) кладёт строковый
 * результат финального выражения (лучшее приближение). 1 — синтаксис/ошибка
 * исполнения, текст ошибки — в out. */
int byteos_qjs_run(const char *src, unsigned len, char *out, unsigned out_cap)
{
    JSValue v, r;
    const char *str;
    size_t slen;

    if (!s_ctx) return 1;
    if (!src || !out || out_cap == 0u) return 1;
    out[0] = '\0';
    v = JS_Eval(s_ctx, src, len, "<inline>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(v)) {
        r = JS_GetException(s_ctx);
        str = JS_ToCStringLen(s_ctx, &slen, r);
        if (str) { if (slen >= out_cap) slen = out_cap - 1u; memcpy(out, str, slen); out[slen] = '\0'; }
        JS_FreeCString(s_ctx, str);
        JS_FreeValue(s_ctx, r);
        JS_FreeValue(s_ctx, v);
        return 1;
    }
    /* числовой/строковый результат финального выражения */
    r = JS_ToString(s_ctx, v);
    if (!JS_IsException(r)) {
        str = JS_ToCStringLen(s_ctx, &slen, r);
        if (str) { if (slen >= out_cap) slen = out_cap - 1u; memcpy(out, str, slen); out[slen] = '\0'; }
        JS_FreeCString(s_ctx, str);
    }
    JS_FreeValue(s_ctx, r);
    JS_FreeValue(s_ctx, v);
    return 0;
}

#ifdef BYTEOS_QJS_STANDALONE_TEST
/* Простой самопроверочный main (для хостового теста: gcc byteos_qjs.c + движок) */
int main(void)
{
    char out[512];

    if (!byteos_qjs_init()) { fprintf(stderr, "init failed\n"); return 2; }
    if (byteos_qjs_run("async function f(){return 42} 1+1", (unsigned)strlen("async function f(){return 42} 1+1"), out, sizeof out) != 0) {
        fprintf(stderr, "run error: %s\n", out); return 1;
    }
    printf("result=[%s]\n", out);
    byteos_qjs_run("class A{constructor(v){this.v=v}} new A(7).v", (unsigned)strlen("class A{constructor(v){this.v=v}} new A(7).v"), out, sizeof out);
    printf("class=[%s]\n", out);
    byteos_qjs_run("Math.round(Math.sin(1.57079632679))", (unsigned)strlen("Math.round(Math.sin(1.57079632679))"), out, sizeof out);
    printf("sin(pi/2)=[%s]\n", out);
    byteos_qjs_run("Math.round(Math.log(Math.E))", (unsigned)strlen("Math.round(Math.log(Math.E))"), out, sizeof out);
    printf("log(e)=[%s]\n", out);
    byteos_qjs_destroy();
    return 0;
}
#endif
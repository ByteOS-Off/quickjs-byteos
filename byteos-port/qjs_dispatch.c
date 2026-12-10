/*
 * qjs_dispatch.c — DOM-мост и ABI js.plib поверх QuickJS (ByteOS).
 *
 * Заменяет прежний самописный движок (lexer/parser/eval/dispatch), сохраняя
 * РОВНО тот же набор экспортов, который ждёт браузер:
 *   js_run_impl, js_set_global_str_impl, js_set_global_num_impl,
 *   js_bind_host_impl, js_dom_*_impl, js_env_reset_impl, js_set_http_impl.
 *
 * DOM: таблица элементов s_els + привязка к JS через объекты QuickJS с
 * accessor'ами (textContent/innerHTML/id/className/value/href) и методами
 * (appendChild/removeChild/setAttribute/getAttribute/querySelector/
 * addEventListener/innerHTML). js_dom_body_html_impl сериализует дерево body.
 *
 * Лицензия: MIT. Код ByteOS port.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "quickjs.h"

#define QJS_EXPORT __attribute__((visibility("default")))

#define DOM_ELS 256

typedef struct {
    int  used;
    char id[48];
    char tag[16];
    char name[48];
    char value[160];
    char text[160];
    char href[160];
    char title[80];
    char cls[96];
    int  parent;
    int  kids[16];
    unsigned nkids;
} qel_t;

/* .bss не маппится в plib — только .data с ненулевым инициализатором. */
static qel_t s_els[DOM_ELS] = { { .used = 1, .id = "\x01" } };
static char  s_doc_title[96] = "\x01";
static char  s_doc_href[192] = "\x01";
static char  s_doc_write[4096] = "\x01";
static unsigned s_doc_write_len = 0xFFFFu;

static JSRuntime *s_rt;
static JSContext *s_ctx;

static void cstr_copy(char *d, unsigned cap, const char *s)
{
    unsigned i = 0;
    if (!d || !cap) return;
    if (s) { while (s[i] && i + 1u < cap) { d[i] = s[i]; ++i; } }
    d[i] = '\0';
}

static qel_t *el_at(int slot)
{
    if (slot < 0 || slot >= DOM_ELS) return 0;
    return s_els[slot].used ? &s_els[slot] : 0;
}

static int el_alloc(void)
{
    for (int i = 1; i < DOM_ELS; ++i)
        if (!s_els[i].used) { s_els[i].used = 1; s_els[i].parent = -1; s_els[i].nkids = 0; s_els[i].id[0] = 0; s_els[i].tag[0] = 0; return i; }
    return -1;
}

static qel_t *el_by_id(const char *id, unsigned len)
{
    if (!id || !len) return 0;
    for (int i = 0; i < DOM_ELS; ++i) {
        if (!s_els[i].used) continue;
        unsigned k = 0;
        while (k < len && s_els[i].id[k] && s_els[i].id[k] == id[k]) ++k;
        if (k == len && s_els[i].id[k] == '\0') return &s_els[i];
    }
    return 0;
}

static void el_append(int parent, int child)
{
    qel_t *p = el_at(parent), *c = el_at(child);
    if (!p || !c || parent == child) return;
    if (c->parent >= 0) {                 /* отцепить от старого родителя */
        qel_t *op = el_at(c->parent);
        if (op) {
            for (unsigned i = 0; i < op->nkids; ++i)
                if (op->kids[i] == child) {
                    for (unsigned j = i; j + 1u < op->nkids; ++j) op->kids[j] = op->kids[j + 1];
                    --op->nkids; break;
                }
        }
    }
    if (p->nkids < 16u) { p->kids[p->nkids++] = child; c->parent = parent; }
}

/* --- JS-представление элемента ---------------------------------------- */

#define EL_SLOT_KEY "___slot"

static int slot_of(JSContext *ctx, JSValueConst v)
{
    JSValue s = JS_GetPropertyStr(ctx, v, EL_SLOT_KEY);
    int32_t n = -1;
    if (JS_IsNumber(s)) JS_ToInt32(ctx, &n, s);
    JS_FreeValue(ctx, s);
    return n;
}

static JSValue make_el(JSContext *ctx, int slot);

/* getter/setter accessor'ов (JS_CFUNC_getter_magic / setter_magic) */
static JSValue el_get_prop(JSContext *ctx, JSValueConst this_val, int magic)
{
    int slot = slot_of(ctx, this_val);
    qel_t *e = el_at(slot);
    if (!e) return JS_NULL;
    switch (magic) {
    case 0: return JS_NewString(ctx, e->text);
    case 1: return JS_NewString(ctx, e->id);
    case 2: return JS_NewString(ctx, e->cls);
    case 3: return JS_NewString(ctx, e->value);
    case 4: return JS_NewString(ctx, e->href);
    default: return JS_NewString(ctx, e->text);
    }
}

static JSValue el_set_prop(JSContext *ctx, JSValueConst this_val,
                           JSValueConst val, int magic)
{
    int slot = slot_of(ctx, this_val);
    qel_t *e = el_at(slot);
    const char *s;
    if (!e) return JS_UNDEFINED;
    s = JS_ToCString(ctx, val);
    if (!s) return JS_UNDEFINED;
    switch (magic) {
    case 0: cstr_copy(e->text, sizeof e->text, s); break;
    case 1: cstr_copy(e->id, sizeof e->id, s); break;
    case 2: cstr_copy(e->cls, sizeof e->cls, s); break;
    case 3: cstr_copy(e->value, sizeof e->value, s); break;
    case 4: cstr_copy(e->href, sizeof e->href, s); break;
    }
    JS_FreeCString(ctx, s);
    return JS_UNDEFINED;
}

/* appendChild(child) — this=родитель */
static JSValue el_append_child(JSContext *ctx, JSValueConst this_val,
                               int argc, JSValueConst *argv)
{
    int me = slot_of(ctx, this_val);
    int ch = (argc >= 1) ? slot_of(ctx, argv[0]) : -1;
    if (me >= 0 && ch >= 0) el_append(me, ch);
    return argc >= 1 ? JS_DupValue(ctx, argv[0]) : JS_UNDEFINED;
}

static JSValue el_remove_child(JSContext *ctx, JSValueConst this_val,
                               int argc, JSValueConst *argv)
{
    (void)ctx; (void)this_val; (void)argc; (void)argv;
    return JS_UNDEFINED;
}

static JSValue el_set_attribute(JSContext *ctx, JSValueConst this_val,
                                int argc, JSValueConst *argv)
{
    int slot = slot_of(ctx, this_val);
    qel_t *e = el_at(slot);
    const char *k, *v;
    if (!e || argc < 2) return JS_UNDEFINED;
    k = JS_ToCString(ctx, argv[0]);
    v = JS_ToCString(ctx, argv[1]);
    if (k && v) {
        if (!strcmp(k, "id")) cstr_copy(e->id, sizeof e->id, v);
        else if (!strcmp(k, "class")) cstr_copy(e->cls, sizeof e->cls, v);
        else if (!strcmp(k, "href")) cstr_copy(e->href, sizeof e->href, v);
        else if (!strcmp(k, "title")) cstr_copy(e->title, sizeof e->title, v);
        else if (!strcmp(k, "value")) cstr_copy(e->value, sizeof e->value, v);
        else if (!strcmp(k, "src")) cstr_copy(e->href, sizeof e->href, v);
    }
    if (k) JS_FreeCString(ctx, k);
    if (v) JS_FreeCString(ctx, v);
    return JS_UNDEFINED;
}

static JSValue el_get_attribute(JSContext *ctx, JSValueConst this_val,
                                int argc, JSValueConst *argv)
{
    int slot = slot_of(ctx, this_val);
    qel_t *e = el_at(slot);
    const char *k;
    if (!e || argc < 1) return JS_NULL;
    k = JS_ToCString(ctx, argv[0]);
    if (!k) return JS_NULL;
    {
        JSValue r = JS_NULL;
        if (!strcmp(k, "id")) r = JS_NewString(ctx, e->id);
        else if (!strcmp(k, "class")) r = JS_NewString(ctx, e->cls);
        else if (!strcmp(k, "href")) r = JS_NewString(ctx, e->href);
        else if (!strcmp(k, "title")) r = JS_NewString(ctx, e->title);
        else if (!strcmp(k, "value")) r = JS_NewString(ctx, e->value);
        JS_FreeCString(ctx, k);
        return r;
    }
}

/* querySelector(sel): только "#id" и "tag" — минимум для скриптов */
static JSValue el_query_selector(JSContext *ctx, JSValueConst this_val,
                                 int argc, JSValueConst *argv)
{
    const char *sel;
    (void)this_val;
    if (argc < 1) return JS_NULL;
    sel = JS_ToCString(ctx, argv[0]);
    if (!sel) return JS_NULL;
    {
        JSValue r = JS_NULL;
        if (sel[0] == '#') {
            qel_t *e = el_by_id(sel + 1, (unsigned)strlen(sel + 1));
            if (e) r = make_el(ctx, (int)(e - s_els));
        } else {
            for (int i = 0; i < DOM_ELS; ++i)
                if (s_els[i].used && !strcmp(s_els[i].tag, sel)) { r = make_el(ctx, i); break; }
        }
        JS_FreeCString(ctx, sel);
        return r;
    }
}

static JSValue el_noop(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)ctx; (void)this_val; (void)argc; (void)argv;
    return JS_UNDEFINED;
}

/* Создать JS-объект элемента с accessor'ами и методами. */
static JSValue make_el(JSContext *ctx, int slot)
{
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, EL_SLOT_KEY, JS_NewInt32(ctx, slot));

    { const char *names[5] = {"textContent","id","className","value","href"};
      int m;
      for (m = 0; m < 5; ++m) {
          JSValue g = JS_NewCFunction2(ctx, (JSCFunction *)el_get_prop, "g", 0, JS_CFUNC_getter_magic, m);
          JSValue st = JS_NewCFunction2(ctx, (JSCFunction *)el_set_prop, "s", 1, JS_CFUNC_setter_magic, m);
          JS_DefinePropertyGetSet(ctx, o, JS_NewAtom(ctx, names[m]), g, st, 0);
      }
    }
    {
      JSValue g = JS_NewCFunction2(ctx, (JSCFunction *)el_get_prop, "g", 0, JS_CFUNC_getter_magic, 0);
      JSValue st = JS_NewCFunction2(ctx, (JSCFunction *)el_set_prop, "s", 1, JS_CFUNC_setter_magic, 0);
      JS_DefinePropertyGetSet(ctx, o, JS_NewAtom(ctx, "innerText"), g, st, 0);
      g = JS_NewCFunction2(ctx, (JSCFunction *)el_get_prop, "g", 0, JS_CFUNC_getter_magic, 0);
      st = JS_NewCFunction2(ctx, (JSCFunction *)el_set_prop, "s", 1, JS_CFUNC_setter_magic, 0);
      JS_DefinePropertyGetSet(ctx, o, JS_NewAtom(ctx, "innerHTML"), g, st, 0);
    }
    JS_SetPropertyStr(ctx, o, "appendChild", JS_NewCFunction(ctx, el_append_child, "appendChild", 1));
    JS_SetPropertyStr(ctx, o, "removeChild", JS_NewCFunction(ctx, el_remove_child, "removeChild", 1));
    JS_SetPropertyStr(ctx, o, "setAttribute", JS_NewCFunction(ctx, el_set_attribute, "setAttribute", 2));
    JS_SetPropertyStr(ctx, o, "getAttribute", JS_NewCFunction(ctx, el_get_attribute, "getAttribute", 1));
    JS_SetPropertyStr(ctx, o, "querySelector", JS_NewCFunction(ctx, el_query_selector, "querySelector", 1));
    JS_SetPropertyStr(ctx, o, "querySelectorAll", JS_NewCFunction(ctx, el_noop, "querySelectorAll", 1));
    JS_SetPropertyStr(ctx, o, "addEventListener", JS_NewCFunction(ctx, el_noop, "addEventListener", 2));
    JS_SetPropertyStr(ctx, o, "removeEventListener", JS_NewCFunction(ctx, el_noop, "removeEventListener", 2));
    JS_SetPropertyStr(ctx, o, "getElementsByTagName", JS_NewCFunction(ctx, el_noop, "getElementsByTagName", 1));
    JS_SetPropertyStr(ctx, o, "focus", JS_NewCFunction(ctx, el_noop, "focus", 0));
    {   /* style/classList — пустые объекты-заглушки (не роняют скрипты) */
        JSValue st = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, st, "setProperty", JS_NewCFunction(ctx, el_noop, "setProperty", 2));
        JS_SetPropertyStr(ctx, o, "style", st);
        JSValue cl = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, cl, "add", JS_NewCFunction(ctx, el_noop, "add", 1));
        JS_SetPropertyStr(ctx, cl, "remove", JS_NewCFunction(ctx, el_noop, "remove", 1));
        JS_SetPropertyStr(ctx, cl, "toggle", JS_NewCFunction(ctx, el_noop, "toggle", 1));
        JS_SetPropertyStr(ctx, cl, "contains", JS_NewCFunction(ctx, el_noop, "contains", 1));
        JS_SetPropertyStr(ctx, o, "classList", cl);
    }
    return o;
}

/* --- document ---------------------------------------------------------- */

static JSValue doc_create_element(JSContext *ctx, JSValueConst this_val,
                                  int argc, JSValueConst *argv)
{
    int slot = el_alloc();
    const char *tag;
    (void)this_val;
    if (slot < 0) return JS_NULL;
    tag = (argc >= 1) ? JS_ToCString(ctx, argv[0]) : 0;
    cstr_copy(s_els[slot].tag, sizeof s_els[slot].tag, tag ? tag : "div");
    if (tag) JS_FreeCString(ctx, tag);
    return make_el(ctx, slot);
}

static JSValue doc_create_text(JSContext *ctx, JSValueConst this_val,
                               int argc, JSValueConst *argv)
{
    int slot = el_alloc();
    const char *t;
    (void)this_val;
    if (slot < 0) return JS_NULL;
    cstr_copy(s_els[slot].tag, sizeof s_els[slot].tag, "#text");
    t = (argc >= 1) ? JS_ToCString(ctx, argv[0]) : 0;
    if (t) { cstr_copy(s_els[slot].text, sizeof s_els[slot].text, t); JS_FreeCString(ctx, t); }
    return make_el(ctx, slot);
}

static JSValue doc_get_element_by_id(JSContext *ctx, JSValueConst this_val,
                                     int argc, JSValueConst *argv)
{
    const char *id;
    qel_t *e;
    (void)this_val;
    if (argc < 1) return JS_NULL;
    id = JS_ToCString(ctx, argv[0]);
    if (!id) return JS_NULL;
    e = el_by_id(id, (unsigned)strlen(id));
    JS_FreeCString(ctx, id);
    return e ? make_el(ctx, (int)(e - s_els)) : JS_NULL;
}

static JSValue doc_query_selector(JSContext *ctx, JSValueConst this_val,
                                  int argc, JSValueConst *argv)
{
    return el_query_selector(ctx, this_val, argc, argv);
}

static JSValue doc_write(JSContext *ctx, JSValueConst this_val,
                         int argc, JSValueConst *argv)
{
    (void)this_val;
    for (int i = 0; i < argc; ++i) {
        const char *s = JS_ToCString(ctx, argv[i]);
        if (s) {
            unsigned n = (unsigned)strlen(s);
            if (s_doc_write_len == 0xFFFFu) s_doc_write_len = 0u;
            while (n-- && s_doc_write_len + 1u < sizeof s_doc_write)
                s_doc_write[s_doc_write_len++] = *s++;
            s_doc_write[s_doc_write_len] = '\0';
            JS_FreeCString(ctx, s);
        }
    }
    return JS_UNDEFINED;
}

static int find_body(void)
{
    for (int i = 0; i < DOM_ELS; ++i)
        if (s_els[i].used && !strcmp(s_els[i].tag, "body")) return i;
    return -1;
}

static void qjs_install_document(void)
{
    JSValue g = JS_GetGlobalObject(s_ctx);
    JSValue doc = JS_NewObject(s_ctx);
    int bslot, hslot;

    JS_SetPropertyStr(s_ctx, doc, "createElement",
        JS_NewCFunction(s_ctx, doc_create_element, "createElement", 1));
    JS_SetPropertyStr(s_ctx, doc, "createTextNode",
        JS_NewCFunction(s_ctx, doc_create_text, "createTextNode", 1));
    JS_SetPropertyStr(s_ctx, doc, "getElementById",
        JS_NewCFunction(s_ctx, doc_get_element_by_id, "getElementById", 1));
    JS_SetPropertyStr(s_ctx, doc, "querySelector",
        JS_NewCFunction(s_ctx, doc_query_selector, "querySelector", 1));
    JS_SetPropertyStr(s_ctx, doc, "querySelectorAll",
        JS_NewCFunction(s_ctx, el_noop, "querySelectorAll", 1));
    JS_SetPropertyStr(s_ctx, doc, "getElementsByTagName",
        JS_NewCFunction(s_ctx, el_noop, "getElementsByTagName", 1));
    JS_SetPropertyStr(s_ctx, doc, "write",
        JS_NewCFunction(s_ctx, doc_write, "write", 1));
    JS_SetPropertyStr(s_ctx, doc, "writeln",
        JS_NewCFunction(s_ctx, doc_write, "writeln", 1));
    JS_SetPropertyStr(s_ctx, doc, "addEventListener",
        JS_NewCFunction(s_ctx, el_noop, "addEventListener", 2));
    JS_SetPropertyStr(s_ctx, doc, "removeEventListener",
        JS_NewCFunction(s_ctx, el_noop, "removeEventListener", 2));
    JS_SetPropertyStr(s_ctx, doc, "readyState", JS_NewString(s_ctx, "complete"));

    /* body / documentElement */
    hslot = el_alloc();
    if (hslot >= 0) {
        cstr_copy(s_els[hslot].tag, sizeof s_els[hslot].tag, "html");
        JS_SetPropertyStr(s_ctx, doc, "documentElement", make_el(s_ctx, hslot));
    }
    bslot = el_alloc();
    if (bslot >= 0) {
        cstr_copy(s_els[bslot].tag, sizeof s_els[bslot].tag, "body");
        JS_SetPropertyStr(s_ctx, doc, "body", make_el(s_ctx, bslot));
        if (hslot >= 0) el_append(hslot, bslot);
    }
    JS_SetPropertyStr(s_ctx, g, "document", doc);
    JS_FreeValue(s_ctx, g);
}

/* --- инициализация движка ---------------------------------------------- */

static int qjs_ready(void)
{
    if (s_ctx) return 1;
    s_rt = JS_NewRuntime();
    if (!s_rt) return 0;
    s_ctx = JS_NewContext(s_rt);
    if (!s_ctx) { JS_FreeRuntime(s_rt); s_rt = 0; return 0; }
    JS_SetMemoryLimit(s_rt, 128u * 1024u * 1024u);
    qjs_install_document();
    return 1;
}

/* --- ABI: экспорты ----------------------------------------------------- */

QJS_EXPORT int js_run_impl(const char *src, unsigned len, char *out, unsigned out_cap)
{
    JSValue v;
    if (!out || out_cap == 0u) return -2;
    out[0] = '\0';
    if (!qjs_ready()) return -2;
    v = JS_Eval(s_ctx, src, len, "<inline>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(v)) {
        JSValue ex = JS_GetException(s_ctx);
        const char *s = JS_ToCString(s_ctx, ex);
        if (s) {
            unsigned k = 0;
            while (s[k] && k + 1u < out_cap) { out[k] = s[k]; ++k; }
            out[k] = '\0';
            JS_FreeCString(s_ctx, s);
        }
        JS_FreeValue(s_ctx, ex);
        JS_FreeValue(s_ctx, v);
        return -1;
    }
    {
        JSValue str = JS_ToString(s_ctx, v);
        if (!JS_IsException(str)) {
            const char *s = JS_ToCString(s_ctx, str);
            if (s) {
                unsigned k = 0;
                while (s[k] && k + 1u < out_cap) { out[k] = s[k]; ++k; }
                out[k] = '\0';
                JS_FreeCString(s_ctx, s);
            }
            JS_FreeValue(s_ctx, str);
        }
    }
    JS_FreeValue(s_ctx, v);
    return 0;
}

QJS_EXPORT int js_set_global_str_impl(const char *name, const char *value)
{
    if (!qjs_ready()) return -1;
    {
        JSValue g = JS_GetGlobalObject(s_ctx);
        JS_SetPropertyStr(s_ctx, g, name, JS_NewString(s_ctx, value ? value : ""));
        JS_FreeValue(s_ctx, g);
    }
    return 0;
}

QJS_EXPORT int js_set_global_num_impl(const char *name, double value)
{
    if (!qjs_ready()) return -1;
    {
        JSValue g = JS_GetGlobalObject(s_ctx);
        JS_SetPropertyStr(s_ctx, g, name, JS_NewFloat64(s_ctx, value));
        JS_FreeValue(s_ctx, g);
    }
    return 0;
}

QJS_EXPORT void js_bind_host_impl(void *ctxp, const char *name) { (void)ctxp; (void)name; }
QJS_EXPORT void js_set_http_impl(void *fn) { (void)fn; }

QJS_EXPORT void js_env_reset_impl(void) { /* контекст сохраняем между скриптами */ }

QJS_EXPORT void js_dom_reset_impl(void)
{
    for (int i = 0; i < DOM_ELS; ++i) s_els[i].used = 0;
    s_doc_title[0] = '\0';
    s_doc_href[0] = '\0';
    s_doc_write[0] = '\0';
    s_doc_write_len = 0u;
    if (s_ctx) qjs_install_document();   /* пересоздать document/body */
}

QJS_EXPORT int js_dom_add_el_impl(const char *id, const char *tag,
                                  const char *name, const char *value,
                                  const char *text, const char *href,
                                  const char *title)
{
    qel_t *e = 0;
    if (id && id[0]) {
        e = el_by_id(id, (unsigned)strlen(id));
        if (!e) { int s = el_alloc(); if (s >= 0) e = &s_els[s]; }
    } else {
        int s = el_alloc(); if (s >= 0) e = &s_els[s];
    }
    if (!e) return -1;
    cstr_copy(e->id, sizeof e->id, id);
    cstr_copy(e->tag, sizeof e->tag, tag);
    cstr_copy(e->name, sizeof e->name, name);
    cstr_copy(e->value, sizeof e->value, value);
    cstr_copy(e->text, sizeof e->text, text);
    cstr_copy(e->href, sizeof e->href, href);
    cstr_copy(e->title, sizeof e->title, title);
    return (int)(e - s_els);
}

static int prop_copy(const char *prop, const qel_t *e, char *out, unsigned cap)
{
    if (!strcmp(prop, "text") || !strcmp(prop, "textContent") || !strcmp(prop, "innerText"))
        { cstr_copy(out, cap, e->text); return 0; }
    if (!strcmp(prop, "value")) { cstr_copy(out, cap, e->value); return 0; }
    if (!strcmp(prop, "href") || !strcmp(prop, "src")) { cstr_copy(out, cap, e->href); return 0; }
    if (!strcmp(prop, "title")) { cstr_copy(out, cap, e->title); return 0; }
    if (!strcmp(prop, "class") || !strcmp(prop, "className")) { cstr_copy(out, cap, e->cls); return 0; }
    if (!strcmp(prop, "id")) { cstr_copy(out, cap, e->id); return 0; }
    if (!strcmp(prop, "name")) { cstr_copy(out, cap, e->name); return 0; }
    if (!strcmp(prop, "tag")) { cstr_copy(out, cap, e->tag); return 0; }
    return -1;
}

QJS_EXPORT int js_dom_get_str_impl(const char *id, const char *prop,
                                   char *out, unsigned cap)
{
    qel_t *e = el_by_id(id, (unsigned)(id ? strlen(id) : 0));
    if (!e || !prop || !out) return -1;
    return prop_copy(prop, e, out, cap);
}

QJS_EXPORT int js_dom_set_str_impl(const char *id, const char *prop, const char *val)
{
    qel_t *e = el_by_id(id, (unsigned)(id ? strlen(id) : 0));
    if (!e || !prop) return -1;
    if (!strcmp(prop, "text") || !strcmp(prop, "textContent")) { cstr_copy(e->text, sizeof e->text, val); return 0; }
    if (!strcmp(prop, "value")) { cstr_copy(e->value, sizeof e->value, val); return 0; }
    if (!strcmp(prop, "href") || !strcmp(prop, "src")) { cstr_copy(e->href, sizeof e->href, val); return 0; }
    if (!strcmp(prop, "title")) { cstr_copy(e->title, sizeof e->title, val); return 0; }
    if (!strcmp(prop, "class") || !strcmp(prop, "className")) { cstr_copy(e->cls, sizeof e->cls, val); return 0; }
    return -1;
}

QJS_EXPORT void js_dom_set_doc_impl(const char *prop, const char *val)
{
    if (!prop) return;
    if (!strcmp(prop, "title")) cstr_copy(s_doc_title, sizeof s_doc_title, val);
    else if (!strcmp(prop, "href")) cstr_copy(s_doc_href, sizeof s_doc_href, val);
}

QJS_EXPORT int js_dom_get_doc_impl(const char *prop, char *out, unsigned cap)
{
    if (!prop || !out) return -1;
    if (!strcmp(prop, "title")) { cstr_copy(out, cap, s_doc_title); return 0; }
    if (!strcmp(prop, "href")) { cstr_copy(out, cap, s_doc_href); return 0; }
    return -1;
}

QJS_EXPORT int js_dom_take_written_impl(char *out, unsigned cap)
{
    unsigned n;
    if (!out || !cap) return 0;
    n = (s_doc_write_len == 0xFFFFu) ? 0u : s_doc_write_len;
    if (n >= cap) n = cap - 1u;
    for (unsigned i = 0; i < n; ++i) out[i] = s_doc_write[i];
    out[n] = '\0';
    s_doc_write_len = 0u;
    s_doc_write[0] = '\0';
    return (int)n;
}

QJS_EXPORT void js_dom_finalize_impl(void) { }

/* --- сериализация дерева body в HTML ----------------------------------- */

static void esc(char *out, unsigned cap, unsigned *o, const char *s)
{
    while (s && *s) {
        char c = *s++;
        if (c == '<') { if (*o + 4u < cap) { out[(*o)++] = '&'; out[(*o)++] = 'l'; out[(*o)++] = 't'; out[(*o)++] = ';'; } }
        else if (c == '>') { if (*o + 4u < cap) { out[(*o)++] = '&'; out[(*o)++] = 'g'; out[(*o)++] = 't'; out[(*o)++] = ';'; } }
        else if (c == '&') { if (*o + 5u < cap) { out[(*o)++] = '&'; out[(*o)++] = 'a'; out[(*o)++] = 'm'; out[(*o)++] = 'p'; out[(*o)++] = ';'; } }
        else if (*o + 1u < cap) out[(*o)++] = c;
    }
}

static void ser_one(int slot, char *out, unsigned cap, unsigned *o)
{
    qel_t *e = el_at(slot);
    if (!e) return;
    if (!strcmp(e->tag, "#text")) { esc(out, cap, o, e->text); return; }
    if (*o + 2u < cap) { out[(*o)++] = '<'; }
    { const char *t = e->tag[0] ? e->tag : "div"; while (*t && *o + 1u < cap) out[(*o)++] = *t++; }
    if (e->id[0]) { const char *p = " id=\""; while (*p && *o + 1u < cap) out[(*o)++] = *p++; esc(out, cap, o, e->id); if (*o + 1u < cap) out[(*o)++] = '"'; }
    if (e->cls[0]) { const char *p = " class=\""; while (*p && *o + 1u < cap) out[(*o)++] = *p++; esc(out, cap, o, e->cls); if (*o + 1u < cap) out[(*o)++] = '"'; }
    if (e->href[0]) { const char *p = " href=\""; while (*p && *o + 1u < cap) out[(*o)++] = *p++; esc(out, cap, o, e->href); if (*o + 1u < cap) out[(*o)++] = '"'; }
    if (*o + 1u < cap) out[(*o)++] = '>';
    esc(out, cap, o, e->text);
    for (unsigned i = 0; i < e->nkids; ++i) ser_one(e->kids[i], out, cap, o);
    if (*o + 2u < cap) { out[(*o)++] = '<'; out[(*o)++] = '/'; }
    { const char *t = e->tag[0] ? e->tag : "div"; while (*t && *o + 1u < cap) out[(*o)++] = *t++; }
    if (*o + 1u < cap) out[(*o)++] = '>';
}

QJS_EXPORT int js_dom_body_html_impl(char *out, unsigned cap)
{
    int body = find_body();
    unsigned o = 0;
    if (!out || cap < 8u) return 0;
    out[0] = '\0';
    if (body < 0 || s_els[body].nkids == 0u) return 0;
    for (unsigned i = 0; i < s_els[body].nkids; ++i) ser_one(s_els[body].kids[i], out, cap, &o);
    out[o] = '\0';
    return (int)o;
}
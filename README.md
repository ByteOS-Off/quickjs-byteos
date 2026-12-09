# QuickJS for ByteOS

Порт движка [QuickJS](https://bellard.org/quickjs/) (2024-01-13, MIT) в операционную
систему ByteOS. Замена самописного JS-интерпретатора (lexer/parser/eval/dispatch) на
полноценный движок ES2020: async/await, классы, Map/Set, генераторы, промисы — нативно.

## Структура
- `quickjs-2024-01-13/` — исходники QuickJS (upstream, MIT, лицензия сохранена).
- `byteos-port/byteos_qjs.c` — адаптер встраивания в ByteOS (обвязка поверх движка).
- `byteos-legacy/` — прежний самописный JS-движок ByteOS (`.bak`, для справки).

## Сборка адаптера (хост-тест)
```
gcc -std=c11 -D_GNU_SOURCE -DCONFIG_VERSION='"2024-01-13"' -DCONFIG_BIGNUM   -I quickjs-2024-01-13 -DBYTEOS_QJS_STANDALONE_TEST   byteos-port/byteos_qjs.c quickjs-2024-01-13/*.c -lm -lpthread -o /tmp/qjs_test
```

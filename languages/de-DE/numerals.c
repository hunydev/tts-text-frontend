/* German numerals (2026-12-29): the unit before the ten (siebenundvierzig), one word below a million,
   the forms of 1, the hundreds of a year and the endings of an ordinal. docs/european/de-reading.ko.md. */
#include "german.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    char *s;
    size_t n, cap;
    int bad;
} text_t;
static void put(text_t *o, const char *s) {
    size_t w = s ? strlen(s) : 0;
    if (!s || o->n + w >= o->cap) {
        o->bad = 1;
        return;
    }
    memcpy(o->s + o->n, s, w + 1);
    o->n += w;
}
static const char *word(const ttf_engine_t *e, unsigned n) {
    char key[12];
    snprintf(key, sizeof(key), "%u", n);
    return ttf_resource_get(e, "eu_number", DE, key, NULL);
}
/* last: the end of the number, where 1 is eins */
static void below_hundred(const ttf_engine_t *e, text_t *o, unsigned n, int last) {
    if (n == 1)
        put(o, last ? word(e, 1) : "ein");
    else if (n <= 20 || n % 10 == 0)
        put(o, word(e, n));
    else {
        put(o, n % 10 == 1 ? "ein" : word(e, n % 10));
        put(o, "und");
        put(o, word(e, n / 10 * 10));
    }
}
static void below_million(const ttf_engine_t *e, text_t *o, unsigned n, int last) {
    if (n >= 1000) {
        below_million(e, o, n / 1000, 0);
        put(o, word(e, 1000));
        n %= 1000;
    }
    if (n >= 100) {
        below_hundred(e, o, n / 100, 0);
        put(o, word(e, 100));
        n %= 100;
    }
    if (n)
        below_hundred(e, o, n, last);
}
static const char *one(char form) {
    switch (form) {
    case 'm': case 'c': return "ein";
    case 'f': return "eine";
    case 'a': return "einen";
    case 'd': return "einem";
    case 'g': return "einer";
    case 'e': return "eines";
    default: return "eins";
    }
}
size_t de_cardinal(const ttf_engine_t *e, const char *s, size_t n, char form, char *out, size_t cap) {
    static const struct { size_t zeros; const char *one, *many; } scales[] = {
        {12, "Billion", "Billionen"}, {9, "Milliarde", "Milliarden"}, {6, "Million", "Millionen"}};
    text_t o = {out, 0, cap, 0};
    size_t i;
    unsigned value;
    if (!cap || !n)
        return 0;
    *out = 0;
    while (n > 1 && *s == '0')
        ++s, --n;
    if (n > 15) {
        for (i = 0; i < n; ++i) {
            if (i)
                put(&o, " ");
            put(&o, word(e, (unsigned)(s[i] - '0')));
        }
        return o.bad ? 0 : o.n;
    }
    for (i = 0; i < sizeof(scales) / sizeof(*scales); ++i) {
        size_t high;
        if (n <= scales[i].zeros)
            continue;
        high = n - scales[i].zeros;
        value = eu_value(s, high);
        s += high;
        n -= high;
        if (!value)
            continue;
        if (o.n)
            put(&o, " ");
        if (value == 1)
            put(&o, form == 'g' ? "einer" : "eine");
        else
            below_million(e, &o, value, 1);
        put(&o, " ");
        put(&o, value == 1 ? scales[i].one : scales[i].many);
    }
    value = eu_value(s, n);
    if (o.n) {
        if (!value)
            return o.bad ? 0 : o.n;
        put(&o, " ");
    }
    if (!value)
        put(&o, word(e, 0));
    else if (value == 1)
        put(&o, one(form));
    else if (form == 'y' && value >= 1100 && value < 2000) {
        below_hundred(e, &o, value / 100, 0);
        put(&o, word(e, 100));
        if (value % 100)
            below_hundred(e, &o, value % 100, 1);
    } else
        below_million(e, &o, value, form != 'c');
    return o.bad ? 0 : o.n;
}
static void capital(char *s) {
    if (*s >= 'a' && *s <= 'z')
        *s = (char)(*s - 32);
}
size_t de_ordinal(const ttf_engine_t *e, unsigned value, char form, char *out, size_t cap) {
    text_t o = {out, 0, cap, 0};
    char low = (char)(form | 0x20);
    unsigned tail = value % 100;
    if (!value || value > 999999 || !cap)
        return 0;
    *out = 0;
    if (value - tail)
        below_million(e, &o, value - tail, 0);
    if (tail == 1)
        put(&o, "erst");
    else if (tail == 3)
        put(&o, "dritt");
    else if (tail == 7)
        put(&o, "siebt");
    else if (tail == 8)
        put(&o, "acht");
    else {
        if (tail)
            below_hundred(e, &o, tail, 1);
        put(&o, tail && tail < 20 ? "t" : "st");
    }
    if (low != 'b')
        put(&o, low == 'n' ? "en" : low == 'r' ? "er" : low == 's' ? "es" : low == 't' ? "em" : "e");
    if (low != form)
        capital(out);
    return o.bad ? 0 : o.n;
}
size_t de_part(const ttf_engine_t *e, unsigned under, char *out, size_t cap) {
    text_t o = {out, 0, cap, 0};
    size_t n;
    if (under < 3)
        return 0;
    if (under == 100 || under == 1000) {
        *out = 0;
        put(&o, word(e, under));
        put(&o, "stel");
        n = o.bad ? 0 : o.n;
    } else if ((n = de_ordinal(e, under, 'b', out, cap)) != 0) {
        o.n = n;
        put(&o, "el");
        n = o.bad ? 0 : o.n;
    }
    if (n)
        capital(out);
    return n;
}

/* Italian pack (it-IT, 2026-12-29): the grammar of its numerals. What a written form is comes from
   src/european, the words from resources/languages/it-IT. The rules are in
   docs/european/it-reading.ko.md. */
#include "../../src/european/european.h"
#include <stdio.h>
#include <string.h>

#define IT "it-IT"
#define TRY(x)                                                                                     \
    do {                                                                                           \
        ttf_status_t try_status = (x);                                                             \
        if (try_status != TTF_OK)                                                                  \
            return try_status;                                                                     \
    } while (0)

static ttf_status_t put(ttf_buffer_t *b, const char *s) {
    if (b->length && b->data[b->length - 1] != ' ' && b->data[b->length - 1] != '\'')
        TRY(ttf_buffer_puts(b, " "));
    return ttf_buffer_puts(b, s);
}
static const char *word(const ttf_engine_t *e, unsigned n) {
    char key[12];
    snprintf(key, sizeof(key), "%u", n);
    return ttf_resource_get(e, "eu_number", IT, key, NULL);
}
/* Numerals under a million are one word, built here. The last vowel goes before another one in ventuno,
   ventotto and centotto, centottanta, but not in centouno, centoundici or duemilaotto. */
typedef struct {
    char s[160];
    int missing;
} joined_t;
static void join(joined_t *j, const char *w, int elide) {
    size_t n = strlen(j->s);
    if (!w) {
        j->missing = 1;
        return;
    }
    if (elide && n)
        j->s[--n] = 0;
    if (n + strlen(w) + 1 < sizeof(j->s))
        strcpy(j->s + n, w);
    else
        j->missing = 1;
}
static void below_thousand(const ttf_engine_t *e, joined_t *j, unsigned n) {
    unsigned h = n / 100, r = n % 100;
    if (h) {
        if (h > 1)
            join(j, word(e, h), 0);
        join(j, word(e, 100), 0);
    }
    if (!r)
        return;
    if (r <= 20) {
        join(j, word(e, r), h && r == 8);
        return;
    }
    join(j, word(e, r / 10 * 10), h && r / 10 == 8);
    if (r % 10)
        join(j, word(e, r % 10), r % 10 == 1 || r % 10 == 8);
}
static void below_million(const ttf_engine_t *e, joined_t *j, unsigned n) {
    unsigned t = n / 1000;
    if (t == 1)
        join(j, word(e, 1000), 0);
    else if (t) {
        below_thousand(e, j, t);
        join(j, word(e, 2000), 0); /* mila */
    }
    below_thousand(e, j, n % 1000);
}
/* ventitré, centotré: the accent when tre ends a longer numeral */
static ttf_status_t put_joined(ttf_buffer_t *b, joined_t *j, int accent) {
    size_t n = strlen(j->s);
    if (j->missing || !n)
        return TTF_ERESOURCE;
    if (accent && n > 3 && !strcmp(j->s + n - 3, "tre")) {
        j->s[n - 1] = 0;
        strcat(j->s, "\xc3\xa9");
    }
    return put(b, j->s);
}
static ttf_status_t small(const ttf_engine_t *e, ttf_buffer_t *b, unsigned n) {
    joined_t j = {"", 0};
    below_million(e, &j, n);
    return put_joined(b, &j, 1);
}
/* Agreement: only 1 changes, by the gender and the first sound of the noun: un limone, uno studente (z),
   una firma, un'ora (v). Above a million the scale is a noun: un milione duecentomila, tre miliardi. */
static ttf_status_t cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n, char agreement) {
    unsigned high = 0, mid = 0, low;
    size_t i;
    if (!n)
        return TTF_EINVAL;
    if (n > 15) {
        for (i = 0; i < n; ++i)
            TRY(put(b, word(e, (unsigned)(s[i] - '0')) ? word(e, (unsigned)(s[i] - '0')) : ""));
        return TTF_OK;
    }
    if (n > 9) {
        high = eu_value(s, n - 9);
        s += n - 9;
        n = 9;
    }
    if (n > 6) {
        mid = eu_value(s, n - 6);
        s += n - 6;
        n = 6;
    }
    low = eu_value(s, n);
    if (high) {
        TRY(high == 1 ? put(b, "un") : small(e, b, high));
        TRY(put(b, high == 1 ? "miliardo" : "miliardi"));
    }
    if (mid) {
        TRY(mid == 1 ? put(b, "un") : small(e, b, mid));
        TRY(put(b, mid == 1 ? "milione" : "milioni"));
    }
    if (high || mid)
        return low ? small(e, b, low) : TTF_OK;
    if (low == 1)
        return put(b, agreement == EU_MASCULINE ? "un" : agreement == EU_FEMININE ? "una" : agreement == 'v' ? "un'" : "uno");
    if (!low)
        return word(e, 0) ? put(b, word(e, 0)) : TTF_ERESOURCE;
    return small(e, b, low);
}
/* primo to decimo are rows; above them the cardinal loses its last vowel before -esimo, but
   ventitreesimo and ventiseiesimo keep theirs, and a round thousand is millesimo (duemillesimo) */
static ttf_status_t ordinal_word(const ttf_engine_t *e, char *out, size_t cap, unsigned value) {
    joined_t j = {"", 0};
    size_t n;
    if (!value || value > 999999)
        return TTF_EINVAL;
    if (value <= 10) {
        char key[8];
        const char *v;
        snprintf(key, sizeof(key), "o%u", value);
        if (!(v = ttf_resource_get(e, "eu_number", IT, key, NULL)))
            return TTF_ERESOURCE;
        snprintf(out, cap, "%s", v);
        return TTF_OK;
    }
    if (value % 1000 == 0) {
        if (value > 1000)
            below_thousand(e, &j, value / 1000);
        join(&j, "millesimo", 0);
    } else {
        below_million(e, &j, value);
        n = strlen(j.s);
        if (n > 3 && strcmp(j.s + n - 3, "tre") && strcmp(j.s + n - 3, "sei"))
            j.s[n - 1] = 0;
        join(&j, "esimo", 0);
    }
    if (j.missing)
        return TTF_ERESOURCE;
    snprintf(out, cap, "%s", j.s);
    return TTF_OK;
}
static ttf_status_t ordinal(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char agreement) {
    char w[160];
    TRY(ordinal_word(e, w, sizeof(w), value));
    w[strlen(w) - 1] = agreement == 'f' ? 'a' : agreement == 'p' ? 'i' : agreement == 'q' ? 'e' : 'o';
    return put(b, w);
}
/* due terzi, un dodicesimo; mezzo chilo, mezza tazza, metà della popolazione */
static ttf_status_t fraction(const ttf_engine_t *e, ttf_buffer_t *b, unsigned over, unsigned under, char agreement,
                             int use) {
    char digits[12];
    if (under < 2 || !over)
        return TTF_EINVAL;
    if (over == 1 && under == 2 && use == 3)
        return put(b, "met\xc3\xa0");
    if (over == 1 && under == 2 && use == 1)
        return put(b, agreement == EU_FEMININE ? "mezza" : "mezzo");
    snprintf(digits, sizeof(digits), "%u", over);
    TRY(cardinal(e, b, digits, strlen(digits), EU_MASCULINE));
    if (under == 2)
        return put(b, over == 1 ? "mezzo" : "mezzi");
    return ordinal(e, b, under, over == 1 ? 'm' : 'p');
}
/* nove, quindici e trenta, una e cinque, zero e trentatré; l: un'ora e quaranta minuti */
static ttf_status_t clock(const ttf_engine_t *e, ttf_buffer_t *b, unsigned hour, unsigned minute, int second, char style) {
    if (style == 'l') {
        TRY(hour == 1 ? put(b, "un'") : hour ? small(e, b, hour) : put(b, "zero"));
        TRY(put(b, hour == 1 ? "ora" : "ore"));
        if (!minute)
            return TTF_OK;
        TRY(put(b, "e"));
        TRY(minute == 1 ? put(b, "un") : small(e, b, minute));
        return put(b, minute == 1 ? "minuto" : "minuti");
    }
    TRY(hour == 1 ? put(b, "una") : hour ? small(e, b, hour) : put(b, "zero"));
    if (minute) {
        TRY(put(b, "e"));
        TRY(small(e, b, minute));
    }
    if (second > 0) {
        TRY(put(b, "e"));
        TRY(second == 1 ? put(b, "un") : small(e, b, (unsigned)second));
        return put(b, second == 1 ? "secondo" : "secondi");
    }
    return TTF_OK;
}

static const ttf_european_t italian = {
    IT, NULL,
    EU_FIRST_ORDINAL | EU_HOUR_LETTER | EU_STRICT_SYLLABLES | EU_MONTH_YEAR | EU_SOUND_ARTICLES | EU_BARE_DATES | EU_FROM_TO |
        EU_ITALY_NUMBERS | EU_ORDINAL_SIGN,
    "it", cardinal, ordinal, fraction, clock, 1999, NULL, NULL};

static int script_score(ttf_script_t script) {
    return script == TTF_SCRIPT_LATIN ? 1 : 0;
}
static int context_score(const ttf_pack_input_t *in) {
    return ttf_european_context(&italian, in);
}
static size_t classify(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    return ttf_european_classify(&italian, in, s);
}
static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface, size_t length,
                              ttf_buffer_t *b) {
    return ttf_european_verbalize(&italian, e, s, surface, length, b);
}
const ttf_language_pack_t ttf_pack_it_IT = {sizeof(ttf_language_pack_t), TTF_ABI_VERSION, IT, NULL, script_score,
                                            context_score, classify, verbalize, NULL, NULL, NULL};

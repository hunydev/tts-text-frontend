/* French pack (fr-FR, 2026-12-29): the grammar of its numerals. What a written form is comes from
   src/european, the words from resources/languages/fr-FR. The rules are in
   docs/european/fr-reading.ko.md. */
#include "../../src/european/european.h"
#include <stdio.h>
#include <string.h>

#define FR "fr-FR"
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
typedef struct {
    char s[200];
    int missing;
} words_t;
static void join(words_t *w, const char *mark, const char *next) {
    size_t n = strlen(w->s);
    if (!next || n + strlen(mark) + strlen(next) + 1 >= sizeof(w->s)) {
        w->missing = 1;
        return;
    }
    if (n)
        strcat(w->s, mark);
    strcat(w->s, next);
}
static const char *word(const ttf_engine_t *e, unsigned n) {
    char key[12];
    snprintf(key, sizeof(key), "%u", n);
    return ttf_resource_get(e, "eu_number", FR, key, NULL);
}
/* vingt et un, soixante et onze, but quatre-vingt-un and quatre-vingt-onze; the s of quatre-vingts and
   deux cents only at the end (last), not before mille */
static void below_hundred(const ttf_engine_t *e, words_t *w, unsigned n, const char *mark, int last) {
    unsigned ten = n / 10 * 10, unit = n % 10;
    if (n < 20) {
        join(w, mark, word(e, n));
        return;
    }
    if (ten == 70 || ten == 90) {
        ten -= 10;
        unit += 10;
    }
    join(w, mark, word(e, ten));
    if (ten == 80 && !unit && last)
        join(w, "", "s");
    if (!unit)
        return;
    if (ten != 80 && (unit == 1 || unit == 11)) {
        join(w, " ", word(e, unit) ? "et" : NULL);
        join(w, " ", word(e, unit));
    } else
        join(w, "-", word(e, unit));
}
static void below_thousand(const ttf_engine_t *e, words_t *w, unsigned n, int last) {
    unsigned h = n / 100, r = n % 100;
    if (h) {
        if (h > 1)
            join(w, " ", word(e, h));
        join(w, " ", word(e, 100));
        if (h > 1 && !r && last)
            join(w, "", "s");
    }
    if (r)
        below_hundred(e, w, r, " ", last);
}
/* agreement f: une at the end (vingt et une, cent une, mille une), not in vingt et un mille */
static void below_million(const ttf_engine_t *e, words_t *w, unsigned n, char agreement) {
    unsigned t = n / 1000, r = n % 1000;
    if (t > 1)
        below_thousand(e, w, t, 0);
    if (t)
        join(w, " ", word(e, 1000));
    if (r)
        below_thousand(e, w, r, agreement != EU_RANK); /* page quatre-vingt, l'an huit cent */
    if (agreement == EU_FEMININE && n % 10 == 1 && n % 100 != 11 && n % 100 != 71 && n % 100 != 91)
        join(w, "", "e");
}
static ttf_status_t put_words(ttf_buffer_t *b, const words_t *w) {
    return w->missing || !w->s[0] ? TTF_ERESOURCE : put(b, w->s);
}
static ttf_status_t small(const ttf_engine_t *e, ttf_buffer_t *b, unsigned n, char agreement) {
    words_t w = {"", 0};
    if (!n)
        join(&w, "", word(e, 0));
    else
        below_million(e, &w, n, agreement);
    return put_words(b, &w);
}
/* Above a million the scale is a noun: un million deux cent mille, trois milliards, mille milliards. */
static ttf_status_t cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n, char agreement) {
    unsigned high = 0, mid = 0, low;
    size_t i;
    if (!n)
        return TTF_EINVAL;
    if (n > 15) {
        for (i = 0; i < n; ++i)
            TRY(small(e, b, (unsigned)(s[i] - '0'), EU_ALONE));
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
        TRY(small(e, b, high, EU_ALONE));
        TRY(put(b, high == 1 ? "milliard" : "milliards"));
    }
    if (mid) {
        TRY(small(e, b, mid, EU_ALONE));
        TRY(put(b, mid == 1 ? "million" : "millions"));
    }
    return (high || mid) && !low ? TTF_OK : small(e, b, low, agreement);
}
/* premier, première; the others put -ième on the cardinal: quatrième, cinquième, neuvième, vingt et unième,
   quatre-vingtième, deux centième. n and N: second, seconde (2nd, 2de). */
static ttf_status_t ordinal(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char agreement) {
    words_t w = {"", 0};
    size_t n;
    int plural = agreement == 'p' || agreement == 'q', feminine = agreement == 'f' || agreement == 'q' || agreement == 'N';
    if (!value || value > 999999)
        return TTF_EINVAL;
    if (value == 1)
        join(&w, "", feminine ? "premi\xc3\xa8re" : "premier");
    else if (value == 2 && (agreement == 'n' || agreement == 'N'))
        join(&w, "", feminine ? "seconde" : "second");
    else {
        below_million(e, &w, value, EU_ALONE);
        n = strlen(w.s);
        if (w.missing || n < 2)
            return TTF_ERESOURCE;
        if ((value % 100 == 80 || (value % 100 == 0 && value % 1000 > 100)) && w.s[n - 1] == 's')
            w.s[--n] = 0;
        if (w.s[n - 1] == 'e')
            w.s[--n] = 0;
        else if (w.s[n - 1] == 'f')
            w.s[n - 1] = 'v';
        else if (w.s[n - 1] == 'q')
            join(&w, "", "u");
        join(&w, "", "i\xc3\xa8me");
    }
    if (plural)
        join(&w, "", "s");
    return put_words(b, &w);
}
/* deux tiers, trois quarts, cinq douzièmes, un demi; before_unit 1 for the half behind et: et demi, et demie */
static ttf_status_t fraction(const ttf_engine_t *e, ttf_buffer_t *b, unsigned over, unsigned under, char agreement,
                             int before_unit) {
    if (under < 2 || !over)
        return TTF_EINVAL;
    if (over == 1 && under == 2 && before_unit == 1)
        return put(b, agreement == EU_FEMININE ? "demie" : "demi");
    TRY(small(e, b, over, EU_ALONE));
    if (under == 2)
        return put(b, over == 1 ? "demi" : "demis");
    if (under == 3)
        return put(b, "tiers");
    if (under == 4)
        return put(b, over == 1 ? "quart" : "quarts");
    return ordinal(e, b, under, over == 1 ? 'm' : 'p');
}
/* neuf heures, une heure dix, vingt et une heures cinq, zéro heure trente */
static ttf_status_t clock(const ttf_engine_t *e, ttf_buffer_t *b, unsigned hour, unsigned minute, int second, char style) {
    (void)style;
    TRY(small(e, b, hour, EU_FEMININE));
    TRY(put(b, hour < 2 ? "heure" : "heures"));
    if (minute)
        TRY(small(e, b, minute, EU_FEMININE));
    if (second > 0) {
        TRY(put(b, "et"));
        TRY(small(e, b, (unsigned)second, EU_FEMININE));
        return put(b, second == 1 ? "seconde" : "secondes");
    }
    return TTF_OK;
}

static const ttf_european_t french = {
    FR, NULL,
    EU_FIRST_ORDINAL | EU_HOUR_LETTER | EU_STRICT_SYLLABLES | EU_MONTH_YEAR | EU_BARE_DATES | EU_BELOW_TWO | EU_ELIDES |
        EU_FRANCE_NUMBERS,
    "fr", cardinal, ordinal, fraction, clock, 1, NULL, NULL};

static int script_score(ttf_script_t script) {
    return script == TTF_SCRIPT_LATIN ? 1 : 0;
}
static int context_score(const ttf_pack_input_t *in) {
    return ttf_european_context(&french, in);
}
static size_t classify(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    return ttf_european_classify(&french, in, s);
}
static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface, size_t length,
                              ttf_buffer_t *b) {
    return ttf_european_verbalize(&french, e, s, surface, length, b);
}
const ttf_language_pack_t ttf_pack_fr_FR = {sizeof(ttf_language_pack_t), TTF_ABI_VERSION, FR, NULL, script_score,
                                            context_score, classify, verbalize, NULL, NULL, NULL};

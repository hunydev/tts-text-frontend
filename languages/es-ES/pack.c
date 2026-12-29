/* Spanish pack (es-ES, peninsular standard, 2026-12-28): the grammar of its numerals. What a written
   form is comes from src/european, the words from resources/languages/es-ES. The rules are in
   docs/european/es-reading.ko.md. */
#include "../../src/european/european.h"
#include <stdio.h>
#include <string.h>

#define ES "es-ES"
#define TRY(x)                                                                                     \
    do {                                                                                           \
        ttf_status_t try_status = (x);                                                             \
        if (try_status != TTF_OK)                                                                  \
            return try_status;                                                                     \
    } while (0)

static ttf_status_t put(ttf_buffer_t *b, const char *s) {
    if (b->length && b->data[b->length - 1] != ' ')
        TRY(ttf_buffer_puts(b, " "));
    return ttf_buffer_puts(b, s);
}
/* A row of eu_number: 0-29, tens, hundreds and the ordinal and fraction stems. */
static ttf_status_t number_word(const ttf_engine_t *e, ttf_buffer_t *b, const char *key) {
    const char *v = ttf_resource_get(e, "eu_number", ES, key, NULL);
    return v ? put(b, v) : TTF_ERESOURCE;
}
static ttf_status_t numbered(const ttf_engine_t *e, ttf_buffer_t *b, unsigned n) {
    char key[12];
    snprintf(key, sizeof(key), "%u", n);
    return number_word(e, b, key);
}
/* 1-999. The hundreds agree with a feminine noun (doscientas); a final 1 is uno, un or una. */
static ttf_status_t hundreds(const ttf_engine_t *e, ttf_buffer_t *b, unsigned n, char agreement) {
    unsigned h = n / 100, r = n % 100;
    if (n == 100)
        return number_word(e, b, "100");
    if (h) {
        char word[32];
        const char *v;
        size_t w;
        snprintf(word, sizeof(word), "%u", h * 100 + (h == 1));
        if (!(v = ttf_resource_get(e, "eu_number", ES, word, NULL)))
            return TTF_ERESOURCE;
        snprintf(word, sizeof(word), "%s", v);
        w = strlen(word);
        if (h > 1 && agreement == EU_FEMININE && w > 2 && !strcmp(word + w - 2, "os"))
            word[w - 2] = 'a';
        TRY(put(b, word));
    }
    if (!r)
        return TTF_OK;
    if (r % 10 == 1 && r != 11 && agreement != EU_ALONE) {
        const char *one = agreement == EU_FEMININE ? "una" : "un";
        if (r == 1)
            return put(b, one);
        if (r == 21)
            return put(b, agreement == EU_FEMININE ? "veintiuna" : "veinti\xc3\xban");
        TRY(numbered(e, b, r - 1));
        TRY(put(b, "y"));
        return put(b, one);
    }
    if (r < 30)
        return numbered(e, b, r);
    TRY(numbered(e, b, r / 10 * 10));
    if (r % 10) {
        TRY(put(b, "y"));
        TRY(numbered(e, b, r % 10));
    }
    return TTF_OK;
}
/* 1-999999: mil has no un, and 21 before it is veintiún (veintiún mil personas). */
static ttf_status_t thousands(const ttf_engine_t *e, ttf_buffer_t *b, unsigned n, char agreement) {
    unsigned t = n / 1000, r = n % 1000;
    if (t) {
        if (t > 1) {
            /* doscientas mil fotografías, but treinta y un mil */
            char inside = agreement == EU_FEMININE && t % 10 != 1 ? EU_FEMININE : EU_MASCULINE;
            if (agreement == EU_FEMININE && t % 10 == 1 && t > 200) {
                TRY(hundreds(e, b, t / 100 * 100, EU_FEMININE));
                t %= 100;
                inside = EU_MASCULINE;
            }
            TRY(hundreds(e, b, t, inside));
        }
        TRY(put(b, "mil"));
    }
    return r ? hundreds(e, b, r, agreement) : TTF_OK;
}
static unsigned six(const char *s, size_t n) {
    return eu_value(s, n);
}
/* The long scale: millón 10^6, billón 10^12, trillón 10^18. */
static ttf_status_t cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n, char agreement) {
    static const char *const one[] = {"", "mill\xc3\xb3n", "bill\xc3\xb3n", "trill\xc3\xb3n"};
    static const char *const many[] = {"", "millones", "billones", "trillones"};
    size_t level, head;
    int any = 0;
    if (!n || n > 24) {
        size_t i;
        for (i = 0; i < n; ++i)
            TRY(numbered(e, b, (unsigned)(s[i] - '0')));
        return n ? TTF_OK : TTF_EINVAL;
    }
    level = (n - 1) / 6;
    head = n - level * 6;
    for (;; --level) {
        unsigned v = six(s, head);
        if (v) {
            any = 1;
            TRY(thousands(e, b, v, level ? EU_MASCULINE : agreement));
            if (level)
                TRY(put(b, v == 1 ? one[level] : many[level]));
        }
        s += head;
        head = 6;
        if (!level)
            break;
    }
    return any ? TTF_OK : number_word(e, b, "0");
}
/* primero, segunda, primer, trigésima séptima; both parts agree when written apart. */
static ttf_status_t ordinal(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char agreement) {
    unsigned parts[4] = {value / 1000 * 1000, value / 100 % 10 * 100, value % 100 / 10 * 10, value % 10};
    size_t i;
    if (!value || value > 1999)
        return TTF_EINVAL;
    if (value % 100 >= 11 && value % 100 <= 19) {
        parts[2] = value % 100;
        parts[3] = 0;
    }
    for (i = 0; i < 4; ++i) {
        char key[12], word[40];
        const char *v;
        size_t w;
        if (!parts[i])
            continue;
        snprintf(key, sizeof(key), "o%u", parts[i]);
        if (!(v = ttf_resource_get(e, "eu_number", ES, key, NULL)))
            return TTF_ERESOURCE;
        snprintf(word, sizeof(word), "%s", v);
        w = strlen(word);
        if (agreement == 'f' || agreement == 'q')
            word[w - 1] = 'a';
        else if (agreement == 'M' && w > 5 && (!strcmp(word + w - 5, "imero") || !strcmp(word + w - 5, "rcero")))
            word[w - 1] = 0; /* primer, tercer, decimotercer */
        if (agreement == 'p' || agreement == 'q')
            strcat(word, "s");
        TRY(put(b, word));
    }
    return TTF_OK;
}
/* un medio, tres cuartos, siete octavos, un doceavo; medio kilo, media hora */
static ttf_status_t fraction(const ttf_engine_t *e, ttf_buffer_t *b, unsigned over, unsigned under, char agreement,
                             int before_unit) {
    char digits[12], key[12], word[64];
    const char *v;
    if (under < 2 || !over)
        return TTF_EINVAL;
    if (before_unit == 2 && under > 2 && under <= 10) {
        snprintf(digits, sizeof(digits), "%u", over);
        TRY(cardinal(e, b, digits, strlen(digits), EU_FEMININE));
        return ordinal(e, b, under, over == 1 ? 'f' : 'q');
    }
    if (over == 1 && under == 2 && before_unit == 1)
        return put(b, agreement == EU_FEMININE ? "media" : "medio");
    /* un litro y cuarto keeps cuarto alone after y (dos y cuarto) */
    if (!(over == 1 && b->length > 2 && !strcmp(b->data + b->length - 2, " y"))) {
        snprintf(digits, sizeof(digits), "%u", over);
        TRY(cardinal(e, b, digits, strlen(digits), EU_MASCULINE));
    }
    snprintf(key, sizeof(key), "f%u", under);
    v = ttf_resource_get(e, "eu_number", ES, key, NULL);
    if (v)
        snprintf(word, sizeof(word), "%s", v);
    else {
        /* dieciseisavos, veinteavo, treintaidosavo: the cardinal in one word and -avo */
        ttf_buffer_t c = {0};
        ttf_status_t st;
        size_t i, w = 0;
        if (under > 99)
            return TTF_EINVAL;
        snprintf(digits, sizeof(digits), "%u", under);
        if ((st = cardinal(e, &c, digits, strlen(digits), EU_ALONE)) != TTF_OK) {
            ttf_buffer_free(&c);
            return st;
        }
        for (i = 0; i < c.length && w + 4 < sizeof(word); ++i)
            if (c.data[i] == 'y' && i && c.data[i - 1] == ' ')
                word[w++] = 'i';
            else if (c.data[i] != ' ') {
                /* the accent of the cardinal is lost: dieciséis, dieciseisavo */
                if ((unsigned char)c.data[i] == 0xc3 && i + 1 < c.length) {
                    unsigned char x = (unsigned char)c.data[++i];
                    word[w++] = x == 0xa9 ? 'e' : x == 0xb3 ? 'o' : 'u';
                } else
                    word[w++] = c.data[i];
            }
        ttf_buffer_free(&c);
        while (w && strchr("ao", word[w - 1]) && word[w - 1])
            --w;
        word[w] = 0;
        strcat(word, "avo");
    }
    if (over != 1)
        strcat(word, "s");
    return put(b, word);
}
/* las nueve y media, las ocho cuarenta y cinco, las veinte treinta horas, las cero horas */
static ttf_status_t clock(const ttf_engine_t *e, ttf_buffer_t *b, unsigned hour, unsigned minute, int second, char style) {
    char digits[12];
    snprintf(digits, sizeof(digits), "%u", hour);
    TRY(cardinal(e, b, digits, strlen(digits), EU_FEMININE));
    if (minute || second >= 0) {
        if (second < 0 && style != 'h' && hour >= 1 && hour <= 12 && (minute == 15 || minute == 30 || minute < 10)) {
            TRY(put(b, "y"));
            if (minute == 15)
                return put(b, "cuarto");
            if (minute == 30)
                return put(b, "media");
            return numbered(e, b, minute);
        }
        if (minute < 10)
            TRY(numbered(e, b, 0));
        if (minute || second < 0) {
            snprintf(digits, sizeof(digits), "%u", minute);
            TRY(cardinal(e, b, digits, strlen(digits), EU_ALONE));
        }
        if (second >= 0) {
            if (second < 10)
                TRY(numbered(e, b, 0));
            snprintf(digits, sizeof(digits), "%d", second);
            if (second)
                TRY(cardinal(e, b, digits, strlen(digits), EU_ALONE));
        }
        return style == 'h' ? put(b, "horas") : TTF_OK;
    }
    return style == 'h' || hour > 12 || !hour ? put(b, hour == 1 ? "hora" : "horas") : TTF_OK;
}

/* e before the sound i: Pérez e Hijos, but y hierba, y iones */
static int joins_changed(const char *next) {
    size_t at = next[0] == 'h';
    return (next[at] == 'i' && next[at + 1] != 'e' && next[at + 1] != 'a' && next[at + 1] != 'o') ||
           !strncmp(next + at, "\xc3\xad", 2);
}
static const ttf_european_t spanish = {ES, NULL, 0, "es", cardinal, ordinal, fraction, clock, 10, joins_changed, NULL};

static int script_score(ttf_script_t script) {
    return script == TTF_SCRIPT_LATIN ? 1 : 0;
}
static int context_score(const ttf_pack_input_t *in) {
    return ttf_european_context(&spanish, in);
}
static size_t classify(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    return ttf_european_classify(&spanish, in, s);
}
static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface, size_t length,
                              ttf_buffer_t *b) {
    return ttf_european_verbalize(&spanish, e, s, surface, length, b);
}
const ttf_language_pack_t ttf_pack_es_ES = {sizeof(ttf_language_pack_t), TTF_ABI_VERSION, ES, NULL, script_score,
                                            context_score, classify, verbalize, NULL, NULL, NULL};

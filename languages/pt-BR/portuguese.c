/* Portuguese numerals (2026-12-29), pt-BR and pt-PT. The words are rows of resources/languages/pt-BR, and
   of pt-PT where Portugal says another one. The rules are in docs/european/pt-reading.ko.md. */
#include "portuguese.h"
#include "../../src/resource/validation.h"
#include <stdio.h>
#include <string.h>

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
static const char *row(const ttf_engine_t *e, const char *tag, const char *kind, const char *key) {
    const char *v = ttf_resource_get(e, kind, tag, key, NULL);
    return v || !strcmp(tag, PT_BR) ? v : ttf_resource_get(e, kind, PT_BR, key, NULL);
}
/* The masculine word of eu_number, or its feminine: um uma, dois duas, duzentos duzentas. */
static ttf_status_t numbered(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned n, char agreement) {
    char key[12], word[40];
    const char *v;
    size_t w;
    if (agreement == EU_FEMININE && (n == 1 || n == 2))
        return put(b, n == 1 ? "uma" : "duas");
    snprintf(key, sizeof(key), "%u", n);
    if (!(v = row(e, tag, "eu_number", key)))
        return TTF_ERESOURCE;
    snprintf(word, sizeof(word), "%s", v);
    w = strlen(word);
    if (agreement == EU_FEMININE && n >= 200 && w > 2 && !strcmp(word + w - 2, "os"))
        word[w - 2] = 'a';
    return put(b, word);
}
/* 1-999: duzentos e quarenta e oito */
static ttf_status_t hundreds(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned n, char agreement) {
    unsigned r = n % 100;
    if (n == 100)
        return numbered(e, b, tag, 100, agreement);
    if (n > 100) {
        TRY(numbered(e, b, tag, n / 100 * 100 + (n < 200), agreement)); /* 101 cento */
        if (!r)
            return TTF_OK;
        TRY(put(b, "e"));
    }
    if (r < 20)
        return numbered(e, b, tag, r, agreement);
    TRY(numbered(e, b, tag, r / 10 * 10, agreement));
    if (r % 10) {
        TRY(put(b, "e"));
        TRY(numbered(e, b, tag, r % 10, agreement));
    }
    return TTF_OK;
}
/* The last part takes e when it is one hundred word or less: mil e trezentos, mil trezentos e um */
static int joined(unsigned last) {
    return last < 100 || last % 100 == 0;
}
/* 1-999999: mil has no um before it; the thousands agree too (duas mil pessoas). */
static ttf_status_t thousands(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned n, char agreement) {
    unsigned t = n / 1000, r = n % 1000;
    if (t) {
        if (t > 1)
            TRY(hundreds(e, b, tag, t, agreement));
        TRY(put(b, "mil"));
        if (r && joined(r))
            TRY(put(b, "e"));
    }
    return r ? hundreds(e, b, tag, r, agreement) : TTF_OK;
}
/* Brazil names each three digits above the thousands (bilhão 10^9), Portugal each six (mil milhões 10^9,
   bilião 10^12). */
ttf_status_t pt_cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, const char *s, size_t n, char agreement) {
    static const char *const brazil[][2] = {{"", ""},
                                            {"milh\xc3\xa3o", "milh\xc3\xb5"
                                                              "es"},
                                            {"bilh\xc3\xa3o", "bilh\xc3\xb5"
                                                              "es"},
                                            {"trilh\xc3\xa3o", "trilh\xc3\xb5"
                                                               "es"},
                                            {"quatrilh\xc3\xa3o", "quatrilh\xc3\xb5"
                                                                  "es"}};
    static const char *const portugal[][2] = {{"", ""},
                                              {"milh\xc3\xa3o", "milh\xc3\xb5"
                                                                "es"},
                                              {"bili\xc3\xa3o", "bili\xc3\xb5"
                                                                "es"}};
    int long_scale = !strcmp(tag, PT_PT);
    size_t step = long_scale ? 6 : 3, level, head, i, last = 0;
    unsigned value[5] = {0, 0, 0, 0, 0};
    int any = 0;
    if (!n)
        return TTF_EINVAL;
    if (n > 18) {
        for (i = 0; i < n; ++i)
            TRY(numbered(e, b, tag, (unsigned)(s[i] - '0'), EU_ALONE));
        return TTF_OK;
    }
    /* level 0 holds the last six digits in both */
    level = n <= 6 ? 0 : (n - 6 + step - 1) / step;
    head = n - (level ? 6 + (level - 1) * step : 0);
    for (i = level;; --i) {
        value[i] = eu_value(s, head);
        s += head;
        head = i == 1 ? 6 : step;
        if (value[i])
            last = i;
        if (!i)
            break;
    }
    for (i = level;; --i) {
        unsigned v = value[i];
        if (v) {
            if (any && i == last && (v < 1000 ? joined(v) : v % 1000 == 0 && joined(v / 1000)))
                TRY(put(b, "e"));
            TRY(thousands(e, b, tag, v, i ? EU_MASCULINE : agreement));
            if (i)
                TRY(put(b, (long_scale ? portugal : brazil)[i][v > 1]));
            any = 1;
        }
        if (!i)
            break;
    }
    return any ? TTF_OK : numbered(e, b, tag, 0, EU_ALONE);
}
/* primeiro, vigésima terceira, segundas: every part agrees */
ttf_status_t pt_ordinal(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char agreement) {
    unsigned parts[4] = {value / 1000 * 1000, value / 100 % 10 * 100, value % 100 / 10 * 10, value % 10};
    size_t i;
    if (!value || value > 1999)
        return TTF_EINVAL;
    for (i = 0; i < 4; ++i) {
        char key[12], word[40];
        const char *v;
        size_t w;
        if (!parts[i])
            continue;
        snprintf(key, sizeof(key), "o%u", parts[i]);
        if (!(v = row(e, PT_BR, "eu_number", key)))
            return TTF_ERESOURCE;
        snprintf(word, sizeof(word), "%.38s", v);
        w = strlen(word);
        if (agreement == 'f' || agreement == 'q')
            word[w - 1] = 'a';
        if (agreement == 'p' || agreement == 'q')
            strcat(word, "s");
        TRY(put(b, word));
    }
    return TTF_OK;
}
/* dois terços, cinco doze avos; meia xícara, metade da herança, um meio */
ttf_status_t pt_fraction(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned over, unsigned under,
                         char agreement, int use) {
    char digits[12], key[12], word[40];
    const char *v;
    if (under < 2 || !over)
        return TTF_EINVAL;
    if (over == 1 && under == 2 && use == 1)
        return put(b, agreement == EU_FEMININE ? "meia" : "meio");
    if (over == 1 && under == 2 && use == 3)
        return put(b, "metade");
    snprintf(digits, sizeof(digits), "%u", over);
    if (use == 2 && under > 2 && under <= 10) {
        TRY(pt_cardinal(e, b, tag, digits, strlen(digits), EU_FEMININE));
        return under == 3 ? put(b, over == 1 ? "ter\xc3\xa7"
                                               "a"
                                             : "ter\xc3\xa7"
                                               "as")
                          : pt_ordinal(e, b, under, over == 1 ? 'f' : 'q');
    }
    TRY(pt_cardinal(e, b, tag, digits, strlen(digits), EU_MASCULINE));
    snprintf(key, sizeof(key), "f%u", under);
    if ((v = row(e, tag, "eu_number", key)) != NULL) {
        snprintf(word, sizeof(word), "%.38s%s", v, over == 1 ? "" : "s");
        return put(b, word);
    }
    snprintf(digits, sizeof(digits), "%u", under);
    TRY(pt_cardinal(e, b, tag, digits, strlen(digits), EU_MASCULINE));
    return put(b, "avos");
}
static ttf_status_t part(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned value, const char *one,
                         const char *many) {
    TRY(hundreds(e, b, tag, value, EU_MASCULINE));
    return put(b, value == 1 ? one : many);
}
/* sete horas, dez e vinte, uma hora e quarenta minutos, zero hora (Portugal zero horas) */
ttf_status_t pt_clock(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned hour, unsigned minute, int second,
                      char style) {
    int named = style == 'l' || !hour || !minute || second >= 0;
    if (hour)
        TRY(hundreds(e, b, tag, hour, EU_FEMININE));
    else
        TRY(numbered(e, b, tag, 0, EU_ALONE));
    if (named)
        TRY(put(b, hour == 1 || (!hour && style != 'p' && strcmp(tag, PT_PT)) ? "hora" : "horas"));
    if (minute && second <= 0)
        TRY(put(b, "e"));
    if (minute && named)
        TRY(part(e, b, tag, minute, "minuto", "minutos"));
    else if (minute)
        TRY(hundreds(e, b, tag, minute, EU_MASCULINE));
    if (second > 0) {
        TRY(put(b, "e"));
        TRY(part(e, b, tag, (unsigned)second, "segundo", "segundos"));
    }
    return TTF_OK;
}
ttf_status_t pt_complete(const ttf_engine_t *e, const char *tag, ttf_resource_diagnostic_t *d) {
    static const char *const words[] = {"comma", "dot", "minus", "plus", "plus_minus", "percent", "permille", "hundred_percent",
        "and", "or", "or_o", "to", "of", "by", "per", "date_of", "money_and", "duration_and", "million", "millions", "thousand",
        "noon", "afternoon", "evening", "night", "small_hours", "morning", "squared", "cubed", "power", "root", "equals",
        "not_equal", "at_most", "at_least", "less", "greater", "about_equal", "times", "divided", "number", "hashtag",
        "version", "slash", "over", "sharp", "clock_to", "clock_to_one", "hundredths", "law_year", "score_to", "pi", "hyphen",
        "day2", "day3", "day4", "day5", "day6"};
    char key[12];
    size_t i;
    if (!ttf_find_pack(e, tag))
        return TTF_OK;
    for (i = 0; i < sizeof(words) / sizeof(*words); ++i)
        if (!row(e, tag, "eu_word", words[i]))
            return ttf_validation_error(d, "a Portuguese eu_word is missing");
    for (i = 0; i <= 900; i += i < 20 ? 1 : i < 100 ? 10 : 100) {
        snprintf(key, sizeof(key), "%u", (unsigned)i);
        if (!row(e, tag, "eu_number", key))
            return ttf_validation_error(d, "a Portuguese numeral is missing");
        snprintf(key, sizeof(key), "o%u", (unsigned)i);
        if (i && (i <= 10 || i >= 20) && !row(e, tag, "eu_number", key))
            return ttf_validation_error(d, "a Portuguese ordinal is missing");
    }
    if (!row(e, tag, "eu_number", "101") || !row(e, tag, "eu_number", "o1000"))
        return ttf_validation_error(d, "a Portuguese numeral is missing");
    for (i = 1; i <= 12; ++i) {
        snprintf(key, sizeof(key), "%u", (unsigned)i);
        if (!row(e, tag, "eu_month", key))
            return ttf_validation_error(d, "a Portuguese month is missing");
    }
    return TTF_OK;
}

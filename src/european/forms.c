/* The written forms the European packs share. Each reader looks at one position of the text, and when
   its form stands there it writes a program (european.h) and returns the end; the first one wins. */
#include "european.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char v[2 * TTF_IR_VALUE_SIZE];
    size_t n;
    int bad;
} program_t;
typedef struct {
    const ttf_european_t *l;
    const ttf_engine_t *e;
    const char *t;
    size_t n, p;
    program_t g;
} reader_t;
typedef struct {
    char one[40], many[48], gender;
} noun_t;

static int vowel(char c);
static void code_piece(reader_t *r, size_t q, size_t w);
static int labelled_list(const reader_t *r, const char *cue, int hyphens);
static size_t roman_label_end(const reader_t *r, size_t p);
static size_t share_france(reader_t *r, size_t q, unsigned over, unsigned under);
static int counted(const reader_t *r, size_t q);
/* A space, plain or non-breaking, ends just before p. */
static int space_before(const reader_t *r, size_t p) {
    return p && (r->t[p - 1] == ' ' || (p >= 2 && eu_space(r->t, r->n, p - 2) == 2) || (p >= 3 && eu_space(r->t, r->n, p - 3) == 3));
}
static void add(reader_t *r, const char *format, ...) {
    va_list args;
    int w;
    va_start(args, format);
    w = vsnprintf(r->g.v + r->g.n, sizeof(r->g.v) - r->g.n, format, args);
    va_end(args);
    if (w < 0 || (size_t)w + 1 >= sizeof(r->g.v) - r->g.n) {
        r->g.bad = 1;
        return;
    }
    r->g.n += (size_t)w;
    r->g.v[r->g.n++] = '|';
    r->g.v[r->g.n] = 0;
}
static size_t skip_space(const reader_t *r, size_t q) {
    return q + eu_space(r->t, r->n, q);
}
static int is_digit(const reader_t *r, size_t q) {
    return q < r->n && eu_digit(r->t[q]);
}
static int is_word(const reader_t *r, size_t q) {
    return eu_letter(r->t, r->n, q) != 0;
}
static size_t run(const reader_t *r, size_t q) {
    size_t z = q;
    while (is_digit(r, z))
        ++z;
    return z - q;
}
static int starts(const reader_t *r, size_t q, const char *s) {
    size_t w = strlen(s);
    return q + w <= r->n && !memcmp(r->t + q, s, w);
}
/* The width of a hyphen, dash or minus sign at q. */
/* l’1 */
static int after_apostrophe(const reader_t *r) {
    return r->p && (r->t[r->p - 1] == '\'' || (r->p > 3 && !memcmp(r->t + r->p - 3, "\xe2\x80\x99", 3) && eu_letter_before(r->t, r->p - 3)));
}
static size_t dash(const reader_t *r, size_t q) {
    return q < r->n && r->t[q] == '-' ? 1
           : starts(r, q, "\xe2\x80\x93") || starts(r, q, "\xe2\x80\x94") || starts(r, q, "\xe2\x88\x92") ||
                   starts(r, q, "\xe2\x80\x91")
               ? 3
               : 0;
}
/* What joins the two ends of a range: a dash, or a tilde between numbers. */
static size_t span(const reader_t *r, size_t q) {
    size_t w = dash(r, q);
    return w ? w : eu_tilde(r->t, r->n, q);
}
/* The text ends here, or only closing marks and a new line follow. */
static int sentence_stops(const reader_t *r, size_t q) {
    while (q < r->n && (r->t[q] == ')' || r->t[q] == '"' || r->t[q] == '\''))
        ++q;
    return q >= r->n || r->t[q] == '\n' || (starts(r, q, "\xc2\xbb") && sentence_stops(r, q + 2));
}
/* singular/plural/gender rows: eu_unit, eu_currency (then the same for the hundredth). */
static int noun_row(const reader_t *r, const char *kind, const char *key, int minor, noun_t *out) {
    const char *v = eu_res(r->l, r->e, kind, key), *a, *b;
    for (; v && minor > 0; --minor)
        if ((v = strchr(v, '/')) != NULL && (v = strchr(v + 1, '/')) != NULL && (v = strchr(v + 1, '/')) != NULL)
            ++v;
    if (!v || !(a = strchr(v, '/')) || !(b = strchr(a + 1, '/')))
        return 0;
    snprintf(out->one, sizeof(out->one), "%.*s", (int)(a - v), v);
    snprintf(out->many, sizeof(out->many), "%.*s", (int)(b - a - 1), a + 1);
    out->gender = b[1];
    return 1;
}
/* The longest key of a resource kind at q that is not the start of a longer word. */
static size_t key_at(const reader_t *r, const char *kind, size_t q, size_t most, char *key, size_t cap) {
    size_t w, limit = r->n - q < most ? r->n - q : most;
    for (w = limit; q < r->n && w; --w) {
        if (w + 1 >= cap || (q + w < r->n && ((unsigned char)r->t[q + w] & 0xc0) == 0x80))
            continue;
        if (is_word(r, q + w) && eu_letter_before(r->t, q + w))
            continue;
        if (is_digit(r, q + w) && (eu_letter_before(r->t, q + w) || eu_digit(r->t[q + w - 1])))
            continue;
        memcpy(key, r->t + q, w);
        key[w] = 0;
        if (eu_res(r->l, r->e, kind, key))
            return w;
    }
    return 0;
}
/* 5 kg, 90km/h, 40 µg/m³: the unit after a number that ends at q. */
static size_t money_per(reader_t *r, size_t q);
static size_t unit_at(const reader_t *r, size_t q, char *key, size_t cap, char *per, size_t per_cap) {
    size_t s = skip_space(r, q), w = key_at(r, "eu_unit", s, 12, key, cap), z;
    *per = 0;
    if (!w && s < r->n && r->t[s] >= 'A' && r->t[s] <= 'Z') {
        /* 5 Kg, 20 KM: a capital the symbol does not have */
        size_t i;
        char lower[16];
        for (i = 0; i < 4 && s + i < r->n && eu_alpha(r->t[s + i]); ++i)
            lower[i] = (char)(r->t[s + i] | 0x20);
        lower[i] = 0;
        if (i >= 2 && !is_word(r, s + i) && !is_digit(r, s + i) && eu_res(r->l, r->e, "eu_unit", lower)) {
            snprintf(key, cap, "%s", lower);
            w = i;
        }
    }
    if (!w)
        return 0;
    /* 4-2 t.a.b.: no tonnes */
    if (r->l->options & EU_ELIDES && !key[1] && eu_alpha(key[0]) && starts(r, s + w, ".") && is_word(r, s + w + 1))
        return 0;
    /* nel 2002 l'euro, 100 l'uno: an article, not litres */
    if (r->l->options & EU_LATER && eu_alpha(key[0]) && !key[1] && (starts(r, s + w, "'") || starts(r, s + w, "\xe2\x80\x99")) &&
        is_word(r, s + w + (r->t[s + w] == '\'' ? 1 : 3)))
        return 0;
    /* il n. 10 ha segnato: the verb, not hectares */
    if (r->l->options & EU_SOUND_ARTICLES && !strcmp(key, "ha")) {
        char next[24];
        size_t after = skip_space(r, s + w);
        if (eu_word(r->t, r->n, after, next, sizeof(next)) > after && !eu_cue_word(r->l, r->e, next, "hectare"))
            return 0;
    }
    /* em "1984", de 2009 ": a quotation mark, not inches */
    if (!strcmp(key, "\xe2\x80\x9d")) {
        size_t i, open = 0;
        for (i = 0; i + 2 < s; ++i)
            if (r->t[i] == (char)0xe2 && r->t[i + 1] == (char)0x80 && ((unsigned char)r->t[i + 2] == 0x9c || (unsigned char)r->t[i + 2] == 0x9d))
                open = (unsigned char)r->t[i + 2] == 0x9c;
        if (open)
            return 0;
    }
    if (w == 1 && (key[0] == '"' || key[0] == '\'')) {
        size_t i, open = 0;
        for (i = 0; i < s; ++i)
            if (r->t[i] == key[0])
                open = !i || strchr(" (\n", r->t[i - 1]) ? 1 : 0;
        if (s > q || open)
            return 0;
    }
    z = s + w;
    if (z < r->n && r->t[z] == '/') {
        size_t v = key_at(r, "eu_unit", z + 1, 12, per, per_cap);
        if (v)
            return z + 1 + v;
        *per = 0;
        /* 350 kWh/mês: said by money_per */
        if (is_word(r, z + 1)) {
            char every[16];
            return r->l->options && key_at(r, "eu_per", z + 1, 12, every, sizeof(every)) ? z : 0;
        }
    }
    return z;
}
static size_t currency_at(const reader_t *r, size_t q, char *code, size_t cap) {
    char key[12];
    size_t s = skip_space(r, q), w = key_at(r, "eu_currency_sign", s, 8, key, sizeof(key));
    const char *v = w ? eu_res(r->l, r->e, "eu_currency_sign", key) : NULL;
    /* 500 F francs, but seat 24F and 24 F-16 */
    if (!v || (!strcmp(key, "F") && (s == q || (starts(r, s + w, "-") && is_digit(r, s + w + 1)))))
        return 0;
    /* $3.500 in Buenos Aires: pesos where the text names a country that writes them so */
    snprintf(code, cap, "%s", !strcmp(key, "$") && eu_cue_near(r->l, r->e, r->t, r->n, "peso") ? "PESO" : v);
    return s + w;
}
/* millones, mil, billones after a number, as written; M or k only before a currency sign. */
static size_t scale_at(const reader_t *r, size_t q, char *word, size_t cap) {
    size_t s = skip_space(r, q), end = eu_word(r->t, r->n, s, word, cap), next;
    char second[24];
    if (end == s || !eu_cue_word(r->l, r->e, word, "scale"))
        return 0;
    next = eu_word(r->t, r->n, skip_space(r, end), second, sizeof(second));
    if (next > end && eu_cue_word(r->l, r->e, second, "scale") && strlen(word) + strlen(second) + 2 < cap) {
        strcat(word, " ");
        strcat(word, second);
        return next;
    }
    return end;
}
/* mi, bi: a short scale word has a row eu_word scale.mi milhão/milhões. Returns 1 when it had one. */
static int full_scale(const reader_t *r, char *word, size_t cap, int one) {
    char key[32];
    const char *v, *slash;
    snprintf(key, sizeof(key), "scale.%.20s", word);
    if (!(v = eu_res(r->l, r->e, "eu_word", key)) || !(slash = strchr(v, '/')))
        return 0;
    if (one)
        snprintf(word, cap, "%.*s", (int)(slash - v), v);
    else
        snprintf(word, cap, "%s", slash + 1);
    return 1;
}
/* The word at q is a plural noun a number counts. */
static int counted_noun(const reader_t *r, size_t q) {
    char w[40];
    size_t e = eu_word(r->t, r->n, q, w, sizeof(w)), n = strlen(w);
    if (e == q || eu_cue_word(r->l, r->e, w, "no_noun"))
        return 0;
    if (r->l->options & EU_ELIDES) /* 12500 personnes, 12500 journaux */
        return !eu_upper(r->t, r->n, q) && n > 2 && (w[n - 1] == 's' || w[n - 1] == 'x');
    if (!(r->l->options & EU_SOUND_ARTICLES))
        return n > 3 && w[n - 1] == 's' && eu_gender(r->l, r->e, w) != 0;
    return !eu_upper(r->t, r->n, q) && n > 2 && (w[n - 1] == 'i' || eu_cue_word(r->l, r->e, w, "plural"));
}
static size_t month_word(const reader_t *r, size_t q, unsigned *month) {
    char w[24], key[4];
    size_t e = eu_word(r->t, r->n, q, w, sizeof(w));
    unsigned m;
    for (m = 1; e > q && m <= 12; ++m) {
        const char *v;
        snprintf(key, sizeof(key), "%u", m);
        if ((v = eu_res(r->l, r->e, "eu_month", key)) != NULL && !strcmp(v, w)) {
            *month = m;
            return e;
        }
    }
    return 0;
}
/* The numeral starts with a vowel: otto, undici, ottanta, ottocento, uno */
static int opens(unsigned v) {
    if (v >= 1000 && v < 2000)
        return 0;
    while (v >= 1000)
        v /= 1000;
    return v == 1 || v == 8 || v == 11 || v / 10 == 8 || v / 100 == 8;
}
/* dal dieci, dall'otto; alle nove, all'una: which is a key of eu_word, its _v the form before a vowel */
static void put_article(reader_t *r, const char *which, int vowel_next) {
    add(r, "w%s%s", which, vowel_next ? "_v" : "");
}
/* al litro, all'ora, alla tonnellata: the unit after a slash */
static void put_per(reader_t *r, const char *per) {
    noun_t u;
    if (r->l->options & EU_SOUND_ARTICLES && noun_row(r, "eu_unit", per, 0, &u)) {
        char form = eu_one_form(r->l, u.gender, u.one);
        int open = form == 'v' || (u.gender == EU_MASCULINE && strchr("aeiou", *u.one) != NULL);
        add(r, open ? "wper_v" : form == EU_FEMININE ? "wper_f" : "wper_m");
    } else
        add(r, "wper");
    add(r, "u%s.1", per);
}
static void put_number(reader_t *r, const eu_number_t *a, char agreement) {
    if (a->mark && r->l->options & EU_LATER)
        agreement = EU_ALONE; /* uno virgola otto miliardi */
    if (a->mark)
        add(r, "x%s%c%s%c", a->whole, a->mark, a->part, agreement);
    else
        add(r, "n%s%c", a->whole, agreement);
}
static int is_one(const eu_number_t *a) {
    return !a->mark && !strcmp(a->whole, "1");
}
/* The noun behind the number is singular: 1; in French 0,5 and 1,9 too. */
static int one_noun(const reader_t *r, const eu_number_t *a) {
    return r->l->options & EU_BELOW_TWO ? !strcmp(a->whole, "1") || !strcmp(a->whole, "0") : is_one(a);
}
/* de, d' before the noun */
static void put_of(reader_t *r, const char *noun) {
    add(r, eu_elides(r->l, r->e, noun) ? "wof_v" : "wof");
}
static void put_of_currency(reader_t *r, const char *code) {
    noun_t c;
    put_of(r, noun_row(r, "eu_currency", code, 0, &c) ? c.many : "");
}
/* The number of a year, a page: quatre-vingt, deux cent without the s of an amount. */
static char rank(const reader_t *r) {
    return r->l->options & EU_ELIDES ? EU_RANK : EU_ALONE;
}
static void put_unit(reader_t *r, const eu_number_t *a, const char *key, const char *per) {
    noun_t u;
    if (!noun_row(r, "eu_unit", key, 0, &u))
        return;
    if (!(r->l->options & EU_ELIDES) && a->mark && !strcmp(a->part, "5") && !*per && strcmp(a->whole, "0") && u.gender == EU_FEMININE && key[0] == 'h' &&
        key[1] != 'a') {
        /* 1,5 h una hora y media */
        add(r, "n%s%c", a->whole, u.gender);
        add(r, "u%s.%d", key, strcmp(a->whole, "1") ? 2 : 1);
        add(r, "wand");
        add(r, "q1/2%cu", u.gender);
        return;
    }
    /* 1,75 m un mètre soixante-quinze */
    if (r->l->options & EU_FRANCE_NUMBERS && a->mark && !strcmp(key, "m") && !*per && strlen(a->part) == 2 && *a->whole != '0' && strcmp(a->part, "00")) {
        add(r, "n%sm", a->whole);
        add(r, "um.%d", !strcmp(a->whole, "1") ? 1 : 2);
        add(r, *a->part == '0' ? "d0" : "n%ss", a->part);
        if (*a->part == '0')
            add(r, "n%ss", a->part + 1);
        return;
    }
    put_number(r, a, a->mark && !(r->l->options & EU_DECIMAL_AGREES) ? EU_ALONE : is_one(a) ? eu_one_form(r->l, u.gender, u.one) : u.gender);
    add(r, "u%s.%d", key, one_noun(r, a) ? 1 : 2);
    if (*per)
        put_per(r, per);
}
/* 14,50 € catorce euros con cincuenta; 0,82 € ochenta y dos céntimos; 1,459 €/l as a decimal */
static void put_money(reader_t *r, const eu_number_t *a, const char *code) {
    noun_t c, minor;
    size_t digits = strlen(a->part);
    unsigned cents = eu_value(a->part, digits);
    if (!noun_row(r, "eu_currency", code, 0, &c))
        return;
    if (digits == 2 && noun_row(r, "eu_currency", code, 1, &minor)) {
        if (!strcmp(a->whole, "0") && cents) {
            add(r, "n%u%c", cents, minor.gender);
            add(r, "c%s.%d", code, cents == 1 ? 3 : 4);
            return;
        }
        add(r, "n%s%c", a->whole, c.gender);
        add(r, "c%s.%d", code, one_noun(r, a) || !strcmp(a->whole, "1") ? 1 : 2);
        if (cents && r->l->options & EU_ELIDES) {
            /* un euro zéro cinq, quatorze euros quatre-vingt-dix */
            if (cents < 10)
                add(r, "d0");
            add(r, "n%us", cents);
        } else if (cents) {
            add(r, "wmoney_and");
            if (r->l->options & EU_CENTS_SAID || (cents < 10 && r->l->options & EU_SOUND_ARTICLES)) {
                add(r, "n%u%c", cents, minor.gender);
                add(r, "c%s.%d", code, cents == 1 ? 3 : 4);
            } else
                add(r, "n%u%c", cents, EU_ALONE);
        }
        return;
    }
    put_number(r, a, a->mark ? EU_ALONE : c.gender);
    add(r, "c%s.%d", code, one_noun(r, a) ? 1 : 2);
}
/* €/kg el kilo, €/mes al mes */
static size_t money_per(reader_t *r, size_t q) {
    char key[16];
    size_t w;
    if (q >= r->n || r->t[q] != '/' || !(w = key_at(r, "eu_per", q + 1, 12, key, sizeof(key))))
        return q;
    add(r, "t%s", eu_res(r->l, r->e, "eu_per", key));
    if (key[w - 1] == '.' && sentence_stops(r, q + 1 + w))
        add(r, ".");
    return q + 1 + w;
}
/* What follows an amount: a currency (with a scale), %, a unit. 0 when nothing does. */
static size_t amount(reader_t *r, const eu_number_t *a) {
    char key[16], per[16], word[40];
    size_t q, s = skip_space(r, a->end), z;
    eu_number_t comma;
    if (r->l->options & EU_ELIDES && a->mark == '.') {
        /* 1.5 km is said like 1,5 km */
        comma = *a;
        comma.mark = ',';
        a = &comma;
    }
    /* 75 p. 100, in Quebec */
    if (r->l->options & EU_FRANCE_NUMBERS && (starts(r, s, "p. 100") || starts(r, s, "p. cent") || starts(r, s, "p.\xc2\xa0" "100"))) {
        put_number(r, a, EU_ALONE);
        add(r, "wpercent");
        return s + 2 + eu_space(r->t, r->n, s + 2) + (starts(r, s + 2 + eu_space(r->t, r->n, s + 2), "cent") ? 4 : 3);
    }
    if (starts(r, s, "%") || starts(r, s, "\xe2\x80\xb0")) {
        int thousand = r->t[s] != '%';
        if (!thousand && !a->mark && !strcmp(a->whole, "100"))
            add(r, "whundred_percent");
        else {
            put_number(r, a, EU_ALONE);
            add(r, thousand ? "wpermille" : "wpercent");
        }
        return s + (thousand ? 3 : 1);
    }
    if ((q = currency_at(r, a->end, key, sizeof(key))) != 0) {
        put_money(r, a, key);
        return money_per(r, q);
    }
    if (s < r->n && (r->t[s] == 'M' || r->t[s] == 'k' || r->t[s] == 'K') && !is_word(r, s + 1) &&
        (q = currency_at(r, s + 1, key, sizeof(key))) != 0) {
        int million = r->t[s] == 'M';
        if (!million && a->mark && r->l->options & EU_ELIDES && strlen(a->part) <= 3)
            add(r, "n%.20s%s%.*ss", a->whole, a->part, (int)(3 - strlen(a->part)), "000"); /* 1,5 k€ mille cinq cents euros */
        else if (!million && !a->mark && r->l->options & EU_LATER)
            add(r, "n%.20s000s", a->whole); /* 10k € diecimila euro */
        else {
            if (million || !is_one(a))
                put_number(r, a, EU_MASCULINE);
            add(r, million ? (one_noun(r, a) ? "wmillion" : "wmillions") : "wthousand");
        }
        if (million)
            put_of_currency(r, key);
        add(r, "c%s.2", key);
        return q;
    }
    /* 12,5k followers, 2,3M de visitas */
    if ((z = eu_short_scale(r->l, r->e, r->t, r->n, a)) != 0) {
        char w[40];
        if (r->t[a->end] != 'M') {
            add(r, "n%.20s%s%.*s%c", a->whole, a->part, (int)(3 - strlen(a->part)), "000", EU_MASCULINE);
            return z;
        }
        put_number(r, a, EU_MASCULINE);
        add(r, one_noun(r, a) ? "wmillion" : "wmillions");
        q = eu_word(r->t, r->n, skip_space(r, z), w, sizeof(w));
        if (q > z && eu_cue_word(r->l, r->e, w, "short_scale"))
            add(r, "wof");
        return z;
    }
    if ((z = scale_at(r, a->end, word, sizeof(word))) != 0) {
        size_t of = skip_space(r, z), sign = z;
        int shortened = full_scale(r, word, sizeof(word), one_noun(r, a));
        char w[16];
        of = eu_word(r->t, r->n, of, w, sizeof(w));
        if (eu_cue_word(r->l, r->e, w, "of"))
            sign = of + (r->l->options & EU_ELIDES ? (starts(r, of, "'") ? 1 : starts(r, of, "\xe2\x80\x99") ? 3 : 0) : 0); /* 80 millions d'€ */
        if ((q = currency_at(r, sign, key, sizeof(key))) != 0 && !eu_alpha(r->t[q - 1])) {
            put_number(r, a, EU_MASCULINE);
            add(r, "t%s", word);
            if (strcmp(word, "mil"))
                put_of_currency(r, key);
            add(r, "c%s.2", key);
            return q;
        }
        /* 50 milioni di km */
        if (sign == of && of > skip_space(r, z) && strcmp(word, "mil") && (q = unit_at(r, sign, key, sizeof(key), per, sizeof(per))) != 0 && key[0] == 'k' && !*per) {
            put_number(r, a, EU_MASCULINE);
            add(r, "t%s", word);
            add(r, "wof");
            add(r, "u%s.2", key);
            return q;
        }
        /* 2,5 millones, 21 millones de personas: the scale is masculine */
        /* but 500 mil cópias, 200 mil personas: mil leaves the gender to the noun */
        put_number(r, a, a->mark ? EU_ALONE : !strcmp(word, "mil") && eu_agreement(r->l, r->e, r->t, r->n, z) == EU_FEMININE ? EU_FEMININE : EU_MASCULINE);
        if (shortened) {
            add(r, "t%s", word);
            return z;
        }
        return a->end;
    }
    if ((q = unit_at(r, a->end, key, sizeof(key), per, sizeof(per))) != 0) {
        const char *hundred = eu_res(r->l, r->e, "eu_word", "per_hundred_km");
        if (hundred && !*per && starts(r, q, "/100") && starts(r, skip_space(r, q + 4), "km")) {
            put_unit(r, a, key, "");
            add(r, "wper_hundred_km");
            return skip_space(r, q + 4) + 2;
        }
        put_unit(r, a, key, per);
        if (r->l->options & EU_LATER && r->t[q - 1] == '.' && sentence_stops(r, q))
            add(r, ".");
        return r->l->options && !*per ? money_per(r, q) : q;
    }
    return 0;
}

/* ---- dates and times ---- */

static int month_ok(unsigned month) {
    return month >= 1 && month <= 12;
}
static void put_date(reader_t *r, unsigned day, unsigned month, unsigned year, int with_year) {
    if (day == 1 && r->l->options & EU_FIRST_ORDINAL && !after_apostrophe(r))
        add(r, "o1m");
    else
        add(r, "n%u%c", day, EU_ALONE);
    add(r, "wdate_of");
    add(r, "m%u", month);
    if (with_year) {
        add(r, "wdate_of");
        add(r, "n%u%c", year, rank(r));
    }
}
static unsigned full_year(const char *t, size_t digits) {
    unsigned y = eu_value(t, digits);
    return digits == 2 ? (y < 50 ? 2000 + y : 1900 + y) : y;
}
/* 2 ene. 2024, 15-feb-2025 */
static size_t date_named(reader_t *r) {
    size_t a = run(r, r->p), q = r->p + a, s, end, z;
    char w[16], mark = 0;
    const char *v;
    if (a < 1 || a > 2 || q >= r->n)
        return 0;
    if (r->t[q] == '-' || r->t[q] == '/')
        mark = r->t[q];
    else if (!eu_space(r->t, r->n, q))
        return 0;
    s = mark ? q + 1 : skip_space(r, q);
    end = eu_word(r->t, r->n, s, w, sizeof(w));
    if (end == s || !(v = eu_res(r->l, r->e, "eu_month_abbr", w)) || !eu_date_ok(eu_value(r->t + r->p, a), (unsigned)atoi(v)))
        return 0;
    z = end + (end < r->n && r->t[end] == '.');
    s = mark ? z + (z < r->n && r->t[z] == mark) : skip_space(r, z);
    if (s > z && (run(r, s) == 4 || (mark && run(r, s) == 2))) {
        put_date(r, eu_value(r->t + r->p, a), (unsigned)atoi(v), full_year(r->t + s, run(r, s)), 1);
        return s + run(r, s);
    }
    /* 5 mar is the sea or a month: only with its stop, or joined */
    if (z == end && !mark)
        return 0;
    put_date(r, eu_value(r->t + r->p, a), (unsigned)atoi(v), 0, 0);
    if (z > end && sentence_stops(r, z))
        add(r, ".");
    return z;
}
/* 15/09/2025, 24.06.1993, 5-2-2024, 31/12/26, 2024-11-05, 3-X-1987 */
static size_t date_at(reader_t *r) {
    size_t p = r->p, a = run(r, p), q = p + a, b, c, end;
    unsigned day, month, year;
    char mark;
    if (a == 4 && q < r->n && (r->t[q] == '-' || r->t[q] == '/') && (b = run(r, q + 1)) == 2 &&
        q + 3 < r->n && r->t[q + 3] == r->t[q] && run(r, q + 4) == 2) {
        year = eu_value(r->t + p, 4);
        month = eu_value(r->t + q + 1, 2);
        day = eu_value(r->t + q + 4, 2);
        if (!eu_date_ok(day, month) || is_word(r, q + 6))
            return 0;
        put_date(r, day, month, year, 1);
        return q + 6;
    }
    if (a < 1 || a > 2 || q >= r->n || !strchr("/-.", r->t[q]))
        return 0;
    mark = r->t[q];
    day = eu_value(r->t + p, a);
    month = eu_roman(r->t, r->n, q + 1, &end);
    if (month && mark != '.' && end < r->n && r->t[end] == mark && month_ok(month) && day >= 1 && day <= 31 &&
        ((c = run(r, end + 1)) == 4 || c == 2)) {
        put_date(r, day, month, full_year(r->t + end + 1, c), 1);
        return end + 1 + c;
    }
    /* 05/2028; Lei 12/2015 is a number and its year */
    if (r->l->options & EU_MONTH_YEAR && a == 2 && mark == '/' && run(r, q + 1) == 4 && month_ok(day) && eu_value(r->t + q + 1, 4) >= 1900 &&
        eu_value(r->t + q + 1, 4) <= 2100 && !is_word(r, q + 5) && !(q + 5 < r->n && r->t[q + 5] == '/') &&
        !eu_cue_before(r->l, r->e, r->t, p, "label") && !eu_cue_before(r->l, r->e, r->t, p, "law") &&
        !eu_cue_before(r->l, r->e, r->t, p, "code")) {
        add(r, "m%u", day);
        add(r, "wdate_of");
        add(r, "n%.4ss", r->t + q + 1);
        return q + 5;
    }
    if ((b = run(r, q + 1)) < 1 || b > 2)
        return 0;
    month = eu_value(r->t + q + 1, b);
    end = q + 1 + b;
    if (end < r->n && r->t[end] == mark && ((c = run(r, end + 1)) == 4 || c == 2) && eu_date_ok(day, month) &&
        !(c == 2 && mark == '.' && a == 1 && b == 1)) {
        size_t z = end + 1 + c;
        if (z < r->n && r->t[z] == mark && is_digit(r, z + 1))
            return 0;
        put_date(r, day, month, full_year(r->t + end + 1, c), 1);
        return z;
    }
    /* el 07/03, sáb. 31/05: without a year only where a word says so; el 1/2 kg is a fraction */
    {
        char key[16], per[16];
        if (unit_at(r, end, key, sizeof(key), per, sizeof(per)))
            return 0;
    }
    if (mark == '/' && eu_date_ok(day, month) && !(end < r->n && (r->t[end] == '/' || r->t[end] == '%')) &&
        !is_word(r, end) &&
        (eu_cue_before(r->l, r->e, r->t, p, "date") ||
         /* 07/11: no fraction is written with a zero in front */
         (r->l->options & EU_MONTH_YEAR && a == 2 && b == 2 && (r->t[p] == '0' || r->t[q + 1] == '0') &&
          !eu_cue_before(r->l, r->e, r->t, p, "law") && !eu_cue_before(r->l, r->e, r->t, p, "code")))) {
        char w[24];
        size_t s = eu_word(r->t, r->n, skip_space(r, end), w, sizeof(w));
        /* el 3/4 de la población is a fraction; el 07/03 de 2024 is not */
        if (s > end && eu_cue_word(r->l, r->e, w, "of") && !is_digit(r, skip_space(r, s)) && r->t[p] != '0')
            return 0;
        put_date(r, day, month, 0, 0);
        return end;
    }
    return 0;
}
typedef struct {
    unsigned hour, minute;
    int second;
    size_t end;
    int marked; /* h or hs after it */
    int letter; /* 8h30 */
} clock_t_;
static size_t hour_mark(const reader_t *r, size_t q) {
    static const char *const marks[] = {"hrs.", "hrs", "hs.", "hs", "h.", "h", "horas"};
    size_t s = skip_space(r, q), i;
    if (r->l->options & EU_FRANCE_NUMBERS && starts(r, s, "H") && !is_word(r, s + 1) && !is_digit(r, s + 1))
        return s + 1; /* 14H */
    for (i = 0; i < sizeof(marks) / sizeof(*marks); ++i)
        if (starts(r, s, marks[i]) && !is_word(r, s + strlen(marks[i])) && !is_digit(r, s + strlen(marks[i])))
            /* the stop of a sentence is not the stop of h. */
            return s + strlen(marks[i]) - (marks[i][strlen(marks[i]) - 1] == '.' && s + strlen(marks[i]) >= r->n);
    return 0;
}
/* 9:30, 21.00 h, 7:45:10; a dot only with an hour mark or a word for the hour before it */
static int clock_at(const reader_t *r, size_t p, int timed, clock_t_ *c) {
    size_t a = run(r, p), q = p + a, z;
    if (r->l->options & EU_FRANCE_NUMBERS && a >= 1 && a <= 2 && eu_value(r->t + p, a) <= 24) {
        /* 21 h 08, 14H30 */
        size_t s = skip_space(r, q), m = s + 1;
        char key[16], per[16];
        if (s < r->n && (r->t[s] == 'h' || r->t[s] == 'H') && (m = skip_space(r, m)) && run(r, m) == 2 && eu_value(r->t + m, 2) < 60 &&
            !is_word(r, m + 2) && !(m + 3 < r->n && strchr(".,:/-", r->t[m + 2]) && is_digit(r, m + 3)) &&
            !(m > s + 1 && (hour_mark(r, m + 2) || unit_at(r, m + 2, key, sizeof(key), per, sizeof(per)) || starts(r, skip_space(r, m + 2), "%") ||
                            counted_noun(r, skip_space(r, m + 2))))) {
            c->hour = eu_value(r->t + p, a);
            c->minute = eu_value(r->t + m, 2);
            c->second = -1;
            c->end = m + 2;
            c->letter = 1;
            c->marked = 0;
            return 1;
        }
    }
    if (a < 1 || a > 2 || q >= r->n ||
        (r->t[q] != ':' && r->t[q] != '.' && r->t[q] != 'h' &&
         !(r->t[q] == ',' && timed && (eu_cue_before(r->l, r->e, r->t, p, "clock_word") || eu_cue_before(r->l, r->e, r->t, p, "clock_comma")))) || run(r, q + 1) != 2)
        return 0;
    /* diluire 1:10 */
    if (r->t[q] == ':' && eu_cue_before(r->l, r->e, r->t, p, "ratio"))
        return 0;
    /* 1:12,5: no minutes have a tenth */
    if (r->t[q] == ':' && a == 1 && !timed && q + 4 < r->n && r->t[q + 3] == ',' && is_digit(r, q + 4))
        return 0;
    c->hour = eu_value(r->t + p, a);
    c->minute = eu_value(r->t + q + 1, 2);
    c->second = -1;
    c->end = q + 3;
    c->letter = r->t[q] == 'h';
    if (c->hour > 24 || c->minute > 59)
        return 0;
    if (r->t[q] == ':' && c->end < r->n && r->t[c->end] == ':' && run(r, c->end + 1) == 2 &&
        eu_value(r->t + c->end + 1, 2) < 60) {
        c->second = (int)eu_value(r->t + c->end + 1, 2);
        c->end += 3;
    }
    z = hour_mark(r, c->end);
    c->marked = z != 0;
    if (r->t[q] == '.' && !z && (!timed || r->l->options & EU_FRANCE_NUMBERS)) /* à 3.50 € */
        return 0;
    if (z)
        c->end = z;
    return !is_word(r, c->end) &&
           !(c->end + 1 < r->n && strchr(".:/", r->t[c->end]) && is_digit(r, c->end + 1));
}
static void put_clock(reader_t *r, const clock_t_ *c) {
    /* 2:01:09 of a race: hours, minutes and seconds */
    if (c->second >= 0 && !eu_cue_before(r->l, r->e, r->t, r->p, "clock") && !c->marked) {
        unsigned part[3] = {c->hour, c->minute, (unsigned)c->second};
        static const char *const keys[] = {"h", "min", "s"};
        size_t k;
        noun_t u;
        for (k = 0; k < 3; ++k) {
            if (!part[k] || !noun_row(r, "eu_unit", keys[k], 0, &u))
                continue;
            if (k == 2 || (k == 1 && !part[2]))
                add(r, "wduration_and");
            add(r, "n%u%c", part[k], part[k] == 1 ? eu_one_form(r->l, u.gender, u.one) : u.gender);
            add(r, "u%s.%d", keys[k], part[k] == 1 ? 1 : 2);
        }
    } else if (c->letter && c->second < 0 && r->l->options & EU_HOUR_LETTER &&
               !eu_cue_before(r->l, r->e, r->t, r->p, "clock"))
        /* tempo de espera: 1h40 */
        add(r, "k%u:%02u:l", c->hour, c->minute);
    else if (c->second >= 0)
        add(r, "k%u:%02u:%02d%c", c->hour, c->minute, c->second, c->marked ? 'h' : '-');
    else if (!c->hour && r->l->options & EU_BRAZIL_NUMBERS && r->p >= 2 && r->t[r->p - 1] == ' ' && r->t[r->p - 2] == 's')
        add(r, "k0:%02u:p", c->minute); /* às 0h */
    else
        add(r, "k%u:%02u:%c", c->hour, c->minute, c->marked ? 'h' : '-');
}
/* p. m., pm, a. m. after an hour: the part of the day */
static size_t meridiem(const reader_t *r, size_t q, int *afternoon) {
    static const char *const forms[] = {"p. m.", "p.m.", "p. m", "p.m", "pm", "PM", "P. M.", "P.M.",
                                        "a. m.", "a.m.", "a. m", "a.m", "am", "AM", "A. M.", "A.M."};
    size_t s = skip_space(r, q), i;
    for (i = 0; i < sizeof(forms) / sizeof(*forms); ++i)
        if (starts(r, s, forms[i]) && !is_word(r, s + strlen(forms[i]))) {
            *afternoon = i < 8;
            return s + strlen(forms[i]);
        }
    return 0;
}
/* The word between two times: as nove às dezoito, but dez a doze horas; à before one o'clock */
static void put_until(reader_t *r, size_t p, const clock_t_ *c) {
    if (eu_cue_before(r->l, r->e, r->t, p, "between"))
        add(r, "wand");
    else if (eu_res(r->l, r->e, "eu_word", "clock_to"))
        add(r, c->hour == 1 ? "wclock_to_one" : "wclock_to");
    else
        add(r, "wto");
}
/* 14h or 14h30 at q, the letter written */
static int lettered_hour(const reader_t *r, size_t q, clock_t_ *c) {
    size_t a = run(r, q), z = q + a;
    if (clock_at(r, q, 1, c))
        return c->letter || c->marked;
    if (a < 1 || a > 2 || z >= r->n || r->t[z] != 'h' || is_word(r, z + 1) || is_digit(r, z + 1))
        return 0;
    memset(c, 0, sizeof(*c));
    c->hour = eu_value(r->t + q, a);
    c->second = -1;
    c->marked = 1;
    c->end = z + 1;
    return c->hour <= 24;
}
/* 14h-16h, 9h30–12h, 8h/12h */
static size_t hour_span(reader_t *r) {
    clock_t_ a, b;
    size_t q, d;
    if (!(r->l->options & EU_HOUR_LETTER) || !lettered_hour(r, r->p, &a))
        return 0;
    q = skip_space(r, a.end);
    if (!(d = dash(r, q)) || !lettered_hour(r, skip_space(r, q + d), &b))
        return 0;
    if (r->l->options & EU_FROM_TO && !eu_cue_before(r->l, r->e, r->t, r->p, "from_hours"))
        put_article(r, "from_hours", a.hour == 1);
    add(r, "k%u:%02u:-", a.hour, a.minute);
    put_until(r, r->p, &b);
    add(r, "k%u:%02u:-", b.hour, b.minute);
    return b.end;
}
/* 9 in dalle 9-18 */
static int plain_hour(const reader_t *r, size_t p, clock_t_ *c) {
    size_t a = run(r, p), z = p + a;
    if (a < 1 || a > 2 || eu_value(r->t + p, a) > 24 || is_word(r, z) || (z + 1 < r->n && strchr(".,:/", r->t[z]) && is_digit(r, z + 1) && !(r->t[z] == '/' && dash(r, z + 1 + run(r, z + 1)))))
        return 0;
    memset(c, 0, sizeof(*c));
    c->hour = eu_value(r->t + p, a);
    c->second = -1;
    c->end = z;
    return 1;
}
/* orario 9-13 e 15-19, 15-19: the cue stands before the first pair of hours */
static int chained_hours(const reader_t *r, size_t p) {
    size_t q = p, b;
    char w[8];
    int turn;
    if (!(r->l->options & EU_FROM_TO))
        return 0;
    for (turn = 0; turn < 3; ++turn) {
        while (q && r->t[q - 1] == ' ')
            --q;
        if (q && strchr(",/;", r->t[q - 1]))
            --q;
        else {
            b = eu_word_before(r->t, q, w, sizeof(w));
            if (b == q || !eu_cue_word(r->l, r->e, w, "and"))
                return 0;
            q = b;
        }
        while (q && r->t[q - 1] == ' ')
            --q;
        for (b = q; b && (eu_digit(r->t[b - 1]) || strchr(".:-", r->t[b - 1]) || (b >= 3 && !memcmp(r->t + b - 3, "\xe2\x80\x93", 3))); )
            b -= eu_digit(r->t[b - 1]) || strchr(".:-", r->t[b - 1]) ? 1 : 3;
        if (q - b < 3 || !eu_digit(r->t[b]) || (!memchr(r->t + b, '-', q - b) && !memchr(r->t + b, '\xe2', q - b)))
            return 0;
        if (eu_cue_before(r->l, r->e, r->t, b, "clock"))
            return 1;
        q = b;
    }
    return 0;
}
static size_t time_at(reader_t *r) {
    size_t p = r->p, a = run(r, p), z, d;
    int timed = eu_cue_before(r->l, r->e, r->t, p, "clock") || chained_hours(r, p) ||
                (r->l->options & EU_FROM_TO && dash(r, p + a) && eu_cue_before(r->l, r->e, r->t, p, "weekday_hours")),
        afternoon = 0;
    clock_t_ c, c2;
    int whole = 0;
    eu_number_t scale;
    if (r->l->options & EU_FRANCE_NUMBERS && a == 1 && starts(r, p, "1:") && eu_count(r->l, r->e, r->t, r->n, p + 2, &scale) && scale.grouped)
        return 0; /* 1:50 000 */
    if (!clock_at(r, p, timed, &c)) {
        if (a < 1 || a > 2 || (c.hour = eu_value(r->t + p, a)) > 24)
            return 0;
        c.minute = 0;
        c.second = -1;
        c.marked = c.letter = 0;
        c.end = p + a;
        whole = 1;
        /* 8.30-12.30, dalle 9-18: two hours tell each other */
        if (r->l->options & EU_FROM_TO && (z = dash(r, c.end + (starts(r, c.end, ".") ? 3 : 0))) != 0 &&
            ((clock_at(r, p, 1, &c) && clock_at(r, c.end + z, 1, &c2) && c2.hour >= c.hour &&
              (timed || !(starts(r, skip_space(r, c2.end), "\xe2\x82\xac") || starts(r, skip_space(r, c2.end), "%") || counted_noun(r, skip_space(r, c2.end))))) ||
             (timed && !clock_at(r, p, 1, &c) && plain_hour(r, p, &c) && (clock_at(r, c.end + z, 1, &c2) || plain_hour(r, c.end + z, &c2)))))
            whole = 0;
        else if (r->l->options & EU_FROM_TO)
            c.hour = eu_value(r->t + p, a), c.minute = 0, c.second = -1, c.marked = c.letter = 0, c.end = p + a;
    }
    if ((z = meridiem(r, c.end, &afternoon)) != 0 && c.hour >= 1 && c.hour <= 12) {
        const char *part = afternoon ? (c.hour == 12 ? "noon" : c.hour <= 6 ? "afternoon" : c.hour <= 8 ? "evening" : "night")
                                     : (c.hour == 12 ? "night" : c.hour <= 5 ? "small_hours" : "morning");
        put_clock(r, &c);
        add(r, "w%s", part);
        /* the stop of p. m. ends the sentence too */
        if (z == r->n && r->t[z - 1] == '.')
            add(r, ".");
        return z;
    }
    /* orario 9 - 13 */
    if (whole && timed && r->l->options & EU_FROM_TO && eu_space(r->t, r->n, c.end) && (z = dash(r, skip_space(r, c.end))) != 0 &&
        plain_hour(r, skip_space(r, skip_space(r, c.end) + z), &c2) && plain_hour(r, p, &c))
        whole = 0;
    if (whole) {
        /* a las 8 h; 9-14 h and 9 a 14 h are the range's */
        if ((!timed && c.hour) || !(z = hour_mark(r, c.end)))
            return 0;
        c.marked = 1;
        c.end = z;
        put_clock(r, &c);
        return z;
    }
    /* 10:00-14:00 h */
    d = c.end;
    if (eu_space(r->t, r->n, d) && span(r, skip_space(r, d)) &&
        eu_space(r->t, r->n, skip_space(r, d) + span(r, skip_space(r, d))))
        d = skip_space(r, d);
    if ((z = span(r, d)) != 0) {
        z = skip_space(r, d + z);
        if (clock_at(r, z, 1, &c2) || (r->l->options & EU_FROM_TO && (timed || r->t[p + a] == ':') && plain_hour(r, z, &c2))) {
            int bare = 0;
            if (r->l->options & EU_FROM_TO && !eu_cue_before(r->l, r->e, r->t, p, "from_hours") &&
                !eu_cue_before(r->l, r->e, r->t, p, "between") && !(bare = eu_cue_before(r->l, r->e, r->t, p, "clock_word")))
                put_article(r, "from_hours", c.hour == 1);
            put_clock(r, &c);
            if (!bare)
                put_until(r, p, &c2);
            put_clock(r, &c2);
            /* 7-12/14-18 */
            if (r->l->options & EU_FROM_TO && !bare && starts(r, c2.end, "/") && (clock_at(r, c2.end + 1, 1, &c) || plain_hour(r, c2.end + 1, &c)) &&
                dash(r, c.end) && (clock_at(r, c.end + dash(r, c.end), 1, &c2) || plain_hour(r, c.end + dash(r, c.end), &c2))) {
                add(r, "wand");
                put_article(r, "from_hours", c.hour == 1);
                put_clock(r, &c);
                put_until(r, p, &c2);
                put_clock(r, &c2);
            }
            return c2.end;
        }
    }
    put_clock(r, &c);
    return c.end;
}
/* 58"34, 1'58"34: seconds and hundredths of a race */
static void put_count(reader_t *r, unsigned v, const char *key) {
    noun_t u;
    if (!noun_row(r, "eu_unit", key, 0, &u))
        return;
    add(r, "n%u%c", v, v == 1 ? eu_one_form(r->l, u.gender, u.one) : u.gender);
    add(r, "u%s.%d", key, v == 1 ? 1 : 2);
}
static void put_seconds(reader_t *r, unsigned minutes, unsigned seconds, size_t at, size_t digits) {
    static const char *const many[] = {"tenths", "hundredths", "thousandths"}, *const one[] = {"tenth", "hundredth", "thousandth"};
    const char *gender = eu_res(r->l, r->e, "eu_word", "tenth_gender");
    unsigned part = eu_value(r->t + at, digits);
    if (minutes)
        put_count(r, minutes, "min");
    put_count(r, seconds, "s");
    if (!part)
        return;
    add(r, "wduration_and");
    add(r, "n%u%c", part, gender ? *gender : 'm');
    add(r, "w%s", (part == 1 ? one : many)[digits - 1]);
}
/* 1:18,4, 2:05:31,7: minutes, seconds and tenths of a race; not John 1:18,20, nor a ratio 1:12,5 */
static size_t lap_at(reader_t *r) {
    size_t q = r->p, a = run(r, q), z = q + a, digits;
    unsigned first = eu_value(r->t + q, a), minutes = first;
    int hours = 0;
    if (a < 1 || a > 2 || !starts(r, z, ":") || run(r, z + 1) != 2 || eu_value(r->t + z + 1, 2) > 59)
        return 0;
    if (starts(r, z + 3, ":") && run(r, z + 4) == 2 && eu_value(r->t + z + 4, 2) < 60) {
        hours = 1;
        minutes = eu_value(r->t + z + 1, 2);
        z += 3;
    }
    digits = starts(r, z + 3, ",") ? run(r, z + 4) : 0;
    if (!digits || digits > 3 || is_word(r, z + 4 + digits) || (z + 5 + digits < r->n && strchr(".,:-/", r->t[z + 4 + digits]) && is_digit(r, z + 5 + digits)))
        return 0;
    if (!hours && (eu_cue_before(r->l, r->e, r->t, q, "verse") || eu_cue_near(r->l, r->e, r->t, r->n, "ratio_near")))
        return 0;
    if (hours && first)
        put_count(r, first, "h");
    put_seconds(r, minutes, eu_value(r->t + z + 1, 2), z + 4, digits);
    return z + 4 + digits;
}
/* 2 h 8 min 14 s, 1h 30m, 45', 4'12" */
static size_t duration_at(reader_t *r) {
    static const char *const keys[] = {"h", "min", "s"};
    size_t q = r->p, k, count = 0, end = 0, first = 3;
    unsigned value[3] = {0, 0, 0};
    int seen[3] = {0, 0, 0};
    unsigned hundredths = 0;
    size_t a = run(r, q);
    if (a && a <= 3 && (starts(r, q + a, "'") || starts(r, q + a, "\xe2\x80\xb2") || starts(r, q + a, "\xe2\x80\x99"))) {
        size_t w = r->t[q + a] == '\'' ? 1 : 3, b;
        /* 3' 20" */
        if (eu_space(r->t, r->n, q + a + w) && run(r, skip_space(r, q + a + w)) && starts(r, skip_space(r, q + a + w) + run(r, skip_space(r, q + a + w)), "\""))
            w += eu_space(r->t, r->n, q + a + w);
        b = run(r, q + a + w);
        value[1] = eu_value(r->t + q, a);
        /* 1'58"34 */
        if (r->l->options & (EU_ORDINAL_SIGN | EU_ELIDES) && b == 2 && starts(r, q + a + w + b, "\"") && run(r, q + a + w + b + 1) && run(r, q + a + w + b + 1) <= 3) {
            size_t part = run(r, q + a + w + b + 1);
            put_seconds(r, value[1], eu_value(r->t + q + a + w, b), q + a + w + b + 1, part);
            return q + a + w + b + 1 + part;
        }
        if (b >= 1 && b <= 2 && (starts(r, q + a + w + b, "\"")  || starts(r, q + a + w + b, "''") ||
                       starts(r, q + a + w + b, "\xe2\x80\xb3"))) {
            value[2] = eu_value(r->t + q + a + w, b);
            put_count(r, value[1], "min");
            add(r, "wduration_and");
            put_count(r, value[2], "s");
            return q + a + w + b + (starts(r, q + a + w + b, "\"") ? 1 : starts(r, q + a + w + b, "''") ? 2 : 3);
        }
        /* un gol al 90', al 90'+3 */
        if (!b && !is_word(r, q + a + w) && r->l->options & EU_ORDINAL_SIGN && eu_cue_before(r->l, r->e, r->t, r->p, "minute")) {
            add(r, "o%um", value[1]);
            if (starts(r, q + a + w, "+") && run(r, q + a + w + 1)) {
                add(r, "wplus");
                add(r, "n%.*ss", (int)run(r, q + a + w + 1), r->t + q + a + w + 1);
                return q + a + w + 1 + run(r, q + a + w + 1);
            }
            return q + a + w;
        }
        /* en 58'' */
        if (!b && r->l->options & EU_ELIDES && w == 1 && starts(r, q + a, "''") && !is_word(r, q + a + 2)) {
            add(r, "n%uf", value[1]);
            add(r, "us.%d", value[1] == 1 ? 1 : 2);
            return q + a + 2;
        }
        if (!b && !is_word(r, q + a + w)) {
            put_count(r, value[1], "min");
            return q + a + w;
        }
        return 0;
    }
    /* 1h02'35" */
    if (r->l->options & EU_ELIDES && a && a <= 2 && starts(r, q + a, "h") && run(r, q + a + 1) == 2 && starts(r, q + a + 3, "'") && run(r, q + a + 4) == 2 &&
        (starts(r, q + a + 6, "\"") || starts(r, q + a + 6, "''") || !is_word(r, q + a + 6))) {
        for (k = 0; k < 3; ++k) {
            value[k] = eu_value(r->t + q + (k ? a + 3 * k - 2 : 0), k ? 2 : a);
            add(r, "n%u%c", value[k], EU_FEMININE);
            add(r, "u%s.%d", keys[k], value[k] < 2 ? 1 : 2);
        }
        return q + a + 6 + (starts(r, q + a + 6, "\"") ? 1 : starts(r, q + a + 6, "''") ? 2 : 0);
    }
    /* 19"19 sur 200 m */
    if (r->l->options & (EU_ORDINAL_SIGN | EU_ELIDES) && a && a <= 2 && starts(r, q + a, "\"") && run(r, q + a + 1) && run(r, q + a + 1) <= 3 && !is_word(r, q + a + 1 + run(r, q + a + 1))) {
        size_t part = run(r, q + a + 1);
        put_seconds(r, 0, eu_value(r->t + q, a), q + a + 1, part);
        return q + a + 1 + part;
    }
    /* un distacco di 3": seconds, not inches */
    if (r->l->options & EU_ORDINAL_SIGN && a && a <= 2 && starts(r, q + a, "\"") && eu_cue_before(r->l, r->e, r->t, q, "seconds")) {
        add(r, "n%.*sm", (int)a, r->t + q);
        add(r, "us.%d", eu_value(r->t + q, a) == 1 ? 1 : 2);
        return q + a + 1;
    }
    for (k = 0; k < 3; ++k) {
        size_t d = run(r, q), s, w;
        if (!d || d > 3)
            break;
        s = skip_space(r, q + d);
        for (; k < 3; ++k) {
            w = strlen(keys[k]);
            if (starts(r, s, keys[k]) && !is_word(r, s + w))
                break;
            if (k == 1 && starts(r, s, "m") && !is_word(r, s + 1) && count) {
                w = 1;
                break;
            }
            if (k == 2 && starts(r, s, "seg") && !is_word(r, s + 3)) {
                w = 3;
                break;
            }
        }
        if (k == 3)
            break;
        value[k] = eu_value(r->t + q, d);
        seen[k] = 1;
        if (first == 3)
            first = k;
        ++count;
        end = s + w;
        q = skip_space(r, end);
    }
    /* 10s35, 1min52s10: hundredths */
    if (r->l->options & EU_HOUR_LETTER && seen[2] && r->t[end - 1] == 's' && run(r, end) == 2 && !is_word(r, end + 2) &&
        eu_res(r->l, r->e, "eu_word", "hundredths")) {
        hundredths = eu_value(r->t + end, 2);
        end += 2;
        ++count;
    }
    if (count < 2)
        return 0;
    for (k = 0, a = 0; k < 3; ++k) {
        noun_t u;
        if (!seen[k] || !noun_row(r, "eu_unit", keys[k], 0, &u))
            continue;
        if (++a == count)
            add(r, "wduration_and");
        add(r, "n%u%c", value[k], value[k] == 1 ? eu_one_form(r->l, u.gender, u.one) : u.gender);
        add(r, "u%s.%d", keys[k], value[k] == 1 ? 1 : 2);
    }
    if (hundredths) {
        add(r, "wduration_and");
        add(r, "n%um", hundredths);
        add(r, "whundredths");
    }
    return end;
}

/* ---- numbers with something around them ---- */

/* Ranges of a language that says da … a …: 10-15 giorni da dieci a quindici giorni, but i dieci quindici
   giorni behind an article or a preposition; 12-23 agosto dal dodici al ventitré; 3-1 tre a uno. */
static size_t span_at(reader_t *r, const eu_number_t *a, const eu_number_t *b, int years) {
    unsigned x = eu_value(a->whole, strlen(a->whole)), y = eu_value(b->whole, strlen(b->whole)), month;
    size_t s = skip_space(r, b->end), z, end = b->end, tail;
    int bare = eu_cue_before(r->l, r->e, r->t, r->p, "bare_range"), from = eu_cue_before(r->l, r->e, r->t, r->p, "from_number"),
        many = eu_cue_before(r->l, r->e, r->t, r->p, "from_many"), score;
    program_t before;
    if (years) {
        if (bare || eu_cue_before(r->l, r->e, r->t, r->p, "school_year") || strlen(b->whole) == 2) {
            add(r, "n%ss", a->whole);
            add(r, "n%ss", b->whole);
            return end;
        }
        if (!eu_cue_before(r->l, r->e, r->t, r->p, "from_day"))
            put_article(r, "from_day", opens(x));
        add(r, "n%ss", a->whole);
        put_article(r, "to_day", opens(y));
        add(r, "n%ss", b->whole);
        return end;
    }
    if (!a->mark && !b->mark && s > b->end && x < y && eu_date_ok(x, 1) && eu_date_ok(y, 1) && month_word(r, s, &month)) {
        int first = eu_cue_before(r->l, r->e, r->t, r->p, "from_day");
        if (!bare && !first)
            put_article(r, "from_day", opens(x) && x != 1);
        add(r, x == 1 ? "o1m" : "n%us", x);
        if (!bare)
            put_article(r, "to_day", opens(y));
        add(r, "n%us", y);
        return end;
    }
    before = r->g;
    z = amount(r, b);
    r->g = before;
    score = !z && !a->mark && !b->mark && x < 200 && y < 200 && !(s > b->end && counted_noun(r, s)) && !bare && !from && !many &&
            !eu_cue_before(r->l, r->e, r->t, r->p, "label") && (x >= y || eu_cue_near(r->l, r->e, r->t, r->n, "score"));
    if (eu_cue_near(r->l, r->e, r->t, r->n, "score") && !z && !a->mark && !b->mark && x < 200 && y < 200 && !(s > b->end && counted_noun(r, s)))
        score = 1; /* sul 2-2, per 3-1 */
    /* sconti 10-30% dal dieci al trenta per cento */
    if (!score && !bare && !from && !many && !a->mark && !b->mark && x && starts(r, s, "%")) {
        put_article(r, "from_day", opens(x));
        put_number(r, a, EU_ALONE);
        put_article(r, "to_day", opens(y));
        if ((tail = amount(r, b)) != 0)
            return tail;
        put_number(r, b, EU_ALONE);
        return end;
    }
    /* 6-4 6-7 7-5 */
    if (!z && !a->mark && !b->mark && x < 100 && y < 100 && !(s > b->end && counted_noun(r, s))) {
        size_t p = r->p, n2;
        if (p >= 4 && r->t[p - 1] == ' ' && eu_digit(r->t[p - 2]) && r->t[p - 3] == '-' && eu_digit(r->t[p - 4]))
            score = 1;
        n2 = s > b->end ? run(r, s) : 0;
        if (n2 && n2 <= 2 && starts(r, s + n2, "-") && run(r, s + n2 + 1) && run(r, s + n2 + 1) <= 2)
            score = 1;
    }
    /* sul 5-4, sul 40-15 */
    if (eu_cue_before(r->l, r->e, r->t, r->p, "score_on") && !z && !a->mark && !b->mark && x <= 40 && y <= 40 && !(s > b->end && counted_noun(r, s)))
        score = 1;
    if (!score && !bare && !from && !many && !(!a->mark && !b->mark && y == x + 1 && y <= 12))
        add(r, "wfrom");
    put_number(r, a, EU_ALONE);
    if (score)
        add(r, "wscore_to");
    else if (many)
        put_article(r, "to_many", opens(y));
    else if (from || a->mark || b->mark || (!bare && y != x + 1) || (!bare && y > 12))
        add(r, "wto");
    tail = amount(r, b);
    if (tail)
        return tail;
    put_number(r, b, EU_ALONE);
    return end;
}
/* 10/15 giorni, 24/48 ore, 200/300 partecipanti: a slash between two amounts of a plural noun */
static size_t slash_span(reader_t *r) {
    eu_number_t a, b;
    char key[16], per[16];
    size_t z, s;
    unsigned x, y;
    if (!(r->l->options & EU_FROM_TO) || !eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.mark || a.zero_led || a.end >= r->n || r->t[a.end] != '/' ||
        !eu_count(r->l, r->e, r->t, r->n, a.end + 1, &b) || b.mark || b.zero_led || (b.end < r->n && r->t[b.end] == '/'))
        return 0;
    x = eu_value(a.whole, strlen(a.whole));
    y = eu_value(b.whole, strlen(b.whole));
    s = skip_space(r, b.end);
    if (x >= y || !((s > b.end && counted_noun(r, s)) ||
                    (y >= 10 && x >= 5 && unit_at(r, b.end, key, sizeof(key), per, sizeof(per)))))
        return 0;
    put_number(r, &a, EU_ALONE);
    if ((z = amount(r, &b)) != 0)
        return z;
    put_number(r, &b, EU_ALONE);
    return b.end;
}
/* 4-3-3, 3-5-2: the lines of a team */
static size_t triple_at(reader_t *r) {
    size_t q = r->p, k;
    if (!(r->l->options & EU_FROM_TO))
        return 0;
    for (k = 0; k < 5; ++k) {
        if (run(r, q) != 1 || r->t[q] == '0')
            return 0;
        add(r, "n%cs", r->t[q++]);
        if (q >= r->n || r->t[q] != '-')
            break;
        ++q;
    }
    return k >= 2 && k < 5 && !is_word(r, q) && !is_digit(r, q) ? q : 0;
}
/* 6-12 años, 28.000-32.000 €, 1939-1951, 3-1, entre 10-15 */
static size_t range_at(reader_t *r) {
    eu_number_t a, b;
    size_t q, d, s, end;
    char key[16], per[16], agreement;
    int between, years;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.zero_led || (!a.grouped && strlen(a.whole) > 4))
        return 0;
    q = a.end;
    /* 10 %-15 %, 20 €-30 €: the sign is said once, after the second number */
    {
        size_t z = skip_space(r, q);
        if (starts(r, z, "%"))
            ++z;
        else
            z = currency_at(r, q, key, sizeof(key));
        if (z > q && span(r, skip_space(r, z)) && is_digit(r, skip_space(r, skip_space(r, z) + span(r, skip_space(r, z)))))
            q = z;
    }
    if (eu_space(r->t, r->n, q) && span(r, skip_space(r, q)) &&
        eu_space(r->t, r->n, skip_space(r, q) + span(r, skip_space(r, q))))
        q = skip_space(r, q);
    if (!(d = span(r, q)))
        return 0;
    s = q > 0 && r->t[q - 1] == ' ' ? skip_space(r, q + d) : q + d;
    if (!eu_count(r->l, r->e, r->t, r->n, s, &b))
        return 0;
    /* la temporada 2007-08, nel campionato 1996-1997: a season is said as its two years, without the words of a range */
    if (!a.grouped && !a.mark && !b.grouped && !b.mark && strlen(a.whole) == 4 && a.whole[0] < '3' && eu_value(a.whole, 4) >= 1800 &&
        !is_word(r, b.end) && !(span(r, b.end) && is_digit(r, b.end + span(r, b.end))) && !(b.end < r->n && r->t[b.end] == '/')) {
        unsigned year = eu_value(a.whole, 4) + 1, size = (unsigned)strlen(b.whole), next = eu_value(b.whole, size);
        /* (1950-1951), tra 1950-1951: a time from one year to the other */
        int apart = (r->p && r->t[r->p - 1] == '(' && starts(r, b.end, ")")) || eu_cue_before(r->l, r->e, r->t, r->p, "between") ||
                    (r->l->options & EU_FROM_TO && eu_cue_before(r->l, r->e, r->t, r->p, "from_day"));
        if ((size == 4 && next == year && !apart) || (size == 2 && b.zero_led && next == year % 100)) {
            add(r, "n%ss", a.whole);
            add(r, "n%us", year);
            return b.end;
        }
    }
    if (b.zero_led || (!b.grouped && strlen(b.whole) > 4))
        return 0;
    end = b.end;
    if (is_word(r, end) && !unit_at(r, end, key, sizeof(key), per, sizeof(per)))
        return 0;
    if (span(r, end) && is_digit(r, end + span(r, end)))
        return 0;
    between = eu_cue_before(r->l, r->e, r->t, r->p, "between");
    /* Boeing 737-800 */
    if (eu_cue_before(r->l, r->e, r->t, r->p, "model") && !a.mark && !b.mark) {
        add(r, "n%ss", a.whole);
        add(r, "n%ss", b.whole);
        return end;
    }
    /* 17 mars 1846 – 11 juillet 1903: au before a day */
    {
        unsigned month;
        if (r->l->options & EU_ELIDES && !between && !a.mark && !a.grouped && strlen(a.whole) == 4 && !b.mark && strlen(b.whole) <= 2 && month_word(r, skip_space(r, b.end), &month)) {
            add(r, "n%ss", a.whole);
            add(r, "tau");
            add(r, eu_value(b.whole, strlen(b.whole)) == 1 ? "o1m" : "n%ss", b.whole);
            return b.end;
        }
    }
    years = !a.grouped && !b.grouped && !a.mark && strlen(a.whole) == 4 &&
            (strlen(b.whole) == 4 || strlen(b.whole) == 2) && eu_value(a.whole, 4) >= 1000 &&
            eu_value(a.whole, 4) <= 2100;
    if (r->l->options & EU_FROM_TO && !between && (s = span_at(r, &a, &b, years)) != 0)
        return s;
    if (years) {
        add(r, "n%ss", a.whole);
        if (!eu_cue_before(r->l, r->e, r->t, r->p, "school_year"))
            add(r, between ? "wand" : "wto");
        add(r, "n%ss", b.whole);
        return end;
    }
    {
        /* the second number and what follows it, then the first one before them */
        program_t before = r->g, tail;
        size_t z;
        unsigned x = eu_value(a.whole, strlen(a.whole)), y = eu_value(b.whole, strlen(b.whole));
        noun_t u;
        z = amount(r, &b);
        if (z) {
            end = z;
            agreement = unit_at(r, b.end, key, sizeof(key), per, sizeof(per)) && noun_row(r, "eu_unit", key, 0, &u)
                            ? u.gender
                            : EU_ALONE;
        } else {
            agreement = eu_agreement(r->l, r->e, r->t, r->n, b.end);
            put_number(r, &b, b.mark ? EU_ALONE : agreement);
        }
        tail = r->g;
        r->g = before;
        put_number(r, &a, !a.mark && agreement == EU_FEMININE ? EU_FEMININE : EU_ALONE);
        /* 2-3 cucharadas dos o tres; apartados 4-7 and a score do not */
        if (between)
            add(r, "wand");
        else if (!a.mark && !b.mark && y == x + 1 && y <= 12 && (z || agreement != EU_ALONE) &&
                 !eu_cue_before(r->l, r->e, r->t, r->p, "label") && !eu_cue_before(r->l, r->e, r->t, r->p, "from"))
            add(r, y == 8 || y == 11 ? "wor_o" : "wor");
        else
            add(r, "wto");
        if (tail.n - before.n + r->g.n + 1 >= sizeof(r->g.v) || tail.bad)
            return 0;
        memcpy(r->g.v + r->g.n, tail.v + before.n, tail.n - before.n + 1);
        r->g.n += tail.n - before.n;
    }
    return end;
}
/* 9 a 14 h: the hours of a day written with one mark */
static size_t hours_range(reader_t *r) {
    size_t a = run(r, r->p), s, w, b, z;
    char word[8];
    unsigned x, y;
    if (a < 1 || a > 2 || !(s = eu_space(r->t, r->n, r->p + a)))
        return 0;
    s += r->p + a;
    w = eu_word(r->t, r->n, s, word, sizeof(word));
    if (w == s || !eu_cue_word(r->l, r->e, word, "to") || !eu_space(r->t, r->n, w))
        return 0;
    b = skip_space(r, w);
    if (run(r, b) < 1 || run(r, b) > 2 || !(z = hour_mark(r, b + run(r, b))))
        return 0;
    x = eu_value(r->t + r->p, a);
    y = eu_value(r->t + b, run(r, b));
    if (x > 24 || y > 24)
        return 0;
    add(r, "k%u:00:-", x);
    if (eu_res(r->l, r->e, "eu_word", "clock_to") && r->t[s] != 'a') /* das 9 às 18h; de 9 a 18h */
        add(r, y == 1 ? "wclock_to_one" : "wclock_to");
    else
        add(r, "wto");
    add(r, "k%u:00:h", y);
    return z;
}
static size_t vulgar(const reader_t *r, size_t q, unsigned *over, unsigned *under) {
    static const struct { const char *s; unsigned a, b; } forms[] = {
        {"\xc2\xbd", 1, 2}, {"\xc2\xbc", 1, 4}, {"\xc2\xbe", 3, 4}, {"\xe2\x85\x93", 1, 3}, {"\xe2\x85\x94", 2, 3},
        {"\xe2\x85\x95", 1, 5}, {"\xe2\x85\x9b", 1, 8}, {"\xe2\x85\x9c", 3, 8}, {"\xe2\x85\x9d", 5, 8}, {"\xe2\x85\x9e", 7, 8}};
    size_t i;
    for (i = 0; i < sizeof(forms) / sizeof(*forms); ++i)
        if (starts(r, q, forms[i].s)) {
            *over = forms[i].a;
            *under = forms[i].b;
            return q + strlen(forms[i].s);
        }
    return 0;
}
static size_t plain_fraction(const reader_t *r, size_t q, unsigned *over, unsigned *under) {
    size_t a = run(r, q), b;
    if (!a || a > 3 || r->t[q] == '0' || q + a >= r->n || r->t[q + a] != '/')
        return vulgar(r, q, over, under);
    b = run(r, q + a + 1);
    if (!b || b > 4 || r->t[q + a + 1] == '0' || is_word(r, q + a + 1 + b) ||
        (q + a + 1 + b < r->n && r->t[q + a + 1 + b] == '/'))
        return 0;
    *over = eu_value(r->t + q, a);
    *under = eu_value(r->t + q + a + 1, b);
    return *under >= 2 ? q + a + 1 + b : 0;
}
/* 3/4 de taza, 1/2 kg medio kilo, 1 ½ l un litro y medio, 3/4" */
static size_t fraction_at(reader_t *r) {
    unsigned over, under, x2, y2;
    size_t q = plain_fraction(r, r->p, &over, &under), a, z;
    char key[16], per[16], w[32], g;
    noun_t u;
    if (q) {
        size_t s = skip_space(r, q);
        int half = over == 1 && under == 2;
        if (over >= under && under > 1 && r->t[r->p + run(r, r->p)] == '/' && over > 20)
            return 0;
        if (r->l->options & EU_FRANCE_NUMBERS && !(r->p >= 2 && r->t[r->p - 1] == ' ' && eu_digit(r->t[r->p - 2])) && (z = share_france(r, q, over, under)) != 0)
            return z;
        /* voto 8 e 1/2 */
        eu_word(r->t, r->n, s, w, sizeof(w));
        if (half && r->l->options & EU_SOUND_ARTICLES && (s == q || !is_word(r, s) || eu_cue_word(r->l, r->e, w, "no_noun")) && r->p >= 4 && !memcmp(r->t + r->p - 3, " e ", 3)) {
            size_t b = r->p - 3;
            int digit = eu_digit(r->t[b - 1]);
            w[0] = 0;
            if (digit || eu_word_before(r->t, b, w, sizeof(w)) < b) {
                g = digit ? EU_MASCULINE : eu_gender(r->l, r->e, w);
                add(r, "q1/2%cu", g == EU_FEMININE || (!digit && g != EU_MASCULINE && w[0] && w[strlen(w) - 1] == 'e') ? 'f' : 'm');
                return q;
            }
        }
        if ((z = unit_at(r, q, key, sizeof(key), per, sizeof(per))) != 0 && noun_row(r, "eu_unit", key, 0, &u)) {
            add(r, "q%u/%u%c%c", over, under, u.gender, 'u');
            if (!half && r->l->options & EU_ELIDES)
                put_of(r, u.one); /* trois quarts d'heure */
            else if (!half)
                add(r, r->l->options & EU_SOUND_ARTICLES && eu_one_form(r->l, u.gender, u.one) == 'v' ? "wof_v" : "wof");
            add(r, "u%s.1", key);
            return z;
        }
        a = eu_word(r->t, r->n, s, w, sizeof(w));
        if (a > s && s > q && under > 2 && eu_cue_word(r->l, r->e, w, "part")) {
            /* 5/8 partes cinco octavas partes */
            add(r, "q%u/%ufp", over, under);
            return q;
        }
        g = a > s && s > q && !eu_cue_word(r->l, r->e, w, "no_noun") ? eu_gender(r->l, r->e, w) : 0;
        add(r, "q%u/%u%c%c", over, under, g ? g : EU_MASCULINE,
            g ? 'u' : a > s && s > q && eu_cue_word(r->l, r->e, w, "of") ? 'o' : '-');
        /* 3/4 xícara: três quartos de xícara */
        if (g && !half && eu_cue_word(r->l, r->e, w, "measure")) {
            put_of(r, w);
            if (eu_elides(r->l, r->e, w)) {
                add(r, "t%.*s", (int)(a - s), r->t + s);
                return a;
            }
        }
        return q;
    }
    /* 2 h 1/2 deux heures et demie */
    a = run(r, r->p);
    if (r->l->options & EU_ELIDES && a && a <= 2 && starts(r, (z = skip_space(r, r->p + a)), "h ") && (q = plain_fraction(r, skip_space(r, z + 1), &x2, &y2)) != 0 && x2 == 1 && y2 == 2 && !is_word(r, q)) {
        add(r, "n%.*sf", (int)a, r->t + r->p);
        add(r, "uh.%d", eu_value(r->t + r->p, a) < 2 ? 1 : 2);
        add(r, "wand");
        add(r, "q1/2fu");
        return q;
    }
    /* a whole number and a fraction */
    if (!a || a > 3 || (q = r->p + a) >= r->n)
        return 0;
    z = plain_fraction(r, skip_space(r, q), &x2, &y2);
    if (!z || x2 >= y2)
        return 0;
    {
        eu_number_t whole;
        size_t end;
        memset(&whole, 0, sizeof(whole));
        snprintf(whole.whole, sizeof(whole.whole), "%.*s", (int)a, r->t + r->p);
        if ((end = unit_at(r, z, key, sizeof(key), per, sizeof(per))) != 0 && noun_row(r, "eu_unit", key, 0, &u)) {
            put_unit(r, &whole, key, "");
            add(r, "wand");
            add(r, "q%u/%u%cu", x2, y2, u.gender);
            return end;
        }
        a = eu_word(r->t, r->n, skip_space(r, z), w, sizeof(w));
        g = a > z && !eu_cue_word(r->l, r->e, w, "no_noun") ? eu_gender(r->l, r->e, w) : 0;
        add(r, "n%s%c", whole.whole, g ? (is_one(&whole) ? eu_one_form(r->l, g, w) : g) : EU_ALONE);
        if (g) {
            /* 2 ½ horas dos horas y media */
            add(r, "t%s", w);
            add(r, "wand");
            add(r, "q%u/%u%cu", x2, y2, g);
            return a;
        }
        add(r, "wand");
        add(r, "q%u/%u%cu", x2, y2, EU_MASCULINE);
        return z;
    }
}
/* 24/7, 120/80, 9/10 as a mark, 3,5/5, 39/2015: two numbers a slash keeps apart */
static size_t slash_at(reader_t *r) {
    eu_number_t a, b;
    unsigned x, y;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.end >= r->n || r->t[a.end] != '/' || !eu_count(r->l, r->e, r->t, r->n, a.end + 1, &b) ||
        b.mark || is_word(r, b.end) || (b.end < r->n && r->t[b.end] == '/'))
        return 0;
    x = eu_value(a.whole, strlen(a.whole));
    y = eu_value(b.whole, strlen(b.whole));
    /* temporada 23/24, curso 2024/25 */
    if (!a.mark && eu_cue_before(r->l, r->e, r->t, r->p, "school_year")) {
        add(r, "n%ss", a.whole);
        add(r, "n%ss", b.whole);
        return b.end;
    }
    /* Lei 8.078/1990, Lei 9.099/95 */
    if (!a.mark && eu_cue_before(r->l, r->e, r->t, r->p, "law") && !b.grouped && (strlen(b.whole) == 4 || strlen(b.whole) == 2)) {
        add(r, "n%ss", a.whole);
        add(r, "wlaw_year");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    /* ore 8/12 */
    if (r->l->options & EU_SOUND_ARTICLES && !a.mark && x < y && y <= 24 && eu_cue_before(r->l, r->e, r->t, r->p, "clock_word")) {
        add(r, "n%ss", a.whole);
        add(r, "n%ss", b.whole);
        return b.end;
    }
    /* 110/110 e lode */
    if (r->l->options & EU_SOUND_ARTICLES && !a.mark && x == y && x > 31) {
        add(r, "n%ss", a.whole);
        add(r, "wover");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    /* pressão de 120/80 */
    if (!a.mark && x > y && eu_cue_near(r->l, r->e, r->t, r->n, "pressure")) {
        add(r, "n%ss", a.whole);
        add(r, "wby");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    if (!a.mark && strlen(b.whole) == 4 && !b.grouped && y >= 1900 && y <= 2100) {
        /* Ley 39/2015, Real Decreto 1720/2007 */
        add(r, "n%ss", a.whole);
        add(r, "wslash");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    /* un 1/4 de kilo: the article is written already */
    if (!a.mark && x == 1 && y > 3 && y <= 10 && !(r->l->options & EU_FRANCE_NUMBERS) && eu_cue_before(r->l, r->e, r->t, r->p, "article")) {
        add(r, "o%um", y);
        return b.end;
    }
    if (a.mark || eu_cue_before(r->l, r->e, r->t, r->p, "mark") ||
        ((y == 5 || y == 10) && eu_cue_before(r->l, r->e, r->t, r->p, "article"))) {
        put_number(r, &a, EU_ALONE);
        add(r, "wover");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    if (x < y)
        return 0;
    if (eu_date_ok(x, y) && x > y && !(x == 24 && y == 7)) {
        put_date(r, x, y, 0, 0);
        return b.end;
    }
    add(r, "n%ss", a.whole);
    if (!(x == 24 && y == 7) && x < 60)
        add(r, "wover");
    add(r, "n%ss", b.whole);
    return b.end;
}
/* IBAN ES91 2100 0418 …, Ref. 45-889/B: after its word a code is read part by part */
static int sayable(const char *w, size_t n, int strict);
/* Capitals said as a word: a row of eu_acronym, or their syllables */
static int word_letters(const reader_t *r, size_t q, size_t n) {
    char low[24];
    const char *v;
    size_t i;
    if (n >= sizeof(low))
        return 0;
    for (i = 0; i < n; ++i)
        low[i] = (char)(r->t[q + i] | 0x20);
    low[n] = 0;
    v = eu_res(r->l, r->e, "eu_acronym", low);
    return v ? !strcmp(v, "word") : sayable(low, n, 1);
}
static size_t labelled_code(reader_t *r) {
    size_t q = r->p, z, digits = 0, marks = 0, groups = 0, letters = 0;
    /* direttiva 2006/123/CE */
    if (r->l->options & EU_LATER && (z = run(r, q)) != 0 && (z == 4 || z == 2) && starts(r, q + z, "/") && run(r, q + z + 1) &&
        run(r, q + z + 1) <= 4) {
        size_t second = q + z + 1, stop = second + run(r, second), last = stop + 1;
        while (last < r->n && r->t[last] >= 'A' && r->t[last] <= 'Z')
            ++last;
        if (starts(r, stop, "/") && last > stop + 1 && last - stop <= 5 && !is_word(r, last)) {
            add(r, "n%.*ss", (int)z, r->t + q);
            add(r, "n%.*ss", (int)(stop - second), r->t + second);
            add(r, "l%.*s", (int)(last - stop - 1), r->t + stop + 1);
            return last;
        }
    }
    if (!eu_cue_before(r->l, r->e, r->t, r->p, "code") && !eu_cue_before(r->l, r->e, r->t, r->p, "account"))
        return 0;
    /* código de verificación 904 617, 4821 0937: groups of one size, and nothing counted behind them */
    if ((z = run(r, q)) >= 2 && z <= 4) {
        size_t w = z, many = 1, at = q + z, k;
        char key[16], per[16];
        while (eu_space(r->t, r->n, at) && run(r, at + eu_space(r->t, r->n, at)) == w)
            at += eu_space(r->t, r->n, at) + w, ++many;
        if (many > 1 && many * w >= 5 && !is_word(r, at) && !is_digit(r, skip_space(r, at)) && !(at + 1 < r->n && strchr(".,:/-", r->t[at]) && is_digit(r, at + 1)) &&
            !counted(r, at) && !counted_noun(r, skip_space(r, at)) && !currency_at(r, at, key, sizeof(key)) && !unit_at(r, at, key, sizeof(key), per, sizeof(per)) && !starts(r, skip_space(r, at), "%")) {
            for (k = 0; k < many; ++k) {
                add(r, "d%.*s", (int)w, r->t + q);
                q += w + eu_space(r->t, r->n, q + w);
            }
            return at;
        }
    }
    for (z = q; z < r->n; ++z) {
        char c = r->t[z];
        if (eu_digit(c))
            ++digits;
        else if ((c == '-' || c == '/' || c == '.') && z > q && z + 1 < r->n &&
                 (eu_digit(r->t[z + 1]) || (r->t[z + 1] >= 'A' && r->t[z + 1] <= 'Z')))
            ++marks;
        else if (c == ' ' && z > q && run(r, z + 1) >= 2 && eu_cue_before(r->l, r->e, r->t, r->p, "account"))
            ++groups;
        else if (c == ' ' && z > q + 3 && r->l->options & EU_SOUND_ARTICLES && z + 3 < r->n && r->t[z + 1] >= 'A' && r->t[z + 1] <= 'Z' &&
                 run(r, z + 2) >= 3 && eu_cue_before(r->l, r->e, r->t, r->p, "account"))
            ++groups; /* IT60 X054 2811 */
        else if (c >= 'A' && c <= 'Z')
            ++letters;
        else
            break;
    }
    if (is_word(r, z) || !digits || (!marks && !groups && digits < 4 && !(letters && digits + letters > 2)))
        return 0;
    /* a code that is one number of up to three digits is read as a number by the plain reader */
    while (q < z) {
        size_t w = run(r, q);
        if (w) {
            if (r->l->options & EU_FRANCE_NUMBERS)
                code_piece(r, q, w);
            else
                add(r, "d%.*s", (int)w, r->t + q);
            q += w;
            continue;
        }
        if (r->t[q] == '/')
            add(r, "wslash");
        else if (r->t[q] == '.')
            add(r, "wdot");
        else if (eu_alpha(r->t[q])) {
            for (w = 1; q + w < z && eu_alpha(r->t[q + w]); ++w)
                ;
            /* codice CIAO5, ESTATE20 */
            if (r->l->options & EU_LATER && q == r->p && w >= 4 && word_letters(r, q, w) && z - q - w == run(r, q + w) && z - q - w <= 4) {
                add(r, "t%.*s", (int)w, r->t + q);
                add(r, r->t[q + w] == '0' ? "d%.*s" : "n%.*ss", (int)(z - q - w), r->t + q + w);
                return z;
            }
            add(r, "l%.*s", (int)w, r->t + q);
            q += w;
            continue;
        }
        ++q;
    }
    return z;
}
/* 3.er piso, 2.ª, 1º, 25.º aniversario, 5.º B */
/* tra -2° e 4°: a signed degree or °C stands before */
static int cold_before(const reader_t *r) {
    size_t i;
    for (i = 1; i + 2 < r->p; ++i)
        if (r->t[i] == (char)0xc2 && r->t[i + 1] == (char)0xb0) {
            size_t b = i;
            while (b && eu_digit(r->t[b - 1]))
                --b;
            if (r->t[i + 2] == 'C' || (b < i && b && (r->t[b - 1] == '-' || r->t[b - 1] == '+') && (b < 2 || r->t[b - 2] == ' ')))
                return 1;
        }
    return 0;
}
static size_t ordinal_at(reader_t *r) {
    size_t a = run(r, r->p), q = r->p + a, w, s, end;
    char key[12], word[40], agreement;
    const char *v;
    unsigned value = eu_value(r->t + r->p, a);
    /* du 1 er juillet: the mark set apart */
    if (r->l->options & EU_FRANCE_NUMBERS && a == 1 && value == 1 && starts(r, q, " er") && !is_word(r, q + 3) && !is_digit(r, q + 3)) {
        add(r, "o1m");
        return q + 3;
    }
    /* il 1.000° cliente */
    if (r->l->options & EU_ORDINAL_SIGN && a && a <= 3 && starts(r, q, ".") && run(r, q + 1) == 3 && r->t[r->p] != '0') {
        value = value * 1000 + eu_value(r->t + q + 1, 3);
        q += 4;
    }
    if (!a || a > 4 || !value || r->t[r->p] == '0' || !(w = key_at(r, "eu_ordinal_mark", q, 6, key, sizeof(key))))
        return 0;
    if (is_digit(r, q + w))
        return 0;
    /* 1º/10/1988, 1.º/12 */
    if (value == 1 && r->l->options && q + w < r->n && r->t[q + w] == '/') {
        size_t m = q + w + 1, b = run(r, m), y = m + b;
        unsigned month = b == 1 || b == 2 ? eu_value(r->t + m, b) : 0;
        if (month_ok(month) && !is_word(r, y)) {
            add(r, "o1m");
            add(r, "wdate_of");
            add(r, "m%u", month);
            if (y < r->n && r->t[y] == '/' && (run(r, y + 1) == 4 || run(r, y + 1) == 2)) {
                add(r, "wdate_of");
                add(r, "n%us", full_year(r->t + y + 1, run(r, y + 1)));
                return y + 1 + run(r, y + 1);
            }
            return y;
        }
    }
    v = eu_res(r->l, r->e, "eu_ordinal_mark", key);
    agreement = *v;
    if (r->l->options & EU_FRANCE_NUMBERS) {
        /* 2de seconde, but 5d is no ordinal; 1e édition première */
        if ((agreement == 'n' || agreement == 'N') && value != 2)
            return 0;
        if (value == 1 && agreement == 'm') {
            s = skip_space(r, q + w);
            if (strcmp(key, "er") && eu_word(r->t, r->n, s, word, sizeof(word)) > s && eu_gender(r->l, r->e, word) == EU_FEMININE)
                agreement = 'f';
        }
    }
    {
        /* 38ºC, 38 °F: the ordinal sign written for degrees */
        char unit[16], per[16];
        if ((unsigned char)key[0] == 0xc2 && unit_at(r, q, unit, sizeof(unit), per, sizeof(per)) && strcmp(unit, key) &&
            strcmp(unit, "\xc2\xb0"))
            return 0;
    }
    s = skip_space(r, q + w);
    end = eu_word(r->t, r->n, s, word, sizeof(word));
    if (!strcmp(key, "\xc2\xb0") || !strcmp(key, "\xc2\xba")) {
        int noun = end > s && s > q + w && !eu_cue_word(r->l, r->e, word, "no_noun") && eu_gender(r->l, r->e, word) == EU_MASCULINE;
        /* al 26° posto, è 23° al mondo; a 180° for ten minutes, 38° all'ombra */
        if (r->l->options & EU_ORDINAL_SIGN) {
            int article = eu_cue_before(r->l, r->e, r->t, r->p, "ordinal_article");
            if (!noun && !(article && value != 90 && value != 180 && value != 360) &&
                (eu_cue_near(r->l, r->e, r->t, r->n, "degree") || eu_cue_before(r->l, r->e, r->t, r->p, "degree_before") || cold_before(r) || value == 90 || value == 180 || value == 360 || value == 270) &&
                !eu_upper(r->t, r->n, s)) {
                eu_number_t d;
                memset(&d, 0, sizeof(d));
                snprintf(d.whole, sizeof(d.whole), "%u", value);
                put_unit(r, &d, "\xc2\xb0", "");
                return q + w;
            }
        } else if (key[1] == '\xb0' && value <= 150 && value % 45 && !eu_cue_near(r->l, r->e, r->t, r->n, "degree") &&
                   ((((r->p && r->t[r->p - 1] == '(') || eu_cue_before(r->l, r->e, r->t, r->p, "degree_article")) && end > s + 2 && s > q + w &&
                     !eu_upper(r->t, r->n, s) && !eu_cue_word(r->l, r->e, word, "no_noun") && !eu_cue_word(r->l, r->e, word, "degree_noun") && word[strlen(word) - 1] != 's' && eu_gender(r->l, r->e, word)) ||
                    eu_cue_before(r->l, r->e, r->t, r->p, "place_before"))) {
            /* a 26° escolha, la 73° sesión, puesto 10°: the degree sign written for the ordinal one */
            if (end > s + 2 && !eu_cue_word(r->l, r->e, word, "no_noun") && eu_gender(r->l, r->e, word) == EU_FEMININE)
                agreement = 'f';
        } else
        /* 38º a la sombra: a temperature or an angle */
        if (!noun && (key[1] == '\xb0' || value > 12) && !eu_upper(r->t, r->n, s) &&
            (key[1] == '\xb0' || eu_cue_near(r->l, r->e, r->t, r->n, "degree"))) {
            eu_number_t d;
            memset(&d, 0, sizeof(d));
            snprintf(d.whole, sizeof(d.whole), "%u", value);
            put_unit(r, &d, "\xc2\xb0", "");
            return q + w;
        }
    }
    if (agreement == 'm' && end > s && s > q + w && end - s > 1 && !(end < r->n && r->t[end] == '.' && end + 1 < r->n) &&
        !eu_cue_word(r->l, r->e, word, "no_noun") && eu_gender(r->l, r->e, word) != EU_FEMININE)
        agreement = 'M';
    /* el 3.er y 4.º puesto keeps the short form the writer chose */
    if (!strcmp(key, "i") && value != 1)
        return 0;
    add(r, "o%u%c", value, agreement);
    if (end == s + 1 && s > q + w && eu_upper(r->t, r->n, s) && eu_alpha(r->t[s])) {
        add(r, "l%c", r->t[s] | 0x20);
        return end;
    }
    return q + w;
}
/* 12 500 000 habitantes, 210 555 014 m²: what follows is counted */
static int counted(const reader_t *r, size_t q) {
    char key[16], per[16], w[40];
    size_t s = skip_space(r, q), e;
    if (unit_at(r, q, key, sizeof(key), per, sizeof(per)) || starts(r, s, "%"))
        return 1;
    e = eu_word(r->t, r->n, s, w, sizeof(w));
    return e > s && s > q && (eu_cue_word(r->l, r->e, w, "of") ||
                              (e - s > 3 && w[strlen(w) - 1] == 's' && !eu_cue_word(r->l, r->e, w, "no_noun") && eu_gender(r->l, r->e, w)));
}
/* (11) 3555-0142, (21) 9 9555-0187, +55 31 3555-0110, 11 99555-0187, 3555-0198, 0800 555 0123, 193 */
static size_t phone_brazil(reader_t *r) {
    size_t q = r->p, a, b, s, end;
    int cue, area = 0, country = 0, nine = 0;
    if (!(r->l->options & EU_BRAZIL_NUMBERS))
        return 0;
    cue = eu_cue_before(r->l, r->e, r->t, q, "phone");
    if (starts(r, q, "+55")) {
        country = 1;
        q = skip_space(r, q + 3);
        add(r, "wplus");
        add(r, "n55s");
    } else if (r->t[q] != '(' && !is_digit(r, q))
        return 0;
    /* 0800 555 0123 */
    if (!country && run(r, q) == 4 && r->t[q] == '0' && strchr("3589", r->t[q + 1]) && starts(r, q + 2, "00")) {
        size_t total = 0, groups = 0;
        add(r, "n0s");
        add(r, "n%c00s", r->t[q + 1]);
        for (end = q + 4;;) {
            s = eu_space(r->t, r->n, end) ? skip_space(r, end) : end + (end < r->n && (r->t[end] == '-' || r->t[end] == '.'));
            if (s == end || !(a = run(r, s)))
                break;
            add(r, "p%.*s", (int)a, r->t + s);
            total += a;
            ++groups;
            end = s + a;
        }
        return groups && total >= 6 && total <= 8 && !is_word(r, end) ? end : 0;
    }
    /* 190, 193 after a word for calling */
    if (!country && run(r, q) == 3 && r->t[q] == '1' && !is_word(r, q + 3) && eu_cue_before(r->l, r->e, r->t, q, "dial") &&
        !(q + 4 < r->n && strchr(".,-/ ", r->t[q + 3]) && is_digit(r, q + 4)) && !counted(r, q + 3)) {
        add(r, "p%.3s", r->t + q);
        return q + 3;
    }
    if (q < r->n && r->t[q] == '(') {
        size_t zero = q + 1 < r->n && r->t[q + 1] == '0';
        a = run(r, q + 1);
        if (starts(r, q + 1, "0xx")) {
            q += 3;
            a = run(r, q + 1);
            zero = 0;
        }
        if (a != 2 + zero || q + 1 + a >= r->n || r->t[q + 1 + a] != ')')
            return 0;
        add(r, zero ? "d%.*s" : "n%.*ss", (int)a, r->t + q + 1);
        q = skip_space(r, q + a + 2);
        area = 1;
    } else if (run(r, q) == 2 && r->t[q] != '0' && (eu_space(r->t, r->n, q + 2) || (q + 2 < r->n && r->t[q + 2] == '-' && (cue || country))) &&
               (run(r, skip_space(r, q + 2) + (r->t[q + 2] == '-')) >= 4 || (cue && run(r, skip_space(r, q + 2)) == 1))) {
        add(r, "n%.2ss", r->t + q);
        q = skip_space(r, q + 2) + (r->t[q + 2] == '-');
        area = 2;
    } else if (country)
        return 0;
    /* 9 9555-0187 */
    if (area && run(r, q) == 1 && r->t[q] == '9' && eu_space(r->t, r->n, q + 1) && run(r, skip_space(r, q + 1)) == 4) {
        add(r, "p9");
        q = skip_space(r, q + 1);
        nine = 1;
    }
    a = run(r, q);
    if (a == 8 || a == 9 || (a == 11 && !area && cue)) {
        /* (11) 35550142, 11995550187 */
        if (!(area == 1 || country || cue) || is_word(r, q + a))
            return 0;
        if (a == 11) {
            add(r, "n%.2ss", r->t + q);
            q += 2;
            a = 9;
        }
        add(r, "p%.*s", (int)a, r->t + q);
        return q + a;
    }
    if (a != 4 && (a != 5 || nine))
        return 0;
    s = q + a;
    if (s >= r->n)
        return 0;
    b = r->t[s] == '-' || r->t[s] == '.' ? 1 : eu_space(r->t, r->n, s);
    if (!b || run(r, s + b) != 4)
        return 0;
    end = s + b + 4;
    if (is_word(r, end) || (end + 1 < r->n && strchr("-/.", r->t[end]) && is_digit(r, end + 1)))
        return 0;
    if (area != 1 && !country && !cue) {
        /* 3555-0198 but 2023-2025 and 2500-3000 metros */
        unsigned x = eu_value(r->t + q, a), y = eu_value(r->t + s + b, 4);
        if (r->t[s] != '-' || counted(r, end))
            return 0;
        if (a == 4 && !area && (r->t[q] < '2' || r->t[q] > '5' || x <= 2100 || (r->t[s + 1] != '0' && y > x)))
            return 0;
    }
    add(r, "p%.*s", (int)a, r->t + q);
    add(r, "p%.4s", r->t + s + b);
    return end;
}
/* Codes told by their shape: CEP 01310-100, CPF 123.456.789-09, CNPJ 12.345.678/0001-90, 4050-313 Porto,
   789-0042; the plates 45-TX-08, ABC-1234 */
static size_t written_code(reader_t *r) {
    size_t q = r->p, z, part[6], at[6], count = 0, digits = 0, letters = 0, i;
    char marks[7] = "";
    if (!(r->l->options & (EU_BRAZIL_NUMBERS | EU_PORTUGAL_NUMBERS)) ||
        (q && (eu_letter_before(r->t, q) || eu_digit(r->t[q - 1]) || strchr("-/.,", r->t[q - 1]))))
        return 0;
    for (z = q; count < 6;) {
        size_t w = run(r, z);
        at[count] = z;
        if (w)
            digits += w;
        else {
            while (z + w < r->n && r->t[z + w] >= 'A' && r->t[z + w] <= 'Z')
                ++w;
            if (!w)
                break;
            letters += w;
        }
        part[count++] = w;
        z += w;
        if (z + 1 < r->n && count < 6 && (r->t[z] == '-' || r->t[z] == '.' || r->t[z] == '/') &&
            (is_digit(r, z + 1) || (r->t[z + 1] >= 'A' && r->t[z + 1] <= 'Z')))
            marks[count - 1] = r->t[z++], marks[count] = 0;
        else
            break;
    }
    if (count < 2 || strlen(marks) != count - 1 || is_word(r, z))
        return 0;
    /* 45-TX-08, AA-12-BB */
    if (count == 3 && !strcmp(marks, "--") && part[0] == 2 && part[1] == 2 && part[2] == 2 && letters && digits) {
        for (i = 0; i < 3; ++i)
            if (!is_digit(r, at[i]))
                add(r, "l%.2s", r->t + at[i]);
            else
                add(r, r->t[at[i]] == '0' ? "d%.2s" : "n%.2ss", r->t + at[i]);
        return z;
    }
    if (letters)
        return 0;
    /* 4050-313: the four digits of the town as a number */
    if (r->l->options & EU_PORTUGAL_NUMBERS && count == 2 && !strcmp(marks, "-") && part[0] == 4 && part[1] == 3 &&
        r->t[q] != '0' && !counted(r, z)) {
        add(r, "n%.4ss", r->t + q);
        add(r, "whyphen");
        add(r, "d%.3s", r->t + at[1]);
        return z;
    }
    if (!((count == 2 && part[0] == 5 && part[1] == 3 && !strcmp(marks, "-")) ||
          (count == 3 && part[0] == 2 && part[1] == 3 && part[2] == 3 && !strcmp(marks, ".-")) ||
          (count == 4 && !strcmp(marks, "..-") && part[1] == 3 && part[2] == 3 && part[3] <= 2) ||
          (count == 5 && !strcmp(marks, "../-") && part[3] == 4 && part[4] == 2) ||
          /* the number of a lawsuit, and an account with its check digit */
          (count == 6 && !strcmp(marks, "-....") && part[1] == 2 && part[2] == 4 && part[5] == 4) ||
          (count == 2 && *marks == '-' && part[0] >= 5 && part[1] == 1) ||
          (count == 2 && *marks == '-' && part[0] >= 3 && part[1] >= 3 && r->t[at[1]] == '0')))
        return 0;
    for (i = 0; i < count; ++i) {
        if (i && marks[i - 1] == '/')
            add(r, "wslash");
        add(r, "d%.*s", (int)part[i], r->t + at[i]);
    }
    return z;
}
/* 5ª-feira, 2.ª feiras, 2ª a 6ª, às 3ªs */
static size_t ordinal_digit(const reader_t *r, size_t q, int *plural_mark) {
    char key[12];
    const char *v;
    size_t w;
    if (run(r, q) != 1 || r->t[q] < '2' || r->t[q] > '6' || !(w = key_at(r, "eu_ordinal_mark", q + 1, 6, key, sizeof(key))) ||
        !(v = eu_res(r->l, r->e, "eu_ordinal_mark", key)) || (*v != 'f' && *v != 'q'))
        return 0;
    *plural_mark = *v == 'q';
    return q + 1 + w;
}
/* sáb, sábado */
static int weekday_word(const reader_t *r, const char *w) {
    return eu_res(r->l, r->e, "eu_weekday_abbr", w) != NULL || eu_cue_word(r->l, r->e, w, "weekday");
}
static size_t weekday_ordinal(reader_t *r) {
    char key[8], w[16];
    const char *day;
    int many, other;
    size_t z, s, e;
    if (!(r->l->options & EU_WEEKDAY_ORDINAL) || !(z = ordinal_digit(r, r->p, &many)))
        return 0;
    snprintf(key, sizeof(key), "day%c", r->t[r->p]);
    if (!(day = eu_res(r->l, r->e, "eu_word", key)))
        return 0;
    s = z < r->n && r->t[z] == '-' ? z + 1 : skip_space(r, z);
    e = eu_word(r->t, r->n, s, w, sizeof(w));
    if (e > s && (!strcmp(w, "feira") || !strcmp(w, "feiras"))) {
        add(r, "t%s%s-%s", day, w[5] || many ? "s" : "", many ? "feiras" : w);
        return e;
    }
    if (many) {
        if (eu_agreement(r->l, r->e, r->t, r->n, z) != EU_ALONE && e > s && !eu_cue_word(r->l, r->e, w, "no_noun"))
            return 0;
        add(r, "t%ss", day);
        return z;
    }
    /* de 2ª a 6ª, 3.ª a sáb.: a weekday before or after, and no noun behind */
    if (e > s && eu_cue_word(r->l, r->e, w, "to") && (s = ordinal_digit(r, skip_space(r, e), &other)) == 0 &&
        eu_word(r->t, r->n, skip_space(r, e), w, sizeof(w)) > skip_space(r, e) && weekday_word(r, w)) {
        add(r, "t%s", day);
        return z;
    }
    if (s && e > s && eu_cue_word(r->l, r->e, w, "to")) {
        size_t n2 = skip_space(r, s), e2 = eu_word(r->t, r->n, n2, w, sizeof(w));
        if (e2 > n2 && !eu_cue_word(r->l, r->e, w, "no_noun") && strncmp(w, "feira", 5))
            return 0;
        add(r, "t%s", day);
        return z;
    }
    if (e > s && !eu_cue_word(r->l, r->e, w, "no_noun"))
        return 0;
    s = eu_word_before(r->t, r->p, w, sizeof(w));
    if (s < r->p && eu_cue_word(r->l, r->e, w, "to")) {
        size_t b = s;
        while (b && r->t[b - 1] == ' ')
            --b;
        for (e = b; e && b - e < 6 && !eu_digit(r->t[e - 1]); --e)
            ;
        if (b && r->t[b - 1] == '.' && b >= 2 && eu_letter_before(r->t, b - 1))
            --b;
        eu_word_before(r->t, b, w, sizeof(w));
        if (weekday_word(r, w) || (e && eu_digit(r->t[e - 1]) && ordinal_digit(r, e - 1, &other) == b)) {
            add(r, "t%s", day);
            return z;
        }
    }
    return 0;
}
/* 06 5550 1287, 333/5550671, 800 555 340, +39 02 5550 4461, 0039; 118 and 1522 where one calls them */
static size_t phone_italy(reader_t *r) {
    size_t q = r->p, start[8], size[8], count = 0, total = 0, i, end, w;
    int country = 0, cue, slash = 0, article;
    char mark = 0;
    if (!(r->l->options & EU_ITALY_NUMBERS))
        return 0;
    /* il 1522, chiamare al 1522; but fino al 1938 and dal 1522 al 1525 are years */
    cue = eu_cue_before(r->l, r->e, r->t, q, "phone");
    article = !cue && q >= 3 && eu_cue_before(r->l, r->e, r->t, q, "phone_article");
    if (article) {
        char dated[24];
        for (w = q - 3; w && r->t[w - 1] == ' '; --w)
            ;
        eu_word_before(r->t, q - 3, dated, sizeof(dated));
        article = !(w && eu_digit(r->t[w - 1])) && !eu_cue_word(r->l, r->e, dated, "dated_to");
    }
    if (starts(r, q, "+39") || (starts(r, q, "0039") && run(r, q) == 4)) {
        if (r->t[q] == '+')
            add(r, "wplus");
        else
            add(r, "d00");
        add(r, "n39s");
        q += r->t[q] == '+' ? 3 : 4;
        country = 1;
        if (!is_digit(r, skip_space(r, q)))
            return q;
        q = skip_space(r, q);
    }
    if (!country && run(r, q) == 4 && r->t[q] == '1' && (cue || (article && eu_cue_word(r->l, r->e, (char[5]){r->t[q], r->t[q + 1], r->t[q + 2], r->t[q + 3], 0}, "short_phone"))) && !is_word(r, q + 4) && !counted(r, q + 4)) {
        add(r, "n%.2ss", r->t + q);
        add(r, r->t[q + 2] == '0' ? "d%.2s" : "n%.2ss", r->t + q + 2);
        return q + 4;
    }
    while (count < 8 && (size[count] = run(r, q)) != 0) {
        start[count] = q;
        total += size[count];
        q += size[count++];
        w = eu_space(r->t, r->n, q);
        if (!w && q < r->n && strchr("-./", r->t[q])) {
            if (r->t[q] == '/' ? count > 1 || slash : mark && mark != r->t[q])
                break;
            if (r->t[q] == '/')
                slash = 1;
            else
                mark = r->t[q];
            w = 1;
        }
        if (!w || !is_digit(r, q + w) || run(r, q + w) < 2)
            break;
        q += w;
    }
    if (!count)
        return 0;
    end = start[count - 1] + size[count - 1];
    if (is_word(r, end) || (dash(r, end) && is_digit(r, end + dash(r, end))) || (end + 1 < r->n && strchr(".,:/", r->t[end]) && is_digit(r, end + 1)))
        return 0;
    i = start[0];
    cue |= article && total >= 8;
    if (!country && !cue) {
        if (count < 2 || total < 9 || total > 11 || counted(r, end))
            return 0;
        if (!(r->t[i] == '0' && size[0] <= 4 && size[1] >= 3) && !(r->t[i] == '3' && size[0] == 3 && total <= 10) &&
            !(r->t[i] == '8' && size[0] == 3 && r->t[i + 1] == '0' && total == 9))
            return 0;
    } else if (total < 6 || total > 12 || (count > 1 && !strchr("0389", r->t[i]) && !country))
        return 0;
    /* 05/03/2024, 12.05.1987 are dates */
    if (count == 3 && size[0] <= 2 && size[1] <= 2 && (mark || slash) && !country)
        return 0;
    for (i = 0; i < count; ++i)
        if (!i && size[0] == 3 && r->t[start[0]] == '8' && r->t[start[0] + 1] == '0' && r->t[start[0] + 2] == '0')
            add(r, "n800s");
        else
            add(r, "d%.*s", (int)size[i], r->t + start[i]);
    return end;
}
/* 612 34 56 78, 900 123 456, +34 955 55 01 00, tel. 91 555 01 23 */
static size_t phone_at(reader_t *r) {
    size_t q = r->p, groups[8], start[8], count = 0, total = 0, i, end;
    int plus = q < r->n && r->t[q] == '+', cue, dots = 0, spaces = 0, portugal = r->l->options & EU_PORTUGAL_NUMBERS;
    char key[16];
    if ((r->l->options & EU_ITALY_NUMBERS && !plus) || r->l->options & EU_FRANCE_NUMBERS)
        return 0;
    if (plus)
        ++q;
    if (starts(r, q, "(") && is_digit(r, q + 1))
        return 0;
    while (count < 8 && (groups[count] = run(r, q)) != 0) {
        size_t w;
        start[count] = q;
        total += groups[count];
        q += groups[count++];
        w = eu_space(r->t, r->n, q);
        if (w)
            spaces = 1;
        else if (q < r->n && (r->t[q] == '-' || r->t[q] == '.')) {
            dots |= r->t[q] == '.';
            w = 1;
        }
        if (!w || !is_digit(r, q + w) || run(r, q + w) < 2)
            break;
        q += w;
    }
    end = count ? start[count - 1] + groups[count - 1] : 0;
    if (count < 2 || is_word(r, end) || (dash(r, end) && is_word(r, end + dash(r, end))))
        return 0;
    for (i = 0; i < count; ++i)
        if (groups[i] > 4 && !(plus && i))
            return 0;
    cue = eu_cue_before(r->l, r->e, r->t, r->p, "phone");
    if (plus ? total < 8 || total > 15
             : cue ? total < 6 || total > 12
                   : !(total == 9 && count >= 3 && (r->t[r->p] >= '6' || (portugal && strchr("23", r->t[r->p]))) &&
                       !(dots && !spaces)) ||
                         currency_at(r, end, key, sizeof(key)) || (portugal && counted(r, end)))
        return 0;
    if (!cue && !plus && (groups[0] > 3 || groups[0] < 2))
        return 0;
    if (plus) {
        add(r, "wplus");
        if (groups[0] <= 3)
            add(r, "n%.*ss", (int)groups[0], r->t + start[0]);
        else
            add(r, "d%.*s", (int)groups[0], r->t + start[0]);
    }
    for (i = plus ? 1 : 0; i < count; ++i)
        add(r, "d%.*s", (int)groups[i], r->t + start[i]);
    return end;
}
/* ---- numbers the French way ---- */

/* The digits of a code or a telephone number: 08 zéro huit, 236, 4719 quarante-sept dix-neuf, 603218 in
   threes, 06400 zéro six mille quatre cents; more than six digits one by one */
static void code_piece(reader_t *r, size_t q, size_t w) {
    while (w > 1 && r->t[q] == '0') {
        add(r, "d0");
        ++q, --w;
    }
    if (w > 6)
        add(r, "d%.*s", (int)w, r->t + q);
    else if (w == 6) {
        code_piece(r, q, 3);
        code_piece(r, q + 3, 3);
    } else if (w == 4 && r->t[q + 2] != '0') {
        add(r, "n%.2ss", r->t + q);
        add(r, "n%.2ss", r->t + q + 2);
    } else
        add(r, "n%.*ss", (int)w, r->t + q);
}
/* The telephone digits in pairs, the odd one first: 465710822 quatre soixante-cinq … */
static void phone_pairs(reader_t *r, size_t q, size_t w) {
    if (w % 2) {
        add(r, "n%cs", r->t[q]);
        ++q, --w;
    }
    for (; w; q += 2, w -= 2)
        add(r, r->t[q] == '0' ? "d%.2s" : "n%.2ss", r->t + q);
}
static void phone_piece(reader_t *r, size_t q, size_t w) {
    if (w == 3)
        code_piece(r, q, w);
    else
        phone_pairs(r, q, w);
}
/* 01 99 00 45 17, 0639984127, 02.61.91.30.76, 0 800 236 114, 118 712, 3919, +33 (0)4 65 71 08 22 */
static size_t phone_france(reader_t *r) {
    size_t q = r->p, start[8], size[8], count = 0, total = 0, i, end, w;
    int country = 0, cue, pairs = 1;
    char mark = 0;
    if (!(r->l->options & EU_FRANCE_NUMBERS) || (r->t[q] != '+' && !eu_digit(r->t[q])))
        return 0;
    cue = eu_cue_before(r->l, r->e, r->t, q, "phone") || (starts(r, q, "118") && eu_cue_before(r->l, r->e, r->t, q, "article")) || /* le 118 712 */
          /* un numéro gratuit, le 3018 */
          (run(r, q) == 4 && r->t[q] == '3' && strchr("01269", r->t[q + 1]) && eu_cue_before(r->l, r->e, r->t, q, "short_number") &&
           eu_cue_near(r->l, r->e, r->t, r->n, "short_number_near"));
    if (r->t[q] == '+' || starts(r, q, "0033") || (starts(r, q, "00 33"))) {
        size_t zeros = r->t[q] == '+' ? 1 : r->t[q + 2] == ' ' ? 3 : 2;
        w = run(r, q + zeros);
        if (!w)
            return 0;
        add(r, r->t[q] == '+' ? "wplus" : "d00");
        q += zeros;
        country = 1;
        if (w > 3) {
            size_t code = starts(r, q, "33") || starts(r, q, "32") || starts(r, q, "41") ? 2 : 3;
            if (w < 9 || w > 13 || is_word(r, q + w))
                return 0;
            add(r, "n%.*ss", (int)code, r->t + q);
            phone_pairs(r, q + code, w - code);
            return q + w;
        }
        add(r, "n%.*ss", (int)w, r->t + q);
        q += w;
        w = eu_space(r->t, r->n, q);
        if (!w && q < r->n && strchr(".-", r->t[q]))
            w = 1;
        q += w;
        if (starts(r, q, "(0)")) {
            q = skip_space(r, q + 3);
            w = 1;
        }
        if (!w || !is_digit(r, q))
            return 0;
    }
    while (count < 8 && (size[count] = run(r, q)) != 0) {
        start[count] = q;
        total += size[count];
        q += size[count++];
        w = eu_space(r->t, r->n, q);
        if (!w && q < r->n && strchr("-./", r->t[q])) {
            if (mark && mark != r->t[q])
                break;
            mark = r->t[q];
            w = 1;
        }
        if (!w || !is_digit(r, q + w) || (!country && !(r->t[r->p] == '0') && !cue) || run(r, q + w) < 2 || total >= 10)
            break;
        q += w;
    }
    if (!count)
        return 0;
    end = start[count - 1] + size[count - 1];
    if (is_word(r, end) || (end + 1 < r->n && strchr(".,:/-", r->t[end]) && is_digit(r, end + 1)))
        return 0;
    for (i = 0; i < count; ++i)
        pairs &= size[i] == 2;
    i = start[0];
    if (country) {
        if (total < 6 || total > 13)
            return 0;
    } else if (r->t[i] == '0' && total == 10 && (count == 1 || (count == 5 && pairs) || (size[0] == 1 && count == 4 && size[1] == 3) ||
                                                (count == 3 && size[0] == 4 && size[1] == 3) || (size[0] == 4 && count == 4 && size[1] == 2) ||
                                                (size[0] == 3 && count == 4 && size[1] == 3))) {
        ; /* the shapes of a French or Swiss number tell themselves */
    } else if (!cue || counted(r, end))
        return 0;
    else if (count == 1) {
        /* 3919, 118712, 1055 */
        if (total != 4 && total != 6 && !(r->t[i] == '0' && total == 9))
            return 0;
        if (total == 4 && r->t[i] == '0')
            return 0;
    } else if (total < 4 || total > 10 || (mark && count == 3 && size[0] <= 2 && size[1] <= 2) || (mark == '-' && count == 2) || (mark == '/' && count < 3))
        return 0;
    /* 0800 236 114 like 0 800 236 114 */
    for (i = 0; i < count; ++i)
        if (!i && size[0] == 4 && r->t[start[0]] == '0' && count > 1) {
            add(r, "d0");
            code_piece(r, start[0] + 1, 3);
        } else if (count == 1 && total == 6)
            code_piece(r, start[0], 6);
        else
            phone_piece(r, start[i], size[i]);
    return end;
}
/* loi n° 78-17, réf. 51-7730, article 121-3, règlement (UE) 2016/679; code 603 218, SIREN 812 407 365,
   SIRET 812 407 365 00012, code 4719 */
static size_t code_france(reader_t *r) {
    size_t q = r->p, start[8], size[8], count = 0, total = 0, i, end, w;
    int code, reference, threes = 1;
    char mark = 0, unit[16], per[16];
    if (!(r->l->options & EU_FRANCE_NUMBERS))
        return 0;
    code = eu_cue_before(r->l, r->e, r->t, q, "code") || eu_cue_before(r->l, r->e, r->t, q, "account") ||
           (eu_cue_before(r->l, r->e, r->t, q, "code_is") && eu_cue_near(r->l, r->e, r->t, r->n, "code_word"));
    reference = eu_cue_before(r->l, r->e, r->t, q, "reference") ||
                (starts(r, q + run(r, q), "-") && labelled_list(r, "reference", 1)); /* art. 222-13 et 222-14 */
    if (!code && !reference && !eu_cue_before(r->l, r->e, r->t, q, "number_word"))
        return 0;
    while (count < 8 && (size[count] = run(r, q)) != 0) {
        start[count] = q;
        total += size[count];
        q += size[count++];
        w = eu_space(r->t, r->n, q);
        if (w && (mark && mark != ' '))
            break;
        if (w)
            mark = ' ';
        else if (q < r->n && strchr("-/.", r->t[q])) {
            if (mark && mark != r->t[q])
                break;
            mark = r->t[q];
            w = 1;
        }
        if (!w || !is_digit(r, q + w) || (mark == ' ' && run(r, q + w) < 2))
            break;
        q += w;
    }
    end = start[count - 1] + size[count - 1];
    if (is_word(r, end) || (end + 1 < r->n && strchr(",:-", r->t[end]) && is_digit(r, end + 1)))
        return 0;
    if (unit_at(r, end, unit, sizeof(unit), per, sizeof(per)) || currency_at(r, end, unit, sizeof(unit)) || starts(r, skip_space(r, end), "%"))
        return 0;
    for (i = 0; i < count; ++i)
        threes &= size[i] == 3;
    if (count == 1) {
        if (!code || total < 4)
            return 0;
    } else if (mark == ' ') {
        if (!code && !(threes && count >= 3) && !(count == 4 && size[0] == 3 && size[3] == 5))
            return 0;
        if (code && counted_noun(r, skip_space(r, end)) && end < skip_space(r, end))
            return 0;
    } else if (!reference && !(code && mark == '-') && !(mark == '-' && total >= 5))
        return 0;
    if (count > 1 && mark == '.')
        return 0;
    for (i = 0; i < count; ++i) {
        if (i && mark == '-')
            add(r, "whyphen");
        if (mark == '/' || (mark == '-' && size[i] == 4 && eu_value(r->t + start[i], 4) >= 1900 && eu_value(r->t + start[i], 4) <= 2100))
            add(r, "n%.*sr", (int)size[i], r->t + start[i]);
        else
            code_piece(r, start[i], size[i]);
    }
    /* 2006/123/CE */
    if (mark == '/' && starts(r, end, "/")) {
        w = end + 1;
        while (w < r->n && r->t[w] >= 'A' && r->t[w] <= 'Z')
            ++w;
        if (w > end + 1 && w <= end + 5 && !is_word(r, w)) {
            add(r, "l%.*s", (int)(w - end - 1), r->t + end + 1);
            return w;
        }
    }
    return end;
}
/* article L. 121-3, art. R123-4 */
static size_t law_letter(reader_t *r) {
    size_t q = r->p + 1, w;
    if (!(r->l->options & EU_FRANCE_NUMBERS) || !strchr("LRDA", r->t[r->p]) || !eu_cue_before(r->l, r->e, r->t, r->p, "law_article_word"))
        return 0;
    if (starts(r, q, "."))
        ++q;
    q = skip_space(r, q);
    if (!is_digit(r, q))
        return 0;
    add(r, "l%c", r->t[r->p]);
    for (;;) {
        w = run(r, q);
        if (w > 4)
            return 0;
        add(r, "n%.*sr", (int)w, r->t + q);
        q += w;
        if (q + 1 >= r->n || r->t[q] != '-' || !is_digit(r, q + 1))
            return is_word(r, q) ? 0 : q;
        add(r, "whyphen");
        ++q;
    }
}
/* GK-482-ZT, GK 482 ZT */
static size_t plate_france(reader_t *r) {
    size_t p = r->p, i;
    const char *t = r->t + p;
    if (!(r->l->options & EU_FRANCE_NUMBERS) || p + 9 > r->n || (t[2] != '-' && t[2] != ' ') || t[6] != t[2] || run(r, p + 3) != 3 ||
        is_word(r, p + 9) || is_digit(r, p + 9) || (p && (eu_letter_before(r->t, p) || strchr("-_@/.", r->t[p - 1]))))
        return 0;
    for (i = 0; i < 2; ++i)
        if (t[i] < 'A' || t[i] > 'Z' || t[7 + i] < 'A' || t[7 + i] > 'Z')
            return 0;
    add(r, "l%.2s", t);
    code_piece(r, p + 3, 3);
    add(r, "l%.2s", t + 7);
    return p + 9;
}
/* 24h/24, 7j/7, 7 jours/7 */
static size_t every_day(reader_t *r) {
    size_t a = run(r, r->p), q = r->p + a, s = skip_space(r, q), z, end;
    int hour;
    char w[8];
    if (!(r->l->options & EU_FRANCE_NUMBERS) || !a || a > 2 || (z = eu_word(r->t, r->n, s, w, sizeof(w))) == s)
        return 0;
    hour = !strcmp(w, "h") || !strcmp(w, "heures");
    if (!hour && strcmp(w, "j") && strcmp(w, "jours"))
        return 0;
    z = skip_space(r, z);
    if (!starts(r, z, "/"))
        return 0;
    z = skip_space(r, z + 1);
    end = z + run(r, z);
    if (eu_value(r->t + z, run(r, z)) != (hour ? 24u : 7u) || is_word(r, end) || starts(r, end, "/"))
        return 0;
    add(r, "n%.*s%c", (int)a, r->t + r->p, hour ? EU_FEMININE : EU_MASCULINE);
    add(r, hour ? "uh.2" : "uj.2");
    add(r, "wover");
    add(r, hour ? "n24s" : "n7s");
    return end;
}
/* 5€50, 12 € 50: the hundredths behind the sign */
static size_t split_price(reader_t *r) {
    eu_number_t a;
    char code[12];
    size_t q, s;
    if (!(r->l->options & EU_FRANCE_NUMBERS) || !eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.mark || a.zero_led ||
        !(q = currency_at(r, a.end, code, sizeof(code))) || eu_alpha(r->t[q - 1]))
        return 0;
    s = skip_space(r, q);
    if (run(r, s) != 2 || is_word(r, s + 2) || (s + 3 < r->n && strchr(".,:/-", r->t[s + 2]) && is_digit(r, s + 3)) ||
        (s > q && s + 2 < r->n && !strchr(".,;:!?)\n", r->t[s + 2])))
        return 0;
    snprintf(a.part, sizeof(a.part), "%.2s", r->t + s);
    a.mark = ',';
    put_money(r, &a, code);
    return s + 2;
}
/* 1,2,4 and other shares without their number: en 1/4 de finale, au 1/3 */
static void share_name(reader_t *r, unsigned under, int many) {
    if (under == 2 || under == 3 || under == 4)
        add(r, "t%s%s", eu_res(r->l, r->e, "eu_word", under == 2 ? "half" : under == 3 ? "third" : "fourth"), many && under != 3 ? "s" : "");
    else
        add(r, "o%u%c", under, many ? 'p' : 'm');
}
/* 1/2 cuillère une demi-cuillère, la 1/2 finale la demi-finale, 1/4 de finale quart de finale */
static size_t share_france(reader_t *r, size_t q, unsigned over, unsigned under) {
    size_t s = skip_space(r, q), a, z;
    char w[40], key[16], per[16];
    int article = eu_cue_before(r->l, r->e, r->t, r->p, "article"), many = eu_cue_before(r->l, r->e, r->t, r->p, "articles");
    noun_t u;
    if (over != 1)
        return 0;
    a = eu_word(r->t, r->n, s, w, sizeof(w));
    if (under != 2) {
        char next[16];
        int final;
        if (a == s && !(article || many))
            return 0;
        eu_word(r->t, r->n, skip_space(r, a), next, sizeof(next));
        final = !strcmp(w, "de") && !strncmp(next, "final", 5);
        if (!final && !((article || many) && (a == s || eu_cue_word(r->l, r->e, w, "no_noun"))))
            return 0;
        share_name(r, under, many);
        return q;
    }
    if (a > s && !eu_cue_word(r->l, r->e, w, "no_noun") && a - s > 2) {
        int bare = article || many || !strncmp(w, "final", 5);
        add(r, "t%s%s-%.*s", bare ? "" : eu_gender(r->l, r->e, w) == EU_FEMININE ? "une " : "un ", eu_res(r->l, r->e, "eu_word", "half"),
            (int)(a - s), r->t + s);
        return a;
    }
    if ((z = unit_at(r, q, key, sizeof(key), per, sizeof(per))) != 0 && !*per && noun_row(r, "eu_unit", key, 0, &u)) {
        add(r, "t%s%s-%s", article ? "" : u.gender == EU_FEMININE ? "une " : "un ", eu_res(r->l, r->e, "eu_word", "half"), u.one);
        return z;
    }
    return 0;
}
/* au 1/25 000, 17/20, 3,5/5, 7/7, a tension of 12/8, mesure à 3/4 */
static size_t slash_france(reader_t *r) {
    eu_number_t a, b;
    unsigned x, y;
    char w[24];
    size_t s, e;
    int mark;
    if (!(r->l->options & EU_FRANCE_NUMBERS) || !eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.end >= r->n || r->t[a.end] != '/' ||
        !eu_count(r->l, r->e, r->t, r->n, a.end + 1, &b) || b.mark || is_word(r, b.end) || (b.end < r->n && r->t[b.end] == '/'))
        return 0;
    x = eu_value(a.whole, strlen(a.whole));
    y = eu_value(b.whole, strlen(b.whole));
    mark = eu_cue_before(r->l, r->e, r->t, r->p, "mark") || (x <= y && eu_cue_before(r->l, r->e, r->t, r->p, "label")); /* page 12/30 */
    if (!a.mark && !mark && x == 1 && y >= 2 && y <= 100 && (s = share_france(r, b.end, x, y)) != 0)
        return s;
    s = skip_space(r, b.end);
    e = eu_word(r->t, r->n, s, w, sizeof(w));
    if (!a.mark && x == 1 && y >= 1000 && y < 1000000) {
        if (!eu_cue_before(r->l, r->e, r->t, r->p, "article"))
            add(r, "n1s");
        add(r, "o%um", y);
        return b.end;
    }
    if (!a.mark && (eu_cue_before(r->l, r->e, r->t, r->p, "beat") || (x >= y && eu_cue_near(r->l, r->e, r->t, r->n, "pressure")))) {
        add(r, "n%ss", a.whole);
        add(r, "n%ss", b.whole);
        return b.end;
    }
    /* 24/48 h, ratio de 2/1 */
    if (!a.mark && y == x + 24 && x % 24 == 0 && (starts(r, s, "h") || starts(r, b.end, "h")) && !is_word(r, (starts(r, b.end, "h") ? b.end : s) + 1)) {
        add(r, "n%sf", a.whole);
        add(r, "n%sf", b.whole);
        add(r, "uh.2");
        return (starts(r, b.end, "h") ? b.end : s) + 1;
    }
    /* les 9/12 ans; the television news le 19/20 */
    if (!a.mark && x < y && ((e > s && (!strcmp(w, "ans") || !strcmp(w, "mois"))) || ((x == 19 || x == 12) && y == x + 1 && !eu_cue_before(r->l, r->e, r->t, r->p, "mark") &&
                                                                                    (starts(r, r->p >= 3 ? r->p - 3 : 0, "le ") || starts(r, r->p >= 3 ? r->p - 3 : 0, "du "))))) {
        add(r, "n%ss", a.whole);
        add(r, "n%ss", b.whole);
        return b.end;
    }
    if (!a.mark && eu_cue_before(r->l, r->e, r->t, r->p, "ratio")) {
        add(r, "n%ss", a.whole);
        add(r, "wratio");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    if (mark && !a.mark && x > y)
        return 0;
    if (a.mark || mark || x == y || (x > 1 && x < y && (y == 10 || y == 20 || y == 100) && !(e > s && eu_cue_word(r->l, r->e, w, "of")))) {
        put_number(r, &a, EU_ALONE);
        add(r, "wover");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    return 0;
}
/* 1 000e, 10 000ème: the ordinal of a grouped number */
static size_t grouped_ordinal(reader_t *r) {
    eu_number_t a;
    char key[12];
    size_t w;
    /* à la 90e+3 */
    if (r->l->options & EU_FRANCE_NUMBERS && (w = run(r, r->p)) >= 2 && w <= 3 && starts(r, r->p + w, "e+") && run(r, r->p + w + 2) && run(r, r->p + w + 2) <= 2 &&
        !is_word(r, r->p + w + 2 + run(r, r->p + w + 2))) {
        size_t extra = r->p + w + 2;
        add(r, "o%.*sm", (int)w, r->t + r->p);
        add(r, "wplus");
        add(r, "n%.*ss", (int)run(r, extra), r->t + extra);
        return extra + run(r, extra);
    }
    if (!(r->l->options & EU_FRANCE_NUMBERS) || !eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.mark || !(a.grouped || strlen(a.whole) > 4) ||
        strlen(a.whole) > 6 || !(w = key_at(r, "eu_ordinal_mark", a.end, 6, key, sizeof(key))) || is_digit(r, a.end + w))
        return 0;
    if (strchr("nN", *eu_res(r->l, r->e, "eu_ordinal_mark", key)))
        return 0;
    add(r, "o%s%c", a.whole, *eu_res(r->l, r->e, "eu_ordinal_mark", key));
    return a.end + w;
}
/* XIXe siècle, François Ier, la Ve République, XVe-XVIe; not Me, De, Le */
static size_t roman_suffix(reader_t *r) {
    static const char *const marks[] = {"\xc3\xa8mes", "\xc3\xa8me", "\xe1\xb5\x89\xca\xb3", "\xe1\xb5\x89", "\xc3\xa8re", "ers", "er", "re", "es", "e"};
    size_t q = r->p, w = 0, end, i, d, s;
    char roman[16], word[40];
    unsigned value;
    char agreement;
    if (!(r->l->options & EU_ELIDES) || (q && (eu_letter_before(r->t, q) || eu_digit(r->t[q - 1]) || r->t[q - 1] == '\'' || strchr("_@/.", r->t[q - 1]))))
        return 0;
    while (q + w < r->n && r->t[q + w] && strchr("IVXLCDM", r->t[q + w]) && w + 1 < sizeof(roman)) {
        roman[w] = r->t[q + w];
        ++w;
    }
    roman[w] = 0;
    if (!w || (w == 1 && strchr("LCDM", *roman)) || !(value = eu_roman(roman, w, 0, &end)) || end != w)
        return 0;
    q += w;
    for (i = 0; i < sizeof(marks) / sizeof(*marks); ++i)
        if (starts(r, q, marks[i]) && !is_word(r, q + strlen(marks[i])) && !is_digit(r, q + strlen(marks[i])))
            break;
    if (i == sizeof(marks) / sizeof(*marks))
        return 0;
    /* Vers, Ver: only the first has the marks er, re */
    if ((value == 1) != (i == 2 || i == 4 || i == 5 || i == 6 || i == 7) && !(value == 1 && marks[i][0] == 'e' && !marks[i][1]))
        return 0;
    q += strlen(marks[i]);
    s = skip_space(r, q);
    if (s > q && starts(r, s, "s.") && !is_word(r, s + 2)) {
        /* IIe s. av. J.-C. */
        add(r, "o%um", value);
        add(r, "tsi\xc3\xa8" "cle");
        if (sentence_stops(r, s + 2))
            add(r, ".");
        return s + 2;
    }
    end = eu_word(r->t, r->n, s, word, sizeof(word));
    agreement = i == 4 || i == 7 ? 'f' : i == 0 || i == 5 || i == 8 ? 'p' : 'm';
    if (value == 1 && agreement == 'm' && marks[i][0] == 'e' && !marks[i][1] && end > s && eu_gender(r->l, r->e, word) == EU_FEMININE)
        agreement = 'f';
    add(r, "o%u%c", value, agreement);
    if ((d = dash(r, q)) != 0) {
        size_t p = r->p, z;
        program_t before = r->g;
        add(r, "wto");
        r->p = q + d;
        /* the dash is not a letter, so the second numeral reads like the first */
        z = roman_suffix(r);
        r->p = p;
        if (z)
            return z;
        r->g = before;
    }
    return q;
}
/* 192.168.1.1, 10.0.2: parts between dots */
static size_t dotted_at(reader_t *r) {
    size_t q = r->p, dots = 0, thousands = 1, w;
    for (;;) {
        w = run(r, q);
        if (!w || w > 4)
            return 0;
        if (dots && w != 3)
            thousands = 0;
        if (!dots && (w > 3 || r->t[q] == '0'))
            thousands = 0;
        q += w;
        if (q + 1 < r->n && r->t[q] == '.' && is_digit(r, q + 1)) {
            ++dots;
            ++q;
        } else
            break;
    }
    /* one dot: a version only after its word (Android 4.2) */
    if (!dots || thousands || is_word(r, q) || (dots == 1 && !eu_cue_before(r->l, r->e, r->t, r->p, "version")))
        return 0;
    for (q = r->p;;) {
        w = run(r, q);
        if (w > 1 && r->t[q] == '0')
            add(r, "d%.*s", (int)w, r->t + q);
        else
            add(r, "n%.*ss", (int)w, r->t + q);
        q += w;
        if (q + 1 < r->n && r->t[q] == '.' && is_digit(r, q + 1)) {
            add(r, "wdot");
            ++q;
        } else
            return q;
    }
}
/* v3.2.1, V2.0 */
static size_t version_at(reader_t *r) {
    size_t p = r->p, end;
    if ((r->t[p] != 'v' && r->t[p] != 'V') || !is_digit(r, p + 1) || (p && eu_letter_before(r->t, p)))
        return 0;
    for (end = p + 1; end < r->n && (eu_digit(r->t[end]) || (r->t[end] == '.' && is_digit(r, end + 1))); ++end)
        ;
    if (is_word(r, end) || !memchr(r->t + p, '.', end - p))
        return 0;
    add(r, "wversion");
    for (++p; p < end; ++p) {
        size_t w = run(r, p);
        if (!w) {
            add(r, "wdot");
            continue;
        }
        add(r, "n%.*ss", (int)w, r->t + p);
        p += w - 1;
    }
    return end;
}
/* 4821 KLM, 7731-B, 5G, 15-M; X7K2QM and IB3166 start with a letter (code_at) */
/* via Garibaldi 12/A */
static size_t house_letter(reader_t *r) {
    size_t d = run(r, r->p), q = r->p + d;
    /* alto 1m80 */
    if (r->l->options & EU_SOUND_ARTICLES && d == 1 && starts(r, q, "m") && run(r, q + 1) == 2 && !is_word(r, q + 3)) {
        add(r, r->t[r->p] == '1' ? "n1m" : "n%cm", r->t[r->p]);
        add(r, "um.%d", r->t[r->p] == '1' ? 1 : 2);
        add(r, "wand");
        add(r, "n%.2ss", r->t + q + 1);
        return q + 3;
    }
    /* 1m80, 1 m 75, 12m50 */
    if (r->l->options & EU_FRANCE_NUMBERS && d && d <= 3 && starts(r, skip_space(r, q), "m")) {
        size_t s = skip_space(r, q) + 1, m = skip_space(r, s);
        if (run(r, m) == 2 && !is_word(r, m + 2) && (m == s) == (s == q + 1) && !(m > s && counted(r, m + 2)) &&
            !(m + 3 < r->n && strchr(".,:/-", r->t[m + 2]) && is_digit(r, m + 3))) {
            add(r, "n%.*sm", (int)d, r->t + r->p);
            add(r, "um.%d", d == 1 && r->t[r->p] < '2' ? 1 : 2);
            code_piece(r, m, 2);
            return m + 2;
        }
    }
    if (!(r->l->options & EU_LATER) || !d || d > 4 || !starts(r, q, "/") || q + 1 >= r->n || !eu_alpha(r->t[q + 1]) ||
        is_word(r, q + 2) || is_digit(r, q + 2))
        return 0;
    add(r, "n%.*ss", (int)d, r->t + r->p);
    add(r, "wslash");
    add(r, "l%c", r->t[q + 1] | 0x20);
    return q + 2;
}
static size_t digits_letters(reader_t *r) {
    size_t a = run(r, r->p), q = r->p + a, s, z, letters;
    int spaced = 0, hyphen = 0;
    eu_number_t count;
    if (!a)
        return 0;
    /* 1M visualizações */
    if (eu_count(r->l, r->e, r->t, r->n, r->p, &count) && eu_short_scale(r->l, r->e, r->t, r->n, &count))
        return 0;
    /* 3T25: the third quarter of 2025 */
    if (a == 1 && r->t[r->p] >= '1' && r->t[r->p] <= '4' && q < r->n && r->t[q] == 'T' && (run(r, q + 1) == 2 || run(r, q + 1) == 4) &&
        !is_word(r, q + 1 + run(r, q + 1)) && eu_res(r->l, r->e, "eu_word", "quarter")) {
        add(r, "o%cm", r->t[r->p]);
        add(r, "wquarter");
        add(r, "wdate_of");
        add(r, "n%us", full_year(r->t + q + 1, run(r, q + 1)));
        return q + 1 + run(r, q + 1);
    }
    s = q;
    if (s < r->n && r->t[s] == '-') {
        hyphen = 1;
        ++s;
    } else if (eu_space(r->t, r->n, s)) {
        spaced = 1;
        s = skip_space(r, s);
    }
    for (z = s; z < r->n && r->t[z] >= 'A' && r->t[z] <= 'Z'; ++z)
        ;
    letters = z - s;
    if (!letters || letters > 3 || is_word(r, z) || (is_digit(r, z) && spaced))
        return 0;
    if (spaced && !(a == 4 && letters == 3 && !strpbrk((char[]){r->t[s], r->t[s + 1], r->t[s + 2], 0}, "AEIOU")))
        return 0;
    if (is_digit(r, z))
        return 0;
    /* 5000 KRW is money, unless a plate is spoken of */
    if (spaced && currency_at(r, q, (char[12]){0}, 12) && !eu_cue_near(r->l, r->e, r->t, r->n, "plate_near"))
        return 0;
    if (!hyphen && !(letters == 1 && eu_cue_before(r->l, r->e, r->t, r->p, "label"))) {
        /* 150CV, 230V are amounts; 4K is not kelvin */
        char unit[16], per[16];
        if (unit_at(r, q, unit, sizeof(unit), per, sizeof(per)) && !(letters == 1 && r->t[s] == 'K'))
            return 0;
    }
    if (r->l->options & EU_FRANCE_NUMBERS)
        code_piece(r, r->p, a);
    else if (a >= 3 || r->t[r->p] == '0')
        add(r, "d%.*s", (int)a, r->t + r->p);
    else
        add(r, "n%.*ss", (int)a, r->t + r->p);
    add(r, "l%.*s", (int)letters, r->t + s);
    return z;
}
/* les années 60, 70 et 80: the last of a list whose first number has a label */
static int labelled_list(const reader_t *r, const char *cue, int hyphens) {
    size_t q = r->p;
    int steps;
    for (steps = 0; steps < 6; ++steps) {
        size_t b = q;
        char w[8];
        while (b && r->t[b - 1] == ' ')
            --b;
        if (b && r->t[b - 1] == ',')
            --b;
        else {
            size_t e = eu_word_before(r->t, b, w, sizeof(w));
            if (e == b || (strcmp(w, "et") && strcmp(w, "ou") && strcmp(w, "\xc3\xa0")))
                return 0;
            b = e;
            while (b && r->t[b - 1] == ' ')
                --b;
        }
        q = b;
        while (b && (eu_digit(r->t[b - 1]) || (hyphens && r->t[b - 1] == '-')))
            --b;
        if (b == q || q - b > (hyphens ? 9 : 4))
            return 0;
        q = b;
        if (eu_cue_before(r->l, r->e, r->t, q, cue))
            return 1;
    }
    return 0;
}
/* 20 × 30 cm, 3x4 */
static size_t size_at(reader_t *r) {
    eu_number_t part[3];
    size_t count = 0, q = r->p, end = 0, s, z, i;
    char key[16], per[16];
    int score = 0;
    while (count < 3 && eu_count(r->l, r->e, r->t, r->n, q, &part[count])) {
        end = part[count++].end;
        s = skip_space(r, end);
        z = starts(r, s, "\xc3\x97") ? 2 : s < r->n && (r->t[s] == 'x' || r->t[s] == 'X') ? 1 : 0;
        if (!z)
            break;
        q = skip_space(r, s + z);
        if (!is_digit(r, q))
            break;
    }
    if (count < 2)
        return 0;
    z = unit_at(r, end, key, sizeof(key), per, sizeof(per));
    s = skip_space(r, end);
    if (!z && (is_word(r, end) || starts(r, s, "=")))
        return 0;
    /* venceu por 3 x 1, Flamengo 2 x 1 Vasco: a score */
    if (!z && count == 2 && !part[0].mark && !part[1].mark && strlen(part[0].whole) < 3 && strlen(part[1].whole) < 3 &&
        eu_res(r->l, r->e, "eu_word", "score_to")) {
        char team[24];
        size_t b = eu_word_before(r->t, r->p, team, sizeof(team));
        score = eu_cue_near(r->l, r->e, r->t, r->n, "score") || !strcmp(part[0].whole, "0") || !strcmp(part[1].whole, "0") ||
                (b < r->p && eu_upper(r->t, r->n, b) && s > end && eu_upper(r->t, r->n, s));
    }
    for (i = 0; i < count; ++i) {
        if (i)
            add(r, score ? "wscore_to" : "wby");
        if (i + 1 == count && z)
            put_unit(r, &part[i], key, per);
        else
            put_number(r, &part[i], EU_ALONE);
    }
    return z ? z : end;
}

/* ---- maths ---- */

static size_t power_at(const reader_t *r, size_t q, unsigned *power, int *negative) {
    static const char *const digits[] = {"\xe2\x81\xb0", "\xc2\xb9", "\xc2\xb2", "\xc2\xb3", "\xe2\x81\xb4",
                                         "\xe2\x81\xb5", "\xe2\x81\xb6", "\xe2\x81\xb7", "\xe2\x81\xb8", "\xe2\x81\xb9"};
    size_t i, z = q;
    *power = 0;
    *negative = 0;
    if (z < r->n && r->t[z] == '^') {
        size_t w = z + 1;
        *negative = w < r->n && r->t[w] == '-';
        w += (size_t)*negative;
        if (!is_digit(r, w) || run(r, w) > 3)
            return 0;
        *power = eu_value(r->t + w, run(r, w));
        return w + run(r, w);
    }
    if (starts(r, z, "\xe2\x81\xbb")) {
        *negative = 1;
        z += 3;
    }
    for (;;) {
        for (i = 0; i < 10; ++i)
            if (starts(r, z, digits[i]))
                break;
        if (i == 10)
            break;
        *power = *power * 10 + (unsigned)i;
        z += strlen(digits[i]);
    }
    return z > q + (*negative ? 3u : 0u) ? z : 0;
}
static void put_power(reader_t *r, unsigned power, int negative) {
    if (!negative && (power == 2 || power == 3)) {
        add(r, power == 2 ? "wsquared" : "wcubed");
        return;
    }
    add(r, "wpower");
    if (!negative && power && r->l->options & EU_ORDINAL_SIGN) {
        add(r, "o%uf", power); /* dieci alla nona */
        return;
    }
    if (negative)
        add(r, "wminus");
    add(r, "n%us", power);
}
static size_t currency_first(reader_t *r);
static size_t signed_at(reader_t *r);
static size_t operand(reader_t *r, size_t q) {
    eu_number_t a;
    unsigned power, x, y;
    int negative;
    size_t z;
    /* US$ 1 = R$ 5,40 */
    if (q > r->p && (z = currency_at(r, q, (char[8]){0}, 8)) != 0 && is_digit(r, skip_space(r, z))) {
        size_t p = r->p;
        r->p = q;
        z = currency_first(r);
        r->p = p;
        return z;
    }
    if (starts(r, q, "\xe2\x88\x9a")) {
        add(r, "wroot");
        q += 3;
    }
    /* πr² */
    if (starts(r, q, "\xcf\x80") && eu_res(r->l, r->e, "eu_word", "pi")) {
        add(r, "wpi");
        q += 2;
        if ((z = power_at(r, q, &power, &negative)) != 0) {
            put_power(r, power, negative);
            return z;
        }
        return q < r->n && eu_alpha(r->t[q]) ? operand(r, q) : q;
    }
    if (q < r->n && (dash(r, q) && (is_digit(r, q + dash(r, q)) || is_word(r, q + dash(r, q))))) {
        add(r, "wminus");
        q += dash(r, q);
    } else if (starts(r, q, "\xc2\xb1")) {
        add(r, "wplus_minus");
        q += 2;
    }
    if ((z = plain_fraction(r, q, &x, &y)) != 0) {
        add(r, "q%u/%um-", x, y);
        return z;
    }
    if (eu_count(r->l, r->e, r->t, r->n, q, &a)) {
        /* 2πr */
        if (starts(r, a.end, "\xcf\x80") && eu_res(r->l, r->e, "eu_word", "pi")) {
            put_number(r, &a, EU_ALONE);
            return operand(r, a.end);
        }
        if ((z = power_at(r, a.end, &power, &negative)) != 0) {
            put_number(r, &a, EU_ALONE);
            put_power(r, power, negative);
            /* 10⁹ km */
            if (r->l->options & EU_LATER) {
                char key[16], per[16];
                size_t u = skip_space(r, z) > z ? unit_at(r, z, key, sizeof(key), per, sizeof(per)) : 0;
                if (u) {
                    add(r, "u%s.2", key);
                    if (*per)
                        put_per(r, per);
                    return u;
                }
            }
            return z;
        }
        /* 85m²: a measure, not a variable */
        if (a.end < r->n && r->t[a.end] == 'm' && (starts(r, a.end + 1, "\xc2\xb2") || starts(r, a.end + 1, "\xc2\xb3")) &&
            (z = amount(r, &a)) != 0)
            return z;
        /* 2x: a number and a variable */
        if (a.end < r->n && eu_alpha(r->t[a.end]) && !is_word(r, a.end + 1) && !is_digit(r, a.end + 1)) {
            put_number(r, &a, EU_ALONE);
            add(r, "l%c", r->t[a.end] | 0x20);
            q = a.end + 1;
            if ((z = power_at(r, q, &power, &negative)) != 0) {
                put_power(r, power, negative);
                return z;
            }
            return q;
        }
        if ((z = amount(r, &a)) != 0)
            return z;
        put_number(r, &a, EU_ALONE);
        return a.end;
    }
    if (q + 2 < r->n && eu_alpha(r->t[q]) && eu_alpha(r->t[q + 1]) && !is_word(r, q + 2) &&
        (z = power_at(r, q + 2, &power, &negative)) != 0) {
        /* mc² */
        add(r, "l%c%c", r->t[q], r->t[q + 1]);
        put_power(r, power, negative);
        return z;
    }
    if (q < r->n && eu_alpha(r->t[q]) && !is_word(r, q + 1) && !is_digit(r, q + 1)) {
        add(r, "l%c", r->t[q] | 0x20);
        ++q;
        if ((z = power_at(r, q, &power, &negative)) != 0) {
            put_power(r, power, negative);
            return z;
        }
        return q;
    }
    return 0;
}
static size_t maths_at(reader_t *r) {
    static const struct { const char *s, *word; int kind; } ops[] = {
        {"<=", "at_most", 2}, {">=", "at_least", 2}, {"!=", "not_equal", 2}, {"=", "equals", 2}, {"\xe2\x89\xa0", "not_equal", 2}, {"\xe2\x89\xa4", "at_most", 2}, {"\xe2\x89\xa5", "at_least", 2},
        {"<", "less", 2}, {">", "greater", 2}, {"\xe2\x89\x88", "about_equal", 2}, {"+", "plus", 1}, {"\xc3\x97", "times", 1},
        {"\xc2\xb7", "times", 1}, {"*", "times", 1}, {"\xc3\xb7", "divided", 1}, {"\xc2\xb1", "plus_minus", 1},
        {"-", "minus", 0}, {"\xe2\x88\x92", "minus", 0}, {"\xe2\x80\x93", "minus", 0}, {":", "divided", 0}, {"x", "times", 1}, {"/", "divided", 0}};
    size_t q, end = 0, i, count = 0, s, w;
    int strong = 0, relation = 0, power_seen, root = starts(r, r->p, "\xe2\x88\x9a");
    /* entre +2 y +8, entre -3 e +5: the plus is the number's, the letter a word */
    if (r->t[r->p] >= 'a' && r->t[r->p] <= 'z' && (s = skip_space(r, r->p + 1)) > r->p + 1 && starts(r, s, "+") && is_digit(r, s + 1)) {
        char letter[2] = {r->t[r->p], 0};
        if (eu_cue_word(r->l, r->e, letter, "no_noun") || eu_cue_word(r->l, r->e, letter, "and") || eu_cue_word(r->l, r->e, letter, "to")) {
            size_t p = r->p;
            add(r, "t%s", letter);
            r->p = s;
            q = signed_at(r);
            r->p = p;
            return q;
        }
    }
    if (!(q = operand(r, r->p)))
        return 0;
    power_seen = strstr(r->g.v, "squared") || strstr(r->g.v, "cubed") || strstr(r->g.v, "power");
    for (;;) {
        program_t before;
        int spaced;
        end = q;
        s = skip_space(r, q);
        spaced = s > q;
        for (i = 0; i < sizeof(ops) / sizeof(*ops); ++i)
            if (starts(r, s, ops[i].s))
                break;
        if (i == sizeof(ops) / sizeof(*ops) || (*ops[i].s == '/' && !(r->l->options & EU_ELIDES)))
            break;
        w = s + strlen(ops[i].s);
        /* a minus or a colon needs its spaces: 3-1 and 2:1 are other forms */
        if ((ops[i].kind == 0 || *ops[i].s == 'x') && !(spaced && eu_space(r->t, r->n, w)))
            break;
        if (*ops[i].s == 'x' && (!is_digit(r, skip_space(r, w)) || (q > 1 && eu_alpha(r->t[q - 1]) && eu_digit(r->t[q - 2])))) /* 12h x 36h */
            break;
        before = r->g;
        add(r, "w%s", ops[i].word);
        q = operand(r, skip_space(r, w));
        if (!q) {
            r->g = before;
            break;
        }
        ++count;
        /* French puts a space before every colon: Article 3 : 12 jours */
        strong |= ops[i].kind == 1 || (*ops[i].s == ':' && r->l->options & EU_BARE_DATES && !(r->l->options & EU_ELIDES));
        relation |= ops[i].kind == 2;
    }
    if (is_word(r, end) || (is_digit(r, end)))
        return 0;
    /* 30 x 20 cm: a size, but 3 x 20 min is a product */
    if (r->l->options & EU_ELIDES && count && !relation && !power_seen) {
        char key[16], per[16];
        /* relais 4 x 100 m */
        if (strstr(r->g.v, "um.") && count == 1 && run(r, r->p) == 1 && (strstr(r->g.v, "n100") || strstr(r->g.v, "n200") || strstr(r->g.v, "n400") || strstr(r->g.v, "n50")))
            return end;
        if (strstr(r->g.v, "um.") || strstr(r->g.v, "ucm.") || strstr(r->g.v, "umm.") || strstr(r->g.v, "ukm.") || strstr(r->g.v, "u\".") ||
            unit_at(r, end, key, sizeof(key), per, sizeof(per)))
            return 0;
        if (eu_cue_near(r->l, r->e, r->t, r->n, "size_word"))
            return 0;
    }
    return root || relation || (power_seen && !count) || (count && strong) ? end : 0;
}

/* … = c² at the start of a unit: the expression was cut before its sign */
static size_t operator_at(reader_t *r) {
    static const struct { const char *s, *word; } ops[] = {{"<=", "at_most"}, {">=", "at_least"}, {"!=", "not_equal"}, {"=", "equals"}, {"\xe2\x89\xa0", "not_equal"},
        {"\xe2\x89\xa4", "at_most"}, {"\xe2\x89\xa5", "at_least"}, {"\xe2\x89\x88", "about_equal"}, {"\xc3\x97", "times"},
        {"\xc3\xb7", "divided"}, {"<", "less"}, {">", "greater"}, {"+", "plus"}};
    size_t i, q;
    program_t before;
    for (i = 0; i < sizeof(ops) / sizeof(*ops); ++i)
        if (starts(r, r->p, ops[i].s))
            break;
    if (i == sizeof(ops) / sizeof(*ops))
        return 0;
    q = r->p + strlen(ops[i].s);
    if (*ops[i].s == '+' && !eu_space(r->t, r->n, q))
        return 0;
    add(r, "w%s", ops[i].word);
    before = r->g;
    q = operand(r, skip_space(r, q));
    if (!q || is_word(r, q)) {
        r->g = before;
        /* carga < | 320 kg: a long sentence is cut behind its sign */
        q = r->p + strlen(ops[i].s);
        return !ops[i].s[1] && strchr("<>", *ops[i].s) && !(space_before(r, r->p) && r->p > 1 && eu_space(r->t, r->n, q) && skip_space(r, q) >= r->n) ? 0 : q;
    }
    return q;
}

/* ---- words, letters and marks ---- */

/* (n. 1954), (n. Lugo, 1931), - f. 1986), † 6 de mayo de 1990: born and died, without a gender; fr (v. 1251 vers */
static size_t life_mark(reader_t *r) {
    size_t q, b = r->p;
    int dead, cross = starts(r, r->p, "\xe2\x80\xa0");
    unsigned month;
    if (r->l->options & EU_ELIDES && !cross) {
        if (!b || r->t[b - 1] != '(' || !starts(r, b, "v.") || (!is_digit(r, skip_space(r, b + 2)) && skip_space(r, b + 2) < r->n))
            return 0;
        add(r, "tvers");
        return b + 2;
    }
    if (r->l->options || (!cross && !starts(r, b, "n.") && !starts(r, b, "f.")))
        return 0;
    dead = cross || r->t[b] == 'f';
    q = skip_space(r, b + (cross ? 3 : 2));
    while (b && r->t[b - 1] == ' ')
        --b;
    if (dead) {
        if (!b || !(strchr("(;,-", r->t[b - 1]) || (b >= 3 && dash(r, b - 3) == 3)))
            return 0;
    } else if (!b || r->t[b - 1] != '(')
        return 0;
    if (q < r->n && !is_digit(r, q) && !eu_upper(r->t, r->n, q) && !starts(r, q, "el ") && !starts(r, q, "en "))
        return 0;
    add(r, dead ? "tfalleci\xc3\xb3" : "tnaci\xc3\xb3");
    if (is_digit(r, q)) {
        size_t d = run(r, q), s = skip_space(r, q + d);
        if (starts(r, s, "de "))
            s += 3;
        add(r, d <= 2 && month_word(r, s, &month) ? "tel" : "ten");
    } else if (q >= r->n || eu_upper(r->t, r->n, q))
        add(r, "ten");
    return r->p + (cross ? 3 : 2);
}

/* Sr., Avda., EE. UU., p. ej., C/, s/n: rows eu_abbr of the letters, stops and slashes without spaces */
static size_t abbreviation_at(reader_t *r) {
    char key[24] = "", best[24] = "";
    size_t q = r->p, used = 0, end = 0, w;
    const char *v;
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || r->t[r->p - 1] == '@' || r->t[r->p - 1] == '/'))
        return 0;
    while (q < r->n && q - r->p < 24 && used + 4 < sizeof(key)) {
        char word[24];
        if ((w = eu_letter(r->t, r->n, q)) != 0) {
            size_t z = eu_word(r->t, r->n, q, word, sizeof(word));
            if (z == q || used + strlen(word) + 2 >= sizeof(key))
                break;
            strcpy(key + used, word);
            used += strlen(word);
            q = z;
        } else if (r->t[q] == '.' || r->t[q] == '/') {
            if (!used || key[used - 1] == '.' || key[used - 1] == '/')
                break;
            key[used++] = r->t[q++];
        } else if (r->l->options & (EU_ELIDES | EU_GERMAN) && r->t[q] == '-' && used && (key[used - 1] == '.' || memchr(key, '-', used)) && is_word(r, q + 1)) {
            key[used++] = r->t[q++]; /* J.-C., c.-à-d. */
            continue;
        } else if (starts(r, q, "\xc2\xaa") || starts(r, q, "\xc2\xba") || (r->l->options & EU_ELIDES && starts(r, q, "\xc2\xb0") && r->t[r->p] != 'C')) {
            key[used++] = r->t[q++];
            key[used++] = r->t[q++];
        } else if (eu_space(r->t, r->n, q) && used && key[used - 1] == '.' && is_word(r, q + eu_space(r->t, r->n, q))) {
            q += eu_space(r->t, r->n, q);
            continue;
        } else
            break;
        key[used] = 0;
        if (!is_word(r, q) && !(is_digit(r, q) && key[used - 1] != '.' && key[used - 1] != '/' && !(r->l->options & EU_ELIDES && used > 1 && key[used - 2] == '\xc2')) && /* n°1 */
            eu_res(r->l, r->e, "eu_abbr", key)) {
            strcpy(best, key);
            end = q;
        }
    }
    if (!end)
        return 0;
    v = eu_res(r->l, r->e, "eu_abbr", best);
    used = strlen(best);
    /* El Niño is no spoon */
    if (r->l->options & EU_GERMAN && !strcmp(best, "el") && r->t[r->p + 1] == 'l')
        return 0;
    /* the U.S. Navy; 3 u.s. */
    if (r->l->options & EU_SOUND_ARTICLES && !strcmp(best, "u.s.") && r->t[r->p] == 'U')
        return 0;
    /* la RDC, en RDC, un joueur congolais (RDC): the country; au RDC, the floor */
    if (r->l->options & EU_ELIDES && !strcmp(best, "rdc") && r->t[r->p] == 'R') {
        char before[8];
        size_t i, b = eu_word_before(r->t, r->p, before, sizeof(before));
        if (b < r->p && (!strcmp(before, "la") || !strcmp(before, "en") || !strcmp(before, "de")))
            return 0;
        for (i = 0; i + 4 <= r->n; ++i)
            if (!memcmp(r->t + i, "ongo", 4))
                return 0;
    }
    /* A.C. Milan, the club; a.C. avanti Cristo */
    if (r->l->options & EU_SOUND_ARTICLES && !strcmp(best, "a.c.") && eu_upper(r->t, r->n, r->p))
        return 0;
    /* a row may ask for what follows: #reading before a number, ^reading before a capital,
       &reading before a Roman numeral */
    if (*v == '#') {
        size_t s = skip_space(r, end);
        /* l'art. L. 1221-19 */
        int code_letter = r->l->options & EU_ELIDES && !strcmp(best, "art.") && s + 2 < r->n && strchr("LRDA", r->t[s]) && r->t[s + 1] == '.' && is_digit(r, skip_space(r, s + 2));
        if (!strcmp(best, "nos")) {
            /* les nos 12 à 18, but nos 3 enfants */
            char before[8];
            eu_word_before(r->t, r->p, before, sizeof(before));
            if (strcmp(before, "les") && strcmp(before, "des") && strcmp(before, "aux"))
                return 0;
        }
        if ((!is_digit(r, s) && !code_letter) || (r->p && eu_digit(r->t[r->p - 1])) ||
            (r->p >= 2 && r->t[r->p - 1] == ' ' && eu_digit(r->t[r->p - 2]) &&
             !(r->l->options & EU_BARE_DATES && (best[0] == 'h' || !strcmp(best, "n."))) && !(r->l->options & EU_GERMAN))) { /* § 433 Abs. 1 */
            /* art. 640 c.p. codice penale, C.P. 123 casella postale */
            char bar[28];
            snprintf(bar, sizeof(bar), "%s|", best);
            if (is_digit(r, s) || !(v = eu_res(r->l, r->e, "eu_abbr", bar)))
                return 0;
            add(r, "t%s", v);
            if (best[used - 1] == '.' && sentence_stops(r, end))
                add(r, ".");
            return end;
        }
        ++v;
    } else if (*v == '%') {
        /* Me Corbin maître, M Dupont, but not il me Dit: a capital here and behind; St-Malo too */
        size_t s = skip_space(r, end);
        if (!eu_upper(r->t, r->n, r->p) || eu_upper(r->t, r->n, r->p + 1) ||
            !(eu_upper(r->t, r->n, s) || (s == end && starts(r, s, "-") && eu_upper(r->t, r->n, s + 1))))
            return 0;
        ++v;
    } else if (*v == '@') {
        /* SpA, but not una spa */
        if (!eu_upper(r->t, r->n, r->p) || !(r->t[end - 1] >= 'A' && r->t[end - 1] <= 'Z'))
            return 0;
        ++v;
    } else if (*v == '&') {
        size_t stop;
        if (!eu_roman(r->t, r->n, skip_space(r, end), &stop))
            return 0;
        ++v;
    } else if (*v == '^') {
        const char *slash = strchr(v, '/');
        size_t stop;
        /* M. le maire, MM. les députés, M. de Villiers, M. et Mme Petit, pl. d'Italie */
        if (r->l->options & EU_ELIDES && best[used - 1] == '.' && (strcmp(best, "m.") || r->t[r->p] == 'M') && eu_space(r->t, r->n, end) &&
            !(r->p >= 2 && eu_digit(r->t[r->p - 2]))) {
            char next[12];
            eu_word(r->t, r->n, skip_space(r, end), next, sizeof(next));
            if (eu_cue_word(r->l, r->e, next, "of") || !strcmp(next, "le") || !strcmp(next, "la") || !strcmp(next, "les") || !strcmp(next, "l") ||
                (*best == 'm' && !strcmp(next, "et"))) {
                add(r, "t%s", v + 1);
                return end;
            }
        }
        /* Silva, M. A. (2018): initials */
        if (r->l->options & EU_ELIDES && !strcmp(best, "m.") && r->p >= 2 && r->t[r->p - 2] == ',' && starts(r, skip_space(r, end) + 1, "."))
            return 0;
        if (r->l->options & EU_ELIDES && best[used - 1] != '.' && used > 1 && eu_upper(r->t, r->n, r->p) && eu_upper(r->t, r->n, r->p + 1))
            return 0; /* BD Astérix, bd Voltaire */
        if (!eu_upper(r->t, r->n, skip_space(r, end)) || (best[used - 1] == '.' && !eu_space(r->t, r->n, end)) ||
            /* cap. IV capitolo, cap. Bellini capitano */
            (r->l->options & EU_SOUND_ARTICLES && eu_roman(r->t, r->n, skip_space(r, end), &stop) && !is_word(r, stop))) {
            /* Al. Santos alameda, al. b) alínea: the row of the small letter ends in a bar */
            char small[28];
            snprintf(small, sizeof(small), "%s|", best);
            if ((!is_word(r, skip_space(r, end)) && r->l->options && !(r->l->options & EU_SOUND_ARTICLES)) || !(v = eu_res(r->l, r->e, "eu_abbr", small)))
                return 0;
            add(r, "t%s", v);
            if ((!r->l->options || r->l->options & EU_SOUND_ARTICLES) && best[used - 1] == '.' && sentence_stops(r, end))
                add(r, ".");
            return end;
        }
        ++v;
        if (slash) {
            /* D. João dom, D. Lourdes dona */
            char name[32], article[16];
            eu_word(r->t, r->n, skip_space(r, end), name, sizeof(name));
            /* a Dep. Iara Nunes, da Gov. Lima: the article before the title tells first */
            eu_word_before(r->t, r->p - (size_t)(r->p && r->t[r->p - 1] == ' '), article, sizeof(article));
            if (eu_cue_word(r->l, r->e, article, "title_feminine") ||
                (!eu_cue_word(r->l, r->e, article, "title_masculine") && eu_gender(r->l, r->e, name) == EU_FEMININE))
                v = slash + 1;
            else {
                add(r, "t%.*s", (int)(slash - v), v);
                return end;
            }
        }
    } else if (*v == '!') {
        /* S. Marco San, S. Stefano Santo, S. Maria Santa, S. Anna Sant'Anna: names of the cue saint */
        size_t s = skip_space(r, end), stop;
        char name[32], gender;
        stop = eu_word(r->t, r->n, s, name, sizeof(name));
        if (stop == s || !eu_upper(r->t, r->n, s) || !eu_cue_word(r->l, r->e, name, "saint"))
            return 0;
        gender = eu_gender(r->l, r->e, name);
        if (strchr("aeiou", name[0])) {
            add(r, "tSant'");
            add(r, "t%.*s", (int)(stop - s), r->t + s);
            return stop;
        }
        add(r, gender == EU_FEMININE ? "tSanta" : eu_one_form(r->l, EU_MASCULINE, name) == 'z' ? "tSanto" : "tSan");
        return end;
    } else if (*v == '~') {
        /* R. das Flores, na R. Augusta, no Lg. Camões; not the initial of R. Moreira */
        size_t s = skip_space(r, end), b = r->p;
        char next[24];
        if (s == end)
            return 0;
        eu_word(r->t, r->n, s, next, sizeof(next));
        while (b && r->t[b - 1] == ' ')
            --b;
        if (!eu_cue_word(r->l, r->e, next, "of") &&
            !(eu_upper(r->t, r->n, s) && (!b || strchr(",(:;/-\n", r->t[b - 1]) || eu_cue_before(r->l, r->e, r->t, r->p, *best == 'l' ? "square" : "street"))))
            return 0;
        ++v;
    }
    add(r, "t%s", v);
    if (best[used - 1] == '.' &&
        (sentence_stops(r, end) ||
         (eu_cue_word(r->l, r->e, best, "abbr_final") && eu_space(r->t, r->n, end) && eu_upper(r->t, r->n, skip_space(r, end)))))
        add(r, ".");
    return end;
}
/* 12,50 €/m²/mois: the second share */
static size_t slash_period(reader_t *r) {
    char w[16];
    const char *v;
    size_t e;
    if (!(r->l->options & EU_ELIDES) || r->t[r->p] != '/' || !r->p || !(eu_letter_before(r->t, r->p) || (unsigned char)r->t[r->p - 1] >= 0x80))
        return 0;
    e = eu_word(r->t, r->n, r->p + 1, w, sizeof(w));
    if (e == r->p + 1 || is_digit(r, e) || starts(r, e, "/") || (starts(r, e, ".") && is_word(r, e + 1)) || strlen(w) < 2 || !(v = eu_res(r->l, r->e, "eu_per", w)) || strncmp(v, "par ", 4))
        return 0;
    if (!eu_letter_before(r->t, r->p))
        add(r, "<");
    add(r, "t%s", v);
    return e;
}
/* H&M, R&D, AT&T: three letters at most */
static size_t joined_letters(reader_t *r) {
    size_t q = r->p, a = 0, b = 0;
    if (q && (eu_letter_before(r->t, q) || eu_digit(r->t[q - 1]) || r->t[q - 1] == '&'))
        return 0;
    while (q + a < r->n && r->t[q + a] >= 'A' && r->t[q + a] <= 'Z')
        ++a;
    if (!a || !starts(r, q + a, "&"))
        return 0;
    q += a + 1;
    while (q + b < r->n && r->t[q + b] >= 'A' && r->t[q + b] <= 'Z')
        ++b;
    if (!b || a + b > 3 || is_word(r, q + b) || is_digit(r, q + b))
        return 0;
    add(r, "l%.*s", (int)a, r->t + r->p);
    add(r, "wand");
    add(r, "l%.*s", (int)b, r->t + q);
    return q + b;
}
/* U.S.A., D.F., C++, C#, mp3, the b) of a list */
static size_t letters_at(reader_t *r) {
    size_t q = r->p, count = 0;
    char word[16], *w = word;
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-_@/.&", r->t[r->p - 1])))
        return 0;
    if (!eu_alpha(r->t[q]))
        return 0;
    if (!is_word(r, q + 1) && q + 1 < r->n) {
        if (starts(r, q + 1, "++") && !is_word(r, q + 3) && !is_digit(r, q + 3)) {
            add(r, "l%c", r->t[q]);
            add(r, "wplus");
            add(r, "wplus");
            return q + 3;
        }
        if (r->t[q + 1] == '#' && !is_word(r, q + 2) && !is_digit(r, q + 2)) {
            add(r, "l%c", r->t[q]);
            add(r, "wsharp");
            return q + 2;
        }
        if (r->t[q + 1] == ')' && (!r->p || space_before(r, r->p) || r->t[r->p - 1] == '\n')) {
            add(r, "l%c", r->t[q]);
            return q + 1;
        }
    }
    /* H₂O, CO₂: letters and small digits below the line */
    {
        size_t z = q, low = 0;
        while (z < r->n && (eu_alpha(r->t[z]) || (starts(r, z, "\xe2\x82") && z + 2 < r->n && (unsigned char)r->t[z + 2] >= 0x80 && (unsigned char)r->t[z + 2] <= 0x89)))
            if (eu_alpha(r->t[z]))
                ++z;
            else
                z += 3, ++low;
        if (low && z - q < 24 && !is_word(r, z) && !is_digit(r, z)) {
            while (q < z)
                if (eu_alpha(r->t[q]))
                    add(r, "l%c", r->t[q++]);
                else {
                    unsigned value = 0;
                    for (; q < z && !eu_alpha(r->t[q]); q += 3)
                        value = value * 10 + ((unsigned char)r->t[q + 2] - 0x80u);
                    add(r, "n%us", value);
                }
            return z;
        }
    }
    while (q + 1 < r->n && r->t[q] >= 'A' && r->t[q] <= 'Z' && r->t[q + 1] == '.' && count + 1 < sizeof(word)) {
        *w++ = r->t[q];
        ++count;
        q += 2;
    }
    if (count >= 2 && !is_word(r, q) && !is_digit(r, q)) {
        *w = 0;
        add(r, "l%s", word);
        if (sentence_stops(r, q))
            add(r, ".");
        return q;
    }
    /* h24, un servizio */
    if (r->l->options & EU_ITALY_NUMBERS && starts(r, r->p, "h24") && !is_word(r, r->p + 3) && !is_digit(r, r->p + 3)) {
        add(r, "wround_clock");
        return r->p + 3;
    }
    /* i7, un processore */
    if (r->t[r->p] >= 'a' && r->t[r->p] <= 'z' && is_digit(r, r->p + 1) && run(r, r->p + 1) <= 2 && !is_word(r, r->p + 1 + run(r, r->p + 1)) &&
        (!r->p || space_before(r, r->p))) {
        size_t d = run(r, r->p + 1);
        add(r, "l%c", r->t[r->p]);
        add(r, r->t[r->p + 1] == '0' ? "d%.*s" : "n%.*ss", (int)d, r->t + r->p + 1);
        return r->p + 1 + d;
    }
    /* mp3, mp4: small letters without a vowel */
    for (q = r->p, count = 0; q < r->n && r->t[q] >= 'a' && r->t[q] <= 'z' && !vowel(r->t[q]); ++q)
        ++count;
    if (count >= 2 && count <= 3 && is_digit(r, q) && run(r, q) <= 2 && !is_word(r, q + run(r, q))) {
        add(r, "l%.*s", (int)count, r->t + r->p);
        add(r, "n%.*ss", (int)run(r, q), r->t + q);
        return q + run(r, q);
    }
    return 0;
}
/* Pérez & Hijos */
static size_t ampersand(reader_t *r) {
    size_t s;
    char next[24];
    if (r->t[r->p] != '&' || !r->p || !space_before(r, r->p) || !eu_space(r->t, r->n, r->p + 1) ||
        !is_word(r, s = skip_space(r, r->p + 1)))
        return 0;
    eu_word(r->t, r->n, s, next, sizeof(next));
    add(r, r->l->joins_changed && r->l->joins_changed(next) ? "wand_before" : "wand");
    return r->p + 1;
}
/* mié. 14, 2 de nov., 14 feb 2025, lun-vie */
static size_t calendar_at(reader_t *r) {
    char w[24];
    const char *v;
    size_t end = eu_word(r->t, r->n, r->p, w, sizeof(w)), z, s;
    if (end == r->p || (r->p && eu_letter_before(r->t, r->p)))
        return 0;
    z = end + (end < r->n && r->t[end] == '.');
    s = skip_space(r, z);
    /* abril/2025 */
    if (r->l->options & EU_MONTH_YEAR && end < r->n && r->t[end] == '/' && run(r, end + 1) == 4 && !is_word(r, end + 5)) {
        unsigned m;
        for (m = 1; m <= 12; ++m) {
            char number[4];
            snprintf(number, sizeof(number), "%u", m);
            if ((v = eu_res(r->l, r->e, "eu_month", number)) != NULL && !strcmp(v, w)) {
                add(r, "m%u", m);
                add(r, "wdate_of");
                add(r, "n%.4ss", r->t + end + 1);
                return end + 5;
            }
        }
    }
    if ((v = eu_res(r->l, r->e, "eu_month_abbr", w)) != NULL) {
        size_t b = r->p;
        /* dez/2026, jan/25 */
        if (r->l->options & EU_MONTH_YEAR && z == end && z < r->n && r->t[z] == '/' && (run(r, z + 1) == 4 || run(r, z + 1) == 2)) {
            size_t year = run(r, z + 1), stop = z + 1 + year;
            if (!is_word(r, stop) && !(stop < r->n && r->t[stop] == '/')) {
                add(r, "m%s", v);
                add(r, "wdate_of");
                add(r, "n%us", full_year(r->t + z + 1, year));
                return stop;
            }
        }
        int dated = b && (eu_digit(r->t[b - 1]) || (b >= 2 && r->t[b - 1] == ' ' && eu_digit(r->t[b - 2])) ||
                          ((r->t[b - 1] == '-' || r->t[b - 1] == '/') && b >= 2 && eu_digit(r->t[b - 2])));
        if (!dated && eu_cue_before(r->l, r->e, r->t, b, "of")) {
            char of[8];
            size_t q = eu_word_before(r->t, b, of, sizeof(of));
            dated = q >= 2 && eu_digit(r->t[q - 2]);
        }
        if (!dated && z > end && is_digit(r, s) && run(r, s) == 4)
            dated = 1;
        if (r->l->options & EU_ELIDES && eu_before(r->t, b, "1er|1\xe1\xb5\x89\xca\xb3"))
            dated = 1; /* 1er janv. */
        if (dated) {
            add(r, "m%s", v);
            if (z > end && sentence_stops(r, z))
                add(r, ".");
            return z;
        }
    }
    /* un jeu de cartes: the short day has its stop, a number or a dash behind it */
    if (r->l->options & EU_ELIDES && !strcmp(w, "jeu") && z == end && !is_digit(r, s) && !dash(r, z))
        return 0;
    if ((v = eu_res(r->l, r->e, "eu_weekday_abbr", w)) != NULL) {
        size_t d = dash(r, z), q = d ? skip_space(r, z + d) : s, e2;
        char second[24];
        if (z > end && is_digit(r, s)) {
            /* un jeu. 3 joueurs: jeu and mer are words, so a month must follow the day */
            unsigned month;
            if (r->l->options & EU_ELIDES && (!strcmp(w, "jeu") || !strcmp(w, "mer")) && !month_word(r, skip_space(r, s + run(r, s)), &month) &&
                !(run(r, s) <= 2 && (starts(r, s + run(r, s), "/") || starts(r, s + run(r, s), " janv") || starts(r, s + run(r, s), " f\xc3\xa9vr") || starts(r, s + run(r, s), " avr.") ||
                                     starts(r, s + run(r, s), " juil.") || starts(r, s + run(r, s), " sept.") || starts(r, s + run(r, s), " oct.") || starts(r, s + run(r, s), " nov.") || starts(r, s + run(r, s), " d\xc3\xa9" "c."))))
                return 0;
            add(r, "t%s", v);
            return z;
        }
        if (r->l->options & EU_BARE_DATES && !d) {
            unsigned month;
            size_t day = run(r, s);
            /* sab 21 giugno; dal lun. al ven. */
            char next[16];
            eu_word(r->t, r->n, s, next, sizeof(next));
            if ((z == end && s > z && day && day <= 2 && (month_word(r, skip_space(r, s + day), &month) || dash(r, s + day))) ||
                (z == end && s > z && is_word(r, s) && eu_cue_word(r->l, r->e, next, "weekday_after")) ||
                (z > end && (r->l->options & EU_ELIDES ? strcmp(w, "jeu") && strcmp(w, "mer") && eu_cue_before(r->l, r->e, r->t, r->p, "weekday_before") /* le jeu. */
                                                       : sentence_stops(r, z) || eu_cue_before(r->l, r->e, r->t, r->p, "weekday_before")))) {
                add(r, "t%s", v);
                if (z > end && sentence_stops(r, z))
                    add(r, ".");
                return z;
            }
            if (z == end || s == z)
                return 0;
        }
        e2 = eu_word(r->t, r->n, q, second, sizeof(second));
        if (e2 > q && (d || eu_cue_word(r->l, r->e, second, "to"))) {
            const char *v2;
            if (!d) {
                q = skip_space(r, e2);
                e2 = eu_word(r->t, r->n, q, second, sizeof(second));
            }
            v2 = eu_res(r->l, r->e, "eu_weekday_abbr", second);
            if (v2 && e2 > q) {
                if (r->l->options & EU_FROM_TO && !eu_cue_before(r->l, r->e, r->t, r->p, "from_day"))
                    add(r, "wfrom");
                add(r, "t%s", v);
                add(r, "wto");
                add(r, "t%s", v2);
                z = e2 + (e2 < r->n && r->t[e2] == '.');
                if (z > e2 && sentence_stops(r, z))
                    add(r, ".");
                return z;
            }
        }
    }
    return 0;
}
static int capitals_at(const reader_t *r, size_t p, size_t *end);
static int plural(const char *word) {
    size_t n = strlen(word);
    return n && word[n - 1] == 's';
}
/* The event a Roman numeral that ends at `end` counts: XVI secolo, or through its partner in
   il XVI e il XVII secolo. */
static char roman_event(const reader_t *r, size_t end, int depth, char *noun, size_t cap) {
    size_t s = skip_space(r, end), e, stop;
    char w[40];
    if (depth > 3 || (s == end && !dash(r, end)))
        return 0;
    if (dash(r, s)) {
        s = skip_space(r, s + dash(r, s));
        return eu_roman(r->t, r->n, s, &stop) ? roman_event(r, stop, depth + 1, noun, cap) : 0;
    }
    e = eu_word(r->t, r->n, s, w, sizeof(w));
    if (e == s)
        return 0;
    if (eu_cue_word(r->l, r->e, w, "event")) {
        char g = eu_gender(r->l, r->e, w);
        snprintf(noun, cap, "%s", w);
        return g == EU_FEMININE ? EU_FEMININE : EU_MASCULINE;
    }
    if (!eu_cue_word(r->l, r->e, w, "and") && !eu_cue_word(r->l, r->e, w, "or") && !eu_cue_word(r->l, r->e, w, "to"))
        return 0;
    s = skip_space(r, e);
    if (eu_roman(r->t, r->n, s, &stop))
        return roman_event(r, stop, depth + 1, noun, cap);
    e = eu_word(r->t, r->n, s, w, sizeof(w));
    if (e == s || (!eu_cue_word(r->l, r->e, w, "article") && strcmp(w, "l") && strcmp(w, "all")))
        return 0;
    if (starts(r, e, "'"))
        ++e;
    s = skip_space(r, e);
    return eu_roman(r->t, r->n, s, &stop) ? roman_event(r, stop, depth + 1, noun, cap) : 0;
}
/* The label a numeral stands behind, also as the second one: secoli XVI e XVII, capitoli IV-VI */
static size_t roman_label_end(const reader_t *r, size_t p) {
    size_t q = p, b, first, stop, turn;
    char w[24];
    for (turn = 0; turn < 3; ++turn) {
        b = q;
        if (b && r->t[b - 1] == '-')
            --b;
        else if (b >= 3 && dash(r, b - 3) == 3)
            b -= 3;
        else if (b >= 2 && r->t[b - 1] == ' ' && r->t[b - 2] == ',')
            b -= 2;
        else {
            b = eu_word_before(r->t, q, w, sizeof(w));
            if (b == q || (!eu_cue_word(r->l, r->e, w, "and") && !eu_cue_word(r->l, r->e, w, "to")))
                return q;
            if (b && r->t[b - 1] == ' ')
                --b;
        }
        for (first = b; first && r->t[first - 1] && strchr("IVXLCDM", r->t[first - 1]); --first)
            ;
        if (first == b || !eu_roman(r->t, r->n, first, &stop))
            return q;
        q = first;
    }
    return q;
}
/* Italian: XIX secolo diciannovesimo, Luigi XIV quattordicesimo, Elisabetta I prima, titolo V quinto, but
   Rocky IV quattro, via XX Settembre venti */
static size_t roman_ordinal(reader_t *r) {
    size_t end, b, s, label;
    char before[40], noun[40] = "", g;
    unsigned value = eu_roman(r->t, r->n, r->p, &end), month;
    size_t width = end - r->p;
    int big;
    if (!value || (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || r->t[r->p - 1] == '.' || r->t[r->p - 1] == '\'')))
        return 0;
    if (end < r->n && r->t[end] == '.' && end + 1 < r->n && is_word(r, end + 1))
        return 0;
    big = strcspn(r->t + r->p, "LCDM") < width;
    s = skip_space(r, end);
    if (s > end && eu_upper(r->t, r->n, s) && value <= 31 && month_word(r, s, &month)) {
        add(r, value == 1 ? "o1m" : "n%us", value);
        return end;
    }
    b = eu_word_before(r->t, r->p, before, sizeof(before));
    if ((g = roman_event(r, end, 0, noun, sizeof(noun))) != 0) {
        /* I congressi: the article */
        if (value == 1 && noun[strlen(noun) - 1] == 'i')
            return 0;
        add(r, "o%u%c", value, g);
        return end;
    }
    /* tra il IV secolo a.C. e il II d.C. */
    if (starts(r, s, "a.C.") || starts(r, s, "d.C.") || starts(r, s, "a. C.") || starts(r, s, "d. C.")) {
        add(r, "o%um", value);
        return end;
    }
    label = roman_label_end(r, r->p);
    if (eu_cue_before(r->l, r->e, r->t, label, "century")) {
        add(r, "o%um", value);
        return end;
    }
    if (eu_cue_before(r->l, r->e, r->t, label, "roman_part")) {
        char w[24];
        size_t q = label;
        while (q && (r->t[q - 1] == ' ' || r->t[q - 1] == '.'))
            --q;
        eu_word_before(r->t, q, w, sizeof(w));
        add(r, "o%u%c", value, eu_gender(r->l, r->e, w) == EU_FEMININE ? 'f' : 'm');
        return end;
    }
    if (eu_cue_before(r->l, r->e, r->t, label, "roman_label")) {
        if (width == 1 && big) /* Serie C, Serie D: a letter */
            return 0;
        add(r, "n%us", value);
        return end;
    }
    if (width >= 4 && value >= 1000 && value <= 2100) {
        add(r, "n%us", value);
        return end;
    }
    if (b == r->p || !eu_upper(r->t, r->n, b) || strlen(before) < 3 || eu_cue_word(r->l, r->e, before, "no_noun") || (big && width < 3))
        return 0;
    /* Pio X, Carlo V, but Malcolm X, GTA V and Serie X keep a letter */
    if (width == 1 && value > 1 && !eu_cue_word(r->l, r->e, before, "monarch"))
        return 0;
    {
        size_t stop;
        if (capitals_at(r, b, &stop) && stop - b > 2 && width < 3)
            return 0; /* CHI VI ACCOMPAGNA */
    }
    add(r, eu_cue_word(r->l, r->e, before, "title") ? "n%us" : eu_gender(r->l, r->e, before) == EU_FEMININE ? "o%uf" : "o%um", value);
    return end;
}
/* siglo XXI, Felipe VI, capítulo IV, XIV Congreso, MCMXXII */
static size_t roman_at(reader_t *r) {
    size_t end, b, s, z;
    char before[40], after[40], g;
    unsigned value = eu_roman(r->t, r->n, r->p, &end), most = r->l->roman_ordinal_most;
    int cardinal = 0, capital;
    if (r->l->options & EU_ORDINAL_SIGN)
        return roman_ordinal(r);
    if (!value || (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || r->t[r->p - 1] == '.')))
        return 0;
    if (end < r->n && r->t[end] == '.' && end + 1 < r->n && is_word(r, end + 1))
        return 0;
    b = eu_word_before(r->t, r->p, before, sizeof(before));
    if (r->l->options & EU_ELIDES) {
        /* Louis XIV et Louis XV, Louis XV et XVI; Malcolm X keeps its letter */
        size_t label = roman_label_end(r, r->p);
        if (label < r->p) {
            b = eu_word_before(r->t, label, before, sizeof(before));
            if (eu_cue_word(r->l, r->e, before, "roman_label") || eu_cue_word(r->l, r->e, before, "monarch")) {
                add(r, "n%ur", value);
                return end;
            }
        }
        if (end - r->p == 1 && value > 1 && !eu_cue_word(r->l, r->e, before, "monarch") && !eu_cue_word(r->l, r->e, before, "roman_label") &&
            !eu_cue_before(r->l, r->e, r->t, r->p, "roman_label"))
            return 0;
    } else
    if (dash(r, r->p >= 3 ? r->p - 3 : 0) == 3 || (r->p && r->t[r->p - 1] == '-') || eu_cue_word(r->l, r->e, before, "and") ||
        eu_cue_word(r->l, r->e, before, "to")) {
        /* siglos XVIII y XIX, XV-XVI: the numeral before it decides */
        size_t q = b == r->p ? r->p - (r->t[r->p - 1] == '-' ? 1 : 3) : b, first, stop;
        if (q && r->t[q - 1] == ' ')
            --q;
        for (first = q; first && strchr("IVXLC", r->t[first - 1]) && r->t[first - 1]; --first)
            ;
        if (first < q && eu_roman(r->t, r->n, first, &stop) && eu_cue_before(r->l, r->e, r->t, first, "century"))
            snprintf(before, sizeof(before), "=");
    }
    if (*before == '=' || eu_cue_before(r->l, r->e, r->t, r->p, "century")) {
        if (value <= most)
            add(r, "o%um", value);
        else
            add(r, "n%us", value);
        /* siglos XVI-XVII */
        if (dash(r, end)) {
            size_t stop;
            unsigned second = eu_roman(r->t, r->n, end + dash(r, end), &stop);
            if (second) {
                add(r, "wto");
                add(r, second <= most ? "o%um" : "n%us", second);
                return stop;
            }
        }
        return end;
    }
    /* art. 121, § 2º, II: an item of a law */
    if (r->p >= 2 && r->t[r->p - 1] == ' ' && r->t[r->p - 2] == ',' && eu_cue_near(r->l, r->e, r->t, r->n, "law_article")) {
        add(r, "n%us", value);
        return end;
    }
    if ((eu_cue_word(r->l, r->e, before, "roman_label") || eu_cue_before(r->l, r->e, r->t, r->p, "roman_label")) &&
        (strcspn(r->t + r->p, "LCDM") >= end - r->p || eu_cue_near(r->l, r->e, r->t, r->n, "law_article") || (end - r->p > 2 && strspn(r->t + r->p, "XL") < end - r->p))) {
        add(r, "n%us", value);
        return end;
    }
    if (end - r->p >= 4 && value >= 1000 && value <= 2100) {
        add(r, "n%us", value);
        return end;
    }
    /* the letters of names, sizes and plans are no numerals: C, D, L, M, XL */
    if (strcspn(r->t + r->p, "LCDM") < end - r->p)
        return 0;
    s = skip_space(r, end);
    z = eu_word(r->t, r->n, s, after, sizeof(after));
    capital = b < r->p && eu_upper(r->t, r->n, b);
    if (capital && !eu_cue_word(r->l, r->e, before, "no_noun") && strlen(before) > 2) {
        const char *known = eu_res(r->l, r->e, "eu_gender", before);
        /* Geza II, Agripa II: the ending of a name does not tell its gender */
        g = known ? *known : EU_MASCULINE;
        /* Felipe II, el rey Geza II, Herman II de Suabia; but Gloster III, Seneca V, the numbers of works and machines */
        if (eu_res(r->l, r->e, "eu_cue", "monarch") && !eu_cue_word(r->l, r->e, before, "monarch") && !eu_cue_near(r->l, r->e, r->t, r->n, "ruler") &&
            !(z > s && eu_cue_word(r->l, r->e, after, "of") && eu_upper(r->t, r->n, skip_space(r, z)))) {
            /* Glenn V. Cunningham, WrestleMania X-Seven, Series X/S: a letter */
            if (end - r->p == 1 && end < r->n && (strchr("-/", r->t[end]) || (r->t[end] == '.' && (starts(r, end + 1, ",") || eu_upper(r->t, r->n, skip_space(r, end + 1))))))
                return 0;
            add(r, "n%us", value);
            return end;
        }
        if (value <= most)
            add(r, "o%u%c", value, g == EU_FEMININE ? 'f' : 'm');
        else
            cardinal = 1;
        if (cardinal)
            add(r, "n%us", value);
        return end;
    }
    /* Carlos I de España fue también V de Alemania */
    if (z > s && s > end && value <= most && eu_cue_word(r->l, r->e, after, "of") && end - r->p < 4 &&
        eu_upper(r->t, r->n, skip_space(r, z)) && b < r->p) {
        add(r, "o%um", value);
        return end;
    }
    if (z > s && s > end && (eu_upper(r->t, r->n, s) || eu_cue_word(r->l, r->e, after, "event")) && (g = eu_gender(r->l, r->e, after)) != 0) {
        add(r, "o%u%c", value, plural(after) ? (g == EU_FEMININE ? 'q' : 'p') : g == EU_FEMININE ? 'f' : 'M');
        return end;
    }
    return 0;
}
static int vowel(char c) {
    return strchr("aeiou", c) != NULL && c;
}
/* OTAN, IVA read as words; DNI, ITV, UE by their letters. */
static int sayable(const char *w, size_t n, int strict) {
    static const char *const onsets[] = {"bl", "br", "cl", "cr", "dr", "fl", "fr", "gl", "gr", "pl", "pr", "tr", "ch", "ll"};
    size_t i, first = 0, last = 0, longest = 0, now = 0;
    if (n < 3)
        return 0;
    while (first < n && !vowel(w[first]))
        ++first;
    while (last < n && !vowel(w[n - 1 - last]))
        ++last;
    for (i = 0; i < n; ++i) {
        now = vowel(w[i]) ? 0 : now + 1;
        longest = now > longest ? now : longest;
    }
    if (first == n || last > 1 || first > 2 || longest > 2)
        return 0;
    for (i = first; strict && i + 2 < n - last; ++i)
        if (!vowel(w[i]) && !vowel(w[i + 1]) && !strchr("lmnrs", w[i])) {
            size_t k;
            for (k = 0; k < sizeof(onsets) / sizeof(*onsets) && strncmp(w + i, onsets[k], 2); ++k)
                ;
            if (k == sizeof(onsets) / sizeof(*onsets))
                return 0;
        }
    if (first == 2) {
        for (i = 0; i < sizeof(onsets) / sizeof(*onsets); ++i)
            if (!strncmp(w, onsets[i], 2))
                return 1;
        return 0;
    }
    return 1;
}
/* posti C e D: the letter before and a word the cue letter knows before that */
static int listed_letter(const reader_t *r, size_t b, const char *joint) {
    char w[24];
    size_t one = b, turn;
    if (*joint && !eu_cue_word(r->l, r->e, joint, "and") && !eu_cue_word(r->l, r->e, joint, "or"))
        return 0;
    for (turn = 0; turn < 5; ++turn) {
        size_t back = one >= 1 && r->t[one - 1] == ' ' ? 1 : 0;
        if (one >= 3 && back && r->t[one - 2] == ',')
            back = 2;
        if (one < back + 2 || !back || r->t[one - back - 1] < 'A' || r->t[one - back - 1] > 'Z' || r->t[one - back - 2] != ' ')
            return 0;
        one -= back + 1;
        if (eu_word_before(r->t, one, w, sizeof(w)) < one && eu_cue_word(r->l, r->e, w, "letter"))
            return 1;
    }
    return 0;
}
static int capitals_at(const reader_t *r, size_t p, size_t *end) {
    size_t q = p;
    while (q < r->n && r->t[q] >= 'A' && r->t[q] <= 'Z')
        ++q;
    *end = q;
    return q > p && !is_word(r, q);
}
/* A-6, IB3166, B12, CO2, X7K2QM, SN-40519, USB-C, pH */
static size_t code_at(reader_t *r) {
    size_t q = r->p, letters, z, s, turns = 0, i;
    char low[16], w[24];
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-_@/.", r->t[r->p - 1])) &&
        !(r->l->options & EU_GERMAN && r->p > 1 && r->t[r->p - 1] == '/' && eu_digit(r->t[r->p - 2])) && /* A7/A1 */
        !(r->l->options & EU_ELIDES && r->t[r->p - 1] == '-' && eu_letter_before(r->t, r->p - 1) && capitals_at(r, r->p, &z) && z - r->p > 1)) /* PSG-OM */
        return 0;
    if (starts(r, q, "pH") && !is_word(r, q + 2)) {
        add(r, "lph");
        return q + 2;
    }
    while (q < r->n && r->t[q] >= 'A' && r->t[q] <= 'Z')
        ++q;
    letters = q - r->p;
    if (!letters || is_word(r, q))
        return 0;
    /* several turns of letters and digits: a locator */
    for (z = r->p; z < r->n && (eu_digit(r->t[z]) || (r->t[z] >= 'A' && r->t[z] <= 'Z')); ++z)
        if (z > r->p && eu_digit(r->t[z]) != eu_digit(r->t[z - 1]))
            ++turns;
    if (turns >= 2 && !is_word(r, z) && z - r->p >= 4) {
        for (i = r->p; i < z; ++i)
            if (eu_digit(r->t[i]))
                add(r, "d%c", r->t[i]);
            else
                add(r, "l%c", r->t[i]);
        return z;
    }
    s = q + (q < r->n && r->t[q] == '-');
    if (q < r->n && r->t[q] == '+' && is_digit(r, q + 1) && (letters == 3)) {
        for (i = 0; i < letters; ++i)
            low[i] = (char)(r->t[r->p + i] | 0x20);
        low[i] = 0;
        if (eu_cue_word(r->l, r->e, low, "offset")) {
            add(r, "l%s", low);
            add(r, "wplus");
            add(r, "n%.*ss", (int)run(r, q + 1), r->t + q + 1);
            return q + 1 + run(r, q + 1);
        }
    }
    if (is_digit(r, s)) {
        size_t d = run(r, s);
        z = s + d;
        if (is_word(r, z) && !(z < r->n && r->t[z] >= 'A' && r->t[z] <= 'Z' && !is_word(r, z + 1)))
            return 0;
        for (i = 0; i < letters && i + 1 < sizeof(low); ++i)
            low[i] = (char)(r->t[r->p + i] | 0x20);
        low[i] = 0;
        if (letters > 6)
            return 0;
        /* UTC-5 */
        if (eu_cue_word(r->l, r->e, low, "offset") && (s > q || z < r->n)) {
            add(r, "l%s", low);
            add(r, s > q ? "wminus" : "wplus");
            add(r, "n%.*ss", (int)d, r->t + s);
            return z;
        }
        if (letters >= 4 && sayable(low, letters, r->l->options & EU_STRICT_SYLLABLES))
            add(r, "t%.*s", (int)letters, r->t + r->p);
        else
            add(r, "l%.*s", (int)letters, r->t + r->p);
        if (r->l->options & EU_FRANCE_NUMBERS) {
            code_piece(r, s, d);
            /* A350-900 */
            if (starts(r, z, "-") && run(r, z + 1) == 3 && !is_word(r, z + 4) && !(z + 5 < r->n && strchr(".,:/-", r->t[z + 4]) && is_digit(r, z + 5))) {
                code_piece(r, z + 1, 3);
                return z + 4;
            }
            /* PM2.5 */
            if (starts(r, z, ".") && run(r, z + 1) == 1 && !is_word(r, z + 2) && !starts(r, z + 2, ".")) {
                add(r, "wdot");
                add(r, "n%cs", r->t[z + 1]);
                return z + 2;
            }
        } else if (d >= 4 || r->t[s] == '0')
            add(r, "d%.*s", (int)d, r->t + s);
        else
            add(r, "n%.*ss", (int)d, r->t + s);
        if (is_word(r, z)) {
            add(r, "l%c", r->t[z]);
            ++z;
        }
        return z;
    }
    if (letters == 1 && q < r->n && r->t[q] == '-' && eu_roman(r->t, r->n, q + 1, &z)) {
        /* N-IV */
        add(r, "l%c", r->t[r->p]);
        add(r, "n%us", eu_roman(r->t, r->n, q + 1, &z));
        return z;
    }
    if (letters == 1) {
        /* plan B, vitamina C, 2.º B; not an initial (C. Ruiz) nor the word A, Y, O */
        size_t b = eu_word_before(r->t, r->p, w, sizeof(w));
        /* vitamine A, B e C */
        if (b == r->p && r->l->options & EU_LATER && r->p >= 2 && r->t[r->p - 2] == ',' && !(q < r->n && strchr(".'", r->t[q]) && is_word(r, skip_space(r, q + 1))) &&
            listed_letter(r, r->p, "")) {
            add(r, "l%c", r->t[r->p]);
            return q;
        }
        if (b == r->p || (q < r->n && r->t[q] == '.' && !sentence_stops(r, q + 1)) || (q < r->n && r->t[q] == '\'') || (r->l->options & EU_ELIDES && starts(r, q, "\xe2\x80\x99")))
            return 0;
        if (eu_cue_word(r->l, r->e, w, "letter") || (r->l->options & EU_LATER && listed_letter(r, b, w)) ||
            (!strchr("AEOYUI", r->t[r->p]) && !eu_upper(r->t, r->n, b) && !eu_roman(r->t, r->n, r->p, &z))) {
            add(r, "l%c", r->t[r->p]);
            return q;
        }
        return 0;
    }
    if (letters <= 6) {
        size_t next, e2, hy = 0;
        const char *v;
        for (i = 0; i < letters; ++i)
            low[i] = (char)(r->t[r->p + i] | 0x20);
        low[i] = 0;
        /* a line in capitals is words (PROHIBIDO EL PASO) */
        next = skip_space(r, q);
        if (next > q && capitals_at(r, next, &e2) && e2 - next > 2 && !eu_res(r->l, r->e, "eu_acronym", low))
            return 0;
        {
            size_t b = eu_word_before(r->t, r->p, w, sizeof(w));
            if (b < r->p && strlen(w) > 2 && eu_upper(r->t, r->n, b) && capitals_at(r, b, &e2) && e2 - b > 2 &&
                !eu_res(r->l, r->e, "eu_acronym", low))
                return 0;
        }
        v = eu_res(r->l, r->e, "eu_acronym", low);
        if (v && strcmp(v, "letters")) {
            if (!strcmp(v, "word"))
                return 0;
            add(r, "t%s", v);
            return q;
        }
        if (!v && sayable(low, letters, r->l->options & EU_STRICT_SYLLABLES))
            return 0;
        if (q < r->n && r->t[q] == '-' && capitals_at(r, q + 1, &e2) && e2 - q == 2)
            hy = 2;
        add(r, "l%.*s", (int)letters, r->t + r->p);
        if (hy)
            add(r, "l%c", r->t[q + 1]);
        return q + hy;
    }
    return 0;
}

/* ---- addresses, tags and files: read from the written form (say.c) ---- */

static int net_char(char c) {
    return eu_digit(c) || eu_alpha(c) || (c && strchr("._%+-@/:#~?=&", c) != NULL);
}
static size_t net_at(const reader_t *r, const char **mode) {
    size_t p = r->p, q = p, i, at = 0, dots = 0, slash = 0, label, letters = 0;
    char key[16];
    if (p && (eu_letter_before(r->t, p) || eu_digit(r->t[p - 1]) || strchr("@/._-", r->t[p - 1])))
        return 0;
    while (q < r->n && net_char(r->t[q]))
        ++q;
    while (q > p && strchr(".,:;?!-", r->t[q - 1]))
        --q;
    if ((q - p < 3 || is_word(r, q)) && !(r->t[p] == '#' && is_word(r, p + 1))) /* #Fête */
        return 0;
    for (i = p; i < q; ++i) {
        if (r->t[i] == '@' && !at)
            at = i + 1;
        if (r->t[i] == '/' && !slash)
            slash = i;
        letters += (size_t)eu_alpha(r->t[i]);
    }
    if (!letters)
        return 0;
    *mode = "net";
    if (r->t[p] == '@')
        return at == p + 1 && (eu_alpha(r->t[p + 1]) || r->t[p + 1] == '_') ? q : 0;
    if (r->t[p] == '#') {
        /* a tag may have accents (#Música) */
        for (q = p + 1; q < r->n && (is_word(r, q) || eu_digit(r->t[q]) || r->t[q] == '_'); q += is_word(r, q) ? eu_letter(r->t, r->n, q) : 1)
            ;
        *mode = "tag";
        return q > p + 2 && is_word(r, p + 1) ? q : 0;
    }
    if (at)
        return memchr(r->t + at, '.', q - at) ? q : 0;
    if (starts(r, p, "http://") || starts(r, p, "https://") || starts(r, p, "ftp://") || starts(r, p, "www."))
        return q;
    label = slash ? slash : q;
    for (i = p; i < label; ++i)
        if (!eu_alpha(r->t[i]) && !eu_digit(r->t[i]) && !strchr(".-_", r->t[i]))
            return 0;
        else
            dots += r->t[i] == '.';
    /* usuario_01 */
    if (!dots)
        return !slash && memchr(r->t + p, '_', q - p) && r->t[p] != '_' && r->t[q - 1] != '_' ? q : 0;
    for (i = label; i > p && r->t[i - 1] != '.'; --i)
        ;
    if (label - i < 2 || label - i >= sizeof(key))
        return 0;
    memcpy(key, r->t + i, label - i);
    key[label - i] = 0;
    for (at = 0; key[at]; ++at)
        key[at] = (char)(key[at] >= 'A' && key[at] <= 'Z' ? key[at] | 0x20 : key[at]);
    if (r->t[p] == '.')
        return i == p + 1 && !slash && (eu_res(r->l, r->e, "eu_tld", key) || eu_res(r->l, r->e, "eu_file", key)) ? q : 0;
    if (eu_res(r->l, r->e, "eu_tld", key))
        return q;
    return !slash && eu_res(r->l, r->e, "eu_file", key) ? q : 0;
}

/* ---- the order ---- */

static size_t finish(const ttf_european_t *l, const ttf_pack_input_t *in, ttf_semantic_t *s, reader_t *r, size_t end,
                     const char *mode) {
    size_t count = 0, cut = r->g.n;
    char whole[2 * TTF_IR_VALUE_SIZE + 8];
    if (r->g.bad || end <= r->p)
        return 0;
    /* C/Mayor calle Mayor, x2: a reading next to a letter keeps a space */
    snprintf(whole, sizeof(whole), "%s%s%s",
             r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || r->t[r->p - 1] == ')') ? "<|" : "", r->g.v,
             is_word(r, end) || is_digit(r, end) || starts(r, end, "(") ? ">|" : "");
    cut = strlen(whole);
    if (cut >= sizeof(s->value)) {
        for (cut = sizeof(s->value) - 1; cut && whole[cut - 1] != '|'; --cut)
            ;
        if (!cut || strlen(whole + cut) >= sizeof(s->secondary))
            return 0;
    }
    while (in->index + count < in->token_count && in->tokens[in->index + count].begin < end)
        ++count;
    snprintf(s->value, sizeof(s->value), "%.*s", (int)cut, whole);
    snprintf(s->secondary, sizeof(s->secondary), "%s", whole + cut);
    snprintf(s->rule, sizeof(s->rule), "%s.%s", l->prefix, mode);
    snprintf(s->unit, sizeof(s->unit), "@%s-%s", l->prefix, mode);
    snprintf(s->source_lang, sizeof(s->source_lang), "%s", l->tag);
    s->input_end = end;
    s->type = TTF_SEM_COUNTER;
    return count;
}
/* The number closes a clause behind a verb, and the number before it counted a feminine noun. */
static int left_out(const reader_t *r, size_t end) {
    char w[40];
    size_t b = eu_word_before(r->t, r->p, w, sizeof(w)), q;
    int joined = eu_cue_word(r->l, r->e, w, "and") || eu_cue_word(r->l, r->e, w, "or");
    /* 200 vagas para motoristas e 300 para cozinheiras; not 2 horas e 30 para */
    if (end < r->n && r->t[end] == ' ') {
        size_t s = end + 1;
        char next[24];
        if (!joined || eu_word(r->t, r->n, s, next, sizeof(next)) == s || !eu_cue_word(r->l, r->e, next, "left_out"))
            return 0;
    } else if (joined)
        return 0;
    if (b == r->p || (!joined && (eu_cue_word(r->l, r->e, w, "no_noun") || eu_cue_word(r->l, r->e, w, "label") || eu_upper(r->t, r->n, b) ||
                                  eu_gender(r->l, r->e, w) || eu_res(r->l, r->e, "eu_month", w))))
        return 0;
    for (q = b; q; --q)
        if (eu_digit(r->t[q - 1])) {
            size_t s = q + eu_space(r->t, r->n, q);
            return s > q && eu_word(r->t, r->n, s, w, sizeof(w)) > s && !eu_cue_word(r->l, r->e, w, "no_noun") &&
                   strcmp(w, "horas") && w[strlen(w) - 1] == 's' && eu_gender(r->l, r->e, w) == EU_FEMININE;
        }
    return 0;
}
/* de maio after a day, or a 15 de junho */
static int month_after(const reader_t *r, size_t q) {
    char w[24], key[4];
    size_t s = skip_space(r, q), e = eu_word(r->t, r->n, s, w, sizeof(w)), turn;
    unsigned m;
    if (r->l->options & EU_BARE_DATES)
        return s > q && month_word(r, s, &m) != 0;
    for (turn = 0; turn < 2; ++turn) {
        if (s == q || e == s)
            return 0;
        if (eu_cue_word(r->l, r->e, w, "of"))
            break;
        if (turn || !(eu_cue_word(r->l, r->e, w, "to") || eu_cue_word(r->l, r->e, w, "and")))
            return 0;
        s = skip_space(r, e);
        if (!run(r, s) || run(r, s) > 2)
            return 0;
        q = s + run(r, s);
        s = skip_space(r, q);
        e = eu_word(r->t, r->n, s, w, sizeof(w));
    }
    s = skip_space(r, e);
    if (s == e || eu_word(r->t, r->n, s, w, sizeof(w)) == s)
        return 0;
    for (m = 1; m <= 12; ++m) {
        const char *v;
        snprintf(key, sizeof(key), "%u", m);
        if ((v = eu_res(r->l, r->e, "eu_month", key)) != NULL && !strcmp(v, w))
            return 1;
    }
    return 0;
}
/* A number on its own: codes digit by digit, else a cardinal that agrees with its noun. */
/* The st, nd, rd or th of 1st, 42nd, 73rd, 11th at q, behind the figures */
static int english_ordinal(const reader_t *r, size_t q) {
    static const char *const ending[] = {"th", "st", "nd", "rd"};
    char last = q ? r->t[q - 1] : 0;
    int teen = q >= 2 && r->t[q - 2] == '1';
    size_t i = !teen && last >= '1' && last <= '3' ? (size_t)(last - '0') : 0;
    return starts(r, q, ending[i]) && !is_word(r, q + 2) && !is_digit(r, q + 2);
}
static size_t number_at(reader_t *r) {
    eu_number_t a;
    size_t digits, z;
    unsigned power;
    int negative;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a))
        return 0;
    digits = strlen(a.whole);
    if ((z = power_at(r, a.end, &power, &negative)) != 0) {
        put_number(r, &a, EU_ALONE);
        put_power(r, power, negative);
        return z;
    }
    /* 90+3 */
    if (!a.mark && a.end + 1 < r->n && r->t[a.end] == '+' && is_digit(r, a.end + 1)) {
        size_t w = run(r, a.end + 1);
        add(r, "n%ss", a.whole);
        add(r, "wplus");
        add(r, "n%.*ss", (int)w, r->t + a.end + 1);
        return a.end + 1 + w;
    }
    if (is_word(r, a.end)) {
        /* 3a, 12b: letters that are no unit */
        size_t q = a.end, count = 0;
        while (q < r->n && eu_alpha(r->t[q]))
            ++q, ++count;
        if (is_word(r, q) || is_digit(r, q) || count > 2 || a.mark || english_ordinal(r, a.end))
            return 0;
        put_number(r, &a, EU_ALONE);
        add(r, "l%.*s", (int)count, r->t + a.end);
        return q;
    }
    /* 01 settembre, 05 marzo */
    if (r->l->options & EU_BARE_DATES && a.zero_led && digits == 2 && !a.mark && month_after(r, a.end)) {
        add(r, a.whole[1] == '1' ? "o1m" : "n%cs", a.whole[1]);
        return a.end;
    }
    /* ore 1 */
    if (r->l->options & EU_BARE_DATES && is_one(&a) && eu_cue_before(r->l, r->e, r->t, r->p, "clock_word")) {
        add(r, "k1:00:-");
        return a.end;
    }
    /* 1 de maio, dia 1, 1 a 15 de junho */
    if (r->l->options & EU_FIRST_ORDINAL && is_one(&a) && !after_apostrophe(r) &&
        (month_after(r, a.end) || eu_cue_before(r->l, r->e, r->t, r->p, "day"))) {
        add(r, "o1m");
        return a.end;
    }
    /* art. 3 da CLT: the articles of a law are ordinals up to nine */
    if (!a.mark && digits == 1 && a.whole[0] != '0' && eu_cue_before(r->l, r->e, r->t, r->p, "law_article")) {
        add(r, "o%sm", a.whole);
        return a.end;
    }
    /* 12500 pessoas: a plural noun follows, so it is an amount */
    if (r->l->options && !a.mark && !a.grouped && digits >= 5 && digits <= 9 && !a.zero_led &&
        !eu_cue_before(r->l, r->e, r->t, r->p, "code")) {
        char w[40];
        size_t q = skip_space(r, a.end), e = eu_word(r->t, r->n, q, w, sizeof(w));
        if (r->l->options & EU_LATER) {
            if (q > a.end && counted_noun(r, q)) {
                put_number(r, &a, r->l->options & EU_ELIDES ? eu_agreement(r->l, r->e, r->t, r->n, a.end) : EU_ALONE);
                return a.end;
            }
        } else if (e > q && q > a.end && e - q > 3 && w[strlen(w) - 1] == 's' && !eu_cue_word(r->l, r->e, w, "no_noun") &&
            eu_gender(r->l, r->e, w)) {
            put_number(r, &a, eu_gender(r->l, r->e, w));
            return a.end;
        }
    }
    /* 14684 habitantes, 30958 eran hombres; not la Ley 21073 */
    if (!r->l->options && !a.mark && !a.grouped && digits >= 5 && digits <= 6 && !a.zero_led && !eu_cue_before(r->l, r->e, r->t, r->p, "code") &&
        !eu_cue_before(r->l, r->e, r->t, r->p, "label")) {
        char w[40];
        size_t q = skip_space(r, a.end), e = eu_word(r->t, r->n, q, w, sizeof(w));
        if (q > a.end && e > q + 3 && !eu_upper(r->t, r->n, q) && !eu_cue_word(r->l, r->e, w, "no_noun") && w[strlen(w) - 1] == 's') {
            put_number(r, &a, eu_agreement(r->l, r->e, r->t, r->n, a.end));
            return a.end;
        }
        if (q > a.end && e > q && eu_cue_word(r->l, r->e, w, "are")) {
            char noun[40];
            size_t z = skip_space(r, e);
            if (eu_word(r->t, r->n, z, noun, sizeof(noun)) > z + 3 && noun[strlen(noun) - 1] == 's') {
                put_number(r, &a, eu_agreement(r->l, r->e, r->t, r->n, e));
                return a.end;
            }
        }
    }
    /* 0800: the free numbers of Brazil */
    if (r->l->options & EU_BRAZIL_NUMBERS && !a.mark && digits == 4 && a.zero_led && a.whole[1] != '0' &&
        !strcmp(a.whole + 2, "00")) {
        add(r, "n0s");
        add(r, "n%ss", a.whole + 1);
        return a.end;
    }
    if (!a.mark && !a.grouped && r->l->options & EU_FRANCE_NUMBERS && (a.zero_led || digits > 6)) {
        code_piece(r, r->p, digits);
        return a.end;
    }
    if (!a.mark && !a.grouped && !(r->l->options & EU_FRANCE_NUMBERS) &&
        (digits >= 5 || a.zero_led || (digits >= 4 && eu_cue_before(r->l, r->e, r->t, r->p, "code")) ||
         /* o seu código para abrir o cacifo é 6047 */
         (digits >= 4 && eu_cue_before(r->l, r->e, r->t, r->p, "code_is") && eu_cue_near(r->l, r->e, r->t, r->n, "code_word")))) {
        add(r, "d%s", a.whole);
        return a.end;
    }
    if (r->l->options & EU_ELIDES && !a.mark && !a.grouped && digits <= 4 && !counted_noun(r, skip_space(r, a.end)) && labelled_list(r, "label", 0)) {
        add(r, "n%s%c", a.whole, EU_RANK);
        return a.end;
    }
    /* 1:50.000, 3:1 */
    if (!a.mark && a.end + 1 < r->n && r->t[a.end] == ':' && is_digit(r, a.end + 1)) {
        eu_number_t b;
        if (eu_count(r->l, r->e, r->t, r->n, a.end + 1, &b) && b.mark != '.' && !is_word(r, b.end)) {
            add(r, "n%ss", a.whole);
            if (!(r->l->options & EU_ELIDES) || !(eu_cue_before(r->l, r->e, r->t, r->p, "bible") ||
                                                  (strlen(b.whole) == 4 && !b.grouped && (b.whole[0] == '1' || b.whole[0] == '2') && digits >= 4))) /* Jean 3:16, ISO 9001:2015 */
                add(r, r->l->options & EU_ELIDES ? "wratio" : "wto"); /* 1:50 000 un pour cinquante mille */
            put_number(r, &b, EU_ALONE);
            return b.end;
        }
    }
    if (a.mark) {
        put_number(r, &a, r->l->options & EU_DECIMAL_AGREES ? eu_agreement(r->l, r->e, r->t, r->n, a.end) : EU_ALONE);
        return a.end;
    }
    if (a.end < r->n && r->t[a.end] == '+' && !is_word(r, a.end + 1)) {
        /* 18+ */
        add(r, "n%ss", a.whole);
        add(r, "wplus");
        return a.end + 1;
    }
    /* 2.000.000 habitantes: a round million is followed by de, written or not */
    if (r->l->options & EU_DECIMAL_AGREES && digits >= 7 && !strcmp(a.whole + digits - 6, "000000")) {
        char w[40];
        size_t q = skip_space(r, a.end), e = eu_word(r->t, r->n, q, w, sizeof(w));
        if (e > q && q > a.end && e - q > 3 && w[strlen(w) - 1] == 's' && !eu_upper(r->t, r->n, q) &&
            !eu_cue_word(r->l, r->e, w, "no_noun") && eu_gender(r->l, r->e, w)) {
            put_number(r, &a, EU_MASCULINE);
            add(r, "wof");
            return a.end;
        }
    }
    if (r->l->options & EU_LATER && digits >= 7 && !strcmp(a.whole + digits - 6, "000000") &&
        skip_space(r, a.end) > a.end && counted_noun(r, skip_space(r, a.end))) {
        char w[40];
        eu_word(r->t, r->n, skip_space(r, a.end), w, sizeof(w));
        put_number(r, &a, EU_MASCULINE);
        put_of(r, w);
        if (eu_elides(r->l, r->e, w)) { /* d'habitants */
            size_t s = skip_space(r, a.end), e = eu_word(r->t, r->n, s, w, sizeof(w));
            add(r, "t%.*s", (int)(e - s), r->t + s);
            return e;
        }
        return a.end;
    }
    /* das 2 às 5, as 200 melhores: the article tells the gender */
    if (eu_cue_before(r->l, r->e, r->t, r->p, "feminine")) {
        put_number(r, &a, EU_FEMININE);
        return a.end;
    }
    /* 250 folhas, e só chegaram 200.: the noun counted before */
    if (r->l->options & EU_DECIMAL_AGREES && (a.end >= r->n || strchr(" .,;!?)\n", r->t[a.end])) && left_out(r, a.end)) {
        put_number(r, &a, EU_FEMININE);
        return a.end;
    }
    /* dall'1 alle 3, l'1 di notte */
    if (r->l->options & EU_SOUND_ARTICLES && is_one(&a) && after_apostrophe(r)) {
        static const char *const hours[] = {" alle ", " di notte", " del pomeriggio", " del mattino", " di pomeriggio", " e mezza", " in punto"};
        size_t i;
        for (i = 0; i < sizeof(hours) / sizeof(*hours); ++i)
            if (starts(r, a.end, hours[i])) {
                add(r, "k1:00:-");
                return a.end;
            }
    }
    /* 1 studente uno studente, 1 amica un'amica */
    if (r->l->options & EU_SOUND_ARTICLES && is_one(&a)) {
        char w[40], form;
        size_t q = skip_space(r, a.end), e = eu_word(r->t, r->n, q, w, sizeof(w));
        form = eu_cue_before(r->l, r->e, r->t, r->p, "label") || after_apostrophe(r) ? EU_ALONE
                                                                       : eu_agreement(r->l, r->e, r->t, r->n, a.end);
        form = e > q && !eu_upper(r->t, r->n, q) ? eu_one_form(r->l, form, w) : EU_ALONE;
        put_number(r, &a, form);
        if (form != 'v')
            return a.end;
        add(r, "t%.*s", (int)(e - q), r->t + q);
        return e;
    }
    if (eu_cue_before(r->l, r->e, r->t, r->p, "label"))
        put_number(r, &a, rank(r)); /* page quatre-vingt, les années quatre-vingt */
    else {
        char agreement = eu_agreement(r->l, r->e, r->t, r->n, a.end);
        /* en 1980 */
        if (agreement == EU_ALONE && digits == 4 && !a.grouped && a.whole[0] <= '2')
            agreement = rank(r);
        /* En 1971 alquiló, em 1992 interpreta: a year and a verb; 1992 personas ends in s */
        if (agreement != EU_ALONE && !(r->l->options & (EU_ELIDES | EU_SOUND_ARTICLES)) && digits == 4 && !a.grouped && (a.whole[0] == '1' || !strncmp(a.whole, "20", 2)) &&
            eu_cue_before(r->l, r->e, r->t, r->p, "in_year")) {
            char w[40];
            size_t q = skip_space(r, a.end);
            if (eu_word(r->t, r->n, q, w, sizeof(w)) > q && w[strlen(w) - 1] != 's')
                agreement = EU_ALONE;
        }
        put_number(r, &a, agreement);
    }
    return a.end;
}
typedef size_t (*form_t)(reader_t *r);
static size_t amount_at(reader_t *r) {
    eu_number_t a;
    return eu_count(r->l, r->e, r->t, r->n, r->p, &a) && !a.zero_led ? amount(r, &a) : 0;
}
/* −4 °C, +1,8 %, ±0,1 mm, UTC-5 */
static size_t currency_first(reader_t *r);
static size_t signed_at(reader_t *r) {
    size_t p = r->p, w = dash(r, p), z;
    const char *word = w ? "minus" : r->t[p] == '+' ? "plus" : starts(r, p, "\xc2\xb1") ? "plus_minus" : r->t[p] == '~' ? "about" : NULL;
    eu_number_t a;
    if (!word)
        return 0;
    if (!w)
        w = r->t[p] == '+' || r->t[p] == '~' ? 1 : 2;
    /* les - de 12 ans, les + de 60 ans */
    if (r->l->options & EU_ELIDES && p && r->t[p - 1] == ' ' && starts(r, p + w, " de ") && is_digit(r, p + w + 4)) {
        add(r, "w%s", word);
        return p + w;
    }
    /* 2,5 mm ± 0,1 mm */
    if (r->l->options & EU_ELIDES && !strcmp(word, "plus_minus"))
        w = skip_space(r, p + w) - p;
    if (!eu_count(r->l, r->e, r->t, r->n, p + w, &a) && !(currency_at(r, p + w, (char[8]){0}, 8)))
        return 0;
    /* a hyphen after a letter or digit joins; after a space or a bracket it is a sign */
    if (p && *word != 'p' && (eu_letter_before(r->t, p) || eu_digit(r->t[p - 1]) || r->t[p - 1] == '.' || r->t[p - 1] == '/') &&
        !eu_cue_before(r->l, r->e, r->t, p, "offset"))
        return 0;
    add(r, "w%s", word);
    if (!a.whole[0]) {
        /* -R$ 85,20 */
        char code[12];
        if (!is_digit(r, skip_space(r, currency_at(r, p + w, code, sizeof(code)))))
            return 0;
        r->p = p + w;
        z = currency_first(r);
        r->p = p;
        return z;
    }
    if (!(z = amount(r, &a))) {
        put_number(r, &a, a.mark ? EU_ALONE : eu_agreement(r->l, r->e, r->t, r->n, a.end));
        z = a.end;
    }
    return z;
}
/* €20, $12 millones, US$ 30, -$5 */
static size_t currency_first(reader_t *r) {
    char code[12], word[40];
    size_t q = currency_at(r, r->p, code, sizeof(code)), z;
    eu_number_t a;
    if (!q || (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]))))
        return 0;
    /* euro 12,50 but not mille euro 3 volte */
    if (((r->t[r->p] >= 'a' && r->t[r->p] <= 'z') || (r->l->options & EU_SOUND_ARTICLES && starts(r, r->p, "Euro"))) && !(eu_count(r->l, r->e, r->t, r->n, skip_space(r, q), &a) && a.mark && strlen(a.part) == 2))
        return 0;
    if (!eu_count(r->l, r->e, r->t, r->n, skip_space(r, q), &a)) {
        /* importe en €, precios en USD: the sign alone */
        if (is_word(r, r->p) && q - r->p != 3)
            return 0;
        add(r, "c%s.2", code);
        return money_per(r, q);
    }
    eu_money_commas(r->l, r->e, code, &a);
    if ((z = scale_at(r, a.end, word, sizeof(word))) != 0) {
        put_number(r, &a, a.mark ? EU_ALONE : EU_MASCULINE);
        full_scale(r, word, sizeof(word), one_noun(r, &a));
        add(r, "t%s", word);
        if (strcmp(word, "mil"))
            put_of_currency(r, code);
        add(r, "c%s.2", code);
        return money_per(r, z);
    }
    /* R$ 100-200 */
    if (!a.mark && (z = dash(r, a.end)) != 0 && is_digit(r, a.end + z)) {
        eu_number_t b;
        if (eu_count(r->l, r->e, r->t, r->n, a.end + z, &b) && !b.mark && !is_word(r, b.end) && strlen(b.whole) >= strlen(a.whole) &&
            !(dash(r, b.end) && is_digit(r, b.end + dash(r, b.end)))) {
            noun_t c;
            if (!noun_row(r, "eu_currency", code, 0, &c))
                return 0;
            if (r->l->options & EU_FROM_TO && !eu_cue_before(r->l, r->e, r->t, r->p, "bare_range") &&
                !eu_cue_before(r->l, r->e, r->t, r->p, "from_number"))
                add(r, "wfrom");
            add(r, "n%s%c", a.whole, c.gender);
            add(r, "wto");
            if ((z = scale_at(r, b.end, word, sizeof(word))) != 0) {
                /* US$ 10-15 mil */
                add(r, "n%s%c", b.whole, EU_MASCULINE);
                full_scale(r, word, sizeof(word), 0);
                add(r, "t%s", word);
                if (strcmp(word, "mil"))
                    add(r, "wof");
                add(r, "c%s.2", code);
                return money_per(r, z);
            }
            put_money(r, &b, code);
            return money_per(r, b.end);
        }
    }
    put_money(r, &a, code);
    return money_per(r, a.end);
}
/* medido en µg/m³, memoria en GB: a unit without its number, where its signs or the word before tell */
static size_t unit_alone(reader_t *r) {
    char key[16], per[16];
    size_t q, i;
    int sign = 0;
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || r->t[r->p - 1] == '/'))
        return 0;
    if (!(q = unit_at(r, r->p, key, sizeof(key), per, sizeof(per))) || eu_space(r->t, r->n, r->p))
        return 0;
    for (i = 0; key[i]; ++i)
        sign |= ((unsigned char)key[i] >= 0x80 && !eu_letter(key, strlen(key), i) && ((unsigned char)key[i] & 0xc0) != 0x80) || (i && key[i] >= 'A' && key[i] <= 'Z' && key[i - 1] >= 'a');
    if (!sign && !*per && !(strlen(key) > 1 && eu_cue_before(r->l, r->e, r->t, r->p, "unit_before") && key[0] < 'a'))
        return 0;
    if (!strcmp(key, "\xc2\xb0") || (*per && strlen(key) == 1 && strlen(per) == 1 && key[0] != 'g' && per[0] != 'l'))
        return 0;
    {
        /* o preço por m² */
        char w[24];
        const char *word = eu_res(r->l, r->e, "eu_word", "per");
        eu_word_before(r->t, r->p, w, sizeof(w));
        /* le prix du m², un km */
        add(r, (word && !strcmp(word, w)) || (r->l->options & EU_ELIDES && (!strcmp(w, "le") || !strcmp(w, "du") || !strcmp(w, "au") || !strcmp(w, "un") || !strcmp(w, "chaque") || !strcmp(w, "la") || !strcmp(w, "une")))
                   ? "u%s.1" : "u%s.2", key);
    }
    if (*per) {
        add(r, "wper");
        add(r, "u%s.1", per);
    }
    return q;
}
/* anni '80, il '68, nel ’99: a year without its century */
static size_t short_year(reader_t *r) {
    size_t w = r->t[r->p] == '\'' ? 1 : starts(r, r->p, "\xe2\x80\x99") || starts(r, r->p, "\xe2\x80\x98") ? 3 : 0, q = r->p + w;
    if (!w || !(r->l->options & EU_BARE_DATES) || (r->p && !space_before(r, r->p) && !strchr("(\"-/", r->t[r->p - 1])))
        return 0;
    if ((run(r, q) != 2 && run(r, q) != 3) || is_word(r, q + run(r, q)) || starts(r, q + run(r, q), "'"))
        return 0;
    if (r->t[q] == '0')
        add(r, "d%.*s", (int)run(r, q), r->t + q);
    else
        add(r, "n%.*ss", (int)run(r, q), r->t + q);
    return q + run(r, q);
}
/* alle 1:05 all'una e cinque, verso le 1 verso l'una: the article of one o'clock */
static size_t one_oclock(reader_t *r) {
    char w[12], key[20];
    const char *v;
    size_t e, q;
    clock_t_ c;
    if (!(r->l->options & EU_SOUND_ARTICLES) || (r->p && (eu_letter_before(r->t, r->p) || r->t[r->p - 1] == '\'')))
        return 0;
    e = eu_word(r->t, r->n, r->p, w, sizeof(w));
    q = skip_space(r, e);
    if (e == r->p || q == e || strlen(w) > 5 || run(r, q) < 1 || run(r, q) > 2 || eu_value(r->t + q, run(r, q)) != 1)
        return 0;
    snprintf(key, sizeof(key), "one.%s", w);
    if (!(v = eu_res(r->l, r->e, "eu_word", key)))
        return 0;
    if (!clock_at(r, q, 1, &c) &&
        (!plain_hour(r, q, &c) || eu_agreement(r->l, r->e, r->t, r->n, c.end) != EU_ALONE || starts(r, c.end, "%") || dash(r, c.end) || c.end - q > 1))
        return 0;
    if (eu_upper(r->t, r->n, r->p))
        add(r, "t%c%s", *v & ~0x20, v + 1);
    else
        add(r, "t%s", v);
    add(r, "k1:%02u:-", c.minute);
    return c.end;
}
/* SARS-CoV-2, Soyuz-11: the hyphen of a name, not a sign */
static size_t hyphen_number(reader_t *r) {
    size_t q = r->p + 1, d = run(r, q), z;
    /* PA-34-220T, 747-209F: the last part of a type number */
    if (r->t[r->p] == '-' && r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1])) && d && d <= 4) {
        for (z = q + d; z < r->n && r->t[z] >= 'A' && r->t[z] <= 'Z'; ++z)
            ;
        if (z > q + d && z - q - d <= 3 && !is_word(r, z) && !is_digit(r, z) && !(z + 1 < r->n && strchr("-/.", r->t[z]) && is_digit(r, z + 1))) {
            add(r, r->t[q] == '0' ? "d%.*s" : "n%.*ss", (int)d, r->t + q);
            add(r, "l%.*s", (int)(z - q - d), r->t + q + d);
            return z;
        }
    }
    if (r->t[r->p] != '-' || !r->p || !eu_letter_before(r->t, r->p) || !d || d > 4 || is_word(r, q + d) ||
        (q + d + 1 < r->n && strchr(".,:/-", r->t[q + d]) && is_digit(r, q + d + 1)))
        return 0;
    add(r, r->t[q] == '0' ? "d%.*s" : "n%.*ss", (int)d, r->t + q);
    return q + d;
}
/* The same from the start of the name, which another reader would take whole */
static size_t name_number(reader_t *r) {
    size_t q = r->p, w, d, letters = 0, last = 0;
    int small = 0;
    if (q && (eu_letter_before(r->t, q) || eu_digit(r->t[q - 1]) || strchr("-_@/.", r->t[q - 1])))
        return 0;
    /* Cat6, Agenda2030 */
    for (d = q; (w = eu_letter(r->t, r->n, d)) != 0; d += w)
        small |= r->t[d] >= 'a' && r->t[d] <= 'z';
    if (small && d - q >= 3 && d - q <= 24 && eu_upper(r->t, r->n, q) && !eu_upper(r->t, r->n, q + 1) && is_digit(r, d) && run(r, d) <= 4 &&
        !is_word(r, d + run(r, d)) && !(d + run(r, d) + 1 < r->n && strchr(".,:/-", r->t[d + run(r, d)]) && is_digit(r, d + run(r, d) + 1))) {
        add(r, "t%.*s", (int)(d - q), r->t + q);
        add(r, r->t[d] == '0' ? "d%.*s" : "n%.*ss", (int)run(r, d), r->t + d);
        return d + run(r, d);
    }
    small = 0;
    for (;; ++q, last = 0) {
        for (; (w = eu_letter(r->t, r->n, q)) != 0; q += w, ++last)
            small |= r->t[q] >= 'a' && r->t[q] <= 'z';
        letters += last;
        if (!last || q >= r->n || r->t[q] != '-')
            return 0;
        if (is_digit(r, q + 1))
            break;
    }
    d = run(r, q + 1);
    if (!small || last < 2 || letters > 24 || d > 4 || is_word(r, q + 1 + d) ||
        (q + d + 2 < r->n && strchr(".,:/-", r->t[q + 1 + d]) && is_digit(r, q + d + 2)))
        return 0;
    add(r, "t%.*s", (int)(q - r->p), r->t + r->p);
    add(r, r->t[q + 1] == '0' ? "d%.*s" : "n%.*ss", (int)d, r->t + q + 1);
    return q + 1 + d;
}
static size_t number_sign(reader_t *r) {
    /* n.º 14, nº 3, # 5 are rows of eu_abbr; the sign alone before digits */
    if (r->t[r->p] == '#' && is_digit(r, r->p + 1)) {
        add(r, "wnumber");
        if (r->l->options & EU_FRANCE_NUMBERS && run(r, r->p + 1) >= 4 && !is_word(r, r->p + 1 + run(r, r->p + 1))) {
            code_piece(r, r->p + 1, run(r, r->p + 1));
            return r->p + 1 + run(r, r->p + 1);
        }
        return r->p + 1;
    }
    return 0;
}
/* RR 480 215 937 PT, RR480215937FR: two letters, nine digits and the letters of the country (UPU S10) */
static size_t postal_at(reader_t *r) {
    size_t q = r->p, at[9], size[9], count = 0, total = 0, i;
    if (q + 13 > r->n || (q && (eu_letter_before(r->t, q) || eu_digit(r->t[q - 1]) || strchr("-./_@", r->t[q - 1]))))
        return 0;
    for (i = 0; i < 2; ++i)
        if (r->t[q + i] < 'A' || r->t[q + i] > 'Z')
            return 0;
    for (q = skip_space(r, q + 2); count < 9 && total < 9 && (size[count] = run(r, q)) != 0; q = skip_space(r, q + size[count - 1])) {
        at[count] = q;
        total += size[count++];
    }
    if (total != 9 || q + 2 > r->n || r->t[q] < 'A' || r->t[q] > 'Z' || r->t[q + 1] < 'A' || r->t[q + 1] > 'Z' || is_word(r, q + 2) || is_digit(r, q + 2))
        return 0;
    add(r, "l%.2s", r->t + r->p);
    for (i = 0; i < count; ++i)
        if (r->l->options & EU_FRANCE_NUMBERS && size[i] == 3)
            code_piece(r, at[i], size[i]);
        else
            add(r, "d%.*s", (int)size[i], r->t + at[i]);
    add(r, "l%.2s", r->t + q);
    return q + 2;
}
/* 1h10:06, 58m56s, 3m6s, 90h08'47: a time run with its marks between the numbers */
static size_t run_time(reader_t *r) {
    static const char units[] = "hms";
    unsigned value[3] = {0};
    int seen[3] = {0}, last = -1, parts = 0, i;
    size_t q = r->p, rest;
    while (q < r->n && eu_digit(r->t[q]) && last < 2) {
        size_t d = run(r, q);
        const char *u;
        if (d > 2)
            return 0;
        u = q + d < r->n && r->t[q + d] ? strchr(units, r->t[q + d]) : NULL;
        if (u && !is_word(r, q + d + 1))
            i = (int)(u - units), value[i] = eu_value(r->t + q, d), q += d + 1;
        else if (last >= 0 && last < 2 && q + d < r->n && strchr(":'", r->t[q + d]) && is_digit(r, q + d + 1))
            i = last + 1, value[i] = eu_value(r->t + q, d), q += d + 1;
        else if (last == 1 && !is_word(r, q + d))
            i = 2, value[i] = eu_value(r->t + q, d), q += d;
        else
            return 0;
        if (i <= last)
            return 0;
        seen[last = i] = 1;
        ++parts;
    }
    /* 1m10s240: the thousandths behind the seconds */
    rest = last == 2 && eu_alpha(r->t[q - 1]) ? run(r, q) : 0;
    /* 9h30 is a clock and 1m80 a height: this form ends in its seconds */
    if (rest > 3 || is_word(r, q + rest) || parts < 2 || last != 2 || is_word(r, q) || (seen[1] && value[1] > 59) || value[2] > 59)
        return 0;
    for (i = 0; i < 3; ++i)
        if (seen[i])
            put_count(r, value[i], i == 0 ? "h" : i == 1 ? "min" : "s");
    if (rest)
        add(r, r->t[q] == '0' ? "d%.*s" : "n%.*ss", (int)rest, r->t + q);
    return q + rest;
}
/* 4Kids, 49ers, 60ans: a number written against a word; 9q34, 80C88, 2K3: a code of figures and letters;
   1,1,2-Trichlor, 95/16/CE. The last reader of a token that starts with a figure, so that no figure is left. */
static size_t glued_at(reader_t *r) {
    size_t q = r->p, z, turns = 0, letters = 0, small = 0, w, i;
    eu_number_t a;
    if ((z = run_time(r)) != 0)
        return z;
    memset(&r->g, 0, sizeof(r->g));
    for (z = q; z < r->n && (eu_digit(r->t[z]) || eu_alpha(r->t[z])); ++z) {
        letters += eu_alpha(r->t[z]) != 0;
        small += r->t[z] >= 'a' && r->t[z] <= 'z';
        turns += z > q && !eu_digit(r->t[z]) != !eu_digit(r->t[z - 1]);
    }
    if (turns >= 2 && z - q <= 8 && small <= 1 && !is_word(r, z)) {
        for (i = q; i < z; i += w)
            if (eu_digit(r->t[i])) {
                w = run(r, i);
                add(r, w >= 3 || r->t[i] == '0' ? "d%.*s" : "n%.*ss", (int)w, r->t + i);
            } else {
                for (w = 1; i + w < z && eu_alpha(r->t[i + w]); ++w)
                    ;
                add(r, "l%.*s", (int)w, r->t + i);
            }
        /* 3q26.3 */
        if (eu_digit(r->t[z - 1]) && starts(r, z, ".") && run(r, z + 1) && run(r, z + 1) <= 2 && !is_word(r, z + 1 + run(r, z + 1))) {
            add(r, "wdot");
            add(r, "n%.*ss", (int)run(r, z + 1), r->t + z + 1);
            z += 1 + run(r, z + 1);
        }
        return z;
    }
    if (!eu_count(r->l, r->e, r->t, r->n, q, &a) || a.end - q > 9)
        return 0;
    /* 1,602:1 */
    if (a.mark && starts(r, a.end, ":") && is_digit(r, a.end + 1)) {
        eu_number_t b;
        if (!eu_count(r->l, r->e, r->t, r->n, a.end + 1, &b) || is_word(r, b.end))
            return 0;
        put_number(r, &a, EU_ALONE);
        add(r, r->l->options & (EU_ELIDES | EU_GERMAN) ? "wratio" : "wto");
        put_number(r, &b, EU_ALONE);
        return b.end;
    }
    for (z = a.end; (w = eu_letter(r->t, r->n, z)) != 0; z += w)
        ;
    letters = z - a.end;
    /* 7th Heaven, West 73rd Street: an ordinal of an English name, read as English */
    if (english_ordinal(r, a.end))
        return 0;
    if (!letters || letters > 24 || is_digit(r, z) || (z < r->n && strchr("_@", r->t[z])))
        return 0;
    /* 1ere, 1eres */
    if (r->l->options & EU_ELIDES && a.end == q + 1 && r->t[q] == '1' && ((letters == 3 && starts(r, a.end, "ere")) || (letters == 4 && starts(r, a.end, "eres")))) {
        add(r, "o1f");
        return z;
    }
    put_number(r, &a, EU_ALONE);
    for (i = a.end; i < z && r->t[i] >= 'A' && r->t[i] <= 'Z'; ++i)
        ;
    if (i == z && letters <= 4)
        add(r, "l%.*s", (int)letters, r->t + a.end);
    else
        add(r, "t%.*s", (int)letters, r->t + a.end);
    return z;
}
/* 1,1,2,2-Tetrachlorethan: places in the name of a substance; 95/16/EG: a directive */
static size_t places_at(reader_t *r) {
    size_t q = r->p, d, count = 0, first = 0, z;
    if (q && (eu_letter_before(r->t, q) || eu_digit(r->t[q - 1]) || strchr(".,/-:", r->t[q - 1])))
        return 0;
    while ((d = run(r, q)) != 0 && d <= 2) {
        ++count;
        add(r, "n%.*ss", (int)d, r->t + q);
        q += d;
        if (!starts(r, q, ",") || !is_digit(r, q + 1))
            break;
        ++q;
    }
    if (count >= 3 && d && d <= 2 && starts(r, q, "-") && is_word(r, q + 1))
        return q;
    memset(&r->g, 0, sizeof(r->g));
    q = r->p;
    first = run(r, q);
    if (r->l->options & EU_ELIDES) /* slash_france */
        return 0;
    if ((first != 2 && first != 4) || !starts(r, q + first, "/") || !(d = run(r, q + first + 1)) || d > 4 || !starts(r, q + first + 1 + d, "/"))
        return 0;
    q += first + 2 + d;
    for (z = q; z < r->n && r->t[z] >= 'A' && r->t[z] <= 'Z'; ++z)
        ;
    if (z - q < 2 || z - q > 4 || is_word(r, z) || is_digit(r, z))
        return 0;
    add(r, "n%.*ss", (int)first, r->t + r->p);
    add(r, "wslash");
    add(r, "n%.*ss", (int)d, r->t + r->p + first + 1);
    add(r, "wslash");
    add(r, "l%.*s", (int)(z - q), r->t + q);
    return z;
}
size_t ttf_european_classify(const ttf_european_t *l, const ttf_pack_input_t *in, ttf_semantic_t *s) {
    static const struct { form_t form; const char *mode; } at_digit[] = {
        {phone_brazil, "phone"}, {phone_france, "phone"}, {code_france, "code"}, {every_day, "duration"}, {split_price, "amount"}, {grouped_ordinal, "ordinal"}, {written_code, "code"}, {labelled_code, "code"}, {phone_italy, "phone"}, {triple_at, "range"}, {slash_span, "range"}, {weekday_ordinal, "date"}, {date_named, "date"}, {date_at, "date"},      {dotted_at, "version"},     {lap_at, "duration"}, {duration_at, "duration"}, {hours_range, "time"}, {hour_span, "time"},
        {phone_at, "phone"},    {time_at, "time"},          {maths_at, "math"},        {size_at, "size"},
        {ordinal_at, "ordinal"}, {slash_france, "fraction"}, {slash_at, "fraction"}, {fraction_at, "fraction"}, {range_at, "range"},       {house_letter, "code"}, {digits_letters, "code"},
        {amount_at, "amount"},  {number_at, "number"}};
    static const struct { form_t form; const char *mode; } at_mark[] = {
        {life_mark, "abbr"},
        {phone_brazil, "phone"}, {phone_italy, "phone"}, {phone_france, "phone"}, {phone_at, "phone"}, {short_year, "date"}, {hyphen_number, "code"}, {maths_at, "math"}, {fraction_at, "fraction"}, {signed_at, "sign"}, {currency_first, "amount"}, {unit_alone, "amount"}, {number_sign, "number"}, {operator_at, "math"}, {ampersand, "abbr"}, {slash_period, "amount"}};
    static const struct { form_t form; const char *mode; } at_letter[] = {
        {one_oclock, "time"}, {life_mark, "abbr"}, {joined_letters, "abbr"}, {roman_suffix, "roman"}, {plate_france, "code"}, {law_letter, "code"}, {written_code, "code"}, {labelled_code, "code"}, {currency_first, "amount"}, {unit_alone, "amount"}, {maths_at, "math"}, {version_at, "version"}, {calendar_at, "date"}, {abbreviation_at, "abbr"}, {name_number, "code"}, {letters_at, "code"}, {roman_at, "roman"}, {code_at, "code"}};
    reader_t r;
    const char *mode = NULL;
    size_t i, end;
    if (in->index >= in->token_count || in->tokens[in->index].begin >= in->length)
        return 0;
    r.l = l;
    r.e = in->engine;
    r.t = in->text;
    r.n = in->length;
    r.p = in->tokens[in->index].begin;
    memset(&r.g, 0, sizeof(r.g));
    if (eu_space(r.t, r.n, r.p) || r.t[r.p] == '\n' || r.t[r.p] == '\t')
        return 0;
    if ((end = net_at(&r, &mode)) != 0) {
        add(&r, r.t[r.p] == '#' && eu_cue_before(l, r.e, r.t, r.p, "hashtag") ? "=-" : "=");
        return finish(l, in, s, &r, end, mode);
    }
    if (r.t[r.p] >= 'A' && r.t[r.p] <= 'Z') {
        if ((end = postal_at(&r)) != 0 && !r.g.bad)
            return finish(l, in, s, &r, end, "code");
        memset(&r.g, 0, sizeof(r.g));
    }
    if (eu_digit(r.t[r.p])) {
        if ((end = places_at(&r)) != 0 && !r.g.bad)
            return finish(l, in, s, &r, end, "code");
        memset(&r.g, 0, sizeof(r.g));
    }
    if (l->forms) {
        static const struct { form_t form; const char *mode; } own[] = {
            {version_at, "version"}, {abbreviation_at, "abbr"}, {name_number, "code"}, {letters_at, "code"}, {code_at, "code"}};
        if ((end = l->forms(l, in, r.g.v, sizeof(r.g.v), &mode)) != 0) {
            r.g.n = strlen(r.g.v);
            return finish(l, in, s, &r, end, mode);
        }
        if (eu_digit(r.t[r.p]) && !(r.p && (eu_letter_before(r.t, r.p) || eu_digit(r.t[r.p - 1]) || strchr(".,:/_@", r.t[r.p - 1])))) {
            memset(&r.g, 0, sizeof(r.g));
            return (end = glued_at(&r)) != 0 && !r.g.bad ? finish(l, in, s, &r, end, "code") : 0;
        }
        if (!is_word(&r, r.p))
            return 0;
        for (i = 0; i < sizeof(own) / sizeof(*own); ++i) {
            memset(&r.g, 0, sizeof(r.g));
            if ((end = own[i].form(&r)) != 0 && !r.g.bad)
                return finish(l, in, s, &r, end, own[i].mode);
        }
        return 0;
    }
    if (eu_digit(r.t[r.p])) {
        /* inside a number or a word: another reader had its chance at the start */
        if (r.p && (eu_digit(r.t[r.p - 1]) || (r.p >= 2 && strchr(".,:/", r.t[r.p - 1]) && eu_digit(r.t[r.p - 2]))))
            return 0;
        for (i = 0; i < sizeof(at_digit) / sizeof(*at_digit); ++i) {
            memset(&r.g, 0, sizeof(r.g));
            if ((end = at_digit[i].form(&r)) != 0 && !r.g.bad)
                return finish(l, in, s, &r, end, at_digit[i].mode);
        }
        if (!(r.p && (eu_letter_before(r.t, r.p) || strchr("_@", r.t[r.p - 1])))) {
            memset(&r.g, 0, sizeof(r.g));
            if ((end = glued_at(&r)) != 0 && !r.g.bad)
                return finish(l, in, s, &r, end, "code");
        }
        return 0;
    }
    if (is_word(&r, r.p)) {
        for (i = 0; i < sizeof(at_letter) / sizeof(*at_letter); ++i) {
            memset(&r.g, 0, sizeof(r.g));
            if (at_letter[i].form == maths_at && (!eu_alpha(r.t[r.p]) || is_word(&r, r.p + 1)))
                continue;
            if ((end = at_letter[i].form(&r)) != 0 && !r.g.bad)
                return finish(l, in, s, &r, end, at_letter[i].mode);
        }
        return 0;
    }
    for (i = 0; i < sizeof(at_mark) / sizeof(*at_mark); ++i) {
        memset(&r.g, 0, sizeof(r.g));
        if ((at_mark[i].form == phone_at || at_mark[i].form == phone_italy || at_mark[i].form == phone_france) && r.t[r.p] != '+')
            continue;
        if ((end = at_mark[i].form(&r)) != 0 && !r.g.bad)
            return finish(l, in, s, &r, end, at_mark[i].mode);
    }
    return 0;
}
int ttf_european_context(const ttf_european_t *l, const ttf_pack_input_t *in) {
    const ttf_engine_t *e = in->engine;
    const ttf_language_pack_t *sentence;
    /* A declared request takes everything but another script, except a sentence decided for another
       language; other requests come through the sentence language (context latin_language). */
    if (!e || !e->default_language || strcmp(e->default_language, l->tag) || in->index >= in->token_count ||
        in->tokens[in->index].script == TTF_SCRIPT_HANGUL || in->tokens[in->index].script == TTF_SCRIPT_KANA)
        return 0;
    sentence = ttf_sentence_language(in);
    return sentence && strcmp(sentence->language_tag, l->tag) ? 0 : 1000;
}

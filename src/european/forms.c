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
static size_t dash(const reader_t *r, size_t q) {
    return q < r->n && r->t[q] == '-' ? 1
           : starts(r, q, "\xe2\x80\x93") || starts(r, q, "\xe2\x80\x94") || starts(r, q, "\xe2\x88\x92") ||
                   starts(r, q, "\xe2\x80\x91")
               ? 3
               : 0;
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
    /* em "1984", de 2009 ": a quotation mark, not inches */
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
    if (!v)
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
static void put_number(reader_t *r, const eu_number_t *a, char agreement) {
    if (a->mark)
        add(r, "x%s%c%s%c", a->whole, a->mark, a->part, agreement);
    else
        add(r, "n%s%c", a->whole, agreement);
}
static int is_one(const eu_number_t *a) {
    return !a->mark && !strcmp(a->whole, "1");
}
static void put_unit(reader_t *r, const eu_number_t *a, const char *key, const char *per) {
    noun_t u;
    if (!noun_row(r, "eu_unit", key, 0, &u))
        return;
    if (a->mark && !strcmp(a->part, "5") && !*per && strcmp(a->whole, "0") && u.gender == EU_FEMININE && key[0] == 'h' &&
        key[1] != 'a') {
        /* 1,5 h una hora y media */
        add(r, "n%s%c", a->whole, u.gender);
        add(r, "u%s.%d", key, strcmp(a->whole, "1") ? 2 : 1);
        add(r, "wand");
        add(r, "q1/2%cu", u.gender);
        return;
    }
    put_number(r, a, a->mark && !(r->l->options & EU_DECIMAL_AGREES) ? EU_ALONE : u.gender);
    add(r, "u%s.%d", key, is_one(a) ? 1 : 2);
    if (*per) {
        add(r, "wper");
        add(r, "u%s.1", per);
    }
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
        add(r, "c%s.%d", code, !strcmp(a->whole, "1") ? 1 : 2);
        if (cents) {
            add(r, "wmoney_and");
            if (r->l->options & EU_CENTS_SAID) {
                add(r, "n%u%c", cents, minor.gender);
                add(r, "c%s.%d", code, cents == 1 ? 3 : 4);
            } else
                add(r, "n%u%c", cents, EU_ALONE);
        }
        return;
    }
    put_number(r, a, a->mark ? EU_ALONE : c.gender);
    add(r, "c%s.%d", code, is_one(a) ? 1 : 2);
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
        if (million || !is_one(a))
            put_number(r, a, EU_MASCULINE);
        add(r, million ? (is_one(a) ? "wmillion" : "wmillions") : "wthousand");
        if (million)
            add(r, "wof");
        add(r, "c%s.2", key);
        return q;
    }
    if ((z = scale_at(r, a->end, word, sizeof(word))) != 0) {
        size_t of = skip_space(r, z), sign = z;
        int shortened = full_scale(r, word, sizeof(word), is_one(a));
        char w[16];
        of = eu_word(r->t, r->n, of, w, sizeof(w));
        if (eu_cue_word(r->l, r->e, w, "of"))
            sign = of;
        if ((q = currency_at(r, sign, key, sizeof(key))) != 0 && !eu_alpha(r->t[q - 1])) {
            put_number(r, a, EU_MASCULINE);
            add(r, "t%s", word);
            if (strcmp(word, "mil"))
                add(r, "wof");
            add(r, "c%s.2", key);
            return q;
        }
        /* 2,5 millones, 21 millones de personas: the scale is masculine */
        put_number(r, a, a->mark ? EU_ALONE : EU_MASCULINE);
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
        return r->l->options && !*per ? money_per(r, q) : q;
    }
    return 0;
}

/* ---- dates and times ---- */

static int month_ok(unsigned month) {
    return month >= 1 && month <= 12;
}
static void put_date(reader_t *r, unsigned day, unsigned month, unsigned year, int with_year) {
    if (day == 1 && r->l->options & EU_FIRST_ORDINAL)
        add(r, "o1m");
    else
        add(r, "n%u%c", day, EU_ALONE);
    add(r, "wdate_of");
    add(r, "m%u", month);
    if (with_year) {
        add(r, "wdate_of");
        add(r, "n%u%c", year, EU_ALONE);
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
    for (i = 0; i < sizeof(marks) / sizeof(*marks); ++i)
        if (starts(r, s, marks[i]) && !is_word(r, s + strlen(marks[i])) && !is_digit(r, s + strlen(marks[i])))
            /* the stop of a sentence is not the stop of h. */
            return s + strlen(marks[i]) - (marks[i][strlen(marks[i]) - 1] == '.' && s + strlen(marks[i]) >= r->n);
    return 0;
}
/* 9:30, 21.00 h, 7:45:10; a dot only with an hour mark or a word for the hour before it */
static int clock_at(const reader_t *r, size_t p, int timed, clock_t_ *c) {
    size_t a = run(r, p), q = p + a, z;
    if (a < 1 || a > 2 || q >= r->n || (r->t[q] != ':' && r->t[q] != '.' && r->t[q] != 'h') || run(r, q + 1) != 2)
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
    if (r->t[q] == '.' && !z && !timed)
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
            add(r, "n%u%c", part[k], u.gender);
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
    add(r, "k%u:%02u:-", a.hour, a.minute);
    put_until(r, r->p, &b);
    add(r, "k%u:%02u:-", b.hour, b.minute);
    return b.end;
}
static size_t time_at(reader_t *r) {
    size_t p = r->p, a = run(r, p), z, d;
    int timed = eu_cue_before(r->l, r->e, r->t, p, "clock"), afternoon = 0;
    clock_t_ c, c2;
    int whole = 0;
    if (!clock_at(r, p, timed, &c)) {
        if (a < 1 || a > 2 || (c.hour = eu_value(r->t + p, a)) > 24)
            return 0;
        c.minute = 0;
        c.second = -1;
        c.marked = c.letter = 0;
        c.end = p + a;
        whole = 1;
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
    if (eu_space(r->t, r->n, d) && dash(r, skip_space(r, d)) &&
        eu_space(r->t, r->n, skip_space(r, d) + dash(r, skip_space(r, d))))
        d = skip_space(r, d);
    if ((z = dash(r, d)) != 0) {
        z = skip_space(r, d + z);
        if (clock_at(r, z, 1, &c2)) {
            put_clock(r, &c);
            put_until(r, p, &c2);
            put_clock(r, &c2);
            return c2.end;
        }
    }
    put_clock(r, &c);
    return c.end;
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
        if (b >= 1 && b <= 2 && (starts(r, q + a + w + b, "\"") || starts(r, q + a + w + b, "''") ||
                       starts(r, q + a + w + b, "\xe2\x80\xb3"))) {
            value[2] = eu_value(r->t + q + a + w, b);
            add(r, "n%um", value[1]);
            add(r, "umin.%d", value[1] == 1 ? 1 : 2);
            add(r, "wduration_and");
            add(r, "n%um", value[2]);
            add(r, "us.%d", value[2] == 1 ? 1 : 2);
            return q + a + w + b + (starts(r, q + a + w + b, "\"") ? 1 : starts(r, q + a + w + b, "''") ? 2 : 3);
        }
        if (!b && !is_word(r, q + a + w)) {
            add(r, "n%um", value[1]);
            add(r, "umin.%d", value[1] == 1 ? 1 : 2);
            return q + a + w;
        }
        return 0;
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
        add(r, "n%u%c", value[k], u.gender);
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

/* 6-12 años, 28.000-32.000 €, 1939-1951, 3-1, entre 10-15 */
static size_t range_at(reader_t *r) {
    eu_number_t a, b;
    size_t q, d, s, end;
    char key[16], per[16], agreement;
    int between, years;
    if (!eu_number(r->t, r->n, r->p, &a) || a.zero_led || (!a.grouped && strlen(a.whole) > 4))
        return 0;
    q = a.end;
    /* 10 %-15 %, 20 €-30 €: the sign is said once, after the second number */
    {
        size_t z = skip_space(r, q);
        if (starts(r, z, "%"))
            ++z;
        else
            z = currency_at(r, q, key, sizeof(key));
        if (z > q && dash(r, skip_space(r, z)) && is_digit(r, skip_space(r, skip_space(r, z) + dash(r, skip_space(r, z)))))
            q = z;
    }
    if (eu_space(r->t, r->n, q) && dash(r, skip_space(r, q)) &&
        eu_space(r->t, r->n, skip_space(r, q) + dash(r, skip_space(r, q))))
        q = skip_space(r, q);
    if (!(d = dash(r, q)))
        return 0;
    s = q > 0 && r->t[q - 1] == ' ' ? skip_space(r, q + d) : q + d;
    if (!eu_number(r->t, r->n, s, &b) || b.zero_led || (!b.grouped && strlen(b.whole) > 4))
        return 0;
    end = b.end;
    if (is_word(r, end) && !unit_at(r, end, key, sizeof(key), per, sizeof(per)))
        return 0;
    if (dash(r, end) && is_digit(r, end + dash(r, end)))
        return 0;
    between = eu_cue_before(r->l, r->e, r->t, r->p, "between");
    /* Boeing 737-800 */
    if (eu_cue_before(r->l, r->e, r->t, r->p, "model") && !a.mark && !b.mark) {
        add(r, "n%ss", a.whole);
        add(r, "n%ss", b.whole);
        return end;
    }
    years = !a.grouped && !b.grouped && !a.mark && strlen(a.whole) == 4 &&
            (strlen(b.whole) == 4 || strlen(b.whole) == 2) && eu_value(a.whole, 4) >= 1000 &&
            eu_value(a.whole, 4) <= 2100;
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
        if ((z = unit_at(r, q, key, sizeof(key), per, sizeof(per))) != 0 && noun_row(r, "eu_unit", key, 0, &u)) {
            add(r, "q%u/%u%c%c", over, under, u.gender, 'u');
            if (!half)
                add(r, "wof");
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
        if (g && !half && eu_cue_word(r->l, r->e, w, "measure"))
            add(r, "wof");
        return q;
    }
    /* a whole number and a fraction */
    a = run(r, r->p);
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
        add(r, "n%s%c", whole.whole, g ? g : EU_ALONE);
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
    if (!eu_number(r->t, r->n, r->p, &a) || a.end >= r->n || r->t[a.end] != '/' || !eu_number(r->t, r->n, a.end + 1, &b) ||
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
    if (!a.mark && x == 1 && y > 3 && y <= 10 && eu_cue_before(r->l, r->e, r->t, r->p, "article")) {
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
static size_t labelled_code(reader_t *r) {
    size_t q = r->p, z, digits = 0, marks = 0, groups = 0, letters = 0;
    if (!eu_cue_before(r->l, r->e, r->t, r->p, "code") && !eu_cue_before(r->l, r->e, r->t, r->p, "account"))
        return 0;
    for (z = q; z < r->n; ++z) {
        char c = r->t[z];
        if (eu_digit(c))
            ++digits;
        else if ((c == '-' || c == '/' || c == '.') && z > q && z + 1 < r->n &&
                 (eu_digit(r->t[z + 1]) || (r->t[z + 1] >= 'A' && r->t[z + 1] <= 'Z')))
            ++marks;
        else if (c == ' ' && z > q && run(r, z + 1) >= 2 && eu_cue_before(r->l, r->e, r->t, r->p, "account"))
            ++groups;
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
            add(r, "l%.*s", (int)w, r->t + q);
            q += w;
            continue;
        }
        ++q;
    }
    return z;
}
/* 3.er piso, 2.ª, 1º, 25.º aniversario, 5.º B */
static size_t ordinal_at(reader_t *r) {
    size_t a = run(r, r->p), q = r->p + a, w, s, end;
    char key[12], word[40], agreement;
    const char *v;
    unsigned value = eu_value(r->t + r->p, a);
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
/* 612 34 56 78, 900 123 456, +34 955 55 01 00, tel. 91 555 01 23 */
static size_t phone_at(reader_t *r) {
    size_t q = r->p, groups[8], start[8], count = 0, total = 0, i, end;
    int plus = q < r->n && r->t[q] == '+', cue, dots = 0, spaces = 0, portugal = r->l->options & EU_PORTUGAL_NUMBERS;
    char key[16];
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
static size_t digits_letters(reader_t *r) {
    size_t a = run(r, r->p), q = r->p + a, s, z, letters;
    int spaced = 0, hyphen = 0;
    if (!a)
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
    if (!hyphen && !(letters == 1 && eu_cue_before(r->l, r->e, r->t, r->p, "label"))) {
        /* 150CV, 230V are amounts; 4K is not kelvin */
        char unit[16], per[16];
        if (unit_at(r, q, unit, sizeof(unit), per, sizeof(per)) && !(letters == 1 && r->t[s] == 'K'))
            return 0;
    }
    if (a >= 3 || r->t[r->p] == '0')
        add(r, "d%.*s", (int)a, r->t + r->p);
    else
        add(r, "n%.*ss", (int)a, r->t + r->p);
    add(r, "l%.*s", (int)letters, r->t + s);
    return z;
}
/* 20 × 30 cm, 3x4 */
static size_t size_at(reader_t *r) {
    eu_number_t part[3];
    size_t count = 0, q = r->p, end = 0, s, z, i;
    char key[16], per[16];
    int score = 0;
    while (count < 3 && eu_number(r->t, r->n, q, &part[count])) {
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
        score = eu_cue_near(r->l, r->e, r->t, r->n, "score") ||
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
    if (negative)
        add(r, "wminus");
    add(r, "n%us", power);
}
static size_t currency_first(reader_t *r);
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
    if (eu_number(r->t, r->n, q, &a)) {
        /* 2πr */
        if (starts(r, a.end, "\xcf\x80") && eu_res(r->l, r->e, "eu_word", "pi")) {
            put_number(r, &a, EU_ALONE);
            return operand(r, a.end);
        }
        if ((z = power_at(r, a.end, &power, &negative)) != 0) {
            put_number(r, &a, EU_ALONE);
            put_power(r, power, negative);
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
        {"=", "equals", 2}, {"\xe2\x89\xa0", "not_equal", 2}, {"\xe2\x89\xa4", "at_most", 2}, {"\xe2\x89\xa5", "at_least", 2},
        {"<", "less", 2}, {">", "greater", 2}, {"\xe2\x89\x88", "about_equal", 2}, {"+", "plus", 1}, {"\xc3\x97", "times", 1},
        {"\xc2\xb7", "times", 1}, {"*", "times", 1}, {"\xc3\xb7", "divided", 1}, {"\xc2\xb1", "plus_minus", 1},
        {"-", "minus", 0}, {"\xe2\x88\x92", "minus", 0}, {"\xe2\x80\x93", "minus", 0}, {":", "divided", 0}};
    size_t q, end = 0, i, count = 0, s, w;
    int strong = 0, relation = 0, power_seen, root = starts(r, r->p, "\xe2\x88\x9a");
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
        if (i == sizeof(ops) / sizeof(*ops))
            break;
        w = s + strlen(ops[i].s);
        /* a minus or a colon needs its spaces: 3-1 and 2:1 are other forms */
        if (ops[i].kind == 0 && !(spaced && eu_space(r->t, r->n, w)))
            break;
        before = r->g;
        add(r, "w%s", ops[i].word);
        q = operand(r, skip_space(r, w));
        if (!q) {
            r->g = before;
            break;
        }
        ++count;
        strong |= ops[i].kind == 1;
        relation |= ops[i].kind == 2;
    }
    if (is_word(r, end) || (is_digit(r, end)))
        return 0;
    return root || relation || (power_seen && !count) || (count && strong) ? end : 0;
}

/* … = c² at the start of a unit: the expression was cut before its sign */
static size_t operator_at(reader_t *r) {
    static const struct { const char *s, *word; } ops[] = {{"=", "equals"}, {"\xe2\x89\xa0", "not_equal"},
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
        return *ops[i].s == '<' || *ops[i].s == '>' ? 0 : r->p + strlen(ops[i].s);
    }
    return q;
}

/* ---- words, letters and marks ---- */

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
        } else if (starts(r, q, "\xc2\xaa") || starts(r, q, "\xc2\xba")) {
            key[used++] = r->t[q++];
            key[used++] = r->t[q++];
        } else if (eu_space(r->t, r->n, q) && used && key[used - 1] == '.' && is_word(r, q + eu_space(r->t, r->n, q))) {
            q += eu_space(r->t, r->n, q);
            continue;
        } else
            break;
        key[used] = 0;
        if (!is_word(r, q) && !(is_digit(r, q) && key[used - 1] != '.' && key[used - 1] != '/') &&
            eu_res(r->l, r->e, "eu_abbr", key)) {
            strcpy(best, key);
            end = q;
        }
    }
    if (!end)
        return 0;
    v = eu_res(r->l, r->e, "eu_abbr", best);
    used = strlen(best);
    /* a row may ask for what follows: #reading before a number, ^reading before a capital,
       &reading before a Roman numeral */
    if (*v == '#') {
        size_t s = skip_space(r, end);
        if (!is_digit(r, s) || (r->p && eu_digit(r->t[r->p - 1])) ||
            (r->p >= 2 && r->t[r->p - 1] == ' ' && eu_digit(r->t[r->p - 2])))
            return 0;
        ++v;
    } else if (*v == '&') {
        size_t stop;
        if (!eu_roman(r->t, r->n, skip_space(r, end), &stop))
            return 0;
        ++v;
    } else if (*v == '^') {
        const char *slash = strchr(v, '/');
        if (!eu_upper(r->t, r->n, skip_space(r, end)) || (best[used - 1] == '.' && !eu_space(r->t, r->n, end))) {
            /* Al. Santos alameda, al. b) alínea: the row of the small letter ends in a bar */
            char small[28];
            snprintf(small, sizeof(small), "%s|", best);
            if (!is_word(r, skip_space(r, end)) || !(v = eu_res(r->l, r->e, "eu_abbr", small)))
                return 0;
            add(r, "t%s", v);
            return end;
        }
        ++v;
        if (slash) {
            /* D. João dom, D. Lourdes dona */
            char name[32];
            eu_word(r->t, r->n, skip_space(r, end), name, sizeof(name));
            if (eu_gender(r->l, r->e, name) == EU_FEMININE)
                v = slash + 1;
            else {
                add(r, "t%.*s", (int)(slash - v), v);
                return end;
            }
        }
    } else if (*v == '~') {
        /* R. das Flores, na R. Augusta; not the initial of R. Moreira */
        size_t s = skip_space(r, end), b = r->p;
        char next[24];
        if (s == end)
            return 0;
        eu_word(r->t, r->n, s, next, sizeof(next));
        while (b && r->t[b - 1] == ' ')
            --b;
        if (!eu_cue_word(r->l, r->e, next, "of") &&
            !(eu_upper(r->t, r->n, s) && (!b || strchr(",(:;/-\n", r->t[b - 1]) || eu_cue_before(r->l, r->e, r->t, r->p, "street"))))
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
        if (dated) {
            add(r, "m%s", v);
            if (z > end && sentence_stops(r, z))
                add(r, ".");
            return z;
        }
    }
    if ((v = eu_res(r->l, r->e, "eu_weekday_abbr", w)) != NULL) {
        size_t d = dash(r, z), q = d ? skip_space(r, z + d) : s, e2;
        char second[24];
        if (z > end && is_digit(r, s)) {
            add(r, "t%s", v);
            return z;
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
static int plural(const char *word) {
    size_t n = strlen(word);
    return n && word[n - 1] == 's';
}
/* siglo XXI, Felipe VI, capítulo IV, XIV Congreso, MCMXXII */
static size_t roman_at(reader_t *r) {
    size_t end, b, s, z;
    char before[40], after[40], g;
    unsigned value = eu_roman(r->t, r->n, r->p, &end), most = r->l->roman_ordinal_most;
    int cardinal = 0, capital;
    if (!value || (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || r->t[r->p - 1] == '.')))
        return 0;
    if (end < r->n && r->t[end] == '.' && end + 1 < r->n && is_word(r, end + 1))
        return 0;
    b = eu_word_before(r->t, r->p, before, sizeof(before));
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
        g = eu_gender(r->l, r->e, before);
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
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-_@/.", r->t[r->p - 1])))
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
        if (d >= 4 || r->t[s] == '0')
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
        if (b == r->p || (q < r->n && r->t[q] == '.' && !sentence_stops(r, q + 1)) || (q < r->n && r->t[q] == '\''))
            return 0;
        if (eu_cue_word(r->l, r->e, w, "letter") ||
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
    if (q - p < 3 || (is_word(r, q) && r->t[p] != '#'))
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
static size_t number_at(reader_t *r) {
    eu_number_t a;
    size_t digits, z;
    unsigned power;
    int negative;
    if (!eu_number(r->t, r->n, r->p, &a))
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
        if (is_word(r, q) || is_digit(r, q) || count > 2 || a.mark)
            return 0;
        put_number(r, &a, EU_ALONE);
        add(r, "l%.*s", (int)count, r->t + a.end);
        return q;
    }
    /* 1 de maio, dia 1, 1 a 15 de junho */
    if (r->l->options & EU_FIRST_ORDINAL && is_one(&a) &&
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
        if (e > q && q > a.end && e - q > 3 && w[strlen(w) - 1] == 's' && !eu_cue_word(r->l, r->e, w, "no_noun") &&
            eu_gender(r->l, r->e, w)) {
            put_number(r, &a, eu_gender(r->l, r->e, w));
            return a.end;
        }
    }
    /* 0800: the free numbers of Brazil */
    if (r->l->options & EU_BRAZIL_NUMBERS && !a.mark && digits == 4 && a.zero_led && a.whole[1] != '0' &&
        !strcmp(a.whole + 2, "00")) {
        add(r, "n0s");
        add(r, "n%ss", a.whole + 1);
        return a.end;
    }
    if (!a.mark && !a.grouped &&
        (digits >= 5 || a.zero_led || (digits >= 4 && eu_cue_before(r->l, r->e, r->t, r->p, "code")) ||
         /* o seu código para abrir o cacifo é 6047 */
         (digits >= 4 && eu_cue_before(r->l, r->e, r->t, r->p, "code_is") && eu_cue_near(r->l, r->e, r->t, r->n, "code_word")))) {
        add(r, "d%s", a.whole);
        return a.end;
    }
    /* 1:50.000, 3:1 */
    if (!a.mark && a.end + 1 < r->n && r->t[a.end] == ':' && is_digit(r, a.end + 1)) {
        eu_number_t b;
        if (eu_number(r->t, r->n, a.end + 1, &b) && !b.mark && !is_word(r, b.end)) {
            add(r, "n%ss", a.whole);
            add(r, "wto");
            add(r, "n%ss", b.whole);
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
    put_number(r, &a,
               eu_cue_before(r->l, r->e, r->t, r->p, "label") ? EU_ALONE
                                                                : eu_agreement(r->l, r->e, r->t, r->n, a.end));
    return a.end;
}
typedef size_t (*form_t)(reader_t *r);
static size_t amount_at(reader_t *r) {
    eu_number_t a;
    return eu_number(r->t, r->n, r->p, &a) && !a.zero_led ? amount(r, &a) : 0;
}
/* −4 °C, +1,8 %, ±0,1 mm, UTC-5 */
static size_t currency_first(reader_t *r);
static size_t signed_at(reader_t *r) {
    size_t p = r->p, w = dash(r, p), z;
    const char *word = w ? "minus" : r->t[p] == '+' ? "plus" : starts(r, p, "\xc2\xb1") ? "plus_minus" : NULL;
    eu_number_t a;
    if (!word)
        return 0;
    if (!w)
        w = r->t[p] == '+' ? 1 : 2;
    if (!eu_number(r->t, r->n, p + w, &a) && !(currency_at(r, p + w, (char[8]){0}, 8)))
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
    if (!eu_number(r->t, r->n, skip_space(r, q), &a)) {
        /* importe en €, precios en USD: the sign alone */
        if (is_word(r, r->p) && q - r->p != 3)
            return 0;
        add(r, "c%s.2", code);
        return money_per(r, q);
    }
    if ((z = scale_at(r, a.end, word, sizeof(word))) != 0) {
        put_number(r, &a, a.mark ? EU_ALONE : EU_MASCULINE);
        full_scale(r, word, sizeof(word), is_one(&a));
        add(r, "t%s", word);
        if (strcmp(word, "mil"))
            add(r, "wof");
        add(r, "c%s.2", code);
        return money_per(r, z);
    }
    /* R$ 100-200 */
    if (!a.mark && (z = dash(r, a.end)) != 0 && is_digit(r, a.end + z)) {
        eu_number_t b;
        if (eu_number(r->t, r->n, a.end + z, &b) && !b.mark && !is_word(r, b.end) && strlen(b.whole) >= strlen(a.whole) &&
            !(dash(r, b.end) && is_digit(r, b.end + dash(r, b.end)))) {
            noun_t c;
            if (!noun_row(r, "eu_currency", code, 0, &c))
                return 0;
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
        add(r, word && !strcmp(word, w) ? "u%s.1" : "u%s.2", key);
    }
    if (*per) {
        add(r, "wper");
        add(r, "u%s.1", per);
    }
    return q;
}
static size_t number_sign(reader_t *r) {
    /* n.º 14, nº 3, # 5 are rows of eu_abbr; the sign alone before digits */
    if (r->t[r->p] == '#' && is_digit(r, r->p + 1)) {
        add(r, "wnumber");
        return r->p + 1;
    }
    return 0;
}
size_t ttf_european_classify(const ttf_european_t *l, const ttf_pack_input_t *in, ttf_semantic_t *s) {
    static const struct { form_t form; const char *mode; } at_digit[] = {
        {phone_brazil, "phone"}, {written_code, "code"}, {labelled_code, "code"}, {weekday_ordinal, "date"}, {date_named, "date"}, {date_at, "date"},      {dotted_at, "version"},     {duration_at, "duration"}, {hours_range, "time"}, {hour_span, "time"},
        {phone_at, "phone"},    {time_at, "time"},          {maths_at, "math"},        {size_at, "size"},
        {ordinal_at, "ordinal"}, {slash_at, "fraction"}, {fraction_at, "fraction"}, {range_at, "range"},       {digits_letters, "code"},
        {amount_at, "amount"},  {number_at, "number"}};
    static const struct { form_t form; const char *mode; } at_mark[] = {
        {phone_brazil, "phone"}, {phone_at, "phone"}, {maths_at, "math"}, {fraction_at, "fraction"}, {signed_at, "sign"}, {currency_first, "amount"}, {unit_alone, "amount"}, {number_sign, "number"}, {operator_at, "math"}, {ampersand, "abbr"}};
    static const struct { form_t form; const char *mode; } at_letter[] = {
        {written_code, "code"}, {labelled_code, "code"}, {currency_first, "amount"}, {unit_alone, "amount"}, {maths_at, "math"}, {version_at, "version"}, {calendar_at, "date"}, {abbreviation_at, "abbr"}, {letters_at, "code"}, {roman_at, "roman"}, {code_at, "code"}};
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
        add(&r, "=");
        return finish(l, in, s, &r, end, mode);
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
        if (at_mark[i].form == phone_at && r.t[r.p] != '+')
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

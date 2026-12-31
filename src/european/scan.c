/* Written forms shared by the European packs: letters, words around a number, numbers with a comma
   decimal, Roman numerals and the gender of the counted noun. */
#include "european.h"
#include "../language/latin_language.h"

const char *eu_res(const ttf_european_t *l, const ttf_engine_t *e, const char *kind, const char *key) {
    const char *v = ttf_resource_get(e, kind, l->tag, key, NULL);
    return v || !l->base ? v : ttf_resource_get(e, kind, l->base, key, NULL);
}
int eu_digit(char c) {
    return c >= '0' && c <= '9';
}
int eu_alpha(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
size_t eu_letter(const char *t, size_t n, size_t p) {
    uint32_t cp;
    size_t w;
    if (p >= n || ttf_utf8_decode(t + p, n - p, &cp, &w) != 1)
        return 0;
    if (cp < 0x80)
        return eu_alpha((char)cp);
    return cp != 0xaa && cp != 0xba && cp != 0xd7 && cp != 0xf7 && cp >= 0xc0 && cp <= 0x24f ? w : 0;
}
int eu_letter_before(const char *t, size_t p) {
    size_t b = p;
    if (!p)
        return 0;
    do
        --b;
    while (b && ((unsigned char)t[b] & 0xc0) == 0x80);
    return eu_letter(t, p, b) == p - b;
}
int eu_upper(const char *t, size_t n, size_t p) {
    if (p >= n)
        return 0;
    if ((unsigned char)t[p] < 0x80)
        return t[p] >= 'A' && t[p] <= 'Z';
    return p + 1 < n && (unsigned char)t[p] == 0xc3 && (unsigned char)t[p + 1] >= 0x80 &&
           (unsigned char)t[p + 1] <= 0x9e && (unsigned char)t[p + 1] != 0x97;
}
size_t eu_space(const char *t, size_t n, size_t p) {
    if (p < n && t[p] == ' ')
        return 1;
    if (p + 2 <= n && !memcmp(t + p, "\xc2\xa0", 2))
        return 2;
    if (p + 3 <= n && (!memcmp(t + p, "\xe2\x80\xaf", 3) || !memcmp(t + p, "\xe2\x80\x89", 3)))
        return 3;
    return 0;
}
size_t eu_word(const char *t, size_t n, size_t p, char *out, size_t cap) {
    return ttf_latin_word(t, n, p, out, cap);
}
size_t eu_word_before(const char *t, size_t p, char *out, size_t cap) {
    size_t e = p, b;
    *out = 0;
    if (e && t[e - 1] == ' ')
        --e;
    else if (e >= 2 && !memcmp(t + e - 2, "\xc2\xa0", 2))
        e -= 2;
    b = e;
    while (b && eu_letter_before(t, b)) {
        --b;
        while (b && ((unsigned char)t[b] & 0xc0) == 0x80)
            --b;
    }
    if (b == e)
        return p;
    ttf_latin_word(t, e, b, out, cap);
    return b;
}
/* Case folding for ASCII and U+00C0..U+00DE. */
static int same_folded(const char *a, const char *b, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'A' && x <= 'Z')
            x = (unsigned char)(x + 32);
        else if (i && (unsigned char)a[i - 1] == 0xc3 && x >= 0x80 && x <= 0x9e && x != 0x97)
            x = (unsigned char)(x + 32);
        if (x != y)
            return 0;
    }
    return 1;
}
int eu_before(const char *t, size_t p, const char *phrases) {
    const char *w = phrases;
    size_t e = p;
    while (e && (t[e - 1] == ' ' || t[e - 1] == '(' || t[e - 1] == '"' || t[e - 1] == ':'))
        --e;
    while (e >= 2 && (!memcmp(t + e - 2, "\xc2\xa0", 2) || !memcmp(t + e - 2, "\xc2\xab", 2)))
        e -= 2;
    while (*w) {
        const char *bar = strchr(w, '|');
        size_t n = bar ? (size_t)(bar - w) : strlen(w);
        if (n && e >= n && same_folded(t + e - n, w, n) && !(e > n && eu_letter_before(t, e - n)))
            return 1;
        w += n + (bar != NULL);
    }
    return 0;
}
int eu_cue_before(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t p, const char *cue) {
    const char *phrases = eu_res(l, e, "eu_cue", cue);
    if (phrases && p > 3 && l->options & EU_LATER && !memcmp(t + p - 3, "\xe2\x80\x99", 3)) {
        /* all’88: the cues are written with the plain apostrophe */
        char near[40];
        size_t from = p > 36 ? p - 36 : 0, n;
        while (from < p && ((unsigned char)t[from] & 0xc0) == 0x80)
            ++from;
        n = p - 3 - from;
        memcpy(near, t + from, n);
        near[n] = '\'';
        near[n + 1] = 0;
        return eu_before(near, n + 1, phrases);
    }
    return phrases && eu_before(t, p, phrases);
}
int eu_cue_word(const ttf_european_t *l, const ttf_engine_t *e, const char *word, const char *cue) {
    const char *w = eu_res(l, e, "eu_cue", cue);
    size_t length = strlen(word);
    while (w && length && *w) {
        const char *bar = strchr(w, '|');
        size_t n = bar ? (size_t)(bar - w) : strlen(w);
        if (n == length && !memcmp(w, word, n))
            return 1;
        w += n + (bar != NULL);
    }
    return 0;
}
int eu_cue_near(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, const char *cue) {
    const char *phrases = eu_res(l, e, "eu_cue", cue);
    size_t p;
    for (p = 1; phrases && p <= n; ++p)
        if ((p == n || !eu_letter(t, n, p)) && eu_letter_before(t, p) && eu_before(t, p, phrases))
            return 1;
    return 0;
}
static size_t digits_at(const char *t, size_t n, size_t p) {
    size_t q = p;
    while (q < n && eu_digit(t[q]))
        ++q;
    return q - p;
}
static int add_digits(char *out, size_t cap, const char *s, size_t n) {
    size_t used = strlen(out);
    if (used + n >= cap)
        return 0;
    memcpy(out + used, s, n);
    out[used + n] = 0;
    return 1;
}
int eu_number(const char *t, size_t n, size_t p, eu_number_t *out) {
    size_t head = digits_at(t, n, p), q = p + head, w;
    char group = 0;
    memset(out, 0, sizeof(*out));
    if (!head || !add_digits(out->whole, sizeof(out->whole), t + p, head))
        return 0;
    out->zero_led = head > 1 && t[p] == '0';
    /* 1.347.000, 16 000: groups of exactly three after one to three digits */
    if (head <= 3 && t[p] != '0')
        for (;;) {
            char mark = q < n ? t[q] : 0;
            w = mark == '.' || mark == '\'' ? 1 : eu_space(t, n, q);
            if (!w || digits_at(t, n, q + w) != 3 || (group && group != (mark == '.' || mark == '\'' ? mark : ' ')))
                break;
            /* a space groups only before the end of the digits: 16 000 familias, not 2 100 mg tablets */
            group = mark == '.' || mark == '\'' ? mark : ' ';
            if (!add_digits(out->whole, sizeof(out->whole), t + q + w, 3))
                return 0;
            q += w + 3;
            out->grouped = 1;
        }
    /* 1,250,000: a comma that comes twice groups */
    if (!group && head <= 3 && t[p] != '0' && q + 4 < n && t[q] == ',' && digits_at(t, n, q + 1) == 3 && t[q + 4] == ',' && digits_at(t, n, q + 5) == 3) {
        while (q < n && t[q] == ',' && digits_at(t, n, q + 1) == 3) {
            if (!add_digits(out->whole, sizeof(out->whole), t + q + 1, 3))
                return 0;
            q += 4;
        }
        group = ',';
        out->grouped = 1;
    }
    if (!group && head <= 3 && q < n && t[q] == ',' && digits_at(t, n, q + 1) == 3 && q + 4 < n && t[q + 4] == '.' &&
        digits_at(t, n, q + 5) == 2) {
        /* 1,250.00: American grouping, told by its two marks */
        add_digits(out->whole, sizeof(out->whole), t + q + 1, 3);
        q += 4;
        group = ',';
        out->grouped = 1;
    }
    if (q < n && ((t[q] == ',' && group != ',') || t[q] == '\'' || (t[q] == '.' && (!group || group == ',')))) {
        size_t part = digits_at(t, n, q + 1);
        if (part && part < sizeof(out->part) && !(t[q] == '\'' && part != 1 && part != 2)) {
            out->mark = t[q] == '.' ? '.' : ',';
            add_digits(out->part, sizeof(out->part), t + q + 1, part);
            q += 1 + part;
        }
    }
    /* 100mila, 3 mila: Italian writes the thousands as a word */
    if (!out->mark && !out->zero_led && out->whole[0] != '0') {
        size_t s = q + eu_space(t, n, q);
        if (s + 4 <= n && !memcmp(t + s, "mila", 4) && !eu_letter(t, n, s + 4) && add_digits(out->whole, sizeof(out->whole), "000", 3)) {
            out->grouped = 1;
            q = s + 4;
        }
    }
    out->end = q;
    return 1;
}
/* One comma before exactly three digits is a decimal in these languages. English texts group so, and a
   text says which it is: $29,521 has no such cents, 16,943 inhabitants are whole ones, and three zeros
   say nothing after a decimal comma. 42,195 km and 1,395 millones stay decimals. */
static int comma_thousands(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, size_t p, const eu_number_t *a, int pair) {
    size_t whole = strlen(a->whole), s, end;
    char w[40];
    int zeros = !strcmp(a->part, "000"), dollars;
    if (a->mark != ',' || a->grouped || a->zero_led || a->whole[0] == '0' || whole > 3 || strlen(a->part) != 3 ||
        (a->end < n && (eu_letter(t, n, a->end) || t[a->end] == ':')))
        return 0;
    s = a->end + eu_space(t, n, a->end);
    end = s > a->end ? eu_word(t, n, s, w, sizeof(w)) : s;
    if (end > s && eu_cue_word(l, e, w, "scale"))
        return 0;
    dollars = (p && t[p - 1] == '$') || (p > 1 && t[p - 1] == ' ' && t[p - 2] == '$') || (p > 1 && !memcmp(t + p - 2, "\xc2\xa3", 2));
    /* 1,087 dólares, $1,087: a rate has three decimals; $1,500 and $9,702 are thousands */
    if (whole == 1 && strcmp(a->part + 1, "00") && ((dollars && a->whole[0] == '1') || (end > s && eu_cue_word(l, e, w, "rate_noun"))))
        return 0;
    if (dollars || (end > s && eu_cue_word(l, e, w, "whole_noun")))
        return 1;
    /* 1/500,000 */
    if (zeros && p > 1 && t[p - 1] == '/' && t[p - 2] == '1' && (p == 2 || !eu_digit(t[p - 3])))
        return 1;
    /* 50,000 pruebas, but 3,000 kg */
    if (zeros && end > s + 3 && !eu_cue_word(l, e, w, "no_noun") && !eu_res(l, e, "eu_unit", w))
        return 1;
    /* 1,500-2,000 esemplari */
    if (!pair && a->end < n) {
        size_t d = t[a->end] == '-' ? 1 : a->end + 3 <= n && !memcmp(t + a->end, "\xe2\x80\x93", 3) ? 3 : 0;
        eu_number_t b;
        if (d && eu_number(t, n, a->end + d, &b) && comma_thousands(l, e, t, n, a->end + d, &b, 1))
            return 1;
    }
    return 0;
}
int eu_count(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, size_t p, eu_number_t *out) {
    if (!eu_number(t, n, p, out))
        return 0;
    if (comma_thousands(l, e, t, n, p, out, 0)) {
        memcpy(out->whole + strlen(out->whole), out->part, 4);
        *out->part = 0;
        out->mark = 0;
        out->grouped = 1;
    }
    return 1;
}
size_t eu_short_scale(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, const eu_number_t *a) {
    size_t q = a->end, z;
    char w[40];
    if (q >= n || (t[q] != 'k' && t[q] != 'K' && t[q] != 'M') || a->grouped || a->zero_led || strlen(a->part) > 3 ||
        (q + 1 < n && (eu_letter(t, n, q + 1) || eu_digit(t[q + 1]) || t[q + 1] == '/')) || (a->whole[0] == '0' && t[q] != 'M'))
        return 0;
    if (a->mark == ',')
        return q + 1;
    if (a->mark || (z = eu_word(t, n, q + 1 + eu_space(t, n, q + 1), w, sizeof(w))) <= q + 1)
        return 0;
    /* 2M de euros, 3M d'euros */
    if (t[q] == 'M' && eu_cue_word(l, e, w, "of")) {
        z += z < n && t[z] == '\'' ? 1 : z + 3 <= n && !memcmp(t + z, "\xe2\x80\x99", 3) ? 3 : eu_space(t, n, z);
        if (eu_word(t, n, z, w, sizeof(w)) <= z)
            return 0;
    }
    return eu_cue_word(l, e, w, "short_scale") ? q + 1 : 0;
}
size_t eu_tilde(const char *t, size_t n, size_t p) {
    size_t w = p < n && t[p] == '~'                                       ? 1
               : p + 3 <= n && (!memcmp(t + p, "\xef\xbd\x9e", 3) || !memcmp(t + p, "\xe3\x80\x9c", 3)) ? 3
                                                                          : 0,
           b = p;
    while (b && t[b - 1] == ' ')
        --b;
    return w && b && (eu_digit(t[b - 1]) || t[b - 1] == '%') && digits_at(t, n, p + w + eu_space(t, n, p + w)) ? w : 0;
}
void eu_money_commas(const ttf_european_t *l, const ttf_engine_t *e, const char *code, eu_number_t *a) {
    const char *v = eu_res(l, e, "eu_currency", code);
    int bars = 0;
    if (!v || a->mark != ',' || a->grouped || strlen(a->part) != 3 || a->whole[0] == '0')
        return;
    for (; *v; ++v)
        bars += *v == '/';
    /* a currency without a hundredth (yen, won) has no decimals; 1,000 of another is a round thousand */
    if (bars > 2 && (strcmp(a->part, "000") || !strcmp(code, "EUR")))
        return;
    if (!add_digits(a->whole, sizeof(a->whole), a->part, 3))
        return;
    a->part[0] = 0;
    a->mark = 0;
    a->grouped = 1;
}
unsigned eu_value(const char *digits, size_t n) {
    unsigned v = 0;
    size_t i;
    for (i = 0; i < n && v < 100000000u; ++i)
        v = v * 10 + (unsigned)(digits[i] - '0');
    return v;
}
unsigned eu_roman(const char *t, size_t n, size_t p, size_t *end) {
    static const struct { const char *s; unsigned v; } parts[] = {
        {"M", 1000}, {"CM", 900}, {"D", 500}, {"CD", 400}, {"C", 100}, {"XC", 90}, {"L", 50},
        {"XL", 40},  {"X", 10},   {"IX", 9},  {"V", 5},    {"IV", 4},  {"I", 1}};
    size_t q = p, i;
    unsigned value = 0;
    for (i = 0; i < sizeof(parts) / sizeof(*parts); ++i) {
        size_t w = strlen(parts[i].s), times = 0;
        while (q + w <= n && !memcmp(t + q, parts[i].s, w) && times < (parts[i].v == 1000 || w == 1 ? 3u : 1u)) {
            value += parts[i].v;
            q += w;
            ++times;
            if (parts[i].v == 5 || parts[i].v == 50 || parts[i].v == 500)
                break;
        }
    }
    if (q == p || eu_letter(t, n, q) || (q < n && eu_digit(t[q])))
        return 0;
    *end = q;
    return value;
}
int eu_date_ok(unsigned day, unsigned month) {
    static const unsigned char most[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month >= 1 && month <= 12 && day >= 1 && day <= most[month - 1];
}
static int sounds_open(const char *w) {
    w += *w == 'h';
    return (*w && strchr("aeiou", *w)) || (unsigned char)*w == 0xc3;
}
char eu_one_form(const ttf_european_t *l, char gender, const char *w) {
    if (!(l->options & EU_SOUND_ARTICLES) || (gender != EU_MASCULINE && gender != EU_FEMININE))
        return gender;
    if (gender == EU_FEMININE)
        return sounds_open(w) ? 'v' : EU_FEMININE;
    return (*w == 's' && w[1] && !strchr("aeiou", w[1]) && (unsigned char)w[1] < 0x80) || *w == 'z' || *w == 'x' || *w == 'y' ||
                   !strncmp(w, "gn", 2) || !strncmp(w, "ps", 2) || !strncmp(w, "pn", 2)
               ? 'z'
               : EU_MASCULINE;
}
int eu_elides(const ttf_european_t *l, const ttf_engine_t *e, const char *word) {
    char first[32];
    if (!(l->options & EU_ELIDES))
        return 0;
    ttf_latin_word(word, strlen(word), 0, first, sizeof(first));
    return first[0] && (strchr("aeiouh", first[0]) || !strncmp(first, "\xc5\x93", 2) ||
                        ((unsigned char)first[0] == 0xc3 && (unsigned char)first[1] != 0xa7)) &&
           !eu_cue_word(l, e, first, "aspirated");
}
/* An exact row, else the longest ending: eu_gender <tag> día m, eu_gender_ending <tag> ción f. */
char eu_gender(const ttf_european_t *l, const ttf_engine_t *e, const char *word) {
    const char *v = eu_res(l, e, "eu_gender", word), *p;
    if (v)
        return *v;
    for (p = word; *p; ++p)
        if (((unsigned char)*p & 0xc0) != 0x80 && strlen(p) <= 12 && (v = eu_res(l, e, "eu_gender_ending", p)) != NULL)
            return *v;
    return 0;
}
char eu_agreement(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, size_t p) {
    char w[48], g;
    size_t q = p, k, end;
    if (l->options & (EU_DECIMAL_AGREES | EU_ELIDES)) {
        /* de 2 a 5 colheres, 2 ou 3 pessoas: the noun stands behind the second number */
        eu_number_t next;
        size_t space = eu_space(t, n, q);
        end = space ? eu_word(t, n, q + space, w, sizeof(w)) : q;
        if (space && end > q + space && (eu_cue_word(l, e, w, "to") || eu_cue_word(l, e, w, "and") || eu_cue_word(l, e, w, "or")) &&
            (space = eu_space(t, n, end)) != 0 && eu_number(t, n, end + space, &next)) {
            size_t noun, stop, half = 0;
            /* 1 e 1/2 xícara */
            if (next.end + 1 < n && t[next.end] == '/' && eu_digit(t[next.end + 1]))
                for (half = 1, ++next.end; next.end < n && eu_digit(t[next.end]);)
                    ++next.end;
            noun = next.end + eu_space(t, n, next.end);
            stop = eu_word(t, n, noun, w, sizeof(w));
            if (noun > next.end && stop > noun && !eu_cue_word(l, e, w, "no_noun") && (half || w[strlen(w) - 1] == 's' || (l->options & EU_ELIDES && w[strlen(w) - 1] == 'x')) &&
                ((g = eu_gender(l, e, w)) == EU_MASCULINE || g == EU_FEMININE))
                return g;
            return EU_ALONE;
        }
    }
    for (k = 0; k < 3; ++k) {
        size_t space = eu_space(t, n, q);
        if (!space)
            return k ? EU_MASCULINE : EU_ALONE;
        q += space;
        end = eu_word(t, n, q, w, sizeof(w));
        if (end == q || !*w)
            return k ? EU_MASCULINE : EU_ALONE;
        /* 230 de ellas, 1 y 2: a function word is no noun */
        if (eu_cue_word(l, e, w, "no_noun"))
            return k ? EU_MASCULINE : EU_ALONE;
        /* Sporting 2-1 Benfica: a name is not counted */
        if (l->options & EU_DECIMAL_AGREES && eu_upper(t, n, q) && w[strlen(w) - 1] != 's')
            return k ? EU_MASCULINE : EU_ALONE;
        if ((g = eu_gender(l, e, w)) == EU_MASCULINE || g == EU_FEMININE)
            return g;
        /* 31 grandes ciudades: the word after an adjective that shows no gender */
        if (l->options & EU_DECIMAL_AGREES && w[strlen(w) - 1] != 's')
            return EU_MASCULINE; /* 1755 destruiu grande parte */
        q = end;
    }
    return EU_MASCULINE;
}

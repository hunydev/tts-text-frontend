/* Speaks a program of the European packs (european.h) and checks their resource rows. */
#include "european.h"
#include "../resource/validation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRY(x)                                                                                     \
    do {                                                                                           \
        ttf_status_t try_status = (x);                                                             \
        if (try_status != TTF_OK)                                                                  \
            return try_status;                                                                     \
    } while (0)

/* A reading, with one space before it unless it starts the output. `-` stands for nothing. */
static ttf_status_t put(ttf_buffer_t *b, const char *s, size_t n) {
    if (n == 1 && *s == '-')
        return TTF_OK;
    if (b->length && b->data[b->length - 1] != ' ' && b->data[b->length - 1] != '\'')
        TRY(ttf_buffer_puts(b, " "));
    return ttf_buffer_append(b, s, n);
}
static ttf_status_t row(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *kind,
                        const char *key) {
    const char *v = eu_res(l, e, kind, key);
    return v ? put(b, v, strlen(v)) : TTF_ERESOURCE;
}
static ttf_status_t cardinal(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n,
                             char agreement) {
    while (n > 1 && *s == '0')
        ++s, --n;
    return l->cardinal(e, b, s, n, agreement);
}
static ttf_status_t digits(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i)
        if (eu_digit(s[i]))
            TRY(l->cardinal(e, b, s + i, 1, EU_ALONE));
    return TTF_OK;
}
static ttf_status_t letters(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i) {
        char key[2] = {(char)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] | 0x20 : s[i]), 0};
        TRY(row(l, e, b, "eu_letter", key));
    }
    return TTF_OK;
}
/* 7,25 siete coma veinticinco; 0,05 cero coma cero cinco; four digits or more one by one */
static ttf_status_t decimal(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n,
                            char agreement) {
    const char *mark = memchr(s, ',', n) ? (const char *)memchr(s, ',', n) : (const char *)memchr(s, '.', n);
    size_t whole, part;
    if (!mark)
        return TTF_EINVAL;
    whole = (size_t)(mark - s);
    part = n - whole - 1;
    TRY(cardinal(l, e, b, s, whole, agreement));
    TRY(row(l, e, b, "eu_word", l->options & (EU_ELIDES | EU_GERMAN) && *mark == '.' ? "dot" : "comma")); /* tableau 3.2 */
    ++mark;
    if (part > 3 || l->options & EU_GERMAN)
        return digits(l, e, b, mark, part);
    while (part > 1 && *mark == '0') {
        TRY(l->cardinal(e, b, "0", 1, EU_ALONE));
        ++mark, --part;
    }
    return l->cardinal(e, b, mark, part, EU_ALONE);
}
static ttf_status_t noun(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *kind,
                         const char *item, size_t n, int of) {
    char key[24];
    const char *v, *end;
    int field;
    if (n < 3 || n - 2 >= sizeof(key) || item[n - 2] != '.')
        return TTF_EINVAL;
    memcpy(key, item, n - 2);
    key[n - 2] = 0;
    if (!(v = eu_res(l, e, kind, key)))
        return TTF_ERESOURCE;
    /* 1 singular, 2 plural, 3 and 4 the hundredth part: one/many/gender/one/many/gender */
    field = item[n - 1] == '1' ? 0 : item[n - 1] == '2' ? 1 : item[n - 1] == '3' ? 3 : 4;
    for (; field; --field) {
        if (!(v = strchr(v, '/')))
            return TTF_ERESOURCE;
        ++v;
    }
    end = strchr(v, '/');
    /* un millón de euros, un million d'euros */
    if (of)
        TRY(row(l, e, b, "eu_word", eu_elides(l, e, v) ? "of_v" : "of"));
    return put(b, v, end ? (size_t)(end - v) : strlen(v));
}
static int millions(const char *s, size_t n) {
    size_t i;
    if (n < 7)
        return 0;
    for (i = n - 6; i < n; ++i)
        if (s[i] != '0')
            return 0;
    return 1;
}
static int vowelless(const char *w, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i)
        if ((unsigned char)w[i] >= 0x80 || strchr("aeiouyAEIOUY", w[i]))
            return 0;
    return 1;
}
/* reservas@hostalmarina.es, www.x.org/ayuda, #MadridEnBici, informe_final.pdf */
static ttf_status_t net(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n, int tag) {
    size_t i = 0;
    /* https:// is not said */
    if (l->options & (EU_ELIDES | EU_GERMAN) && !tag && n > 8 && !memcmp(s, "http", 4))
        i = !memcmp(s + 4, "://", 3) ? 7 : !memcmp(s + 4, "s://", 4) ? 8 : 0;
    while (i < n) {
        size_t z = i, w;
        char word[48], sign[2] = {s[i], 0};
        if (eu_digit(s[i])) {
            while (z < n && eu_digit(s[z]))
                ++z;
            if (z - i > 4 || (z - i > 1 && s[i] == '0'))
                TRY(digits(l, e, b, s + i, z - i));
            else
                TRY(cardinal(l, e, b, s + i, z - i, EU_ALONE));
        } else if (eu_letter(s, n, i)) {
            while ((w = eu_letter(s, n, z)) != 0 && !(tag && z > i && eu_upper(s, n, z) && !eu_upper(s, n, z - 1)))
                z += w;
            /* #OTANMadrid: capitals, then a word */
            if (tag && z - i > 2 && eu_upper(s, n, i) && eu_upper(s, n, i + 1) && !eu_upper(s, n, z - 1)) {
                for (w = i + 1; w + 1 < z && eu_upper(s, n, w + 1); ++w)
                    ;
                z = w;
            }
            eu_word(s, z, i, word, sizeof(word));
            if (eu_res(l, e, "eu_net_word", word))
                TRY(row(l, e, b, "eu_net_word", word));
            else if (vowelless(s + i, z - i) && z - i < 8)
                TRY(letters(l, e, b, s + i, z - i));
            else
                TRY(put(b, s + i, z - i));
        } else {
            z = i + 1;
            if (s[i] == '#' && !i)
                TRY(row(l, e, b, "eu_word", "hashtag"));
            else
                TRY(row(l, e, b, "eu_net_sign", sign));
        }
        i = z;
    }
    return TTF_OK;
}
static ttf_status_t say(const ttf_european_t *l, const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface,
                        size_t length, ttf_buffer_t *b) {
    char g[2 * TTF_IR_VALUE_SIZE];
    const char *it = g;
    int of = 0;
    snprintf(g, sizeof(g), "%s%s", s->value, s->secondary);
    while (*it) {
        const char *bar = strchr(it, '|'), *data = it + 1;
        size_t n = bar ? (size_t)(bar - it) : strlen(it);
        char kind = *it, key[24];
        if (!n)
            return TTF_EINVAL;
        --n;
        switch (kind) {
        case 'n':
            if (n < 2)
                return TTF_EINVAL;
            TRY(cardinal(l, e, b, data, n - 1, data[n - 1]));
            break;
        case 'x':
            if (n < 4)
                return TTF_EINVAL;
            TRY(decimal(l, e, b, data, n - 1, data[n - 1]));
            break;
        case 'o':
            if (n < 2)
                return TTF_EINVAL;
            TRY(l->ordinal(e, b, eu_value(data, n - 1), data[n - 1]));
            break;
        case 'd':
            TRY(digits(l, e, b, data, n));
            break;
        case 'p': {
            /* três cinco cinco meia: six on the telephone in Brazil */
            const char *six = eu_res(l, e, "eu_word", "phone6");
            size_t i;
            for (i = 0; i < n; ++i)
                if (data[i] == '6' && six)
                    TRY(put(b, six, strlen(six)));
                else
                    TRY(digits(l, e, b, data + i, 1));
            break;
        }
        case 'l':
            TRY(letters(l, e, b, data, n));
            break;
        case 't':
            TRY(put(b, data, n));
            break;
        case 'w':
        case 'm':
            if (n >= sizeof(key))
                return TTF_EINVAL;
            memcpy(key, data, n);
            key[n] = 0;
            TRY(row(l, e, b, kind == 'w' ? "eu_word" : "eu_month", key));
            break;
        case 'u':
        case 'c':
            TRY(noun(l, e, b, kind == 'u' ? "eu_unit" : "eu_currency", data, n, of));
            break;
        case 'k': {
            unsigned hour, minute;
            int second = -1;
            const char *a = strchr(data, ':'), *c = a ? strchr(a + 1, ':') : NULL;
            if (!c || c >= data + n)
                return TTF_EINVAL;
            hour = (unsigned)atoi(data);
            minute = (unsigned)atoi(a + 1);
            if (eu_digit(c[1]))
                second = atoi(c + 1);
            TRY(l->clock(e, b, hour, minute, second, data[n - 1]));
            break;
        }
        case 'q': {
            const char *slash = strchr(data, '/');
            if (!slash || n < 5)
                return TTF_EINVAL;
            TRY(l->fraction(e, b, (unsigned)atoi(data), (unsigned)atoi(slash + 1), data[n - 2],
                            data[n - 1] == 'u' ? 1 : data[n - 1] == 'p' ? 2 : data[n - 1] == 'o' ? 3 : 0));
            break;
        }
        case '=':
            /* the hashtag #x: the word for the sign stands before it */
            if (n && length) {
                TRY(net(l, e, b, surface + 1, length - 1, 1));
                break;
            }
            TRY(net(l, e, b, surface, length, !strcmp(s->unit + strlen(s->unit) - 4, "-tag")));
            break;
        case '.':
            TRY(ttf_buffer_puts(b, "."));
            break;
        case '<':
        case '>':
            if (!b->length || b->data[b->length - 1] != ' ')
                TRY(ttf_buffer_puts(b, " "));
            break;
        default:
            return TTF_EINVAL;
        }
        of = kind == 'n' && millions(data, n - 1);
        if (!bar)
            break;
        it = bar + 1;
    }
    return TTF_OK;
}

/* {@math}: the canonical expression, its operands and operators one space apart (4 - 3, 3 x + 2 = 11). */
static ttf_status_t expression(const ttf_european_t *l, const ttf_engine_t *e, ttf_buffer_t *b, const char *v) {
    static const struct { const char *sign, *word; } ops[] = {
        {"+", "plus"}, {"-", "minus"}, {"\xc3\x97", "times"}, {"*", "times"}, {"\xc3\xb7", "divided"}, {"/", "divided"},
        {"=", "equals"}, {"\xe2\x89\xa0", "not_equal"}, {"<", "less"}, {">", "greater"}, {"\xe2\x89\xa4", "at_most"},
        {"\xe2\x89\xa5", "at_least"}, {"\xe2\x89\x88", "about_equal"}};
    while (*v) {
        size_t n = strcspn(v, " "), i;
        if (eu_digit(*v) || (*v == '-' && n > 1)) {
            if (*v == '-') {
                TRY(row(l, e, b, "eu_word", "minus"));
                ++v, --n;
            }
            TRY(memchr(v, ',', n) ? decimal(l, e, b, v, n, EU_ALONE) : cardinal(l, e, b, v, n, EU_ALONE));
        } else if (n == 1 && eu_alpha(*v))
            TRY(letters(l, e, b, v, 1));
        else {
            for (i = 0; i < sizeof(ops) / sizeof(*ops); ++i)
                if (strlen(ops[i].sign) == n && !memcmp(v, ops[i].sign, n))
                    break;
            if (i == sizeof(ops) / sizeof(*ops))
                return TTF_EINVAL;
            TRY(row(l, e, b, "eu_word", ops[i].word));
        }
        v += n;
        while (*v == ' ')
            ++v;
    }
    return TTF_OK;
}

/* The object a control asked for (3{@ordinal}, 2025-10-15{@date}), written back in the form this pack
   reads; *handled 0 leaves it to the shared path. */
static ttf_status_t control(const ttf_european_t *l, const ttf_engine_t *e, const ttf_semantic_t *s, ttf_buffer_t *b,
                            int *handled) {
    char v[TTF_IR_VALUE_SIZE], second[TTF_IR_VALUE_SIZE], text[2 * TTF_IR_VALUE_SIZE + 48];
    const char *mark;
    size_t i;
    snprintf(v, sizeof(v), "%s", s->value);
    snprintf(second, sizeof(second), "%s", s->secondary);
    if (s->type != TTF_SEM_VERSION && s->type != TTF_SEM_IP_ADDRESS && s->type != TTF_SEM_DATE && s->type != TTF_SEM_TIME)
        for (i = 0; v[i]; ++i)
            if (v[i] == '.')
                v[i] = ',';
    switch (s->type) {
    case TTF_SEM_CARDINAL:
    case TTF_SEM_NUMBER: {
        const char *p = v;
        if (*p == '-' || *p == '+') {
            TRY(row(l, e, b, "eu_word", *p == '-' ? "minus" : "plus"));
            ++p;
        }
        return strchr(p, ',') ? decimal(l, e, b, p, strlen(p), EU_ALONE) : cardinal(l, e, b, p, strlen(p), EU_ALONE);
    }
    case TTF_SEM_ORDINAL:
        return l->ordinal(e, b, eu_value(v, strlen(v)), 'm');
    case TTF_SEM_PHONE:
        if (*v == '+')
            TRY(row(l, e, b, "eu_word", "plus"));
        return digits(l, e, b, v, strlen(v));
    case TTF_SEM_DATE:
        if (!strcmp(s->unit, "year"))
            return cardinal(l, e, b, v, strlen(v), l->options & EU_GERMAN ? 'y' : EU_ALONE);
        if (strlen(v) != 10)
            return TTF_EINVAL;
        snprintf(text, sizeof(text), l->options & EU_GERMAN ? "%d.%d.%.4s" : "%d/%d/%.4s", atoi(v + 8), atoi(v + 5), v);
        break;
    case TTF_SEM_FRACTION:
        snprintf(text, sizeof(text), "%s/%s", v, s->secondary);
        break;
    case TTF_SEM_RANGE:
        if (!strcmp(s->rule, "syntax.score")) { /* 10:10 zehn zu zehn, not a time or bis */
            TRY(cardinal(l, e, b, v, strlen(v), EU_ALONE));
            TRY(row(l, e, b, "eu_word", l->options & EU_GERMAN ? "ratio" : "to"));
            return cardinal(l, e, b, second, strlen(second), EU_ALONE);
        }
        for (i = 0; second[i]; ++i)
            if (second[i] == '.')
                second[i] = ',';
        snprintf(text, sizeof(text), "%s-%s", v, second);
        break;
    case TTF_SEM_SYMBOL:
        if (!strcmp(s->unit, "@expression"))
            return expression(l, e, b, v);
        *handled = 0;
        return TTF_OK;
    case TTF_SEM_MEASURE:
        snprintf(text, sizeof(text), "%s %s", v, s->unit);
        break;
    case TTF_SEM_VERSION:
    case TTF_SEM_IP_ADDRESS:
        mark = v;
        if (*mark == 'v' || *mark == 'V') {
            TRY(row(l, e, b, "eu_word", "version"));
            ++mark;
        }
        for (; *mark; ++mark)
            if (*mark == '.')
                TRY(row(l, e, b, "eu_word", "dot"));
            else {
                size_t w = strspn(mark, "0123456789");
                if (!w)
                    return TTF_EINVAL;
                for (; w > 1 && *mark == '0'; ++mark, --w) /* 3.07 tres punto cero siete */
                    TRY(cardinal(l, e, b, "0", 1, EU_ALONE));
                TRY(cardinal(l, e, b, mark, w, EU_ALONE));
                mark += w - 1;
            }
        return TTF_OK;
    case TTF_SEM_TIME:
        snprintf(text, sizeof(text), "%s", v);
        break;
    case TTF_SEM_CURRENCY:
        /* the code first: 5000 KRW is also the shape of a plate; German would read a price list (einen Dollar) */
        if (l->options & EU_GERMAN)
            snprintf(text, sizeof(text), "%s %s", v, s->unit);
        else
            snprintf(text, sizeof(text), "%s %s", s->unit, v);
        break;
    case TTF_SEM_PERCENT:
        snprintf(text, sizeof(text), "%s %%", v);
        break;
    default:
        *handled = 0;
        return TTF_OK;
    }
    return ttf_control_reread(e, ttf_find_pack(e, l->tag), text, b);
}
ttf_status_t ttf_european_verbalize(const ttf_european_t *l, const ttf_engine_t *e, const ttf_semantic_t *s,
                                    const char *surface, size_t length, ttf_buffer_t *b) {
    size_t w = strlen(l->prefix);
    if (s->unit[0] == '@' && !strncmp(s->unit + 1, l->prefix, w) && s->unit[1 + w] == '-')
        return say(l, e, s, surface, length, b);
    if (s->type == TTF_SEM_CUSTOM && !strcmp(s->rule, "control.pattern") && strcmp(s->unit, "@alphabet")) {
        if (!strcmp(s->unit, "@email") || !strcmp(s->unit, "@url"))
            return net(l, e, b, surface, length, 0);
        if (!strcmp(s->unit, "@native") || !strcmp(s->unit, "@sino") || !strcmp(s->unit, "@counter"))
            return TTF_EINVAL; /* the Korean number systems */
        return ttf_semantic_control(e, s, surface, length, b);
    }
    if (s->layer == TTF_LAYER_USER) {
        int handled = 1;
        ttf_status_t st = control(l, e, s, b, &handled);
        if (handled)
            return st;
    }
    if (s->type == TTF_SEM_CUSTOM && !strcmp(s->unit, "@alphabet")) {
        const char *v = !strcmp(s->secondary, "control-surface") ? surface : s->value;
        size_t n = !strcmp(s->secondary, "control-surface") ? length : strlen(s->value), i;
        for (i = 0; i < n; ++i)
            if (eu_digit(v[i]))
                TRY(digits(l, e, b, v + i, 1));
            else if (eu_alpha(v[i]))
                TRY(letters(l, e, b, v + i, 1));
        return TTF_OK;
    }
    /* Pedido #7 */
    if (!strcmp(s->unit, "@number-sign") && s->value[0]) {
        TRY(row(l, e, b, "eu_word", "number"));
        return strlen(s->value) >= 5 ? digits(l, e, b, s->value, strlen(s->value))
                                     : cardinal(l, e, b, s->value, strlen(s->value), EU_ALONE);
    }
    if (s->type == TTF_SEM_PHONE || s->type == TTF_SEM_DIGIT_SEQUENCE)
        return digits(l, e, b, surface, length);
    if ((s->type == TTF_SEM_CARDINAL || s->type == TTF_SEM_NUMBER) && s->value[0] &&
        strspn(s->value, "0123456789") == strlen(s->value))
        return cardinal(l, e, b, s->value, strlen(s->value), EU_ALONE);
    return ttf_buffer_append(b, surface, length);
}

/* ---- resource rows ---- */

static int reading(const char *text, size_t most) {
    const unsigned char *p = (const unsigned char *)text;
    if (!*p || strlen(text) >= most)
        return 0;
    for (; *p; ++p)
        if (*p < 32 || *p == 127 || *p == '|')
            return 0;
    return 1;
}
static int noun_value(const char *v, int minor) {
    int fields = 0;
    const char *p = v;
    for (;;) {
        const char *slash = strchr(p, '/');
        size_t n = slash ? (size_t)(slash - p) : strlen(p);
        if (!n || n >= 40 || (fields % 3 == 2 && (n != 1 || (*p != 'm' && *p != 'f' && *p != 'n'))))
            return 0;
        ++fields;
        if (!slash)
            break;
        p = slash + 1;
    }
    return reading(v, 160) && (fields == 3 || (minor && fields == 6));
}
ttf_status_t ttf_european_validate(const char *tag, const ttf_resource_record_t *r, int *handled,
                                   ttf_resource_diagnostic_t *d) {
    static const char *const words[] = {"eu_word", "eu_month", "eu_letter", "eu_abbr", "eu_weekday_abbr", "eu_per",
                                        "eu_net_sign", "eu_net_word", "eu_acronym", "eu_number",
                                        "speech_symbol"};
    static const char *const flags[] = {"eu_tld", "eu_file"};
    size_t i;
    *handled = 0;
    if (strcmp(r->language, tag))
        return TTF_OK;
    for (i = 0; i < sizeof(words) / sizeof(*words); ++i)
        if (!strcmp(r->kind, words[i])) {
            *handled = 1;
            return strlen(r->key) < 24 && *r->key && reading(r->value, 80)
                       ? TTF_OK
                       : ttf_validation_error(d, "a European reading row needs a key under 24 bytes and a reading");
        }
    for (i = 0; i < sizeof(flags) / sizeof(*flags); ++i)
        if (!strcmp(r->kind, flags[i])) {
            *handled = 1;
            return strlen(r->key) < 16 && *r->key && !strcmp(r->value, "1")
                       ? TTF_OK
                       : ttf_validation_error(d, "eu_tld and eu_file need a short ending and 1");
        }
    if (!strcmp(r->kind, "eu_unit") || !strcmp(r->kind, "eu_currency")) {
        *handled = 1;
        return strlen(r->key) < 16 && *r->key && noun_value(r->value, r->kind[3] == 'c')
                   ? TTF_OK
                   : ttf_validation_error(d, "eu_unit and eu_currency need singular/plural/m|f (a currency also its hundredth)");
    }
    if (!strcmp(r->kind, "eu_currency_sign")) {
        *handled = 1;
        return strlen(r->key) < 9 && *r->key && strlen(r->value) >= 3 && strlen(r->value) < 8
                   ? TTF_OK
                   : ttf_validation_error(d, "eu_currency_sign needs a sign and a currency code");
    }
    if (!strcmp(r->kind, "eu_month_abbr")) {
        *handled = 1;
        i = (size_t)atoi(r->value);
        return i >= 1 && i <= 12 ? TTF_OK : ttf_validation_error(d, "eu_month_abbr needs a month 1-12");
    }
    if (!strcmp(r->kind, "eu_gender") || !strcmp(r->kind, "eu_gender_ending")) {
        *handled = 1;
        return !strcmp(r->value, "m") || !strcmp(r->value, "f") || !strcmp(r->value, "n") || !strcmp(r->value, "p") || !strcmp(r->value, "-")
                   ? TTF_OK
                   : ttf_validation_error(d, "eu_gender needs m, f, n, p (plural) or - (undecided)");
    }
    if (!strcmp(r->kind, "eu_ordinal_mark")) {
        *handled = 1;
        return strlen(r->key) < 7 && strlen(r->value) == 1 && strchr("mfMpqnN", *r->value)
                   ? TTF_OK
                   : ttf_validation_error(d, "eu_ordinal_mark needs a mark and m, f, M, p, q, n or N");
    }
    if (!strcmp(r->kind, "eu_cue")) {
        size_t n = strlen(r->value);
        *handled = 1;
        return n && r->value[0] != '|' && r->value[n - 1] != '|' && !strstr(r->value, "||")
                   ? TTF_OK
                   : ttf_validation_error(d, "eu_cue needs |-separated words");
    }
    if (!strcmp(r->kind, "context")) {
        *handled = 1;
        return ttf_validation_enum(r->key, "declared_only|absorb_foreign|latin_language") && ttf_validation_enum(r->value, "0|1")
                   ? TTF_OK
                   : ttf_validation_error(d, "context requires a known flag and 0|1");
    }
    return TTF_OK;
}

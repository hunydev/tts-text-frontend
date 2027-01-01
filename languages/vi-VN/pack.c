/* Vietnamese pack, phase 1 (2026-10-13, project owner: Vietnamese next; the
 * northern standard reading first). Numbers read as Vietnamese words (mốt,
 * lăm, linh, nghìn, triệu, tỷ), the comma is the decimal mark and the dot
 * groups thousands; dates (ngày … tháng … năm), times (giờ, phút), money,
 * percentages, units, ranges, ordinals after thứ and phone numbers digit by
 * digit. Latin words stay as written for the speech model. The pack works only
 * where vi-VN is the context: a request declared vi-VN, or a Latin sentence
 * written with Vietnamese letters (context latin_sentence) in another request.
 *
 * classify decides the extent and the reading mode and keeps the source in
 * value; verbalize reads value in that mode. */
#include "tts_text_frontend/ttf_language_pack.h"
#include "../../src/core/internal.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VI "vi-VN"
#define TRY(x)                                                                                     \
    do {                                                                                           \
        ttf_status_t try_status = (x);                                                             \
        if (try_status != TTF_OK)                                                                  \
            return try_status;                                                                     \
    } while (0)

static const char *res(const ttf_engine_t *e, const char *kind, const char *key) {
    return ttf_resource_get(e, kind, VI, key, NULL);
}
static int digit(char c) {
    return c >= '0' && c <= '9';
}
static int alpha(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

/* ---- readings ---- */

/* A word, with one space before it unless it starts the output. */
static ttf_status_t put(ttf_buffer_t *b, const char *s) {
    if (b->length && b->data[b->length - 1] != ' ')
        TRY(ttf_buffer_puts(b, " "));
    return ttf_buffer_puts(b, s);
}
static ttf_status_t word(const ttf_engine_t *e, ttf_buffer_t *b, const char *key) {
    const char *v = res(e, "number", key);
    return v ? put(b, v) : TTF_ERESOURCE;
}
static ttf_status_t digit_word(const ttf_engine_t *e, ttf_buffer_t *b, char c) {
    char key[3] = {'d', c, 0};
    return word(e, b, key);
}
/* Digits one by one; a run of letters stays one written word (gmail, VN). */
static ttf_status_t digits_each(const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i)
        if (digit(s[i]))
            TRY(digit_word(e, b, s[i]));
        else if (alpha(s[i])) {
            char letter[2] = {s[i], 0};
            TRY(i && alpha(s[i - 1]) ? ttf_buffer_puts(b, letter) : put(b, letter));
        }
    return TTF_OK;
}

/* One group of three digits. `full` when a higher group came before it:
   1.005 một nghìn không trăm linh năm. After mươi, 1 is mốt, 5 is lăm and 4 is
   bốn (number four_after_tens); after mười, 5 is lăm. */
static ttf_status_t group(const ttf_engine_t *e, ttf_buffer_t *b, unsigned g, int full) {
    unsigned h = g / 100, t = g / 10 % 10, u = g % 10;
    if (full || h) {
        TRY(digit_word(e, b, (char)('0' + h)));
        TRY(word(e, b, "hundred"));
    }
    if (t == 0) {
        if (u) {
            if (full || h)
                TRY(word(e, b, "zero_tens"));
            TRY(digit_word(e, b, (char)('0' + u)));
        }
        return TTF_OK;
    }
    if (t == 1)
        TRY(word(e, b, "ten"));
    else {
        TRY(digit_word(e, b, (char)('0' + t)));
        TRY(word(e, b, "tens"));
    }
    if (u == 5)
        return word(e, b, "five_after_tens");
    if (u == 1 && t > 1)
        return word(e, b, "one_after_tens");
    if (u == 4 && t > 1)
        return word(e, b, "four_after_tens");
    return u ? digit_word(e, b, (char)('0' + u)) : TTF_OK;
}

/* Up to nine digits in groups of three with nghìn and triệu. */
static ttf_status_t millions(const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n,
                             int started) {
    static const char *const scale[] = {NULL, "thousand", "million"};
    size_t groups = (n + 2) / 3, head = n % 3 ? n % 3 : 3, i, k;
    for (i = 0; i < groups; ++i) {
        size_t from = i ? head + (i - 1) * 3 : 0, to = head + i * 3, level = groups - 1 - i;
        unsigned g = 0;
        for (k = from; k < to; ++k)
            g = g * 10 + (unsigned)(s[k] - '0');
        if (!g)
            continue;
        TRY(group(e, b, g, started));
        if (level)
            TRY(word(e, b, scale[level]));
        started = 1;
    }
    return TTF_OK;
}

/* An integer of up to 18 digits: tỷ counts its billions as a number of its own
   (1.500.000.000.000 một nghìn năm trăm tỷ), the rest follows in full groups.
   Longer runs are read digit by digit. */
static ttf_status_t integer(const ttf_engine_t *e, ttf_buffer_t *b, const char *s, size_t n) {
    size_t k;
    while (n > 1 && *s == '0')
        ++s, --n;
    if (!n)
        return TTF_EINVAL;
    if (n > 18)
        return digits_each(e, b, s, n);
    if (n == 1 && *s == '0')
        return digit_word(e, b, '0');
    if (n <= 9)
        return millions(e, b, s, n, 0);
    TRY(integer(e, b, s, n - 9));
    TRY(word(e, b, "billion"));
    for (k = n - 9; k < n && s[k] == '0'; ++k) {
    }
    return k < n ? millions(e, b, s + n - 9, 9, 1) : TTF_OK;
}

/* A canonical number: optional -, digits, optional ,fraction. The fraction
   keeps its leading zeros (không) and is read as a number when it has at most
   three digits, else digit by digit: 3,14 ba phẩy mười bốn. */
static ttf_status_t number(const ttf_engine_t *e, ttf_buffer_t *b, const char *v) {
    const char *comma;
    size_t n;
    if (*v == '+') {
        TRY(word(e, b, "plus_sign"));
        ++v;
    } else if (*v == '-') {
        TRY(word(e, b, "minus"));
        ++v;
    }
    comma = strchr(v, ',');
    n = comma ? (size_t)(comma - v) : strlen(v);
    TRY(integer(e, b, v, n));
    if (comma) {
        const char *f = comma + 1;
        size_t fn = strlen(f);
        TRY(word(e, b, "point"));
        while (fn > 1 && *f == '0') {
            TRY(digit_word(e, b, '0'));
            ++f, --fn;
        }
        TRY(fn <= 3 ? integer(e, b, f, fn) : digits_each(e, b, f, fn));
    }
    return TTF_OK;
}

/* tháng 4 is tháng tư; the other months are cardinals */
static ttf_status_t month(const ttf_engine_t *e, ttf_buffer_t *b, const char *m, size_t n) {
    while (n > 1 && *m == '0')
        ++m, --n;
    if (n == 1 && *m == '4')
        return word(e, b, "month4");
    return integer(e, b, m, n);
}

/* A suffix key: %, a unit (u:km), a currency (c:VND) or a scale (s:k). */
static ttf_status_t suffix(const ttf_engine_t *e, ttf_buffer_t *b, const char *key) {
    const char *v;
    if (!*key)
        return TTF_OK;
    if (!strcmp(key, "%"))
        return word(e, b, "percent");
    if (key[0] && key[1] == ':') {
        const char *plus = strchr(key + 2, '+');
        char first[24];
        snprintf(first, sizeof(first), "%.*s", (int)(plus ? (size_t)(plus - key - 2) : strlen(key + 2)),
                 key + 2);
        v = res(e, key[0] == 'u' ? "vi_unit" : key[0] == 'c' ? "vi_currency" : "vi_scale", first);
        if (!v)
            return TTF_ERESOURCE;
        TRY(put(b, v));
        if (plus) {
            TRY(word(e, b, "per"));
            v = res(e, "vi_unit", plus + 1);
            return v ? put(b, v) : TTF_ERESOURCE;
        }
        return TTF_OK;
    }
    return TTF_EINVAL;
}

/* ---- classification ---- */

static size_t finish(const ttf_pack_input_t *in, ttf_semantic_t *s, size_t end, const char *mode,
                     const char *value, const char *secondary) {
    size_t count = 0;
    if (strlen(value) >= sizeof(s->value) || strlen(secondary) >= sizeof(s->secondary))
        return 0;
    while (in->index + count < in->token_count && in->tokens[in->index + count].begin < end)
        ++count;
    snprintf(s->value, sizeof(s->value), "%s", value);
    snprintf(s->secondary, sizeof(s->secondary), "%s", secondary);
    snprintf(s->rule, sizeof(s->rule), "vi.%s", mode);
    snprintf(s->unit, sizeof(s->unit), "@vi-%s", mode);
    snprintf(s->source_lang, sizeof(s->source_lang), VI);
    s->input_end = end;
    s->type = TTF_SEM_COUNTER;
    return count;
}

/* A letter of any script at p (a word goes on: 5G, 100km, mèo). */
static int letter_at(const char *t, size_t n, size_t p) {
    uint32_t cp;
    size_t w;
    if (p >= n)
        return 0;
    if ((unsigned char)t[p] < 0x80)
        return alpha(t[p]);
    return ttf_utf8_decode(t + p, n - p, &cp, &w) == 1 &&
           (ttf_script_of(cp) == TTF_SCRIPT_LATIN || ttf_script_of(cp) == TTF_SCRIPT_OTHER);
}

/* The word before p (spaces skipped) equals one of the |-separated words. */
static int previous_word(const char *t, size_t p, const char *words) {
    size_t end = p, begin;
    const char *w = words;
    while (end && t[end - 1] == ' ')
        --end;
    begin = end;
    while (begin && t[begin - 1] != ' ' && t[begin - 1] != '(' && t[begin - 1] != ',' &&
           t[begin - 1] != '"' && t[begin - 1] != '\n')
        --begin;
    if (begin == end)
        return 0;
    while (*w) {
        const char *bar = strchr(w, '|');
        size_t m = bar ? (size_t)(bar - w) : strlen(w);
        if (m == end - begin && !memcmp(t + begin, w, m))
            return 1;
        if (!bar)
            break;
        w = bar + 1;
    }
    return 0;
}
static int next_word(const char *t, size_t n, size_t p, const char *words) {
    const char *s = words;
    if (p >= n || t[p] != ' ')
        return 0;
    ++p;
    while (*s) {
        size_t len = strcspn(s, "|");
        if (p + len <= n && !strncmp(t + p, s, len) &&
            (p + len == n || t[p + len] == ' ' || t[p + len] == ',' || t[p + len] == '.'))
            return 1;
        s += len + (s[len] == '|');
    }
    return 0;
}
/* AM, PM, a.m., p.m. or SA (sáng), CH (chiều) after a time at z, one space allowed:
   the end of the marker, *am set for the morning; 0 when none. */
static size_t meridiem_at(const char *t, size_t n, size_t z, int *am) {
    size_t q = z < n && t[z] == ' ' ? z + 1 : z, w = 0;
    if (q + 4 <= n && (t[q] == 'a' || t[q] == 'p') && t[q + 1] == '.' && t[q + 2] == 'm' && t[q + 3] == '.')
        w = 4;
    else if (q + 2 <= n && ((t[q] | 0x20) == 'a' || (t[q] | 0x20) == 'p') && (t[q + 1] | 0x20) == 'm')
        w = 2;
    else if (q + 2 <= n && ((t[q] == 'S' && t[q + 1] == 'A') || (t[q] == 'C' && t[q + 1] == 'H')))
        w = 2;
    if (!w || (q + w < n && (alpha(t[q + w]) || (unsigned char)t[q + w] >= 0x80)))
        return 0;
    *am = (t[q] | 0x20) == 'a' || t[q] == 'S';
    return q + w;
}

static int previous_cue(const ttf_engine_t *e, const char *t, size_t p, const char *cue) {
    const char *words = res(e, "vi_cue", cue);
    return words && previous_word(t, p, words);
}

typedef struct {
    size_t end;
    char value[TTF_IR_VALUE_SIZE]; /* canonical: -12345,67 */
    int grouped, decimal, decimal_dot, leading_zero;
} parsed_t;

/* Three digits and no fourth at p. */
/* The space between a number and what belongs to it: plain, no-break (U+00A0) or narrow no-break (U+202F). */
static size_t gap(const char *t, size_t n, size_t p) {
    if (p < n && t[p] == ' ')
        return 1;
    if (p + 2 <= n && !memcmp(t + p, "\xc2\xa0", 2))
        return 2;
    return p + 3 <= n && !memcmp(t + p, "\xe2\x80\xaf", 3) ? 3 : 0;
}
static int three(const char *t, size_t n, size_t p) {
    return p + 3 <= n && digit(t[p]) && digit(t[p + 1]) && digit(t[p + 2]) &&
           !(p + 3 < n && digit(t[p + 3]));
}

/* People and things are counted whole, so 1,437 người is no decimal. */
static int counted_next(const char *t, size_t n, size_t p, int rate) {
    static const char *const words[] = {"ng\xc6\xb0\xe1\xbb\x9di", "h\xe1\xbb\x99", "ng\xc3\xb4i", "chi\xe1\xba\xbf" "c", "b\xe1\xba\xa3n", "binh", "l\xc3\xadnh", "qu\xc3\xa2n",
        "sinh vi\xc3\xaan", "h\xe1\xbb\x8d" "c sinh", "c\xc4\x83n", "con", "cu\xe1\xbb\x91n", "phi\xe1\xba\xbfu", "gh\xe1\xba\xbf", "kh\xc3\xa1n gi\xe1\xba\xa3", "c\xc3\xa2y", "lo\xc3\xa0i",
        "xe", "t\xc3\xa0u", "m\xc3\xa1y bay", "USD", "\xc4\x91\xc3\xb4 la", "d\xe1\xba\xb7m", "l\xc6\xb0\xe1\xbb\xa3t", "tr\xe1\xba\xadn", "nh\xc3\xa2n vi\xc3\xaan", "th\xc3\xa0nh vi\xc3\xaan"};
    size_t s = p + gap(t, n, p), k;
    for (k = 0; s > p && k < sizeof(words) / sizeof(*words); ++k) {
        size_t w = strlen(words[k]);
        if (s + w <= n && !memcmp(t + s, words[k], w) && !letter_at(t, n, s + w))
            return !(rate && (words[k][0] == 'U' || !strcmp(words[k], "\xc4\x91\xc3\xb4 la"))); /* 1 euro = 1,087 USD */
    }
    return 0;
}
/* Digits with . , or space separators: dots or spaces grouping three digits are
   thousands (15.000, 12 500); a single comma is the decimal mark (2,5); several
   commas of three are English thousands (1,000,000); with both dots and commas
   the last one is decimal; a lone dot before other than three digits is a
   decimal point too (3.5, read like 3,5). */
static int parse_number(const char *t, size_t n, size_t p, parsed_t *out) {
    size_t q = p, seps = 0, used = 0, i, first_len;
    size_t marks[8];
    int dots = 0, commas = 0;
    memset(out, 0, sizeof(*out));
    while (q < n && digit(t[q]))
        ++q;
    if (q == p)
        return 0;
    first_len = q - p;
    while (q + 1 < n && seps < 8 &&
           (((t[q] == '.' || t[q] == ',') && digit(t[q + 1])) ||
            (gap(t, n, q) && first_len <= 3 && !dots && !commas && three(t, n, q + gap(t, n, q))))) {
        marks[seps++] = q;
        dots += t[q] == '.';
        commas += t[q] == ',';
        q += gap(t, n, q) ? gap(t, n, q) : 1;
        while (q < n && digit(t[q]))
            ++q;
    }
    out->end = q;
    out->leading_zero = t[p] == '0' && first_len > 1;
    {
        int decimal_at = -1, ok = 1;
        if (dots && commas)
            decimal_at = (int)seps - 1;
        else if (commas == 1 && !dots)
            decimal_at = (int)seps - 1;
        else if (dots == 1 && !commas && seps == 1 && (q - marks[0] - 1 != 3 || first_len > 3))
            decimal_at = 0;
        /* 437,569 người, 1,250 USD: a comma before three digits and something counted groups thousands */
        if (commas == 1 && !dots && q - marks[0] - 1 == 3 && first_len <= 3 && t[p] != '0' && counted_next(t, n, q, first_len == 1 && (t[q - 1] != '0' || t[q - 2] != '0')))
            decimal_at = -1;
        /* thousands groups are three digits, the first one to three */
        for (i = 0; i < seps; ++i) {
            size_t next = i + 1 < seps ? marks[i + 1] : q, space = gap(t, n, marks[i]), len = next - marks[i] - (space ? space : 1);
            if ((int)i == decimal_at)
                continue;
            if (len != 3 || first_len > 3)
                ok = 0;
        }
        if (!ok) {
            /* 13.10.2026 is a date, 1.2.3 a version: not one number */
            out->end = p + first_len;
            seps = 0;
            decimal_at = -1;
        }
        for (i = p; i < out->end && used + 2 < sizeof(out->value); ++i) {
            if (digit(t[i]))
                out->value[used++] = t[i];
            else {
                size_t k;
                for (k = 0; k < seps && marks[k] != i; ++k) {
                }
                if ((int)k == decimal_at) {
                    out->value[used++] = ',';
                    out->decimal = 1;
                    out->decimal_dot = t[i] == '.';
                } else
                    out->grouped = 1;
            }
        }
        out->value[used] = 0;
    }
    return 1;
}

/* A unit, currency or scale written after the number (one space allowed):
   the longest key that ends at a word boundary. `only` limits the kinds
   (u, c, s; NULL for all). */
static size_t suffix_at(const ttf_engine_t *e, const char *t, size_t n, size_t p, char *key,
                        size_t cap, const char *only) {
    static const char *const kinds[] = {"vi_unit", "vi_currency", "vi_scale"};
    size_t start = p + gap(t, n, p), len, best = 0, k;
    char probe[16];
    key[0] = 0;
    if (!only || strchr(only, '%')) {
        if (p < n && t[p] == '%') {
            snprintf(key, cap, "%%");
            return p + 1;
        }
        if (start < n && t[start] == '%') {
            snprintf(key, cap, "%%");
            return start + 1;
        }
    }
    for (len = 1; len < sizeof(probe) && start + len <= n; ++len) {
        memcpy(probe, t + start, len);
        probe[len] = 0;
        for (k = 0; k < 3; ++k) {
            if (only && !strchr(only, "ucs"[k]))
                continue;
            /* the scale k only attaches (50k); a spaced k is a word; a spaced tr
               before no word is triệu (35 tr) */
            if (k == 2 && start != p && strcmp(probe, "tr"))
                continue;
            if (res(e, kinds[k], probe) && !letter_at(t, n, start + len) &&
                !(start + len < n && digit(t[start + len]))) {
                best = len;
                snprintf(key, cap, "%c:%s", "ucs"[k], probe);
            }
        }
    }
    /* mg/l: a unit over a unit (u:mg+l) */
    if (best && key[0] == 'u' && start + best + 1 < n && t[start + best] == '/' &&
        t[start + best + 1] != ' ') {
        char second[24];
        size_t se = suffix_at(e, t, n, start + best + 1, second, sizeof(second), "u");
        if (se && strlen(key) + strlen(second) < cap) {
            strcat(key, "+");
            strcat(key, second + 2);
            return se;
        }
    }
    return best ? start + best : 0;
}

/* After an amount: a unit, currency or scale (15.000đ, 5 kg); a scale word and a
   currency (2,5 triệu USD); a word and its slash (320 đồng/lít). A slash after
   the amount's unit reads trên, and a unit after it is read (triệu đồng/m²).
   Returns the end; mid gets the scale word, per "/" or "/u:KEY". */
static size_t amount_tail(const ttf_engine_t *e, const char *t, size_t n, size_t q, char *key,
                          size_t kcap, char *mid, size_t mcap, char *per, size_t pcap) {
    size_t end = q, se = suffix_at(e, t, n, q, key, kcap, NULL);
    mid[0] = per[0] = 0;
    if (se)
        end = se;
    else {
        size_t m = q + gap(t, n, q), k = m;
        while (k < n && t[k] != ' ' && t[k] != '/' && k - m < mcap - 1)
            ++k;
        if (k > m && (k < n || (k == n && k - m < mcap))) {
            snprintf(mid, mcap, "%.*s", (int)(k - m), t + m);
            /* $15 triệu. mười lăm triệu đô la: punctuation after the scale word is not part of it */
            while (k > m + 1 && strchr(".,;:!?)", t[k - 1]) && !res(e, "vi_scale_word", mid)) {
                --k;
                mid[k - m] = 0;
            }
            if (res(e, "vi_scale_word", mid) && (se = suffix_at(e, t, n, k, key, kcap, "cu")))
                end = se;
            /* 85,5 triệu: a scale word belongs to the amount, so a unit cut does
               not fall between them (… triệu | đồng/lượng) */
            else if (res(e, "vi_scale_word", mid) && (k == n || t[k] == ' ' || strchr(".,;:!?)", t[k])))
                end = k;
            else if (t[k] == '/' && letter_at(t, n, k + 1) && letter_at(t, n, m))
                end = k;
            else
                mid[0] = 0;
        }
    }
    if ((key[0] == '%' || key[0] == 'c' || key[0] == 's' || key[0] == 'u' || mid[0]) && end + 1 < n &&
        t[end] == '/' && letter_at(t, n, end + 1)) {
        char unit[24];
        size_t ue = suffix_at(e, t, n, end + 1, unit, sizeof(unit), "uc");
        ++end;
        if (ue && t[end] != ' ') {
            snprintf(per, pcap, "/%.22s", unit);
            end = ue;
        } else
            snprintf(per, pcap, "/");
    }
    return end;
}

/* Lead and trail flags: a reading next to a letter gets a space there (5G năm G). */
static void flags(const char *t, size_t n, size_t p, size_t end, char *out, size_t cap) {
    snprintf(out, cap, "%s%s", p && letter_at(t, n, p - 1) ? "<" : "",
             letter_at(t, n, end) ? ">" : "");
}

/* A clock at p: 9:30, 14:00:05, 9h, 9h30, 21g30. Writes H:MM:SS (parts may be empty). */
static size_t clock_at(const char *t, size_t n, size_t p, char *v, size_t cap) {
    size_t q = p, z;
    char mm[3] = "", ss[3] = "";
    while (q < n && digit(t[q]))
        ++q;
    if (q == p || q - p > 2 || atoi(t + p) > 24)
        return 0;
    if (q + 2 < n && t[q] == ':' && digit(t[q + 1]) && digit(t[q + 2]) &&
        !(q + 3 < n && digit(t[q + 3]))) {
        z = q + 3;
        mm[0] = t[q + 1], mm[1] = t[q + 2];
        if (z + 2 < n && t[z] == ':' && digit(t[z + 1]) && digit(t[z + 2]) &&
            !(z + 3 < n && digit(t[z + 3]))) {
            ss[0] = t[z + 1], ss[1] = t[z + 2];
            z += 3;
        }
        if (atoi(mm) > 59 || letter_at(t, n, z))
            return 0;
    } else if (q < n && (t[q] == 'h' || t[q] == 'g' || t[q] == 'H')) {
        z = q + 1;
        if (z + 1 < n && digit(t[z]) && digit(t[z + 1]) && !(z + 2 < n && digit(t[z + 2]))) {
            mm[0] = t[z], mm[1] = t[z + 1];
            z += 2;
            if (z < n && t[z] == '\'')
                ++z;
        }
        if (letter_at(t, n, z) || (mm[0] && atoi(mm) > 59) || (t[q] == 'g' && !mm[0]))
            return 0;
    } else
        return 0;
    snprintf(v, cap, "%.*s:%s:%s", (int)(q - p), t + p, mm, ss);
    return z;
}

/* A dash between two objects (3-5, 8h - 17h, 2020–2025): the position after it. */
static size_t dash_after(const char *t, size_t n, size_t q) {
    size_t r = q;
    while (r < n && t[r] == ' ')
        ++r;
    if (r < n && (t[r] == '-' || t[r] == '~'))
        ++r;
    else if (r + 3 <= n && (!strncmp(t + r, "–", 3) || !strncmp(t + r, "—", 3)))
        r += 3;
    else if (r + 2 <= n && !strncmp(t + r, "÷", 2))
        r += 2;
    else
        return 0;
    while (r < n && t[r] == ' ')
        ++r;
    return r;
}

/* A Roman numeral (I..MMMM) and its value. */
static int roman(const char *t, size_t n, size_t p, size_t *end) {
    static const char sym[] = "IVXLCDM";
    static const int val[] = {1, 5, 10, 50, 100, 500, 1000};
    size_t q = p;
    int total = 0, prev = 0;
    while (q < n && strchr(sym, t[q]) && t[q])
        ++q;
    if (q == p || q - p > 7 || letter_at(t, n, q))
        return 0;
    for (size_t i = q; i > p; --i) {
        int x = val[strchr(sym, t[i - 1]) - sym];
        total += x < prev ? -x : x;
        if (x > prev)
            prev = x;
    }
    *end = q;
    return total > 0 && total < 4000 ? total : 0;
}

/* One of the |-separated phrases ends within `window` bytes before p (gọi ngay 114). */
static int cue_before(const ttf_engine_t *e, const char *t, size_t p, const char *cue,
                      size_t window) {
    const char *list = res(e, "vi_cue", cue), *w;
    size_t from = p > window ? p - window : 0, k0;
    if (!list)
        return 0;
    /* the clause only: 1.105 mã cổ phiếu giảm, chỉ 214 mã tăng */
    for (k0 = p; k0 > from; --k0)
        if (strchr(",;.!?\n", t[k0 - 1]) && (k0 == p || t[k0] == ' ' || t[k0] == '\n')) {
            from = k0;
            break;
        }
    for (w = list; *w;) {
        const char *bar = strchr(w, '|');
        size_t m = bar ? (size_t)(bar - w) : strlen(w), k;
        for (k = from; k + m <= p; ++k)
            /* a whole word: khuyến mãi is not mã */
            if (!memcmp(t + k, w, m) && (!k || t[k - 1] == ' ' || t[k - 1] == '(' || t[k - 1] == '\n') &&
                !letter_at(t, p, k + m))
                return 1;
        if (!bar)
            break;
        w = bar + 1;
    }
    return 0;
}

/* 1-5 in "30-4 và 1-5": the word before và/hoặc is a day-month (or T7 for CN). */
static int coordinated(const char *t, size_t p, int weekday) {
    size_t end = p, begin;
    while (end && t[end - 1] == ' ')
        --end;
    begin = end;
    while (begin && t[begin - 1] != ' ')
        --begin;
    if (!((end - begin == strlen("và") && !memcmp(t + begin, "và", end - begin)) ||
          (end - begin == strlen("hoặc") && !memcmp(t + begin, "hoặc", end - begin))))
        return 0;
    end = begin;
    while (end && t[end - 1] == ' ')
        --end;
    begin = end;
    while (begin && t[begin - 1] != ' ')
        --begin;
    if (weekday)
        return (end - begin == 2 && t[begin] == 'T' && t[begin + 1] >= '2' && t[begin + 1] <= '7') ||
               (end - begin == 2 && t[begin] == 'C' && t[begin + 1] == 'N');
    {
        size_t k = begin, d1 = 0, d2 = 0;
        while (k < end && digit(t[k]))
            ++k, ++d1;
        if (!d1 || d1 > 2 || k >= end || !strchr("-/.", t[k]))
            return 0;
        for (++k; k < end && digit(t[k]); ++k)
            ++d2;
        return d2 >= 1 && d2 <= 2;
    }
}

/* ---- maths (owner sets, 2026-10-14) ---- */

/* Marks of an expression and their number words; rel marks a relation, strong an
   operator that alone makes an expression (7÷14 ngày is a range: ÷ needs a relation). */
static const struct {
    const char *mark, *key;
    int rel, strong;
} VI_MATH[] = {{"≥", "math_ge", 1, 0},     {"≤", "math_le", 1, 0},      {"≠", "math_ne", 1, 0},
               {"≈", "math_approx", 1, 0}, {"=", "math_eq", 1, 0},      {">", "math_gt", 1, 0},
               {"<", "math_lt", 1, 0},     {"×", "math_times", 0, 1},   {"·", "math_times", 0, 1},
               {"÷", "math_div", 0, 0},    {"√", "math_root", 0, 1},    {"²", "math_square", 0, 0},
               {"³", "math_cube", 0, 0},   {"+", "math_plus", 0, 0},    {"–", "math_minus", 0, 0},
               {"−", "math_minus", 0, 0},  {"-", "math_minus", 0, 0},   {":", "math_div", 0, 0},
               {"/", "math_div", 0, 0},    {"(", "math_open", 0, 0},    {")", "math_close", 0, 0},
               {"!", "math_factorial", 0, 0}, {"π", "math_pi", 0, 0}, {"Δ", "math_delta", 0, 0},
               {"°", "math_degree", 0, 0}, {"%", "percent", 0, 0}};

static int math_mark(const char *t, size_t n, size_t p) {
    size_t k;
    for (k = 0; k < sizeof(VI_MATH) / sizeof(*VI_MATH); ++k) {
        size_t w = strlen(VI_MATH[k].mark);
        if (p + w <= n && !memcmp(t + p, VI_MATH[k].mark, w))
            return (int)k;
    }
    return -1;
}

enum { M_NONE, M_NUMBER, M_NAME, M_MARK, M_TIMES_X };

/* A Latin letter (ASCII or Vietnamese) at p; ², π and Δ are not. */
static int latin_letter_at(const char *t, size_t n, size_t p) {
    uint32_t cp;
    size_t w;
    if (p >= n)
        return 0;
    if ((unsigned char)t[p] < 0x80)
        return alpha(t[p]);
    return ttf_utf8_decode(t + p, n - p, &cp, &w) == 1 && ttf_script_of(cp) == TTF_SCRIPT_LATIN;
}

/* One element of an expression at p (no spaces): a number with its unit (120 km), a
   variable or function name of at most three ASCII letters (x, ab, sin), a mark, or
   the letter x between digits (4x100) or before one (x2). */
static size_t math_element(const ttf_engine_t *e, const char *t, size_t n, size_t p, int *kind,
                           int *mark, char *key, size_t cap) {
    size_t l = p;
    parsed_t a;
    *kind = M_NONE, *mark = -1, key[0] = 0;
    if (p >= n)
        return 0;
    if (digit(t[p]) && parse_number(t, n, p, &a)) {
        size_t ue = a.end < n && t[a.end] != '/' ? suffix_at(e, t, n, a.end, key, cap, "u") : 0;
        *kind = M_NUMBER;
        if (ue && !letter_at(t, n, ue))
            return ue - p;
        key[0] = 0;
        return a.end - p;
    }
    /* 4x100, 1920X1080; x2 (lowercase, its digits ending the word; X7G4LM is a code) */
    /* 8 x 2 + 7, 4m x 5,5m: a lowercase x with a space on each side after a quantity (owner v2,
       2026-10-15) */
    if (t[p] == 'x' && p >= 2 && t[p - 1] == ' ' && p + 2 < n && t[p + 1] == ' ' && digit(t[p + 2]) &&
        (digit(t[p - 2]) || alpha(t[p - 2]))) {
        *kind = M_TIMES_X;
        return 1;
    }
    /* K7X2QL: an X between digits inside a code with letters is a letter */
    if ((t[p] == 'x' || t[p] == 'X') && p >= 2 && digit(t[p - 1]) && alpha(t[p - 2]))
        return 0;
    if ((t[p] == 'x' || t[p] == 'X') && p + 1 < n && digit(t[p + 1]) &&
        ((p && digit(t[p - 1])) || (t[p] == 'x' && (!p || t[p - 1] == ' ')))) {
        size_t d = p + 1;
        while (d < n && digit(t[d]))
            ++d;
        if ((p && digit(t[p - 1])) || !latin_letter_at(t, n, d)) {
            *kind = M_TIMES_X;
            return 1;
        }
    }
    if (alpha(t[p])) {
        while (l < n && alpha(t[l]))
            ++l;
        if (l - p > 3 || latin_letter_at(t, n, l))
            return 0;
        /* a name of two or three letters is a function (sin, log) or a product of
           variables written against a number or a mark (4ac, √ab); nay, cho are words */
        if (l - p > 1 && !(l - p == 3 && (!strncmp(t + p, "sin", 3) || !strncmp(t + p, "cos", 3) ||
                                          !strncmp(t + p, "tan", 3) || !strncmp(t + p, "cot", 3) ||
                                          !strncmp(t + p, "log", 3))) &&
            !(l - p == 2 && !strncmp(t + p, "ln", 2)) &&
            !(p && (digit(t[p - 1]) || (unsigned char)t[p - 1] >= 0x80 || t[p - 1] == ')')) &&
            /* E = mc² */
            !(p >= 2 && t[p - 1] == ' ' && t[p - 2] == '=' && l + 1 < n && !memcmp(t + l, "²", 2)))
            return 0;
        *kind = M_NAME;
        return l - p;
    }
    if ((*mark = math_mark(t, n, p)) >= 0) {
        *kind = M_MARK;
        return strlen(VI_MATH[*mark].mark);
    }
    return 0;
}

/* The end of an expression starting at p, or 0. It needs a relation (=, >, ≥ ...),
   a strong operator (×, ÷, √), + between numbers, x between digits, x2, or : after a
   division cue (12:4 bằng mấy; 12:30 stays a time). */
static size_t vi_maths(const ttf_engine_t *e, const char *t, size_t n, size_t p) {
    size_t z = p, last = 0, len;
    int rel = 0, strong = 0, numbers = 0, operands = 0, kind, mark, after_operand = 0, colon = 0, slash = 0;
    char key[24];
    while (z < n) {
        size_t s = z;
        if (z > p && t[z] == ' ')
            s = z + 1;
        if (!(len = math_element(e, t, n, s, &kind, &mark, key, sizeof(key))))
            break;
        if (kind == M_NUMBER || kind == M_NAME) {
            /* 2 x: a name after a space after a name is prose (a b c) */
            if (kind == M_NAME && after_operand && s > z)
                break;
            numbers += kind == M_NUMBER;
            ++operands;
            after_operand = 1;
            last = s + len;
        } else if (kind == M_TIMES_X) {
            strong = 1;
            after_operand = 0;
        } else {
            const char *m = VI_MATH[mark].mark;
            rel |= VI_MATH[mark].rel;
            strong |= VI_MATH[mark].strong;
            /* Cô-si: a + b: a colon after a word is a label */
            if (*m == ':' && s && t[s - 1] != ' ' && s + 1 < n && t[s + 1] == ' ')
                break;
            if (*m == ':')
                colon = 1;
            if (*m == '/')
                slash = 1;
            /* + between operands; - ( : / only inside a larger expression */
            if (*m == '+' && after_operand && s + 1 < n && (digit(t[s + 1]) || t[s + 1] == ' '))
                strong |= 2;
            if (!strcmp(m, "π") || !strcmp(m, "Δ"))
                ++operands;
            if (*m == ')' || *m == '!' || *m == '%' || !strcmp(m, "°") || !strcmp(m, "²") || !strcmp(m, "³") ||
                !strcmp(m, "π") || !strcmp(m, "Δ")) {
                after_operand = 1;
                last = s + len;
            } else
                after_operand = 0;
        }
        z = s + len;
    }
    /* a > b, S = a × b: letters alone need a relation */
    if (!last || (!numbers && !rel) || operands < 2 - (strong & 1))
        return 0;
    if (!rel && !strong && colon) {
        /* 12:4 bằng mấy, 480:2 là bao nhiêu, phép chia 81 : 9 */
        size_t c = (size_t)((const char *)memchr(t + p, ':', last - p) - t);
        int time = c + 3 <= last && digit(t[c + 1]) && digit(t[c + 2]) && c + 3 == last;
        size_t from = p > 60 ? p - 60 : 0, to = last + 40 < n ? last + 40 : n, k;
        int cue = 0;
        for (k = from; !time && !cue && k < to; ++k)
            cue = !strncmp(t + k, "bằng mấy", strlen("bằng mấy")) ||
                  !strncmp(t + k, "bao nhiêu", strlen("bao nhiêu")) ||
                  !strncmp(t + k, "phép chia", strlen("phép chia")) ||
                  !strncmp(t + k, "bài toán", strlen("bài toán")) ||
                  !strncmp(t + k, "Bài toán", strlen("Bài toán"));
        if (time || !cue)
            return 0;
    } else if (!rel && !strong)
        return 0;
    (void)slash;
    return last;
}

static ttf_status_t maths_reading(const ttf_engine_t *e, ttf_buffer_t *b, const char *v) {
    size_t n = strlen(v), z = 0, len;
    int kind, mark, after_operand = 0, previous_number = 0;
    char key[24];
    while (z < n) {
        if (v[z] == ' ') {
            ++z;
            continue;
        }
        if (!(len = math_element(e, v, n, z, &kind, &mark, key, sizeof(key))))
            return TTF_EINVAL;
        if (kind == M_NUMBER) {
            parsed_t a;
            parse_number(v, n, z, &a);
            TRY(number(e, b, a.value));
            if (*key)
                TRY(suffix(e, b, key));
            after_operand = previous_number = 1;
        } else if (kind == M_NAME) {
            char name[4];
            size_t i;
            /* 4ac bốn a c, sin stays one name */
            int function = len == 3 || (len == 2 && !strncmp(v + z, "ln", 2));
            for (i = 0; i < len; ++i) {
                snprintf(name, sizeof(name), "%.*s", function ? (int)len : 1, v + z + i);
                TRY(put(b, name));
                if (function)
                    break;
            }
            after_operand = 1, previous_number = 0;
        } else if (kind == M_TIMES_X) {
            TRY(word(e, b, "math_times"));
            after_operand = previous_number = 0;
        } else {
            const char *m = VI_MATH[mark].mark, *k = VI_MATH[mark].key;
            size_t next = z + len;
            int nk, nm;
            char nkey[24];
            while (next < n && v[next] == ' ')
                ++next;
            if ((*m == '-' || !strcmp(m, "–") || !strcmp(m, "−")) && !after_operand)
                k = "math_negative";
            /* 3/4 ba phần tư: a number over a number; x/4 x chia bốn */
            if (*m == '/' && previous_number && math_element(e, v, n, next, &nk, &nm, nkey, sizeof(nkey)) &&
                nk == M_NUMBER) {
                parsed_t d;
                parse_number(v, n, next, &d);
                TRY(word(e, b, "over"));
                if (!strcmp(d.value, "4"))
                    TRY(word(e, b, "denominator4"));
                else
                    TRY(number(e, b, d.value));
                z = d.end;
                after_operand = 1, previous_number = 0;
                continue;
            }
            TRY(word(e, b, k));
            after_operand = *m == ')' || *m == '!' || *m == '%' || !strcmp(m, "°") || !strcmp(m, "²") ||
                            !strcmp(m, "³") || !strcmp(m, "π") || !strcmp(m, "Δ");
            previous_number = 0;
        }
        z += len;
    }
    return TTF_OK;
}

/* ---- Vietnamese dev set v1 forms (2026-10-21) ----
   "say" readings: items separated by '|': w:words, n:number (comma decimals), d:digits one by one. */
static int vi_prev_word(const char *t, size_t p, const char *words) {
    /* the word (any script, lowercased ASCII only) that ends before p, one space skipped */
    size_t q = p, w;
    char key[32];
    const char *s;
    if (q && t[q - 1] == ' ')
        --q;
    for (w = q; w && t[w - 1] != ' ' && t[w - 1] != ',' && t[w - 1] != '(' && t[w - 1] != '\n'; --w)
        ;
    if (w == q || q - w >= sizeof(key))
        return 0;
    for (size_t k = 0; k < q - w; ++k)
        key[k] = (char)(t[w + k] >= 'A' && t[w + k] <= 'Z' ? t[w + k] - 'A' + 'a' : t[w + k]);
    key[q - w] = 0;
    for (s = words; *s;) {
        const char *bar = strchr(s, '|');
        size_t l = bar ? (size_t)(bar - s) : strlen(s);
        if (l == q - w && !memcmp(s, key, l))
            return 1;
        if (!bar)
            break;
        s = bar + 1;
    }
    return 0;
}
static int vi_near(const char *t, size_t p, size_t window, const char *const *words) {
    size_t a = p > window ? p - window : 0, k;
    for (k = 0; words[k]; ++k) {
        size_t l = strlen(words[k]), i;
        for (i = a; i + l <= p; ++i)
            if (!memcmp(t + i, words[k], l))
                return 1;
    }
    return 0;
}
static int vi_starts(const char *t, size_t n, size_t q, const char *w) {
    size_t l = strlen(w);
    return q + l <= n && !memcmp(t + q, w, l);
}
static unsigned vi_roman(const char *t, size_t n, size_t p, size_t *end) {
    unsigned total = 0, prev = 0;
    size_t q = p;
    while (q < n && strchr("IVXLC", t[q]) && t[q]) {
        unsigned v = t[q] == 'I' ? 1 : t[q] == 'V' ? 5 : t[q] == 'X' ? 10 : t[q] == 'L' ? 50 : 100;
        total += v;
        if (v > prev && prev)
            total -= 2 * prev;
        prev = v;
        ++q;
    }
    *end = q;
    return q > p && q - p <= 6 ? total : 0;
}
static size_t vi_dev_forms(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    const ttf_engine_t *e = in->engine;
    const char *t = in->text;
    size_t n = in->length, p = in->tokens[in->index].begin, q, r;
    char v[TTF_IR_VALUE_SIZE];
    if (p >= n)
        return 0;
    /* #1 số một */
    if (t[p] == '#' && p + 1 < n && digit(t[p + 1]) && !(p && (alpha(t[p - 1]) || digit(t[p - 1])))) {
        for (q = p + 1; q < n && digit(t[q]); ++q)
            ;
        if (q - p - 1 <= 3 && !(q < n && (alpha(t[q]) || digit(t[q])))) {
            snprintf(v, sizeof(v), "w:số|n:%.*s", (int)(q - p - 1), t + p + 1);
            return finish(in, s, q, "say", v, "");
        }
    }
    /* mùa giải 2005-06: the season's second year in two digits */
    if (digit(t[p]) && p + 6 < n && (t[p] == '1' || t[p] == '2') && digit(t[p + 1]) && digit(t[p + 2]) && digit(t[p + 3]) &&
        !(p && (alpha(t[p - 1]) || digit(t[p - 1]) || strchr("-./,", t[p - 1])))) {
        size_t d = t[p + 4] == '-' ? 1 : p + 7 < n && !memcmp(t + p + 4, "\xe2\x80\x93", 3) ? 3 : 0;
        int year = atoi(t + p);
        q = p + 4 + d;
        if (d && q + 1 < n && digit(t[q]) && digit(t[q + 1]) && year >= 1800 && year < 2100 && (t[q] - '0') * 10 + t[q + 1] - '0' == (year + 1) % 100 &&
            !(q + 2 < n && (digit(t[q + 2]) || alpha(t[q + 2]) || t[q + 2] == '-' || t[q + 2] == '/'))) {
            snprintf(v, sizeof(v), "n:%d|w:đến|n:%d", year, year + 1);
            return finish(in, s, q + 2, "say", v, "");
        }
    }
    /* ASEAN+3, ASEM+1: a group and the ones beside it */
    if (t[p] == '+' && p >= 3 && t[p - 1] >= 'A' && t[p - 1] <= 'Z' && t[p - 2] >= 'A' && t[p - 2] <= 'Z' && t[p - 3] >= 'A' && t[p - 3] <= 'Z' &&
        p + 1 < n && digit(t[p + 1]) && !(p + 2 < n && (digit(t[p + 2]) || alpha(t[p + 2]) || t[p + 2] == ':')) &&
        !(p == 3 || t[p - 4] == ' ')) { /* UTC+7, GMT+7 are times */
        snprintf(v, sizeof(v), "w:cộng|n:%c", t[p + 1]);
        return finish(in, s, p + 2, "say", v, "<");
    }
    /* A$42.000 bốn mươi hai nghìn đô la Úc: a dollar sign with a country prefix */
    {
        static const char *const cur[] = {"A$", "đô la Úc", "US$", "đô la Mỹ", "S$", "đô la Singapore", "HK$",
                                          "đô la Hồng Kông", "C$", "đô la Canada", "NZ$", "đô la New Zealand", NULL};
        size_t k;
        for (k = 0; cur[k]; k += 2)
            if (vi_starts(t, n, p, cur[k]) && p + strlen(cur[k]) < n && digit(t[p + strlen(cur[k])]) &&
                !(p && alpha(t[p - 1]))) {
                size_t a = p + strlen(cur[k]), z, o = 0;
                char num[32];
                for (z = a; z < n && o + 1 < sizeof(num) &&
                            (digit(t[z]) || ((t[z] == '.' || t[z] == ',') && z + 1 < n && digit(t[z + 1])));
                     ++z)
                    if (t[z] != '.')
                        num[o++] = t[z];
                num[o] = 0;
                snprintf(v, sizeof(v), "n:%s|w:%s", num, cur[k + 1]);
                return finish(in, s, z, "say", v, "");
            }
    }
    /* PM2.5 PM hai chấm năm: capitals before a dotted number */
    if (t[p] >= 'A' && t[p] <= 'Z' && !(p && alpha(t[p - 1]))) {
        size_t z = p, a, d;
        while (z < n && t[z] >= 'A' && t[z] <= 'Z' && z - p < 3)
            ++z;
        for (a = z; a < n && digit(t[a]); ++a)
            ;
        if (a > z && a - z <= 2 && a + 1 < n && t[a] == '.' && digit(t[a + 1])) {
            for (d = a + 1; d < n && digit(t[d]); ++d)
                ;
            if (d - a - 1 <= 2 && !(d < n && (alpha(t[d]) || digit(t[d]) || (t[d] == '.' && d + 1 < n && digit(t[d + 1]))))) {
                /* A12.05 A mười hai chấm không năm: a leading zero after the dot is said */
                snprintf(v, sizeof(v), "w:%.*s|n:%.*s|w:chấm|%c:%.*s", (int)(z - p), t + p, (int)(a - z), t + z,
                         t[a + 1] == '0' ? 'd' : 'n', (int)(d - a - 1), t + a + 1);
                return finish(in, s, d, "say", v, "");
            }
        }
    }
    /* Km15+300 ki-lô-mét mười lăm cộng ba trăm */
    if (p + 4 < n && t[p] == 'K' && t[p + 1] == 'm' && digit(t[p + 2]) && !(p && alpha(t[p - 1]))) {
        size_t a;
        for (a = p + 2; a < n && digit(t[a]); ++a)
            ;
        if (a + 1 < n && t[a] == '+' && digit(t[a + 1])) {
            for (q = a + 1; q < n && digit(t[q]); ++q)
                ;
            snprintf(v, sizeof(v), "w:ki-lô-mét|n:%.*s|w:cộng|n:%.*s", (int)(a - p - 2), t + p + 2, (int)(q - a - 1), t + a + 1);
            return finish(in, s, q, "say", v, "");
        }
    }
    /* thế kỷ XVIII-XIX mười tám đến mười chín */
    if (t[p] >= 'C' && strchr("IVXLC", t[p]) && !(p && alpha(t[p - 1])) && p >= 7 &&
        (vi_prev_word(t, p, "kỷ") || vi_prev_word(t, p, "kỉ"))) {
        size_t e1, e2;
        unsigned a = vi_roman(t, n, p, &e1), b;
        if (a && e1 + 1 < n && t[e1] == '-' && (b = vi_roman(t, n, e1 + 1, &e2)) && !(e2 < n && alpha(t[e2]))) {
            snprintf(v, sizeof(v), "n:%u|w:đến|n:%u", a, b);
            return finish(in, s, e2, "say", v, "");
        }
    }
    /* Thứ 2-Thứ 6: a dash between weekdays reads đến */
    if (t[p] == '-' && p >= 7 && digit(t[p - 1]) && p + 6 < n &&
        (vi_starts(t, n, p + 1, "Thứ") || vi_starts(t, n, p + 1, "thứ")) &&
        (!memcmp(t + p - 7, "Thứ ", 6) || !memcmp(t + p - 7, "thứ ", 6)))
        return finish(in, s, p + 1, "say", "w: đến ", "");
    if (!digit(t[p]) || (p && (digit(t[p - 1]) || alpha(t[p - 1]) || t[p - 1] == '.' || t[p - 1] == ',' ||
                                t[p - 1] == '/')))
        return 0;
    for (q = p; q < n && digit(t[q]); ++q)
        ;
    /* 02 bản sao hai bản sao: a count with a leading zero before a counted word */
    if (q - p == 2 && t[p] == '0' && t[p + 1] != '0' && q + 2 < n && t[q] == ' ' &&
        ((t[q + 1] >= 'a' && t[q + 1] <= 'z') || ((unsigned char)t[q + 1] >= 0xC3 && (unsigned char)t[q + 1] <= 0xE1)) &&
        !vi_prev_word(t, p, "số|mã|phòng|ngày|tháng|lúc|giờ|năm|phút|kỳ|đợt|lần|tầng|khu|lô|biển|xe|tuyến|bàn|ghế") &&
        !vi_starts(t, n, q + 1, "giờ") && !vi_starts(t, n, q + 1, "phút") && !vi_starts(t, n, q + 1, "tháng") &&
        !vi_starts(t, n, q + 1, "năm") && !vi_starts(t, n, q + 1, "giây")) {
        snprintf(v, sizeof(v), "n:%c", t[p + 1]);
        return finish(in, s, q, "say", v, "");
    }
    /* số 18/7, hẻm 51/3 hẻm năm mươi mốt trên ba: a house number with a slash */
    if (q - p <= 4 && q + 1 < n && t[q] == '/' && digit(t[q + 1]) &&
        vi_prev_word(t, p, "số|hẻm|ngõ|ngách|kiệt|nhà|kiot|ki-ốt")) {
        size_t a = q + 1;
        for (r = a; r < n && digit(t[r]); ++r)
            ;
        if (r - a <= 4 && !(r < n && (digit(t[r]) || alpha(t[r])))) {
            size_t r2 = r;
            if (r + 1 < n && t[r] == '/' && digit(t[r + 1]))
                for (r2 = r + 1; r2 < n && digit(t[r2]); ++r2)
                    ;
            if (r2 == r)
                snprintf(v, sizeof(v), "n:%.*s|w:trên|n:%.*s", (int)(q - p), t + p, (int)(r - a), t + a);
            else
                snprintf(v, sizeof(v), "n:%.*s|w:trên|n:%.*s|w:trên|n:%.*s", (int)(q - p), t + p, (int)(r - a), t + a,
                         (int)(r2 - r - 1), t + r + 1);
            return finish(in, s, r2, "say", v, "");
        }
    }
    /* thứ Ba 10/11, 3/3 âm lịch, 11/11, vào 22-10: a day and a month */
    if (q - p <= 2 && q + 1 < n && (t[q] == '/' || t[q] == '-') && digit(t[q + 1])) {
        unsigned d = (unsigned)atoi(t + p), m = (unsigned)atoi(t + q + 1);
        static const char *const weekday[] = {"thứ Hai ", "thứ Ba ", "thứ Tư ", "thứ Năm ", "thứ Sáu ", "thứ Bảy ",
                                              "Thứ Hai ", "Thứ Ba ", "Thứ Tư ", "Thứ Năm ", "Thứ Sáu ", "Thứ Bảy ",
                                              "Chủ nhật ", "chủ nhật ", "thứ 2 ", "thứ 3 ", "thứ 4 ", "thứ 5 ",
                                              "thứ 6 ", "thứ 7 ", "Thứ 2 ", "Thứ 3 ", "Thứ 4 ", "Thứ 5 ", "Thứ 6 ",
                                              "Thứ 7 ", NULL};
        for (r = q + 1; r < n && digit(t[r]); ++r)
            ;
        if (r - q - 1 <= 2 && d >= 1 && d <= 31 && m >= 1 && m <= 12 &&
            !(r < n && (digit(t[r]) || t[r] == '/' || t[r] == '%' || alpha(t[r]) || (t[r] == '-' && r + 1 < n && digit(t[r + 1]))))) {
            int weekday_before = 0, lunar = 0, k;
            for (k = 0; weekday[k]; ++k) {
                size_t l = strlen(weekday[k]);
                if (p >= l && !memcmp(t + p - l, weekday[k], l))
                    weekday_before = 1;
            }
            lunar = vi_starts(t, n, r, " âm lịch") || vi_starts(t, n, r, " dương lịch");
            if ((t[q] == '/' && (weekday_before || lunar || (d == m && d >= 2))) ||
                (t[q] == '-' && d > 12 && d > m && vi_prev_word(t, p, "vào|hạn|trước|sau|đến|từ|lấy|hẹn"))) {
                snprintf(v, sizeof(v), "%u/%u/", d, m);
                return finish(in, s, r, "date", v, "ngay");
            }
        }
    }
    /* Mai 8g tám giờ: g after a day word is giờ */
    if (q - p <= 2 && q < n && t[q] == 'g' && !(q + 1 < n && (alpha(t[q + 1]) || digit(t[q + 1]))) &&
        vi_prev_word(t, p, "mai|sáng|chiều|tối|trưa|đêm|nay|khoảng|tầm|hẹn")) {
        snprintf(v, sizeof(v), "n:%.*s|w:giờ", (int)(q - p), t + p);
        return finish(in, s, q + 1, "say", v, "");
    }
    /* 90' chín mươi phút */
    if (q - p <= 3 && q < n && t[q] == '\'' && !(q + 1 < n && (digit(t[q + 1]) || alpha(t[q + 1]))) &&
        !(p >= 2 && ((unsigned char)t[p - 1] == 0xB0 || (unsigned char)t[p - 2] == 0xC2))) {
        snprintf(v, sizeof(v), "n:%.*s|w:phút", (int)(q - p), t + p);
        return finish(in, s, q + 1, "say", v, "");
    }
    /* 1:58.42 một phút năm mươi tám giây bốn mươi hai */
    if (q - p <= 2 && q + 5 < n && t[q] == ':' && digit(t[q + 1]) && digit(t[q + 2]) && t[q + 3] == '.' &&
        digit(t[q + 4]) && digit(t[q + 5]) && !(q + 6 < n && digit(t[q + 6]))) {
        snprintf(v, sizeof(v), "n:%.*s|w:phút|n:%.2s|w:giây|n:%.2s", (int)(q - p), t + p, t + q + 1, t + q + 4);
        return finish(in, s, q + 6, "say", v, "");
    }
    /* phòng 3.07 ba chấm không bảy */
    if (q - p <= 2 && q + 2 < n && t[q] == '.' && digit(t[q + 1]) && vi_prev_word(t, p, "phòng|p")) {
        for (r = q + 1; r < n && digit(t[r]); ++r)
            ;
        if (r - q - 1 <= 3 && !(r < n && (digit(t[r]) || alpha(t[r])))) {
            snprintf(v, sizeof(v), "n:%.*s|w:chấm|d:%.*s", (int)(q - p), t + p, (int)(r - q - 1), t + q + 1);
            return finish(in, s, r, "say", v, "");
        }
    }
    /* qua số 114, gọi 1022, gửi tin tới 9123: an emergency, hotline or short number digit by digit */
    if (q - p >= 3 && q - p <= 5 &&
        !(q < n && (digit(t[q]) || alpha(t[q]) || t[q] == '%' ||
                    ((t[q] == '.' || t[q] == ',') && q + 1 < n && digit(t[q + 1]))))) {
        static const char *const emergency_cue[] = {"số", "gọi", "Gọi", "khẩn cấp", "báo", "đường dây", "tổng đài",
                                                    "cấp cứu", "cứu hỏa", "công an", NULL};
        static const char *const sms_cue[] = {"tin", "cú pháp", "đầu số", "tổng đài", NULL};
        int unit_after = q + 2 < n && t[q] == ' ' &&
                         (vi_starts(t, n, q + 1, "đồng") || vi_starts(t, n, q + 1, "người") || vi_starts(t, n, q + 1, "nghìn") ||
                          vi_starts(t, n, q + 1, "ngàn") || vi_starts(t, n, q + 1, "triệu") || vi_starts(t, n, q + 1, "tỷ") ||
                          vi_starts(t, n, q + 1, "km") || vi_starts(t, n, q + 1, "kg") || vi_starts(t, n, q + 1, "học"));
        int emergency = q - p == 3 && t[p] == '1' && t[p + 1] == '1' && vi_near(t, p, 30, emergency_cue);
        int hotline = vi_prev_word(t, p, "gọi|hotline|đài");
        int sms = vi_prev_word(t, p, "gửi|nhắn|soạn|tới|đến") && vi_near(t, p, 40, sms_cue);
        /* 0888 123 456 stays a phone number */
        if (!unit_after && (emergency || hotline || sms) && t[p] != '0' &&
            !(q + 1 < n && t[q] == ' ' && digit(t[q + 1]))) {
            snprintf(v, sizeof(v), "d:%.*s", (int)(q - p), t + p);
            return finish(in, s, q, "say", v, "");
        }
    }
    (void)e;
    return 0;
}

/* WHO vê kép hát ô, GDP giê đê pê: capitals of a word of its own by their Vietnamese names; vi_acronym
   gives another reading (CEO xi i ô) or = for a word (NATO). A line in capitals, a word beside another
   Vietnamese word in capitals and a pronounceable word (SONY, SAMSUNG) stay as written. */
static size_t initialism(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    const ttf_engine_t *e = in->engine;
    const char *t = in->text, *hit;
    size_t n = in->length, p = in->tokens[in->index].begin, z = p, k, used = 0, letters = 0, vowels = 0, run = 0, longest = 0, a, b;
    char key[16], v[TTF_IR_VALUE_SIZE];
    int side, alternate = 1, roman = 1, small = 0;
    if (e->frontend_options.output_mode != TTF_OUTPUT_SPEECH ||
        (p && !strchr(" (\"'[,:;\n\t", t[p - 1]) && !(p >= 3 && (!memcmp(t + p - 3, "“", 3) || !memcmp(t + p - 3, "‘", 3)))))
        return 0;
    while (z < n && ((t[z] >= 'A' && t[z] <= 'Z') || (z + 1 < n && !memcmp(t + z, "Đ", 2)))) {
        int wide = (unsigned char)t[z] >= 0x80, vowel = !wide && strchr("AEIOUY", t[z]) != NULL;
        if (letters && vowel == (run == 0))
            alternate = 0;
        vowels += (size_t)vowel;
        run = vowel ? 0 : run + 1;
        longest = run > longest ? run : longest;
        roman &= !wide && strchr("IVX", t[z]) != NULL;
        ++letters;
        z += wide ? 2 : 1;
    }
    if (letters < 2 || letters > 6 || z - p >= sizeof(key) || roman || letter_at(t, n, z) ||
        (z < n && (digit(t[z]) || ((t[z] == '-' || t[z] == '/' || t[z] == '&' || t[z] == '_' || t[z] == '@' || t[z] == '+' || t[z] == '.') &&
                                   z + 1 < n && (letter_at(t, n, z + 1) || digit(t[z + 1]))))))
        return 0;
    for (k = 0; k < n && !small; ++k)
        small = t[k] >= 'a' && t[k] <= 'z';
    if (!small)
        return 0;
    /* NGUYEN VAN AN: three words in capitals or more in a row are a name or a heading */
    for (k = 1, a = p; a > 1 && t[a - 1] == ' ' && t[a - 2] >= 'A' && t[a - 2] <= 'Z';) {
        for (b = --a; b && t[b - 1] >= 'A' && t[b - 1] <= 'Z';)
            --b;
        if (a - b < 2 || (b && t[b - 1] != ' '))
            break;
        ++k;
        a = b;
    }
    for (a = z; a + 1 < n && t[a] == ' ' && t[a + 1] >= 'A' && t[a + 1] <= 'Z';) {
        for (b = ++a; b < n && t[b] >= 'A' && t[b] <= 'Z';)
            ++b;
        if (b - a < 2 || letter_at(t, n, b))
            break;
        ++k;
        a = b;
    }
    if (k >= 3)
        return 0;
    /* CÔNG TY VIỆT NAM: a neighbour in capitals with a Vietnamese mark */
    for (side = 0; side < 2; ++side) {
        int marked = 0, lower = 0;
        a = b = side ? z + 1 : p - (p > 0);
        if (side ? z >= n || t[z] != ' ' : !p || t[p - 1] != ' ')
            continue;
        if (side)
            while (b < n && !strchr(" .,;:!?()\n", t[b]))
                ++b;
        else
            while (a && !strchr(" .,;:!?()\n", t[a - 1]))
                --a;
        for (k = a; k < b; ++k) {
            lower |= t[k] >= 'a' && t[k] <= 'z';
            marked |= (unsigned char)t[k] >= 0x80;
        }
        if (marked && !lower && b - a > 2) {
            uint32_t cp;
            size_t w;
            int capitals = 1;
            for (k = a; k < b && ttf_utf8_decode(t + k, b - k, &cp, &w) == 1; k += w)
                capitals &= cp < 0x80 || (cp >= 0xc0 && cp <= 0xdd) || cp == 0x110 || cp == 0x102 || cp == 0x128 || cp == 0x168 || cp == 0x1a0 ||
                            cp == 0x1af || (cp >= 0x1ea0 && cp <= 0x1ef9 && !(cp & 1));
            if (capitals)
                return 0;
        }
    }
    memcpy(key, t + p, z - p);
    key[z - p] = 0;
    if ((hit = res(e, "vi_acronym", key)) != NULL)
        return strcmp(hit, "=") ? finish(in, s, z, "lit", hit, "") : 0;
    if (letters >= 4 && vowels && (alternate || (letters >= 5 && longest <= 2)))
        return 0;
    for (k = p; k < z;) {
        size_t w = (unsigned char)t[k] >= 0x80 ? 2 : 1;
        char one[4];
        memcpy(one, t + k, w);
        one[w] = 0;
        hit = res(e, "vi_letter", one);
        if (!hit || used + strlen(hit) + 2 > sizeof(v))
            return 0;
        used += (size_t)snprintf(v + used, sizeof(v) - used, "%s%s", used ? " " : "", hit);
        k += w;
    }
    return finish(in, s, z, "lit", v, "");
}

static int has(const char *t, size_t n, size_t p, const char *s) {
    size_t w = strlen(s);
    return p + w <= n && !memcmp(t + p, s, w);
}

static size_t classify(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    const ttf_engine_t *e = in->engine;
    const char *t = in->text;
    size_t n = in->length, p, q, de, z;
    parsed_t a, b;
    /* sec and v hold two values; finish rejects what does not fit the IR */
    char key[24], sec[2 * TTF_IR_VALUE_SIZE + 8], v[2 * TTF_IR_VALUE_SIZE + 8], fl[4],
        w[TTF_IR_VALUE_SIZE];
    int negative = 0, approx = 0, plus = 0;
    const char *prefix_currency = NULL;
    if (in->index >= in->token_count)
        return 0;
    p = in->tokens[in->index].begin;
    if (p >= n)
        return 0;
    if ((z = vi_dev_forms(in, s)) != 0)
        return z;

    /* 10 a.m. mười giờ sáng, 7 PM, 7am: an hour with a meridiem marker */
    if (digit(t[p]) && !(p && (digit(t[p - 1]) || t[p - 1] == ':' || t[p - 1] == '.' || t[p - 1] == ','))) {
        size_t z2 = p;
        int am = 0;
        while (z2 < n && digit(t[z2]) && z2 - p < 3)
            ++z2;
        if (z2 - p <= 2 && atoi(t + p) >= 1 && atoi(t + p) <= 12 && !(z2 < n && (digit(t[z2]) || t[z2] == ':'))) {
            size_t me = meridiem_at(t, n, z2, &am);
            if (me) {
                char fl2[32];
                snprintf(v, sizeof(v), "%d:00:", atoi(t + p)); /* the clock_at form h:mm:ss */
                flags(t, n, p, me, fl2, sizeof(fl2));
                return finish(in, s, me, am ? "timeam" : "timepm", v, fl2);
            }
        }
    }
    /* tỷ lệ 3:2 ba trên hai, tỉ số 2:1 hai một: a ratio or a score with a colon */
    if (digit(t[p]) && !(p && (digit(t[p - 1]) || t[p - 1] == ':' || t[p - 1] == '.' || t[p - 1] == ','))) {
        size_t z2 = p, z3, k2, from = p > 24 ? p - 24 : 0;
        int ratio = 0, score = 0;
        while (z2 < n && digit(t[z2]) && z2 - p < 4)
            ++z2;
        if (z2 < n && t[z2] == ':' && z2 + 1 < n && digit(t[z2 + 1])) {
            for (z3 = z2 + 1; z3 < n && digit(t[z3]) && z3 - z2 <= 4; ++z3)
                ;
            /* 1:12,5 */
            if (z3 + 1 < n && t[z3] == ',' && digit(t[z3 + 1]))
                for (++z3; z3 < n && digit(t[z3]); ++z3)
                    ;
            for (k2 = from; k2 + 4 <= p; ++k2) {
                ratio |= !memcmp(t + k2, "lệ", 4) && k2 + 4 < p && (t[k2 + 4] == ' ' || t[k2 + 4] == ':');
                /* tỷ số, tỉ số: "tỷ" is four bytes, then a space */
                score |= k2 >= 5 && !memcmp(t + k2, "số", 4) && t[k2 - 1] == ' ' &&
                         (!memcmp(t + k2 - 5, "tỷ", 4) || !memcmp(t + k2 - 5, "tỉ", 4) ||
                          !memcmp(t + k2 - 5, "Tỷ", 4) || !memcmp(t + k2 - 5, "Tỉ", 4));
            }
            /* 16:9, màn hình 4:3: one digit behind the colon is no minute, three are no time either.
               Beside a word of winning or between two names it is a score; behind a single name it may
               be a verse and stays (2026-12-31). */
            if (!ratio && !score && !(p && !strchr(" (\"", t[p - 1])) && !(z3 < n && !strchr(" ).,;!?\"\n", t[z3]))) {
                size_t whole = z2 + 1, back = p, word_at;
                int named, next_named;
                while (whole < z3 && digit(t[whole]))
                    ++whole;
                whole -= z2 + 1;
                back -= back && t[back - 1] == ' ';
                for (word_at = back; word_at && t[word_at - 1] != ' '; --word_at)
                    ;
                named = back > word_at && word_at && ((t[word_at] >= 'A' && t[word_at] <= 'Z') || !strncmp(t + word_at, "Đ", 2));
                next_named = z3 + 1 < n && t[z3] == ' ' && ((t[z3 + 1] >= 'A' && t[z3 + 1] <= 'Z') || has(t, n, z3 + 1, "Đ"));
                /* 12:4 bằng mấy, 480:2 là bao nhiêu: a division asks for its result */
                if (whole != 2 && !has(t, n, z3, " bằng") && !has(t, n, z3, " là bao nhiêu") && !has(t, n, z3, " là mấy")) {
                    for (k2 = from; k2 < p; ++k2)
                        score |= has(t, p, k2, "thắng ") || has(t, p, k2, "thua ") || has(t, p, k2, "hòa ") ||
                                 has(t, p, k2, "hoà ") || has(t, p, k2, "dẫn ") || has(t, p, k2, "chung cuộc ") ||
                                 has(t, p, k2, "kết thúc ") || has(t, p, k2, "kết quả ");
                    score |= named && next_named;
                    ratio = !score && !named && !has(t, n, z3, " sáng") && !has(t, n, z3, " chiều") && !has(t, n, z3, " tối");
                }
            }
            if ((ratio || score) && !(z3 < n && (digit(t[z3]) || t[z3] == ':' || (t[z3] == '.' && z3 + 1 < n && digit(t[z3 + 1]))))) {
                snprintf(v, sizeof(v), "%.*s|%.*s", (int)(z2 - p), t + p, (int)(z3 - z2 - 1), t + z2 + 1);
                return finish(in, s, z3, "ratio", v, score ? "pair" : "per");
            }
        }
    }

    /* ±0,02 mm cộng trừ, ±7% */
    if (!strncmp(t + p, "±", 2) && p + 2 < n && digit(t[p + 2])) {
        parsed_t pm;
        char tail[24], mid2[24], per2[24];
        size_t end;
        if (parse_number(t, n, p + 2, &pm)) {
            end = amount_tail(e, t, n, pm.end, key, sizeof(key), mid2, sizeof(mid2), per2, sizeof(per2));
            snprintf(tail, sizeof(tail), "%s", key);
            snprintf(v, sizeof(v), "%s", pm.value);
            return finish(in, s, end, "plusminus", v, tail);
        }
    }
    /* GMT+7 GMT cộng bảy, UTC-5 */
    if ((!strncmp(t + p, "GMT", 3) || !strncmp(t + p, "UTC", 3)) && p + 4 < n && (t[p + 3] == '+' || t[p + 3] == '-') &&
        digit(t[p + 4])) {
        size_t z2 = p + 4;
        while (z2 < n && digit(t[z2]) && z2 - p < 7)
            ++z2;
        if (!letter_at(t, n, z2) && !(z2 < n && digit(t[z2]))) {
            snprintf(v, sizeof(v), "%.3s|%c|%.*s", t + p, t[p + 3], (int)(z2 - p - 4), t + p + 4);
            return finish(in, s, z2, "offset", v, "");
        }
    }
    /* v2.3.1: a version after v (vê hai chấm ba chấm một) */
    if (t[p] == 'v' && p + 3 < n && digit(t[p + 1]) && (!p || !letter_at(t, n, p - 1))) {
        size_t z2 = p + 1, dots = 0;
        while (z2 < n && (digit(t[z2]) || (t[z2] == '.' && z2 + 1 < n && digit(t[z2 + 1]))))
            dots += t[z2++] == '.';
        if (dots && !letter_at(t, n, z2)) {
            snprintf(v, sizeof(v), "%.*s", (int)(z2 - p - 1), t + p + 1);
            return finish(in, s, z2, "version", v, "");
        }
    }
    /* Km 92 ki-lô-mét chín mươi hai; ĐT 743 đường tỉnh, QL 1A quốc lộ */
    if (alpha(t[p]) || !strncmp(t + p, "Đ", 2)) {
        size_t l2 = p;
        char pre[8];
        while (l2 < n && l2 - p < 6 && (alpha(t[l2]) || !strncmp(t + l2, "Đ", 2)))
            l2 += !strncmp(t + l2, "Đ", 2) ? 2 : 1;
        if (l2 - p < sizeof(pre) && l2 + 1 < n && t[l2] == ' ' && digit(t[l2 + 1]) && (!p || !letter_at(t, n, p - 1))) {
            size_t d2 = l2 + 1;
            snprintf(pre, sizeof(pre), "%.*s", (int)(l2 - p), t + p);
            while (d2 < n && digit(t[d2]))
                ++d2;
            if (res(e, "vi_road", pre) && d2 - l2 - 1 <= 4 && !letter_at(t, n, d2) &&
                !(d2 + 1 < n && (t[d2] == '.' || t[d2] == ',') && digit(t[d2 + 1]))) {
                snprintf(v, sizeof(v), "%s|%.*s", pre, (int)(d2 - l2 - 1), t + l2 + 1);
                return finish(in, s, d2, "road", v, "");
            }
        }
    }

    /* ① một … ⑳ hai mươi, ⑴, ⒈, ❶, ➀, ⓪; Ⓐ ⓐ A: an enclosed number or letter */
    if (p + 3 <= n && (unsigned char)t[p] == 0xe2) {
        unsigned cp = (((unsigned char)t[p] & 0x0fu) << 12) | (((unsigned char)t[p + 1] & 0x3fu) << 6) |
                      ((unsigned char)t[p + 2] & 0x3fu);
        int num = cp >= 0x2460 && cp <= 0x2473   ? (int)(cp - 0x2460 + 1)
                  : cp >= 0x2474 && cp <= 0x2487 ? (int)(cp - 0x2474 + 1)
                  : cp >= 0x2488 && cp <= 0x249b ? (int)(cp - 0x2488 + 1)
                  : cp >= 0x2776 && cp <= 0x277f ? (int)(cp - 0x2776 + 1)
                  : cp >= 0x2780 && cp <= 0x2789 ? (int)(cp - 0x2780 + 1)
                  : cp >= 0x278a && cp <= 0x2793 ? (int)(cp - 0x278a + 1)
                  : cp == 0x24ea                 ? 0
                                                 : -1;
        if (num >= 0) {
            snprintf(v, sizeof(v), "%d", num);
            return finish(in, s, p + 3, "circled", v, "");
        }
        if ((cp >= 0x24b6 && cp <= 0x24cf) || (cp >= 0x24d0 && cp <= 0x24e9)) {
            snprintf(v, sizeof(v), "%c", (int)(cp >= 0x24d0 ? 'a' + (cp - 0x24d0) : 'A' + (cp - 0x24b6)));
            return finish(in, s, p + 3, "lit", v, "");
        }
    }
    /* TP.HCM thành phố Hồ Chí Minh, THPT trung học phổ thông, TS. tiến sĩ, v.v. vân vân: an
       abbreviation as a word of its own (vi_abbr); 527/QĐ-UBND and VN-Index keep the code. */
    if (!(p && (alpha(t[p - 1]) || digit(t[p - 1]) || t[p - 1] == '-' || t[p - 1] == '/' || t[p - 1] == '.' ||
                (unsigned char)t[p - 1] >= 0x80))) {
        size_t z = p, ends[24], m = 0;
        while (z < n && z - p < 20 && m < 24) {
            unsigned char c = (unsigned char)t[z];
            size_t w = alpha(t[z]) || t[z] == '.' ? 1 : c >= 0xc3 && c <= 0xdf ? 2 : c == 0xe1 ? 3 : 0;
            if (!w || z + w > n)
                break;
            z += w;
            ends[m++] = z;
        }
        while (m--) {
            size_t end = ends[m];
            char abk[24];
            const char *reading;
            if (end < n && (alpha(t[end]) || digit(t[end]) || t[end] == '-' || t[end] == '/' ||
                            ((unsigned char)t[end] >= 0xc3 && (unsigned char)t[end] <= 0xe1)))
                continue;
            snprintf(abk, sizeof(abk), "%.*s", (int)(end - p), t + p);
            if ((reading = res(e, "vi_abbr", abk)) != NULL) {
                char full[96];
                /* compa v.v. vân vân.: a final period also ends the sentence */
                snprintf(full, sizeof(full), "%s%s", reading,
                         t[end - 1] == '.' && (end == n || t[end] == '\n' || t[end] == '\r') ? "." : "");
                return finish(in, s, end, "lit", full, "");
            }
        }
    }
    if ((z = initialism(in, s)) != 0)
        return z;

    /* 60 khung hình/giây một giây, 6,8 l/100km trên một trăm: a slash after the word that follows
       a number (owner sets, 2026-10-14) */
    if (t[p] == '/' && p >= 2 && p + 1 < n && letter_at(t, n, p + 1) == 0 && digit(t[p + 1]) &&
        alpha(t[p - 1])) {
        size_t z = p;
        while (z && alpha(t[z - 1]))
            --z;
        if (z && (t[z - 1] == ' ' ? z >= 2 && digit(t[z - 2]) : digit(t[z - 1])))
            return finish(in, s, p + 1, "lit", " trên ", "");
    } else if (t[p] == '/' && p >= 2 && p + 1 < n && letter_at(t, n, p + 1) && letter_at(t, n, p - 1)) {
        /* the number is at most two words back: 60 khung hình/giây, 1tr5/người */
        size_t z = p, words = 0;
        int found = 0;
        while (z && words < 3 && !found) {
            while (z && t[z - 1] != ' ' && !digit(t[z - 1]))
                --z;
            if (!z)
                break;
            if (digit(t[z - 1]) || (z >= 2 && t[z - 1] == ' ' && digit(t[z - 2])))
                found = 1;
            --z;
            ++words;
        }
        if (found)
            return finish(in, s, p + 1, "lit", " một ", "");
    }

    /* Kết quả xét nghiệm: (-) âm tính, (+) dương tính (owner sets, 2026-10-14) */
    if (t[p] == '(' && p + 3 <= n && (t[p + 1] == '-' || t[p + 1] == '+') && t[p + 2] == ')' &&
        !(p + 3 < n && (alpha(t[p + 3]) || digit(t[p + 3]))) && p >= 2 && (t[p - 2] == ':' || t[p - 1] == ':'))
        return finish(in, s, p + 3, "lit", t[p + 1] == '-' ? "âm tính" : "dương tính", "");

    /* Q = I × t Q bằng I nhân t: a spaced equals sign between a name and an expression */
    if (t[p] == '=' && p >= 2 && p + 2 < n && t[p - 1] == ' ' && t[p + 1] == ' ' &&
        (alpha(t[p - 2]) || digit(t[p - 2])) && (alpha(t[p + 2]) || digit(t[p + 2])))
        return finish(in, s, p + 1, "math", "=", "");

    /* ¾ ba phần tư, ¼ một phần tư, ½ một phần hai (owner sets, 2026-10-14) */
    if (p + 2 <= n && (unsigned char)t[p] == 0xc2 &&
        ((unsigned char)t[p + 1] == 0xbc || (unsigned char)t[p + 1] == 0xbd || (unsigned char)t[p + 1] == 0xbe) &&
        !(p && digit(t[p - 1])))
        return finish(in, s, p + 2, "frac",
                      (unsigned char)t[p + 1] == 0xbc ? "1|4" : (unsigned char)t[p + 1] == 0xbd ? "1|2" : "3|4", "|");

    /* Hạn đăng ký là 31.10 ba mươi mốt tháng mười: a day after the twelfth, a dot and a month. A
       Vietnamese decimal takes a comma, so 26.3 is no number (owner v2, 2026-10-15). */
    if (digit(t[p]) && !(p && (digit(t[p - 1]) || t[p - 1] == '.' || t[p - 1] == ',' || alpha(t[p - 1])))) {
        size_t a = p, m0, m1;
        while (a < n && digit(t[a]) && a - p < 3)
            ++a;
        if (a - p <= 2 && a + 1 < n && t[a] == '.' && digit(t[a + 1])) {
            unsigned dd = (unsigned)atoi(t + p), mm;
            m0 = a + 1;
            for (m1 = m0; m1 < n && digit(t[m1]); ++m1)
                ;
            mm = (unsigned)atoi(t + m0);
            /* only before a clause break (31.10, ban tổ chức); 15.5 điểm, 26.3 triệu and phiên bản
               14.2 stay numbers */
            if (dd >= 13 && dd <= 31 && mm >= 1 && mm <= 12 && m1 - m0 <= 2 && m1 < n &&
                (t[m1] == ',' || t[m1] == ';') &&
                !(p >= 6 && !memcmp(t + p - 6, "bản ", 6))) {
                /* not a decimal before a scale or a unit word: 26.3 triệu */
                size_t w0 = m1, w1;
                char next[16];
                if (w0 < n && t[w0] == ' ')
                    ++w0;
                for (w1 = w0; w1 < n && t[w1] != ' ' && t[w1] != ',' && t[w1] != '.' && w1 - w0 < sizeof(next) - 1; ++w1)
                    ;
                snprintf(next, sizeof(next), "%.*s", (int)(w1 - w0), t + w0);
                if (!(w1 > w0 && (res(e, "vi_scale", next) || res(e, "vi_unit", next)))) {
                    snprintf(v, sizeof(v), "%u/%u/", dd, mm);
                    return finish(in, s, m1, "date", v,
                                  previous_cue(e, t, p, "day") || previous_cue(e, t, p, "noday") ? "" : "ngay");
                }
            }
        }
    }
    /* > 10.000 lớn hơn mười nghìn: a comparison sign before a number */
    if ((t[p] == '>' || t[p] == '<') && (!p || t[p - 1] == ' ' || t[p - 1] == '(') && p + 2 < n &&
        t[p + 1] == ' ' && digit(t[p + 2]) && !(p >= 2 && digit(t[p - 2])))
        return finish(in, s, p + 1, "lit", res(e, "number", t[p] == '>' ? "math_gt" : "math_lt"), "");
    /* 1 viên x 2 lần/ngày một viên nhân hai lần: a spaced x after a counted word (owner v2,
       2026-10-15) */
    if (t[p] == 'x' && p >= 4 && t[p - 1] == ' ' && p + 2 < n && t[p + 1] == ' ' && digit(t[p + 2])) {
        size_t w0 = p - 1;
        while (w0 && t[w0 - 1] != ' ')
            --w0;
        if (w0 >= 2 && w0 < p - 1 && t[w0 - 1] == ' ' && digit(t[w0 - 2]) && !digit(t[w0]))
            return finish(in, s, p + 1, "lit", res(e, "number", "math_times"), "");
    }
    /* Hook & Arn., Smith & Wesson: an ampersand between two words, not in H&M */
    if (t[p] == '&' && p && t[p - 1] == ' ' && p + 1 < n && t[p + 1] == ' ')
        return finish(in, s, p + 1, "lit", res(e, "address_symbol", "&"), "");
    /* 2 người lớn + 1 trẻ em cộng: a plus between counted words */
    if (t[p] == '+' && p >= 2 && t[p - 1] == ' ' && (alpha(t[p - 2]) || ((unsigned char)t[p - 2] & 0x80)) &&
        p + 2 < n && t[p + 1] == ' ' && digit(t[p + 2]))
        return finish(in, s, p + 1, "lit", res(e, "number", "math_plus"), "");
    /* 7 × 8 = 56, S = a × b, (15 + 25) : 4 = 10, 4x100m, x2 */
    if ((digit(t[p]) || alpha(t[p]) || t[p] == '(' || !strncmp(t + p, "√", 3) || !strncmp(t + p, "π", 2) ||
         !strncmp(t + p, "Δ", 2)) &&
        (!p || (!latin_letter_at(t, n, p - 1) && !digit(t[p - 1]) && t[p - 1] != '.' && t[p - 1] != ',' &&
                t[p - 1] != '-'))) {
        size_t m = vi_maths(e, t, n, p);
        if (m && m - p < TTF_IR_VALUE_SIZE) {
            snprintf(v, sizeof(v), "%.*s", (int)(m - p), t + p);
            return finish(in, s, m, "math", v, "");
        }
    }

    if (alpha(t[p]) && (!p || !letter_at(t, n, p - 1))) {
        size_t re;
        int r;
        /* T2-T6 thứ hai đến thứ sáu, T2-CN, CN chủ nhật (after sáng, chiều or T7 và) */
        if (t[p] == 'T' && p + 1 < n && t[p + 1] >= '2' && t[p + 1] <= '7' &&
            !letter_at(t, n, p + 2) && !(p + 2 < n && digit(t[p + 2]))) {
            z = p + 2;
            if ((de = dash_after(t, n, z)) && de + 1 < n &&
                ((t[de] == 'T' && t[de + 1] >= '2' && t[de + 1] <= '7') ||
                 (t[de] == 'C' && t[de + 1] == 'N')) &&
                !letter_at(t, n, de + 2) && !(de + 2 < n && digit(t[de + 2]))) {
                snprintf(v, sizeof(v), "%c|%c", t[p + 1], t[de + 1] == 'N' ? 'C' : t[de + 1]);
                return finish(in, s, de + 2, "weekday", v, "");
            }
            snprintf(v, sizeof(v), "%c|", t[p + 1]);
            return finish(in, s, z, "weekday", v, "");
        }
        if (t[p] == 'C' && p + 1 < n && t[p + 1] == 'N' && !letter_at(t, n, p + 2) &&
            !(p + 2 < n && digit(t[p + 2])) &&
            (previous_cue(e, t, p, "daypart") || coordinated(t, p, 1) || previous_cue(e, t, p, "sunday") ||
             next_word(t, n, p + 2, res(e, "vi_cue", "sunday_after") ? res(e, "vi_cue", "sunday_after") : "")))
            return finish(in, s, p + 2, "weekday", "C|", "");
        /* P.308 phòng, P.3 phường, Q.10 quận */
        if ((t[p] == 'P' || t[p] == 'Q') && p + 2 < n && t[p + 1] == '.') {
            size_t d0 = p + 2 + (t[p + 2] == ' '), d = d0;
            while (d < n && digit(t[d]))
                ++d;
            if (d > d0 && d - d0 <= 4 && !letter_at(t, n, d) &&
                !(d + 1 < n && strchr(".,", t[d]) && digit(t[d + 1]))) {
                snprintf(v, sizeof(v), "%s|%.*s",
                         t[p] == 'Q' ? "district" : d - d0 >= 3 ? "room" : "ward", (int)(d - d0), t + d0);
                return finish(in, s, d, "addr", v,
                              d - d0 >= 3 && t[p] == 'P' && previous_word(t, p, "Phòng|phòng") ? "named" : "");
            }
        }
        /* 15 độ C: when a chunk ends after độ the scale letter comes alone; after a number and
           độ it is the scale (xê, ép), not a Roman numeral (round 24; Béo phì độ I stays) */
        if ((t[p] == 'C' || t[p] == 'F') && !letter_at(t, n, p + 1) && p >= 3 + strlen("độ") &&
            t[p - 1] == ' ' && !memcmp(t + p - 1 - strlen("độ"), "độ", strlen("độ")) &&
            t[p - 2 - strlen("độ")] == ' ' && digit(t[p - 3 - strlen("độ")])) {
            const char *u = res(e, "vi_unit", t[p] == 'C' ? "°C" : "°F");
            if (u && !strncmp(u, "độ ", strlen("độ ")))
                return finish(in, s, p + 1, "lit", u + strlen("độ "), "");
        }
        /* Thế kỷ XXI, quý II/2026, lần thứ XIV, vùng I */
        if ((r = roman(t, n, p, &re)) != 0 && !(re + 1 < n && t[re] == '-' && digit(t[re + 1])) &&
            (previous_cue(e, t, p, "roman") ||
             /* Quy hoạch điện VIII: I/V/X only, two letters or more, after a
                lowercase word (CD, MC stay letters) */
             (re - p >= 2 && strspn(t + p, "IVX") >= re - p && p >= 2 && t[p - 1] == ' ' &&
              ((t[p - 2] >= 'a' && t[p - 2] <= 'z') || (unsigned char)t[p - 2] >= 0x80)))) {
            char year[8] = "";
            if (re + 4 < n + 0 && t[re] == '/' && digit(t[re + 1]) && digit(t[re + 2]) &&
                digit(t[re + 3]) && digit(t[re + 4]) && !(re + 5 < n && digit(t[re + 5]))) {
                memcpy(year, t + re + 1, 4);
                year[4] = 0;
                re += 5;
            }
            snprintf(v, sizeof(v), "%d|%s", r, year);
            return finish(in, s, re, "roman", v, previous_cue(e, t, p, "ordinal") ? "ord" : "");
        }
        /* SP-20481, HD-2026-00417, ERR-4021, SN-7A42K9: capitals, then hyphenated
           groups of digits and capitals. Letters stay as written, the hyphens are
           silent; a group of one or two digits reads as a number, any other digit
           reads one by one (owner sets, 2026-10-14). */
        {
            size_t l = p, z;
            int has_digit = 0;
            while (l < n && t[l] >= 'A' && t[l] <= 'Z')
                ++l;
            z = l;
            while (l > p && l - p <= 5 && z + 1 < n && t[z] == '-' &&
                   (digit(t[z + 1]) || (t[z + 1] >= 'A' && t[z + 1] <= 'Z'))) {
                for (++z; z < n && (digit(t[z]) || (t[z] >= 'A' && t[z] <= 'Z')); ++z)
                    has_digit |= digit(t[z]);
            }
            if (has_digit && z - p < sizeof(v) && !letter_at(t, n, z) &&
                !(z + 1 < n && (t[z] == '.' || t[z] == ',') && digit(t[z + 1]))) {
                snprintf(v, sizeof(v), "%.*s", (int)(z - p), t + p);
                return finish(in, s, z, "hcode", v, "");
            }
        }
        /* A4, VN215: letters then digits. Letters stay as written; one or two
           digits read as a number, longer runs digit by digit. */
        {
            size_t l = p, d, u;
            char prefix[16];
            while (l < n && alpha(t[l]))
                ++l;
            d = l;
            while (d < n && digit(t[d]))
                ++d;
            /* QL1A: one or two capitals after the digits */
            for (u = d; u < n && u - d < 3 && t[u] >= 'A' && t[u] <= 'Z';)
                ++u;
            if (u > d && (u - d > 2 || letter_at(t, n, u)))
                u = d;
            if (d > l && l - p <= 8 && !letter_at(t, n, u) &&
                !(u + 1 < n && (t[u] == '.' || t[u] == ',') && digit(t[u + 1]))) {
                snprintf(prefix, sizeof(prefix), "%.*s", (int)(l - p), t + p);
                snprintf(v, sizeof(v), "%s|%.*s|%.*s", res(e, "vi_prefix", prefix) ? res(e, "vi_prefix", prefix) : prefix,
                         (int)(d - l), t + l, (int)(u - d), t + d);
                return finish(in, s, u, "alnum", v, "");
            }
        }
        return 0;
    }

    /* +84 905 123 456 cộng tám bốn chín không năm ...: an international number */
    if (t[p] == '+' && p + 3 < n && digit(t[p + 1]) && (!p || t[p - 1] == ' ' || t[p - 1] == ':' || t[p - 1] == '(')) {
        size_t z2 = p + 1, digits = 0, groups = 0;
        while (z2 < n) {
            size_t g = z2;
            while (z2 < n && digit(t[z2]))
                ++z2;
            if (z2 == g)
                break;
            digits += z2 - g, ++groups;
            if (z2 + 1 < n && (t[z2] == ' ' || t[z2] == '.' || t[z2] == '-') && digit(t[z2 + 1]))
                ++z2;
            else
                break;
        }
        if (groups >= 3 && digits >= 9 && digits <= 13 && !letter_at(t, n, z2) && z2 - p - 1 < sizeof(v)) {
            snprintf(v, sizeof(v), "%.*s", (int)(z2 - p - 1), t + p + 1);
            return finish(in, s, z2, "intl", v, "");
        }
    }

    /* $20, €5, ~100, -5 */
    q = p;
    if (t[q] == '~' && q + 1 < n && digit(t[q + 1]))
        approx = 1, ++q;
    else if (t[q] == '$' || !strncmp(t + q, "€", 3) || !strncmp(t + q, "£", 2) ||
             !strncmp(t + q, "¥", 2) || !strncmp(t + q, "₫", 3)) {
        /* ₫1.590.000 (2026-10-14) */
        size_t sw = t[q] == '$' ? 1 : !strncmp(t + q, "€", 3) || !strncmp(t + q, "₫", 3) ? 3 : 2;
        char sym[4] = {0};
        memcpy(sym, t + q, sw);
        if (q + sw < n && digit(t[q + sw]) && res(e, "vi_currency", sym)) {
            prefix_currency = res(e, "vi_currency", sym);
            q += sw;
        }
    } else if ((t[q] == '-' || !strncmp(t + q, "−", 3) || !strncmp(t + q, "–", 3)) &&
               (!q || t[q - 1] == ' ' || t[q - 1] == '(' || t[q - 1] == '=' || t[q - 1] == ':')) {
        size_t sw = t[q] == '-' ? 1 : 3;
        if (q + sw < n && digit(t[q + sw]))
            negative = 1, q += sw;
    } else if (t[q] == '+' && q + 1 < n && digit(t[q + 1]) &&
               (!q || t[q - 1] == ' ' || t[q - 1] == '(' || t[q - 1] == ':')) {
        /* +15.000.000 VND cộng (a phone +84 is no amount: it has no grouping) */
        plus = 1, ++q;
    }
    if (q >= n || !digit(t[q]))
        return 0;
    if (p == q && p && (digit(t[p - 1]) || t[p - 1] == '.' || t[p - 1] == ','))
        return 0;
    de = q;
    while (de < n && digit(t[de]))
        ++de;
    {
        int plain = !negative && !prefix_currency && !approx && !plus;

        /* Màn hình 4K bốn K, tivi 2K: a resolution after a display word keeps its letter */
        if (plain && p == q && de - q == 1 && de < n && t[de] == 'K' && !letter_at(t, n, de + 1) &&
            !(de + 1 < n && digit(t[de + 1])) && cue_before(e, t, p, "resolution", 40)) {
            snprintf(v, sizeof(v), "%.*s|K", (int)(de - q), t + q);
            return finish(in, s, de + 1, "numalpha", v, "");
        }
        /* lúc 22g: g without minutes is giờ after a clock cue (500g stays gam) */
        if (plain && p == q && de - q <= 2 && atoi(t + q) <= 24 && de < n && t[de] == 'g' &&
            !letter_at(t, n, de + 1) && !(de + 1 < n && digit(t[de + 1])) &&
            (previous_cue(e, t, p, "clock") || previous_cue(e, t, p, "daypart") || previous_cue(e, t, p, "deadline") ||
             next_word(t, n, de + 1, res(e, "vi_cue", "daypart") ? res(e, "vi_cue", "daypart") : ""))) {
            snprintf(v, sizeof(v), "%.*s::", (int)(de - q), t + q);
            return finish(in, s, de + 1, "time", v, "");
        }
        /* 1tr5 một triệu năm trăm nghìn, 2tr25 */
        if (plain && p == q && de - q <= 3 && de + 2 < n && t[de] == 't' && t[de + 1] == 'r' &&
            digit(t[de + 2])) {
            size_t z2 = de + 2;
            while (z2 < n && digit(t[z2]))
                ++z2;
            if (z2 - de - 2 <= 3 && !letter_at(t, n, z2) && !(z2 < n && digit(t[z2]))) {
                snprintf(v, sizeof(v), "%.*s|%.*s", (int)(de - q), t + q, (int)(z2 - de - 2), t + de + 2);
                return finish(in, s, z2, "trd", v, "");
            }
        }
        /* 4N3Đ bốn ngày ba đêm */
        if (plain && p == q && de - q <= 2 && de + 1 < n && t[de] == 'N' && digit(t[de + 1])) {
            size_t z2 = de + 1;
            while (z2 < n && digit(t[z2]))
                ++z2;
            if (z2 - de - 1 <= 2 && z2 + 2 <= n && !strncmp(t + z2, "Đ", 2) && !letter_at(t, n, z2 + 2)) {
                snprintf(v, sizeof(v), "%.*s|%.*s", (int)(de - q), t + q, (int)(z2 - de - 1), t + de + 1);
                return finish(in, s, z2 + 2, "tour", v, "");
            }
        }
        /* 2024-05-14, 2024/05/14: an ISO date */
        if (plain && de - q == 4 && de + 5 < n && (t[de] == '-' || t[de] == '/') && digit(t[de + 1]) &&
            digit(t[de + 2]) && t[de + 3] == t[de] && digit(t[de + 4]) && digit(t[de + 5]) &&
            !(de + 6 < n && (digit(t[de + 6]) || letter_at(t, n, de + 6)))) {
            unsigned mm = (unsigned)atoi(t + de + 1), dd = (unsigned)atoi(t + de + 4);
            if (mm >= 1 && mm <= 12 && dd >= 1 && dd <= 31) {
                snprintf(v, sizeof(v), "%u/%u/%.4s", dd, mm, t + q);
                return finish(in, s, de + 6, "date", v,
                              previous_cue(e, t, p, "day") || previous_cue(e, t, p, "noday") ? "" : "ngay");
            }
        }

        /* 1m78 một mét bảy mươi tám */
        if (plain && p == q && de - q <= 1 && de + 2 < n && t[de] == 'm' && digit(t[de + 1]) &&
            digit(t[de + 2]) && !(de + 3 < n && digit(t[de + 3])) && !letter_at(t, n, de + 3)) {
            snprintf(v, sizeof(v), "%.*s|%c%c", (int)(de - q), t + q, t[de + 1], t[de + 2]);
            return finish(in, s, de + 3, "height", v, "");
        }

        /* 5G, 4K: digits then letters that are no unit */
        if (plain && p == q && (!p || !letter_at(t, n, p - 1)) && de - q <= 4) {
            size_t l = de;
            while (l < n && alpha(t[l]))
                ++l;
            if (l > de && !letter_at(t, n, l) && !(l < n && digit(t[l])) &&
                !suffix_at(e, t, n, de, key, sizeof(key), NULL) && !clock_at(t, n, q, w, sizeof(w))) {
                snprintf(v, sizeof(v), "%.*s|%.*s", (int)(de - q), t + q, (int)(l - de), t + de);
                return finish(in, s, l, "numalpha", v, "");
            }
        }

        /* phone: 0912 345 678, 0912.345.678, 090-123-4567; a hotline 1900 1234;
           a code after mã, OTP, tổng đài; a service number after gọi (114) */
        {
            int hotline = de - q == 4 && (!strncmp(t + q, "1900", 4) || !strncmp(t + q, "1800", 4));
            /* mã nguồn (source code) is no code cue */
            int code = cue_before(e, t, p, "code", 80) && !cue_before(e, t, p, "code_not", 80);
            /* seven or more ungrouped digits not ending in 000 are a code (7480201);
               so are five after số (mang số 240715) and four after cổng (8080) */
            int ungrouped = !(de + 1 < n && strchr(".,", t[de]) && digit(t[de + 1])) &&
                            !(de - q >= 3 && !memcmp(t + de - 3, "000", 3));
            int long_code = ungrouped && (de - q >= 7 ||
                                          (de - q >= 5 && previous_cue(e, t, p, "id5")) ||
                                          (de - q >= 4 && previous_cue(e, t, p, "id4")));
            if (plain && (t[q] == '0' || hotline || code || long_code)) {
                size_t digits = 0, groups = 0;
                z = q;
                while (z < n) {
                    size_t g = z;
                    while (z < n && digit(t[z]))
                        ++z;
                    if (z == g)
                        break;
                    digits += z - g, ++groups;
                    if (z + 1 < n && (t[z] == ' ' || t[z] == '.' || t[z] == '-') && digit(t[z + 1]))
                        ++z;
                    else
                        break;
                }
                if (!letter_at(t, n, z) && !suffix_at(e, t, n, z, key, sizeof(key), NULL) &&
                    ((t[q] == '0' && digits >= 9 && digits <= 11 && groups <= 5) ||
                     (hotline && groups >= 2 && digits >= 8) ||
                     (code && digits >= 3) || (long_code && groups == 1))) {
                    size_t k, used = 0;
                    for (k = q; k < z && used + 1 < sizeof(v); ++k)
                        if (digit(t[k]))
                            v[used++] = t[k];
                    v[used] = 0;
                    return finish(in, s, z, "digits", v, "");
                }
            }
            if (plain && de - q == 3 && !letter_at(t, n, de) && !(de < n && digit(t[de])) &&
                !(de + 1 < n && strchr(".,", t[de]) && digit(t[de + 1]))) {
                char three_digits[4] = {t[q], t[q + 1], t[q + 2], 0};
                if (res(e, "vi_service", three_digits) && cue_before(e, t, p, "call", 16))
                    return finish(in, s, de, "digits", three_digits, "");
            }
            /* gửi tới 8085: a short number right after a sending phrase */
            if (plain && de - q >= 3 && de - q <= 6 && !letter_at(t, n, de) && !(de < n && digit(t[de])) &&
                !(de + 1 < n && strchr(".,", t[de]) && digit(t[de + 1])) && cue_before(e, t, p, "sms", 12)) {
                snprintf(v, sizeof(v), "%.*s", (int)(de - q), t + q);
                return finish(in, s, de, "digits", v, "");
            }
        }

        /* 24/7 */
        if (plain && de < n && t[de] == '/') {
            size_t y = de + 1;
            while (y < n && digit(t[y]))
                ++y;
            if (y > de + 1 && y - q < sizeof(key) && !letter_at(t, n, y) && !(y < n && digit(t[y]))) {
                snprintf(key, sizeof(key), "%.*s", (int)(y - q), t + q);
                if (res(e, "vi_idiom", key))
                    return finish(in, s, y, "idiom", key, "");
            }
        }

        /* clock and clock range: 9:30, 8h-17h */
        if (plain && (z = clock_at(t, n, q, v, sizeof(v))) != 0) {
            size_t r = dash_after(t, n, z), y;
            if (r && (y = clock_at(t, n, r, w, sizeof(w))) != 0) {
                snprintf(sec, sizeof(sec), "%.95s|%.95s", v, w);
                flags(t, n, p, y, fl, sizeof(fl));
                return finish(in, s, y, "timerange", sec, fl);
            }
            /* 10:00 AM mười giờ sáng, 7:30 PM bảy giờ ba mươi phút chiều, 9:00 SA, 5:00 CH,
               10:00 a.m. (2026-10-14) */
            {
                int am = 0;
                size_t me = meridiem_at(t, n, z, &am);
                if (me) {
                    char vv[TTF_IR_VALUE_SIZE];
                    snprintf(vv, sizeof(vv), "%.80s", v);
                    flags(t, n, p, me, fl, sizeof(fl));
                    return finish(in, s, me, am ? "timeam" : "timepm", vv, fl);
                }
            }
            flags(t, n, p, z, fl, sizeof(fl));
            return finish(in, s, z, "time", v, fl);
        }

        /* days of one month: 20-25/11, 12-14/10/2026 */
        if (plain && de - q <= 2) {
            size_t r = dash_after(t, n, de), r2 = r, m0, m1, y0, y;
            while (r && r2 < n && digit(t[r2]))
                ++r2;
            if (r && r2 > r && r2 - r <= 2 && r2 + 1 < n && t[r2] == '/' && digit(t[r2 + 1])) {
                unsigned d1 = (unsigned)atoi(t + q), d2 = (unsigned)atoi(t + r), m;
                m0 = m1 = r2 + 1;
                while (m1 < n && digit(t[m1]))
                    ++m1;
                m = (unsigned)atoi(t + m0);
                y0 = y = m1;
                if (m1 + 2 < n && t[m1] == '/' && digit(t[m1 + 1]))
                    for (y0 = y = m1 + 1; y < n && digit(t[y]);)
                        ++y;
                if (m1 - m0 <= 2 && m >= 1 && m <= 12 && d1 >= 1 && d1 < d2 && d2 <= 31 &&
                    (y == y0 || y - y0 == 4 || y - y0 == 2) && !letter_at(t, n, y) &&
                    !(y < n && digit(t[y]))) {
                    snprintf(v, sizeof(v), "%u|%u/%u/%.*s", d1, d2, m, (int)(y - y0), t + y0);
                    return finish(in, s, y == y0 ? m1 : y, "daterange", v, "");
                }
            }
        }

        /* dates: 13/10/2026, 13-10-2026, 13.10.2026; 30/4, ngày 26-6, ngày 2.9, lễ 30-4,
           30-4 và 1-5; 30/4-1/5; tháng 10/2026 */
        if (plain && de - q <= 2 && de + 1 < n && (t[de] == '/' || t[de] == '-' || t[de] == '.') &&
            digit(t[de + 1])) {
            char sep = t[de];
            size_t m0 = de + 1, m1 = m0;
            unsigned d = (unsigned)atoi(t + q), m;
            /* ngày is said unless a day word, lễ or và comes before */
            int day_said = previous_cue(e, t, p, "day") || previous_cue(e, t, p, "noday") ||
                           (sep == '.' && cue_before(e, t, p, "daywide", 40));
            while (m1 < n && digit(t[m1]))
                ++m1;
            m = (unsigned)atoi(t + m0);
            /* Ngày Nhà giáo Việt Nam 20-11: the holiday name already says ngày */
            if (sep == '-' && d > m && !previous_cue(e, t, p, "daypart") && cue_before(e, t, p, "daywide", 40))
                day_said = 1;
            /* Mỗi ngày 2-3 lần, sáng 8-10 giờ: a dash pair before a count word is a range */
            if (sep == '-' && m1 + 1 < n && t[m1] == ' ') {
                static const char *const counts[] = {"lần", "lượt", "giờ", "phút", "tiếng", "tuần", "tháng",
                                                     "người", "viên", "cái", "ly", "cốc", "bữa"};
                size_t c;
                for (c = 0; c < sizeof(counts) / sizeof(*counts); ++c) {
                    size_t l = strlen(counts[c]);
                    if (m1 + 1 + l <= n && !memcmp(t + m1 + 1, counts[c], l) && !letter_at(t, n, m1 + 1 + l))
                        m = 0;
                }
            }
            if (m1 - m0 <= 2 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
                if (m1 + 2 < n && t[m1] == sep && digit(t[m1 + 1])) {
                    size_t y0 = m1 + 1, y = y0;
                    while (y < n && digit(t[y]))
                        ++y;
                    if ((y - y0 == 4 || y - y0 == 2) && !letter_at(t, n, y) &&
                        !(y < n && (digit(t[y]) || (t[y] == sep && y + 1 < n && digit(t[y + 1]))))) {
                        snprintf(v, sizeof(v), "%u/%u/%.*s", d, m, (int)(y - y0), t + y0);
                        return finish(in, s, y, "date", v, day_said ? "" : "ngay");
                    }
                }
                if (!(m1 < n && (digit(t[m1]) || letter_at(t, n, m1) ||
                                 /* ngày 30.6. ends the sentence */
                                 (t[m1] == sep && !(sep == '.' && (m1 + 1 == n || t[m1 + 1] == ' ' ||
                                                                   t[m1 + 1] == '\n'))))) &&
                    !(m1 + 1 < n && strchr("/.,", t[m1]) && digit(t[m1 + 1])) &&
                    ((sep == '/' && (previous_cue(e, t, p, "date") || d > m || coordinated(t, p, 0) ||
                                     cue_before(e, t, p, "deadline", 48))) ||
                     (sep == '.' && d == m) ||
                     (sep != '/' && (previous_cue(e, t, p, "day") || previous_cue(e, t, p, "holiday") ||
                                     coordinated(t, p, 0) ||
                                     /* Ngày Nhà giáo 20.11; a dash pair after Mỗi ngày stays a range */
                                     (sep == '.' && cue_before(e, t, p, "daywide", 40)) ||
                                     /* Sáng 2-1, Ngày Nhà giáo Việt Nam 20-11: a dash pair with the
                                        day above the month is a date (2-3 lần stays a range;
                                        owner sets, 2026-10-14) */
                                     (sep == '-' && d > m &&
                                      (previous_cue(e, t, p, "daypart") || cue_before(e, t, p, "daywide", 40))))))) {
                    /* 30/4-1/5: a second day-month after a dash */
                    size_t r = sep == '/' ? dash_after(t, n, m1) : 0, r1 = r, r2;
                    while (r && r1 < n && digit(t[r1]))
                        ++r1;
                    if (r && r1 > r && r1 - r <= 2 && r1 + 1 < n && t[r1] == '/' && digit(t[r1 + 1])) {
                        unsigned d2 = (unsigned)atoi(t + r), m2 = (unsigned)atoi(t + r1 + 1);
                        for (r2 = r1 + 1; r2 < n && digit(t[r2]);)
                            ++r2;
                        if (r2 - r1 - 1 <= 2 && d2 >= 1 && d2 <= 31 && m2 >= 1 && m2 <= 12 &&
                            !letter_at(t, n, r2) && !(r2 < n && (digit(t[r2]) || t[r2] == '/'))) {
                            snprintf(v, sizeof(v), "%u/%u/|%u/%u/", d, m, d2, m2);
                            return finish(in, s, r2, "date2", v, day_said ? "" : "ngay");
                        }
                    }
                    snprintf(v, sizeof(v), "%u/%u/", d, m);
                    return finish(in, s, m1, "date", v, day_said ? "" : "ngay");
                }
            }
            /* hiệu lực đến 12/28: a card expiry, month and two-digit year */
            if (sep == '/' && d >= 1 && d <= 12 && m1 - m0 == 2 &&
                !(m1 < n && (digit(t[m1]) || letter_at(t, n, m1) || t[m1] == '/')) &&
                cue_before(e, t, p, "expiry", 48)) {
                snprintf(v, sizeof(v), "%u/20%.2s", d, t + m0);
                return finish(in, s, m1, "monthyear", v, previous_cue(e, t, p, "month") ? "" : "thang");
            }
            if ((sep == '/' || sep == '-') && d >= 1 && d <= 12 && m1 - m0 == 4 &&
                !(m1 < n && (digit(t[m1]) || letter_at(t, n, m1)))) {
                size_t r = dash_after(t, n, m1), r1 = r, r2;
                snprintf(v, sizeof(v), "%u/%.*s", d, 4, t + m0);
                /* 3/2023-12/2024: a second month and year after a dash */
                while (r && r1 < n && digit(t[r1]))
                    ++r1;
                if (r && r1 > r && r1 - r <= 2 && r1 + 1 < n && t[r1] == '/') {
                    for (r2 = r1 + 1; r2 < n && digit(t[r2]);)
                        ++r2;
                    if (r2 - r1 - 1 == 4 && atoi(t + r) >= 1 && atoi(t + r) <= 12 &&
                        !letter_at(t, n, r2) && !(r2 < n && digit(t[r2]))) {
                        size_t used = strlen(v);
                        snprintf(v + used, sizeof(v) - used, "|%u/%.4s", (unsigned)atoi(t + r), t + r1 + 1);
                        return finish(in, s, r2, "monthyear2", v,
                                      previous_cue(e, t, p, "month") ? "" : "thang");
                    }
                }
                return finish(in, s, m1, "monthyear", v,
                              previous_cue(e, t, p, "month") ? "" : "thang");
            }
        }

        /* versions: 2.1.3, iOS 18.2, phiên bản 2.0 */
        if (plain && de + 1 < n && t[de] == '.' && digit(t[de + 1])) {
            size_t y = de, parts = 1;
            int ip = de - q <= 3 && atoi(t + q) <= 255;
            while (y + 1 < n && t[y] == '.' && digit(t[y + 1])) {
                size_t g = ++y;
                while (y < n && digit(t[y]))
                    ++y;
                ip &= y - g <= 3 && atoi(t + g) <= 255;
                ++parts;
            }
            ip &= parts == 4;
            /* 1.250.000.000: groups of three after the first are thousands, not an IP */
            if (ip) {
                size_t g = de, all_three = 1;
                while (g + 1 < y && t[g] == '.') {
                    size_t h = g + 1;
                    while (h < y && digit(t[h]))
                        ++h;
                    all_three &= h - g - 1 == 3;
                    g = h;
                }
                ip = !all_three;
            }
            if (!letter_at(t, n, y) && !(y + 1 < n && t[y] == '.' && digit(t[y + 1]))) {
                size_t back = p, ascii = 1, letters = 0;
                while (back && t[back - 1] == ' ')
                    --back;
                while (back && t[back - 1] != ' ') {
                    --back;
                    letters += alpha(t[back]);
                    ascii &= (unsigned char)t[back] < 0x80;
                }
                /* 4.0 (công nghiệp 4.0): a dotted .0 label */
                if (ip || (parts == 2 && y == de + 2 && t[de + 1] == '0') ||
                    (parts >= 3 && !three(t, n, de + 1)) ||
                    (parts == 2 && !three(t, n, de + 1) && ((ascii && letters) ||
                                                            previous_cue(e, t, p, "version")))) {
                    snprintf(v, sizeof(v), "%.*s", (int)(y - q), t + q);
                    return finish(in, s, y, "version", v, "");
                }
            }
        }
    }

    if (!parse_number(t, n, q, &a))
        return 0;
    q = a.end;
    if (prefix_currency && a.decimal) {
        const char *comma = strchr(a.value, ',');
        if (comma && comma - a.value <= 3 && strlen(comma + 1) == 3 && strspn(comma + 1, "0123456789") == 3) {
            memmove((char *)comma, comma + 1, strlen(comma + 1) + 1);
            a.decimal = 0;
            a.grouped = 1;
        }
    }

    /* dimensions: 60x90 cm, 40 × 30 × 20 cm, 1920x1080 */
    if (!negative && !approx) {
        size_t z1 = q, k2;
        char dims[2 * TTF_IR_VALUE_SIZE + 8];
        int count = 1;
        snprintf(dims, sizeof(dims), "%s", a.value);
        for (k2 = 0; k2 < 2; ++k2) {
            size_t x = z1 + (z1 < n && t[z1] == ' ');
            size_t w2 = x < n && (t[x] == 'x' || t[x] == 'X' || t[x] == '*') ? 1
                        : x + 2 <= n && !strncmp(t + x, "×", 2) ? 2 : 0;
            size_t y = x + w2 + (w2 && x + w2 < n && t[x + w2] == ' ');
            if (!w2 || y >= n || !digit(t[y]) || !parse_number(t, n, y, &b) || b.leading_zero)
                break;
            if (strlen(dims) + strlen(b.value) + 2 >= sizeof(dims))
                break;
            strcat(dims, "|");
            strcat(dims, b.value);
            z1 = b.end;
            ++count;
        }
        if (count >= 2 && !letter_at(t, n, z1)) {
            char mid[24], per[24];
            size_t end = amount_tail(e, t, n, z1, key, sizeof(key), mid, sizeof(mid), per, sizeof(per));
            return finish(in, s, end, "dims", dims, key);
        }
    }

    /* ranges: 3-5, 2020–2025, 10-20%; a higher first number is a score (2-1) */
    {
        /* 500k-800k: the first end may carry its own scale */
        size_t qa = suffix_at(e, t, n, q, w, sizeof(w), "s");
        if (!qa || (qa < n && t[qa] != '-' && t[qa] != ' ' && (unsigned char)t[qa] < 0x80))
            qa = q, w[0] = 0;
        z = dash_after(t, n, qa);
        if (!z)
            w[0] = 0;
    }
    if (!negative && !approx && z != 0 && digit(t[z]) &&
        parse_number(t, n, z, &b) && !b.leading_zero && !a.leading_zero &&
        !(b.end < n && (t[b.end] == '-' || t[b.end] == '/' || t[b.end] == ':'))) {
        char mid[24], per[24];
        double x = atof(a.value), y = atof(b.value);
        size_t end = amount_tail(e, t, n, b.end, key, sizeof(key), mid, sizeof(mid), per, sizeof(per));
        flags(t, n, p, end, fl, sizeof(fl));
        /* Hòa 1-1 một một: a score after hòa, thắng, thua, tỷ số (owner sets) */
        snprintf(sec, sizeof(sec), "%s|%s|%s|%s|%s|%s", key,
                 x <= y && !previous_cue(e, t, p, "score") ? "to" : "pair", fl, mid, per, w);
        snprintf(v, sizeof(v), "%s|%s", a.value, b.value);
        return finish(in, s, end, "range", v, sec);
    }

    /* 4,9/5 sao bốn phẩy chín trên năm: a decimal over a small number is a score */
    if (a.decimal && !a.grouped && q + 1 < n && t[q] == '/' && digit(t[q + 1]) && parse_number(t, n, q + 1, &b) &&
        !b.grouped && !b.decimal && strlen(b.value) <= 2 && !letter_at(t, n, b.end) &&
        !(b.end < n && t[b.end] == '/')) {
        snprintf(v, sizeof(v), "%s%s|%s", negative ? "-" : "", a.value, b.value);
        return finish(in, s, b.end, "frac", v, "tren|");
    }
    /* fractions: 1/2 một phần hai; 120/80 mmHg and Nghị định 100/2019 read trên;
       8/10, 30/60 tiêu chí read trên (a count out of ten or more); 1/1.000 một phần
       nghìn (owner sets, 2026-10-14) */
    if (!a.grouped && !a.decimal && q + 1 < n && t[q] == '/' && digit(t[q + 1]) &&
        parse_number(t, n, q + 1, &b) && !b.decimal) {
        int year = strlen(b.value) == 4 && (!strncmp(b.value, "19", 2) || !strncmp(b.value, "20", 2)) &&
                   strlen(a.value) <= 4;
        if (!(b.end < n && ((t[b.end] == '/' && !(year && letter_at(t, n, b.end + 1))) ||
                            letter_at(t, n, b.end)))) {
            size_t ue = suffix_at(e, t, n, b.end, key, sizeof(key), "u");
            int out_of = atoi(a.value) >= 2 && atoi(b.value) >= 10 && !b.grouped;
            snprintf(v, sizeof(v), "%s%s|%s", negative ? "-" : "", a.value, b.value);
            snprintf(sec, sizeof(sec), "%s|%s", ue || year || out_of ? "tren" : "", ue ? key : "");
            return finish(in, s, ue ? ue : b.end, "frac", v, sec);
        }
    }

    /* codes with a leading zero: 05, 007 */
    if (a.leading_zero && !a.decimal && !negative && !prefix_currency) {
        flags(t, n, p, q, fl, sizeof(fl));
        return finish(in, s, q, "digits", a.value, fl);
    }

    /* giải 1 giải nhất, giải 2 giải nhì (owner sets); giành hạng 1 hạng nhất, đứng hạng 2 hạng nhì:
       a placing after a ranking verb (round 24; was hạng một). Vé hạng 2, bệnh viện hạng 1 are
       classes and stay cardinal. */
    if (!negative && !a.grouped && !a.decimal && (!strcmp(a.value, "1") || !strcmp(a.value, "2")) &&
        !letter_at(t, n, q) &&
        (previous_word(t, p, "giải|Giải") ||
         (previous_word(t, p, "hạng|Hạng") && p >= 8 &&
          previous_word(t, p - 1 - strlen("hạng"), "giành|đoạt|đạt|xếp|đứng|về|giữ|chiếm|lên|leo|tụt|xuống|Giành|Đoạt|Xếp|Đứng")))) {
        snprintf(v, sizeof(v), "%s", a.value);
        return finish(in, s, q, "prize", v, "");
    }
    /* thứ 4 thứ tư, tháng 4 tháng tư */
    if (!negative && !a.grouped && !a.decimal && strlen(a.value) <= 2 && !letter_at(t, n, q) &&
        !(q + 1 < n && strchr("/-.,", t[q]) && digit(t[q + 1]))) {
        if (previous_cue(e, t, p, "ordinal"))
            return finish(in, s, q, "ord", a.value, "");
        if (previous_cue(e, t, p, "month") && atoi(a.value) >= 1 && atoi(a.value) <= 12)
            return finish(in, s, q, "month", a.value, "");
    }

    /* a number and its suffix: 15.000đ, 2,5 triệu USD, 4,8%/năm, 320 đồng/lít */
    {
        char mid[24], per[24];
        size_t end = amount_tail(e, t, n, q, key, sizeof(key), mid, sizeof(mid), per, sizeof(per));
        /* 15 độ C mười lăm độ xê: the scale letter written after the word độ reads as °C, °F
           (round 24; the C was the Roman numeral một trăm) */
        if (!key[0] && !mid[0] && q + 7 < n && t[q] == ' ' && !memcmp(t + q + 1, "độ ", strlen("độ ")) &&
            (t[q + 1 + strlen("độ ")] == 'C' || t[q + 1 + strlen("độ ")] == 'F') &&
            !letter_at(t, n, q + 2 + strlen("độ ")) && !(q + 2 + strlen("độ ") < n && digit(t[q + 2 + strlen("độ ")]))) {
            snprintf(key, sizeof(key), "u:°%c", t[q + 1 + strlen("độ ")]);
            end = q + 2 + strlen("độ ");
        }
        if (prefix_currency) {
            char sym[4] = {0};
            memcpy(sym, t + p, t[p] == '$' ? 1 : t[p] == '\xe2' ? 3 : 2); /* € ₫ are three bytes */
            snprintf(key, sizeof(key), "c:%s", sym);
        }
        flags(t, n, p, end, fl, sizeof(fl));
        snprintf(v, sizeof(v), "%s%s", negative ? "-" : plus ? "+" : "", a.value);
        /* SPF 50+ năm mươi cộng: a plus right after the number, then a space or the end */
        if (!*key && !mid[0] && end < n && t[end] == '+' &&
            (end + 1 == n || t[end + 1] == ' ' || t[end + 1] == ',' || t[end + 1] == '.'))
            snprintf(mid, sizeof(mid), "%s", res(e, "number", "math_plus") ? res(e, "number", "math_plus") : "+"), ++end;
        snprintf(sec, sizeof(sec), "%s|%s%s|%s|%s", key, fl, approx ? "~" : "", mid, per);
        return finish(in, s, end, "num", v, sec);
    }
}

/* ---- verbalization ---- */

static ttf_status_t date(const ttf_engine_t *e, ttf_buffer_t *b, const char *v, int day_word) {
    const char *s1 = strchr(v, '/'), *s2 = s1 ? strchr(s1 + 1, '/') : NULL;
    if (!s1 || !s2)
        return TTF_EINVAL;
    if (day_word)
        TRY(word(e, b, "day"));
    TRY(integer(e, b, v, (size_t)(s1 - v)));
    TRY(word(e, b, "month"));
    TRY(month(e, b, s1 + 1, (size_t)(s2 - s1 - 1)));
    if (s2[1]) {
        TRY(word(e, b, "year"));
        TRY(integer(e, b, s2 + 1, strlen(s2 + 1)));
    }
    return TTF_OK;
}

/* H:MM:SS, parts may be empty: chín giờ ba mươi phút; :00 is not said */
static ttf_status_t clock_words(const ttf_engine_t *e, ttf_buffer_t *b, const char *v,
                                size_t n) {
    const char *c1 = memchr(v, ':', n), *c2 = c1 ? memchr(c1 + 1, ':', n - (size_t)(c1 + 1 - v)) : NULL;
    size_t mn, sn;
    if (!c1 || !c2)
        return TTF_EINVAL;
    TRY(integer(e, b, v, (size_t)(c1 - v)));
    TRY(word(e, b, "hour"));
    mn = (size_t)(c2 - c1 - 1);
    sn = n - (size_t)(c2 + 1 - v);
    if (mn && strncmp(c1 + 1, "00", 2)) {
        TRY(integer(e, b, c1 + 1, mn));
        TRY(word(e, b, "minute"));
    }
    if (sn && strncmp(c2 + 1, "00", 2)) {
        TRY(integer(e, b, c2 + 1, sn));
        TRY(word(e, b, "second"));
    }
    return TTF_OK;
}

/* The n-th |-separated field of s, copied. */
static void field(const char *s, int k, char *out, size_t cap) {
    const char *bar;
    while (k-- > 0 && (bar = strchr(s, '|')) != NULL)
        s = bar + 1;
    if (k >= 0) {
        *out = 0;
        return;
    }
    bar = strchr(s, '|');
    snprintf(out, cap, "%.*s", (int)(bar ? (size_t)(bar - s) : strlen(s)), s);
}

static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface,
                              size_t length, ttf_buffer_t *b);
/* The object a control asked for (3{@ordinal}, 2025-10-15{@date}), read as the Vietnamese
   pack reads its written form (a decimal comma: 3,25); *handled 0 leaves it to the
   shared-object path. */
static ttf_status_t control_object(const ttf_engine_t *e, const ttf_semantic_t *s, ttf_buffer_t *b,
                                   int *handled) {
    const ttf_language_pack_t *self = ttf_find_pack(e, "vi-VN");
    char v[TTF_IR_VALUE_SIZE], text[2 * TTF_IR_VALUE_SIZE + 48];
    size_t i;
    snprintf(v, sizeof(v), "%s", s->value);
    if (s->type != TTF_SEM_VERSION && s->type != TTF_SEM_IP_ADDRESS && s->type != TTF_SEM_DATE &&
        s->type != TTF_SEM_TIME)
        for (i = 0; v[i]; ++i)
            if (v[i] == '.')
                v[i] = ',';
    switch (s->type) {
    case TTF_SEM_CARDINAL:
    case TTF_SEM_NUMBER:
        {
            /* 0042{@cardinal} forty-two: leading zeros would make the written form a code */
            size_t at = (*v == '-' || *v == '+'), z = at;
            while (v[z] == '0' && v[z + 1] >= '0' && v[z + 1] <= '9')
                ++z;
            snprintf(text, sizeof(text), "%.*s%s", (int)at, v, v + z);
        }
        break;
    case TTF_SEM_ORDINAL:
        snprintf(text, sizeof(text), "thứ %s", v);
        break;
    case TTF_SEM_DATE:
        if (!strcmp(s->unit, "year"))
            return integer(e, b, v, strlen(v));
        if (strlen(v) != 10)
            return TTF_EINVAL;
        {
            /* mười lăm tháng mười năm …: the control does not see a ngày before it, so the
               date reads without one (ngày 2025-10-15{@date} is not ngày ngày …) */
            ttf_semantic_t t = *s;
            snprintf(t.value, sizeof(t.value), "%d/%d/%.4s", atoi(v + 8), atoi(v + 5), v);
            snprintf(t.unit, sizeof(t.unit), "@vi-date");
            t.secondary[0] = 0;
            t.layer = TTF_LAYER_SYSTEM;
            return verbalize(e, &t, t.value, strlen(t.value), b);
        }
    case TTF_SEM_FRACTION:
        snprintf(text, sizeof(text), "%s/%s", v, s->secondary);
        break;
    case TTF_SEM_PHONE:
        /* +66-2-123-4567 cộng sáu sáu hai ... */
        if (*v == '+')
            TRY(word(e, b, "math_plus"));
        return digits_each(e, b, v, strlen(v));
    case TTF_SEM_RANGE:
        if (!strcmp(s->rule, "syntax.score")) { /* 10:10 mười mười, as behind tỉ số */
            TRY(integer(e, b, v, strlen(v)));
            return integer(e, b, s->secondary, strlen(s->secondary));
        }
        snprintf(text, sizeof(text), "%s-%s", v, s->secondary);
        break;
    case TTF_SEM_MEASURE:
        snprintf(text, sizeof(text), "%s %s", v, s->unit);
        break;
    case TTF_SEM_VERSION: {
        /* 2.10 hai chấm mười: one dot alone is read as a decimal */
        const char *dot = strchr(v, '.');
        if (v[0] >= '0' && v[0] <= '9' && dot && !strchr(dot + 1, '.')) {
            TRY(integer(e, b, v, (size_t)(dot - v)));
            TRY(word(e, b, "dot"));
            return dot[1] == '0' && dot[2] ? digits_each(e, b, dot + 1, strlen(dot + 1)) : integer(e, b, dot + 1, strlen(dot + 1));
        }
    }
    /* fall through */
    case TTF_SEM_IP_ADDRESS:
    case TTF_SEM_TIME:
        snprintf(text, sizeof(text), "%s", v);
        break;
    case TTF_SEM_CURRENCY: {
    const char *sign = !strcmp(s->unit, "USD") ? "$" : !strcmp(s->unit, "EUR") ? "€"
                       : !strcmp(s->unit, "GBP") ? "£" : NULL;
        if (sign)
            snprintf(text, sizeof(text), "%s%s", sign, v);
        else
            snprintf(text, sizeof(text), "%s %s", v, !strcmp(s->unit, "VND") ? "đồng" : s->unit);
        break;
    }
    case TTF_SEM_PERCENT:
        snprintf(text, sizeof(text), "%s%%", v);
        break;
    default:
        *handled = 0;
        return TTF_OK;
    }
    return ttf_control_reread(e, self, text, b);
}
static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface,
                              size_t length, ttf_buffer_t *b) {
    const char *mode = s->unit, *v = s->value;
    char f0[TTF_IR_VALUE_SIZE], f1[TTF_IR_VALUE_SIZE], f2[TTF_IR_VALUE_SIZE], f3[32], f4[32];
    /* explicit controls in annotated input (2026-10-15) */
    if (s->type == TTF_SEM_CUSTOM && !strcmp(s->rule, "control.pattern") && strcmp(s->unit, "@alphabet")) {
        if (!strcmp(s->unit, "@email") || !strcmp(s->unit, "@url"))
            return ttf_electronic_control(e, s, surface, length, b);
        if (!strcmp(s->unit, "@native") || !strcmp(s->unit, "@sino") || !strcmp(s->unit, "@counter"))
            return TTF_EINVAL; /* the Korean number systems */
        return ttf_semantic_control(e, s, surface, length, b);
    }
    if (s->layer == TTF_LAYER_USER && strncmp(s->unit, "@vi-", 4)) {
        int handled = 1;
        ttf_status_t st = control_object(e, s, b, &handled);
        if (handled)
            return st;
    }
    if (strncmp(mode, "@vi-", 4)) {
        /* Shared objects in a Vietnamese sentence. */
        if (s->type == TTF_SEM_PHONE || s->type == TTF_SEM_DIGIT_SEQUENCE)
            return digits_each(e, b, surface, length);
        if ((s->type == TTF_SEM_CARDINAL || s->type == TTF_SEM_NUMBER) && *v &&
            strspn(v, "0123456789") == strlen(v))
            return integer(e, b, v, strlen(v));
        /* an address label (abc123@gmail.com): digits one by one, letters as written */
        if (s->type == TTF_SEM_CUSTOM && !strcmp(mode, "@alphabet"))
            return !strcmp(s->secondary, "control-surface") ? digits_each(e, b, surface, length)
                                                           : digits_each(e, b, v, strlen(v));
        /* P = U × I P bằng U nhân I: a shared expression reads with the Vietnamese operators
           (owner sets, 2026-10-14) */
        if (s->type == TTF_SEM_SYMBOL && !strcmp(mode, "@expression") && *v)
            return maths_reading(e, b, v);
        return ttf_buffer_append(b, surface, length);
    }
    mode += 4;
    if (strchr(s->secondary, '<'))
        TRY(ttf_buffer_puts(b, " "));
    if (!strcmp(mode, "math")) {
        TRY(maths_reading(e, b, v));
    } else if (!strcmp(mode, "intl")) {
        TRY(word(e, b, "math_plus"));
        TRY(digits_each(e, b, v, strlen(v)));
    } else if (!strcmp(mode, "lit")) {
        TRY(put(b, v));
    } else if (!strcmp(mode, "say")) {
        /* vi_dev_forms: w:words, n:number, d:digits one by one */
        const char *it = v;
        int first = 1;
        while (*it) {
            const char *bar = strchr(it, '|');
            size_t l = bar ? (size_t)(bar - it) : strlen(it);
            char item[TTF_IR_VALUE_SIZE];
            if (l < 2 || l - 2 >= sizeof(item) || it[1] != ':')
                return TTF_EINVAL;
            memcpy(item, it + 2, l - 2);
            item[l - 2] = 0;
            (void)first;
            if (it[0] == 'w')
                TRY(put(b, item));
            else if (it[0] == 'n')
                TRY(number(e, b, item));
            else if (it[0] == 'd')
                TRY(digits_each(e, b, item, strlen(item)));
            else
                return TTF_EINVAL;
            if (!bar)
                break;
            it = bar + 1;
        }
    } else if (!strcmp(mode, "circled")) {
        TRY(number(e, b, v));
    } else if (!strcmp(mode, "ratio")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        TRY(number(e, b, f0));
        if (!strcmp(s->secondary, "per"))
            TRY(word(e, b, "per"));
        TRY(number(e, b, f1));
    } else if (!strcmp(mode, "prize")) {
        TRY(word(e, b, v[0] == '1' ? "prize1" : "prize2"));
    } else if (!strcmp(mode, "plusminus")) {
        TRY(word(e, b, "plus_minus"));
        TRY(number(e, b, v));
        TRY(suffix(e, b, s->secondary));
    } else if (!strcmp(mode, "offset")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        field(v, 2, f2, sizeof(f2));
        TRY(put(b, f0));
        TRY(word(e, b, f1[0] == '+' ? "math_plus" : "math_minus"));
        TRY(integer(e, b, f2, strlen(f2)));
    } else if (!strcmp(mode, "road")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        TRY(put(b, res(e, "vi_road", f0)));
        TRY(integer(e, b, f1, strlen(f1)));
    } else if (!strcmp(mode, "hcode")) {
        /* SP-20481: SP hai không bốn tám một */
        const char *c = v;
        while (*c) {
            const char *g = c;
            int letters = 0, digits = 0;
            while (*c && *c != '-') {
                letters |= !digit(*c);
                digits |= digit(*c);
                ++c;
            }
            if (!letters && c - g <= 2)
                TRY(integer(e, b, g, (size_t)(c - g)));
            else
                for (; g < c; ) {
                    const char *r = g;
                    while (r < c && digit(*r) == digit(*g))
                        ++r;
                    if (digit(*g))
                        TRY(digits_each(e, b, g, (size_t)(r - g)));
                    else {
                        char letter[16];
                        snprintf(letter, sizeof(letter), "%.*s", (int)(r - g), g);
                        TRY(put(b, letter));
                    }
                    g = r;
                }
            (void)digits;
            if (*c == '-')
                ++c;
        }
    } else if (!strcmp(mode, "alnum") || !strcmp(mode, "numalpha")) {
        int letters_first = mode[0] == 'a';
        size_t dn;
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        dn = strlen(letters_first ? f1 : f0);
        if (letters_first)
            TRY(put(b, f0));
        TRY(dn <= 2 && (letters_first ? f1 : f0)[0] != '0' ? integer(e, b, letters_first ? f1 : f0, dn)
                                                            : digits_each(e, b, letters_first ? f1 : f0, dn));
        if (!letters_first)
            TRY(put(b, f1));
        else {
            field(v, 2, f2, sizeof(f2));
            if (*f2)
                TRY(put(b, f2));
        }
    } else if (!strcmp(mode, "trd")) {
        char rest[4] = "000";
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        memcpy(rest, f1, strlen(f1) < 3 ? strlen(f1) : 3);
        TRY(integer(e, b, f0, strlen(f0)));
        TRY(word(e, b, "million"));
        TRY(integer(e, b, rest, 3));
        TRY(word(e, b, "thousand"));
    } else if (!strcmp(mode, "tour")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        TRY(integer(e, b, f0, strlen(f0)));
        TRY(word(e, b, "day"));
        TRY(integer(e, b, f1, strlen(f1)));
        TRY(word(e, b, "night"));
    } else if (!strcmp(mode, "dims")) {
        int k2;
        for (k2 = 0; k2 < 3; ++k2) {
            field(v, k2, f0, sizeof(f0));
            if (!*f0)
                break;
            if (k2)
                TRY(word(e, b, "times"));
            TRY(number(e, b, f0));
        }
        TRY(suffix(e, b, s->secondary));
    } else if (!strcmp(mode, "digits"))
        TRY(digits_each(e, b, v, strlen(v)));
    else if (!strcmp(mode, "time"))
        TRY(clock_words(e, b, v, strlen(v)));
    else if (!strcmp(mode, "timeam") || !strcmp(mode, "timepm")) {
        TRY(clock_words(e, b, v, strlen(v)));
        TRY(word(e, b, mode[4] == 'a' ? "morning" : "afternoon"));
    }
    else if (!strcmp(mode, "timerange")) {
        const char *bar = strchr(v, '|');
        if (!bar)
            return TTF_EINVAL;
        TRY(clock_words(e, b, v, (size_t)(bar - v)));
        TRY(word(e, b, "to"));
        TRY(clock_words(e, b, bar + 1, strlen(bar + 1)));
    } else if (!strcmp(mode, "date"))
        TRY(date(e, b, v, !strcmp(s->secondary, "ngay")));
    else if (!strcmp(mode, "date2")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        TRY(date(e, b, f0, !strcmp(s->secondary, "ngay")));
        TRY(word(e, b, "to"));
        TRY(date(e, b, f1, 1));
    } else if (!strcmp(mode, "daterange")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        TRY(integer(e, b, f0, strlen(f0)));
        TRY(word(e, b, "to"));
        TRY(date(e, b, f1, 0));
    } else if (!strcmp(mode, "height")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        TRY(integer(e, b, f0, strlen(f0)));
        TRY(suffix(e, b, "u:m"));
        if (f1[0] == '0') {
            /* 1m05 một mét linh năm */
            TRY(word(e, b, "zero_tens"));
            TRY(digit_word(e, b, f1[1]));
        } else
            TRY(integer(e, b, f1, strlen(f1)));
    } else if (!strcmp(mode, "addr")) {
        char k2[24];
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        snprintf(k2, sizeof(k2), "addr_%s", f0);
        /* Phòng P.1205: the written word already says phòng (owner sets) */
        if (strcmp(s->secondary, "named"))
            TRY(word(e, b, k2));
        TRY(!strcmp(f0, "room") ? digits_each(e, b, f1, strlen(f1)) : integer(e, b, f1, strlen(f1)));
    }
    else if (!strcmp(mode, "monthyear")) {
        const char *sl = strchr(v, '/');
        if (!sl)
            return TTF_EINVAL;
        if (!strcmp(s->secondary, "thang"))
            TRY(word(e, b, "month"));
        TRY(month(e, b, v, (size_t)(sl - v)));
        TRY(word(e, b, "year"));
        TRY(integer(e, b, sl + 1, strlen(sl + 1)));
    } else if (!strcmp(mode, "monthyear2")) {
        const char *sl;
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        if (!(sl = strchr(f0, '/')))
            return TTF_EINVAL;
        if (!strcmp(s->secondary, "thang"))
            TRY(word(e, b, "month"));
        TRY(month(e, b, f0, (size_t)(sl - f0)));
        TRY(word(e, b, "year"));
        TRY(integer(e, b, sl + 1, strlen(sl + 1)));
        TRY(word(e, b, "to"));
        if (!(sl = strchr(f1, '/')))
            return TTF_EINVAL;
        TRY(word(e, b, "month"));
        TRY(month(e, b, f1, (size_t)(sl - f1)));
        TRY(word(e, b, "year"));
        TRY(integer(e, b, sl + 1, strlen(sl + 1)));
    } else if (!strcmp(mode, "month"))
        TRY(month(e, b, v, strlen(v)));
    else if (!strcmp(mode, "ord") || !strcmp(mode, "roman")) {
        int x;
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        x = atoi(f0);
        if (!strcmp(mode, "ord") || !strcmp(s->secondary, "ord"))
            TRY(x == 1 ? word(e, b, "ordinal1") : x == 4 ? word(e, b, "ordinal4")
                                                          : integer(e, b, f0, strlen(f0)));
        else
            TRY(integer(e, b, f0, strlen(f0)));
        if (*f1) {
            TRY(word(e, b, "year"));
            TRY(integer(e, b, f1, strlen(f1)));
        }
    } else if (!strcmp(mode, "weekday")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        if (f0[0] == 'C')
            TRY(word(e, b, "sunday"));
        else {
            /* T4 thứ tư (owner sets, 2026-10-14) */
            TRY(word(e, b, "weekday"));
            TRY(f0[0] == '4' ? word(e, b, "ordinal4") : digit_word(e, b, f0[0]));
        }
        if (*f1) {
            TRY(word(e, b, "to"));
            if (f1[0] == 'C')
                TRY(word(e, b, "sunday"));
            else {
                TRY(word(e, b, "weekday"));
                TRY(f1[0] == '4' ? word(e, b, "ordinal4") : digit_word(e, b, f1[0]));
            }
        }
    } else if (!strcmp(mode, "version")) {
        const char *p = v, *d;
        int parts = 1;
        for (d = v; *d; ++d)
            parts += *d == '.';
        while (*p) {
            size_t k = strspn(p, "0123456789");
            if (!k)
                return TTF_EINVAL;
            /* 192.168.10.25 một chín hai chấm một sáu tám chấm mười (owner sets) */
            TRY(parts == 4 && k == 3 ? digits_each(e, b, p, k) : integer(e, b, p, k));
            p += k;
            if (*p == '.') {
                TRY(word(e, b, "dot"));
                ++p;
            }
        }
    } else if (!strcmp(mode, "idiom")) {
        const char *reading = res(e, "vi_idiom", v);
        TRY(reading ? put(b, reading) : TTF_ERESOURCE);
    } else if (!strcmp(mode, "frac")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        field(s->secondary, 0, f2, sizeof(f2));
        field(s->secondary, 1, f3, sizeof(f3));
        TRY(number(e, b, f0));
        TRY(word(e, b, *f2 ? "per" : "over"));
        /* 1/4 một phần tư, 3/4 ba phần tư (owner, 2026-10-14) */
        if (!*f2 && !strcmp(f1, "4"))
            TRY(word(e, b, "denominator4"));
        else
            TRY(number(e, b, f1));
        TRY(suffix(e, b, f3));
    } else if (!strcmp(mode, "range")) {
        field(v, 0, f0, sizeof(f0));
        field(v, 1, f1, sizeof(f1));
        field(s->secondary, 0, f2, sizeof(f2));
        field(s->secondary, 1, f3, sizeof(f3));
        TRY(number(e, b, f0));
        field(s->secondary, 5, f4, sizeof(f4));
        if (*f4)
            TRY(suffix(e, b, f4));
        if (!strcmp(f3, "to"))
            TRY(word(e, b, "to"));
        TRY(number(e, b, f1));
        field(s->secondary, 3, f3, sizeof(f3));
        field(s->secondary, 4, f4, sizeof(f4));
        if (*f3)
            TRY(put(b, f3));
        TRY(suffix(e, b, f2));
        if (*f4) {
            TRY(word(e, b, "per_amount"));
            TRY(suffix(e, b, f4 + 1));
        }
    } else if (!strcmp(mode, "num")) {
        field(s->secondary, 0, f0, sizeof(f0));
        field(s->secondary, 1, f1, sizeof(f1));
        field(s->secondary, 2, f2, sizeof(f2));
        field(s->secondary, 3, f3, sizeof(f3));
        if (strchr(f1, '~'))
            TRY(word(e, b, "approx"));
        TRY(number(e, b, v));
        if (*f2)
            TRY(put(b, f2));
        TRY(suffix(e, b, f0));
        if (*f3) {
            /* 4.960.000 đồng/tháng: đồng một tháng (a unit over a unit keeps trên) */
            TRY(word(e, b, "per_amount"));
            TRY(suffix(e, b, f3 + 1));
        }
    } else
        return TTF_EINVAL;
    if (strchr(s->secondary, '>'))
        TRY(ttf_buffer_puts(b, " "));
    return TTF_OK;
}

/* Latin letters belong to the English pack; this pack takes a Latin sentence
   through context (latin_sentence) or a declared request. */
static int script_score(ttf_script_t script) {
    return script == TTF_SCRIPT_LATIN ? 1 : 0;
}

/* A declared request routes everything but Hangul and kana to this pack,
   except a sentence decided for another language (Please send 3 files). */
static int context_score(const ttf_pack_input_t *in) {
    const ttf_engine_t *e = in->engine;
    const ttf_language_pack_t *sentence;
    if (!e || !e->default_language || strcmp(e->default_language, VI) ||
        in->index >= in->token_count || in->tokens[in->index].script == TTF_SCRIPT_HANGUL ||
        in->tokens[in->index].script == TTF_SCRIPT_KANA)
        return 0;
    sentence = ttf_sentence_language(in);
    if (sentence && strcmp(sentence->language_tag, VI))
        return 0;
    return 1000;
}

const ttf_language_pack_t ttf_pack_vi_VN = {sizeof(ttf_language_pack_t),
                                            TTF_ABI_VERSION,
                                            VI,
                                            NULL,
                                            script_score,
                                            context_score,
                                            classify,
                                            verbalize,
                                            NULL,
                                            NULL,
                                            NULL};

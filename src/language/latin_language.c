/* Which language a sentence in Latin letters is written in (2026-12-28, European languages stage 0).
   Words are the evidence: each adds the weights of `sentence_word` (function words 4, common words 3);
   a longer unlisted word adds those of its ending (`sentence_ending`), or counts as German when a
   German word begins or ends it (Rechnungsnummer); accented letters add those of `sentence_letter`,
   and signs such as ¿ or R$ those of `sentence_mark`. The spelling of every word (`sentence_gram`, its
   three-letter groups) adds a little, enough to part languages that share the words. Names alone
   decide nothing: the winner needs evidence other than spelling. Codes, addresses and capital
   abbreviations are left out. A row names every language of its key at once, so that a word costs the
   same number of lookups however many languages there are. */
#include "latin_language.h"

static const char names[TTF_LATIN_COUNT][3] = {"en", "es", "pt", "it", "fr", "de", "vi"};
enum { MINIMUM = 2, WORD_BYTES = 48, ENDING_LETTERS = 5, MARK_BYTES = 4, WORD_SCALE = 16, GERMAN_PART = 5 };

typedef struct {
    char bytes[WORD_BYTES];     /* lower case, composed, NUL-terminated */
    size_t letter[WORD_BYTES];  /* offset of each letter */
    size_t length, letters;
    int upper, capital, too_long; /* upper: all capitals; capital: the first letter */
} word_t;

const char *ttf_latin_name(ttf_latin_t language) {
    return language < TTF_LATIN_COUNT ? names[language] : "und";
}
static int weights(const char *value, int out[TTF_LATIN_COUNT]) {
    while (*value) {
        size_t j;
        for (j = 0; j < TTF_LATIN_COUNT; ++j)
            if (value[0] == names[j][0] && value[1] == names[j][1])
                break;
        if (j == TTF_LATIN_COUNT || value[2] < '1' || value[2] > '9' || (value[3] && value[3] != ','))
            return 0;
        out[j] = value[2] - '0';
        value += value[3] ? 4 : 3;
    }
    return 1;
}
int ttf_latin_weights_valid(const char *value) {
    int out[TTF_LATIN_COUNT] = {0};
    size_t n = strlen(value);
    return n >= 3 && value[n - 1] != ',' && weights(value, out);
}
static const char *row(const ttf_engine_t *e, const char *kind, const char *key,
                       int out[TTF_LATIN_COUNT]) {
    const char *value = ttf_resource_get(e, kind, "*", key, NULL);
    memset(out, 0, sizeof(*out) * TTF_LATIN_COUNT);
    return value && weights(value, out) ? value : NULL;
}
static uint32_t lower(uint32_t cp) {
    if ((cp >= 'A' && cp <= 'Z') || (cp >= 0xc0 && cp <= 0xde && cp != 0xd7))
        return cp + 0x20;
    if (cp == 0x178)
        return 0xff;
    if (cp == 0x1e9e)
        return 0xdf;
    if ((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17e) || cp == 0x1af)
        return cp + (cp & 1u);
    if ((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14a && cp <= 0x177) || cp == 0x1a0 ||
        (cp >= 0x1ea0 && cp <= 0x1eff))
        return cp | 1u;
    return cp;
}
/* e + U+0301 is é: text from some systems writes the accent apart. */
static uint32_t compose(uint32_t base, uint32_t mark) {
    static const struct { char base; unsigned char grave, acute, circumflex, tilde, diaeresis; } table[] = {
        {'a', 0xe0, 0xe1, 0xe2, 0xe3, 0xe4}, {'e', 0xe8, 0xe9, 0xea, 0, 0xeb},
        {'i', 0xec, 0xed, 0xee, 0, 0xef},    {'o', 0xf2, 0xf3, 0xf4, 0xf5, 0xf6},
        {'u', 0xf9, 0xfa, 0xfb, 0, 0xfc},    {'n', 0, 0, 0, 0xf1, 0}};
    size_t i;
    if (mark == 0x327 && base == 'c')
        return 0xe7;
    for (i = 0; i < sizeof(table) / sizeof(*table); ++i)
        if (base == (uint32_t)table[i].base)
            return mark == 0x300   ? table[i].grave
                   : mark == 0x301 ? table[i].acute
                   : mark == 0x302 ? table[i].circumflex
                   : mark == 0x303 ? table[i].tilde
                   : mark == 0x308 ? table[i].diaeresis
                                   : 0;
    return 0;
}
static size_t encode(uint32_t cp, char *out) {
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xc0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3f));
        return 2;
    }
    out[0] = (char)(0xe0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
    out[2] = (char)(0x80 | (cp & 0x3f));
    return 3;
}
static int latin_letter(uint32_t cp) {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
           (cp >= 0xc0 && cp <= 0x24f && cp != 0xd7 && cp != 0xf7) || (cp >= 0x1e00 && cp <= 0x1eff);
}
/* The word at `at`; returns the byte after it. */
static size_t read_word(const char *text, size_t length, size_t at, word_t *word) {
    uint32_t cp, last = 0;
    size_t w;
    memset(word, 0, sizeof(*word));
    word->upper = 1;
    while (at < length && ttf_utf8_decode(text + at, length - at, &cp, &w) == 1) {
        if (cp >= 0x300 && cp <= 0x36f && word->letters) {
            uint32_t composed = compose(last, cp);
            if (composed && !word->too_long) {
                word->length = word->letter[word->letters - 1];
                word->length += encode(composed, word->bytes + word->length);
                last = composed;
            }
            at += w;
            continue;
        }
        if (!latin_letter(cp))
            break;
        last = lower(cp);
        if (!word->letters)
            word->capital = last != cp;
        word->upper &= last != cp;
        if (word->length + 4 >= WORD_BYTES)
            word->too_long = 1;
        else {
            word->letter[word->letters++] = word->length;
            word->length += encode(last, word->bytes + word->length);
        }
        at += w;
    }
    word->bytes[word->length] = 0;
    return at;
}
size_t ttf_latin_word(const char *text, size_t length, size_t at, char *out, size_t cap) {
    word_t word;
    size_t end = read_word(text, length, at, &word);
    snprintf(out, cap, "%s", word.too_long || word.length >= cap ? "" : word.bytes);
    return end;
}
static int alnum(const char *text, size_t length, size_t at) {
    unsigned char c = at < length ? (unsigned char)text[at] : 0;
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0xc0;
}
static int digit(unsigned char c) {
    return c >= '0' && c <= '9';
}
/* https://example.com/a: every word of an address with a scheme. */
static int in_url(const char *text, size_t length, size_t begin, size_t end) {
    size_t p = begin;
    if (end + 3 <= length && !memcmp(text + end, "://", 3))
        return 1;
    while (p && (unsigned char)text[p - 1] > ' ')
        --p;
    for (; p + 3 <= begin; ++p)
        if (!memcmp(text + p, "://", 3))
            return 1;
    return 0;
}
/* B12, a@b, #tag, report.pdf, 3km: a part of a code, an address or a number is no word. */
static int joined(const char *text, size_t length, size_t begin, size_t end, size_t letters) {
    unsigned char before = begin ? (unsigned char)text[begin - 1] : 0;
    unsigned char after = end < length ? (unsigned char)text[end] : 0;
    if (in_url(text, length, begin, end) || digit(before) || digit(after) || (before && strchr("@_#\\", before)) ||
        (after && strchr("@_\\", after)))
        return 1;
    if (before == '.' && begin > 1 && alnum(text, begin, begin - 2))
        return 1;
    return after == '.' && letters > 2 && alnum(text, length, end + 1);
}
/* Thomé J. W., Silva M. (1997): the first word is a name too when initials follow it. */
static int before_initial(const char *text, size_t length, size_t end) {
    return end + 2 < length && text[end] == ' ' && text[end + 1] >= 'A' && text[end + 1] <= 'Z' && text[end + 2] == '.';
}
/* Dr. Morel, and Dr Morel when the title is no other word: a capital follows. */
static int title_before_name(const char *text, size_t length, size_t end, int bare) {
    if (end < length && text[end] == '.')
        ++end;
    else if (!bare)
        return 0;
    return end + 1 < length && text[end] == ' ' &&
           ((text[end + 1] >= 'A' && text[end + 1] <= 'Z') || (unsigned char)text[end + 1] == 0xc3);
}
static int apostrophe(const char *text, size_t begin) {
    return (begin >= 1 && text[begin - 1] == '\'') ||
           (begin >= 3 && !memcmp(text + begin - 3, "\xe2\x80\x99", 3));
}
/* Einzelzimmer, Rechnungsnummer: a word only German has, at the start or end of a longer one. */
static int german_compound(const ttf_engine_t *e, const word_t *word) {
    int known[TTF_LATIN_COUNT];
    size_t k, j;
    if (word->letters < 9)
        return 0;
    for (k = GERMAN_PART; k + 2 < word->letters; ++k) {
        char start[WORD_BYTES];
        const char *part[2];
        size_t i;
        memcpy(start, word->bytes, word->letter[k]);
        start[word->letter[k]] = 0;
        part[0] = start;
        part[1] = word->bytes + word->letter[word->letters - k];
        for (i = 0; i < 2; ++i) {
            int others = 0;
            if (!row(e, "sentence_word", part[i], known) || !known[TTF_LATIN_DE])
                continue;
            for (j = 0; j < TTF_LATIN_COUNT; ++j)
                others |= j != TTF_LATIN_DE && known[j];
            if (!others)
                return 1;
        }
    }
    return 0;
}
/* The three-letter groups of a word with its edges (^ho hot ote tel el$), ten times the mean weight. */
static void word_spelling(const ttf_engine_t *e, const word_t *word, int spelling[TTF_LATIN_COUNT]) {
    int sum[TTF_LATIN_COUNT] = {0}, gram[TTF_LATIN_COUNT];
    char padded[WORD_BYTES + 3];
    size_t offset[WORD_BYTES + 3], i, j, n = word->letters + 2;
    if (word->letters < 3)
        return;
    padded[0] = '^';
    memcpy(padded + 1, word->bytes, word->length);
    padded[word->length + 1] = '$';
    offset[0] = 0;
    for (i = 0; i < word->letters; ++i)
        offset[i + 1] = word->letter[i] + 1;
    offset[n - 1] = word->length + 1;
    offset[n] = word->length + 2;
    for (i = 0; i + 2 < n; ++i) {
        char key[13];
        size_t bytes = offset[i + 3] - offset[i];
        memcpy(key, padded + offset[i], bytes);
        key[bytes] = 0;
        if (row(e, "sentence_gram", key, gram))
            for (j = 0; j < TTF_LATIN_COUNT; ++j)
                sum[j] += gram[j];
    }
    for (j = 0; j < TTF_LATIN_COUNT; ++j)
        spelling[j] += 10 * sum[j] / (int)(n - 2);
}
/* name: a capital inside a sentence. English titles and German nouns are written so; in the other
   languages it is mostly a name (Taigen Dan, Xavier Delclos), which says little about the sentence. */
static void word_evidence(const ttf_engine_t *e, const word_t *word, int name, int total[TTF_LATIN_COUNT]) {
    int score[TTF_LATIN_COUNT] = {0};
    int known[TTF_LATIN_COUNT], letter[TTF_LATIN_COUNT], best[TTF_LATIN_COUNT] = {0};
    const char *listed = row(e, "sentence_word", word->bytes, known);
    size_t i, j, k;
    for (i = 0; i < word->letters; ++i) {
        size_t from = word->letter[i], to = i + 1 < word->letters ? word->letter[i + 1] : word->length;
        char key[4] = {0};
        int repeated = 0;
        if (to - from < 2)
            continue;
        memcpy(key, word->bytes + from, to - from);
        for (k = 0; k < i && !repeated; ++k)
            repeated = !strncmp(word->bytes + word->letter[k], key, to - from);
        if (repeated || !row(e, "sentence_letter", key, letter))
            continue;
        for (j = 0; j < TTF_LATIN_COUNT; ++j)
            if (!listed || known[j])
                score[j] += letter[j];
    }
    for (j = 0; j < TTF_LATIN_COUNT; ++j)
        score[j] += known[j];
    if (!listed && word->letters >= 5) {
        for (k = 1; k <= ENDING_LETTERS && k < word->letters; ++k)
            if (row(e, "sentence_ending", word->bytes + word->letter[word->letters - k], known))
                for (j = 0; j < TTF_LATIN_COUNT; ++j)
                    if (known[j] > best[j])
                        best[j] = known[j];
        for (j = 0; j < TTF_LATIN_COUNT; ++j)
            score[j] += best[j];
        if (german_compound(e, word))
            score[TTF_LATIN_DE] += 3;
    }
    for (j = 0; j < TTF_LATIN_COUNT; ++j)
        total[j] += name && j != TTF_LATIN_EN && j != TTF_LATIN_VI
                        ? (j == TTF_LATIN_DE ? (score[j] * 3 + 3) / 4 : (score[j] + 1) / 2) : score[j];
}
/* Counts the words of the sentence: `words` the names and the ones some language knows, `own` the ones a language knows and
   English does not (he, has and a are Spanish too), names inside the sentence left out, and `english` the ones English knows and the language does not. */
static void count_word(const int before[TTF_LATIN_COUNT], const int after[TTF_LATIN_COUNT], int name, int known,
                       ttf_latin_evidence_t *evidence, size_t own[], size_t english[], size_t listed[],
                       size_t *foreign_names) {
    size_t j;
    /* German nouns are written with a capital, so one it knows is a word of its own and not a name; the other
       capitals (Pi, Leipzig) say nothing for or against it (2026-12-29) */
    if (name) {
        int german = after[TTF_LATIN_DE] > before[TTF_LATIN_DE] && after[TTF_LATIN_EN] == before[TTF_LATIN_EN];
        own[TTF_LATIN_DE] += (size_t)german;
        listed[TTF_LATIN_DE] += (size_t)(german && known);
        *foreign_names += (size_t)!german;
    }
    evidence->words += name || memcmp(before, after, TTF_LATIN_COUNT * sizeof(*before)) != 0;
    evidence->last = 0;
    for (j = 0; !name && j < TTF_LATIN_COUNT; ++j)
        evidence->last |= (unsigned)(after[j] > before[j]) << j;
    if (evidence->last && !evidence->first)
        evidence->first = evidence->last;
    for (j = 0; !name && j < TTF_LATIN_COUNT; ++j) {
        size_t k;
        for (k = 0; k < TTF_LATIN_COUNT; ++k)
            evidence->only[j][k] += after[j] > before[j] && after[k] == before[k];
    }
    for (j = 0; j < TTF_LATIN_COUNT; ++j) {
        own[j] += !name && after[j] > before[j] && after[TTF_LATIN_EN] == before[TTF_LATIN_EN];
        listed[j] += known && !name && after[j] > before[j] && after[TTF_LATIN_EN] == before[TTF_LATIN_EN];
        english[j] += after[TTF_LATIN_EN] > before[TTF_LATIN_EN] && after[j] == before[j];
    }
}
ttf_latin_t ttf_latin_language(const ttf_engine_t *e, const char *text, size_t length,
                               ttf_latin_evidence_t *evidence) {
    size_t own[TTF_LATIN_COUNT] = {0}, english[TTF_LATIN_COUNT] = {0}, listed[TTF_LATIN_COUNT] = {0};
    int score[TTF_LATIN_COUNT] = {0}, spelling[TTF_LATIN_COUNT] = {0}, mark[TTF_LATIN_COUNT];
    int accented = 0, seen = 0;
    size_t foreign_names = 0;
    size_t at, w, j, top = 0, letters = 0, capitals = 0;
    uint32_t cp;
    word_t word;
    for (at = 0; at < length && ttf_utf8_decode(text + at, length - at, &cp, &w) == 1; at += w)
        if (latin_letter(cp)) {
            ++letters;
            capitals += lower(cp) != cp;
            accented |= cp > 127;
        }
    memset(evidence, 0, sizeof(*evidence));
    if (!letters)
        return TTF_LATIN_UNKNOWN;
    for (at = 0; at < length && ttf_utf8_decode(text + at, length - at, &cp, &w) == 1;) {
        size_t end;
        if (cp >= '0' && cp <= '9' && at && text[at - 1] == ' ' && evidence->last)
            evidence->before_number = evidence->last;
        if (cp != ' ' && !latin_letter(cp))
            evidence->last = 0;
        if (!latin_letter(cp) || (cp == 'R' && at + 1 < length && text[at + 1] == '$')) {
            char key[MARK_BYTES + 1] = {0};
            size_t n = cp == 'R' ? 2 : w;
            if (n > 1 && n <= MARK_BYTES) {
                memcpy(key, text + at, n);
                if (row(e, "sentence_mark", key, mark))
                    for (j = 0; j < TTF_LATIN_COUNT; ++j) {
                        score[j] += mark[j];
                        own[j] += mark[j] > 0;
                        listed[j] += mark[j] > 0;
                    }
            }
            at += n;
            continue;
        }
        end = read_word(text, length, at, &word);
        /* 1,82 m, s/ glúten, n = 120: only l', d', qu' and the like are words of one consonant (2026-12-29) */
        if (word.letters == 1 && word.length == 1 && strchr("dlscnjmt", *word.bytes) && !apostrophe(text, at) &&
            !(end < length && (text[end] == '\'' || (end + 3 <= length && !memcmp(text + end, "\xe2\x80\x99", 3))))) {
            seen = 1;
            at = end;
            continue;
        }
        if (!word.too_long && !joined(text, length, at, end, word.letters) &&
            !(word.upper && word.letters > 1 && capitals * 2 <= letters))
            word_spelling(e, &word, spelling);
        if (!word.too_long && !joined(text, length, at, end, word.letters) &&
            !(word.upper && word.letters > 1 && capitals * 2 <= letters) &&
            /* a bare capital is an initial or a label, except at the start (A new…, O preço…) */
            !(word.letters == 1 && ((word.upper && (at || text[end < length ? end : 0] != ' ')) ||
                                    (end < length && text[end] == '.')))) {
            if (apostrophe(text, at) && (!strcmp(word.bytes, "s") || !strcmp(word.bytes, "t")))
                score[TTF_LATIN_EN] += 3;
            else {
                int before[TTF_LATIN_COUNT], title[TTF_LATIN_COUNT];
                memcpy(before, score, sizeof(before));
                /* Mme Durand, La Dra. Gómez: a title that English does not write speaks for its languages */
                if (word.capital && !word.upper && !row(e, "sentence_word", word.bytes, mark) &&
                    row(e, "sentence_title", word.bytes, title) && !title[TTF_LATIN_EN]) {
                    for (j = 0; j < TTF_LATIN_COUNT; ++j)
                        score[j] += title[j];
                    count_word(before, score, 0, 1, evidence, own, english, listed, &foreign_names);
                    seen = 1;
                    at = end;
                    continue;
                }
                /* Le Dr. Morel, L'On. Fontana: one that English writes too says nothing, not even that it is a name */
                if (word.capital && !word.upper && title_before_name(text, length, end, word.letters > 1 && !row(e, "sentence_word", word.bytes, mark)) &&
                    row(e, "sentence_title", word.bytes, title)) {
                    seen = 1;
                    at = end;
                    continue;
                }
                word_evidence(e, &word, word.capital && seen && capitals * 3 <= letters, score);
                count_word(before, score, word.capital && (seen || before_initial(text, length, end)),
                           word.length > word.letters || row(e, "sentence_word", word.bytes, mark), evidence, own, english, listed, &foreign_names);
            }
        }
        seen = 1;
        at = end;
    }
    for (j = 0; j < TTF_LATIN_COUNT; ++j) {
        evidence->weight[j] = score[j];
        spelling[j] += WORD_SCALE * score[j];
    }
    for (j = 1; j < TTF_LATIN_COUNT; ++j)
        if (spelling[j] > spelling[top])
            top = j;
    /* Kia EV9 GT: Vietnamese is not written without its accents. */
    if (score[top] < MINIMUM || (top == TTF_LATIN_VI && !accented))
        return TTF_LATIN_UNKNOWN;
    for (j = 0; j < TTF_LATIN_COUNT; ++j)
        if (j != top && spelling[j] == spelling[top])
            return TTF_LATIN_UNKNOWN;
    evidence->own = own[top];
    if (top == TTF_LATIN_DE)
        evidence->words -= foreign_names;
    evidence->english = english[top];
    evidence->listed = listed[top];
    return (ttf_latin_t)top;
}

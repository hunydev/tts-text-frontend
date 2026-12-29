/* German pack (de-DE, 2026-12-29): the grammar its shared parts ask for. The numerals are in numerals.c,
   the written forms with their case and compounds in forms.c; addresses, abbreviations and letters are
   read by src/european. The rules are in docs/european/de-reading.ko.md. */
#include "german.h"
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
static ttf_status_t cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *digits, size_t n, char form) {
    char out[400];
    return de_cardinal(e, digits, n, form, out, sizeof(out)) ? put(b, out) : TTF_ERESOURCE;
}
static ttf_status_t small(const ttf_engine_t *e, ttf_buffer_t *b, unsigned n, char form) {
    char digits[12];
    snprintf(digits, sizeof(digits), "%u", n);
    return cardinal(e, b, digits, strlen(digits), form);
}
/* m comes from the control {@ordinal}: der dritte */
static ttf_status_t ordinal(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char form) {
    char out[200];
    return de_ordinal(e, value, form == 'm' ? 'e' : form, out, sizeof(out)) ? put(b, out) : TTF_EINVAL;
}
/* zwei Drittel, ein halb */
static ttf_status_t fraction(const ttf_engine_t *e, ttf_buffer_t *b, unsigned over, unsigned under, char agreement,
                             int before_unit) {
    char out[200];
    (void)agreement;
    (void)before_unit;
    if (under < 2 || !over)
        return TTF_EINVAL;
    TRY(small(e, b, over, 'c'));
    if (under == 2)
        return put(b, over == 1 ? "halb" : "Halbe");
    return de_part(e, under, out, sizeof(out)) ? put(b, out) : TTF_EINVAL;
}
/* vierzehn Uhr siebenunddreißig, ein Uhr vierzig */
static ttf_status_t clock(const ttf_engine_t *e, ttf_buffer_t *b, unsigned hour, unsigned minute, int second, char style) {
    (void)style;
    TRY(small(e, b, hour, 'c'));
    TRY(put(b, "Uhr"));
    if (minute || second > 0)
        TRY(small(e, b, minute, EU_ALONE));
    if (second > 0) {
        TRY(put(b, "und"));
        TRY(small(e, b, (unsigned)second, 'f'));
        return put(b, second == 1 ? "Sekunde" : "Sekunden");
    }
    return TTF_OK;
}

static const ttf_european_t german = {
    DE, NULL, EU_GERMAN | EU_STRICT_SYLLABLES, "de", cardinal, ordinal, fraction, clock, 0, NULL, de_forms};

static int script_score(ttf_script_t script) {
    return script == TTF_SCRIPT_LATIN ? 1 : 0;
}
static int context_score(const ttf_pack_input_t *in) {
    return ttf_european_context(&german, in);
}
static size_t classify(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    return ttf_european_classify(&german, in, s);
}
static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface, size_t length,
                              ttf_buffer_t *b) {
    return ttf_european_verbalize(&german, e, s, surface, length, b);
}
const ttf_language_pack_t ttf_pack_de_DE = {sizeof(ttf_language_pack_t), TTF_ABI_VERSION, DE, NULL, script_score,
                                            context_score, classify, verbalize, NULL, NULL, NULL};

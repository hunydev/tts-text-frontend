/* Brazilian Portuguese pack (2026-12-29). What a written form is comes from src/european, the numerals from
   portuguese.c, the words from resources/languages/pt-BR. */
#include "portuguese.h"

#define TAG PT_BR
static ttf_status_t cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *digits, size_t n, char agreement) {
    return pt_cardinal(e, b, TAG, digits, n, agreement);
}
static ttf_status_t fraction(const ttf_engine_t *e, ttf_buffer_t *b, unsigned over, unsigned under, char agreement,
                             int use) {
    return pt_fraction(e, b, TAG, over, under, agreement, use);
}
static ttf_status_t clock(const ttf_engine_t *e, ttf_buffer_t *b, unsigned hour, unsigned minute, int second, char style) {
    return pt_clock(e, b, TAG, hour, minute, second, style);
}
static const ttf_european_t portuguese = {
    TAG, NULL,
    EU_CENTS_SAID | EU_FIRST_ORDINAL | EU_DECIMAL_AGREES | EU_HOUR_LETTER | EU_WEEKDAY_ORDINAL | EU_BRAZIL_NUMBERS |
        EU_STRICT_SYLLABLES | EU_MONTH_YEAR,
    "pt", cardinal, pt_ordinal, fraction, clock, 10, NULL, NULL};

static int script_score(ttf_script_t script) {
    return script == TTF_SCRIPT_LATIN ? 1 : 0;
}
static int context_score(const ttf_pack_input_t *in) {
    return ttf_european_context(&portuguese, in);
}
static size_t classify(const ttf_pack_input_t *in, ttf_semantic_t *s) {
    return ttf_european_classify(&portuguese, in, s);
}
static ttf_status_t verbalize(const ttf_engine_t *e, const ttf_semantic_t *s, const char *surface, size_t length,
                              ttf_buffer_t *b) {
    return ttf_european_verbalize(&portuguese, e, s, surface, length, b);
}
const ttf_language_pack_t ttf_pack_pt_BR = {sizeof(ttf_language_pack_t), TTF_ABI_VERSION, TAG, NULL, script_score,
                                            context_score, classify, verbalize, NULL, NULL, NULL};

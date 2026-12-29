/* Rows of the Spanish pack: the shared eu_* rows and the numeral words its grammar asks for. */
#include "../../src/european/european.h"
#include "../../src/resource/validation.h"
#include <stdio.h>

#define ES "es-ES"

static ttf_status_t record(const ttf_resource_record_t *r, int *handled, ttf_resource_diagnostic_t *d, void *userdata) {
    (void)userdata;
    return ttf_european_validate(ES, r, handled, d);
}
static ttf_status_t engine(const ttf_engine_t *e, ttf_resource_diagnostic_t *d, void *userdata) {
    static const char *const words[] = {"comma", "dot", "minus", "plus", "plus_minus", "percent", "permille", "hundred_percent",
        "and", "or", "or_o", "to", "of", "by", "per", "date_of", "money_and", "duration_and", "million", "millions", "thousand",
        "noon", "afternoon", "evening", "night", "small_hours", "morning", "squared", "cubed", "power", "root", "equals",
        "not_equal", "at_most", "at_least", "less", "greater", "about_equal", "times", "divided", "number", "hashtag",
        "version", "slash", "over", "sharp", "and_before"};
    static const unsigned numbers[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
        24, 25, 26, 27, 28, 29, 30, 40, 50, 60, 70, 80, 90, 100, 101, 200, 300, 400, 500, 600, 700, 800, 900};
    static const unsigned ordinals[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 30, 40, 50, 60,
        70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000};
    char key[12];
    size_t i;
    (void)userdata;
    if (!ttf_find_pack(e, ES))
        return TTF_OK;
    for (i = 0; i < sizeof(words) / sizeof(*words); ++i)
        if (!ttf_resource_get(e, "eu_word", ES, words[i], NULL))
            return ttf_validation_error(d, "a Spanish eu_word is missing");
    for (i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i) {
        snprintf(key, sizeof(key), "%u", numbers[i]);
        if (!ttf_resource_get(e, "eu_number", ES, key, NULL))
            return ttf_validation_error(d, "a Spanish numeral is missing");
    }
    for (i = 0; i < sizeof(ordinals) / sizeof(*ordinals); ++i) {
        snprintf(key, sizeof(key), "o%u", ordinals[i]);
        if (!ttf_resource_get(e, "eu_number", ES, key, NULL))
            return ttf_validation_error(d, "a Spanish ordinal is missing");
    }
    for (i = 1; i <= 12; ++i) {
        snprintf(key, sizeof(key), "%u", (unsigned)i);
        if (!ttf_resource_get(e, "eu_month", ES, key, NULL))
            return ttf_validation_error(d, "a Spanish month is missing");
    }
    return TTF_OK;
}
const ttf_resource_validator_t ttf_resource_validator_es_ES = {
    sizeof(ttf_resource_validator_t), TTF_RESOURCE_VALIDATOR_ABI_VERSION, ES, NULL, record, engine};

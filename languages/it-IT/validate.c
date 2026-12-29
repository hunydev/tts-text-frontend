/* Rows of the Italian pack: the shared eu_* rows and the numeral words its grammar asks for. */
#include "../../src/european/european.h"
#include "../../src/resource/validation.h"
#include <stdio.h>

#define IT "it-IT"

static ttf_status_t record(const ttf_resource_record_t *r, int *handled, ttf_resource_diagnostic_t *d, void *userdata) {
    (void)userdata;
    return ttf_european_validate(IT, r, handled, d);
}
static ttf_status_t engine(const ttf_engine_t *e, ttf_resource_diagnostic_t *d, void *userdata) {
    static const char *const words[] = {"comma", "dot", "minus", "plus", "plus_minus", "percent", "permille", "hundred_percent",
        "and", "or", "or_o", "to", "of", "of_v", "by", "per", "per_m", "per_v", "per_f", "money_and", "duration_and", "from",
        "from_day", "from_day_v", "to_day", "to_day_v", "from_hours", "from_hours_v", "to_many", "to_many_v", "score_to",
        "clock_to", "clock_to_one", "million", "millions", "thousand", "noon", "afternoon", "evening", "night", "small_hours",
        "morning", "squared", "cubed", "power", "root", "equals", "not_equal", "at_most", "at_least", "less", "greater",
        "about_equal", "times", "divided", "number", "hashtag", "version", "slash", "over", "sharp", "pi", "hundredths", "tenths", "thousandths",
        "round_clock"};
    static const unsigned numbers[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 30, 40, 50,
        60, 70, 80, 90, 100, 1000, 2000};
    static const unsigned ordinals[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    char key[12];
    size_t i;
    (void)userdata;
    if (!ttf_find_pack(e, IT))
        return TTF_OK;
    for (i = 0; i < sizeof(words) / sizeof(*words); ++i)
        if (!ttf_resource_get(e, "eu_word", IT, words[i], NULL))
            return ttf_validation_error(d, "a Italian eu_word is missing");
    for (i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i) {
        snprintf(key, sizeof(key), "%u", numbers[i]);
        if (!ttf_resource_get(e, "eu_number", IT, key, NULL))
            return ttf_validation_error(d, "a Italian numeral is missing");
    }
    for (i = 0; i < sizeof(ordinals) / sizeof(*ordinals); ++i) {
        snprintf(key, sizeof(key), "o%u", ordinals[i]);
        if (!ttf_resource_get(e, "eu_number", IT, key, NULL))
            return ttf_validation_error(d, "a Italian ordinal is missing");
    }
    for (i = 1; i <= 12; ++i) {
        snprintf(key, sizeof(key), "%u", (unsigned)i);
        if (!ttf_resource_get(e, "eu_month", IT, key, NULL))
            return ttf_validation_error(d, "a Italian month is missing");
    }
    return TTF_OK;
}
const ttf_resource_validator_t ttf_resource_validator_it_IT = {
    sizeof(ttf_resource_validator_t), TTF_RESOURCE_VALIDATOR_ABI_VERSION, IT, NULL, record, engine};

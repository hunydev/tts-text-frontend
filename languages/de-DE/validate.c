/* Rows of the German pack: the shared eu_* rows and the words its readers ask for. */
#include "german.h"
#include "../../src/resource/validation.h"
#include <stdio.h>

static ttf_status_t record(const ttf_resource_record_t *r, int *handled, ttf_resource_diagnostic_t *d, void *userdata) {
    (void)userdata;
    return ttf_european_validate(DE, r, handled, d);
}
static ttf_status_t engine(const ttf_engine_t *e, ttf_resource_diagnostic_t *d, void *userdata) {
    static const char *const words[] = {"comma", "dot", "minus", "plus", "plus_minus", "percent", "permille", "and", "to",
        "of", "per", "ratio", "squared", "cubed", "power", "root", "equals", "not_equal", "at_most", "at_least", "less",
        "greater", "about_equal", "about", "times", "divided", "number", "hashtag", "version", "slash", "sharp", "hyphen",
        "clock", "section", "sections", "page", "clause", "average"};
    char key[12];
    size_t i;
    (void)userdata;
    if (!ttf_find_pack(e, DE))
        return TTF_OK;
    for (i = 0; i < sizeof(words) / sizeof(*words); ++i)
        if (!ttf_resource_get(e, "eu_word", DE, words[i], NULL))
            return ttf_validation_error(d, "a German eu_word is missing");
    for (i = 0; i <= 29; ++i) {
        /* 0-20, 30-90, 100, 1000 */
        snprintf(key, sizeof(key), "%u", (unsigned)(i <= 20 ? i : i <= 27 ? (i - 18) * 10 : i == 28 ? 100 : 1000));
        if (!ttf_resource_get(e, "eu_number", DE, key, NULL))
            return ttf_validation_error(d, "a German numeral is missing");
    }
    for (i = 1; i <= 12; ++i) {
        snprintf(key, sizeof(key), "%u", (unsigned)i);
        if (!ttf_resource_get(e, "eu_month", DE, key, NULL))
            return ttf_validation_error(d, "a German month is missing");
    }
    return TTF_OK;
}
const ttf_resource_validator_t ttf_resource_validator_de_DE = {
    sizeof(ttf_resource_validator_t), TTF_RESOURCE_VALIDATOR_ABI_VERSION, DE, NULL, record, engine};

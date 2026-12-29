/* Rows of the Brazilian pack: the shared eu_* rows and the words its numerals ask for. */
#include "portuguese.h"
#include "../../src/resource/validation.h"

static ttf_status_t record(const ttf_resource_record_t *r, int *handled, ttf_resource_diagnostic_t *d, void *userdata) {
    (void)userdata;
    return ttf_european_validate(PT_BR, r, handled, d);
}
static ttf_status_t engine(const ttf_engine_t *e, ttf_resource_diagnostic_t *d, void *userdata) {
    (void)userdata;
    return pt_complete(e, PT_BR, d);
}
const ttf_resource_validator_t ttf_resource_validator_pt_BR = {
    sizeof(ttf_resource_validator_t), TTF_RESOURCE_VALIDATOR_ABI_VERSION, PT_BR, NULL, record, engine};

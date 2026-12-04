// One engine per browser worker. Only a change in reading options requires a new freeze.
#include "tts_text_frontend/ttf.h"
#include "tts_text_frontend/ttf_frontend_options.h"

static ttf_engine_t *engine;
static ttf_result_t result;

ttf_status_t web_open(const char *language, ttf_output_mode_t mode, ttf_input_format_t format,
                      ttf_unreadable_policy_t unreadable, ttf_hanja_mode_t hanja, ttf_kana_mode_t kana) {
    ttf_config_t config;
    ttf_frontend_options_t options;
    ttf_engine_destroy(engine);
    engine = NULL;
    ttf_config_init(&config);
    config.default_language = language;
    config.resource_root = "/resources";
    ttf_status_t status = ttf_engine_create(&config, &engine);
    if (status != TTF_OK)
        return status;
    ttf_frontend_options_init(&options);
    options.output_mode = mode;
    options.input_format = format;
    options.unreadable_policy = unreadable;
    options.hanja = hanja;
    options.kana = kana;
    return ttf_engine_set_frontend_options(engine, &options);
}

ttf_engine_t *web_engine(void) { return engine; }

ttf_status_t web_normalize(const char *input, size_t length) {
    return ttf_normalize(engine, input, length, &result);
}

const char *web_text(void) { return result.text; }
size_t web_length(void) { return result.length; }
void web_release(void) { ttf_result_free(&result); }

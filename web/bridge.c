// One engine per browser worker. Only a change in reading options requires a new freeze.
#include "tts_text_frontend/ttf.h"
#include "tts_text_frontend/ttf_frontend_options.h"
#include "../src/protected/protected.h"
#include <emscripten.h>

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

// Return byte ranges from the same tokenizer that normalizes the document.
// The editor decodes only these ranges, including native code/path protection.
EM_JS(void, send_region, (int kind, int grouped, size_t begin, size_t end, size_t source_begin,
                           size_t source_end, size_t payload_begin, size_t payload_end), {
    Module["readingRanges"].push([kind, grouped, begin, end, source_begin, source_end,
                                  payload_begin, payload_end]);
})

ttf_status_t web_scan(const char *input, size_t length, int annotated) {
    if (!engine)
        return TTF_ESTATE;
    ttf_engine_t view = *engine;
    view.frontend_options.input_format = annotated ? TTF_INPUT_ANNOTATED : TTF_INPUT_PLAIN;
    view.strict_controls = 0;
    ttf_token_t *tokens = NULL;
    ttf_protected_region_t *regions = NULL;
    size_t count = 0, region_count = 0;
    ttf_status_t status = ttf_tokenize_protected(&view, input, length, 1, &tokens, &count,
                                                 &regions, &region_count);
    if (status == TTF_OK) {
        for (size_t i = 0; i < region_count; ++i) {
            const ttf_control_match_t *c = &regions[i].match.control;
            send_region(c->kind, c->grouped, regions[i].begin, regions[i].match.end, c->base_begin,
                        c->base_end, c->payload_begin, c->payload_end);
        }
    }
    free(tokens);
    free(regions);
    return status;
}

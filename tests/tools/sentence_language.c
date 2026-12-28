/* sentence_language RESOURCES REQUEST_LANGUAGE < lines: the language decided for each sentence of each
   line, comma separated (und when nothing is decided). A diagnostic for the evaluation scripts. */
#include "../../src/core/internal.h"
#include "../../src/protected/protected.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void emit(const char *tag, void *context) {
    int *count = (int *)context;
    printf("%s%s", (*count)++ ? "," : "", tag);
}
int main(int argc, char **argv) {
    static char line[1u << 16];
    ttf_config_t config;
    ttf_engine_t *engine = NULL;
    ttf_status_t st;
    if (argc != 3)
        return 2;
    ttf_config_init(&config);
    config.resource_root = argv[1];
    config.default_language = argv[2];
    if ((st = ttf_engine_create(&config, &engine)) != TTF_OK || (st = ttf_engine_freeze(engine)) != TTF_OK) {
        fprintf(stderr, "engine: %s\n", ttf_status_string(st));
        return 1;
    }
    while (fgets(line, sizeof(line), stdin)) {
        size_t n = strcspn(line, "\r\n"), count = 0, region_count = 0;
        ttf_token_t *tokens = NULL;
        ttf_protected_region_t *regions = NULL;
        int emitted = 0;
        line[n] = 0;
        if (ttf_tokenize_protected(engine, line, n, 1, &tokens, &count, &regions, &region_count) == TTF_OK) {
            ttf_pack_input_t in = {line, n, tokens, count, 0, engine};
            ttf_sentence_languages(&in, emit, &emitted);
        }
        puts(emitted ? "" : "und");
        free(tokens);
        free(regions);
    }
    ttf_engine_destroy(engine);
    return 0;
}

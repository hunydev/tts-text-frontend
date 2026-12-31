#ifndef TTF_LATIN_LANGUAGE_H
#define TTF_LATIN_LANGUAGE_H
#include "../core/internal.h"

/* The languages a Latin sentence is told apart between. The names are the two-letter keys of the
   sentence_word, sentence_title, sentence_ending, sentence_letter and sentence_mark
   resources. */
typedef enum {
    TTF_LATIN_EN, TTF_LATIN_ES, TTF_LATIN_PT, TTF_LATIN_IT, TTF_LATIN_FR, TTF_LATIN_DE, TTF_LATIN_VI,
    TTF_LATIN_COUNT, TTF_LATIN_UNKNOWN = TTF_LATIN_COUNT
} ttf_latin_t;

/* How much of the text speaks for the decision: its names and known words, the ones the language knows and English
   does not (names inside the sentence left out) and the ones English knows and the language does not; of its own
   words, `listed` are rows of sentence_word or carry an accent, not only a likely ending. */
typedef struct {
    size_t words, own, english, listed;
    /* only[a][b]: words written small (or at the start) that a knows and b does not; the capitals of titles and
       names (The Steve Allen Show) are left out */
    size_t only[TTF_LATIN_COUNT][TTF_LATIN_COUNT];
    /* the languages (a bit each) that know the first such word, and the last one straight before a number */
    unsigned first, last, before_number;
    int weight[TTF_LATIN_COUNT]; /* what its words, endings, letters and signs add for each language */
} ttf_latin_evidence_t;

/* The language of a text written in Latin letters, from its words, word endings and letters; UNKNOWN
   when no language has enough evidence or two have the same. */
ttf_latin_t ttf_latin_language(const ttf_engine_t *e, const char *text, size_t length,
                               ttf_latin_evidence_t *evidence);
const char *ttf_latin_name(ttf_latin_t language);
/* The word at `at`, lower case and composed, empty when it does not fit; returns the byte after it. */
size_t ttf_latin_word(const char *text, size_t length, size_t at, char *out, size_t cap);
/* Checks a value such as `es4,pt4`. */
int ttf_latin_weights_valid(const char *value);
#endif

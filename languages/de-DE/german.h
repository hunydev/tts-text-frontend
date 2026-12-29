#ifndef TTF_GERMAN_H
#define TTF_GERMAN_H
#include "../../src/european/european.h"

#define DE "de-DE"

/* How a number that is 1, or ends in it, is said:
     s eins (alone)      m ein (Tag, Jahr: first case)   f eine Woche       a einen Tag (fourth case)
     d einem Tag         g einer Woche (third case)      e eines Tages      c ein inside a word (einundzwanzigjährig)
   and y a year: neunzehnhundertneunundachtzig.
   The endings of an ordinal: e dritte, n dritten, r dritter, s drittes, t drittem, b dritt (inside a word);
   a capital letter makes it a noun: E Dritte, N Dritten, R Dritter. */
size_t de_cardinal(const ttf_engine_t *e, const char *digits, size_t n, char form, char *out, size_t cap);
size_t de_ordinal(const ttf_engine_t *e, unsigned value, char form, char *out, size_t cap);
/* The parts of a whole: 3 Drittel, 4 Viertel, 20 Zwanzigstel, 100 Hundertstel. */
size_t de_part(const ttf_engine_t *e, unsigned under, char *out, size_t cap);
size_t de_forms(const ttf_european_t *l, const ttf_pack_input_t *in, char *program, size_t cap, const char **mode);
#endif

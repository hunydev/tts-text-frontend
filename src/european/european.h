#ifndef TTF_EUROPEAN_H
#define TTF_EUROPEAN_H
#include "../core/internal.h"

/* What the European packs written in Latin letters share (es-ES first, 2026-12-28; pt, it and fr follow):
   the comma is the decimal mark and a dot or a space groups thousands; day before month; a symbol after
   the number. scan.c reads the written forms, forms.c decides what a form is and writes a short program
   of readings, say.c speaks the program. A language brings the words as resources (eu_* rows under its
   tag) and the grammar of its numerals as the functions below.

   A program is a list of items, one letter and its data, separated by bars:
     n21f  cardinal, with its agreement      x1,75m  decimal with a comma, x3.75m with a dot
     o3M   ordinal, with its agreement       d0417   digits one by one
     wkey  word of eu_word                   ukm.2   unit, .1 one or .2 many; cEUR.2 a currency
     ldni  letters by name                   ttext   text as it is
     k13:15:00f  clock time and its style    q3/4m   fraction
     m3    month                             .       the sentence's own stop (an abbreviation ended it)
     p3555 digits of a telephone number      (six may have a word of its own there: eu_word phone6)
     <, >  a space before or after the whole reading */

/* Agreement of a number with its noun: standing alone, before a masculine or a feminine noun. */
#define EU_ALONE 's'
#define EU_MASCULINE 'm'
#define EU_FEMININE 'f'
/* The number of a page, a year or a decade (page quatre-vingt); only with EU_ELIDES. */
#define EU_RANK 'r'

/* What a language does and its relatives do not. */
enum {
    EU_CENTS_SAID = 1,       /* sete reais e cinquenta centavos; Spanish leaves the hundredths out */
    EU_FIRST_ORDINAL = 2,    /* primeiro de maio */
    EU_DECIMAL_AGREES = 4,   /* duas vírgula cinco toneladas */
    EU_HOUR_LETTER = 8,      /* 8h30, 14h-16h are the usual written form of the time */
    EU_WEEKDAY_ORDINAL = 16, /* 2ª-feira, 2ª a 6ª */
    EU_BRAZIL_NUMBERS = 32,  /* (11) 3555-0142, 0800, CEP 01310-100, CPF */
    EU_PORTUGAL_NUMBERS = 64, /* 210 555 014, 4050-313, 45-TX-08 */
    EU_STRICT_SYLLABLES = 128, /* IBGE is no word: bg does not join two syllables */
    EU_MONTH_YEAR = 256,     /* 05/2028 maio de 2028 */
    EU_SOUND_ARTICLES = 512, /* un, uno, una, un' before the noun of 1; al, all', alla before a unit */
    EU_BARE_DATES = 1024,    /* 1 maggio: day, month and year without a word between them */
    EU_FROM_TO = 2048,       /* 10-15 giorni da dieci a quindici, 9:00-12:30 dalle nove alle dodici e trenta */
    EU_ITALY_NUMBERS = 4096, /* 06 5550 1287, 347 555 0192, 800 555 340 */
    EU_ORDINAL_SIGN = 8192,  /* 3° piano: the degree sign is first an ordinal; monarchs always take one */
    EU_BELOW_TWO = 16384,    /* 1,5 kilomètre, 0 degré: the plural starts at two */
    EU_ELIDES = 32768,       /* deux millions d'euros, une demi-heure; page quatre-vingt without its s */
    EU_FRANCE_NUMBERS = 65536, /* 01 99 00 45 17, 3919, 06400, 5€50, 21 h 08, 7j/7: numbers in pairs */
    EU_GERMAN = 131072,      /* numbers, dates, units and Roman numerals are read by the pack (forms); decimals by digits */
    EU_LATER = EU_SOUND_ARTICLES | EU_ELIDES /* what Italian and the packs after it do in one way */
};
typedef struct ttf_european ttf_european_t;
struct ttf_european {
    const char *tag;    /* es-ES */
    const char *base;   /* the tag whose rows it takes when it has none of its own (pt-PT: pt-BR), or NULL */
    unsigned options;   /* EU_* above */
    const char *prefix; /* es: rules es.*, units @es-* */
    ttf_status_t (*cardinal)(const ttf_engine_t *e, ttf_buffer_t *b, const char *digits, size_t n, char agreement);
    /* agreement: m, f, M (before a masculine noun: primer), p (masculine plural), q (feminine plural),
       n and N the second of two (2nd second, 2de seconde) */
    ttf_status_t (*ordinal)(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char agreement);
    /* before_unit: 1 before a unit or noun (medio kilo), 2 before the word for parts (tres quintas partes),
       3 a share of something (metade da herança), 0 on its own */
    ttf_status_t (*fraction)(const ttf_engine_t *e, ttf_buffer_t *b, unsigned over, unsigned under, char agreement,
                             int before_unit);
    /* style: h (with the word for hours when nothing else follows), l (hours and minutes both named:
       uma hora e quarenta minutos), - (plain) */
    ttf_status_t (*clock)(const ttf_engine_t *e, ttf_buffer_t *b, unsigned hour, unsigned minute, int second,
                          char style);
    /* n.º 1 after a masculine noun form: how an ordinal of a monarch, chapter or event is said */
    unsigned roman_ordinal_most; /* up to here an ordinal (Felipe VI sexto), above a cardinal (Alfonso XIII) */
    int (*joins_changed)(const char *next); /* the word for and takes its other form before this word (e Hijos) */
    /* The pack's own readers, asked first (German: case, compounds, the stop of an ordinal). Writes a program
       and the reader's name; returns the end of the form, or 0. */
    size_t (*forms)(const ttf_european_t *l, const ttf_pack_input_t *in, char *program, size_t cap, const char **mode);
};

size_t ttf_european_classify(const ttf_european_t *l, const ttf_pack_input_t *in, ttf_semantic_t *s);
ttf_status_t ttf_european_verbalize(const ttf_european_t *l, const ttf_engine_t *e, const ttf_semantic_t *s,
                                    const char *surface, size_t length, ttf_buffer_t *b);
int ttf_european_context(const ttf_european_t *l, const ttf_pack_input_t *in);
ttf_status_t ttf_european_validate(const char *tag, const ttf_resource_record_t *r, int *handled,
                                   ttf_resource_diagnostic_t *d);

/* ---- scan.c ---- */
const char *eu_res(const ttf_european_t *l, const ttf_engine_t *e, const char *kind, const char *key);
int eu_digit(char c);
int eu_alpha(char c);
/* Byte width of a letter at p (accents too, not ª º), or 0. */
size_t eu_letter(const char *t, size_t n, size_t p);
int eu_letter_before(const char *t, size_t p);
int eu_upper(const char *t, size_t n, size_t p);
/* Byte width of one space: ASCII, no-break or narrow. */
size_t eu_space(const char *t, size_t n, size_t p);
/* The lower-case word at p; returns its end (p when there is none). */
size_t eu_word(const char *t, size_t n, size_t p, char *out, size_t cap);
/* The lower-case word that ends at p (one space skipped); returns its begin (p when there is none). */
size_t eu_word_before(const char *t, size_t p, char *out, size_t cap);
/* The text before p ends with one of the |-separated phrases, as words, case folded. */
int eu_before(const char *t, size_t p, const char *phrases);
int eu_cue_before(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t p, const char *cue);
int eu_cue_word(const ttf_european_t *l, const ttf_engine_t *e, const char *word, const char *cue);
/* One of the cue's phrases stands anywhere in the text. */
int eu_cue_near(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, const char *cue);

typedef struct {
    char whole[32], part[20]; /* digits */
    size_t end;
    char mark;                /* , or . before part, 0 without one */
    int grouped, zero_led;
} eu_number_t;
/* 1.347  16 000  2458  7,25  8'5  1,250.00: the number at p. */
int eu_number(const char *t, size_t n, size_t p, eu_number_t *out);
/* eu_number, and 16,943 habitantes, $29,521, 50,000 copie: one comma that groups thousands the English way */
int eu_count(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, size_t p, eu_number_t *out);
/* 12,5k, 2,3M, 10k Follower: the end behind a k or M that counts, or 0 (10k alone may be a race). */
size_t eu_short_scale(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, const eu_number_t *a);
/* The width of a tilde between two numbers (3~5, 3 ～ 5): it stands for a dash there. */
size_t eu_tilde(const char *t, size_t n, size_t p);
/* ¥1,000 $1,000: behind a currency sign the comma may group thousands, as English writes it. */
void eu_money_commas(const ttf_european_t *l, const ttf_engine_t *e, const char *code, eu_number_t *a);
unsigned eu_value(const char *digits, size_t n);
unsigned eu_roman(const char *t, size_t n, size_t p, size_t *end);
int eu_date_ok(unsigned day, unsigned month);
/* With EU_SOUND_ARTICLES the form of 1 before a word: m un limone, z uno studente, f una firma, v un'ora. */
char eu_one_form(const ttf_european_t *l, char gender, const char *word);
/* The gender of the noun a number counts: m, f, or s when no noun follows. */
char eu_agreement(const ttf_european_t *l, const ttf_engine_t *e, const char *t, size_t n, size_t p);
char eu_gender(const ttf_european_t *l, const ttf_engine_t *e, const char *word);
/* de becomes d' before this word (euros, heures; not huit, haricots: the cue aspirated). */
int eu_elides(const ttf_european_t *l, const ttf_engine_t *e, const char *word);
#endif

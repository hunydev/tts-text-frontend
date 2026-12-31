/* What a written form with a number is in German (2026-12-29). The stop after a number makes an ordinal
   (im 3. Stock), whose ending follows the article before it and the noun behind it; 1 follows the case
   (kostet einen Euro, in einem Werktag); numbers join words (zehnprozentig, dreimal). Each reader writes a
   program (european.h) for the text at p and returns its end, or 0. */
#include "german.h"
#include "../../src/semantic/meridiem.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const ttf_european_t *l;
    const ttf_engine_t *e;
    const char *t;
    size_t n, p;
    char *g;
    size_t used, cap;
    int bad;
} de_t;
typedef struct {
    char one[40], many[48], gender;
} noun_t;
enum { WORD = 48 };

/* ---- small tools ---- */

static void add(de_t *r, const char *format, ...) {
    va_list args;
    int w;
    va_start(args, format);
    w = vsnprintf(r->g + r->used, r->cap - r->used, format, args);
    va_end(args);
    if (w < 0 || (size_t)w + 2 >= r->cap - r->used) {
        r->bad = 1;
        return;
    }
    r->used += (size_t)w;
    r->g[r->used++] = '|';
    r->g[r->used] = 0;
}
static void reset(de_t *r, size_t used) {
    r->used = used;
    r->g[used] = 0;
}
static int is_digit(const de_t *r, size_t q) {
    return q < r->n && eu_digit(r->t[q]);
}
static int is_word(const de_t *r, size_t q) {
    return eu_letter(r->t, r->n, q) != 0;
}
static size_t run(const de_t *r, size_t q) {
    size_t z = q;
    while (is_digit(r, z))
        ++z;
    return z - q;
}
static size_t skip(const de_t *r, size_t q) {
    return q + eu_space(r->t, r->n, q);
}
static int starts(const de_t *r, size_t q, const char *s) {
    size_t w = strlen(s);
    return q + w <= r->n && !memcmp(r->t + q, s, w);
}
static size_t dash(const de_t *r, size_t q) {
    return starts(r, q, "-") ? 1
           : starts(r, q, "\xe2\x80\x93") || starts(r, q, "\xe2\x80\x94") || starts(r, q, "\xe2\x88\x92") || starts(r, q, "\xe2\x80\x91")
               ? 3
               : 0;
}
/* What joins the two ends of a range: a dash, or a tilde between numbers. */
static size_t span(const de_t *r, size_t q) {
    size_t w = dash(r, q);
    return w ? w : eu_tilde(r->t, r->n, q);
}
static unsigned value(const de_t *r, size_t q, size_t w) {
    return eu_value(r->t + q, w);
}
/* One of the words of a list written " a b c ". */
static int in(const char *w, const char *list) {
    char key[WORD + 2];
    if (!*w || strlen(w) >= WORD)
        return 0;
    snprintf(key, sizeof(key), " %s ", w);
    return strstr(list, key) != NULL;
}
static int cue(const de_t *r, const char *w, const char *name) {
    return eu_cue_word(r->l, r->e, w, name);
}
static int cued(const de_t *r, size_t p, const char *name) {
    return eu_cue_before(r->l, r->e, r->t, p, name);
}
/* The text ends here, or only closing marks and a new line follow. */
static int stops(const de_t *r, size_t q) {
    while (q < r->n && strchr(")\"'", r->t[q]))
        ++q;
    if (starts(r, q, "\xe2\x80\x9c") || starts(r, q, "\xc2\xab"))
        return stops(r, q + (r->t[q] == (char)0xe2 ? 3 : 2));
    while (q < r->n && r->t[q] == ' ')
        ++q;
    return q >= r->n || r->t[q] == '\n';
}
/* The word before p, over one space and an opening mark; its begin, or p. */
static size_t before(const de_t *r, size_t p, char *w) {
    size_t q = p, b;
    *w = 0;
    while (q && (strchr(" (\"", r->t[q - 1]) || (q >= 2 && eu_space(r->t, r->n, q - 2) == 2) || (q >= 3 && eu_space(r->t, r->n, q - 3) == 3)))
        q -= strchr(" (\"", r->t[q - 1]) ? 1 : q >= 2 && eu_space(r->t, r->n, q - 2) == 2 ? 2 : 3;
    if (q >= 3 && !memcmp(r->t + q - 3, "\xe2\x80\x9e", 3))
        q -= 3;
    b = eu_word_before(r->t, q, w, WORD);
    if (b == q) {
        *w = 0;
        return p;
    }
    return b;
}
/* The start of a clause stands before p: the text begins, or a stop, a colon or a line. */
static int clause_start(const de_t *r, size_t p) {
    while (p && strchr(" \"(", r->t[p - 1]))
        --p;
    return !p || strchr(".!?:\n;|", r->t[p - 1]) != NULL;
}
static int upper(const de_t *r, size_t q) {
    return eu_upper(r->t, r->n, q);
}
static size_t key_at(const de_t *r, const char *kind, size_t q, size_t most, char *key, size_t cap) {
    size_t w, limit = q < r->n ? (r->n - q < most ? r->n - q : most) : 0;
    for (w = limit; w; --w) {
        if (w + 1 >= cap || (q + w < r->n && ((unsigned char)r->t[q + w] & 0xc0) == 0x80))
            continue;
        if ((is_word(r, q + w) || is_digit(r, q + w)) && (eu_letter_before(r->t, q + w) || eu_digit(r->t[q + w - 1])))
            continue;
        memcpy(key, r->t + q, w);
        key[w] = 0;
        if (eu_res(r->l, r->e, kind, key))
            return w;
    }
    return 0;
}
static int noun_row(const de_t *r, const char *kind, const char *key, int minor, noun_t *out) {
    const char *v = eu_res(r->l, r->e, kind, key), *a, *b;
    for (; v && minor > 0; --minor)
        if ((v = strchr(v, '/')) != NULL && (v = strchr(v + 1, '/')) != NULL && (v = strchr(v + 1, '/')) != NULL)
            ++v;
    if (!v || !(a = strchr(v, '/')) || !(b = strchr(a + 1, '/')))
        return 0;
    snprintf(out->one, sizeof(out->one), "%.*s", (int)(a - v), v);
    snprintf(out->many, sizeof(out->many), "%.*s", (int)(b - a - 1), a + 1);
    out->gender = b[1];
    return 1;
}
static void text_number(const de_t *r, const char *digits, size_t n, char form, char *out, size_t cap) {
    if (!de_cardinal(r->e, digits, n, form, out, cap))
        *out = 0;
}

/* ---- gender ---- */

/* The gender of a singular noun; compounds follow their last part (Bühnenjubiläum: Jubiläum). */
static char singular_gender(const de_t *r, const char *w) {
    const char *v = eu_res(r->l, r->e, "eu_gender", w), *p;
    if (v)
        return *v == '-' ? 0 : *v;
    for (p = w; *p; ++p)
        if (p > w && ((unsigned char)*p & 0xc0) != 0x80 && strlen(p) >= 3 && (v = eu_res(r->l, r->e, "eu_gender", p)) != NULL &&
            (strlen(p) > 3 || p - w > 2) && *v != '-')
            return *v;
    return 0;
}
static char gender_ending(const de_t *r, const char *w) {
    const char *v, *p;
    for (p = w; *p; ++p)
        if (p > w && ((unsigned char)*p & 0xc0) != 0x80 && strlen(p) <= 8 && (v = eu_res(r->l, r->e, "eu_gender_ending", p)) != NULL)
            return *v;
    return 0;
}
/* Plätze, Klassen, Häuser, Autos: a plural whose singular is known. */
static int known_plural(const de_t *r, const char *w) {
    static const char *const ends[] = {"nen", "en", "er", "n", "e", "s", ""};
    size_t i, n = strlen(w), k;
    for (i = 0; i < sizeof(ends) / sizeof(*ends); ++i) {
        char stem[WORD];
        size_t m = strlen(ends[i]);
        if (n < m + 3 || strcmp(w + n - m, ends[i]))
            continue;
        memcpy(stem, w, n - m);
        stem[n - m] = 0;
        if (m && singular_gender(r, stem))
            return 1;
        /* the last umlaut taken back: Pl(ä)tz, H(äu)s */
        for (k = n - m; k >= 2; --k)
            if ((unsigned char)stem[k - 2] == 0xc3 && strchr("\xa4\xb6\xbc", stem[k - 1])) {
                char plain[WORD];
                snprintf(plain, sizeof(plain), "%.*s%c%s", (int)(k - 2), stem, stem[k - 1] == '\xa4' ? 'a' : stem[k - 1] == '\xb6' ? 'o' : 'u', stem + k);
                if (singular_gender(r, plain))
                    return 1;
                break;
            }
    }
    return 0;
}
/* m, f, n, p (a plural), or 0. */
static char noun_gender(const de_t *r, const char *w) {
    char g = singular_gender(r, w);
    if (g)
        return g;
    if (known_plural(r, w))
        return 'p';
    g = gender_ending(r, w);
    return g == '-' ? 0 : g;
}
/* The noun behind q: lower-case words before it are its adjectives. Returns its gender and its place. */
static char noun_after(const de_t *r, size_t q, size_t *at, char *w, char *adjective) {
    int k;
    if (adjective)
        *adjective = 0;
    *w = 0;
    for (k = 0; k < 3; ++k) {
        size_t s = skip(r, q), end;
        if (s == q || (end = eu_word(r->t, r->n, s, w, WORD)) == s || !*w)
            break;
        if (upper(r, s)) {
            *at = s;
            /* Drachen-Fest, Champions-League-Titel: the last part */
            while (end + 1 < r->n && r->t[end] == '-' && is_word(r, end + 1))
                end = eu_word(r->t, r->n, end + 1, w, WORD);
            return noun_gender(r, w);
        }
        if (cue(r, w, "no_noun"))
            break;
        if (adjective && strlen(w) > 3)
            snprintf(adjective, 4, "%s", w + strlen(w) - 2);
        q = end;
    }
    *at = 0;
    *w = 0;
    return 0;
}

/* ---- case ---- */

#define DATIVE " in an auf vor nach mit von bei aus seit zu ab binnen unter neben zwischen hinter au\xc3\x9f" "er innerhalb gegen\xc3\xbc" "ber "
#define DATIVE_ONE " in an vor nach mit von bei aus seit zu ab binnen unter au\xc3\x9f" "er "
#define ACCUSATIVE " f\xc3\xbcr um durch gegen ohne pro je bis \xc3\xbc" "ber auf "
#define COPULA " ist sind war waren liegt liegen bleibt bleiben blieb fehlt fehlen fehlte wird werden wurde wurden kommt kommen reicht gen\xc3\xbcgt geh\xc3\xb6rt entspricht entsprechen liegt steht folgt sei w\xc3\xa4re lag lagen stand standen stehen kam kamen sitzt sa\xc3\x9f h\xc3\xa4ngt hing existiert existierte erschien erscheint wartet wartete f\xc3\xa4hrt fuhr gen\xc3\xbcgte geschah passiert passierte starb lebt lebte wohnt wohnte bleibe verbleibt verblieb beginnt begann endet "
#define ADVERB " nur noch etwa rund ca circa zirka knapp fast genau gut mindestens h\xc3\xb6" "chstens maximal ungef\xc3\xa4hr bereits schon gerade jeweils sogar exakt insgesamt "

/* Goes back over what stands between an ordinal and its article: 3. und | 4., vom 3. Mai bis | 5. Juni,
   01.07.2023 bis | 30.06.2026. Returns the start of the first number, or p. */
static size_t first_of_pair(const de_t *r, size_t p) {
    char w[WORD];
    size_t q = p, b, turn;
    for (turn = 0; turn < 3; ++turn) {
        size_t s = q, start;
        while (s && r->t[s - 1] == ' ')
            --s;
        if (s && strchr(",/-", r->t[s - 1]))
            --s;
        else if (s >= 3 && dash(r, s - 3) == 3)
            s -= 3;
        else {
            b = before(r, q, w);
            if (b == q || !in(w, " und oder bis bzw sowie "))
                return q;
            s = b;
        }
        while (s && r->t[s - 1] == ' ')
            --s;
        start = s;
        /* the month and the year of the first date */
        for (b = s; b && eu_digit(r->t[b - 1]); --b)
            ;
        if (s - b == 4 && b && r->t[b - 1] == ' ')
            s = b - 1;
        b = eu_word_before(r->t, s, w, WORD);
        if (b < s && upper(r, b) && b && r->t[b - 1] == ' ')
            s = b - 1;
        for (b = s; b && (eu_digit(r->t[b - 1]) || r->t[b - 1] == '.'); --b)
            ;
        if (b == s || !eu_digit(r->t[b]) || !memchr(r->t + b, '.', s - b))
            return start == q ? q : q;
        q = b;
    }
    return q;
}
/* The article (or what stands in its place) before p, and what stands before that. */
typedef struct {
    char w[WORD], earlier[WORD];
    size_t at;
    int capital; /* the word is a noun or a name */
} left_t;
static void look_left(const de_t *r, size_t p, left_t *a) {
    size_t q = first_of_pair(r, p);
    a->at = before(r, q, a->w);
    /* der ganze 4. Akt, im letzten III. Band: the article stands before the adjective */
    if (in(a->w, " ganze ganzen ganzer ganzes gesamte gesamten gesamter gesamtes letzte letzten letzter letztes neue neuen neuer neues folgende folgenden folgendes kommende kommenden vergangene vergangenen aktuelle aktuellen heutige heutigen legend\xc3\xa4re legend\xc3\xa4ren ber\xc3\xbchmte ber\xc3\xbchmten sogenannte sogenannten entscheidende entscheidenden abschlie\xc3\x9f" "ende abschlie\xc3\x9f" "enden ")) {
        char article[WORD];
        size_t b = before(r, a->at, article);
        if (b < a->at && in(article, " der die das den dem des am im zum vom beim zur ein eine einen einem einer eines ")) {
            a->at = b;
            snprintf(a->w, sizeof(a->w), "%s", article);
        }
    }
    a->capital = *a->w && upper(r, a->at) && !clause_start(r, a->at);
    *a->earlier = 0;
    if (*a->w)
        (void)before(r, a->at, a->earlier);
}
/* Whether the text before q ends with the mark of a birth or a death: ( * | 1972, † | 3. Mai. */
static int life_mark(const de_t *r, size_t q) {
    if (q >= 3 && !memcmp(r->t + q - 3, "\xe2\x80\xa0", 3))
        return 1;
    if (!q || r->t[q - 1] != '*')
        return 0;
    for (--q; q && r->t[q - 1] == ' '; --q)
        ;
    /* a long sentence is cut before its last number: … (eigentlich Karl Huber; | * 9. November 1958) */
    if (!q && r->e->unit_prefix) {
        size_t k = r->e->unit_prefix_length;
        while (k && r->e->unit_prefix[k - 1] == ' ')
            --k;
        return k && strchr("(,;", r->e->unit_prefix[k - 1]) != NULL;
    }
    /* not 5 * 3, not a footnote's word* */
    return q && (strchr("(,;[/", r->t[q - 1]) || eu_before(r->t, q, "und|sowie"));
}
/* The ending of an ordinal: gender of the noun behind (m, f, n, p or 0); date: the noun is Tag. */
static char ending(const de_t *r, size_t p, char g, int date) {
    left_t a;
    const char *w = a.w;
    size_t n;
    look_left(r, p, &a);
    n = strlen(w);
    if (date) {
        size_t q = p;
        g = 'm';
        /* (* 1. Januar 1995; † 3. Mai 2010): geboren am ersten */
        while (q && r->t[q - 1] == ' ')
            --q;
        if (life_mark(r, q))
            return 'n';
        /* a long sentence is cut before its last number: … (* 1782; † | 18. Oktober 1864) */
        if (!q && r->e->unit_prefix) {
            size_t k = r->e->unit_prefix_length;
            while (k && r->e->unit_prefix[k - 1] == ' ')
                --k;
            if ((k >= 3 && !memcmp(r->e->unit_prefix + k - 3, "\xe2\x80\xa0", 3)) || (k >= 2 && !memcmp(r->e->unit_prefix + k - 2, "(*", 2)))
                return 'n';
        }
    }
    if (!n)
        goto alone;
    if (in(w, " am im zum vom beim zur unterm \xc3\xbc" "berm hinterm vorm den dem des einem einen einer eines keinem keinen keiner keines diesem jedem jeden jenem jenen diesen allen beiden alle beide "))
        return 'n';
    if (in(w, " das ins ans aufs f\xc3\xbcrs durchs ums dieses jedes jenes welches "))
        return 'e';
    if (in(w, " der dieser jeder jener welcher aller ")) {
        if (g == 'm')
            return 'e';
        if (g)
            return 'n';
        return in(a.earlier, DATIVE " w\xc3\xa4hrend wegen trotz au\xc3\x9f" "erhalb ") ? 'n' : 'e';
    }
    if (in(w, " die diese jene welche "))
        return g == 'f' || !g ? 'e' : 'n';
    if (in(w, " eine jede "))
        return 'e';
    if (in(w, " ein kein mein dein sein ihr unser euer "))
        return g == 'n' ? 's' : g == 'f' ? 'e' : 'r';
    if (n > 4 && !a.capital && !in(w, ADVERB DATIVE ACCUSATIVE)) {
        static const char *const stems[] = {"mein", "dein", "sein", "ihr", "unser", "unsr", "euer", "eur", "kein"};
        size_t i;
        for (i = 0; i < sizeof(stems) / sizeof(*stems); ++i)
            if (!strncmp(w, stems[i], strlen(stems[i]))) {
                const char *rest = w + strlen(stems[i]);
                if (!strcmp(rest, "e"))
                    return g == 'f' || !g ? 'e' : 'n';
                if (!strcmp(rest, "en") || !strcmp(rest, "em") || !strcmp(rest, "er") || !strcmp(rest, "es"))
                    return 'n';
            }
        /* am kommenden 3. Mai */
        if (!strcmp(w + n - 2, "en") && !in(w, " gegen neben zwischen haben wurden waren werden kamen kommen gewannen belegten "))
            return 'n';
    }
    if (n == 4 && !strncmp(w, "ihre", 4))
        return g == 'f' || !g ? 'e' : 'n';
alone:
    /* Freitag, 17. Oktober, but am Freitag, 17. Oktober */
    if (date) {
        size_t q = first_of_pair(r, p);
        while (q && r->t[q - 1] == ' ')
            --q;
        if (q && r->t[q - 1] == ',') {
            char day[WORD], word[WORD];
            size_t b = before(r, q - 1 - (size_t)(q > 1 && r->t[q - 2] == '.'), day);
            if (cue(r, day, "weekday")) {
                (void)before(r, b, word);
                if (in(word, " am vom zum bis ab dem den seit "))
                    return 'n';
            }
        }
        /* bis spätestens 20.12. */
        if (in(w, " sp\xc3\xa4testens einschlie\xc3\x9flich mindestens voraussichtlich ") && in(a.earlier, " bis ab seit "))
            return 'n';
        return in(w, " bis ab seit von f\xc3\xbcr gegen um ") ? 'n' : 'r';
    }
    if (!a.capital && in(w, DATIVE))
        return g == 'f' ? 'r' : g == 'p' ? 'n' : 't';
    if (!a.capital && in(w, " f\xc3\xbcr um durch gegen ohne ") && g == 'm')
        return 'n';
    return g == 'f' || g == 'p' ? 'e' : g == 'n' ? 's' : 'r';
}
/* Back over 200 g Mehl, 2 Eiern und | : the first number of a list, or q. */
static size_t list_start(const de_t *r, size_t q) {
    size_t turn;
    for (turn = 0; turn < 6; ++turn) {
        size_t s = q, k, words;
        char w[WORD];
        while (s && r->t[s - 1] == ' ')
            --s;
        if (s && r->t[s - 1] == ',')
            --s;
        else {
            k = before(r, q, w);
            if (k == q || !in(w, " und oder "))
                return q;
            s = k;
        }
        for (words = 0; words < 4; ++words) {
            while (s && r->t[s - 1] == ' ')
                --s;
            if (s && eu_digit(r->t[s - 1]))
                break;
            k = eu_word_before(r->t, s, w, WORD);
            if (k == s)
                return q;
            s = k;
        }
        if (!words || words == 4)
            return q;
        while (s && (eu_digit(r->t[s - 1]) || (strchr(".,/", r->t[s - 1]) && s > 1 && eu_digit(r->t[s - 2]))))
            --s;
        q = s;
    }
    return q;
}
/* neben zwischen hinter auf: these take the accusative for a direction and the dative for a place. A
   verb of the clause decides; its participle or infinitive stands behind the noun. */
#define PUT " stellt stellte stellten stellen setzt setzte setzten setzen legt legte legten legen gestellt gesetzt gelegt h\xc3\xa4ngte geh\xc3\xa4ngt geht ging gingen gehen gegangen tritt trat getreten l\xc3\xa4uft lief gelaufen springt sprang gesprungen f\xc3\xa4hrt fuhr f\xc3\xa4llt fiel gefallen wirft warf geworfen schiebt schob geschoben steckt steckte gesteckt gestellt pflanzt pflanzte gepflanzt "
#define PLACED " steht stand stehen standen gestanden liegt lag liegen lagen gelegen sitzt sa\xc3\x9f sitzen sa\xc3\x9f" "en gesessen wohnt wohnte wohnen gewohnt schl\xc3\xa4" "ft schlief geschlafen "
static int clause_verb(const de_t *r, size_t p, const char *verbs) {
    char w[WORD];
    size_t q = p, b, turn, z;
    for (turn = 0; turn < 7; ++turn) {
        b = before(r, q, w);
        if (b == q)
            break;
        if (in(w, verbs))
            return 1;
        q = b;
    }
    for (z = p, turn = 0; z < r->n && turn < 7 && !strchr(".!?;:,\n", r->t[z]); ++turn) {
        while (z < r->n && r->t[z] != ' ' && !strchr(".!?;:,\n", r->t[z]))
            ++z;
        b = eu_word_before(r->t, z, w, WORD);
        if (b < z && in(w, verbs))
            return 1;
        while (z < r->n && r->t[z] == ' ')
            ++z;
    }
    return 0;
}
/* The form of 1 before a noun of a gender: m f a d g e (german.h). */
static char one_form(const de_t *r, size_t p, char g, const char *adjective) {
    char w[WORD];
    size_t q = p, b = p, turn, c;
    int copula = 0;
    if (g != 'm' && g != 'f' && g != 'n')
        g = 'n';
    for (turn = 0; turn < 3; ++turn) {
        b = before(r, q, w);
        if (b == q || !in(w, ADVERB))
            break;
        q = b;
    }
    /* mit 200 g Mehl, 2 Eiern und 1 Tomate: the preposition of the first noun */
    if ((c = list_start(r, q)) != q) {
        q = c;
        b = before(r, q, w);
    }
    if (*w && (in(w, DATIVE_ONE) || (in(w, " neben zwischen hinter ") && !clause_verb(r, b, PUT)) ||
               (!strcmp(w, "auf") && clause_verb(r, b, PLACED) && !clause_verb(r, b, PUT))))
        return g == 'f' ? 'g' : 'd';
    if (in(w, " neben zwischen hinter "))
        return g == 'f' ? 'f' : g == 'n' ? 'm' : 'a';
    if (in(w, " w\xc3\xa4hrend wegen trotz innerhalb "))
        return g == 'f' ? 'g' : 'e';
    if (g == 'f')
        return adjective && !strcmp(adjective, "en") ? 'g' : 'f';
    if (g == 'n')
        return 'm';
    if (adjective && !strcmp(adjective, "er"))
        return 'm';
    if (adjective && !strcmp(adjective, "en"))
        return 'a';
    if (clause_start(r, q) || !*w)
        return 'm';
    if (in(w, ACCUSATIVE))
        return 'a';
    for (turn = 0, q = p; turn < 6 && !copula; ++turn) {
        b = before(r, q, w);
        if (b == q)
            break;
        copula = in(w, COPULA);
        q = b;
    }
    return copula ? 'm' : 'a';
}

/* ---- amounts ---- */

/* 5 kg, 90 km/h, 40 µg/m³, 15 Min.: the unit behind a number that ends at q. */
static size_t unit_at(const de_t *r, size_t q, char *key, size_t cap, char *per, size_t per_cap) {
    size_t s = skip(r, q), w = key_at(r, "eu_unit", s, 14, key, cap), v;
    *per = 0;
    if (!w)
        return 0;
    if (key[0] == '"') {
        size_t i, open = 0;
        for (i = 0; i < s; ++i)
            open ^= r->t[i] == '"';
        if (open || s > q)
            return 0;
    }
    /* 3 s. oben, 5 m. E.: no unit */
    if (!key[1] && starts(r, s + w, ".") && is_word(r, skip(r, s + w + 1)) && !upper(r, skip(r, s + w + 1)) && strchr("smgu", key[0]))
        return 0;
    /* 4K-Fernseher, 5G; 300 K */
    if (!strcmp(key, "K") && (s == q || is_digit(r, skip(r, s + w)))) /* 5 K 218/23 */
        return 0;
    /* Abs. 1 S. 1 */
    if (key[w - 1] == '.' && is_digit(r, skip(r, s + w)) && !strcmp(key, "S."))
        return 0;
    if (starts(r, s + w, "/") && (v = key_at(r, "eu_unit", s + w + 1, 14, per, per_cap)) != 0)
        return s + w + 1 + v;
    *per = 0;
    return s + w;
}
static size_t currency_at(const de_t *r, size_t q, char *code, size_t cap) {
    char key[16];
    size_t s = skip(r, q), w = key_at(r, "eu_currency_sign", s, 12, key, sizeof(key));
    if (!w)
        return 0;
    snprintf(code, cap, "%s", eu_res(r->l, r->e, "eu_currency_sign", key));
    return s + w;
}
static int is_one(const eu_number_t *a) {
    return !a->mark && !strcmp(a->whole, "1");
}
static void put_number(de_t *r, const eu_number_t *a, char form) {
    if (a->mark)
        add(r, "x%s%c%ss", a->whole, a->mark, a->part);
    else
        add(r, "n%s%c", a->whole, is_one(a) ? form : 's');
}
static void put_comma(de_t *r, const eu_number_t *a, char form) {
    eu_number_t b = *a;
    if (b.mark)
        b.mark = ',';
    put_number(r, &b, form);
}
/* €/l pro Liter, €/Monat pro Monat */
static size_t per_at(de_t *r, size_t q) {
    char key[16], word[WORD];
    size_t w, s = starts(r, q, " / ") ? q + 1 : q, z;
    if (!starts(r, s, "/"))
        return q;
    z = skip(r, s + 1);
    if ((w = key_at(r, "eu_per", z, 14, key, sizeof(key))) != 0) {
        add(r, "wper");
        add(r, "t%s", eu_res(r->l, r->e, "eu_per", key));
        if (key[w - 1] == '.' && stops(r, z + w))
            add(r, ".");
        return z + w;
    }
    if ((w = key_at(r, "eu_unit", z, 14, key, sizeof(key))) != 0) {
        add(r, "wper");
        add(r, "u%s.1", key);
        return z + w;
    }
    if (eu_word(r->t, r->n, z, word, WORD) > z && upper(r, z)) {
        add(r, "wper");
        return s + 1;
    }
    return q;
}
static void put_money(de_t *r, const eu_number_t *a, const char *code) {
    noun_t c, minor;
    char form;
    unsigned cents = eu_value(a->part, strlen(a->part));
    if (!noun_row(r, "eu_currency", code, 0, &c))
        return;
    form = one_form(r, r->p, c.gender, NULL);
    if (strlen(a->part) == 2 && noun_row(r, "eu_currency", code, 1, &minor)) {
        if (!strcmp(a->whole, "0") && cents) {
            add(r, "n%u%c", cents, cents == 1 ? one_form(r, r->p, minor.gender, NULL) : 's');
            add(r, "c%s.%d", code, cents == 1 ? 3 : 4);
            return;
        }
        add(r, "n%s%c", a->whole, strcmp(a->whole, "1") ? 's' : form);
        add(r, "c%s.%d", code, strcmp(a->whole, "1") ? 2 : 1);
        if (cents)
            add(r, "n%us", cents);
        return;
    }
    put_comma(r, a, form);
    add(r, "c%s.%d", code, is_one(a) ? 1 : 2);
}
/* Mio., Mrd., Tsd.: rows eu_word scale.mio Million/Millionen; full words too, before a sign. */
static size_t scale_at(const de_t *r, size_t q, char *word, size_t cap, int one) {
    char w[WORD], key[WORD + 8];
    const char *v, *slash;
    size_t s = skip(r, q), end = eu_word(r->t, r->n, s, w, WORD);
    if (end == s || strlen(w) > 12)
        return 0;
    snprintf(key, sizeof(key), "scale.%s", w);
    if (!(v = eu_res(r->l, r->e, "eu_word", key)) || !(slash = strchr(v, '/')))
        return 0;
    if (one)
        snprintf(word, cap, "%.*s", (int)(slash - v), v);
    else
        snprintf(word, cap, "%s", slash + 1);
    return end + (starts(r, end, ".") && strlen(w) <= 4 ? 1 : 0);
}
static size_t money_or_nothing(de_t *r, size_t q, const char *code) {
    if (code && *code) {
        add(r, "c%s.2", code);
        return q;
    }
    return 0;
}
/* The stop of an abbreviation ends the sentence too: nothing follows, or a word that begins one. */
static int ended(const de_t *r, size_t z) {
    char w[WORD];
    size_t s = skip(r, z);
    return stops(r, z) || (s > z && upper(r, s) && eu_word(r->t, r->n, s, w, WORD) > s && cue(r, w, "sentence_start"));
}
/* What follows an amount: %, a currency (with a scale), a unit. first: a currency already read before it. */
static size_t amount(de_t *r, const eu_number_t *a, const char *first) {
    char key[20], per[20], word[40], code[12];
    size_t s = skip(r, a->end), q, z;
    noun_t u;
    if (a->zero_led && !a->mark)
        return 0;
    if (starts(r, s, "%") || starts(r, s, "\xe2\x80\xb0")) {
        put_comma(r, a, 'm');
        add(r, r->t[s] == '%' ? "wpercent" : "wpermille");
        return s + (r->t[s] == '%' ? 1 : 3);
    }
    if ((z = scale_at(r, a->end, word, sizeof(word), is_one(a))) != 0) {
        int thousand = !strcmp(word, "tausend");
        q = first ? z : currency_at(r, z, code, sizeof(code));
        if (first)
            snprintf(code, sizeof(code), "%s", first);
        if (!q && !starts(r, z - 1, "."))
            return 0; /* zwei Millionen Menschen: the words stand there */
        if (thousand && !a->mark)
            add(r, "n%.16s000s", a->whole);
        else {
            put_comma(r, a, one_form(r, r->p, 'f', NULL) == 'g' ? 'g' : 'f');
            add(r, "t%s", word);
        }
        if (q)
            return per_at(r, money_or_nothing(r, q, code));
        /* 149,6 Mio. km */
        if ((s = unit_at(r, z, key, sizeof(key), per, sizeof(per))) != 0 && !*per && noun_row(r, "eu_unit", key, 0, &u)) {
            add(r, "u%s.2", key);
            if (r->t[s - 1] == '.' && ended(r, s))
                add(r, ".");
            return s;
        }
        if (starts(r, z - 1, ".") && ended(r, z))
            add(r, ".");
        return z;
    }
    if (first)
        return 0;
    /* 12,5k Follower, 2,3M Aufrufe */
    if ((z = eu_short_scale(r->l, r->e, r->t, r->n, a)) != 0) {
        if (r->t[z - 1] == 'M') {
            put_comma(r, a, 'f');
            add(r, "tMillionen");
        } else
            add(r, "n%.16s%s%.*ss", a->whole, a->part, (int)(3 - strlen(a->part)), "000");
        return z;
    }
    if ((q = currency_at(r, a->end, code, sizeof(code))) != 0) {
        /* 5 Pfund Kartoffeln, zwei Euro: the word stays; 9,50 Euro neun Euro fünfzig */
        put_money(r, a, code);
        if (r->t[q - 1] == '.' && ended(r, q))
            add(r, ".");
        return per_at(r, q);
    }
    if ((q = unit_at(r, a->end, key, sizeof(key), per, sizeof(per))) != 0 && noun_row(r, "eu_unit", key, 0, &u)) {
        size_t hundred = q;
        put_comma(r, a, one_form(r, r->p, u.gender, NULL));
        add(r, "u%s.%d", key, is_one(a) ? 1 : 2);
        if (!*per && starts(r, q, "/100") && starts(r, skip(r, q + 4), "km")) {
            hundred = skip(r, q + 4) + 2;
            add(r, "wper_hundred_km");
            return hundred;
        }
        if (*per) {
            add(r, "wper");
            add(r, "u%s.1", per);
            return q;
        }
        if (r->t[q - 1] == '.' && ended(r, q))
            add(r, ".");
        return per_at(r, q);
    }
    return 0;
}
/* 24,– €   CHF 185.–   129,-: no hundredths */
static size_t round_price(de_t *r, const char *first) {
    eu_number_t a;
    size_t q, d;
    char code[12];
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.mark || !(starts(r, a.end, ",") || starts(r, a.end, ".")) || !(d = dash(r, a.end + 1)))
        return 0;
    q = a.end + 1 + d;
    if (dash(r, q))
        q += dash(r, q);
    if (is_digit(r, q) || is_word(r, q))
        return 0;
    if (first)
        snprintf(code, sizeof(code), "%s", first);
    else if ((d = currency_at(r, q, code, sizeof(code))) != 0)
        q = d;
    else
        return 0;
    put_money(r, &a, code);
    return per_at(r, q);
}

/* ---- dates ---- */

typedef struct {
    unsigned day, month, year;
    size_t end;
} date_t_;
/* 9.11.1989, 05.02.24, 24.12., 1. 7. 2024, 2024-09-17 */
static int date_at(const de_t *r, size_t p, date_t_ *d) {
    size_t a = run(r, p), q = p + a, b, c;
    memset(d, 0, sizeof(*d));
    if (a == 4 && starts(r, q, "-") && run(r, q + 1) == 2 && starts(r, q + 3, "-") && run(r, q + 4) == 2) {
        d->year = value(r, p, 4);
        d->month = value(r, q + 1, 2);
        d->day = value(r, q + 4, 2);
        d->end = q + 6;
        return eu_date_ok(d->day, d->month) && !is_word(r, d->end);
    }
    if (a < 1 || a > 2)
        return 0;
    d->day = value(r, p, a);
    if (starts(r, q, "/") || starts(r, q, "-")) {
        char mark = r->t[q];
        b = run(r, q + 1);
        if (b < 1 || b > 2 || r->t[q + 1 + b] != mark || q + 1 + b >= r->n || run(r, q + 2 + b) != 4)
            return 0;
        d->month = value(r, q + 1, b);
        d->year = value(r, q + 2 + b, 4);
        d->end = q + 6 + b;
        return eu_date_ok(d->day, d->month);
    }
    if (!starts(r, q, "."))
        return 0;
    q = skip(r, q + 1);
    b = run(r, q);
    if (b < 1 || b > 2)
        return 0;
    d->month = value(r, q, b);
    if (!eu_date_ok(d->day, d->month))
        return 0;
    c = q + b;
    if (!starts(r, c, ".")) {
        /* am 24.12 */
        d->end = c;
        return q == p + a + 1 && !is_word(r, c) && !is_digit(r, c) && b == 2 && !starts(r, c, ",") &&
               eu_before(r->t, p, "am|vom|zum|bis zum|der|den|dem") && !(skip(r, c) > c && starts(r, skip(r, c), "Uhr"));
    }
    ++c;
    d->end = c;
    {
        size_t s = skip(r, c), y = run(r, s);
        if (y == 4 && (s == c || value(r, s, 4) > 1000) && !is_word(r, s + 4)) {
            d->year = value(r, s, 4);
            d->end = s + 4;
        } else if (y == 2 && s == c && (a == 2 || b == 2) && !is_word(r, s + 2) && !(starts(r, s + 2, ".") && is_digit(r, s + 3))) {
            d->year = value(r, s, 2) + (value(r, s, 2) < 50 ? 2000u : 1900u);
            d->end = s + 2;
        } else if (y && s == c)
            return 0;
    }
    return 1;
}
static void put_date(de_t *r, const date_t_ *d, char form) {
    add(r, "o%u%c", d->day, form);
    add(r, "m%u", d->month);
    if (d->year)
        add(r, "n%uy", d->year);
}
static unsigned month_name(const de_t *r, size_t q, size_t *end) {
    char w[WORD], key[4];
    const char *v;
    unsigned m;
    size_t e = eu_word(r->t, r->n, q, w, WORD);
    if (e == q || !upper(r, q))
        return 0;
    for (m = 1; m <= 12; ++m) {
        char low[24];
        snprintf(key, sizeof(key), "%u", m);
        v = eu_res(r->l, r->e, "eu_month", key);
        if (v && eu_word(v, strlen(v), 0, low, sizeof(low)) && !strcmp(low, w)) {
            *end = e;
            return m;
        }
    }
    if ((v = eu_res(r->l, r->e, "eu_month_abbr", w)) != NULL) {
        *end = e + starts(r, e, ".");
        return (unsigned)atoi(v);
    }
    return 0;
}
static size_t date_form(de_t *r) {
    date_t_ a, b;
    size_t q, d, w;
    char form;
    if (cued(r, r->p, "version") || !date_at(r, r->p, &a))
        return 0;
    form = ending(r, r->p, 'm', 1);
    q = skip(r, a.end);
    if ((d = dash(r, q)) != 0 && (d = skip(r, q + d)) != 0 && is_digit(r, d) && date_at(r, d, &b)) {
        /* 1.1.–31.12.2025 */
        put_date(r, &a, form);
        add(r, "wto");
        put_date(r, &b, form);
        if (r->t[b.end - 1] == '.' && stops(r, b.end))
            add(r, ".");
        return b.end;
    }
    put_date(r, &a, form);
    if (r->t[a.end - 1] == '.' && stops(r, a.end))
        add(r, ".");
    (void)w;
    return a.end;
}
/* 11/2026 November zweitausendsechsundzwanzig; 2023/24 */
static size_t slash_year(de_t *r) {
    size_t a = run(r, r->p), q = r->p + a, b;
    unsigned x = value(r, r->p, a), y;
    /* die Saison 2007-08 */
    if (a == 4 && dash(r, q) && x >= 1800 && x <= 2100) {
        size_t z = q + dash(r, q);
        if (run(r, z) != 2 || r->t[z] != '0' || value(r, z, 2) != (x + 1) % 100 || is_word(r, z + 2) || starts(r, z + 2, "/") || (dash(r, z + 2) && is_digit(r, z + 2 + dash(r, z + 2))))
            return 0;
        add(r, "n%uy", x);
        add(r, "n%uy", x + 1);
        return z + 2;
    }
    if (!starts(r, q, "/"))
        return 0;
    b = run(r, q + 1);
    if (is_word(r, q + 1 + b) || starts(r, q + 1 + b, "/"))
        return 0;
    y = value(r, q + 1, b);
    if (a <= 2 && b == 4 && x >= 1 && x <= 12 && y >= 1900 && y <= 2100 && (a == 2 || !cued(r, r->p, "label"))) {
        add(r, "m%u", x);
        add(r, "n%uy", y);
        return q + 5;
    }
    if (a == 4 && x >= 1100 && x <= 2100 && ((b == 2 && y == (x + 1) % 100) || (b == 4 && y == x + 1))) {
        add(r, "n%uy", x);
        add(r, "n%u%c", y, b == 4 ? 'y' : 's');
        return q + 1 + b;
    }
    if (x == 24 && y == 7) {
        add(r, "n24s");
        add(r, "n7s");
        return q + 1 + b;
    }
    return 0;
}

/* ---- ordinals ---- */

/* The next word begins a sentence rather than naming what is counted. */
static int sentence_word(const de_t *r, const char *w) {
    return cue(r, w, "sentence_start");
}
static int superlative(const char *w, size_t n, const char *tail) {
    size_t k = strlen(tail);
    return n > k + 1 && !strcmp(w + n - k, tail);
}
/* 1. bis 3. Mai, die 1., 2. und 3. Klasse: the place behind the last ordinal of the row that goes on at q. */
static size_t row_end(const de_t *r, size_t q) {
    for (;;) {
        char w[WORD];
        size_t s = skip(r, q), z, d;
        if (starts(r, q, ","))
            z = skip(r, q + 1);
        else {
            z = eu_word(r->t, r->n, s, w, WORD);
            if (z == s || !in(w, " bis und oder bzw sowie "))
                return q;
            z = skip(r, z + starts(r, z, "."));
            s = eu_word(r->t, r->n, z, w, WORD);
            if (s > z && in(w, " dem den der die das zum zur "))
                z = skip(r, s);
        }
        d = run(r, z);
        if (!d || d > 3 || !starts(r, z + d, ".") || is_digit(r, z + d + 1))
            return q;
        q = z + d + 1;
    }
}
/* der 3., im 19. Jahrhundert, 3.–5. Mai, wurde 4., 2. größte. Returns the end behind the stop. */
static size_t ordinal_form(de_t *r) {
    eu_number_t a;
    size_t q, s, at = 0, end, d;
    char w[WORD], next[WORD], adjective[4], form, g;
    left_t left;
    unsigned v, month = 0;
    int article, small, last, hyphen;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.mark || a.zero_led || !starts(r, a.end, ".") || strlen(a.whole) > 6)
        return 0;
    v = eu_value(a.whole, strlen(a.whole));
    q = a.end + 1;
    if (!v || is_digit(r, q))
        return 0;
    look_left(r, r->p, &left);
    article = in(left.w, " am im zum vom beim zur ins ans f\xc3\xbcrs den dem des der die das ein eine einen einem einer eines kein keine jeder jede jedes jeden jedem "
                         "mein dein sein ihr unser meine deine seine ihre unsere meinen seinen ihren unseren meinem seinem ihrem unserem meiner seiner ihrer unserer "
                         "dieser diese dieses diesen diesem ");
    /* 3.–5. Mai, 3./4. Mai */
    d = dash(r, skip(r, q)) ? skip(r, skip(r, q) + dash(r, skip(r, q))) : starts(r, q, "/") ? q + 1 : 0;
    if (d && is_digit(r, d)) {
        size_t w2 = run(r, d);
        date_t_ b;
        int slash = r->t[q] == '/';
        if (!slash && date_at(r, d, &b) && v <= 31) {
            form = ending(r, r->p, 'm', 1);
            add(r, "o%u%c", v, form);
            add(r, "wto");
            put_date(r, &b, form);
            if (r->t[b.end - 1] == '.' && stops(r, b.end))
                add(r, ".");
            return b.end;
        }
        if (w2 <= 3 && starts(r, d + w2, ".") && !is_digit(r, d + w2 + 1)) {
            size_t after = d + w2 + 1;
            month = month_name(r, skip(r, after), &end);
            g = month ? 'm' : noun_after(r, after, &at, w, NULL);
            form = ending(r, r->p, g, month != 0);
            add(r, "o%u%c", v, form);
            add(r, slash ? "wand" : "wto");
            add(r, "o%u%c", value(r, d, w2), form);
            return after;
        }
    }
    s = skip(r, q);
    /* die 3.-größte Stadt */
    hyphen = starts(r, q, "-") && is_word(r, q + 1) && !upper(r, q + 1);
    s += (size_t)hyphen;
    end = eu_word(r->t, r->n, s, next, WORD);
    if (s == q && end > s && !article)
        return 0;
    if (end > s && (month = month_name(r, s, &at)) != 0 && v <= 31) {
        add(r, "o%u%c", v, ending(r, r->p, 'm', 1));
        return q;
    }
    small = end > s && !upper(r, s);
    last = stops(r, q);
    if (starts(r, q, ", ") && row_end(r, q) == q && (g = noun_after(r, q + 1, &at, w, adjective)) != 0 && at && *adjective) {
        add(r, "o%u%c", v, ending(r, r->p, g, 0));
        return q;
    }
    if ((d = row_end(r, q)) > q) {
        month = month_name(r, skip(r, d), &at);
        g = month ? 'm' : noun_after(r, d, &at, w, NULL);
        if (month || at || article) {
            form = ending(r, r->p, g, month != 0);
            add(r, "o%u%c", v, month || at ? form : (char)(form - 32));
            return q;
        }
    }
    /* 18. Sie: a cardinal and the stop of the sentence; bis zum 5. Dann */
    if (small && !cue(r, next, "no_ordinal")) {
        /* die 2. größte Stadt zweitgrößte */
        size_t n = strlen(next);
        if (n > 4 && (superlative(next, n, "ste") || superlative(next, n, "sten") || superlative(next, n, "\xc3\x9fte") || superlative(next, n, "\xc3\x9ften")) && !in(next, " erste ersten letzte letzten n\xc3\xa4" "chste n\xc3\xa4" "chsten ")) {
            char word[80];
            if (v == 1)
                return 0;
            if (de_ordinal(r->e, v, 'b', word, sizeof(word)) && (s > q || hyphen)) {
                add(r, "t%s%.*s", word, (int)(end - s), r->t + s);
                return end;
            }
        }
        g = noun_after(r, q, &at, w, adjective);
        if (at || article) {
            form = ending(r, r->p, g, 0);
            if (!at)
                form = (char)(form - 32); /* der Erste unter ihnen */
            add(r, "o%u%c", v, form);
            return q;
        }
        /* wurde am Ende 4. und verpasste, als 2. ins Ziel */
        if (v <= 100) {
            add(r, "o%u%c", v, in(left.earlier, " sie ") ? 'E' : 'R');
            return q;
        }
        return 0;
    }
    if (end > s && !small && !(sentence_word(r, next) && s > q)) {
        g = noun_after(r, q, &at, w, NULL);
        /* Als 1. Vorsitzende: without an article the ending -e is a woman's */
        if (!article && cue(r, w, "person_noun"))
            g = 'f';
        if (article || (g && (clause_start(r, r->p) || !left.capital || cue(r, w, "ordinal_noun")) && !in(left.w, " ist sind war waren auf hat haben sie er es "))) {
            /* vom 5. Karl kam: with an article the noun counts */
            add(r, "o%u%c", v, ending(r, r->p, g, 0));
            return q;
        }
        /* 1. FC Köln */
        if (clause_start(r, r->p) && in(next, " fc ffc sc sv fcn ")) {
            add(r, "o%u%c", v, 'r');
            return q;
        }
        if (clause_start(r, r->p) && v <= 20 && (!r->p || r->t[r->p - 1] == '\n')) {
            /* 1. Öffnen Sie …: a list */
            char word[60];
            if (de_ordinal(r->e, v, 'b', word, sizeof(word))) {
                add(r, "t%sens", word);
                add(r, ".");
                return q;
            }
        }
        if (cue(r, w, "ordinal_noun") && !cue(r, left.w, "label")) {
            add(r, "o%u%c", v, ending(r, r->p, g, 0));
            return q;
        }
        return 0;
    }
    /* Wir kommen am 5. / wurde 4. / kam als 2. */
    if (in(left.w, " nur leider sogar am\x01 schlie\xc3\x9flich ") && in(left.earlier, " wurde wird werde ")) {
        snprintf(left.w, sizeof(left.w), "%s", left.earlier);
        (void)before(r, before(r, left.at, w), left.earlier);
    }
    if (article || (v <= 12 && in(left.w, " als wurde wird werde platz\x01 "))) {
        if (in(left.w, " ein eine "))
            return 0;
        form = article ? ending(r, r->p, 0, in(left.w, " am vom zum ") != 0) : in(left.earlier, " sie ") ? 'E' : 'R';
        if (form >= 'a' && !in(left.w, " am vom zum "))
            form = (char)(form - 32);
        add(r, "o%u%c", v, form);
        if (last || end > s)
            add(r, ".");
        return q;
    }
    return 0;
}

/* ---- the time ---- */

typedef struct {
    unsigned hour, minute;
    int second;
    size_t end;
    int written; /* the minutes stand there */
    char mark;
} time_t_;
static int clock_at(const de_t *r, size_t p, time_t_ *c) {
    size_t a = run(r, p), q = p + a;
    memset(c, 0, sizeof(*c));
    c->second = -1;
    if (a < 1 || a > 2 || (c->hour = value(r, p, a)) > 24)
        return 0;
    c->end = q;
    if ((starts(r, q, ":") || starts(r, q, ".")) && run(r, q + 1) == 2 && value(r, q + 1, 2) < 60) {
        c->mark = r->t[q];
        c->minute = value(r, q + 1, 2);
        c->written = 1;
        c->end = q + 3;
        if (c->mark == ':' && starts(r, c->end, ":") && run(r, c->end + 1) == 2 && value(r, c->end + 1, 2) < 60) {
            c->second = (int)value(r, c->end + 1, 2);
            c->end += 3;
        }
        if ((starts(r, c->end, ".") || starts(r, c->end, ":") || starts(r, c->end, ",")) && is_digit(r, c->end + 1))
            return 0;
    }
    return !is_digit(r, c->end);
}
static size_t uhr(const de_t *r, size_t q) {
    size_t s = skip(r, q);
    return starts(r, s, "Uhr") && !is_word(r, s + 3) ? s + 3 : 0;
}
static size_t h_mark(const de_t *r, size_t q) {
    size_t s = skip(r, q);
    return starts(r, s, "h") && !is_word(r, s + 1) && !is_digit(r, s + 1) && !starts(r, s + 1, "/") ? s + 1 : 0;
}
static void put_clock(de_t *r, const time_t_ *c, int plain) {
    if (plain)
        add(r, "n%us", c->hour);
    else if (c->second >= 0)
        add(r, "k%u:%02u:%02d-", c->hour, c->minute, c->second);
    else
        add(r, "k%u:%02u:-", c->hour, c->minute);
}
static void put_part(de_t *r, unsigned v, const char *unit, int one) {
    noun_t u;
    if (!noun_row(r, "eu_unit", unit, 0, &u))
        return;
    (void)one;
    add(r, "n%u%c", v, v == 1 ? 'f' : 's');
    add(r, "u%s.%d", unit, v == 1 ? 1 : 2);
}
static size_t time_form(de_t *r) {
    time_t_ a, b;
    size_t z, q, d;
    int timed = cued(r, r->p, "clock");
    char w[WORD];
    /* 1:18,4, 2:05:31,7: the time of a race; not Johannes 3:16,18, nor im Verhältnis 1:12,5 */
    q = r->p + run(r, r->p);
    if (q > r->p && q - r->p <= 2 && starts(r, q, ":") && run(r, q + 1) == 2 && value(r, q + 1, 2) < 60) {
        unsigned hour = 0, minute = value(r, r->p, q - r->p);
        int hours = starts(r, q + 3, ":") && run(r, q + 4) == 2 && value(r, q + 4, 2) < 60;
        eu_number_t part;
        if (hours) {
            hour = minute;
            minute = value(r, q + 1, 2);
            q += 3;
        }
        if (starts(r, q + 3, ",") && run(r, q + 4) && run(r, q + 4) <= 3 && !is_word(r, q + 4 + run(r, q + 4)) &&
            (hours || (!cued(r, r->p, "bible") && !eu_cue_near(r->l, r->e, r->t, r->n, "ratio_near"))) &&
            eu_count(r->l, r->e, r->t, r->n, q + 1 + (size_t)(r->t[q + 1] == '0'), &part) && part.mark == ',') {
            noun_t u;
            if (hour)
                put_part(r, hour, "h", 0);
            if (minute)
                put_part(r, minute, "min", 0);
            if (noun_row(r, "eu_unit", "s", 0, &u)) {
                put_number(r, &part, 's');
                add(r, "us.2");
                return part.end;
            }
        }
    }
    if (!clock_at(r, r->p, &a))
        return 0;
    /* 3:15 p.m., 9 AM; the am of 3:15 am Montag is a word, taken along because the shared grammar takes it */
    {
        int pm;
        z = ttf_meridiem_end(r->t, r->n, a.end, &pm);
        if (z && a.hour >= 1 && a.hour <= 12 && a.second < 0) {
            put_clock(r, &a, 0);
            if (r->t[z - 1] == 'm' && r->t[z - 2] == 'a' && z + 1 < r->n && r->t[z] == ' ' &&
                (eu_letter(r->t, r->n, z + 1) || eu_digit(r->t[z + 1]))) {
                add(r, "tam");
                return z;
            }
            add(r, "w%s", pm ? (a.hour == 12 ? "noon" : a.hour < 6 ? "afternoon" : "evening") : a.hour == 12 ? "night" : "morning");
            if (r->t[z - 1] == '.' && stops(r, z))
                add(r, ".");
            return z;
        }
    }
    /* 2:41 Std., 3:45 min */
    q = skip(r, a.end);
    if (a.written && a.mark == ':') {
        size_t e2 = eu_word(r->t, r->n, q, w, WORD);
        if (e2 > q && in(w, " std stunden stunde h ") && !(w[0] == 'h' && timed)) {
            put_part(r, a.hour, "h", 0);
            if (a.minute)
                put_part(r, a.minute, "min", 0);
            if (a.second > 0)
                put_part(r, (unsigned)a.second, "s", 0);
            e2 += starts(r, e2, ".");
            if (r->t[e2 - 1] == '.' && stops(r, e2))
                add(r, ".");
            return e2;
        }
        if (e2 > q && in(w, " min minuten ")) {
            put_part(r, a.hour, "min", 0);
            if (a.minute)
                put_part(r, a.minute, "s", 0);
            e2 += starts(r, e2, ".");
            if (r->t[e2 - 1] == '.' && stops(r, e2))
                add(r, ".");
            return e2;
        }
    }
    /* 8–12 Uhr, 9–11:30 Uhr, 10:00-18:00 */
    q = skip(r, uhr(r, a.end) ? uhr(r, a.end) : a.end);
    if ((d = span(r, q)) != 0 && clock_at(r, skip(r, q + d), &b) && b.second < 0) {
        int said = uhr(r, b.end) != 0 || (h_mark(r, b.end) && (timed || a.written));
        if ((said && (!a.written || a.mark == ':' || a.mark == '.')) ||
            (a.written && b.written && a.mark == ':' && b.mark == ':' && !cued(r, r->p, "score")) ||
            (timed && (a.written || b.written) && a.mark != '.' && b.mark != '.') || (timed && a.written && b.written) ||
            (cued(r, r->p, "weekday_hours") && b.hour > a.hour)) {
            z = uhr(r, b.end);
            if (!z)
                z = h_mark(r, b.end);
            put_clock(r, &a, !a.minute);
            add(r, "wto");
            put_clock(r, &b, 0);
            return z ? z : b.end;
        }
    }
    z = uhr(r, a.end);
    if (z) {
        /* 8, 10 und 12 Uhr stay numbers */
        put_clock(r, &a, 0);
        return z;
    }
    if ((z = h_mark(r, a.end)) != 0 && (timed || (a.written && a.mark == ':'))) {
        put_clock(r, &a, 0);
        return z;
    }
    if (!a.written)
        return 0;
    if (a.second >= 0) {
        if (timed) {
            put_clock(r, &a, 0);
            return a.end;
        }
        if (a.hour)
            put_part(r, a.hour, "h", 0);
        if (a.minute)
            put_part(r, a.minute, "min", 0);
        if (a.second)
            put_part(r, (unsigned)a.second, "s", 0);
        return a.end;
    }
    if (is_word(r, a.end))
        return 0;
    if (a.mark == '.') {
        char key[20], per[20];
        if (!timed || !cued(r, r->p, "clock_strong") || unit_at(r, a.end, key, sizeof(key), per, sizeof(per)) || starts(r, skip(r, a.end), "%") ||
            currency_at(r, a.end, key, sizeof(key)))
            return 0;
        put_clock(r, &a, 0);
        return a.end;
    }
    /* 20:45, but 3:1, 16:9, 2:41 behind a word for a result */
    if (!timed && eu_cue_near(r->l, r->e, r->t, r->n, "score"))
        return 0;
    put_clock(r, &a, 0);
    return a.end;
}
/* 1 h 52 min, 2 Std. 15 Min., 3 min 20 s */
static size_t duration_form(de_t *r) {
    static const char *const forms[3][6] = {{"Stunden", "Stunde", "Std.", "Std", "h", NULL}, {"Minuten", "Min.", "min", "Min", "m", NULL}, {"Sekunden", "Sek.", "sek", "sec", "s", NULL}};
    static const char *const units[] = {"h", "min", "s"};
    size_t q = r->p, k = 0, count = 0, end = 0;
    for (;;) {
        size_t w = run(r, q), s, i = 0;
        if (!w || w > 3)
            break;
        s = skip(r, q + w);
        for (; k < 3; ++k) {
            for (i = 0; forms[k][i]; ++i)
                if (starts(r, s, forms[k][i]) && !is_word(r, s + strlen(forms[k][i])) && !starts(r, s + strlen(forms[k][i]), "/") &&
                    !(k == 1 && forms[k][i][0] == 'm' && !forms[k][i][1] && !count))
                    break;
            if (forms[k][i])
                break;
        }
        if (k == 3)
            break;
        put_part(r, value(r, q, w), units[k], 0);
        end = s + strlen(forms[k][i]);
        ++count;
        ++k;
        q = skip(r, end);
        if (k == 3)
            break;
    }
    if (count > 1 && r->t[end - 1] == '.' && stops(r, end))
        add(r, ".");
    return count > 1 ? end : 0;
}

/* ---- fractions ---- */

static size_t vulgar(const de_t *r, size_t q, unsigned *over, unsigned *under) {
    static const struct { const char *s; unsigned over, under; } signs[] = {
        {"\xc2\xbd", 1, 2}, {"\xc2\xbc", 1, 4}, {"\xc2\xbe", 3, 4}, {"\xe2\x85\x93", 1, 3}, {"\xe2\x85\x94", 2, 3}, {"\xe2\x85\x95", 1, 5},
        {"\xe2\x85\x96", 2, 5}, {"\xe2\x85\x97", 3, 5}, {"\xe2\x85\x98", 4, 5}, {"\xe2\x85\x99", 1, 6}, {"\xe2\x85\x9a", 5, 6},
        {"\xe2\x85\x9b", 1, 8}, {"\xe2\x85\x9c", 3, 8}, {"\xe2\x85\x9d", 5, 8}, {"\xe2\x85\x9e", 7, 8}};
    size_t i, a, b;
    for (i = 0; i < sizeof(signs) / sizeof(*signs); ++i)
        if (starts(r, q, signs[i].s)) {
            *over = signs[i].over;
            *under = signs[i].under;
            return q + strlen(signs[i].s);
        }
    a = run(r, q);
    if (a < 1 || a > 3 || r->t[q] == '0')
        return 0;
    i = starts(r, q + a, "/") ? 1 : starts(r, q + a, "\xe2\x81\x84") ? 3 : 0;
    b = i ? run(r, q + a + i) : 0;
    if (b < 1 || b > 4 || r->t[q + a + i] == '0' || starts(r, q + a + i + b, "/") || is_word(r, q + a + i + b) || (starts(r, q + a + i + b, ".") && is_digit(r, q + a + i + b + 1)))
        return 0;
    *over = value(r, q, a);
    *under = value(r, q + a + i, b);
    return *under >= 2 ? q + a + i + b : 0;
}
static size_t fraction_form(de_t *r) {
    unsigned over, under, whole = 0;
    size_t q = r->p, w = run(r, q), end, z, at;
    char key[20], per[20], word[160], number[80], noun[WORD], digits[12], g;
    noun_t u;
    int unit;
    if (w && w <= 3) {
        size_t s = skip(r, q + w);
        if ((s > q + w || !is_digit(r, s)) && (end = vulgar(r, s, &over, &under)) != 0 && over < under) {
            whole = value(r, q, w);
            q = s;
        }
    }
    /* 3/5 Punkte, 4/5 Sternen: a mark out of the most there is */
    {
        size_t s = skip(r, q + w), k;
        static const char *const marks[] = {"Punkte", "Punkten", "Sterne", "Sternen"};
        if (!whole && w && w <= 3 && starts(r, q + w, "/") && run(r, q + w + 1) && run(r, q + w + 1) <= 3) {
            size_t d = run(r, q + w + 1);
            end = q + w + 1 + d;
            s = skip(r, end);
            for (k = 0; s > end && k < sizeof(marks) / sizeof(*marks); ++k)
                if (starts(r, s, marks[k]) && !is_word(r, s + strlen(marks[k])) && value(r, q, w) <= value(r, q + w + 1, d)) {
                    add(r, "n%.*ss", (int)w, r->t + q);
                    add(r, "tvon");
                    add(r, "n%.*ss", (int)d, r->t + q + w + 1);
                    return end;
                }
        }
    }
    if (!(end = vulgar(r, q, &over, &under)))
        return 0;
    if (whole) {
        snprintf(digits, sizeof(digits), "%u", whole);
        text_number(r, digits, strlen(digits), under == 2 ? 'c' : 's', number, sizeof(number));
        if (under == 2 && over == 1)
            snprintf(word, sizeof(word), "%seinhalb", number);
        else {
            char part[60];
            if (!de_part(r->e, under, part, sizeof(part)))
                return 0;
            part[0] = (char)(part[0] | 0x20);
            snprintf(digits, sizeof(digits), "%u", over);
            add(r, "t%s", number);
            text_number(r, digits, strlen(digits), 'c', number, sizeof(number));
            snprintf(word, sizeof(word), "%s %s", number, part);
        }
        add(r, "t%s", word);
        if ((z = unit_at(r, end, key, sizeof(key), per, sizeof(per))) != 0) {
            add(r, "u%s.2", key);
            if (r->t[z - 1] == '.' && ended(r, z))
                add(r, ".");
            return z;
        }
        return end;
    }
    if (over > under && !(over < 100 && under <= 4)) {
        /* 120/80, Zimmer 12/3 */
        add(r, "n%us", over);
        add(r, "wover");
        add(r, "n%us", under);
        return end;
    }
    {
        /* 7 B 12/23, 3 StR 45/21: a docket */
        char near[WORD];
        size_t b = before(r, r->p, near);
        if (b < r->p && upper(r, b) && strlen(near) <= 3 && run(r, end - 2) == 2 && !clause_start(r, b)) {
            add(r, "n%us", over);
            add(r, "wslash");
            add(r, "n%us", under);
            return end;
        }
    }
    if (over == under || (cued(r, r->p, "label") && !cued(r, r->p, "part"))) {
        add(r, "n%us", over);
        add(r, over == under ? "n%us" : "wslash", under);
        if (over != under)
            add(r, "n%us", under);
        return end;
    }
    z = unit_at(r, end, key, sizeof(key), per, sizeof(per));
    unit = z != 0 && noun_row(r, "eu_unit", key, 0, &u);
    if (unit)
        g = u.gender;
    else
        g = noun_after(r, end, &at, noun, NULL);
    if (under == 2 && over == 1) {
        if (unit || (g && g != 'p')) {
            char form = one_form(r, r->p, g, NULL);
            add(r, "n1%c", form);
            add(r, form == 'f' ? "thalbe" : form == 'm' ? (g == 'm' ? "thalber" : "thalbes") : "thalben");
        } else
            add(r, "tein halb");
    } else {
        if (!unit && under == 4 && over != 2 && !strcmp(noun, "stunde")) {
            add(r, "n1f");
            add(r, over == 1 ? "tViertelstunde" : "tDreiviertelstunde");
            return eu_word(r->t, r->n, skip(r, end), noun, WORD);
        }
        if (!de_part(r->e, under, word, sizeof(word)))
            return 0;
        add(r, "n%u%c", over, over == 1 ? 'c' : 's');
        /* ein achtel Liter, drei achtel Zoll, but ein Achtel des Grundstücks */
        if (unit || cue(r, noun, "measure"))
            word[0] = (char)(word[0] | 0x20);
        add(r, "t%s", word);
    }
    if (unit) {
        add(r, "u%s.%d", key, 1);
        if (r->t[z - 1] == '.' && ended(r, z))
            add(r, ".");
        return z;
    }
    return end;
}

/* ---- telephone numbers and codes ---- */

/* die 1934 gegründete Schule, dritte über 1500 Meter: die and über before a number that something follows
   say no telephone number */
static int counted_after(const de_t *r, size_t p) {
    char w[WORD];
    size_t q = p + run(r, p), s = skip(r, q), digits = q - p;
    if (digits < 4 || digits > 6 || r->t[p] == '0' || s == q || !is_word(r, s) || !eu_before(r->t, p, "die|\xc3\xbc" "ber"))
        return 0;
    (void)eu_word(r->t, r->n, s, w, WORD);
    return !in(w, " an anrufen w\xc3\xa4hlen anw\xc3\xa4hlen wenn falls bei f\xc3\xbcr oder und ");
}
/* 030 23125 417, +49 221 4710 356, (089) 99998-204, 069/90009-552: the digits as one run of groups. */
static size_t phone_form(de_t *r) {
    static const char *const services[] = {"116 117", "116117", "112", "110", "115", "19222", "118", NULL};
    size_t q = r->p, end = q, digits = 0, groups = 0, k, w;
    int labelled = cued(r, r->p, "phone"), plus = starts(r, q, "+"), bracket = starts(r, q, "("), marks = 0;
    char zero;
    if (r->p && (eu_digit(r->t[r->p - 1]) || eu_letter_before(r->t, r->p)))
        return 0;
    if (labelled && counted_after(r, r->p) && !eu_before(r->t, r->p, "rufen sie die|w\xc3\xa4hlen sie die|w\xc3\xa4hle die|ruf die"))
        labelled = 0;
    for (k = 0; services[k]; ++k) {
        w = strlen(services[k]);
        if (starts(r, q, services[k]) && !is_digit(r, q + w) && !is_word(r, q + w) && !(strchr(",.:/-", q + w < r->n ? r->t[q + w] : ' ') && is_digit(r, q + w + 1)) &&
            (labelled || (eu_cue_near(r->l, r->e, r->t, r->n, "emergency") && !noun_after(r, q + w, &end, (char[WORD]){0}, NULL)))) {
            size_t i;
            for (i = 0; i < w; i += 1 + run(r, q + i))
                add(r, "d%.*s", (int)run(r, q + i), r->t + q + i);
            return q + w;
        }
    }
    end = q;
    q += (size_t)(plus || bracket);
    if (!is_digit(r, q))
        return plus && 0;
    zero = r->t[q];
    for (;;) {
        w = run(r, q);
        if (!w)
            break;
        digits += w;
        ++groups;
        q += w;
        end = q;
        if (starts(r, q, ")")) {
            ++q;
            end = q;
            ++marks;
        }
        if (starts(r, q, " / ") || starts(r, q, " - "))
            q += 3, ++marks;
        else if (starts(r, q, " \xe2\x80\x93 "))
            q += 5, ++marks;
        else if (starts(r, q, "/") || starts(r, q, "-"))
            ++q, marks += 1;
        else if (starts(r, q, "\xe2\x80\x93"))
            q += 3, ++marks;
        else
            q = skip(r, q);
        if (starts(r, q, "(0)"))
            q = skip(r, q + 3);
        else if (starts(r, q, "(") && is_digit(r, q + 1))
            ++q;
    }
    /* Miete 05/2024 */
    if (digits == 6 && groups == 2 && !labelled && run(r, r->p) == 2 && starts(r, r->p + 2, "/") && value(r, r->p, 2) <= 12 && value(r, r->p + 3, 4) >= 1900 &&
        value(r, r->p + 3, 4) < 2100)
        return 0;
    if (is_word(r, end) || digits > 17 || (starts(r, end, ",") && is_digit(r, end + 1)) || (starts(r, end, ".") && is_digit(r, end + 1)) ||
        starts(r, end, ":"))
        return 0;
    {
        char key[20], per[20];
        if (!plus && (unit_at(r, end, key, sizeof(key), per, sizeof(per)) || currency_at(r, end, key, sizeof(key))))
            return 0;
    }
    if (!(plus ? digits >= 7 : zero == '0' ? digits >= 6 && (groups > 1 || labelled || digits >= 9) : labelled && digits >= 4 && (digits >= 6 || !marks)))
        return 0;
    if (zero != '0' && !plus && !labelled)
        return 0;
    if (plus)
        add(r, "wplus");
    for (q = r->p; q < end;)
        if (starts(r, q, "(0)"))
            q += 3;
        else if ((w = run(r, q)) != 0) {
            add(r, "d%.*s", (int)w, r->t + q);
            q += w;
        } else
            ++q;
    return end;
}
static int capital(const de_t *r, size_t q) {
    return q < r->n && r->t[q] >= 'A' && r->t[q] <= 'Z';
}
static void put_pairs(de_t *r, size_t q, size_t w) {
    /* 1178 elf achtundsiebzig, 2093 zwanzig dreiundneunzig */
    if (w == 4 && r->t[q] != '0' && r->t[q + 2] != '0') {
        add(r, "n%.2ss", r->t + q);
        add(r, "n%.2ss", r->t + q + 2);
    } else if (w >= 4 || r->t[q] == '0')
        add(r, "d%.*s", (int)w, r->t + q);
    else
        add(r, "n%.*ss", (int)w, r->t + q);
}
/* The word before that asks for a code (Auftragsnummer, PIN, ISBN …), over ist, lautet and a colon. */
static int code_cued(const de_t *r, size_t p) {
    char w[WORD];
    size_t q = p, turn;
    for (turn = 0; turn < 4; ++turn) {
        size_t b;
        const char *tail;
        while (q && strchr(" :.\"(", r->t[q - 1]))
            --q;
        if (q >= 3 && !memcmp(r->t + q - 3, "\xe2\x80\x9e", 3))
            q -= 3;
        b = eu_word_before(r->t, q, w, WORD);
        if (b == q)
            return 0;
        /* Rechnung Nr. 2024-0815 */
        if (!turn && in(w, " nr nummer ") && run(r, p) && (starts(r, p + run(r, p), "-") || starts(r, p + run(r, p), "/")) && is_digit(r, p + run(r, p) + 1))
            return 1;
        if (cue(r, w, "no_code"))
            return 0;
        if (cue(r, w, "code"))
            return 1;
        for (tail = w; *tail; ++tail)
            if (tail > w + 2 && (!strcmp(tail, "nummer") || !strcmp(tail, "nr") || !strcmp(tail, "code") || !strcmp(tail, "kennung") || !strcmp(tail, "zeichen") ||
                                 !strcmp(tail, "schl\xc3\xbcssel") || !strcmp(tail, "pin") || !strcmp(tail, "nummern")))
                return 1;
        if (!in(w, " ist lautet lauten sind der die das mit ihr ihre dem den und nr nummer unter "))
            return 0;
        q = b;
    }
    return 0;
}
/* 4471-208, 739 164, A-1047-C, DE89 3704 0044 …, 978-3-16-148410-0: groups of digits and capitals */
static size_t code_form(de_t *r) {
    size_t q = r->p, end = q, digits = 0, groups = 0, letters = 0, w, i;
    int cue_seen, iban;
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-/._@", r->t[r->p - 1])))
        return 0;
    iban = capital(r, q) && capital(r, q + 1) && run(r, q + 2) == 2 && eu_space(r->t, r->n, q + 4) && run(r, skip(r, q + 4)) == 4 && eu_space(r->t, r->n, skip(r, q + 4) + 4) &&
           run(r, skip(r, skip(r, q + 4) + 4)) == 4;
    cue_seen = iban || code_cued(r, r->p);
    if (!cue_seen)
        return 0;
    for (;;) {
        size_t z = q;
        while (is_digit(r, z) || capital(r, z))
            ++z;
        if (z == q || is_word(r, z))
            break;
        for (i = q, w = 0; i < z; ++i)
            w += (size_t)is_digit(r, i);
        /* a word in capitals after the code: ISBN 978 … USA */
        if (groups && !w && z - q > 3)
            break;
        digits += w;
        letters += z - q - w;
        ++groups;
        end = z;
        if ((starts(r, z, "-") || starts(r, z, "/") || starts(r, z, ".")) && (is_digit(r, z + 1) || capital(r, z + 1)))
            q = z + 1;
        else if (eu_space(r->t, r->n, z) && run(r, skip(r, z)) >= 2 && !is_word(r, skip(r, z) + run(r, skip(r, z))) && !(run(r, skip(r, z)) < 3 && starts(r, skip(r, z) + run(r, skip(r, z)), ".")))
            q = skip(r, z);
        else if (iban && eu_space(r->t, r->n, z) && is_digit(r, skip(r, z)))
            q = skip(r, z);
        else
            break;
    }
    if (!digits || is_word(r, end) || (starts(r, end, ",") && is_digit(r, end + 1)) || starts(r, end, ":"))
        return 0;
    if (groups == 1 && !letters && digits < 4 && r->t[r->p] != '0')
        return 0;
    if (letters > 8 && !iban)
        return 0;
    for (q = r->p; q < end;)
        if ((w = run(r, q)) != 0) {
            if (w <= 2 && groups == 1 && letters && r->t[q] != '0')
                add(r, "n%.*ss", (int)w, r->t + q);
            else
                add(r, "d%.*s", (int)w, r->t + q);
            q += w;
        } else {
            if (capital(r, q))
                add(r, "l%c", r->t[q]);
            ++q;
        }
    return end;
}
/* HH-KL 2093, LH 1178, B 12, E04 stay with the shared readers but for the pairs of digits */
static size_t plate_form(de_t *r) {
    size_t q = r->p, a, b, w, s;
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-/._@", r->t[r->p - 1])))
        return 0;
    for (a = 0; a < 4 && capital(r, q + a); ++a)
        ;
    if (!a || a > 3)
        return 0;
    if (starts(r, q + a, "-") || (starts(r, q + a, " ") && cued(r, r->p, "plate"))) {
        for (b = 0; b < 3 && capital(r, q + a + 1 + b); ++b)
            ;
        s = q + a + 1 + b;
        if (b && b < 3 && (starts(r, s, " ") || starts(r, s, "-") || is_digit(r, s))) {
            s += (size_t)!is_digit(r, s);
            w = run(r, s);
            if (w && w <= 4 && r->t[s] != '0' && (!is_word(r, s + w) || ((r->t[s + w] == 'E' || r->t[s + w] == 'H') && !is_word(r, s + w + 1))) &&
                !(starts(r, s + w, ",") && is_digit(r, s + w + 1))) {
                add(r, "l%.*s", (int)a, r->t + q);
                add(r, "l%.*s", (int)b, r->t + q + a + 1);
                put_pairs(r, s, w);
                if (is_word(r, s + w)) {
                    add(r, "l%c", r->t[s + w]);
                    ++w;
                }
                return s + w;
            }
        }
    }
    /* LH 1178 */
    if (a == 2 && starts(r, q + 2, " ") && (w = run(r, q + 3)) >= 3 && w <= 4 && !is_word(r, q + 3 + w) && !starts(r, q + 3 + w, ".") && !starts(r, q + 3 + w, ",") &&
        cued(r, r->p, "flight")) {
        add(r, "l%.2s", r->t + q);
        put_pairs(r, q + 3, w);
        return q + 3 + w;
    }
    return 0;
}

/* ---- maths ---- */

static size_t power_at(const de_t *r, size_t q, unsigned *power, int *negative) {
    static const char *const signs[] = {"\xe2\x81\xb0", "\xc2\xb9", "\xc2\xb2", "\xc2\xb3", "\xe2\x81\xb4", "\xe2\x81\xb5", "\xe2\x81\xb6", "\xe2\x81\xb7", "\xe2\x81\xb8", "\xe2\x81\xb9"};
    size_t i, z = q, count = 0;
    *power = 0;
    *negative = 0;
    if (starts(r, z, "^")) {
        size_t w;
        *negative = starts(r, z + 1, "-");
        z += 1 + (size_t)*negative;
        w = run(r, z);
        *power = value(r, z, w);
        return w && w < 4 ? z + w : 0;
    }
    if (starts(r, z, "\xe2\x81\xbb")) {
        *negative = 1;
        z += 3;
    }
    for (;;) {
        for (i = 0; i < 10 && !starts(r, z, signs[i]); ++i)
            ;
        if (i == 10)
            break;
        *power = *power * 10 + (unsigned)i;
        z += strlen(signs[i]);
        ++count;
    }
    return count ? z : 0;
}
static size_t operand(de_t *r, size_t q, int *power_seen) {
    eu_number_t a;
    unsigned power, over, under;
    int negative, letters = 0;
    size_t z, end;
    if (starts(r, q, "\xe2\x88\x9a")) {
        add(r, "wroot");
        q += 3;
        *power_seen = 1;
    }
    if (dash(r, q) && (is_digit(r, q + dash(r, q)) || is_word(r, q + dash(r, q)))) {
        add(r, "wminus");
        q += dash(r, q);
    }
    if (starts(r, q, "\xcf\x80")) {
        add(r, "wpi");
        end = q + 2;
        letters = 1;
    } else if ((z = vulgar(r, q, &over, &under)) != 0) {
        add(r, "q%u/%us-", over, under);
        return z;
    } else if (eu_count(r->l, r->e, r->t, r->n, q, &a)) {
        if (!power_at(r, a.end, &power, &negative) && (z = amount(r, &a, NULL)) != 0)
            return z;
        put_number(r, &a, 's');
        end = a.end;
        /* 2x, 3a */
        if (end < r->n && eu_alpha(r->t[end]) && !is_word(r, end + 1) && !is_digit(r, end + 1)) {
            add(r, "l%c", r->t[end]);
            ++end;
            letters = 1;
        }
    } else if (q < r->n && eu_alpha(r->t[q]) && !is_word(r, q + 1) && !is_digit(r, q + 1)) {
        add(r, "l%c", r->t[q]);
        end = q + 1;
        letters = 1;
    } else if (q + 1 < r->n && eu_alpha(r->t[q]) && eu_alpha(r->t[q + 1]) && !is_word(r, q + 2) && power_at(r, q + 2, &power, &negative)) {
        add(r, "l%.2s", r->t + q);
        end = q + 2;
        letters = 1;
    } else
        return 0;
    if ((z = power_at(r, end, &power, &negative)) != 0) {
        *power_seen = 1;
        if (!negative && power == 2 && letters)
            add(r, "wsquared");
        else {
            add(r, "wpower");
            if (negative)
                add(r, "wminus");
            add(r, "n%us", power);
        }
        end = z;
    }
    return end;
}
static size_t maths_form(de_t *r) {
    static const struct { const char *s, *word; int kind; } ops[] = {
        {"<=", "at_most", 2}, {">=", "at_least", 2}, {"!=", "not_equal", 2}, {"=", "equals", 2}, {"\xe2\x89\xa0", "not_equal", 2}, {"\xe2\x89\xa4", "at_most", 2}, {"\xe2\x89\xa5", "at_least", 2}, {"<", "less", 2}, {">", "greater", 2},
        {"\xe2\x89\x88", "about_equal", 2}, {"+", "plus", 1}, {"\xc3\x97", "times", 1}, {"\xc2\xb7", "times", 1}, {"\xe2\x8b\x85", "times", 1}, {"*", "times", 1}, {"\xc3\xb7", "divided", 1}, {"\xc2\xb1", "plus_minus", 1},
        {"x", "times", 1}, {"-", "minus", 0}, {"\xe2\x88\x92", "minus", 0}, {"\xe2\x80\x93", "minus", 0}, {":", "divided", 0}, {"/", "divided", 0}};
    size_t q, end = 0, i, count = 0, w, s;
    int strong = 0, relation = 0, power = 0;
    if (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-/._@#", r->t[r->p - 1])))
        return 0;
    if (!(q = operand(r, r->p, &power)))
        return 0;
    for (;;) {
        size_t used = r->used;
        int spaced;
        end = q;
        s = skip(r, q);
        spaced = s > q;
        for (i = 0; i < sizeof(ops) / sizeof(*ops) && !starts(r, s, ops[i].s); ++i)
            ;
        if (i == sizeof(ops) / sizeof(*ops))
            break;
        w = s + strlen(ops[i].s);
        if ((!ops[i].kind && !(spaced && eu_space(r->t, r->n, w))) || (*ops[i].s == 'x' && !is_digit(r, skip(r, w))) ||
            (*ops[i].s == '+' && !is_digit(r, skip(r, w)) && !(eu_space(r->t, r->n, w) && spaced)))
            break;
        add(r, "w%s", ops[i].word);
        if (!(q = operand(r, skip(r, w), &power)) || r->bad) {
            r->bad = 0;
            reset(r, used);
            break;
        }
        ++count;
        strong |= ops[i].kind == 1;
        relation |= ops[i].kind == 2;
    }
    if (is_word(r, end) || is_digit(r, end))
        return 0;
    return relation || (power && !count) || (count && strong) ? end : 0;
}
static size_t size_form(de_t *r) {
    /* 30 x 20 cm, 60 × 40 × 50 cm, 4 x 100 m */
    eu_number_t a;
    size_t q = r->p, count = 0, end = 0, z;
    char key[20], per[20];
    for (;;) {
        if (!eu_count(r->l, r->e, r->t, r->n, q, &a) || count > 3)
            return 0;
        end = a.end;
        q = skip(r, end);
        z = starts(r, q, "\xc3\x97") ? 2 : starts(r, q, "x") ? 1 : 0;
        if (!z || !is_digit(r, skip(r, q + z)))
            break;
        put_number(r, &a, 's');
        add(r, "wtimes");
        ++count;
        q = skip(r, q + z);
    }
    if (!count || is_word(r, end) || starts(r, skip(r, end), "="))
        return 0;
    if (unit_at(r, end, key, sizeof(key), per, sizeof(per)) && (z = amount(r, &a, NULL)) != 0)
        return z;
    put_number(r, &a, 's');
    return end;
}

/* ---- numbers inside words ---- */

/* 10%ige, 98,5-prozentiger, 4-köpfig, 3-mal, 90er, 16- bis 18-Jährige, 3-Zimmer-Wohnung, 3x täglich */
static size_t compound_form(de_t *r) {
    eu_number_t a;
    char number[120], w[WORD], whole[120 + WORD * 3], form = 'c';
    size_t q, end, hyphen;
    const char *middle = "";
    int noun;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.zero_led)
        return 0;
    q = a.end;
    /* 3x täglich */
    if ((starts(r, q, "x") || starts(r, q, "\xc3\x97")) && !a.mark && !is_word(r, q + 1) && !is_digit(r, skip(r, q + (r->t[q] == 'x' ? 1 : 2)))) {
        text_number(r, a.whole, strlen(a.whole), 'c', number, sizeof(number));
        add(r, "t%smal", number);
        return q + (r->t[q] == 'x' ? 1 : 2);
    }
    /* 5-%-Hürde */
    if (starts(r, q, "-%-") && is_word(r, q + 3)) {
        put_comma(r, &a, 's');
        add(r, "wpercent");
        return q + 2;
    }
    /* 100e von Menschen, zu 1000en */
    if (!a.mark && (!strcmp(a.whole, "100") || !strcmp(a.whole, "1000")) && starts(r, q, "e") && (!is_word(r, q + 1) || ((starts(r, q, "en") || starts(r, q, "er")) && !is_word(r, q + 2)))) {
        add(r, "t%s%s", a.whole[3] ? "Tausend" : "Hundert", !is_word(r, q + 1) ? "e" : starts(r, q, "en") ? "en" : "er");
        return q + (is_word(r, q + 1) ? 2 : 1);
    }
    if (starts(r, skip(r, q), "%")) {
        size_t s = skip(r, q) + 1;
        s += starts(r, s, "-") || starts(r, s, "\xe2\x80\x91") ? dash(r, s) : 0;
        if (!starts(r, s, "ig"))
            return 0;
        q = s;
        middle = "prozent";
        hyphen = 0;
    } else {
        hyphen = dash(r, q) != 3 || starts(r, q, "\xe2\x80\x91") ? dash(r, q) : 0;
        q += hyphen;
    }
    if (!is_word(r, q))
        return 0;
    end = eu_word(r->t, r->n, q, w, WORD);
    if (!*w)
        return 0;
    noun = upper(r, q);
    if (!*middle && !hyphen) {
        size_t n = strlen(w);
        /* 90er, 1920er, 10fach, 3mal */
        if (noun || !(!strcmp(w, "er") || !strcmp(w, "ern") || !strcmp(w, "ers") || !strcmp(w, "fach") || !strcmp(w, "mal") || !strcmp(w, "fache") || !strcmp(w, "stel") ||
                      (n > 5 && cue(r, w, "joined"))))
            return 0;
    }
    if (hyphen) {
        char key[20];
        size_t u = key_at(r, "eu_unit", q, 6, key, sizeof(key));
        noun_t name;
        if (u && strcmp(key, "Zi.") && starts(r, q + u, "-") && upper(r, q + u + 1) && noun_row(r, "eu_unit", key, 0, &name)) {
            put_comma(r, &a, 'm');
            add(r, "t%s", name.one);
            return q + u;
        }
    }
    if (hyphen && noun && !cue(r, w, "joined")) {
        /* 3-Zi.-Whg., 3-Zimmer-Wohnung */
        if (!a.mark && (!strcmp(w, "zi") || !strcmp(w, "zimmer"))) {
            size_t z = end + starts(r, end, ".");
            if (starts(r, z, "-") && (starts(r, z + 1, "Whg.") || starts(r, z + 1, "Wohnung"))) {
                size_t tail = starts(r, z + 1, "Whg.") ? 4 : 7;
                text_number(r, a.whole, strlen(a.whole), 'c', number, sizeof(number));
                if (number[0] >= 'a' && number[0] <= 'z')
                    number[0] = (char)(number[0] - 32);
                if (tail == 7 && is_word(r, z + 8)) { /* Wohnungen */
                    char rest[WORD];
                    size_t stop = eu_word(r->t, r->n, z + 1, rest, WORD);
                    add(r, "t%szimmer%s", number, rest);
                    return stop;
                }
                add(r, "t%szimmerwohnung", number);
                return z + 1 + tail;
            }
        }
        /* 5-Euro-Schein: the number, then the word as it stands */
        if (is_one(&a))
            add(r, "tEin");
        else
            put_number(r, &a, 's');
        return a.end;
    }
    if (hyphen && !noun && !cue(r, w, "joined") && !in(w, " er ern mal fach ")) {
        /* 16- bis: a dangling hyphen is no compound */
        return 0;
    }
    if (a.mark) {
        /* achtundneunzig Komma fünfprozentiger */
        size_t i;
        char last[40];
        add(r, "n%ss", a.whole);
        add(r, "wcomma");
        for (i = 0; a.part[i + 1]; ++i)
            add(r, "d%c", a.part[i]);
        text_number(r, a.part + i, 1, 'c', last, sizeof(last));
        add(r, "t%s%s%.*s", last, middle, (int)(end - q), r->t + q);
        return end;
    }
    if ((!strcmp(w, "er") || !strcmp(w, "ern") || !strcmp(w, "ers"))) {
        unsigned v = eu_value(a.whole, strlen(a.whole));
        if (v == 1)
            form = 's';
        else if (v >= 1100 && v < 2000)
            form = 'y';
    }
    text_number(r, a.whole, strlen(a.whole), form, number, sizeof(number));
    if (*middle || !strncmp(w, "prozent", 7) || !strcmp(w, "fach") || !strcmp(w, "fache") || !strcmp(w, "mal")) {
        /* hundertprozentig, tausendfach */
        if (!strcmp(a.whole, "100") || !strcmp(a.whole, "1000"))
            memmove(number, number + 3, strlen(number + 3) + 1);
    }
    if (noun || (!strncmp(w, "er", 2) && !strcmp(w, "ern")) || (!strcmp(w, "er") && !starts(r, end, " Jahre") && !starts(r, end, "-") && strlen(a.whole) == 2))
        if (number[0] >= 'a' && number[0] <= 'z')
            number[0] = (char)(number[0] - 32);
    if (!*number)
        return 0;
    if (noun) {
        char low[WORD * 2];
        snprintf(low, sizeof(low), "%s", w);
        snprintf(whole, sizeof(whole), "%s%s%s", number, middle, low);
    } else
        snprintf(whole, sizeof(whole), "%s%s%.*s", number, middle, (int)(end - q), r->t + q);
    add(r, "t%s", whole);
    return end;
}

/* ---- ranges ---- */

static int year_like(const eu_number_t *a) {
    return !a->mark && !a->grouped && strlen(a->whole) == 4 && a->whole[0] == '1' && a->whole[1] != '0';
}
static size_t range_form(de_t *r) {
    eu_number_t a, b;
    size_t q, d, z, s, at;
    char w[WORD], g;
    int years, spaced;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a) || a.zero_led)
        return 0;
    q = a.end;
    /* 10 %–15 %, 20 €–30 €: the sign is said once */
    z = skip(r, q);
    if (starts(r, z, "%") && span(r, z + 1) && is_digit(r, z + 1 + span(r, z + 1)))
        q = z + 1;
    else if (starts(r, z, "\xe2\x82\xac") && span(r, skip(r, z + 3)) && is_digit(r, skip(r, skip(r, z + 3) + span(r, skip(r, z + 3)))))
        q = skip(r, z + 3);
    s = skip(r, q);
    spaced = s > q;
    if (!(d = span(r, s)) || (spaced && !eu_space(r->t, r->n, s + d)))
        return 0;
    s = skip(r, s + d);
    if (!eu_count(r->l, r->e, r->t, r->n, s, &b) || b.zero_led)
        return 0;
    if (!strcmp(a.whole, b.whole) && !a.mark && !b.mark)
        return 0;
    if (span(r, b.end) && is_digit(r, b.end + span(r, b.end))) {
        /* 4-4-2 */
        size_t p = r->p, count = 0;
        for (;;) {
            if (run(r, p) != 1)
                return 0;
            add(r, "n%cs", r->t[p]);
            ++count;
            p += 1;
            if (!starts(r, p, "-"))
                return count > 2 && !is_word(r, p) ? p : 0;
            ++p;
        }
    }
    if (starts(r, b.end, "/") || (starts(r, b.end, ":") && is_digit(r, b.end + 1)))
        return 0;
    years = year_like(&a) && year_like(&b);
    if (years) {
        add(r, "n%sy", a.whole);
        add(r, "wto");
        add(r, "n%sy", b.whole);
        return b.end;
    }
    /* 1998–99 */
    if (year_like(&a) && strlen(b.whole) == 2 && !b.mark && eu_value(b.whole, 2) > eu_value(a.whole + 2, 2)) {
        add(r, "n%sy", a.whole);
        add(r, "wto");
        add(r, "n%ss", b.whole);
        return b.end;
    }
    {
        char key[20], per[20];
        g = noun_after(r, b.end, &at, w, NULL);
        put_comma(r, &a, is_one(&a) && !cued(r, r->p, "label") && (at || starts(r, skip(r, b.end), "%") || unit_at(r, b.end, key, sizeof(key), per, sizeof(per))) ? 'm' : 's');
    }
    add(r, "wto");
    {
        /* 2-3-mal, 16-18-jährig */
        size_t p = r->p, used = r->used;
        r->p = s;
        z = 0;
        if (span(r, b.end) || is_word(r, b.end))
            z = compound_form(r);
        r->p = p;
        if (z)
            return z;
        reset(r, used);
    }
    if ((z = amount(r, &b, NULL)) != 0)
        return z;
    (void)g;
    put_comma(r, &b, 's');
    return b.end;
}

/* ---- a number on its own ---- */

/* von 1933 bis 1937 Mitglied, zwischen 1949 und 1955 Abgeordneter, ab 1962 Leiter, war 1891 Mitbegründer:
   a year before a noun that is no amount of it. */
static int year_before_noun(const de_t *r, size_t p, const char *noun) {
    char w[WORD];
    size_t b, n = strlen(noun), s;
    int pair = 0;
    if (cue(r, noun, "counted_noun") || cue(r, noun, "measure") || (known_plural(r, noun) && !cue(r, noun, "office")))
        return 0;
    b = before(r, p, w);
    s = b;
    if (in(w, " bis und ") && s > 5 && r->t[s - 1] == ' ' && eu_digit(r->t[s - 2]) && eu_digit(r->t[s - 5]) && (s == 5 || !eu_digit(r->t[s - 6]))) {
        char first[WORD];
        (void)before(r, s - 5, first);
        pair = in(first, " von zwischen ab seit in jahren (") || r->t[s - 6] == '(';
    }
    if (pair || in(w, " seit ab bis zwischen "))
        return 1;
    if (n > 2 && (!strcmp(noun + n - 2, "er") || !strcmp(noun + n - 2, "en") || !strcmp(noun + n - 2, "el") || !strcmp(noun + n - 2, "in")))
        return in(w, " war wurde wird ist als und dann er sie danach ") && cue(r, noun, "office");
    return singular_gender(r, noun) != 0;
}

static size_t number_form(de_t *r) {
    eu_number_t a;
    size_t n, at = 0, z, end;
    char w[WORD], prev[WORD], adjective[4], g;
    int label;
    if (!eu_count(r->l, r->e, r->t, r->n, r->p, &a))
        return 0;
    n = strlen(a.whole);
    label = cued(r, r->p, "label");
    /* 2.4.1, 192.168.0.1, Kapitel 2.3, Version 3.10 */
    if (a.mark == '.' || (a.grouped && cued(r, r->p, "version")) || (a.end + 1 < r->n && r->t[a.end] == '.' && is_digit(r, a.end + 1))) {
        size_t q = r->p, dots = 0, stop;
        for (stop = q; is_digit(r, stop) || (starts(r, stop, ".") && is_digit(r, stop + 1)); ++stop)
            dots += r->t[stop] == '.';
        if (dots > 1 || label || cued(r, r->p, "version") || (a.mark == '.' && (!a.grouped))) {
            if (is_word(r, stop) && dots < 2)
                return 0;
            while (q < stop) {
                size_t v = run(r, q);
                if (!v) {
                    add(r, "wdot");
                    ++q;
                    continue;
                }
                if (v > 1 && r->t[q] == '0')
                    add(r, "d%.*s", (int)v, r->t + q);
                else
                    add(r, "n%.*ss", (int)v, r->t + q);
                q += v;
            }
            return stop;
        }
    }
    if (a.mark == ',' && !a.zero_led && n < 4 && r->t[a.end - 1] != '0' && eu_value(a.part, strlen(a.part)) < 177 && cued(r, r->p, "bible")) {
        /* Johannes 3,16 */
        add(r, "n%ss", a.whole);
        add(r, "tVers");
        add(r, "n%us", eu_value(a.part, strlen(a.part)));
        return a.end;
    }
    if (a.mark) {
        put_number(r, &a, 's');
        return a.end;
    }
    /* Puls 72/min, 3/Tag */
    if (starts(r, a.end, "/") && is_word(r, a.end + 1)) {
        put_number(r, &a, 's');
        if ((z = per_at(r, a.end)) > a.end + 1 && !is_digit(r, z))
            return z;
        reset(r, 0);
    }
    /* 3:1, 1:25.000, 16:9 */
    if (starts(r, a.end, ":") && is_digit(r, a.end + 1)) {
        eu_number_t b;
        if (eu_count(r->l, r->e, r->t, r->n, a.end + 1, &b) && !is_word(r, b.end)) {
            put_number(r, &a, 's');
            add(r, "wratio");
            put_number(r, &b, 's');
            return b.end;
        }
    }
    /* 7b, 23a, 5G, 3D, 4K, 2x */
    if (is_word(r, a.end) && !a.grouped) {
        size_t letters = 0;
        end = a.end;
        while (end < r->n && eu_alpha(r->t[end]) && letters < 3)
            ++end, ++letters;
        if (letters && letters < 3 && !is_word(r, end) && !is_digit(r, end) && (letters == 1 || (capital(r, a.end) && capital(r, a.end + 1)))) {
            if (a.zero_led)
                add(r, "d%s", a.whole);
            else
                add(r, "n%ss", a.whole);
            add(r, "l%.*s", (int)letters, r->t + a.end);
            return end;
        }
        /* 3H2B: several turns */
        for (end = r->p; is_digit(r, end) || capital(r, end); ++end)
            ;
        if (end > a.end && !is_word(r, end)) {
            size_t q;
            for (q = r->p; q < end; ++q)
                add(r, is_digit(r, q) ? "d%c" : "l%c", r->t[q]);
            return end;
        }
    }
    if (a.zero_led || n > 15) {
        add(r, "d%s", a.whole);
        return a.end;
    }
    g = noun_after(r, a.end, &at, w, adjective);
    (void)before(r, r->p, prev);
    /* 80331 München: the postal code before a town */
    if (!a.grouped && n == 5 && at && !*adjective && !singular_gender(r, w) && !known_plural(r, w) && ((clause_start(r, r->p) || (r->p >= 2 && r->t[r->p - 2] == ',')) || cued(r, r->p, "postal"))) {
        add(r, "d%s", a.whole);
        return a.end;
    }
    if (!a.grouped && n >= 7 && !at) {
        add(r, "d%s", a.whole);
        return a.end;
    }
    if (is_one(&a)) {
        char form = 's';
        z = eu_word(r->t, r->n, skip(r, a.end), prev, WORD);
        if (in(prev, " bis oder und ") && !label && is_digit(r, skip(r, z))) {
            /* 1 bis 2 Tage, 1 oder 2 Prozent */
            eu_number_t b;
            char key[20], per[20];
            if (eu_count(r->l, r->e, r->t, r->n, skip(r, z), &b) && !b.mark &&
                (noun_after(r, b.end, &at, w, NULL) || at || starts(r, skip(r, b.end), "%") || unit_at(r, b.end, key, sizeof(key), per, sizeof(per)))) {
                add(r, "n1m");
                return a.end;
            }
        }
        z = before(r, r->p, prev);
        if (at && !label && !(*prev && upper(r, z) && !clause_start(r, z) && noun_gender(r, prev))) {
            if (sentence_word(r, w) && !g)
                form = 's';
            else
                form = one_form(r, r->p, g ? g : w[strlen(w) - 1] == 'e' && strncmp(w, "ge", 2) ? 'f' : 'n', adjective);
        }
        /* 1 Uhr is the clock's; 1 von 5 stays eins */
        add(r, "n1%c", form);
        return a.end;
    }
    /* 1974, im Sommer 1816, but 1200 Befragte */
    if (year_like(&a) && !label && (!at || *adjective || !(g || known_plural(r, w)) || cued(r, r->p, "year") || year_before_noun(r, r->p, w))) {
        add(r, "n%sy", a.whole);
        return a.end;
    }
    put_number(r, &a, 's');
    return a.end;
}

/* ---- letters and marks ---- */

static size_t weekday(const de_t *r, size_t p, const char **name, int *dotted) {
    char w[WORD];
    size_t end = eu_word(r->t, r->n, p, w, WORD);
    if (end == p || !upper(r, p) || strlen(w) > 3 || !(*name = eu_res(r->l, r->e, "eu_weekday_abbr", w)))
        return 0;
    *dotted = starts(r, end, ".");
    return end + (size_t)*dotted;
}
/* Mo–Do, Di.-So., Mo/Di, Fr., Sa 10–18 Uhr */
static size_t weekday_form(de_t *r) {
    const char *a, *b;
    int dotted, dotted2;
    size_t end = weekday(r, r->p, &a, &dotted), s, d, e2;
    char w[WORD];
    if (!end || (r->p && (eu_letter_before(r->t, r->p) || r->t[r->p - 1] == '-' || r->t[r->p - 1] == '.')))
        return 0;
    s = skip(r, end);
    d = dash(r, s) ? skip(r, s + dash(r, s)) : 0;
    if (!d && starts(r, end, "/"))
        d = end + 1;
    if (!d && s > end) {
        size_t z = eu_word(r->t, r->n, s, w, WORD);
        if (in(w, " bis und "))
            d = skip(r, z);
        if (d && !weekday(r, d, &b, &dotted2))
            d = 0;
        if (d) {
            add(r, "t%s", a);
            return end;
        }
    }
    if (d && (e2 = weekday(r, d, &b, &dotted2)) != 0 && !is_word(r, e2)) {
        add(r, "t%s", a);
        add(r, r->t[end] == '/' ? "wand" : "wto");
        add(r, "t%s", b);
        if (dotted2 && stops(r, e2))
            add(r, ".");
        return e2;
    }
    {
        size_t digit = starts(r, end, ",") ? skip(r, end + 1) : s;
        int after = is_digit(r, digit) && digit > end, prep = eu_before(r->t, r->p, "am|ab|bis|vom|zum|jeden|von|und|den");
        int listed = 0;
        time_t_ c;
        size_t z = end;
        /* Mo, Di und Do */
        if (starts(r, z, ","))
            z = skip(r, z + 1);
        else if (in(w, " und oder "))
            z = skip(r, eu_word(r->t, r->n, s, w, WORD));
        if (z > end && weekday(r, z, &b, &dotted2))
            listed = 1;
        z = r->p;
        while (z && strchr(" ,", r->t[z - 1]))
            --z;
        if (z && z < r->p) {
            char near[WORD];
            size_t k = eu_word_before(r->t, z, near, WORD);
            if (in(near, " und oder ")) {
                while (k && r->t[k - 1] == ' ')
                    --k;
                k -= (size_t)(k && r->t[k - 1] == '.');
                k = eu_word_before(r->t, k, near, WORD);
            }
            listed |= upper(r, k) && strlen(near) == 2 && eu_res(r->l, r->e, "eu_weekday_abbr", near) != NULL;
        }
        if ((dotted && (after || prep || starts(r, end, ",") || starts(r, end, ":") || starts(r, end, ")")) && !(s > end && upper(r, s) && !after && !strcmp(a, "Freitag") && !eu_before(r->t, r->p, "am|ab|bis|vom|zum|jeden"))) || listed ||
            (!dotted && after && clock_at(r, digit, &c) && (c.written || uhr(r, c.end) || dash(r, skip(r, c.end)) || (starts(r, c.end, ".") && digit > end))) ||
            (!dotted && prep && cue(r, "sa", "weekday_short") && 0)) {
            add(r, "t%s", a);
            if (dotted && ended(r, end))
                add(r, ".");
            return end;
        }
    }
    return 0;
}
/* Okt. 2024, 12. Okt., Okt.–Apr., im Jan. und Feb. */
static size_t month_form(de_t *r) {
    size_t end, s, d, e2, b, p = r->p;
    char w[WORD];
    unsigned m = month_name(r, p, &end), m2;
    int dated;
    if (!m || (p && (eu_letter_before(r->t, p) || r->t[p - 1] == '-')))
        return 0;
    if (r->t[end - 1] != '.' && !is_digit(r, skip(r, end)) && !dash(r, end)) {
        /* 12. Okt 2024 needs its number; full names stay */
        return 0;
    }
    eu_word(r->t, r->n, p, w, WORD);
    if (!eu_res(r->l, r->e, "eu_month_abbr", w))
        return 0;
    s = skip(r, end);
    d = dash(r, s) ? skip(r, s + dash(r, s)) : starts(r, end, "/") ? end + 1 : 0;
    if (d && (m2 = month_name(r, d, &e2)) != 0) {
        add(r, "m%u", m);
        add(r, r->t[end] == '/' ? "wand" : "wto");
        add(r, "m%u", m2);
        if (r->t[e2 - 1] == '.' && stops(r, e2))
            add(r, ".");
        return e2;
    }
    b = before(r, p, w);
    dated = (is_digit(r, s) && s > end) || (p >= 2 && r->t[p - 1] == ' ' && r->t[p - 2] == '.') || in(w, " im in seit ab ende anfang mitte bis vom zum von und oder ") ||
            (p && eu_digit(r->t[p - 1]));
    (void)b;
    if (!dated)
        return 0;
    add(r, "m%u", m);
    if (r->t[end - 1] == '.' && stops(r, end))
        add(r, ".");
    return end;
}
/* Ludwig XIV. der Vierzehnte, Friedrichs II. des Zweiten, im II. Weltkrieg, Kapitel IV */
static size_t roman_form(de_t *r) {
    size_t end, b, q, at, stop;
    unsigned v = eu_roman(r->t, r->n, r->p, &end);
    char name[WORD], w[WORD], g = 0, kind;
    int dotted, listed = 0, genitive = 0;
    size_t width = end - r->p;
    const char *row;
    if (!v || (r->p && (eu_letter_before(r->t, r->p) || eu_digit(r->t[r->p - 1]) || strchr("-./&", r->t[r->p - 1]))))
        return 0;
    dotted = starts(r, end, ".") && !is_word(r, end + 1) && !is_digit(r, end + 1);
    if (starts(r, end, "-") || starts(r, end, "&"))
        return 0;
    b = before(r, r->p, name);
    if (b < r->p && r->p && r->t[r->p - 1] == ' ') {
        size_t n = strlen(name);
        row = eu_res(r->l, r->e, "eu_word", (snprintf(w, sizeof(w), "ruler.%.30s", name), w));
        if (!row && n > 2 && name[n - 1] == 's') {
            name[n - 1] = 0;
            row = eu_res(r->l, r->e, "eu_word", (snprintf(w, sizeof(w), "ruler.%.30s", name), w));
            genitive = row != NULL;
            name[n - 1] = 's';
        }
        if (row && upper(r, b)) {
            listed = 1;
            g = *row;
        }
    }
    if (cued(r, r->p, "roman_label") || (in(name, " und bis ") && (stop = before(r, b, w)) < b && 0)) {
        add(r, "n%us", v);
        if (dotted && !stops(r, end) && !(skip(r, end + 1) > end + 1 && upper(r, skip(r, end + 1))))
            return end;
        return end;
    }
    /* Teile I und II, Bände I bis III, Kapitel II, III */
    if (in(name, " und bis oder ") || (r->p >= 2 && r->t[r->p - 2] == ',')) {
        size_t c = in(name, " und bis oder ") ? b : r->p - 1;
        while (c && strchr(" ,", r->t[c - 1]))
            --c;
        for (q = c; q && strchr("IVXLCDM", r->t[q - 1]) && r->t[q - 1]; --q)
            ;
        if (q < c && cued(r, q, "roman_label")) {
            add(r, "n%us", v);
            return end;
        }
    }
    if (listed) {
        /* the case of the name: genitive by its s, else by the preposition before it and its title */
        char form = 'E';
        const char *article = g == 'f' ? "die" : "der";
        size_t c = b, turn;
        if (genitive) {
            article = g == 'f' ? "der" : "des";
            form = 'N';
        } else
            for (turn = 0; turn < 3; ++turn) {
                size_t back = before(r, c, w);
                if (back == c)
                    break;
                if (in(w, " von vom zu unter mit bei nach seit aus vor neben zum beim gegen\xc3\xbc" "ber ")) {
                    article = g == 'f' ? "der" : "dem";
                    form = 'N';
                    break;
                }
                if (in(w, " f\xc3\xbcr gegen durch ohne um \xc3\xbc" "ber an auf ")) {
                    article = g == 'f' ? "die" : "den";
                    form = g == 'f' ? 'E' : 'N';
                    break;
                }
                if (in(w, " kaisers k\xc3\xb6nigs papstes zaren ")) {
                    article = "des";
                    form = 'N';
                    break;
                }
                if (!upper(r, back) && !in(w, " dem den der des kaiser k\xc3\xb6nig papst "))
                    break;
                c = back;
            }
        add(r, "t%s", article);
        add(r, "o%u%c", v, form);
        if (dotted && ended(r, end + 1))
            add(r, ".");
        return end + (size_t)dotted;
    }
    if (dotted) {
        kind = noun_after(r, end + 1, &at, w, NULL);
        if (at && (kind || eu_before(r->t, r->p, "im|am|zum|vom|der|die|das|den|dem|des|zur|beim"))) {
            char form = ending(r, r->p, kind, 0);
            if (!strcmp(w, "weltkrieg") || !strcmp(w, "weltkrieges") || !strcmp(w, "weltkriegs"))
                form = (char)(form - 32);
            add(r, "o%u%c", v, form);
            return end + 1;
        }
    }
    if (width >= 4 && v >= 1000 && v <= 2100) {
        add(r, "n%uy", v);
        return end;
    }
    /* Hartz IV, Rocky II; not Malcolm X, Größe L, MI */
    if (width > 1 && strspn(r->t + r->p, "IVX") >= width && b < r->p && upper(r, b) && !clause_start(r, b) && strlen(name) > 3) {
        add(r, "n%us", v);
        return end;
    }
    if (width > 1 && strspn(r->t + r->p, "IVX") >= width && b < r->p && upper(r, b) && strlen(name) > 3 && v < 40) {
        add(r, "n%us", v);
        return end;
    }
    return 0;
}
/* EUR 129,00, € 49, CHF 185.–, $5 Mio. */
static size_t currency_first(de_t *r) {
    char code[12];
    size_t q, z, p = r->p;
    eu_number_t a;
    if (p && (eu_letter_before(r->t, p) || eu_digit(r->t[p - 1])))
        return 0;
    if (!(q = currency_at(r, p, code, sizeof(code))) || eu_space(r->t, r->n, p))
        return 0;
    /* the words Euro, Dollar stand behind their number */
    if (r->t[p + 1] >= 'a' && r->t[p + 1] <= 'z')
        return 0;
    z = skip(r, q);
    if (!is_digit(r, z)) {
        if (is_word(r, p) && !starts(r, q, "/"))
            return 0;
        add(r, "c%s.2", code);
        return per_at(r, q);
    }
    r->p = z;
    z = round_price(r, code);
    if (!z && eu_count(r->l, r->e, r->t, r->n, r->p, &a)) {
        eu_money_commas(r->l, r->e, code, &a);
        if (!(z = amount(r, &a, code))) {
            put_money(r, &a, code);
            z = per_at(r, a.end);
        }
    }
    r->p = p;
    return z;
}
/* § 433, §§ 5–7 */
static size_t section_form(de_t *r) {
    size_t q = r->p;
    int many = 0;
    if (!starts(r, q, "\xc2\xa7"))
        return 0;
    q += 2;
    if (starts(r, q, "\xc2\xa7"))
        many = 1, q += 2;
    add(r, many ? "wsections" : "wsection");
    return q;
}
static size_t mark_form(de_t *r) {
    static const struct { const char *s, *word; } ops[] = {
        {"<=", "at_most"}, {">=", "at_least"}, {"!=", "not_equal"}, {"\xe2\x89\xa5", "at_least"}, {"\xe2\x89\xa4", "at_most"}, {"\xe2\x89\xa0", "not_equal"}, {"\xe2\x89\x88", "about"}, {"~", "about"}, {">", "greater"}, {"<", "less"},
        {"\xc3\x98", "average"}, {"\xe2\x8c\x80", "average"}, {"=", "equals"}, {"\xc2\xb1", "plus_minus"}, {"\xc3\x97", "times"}, {"\xc3\xb7", "divided"}};
    size_t p = r->p, i, d, z;
    eu_number_t a;
    char w[WORD];
    int free_left = !p || strchr(" (\n\"[/:", r->t[p - 1]) || (r->t[p - 1] == '.' && starts(r, p, "+")) || (p >= 3 && !memcmp(r->t + p - 3, "\xe2\x80\x9e", 3)) || (p >= 2 && eu_space(r->t, r->n, p - 2) == 2) ||
                    (p >= 3 && eu_space(r->t, r->n, p - 3) == 3);
    if ((z = section_form(r)) != 0)
        return z;
    /* (* 1972 in Ulm), (* um 1880), († 3. Mai 2010 in Bonn), (* 04.07.1965) */
    if ((starts(r, p, "*") && life_mark(r, p + 1)) || starts(r, p, "\xe2\x80\xa0")) {
        int born = r->t[p] == '*';
        size_t q = skip(r, p + (born ? 1 : 3)), digits = run(r, q), month_end;
        date_t_ day;
        (void)eu_word(r->t, r->n, q, w, WORD);
        if ((digits && digits <= 2 && starts(r, q + digits, ".") && month_name(r, skip(r, q + digits + 1), &month_end)) || (digits && digits <= 2 && date_at(r, q, &day))) {
            add(r, born ? "tgeboren am" : "tgestorben am");
            return p + (born ? 1 : 3);
        }
        if (digits == 4 || (born && (in(w, " um vor nach in im zwischen ") || month_name(r, q, &month_end)))) {
            add(r, born ? "tgeboren" : "tgestorben");
            return p + (born ? 1 : 3);
        }
    }
    /* −8 °C, +14, ±0,5 */
    d = dash(r, p);
    if ((d || starts(r, p, "+")) && free_left && is_digit(r, p + (d ? d : 1))) {
        size_t q = p + (d ? d : 1);
        /* 5 -3: an operator's */
        add(r, d ? "wminus" : "wplus");
        if (!eu_count(r->l, r->e, r->t, r->n, q, &a))
            return 0;
        if (is_digit(r, q)) {
            size_t used = r->used;
            r->p = q;
            z = range_form(r);
            if (!z) {
                reset(r, used);
                z = compound_form(r);
            }
            r->p = p;
            if (z)
                return z;
            reset(r, used);
        }
        r->p = p;
        if ((z = amount(r, &a, NULL)) != 0)
            return z;
        if (is_one(&a)) {
            size_t at;
            char g = noun_after(r, a.end, &at, w, NULL);
            add(r, "n1%c", at ? one_form(r, p, g, NULL) : 's');
        } else
            put_number(r, &a, 's');
        return a.end;
    }
    if (d && free_left) {
        /* -€5 */
        char code[12];
        if (currency_at(r, p + d, code, sizeof(code)) && !eu_space(r->t, r->n, p + d)) {
            add(r, "wminus");
            r->p = p + d;
            z = currency_first(r);
            r->p = p;
            return z;
        }
        return 0;
    }
    /* Strg + S */
    if (starts(r, p, "+") && p && r->t[p - 1] == ' ' && starts(r, p + 1, " ")) {
        add(r, "wplus");
        return p + 1;
    }
    /* Strg+C */
    if (starts(r, p, "+") && p && capital(r, p + 1) && !is_word(r, p + 2)) {
        eu_word_before(r->t, p, w, WORD);
        if (in(w, " strg alt umschalt ctrl cmd shift ")) {
            add(r, "wplus");
            add(r, "l%c", r->t[p + 1]);
            return p + 2;
        }
    }
    if (starts(r, p, "+") && p && (eu_letter_before(r->t, p) || eu_digit(r->t[p - 1])) && !is_word(r, p + 1) && !starts(r, p + 1, "+")) {
        /* 18+ */
        add(r, "wplus");
        return p + 1;
    }
    if (starts(r, p, "#") && is_digit(r, p + 1)) {
        add(r, "wnumber");
        return p + 1;
    }
    if (starts(r, p, "&") && p && r->t[p - 1] == ' ' && eu_space(r->t, r->n, p + 1)) {
        add(r, "wand");
        return p + 1;
    }
    for (i = 0; i < sizeof(ops) / sizeof(*ops); ++i)
        if (starts(r, p, ops[i].s)) {
            z = p + strlen(ops[i].s);
            if (strchr("<>=~", *ops[i].s) && !is_digit(r, skip(r, z)) && !(p && r->t[p - 1] == ' ' && eu_space(r->t, r->n, z)))
                return 0;
            /* > 18 über? größer als; a sum in the text keeps gleich */
            add(r, "w%s", ops[i].word);
            return z;
        }
    return 0;
}
/* m², °C, km/h without a number; Bahnhofstr.; sog.; S. 34 */
static size_t word_form(de_t *r) {
    char key[20], per[20], w[WORD];
    size_t p = r->p, q, end, i, n;
    int sign = 0;
    if (p && (eu_letter_before(r->t, p) || eu_digit(r->t[p - 1]) || strchr("@_/", r->t[p - 1])))
        return 0;
    end = eu_word(r->t, r->n, p, w, WORD);
    n = strlen(w);
    /* Bahnhofstr., Goethe-Str. */
    if (n > 5 && !strcmp(w + n - 3, "str") && starts(r, end, ".")) {
        add(r, "t%.*sstra\xc3\x9f" "e", (int)(end - p - 3), r->t + p);
        if (stops(r, end + 1))
            add(r, ".");
        return end + 1;
    }
    /* der sog. Kompromiss */
    if (!strcmp(w, "sog") && starts(r, end, ".")) {
        size_t at;
        char noun[WORD], g = noun_after(r, end + 1, &at, noun, NULL), form = ending(r, p, g, 0);
        add(r, "tsogenannt%s", form == 'n' ? "en" : form == 'r' ? "er" : form == 's' ? "es" : form == 't' ? "em" : "e");
        return end + 1;
    }
    /* S. 34 Seite, § 5 Abs. 2 S. 1 Satz */
    if (!strcmp(w, "s") && r->t[p] == 'S' && starts(r, end, ".") && is_digit(r, skip(r, end + 1))) {
        char near[WORD];
        size_t k = p;
        while (k && strchr(" 0123456789", r->t[k - 1]))
            --k;
        k -= (size_t)(k && r->t[k - 1] == '.');
        eu_word_before(r->t, k, near, WORD);
        add(r, k < p && in(near, " abs absatz ") ? "wclause" : "wpage");
        return end + 1;
    }
    /* Vitamin C, Strg + S */
    if (n == 1 && capital(r, p) && !is_digit(r, end) && !starts(r, end, ".") && !starts(r, end, "&") && !starts(r, end, "-") && cued(r, p, "letter")) {
        add(r, "l%c", r->t[p]);
        return end;
    }
    /* H&M */
    if (n == 1 && capital(r, p) && starts(r, p + 1, "&") && capital(r, p + 2) && !is_word(r, p + 3)) {
        add(r, "l%c", r->t[p]);
        add(r, "wand");
        add(r, "l%c", r->t[p + 2]);
        return p + 3;
    }
    if (!(q = unit_at(r, p, key, sizeof(key), per, sizeof(per))) || eu_space(r->t, r->n, p))
        return 0;
    for (i = 0; key[i]; ++i)
        sign |= (unsigned char)key[i] >= 0x80 || (i && key[i] >= 'A' && key[i] <= 'Z' && key[i - 1] >= 'a') || key[i] == '/';
    if (!sign && !*per)
        return 0;
    if ((*per && strlen(key) == 1 && strlen(per) == 1) || !strcmp(key, "\xc2\xb0"))
        return 0;
    add(r, "u%s.%d", key, eu_before(r->t, p, "pro|je|ein|eine|einen|einem|einer") ? 1 : 2);
    if (*per) {
        add(r, "wper");
        add(r, "u%s.1", per);
    }
    return q;
}
static size_t amount_form(de_t *r) {
    eu_number_t a;
    return eu_count(r->l, r->e, r->t, r->n, r->p, &a) ? amount(r, &a, NULL) : 0;
}
static size_t round_form(de_t *r) {
    return round_price(r, NULL);
}
/* 16- bis 18-jährige, 2- bis 3-mal: the first number keeps its hyphen */
static size_t hanging_form(de_t *r) {
    char number[100];
    size_t w = run(r, r->p), q = r->p + w;
    if (!w || w > 4 || !starts(r, q, "-") || !(starts(r, q + 1, " bis ") || starts(r, q + 1, " und ") || starts(r, q + 1, " oder ")) || !is_digit(r, q + 5 + (r->t[q + 2] == 'o')))
        return 0;
    text_number(r, r->t + r->p, w, 'c', number, sizeof(number));
    add(r, "t%s-", number);
    return q + 1;
}

typedef size_t (*form_t)(de_t *r);
size_t de_forms(const ttf_european_t *l, const ttf_pack_input_t *in, char *program, size_t cap, const char **mode) {
    static const struct { form_t form; const char *mode; } at_digit[] = {
        {phone_form, "phone"}, {code_form, "code"}, {date_form, "date"}, {slash_year, "date"}, {duration_form, "duration"}, {time_form, "time"}, {hanging_form, "number"},
        {compound_form, "number"}, {maths_form, "math"}, {size_form, "size"}, {round_form, "amount"}, {fraction_form, "fraction"}, {range_form, "range"}, {ordinal_form, "ordinal"},
        {amount_form, "amount"}, {number_form, "number"}};
    static const struct { form_t form; const char *mode; } at_letter[] = {
        {code_form, "code"}, {plate_form, "code"}, {currency_first, "amount"}, {weekday_form, "date"}, {month_form, "date"}, {roman_form, "roman"}, {maths_form, "math"}, {word_form, "abbr"}};
    static const struct { form_t form; const char *mode; } at_mark[] = {
        {phone_form, "phone"}, {fraction_form, "fraction"}, {maths_form, "math"}, {currency_first, "amount"}, {mark_form, "sign"}, {word_form, "amount"}};
    de_t r;
    size_t i, end;
    memset(&r, 0, sizeof(r));
    r.l = l;
    r.e = in->engine;
    r.t = in->text;
    r.n = in->length;
    r.p = in->tokens[in->index].begin;
    r.g = program;
    r.cap = cap;
    *program = 0;
#define TRY_ALL(list)                                                                              \
    for (i = 0; i < sizeof(list) / sizeof(*list); ++i) {                                           \
        reset(&r, 0);                                                                              \
        r.bad = 0;                                                                                 \
        if ((end = list[i].form(&r)) != 0 && !r.bad && r.used) {                                   \
            *mode = list[i].mode;                                                                  \
            return end;                                                                            \
        }                                                                                          \
    }
    if (eu_digit(r.t[r.p])) {
        /* inside a number or a word: another reader had its chance at the start */
        if (r.p && (eu_digit(r.t[r.p - 1]) || (r.p >= 2 && strchr(".,:/", r.t[r.p - 1]) && eu_digit(r.t[r.p - 2]))))
            return 0;
        TRY_ALL(at_digit)
    } else if (eu_letter(r.t, r.n, r.p)) {
        TRY_ALL(at_letter)
    } else if (r.t[r.p] != '\n') {
        TRY_ALL(at_mark)
    }
    reset(&r, 0);
    return 0;
}

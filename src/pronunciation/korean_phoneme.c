#include "korean_phoneme.h"

/* Korean pronunciation output (phase 1, 2026-10-09; project-owner decision:
 * colloquial standard, Hangul pronunciation string, no vowel length).
 *
 * Each Hangul syllable is rewritten in place by the syllable it is spoken as,
 * so the byte length and every span offset stay the same. A word (a run of
 * Hangul syllables) is read as a whole:
 *   1. a `phoneme_word` row (stdict pronunciations the rules miss, and words
 *      ending in 의) gives the whole word;
 *   2. a listed word followed by a `phoneme_suffix` (조사, 어미) keeps the
 *      word's reading and reads its last syllable with the suffix;
 *   3. otherwise the rules of 표준발음법 below read it: coda neutralization and
 *      double codas, liaison, ㅎ contraction and deletion, palatalization,
 *      nasalization, liquidization, ㄹ after ㅁ ㅇ ㄱ ㅂ, obstruent tensing,
 *      and the colloquial vowels (initial 의 으, other 의 이, the particle 의 으,
 *      ㅖ after a consonant ㅔ, 져 저).
 * Rules apply inside a word, plus three marks across a single space (phase 2): a
 * bound noun after the adnominal ㄹ is tensed (할 수 할 쑤), ㄴ is inserted before
 * 일 after an adnominal ㄴ or ㄹ (할 일이 할 리리), and an object before a verb form
 * picks the verb (신발을 신고 신꼬). Compound tensing and other ㄴ insertion come from
 * the dictionary. Text that is not Hangul is left as it is. */

enum { O_G, O_GG, O_N, O_D, O_DD, O_R, O_M, O_B, O_BB, O_S, O_SS, O_NG, O_J, O_JJ, O_CH, O_K, O_T, O_P, O_H };
enum {
    C_0, C_G, C_GG, C_GS, C_N, C_NJ, C_NH, C_D, C_L, C_LG, C_LM, C_LB, C_LS, C_LT, C_LP, C_LH,
    C_M, C_B, C_BS, C_S, C_SS, C_NG, C_J, C_CH, C_K, C_T, C_P, C_H
};
enum { V_A = 0, V_AE = 1, V_YA = 2, V_YAE = 3, V_EO = 4, V_E = 5, V_YEO = 6, V_YE = 7, V_O = 8, V_YO = 12,
       V_U = 13, V_YU = 17, V_EU = 18, V_UI = 19, V_I = 20 };

typedef struct {
    int o, v, c, fixed, tense;
} syl_t;

/* The word before this one, when a single space separates them. */
typedef struct {
    int adjacent, coda, object, numeral, aux_next, verb_before, verb_next, noun_next, counter;
    int digits; /* leading syllables read digit by digit (112 일일이) */
} word_ctx_t;

#define MAX_WORD 64

/* The onset a single coda becomes before a vowel (-1: none). */
static const int coda_onset[28] = {-1, O_G, O_GG, -1, O_N, -1, -1, O_D, O_R, -1, -1, -1, -1, -1, -1, -1,
                                   O_M, O_B, -1, O_S, O_SS, -1, O_J, O_CH, O_K, O_T, O_P, -1};

static int tense(int o) {
    switch (o) {
    case O_G: return O_GG;
    case O_D: return O_DD;
    case O_B: return O_BB;
    case O_S: return O_SS;
    case O_J: return O_JJ;
    default: return o;
    }
}

/* The representative coda before a consonant; *trigger is set when the coda
 * tenses a following plain obstruent (an obstruent coda, or a verb-stem double
 * coda: 앉고 안꼬, 젊지 점찌, 넓게 널께, 핥다 할따). */
static int neutral(int c, int next, int *trigger) {
    *trigger = 0;
    switch (c) {
    case C_G: case C_GG: case C_K: case C_GS: *trigger = 1; return C_G;
    case C_LG: *trigger = 1; return next == O_G ? C_L : C_G;
    case C_N: case C_NH: return C_N;
    case C_NJ: *trigger = 1; return C_N;
    case C_D: case C_S: case C_SS: case C_J: case C_CH: case C_T: case C_H: *trigger = 1; return C_D;
    case C_L: case C_LH: return C_L;
    case C_LB: case C_LS: case C_LT: *trigger = 1; return C_L;
    case C_LM: *trigger = 1; return C_M;
    case C_M: return C_M;
    case C_B: case C_P: case C_BS: case C_LP: *trigger = 1; return C_B;
    case C_NG: return C_NG;
    default: return c;
    }
}

static int final_coda(int c) {
    int trigger;
    return c == C_0 ? C_0 : neutral(c, -1, &trigger);
}

static void vowels_before(syl_t *s, size_t n, int particle) {
    size_t i;
    for (i = 0; i < n; ++i) {
        if (s[i].fixed)
            continue;
        if (s[i].v == V_UI) {
            /* 의사 으사, 회의 회이, 나라의 나라으, 희망 히망 */
            if (s[i].o == O_NG)
                s[i].v = (i == 0 && particle != 0) || (int)i == particle ? V_EU : V_I;
            else
                s[i].v = V_I;
        } else if (s[i].v == V_YE && s[i].o != O_NG)
            s[i].v = V_E; /* 시계 시게 */
    }
}

static void vowels_after(syl_t *s, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i) {
        if (s[i].fixed)
            continue;
        if (s[i].v == V_YE && s[i].o != O_NG)
            s[i].v = V_E; /* 간예 가네 */
        if (!(s[i].o == O_J || s[i].o == O_JJ || s[i].o == O_CH))
            continue;
        /* 가져 가저, 다쳐 다처 */
        if (s[i].v == V_YA) s[i].v = V_A;
        else if (s[i].v == V_YAE) s[i].v = V_AE;
        else if (s[i].v == V_YEO) s[i].v = V_EO;
        else if (s[i].v == V_YE) s[i].v = V_E;
        else if (s[i].v == V_YO) s[i].v = V_O;
        else if (s[i].v == V_YU) s[i].v = V_U;
    }
}

static int y_vowel(int v) {
    return v == V_I || v == V_YA || v == V_YAE || v == V_YEO || v == V_YE || v == V_YO || v == V_YU;
}

static void boundary(syl_t *l, syl_t *r) {
    int c = l->c, o = r->o, trigger;
    if (c == C_0 || r->fixed)
        return;
    if (o == O_NG) {
        /* Liaison before a vowel. */
        switch (c) {
        case C_NG: return;
        case C_H: l->c = C_0; return;                       /* 좋아 조아 */
        case C_NH: l->c = C_0; r->o = O_N; return;          /* 않아 아나 */
        case C_LH: l->c = C_0; r->o = O_R; return;          /* 싫어 시러 */
        case C_GS: l->c = C_G; r->o = O_SS; return;         /* 넋이 넉씨 */
        case C_NJ: l->c = C_N; r->o = O_J; return;          /* 앉아 안자 */
        case C_LG: l->c = C_L; r->o = O_G; return;          /* 닭을 달글 */
        case C_LM: l->c = C_L; r->o = O_M; return;          /* 젊어 절머 */
        case C_LB: l->c = C_L; r->o = O_B; return;          /* 넓어 널버 */
        case C_LS: l->c = C_L; r->o = O_SS; return;
        case C_LT:
            l->c = C_L;
            r->o = r->v == V_I ? O_CH : O_T;                 /* 핥이 할치 */
            return;
        case C_LP: l->c = C_L; r->o = O_P; return;          /* 읊어 을퍼 */
        case C_BS: l->c = C_B; r->o = O_SS; return;         /* 값이 갑씨 */
        case C_D:
        case C_T:
            l->c = C_0;
            r->o = r->v == V_I ? (c == C_D ? O_J : O_CH) : coda_onset[c]; /* 굳이 구지, 같이 가치 */
            return;
        default:
            if (coda_onset[c] >= 0) {
                r->o = coda_onset[c];
                l->c = C_0;
            }
            return;
        }
    }
    if (o == O_H) {
        /* ㅎ after an obstruent aspirates it: 축하 추카, 입학 이팍, 못하다 모타다, 닫히다 다치다. */
        switch (c) {
        case C_G: case C_GG: case C_K: l->c = C_0; r->o = O_K; return;
        case C_GS: l->c = C_G; r->o = O_K; return;
        case C_LG: l->c = C_L; r->o = O_K; return;
        case C_D: case C_T:
            l->c = C_0;
            r->o = r->v == V_I ? O_CH : O_T;
            return;
        case C_S: case C_SS: l->c = C_0; r->o = O_T; return;
        case C_J: case C_CH:
            l->c = C_0;
            r->o = y_vowel(r->v) ? O_CH : O_T;
            return;
        case C_NJ: l->c = C_N; r->o = O_CH; return;
        case C_B: case C_P: l->c = C_0; r->o = O_P; return;
        case C_LB: l->c = C_L; r->o = O_P; return;
        case C_BS: l->c = C_B; r->o = O_P; return;
        case C_H: l->c = C_0; return;
        case C_NH: l->c = C_N; return;
        case C_LH: l->c = C_L; return;
        default: return; /* 말하다, 전화: ㅎ is kept */
        }
    }
    if (c == C_H || c == C_NH || c == C_LH) {
        int rest = c == C_H ? C_0 : c == C_NH ? C_N : C_L;
        if (o == O_G || o == O_D || o == O_J) {
            r->o = o == O_G ? O_K : o == O_D ? O_T : O_CH;   /* 놓고 노코, 많다 만타, 싫지 실치 */
            l->c = rest;
        } else if (o == O_S) {
            r->o = O_SS;                                      /* 닿소 다쏘, 많소 만쏘 */
            l->c = rest;
        } else if (o == O_N) {
            if (c == C_LH) {
                l->c = C_L;                                   /* 뚫는 뚤른 */
                r->o = O_R;
            } else
                l->c = C_N;                                   /* 놓는 논는, 않는 안는 */
        } else
            l->c = c == C_H ? C_D : rest;
        return;
    }
    c = neutral(c, o, &trigger);
    if (o == O_N || o == O_M) {
        /* 국민 궁민, 밥맛 밤맏, 맏며느리 만며느리 */
        if (c == C_G) c = C_NG;
        else if (c == C_D) c = C_N;
        else if (c == C_B) c = C_M;
    } else if (o == O_R) {
        if (c == C_M || c == C_NG)
            o = O_N;                                          /* 대통령 대통녕, 종로 종노 */
        else if (c == C_G) { o = O_N; c = C_NG; }             /* 백리 뱅니 */
        else if (c == C_B) { o = O_N; c = C_M; }              /* 협력 혐녁 */
        else if (c == C_D) { o = O_N; c = C_N; }
        else if (c == C_N)
            c = C_L;                                          /* 신라 실라 */
    }
    if (c == C_L && o == O_N)
        o = O_R;                                              /* 칼날 칼랄 */
    if (trigger || r->tense)
        o = tense(o);                                         /* 학교 학꾜, 읽다 익따, 신고 신꼬 */
    l->c = c;
    r->o = o;
}

/* Stems whose double coda reads its second consonant: 밟 ㅂ (밟다 밥따), 넓 before
   ㅈ ㄷ (넓죽 넙쭉, 넓둥글다 넙뚱글다); nouns in ㄺ read ㄱ before ㄱ (닭갈비 닥깔비). */
static void irregular_codas(syl_t *s, size_t n) {
    size_t i;
    for (i = 0; i < n; ++i) {
        int next = i + 1 < n ? s[i + 1].o : -1;
        if (s[i].c == C_LB && s[i].o == O_B && s[i].v == V_A && next != O_NG)
            s[i].c = C_B;
        else if (s[i].c == C_LB && s[i].o == O_N && s[i].v == V_EO && (next == O_J || next == O_D))
            s[i].c = C_B;
        else if (s[i].c == C_LG && next == O_G &&
                 ((s[i].o == O_D && s[i].v == V_A) || (s[i].o == O_H && s[i].v == V_EU) ||
                  (s[i].o == O_CH && s[i].v == V_I) || (s[i].o == O_S && s[i].v == V_A)))
            s[i].c = C_G;
    }
}

static void apply_rules(syl_t *s, size_t n, int particle) {
    size_t i;
    irregular_codas(s, n);
    vowels_before(s, n, particle);
    for (i = 0; i + 1 < n; ++i)
        boundary(&s[i], &s[i + 1]);
    if (n)
        s[n - 1].c = final_coda(s[n - 1].c);
    vowels_after(s, n);
}

static int decode_word(const char *text, size_t n, syl_t *s, size_t limit) {
    size_t i, count = 0;
    for (i = 0; i + 3 <= n; i += 3) {
        uint32_t cp;
        size_t w;
        if (count >= limit || ttf_utf8_decode(text + i, n - i, &cp, &w) != 1 || w != 3 || cp < 0xac00 ||
            cp > 0xd7a3)
            return -1;
        cp -= 0xac00;
        s[count].o = (int)(cp / 588);
        s[count].v = (int)(cp % 588 / 28);
        s[count].c = (int)(cp % 28);
        s[count].fixed = 0;
        s[count].tense = 0;
        ++count;
    }
    return i == n ? (int)count : -1;
}

static void encode(const syl_t *s, char *out) {
    uint32_t cp = 0xac00 + (uint32_t)((s->o * 21 + s->v) * 28 + s->c);
    out[0] = (char)(0xe0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
    out[2] = (char)(0x80 | (cp & 0x3f));
}

static const char *lookup(const ttf_engine_t *e, const char *kind, const char *text, size_t n) {
    char key[MAX_WORD * 3 + 1];
    if (n >= sizeof(key))
        return NULL;
    memcpy(key, text, n);
    key[n] = 0;
    return ttf_resource_get(e, kind, "ko-KR", key, NULL);
}

/* A cue word: the whole word, or its first one to three syllables when marked 1
   (다니 for 다녔다, but 할 only as a whole word). */
static int word_cue(const ttf_engine_t *e, const char *kind, const char *w, size_t n) {
    const char *hit;
    size_t k;
    if (n && lookup(e, kind, w, n))
        return 1;
    for (k = 3; k < n && k <= 9; k += 3)
        if ((hit = lookup(e, kind, w, k)) && hit[0] == '1')
            return 1;
    return 0;
}

/* The previous word picks a verb form after it: 안 신고, 꾹 참고, 운동화만 신고. */
static int verb_before(const ttf_engine_t *e, const char *w, size_t n) {
    return lookup(e, "phoneme_verb_before", w, n) || (n >= 6 && !memcmp(w + n - 3, "만", 3));
}

/* 할 수, 갈 거야, 갈 것이다, 올 듯하다: a bound noun alone or with a particle or ending;
   거쳐, 수령, 지원 only start like one. */
static int bound_word(const ttf_engine_t *e, const char *w, size_t n) {
    if (n < 3 || !lookup(e, "phoneme_bound", w, 3))
        return 0;
    return n == 3 || lookup(e, "phoneme_suffix", w + 3, n - 3) || lookup(e, "phoneme_ending", w + 3, n - 3) ||
           lookup(e, "phoneme_bound_tail", w + 3, n - 3);
}

/* A number: Sino numeral syllables (이천팔백만), a native numeral (한, 스물다섯), or an
   ordinal in 째 (넷째). */
static int number_word(const ttf_engine_t *e, const char *w, size_t n) {
    size_t q;
    if (n < 3)
        return 0;
    if (!memcmp(w + n - 3, "째", 3) || lookup(e, "phoneme_native_numeral", w, n))
        return 1;
    for (q = 0; q + 3 <= n; q += 3)
        if (!lookup(e, "phoneme_numeral", w + q, 3))
            return 0;
    return 1;
}

/* Length of the Hangul word at s (3-byte syllables). */
static size_t hangul_run(const char *s, size_t n) {
    size_t z = 0;
    while (z + 3 <= n && (unsigned char)s[z] >= 0xea && (unsigned char)s[z] <= 0xed)
        z += 3;
    return z;
}

/* A same-spelling noun, alone or with a particle: 신고, 신고는 (신고 + 는, not 신 + 고는). */
static const char *noun_form(const ttf_engine_t *e, const char *text, size_t bytes) {
    const char *hit = lookup(e, "phoneme_noun", text, bytes);
    size_t k;
    for (k = 6; !hit && k < bytes; k += 3)
        if (lookup(e, "phoneme_suffix", text + k, bytes - k))
            hit = lookup(e, "phoneme_noun", text, k);
    return hit;
}

/* Phase 2 (2026-10-10): marks that need the shape of an inflected word.
 *   신고 신꼬, 감다 감따, 남습니다 남씀니다: a verb stem in ㄴ or ㅁ (phoneme_stem)
 *     tenses its ending (phoneme_ending, 제24항), unless the word is a noun of the
 *     same spelling (phoneme_noun: 참고, 신고) with no object before it, or a noun
 *     marked 2 (문자, 남자), or the
 *     stem is also an ㄹ stem before 다 (안다 is 알다 + ㄴ다 as often as 안다).
 *   할게 할께, 갈지 갈찌, 할수록 할쑤록: an ending after the adnominal ㄹ
 *     (phoneme_l_ending, 제27항). */
static void inflection_marks(const ttf_engine_t *e, const char *text, size_t bytes, syl_t *s, int n,
                             const word_ctx_t *ctx) {
    const char *hit;
    int k;
    for (k = n - 1; k >= 1; --k) {
        const char *stem = lookup(e, "phoneme_stem", text, (size_t)k * 3);
        if (!stem || !lookup(e, "phoneme_ending", text + k * 3, bytes - (size_t)k * 3))
            continue;
        if (stem[0] == '2' && s[k].o == O_D && s[k].v == V_A)
            break;
        /* 신고 접수 (noun), 신발을 신고 / 신고 있다 (verb): an object or an adverb before
           it (안, 꾹, -만), or an auxiliary or a verb after it (다니-, 기다리-), picks the
           verb; a noun cue after it (했다, 없이, 접수) keeps the noun, and a noun marked 2
           (문자, 남자) takes no cue. */
        if ((hit = noun_form(e, text, bytes)) &&
            (hit[0] == '2' || !ctx || ctx->noun_next ||
             !((ctx->adjacent && (ctx->object || ctx->verb_before)) || ctx->aux_next || ctx->verb_next)))
            break;
        s[k].tense = 1;
        break;
    }
    for (k = 0; k + 1 < n; ++k)
        if (s[k].c == C_L && lookup(e, "phoneme_l_ending", text + (k + 1) * 3, bytes - (size_t)(k + 1) * 3)) {
            s[k + 1].tense = 1;
            break;
        }
}

/* 칠십오 칠씨보, 팔십 팔씹: in a number, 십 after ㄹ (일, 칠, 팔) is tensed. */
static void numeral_tensing(const ttf_engine_t *e, const char *text, const syl_t *s, int n, syl_t *out) {
    int k;
    for (k = 1; k < n && lookup(e, "phoneme_numeral", text + (size_t)k * 3, 3) &&
                lookup(e, "phoneme_numeral", text + (size_t)(k - 1) * 3, 3);
         ++k)
        if (s[k - 1].c == C_L && !memcmp(text + (size_t)k * 3, "십", 3))
            out[k].tense = 1;
}

/* Sino numeral syllables only (이천팔백, 공공칠일). */
static int numeral_run(const ttf_engine_t *e, const char *w, size_t n) {
    size_t q;
    for (q = 0; q + 3 <= n; q += 3)
        if (!lookup(e, "phoneme_numeral", w + q, 3))
            return 0;
    return n > 0;
}

/* See read_word: A (2+ syllables) + listed word D (2+) + a particle, a light verb or nothing. */
static int compound_word(const ttf_engine_t *e, const char *text, size_t bytes, const syl_t *s, int n,
                         syl_t *out) {
    syl_t p[MAX_WORD];
    int i, j;
    for (i = 2; i + 2 <= n; ++i)
        for (j = n; j >= i + 2; --j) {
            const char *word = lookup(e, "phoneme_word", text + i * 3, (size_t)(j - i) * 3);
            const char *rest = text + j * 3;
            size_t rn = bytes - (size_t)j * 3;
            int k;
            if (!word || decode_word(word, strlen(word), p, MAX_WORD) != j - i)
                continue;
            /* 전문예술법인: 인 after a compound is more often 법인 than the copula. */
            if (rn && ((!lookup(e, "phoneme_suffix", rest, rn) && !word_cue(e, "phoneme_light_verb", rest, rn)) ||
                       (rn == 3 && !memcmp(rest, "인", 3))))
                continue;
            /* 맥주가 (맥주 + 가, not 주가), 초등학생과 (not 學生課), 고등학교의 (not 學校醫):
               a listed word ending like a particle, up to three syllables or ending in 의. */
            if ((j - i <= 3 || !memcmp(text + (j - 1) * 3, "의", 3)) &&
                lookup(e, "phoneme_particle_end", text + (j - 1) * 3, 3) &&
                !lookup(e, "phoneme_compound", text, (size_t)j * 3))
                continue;
            /* 공공칠일 (0071 read digit by digit): in a word of numeral syllables only a
               listed word ending in a place value (팔십 팔씹) is a part. */
            if (numeral_run(e, text, (size_t)j * 3) && !lookup(e, "phoneme_place", text + (j - 1) * 3, 3))
                continue;
            memcpy(out, s, (size_t)n * sizeof(*s));
            for (k = i; k < j; ++k) {
                out[k] = p[k - i];
                out[k].fixed = k > i;
            }
            /* 대전의료원 대저니료원: the listed word's 의 is not word-initial here. */
            if (s[i].o == O_NG && s[i].v == V_UI)
                out[i].v = V_UI;
            /* The written coda of the last syllable meets what follows (활동을 활똥을). */
            if (rn)
                out[j - 1].c = s[j - 1].c;
            numeral_tensing(e, text, s, n, out);
            /* 최고수준의 최고수주느: the particle 의 after it. */
            apply_rules(out, (size_t)n, rn == 3 && !memcmp(rest, "의", 3) ? j : -1);
            for (k = i; k < j; ++k)
                out[k].fixed = 0;
            return 1;
        }
    return 0;
}

/* 사직야구장 사징냐구장, 강변역 강변녁, 지하철요금 지하철료금: ㄴ (ㄹ after ㄹ) before the second
   part of a compound (제29항). The parts are listed (phoneme_n_insert, from the dictionary's own
   compounds); 동시통역 ends in a word and not in the station. phoneme_n_insert_not has the syllables
   around the boundary: 1 behind two syllables or more (언어영역, not 수영역), 2 always (재활용품),
   3 before a part of one syllable (버스전용, not 안전용품). */
static int inserted_nasal(const ttf_engine_t *e, const char *text, size_t bytes, const syl_t *s, int n,
                          syl_t *out) {
    syl_t p[MAX_WORD];
    int i, j, k;
    for (i = 2; i < n; ++i) {
        if (s[i].o != O_NG || (s[i].v != V_I && !y_vowel(s[i].v)) || s[i - 1].c == C_0)
            continue;
        for (j = n; j > i; --j) {
            const char *rest = text + j * 3, *not, *first;
            size_t rn = bytes - (size_t)j * 3;
            if (!lookup(e, "phoneme_n_insert", text + i * 3, (size_t)(j - i) * 3) ||
                (rn && !lookup(e, "phoneme_suffix", rest, rn)))
                continue;
            not = lookup(e, "phoneme_n_insert_not", text + (i - 2) * 3, 9);
            if (!not)
                not = lookup(e, "phoneme_n_insert_not", text + (i - 1) * 3, 6);
            if (not && (*not == '2' || (*not == '1' && i >= 3) || (*not == '3' && j == i + 1)))
                continue;
            memcpy(out, s, (size_t)n * sizeof(*s));
            first = lookup(e, "phoneme_word", text, (size_t)i * 3);
            if (first && decode_word(first, strlen(first), p, MAX_WORD) == i) {
                for (k = 0; k < i; ++k) {
                    out[k] = p[k];
                    out[k].fixed = k > 0;
                }
                out[i - 1].c = s[i - 1].c;
            }
            out[i].o = s[i - 1].c == C_L ? O_R : O_N;
            apply_rules(out, (size_t)n, rn == 3 && !memcmp(rest, "의", 3) ? j : -1);
            for (k = 0; k < i; ++k)
                out[k].fixed = 0;
            return 1;
        }
    }
    return 0;
}

/* Read one word (n syllables, 3 bytes each) into out (same size). */
static void read_word(const ttf_engine_t *e, const char *text, size_t bytes, syl_t *out,
                      const word_ctx_t *ctx) {
    syl_t s[MAX_WORD], p[MAX_WORD];
    int n = decode_word(text, bytes, s, MAX_WORD), particle = -1;
    const char *hit;
    int k;
    if (n <= 0)
        return;
    /* 112 일일이 일릴리, 119 일릴구, 6123 유길리삼: digit names are separate words, so ㄹ
       is added after a digit ending in ㄹ before 일, 이, 육 (as in 할 일 할 릴), and no
       dictionary word is taken (일일이 is 일리리 only when written). */
    if (ctx && ctx->digits > 0) {
        memcpy(out, s, (size_t)n * sizeof(*s));
        for (k = 1; k < n && k < ctx->digits; ++k)
            if (s[k - 1].c == C_L && s[k].o == O_NG && (s[k].v == V_I || s[k].v == V_YU))
                out[k].o = O_R;
        apply_rules(out, (size_t)n, -1);
        return;
    }
    /* 할 일이 할 리리, 하는 일은 하는 니른: ㄴ before 일 after an adnominal ㄴ or ㄹ
       (제29항); the word is then read by the rules. */
    if (ctx && ctx->adjacent && !ctx->numeral && (ctx->coda == C_N || ctx->coda == C_L) && n >= 2 &&
        s[0].o == O_NG &&
        s[0].v == V_I && s[0].c == C_L && lookup(e, "phoneme_suffix", text + 3, bytes - 3)) {
        s[0].o = ctx->coda == C_L ? O_R : O_N;
        memcpy(out, s, (size_t)n * sizeof(*s));
        apply_rules(out, (size_t)n, -1);
        return;
    }
    memcpy(out, s, (size_t)n * sizeof(*s));
    /* 넷째 주가 주가, 26건의 이시뷱 거느: after a number, a one-syllable counter with a
       particle is read by the rules, not as a dictionary word (株價 주까, 建議 거니). */
    if (ctx && ctx->adjacent && ctx->counter && n >= 2 && lookup(e, "phoneme_suffix", text + 3, bytes - 3)) {
        if (s[n - 1].o == O_NG && s[n - 1].v == V_UI && s[n - 1].c == C_0)
            particle = n - 1;
        apply_rules(out, (size_t)n, particle);
        return;
    }
    hit = lookup(e, "phoneme_word", text, bytes);
    if (hit && decode_word(hit, strlen(hit), p, MAX_WORD) == n) {
        memcpy(out, p, (size_t)n * sizeof(*p));
        return;
    }
    /* 물고기를 물꼬기를: a listed word with a suffix keeps the word's reading. */
    for (k = n - 1; k >= 1; --k) {
        const char *word = lookup(e, "phoneme_word", text, (size_t)k * 3);
        if (!word ||
            !(lookup(e, "phoneme_suffix", text + k * 3, bytes - (size_t)k * 3) ||
              (k >= 2 && word_cue(e, "phoneme_light_verb", text + k * 3, bytes - (size_t)k * 3))) ||
            decode_word(word, strlen(word), p, MAX_WORD) != k)
            continue;
        memcpy(out, p, (size_t)(k - 1) * sizeof(*p));
        /* The last syllable: the word's onset and vowel, the written coda. */
        out[k - 1].o = p[k - 1].o;
        out[k - 1].v = p[k - 1].v;
        out[k - 1].c = s[k - 1].c;
        out[k - 1].fixed = 1;
        memcpy(out + k, s + k, (size_t)(n - k) * sizeof(*s));
        apply_rules(out + k - 1, (size_t)(n - k + 1),
                    s[k].o == O_NG && s[k].v == V_UI ? 1 : -1);
        out[k - 1].fixed = 0;
        return;
    }
    if (n >= 3 && inserted_nasal(e, text, bytes, s, n, out))
        return;
    /* 공헌활동 공헌활똥, 정책평가를 (when listed): a compound of two or more syllables and a
       listed word of two or more, with a particle, a light verb or nothing after it. A listed
       word whose last syllable is also a particle (주가: 맥주 + 가) is left to the rules
       unless the compound itself is listed (phoneme_compound). */
    if (n >= 4 && compound_word(e, text, bytes, s, n, out))
        return;
    /* 나라의 나라으: a final 의 is the particle unless the word is listed (회의). */
    if (n >= 2 && s[n - 1].o == O_NG && s[n - 1].v == V_UI && s[n - 1].c == C_0)
        particle = n - 1;
    inflection_marks(e, text, bytes, out, n, ctx);
    numeral_tensing(e, text, s, n, out);
    apply_rules(out, (size_t)n, particle);
}

/* pronunciation=hangul reads a word with its neighbour: 남지 않았다 (an auxiliary),
   할 수 (a bound noun after ㄹ), 할 일이 (ㄴ insertion), 구두를 신고 (an object before a
   same-spelling noun). A segment cut between them would lose that reading. */
int ttf_korean_phoneme_joined(const ttf_engine_t *e, const char *s, size_t prev_begin, size_t prev_end,
                              size_t next_begin, size_t next_end) {
    size_t pn = prev_end - prev_begin, n = next_end - next_begin;
    const char *hit, *prev = s + prev_begin, *next = s + next_begin;
    int coda;
    uint32_t cp;
    size_t w;
    if (pn < 3 || n < 3 || ttf_utf8_decode(prev + pn - 3, 3, &cp, &w) != 1 || cp < 0xac00 || cp > 0xd7a3)
        return 0;
    coda = (int)((cp - 0xac00) % 28);
    if ((n <= 12 && lookup(e, "phoneme_aux", next, n)) ||
        ((hit = lookup(e, "phoneme_aux", next, 3)) && !strcmp(hit, "1")))
        return 1;
    if ((coda == C_N || coda == C_L) && !memcmp(next, "일", 3))
        return 1;
    if (coda == C_L && bound_word(e, next, n))
        return 1;
    /* 넷째 | 주가: a counter with a particle after a number. */
    if (number_word(e, prev, pn) && n >= 6 && lookup(e, "phoneme_word", next, n) &&
        lookup(e, "phoneme_suffix", next + 3, n - 3))
        return 1;
    /* 신고 | 다녔다, 신고 | 했다: a cue after a same-spelling noun. */
    if ((hit = lookup(e, "phoneme_noun", prev, pn)) && hit[0] == '1' &&
        (word_cue(e, "phoneme_verb_after", next, n) || word_cue(e, "phoneme_noun_after", next, n)))
        return 1;
    /* 구두를 | 신고, 운동화만 | 신고: a cue before one. */
    return (hit = lookup(e, "phoneme_noun", next, n)) && hit[0] == '1' &&
           ((pn >= 6 && (!memcmp(prev + pn - 3, "을", 3) || !memcmp(prev + pn - 3, "를", 3))) ||
            verb_before(e, prev, pn));
}

/* Syllables from at that lie in a digit-by-digit reading. */
static int digit_syllables(const char *text, size_t at, size_t stop, const size_t *digits, size_t count) {
    size_t k;
    for (k = 0; k + 1 < count * 2; k += 2)
        if (digits[k] <= at && at < digits[k + 1]) {
            size_t until = digits[k + 1] < stop ? digits[k + 1] : stop;
            (void)text;
            return (int)((until - at) / 3);
        }
    return 0;
}

ttf_status_t ttf_korean_phonemize(const ttf_engine_t *e, char *text, size_t length, size_t begin,
                                  size_t end, const size_t *digits, size_t digit_count) {
    size_t at = 0, prev_end = SIZE_MAX;
    int next_numeral = 0, next_object = 0, next_verb_before = 0, next_counter = 0;
    word_ctx_t ctx = {0, C_0, 0, 0, 0, 0, 0, 0, 0, 0};
    if (!e || (!text && length) || begin > end || end > length)
        return TTF_EINVAL;
    while (at < length) {
        size_t start = at, stop;
        uint32_t cp;
        size_t w;
        if (ttf_utf8_decode(text + at, length - at, &cp, &w) != 1)
            return TTF_EUTF8;
        if (cp < 0xac00 || cp > 0xd7a3) {
            at += w;
            continue;
        }
        stop = at;
        while (stop + 3 <= length && ttf_utf8_decode(text + stop, length - stop, &cp, &w) == 1 && w == 3 &&
               cp >= 0xac00 && cp <= 0xd7a3)
            stop += 3;
        at = stop;
        ctx.adjacent = prev_end != SIZE_MAX && start == prev_end + 1 && text[prev_end] == ' ';
        {
            size_t q;
            next_numeral = 1;
            for (q = start; q + 3 <= stop && next_numeral; q += 3) {
                char syl[4] = {text[q], text[q + 1], text[q + 2], 0};
                next_numeral = ttf_resource_get(e, "phoneme_numeral", "ko-KR", syl, NULL) != NULL;
            }
            /* 신발을 신고: an object particle before a verb form. */
            next_object = stop - start >= 6 &&
                          (!memcmp(text + stop - 3, "을", 3) || !memcmp(text + stop - 3, "를", 3));
            next_verb_before = verb_before(e, text + start, stop - start);
            next_counter = number_word(e, text + start, stop - start);
        }
        if (!(stop <= begin || start >= end || (stop - start) / 3 > MAX_WORD)) {
            syl_t out[MAX_WORD], last;
            size_t i, count = (stop - start) / 3;
            char first[4];
            /* The written word decides the next word's context, before rewriting. */
            decode_word(text + stop - 3, 3, &last, 1);
            memcpy(first, text + start, 3);
            first[3] = 0;
            /* 남지 않았다, 남지 마: the next word, after a single space, is an auxiliary
               (the whole word, or its first syllable for 않 못 있 싶 계). */
            ctx.aux_next = ctx.verb_next = ctx.noun_next = 0;
            if (stop + 4 <= length && text[stop] == ' ') {
                size_t nz = hangul_run(text + stop + 1, length - stop - 1);
                ctx.verb_next = word_cue(e, "phoneme_verb_after", text + stop + 1, nz);
                ctx.noun_next = word_cue(e, "phoneme_noun_after", text + stop + 1, nz);
            }
            if (stop + 4 <= length && text[stop] == ' ') {
                size_t z = stop + 1;
                char key[16], one[4] = {text[stop + 1], text[stop + 2], text[stop + 3], 0};
                const char *hit;
                while (z + 3 <= length && z - stop - 1 < 12 && (unsigned char)text[z] >= 0xea &&
                       (unsigned char)text[z] <= 0xed)
                    z += 3;
                memcpy(key, text + stop + 1, z - stop - 1);
                key[z - stop - 1] = 0;
                if (ttf_resource_get(e, "phoneme_aux", "ko-KR", key, NULL))
                    ctx.aux_next = 1;
                else if ((hit = ttf_resource_get(e, "phoneme_aux", "ko-KR", one, NULL)) && !strcmp(hit, "1"))
                    ctx.aux_next = 1;
            }
            ctx.digits = digit_syllables(text, start, stop, digits, digit_count);
            read_word(e, text + start, stop - start, out, &ctx);
            /* 할 수 할 쑤, 갈 것 갈 껏: a bound noun after the adnominal ㄹ (제27항). */
            if (ctx.adjacent && ctx.coda == C_L && bound_word(e, text + start, stop - start))
                out[0].o = tense(out[0].o);
            for (i = 0; i < count; ++i) {
                size_t pos = start + i * 3;
                if (pos >= begin && pos + 3 <= end)
                    encode(&out[i], text + pos);
            }
            ctx.coda = last.c;
        } else {
            syl_t last;
            ctx.coda = decode_word(text + stop - 3, 3, &last, 1) == 1 ? last.c : C_0;
        }
        /* 1일에 일 이레: a word of Sino numerals is not an adnominal (no ㄴ insertion after it). */
        ctx.numeral = next_numeral;
        ctx.object = next_object;
        ctx.verb_before = next_verb_before;
        ctx.counter = next_counter;
        prev_end = stop;
    }
    return TTF_OK;
}

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eval.h"
#include "eval_classic.h"
#include "pawns.h"

static EvalMode mode = EVAL_FULL;

#define EVAL_CACHE_BITS 16
typedef struct {
    uint32_t check; /* upper half of the position hash, with the low bit forced on so empty slots never match */
    int32_t score;
} EvalCacheEntry;
static EvalCacheEntry eval_cache[1u << EVAL_CACHE_BITS];
static long cache_probes, cache_hits;

void eval_cache_clear(void) { memset(eval_cache, 0, sizeof eval_cache); }
void eval_cache_stats(long *probes, long *hits) {
    *probes = cache_probes;
    *hits = cache_hits;
}
void eval_cache_reset_stats(void) { cache_probes = cache_hits = 0; }

void eval_set_mode(EvalMode m) {
    if (m != mode) eval_cache_clear();
    mode = m;
}
EvalMode eval_get_mode(void) { return mode; }

const char *const eval_term_names[TERM_COUNT] = {
    "material", "piece squares", "mobility", "pawn structure", "passed pawns", "king safety",
    "bishop pair", "rooks", "outposts", "mop-up", "tempo",
};

static const char *const term_short_names[TERM_COUNT] = {
    "material", "pst", "mobility", "pawns", "passers", "king", "bishop-pair", "rooks", "outposts", "mopup", "tempo",
};

static unsigned disabled_terms;
/* Tuned on 172 000 quiet self-play positions with a pull towards 100% of
 * lambda = 0.00003, and confirmed in 1 000 games against the neutral weights
 * at 20 000 nodes per move: +35 Elo, 95% interval [+19, +52]. Order follows the
 * term enumeration: material, pst, mobility, pawns, passers, king, bishop pair,
 * rooks, outposts, mop-up, tempo. */
static const EvalWeights SHIPPED_WEIGHTS = {
    .mg = {89, 70, 160, 53, 100, 167, 147, 167, 144, 100, 130},
    .eg = {112, 59, 124, 92, 213, 100, 119, 62, 114, 96, 103},
};

static EvalWeights weights = {
    .mg = {89, 70, 160, 53, 100, 167, 147, 167, 144, 100, 130},
    .eg = {112, 59, 124, 92, 213, 100, 119, 62, 114, 96, 103},
};

void eval_weights_shipped(EvalWeights *w) { *w = SHIPPED_WEIGHTS; }

void eval_weights_default(EvalWeights *w) {
    for (int t = 0; t < TERM_COUNT; t++) w->mg[t] = w->eg[t] = 100;
}

bool eval_weights_are_default(const EvalWeights *w) {
    for (int t = 0; t < TERM_COUNT; t++)
        if (w->mg[t] != 100 || w->eg[t] != 100) return false;
    return true;
}

void eval_set_weights(const EvalWeights *w) {
    if (memcmp(&weights, w, sizeof weights) != 0) eval_cache_clear();
    weights = *w;
}
void eval_get_weights(EvalWeights *w) { *w = weights; }

void eval_set_disabled_terms(unsigned mask) {
    if (mask != disabled_terms) eval_cache_clear();
    disabled_terms = mask;
}
unsigned eval_get_disabled_terms(void) { return disabled_terms; }

const char *eval_term_short_name(int term) { return term >= 0 && term < TERM_COUNT ? term_short_names[term] : "?"; }

int eval_term_from_name(const char *name) {
    if (strcmp(name, "scale") == 0) return TERM_COUNT; /* the endgame scale factor */
    for (int t = 0; t < TERM_COUNT; t++)
        if (strcmp(name, term_short_names[t]) == 0) return t;
    return -1;
}

/* Middlegame and endgame material, kings excluded. */
static const int MG_VALUE[6] = {100, 320, 330, 500, 900, 0};
static const int EG_VALUE[6] = {115, 310, 325, 530, 940, 0};

/* Game phase weights: a full set of minors, rooks and queens adds up to 24. */
static const int PHASE_WEIGHT[6] = {0, 1, 1, 2, 4, 0};

/* Piece-square tables per phase, White orientation with rank 8 first. */
static int pst_mg[6][64];
static int pst_eg[6][64];

void eval_init(void) {
    static bool done = false;
    if (done) return;
    done = true;
    pawns_init();
    for (int t = KNIGHT; t <= QUEEN; t++)
        for (int i = 0; i < 64; i++) pst_mg[t][i] = pst_eg[t][i] = classic_pst(t)[i];
    for (int i = 0; i < 64; i++) {
        pst_mg[PAWN][i] = classic_pst(PAWN)[i];
        /* Endgame pawns only care how far they have advanced. */
        static const int advance[8] = {0, 70, 40, 22, 10, 4, 0, 0};
        pst_eg[PAWN][i] = advance[i / 8];
        pst_mg[KING][i] = classic_pst(5)[i];
        pst_eg[KING][i] = classic_pst(6)[i];
    }
}

static inline void add(EvalTrace *tr, int term, int colour, int mg, int eg) {
    tr->mg[colour][term] += mg;
    tr->eg[colour][term] += eg;
}

static inline int table_index(int colour, int sq) { return colour == WHITE ? sq ^ 56 : sq; }

static void score_material_and_squares(const Position *p, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        for (int t = PAWN; t <= KING; t++) {
            Bitboard b = p->pc[MAKE_PIECE(c, t)];
            while (b) {
                int sq = pop_lsb(&b);
                int idx = table_index(c, sq);
                add(tr, TERM_MATERIAL, c, MG_VALUE[t], EG_VALUE[t]);
                add(tr, TERM_PST, c, pst_mg[t][idx], pst_eg[t][idx]);
            }
        }
    }
}

static int game_phase(const Position *p) {
    int phase = 0;
    for (int c = 0; c < 2; c++)
        for (int t = KNIGHT; t <= QUEEN; t++) phase += popcount(p->pc[MAKE_PIECE(c, t)]) * PHASE_WEIGHT[t];
    return phase > EVAL_PHASE_MAX ? EVAL_PHASE_MAX : phase;
}

/* Per-evaluation scratch shared between terms. */
typedef struct {
    Bitboard pawn_attacks[2];
    Bitboard attacks[2][6];  /* union of squares attacked by each piece type */
    Bitboard all_attacks[2];
    Bitboard king_zone[2];   /* squares around a king that attackers target */
    int attackers[2];        /* pieces of colour c attacking the enemy king zone */
    int attack_units[2];
} EvalContext;

#define FILE_A_BB 0x0101010101010101ULL
#define FILE_H_BB 0x8080808080808080ULL

static Bitboard pawn_attacks_of(Bitboard pawns, int colour) {
    if (colour == WHITE) return ((pawns & ~FILE_A_BB) << 7) | ((pawns & ~FILE_H_BB) << 9);
    return ((pawns & ~FILE_A_BB) >> 9) | ((pawns & ~FILE_H_BB) >> 7);
}

/* Mobility strength in percent; overridable at build time for experiments. */
#ifndef MOBILITY_PERCENT
#define MOBILITY_PERCENT 100
#endif
/* MOB_USE_BASE=0 drops the per-piece baseline; MOB_MASK selects piece types (bit = type). */
#ifndef MOB_USE_BASE
#define MOB_USE_BASE 1
#endif
#ifndef MOB_MASK
#define MOB_MASK 0x1E
#endif

/* Bonus per reachable square beyond a typical baseline, by piece type. */
static const int MOB_MG[6] = {0, 4, 4, 2, 1, 0};
static const int MOB_EG[6] = {0, 4, 5, 4, 2, 0};
static const int MOB_BASE[6] = {0, 4, 6, 6, 12, 0};
/* How much each piece type adds to the king-attack tally per attacked zone square. */
static const int ATTACK_WEIGHT[6] = {0, 2, 2, 3, 5, 0};

static void prepare_context(const Position *p, EvalContext *cx) {
    memset(cx, 0, sizeof *cx);
    for (int c = 0; c < 2; c++) {
        cx->pawn_attacks[c] = pawn_attacks_of(p->pc[MAKE_PIECE(c, PAWN)], c);
        int ksq = king_sq(p, c);
        Bitboard zone = king_att[ksq] | BB(ksq);
        zone |= c == WHITE ? zone << 8 : zone >> 8;
        cx->king_zone[c] = zone;
    }
}

static void score_pieces(const Position *p, EvalContext *cx, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        int enemy = c ^ 1;
        Bitboard own_blockers = p->pc[MAKE_PIECE(c, PAWN)] | p->pc[MAKE_PIECE(c, KING)];
        Bitboard area = ~(own_blockers | cx->pawn_attacks[enemy]);
        cx->all_attacks[c] |= cx->pawn_attacks[c];
        cx->attacks[c][PAWN] = cx->pawn_attacks[c];
        for (int t = KNIGHT; t <= QUEEN; t++) {
            Bitboard b = p->pc[MAKE_PIECE(c, t)];
            while (b) {
                int sq = pop_lsb(&b);
                Bitboard att;
                if (t == KNIGHT) att = knight_att[sq];
                else if (t == BISHOP) att = bishop_attacks(sq, p->all);
                else if (t == ROOK) att = rook_attacks(sq, p->all);
                else att = queen_attacks(sq, p->all);
                cx->attacks[c][t] |= att;
                cx->all_attacks[c] |= att;
                int moves = popcount(att & area) - (MOB_USE_BASE ? MOB_BASE[t] : 0);
                if ((MOB_MASK >> t) & 1)
                    add(tr, TERM_MOBILITY, c, moves * MOB_MG[t] * MOBILITY_PERCENT / 100,
                        moves * MOB_EG[t] * MOBILITY_PERCENT / 100);
                int in_zone = popcount(att & cx->king_zone[enemy]);
                if (in_zone) {
                    cx->attackers[c]++;
                    cx->attack_units[c] += in_zone * ATTACK_WEIGHT[t];
                }
            }
        }
        cx->attacks[c][KING] = king_att[king_sq(p, c)];
        cx->all_attacks[c] |= cx->attacks[c][KING];
    }
}

static inline int rel_rank(int colour, int sq) { return colour == WHITE ? RANK_OF(sq) : 7 - RANK_OF(sq); }

static inline int king_distance(int a, int b) {
    int df = abs(FILE_OF(a) - FILE_OF(b)), dr = abs(RANK_OF(a) - RANK_OF(b));
    return df > dr ? df : dr;
}

static void score_bishop_pair(const Position *p, EvalTrace *tr) {
    for (int c = 0; c < 2; c++)
        if (popcount(p->pc[MAKE_PIECE(c, BISHOP)]) >= 2) add(tr, TERM_BISHOP_PAIR, c, 30, 50);
}

static void score_rooks(const Position *p, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        int enemy = c ^ 1;
        Bitboard ours = p->pc[MAKE_PIECE(c, PAWN)], theirs = p->pc[MAKE_PIECE(enemy, PAWN)];
        Bitboard rooks = p->pc[MAKE_PIECE(c, ROOK)];
        int enemy_king_rank = rel_rank(c, king_sq(p, enemy));
        while (rooks) {
            int sq = pop_lsb(&rooks);
            Bitboard file = file_bb[FILE_OF(sq)];
            if (!(file & (ours | theirs))) add(tr, TERM_ROOKS, c, 22, 12);
            else if (!(file & ours)) add(tr, TERM_ROOKS, c, 10, 8);
            if (rel_rank(c, sq) == 6) {
                Bitboard seventh = 0xFFULL << (c == WHITE ? 48 : 8);
                if (enemy_king_rank == 7 || (theirs & seventh)) add(tr, TERM_ROOKS, c, 20, 28);
            }
        }
    }
}

#ifndef OUTPOST_SUPPORTED_MG
#define OUTPOST_SUPPORTED_MG 11
#define OUTPOST_SUPPORTED_EG 6
#define OUTPOST_MG 5
#define OUTPOST_EG 3
#endif

static void score_outposts(const Position *p, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        int enemy = c ^ 1;
        Bitboard ours = p->pc[MAKE_PIECE(c, PAWN)], theirs = p->pc[MAKE_PIECE(enemy, PAWN)];
        for (int t = KNIGHT; t <= BISHOP; t++) {
            Bitboard b = p->pc[MAKE_PIECE(c, t)];
            while (b) {
                int sq = pop_lsb(&b);
                int rr = rel_rank(c, sq);
                if (rr < 3 || rr > 5) continue;
                if (attack_span_bb[c][sq] & theirs) continue; /* a pawn could chase it away */
                bool supported = (pawn_att[enemy][sq] & ours) != 0;
                int mg = supported ? OUTPOST_SUPPORTED_MG : OUTPOST_MG, eg = supported ? OUTPOST_SUPPORTED_EG : OUTPOST_EG;
                if (t == BISHOP) mg /= 2, eg /= 2;
                add(tr, TERM_OUTPOSTS, c, mg, eg);
            }
        }
    }
}

/* Passed pawns are stronger when their own king is near and the enemy king is far. */
static void score_passers(const Position *p, const PawnEntry *e, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        int enemy = c ^ 1;
        int forward = c == WHITE ? 8 : -8;
        Bitboard b = e->passed[c];
        while (b) {
            int sq = pop_lsb(&b);
            int rr = rel_rank(c, sq);
            if (rr < 3) continue;
            int stop = sq + forward;
            int mine = king_distance(king_sq(p, c), stop);
            int theirs = king_distance(king_sq(p, enemy), stop);
            int eg = ((theirs * 4 - mine * 2) * (rr - 1)) / 4;
            if (p->all & BB(stop)) eg -= 6 + rr * 2; /* blockaded */
            add(tr, TERM_PASSERS, c, 0, eg);
        }
    }
}

/* King-safety strength knobs, overridable at build time for experiments:
 * KS_SHIELD_PERCENT scales the pawn shield terms, KS_DANGER_DIV divides the
 * squared attack units, KS_ATTACKS=0 turns the attacker term off. */
#ifndef KS_SHIELD_PERCENT
#define KS_SHIELD_PERCENT 50
#endif
#ifndef KS_DANGER_DIV
#define KS_DANGER_DIV 64
#endif
#ifndef KS_ATTACKS
#define KS_ATTACKS 1
#endif

/* Pawn cover in front of the king and open lines towards it. */
static void score_king_shield(const Position *p, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        int ksq = king_sq(p, c);
        int kf = FILE_OF(ksq);
        if (rel_rank(c, ksq) > 1) continue; /* a king in the open has no shelter to measure */
        Bitboard ours = p->pc[MAKE_PIECE(c, PAWN)], theirs = p->pc[MAKE_PIECE(c ^ 1, PAWN)];
        int mg = 0;
        for (int f = kf > 0 ? kf - 1 : 0; f <= (kf < 7 ? kf + 1 : 7); f++) {
            Bitboard file = file_bb[f];
            Bitboard shield_rank2 = file & (0xFFULL << (c == WHITE ? 8 : 48));
            Bitboard shield_rank3 = file & (0xFFULL << (c == WHITE ? 16 : 40));
            if (ours & shield_rank2) mg += 12;
            else if (ours & shield_rank3) mg += 6;
            else mg -= 14;
            if (!(file & (ours | theirs))) mg -= 12; /* fully open file next to the king */
            else if (!(file & ours)) mg -= 5;
        }
        add(tr, TERM_KING_SAFETY, c, mg * KS_SHIELD_PERCENT / 100, 0);
    }
}

/* Danger from enemy pieces bearing down on the squares around the king. */
static void score_king_attacks(const Position *p, const EvalContext *cx, EvalTrace *tr) {
    for (int c = 0; c < 2; c++) {
        int enemy = c ^ 1;
        if (!KS_ATTACKS || cx->attackers[enemy] < 2) continue;
        int units = cx->attack_units[enemy];
        if (units > 80) units = 80;
        int danger = units * units / KS_DANGER_DIV;
        if (!p->pc[MAKE_PIECE(enemy, QUEEN)]) danger /= 4;
        add(tr, TERM_KING_SAFETY, c, -danger, 0);
    }
}

/* Bonus for having the move; overridable at build time for experiments. */
#ifndef TEMPO_MG
#define TEMPO_MG 3
#endif
#ifndef TEMPO_EG
#define TEMPO_EG 1
#endif

static void score_tempo(const Position *p, EvalTrace *tr) { add(tr, TERM_TEMPO, p->side, TEMPO_MG, TEMPO_EG); }

static const PawnEntry *score_pawns(const Position *p, EvalTrace *tr) {
    const PawnEntry *e = pawn_probe(p);
    for (int c = 0; c < 2; c++) add(tr, TERM_PAWNS, c, e->mg[c], e->eg[c]);
    return e;
}

/* Value of a side's pieces other than pawns and the king. */
static int non_pawn_material(const Position *p, int c) {
    int total = 0;
    for (int t = KNIGHT; t <= QUEEN; t++) total += popcount(p->pc[MAKE_PIECE(c, t)]) * MG_VALUE[t];
    return total;
}

#define LIGHT_SQUARES_BB 0x55AA55AA55AA55AAULL

/* How much of the advantage `strong` holds can actually be converted, out of
 * EVAL_SCALE_NORMAL. Catches the textbook fortresses and dead draws. */
static int endgame_scale(const Position *p, int strong) {
    int weak = strong ^ 1;
    int npm_strong = non_pawn_material(p, strong), npm_weak = non_pawn_material(p, weak);
    int pawns_strong = popcount(p->pc[MAKE_PIECE(strong, PAWN)]);

    if (pawns_strong == 0) {
        if (npm_strong <= MG_VALUE[BISHOP]) return 0; /* a lone minor cannot win */
        if (npm_strong == 2 * MG_VALUE[KNIGHT] && npm_weak == 0 && p->pc[MAKE_PIECE(weak, PAWN)] == 0)
            return 4; /* two knights cannot force mate */
        if (npm_strong - npm_weak <= MG_VALUE[BISHOP]) return 16; /* e.g. rook against minor piece */
    }

    /* Opposite-coloured bishops with nothing else: the defender can usually hold. */
    Bitboard bs = p->pc[MAKE_PIECE(strong, BISHOP)], bw = p->pc[MAKE_PIECE(weak, BISHOP)];
    if (popcount(bs) == 1 && popcount(bw) == 1 && npm_strong == MG_VALUE[BISHOP] && npm_weak == MG_VALUE[BISHOP]) {
        bool strong_light = (bs & LIGHT_SQUARES_BB) != 0, weak_light = (bw & LIGHT_SQUARES_BB) != 0;
        if (strong_light != weak_light) return 32;
    }
    return EVAL_SCALE_NORMAL;
}

/* Driving a bare king to the edge and bringing the kings together. */
static void score_mop_up(const Position *p, int strong, EvalTrace *tr) {
    int weak = strong ^ 1;
    if (non_pawn_material(p, weak) != 0 || p->pc[MAKE_PIECE(weak, PAWN)]) return;
    if (non_pawn_material(p, strong) < MG_VALUE[ROOK]) return;
    int wk = king_sq(p, weak), sk = king_sq(p, strong);
    int file_edge = FILE_OF(wk) < 4 ? 3 - FILE_OF(wk) : FILE_OF(wk) - 4;
    int rank_edge = RANK_OF(wk) < 4 ? 3 - RANK_OF(wk) : RANK_OF(wk) - 4;
    int centre_distance = file_edge + rank_edge; /* 0 in the centre, 6 in a corner */
    add(tr, TERM_MOPUP, strong, 0, centre_distance * 12 + (7 - king_distance(wk, sk)) * 6);
}

int evaluate_trace(const Position *p, EvalTrace *out) {
    EvalTrace local;
    EvalTrace *tr = out ? out : &local;
    memset(tr, 0, sizeof *tr);
    tr->scale = EVAL_SCALE_NORMAL;
    tr->phase = game_phase(p);

    EvalContext cx;
    prepare_context(p, &cx);
    score_material_and_squares(p, tr);
    score_pieces(p, &cx, tr);
    const PawnEntry *pawns = score_pawns(p, tr);
    score_passers(p, pawns, tr);
    score_king_shield(p, tr);
    score_king_attacks(p, &cx, tr);
    score_bishop_pair(p, tr);
    score_rooks(p, tr);
    score_outposts(p, tr);
    score_tempo(p, tr);

    /* Whoever the evaluation currently favours gets the endgame knowledge. */
    int provisional = 0;
    for (int term = 0; term < TERM_COUNT; term++) provisional += tr->eg[WHITE][term] - tr->eg[BLACK][term];
    int strong = provisional >= 0 ? WHITE : BLACK;
    score_mop_up(p, strong, tr);
    tr->scale = (disabled_terms & (1u << TERM_COUNT)) ? EVAL_SCALE_NORMAL : endgame_scale(p, strong);

    for (int term = 0; term < TERM_COUNT; term++) {
        if (disabled_terms & (1u << term)) {
            tr->mg[WHITE][term] = tr->mg[BLACK][term] = 0;
            tr->eg[WHITE][term] = tr->eg[BLACK][term] = 0;
            continue;
        }
        if (weights.mg[term] != 100 || weights.eg[term] != 100) {
            for (int c = 0; c < 2; c++) {
                tr->mg[c][term] = tr->mg[c][term] * weights.mg[term] / 100;
                tr->eg[c][term] = tr->eg[c][term] * weights.eg[term] / 100;
            }
        }
        tr->mg_total += tr->mg[WHITE][term] - tr->mg[BLACK][term];
        tr->eg_total += tr->eg[WHITE][term] - tr->eg[BLACK][term];
    }
    int tapered = (tr->mg_total * tr->phase + tr->eg_total * (EVAL_PHASE_MAX - tr->phase)) / EVAL_PHASE_MAX;
    tr->white_score = tapered * tr->scale / EVAL_SCALE_NORMAL;
    tr->score = p->side == WHITE ? tr->white_score : -tr->white_score;
    return tr->score;
}

/* Tapered material and piece-square score only, side-to-move relative. */
static int evaluate_cheap(const Position *p, int *phase_out) {
    int mg = 0, eg = 0, phase = 0;
    for (int c = 0; c < 2; c++) {
        int sign = c == WHITE ? 1 : -1;
        for (int t = PAWN; t <= KING; t++) {
            Bitboard b = p->pc[MAKE_PIECE(c, t)];
            phase += popcount(b) * PHASE_WEIGHT[t];
            while (b) {
                int idx = table_index(c, pop_lsb(&b));
                mg += sign * (MG_VALUE[t] + pst_mg[t][idx]);
                eg += sign * (EG_VALUE[t] + pst_eg[t][idx]);
            }
        }
    }
    if (phase > EVAL_PHASE_MAX) phase = EVAL_PHASE_MAX;
    if (phase_out) *phase_out = phase;
    int white = (mg * phase + eg * (EVAL_PHASE_MAX - phase)) / EVAL_PHASE_MAX;
    return p->side == WHITE ? white : -white;
}

int evaluate_lazy(const Position *p, int alpha, int beta) {
    if (mode == EVAL_CLASSIC) return evaluate_classic(p);
    int phase;
    int cheap = evaluate_cheap(p, &phase);
    /* Sparse endgames hinge on scaling and mop-up, which the estimate ignores. */
    if (phase >= 6 && !disabled_terms && (cheap >= beta + LAZY_EVAL_MARGIN || cheap <= alpha - LAZY_EVAL_MARGIN))
        return cheap;
    return evaluate_trace(p, NULL);
}

int evaluate(const Position *p) {
    EvalCacheEntry *e = &eval_cache[p->hash & ((1u << EVAL_CACHE_BITS) - 1)];
    uint32_t check = (uint32_t)(p->hash >> 32) | 1u;
    cache_probes++;
    if (e->check == check) {
        cache_hits++;
        return e->score;
    }
    int score = mode == EVAL_CLASSIC ? evaluate_classic(p) : evaluate_trace(p, NULL);
    e->check = check;
    e->score = score;
    return score;
}

void eval_print_trace(const EvalTrace *tr, FILE *out) {
    fprintf(out, "%-16s | %6s %6s | %6s %6s | %6s %6s\n", "term", "W mg", "W eg", "B mg", "B eg", "mg", "eg");
    fprintf(out, "-----------------+---------------+---------------+--------------\n");
    for (int t = 0; t < TERM_COUNT; t++) {
        int wm = tr->mg[WHITE][t], we = tr->eg[WHITE][t], bm = tr->mg[BLACK][t], be = tr->eg[BLACK][t];
        fprintf(out, "%-16s | %6d %6d | %6d %6d | %6d %6d\n", eval_term_names[t], wm, we, bm, be, wm - bm, we - be);
    }
    fprintf(out, "-----------------+---------------+---------------+--------------\n");
    fprintf(out, "%-16s | %6s %6s | %6s %6s | %6d %6d\n", "total", "", "", "", "", tr->mg_total, tr->eg_total);
    fprintf(out, "phase %d/%d, scale %d/%d\n", tr->phase, EVAL_PHASE_MAX, tr->scale, EVAL_SCALE_NORMAL);
    fprintf(out, "white score %d cp, side to move %d cp\n", tr->white_score, tr->score);
}

bool eval_weights_load(const char *path, EvalWeights *w, char *err, size_t err_len) {
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, err_len, "cannot open %s", path);
        return false;
    }
    EvalWeights out;
    eval_weights_default(&out);
    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char name[64];
        int mg, eg;
        char extra[8];
        char *p = line;
        while (isspace((unsigned char)*p)) p++;
        if (!*p) continue;
        int got = sscanf(p, "%63s %d %d %7s", name, &mg, &eg, extra);
        if (got != 3) {
            snprintf(err, err_len, "%s:%d: expected '<term> <mg> <eg>'", path, lineno);
            fclose(f);
            return false;
        }
        int t = eval_term_from_name(name);
        if (t < 0 || t >= TERM_COUNT) {
            snprintf(err, err_len, "%s:%d: unknown evaluation term '%s'", path, lineno, name);
            fclose(f);
            return false;
        }
        if (mg < EVAL_WEIGHT_MIN || mg > EVAL_WEIGHT_MAX || eg < EVAL_WEIGHT_MIN || eg > EVAL_WEIGHT_MAX) {
            snprintf(err, err_len, "%s:%d: weights must be between %d and %d", path, lineno, EVAL_WEIGHT_MIN, EVAL_WEIGHT_MAX);
            fclose(f);
            return false;
        }
        out.mg[t] = mg;
        out.eg[t] = eg;
    }
    fclose(f);
    *w = out;
    return true;
}

bool eval_weights_save(const char *path, const EvalWeights *w, const char *comment) {
    FILE *f = fopen(path, "w");
    if (!f) return false;
    if (comment && comment[0]) fprintf(f, "# %s\n", comment);
    fprintf(f, "# term  middlegame%%  endgame%%\n");
    for (int t = 0; t < TERM_COUNT; t++) fprintf(f, "%-12s %4d %4d\n", term_short_names[t], w->mg[t], w->eg[t]);
    return fclose(f) == 0;
}

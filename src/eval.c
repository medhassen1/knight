#include <stdlib.h>
#include <string.h>

#include "eval.h"
#include "eval_classic.h"

static EvalMode mode = EVAL_FULL;

void eval_set_mode(EvalMode m) { mode = m; }
EvalMode eval_get_mode(void) { return mode; }

const char *const eval_term_names[TERM_COUNT] = {
    "material", "piece squares", "mobility", "pawn structure", "passed pawns", "king safety",
    "bishop pair", "rooks", "outposts", "mop-up", "tempo",
};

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

int evaluate_trace(const Position *p, EvalTrace *out) {
    EvalTrace local;
    EvalTrace *tr = out ? out : &local;
    memset(tr, 0, sizeof *tr);
    tr->scale = EVAL_SCALE_NORMAL;
    tr->phase = game_phase(p);

    score_material_and_squares(p, tr);

    for (int term = 0; term < TERM_COUNT; term++) {
        tr->mg_total += tr->mg[WHITE][term] - tr->mg[BLACK][term];
        tr->eg_total += tr->eg[WHITE][term] - tr->eg[BLACK][term];
    }
    int tapered = (tr->mg_total * tr->phase + tr->eg_total * (EVAL_PHASE_MAX - tr->phase)) / EVAL_PHASE_MAX;
    tr->white_score = tapered * tr->scale / EVAL_SCALE_NORMAL;
    tr->score = p->side == WHITE ? tr->white_score : -tr->white_score;
    return tr->score;
}

int evaluate(const Position *p) {
    if (mode == EVAL_CLASSIC) return evaluate_classic(p);
    return evaluate_trace(p, NULL);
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

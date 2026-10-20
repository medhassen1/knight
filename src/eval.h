#ifndef KNIGHT_EVAL_H
#define KNIGHT_EVAL_H

#include <stdio.h>

#include "position.h"

enum { VALUE_PAWN = 100, VALUE_KNIGHT = 320, VALUE_BISHOP = 330, VALUE_ROOK = 500, VALUE_QUEEN = 900 };

/* Which evaluation function evaluate() runs. */
typedef enum { EVAL_FULL, EVAL_CLASSIC } EvalMode;

/* Centipawn material value of a piece type (kings are 0). */
int piece_value(int type);

/* Choose the evaluation used by search. Defaults to EVAL_FULL. */
void eval_set_mode(EvalMode mode);
EvalMode eval_get_mode(void);

/* Build the lookup tables the evaluation needs. Called from engine_init. */
void eval_init(void);

/* Evaluation terms, reported one by one by the eval command. */
enum {
    TERM_MATERIAL,
    TERM_PST,
    TERM_MOBILITY,
    TERM_PAWNS,
    TERM_PASSERS,
    TERM_KING_SAFETY,
    TERM_BISHOP_PAIR,
    TERM_ROOKS,
    TERM_OUTPOSTS,
    TERM_MOPUP,
    TERM_TEMPO,
    TERM_COUNT
};

/* Everything evaluate() computed, split by term and colour. mg/eg are
 * centipawns from each colour's own point of view. */
typedef struct {
    int mg[2][TERM_COUNT];
    int eg[2][TERM_COUNT];
    int phase;      /* 0 = bare endgame, EVAL_PHASE_MAX = full middlegame */
    int scale;      /* endgame scale factor, 64 = no scaling */
    int mg_total;   /* White minus Black */
    int eg_total;
    int white_score; /* tapered and scaled, White's point of view */
    int score;      /* from the side to move's point of view */
} EvalTrace;

#define EVAL_PHASE_MAX 24
#define EVAL_SCALE_NORMAL 64

extern const char *const eval_term_names[TERM_COUNT];

/* Short command-line names for the terms ("mobility", "king", ...). Returns
 * the term index, TERM_COUNT for "scale" (the endgame scale factor, which is
 * not a term but can be switched off the same way), or -1 if unknown. */
int eval_term_from_name(const char *name);
const char *eval_term_short_name(int term);

/* Switch terms off (bit i = term i) so a match can measure what each one is
 * worth. Applies to evaluate() until changed; the default is no terms off. */
void eval_set_disabled_terms(unsigned mask);
unsigned eval_get_disabled_terms(void);

/* Like evaluate() but also fills in the per-term breakdown. */
int evaluate_trace(const Position *p, EvalTrace *trace);

/* Print the breakdown as a table. */
void eval_print_trace(const EvalTrace *trace, FILE *out);

/* Evaluation for search nodes that only need to know whether the score is
 * outside (alpha, beta). When a cheap material-and-square estimate is more
 * than LAZY_EVAL_MARGIN outside the window the exact value cannot matter, so
 * the estimate is returned instead of running every term. */
#define LAZY_EVAL_MARGIN 300
int evaluate_lazy(const Position *p, int alpha, int beta);

/* Static evaluation in centipawns from the side to move's point of view. */
int evaluate(const Position *p);

#endif

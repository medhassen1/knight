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

/* Static evaluation in centipawns from the side to move's point of view. */
int evaluate(const Position *p);

#endif

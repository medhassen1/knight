#ifndef KNIGHT_EVAL_H
#define KNIGHT_EVAL_H

#include "position.h"

enum { VALUE_PAWN = 100, VALUE_KNIGHT = 320, VALUE_BISHOP = 330, VALUE_ROOK = 500, VALUE_QUEEN = 900 };

/* Centipawn material value of a piece type (kings are 0). */
int piece_value(int type);

/* Static evaluation in centipawns from the side to move's point of view. */
int evaluate(const Position *p);

#endif

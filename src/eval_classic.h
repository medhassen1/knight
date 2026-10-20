#ifndef KNIGHT_EVAL_CLASSIC_H
#define KNIGHT_EVAL_CLASSIC_H

#include <stdint.h>

#include "position.h"

/* The day-1 evaluation: material plus Michniewski piece-square tables.
 * Kept as a baseline so self-play matches can compare it with the full
 * evaluation. Score is from the side to move's point of view. */
int evaluate_classic(const Position *p);

/* The raw tables: 0..4 pawn to queen, 5 king middlegame, 6 king endgame.
 * Written with rank 8 first; White indexes with (sq ^ 56), Black with sq. */
const int8_t *classic_pst(int index);

#endif

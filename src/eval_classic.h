#ifndef KNIGHT_EVAL_CLASSIC_H
#define KNIGHT_EVAL_CLASSIC_H

#include "position.h"

/* The day-1 evaluation: material plus Michniewski piece-square tables.
 * Kept as a baseline so self-play matches can compare it with the full
 * evaluation. Score is from the side to move's point of view. */
int evaluate_classic(const Position *p);

#endif

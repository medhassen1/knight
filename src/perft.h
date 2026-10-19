#ifndef KNIGHT_PERFT_H
#define KNIGHT_PERFT_H

#include "position.h"

/* Count leaf nodes of the legal move tree to the given depth. */
uint64_t perft(Position *p, int depth);

/* Print the per-move breakdown (UCI style) and return the total. */
uint64_t perft_divide(Position *p, int depth, FILE *out);

#endif

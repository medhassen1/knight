#ifndef KNIGHT_MOVEGEN_H
#define KNIGHT_MOVEGEN_H

#include "position.h"

/* Pseudo-legal moves: they may leave the mover's king in check, which
 * make_move detects. With captures_only, quiet moves are omitted but captures,
 * en passant and promotions are kept (the set quiescence search needs).
 * Returns the number of moves written to list (at most MAX_MOVES). */
int gen_moves(const Position *p, Move *list, bool captures_only);

/* Fully legal moves; the position is restored before returning. */
int gen_legal(Position *p, Move *list);

#endif

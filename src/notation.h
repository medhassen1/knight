#ifndef KNIGHT_NOTATION_H
#define KNIGHT_NOTATION_H

#include "position.h"

/* Writes e.g. "e2e4" or "e7e8q" (always NUL terminated, at most 6 bytes). */
void move_to_uci(Move m, char *buf);

/* Finds the legal move matching a UCI string; MOVE_NONE if there is none. */
Move parse_uci_move(Position *p, const char *s);

/* Standard algebraic notation, including check/mate suffix. buf >= 16 bytes. */
void move_to_san(Position *p, Move m, char *buf);

void square_to_str(int sq, char *buf);

#endif

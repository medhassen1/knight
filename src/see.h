#ifndef KNIGHT_SEE_H
#define KNIGHT_SEE_H

#include "position.h"

/* Static exchange evaluation: the material the mover nets, in centipawns,
 * if both sides keep recapturing on the destination square with their least
 * valuable attacker and either may stop at any time. Pins and checks are
 * ignored, and kings count as 20000 so a king never captures into a defended
 * square profitably. */
int see(const Position *p, Move m);

/* True when see(p, m) >= threshold. */
bool see_ge(const Position *p, Move m, int threshold);

/* Piece values used by the exchange (kings are 20000). */
int see_value(int type);

#endif

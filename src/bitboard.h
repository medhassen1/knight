#ifndef KNIGHT_BITBOARD_H
#define KNIGHT_BITBOARD_H

#include "types.h"

#define BB(s) (1ULL << (s))

static inline int lsb(Bitboard b) { return __builtin_ctzll(b); }
static inline int msb(Bitboard b) { return 63 - __builtin_clzll(b); }
static inline int popcount(Bitboard b) { return __builtin_popcountll(b); }
static inline int pop_lsb(Bitboard *b) {
    int s = lsb(*b);
    *b &= *b - 1;
    return s;
}

/* Ray directions, in the order used by the ray table. */
enum { DIR_N, DIR_NE, DIR_E, DIR_SE, DIR_S, DIR_SW, DIR_W, DIR_NW };

extern Bitboard knight_att[64];
extern Bitboard king_att[64];
extern Bitboard pawn_att[2][64];
extern Bitboard ray_bb[8][64];

void bb_init(void);

Bitboard bishop_attacks(int sq, Bitboard occ);
Bitboard rook_attacks(int sq, Bitboard occ);

static inline Bitboard queen_attacks(int sq, Bitboard occ) {
    return bishop_attacks(sq, occ) | rook_attacks(sq, occ);
}

#endif

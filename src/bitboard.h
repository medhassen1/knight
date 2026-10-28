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

/* Reference slider attacks computed ray by ray. They are slow and exist so the
 * lookup tables can be built from, and tested against, something obviously
 * correct. */
Bitboard bishop_attacks_slow(int sq, Bitboard occ);
Bitboard rook_attacks_slow(int sq, Bitboard occ);

/* Magic bitboards: the relevant occupancy bits of a slider's rays are masked,
 * multiplied by a per-square constant and shifted to give an index into a table
 * of precomputed attack sets. The constants are searched for at startup. */
typedef struct {
    Bitboard mask;     /* squares whose occupancy can change the attack set */
    Bitboard magic;
    Bitboard *table;
    int shift;
} Magic;

/* Search for a magic constant for one square by trial (slow: hundreds of
 * milliseconds for all squares). Used by `knight magics` to produce the
 * constants embedded in bitboard.c, and as a fallback. */
Bitboard bb_search_magic(int sq, bool rook);

/* How many embedded constants failed validation at startup and had to be
 * searched for again. Zero in a healthy build. */
int bb_magic_fallbacks(void);

extern Magic bishop_magic[64];
extern Magic rook_magic[64];

static inline Bitboard bishop_attacks(int sq, Bitboard occ) {
    const Magic *m = &bishop_magic[sq];
    return m->table[((occ & m->mask) * m->magic) >> m->shift];
}

static inline Bitboard rook_attacks(int sq, Bitboard occ) {
    const Magic *m = &rook_magic[sq];
    return m->table[((occ & m->mask) * m->magic) >> m->shift];
}

static inline Bitboard queen_attacks(int sq, Bitboard occ) {
    return bishop_attacks(sq, occ) | rook_attacks(sq, occ);
}

#endif

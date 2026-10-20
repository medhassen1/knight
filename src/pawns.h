#ifndef KNIGHT_PAWNS_H
#define KNIGHT_PAWNS_H

#include "position.h"

/* Pawn-structure evaluation, cached by pawn placement. Pawn structure changes
 * rarely compared with the rest of the position, so the result for each
 * arrangement of pawns is kept in a small table. */
typedef struct {
    Bitboard pawns[2];   /* the key: both sides' pawns */
    int mg[2], eg[2];    /* structure score per colour, own point of view */
    Bitboard passed[2];  /* passed pawns, used by the king-proximity term */
    bool valid;
} PawnEntry;

/* Precompute the file and span masks. Called from eval_init. */
void pawns_init(void);

/* Evaluate (or fetch from the cache) the pawn structure of a position. */
const PawnEntry *pawn_probe(const Position *p);

/* Cache statistics, for tests and tuning. */
void pawn_cache_stats(unsigned long *hits, unsigned long *misses);
void pawn_cache_clear(void);

/* Masks exposed for the other evaluation terms. */
extern Bitboard file_bb[8];
extern Bitboard adjacent_files_bb[8];
extern Bitboard forward_file_bb[2][64]; /* squares ahead on the same file */
extern Bitboard attack_span_bb[2][64];  /* squares ahead on adjacent files */

#endif

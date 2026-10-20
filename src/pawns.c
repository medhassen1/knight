#include <string.h>

#include "pawns.h"

Bitboard file_bb[8];
Bitboard adjacent_files_bb[8];
Bitboard forward_file_bb[2][64];
Bitboard attack_span_bb[2][64];

#define CACHE_SIZE 16384

static PawnEntry cache[CACHE_SIZE];
static unsigned long cache_hits, cache_misses;

/* Penalties and bonuses, indexed by the pawn's rank from its own side (0..7). */
static const int PASSED_MG[8] = {0, 2, 6, 14, 28, 50, 85, 0};
static const int PASSED_EG[8] = {0, 5, 12, 26, 50, 85, 140, 0};
static const int CONNECTED[8] = {0, 0, 3, 5, 9, 16, 28, 0};

#define DOUBLED_MG (-11)
#define DOUBLED_EG (-26)
#define ISOLATED_MG (-10)
#define ISOLATED_EG (-15)
#define BACKWARD_MG (-8)
#define BACKWARD_EG (-10)

void pawns_init(void) {
    for (int f = 0; f < 8; f++) {
        file_bb[f] = 0x0101010101010101ULL << f;
    }
    for (int f = 0; f < 8; f++) {
        adjacent_files_bb[f] = (f > 0 ? file_bb[f - 1] : 0) | (f < 7 ? file_bb[f + 1] : 0);
    }
    for (int sq = 0; sq < 64; sq++) {
        int f = FILE_OF(sq), r = RANK_OF(sq);
        Bitboard ahead_w = 0, ahead_b = 0;
        for (int rr = r + 1; rr < 8; rr++) ahead_w |= 0xFFULL << (rr * 8);
        for (int rr = r - 1; rr >= 0; rr--) ahead_b |= 0xFFULL << (rr * 8);
        forward_file_bb[WHITE][sq] = ahead_w & file_bb[f];
        forward_file_bb[BLACK][sq] = ahead_b & file_bb[f];
        attack_span_bb[WHITE][sq] = ahead_w & adjacent_files_bb[f];
        attack_span_bb[BLACK][sq] = ahead_b & adjacent_files_bb[f];
    }
    pawn_cache_clear();
}

static inline int relative_rank(int colour, int sq) { return colour == WHITE ? RANK_OF(sq) : 7 - RANK_OF(sq); }

static void evaluate_side(const Position *p, int c, PawnEntry *e) {
    int enemy = c ^ 1;
    Bitboard ours = p->pc[MAKE_PIECE(c, PAWN)];
    Bitboard theirs = p->pc[MAKE_PIECE(enemy, PAWN)];
    Bitboard b = ours;
    int mg = 0, eg = 0;
    e->passed[c] = 0;
    while (b) {
        int sq = pop_lsb(&b);
        int f = FILE_OF(sq);
        int rr = relative_rank(c, sq);
        int forward = c == WHITE ? 8 : -8;

        bool doubled = (forward_file_bb[c][sq] & ours) != 0;
        bool isolated = (adjacent_files_bb[f] & ours) == 0;
        bool passed = !doubled && ((forward_file_bb[c][sq] | attack_span_bb[c][sq]) & theirs) == 0;

        if (doubled) {
            mg += DOUBLED_MG;
            eg += DOUBLED_EG;
        }
        if (isolated) {
            mg += ISOLATED_MG;
            eg += ISOLATED_EG;
        }
        if (passed) {
            e->passed[c] |= BB(sq);
            mg += PASSED_MG[rr];
            eg += PASSED_EG[rr];
        }

        Bitboard supporters = pawn_att[enemy][sq] & ours;
        Bitboard neighbours = ((f > 0 ? BB(sq - 1) : 0) | (f < 7 ? BB(sq + 1) : 0)) & ours;
        if (supporters) {
            mg += CONNECTED[rr];
            eg += CONNECTED[rr];
        }
        if (neighbours) {
            mg += CONNECTED[rr] / 2;
            eg += CONNECTED[rr] / 2;
        }

        if (!isolated && !passed && !supporters && !neighbours && rr < 6) {
            /* No pawn beside or behind can ever support this one. */
            Bitboard behind = attack_span_bb[enemy][sq] & ours;
            int stop = sq + forward;
            if (!behind && (pawn_att[c][stop] & theirs)) {
                mg += BACKWARD_MG;
                eg += BACKWARD_EG;
            }
        }
    }
    e->mg[c] = mg;
    e->eg[c] = eg;
}

void pawn_cache_clear(void) {
    memset(cache, 0, sizeof cache);
    cache_hits = cache_misses = 0;
}

void pawn_cache_stats(unsigned long *hits, unsigned long *misses) {
    if (hits) *hits = cache_hits;
    if (misses) *misses = cache_misses;
}

const PawnEntry *pawn_probe(const Position *p) {
    Bitboard w = p->pc[MAKE_PIECE(WHITE, PAWN)];
    Bitboard bl = p->pc[MAKE_PIECE(BLACK, PAWN)];
    uint64_t key = (w * 0x9E3779B97F4A7C15ULL) ^ ((bl << 32 | bl >> 32) * 0xC2B2AE3D27D4EB4FULL);
    key ^= key >> 29;
    PawnEntry *e = &cache[key % CACHE_SIZE];
    if (e->valid && e->pawns[WHITE] == w && e->pawns[BLACK] == bl) {
        cache_hits++;
        return e;
    }
    cache_misses++;
    e->pawns[WHITE] = w;
    e->pawns[BLACK] = bl;
    e->valid = true;
    evaluate_side(p, WHITE, e);
    evaluate_side(p, BLACK, e);
    return e;
}

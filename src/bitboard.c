#include "bitboard.h"

Bitboard knight_att[64];
Bitboard king_att[64];
Bitboard pawn_att[2][64];
Bitboard ray_bb[8][64];

static const int dir_df[8] = {0, 1, 1, 1, 0, -1, -1, -1};
static const int dir_dr[8] = {1, 1, 0, -1, -1, -1, 0, 1};

/* Directions in which square indices increase; the nearest blocker is then
 * the least significant bit. For the others it is the most significant. */
static const bool dir_positive[8] = {true, true, true, false, false, false, false, true};

static Bitboard step_attacks(int sq, const int *df, const int *dr, int n) {
    Bitboard b = 0;
    int f = FILE_OF(sq), r = RANK_OF(sq);
    for (int i = 0; i < n; i++) {
        int nf = f + df[i], nr = r + dr[i];
        if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) b |= BB(SQ(nf, nr));
    }
    return b;
}

void bb_init(void) {
    static const int kn_df[8] = {1, 2, 2, 1, -1, -2, -2, -1};
    static const int kn_dr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
    for (int sq = 0; sq < 64; sq++) {
        knight_att[sq] = step_attacks(sq, kn_df, kn_dr, 8);
        king_att[sq] = step_attacks(sq, dir_df, dir_dr, 8);
        static const int w_df[2] = {-1, 1}, w_dr[2] = {1, 1};
        static const int b_df[2] = {-1, 1}, b_dr[2] = {-1, -1};
        pawn_att[WHITE][sq] = step_attacks(sq, w_df, w_dr, 2);
        pawn_att[BLACK][sq] = step_attacks(sq, b_df, b_dr, 2);
        for (int d = 0; d < 8; d++) {
            Bitboard r = 0;
            int f = FILE_OF(sq) + dir_df[d], rk = RANK_OF(sq) + dir_dr[d];
            while (f >= 0 && f < 8 && rk >= 0 && rk < 8) {
                r |= BB(SQ(f, rk));
                f += dir_df[d];
                rk += dir_dr[d];
            }
            ray_bb[d][sq] = r;
        }
    }
}

static inline Bitboard ray_attacks(int dir, int sq, Bitboard occ) {
    Bitboard a = ray_bb[dir][sq];
    Bitboard blockers = a & occ;
    if (blockers) {
        int first = dir_positive[dir] ? lsb(blockers) : msb(blockers);
        a ^= ray_bb[dir][first];
    }
    return a;
}

Bitboard bishop_attacks(int sq, Bitboard occ) {
    return ray_attacks(DIR_NE, sq, occ) | ray_attacks(DIR_SE, sq, occ) |
           ray_attacks(DIR_SW, sq, occ) | ray_attacks(DIR_NW, sq, occ);
}

Bitboard rook_attacks(int sq, Bitboard occ) {
    return ray_attacks(DIR_N, sq, occ) | ray_attacks(DIR_E, sq, occ) |
           ray_attacks(DIR_S, sq, occ) | ray_attacks(DIR_W, sq, occ);
}

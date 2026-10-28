#include <stddef.h>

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

static void bb_init_magics(void);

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
    bb_init_magics();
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

Bitboard bishop_attacks_slow(int sq, Bitboard occ) {
    return ray_attacks(DIR_NE, sq, occ) | ray_attacks(DIR_SE, sq, occ) |
           ray_attacks(DIR_SW, sq, occ) | ray_attacks(DIR_NW, sq, occ);
}

Bitboard rook_attacks_slow(int sq, Bitboard occ) {
    return ray_attacks(DIR_N, sq, occ) | ray_attacks(DIR_E, sq, occ) |
           ray_attacks(DIR_S, sq, occ) | ray_attacks(DIR_W, sq, occ);
}

Magic bishop_magic[64];
Magic rook_magic[64];
static Bitboard bishop_table[5248];  /* sum over squares of 2^(relevant bits) */
static Bitboard rook_table[102400];

/* Squares whose occupancy matters: the rays without their last square, since a
 * piece on the edge never hides anything behind it. */
static Bitboard relevant_mask(int sq, const int *dirs, int n) {
    Bitboard m = 0;
    int f0 = FILE_OF(sq), r0 = RANK_OF(sq);
    for (int i = 0; i < n; i++) {
        int d = dirs[i];
        int f = f0 + dir_df[d], r = r0 + dir_dr[d];
        while (f + dir_df[d] >= 0 && f + dir_df[d] < 8 && r + dir_dr[d] >= 0 && r + dir_dr[d] < 8) {
            m |= BB(SQ(f, r));
            f += dir_df[d];
            r += dir_dr[d];
        }
    }
    return m;
}

static uint64_t magic_rng_state = 0x2545F4914F6CDD1DULL;

static uint64_t magic_rand(void) {
    uint64_t x = magic_rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    magic_rng_state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

/* Sparse random numbers (few set bits) make good magic candidates. */
static uint64_t sparse_rand(void) { return magic_rand() & magic_rand() & magic_rand(); }

/* Subsets of a square's mask with their true attack sets (carry-rippler enumeration). */
static size_t enumerate_subsets(int sq, bool rook, Bitboard mask, Bitboard *occ, Bitboard *att) {
    size_t n = 0;
    Bitboard sub = 0;
    do {
        occ[n] = sub;
        att[n] = rook ? rook_attacks_slow(sq, sub) : bishop_attacks_slow(sq, sub);
        n++;
        sub = (sub - mask) & mask;
    } while (sub);
    return n;
}

static Bitboard square_mask(int sq, bool rook) {
    static const int rook_dirs[4] = {DIR_N, DIR_E, DIR_S, DIR_W};
    static const int bishop_dirs[4] = {DIR_NE, DIR_SE, DIR_SW, DIR_NW};
    return relevant_mask(sq, rook ? rook_dirs : bishop_dirs, 4);
}

/* Try one candidate: fill the square's slice of the table and report whether
 * it is free of harmful collisions (two occupancies sharing an index must
 * share an attack set). */
static bool try_magic(Magic *m, int sq, bool rook, Bitboard magic, Bitboard *table) {
    static Bitboard occ[4096], att[4096], used[4096];
    Bitboard mask = square_mask(sq, rook);
    int bits = popcount(mask);
    size_t size = (size_t)1 << bits;
    size_t n = enumerate_subsets(sq, rook, mask, occ, att);
    int shift = 64 - bits;
    for (size_t i = 0; i < size; i++) used[i] = ~0ULL;
    for (size_t i = 0; i < n; i++) {
        size_t idx = (size_t)((occ[i] * magic) >> shift);
        if (used[idx] == ~0ULL) used[idx] = att[i];
        else if (used[idx] != att[i]) return false;
    }
    for (size_t i = 0; i < size; i++) table[i] = used[i] == ~0ULL ? 0 : used[i];
    m->mask = mask;
    m->magic = magic;
    m->shift = shift;
    m->table = table;
    return true;
}

Bitboard bb_search_magic(int sq, bool rook) {
    static Bitboard scratch[4096];
    Magic m;
    Bitboard mask = square_mask(sq, rook);
    for (;;) {
        Bitboard magic = sparse_rand();
        if (popcount((mask * magic) & 0xFF00000000000000ULL) < 6) continue;
        if (try_magic(&m, sq, rook, magic, scratch)) return magic;
    }
}

/* Constants found by bb_search_magic (see `knight magics`). If one ever fails
 * the check in bb_init_magics a fresh one is searched for, so a bad entry costs
 * time, never correctness. */
static const Bitboard BISHOP_MAGICS[64] = {
    0x0045010808008680ULL, 0x2002080204004898ULL, 0x0210009a10400006ULL,
    0x0824050200810200ULL, 0x0006061105004090ULL, 0x00010108c0000000ULL,
    0x0814040282104004ULL, 0x0012012201106800ULL, 0x10823014100c1040ULL,
    0x0080c2088802808cULL, 0x0281108410404000ULL, 0x0101212041826200ULL,
    0x0020141028221058ULL, 0x2201020202200202ULL, 0x000082a801482000ULL,
    0x0000008401411044ULL, 0x0007103014300404ULL, 0x0002091110010100ULL,
    0x42140012040c0808ULL, 0x0800808802004020ULL, 0x90c4004210140000ULL,
    0x0800200900a01000ULL, 0x00d0400201108810ULL, 0x80820183814412a0ULL,
    0x00a01008202202b4ULL, 0x01c2021a09500402ULL, 0x0084440208042400ULL,
    0x800400400c090100ULL, 0xba10040010802100ULL, 0xd182009006005000ULL,
    0x5011021001009004ULL, 0x0020420200510400ULL, 0x0292104000468800ULL,
    0x00043009091c0500ULL, 0x0280441000020025ULL, 0x0042820080080080ULL,
    0x0440101010010040ULL, 0x1000900100808080ULL, 0x0108108120089800ULL,
    0x0044010200012682ULL, 0xc002500420900400ULL, 0x0040482210710800ULL,
    0x0002060024000200ULL, 0x0281020a44000800ULL, 0xa0021200a4000200ULL,
    0x0001301000840840ULL, 0x2868500108444220ULL, 0x0004111041000200ULL,
    0x8044020842080200ULL, 0x0000220104210200ULL, 0x0000021201044000ULL,
    0x0000280884040028ULL, 0x4012114010858003ULL, 0x0000081004082b88ULL,
    0x3892700508208002ULL, 0x00220a041b060400ULL, 0x0812020284014881ULL,
    0x010434a282103100ULL, 0x0490400824020800ULL, 0x4a20002c00208800ULL,
    0x000000a011020200ULL, 0x4002940a02482202ULL, 0x5100100202140406ULL,
    0x02102000840540c1ULL,
};
static const Bitboard ROOK_MAGICS[64] = {
    0x3280004000806190ULL, 0x1040001000200842ULL, 0x2100100841002000ULL,
    0x69000500200a1000ULL, 0x0280028008000401ULL, 0x0500040008020100ULL,
    0x988044800d001200ULL, 0x0200010040208402ULL, 0x0040800020400080ULL,
    0x11a0400020005000ULL, 0x0809002001004010ULL, 0x2801001001a08b00ULL,
    0x4001000801001004ULL, 0x0008808022000400ULL, 0x2003800200110080ULL,
    0x0224800100104080ULL, 0xc080094002402008ULL, 0x0010004020004002ULL,
    0x0025010012200048ULL, 0x0110004008004400ULL, 0x100b010004080010ULL,
    0x0001010004000208ULL, 0x8000040002100108ULL, 0x4090020000610084ULL,
    0x00c0004180008020ULL, 0x0000400080200080ULL, 0x4020008080201000ULL,
    0x0000080080801000ULL, 0x0000440280080080ULL, 0x0402000200081004ULL,
    0x0004040101000200ULL, 0xa000004200040081ULL, 0x0680800101002049ULL,
    0x0040005001402000ULL, 0x0001841004802000ULL, 0x0000100181800804ULL,
    0x0008820400800800ULL, 0x0004800400800200ULL, 0x410008300c001302ULL,
    0x4002040042000c91ULL, 0x0040408009050020ULL, 0x0410002000404000ULL,
    0x2400200043090010ULL, 0x2090001100210008ULL, 0x8a94080100050010ULL,
    0x8006002010040400ULL, 0x4088413008040022ULL, 0x0000204400820001ULL,
    0x0020208000400080ULL, 0x0010002000400040ULL, 0x0005822242120200ULL,
    0x0000800800100080ULL, 0x0808800400080080ULL, 0x1144008002000480ULL,
    0x1042000108840200ULL, 0x005044010050a200ULL, 0x0001004012002082ULL,
    0x4040802010400105ULL, 0x0400401200082082ULL, 0x0010000410082101ULL,
    0x25a2009005200802ULL, 0x0812008148041002ULL, 0x000008811a104804ULL,
    0x0000840281014922ULL,
};

static int magic_fallbacks;

int bb_magic_fallbacks(void) { return magic_fallbacks; }

static void bb_init_magics(void) {
    Bitboard *bt = bishop_table, *rt = rook_table;
    for (int sq = 0; sq < 64; sq++) {
        if (!try_magic(&bishop_magic[sq], sq, false, BISHOP_MAGICS[sq], bt)) {
            magic_fallbacks++;
            try_magic(&bishop_magic[sq], sq, false, bb_search_magic(sq, false), bt);
        }
        bt += (size_t)1 << popcount(bishop_magic[sq].mask);
        if (!try_magic(&rook_magic[sq], sq, true, ROOK_MAGICS[sq], rt)) {
            magic_fallbacks++;
            try_magic(&rook_magic[sq], sq, true, bb_search_magic(sq, true), rt);
        }
        rt += (size_t)1 << popcount(rook_magic[sq].mask);
    }
}

#ifndef KNIGHT_TEST_BOARD_H
#define KNIGHT_TEST_BOARD_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"

static void test_bitboard_attacks(void) {
    CHECK_EQ_U64(popcount(knight_att[SQ(1, 0)]), 3);
    CHECK_EQ_U64(popcount(knight_att[SQ(3, 3)]), 8);
    CHECK_EQ_U64(popcount(king_att[SQ(0, 0)]), 3);
    CHECK_EQ_U64(popcount(king_att[SQ(4, 4)]), 8);
    CHECK_EQ_U64(pawn_att[WHITE][SQ(4, 1)], BB(SQ(3, 2)) | BB(SQ(5, 2)));
    CHECK_EQ_U64(pawn_att[BLACK][SQ(0, 6)], BB(SQ(1, 5)));
    CHECK_EQ_U64(popcount(rook_attacks(SQ(0, 0), 0)), 14);
    CHECK_EQ_U64(popcount(bishop_attacks(SQ(3, 3), 0)), 13);
    CHECK_EQ_U64(popcount(queen_attacks(SQ(3, 3), 0)), 27);
    /* A blocker on d5 stops the rook ray but is itself attacked. */
    Bitboard occ = BB(SQ(3, 4));
    Bitboard att = rook_attacks(SQ(3, 0), occ);
    CHECK(att & BB(SQ(3, 4)));
    CHECK(!(att & BB(SQ(3, 5))));
    /* Negative directions stop at the nearest blocker too. */
    att = rook_attacks(SQ(3, 7), BB(SQ(3, 4)));
    CHECK(att & BB(SQ(3, 4)));
    CHECK(!(att & BB(SQ(3, 3))));
    att = bishop_attacks(SQ(7, 7), BB(SQ(4, 4)));
    CHECK(att & BB(SQ(4, 4)));
    CHECK(!(att & BB(SQ(3, 3))));
}

static void test_fen_round_trip(void) {
    static const char *fens[] = {
        STARTPOS_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq e6 0 2",
        "r3k2r/8/8/8/8/8/8/R3K2R b Kq - 12 40",
        "8/8/8/4k3/8/8/4K3/8 w - - 99 120",
    };
    Position p;
    for (size_t i = 0; i < sizeof fens / sizeof *fens; i++) {
        char out[128];
        CHECK(pos_set_fen(&p, fens[i]));
        pos_to_fen(&p, out, sizeof out);
        CHECK_STR(out, fens[i]);
        CHECK_EQ_U64(p.hash, pos_compute_hash(&p));
    }
}

static void test_fen_rejects_garbage(void) {
    Position p;
    CHECK(!pos_set_fen(&p, ""));
    CHECK(!pos_set_fen(&p, "hello world"));
    CHECK(!pos_set_fen(&p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP w KQkq - 0 1"));
    CHECK(!pos_set_fen(&p, "rnbqkbnr/pppppppp/9/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));
    CHECK(!pos_set_fen(&p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1"));
    CHECK(!pos_set_fen(&p, "8/8/8/8/8/8/8/8 w - - 0 1"));
    CHECK(!pos_set_fen(&p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq z9 0 1"));
}

static void test_castling_rights_follow_pieces(void) {
    Position p;
    /* Rights claimed without the rooks in place are discarded. */
    CHECK(pos_set_fen(&p, "4k3/8/8/8/8/8/8/4K3 w KQkq - 0 1"));
    CHECK(p.castle == 0);
    CHECK(pos_set_fen(&p, "r3k3/8/8/8/8/8/8/4K2R w KQkq - 0 1"));
    CHECK(p.castle == (CASTLE_WK | CASTLE_BQ));
}

static void test_make_unmake_restores_everything(void) {
    static const char *fens[] = {
        STARTPOS_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3",
    };
    Position p;
    for (size_t i = 0; i < sizeof fens / sizeof *fens; i++) {
        pos_set_fen(&p, fens[i]);
        char before[128], after[128];
        pos_to_fen(&p, before, sizeof before);
        uint64_t hash = p.hash;
        Bitboard all = p.all;
        Move list[MAX_MOVES];
        int n = gen_moves(&p, list, false);
        for (int k = 0; k < n; k++) {
            if (!make_move(&p, list[k])) {
                /* An illegal move must leave the position untouched. */
                CHECK_EQ_U64(p.hash, hash);
                continue;
            }
            CHECK_EQ_U64(p.hash, pos_compute_hash(&p));
            unmake_move(&p);
            pos_to_fen(&p, after, sizeof after);
            CHECK_STR(after, before);
            CHECK_EQ_U64(p.hash, hash);
            CHECK_EQ_U64(p.all, all);
        }
    }
}

static void test_incremental_hash_matches_recompute(void) {
    Position p;
    pos_startpos(&p);
    const char *line[] = {"e2e4", "d7d5", "e4d5", "g8f6", "f1b5", "c7c6", "d5c6", "b8c6",
                          "g1f3", "c8g4", "e1g1", "e7e6", "d2d4", "f8b4", "c2c3", "e8g8"};
    for (size_t i = 0; i < sizeof line / sizeof *line; i++) {
        Move m = parse_uci_move(&p, line[i]);
        CHECK(m != MOVE_NONE);
        CHECK(make_move(&p, m));
        CHECK_EQ_U64(p.hash, pos_compute_hash(&p));
    }
    CHECK(p.castle == 0);
    for (int i = 0; i < 16; i++) unmake_move(&p);
    char fen[128];
    pos_to_fen(&p, fen, sizeof fen);
    CHECK_STR(fen, STARTPOS_FEN);
}

static void test_transpositions_share_a_hash(void) {
    Position a, b;
    pos_startpos(&a);
    pos_startpos(&b);
    const char *order1[] = {"g1f3", "g8f6", "b1c3", "b8c6"};
    const char *order2[] = {"b1c3", "b8c6", "g1f3", "g8f6"};
    for (int i = 0; i < 4; i++) {
        make_move(&a, parse_uci_move(&a, order1[i]));
        make_move(&b, parse_uci_move(&b, order2[i]));
    }
    CHECK_EQ_U64(a.hash, b.hash);
}

static void test_en_passant_and_promotion_moves(void) {
    Position p;
    pos_set_fen(&p, "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3");
    Move ep = parse_uci_move(&p, "e5f6");
    CHECK(ep != MOVE_NONE);
    CHECK(make_move(&p, ep));
    CHECK(p.mailbox[SQ(5, 4)] == NO_PIECE); /* captured pawn removed from f5 */
    unmake_move(&p);
    CHECK(p.mailbox[SQ(5, 4)] == MAKE_PIECE(BLACK, PAWN));

    pos_set_fen(&p, "8/P6k/8/8/8/8/p6K/8 w - - 0 1");
    CHECK(parse_uci_move(&p, "a7a8q") != MOVE_NONE);
    CHECK(parse_uci_move(&p, "a7a8n") != MOVE_NONE);
    CHECK(parse_uci_move(&p, "a7a8") == MOVE_NONE); /* promotion piece required */
    Move list[MAX_MOVES];
    CHECK(gen_legal(&p, list) == 9); /* four promotions plus five king moves */
}

static void test_pinned_and_check_evasions(void) {
    Position p;
    Move list[MAX_MOVES];
    /* The e2 knight is pinned by the rook on e8 and cannot move. */
    pos_set_fen(&p, "4r1k1/8/8/8/8/8/4N3/4K3 w - - 0 1");
    int n = gen_legal(&p, list);
    for (int i = 0; i < n; i++) CHECK(p.mailbox[MOVE_FROM(list[i])] != MAKE_PIECE(WHITE, KNIGHT));
    /* In check from a knight: only moving the king or capturing it. */
    pos_set_fen(&p, "4k3/8/8/8/8/3n4/8/4K2R w K - 0 1");
    CHECK(in_check(&p));
    n = gen_legal(&p, list);
    for (int i = 0; i < n; i++) {
        Move m = list[i];
        CHECK(MOVE_FROM(m) == 4 || MOVE_TO(m) == SQ(3, 2));
    }
    /* Castling out of, through and into check is forbidden. */
    pos_set_fen(&p, "4k3/8/8/8/8/8/5r2/R3K2R w KQ - 0 1");
    CHECK(parse_uci_move(&p, "e1g1") == MOVE_NONE);
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1");
    CHECK(parse_uci_move(&p, "e1g1") != MOVE_NONE);
    CHECK(parse_uci_move(&p, "e1c1") != MOVE_NONE);
    pos_set_fen(&p, "4k3/8/8/8/8/8/6r1/R3K2R w KQ - 0 1"); /* g1 attacked */
    CHECK(parse_uci_move(&p, "e1g1") == MOVE_NONE);
    CHECK(parse_uci_move(&p, "e1c1") != MOVE_NONE);
}

static void test_en_passant_discovered_check_is_illegal(void) {
    Position p;
    /* Capturing en passant would expose the white king on the fifth rank. */
    pos_set_fen(&p, "8/8/8/K2pP2r/8/8/8/7k w - d6 0 1");
    CHECK(parse_uci_move(&p, "e5d6") == MOVE_NONE);
}

#endif

static uint64_t magic_test_rng = 0x1234567890ABCDEFULL;
static Bitboard magic_test_rand(void) {
    uint64_t x = magic_test_rng;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    magic_test_rng = x;
    return x;
}

static void test_magic_tables_match_the_reference_rays(void) {
    CHECK(bb_magic_fallbacks() == 0); /* every embedded constant validated at startup */
    for (int sq = 0; sq < 64; sq++) {
        CHECK(bishop_attacks(sq, 0) == bishop_attacks_slow(sq, 0));
        CHECK(rook_attacks(sq, 0) == rook_attacks_slow(sq, 0));
        CHECK(bishop_attacks(sq, ~0ULL) == bishop_attacks_slow(sq, ~0ULL));
        CHECK(rook_attacks(sq, ~0ULL) == rook_attacks_slow(sq, ~0ULL));
        for (int i = 0; i < 400; i++) {
            Bitboard occ = magic_test_rand() & magic_test_rand(); /* about a quarter of the board */
            if (i % 3 == 0) occ = magic_test_rand();
            CHECK(bishop_attacks(sq, occ) == bishop_attacks_slow(sq, occ));
            CHECK(rook_attacks(sq, occ) == rook_attacks_slow(sq, occ));
            CHECK(queen_attacks(sq, occ) == (bishop_attacks_slow(sq, occ) | rook_attacks_slow(sq, occ)));
        }
    }
}

static void test_magic_tables_ignore_irrelevant_bits(void) {
    /* The edge squares at the end of a ray, and the slider's own square, never change the result. */
    for (int sq = 0; sq < 64; sq++) {
        Bitboard occ = magic_test_rand();
        Bitboard with_self = occ | BB(sq), without_self = occ & ~BB(sq);
        CHECK(rook_attacks(sq, with_self) == rook_attacks(sq, without_self));
        CHECK(bishop_attacks(sq, with_self) == bishop_attacks(sq, without_self));
        CHECK((rook_attacks(sq, occ) & BB(sq)) == 0);
        CHECK((bishop_attacks(sq, occ) & BB(sq)) == 0);
    }
}

static void test_magic_search_finds_a_valid_constant(void) {
    /* The generator behind `knight magics`: whatever it finds must reproduce the rays. */
    for (int sq = 0; sq < 64; sq += 9) {
        for (int rook = 0; rook < 2; rook++) {
            Bitboard magic = bb_search_magic(sq, rook);
            const Magic *m = rook ? &rook_magic[sq] : &bishop_magic[sq];
            Bitboard seen[4096];
            for (int i = 0; i < 4096; i++) seen[i] = ~0ULL;
            Bitboard sub = 0;
            bool ok = true;
            do {
                size_t idx = (size_t)((sub * magic) >> m->shift);
                Bitboard want = rook ? rook_attacks_slow(sq, sub) : bishop_attacks_slow(sq, sub);
                if (seen[idx] == ~0ULL) seen[idx] = want;
                else if (seen[idx] != want) ok = false;
                sub = (sub - m->mask) & m->mask;
            } while (sub);
            CHECK(ok);
        }
    }
}

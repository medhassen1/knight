#ifndef KNIGHT_TEST_FEATURES_H
#define KNIGHT_TEST_FEATURES_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "search.h"

static void test_null_move_round_trip(void) {
    static Position p;
    const char *fens[] = {
        STARTPOS_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
    };
    for (size_t i = 0; i < sizeof fens / sizeof *fens; i++) {
        CHECK(pos_set_fen(&p, fens[i]));
        uint64_t hash = p.hash;
        int side = p.side, ep = p.ep, castle = p.castle, half = p.halfmove, full = p.fullmove, ply = p.ply;
        make_null_move(&p);
        CHECK(p.side == (side ^ 1));
        CHECK(p.ep == NO_SQUARE);
        CHECK(p.hash == pos_compute_hash(&p));
        CHECK(p.hash != hash);
        CHECK(p.halfmove == 0);
        unmake_null_move(&p);
        CHECK(p.hash == hash && p.side == side && p.ep == ep && p.castle == castle);
        CHECK(p.halfmove == half && p.fullmove == full && p.ply == ply);
    }
}

static void test_null_move_blocks_repetition_detection(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "4k3/8/8/8/8/8/8/R3K3 w - - 0 1"));
    Move a = parse_uci_move(&p, "a1a2");
    CHECK(make_move(&p, a));
    make_null_move(&p);
    Move b = parse_uci_move(&p, "a2a1");
    CHECK(make_move(&p, b));
    make_null_move(&p);
    /* The same board is back with the same side to move, but a pass in between must hide it. */
    CHECK(!is_repetition(&p));
    unmake_null_move(&p);
    unmake_move(&p);
    unmake_null_move(&p);
    unmake_move(&p);
}

#endif

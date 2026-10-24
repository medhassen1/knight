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

static void test_feature_list_parsing(void) {
    unsigned m = 12345;
    CHECK(search_parse_features("all", &m) && m == SF_ALL);
    CHECK(search_parse_features("none", &m) && m == 0);
    CHECK(search_parse_features("pvs", &m) && m == SF_PVS);
    CHECK(search_parse_features("pvs,lmr,nmp", &m) && m == (SF_PVS | SF_LMR | SF_NMP));
    CHECK(search_parse_features("all,-lmr", &m) && m == (SF_ALL & ~SF_LMR));
    CHECK(search_parse_features("-lmr,-nmp", &m) && m == (SF_ALL & ~(SF_LMR | SF_NMP)));
    CHECK(search_parse_features("none,see,hist", &m) && m == (SF_SEE | SF_HIST));
    m = 77;
    CHECK(!search_parse_features("pvs,bogus", &m) && m == 77);
    CHECK(!search_parse_features("-", &m));
    for (int i = 0; i < SF_COUNT; i++) {
        unsigned one = 0;
        CHECK(search_parse_features(search_feature_name(i), &one) && one == (1u << i));
    }
    CHECK(strcmp(search_feature_name(SF_COUNT), "?") == 0);
}

static void test_feature_selection_round_trips(void) {
    unsigned saved = search_features();
    search_set_features(SF_PVS | SF_LMR);
    CHECK(search_features() == (SF_PVS | SF_LMR));
    search_set_features(~0u);
    CHECK(search_features() == SF_ALL);
    search_set_features(saved);
}

#endif

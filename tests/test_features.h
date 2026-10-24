#ifndef KNIGHT_TEST_FEATURES_H
#define KNIGHT_TEST_FEATURES_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "search.h"
#include "tt.h"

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

static void test_tt_bucket_replaces_the_shallowest_entry(void) {
    CHECK(tt_resize(1));
    uint64_t buckets = tt_entries() / TT_BUCKET;
    uint64_t base = 77;
    /* Fill one bucket, then add one more key that maps to it. */
    for (int i = 0; i < TT_BUCKET; i++) tt_store(base + (uint64_t)i * buckets, 5 + i, 10, TT_EXACT, MOVE_NONE);
    for (int i = 0; i < TT_BUCKET; i++) CHECK(tt_probe(base + (uint64_t)i * buckets) != NULL);
    uint64_t extra = base + (uint64_t)TT_BUCKET * buckets;
    tt_store(extra, 9, 33, TT_LOWER, MAKE_MOVE(1, 2, 0));
    CHECK(tt_probe(extra) != NULL);
    CHECK(tt_probe(base) == NULL); /* depth 5 was the least valuable */
    for (int i = 1; i < TT_BUCKET; i++) CHECK(tt_probe(base + (uint64_t)i * buckets) != NULL);
    tt_resize(16);
}

static void test_tt_prefers_to_evict_old_searches(void) {
    CHECK(tt_resize(1));
    uint64_t buckets = tt_entries() / TT_BUCKET;
    uint64_t base = 5;
    tt_store(base, 10, 1, TT_EXACT, MOVE_NONE); /* deeper than the rest, but from an old search */
    tt_new_search();
    tt_new_search();
    for (int i = 1; i < TT_BUCKET; i++) tt_store(base + (uint64_t)i * buckets, 6, 1, TT_EXACT, MOVE_NONE);
    uint64_t extra = base + (uint64_t)TT_BUCKET * buckets;
    tt_store(extra, 4, 1, TT_EXACT, MOVE_NONE);
    CHECK(tt_probe(extra) != NULL);
    CHECK(tt_probe(base) == NULL); /* two searches old: 10 - 16 < 6, so age outweighs depth */
    tt_resize(16);
}

static void test_tt_same_key_is_overwritten_in_place(void) {
    CHECK(tt_resize(1));
    tt_store(999, 3, 5, TT_UPPER, MAKE_MOVE(8, 16, 0));
    tt_store(999, 2, 7, TT_EXACT, MOVE_NONE);
    const TTEntry *e = tt_probe(999);
    CHECK(e && e->score == 7 && e->depth == 2 && e->flag == TT_EXACT && e->move == MAKE_MOVE(8, 16, 0));
    tt_resize(16);
}

static void test_tt_hashfull_counts_recent_entries(void) {
    CHECK(tt_resize(1));
    CHECK(tt_hashfull() == 0);
    uint64_t buckets = tt_entries() / TT_BUCKET;
    /* Fill the 250 buckets that cover the first 1000 entries. */
    for (uint64_t b = 0; b < 250; b++)
        for (uint64_t i = 0; i < TT_BUCKET; i++) tt_store(b + i * buckets, 1, 0, TT_EXACT, MOVE_NONE);
    CHECK(tt_hashfull() == 1000);
    tt_new_search();
    CHECK(tt_hashfull() == 0); /* nothing written during the new search yet */
    tt_resize(16);
}

#endif

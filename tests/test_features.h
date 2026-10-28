#ifndef KNIGHT_TEST_FEATURES_H
#define KNIGHT_TEST_FEATURES_H

#include <stdlib.h>

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "bench.h"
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

/* ---- search technique tests ------------------------------------------------ */

static SearchResult run_depth_with(Position *p, int depth, unsigned features) {
    unsigned saved = search_features();
    search_set_features(features);
    Limits lim = {0};
    lim.depth = depth;
    tt_clear();
    search_reset();
    SearchResult r = search_run(p, &lim, false);
    search_set_features(saved);
    return r;
}

/* The feature sets every technique test runs under: none, each alone, and all. */
static unsigned feature_sets(int i) {
    if (i == 0) return 0;
    if (i <= SF_COUNT) return 1u << (i - 1);
    return SF_ALL;
}
#define FEATURE_SET_COUNT (SF_COUNT + 2)

/* Exhaustive proof that the side to move can force mate within n moves. */
static bool mate_within(Position *p, int n) {
    Move list[MAX_MOVES];
    int cnt = gen_legal(p, list);
    for (int i = 0; i < cnt; i++) {
        make_move(p, list[i]);
        Move replies[MAX_MOVES];
        int r = gen_legal(p, replies);
        bool wins;
        if (r == 0) {
            wins = in_check(p);
        } else if (n > 1) {
            wins = true;
            for (int j = 0; j < r && wins; j++) {
                make_move(p, replies[j]);
                wins = mate_within(p, n - 1);
                unmake_move(p);
            }
        } else {
            wins = false;
        }
        unmake_move(p);
        if (wins) return true;
    }
    return false;
}

/* Smallest n (1..max) with a forced mate in n for the side to move, or 0. */
static int mate_distance(Position *p, int max) {
    for (int n = 1; n <= max; n++)
        if (mate_within(p, n)) return n;
    return 0;
}

static uint64_t feat_rng = 0x2545F4914F6CDD1DULL;
static uint64_t feat_rand(void) {
    feat_rng ^= feat_rng << 13;
    feat_rng ^= feat_rng >> 7;
    feat_rng ^= feat_rng << 17;
    return feat_rng;
}

/* A random sparse position with white to move and the black king not in check. */
static bool random_sparse_position(Position *p) {
    char board[64];
    memset(board, 0, sizeof board);
    int wk = (int)(feat_rand() % 64), bk = (int)(feat_rand() % 64);
    if (wk == bk || (abs(FILE_OF(wk) - FILE_OF(bk)) <= 1 && abs(RANK_OF(wk) - RANK_OF(bk)) <= 1)) return false;
    board[wk] = 'K';
    board[bk] = 'k';
    const char *white = "QRRBNP", *black = "qrrbnp";
    int extras = 1 + (int)(feat_rand() % 3);
    for (int i = 0; i < extras; i++) {
        int sq = (int)(feat_rand() % 64);
        if (board[sq]) continue;
        bool is_white = feat_rand() % 3 != 0; /* mostly white pieces so mates are common */
        char pc = (is_white ? white : black)[feat_rand() % 6];
        if ((pc == 'P' || pc == 'p') && (RANK_OF(sq) == 0 || RANK_OF(sq) == 7)) continue;
        board[sq] = pc;
    }
    char fen[100], *o = fen;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            char c = board[SQ(f, r)];
            if (!c) {
                empty++;
                continue;
            }
            if (empty) *o++ = (char)('0' + empty);
            empty = 0;
            *o++ = c;
        }
        if (empty) *o++ = (char)('0' + empty);
        if (r) *o++ = '/';
    }
    strcpy(o, " w - - 0 1");
    if (!pos_set_fen(p, fen)) return false;
    return !attacked(p, king_sq(p, BLACK), WHITE);
}

static void test_mate_search_is_sound_and_complete_in_every_configuration(void) {
    static Position p;
    int mates = 0, tried = 0;
    for (int i = 0; i < 600 && mates < 40; i++) {
        if (!random_sparse_position(&p)) continue;
        int truth = mate_distance(&p, 2);
        tried++;
        for (int f = 0; f < FEATURE_SET_COUNT; f += (f == 0 ? 1 : 3)) {
            Position q = p;
            SearchResult r = run_depth_with(&q, truth ? 2 * truth + 2 : 6, feature_sets(f));
            if (truth) {
                if (r.score != MATE - (2 * truth - 1)) {
                    char fen[100];
                    pos_to_fen(&p, fen, sizeof fen);
                    printf("  features %u: %s: want mate in %d, got score %d\n", feature_sets(f), fen, truth, r.score);
                }
                CHECK(r.score == MATE - (2 * truth - 1));
            } else {
                /* No forced mate within two moves: the search may not claim one. */
                CHECK(r.score < MATE - 3);
            }
        }
        if (truth) mates++;
    }
    CHECK(mates >= 15);
    CHECK(tried >= 100);
}

static void test_every_technique_returns_legal_moves(void) {
    static Position p;
    uint64_t x = 0xD1B54A32D192ED03ULL;
    for (int game = 0; game < 6; game++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 60; ply++) {
            Move legal[MAX_MOVES];
            int n = gen_legal(&p, legal);
            if (n == 0 || is_draw(&p)) break;
            if (ply % 6 == 0) {
                for (int f = 0; f < FEATURE_SET_COUNT; f++) {
                    Position q = p;
                    SearchResult r = run_depth_with(&q, 4, feature_sets(f));
                    bool ok = false;
                    for (int i = 0; i < n; i++) ok |= legal[i] == r.best;
                    CHECK(ok);
                    CHECK(q.hash == p.hash); /* the position is restored */
                }
            }
            x ^= x << 13;
            x ^= x >> 7;
            x ^= x << 17;
            make_move(&p, legal[x % (uint64_t)n]);
        }
    }
}

static void test_search_is_deterministic_for_every_configuration(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"));
    for (int f = 0; f < FEATURE_SET_COUNT; f++) {
        Position a = p, b = p;
        SearchResult ra = run_depth_with(&a, 5, feature_sets(f));
        SearchResult rb = run_depth_with(&b, 5, feature_sets(f));
        CHECK(ra.best == rb.best && ra.score == rb.score && ra.nodes == rb.nodes);
    }
}

static void test_node_limit_holds_with_every_technique(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    unsigned saved = search_features();
    search_set_features(SF_ALL);
    Limits lim = {0};
    lim.max_nodes = 20000;
    tt_clear();
    search_reset();
    SearchResult r = search_run(&p, &lim, false);
    search_set_features(saved);
    CHECK(r.nodes <= 20000 + 4096);
    CHECK(r.best != MOVE_NONE);
}

static void test_searchmoves_restricts_the_root(void) {
    static Position p;
    pos_startpos(&p);
    Limits lim = {0};
    lim.depth = 4;
    lim.searchmoves[0] = parse_uci_move(&p, "a2a3");
    lim.searchmoves[1] = parse_uci_move(&p, "h2h3");
    lim.n_searchmoves = 2;
    tt_clear();
    search_reset();
    SearchResult r = search_run(&p, &lim, false);
    CHECK(r.best == lim.searchmoves[0] || r.best == lim.searchmoves[1]);
}

static void test_mate_limit_stops_the_search_early(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1"));
    Limits lim = {0};
    lim.mate = 1;
    lim.depth = 30;
    tt_clear();
    search_reset();
    SearchResult r = search_run(&p, &lim, false);
    char mv[8];
    move_to_uci(r.best, mv);
    CHECK_STR(mv, "a1a8");
    CHECK(r.depth <= 3);
}

static void test_losing_captures_are_not_played(void) {
    static Position p;
    for (int f = 0; f < FEATURE_SET_COUNT; f++) {
        /* The queen could take a pawn, but the pawn on e6 would take the queen. */
        CHECK(pos_set_fen(&p, "4k3/8/4p3/3p4/8/8/8/3QK3 w - - 0 1"));
        Move bad = parse_uci_move(&p, "d1d5");
        SearchResult r = run_depth_with(&p, 5, feature_sets(f));
        CHECK(r.best != bad);
        /* Black, with a free rook to take, takes it. */
        CHECK(pos_set_fen(&p, "4k3/8/8/8/3r4/8/8/3RK3 w - - 0 1"));
        r = run_depth_with(&p, 5, feature_sets(f));
        CHECK(r.best == parse_uci_move(&p, "d1d4"));
    }
}

/* The node totals below are a fingerprint of the search. If a deliberate change
 * to the search or evaluation moves them, update them in the same commit and
 * say why in the message; an accidental change shows up as a failure here. */
static void test_bench_signature_matches_the_recorded_value(void) {
    unsigned saved = search_features();
    search_set_features(SF_DEFAULT);
    CHECK_EQ_U64(bench_nodes(5), 30906);
    CHECK_EQ_U64(bench_nodes(6), 63201);
    search_set_features(0);
    CHECK_EQ_U64(bench_nodes(5), 366389); /* no extensions: this was 513715 before the check extension became switchable */
    search_set_features(saved);
}

/* The same fingerprint with the weights the engine ships: this is the search
 * and evaluation a game actually plays. The neutral values above guard the raw
 * terms; these guard the tuned table. */
static void test_bench_signature_with_shipped_weights(void) {
    unsigned saved = search_features();
    EvalWeights saved_weights, shipped;
    eval_get_weights(&saved_weights);
    eval_weights_shipped(&shipped);
    eval_set_weights(&shipped);
    search_set_features(SF_DEFAULT);
    CHECK_EQ_U64(bench_nodes(5), 28620);
    CHECK_EQ_U64(bench_nodes(6), 52352);
    eval_set_weights(&saved_weights);
    search_set_features(saved);
}

static void test_bench_signature_is_stable(void) {
    unsigned saved = search_features();
    search_set_features(SF_DEFAULT);
    uint64_t first = bench_nodes(5);
    uint64_t second = bench_nodes(5);
    search_set_features(saved);
    CHECK(first > 1000);
    CHECK_EQ_U64(first, second);
}

#endif

#ifndef KNIGHT_TEST_EVALCACHE_H
#define KNIGHT_TEST_EVALCACHE_H

#include "eval.h"
#include "eval_classic.h"
#include "harness.h"
#include "movegen.h"
#include "position.h"

/* Walk random games and call fn on every position reached. */
typedef void (*PosFn)(Position *p);
static void for_random_positions(int games, uint64_t seed, PosFn fn) {
    static Position p;
    uint64_t x = seed;
    for (int g = 0; g < games; g++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 60; ply++) {
            Move legal[MAX_MOVES];
            int n = gen_legal(&p, legal);
            if (n == 0 || is_draw(&p)) break;
            x ^= x << 13; x ^= x >> 7; x ^= x << 17;
            if (!make_move(&p, legal[x % (uint64_t)n])) break;
            fn(&p);
        }
    }
}

static int cache_mismatches;
static void compare_cached_with_direct(Position *p) {
    int direct = eval_get_mode() == EVAL_CLASSIC ? evaluate_classic(p) : evaluate_trace(p, NULL);
    if (evaluate(p) != direct) cache_mismatches++; /* a miss computes it */
    if (evaluate(p) != direct) cache_mismatches++; /* a hit returns it */
}

static void test_eval_cache_never_changes_a_result(void) {
    eval_cache_clear();
    cache_mismatches = 0;
    for_random_positions(30, 555, compare_cached_with_direct);
    CHECK(cache_mismatches == 0);
    eval_set_mode(EVAL_CLASSIC);
    for_random_positions(10, 556, compare_cached_with_direct);
    eval_set_mode(EVAL_FULL);
    CHECK(cache_mismatches == 0);
}

static void test_eval_cache_counts_hits(void) {
    eval_cache_clear();
    eval_cache_reset_stats();
    static Position p;
    pos_startpos(&p);
    int a = evaluate(&p), b = evaluate(&p), c = evaluate(&p);
    long probes, hits;
    eval_cache_stats(&probes, &hits);
    CHECK(a == b && b == c);
    CHECK(probes == 3 && hits == 2);
    eval_cache_clear();
    evaluate(&p);
    eval_cache_stats(&probes, &hits);
    CHECK(probes == 4 && hits == 2); /* the cleared cache missed */
    eval_cache_reset_stats();
    eval_cache_stats(&probes, &hits);
    CHECK(probes == 0 && hits == 0);
}

static void test_eval_cache_is_cleared_when_settings_change(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "r2q1rk1/ppp2ppp/2np1n2/2b1p1B1/2B1P1b1/2NP1N2/PPP2PPP/R2Q1RK1 w - - 4 8"));
    EvalWeights saved, w;
    eval_get_weights(&saved);
    eval_weights_default(&w);
    eval_set_weights(&w);
    int base = evaluate(&p);

    w.mg[TERM_PST] = 300;
    w.eg[TERM_PST] = 300;
    eval_set_weights(&w); /* the cache holds `base`; the new weights must not see it */
    int heavier = evaluate(&p);
    CHECK(heavier != base);
    CHECK(heavier == evaluate_trace(&p, NULL));

    eval_weights_default(&w);
    eval_set_weights(&w);
    CHECK(evaluate(&p) == base);

    eval_set_disabled_terms(1u << TERM_PST);
    int no_pst = evaluate(&p);
    CHECK(no_pst != base);
    eval_set_disabled_terms(0);
    CHECK(evaluate(&p) == base);

    int full = evaluate(&p);
    eval_set_mode(EVAL_CLASSIC);
    int classic = evaluate(&p);
    CHECK(classic != full);
    eval_set_mode(EVAL_FULL);
    CHECK(evaluate(&p) == full);
    eval_set_weights(&saved);
}

static void test_eval_cache_separates_the_two_sides_to_move(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3"));
    int white_to_move = evaluate(&p);
    make_null_move(&p);
    int black_to_move = evaluate(&p);
    CHECK(white_to_move != black_to_move); /* different hash, different entry, tempo flips */
    unmake_null_move(&p);
    CHECK(evaluate(&p) == white_to_move);
}

#endif

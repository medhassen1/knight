#ifndef KNIGHT_TEST_WEIGHTS_H
#define KNIGHT_TEST_WEIGHTS_H

#include <stdio.h>
#include <unistd.h>

#include "eval.h"
#include "harness.h"
#include "position.h"

/* The unit tests of individual evaluation terms describe the raw terms, so the
 * test driver switches to the neutral weights before running them and keeps
 * what the engine started with here. */
static EvalWeights startup_weights;

static void capture_startup_weights_and_go_neutral(void) {
    eval_get_weights(&startup_weights);
    EvalWeights neutral;
    eval_weights_default(&neutral);
    eval_set_weights(&neutral);
}

static const char *const WEIGHT_FENS[] = {
    STARTPOS_FEN,
    "r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4",
    "r2q1rk1/ppp2ppp/2np1n2/2b1p1B1/2B1P1b1/2NP1N2/PPP2PPP/R2Q1RK1 w - - 4 8",
    "8/5pk1/6p1/3P4/2K5/8/8/8 w - - 0 1",
    "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1",
};

static void test_weights_default_leave_the_evaluation_unchanged(void) {
    EvalWeights saved, def;
    eval_get_weights(&saved);
    eval_weights_default(&def);
    CHECK(eval_weights_are_default(&def));
    static Position p;
    for (size_t i = 0; i < sizeof WEIGHT_FENS / sizeof *WEIGHT_FENS; i++) {
        CHECK(pos_set_fen(&p, WEIGHT_FENS[i]));
        eval_set_weights(&def);
        int base = evaluate(&p);
        EvalTrace tr;
        CHECK(evaluate_trace(&p, &tr) == base);
    }
    eval_set_weights(&saved);
}

static void test_weights_scale_a_single_term(void) {
    EvalWeights saved, w;
    eval_get_weights(&saved);
    eval_weights_default(&w);
    static Position p;
    CHECK(pos_set_fen(&p, "r2q1rk1/ppp2ppp/2np1n2/2b1p1B1/2B1P1b1/2NP1N2/PPP2PPP/R2Q1RK1 w - - 4 8"));
    eval_set_weights(&w);
    EvalTrace base;
    evaluate_trace(&p, &base);
    CHECK(base.mg[WHITE][TERM_MOBILITY] != 0);

    /* Doubling the mobility term doubles its per-colour values. */
    w.mg[TERM_MOBILITY] = 200;
    w.eg[TERM_MOBILITY] = 200;
    eval_set_weights(&w);
    EvalTrace doubled;
    evaluate_trace(&p, &doubled);
    for (int c = 0; c < 2; c++) {
        CHECK(doubled.mg[c][TERM_MOBILITY] == base.mg[c][TERM_MOBILITY] * 2);
        CHECK(doubled.eg[c][TERM_MOBILITY] == base.eg[c][TERM_MOBILITY] * 2);
        CHECK(doubled.mg[c][TERM_PAWNS] == base.mg[c][TERM_PAWNS]); /* other terms untouched */
    }

    /* Zero removes it, exactly as disabling the term does. */
    w.mg[TERM_MOBILITY] = w.eg[TERM_MOBILITY] = 0;
    eval_set_weights(&w);
    int zeroed = evaluate(&p);
    EvalWeights def;
    eval_weights_default(&def);
    eval_set_weights(&def);
    eval_set_disabled_terms(1u << TERM_MOBILITY);
    CHECK(evaluate(&p) == zeroed);
    eval_set_disabled_terms(0);
    eval_set_weights(&saved);
}

static void test_weights_middlegame_and_endgame_are_independent(void) {
    EvalWeights saved, w;
    eval_get_weights(&saved);
    eval_weights_default(&w);
    static Position p;
    CHECK(pos_set_fen(&p, "8/5pk1/6p1/3P4/2K5/8/8/8 w - - 0 1")); /* a bare endgame: phase 0 */
    eval_set_weights(&w);
    int base = evaluate(&p);
    w.mg[TERM_PASSERS] = 400; /* middlegame weights cannot matter at phase 0 */
    eval_set_weights(&w);
    CHECK(evaluate(&p) == base);
    w.mg[TERM_PASSERS] = 100;
    w.eg[TERM_PASSERS] = 300;
    eval_set_weights(&w);
    CHECK(evaluate(&p) != base);
    eval_set_weights(&saved);
}

static void test_weights_file_round_trip(void) {
    char path[64], err[200] = "";
    snprintf(path, sizeof path, "/tmp/knight-weights-%d.txt", (int)getpid());
    EvalWeights w, back;
    eval_weights_default(&w);
    w.mg[TERM_KING_SAFETY] = 130;
    w.eg[TERM_ROOKS] = 55;
    w.mg[TERM_TEMPO] = 0;
    CHECK(eval_weights_save(path, &w, "round trip test"));
    CHECK(eval_weights_load(path, &back, err, sizeof err));
    for (int t = 0; t < TERM_COUNT; t++) CHECK(back.mg[t] == w.mg[t] && back.eg[t] == w.eg[t]);
    unlink(path);
}

static int write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fputs(text, f);
    fclose(f);
    return 1;
}

static void test_weights_file_rejects_bad_input(void) {
    char path[64], err[200] = "";
    EvalWeights w;
    snprintf(path, sizeof path, "/tmp/knight-weights-bad-%d.txt", (int)getpid());
    CHECK(write_text(path, "# comment\nmobility 120 80   # trailing comment\n\nking 90 110\n"));
    CHECK(eval_weights_load(path, &w, err, sizeof err));
    CHECK(w.mg[TERM_MOBILITY] == 120 && w.eg[TERM_MOBILITY] == 80 && w.mg[TERM_KING_SAFETY] == 90);
    CHECK(w.mg[TERM_PAWNS] == 100); /* unmentioned terms stay at 100 */

    CHECK(write_text(path, "frobnicate 100 100\n"));
    CHECK(!eval_weights_load(path, &w, err, sizeof err) && strstr(err, "unknown evaluation term") != NULL);
    CHECK(write_text(path, "mobility 100\n"));
    CHECK(!eval_weights_load(path, &w, err, sizeof err) && strstr(err, "expected") != NULL);
    CHECK(write_text(path, "mobility 100 900\n"));
    CHECK(!eval_weights_load(path, &w, err, sizeof err) && strstr(err, "between") != NULL);
    CHECK(write_text(path, "mobility 100 100 extra\n"));
    CHECK(!eval_weights_load(path, &w, err, sizeof err));
    CHECK(!eval_weights_load("/nonexistent/weights.txt", &w, err, sizeof err) && strstr(err, "cannot open") != NULL);
    unlink(path);
}

static void test_shipped_weights_are_what_the_engine_starts_with(void) {
    EvalWeights shipped, neutral;
    eval_weights_shipped(&shipped);
    eval_weights_default(&neutral);
    for (int t = 0; t < TERM_COUNT; t++) {
        CHECK(startup_weights.mg[t] == shipped.mg[t] && startup_weights.eg[t] == shipped.eg[t]);
        CHECK(shipped.mg[t] >= EVAL_WEIGHT_MIN && shipped.mg[t] <= EVAL_WEIGHT_MAX);
        CHECK(shipped.eg[t] >= EVAL_WEIGHT_MIN && shipped.eg[t] <= EVAL_WEIGHT_MAX);
    }
    CHECK(!eval_weights_are_default(&shipped)); /* it really is a tuned table */
    CHECK(eval_weights_are_default(&neutral));
}

static void test_shipped_weights_survive_a_save_and_load(void) {
    char path[64], err[200] = "";
    snprintf(path, sizeof path, "/tmp/knight-shipped-%d.txt", (int)getpid());
    EvalWeights shipped, back;
    eval_weights_shipped(&shipped);
    CHECK(eval_weights_save(path, &shipped, "shipped weights"));
    CHECK(eval_weights_load(path, &back, err, sizeof err));
    for (int t = 0; t < TERM_COUNT; t++) CHECK(back.mg[t] == shipped.mg[t] && back.eg[t] == shipped.eg[t]);
    unlink(path);
}

#endif

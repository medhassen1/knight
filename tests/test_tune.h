#ifndef KNIGHT_TEST_TUNE_H
#define KNIGHT_TEST_TUNE_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "harness.h"
#include "movegen.h"
#include "tune.h"

/* Random-game positions, labelled by a "teacher" evaluation with known weights:
 * result = sigmoid(k * teacher score). A tuner that works must recover the
 * teacher's weights, or at least move towards them and cut the error. */
static TuneSet teacher_set(const EvalWeights *teacher, double k, int games, uint64_t seed) {
    TuneSet set;
    set.n = 0;
    set.s = malloc((size_t)games * 40 * sizeof *set.s);
    static Position p;
    uint64_t x = seed;
    for (int g = 0; g < games; g++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 70; ply++) {
            Move legal[MAX_MOVES];
            int n = gen_legal(&p, legal);
            if (n == 0 || is_draw(&p)) break;
            x ^= x << 13; x ^= x >> 7; x ^= x << 17;
            if (!make_move(&p, legal[x % (uint64_t)n])) break;
            if (ply >= 8 && ply % 2 == 0 && !in_check(&p) && set.n < games * 40) {
                TuneSample *d = &set.s[set.n];
                tune_sample_from_position(&p, 0.5, d);
                double score = tune_score(d, teacher);
                d->result = (float)(1.0 / (1.0 + exp(-k * score)));
                set.n++;
            }
        }
    }
    return set;
}

static void test_tune_model_matches_the_engine_evaluation(void) {
    EvalWeights saved, w;
    eval_get_weights(&saved);
    eval_weights_default(&w);
    w.mg[TERM_MOBILITY] = 140;
    w.eg[TERM_KING_SAFETY] = 60;
    w.mg[TERM_PAWNS] = 180;
    TuneSet set = teacher_set(&w, 0.004, 25, 12345);
    CHECK(set.n > 300);
    /* The model scores a position from its stored per-term values; the engine
     * evaluates it directly. They differ only by integer rounding. */
    static Position p;
    uint64_t x = 12345;
    int checked = 0;
    for (int g = 0; g < 25 && checked < 200; g++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 70; ply++) {
            Move legal[MAX_MOVES];
            int n = gen_legal(&p, legal);
            if (n == 0 || is_draw(&p)) break;
            x ^= x << 13; x ^= x >> 7; x ^= x << 17;
            if (!make_move(&p, legal[x % (uint64_t)n])) break;
            if (ply >= 8 && ply % 2 == 0 && !in_check(&p) && checked < 200) {
                TuneSample d;
                tune_sample_from_position(&p, 0.5, &d);
                eval_set_weights(&w);
                EvalTrace tr;
                evaluate_trace(&p, &tr);
                eval_set_weights(&saved);
                CHECK(fabs(tune_score(&d, &w) - tr.white_score) <= 30.0);
                checked++;
            }
        }
    }
    CHECK(checked > 100);
    tune_free(&set);
}

static void test_tune_fit_k_recovers_the_planted_constant(void) {
    EvalWeights def;
    eval_weights_default(&def);
    TuneSet set = teacher_set(&def, 0.0047, 40, 777);
    double k = tune_fit_k(set.s, set.n, &def);
    CHECK(fabs(k - 0.0047) < 0.0002);
    CHECK(tune_error(set.s, set.n, &def, k) < 1e-6);
    CHECK(tune_error(set.s, set.n, &def, 0.02) > 1e-4); /* a wrong constant fits worse */
    tune_free(&set);
}

static void test_tune_recovers_planted_weights(void) {
    EvalWeights teacher;
    eval_weights_default(&teacher);
    teacher.mg[TERM_MOBILITY] = 170;
    teacher.eg[TERM_PASSERS] = 40;
    TuneSet set = teacher_set(&teacher, 0.004, 120, 2024);
    CHECK(set.n > 2000);
    TuneConfig cfg = tune_default_config();
    TuneResult r;
    CHECK(tune_run(&set, &cfg, &r));
    CHECK(r.train_after < r.train_before * 0.5);
    CHECK(r.hold_after < r.hold_before * 0.5); /* the gain carries over to unseen positions */
    CHECK(r.weights.mg[TERM_MOBILITY] >= 140);  /* moved towards 170 */
    CHECK(r.weights.eg[TERM_PASSERS] <= 70);    /* moved towards 40 */
    CHECK(r.train_n + r.hold_n == set.n);
    CHECK(r.hold_n > set.n / 20 && r.hold_n < set.n / 5);
    tune_free(&set);
}

static void test_tune_leaves_correct_weights_alone(void) {
    EvalWeights def;
    eval_weights_default(&def);
    TuneSet set = teacher_set(&def, 0.004, 80, 31337);
    TuneConfig cfg = tune_default_config();
    TuneResult r;
    CHECK(tune_run(&set, &cfg, &r));
    CHECK(eval_weights_are_default(&r.weights)); /* the data came from the default weights: nothing to improve */
    CHECK(r.train_after <= r.train_before);
    tune_free(&set);
}

static void test_tune_term_mask_limits_the_search(void) {
    EvalWeights teacher;
    eval_weights_default(&teacher);
    teacher.mg[TERM_MOBILITY] = 200;
    teacher.mg[TERM_KING_SAFETY] = 30;
    TuneSet set = teacher_set(&teacher, 0.004, 100, 99);
    TuneConfig cfg = tune_default_config();
    cfg.term_mask = 1u << TERM_KING_SAFETY;
    TuneResult r;
    CHECK(tune_run(&set, &cfg, &r));
    CHECK(r.weights.mg[TERM_MOBILITY] == 100 && r.weights.eg[TERM_MOBILITY] == 100); /* masked out */
    CHECK(r.weights.mg[TERM_KING_SAFETY] < 100);                                      /* free to move */
    tune_free(&set);
}

static void test_tune_regularisation_pulls_towards_the_default(void) {
    EvalWeights teacher;
    eval_weights_default(&teacher);
    teacher.mg[TERM_MOBILITY] = 250;
    TuneSet set = teacher_set(&teacher, 0.004, 100, 4242);
    TuneConfig free_cfg = tune_default_config(), strong = tune_default_config();
    strong.lambda = 1.0; /* a very heavy penalty */
    TuneResult a, b;
    CHECK(tune_run(&set, &free_cfg, &a));
    CHECK(tune_run(&set, &strong, &b));
    CHECK(abs(b.weights.mg[TERM_MOBILITY] - 100) < abs(a.weights.mg[TERM_MOBILITY] - 100));
    CHECK(b.train_after >= a.train_after); /* the penalty costs fit */
    tune_free(&set);
}

static void test_tune_refuses_tiny_data_sets(void) {
    EvalWeights def;
    eval_weights_default(&def);
    TuneSet set = teacher_set(&def, 0.004, 2, 5);
    TuneConfig cfg = tune_default_config();
    TuneResult r;
    CHECK(set.n < 100);
    CHECK(!tune_run(&set, &cfg, &r));
    tune_free(&set);
}

static void test_tune_loads_files_and_skips_bad_lines(void) {
    char path[64], err[200] = "";
    snprintf(path, sizeof path, "/tmp/knight-tune-load-%d.epd", (int)getpid());
    FILE *f = fopen(path, "w");
    fprintf(f, "# a comment\n");
    fprintf(f, "%s c9 \"1/2-1/2\";\n", STARTPOS_FEN);
    fprintf(f, "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1 c9 \"1-0\";\n");
    fprintf(f, "this is not a position\n");
    fprintf(f, "8/8/8/8/8/8/8/8 w - - 0 1 c9 \"1-0\";\n"); /* no kings: not a legal FEN */
    fprintf(f, "\n");
    fprintf(f, "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3 c9 \"0-1\";\n");
    fclose(f);
    TuneSet set = {NULL, 0};
    long skipped = 0;
    CHECK(tune_load(path, 0, &set, &skipped, err, sizeof err));
    CHECK(set.n == 3 && skipped == 2);
    CHECK(set.s[0].result == 0.5f && set.s[1].result == 1.0f && set.s[2].result == 0.0f);
    CHECK(set.s[0].phase == EVAL_PHASE_MAX); /* the start position is a full middlegame */
    tune_free(&set);
    CHECK(tune_load(path, 2, &set, &skipped, err, sizeof err) && set.n == 2); /* the cap applies */
    tune_free(&set);
    unlink(path);
    CHECK(!tune_load("/nonexistent/data.epd", 0, &set, &skipped, err, sizeof err) && strstr(err, "cannot open") != NULL);
}

static void test_tune_does_not_disturb_global_evaluation_state(void) {
    EvalWeights w, before, after;
    eval_weights_default(&w);
    w.mg[TERM_ROOKS] = 123;
    eval_set_weights(&w);
    eval_set_disabled_terms(1u << TERM_TEMPO);
    eval_set_mode(EVAL_CLASSIC);
    static Position p;
    pos_startpos(&p);
    TuneSample s;
    tune_sample_from_position(&p, 0.5, &s);
    eval_get_weights(&after);
    before = w;
    CHECK(after.mg[TERM_ROOKS] == before.mg[TERM_ROOKS]);
    CHECK(eval_get_disabled_terms() == (1u << TERM_TEMPO));
    CHECK(eval_get_mode() == EVAL_CLASSIC);
    eval_set_mode(EVAL_FULL);
    eval_set_disabled_terms(0);
    eval_weights_default(&w);
    eval_set_weights(&w);
}

#endif

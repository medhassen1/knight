#ifndef KNIGHT_TEST_SPRT_H
#define KNIGHT_TEST_SPRT_H

#include <math.h>

#include "harness.h"
#include "match.h"
#include "sprt.h"

#define NEAR(a, b, tol) (fabs((a) - (b)) <= (tol))

static void test_sprt_expected_score(void) {
    CHECK(NEAR(sprt_expected_score(0), 0.5, 1e-12));
    CHECK(NEAR(sprt_expected_score(400), 10.0 / 11.0, 1e-12));
    CHECK(NEAR(sprt_expected_score(-400), 1.0 / 11.0, 1e-12));
    CHECK(sprt_expected_score(50) > sprt_expected_score(10));
    /* round trip with the match runner's Elo estimate */
    for (double elo = -300; elo <= 300; elo += 50) CHECK(NEAR(elo_from_score(sprt_expected_score(elo)), elo, 1e-6));
}

static void test_sprt_bounds_for_standard_error_rates(void) {
    double lo, hi;
    sprt_bounds(0.05, 0.05, &lo, &hi);
    CHECK(NEAR(lo, -2.944439, 1e-5));
    CHECK(NEAR(hi, 2.944439, 1e-5));
    sprt_bounds(0.1, 0.2, &lo, &hi);
    CHECK(lo < 0 && hi > 0);
    CHECK(NEAR(lo, log(0.2 / 0.9), 1e-12) && NEAR(hi, log(0.8 / 0.1), 1e-12));
}

static void test_sprt_llr_signs_and_symmetry(void) {
    /* Strongly positive results favour H1; strongly negative favour H0. */
    CHECK(sprt_llr(60, 30, 10, 0, 20) > 0);
    CHECK(sprt_llr(10, 30, 60, 0, 20) < 0);
    /* Swapping wins and losses mirrors the hypotheses: H0 and H1 trade places, so the sign flips. */
    CHECK(NEAR(sprt_llr(37, 22, 11, 0, 20), -sprt_llr(11, 22, 37, -20, 0), 1e-9));
    CHECK(NEAR(sprt_llr(37, 22, 11, 5, 25), -sprt_llr(11, 22, 37, -25, -5), 1e-9));
    /* A balanced result sits between the hypotheses: below zero when H1 is far above. */
    CHECK(sprt_llr(30, 40, 30, 0, 50) < 0);
    CHECK(sprt_llr(30, 40, 30, -50, 0) > 0);
    /* The LLR grows linearly with the number of games at a fixed score. */
    double a = sprt_llr(30, 40, 20, 0, 20), b = sprt_llr(60, 80, 40, 0, 20);
    CHECK(NEAR(b, 2 * a, 1e-9));
}

static void test_sprt_degenerate_inputs(void) {
    CHECK(sprt_llr(0, 0, 0, 0, 10) == 0.0);
    CHECK(sprt_llr(0, 50, 0, 0, 10) == 0.0);   /* all draws: no variance */
    CHECK(sprt_llr(20, 0, 0, 0, 10) == 0.0);   /* all wins: zero variance, treated as no information */
    CHECK(isfinite(sprt_llr(1, 0, 1, 0, 10)));
}

static void test_sprt_verdicts(void) {
    SprtConfig cfg = {0, 20, 0.05, 0.05};
    double llr;
    CHECK(sprt_check(&cfg, 0, 0, 0, &llr) == SPRT_CONTINUE && llr == 0.0);
    CHECK(sprt_check(&cfg, 400, 400, 200, &llr) == SPRT_ACCEPT_H1);
    CHECK(llr >= 2.9);
    CHECK(sprt_check(&cfg, 200, 400, 400, &llr) == SPRT_ACCEPT_H0);
    CHECK(llr <= -2.9);
    CHECK(sprt_check(&cfg, 21, 42, 21, &llr) == SPRT_CONTINUE);
    /* The verdict is monotone: more of the same evidence never reverses it. */
    SprtVerdict first = SPRT_CONTINUE;
    for (int k = 1; k <= 60; k++) {
        SprtVerdict v = sprt_check(&cfg, 12 * k, 20 * k, 8 * k, NULL);
        if (first == SPRT_CONTINUE) first = v;
        else CHECK(v == first);
    }
    CHECK(first == SPRT_ACCEPT_H1);
}

static void test_sprt_config_validation(void) {
    const char *why = "";
    SprtConfig ok = {0, 10, 0.05, 0.05};
    CHECK(sprt_validate(&ok, &why));
    SprtConfig reversed = {10, 0, 0.05, 0.05};
    CHECK(!sprt_validate(&reversed, &why) && strstr(why, "greater") != NULL);
    SprtConfig bad_alpha = {0, 10, 0.0, 0.05};
    CHECK(!sprt_validate(&bad_alpha, &why) && strstr(why, "alpha") != NULL);
    SprtConfig bad_beta = {0, 10, 0.05, 0.7};
    CHECK(!sprt_validate(&bad_beta, &why));
    SprtConfig wide = {-300, 300, 0.05, 0.05};
    CHECK(!sprt_validate(&wide, &why) && strstr(why, "400") != NULL);
}

/* Simulate matches between players of known strength: the test must accept the
 * right hypothesis far more often than the error rates allow it to be wrong. */
static void test_sprt_error_rates_in_simulation(void) {
    SprtConfig cfg = {0, 30, 0.1, 0.1};
    uint64_t x = 88172645463325252ULL;
    int trials = 300, accepted_h1_when_true = 0, accepted_h1_when_h0 = 0, undecided = 0;
    for (int world = 0; world < 2; world++) {
        double elo = world == 0 ? 30.0 : 0.0;
        double s = sprt_expected_score(elo);
        double p_draw = 0.4;                 /* a plausible draw rate */
        double p_win = s - p_draw / 2.0;
        for (int t = 0; t < trials; t++) {
            int w = 0, d = 0, l = 0;
            SprtVerdict v = SPRT_CONTINUE;
            for (int g = 0; g < 20000 && v == SPRT_CONTINUE; g++) {
                x ^= x << 13; x ^= x >> 7; x ^= x << 17;
                double u = (double)(x >> 11) / 9007199254740992.0;
                if (u < p_win) w++;
                else if (u < p_win + p_draw) d++;
                else l++;
                v = sprt_check(&cfg, w, d, l, NULL);
            }
            if (v == SPRT_CONTINUE) undecided++;
            if (world == 0 && v == SPRT_ACCEPT_H1) accepted_h1_when_true++;
            if (world == 1 && v == SPRT_ACCEPT_H1) accepted_h1_when_h0++;
        }
    }
    CHECK(undecided == 0);
    /* Expected: H1 accepted ~90% when true, ~10% when H0 is true. Allow generous slack. */
    CHECK(accepted_h1_when_true > trials * 75 / 100);
    CHECK(accepted_h1_when_h0 < trials * 25 / 100);
}

#endif

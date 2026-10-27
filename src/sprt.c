#include "sprt.h"

#include <math.h>

double sprt_expected_score(double elo) { return 1.0 / (1.0 + pow(10.0, -elo / 400.0)); }

double sprt_llr(int wins, int draws, int losses, double elo0, double elo1) {
    int n = wins + draws + losses;
    /* No games, or only draws: the variance is zero and the data cannot separate the hypotheses. */
    if (n == 0 || (wins == 0 && losses == 0)) return 0.0;
    double s = (wins + draws / 2.0) / n;
    double var = (wins * pow(1.0 - s, 2) + draws * pow(0.5 - s, 2) + losses * pow(s, 2)) / n;
    if (var <= 0.0) return 0.0; /* every game had the same result */
    double s0 = sprt_expected_score(elo0), s1 = sprt_expected_score(elo1);
    return n * (s1 - s0) * (2.0 * s - s0 - s1) / (2.0 * var);
}

void sprt_bounds(double alpha, double beta, double *lower, double *upper) {
    *lower = log(beta / (1.0 - alpha));
    *upper = log((1.0 - beta) / alpha);
}

SprtVerdict sprt_check(const SprtConfig *cfg, int wins, int draws, int losses, double *llr_out) {
    double llr = sprt_llr(wins, draws, losses, cfg->elo0, cfg->elo1);
    if (llr_out) *llr_out = llr;
    double lo, hi;
    sprt_bounds(cfg->alpha, cfg->beta, &lo, &hi);
    if (llr >= hi) return SPRT_ACCEPT_H1;
    if (llr <= lo) return SPRT_ACCEPT_H0;
    return SPRT_CONTINUE;
}

bool sprt_validate(const SprtConfig *cfg, const char **why) {
    if (!(cfg->elo1 > cfg->elo0)) {
        *why = "elo1 must be greater than elo0";
        return false;
    }
    if (!(cfg->alpha > 0.0 && cfg->alpha < 0.5) || !(cfg->beta > 0.0 && cfg->beta < 0.5)) {
        *why = "alpha and beta must be between 0 and 0.5";
        return false;
    }
    if (cfg->elo1 - cfg->elo0 > 400.0) {
        *why = "the hypotheses are more than 400 Elo apart";
        return false;
    }
    return true;
}

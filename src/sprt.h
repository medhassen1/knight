#ifndef KNIGHT_SPRT_H
#define KNIGHT_SPRT_H

#include <stdbool.h>

/* Sequential probability ratio test on match results.
 *
 * H0: the true Elo difference is elo0. H1: it is elo1 (elo1 > elo0). After each
 * game the log-likelihood ratio is compared with two bounds: above the upper
 * bound H1 is accepted, below the lower bound H0 is accepted, in between more
 * games are needed. alpha is the chance of accepting H1 when H0 is true; beta
 * is the chance of accepting H0 when H1 is true.
 *
 * The LLR uses the usual normal approximation of the win/draw/loss trinomial
 * (the same form the fishtest framework calls the "generalized SPRT"). */
typedef struct {
    double elo0, elo1;
    double alpha, beta;
} SprtConfig;

typedef enum { SPRT_CONTINUE, SPRT_ACCEPT_H0, SPRT_ACCEPT_H1 } SprtVerdict;

/* Expected score of a player who is `elo` stronger than the opponent. */
double sprt_expected_score(double elo);

/* Log-likelihood ratio of H1 against H0 given win, draw and loss counts. Zero
 * until there is enough data to estimate a variance. */
double sprt_llr(int wins, int draws, int losses, double elo0, double elo1);

/* The two stopping bounds ln(beta / (1 - alpha)) and ln((1 - beta) / alpha). */
void sprt_bounds(double alpha, double beta, double *lower, double *upper);

SprtVerdict sprt_check(const SprtConfig *cfg, int wins, int draws, int losses, double *llr_out);

/* False (and *why filled in) if the configuration is unusable. */
bool sprt_validate(const SprtConfig *cfg, const char **why);

#endif

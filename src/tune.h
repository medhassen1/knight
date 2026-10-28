#ifndef KNIGHT_TUNE_H
#define KNIGHT_TUNE_H

#include <stddef.h>
#include <stdio.h>

#include "eval.h"

/* Texel-style tuning of the per-term evaluation weights.
 *
 * Every labelled position is evaluated once with all weights at 100%, keeping
 * for each term the White-minus-Black value (middlegame and endgame). The
 * evaluation is linear in the weights apart from integer rounding and the
 * endgame scale factor, so the tuner can re-score the whole data set for any
 * candidate weights without running the evaluation again:
 *
 *   mg = sum_t w_mg[t] / 100 * mgdiff[t]       eg likewise
 *   score = (mg * phase + eg * (24 - phase)) / 24 * scale / 64
 *   prediction = 1 / (1 + exp(-K * score))
 *   error = mean (result - prediction)^2
 *
 * K is fitted first with the original weights, then the weights are improved by
 * coordinate descent with shrinking steps. Part of the data is held out and
 * never used for the search, so overfitting shows up as a held-out error that
 * stops improving. */
typedef struct {
    short mg[TERM_COUNT];
    short eg[TERM_COUNT];
    short phase;
    short scale;
    float result; /* 1 = White won, 0.5 = draw, 0 = Black won */
} TuneSample;

typedef struct {
    TuneSample *s;
    long n;
} TuneSet;

/* Trace one position with the original weights and no disabled terms (the
 * global evaluation settings are restored afterwards). result is 1, 0.5 or 0
 * from White's point of view. */
void tune_sample_from_position(const Position *p, double result, TuneSample *out);

/* The score in centipawns from White's point of view that the weights give. */
double tune_score(const TuneSample *s, const EvalWeights *w);

/* Read a data file written by `knight datagen`. At most max_positions are kept
 * (0 = all). Lines that do not parse are counted in *skipped. */
bool tune_load(const char *path, long max_positions, TuneSet *out, long *skipped, char *err, size_t err_len);
void tune_free(TuneSet *set);

/* Mean squared error of the predictions for weights w and scaling constant k
 * over the n samples. */
double tune_error(const TuneSample *s, long n, const EvalWeights *w, double k);

/* The K minimising the error for the given weights (golden-section search). */
double tune_fit_k(const TuneSample *s, long n, const EvalWeights *w);

typedef struct {
    unsigned term_mask;   /* terms whose weights may change, bit t = term t */
    int holdout_percent;  /* share of positions kept out of the search, 0-50 */
    int max_passes;       /* safety bound on coordinate descent sweeps */
    double lambda;        /* penalty lambda * sum(((w - 100) / 100)^2) added to the error,
                             which keeps poorly determined weights near 100% */
    bool verbose;
} TuneConfig;

typedef struct {
    double k;
    double train_before, train_after;
    double hold_before, hold_after;  /* equal to the train values when there is no holdout */
    long train_n, hold_n;
    int evaluations;
    EvalWeights weights;
} TuneResult;

TuneConfig tune_default_config(void);

/* Search for better weights starting from the defaults. */
bool tune_run(const TuneSet *set, const TuneConfig *cfg, TuneResult *out);

/* The `knight tune` command. */
int tune_command(int argc, char **argv);

#endif

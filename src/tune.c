#include "tune.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "datagen.h"
#include "position.h"

static double predict(const TuneSample *s, const EvalWeights *w, double k) {
    double mg = 0, eg = 0;
    for (int t = 0; t < TERM_COUNT; t++) {
        mg += s->mg[t] * (w->mg[t] / 100.0);
        eg += s->eg[t] * (w->eg[t] / 100.0);
    }
    double tapered = (mg * s->phase + eg * (EVAL_PHASE_MAX - s->phase)) / EVAL_PHASE_MAX;
    double score = tapered * s->scale / EVAL_SCALE_NORMAL;
    return 1.0 / (1.0 + exp(-k * score));
}

double tune_error(const TuneSample *s, long n, const EvalWeights *w, double k) {
    if (n == 0) return 0.0;
    double total = 0.0;
    for (long i = 0; i < n; i++) {
        double d = s[i].result - predict(&s[i], w, k);
        total += d * d;
    }
    return total / (double)n;
}

double tune_fit_k(const TuneSample *s, long n, const EvalWeights *w) {
    /* The error is unimodal in k for sensible data: golden-section search. */
    const double phi = 0.6180339887498949;
    double lo = 0.0001, hi = 0.05;
    double a = hi - phi * (hi - lo), b = lo + phi * (hi - lo);
    double ea = tune_error(s, n, w, a), eb = tune_error(s, n, w, b);
    for (int i = 0; i < 50; i++) {
        if (ea < eb) {
            hi = b;
            b = a;
            eb = ea;
            a = hi - phi * (hi - lo);
            ea = tune_error(s, n, w, a);
        } else {
            lo = a;
            a = b;
            ea = eb;
            b = lo + phi * (hi - lo);
            eb = tune_error(s, n, w, b);
        }
    }
    return (lo + hi) / 2.0;
}

void tune_free(TuneSet *set) {
    free(set->s);
    set->s = NULL;
    set->n = 0;
}

bool tune_load(const char *path, long max_positions, TuneSet *out, long *skipped, char *err, size_t err_len) {
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, err_len, "cannot open %s", path);
        return false;
    }
    long cap = 4096, n = 0, bad = 0;
    TuneSample *s = malloc((size_t)cap * sizeof *s);
    if (!s) {
        fclose(f);
        snprintf(err, err_len, "out of memory");
        return false;
    }
    /* Trace every position with the original weights and no disabled terms. */
    EvalWeights saved, def;
    eval_get_weights(&saved);
    eval_weights_default(&def);
    eval_set_weights(&def);
    unsigned saved_off = eval_get_disabled_terms();
    eval_set_disabled_terms(0);
    EvalMode saved_mode = eval_get_mode();
    eval_set_mode(EVAL_FULL);

    static Position p;
    char line[512], fen[128];
    while (fgets(line, sizeof line, f) && (max_positions == 0 || n < max_positions)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        double result;
        if (!datagen_parse_line(line, fen, sizeof fen, &result) || !pos_set_fen(&p, fen)) {
            bad++;
            continue;
        }
        EvalTrace tr;
        evaluate_trace(&p, &tr);
        if (n == cap) {
            cap *= 2;
            TuneSample *ns = realloc(s, (size_t)cap * sizeof *s);
            if (!ns) {
                snprintf(err, err_len, "out of memory");
                free(s);
                fclose(f);
                eval_set_weights(&saved);
                eval_set_disabled_terms(saved_off);
                eval_set_mode(saved_mode);
                return false;
            }
            s = ns;
        }
        TuneSample *d = &s[n++];
        for (int t = 0; t < TERM_COUNT; t++) {
            d->mg[t] = (short)(tr.mg[WHITE][t] - tr.mg[BLACK][t]);
            d->eg[t] = (short)(tr.eg[WHITE][t] - tr.eg[BLACK][t]);
        }
        d->phase = (short)tr.phase;
        d->scale = (short)tr.scale;
        d->result = (float)result;
    }
    fclose(f);
    eval_set_weights(&saved);
    eval_set_disabled_terms(saved_off);
    eval_set_mode(saved_mode);
    out->s = s;
    out->n = n;
    if (skipped) *skipped = bad;
    return true;
}

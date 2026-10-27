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

TuneConfig tune_default_config(void) {
    TuneConfig c;
    memset(&c, 0, sizeof c);
    c.term_mask = (1u << TERM_COUNT) - 1;
    c.holdout_percent = 10;
    c.max_passes = 60;
    c.lambda = 0.0;
    return c;
}

/* Copy every sample whose index mod 100 is below (or not below) the holdout share. */
static void split_set(const TuneSet *set, int holdout_percent, TuneSample *train, long *ntrain, TuneSample *hold, long *nhold) {
    long a = 0, b = 0;
    for (long i = 0; i < set->n; i++) {
        if ((int)(i % 100) < holdout_percent) hold[b++] = set->s[i];
        else train[a++] = set->s[i];
    }
    *ntrain = a;
    *nhold = b;
}

/* How far the weights have moved from the defaults, squared, for the regularisation term. */
static double drift(const EvalWeights *w, unsigned mask) {
    double d = 0.0;
    for (int t = 0; t < TERM_COUNT; t++) {
        if (!(mask & (1u << t))) continue;
        double a = (w->mg[t] - 100) / 100.0, b = (w->eg[t] - 100) / 100.0;
        d += a * a + b * b;
    }
    return d;
}

static int clamp_weight(int v) { return v < EVAL_WEIGHT_MIN ? EVAL_WEIGHT_MIN : (v > EVAL_WEIGHT_MAX ? EVAL_WEIGHT_MAX : v); }

bool tune_run(const TuneSet *set, const TuneConfig *cfg, TuneResult *out) {
    if (set->n < 100) return false;
    int hp = cfg->holdout_percent < 0 ? 0 : (cfg->holdout_percent > 50 ? 50 : cfg->holdout_percent);
    TuneSample *train = malloc((size_t)set->n * sizeof *train);
    TuneSample *hold = malloc((size_t)set->n * sizeof *hold);
    if (!train || !hold) {
        free(train);
        free(hold);
        return false;
    }
    long nt, nh;
    split_set(set, hp, train, &nt, hold, &nh);
    if (nh == 0) {
        memcpy(hold, train, (size_t)nt * sizeof *train);
        nh = nt;
    }

    EvalWeights w;
    eval_weights_default(&w);
    memset(out, 0, sizeof *out);
    out->train_n = nt;
    out->hold_n = nh;
    out->k = tune_fit_k(train, nt, &w);
    out->train_before = tune_error(train, nt, &w, out->k);
    out->hold_before = tune_error(hold, nh, &w, out->k);

    double best = out->train_before + cfg->lambda * drift(&w, cfg->term_mask);
    static const int steps[] = {10, 5, 2, 1};
    int evals = 0;
    for (size_t si = 0; si < sizeof steps / sizeof *steps; si++) {
        bool improved = true;
        for (int pass = 0; improved && pass < cfg->max_passes; pass++) {
            improved = false;
            for (int t = 0; t < TERM_COUNT; t++) {
                if (!(cfg->term_mask & (1u << t))) continue;
                for (int half = 0; half < 2; half++) {
                    int *slot = half == 0 ? &w.mg[t] : &w.eg[t];
                    int old = *slot;
                    for (int dir = -1; dir <= 1; dir += 2) {
                        int cand = clamp_weight(old + dir * steps[si]);
                        if (cand == old) continue;
                        *slot = cand;
                        double e = tune_error(train, nt, &w, out->k) + cfg->lambda * drift(&w, cfg->term_mask);
                        evals++;
                        if (e < best - 1e-10) {
                            best = e;
                            improved = true;
                            old = cand;
                            break;
                        }
                        *slot = old;
                    }
                    *slot = old;
                }
            }
        }
    }
    out->evaluations = evals;
    out->weights = w;
    out->train_after = tune_error(train, nt, &w, out->k);
    out->hold_after = tune_error(hold, nh, &w, out->k);
    free(train);
    free(hold);
    return true;
}

static void tune_usage(void) {
    fprintf(stderr,
            "usage: knight tune DATA [--out FILE] [--max-positions N] [--holdout PERCENT] [--lambda L] [--terms LIST]\n"
            "  DATA is a file written by `knight datagen`. The tuned weights are written to FILE\n"
            "  (default: print only). L is the strength of the pull towards 100%% (default 0). LIST is a comma separated set of terms to tune, e.g.\n"
            "  mobility,king,passers; the default is every term.\n");
}

int tune_command(int argc, char **argv) {
    if (argc < 3) {
        tune_usage();
        return 2;
    }
    const char *data = argv[2], *out_path = NULL;
    long max_positions = 0;
    TuneConfig cfg = tune_default_config();
    for (int i = 3; i < argc; i += 2) {
        if (i + 1 >= argc) {
            fprintf(stderr, "error: %s needs a value\n", argv[i]);
            return 2;
        }
        if (strcmp(argv[i], "--out") == 0) out_path = argv[i + 1];
        else if (strcmp(argv[i], "--max-positions") == 0) max_positions = atol(argv[i + 1]);
        else if (strcmp(argv[i], "--holdout") == 0) cfg.holdout_percent = atoi(argv[i + 1]);
        else if (strcmp(argv[i], "--lambda") == 0) cfg.lambda = atof(argv[i + 1]);
        else if (strcmp(argv[i], "--terms") == 0) {
            char buf[256];
            snprintf(buf, sizeof buf, "%s", argv[i + 1]);
            cfg.term_mask = 0;
            for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
                int t = eval_term_from_name(tok);
                if (t < 0 || t >= TERM_COUNT) {
                    fprintf(stderr, "error: unknown evaluation term '%s'\n", tok);
                    return 2;
                }
                cfg.term_mask |= 1u << t;
            }
        } else {
            fprintf(stderr, "error: unknown option %s\n", argv[i]);
            return 2;
        }
    }
    TuneSet set = {NULL, 0};
    long skipped = 0;
    char err[200] = "";
    if (!tune_load(data, max_positions, &set, &skipped, err, sizeof err)) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    printf("loaded %ld positions from %s", set.n, data);
    if (skipped) printf(" (%ld lines skipped)", skipped);
    printf("\n");
    TuneResult r;
    if (!tune_run(&set, &cfg, &r)) {
        fprintf(stderr, "error: need at least 100 positions to tune\n");
        tune_free(&set);
        return 1;
    }
    printf("K = %.5f, %ld training and %ld held-out positions, %d error evaluations\n\n", r.k, r.train_n, r.hold_n, r.evaluations);
    printf("%-12s %9s %9s\n", "term", "middle", "end");
    for (int t = 0; t < TERM_COUNT; t++) {
        bool changed = r.weights.mg[t] != 100 || r.weights.eg[t] != 100;
        printf("%-12s %8d%% %8d%%%s\n", eval_term_short_name(t), r.weights.mg[t], r.weights.eg[t], changed ? "  *" : "");
    }
    printf("\ntraining error  %.6f -> %.6f  (%+.2f%%)\n", r.train_before, r.train_after, 100.0 * (r.train_after - r.train_before) / r.train_before);
    printf("held-out error  %.6f -> %.6f  (%+.2f%%)\n", r.hold_before, r.hold_after, 100.0 * (r.hold_after - r.hold_before) / r.hold_before);
    int rc = 0;
    if (out_path) {
        char comment[160];
        snprintf(comment, sizeof comment, "tuned on %ld positions from %s; held-out error %.6f -> %.6f", set.n, data, r.hold_before, r.hold_after);
        if (eval_weights_save(out_path, &r.weights, comment)) printf("weights written to %s\n", out_path);
        else {
            fprintf(stderr, "error: cannot write %s\n", out_path);
            rc = 1;
        }
    }
    tune_free(&set);
    return rc;
}

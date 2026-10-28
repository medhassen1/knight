#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bench.h"
#include "book.h"
#include "datagen.h"
#include "epd.h"
#include "eval.h"
#include "match.h"
#include "perft.h"
#include "position.h"
#include "tt.h"
#include "tune.h"
#include "uci.h"
#include "util.h"

static void usage(void) {
    printf("%s %s - a UCI chess engine\n\n", ENGINE_NAME, ENGINE_VERSION);
    printf("usage:\n"
           "  knight                       speak UCI on stdin/stdout (for a chess GUI)\n"
           "  knight --version | --help\n"
           "\n"
           "checking and analysis\n"
           "  knight perft N [FEN]         count leaf nodes to depth N\n"
           "  knight divide N [FEN]        per-move perft breakdown\n"
           "  knight eval FEN              evaluation of a position, term by term\n"
           "  knight bench [DEPTH] [--features LIST] [--weights W]\n"
           "                               fixed-depth search benchmark (default depth 6)\n"
           "  knight epd FILE [--depth D | --movetime MS]\n"
           "                               run an EPD tactics suite\n"
           "  knight selfplay [MS] [PLY]   the engine plays itself and prints the game\n"
           "\n"
           "strength testing: knight match [options]\n"
           "  --games N  --depth D  --nodes N  --movetime MS  --plies N\n"
           "  --random-plies N  --seed S   vary the games (default 2 random plies, seed 1)\n"
           "  --a full|classic  --b full|classic   the evaluation each side uses\n"
           "  --a-off TERMS  --b-off TERMS   switch evaluation terms off, e.g. mobility,king,scale\n"
           "  --a-features LIST  --b-features LIST   search techniques, e.g. all,-lmr or none\n"
           "  --a-weights W  --b-weights W   neutral, shipped or a file written by `knight tune`\n"
           "  --engine-a CMD --engine-b CMD  play two UCI engine processes instead\n"
           "  --option-a Name=Value  --option-b Name=Value   UCI options for them (repeatable)\n"
           "  --tc BASE+INC                a real clock for engine matches, in seconds, e.g. 10+0.1\n"
           "  --concurrency N              play N games at once in worker processes\n"
           "  --sprt ELO0 ELO1 [--alpha A] [--beta B] [--sprt-min-games N]\n"
           "                               stop as soon as the sequential test decides\n"
           "  --pgn FILE                   write every game as PGN;  --moves  print games in SAN\n"
           "\n"
           "tuning\n"
           "  knight datagen --out FILE [--games N] [--nodes N] [--seed S] [--concurrency N]\n"
           "                 [--random-plies N] [--skip-plies N] [--keep-one-in K] [--max-plies N]\n"
           "                 [--weights W]\n"
           "                               self-play games written as labelled positions\n"
           "                               (`knight selfplay --out FILE ...` is the same command)\n"
           "  knight tune DATA [--out FILE] [--holdout PERCENT] [--lambda L] [--terms LIST]\n"
           "                               fit the evaluation term weights to labelled positions\n"
           "\n"
           "opening books\n"
           "  knight book build INPUT OUTPUT [--plies N] [--min-count N]\n"
           "  knight book probe FILE [FEN] [--seed N]\n"
           "  knight book info FILE\n");
}

/* A weights argument is "neutral" (all 100%), "shipped" (the engine's defaults) or a file. */
static bool load_weights_arg(const char *v, EvalWeights *w, char *err, size_t err_len) {
    if (strcmp(v, "neutral") == 0) {
        eval_weights_default(w);
        return true;
    }
    if (strcmp(v, "shipped") == 0) {
        eval_weights_shipped(w);
        return true;
    }
    return eval_weights_load(v, w, err, err_len);
}

static bool parse_mode(const char *s, EvalMode *out) {
    if (strcmp(s, "full") == 0) *out = EVAL_FULL;
    else if (strcmp(s, "classic") == 0) *out = EVAL_CLASSIC;
    else return false;
    return true;
}

/* "mobility,king" -> bit mask; returns false on an unknown name. */
static bool parse_term_list(const char *list, unsigned *mask) {
    char buf[128];
    strncpy(buf, list, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    *mask = 0;
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        int t = eval_term_from_name(tok);
        if (t < 0) return false;
        *mask |= 1u << t;
    }
    return true;
}

static int cmd_match(int argc, char **argv) {
    MatchConfig cfg = match_default_config();
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (strcmp(a, "--moves") == 0) {
            cfg.print_moves = true;
        } else if (!v) {
            fprintf(stderr, "error: %s needs a value\n", a);
            return 2;
        } else if (strcmp(a, "--games") == 0) {
            cfg.games = atoi(v);
        } else if (strcmp(a, "--depth") == 0) {
            cfg.depth = atoi(v);
        } else if (strcmp(a, "--nodes") == 0) {
            cfg.nodes = strtoull(v, NULL, 10);
            cfg.depth = 0;
        } else if (strcmp(a, "--movetime") == 0) {
            cfg.movetime = atol(v);
            cfg.depth = 0;
        } else if (strcmp(a, "--random-plies") == 0) {
            cfg.random_plies = atoi(v);
        } else if (strcmp(a, "--seed") == 0) {
            cfg.seed = strtoull(v, NULL, 10);
        } else if (strcmp(a, "--plies") == 0) {
            cfg.max_plies = atoi(v);
        } else if (strcmp(a, "--engine-a") == 0) {
            cfg.engine_a = v;
        } else if (strcmp(a, "--engine-b") == 0) {
            cfg.engine_b = v;
        } else if (strcmp(a, "--option-a") == 0 || strcmp(a, "--option-b") == 0) {
            bool is_a = strcmp(a, "--option-a") == 0;
            int *count = is_a ? &cfg.n_options_a : &cfg.n_options_b;
            if (*count >= 8) {
                fprintf(stderr, "error: at most 8 %s options\n", a);
                return 2;
            }
            (is_a ? cfg.options_a : cfg.options_b)[(*count)++] = v;
        } else if (strcmp(a, "--tc") == 0) {
            /* --tc BASE+INC in seconds, for example 10+0.1 */
            double base = 0, inc = 0;
            if (sscanf(v, "%lf+%lf", &base, &inc) < 1 || base <= 0 || inc < 0) {
                fprintf(stderr, "error: --tc needs BASE+INC in seconds, such as 10+0.1\n");
                return 2;
            }
            cfg.tc_base_ms = (long)(base * 1000.0);
            cfg.tc_inc_ms = (long)(inc * 1000.0);
            cfg.depth = 0;
        } else if (strcmp(a, "--concurrency") == 0) {
            cfg.concurrency = atoi(v);
        } else if (strcmp(a, "--pgn") == 0) {
            cfg.pgn_path = v;
        } else if (strcmp(a, "--sprt") == 0) {
            /* --sprt ELO0 ELO1 */
            if (i + 2 >= argc) {
                fprintf(stderr, "error: --sprt needs two Elo values\n");
                return 2;
            }
            cfg.use_sprt = true;
            cfg.sprt.elo0 = atof(argv[i + 1]);
            cfg.sprt.elo1 = atof(argv[i + 2]);
            i++;
        } else if (strcmp(a, "--sprt-min-games") == 0) {
            cfg.sprt_min_games = atoi(v);
        } else if (strcmp(a, "--alpha") == 0) {
            cfg.sprt.alpha = atof(v);
        } else if (strcmp(a, "--beta") == 0) {
            cfg.sprt.beta = atof(v);
        } else if (strcmp(a, "--a-off") == 0 || strcmp(a, "--b-off") == 0) {
            if (!parse_term_list(v, strcmp(a, "--a-off") == 0 ? &cfg.a_off : &cfg.b_off)) {
                fprintf(stderr, "error: unknown evaluation term in '%s'\n", v);
                return 2;
            }
        } else if (strcmp(a, "--a-weights") == 0 || strcmp(a, "--b-weights") == 0) {
            char werr[200];
            if (!load_weights_arg(v, strcmp(a, "--a-weights") == 0 ? &cfg.a_weights : &cfg.b_weights, werr, sizeof werr)) {
                fprintf(stderr, "error: %s\n", werr);
                return 2;
            }
        } else if (strcmp(a, "--a-features") == 0 || strcmp(a, "--b-features") == 0) {
            if (!search_parse_features(v, strcmp(a, "--a-features") == 0 ? &cfg.a_feat : &cfg.b_feat)) {
                fprintf(stderr, "error: unknown search feature in '%s'\n", v);
                return 2;
            }
        } else if (strcmp(a, "--a") == 0 || strcmp(a, "--b") == 0) {
            if (!parse_mode(v, strcmp(a, "--a") == 0 ? &cfg.a : &cfg.b)) {
                fprintf(stderr, "error: unknown evaluation '%s'\n", v);
                return 2;
            }
        } else {
            fprintf(stderr, "error: unknown option %s\n", a);
            return 2;
        }
        if (strcmp(a, "--moves") != 0) i++;
    }
    if (cfg.concurrency < 1 || cfg.concurrency > 64) {
        fprintf(stderr, "error: --concurrency must be between 1 and 64\n");
        return 2;
    }
    if (cfg.print_moves && cfg.concurrency > 1) {
        fprintf(stderr, "error: --moves needs --concurrency 1; use --pgn to keep the games\n");
        return 2;
    }
    if (cfg.max_plies > PGN_MAX_MOVES) {
        fprintf(stderr, "error: --plies is limited to %d\n", PGN_MAX_MOVES);
        return 2;
    }
    if (cfg.use_sprt) {
        const char *why;
        if (!sprt_validate(&cfg.sprt, &why)) {
            fprintf(stderr, "error: %s\n", why);
            return 2;
        }
    }
    if ((cfg.engine_a != NULL) != (cfg.engine_b != NULL)) {
        fprintf(stderr, "error: --engine-a and --engine-b must be given together\n");
        return 2;
    }
    if (cfg.tc_base_ms && !cfg.engine_a) {
        fprintf(stderr, "error: --tc applies to engine matches (--engine-a/--engine-b)\n");
        return 2;
    }
    if (cfg.games < 1 || cfg.max_plies < 2 || (!cfg.depth && !cfg.nodes && !cfg.movetime && !cfg.tc_base_ms)) {
        fprintf(stderr, "error: need at least one game and a depth, node or time limit\n");
        return 2;
    }
    run_match(&cfg, stdout);
    return 0;
}

static int cmd_datagen(int argc, char **argv) {
    DatagenConfig cfg = datagen_default_config();
    const char *out = NULL;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!v) {
            fprintf(stderr, "error: %s needs a value\n", a);
            return 2;
        }
        if (strcmp(a, "--games") == 0) cfg.games = atoi(v);
        else if (strcmp(a, "--nodes") == 0) cfg.nodes = strtoull(v, NULL, 10);
        else if (strcmp(a, "--seed") == 0) cfg.seed = strtoull(v, NULL, 10);
        else if (strcmp(a, "--random-plies") == 0) cfg.random_plies = atoi(v);
        else if (strcmp(a, "--skip-plies") == 0) cfg.skip_plies = atoi(v);
        else if (strcmp(a, "--keep-one-in") == 0) cfg.keep_one_in = atoi(v);
        else if (strcmp(a, "--max-plies") == 0) cfg.max_plies = atoi(v);
        else if (strcmp(a, "--concurrency") == 0) cfg.concurrency = atoi(v);
        else if (strcmp(a, "--out") == 0) out = v;
        else if (strcmp(a, "--weights") == 0) {
            char werr[200];
            if (!load_weights_arg(v, &cfg.weights, werr, sizeof werr)) {
                fprintf(stderr, "error: %s\n", werr);
                return 2;
            }
        } else {
            fprintf(stderr, "error: unknown option %s\n", a);
            return 2;
        }
        i++;
    }
    if (!out || cfg.games < 1 || cfg.nodes < 1 || cfg.keep_one_in < 1 || cfg.max_plies < 20 || cfg.concurrency < 1) {
        fprintf(stderr, "error: datagen needs --out FILE and sensible --games, --nodes, --keep-one-in, --max-plies and --concurrency values\n");
        return 2;
    }
    DatagenStats st;
    if (!datagen_run(&cfg, out, &st)) return 1;
    printf("%d games (%d white wins, %d draws, %d black wins), %ld positions written to %s\n", st.games, st.white_wins, st.draws, st.black_wins,
           st.positions, out);
    return 0;
}

static int cmd_epd(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "error: epd needs a file\n");
        return 2;
    }
    Limits lim;
    memset(&lim, 0, sizeof lim);
    lim.depth = 6;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--depth") == 0) {
            lim.depth = atoi(argv[i + 1]);
        } else if (strcmp(argv[i], "--movetime") == 0) {
            lim.movetime = atol(argv[i + 1]);
            lim.depth = 0;
        } else {
            fprintf(stderr, "error: unknown option %s\n", argv[i]);
            return 2;
        }
    }
    if (tt_entries() == 0) tt_resize(16);
    EpdSummary sum = epd_run_file(argv[2], &lim, stdout);
    if (sum.failed_to_parse) return 2;
    return sum.solved == sum.total ? 0 : 1;
}

static bool load_fen(Position *p, int argc, char **argv, int first) {
    if (first >= argc) {
        pos_startpos(p);
        return true;
    }
    char fen[128] = "";
    for (int i = first; i < argc; i++) {
        if (strlen(fen) + strlen(argv[i]) + 2 >= sizeof fen) break;
        if (fen[0]) strcat(fen, " ");
        strcat(fen, argv[i]);
    }
    if (!pos_set_fen(p, fen)) {
        fprintf(stderr, "error: invalid FEN: %s\n", fen);
        return false;
    }
    return true;
}

int main(int argc, char **argv) {
    engine_init();
    if (argc < 2) {
        uci_loop();
        return 0;
    }
    const char *cmd = argv[1];
    static Position pos;
    if (strcmp(cmd, "--version") == 0 || strcmp(cmd, "version") == 0) {
        printf("%s %s\n", ENGINE_NAME, ENGINE_VERSION);
    } else if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0 || strcmp(cmd, "help") == 0) {
        usage();
    } else if (strcmp(cmd, "perft") == 0 || strcmp(cmd, "divide") == 0) {
        if (argc < 3) {
            usage();
            return 2;
        }
        int depth = atoi(argv[2]);
        if (depth < 1 || !load_fen(&pos, argc, argv, 3)) return 2;
        long start = now_ms();
        uint64_t n = strcmp(cmd, "divide") == 0 ? perft_divide(&pos, depth, stdout) : perft(&pos, depth);
        long ms = now_ms() - start;
        if (strcmp(cmd, "perft") == 0) printf("nodes: %llu\n", (unsigned long long)n);
        fprintf(stderr, "%ld ms\n", ms);
    } else if (strcmp(cmd, "bench") == 0) {
        int depth = 6;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--weights") == 0 && i + 1 < argc) {
                EvalWeights bw;
                char werr[200];
                if (!load_weights_arg(argv[++i], &bw, werr, sizeof werr)) {
                    fprintf(stderr, "error: %s\n", werr);
                    return 2;
                }
                eval_set_weights(&bw);
            } else if (strcmp(argv[i], "--features") == 0 && i + 1 < argc) {
                unsigned mask;
                if (!search_parse_features(argv[++i], &mask)) {
                    fprintf(stderr, "error: unknown search feature in '%s'\n", argv[i]);
                    return 2;
                }
                search_set_features(mask);
            } else {
                depth = atoi(argv[i]);
            }
        }
        run_bench(depth);
    } else if (strcmp(cmd, "selfplay") == 0 && argc > 2 && argv[2][0] == '-') {
        /* `knight selfplay --out FILE ...` is the data generator under its other name. */
        int rc = cmd_datagen(argc, argv);
        tt_free();
        return rc;
    } else if (strcmp(cmd, "selfplay") == 0) {
        run_selfplay(argc > 2 ? atol(argv[2]) : 100, argc > 3 ? atoi(argv[3]) : 120);
    } else if (strcmp(cmd, "epd") == 0) {
        int rc = cmd_epd(argc, argv);
        tt_free();
        return rc;
    } else if (strcmp(cmd, "match") == 0) {
        int rc = cmd_match(argc, argv);
        tt_free();
        return rc;
    } else if (strcmp(cmd, "magics") == 0) {
        /* Print freshly searched magic constants as C initialisers. */
        for (int rook = 0; rook < 2; rook++) {
            printf("%s\n", rook ? "rook" : "bishop");
            for (int sq = 0; sq < 64; sq++) printf("    0x%016llxULL,%s", (unsigned long long)bb_search_magic(sq, rook), sq % 2 ? "\n" : " ");
        }
    } else if (strcmp(cmd, "datagen") == 0) {
        int rc = cmd_datagen(argc, argv);
        tt_free();
        return rc;
    } else if (strcmp(cmd, "tune") == 0) {
        int rc = tune_command(argc, argv);
        tt_free();
        return rc;
    } else if (strcmp(cmd, "book") == 0) {
        int rc = book_command(argc, argv);
        tt_free();
        return rc;
    } else if (strcmp(cmd, "eval") == 0) {
        if (argc < 3 || !load_fen(&pos, argc, argv, 2)) return 2;
        EvalTrace trace;
        evaluate_trace(&pos, &trace);
        eval_print_trace(&trace, stdout);
    } else {
        usage();
        return 2;
    }
    tt_free();
    return 0;
}

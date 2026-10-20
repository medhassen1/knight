#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bench.h"
#include "eval.h"
#include "perft.h"
#include "position.h"
#include "tt.h"
#include "uci.h"
#include "util.h"

static void usage(void) {
    printf("%s %s - a UCI chess engine\n\n", ENGINE_NAME, ENGINE_VERSION);
    printf("usage:\n"
           "  knight                      speak UCI on stdin/stdout\n"
           "  knight perft N [FEN]        count leaf nodes to depth N\n"
           "  knight divide N [FEN]       per-move perft breakdown\n"
           "  knight bench [DEPTH]        fixed-depth search benchmark (default 6)\n"
           "  knight selfplay [MS] [PLY]  engine plays itself (default 100 ms, 120 plies)\n"
           "  knight eval FEN             static evaluation in centipawns\n"
           "  knight --version | --help\n");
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
        run_bench(argc > 2 ? atoi(argv[2]) : 6);
    } else if (strcmp(cmd, "selfplay") == 0) {
        run_selfplay(argc > 2 ? atol(argv[2]) : 100, argc > 3 ? atoi(argv[3]) : 120);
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

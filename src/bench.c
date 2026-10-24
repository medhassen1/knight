#include <stdio.h>

#include "bench.h"
#include "movegen.h"
#include "notation.h"
#include "search.h"
#include "tt.h"
#include "util.h"

static const char *bench_fens[] = {
    STARTPOS_FEN,
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1",
    "2r3k1/pp3ppp/4p3/3pP3/3P4/P4N2/1P3PPP/6K1 b - - 0 1",
};

static uint64_t bench_run(int depth, bool verbose) {
    static Position pos;
    if (tt_entries() == 0) tt_resize(16);
    uint64_t total = 0;
    for (size_t i = 0; i < sizeof bench_fens / sizeof *bench_fens; i++) {
        pos_set_fen(&pos, bench_fens[i]);
        tt_clear();
        search_reset();
        Limits lim = {0};
        lim.depth = depth;
        SearchResult r = search_run(&pos, &lim, false);
        if (verbose) {
            char mv[8];
            move_to_uci(r.best, mv);
            printf("position %zu: best %s nodes %llu\n", i + 1, mv, (unsigned long long)r.nodes);
        }
        total += r.nodes;
    }
    return total;
}

uint64_t bench_nodes(int depth) { return bench_run(depth, false); }

void run_bench(int depth) {
    long start = now_ms();
    uint64_t total = bench_run(depth, true);
    long ms = now_ms() - start;
    if (ms < 1) ms = 1;
    printf("\nnodes: %llu\ntime: %ld ms\nnps: %llu\n", (unsigned long long)total, ms,
           (unsigned long long)(total * 1000 / (uint64_t)ms));
}

void run_selfplay(long movetime_ms, int max_plies) {
    static Position pos;
    pos_startpos(&pos);
    if (tt_entries() == 0) tt_resize(16);
    tt_clear();
    search_reset();
    int ply = 0;
    const char *result = "*";
    while (ply < max_plies) {
        Move legal[MAX_MOVES];
        if (gen_legal(&pos, legal) == 0) {
            result = in_check(&pos) ? (pos.side == WHITE ? "0-1" : "1-0") : "1/2-1/2";
            break;
        }
        if (is_draw(&pos)) {
            result = "1/2-1/2";
            break;
        }
        Limits lim = {0};
        lim.movetime = movetime_ms;
        SearchResult r = search_run(&pos, &lim, false);
        char san[16];
        move_to_san(&pos, r.best, san);
        if (pos.side == WHITE) printf("%d. ", pos.fullmove);
        printf("%s ", san);
        if (!make_move(&pos, r.best)) {
            printf("\nillegal move chosen\n");
            result = "?";
            break;
        }
        ply++;
        if (ply % 10 == 0) printf("\n");
    }
    printf("\n%s\n", result);
}

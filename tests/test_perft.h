#ifndef KNIGHT_TEST_PERFT_H
#define KNIGHT_TEST_PERFT_H

#include "harness.h"
#include "perft.h"
#include "position.h"

typedef struct {
    const char *name;
    const char *fen;
    int depth;
    unsigned long long nodes;
} PerftCase;

/* Reference counts from the Chess Programming Wiki perft suite. */
static const PerftCase perft_cases[] = {
    {"startpos d1", STARTPOS_FEN, 1, 20},
    {"startpos d2", STARTPOS_FEN, 2, 400},
    {"startpos d3", STARTPOS_FEN, 3, 8902},
    {"startpos d4", STARTPOS_FEN, 4, 197281},
    {"startpos d5", STARTPOS_FEN, 5, 4865609},
    {"kiwipete d1", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 1, 48},
    {"kiwipete d2", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 2, 2039},
    {"kiwipete d3", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
    {"kiwipete d4", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
    {"position 3 d1", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 1, 14},
    {"position 3 d3", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 3, 2812},
    {"position 3 d5", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
    {"position 4 d1", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 1, 6},
    {"position 4 d3", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 3, 9467},
    {"position 4 d4", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
    {"position 4 mirrored d4", "r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", 4, 422333},
    {"position 5 d1", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 1, 44},
    {"position 5 d3", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, 62379},
    {"position 5 d4", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
    {"position 6 d3", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890},
    {"position 6 d4", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594},
};

static void test_perft_reference_counts(void) {
    static Position p;
    for (size_t i = 0; i < sizeof perft_cases / sizeof *perft_cases; i++) {
        const PerftCase *c = &perft_cases[i];
        if (!pos_set_fen(&p, c->fen)) {
            printf("bad fen in case %s\n", c->name);
            CHECK(false);
            continue;
        }
        uint64_t got = perft(&p, c->depth);
        if (got != c->nodes) printf("  case: %s\n", c->name);
        CHECK_EQ_U64(got, c->nodes);
    }
}

static void test_perft_divide_sums_to_total(void) {
    static Position p;
    pos_startpos(&p);
    FILE *null = fopen("/dev/null", "w");
    CHECK(null != NULL);
    CHECK_EQ_U64(perft_divide(&p, 3, null), 8902);
    fclose(null);
}

#endif

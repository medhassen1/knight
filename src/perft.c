#include "perft.h"
#include "movegen.h"
#include "notation.h"

uint64_t perft(Position *p, int depth) {
    if (depth <= 0) return 1;
    Move list[MAX_MOVES];
    int n = gen_moves(p, list, false);
    uint64_t nodes = 0;
    for (int i = 0; i < n; i++) {
        if (!make_move(p, list[i])) continue;
        nodes += (depth == 1) ? 1 : perft(p, depth - 1);
        unmake_move(p);
    }
    return nodes;
}

uint64_t perft_divide(Position *p, int depth, FILE *out) {
    Move list[MAX_MOVES];
    int n = gen_moves(p, list, false);
    uint64_t total = 0;
    for (int i = 0; i < n; i++) {
        if (!make_move(p, list[i])) continue;
        uint64_t c = (depth <= 1) ? 1 : perft(p, depth - 1);
        unmake_move(p);
        char buf[8];
        move_to_uci(list[i], buf);
        fprintf(out, "%s: %llu\n", buf, (unsigned long long)c);
        total += c;
    }
    fprintf(out, "\nnodes: %llu\n", (unsigned long long)total);
    return total;
}

#ifndef KNIGHT_TEST_RANDOM_H
#define KNIGHT_TEST_RANDOM_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "search.h"
#include "tt.h"

/* Small deterministic generator so failures reproduce. */
static uint64_t rnd_state = 0x1234567887654321ULL;
static uint64_t rnd(void) {
    rnd_state ^= rnd_state << 13;
    rnd_state ^= rnd_state >> 7;
    rnd_state ^= rnd_state << 17;
    return rnd_state;
}

/* Play random legal moves, checking invariants after every move, then
 * unwind the whole game and check we are back at the start. */
static void test_random_games_keep_invariants(void) {
    static Position p;
    for (int game = 0; game < 150; game++) {
        pos_startpos(&p);
        int made = 0;
        for (int ply = 0; ply < 300; ply++) {
            Move list[MAX_MOVES];
            int n = gen_legal(&p, list);
            if (n == 0 || is_draw(&p)) break;
            Move m = list[rnd() % (uint64_t)n];
            if (!make_move(&p, m)) {
                CHECK(false); /* gen_legal said it was legal */
                break;
            }
            made++;
            if (p.hash != pos_compute_hash(&p)) {
                CHECK(false);
                break;
            }
            /* The FEN round trip must reproduce the same position. */
            char fen[128];
            static Position q;
            pos_to_fen(&p, fen, sizeof fen);
            if (!pos_set_fen(&q, fen) || q.all != p.all || q.side != p.side) {
                printf("  fen round trip failed: %s\n", fen);
                CHECK(false);
                break;
            }
            /* The side that just moved must never be left in check. */
            if (attacked(&p, king_sq(&p, p.side ^ 1), p.side)) {
                CHECK(false);
                break;
            }
        }
        for (int i = 0; i < made; i++) unmake_move(&p);
        char fen[128];
        pos_to_fen(&p, fen, sizeof fen);
        CHECK_STR(fen, STARTPOS_FEN);
        CHECK(p.ply == 0);
    }
}

/* From positions reached by random play, the search must always return a
 * legal move (or none only when the game is over). */
static void test_search_returns_legal_moves_from_random_positions(void) {
    static Position p;
    for (int game = 0; game < 25; game++) {
        pos_startpos(&p);
        int target = 6 + (int)(rnd() % 60);
        for (int ply = 0; ply < target; ply++) {
            Move list[MAX_MOVES];
            int n = gen_legal(&p, list);
            if (n == 0) break;
            make_move(&p, list[rnd() % (uint64_t)n]);
        }
        Move legal[MAX_MOVES];
        int n = gen_legal(&p, legal);
        Limits lim = {0};
        lim.depth = 3;
        tt_clear();
        SearchResult r = search_run(&p, &lim, false);
        if (n == 0) {
            CHECK(r.best == MOVE_NONE);
            continue;
        }
        bool found = false;
        for (int i = 0; i < n; i++) found = found || legal[i] == r.best;
        if (!found) {
            char fen[128];
            pos_to_fen(&p, fen, sizeof fen);
            printf("  illegal best move in %s\n", fen);
        }
        CHECK(found);
    }
}

#endif

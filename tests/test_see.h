#ifndef KNIGHT_TEST_SEE_H
#define KNIGHT_TEST_SEE_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "see.h"

/* Build a pseudo-legal move from UCI text without checking legality, so the
 * exchange can be tested on moves like a king capturing a defended piece. */
static Move raw_move(const char *uci) {
    int from = SQ(uci[0] - 'a', uci[1] - '1'), to = SQ(uci[2] - 'a', uci[3] - '1');
    int promo = 0;
    switch (uci[4]) {
    case 'n': promo = KNIGHT; break;
    case 'b': promo = BISHOP; break;
    case 'r': promo = ROOK; break;
    case 'q': promo = QUEEN; break;
    default: break;
    }
    return MAKE_MOVE(from, to, promo);
}

/* SEE of the UCI move `uci` in the position `fen`. */
static int see_of(const char *fen, const char *uci) {
    static Position p;
    CHECK(pos_set_fen(&p, fen));
    return see(&p, raw_move(uci));
}

static void test_see_simple_captures(void) {
    /* A pawn takes an undefended pawn. */
    CHECK(see_of("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1", "e4d5") == 100);
    /* Pawn takes a pawn that is recaptured: an even trade. */
    CHECK(see_of("4k3/8/4p3/3p4/4P3/8/8/4K3 w - - 0 1", "e4d5") == 0);
    /* Queen takes a pawn defended by a pawn. */
    CHECK(see_of("4k3/8/4p3/3p4/8/8/8/3QK3 w - - 0 1", "d1d5") == 100 - 900);
    /* Knight takes a pawn defended by a pawn. */
    CHECK(see_of("4k3/8/4p3/3p4/8/2N5/8/4K3 w - - 0 1", "c3d5") == 100 - 320);
    /* Quiet moves are worth nothing. */
    CHECK(see_of("4k3/8/8/8/8/2N5/8/4K3 w - - 0 1", "c3e4") == 0);
}

static void test_see_follows_the_whole_exchange(void) {
    /* Two rooks against two rooks on the d-file: the first capture loses a rook for a pawn. */
    CHECK(see_of("3r3k/3r4/8/3p4/8/8/3R4/3R2K1 w - - 0 1", "d2d5") == 100 - 500);
    /* Remove one defender and the exchange wins a pawn plus a rook minus a rook. */
    CHECK(see_of("7k/3r4/8/3p4/8/8/3R4/3R2K1 w - - 0 1", "d2d5") == 100);
    /* Either side may stop: capturing a defended pawn with a pawn then a rook behind it. */
    CHECK(see_of("3r3k/8/8/3p4/4P3/8/8/3RK3 w - - 0 1", "e4d5") == 100);
}

static void test_see_special_moves(void) {
    /* En passant wins the pawn it passes. */
    CHECK(see_of("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6") == 100);
    /* Promotion by capture counts the captured piece and the new queen. */
    CHECK(see_of("1n2k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7b8q") == 320 + 800);
    /* A quiet promotion is worth the difference between queen and pawn. */
    CHECK(see_of("4k3/P7/8/8/8/8/8/4K3 w - - 0 1", "a7a8q") == 800);
    /* A king never wins by capturing a defended piece. */
    CHECK(see_of("4k3/8/4p3/3r4/3K4/8/8/8 w - - 0 1", "d4d5") == 500 - 20000);
    /* An undefended piece may be taken by the king. */
    CHECK(see_of("4k3/8/8/3r4/3K4/8/8/8 w - - 0 1", "d4d5") == 500);
}

static void test_see_ge_matches_see(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "3r3k/3r4/8/3p4/8/8/3R4/3R2K1 w - - 0 1"));
    Move m = raw_move("d2d5");
    int v = see(&p, m);
    CHECK(see_ge(&p, m, v));
    CHECK(!see_ge(&p, m, v + 1));
    CHECK(see_ge(&p, m, v - 50));
    CHECK(see_value(PAWN) == 100 && see_value(QUEEN) == 900 && see_value(KING) == 20000);
}

static void test_see_bounds_over_random_games(void) {
    static Position p;
    uint64_t x = 88172645463325252ULL;
    int captures = 0;
    for (int game = 0; game < 60; game++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 120; ply++) {
            Move list[MAX_MOVES];
            int n = gen_legal(&p, list);
            if (n == 0 || is_draw(&p)) break;
            for (int i = 0; i < n; i++) {
                Move m = list[i];
                int victim = p.mailbox[MOVE_TO(m)];
                int s = see(&p, m);
                int upper = (victim == NO_PIECE ? 0 : see_value(PIECE_TYPE(victim))) +
                            (MOVE_PROMO(m) ? see_value(MOVE_PROMO(m)) - see_value(PAWN) : 0);
                if (PIECE_TYPE(p.mailbox[MOVE_FROM(m)]) == PAWN && MOVE_TO(m) == p.ep && FILE_OF(MOVE_FROM(m)) != FILE_OF(MOVE_TO(m)))
                    upper = see_value(PAWN);
                /* The mover can never net more than it takes in the first capture. */
                CHECK(s <= upper);
                /* Quiet non-promoting moves never gain anything. */
                if (upper == 0) CHECK(s <= 0);
                /* See must be consistent with its own threshold test. */
                CHECK(see_ge(&p, m, s) && !see_ge(&p, m, s + 1));
                if (victim != NO_PIECE) captures++;
            }
            x ^= x << 13;
            x ^= x >> 7;
            x ^= x << 17;
            make_move(&p, list[x % (uint64_t)n]);
        }
    }
    CHECK(captures > 1000);
}

#endif

#ifndef KNIGHT_TEST_RULES_H
#define KNIGHT_TEST_RULES_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"

static void play(Position *p, const char *moves) {
    char buf[256];
    strncpy(buf, moves, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        Move m = parse_uci_move(p, tok);
        if (m == MOVE_NONE || !make_move(p, m)) {
            printf("  could not play %s\n", tok);
            t_fails++;
            return;
        }
    }
}

static void test_threefold_style_repetition(void) {
    Position p;
    pos_startpos(&p);
    CHECK(!is_repetition(&p));
    play(&p, "g1f3 g8f6 f3g1 f6g8");
    CHECK(is_repetition(&p));
    CHECK(is_draw(&p));
    /* A capture or pawn move resets the window. */
    pos_startpos(&p);
    play(&p, "g1f3 g8f6 f3g1 f6g8 e2e4");
    CHECK(!is_repetition(&p));
}

static void test_fifty_move_rule(void) {
    Position p;
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/R3K3 w - - 99 80");
    CHECK(!is_draw(&p));
    play(&p, "a1a2");
    CHECK(p.halfmove == 100);
    CHECK(is_draw(&p));
}

static void test_insufficient_material(void) {
    Position p;
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(insufficient_material(&p));
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/3NK3 w - - 0 1");
    CHECK(insufficient_material(&p));
    pos_set_fen(&p, "4kb2/8/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(insufficient_material(&p));
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/2NNK3 w - - 0 1");
    CHECK(!insufficient_material(&p));
    pos_set_fen(&p, "4k3/8/8/8/8/8/P7/4K3 w - - 0 1");
    CHECK(!insufficient_material(&p));
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/R3K3 w - - 0 1");
    CHECK(!insufficient_material(&p));
}

static void test_checkmate_and_stalemate_detection(void) {
    Position p;
    Move list[MAX_MOVES];
    pos_set_fen(&p, "rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3");
    CHECK(in_check(&p));
    CHECK(gen_legal(&p, list) == 0); /* fool's mate */
    pos_set_fen(&p, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    CHECK(!in_check(&p));
    CHECK(gen_legal(&p, list) == 0); /* stalemate */
}

static void test_uci_notation(void) {
    Position p;
    char buf[16];
    pos_startpos(&p);
    Move m = parse_uci_move(&p, "e2e4");
    move_to_uci(m, buf);
    CHECK_STR(buf, "e2e4");
    CHECK(parse_uci_move(&p, "e2e5") == MOVE_NONE);
    CHECK(parse_uci_move(&p, "zz") == MOVE_NONE);
    move_to_uci(MOVE_NONE, buf);
    CHECK_STR(buf, "0000");
    pos_set_fen(&p, "8/P6k/8/8/8/8/8/K7 w - - 0 1");
    move_to_uci(parse_uci_move(&p, "a7a8q"), buf);
    CHECK_STR(buf, "a7a8q");
    move_to_uci(parse_uci_move(&p, "a7a8n"), buf);
    CHECK_STR(buf, "a7a8n");
}

static void san_of(Position *p, const char *uci, char *out) {
    Move m = parse_uci_move(p, uci);
    if (m == MOVE_NONE) {
        strcpy(out, "(illegal)");
        return;
    }
    move_to_san(p, m, out);
}

static void test_san_notation(void) {
    Position p;
    char s[16];
    pos_startpos(&p);
    san_of(&p, "e2e4", s);
    CHECK_STR(s, "e4");
    san_of(&p, "g1f3", s);
    CHECK_STR(s, "Nf3");

    pos_set_fen(&p, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    san_of(&p, "e1g1", s);
    CHECK_STR(s, "O-O");
    san_of(&p, "e1c1", s);
    CHECK_STR(s, "O-O-O");
    san_of(&p, "a1a8", s);
    CHECK_STR(s, "Rxa8+");

    /* Two rooks that can reach d1 need a file to disambiguate. */
    pos_set_fen(&p, "4k3/8/8/8/8/4K3/8/R6R w - - 0 1");
    san_of(&p, "a1d1", s);
    CHECK_STR(s, "Rad1");
    san_of(&p, "h1d1", s);
    CHECK_STR(s, "Rhd1");
    san_of(&p, "a1a8", s);
    CHECK_STR(s, "Ra8+");

    /* Rank disambiguation. */
    pos_set_fen(&p, "4k3/R7/8/8/8/8/R7/4K3 w - - 0 1");
    san_of(&p, "a2a4", s);
    CHECK_STR(s, "R2a4");
    san_of(&p, "a7a4", s);
    CHECK_STR(s, "R7a4");

    pos_set_fen(&p, "8/P6k/8/8/8/8/8/K7 w - - 0 1");
    san_of(&p, "a7a8q", s);
    CHECK_STR(s, "a8=Q");
    pos_set_fen(&p, "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3");
    san_of(&p, "e5f6", s);
    CHECK_STR(s, "exf6");
    san_of(&p, "e5d6", s); /* d6 is not the ep square here */
    CHECK_STR(s, "(illegal)");

    pos_set_fen(&p, "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1");
    san_of(&p, "a1a8", s);
    CHECK_STR(s, "Ra8#");
}

#endif

#ifndef KNIGHT_TEST_PGN_H
#define KNIGHT_TEST_PGN_H

#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "pgn.h"

static void fill_game(PgnGame *g, const char *const *uci, int n) {
    memset(g, 0, sizeof *g);
    static Position p;
    pos_startpos(&p);
    for (int i = 0; i < n; i++) {
        Move m = parse_uci_move(&p, uci[i]);
        g->moves[g->n_moves++] = m;
        make_move(&p, m);
    }
    snprintf(g->white, sizeof g->white, "Knight A");
    snprintf(g->black, sizeof g->black, "Knight B");
    snprintf(g->result, sizeof g->result, "1-0");
    snprintf(g->termination, sizeof g->termination, "checkmate");
    snprintf(g->date, sizeof g->date, "2026.10.28");
    g->round = 7;
}

static void test_pgn_formats_tags_and_movetext(void) {
    const char *fools[] = {"f2f3", "e7e5", "g2g4", "d8h4"};
    PgnGame g;
    fill_game(&g, fools, 4);
    snprintf(g.result, sizeof g.result, "0-1");
    char buf[1024];
    int n = pgn_format(&g, buf, sizeof buf);
    CHECK(n > 0 && (size_t)n == strlen(buf));
    CHECK(strstr(buf, "[White \"Knight A\"]") != NULL);
    CHECK(strstr(buf, "[Black \"Knight B\"]") != NULL);
    CHECK(strstr(buf, "[Result \"0-1\"]") != NULL);
    CHECK(strstr(buf, "[Round \"7\"]") != NULL);
    CHECK(strstr(buf, "[Date \"2026.10.28\"]") != NULL);
    CHECK(strstr(buf, "[Termination \"checkmate\"]") != NULL);
    CHECK(strstr(buf, "\n\n1. f3 e5 2. g4 Qh4# 0-1\n\n") != NULL);
}

static void test_pgn_round_trips_through_the_parser(void) {
    /* A real game from the engine's own opening book lines. */
    const char *line[] = {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6", "b5a4", "g8f6", "e1g1", "f8e7", "f1e1", "b7b5", "a4b3", "d7d6"};
    PgnGame g;
    fill_game(&g, line, 14);
    char buf[2048];
    CHECK(pgn_format(&g, buf, sizeof buf) > 0);
    Move back[PGN_MAX_MOVES];
    int n = pgn_parse_moves(buf, back, PGN_MAX_MOVES);
    CHECK(n == 14);
    for (int i = 0; i < n && i < 14; i++) CHECK(back[i] == g.moves[i]);
    CHECK(strstr(buf, "O-O") != NULL); /* castling is written in SAN */
}

static void test_pgn_wraps_lines_at_80_columns(void) {
    static Position p;
    pos_startpos(&p);
    PgnGame g;
    memset(&g, 0, sizeof g);
    snprintf(g.result, sizeof g.result, "1/2-1/2");
    /* shuffle knights back and forth for a long movetext */
    const char *cycle[] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    for (int i = 0; i < 60; i++) {
        Move m = parse_uci_move(&p, cycle[i % 4]);
        g.moves[g.n_moves++] = m;
        make_move(&p, m);
    }
    char buf[8192];
    CHECK(pgn_format(&g, buf, sizeof buf) > 0);
    const char *text = strstr(buf, "\n\n") + 2;
    int longest = 0, lines = 0, cur = 0;
    for (const char *c = text; *c; c++) {
        if (*c == '\n') {
            if (cur > longest) longest = cur;
            if (cur) lines++;
            cur = 0;
        } else {
            cur++;
        }
    }
    CHECK(longest <= 80);
    CHECK(lines >= 3);
    Move back[PGN_MAX_MOVES];
    CHECK(pgn_parse_moves(buf, back, PGN_MAX_MOVES) == 60);
}

static void test_pgn_buffer_too_small_is_reported(void) {
    const char *line[] = {"e2e4", "e7e5"};
    PgnGame g;
    fill_game(&g, line, 2);
    char small[40];
    CHECK(pgn_format(&g, small, sizeof small) == -1);
    char tight[512];
    int need = pgn_format(&g, tight, sizeof tight);
    CHECK(need > 0);
    char exact[512];
    CHECK(pgn_format(&g, exact, (size_t)need + 1) == need);
    CHECK(pgn_format(&g, exact, (size_t)need) == -1);
}

static void test_pgn_empty_and_unfinished_games(void) {
    PgnGame g;
    memset(&g, 0, sizeof g);
    char buf[512];
    CHECK(pgn_format(&g, buf, sizeof buf) > 0);
    CHECK(strstr(buf, "[Result \"*\"]") != NULL);
    CHECK(strstr(buf, "[Date \"????.??.??\"]") != NULL);
    CHECK(strstr(buf, "\n\n*\n") != NULL);
    Move back[8];
    CHECK(pgn_parse_moves(buf, back, 8) == 0);
    char today[16];
    pgn_today(today, sizeof today);
    CHECK(strlen(today) == 10 && today[4] == '.' && today[7] == '.');
}

static void test_pgn_parser_rejects_illegal_moves(void) {
    Move back[8];
    CHECK(pgn_parse_moves("1. e4 e5 2. Ke3 *", back, 8) == -1);
    CHECK(pgn_parse_moves("1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 4. Ba4 Nf6 5. O-O *", back, 8) == -1); /* more than max */
    CHECK(pgn_parse_moves("e2e4 e7e5 g1f3", back, 8) == 3);                                        /* UCI tokens work too */
}

#endif

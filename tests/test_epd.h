#ifndef KNIGHT_TEST_EPD_H
#define KNIGHT_TEST_EPD_H

#include "epd.h"
#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"

static void test_epd_parses_operations(void) {
    EpdCase c;
    char err[64];
    CHECK(epd_parse_line("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - bm Ra8#; id \"back rank\";", &c, err, sizeof err));
    CHECK_STR(c.fen, "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1");
    CHECK(c.n_best == 1 && strcmp(c.best[0], "Ra8#") == 0);
    CHECK_STR(c.id, "back rank");
    CHECK(epd_parse_line("4k3/8/8/8/8/8/8/4K2R w K - bm Rh8+ Rh7; am Kd1; id \"multi\";", &c, err, sizeof err));
    CHECK(c.n_best == 2 && c.n_avoid == 1);
    CHECK_STR(c.best[1], "Rh7");
    CHECK_STR(c.avoid[0], "Kd1");
}

static void test_epd_ignores_comments_and_rejects_garbage(void) {
    EpdCase c;
    char err[64];
    CHECK(!epd_parse_line("", &c, err, sizeof err) && err[0] == 0);
    CHECK(!epd_parse_line("   # a comment", &c, err, sizeof err) && err[0] == 0);
    CHECK(!epd_parse_line("8/8/8 w", &c, err, sizeof err) && err[0] != 0);
    CHECK(!epd_parse_line("4k3/8/8/8/8/8/8/4K3 w - - id \"no operation\";", &c, err, sizeof err) && err[0] != 0);
}

static void test_epd_san_comparison_ignores_marks(void) {
    CHECK(epd_san_equal("Qxf7#", "Qxf7+"));
    CHECK(epd_san_equal("Nf3", "Nf3!"));
    CHECK(!epd_san_equal("Nf3", "Nc3"));
    CHECK(!epd_san_equal("O-O", "O-O-O"));
}

static void test_epd_best_and_avoid_decisions(void) {
    Position p;
    EpdCase c;
    char err[64];
    CHECK(epd_parse_line("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - bm Ra8#;", &c, err, sizeof err));
    CHECK(pos_set_fen(&p, c.fen));
    CHECK(epd_is_solved(&p, &c, parse_uci_move(&p, "a1a8")));
    CHECK(!epd_is_solved(&p, &c, parse_uci_move(&p, "a1a2")));
    CHECK(epd_parse_line("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - am Ra8#;", &c, err, sizeof err));
    CHECK(!epd_is_solved(&p, &c, parse_uci_move(&p, "a1a8")));
    CHECK(epd_is_solved(&p, &c, parse_uci_move(&p, "a1a2")));
}

#endif

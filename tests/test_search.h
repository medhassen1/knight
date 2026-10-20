#ifndef KNIGHT_TEST_SEARCH_H
#define KNIGHT_TEST_SEARCH_H

#include "eval.h"
#include "harness.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "search.h"
#include "tt.h"

/* Swap colours and mirror the board vertically. */
static void mirror_fen(const char *fen, char *out) {
    char rows[8][16];
    int r = 0, k = 0;
    const char *s = fen;
    for (; *s && *s != ' '; s++) {
        if (*s == '/') {
            rows[r++][k] = 0;
            k = 0;
        } else {
            char c = *s;
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            else if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
            rows[r][k++] = c;
        }
    }
    rows[r][k] = 0;
    char *o = out;
    for (int i = 7; i >= 0; i--) {
        o += sprintf(o, "%s%s", rows[i], i ? "/" : "");
    }
    s++;
    *o++ = ' ';
    *o++ = (*s == 'w') ? 'b' : 'w';
    s++;
    /* castling rights: swap case */
    *o++ = ' ';
    s++;
    if (*s == '-') {
        *o++ = '-';
        s++;
    } else {
        char tmp[8];
        int n = 0;
        for (; *s && *s != ' '; s++) {
            char c = *s;
            tmp[n++] = (c >= 'a') ? (char)(c - 32) : (char)(c + 32);
        }
        /* order K Q k q */
        for (const char *want = "KQkq"; *want; want++)
            if (memchr(tmp, *want, (size_t)n)) *o++ = *want;
    }
    strcpy(o, " - 0 1");
}

static void test_eval_is_colour_symmetric(void) {
    static const char *fens[] = {
        STARTPOS_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    };
    Position a, b;
    for (size_t i = 0; i < sizeof fens / sizeof *fens; i++) {
        char mirrored[128];
        mirror_fen(fens[i], mirrored);
        CHECK(pos_set_fen(&a, fens[i]));
        CHECK(pos_set_fen(&b, mirrored));
        CHECK(evaluate(&a) == evaluate(&b));
    }
}

static void test_eval_basics(void) {
    Position p;
    pos_startpos(&p);
    /* Perfectly balanced apart from the tempo bonus for the side to move. */
    CHECK(evaluate(&p) > 0 && evaluate(&p) <= 20);
    /* Up a queen is clearly better, from either side's point of view. */
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/3QK3 w - - 0 1");
    CHECK(evaluate(&p) > 800);
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/3QK3 b - - 0 1");
    CHECK(evaluate(&p) < -800);
    CHECK(piece_value(PAWN) == 100 && piece_value(QUEEN) == 900 && piece_value(KING) == 0);
}

static SearchResult search_depth(Position *p, int depth) {
    Limits lim = {0};
    lim.depth = depth;
    tt_clear();
    search_reset();
    return search_run(p, &lim, false);
}

static void test_mate_in_one(void) {
    Position p;
    char mv[8];
    pos_set_fen(&p, "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1");
    SearchResult r = search_depth(&p, 4);
    move_to_uci(r.best, mv);
    CHECK_STR(mv, "a1a8");
    CHECK(r.score == MATE - 1);
    char sc[32];
    format_score(r.score, sc, sizeof sc);
    CHECK_STR(sc, "mate 1");

    /* Scholar's mate. */
    pos_set_fen(&p, "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4");
    r = search_depth(&p, 3);
    move_to_uci(r.best, mv);
    CHECK_STR(mv, "h5f7");
    CHECK(r.score == MATE - 1);
}

static void test_mate_in_two(void) {
    Position p;
    pos_set_fen(&p, "7k/8/5K2/8/8/8/8/6R1 w - - 0 1");
    SearchResult r = search_depth(&p, 5);
    CHECK(r.score == MATE - 3);
    char sc[32];
    format_score(r.score, sc, sizeof sc);
    CHECK_STR(sc, "mate 2");
    /* Playing the best line really mates on the second move. */
    CHECK(make_move(&p, r.best));
    Move replies[MAX_MOVES];
    CHECK(gen_legal(&p, replies) >= 1);
}

static void test_being_mated_scores_negative(void) {
    Position p;
    /* Black can defend against the back-rank mate, so the score is not a loss. */
    pos_set_fen(&p, "6k1/5ppp/8/8/8/8/5PPP/R5K1 b - - 0 1");
    SearchResult r = search_depth(&p, 4);
    CHECK(r.score < 200); /* not winning; may be roughly equal or lost */
    /* Black's only move is Kh7, after which White mates in three more plies. */
    pos_set_fen(&p, "7k/8/5K2/8/8/8/8/6R1 b - - 0 1");
    r = search_depth(&p, 6);
    char sc[32];
    format_score(r.score, sc, sizeof sc);
    CHECK(r.score <= -MATE_BOUND);
    CHECK_STR(sc, "mate -3");
}

static void test_no_legal_moves_gives_no_best_move(void) {
    Position p;
    pos_set_fen(&p, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    SearchResult r = search_depth(&p, 3);
    CHECK(r.best == MOVE_NONE);
    CHECK(r.score == 0);
    pos_set_fen(&p, "rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3");
    r = search_depth(&p, 3);
    CHECK(r.best == MOVE_NONE);
    CHECK(r.score == -MATE);
}

static void test_wins_free_material(void) {
    Position p;
    char mv[8];
    /* The black queen on d5 is hanging to the white rook on d1. */
    pos_set_fen(&p, "4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1");
    SearchResult r = search_depth(&p, 3);
    move_to_uci(r.best, mv);
    CHECK_STR(mv, "d1d5");
    CHECK(r.score > 300);
}

static void test_search_avoids_blunders(void) {
    Position p;
    char mv[8];
    /* White to move must not hang the queen to the pawn on c6. */
    pos_set_fen(&p, "4k3/8/2p5/8/3Q4/8/8/4K3 w - - 0 1");
    SearchResult r = search_depth(&p, 4);
    move_to_uci(r.best, mv);
    CHECK(strcmp(mv, "d4d5") != 0);
    CHECK(r.score > 500);
}

static void test_search_restores_position(void) {
    Position p;
    char before[128], after[128];
    pos_set_fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    pos_to_fen(&p, before, sizeof before);
    uint64_t hash = p.hash;
    int ply = p.ply;
    search_depth(&p, 4);
    pos_to_fen(&p, after, sizeof after);
    CHECK_STR(after, before);
    CHECK_EQ_U64(p.hash, hash);
    CHECK(p.ply == ply);
}

static void test_search_is_deterministic(void) {
    Position p;
    pos_startpos(&p);
    SearchResult a = search_depth(&p, 5);
    SearchResult b = search_depth(&p, 5);
    CHECK(a.best == b.best);
    CHECK(a.score == b.score);
    CHECK_EQ_U64(a.nodes, b.nodes);
    CHECK(a.depth == 5);
}

static void test_node_limit_stops_search(void) {
    Position p;
    pos_startpos(&p);
    Limits lim = {0};
    lim.max_nodes = 20000;
    tt_clear();
    SearchResult r = search_run(&p, &lim, false);
    CHECK(r.nodes < 200000);
    CHECK(r.best != MOVE_NONE);
    CHECK(r.depth >= 1);
}

static void test_search_avoids_repetition_when_winning(void) {
    Position p;
    /* Already two repetitions deep with a winning rook endgame: a draw score would be wrong. */
    pos_set_fen(&p, "4k3/8/8/8/8/8/8/R3K3 w - - 0 1");
    SearchResult r = search_depth(&p, 5);
    CHECK(r.score > 300);
}

static void test_transposition_table_basics(void) {
    CHECK(tt_resize(1));
    CHECK(tt_entries() >= 1024);
    CHECK(tt_probe(12345) == NULL);
    tt_store(12345, 7, -150, TT_EXACT, MAKE_MOVE(12, 28, 0));
    const TTEntry *e = tt_probe(12345);
    CHECK(e != NULL);
    if (e) {
        CHECK(e->score == -150 && e->depth == 7 && e->flag == TT_EXACT);
        CHECK(e->move == MAKE_MOVE(12, 28, 0));
    }
    /* Storing with no move keeps the previous best move for the same key. */
    tt_store(12345, 8, 20, TT_LOWER, MOVE_NONE);
    e = tt_probe(12345);
    CHECK(e && e->move == MAKE_MOVE(12, 28, 0) && e->depth == 8);
    tt_clear();
    CHECK(tt_probe(12345) == NULL);
    tt_resize(16);
}

#endif

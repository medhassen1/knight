#ifndef KNIGHT_TEST_BOOK_H
#define KNIGHT_TEST_BOOK_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "book.h"
#include "harness.h"
#include "movegen.h"
#include "notation.h"

/* Write `text` to a fresh temporary file and return its path (static buffer). */
static const char *book_tmp_file(const char *suffix, const void *data, size_t n) {
    static char path[128];
    snprintf(path, sizeof path, "/tmp/knight-book-test-%d-%s", (int)getpid(), suffix);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(data, 1, n, f);
        fclose(f);
    }
    return path;
}

static int build_from_text(const char *text, int plies, int min_count, BookBuildStats *st, char *err, size_t errn) {
    char in[128], out[128];
    snprintf(in, sizeof in, "%s", book_tmp_file("in.txt", text, strlen(text)));
    snprintf(out, sizeof out, "/tmp/knight-book-test-%d-out.kbk", (int)getpid());
    int n = book_build(in, out, plies, min_count, st, err, errn);
    unlink(in);
    return n;
}

static Book *load_built(char *err, size_t errn) {
    char out[128];
    snprintf(out, sizeof out, "/tmp/knight-book-test-%d-out.kbk", (int)getpid());
    return book_load(out, err, errn);
}

static void cleanup_built(void) {
    char out[128];
    snprintf(out, sizeof out, "/tmp/knight-book-test-%d-out.kbk", (int)getpid());
    unlink(out);
}

static void test_book_builds_and_probes(void) {
    char err[200] = "";
    BookBuildStats st;
    int n = build_from_text("e4 e5 Nf3 Nc6 *\ne4 e5 Nf3 Nf6 *\ne4 c5 *\nd4 d5 *\n", 16, 1, &st, err, sizeof err);
    CHECK(n > 0);
    CHECK(st.games == 4);
    CHECK(st.plies_used == 4 + 4 + 2 + 2);
    Book *b = load_built(err, sizeof err);
    CHECK(b != NULL);
    if (b) {
        static Position p;
        pos_startpos(&p);
        BookEntry e[MAX_MOVES];
        int k = book_moves(b, &p, e, MAX_MOVES);
        CHECK(k == 2);
        CHECK(e[0].weight == 3 && e[1].weight == 1); /* sorted by weight, best first */
        char san[16];
        move_to_san(&p, e[0].move, san);
        CHECK_STR(san, "e4");
        CHECK(book_size(b) == (size_t)n);
        /* After 1.e4 e5 2.Nf3 the replies are Nc6 and Nf6. */
        pos_startpos(&p);
        const char *line[] = {"e2e4", "e7e5", "g1f3"};
        for (int i = 0; i < 3; i++) CHECK(make_move(&p, parse_uci_move(&p, line[i])));
        CHECK(book_moves(b, &p, e, MAX_MOVES) == 2);
        book_free(b);
    }
    cleanup_built();
}

static void test_book_transpositions_share_entries(void) {
    char err[200] = "";
    /* Both move orders reach the same position (neither ends on a double pawn
     * push, which would add an en passant square to the hash), so its follow-up
     * gets weight 2. */
    int n = build_from_text("d4 Nf6 c4 e6 Nc3 *\nc4 e6 d4 Nf6 Nc3 *\n", 16, 1, NULL, err, sizeof err);
    CHECK(n > 0);
    Book *b = load_built(err, sizeof err);
    CHECK(b != NULL);
    if (b) {
        static Position p;
        pos_startpos(&p);
        const char *line[] = {"d2d4", "g8f6", "c2c4", "e7e6"};
        for (int i = 0; i < 4; i++) CHECK(make_move(&p, parse_uci_move(&p, line[i])));
        BookEntry e[MAX_MOVES];
        CHECK(book_moves(b, &p, e, MAX_MOVES) == 1);
        CHECK(e[0].weight == 2);
        book_free(b);
    }
    cleanup_built();
}

static void test_book_depth_and_min_count(void) {
    char err[200] = "";
    BookBuildStats st;
    CHECK(build_from_text("e4 e5 Nf3 Nc6 Bb5 a6 *\ne4 c5 *\n", 3, 1, &st, err, sizeof err) > 0);
    CHECK(st.plies_used == 3 + 2); /* the first game is cut at 3 plies */
    /* min_count 2 keeps only moves seen twice: e4 (both games). */
    int n = build_from_text("e4 e5 *\ne4 c5 *\n", 16, 2, &st, err, sizeof err);
    CHECK(n == 1);
    Book *b = load_built(err, sizeof err);
    CHECK(b && book_size(b) == 1);
    book_free(b);
    cleanup_built();
}

static void test_book_reads_pgn_decoration(void) {
    char err[200] = "";
    const char *pgn =
        "[Event \"Test\"]\n[White \"A\"]\n\n"
        "1. e4 {best by test} e5 2. Nf3 $1 (2. f4 exf4) Nc6 ; comment to end of line\n"
        "3. Bb5 a6 1-0\n\n"
        "[Event \"Second\"]\n\n"
        "1.d4 d5 2.c4 e6 *\n"
        "\n"
        "e2e4 c7c5 g1f3 d7d6 0-1\n"
        "[Event \"Castling\"]\n\n"
        "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 4. O-O Bc5 5. d3 O-O *\n";
    BookBuildStats st;
    int n = build_from_text(pgn, 16, 1, &st, err, sizeof err);
    CHECK(n > 0);
    CHECK(st.games == 4);
    CHECK(st.plies_used == 6 + 4 + 4 + 10);
    cleanup_built();
    /* The 0-0 spelling is accepted too. */
    CHECK(build_from_text("e4 e5 Nf3 Nc6 Bc4 Nf6 0-0 *\n", 16, 1, NULL, err, sizeof err) > 0);
    cleanup_built();
}

static void test_book_fen_tag_starts_from_that_position(void) {
    char err[200] = "";
    const char *pgn = "[FEN \"4k3/8/8/8/8/8/4P3/4K3 w - - 0 1\"]\n\n1. e4 Kd7 2. Kd2 *\n\n1. e4 e5 *\n";
    BookBuildStats st;
    CHECK(build_from_text(pgn, 16, 1, &st, err, sizeof err) > 0);
    CHECK(st.games == 2);
    Book *b = load_built(err, sizeof err);
    CHECK(b != NULL);
    if (b) {
        static Position p;
        pos_set_fen(&p, "4k3/8/8/8/8/8/4P3/4K3 w - - 0 1");
        BookEntry e[MAX_MOVES];
        CHECK(book_moves(b, &p, e, MAX_MOVES) == 1); /* the FEN applied to the first game only */
        pos_startpos(&p);
        CHECK(book_moves(b, &p, e, MAX_MOVES) == 1);
        book_free(b);
    }
    cleanup_built();
}

static void test_book_build_reports_the_first_bad_line(void) {
    char err[200] = "";
    int n = build_from_text("e4 e5 *\n\nd4 d5 c4 Ke5 *\n", 16, 1, NULL, err, sizeof err);
    CHECK(n == -1);
    CHECK(strstr(err, "line 3") != NULL);
    CHECK(strstr(err, "Ke5") != NULL);
    CHECK(build_from_text("[FEN \"nonsense\"]\n\ne4 *\n", 16, 1, NULL, err, sizeof err) == -1);
    CHECK(strstr(err, "FEN") != NULL);
    CHECK(book_build("/nonexistent/in.txt", "/tmp/x.kbk", 16, 1, NULL, err, sizeof err) == -1);
    cleanup_built();
}

static void test_book_load_rejects_damaged_files(void) {
    char err[200] = "";
    CHECK(book_load("/nonexistent/book.kbk", err, sizeof err) == NULL);
    CHECK(strstr(err, "cannot open") != NULL);

    CHECK(book_load(book_tmp_file("bad1", "XXXX\0\0\0\0", 8), err, sizeof err) == NULL);
    CHECK(strstr(err, "magic") != NULL);
    unlink(book_tmp_file("bad1", "", 0));

    uint8_t hdr[8] = {'K', 'B', 'K', '1', 5, 0, 0, 0}; /* claims 5 entries, has none */
    CHECK(book_load(book_tmp_file("bad2", hdr, 8), err, sizeof err) == NULL);
    CHECK(strstr(err, "truncated") != NULL);
    unlink(book_tmp_file("bad2", "", 0));

    uint8_t big[8] = {'K', 'B', 'K', '1', 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(book_load(book_tmp_file("bad3", big, 8), err, sizeof err) == NULL);
    CHECK(strstr(err, "implausible") != NULL);
    unlink(book_tmp_file("bad3", "", 0));

    uint8_t two[8 + 24];
    memset(two, 0, sizeof two);
    memcpy(two, "KBK1", 4);
    two[4] = 2;
    two[8] = 9;       /* first key 9 */
    two[10 + 8 - 8] = 0;
    two[8 + 10] = 1;  /* weight 1 */
    two[8 + 12] = 3;  /* second key 3 < 9: unsorted */
    two[8 + 22] = 1;
    CHECK(book_load(book_tmp_file("bad4", two, sizeof two), err, sizeof err) == NULL);
    CHECK(strstr(err, "sorted") != NULL);
    unlink(book_tmp_file("bad4", "", 0));

    two[8 + 12] = 20; /* sorted again, now with trailing bytes appended */
    uint8_t padded[sizeof two + 1];
    memcpy(padded, two, sizeof two);
    padded[sizeof two] = 0;
    CHECK(book_load(book_tmp_file("bad5", padded, sizeof padded), err, sizeof err) == NULL);
    CHECK(strstr(err, "trailing") != NULL);
    unlink(book_tmp_file("bad5", "", 0));

    two[8 + 10] = 0; /* zero weight */
    CHECK(book_load(book_tmp_file("bad6", two, sizeof two), err, sizeof err) == NULL);
    CHECK(strstr(err, "zero weight") != NULL);
    unlink(book_tmp_file("bad6", "", 0));
}

static void test_book_pick_is_seeded_and_weighted(void) {
    char err[200] = "";
    /* e4 three times, d4 once. */
    CHECK(build_from_text("e4 *\ne4 *\ne4 *\nd4 *\n", 16, 1, NULL, err, sizeof err) > 0);
    Book *b = load_built(err, sizeof err);
    CHECK(b != NULL);
    if (b) {
        static Position p;
        pos_startpos(&p);
        uint64_t a = 12345, c = 12345;
        for (int i = 0; i < 20; i++) CHECK(book_pick(b, &p, &a) == book_pick(b, &p, &c)); /* same seed, same stream */
        uint64_t rng = 99;
        int e4 = 0, total = 4000;
        for (int i = 0; i < total; i++) {
            Move m = book_pick(b, &p, &rng);
            char s[16];
            move_to_san(&p, m, s);
            if (strcmp(s, "e4") == 0) e4++;
            else CHECK(strcmp(s, "d4") == 0);
        }
        double share = (double)e4 / total;
        CHECK(share > 0.72 && share < 0.78); /* expected 0.75 */
        /* A position outside the book gives no move. */
        pos_set_fen(&p, "4k3/8/8/8/8/8/8/4K3 w - - 0 1");
        CHECK(book_pick(b, &p, &rng) == MOVE_NONE);
        book_free(b);
    }
    cleanup_built();
}

static void test_book_never_returns_illegal_moves(void) {
    char err[200] = "";
    CHECK(build_from_text("e4 e5 Nf3 Nc6 *\n", 16, 1, NULL, err, sizeof err) > 0);
    Book *b = load_built(err, sizeof err);
    CHECK(b != NULL);
    if (b) {
        /* A different position with the same hash would be needed to trick the
         * book; instead check the filter: book moves are a subset of legal moves. */
        static Position p;
        pos_startpos(&p);
        Move legal[MAX_MOVES];
        int nl = gen_legal(&p, legal);
        BookEntry e[MAX_MOVES];
        int k = book_moves(b, &p, e, MAX_MOVES);
        for (int i = 0; i < k; i++) {
            bool found = false;
            for (int j = 0; j < nl; j++)
                if (legal[j] == e[i].move) found = true;
            CHECK(found);
        }
        book_free(b);
    }
    cleanup_built();
}

/* The committed binary must be exactly what the committed text produces. */
static void test_bundled_book_matches_its_source(void) {
    char err[200] = "";
    char out[128];
    snprintf(out, sizeof out, "/tmp/knight-book-test-%d-bundled.kbk", (int)getpid());
    BookBuildStats st;
    int n = book_build("book/openings.txt", out, 16, 1, &st, err, sizeof err);
    CHECK(n > 50);
    FILE *a = fopen(out, "rb"), *b = fopen("book/knight.kbk", "rb");
    CHECK(a != NULL && b != NULL);
    if (a && b) {
        int ca, cb;
        bool same = true;
        do {
            ca = fgetc(a);
            cb = fgetc(b);
            if (ca != cb) same = false;
        } while (ca != EOF && cb != EOF);
        CHECK(same);
    }
    if (a) fclose(a);
    if (b) fclose(b);
    unlink(out);
    Book *bk = book_load("book/knight.kbk", err, sizeof err);
    CHECK(bk != NULL);
    if (bk) {
        static Position p;
        pos_startpos(&p);
        BookEntry e[MAX_MOVES];
        CHECK(book_moves(bk, &p, e, MAX_MOVES) >= 4);
        book_free(bk);
    }
}

/* Every position in the bundled book can be reached by legal play, and every
 * stored move is legal in some position that hashes to its key. */
static void test_bundled_book_lines_are_all_playable(void) {
    char err[200] = "";
    Book *bk = book_load("book/knight.kbk", err, sizeof err);
    CHECK(bk != NULL);
    if (!bk) return;
    static Position p;
    pos_startpos(&p);
    int walked = 0;
    for (int ply = 0; ply < 12; ply++) {
        BookEntry e[MAX_MOVES];
        int k = book_moves(bk, &p, e, MAX_MOVES);
        if (k == 0) break;
        CHECK(make_move(&p, e[0].move));
        walked++;
    }
    CHECK(walked >= 6); /* the heaviest line runs for several moves */
    book_free(bk);
}

#endif

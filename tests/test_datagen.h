#ifndef KNIGHT_TEST_DATAGEN_H
#define KNIGHT_TEST_DATAGEN_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "datagen.h"
#include "harness.h"
#include "position.h"

static DatagenConfig tiny_datagen(int games) {
    DatagenConfig c = datagen_default_config();
    c.games = games;
    c.nodes = 400;
    c.keep_one_in = 2;
    c.max_plies = 70;
    c.skip_plies = 6;
    return c;
}

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *s = malloc((size_t)n + 1);
    if (s && fread(s, 1, (size_t)n, f) == (size_t)n) s[n] = 0;
    fclose(f);
    return s;
}

static int cmp_lines(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Sorted, newline separated lines of a text (modifies text). */
static int sorted_lines(char *text, char **lines, int max) {
    int n = 0;
    for (char *l = strtok(text, "\n"); l && n < max; l = strtok(NULL, "\n")) lines[n++] = l;
    qsort(lines, (size_t)n, sizeof *lines, cmp_lines);
    return n;
}

static void test_datagen_parses_data_lines(void) {
    char fen[100];
    double r;
    CHECK(datagen_parse_line(STARTPOS_FEN " c9 \"1-0\";", fen, sizeof fen, &r));
    CHECK_STR(fen, STARTPOS_FEN);
    CHECK(r == 1.0);
    CHECK(datagen_parse_line("8/8/8/8/8/8/8/K1k5 w - - 0 1 c9 \"1/2-1/2\";", fen, sizeof fen, &r) && r == 0.5);
    CHECK(datagen_parse_line("8/8/8/8/8/8/8/K1k5 b - - 0 1 c9 \"0-1\";", fen, sizeof fen, &r) && r == 0.0);
    CHECK(!datagen_parse_line("no result here", fen, sizeof fen, &r));
    CHECK(!datagen_parse_line(" c9 \"1-0\";", fen, sizeof fen, &r));          /* empty FEN */
    CHECK(!datagen_parse_line("x c9 \"2-0\";", fen, sizeof fen, &r));         /* not a result */
    char tiny[4];
    CHECK(!datagen_parse_line(STARTPOS_FEN " c9 \"1-0\";", tiny, sizeof tiny, &r)); /* buffer too small */
}

static void test_datagen_game_is_deterministic_and_well_formed(void) {
    DatagenConfig cfg = tiny_datagen(1);
    char path[64];
    snprintf(path, sizeof path, "/tmp/knight-datagen-game-%d.txt", (int)getpid());
    FILE *f = fopen(path, "w");
    long n1 = 0, n2 = 0;
    int r1 = datagen_play_game(&cfg, 3, f, &n1);
    fclose(f);
    char *first = slurp(path);
    f = fopen(path, "w");
    int r2 = datagen_play_game(&cfg, 3, f, &n2);
    fclose(f);
    char *second = slurp(path);
    CHECK(first && second && strcmp(first, second) == 0);
    CHECK(r1 == r2 && n1 == n2);
    CHECK(n1 > 0);

    f = fopen(path, "w");
    DatagenConfig other = cfg;
    other.seed = 99;
    datagen_play_game(&other, 3, f, NULL);
    fclose(f);
    char *third = slurp(path);
    CHECK(third && strcmp(first, third) != 0); /* a different seed gives a different game */
    unlink(path);

    /* Every recorded line is a legal, quiet position with the game's label. */
    char *copy = strdup(first);
    int lines = 0;
    const char *label = r1 > 0 ? "\"1-0\"" : r1 < 0 ? "\"0-1\"" : "\"1/2-1/2\"";
    for (char *l = strtok(copy, "\n"); l; l = strtok(NULL, "\n")) {
        if (l[0] == '#') {
            CHECK(strncmp(l, "#g 3 ", 5) == 0);
            continue;
        }
        char fen[100];
        double res;
        static Position p;
        CHECK(datagen_parse_line(l, fen, sizeof fen, &res));
        CHECK(pos_set_fen(&p, fen));
        CHECK(!in_check(&p));
        CHECK(strstr(l, label) != NULL);
        lines++;
    }
    CHECK(lines == n1);
    free(copy);
    free(first);
    free(second);
    free(third);
}

static void test_datagen_run_is_independent_of_the_worker_count(void) {
    char path1[64], path3[64];
    snprintf(path1, sizeof path1, "/tmp/knight-datagen-a-%d.epd", (int)getpid());
    snprintf(path3, sizeof path3, "/tmp/knight-datagen-b-%d.epd", (int)getpid());
    DatagenConfig one = tiny_datagen(7), three = tiny_datagen(7);
    three.concurrency = 3;
    DatagenStats s1, s3;
    CHECK(datagen_run(&one, path1, &s1));
    CHECK(datagen_run(&three, path3, &s3));
    CHECK(s1.games == 7 && s3.games == 7);
    CHECK(s1.positions == s3.positions && s1.positions > 0);
    CHECK(s1.white_wins == s3.white_wins && s1.draws == s3.draws && s1.black_wins == s3.black_wins);
    char *a = slurp(path1), *b = slurp(path3);
    CHECK(a && b);
    if (a && b) {
        CHECK(strcmp(a, b) == 0); /* games are stitched back together in game order */
        char *la[2000], *lb[2000];
        int na = sorted_lines(a, la, 2000), nb = sorted_lines(b, lb, 2000);
        CHECK(na == nb && na == s1.positions);
        CHECK(strchr(la[0], '#') == NULL); /* no markers leak into the output */
    }
    free(a);
    free(b);
    unlink(path1);
    unlink(path3);
}

static void test_datagen_reports_unwritable_output(void) {
    DatagenConfig cfg = tiny_datagen(2);
    CHECK(!datagen_run(&cfg, "/nonexistent-dir/out.epd", NULL));
}

#endif

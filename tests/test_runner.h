#ifndef KNIGHT_TEST_RUNNER_H
#define KNIGHT_TEST_RUNNER_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "harness.h"
#include "match.h"
#include "pgn.h"

static MatchConfig quick_match(int games) {
    MatchConfig cfg = match_default_config();
    cfg.depth = 2;
    cfg.max_plies = 50;
    cfg.games = games;
    return cfg;
}

static void test_match_workers_agree_with_a_single_process(void) {
    MatchConfig one = quick_match(10), many = quick_match(10);
    many.concurrency = 3;
    FILE *sink = tmpfile();
    CHECK(sink != NULL);
    MatchResult a = run_match(&one, sink);
    MatchResult b = run_match(&many, sink);
    fclose(sink);
    CHECK(a.games == 10 && b.games == 10);
    CHECK(a.wins == b.wins && a.draws == b.draws && a.losses == b.losses); /* depth-limited games are deterministic */
}

static void test_match_workers_handle_odd_game_counts_and_extra_workers(void) {
    MatchConfig cfg = quick_match(5);
    cfg.concurrency = 8; /* more workers than pairs */
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    fclose(sink);
    CHECK(r.games == 5);
    CHECK(r.wins + r.draws + r.losses == 5);
}

static void test_match_pgn_file_holds_every_game_and_replays(void) {
    char path[64];
    snprintf(path, sizeof path, "/tmp/knight-runner-%d.pgn", (int)getpid());
    MatchConfig cfg = quick_match(6);
    cfg.concurrency = 2;
    cfg.pgn_path = path;
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    fclose(sink);
    CHECK(r.games == 6);
    FILE *f = fopen(path, "r");
    CHECK(f != NULL);
    if (!f) return;
    static char text[1 << 18];
    size_t n = fread(text, 1, sizeof text - 1, f);
    text[n] = 0;
    fclose(f);
    unlink(path);
    int games = 0, white_wins = 0, black_wins = 0, draws = 0;
    for (char *g = strstr(text, "[Event "); g; ) {
        char *next = strstr(g + 1, "\n[Event ");
        if (next) *next = 0;
        games++;
        Move moves[PGN_MAX_MOVES];
        int k = pgn_parse_moves(g, moves, PGN_MAX_MOVES);
        CHECK(k > 4); /* at least the opening line */
        if (strstr(g, "[Result \"1-0\"]")) white_wins++;
        else if (strstr(g, "[Result \"0-1\"]")) black_wins++;
        else if (strstr(g, "[Result \"1/2-1/2\"]")) draws++;
        CHECK(strstr(g, "[Termination \"") != NULL);
        CHECK(strstr(g, "[White \"Knight ") != NULL);
        g = next ? next + 1 : NULL;
    }
    CHECK(games == 6);
    CHECK(white_wins + black_wins + draws == 6);
    CHECK(draws == r.draws); /* the file agrees with the tally */
}

static MatchConfig sprt_match(void) {
    MatchConfig cfg = match_default_config(); /* full against classic evaluation: a large, real gap */
    cfg.depth = 4;
    cfg.max_plies = 200;
    cfg.games = 80;
    cfg.use_sprt = true;
    cfg.sprt = (SprtConfig){0.0, 100.0, 0.1, 0.1};
    cfg.sprt_min_games = 6;
    return cfg;
}

static bool log_has(FILE *f, const char *needle) {
    rewind(f);
    char line[256];
    while (fgets(line, sizeof line, f))
        if (strstr(line, needle)) return true;
    return false;
}

static void test_match_sprt_stops_when_the_evidence_is_clear(void) {
    MatchConfig cfg = sprt_match();
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    CHECK(r.verdict == SPRT_ACCEPT_H1);
    CHECK(r.games >= 6 && r.games < 80);
    CHECK(r.llr >= 2.19);
    CHECK(log_has(sink, "SPRT: H1 accepted"));
    fclose(sink);

    /* The same comparison from the other side rejects the hypothesis that the
     * weaker evaluation is better. */
    MatchConfig rev = sprt_match();
    rev.a = EVAL_CLASSIC;
    rev.b = EVAL_FULL;
    rev.sprt = (SprtConfig){-50.0, 50.0, 0.1, 0.1};
    sink = tmpfile();
    MatchResult q = run_match(&rev, sink);
    CHECK(q.verdict == SPRT_ACCEPT_H0);
    CHECK(q.games < 80);
    CHECK(log_has(sink, "SPRT: H0 accepted"));
    fclose(sink);
}

static void test_match_sprt_through_workers_reaches_the_same_verdict(void) {
    MatchConfig cfg = sprt_match();
    cfg.concurrency = 3;
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    fclose(sink);
    CHECK(r.verdict == SPRT_ACCEPT_H1);
    CHECK(r.games >= 6 && r.games < 80);
}

static void test_match_sprt_waits_for_the_minimum_number_of_games(void) {
    MatchConfig cfg = sprt_match();
    cfg.sprt_min_games = 30;
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    fclose(sink);
    CHECK(r.games >= 30);
    CHECK(r.verdict != SPRT_CONTINUE || r.games == 80);
}

static void test_match_without_sprt_plays_every_game(void) {
    MatchConfig cfg = quick_match(4);
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    fclose(sink);
    CHECK(r.games == 4 && r.verdict == SPRT_CONTINUE);
}

#endif

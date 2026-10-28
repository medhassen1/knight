#ifndef KNIGHT_TEST_DUEL_H
#define KNIGHT_TEST_DUEL_H

#include <stdio.h>
#include <unistd.h>

#include "harness.h"
#include "match.h"

/* The engine under test is the freshly built ./knight; these tests need it. */
static bool have_knight_binary(void) { return access("./knight", X_OK) == 0 && access("tests/mock_engine.sh", R_OK) == 0; }

static MatchConfig duel_cfg(const char *a, const char *b, int games) {
    MatchConfig cfg = match_default_config();
    cfg.engine_a = a;
    cfg.engine_b = b;
    cfg.games = games;
    cfg.depth = 2;
    cfg.max_plies = 40;
    return cfg;
}

static bool log_contains(FILE *f, const char *needle) {
    rewind(f);
    char line[400];
    while (fgets(line, sizeof line, f))
        if (strstr(line, needle)) return true;
    return false;
}

static void test_duel_preflight_finds_names_and_reports_failures(void) {
    if (!have_knight_binary()) return;
    MatchConfig cfg = duel_cfg("./knight", "./knight", 2);
    char na[64], nb[64], err[200] = "";
    CHECK(duel_preflight(&cfg, na, nb, sizeof na, err, sizeof err));
    CHECK_STR(na, "Knight 0.1.0");
    CHECK_STR(nb, "Knight 0.1.0");

    MatchConfig bad = duel_cfg("./knight", "/nonexistent/engine", 2);
    CHECK(!duel_preflight(&bad, na, nb, sizeof na, err, sizeof err));
    CHECK(strstr(err, "exited") != NULL || strstr(err, "cannot") != NULL);

    MatchConfig quits = duel_cfg("/bin/true", "./knight", 2);
    CHECK(!duel_preflight(&quits, na, nb, sizeof na, err, sizeof err));

    MatchConfig badopt = duel_cfg("./knight", "./knight", 2);
    badopt.options_a[0] = "NoEqualsSign";
    badopt.n_options_a = 1;
    CHECK(!duel_preflight(&badopt, na, nb, sizeof na, err, sizeof err));
    CHECK(strstr(err, "Name=Value") != NULL);
}

static void test_duel_plays_two_real_engines(void) {
    if (!have_knight_binary()) return;
    MatchConfig cfg = duel_cfg("./knight", "./knight", 4);
    cfg.options_b[0] = "Hash=8";
    cfg.n_options_b = 1;
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    CHECK(r.games == 4);
    CHECK(r.wins + r.draws + r.losses == 4);
    CHECK(log_contains(sink, "match: Knight 0.1.0 vs Knight 0.1.0"));
    CHECK(!log_contains(sink, "engine failure") && !log_contains(sink, "illegal move"));
    fclose(sink);
}

static void test_duel_matches_the_built_in_players(void) {
    if (!have_knight_binary()) return;
    /* The same deterministic search played in-process and through UCI pipes gives the same results. */
    MatchConfig inproc = match_default_config();
    inproc.a = inproc.b = EVAL_FULL;
    inproc.games = 6;
    inproc.depth = 2;
    inproc.max_plies = 40;
    MatchConfig piped = duel_cfg("./knight", "./knight", 6);
    FILE *sink = tmpfile();
    MatchResult a = run_match(&inproc, sink);
    MatchResult b = run_match(&piped, sink);
    fclose(sink);
    CHECK(a.wins == b.wins && a.draws == b.draws && a.losses == b.losses);
}

static void test_duel_through_workers_and_pgn(void) {
    if (!have_knight_binary()) return;
    char path[64];
    snprintf(path, sizeof path, "/tmp/knight-duel-%d.pgn", (int)getpid());
    MatchConfig cfg = duel_cfg("./knight", "./knight", 6);
    cfg.concurrency = 3;
    cfg.pgn_path = path;
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    fclose(sink);
    CHECK(r.games == 6);
    FILE *f = fopen(path, "r");
    CHECK(f != NULL);
    if (f) {
        static char text[1 << 16];
        size_t n = fread(text, 1, sizeof text - 1, f);
        text[n] = 0;
        fclose(f);
        CHECK(strstr(text, "[White \"Knight 0.1.0 (A)\"]") != NULL || strstr(text, "[White \"Knight 0.1.0 (B)\"]") != NULL);
        int events = 0;
        for (const char *p = text; (p = strstr(p, "[Event ")) != NULL; p++) events++;
        CHECK(events == 6);
    }
    unlink(path);
}

static MatchResult mock_match(const char *mode, const char *delay, long movetime, long tc_base_ms, FILE *sink) {
    static char a_cmd[128];
    snprintf(a_cmd, sizeof a_cmd, "sh tests/mock_engine.sh %s %s", mode, delay);
    MatchConfig cfg = duel_cfg(a_cmd, "./knight", 2);
    cfg.depth = movetime || tc_base_ms ? 0 : 2;
    cfg.movetime = movetime;
    cfg.tc_base_ms = tc_base_ms;
    cfg.timeout_slack_ms = 300; /* a silent engine is declared failed after movetime + 300 ms */
    return run_match(&cfg, sink);
}

static void test_duel_referee_punishes_illegal_moves(void) {
    if (!have_knight_binary()) return;
    FILE *sink = tmpfile();
    MatchResult r = mock_match("illegal", "0", 0, 0, sink);
    CHECK(r.games == 2 && r.losses == 2 && r.wins == 0);
    CHECK(log_contains(sink, "illegal move"));
    fclose(sink);
}

static void test_duel_referee_handles_crashing_engines(void) {
    if (!have_knight_binary()) return;
    FILE *sink = tmpfile();
    MatchResult r = mock_match("crash", "0", 0, 0, sink);
    CHECK(r.games == 2 && r.losses == 2); /* the second game restarts the crashed engine and it crashes again */
    CHECK(log_contains(sink, "engine failure"));
    fclose(sink);
}

static void test_duel_referee_forfeits_a_player_who_overruns_the_clock(void) {
    if (!have_knight_binary()) return;
    FILE *sink = tmpfile();
    MatchResult r = mock_match("slow", "0.6", 0, 300, sink); /* 0.3 s on the clock, 0.6 s to answer */
    CHECK(r.games == 2 && r.losses == 2);
    CHECK(log_contains(sink, "time forfeit"));
    fclose(sink);
}

static void test_duel_real_engines_never_flag_on_a_short_clock(void) {
    if (!have_knight_binary()) return;
    MatchConfig cfg = duel_cfg("./knight", "./knight", 2);
    cfg.depth = 0;
    cfg.tc_base_ms = 1200;
    cfg.tc_inc_ms = 20;
    cfg.max_plies = 40;
    FILE *sink = tmpfile();
    MatchResult r = run_match(&cfg, sink);
    CHECK(r.games == 2);
    CHECK(!log_contains(sink, "time forfeit"));
    CHECK(!log_contains(sink, "engine failure"));
    fclose(sink);
}

static void test_duel_silent_engine_times_out(void) {
    if (!have_knight_binary()) return;
    FILE *sink = tmpfile();
    MatchResult r = mock_match("silent", "0", 50, 0, sink); /* the referee waits movetime + 300 ms here */
    CHECK(r.games == 2 && r.losses == 2);
    CHECK(log_contains(sink, "engine failure"));
    fclose(sink);
}

#endif

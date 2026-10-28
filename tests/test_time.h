#ifndef KNIGHT_TEST_TIME_H
#define KNIGHT_TEST_TIME_H

#include "harness.h"
#include "movegen.h"
#include "position.h"
#include "search.h"
#include "timeman.h"
#include "util.h"

static TimeRequest req(long movetime, long time_left, long inc, int mtg, long overhead) {
    TimeRequest r = {movetime, time_left, inc, mtg, overhead};
    return r;
}

static void test_time_no_clock_means_no_limit(void) {
    TimeRequest r = req(0, 0, 0, 0, 30);
    TimeBudget b = timeman_allocate(&r);
    CHECK(b.soft_ms == 0 && b.hard_ms == 0);
    TimeFeedback fb = {0, 0, 20};
    CHECK(!timeman_should_stop(&b, &fb, 100000));
    CHECK(timeman_scaled_soft(&b, &fb) == 0);
}

static void test_time_movetime_is_fixed_and_leaves_overhead(void) {
    TimeRequest r = req(500, 0, 0, 0, 30);
    TimeBudget b = timeman_allocate(&r);
    CHECK(b.fixed && b.soft_ms == 470 && b.hard_ms == 470);
    r = req(10, 0, 0, 0, 30);
    b = timeman_allocate(&r);
    CHECK(b.hard_ms == 1); /* never zero, which would mean unlimited */
    TimeFeedback fb = {9, 0, 20};
    CHECK(timeman_scaled_soft(&b, &fb) == b.soft_ms); /* fixed time is never stretched */
}

static void test_time_hard_limit_never_exceeds_the_clock(void) {
    long clocks[] = {1, 5, 20, 50, 100, 300, 1000, 5000, 60000, 600000, 3600000};
    long incs[] = {0, 1, 100, 2000};
    int mtgs[] = {0, 1, 2, 10, 40};
    long overheads[] = {0, 10, 30, 200};
    for (size_t a = 0; a < sizeof clocks / sizeof *clocks; a++)
        for (size_t b = 0; b < sizeof incs / sizeof *incs; b++)
            for (size_t c = 0; c < sizeof mtgs / sizeof *mtgs; c++)
                for (size_t d = 0; d < sizeof overheads / sizeof *overheads; d++) {
                    TimeRequest r = req(0, clocks[a], incs[b], mtgs[c], overheads[d]);
                    TimeBudget tb = timeman_allocate(&r);
                    CHECK(tb.hard_ms >= 1);
                    CHECK(tb.soft_ms >= 1 && tb.soft_ms <= tb.hard_ms);
                    /* Using the whole hard limit must leave the overhead on the clock
                     * whenever the clock is big enough to have one. */
                    if (clocks[a] > overheads[d] + 1) CHECK(tb.hard_ms <= clocks[a] - overheads[d]);
                    else CHECK(tb.hard_ms <= 1);
                }
}

static void test_time_budget_grows_with_clock_and_increment(void) {
    TimeRequest small = req(0, 10000, 0, 0, 30), big = req(0, 100000, 0, 0, 30), inc = req(0, 10000, 2000, 0, 30);
    CHECK(timeman_allocate(&small).soft_ms < timeman_allocate(&big).soft_ms);
    CHECK(timeman_allocate(&small).soft_ms < timeman_allocate(&inc).soft_ms);
    TimeRequest few = req(0, 10000, 0, 2, 30), many = req(0, 10000, 0, 40, 30);
    CHECK(timeman_allocate(&few).soft_ms > timeman_allocate(&many).soft_ms);
}

static void test_time_panic_mode_thinks_quickly(void) {
    TimeRequest low = req(0, 400, 0, 0, 30), ok = req(0, 60000, 0, 0, 30);
    TimeBudget p = timeman_allocate(&low), n = timeman_allocate(&ok);
    CHECK(p.panic && !n.panic);
    CHECK(p.hard_ms <= low.time_left / 4);
    TimeRequest last = req(0, 400, 0, 1, 30);
    CHECK(!timeman_allocate(&last).panic); /* the last move of a control may use what it has */
}

static void test_time_soft_limit_responds_to_feedback(void) {
    timeman_set_feedback(TM_FEEDBACK_FULL);
    TimeRequest r = req(0, 60000, 0, 0, 30);
    TimeBudget b = timeman_allocate(&r);
    TimeFeedback changing = {0, 0, 30}, steady = {6, 0, 30}, locked = {10, 0, 30}, dropping = {1, 50, 30};
    long base = b.soft_ms;
    CHECK(timeman_scaled_soft(&b, &changing) > base);
    CHECK(timeman_scaled_soft(&b, &steady) < base);
    CHECK(timeman_scaled_soft(&b, &locked) < timeman_scaled_soft(&b, &steady));
    CHECK(timeman_scaled_soft(&b, &dropping) > base);
    TimeFeedback huge = {0, 10000, 30};
    CHECK(timeman_scaled_soft(&b, &huge) <= b.hard_ms);
    timeman_set_feedback(TM_FEEDBACK_OFF);
}

static void test_time_stop_rules(void) {
    timeman_set_feedback(TM_FEEDBACK_FULL);
    TimeRequest r = req(0, 60000, 0, 0, 30);
    TimeBudget b = timeman_allocate(&r);
    TimeFeedback fb = {1, 0, 30};
    CHECK(!timeman_should_stop(&b, &fb, 0));
    CHECK(timeman_should_stop(&b, &fb, b.soft_ms));
    TimeFeedback forced = {0, 0, 1};
    CHECK(timeman_should_stop(&b, &forced, 0)); /* one legal move: no thinking needed */
    TimeFeedback easy = {6, 0, 30};
    long soft_easy = timeman_scaled_soft(&b, &easy);
    CHECK(timeman_should_stop(&b, &easy, soft_easy * 35 / 100));
    TimeFeedback dropping = {6, 40, 30};
    CHECK(!timeman_should_stop(&b, &dropping, soft_easy * 35 / 100));
    timeman_set_feedback(TM_FEEDBACK_OFF);
}

static void test_time_feedback_modes(void) {
    TimeRequest r = req(0, 60000, 0, 0, 30);
    TimeBudget b = timeman_allocate(&r);
    TimeFeedback steady = {8, 0, 30}, changing = {0, 0, 30}, dropping = {2, 50, 30};
    CHECK(timeman_feedback() == TM_FEEDBACK_OFF); /* the default */
    CHECK(timeman_scaled_soft(&b, &steady) == b.soft_ms);
    CHECK(timeman_scaled_soft(&b, &changing) == b.soft_ms);

    timeman_set_feedback(TM_FEEDBACK_FULL);
    CHECK(timeman_scaled_soft(&b, &steady) < b.soft_ms);
    CHECK(timeman_scaled_soft(&b, &changing) > b.soft_ms);
    CHECK(timeman_should_stop(&b, &steady, timeman_scaled_soft(&b, &steady) * 35 / 100)); /* the easy-move stop */

    timeman_set_feedback(TM_FEEDBACK_STRETCH);
    CHECK(timeman_scaled_soft(&b, &steady) == b.soft_ms);      /* never shorter */
    CHECK(timeman_scaled_soft(&b, &changing) > b.soft_ms);     /* but still longer when unsettled */
    CHECK(timeman_scaled_soft(&b, &dropping) > b.soft_ms);
    CHECK(!timeman_should_stop(&b, &steady, b.soft_ms * 35 / 100)); /* no easy-move stop */

    timeman_set_feedback(TM_FEEDBACK_OFF);
    CHECK(timeman_scaled_soft(&b, &steady) == b.soft_ms);
    CHECK(timeman_scaled_soft(&b, &changing) == b.soft_ms);
    CHECK(timeman_scaled_soft(&b, &dropping) == b.soft_ms);
    CHECK(!timeman_should_stop(&b, &steady, b.soft_ms * 35 / 100));
    CHECK(timeman_should_stop(&b, &steady, b.soft_ms * 55 / 100 + 1)); /* the 55% rule still applies */
    TimeFeedback forced = {0, 0, 1};
    CHECK(timeman_should_stop(&b, &forced, 0)); /* a forced move is still instant */
    timeman_set_feedback(TM_FEEDBACK_OFF);
}

/* A simulated game where every move uses the whole hard limit, the worst case
 * the time manager allows. The clock must never reach zero. */
static void test_time_simulated_clock_never_flags(void) {
    struct { long clock, inc; int mtg_period; } controls[] = {
        {60000, 0, 0}, {10000, 100, 0}, {1000, 0, 0}, {300, 0, 0}, {120, 10, 0},
        {5000, 0, 40}, {2000, 500, 20}, {90000, 2000, 0},
    };
    long overhead = 30;
    for (size_t c = 0; c < sizeof controls / sizeof *controls; c++) {
        long clock = controls[c].clock;
        int to_go = controls[c].mtg_period;
        for (int move = 0; move < 120; move++) {
            TimeRequest r = req(0, clock, controls[c].inc, to_go, overhead);
            TimeBudget b = timeman_allocate(&r);
            long used = b.hard_ms + overhead; /* the search overran to its limit and the GUI added its delay */
            if (used >= clock) used = clock - 1;
            CHECK(b.hard_ms + overhead <= clock || clock <= overhead + 1);
            clock -= used;
            CHECK(clock > 0);
            clock += controls[c].inc;
            if (to_go) {
                to_go--;
                if (to_go == 0) {
                    to_go = controls[c].mtg_period;
                    clock += controls[c].clock;
                }
            }
        }
    }
}

/* The same idea with the real search on the real clock: a short game under a
 * tight budget must finish every move before the flag falls. */
static void test_time_real_search_respects_its_clock(void) {
    static Position p;
    pos_startpos(&p);
    long clock[2] = {600, 600};
    long inc = 0, overhead = 20;
    for (int ply = 0; ply < 24; ply++) {
        Move legal[MAX_MOVES];
        if (gen_legal(&p, legal) == 0) break;
        Limits lim;
        memset(&lim, 0, sizeof lim);
        lim.time_left = clock[p.side];
        lim.inc = inc;
        lim.overhead = overhead;
        long t0 = now_ms();
        SearchResult r = search_run(&p, &lim, false);
        long spent = now_ms() - t0;
        clock[p.side] -= spent;
        CHECK(clock[p.side] > 0);
        CHECK(r.best != MOVE_NONE && make_move(&p, r.best));
    }
    CHECK(clock[0] > 0 && clock[1] > 0);
}

static void test_time_forced_move_is_instant(void) {
    static Position p;
    CHECK(pos_set_fen(&p, "k7/8/8/8/8/8/1q6/K7 w - - 0 1")); /* only Kxb2 is legal */
    Move legal[MAX_MOVES];
    CHECK(gen_legal(&p, legal) == 1);
    Limits lim;
    memset(&lim, 0, sizeof lim);
    lim.time_left = 10000;
    lim.overhead = 20;
    long t0 = now_ms();
    SearchResult r = search_run(&p, &lim, false);
    CHECK(now_ms() - t0 < 100);
    CHECK(r.best == legal[0]);
}

static long ponder_started;
static int ponder_hits;
static void ponder_hook(void) {
    if (now_ms() - ponder_started >= 80 && ponder_hits++ == 0) search_ponderhit();
}

/* A search started with "ponder" keeps going until the opponent moves, then
 * behaves like a normal timed search whose clock starts at the hit. */
static void test_ponderhit_turns_a_ponder_search_into_a_timed_one(void) {
    static Position p;
    pos_startpos(&p);
    Limits lim;
    memset(&lim, 0, sizeof lim);
    lim.ponder = true;
    lim.depth = 3; /* finishes at once, but must wait for the ponderhit */
    lim.time_left = 400;
    lim.overhead = 20;
    ponder_hits = 0;
    ponder_started = now_ms();
    void (*saved)(void) = search_poll_hook;
    search_poll_hook = ponder_hook;
    SearchResult r = search_run(&p, &lim, false);
    search_poll_hook = saved;
    long total = now_ms() - ponder_started;
    CHECK(ponder_hits >= 1);
    CHECK(total >= 80);   /* waited for the hit instead of answering early */
    CHECK(total < 400);
    CHECK(r.best != MOVE_NONE);
    CHECK(r.ponder != MOVE_NONE);
}

static void stop_hook(void) {
    if (now_ms() - ponder_started >= 30) search_stop();
}

static void test_ponder_search_can_be_stopped(void) {
    static Position p;
    pos_startpos(&p);
    Limits lim;
    memset(&lim, 0, sizeof lim);
    lim.ponder = true;
    lim.depth = 3; /* ends at once, then waits until the stop arrives */
    ponder_started = now_ms();
    void (*saved)(void) = search_poll_hook;
    search_poll_hook = stop_hook;
    SearchResult r = search_run(&p, &lim, false);
    search_poll_hook = saved;
    long total = now_ms() - ponder_started;
    CHECK(total >= 30 && total < 1000);
    CHECK(r.best != MOVE_NONE);
}

#endif

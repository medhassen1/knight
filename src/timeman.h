#ifndef KNIGHT_TIMEMAN_H
#define KNIGHT_TIMEMAN_H

#include <stdbool.h>

/* Default safety margin per move for GUI and pipe latency, in milliseconds. */
#define DEFAULT_MOVE_OVERHEAD 30

/* How long a search may think.
 *   soft_ms: the target. No new iteration is started once it is mostly used.
 *   hard_ms: an absolute ceiling; the search aborts at once when it is reached.
 * Both are 0 when there is no time limit (depth, nodes or infinite searches). */
typedef struct {
    long soft_ms;
    long hard_ms;
    bool fixed;  /* movetime: the soft limit is the hard limit, no stretching */
    bool panic;  /* the clock is nearly gone; think as little as possible */
} TimeBudget;

/* The inputs the clock rules need, taken from "go". */
typedef struct {
    long movetime;    /* fixed time for this move, 0 = none */
    long time_left;   /* remaining clock of the side to move, 0 = no clock */
    long inc;         /* increment gained after each move */
    int moves_to_go;  /* moves until the next time control, 0 = sudden death */
    long overhead;    /* safety margin per move */
} TimeRequest;

/* Decide how long to think. The hard limit never exceeds time_left minus the
 * overhead, so a search that runs to its hard limit cannot lose on time. */
TimeBudget timeman_allocate(const TimeRequest *req);

/* Facts about the iterations finished so far that stretch or shrink the soft
 * limit. */
typedef struct {
    int stable;        /* consecutive iterations that kept the same best move */
    int score_drop;    /* centipawns the score fell since the previous iteration (<= 0 = no drop) */
    int legal_moves;   /* number of legal moves at the root */
} TimeFeedback;

/* Switch the search-state feedback off to measure what it is worth: with it off
 * the soft limit is never scaled and the "easy move" stop is disabled; the forced
 * move shortcut and the 55% rule stay. On by default. */
void timeman_set_feedback(bool on);
bool timeman_feedback(void);

/* The soft limit scaled for the current search state, never above the hard limit. */
long timeman_scaled_soft(const TimeBudget *b, const TimeFeedback *f);

/* True when a new iteration should not be started: either the scaled soft
 * limit is mostly used, or the move is so obvious that more time is wasted. */
bool timeman_should_stop(const TimeBudget *b, const TimeFeedback *f, long elapsed_ms);

#endif

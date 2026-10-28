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

/* How the search state may change the thinking time:
 *   OFF     never: the soft limit is used as computed;
 *   STRETCH think longer when the best move keeps changing or the score drops,
 *           never shorter;
 *   FULL    also think less when the best move is stable, and stop early on an
 *           "easy" move.
 * The forced-move shortcut and the 55% rule apply in every mode. STRETCH is the
 * default: in 800-game matches under a 2+0.02 s clock it scored +14 Elo against
 * OFF (95% interval -4 to +32) while FULL scored -18 against OFF and -27 against
 * STRETCH, so shrinking the time of a move that looks settled does not pay. */
typedef enum { TM_FEEDBACK_OFF, TM_FEEDBACK_STRETCH, TM_FEEDBACK_FULL } TimeFeedbackMode;

void timeman_set_feedback(TimeFeedbackMode mode);
TimeFeedbackMode timeman_feedback(void);

/* The soft limit scaled for the current search state, never above the hard limit. */
long timeman_scaled_soft(const TimeBudget *b, const TimeFeedback *f);

/* True when a new iteration should not be started: either the scaled soft
 * limit is mostly used, or the move is so obvious that more time is wasted. */
bool timeman_should_stop(const TimeBudget *b, const TimeFeedback *f, long elapsed_ms);

#endif

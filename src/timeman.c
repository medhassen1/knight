#include "timeman.h"

#define DEFAULT_MOVES_TO_GO 28
#define MAX_MOVES_TO_GO 50

static TimeFeedbackMode feedback_mode = TM_FEEDBACK_STRETCH;

void timeman_set_feedback(TimeFeedbackMode mode) { feedback_mode = mode; }
TimeFeedbackMode timeman_feedback(void) { return feedback_mode; }

static long clampl(long v, long lo, long hi) { return v < lo ? lo : (v > hi ? hi : v); }

TimeBudget timeman_allocate(const TimeRequest *req) {
    TimeBudget b = {0, 0, false, false};
    long overhead = req->overhead < 0 ? 0 : req->overhead;

    if (req->movetime > 0) {
        long t = req->movetime - overhead;
        b.soft_ms = b.hard_ms = t < 1 ? 1 : t;
        b.fixed = true;
        return b;
    }
    if (req->time_left <= 0) return b; /* no clock: depth, nodes or infinite */

    /* Never plan to use the whole clock: keep the overhead for the move we are
     * about to make and a little for the GUI. */
    long usable = req->time_left - overhead;
    if (usable < 1) usable = 1;
    long mtg = req->moves_to_go > 0 ? clampl(req->moves_to_go, 1, MAX_MOVES_TO_GO) : DEFAULT_MOVES_TO_GO;

    long soft = usable / mtg + req->inc * 3 / 4;
    long hard;
    if (mtg == 1) {
        /* Last move before the next control: everything usable is available,
         * but leave a quarter of the overhead as margin. */
        hard = usable - overhead / 4;
        soft = usable / 2;
    } else {
        hard = soft * 5;
        if (hard > usable * 2 / 5) hard = usable * 2 / 5;
    }
    if (soft > usable / 2) soft = usable / 2;
    if (hard > usable - 1) hard = usable - 1;

    /* Panic: less than a few moves' worth of time. Play fast and keep the
     * increment as the only thing we can rely on. */
    if (req->time_left < 20 * overhead + 500 && mtg > 1) {
        b.panic = true;
        if (soft > usable / 10) soft = usable / 10;
        if (hard > usable / 4) hard = usable / 4;
    }
    if (soft < 1) soft = 1;
    if (hard < soft) hard = soft;
    b.soft_ms = soft;
    b.hard_ms = hard;
    return b;
}

long timeman_scaled_soft(const TimeBudget *b, const TimeFeedback *f) {
    if (b->hard_ms == 0) return 0;
    if (b->fixed || feedback_mode == TM_FEEDBACK_OFF) return b->soft_ms;
    long soft = b->soft_ms;
    /* Percent factor: shrink when the best move has been stable, stretch when
     * the score is falling or the best move keeps changing. */
    int pct = 100;
    if (f->stable == 0) pct += 30;
    else if (feedback_mode == TM_FEEDBACK_FULL) {
        if (f->stable >= 8) pct -= 45;
        else if (f->stable >= 5) pct -= 35;
        else if (f->stable >= 3) pct -= 20;
    }
    if (f->score_drop > 0) pct += f->score_drop > 60 ? 60 : f->score_drop;
    soft = soft * pct / 100;
    return soft > b->hard_ms ? b->hard_ms : (soft < 1 ? 1 : soft);
}

bool timeman_should_stop(const TimeBudget *b, const TimeFeedback *f, long elapsed_ms) {
    if (b->hard_ms == 0) return false;
    if (f->legal_moves == 1) return true;             /* a forced move needs no thought */
    if (b->fixed) return elapsed_ms * 2 > b->soft_ms; /* the next iteration would not finish */
    long soft = timeman_scaled_soft(b, f);
    /* An iteration costs about twice the last one, so starting a new one with
     * more than ~55% of the soft limit spent would likely be cut off. */
    if (elapsed_ms * 100 >= soft * 55) return true;
    /* Easy move: the same move for many iterations and a steady score. */
    if (feedback_mode == TM_FEEDBACK_FULL && f->stable >= 5 && f->score_drop <= 0 && elapsed_ms * 100 >= soft * 30) return true;
    return false;
}

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "eval.h"
#include "movegen.h"
#include "notation.h"
#include "search.h"
#include "see.h"
#include "timeman.h"
#include "tt.h"
#include "util.h"

void (*search_poll_hook)(void) = NULL;

typedef struct {
    uint64_t nodes;
    long start;
    long hard_limit; /* ms, 0 = none */
    TimeBudget budget;
    TimeRequest request;     /* kept so a ponderhit can compute the budget later */
    volatile bool pondering; /* thinking on the opponent's time: no limits apply */
    uint64_t max_nodes;
    bool stopped;
    bool can_stop;
    int root_depth;      /* depth of the iteration being searched */
    int root_ply;        /* position ply at the root, to tell game history from search */
    int seldepth;        /* deepest ply reached by the current iteration, including quiescence */
    Move root_filter[MAX_MOVES]; /* moves the root may play when n_root_filter > 0 */
    int n_root_filter;
    Move killers[MAX_PLY][2];
    Move pv[MAX_PLY][MAX_PLY];
    int pv_len[MAX_PLY];
    Move move_at[MAX_PLY];           /* move made to reach each ply, for counter moves */
    int eval_at[MAX_PLY];            /* static evaluation at each ply, for the "improving" test */
    int16_t history[2][64][64];      /* quiet move success by side, from and to */
    Move counter[64][64];            /* reply that refuted the previous move, by its from and to */
} SearchState;

static SearchState S;
static volatile bool stop_requested;
static unsigned features = SF_DEFAULT;

static const char *feature_names[SF_COUNT] = {"pvs", "nmp", "lmr", "asp", "hist", "see", "fut", "rfp", "razor", "delta", "iir", "ext"};

void search_set_features(unsigned enabled) { features = enabled & SF_ALL; }
unsigned search_features(void) { return features; }

const char *search_feature_name(int index) { return index >= 0 && index < SF_COUNT ? feature_names[index] : "?"; }

bool search_parse_features(const char *list, unsigned *mask) {
    unsigned result = (list[0] == '-') ? SF_ALL : 0;
    char buf[128];
    if (strlen(list) >= sizeof buf) return false;
    strcpy(buf, list);
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        bool remove = tok[0] == '-';
        const char *name = remove ? tok + 1 : tok;
        unsigned bits = 0;
        if (strcmp(name, "all") == 0) bits = SF_ALL;
        else if (strcmp(name, "none") == 0) bits = 0;
        else {
            int i;
            for (i = 0; i < SF_COUNT; i++)
                if (strcmp(name, feature_names[i]) == 0) break;
            if (i == SF_COUNT) return false;
            bits = 1u << i;
        }
        if (remove) result &= ~bits;
        else result |= bits;
    }
    *mask = result;
    return true;
}

void search_stop(void) { stop_requested = true; }

void search_ponderhit(void) {
    if (!S.pondering) return;
    S.budget = timeman_allocate(&S.request);
    S.start = now_ms(); /* our clock starts now, not when pondering began */
    S.hard_limit = S.budget.hard_ms;
    S.pondering = false;
}

void search_reset(void) {
    memset(S.killers, 0, sizeof S.killers);
    memset(S.history, 0, sizeof S.history);
    memset(S.counter, 0, sizeof S.counter);
}

static void check_stop(void) {
    if (search_poll_hook) search_poll_hook();
    if (!S.can_stop) return;
    if (stop_requested) S.stopped = true;
    if (S.hard_limit && now_ms() - S.start >= S.hard_limit) S.stopped = true;
    if (S.max_nodes && S.nodes >= S.max_nodes) S.stopped = true;
}

static inline int score_to_tt(int score, int ply) {
    if (score >= MATE_BOUND) return score + ply;
    if (score <= -MATE_BOUND) return score - ply;
    return score;
}

static inline int score_from_tt(int score, int ply) {
    if (score >= MATE_BOUND) return score - ply;
    if (score <= -MATE_BOUND) return score + ply;
    return score;
}

/* Repetition inside the search: a position that already occurred below the
 * root counts as a draw at once, but one that only occurred in the game
 * before the root needs to have happened twice. */
static bool search_repetition(const Position *p) {
    int limit = p->ply - p->halfmove;
    if (limit < 0) limit = 0;
    int seen = 0;
    for (int i = p->ply - 2; i >= limit; i -= 2) {
        if (p->hist[i].hash != p->hash) continue;
        if (i >= S.root_ply || ++seen >= 2) return true;
    }
    return false;
}

static inline bool in_list(const Move *list, int n, Move m) {
    for (int i = 0; i < n; i++)
        if (list[i] == m) return true;
    return false;
}

static inline bool is_capture(const Position *p, Move m) {
    int from = MOVE_FROM(m), to = MOVE_TO(m);
    return p->mailbox[to] != NO_PIECE ||
           (PIECE_TYPE(p->mailbox[from]) == PAWN && to == p->ep && FILE_OF(from) != FILE_OF(to));
}

/* True when capture `m` does not lose material in the exchange. Taking a piece
 * worth at least as much as the capturer cannot lose (the worst case is a
 * recapture of an equal value, and the capturer may stop there), so only the
 * remaining captures need the full exchange evaluation. */
static inline bool capture_is_sound(const Position *p, Move m) {
    int from = MOVE_FROM(m), to = MOVE_TO(m);
    if (!MOVE_PROMO(m) && p->mailbox[to] != NO_PIECE &&
        see_value(PIECE_TYPE(p->mailbox[to])) >= see_value(PIECE_TYPE(p->mailbox[from])))
        return true;
    return see_ge(p, m, 0);
}

/* Move ordering bands, best first: hash move, good captures, queen promotions,
 * killers, counter move, quiets by history, then captures that lose material. */
enum {
    SCORE_TT = 2000000,
    SCORE_GOOD_CAPTURE = 1000000,
    SCORE_PROMO = 900000,
    SCORE_KILLER1 = 800000,
    SCORE_KILLER2 = 790000,
    SCORE_COUNTER = 780000,
    SCORE_BAD_CAPTURE = -100000
};

#define HISTORY_LIMIT 16384

/* Marks a ply where no static evaluation was taken (the side to move is in check). */
#define NO_EVAL 32001

/* Late move reduction by depth and by how many moves were already searched. */
static int lmr_table[64][64];
static bool tables_ready;

static void init_tables(void) {
    if (tables_ready) return;
    for (int d = 1; d < 64; d++)
        for (int m = 1; m < 64; m++) lmr_table[d][m] = (int)(0.75 + log((double)d) * log((double)m) / 2.25);
    tables_ready = true;
}

static int score_move(const Position *p, Move m, Move tt_move, int ply) {
    if (m == tt_move) return SCORE_TT;
    int from = MOVE_FROM(m), to = MOVE_TO(m);
    int attacker = PIECE_TYPE(p->mailbox[from]);
    if (is_capture(p, m)) {
        int victim = p->mailbox[to] == NO_PIECE ? PAWN : PIECE_TYPE(p->mailbox[to]);
        int mvv = piece_value(victim) * 10 - attacker;
        if ((features & SF_SEE) && !capture_is_sound(p, m)) return SCORE_BAD_CAPTURE + mvv;
        return SCORE_GOOD_CAPTURE + mvv;
    }
    if (MOVE_PROMO(m) == QUEEN) return SCORE_PROMO;
    if (m == S.killers[ply][0]) return SCORE_KILLER1;
    if (m == S.killers[ply][1]) return SCORE_KILLER2;
    if (features & SF_HIST) {
        Move prev = ply > 0 ? S.move_at[ply - 1] : MOVE_NONE;
        if (prev != MOVE_NONE && m == S.counter[MOVE_FROM(prev)][MOVE_TO(prev)]) return SCORE_COUNTER;
        return S.history[p->side][from][to];
    }
    return 0;
}

/* Move a history entry towards +-HISTORY_LIMIT by `bonus`; the pull weakens as
 * the entry fills so old results fade instead of saturating. */
static void history_update(int side, Move m, int bonus) {
    int16_t *h = &S.history[side][MOVE_FROM(m)][MOVE_TO(m)];
    int mag = bonus < 0 ? -bonus : bonus;
    *h = (int16_t)(*h + bonus - *h * mag / HISTORY_LIMIT);
}

static void sort_moves(const Position *p, Move *list, int *scores, int n, Move tt_move, int ply) {
    for (int i = 0; i < n; i++) scores[i] = score_move(p, list[i], tt_move, ply);
}

/* Selection sort step: bring the best remaining move to index i. */
static inline void pick_move(Move *list, int *scores, int n, int i) {
    int best = i;
    for (int j = i + 1; j < n; j++)
        if (scores[j] > scores[best]) best = j;
    if (best != i) {
        Move tm = list[i];
        list[i] = list[best];
        list[best] = tm;
        int ts = scores[i];
        scores[i] = scores[best];
        scores[best] = ts;
    }
}

/* True when `side` has any knight, bishop, rook or queen. */
static inline bool has_pieces(const Position *p, int side) {
    return (p->pc[MAKE_PIECE(side, KNIGHT)] | p->pc[MAKE_PIECE(side, BISHOP)] | p->pc[MAKE_PIECE(side, ROOK)] |
            p->pc[MAKE_PIECE(side, QUEEN)]) != 0;
}

static int quiesce(Position *p, int alpha, int beta, int ply) {
    S.nodes++;
    if (ply > S.seldepth) S.seldepth = ply;
    if ((S.nodes & 2047) == 0) check_stop();
    if (S.stopped) return 0;
    if (ply >= MAX_PLY - 1) return evaluate(p);

    int stand = evaluate_lazy(p, alpha, beta);
    if (stand >= beta) return stand;
    if (stand > alpha) alpha = stand;

    Move list[MAX_MOVES];
    int scores[MAX_MOVES];
    int n = gen_moves(p, list, true);
    sort_moves(p, list, scores, n, MOVE_NONE, ply);
    for (int i = 0; i < n; i++) {
        pick_move(list, scores, n, i);
        Move m = list[i];
        if (!MOVE_PROMO(m)) {
            /* Delta pruning: even winning the captured piece cannot lift the score to alpha. */
            if (features & SF_DELTA) {
                int victim = p->mailbox[MOVE_TO(m)] == NO_PIECE ? PAWN : PIECE_TYPE(p->mailbox[MOVE_TO(m)]);
                if (stand + piece_value(victim) + 200 <= alpha) continue;
            }
            /* Skip captures that lose material in the exchange. */
            if ((features & SF_SEE) && !capture_is_sound(p, m)) continue;
        }
        if (!make_move(p, m)) continue;
        int score = -quiesce(p, -beta, -alpha, ply + 1);
        unmake_move(p);
        if (S.stopped) return 0;
        if (score >= beta) return score;
        if (score > alpha) alpha = score;
    }
    return alpha;
}

static int negamax(Position *p, int depth, int alpha, int beta, int ply, bool allow_null) {
    const bool pv_node = beta - alpha > 1;
    S.pv_len[ply] = ply;
    if (ply > S.seldepth) S.seldepth = ply;
    if (ply > 0 && (p->halfmove >= 100 || insufficient_material(p) || search_repetition(p))) return 0;
    if (ply >= MAX_PLY - 1) return evaluate(p);

    bool check = in_check(p);
    if ((features & SF_EXT) && check && ply < 2 * S.root_depth + 4) depth++; /* the cap keeps long check sequences finite */
    if (depth <= 0) return quiesce(p, alpha, beta, ply);

    S.nodes++;
    if ((S.nodes & 2047) == 0) check_stop();
    if (S.stopped) return 0;

    /* Mate distance pruning. */
    if (alpha < -MATE + ply) alpha = -MATE + ply;
    if (beta > MATE - ply - 1) beta = MATE - ply - 1;
    if (alpha >= beta) return alpha;

    Move tt_move = MOVE_NONE;
    const TTEntry *e = tt_probe(p->hash);
    if (e) {
        tt_move = e->move;
        if (ply > 0 && e->depth >= depth && (!pv_node || !(features & SF_PVS))) {
            int s = score_from_tt(e->score, ply);
            if (e->flag == TT_EXACT) return s;
            if (e->flag == TT_LOWER && s >= beta) return s;
            if (e->flag == TT_UPPER && s <= alpha) return s;
        }
    }

    /* Internal iterative reduction: without a hash move the ordering is poor, so search shallower
     * and let the result seed the table for the next iteration. */
    if ((features & SF_IIR) && depth >= 4 && tt_move == MOVE_NONE) depth--;

    /* Static evaluation, used by the pruning rules and the "improving" test. */
    int static_eval = 0;
    bool improving = false;
    S.eval_at[ply] = NO_EVAL;
    if (!check && (features & (SF_RFP | SF_RAZOR | SF_NMP | SF_FUT | SF_LMR))) {
        static_eval = evaluate(p);
        S.eval_at[ply] = static_eval;
        improving = ply >= 2 && static_eval > S.eval_at[ply - 2];
    }
    const bool can_prune = ply > 0 && !pv_node && !check && beta > -MATE_BOUND && beta < MATE_BOUND;

    /* Reverse futility: a position this far above beta will almost surely stay there. */
    if ((features & SF_RFP) && can_prune && depth <= 6) {
        int margin = 80 * depth - (improving ? 60 : 0);
        if (static_eval - margin >= beta) return static_eval - margin;
    }

    /* Razoring: a position this far below alpha is unlikely to recover, so confirm with quiescence. */
    if ((features & SF_RAZOR) && can_prune && depth <= 3 && static_eval + 250 + 120 * (depth - 1) <= alpha) {
        int v = quiesce(p, alpha, beta, ply);
        if (S.stopped) return 0;
        if (v <= alpha) return v;
    }

    /* Null move: if passing still leaves the position above beta, a real move will too.
     * Skipped without non-pawn material, where zugzwang makes passing look better than it is. */
    if ((features & SF_NMP) && allow_null && can_prune && depth >= 3 && static_eval >= beta && has_pieces(p, p->side)) {
        int r = 3 + depth / 4 + (static_eval - beta > 200 ? 1 : 0);
        S.move_at[ply] = MOVE_NONE;
        make_null_move(p);
        int v = -negamax(p, depth - 1 - r, -beta, -beta + 1, ply + 1, false);
        unmake_null_move(p);
        if (S.stopped) return 0;
        if (v >= beta) return v >= MATE_BOUND ? beta : v;
    }

    Move list[MAX_MOVES];
    int scores[MAX_MOVES];
    int n = gen_moves(p, list, false);
    sort_moves(p, list, scores, n, tt_move, ply);

    int orig_alpha = alpha, best = -INF_SCORE, legal = 0;
    const int side = p->side;
    Move best_move = MOVE_NONE;
    Move tried_quiets[MAX_MOVES];
    int n_tried = 0;
    for (int i = 0; i < n; i++) {
        pick_move(list, scores, n, i);
        Move m = list[i];
        if (ply == 0 && S.n_root_filter > 0 && !in_list(S.root_filter, S.n_root_filter, m)) continue;
        bool quiet = !is_capture(p, m) && !MOVE_PROMO(m);
        if (!make_move(p, m)) continue;
        tt_prefetch(p->hash);
        legal++;
        S.move_at[ply] = m;
        /* Futility: near the leaves a quiet move that cannot lift a poor position to alpha is skipped,
         * unless it gives check. The first legal move is always searched so a node never ends empty. */
        if ((features & SF_FUT) && quiet && can_prune && depth <= 3 && legal > 1 && best > -MATE_BOUND &&
            static_eval + 100 + 120 * depth <= alpha && !in_check(p)) {
            unmake_move(p);
            continue;
        }
        int score;
        int reduction = 0;
        if ((features & SF_LMR) && depth >= 3 && legal >= (pv_node ? 5 : 4) && quiet && !check && !in_check(p)) {
            reduction = lmr_table[depth < 63 ? depth : 63][legal < 63 ? legal : 63];
            if (pv_node) reduction--;
            if (scores[i] >= SCORE_COUNTER) reduction--; /* killers and counter moves */
            if (features & SF_HIST) reduction -= S.history[side][MOVE_FROM(m)][MOVE_TO(m)] / 4096;
            if (!improving) reduction++;
            if (reduction > depth - 2) reduction = depth - 2;
            if (reduction < 0) reduction = 0;
        }
        if (legal == 1) {
            score = -negamax(p, depth - 1, -beta, -alpha, ply + 1, true);
        } else if ((features & SF_PVS) || reduction > 0) {
            /* Scout with a zero window; only a surprise needs more work. */
            score = -negamax(p, depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, true);
            if (reduction > 0 && score > alpha) score = -negamax(p, depth - 1, -alpha - 1, -alpha, ply + 1, true);
            if (score > alpha && score < beta) score = -negamax(p, depth - 1, -beta, -alpha, ply + 1, true);
        } else {
            score = -negamax(p, depth - 1, -beta, -alpha, ply + 1, true);
        }
        unmake_move(p);
        if (S.stopped) return 0;
        if (quiet && score <= alpha && n_tried < MAX_MOVES) tried_quiets[n_tried++] = m;
        if (score > best) {
            best = score;
            best_move = m;
            if (score > alpha) {
                alpha = score;
                S.pv[ply][ply] = m;
                for (int j = ply + 1; j < S.pv_len[ply + 1]; j++) S.pv[ply][j] = S.pv[ply + 1][j];
                S.pv_len[ply] = S.pv_len[ply + 1] > ply + 1 ? S.pv_len[ply + 1] : ply + 1;
                if (score >= beta) {
                    if (quiet) {
                        if (S.killers[ply][0] != m) {
                            S.killers[ply][1] = S.killers[ply][0];
                            S.killers[ply][0] = m;
                        }
                        if (features & SF_HIST) {
                            /* Reward the cutoff move and punish the quiets tried before it. */
                            int bonus = 170 * depth - 90;
                            if (bonus > 1600) bonus = 1600;
                            if (bonus < 1) bonus = 1;
                            history_update(side, m, bonus);
                            for (int k = 0; k < n_tried; k++) history_update(side, tried_quiets[k], -bonus);
                            if (ply > 0 && S.move_at[ply - 1] != MOVE_NONE)
                                S.counter[MOVE_FROM(S.move_at[ply - 1])][MOVE_TO(S.move_at[ply - 1])] = m;
                        }
                    }
                    break;
                }
            }
        }
    }

    if (legal == 0) return check ? -MATE + ply : 0;

    int flag = best >= beta ? TT_LOWER : (best > orig_alpha ? TT_EXACT : TT_UPPER);
    tt_store(p->hash, depth, score_to_tt(best, ply), flag, best_move);
    return best;
}

void format_score(int score, char *buf, size_t n) {
    if (score >= MATE_BOUND) snprintf(buf, n, "mate %d", (MATE - score + 1) / 2);
    else if (score <= -MATE_BOUND) snprintf(buf, n, "mate %d", -((MATE + score + 1) / 2));
    else snprintf(buf, n, "cp %d", score);
}

static TimeRequest request_from(const Limits *l) {
    TimeRequest r = {l->movetime, l->time_left, l->inc, l->moves_to_go, l->overhead};
    return r;
}

static void print_info(int depth, int score, long elapsed) {
    char sc[32];
    format_score(score, sc, sizeof sc);
    long ms = elapsed ? elapsed : 1;
    printf("info depth %d seldepth %d score %s nodes %llu nps %llu hashfull %d time %ld pv", depth, S.seldepth, sc,
           (unsigned long long)S.nodes, (unsigned long long)(S.nodes * 1000 / (uint64_t)ms), tt_hashfull(), elapsed);
    for (int i = 0; i < S.pv_len[0]; i++) {
        char mv[8];
        move_to_uci(S.pv[0][i], mv);
        printf(" %s", mv);
    }
    printf("\n");
    fflush(stdout);
}

/* One iteration at the root. With aspiration windows the search starts in a
 * narrow band around the last score and widens it whenever the result falls
 * outside. */
static int search_iteration(Position *p, int depth, int previous) {
    if (!(features & SF_ASP) || depth < 5 || previous >= MATE_BOUND || previous <= -MATE_BOUND)
        return negamax(p, depth, -INF_SCORE, INF_SCORE, 0, false);
    int delta = 25;
    int alpha = previous - delta, beta = previous + delta;
    for (;;) {
        if (alpha < -INF_SCORE) alpha = -INF_SCORE;
        if (beta > INF_SCORE) beta = INF_SCORE;
        int score = negamax(p, depth, alpha, beta, 0, false);
        if (S.stopped) return score;
        if (score <= alpha) {
            beta = (alpha + beta) / 2; /* keep the old beta close so the re-search stays cheap */
            alpha = score - delta;
        } else if (score >= beta) {
            beta = score + delta;
        } else {
            return score;
        }
        delta += delta / 2;
        if (delta > 500) {
            alpha = -INF_SCORE;
            beta = INF_SCORE;
        }
    }
}

SearchResult search_run(Position *p, const Limits *limits, bool info) {
    SearchResult r = {MOVE_NONE, MOVE_NONE, 0, 0, 0, 0};
    stop_requested = false;
    init_tables();
    tt_new_search();
    S.nodes = 0;
    S.stopped = false;
    S.can_stop = false;
    S.start = now_ms();
    S.root_ply = p->ply;
    S.request = request_from(limits);
    S.pondering = limits->ponder;
    S.budget = (TimeBudget){0, 0, false, false};
    if (!limits->infinite && !limits->ponder) S.budget = timeman_allocate(&S.request);
    S.hard_limit = S.budget.hard_ms;
    S.max_nodes = limits->max_nodes;
    S.n_root_filter = limits->n_searchmoves;
    for (int i = 0; i < limits->n_searchmoves; i++) S.root_filter[i] = limits->searchmoves[i];
    memset(S.pv_len, 0, sizeof S.pv_len);
    memset(S.move_at, 0, sizeof S.move_at);

    int max_depth = limits->depth > 0 ? limits->depth : MAX_PLY - 2;
    if (max_depth > MAX_PLY - 2) max_depth = MAX_PLY - 2;

    Move root_legal[MAX_MOVES];
    int n_legal = gen_legal(p, root_legal);
    if (S.n_root_filter > 0) n_legal = S.n_root_filter;
    int stable = 0;
    Move last_best = MOVE_NONE;
    int prev_score = 0;

    for (int d = 1; d <= max_depth; d++) {
        S.can_stop = d > 1;
        S.root_depth = d;
        S.seldepth = 0;
        int score = search_iteration(p, d, r.score);
        if (S.stopped) break;
        prev_score = r.score;
        r.score = score;
        r.depth = d;
        if (S.pv_len[0] > 0) r.best = S.pv[0][0];
        stable = (r.best == last_best) ? stable + 1 : 0;
        last_best = r.best;
        r.nodes = S.nodes;
        r.elapsed_ms = now_ms() - S.start;
        if (info) print_info(d, score, r.elapsed_ms);
        if (S.pondering) continue; /* no limit applies until the opponent moves */
        if (S.budget.hard_ms) {
            TimeFeedback fb = {stable, d >= 4 ? prev_score - score : 0, n_legal};
            if (timeman_should_stop(&S.budget, &fb, now_ms() - S.start)) break;
        }
        if (score >= MATE_BOUND && d > (MATE - score) + 1 && !limits->infinite) break;
        if (limits->mate > 0 && score >= MATE - 2 * limits->mate + 1) break;
    }
    /* A search that finished on its own while pondering must still wait for
     * the opponent's move (ponderhit) or a stop before reporting. */
    while (S.pondering && !stop_requested) {
        if (search_poll_hook) search_poll_hook();
        struct timespec nap = {0, 1000000};
        nanosleep(&nap, NULL);
    }
    r.nodes = S.nodes;
    r.elapsed_ms = now_ms() - S.start;
    if (r.best != MOVE_NONE && S.pv_len[0] >= 2 && S.pv[0][0] == r.best) r.ponder = S.pv[0][1];
    S.pondering = false;
    if (r.best == MOVE_NONE) {
        Move list[MAX_MOVES];
        int n = gen_legal(p, list);
        for (int i = 0; i < n; i++) {
            if (S.n_root_filter == 0 || in_list(S.root_filter, S.n_root_filter, list[i])) {
                r.best = list[i];
                break;
            }
        }
    }
    return r;
}

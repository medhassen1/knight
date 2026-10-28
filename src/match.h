#ifndef KNIGHT_MATCH_H
#define KNIGHT_MATCH_H

#include <stdint.h>
#include <stdio.h>

#include "eval.h"
#include "pgn.h"
#include "sprt.h"

typedef struct {
    EvalMode a, b;      /* the two players are the same search with different evaluations */
    unsigned a_off, b_off; /* evaluation terms each player has switched off */
    unsigned a_feat, b_feat; /* search features (SF_* bits) each player may use */
    EvalWeights a_weights, b_weights; /* per-term evaluation weights of each player */
    int games;          /* total games; each opening is played twice with colours swapped */
    int depth;          /* fixed search depth per move, 0 = use nodes or movetime */
    uint64_t nodes;     /* node limit per move, 0 = none */
    long movetime;      /* milliseconds per move, 0 = none */
    int random_plies;   /* seeded random moves played after each opening line */
    uint64_t seed;      /* different seeds give different games */
    int max_plies;      /* games longer than this are drawn */
    bool print_moves;   /* print every game in SAN (needs concurrency 1) */
    int concurrency;    /* worker processes playing games at once, 1 = in this process */
    bool use_sprt;      /* stop as soon as the SPRT decides */
    SprtConfig sprt;
    int sprt_min_games; /* never stop on the SPRT before this many games (the normal
                           approximation is over-confident on tiny samples) */
    const char *pgn_path; /* append every game here as PGN, NULL = none */

    /* Engine matches: when both commands are set the two players are separate UCI
     * engine processes (any executable that speaks UCI) instead of the built-in
     * players, and depth/nodes/movetime or a clock limit each move. */
    const char *engine_a, *engine_b;      /* command lines, arguments separated by spaces */
    const char *options_a[8], *options_b[8]; /* "Name=Value" UCI options for each engine */
    int n_options_a, n_options_b;
    long tc_base_ms, tc_inc_ms;           /* per-game clock for engine matches, 0 = none */
    long timeout_slack_ms;                /* how long past movetime an engine may stay silent before it is
                                             counted as failed (0 = 3000) */
} MatchConfig;

/* Games longer than this many consecutive plies of a clear lead are adjudicated. */
#define ADJUDICATE_SCORE 900
#define ADJUDICATE_PLIES 6

typedef struct {
    int wins, draws, losses; /* from A's point of view */
    int games;
    double score;            /* (wins + draws / 2) / games */
    double elo, elo_low, elo_high; /* A minus B, with a 95% interval */
    SprtVerdict verdict;     /* SPRT_CONTINUE unless use_sprt reached a decision */
    double llr;              /* log-likelihood ratio at the end (use_sprt only) */
} MatchResult;

typedef enum { GAME_A_WINS, GAME_DRAW, GAME_B_WINS } GameOutcome;

/* The starting position of game number `game` (0-based): an opening line
 * followed by cfg->random_plies seeded random moves. Games 2k and 2k+1 share
 * it so each pair swaps colours on identical positions. */
bool match_start_position(const MatchConfig *cfg, int game, Position *out);

/* Play one game from `start`. A moves first if a_is_white. When `record` is not
 * NULL it receives the moves, players, result and termination for PGN output
 * (the date and round are left for the caller). */
GameOutcome play_match_game(const Position *start, bool a_is_white, const MatchConfig *cfg, char *reason, size_t reason_len, FILE *moves_out, PgnGame *record);

/* Engine matches (see MatchConfig::engine_a). duel_preflight starts both
 * engines once to make sure they work and records their names; it returns false
 * and fills err otherwise. duel_play_game plays one game between the two
 * processes, starting them on first use. duel_shutdown quits any running
 * engines; duel_kill_all is the signal-safe version. */
bool duel_preflight(const MatchConfig *cfg, char *name_a, char *name_b, size_t name_len, char *err, size_t err_len);
GameOutcome duel_play_game(const Position *start, bool a_is_white, const MatchConfig *cfg, char *reason, size_t reason_len, PgnGame *record);
void duel_shutdown(void);
void duel_kill_all(void);

/* Elo difference implied by a score fraction, clamped to +-800. */
double elo_from_score(double score);

/* Fill score and Elo fields from the win/draw/loss counts. */
void match_summarize(MatchResult *r);

/* Play cfg->games games and print a result table to `out`. */
MatchResult run_match(const MatchConfig *cfg, FILE *out);

/* Default configuration used by `knight match`. */
MatchConfig match_default_config(void);

#endif

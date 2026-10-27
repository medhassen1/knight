#ifndef KNIGHT_SEARCH_H
#define KNIGHT_SEARCH_H

#include "position.h"

#define MATE 30000
#define MATE_BOUND (MATE - MAX_PLY)
#define INF_SCORE 32000

/* Search techniques that can be switched off one by one, so a match can
 * measure what each is worth. With every bit clear the search is plain
 * alpha-beta with a transposition table, MVV-LVA ordering and killer moves,
 * and no extensions. */
enum {
    SF_PVS = 1u << 0,   /* principal variation search: zero-window scouts after the first move */
    SF_NMP = 1u << 1,   /* null-move pruning */
    SF_LMR = 1u << 2,   /* late move reductions */
    SF_ASP = 1u << 3,   /* aspiration windows */
    SF_HIST = 1u << 4,  /* history and counter-move ordering of quiet moves */
    SF_SEE = 1u << 5,   /* exchange-based capture ordering and pruning */
    SF_FUT = 1u << 6,   /* futility pruning of quiet moves near the leaves */
    SF_RFP = 1u << 7,   /* reverse futility (static null move) pruning */
    SF_RAZOR = 1u << 8, /* razoring: drop into quiescence when far below alpha */
    SF_DELTA = 1u << 9, /* delta pruning in quiescence */
    SF_IIR = 1u << 10,  /* internal iterative reduction when there is no hash move */
    SF_EXT = 1u << 11   /* extend the search by a ply when the side to move is in check */
};
#define SF_COUNT 12
#define SF_ALL ((1u << SF_COUNT) - 1)
/* What a normal game uses. Razoring and internal iterative reduction are left out:
 * removing either changed the match score by +2 Elo (95% interval about +-16),
 * so neither earned its place. See docs/SEARCH.md. */
#define SF_DEFAULT (SF_ALL & ~(SF_RAZOR | SF_IIR))

/* Choose which techniques the search uses. Defaults to SF_DEFAULT. */
void search_set_features(unsigned enabled);
unsigned search_features(void);

/* Short lowercase name of feature number `index` (0 .. SF_COUNT-1). */
const char *search_feature_name(int index);

/* Parse a comma list such as "pvs,lmr", "all", "none" or "all,-lmr".
 * A list starting with a "-" item means "everything except". Returns false on
 * an unknown name and leaves *mask unchanged. */
bool search_parse_features(const char *list, unsigned *mask);

typedef struct {
    int depth;         /* 0 = no depth limit */
    long movetime;     /* fixed time per move in ms, 0 = none */
    long time_left;    /* remaining clock for the side to move, 0 = unknown */
    long inc;          /* increment per move */
    int moves_to_go;   /* 0 = unknown */
    uint64_t max_nodes; /* 0 = no node limit */
    int mate;          /* stop once a mate in this many moves is found, 0 = off */
    Move searchmoves[MAX_MOVES]; /* restrict the root to these moves when n_searchmoves > 0 */
    int n_searchmoves;
    bool infinite;
    bool ponder;       /* search on the opponent's time: no limits until search_ponderhit */
    long overhead;     /* safety margin per move in ms (UCI "Move Overhead") */
} Limits;

typedef struct {
    Move best;
    Move ponder;       /* the expected reply (second move of the principal variation), or MOVE_NONE */
    int score;
    int depth;
    uint64_t nodes;
    long elapsed_ms;
} SearchResult;

/* Optional callback invoked every few thousand nodes so the caller can read
 * input and call search_stop(). */
extern void (*search_poll_hook)(void);

/* Ask a running search to stop as soon as possible. */
void search_stop(void);

/* The opponent played the expected move: a pondering search becomes a normal
 * timed search whose clock starts now. Has no effect on other searches. */
void search_ponderhit(void);

/* Forget killer moves and other per-game search state. */
void search_reset(void);

/* Iterative deepening search. Prints UCI "info" lines when print_info is set.
 * The position is restored before returning. */
SearchResult search_run(Position *p, const Limits *limits, bool print_info);

/* Formats a score as "cp N" or "mate N" for UCI output. */
void format_score(int score, char *buf, size_t n);

#endif

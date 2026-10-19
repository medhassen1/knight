#ifndef KNIGHT_SEARCH_H
#define KNIGHT_SEARCH_H

#include "position.h"

#define MATE 30000
#define MATE_BOUND (MATE - MAX_PLY)
#define INF_SCORE 32000

typedef struct {
    int depth;         /* 0 = no depth limit */
    long movetime;     /* fixed time per move in ms, 0 = none */
    long time_left;    /* remaining clock for the side to move, 0 = unknown */
    long inc;          /* increment per move */
    int moves_to_go;   /* 0 = unknown */
    uint64_t max_nodes; /* 0 = no node limit */
    bool infinite;
} Limits;

typedef struct {
    Move best;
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

/* Forget killer moves and other per-game search state. */
void search_reset(void);

/* Iterative deepening search. Prints UCI "info" lines when print_info is set.
 * The position is restored before returning. */
SearchResult search_run(Position *p, const Limits *limits, bool print_info);

/* Formats a score as "cp N" or "mate N" for UCI output. */
void format_score(int score, char *buf, size_t n);

#endif

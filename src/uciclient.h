#ifndef KNIGHT_UCICLIENT_H
#define KNIGHT_UCICLIENT_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

/* A UCI engine running as a child process, driven over pipes. Used by the
 * match runner to play any two engine executables against each other. */
typedef struct {
    pid_t pid;
    int to_fd;    /* our writes go to the engine's stdin */
    int from_fd;  /* the engine's stdout */
    char buf[16384];
    size_t len;
    char name[64];  /* from "id name" */
} UciEngine;

/* Limits for one "go". Any combination; zero means unused. */
typedef struct {
    long movetime;
    int depth;
    unsigned long long nodes;
    long wtime, btime, winc, binc; /* a clock when wtime/btime are > 0 */
} UciGo;

/* Start the engine with a command line (arguments separated by spaces; no
 * quoting) and complete the uci / uciok handshake. */
bool uci_engine_start(UciEngine *e, const char *command, char *err, size_t err_len);

bool uci_engine_send(UciEngine *e, const char *line);
bool uci_engine_setoption(UciEngine *e, const char *name, const char *value);

/* "isready" and wait for "readyok". */
bool uci_engine_ready(UciEngine *e, long timeout_ms);

/* ucinewgame, then wait until the engine is ready. */
bool uci_engine_new_game(UciEngine *e);

/* Read one line, waiting at most timeout_ms. Returns 1 for a line, 0 on
 * timeout, -1 if the engine closed its output. */
int uci_engine_read_line(UciEngine *e, char *line, size_t n, long timeout_ms);

/* Send "position startpos moves ..." (moves is a space separated UCI list, may
 * be empty) and a "go" with the given limits, then wait for "bestmove".
 * score_cp receives the last reported score from the engine's point of view,
 * with mates mapped to +-30000 (0 if the engine reported none). Returns false
 * on timeout or a closed pipe; err says which. */
bool uci_engine_search(UciEngine *e, const char *moves, const UciGo *go, long timeout_ms, char *best, size_t best_len, int *score_cp, char *err, size_t err_len);

/* Ask the engine to quit and reap it, killing it if it does not leave. */
void uci_engine_stop(UciEngine *e);

#endif

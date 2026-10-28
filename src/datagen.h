#ifndef KNIGHT_DATAGEN_H
#define KNIGHT_DATAGEN_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "eval.h"

/* Self-play data for tuning.
 *
 * Each game starts from the standard position, plays `random_plies` seeded
 * random moves (re-rolled until the position is roughly balanced), then lets
 * the engine play both sides with a node limit per move. Quiet positions from
 * the game are written with the game's final result. A position is quiet when
 * the side to move is not in check and the move chosen there is not a capture
 * or promotion. Lines look like
 *
 *   <FEN, six fields> c9 "1-0";
 *
 * where the quoted text is the result from White's point of view. */
typedef struct {
    int games;
    uint64_t nodes;      /* node limit per move */
    uint64_t seed;
    int random_plies;    /* random opening plies, at least 2 */
    int skip_plies;      /* never record positions earlier than this ply */
    int keep_one_in;     /* record each eligible position with probability 1/keep_one_in */
    int max_plies;       /* games longer than this are recorded as draws */
    int concurrency;     /* worker processes */
    int balance_cp;      /* reject openings whose search score is further from zero than this */
    EvalWeights weights; /* evaluation weights both sides play with (default: neutral) */
} DatagenConfig;

DatagenConfig datagen_default_config(void);

typedef struct {
    int games;
    int white_wins, black_wins, draws;
    long positions;
} DatagenStats;

/* Play cfg->games games and write the labelled positions to out_path. Returns
 * false (with a message on stderr) if the file cannot be written. */
bool datagen_run(const DatagenConfig *cfg, const char *out_path, DatagenStats *stats);

/* One game, written to `out`; exposed for tests. Returns the result as
 * 1 (White won), 0 (draw) or -1 (Black won). The parsed result of a line is
 * 1.0, 0.5 or 0.0 from White's point of view. */
int datagen_play_game(const DatagenConfig *cfg, int game_index, FILE *out, long *positions);

/* Split a data line into its FEN and the result string ("1-0", "1/2-1/2",
 * "0-1"). Returns false if the line is malformed. */
bool datagen_parse_line(const char *line, char *fen, size_t fen_len, double *result);

#endif

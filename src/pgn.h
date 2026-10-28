#ifndef KNIGHT_PGN_H
#define KNIGHT_PGN_H

#include <stddef.h>

#include "position.h"

/* Everything needed to write one game as PGN. The game is the moves made from
 * the standard starting position: the first `opening_plies` of them are the
 * book or random opening, the rest were played by the engines. */
#define PGN_MAX_MOVES 1024

typedef struct {
    Move moves[PGN_MAX_MOVES];
    int n_moves;
    int opening_plies;
    char white[48], black[48];
    char result[8];       /* "1-0", "0-1", "1/2-1/2" or "*" */
    char termination[32]; /* "checkmate", "adjudicated", ... */
    int round;
    char date[16];        /* "2026.10.28" */
    char event[80];
} PgnGame;

/* Format the game as PGN text (tags, blank line, movetext wrapped at 80
 * columns, result). Returns the length written, or -1 if buf is too small. */
int pgn_format(const PgnGame *g, char *buf, size_t n);

/* Today's date in PGN form. */
void pgn_today(char *buf, size_t n);

/* Parse the moves of a PGN game back into a move list (SAN or UCI), starting
 * from the standard position. Used to verify what pgn_format wrote. Returns
 * the number of moves, or -1 if a move was not legal. */
int pgn_parse_moves(const char *text, Move *out, int max);

#endif

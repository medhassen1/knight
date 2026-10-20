#ifndef KNIGHT_EPD_H
#define KNIGHT_EPD_H

#include <stdio.h>

#include "search.h"

#define EPD_MAX_MOVES 8
#define EPD_TEXT 32

/* One test position: a FEN plus the moves the engine should (bm) or should
 * not (am) play, in SAN. */
typedef struct {
    char fen[100];
    char id[48];
    char best[EPD_MAX_MOVES][EPD_TEXT];
    int n_best;
    char avoid[EPD_MAX_MOVES][EPD_TEXT];
    int n_avoid;
} EpdCase;

typedef struct {
    int total, solved, failed_to_parse;
} EpdSummary;

/* Parse one EPD line ("<4 FEN fields> bm Nf3; id \"x\";"). Returns false and
 * fills `err` on malformed input. Blank lines and '#' comments return false
 * with an empty error. */
bool epd_parse_line(const char *line, EpdCase *out, char *err, size_t err_len);

/* True if the SAN strings agree once check and mate marks are ignored. */
bool epd_san_equal(const char *a, const char *b);

/* Decide whether `move` solves the case. */
bool epd_is_solved(Position *p, const EpdCase *c, Move move);

/* Search every case in a file and print one line per case plus a summary. */
EpdSummary epd_run_file(const char *path, const Limits *limits, FILE *out);

#endif

#ifndef KNIGHT_OPENINGS_H
#define KNIGHT_OPENINGS_H

#include "position.h"

/* A small set of balanced opening lines used to vary self-play games. */
int opening_count(void);

/* Set up `p` after the index-th line; returns false for a bad index. */
bool opening_position(Position *p, int index);

/* The line as space-separated UCI moves. */
const char *opening_line(int index);

#endif

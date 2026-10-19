#ifndef KNIGHT_TT_H
#define KNIGHT_TT_H

#include <stddef.h>

#include "types.h"

enum { TT_NONE, TT_EXACT, TT_LOWER, TT_UPPER };

typedef struct {
    uint64_t key;
    int16_t score;
    int16_t depth;
    Move move;
    uint8_t flag;
} TTEntry;

/* Allocates a table of about mb megabytes (rounded down to a power of two
 * entries) and clears it. Returns false if allocation fails. */
bool tt_resize(size_t mb);
void tt_clear(void);
void tt_free(void);
size_t tt_entries(void);

/* Returns the entry for key or NULL on a miss. */
const TTEntry *tt_probe(uint64_t key);
void tt_store(uint64_t key, int depth, int score, int flag, Move move);

#endif

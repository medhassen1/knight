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
    uint8_t age; /* generation of the search that wrote it, modulo 64 */
} TTEntry;

/* The table is split into buckets of TT_BUCKET entries that share a cache
 * line. A position may live in any entry of its bucket. */
#define TT_BUCKET 4

/* Allocates a table of about mb megabytes (rounded down to a power of two
 * entries) and clears it. Returns false if allocation fails. */
bool tt_resize(size_t mb);
void tt_clear(void);
void tt_free(void);
size_t tt_entries(void);

/* Call once at the start of every search so entries from older searches can
 * be replaced first. */
void tt_new_search(void);

/* Ask the CPU to start loading the bucket for key. */
void tt_prefetch(uint64_t key);

/* Returns the entry for key or NULL on a miss. */
const TTEntry *tt_probe(uint64_t key);

/* Stores a result. An entry for the same position is overwritten (keeping its
 * old move if the new one is empty); otherwise the least valuable entry in the
 * bucket is replaced, where old and shallow entries are worth the least. */
void tt_store(uint64_t key, int depth, int score, int flag, Move move);

/* Fill rate of recent entries in permille, sampled from the start of the table. */
int tt_hashfull(void);

#endif

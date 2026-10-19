#include <stdlib.h>
#include <string.h>

#include "tt.h"

static TTEntry *table;
static size_t mask; /* entries - 1 */
static size_t count;

bool tt_resize(size_t mb) {
    size_t want = (mb ? mb : 1) * 1024 * 1024 / sizeof(TTEntry);
    size_t n = 1;
    while (n * 2 <= want) n *= 2;
    TTEntry *fresh = calloc(n, sizeof(TTEntry));
    if (!fresh) return false;
    free(table);
    table = fresh;
    count = n;
    mask = n - 1;
    return true;
}

void tt_clear(void) {
    if (table) memset(table, 0, count * sizeof(TTEntry));
}

void tt_free(void) {
    free(table);
    table = NULL;
    count = mask = 0;
}

size_t tt_entries(void) { return count; }

const TTEntry *tt_probe(uint64_t key) {
    if (!table) return NULL;
    const TTEntry *e = &table[key & mask];
    return (e->flag != TT_NONE && e->key == key) ? e : NULL;
}

void tt_store(uint64_t key, int depth, int score, int flag, Move move) {
    if (!table) return;
    TTEntry *e = &table[key & mask];
    if (e->flag != TT_NONE && e->key == key) {
        if (move == MOVE_NONE) move = e->move; /* keep the old best move */
    } else if (e->flag != TT_NONE && e->depth > depth + 2) {
        return; /* keep a much deeper entry for a different position */
    }
    e->key = key;
    e->score = (int16_t)score;
    e->depth = (int16_t)depth;
    e->move = move;
    e->flag = (uint8_t)flag;
}

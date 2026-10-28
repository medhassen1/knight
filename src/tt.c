#include <stdlib.h>
#include <string.h>

#include "tt.h"

static TTEntry *table;
static size_t mask;   /* number of buckets - 1 */
static size_t count;  /* number of entries */
static unsigned generation;

bool tt_resize(size_t mb) {
    size_t want = (mb ? mb : 1) * 1024 * 1024 / sizeof(TTEntry);
    size_t n = TT_BUCKET;
    while (n * 2 <= want) n *= 2;
    void *mem = NULL;
    if (posix_memalign(&mem, 64, n * sizeof(TTEntry)) != 0) return false;
    free(table);
    table = mem;
    count = n;
    mask = n / TT_BUCKET - 1;
    tt_clear();
    return true;
}

void tt_clear(void) {
    if (table) memset(table, 0, count * sizeof(TTEntry));
    generation = 0;
}

void tt_free(void) {
    free(table);
    table = NULL;
    count = mask = 0;
}

size_t tt_entries(void) { return count; }

void tt_new_search(void) { generation = (generation + 1) & 63; }

static inline TTEntry *bucket_of(uint64_t key) { return &table[(key & mask) * TT_BUCKET]; }

void tt_prefetch(uint64_t key) {
    if (table) __builtin_prefetch(bucket_of(key));
}

const TTEntry *tt_probe(uint64_t key) {
    if (!table) return NULL;
    const TTEntry *b = bucket_of(key);
    for (int i = 0; i < TT_BUCKET; i++)
        if (b[i].flag != TT_NONE && b[i].key == key) return &b[i];
    return NULL;
}

/* How much keeping an entry is worth: deep results count for more, entries
 * from earlier searches count for less. */
static inline int entry_value(const TTEntry *e) {
    int age = (int)((generation - e->age) & 63);
    return e->depth - 8 * age;
}

void tt_store(uint64_t key, int depth, int score, int flag, Move move) {
    if (!table) return;
    TTEntry *b = bucket_of(key);
    TTEntry *victim = &b[0];
    for (int i = 0; i < TT_BUCKET; i++) {
        TTEntry *e = &b[i];
        if (e->flag != TT_NONE && e->key == key) {
            if (move == MOVE_NONE) move = e->move; /* keep the old best move */
            victim = e;
            goto write;
        }
        if (e->flag == TT_NONE) {
            victim = e;
            goto write;
        }
        if (entry_value(e) < entry_value(victim)) victim = e;
    }
write:
    victim->key = key;
    victim->score = (int16_t)score;
    victim->depth = (int16_t)depth;
    victim->move = move;
    victim->flag = (uint8_t)flag;
    victim->age = (uint8_t)generation;
}

int tt_hashfull(void) {
    if (!table) return 0;
    size_t sample = count < 1000 ? count : 1000;
    size_t used = 0;
    for (size_t i = 0; i < sample; i++)
        if (table[i].flag != TT_NONE && table[i].age == generation) used++;
    return (int)(used * 1000 / sample);
}

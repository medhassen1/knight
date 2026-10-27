#include "book.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "epd.h"
#include "movegen.h"
#include "notation.h"

struct Book {
    BookEntry *e;
    size_t n;
};

static void set_err(char *err, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#include <stdarg.h>
static void set_err(char *err, size_t n, const char *fmt, ...) {
    if (!err || n == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, n, fmt, ap);
    va_end(ap);
}

static uint64_t rd64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
Book *book_load(const char *path, char *err, size_t err_len) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_err(err, err_len, "cannot open %s: %s", path, strerror(errno));
        return NULL;
    }
    uint8_t head[8];
    if (fread(head, 1, 8, f) != 8 || memcmp(head, BOOK_MAGIC, 4) != 0) {
        fclose(f);
        set_err(err, err_len, "%s is not a Knight book (bad magic)", path);
        return NULL;
    }
    uint32_t count = rd32(head + 4);
    if (count > (1u << 24)) {
        fclose(f);
        set_err(err, err_len, "%s: implausible entry count %u", path, count);
        return NULL;
    }
    uint8_t *raw = malloc((size_t)count * BOOK_ENTRY_BYTES + 1);
    Book *b = malloc(sizeof *b);
    BookEntry *entries = malloc((size_t)(count ? count : 1) * sizeof *entries);
    if (!raw || !b || !entries || fread(raw, 1, (size_t)count * BOOK_ENTRY_BYTES, f) != (size_t)count * BOOK_ENTRY_BYTES) {
        set_err(err, err_len, "%s is truncated or out of memory (expected %u entries)", path, count);
        free(raw);
        free(b);
        free(entries);
        fclose(f);
        return NULL;
    }
    b->e = entries;
    b->n = count;
    int extra = fgetc(f);
    fclose(f);
    if (extra != EOF) {
        set_err(err, err_len, "%s has trailing bytes after %u entries", path, count);
        free(raw);
        free(b->e);
        free(b);
        return NULL;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = raw + (size_t)i * BOOK_ENTRY_BYTES;
        b->e[i].key = rd64(r);
        b->e[i].move = rd16(r + 8);
        b->e[i].weight = rd16(r + 10);
        if (i > 0 && b->e[i].key < b->e[i - 1].key) {
            set_err(err, err_len, "%s: entries are not sorted by key (entry %u)", path, i);
            free(raw);
            free(b->e);
            free(b);
            return NULL;
        }
        if (b->e[i].weight == 0) {
            set_err(err, err_len, "%s: entry %u has zero weight", path, i);
            free(raw);
            free(b->e);
            free(b);
            return NULL;
        }
    }
    free(raw);
    return b;
}

void book_free(Book *b) {
    if (!b) return;
    free(b->e);
    free(b);
}

size_t book_size(const Book *b) { return b->n; }

size_t book_positions(const Book *b) {
    size_t count = 0;
    for (size_t i = 0; i < b->n; i++)
        if (i == 0 || b->e[i].key != b->e[i - 1].key) count++;
    return count;
}

/* Index of the first entry with this key, or b->n. */
static size_t first_for_key(const Book *b, uint64_t key) {
    size_t lo = 0, hi = b->n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (b->e[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return lo < b->n && b->e[lo].key == key ? lo : b->n;
}

int book_moves(const Book *b, Position *p, BookEntry *out, int max) {
    size_t i = first_for_key(b, p->hash);
    if (i == b->n) return 0;
    Move legal[MAX_MOVES];
    int nl = gen_legal(p, legal);
    int n = 0;
    for (; i < b->n && b->e[i].key == p->hash && n < max; i++) {
        bool ok = false;
        for (int k = 0; k < nl; k++)
            if (legal[k] == b->e[i].move) ok = true;
        if (ok) out[n++] = b->e[i];
    }
    return n;
}

uint64_t book_rng_next(uint64_t *state) {
    uint64_t x = *state ? *state : 0x9E3779B97F4A7C15ULL;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

Move book_pick(const Book *b, Position *p, uint64_t *rng) {
    BookEntry cand[MAX_MOVES];
    int n = book_moves(b, p, cand, MAX_MOVES);
    if (n == 0) return MOVE_NONE;
    uint64_t total = 0;
    for (int i = 0; i < n; i++) total += cand[i].weight;
    uint64_t r = book_rng_next(rng) % total;
    for (int i = 0; i < n; i++) {
        if (r < cand[i].weight) return cand[i].move;
        r -= cand[i].weight;
    }
    return cand[0].move;
}

bool book_find_default(const char *requested, char *out, size_t out_len) {
    char exe[512] = "";
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (k > 0) {
        exe[k] = 0;
        char *slash = strrchr(exe, '/');
        if (slash) *slash = 0;
    } else {
        exe[0] = 0;
    }
    char candidates[4][600];
    int nc = 0;
    if (requested && requested[0] && strcmp(requested, "<default>") != 0) snprintf(candidates[nc++], sizeof candidates[0], "%s", requested);
    snprintf(candidates[nc++], sizeof candidates[0], "book/knight.kbk");
    if (exe[0]) {
        snprintf(candidates[nc++], sizeof candidates[0], "%s/book/knight.kbk", exe);
        snprintf(candidates[nc++], sizeof candidates[0], "%s/../book/knight.kbk", exe);
    }
    for (int i = 0; i < nc; i++) {
        if (access(candidates[i], R_OK) == 0) {
            snprintf(out, out_len, "%s", candidates[i]);
            return true;
        }
    }
    return false;
}

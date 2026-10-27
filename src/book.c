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
    /* A file named explicitly is the only candidate: silently playing a different
     * book than the one asked for would be worse than reporting that it is missing. */
    if (requested && requested[0] && strcmp(requested, "<default>") != 0) {
        if (access(requested, R_OK) != 0) return false;
        snprintf(out, out_len, "%s", requested);
        return true;
    }
    char candidates[3][600];
    int nc = 0;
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
static void wr64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static void wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void wr32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}


typedef struct {
    uint64_t key;
    Move move;
    uint32_t count;
} Acc;

typedef struct {
    Acc *a;
    size_t n, cap;
} AccList;

static bool acc_push(AccList *l, uint64_t key, Move m) {
    if (l->n == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 256;
        Acc *na = realloc(l->a, cap * sizeof *na);
        if (!na) return false;
        l->a = na;
        l->cap = cap;
    }
    l->a[l->n++] = (Acc){key, m, 1};
    return true;
}

static int cmp_key_move(const void *x, const void *y) {
    const Acc *a = x, *b = y;
    if (a->key != b->key) return a->key < b->key ? -1 : 1;
    if (a->move != b->move) return a->move < b->move ? -1 : 1;
    return 0;
}

static int cmp_key_weight(const void *x, const void *y) {
    const Acc *a = x, *b = y;
    if (a->key != b->key) return a->key < b->key ? -1 : 1;
    if (a->count != b->count) return a->count > b->count ? -1 : 1;
    if (a->move != b->move) return a->move < b->move ? -1 : 1;
    return 0;
}

/* The reader's state for one input file. */
typedef struct {
    const char *text;
    size_t len, pos;
    int line;
    Position pos_state;
    char fen[100];       /* from a [FEN] tag, applies to the next game */
    bool has_fen;
    bool in_game;        /* at least one move read */
    int ply;
    int max_plies;
    AccList acc;
    BookBuildStats stats;
    char *err;
    size_t err_len;
} Reader;

static void game_reset(Reader *r) {
    if (r->has_fen) pos_set_fen(&r->pos_state, r->fen);
    else pos_startpos(&r->pos_state);
    r->has_fen = false;
    r->in_game = false;
    r->ply = 0;
}

static void game_end(Reader *r) {
    if (r->in_game) r->stats.games++;
    game_reset(r);
}

static bool is_result(const char *t) {
    return strcmp(t, "1-0") == 0 || strcmp(t, "0-1") == 0 || strcmp(t, "1/2-1/2") == 0 || strcmp(t, "*") == 0;
}

/* Copy a SAN-ish token into out with zero castling spelled with letters and
 * annotation glyphs removed. */
static void normalize_token(const char *t, char *out, size_t n) {
    size_t k = 0;
    for (size_t i = 0; t[i] && k + 1 < n; i++) {
        char c = t[i];
        if (c == '!' || c == '?') continue;
        out[k++] = c;
    }
    out[k] = 0;
    if (strncmp(out, "0-0-0", 5) == 0) out[0] = out[2] = out[4] = 'O';
    else if (strncmp(out, "0-0", 3) == 0) out[0] = out[2] = 'O';
}

/* Drop a leading move number such as "12." or "12..."; empty result = pure number token. */
static const char *skip_move_number(const char *t) {
    const char *q = t;
    while (isdigit((unsigned char)*q)) q++;
    if (q != t && *q == '.') {
        while (*q == '.') q++;
        return q;
    }
    return t;
}

static Move match_token(Position *p, const char *tok) {
    char norm[40];
    normalize_token(tok, norm, sizeof norm);
    Move legal[MAX_MOVES];
    int n = gen_legal(p, legal);
    for (int i = 0; i < n; i++) {
        char uci[8], san[16];
        move_to_uci(legal[i], uci);
        if (strcmp(uci, norm) == 0) return legal[i];
        move_to_san(p, legal[i], san);
        if (epd_san_equal(san, norm)) return legal[i];
    }
    return MOVE_NONE;
}

static bool read_move(Reader *r, const char *tok) {
    if (r->ply >= r->max_plies) return true; /* beyond the book depth: ignore */
    Move m = match_token(&r->pos_state, tok);
    if (m == MOVE_NONE) {
        set_err(r->err, r->err_len, "line %d: '%s' is not a legal move here (ply %d)", r->line, tok, r->ply + 1);
        return false;
    }
    if (!acc_push(&r->acc, r->pos_state.hash, m)) {
        set_err(r->err, r->err_len, "out of memory");
        return false;
    }
    r->stats.plies_used++;
    r->in_game = true;
    if (!make_move(&r->pos_state, m)) {
        set_err(r->err, r->err_len, "line %d: '%s' leaves the king in check", r->line, tok);
        return false;
    }
    r->ply++;
    return true;
}

/* Handle one tag line: pos is at '['. */
static bool read_tag(Reader *r) {
    size_t start = ++r->pos;
    while (r->pos < r->len && r->text[r->pos] != '\n') r->pos++;
    size_t end = r->pos;
    char line[256];
    size_t n = end - start < sizeof line - 1 ? end - start : sizeof line - 1;
    memcpy(line, r->text + start, n);
    line[n] = 0;
    if (strncmp(line, "FEN ", 4) == 0) {
        char *q1 = strchr(line, '"');
        char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
        if (!q1 || !q2) {
            set_err(r->err, r->err_len, "line %d: malformed FEN tag", r->line);
            return false;
        }
        *q2 = 0;
        snprintf(r->fen, sizeof r->fen, "%s", q1 + 1);
        Position probe;
        if (!pos_set_fen(&probe, r->fen)) {
            set_err(r->err, r->err_len, "line %d: invalid FEN '%s'", r->line, r->fen);
            return false;
        }
        r->has_fen = true;
        game_reset(r); /* applies the FEN to this game only */
    }
    return true;
}

static bool parse_games(Reader *r) {
    game_reset(r);
    int blank_run = 0;
    while (r->pos < r->len) {
        char c = r->text[r->pos];
        if (c == '\n') {
            r->line++;
            r->pos++;
            /* a blank line after movetext ends the game */
            size_t q = r->pos;
            while (q < r->len && (r->text[q] == ' ' || r->text[q] == '\t' || r->text[q] == '\r')) q++;
            if (q < r->len && r->text[q] == '\n') blank_run++;
            else blank_run = 0;
            if (blank_run && r->in_game) {
                game_end(r);
                blank_run = 0;
            }
            continue;
        }
        if (isspace((unsigned char)c)) {
            r->pos++;
            continue;
        }
        if (c == '[' ) {
            if (r->in_game) game_end(r);
            if (!read_tag(r)) return false;
            continue;
        }
        if (c == '{') {
            while (r->pos < r->len && r->text[r->pos] != '}') {
                if (r->text[r->pos] == '\n') r->line++;
                r->pos++;
            }
            r->pos++;
            continue;
        }
        if (c == ';') {
            while (r->pos < r->len && r->text[r->pos] != '\n') r->pos++;
            continue;
        }
        if (c == '(') {
            int depth = 0;
            while (r->pos < r->len) {
                if (r->text[r->pos] == '(') depth++;
                else if (r->text[r->pos] == ')' && --depth == 0) break;
                else if (r->text[r->pos] == '\n') r->line++;
                r->pos++;
            }
            r->pos++;
            continue;
        }
        if (c == '$') {
            while (r->pos < r->len && !isspace((unsigned char)r->text[r->pos])) r->pos++;
            continue;
        }
        size_t s = r->pos;
        while (r->pos < r->len && !isspace((unsigned char)r->text[r->pos]) && r->text[r->pos] != '{' && r->text[r->pos] != '(' && r->text[r->pos] != ';') r->pos++;
        char tok[64];
        size_t n = r->pos - s < sizeof tok - 1 ? r->pos - s : sizeof tok - 1;
        memcpy(tok, r->text + s, n);
        tok[n] = 0;
        if (is_result(tok)) {
            game_end(r);
            continue;
        }
        const char *body = skip_move_number(tok);
        if (*body == 0) continue;
        if (!read_move(r, body)) return false;
    }
    game_end(r);
    return true;
}

int book_build(const char *in_path, const char *out_path, int max_plies, int min_count, BookBuildStats *stats, char *err, size_t err_len) {
    FILE *f = fopen(in_path, "rb");
    if (!f) {
        set_err(err, err_len, "cannot open %s: %s", in_path, strerror(errno));
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0 || size > (64L << 20)) {
        fclose(f);
        set_err(err, err_len, "%s is too large or unreadable", in_path);
        return -1;
    }
    char *text = malloc((size_t)size + 1);
    if (!text || fread(text, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(text);
        set_err(err, err_len, "cannot read %s", in_path);
        return -1;
    }
    fclose(f);
    text[size] = 0;

    static Reader rd;
    memset(&rd, 0, sizeof rd);
    rd.text = text;
    rd.len = (size_t)size;
    rd.line = 1;
    rd.max_plies = max_plies > 0 ? max_plies : 1;
    rd.err = err;
    rd.err_len = err_len;
    bool ok = parse_games(&rd);
    free(text);
    if (!ok) {
        free(rd.acc.a);
        return -1;
    }

    /* Merge equal (position, move) pairs. */
    qsort(rd.acc.a, rd.acc.n, sizeof(Acc), cmp_key_move);
    size_t m = 0;
    for (size_t i = 0; i < rd.acc.n; i++) {
        if (m > 0 && rd.acc.a[m - 1].key == rd.acc.a[i].key && rd.acc.a[m - 1].move == rd.acc.a[i].move) rd.acc.a[m - 1].count += rd.acc.a[i].count;
        else rd.acc.a[m++] = rd.acc.a[i];
    }
    size_t kept = 0;
    for (size_t i = 0; i < m; i++)
        if ((int)rd.acc.a[i].count >= min_count) rd.acc.a[kept++] = rd.acc.a[i];
    qsort(rd.acc.a, kept, sizeof(Acc), cmp_key_weight);

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        free(rd.acc.a);
        set_err(err, err_len, "cannot write %s: %s", out_path, strerror(errno));
        return -1;
    }
    uint8_t head[8];
    memcpy(head, BOOK_MAGIC, 4);
    wr32(head + 4, (uint32_t)kept);
    bool wrote = fwrite(head, 1, 8, out) == 8;
    for (size_t i = 0; i < kept && wrote; i++) {
        uint8_t rec[BOOK_ENTRY_BYTES];
        wr64(rec, rd.acc.a[i].key);
        wr16(rec + 8, rd.acc.a[i].move);
        wr16(rec + 10, (uint16_t)(rd.acc.a[i].count > 65535 ? 65535 : rd.acc.a[i].count));
        wrote = fwrite(rec, 1, sizeof rec, out) == sizeof rec;
    }
    wrote = (fclose(out) == 0) && wrote;
    size_t positions = 0;
    for (size_t i = 0; i < kept; i++)
        if (i == 0 || rd.acc.a[i].key != rd.acc.a[i - 1].key) positions++;
    rd.stats.entries = (int)kept;
    rd.stats.positions = (int)positions;
    free(rd.acc.a);
    if (!wrote) {
        set_err(err, err_len, "failed while writing %s", out_path);
        return -1;
    }
    if (stats) *stats = rd.stats;
    return (int)kept;
}

#include "datagen.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "movegen.h"
#include "position.h"
#include "search.h"
#include "tt.h"

DatagenConfig datagen_default_config(void) {
    DatagenConfig c;
    memset(&c, 0, sizeof c);
    c.games = 100;
    c.nodes = 5000;
    c.seed = 1;
    c.random_plies = 8;
    c.skip_plies = 10;
    c.keep_one_in = 6;
    c.max_plies = 220;
    c.concurrency = 1;
    c.balance_cp = 250;
    eval_weights_shipped(&c.weights);
    return c;
}

static uint64_t rng_next(uint64_t *s) {
    uint64_t x = *s ? *s : 0x9E3779B97F4A7C15ULL;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *s = x;
    return x;
}

/* Play `plies` random legal moves from the standard position. */
static bool random_opening(Position *p, int plies, uint64_t *rng) {
    pos_startpos(p);
    for (int i = 0; i < plies; i++) {
        Move legal[MAX_MOVES];
        int n = gen_legal(p, legal);
        if (n == 0 || is_draw(p)) return false;
        if (!make_move(p, legal[rng_next(rng) % (uint64_t)n])) return false;
    }
    Move legal[MAX_MOVES];
    return gen_legal(p, legal) > 0;
}

static bool is_noisy(const Position *p, Move m) {
    if (MOVE_PROMO(m)) return true;
    if (p->mailbox[MOVE_TO(m)] != NO_PIECE) return true;
    return PIECE_TYPE(p->mailbox[MOVE_FROM(m)]) == PAWN && MOVE_TO(m) == p->ep;
}

#define MAX_RECORDED 400
#define FEN_BYTES 100

int datagen_play_game(const DatagenConfig *cfg, int game_index, FILE *out, long *positions) {
    static Position p;
    static char fens[MAX_RECORDED][FEN_BYTES];
    uint64_t rng = cfg->seed * 0x9E3779B97F4A7C15ULL + (uint64_t)game_index * 0xD1B54A32D192ED03ULL + 1;
    int plies = cfg->random_plies < 2 ? 2 : cfg->random_plies;

    tt_clear();
    search_reset();
    EvalWeights saved_weights;
    eval_get_weights(&saved_weights);
    eval_set_weights(&cfg->weights);
    Limits lim;
    memset(&lim, 0, sizeof lim);
    lim.max_nodes = cfg->nodes;

    /* Re-roll the random opening until the position is close to balanced; after
     * too many tries, fall back to the plain starting position. */
    bool balanced = false;
    for (int attempt = 0; attempt < 30 && !balanced; attempt++) {
        if (!random_opening(&p, plies, &rng)) continue;
        SearchResult probe = search_run(&p, &lim, false);
        balanced = abs(probe.score) <= cfg->balance_cp;
    }
    if (!balanced) pos_startpos(&p);

    int recorded = 0, result = 0, streak = 0, streak_side = -1;
    bool decided = false;
    for (int ply = p.ply; ply < cfg->max_plies && !decided; ply++) {
        Move legal[MAX_MOVES];
        if (gen_legal(&p, legal) == 0) {
            result = in_check(&p) ? (p.side == WHITE ? -1 : 1) : 0;
            decided = true;
            break;
        }
        if (is_draw(&p)) {
            result = 0;
            decided = true;
            break;
        }
        SearchResult r = search_run(&p, &lim, false);
        if (r.best == MOVE_NONE) break;
        if (ply >= cfg->skip_plies && !in_check(&p) && !is_noisy(&p, r.best) && abs(r.score) < 2000 && recorded < MAX_RECORDED &&
            rng_next(&rng) % (uint64_t)(cfg->keep_one_in < 1 ? 1 : cfg->keep_one_in) == 0)
            pos_to_fen(&p, fens[recorded++], FEN_BYTES);
        int white_score = p.side == WHITE ? r.score : -r.score;
        int leader = white_score >= 1000 ? WHITE : white_score <= -1000 ? BLACK : -1;
        streak = (leader >= 0 && leader == streak_side) ? streak + 1 : (leader >= 0 ? 1 : 0);
        streak_side = leader;
        if (!make_move(&p, r.best)) break;
        if (streak >= 5) {
            result = leader == WHITE ? 1 : -1;
            decided = true;
        }
    }
    eval_set_weights(&saved_weights);
    const char *label = result > 0 ? "1-0" : result < 0 ? "0-1" : "1/2-1/2";
    fprintf(out, "#g %d %d %d\n", game_index, result, recorded);
    for (int i = 0; i < recorded; i++) fprintf(out, "%s c9 \"%s\";\n", fens[i], label);
    if (positions) *positions += recorded;
    return result;
}

bool datagen_parse_line(const char *line, char *fen, size_t fen_len, double *result) {
    const char *tag = strstr(line, " c9 \"");
    if (!tag) return false;
    size_t n = (size_t)(tag - line);
    if (n == 0 || n >= fen_len) return false;
    memcpy(fen, line, n);
    fen[n] = 0;
    const char *r = tag + 5;
    if (strncmp(r, "1-0\"", 4) == 0) *result = 1.0;
    else if (strncmp(r, "0-1\"", 4) == 0) *result = 0.0;
    else if (strncmp(r, "1/2-1/2\"", 8) == 0) *result = 0.5;
    else return false;
    return true;
}

static void worker(const DatagenConfig *cfg, int w, const char *part) {
    FILE *f = fopen(part, "w");
    if (!f) _exit(1);
    for (int g = w; g < cfg->games; g += cfg->concurrency) datagen_play_game(cfg, g, f, NULL);
    if (fclose(f) != 0) _exit(1);
    _exit(0);
}

typedef struct {
    int index;
    const char *text;
    size_t len;
    int result;
    int positions;
} Block;

static int cmp_block(const void *a, const void *b) { return ((const Block *)a)->index - ((const Block *)b)->index; }

bool datagen_run(const DatagenConfig *cfg, const char *out_path, DatagenStats *stats) {
    int n = cfg->concurrency < 1 ? 1 : (cfg->concurrency > 64 ? 64 : cfg->concurrency);
    DatagenConfig c = *cfg;
    c.concurrency = n;
    if (tt_entries() == 0) tt_resize(16);
    char parts[64][512];
    pid_t pids[64];
    fflush(NULL);
    for (int w = 0; w < n; w++) {
        snprintf(parts[w], sizeof parts[w], "%s.part%d", out_path, w);
        pids[w] = fork();
        if (pids[w] == 0) worker(&c, w, parts[w]);
    }
    bool ok = true;
    for (int w = 0; w < n; w++) {
        int status = 0;
        if (pids[w] < 0 || waitpid(pids[w], &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) ok = false;
    }
    if (!ok) {
        fprintf(stderr, "error: a data generation worker failed (is %s writable?)\n", out_path);
        for (int w = 0; w < n; w++) unlink(parts[w]);
        return false;
    }

    /* Read every part and stitch the games together in game order. */
    char *texts[64];
    for (int w = 0; w < n; w++) {
        FILE *f = fopen(parts[w], "rb");
        texts[w] = NULL;
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        texts[w] = malloc((size_t)sz + 1);
        if (texts[w] && fread(texts[w], 1, (size_t)sz, f) == (size_t)sz) texts[w][sz] = 0;
        else if (texts[w]) texts[w][0] = 0;
        fclose(f);
        unlink(parts[w]);
    }
    Block *blocks = calloc((size_t)c.games + 1, sizeof *blocks);
    int nb = 0;
    for (int w = 0; w < n; w++) {
        char *s = texts[w];
        while (s && *s) {
            char *next = strstr(s + 1, "\n#g ");
            size_t len = next ? (size_t)(next - s) + 1 : strlen(s);
            Block b = {0, s, len, 0, 0};
            if (sscanf(s, "#g %d %d %d", &b.index, &b.result, &b.positions) == 3 && nb < c.games) blocks[nb++] = b;
            s = next ? next + 1 : NULL;
        }
    }
    qsort(blocks, (size_t)nb, sizeof *blocks, cmp_block);
    FILE *out = fopen(out_path, "w");
    if (!out) {
        fprintf(stderr, "error: cannot write %s: %s\n", out_path, strerror(errno));
        ok = false;
    }
    DatagenStats st = {0, 0, 0, 0, 0};
    for (int i = 0; i < nb && out; i++) {
        const char *body = strchr(blocks[i].text, '\n');
        if (body) {
            body++;
            fwrite(body, 1, blocks[i].len - (size_t)(body - blocks[i].text), out);
        }
        st.games++;
        if (blocks[i].result > 0) st.white_wins++;
        else if (blocks[i].result < 0) st.black_wins++;
        else st.draws++;
        st.positions += blocks[i].positions;
    }
    if (out && fclose(out) != 0) ok = false;
    for (int w = 0; w < n; w++) free(texts[w]);
    free(blocks);
    if (stats) *stats = st;
    return ok;
}

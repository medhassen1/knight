#include <ctype.h>
#include <string.h>

#include "epd.h"
#include "notation.h"
#include "tt.h"

static void strip_marks(const char *in, char *out, size_t n) {
    size_t k = 0;
    for (; *in && k + 1 < n; in++)
        if (*in != '+' && *in != '#' && *in != '!' && *in != '?') out[k++] = *in;
    out[k] = 0;
}

bool epd_san_equal(const char *a, const char *b) {
    char x[EPD_TEXT], y[EPD_TEXT];
    strip_marks(a, x, sizeof x);
    strip_marks(b, y, sizeof y);
    return strcmp(x, y) == 0;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) *--end = 0;
    return s;
}

/* Split "a b c" operands into the given array. */
static int split_moves(char *operands, char (*dst)[EPD_TEXT]) {
    int n = 0;
    for (char *tok = strtok(operands, " \t"); tok && n < EPD_MAX_MOVES; tok = strtok(NULL, " \t")) {
        strncpy(dst[n], tok, EPD_TEXT - 1);
        dst[n][EPD_TEXT - 1] = 0;
        n++;
    }
    return n;
}

bool epd_parse_line(const char *line, EpdCase *out, char *err, size_t err_len) {
    memset(out, 0, sizeof *out);
    if (err_len) err[0] = 0;
    char buf[512];
    strncpy(buf, line, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    char *text = trim(buf);
    if (!*text || *text == '#') return false;

    /* The first four space-separated fields are the position. */
    char *p = text;
    for (int fields = 0; fields < 4; fields++) {
        while (*p && !isspace((unsigned char)*p)) p++;
        while (isspace((unsigned char)*p)) p++;
        if (!*p && fields < 3) {
            snprintf(err, err_len, "fewer than four FEN fields");
            return false;
        }
    }
    size_t fen_len = (size_t)(p - text);
    if (fen_len + 6 >= sizeof out->fen) {
        snprintf(err, err_len, "FEN too long");
        return false;
    }
    memcpy(out->fen, text, fen_len);
    out->fen[fen_len] = 0;
    char *end = out->fen + strlen(out->fen);
    while (end > out->fen && isspace((unsigned char)end[-1])) *--end = 0;
    strcat(out->fen, " 0 1");

    char *save = NULL;
    for (char *op = strtok_r(p, ";", &save); op; op = strtok_r(NULL, ";", &save)) {
        op = trim(op);
        if (!*op) continue;
        char *space = strchr(op, ' ');
        if (!space) continue;
        *space = 0;
        char *operand = trim(space + 1);
        if (strcmp(op, "bm") == 0) out->n_best = split_moves(operand, out->best);
        else if (strcmp(op, "am") == 0) out->n_avoid = split_moves(operand, out->avoid);
        else if (strcmp(op, "id") == 0) {
            if (*operand == '"') operand++;
            size_t l = strlen(operand);
            if (l && operand[l - 1] == '"') operand[l - 1] = 0;
            strncpy(out->id, operand, sizeof out->id - 1);
        }
    }
    if (out->n_best == 0 && out->n_avoid == 0) {
        snprintf(err, err_len, "no bm or am operation");
        return false;
    }
    return true;
}

bool epd_is_solved(Position *p, const EpdCase *c, Move move) {
    char san[16];
    move_to_san(p, move, san);
    for (int i = 0; i < c->n_avoid; i++)
        if (epd_san_equal(san, c->avoid[i])) return false;
    if (c->n_best == 0) return true;
    for (int i = 0; i < c->n_best; i++)
        if (epd_san_equal(san, c->best[i])) return true;
    return false;
}

EpdSummary epd_run_file(const char *path, const Limits *limits, FILE *out) {
    EpdSummary sum = {0, 0, 0};
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(out, "cannot open %s\n", path);
        sum.failed_to_parse = -1;
        return sum;
    }
    static Position pos;
    char line[512];
    int lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        EpdCase c;
        char err[64];
        if (!epd_parse_line(line, &c, err, sizeof err)) {
            if (err[0]) {
                fprintf(out, "line %d: %s\n", lineno, err);
                sum.failed_to_parse++;
            }
            continue;
        }
        if (!pos_set_fen(&pos, c.fen)) {
            fprintf(out, "line %d: invalid FEN\n", lineno);
            sum.failed_to_parse++;
            continue;
        }
        tt_clear();
        search_reset();
        SearchResult r = search_run(&pos, limits, false);
        char san[16] = "-";
        if (r.best != MOVE_NONE) move_to_san(&pos, r.best, san);
        bool ok = r.best != MOVE_NONE && epd_is_solved(&pos, &c, r.best);
        sum.total++;
        if (ok) sum.solved++;
        fprintf(out, "%-4s %-22s played %-8s depth %2d  nodes %9llu  (want %s%s)\n", ok ? "ok" : "FAIL", c.id[0] ? c.id : "?", san,
                r.depth, (unsigned long long)r.nodes, c.n_best ? c.best[0] : "avoid ", c.n_best ? "" : c.avoid[0]);
    }
    fclose(f);
    fprintf(out, "\nsolved %d of %d\n", sum.solved, sum.total);
    return sum;
}

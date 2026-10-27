#include "pgn.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "movegen.h"
#include "notation.h"

void pgn_today(char *buf, size_t n) {
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(buf, n, "%Y.%m.%d", &tmv);
}

/* printf into buf at *len; false when it would not fit. */
static bool appendf(char *buf, size_t n, size_t *len, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static bool appendf(char *buf, size_t n, size_t *len, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(buf + *len, n - *len, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= n - *len) return false;
    *len += (size_t)k;
    return true;
}

int pgn_format(const PgnGame *g, char *buf, size_t n) {
    size_t len = 0;
    const char *date = g->date[0] ? g->date : "????.??.??";
    if (!appendf(buf, n, &len, "[Event \"%s\"]\n", g->event[0] ? g->event : "Knight match") ||
        !appendf(buf, n, &len, "[Site \"local\"]\n") ||
        !appendf(buf, n, &len, "[Date \"%s\"]\n", date) ||
        !appendf(buf, n, &len, "[Round \"%d\"]\n", g->round) ||
        !appendf(buf, n, &len, "[White \"%s\"]\n", g->white) ||
        !appendf(buf, n, &len, "[Black \"%s\"]\n", g->black) ||
        !appendf(buf, n, &len, "[Result \"%s\"]\n", g->result[0] ? g->result : "*"))
        return -1;
    if (g->termination[0] && !appendf(buf, n, &len, "[Termination \"%s\"]\n", g->termination)) return -1;
    if (g->opening_plies > 0 && !appendf(buf, n, &len, "[OpeningPlies \"%d\"]\n", g->opening_plies)) return -1;
    if (!appendf(buf, n, &len, "\n")) return -1;

    static Position p;
    pos_startpos(&p);
    size_t line_start = len;
    for (int i = 0; i < g->n_moves; i++) {
        char san[16], tok[32];
        move_to_san(&p, g->moves[i], san);
        if (!make_move(&p, g->moves[i])) return -1;
        if (i % 2 == 0) snprintf(tok, sizeof tok, "%d. %s", i / 2 + 1, san);
        else snprintf(tok, sizeof tok, "%s", san);
        size_t tl = strlen(tok);
        /* wrap before the token if it would pass column 80 */
        if (len - line_start + 1 + tl > 80) {
            if (len + 1 > n) return -1;
            buf[len++] = '\n';
            line_start = len;
        } else if (len > line_start) {
            if (len + 1 > n) return -1;
            buf[len++] = ' ';
        }
        if (len + tl > n) return -1;
        memcpy(buf + len, tok, tl);
        len += tl;
    }
    const char *res = g->result[0] ? g->result : "*";
    size_t rl = strlen(res);
    if (len - line_start + 1 + rl > 80 && len > line_start) {
        if (len + 1 > n) return -1;
        buf[len++] = '\n';
    } else if (len > line_start) {
        if (len + 1 > n) return -1;
        buf[len++] = ' ';
    }
    if (len + rl + 3 > n) return -1; /* result, two newlines and the NUL */
    memcpy(buf + len, res, rl);
    len += rl;
    buf[len++] = '\n';
    buf[len++] = '\n';
    buf[len] = 0;
    return (int)len;
}

int pgn_parse_moves(const char *text, Move *out, int max) {
    static Position p;
    pos_startpos(&p);
    int n = 0;
    const char *s = text;
    /* skip tag lines */
    while (*s) {
        if (*s == '[') {
            while (*s && *s != '\n') s++;
        } else if (isspace((unsigned char)*s)) {
            s++;
        } else {
            break;
        }
    }
    char tok[40];
    while (*s) {
        while (*s && isspace((unsigned char)*s)) s++;
        if (!*s) break;
        size_t k = 0;
        while (s[k] && !isspace((unsigned char)s[k]) && k < sizeof tok - 1) {
            tok[k] = s[k];
            k++;
        }
        tok[k] = 0;
        s += k;
        if (strcmp(tok, "1-0") == 0 || strcmp(tok, "0-1") == 0 || strcmp(tok, "1/2-1/2") == 0 || strcmp(tok, "*") == 0) break;
        char *body = tok;
        while (isdigit((unsigned char)*body)) body++;
        if (body != tok && *body == '.') {
            while (*body == '.') body++;
        } else {
            body = tok;
        }
        if (!*body) continue;
        Move legal[MAX_MOVES];
        int nl = gen_legal(&p, legal);
        Move found = MOVE_NONE;
        for (int i = 0; i < nl && found == MOVE_NONE; i++) {
            char san[16], uci[8];
            move_to_san(&p, legal[i], san);
            move_to_uci(legal[i], uci);
            if (strcmp(san, body) == 0 || strcmp(uci, body) == 0) found = legal[i];
        }
        if (found == MOVE_NONE || n >= max) return -1;
        out[n++] = found;
        make_move(&p, found);
    }
    return n;
}

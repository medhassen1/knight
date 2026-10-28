#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "book.h"
#include "eval.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "search.h"
#include "timeman.h"
#include "tt.h"
#include "uci.h"
#include "util.h"

#define DEFAULT_HASH_MB 16

/* The longest command line handled whole. A "position ... moves" line carries
 * about five bytes per ply, so this covers games of several thousand plies; the
 * 64 KiB input buffer below is what bounds a single read. */
#define MAX_LINE 32768

static long opt_move_overhead = DEFAULT_MOVE_OVERHEAD;
static bool opt_ponder;
static bool opt_ownbook;
static char opt_bookfile[256] = "<default>";
static Book *book;
static uint64_t book_rng;

/* (Re)load the book after OwnBook or BookFile changes. */
static void book_reload(void) {
    book_free(book);
    book = NULL;
    if (!opt_ownbook) return;
    char path[700], err[200];
    if (!book_find_default(opt_bookfile, path, sizeof path)) {
        printf("info string no opening book found (looked for %s)\n", opt_bookfile);
        return;
    }
    book = book_load(path, err, sizeof err);
    if (!book) printf("info string %s\n", err);
    else printf("info string opening book %s: %zu entries\n", path, book_size(book));
}

/* Input is read through our own buffer so that a running search can poll for
 * "stop" without losing lines that arrive while it works. */
static char inbuf[1 << 16];
static size_t inlen;
static bool eof_seen;
static bool quit_requested;

static void fill_input(bool block) {
    struct pollfd pfd = {STDIN_FILENO, POLLIN, 0};
    if (poll(&pfd, 1, block ? -1 : 0) <= 0) return;
    if (inlen >= sizeof inbuf - 1) return;
    ssize_t k = read(STDIN_FILENO, inbuf + inlen, sizeof inbuf - 1 - inlen);
    if (k > 0) inlen += (size_t)k;
    else if (k == 0) eof_seen = true;
}

static bool pop_line(char *out, size_t n) {
    char *nl = memchr(inbuf, '\n', inlen);
    size_t len;
    if (nl) {
        len = (size_t)(nl - inbuf);
    } else if ((eof_seen && inlen > 0) || inlen >= sizeof inbuf - 1) {
        /* Either the last line of the stream or an over-long line that filled the buffer. */
        len = inlen;
    } else {
        return false;
    }
    size_t copy = len < n - 1 ? len : n - 1;
    memcpy(out, inbuf, copy);
    out[copy] = 0;
    if (copy > 0 && out[copy - 1] == '\r') out[copy - 1] = 0;
    size_t consumed = nl ? len + 1 : len;
    memmove(inbuf, inbuf + consumed, inlen - consumed);
    inlen -= consumed;
    return true;
}

/* Called from inside the search: act on stop/quit/isready at the head of the queue. */
static void search_poll(void) {
    fill_input(false);
    char line[256];
    for (;;) {
        char *nl = memchr(inbuf, '\n', inlen);
        if (!nl) return;
        size_t len = (size_t)(nl - inbuf);
        if (len >= sizeof line) return;
        memcpy(line, inbuf, len);
        line[len] = 0;
        if (len && line[len - 1] == '\r') line[len - 1] = 0;
        if (strcmp(line, "stop") == 0) {
            pop_line(line, sizeof line);
            search_stop();
        } else if (strcmp(line, "quit") == 0) {
            pop_line(line, sizeof line);
            quit_requested = true;
            search_stop();
        } else if (strcmp(line, "isready") == 0) {
            pop_line(line, sizeof line);
            printf("readyok\n");
            fflush(stdout);
        } else if (strcmp(line, "ponderhit") == 0) {
            pop_line(line, sizeof line);
            search_ponderhit();
        } else {
            return;
        }
    }
}

static char *next_token(char **s) {
    while (**s == ' ' || **s == '\t') (*s)++;
    if (!**s) return NULL;
    char *start = *s;
    while (**s && **s != ' ' && **s != '\t') (*s)++;
    if (**s) *(*s)++ = 0;
    return start;
}

static void cmd_position(Position *p, char *args) {
    char *tok = next_token(&args);
    if (!tok) return;
    if (strcmp(tok, "startpos") == 0) {
        pos_startpos(p);
        tok = next_token(&args);
    } else if (strcmp(tok, "fen") == 0) {
        char fen[128] = "";
        while ((tok = next_token(&args)) && strcmp(tok, "moves") != 0) {
            if (strlen(fen) + strlen(tok) + 2 < sizeof fen) {
                if (fen[0]) strcat(fen, " ");
                strcat(fen, tok);
            }
        }
        if (!pos_set_fen(p, fen)) {
            printf("info string invalid fen\n");
            fflush(stdout);
            pos_startpos(p);
            return;
        }
    } else {
        return;
    }
    if (tok && strcmp(tok, "moves") == 0) {
        while ((tok = next_token(&args))) {
            Move m = parse_uci_move(p, tok);
            if (m == MOVE_NONE || !make_move(p, m)) {
                printf("info string illegal move %s\n", tok);
                break;
            }
        }
        fflush(stdout);
    }
}

/* Parse a whole-token integer; false if the token is not a number. */
static bool parse_long(const char *s, long *out) {
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || *end != 0 || errno == ERANGE) return false;
    *out = v;
    return true;
}

static void cmd_go(Position *p, char *args) {
    Limits lim;
    memset(&lim, 0, sizeof lim);
    lim.overhead = opt_move_overhead;
    long wtime = 0, btime = 0, winc = 0, binc = 0;
    bool have_w = false, have_b = false, bad = false;
    char *tok = next_token(&args);
    while (tok) {
        if (strcmp(tok, "infinite") == 0) {
            lim.infinite = true;
            tok = next_token(&args);
        } else if (strcmp(tok, "ponder") == 0) {
            lim.ponder = true;
            tok = next_token(&args);
        } else if (strcmp(tok, "searchmoves") == 0) {
            /* Moves follow until the first token that is not a legal move. */
            while ((tok = next_token(&args))) {
                Move m = parse_uci_move(p, tok);
                if (m == MOVE_NONE) break;
                if (lim.n_searchmoves < MAX_MOVES) lim.searchmoves[lim.n_searchmoves++] = m;
            }
        } else {
            char *val = next_token(&args);
            if (!val) {
                bad = true;
                break;
            }
            long v;
            if (!parse_long(val, &v)) {
                /* "go depth abc": ignore the pair, keep reading. */
                printf("info string ignoring %s %s\n", tok, val);
                bad = true;
                tok = next_token(&args);
                continue;
            }
            if (strcmp(tok, "depth") == 0) lim.depth = v > 0 ? (int)(v > MAX_PLY ? MAX_PLY : v) : 0;
            else if (strcmp(tok, "movetime") == 0) lim.movetime = v > 0 ? v : 1;
            else if (strcmp(tok, "wtime") == 0) { wtime = v; have_w = true; }
            else if (strcmp(tok, "btime") == 0) { btime = v; have_b = true; }
            else if (strcmp(tok, "winc") == 0) winc = v > 0 ? v : 0;
            else if (strcmp(tok, "binc") == 0) binc = v > 0 ? v : 0;
            else if (strcmp(tok, "movestogo") == 0) lim.moves_to_go = v > 0 ? (int)(v > 1000 ? 1000 : v) : 0;
            else if (strcmp(tok, "nodes") == 0) lim.max_nodes = v > 0 ? (uint64_t)v : 0;
            else if (strcmp(tok, "mate") == 0) lim.mate = v > 0 ? (int)v : 0;
            tok = next_token(&args);
        }
    }
    /* A clock that has run out or gone negative (GUI lag) still means "we are on
     * the clock", so give the search the smallest budget instead of none. */
    bool have_clock = p->side == WHITE ? have_w : have_b;
    lim.time_left = p->side == WHITE ? wtime : btime;
    if (have_clock && lim.time_left < 1) lim.time_left = 1;
    lim.inc = p->side == WHITE ? winc : binc;

    /* "go" alone means search until stopped, but a go command whose limits were
     * all malformed is a mistake, not a request to run forever. */
    bool limited = lim.depth || lim.movetime || lim.time_left || lim.max_nodes || lim.mate || lim.infinite || lim.ponder;
    if (bad && !limited) {
        printf("info string malformed go command; searching for one second\n");
        lim.movetime = 1000;
    }

    if (book && !lim.infinite && !lim.ponder && lim.n_searchmoves == 0) {
        if (book_rng == 0) book_rng = (uint64_t)now_ms() | 1;
        Move bm = book_pick(book, p, &book_rng);
        if (bm != MOVE_NONE) {
            char san[16], uci[8];
            move_to_san(p, bm, san);
            move_to_uci(bm, uci);
            printf("info string book move %s\n", san);
            printf("bestmove %s\n", uci);
            fflush(stdout);
            return;
        }
    }

    SearchResult r = search_run(p, &lim, true);
    char mv[8];
    move_to_uci(r.best, mv);
    if (opt_ponder && r.ponder != MOVE_NONE) {
        char pv[8];
        move_to_uci(r.ponder, pv);
        printf("bestmove %s ponder %s\n", mv, pv);
    } else {
        printf("bestmove %s\n", mv);
    }
    fflush(stdout);
}

static void cmd_setoption(char *args) {
    char *tok = next_token(&args);
    if (!tok || strcmp(tok, "name") != 0) return;
    char name[64] = "";
    while ((tok = next_token(&args)) && strcmp(tok, "value") != 0) {
        if (strlen(name) + strlen(tok) + 2 < sizeof name) {
            if (name[0]) strcat(name, " ");
            strcat(name, tok);
        }
    }
    char *value = tok ? next_token(&args) : NULL;
    if (strcmp(name, "Threads") == 0) {
        /* The engine is single threaded; accept the option so GUIs that always send it are happy. */
        printf("info string Threads is accepted but this engine searches with one thread\n");
        return;
    }
    if (strcmp(name, "Clear Hash") == 0) {
        tt_clear();
        return;
    }
    if (strcmp(name, "Move Overhead") == 0 && value) {
        long ms;
        if (parse_long(value, &ms)) opt_move_overhead = ms < 0 ? 0 : (ms > 5000 ? 5000 : ms);
        return;
    }
    if (strcmp(name, "Time Feedback") == 0 && value) {
        if (strcmp(value, "off") == 0) timeman_set_feedback(TM_FEEDBACK_OFF);
        else if (strcmp(value, "stretch") == 0) timeman_set_feedback(TM_FEEDBACK_STRETCH);
        else if (strcmp(value, "full") == 0) timeman_set_feedback(TM_FEEDBACK_FULL);
        else printf("info string Time Feedback must be off, stretch or full\n");
        return;
    }
    if (strcmp(name, "Ponder") == 0 && value) {
        opt_ponder = strcmp(value, "true") == 0;
        return;
    }
    if (strcmp(name, "EvalWeights") == 0 && value) {
        EvalWeights w;
        char err[200] = "";
        if (strcmp(value, "shipped") == 0 || strcmp(value, "<default>") == 0) eval_weights_shipped(&w);
        else if (strcmp(value, "neutral") == 0) eval_weights_default(&w);
        else if (!eval_weights_load(value, &w, err, sizeof err)) {
            printf("info string %s\n", err);
            return;
        }
        eval_set_weights(&w);
        return;
    }
    if (strcmp(name, "OwnBook") == 0 && value) {
        opt_ownbook = strcmp(value, "true") == 0;
        book_reload();
        return;
    }
    if (strcmp(name, "BookFile") == 0 && value) {
        snprintf(opt_bookfile, sizeof opt_bookfile, "%s", value);
        book_reload();
        return;
    }
    if (strcmp(name, "Book Seed") == 0 && value) {
        long seed;
        if (parse_long(value, &seed)) book_rng = seed > 0 ? (uint64_t)seed : 0;
        return;
    }
    if (strcmp(name, "Hash") == 0 && value) {
        long mb = 0;
        if (!parse_long(value, &mb)) return;
        if (mb < 1) mb = 1;
        if (mb > 4096) mb = 4096;
        tt_resize((size_t)mb);
    }
}

static void handle_line(Position *p, char *line) {
    char *rest = line;
    char *cmd = next_token(&rest);
    if (!cmd) return;
    if (strcmp(cmd, "uci") == 0) {
        printf("id name %s %s\nid author %s\n", ENGINE_NAME, ENGINE_VERSION, ENGINE_AUTHOR);
        printf("option name Hash type spin default %d min 1 max 4096\n", DEFAULT_HASH_MB);
        printf("option name Threads type spin default 1 min 1 max 64\n");
        printf("option name Clear Hash type button\n");
        printf("option name Move Overhead type spin default %d min 0 max 5000\n", DEFAULT_MOVE_OVERHEAD);
        printf("option name Ponder type check default false\n");
        printf("option name Time Feedback type combo default stretch var off var stretch var full\n");
        printf("option name EvalWeights type string default shipped\n");
        printf("option name OwnBook type check default false\n");
        printf("option name BookFile type string default <default>\n");
        printf("option name Book Seed type spin default 0 min 0 max 2147483647\n");
        printf("uciok\n");
    } else if (strcmp(cmd, "isready") == 0) {
        printf("readyok\n");
    } else if (strcmp(cmd, "ucinewgame") == 0) {
        tt_clear();
        search_reset();
        pos_startpos(p);
    } else if (strcmp(cmd, "position") == 0) {
        cmd_position(p, rest);
    } else if (strcmp(cmd, "go") == 0) {
        cmd_go(p, rest);
    } else if (strcmp(cmd, "setoption") == 0) {
        cmd_setoption(rest);
    } else if (strcmp(cmd, "d") == 0) {
        pos_print(p, stdout);
    } else if (strcmp(cmd, "eval") == 0) {
        EvalTrace trace;
        evaluate_trace(p, &trace);
        eval_print_trace(&trace, stdout);
    } else if (strcmp(cmd, "quit") == 0) {
        quit_requested = true;
    }
    fflush(stdout);
}

void uci_loop(void) {
    static Position pos;
    pos_startpos(&pos);
    if (!tt_resize(DEFAULT_HASH_MB)) fprintf(stderr, "warning: could not allocate hash table\n");
    search_poll_hook = search_poll;
    char line[MAX_LINE];
    while (!quit_requested) {
        if (pop_line(line, sizeof line)) {
            handle_line(&pos, line);
        } else if (eof_seen) {
            break;
        } else {
            fill_input(true);
        }
    }
    search_poll_hook = NULL;
}

#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "match.h"
#include "movegen.h"
#include "notation.h"
#include "openings.h"
#include "search.h"
#include "tt.h"

MatchConfig match_default_config(void) {
    MatchConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.a_feat = cfg.b_feat = SF_DEFAULT;
    eval_weights_default(&cfg.a_weights);
    eval_weights_default(&cfg.b_weights);
    cfg.a = EVAL_FULL;
    cfg.b = EVAL_CLASSIC;
    cfg.games = 48;
    cfg.depth = 5;
    cfg.max_plies = 200;
    cfg.random_plies = 2;
    cfg.seed = 1;
    cfg.concurrency = 1;
    cfg.sprt = (SprtConfig){0.0, 5.0, 0.05, 0.05};
    cfg.sprt_min_games = 20;
    return cfg;
}

double elo_from_score(double score) {
    if (score <= 0.0) return -800.0;
    if (score >= 1.0) return 800.0;
    double elo = -400.0 * log10(1.0 / score - 1.0);
    if (elo > 800.0) elo = 800.0;
    if (elo < -800.0) elo = -800.0;
    return elo;
}

void match_summarize(MatchResult *r) {
    r->games = r->wins + r->draws + r->losses;
    r->verdict = SPRT_CONTINUE;
    r->llr = 0.0;
    if (r->games == 0) {
        r->score = 0.5;
        r->elo = r->elo_low = r->elo_high = 0.0;
        return;
    }
    double n = r->games;
    r->score = (r->wins + r->draws / 2.0) / n;
    double var = (r->wins * pow(1.0 - r->score, 2) + r->draws * pow(0.5 - r->score, 2) + r->losses * pow(r->score, 2)) / n;
    double se = sqrt(var / n);
    r->elo = elo_from_score(r->score);
    r->elo_low = elo_from_score(r->score - 1.96 * se);
    r->elo_high = elo_from_score(r->score + 1.96 * se);
}

static void record_finish(PgnGame *rec, GameOutcome o, bool a_is_white, const char *reason) {
    if (!rec) return;
    const char *res = o == GAME_DRAW ? "1/2-1/2" : ((o == GAME_A_WINS) == a_is_white ? "1-0" : "0-1");
    snprintf(rec->result, sizeof rec->result, "%s", res);
    snprintf(rec->termination, sizeof rec->termination, "%s", reason);
}

static GameOutcome play_game_inner(const Position *start, bool a_is_white, const MatchConfig *cfg, char *reason, size_t reason_len, FILE *moves_out, PgnGame *record) {
    static Position pos;
    pos = *start;
    if (record) {
        memset(record, 0, sizeof *record);
        record->opening_plies = start->ply < PGN_MAX_MOVES ? start->ply : PGN_MAX_MOVES;
        for (int i = 0; i < record->opening_plies; i++) record->moves[record->n_moves++] = start->hist[i].move;
        snprintf(record->white, sizeof record->white, "Knight %s", a_is_white ? "A" : "B");
        snprintf(record->black, sizeof record->black, "Knight %s", a_is_white ? "B" : "A");
    }
    tt_clear();
    search_reset();
    int streak = 0, streak_side = -1; /* consecutive plies where one colour is clearly winning */
    for (int ply = 0; ply < cfg->max_plies; ply++) {
        Move legal[MAX_MOVES];
        if (gen_legal(&pos, legal) == 0) {
            if (!in_check(&pos)) {
                snprintf(reason, reason_len, "stalemate");
                return GAME_DRAW;
            }
            snprintf(reason, reason_len, "checkmate");
            bool white_won = pos.side == BLACK;
            return white_won == a_is_white ? GAME_A_WINS : GAME_B_WINS;
        }
        if (is_draw(&pos)) {
            snprintf(reason, reason_len, "draw by rule");
            return GAME_DRAW;
        }
        bool a_to_move = (pos.side == WHITE) == a_is_white;
        eval_set_mode(a_to_move ? cfg->a : cfg->b);
        eval_set_disabled_terms(a_to_move ? cfg->a_off : cfg->b_off);
        eval_set_weights(a_to_move ? &cfg->a_weights : &cfg->b_weights);
        unsigned saved_features = search_features();
        search_set_features(a_to_move ? cfg->a_feat : cfg->b_feat);
        /* The two players use different evaluations, so scores one stored must
         * not be read back by the other. */
        tt_clear();
        search_reset();
        Limits lim;
        memset(&lim, 0, sizeof lim);
        lim.depth = cfg->depth;
        lim.max_nodes = cfg->nodes;
        lim.movetime = cfg->movetime;
        SearchResult r = search_run(&pos, &lim, false);
        eval_set_mode(EVAL_FULL);
        eval_set_disabled_terms(0);
        EvalWeights restore;
        eval_weights_default(&restore);
        eval_set_weights(&restore);
        search_set_features(saved_features);
        if (moves_out) {
            char san[16];
            move_to_san(&pos, r.best, san);
            if (pos.side == WHITE) fprintf(moves_out, "%d. ", pos.fullmove);
            fprintf(moves_out, "%s ", san);
        }
        if (r.best == MOVE_NONE || !make_move(&pos, r.best)) {
            snprintf(reason, reason_len, "engine failed to move");
            return GAME_DRAW;
        }
        if (record && record->n_moves < PGN_MAX_MOVES) record->moves[record->n_moves++] = r.best;
        int white_score = pos.side == BLACK ? r.score : -r.score; /* r.score was for the mover */
        int leader = white_score >= ADJUDICATE_SCORE ? WHITE : white_score <= -ADJUDICATE_SCORE ? BLACK : -1;
        if (leader >= 0 && leader == streak_side) streak++;
        else streak = leader >= 0 ? 1 : 0;
        streak_side = leader;
        if (streak >= ADJUDICATE_PLIES) {
            snprintf(reason, reason_len, "adjudicated");
            return (leader == WHITE) == a_is_white ? GAME_A_WINS : GAME_B_WINS;
        }
    }
    snprintf(reason, reason_len, "move limit");
    return GAME_DRAW;
}

GameOutcome play_match_game(const Position *start, bool a_is_white, const MatchConfig *cfg, char *reason, size_t reason_len, FILE *moves_out, PgnGame *record) {
    GameOutcome o = play_game_inner(start, a_is_white, cfg, reason, reason_len, moves_out, record);
    record_finish(record, o, a_is_white, reason);
    return o;
}

/* Play `count` seeded random legal moves so repeated openings still give different games. */
static void randomize_opening(Position *p, int count, uint64_t seed) {
    uint64_t x = seed * 0x9E3779B97F4A7C15ULL + 0x1234567ULL;
    for (int i = 0; i < count; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        Move legal[MAX_MOVES];
        int n = gen_legal(p, legal);
        if (n == 0 || is_draw(p)) return;
        if (!make_move(p, legal[x % (uint64_t)n])) return;
    }
}

bool match_start_position(const MatchConfig *cfg, int game, Position *out) {
    int pair = game / 2;
    if (!opening_position(out, pair % opening_count())) return false;
    randomize_opening(out, cfg->random_plies, cfg->seed * 1000003ULL + (uint64_t)pair);
    return true;
}

static const char *mode_name(EvalMode m) { return m == EVAL_FULL ? "full" : "classic"; }

/* Player names for engine matches, filled in before any worker starts. */
static char duel_name_a[64], duel_name_b[64];

static bool is_duel(const MatchConfig *cfg) { return cfg->engine_a && cfg->engine_b; }

static const char *player_name(const MatchConfig *cfg, bool is_a) {
    if (is_duel(cfg)) return is_a ? duel_name_a : duel_name_b;
    return mode_name(is_a ? cfg->a : cfg->b);
}

/* A finished game as sent from a worker to the parent. */
typedef struct {
    int32_t game;
    int32_t outcome;
    int32_t a_white;
    char reason[32];
    uint32_t pgn_len;
} WireMsg;

#define PGN_BUF_BYTES 16384

/* Play game number g completely. The PGN text goes to pgn (NUL terminated). */
static void play_one(const MatchConfig *cfg, int g, WireMsg *msg, char *pgn, size_t pgn_cap) {
    memset(msg, 0, sizeof *msg);
    msg->game = g;
    bool a_white = g % 2 == 0;
    msg->a_white = a_white;
    Position start;
    static PgnGame rec;
    if (!match_start_position(cfg, g, &start)) {
        msg->outcome = GAME_DRAW;
        snprintf(msg->reason, sizeof msg->reason, "no opening");
        pgn[0] = 0;
        return;
    }
    FILE *moves = (cfg->print_moves && cfg->concurrency <= 1 && !is_duel(cfg)) ? stdout : NULL;
    if (moves) fprintf(moves, "\n[game %d] ", g + 1);
    GameOutcome o = is_duel(cfg) ? duel_play_game(&start, a_white, cfg, msg->reason, sizeof msg->reason, &rec)
                                 : play_match_game(&start, a_white, cfg, msg->reason, sizeof msg->reason, moves, &rec);
    if (moves) fprintf(moves, "\n");
    msg->outcome = o;
    rec.round = g + 1;
    pgn_today(rec.date, sizeof rec.date);
    snprintf(rec.event, sizeof rec.event, "Knight match %.18s vs %.18s", player_name(cfg, true), player_name(cfg, false));
    int n = pgn_format(&rec, pgn, pgn_cap);
    if (n < 0) pgn[0] = 0;
}

typedef struct {
    MatchResult res;
    FILE *out;
    FILE *pgn;
    const MatchConfig *cfg;
    bool decided;
} Tally;

/* Record one finished game; prints its line and checks the SPRT. */
static void tally_game(Tally *t, const WireMsg *m, const char *pgn) {
    const MatchConfig *cfg = t->cfg;
    if (m->outcome == GAME_A_WINS) t->res.wins++;
    else if (m->outcome == GAME_B_WINS) t->res.losses++;
    else t->res.draws++;
    int opening = (m->game / 2) % opening_count();
    fprintf(t->out, "%4d  %-8s %-34s %-6s %s\n", m->game + 1, m->a_white ? "white" : "black", opening_line(opening),
            m->outcome == GAME_A_WINS ? "A" : m->outcome == GAME_B_WINS ? "B" : "draw", m->reason);
    if (t->pgn && pgn[0]) {
        fputs(pgn, t->pgn);
        fflush(t->pgn);
    }
    if (cfg->use_sprt && !t->decided) {
        double llr;
        SprtVerdict v = sprt_check(&cfg->sprt, t->res.wins, t->res.draws, t->res.losses, &llr);
        t->res.llr = llr;
        if (v != SPRT_CONTINUE && t->res.wins + t->res.draws + t->res.losses >= cfg->sprt_min_games) {
            t->res.verdict = v;
            t->decided = true;
        }
    }
    fflush(t->out);
}

static bool read_full(int fd, void *buf, size_t n) {
    uint8_t *p = buf;
    while (n > 0) {
        ssize_t k = read(fd, p, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return false;
        p += k;
        n -= (size_t)k;
    }
    return true;
}

static bool write_full(int fd, const void *buf, size_t n) {
    const uint8_t *p = buf;
    while (n > 0) {
        ssize_t k = write(fd, p, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return false;
        p += k;
        n -= (size_t)k;
    }
    return true;
}

static void worker_on_term(int sig) {
    (void)sig;
    duel_kill_all(); /* do not leave engine processes behind */
    _exit(0);
}

/* Worker w plays the pairs w, w+N, w+2N, ... and reports each game down fd. */
static void worker_main(const MatchConfig *cfg, int w, int fd) {
    static char pgn[PGN_BUF_BYTES];
    signal(SIGTERM, worker_on_term);
    for (int pair = w; 2 * pair < cfg->games; pair += cfg->concurrency) {
        for (int k = 0; k < 2; k++) {
            int g = 2 * pair + k;
            if (g >= cfg->games) break;
            WireMsg msg;
            play_one(cfg, g, &msg, pgn, sizeof pgn);
            msg.pgn_len = (uint32_t)strlen(pgn);
            if (!write_full(fd, &msg, sizeof msg) || !write_full(fd, pgn, msg.pgn_len)) {
                duel_shutdown();
                _exit(1);
            }
        }
    }
    duel_shutdown();
    _exit(0);
}

static void run_concurrent(const MatchConfig *cfg, Tally *t) {
    int n = cfg->concurrency;
    int fds[64];
    pid_t pids[64];
    int open_fds = 0;
    fflush(NULL);
    for (int w = 0; w < n; w++) {
        int pipefd[2];
        if (pipe(pipefd) != 0) {
            fds[w] = -1;
            pids[w] = -1;
            continue;
        }
        pid_t pid = fork();
        if (pid == 0) {
            close(pipefd[0]);
            for (int j = 0; j < w; j++)
                if (fds[j] >= 0) close(fds[j]);
            worker_main(cfg, w, pipefd[1]);
        }
        close(pipefd[1]);
        fds[w] = pid > 0 ? pipefd[0] : -1;
        pids[w] = pid;
        if (pid > 0) open_fds++;
        else close(pipefd[0]);
    }
    static char pgn[PGN_BUF_BYTES];
    while (open_fds > 0 && !t->decided) {
        struct pollfd pf[64];
        int idx[64], np = 0;
        for (int w = 0; w < n; w++)
            if (fds[w] >= 0) {
                pf[np] = (struct pollfd){fds[w], POLLIN, 0};
                idx[np++] = w;
            }
        if (poll(pf, (nfds_t)np, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < np && !t->decided; i++) {
            if (!(pf[i].revents & (POLLIN | POLLHUP))) continue;
            int w = idx[i];
            WireMsg msg;
            if (!read_full(fds[w], &msg, sizeof msg) || msg.pgn_len >= sizeof pgn || !read_full(fds[w], pgn, msg.pgn_len)) {
                close(fds[w]);
                fds[w] = -1;
                open_fds--;
                continue;
            }
            pgn[msg.pgn_len] = 0;
            tally_game(t, &msg, pgn);
        }
    }
    for (int w = 0; w < n; w++) {
        if (pids[w] > 0) {
            if (fds[w] >= 0) {
                kill(pids[w], SIGTERM);
                close(fds[w]);
            }
            waitpid(pids[w], NULL, 0);
        }
    }
}

MatchResult run_match(const MatchConfig *cfg, FILE *out) {
    Tally t;
    memset(&t, 0, sizeof t);
    t.out = out;
    t.cfg = cfg;
    if (tt_entries() == 0) tt_resize(16);
    if (cfg->pgn_path) {
        t.pgn = fopen(cfg->pgn_path, "w");
        if (!t.pgn) fprintf(out, "warning: cannot write %s: %s\n", cfg->pgn_path, strerror(errno));
    }
    if (is_duel(cfg)) {
        char err[200] = "";
        if (!duel_preflight(cfg, duel_name_a, duel_name_b, sizeof duel_name_a, err, sizeof err)) {
            fprintf(out, "error: %s\n", err);
            if (t.pgn) fclose(t.pgn);
            MatchResult none;
            memset(&none, 0, sizeof none);
            match_summarize(&none);
            return none;
        }
    }
    fprintf(out, "match: %s vs %s, ", player_name(cfg, true), player_name(cfg, false));
    if (cfg->depth) fprintf(out, "depth %d, ", cfg->depth);
    if (cfg->nodes) fprintf(out, "%llu nodes, ", (unsigned long long)cfg->nodes);
    if (cfg->movetime) fprintf(out, "%ld ms/move, ", cfg->movetime);
    if (cfg->tc_base_ms) fprintf(out, "clock %.1f+%.2f s, ", cfg->tc_base_ms / 1000.0, cfg->tc_inc_ms / 1000.0);
    fprintf(out, "%d games", cfg->games);
    if (cfg->concurrency > 1) fprintf(out, ", %d at a time", cfg->concurrency);
    fprintf(out, "\n");
    if (cfg->use_sprt) {
        double lo, hi;
        sprt_bounds(cfg->sprt.alpha, cfg->sprt.beta, &lo, &hi);
        fprintf(out, "SPRT: H0 elo %+.1f, H1 elo %+.1f, alpha %.3f, beta %.3f, LLR bounds [%.2f, %.2f], at least %d games\n", cfg->sprt.elo0,
                cfg->sprt.elo1, cfg->sprt.alpha, cfg->sprt.beta, lo, hi, cfg->sprt_min_games);
    }
    for (int side = 0; side < 2; side++) {
        unsigned off = side ? cfg->b_off : cfg->a_off;
        if (!off) continue;
        fprintf(out, "%s without:", side ? "B" : "A");
        for (int k = 0; k <= TERM_COUNT; k++)
            if (off & (1u << k)) fprintf(out, " %s", k == TERM_COUNT ? "scale" : eval_term_short_name(k));
        fprintf(out, "\n");
    }
    for (int side = 0; side < 2; side++) {
        const EvalWeights *w = side ? &cfg->b_weights : &cfg->a_weights;
        if (eval_weights_are_default(w)) continue;
        fprintf(out, "%s evaluation weights:", side ? "B" : "A");
        for (int k = 0; k < TERM_COUNT; k++)
            if (w->mg[k] != 100 || w->eg[k] != 100) fprintf(out, " %s %d/%d", eval_term_short_name(k), w->mg[k], w->eg[k]);
        fprintf(out, "\n");
    }
    for (int side = 0; side < 2; side++) {
        unsigned feat = side ? cfg->b_feat : cfg->a_feat;
        if (feat == SF_DEFAULT) continue;
        fprintf(out, "%s search features:", side ? "B" : "A");
        if (!feat) fprintf(out, " none");
        for (int f = 0; f < SF_COUNT; f++)
            if (feat & (1u << f)) fprintf(out, " %s", search_feature_name(f));
        fprintf(out, "\n");
    }
    fprintf(out, "\n");
    fprintf(out, "%4s  %-8s %-34s %-6s %s\n", "game", "A plays", "opening", "result", "ended by");

    if (cfg->concurrency > 1) {
        run_concurrent(cfg, &t);
    } else {
        static char pgn[PGN_BUF_BYTES];
        for (int g = 0; g < cfg->games && !t.decided; g++) {
            WireMsg msg;
            play_one(cfg, g, &msg, pgn, sizeof pgn);
            tally_game(&t, &msg, pgn);
        }
        duel_shutdown();
    }
    if (t.pgn) fclose(t.pgn);

    MatchResult res = t.res;
    match_summarize(&res);
    res.verdict = t.res.verdict;
    res.llr = t.res.llr;
    fprintf(out, "\n%-8s %5s %5s %5s %7s %9s %s\n", "", "wins", "draws", "losses", "score", "elo", "95% interval");
    fprintf(out, "%-8.8s %5d %5d %5d %6.1f%% %+9.0f [%+.0f, %+.0f]\n", player_name(cfg, true), res.wins, res.draws, res.losses,
            res.score * 100.0, res.elo, res.elo_low, res.elo_high);
    if (cfg->use_sprt) {
        double lo, hi;
        sprt_bounds(cfg->sprt.alpha, cfg->sprt.beta, &lo, &hi);
        const char *what = res.verdict == SPRT_ACCEPT_H1 ? "H1 accepted" : res.verdict == SPRT_ACCEPT_H0 ? "H0 accepted" : "no decision";
        if (res.verdict == SPRT_CONTINUE) res.llr = sprt_llr(res.wins, res.draws, res.losses, cfg->sprt.elo0, cfg->sprt.elo1);
        fprintf(out, "SPRT: %s after %d games (LLR %.2f, bounds [%.2f, %.2f])\n", what, res.games, res.llr, lo, hi);
    }
    return res;
}

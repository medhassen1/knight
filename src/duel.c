#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "movegen.h"
#include "match.h"
#include "notation.h"
#include "uciclient.h"
#include "util.h"

/* The two engine processes of this process (a match worker has its own pair). */
static UciEngine engine[2];
static bool running[2];
static const char *started_with[2];

static bool start_engine(int which, const MatchConfig *cfg, char *err, size_t err_len) {
    const char *cmd = which == 0 ? cfg->engine_a : cfg->engine_b;
    if (running[which] && started_with[which] == cmd) return true;
    if (running[which]) {
        uci_engine_stop(&engine[which]);
        running[which] = false;
    }
    if (!uci_engine_start(&engine[which], cmd, err, err_len)) return false;
    const char *const *opts = which == 0 ? cfg->options_a : cfg->options_b;
    int n = which == 0 ? cfg->n_options_a : cfg->n_options_b;
    for (int i = 0; i < n; i++) {
        char name[128], *eq;
        snprintf(name, sizeof name, "%s", opts[i]);
        eq = strchr(name, '=');
        if (!eq) {
            snprintf(err, err_len, "option '%s' must look like Name=Value", opts[i]);
            uci_engine_stop(&engine[which]);
            return false;
        }
        *eq = 0;
        uci_engine_setoption(&engine[which], name, eq + 1);
    }
    if (!uci_engine_ready(&engine[which], 10000)) {
        snprintf(err, err_len, "'%s' did not answer isready", cmd);
        uci_engine_stop(&engine[which]);
        return false;
    }
    running[which] = true;
    started_with[which] = cmd;
    return true;
}

bool duel_preflight(const MatchConfig *cfg, char *name_a, char *name_b, size_t name_len, char *err, size_t err_len) {
    for (int w = 0; w < 2; w++) {
        if (!start_engine(w, cfg, err, err_len)) {
            duel_shutdown();
            return false;
        }
    }
    snprintf(name_a, name_len, "%s", engine[0].name);
    snprintf(name_b, name_len, "%s", engine[1].name);
    duel_shutdown();
    return true;
}

void duel_shutdown(void) {
    for (int w = 0; w < 2; w++) {
        if (running[w]) uci_engine_stop(&engine[w]);
        running[w] = false;
        started_with[w] = NULL;
    }
}

void duel_kill_all(void) {
    for (int w = 0; w < 2; w++)
        if (running[w] && engine[w].pid > 0) kill(engine[w].pid, SIGKILL);
}

static void finish(PgnGame *rec, GameOutcome o, bool a_is_white, const char *reason) {
    if (!rec) return;
    const char *res = o == GAME_DRAW ? "1/2-1/2" : ((o == GAME_A_WINS) == a_is_white ? "1-0" : "0-1");
    snprintf(rec->result, sizeof rec->result, "%s", res);
    snprintf(rec->termination, sizeof rec->termination, "%s", reason);
}

GameOutcome duel_play_game(const Position *start, bool a_is_white, const MatchConfig *cfg, char *reason, size_t reason_len, PgnGame *rec) {
    static Position pos;
    pos = *start;
    char err[200];
    for (int w = 0; w < 2; w++) {
        if (!start_engine(w, cfg, err, sizeof err)) {
            snprintf(reason, reason_len, "engine failed to start");
            finish(rec, GAME_DRAW, a_is_white, reason);
            return GAME_DRAW;
        }
        uci_engine_new_game(&engine[w]);
    }
    if (rec) {
        memset(rec, 0, sizeof *rec);
        rec->opening_plies = start->ply < PGN_MAX_MOVES ? start->ply : PGN_MAX_MOVES;
        for (int i = 0; i < rec->opening_plies; i++) rec->moves[rec->n_moves++] = start->hist[i].move;
        snprintf(rec->white, sizeof rec->white, "%.40s (%s)", engine[a_is_white ? 0 : 1].name, a_is_white ? "A" : "B");
        snprintf(rec->black, sizeof rec->black, "%.40s (%s)", engine[a_is_white ? 1 : 0].name, a_is_white ? "B" : "A");
    }

    static char moves[16384];
    moves[0] = 0;
    size_t mlen = 0;
    for (int i = 0; i < start->ply; i++) {
        char uci[8];
        move_to_uci(start->hist[i].move, uci);
        mlen += (size_t)snprintf(moves + mlen, sizeof moves - mlen, "%s%s", mlen ? " " : "", uci);
    }

    long clock_ms[2] = {cfg->tc_base_ms, cfg->tc_base_ms}; /* indexed by colour */
    int streak = 0, streak_side = -1;
    GameOutcome outcome = GAME_DRAW;
    snprintf(reason, reason_len, "move limit");
    for (int ply = start->ply; ply < cfg->max_plies; ply++) {
        Move legal[MAX_MOVES];
        if (gen_legal(&pos, legal) == 0) {
            if (!in_check(&pos)) {
                snprintf(reason, reason_len, "stalemate");
                outcome = GAME_DRAW;
            } else {
                snprintf(reason, reason_len, "checkmate");
                outcome = ((pos.side == BLACK) == a_is_white) ? GAME_A_WINS : GAME_B_WINS;
            }
            goto done;
        }
        if (is_draw(&pos)) {
            snprintf(reason, reason_len, "draw by rule");
            outcome = GAME_DRAW;
            goto done;
        }
        bool a_moves = (pos.side == WHITE) == a_is_white;
        int who = a_moves ? 0 : 1;
        GameOutcome mover_loses = a_moves ? GAME_B_WINS : GAME_A_WINS;

        UciGo go;
        memset(&go, 0, sizeof go);
        long timeout;
        if (cfg->tc_base_ms > 0) {
            go.wtime = clock_ms[WHITE];
            go.btime = clock_ms[BLACK];
            go.winc = go.binc = cfg->tc_inc_ms;
            timeout = clock_ms[pos.side] + 1000;
        } else {
            go.movetime = cfg->movetime;
            go.depth = cfg->depth;
            go.nodes = cfg->nodes;
            timeout = cfg->movetime > 0 ? cfg->movetime + (cfg->timeout_slack_ms ? cfg->timeout_slack_ms : 3000) : 120000;
        }
        char best[16];
        int score = 0;
        long t0 = now_ms();
        if (!uci_engine_search(&engine[who], moves, &go, timeout, best, sizeof best, &score, err, sizeof err)) {
            snprintf(reason, reason_len, "engine failure");
            outcome = mover_loses;
            uci_engine_stop(&engine[who]); /* restart it for the next game */
            running[who] = false;
            goto done;
        }
        long used = now_ms() - t0;
        if (cfg->tc_base_ms > 0) {
            clock_ms[pos.side] -= used;
            if (clock_ms[pos.side] <= 0) {
                snprintf(reason, reason_len, "time forfeit");
                outcome = mover_loses;
                goto done;
            }
            clock_ms[pos.side] += cfg->tc_inc_ms;
        }
        Move m = parse_uci_move(&pos, best);
        if (m == MOVE_NONE || !make_move(&pos, m)) {
            snprintf(reason, reason_len, "illegal move");
            outcome = mover_loses;
            goto done;
        }
        if (rec && rec->n_moves < PGN_MAX_MOVES) rec->moves[rec->n_moves++] = m;
        size_t room = sizeof moves - mlen;
        mlen += (size_t)snprintf(moves + mlen, room, "%s%s", mlen ? " " : "", best);

        int white_score = pos.side == BLACK ? score : -score; /* the score was for the engine that moved */
        int leader = white_score >= ADJUDICATE_SCORE ? WHITE : white_score <= -ADJUDICATE_SCORE ? BLACK : -1;
        if (leader >= 0 && leader == streak_side) streak++;
        else streak = leader >= 0 ? 1 : 0;
        streak_side = leader;
        if (streak >= ADJUDICATE_PLIES) {
            snprintf(reason, reason_len, "adjudicated");
            outcome = (leader == WHITE) == a_is_white ? GAME_A_WINS : GAME_B_WINS;
            goto done;
        }
    }
done:
    finish(rec, outcome, a_is_white, reason);
    return outcome;
}

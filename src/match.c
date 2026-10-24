#include <math.h>
#include <stdlib.h>
#include <string.h>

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
    cfg.a = EVAL_FULL;
    cfg.b = EVAL_CLASSIC;
    cfg.games = 48;
    cfg.depth = 5;
    cfg.max_plies = 200;
    cfg.random_plies = 2;
    cfg.seed = 1;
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

/* Winning scores this large for this many plies in a row end the game early. */
#define ADJUDICATE_SCORE 900
#define ADJUDICATE_PLIES 6

GameOutcome play_match_game(const Position *start, bool a_is_white, const MatchConfig *cfg, char *reason, size_t reason_len, FILE *moves_out) {
    static Position pos;
    pos = *start;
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

MatchResult run_match(const MatchConfig *cfg, FILE *out) {
    MatchResult res;
    memset(&res, 0, sizeof res);
    if (tt_entries() == 0) tt_resize(16);
    fprintf(out, "match: %s vs %s, ", mode_name(cfg->a), mode_name(cfg->b));
    if (cfg->depth) fprintf(out, "depth %d, ", cfg->depth);
    if (cfg->nodes) fprintf(out, "%llu nodes, ", (unsigned long long)cfg->nodes);
    if (cfg->movetime) fprintf(out, "%ld ms/move, ", cfg->movetime);
    fprintf(out, "%d games\n", cfg->games);
    for (int side = 0; side < 2; side++) {
        unsigned off = side ? cfg->b_off : cfg->a_off;
        if (!off) continue;
        fprintf(out, "%s without:", side ? "B" : "A");
        for (int t = 0; t <= TERM_COUNT; t++)
            if (off & (1u << t)) fprintf(out, " %s", t == TERM_COUNT ? "scale" : eval_term_short_name(t));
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

    for (int g = 0; g < cfg->games; g++) {
        int opening = (g / 2) % opening_count();
        bool a_white = g % 2 == 0;
        Position start;
        if (!match_start_position(cfg, g, &start)) continue;
        char reason[32];
        FILE *moves = cfg->print_moves ? out : NULL;
        if (moves) fprintf(out, "\n[game %d] ", g + 1);
        GameOutcome o = play_match_game(&start, a_white, cfg, reason, sizeof reason, moves);
        if (moves) fprintf(out, "\n");
        if (o == GAME_A_WINS) res.wins++;
        else if (o == GAME_B_WINS) res.losses++;
        else res.draws++;
        fprintf(out, "%4d  %-8s %-34s %-6s %s\n", g + 1, a_white ? "white" : "black", opening_line(opening),
                o == GAME_A_WINS ? "A" : o == GAME_B_WINS ? "B" : "draw", reason);
        fflush(out);
    }
    match_summarize(&res);
    fprintf(out, "\n%-8s %5s %5s %5s %7s %9s %s\n", "", "wins", "draws", "losses", "score", "elo", "95% interval");
    fprintf(out, "%-8s %5d %5d %5d %6.1f%% %+9.0f [%+.0f, %+.0f]\n", mode_name(cfg->a), res.wins, res.draws, res.losses,
            res.score * 100.0, res.elo, res.elo_low, res.elo_high);
    return res;
}

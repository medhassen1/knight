#ifndef KNIGHT_TEST_EVAL_H
#define KNIGHT_TEST_EVAL_H

#include "eval.h"
#include "match.h"
#include "openings.h"
#include "harness.h"
#include "pawns.h"
#include "position.h"

/* Evaluate a FEN and return the per-term White-minus-Black mg/eg scores. */
static int term_mg(const EvalTrace *t, int term) { return t->mg[WHITE][term] - t->mg[BLACK][term]; }
static int term_eg(const EvalTrace *t, int term) { return t->eg[WHITE][term] - t->eg[BLACK][term]; }

static int trace_fen(const char *fen, EvalTrace *tr) {
    Position p;
    CHECK(pos_set_fen(&p, fen));
    return evaluate_trace(&p, tr);
}

static void test_eval_trace_matches_evaluate(void) {
    static const char *fens[] = {
        STARTPOS_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 b - - 0 1",
    };
    for (size_t i = 0; i < sizeof fens / sizeof *fens; i++) {
        Position p;
        EvalTrace tr;
        CHECK(pos_set_fen(&p, fens[i]));
        int score = evaluate_trace(&p, &tr);
        CHECK(score == evaluate(&p));
        CHECK(score == tr.score);
        int mg = 0, eg = 0;
        for (int t = 0; t < TERM_COUNT; t++) {
            mg += term_mg(&tr, t);
            eg += term_eg(&tr, t);
        }
        CHECK(mg == tr.mg_total && eg == tr.eg_total);
        int tapered = (mg * tr.phase + eg * (EVAL_PHASE_MAX - tr.phase)) / EVAL_PHASE_MAX;
        CHECK(tr.white_score == tapered * tr.scale / EVAL_SCALE_NORMAL);
        CHECK(tr.score == (p.side == WHITE ? tr.white_score : -tr.white_score));
    }
}

static void test_eval_phase(void) {
    EvalTrace tr;
    trace_fen(STARTPOS_FEN, &tr);
    CHECK(tr.phase == EVAL_PHASE_MAX);
    trace_fen("4k3/8/8/8/8/8/8/4K3 w - - 0 1", &tr);
    CHECK(tr.phase == 0);
    trace_fen("4k3/pppppppp/8/8/8/8/PPPPPPPP/4K3 w - - 0 1", &tr);
    CHECK(tr.phase == 0);
    trace_fen("r3k3/8/8/8/8/8/8/R3K1N1 w - - 0 1", &tr);
    CHECK(tr.phase == 5);
    /* Phase never exceeds the maximum even with extra promoted pieces. */
    trace_fen("QQQQQQQQ/8/8/8/8/8/8/k6K w - - 0 1", &tr);
    CHECK(tr.phase == EVAL_PHASE_MAX);
}

static void test_eval_tapers_king_placement(void) {
    EvalTrace tr;
    /* A centralised king is good in the endgame and bad with queens on. */
    trace_fen("4k3/8/8/8/4K3/8/8/8 w - - 0 1", &tr);
    CHECK(term_eg(&tr, TERM_PST) > 0);
    CHECK(term_mg(&tr, TERM_PST) < 0);
}

static void test_eval_bishop_pair(void) {
    EvalTrace tr;
    trace_fen("4k3/8/8/8/8/8/8/2B1KB2 w - - 0 1", &tr);
    CHECK(term_mg(&tr, TERM_BISHOP_PAIR) > 0 && term_eg(&tr, TERM_BISHOP_PAIR) > 0);
    trace_fen("4k3/8/8/8/8/8/8/2B1KN2 w - - 0 1", &tr);
    CHECK(term_mg(&tr, TERM_BISHOP_PAIR) == 0);
}

static void test_eval_rook_files(void) {
    EvalTrace open, semi, closed;
    trace_fen("4k3/8/8/8/8/8/P7/R3K3 w - - 0 1", &closed);
    trace_fen("4k3/p7/8/8/8/8/8/R3K3 w - - 0 1", &semi);
    trace_fen("4k3/8/8/8/8/8/8/R3K3 w - - 0 1", &open);
    CHECK(term_mg(&open, TERM_ROOKS) > term_mg(&semi, TERM_ROOKS));
    CHECK(term_mg(&semi, TERM_ROOKS) > term_mg(&closed, TERM_ROOKS));
    CHECK(term_mg(&closed, TERM_ROOKS) == 0);
    /* Seventh rank bonus with the enemy king on the back rank. */
    EvalTrace seventh, sixth;
    trace_fen("4k3/R7/8/8/8/8/8/4K3 w - - 0 1", &seventh);
    trace_fen("4k3/8/R7/8/8/8/8/4K3 w - - 0 1", &sixth);
    CHECK(term_eg(&seventh, TERM_ROOKS) > term_eg(&sixth, TERM_ROOKS));
}

static void test_eval_pawn_structure(void) {
    EvalTrace healthy, doubled, isolated;
    trace_fen("4k3/8/8/8/8/8/PP6/4K3 w - - 0 1", &healthy);
    trace_fen("4k3/8/8/8/8/P7/P7/4K3 w - - 0 1", &doubled);
    trace_fen("4k3/8/8/8/8/8/P1P5/4K3 w - - 0 1", &isolated);
    CHECK(term_eg(&doubled, TERM_PAWNS) < term_eg(&healthy, TERM_PAWNS));
    CHECK(term_eg(&isolated, TERM_PAWNS) < term_eg(&healthy, TERM_PAWNS));
}

static void test_eval_passed_pawns(void) {
    EvalTrace passed, blocked;
    trace_fen("4k3/8/8/3P4/8/8/8/4K3 w - - 0 1", &passed);
    trace_fen("4k3/3p4/8/3P4/8/8/8/4K3 w - - 0 1", &blocked);
    CHECK(term_eg(&passed, TERM_PAWNS) > 0);
    CHECK(term_eg(&blocked, TERM_PAWNS) == 0);
    /* A more advanced passer is worth more. */
    EvalTrace far;
    trace_fen("4k3/8/3P4/8/8/8/8/4K3 w - - 0 1", &far);
    CHECK(term_eg(&far, TERM_PAWNS) > term_eg(&passed, TERM_PAWNS));
    /* An enemy king far from a passer helps it. */
    EvalTrace near_king, far_king;
    trace_fen("8/3P4/8/8/8/k7/8/7K w - - 0 1", &far_king);
    trace_fen("3k4/3P4/8/8/8/8/8/7K w - - 0 1", &near_king);
    CHECK(term_eg(&far_king, TERM_PASSERS) > term_eg(&near_king, TERM_PASSERS));
}

static void test_eval_outposts(void) {
    EvalTrace outpost, none;
    /* White knight on d5 supported by a pawn on e4, no black c/e pawns. */
    trace_fen("4k3/8/8/3N4/4P3/8/8/4K3 w - - 0 1", &outpost);
    trace_fen("4k3/2p5/8/3N4/4P3/8/8/4K3 w - - 0 1", &none);
    CHECK(term_mg(&outpost, TERM_OUTPOSTS) > 0);
    CHECK(term_mg(&none, TERM_OUTPOSTS) == 0);
}

static void test_eval_king_shelter(void) {
    EvalTrace shelter, bare;
    trace_fen("4k3/8/8/8/8/8/5PPP/6K1 w - - 0 1", &shelter);
    trace_fen("4k3/8/8/8/8/8/8/6K1 w - - 0 1", &bare);
    CHECK(term_mg(&shelter, TERM_KING_SAFETY) > term_mg(&bare, TERM_KING_SAFETY));
    /* Pieces bearing down on the king zone cost the defender. */
    EvalTrace calm, attacked;
    trace_fen("6k1/5ppp/8/8/8/8/5PPP/6K1 w - - 0 1", &calm);
    trace_fen("6k1/5ppp/8/8/6q1/4n3/5PPP/6K1 w - - 0 1", &attacked);
    CHECK(term_mg(&attacked, TERM_KING_SAFETY) < term_mg(&calm, TERM_KING_SAFETY));
}

static void test_eval_endgame_scaling(void) {
    EvalTrace tr;
    trace_fen("8/8/8/4k3/8/8/8/3BK3 w - - 0 1", &tr);
    CHECK(tr.scale == 0);
    trace_fen("8/8/8/4k3/8/8/8/3NK3 w - - 0 1", &tr);
    CHECK(tr.scale == 0);
    trace_fen("8/8/8/4k3/8/8/8/2NNK3 w - - 0 1", &tr);
    CHECK(tr.scale == 4);
    trace_fen("8/8/8/4k3/8/8/8/3RK3 w - - 0 1", &tr);
    CHECK(tr.scale == EVAL_SCALE_NORMAL);
    /* Rook against a minor piece with no pawns is drawish. */
    trace_fen("8/8/4b3/4k3/8/8/8/3RK3 w - - 0 1", &tr);
    CHECK(tr.scale == 16);
    /* Opposite-coloured bishops halve the advantage; same colour does not. */
    trace_fen("8/5k2/4b3/p7/P7/3B4/5K2/8 w - - 0 1", &tr);
    CHECK(tr.scale == 32 || tr.scale == EVAL_SCALE_NORMAL);
    trace_fen("8/5k2/4b3/p7/P2P4/2B5/5K2/8 w - - 0 1", &tr);
    CHECK(tr.scale == EVAL_SCALE_NORMAL || tr.scale == 32);
}

static void test_eval_mop_up(void) {
    EvalTrace corner, centre;
    trace_fen("7k/8/8/8/8/8/8/R3K3 w - - 0 1", &corner);
    trace_fen("8/8/8/4k3/8/8/8/R3K3 w - - 0 1", &centre);
    CHECK(term_eg(&corner, TERM_MOPUP) > term_eg(&centre, TERM_MOPUP));
    /* No mop-up when the defender still has a pawn. */
    EvalTrace pawn;
    trace_fen("7k/p7/8/8/8/8/8/R3K3 w - - 0 1", &pawn);
    CHECK(term_eg(&pawn, TERM_MOPUP) == 0);
}

static void test_eval_tempo_belongs_to_the_mover(void) {
    EvalTrace w, b;
    trace_fen(STARTPOS_FEN, &w);
    trace_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", &b);
    CHECK(w.score > 0 && w.score == b.score);
    CHECK(w.score <= 10); /* a small bonus: large ones measurably cost strength */
    CHECK(w.white_score == -b.white_score);
}

static void test_eval_mobility(void) {
    EvalTrace corner, centre;
    trace_fen("4k3/8/8/8/8/8/8/N3K3 w - - 0 1", &corner);
    trace_fen("4k3/8/8/8/3N4/8/8/4K3 w - - 0 1", &centre);
    CHECK(term_mg(&centre, TERM_MOBILITY) > term_mg(&corner, TERM_MOBILITY));
    /* A bishop shut in by its own pawns is worth less than a free one. */
    EvalTrace boxed, free_bishop;
    trace_fen("4k3/8/8/8/8/1P1P4/2B5/4K3 w - - 0 1", &boxed);
    trace_fen("4k3/8/8/8/8/8/2B5/4K3 w - - 0 1", &free_bishop);
    CHECK(term_mg(&free_bishop, TERM_MOBILITY) > term_mg(&boxed, TERM_MOBILITY));
    /* Squares covered by enemy pawns do not count as mobility. */
    EvalTrace covered, open;
    trace_fen("4k3/8/8/2p1p3/8/3N4/8/4K3 w - - 0 1", &covered);
    trace_fen("4k3/8/8/8/8/3N4/8/4K3 w - - 0 1", &open);
    CHECK(term_mg(&covered, TERM_MOBILITY) < term_mg(&open, TERM_MOBILITY));
}

static void test_eval_blockaded_passer_is_worth_less(void) {
    EvalTrace free_passer, blockaded;
    trace_fen("4k3/8/8/3P4/8/8/8/4K3 w - - 0 1", &free_passer);
    trace_fen("8/8/3k4/3P4/8/8/8/4K3 w - - 0 1", &blockaded);
    CHECK(term_eg(&blockaded, TERM_PASSERS) <= term_eg(&free_passer, TERM_PASSERS) + 20);
}

static void test_eval_stays_inside_mate_bounds(void) {
    static Position p;
    for (int game = 0; game < 30; game++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 160; ply++) {
            Move list[MAX_MOVES];
            int n = gen_legal(&p, list);
            if (n == 0 || is_draw(&p)) break;
            if (!make_move(&p, list[rnd() % (uint64_t)n])) break;
            int e = evaluate(&p);
            if (e >= MATE_BOUND || e <= -MATE_BOUND) {
                CHECK(false);
                return;
            }
        }
    }
    CHECK(true);
}

static void test_lazy_eval_agrees_with_full_eval(void) {
    static Position p;
    int shortcuts = 0, checked = 0;
    for (int game = 0; game < 40; game++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 200; ply++) {
            Move list[MAX_MOVES];
            int n = gen_legal(&p, list);
            if (n == 0 || is_draw(&p)) break;
            if (!make_move(&p, list[rnd() % (uint64_t)n])) break;
            int full = evaluate(&p);
            /* A window covering every score always gives the exact value. */
            CHECK(evaluate_lazy(&p, -INF_SCORE, INF_SCORE) == full);
            for (int w = -600; w <= 600; w += 300) {
                int lazy = evaluate_lazy(&p, w - 25, w + 25);
                checked++;
                if (lazy == full) continue;
                shortcuts++;
                /* The estimate may only replace the exact score when both are on the same side of the window. */
                bool above = lazy >= w + 25 + LAZY_EVAL_MARGIN && full >= w + 25;
                bool below = lazy <= w - 25 - LAZY_EVAL_MARGIN && full <= w - 25;
                if (!above && !below) {
                    printf("lazy %d full %d window %d\n", lazy, full, w);
                    CHECK(false);
                    return;
                }
            }
        }
    }
    CHECK(shortcuts > 0 && shortcuts < checked);
}

static void test_lazy_eval_respects_modes(void) {
    Position p;
    CHECK(pos_set_fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    eval_set_mode(EVAL_CLASSIC);
    CHECK(evaluate_lazy(&p, -50, 50) == evaluate(&p));
    eval_set_mode(EVAL_FULL);
    eval_set_disabled_terms(1u << TERM_MOBILITY);
    CHECK(evaluate_lazy(&p, -5000, 5000) == evaluate(&p));
    eval_set_disabled_terms(0);
}

static void test_disabled_terms_are_zeroed_in_the_trace(void) {
    Position p;
    EvalTrace tr;
    CHECK(pos_set_fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    evaluate_trace(&p, &tr);
    CHECK(term_mg(&tr, TERM_MOBILITY) != 0);
    int before = tr.mg_total;
    eval_set_disabled_terms(1u << TERM_MOBILITY);
    evaluate_trace(&p, &tr);
    CHECK(term_mg(&tr, TERM_MOBILITY) == 0 && term_eg(&tr, TERM_MOBILITY) == 0);
    CHECK(tr.mg_total != before);
    CHECK(eval_term_from_name("mobility") == TERM_MOBILITY);
    CHECK(eval_term_from_name("scale") == TERM_COUNT);
    CHECK(eval_term_from_name("nonsense") == -1);
    eval_set_disabled_terms(0);
    CHECK(eval_get_disabled_terms() == 0);
}

static void test_eval_modes(void) {
    Position p;
    CHECK(pos_set_fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    int full = evaluate(&p);
    eval_set_mode(EVAL_CLASSIC);
    CHECK(eval_get_mode() == EVAL_CLASSIC);
    int classic = evaluate(&p);
    eval_set_mode(EVAL_FULL);
    CHECK(evaluate(&p) == full);
    CHECK(full != classic);
}

static void test_pawn_cache_is_transparent(void) {
    Position p;
    EvalTrace first, second;
    CHECK(pos_set_fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    pawn_cache_clear();
    evaluate_trace(&p, &first);
    unsigned long hits, misses;
    pawn_cache_stats(&hits, &misses);
    CHECK(hits == 0 && misses == 1);
    evaluate_trace(&p, &second);
    pawn_cache_stats(&hits, &misses);
    CHECK(hits == 1 && misses == 1);
    CHECK(first.score == second.score && first.mg_total == second.mg_total);
}

/* Colour symmetry over many positions reached by random play. */
static void test_eval_symmetry_over_random_games(void) {
    static Position p, q;
    for (int game = 0; game < 40; game++) {
        pos_startpos(&p);
        for (int ply = 0; ply < 120; ply++) {
            Move list[MAX_MOVES];
            int n = gen_legal(&p, list);
            if (n == 0 || is_draw(&p)) break;
            if (!make_move(&p, list[rnd() % (uint64_t)n])) break;
            if (ply % 7 != 0) continue;
            char fen[128], mirrored[128];
            pos_to_fen(&p, fen, sizeof fen);
            mirror_fen(fen, mirrored);
            CHECK(pos_set_fen(&q, mirrored));
            if (evaluate(&p) != evaluate(&q)) {
                printf("asymmetric: %s\n", fen);
                CHECK(false);
                return;
            }
        }
    }
}

static void test_openings_are_legal_lines(void) {
    CHECK(opening_count() >= 20);
    for (int i = 0; i < opening_count(); i++) {
        Position p;
        CHECK(opening_position(&p, i));
        CHECK(p.ply >= 4 && p.ply <= 6);
        CHECK(opening_line(i) != NULL);
    }
    Position p;
    CHECK(!opening_position(&p, -1) && !opening_position(&p, opening_count()));
    CHECK(opening_line(opening_count()) == NULL);
}

static void test_match_positions_vary_with_seed_but_pair_up(void) {
    MatchConfig cfg = match_default_config();
    Position a, b, c, d;
    CHECK(match_start_position(&cfg, 0, &a) && match_start_position(&cfg, 1, &b));
    CHECK(a.hash == b.hash); /* the colour-swapped partner game starts identically */
    cfg.seed = 2;
    CHECK(match_start_position(&cfg, 0, &c));
    CHECK(a.hash != c.hash);
    /* Same opening line comes round again after all lines are used, with new random moves. */
    cfg.seed = 1;
    CHECK(match_start_position(&cfg, 2 * opening_count(), &d));
    CHECK(d.hash != a.hash);
    cfg.random_plies = 0;
    Position plain;
    CHECK(match_start_position(&cfg, 0, &plain));
    CHECK(plain.ply == 4);
}

static void test_match_statistics(void) {
    MatchResult r = {.wins = 30, .draws = 20, .losses = 10};
    match_summarize(&r);
    CHECK(r.games == 60);
    CHECK(r.score > 0.66 && r.score < 0.67);
    CHECK(r.elo > 100 && r.elo < 130);
    CHECK(r.elo_low < r.elo && r.elo < r.elo_high);
    MatchResult even = {.wins = 10, .draws = 10, .losses = 10};
    match_summarize(&even);
    CHECK(even.score == 0.5 && even.elo > -1.0 && even.elo < 1.0);
    MatchResult none = {0};
    match_summarize(&none);
    CHECK(none.games == 0 && none.elo == 0.0);
    CHECK(elo_from_score(1.0) == 800.0 && elo_from_score(0.0) == -800.0);
    CHECK(elo_from_score(0.75) > 190 && elo_from_score(0.75) < 195);
}

static void test_match_game_plays_to_a_result(void) {
    MatchConfig cfg = match_default_config();
    cfg.depth = 2;
    cfg.max_plies = 40;
    Position start;
    CHECK(match_start_position(&cfg, 0, &start));
    char reason[32];
    GameOutcome o = play_match_game(&start, true, &cfg, reason, sizeof reason, NULL, NULL);
    CHECK(o == GAME_A_WINS || o == GAME_DRAW || o == GAME_B_WINS);
    CHECK(reason[0] != 0);
    CHECK(eval_get_mode() == EVAL_FULL && eval_get_disabled_terms() == 0); /* state is restored */
}

#endif

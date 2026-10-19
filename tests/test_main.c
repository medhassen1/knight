#include "harness.h"
#include "test_board.h"
#include "test_perft.h"
#include "test_random.h"
#include "test_rules.h"
#include "test_search.h"

int main(void) {
    engine_init();
    tt_resize(16);

    RUN(test_bitboard_attacks);
    RUN(test_fen_round_trip);
    RUN(test_fen_rejects_garbage);
    RUN(test_castling_rights_follow_pieces);
    RUN(test_make_unmake_restores_everything);
    RUN(test_incremental_hash_matches_recompute);
    RUN(test_transpositions_share_a_hash);
    RUN(test_en_passant_and_promotion_moves);
    RUN(test_pinned_and_check_evasions);
    RUN(test_en_passant_discovered_check_is_illegal);

    RUN(test_perft_reference_counts);
    RUN(test_perft_divide_sums_to_total);

    RUN(test_threefold_style_repetition);
    RUN(test_fifty_move_rule);
    RUN(test_insufficient_material);
    RUN(test_checkmate_and_stalemate_detection);
    RUN(test_uci_notation);
    RUN(test_san_notation);

    RUN(test_eval_is_colour_symmetric);
    RUN(test_eval_basics);
    RUN(test_mate_in_one);
    RUN(test_mate_in_two);
    RUN(test_being_mated_scores_negative);
    RUN(test_no_legal_moves_gives_no_best_move);
    RUN(test_wins_free_material);
    RUN(test_search_avoids_blunders);
    RUN(test_search_restores_position);
    RUN(test_search_is_deterministic);
    RUN(test_node_limit_stops_search);
    RUN(test_search_avoids_repetition_when_winning);
    RUN(test_transposition_table_basics);

    RUN(test_random_games_keep_invariants);
    RUN(test_search_returns_legal_moves_from_random_positions);

    printf("\n%d checks, %d failures\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}

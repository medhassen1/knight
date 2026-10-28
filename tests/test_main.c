#include "harness.h"
#include "test_board.h"
#include "test_perft.h"
#include "test_random.h"
#include "test_rules.h"
#include "test_search.h"
#include "test_eval.h"
#include "test_epd.h"
#include "test_see.h"
#include "test_features.h"
#include "test_time.h"
#include "test_book.h"
#include "test_sprt.h"
#include "test_pgn.h"
#include "test_runner.h"
#include "test_weights.h"
#include "test_datagen.h"
#include "test_tune.h"
#include "test_evalcache.h"
#include "test_duel.h"

int main(void) {
    engine_init();
    tt_resize(16);
    capture_startup_weights_and_go_neutral();

    RUN(test_bitboard_attacks);
    RUN(test_fen_round_trip);
    RUN(test_fen_rejects_garbage);
    RUN(test_castling_rights_follow_pieces);
    RUN(test_magic_tables_match_the_reference_rays);
    RUN(test_magic_tables_ignore_irrelevant_bits);
    RUN(test_magic_search_finds_a_valid_constant);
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

    RUN(test_eval_trace_matches_evaluate);
    RUN(test_eval_phase);
    RUN(test_eval_tapers_king_placement);
    RUN(test_eval_bishop_pair);
    RUN(test_eval_rook_files);
    RUN(test_eval_pawn_structure);
    RUN(test_eval_passed_pawns);
    RUN(test_eval_outposts);
    RUN(test_eval_king_shelter);
    RUN(test_eval_endgame_scaling);
    RUN(test_eval_mop_up);
    RUN(test_eval_tempo_belongs_to_the_mover);
    RUN(test_eval_mobility);
    RUN(test_eval_blockaded_passer_is_worth_less);
    RUN(test_lazy_eval_respects_modes);
    RUN(test_disabled_terms_are_zeroed_in_the_trace);
    RUN(test_eval_modes);
    RUN(test_pawn_cache_is_transparent);

    RUN(test_openings_are_legal_lines);
    RUN(test_match_positions_vary_with_seed_but_pair_up);
    RUN(test_match_statistics);
    RUN(test_match_game_plays_to_a_result);
    RUN(test_epd_parses_operations);
    RUN(test_epd_ignores_comments_and_rejects_garbage);
    RUN(test_epd_san_comparison_ignores_marks);
    RUN(test_epd_best_and_avoid_decisions);

    RUN(test_see_simple_captures);
    RUN(test_see_follows_the_whole_exchange);
    RUN(test_see_special_moves);
    RUN(test_see_ge_matches_see);
    RUN(test_see_bounds_over_random_games);

    RUN(test_feature_list_parsing);
    RUN(test_feature_selection_round_trips);
    RUN(test_tt_bucket_replaces_the_shallowest_entry);
    RUN(test_tt_prefers_to_evict_old_searches);
    RUN(test_tt_same_key_is_overwritten_in_place);
    RUN(test_tt_hashfull_counts_recent_entries);
    RUN(test_mate_search_is_sound_and_complete_in_every_configuration);
    RUN(test_every_technique_returns_legal_moves);
    RUN(test_search_is_deterministic_for_every_configuration);
    RUN(test_node_limit_holds_with_every_technique);
    RUN(test_searchmoves_restricts_the_root);
    RUN(test_mate_limit_stops_the_search_early);
    RUN(test_losing_captures_are_not_played);
    RUN(test_bench_signature_is_stable);
    RUN(test_bench_signature_matches_the_recorded_value);
    RUN(test_bench_signature_with_shipped_weights);
    RUN(test_shipped_weights_are_what_the_engine_starts_with);
    RUN(test_shipped_weights_survive_a_save_and_load);
    RUN(test_null_move_round_trip);
    RUN(test_null_move_blocks_repetition_detection);

    RUN(test_time_no_clock_means_no_limit);
    RUN(test_time_movetime_is_fixed_and_leaves_overhead);
    RUN(test_time_hard_limit_never_exceeds_the_clock);
    RUN(test_time_budget_grows_with_clock_and_increment);
    RUN(test_time_panic_mode_thinks_quickly);
    RUN(test_time_soft_limit_responds_to_feedback);
    RUN(test_time_stop_rules);
    RUN(test_time_feedback_switch);
    RUN(test_time_simulated_clock_never_flags);
    RUN(test_time_real_search_respects_its_clock);
    RUN(test_time_forced_move_is_instant);
    RUN(test_ponderhit_turns_a_ponder_search_into_a_timed_one);
    RUN(test_ponder_search_can_be_stopped);

    RUN(test_book_builds_and_probes);
    RUN(test_book_transpositions_share_entries);
    RUN(test_book_depth_and_min_count);
    RUN(test_book_reads_pgn_decoration);
    RUN(test_book_fen_tag_starts_from_that_position);
    RUN(test_book_build_reports_the_first_bad_line);
    RUN(test_book_load_rejects_damaged_files);
    RUN(test_book_pick_is_seeded_and_weighted);
    RUN(test_book_never_returns_illegal_moves);
    RUN(test_bundled_book_matches_its_source);
    RUN(test_bundled_book_lines_are_all_playable);

    RUN(test_sprt_expected_score);
    RUN(test_sprt_bounds_for_standard_error_rates);
    RUN(test_sprt_llr_signs_and_symmetry);
    RUN(test_sprt_degenerate_inputs);
    RUN(test_sprt_verdicts);
    RUN(test_sprt_config_validation);
    RUN(test_sprt_error_rates_in_simulation);

    RUN(test_pgn_formats_tags_and_movetext);
    RUN(test_pgn_round_trips_through_the_parser);
    RUN(test_pgn_wraps_lines_at_80_columns);
    RUN(test_pgn_buffer_too_small_is_reported);
    RUN(test_pgn_empty_and_unfinished_games);
    RUN(test_pgn_parser_rejects_illegal_moves);

    RUN(test_match_workers_agree_with_a_single_process);
    RUN(test_match_workers_handle_odd_game_counts_and_extra_workers);
    RUN(test_match_pgn_file_holds_every_game_and_replays);
    RUN(test_match_sprt_stops_when_the_evidence_is_clear);
    RUN(test_match_sprt_through_workers_reaches_the_same_verdict);
    RUN(test_match_sprt_waits_for_the_minimum_number_of_games);
    RUN(test_match_without_sprt_plays_every_game);

    RUN(test_weights_default_leave_the_evaluation_unchanged);
    RUN(test_weights_scale_a_single_term);
    RUN(test_weights_middlegame_and_endgame_are_independent);
    RUN(test_weights_file_round_trip);
    RUN(test_weights_file_rejects_bad_input);

    RUN(test_datagen_parses_data_lines);
    RUN(test_datagen_game_is_deterministic_and_well_formed);
    RUN(test_datagen_run_is_independent_of_the_worker_count);
    RUN(test_datagen_reports_unwritable_output);

    RUN(test_tune_model_matches_the_engine_evaluation);
    RUN(test_tune_fit_k_recovers_the_planted_constant);
    RUN(test_tune_recovers_planted_weights);
    RUN(test_tune_leaves_correct_weights_alone);
    RUN(test_tune_term_mask_limits_the_search);
    RUN(test_tune_regularisation_pulls_towards_the_default);
    RUN(test_tune_refuses_tiny_data_sets);
    RUN(test_tune_loads_files_and_skips_bad_lines);
    RUN(test_tune_does_not_disturb_global_evaluation_state);

    RUN(test_eval_cache_never_changes_a_result);
    RUN(test_eval_cache_counts_hits);
    RUN(test_eval_cache_is_cleared_when_settings_change);
    RUN(test_eval_cache_separates_the_two_sides_to_move);

    RUN(test_duel_preflight_finds_names_and_reports_failures);
    RUN(test_duel_plays_two_real_engines);
    RUN(test_duel_matches_the_built_in_players);
    RUN(test_duel_through_workers_and_pgn);
    RUN(test_duel_referee_punishes_illegal_moves);
    RUN(test_duel_referee_handles_crashing_engines);
    RUN(test_duel_referee_forfeits_a_player_who_overruns_the_clock);
    RUN(test_duel_real_engines_never_flag_on_a_short_clock);
    RUN(test_duel_silent_engine_times_out);
    RUN(test_client_sends_lines_of_any_length);
    RUN(test_engine_reads_long_position_lines_whole);
    RUN(test_duel_games_past_move_one_hundred_are_not_failures);

    RUN(test_random_games_keep_invariants);
    RUN(test_search_returns_legal_moves_from_random_positions);
    RUN(test_eval_symmetry_over_random_games);
    RUN(test_eval_stays_inside_mate_bounds);
    RUN(test_lazy_eval_agrees_with_full_eval);

    printf("\n%d checks, %d failures\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}

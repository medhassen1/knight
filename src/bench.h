#ifndef KNIGHT_BENCH_H
#define KNIGHT_BENCH_H

#include <stdint.h>

/* Fixed-depth search over a set of positions; prints total nodes and speed. */
void run_bench(int depth);

/* The same search without printing; returns the total node count, which is a
 * deterministic signature of the search algorithm and evaluation. */
uint64_t bench_nodes(int depth);

/* Plays the engine against itself and prints the game in SAN. */
void run_selfplay(long movetime_ms, int max_plies);

#endif

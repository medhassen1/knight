#ifndef KNIGHT_BENCH_H
#define KNIGHT_BENCH_H

/* Fixed-depth search over a set of positions; prints total nodes and speed. */
void run_bench(int depth);

/* Plays the engine against itself and prints the game in SAN. */
void run_selfplay(long movetime_ms, int max_plies);

#endif

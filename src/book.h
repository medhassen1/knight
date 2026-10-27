#ifndef KNIGHT_BOOK_H
#define KNIGHT_BOOK_H

#include <stddef.h>
#include <stdint.h>

#include "position.h"

/* An opening book: for each position, the moves that were played from it and
 * how often.
 *
 * File format "KBK1" (all integers little-endian):
 *   magic   4 bytes  "KBK1"
 *   count   u32      number of entries
 *   entry*  count x 12 bytes:  key u64 (Zobrist hash of the position),
 *                              move u16 (the engine's move encoding),
 *                              weight u16 (how often it was played, >= 1)
 * Entries are sorted by key, then by weight descending, so a lookup is a
 * binary search. Not polyglot compatible. */
#define BOOK_MAGIC "KBK1"
#define BOOK_ENTRY_BYTES 12

typedef struct {
    uint64_t key;
    Move move;
    uint16_t weight;
} BookEntry;

typedef struct Book Book;

/* Load a book file. Returns NULL and fills err on a missing, truncated or
 * malformed file. */
Book *book_load(const char *path, char *err, size_t err_len);
void book_free(Book *b);

size_t book_size(const Book *b);              /* number of entries */
size_t book_positions(const Book *b);         /* number of distinct positions */

/* Copy up to `max` entries for the position into out (best first); returns the
 * number found. Only moves that are legal in the position are returned. */
int book_moves(const Book *b, Position *p, BookEntry *out, int max);

/* Pick a move at random, weighted by how often it was played. `rng` is the
 * generator state, advanced by the call; the same state gives the same move.
 * Returns MOVE_NONE when the position is not in the book. */
Move book_pick(const Book *b, Position *p, uint64_t *rng);

/* xorshift64* step; never returns 0 state. Seed 0 is mapped to a fixed value. */
uint64_t book_rng_next(uint64_t *state);

/* Locate a book file. A name other than "<default>" must exist as given.
 * Otherwise look for ./book/knight.kbk, then book/knight.kbk next to the
 * executable. Returns false if none exists. */
bool book_find_default(const char *requested, char *out, size_t out_len);

/* Build a book from text games and write it to out_path.
 *
 * The input is PGN-like: move text in SAN or UCI long algebraic, with optional
 * move numbers, results (1-0 0-1 1/2-1/2 *), { comments }, ; line comments,
 * ( variations ) and $NAGs. A [FEN "..."] tag starts the next game from that
 * position. A game ends at its result, at a blank line after moves, or at the
 * next tag. Only the first max_plies plies of each game are used, and moves
 * played fewer than min_count times in total are dropped.
 *
 * Returns the number of entries written, or -1 with err filled in (including
 * the line number of the first illegal move). */
typedef struct {
    int games;
    int plies_used;
    int entries;
    int positions;
} BookBuildStats;

int book_build(const char *in_path, const char *out_path, int max_plies, int min_count, BookBuildStats *stats, char *err, size_t err_len);

/* The `knight book` command: build, probe and info subcommands. argv[0] is
 * "knight", argv[1] is "book". Returns the process exit status. */
int book_command(int argc, char **argv);

#endif

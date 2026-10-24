#ifndef KNIGHT_POSITION_H
#define KNIGHT_POSITION_H

#include <stddef.h>
#include <stdio.h>

#include "bitboard.h"
#include "types.h"

/* State saved by make_move so unmake_move can restore it exactly. */
typedef struct {
    Move move;
    uint8_t captured;
    uint8_t castle;
    int8_t ep;
    int16_t halfmove;
    uint64_t hash;
} Undo;

typedef struct {
    Bitboard pc[12];
    Bitboard occ[2];
    Bitboard all;
    uint8_t mailbox[64];
    int side;
    int castle;
    int ep; /* en passant target square or NO_SQUARE */
    int halfmove;
    int fullmove;
    uint64_t hash;
    int ply; /* number of moves made since the position was set */
    Undo hist[MAX_HIST];
} Position;

#define STARTPOS_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

/* Must be called once before any other function. */
void engine_init(void);

void pos_clear(Position *p);
bool pos_set_fen(Position *p, const char *fen);
void pos_startpos(Position *p);
void pos_to_fen(const Position *p, char *buf, size_t n);
void pos_print(const Position *p, FILE *out);
uint64_t pos_compute_hash(const Position *p);

static inline int king_sq(const Position *p, int c) { return lsb(p->pc[MAKE_PIECE(c, KING)]); }

bool attacked(const Position *p, int sq, int by);
bool in_check(const Position *p);

/* Apply a pseudo-legal move. Returns false (leaving the position unchanged)
 * if it would leave the mover's king in check. */
bool make_move(Position *p, Move m);
void unmake_move(Position *p);

/* Pass the move to the opponent. The halfmove clock is zeroed so repetition
 * detection never looks across the pass; unmake_null_move restores it. */
void make_null_move(Position *p);
void unmake_null_move(Position *p);

bool is_repetition(const Position *p);
bool insufficient_material(const Position *p);
bool is_draw(const Position *p);

/* Zobrist keys exposed for incremental updates and tests. */
extern uint64_t z_piece[12][64];
extern uint64_t z_castle[16];
extern uint64_t z_ep[8];
extern uint64_t z_side;

#endif

#ifndef KNIGHT_TYPES_H
#define KNIGHT_TYPES_H

#include <stdbool.h>
#include <stdint.h>

typedef uint64_t Bitboard;

/* A move packs from (6 bits), to (6 bits) and promotion piece type (3 bits).
 * Special moves (castling, en passant) are recognised from the position. */
typedef uint16_t Move;

enum { WHITE, BLACK };
enum { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { NO_PIECE = 12 };
enum { CASTLE_WK = 1, CASTLE_WQ = 2, CASTLE_BK = 4, CASTLE_BQ = 8 };

#define NO_SQUARE (-1)
#define MOVE_NONE ((Move)0)

#define MAKE_MOVE(f, t, p) ((Move)((f) | ((t) << 6) | ((p) << 12)))
#define MOVE_FROM(m) ((m) & 63)
#define MOVE_TO(m) (((m) >> 6) & 63)
#define MOVE_PROMO(m) (((m) >> 12) & 7)

#define MAKE_PIECE(c, t) ((c) * 6 + (t))
#define PIECE_TYPE(p) ((p) % 6)
#define PIECE_COLOR(p) ((p) / 6)

#define SQ(file, rank) ((rank) * 8 + (file))
#define FILE_OF(s) ((s) & 7)
#define RANK_OF(s) ((s) >> 3)

#define MAX_MOVES 256
#define MAX_PLY 128
#define MAX_HIST 2048

#endif

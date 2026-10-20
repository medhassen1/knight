#include "eval.h"
#include "eval_classic.h"

/* Piece-square tables after Tomasz Michniewski's "simplified evaluation
 * function". Each table is written from White's point of view with rank 8 on
 * the first row, so White indexes with (sq ^ 56) and Black with sq. */
static const int8_t pst[7][64] = {
    {/* pawn */
     0, 0, 0, 0, 0, 0, 0, 0, 50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10,
     5, 5, 10, 25, 25, 10, 5, 5, 0, 0, 0, 20, 20, 0, 0, 0, 5, -5, -10, 0, 0, -10, -5, 5,
     5, 10, 10, -20, -20, 10, 10, 5, 0, 0, 0, 0, 0, 0, 0, 0},
    {/* knight */
     -50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0, 0, 0, 0, -20, -40, -30, 0, 10, 15, 15,
     10, 0, -30, -30, 5, 15, 20, 20, 15, 5, -30, -30, 0, 15, 20, 20, 15, 0, -30, -30, 5, 10, 15,
     15, 10, 5, -30, -40, -20, 0, 5, 5, 0, -20, -40, -50, -40, -30, -30, -30, -30, -40, -50},
    {/* bishop */
     -20, -10, -10, -10, -10, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10, -10, 0, 5, 10, 10, 5, 0,
     -10, -10, 5, 5, 10, 10, 5, 5, -10, -10, 0, 10, 10, 10, 10, 0, -10, -10, 10, 10, 10, 10, 10,
     10, -10, -10, 5, 0, 0, 0, 0, 5, -10, -20, -10, -10, -10, -10, -10, -10, -20},
    {/* rook */
     0, 0, 0, 0, 0, 0, 0, 0, 5, 10, 10, 10, 10, 10, 10, 5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0,
     0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5,
     0, 0, 0, 5, 5, 0, 0, 0},
    {/* queen */
     -20, -10, -10, -5, -5, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10, -10, 0, 5, 5, 5, 5, 0, -10,
     -5, 0, 5, 5, 5, 5, 0, -5, 0, 0, 5, 5, 5, 5, 0, -5, -10, 5, 5, 5, 5, 5, 0, -10, -10, 0, 5, 0,
     0, 0, 0, -10, -20, -10, -10, -5, -5, -10, -10, -20},
    {/* king, middlegame */
     -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40,
     -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -20, -30, -30, -40,
     -40, -30, -30, -20, -10, -20, -20, -20, -20, -20, -20, -10, 20, 20, 0, 0, 0, 0, 20, 20, 20,
     30, 10, 0, 0, 10, 30, 20},
    {/* king, endgame */
     -50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10, 0, 0, -10, -20, -30, -30, -10, 20, 30,
     30, 20, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30,
     -30, -10, 20, 30, 30, 20, -10, -30, -30, -30, 0, 0, 0, 0, -30, -30, -50, -30, -30, -30, -30,
     -30, -30, -50},
};

static const int values[6] = {VALUE_PAWN, VALUE_KNIGHT, VALUE_BISHOP, VALUE_ROOK, VALUE_QUEEN, 0};

int piece_value(int type) { return values[type]; }

const int8_t *classic_pst(int index) { return pst[index]; }

int evaluate_classic(const Position *p) {
    int score[2] = {0, 0};
    int non_pawn = 0;
    for (int c = 0; c < 2; c++)
        for (int t = KNIGHT; t <= QUEEN; t++) non_pawn += popcount(p->pc[MAKE_PIECE(c, t)]) * values[t];
    int king_table = non_pawn < 2800 ? 6 : 5;

    for (int c = 0; c < 2; c++) {
        for (int t = PAWN; t <= KING; t++) {
            Bitboard b = p->pc[MAKE_PIECE(c, t)];
            const int8_t *table = pst[t == KING ? king_table : t];
            while (b) {
                int sq = pop_lsb(&b);
                score[c] += values[t] + table[c == WHITE ? (sq ^ 56) : sq];
            }
        }
    }
    int diff = score[WHITE] - score[BLACK];
    return p->side == WHITE ? diff : -diff;
}

#include "see.h"

static const int values[6] = {100, 320, 330, 500, 900, 20000};

int see_value(int type) { return values[type]; }

static Bitboard attackers_to(const Position *p, int sq, Bitboard occ) {
    Bitboard diag = p->pc[MAKE_PIECE(WHITE, BISHOP)] | p->pc[MAKE_PIECE(BLACK, BISHOP)] |
                    p->pc[MAKE_PIECE(WHITE, QUEEN)] | p->pc[MAKE_PIECE(BLACK, QUEEN)];
    Bitboard orth = p->pc[MAKE_PIECE(WHITE, ROOK)] | p->pc[MAKE_PIECE(BLACK, ROOK)] |
                    p->pc[MAKE_PIECE(WHITE, QUEEN)] | p->pc[MAKE_PIECE(BLACK, QUEEN)];
    return (pawn_att[BLACK][sq] & p->pc[MAKE_PIECE(WHITE, PAWN)]) |
           (pawn_att[WHITE][sq] & p->pc[MAKE_PIECE(BLACK, PAWN)]) |
           (knight_att[sq] & (p->pc[MAKE_PIECE(WHITE, KNIGHT)] | p->pc[MAKE_PIECE(BLACK, KNIGHT)])) |
           (king_att[sq] & (p->pc[MAKE_PIECE(WHITE, KING)] | p->pc[MAKE_PIECE(BLACK, KING)])) |
           (bishop_attacks(sq, occ) & diag) | (rook_attacks(sq, occ) & orth);
}

int see(const Position *p, Move m) {
    int from = MOVE_FROM(m), to = MOVE_TO(m), promo = MOVE_PROMO(m);
    int us = p->side;
    int mover = PIECE_TYPE(p->mailbox[from]);
    bool ep = mover == PAWN && to == p->ep && FILE_OF(from) != FILE_OF(to);

    int gain[40];
    int d = 0;
    Bitboard occ = p->all;
    if (ep) {
        occ ^= BB(us == WHITE ? to - 8 : to + 8);
        gain[0] = values[PAWN];
    } else {
        gain[0] = p->mailbox[to] == NO_PIECE ? 0 : values[PIECE_TYPE(p->mailbox[to])];
    }
    int on_square = mover;
    if (promo) {
        gain[0] += values[promo] - values[PAWN];
        on_square = promo;
    }

    Bitboard attackers = attackers_to(p, to, occ) & occ;
    Bitboard diag = p->pc[MAKE_PIECE(WHITE, BISHOP)] | p->pc[MAKE_PIECE(BLACK, BISHOP)] |
                    p->pc[MAKE_PIECE(WHITE, QUEEN)] | p->pc[MAKE_PIECE(BLACK, QUEEN)];
    Bitboard orth = p->pc[MAKE_PIECE(WHITE, ROOK)] | p->pc[MAKE_PIECE(BLACK, ROOK)] |
                    p->pc[MAKE_PIECE(WHITE, QUEEN)] | p->pc[MAKE_PIECE(BLACK, QUEEN)];

    Bitboard from_set = BB(from);
    int side = us;
    int removed = mover;
    do {
        d++;
        gain[d] = values[on_square] - gain[d - 1];
        if ((-gain[d - 1] > gain[d] ? -gain[d - 1] : gain[d]) < 0) break;
        attackers ^= from_set;
        occ ^= from_set;
        /* Removing a piece can uncover a slider standing behind it. */
        if (removed == PAWN || removed == BISHOP || removed == QUEEN) attackers |= bishop_attacks(to, occ) & diag;
        if (removed == ROOK || removed == QUEEN) attackers |= rook_attacks(to, occ) & orth;
        attackers &= occ;
        side ^= 1;
        from_set = 0;
        for (int pt = PAWN; pt <= KING; pt++) {
            Bitboard s = attackers & p->pc[MAKE_PIECE(side, pt)];
            if (s) {
                from_set = s & (~s + 1);
                removed = pt;
                on_square = pt;
                break;
            }
        }
    } while (from_set);

    while (--d) gain[d - 1] = -(-gain[d - 1] > gain[d] ? -gain[d - 1] : gain[d]);
    return gain[0];
}

bool see_ge(const Position *p, Move m, int threshold) { return see(p, m) >= threshold; }

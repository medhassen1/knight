#include <stdlib.h>

#include "position.h"

static uint8_t castle_mask[64];
static bool mask_ready = false;

static void init_castle_mask(void) {
    for (int i = 0; i < 64; i++) castle_mask[i] = 0xF;
    castle_mask[0] = (uint8_t)~CASTLE_WQ;
    castle_mask[4] = (uint8_t)~(CASTLE_WK | CASTLE_WQ);
    castle_mask[7] = (uint8_t)~CASTLE_WK;
    castle_mask[56] = (uint8_t)~CASTLE_BQ;
    castle_mask[60] = (uint8_t)~(CASTLE_BK | CASTLE_BQ);
    castle_mask[63] = (uint8_t)~CASTLE_BK;
    mask_ready = true;
}

static inline void put(Position *p, int pc, int sq) {
    Bitboard b = BB(sq);
    p->pc[pc] |= b;
    p->occ[PIECE_COLOR(pc)] |= b;
    p->all |= b;
    p->mailbox[sq] = (uint8_t)pc;
    p->hash ^= z_piece[pc][sq];
}

static inline void rem(Position *p, int sq) {
    int pc = p->mailbox[sq];
    Bitboard b = BB(sq);
    p->pc[pc] ^= b;
    p->occ[PIECE_COLOR(pc)] ^= b;
    p->all ^= b;
    p->mailbox[sq] = NO_PIECE;
    p->hash ^= z_piece[pc][sq];
}

bool attacked(const Position *p, int sq, int by) {
    if (pawn_att[by ^ 1][sq] & p->pc[MAKE_PIECE(by, PAWN)]) return true;
    if (knight_att[sq] & p->pc[MAKE_PIECE(by, KNIGHT)]) return true;
    if (king_att[sq] & p->pc[MAKE_PIECE(by, KING)]) return true;
    Bitboard diag = p->pc[MAKE_PIECE(by, BISHOP)] | p->pc[MAKE_PIECE(by, QUEEN)];
    if (diag && (bishop_attacks(sq, p->all) & diag)) return true;
    Bitboard orth = p->pc[MAKE_PIECE(by, ROOK)] | p->pc[MAKE_PIECE(by, QUEEN)];
    return orth && (rook_attacks(sq, p->all) & orth);
}

bool in_check(const Position *p) { return attacked(p, king_sq(p, p->side), p->side ^ 1); }

bool make_move(Position *p, Move m) {
    if (!mask_ready) init_castle_mask();
    int from = MOVE_FROM(m), to = MOVE_TO(m), promo = MOVE_PROMO(m);
    int us = p->side, them = us ^ 1;
    int pc = p->mailbox[from];
    int type = PIECE_TYPE(pc);

    Undo *u = &p->hist[p->ply];
    u->move = m;
    u->castle = (uint8_t)p->castle;
    u->ep = (int8_t)p->ep;
    u->halfmove = (int16_t)p->halfmove;
    u->hash = p->hash;

    int old_ep = p->ep;
    if (old_ep != NO_SQUARE) p->hash ^= z_ep[FILE_OF(old_ep)];
    p->ep = NO_SQUARE;

    int cap = p->mailbox[to];
    if (type == PAWN && to == old_ep && FILE_OF(from) != FILE_OF(to)) {
        int csq = (us == WHITE) ? to - 8 : to + 8;
        cap = p->mailbox[csq];
        rem(p, csq);
    } else if (cap != NO_PIECE) {
        rem(p, to);
    }
    u->captured = (uint8_t)cap;

    rem(p, from);
    put(p, promo ? MAKE_PIECE(us, promo) : pc, to);

    if (type == PAWN && abs(to - from) == 16) {
        p->ep = (from + to) / 2;
        p->hash ^= z_ep[FILE_OF(p->ep)];
    }
    if (type == KING && abs(to - from) == 2) {
        int rfrom = to > from ? from + 3 : from - 4;
        int rto = to > from ? from + 1 : from - 1;
        int rook = p->mailbox[rfrom];
        rem(p, rfrom);
        put(p, rook, rto);
    }

    p->hash ^= z_castle[p->castle];
    p->castle &= castle_mask[from] & castle_mask[to];
    p->hash ^= z_castle[p->castle];

    p->halfmove = (type == PAWN || cap != NO_PIECE) ? 0 : p->halfmove + 1;
    if (us == BLACK) p->fullmove++;
    p->side = them;
    p->hash ^= z_side;
    p->ply++;

    if (attacked(p, king_sq(p, us), them)) {
        unmake_move(p);
        return false;
    }
    return true;
}

void unmake_move(Position *p) {
    const Undo *u = &p->hist[--p->ply];
    Move m = u->move;
    int from = MOVE_FROM(m), to = MOVE_TO(m), promo = MOVE_PROMO(m);
    p->side ^= 1;
    int us = p->side;
    if (us == BLACK) p->fullmove--;

    int moved = p->mailbox[to];
    rem(p, to);
    int orig = promo ? MAKE_PIECE(us, PAWN) : moved;
    put(p, orig, from);

    if (u->captured != NO_PIECE) {
        int csq = to;
        if (PIECE_TYPE(orig) == PAWN && to == u->ep && FILE_OF(from) != FILE_OF(to))
            csq = (us == WHITE) ? to - 8 : to + 8;
        put(p, u->captured, csq);
    }
    if (PIECE_TYPE(orig) == KING && abs(to - from) == 2) {
        int rfrom = to > from ? from + 3 : from - 4;
        int rto = to > from ? from + 1 : from - 1;
        int rook = p->mailbox[rto];
        rem(p, rto);
        put(p, rook, rfrom);
    }
    p->castle = u->castle;
    p->ep = u->ep;
    p->halfmove = u->halfmove;
    p->hash = u->hash;
}

void make_null_move(Position *p) {
    Undo *u = &p->hist[p->ply];
    u->move = MOVE_NONE;
    u->captured = NO_PIECE;
    u->castle = (uint8_t)p->castle;
    u->ep = (int8_t)p->ep;
    u->halfmove = (int16_t)p->halfmove;
    u->hash = p->hash;
    if (p->ep != NO_SQUARE) p->hash ^= z_ep[FILE_OF(p->ep)];
    p->ep = NO_SQUARE;
    p->halfmove = 0;
    if (p->side == BLACK) p->fullmove++;
    p->side ^= 1;
    p->hash ^= z_side;
    p->ply++;
}

void unmake_null_move(Position *p) {
    const Undo *u = &p->hist[--p->ply];
    p->side ^= 1;
    if (p->side == BLACK) p->fullmove--;
    p->ep = u->ep;
    p->halfmove = u->halfmove;
    p->hash = u->hash;
}

bool is_repetition(const Position *p) {
    int limit = p->ply - p->halfmove;
    if (limit < 0) limit = 0;
    for (int i = p->ply - 2; i >= limit; i -= 2)
        if (p->hist[i].hash == p->hash) return true;
    return false;
}

bool insufficient_material(const Position *p) {
    Bitboard heavy = 0;
    for (int c = 0; c < 2; c++)
        heavy |= p->pc[MAKE_PIECE(c, PAWN)] | p->pc[MAKE_PIECE(c, ROOK)] | p->pc[MAKE_PIECE(c, QUEEN)];
    if (heavy) return false;
    int minors = 0;
    for (int c = 0; c < 2; c++)
        minors += popcount(p->pc[MAKE_PIECE(c, KNIGHT)] | p->pc[MAKE_PIECE(c, BISHOP)]);
    return minors <= 1;
}

bool is_draw(const Position *p) {
    return p->halfmove >= 100 || insufficient_material(p) || is_repetition(p);
}

#include "movegen.h"

static inline Move *add(Move *m, int from, int to, int promo) {
    *m++ = MAKE_MOVE(from, to, promo);
    return m;
}

static inline Move *add_promotions(Move *m, int from, int to, bool all) {
    m = add(m, from, to, QUEEN);
    if (all) {
        m = add(m, from, to, ROOK);
        m = add(m, from, to, BISHOP);
        m = add(m, from, to, KNIGHT);
    }
    return m;
}

static Move *gen_pawns(const Position *p, Move *m, bool captures_only) {
    int us = p->side, them = us ^ 1;
    Bitboard pawns = p->pc[MAKE_PIECE(us, PAWN)];
    Bitboard enemy = p->occ[them];
    int up = (us == WHITE) ? 8 : -8;
    int promo_rank = (us == WHITE) ? 6 : 1;
    int start_rank = (us == WHITE) ? 1 : 6;

    while (pawns) {
        int from = pop_lsb(&pawns);
        bool promoting = RANK_OF(from) == promo_rank;

        Bitboard caps = pawn_att[us][from] & enemy;
        while (caps) {
            int to = pop_lsb(&caps);
            m = promoting ? add_promotions(m, from, to, true) : add(m, from, to, 0);
        }
        if (p->ep != NO_SQUARE && (pawn_att[us][from] & BB(p->ep))) m = add(m, from, p->ep, 0);

        int to = from + up;
        if (p->all & BB(to)) continue;
        if (promoting) {
            m = add_promotions(m, from, to, !captures_only);
        } else if (!captures_only) {
            m = add(m, from, to, 0);
            if (RANK_OF(from) == start_rank && !(p->all & BB(to + up))) m = add(m, from, to + up, 0);
        }
    }
    return m;
}

static Move *gen_piece_moves(const Position *p, Move *m, int type, Bitboard targets) {
    int us = p->side;
    Bitboard pieces = p->pc[MAKE_PIECE(us, type)];
    while (pieces) {
        int from = pop_lsb(&pieces);
        Bitboard att;
        switch (type) {
        case KNIGHT: att = knight_att[from]; break;
        case BISHOP: att = bishop_attacks(from, p->all); break;
        case ROOK: att = rook_attacks(from, p->all); break;
        case QUEEN: att = queen_attacks(from, p->all); break;
        default: att = king_att[from]; break;
        }
        att &= targets;
        while (att) m = add(m, from, pop_lsb(&att), 0);
    }
    return m;
}

static Move *gen_castling(const Position *p, Move *m) {
    int us = p->side, them = us ^ 1;
    if (us == WHITE) {
        if ((p->castle & CASTLE_WK) && !(p->all & (BB(5) | BB(6))) && !attacked(p, 4, them) &&
            !attacked(p, 5, them))
            m = add(m, 4, 6, 0);
        if ((p->castle & CASTLE_WQ) && !(p->all & (BB(1) | BB(2) | BB(3))) && !attacked(p, 4, them) &&
            !attacked(p, 3, them))
            m = add(m, 4, 2, 0);
    } else {
        if ((p->castle & CASTLE_BK) && !(p->all & (BB(61) | BB(62))) && !attacked(p, 60, them) &&
            !attacked(p, 61, them))
            m = add(m, 60, 62, 0);
        if ((p->castle & CASTLE_BQ) && !(p->all & (BB(57) | BB(58) | BB(59))) &&
            !attacked(p, 60, them) && !attacked(p, 59, them))
            m = add(m, 60, 58, 0);
    }
    return m;
}

int gen_moves(const Position *p, Move *list, bool captures_only) {
    int us = p->side;
    Move *m = list;
    Bitboard targets = captures_only ? p->occ[us ^ 1] : ~p->occ[us];
    m = gen_pawns(p, m, captures_only);
    for (int type = KNIGHT; type <= KING; type++) m = gen_piece_moves(p, m, type, targets);
    if (!captures_only) m = gen_castling(p, m);
    return (int)(m - list);
}

int gen_legal(Position *p, Move *list) {
    Move pseudo[MAX_MOVES];
    int n = gen_moves(p, pseudo, false), k = 0;
    for (int i = 0; i < n; i++) {
        if (!make_move(p, pseudo[i])) continue;
        unmake_move(p);
        list[k++] = pseudo[i];
    }
    return k;
}

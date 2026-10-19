#include <string.h>

#include "movegen.h"
#include "notation.h"

void square_to_str(int sq, char *buf) {
    buf[0] = (char)('a' + FILE_OF(sq));
    buf[1] = (char)('1' + RANK_OF(sq));
    buf[2] = 0;
}

void move_to_uci(Move m, char *buf) {
    if (m == MOVE_NONE) {
        strcpy(buf, "0000");
        return;
    }
    square_to_str(MOVE_FROM(m), buf);
    square_to_str(MOVE_TO(m), buf + 2);
    static const char promo_chars[] = " nbrq";
    int pr = MOVE_PROMO(m);
    if (pr >= KNIGHT && pr <= QUEEN) {
        buf[4] = promo_chars[pr];
        buf[5] = 0;
    }
}

Move parse_uci_move(Position *p, const char *s) {
    if (strlen(s) < 4) return MOVE_NONE;
    Move list[MAX_MOVES];
    int n = gen_legal(p, list);
    for (int i = 0; i < n; i++) {
        char buf[8];
        move_to_uci(list[i], buf);
        if (strncmp(buf, s, strlen(buf)) == 0 && (s[strlen(buf)] == 0 || s[strlen(buf)] == ' '))
            return list[i];
    }
    return MOVE_NONE;
}

void move_to_san(Position *p, Move m, char *buf) {
    int from = MOVE_FROM(m), to = MOVE_TO(m), promo = MOVE_PROMO(m);
    int pc = p->mailbox[from];
    int type = PIECE_TYPE(pc);
    char *o = buf;

    if (type == KING && (to - from == 2 || from - to == 2)) {
        o += sprintf(o, to > from ? "O-O" : "O-O-O");
    } else {
        bool capture = p->mailbox[to] != NO_PIECE || (type == PAWN && FILE_OF(from) != FILE_OF(to));
        if (type == PAWN) {
            if (capture) *o++ = (char)('a' + FILE_OF(from));
        } else {
            *o++ = "?NBRQK"[type];
            Move list[MAX_MOVES];
            int n = gen_legal(p, list);
            bool same_file = false, same_rank = false, ambiguous = false;
            for (int i = 0; i < n; i++) {
                int f2 = MOVE_FROM(list[i]);
                if (list[i] == m || MOVE_TO(list[i]) != to || p->mailbox[f2] != pc) continue;
                ambiguous = true;
                if (FILE_OF(f2) == FILE_OF(from)) same_file = true;
                if (RANK_OF(f2) == RANK_OF(from)) same_rank = true;
            }
            if (ambiguous) {
                if (!same_file) *o++ = (char)('a' + FILE_OF(from));
                else if (!same_rank) *o++ = (char)('1' + RANK_OF(from));
                else {
                    *o++ = (char)('a' + FILE_OF(from));
                    *o++ = (char)('1' + RANK_OF(from));
                }
            }
        }
        if (capture) *o++ = 'x';
        square_to_str(to, o);
        o += 2;
        if (promo) {
            *o++ = '=';
            *o++ = "?NBRQK"[promo];
        }
    }
    *o = 0;

    if (make_move(p, m)) {
        if (in_check(p)) {
            Move replies[MAX_MOVES];
            *o++ = gen_legal(p, replies) == 0 ? '#' : '+';
            *o = 0;
        }
        unmake_move(p);
    }
}

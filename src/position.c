#include <ctype.h>
#include <string.h>

#include "position.h"
#include "eval.h"

uint64_t z_piece[12][64];
uint64_t z_castle[16];
uint64_t z_ep[8];
uint64_t z_side;

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;

static uint64_t rng_next(void) {
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return rng_state * 0x2545F4914F6CDD1DULL;
}

void engine_init(void) {
    static bool done = false;
    if (done) return;
    done = true;
    bb_init();
    eval_init();
    for (int pc = 0; pc < 12; pc++)
        for (int sq = 0; sq < 64; sq++) z_piece[pc][sq] = rng_next();
    for (int i = 0; i < 16; i++) z_castle[i] = rng_next();
    for (int i = 0; i < 8; i++) z_ep[i] = rng_next();
    z_side = rng_next();
}

void pos_clear(Position *p) {
    memset(p, 0, sizeof *p);
    memset(p->mailbox, NO_PIECE, sizeof p->mailbox);
    p->ep = NO_SQUARE;
    p->fullmove = 1;
}

uint64_t pos_compute_hash(const Position *p) {
    uint64_t h = 0;
    for (int sq = 0; sq < 64; sq++)
        if (p->mailbox[sq] != NO_PIECE) h ^= z_piece[p->mailbox[sq]][sq];
    h ^= z_castle[p->castle];
    if (p->ep != NO_SQUARE) h ^= z_ep[FILE_OF(p->ep)];
    if (p->side == BLACK) h ^= z_side;
    return h;
}

static const char piece_chars[] = "PNBRQKpnbrqk";

static int piece_from_char(char c) {
    const char *s = strchr(piece_chars, c);
    return (s && c) ? (int)(s - piece_chars) : -1;
}

static void put_raw(Position *p, int pc, int sq) {
    Bitboard b = BB(sq);
    p->pc[pc] |= b;
    p->occ[PIECE_COLOR(pc)] |= b;
    p->all |= b;
    p->mailbox[sq] = (uint8_t)pc;
}

bool pos_set_fen(Position *p, const char *fen) {
    pos_clear(p);
    const char *s = fen;
    int rank = 7, file = 0;
    for (; *s && *s != ' '; s++) {
        char c = *s;
        if (c == '/') {
            if (file != 8 || rank == 0) return false;
            rank--;
            file = 0;
        } else if (isdigit((unsigned char)c)) {
            file += c - '0';
            if (file > 8) return false;
        } else {
            int pc = piece_from_char(c);
            if (pc < 0 || file > 7) return false;
            put_raw(p, pc, SQ(file, rank));
            file++;
        }
    }
    if (rank != 0 || file != 8) return false;
    while (*s == ' ') s++;
    if (*s == 'w') p->side = WHITE;
    else if (*s == 'b') p->side = BLACK;
    else return false;
    s++;
    while (*s == ' ') s++;
    if (*s == '-') {
        s++;
    } else {
        for (; *s && *s != ' '; s++) {
            switch (*s) {
            case 'K': p->castle |= CASTLE_WK; break;
            case 'Q': p->castle |= CASTLE_WQ; break;
            case 'k': p->castle |= CASTLE_BK; break;
            case 'q': p->castle |= CASTLE_BQ; break;
            default: return false;
            }
        }
    }
    while (*s == ' ') s++;
    if (*s == '-') {
        s++;
    } else if (*s >= 'a' && *s <= 'h' && s[1] >= '1' && s[1] <= '8') {
        p->ep = SQ(s[0] - 'a', s[1] - '1');
        s += 2;
    } else if (*s) {
        return false;
    }
    int hm = 0, fm = 1;
    if (sscanf(s, "%d %d", &hm, &fm) >= 1) {
        p->halfmove = hm < 0 ? 0 : hm;
        p->fullmove = fm < 1 ? 1 : fm;
    }
    if (popcount(p->pc[MAKE_PIECE(WHITE, KING)]) != 1 ||
        popcount(p->pc[MAKE_PIECE(BLACK, KING)]) != 1)
        return false;
    /* Drop castling rights that do not match the pieces on the board. */
    if (!(p->pc[MAKE_PIECE(WHITE, KING)] & BB(4)) || !(p->pc[MAKE_PIECE(WHITE, ROOK)] & BB(7)))
        p->castle &= ~CASTLE_WK;
    if (!(p->pc[MAKE_PIECE(WHITE, KING)] & BB(4)) || !(p->pc[MAKE_PIECE(WHITE, ROOK)] & BB(0)))
        p->castle &= ~CASTLE_WQ;
    if (!(p->pc[MAKE_PIECE(BLACK, KING)] & BB(60)) || !(p->pc[MAKE_PIECE(BLACK, ROOK)] & BB(63)))
        p->castle &= ~CASTLE_BK;
    if (!(p->pc[MAKE_PIECE(BLACK, KING)] & BB(60)) || !(p->pc[MAKE_PIECE(BLACK, ROOK)] & BB(56)))
        p->castle &= ~CASTLE_BQ;
    p->hash = pos_compute_hash(p);
    return true;
}

void pos_startpos(Position *p) { pos_set_fen(p, STARTPOS_FEN); }

void pos_to_fen(const Position *p, char *buf, size_t n) {
    char out[128];
    size_t k = 0;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            int pc = p->mailbox[SQ(f, r)];
            if (pc == NO_PIECE) {
                empty++;
                continue;
            }
            if (empty) out[k++] = (char)('0' + empty);
            empty = 0;
            out[k++] = piece_chars[pc];
        }
        if (empty) out[k++] = (char)('0' + empty);
        if (r) out[k++] = '/';
    }
    out[k] = 0;
    char castle[5] = "";
    size_t c = 0;
    if (p->castle & CASTLE_WK) castle[c++] = 'K';
    if (p->castle & CASTLE_WQ) castle[c++] = 'Q';
    if (p->castle & CASTLE_BK) castle[c++] = 'k';
    if (p->castle & CASTLE_BQ) castle[c++] = 'q';
    if (!c) castle[c++] = '-';
    castle[c] = 0;
    char ep[3] = "-";
    if (p->ep != NO_SQUARE) {
        ep[0] = (char)('a' + FILE_OF(p->ep));
        ep[1] = (char)('1' + RANK_OF(p->ep));
        ep[2] = 0;
    }
    snprintf(buf, n, "%s %c %s %s %d %d", out, p->side == WHITE ? 'w' : 'b', castle, ep,
             p->halfmove, p->fullmove);
}

void pos_print(const Position *p, FILE *out) {
    for (int r = 7; r >= 0; r--) {
        fprintf(out, "%d ", r + 1);
        for (int f = 0; f < 8; f++) {
            int pc = p->mailbox[SQ(f, r)];
            fprintf(out, " %c", pc == NO_PIECE ? '.' : piece_chars[pc]);
        }
        fputc('\n', out);
    }
    fprintf(out, "\n   a b c d e f g h\n");
    char fen[128];
    pos_to_fen(p, fen, sizeof fen);
    fprintf(out, "fen: %s\nhash: %016llx\n", fen, (unsigned long long)p->hash);
}

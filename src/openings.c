#include <stdlib.h>
#include <string.h>

#include "movegen.h"
#include "notation.h"
#include "openings.h"

static const char *const LINES[] = {
    "e2e4 e7e5 g1f3 b8c6",         "e2e4 c7c5 g1f3 d7d6",        "e2e4 e7e6 d2d4 d7d5",
    "e2e4 c7c6 d2d4 d7d5",         "d2d4 d7d5 c2c4 e7e6",        "d2d4 g8f6 c2c4 g7g6",
    "d2d4 g8f6 c2c4 e7e6",         "c2c4 e7e5 b1c3 g8f6",        "g1f3 d7d5 g2g3 g8f6",
    "e2e4 e7e5 g1f3 g8f6",         "d2d4 d7d5 g1f3 g8f6",        "e2e4 d7d6 d2d4 g8f6",
    "d2d4 f7f5 g2g3 g8f6",         "e2e4 e7e5 f1c4 g8f6",        "e2e4 c7c5 b1c3 b8c6",
    "d2d4 g8f6 g1f3 e7e6",         "e2e4 g7g6 d2d4 f8g7",        "c2c4 g8f6 b1c3 e7e6",
    "e2e4 e7e5 b1c3 g8f6",         "d2d4 d7d5 c2c4 c7c6",        "e2e4 c7c5 c2c3 d7d5",
    "g1f3 g8f6 c2c4 b7b6",         "e2e4 e7e6 d2d4 d7d5 b1c3 g8f6", "d2d4 e7e6 e2e4 d7d5",
};

int opening_count(void) { return (int)(sizeof LINES / sizeof *LINES); }

const char *opening_line(int index) { return index >= 0 && index < opening_count() ? LINES[index] : NULL; }

bool opening_position(Position *p, int index) {
    const char *line = opening_line(index);
    if (!line) return false;
    pos_startpos(p);
    char buf[128];
    strncpy(buf, line, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        Move m = parse_uci_move(p, tok);
        if (m == MOVE_NONE || !make_move(p, m)) return false;
    }
    return true;
}

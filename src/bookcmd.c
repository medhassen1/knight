#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "book.h"
#include "notation.h"
#include "util.h"

static void usage(void) {
    fprintf(stderr,
            "usage:\n"
            "  knight book build INPUT OUTPUT [--plies N] [--min-count N]\n"
            "      read games (PGN-like text, SAN or UCI moves) and write a book\n"
            "  knight book probe FILE [FEN] [--seed N]\n"
            "      list the book moves for a position (default: the start) and draw one\n"
            "  knight book info FILE\n"
            "      entry and position counts\n");
}

static int cmd_build(int argc, char **argv) {
    if (argc < 5) {
        usage();
        return 2;
    }
    int plies = 16, min_count = 1;
    for (int i = 5; i < argc; i += 2) {
        if (i + 1 >= argc) {
            fprintf(stderr, "error: %s needs a value\n", argv[i]);
            return 2;
        }
        if (strcmp(argv[i], "--plies") == 0) plies = atoi(argv[i + 1]);
        else if (strcmp(argv[i], "--min-count") == 0) min_count = atoi(argv[i + 1]);
        else {
            fprintf(stderr, "error: unknown option %s\n", argv[i]);
            return 2;
        }
    }
    if (plies < 1 || min_count < 1) {
        fprintf(stderr, "error: --plies and --min-count must be at least 1\n");
        return 2;
    }
    char err[200] = "";
    BookBuildStats st;
    int n = book_build(argv[3], argv[4], plies, min_count, &st, err, sizeof err);
    if (n < 0) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    printf("read %d games, used %d plies; wrote %d entries for %d positions to %s\n", st.games, st.plies_used, st.entries, st.positions, argv[4]);
    return 0;
}

static int cmd_info(int argc, char **argv) {
    if (argc < 4) {
        usage();
        return 2;
    }
    char err[200] = "";
    Book *b = book_load(argv[3], err, sizeof err);
    if (!b) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    printf("%s: %zu entries, %zu positions\n", argv[3], book_size(b), book_positions(b));
    book_free(b);
    return 0;
}

static int cmd_probe(int argc, char **argv) {
    if (argc < 4) {
        usage();
        return 2;
    }
    uint64_t seed = (uint64_t)now_ms();
    char fen[128] = "";
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = strtoull(argv[++i], NULL, 10);
        } else if (strlen(fen) + strlen(argv[i]) + 2 < sizeof fen) {
            if (fen[0]) strcat(fen, " ");
            strcat(fen, argv[i]);
        }
    }
    static Position p;
    if (fen[0] ? !pos_set_fen(&p, fen) : (pos_startpos(&p), false)) {
        fprintf(stderr, "error: invalid FEN: %s\n", fen);
        return 2;
    }
    char err[200] = "";
    Book *b = book_load(argv[3], err, sizeof err);
    if (!b) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    BookEntry e[MAX_MOVES];
    int n = book_moves(b, &p, e, MAX_MOVES);
    if (n == 0) {
        printf("not in the book\n");
        book_free(b);
        return 1;
    }
    unsigned total = 0;
    for (int i = 0; i < n; i++) total += e[i].weight;
    for (int i = 0; i < n; i++) {
        char san[16];
        move_to_san(&p, e[i].move, san);
        printf("%-8s weight %5u  %5.1f%%\n", san, (unsigned)e[i].weight, 100.0 * e[i].weight / total);
    }
    uint64_t rng = seed;
    Move m = book_pick(b, &p, &rng);
    char san[16];
    move_to_san(&p, m, san);
    printf("pick (seed %llu): %s\n", (unsigned long long)seed, san);
    book_free(b);
    return 0;
}

int book_command(int argc, char **argv) {
    if (argc < 3) {
        usage();
        return 2;
    }
    if (strcmp(argv[2], "build") == 0) return cmd_build(argc, argv);
    if (strcmp(argv[2], "probe") == 0) return cmd_probe(argc, argv);
    if (strcmp(argv[2], "info") == 0) return cmd_info(argc, argv);
    usage();
    return 2;
}

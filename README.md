# Knight

A UCI chess engine written in C11 with nothing but the standard C library and libm. Knight is small
enough to read in an afternoon and strong enough to be a fun opponent: it
searches millions of positions per second and plays sensible, if not yet
brilliant, chess.

```
$ ./knight selfplay 50 20
1. Nc3 Nc6 2. Nf3 d5 3. e3 e5 4. Bb5 Bg4 5. Bxc6+ bxc6 6. d3 Nf6 ...
```

## Features

- Bitboard board representation with classical ray-based slider attacks
  (no magic tables to generate, easy to verify)
- Fully legal move generation: castling, en passant, promotion, pins, checks
- Make/unmake with incremental Zobrist hashing
- `perft` verified against the published reference counts
- Iterative deepening negamax with principal variation search, aspiration
  windows, null-move pruning, late move reductions, futility and reverse
  futility pruning, history and counter-move ordering, static exchange
  evaluation, a bucketed transposition table with ageing, quiescence search,
  check extensions and mate-distance pruning. Each technique has a measured
  Elo value in `docs/SEARCH.md` and can be switched off, including from the
  match runner
- Tapered evaluation: mobility, pawn structure (with a pawn hash table),
  passed pawns, king safety, bishop pair, rook files, outposts, endgame
  scaling and mop-up, with a term-by-term breakdown (`docs/EVAL.md`)
- A match runner to compare evaluations and an EPD tactics runner. The full
  evaluation beats the day-1 one by about 107 Elo at equal time per move
  (768 games; details and per-term numbers in `docs/EVAL.md`)
- Draw rules: fifty moves, repetition, insufficient material
- UCI protocol including `go depth|movetime|wtime|btime|nodes|mate|infinite|searchmoves`,
  `stop` during a search, and the `Hash`, `Clear Hash` and `Threads` options
- UCI and SAN move notation

## Build and run

```bash
make            # builds ./knight
make test       # unit tests, UCI session test, CLI test
make debug      # same tests with AddressSanitizer and UBSan
```

Knight speaks UCI on stdin/stdout, so it works with any UCI front end (Arena,
Cute Chess, lichess-bot, ...). It also has a few direct commands:

```bash
./knight perft 5                       # 4865609 nodes from the start position
./knight divide 3 "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
./knight bench 6                       # fixed-depth search benchmark
./knight bench 8 --features all,-lmr   # the same without late move reductions
./knight selfplay 100 120              # self-play game, 100 ms per move
./knight eval "4k3/8/8/8/8/8/8/3QK3 w - - 0 1"   # score broken down by term
./knight match --games 48 --depth 5    # new evaluation against the day-1 one
./knight match --a full --b full --nodes 100000 --b-features all,-lmr   # what is LMR worth?
./knight epd tests/epd/tactics.epd     # tactics suite
```

A UCI session looks like this:

```
position startpos moves e2e4 e7e5
go depth 6
info depth 6 seldepth 17 score cp 18 nodes 6798 nps 1699500 hashfull 0 time 4 pv b1c3 b8c6 g1f3 g8f6 d2d4 d7d6
bestmove b1c3
```

## Source layout

```
src/types.h       moves, pieces, squares
src/bitboard.*    attack tables and slider attacks
src/position.*    board state, FEN, Zobrist keys
src/makemove.c    make/unmake, attack detection, draw rules
src/movegen.*     pseudo-legal and legal move generation
src/notation.*    UCI and SAN move text
src/perft.*       move generation verification
src/eval.c        tapered evaluation and its per-term trace
src/eval_classic.* the day-1 material and piece-square evaluation
src/pawns.*       pawn structure and the pawn hash table
src/openings.*    opening lines for varied games
src/match.*       evaluation-vs-evaluation match runner
src/epd.*         EPD suite runner
src/see.*         static exchange evaluation
src/tt.*          transposition table: aged buckets
src/search.*      iterative deepening search, pruning and reductions
src/uci.*         UCI protocol loop
src/bench.*       benchmark and self-play drivers
src/main.c        command line entry point
scripts/          parallel match and ablation runners
tests/            unit tests, UCI session and CLI tests
docs/             architecture, search and evaluation notes, benchmarks, roadmap
```

See `docs/ARCHITECTURE.md` for how the pieces fit together and
`docs/ROADMAP.md` for what is planned.

## License

MIT, see [LICENSE](LICENSE).

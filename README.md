# Knight

A UCI chess engine written in C11 with nothing but the standard C library and
libm. Knight is small enough to read in an afternoon, and it comes with the tools
needed to find out whether a change made it stronger: a match runner with
confidence intervals and a sequential test, a self-play data generator, an
evaluation tuner and an opening book builder.

```
$ ./knight selfplay 50 20
1. Nc3 Nc6 2. Nf3 d5 3. e3 e5 4. Bb5 Bg4 5. Bxc6+ bxc6 6. d3 Nf6 ...
```

## Strength and speed

Measured by self-play against its own earlier versions at 40 ms per move
(`docs/BENCHMARKS.md`; no independent engine was available, so there is no
absolute rating):

| Build | Elo against the previous build | 95% interval |
| --- | ---: | --- |
| Day 2 (full evaluation) | +106 | [+73, +140] |
| Day 3 (modern search) | +175 | [+145, +207] |
| Day 4 (speed, tuned weights) | +60 | [+41, +79] |

Day 4 against day 1 directly: **+295 Elo [+257, +339]**. The search runs at about
2.4 million nodes per second on one core; move generation at about 58 million
nodes per second (`perft 5` in 83 ms).

## Features

- Bitboards with **magic** slider attacks; fully legal move generation; make/unmake
  with incremental Zobrist hashing; `perft` checked against published counts
- Iterative deepening negamax with principal variation search, aspiration
  windows, null-move pruning, late move reductions, futility, reverse futility
  and delta pruning, history and counter-move ordering, static exchange
  evaluation, a bucketed transposition table with ageing, quiescence search,
  check extensions and mate-distance pruning. Each technique has a measured
  Elo value in `docs/SEARCH.md` and can be switched off
- Tapered evaluation (mobility, pawn structure with a pawn hash, passed pawns,
  king safety, bishop pair, rooks, outposts, endgame scaling, mop-up) with a
  per-term breakdown, per-term weights **tuned on 172 000 self-play positions**
  and a position-hash result cache (`docs/EVAL.md`, `docs/TUNING.md`)
- Time management from the clock, increment and moves to go, a move overhead
  option, pondering, and simulated and real-clock tests that it never flags
  (`docs/TIME.md`)
- Opening book in its own binary format, built from PGN-like text
  (`docs/BOOK.md`)
- UCI input that survives malformed commands, over-long lines and binary noise
  (`docs/UCI.md`)
- Draw rules: fifty moves, repetition, insufficient material; UCI and SAN notation

## Testing strength

`knight match` plays games and reports wins, draws, losses, score and an Elo
estimate with a 95% interval. It can compare evaluations, switched-off terms,
search features and weight sets in-process, or two UCI engine processes under
real clocks, with a referee that punishes illegal moves, crashes and flagging.
`--sprt` stops as soon as a sequential test decides, `--concurrency` plays games
in parallel workers and `--pgn` saves them (`docs/MATCH.md`).

```bash
# Is the tuned evaluation better than the plain one? 1000 games, 10 at a time.
./knight match --a-weights shipped --b-weights neutral --nodes 20000 --games 1000 --concurrency 10
# Stop as soon as +10 Elo is confirmed or ruled out.
./knight match --b-features all,-lmr --movetime 50 --games 4000 --sprt 0 10 --concurrency 8
```

## Build and run

```bash
make            # builds ./knight
make test       # unit tests, UCI, CLI, robustness, book and regression-guard scripts
make debug      # the same under AddressSanitizer and UBSan
```

Knight speaks UCI on stdin/stdout, so it works with any UCI front end (Arena,
Cute Chess, lichess-bot, ...). Useful options: `Hash`, `Move Overhead`, `Ponder`,
`OwnBook`, `EvalWeights`. Release archives (`scripts/package.sh`, built by the
tag-triggered workflow) include the book, the documents and a man page.

```bash
./knight perft 5                       # 4865609 nodes from the start position
./knight bench 11                      # fixed-depth search benchmark
./knight eval "4k3/8/8/8/8/8/8/3QK3 w - - 0 1"   # score broken down by term
./knight epd tests/epd/tactics.epd     # tactics suite
./knight datagen --out data.epd --games 9000 --nodes 3000 --concurrency 10
./knight tune data.epd --lambda 0.00003 --out weights.txt
./knight book build book/openings.txt book/knight.kbk
./knight --help                        # every command and option; man docs/knight.1
```

A UCI session:

```
position startpos moves e2e4 e7e5
go depth 6
info depth 6 seldepth 17 score cp 18 nodes 6798 nps 1699500 hashfull 0 time 4 pv b1c3 b8c6 g1f3 g8f6 d2d4 d7d6
bestmove b1c3
```

## Source layout

```
src/types.h bitboard.* position.* makemove.c movegen.* notation.* perft.*   board and moves
src/eval.c eval_classic.* pawns.*                                          evaluation
src/see.* tt.* search.* timeman.*                                          search and clocks
src/uci.* book.* bookcmd.c                                                 protocol and book
src/match.* duel.c uciclient.* sprt.* pgn.* openings.*                     strength testing
src/datagen.* tune.*                                                       tuning
src/epd.* bench.* main.c                                                   drivers
book/             opening lines and the built book
scripts/          ladder, benchmark tables, packaging, docs checks, parallel runners
tests/            unit tests, UCI/CLI/robustness/book/guard scripts, mock engine
docs/             the documents below and a man page
```

## Documents

[Architecture](docs/ARCHITECTURE.md) is the place to start. Then
[Search](docs/SEARCH.md), [Evaluation](docs/EVAL.md), [Time management](docs/TIME.md),
[Opening book](docs/BOOK.md), [Match runner](docs/MATCH.md), [Tuning](docs/TUNING.md),
[UCI](docs/UCI.md), [Benchmarks](docs/BENCHMARKS.md) and the [roadmap](docs/ROADMAP.md).
Changes are in the [changelog](CHANGELOG.md); how to contribute is in
[CONTRIBUTING.md](CONTRIBUTING.md).

## License

MIT, see [LICENSE](LICENSE).

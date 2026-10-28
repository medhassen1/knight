# Changelog

## [0.1.0] - 2026-10-29

First release. The engine, its test tools and the measurements behind them are
described day by day below; the short version, from `docs/BENCHMARKS.md`:
the final build beats the day-1 engine by +295 Elo [+257, +339] (400 games,
40 ms per move), searches about 2.4 million nodes per second, passes perft for
six reference positions and runs 697 000 unit-test checks plus five script
suites, also under AddressSanitizer and UBSan. Release archives contain the
binary, the opening book, the documents and a man page.


### Day 4: playing real games (and day 5: release)
- **Time management** (`src/timeman.c`, `docs/TIME.md`): soft and hard limits from
  the clock, increment, `movestogo` and a `Move Overhead` option (default 30 ms);
  panic mode; early stop for forced moves; and an optional `Time Feedback`
  (`stretch` thinks longer when the best move keeps changing or the score drops,
  `full` also shortens settled moves and stops early on "easy" moves). The
  feedback was measured in 800- to 1 000-game matches and is off by default: `full`
  lost 18 to 27 Elo and `stretch` was +14 and -11 against `off`. The hard limit
  always leaves the overhead on the clock; simulated and real-clock games never
  flag. `go movetime` now subtracts the overhead.
- **Pondering**: `go ponder`, `ponderhit`, the `Ponder` option and a `ponder` move
  in `bestmove`.
- **UCI hardening**: numbers are parsed strictly, malformed `go` and `setoption`
  commands are reported and survive, an over-long line or a last line without a
  newline no longer blocks the reader, a `go` whose limits were all malformed
  searches for one second instead of forever. `tests/uci_robust.sh` feeds hostile
  input, random bytes and long lines to the real binary.
- **Opening book** (`docs/BOOK.md`): own binary format, `knight book build|probe|info`
  from PGN-like text, weighted seeded picks, options `OwnBook`, `BookFile` and
  `Book Seed`; a bundled book of 87 lines whose rebuild from `book/openings.txt`
  is checked byte for byte.
- **Match runner** (`docs/MATCH.md`): SPRT stopping rule with a minimum number of
  games, parallel worker processes (`--concurrency`), PGN output, per-player
  evaluation weights, and UCI engine processes with real clocks (`--engine-a`,
  `--engine-b`, `--tc`) judged by a referee that enforces legality, time and
  crashes. `scripts/ladder.sh` replays the Elo ladder from git history.
- **Tuning** (`docs/TUNING.md`): `knight datagen` (also `knight selfplay --out`)
  writes labelled quiet positions from self-play; `knight tune` fits a middlegame
  and an endgame weight for each evaluation term by coordinate descent with a
  held-out set and optional regularisation; the tuned table ships as the default
  (`EvalWeights` option, `--a-weights`, `bench --weights`). Against the neutral
  weights: +35 Elo [+19, +52] at 20 000 nodes per move, +25 [+7, +43] at 30 ms,
  +30 [+12, +49] at 40 ms through UCI; not significant (+6) at 3 000 nodes.
- **Speed**: magic bitboards, an evaluation result cache keyed by position hash and
  a transposition table prefetch make the search about 25-35% faster with identical
  node counts; against the day-3 build with the same search and evaluation that is
  worth +22 Elo [+4, +41] at 40 ms per move.
- **Regression guards** (`tests/guards.sh`, `make guard`): published perft counts
  for six positions, the benchmark fingerprints for neutral and shipped weights,
  and loose speed floors.
- **Release** (day 5): benchmark and Elo history in `docs/BENCHMARKS.md`
  (`scripts/ladder.sh`, `scripts/bench_table.sh`), a rewritten README, a man page,
  `scripts/check_docs.sh`, CI with gcc and clang under `-Werror`, a sanitizer job,
  a documentation job and a packaged-archive check, and a tag-triggered release
  workflow (`scripts/package.sh`).
- Behaviour changes: the engine starts with the tuned weights, so benchmark node
  counts changed (depth 6: 63 201 with neutral weights, 52 352 shipped); `go
  movetime M` searches for about `M` minus the overhead.

### Day 3: search
- Principal variation search, late move reductions, null-move pruning,
  aspiration windows, history and counter-move ordering, static exchange
  evaluation (for ordering and for skipping losing captures in quiescence),
  futility, reverse futility and delta pruning, razoring and internal iterative
  reduction. `docs/SEARCH.md` gives the parameters and a measured value for
  each. Every technique is a bit in `search.h` and can be switched off:
  `knight bench --features LIST`, `knight match --a-features LIST --b-features LIST`.
- Measured with node-limited matches (774 games per row): the default set beats
  the search without any technique by +253 Elo [+230, +278]; at 50 ms per move
  it is +213 [+192, +236] (768 games; an earlier busy-machine run gave +159).
  Razoring and internal iterative reduction measured +2 Elo each and are off by default.
- Transposition table: four-entry buckets, ageing, value-based replacement,
  `hashfull`.
- Repetition below the root counts as a draw at once; positions from before the
  root need two earlier occurrences. Null moves cannot see across repetition.
- The check extension is capped (`ply < 2 * depth + 4`) and switchable.
- UCI: `info seldepth` and `hashfull`, `go mate N`, `go searchmoves ...`, the
  `Threads` option (accepted, ignored) and `Clear Hash`.
- `knight bench` takes `--features`; `scripts/match_par.sh` and
  `scripts/ablate.sh` run matches in parallel and measure each technique.
- Tests: exchange evaluation, null moves, table buckets and ageing, and for every
  configuration legality, determinism, node limits and mate scores checked
  against an exhaustive mate-in-N proof; a pinned benchmark fingerprint; recalled
  Win At Chess positions; a long self-play legality check.
- Behaviour changes: `--features none` now also removes check extensions, so its
  node counts differ from the day-2 search. Per-node cost rose from about 5.6 to
  2.0 million nodes per second (`docs/BENCHMARKS.md`).

### Day 2: evaluation
- Tapered evaluation with mobility, pawn structure (pawn hash table), passed
  pawns with king proximity, king safety, bishop pair, rook files, outposts,
  tempo, endgame scaling and mop-up. See `docs/EVAL.md`.
- `knight eval` and the UCI `eval` command print a per-term breakdown.
- `knight match`: plays the full evaluation against the day-1 one (or one term
  switched off) with seeded openings and an Elo estimate. Result: +107 Elo
  [+84, +131] at equal time per move over 768 games.
- `knight epd FILE` and a hand-made tactics suite in `tests/epd`.
- Lazy evaluation in quiescence and `-mpopcnt` on x86-64 recovered most of the
  evaluation's cost (5.0 against 2.2 million nodes per second).
- Evaluation tests: per-term behaviour, phase, scaling, trace consistency,
  colour symmetry over random games, lazy evaluation and match statistics.
- The day-1 evaluation is kept as `eval_classic` for comparison matches.
- `evaluate()` now includes a small tempo bonus, so the start position scores
  a few centipawns for the side to move instead of 0.
- The `eval` CLI command prints a table instead of a single number.
- Linking now needs the C math library (`-lm`) for the Elo calculation.

### Added
- Bitboard board representation with ray-based slider attacks.
- Legal move generation, make/unmake, Zobrist hashing, perft verified against
  the published counts for the start position, Kiwipete and positions 3 to 6.
- UCI and SAN move notation; fifty-move, repetition and insufficient-material draws.
- Material and piece-square evaluation.
- Iterative deepening alpha-beta search with transposition table, quiescence,
  check extensions, mate distance pruning, MVV-LVA and killer ordering.
- UCI protocol loop with in-search `stop`, `quit` and `isready` handling.
- `perft`, `divide`, `bench`, `selfplay` and `eval` commands.
- Unit tests, randomized game invariants, a scripted UCI session test and a CLI test.

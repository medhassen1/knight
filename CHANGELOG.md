# Changelog

## [Unreleased]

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

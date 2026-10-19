# Roadmap

Knight is built over five days. Each day ends with a green test suite and a
push.

## Day 1: a complete, correct engine
- [x] Bitboards, ray-based slider attacks, knight/king/pawn tables
- [x] FEN parsing and printing, Zobrist hashing
- [x] Legal move generation, make/unmake, perft against reference counts
- [x] UCI and SAN notation
- [x] Draw rules: fifty moves, repetition, insufficient material
- [x] Material and piece-square evaluation
- [x] Alpha-beta with iterative deepening, quiescence, TT, killers, MVV-LVA
- [x] UCI loop with `stop` handling, `bench`, `selfplay`, `eval`, `perft`
- [x] Unit tests, randomized invariant tests, scripted UCI session, CLI tests, CI workflow

## Day 2: a better evaluation
- [ ] Tapered middlegame/endgame scores
- [ ] Mobility
- [ ] King safety (pawn shield, attackers near the king)
- [ ] Pawn structure: doubled, isolated, passed pawns
- [ ] Bishop pair, rook on open file, knight outposts
- [ ] Evaluation unit tests and a symmetry fuzz test

## Day 3: a stronger search
- [ ] Null-move pruning
- [ ] Late move reductions
- [ ] Aspiration windows
- [ ] History heuristic and counter moves
- [ ] Static exchange evaluation for capture ordering
- [ ] Principal variation search

## Day 4: playing real games
- [ ] Time management using increment, moves to go and search stability
- [ ] Opening book (polyglot-style or a built-in line table)
- [ ] Texel-style tuning harness for evaluation weights
- [ ] Self-play match runner with SPRT-style reporting

## Day 5: release
- [ ] Benchmarks and nodes-per-second history
- [ ] Documentation pass
- [ ] CI matrix and release builds

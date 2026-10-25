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
- [x] Tapered middlegame/endgame scores
- [x] Mobility
- [x] King safety (pawn shield, attackers near the king)
- [x] Pawn structure: doubled, isolated, passed pawns
- [x] Bishop pair, rook on open file, knight outposts
- [x] Evaluation unit tests and a symmetry fuzz test
- [x] Per-term evaluation breakdown (`knight eval`, UCI `eval`) and a pawn hash table
- [x] Endgame knowledge: drawish scaling, opposite-coloured bishops, mop-up
- [x] Match runner with Elo estimate, term ablation and seeded openings (`knight match`)
- [x] EPD tactics runner and a bundled suite (`knight epd`)
- [x] Lazy evaluation in quiescence and hardware popcount

## Day 3: a stronger search
- [x] Principal variation search
- [x] Null-move pruning
- [x] Late move reductions
- [x] Aspiration windows
- [x] History heuristic and counter moves
- [x] Static exchange evaluation for capture ordering and quiescence pruning
- [x] Futility, reverse futility and delta pruning
- [x] Razoring and internal iterative reduction (implemented, measured neutral, off by default)
- [x] Bucketed transposition table with ageing
- [x] Repetition below the root, capped check extensions, mate-distance pruning
- [x] UCI: `seldepth`, `hashfull`, `go mate`, `go searchmoves`, `Threads` and `Clear Hash`
- [x] Every technique switchable; ablation matches for each (`docs/SEARCH.md`)
- [x] Search tests against an exhaustive mate oracle, benchmark fingerprint, Win At Chess suite

## Day 4: playing real games
- [ ] Time management using increment, moves to go and search stability
- [ ] Opening book (polyglot-style or a built-in line table)
- [ ] Texel-style tuning harness for evaluation weights
- [ ] SPRT-style stopping rule for the match runner (the runner itself exists)

## Day 5: release
- [ ] Benchmarks and nodes-per-second history
- [ ] Documentation pass
- [ ] CI matrix and release builds

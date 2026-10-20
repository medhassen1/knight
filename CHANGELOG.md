# Changelog

## [Unreleased]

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

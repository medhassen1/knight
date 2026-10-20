# Architecture

Knight is a stack of small modules; each layer depends only on the ones above
it in this list.

```
types.h      moves, pieces, squares, limits
bitboard.*   attack tables, slider attacks
position.*   board state, FEN, Zobrist keys
makemove.c   make/unmake, attacked(), draw rules
movegen.*    pseudo-legal and legal move lists
notation.*   UCI and SAN text
perft.*      correctness oracle for movegen
eval.*       static evaluation
tt.*         transposition table
search.*     iterative deepening alpha-beta
uci.*        protocol loop, input polling
bench.*      bench and self-play drivers
main.c       command line
```

## Board

Squares are numbered `a1 = 0` to `h8 = 63`. A `Position` keeps one bitboard
per piece (`pc[12]`, indexed `colour * 6 + type`), per-colour occupancy, a
mailbox array for "what is on this square", the side to move, castling
rights, the en passant square, the halfmove clock, and an incrementally
maintained Zobrist hash.

`Position` also embeds the undo stack (`hist[]`). `make_move` pushes the
captured piece, castling rights, en passant square, halfmove clock and old
hash; `unmake_move` restores them exactly and rewinds the piece placement.
Because the hash is restored from the stack, `put`/`rem` can update it
freely without a second code path for unmake.

## Attacks

Knights, kings and pawns use lookup tables. Sliders use the classical ray
approach: for each direction, take the full ray from the square, find the
nearest blocker with `lsb` (for directions in which square indices increase)
or `msb` (for the others), and remove the ray beyond it. There is nothing to
generate or seed, which keeps the code short and easy to audit. Magic
bitboards are a possible later optimisation.

## Moves

A `Move` is 16 bits: 6 for the origin, 6 for the destination, 3 for the
promotion piece type. Castling is a two-square king move and en passant is a
pawn moving diagonally onto the en passant square, so `make_move` recognises
both from the position.

`gen_moves` produces pseudo-legal moves; `make_move` returns `false` and
leaves the position untouched when the move would leave the mover's king in
check. This keeps generation simple (no pin or check masks) at a modest cost
in speed, and `perft` verifies it end to end. Castling generation already
checks that the king does not start in or pass through check; the
destination square is covered by the same king-safety test.

## Search

`search_run` does iterative deepening from depth 1 and keeps the best move of
the last fully completed iteration. `negamax` is a fail-soft alpha-beta
search with:

- a transposition table probed at every node (cutoffs only away from the root),
- a one-ply check extension,
- mate-distance pruning,
- draw detection (fifty moves, repetition, insufficient material),
- move ordering: hash move, captures by MVV-LVA, queen promotions, killers,
- quiescence search over captures and promotions at the leaves.

Mate scores are stored relative to the node (`score +/- ply`) in the
transposition table and converted back on probe so that "mate in N" stays
correct across transpositions.

Time control is cooperative: every 2048 nodes the search checks its hard
limit, the node limit and `search_poll_hook`. The first iteration never
stops, so a legal move is always available.

## UCI

`uci.c` reads stdin through its own buffer using `poll`/`read`. While a
search runs, the hook looks at the head of the buffer and acts on `stop`,
`quit` and `isready`; any other command stays queued for the main loop. This
is why `stop` works without threads.

## Testing

- `tests/test_*.h`: unit tests (attacks, FEN, make/unmake invariants, random games, perft
  reference counts, draw rules, notation, evaluation symmetry, mate puzzles,
  search determinism, transposition table).
- `tests/uci_session.sh`: scripted UCI session against the real binary,
  including `go infinite` followed by `stop`.
- `tests/cli_test.sh`: perft, divide, eval, bench determinism, error codes.
- `make debug` runs all of the above under AddressSanitizer and UBSan.

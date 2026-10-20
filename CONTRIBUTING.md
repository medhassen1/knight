# Contributing

## Workflow

1. Run `make test` before every commit and `make debug` before every push; the
   second runs the whole suite under AddressSanitizer and UBSan.
2. Keep commits small, one change each, with an imperative subject line.
3. Any change to move generation must keep every perft count in
   `tests/test_perft.h` passing. Add a new position there if you fix a bug that
   those counts did not catch.
4. Any change to search or evaluation should be checked with `./knight bench`.
   The node count is deterministic, so an unexpected change means behaviour
   changed. Record intentional changes in the commit message.

## Code conventions

- C11, warning-free under `-Wall -Wextra -Wpedantic -Wshadow`, standard C library and libm only.
- No global mutable state outside the transposition table, Zobrist keys and
  search state.
- Squares are `0..63` with `a1 = 0` and `h8 = 63`. Moves pack from, to and a
  promotion piece type into 16 bits; castling and en passant are recognised
  from the position.
- Unit tests live in `tests/test_*.h` and are included by `tests/test_main.c`.

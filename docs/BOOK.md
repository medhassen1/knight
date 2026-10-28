# Opening book

Knight can play its first moves from a book instead of searching. The book is
off by default; turn it on with `setoption name OwnBook value true`.

## Using it

```
setoption name OwnBook value true
setoption name Book Seed value 42     # optional: repeatable choices
position startpos
go movetime 1000                      # answers at once with a book move
```

The engine announces `info string book move e4` and answers immediately. It
searches normally when the position is not in the book, and never uses the book
for `go infinite`, `go ponder` or `go searchmoves`. When several moves are
stored for a position one is chosen at random, weighted by how often it was
played; with `Book Seed` set the sequence of choices is repeatable.

The bundled book is `book/knight.kbk`: 1 046 entries for 958 positions, built
from 87 opening lines in `book/openings.txt` (Ruy Lopez, Italian, Scotch,
Petroff, Sicilian, French, Caro-Kann, Queen's Gambit, Indian defences, English
and others), 16 plies deep. A test rebuilds the book from the text and checks
that the committed file is byte-for-byte identical.

## Commands

```
knight book build INPUT OUTPUT [--plies N] [--min-count N]
knight book probe FILE [FEN] [--seed N]
knight book info FILE
```

`build` reads games in a PGN-like text format: moves in SAN or UCI long
algebraic notation, optional move numbers, results (`1-0 0-1 1/2-1/2 *`),
`{comments}`, `;` line comments, `(variations)` and `$NAGs`. A `[FEN "..."]` tag
starts the next game from that position. A game ends at its result, at a blank
line after moves or at the next tag. Every move is checked against the engine's
move generator; the first illegal move aborts the build with its line number.
`--plies` (default 16) limits how deep each game contributes, and `--min-count`
drops moves seen fewer times than that.

`probe` lists the moves stored for a position with their weights and shows the
move a given seed would pick. `info` prints entry and position counts.

## File format

All integers are little-endian.

```
magic   4 bytes  "KBK1"
count   u32      number of entries
entry   12 bytes x count:
          key     u64  Zobrist hash of the position
          move    u16  the engine's move encoding (from, to, promotion)
          weight  u16  number of games that played it (1 to 65535)
```

Entries are sorted by key, then by weight descending, so a lookup is a binary
search for the first entry with the key. The loader rejects a file with a bad
magic number, an implausible count, truncation, trailing bytes, entries out of
key order or a zero weight. A stored move is only returned when it is legal in
the position, so a hash collision cannot produce an illegal move.

The key is the engine's position hash, which includes the en passant square
whenever a pawn has just moved two squares, even if no capture is possible. Two
move orders that end on a double pawn push therefore reach different keys than
the same position reached by a quiet move.

The format is not compatible with polyglot books.

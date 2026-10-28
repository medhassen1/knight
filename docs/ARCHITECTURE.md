# Architecture

Knight is a stack of small modules; each layer depends only on the ones above
it in this list.

```
types.h      moves, pieces, squares, limits
bitboard.*   attack tables, magic bitboard slider attacks
position.*   board state, FEN, Zobrist keys
makemove.c   make/unmake, attacked(), draw rules
movegen.*    pseudo-legal and legal move lists
notation.*   UCI and SAN text
perft.*      correctness oracle for movegen
eval*.c      static evaluation: tapered full version with per-term weights,
             a position-hash result cache, classic baseline
pawns.*      pawn structure with a pawn hash table
see.*        static exchange evaluation
tt.*         transposition table: aged buckets, prefetch
timeman.*    clock budgets: soft and hard limits, stop rules
search.*     iterative deepening alpha-beta with pruning and reductions, pondering
book.*       opening book: binary format, weighted picks, PGN-like builder
uci.*        protocol loop, input polling, options
bench.*      bench and self-play drivers
openings.*   opening lines for varied games
sprt.*       sequential probability ratio test
pgn.*        PGN writer and move-list parser
match.*      match runner: players, workers, SPRT, PGN
uciclient.*  drives UCI engine processes over pipes
duel.c       referee for matches between engine processes
datagen.*    self-play data for tuning
tune.*       Texel-style fit of evaluation term weights
epd.*        EPD tactics suite runner
bookcmd.c    the `knight book` command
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

Knights, kings and pawns use lookup tables. Sliders use **magic bitboards**:
the occupancy bits that can change a slider's attack set (its rays without the
last square of each) are masked, multiplied by a per-square constant and shifted
down to index a table of precomputed attack sets. Rook tables hold 102 400
entries and bishop tables 5 248.

The constants are embedded in `bitboard.c`. At startup each one is validated by
filling its table slice and checking that no two occupancies with different attack
sets share an index; a constant that failed would be searched for again (the
counter `bb_magic_fallbacks()` stays at zero, and a test checks it). The
searcher behind `knight magics` uses a fixed-seed generator, so the embedded
constants can be regenerated identically.

The classical ray implementation (`rook_attacks_slow`, `bishop_attacks_slow`)
stays as the reference the tables are built from and tested against: every
square is compared over thousands of random occupancies. Switching to magics
changed no node count anywhere, only speed (`docs/BENCHMARKS.md`).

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

## Evaluation

`evaluate` is a tapered evaluation: each term yields a middlegame and an
endgame score, blended by the number of pieces left, then scaled down for
known drawish endings. The terms (material, piece squares, mobility, pawn
structure, passed pawns, king safety, bishop pair, rooks, outposts, mop-up,
tempo) are listed with their weights in `docs/EVAL.md`.

Three design points:

- `evaluate_trace` is the single implementation. `evaluate` calls it with no
  trace; `knight eval FEN` and the UCI `eval` command print the per-term table.
- Pawn structure depends only on where the pawns are, so `pawns.c` caches it
  in a 16 384-entry table keyed by the exact pawn bitboards.
- `eval_classic.c` keeps the day-1 material and piece-square version. A global
  mode (`eval_set_mode`) selects it, which is how `knight match` plays the two
  against each other with the same search.

## Measuring strength

`knight match` plays N games between two players from 24 opening lines with
colours swapped, and reports wins, draws, losses, score and an Elo estimate with
a 95% interval. A player can differ from the other in evaluation (`--a`/`--b`),
disabled terms, search features, evaluation weights, or be a separate UCI engine
process. `--sprt` stops when a sequential test decides, `--concurrency` plays games
in forked workers, `--pgn` saves them. See [MATCH.md](MATCH.md).
`knight epd FILE` runs a tactics suite.

Tuning ([TUNING.md](TUNING.md)) closes the loop: `knight datagen` plays games
and records labelled quiet positions, `knight tune` fits term weights to them,
and `knight match` decides whether the result is any good.

## Search

`search_run` does iterative deepening from depth 1 and keeps the best move of
the last fully completed iteration. Each iteration is `search_iteration`,
which wraps `negamax` in an aspiration window once the depth reaches 5.
`negamax` is a fail-soft alpha-beta search. Its techniques are listed in
`docs/SEARCH.md` with a measured strength value for each; all of them can be
switched off one by one (`SF_*` bits in `search.h`, `--features` on `bench`,
`--a-features` / `--b-features` on `match`) so that claim can be re-checked.

Always on:

- a transposition table probed at every node (cutoffs only away from the root
  and, with principal variation search, away from PV nodes),
- a one-ply check extension, capped at `2 * root_depth + 4` plies from the root,
- mate-distance pruning,
- draw detection: fifty moves, insufficient material, and repetition. A
  position repeated below the root is a draw at once; one that only occurred
  in the game before the root must have occurred twice,
- internal null moves: `make_null_move` zeroes the halfmove clock so
  repetition detection never looks across a pass,
- quiescence search over captures and promotions at the leaves.

Move ordering uses bands: hash move, good captures (MVV-LVA, or exchange value
>= 0 with SEE), queen promotions, killers, the counter move, quiets by history,
and captures that lose material last. Scores are in `score_move`.

Mate scores are stored relative to the node (`score +/- ply`) in the
transposition table and converted back on probe so that "mate in N" stays
correct across transpositions.

The transposition table groups four 16-byte entries per 64-byte bucket. A
store overwrites the entry for the same position, else an empty slot, else the
entry with the lowest `depth - 8 * age`, where age counts searches since the
entry was written. `tt_new_search` advances the generation.

Time control is cooperative: every 2048 nodes the search checks its hard
limit, the node limit and `search_poll_hook`. The first iteration never
stops, so a legal move is always available. The limits themselves come from
`timeman.c` ([TIME.md](TIME.md)): a soft limit consulted between iterations and
a hard limit that aborts the search, both derived from the clock, the increment,
`movestogo` and the `Move Overhead` option, and stretched or shrunk by best-move
stability and score drops. A search started with `go ponder` runs without
limits until `ponderhit` (which starts the clock) or `stop`.

Every move made in the main loop prefetches the child's transposition table
bucket, which hides most of the memory latency of the probe at the start of the
recursive call.

## UCI

`uci.c` reads stdin through its own buffer using `poll`/`read`. While a
search runs, the hook looks at the head of the buffer and acts on `stop`,
`quit`, `isready` and `ponderhit`; any other command stays queued for the main
loop. This is why `stop` works without threads. Input is parsed defensively
(strict numbers, over-long lines, unterminated last line); see [UCI.md](UCI.md).

## Testing

- `tests/test_*.h`: unit tests (attacks, FEN, make/unmake invariants, random games, perft
  reference counts, draw rules, notation, evaluation symmetry, mate puzzles,
  search determinism, transposition table).
- `tests/uci_session.sh`: scripted UCI session against the real binary,
  including `go infinite` followed by `stop`.
- `tests/test_eval.h`: per-term tests, phase, endgame scaling, trace
  consistency, pawn cache behaviour and a colour-symmetry fuzz over positions
  from random games.
- `tests/test_see.h`: exchange values on hand-built positions and invariants over random games.
- `tests/test_features.h`: null moves, transposition table buckets and aging, feature
  parsing, and for every search configuration: legality of the chosen move,
  determinism, the node limit, `searchmoves`, `go mate`, and that mate scores are
  sound and complete against an exhaustive mate-in-N proof on random sparse positions.
- `tests/test_epd.h` and `tests/epd/*.epd`: EPD parsing; a hand-made tactics suite,
  seven recalled Win At Chess positions, and eight forced mates whose complete
  answer sets were proven by exhaustive search. The CLI test requires all of
  them to be solved.
- `tests/cli_test.sh`: perft, divide, eval, bench determinism, epd, match,
  error codes.
- `tests/test_time.h`: clock budgets over a grid of inputs, stop rules, simulated
  and real-clock games that never flag, forced moves, `ponderhit` and `stop`.
- `tests/test_book.h`, `tests/uci_book.sh`: book construction and decoration
  parsing, damaged-file rejection, weighted picks, byte-identical rebuild of the
  bundled book, `OwnBook` through UCI.
- `tests/test_sprt.h`, `tests/test_pgn.h`, `tests/test_runner.h`,
  `tests/test_duel.h`: the SPRT (including simulated error rates), PGN round
  trips, parallel workers agreeing with a single process, and engine matches
  against real and scripted engines (`tests/mock_engine.sh`: illegal moves,
  crashes, forfeits, silence).
- `tests/test_weights.h`, `tests/test_datagen.h`, `tests/test_tune.h`: weights and
  their file format, deterministic data generation independent of the worker
  count, and the tuner recovering weights planted in synthetic data.
- `tests/test_evalcache.h`: the evaluation cache is transparent and is cleared
  whenever the mode, disabled terms or weights change.
- `tests/uci_robust.sh`: hostile and malformed UCI input, over-long lines, binary
  noise, `go infinite` + `stop`, pondering, `Move Overhead`, `EvalWeights`.
- `tests/guards.sh`: published perft counts for six positions, the benchmark
  node fingerprints and loose speed floors on the built binary.
- `make debug` runs all of the above under AddressSanitizer and UBSan.

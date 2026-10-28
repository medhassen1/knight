# UCI support

## Commands

| Command | Behaviour |
| --- | --- |
| `uci` | Prints `id name`, `id author`, the options below and `uciok`. |
| `isready` | Replies `readyok`, also while a search is running. |
| `ucinewgame` | Clears the transposition table, killer moves and history, resets to the start position. |
| `position startpos [moves ...]` | Sets the start position and plays the moves. A move that is not legal stops the list and is reported with `info string`; the moves before it stay played. |
| `position fen <fen> [moves ...]` | Sets a FEN position and plays the moves. Invalid FENs are reported with `info string` and the start position is used. |
| `go depth N` | Search to depth N. |
| `go movetime MS` | Search for about MS milliseconds, less the `Move Overhead`. |
| `go wtime W btime B [winc I] [binc I] [movestogo N]` | Budgets the time as described in [TIME.md](TIME.md). A clock that has run out or gone negative still gets the smallest possible search. |
| `go nodes N` | Stop after about N nodes. |
| `go mate N` | Stop as soon as a mate in N moves or fewer is found. |
| `go ... searchmoves m1 m2 ...` | Restrict the root to the listed moves. The list ends at the first token that is not a legal move. |
| `go infinite` | Search until `stop`. |
| `go ponder ...` | Search on the opponent's time with no limits until `ponderhit` or `stop`. |
| `go` | With no limits, behaves like `go infinite`, as the protocol specifies. A `go` whose limits were all malformed (for example `go depth abc`) searches for one second instead of running forever. |
| `ponderhit` | The opponent played the expected move: the pondering search becomes a normal timed search whose clock starts now. |
| `stop` | Ends the search and prints `bestmove`. Harmless when nothing is searching. |
| `d` | Prints the board, FEN and hash (a debugging extra). |
| `eval` | Prints the evaluation term by term. |
| `quit` | Exits, also when received during a search. |

Unknown commands are ignored, as the protocol asks.

## Options

| Option | Type, default | Meaning |
| --- | --- | --- |
| `Hash` | spin 16, 1 to 4096 | Transposition table size in MB. A value that is not a number is ignored. |
| `Clear Hash` | button | Empties the transposition table. |
| `Threads` | spin 1 | Accepted and ignored with an `info string` note: the engine searches with one thread. |
| `Move Overhead` | spin 30, 0 to 5000 | Milliseconds kept back on every move for GUI and pipe latency. |
| `Time Feedback` | combo `off`: `off`, `stretch`, `full` | Whether the search state may change the thinking time: `off` uses the budget as computed; `stretch` lengthens it when the best move keeps changing or the score drops (measured no different from `off`); `full` also shortens it for settled moves (measured worse) ([TIME.md](TIME.md)). |
| `EvalWeights` | string `shipped` | Per-term evaluation weights: `shipped`, `neutral` or a weight file ([EVAL.md](EVAL.md)). A file that cannot be read is reported and the weights stay as they were. |
| `Ponder` | check false | When on, `bestmove` carries a `ponder` move for GUIs that ponder. |
| `OwnBook` | check false | Play from the opening book while the position is in it ([BOOK.md](BOOK.md)). |
| `BookFile` | string `<default>` | Book to use. `<default>` looks for `book/knight.kbk` in the working directory, then next to the executable. A named file that does not exist is reported, never replaced by the default. |
| `Book Seed` | spin 0, 0 to 2147483647 | Seed for the weighted choice of book moves. 0 seeds from the clock; any other value makes the choice repeatable. |

## Input handling

- Lines are read through a private buffer, so `stop`, `quit`, `isready` and `ponderhit` are noticed while a search runs without losing the lines behind them.
- A line longer than the 64 KiB input buffer is treated as one over-long line and discarded by the command parser instead of blocking the reader.
- A last line with no newline before end of input is still executed.
- Numbers in `go` are parsed strictly. A token that is not a number is reported (`info string ignoring ...`) and skipped; negative values are clamped; `movestogo` is capped at 1000.
- `tests/uci_robust.sh` feeds all of the above, plus random binary noise, and checks the engine neither crashes nor loses sync.

## Output

Search output uses `info depth D seldepth S score cp|mate X nodes N nps N hashfull H time MS pv ...`,
one line per completed iteration. `seldepth` is the deepest ply reached including
quiescence; `hashfull` is the permille of the first 1000 table entries written
by the current search. When the root position has no legal move the
engine answers `bestmove 0000`. A book move is announced with
`info string book move <san>` before its `bestmove`.

Not supported: `MultiPV`, real multithreading.

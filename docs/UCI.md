# UCI support

| Command | Behaviour |
| --- | --- |
| `uci` | Prints `id name`, `id author`, the `Hash`, `Threads` and `Clear Hash` options and `uciok`. |
| `isready` | Replies `readyok`, also while a search is running. |
| `ucinewgame` | Clears the transposition table, killer moves and history, resets to the start position. |
| `position startpos [moves ...]` | Sets the start position and plays the moves. |
| `position fen <fen> [moves ...]` | Sets a FEN position and plays the moves. Invalid FENs are reported with `info string`. |
| `go depth N` | Search to depth N. |
| `go movetime MS` | Search for MS milliseconds. |
| `go wtime W btime B [winc I] [binc I] [movestogo N]` | Allocates `time / movestogo + inc / 2`, with 30 moves assumed when `movestogo` is absent. |
| `go nodes N` | Stop after about N nodes. |
| `go mate N` | Stop as soon as a mate in N moves or fewer is found. |
| `go ... searchmoves m1 m2 ...` | Restrict the root to the listed moves. The list ends at the first token that is not a legal move. |
| `go infinite` | Search until `stop`. |
| `go` | With no limits, behaves like `go infinite`, as the protocol specifies. |
| `stop` | Ends the search and prints `bestmove`. |
| `setoption name Hash value N` | Resizes the transposition table (1 to 4096 MB). |
| `setoption name Clear Hash` | Empties the transposition table. |
| `setoption name Threads value N` | Accepted and ignored with an `info string` note: the engine searches with one thread. |
| `d` | Prints the board, FEN and hash (a debugging extra). |
| `quit` | Exits, also when received during a search. |

Not yet supported: `ponder`, `MultiPV`, real multithreading.

Search output uses `info depth D seldepth S score cp|mate X nodes N nps N hashfull H time MS pv ...`,
one line per completed iteration. `seldepth` is the deepest ply reached including
quiescence; `hashfull` is the permille of the first 1000 table entries written
by the current search. When the root position has no legal move the
engine answers `bestmove 0000`.

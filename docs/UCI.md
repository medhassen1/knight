# UCI support

| Command | Behaviour |
| --- | --- |
| `uci` | Prints `id name`, `id author`, the `Hash` option and `uciok`. |
| `isready` | Replies `readyok`, also while a search is running. |
| `ucinewgame` | Clears the transposition table and killer moves, resets to the start position. |
| `position startpos [moves ...]` | Sets the start position and plays the moves. |
| `position fen <fen> [moves ...]` | Sets a FEN position and plays the moves. Invalid FENs are reported with `info string`. |
| `go depth N` | Search to depth N. |
| `go movetime MS` | Search for MS milliseconds. |
| `go wtime W btime B [winc I] [binc I] [movestogo N]` | Allocates `time / movestogo + inc / 2`, with 30 moves assumed when `movestogo` is absent. |
| `go nodes N` | Stop after about N nodes. |
| `go infinite` | Search until `stop`. |
| `go` | With no limits, behaves like `go infinite`, as the protocol specifies. |
| `stop` | Ends the search and prints `bestmove`. |
| `setoption name Hash value N` | Resizes the transposition table (1 to 4096 MB). |
| `d` | Prints the board, FEN and hash (a debugging extra). |
| `quit` | Exits, also when received during a search. |

Not yet supported: `ponder`, `searchmoves`, `mate`, `MultiPV`, `Threads`.

Search output uses `info depth D score cp|mate X nodes N nps N time MS pv ...`,
one line per completed iteration. When the root position has no legal move the
engine answers `bestmove 0000`.

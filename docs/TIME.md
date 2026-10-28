# Time management

`src/timeman.c` turns the clock in a `go` command into two limits and decides
after each finished iteration whether to start another.

## The budget

| Input | Result |
| --- | --- |
| `movetime M` | A fixed budget: `soft = hard = M - overhead` (at least 1 ms). The search never stretches it. |
| `wtime/btime T`, `winc/binc I`, `movestogo N` | A clock budget, below. |
| none of those | No time limit (depth, nodes or infinite searches). |

For a clock budget, with `overhead` the `Move Overhead` option:

```
usable = T - overhead                      (at least 1)
mtg    = movestogo, capped at 50; 28 when unknown
soft   = usable / mtg + 3/4 * I            (at most usable / 2)
hard   = min(5 * soft, 2/5 * usable)       (always below usable)
```

- On the last move before a time control (`movestogo 1`) the hard limit is
  `usable - overhead / 4` and the soft limit half of `usable`.
- **Panic mode**: with fewer than `20 * overhead + 500` ms left (and more than
  one move to go) the soft limit drops to a tenth of `usable` and the hard
  limit to a quarter, so the engine plays quickly and keeps the increment.
- The hard limit is checked inside the search, every few thousand nodes: when it
  is reached the search aborts and the best move of the last finished
  iteration is played. Because `hard <= usable - 1`, a search that overruns to
  its hard limit still leaves the overhead on the clock.

## Between iterations

After each completed iteration the soft limit is scaled by the state of the
search and compared with the time used. The `Time Feedback` option picks how:

| Mode | Best move changed this iteration | Score fell since the last iteration | Best move stable for 3, 5, 8+ iterations | Easy-move stop |
| --- | --- | --- | --- | --- |
| `off` | nothing | nothing | nothing | no |
| `stretch` (default) | +30% | + the drop in centipawns, at most +60% | nothing | no |
| `full` | +30% | + the drop, at most +60% | -20%, -35%, -45% | yes |

A new iteration is only started when less than 55% of the scaled soft limit has
been used (an iteration costs about twice the previous one). In every mode the
search also stops at once when the root has a single legal move. In `full` mode
it additionally stops when the best move has been stable for five iterations,
the score is not dropping and 30% of the scaled soft limit is used (an "easy
move").

### What the measurements said

The first version of this module was `full`, written from the usual folklore:
think less when the move looks settled. It was measured, because only a match can
say whether it helps. Same engine on both sides, 2 seconds plus 0.02 per move,
four random opening plies, 800 games per row, 95% intervals:

| A | B | Result for A |
| --- | --- | --- |
| `full` | `off` | -18 Elo [-36, 0] (and -22 [-40, -4] in a first run) |
| `stretch` | `off` | +14 Elo [-4, +32] |
| `full` | `stretch` | -27 Elo [-44, -9] |

Shrinking the time of a move that looks settled loses strength in this engine,
presumably because a best move that has been stable for several iterations is
often overturned by the next one under late move reductions. Thinking longer when
the position is unsettled does not hurt and probably helps, so `stretch` is the
default; `full` stays available for experiments. The `stretch` advantage over
`off` is within the noise of one 800-game run (see `docs/BENCHMARKS.md` for a
larger confirmation).

## Pondering

`go ponder` searches with no limits; `ponderhit` computes the clock budget from
the original `go` parameters and restarts the clock at that moment. A search
that finishes its depth while pondering waits for `ponderhit` or `stop` before
answering, as the protocol requires.

## Tests

`tests/test_time.h` checks the budget rules over a grid of clocks, increments,
moves-to-go and overheads (the hard limit never exceeds the clock minus the
overhead), the feedback and stop rules, simulated games in which every move
uses its whole hard limit (the clock never reaches zero), a short real-clock
game under a 600 ms clock, the forced-move shortcut and `ponderhit`/`stop`
handling.

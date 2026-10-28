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
search and compared with the time used:

| Situation | Effect on the soft limit |
| --- | --- |
| The best move changed this iteration | +30% |
| Same best move for 3, 5 or 8+ iterations | -20%, -35%, -45% |
| The score fell since the last iteration | + the drop in centipawns, at most +60% |

A new iteration is only started when less than 55% of the scaled soft limit has
been used (an iteration costs about twice the previous one). The search also
stops early when:

- the root has a single legal move (no time is spent thinking);
- the best move has been stable for five iterations, the score is not
  dropping, and 30% of the scaled soft limit is used (an "easy move").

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

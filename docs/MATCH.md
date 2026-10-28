# The match runner

`knight match` plays games to measure strength. It started as a way to compare
two evaluations inside one process and now also compares search features,
evaluation weights and whole engine executables, with confidence intervals, a
sequential test that stops when the evidence is clear, parallel workers and PGN
output.

## What can be compared

| Flags | A plays | B plays |
| --- | --- | --- |
| `--a full\|classic --b full\|classic` | the full or the material-and-squares evaluation | likewise |
| `--a-off TERMS --b-off TERMS` | the evaluation with those terms switched off | likewise |
| `--a-features LIST --b-features LIST` | only the listed search techniques (`docs/SEARCH.md`) | likewise |
| `--a-weights W --b-weights W` | per-term evaluation weights: `neutral`, `shipped` or a file from `knight tune` | likewise |
| `--engine-a CMD --engine-b CMD` | any UCI engine process | likewise |

Flags combine, so "the shipped weights against the neutral ones with the same
search" is `--a-weights shipped --b-weights neutral`. Engine matches ignore the
in-process flags; use `--option-a Name=Value` / `--option-b` to set UCI options
(repeatable, up to eight each), for example `--option-a EvalWeights=neutral`.

## Limits per move

`--depth D`, `--nodes N` and `--movetime MS` limit each move; node and depth
limits make games deterministic, so a run can be repeated exactly. For engine
matches `--tc BASE+INC` (seconds, e.g. `10+0.1`) gives each side a real clock
instead: the referee measures every reply, charges it to the player, adds the
increment, and a player whose clock reaches zero loses on time.

## Openings and fairness

Every opening line from `src/openings.c` is played twice with colours swapped,
after `--random-plies N` (default 2) seeded random moves, so each pair is an
identical position seen from both sides. `--seed` picks different games. Games
end by checkmate, stalemate, the draw rules, a move limit (`--plies`, default
200) or adjudication: a score beyond 9 pawns for the same side for six plies in
a row gives that side the win.

## Result and statistics

The result line shows wins, draws, losses, the score and the Elo difference of
A over B with a 95% interval from the trinomial variance. Intervals are about
+-16 Elo for 800 decisive-ish games and +-10 for 2 000.

### Stopping early: the SPRT

`--sprt ELO0 ELO1 [--alpha A] [--beta B] [--sprt-min-games N]` runs a sequential
probability ratio test. H0 says the true Elo difference is ELO0, H1 says ELO1.
After every game the log-likelihood ratio is updated; the run stops when it
crosses `ln(beta / (1 - alpha))` (H0 accepted) or `ln((1 - beta) / alpha)` (H1
accepted), or when `--games` is used up. Defaults: alpha = beta = 0.05, and no
verdict before 20 games, because the normal approximation behind the LLR is
over-confident on tiny samples (a handful of draws and one win can already
"accept" a wide hypothesis). `src/sprt.c` documents the formula; the tests check
its signs, symmetry, bounds, and its error rates on simulated matches.

Typical use: "is this change at least +5 Elo?" is `--sprt 0 5`; "does it not lose
more than 5?" is `--sprt -5 0`.

## Parallel games

`--concurrency N` forks N worker processes. Worker `i` plays pairs `i`, `i+N`,
`i+2N`, ... and sends each finished game (result and PGN text) to the parent
over its own pipe; the parent tallies, prints and checks the SPRT as results
arrive, so with workers the game numbers appear out of order. With a depth or
node limit the totals are identical to a single-process run (a test checks
this). With time limits, remember that N games share the machine: leave a core
or two free and compare like with like.

An SPRT decision terminates the workers; engine processes they started exit
when their pipes close.

## PGN

`--pgn FILE` writes every game: seven standard tags plus `Termination` and
`OpeningPlies` (how many of the first moves came from the opening), movetext in
SAN wrapped at 80 columns. A test replays every game in a written file move by
move.

## Examples

```sh
# Is the tuned evaluation better? 20 000 nodes per move, 10 games at a time.
knight match --a full --b full --a-weights shipped --b-weights neutral \
    --nodes 20000 --games 1000 --concurrency 10

# Stop as soon as +10 Elo is confirmed or ruled out.
knight match --a full --b full --b-features all,-lmr --movetime 50 \
    --games 4000 --sprt 0 10 --concurrency 8 --pgn lmr.pgn

# Two builds against each other under a real clock.
knight match --engine-a ./knight-old --engine-b ./knight \
    --tc 5+0.05 --games 200 --concurrency 4
```

## Referee rules for engine matches

The referee keeps its own board. A move that is not legal, or `0000` when legal
moves exist, loses the game for the side that played it (`illegal move`); an
engine that exits, closes its pipe or stays silent past `movetime + 3 s` (or its
clock plus a second) loses by `engine failure` and is restarted for the next
game; a clock that runs out loses on time. `tests/mock_engine.sh` is a scripted
engine that makes each of these happen in the tests.

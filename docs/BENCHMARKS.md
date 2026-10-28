# Benchmarks

All numbers come from one machine: 13th Gen Intel Core i5-13420H (10 logical
cores), WSL2 on Linux 6.18, gcc 15.2 `-O2 -mpopcnt`, one search thread. Speeds
are the best of five runs taken on an otherwise idle machine; node counts are
exact and repeatable. Timings drift by several percent between sessions, so
compare only rows measured together (`scripts/bench_table.sh` interleaves builds
for that reason).

## History: nodes per second by version

`knight bench` on each day's build, same eight positions. Day 1 and 2 searched
very different trees than day 3 and 4, so nodes are not comparable across the
first two rows and the last two; speed is.

| Build | Depth | Nodes | Time | Nodes per second |
| --- | ---: | ---: | ---: | ---: |
| Day 1 (material + squares, plain alpha-beta) | 8 | 35 386 662 | 5 324 ms | 6.6 million |
| Day 2 (full evaluation) | 8 | 36 343 344 | 6 869 ms | 5.3 million |
| Day 3 (modern search) | 11 | 1 245 740 | 619 ms | 2.0 million |
| Day 4 (magic, eval cache, prefetch, tuned weights) | 11 | 1 242 284 | 522 ms | 2.4 million |
| Day 4, neutral weights (same tree as day 3) | 11 | 1 245 740 | 498 ms | 2.5 million |

The search got cheaper per node-of-work, not per node: each node now does far
more (evaluation at interior nodes, exchange evaluation, history), so nodes per
second fell from day 1 to day 3 while strength rose. Day 4 then recovered 18-25%
of the speed without changing the tree.

### Day 4 speed steps (same tree, interleaved, best of 7)

| Build | perft 5 | Mnodes/s | Kiwipete perft 4 | Mnodes/s | bench 11 | Mnodes/s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Day 3 | 96 ms | 50.7 | 82 ms | 49.8 | 616 ms | 2.02 |
| + magic bitboards | 84 ms | 57.9 | 75 ms | 54.5 | 527 ms | 2.36 |
| + evaluation cache | 85 ms | 57.2 | 75 ms | 54.5 | 495 ms | 2.52 |
| + table prefetch | 83 ms | 58.6 | 72 ms | 56.7 | 498 ms | 2.50 |

Magic bitboards give about 15% on search and 14% on move generation. The
evaluation cache gives about 7% on search (40% of evaluations at depth 10 were
repeats). The prefetch is within noise in the longest interleaved comparison
(2.49 against 2.51 and 2.56 against 2.61 million nodes/s, two runs of 15
rounds), roughly +1-2%; an earlier, non-interleaved comparison showed more, which
the interleaved runs do not support. It is kept because it never measured slower.

## Strength: the Elo ladder

Each build plays the previous one through UCI (`knight match --engine-a ...
--engine-b ...`) at 40 ms per move, four random opening plies, colours swapped
(`scripts/ladder.sh` rebuilds the old versions from git and repeats this). 95%
intervals from the trinomial variance.

| Match | Games | W / D / L | Score | Elo | 95% interval |
| --- | ---: | --- | ---: | ---: | --- |
| Day 2 against day 1 | 400 | 233 / 52 / 115 | 64.8% | +106 | [+73, +140] |
| Day 3 against day 2 | 400 | 237 / 112 / 51 | 73.2% | +175 | [+145, +207] |
| Day 4 against day 3 | 800 | 310 / 316 / 174 | 58.5% | +60 | [+41, +79] |
| Day 4 against day 1 (direct) | 400 | 310 / 56 / 34 | 84.5% | +295 | [+257, +339] |

Chaining the steps gives +106 + 175 + 60 = +341 against day 1, outside the
direct measurement (+295 [+257, +339]); Elo from short matches is not additive
because strength differences compress or stretch with the opponent, and at 40 ms
per move the day-1 engine reaches depths where it is more competitive than its
node rate suggests. Treat the direct figure as the one to quote.

What the day-4 +60 consists of (800 games each, same conditions):

| Change | Elo | 95% interval |
| --- | ---: | --- |
| Speed alone (neutral weights, same search as day 3) | +22 | [+4, +41] |
| Tuned weights against neutral weights | +30 | [+12, +49] |

The two parts add to +52, close to the measured +60.

Time management and its feedback modes are measured in `docs/TIME.md`; the
tuning experiments are in `docs/TUNING.md`. All of these are self-play results
against the engine's own earlier versions. No independent engine was available
on the machine, so the absolute playing strength is unknown.

## Move generation

`./knight perft 5` from the start position (4 865 609 nodes) takes about
83 ms with magic bitboards, or roughly 58 million nodes per second including
make/unmake (Kiwipete depth 4, 4 085 603 nodes: 72 ms). The published counts for
six positions are checked by `tests/guards.sh`.

## Search (day 3 detail)

The rows below were measured on day 3 on a busier machine; the history table
above has the current speeds.

`./knight bench N` searches eight positions to depth N with a cleared
transposition table before each one. `--features LIST` chooses the search
techniques (`docs/SEARCH.md`); with no option the default set is used.

| Depth | Techniques | Total nodes | Time | Nodes per second |
| ---: | --- | ---: | ---: | ---: |
| 6 | default | 63 201 | 40 ms | (too short to time) |
| 6 | day-2 search (`--features none`, no extensions) | 2 146 901 before day 3, 1 435 402 now | 277 ms | 5.2 million |
| 10 | default | 834 107 | 426 ms | 2.0 million |
| 12 | default | 2 327 236 | 1 157 ms | 2.0 million |
| 8 | none | 20 303 812 | 3 620 ms | 5.6 million |

What changed against day 2:

- **Far fewer nodes for the same depth.** The default set searches depth 6 in
  63 201 nodes where the day-2 search needed 2 146 901. Depth 12 takes 2.3
  million nodes and about 1.2 seconds.
- **Each node costs about 2.8 times as much.** The default set evaluates the
  position at interior nodes (for the pruning rules), orders captures with the
  exchange evaluation and keeps history tables. Speed fell from about 5.6 to
  2.0 million nodes per second. This is why the strength gain is smaller under
  a time limit (+159 to +213 Elo) than under a node limit (+253 Elo); see
  `docs/SEARCH.md`. A profile at depth 10 puts about 30% of the time in the
  full evaluation (one call per interior node), 15% in transposition table
  probes, 12% in the exchange evaluation and the rest in move generation and
  the search itself. Caching the static evaluation in the transposition table
  was tried: the search was node-for-node identical and the time did not move
  (331 to 347 ms against 335 to 351 ms at depth 10), so it was not kept.
- The transposition table now holds four entries per 64-byte bucket; at depth 7
  the old search used 8 550 901 nodes with the old table and 8 236 689 with the
  bucketed one (measured before the check extension became switchable).

## Fingerprint

The node count is deterministic and is the quickest way to notice an
unintended change in search behaviour. `tests/test_features.h` pins these totals:

| Depth | Neutral weights | Shipped (tuned) weights | No search features, neutral |
| ---: | ---: | ---: | ---: |
| 5 | 30 906 | 28 620 | 366 389 |
| 6 | 63 201 | 52 352 | |
| 11 | 1 245 740 | 1 242 284 | |

The shipped column is what `knight bench` prints by default; `--weights neutral`
gives the first. `tests/guards.sh` and `tests/test_features.h` pin these.

If `bench` reports a different count after a refactor, behaviour changed. If
the change was deliberate, update the numbers in the test and in this table in
the same commit and say why in the message.

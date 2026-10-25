# Benchmarks

Measured on the development machine (10 logical cores, gcc `-O2`, single
thread). Other jobs were running during the day-3 measurements (load average
about 4), so treat times as rough and compare only against runs from the same
machine. Node counts are exact and repeatable.

## Move generation

`./knight perft 5` from the start position (4 865 609 nodes) takes about
95 ms, or roughly 50 million nodes per second including make/unmake.

## Search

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

| Depth | Default techniques | None |
| ---: | ---: | ---: |
| 5 | 30 906 | 366 389 |
| 6 | 63 201 | |

If `bench` reports a different count after a refactor, behaviour changed. If
the change was deliberate, update the numbers in the test and in this table in
the same commit and say why in the message.

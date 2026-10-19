# Benchmarks

Measured on the development machine (10 logical cores, gcc `-O2`, single
thread). Other build jobs were sometimes running, so treat the numbers as
rough and compare only against runs from the same machine.

## Move generation

`./knight perft 5` from the start position (4 865 609 nodes) takes about
100 ms in three runs of 99, 98 and 102 ms, or roughly 49 million nodes per
second including make/unmake.

## Search

`./knight bench 6` searches eight positions to depth 6 with a cleared
transposition table before each one.

| Metric | Value |
| --- | --- |
| Total nodes | 2 146 901 |
| Time | about 340 ms |
| Speed | about 6.3 million nodes per second |

The node count is deterministic and is the quickest way to notice an
unintended change in search behaviour: if `bench` reports a different count
after a refactor, behaviour changed.

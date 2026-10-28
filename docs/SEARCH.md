# Search

Knight searches with iterative deepening and a fail-soft negamax. This page
lists every technique, its parameters (as in `src/search.c`), and what it was
measured to be worth. Every technique is a bit in `search.h` (`SF_*`) and can
be switched off from the command line, which is how the numbers below were
produced and how to reproduce them.

## How the numbers were measured

Each row is one engine with every technique on against the same engine with
one technique removed, played over seeded opening lines with colours swapped
(`knight match --a-features all --b-features all,-NAME`). Each player gets a
fixed node budget per move, so the result does not depend on how busy the
machine is. "Elo" is the strength of the full engine minus the strength of
the engine without that technique, with a 95% interval from the game results.
Reproduce a row with:

```bash
scripts/match_par.sh 9 86 --a full --b full --nodes 100000 \
    --a-features all --b-features all,-lmr
scripts/ablate.sh 6 32 nodes 100000        # the whole table, smaller sample
```

A node budget treats a node as free whatever it costs, so a technique that
makes each node slower looks better here than it is. The last section repeats
the headline comparison with a time limit.

## Results

774 games per row, 100,000 nodes per move, seeded openings, colours swapped.
"Elo" is full engine minus the engine without the technique. "Nodes at depth
9" is the bench total (8 positions, depth 9) with that technique removed, from
a baseline of 315,888 nodes with everything on; it shows how much work the
technique saves, not how well it plays.

| technique | on by default | Elo | 95% interval | nodes at depth 9 without it |
| --- | --- | ---: | --- | ---: |
| principal variation search (`pvs`) | yes | +104 | +86 to +122 | 2,284,057 |
| history and counter moves (`hist`) | yes | +65 | +49 to +81 | 327,890 |
| late move reductions (`lmr`) | yes | +54 | +37 to +72 | 1,325,876 |
| exchange-based ordering and pruning (`see`) | yes | +46 | +30 to +62 | 414,956 |
| aspiration windows (`asp`) | yes | +29 | +13 to +45 | 277,638 |
| delta pruning (`delta`) | yes | +15 | 0 to +30 | 349,988 |
| check extension (`ext`) | yes | +11 | -6 to +28 | 250,587 |
| reverse futility pruning (`rfp`) | yes | +11 | -6 to +27 | 453,011 |
| null-move pruning (`nmp`) | yes | +9 | -8 to +25 | 370,682 |
| futility pruning (`fut`) | yes | +9 | -7 to +24 | 326,231 |
| razoring (`razor`) | **no** | +2 | -14 to +19 | 358,800 |
| internal iterative reduction (`iir`) | **no** | +2 | -14 to +18 | 340,857 |
| all of them against none | | +238 | +215 to +262 | |
| **default set** against none | | +253 | +230 to +278 | |
| default set against all of them | | +7 | -9 to +23 | |

Every row except the extension row was measured while the check extension was
still always on, so "none" in those rows means "none except the check
extension". `--features none` today also removes the extension.

How to read this:

- **Four techniques are clearly worth having**: PVS, history, LMR and SEE each
  gained 45 Elo or more with an interval well clear of zero, and aspiration
  windows gained about 29.
- **The PVS row measures more than PVS.** The pruning rules (null move, reverse
  futility, futility, razoring) only run at zero-window nodes, and without PVS
  there are almost none, so removing PVS removes them too.
- **The check extension** costs about a quarter more nodes at depth 9 and gained
  +11 Elo (interval -6 to +28). It stays on: the point estimate is positive and
  without it the search can miss a mate at the horizon, because quiescence does
  not look at check evasions. Its measurement row was run against the default
  set, not the everything-on set.
- **Four pruning rules are small**: delta, reverse futility, null move and
  futility each measured between +9 and +15 Elo with intervals that touch or
  include zero. They stay on because the point estimates are positive, they
  save nodes in the table above, and together with the rest the default set
  scores +7 against the everything-on set. Deleting any of them would be a
  defensible call. Null-move pruning pays more at greater depth than a 100,000
  node budget reaches.
- **Razoring and internal iterative reduction did not help** (+2 each, an
  interval of about +-16), so they are off by default. The code and the
  `razor` and `iir` switches remain so the result can be repeated.
- A node budget counts a node as free whatever it costs. The exchange
  evaluation and the evaluation call in every interior node make nodes more
  expensive, so the time-limited check below is the fairer headline.

## Time-limited check

The same engine at 50 ms per move, played while other builds were using the
machine (both players share that noise):

| match | games | Elo | 95% interval |
| --- | ---: | ---: | --- |
| default set against no techniques (check extension on in both), busy machine | 360 | +159 | +130 to +190 |
| default set against no techniques and no extension, quieter machine | 768 | +213 | +192 to +236 |
| default set against all techniques, first block of seeds | 774 | -22 | -38 to -6 |
| default set against all techniques, second block | 774 | -2 | -18 to +14 |
| default set against all techniques, third block | 774 | +16 | 0 to +32 |
| default set against all techniques, pooled | 2,322 | -2 | -12 to +7 |

The first block alone would have argued for switching razoring and internal
iterative reduction back on; two further blocks of fresh games did not repeat
it, so the pooled result is a tie and the two stay off. Differences of this
size between nearby configurations are not resolvable with this many games.
The gain over no techniques at 50 ms is smaller than under a node budget
(+253), and the two time-limited rows are not comparable with each other: the
second used a baseline without the check extension (worth about +11 itself) and
ran on a quieter machine. The likely reason for the shortfall against the node
budget is that the pruning rules call the static evaluation at interior nodes,
which a node budget does not charge for; that explanation was not measured
separately.

## The techniques

All parameters are in `src/search.c`.

**Principal variation search (`pvs`).** The first legal move at a node gets the
full window. Every later move is tried with the window `(alpha, alpha+1)`; only
if it beats alpha without reaching beta is it searched again with the full
window. Transposition table cutoffs are not taken at PV nodes, which keeps the
principal variation intact. A node is a PV node when `beta - alpha > 1`.

**Late move reductions (`lmr`).** From the fourth searched move (fifth in PV
nodes), at depth 3 or more, quiet moves that do not give check and are not
played in check are searched shallower by
`floor(0.75 + ln(depth) * ln(moves) / 2.25)`, less one in PV nodes, less one for
killers and the counter move, less `history / 4096`, plus one when the static
evaluation is not improving on two plies ago. The reduction never leaves less
than depth 1. A reduced move that beats alpha is searched again at full depth.

**Null-move pruning (`nmp`).** When the static evaluation already reaches beta,
the side to move has a piece besides pawns and king, depth is at least 3 and
the previous move was not a null move, pass and search to
`depth - 1 - R` with a zero window, `R = 3 + depth/4`, plus one when the
evaluation is more than 200 above beta. A result at or above beta is returned
(mate scores are clamped to beta). `make_null_move` zeroes the halfmove clock
so repetition detection cannot see across the pass.

**Aspiration windows (`asp`).** From depth 5 each iteration starts in a window
of +-25 around the last score. A result outside it widens that side by a
growing delta (25, then x1.5 each time); after the delta passes 500 the window
opens fully. On a fail low the upper bound moves halfway down.

**History and counter moves (`hist`).** A quiet move that causes a beta cutoff
earns `min(170 * depth - 90, 1600)` in a table indexed by side, from and to;
quiets tried before it lose the same amount. Updates use gravity
(`h += bonus - h * |bonus| / 16384`) so entries stay bounded. The move that
refuted the opponent's last move is stored in a counter-move table and ordered
just after the killers. History also adjusts LMR as above.

**Exchange evaluation (`see`).** `see()` plays out captures on a square with the
least valuable attacker each time, letting either side stop, and returns the
mover's net gain. Captures with a negative value are ordered after all quiet
moves, and quiescence skips them. Pins are ignored.

**Reverse futility pruning (`rfp`).** At depth 6 or less in a non-PV node not in
check, if `static_eval - 80 * depth` (60 less when improving) is still at
least beta, return it.

**Futility pruning (`fut`).** At depth 3 or less in a non-PV node not in check,
a quiet move that does not give check is skipped when
`static_eval + 100 + 120 * depth <= alpha`, never for the first legal move.

**Delta pruning (`delta`).** In quiescence a capture is skipped when the stand
pat score plus the captured piece's value plus 200 cannot reach alpha.
Promotions are never skipped.

**Check extension (`ext`).** When the side to move is in check the search
depth is not reduced for that ply, as long as `ply < 2 * iteration_depth + 4`.

**Razoring (`razor`, off).** At depth 3 or less in a non-PV node not in check,
when `static_eval + 250 + 120 * (depth - 1) <= alpha`, confirm with quiescence
and return its result if it is still at or below alpha.

**Internal iterative reduction (`iir`, off).** With no hash move at depth 4 or
more, search one ply shallower.

## Speed after day 3

Day 3 left the search at about 2.0 million nodes per second at depth 11. Three
changes since then speed it up without altering the tree: node counts for the same
weights are identical before and after (1 245 740 nodes at depth 11 with the
neutral weights), which `tests/guards.sh` and the fingerprint tests would catch
if one of them were wrong.

- **Magic bitboards** replaced the ray loops for rooks, bishops and queens: about 15%.
- **The evaluation cache** removed roughly a third of the evaluations: about 7%.
- **Prefetching the table slot** of the child as soon as a move is made: about 6-9%.

The exact figures are in `docs/BENCHMARKS.md`, measured together, since timings
drift between runs on a shared machine.

## Always on

- Mate-distance pruning and mate scores stored relative to the node.
- Repetition below the root counts as a draw at once; a position that only
  occurred in the game before the root must have occurred twice.
- Killer moves (two per ply) and MVV-LVA ordering of captures.
- A bucketed transposition table with ageing (see `docs/ARCHITECTURE.md`).

## Correctness checks

Pruning can lose games without ever returning an illegal move, so the test suite
checks the search against an oracle. `tests/test_features.h` generates random
sparse positions, proves by exhaustive search whether white can force mate
within two moves, and requires that the search finds exactly that mate score
(and no shorter one) with no technique, each technique alone, and all of them.
The same file checks legal moves, determinism, node limits, `searchmoves`,
`go mate`, and pins the benchmark node totals so an accidental change to the
search is caught.

## Limits of this evidence

- Games are short (100,000 nodes, about depth 8 to 10 after pruning) between two
  copies of one engine. Techniques that matter at longer time controls, null
  move above all, are under-rated here.
- The 774-game intervals are about +-16 Elo, so differences below that are not
  resolved.
- The opening set is 24 lines plus two seeded random plies each.
- The first pass of this table used 192 games per row and agreed in sign and
  rough size with the numbers above.

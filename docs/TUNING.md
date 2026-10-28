# Tuning the evaluation weights

The evaluation is a sum of eleven terms (material, piece squares, mobility, pawn
structure, passed pawns, king safety, bishop pair, rooks, outposts, mop-up and
tempo), each with a middlegame and an endgame value. Tuning finds, for every
term, a middlegame and an endgame **multiplier in percent** (100 = the term as
written). This is a deliberately small search space: 22 numbers that can be fitted
from tens of thousands of positions, instead of the hundreds of individual
constants and table entries inside the terms. The tuned table ships as the
engine's default (`SHIPPED_WEIGHTS` in `src/eval.c`); `neutral` (all 100) remains
available for comparisons.

## Method

1. **Generate data** (`knight datagen`, `src/datagen.c`). Each game starts from
   the standard position, plays 8 random plies (re-rolled until a 3000-node search
   scores the position within +-250 cp, so openings are roughly balanced), then
   the engine plays both sides at 3 000 nodes per move. From each game, quiet
   positions are recorded: not in check, the move chosen there is not a capture or
   promotion, the score is not a mate, at least 10 plies in, and one in three
   eligible positions kept at random. Every recorded position carries the game's
   final result from White's point of view. Games are adjudicated after five
   plies at +-10 pawns.
2. **Trace** (`src/tune.c`). Every position is evaluated once with all weights at
   100%, keeping for each term the White-minus-Black value, the game phase and the
   endgame scale factor. The evaluation is linear in the term values apart from
   integer rounding and the scale, so any candidate weights can then score the
   whole data set without calling the evaluation again; a test checks the model
   against the engine (within 30 cp, rounding only).
3. **Fit K.** The sigmoid `1 / (1 + exp(-K * score))` turns a score into an
   expected result. K is fitted first, with the neutral weights, by golden-section
   search (0.0044 here).
4. **Search the weights.** Coordinate descent: for each of the 22 weights try
   +-10, then +-5, +-2, +-1 points, keep a change when the mean squared error
   `mean (result - prediction)^2` drops, and repeat until a full pass changes
   nothing. Weights are limited to 0..800. An optional penalty
   `lambda * sum(((w - 100) / 100)^2)` pulls poorly determined weights towards 100.
5. **Hold out data.** Every tenth position (by index) is never used by the search;
   its error is reported before and after. If the training error falls and the
   held-out error rises, the weights are fitting noise.
6. **Play games.** A lower error is only a hypothesis. `knight match` plays the
   candidate weights against the neutral ones with the same search, and only a
   match result decides what ships.

## What happened

| Data | lambda | Training error | Held-out error | Match against neutral weights |
| --- | ---: | ---: | ---: | --- |
| 8 545 positions (400 games) | 0 | -2.20% | **+2.88%** (overfit) | not played |
| 42 065 positions (2 000 games) | 0 | -1.10% | -0.48% | +39 Elo [+22, +55], 1 000 games |
| 42 065 | 0.00003 | | -0.26% | +29 [+13, +45], 1 000 games |
| 42 065 | 0.0001 | | -0.10% | +10 [-6, +25], 1 000 games |
| 191 152 positions (9 000 games) | 0 | -0.96% | -0.99% | +31 [+18, +44], 1 600 games |
| 191 152 | **0.00003** | | -0.62% | **+35 [+19, +52], 1 000 games** (shipped) |

All matches at 20 000 nodes per move, four random opening plies, 95% intervals.
The two 191k weight sets are indistinguishable from each other (+5 [-10, +21] over
1 000 games). Observations:

- **Too little data overfits.** With 8 500 positions the weights swing wildly
  (outposts at 400%) and the held-out error gets *worse*. The held-out set did its
  job: that run was discarded without playing a game.
- **Small error gains are real strength.** A 0.5-1% drop in held-out error went with
  roughly +30 to +40 Elo.
- **Regularising costs strength here.** Pulling harder towards 100% shrank the
  match gain (+39, +29, +10 on the same data) along with the held-out improvement.
  The shipped set uses the lightest penalty because with 190 000 positions the
  unpenalised weights were no better in play (+5 [-10, +21]) but included values
  such as an endgame rook weight of 0% that are hard to believe.

The shipped table (percent, middlegame / endgame):

| Term | Weight | Term | Weight |
| --- | --- | --- | --- |
| material | 89 / 112 | bishop pair | 147 / 119 |
| piece squares | 70 / 59 | rooks | 167 / 62 |
| mobility | 160 / 124 | outposts | 144 / 114 |
| pawn structure | 53 / 92 | mop-up | 100 / 96 |
| passed pawns | 100 / 213 | tempo | 130 / 103 |
| king safety | 167 / 100 | | |

Terms that are rarely non-zero in quiet middlegame positions (mop-up, the
middlegame weight of passed pawns) stay near 100% because the data cannot move them.

## Confirming the shipped weights

Shipped weights against neutral weights, same search, same engine:

| Limit per move | Games | Result |
| --- | ---: | --- |
| 20 000 nodes | 1 000 | +35 Elo [+19, +52] |
| 30 ms (in-process) | 800 | +25 Elo [+7, +43] |
| 3 000 nodes (the node limit the data was generated at) | 1 000 | +6 Elo [-10, +22] |
| 40 ms through two UCI engine processes (`EvalWeights=neutral` on one side) | 800 | +30 Elo [+12, +49] |

The gain is clear when the search is deeper than the one that produced the data and
not measurable at 3 000 nodes. That is what one would expect if the tuned
weights mostly correct systematic biases that deeper search exposes, but this
was not investigated further. The numbers are for self-play against the engine's
own earlier weights, not against an independent opponent.

## Reproducing

```sh
knight datagen --out data.epd --games 9000 --nodes 3000 --concurrency 10 \
    --keep-one-in 3 --seed 21 --weights neutral
knight tune data.epd --lambda 0.00003 --out weights.txt
knight match --a full --b full --a-weights weights.txt --b-weights neutral \
    --nodes 20000 --games 1000 --concurrency 10
```

Data generation took about five minutes on 10 cores; tuning takes ten seconds.
The data was generated with the neutral weights; `knight datagen` plays with the
shipped weights unless told otherwise, which is the better choice for a second
round (tune again from the neutral basis on games played by the stronger engine).
`knight tune` always measures against the neutral basis, whatever the engine
currently ships.

## Limits

- Only 22 multipliers are fitted. The constants inside the terms (king-safety
  weights, the passed-pawn table, individual piece-square entries) are untouched;
  tuning those needs the evaluation restructured into a parameter table.
- The data comes from the engine's own games at a low node count, so it measures
  how well weights predict *this* engine's results.
- One K is fitted once with the neutral weights and kept fixed.
- Match intervals are about +-16 Elo, so differences of a few Elo between
  candidate sets cannot be resolved.

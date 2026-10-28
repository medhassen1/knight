# Evaluation

`evaluate()` returns a score in centipawns from the side to move's point of
view. The full evaluation lives in `src/eval.c` and `src/pawns.c`; the day-1
material and piece-square version is kept in `src/eval_classic.c` as a
baseline for matches (`eval_set_mode(EVAL_CLASSIC)`).

## Structure

Every term produces a middlegame score and an endgame score for each colour.
The two are blended by the game phase and then scaled for drawish endgames:

```
mg_total = sum over terms of (White mg - Black mg) * weight_mg[term] / 100
eg_total = sum over terms of (White eg - Black eg) * weight_eg[term] / 100
phase    = min(24, knights + bishops + 2 * rooks + 4 * queens, both sides)
score    = (mg_total * phase + eg_total * (24 - phase)) / 24
score    = score * scale / 64
```

`knight eval FEN` (or `eval` in the UCI loop) prints every term, so any score
can be traced to its cause. The printed per-colour values already include the
weights.

## Weights

Each term has a middlegame and an endgame **weight** in percent, applied to the
term's value for both colours before the totals are formed. The engine ships a
tuned table ([TUNING.md](TUNING.md)); `neutral` (100 everywhere) is the terms as
written in the code, and a text file with one `term mg eg` line per term sets any
other. `setoption name EvalWeights value neutral|shipped|FILE` changes them over
UCI, `knight match --a-weights W --b-weights W` compares two sets, and
`knight bench --weights W` measures the search under a set. The unit tests of
individual terms run under the neutral weights so they describe the raw terms.

## Result cache

`evaluate()` keeps its results in a direct-mapped table of 65 536 entries keyed
by the position hash (32 bits of the hash as a check, so an empty slot never
matches). A search reaches the same position repeatedly by transposition: in
`knight bench 10` 40% of the 707 000 evaluations were repeats and at depth 12
about 30% of 1.9 million. The cache is emptied whenever the mode, the disabled
terms or the weights change (`eval_set_*`), so a result computed under one
setting is never served under another; tests cover this, and a test compares
cached and direct results over random games in both modes.

## Terms

| term | middlegame / endgame | notes |
| --- | --- | --- |
| material | 100/115, 320/310, 330/325, 500/530, 900/940 | pawn, knight, bishop, rook, queen |
| piece squares | tables from `eval_classic.c` | pawns use a rank gradient in the endgame; the king has separate middlegame and endgame tables |
| mobility | (moves - base) x weight | moves counted on squares not occupied by own pawns/king and not attacked by enemy pawns; base 4, 6, 6, 12 for N, B, R, Q |
| pawn structure | see below | cached by pawn placement |
| passed pawns | endgame only | own king close and enemy king far from the stop square is better; a blockaded passer loses value |
| king safety | middlegame only | pawn shield, open files beside the king, attacker danger |
| bishop pair | 30 / 50 | |
| rooks | open 22/12, semi-open 10/8, seventh rank 20/28 | seventh rank needs the enemy king on the back rank or enemy pawns on the seventh |
| outposts | knight 22/12 supported, 10/6 unsupported; bishop half | rank 4 to 6, no enemy pawn can attack the square |
| mop-up | endgame only | bare enemy king, rook or better: drive it to the edge and bring the kings together |
| tempo | 12 / 4 | to the side to move |

### Pawn structure

| feature | mg / eg |
| --- | --- |
| doubled (the rear pawn) | -11 / -26 |
| isolated | -10 / -15 |
| backward | -8 / -10 |
| supported by a pawn | connected table by rank |
| neighbouring pawn on the same rank | half of the connected table |
| passed | mg 2, 6, 14, 28, 50, 85 and eg 5, 12, 26, 50, 85, 140 for ranks 2 to 7 |

The pawn cache (`PawnEntry`, 16 384 slots) is keyed by the exact pawn
bitboards of both sides, so there are no false hits.

### King safety

For a king on its first or second rank, each of the three files around it is
scored: a pawn on the second rank +12, on the third +6, missing -14; a file
with no pawns at all -12, one without a friendly pawn -5. The sum is then
scaled to 50% (`KS_SHIELD_PERCENT`).

Attackers add up "units": every enemy knight, bishop, rook or queen that
attacks the king zone contributes (zone squares attacked) x (2, 2, 3, 5).
With at least two attackers the penalty is `units^2 / 64` (units capped at
80), divided by four if the attacker has no queen.

The weights are modest on purpose. Early experiments suggested the pawn shield
was costing strength, so it was halved (`KS_SHIELD_PERCENT 50`, `KS_DANGER_DIV 64`);
a later re-measurement on a corrected match harness (see "Measuring a change")
showed the original and halved weights are indistinguishable within noise
(+33 and +38 Elo over 384 games, each about +/-30), so the halved ones stayed.

### Endgame scale

| situation | scale (of 64) |
| --- | --- |
| stronger side has no pawns and at most one minor piece | 0 |
| two knights against a bare king | 4 |
| stronger side has no pawns and leads by less than a rook | 16 |
| opposite-coloured bishops, nothing else but pawns | 32 |
| anything else | 64 |

## Cost

The full evaluation is slower per node than the day-1 version, mainly because
of mobility. `knight bench 6` on this machine:

| evaluation | nodes per second |
| --- | --- |
| day-1 (material + piece squares) | about 7.1 million |
| full, first version | about 2.2 million |
| full, with hardware popcount (`-mpopcnt` on x86-64) | about 3.1 million |
| full, plus lazy evaluation in quiescence | about 5.0 million |

Two changes recovered most of the speed. Without `-mpopcnt` every population
count is a library call. And in quiescence search, `evaluate_lazy` first
computes a cheap material-and-squares estimate and returns it when it is more
than 300 centipawns outside the alpha-beta window, since the exact score cannot
change the outcome. It is skipped in sparse endgames (phase below 6) and
whenever terms are switched off for an experiment.

## Measuring a change

```
knight match --games 96 --nodes 100000 --seed 1   # full vs day-1, equal nodes
knight match --games 96 --movetime 50 --seed 1    # equal time per move
knight match --games 96 --depth 5 --seed 1        # fixed depth
knight match --b full --b-off mobility ...        # does a term earn its keep?
knight epd tests/epd/tactics.epd --depth 6        # tactics smoke test
```

Games start from 24 opening lines followed by two seeded random moves, and
each pair of games swaps colours on the same position. Different `--seed`
values give different games, so run several seeds and add up the results.
A game ends on mate, a rule draw, 200 plies, or when one side has been 900
centipawns ahead for six plies in a row. The transposition table is cleared
before every search.

### Results

Full evaluation against the day-1 evaluation, same search, 768 games each
(8 seeds of 96). Interval is 95%.

| limit per move | full wins / draws / losses | score | Elo |
| --- | --- | --- | --- |
| 100 000 nodes | 544 / 89 / 135 | 76.6% | +206 [+181, +234] |
| 50 ms | 439 / 119 / 210 | 64.9% | +107 [+84, +131] |

Equal nodes ignores the cost of the evaluation; equal time includes it, so the
50 ms row is the fair one for strength.

Each term against the same engine with that term switched off, 100 000 nodes,
384 games each (about +/-30 Elo):

| term switched off | Elo of full over it |
| --- | --- |
| piece squares | +69 |
| mobility | +53 |
| rooks | +39 |
| king safety | +38 |
| bishop pair | +37 |
| pawn structure | +26 |
| tempo | +21 |
| outposts | +17 |
| passed pawns | +12 |
| endgame scale | +3 |
| mop-up | 0 |

Mop-up and endgame scaling hardly ever matter in these games because few reach
a bare-king ending; they are covered by unit tests instead.

### A harness bug worth remembering

The first matches shared one transposition table between the two players, so
scores computed by one evaluation were read back by the other. That made the
full evaluation look weaker than the day-1 one (40.6% at equal time, 44.7% at
equal nodes over 768 games) and made almost every term look harmful. Clearing
the table before every search fixed it and reversed the result. Two further
lessons: with a deterministic search and 24 fixed openings, games 49 to 96 of
a run are exact repeats, hence the random plies and seeds; and fixed-depth
matches flatter an evaluation that makes the search visit more nodes per depth.

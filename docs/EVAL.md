# Evaluation

`evaluate()` returns a score in centipawns from the side to move's point of
view. The full evaluation lives in `src/eval.c` and `src/pawns.c`; the day-1
material and piece-square version is kept in `src/eval_classic.c` as a
baseline for matches (`eval_set_mode(EVAL_CLASSIC)`).

## Structure

Every term produces a middlegame score and an endgame score for each colour.
The two are blended by the game phase and then scaled for drawish endgames:

```
mg_total = sum over terms of (White mg - Black mg)
eg_total = sum over terms of (White eg - Black eg)
phase    = min(24, knights + bishops + 2 * rooks + 4 * queens, both sides)
score    = (mg_total * phase + eg_total * (24 - phase)) / 24
score    = score * scale / 64
```

`knight eval FEN` (or `eval` in the UCI loop) prints every term, so any score
can be traced to its cause.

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

These weights were chosen by match. The first version (shield at 100%, divisor
32) scored 43.8% over 96 depth-5 games against the same engine with king
safety switched off, so it was costing strength. Of seven variants, halving
both weights did best (64.6%, +104 Elo, interval [+45, +170]); the shield at
full weight alone scored 42.7%.

### Endgame scale

| situation | scale (of 64) |
| --- | --- |
| stronger side has no pawns and at most one minor piece | 0 |
| two knights against a bare king | 4 |
| stronger side has no pawns and leads by less than a rook | 16 |
| opposite-coloured bishops, nothing else but pawns | 32 |
| anything else | 64 |

## Cost

The full evaluation is roughly three times slower per node than the day-1
version, mainly because of mobility. `knight bench 6` ran at about 6.3 million
nodes per second before this work and about 2.2 million after. The strength
gain more than pays for it in matches (see below), but it makes search speedups
more valuable on day 3.

## Measuring a change

```
knight match --games 48 --depth 5                 # full vs classic, fixed depth
knight match --games 48 --nodes 200000            # fixed nodes, penalises slow evals
knight match --a full --b full --games 48 ...     # sanity check: should be about 50%
knight epd tests/epd/tactics.epd --depth 6        # tactics smoke test
```

Games start from 24 opening lines and are played twice with colours swapped.
A game ends on mate, a rule draw, 200 plies, or when one side has been
900 centipawns ahead for six plies in a row.

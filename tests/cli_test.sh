#!/bin/sh
# Checks the non-UCI command line modes.
BIN=${1:-./knight}
fail() { echo "cli test: $1"; exit 1; }

[ "$($BIN perft 4 2>/dev/null | tail -1)" = "nodes: 197281" ] || fail "perft 4 from startpos"
[ "$($BIN perft 3 r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1 2>/dev/null | tail -1)" = "nodes: 97862" ] || fail "perft 3 kiwipete"
$BIN divide 2 2>/dev/null | grep -q '^e2e4: 20$' || fail "divide lists e2e4 with 20 replies"
$BIN divide 2 2>/dev/null | grep -q '^nodes: 400$' || fail "divide total"
score=$($BIN eval 4k3/8/8/8/8/8/8/3QK3 w - - 0 1 | sed -n 's/^white score \([-0-9]*\) cp.*/\1/p')
[ "$score" -gt 800 ] || fail "eval with an extra queen"
$BIN eval 4k3/8/8/8/8/8/8/3QK3 w - - 0 1 | grep -q '^mobility ' || fail "eval prints the term table"
$BIN --version | grep -q '^Knight ' || fail "--version"
$BIN --help | grep -q 'usage:' || fail "--help"
$BIN perft 2 not a fen 2>&1 | grep -q 'invalid FEN' || fail "bad FEN is reported"
$BIN perft 2>/dev/null >/dev/null; [ $? -eq 2 ] || fail "missing depth exits 2"
$BIN frobnicate >/dev/null 2>&1; [ $? -eq 2 ] || fail "unknown command exits 2"

a=$($BIN bench 4 | grep '^nodes:')
b=$($BIN bench 4 | grep '^nodes:')
[ "$a" = "$b" ] || fail "bench node counts are not deterministic"
$BIN epd tests/epd/tactics.epd --depth 6 | grep -q '^solved 9 of 9' || fail "epd suite solves every position"
$BIN epd tests/epd/wac.epd --depth 12 | grep -q '^solved 7 of 7' || fail "epd suite solves the recalled WAC positions"
out=$($BIN selfplay 10 160)
echo "$out" | grep -q 'illegal move' && fail "selfplay played an illegal move"
echo "$out" | tail -1 | grep -Eq '^(1-0|0-1|1/2-1/2|\*)$' || fail "selfplay ends with a result"
$BIN epd tests/epd/mates.epd --depth 8 | grep -q '^solved 8 of 8' || fail "epd suite finds every forced mate"
$BIN epd /no/such/file.epd >/dev/null 2>&1; [ $? -eq 2 ] || fail "epd on a missing file exits 2"
$BIN match --games 2 --depth 2 | grep -q '^full ' || fail "match prints a result row"
$BIN match --games 0 >/dev/null 2>&1; [ $? -eq 2 ] || fail "match rejects zero games"
# data generation, tuning, books and engine matches through the command line
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
$BIN datagen --out "$tmp/d.epd" --games 3 --nodes 300 --keep-one-in 1 --skip-plies 4 --max-plies 60 | grep -q '^3 games' || fail "datagen reports its games"
$BIN selfplay --out "$tmp/s.epd" --games 3 --nodes 300 --keep-one-in 1 --skip-plies 4 --max-plies 60 | grep -q '^3 games' || fail "selfplay --out is the data generator"
cmp -s "$tmp/d.epd" "$tmp/s.epd" || fail "selfplay --out and datagen disagree"
grep -Eq ' c9 "(1-0|0-1|1/2-1/2)";$' "$tmp/d.epd" || fail "data lines carry a result"
$BIN datagen --games 3 >/dev/null 2>&1; [ $? -eq 2 ] || fail "datagen needs --out"
$BIN tune "$tmp/d.epd" >/dev/null 2>&1; [ $? -eq 1 ] || fail "tune refuses a tiny data set"
$BIN tune /no/such/file >/dev/null 2>&1; [ $? -eq 1 ] || fail "tune on a missing file exits 1"
$BIN tune "$tmp/d.epd" --terms nonsense >/dev/null 2>&1; [ $? -eq 2 ] || fail "tune rejects an unknown term"
$BIN book build book/openings.txt "$tmp/b.kbk" --plies 16 | grep -q 'wrote 1046 entries' || fail "book build"
cmp -s "$tmp/b.kbk" book/knight.kbk || fail "the bundled book is not what its source builds"
$BIN book info "$tmp/b.kbk" | grep -q '958 positions' || fail "book info"
$BIN book probe "$tmp/b.kbk" --seed 3 | grep -q '^e4 ' || fail "book probe lists e4"
$BIN book probe "$tmp/b.kbk" 8/8/8/8/8/8/8/K1k5 w - - 0 1 >/dev/null; [ $? -eq 1 ] || fail "book probe of an unknown position exits 1"
$BIN book build /no/such.txt "$tmp/x.kbk" >/dev/null 2>&1; [ $? -eq 1 ] || fail "book build of a missing file exits 1"
$BIN match --games 4 --depth 2 --plies 40 --concurrency 2 --pgn "$tmp/m.pgn" >/dev/null || fail "match with workers and PGN"
[ "$(grep -c '^\[Event' "$tmp/m.pgn")" = 4 ] || fail "PGN holds every game"
$BIN match --games 4 --depth 2 --plies 40 --moves --concurrency 2 >/dev/null 2>&1; [ $? -eq 2 ] || fail "--moves with workers is rejected"
$BIN match --games 6 --depth 2 --plies 40 --sprt 5 0 >/dev/null 2>&1; [ $? -eq 2 ] || fail "SPRT with reversed hypotheses is rejected"
$BIN match --engine-a ./knight --games 2 --depth 2 >/dev/null 2>&1; [ $? -eq 2 ] || fail "one engine alone is rejected"
$BIN match --games 2 --depth 2 --plies 30 --engine-a "$BIN" --engine-b "$BIN" | grep -q 'Knight 0.1.0 vs Knight 0.1.0' || fail "engine match between two processes"
$BIN bench 4 --weights /no/such/file >/dev/null 2>&1; [ $? -eq 2 ] || fail "bench rejects a missing weights file"
echo "cli test ok"

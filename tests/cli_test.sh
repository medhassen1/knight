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
echo "cli test ok"

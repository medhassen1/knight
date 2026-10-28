#!/bin/sh
# Regression guards on the built binary: move generation must keep producing the
# published perft counts, the search must keep producing the recorded benchmark
# node counts, and nothing may become dramatically slower.
#
# A deliberate change to the search or evaluation moves the node counts; update
# them here and in tests/test_features.h in the same commit, and say why.
bin=${1:-./knight}
# Sanitizer builds run many times slower; GUARD_SLOWDOWN=10 relaxes the speed floors.
slow=${GUARD_SLOWDOWN:-1}
fail() { echo "guards FAILED: $*" >&2; exit 1; }

perft() { # fen depth expected
    got=$("$bin" perft "$2" $1 2>/dev/null | sed -n 's/^nodes: //p')
    [ "$got" = "$3" ] || fail "perft $2 of '$1' gave '$got', expected $3"
}

perft "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1" 5 4865609
perft "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1" 4 4085603
perft "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1" 5 674624
perft "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1" 4 422333
perft "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8" 4 2103487
perft "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10" 4 3894594

bench_nodes() { "$bin" bench "$@" | sed -n 's/^nodes: //p'; }

[ "$(bench_nodes 5)" = "28620" ] || fail "bench 5 (shipped weights) gave $(bench_nodes 5), expected 28620"
[ "$(bench_nodes 6)" = "52352" ] || fail "bench 6 (shipped weights) gave $(bench_nodes 6), expected 52352"
[ "$(bench_nodes 6 --weights neutral)" = "63201" ] || fail "bench 6 (neutral weights) gave $(bench_nodes 6 --weights neutral), expected 63201"
[ "$(bench_nodes 5 --features none --weights neutral)" = "366389" ] || fail "bench 5 with no search features changed"

# Speed floors are an order of magnitude below what the engine does on a
# modest machine, so they only catch accidental slowdowns such as an O(n^2)
# loop, never ordinary noise.
start=$(date +%s%N)
"$bin" perft 5 >/dev/null 2>&1
ms=$(( ($(date +%s%N) - start) / 1000000 ))
[ "$ms" -lt $((3000 * slow)) ] || fail "perft 5 took ${ms} ms (floor: $((3000 * slow)) ms)"

nps=$("$bin" bench 9 | sed -n 's/^nps: //p')
[ "${nps:-0}" -gt $((150000 / slow)) ] || fail "bench nps is ${nps} (floor: $((150000 / slow)))"

echo "guards ok (perft 5 in ${ms} ms, bench ${nps} nps)"

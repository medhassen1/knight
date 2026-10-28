#!/bin/sh
# Markdown tables of raw speed for one or more builds, measured interleaved so
# that machine noise hits every build alike.
#
#   scripts/bench_table.sh [-n ROUNDS] LABEL=BINARY[:EXTRA BENCH ARGS] ...
#
# Example (older builds have no --weights flag, the current one needs it to
# search the same tree as they do):
#   scripts/bench_table.sh day3=/tmp/v3/knight "current=./knight:--weights neutral"
#
# Reports the best of ROUNDS (default 7) runs of:
#   - perft 5 from the start position and perft 4 of Kiwipete (move generation)
#   - bench 11, a fixed-depth search of eight positions (nodes are equal across
#     builds that search the same tree, which the script checks)
set -e
rounds=7
if [ "$1" = "-n" ]; then rounds=$2; shift 2; fi
[ $# -ge 1 ] || { echo "usage: $0 [-n ROUNDS] LABEL=BINARY[:EXTRA ARGS] ..." >&2; exit 2; }

KIWI="r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"

best_ms() { # echo the smallest wall time in ms over $rounds runs of "$@"
    best=
    r=0
    while [ $r -lt $rounds ]; do
        s=$(date +%s%N)
        "$@" >/dev/null 2>&1
        ms=$(( ($(date +%s%N) - s) / 1000000 ))
        if [ -z "$best" ] || [ "$ms" -lt "$best" ]; then best=$ms; fi
        r=$((r + 1))
    done
    echo "$best"
}

echo "| build | perft 5 start (ms) | Mnodes/s | perft 4 Kiwipete (ms) | Mnodes/s |"
echo "| --- | ---: | ---: | ---: | ---: |"
for spec in "$@"; do
    label=${spec%%=*}; rest=${spec#*=}; bin=${rest%%:*}
    p5=$(best_ms "$bin" perft 5)
    # shellcheck disable=SC2086
    p4=$(best_ms "$bin" perft 4 $KIWI)
    awk -v l="$label" -v a="$p5" -v b="$p4" 'BEGIN { printf "| %s | %d | %.1f | %d | %.1f |\n", l, a, 4865609 / (a * 1000), b, 4085603 / (b * 1000) }'
done

echo
echo "| build | bench 11 nodes | best time (ms) | Mnodes/s |"
echo "| --- | ---: | ---: | ---: |"
# interleave: round-robin across builds, keep each build's best nps. Files are
# keyed by position in the argument list so labels may contain anything.
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
r=0
while [ $r -lt $rounds ]; do
    i=0
    for spec in "$@"; do
        rest=${spec#*=}; bin=${rest%%:*}
        extra=""; case "$rest" in *:*) extra=${rest#*:} ;; esac
        # shellcheck disable=SC2086
        out=$("$bin" bench 11 $extra)
        nodes=$(echo "$out" | sed -n 's/^nodes: //p'); nps=$(echo "$out" | sed -n 's/^nps: //p'); ms=$(echo "$out" | sed -n 's/^time: \([0-9]*\) ms/\1/p')
        echo "$nodes" > "$tmp/$i.nodes"
        old=$(cat "$tmp/$i.nps" 2>/dev/null || echo 0)
        if [ "$nps" -gt "$old" ]; then echo "$nps" > "$tmp/$i.nps"; echo "$ms" > "$tmp/$i.ms"; fi
        i=$((i + 1))
    done
    r=$((r + 1))
done
i=0
for spec in "$@"; do
    label=${spec%%=*}
    awk -v l="$label" -v n="$(cat "$tmp/$i.nodes")" -v ms="$(cat "$tmp/$i.ms")" -v nps="$(cat "$tmp/$i.nps")" \
        'BEGIN { printf "| %s | %d | %d | %.2f |\n", l, n, ms, nps / 1e6 }'
    i=$((i + 1))
done
first=$(cat "$tmp/0.nodes")
i=0
for spec in "$@"; do
    [ "$(cat "$tmp/$i.nodes")" = "$first" ] || echo "note: ${spec%%=*} searched a different tree ($(cat "$tmp/$i.nodes") nodes)" >&2
    i=$((i + 1))
done

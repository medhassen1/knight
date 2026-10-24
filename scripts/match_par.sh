#!/bin/sh
# Run several `knight match` processes with different seeds in parallel and
# add up their results into one Elo estimate.
#
#   scripts/match_par.sh WORKERS GAMES_PER_WORKER [knight match options...]
#
# Set SEED_BASE to use a different block of seeds (and so different games).
#
# Example: compare the full search against one without late move reductions at
# 50 ms per move over 8 x 96 games:
#   scripts/match_par.sh 8 96 --a full --b full --movetime 50 --b-features all,-lmr
set -e
if [ $# -lt 3 ]; then
    echo "usage: $0 WORKERS GAMES_PER_WORKER [knight match options...]" >&2
    exit 2
fi
workers=$1
games=$2
shift 2
bin=${KNIGHT:-./knight}
base=${SEED_BASE:-0}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
i=1
while [ "$i" -le "$workers" ]; do
    "$bin" match --games "$games" --seed "$((base + i))" "$@" >"$tmp/$i.txt" &
    i=$((i + 1))
done
wait
cat "$tmp"/*.txt | awk '
    /^[a-z]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9.]+%/ { w += $2; d += $3; l += $4 }
    function elo(s) {
        if (s <= 0) return -800
        if (s >= 1) return 800
        e = -400 * log(1 / s - 1) / log(10)
        return e > 800 ? 800 : (e < -800 ? -800 : e)
    }
    END {
        n = w + d + l
        if (n == 0) { print "no games finished"; exit 1 }
        s = (w + d / 2) / n
        v = (w * (1 - s) ^ 2 + d * (0.5 - s) ^ 2 + l * s ^ 2) / n
        se = sqrt(v / n)
        printf "games %d  wins %d  draws %d  losses %d  score %.1f%%  elo %+.0f  [%+.0f, %+.0f]\n",
            n, w, d, l, s * 100, elo(s), elo(s - 1.96 * se), elo(s + 1.96 * se)
    }'

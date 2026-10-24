#!/bin/sh
# Measure what each search technique is worth: the engine with everything
# switched on plays a copy of itself with one technique removed, for every
# technique in turn, then plays the engine with all of them removed.
#
#   scripts/ablate.sh WORKERS GAMES_PER_WORKER nodes|movetime LIMIT
#
# A node limit makes the result independent of how busy the machine is, so it
# is the default: `scripts/ablate.sh 8 96 nodes 100000`.
# Prints one row per technique. A positive Elo means the technique helps.
set -e
workers=${1:-8}
games=${2:-48}
mode=${3:-nodes}
limit=${4:-100000}
here=$(dirname "$0")
names="pvs nmp lmr asp hist see fut rfp razor delta iir"
printf '%-8s %s\n' "removed" "result (full engine minus the technique, positive = helps)"
for f in $names; do
    printf '%-8s ' "$f"
    "$here/match_par.sh" "$workers" "$games" --a full --b full "--$mode" "$limit" \
        --a-features all --b-features "all,-$f"
done
printf '%-8s ' "all"
"$here/match_par.sh" "$workers" "$games" --a full --b full "--$mode" "$limit" \
    --a-features all --b-features none

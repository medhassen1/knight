#!/bin/sh
# Play each version of the engine against the next and report the Elo ladder.
#
#   scripts/ladder.sh [GAMES_PER_PAIR] [MOVETIME_MS] [WORKERS]
#
# Versions are built from git revisions into a temporary directory and played
# through UCI with `knight match --engine-a ... --engine-b ...`, so any two
# builds can be compared whatever they changed internally. Edit the REVS list
# to compare other builds. The newest build runs with Move Overhead 0 so that a
# short fixed `movetime` is not eaten by the safety margin older builds lack.
set -e
games=${1:-400}
movetime=${2:-40}
workers=${3:-8}
newest=${NEWEST:-./knight}

# label:revision for the older builds, oldest first
REVS="${REVS:-day1:fc88d80 day2:f3dce5b day3:486598a}"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
prev=""
prev_label=""
for entry in $REVS; do
    label=${entry%%:*}
    rev=${entry##*:}
    mkdir -p "$tmp/$label"
    git archive "$rev" | tar -x -C "$tmp/$label"
    (cd "$tmp/$label" && make knight >/dev/null 2>&1)
    bin="$tmp/$label/knight"
    if [ -n "$prev" ]; then
        printf '%s vs %s: ' "$label" "$prev_label"
        "$newest" match --engine-a "$bin" --engine-b "$prev" --movetime "$movetime" --games "$games" \
            --concurrency "$workers" --random-plies 4 --seed 1 | tail -1
    fi
    prev=$bin
    prev_label=$label
done
printf 'current vs %s: ' "$prev_label"
"$newest" match --engine-a "$newest" --option-a "Move Overhead=0" --engine-b "$prev" --movetime "$movetime" \
    --games "$games" --concurrency "$workers" --random-plies 4 --seed 1 | tail -1

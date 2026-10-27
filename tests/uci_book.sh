#!/bin/sh
# OwnBook through the UCI interface.
bin=${1:-./knight}
fail() { echo "uci book FAILED: $*" >&2; exit 1; }
run() { # run seed
    {
        echo "setoption name OwnBook value true"
        echo "setoption name Book Seed value $1"
        echo "position startpos"
        echo "go movetime 200"
        sleep 0.3
        echo "quit"
    } | "$bin" 2>&1
}

out=$(run 11)
echo "$out" | grep -q "^info string opening book .*entries" || fail "book was not loaded: $out"
echo "$out" | grep -q "^info string book move " || fail "no book move announced"
mv1=$(echo "$out" | sed -n 's/^bestmove \([a-h][1-8][a-h][1-8]\).*/\1/p')
case "$mv1" in e2e4|d2d4|c2c4|g1f3|b2b3|f2f4) ;; *) fail "unexpected book move '$mv1'" ;; esac
[ "$(run 11 | sed -n 's/^bestmove \([a-z0-9]*\).*/\1/p')" = "$mv1" ] || fail "same seed gave a different move"

# Different seeds eventually pick different first moves.
seen=""
for s in 1 2 3 4 5 6 7 8 9 10 11 12; do
    m=$(run $s | sed -n 's/^bestmove \([a-z0-9]*\).*/\1/p')
    case " $seen " in *" $m "*) ;; *) seen="$seen $m" ;; esac
done
[ "$(echo $seen | wc -w)" -ge 2 ] || fail "twelve seeds all played the same move"

# Off by default: no book move even though the file exists.
out=$( { echo "position startpos"; echo "go depth 2"; sleep 0.2; echo quit; } | "$bin" 2>&1)
echo "$out" | grep -q "book move" && fail "book used while OwnBook was off"

# Out of book: the engine searches instead.
out=$( { echo "setoption name OwnBook value true"; echo "position startpos moves a2a3 h7h6 a3a4 h6h5"; echo "go depth 3"; sleep 0.3; echo quit; } | "$bin" 2>&1)
echo "$out" | grep -q "book move" && fail "claimed a book move out of book"
echo "$out" | grep -q "^info depth 3" || fail "did not search when out of book"

# Pondering and infinite searches never use the book.
out=$( { echo "setoption name OwnBook value true"; echo "position startpos"; echo "go infinite"; sleep 0.2; echo stop; sleep 0.1; echo quit; } | "$bin" 2>&1)
echo "$out" | grep -q "book move" && fail "book move during go infinite"

# A missing or damaged book file is reported and the engine keeps working.
out=$( { echo "setoption name BookFile value /nonexistent/x.kbk"; echo "setoption name OwnBook value true"; echo "position startpos"; echo "go depth 2"; sleep 0.2; echo quit; } | "$bin" 2>&1)
echo "$out" | grep -q "^info string no opening book found" || fail "missing book not reported"
echo "$out" | grep -q "^bestmove" || fail "no move without a book"
echo "garbage" > /tmp/knight-bad-book-$$.kbk
out=$( { echo "setoption name BookFile value /tmp/knight-bad-book-$$.kbk"; echo "setoption name OwnBook value true"; echo "position startpos"; echo "go depth 2"; sleep 0.2; echo quit; } | "$bin" 2>&1)
rm -f /tmp/knight-bad-book-$$.kbk
echo "$out" | grep -q "not a Knight book" || fail "damaged book not reported"
echo "$out" | grep -q "^bestmove" || fail "no move with a damaged book"
echo "uci book ok"

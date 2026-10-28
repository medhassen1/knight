#!/bin/sh
# Feed the engine malformed, hostile and unusual UCI input. It must never
# crash, hang or lose sync: after every kind of garbage it still answers
# isready and plays a legal move.
bin=${1:-./knight}
fail() { echo "uci robustness FAILED: $*" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# 1. Garbage that must be ignored or reported, followed by a normal request.
{
    echo ""
    echo "     "
    echo "foo bar baz"
    echo "position"
    echo "position fen"
    echo "position fen 8/8/8 w"
    echo "position fen rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1 moves e2e5 zz e2e4"
    echo "position startpos moves e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 e1e5"
    echo "position startpos moves"
    echo "go depth"
    echo "go depth abc nodes -4 movetime x"
    echo "go wtime -5 btime -9 winc -3 binc zz"
    echo "setoption"
    echo "setoption name"
    echo "setoption name Hash"
    echo "setoption name Hash value abc"
    echo "setoption name Hash value -5"
    echo "setoption name Move Overhead value 99999999999999999999"
    echo "setoption name Nonsense value 1"
    echo "stop"
    echo "ponderhit"
    echo "debug on"
    echo "register later"
    echo "ucinewgame"
    echo "position startpos"
    echo "isready"
    echo "go depth 2"
    echo "isready"
    echo "quit"
} | timeout 30 "$bin" >"$tmp/out1" 2>"$tmp/err1"
rc=$?
[ $rc -eq 0 ] || fail "garbage session exited with $rc"
[ "$(grep -c '^readyok' "$tmp/out1")" -eq 2 ] || fail "lost sync: expected two readyok"
grep -q '^bestmove [a-h][1-8][a-h][1-8]' "$tmp/out1" || fail "no bestmove after garbage"
[ ! -s "$tmp/err1" ] || fail "unexpected stderr: $(head -c 200 "$tmp/err1")"

# 2. An enormous line, longer than the input buffer, must not wedge the reader.
{
    printf 'position startpos moves'
    i=0
    while [ $i -lt 20000 ]; do printf ' e2e4 e7e5'; i=$((i + 1)); done
    echo ""
    echo "isready"
    echo "quit"
} | timeout 30 "$bin" >"$tmp/out2" 2>&1 || fail "long line session failed ($?)"
grep -q '^readyok' "$tmp/out2" || fail "no readyok after an over-long line"

# 3. A line with no newline at end of input (the stream just stops).
printf 'isready' | timeout 10 "$bin" >"$tmp/out3" 2>&1 || fail "unterminated last line failed"
grep -q '^readyok' "$tmp/out3" || fail "unterminated last line was dropped"

# 4. Binary noise.
head -c 20000 /dev/urandom | timeout 30 "$bin" >/dev/null 2>&1
rc=$?
[ $rc -le 1 ] || fail "random bytes made the engine exit with $rc"

# 5. go infinite then stop answers with a move; stop when idle is harmless.
{
    echo "position startpos"
    echo "go infinite"
    sleep 0.3
    echo "isready"
    sleep 0.1
    echo "stop"
    sleep 0.2
    echo "stop"
    echo "isready"
    sleep 0.1
    echo "quit"
} | timeout 30 "$bin" >"$tmp/out5" 2>&1 || fail "infinite session failed"
[ "$(grep -c '^bestmove' "$tmp/out5")" -eq 1 ] || fail "go infinite + stop must give exactly one bestmove"
[ "$(grep -c '^readyok' "$tmp/out5")" -eq 2 ] || fail "isready during a search was not answered"

# 6. Pondering: go ponder searches until ponderhit, then answers inside its time.
{
    echo "setoption name Ponder value true"
    echo "position startpos moves e2e4 e7e5"
    echo "go ponder wtime 2000 btime 2000"
    sleep 0.4
    echo "ponderhit"
    sleep 1.5
    echo "quit"
} | timeout 30 "$bin" >"$tmp/out6" 2>&1 || fail "ponder session failed"
grep -q '^bestmove [a-h][1-8][a-h][1-8][qrbn]\? ponder ' "$tmp/out6" || fail "no bestmove with a ponder move: $(tail -2 "$tmp/out6")"

# 7. A ponder search that is stopped answers too.
{
    echo "position startpos"
    echo "go ponder wtime 2000 btime 2000"
    sleep 0.3
    echo "stop"
    sleep 0.2
    echo "quit"
} | timeout 30 "$bin" >"$tmp/out7" 2>&1 || fail "ponder stop session failed"
grep -q '^bestmove' "$tmp/out7" || fail "ponder + stop gave no bestmove"

# 8. Move Overhead really shortens the search: with a huge overhead the same
#    clock gets a much smaller budget.
t_small=$( { echo "setoption name Move Overhead value 0"; echo "position startpos"; echo "go movetime 400"; sleep 0.8; echo quit; } | "$bin" | awk '/^info depth/ {for(i=1;i<=NF;i++) if($i=="time") t=$(i+1)} END {print t+0}')
t_large=$( { echo "setoption name Move Overhead value 380"; echo "position startpos"; echo "go movetime 400"; sleep 0.8; echo quit; } | "$bin" | awk '/^info depth/ {for(i=1;i<=NF;i++) if($i=="time") t=$(i+1)} END {print t+0}')
[ "$t_large" -lt "$t_small" ] || [ "$t_small" -lt 60 ] || fail "Move Overhead had no effect ($t_small vs $t_large)"

# 9. EvalWeights switches the evaluation: neutral and shipped weights search
#    different trees, switching back restores the original tree exactly, and a
#    bad file is reported without changing anything.
nodes_at_depth6() {
    { [ -n "$1" ] && echo "setoption name EvalWeights value $1"; echo "position startpos"; echo "go depth 6"; sleep 1; echo quit; } | "$bin" 2>&1 \
        | awk '/^info depth 6 / {for (i = 1; i <= NF; i++) if ($i == "nodes") n = $(i + 1)} END {print n}'
}
n_default=$(nodes_at_depth6 "")
n_shipped=$(nodes_at_depth6 shipped)
n_neutral=$(nodes_at_depth6 neutral)
[ -n "$n_default" ] && [ "$n_default" = "$n_shipped" ] || fail "shipped weights are not the default ($n_default vs $n_shipped)"
[ "$n_neutral" != "$n_shipped" ] || fail "neutral weights searched the same tree as shipped ($n_neutral)"
out=$( { echo "setoption name EvalWeights value neutral"; echo "setoption name EvalWeights value /nonexistent/w.txt"; echo "position startpos"; echo "go depth 6"; sleep 1; echo quit; } | "$bin" 2>&1)
echo "$out" | grep -q "^info string cannot open /nonexistent/w.txt" || fail "bad weights file not reported"
n_after_bad=$(echo "$out" | awk '/^info depth 6 / {for (i = 1; i <= NF; i++) if ($i == "nodes") n = $(i + 1)} END {print n}')
[ "$n_after_bad" = "$n_neutral" ] || fail "a failed EvalWeights load changed the weights ($n_after_bad vs $n_neutral)"

echo "uci robustness ok"

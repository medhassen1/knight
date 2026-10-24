#!/bin/sh
# Drives the engine through a scripted UCI session and checks the replies.
BIN=${1:-./knight}
fail() { echo "uci session: $1"; echo "--- output ---"; echo "$out"; exit 1; }
expect() { echo "$out" | grep -Eq "$1" || fail "missing /$1/"; }

out=$( (
  printf 'uci\nisready\nucinewgame\n'
  printf 'position startpos moves e2e4 e7e5 g1f3\n'
  printf 'go depth 4\n'
  sleep 1
  printf 'position fen 6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1\n'
  printf 'go depth 4\n'
  sleep 1
  printf 'setoption name Hash value 32\n'
  printf 'position startpos\ngo movetime 200\n'
  sleep 1
  printf 'position startpos\ngo infinite\n'
  sleep 1
  printf 'isready\nstop\n'
  sleep 1
  printf 'position fen 7k/5Q2/6K1/8/8/8/8/8 b - - 0 1\ngo depth 3\n'
  sleep 1
  printf 'position startpos\ngo depth 5 searchmoves a2a3 h2h3\n'
  sleep 1
  printf 'position fen 6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1\ngo mate 1\n'
  sleep 1
  printf 'setoption name Threads value 4\nsetoption name Clear Hash\nisready\n'
  sleep 1
  printf 'quit\n'
) | "$BIN" )

expect '^id name Knight'
expect '^id author '
expect '^option name Hash type spin'
expect '^option name Threads type spin'
expect '^option name Clear Hash type button'
expect '^uciok$'
expect '^readyok$'
expect '^info depth 4 seldepth [0-9]+ score cp -?[0-9]+ nodes [0-9]+ nps [0-9]+ hashfull [0-9]+ time [0-9]+ pv [a-h][1-8][a-h][1-8]'
expect '^bestmove [a-h][1-8][a-h][1-8]'
expect '^bestmove a1a8$'
expect 'score mate 1 '
expect '^bestmove 0000$'
# searchmoves restricts the root: only a2a3 or h2h3 may be chosen.
expect '^bestmove (a2a3|h2h3)$'
expect 'info string Threads is accepted'

# Every go produced exactly one bestmove: 7 searches in total.
n=$(echo "$out" | grep -c '^bestmove')
[ "$n" -eq 7 ] || fail "expected 7 bestmove lines, got $n"

# The engine must exit on quit (the pipeline above would hang otherwise) and
# an illegal move in a position command must be reported, not crash.
out=$( (printf 'position startpos moves e2e5\ngo depth 2\n'; sleep 1; printf 'quit\n') | "$BIN" )
expect 'info string illegal move e2e5'
expect '^bestmove '

# End of input without quit also terminates cleanly.
out=$(printf 'uci\n' | "$BIN")
expect '^uciok$'
echo "uci session ok"

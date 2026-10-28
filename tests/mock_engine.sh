#!/bin/sh
# A scripted UCI "engine" for testing the match runner's referee.
#   mock_engine.sh illegal   answers every go with an illegal move
#   mock_engine.sh crash     exits as soon as it is asked to search
#   mock_engine.sh slow SEC  sleeps SEC seconds, then answers 0000
#   mock_engine.sh silent    never answers a go
#   mock_engine.sh noise     talks nonsense before and after a legal-looking handshake
#   mock_engine.sh length    answers go with "bestmove N", N being the length of the last position line
mode=$1
delay=${2:-0}
while IFS= read -r line; do
    case "$line" in
        uci)
            [ "$mode" = noise ] && echo "this line is not UCI"
            echo "id name Mock-$mode"
            echo "id author tests"
            echo "uciok"
            ;;
        isready) echo readyok ;;
        position*) last_len=${#line} ;;
        ucinewgame) ;;
        go*)
            case "$mode" in
                illegal) echo "info depth 1 score cp 0"; echo "bestmove a1a1" ;;
                crash) exit 3 ;;
                slow) sleep "$delay"; echo "bestmove 0000" ;;
                silent) sleep 600 ;;
                noise) echo "garbage garbage"; echo "bestmove zzzz" ;;
                length) echo "bestmove ${last_len:-0}" ;;
            esac
            ;;
        quit) exit 0 ;;
    esac
done

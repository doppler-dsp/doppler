#!/usr/bin/env bash
# tui-terminal-check.sh -- run ccsds415-tui the ways CI can read, and require
# that it shows every value and gives the terminal back.
#
# Usage: tui-terminal-check.sh <ccsds415-tui> <directory for its captures>
#
# First its --snapshot, which needs no terminal (tui-snapshot-check.sh). Then
# in a terminal, which script(1) makes: q, Ctrl-C, SIGHUP, SIGQUIT, an error
# and the scene's end. After each, its exit status, the words that follow, and
# its cursor: never shown while the display is up, and shown again before the
# words. Last, the terminal goes away: the program must not stay behind.
# Run with FTXUI 7 (Fedora, package-linux-smoke) and FTXUI 5 (EL8, rpm-walk):
# they leave different things to the program.
set -euo pipefail
export LC_ALL=C.UTF-8 # a column is a character, not a byte
tui="${1:?usage: tui-terminal-check.sh <ccsds415-tui> <directory>}"
out="${2:?a directory for the captures}"
here="$(cd "$(dirname "$0")" && pwd)"
logs="$(mktemp -d)"
trap 'rm -rf "$logs"' EXIT
log="$logs/log"
die() { tail -c 600 "$log" >&2; printf '\nFAIL: the TUI, %s\n' "$*" >&2; exit 1; }

# 10 s, the batch default: the frames panel and its checks need whole frames
# in the locked stream, four a carrier. Unpaced, so about 9 s in all.
"$tui" --snapshot --out "$out" --seconds 10 >"$log" 2>&1 \
    || die "as a snapshot: its checks failed"
bash "$here/tui-snapshot-check.sh" "$log" 2

# A strong signal's clouds are small and far out, and still inside the Symbols
# panel: symbols, which are cyan, in each half of it, not counting its
# outermost columns, where one cut off would be.
for fc in lo hi; do
    "$tui" --snapshot --out "$out" --carrier $fc --esn0 40 >"$log" 2>&1 \
        || die "at 40 dB: its checks failed"
    left=0 right=0 rows=0
    while IFS= read -r row; do
        rows=$((rows + 1)) at=0 cyan=no
        for ((i = 0; i < ${#row}; i++)); do
            case "${row:i:1}" in
                '<') cyan=yes ;;
                '>') cyan=no ;;
                *) if [ $cyan = yes ] && [ $((at % 36)) -ne 0 ]; then
                       if [ $at -lt 18 ]; then left=$((left + 1))
                       else right=$((right + 1)); fi
                   fi
                   at=$((at + 1)) ;;
            esac
        done
        [ $at -eq 37 ] || die "at 40 dB: a Symbols row of $at columns, not 37"
    done < <(sed -n 's/\x1b\[36m/</g; s/\x1b\[\(39\|90\)m/>/g; s/\x1b\[[0-9;]*m//g
                     s/^>*│.*│>*│>*\([^│]*\)│>*\r*$/\1/p' "$log")
    [ $rows -eq 7 ] || die "at 40 dB: $rows Symbols rows, not 7"
    [ $left -gt 0 ] && [ $right -gt 0 ] \
        || die "at 40 dB ($fc): symbols in $left cells at the left, $right at the right"
done

# The offsets of a string's bytes in the log, one a line.
offsets() { LC_ALL=C grep -aboF -- "$1" "$log" | cut -d: -f1 || true; }
pid="$logs/pid"
in_terminal() { # in_terminal <option...>: its process id goes to $pid
    TERM=xterm-256color timeout 40 script -qec \
        "echo \$\$ >$pid; exec $tui --carrier lo $*" /dev/null
}
ends() { # ends <how> <keys|SIGNAL> <after s> <exit> <the words after> [option...]
    local how="$1" keys="$2" after="$3" want="$4" words="$5" rc=0
    shift 5
    (sleep "$after"
     case "$keys" in
         SIG*) kill -s "${keys#SIG}" "$(cat "$pid")" ;;
         *) printf "$keys" ;;
     esac
     sleep 3) | in_terminal "$@" >"$log" 2>&1 || rc=$?
    [ "$rc" -eq "$want" ] || die "$how: exit $rc, not $want"
    local left shown drawn said
    left="$(offsets $'\x1b[?1049l' | sed -n '$p')"
    shown="$(offsets $'\x1b[?25h' | sed -n 1p)"
    drawn="$(offsets 'Signal' | sed -n '$p')"
    said="$(offsets "$words" | sed -n '$p')"
    [ -n "$left" ] && [ "${said:-0}" -gt "$left" ] \
        || die "$how: no \"$words\" on the terminal's own screen"
    [ -n "$shown" ] || die "$how: the cursor did not come back"
    [ "$shown" -gt "${drawn:-0}" ] || die "$how: a cursor beside the display"
}
# An early quit is the user's choice, so it exits 0 on the checks a partial
# run can answer, and says which of the full ones it did not make.
for k in q '\003' SIGHUP SIGQUIT; do
    ends "after $k" "$k" 2 0 'Not checked in a stopped run: ' --out "$out"
    grep -aq 'stopped by the user at ' "$log" \
        && grep -aq 'the capture is complete' "$log" \
        || die "after $k: it did not say what it checked"
done
ends 'after an error' '' 2 1 'error: ' --out "$out/none/such"
ends "at the scene's end" q 6 0 'all checks passed' \
    --out "$out" --seconds 6 --unpaced
# The window closed, during the run and on the last screen: script(1) killed,
# which takes the terminal away.
field() { sed -n "s/^$2:[[:space:]]*//p" "/proc/$1/status" 2>/dev/null || true; }
# Not a zombie, which a container's first process may never collect.
running() { case "$(field "$1" State)" in '' | Z*) return 1 ;; esac; }
gone() { # gone <when> <after s> [option...]
    local when="$1" after="$2" i
    shift 2
    sleep 20 | in_terminal --out "$out" "$@" >"$log" 2>&1 &
    sleep "$after"
    running "$(cat "$pid")" || die "$when: it was not running"
    kill -9 "$(field "$(cat "$pid")" PPid)"
    for ((i = 0; i < 50; i++)); do
        running "$(cat "$pid")" || return 0
        sleep 0.1
    done
    kill -9 "$(cat "$pid")"
    die "$when: still running 5 s after its terminal went away"
}
gone 'closed during the run' 2
gone 'closed on the last screen' 6 --seconds 6 --unpaced
echo "tui-terminal-check: the cursor hidden, and back after q, Ctrl-C, SIGHUP, SIGQUIT, an error and the end; gone with its terminal"

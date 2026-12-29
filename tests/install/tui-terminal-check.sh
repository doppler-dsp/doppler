#!/usr/bin/env bash
# tui-terminal-check.sh -- run ccsds415-tui the ways CI can read, and require
# that it shows every value and gives the terminal back.
#
# Usage: tui-terminal-check.sh <ccsds415-tui> <directory for its captures>
#
# First its --snapshot, which needs no terminal (tui-snapshot-check.sh). Then
# in a terminal, which script(1) makes: q, Ctrl-C, an error and the scene's
# end. After each, its exit status, the words that follow, and its cursor:
# never shown while the display is up, and shown again before the words.
# Run with FTXUI 7 (Fedora, package-linux-smoke) and FTXUI 5 (EL8, rpm-walk):
# they leave different things to the program.
set -euo pipefail
tui="${1:?usage: tui-terminal-check.sh <ccsds415-tui> <directory>}"
out="${2:?a directory for the captures}"
here="$(cd "$(dirname "$0")" && pwd)"
logs="$(mktemp -d)"
trap 'rm -rf "$logs"' EXIT
log="$logs/log"
die() { tail -c 600 "$log" >&2; echo "FAIL: the TUI, $*" >&2; exit 1; }

# 10 s, the batch default: the frames panel and its checks need whole frames
# in the locked stream, four a carrier. Unpaced, so about 9 s in all.
"$tui" --snapshot --out "$out" --seconds 10 >"$log" 2>&1 \
    || die "as a snapshot: its checks failed"
bash "$here/tui-snapshot-check.sh" "$log" 2

# The offsets of a string's bytes in the log, one a line.
offsets() { LC_ALL=C grep -aboF -- "$1" "$log" | cut -d: -f1 || true; }
ends() { # ends <how> <keys> <after s> <exit> <the words after> [option...]
    local how="$1" keys="$2" after="$3" want="$4" words="$5" rc=0
    shift 5
    (sleep "$after"; printf "$keys"; sleep 3) \
        | TERM=xterm-256color timeout 40 \
            script -qec "$tui --carrier lo $*" /dev/null >"$log" 2>&1 || rc=$?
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
for k in q '\003'; do
    ends "after $k" "$k" 2 0 'Not checked in a stopped run: ' --out "$out"
    grep -aq 'stopped by the user at ' "$log" \
        && grep -aq 'the capture is complete' "$log" \
        || die "after $k: it did not say what it checked"
done
ends 'after an error' '' 2 1 'error: ' --out "$out/none/such"
ends "at the scene's end" q 6 0 'all checks passed' \
    --out "$out" --seconds 6 --unpaced
echo "tui-terminal-check: the cursor hidden, and back after q, Ctrl-C, an error and the end"

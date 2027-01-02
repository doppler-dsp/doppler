#!/usr/bin/env bash
# console-terminal-check.sh -- run `ccsds415 --console` in a terminal and
# require that it shows its values and gives the terminal back.
#
# Usage: console-terminal-check.sh <ccsds415>
#
# The console itself is tested in native/tests/console, on all three systems:
# every way out, a closed terminal and one that nobody reads. This asks whether
# a project built on the installed package gets one that works: script(1) makes
# the terminal, and q, Ctrl+C, SIGTERM and the scene's end each end it.
# package-linux-smoke and rpm-walk run it.
set -euo pipefail
export LC_ALL=C.UTF-8
exe="$(realpath "${1:?usage: console-terminal-check.sh <ccsds415>}")"
logs="$(mktemp -d)"
trap 'rm -rf "$logs"' EXIT
cd "$logs" # the console keeps what is printed in a file where it starts
die() { tail -c 900 log >&2; printf '\nFAIL: the console, %s\n' "$*" >&2; exit 1; }

# The place of a string's last byte-for-byte match in the log.
last() { grep -aboF -- "$1" log | cut -d: -f1 | sed -n '$p'; }

ends() { # ends <how> <keys|SIGNAL> <after s> <the words after> [option...]
    local how="$1" keys="$2" after="$3" words="$4" rc=0
    shift 4
    rm -f pid
    (sleep "$after"
     case "$keys" in
         SIG*) kill -s "${keys#SIG}" "$(cat pid)" ;;
         *) printf "$keys" || true ;; # it may have ended: the exit says how
     esac
     sleep 2) | TERM=xterm-256color timeout 40 script -qec \
        "stty rows 24 cols 80; echo \$\$ >pid; exec '$exe' --console --carrier lo $*" \
        /dev/null >log 2>&1 || rc=$?
    [ "$rc" -eq 0 ] || die "$how: exit $rc"
    local up down said
    up="$(last $'\x1b[?1049h')" down="$(last $'\x1b[?1049l')"
    said="$(last "$words")"
    [ -n "$up" ] && [ "${down:-0}" -gt "$up" ] \
        || die "$how: its screen did not come and go"
    [ "${said:-0}" -gt "$down" ] \
        || die "$how: no \"$words\" on the terminal's own screen"
    [ "$(last $'\x1b[?25h' || true)" -gt "$(last 'Signal')" ] \
        || die "$how: the cursor did not come back"
    [ -z "$(ls ./*.log 2>/dev/null)" ] || die "$how: what it kept is still there"
}

ends "at the scene's end" q 9 'all checks passed' --seconds 6
sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' log >text # without colors and places
for value in '● yes' 'dB-Hz' 'MSa/s' 'eb90' ' octets'; do
    grep -aqF -- "$value" text || die "it never showed \"$value\""
done
for key in q '\003' SIGTERM; do
    ends "after $key" "$key" 3 'Stopped after '
done
echo "console-terminal-check: the values shown, and the terminal back after the end, q, Ctrl+C and SIGTERM"

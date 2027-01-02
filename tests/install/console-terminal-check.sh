#!/usr/bin/env bash
# console-terminal-check.sh -- run `ccsds415 --console` and doppler-console in
# a terminal, and require that each shows its values and gives the terminal
# back.
#
# Usage: console-terminal-check.sh <ccsds415>
#
# The console itself is tested in native/tests/console, on all three systems:
# every way out, a closed terminal and one that nobody reads. This asks whether
# a project built on the installed package gets one that works: script(1) makes
# the terminal, and q, Ctrl+C, SIGTERM and the scene's end each end it.
# doppler-console starts both carriers from the build's carriers.view.
# package-linux-smoke and rpm-walk run it.
set -euo pipefail
export LC_ALL=C.UTF-8
exe="$(realpath "${1:?usage: console-terminal-check.sh <ccsds415>}")"
view="$(dirname "$exe")/carriers.view"
command -v doppler-console >/dev/null \
    || { echo "FAIL: there is no doppler-console" >&2; exit 1; }
logs="$(mktemp -d)"
trap 'rm -rf "$logs"' EXIT
cd "$logs" # the console keeps what is printed in a file where it starts
die() { tail -c 900 log >&2; printf '\nFAIL: the console, %s\n' "$*" >&2; exit 1; }

# The place of a string's last byte-for-byte match in the log.
last() { grep -aboF -- "$1" log | cut -d: -f1 | sed -n '$p'; }

# ends <how> <keys|SIGNAL> <after s> <the words after> <command> [option...]
ends() {
    local how="$1" keys="$2" after="$3" words="$4" rc=0
    shift 4
    rm -f pid
    (sleep "$after"
     case "$keys" in
         SIG*) kill -s "${keys#SIG}" "$(cat pid)" ;;
         # One after the other. It may have ended: the exit says how.
         *) for k in ${keys//,/ }; do printf "$k" || true; sleep 2; done ;;
     esac
     sleep 2) | TERM=xterm-256color timeout 40 script -qec \
        "stty rows 24 cols 80; echo \$\$ >pid; exec $*" \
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

one="'$exe' --console --carrier lo"
ends "at the scene's end" q 9 'all checks passed' "$one" --seconds 6
sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' log >text # without colors and places
for value in '● yes' 'dB-Hz' 'MSa/s' 'eb90' ' octets'; do
    grep -aqF -- "$value" text || die "it never showed \"$value\""
done
for key in q '\003' SIGTERM; do
    ends "after $key" "$key" 3 'Stopped after ' "$one"
done

# Both at once: 2.8 GHz is chosen and stopped, and q ends the other.
ends "doppler-console" '\033[B,s,q' 7 '2.8GHz has ended. ' \
    "doppler-console '$view'"
sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' log >text
for value in '2.2GHz' '2.8GHz' '● yes' 'C/N0 dB-Hz' 's stop 2.8GHz'; do
    grep -aqF -- "$value" text || die "doppler-console never showed \"$value\""
done
for carrier in 2.2GHz 2.8GHz; do
    grep -qF 'Stopped after ' "$(dirname "$view")/$carrier.log" \
        || die "doppler-console: $carrier has no report in its log"
done
# From /proc: a small image has no pgrep.
running="$(cat /proc/[0-9]*/cmdline 2>/dev/null | tr '\0' ' ' || true)"
case "$running" in
    '') die "no list of what is running" ;;
    *'--live 2.2GHz'* | *'--live 2.8GHz'*)
        die "doppler-console left a receiver running" ;;
esac
echo "console-terminal-check: the values shown, and the terminal back after the end, q, Ctrl+C and SIGTERM; doppler-console ran both carriers and ended them"

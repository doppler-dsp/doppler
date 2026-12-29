#!/usr/bin/env bash
# tui-snapshot-check.sh -- read ccsds415-tui --snapshot's output and require
# every panel's label, each with a value of its kind, once per carrier, and
# every line of the display to be exactly 78 columns wide. The progress line
# comes twice, half-way and at the end, with every part at the same columns.
#
# Usage: tui-snapshot-check.sh <snapshot output file> <carriers>
#
# The TUI's panels are its contract with a reader: a label with no value, or
# a value that is not the kind the label promises, is a broken panel even
# when the program exits 0. So each label is matched with the value pattern
# it must carry, and counted: it must appear once per carrier. A label its
# value cut into, or an edge out of line, fails too.
set -euo pipefail
export LC_ALL=C.UTF-8 # a column is a character, not a byte
out="$1"
want="$2"
die() { echo "FAIL: $*" >&2; exit 1; }

num='[0-9]+\.[0-9]'
count='[0-9][0-9,]*'
# label | the value that must follow it on its line. The scene has ended, so
# none may still read "–", "there is no value yet".
rows=(
    "Locked|● (yes|searching|refining|tracking|lost)"
    "C/N0|$num dB-Hz"
    "Es/N0|-?$num dB"
    "Doppler|[-+]$num Hz"
    "Speed|$num × real time"
    "Time per sample|$num of $num ns"
    "Frames|$count"
    "passed CRC|$count"
    "failed CRC|$count"
    "Missed|$count"
    "Last frame|$count octets"
    "Spacecraft / channel|[0-9]+ / [0-9]+"
    "Polarity|(normal|inverted)"
    "Symbol slips|$count"
)
text="$(sed -e 's/\x1b\[[0-9;?]*[a-zA-Z]//g; s/\r$//' "$out")"
display="$(grep -E '^[╭│╰]|^ ━' <<<"$text")" \
    || die "no display in $out"
while IFS= read -r line; do
    [ "${#line}" -eq 78 ] || die "a line of ${#line} columns, not 78: $line"
done <<<"$display"
# The progress lines: bar, time and key, by the columns each starts at.
mapfile -t bars < <(grep '^ ━' <<<"$display")
[ "${#bars[@]}" -eq $((2 * want)) ] \
    || die "${#bars[@]} progress lines, want two per carrier"
places=""
for i in "${!bars[@]}"; do
    line="${bars[$i]}"
    done=''; [ $((i % 2)) -eq 0 ] || done='done, '
    [[ "$line" =~ ^\ (━+─*)\ +[0-9.]+\ /\ [0-9.]+\ s\ +(done,\ )?q\ quit\ $ ]] \
        || die "not a progress line: $line"
    bar="${#BASH_REMATCH[1]}"
    [ "${BASH_REMATCH[2]}" = "$done" ] \
        || die "the $([ -n "$done" ] && echo last || echo half-way) progress line is wrong: $line"
    time="${line%% /*}" key="${line%%q quit*}"
    now="bar 1 to $bar, time to ${#time}, key at ${#key}"
    [ -z "$places" ] || [ "$now" = "$places" ] \
        || die "the progress line moves: $places, then $now"
    places="$now"
done
# One panel under the other: with \r\r\n for a line's end, as Windows writes
# FTXUI's own \r\n, every other line reads as blank.
n="$({ grep -A1 '^ CCSDS 415 receiver ' <<<"$text" || true; } \
    | grep -c '^╭─Signal' || true)"
[ "$n" -eq "$want" ] || die "the display is not single-spaced"
plain="$(tr '\n' '~' <<<"$display" | sed -e 's/[│╭╮╰╯─]/ /g' | tr '~' '\n')"
for r in "${rows[@]}"; do
    label="${r%%|*}"
    value="${r#*|}"
    # Two panels share a line, so a label is found anywhere on it, after a
    # space. No match is an answer (0), not an error: die names the row.
    n="$({ grep -oE " ${label} +${value}( |$)" <<<"$plain" || true; } \
        | wc -l)"
    [ "$n" -eq "$want" ] \
        || die "panel row '$label' with a value like /$value/: found $n, want $want"
done
echo "tui-snapshot-check: ${#rows[@]} rows, each with its value, on $want carrier(s)"

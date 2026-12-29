#!/usr/bin/env bash
# rpm-consumer-unlocked.sh -- a receiver of the 415.1-B-1 example that never
# locks says so, on one screen.
#
# Usage: rpm-consumer-unlocked.sh <ccsds415 binary> <scratch dir>
#
# Far below the point's Es/N0 the receiver never locks, and then most of its
# probes have nothing to record either. The table and every failed check must
# fit an 80 x 24 terminal, the lock first; the silent probes are one sentence
# with their number and the first one's name, and --verbose names them all.
# Failed checks go to stderr.
set -euo pipefail
bin="$1"
out="$2"
die() { echo "FAIL: $*" >&2; exit 1; }

# option | which run that is
for c in "--esn0 -6 --seconds 6|too weak to lock" \
    "--seconds 0.02|over before it locks"; do
    opt="${c%%|*}"
    what="${c#*|}"
    # shellcheck disable=SC2086  # opt is several words, on purpose
    if "$bin" --carrier hi $opt --out "$out" >"$out/said" 2>"$out/failed"
    then
        die "$what: exited 0"
    fi
    # Two lines are left for the command and make's own error.
    cat "$out/said" "$out/failed" >"$out/screen"
    lines="$(wc -l <"$out/screen")"
    [ "$lines" -le 22 ] || die "$what: $lines lines, not one screen"
    # In characters: grep's are, and mawk's length, Ubuntu's awk, is in bytes.
    wide="$(LC_ALL=C.UTF-8 grep -E '^.{79,}' "$out/screen" || true)"
    [ -z "$wide" ] || die "$what: wider than 78 columns: $wide"
    ! grep '✗' "$out/said" || die "$what: a failed check went to stdout"
    head -n 1 "$out/failed" | grep 'should lock within' >/dev/null \
        || die "$what: the lock is not first: $(cat "$out/failed")"
    [ "$(grep -c '✗.* probe' "$out/failed")" = 1 ] \
        || die "$what: not one sentence for the probes: $(cat "$out/failed")"
    text="$(tr -s ' \n' '  ' <"$out/failed")"
    [[ "$text" =~ should\ record:\ ([0-9]+)\ did\ not,\ the\ first\ rx\. ]] \
        || die "$what: no number or no first name: $text"
    n="${BASH_REMATCH[1]}"
    # shellcheck disable=SC2086
    named="$({ "$bin" --verbose --carrier hi $opt --out "$out" 2>&1 >/dev/null \
        || true; } | grep -oE '(rx|app)\.[a-z0-9_.]*[a-z0-9_]' | sort -u | wc -l)"
    [ "$named" = "$n" ] || die "$what: --verbose names $named of the $n probes"
    echo "rpm-consumer-unlocked: $what: $lines lines, the lock first, $n" \
         "silent probes in one sentence"
done

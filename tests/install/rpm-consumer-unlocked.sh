#!/usr/bin/env bash
# rpm-consumer-unlocked.sh -- a run of the C++ 415 example whose receiver
# never locks fails, and says why in one sentence for each carrier.
#
# Usage: rpm-consumer-unlocked.sh <ccsds415 binary> <scratch dir>
#
# It is the program's one failed check that a user can bring about: a signal
# far too weak, or a run that is over too soon. The reason goes to stderr.
set -euo pipefail
bin="$1"
out="$2"
die() { echo "FAIL: $*" >&2; exit 1; }

# options | which run that is
for c in "--esn0 -6 --seconds 6|too weak to lock" \
    "--seconds 0.02|over before it locks"; do
    opt="${c%%|*}"
    what="${c#*|}"
    rc=0
    # shellcheck disable=SC2086  # opt is several words, on purpose
    "$bin" $opt --out "$out" >"$out/said" 2>"$out/failed" || rc=$?
    [ "$rc" -eq 1 ] || die "$what: exit $rc, not 1"
    ! grep 'all checks passed' "$out/said" || die "$what: it said it passed"
    [ "$(wc -l <"$out/failed")" -eq 2 ] \
        && [ "$(grep -c 'GHz: the receiver should lock, and never did' \
            "$out/failed")" -eq 2 ] \
        || die "$what: not one sentence a carrier: $(cat "$out/failed")"
    echo "rpm-consumer-unlocked: $what: exit 1, one sentence a carrier"
done

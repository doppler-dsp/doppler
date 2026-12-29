#!/usr/bin/env bash
# rpm-consumer-cut.sh -- what plot.py of rpm-consumer/ccsds-415 does with the
# capture of a run that was killed.
#
# Usage: rpm-consumer-cut.sh <a run's captures> <python with numpy...>
#
# The program writes a capture's sidecar when its carrier ends. So a killed
# run leaves records without one, or, where an earlier run was, with that
# run's; or, killed in that very write, with the start of one. Each has to be
# refused in a sentence, and nothing plotted.
set -euo pipefail
have="${1:?usage: rpm-consumer-cut.sh <captures> <python...>}"
shift
plot="$(cd "$(dirname "$0")/../.." \
    && pwd)/example-projects/rpm-consumer/ccsds-415/plot.py"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
die() { cat "$work/said" >&2; echo "FAIL: $*" >&2; exit 1; }
name=ccsds415-2.8GHz.tlm

refused() { # refused <what>
    local rc=0
    "${python[@]}" "$plot" "$work/out" --save >"$work/said" 2>&1 || rc=$?
    [ "$rc" -eq 1 ] || die "$1: plot.py exited $rc, not 1"
    grep -F "$name is incomplete, " "$work/said" >/dev/null \
        || die "$1: plot.py did not say that the capture is incomplete"
    ! grep Traceback "$work/said" >/dev/null || die "$1: a traceback"
    [ -z "$(find "$work/out" -name '*.png')" ] || die "$1: it plotted"
}
python=("$@")
mkdir "$work/out"
cp "$have"/*.tlm "$have"/*.tlm-meta "$work/out/"
rm "$work/out/$name-meta"
refused "killed in an empty folder"
cp "$have/$name-meta" "$work/out/"
truncate -s 1M "$work/out/$name"
refused "killed where an earlier run was"
cp "$have/$name" "$work/out/"
for bytes in 0 "$(($(stat -c %s "$have/$name-meta") / 2))"; do
    head -c "$bytes" "$have/$name-meta" >"$work/out/$name-meta"
    refused "killed with $bytes bytes of the sidecar written"
done
echo "rpm-consumer-cut: a killed run's capture is refused in a sentence, with no sidecar, with an earlier run's and with the start of one"

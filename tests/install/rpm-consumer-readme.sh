#!/usr/bin/env bash
# rpm-consumer-readme.sh -- the table in the C++ 415 example's README is what
# the program prints.
#
# Usage: rpm-consumer-readme.sh <ccsds415 binary> <scratch dir> <README.md>
#
# Compared: the heading, the carriers and the rows of frames, which are the
# same on every machine. The lock's time and the speed are not compared.
set -euo pipefail
bin="$1"
out="$2"
readme="$3"
rows='^CCSDS 415 receiver|^ +[0-9.]+ GHz|^  Frames read|^    (passed|failed) CRC'
want="$(awk '/^```text/ { f = 1; next } /^```/ { f = 0 } f' "$readme" \
    | grep -E "$rows" || true)"
have="$("$bin" --out "$out" | grep -E "$rows" || true)"
n="$(grep -c . <<<"$want" || true)"
[ "$n" -eq 5 ] || { echo "FAIL: $readme: $n of the table's 5 rows" >&2; exit 1; }
diff <(echo "$want") <(echo "$have") >&2 \
    || { echo "FAIL: $readme (<) is not what the program prints (>)" >&2; exit 1; }
echo "rpm-consumer-readme: the README's table is what the program prints"

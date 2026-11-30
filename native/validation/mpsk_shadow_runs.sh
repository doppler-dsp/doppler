#!/usr/bin/env bash
# Development tool, not a gate: mpsk_shadow_runs.c's three builds compared,
# from a fresh set of inputs, with the cases that must fail.
#
#   mpsk_shadow_runs.sh ORIGINAL_TREE WORK_DIR
#
# Run it from this branch's tree. ORIGINAL_TREE is a checkout of the
# origin/main commit the branch starts from; both trees need `make build`.
# WORK_DIR is emptied.
A=${1:?original tree} D=${2:?work directory}
B=$(git rev-parse --show-toplevel)
cd "$B" || exit 1
rm -rf "$D"; mkdir -p "$D"/{in,orig,off,on64,on128,on256,neg-event,neg-byte,neg-truth,neg-full}
F="-O2 -ffp-contract=off -Wall -Wextra"
SRC=native/validation/mpsk_shadow_runs.c
gcc $F -DSHADOW_HAS=0 -I"$A"/native/inc -I"$A"/build/native/inc -I"$B"/native/tests $SRC "$A"/build/libdoppler.a -lm -lpthread -o "$D"/runs_orig || exit 1
gcc $F -DSHADOW_HAS=1 -I"$B"/native/inc -I"$B"/build/native/inc -I"$B"/native/tests $SRC "$B"/build/libdoppler.a -lm -lpthread -o "$D"/runs_branch || exit 1
echo "original: $(git -C "$A" rev-parse HEAD)"
echo "branch:   $(git rev-parse HEAD) $(git status --porcelain | wc -l) uncommitted files"
echo "harness:  $(gcc --version | head -1); $F"
echo "arch:     $(uname -m)"
echo "cpu:      $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2)"
for f in "$A"/build/libdoppler.a "$B"/build/libdoppler.a "$D"/runs_orig "$D"/runs_branch; do
	echo "sha256:   $(sha256sum "$f" | cut -c1-64)  ${f#"$HOME"/}"
done
echo "library:  $(python3 -I -c "
import json
for e in json.load(open('$B/build/compile_commands.json')):
    if e['file'].endswith('mpsk_receiver_core.c'):
        c=e.get('command',''); print(' '.join(a for a in c.split() if a.startswith(('-O','-m','-f','-std','-D'))) ); break
")"
"$D"/runs_branch gen "$D"/in || exit 1
echo "inputs: $(wc -l < "$D"/in/MANIFEST) files, manifest sha256 $(sha256sum "$D"/in/MANIFEST | cut -c1-64)"
"$D"/runs_orig run "$D"/in "$D"/orig orig; echo "orig exit $?"
"$D"/runs_branch run "$D"/in "$D"/off off; echo "off exit $?"
for N in 64 128 256; do "$D"/runs_branch run "$D"/in "$D"/on$N on:$N > "$D"/on$N.txt 2> "$D"/on$N.err; echo "on:$N exit $? ($(wc -l < "$D"/on$N.err) complaints, $(grep -c . "$D"/on$N.txt) pass lines, accounting errors $(awk '{for(i=1;i<NF;i++) if($i=="accounting-errors") s+=$(i+1)} END{print s}' "$D"/on$N.txt))"; done
for m in off on64 on128 on256; do n=0; for f in "$D"/orig/*.rec; do cmp -s "$f" "$D"/$m/"$(basename "$f")" || { n=$((n+1)); echo "DIFF $m $(basename "$f")"; }; done; echo "$m against original: $n of $(ls "$D"/orig/*.rec | wc -l) records differ"; done
echo "--- cases that must fail"
SHADOW_NO_EVENT=1 "$D"/runs_branch run "$D"/in "$D"/neg-event on:128 >/dev/null 2>"$D"/neg-event.err; echo "no event: exit $?, $(grep -c INVALID "$D"/neg-event.err) INVALID lines; $(head -1 "$D"/neg-event.err)"
cp -r "$D"/in "$D"/in-bad; printf '\x01' | dd of="$D"/in-bad/n4_t00.in bs=1 seek=4001 conv=notrunc status=none
cmp -s "$D"/in/n4_t00.in "$D"/in-bad/n4_t00.in && echo "byte NOT changed"
"$D"/runs_branch run "$D"/in-bad "$D"/neg-byte off 2>"$D"/neg-byte.err; echo "changed byte: exit $?; $(head -1 "$D"/neg-byte.err)"
cp -r "$D"/in "$D"/in-bad-truth
printf '\x00' | dd of="$D"/in-bad-truth/n4_t00.truth bs=1 seek=100 conv=notrunc status=none
cmp -s "$D"/in/n4_t00.truth "$D"/in-bad-truth/n4_t00.truth && echo "truth byte NOT changed"
"$D"/runs_branch run "$D"/in-bad-truth "$D"/neg-truth off 2>"$D"/neg-truth.err
echo "changed truth: exit $?; $(head -1 "$D"/neg-truth.err)"
SHADOW_SMALL_LOG=1 "$D"/runs_branch run "$D"/in "$D"/neg-full on:128 >/dev/null 2>"$D"/neg-full.err; echo "full log: exit $?, $(grep -c INCOMPLETE "$D"/neg-full.err) INCOMPLETE lines"
n=0; for f in "$D"/orig/*.rec; do cmp -s "$f" "$D"/neg-full/"$(basename "$f")" || n=$((n+1)); done; echo "full log against original: $n records differ"
# every case's events: the receiver's from its record, the log's per length
{
	for f in "$D"/orig/*.rec; do
		c=$(basename "$f" .rec)
		sed -n "s/^telemetry \([01]\) hash [0-9a-f]* final-state [0-9a-f]* /$c tlm \1: /p" "$f"
	done
	cat "$D"/on64.txt "$D"/on128.txt "$D"/on256.txt
} >"$D"/events.txt
echo "events: $(wc -l <"$D"/events.txt) lines in events.txt"
(cd "$D" && sha256sum in/* orig/* off/* on64/* on128/* on256/* ./*.txt ./*.err runs_orig runs_branch >SHA256SUMS)
echo "package: $(wc -l <"$D"/SHA256SUMS) files hashed; SHA256SUMS is $(sha256sum "$D"/SHA256SUMS | cut -c1-64)"

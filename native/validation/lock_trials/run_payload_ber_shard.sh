#!/usr/bin/env bash
# One box's shard of the payload-BER sweep (PLAN_dttl_ber_5s.md).
#
# usage: run_payload_ber_shard.sh OUTDIR FIRST LAST
#
# Seeds FIRST..LAST, inclusive, so a split across boxes is two ranges of
# one command. Every seed runs at 4, 6, 8 and 10 dB with the same channel
# draw and noise (the draw and the noise come from the seed alone). The
# carrier is a block design: an even seed runs at 2.2 GHz and an odd one at
# 2.8 GHz, so a seed has one carrier at every SNR. Each (seed, SNR) writes
# OUTDIR/s<seed>_e<dB>.csv (the per-period record) and .err (the summary
# line, the verdict and any refusal). SECS sets the trial length (default
# 5); TRIAL_ARGS passes flags to every trial (an arm: `--gap-kick 0.2`).
#
# OUTDIR/MANIFEST records the shard: the box, the compiler that built the
# trial (from the build's CMakeCache), the commit, the seeds and the
# arguments, so shards from two boxes pool only when they say what they ran
# on. Jobs run one per core. LT_HOST, LT_HARNESS_SHA and LT_BUILD_SHA must
# be set by the caller, and the trial refuses without them. LT_HOST is the
# machine's type, such as its CPU model, never its hostname: the MANIFEST
# and the rows are tracked (#3776).
set -euo pipefail
out=$1
first=$2
last=$3
: "${LT_HOST:?set LT_HOST}" "${LT_HARNESS_SHA:?}" "${LT_BUILD_SHA:?}"
bin=${BIN:-build/native/validation/validate_payload_ber_trial}
export SECS=${SECS:-5} TRIAL_ARGS=${TRIAL_ARGS:-}
cache=$(dirname "$(dirname "$(dirname "$bin")")")/CMakeCache.txt
cc=$(sed -n 's/^CMAKE_C_COMPILER:[A-Z]*=//p' "$cache")
mkdir -p "$out"
{
  echo "host=$LT_HOST harness=$LT_HARNESS_SHA build=$LT_BUILD_SHA"
  echo "seeds=$first..$last secs=$SECS trial_args=$TRIAL_ARGS"
  echo "cc=$cc $("$cc" --version | sed -n 1p)"
  echo "uname=$(uname -srm)"
} > "$out/MANIFEST"
for ((seed = first; seed <= last; seed++)); do
  if ((seed % 2 == 0)); then fc=2.2; else fc=2.8; fi
  for db in 4 6 8 10; do
    printf '%s %s %s\n' "$seed" "$fc" "$db"
  done
done | xargs -P "$(getconf _NPROCESSORS_ONLN)" -L 1 \
  bash -c '"$0" --fc "$3" --esn0 "$4" --seed "$2" --secs "$SECS" \
             $TRIAL_ARGS > "$1/s$2_e$4.csv" 2> "$1/s$2_e$4.err"' \
  "$bin" "$out"

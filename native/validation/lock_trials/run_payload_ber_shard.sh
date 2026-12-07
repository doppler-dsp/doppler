#!/usr/bin/env bash
# One box's shard of the payload-BER sweep (PLAN_dttl_ber_5s.md).
#
# usage: run_payload_ber_shard.sh OUTDIR SEED...
#
# Every seed runs at 4, 6, 8 and 10 dB with the same channel draw and noise
# (the draw and the noise come from the seed alone). The carrier is a block
# design: an even seed runs at 2.2 GHz and an odd one at 2.8 GHz, so a seed has
# one carrier at every SNR. Each (seed, SNR) writes OUTDIR/s<seed>_e<dB>.csv
# (the per-frame record) and .err (the one-line summary and any refusal).
# Jobs run one per core. LT_HOST, LT_HARNESS_SHA and LT_BUILD_SHA must be set
# by the caller, and the trial refuses without the SHAs.
set -euo pipefail
out=$1
shift
: "${LT_HOST:?set LT_HOST}" "${LT_HARNESS_SHA:?}" "${LT_BUILD_SHA:?}"
bin=${BIN:-build/native/validation/validate_payload_ber_trial}
mkdir -p "$out"
for seed in "$@"; do
  if ((seed % 2 == 0)); then fc=2.2; else fc=2.8; fi
  for db in 4 6 8 10; do
    printf '%s %s %s\n' "$seed" "$fc" "$db"
  done
done | xargs -P "$(getconf _NPROCESSORS_ONLN)" -L 1 \
  bash -c '"$0" --fc "$3" --esn0 "$4" --seed "$2" --secs 5 \
             > "$1/s$2_e$4.csv" 2> "$1/s$2_e$4.err"' "$bin" "$out"

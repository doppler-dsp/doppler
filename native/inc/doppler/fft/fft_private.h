/**
 * @file fft_private.h
 * @brief dp_fft_execute_many_cf32()/_cf64()'s gather width and its float
 *        lanes, shared with the correlator's row and column stages.
 *
 * Not part of the public API.  The FFT's batched path, the correlator,
 * and their tests and benches include it (docs/design/fft-many.md).
 */
#ifndef DP_FFT_PRIVATE_H
#define DP_FFT_PRIVATE_H

#include "doppler/fft/fft_core.h"
#include "doppler/pocketfft/pocketfft_private.h"

/** CF32 sequences dp_fft_execute_many_cf32() gathers side by side (CF64:
 *  half as many), and the column count the correlator's slow-time and 2-D
 *  column stages take at a time.  A strided transform reads down columns
 *  a row apart; gathering this many neighbouring columns per row turns
 *  each strided read into one contiguous run.  Measured, one thread:
 *  - the correlator's column stage at (ny, nx) = (256, 4096) (#2666): a
 *    gather of 1, 81 ms; 4, 8.0 ms; 8, 3.9 ms; 16, 2.2 ms; 32, 3.6 ms;
 *    64, 6.1 ms;
 *  - 512 columns of length n = 256 to 65536 (`bench_fft_core`'s
 *    many_cols_gather rows, aarch64): 16 is the fastest at n = 16384
 *    and 65536, and within 11% of the fastest at every smaller n.
 *  The scratch therefore grows with n: 16 * n * 8 bytes for the gather,
 *  and as much again for the scatter when the bins are strided.  Capping
 *  it by bytes instead cost 1.8x at n = 16384 and 2.9x at n = 65536 in
 *  the same rows. */
#define DP_FFT_MANY_GATHER 16

/** CF32 sequences one group of float lanes transforms together. */
#define DP_FFT_MANY_LANES 4

/**
 * @brief Does dp_fft_execute_many_cf32() run this plan in float lanes?
 *
 * Where it does, a sequence's last bits depend on whether its group of
 * DP_FFT_MANY_LANES was full; where it does not, a sequence is the same
 * bytes alone or in any batch.  A caller that promises one answer per
 * sequence fixes the groups itself.
 *
 * @param state Allocated FFT engine (non-NULL).
 * @return 1 if groups of four run in lanes, else 0.
 */
static inline int
dp_fft_many_has_lanes (const dp_fft_state_t *state)
{
  return dp_pocketfft_has_lanes (state->plan_f32);
}

/** The least work a worker's share of a dp_fft_execute_many_*() batch
 *  must hold before the batch is split across an instance's workers, in
 *  units of n * ceil(log2 n) per sequence.  Below it, waking the pool
 *  can cost more than the share saves, so the call runs on the caller.
 *
 *  Set by `make bench-fft-split-sweep`, which times real batches split
 *  and unsplit, back to back.  The criterion: from this much work up, two
 *  workers are at least 1.2x one, and four are never slower than one.
 *  The least work that met it, in three runs on each machine:
 *  - x86, 20 threads, native Linux: CF32 245760; CF64 98304 to 163840;
 *  - x86, 16 threads, WSL2: CF32 196608 to 327680; CF64 81920;
 *  - a four-core ARM board: CF32 24576; CF64 12288.
 *  The value is the native x86 figure rounded up to a power of two.
 *  Under WSL2 a two-worker CF32 split of exactly this much work a share
 *  measured 1.26x, 0.95x and 1.27x; every larger one was 1.22x or more.
 *
 *  It is a share of about 31, 33 and 535 us of CF32 work on the three.
 *  validate_dp_parallel_rod puts the break-even of two workers, back to
 *  back, at 4 us on the first for work that touches no memory, and at 40
 *  and 30 us on the others, where the figure is the work asked for and
 *  not what it took.  The cost
 *  of one value for every machine: a slower processor leaves batches on
 *  one worker that a split would speed up, about ten times the batch
 *  size on the ARM board.  Calls after an idle gap need more work a share
 *  than this, and it does not cover them (docs/guide/fft.md). */
#define DP_FFT_MANY_SPLIT_WORK ((size_t)1 << 18)

/** The fewest groups of DP_FFT_MANY_LANES length-@p n sequences that hold
 *  @p split_work units of n * ceil(log2 n), at least 1.
 *
 *  Divides before it rounds up, so it is right at every @p split_work,
 *  SIZE_MAX included: that asks for more groups than any batch has, and is
 *  how a test forbids a split.  Adding first would wrap there and give 1,
 *  which splits as much as possible instead. */
static inline size_t
dp_fft_many_min_groups (size_t n, size_t split_work)
{
  size_t lg = 1;
  while (lg < 63 && ((size_t)1 << lg) < n)
    lg++;
  const size_t per_group = DP_FFT_MANY_LANES * n * lg;
  const size_t groups
      = split_work / per_group + (split_work % per_group != 0);
  return groups ? groups : 1;
}

#endif /* DP_FFT_PRIVATE_H */

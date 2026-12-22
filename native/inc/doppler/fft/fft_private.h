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

/** Bytes of CF64 columns gathered at once above which
 *  dp_fft_execute_many_cf64() gathers half as many, 4 and not 8.
 *
 *  `make bench-fft-gather64-sweep` prints FFT2D's time at 2, 4 and 8
 *  columns over one at a time.  On aarch64 (Snapdragon X2 Elite, 96 KB of
 *  L1 data cache) 8 is the fastest at 512 x 512, 0.68 against 0.85 for 4,
 *  where eight columns are 64 KB.  From 800 points on 4 is ahead by up to
 *  9% and never behind by more than 3%, and 8 was confirmed slower than one
 *  at a time at 1024 x 1024 with every thread.  On x86-64 8 is within 2% of
 *  the fastest at every length to 16384, so there is no limit there, nor on
 *  a target not measured.
 *
 *  Only that one aarch64 part was measured.  With a 64 KB L1 data cache eight
 *  512-point columns fill it, and with 32 KB they pass it from 257 points, so
 *  there 8 may not be the fastest width up to 512 points.  The width changes
 *  speed and never a byte; the sweep above is how to retune it. */
#if defined(__aarch64__) || defined(_M_ARM64)
#define DP_FFT_MANY_GATHER64_BYTES (64 * 1024)
#else
#define DP_FFT_MANY_GATHER64_BYTES SIZE_MAX
#endif

/** Pairs of CF64 sequences of length @p n dp_fft_execute_many_cf64()
 *  gathers side by side: 1, 2 or 4.  Contiguous ones (strides @p is and
 *  @p os both 1) share no cache line, so they go a pair at a time.
 *  @p limit is DP_FFT_MANY_GATHER64_BYTES, an argument so that a test
 *  reaches both sides of it on every target.  It applies to the shipped
 *  DP_FFT_MANY_GATHER only: a test or a bench that sets @p many_gather
 *  gets the width it set. */
static inline size_t
dp__fft_many_pairs_cf64 (size_t n, ptrdiff_t is, ptrdiff_t os,
                         size_t many_gather, size_t limit)
{
  size_t columns = many_gather / 2;
  if (is == 1 && os == 1)
    return 1;
  if (many_gather == DP_FFT_MANY_GATHER
      && columns > limit / (n * sizeof (double _Complex)))
    columns /= 2;
  return columns >= 8 ? 4 : columns >= 4 ? 2 : 1;
}

/** CF32 sequences a batch may hold and still run one at a time, when
 *  they are the packed columns of a grid (in_dist 1, in_stride equal to
 *  the count): each is a batch of one, copied in, transformed and copied
 *  out as a caller's loop would, with no gather of several and no float
 *  lanes.
 *
 *  The criterion, on every x86-64 CPU it was measured on: one at a time
 *  is never SLOWER than the batch on a `bench_fft_core` `many_cols[Nx3]`
 *  row, N from 16 to 4096, and FASTER from N = 64 (`make bench-ab`,
 *  K-pass, confirmed); at 4 columns it is not.
 *  `make bench-fft-alone-sweep` prints the ratio for every count, length
 *  and row stride.  "Packed" is the bound because of its rows: at a row
 *  stride of 8 elements one at a time already lost at 1024 and 4096
 *  points, and at 16 from 256 points.  aarch64 is 0: one at a time was
 *  never faster there, at any count, length or stride.  A target not
 *  measured is 0.  CF64 always gathers: one at a time gained it under
 *  10%, and not at every length (docs/design/fft-many.md). */
#if defined(__x86_64__) || defined(_M_X64)
#define DP_FFT_MANY_ALONE 3
#else
#define DP_FFT_MANY_ALONE 0
#endif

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

#endif /* DP_FFT_PRIVATE_H */

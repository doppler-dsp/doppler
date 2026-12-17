/**
 * @file fft_private.h
 * @brief dp_fft_execute_many_cf32()/_cf64()'s gather width, shared with
 *        the correlator's column stages.
 *
 * Not part of the public API.  The FFT's batched path, the correlator,
 * and their tests and benches include it (docs/design/fft-many.md).
 */
#ifndef DP_FFT_PRIVATE_H
#define DP_FFT_PRIVATE_H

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

#endif /* DP_FFT_PRIVATE_H */

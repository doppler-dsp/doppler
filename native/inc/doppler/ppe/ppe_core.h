/**
 * @file ppe_core.h
 * @brief Feedforward polynomial-phase estimator (frequency + chirp rate).
 *
 * Estimates the normalized frequency @c f (cycles/sample) and chirp rate @c r
 * (cycles/sample^2) of a complex sequence by a **coherent 2-D matched-filter
 * search**. For each chirp-rate hypothesis @c r_i in `[-max_rate, +max_rate]` the
 * sequence is dechirped (multiplied by @c exp(-j*pi*r_i*m^2)) and FFT-ed; the
 * resulting (chirp-rate x frequency) surface peaks at the true (r, f), refined
 * sub-bin in both axes by parabolic interpolation. Being fully coherent it is
 * the matched-filter-optimal estimator (holds at low SNR), and it collapses to
 * a single FFT — pure Doppler — when @c max_rate = 0. One knob therefore spans
 * near-static Doppler through severe LEO chirp.
 *
 * The caller strips modulation first: data-aided (multiply by conj of the known
 * symbols) keeps full SNR; non-data-aided raises an M-PSK stream to the M-th
 * power (BPSK: square) — which doubles @c f and @c r, so the caller halves them.
 *
 * Stateless by-value analyzer (the measure-suite pattern). Composes fft_core +
 * the spectral_core window / find_peaks free functions.
 *
 * @code
 * float _Complex y[512];
 * for (size_t m = 0; m < 512; m++)
 *   y[m] = cexpf (2.0f * 3.14159265f * 0.1f * (float)m * I);
 * dp_ppe_state_t *p = dp_ppe_create (512, 0.0); // Doppler only (single FFT)
 * ppe_result_t    e = dp_ppe_estimate (p, y, 512);
 * dp_ppe_destroy (p);
 * if (fabs (e.freq_norm - 0.1) > 1e-4) // cycles a sample
 *   return 1;
 * @endcode
 */
#ifndef DP_PPE_CORE_H
#define DP_PPE_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/fft/fft_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/dp_complex.h"
#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Polynomial-phase estimate (one search).
   */
  typedef struct
  {
    double freq_norm; /**< frequency, cycles/sample, in [-0.5, 0.5).        */
    double rate_norm; /**< chirp rate, cycles/sample^2.                     */
    double snr_db;    /**< winning-row peak-to-mean (rough confidence).     */
  } ppe_result_t;

  /**
   * @brief PolynomialPhaseEstimator state (FFT plan + rate grid + scratch).
   *
   * Allocate with dp_ppe_create().
   */
  typedef struct
  {
    size_t max_len;  /**< max input length (sizes the plan/scratch).        */
    size_t nfft;     /**< zero-padded transform length: 4 * next_pow_two
                          (max_len). The 4x is deliberate -- a finer
                          frequency grid before the parabolic peak
                          refinement, which matters because the input
                          is often short (preamble partials, symbol
                          streams). It also sizes `buf`, `spec` and
                          `mag`, so the footprint is 4x what a bare
                          next-pow2 would suggest.                    */
    double max_rate; /**< chirp-rate search half-span (cycles/sample^2).    */
    size_t n_rate;   /**< number of chirp-rate hypotheses (1 if max_rate=0).*/
    double drate;    /**< chirp-rate grid step.                             */
    dp_fft_state_t   *fft;    /**< forward plan, size nfft.                    */
    float _Complex *buf;    /**< windowed, dechirped, zero-padded input, nfft.*/
    float _Complex *spec;   /**< FFT output, nfft.                           */
    float         *mag;    /**< dB magnitude scratch, nfft.                 */
    float         *win;    /**< window scratch, max_len.                    */
    double        *rowpk;  /**< per-rate winning peak dB, n_rate.           */
    double        *rowfrq; /**< per-rate winning frequency, n_rate.         */
  } dp_ppe_state_t;

  /**
   * @brief The grid an estimator of this size searches, without building it.
   *
   * dp_ppe_create() sizes itself with this, so the two cannot differ. One
   * dp_ppe_estimate() call runs `n_rate` transforms of `nfft` points, so
   * `n_rate * nfft` is its cost, and a designer can weigh it before any
   * memory is asked for.
   *
   * @param max_len   Maximum input sequence length (>= 4).
   * @param max_rate  Chirp-rate search half-span (cycles/sample^2), >= 0.
   * @param nfft      Receives the transform length, 4 * next_pow_two(max_len).
   * @param n_rate    Receives the chirp-rate hypotheses: 1 at max_rate 0, else
   *                  an odd count from 3 to 8193.
   * @return DP_OK; DP_ERR_INVALID, with neither output written, for an
   *         argument dp_ppe_create() refuses.
   * @code
   * size_t nfft, n_rate;
   * if (dp_ppe_grid (512, 5e-5, &nfft, &n_rate) != DP_OK)
   *   return 1;
   * // nfft is 2048 and n_rate 53: 108,544 points an estimate
   * @endcode
   */
  int dp_ppe_grid (size_t max_len, double max_rate, size_t *nfft,
                   size_t *n_rate);

  /**
   * @brief Create a polynomial-phase estimator.
   * @param max_len   Maximum input sequence length (>= 4).
   * @param max_rate  Chirp-rate search half-span (cycles/sample^2); 0 searches
   *                  frequency only (a single FFT — near-static Doppler).
   * @return Heap state, or NULL on bad args / allocation failure.
   */
  dp_ppe_state_t *dp_ppe_create (size_t max_len, double max_rate);

  /** @brief Destroy an estimator.  @param state May be NULL. */
  void dp_ppe_destroy (dp_ppe_state_t *state);

  /**
   * @brief Do nothing — the estimator keeps no running state between calls.
   *
   * A feedforward analyzer computes each estimate purely from the segment it is
   * handed, so there is nothing to clear. The method exists only to satisfy the
   * common object protocol; calling it is always safe and has no effect.
   *
   * @param state  Estimator handle (unused).
   * @code
   * >>> from doppler.estimation import PolynomialPhaseEstimator
   * >>> p = PolynomialPhaseEstimator(max_len=512, max_rate=0.0)
   * >>> p.reset()   # no-op: an estimate depends only on the next
   * >>> #           segment
   *
   * @endcode
   */
  void dp_ppe_reset (dp_ppe_state_t *state);

  /**
   * @brief Estimate the normalized frequency and chirp rate of a complex
   *        segment via the coherent (chirp-rate x frequency) surface.
   *
   * Runs the full 2-D matched-filter search in one shot: for each chirp-rate
   * hypothesis the segment is dechirped and FFT-ed, and the peak of the
   * resulting surface — refined sub-bin by parabolic interpolation on both
   * axes — gives the estimate. With @c max_rate = 0 the rate axis collapses to
   * a single FFT (pure Doppler) and the returned rate is forced to exactly 0.
   *
   * Feed a segment whose modulation has already been stripped (data-aided by
   * the known symbols, or non-data-aided by the M-th-power trick — remembering
   * that raising to the M-th power scales both returned values by M). The
   * result carries @c freq_norm (cycles/sample), @c rate_norm
   * (cycles/sample^2), and @c snr_db (a rough peak-to-mean confidence).
   *
   * @param state  Estimator handle; must be non-NULL.
   * @param x      Complex segment (modulation already stripped by the caller).
   * @param n_in   Segment length, in `[4, max_len]`.
   * @return The estimate; all fields are zeroed if @p n_in is out of range.
   * @code
   * >>> import numpy as np
   * >>> from doppler.estimation import PolynomialPhaseEstimator
   * >>> m = np.arange(512)
   * >>> f, r = 0.05, 1e-5               # true Doppler + chirp rate
   * >>> x = np.exp(2j*np.pi*(f*m + 0.5*r*m*m)).astype(np.complex64)
   * >>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)
   * >>> e = p.estimate(x)                        # one-shot coherent search
   * >>> round(e.freq_norm, 4), round(e.rate_norm, 7)
   * (0.0501, 1e-05)
   *
   * @endcode
   */
  ppe_result_t dp_ppe_estimate (dp_ppe_state_t *state, const float _Complex *x,
                             size_t n_in);

#ifdef __cplusplus
}
#endif

#endif /* PPE_CORE_H */

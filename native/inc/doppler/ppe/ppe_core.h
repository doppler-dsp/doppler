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
 * dp_ppe_result_t    e = dp_ppe_estimate (p, y, 512);
 * dp_ppe_destroy (p);
 * if (fabs (e.freq_norm - 0.1) > 1e-4) // cycles a sample
 *   return 1;
 * @endcode
 */
#ifndef DP_PPE_CORE_H
#define DP_PPE_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_parallel.h"
#include "doppler/jm_perf.h"
#include "doppler/fft/fft_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/dp_complex.h"
#include "doppler/detection/detection_core.h" /* jm:depends_on detection */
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
    double snr_db;    /**< winning-row peak-to-mean (rough confidence).
                           Compare it with the estimator's noise
                           threshold to tell a tone from noise.          */
  } dp_ppe_result_t;

  /**
   * @brief What one estimate can be expected to do, before it is made.
   *
   * Every field is NaN when the question was refused.
   */
  typedef struct
  {
    double p_wrong;       /**< the most often noise reads higher somewhere
                               else, so that the frequency returned is
                               wrong: a probability, at most 1.            */
    double p_miss;        /**< the most often the right peak's `snr_db` is
                               under the threshold, a probability; for 16
                               samples or more.                            */
    double freq_sd;       /**< standard deviation of `freq_norm` when the
                               peak is right, cycles/sample, for a steady
                               tone and no rate search. Too small with
                               either: see dp_ppe_performance().           */
    double threshold_db;  /**< the `snr_db` noise alone passes with the
                               probability asked for.                      */
    double chirp_loss_db; /**< what a chirp the search does not cover takes
                               off the peak, dB; 0 with a rate search.     */
    double rho;           /**< the whole segment's SNR, linear: its length
                               times one sample's, less the chirp loss.    */
  } dp_ppe_performance_t;

  /** One worker's scratch for the screen; internal. */
  typedef struct
  {
    dp_fft_state_t *fft;  /**< plan of scr_nfft points.                     */
    float _Complex *rows; /**< a batch of dechirped segments.               */
    float _Complex *spec; /**< their transforms.                            */
    uint64_t points;      /**< transform points it made in this search.     */
  } dp_ppe_share_t;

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
    double        *rowpk;  /**< per-rate winning peak dB, n_rate; NaN for a
                                rate the screen left out.                   */
    double        *rowfrq; /**< per-rate winning frequency, n_rate.         */
    /* The screen: every rate at a shorter transform, to find the few worth a
       full row. Unused, and NULL, where there are too few rates for it. */
    size_t          scr_nfft; /**< its transform length, >= 2 max_len; 0
                                   where there is no screen.                */
    float _Complex *scr_step; /**< the phase from one rate to the next.     */
    double         *scr_pk;   /**< each rate's screened peak, dB, n_rate.   */
    dp_ppe_share_t *shares;   /**< `threads` of them.                       */
    int             threads;  /**< workers the screen is split across, the
                                   caller included; >= 1.                   */
    dp_pool_t      *pool;     /**< the helpers, from the first search that
                                   needs them; NULL when serial.            */
    uint64_t        points;   /**< transform points made since the last
                                   estimate began, added where each transform
                                   runs; internal, for the tests.           */
  } dp_ppe_state_t;

  /**
   * @brief The grid an estimator of this size searches, without building it.
   *
   * dp_ppe_create() sizes itself with this, so the two cannot differ. What an
   * estimate over the grid costs is dp_ppe_cost().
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
   * @brief The most one estimate costs, in transform points, without building
   *        the estimator.
   *
   * The points of every transform dp_ppe_estimate() makes, summed, so that a
   * designer can weigh a search before any memory is asked for. With eight
   * rates or fewer that is `n_rate * nfft`. A longer search transforms every
   * rate at a little over `2 * max_len` points and the likely ones again at
   * `nfft`. How many that is depends on the signal. This counts all of them,
   * so no input takes more. A strong pulse of one sample takes exactly this,
   * as `validate_ppe_screen` shows; a tone or noise takes far less.
   *
   * It never falls as either argument grows.
   *
   * @param max_len   Maximum input sequence length (>= 4).
   * @param max_rate  Chirp-rate search half-span (cycles/sample^2), >= 0.
   * @return The points; NaN for an argument dp_ppe_create() refuses.
   * @code
   * if (dp_ppe_cost (512, 0.0) != 2048.0)     // one transform
   *   return 1;
   * // 53 rates at 1,024 points, and at most each again at 2,048
   * if (dp_ppe_cost (512, 5e-5) != 53.0 * (1024.0 + 2048.0))
   *   return 1;
   * @endcode
   */
  double dp_ppe_cost (size_t max_len, double max_rate);

  /**
   * @brief How many independent noise cells the search is worth, at a level.
   *
   * The estimator takes the maximum of a smooth surface: its Kaiser window
   * correlates neighbouring frequencies, and the zero padding and the
   * parabola read between the bins. So the maximum of noise is higher than
   * that of @p n separate bins. The chance it passes @p t times a bin's mean
   * is `1 - exp(-cells exp(-t))`, with
   *
   *     cells = 2 sqrt(pi t) s + 4 pi (2 t - 1) s q max_rate
   *
   * the surface's expected upcrossings of @p t over `exp(-t)` (Rice's rate
   * along frequency, and its two-dimensional form over the chirp rates).
   * `s` and `q` are the standard deviations of the sample index and of half
   * its square, weighted by the squared window; `s` is 0.133 n. Nothing is
   * fitted. At the level of a @p pfa of 1e-3 it is 1.7 to 2 times @p n with
   * no rate search.
   *
   * @param n         Samples in the segment, >= 4.
   * @param max_rate  The estimator's chirp-rate half-span, >= 0.
   * @param t         The level, in means of a noise bin's power, >= 1.
   * @return The count; NaN for an argument out of range.
   * @code
   * const double c = dp_ppe_noise_cells (3268, 0.0, 15.62);
   * if (fabs (c / 3268.0 - 1.86) > 0.01) // not one cell a sample
   *   return 1;
   * @endcode
   */
  double dp_ppe_noise_cells (size_t n, double max_rate, double t);

  /**
   * @brief The @c snr_db that noise alone passes with probability @p pfa,
   *        without building an estimator.
   *
   * dp_ppe_noise_threshold_db() for a designer: what it promises, and where
   * it was measured, is written there.
   *
   * @param n         Samples in the segment, >= 4.
   * @param max_rate  The estimator's chirp-rate half-span, >= 0.
   * @param pfa       The probability, in (0, 1), and low enough for the
   *                  count to hold: a threshold under 1.5 bin means is
   *                  refused, as 0.5 is at 4 samples and 0.9 at 16.
   * @param t         Receives the same threshold in means of a noise bin's
   *                  power, for a detection probability; may be NULL.
   * @return The threshold in dB; NaN, with @p t not written, for an argument
   *         out of range.
   * @code
   * double t;
   * const double db = dp_ppe_noise_design (3268, 0.0, 1e-3, &t);
   * if (fabs (db - 14.44) > 0.01 || fabs (t - 15.62) > 0.01)
   *   return 1;
   * @endcode
   */
  double dp_ppe_noise_design (size_t n, double max_rate, double pfa,
                              double *t);

  /**
   * @brief How often an estimate over @p n samples is right, and how close,
   *        without building an estimator.
   *
   * dp_ppe_performance() for a designer, who chooses a length before there is
   * an estimator to ask: what the numbers mean is written there. This one
   * takes the SNR as a power ratio, and @p n_short.
   *
   * @param n         Samples in the segment, >= 4.
   * @param snr       One sample's signal power over its noise power, a ratio
   *                  and not dB, > 0.
   * @param rate      The tone's own chirp rate, cycles/sample^2. With a rate
   *                  search it must lie inside @p max_rate.
   * @param max_rate  The estimator's chirp-rate half-span, >= 0.
   * @param pfa       The false-alarm probability the threshold is set for, as
   *                  dp_ppe_noise_design() takes it.
   * @param n_short   Samples that may be missing when the estimate is made:
   *                  `p_miss` is for a segment that much shorter, held to the
   *                  threshold of the full one. 0 for none; at least 4
   *                  samples must be left.
   * @return The expectation; every field NaN for an argument out of range.
   * @code
   * // 1,024 samples at -15 dB, no chirp, noise passing once in 1,000
   * // missed at most 12.9 % of the time, wrong at most 1.7 %
   * const dp_ppe_performance_t e
   *     = dp_ppe_performance_design (1024, 0.0316, 0.0, 0.0, 1e-3, 0);
   * if (fabs (e.p_miss - 0.129) > 0.001
   *     || fabs (e.p_wrong - 0.0171) > 0.0002)
   *   return 1;
   * @endcode
   */
  dp_ppe_performance_t
  dp_ppe_performance_design (size_t n, double snr, double rate,
                             double max_rate, double pfa, size_t n_short);

  /**
   * @brief Is an estimate over @p n samples right, and past its threshold,
   *        with probability @p p_right or more?
   *
   * The same answer as `p_wrong + p_miss <= 1 - p_right` from
   * dp_ppe_performance_design(), for a search over lengths: past 4,096
   * samples it builds the full window only when the answer is close.
   *
   * @param n         As dp_ppe_performance_design() takes it, and so are the
   *                  next five.
   * @param snr       One sample's SNR, a ratio.
   * @param rate      The tone's own chirp rate, cycles/sample^2.
   * @param max_rate  The estimator's chirp-rate half-span.
   * @param pfa       The false-alarm probability of the threshold.
   * @param n_short   Samples that may be missing.
   * @param p_right   The probability asked for, in (0, 1).
   * @return 1 if it is; 0 if not, or for an argument out of range.
   * @code
   * // the shortest power of two that is right 99 times in 100 at -15 dB
   * size_t n = 4;
   * while (!dp_ppe_meets (n, 0.0316, 0.0, 0.0, 1e-3, 0, 0.99))
   *   n *= 2;
   * if (n != 2048)
   *   return 1;
   * @endcode
   */
  int dp_ppe_meets (size_t n, double snr, double rate, double max_rate,
                    double pfa, size_t n_short, double p_right);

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
   * A search of more than eight rates is made in two passes. Every rate is
   * first transformed at a little over twice the segment's length. They are
   * transformed again at `nfft` from the highest first peak down, until one is
   * more than 0.25 dB under the highest second peak so far, and so are the
   * neighbours of the best. The estimate is read from the second pass alone.
   * It can differ from that of a search of every rate at `nfft` only where the
   * best rate read more than 0.25 dB low in the first pass. The 0.25 dB is
   * measured: a bound would be 3 dB, and on noise would transform nearly every
   * rate again. `validate_ppe_screen` makes both searches. On noise, with and
   * without a tone over the whole segment, none of 6,000 estimates differed at
   * the sizes AsyncDsssReceiver's hand-over searches, and one of 1,500,000 at
   * 512 samples. With a tone there for only a half to a twelfth of the segment
   * it was none of 2,000 and three of 500,000.
   * One that does differ has a peak lower than the best by less than what the
   * best read low by, less 0.25 dB. The first pass can be split across
   * threads: dp_ppe_set_threads(). On a segment much shorter than @c max_len
   * the rates are nearly level and most are transformed twice, so it gains
   * nothing: build the estimator for the length it is given.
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
  dp_ppe_result_t dp_ppe_estimate (dp_ppe_state_t       *state,
                                   const float _Complex *x, size_t n_in);

  /**
   * @brief Set how many threads share the search over the chirp rates.
   *
   * One until this is called. The estimate is the same to the bit at any
   * count. The threads start at the first estimate after this and wait
   * between calls; dp_ppe_destroy() ends them. A search of eight rates or
   * fewer has nothing to share and always runs on the caller.
   *
   * @param state  Must be non-NULL, and in no call on another thread.
   * @param n      Threads, the caller included; 1 for none of its own, 0 or
   *               less for one a usable processor.
   * @return DP_OK. dp_ppe_get_threads() has the count in use.
   * @code
   * >>> from doppler.estimation import PolynomialPhaseEstimator
   * >>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)
   * >>> p.threads
   * 1
   * >>> p.set_threads(2)
   * >>> p.threads
   * 2
   *
   * @endcode
   */
  int dp_ppe_set_threads (dp_ppe_state_t *state, int n);

  /** @brief Threads the search over the chirp rates is split across, the
   *         caller included: what dp_ppe_set_threads() asked for, at most
   *         one for every eight rates.
   *  @param state  Must be non-NULL.
   *  @return The count, >= 1. */
  int dp_ppe_get_threads (const dp_ppe_state_t *state);

  /** @brief Points dp_ppe_spectrum() writes: `nfft`.
   *  @param state  Must be non-NULL.
   *  @return `nfft`. */
  size_t dp_ppe_spectrum_max_out (dp_ppe_state_t *state);

  /**
   * @brief The spectrum an estimate reads its peak from, to look at or draw.
   *
   * One row of dp_ppe_estimate()'s search: the segment with the chirp
   * @p rate_norm taken out, in the same window and the same transform. In dB
   * over the row's own mean, so at the estimate's `rate_norm` the peak
   * stands `snr_db` high, to within the interpolation between two points,
   * and the noise threshold draws straight onto it.
   *
   * @param state      Must be non-NULL.
   * @param x          The segment, as given to dp_ppe_estimate().
   * @param x_len      Its length, 4 to `max_len`.
   * @param rate_norm  Chirp rate to take out, cycles/sample^2.
   * @param out        `nfft` points: point `k` is at `k / nfft - 0.5`
   *                   cycles/sample.
   * @param max_out    Room in @p out; at least `nfft`.
   * @return `nfft`, or 0 with nothing written for a length out of range, a
   *         rate that is not finite, or too little room.
   * @code
   * >>> import numpy as np
   * >>> from doppler.estimation import PolynomialPhaseEstimator
   * >>> x = np.exp(2j * np.pi * 0.125 * np.arange(512)).astype(np.complex64)
   * >>> p = PolynomialPhaseEstimator(max_len=512)
   * >>> db = p.spectrum(x)
   * >>> k = int(np.argmax(db))
   * >>> k / p.nfft - 0.5                                   # cycles a sample
   * 0.125
   * >>> bool(abs(db[k] - p.estimate(x).snr_db) < 0.1)
   * True
   *
   * @endcode
   */
  size_t dp_ppe_spectrum (dp_ppe_state_t *state, const float _Complex *x,
                          size_t x_len, double rate_norm, float *out,
                          size_t max_out);

  /**
   * @brief The @c snr_db that noise alone passes with probability @p pfa.
   *
   * Compare an estimate's @c snr_db with this to ask whether there was a
   * tone at all: on noise it is passed with probability about @p pfa. It
   * grows with the length and with the chirp-rate span, because both give
   * noise more places to peak, so ask for it at the length you estimate
   * over.
   *
   * How close it is was measured at a @p pfa of 1e-3 with no rate search
   * (docs/design/ppe.md, section 6). On Gaussian noise, at 3,352 and 4,692
   * samples, the rate is within 10% of @p pfa. On squared Gaussian noise,
   * what a BPSK caller's squaring leaves, it is under @p pfa there. A short
   * segment passes more often than @p pfa on Gaussian noise, at 512 samples
   * already: @c snr_db is taken against the mean of the segment's own
   * spectrum, and a short one's mean varies. With a rate search the
   * threshold counts the rates too, and its accuracy is not certified.
   *
   * @param state  Estimator handle; must be non-NULL.
   * @param n      Samples in the segment, in `[4, max_len]`.
   * @param pfa    The probability, in (0, 1), and as low as
   *               dp_ppe_noise_design() asks.
   * @return The threshold in dB, or NaN for an argument out of range.
   * @code
   * >>> import numpy as np
   * >>> from doppler.estimation import PolynomialPhaseEstimator
   * >>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)
   * >>> thr = p.noise_threshold_db(4096, 1e-3)
   * >>> round(thr, 2)
   * 14.51
   * >>> rng = np.random.default_rng(1)
   * >>> w = rng.standard_normal((4096, 2)) @ np.array([1, 1j])
   * >>> bool(p.estimate(w.astype(np.complex64)).snr_db > thr)   # noise
   * False
   * >>> tone = np.exp(2j * np.pi * 0.1 * np.arange(4096))
   * >>> x = (w + 0.2 * tone).astype(np.complex64)               # -17 dB
   * >>> bool(p.estimate(x).snr_db > thr)
   * True
   *
   * @endcode
   */
  double dp_ppe_noise_threshold_db (const dp_ppe_state_t *state, size_t n,
                                    double pfa);

  /**
   * @brief How often an estimate over @p n samples is right, and how close:
   *        the question to ask when choosing a length.
   *
   * For a tone in Gaussian noise. An estimate fails in two ways. Noise can
   * read higher at some other frequency, and then the frequency returned is
   * wrong (`p_wrong`). Or the right peak can sit under the threshold that
   * keeps noise out, and a caller who checks it refuses a good estimate
   * (`p_miss`). Both are bounds: a checked estimate is lost with a
   * probability of at most their sum, and `p_wrong` is well above the real
   * rate where it is large. `p_miss` is one from 16 samples up: under that a
   * peak can be missed a little more often than it says. When the peak is
   * right, `freq_sd` is how far off it is, for a steady tone and no rate
   * search.
   *
   * With a chirp or a rate search `freq_sd` is too small. By how much, as
   * test_ppe_core.c measures it at -11 dB a sample:
   *
   * - A chirp nobody searches: 1.5 times at 1 dB of `chirp_loss_db` and 4.6
   *   times at 3 dB. The frequency found is the one mid-segment, so the
   *   drift from there to either end comes on top.
   * - A rate search, 512 samples: `freq_norm` is the first sample's
   *   frequency, and the error of the rate is in it: 4.6 times. Mid-segment,
   *   `freq_norm + rate_norm * (n - 1) / 2`, it is 1.3 times.
   *
   * A tone whose frequency changes loses part of its peak when the estimator
   * does not search chirp rates. `chirp_loss_db` is that loss, and the other
   * numbers include it. With a search it is 0, and the rates searched are
   * counted as more places for noise to peak.
   *
   * @param state      Estimator handle; must be non-NULL. Its `max_rate` is
   *                   the search the answer is for.
   * @param n          Samples in the segment, in `[4, max_len]`.
   * @param snr_db     One sample's signal power over its noise power, dB:
   *                   the input's, not the `snr_db` an estimate returns.
   * @param rate_norm  The tone's own chirp rate, cycles/sample^2; 0 for a
   *                   steady tone. With a rate search it must lie inside
   *                   `max_rate`.
   * @param pfa        The false-alarm probability the threshold is set for,
   *                   as dp_ppe_noise_threshold_db() takes it.
   * @return The expectation; every field NaN for an argument out of range.
   * @code
   * >>> from doppler.estimation import PolynomialPhaseEstimator
   * >>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)
   * >>> for n in (1024, 1280, 1536):       # how long, at -15 dB?
   * ...     e = p.performance(n, -15.0, 0.0, 1e-3)
   * ...     print(n, round(e.p_wrong + e.p_miss, 3))
   * 1024 0.146
   * 1280 0.034
   * 1536 0.006
   *
   * @endcode
   */
  dp_ppe_performance_t dp_ppe_performance (const dp_ppe_state_t *state,
                                           size_t n, double snr_db,
                                           double rate_norm, double pfa);

#ifdef __cplusplus
}
#endif

#endif /* PPE_CORE_H */

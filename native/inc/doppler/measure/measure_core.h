/**
 * @file measure_core.h
 * @brief Measure module — shared result structs and module-level helpers.
 *
 * The `doppler.measure` objects (ToneMeasure, …) each own a window + FFT and
 * analyse a time-domain capture, returning one of these plain-C result bags by
 * value.  Every spectral metric integrates a component's power over its
 * window MAIN LOBE (IEEE Std 1241) rather than reading a single peak bin, so the
 * reading is independent of where the tone falls between FFT bins.
 */
#ifndef DP_MEASURE_CORE_H
#define DP_MEASURE_CORE_H

#include "doppler/clib_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── auto-window design policy ──────────────────────────────────────────────
 * The measurement objects pick their Kaiser window automatically: the user
 * states a target dynamic range (directly, or implied by the ADC bit depth)
 * and the analyser chooses the *minimum* Kaiser beta whose sidelobes sit below
 * that range — so window leakage never caps SFDR/SNR — while keeping the main
 * lobe (hence resolution bandwidth) as narrow as the data allows. */

/** @brief Zero-pad factor every measurement object hands its PSD core:
 *  nfft = next_pow_two(n * MEASURE_PAD), so a capture of n samples is
 *  transformed at no less than twice its own length. */
#define MEASURE_PAD 2u

/** @brief Sidelobe headroom (dB) below the ideal converter SNR.
 *
 * A B-bit ADC's spur/noise floor sits at -(6.02*B+1.76) dBc, so
 * measure_dr_from_bits() targets sidelobes this much deeper to be sure
 * window leakage stays under the floor being measured. */
#define MEASURE_DR_MARGIN_DB 12.0

/** @brief Dynamic-range target (dB) when neither `bits` nor an explicit
 *  override is given (general DUT): deep enough for ~19-bit measurements.
 *  The fallback of measure_resolve_dr(). */
#define MEASURE_DR_DEFAULT_DB 120.0

/** @brief Extra main-lobe widths excluded past the first null when searching
 *  for spurs (or, in IMDMeasure, for the second tone), so a component's
 *  near-in sidelobes are never mistaken for a spur. */
#define MEASURE_SPUR_SIDELOBES 1.0

/**
 * @brief Default dynamic-range target (dB) implied by an ADC bit depth.
 *
 * Ideal quantisation SNR is 6.02*bits + 1.76 dB; add MEASURE_DR_MARGIN_DB of
 * headroom so the window's first sidelobe sits below the converter's own floor.
 *
 * @param bits  ADC depth in bits (> 0).
 * @return Dynamic-range / sidelobe-attenuation target in dB.
 */
static inline double
measure_dr_from_bits (size_t bits)
{
  return 6.02 * (double)bits + 1.76 + MEASURE_DR_MARGIN_DB;
}

/**
 * @brief Resolve the dynamic-range target from the override/bits/default chain.
 *
 * @param dynamic_range_db  Explicit target (dB); used when > 0.
 * @param bits              ADC depth; used (via measure_dr_from_bits) when the
 *                          override is unset and bits > 0.
 * @return Dynamic-range / sidelobe-attenuation target in dB.
 */
static inline double
measure_resolve_dr (double dynamic_range_db, size_t bits)
{
  if (dynamic_range_db > 0.0)
    return dynamic_range_db;
  if (bits > 0)
    return measure_dr_from_bits (bits);
  return MEASURE_DR_DEFAULT_DB;
}

/**
 * @brief Single-tone dynamic-measurement bag.
 *
 * All ratios (SNR/SINAD/THD/THD+N) are dimensionless dB and independent of the
 * dBFS reference; the absolute `*_dbfs` levels reference a full-scale tone to
 * 0 dBFS (real captures: a peak-`full_scale` sine; complex: a `full_scale`
 * exponential).  Accuracy fields describe the analysis grid that produced them.
 */
typedef struct {
    double snr;               ///< SNR = 10log10(P_fund / P_noise) (dB).
    double sinad;             ///< SINAD = 10log10(fund/(noise+harm)) (dB).
    double thd;               ///< THD = 10log10(P_harm / P_fund) (dBc).
    double thd_pct;           ///< THD = 100 sqrt(P_harm / P_fund) (%).
    double thd_n;             ///< THD+N = 10log10((noise+harm)/fund) = -SINAD.
    double sfdr_dbc;          ///< SFDR: fundamental - worst spur (dBc).
    double sfdr_dbfs;         ///< SFDR: full scale - worst spur (dBFS).
    double enob;              ///< ENOB = (SINAD - 1.76)/6.02.
    double enob_fs;           ///< Full-scale-corrected ENOB.
    double noise_floor_dbfs;  ///< Mean per-bin noise power (dBFS).
    double fund_freq;         ///< Fundamental frequency (Hz).
    double fund_dbfs;         ///< Fundamental level (dBFS).
    double worst_spur_freq;   ///< Worst spur frequency (Hz).
    double worst_spur_dbc;    ///< Worst spur level vs the fundamental (dBc).
    int    worst_spur_is_harm;///< 1 if the worst spur is a harmonic, else 0.
    double rbw_hz;            ///< Resolution bandwidth = enbw*fs/n (Hz).
    double enbw_hz;           ///< Equivalent noise bandwidth (Hz) (= rbw_hz).
    double bin_hz;            ///< FFT bin spacing = fs/nfft (Hz).
    size_t lobe_bins;         ///< Window main-lobe half-width L (bins).
    size_t n_noise_bins;      ///< Number of bins counted as noise.
    double proc_gain_db;      ///< FFT processing gain = 10log10(nfft/2) (dB).
    double amp_uncert_db;     ///< Amplitude-read uncertainty bound (dB).
    double floor_uncert_db;   ///< Noise-floor standard error (dB).
} tone_meas_t;

/**
 * @brief Time-domain capture statistics (AC-coupled crest/PAPR).
 */
typedef struct {
    double rms;          ///< Root-mean-square amplitude (DC included).
    double peak;         ///< Peak deviation, max|x - DC|.
    double crest_db;     ///< Crest factor, 20log10(peak_ac / rms_ac) (dB).
    double papr_db;      ///< Peak-to-average power ratio (= crest) (dB).
    double dc_offset;    ///< DC offset, mean(x).
    double fs_util_pct;  ///< Full-scale use, 100*max|x|/full_scale (%).
} time_stats_t;

/**
 * @brief Two-tone intermodulation result (IMD2/IMD3/TOI).
 */
typedef struct {
    double f1;            ///< Lower tone frequency (Hz).
    double f2;            ///< Upper tone frequency (Hz).
    double p1_dbfs;       ///< Lower tone level (dBFS).
    double p2_dbfs;       ///< Upper tone level (dBFS).
    double imd2_dbc;      ///< 2nd-order product (f2-f1) vs mean tone (dBc).
    double imd3_dbc;      ///< Worst 3rd-order product vs mean tone (dBc).
    double imd2_freq;     ///< 2nd-order product frequency (Hz).
    double imd3_lo_freq;  ///< 3rd-order (2f1-f2) product frequency (Hz).
    double imd3_hi_freq;  ///< 3rd-order (2f2-f1) product frequency (Hz).
    double toi_dbfs;      ///< Third-order intercept (dBFS).
    double soi_dbfs;      ///< Second-order intercept (dBFS).
    double rbw_hz;        ///< Resolution bandwidth (Hz).
} imd_meas_t;

/**
 * @brief Noise Power Ratio (notched-noise loading) result.
 */
typedef struct {
    double npr_db;            ///< NPR = 10log10(in-band PSD / notch PSD) (dB).
    double inband_psd_dbfs;   ///< Mean in-band noise power per bin (dBFS).
    double notch_psd_dbfs;    ///< Mean power folded into the notch (dBFS).
    size_t n_inband_bins;     ///< Bins averaged in the active band.
    size_t n_notch_bins;      ///< Bins averaged inside the notch.
    double rbw_hz;            ///< Resolution bandwidth (Hz).
} npr_meas_t;

/* ── capture-planning helpers ──────────────────────────────────────────────
 * Pure functions that answer "how much data, and at what frequency?" for an
 * IEEE-1241 single-tone test.  See docs/design/measurement-suite.md. */

/**
 * @brief Samples needed to reach a target resolution bandwidth.
 *
 * Plans a capture for the same auto-Kaiser window the measurement objects use:
 * the dynamic-range target (from @p dynamic_range_db, else @p bits) selects the
 * Kaiser beta, whose ENBW (read from a PSD kernel at a reference length, so
 * it is the analysers' own periodic window, #2053) sets the bins-per-RBW.
 * RBW = ENBW * fs / n, so n = ceil(ENBW * fs / target_rbw).
 *
 * @param fs                Sample rate (Hz, > 0).
 * @param target_rbw        Desired resolution bandwidth (Hz).  When <= 0 it
 *                          defaults to span/1000, where span = fs/2 for real
 *                          captures and fs for complex (@p complex_input).
 * @param bits              ADC depth: sets the dynamic-range target when no
 *                          explicit override is given.
 * @param dynamic_range_db  Explicit dynamic-range target (dB); used when > 0.
 * @param complex_input     Non-zero if the capture is complex (span = fs).
 * @return Required capture length, or 0 on bad args.
 */
size_t dp_measure_min_samples(double fs, double target_rbw, size_t bits,
                           double dynamic_range_db, int complex_input);

/**
 * @brief Recommended zero-padded transform length:
 *        next_pow_two(n * max(pad, 1)).
 *
 * The same rule the measurement objects apply (with pad = ::MEASURE_PAD),
 * exposed so a caller can plan an FFT size before building an analyser.
 *
 * @param n    Capture length (samples).
 * @param pad  Zero-pad factor; 0 is treated as 1.
 * @return The smallest power of two >= n * pad (1 when n is 0).
 */
size_t dp_measure_rec_nfft(size_t n, size_t pad);

/**
 * @brief FFT processing gain in dB: 10*log10(nfft / 2).
 *
 * How far a single bin's noise sits below the total noise power for an
 * nfft-point transform of a real capture.  A transform shorter than two
 * bins has no gain to report (nfft = 1 would read -3 dB and nfft = 0
 * -inf), so it is refused with NaN, which no caller can mistake for a
 * gain.
 *
 * @param nfft  Transform length (bins), at least 2.
 * @return Processing gain (dB), or NaN when @p nfft < 2.
 */
double dp_measure_proc_gain(size_t nfft);

/**
 * @brief Nearest leakage-free coherent test frequency.
 *
 * Snaps `f_target` to `J * fs / N` where J is the nearest integer cycle count
 * that is coprime with N — an integer number of cycles in the capture (no
 * leakage) with J coprime to N (so quantisation-noise correlation is minimised).
 *
 * J starts at round(f_target * N / fs), is clamped to `[1, N-1]`, then moved
 * by the smallest distance that makes it coprime with N; on a tie the higher
 * J wins.
 *
 * @param fs        Sample rate (Hz, > 0).
 * @param f_target  Desired test frequency (Hz).
 * @param N         Capture length (samples, >= 2).
 * @return The coherent frequency J * fs / N (Hz), or 0 if N < 2 or
 *         fs <= 0.
 */
double dp_coherent_freq(double fs, double f_target, size_t N);

/* ── the delivered noise bandwidth of a tracking loop ─────────────────────── */

/** @brief Decades of bin index a result's shares are reported over (bins
 *  1-9, 10-99, ..., 10^5 and up). */
#define DP_LOOP_BN_DECADES 6

/** @brief dp_loop_bn_t::status. */
enum
{
  DP_LOOP_BN_OK = 0,    /**< a number, with its interval                    */
  DP_LOOP_BN_ARGS = 1,  /**< a NULL, an odd or short L, an unexcited bin    */
  DP_LOOP_BN_SHORT = 2, /**< n < transient + L: not one segment             */
  DP_LOOP_BN_FEW = 3    /**< fewer than 3 records: no jackknife             */
};

/**
 * @brief What dp_loop_bn() reads: one-sided Bn T, its 95% interval, and the
 *        quantities a reader needs to judge it.
 *
 * `bn` is in cycles per symbol (per sample of the arrays), the convention of
 * a loop's own `bn` (dp_loop_filter_init(), dp_ratesync_create()): the
 * one-sided integral of |H(f)|^2 over frequencies 0 to 1/2. `lo`/`hi` are the 95%
 * interval, a leave-one-record-out jackknife of the estimator, t on
 * `records - 1` degrees of freedom, centred on `bn`. `h_low`/`phase_low` are
 * the mean H at bins 1-3 (magnitude and phase, radians). `decade_share` is
 * the share of `bn` from each decade of bin index. `neg_bins` counts bins
 * whose bias-corrected |H|^2 came out negative: they are summed as they
 * are, never clipped to 0 (clipping biases `bn` up). `r1` is the lag-1
 * correlation of the per-segment estimates, a diagnostic only.
 */
typedef struct
{
  double bn;                                /**< one-sided Bn T, cycles/symbol */
  double lo;                                /**< 95% interval, low             */
  double hi;                                /**< 95% interval, high            */
  double se;                                /**< jackknife standard error      */
  double dof;                               /**< records - 1                   */
  size_t records;                           /**< S, the records                */
  size_t segments;                          /**< M, the segments per record    */
  size_t neg_bins;                          /**< negative |H|^2 bins           */
  double h_low[3];                          /**< |H| at bins 1-3               */
  double phase_low[3];                      /**< arg H at bins 1-3, radians    */
  double decade_share[DP_LOOP_BN_DECADES];  /**< share of bn per decade        */
  double r1;                                /**< lag-1 correlation (diag.)     */
  int    status;                            /**< DP_LOOP_BN_*                  */
} dp_loop_bn_t;

/**
 * @brief The delivered noise bandwidth Bn T of ANY tracking loop that can be
 *        driven and read.
 *
 * The loop is driven by a timing modulation `x` (symbols) that is periodic
 * in `L`, one period per segment, with energy at EVERY bin 1 .. L/2 (see
 * dp_loop_multisine()), and its tracked timing `y` is read, `records`
 * independent records of `n` samples each (`y[s * n + i]`; independent
 * data and noise seeds). The first `transient` samples of each record are
 * discarded (use 10 / bn); the rest is `M = (n - transient) / L` segments.
 * The closed-loop transfer function is H = Y / X, and with H(0) = 1 (a
 * type-2 loop; known, never estimated)
 *
 *     Bn T = (1/L) [ 1/2 + sum_{k=1}^{L/2-1} |H_k|^2 + 1/2 |H_{L/2}|^2 ]
 *
 * (the trapezoid on bins 0 .. L/2, bin L/2 at half weight: spectrally
 * accurate for the smooth periodic |H|^2 of a discrete loop, where the
 * rectangle rule misses by |H(0)|^2 / (2 L)). Per record the complex
 * H_s,k = Y_s,k / X_k is averaged over its segments; across records
 *
 *     |H_k|^2 = | mean_s H_s,k |^2 - var_s (H_s,k) / S
 *
 * is unbiased because the records are independent. The knowledge the
 * caller keeps: the loop must be linear at the drive's amplitude (measure at
 * A and 2A and compare), and `L` at least 10 / bn.
 *
 * Reads nothing of the loop: a RateSync loop, a symbol synchronizer, a DLL
 * or a simulated filter all go through the same arrays.
 *
 * @param x          Drive, `n` samples, periodic in `L`.
 * @param y          Readings, `records * n` samples.
 * @param records    S, at least 3 (10 or more for a useful interval).
 * @param n          Samples per record.
 * @param L          Segment length, even, at least 8.
 * @param transient  Samples discarded at the start of each record.
 * @return The result by value; `status` says whether `bn` is a number.
 */
dp_loop_bn_t dp_loop_bn(const double *x, const double *y, size_t records,
                        size_t n, size_t L, size_t transient);

/* ── the delivered noise bandwidth from a twin pair of loops ──────────────── */

/**
 * @brief What dp_loop_bn_twin() reads: one-sided Bn T from the timing
 *        difference of a noisy loop and a noiseless twin, its 95% interval,
 *        and the quantities a reader needs to judge it.
 *
 * `bn` is in cycles per symbol, one-sided, as dp_loop_bn_t::bn. `lo`/`hi`
 * are the 95% interval (a leave-one-record-out jackknife, t on `records - 1`
 * degrees of freedom, centred on `bn`): the STATISTICAL part only. `s_d`,
 * `s_w` are TWO-sided densities at f = 0 per symbol (the long-run variance,
 * the sum of the autocovariances), by batch means. `plateau` is 1 when the
 * batch-means estimate has stopped moving: |S(batch) - S(batch/2)| is at most
 * 2% of S(batch/2); 0 means `bn` is NOT RESOLVED at this record length (use
 * longer records or a longer batch). `k_pair` is the loop's small-signal gain
 * sqrt(s_w / s_d), NAN when no open-pair readings were given.
 */
typedef struct
{
  double bn;                 /**< one-sided Bn T, cycles/symbol              */
  double lo;                 /**< 95% statistical interval, low              */
  double hi;                 /**< 95% statistical interval, high             */
  double se;                 /**< jackknife standard error                   */
  double var_d;              /**< mean per-record variance of d              */
  double s_d;                /**< two-sided S_d(0), per symbol, at `batch`   */
  double s_d_half;           /**< the same at batch / 2 (plateau check)      */
  double s_w;                /**< two-sided S_w(0) of the open pair (or NAN) */
  double s_w_half;           /**< the same at w_batch / 2 (or NAN)           */
  double k_pair;             /**< sqrt (s_w / s_d), or NAN                   */
  double k_pair_lo;          /**< k_pair's 95% interval, low (records unit)  */
  double k_pair_hi;          /**< k_pair's 95% interval, high                */
  size_t batch;              /**< batch length used for d                    */
  size_t w_batch;            /**< batch length used for w (0 when no w)      */
  size_t batches;            /**< batches in all records                     */
  size_t records;            /**< records of d                               */
  int    plateau;            /**< 1: s_d plateau reached; 0: NOT RESOLVED    */
  int    plateau_w;          /**< the same for s_w (1 when no w)             */
  int    status;             /**< DP_LOOP_BN_*                               */
} dp_loop_bn_twin_t;

/** @brief The measured systematic of dp_loop_bn_twin(): the largest
 *  |S_d - truth| / truth at the headline batch over the known-answer cases
 *  (`validate_loop_enbw --kat`, white and MA(1) input, delay 0 and 1). Add it
 *  to the statistical interval in quadrature; it is NOT in `lo`/`hi`. */
#define DP_LOOP_BN_TWIN_SYSTEMATIC 0.016

/** @brief The estimator's own bias at a batch of 80 / bn symbols: S_d reads
 *  +0.6% high (+1.2% at 40 / bn), so `bn` reads that much LOW. Measured from
 *  the exact batch-means expectation (`validate_loop_enbw --kat`); not
 *  corrected. */
#define DP_LOOP_BN_TWIN_BIAS_80 0.006

/**
 * @brief The delivered noise bandwidth Bn T of any timing loop that locks, from
 *        a noisy loop and a noiseless twin run on the SAME data and start.
 *
 * Run two identical loops, seeded identically (true timing and true rate,
 * acquisition off), on the same data; one sees the noise, one does not. The
 * pattern jitter is common to both and cancels in the difference
 * `d = tau_noisy - tau_clean`. `records` independent records of `n` samples
 * (symbols) each are read, `d[s * n + i]`; the caller has discarded the
 * start-up transient (10 / bn). A linear loop has H(0) = 1, so the density of
 * d at f = 0 is S_d(0) = S_w / K^2 (S_w the detector noise, K the loop's gain)
 * and its total variance is var(d) = (S_w / K^2) 2 Bn T, hence
 *
 *     Bn T = var(d) / (2 S_d(0)),
 *
 * with NO K in it: a property of d's spectrum alone, the noise-bandwidth
 * definition. S_d(0) is the TWO-sided density at f = 0 per symbol, the long-run
 * variance sum_k gamma(k), estimated by batch means: per record, b times the
 * sample variance of the means of its n / b batches (the record's batch-mean
 * average removed, divisor batches - 1); var(d) is about the record mean,
 * divisor n - 1. With the one-sided density the 1/2 would drop out. The
 * interval is a leave-one-record-out jackknife of the ratio
 * mean(var) / (2 mean(S)), t on `records - 1`.
 *
 * `batch` is the batch length, `batch == 0` meaning n / 10 (ten batches a
 * record: give n = 400 / bn symbols, so a batch is 40 / bn). It must be long
 * against the loop's time constant 1 / bn: `plateau` says whether the
 * estimate stopped moving between `batch / 2` and `batch`. When `w` is given
 * (open-pair readings: the detector output of the noisy minus the noiseless
 * loop, both OPEN, `w_records` records of `w_n` samples), S_w(0) is estimated
 * the same way (`w_batch`, 0: w_n / 200; the detector noise is short-memory,
 * use short batches) and `k_pair = sqrt (s_w / s_d)` is returned.
 *
 * MEASURED PROPERTIES (run `validate_loop_enbw --kat`): on a known loop (the
 * real loop filter, no detector, K = 0.8, white and MA(1) input, delay 0 and
 * 1; 200 records of 3.2e6 symbols, batch 80 / bn) the estimate recovers the
 * exact Bn T within DP_LOOP_BN_TWIN_SYSTEMATIC (1.6%), after the statistical
 * interval; the estimator's own bias at that batch is DP_LOOP_BN_TWIN_BIAS_80
 * LOW. Both are properties of the method, in addition to `lo`/`hi`. Two
 * more: the twin assumes the noisy loop stays near the noiseless one (check
 * `max |d|` against the detector's linear range) and, for K_pair, that the
 * detector noise has a flat spectrum over the loop's band.
 *
 * @code
 * #include <doppler/awgn/awgn_core.h>
 * #include <doppler/loop_filter/loop_filter_core.h>
 * #include <doppler/measure/measure_core.h>
 * #include <stdio.h>
 *
 * // A known loop: the library's filter, detector gain 0.8, driven by white
 * // detector noise (the timing difference of a noisy loop and its twin is
 * // this loop's response to the noise alone). 20 records of 40,000 symbols.
 * int
 * main (void)
 * {
 *   enum { R = 20, N = 40000 };
 *   static double         d[R * N];
 *   static float _Complex g[N];
 *   dp_loop_filter_state_t lf = { 0 };
 *   dp_loop_filter_init (&lf, 0.02, 0.707, 1.0);
 *   for (int r = 0; r < R; r++)
 *     {
 *       dp_awgn_state_t *a = dp_awgn_create (100 + r, 1.0f);
 *       dp_awgn_generate (a, N, g, N);
 *       double phi = 0.0;
 *       lf.integ   = 0.0;
 *       for (int i = 0; i < N; i++)
 *         {
 *           phi += dp_loop_filter_step (&lf, (double)crealf (g[i]) - 0.8 * phi);
 *           d[(size_t)r * N + i] = phi;
 *         }
 *       dp_awgn_destroy (a);
 *     }
 *   // batch 0: n / 10 = 4000 symbols = 80 / bn
 *   dp_loop_bn_twin_t t = dp_loop_bn_twin (d, R, N, 0, NULL, 0, 0, 0);
 *   printf ("Bn T = %.5f [%.5f, %.5f], exact %.5f\n", t.bn, t.lo, t.hi,
 *           dp_loop_filter_delivered_bandwidth (0.02, 0.707, 0.8, 0.0));
 *   return t.status == DP_LOOP_BN_OK && t.bn > 0.0 ? 0 : 1;
 * }
 * @endcode
 *
 * @param d          Timing differences, `records * n` samples.
 * @param records    At least 3 (about 100 or more for a few percent).
 * @param n          Samples per record, at least 2 batches.
 * @param batch      Batch length for d (0: n / 10).
 * @param w          Open-pair detector differences, or NULL.
 * @param w_records  Records of w (at least 3) when w is given.
 * @param w_n        Samples per record of w.
 * @param w_batch    Batch length for w (0: w_n / 200).
 * @return The result by value; `status` says whether `bn` is a number.
 */
dp_loop_bn_twin_t dp_loop_bn_twin(const double *d, size_t records, size_t n,
                                  size_t batch, const double *w,
                                  size_t w_records, size_t w_n,
                                  size_t w_batch);

/**
 * @brief Fill `x` (n samples) with the L-periodic multisine of amplitude
 *        `amp[k - 1]` at bin k = 1 .. L/2 and Schroeder phases.
 *
 * Phases phi_k = -2 pi sum_{j<k} (k - j) p_j, p_j = A_j^2 / sum A^2: a low
 * crest factor. The Nyquist bin's phase is forced to 0 (a real cosine there
 * is only cos(pi n)), its amplitude used as is. Writes nothing for a NULL,
 * an odd or short `L`, or an all-zero `amp`.
 *
 * @param x    Output, `n` samples.
 * @param n    Samples to write (the period tiled).
 * @param L    Period, even, at least 8.
 * @param amp  Tone amplitudes, `L / 2` of them (bin k = 1 .. L/2).
 */
void dp_loop_multisine(double *x, size_t n, size_t L, const double *amp);

/**
 * @brief The Schroeder phases dp_loop_multisine() uses, so a caller can
 *        evaluate the same drive at other times (a continuous-time stimulus).
 *
 * `phi[0 .. L/2]` (bin 0 is zero), radians: bin k's cosine is
 * `amp[k - 1] cos(2 pi k t / L + phi[k])`. The one home of the rule.
 * Schroeder's low crest factor holds for the waveform whose tone powers are
 * the weights the phases are built from: `power[k - 1]` when given (NULL:
 * `amp[k - 1]^2`, the drive itself). A caller whose constraint is on the
 * DERIVATIVE of the drive (a timing modulation applied as a clock-rate
 * profile) passes the derivative's powers `(2 pi f_k amp[k - 1])^2`.
 *
 * @param phi    Output, `L / 2 + 1` phases (bin 0 is zero).
 * @param L      Period, even, at least 8.
 * @param amp    Tone amplitudes, `L / 2` of them.
 * @param power  Tone powers for the phase weights, `L / 2`, or NULL.
 * @return DP_LOOP_BN_OK, or DP_LOOP_BN_ARGS for a NULL, an odd or short `L`,
 *         or an all-zero `amp`.
 */
int dp_loop_multisine_phases(double *phi, size_t L, const double *amp,
                             const double *power);

#ifdef __cplusplus
}
#endif

#endif /* MEASURE_CORE_H */

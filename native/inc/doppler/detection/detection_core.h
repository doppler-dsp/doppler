/**
 * @file detection_core.h
 * @brief Detection-theory utilities for the amplitude-ratio test statistic.
 *
 * The doppler detector forms the test statistic:
 *
 *   test_stat = peak_mag / noise_est
 *
 * With M-point coherent integration (dwell = M) and per-sample amplitude
 * SNR `snr` (signal amplitude / noise amplitude, linear):
 *
 *   Under H0 (noise only):   test_stat ~ Rayleigh(1)
 *   Under H1 (signal+noise): test_stat ~ Rice(a, 1),
 *                            a = sqrt(2*M) * snr
 *
 * False-alarm probability (threshold-only, M-independent):
 *
 *   Pfa = exp(-eta^2/2)  =>  eta = sqrt(-2 ln Pfa)     (exact)
 *
 * Detection probability:
 *
 *   Pd = Q_1(a, eta)    (Marcum Q function, order 1)
 *
 * All functions are stateless and thread-safe.
 */
#ifndef DP_DETECTION_CORE_H
#define DP_DETECTION_CORE_H

#include <stddef.h>
#include <stdint.h>
#include "doppler/clib_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Marcum Q function Q_M(a, b) for integer M >= 1.
 *
 * Probability that a Rice(a, sigma=1) random variable exceeds b.
 * For M=1: Q_1(a, b) = P(Rice(a,1) > b).  General integer M relates
 * to the noncentral chi-squared CDF with 2M degrees of freedom.
 *
 * Computed via the Poisson-weighted chi-squared series (exact for M=1):
 *
 *   Q_M(a, b) = sum_{k=0}^inf  w_k * Q_{M+k}(0, b)
 *
 * where:
 *   w_k       = exp(-u) * u^k/k!                    (u = a^2/2)
 *   Q_n(0,b)  = exp(-v) * sum_{j=0}^{n-1} v^j/j!   (v = b^2/2)
 *
 * Each iteration advances both the Poisson weight and the chi-sum in O(1)
 * using the recurrences w_{k+1} = w_k * u/(k+1) and
 * Q_{n+1}(0,b) = Q_n(0,b) + exp(-v)*v^n/n!.
 *
 * The window is CENTRED on the Poisson mode k ~ u = a^2/2 and its half-width
 * scales as 12*sqrt(u+1) + 60 terms, so the term count grows with `a` rather
 * than being the fixed ~60 this comment used to claim: about 60 terms at
 * a = 0, but ~187 at a = 15. That scaling is the whole point -- a Poisson(u)
 * distribution's mass sits at k ~ u with spread ~sqrt(u), so a fixed window
 * anchored at k = 0 misses it entirely once `a` is large, which is a real
 * bug this code already carries a comment about (see marcum_q.c).
 * Total cost: O(sqrt(u) + M).
 *
 * Special cases:
 *   - a = 0:   Q_M(0, b) = exp(-b^2/2) * sum_{j=0}^{M-1} (b^2/2)^j/j!
 *   - b <= 0:  Q_M(a, b) = 1.0
 *
 * @param m  Integration order; must be >= 1.
 * @param a  Non-centrality parameter (signal strength).  a = 0 for H0.
 * @param b  Threshold (same units as test_stat).
 * @return   Q_M(a, b) in &#91;0, 1&#93;.
 *
 * @code
 * >>> from doppler.detection import marcum_q
 * >>> round(marcum_q(m=1, a=0.0, b=1.0), 5)  # P(Rayleigh>1) = exp(-.5)
 * 0.60653
 * >>> round(marcum_q(m=1, a=0.0, b=2.0), 5)   # exp(-2)
 * 0.13534
 * >>> round(marcum_q(m=2, a=0.0, b=2.0), 5)   # 3*exp(-2)
 * 0.40601
 * >>> round(marcum_q(m=1, a=2.0, b=1.0), 5)   # signal present (a=2)
 * 0.91811
 *
 * @endcode
 */
double dp_marcum_q(int m, double a, double b);

/**
 * @brief Threshold eta for a given false-alarm probability.
 *
 * Exact closed-form inversion of Pfa = exp(-eta^2/2):
 *
 *   eta = sqrt(-2 * ln(pfa))
 *
 * The threshold is independent of dwell and SNR; it depends only on the
 * desired Pfa.
 *
 * @param pfa  Desired false-alarm probability, in (0, 1).
 * @return     Threshold eta > 0; NaN for @p pfa outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_threshold
 * >>> round(det_threshold(pfa=1e-6), 4)
 * 5.2565
 *
 * @endcode
 */
double dp_det_threshold(double pfa);

/**
 * @brief Detection probability for given per-sample amplitude SNR and dwell.
 *
 * Computes Pd = Q_1(a, eta) where a = sqrt(2 * dwell) * snr.
 *
 * At snr = 0, det_pd returns Pfa (the false-alarm rate, as expected for a
 * noise-only input).  As snr or dwell increase, Pd approaches 1.
 *
 * @param snr        Per-sample amplitude SNR (signal / noise amplitude,
 *                   linear).  snr = 0 gives Pd = Pfa.
 * @param dwell      Coherent integration depth; must be >= 1.
 * @param threshold  Test-stat threshold eta, e.g. from dp_det_threshold().
 * @return           Detection probability in &#91;0, 1&#93;.
 *
 * @code
 * >>> from doppler.detection import det_pd, det_threshold
 * >>> thr = det_threshold(pfa=1e-6)
 * >>> round(det_pd(snr=1.613, dwell=8, threshold=thr), 2)  # Pd 0.9
 * 0.9
 * >>> round(det_pd(snr=0.0, dwell=8, threshold=thr), 6)    # Pd = Pfa
 * 1e-06
 *
 * @endcode
 */
double dp_det_pd(double snr, int dwell, double threshold);

/**
 * @brief Minimum dwell such that Pd >= pd_min for the given SNR and Pfa.
 *
 * Iterates dwell = 1, 2, ..., max_dwell, computing dp_det_pd() at each step.
 * Returns the first dwell that satisfies the Pd requirement, or -1 if none
 * is found within max_dwell iterations.
 *
 * @param snr        Per-sample amplitude SNR (linear).
 * @param pd_min     Required detection probability, in (0, 1), e.g. 0.9.
 * @param pfa        False-alarm probability, in (0, 1); used to derive eta.
 * @param max_dwell  Search upper bound; prevents infinite loops for low SNR.
 * @return           Minimum dwell >= 1, or -1 if not achievable or if
 *                   either probability is outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_dwell
 * >>> det_dwell(snr=0.5, pd_min=0.9, pfa=1e-6, max_dwell=256)
 * 84
 *
 * @endcode
 */
int dp_det_dwell(double snr, double pd_min, double pfa, int max_dwell);

/**
 * @brief Minimum per-sample amplitude SNR achieving Pd >= pd_min.
 *
 * Binary search over SNR in &#91;0, hi&#93; where hi is doubled from 1.0 until
 * det_pd(hi, dwell, threshold) >= pd_min.  64 bisection iterations yield
 * ~1e-19 relative precision on the final interval.
 *
 * @param dwell   Coherent integration depth; must be >= 1.
 * @param pd_min  Required detection probability, in (0, 1).
 * @param pfa     False-alarm probability, in (0, 1); used to derive eta.
 * @return        Minimum amplitude SNR >= 0; NaN if either probability is
 *                outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_snr, det_pd, det_threshold
 * >>> snr = det_snr(dwell=8, pd_min=0.9, pfa=1e-6)
 * >>> round(snr, 3)
 * 1.613
 * >>> pd = det_pd(snr=snr, dwell=8, threshold=det_threshold(pfa=1e-6))
 * >>> abs(pd - 0.9) < 1e-9   # det_snr inverts det_pd, to tolerance
 * True
 *
 * @endcode
 */
double dp_det_snr(int dwell, double pd_min, double pfa);

/* ── Non-coherent integration ────────────────────────────────────────────── */
/*                                                                            */
/* Non-coherent integration sums the squared magnitude of n_noncoh coherent  */
/* "looks", each itself an n_coh-sample coherent integration.  The normalized */
/* statistic R = sqrt(sum |z_k|^2 / noise) has, under H0, P(R > b) =          */
/* marcum_q(n_noncoh, 0, b) (order-M central Marcum-Q), and under H1          */
/* P(R > b) = marcum_q(n_noncoh, sqrt(2*n_coh*n_noncoh)*snr, b).  All three    */
/* helpers reduce to their coherent (order-1) counterparts at n_noncoh = 1.   */

/**
 * @brief CFAR threshold eta_nc for a non-coherent detector of n_noncoh looks.
 *
 * Solves marcum_q(n_noncoh, 0, eta_nc) = pfa (the order-M central tail,
 * monotone decreasing in eta_nc) by bisection.  For n_noncoh = 1 this is the
 * exact closed form sqrt(-2 ln pfa) (== det_threshold).
 *
 * @param pfa       Per-test false-alarm probability in (0, 1).
 * @param n_noncoh  Number of non-coherent looks; must be >= 1.
 * @return          Threshold eta_nc on the normalized statistic R; NaN for
 *                  @p pfa outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_threshold_noncoherent
 * >>> from doppler.detection import det_threshold
 * >>> round(det_threshold_noncoherent(pfa=1e-3, n_noncoh=4), 3)
 * 5.111
 * >>> det_threshold_noncoherent(pfa=1e-6, n_noncoh=1) == det_threshold(
 * ...     pfa=1e-6)
 * True
 *
 * @endcode
 */
double dp_det_threshold_noncoherent(double pfa, int n_noncoh);

/* ── Gaussian test statistic ─────────────────────────────────────────────── */
/*                                                                            */
/* The helpers above size the amplitude-ratio detector, whose H0 law is       */
/* Rayleigh. A different family of detectors in this tree threshold a         */
/* statistic that is GAUSSIAN under H0 -- a lock metric block-averaged over   */
/* enough looks for the CLT to hold. Those three (symsync's timing lock,      */
/* dll's code lock, the carrier NDA lock) share one sizing chain, and it      */
/* lives here so they cannot drift apart.                                     */
/*                                                                            */
/* Do NOT reach for dp_det_threshold() on a Gaussian statistic. It inverts       */
/* Pfa = exp(-eta^2/2), the envelope law, and returns 4.9409 where            */
/* dp_det_q_inv() returns 4.4172 at the same pfa = 5e-6 -- two plausible small   */
/* numbers near 5, only one of which is a sigma count.                        */

/**
 * @brief Upper-tail quantile of the standard normal: the eta with Q(eta) = p.
 *
 * `Q(eta) = 0.5*erfc(eta/sqrt(2))`, so this is `sqrt(2)*erfcinv(2p)`.
 * Everything below is expressed in it, and a caller thresholding its own
 * zero-mean Gaussian statistic wants `det_q_inv(pfa) * sd_H0`.
 *
 * **Signed, and that matters.** Above the median the quantile is negative,
 * which is exactly why dp_det_dwell_gauss()'s `Q_inv(pfa) - Q_inv(pd)` is a sum
 * of two tails rather than a difference: every caller's `pd` is above 0.5.
 * Clamping it to zero there halves the dwell without failing anything.
 *
 * @param p  Tail probability in (0, 1).
 * @return   Quantile in H0 sigmas -- positive below the median, exactly 0 at
 *           it, negative above. NaN for p outside (0, 1) -- not 0.0, which
 *           is the median's quantile.
 *
 * @code
 * >>> from doppler.detection import det_q_inv, det_threshold
 * >>> round(det_q_inv(p=5e-6), 4)     # the carrier lock metric's 4.42 sigma
 * 4.4172
 * >>> round(det_q_inv(p=0.5), 4)      # the median
 * 0.0
 * >>> round(det_q_inv(p=0.99), 4)     # above it: NEGATIVE, by design
 * -2.3263
 * >>> round(det_threshold(pfa=5e-6), 4)   # the OTHER law -- not this one
 * 4.9409
 *
 * @endcode
 */
double dp_det_q_inv(double p);

/**
 * @brief Looks a Gaussian statistic must average to separate H1 from H0.
 *
 * The classic sizing: with a per-look H0 variance @p var and an H1 mean
 * @p mean (H0 mean zero), block-averaging `n` looks shrinks the H0 spread as
 * `1/n`, and the smallest `n` whose H0 and H1 tails clear both budgets is
 *
 *   `n = var * ((Q_inv(pfa) - Q_inv(pd)) / mean)^2`
 *
 * `Q_inv(pd)` is negative for `pd > 0.5`, so the difference is the total
 * separation both tails must fit inside.
 *
 * @param mean  H1 mean of one look, > 0 (H0 mean is taken as zero).
 * @param var   H0 variance of one look, > 0.
 * @param pd    Required detection probability, in (0, 1).
 * @param pfa   Allowed false-alarm probability, in (0, 1) and below @p pd.
 * @return      Looks needed, rounded up and clamped to >= 1; -1 on invalid
 *              input.
 *
 * @code
 * >>> from doppler.detection import det_dwell_gauss
 * >>> det_dwell_gauss(mean=0.4, var=0.5, pd=0.99, pfa=1e-5)
 * 136
 * >>> det_dwell_gauss(mean=0.8, var=0.5, pd=0.99, pfa=1e-5)   # 2x mean
 * 34
 * >>> det_dwell_gauss(mean=0.0, var=0.5, pd=0.99, pfa=1e-5)   # no signal
 * -1
 *
 * @endcode
 */
int dp_det_dwell_gauss(double mean, double var, double pd, double pfa);

/**
 * @brief Declare threshold for a Gaussian statistic sized by det_dwell_gauss.
 *
 * The crossover point that meets both budgets at once, in the statistic's own
 * units:
 *
 *   `thresh = Q_inv(pfa) * mean / (Q_inv(pfa) - Q_inv(pd))`
 *
 * Independent of the variance and of the look count -- those set how many
 * looks are needed to reach this point, not where it is.
 *
 * @param mean  H1 mean of one look, > 0.
 * @param pd    Required detection probability, in (0, 1).
 * @param pfa   Allowed false-alarm probability, in (0, 1) and below @p pd.
 * @return      Threshold in the statistic's units; NaN on invalid input.
 *
 * @code
 * >>> from doppler.detection import det_threshold_gauss
 * >>> round(det_threshold_gauss(mean=0.4, pd=0.99, pfa=1e-5), 4)
 * 0.2588
 * >>> round(det_threshold_gauss(mean=0.8, pd=0.99, pfa=1e-5), 4)  # scales
 * 0.5176
 *
 * @endcode
 */
double dp_det_threshold_gauss(double mean, double pd, double pfa);

/**
 * @brief EMA coefficient for a target estimator SNR (DC level in noise).
 *
 * Sizes a first-order EMA `y = (1-alpha)*y + alpha*x` that estimates a DC
 * level from noisy i.i.d. measurements x. Per sample the estimator SNR
 * (mean^2 / variance) is `snr_in`; the EMA improves it by its variance
 * reduction `(2-alpha)/alpha`, so the output SNR is
 * `snr_out = snr_in * (2-alpha)/alpha`. Solving for the coefficient:
 *
 *   alpha = 2 * snr_in / (snr_in + snr_out)      (SNRs linear)
 *
 * Returns 1.0 (no averaging) when snr_out_db <= snr_in_db. Typical inputs:
 * a signal-free power reference |n|^2 is exponential (0 dB per sample); a
 * lock signal at known C/N0 has per-look SNR from its coherent integration
 * (minus squaring loss), and this picks the smoothing bandwidth that makes
 * the lock decision variable meet a chosen decision SNR.
 *
 * @param snr_in_db   Per-sample estimator SNR, dB (mean^2 / variance).
 * @param snr_out_db  Desired EMA-output estimator SNR, dB.
 * @return            EMA coefficient alpha in (0, 1].
 *
 * @code
 * >>> from doppler.detection import det_ema_alpha
 * >>> det_ema_alpha(0.0, 0.0)      # no gain requested -> no averaging
 * 1.0
 * >>> round(1 / det_ema_alpha(0.0, 20.0), 1)   # 20 dB gain ~ 50 looks
 * 50.5
 * >>> round(1 / det_ema_alpha(10.0, 30.0), 1)  # same 20 dB gain, shifted
 * 50.5
 *
 * @endcode
 */
double dp_det_ema_alpha(double snr_in_db, double snr_out_db);

/**
 * @brief Verify count: consecutive looks needed to compound to a budget.
 *
 * n consecutive independent looks at per-look probability p compound to
 * ~p^n, so the smallest n with `p_look^n <= p_target` is
 * `ceil(ln p_target / ln p_look)` (clamped to >= 1).
 *
 * That `~` is a BUDGET, and deliberately the conservative side of one: a
 * consecutive-run detector's exact declare rate is `p^n (1-p)/(1-p^n)`
 * (lockdet_core.h), which is lower, so sizing on p^n over-provisions n
 * rather than under. The gap is ~p -- negligible where a detector is
 * really sized, 10% at p = 0.1 -- so pick n here and predict what a
 * caller will observe with dp_det_verify_delay().
 *
 * One function serves
 * both sides of a lock detector (lockdet_core.h): the declare count from
 * (per-look pfa, false-declare budget) and the drop count from (per-look
 * miss rate 1 - pd, false-drop budget). Degenerate inputs resolve
 * naturally: a target already met by one look returns 1; p_look >= 1
 * can never compound below a smaller target and returns INT_MAX.
 *
 * @param p_look    Per-look probability (pfa or 1 - pd), in &#91;0, 1&#93;.
 * @param p_target  Compound probability budget, in (0, 1).
 * @return          Smallest verify count n with p_look^n <= p_target,
 *                  saturating at INT_MAX when n exceeds an int (when
 *                  1 - p_look < -ln(p_target) / INT_MAX); -1 for a
 *                  probability outside its range.
 *
 * @code
 * >>> from doppler.detection import det_verify_count
 * >>> det_verify_count(1e-3, 1e-6)   # two 1e-3 looks reach 1e-6
 * 2
 * >>> det_verify_count(1e-3, 1e-9)
 * 3
 * >>> det_verify_count(0.5, 1e-3)    # drop side: pd = 0.5 per look
 * 10
 * >>> det_verify_count(1e-3, 0.5)    # budget already met -> 1
 * 1
 *
 * @endcode
 */
int dp_det_verify_count(double p_look, double p_target);

/**
 * @brief Expected looks until a run of n consecutive successes completes.
 *
 * The mean waiting time of the consecutive-run process a lockdet verify
 * counter implements: at per-look success probability p, the first run of
 * n straight successes takes on average
 *
 *   `E[T]` = (1 - p^n) / (p^n * (1 - p))     looks,
 *
 * which is the declare latency bought by a verify count of n (multiply by
 * the look period for time). Limits are handled exactly: p = 1 gives n
 * (the run completes immediately), p = 0 gives infinity.
 *
 * @param p_look  Per-look success probability (e.g. pd), in &#91;0, 1&#93;.
 * @param n       Run length (the verify count); clamped to >= 1.
 * @return        Expected number of looks to the first length-n run; NaN
 *                for @p p_look outside &#91;0, 1&#93;.
 *
 * @code
 * >>> from doppler.detection import det_verify_delay
 * >>> det_verify_delay(1.0, 8)             # certain hits: exactly n
 * 8.0
 * >>> round(det_verify_delay(0.5, 2), 6)   # 2 straight coin heads: 6
 * 6.0
 * >>> round(det_verify_delay(0.9, 8), 1)
 * 13.2
 *
 * @endcode
 */
double dp_det_verify_delay(double p_look, int n);

/**
 * @brief Upper quantile of F(n, n) — the exact H0 law for a ratio test
 *        whose noise reference is estimated from as many samples as the
 *        signal sum.
 *
 * A chi-square threshold (det_threshold_noncoherent) prices a statistic
 * normalised by a KNOWN noise power. When the noise power is instead
 * estimated from n same-burst samples (the BurstDespreader lock test:
 * sum Re^2 against sum Im^2), the ratio's tail fattens to F(n, n) and the
 * chi-square gate realizes tens of times the priced pfa (41x at n = 16,
 * pfa = 1e-3). This helper returns the exact gate:
 * P(chi2_n / chi2_n > g) = I_{1/(1+g)}(n/2, n/2) = pfa, solved on the
 * regularized incomplete beta — valid for every n >= 1, odd included.
 * As n grows the estimate hardens and g approaches the known-noise
 * value.  Threshold a BurstDespreader as
 * `lock_stat > sqrt(stat_n * det_threshold_f(pfa, stat_n))`.
 *
 * @param pfa  Tail probability budget, in (0, 1).
 * @param n    Degrees of freedom on each side (>= 1).
 * @return     The F(n, n) upper-pfa quantile; NaN on invalid input.
 *
 * @code
 * >>> from doppler.detection import det_threshold_f
 * >>> round(det_threshold_f(1e-3, 2), 6)  # exact: (1 - pfa)/pfa
 * 999.0
 * >>> round(det_threshold_f(1e-3, 4), 4)
 * 53.4358
 * >>> round(det_threshold_f(1e-3, 64), 4)  # hardens toward known-noise
 * 2.1931
 *
 * @endcode
 */
double dp_det_threshold_f(double pfa, int n);

/**
 * @brief Threshold for a power over a noise floor ESTIMATED from other
 *        cells: the upper-pfa quantile of F(d1, d2).
 *
 * The statistic is a ratio of means: a test power of @p d1 degrees of
 * freedom over a floor averaged from reference cells holding @p d2 in all.
 * A complex cell counts 2, a real one 1. For one complex cell against the
 * mean of N others, `d1 = 2` and `d2 = 2 N`; for K of them summed against
 * a floor of the same N lags, `d1 = 2 K` and `d2 = 2 K N`, with the test sum
 * divided by K. The reference cells must be independent of the test cell
 * and of each other, and hold noise alone.
 *
 * det_threshold_noncoherent() prices the same power over a KNOWN floor.
 * With the floor estimated the tail is heavier, and that gate delivers more
 * false alarms than it is asked for: at 1e-6, one real cell against 26
 * needs a power ratio of 40.3, not 23.9. As @p d2 grows the two agree.
 * `det_threshold_f(pfa, n)` is `det_threshold_f_dof(pfa, n, n)`.
 *
 * @param pfa  Tail probability of ONE test, in (0, 1); for the largest of
 *             many cells pass det_pfa_cell() of the whole search's.
 * @param d1   Degrees of freedom of the test power (>= 1).
 * @param d2   Degrees of freedom of the floor (>= 1).
 * @return     The threshold on the ratio of means; NaN on invalid input.
 *
 * @code
 * >>> from doppler.detection import det_threshold_f_dof
 * >>> round(det_threshold_f_dof(1e-3, 2, 2), 6)  # exact: (1 - pfa)/pfa
 * 999.0
 * >>> round(det_threshold_f_dof(1e-6, 1, 26), 1)
 * 40.3
 * >>> round(det_threshold_f_dof(1e-6, 1, 1000000), 1)  # the floor known
 * 23.9
 *
 * @endcode
 */
double dp_det_threshold_f_dof(double pfa, int d1, int d2);

/**
 * @brief The threshold on a block's ratio of sums `R = sum(I^2 - Q^2) /
 *        sum(I^2 + Q^2)` at a false-alarm rate, exact on noise.
 *
 * On noise alone (I, Q independent zero-mean Gaussians of one variance)
 * `(R + 1)/2` is exactly `Beta(n/2, n/2)`: the block's own total power is
 * the noise reference, so no noise estimate enters. `R > r` is `X/Y > (1 +
 * r)/(1 - r)` with `X = sum(I^2)` and `Y = sum(Q^2)` chi-square on `n`
 * degrees each, so `r = (g - 1)/(g + 1)` with `g = det_threshold_f(pfa,
 * n)`. It is the lock statistic of an NDA BPSK carrier loop (I and Q of a
 * squared-out phase) and of a symbol lock on the same form.
 *
 * @param pfa  The false-alarm rate a block, in (0, 1).
 * @param n    Terms in the block (>= 1).
 * @return     The threshold on R, in (-1, 1): positive for @p pfa under
 *             1/2 (the F point is above 1), 0 at 1/2, negative above it;
 *             NaN on invalid input. A lock wants @p pfa well under 1/2.
 *
 * @code
 * >>> from doppler.detection import det_ratio_threshold
 * >>> round(det_ratio_threshold(1e-3, 31), 3)
 * 0.518
 * >>> round(det_ratio_threshold(1e-3, 34), 3)
 * 0.498
 *
 * @endcode
 */
double dp_det_ratio_threshold(double pfa, int n);

/**
 * @brief The probability that a block's ratio of sums exceeds its
 *        threshold under signal, exact for a Gaussian phase jitter.
 *
 * Each term is `z = A d e^{j theta} + noise`, `|d| = 1`, the noise complex
 * Gaussian; @p gamma is `A^2 / E|noise|^2` and @p phase_var the jitter
 * `E[theta^2]`, Gaussian and independent from term to term. With `r` the
 * threshold det_ratio_threshold() gives for (@p n, @p pfa), `R > r` is `W
 * = sum((1 - r) I^2 - (1 + r) Q^2) > 0`, a sum of independent terms. Its
 * characteristic function is one term's to the power @p n, and the
 * probability is its inversion (Gil-Pelaez): a quadrature over the jitter
 * at +/-8 sigma and Simpson's rule on the frequency axis, in real
 * arithmetic. At @p gamma 0 it is the false-alarm rate, @p pfa.
 *
 * The frequency step is scaled to the integrand's oscillation, `w = |E W|
 * / sd(W)` a unit of the scaled axis (about `sqrt(n gamma / 2)`), at 32
 * points a period and never under 400 panel pairs. The axis ends at 40, or
 * where a bound on what is left is under 1e-16. Two regions:
 * - **w up to about 9.8e3** (at most 10^6 panel pairs; at n 2, gamma up to
 *   about 10^7.95): the quadrature's value, within 5e-9 from n 34 on, at a
 *   jitter up to 0.5 rad^2. A shorter block's integrand has not died away
 *   at 40, and jitter makes it longer. Without jitter the value is off by
 *   up to 1e-10 at n 13, 2e-7 at n 8, 2.3e-5 at n 5, 1e-3 at n 3 and 0.06
 *   at n 1 (worst at a small @p pfa); with it, by up to 2.5e-5 at n 13 and
 *   4.3e-4 at n 8
 *   ([#4341](https://github.com/doppler-dsp/doppler/issues/4341)). Near the
 *   top of this region one call takes about 0.13 s, so
 *   det_ratio_block_len()'s few dozen calls take seconds there, against
 *   microseconds at a lock's design point.
 * - **Past it**: the limit, 1 when `E W > 0` and 0 when it is below, not
 *   exact but bounded. Chebyshev on W puts the other side's probability
 *   under `Var W / (E W)^2 = 1 / w^2`; the cap is set where `w` reaches
 *   about 9.8e3 (32 points a period over the axis's 40 sd at 10^6 panel
 *   pairs), so the bound is 1.04e-8 at the boundary and smaller beyond, and
 *   the two regions meet within it (test_detection_core.c). `E W < 0`,
 *   the 0 side, occurs at any gamma once `exp(-2 phase_var) < r (1 +
 *   1/gamma)` (a term's mean is `A^2 exp(-2 phase_var) - r (A^2 + 2)`).
 *   Returning 0 there is correct by the same Chebyshev bound:
 *   `P(W > 0) <= 1 / w^2`, at most 1.04e-8 in this region. (Over n 2 to
 *   10^7, gamma 10^-3 to 10^12 and phase_var 10^-4 to 30 rad^2 the
 *   largest `w` on that side is 4.4, searched with this function's own
 *   mean and variance: `|E W|` is then at most about `r` times the
 *   terms' spread, and `r` shrinks as `1/sqrt(n)`.)
 *
 * A Gaussian for the ratio (the delta method) is optimistic in the lower
 * tail, where a detection probability near 1 is read: at `gamma` 2.397 and
 * 4.40 deg it gives 0.992 at n = 31, where this gives 0.982, and the
 * measurement 0.982 (test_detection_core.c's ratio section).
 *
 * @param n          Terms in the block (>= 1).
 * @param pfa        The false-alarm rate the threshold is for, in (0, 1).
 * @param gamma      Signal-to-noise ratio a term, linear, >= 0.
 * @param phase_var  Phase jitter, rad^2, >= 0.
 * @return           The detection probability; NaN on invalid input.
 *
 * @code
 * >>> import math
 * >>> from doppler.detection import det_ratio_pd
 * >>> s2 = math.radians(4.40) ** 2
 * >>> round(det_ratio_pd(31, 1e-3, 2.397, s2), 3)
 * 0.982
 * >>> round(det_ratio_pd(34, 1e-3, 2.397, s2), 3)
 * 0.992
 * >>> round(det_ratio_pd(31, 1e-3, 0.0, 0.0), 6)  # noise alone: the pfa
 * 0.001
 *
 * @endcode
 */
double dp_det_ratio_pd(int n, double pfa, double gamma, double phase_var);

/**
 * @brief The least block whose ratio of sums detects with probability
 *        @p pd at its exact threshold for @p pfa.
 *
 * Sizes a block lock on R from the operating point: the smallest `n` with
 * det_ratio_pd(n, pfa, gamma, phase_var) >= @p pd, searched by doubling and
 * then bisection (the probability rises with `n`). Both sides are exact for
 * the model, so the block's decisions have the stated rates, and blocks
 * are disjoint, so verify counts on them count independent decisions. At
 * the 415.1-B-1 floor's window sums (`gamma` 2.397 and 1.884) it is 33 at
 * 2.2 GHz and 43 at 2.8 GHz at 1/200 rad^2 (4.05 deg, the unit form at the
 * async receiver's rule bn), and 34 and 43 at 4.40 and 4.50 deg; the
 * receiver sizes at its loop's delivered bandwidth
 * (dp_async_dsss_receiver_carrier_phase_var(), 5.295 and 5.219e-3 rad^2),
 * 34 and 43.
 *
 * @param gamma      Signal-to-noise ratio a term, linear, > 0.
 * @param phase_var  Phase jitter, rad^2, >= 0.
 * @param pfa        The false-alarm rate a block, in (0, 1).
 * @param pd         The detection probability a block, in (0, 1).
 * @param max_n      The longest block to consider (>= 2).
 * @return           The block length, 2 to @p max_n; 0 for an argument
 *                   out of range, or when no block that long reaches @p pd.
 *
 * @code
 * >>> import math
 * >>> from doppler.detection import det_ratio_block_len
 * >>> det_ratio_block_len(2.397, math.radians(4.40) ** 2, 1e-3, 0.99, 10**7)
 * 34
 * >>> det_ratio_block_len(1.884, math.radians(4.50) ** 2, 1e-3, 0.99, 10**7)
 * 43
 *
 * @endcode
 */
int dp_det_ratio_block_len(double gamma, double phase_var, double pfa,
                           double pd, int max_n);

/**
 * @brief The least block that detects with probability @p pd and whose
 *        threshold is no higher than @p max_threshold.
 *
 * Sizes a lock that a strong signal must be able to hold. The least block
 * that detects, det_ratio_block_len(), is a few terms on a strong signal, and
 * a short block needs a high threshold (the first example: 0.935 for five
 * terms), which a steady phase error keeps a good signal under for ever. The
 * ratio of a signal @p theta radians off is about `cos(2 theta)`, so the
 * threshold you allow says how far off it may sit. A longer block has a lower
 * threshold and detects no worse, so both conditions hold from the returned
 * length up.
 *
 * @param gamma          Signal-to-noise ratio a term, linear, > 0.
 * @param phase_var      Phase jitter, rad^2, >= 0.
 * @param pfa            The false-alarm rate a block, in (0, 1).
 * @param pd             The detection probability a block, in (0, 1).
 * @param max_threshold  The highest threshold allowed, > 0. At 1 or more it
 *                       asks nothing, and this is det_ratio_block_len().
 * @param max_n          The longest block to consider (>= 2).
 * @return               The block length, 2 to @p max_n; 0 for an argument
 *                       out of range, or when no block that long does both.
 *
 * @code
 * >>> from doppler.detection import det_ratio_block_len, det_ratio_lock_len
 * >>> from doppler.detection import det_ratio_threshold
 * >>> n = det_ratio_block_len(100.0, 1e-3, 1e-3, 0.99, 10**7)
 * >>> n, round(det_ratio_threshold(1e-3, n), 3)      # a strong signal
 * (5, 0.935)
 * >>> n = det_ratio_lock_len(100.0, 1e-3, 1e-3, 0.99, 0.5, 10**7)
 * >>> n, round(det_ratio_threshold(1e-3, n), 3)
 * (34, 0.498)
 *
 * @endcode
 */
int dp_det_ratio_lock_len(double gamma, double phase_var, double pfa,
                          double pd, double max_threshold, int max_n);

/**
 * @brief Detection probability for n_noncoh non-coherent looks.
 *
 * Computes Pd = Q_{n_noncoh}(a, threshold) with the non-centrality
 * a = sqrt(2 * n_coh * n_noncoh) * snr.  At n_noncoh = 1 this is exactly
 * det_pd(snr, n_coh, threshold); at snr = 0 it returns the per-test Pfa.
 *
 * @param snr        Per-sample amplitude SNR (signal / noise amplitude).
 * @param n_coh      Coherent integration length in samples (dwell * N).
 * @param n_noncoh   Number of non-coherent looks; must be >= 1.
 * @param threshold  Threshold eta_nc, e.g. from dp_det_threshold_noncoherent().
 * @return           Detection probability in &#91;0, 1&#93;.
 *
 * @code
 * >>> from doppler.detection import det_pd_noncoherent, det_pd
 * >>> from doppler.detection import det_threshold_noncoherent
 * >>> from doppler.detection import det_threshold
 * >>> eta = det_threshold(pfa=1e-6)
 * >>> det_pd_noncoherent(snr=0.5, n_coh=8, n_noncoh=1, threshold=eta) \
 * ...     == det_pd(snr=0.5, dwell=8, threshold=eta)  # -> coherent
 * True
 * >>> eta4 = det_threshold_noncoherent(pfa=1e-3, n_noncoh=4)
 * >>> round(det_pd_noncoherent(
 * ...     snr=0.3, n_coh=16, n_noncoh=4, threshold=eta4), 2)
 * 0.19
 *
 * @endcode
 */
double dp_det_pd_noncoherent(double snr, int n_coh, int n_noncoh,
                          double threshold);

/**
 * @brief Minimum non-coherent looks achieving Pd >= pd_min at fixed n_coh.
 *
 * Iterates n_noncoh = 1, 2, ..., max_n_noncoh, recomputing the threshold
 * (det_threshold_noncoherent, which grows with the look count) at each step.
 * Returns the first look count that meets the Pd requirement, or -1 if none
 * does within max_n_noncoh.  Used by the acquisition engine's (M, N_nc) split.
 *
 * @param snr            Per-sample amplitude SNR (linear).
 * @param n_coh          Coherent integration length in samples (dwell * N).
 * @param pd_min         Required detection probability, in (0, 1), e.g. 0.9.
 * @param pfa            Per-test false-alarm probability, in (0, 1).
 * @param max_n_noncoh   Search upper bound on the look count.
 * @return               Minimum n_noncoh >= 1, or -1 if not achievable or
 *                       if either probability is outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_n_noncoh
 * >>> det_n_noncoh(
 * ...     snr=2.0, n_coh=16, pd_min=0.9, pfa=1e-3, max_n_noncoh=64)
 * 1
 *
 * @endcode
 */
int dp_det_n_noncoh(double snr, int n_coh, double pd_min, double pfa,
                 int max_n_noncoh);

/* ── Power detector ──────────────────────────────────────────────────────── */
/*                                                                            */
/* The power detector uses power_stat = |R[0]|² / mean(|R[τ]|²) instead of  */
/* the envelope ratio.  Under H0 (noise only):                               */
/*                                                                            */
/*   power_stat ~ Exponential(1)   →   P(power_stat > p) = exp(-p)          */
/*                                                                            */
/* The threshold is simply p = -ln(Pfa), and the detection probability is    */
/*                                                                            */
/*   Pd = Q_1(sqrt(2·dwell·snr_power), sqrt(2·p))                           */
/*                                                                            */
/* where snr_power = snr_amplitude^2 (signal power / noise power per sample  */
/* at the correlator output).                                                 */
/*                                                                            */
/* Since sqrt(2·p) = sqrt(-2·ln(Pfa)) = det_threshold(Pfa), the Pd formula  */
/* is identical to the envelope case expressed in power units.  The two      */
/* detectors are equivalent in performance (same Pd at the same SNR in dB); */
/* the power detector offers a simpler threshold formula and an exponential  */
/* null distribution.                                                         */

/**
 * @brief Power threshold p from Pfa for the power detector.
 *
 * Exact closed-form: P(Exponential(1) > p) = exp(-p) = Pfa, so
 *
 *   p = -ln(Pfa)
 *
 * @param pfa  Desired false-alarm probability, in (0, 1).
 * @return     Threshold p > 0; NaN for @p pfa outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_threshold_power
 * >>> round(det_threshold_power(pfa=1e-6), 3)   # -ln(1e-6) = 6*ln(10)
 * 13.816
 *
 * @endcode
 */
double dp_det_threshold_power(double pfa);

/**
 * @brief Detection probability for the power detector.
 *
 * Pd = Q_1(sqrt(2·dwell·snr_power), sqrt(2·power_threshold))
 *
 * @param snr_power       Per-sample power SNR (signal power / noise power at
 *                        the correlator output, linear).  0 gives Pd = Pfa.
 * @param dwell           Coherent integration depth; must be >= 1.
 * @param power_threshold Threshold p, e.g. from dp_det_threshold_power().
 * @return                Detection probability in &#91;0, 1&#93;.
 *
 * @code
 * >>> from doppler.detection import det_pd_power, det_threshold_power
 * >>> thr = det_threshold_power(pfa=1e-6)
 * >>> round(det_pd_power(
 * ...     snr_power=2.6017, dwell=8, power_threshold=thr), 2)
 * 0.9
 *
 * @endcode
 * The result equals dp_det_pd() at the equivalent amplitude SNR: power SNR
 * `s` corresponds to amplitude SNR `sqrt(s)`, and the Q_1 arguments match.
 */
double dp_det_pd_power(double snr_power, int dwell, double power_threshold);

/**
 * @brief Minimum dwell such that Pd >= pd_min for the power detector.
 *
 * @param snr_power  Per-sample power SNR (linear).
 * @param pd_min     Required detection probability, in (0, 1).
 * @param pfa        False-alarm probability, in (0, 1); used to derive p.
 * @param max_dwell  Search upper bound.
 * @return           Minimum dwell >= 1, or -1 if not achievable or if
 *                   either probability is outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import det_dwell_power
 * >>> det_dwell_power(
 * ...     snr_power=0.25, pd_min=0.9, pfa=1e-6, max_dwell=256)
 * 84
 *
 * @endcode
 */
int dp_det_dwell_power (double snr_power, double pd_min, double pfa,
                     int max_dwell);

/**
 * @brief Minimum per-sample power SNR achieving Pd >= pd_min.
 *
 * @param dwell   Coherent integration depth; must be >= 1.
 * @param pd_min  Required detection probability, in (0, 1).
 * @param pfa     False-alarm probability, in (0, 1).
 * @return        Minimum power SNR >= 0; NaN if either probability is
 *                outside (0, 1).
 *
 * @code
 * >>> from doppler.detection import (det_snr_power, det_pd_power,
 * ...                                det_threshold_power)
 * >>> sp = det_snr_power(dwell=8, pd_min=0.9, pfa=1e-6)
 * >>> round(sp, 4)
 * 2.6017
 * >>> pd = det_pd_power(snr_power=sp, dwell=8,
 * ...                   power_threshold=det_threshold_power(pfa=1e-6))
 * >>> abs(pd - 0.9) < 1e-9   # det_snr_power inverts det_pd_power
 * True
 *
 * @endcode
 */
double dp_det_snr_power(int dwell, double pd_min, double pfa);

/* ── Search-level quantities ─────────────────────────────────────────────── */
/* A detector searches many cells, measures its noise from some of them, and */
/* is specified in C/N0. These turn each of those into the per-cell,         */
/* amplitude-SNR terms the functions above take.                             */

/**
 * @brief The per-cell false-alarm probability that gives a search of
 * n_cells independent cells the false-alarm probability pfa (Sidak).
 *
 * The search false-alarms when ANY cell does, so n cells each at pc miss
 * together with probability (1 - pc)^n. Solving 1 - (1 - pc)^n = pfa gives
 * pc = 1 - (1 - pfa)^(1/n), computed through dp_complement_power() because
 * the direct form cancels at the small pfa every search uses.
 *
 * Exact for independent cells, and for Gaussian noise an upper bound on the
 * search's Pfa at ANY correlation between cells (Sidak's inequality): the
 * events |z_i| <= c are symmetric convex sets, whose joint probability under
 * a Gaussian is at least their product. Bonferroni's pfa/n, the first term
 * of the same series, holds for any noise distribution too, at a cost of
 * about pfa/2 relative -- ~1e-4 dB of threshold at pfa = 1e-3. A shared CFAR
 * reference makes the cells' test sets data-dependent, where the inequality
 * is well motivated rather than proven.
 *
 * @param pfa      The search's false-alarm probability, in (0, 1).
 * @param n_cells  Independent cells searched, >= 1 (any real count).
 * @return         The per-cell pfa to set each threshold from; NaN for
 *                 @p pfa outside (0, 1) or @p n_cells below 1.
 *
 * @code
 * >>> from doppler.detection import det_pfa_cell
 * >>> det_pfa_cell(pfa=1e-3, n_cells=1.0)          # one cell: pfa itself
 * 0.001
 * >>> round(det_pfa_cell(pfa=1e-3, n_cells=1000.0) * 1e6, 6)
 * 1.0005
 *
 * @endcode
 */
double dp_det_pfa_cell(double pfa, double n_cells);

/**
 * @brief The per-sample amplitude SNR this module's functions take, from a
 * C/N0 and a sample rate.
 *
 * Power SNR per sample is (C/N0)/fs, and snr is its square root: the
 * convention of dp_det_pd(), dp_det_dwell() and every coherent function here.
 *
 * @param cn0_dbhz  Carrier-to-noise density, dB-Hz.
 * @param fs        Sample rate, Hz.
 * @return          sqrt(10^(cn0_dbhz/10) / fs).
 *
 * @code
 * >>> from doppler.detection import det_cn0_to_snr, det_snr_to_cn0
 * >>> round(det_cn0_to_snr(cn0_dbhz=60.0, fs=1e6), 12)   # 0 dB per sample
 * 1.0
 * >>> round(det_snr_to_cn0(snr=det_cn0_to_snr(45.0, 2e6), fs=2e6), 9)
 * 45.0
 *
 * @endcode
 */
double dp_det_cn0_to_snr(double cn0_dbhz, double fs);

/**
 * @brief The C/N0, dB-Hz, of a per-sample amplitude SNR at a sample rate:
 * the inverse of dp_det_cn0_to_snr().
 *
 * @param snr  Per-sample amplitude SNR (linear, > 0).
 * @param fs   Sample rate, Hz.
 * @return     20 log10(snr) + 10 log10(fs).
 *
 * @code
 * >>> from doppler.detection import det_snr_to_cn0
 * >>> round(det_snr_to_cn0(snr=1.0, fs=1e6), 12)
 * 60.0
 *
 * @endcode
 */
double dp_det_snr_to_cn0(double snr, double fs);

/**
 * @brief Pd of a cell-averaging CFAR test: the gate is dp_det_pd()'s threshold
 * scaled by a noise reference MEASURED as the mean magnitude of k cells,
 * the test cell's own included.
 *
 * dp_det_pd() prices the noise as known. A detector that measures it pays
 * twice: the reference is noisy, and it contains the signal. With T =
 * threshold*sqrt(2/pi) in mean-magnitude units, the test fires when the
 * peak R clears T times the mean of the k cells; moving the peak's own
 * share to the left, R (1 - T/k) > T (k-1)/k S, so the peak faces
 * T (k-1)/(k-T) S, S the mean of the OTHER k-1 cells. S is Gaussian to
 * good approximation -- Rayleigh cells of mean sqrt(pi/2) and variance
 * (4-pi)/2 -- raised by the signal energy @p leak that sits in those cells
 * (sidelobes, and what a straddle slid out of the peak), spread over
 * @p leak_cells of them: a cell holding non-centrality nu^2 has mean
 * magnitude ~ sqrt(pi/2 + nu^2), exact at 0 and for a large one. The
 * expectation over S is 2-point Gauss-Hermite (dp_gauss_hermite()), within
 * 5e-5 of 6 points.
 *
 * k -> infinity is dp_det_pd() at @p threshold exactly, and a reference too
 * small to hold the gate (k <= T + 1) is answered as dp_det_pd().
 *
 * @param snr         Per-sample amplitude SNR of the test cell.
 * @param dwell       Coherent integration length M, as in dp_det_pd().
 * @param threshold   The known-noise threshold eta, as dp_det_threshold().
 * @param k           Reference cells, the test cell included.
 * @param leak        Signal non-centrality energy in the other k-1 cells,
 *                    in the units of dp_det_pd()'s a^2 = 2 M snr^2; <= 0 is
 *                    none.
 * @param leak_cells  Cells that energy is spread over, at most k-1; <= 0
 *                    spreads it over all of them.
 * @return            Detection probability, between 0 and 1.
 *
 * @code
 * >>> from doppler.detection import det_pd, det_pd_cfar, det_threshold
 * >>> eta = det_threshold(pfa=1e-3)
 * >>> round(det_pd(snr=0.3, dwell=64, threshold=eta), 4)   # noise known
 * 0.4285
 * >>> round(det_pd_cfar(0.3, 64, eta, 128.0, 0.0, 0.0), 4)  # 128-cell ref
 * 0.4068
 * >>> round(det_pd_cfar(0.3, 64, eta, 128.0, 40.0, 4.0), 4)  # signal in it
 * 0.3299
 * >>> round(det_pd_cfar(0.3, 64, eta, 1e12, 0.0, 0.0), 4)   # k -> inf
 * 0.4285
 *
 * @endcode
 */
double dp_det_pd_cfar(double snr, int dwell, double threshold, double k,
                   double leak, double leak_cells);


/* ── Two-sample on/mid lock sizer and the hold's transition statistic ──────
 * Any loop that strobes an on-time sample and one transition (mid) sample
 * forms the per-symbol lock statistic 2(|on|²−|mid|²)/(|on|²+|mid|²+ε) and
 * block-averages it. The sizer below takes that statistic's measured H1 mean
 * and H0 long-run variance S(0) = Σₖ γₖ (every lag's autocovariance, the
 * sum that sets the block mean's variance), and returns the block size, threshold and verify counts. It reuses the Gaussian
 * sizing above; it reimplements none of it. The moments are inputs because
 * they are measured per (pulse, β, sps, M, Es/N0, noise model); the table that
 * holds them is a separate, pinned object.
 */

/** @brief Block lock sizing for one operating point (see dp_det_size_onmid()). */
typedef struct
{
  size_t   avgs;      /**< looks (symbols) per block                        */
  double   threshold; /**< block-mean threshold                             */
  uint32_t n_up;      /**< consecutive blocks over threshold to declare     */
  uint32_t n_down;    /**< consecutive blocks under threshold to drop       */
} dp_det_onmid_t;

/** Transition-count model: constant truth (the gap). */
#define DP_DET_TRANS_GAP 0
/** Transition-count model: fair iid data (the data block's hold miss). */
#define DP_DET_TRANS_DATA 1

/**
 * @brief Size a two-sample (on-time and mid) block lock.
 *
 * Sizes the block with dp_det_dwell_gauss(mean, var, pd, pfa), the threshold
 * with dp_det_threshold_gauss(mean, pd, pfa), and the verify counts with
 * dp_det_verify_count(pfa, budget) (up) and dp_det_verify_count(1 - pd,
 * budget) (down). The caller supplies the measured moments of its own
 * statistic; `var` is the H0 long-run variance S(0) = Σₖ γₖ, not the
 * per-symbol variance γ0, because the block mean's variance is the sum of
 * every lag's covariance. For the half-symbol-overlap rectangle only lag 1 is
 * non-zero, so S(0) = γ0 + 2γ1 there; a pulse with more overlap (RRC has
 * γ2 != 0) needs the full sum.
 *
 * @param mean   H1 mean of the per-symbol statistic at the operating point.
 * @param var    H0 long-run variance S(0) = Σₖ γₖ of the block mean's sum
 *               (the per-symbol variance plus twice each lag's covariance).
 *               Deviation: on strongly anti-correlated terms (RRC 0.35) the
 *               sizer understates Pfa at small B: 1.39e-3 at B = 33 against
 *               1e-3. The cause is the finite-block variance and a tail
 *               heavier than Gaussian, and the split is not measured here
 *               (#3571).
 * @param pfa    Per-block false-alarm target, in (0, 1).
 * @param pd     Per-block detection target, in (pfa, 1).
 * @param budget Per-decision false-transition budget, in (0, 1).
 * @return The sizing. A refusal returns avgs == 0, the same as the other
 *         sizers: a refused operating point is never given a plausible
 *         block. Refused for a mean or variance that is not positive, a pfa
 *         or pd outside its range, a budget outside (0, 1), or a block below
 *         one look.
 *
 * @code
 * >>> from doppler.detection import det_size_onmid
 * >>> z = det_size_onmid(0.462, 0.914, 1e-3, 0.99, 1e-6)
 * >>> z.avgs, (z.n_up, z.n_down)
 * (126, (2, 3))
 * >>> det_size_onmid(0.0, 0.914, 1e-3, 0.99, 1e-6).avgs
 * 0
 * @endcode
 */
dp_det_onmid_t dp_det_size_onmid (double mean, double var, double pfa,
                                  double pd, double budget);

/**
 * @brief Tail of the decision-transition count in a block of `B` decisions.
 *
 * The hold counts N_c, the number of adjacent decision pairs (B − 1 of them)
 * whose decisions differ. Under DP_DET_TRANS_GAP (constant truth, decisions
 * with iid errors of probability `pe`) N_c is computed exactly by a two-state
 * dynamic programme over the error state, because the flips come in pairs
 * and are not independent: this returns P(N_c >= k), the probability that a
 * gap block would be counted as data (the false update). Under
 * DP_DET_TRANS_DATA (fair iid data) each adjacent pair differs with
 * probability one half independently of the errors, so N_c is
 * Binomial(B − 1, 1/2) and this returns P(N_c < k), the probability that a
 * data block would be held (the miss).
 *
 * @param B     Decisions in the block, 2 to 4096.
 * @param pe    Decision error probability, in from 0 to 1 inclusive.
 * @param k     Transition threshold, in from 0 to B − 1 inclusive.
 * @param model DP_DET_TRANS_GAP or DP_DET_TRANS_DATA.
 * @return The tail probability in from 0 to 1 inclusive, or -1 for an argument out of range.
 *
 * @code
 * >>> from doppler.detection import det_transition_tail
 * >>> f"{det_transition_tail(126, 0.019, 19, 0):.2e}"
 * '8.46e-05'
 * >>> det_transition_tail(126, 0.019, 200, 0)
 * -1.0
 * @endcode
 */
double dp_det_transition_tail (size_t B, double pe, uint32_t k, int model);

/**
 * @brief Smallest transition threshold meeting a false-update target.
 *
 * Returns the smallest k with P(N_c >= k) <= target under the gap model AND
 * P(N_c < k) <= target under the data model, so a data block is almost never
 * held and a gap block almost never updates. If no k meets both, the function
 * returns DP_ERR_INVALID and `miss` receives the smallest achievable
 * max(gap tail, data miss), so the caller sees the shortfall.
 *
 * @param B      Decisions in the block, 2 to 4096.
 * @param pe     Decision error probability, in from 0 to 1 inclusive.
 * @param target Target probability, in (0, 1).
 * @param k_out Receives the smallest k meeting both sides on success (may be
 *              NULL on failure).
 * @param miss   Receives max(gap tail, data miss) at the threshold on
 *               success, or the smallest achievable on failure (may be
 *               NULL).
 * @return DP_OK, or DP_ERR_INVALID.
 *
 * @code
 * >>> from doppler.detection import det_transition_threshold
 * >>> k, _miss = det_transition_threshold(126, 0.019, 5e-4)
 * >>> k
 * 17
 * @endcode
 */
int dp_det_transition_threshold(size_t B, double pe, double target, uint32_t *k_out, double *miss);


/** @brief A rate from a fixed number of trials, with its interval. */
typedef struct
{
  double p_hat;     /**< successes / trials; NAN with no trials */
  double lo;        /**< lower limit, never below 0             */
  double hi;        /**< upper limit, never above 1             */
  double conf;      /**< two-sided confidence used              */
  double successes; /**< as given                               */
  double trials;    /**< as given                               */
} dp_det_rate_t;

/**
 * @brief The interval on a rate measured over a FIXED number of trials.
 *
 * For a detection rate, a false-alarm rate or the share of trials that
 * locked: the number of trials was chosen, and the successes were counted.
 * It is the Wilson score interval, which stays between 0 and 1 and does not
 * shrink to a point when every trial succeeds or none does.
 *
 * An error rate whose run stopped on an ERROR count is the other
 * experiment, with the trials as what was counted: dp_ber_confidence().
 *
 * @param successes Trials that succeeded, 0 to @p trials. It may be a
 *                  fraction, for the interval about an expected count.
 * @param trials    Trials made.
 * @param conf      Two-sided confidence in (0, 1); anything else selects
 *                  0.95.
 * @return The rate and its interval. With no trials nothing is known:
 *         `p_hat` is NAN and the limits are 0 and 1. A count below 0 or
 *         above @p trials is refused, with NAN in all three.
 *
 * @code
 * >>> from doppler.detection import det_rate_interval
 * >>> r = det_rate_interval(95, 100)
 * >>> round(r.p_hat, 2), round(r.lo, 3), round(r.hi, 3)
 * (0.95, 0.888, 0.978)
 * >>> r = det_rate_interval(0, 100)       # none seen is not a rate of zero
 * >>> r.lo, round(r.hi, 3)
 * (0.0, 0.037)
 * @endcode
 */
dp_det_rate_t dp_det_rate_interval (double successes, double trials,
                                    double conf);

#ifdef __cplusplus
}
#endif

#endif /* DETECTION_CORE_H */

/**
 * @file ber_meter_core.h
 * @brief BerMeter — the error-rate accumulator.
 *
 * Owns the transmitted reference, the running error counters, the marker-based
 * alignment detector and the exact confidence interval. A caller loops bursts
 * until the ERROR target is met and reads a defensible rate off the end:
 *
 * @code
 * dp_ber_meter_state_t *m = dp_ber_meter_create (4, 200, 0.99);
 * dp_ber_meter_set_truth (m, truth, nsym);
 * while (!dp_ber_meter_get_enough (m))
 *   {
 *     size_t n = run_receiver (rx);
 *     if (dp_ber_meter_align (m, rx, n, t0, 0, 0, 0, 0.0))
 *       dp_ber_meter_score (m, rx, n, lo, n);
 *   }
 * dp_ber_interval_t ser = dp_ber_meter_ser (m);
 * dp_ber_meter_destroy (m);
 * @endcode
 *
 * The three gates a result has to pass, and why each exists, are on
 * ber/ber_core.h. The one rule this file enforces by construction: the
 * alignment handed to dp_ber_meter_score() is DETECTED by dp_ber_meter_align(),
 * never searched by minimising the error count.
 */
#ifndef DP_BER_METER_CORE_H
#define DP_BER_METER_CORE_H

#include "doppler/ber/ber_core.h" /* the records, dp_ber_confidence() and the
                                      other free functions */
#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/dp_complex.h"
#include <stdint.h>
#include "doppler/snr/snr_core.h" /* jm:depends_on snr */

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief State-blob magic tag for a BerMeter ("BERM"). */
#define DP_BER_METER_STATE_MAGIC DP_FOURCC ('B', 'E', 'R', 'M')
/** @brief State-blob layout version for a BerMeter. */
#define DP_BER_METER_STATE_VERSION 1u

  /**
   * @brief BerMeter state.
   *
   * `m` / `target_errors` / `conf` and the truth sequence are CONFIGURATION,
   * restored by create() and set_truth(); only the running counters are packed
   * into a state blob. That keeps a blob small and independent of however many
   * symbols the reference happens to be.
   */
  typedef struct
  {
    int      m;             /**< Constellation order (2, 4, 8).            */
    int      bps;           /**< Bits per symbol = log2(m).                */
    size_t   target_errors; /**< Inverse-binomial stop condition.          */
    double   conf;          /**< Two-sided confidence level.               */
    uint8_t *truth;         /**< Transmitted symbol indices (owned copy).  */
    size_t   truth_len;     /**< How many.                                 */
    /* running counters — this is what the state blob carries */
    size_t errors;     /**< Symbol errors counted.                         */
    size_t symbols;    /**< Symbols scored.                                */
    size_t bit_errors; /**< Gray-coded bit errors counted.                 */
    size_t bits;       /**< Bits scored.                                   */
    size_t skipped;    /**< Skipped: marker-covered or out of range.       */
    size_t bursts;     /**< score() calls that scored anything.            */
    /* the last alignment detected, and the marker geometry that found it —
       score() uses these rather than taking them from the caller, so a
       measurement cannot be handed an alignment that belongs to a different
       burst or a different marker */
    dp_ber_align_t last;      /**< Result of the last dp_ber_meter_align().      */
    size_t      mk_t0;     /**< Marker start used by that align.           */
    size_t      mk_n;      /**< Marker length used.                        */
    size_t      mk_period; /**< Marker period used.                        */
    int armed; /**< 1 once an alignment score() may use is installed: the
                    last align() succeeded, or set_align() was called. */
  } dp_ber_meter_state_t;

  /**
   * @brief Detect the (lag, phase) alignment of @p rx against a known marker.
   *
   * The free-function form, needing only the truth sequence — BerMeter.align()
   * is the stateful spelling. The marker is `truth[t0 .. t0 + n_marker)`,
   * optionally repeating every @p period symbols; repeats are combined
   * NON-COHERENTLY, which raises the processing gain and exposes cycle slips.
   * The noise floor is estimated from the off-peak lags themselves (a CFAR
   * reference), so nothing needs to know the Es/N0.
   *
   * The peak's phase is the ABSOLUTE constellation rotation, so there is no
   * residual M-fold ambiguity left to search: the marker resolves it. That is
   * what removes the `min over rotation` bias from an error count. The
   * processing gain is `sqrt(2*K*L)`, so a marker too short to identify an
   * alignment simply cannot clear the threshold and reports `ok = 0` — the
   * intended behaviour, and the opposite of returning a plausible wrong lag.
   *
   * The threshold is the statistic's null law at @p pfa over the whole
   * search, with the floor as uncertain as its lags leave it:
   * det_threshold_f_dof() on 2 degrees of freedom a correlation for m >= 3,
   * where a marker against unrelated symbols is circular, and on 1 at
   * m = 2, where both are +/-1 on one axis (doppler#2496). A narrow search has
   * few reference lags and pays for them with a longer marker
   * (doppler#3568).
   *
   * That rate is for a marker that looks random at every other lag, as a
   * stretch of data or a PN code does. A marker with a pattern of its own
   * is outside it: an alternating preamble agrees with itself two symbols
   * away almost as well as at the true lag, so it can find a region but not
   * say which repeat it is. Settle that from what the frame carries next,
   * its start sequence, header and check. How to choose a marker, and what
   * to do on a refusal: docs/guide/error-rates.md.
   *
   * @param rx         Recovered symbols.
   * @param rx_len      How many.
   * @param truth       Transmitted symbol indices (0..m-1).
   * @param truth_len   How many.
   * @param m           Constellation order.
   * @param t0          Truth index of the marker's first occurrence.
   * @param n_marker    Marker length in symbols; 0 selects DP_BER_SYNC_SYMS.
   * @param period      Repeat period in symbols; 0 for a single occurrence.
   * @param lag_span    Search half-width; 0 selects DP_BER_LAG_SPAN.
   * @param pfa         Whole-search false-alarm probability; 0 selects 1e-6.
   * @return            The alignment, with `ok` saying whether to believe it.
   */
  dp_ber_align_t dp_ber_align_detect (const float _Complex *rx, size_t rx_len,
                                const uint8_t *truth, size_t truth_len, int m,
                                size_t t0, size_t n_marker, size_t period,
                                int lag_span, double pfa);

  /* ── the meter ────────────────────────────────────────────────────────── */

  /* Error counters accumulated across as many bursts as it takes. */


  /**
   * @brief Create a meter for constellation @p m stopping at @p target_errors.
   *
   * @param m              Constellation order (2, 4, 8).
   * @param target_errors  Inverse-binomial stop condition; 0 selects 200.
   * @param conf           Two-sided confidence level; 0 selects 0.99.
   * @return Heap-allocated meter with no truth installed and all counters
   *         and the stored alignment zeroed (so `align_ok` reads 0 and
   *         `lag`/`phase` read 0 before the first align()), or NULL when
   *         @p m is not 2, 4 or 8 or @p conf is outside (0, 1) and not 0.
   *         Release with dp_ber_meter_destroy().
   */
  dp_ber_meter_state_t *dp_ber_meter_create (int m, size_t target_errors,
                                       double conf);
  /**
   * @brief Free a meter and its owned truth copy.
   *
   * @param state  Meter from dp_ber_meter_create(); NULL is a no-op.
   */
  void               dp_ber_meter_destroy (dp_ber_meter_state_t *state);
  /**
   * @brief Zero the running counters; keep the configuration and the truth.
   *
   * Returns the meter to a fresh count while preserving @c m, the error
   * target, the confidence level and the installed truth sequence, so one
   * meter can measure independent captures back to back without reinstalling
   * truth. The last detected alignment is left untouched; call align() again
   * for the next capture before scoring it.
   *
   * @param state  Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(0)
   * >>> truth = rng.integers(0, 4, size=400).astype(np.uint8)
   * >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
   * >>> rx = np.exp(1j * ang).astype(np.complex64)
   * >>> met = BerMeter(m=4)
   * >>> met.set_truth(truth)
   * >>> met.align(rx, n_marker=64)
   * 1
   * >>> met.score(rx, hi=truth.size)
   * 336
   * >>> met.symbols
   * 336
   * >>> met.reset()               # reuse the meter for the next capture
   * >>> (met.errors, met.symbols)
   * (0, 0)
   *
   * @endcode
   */
  void dp_ber_meter_reset (dp_ber_meter_state_t *state);

  /**
   * @brief Install the transmitted symbol sequence this meter scores against.
   *
   * Copied, so the caller's buffer need not outlive the call, and reused across
   * every burst. Values are symbol INDICES in `0..m-1` (not Gray labels): the
   * meter Gray-encodes each side itself when it counts bit errors, so handing
   * it Gray labels would double-encode and inflate the rate.
   *
   * @param state      Must be non-NULL.
   * @param truth      Transmitted symbol indices, each in `0..m-1`.
   * @param truth_len  How many symbols the reference holds.
   * @return DP_OK, or DP_ERR_INVALID if any index is outside `0..m-1`.
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> met = BerMeter(m=4)
   * >>> truth = np.array(
   * ...     [0, 3, 1, 2, 2, 0], dtype=np.uint8)  # indices, 0..3
   * >>> met.set_truth(truth)
   * >>> met.set_truth(np.array([9], dtype=np.uint8))  # 9 is not in 0..3
   * Traceback (most recent call last):
   * ValueError: set_truth failed (rc=-4)
   *
   * @endcode
   */
  int dp_ber_meter_set_truth (dp_ber_meter_state_t *state, const uint8_t *truth,
                           size_t truth_len);

  /**
   * @brief Pure detection: returns the alignment without touching state.
   *
   * dp_ber_meter_align() is the stateful spelling the Python binding uses. The
   * marker comes from the truth installed by dp_ber_meter_set_truth().
   *
   * @param state     Must be non-NULL, with truth installed.
   * @param rx        Recovered symbols.
   * @param rx_len    How many.
   * @param t0        Truth index of the marker's first occurrence.
   * @param n_marker  Marker length in symbols; 0 selects DP_BER_SYNC_SYMS.
   * @param period    Repeat period in symbols; 0 for a single occurrence.
   * @param lag_span  Search half-width; 0 selects DP_BER_LAG_SPAN.
   * @param pfa       Whole-search false-alarm probability; 0 selects 1e-6.
   * @return          The alignment, with `ok` saying whether to believe it.
   */
  dp_ber_align_t dp_ber_meter_detect (const dp_ber_meter_state_t *state,
                                const float _Complex *rx, size_t rx_len,
                                size_t t0, size_t n_marker, size_t period,
                                int lag_span, double pfa);

  /**
   * @brief Detect where @p rx sits against truth and REMEMBER that alignment.
   *
   * Correlates the known marker `truth[t0 .. t0 + n_marker)` against @p rx
   * over a span of lags, gates the peak with a false-alarm probability, and
   * stores the winning lag, absolute carrier phase and marker geometry on the
   * meter so score() later uses exactly this detection — never a lag searched to
   * minimise the error count. The peak's phase is the ABSOLUTE constellation
   * rotation, so no M-fold ambiguity is left to resolve; a marker too short to
   * clear the gate reports failure rather than a plausible wrong lag. Read the
   * outcome through @c align_ok, @c lag, @c phase and @c align_margin_db.
   *
   * @param state     Must be non-NULL, with truth installed by set_truth().
   * @param rx        Recovered symbols to align against the truth.
   * @param rx_len    How many recovered symbols.
   * @param t0        Truth index of the marker's first occurrence.
   * @param n_marker  Marker length in symbols; 0 selects DP_BER_SYNC_SYMS.
   * @param period    Repeat period in symbols; 0 for a single occurrence.
   * @param lag_span  Search half-width in symbols; 0 selects DP_BER_LAG_SPAN.
   * @param pfa       Whole-search false-alarm probability; 0 selects 1e-6.
   * @return 1 when the detection passed its false-alarm gate, else 0.
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(0)
   * >>> truth = rng.integers(0, 4, size=600).astype(np.uint8)
   * >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
   * >>> rx = np.exp(1j * ang).astype(np.complex64)
   * >>> met = BerMeter(m=4)
   * >>> met.set_truth(truth)
   * >>> met.align(rx, n_marker=64)     # correlate a 64-symbol marker
   * 1
   * >>> met.lag, met.align_ok          # detected, so score() is valid
   * (0, 1)
   *
   * @endcode
   */
  int dp_ber_meter_align (dp_ber_meter_state_t *state, const float _Complex *rx,
                       size_t rx_len, size_t t0, size_t n_marker,
                       size_t period, int lag_span, double pfa);

  /**
   * @brief Score `rx[lo .. hi)` against the truth and accumulate the counters.
   *
   * Demodulates each symbol in the window under the alignment the last align()
   * detected — its lag and absolute phase — and tallies symbol and Gray-coded
   * bit errors against the installed truth. The alignment is used VERBATIM: no
   * lag search, no rotation search, no minimisation of any kind over the answer.
   * Symbols covered by a marker occurrence are excluded, as are any whose truth
   * index falls outside the installed sequence; both land in @c skipped.
   *
   * @param state   Must be non-NULL. Without a usable alignment -- before
   *               any align(), or after one that failed (`ok == 0`), unless
   *               set_align() installed one since -- nothing is scored, the
   *               counters are untouched and 0 is returned, rather than
   *               scoring at lag 0, phase 0. With no truth installed (or a
   *               NULL @p rx) nothing is scored and 0 is returned either.
   * @param rx      Recovered symbols to score.
   * @param rx_len  How many recovered symbols.
   * @param lo      First symbol index to score (inclusive).
   * @param hi      One past the last symbol index to score; clamped to rx_len.
   *               `hi = 0` scores nothing, so pass the window's true end.
   * @return Symbols actually scored (window length minus skipped symbols).
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(1)
   * >>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
   * >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
   * >>> rx = np.exp(1j * ang).astype(np.complex64)
   * >>> met = BerMeter(m=4)
   * >>> met.set_truth(truth)
   * >>> met.align(rx, n_marker=64)
   * 1
   * >>> met.score(rx, hi=truth.size)   # the 64 marker symbols are excluded
   * 736
   * >>> met.errors, met.skipped
   * (0, 64)
   *
   * @endcode
   */
  size_t dp_ber_meter_score (dp_ber_meter_state_t *state, const float _Complex *rx,
                          size_t rx_len, size_t lo, size_t hi);

  /**
   * @brief One sentence for a DP_BER_REFUSAL_* value, for a message.
   *
   * @param refusal  dp_ber_align_t's @c refusal.
   * @return A static string; an unknown value reads as nothing tried.
   */
  const char *dp_ber_align_why (int refusal);

  /**
   * @brief Where a marker borrowed from truth can fix an alignment at all.
   *
   * A blind marker (`sym = NULL`, `period = 0`) is a stretch of truth, and
   * whether a stretch can fix an alignment is first a property of the truth:
   * a run of identical symbols (a code-only window, an idle pattern, a
   * preamble of ones) correlates the same at every lag, so no Es/N0 makes
   * its peak unique. dp_ber_sync() then refuses, correctly, and a caller that
   * placed its marker at a fixed offset loses the burst for a reason that is
   * about where it looked, not about the receiver.
   *
   * So this asks the detector itself. Starting at @p t, it replays truth
   * noiselessly over the marker and the lag search either side, and runs
   * dp_ber_align_detect() on that replay with the same marker length, span
   * and Pfa. Where @p t already is resolvable it is returned unchanged, so
   * a caller that never sat near a degenerate stretch measures the same
   * symbols as before.
   *
   * A clean replay is not enough: the noise lifts the floor the peak is
   * judged against, by an amount that depends on the true lag, which is not
   * known here. So the stretch is judged at the worst lag in the span and at
   * the noise measured on @p rx, the peak taken low by as many sigmas as
   * @p pfa allows. The derivation is beside the code.
   *
   * @p rx NULL is the noiseless case (`s2 = 0`), for a caller asking only
   * whether the truth itself can align. A window shorter than M2M4 can read
   * (20 symbols) reads as all noise and is refused.
   *
   * Steps are half a marker, toward @p dir, until the marker would leave
   * the truth. Single occurrences only (`period = 0`), as every caller
   * syncs; a repeating marker would replay its K occurrences and add
   * `n s2` per occurrence to the per-occurrence floor.
   *
   * @param truth     Transmitted symbol indices (0..m-1).
   * @param n_truth   How many.
   * @param rx        The received symbols the caller will sync, indexed as
   *                  the truth is up to the lag (`rx[i]` carries
   *                  `truth[i + lag]`), or NULL for the noiseless question.
   * @param n_rx      How many.
   * @param m         Constellation order.
   * @param t         The caller's preferred marker start.
   * @param n_marker  Marker length; 0 selects DP_BER_SYNC_SYMS.
   * @param lag_span  The lag search half-width the caller will sync with; 0
   *                  selects DP_BER_LAG_SPAN.
   * @param pfa       The Pfa the caller will sync with; 0 selects
   *                  DP_BER_SYNC_PFA.
   * @param dir       +1 to look later in the record, -1 earlier.
   * @return          The marker start to use, or SIZE_MAX when no stretch in
   *                  that direction can fix an alignment.
   */
  size_t dp_ber_marker_place (const uint8_t *truth, size_t n_truth,
                              const float _Complex *rx, size_t n_rx, int m,
                              size_t t, size_t n_marker, int lag_span,
                              double pfa, int dir);

  /**
   * @brief The first stretch of the truth, from @p t0 on, that can fix an
   * alignment: where to put align()'s marker.
   *
   * Data that repeats, such as an idle pattern or a preamble of ones, looks
   * the same at many lags, so a marker on it is refused at any Es/N0. This
   * steps over such stretches. dp_ber_marker_place() on the installed truth.
   *
   * @param state     Must be non-NULL.
   * @param rx        The burst to be aligned; its own noise is what the
   *                  marker has to stand out of.
   * @param rx_len    How many; 0 asks about the truth alone.
   * @param t0        The preferred start.
   * @param n_marker  Marker length; 0 selects 256.
   * @param lag_span  Lags searched either side; 0 selects 200.
   * @param pfa       False-alarm probability of the search; 0 selects 1e-6.
   * @return The marker start to hand to align() as `t0`, or -1 when no
   *         stretch from there on can fix an alignment.
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(0)
   * >>> truth = rng.integers(0, 2, size=4000).astype(np.uint8)
   * >>> truth[:1000] = 1                    # an idle pattern first
   * >>> rx = (1.0 - 2.0 * truth).astype(np.complex64)
   * >>> met = BerMeter(m=2)
   * >>> met.set_truth(truth)
   * >>> met.align(rx), met.align_refusal    # on the idle pattern
   * (0, 'not_detected')
   * >>> met.align(rx, t0=met.marker_place(rx)), met.align_refusal
   * (1, 'none')
   *
   * @endcode
   */
  int64_t dp_ber_meter_marker_place (const dp_ber_meter_state_t *state,
                                     const float _Complex *rx, size_t rx_len,
                                     size_t t0, size_t n_marker, int lag_span,
                                     double pfa);

  /**
   * @brief Install an alignment detected elsewhere (e.g. by
   * dp_ber_align_detect() on a different buffer), with the marker geometry that
   * produced it, so dp_ber_meter_score() can use it.
   *
   * The stateful dp_ber_meter_align() is the usual path; this exists for the case
   * where detection and scoring run over different buffers. It is deliberately
   * the ONLY way to set an alignment other than detecting one — score() never
   * takes a lag from its caller, because a lag that was passed in is a lag that
   * could have been searched for.
   *
   * @param state     Must be non-NULL.
   * @param align     The alignment record to install verbatim. Its `ok`
   *                  flag is stored but not checked: installing it is the
   *                  caller's statement that it is known, so score() uses
   *                  it.
   * @param t0        Truth index of the marker's first occurrence.
   * @param n_marker  Marker length in symbols; 0 selects DP_BER_SYNC_SYMS.
   * @param period    Repeat period in symbols; 0 for a single occurrence.
   */
  void dp_ber_meter_set_align (dp_ber_meter_state_t *state,
                               dp_ber_align_t align, size_t t0,
                               size_t n_marker, size_t period);

  /**
   * @brief Has the error target been reached? The inverse-binomial stop.
   *
   * @param state  Must be non-NULL.
   * @return 1 once the symbol-error count has reached target_errors,
   *         else 0. Bit errors do not count toward it.
   */
  int dp_ber_meter_get_enough (const dp_ber_meter_state_t *state);

  /**
   * @brief Exact confidence interval for error/trial counts from ELSEWHERE.
   *
   * The pure-function face of the meter's statistics, at this meter's own
   * confidence level: hand it any error and trial counts and it returns the
   * same exact Gamma/chi-square interval ser() would, with quantiles from
   * doppler's own inverse regularized incomplete gamma rather than a normal
   * approximation, so it stays honest at the small error counts where a Wald
   * interval is worst. Assert on @c lo, never on @c p_hat.
   *
   * @param state    Must be non-NULL.
   * @param errors   Errors counted, `r`.
   * @param symbols  Trials counted, `N` (symbols, or bits for a BER).
   * @return A BerInterval record — `(p_hat, lo, hi, rel, conf, errors,
   *         symbols)` — the unbiased rate with its exact two-sided limits.
   * @code
   * >>> from doppler.ber import BerMeter
   * >>> met = BerMeter(m=4, conf=0.99)
   * >>> ci = met.interval(errors=8, symbols=20000)   # external counts
   * >>> round(ci.p_hat, 6), round(ci.lo, 6), round(ci.hi, 6)
   * (0.00035, 0.000129, 0.000857)
   *
   * @endcode
   */
  dp_ber_interval_t dp_ber_meter_interval (const dp_ber_meter_state_t *state,
                                     size_t errors, size_t symbols);

  /**
   * @brief Symbol error rate over the scored symbols, with its exact interval.
   *
   * Divides the accumulated symbol-error count by the symbols scored and wraps
   * it in the exact Gamma/chi-square interval for inverse binomial sampling —
   * no normal approximation anywhere. Assert on @c lo, never on @c p_hat:
   * comparing the lower limit against a spec is the form that cannot flake on
   * counting noise.
   *
   * @param state  Must be non-NULL.
   * @return A BerInterval record — `(p_hat, lo, hi, rel, conf, errors,
   *         symbols)` — the symbol error rate with its exact two-sided limits.
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(1)
   * >>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
   * >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
   * >>> rx = np.exp(1j * ang).astype(np.complex64)
   * >>> rx[200:260:5] *= -1            # corrupt 12 symbols (pi rotation)
   * >>> met = BerMeter(m=4)
   * >>> met.set_truth(truth)
   * >>> met.align(rx, n_marker=64)
   * 1
   * >>> _ = met.score(rx, hi=truth.size)
   * >>> r = met.ser()
   * >>> r.errors, r.symbols
   * (12, 736)
   * >>> round(r.lo, 4)                 # assert on lo, never on p_hat
   * 0.0067
   *
   * @endcode
   */
  dp_ber_interval_t dp_ber_meter_ser (const dp_ber_meter_state_t *state);

  /**
   * @brief Gray-coded bit error rate over the scored bits, with its interval.
   *
   * The same exact statistics as ser(), counted over Gray-coded bits rather
   * than symbols, so a QPSK/8PSK symbol error contributes as many bit errors
   * as its Gray labels differ by. Assert on @c lo, never on @c p_hat.
   *
   * @param state  Must be non-NULL.
   * @return A BerInterval record — `(p_hat, lo, hi, rel, conf, errors,
   *         symbols)` — the bit error rate with its exact two-sided limits
   *         (`errors` and `symbols` are bit counts here).
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(1)
   * >>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
   * >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
   * >>> rx = np.exp(1j * ang).astype(np.complex64)
   * >>> rx[200:260:5] *= -1            # corrupt 12 symbols
   * >>> met = BerMeter(m=4)
   * >>> met.set_truth(truth)
   * >>> met.align(rx, n_marker=64)
   * 1
   * >>> _ = met.score(rx, hi=truth.size)
   * >>> r = met.ber()                  # as ser(), but over bits
   * >>> r.errors, r.symbols
   * (24, 1472)
   * >>> round(r.lo, 4)
   * 0.009
   *
   * @endcode
   */
  dp_ber_interval_t dp_ber_meter_ber (const dp_ber_meter_state_t *state);

  /**
   * @brief Implementation loss against the coherent bound, with its interval.
   *
   * dp_ber_loss_db() of ser(): the rate and both of its limits, each read
   * through the theory curve. The interval is at the meter's own confidence.
   * With no errors counted there is no loss to state, but `hi` still holds:
   * the most the receiver can be losing.
   *
   * @param state    Must be non-NULL.
   * @param esn0_db  Matched-filter Es/N0 of the measurement, dB.
   * @return The loss in dB. A field is NAN where its rate is off the curve,
   *         as dp_ber_esn0_db_for_ser() is.
   * @code
   * >>> import math
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(0)
   * >>> truth = rng.integers(0, 4, size=600).astype(np.uint8)
   * >>> rx = np.exp(1j * (np.pi / 2 * truth + np.pi / 4))
   * >>> met = BerMeter(m=4)
   * >>> met.set_truth(truth)
   * >>> met.align(rx.astype(np.complex64), n_marker=64)
   * 1
   * >>> met.score(rx.astype(np.complex64), hi=rx.size)
   * 536
   * >>> loss = met.loss(esn0_db=12.0)       # no errors in 536 symbols
   * >>> math.isnan(loss.loss_db), round(loss.hi, 2)
   * (True, 3.61)
   *
   * @endcode
   */
  dp_ber_loss_t dp_ber_meter_loss (const dp_ber_meter_state_t *state,
                                   double esn0_db);

  /**
   * @brief Symbol errors counted so far.
   *
   * @param state  Must be non-NULL.
   * @return Accumulated symbol-error count; 0 after create() or reset().
   */
  size_t dp_ber_meter_get_errors (const dp_ber_meter_state_t *state);
  /**
   * @brief Symbols scored so far.
   *
   * @param state  Must be non-NULL.
   * @return Accumulated scored-symbol count; 0 after create() or
   *         reset().
   */
  size_t dp_ber_meter_get_symbols (const dp_ber_meter_state_t *state);
  /**
   * @brief Gray-coded bit errors counted so far.
   *
   * @param state  Must be non-NULL.
   * @return Accumulated bit-error count; 0 after create() or reset().
   */
  size_t dp_ber_meter_get_bit_errors (const dp_ber_meter_state_t *state);
  /**
   * @brief Bits scored so far.
   *
   * @param state  Must be non-NULL.
   * @return Scored symbols times log2(m); 0 after create() or reset().
   */
  size_t dp_ber_meter_get_bits (const dp_ber_meter_state_t *state);
  /**
   * @brief Symbols skipped by score().
   *
   * @param state  Must be non-NULL.
   * @return Symbols excluded because a marker occurrence covered them or
   *         their truth index fell outside the installed sequence.
   */
  size_t dp_ber_meter_get_skipped (const dp_ber_meter_state_t *state);
  /**
   * @brief Constellation order.
   *
   * @param state  Must be non-NULL.
   * @return The order passed to create(): 2, 4 or 8.
   */
  int    dp_ber_meter_get_m (const dp_ber_meter_state_t *state);
  /**
   * @brief The inverse-binomial stop condition.
   *
   * @param state  Must be non-NULL.
   * @return Symbol-error target: create()'s value, or 200 when it
   *         was 0.
   */
  size_t dp_ber_meter_get_target_errors (const dp_ber_meter_state_t *state);
  /**
   * @brief Lag of the stored alignment.
   *
   * @param state  Must be non-NULL.
   * @return `rx[i]` carries `truth[i + lag]`, in symbols; 0 before the first
   *         align() or set_align().
   */
  int    dp_ber_meter_get_lag (const dp_ber_meter_state_t *state);
  /**
   * @brief Absolute constellation rotation of the stored alignment.
   *
   * @param state  Must be non-NULL.
   * @return Residual rotation in radians, between -pi and pi; 0 before the
   *         first align() or set_align().
   */
  double dp_ber_meter_get_phase (const dp_ber_meter_state_t *state);
  /**
   * @brief Detection statistic at the stored alignment's peak.
   *
   * @param state  Must be non-NULL.
   * @return The normalized statistic R (dimensionless); 0 before the
   *         first align() and on a detection that found no peak.
   */
  double dp_ber_meter_get_align_stat (const dp_ber_meter_state_t *state);
  /**
   * @brief Headroom of the stored alignment over its threshold.
   *
   * @param state  Must be non-NULL.
   * @return `20*log10(stat/threshold)` in dB; -inf when a
   *         detection found no usable peak, 0 before the
   *         first align().
   */
  double dp_ber_meter_get_align_margin_db (const dp_ber_meter_state_t *state);
  /**
   * @brief Peak over runner-up of the stored alignment, dB.
   *
   * @param state  Must be non-NULL.
   * @return Ambiguity margin in dB (+inf when every off-peak lag
   *         is zero); 0 before the first align() and on a
   *         failed search.
   */
  double dp_ber_meter_get_align_runner_db (const dp_ber_meter_state_t *state);
  /**
   * @brief Marker occurrences combined by the stored alignment.
   *
   * @param state  Must be non-NULL.
   * @return Occurrence count K; 0 before the first align() and
   *         on a failed search.
   */
  size_t dp_ber_meter_get_align_occurrences (const dp_ber_meter_state_t *state);
  /**
   * @brief Cycle slips seen by the stored alignment.
   *
   * @param state  Must be non-NULL.
   * @return Occurrences whose phase differed from the peak's by more
   *         than pi/m; 0 before the first align().
   */
  size_t dp_ber_meter_get_align_slips (const dp_ber_meter_state_t *state);
  /**
   * @brief Did the stored alignment's peak sit on a search edge?
   *
   * @param state  Must be non-NULL.
   * @return 1 when the peak was at +/-lag_span (widen the span),
   *         else 0.
   */
  int    dp_ber_meter_get_align_saturated (const dp_ber_meter_state_t *state);
  /**
   * @brief Is the stored alignment trustworthy?
   *
   * @param state  Must be non-NULL.
   * @return 1 when the peak beat its threshold, was not on a search
   *         edge and stood at least 3 dB over the runner-up,
   *         else 0 (including before the first align()).
   */
  int    dp_ber_meter_get_align_ok (const dp_ber_meter_state_t *state);
  /**
   * @brief Two-sided confidence level used by ser() and ber().
   *
   * @param state  Must be non-NULL.
   * @return create()'s level, or 0.99 when it was 0.
   */
  double dp_ber_meter_get_conf (const dp_ber_meter_state_t *state);

  /**
   * @brief Size in bytes of the meter's serialized state blob.
   *
   * The blob holds the envelope header and the six running counters
   * (errors, symbols, bit_errors, bits, skipped, bursts) as uint64.
   *
   * @param state  Meter (unused: the size is the same for every meter).
   * @return Blob size in bytes.
   */
  size_t dp_ber_meter_state_bytes (const dp_ber_meter_state_t *state);
  /**
   * @brief Serialize the six running counters.
   *
   * Configuration (m, target_errors, conf), the truth sequence and the
   * stored alignment are not included.
   *
   * @param state  Must be non-NULL.
   * @param blob   Destination, at least dp_ber_meter_state_bytes() bytes.
   */
  void   dp_ber_meter_get_state (const dp_ber_meter_state_t *state, void *blob);
  /**
   * @brief Restore the six running counters from a blob.
   *
   * Only the counters change: configuration, truth and the stored
   * alignment stay as they are on the target, so reinstall truth and
   * re-align before scoring more.
   *
   * @param state  Must be non-NULL.
   * @param blob   Blob written by dp_ber_meter_get_state().
   * @return DP_OK on success, or DP_ERR_INVALID when the envelope (magic,
   *         version, endianness, size) does not match; the state is then
   *         left untouched.
   */
  int    dp_ber_meter_set_state (dp_ber_meter_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* BER_METER_CORE_H */

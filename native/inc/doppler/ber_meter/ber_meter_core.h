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
 * dp_rate_interval_t ser = dp_ber_meter_ser (m);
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
#include <math.h>
#include <stdint.h>
#include "doppler/snr/snr_core.h" /* jm:depends_on snr */

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief State-blob magic tag for a BerMeter ("BERM"). */
#define DP_BER_METER_STATE_MAGIC DP_FOURCC ('B', 'E', 'R', 'M')
/** @brief State-blob layout version for a BerMeter. */
#define DP_BER_METER_STATE_VERSION 2u

/** @brief dp_ber_meter_measure()'s @c esn0_db when it is not known. */
#define DP_BER_ESN0_NONE NAN
/** @brief How far the blind Es/N0 may sit from the stated one, dB: over five
 *  times its spread on 544 ideal symbols of BPSK at 4 dB, 0.52 dB. The
 *  ber_meter report prints the spreads. */
#define DP_BER_M2M4_AGREE_DB 3.0
/** @brief How far the EVM may sit from dp_ber_evm_ideal_db(), dB: under it at
 *  the stated Es/N0, over it at the blind one. Decision errors pull an ideal
 *  stream up to 0.8 dB under (QPSK at 4 dB, 8PSK at 9), and six times its
 *  spread on 544 symbols, 0.19 dB, is the rest. The ber_meter report prints
 *  both. */
#define DP_BER_EVM_AGREE_DB 2.0

  /**
   * @brief BerMeter state.
   *
   * `m` / `target_errors` / `conf` and the truth sequence are CONFIGURATION,
   * restored by create() and set_truth(); everything else is packed into a
   * state blob. That keeps a blob small and independent of however many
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
    uint64_t truth_crc;     /**< Its CRC-32.                               */
    /* everything from here on is what the state blob carries */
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
    size_t   from_len; /**< Length of the truth it came from.              */
    uint64_t from_crc; /**< And that truth's CRC-32.                       */
    /* the truth-free cross-checks, summed over the windows score() took */
    double evm_sum; /**< EVM of each, dB.                               */
    double snr_sum; /**< Blind Es/N0 of each, dB.                       */
    size_t checked; /**< Windows in the two sums: 20 symbols or more.   */
    size_t refused; /**< measure() calls that scored nothing.           */
    /* the last measure(), for its report */
    size_t start;   /**< Where it was told to start.                    */
    size_t win_lo;  /**< The last score()'s window, where the truth
                         covers it: its first symbol.                   */
    size_t win_hi;  /**< One past its last.                             */
    size_t least;   /**< Symbols the last measure() needed.             */
    int    verdict; /**< The last report's, a DP_BER_VERDICT_* value.   */
  } dp_ber_meter_state_t;

  /** @brief The first reason not to believe a report, or that there is none:
   * by name in Python, `BerMeter.verdict`. */
  /* SSOT: enum=ber_verdict */
  enum
  {
    DP_BER_VERDICT_UNMEASURED   = 0, /**< Nothing was reported yet.      */
    DP_BER_VERDICT_OK           = 1, /**< Every check passed.            */
    DP_BER_VERDICT_REFUSED      = 2, /**< A burst had no alignment.      */
    DP_BER_VERDICT_NO_SYMBOLS   = 3, /**< Nothing was scored.            */
    DP_BER_VERDICT_EVM_TOO_GOOD = 4, /**< Better than the stated Es/N0
                                          allows: it is wrong.           */
    DP_BER_VERDICT_BEATS_THEORY = 5, /**< So is the error rate.          */
    DP_BER_VERDICT_SNR_OFF      = 6, /**< The symbols' own Es/N0 is 3 dB
                                          or more from the stated one.   */
    DP_BER_VERDICT_SCATTERED     = 7, /**< The noise does not explain the
                                          EVM: no steady constellation.  */
    DP_BER_VERDICT_FEW_ERRORS   = 8, /**< Sound so far, and short of
                                          target_errors.                 */
  };

  /** @brief An error rate with what is needed to believe it. */
  typedef struct
  {
    double ser;    /**< Symbol error rate.                               */
    double ser_lo; /**< Its lower confidence limit.                      */
    double ser_hi; /**< Its upper confidence limit.                      */
    double ber;    /**< Bit error rate, on Gray labels.                  */
    double ber_lo; /**< Its lower confidence limit.                      */
    double ber_hi; /**< Its upper confidence limit.                      */
    size_t errors; /**< Symbol errors.                                   */
    size_t symbols;    /**< Symbols scored.                              */
    size_t bit_errors; /**< Bit errors.                                  */
    size_t bits;       /**< Bits scored.                                 */
    double evm_db;     /**< EVM, the mean over bursts; NaN if none.      */
    double snr_db;     /**< Blind Es/N0, likewise.                       */
    double esn0_db;    /**< The Es/N0 stated, NaN if none.               */
    double theory_ser; /**< The coherent bound there, NaN if none.       */
    double theory_ber; /**< Its Gray-coded bit rate.                     */
    double loss_db;    /**< dB lost against theory: dp_ber_meter_loss(). */
    double loss_lo;    /**< Its lower limit.                             */
    double loss_hi;    /**< Its upper limit.                             */
    size_t start;      /**< The start asked for in the last burst.       */
    size_t lo;         /**< First symbol scored in the last burst.       */
    size_t hi;         /**< One past the last, at most the truth's end.  */
    size_t least;      /**< The fewest symbols that burst needed.        */
    size_t measured;   /**< Bursts scored.                               */
    size_t refused;    /**< Bursts refused, which the rates leave out.   */
    int    verdict;    /**< A DP_BER_VERDICT_* value.                    */
    int    ok;         /**< 1 when the verdict is DP_BER_VERDICT_OK.     */
  } dp_ber_meter_report_t;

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
   * >>> met.score(rx)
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
   * After installing a different truth, call align() or measure() before
   * score(): an alignment belongs to the truth it came from, and score()
   * counts nothing against another. Installing the same one again keeps the
   * alignment. They are told apart by length and CRC-32.
   *
   * The saved state holds the counts, not the sequence. After set_state() on a
   * new meter install it again, and counting goes on from there.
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
   * The EVM and the blind Es/N0 are read over the part of the window that the
   * sequence covers, so what a receiver puts out before the first known symbol
   * or after the last one does not count against it.
   *
   * @param state   Must be non-NULL. Without a usable alignment -- before
   *               any align(), or after one that failed (`ok == 0`), unless
   *               set_align() installed one since -- nothing is scored, the
   *               counters are untouched and 0 is returned, rather than
   *               scoring at lag 0, phase 0. The same with no truth
   *               installed, or another than the alignment came from
   *               (dp_ber_meter_get_align_refusal() then says
   *               #DP_BER_REFUSAL_WRONG_TRUTH), and with a NULL @p rx.
   * @param rx      Recovered symbols to score.
   * @param rx_len  How many recovered symbols.
   * @param lo      First symbol index to score (inclusive).
   * @param hi      One past the last symbol index to score. Any value past
   *               the end means the end, which is what Python passes when it
   *               is left out; `hi = 0` is an empty window.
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
   * >>> met.score(rx)   # the 64 marker symbols are excluded
   * 736
   * >>> met.errors, met.skipped
   * (0, 64)
   *
   * @endcode
   */
  size_t dp_ber_meter_score (dp_ber_meter_state_t *state, const float _Complex *rx,
                          size_t rx_len, size_t lo, size_t hi);

  /**
   * @brief Measure one burst: place a marker, align, score, and report.
   *
   * The shortest call is `measure(rx)`: the received symbols, and the known
   * ones installed by set_truth(). It accumulates, so call it once a burst
   * and read the last report.
   *
   * The alignment is detected on a marker, a stretch of the truth that is
   * then left out of the score, or the burst is refused. It is never scored
   * at a guessed lag. A refused burst is counted in `refused`, its symbols
   * are in no rate, and the verdict stays "refused" until reset().
   *
   * **A receiver's pull-in is scored unless you leave it out.** The symbols
   * before its loops settle are worse than the rest, and the call cannot
   * tell them from a bad receiver's. Pass as @p start the later of
   * dp_ber_lock_window()'s `at`, where the receiver publishes lock flags,
   * and dp_ber_settle_syms() of its loop bandwidths.
   *
   * The marker lies a lag span past @p start and the score begins after it,
   * at symbol 456 with the defaults and no lag. A burst that ends sooner is
   * refused as "too_short", and `least` is the length it needed.
   *
   * @param state     Must be non-NULL.
   * @param rx        Recovered symbols.
   * @param rx_len    How many.
   * @param esn0_db   Matched-filter Es/N0, dB, where it is known: the report
   *                  then has the theory and the loss, and the verdict uses
   *                  them. Left out (NaN), they are NaN.
   * @param start     First symbol that may be scored.
   * @param n_marker  Marker length; 0 selects 256.
   * @param lag_span  Lags searched either side; 0 selects 200.
   * @param pfa       Chance that unrelated symbols align, over the whole
   *                  search; 0 selects 1e-6.
   * @return The report on everything accumulated so far.
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> rng = np.random.default_rng(0)
   * >>> truth = rng.integers(0, 2, size=20000).astype(np.uint8)
   * >>> noise = rng.normal(size=(2, truth.size)) * 10 ** (-4 / 20) / 2**0.5
   * >>> rx = (1.0 - 2.0 * truth + noise[0] + 1j * noise[1]).astype(
   * ...     np.complex64)
   * >>> met = BerMeter(m=2)
   * >>> met.set_truth(truth)
   * >>> rep = met.measure(rx)                 # an ideal receiver at 4 dB
   * >>> rep.ok, met.verdict, met.lag
   * (1, 'ok', 0)
   * >>> rep.ser_lo < 0.0125 < rep.ser_hi      # theory at 4 dB
   * True
   * >>> met.reset()
   * >>> rep = met.measure(rx, esn0_db=4.0)
   * >>> rep.loss_lo < 0.0 < rep.loss_hi
   * True
   *
   * @endcode
   */
  dp_ber_meter_report_t
  dp_ber_meter_measure (dp_ber_meter_state_t *state, const float _Complex *rx,
                        size_t rx_len, double esn0_db, size_t start,
                        size_t n_marker, int lag_span, double pfa);

  /**
   * @brief The report on what has been accumulated, by measure() or score().
   *
   * The verdict is the first of these that holds:
   *
   *   - `refused`: measure() refused a burst;
   *   - `no_symbols`: nothing was scored;
   *   - `evm_too_good`: the EVM is 2 dB or more under what an ideal stream
   *     reads at @p esn0_db (dp_ber_evm_ideal_db()), so @p esn0_db is wrong;
   *   - `beats_theory`: so few errors that a receiver on the coherent bound at
   *     @p esn0_db makes them less than once in a million reports
   *     (DP_BER_SYNC_PFA). The rate has to be 71 % under the theory with 10
   *     errors counted, 36 % with 100 and 14 % with 1,000. Errors that come in
   *     pairs, as from differential decoding, vary more: up to once in about
   *     1,000 reports;
   *   - `snr_off`: the symbols' own Es/N0 (dp_snr_m2m4_db()) is over 3 dB
   *     from @p esn0_db: it is wrong, or the receiver loses that much;
   *   - `scattered`: the EVM is over 2 dB worse than an ideal stream's at the
   *     symbols' own Es/N0, so the symbols are not where the noise alone
   *     would put them: a carrier not recovered, for one. Over 30 dB it is
   *     judged as at 30;
   *   - `few_errors`: fewer than `target_errors`;
   *   - `ok`.
   *
   * Without @p esn0_db the three that use it are skipped.
   *
   * **`ok` is not proof of a steady constellation at low Es/N0.** Where the
   * noise is as wide as a decision sector, a spinning one looks the same as
   * a still one: up to about 0 dB at BPSK, 7 at QPSK and 12 at 8PSK. Look
   * at the error rate there: a spinning stream's is near chance, `(m - 1) / m`,
   * however good the verdict.
   *
   * The limits are for 544 scored symbols or more, a 1,000-symbol burst. On
   * fewer, the readings scatter more and an ideal stream may be called
   * wrong; the ber_meter report says how often. None of the checks sees a
   * window that is still settling: that is `start`'s to exclude.
   *
   * @param state    Must be non-NULL.
   * @param esn0_db  As in dp_ber_meter_measure().
   * @return The report.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.ber import BerMeter
   * >>> sent = np.random.default_rng(0).integers(0, 2, 2000, dtype=np.uint8)
   * >>> met = BerMeter(m=2)
   * >>> met.set_truth(sent)
   * >>> _ = met.measure((1.0 - 2.0 * sent).astype(np.complex64))
   * >>> rep = met.report()                # the same again, no new burst
   * >>> rep.errors, rep.symbols, met.verdict
   * (0, 1544, 'few_errors')
   *
   * @endcode
   */
  dp_ber_meter_report_t dp_ber_meter_report (dp_ber_meter_state_t *state,
                                             double esn0_db);

  /**
   * @brief One sentence for a DP_BER_VERDICT_* value, for a message.
   *
   * @param verdict  dp_ber_meter_report_t's @c verdict.
   * @return A static string; an unknown value reads as nothing measured.
   */
  const char *dp_ber_verdict_why (int verdict);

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
   *                  it, with the truth that is installed now.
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
   * @return A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,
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
  dp_rate_interval_t dp_ber_meter_interval (const dp_ber_meter_state_t *state,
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
   * @return A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,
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
   * >>> _ = met.score(rx)
   * >>> r = met.ser()
   * >>> r.errors, r.symbols
   * (12, 736)
   * >>> round(r.lo, 4)                 # assert on lo, never on p_hat
   * 0.0067
   *
   * @endcode
   */
  dp_rate_interval_t dp_ber_meter_ser (const dp_ber_meter_state_t *state);

  /**
   * @brief Gray-coded bit error rate over the scored bits, with its interval.
   *
   * The same exact statistics as ser(), counted over Gray-coded bits rather
   * than symbols, so a QPSK/8PSK symbol error contributes as many bit errors
   * as its Gray labels differ by. Assert on @c lo, never on @c p_hat.
   *
   * @param state  Must be non-NULL.
   * @return A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,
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
   * >>> _ = met.score(rx)
   * >>> r = met.ber()                  # as ser(), but over bits
   * >>> r.errors, r.symbols
   * (24, 1472)
   * >>> round(r.lo, 4)
   * 0.009
   *
   * @endcode
   */
  dp_rate_interval_t dp_ber_meter_ber (const dp_ber_meter_state_t *state);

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
   * >>> met.score(rx.astype(np.complex64))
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
   *         edge and stood at least 3 dB over the runner-up, and the
   *         truth it came from is installed,
   *         else 0 (including before the first align()).
   */
  int    dp_ber_meter_get_align_ok (const dp_ber_meter_state_t *state);
  /**
   * @brief Why there is no alignment to score with.
   *
   * @param state  Must be non-NULL.
   * @return A DP_BER_REFUSAL_* value: the last align()'s, or
   *         #DP_BER_REFUSAL_WRONG_TRUTH while its truth is not installed.
   */
  int    dp_ber_meter_get_align_refusal (const dp_ber_meter_state_t *state);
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
   * The blob holds the envelope header and 32 8-byte fields: the
   * counters, the stored alignment, the length and CRC-32 of the truth it
   * came from, the last window and the last verdict.
   *
   * @param state  Meter (unused: the size is the same for every meter).
   * @return Blob size in bytes.
   */
  size_t dp_ber_meter_state_bytes (const dp_ber_meter_state_t *state);
  /**
   * @brief Serialize the counters, the alignment and the last verdict.
   *
   * Configuration (m, target_errors, conf) and the truth sequence are not
   * included.
   *
   * @param state  Must be non-NULL.
   * @param blob   Destination, at least dp_ber_meter_state_bytes() bytes.
   */
  void   dp_ber_meter_get_state (const dp_ber_meter_state_t *state, void *blob);
  /**
   * @brief Restore the counters, the alignment and the last verdict.
   *
   * Configuration and truth stay as they are on the target. With the same
   * truth installed, before or after this call, it goes on as the meter that
   * was saved would have: score() uses the alignment restored, with no new
   * align(). With none, or another, score() counts nothing and
   * dp_ber_meter_get_align_refusal() says #DP_BER_REFUSAL_WRONG_TRUTH.
   *
   * @param state  Must be non-NULL.
   * @param blob   Blob written by dp_ber_meter_get_state().
   * @return DP_OK on success, or DP_ERR_INVALID when the envelope (magic,
   *         version, endianness, size) does not match or the contents cannot
   *         be: no such verdict or refusal, more errors than symbols or
   *         bits, bits that are not the symbols' at this `m`, or a usable
   *         alignment with no finite phase. The state is then left untouched.
   */
  int    dp_ber_meter_set_state (dp_ber_meter_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* BER_METER_CORE_H */

/**
 * @file despreader_core.h
 * @brief Continuous DSSS despreader — Costas carrier loop + DLL code loop.
 *
 * A complete continuous despreader for a DSSS-BPSK signal: it composes a
 * @ref dp_costas_state_t carrier loop and a @ref dp_dll_state_t code loop on a
 * single shared integrate-and-dump. It wipes the carrier a run at a time, up to
 * the sample that closes the code period (dp_lo_mix_down, the Costas NCO), and
 * feeds each de-rotated sample to the DLL's early/prompt/late correlators
 * (dp_dll_accumulate); per code period it dumps the prompt and updates both
 * loops — the code loop on the early/late envelopes, the carrier loop on the
 * same prompt symbol. `steps()` emits one prompt per period; `bits()`
 * bit-syncs the prompts into hard data bits (a data bit spans
 * `periods_per_bit` code periods).
 *
 * It is seeded by acquisition (the FFT search supplies the coarse carrier
 * frequency + code phase); the loops then track the residual. Set
 * `bn_fll > 0` for FLL-assisted carrier pull-in.
 *
 * Where a stream is split into calls moves the last bits of a prompt, because
 * a run starts at each call. The loops steer on the prompts, so now and then
 * a sample on a period's edge falls in the neighbouring prompt. The same
 * calls give the same bytes, across get_state / set_state too.
 *
 * Lifecycle: `dp_despreader_create -> (steps / bits / reset)* ->
 * dp_despreader_destroy`.
 *
 * @code
 * uint8_t code[127] = { ... };  // one code period, 0/1 chips
 * dp_despreader_state_t *ch = dp_despreader_create(code, 127, 8, 0.0, 0.0,
 *                                       0.05, 0.005, 0.0, 0.707, 0.5, 1);
 * float _Complex sym[64];
 * size_t k = dp_despreader_steps(ch, rx, rx_len, sym, 64);  // prompt per period
 * dp_despreader_destroy(ch);
 * @endcode
 */
#ifndef DP_DESPREADER_CORE_H
#define DP_DESPREADER_CORE_H

#include "doppler/clib_common.h"
#include "doppler/costas/costas_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/lo/lo_core.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_complex.h"
#include "doppler/telemetry/telemetry_core.h"
#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Despreader state.
   *
   * Allocate with dp_despreader_create(). Embeds the carrier (`car`) and code
   * (`code`) loops by value; the despreader owns the copied spreading code and
   * the bit-sync histogram.
   */
  typedef struct
  {
    dp_costas_state_t car;     /**< carrier (Costas/FLL-assisted-PLL) loop.    */
    dp_dll_state_t    code;    /**< code (early/prompt/late DLL) loop.         */
    uint8_t *code_copy;     /**< owned copy of the spreading code.          */
    size_t periods_per_bit; /**< code periods per data bit (>=1).           */
    /* bit-sync (used only when periods_per_bit > 1) */
    size_t   *flip_hist;     /**< prompt sign-flip histogram, length np.     */
    size_t    epoch_count;   /**< code periods processed so far.             */
    size_t    bit_phase;     /**< detected bit boundary (argmax flip_hist).  */
    size_t    epochs_in_bit; /**< periods accumulated in the current bit.    */
    double    bit_acc;       /**< running sum of Re(prompt) over the bit.    */
    int       prev_sign;     /**< previous prompt sign (+1/-1).              */
    int       have_prev;     /**< prev_sign valid.                           */
    dp_tlm_t *tlm_ctx;       /**< telemetry gate: non-NULL when the embedded
                                  loops are attached (dp_despreader_set_telemetry);
                                  the probes live on car.tlm / code.tlm. Not
                                  serialized (field-wise triplet skips it).   */
    dp_tlm_event_t tlm_epoch; /**< A code period closed: both loops'
                                  enable. Not serialized, as tlm_ctx.   */
  } dp_despreader_state_t;

  /**
   * @brief Initialise a despreader in place; BORROWS @p code.
   *
   * The by-value counterpart to dp_despreader_create(): the caller retains
   * ownership of
   * @p code (it is not copied or freed). Seeds the carrier NCO at
   * @p init_norm_freq and the code phase at @p init_chip (the acquisition
   * estimate). The carrier loop's update period is one code period
   * (`code_len * sps` samples).
   *
   * Guarded like dp_despreader_create(), and writing nothing on a refusal:
   * the code loop's arguments go through dp_dll_params_ok() (@p code_len,
   * @p init_chip, @p bn_code, @p zeta, @p spacing, one segment; outside it
   * the loop reads past the code, doppler#2103), the carrier loop's
   * (@p bn_carrier, @p zeta) through dp_loop_filter_params_ok() at one
   * update a symbol (or its gains go NaN, doppler#2112), and @p bn_fll
   * through dp_loop_filter_fll_bn_ok(). The bit-sync histogram, allocated
   * when @p periods_per_bit > 1, is allocated first, so a failure leaves
   * @p ch as it was too.
   *
   * @param ch              State to initialise.  Must be non-NULL.
   * @param code            Spreading code (0/1 chips), one period; borrowed.
   * @param code_len        Code length (chips per period); see above.
   * @param sps             Samples per chip.
   * @param init_norm_freq  Seed carrier frequency, cycles/sample.
   * @param init_chip       Seed code phase, chips.
   * @param bn_carrier      Carrier loop noise bandwidth.
   * @param bn_code         Code loop noise bandwidth.
   * @param bn_fll          Carrier FLL-assist bandwidth (0 = pure PLL).
   * @param zeta            Damping factor for both loops.
   * @param spacing         DLL early/late tap offset, chips.
   * @param periods_per_bit      Code periods per data bit (1 = one bit per
   * period).
   * @return DP_OK; DP_ERR_INVALID for an argument outside the loops' own
   *         domains, or DP_ERR_MEMORY when the bit-sync histogram cannot be
   *         allocated -- either way with nothing written.
   */
  int dp_despreader_init (dp_despreader_state_t *ch, const uint8_t *code,
                        size_t code_len, size_t sps, double init_norm_freq,
                        double init_chip, double bn_carrier, double bn_code,
                        double bn_fll, double zeta, double spacing,
                        size_t periods_per_bit);

  /**
   * @brief Create a continuous DSSS despreader (COPIES @p code).
   *
   * A complete tracking despreader for a continuous DSSS-BPSK stream: it
   * composes a Costas carrier loop and an early/prompt/late DLL code loop over
   * a single shared per-sample integrate-and-dump. Seed it from acquisition
   * (the coarse carrier frequency and code phase) and the loops track the
   * residual; steps() emits one prompt symbol per code period, and bits()
   * bit-syncs those prompts into hard data bits (a data bit spans
   * @p periods_per_bit code periods).
   *
   * @param code             Spreading code (0/1 chips), one period; copied.
   * @param code_len         Code length (chips per period); with the code
   *                         loop's floats, inside dp_dll_params_ok(), or
   *                         create refuses.
   * @param sps              Samples per chip.
   * @param init_norm_freq   Seed carrier frequency, cycles/sample (the
   *                         acquisition estimate).
   * @param init_chip        Seed code phase, chips (the acquisition estimate).
   * @param bn_carrier       Carrier loop noise bandwidth, normalized to the
   *                         code-period (symbol) rate.
   * @param bn_code          Code loop noise bandwidth, normalized to the
   *                         code-period rate. A code Doppler is tracked
   *                         with zero steady-state error whatever its size
   *                         (the integrator holds the rate); only the
   *                         acquisition transient of an unseeded step is
   *                         bounded: its phase peak near (rate step) / wn,
   *                         wn = 8 zeta bn_code / (4 zeta^2 + 1), must stay
   *                         inside the correlation triangle, since the
   *                         discriminator is not periodic. Measured at the
   *                         default 0.005 (wn 0.0094): held to twice wn,
   *                         lost from 2.8, where `delta * code_len` chips
   *                         per period is 7e-5 at 127 chips and 9e-6 at
   *                         1023. Past that, seed the rate or widen
   *                         `bn_code` (see dp_dll_create()).
   * @param bn_fll           Carrier FLL-assist bandwidth (0 = pure PLL);
   *                         set > 0 for FLL-assisted carrier pull-in.
   * @param zeta             Damping factor shared by both second-order loops.
   * @param spacing          DLL early/late correlator tap offset, chips.
   * @param periods_per_bit  Code periods per data bit (1 = one bit per
   *                         period).
   * @return Heap-allocated state, or NULL if @p code is NULL, the code
   *         loop's arguments fail dp_dll_params_ok(), the carrier loop's
   *         (@p bn_carrier, @p zeta) fail dp_loop_filter_params_ok(),
   *         @p bn_fll fails dp_loop_filter_fll_bn_ok() (negative, NaN, or
   *         one whose gain overflows), or on allocation failure.
   * @note Caller must call dp_despreader_destroy() when done.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> rng = np.random.default_rng(3)
   * >>> code = rng.integers(0, 2, 31).astype(np.uint8)   # one code period
   * >>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1
   * >>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit/period
   * >>> syms = np.where(bits == 1, -1.0, 1.0)
   * >>> rx = np.concatenate(
   * ...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
   * >>> d = Despreader(code, sps=4)          # seed a fresh tracking loop
   * >>> data = d.bits(rx)                        # hard data bits, 1/period
   * >>> float(np.mean(data != bits[:data.size]))  # raw: phase 0 is known
   * 0.0
   *
   * @endcode
   */
  dp_despreader_state_t *dp_despreader_create (const uint8_t *code, size_t code_len,
                                         size_t sps, double init_norm_freq,
                                         double init_chip, double bn_carrier,
                                         double bn_code, double bn_fll,
                                         double zeta, double spacing,
                                         size_t periods_per_bit);

  /**
   * @brief Destroy a despreader and release all memory.
   * @param state  May be NULL.
   */
  void dp_despreader_destroy (dp_despreader_state_t *state);

  /**
   * @brief Re-seed both loops to the create-time frequency/phase; keep config.
   *
   * Restores the carrier NCO to @c init_norm_freq and the code phase to
   * @c init_chip, zeroes the loop-filter accumulators and the bit-sync
   * histogram, and clears the lock detectors — the spreading code and every
   * configured bandwidth are preserved. Use it to re-run the same despreader
   * over an independent stream and get a fresh instance's result.
   *
   * @param state  Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> rng = np.random.default_rng(3)
   * >>> code = rng.integers(0, 2, 31).astype(np.uint8)
   * >>> chips = np.where(code & 1, -1.0, 1.0)
   * >>> syms = np.where(rng.integers(0, 2, 40) == 1, -1.0, 1.0)
   * >>> rx = np.concatenate(
   * ...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
   * >>> d = Despreader(code=code, sps=4)
   * >>> first = d.bits(rx)
   * >>> d.reset()                          # re-seed to acquisition
   * >>> np.array_equal(first, d.bits(rx))  # same result as a fresh object
   * True
   *
   * @endcode
   */
  void dp_despreader_reset (dp_despreader_state_t *state);

  /**
   * @brief No fixed cap on steps() output (one prompt per code period, so
   *        never more prompts than input samples).
   * @param state  Despreader state (unused).
   * @return Always 0, meaning "no fixed capacity": size the output to the
   *         input length.
   */
  size_t dp_despreader_steps_max_out (dp_despreader_state_t *state);

  /**
   * @brief Track carrier and code and despread a CF32 block, one prompt symbol
   *        per code period.
   *
   * The continuous kernel: per input sample it wipes the carrier (Costas NCO)
   * and correlates the de-rotated sample against the early/prompt/late code
   * taps (DLL); per code period it dumps the prompt integrate-and-dump, updates
   * the code loop on the early/late envelopes and the carrier loop on the same
   * prompt, and emits that prompt. A partial period is carried in state across
   * calls, so a long stream can be fed in blocks; where it is split moves the
   * last bits of the prompts. Each emitted symbol's sign is the BPSK decision;
   * its phase and magnitude are the soft information.
   *
   * @param state    Must be non-NULL.
   * @param x        Input CF32 samples.
   * @param x_len    Number of input samples.
   * @param out      Output buffer for prompt symbols (>= @p max_out).
   * @param max_out  Capacity of @p out in symbols.
   * @return Number of prompt symbols written into @p out.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> from doppler.mpsk import mpsk_demap
   * >>> rng = np.random.default_rng(3)
   * >>> code = rng.integers(0, 2, 31).astype(np.uint8)  # one code period
   * >>> chips = np.where(code & 1, -1.0, 1.0)            # 0 -> +1, 1 -> -1
   * >>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit / period
   * >>> syms = np.where(bits == 1, -1.0, 1.0)
   * >>> rx = np.concatenate(
   * ...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
   * >>> d = Despreader(code=code, sps=4)
   * >>> prompt = d.steps(rx)                 # one prompt per code period
   * >>> hard = mpsk_demap(prompt, m=2)          # negative is a 1
   * >>> float(np.mean(hard != bits[:hard.size]))   # payload recovered
   * 0.0
   *
   * @endcode
   */
  size_t dp_despreader_steps (dp_despreader_state_t *state, const float _Complex *x,
                           size_t x_len, float _Complex *out, size_t max_out);
  /**
   * @brief No fixed cap on bits() output (at most one bit per code period,
   *        so never more bits than input samples).
   * @param state  Despreader state (unused).
   * @return Always 0, meaning "no fixed capacity": size the output to the
   *         input length.
   */
  size_t dp_despreader_bits_max_out (dp_despreader_state_t *state);

  /**
   * @brief Despread a CF32 block and bit-sync the prompts into hard data bits.
   *
   * The same tracking kernel as dp_despreader_steps(), followed by bit
   * synchronisation: the per-period prompts are coherently summed across each
   * detected bit boundary (a data bit spans @c periods_per_bit code periods)
   * and one hard 0/1 bit is emitted per data bit. The bit boundary is estimated
   * on-line from the prompt sign-flip histogram. The first (partial) bit after
   * create or reset is not emitted; with periods_per_bit == 1 every prompt
   * yields one bit.
   *
   * **Polarity is the library's one rule** (mpsk_core.h, dp_mpsk_bpsk_bit()):
   * bit b is sent as `1 - 2b`, so a bit is 1 when its summed Re(prompt) is
   * NEGATIVE and 0 when it is zero or positive -- the inverse of
   * dp_bin_to_nrz(), and the same decision dp_nrz_to_bin() makes. The
   * carrier loop is a Costas loop, so the decisions are absolute relative to
   * the phase it locks at: a carrier that arrives at phase 0 decodes as sent,
   * one at pi decodes complemented, and a loop pulling in from an unseeded
   * offset may land on either. Resolving that is a sync word's job (see
   * doppler.detection.SyncFinder's `inverted`), not this object's.
   *
   * @param state    Must be non-NULL.
   * @param x        Input CF32 samples.
   * @param x_len    Number of input samples.
   * @param out      Output buffer for hard bits, 0/1 (>= @p max_out).
   * @param max_out  Capacity of @p out in bits.
   * @return Number of data bits written into @p out.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> rng = np.random.default_rng(3)
   * >>> code = rng.integers(0, 2, 31).astype(np.uint8)
   * >>> chips = np.where(code & 1, -1.0, 1.0)
   * >>> bits = rng.integers(0, 2, 40).astype(np.uint8)
   * >>> syms = np.where(bits == 1, -1.0, 1.0)
   * >>> rx = np.concatenate(
   * ...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
   * >>> d = Despreader(code=code, sps=4)
   * >>> data = d.bits(rx)                       # hard data bits
   * >>> float(np.mean(data != bits[:data.size]))  # raw: 1 - 2b at phase 0
   * 0.0
   * >>> d.reset()
   * >>> flipped = d.bits(-rx)                   # the same carrier at pi
   * >>> bool(np.all(flipped == 1 - bits[:flipped.size]))   # complemented
   * True
   *
   * @endcode
   */
  size_t dp_despreader_bits (dp_despreader_state_t *state, const float _Complex *x,
                          size_t x_len, uint8_t *out, size_t max_out);
  /**
   * @brief The carrier loop's tracked frequency, cycles/sample.
   *
   * The Costas loop-filter integrator's frequency (the NCO's frequency
   * word), without the per-symbol proportional phase nudge. Equals
   * @p init_norm_freq before the first code period completes.
   *
   * @param state  Must be non-NULL.
   * @return Carrier frequency estimate, cycles/sample.
   */
  double dp_despreader_get_norm_freq (const dp_despreader_state_t *state);
  /**
   * @brief Re-seed the carrier NCO at @p val (dp_costas_set_norm_freq()).
   *
   * Clears the carrier loop filter and makes @p val the new seed, so a
   * later dp_despreader_reset() returns to @p val rather than to the
   * create-time frequency. The code loop is untouched.
   *
   * @param state  Must be non-NULL.
   * @param val    New carrier frequency, cycles/sample.
   */
  void   dp_despreader_set_norm_freq (dp_despreader_state_t *state, double val);
  /**
   * @brief The code loop's current prompt code phase, chips.
   * @param state  Must be non-NULL.
   * @return The embedded DLL's prompt position within the code period,
   *         in chips (derived from its code NCO on every sample).
   */
  double dp_despreader_get_code_phase (const dp_despreader_state_t *state);
  /** @brief Chips the embedded DLL advances per nominal chip: ~1.0, and its
   *  departure from 1 is the code-rate (clock) offset being tracked.
   *  @param state  Must be non-NULL.
   *  @return The code loop's rate, chips per nominal chip. */
  double dp_despreader_get_code_rate (const dp_despreader_state_t *state);
  /** @brief The embedded Costas loop's lock statistic: the EMA of
   *  |Re P|/|P| over the prompt correlations, 1 when locked. `carrier_locked`
   *  is the de-chattered decision made on it.
   *  @param state  Must be non-NULL.
   *  @return The lock-metric EMA, between 0 and 1. */
  double dp_despreader_get_lock_metric (const dp_despreader_state_t *state);

  /** @brief Carrier lock decision (1 = locked): the embedded Costas loop's
   *         verify-counted detector on its lock-metric EMA (see
   *         dp_costas_configure_lock).
   *  @param state  Must be non-NULL.
   *  @return 1 when the carrier is declared locked, else 0. */
  int dp_despreader_get_carrier_locked (const dp_despreader_state_t *state);

  /** @brief Code lock decision (1 = locked): the embedded DLL's
   *         verify-counted CFAR detector (see dp_dll_configure_lock); live in
   *         composition — the despreader runs the same always-on detector
   *         dp_dll_steps does.
   *  @param state  Must be non-NULL.
   *  @return 1 when the code is declared locked, else 0. */
  int dp_despreader_get_code_locked (const dp_despreader_state_t *state);

  /**
   * @brief Re-tune the embedded carrier loop's lock detector directly.
   *
   * Thin forwarder to dp_costas_configure_lock() on the embedded Costas loop —
   * symmetric with dp_despreader_get_carrier_locked() exposing its state: state
   * is readable, so config should be writable too, rather than forcing a
   * caller who needs this control to drop to raw Dll+Costas composition
   * instead of Despreader. See dp_costas_configure_lock() for the parameter
   * semantics.
   * @param state        Must be non-NULL.
   * @param up_thresh    Declare threshold on the lock-metric EMA.
   * @param down_thresh  Drop threshold (<= up_thresh for level hysteresis).
   * @param n_up         Consecutive above-threshold symbols to declare.
   * @param n_down       Consecutive below-threshold symbols to drop.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)
   * >>> d.configure_carrier_lock(0.9, 0.8, 4, 16)  # tighter declare/drop
   *
   * @endcode
   */
  void dp_despreader_configure_carrier_lock (dp_despreader_state_t *state,
                                          double up_thresh, double down_thresh,
                                          uint32_t n_up, uint32_t n_down);

  /**
   * @brief Re-tune the embedded code loop's lock detector.
   *
   * Thin forwarder to dp_dll_configure_lock() on the embedded DLL — the derived
   * (pfa-style) entry point, matching Despreader's role as the "easy" composed
   * API (Dll's raw escape hatch, dp_dll_configure_lock_raw(), stays a Dll-only
   * control for a caller that composes Dll+Costas directly). See
   * dp_dll_configure_lock() for the parameter semantics.
   * @param state       Must be non-NULL.
   * @param pfa         Per-decision false-alarm probability, in (0, 1).
   * @param n_looks     Non-coherent integration depth N (looks); clamped
   *                    >= 1.
   * @param ref_snr_db  Noise-reference estimator SNR in dB (> 0), or 0 to
   *                    derive from @p n_looks (see dp_dll_configure_lock()).
   * @return DP_OK, or DP_ERR_INVALID when @p pfa is outside (0, 1).
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)
   * >>> d.configure_code_lock(1e-3, 20)
   * >>> d.code_locked
   * False
   * >>> d.configure_code_lock(2.0, 20)
   * Traceback (most recent call last):
   *     ...
   * ValueError: configure_code_lock failed (rc=-4)
   *
   * @endcode
   */
  int dp_despreader_configure_code_lock (dp_despreader_state_t *state, double pfa,
                                      size_t n_looks, double ref_snr_db);

  /**
   * @brief The detected data-bit boundary, in code periods.
   *
   * The argmax of the prompt sign-flip histogram: bits() starts a bit when
   * `epoch_count % periods_per_bit` equals this. Always 0 when
   * periods_per_bit is 1, and 0 before any flip has been seen.
   *
   * @param state  Must be non-NULL.
   * @return Bit phase in `[0, periods_per_bit)`.
   */
  size_t dp_despreader_get_bit_phase (const dp_despreader_state_t *state);
  /**
   * @brief Carrier loop noise bandwidth, normalized to the code-period
   *        (symbol) rate.
   * @param state  Must be non-NULL.
   * @return The bandwidth the Costas loop runs at.
   */
  double dp_despreader_get_bn_carrier (const dp_despreader_state_t *state);
  /** @brief Retune the carrier loop bandwidth, keeping zeta
   *          (dp_costas_set_bn()).
   *  @param state  Must be non-NULL.
   *  @param val    New bandwidth, normalized to the code-period rate.
   *  @return DP_OK; DP_ERR_INVALID, changing nothing, outside the loop
   *          filter's domain (dp_costas_configure()). */
  int    dp_despreader_set_bn_carrier (dp_despreader_state_t *state, double val);
  /**
   * @brief Code loop noise bandwidth, normalized to the code-period rate.
   * @param state  Must be non-NULL.
   * @return The bandwidth the DLL runs at.
   */
  double dp_despreader_get_bn_code (const dp_despreader_state_t *state);
  /** @brief Retune the code loop bandwidth, keeping zeta (dp_dll_set_bn()).
   *  @param state  Must be non-NULL.
   *  @param val    New bandwidth, normalized to the code-period rate.
   *  @return DP_OK; DP_ERR_INVALID, changing nothing, outside the loop
   *          filter's domain (dp_dll_configure()). */
  int    dp_despreader_set_bn_code (dp_despreader_state_t *state, double val);

  /**
   * @brief Attach (or detach) a telemetry context across the despreader.
   * Pure forwarder — the despreader registers no probes of its own: the
   * carrier loop registers "<prefix>.car.lock" / ".e" / ".freq" /
   * ".locked" / ".nco" / ".freq_rate" / ".order" and the code loop
   * registers "<prefix>.code.e" / ".rate" / ".lock" / ".locked" / ".nco" /
   * ".prompt_amp" / ".offset_pwr" / ".early" / ".late" (the ".locked" pair
   * are the
   * loops' verify-counted lockdet decisions, 0/1; ".freq" / ".rate" the
   * filters' integrators and ".nco" their complete commands, see
   * dp_costas_set_telemetry() and dp_dll_set_telemetry()) — sixteen probes,
   * all thinned by @p decim and
   * emitted once per code period (the despreader flushes both loops at
   * its per-period update). A record's `n` is the input sample whose arrival
   * completed the period, whatever blocks the input came in: both loops'
   * probes are on the enable "<prefix>.epoch", numbered from the attach, and
   * from a reset or a restored state on.
   * The two ".locked" flags are recorded when they change, not at every
   * period (dp_tlm_probe_state()).
   * Passing NULL detaches both loops.  Setup
   * path, never hot; the context is borrowed and must outlive the
   * attachment (SPSC rules in dp_tlm/dp_tlm_core.h).
   * @param state  Must be non-NULL.
   * @param tlm    Telemetry context to attach, or NULL to detach.
   * @param prefix Probe-name prefix, e.g. "ch0".
   * @param decim  Emit every decim-th code period; >= 1.
   * @return DP_OK, or DP_ERR_INVALID when the probe table cannot take all
   *         sixteen probes (the attach fails whole; everything detached).
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Despreader
   * >>> from doppler.telemetry import Telemetry
   * >>> tlm = Telemetry(1 << 12)
   * >>> code = (np.arange(31) % 2).astype(np.uint8)
   * >>> ch = Despreader(code=code, sps=4)
   * >>> ch.set_telemetry(tlm, "ch0")
   * >>> names = sorted(tlm.probe_names)
   * >>> names[:7]
   * ['ch0.car.e', 'ch0.car.freq', 'ch0.car.freq_rate', 'ch0.car.lock', 'ch0.car.locked', 'ch0.car.nco', 'ch0.car.order']
   * >>> names[7:]
   * ['ch0.code.e', 'ch0.code.early', 'ch0.code.late', 'ch0.code.lock', 'ch0.code.locked', 'ch0.code.nco', 'ch0.code.offset_pwr', 'ch0.code.prompt_amp', 'ch0.code.rate']
   * >>> chips = 1.0 - 2.0 * (np.arange(31) % 2)
   * >>> x = np.tile(np.repeat(chips, 4), 40).astype(np.complex64)
   * >>> _ = ch.steps(x)
   * >>> recs = tlm.read_dict()   # of a value, one per code period
   * >>> len(recs["ch0.car.e"]), len(recs["ch0.code.e"])
   * (39, 39)
   * >>> len(recs["ch0.code.locked"])   # of a flag, its first and each change
   * 1
   *
   * @endcode
   */
  int dp_despreader_set_telemetry (dp_despreader_state_t *state, dp_tlm_t *tlm,
                                const char *prefix, uint32_t decim);

  /**
   * @brief dp_despreader_set_telemetry() for a despreader inside another
   *        object: its probes go on an enable that object registered.
   *
   * See dp_dll_set_telemetry_on(), which it is the same as.
   *
   * @param state  Must be non-NULL.
   * @param tlm    Telemetry context to attach, or NULL to detach.
   * @param prefix Probe-name prefix, as there.
   * @param decim  Emit every decim-th code period; >= 1.
   * @param enable The composer's enable, 0 for the block's, or DP_TLM_OWN
   *               for what dp_despreader_set_telemetry() does.
   * @return As dp_despreader_set_telemetry(); also DP_ERR_INVALID on an
   *         enable the context never issued.
   */
  int dp_despreader_set_telemetry_on (dp_despreader_state_t *state,
                                      dp_tlm_t *tlm, const char *prefix,
                                      uint32_t decim, int enable);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * composition: costas + dll children + running bit-sync histogram/state;
 * the owned code copy is restored by create. */
/** FourCC type tag ("DSPR") stamped in a despreader state blob. */
#define DP_DESPREADER_STATE_MAGIC DP_FOURCC ('D', 'S', 'P', 'R')
/** Layout version of the despreader state blob; a mismatch is rejected. */
#define DP_DESPREADER_STATE_VERSION 7u /* v7: LockDet's stated rates (#4046); v6: dll child grew (window sum,     \
                                        the rate table, the last look's    \
                                        terms, DLL v16-v18); v5: dll child \
                                        grew (output level, #2495); v4:    \
                                        costas child grew (lockdet rule) */
  /**
   * @brief Byte size of the state blob.
   * @param state  Must be non-NULL.
   * @return Header + the Costas and DLL child blobs + the bit-sync
   *         histogram (periods_per_bit entries when periods_per_bit > 1)
   *         + the bit-sync scalars.
   */
  size_t dp_despreader_state_bytes (const dp_despreader_state_t *state);
  /**
   * @brief Serialize both loops and the running bit-sync state into
   *        @p blob. The code copy and telemetry attachment do not travel.
   * @param state  Must be non-NULL.
   * @param blob   Destination; at least dp_despreader_state_bytes() bytes.
   */
  void   dp_despreader_get_state (const dp_despreader_state_t *state, void *blob);
  /**
   * @brief Restore state written by dp_despreader_get_state().
   * @param state  Must be non-NULL; built with the same code and
   *               periods_per_bit as the writer.
   * @param blob   Source blob of dp_despreader_state_bytes() bytes.
   * @return DP_OK, or DP_ERR_INVALID if the envelope or a child blob is
   *         rejected.
   */
  int    dp_despreader_set_state (dp_despreader_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DESPREADER_CORE_H */

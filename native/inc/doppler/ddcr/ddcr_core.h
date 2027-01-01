/**
 * @file ddcr_core.h
 * @brief Real-input Digital Down-Converter — halfband R2C + LO + cascade.
 *
 * The real-input twin of ddc/ddc_core.h's Ddc: identical from the LO onwards,
 * behind a real-to-complex front end.
 *
 * ```
 * float in (fs_in)  →  halfband R2C (2:1, embedded fs/4 shift)
 *                   →  LO mix at intermediate rate (fs_in/2)
 *                   →  RateConverter  →  CF32 out (fs_out)
 * ```
 *
 * norm_freq:  Fine NCO frequency at the INTERMEDIATE rate (fs_in/2).
 *             To tune a real tone at f_carrier (input normalised) to DC:
 *             set norm_freq = -(2*f_carrier + 0.5).
 *             Total output rate: fs_out = rate * fs_in  (rate < 0.5).
 *
 * The halfband R2C step has an fs/4 frequency shift baked in at zero extra
 * multiplications — the +/-1/0 coefficients multiply for free — and everything
 * after it (the fine LO and the whole cascade) runs at fs_in/2.
 *
 * What that is worth, measured rather than assumed: for the FRONT END alone,
 * against Ddc fed the same stream promoted to complex, essentially nothing —
 * 1.04x to 1.40x end to end at total rates 0.25/0.125/0.0625, and 0.74x to
 * 1.13x once the real->complex promote is charged to Ddc, with the ratio
 * wandering by block size the way a memory-bound measurement does. The free
 * coefficients are real; multiplies are simply not what this path pays for.
 *
 * Where the half rate DOES pay is a whole receiver, because it halves the
 * sample rate ahead of the polyphase matched filter: MpskReceiverR against
 * MpskReceiver on the same stream measures 1.13x at sps=20/m_out=8, 1.50x at
 * sps=32/m_out=8 and 1.69x at sps=64/m_out=8. It rises toward 2x with sps
 * (more of the total cost is then pre-MF) but cannot reach it, since both
 * paths fire the same m_out terminal dot products per symbol and those
 * dominate at low sps. Choose DdcR because your input IS real, not for a
 * factor of two.
 *
 * Like Ddc it has a matched *flavor* (dp_ddcr_create_matched, Python
 * `MatchedDdcr`) that puts the pulse on the cascade's terminal stage, and the
 * same two control ports — see ddc/ddc_core.h's file header for what the
 * ports are and why they are duals.
 *
 * @code
 * // Tune a real tone at +0.1*fs to DC, decimate by 4
 * // norm_freq at intermediate rate: -(2 * 0.1 + 0.5) = -0.7
 * dp_ddcr_state_t *ddcr = dp_ddcr_create(-0.7, 0.25, 0);
 * float _Complex out[4096];
 * size_t m = dp_ddcr_execute(ddcr, real_in, 1024, out, 4096);
 * dp_ddcr_destroy(ddcr);
 * @endcode
 */
#ifndef DP_DDCR_CORE_H
#define DP_DDCR_CORE_H

#include "doppler/dp_complex.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "doppler/lo/lo_core.h"
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/hbdecim/hbdecim_r2c_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/fir/fir_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/agc/agc_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief DdcR state — the real-to-complex front end, an LO and a cascade.
   *
   * Do not initialise directly; use dp_ddcr_create() or dp_ddcr_create_matched().
   */
  typedef struct dp_ddcr_state
  {
    dp_hbdecim_r2c_state_t *r2c; /**< 2:1 real->complex, fs/4 shift baked in */
    dp_lo_state_t            *lo;   /**< fine tune, at the intermediate rate    */
    dp_RateConverter_state_t *rc;   /**< the cascade, running at 2*rate         */
    double                 rate; /**< total fs_out / fs_in                   */
    /** As dp_ddc_state_t::narrow_pulse — a rectangular pulse too narrow to be
     *  worth much, surfaced by the binding as a construction UserWarning. */
    bool narrow_pulse;
    /** Scratch, not state: the halfband output and the mixed block, grown
     *  on demand to the largest block seen and kept, so a warm execute()
     *  allocates nothing (doppler#2650). Freed in dp_ddcr_destroy(). */
    float _Complex *scratch;
    size_t          scratch_cap; /**< Capacity of `scratch`, samples. */
    size_t consumed; /**< The last call's length, 1 for a push: what
                          dp_ddcr_consumed() answers unless the cascade
                          lost some of it. Not in the blob: it describes a
                          call, not the signal. */
  } dp_ddcr_state_t;

  /**
   * @brief Create a real-input Digital Down-Converter (Architecture D2).
   * The signal chain is: halfband R2C (2:1, bakes in +fs/4 shift) ->
   * fine LO mix at the intermediate rate (fs_in/2) -> RateConverter ->
   * CF32 output.  The halfband stage uses +-1/0 coefficients (no
   * multiplications) and puts the fine LO and the cascade at fs_in/2.  That
   * is worth ~1.1-1.7x in a whole receiver (it halves the rate ahead of the
   * polyphase matched filter, so the gain grows with samples/symbol) and
   * close to nothing for the front end alone -- see the file header for the
   * measurements.  Use it because the input IS real.
   *
   * @param norm_freq  Fine NCO frequency at the intermediate rate
   *                   (fs_in/2, cycles/sample).  To tune a real tone at
   *                   normalised input frequency f_c to DC, set
   *                   norm_freq = -(2*f_c + 0.5).
   * @param rate       Total output/input rate.  Must be in (0, 0.5)
   *                   because the halfband pre-decimates by 2.
   * @param compensate As dp_ddc_create(): non-zero appends the cascade's
   *                   CIC droop compensator after a CIC stage, which
   *                   flattens a CIC plan's channel (at most 0.20 dB to
   *                   0.25 fs_out; the band is in dp_ciccompmf()); a plan
   *                   with no CIC is unchanged.  It adds its centre to
   *                   dp_ddcr_get_group_delay().  Python defaults it to 0.
   * @return Non-NULL on success, NULL on OOM or invalid args.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
   * >>> ddcr.norm_freq
   * -0.7
   * >>> ddcr.rate
   * 0.25
   * >>> Ddcr(norm_freq=-0.7, rate=1 / 64, compensate=1).stages
   * ['HalfbandDecimatorR2C', 'CIC(32)+FIR']
   * @endcode
   */
  dp_ddcr_state_t *dp_ddcr_create (double norm_freq, double rate,
                                   int compensate);

  /**
   * @brief Create a real-input DDC whose terminal stage IS a matched filter.
   *
   * The matched flavor of DdcR (Python: `MatchedDdcr`), and identical to
   * dp_ddc_create_matched() from the LO onwards — the halfband R2C front end is
   * a fixed 2:1 integer stage, so the pulse still lands on the cascade's
   * terminal stage and both control ports mean exactly what they mean there.
   *
   * Note the rate arithmetic the halfband imposes: the cascade behind it runs
   * at `2*rate`, and this function does that on the caller's behalf, so a
   * caller wanting `m` outputs per symbol still passes the TOTAL
   * `rate = m/sps`.  `pulse_sps` is in **output** samples, so the front end
   * does not affect it.
   *
   * @param norm_freq  Fine NCO frequency at the INTERMEDIATE rate (fs_in/2) —
   *                   the same reference dp_ddcr_create() uses.
   * @param rate       Total output/input rate; must be in (0, 0.5).
   * @param pulse      DP_RC_PULSE_RRC / DP_RC_PULSE_IANDD (DP_RC_PULSE_NONE is
   *                   invalid here — use dp_ddcr_create()).
   * @param beta       RRC roll-off in `[0, 1]` (ignored for the rectangle).
   * @param span       One-sided RRC span in symbols (ignored for the
   *                   rectangle).
   * @param pulse_sps  The pulse's period in **output** samples.
   * @param num_phases Terminal-stage arms; a power of two.
   * @return Non-NULL on success, NULL on a bad parameter or OOM.
   *
   * @code
   * >>> from doppler.ddc import MatchedDdcr
   * >>> rx = MatchedDdcr(norm_freq=-0.6875, rate=2 / 16, pulse="rrc")
   * >>> rx.rate
   * 0.125
   * @endcode
   */
  dp_ddcr_state_t *dp_ddcr_create_matched (double norm_freq, double rate, int pulse,
                                     double beta, size_t span,
                                     double pulse_sps, size_t num_phases);

  /**
   * @brief dp_ddcr_create_matched(), with the terminal stage's arm kind
   *        chosen.
   *
   * The arm kind passes straight through to
   * dp_RateConverter_create_matched_scaled(), and that function's
   * documentation holds here unchanged. DP_RC_ARM_SAMPLED is what
   * dp_ddcr_create_matched() builds, and Gardner and the DTTL read these
   * arms. DP_RC_ARM_SYMBOL and DP_RC_ARM_UNIT_NOISE build the optimum arms
   * with the derivative tables beside them, which a derivative-bank timing
   * detector reads through dp_ddcr_execute_ctrl_push_pair()
   * (docs/design/ratesync-timing.md, 9.1). The real-input twin of
   * dp_ddc_create_matched_scaled().
   *
   * @param norm_freq  As dp_ddcr_create_matched().
   * @param rate       As dp_ddcr_create_matched().
   * @param pulse      As dp_ddcr_create_matched().
   * @param beta       As dp_ddcr_create_matched().
   * @param span       As dp_ddcr_create_matched().
   * @param pulse_sps  As dp_ddcr_create_matched().
   * @param num_phases As dp_ddcr_create_matched().
   * @param arms       DP_RC_ARM_SAMPLED, DP_RC_ARM_SYMBOL or
   *   DP_RC_ARM_UNIT_NOISE.
   * @return As dp_ddcr_create_matched(), and NULL for an @p arms that
   *         is none of the three.
   */
  dp_ddcr_state_t *dp_ddcr_create_matched_scaled (
      double norm_freq, double rate, int pulse, double beta, size_t span,
      double pulse_sps, size_t num_phases, int arms);

  /**
   * @brief Free all resources held by a DDCR instance.
   * Releases the halfband, RateConverter, and LO substructures, then
   * the struct itself.  Passing NULL is a no-op.
   *
   * @param s  DDCR to free, or NULL.  Invalid after the call.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)
   * >>> ddcr.close()   # releases C memory immediately
   * @endcode
   */
  void dp_ddcr_destroy (dp_ddcr_state_t *s);

  /**
   * @brief Zero halfband filter history, LO phase, and resampler history.
   * After reset, the next execute call reproduces the output of the
   * first call after create, enabling repeatable block-by-block tests.
   * The tuning (norm_freq) and rate are kept; the CIC clip flag reported by
   * dp_ddcr_get_clipped() is cleared with the cascade.
   *
   * @param s  Must be non-NULL.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> import numpy as np
   * >>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)
   * >>> x = np.ones(64, dtype=np.float32)
   * >>> out = np.empty(64, dtype=np.complex64)
   * >>> y1 = ddcr.execute(x, out).copy()
   * >>> ddcr.reset()
   * >>> y2 = ddcr.execute(x, out)
   * >>> bool(np.array_equal(y1, y2))
   * True
   * @endcode
   */
  void dp_ddcr_reset (dp_ddcr_state_t *s);

  /* ── Serializable state — the elastic / pure-transducer face ───────────────
   *
   * Composes the leaf serializers of the whole chain (hbdecim_r2c -> LO ->
   * RateConverter) into one flat POD, so a fresh DDCR built from the same
   * (norm_freq, rate) descriptor resumes a stream bit-exactly on any
   * thread/process/pod.  Standard bytes interface (see dp_state.h): the blob is
   * `[dp_state_hdr_t][dp_ddcr_extra_t][r2c][lo][rc]`, each child a
   * self-contained sub-blob with its own envelope.  `rate` is the layout key.
   * */

  /** @brief DDCR-level payload that follows the state envelope: the one
   *  config value the blob layout depends on, checked on restore. */
  typedef struct
  {
    double rate; /**< Total rate; must equal the engine's (layout key). */
  } dp_ddcr_extra_t;

  /** @brief Magic tag ("DDCR") stamped in a DDCR state blob's envelope. */
#define DP_DDCR_STATE_MAGIC DP_FOURCC ('D', 'D', 'C', 'R')
  /** @brief Layout version of the DDCR state blob; bumped on any change. */
#define DP_DDCR_STATE_VERSION 1u

  /**
   * @brief Byte size of @p s's state blob (envelope + extra + chain).
   * @param s  Must be non-NULL.
   * @return Bytes the caller must provide to dp_ddcr_get_state(); fixed for
   *         a given (rate, pulse) configuration.
   */
  size_t dp_ddcr_state_bytes (const dp_ddcr_state_t *s);
  /**
   * @brief Serialize @p s's full-chain state into @p blob.
   * @param s     Must be non-NULL; not modified.
   * @param blob  Caller-owned buffer of at least dp_ddcr_state_bytes(s)
   *              bytes.
   */
  void dp_ddcr_get_state (const dp_ddcr_state_t *s, void *blob);
  /**
   * @brief Restore full-chain state from @p blob into @p s.
   *
   * Children are restored in chain order (halfband, LO, cascade), each
   * validating its own sub-envelope; a child that rejects aborts the
   * restore with DP_ERR_INVALID, leaving any earlier children already
   * restored.
   *
   * @param s     Must be non-NULL; built with the same descriptor as the
   *              engine that produced @p blob.
   * @param blob  A blob from dp_ddcr_get_state(), of dp_ddcr_state_bytes(s)
   *              bytes.
   * @return DP_OK, or DP_ERR_INVALID if the envelope/rate disagree with @p s
   *         (rebuild the engine from the matching descriptor first).
   */
  int dp_ddcr_set_state (dp_ddcr_state_t *s, const void *blob);

  /**
   * @brief Pure run: inject @p state_in, process @p in, export @p state_out —
   *        `(state_in, input) -> (state_out, output)` over an engine treated as
   *        immutable config.  Either state may be NULL (NULL in = use current;
   *        NULL out = discard).  @p state_in / @p state_out may alias.
   *
   * @param s          Must be non-NULL.
   * @param state_in   Blob to restore before processing, or NULL to keep the
   *                   current state.
   * @param state_out  Buffer of dp_ddcr_state_bytes(s) bytes that receives
   *                   the state after processing, or NULL.
   * @param in         Real float32 input block.
   * @param n_in       Number of input samples.
   * @param out        CF32 output buffer.
   * @param max_out    Capacity of @p out in samples.
   * @return Number of CF32 output samples written; 0 (with nothing processed
   *         and @p state_out untouched) if @p state_in is rejected.
   */
  size_t dp_ddcr_run (dp_ddcr_state_t *s, const void *state_in, void *state_out,
                   const float *in, size_t n_in, float _Complex *out,
                   size_t max_out);

  /**
   * @brief Return the current fine NCO normalised frequency at the
   * intermediate rate (fs_in/2, cycles/sample).
   *
   * @param s  Must be non-NULL.
   * @return The LO's norm_freq as last set by create or
   *         dp_ddcr_set_norm_freq(); excludes any per-call freq_ctrl.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
   * >>> ddcr.norm_freq
   * -0.7
   * @endcode
   */
  double dp_ddcr_get_norm_freq (const dp_ddcr_state_t *s);

  /**
   * @brief Retune the fine NCO without resetting halfband or resampler
   * history.  Updates the LO phase increment only; state is preserved
   * for seamless tuning across block boundaries.
   *
   * @param s         Must be non-NULL.
   * @param norm_freq New frequency at the intermediate rate (fs_in/2).
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
   * >>> ddcr.norm_freq = -0.5
   * >>> ddcr.norm_freq
   * -0.5
   * @endcode
   */
  void dp_ddcr_set_norm_freq (dp_ddcr_state_t *s, double norm_freq);

  /**
   * @brief Return the total configured rate (fs_out / fs_in, read-only).
   * This is the end-to-end ratio from ADC input to CF32 output.  Change
   * it by destroying and recreating the DDCR.
   *
   * @param s  Must be non-NULL.
   * @return The rate passed to create, in (0, 0.5).
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)
   * >>> ddcr.rate
   * 0.25
   * @endcode
   */
  double dp_ddcr_get_rate (const dp_ddcr_state_t *s);

  /**
   * @brief The DDCR's group delay, in its INPUT samples.
   *
   * Output `k` carries the input at index `k / rate - group_delay`, both
   * counted from create or the last reset, across every execute call.  It
   * is the R2C halfband's delay (dp_hbdecim_r2c_get_group_delay(), at the
   * input rate) plus twice the cascade's (dp_RateConverter_get_group_delay(),
   * at the halfband's output rate, where each sample is two inputs); the
   * LO delays nothing.  With `compensate` it includes the compensator's
   * centre.  On the matched flavor it is the figure with no control
   * applied.
   *
   * @param s  Must be non-NULL.
   * @return The group delay in input samples.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> Ddcr(norm_freq=-0.7, rate=0.25).group_delay
   * 54.0
   * >>> Ddcr(norm_freq=-0.7, rate=1 / 64, compensate=1).group_delay
   * 272.0
   * @endcode
   */
  double dp_ddcr_get_group_delay (const dp_ddcr_state_t *s);

  /**
   * @brief Number of stages, the R2C halfband first (backs `stages`).
   * @param s  Must be non-NULL.
   * @return 1 + dp_RateConverter_num_stages() of the cascade.
   */
  size_t dp_ddcr_num_stages (const dp_ddcr_state_t *s);

  /**
   * @brief Label of stage @p i: `HalfbandDecimatorR2C`, then the cascade's
   *        labels (dp_RateConverter_stages_value()).
   * @param s  Must be non-NULL.
   * @param i  Stage index in `[0, dp_ddcr_num_stages(s))`.
   * @return The label; NULL if @p i is out of range.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> Ddcr(norm_freq=-0.7, rate=0.25).stages
   * ['HalfbandDecimatorR2C', 'HalfbandDecimator']
   * @endcode
   */
  const char *dp_ddcr_stages_value (const dp_ddcr_state_t *s, size_t i);

  /**
   * @brief Process a block of real float32 samples through the full
   * DDCR signal chain: halfband R2C → LO mix → RateConverter → CF32.
   * The halfband decimates by 2 and applies a built-in +fs/4 frequency
   * shift; the fine NCO then completes the tuning.  State is maintained
   * across calls for contiguous streaming.  Output length ≈ n_in * rate
   * (±1 from polyphase indexing).  A real tone at input normalised
   * frequency f_c has amplitude 0.5 in the baseband output (one-sided
   * spectrum), consistent with analytic signal theory.
   *
   * Uses a scratch buffer kept in the state (about n_in complex samples),
   * grown when a block is larger than any before it. The growth aborts on
   * out-of-memory, as every library allocation does (dp_xrealloc()), so a
   * return of 0 always means "no output yet", never a failure.
   *
   * @param s        Must be non-NULL.
   * @param in       Real float32 input block.
   * @param n_in     Number of input samples (C-only, hidden from Python).
   * @param out      CF32 output buffer (C-only, hidden from Python).
   * @param max_out  Output buffer capacity (C-only, hidden from Python).
   * @return Number of output samples written (C-only); 0 for n_in == 0.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> import numpy as np
   * >>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
   * >>> t = np.arange(4096)
   * >>> x = np.cos(2 * np.pi * 0.1 * t).astype(np.float32)
   * >>> out = np.empty(len(x), dtype=np.complex64)
   * >>> y = ddcr.execute(x, out)
   * >>> y.shape
   * (1024,)
   * >>> y.dtype
   * dtype('complex64')
   * >>> round(float(abs(y[500])), 2)   # analytic signal of a unit cosine
   * 1.0
   * @endcode
   */
  size_t dp_ddcr_execute (dp_ddcr_state_t *s, const float *in, size_t n_in,
                       float _Complex *out, size_t max_out);

  /** @brief Maximum output samples one execute() of x_len inputs can produce.
   *
   *  What the cascade answers for the halfband's half of the block,
   *  dp_RateConverter_execute_max_out(). It can be more than the block: one
   *  sample can complete a CIC's sum, and a resampler behind it then gives
   *  two. A buffer sized once serves every block up to that length. On a
   *  matched Ddcr, ask again after a steered call: it can leave a sample
   *  whose output the next block gives.
   *  @param s      Must be non-NULL.
   *  @param x_len  Real input samples the matching execute() call sees.
   *  @return Room for that call's output, in samples; 0 for 0. */
  size_t dp_ddcr_execute_max_out (dp_ddcr_state_t *s, size_t x_len);
  /**
   * @brief Whether the last call took all it was given.
   *
   * Answers for the last dp_ddcr_execute() or dp_ddcr_execute_ctrl(), and for
   * the last push, in any form, whose length is 1, as
   * dp_RateConverter_consumed() does. A sample the halfband holds for its pair
   * is taken, also with no room. 0 means that input or outputs were lost:
   * call dp_ddcr_reset() before going on. Until then this can stay 0. An
   * empty block answers its length, 0.
   *
   * @param s  Must be non-NULL.
   * @return The block's length, 1 for a push, when nothing was lost, else 0.
   */
  size_t dp_ddcr_consumed (const dp_ddcr_state_t *s);
  /** @brief Output samples dp_ddcr_execute_ctrl() needs room for to take a
   *         whole block: more than it takes in, when the control asks for it.
   *  It serves every block up to that length at this control. On a matched
   *  Ddcr, ask again after a call with another control: it can leave a sample
   *  whose output the next block gives.
   *  @param s          Must be non-NULL.
   *  @param x_len      Real input samples of the block.
   *  @param rate_ctrl  The rate deviation it gets.
   *  @return Output capacity in samples; 0 for an empty block. */
  size_t dp_ddcr_execute_ctrl_max_out (dp_ddcr_state_t *s, size_t x_len,
                                    double rate_ctrl);
  /** @brief Output-buffer size for ONE pushed input.
   *  @param s          Must be non-NULL.
   *  @param rate_ctrl  The rate deviation it gets.
   *  @return Output capacity in samples. */
  size_t dp_ddcr_execute_ctrl_push_max_out (dp_ddcr_state_t *s,
                                         double rate_ctrl);

  /**
   * @brief Process a real block, steering both control ports.
   *
   * The control-port form of dp_ddcr_execute(); see dp_ddc_execute_ctrl() for the
   * semantics, which are identical except for where the LO lives.
   *
   * @param s         Must be non-NULL.
   * @param x         Real float32 input block.
   * @param n_in      Number of input samples.
   * @param rate_ctrl Rate deviation added to the terminal Resampler stage's
   *                  rate (referenced to the terminal, post-decimation rate).
   * @param freq_ctrl Frequency deviation added to the fine LO, in
   *                  cycles/sample at the INTERMEDIATE rate (fs_in/2) — the
   *                  halfband has already decimated by two by the time the
   *                  mix happens, so a discriminator working in cycles per
   *                  ADC sample must be doubled before it lands here.
   * @param out       CF32 output buffer.
   * @param max_out   Capacity of @p out in samples.
   * @return Number of output samples written.
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> import numpy as np
   * >>> ddcr = Ddcr(norm_freq=-0.5, rate=0.25)  # LO 0.2 short of tune
   * >>> t = np.arange(4096)
   * >>> x = np.cos(2 * np.pi * 0.1 * t).astype(np.float32)
   * >>> y = ddcr.execute_ctrl(x, 0.0, -0.2)     # ctrl completes the tune
   * >>> y.shape
   * (1024,)
   * >>> round(float(abs(y[100:].mean())), 2)    # real tone -> DC, amp 1.0
   * 1.0
   *
   * @endcode
   */
  size_t dp_ddcr_execute_ctrl (dp_ddcr_state_t *s, const float *x, size_t n_in,
                            double rate_ctrl, double freq_ctrl,
                            float _Complex *out, size_t max_out);

  /**
   * @brief Push ONE real input sample; emit whatever outputs it completes.
   *
   * The per-input streaming form of dp_ddcr_execute_ctrl(), for a closed loop.
   * The halfband consumes two inputs per intermediate sample, so every other
   * push does no mixing and emits nothing at all — the LO advances (and its
   * control is applied) once per *intermediate* sample, which is the rate the
   * LO runs at.
   *
   * @param s         Must be non-NULL.
   * @param x         One real float32 input sample.
   * @param rate_ctrl Rate deviation for this input (terminal-stage rate).
   * @param freq_ctrl Frequency deviation, cycles/sample at fs_in/2.
   * @param out       Output buffer for any emitted samples.
   * @param max_out   Capacity of @p out.
   * @return Number of outputs written (0, 1, or more).
   *
   * @code
   * >>> from doppler.ddc import Ddcr
   * >>> import numpy as np
   * >>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
   * >>> x = np.cos(2 * np.pi * 0.1 * np.arange(128)).astype(np.float32)
   * >>> outs = [ddcr.execute_ctrl_push(float(s), 0.0, 0.0) for s in x]
   * >>> int(sum(len(o) for o in outs))  # 128 real inputs, rate 1/4 -> 32
   * 32
   * >>> [len(o) for o in outs[:4]]      # halfband: 0 until a strobe
   * [0, 0, 0, 1]
   *
   * @endcode
   */
  size_t dp_ddcr_execute_ctrl_push (dp_ddcr_state_t *s, float x, double rate_ctrl,
                                 double freq_ctrl, float _Complex *out,
                                 size_t max_out);

  /**
   * @brief dp_ddcr_execute_ctrl_push() that also hands back the post-LO sample.
   *
   * The real-input twin of dp_ddc_execute_ctrl_push_tap(); see that function for
   * why the tap exists (a carrier discriminator's unambiguous range is set by
   * the rate it updates at, so a caller may want the widest, least-filtered
   * stream rather than the cleanest one).
   *
   * The one difference is that this front end does NOT mix every input: the
   * 2:1 halfband consumes two real inputs per intermediate sample, so @p n_lo
   * comes back 0 on every other push and @p lo_out is untouched. The tapped
   * stream therefore runs at `fs_in/2`, the LO's own rate — half as fast as
   * the complex twin's for the same nominal `sps`, which halves this tap's
   * frequency range in input-referred terms exactly as it halves everything
   * else the LO sees.
   *
   * @param s         Must be non-NULL.
   * @param x         One real float32 input sample.
   * @param rate_ctrl Rate deviation for this input (terminal-stage rate).
   * @param freq_ctrl Frequency deviation, cycles/sample at fs_in/2.
   * @param out       Output buffer for any emitted outputs.
   * @param max_out   Capacity of @p out.
   * @param lo_out    Receives the post-LO, pre-cascade sample when @p n_lo
   *                  comes back 1. May be NULL.
   * @param n_lo      Receives 1 when the halfband fired for this input and the
   *                  LO stepped, 0 otherwise. May be NULL.
   * @return Number of terminal outputs written (0, 1, or more).
   */
  size_t dp_ddcr_execute_ctrl_push_tap (dp_ddcr_state_t *s, float x,
                                     double rate_ctrl, double freq_ctrl,
                                     float _Complex *out, size_t max_out,
                                     float _Complex *lo_out, int *n_lo);

  /**
   * @brief dp_ddcr_execute_ctrl_push_tap(), plus the MFR-INPUT tap.
   *
   * The real-input twin of dp_ddc_execute_ctrl_push_tap2(). @p pre_out receives
   * the cascade's output after every integer stage and after the AGC but
   * ahead of the terminal matched filter — the node an NDA carrier
   * discriminator can read with no symbol timing. Its rate is
   * dp_ddcr_get_bank_sps() samples per symbol.
   *
   * The halfband gates the whole call: on the inputs it swallows there is no
   * LO step and no cascade push, so @p n_lo and @p n_pre both come back 0.
   *
   * @param s         Must be non-NULL.
   * @param x          One real input sample.
   * @param rate_ctrl  Rate deviation for this input (terminal-stage rate).
   * @param freq_ctrl  Frequency deviation, cycles/sample at the LO's own
   *                   (halved) intermediate rate.
   * @param out        Output buffer for any emitted outputs.
   * @param max_out    Capacity of @p out.
   * @param lo_out     Receives the post-LO, pre-cascade sample when @p n_lo
   *                   comes back 1. May be NULL.
   * @param n_lo       Receives 1 when the halfband emitted and the LO
   *                   stepped, else 0. May be NULL.
   * @param pre_out    Receives the MFR-input sample; may be NULL.
   * @param n_pre      Receives 1 if @p pre_out was written, else 0; may be
   *                   NULL.
   * @return Number of terminal outputs written.
   */
  size_t dp_ddcr_execute_ctrl_push_tap2 (dp_ddcr_state_t *s, float x,
                                      double rate_ctrl, double freq_ctrl,
                                      float _Complex *out, size_t max_out,
                                      float _Complex *lo_out, int *n_lo,
                                      float _Complex *pre_out, int *n_pre);

  /**
   * @brief dp_ddcr_execute_ctrl_push_tap2(), also returning each output's
   *        derivative-bank value, its arm and the factor to the unit-noise
   *        arm.
   *
   * The front end ahead of the cascade is the tap call's, verbatim: one
   * body serves both. The cascade's part is
   * dp_RateConverter_execute_ctrl_push_pair(). @p out is bit for bit the
   * tap call's output, and @p dout, @p arm and @p cu are as that call
   * documents. A derivative-bank detector forms `Re{ conj(cu y) dy }`
   * from them and holds no table of its own. A front end with no
   * derivative table (dp_ddcr_has_derivative() is 0) writes 0 to @p dout
   * and @p cu. The real-input twin of dp_ddc_execute_ctrl_push_pair().
   * On a push the halfband swallows, it writes nothing and returns 0.
   *
   * @param s         Must be non-NULL.
   * @param x         One input sample.
   * @param rate_ctrl As dp_ddcr_execute_ctrl_push_tap2().
   * @param freq_ctrl As dp_ddcr_execute_ctrl_push_tap2().
   * @param out       Terminal outputs.
   * @param dout      Derivative-bank values, parallel to @p out. Non-NULL.
   * @param arm       Arm indices, parallel to @p out. Non-NULL.
   * @param cu        Factors to the unit-noise arm, parallel to @p out.
   *                  Non-NULL.
   * @param max_out   Capacity of @p out, @p dout, @p arm and @p cu.
   * @param lo_out    As dp_ddcr_execute_ctrl_push_tap2(); may be NULL.
   * @param n_lo      As dp_ddcr_execute_ctrl_push_tap2(); may be NULL.
   * @param pre_out   As dp_ddcr_execute_ctrl_push_tap2(); may be NULL.
   * @param n_pre     As dp_ddcr_execute_ctrl_push_tap2(); may be NULL.
   * @return Number of terminal outputs written.
   */
  size_t dp_ddcr_execute_ctrl_push_pair (
      dp_ddcr_state_t *s, float x, double rate_ctrl, double freq_ctrl,
      float _Complex *out, float _Complex *dout, uint32_t *arm, double *cu,
      size_t max_out, float _Complex *lo_out, int *n_lo,
      float _Complex *pre_out, int *n_pre);

  /**
   * @brief Whether the cascade carries the derivative bank
   *        dp_ddcr_execute_ctrl_push_pair() reads.
   *
   * Forwarded from dp_RateConverter_has_derivative(). A derivative-bank
   * detector checks this when it is built.
   *
   * @param s  Must be non-NULL.
   * @return 1 or 0.
   */
  int dp_ddcr_has_derivative (const dp_ddcr_state_t *s);

  /** @brief Samples per symbol of the MFR-input tap; a planner outcome.
   *  Identical to the complex twin's at every rate ratio — `bank_sps` is
   *  symbol-relative, so the halfband's 2:1 is absorbed by the plan.
   *  @param s  Must be non-NULL.
   *  @return dp_RateConverter_get_bank_sps() of the cascade. */
  double dp_ddcr_get_bank_sps (const dp_ddcr_state_t *s);

  /**
   * @brief Is this object's rectangular matched filter degenerately narrow?
   *
   * The real chain's copy of dp_ddc_get_narrow_pulse(): true only for the
   * matched flavor with `pulse = DP_RC_PULSE_IANDD` and fewer than four output
   * samples per symbol, where the one-symbol-wide rectangle's matched filter
   * is a 2-3 tap sum. Construction also raises a UserWarning.
   *
   * @param s  Must be non-NULL.
   * @return true for a matched IANDD flavor with pulse_sps < 4, else false;
   *         fixed at construction.
   */
  bool dp_ddcr_get_narrow_pulse (const dp_ddcr_state_t *s);

  /**
   * @brief Has the cascade's CIC clipped its input since the last reset?
   *
   * Forwarded from dp_RateConverter_get_clipped(); see dp_ddc_get_clipped(). The
   * halfband R2C front end has unity passband gain and a real tone lands at
   * amplitude 0.5 in the analytic output, so a full-scale ADC stream sits
   * comfortably inside the CIC's bound — but a scaled-up input does not.
   *
   * @param s  Must be non-NULL.
   * @return true if any CIC stage has clipped since create or the last
   *         dp_ddcr_reset(); always false when the plan has no CIC.
   */
  bool dp_ddcr_get_clipped (const dp_ddcr_state_t *s);

  /**
   * @brief Attach (or detach) a telemetry context on the cascade's AGC.
   *
   * The twin of dp_ddc_set_telemetry(), forwarded to the same
   * dp_RateConverter_set_telemetry() over the same cascade: the R2C front end and
   * the fixed stages have no loop to report, so the one instrumented child is
   * the pre-terminal AGC ("<prefix>.gain_db" and "<prefix>.level_db"). DP_OK
   * with no probes when the cascade has no AGC enabled.
   * A record's `n` is the block's index, dp_tlm_set_now()'s, and not the
   * sample of the gain update.
   *
   * @param s      Must be non-NULL.
   * @param tlm    Telemetry context to attach, or NULL to detach.
   * @param prefix Probe-name prefix, e.g. "rx.agc".
   * @param decim  Emit every decim-th gain update; >= 1.
   * @return DP_OK, or DP_ERR_INVALID when the probe table cannot take the
   *         AGC's probes (the attach fails whole).
   */
  int dp_ddcr_set_telemetry (dp_ddcr_state_t *s, dp_tlm_t *tlm, const char *prefix,
                          uint32_t decim);


#ifdef __cplusplus
}
#endif

#endif /* DDCR_CORE_H */

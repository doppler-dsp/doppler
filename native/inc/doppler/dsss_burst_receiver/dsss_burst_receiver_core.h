/**
 * @file dsss_burst_receiver_core.h
 * @brief DsssBurstReceiver — the burst chain composed in C.
 *
 * Composes the three certified burst objects behind one push(): acquisition
 * SEARCHES the stream, a refine stage recovers the exact preamble start, and
 * the demodulator produces the payload. It owns the hand-off between them --
 * the epoch, the fold, and the look-back reaching back to a burst start that
 * has already gone past -- which is the part every caller previously redid
 * by hand. See docs/design/dsss-burst-receiver.md.
 *
 * Lifecycle: create, then push() repeatedly, then destroy. There is no
 * step()/steps(): a burst is a frame, not a sample.
 *
 * @code
 * uint8_t acq[31] = { 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0,
 *                     0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0 };
 * uint8_t data[8] = { 1, 0, 1, 1, 0, 0, 1, 0 }, sb[13] = { 0 };
 * const dp_wfm_seq_t sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sb, .len = 13 };
 * const dp_wfm_seq_t body = { .kind = DP_WFM_SEQ_DATA, .len = 32 };
 * dp_wfm_frame_desc_t f;
 * dp_wfm_frame_fixed (&f, NULL, 0, &sync, &body, 1);  // sync|data:32|crc16
 * dp_dsss_burst_receiver_state_t *rx = dp_dsss_burst_receiver_create_desc (
 *     acq, 31, data, 8, &f, 4, 4, 1.0e6, 55.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10,
 *     NULL);
 * if (!rx)
 *   return 1;
 * float _Complex samples[256] = { 0 };   // the stream goes here
 * uint8_t bits[(13 + 32 + 16) * 4];      // frame_syms per burst: sync|payload|CRC
 * size_t n = dp_dsss_burst_receiver_push (rx, samples, 256, bits,
 *                                         sizeof bits);
 * (void)n;                               // the bits are the FRAME as received
 * dp_dsss_burst_receiver_destroy (rx);
 * @endcode
 */
#ifndef DP_DSSS_BURST_RECEIVER_CORE_H
#define DP_DSSS_BURST_RECEIVER_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/buffer/buffer.h"
#include "doppler/dp_state.h"

/**
 * @brief One completed burst's event, as `events()` hands it back.
 *
 * push() returns the PAYLOADS of every burst it completed, concatenated;
 * this is the parallel record for row `i` of that return. It exists because
 * a single push() can complete many bursts, and each one needs its own
 * event -- a single set of scalar read-backs would describe only the last
 * (docs/design/dsss-burst-receiver.md section 4: the record must be
 * sufficient on its own, for EVERY burst, not just the most recent).
 */
typedef struct
{
  uint64_t preamble_start; /**< Refined stream position of the preamble.   */
  double   doppler_hz_est; /**< Signed coarse Doppler, Hz.                 */
  double   doppler_res_hz; /**< Acquisition's native bin width, Hz.        */
  double   cn0_dbhz_est;   /**< C/N0 estimate from the hit, dB-Hz.         */
  double   est_freq_hz;    /**< Demod's residual-frequency estimate.       */
  double   est_rate_hz;    /**< Demod's chirp-rate estimate.               */
  double   demod_cn0_dbhz; /**< Demod's C/N0, dB-Hz, channel-referred.     */
  double   demod_timing_chips; /**< Start error the demod measured, chips.  */
  uint8_t  frame_valid;    /**< 1 when every check in the frame came out
                                good, a repaired codeword included. 0 when
                                one did not, or the frame has none.        */
  uint32_t checked;   /**< stages undone, as FrameCheck has it           */
  uint32_t units;     /**< checks made: one a CRC, one a codeword;
                           0 when nothing in the frame can be checked    */
  uint32_t ok;        /**< checks that came out good                     */
  uint32_t corrected; /**< codewords that needed and received repair     */
  uint32_t symbols;   /**< symbol errors repaired: margin being spent    */
} dp_dsss_br_event_t;

#include "doppler/burst_capture/burst_capture_core.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/burst_demod/burst_demod_core.h"
#include "doppler/burst_despreader/burst_despreader_core.h"
#include "doppler/ppe/ppe_core.h"
#include "doppler/fft2d/fft2d_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/conv/conv_core.h"
#include "doppler/rs/rs_core.h"
#include "doppler/gold/gold_core.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/cvt/cvt_core.h"
#include "doppler/wfm/wfm_frame.h"
#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief DsssBurstReceiver state.
 *
 * Allocate with dp_dsss_burst_receiver_create_desc().
 */
typedef struct {
  /* ── Configuration, copied at create() ──────────────────────────────── */
  uint8_t *acq_code;     /**< Preamble code, owned copy.                   */
  uint8_t *data_code;    /**< Payload spreading code, owned copy.          */
  size_t   acq_code_len; /**< Preamble code length, chips.                 */
  size_t   data_code_len;/**< Data code length, chips.                     */
  dp_wfm_frame_desc_t *frame; /**< The frame description this receiver was
                              built from, an owned copy whose sequences are
                              NOT kept (the verdict reads only the layout). */
  size_t   reps;         /**< Preamble code repetitions.                   */
  size_t   spc;          /**< Samples per chip.                            */
  double   chip_rate;    /**< Chip rate, Hz.                               */
  size_t   frame_syms;   /**< Symbols the frame occupies, sync word
                              included -- the description's layout length,
                              so bits per burst out of push() and the row
                              stride of llrs(). What they MEAN is the frame
                              description's business (doppler#1022).     */

  /* ── Derived geometry ───────────────────────────────────────────────── */
  size_t code_period; /**< One preamble repetition, in SAMPLES. The modulus
                           acq's code_phase is a residue of, so every epoch
                           ambiguity in this object is stated against it.  */
  size_t burst_len;   /**< Preamble + spread frame, in samples, with no
                           Doppler on the chip clock.                      */
  size_t window_len;  /**< Samples captured for a burst: the longest one the
                           Doppler search can find. burst_len when no
                           carrier_hz says how the clock moves.            */
  size_t shortest_len; /**< The shortest burst it can find, samples; what
                           min_gap is stated against.                      */

  /* ── The composed children (each certified separately) ──────────────── */
  dp_burst_capture_state_t *cap;   /**< Search, refine, retain, emit. Owns the
                                     acquisition engine, the history ring
                                     and the claim rule -- everything about
                                     FINDING a burst. This object owns what
                                     to DO with one.                       */
  dp_burst_demod_state_t   *demod; /**< Demod stage, re-seeded per burst.     */

  /* ── The DetectionEvent, describing the most recent completed burst ─── */
  uint64_t preamble_start; /**< Stream-absolute preamble start.             */
  double   doppler_hz_est; /**< Signed coarse Doppler, Hz.                  */
  double   doppler_res_hz; /**< Width of that estimate.                     */
  double   cn0_dbhz_est;   /**< C/N0 estimate, dB-Hz (saturating).          */
  double   est_freq_hz;    /**< Demod's own residual estimate, Hz.          */
  double   est_rate_hz;    /**< Demod's own chirp-rate estimate.            */
  double   demod_cn0_dbhz; /**< Demod's own C/N0, dB-Hz, referred to the
                                CHANNEL and corrected for the sub-chip start
                                error `demod_timing_chips` reports. Named for
                                its STAGE rather than `est_`-prefixed like
                                its siblings, because `cn0_dbhz_est` above is
                                acquisition's and two fields differing only
                                by word order is a reader's trap. The two are
                                not the same measurement: acquisition's is
                                backed out of the hit and saturates, this one
                                is measured on the decoded symbols. Replaces
                                `est_snr_db`, which was never an SNR
                                (doppler#1304).                             */
  double   demod_timing_chips; /**< Burst-start error the demod measured, in
                                chips, signed. Whole samples were removed
                                before despreading; the fraction that
                                remains is taken out of `demod_cn0_dbhz`.  */
  int      frame_valid;    /**< The last window's frame passed its check:
                                dp_wfm_frame_check() is 1, with every stage
                                undone on a copy of the bits. The verdict
                                the capture cannot reach: a window that
                                failed is given back with
                                dp_burst_capture_release(), so a decoy
                                cannot own the span of a real burst behind
                                it (doppler#1181, doppler#1004). A frame
                                with no check is never valid: its bits are
                                still returned, and every window is released
                                (doppler#1769; decisions D3 and D4 of
                                docs/design/rx-frame-description.md).     */

  /* ── The completed bursts of the LAST push ───────────────────────────
   * Scratch, deliberately NOT serialized: it describes the most recent
   * push() only, so keeping it out of the blob is what lets state_bytes()
   * stay a pure function of configuration (the certification's finding
   * `state_bytes_not_pure_function`). Grows on demand,
   * because the count scales with the caller's block size, not with any
   * configuration. */
  dp_dsss_br_event_t *ev;  /**< One record per burst returned.             */
  size_t           ev_cap; /**< Allocated records.                          */
  float  *llr;     /**< The soft bits of every burst the last push
                        returned, concatenated: burst i starts at
                        i*frame_syms. Scratch, like `ev` -- it describes
                        one call and is never serialized.              */
  size_t  llr_cap; /**< Allocated floats.                               */
  size_t  llr_len; /**< Floats written by the last push.                */
  size_t           ev_len; /**< Records the last push() wrote.              */
  /* ── Bookkeeping ────────────────────────────────────────────────────── */
  uint64_t n_bursts; /**< Bursts DEMODULATED, lifetime. Distinct from the
                          capture's own count, which is windows EMITTED:
                          they differ by any window the demodulator refused,
                          and that difference is the thing worth seeing.  */
/*<<property_struct_fields>>*/
} dp_dsss_burst_receiver_state_t;

/**
 * @brief Find each burst by its preamble, capture it and demodulate its
 *        frame, all behind one push().
 *
 * Give it the preamble and payload spreading codes and the frame
 * description the transmitter spread (a `Frame` or `FrameDesc`): the frame's
 * first field is the sync word the receiver correlates for and its layout is
 * the frame's length, so no length is counted by hand. The description is
 * copied, so it need not outlive the receiver. A description the receiver
 * cannot use raises `ValueError` naming the rules. C: this is
 * dp_dsss_burst_receiver_create_desc() without its `why` out-parameter, so
 * a refusal is a NULL return; call the `_desc` form to be told why.
 *
 * @param acq_code            preamble code, 0/1 chips.
 * @param acq_code_len        its length, chips.
 * @param data_code           payload spreading code, 0/1 chips.
 * @param data_code_len       its length, chips.
 * @param frame               the description (`const dp_wfm_frame_desc_t *`).
 * @param reps                preamble code repetitions.
 * @param spc                 samples per chip.
 * @param chip_rate           chips per second.
 * @param cn0_dbhz            design C/N0 for the acquisition, dB-Hz (or NaN).
 * @param doppler_uncertainty Doppler search half-range, Hz (0 = native, half
 *                            a cycle a code period).
 * @param pfa                 false-alarm probability, in (0, 1).
 * @param pd                  detection probability, in (0, 1).
 * @param carrier_hz          the RF carrier, Hz: the chip clock then moves
 *                            with the Doppler found, and the window captured
 *                            for a burst holds the longest one in the range
 *                            searched. 0 = the clock is taken as nominal.
 *                            Any other value must be above the Doppler range
 *                            searched, which is @p doppler_uncertainty and at
 *                            least half a cycle a code period.
 * @param max_rate            the Doppler rate expected, cycles/sample^2.
 * @param est_segments        partials per acquisition period.
 * @return the receiver, or NULL.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import DsssBurstReceiver
 * >>> from doppler.wfm import Frame
 * >>> rng = np.random.default_rng(0)
 * >>> acq = rng.integers(0, 2, 31).astype(np.uint8)
 * >>> dat = rng.integers(0, 2, 8).astype(np.uint8)
 * >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
 * ...              crc="crc16")     # the 32-symbol frame the burst carries
 * >>> rx = DsssBurstReceiver(acq, dat, desc, reps=4, spc=4)
 * >>> rx.n_bursts
 * 0
 *
 * @endcode
 */
dp_dsss_burst_receiver_state_t *dp_dsss_burst_receiver_create_frame(
    const uint8_t *acq_code, size_t acq_code_len, const uint8_t *data_code,
    size_t data_code_len, const dp_wfm_frame_desc_t *frame, size_t reps,
    size_t spc, double chip_rate, double cn0_dbhz, double doppler_uncertainty,
    double pfa, double pd, double carrier_hz, double max_rate,
    size_t est_segments);


/**
 * @brief Create a receiver from the frame DESCRIPTION the transmitter spread,
 *        and no hand-counted frame length.
 *
 * The sync word is the description's field 0, `frame_syms` its layout's
 * length (both from @ref dp_wfm_frame_desc_rx), and a frame's verdict is
 * @ref dp_wfm_frame_check's with the kernels of both CCSDS links, so a frame
 * with nothing to check is never valid (decisions D3 and D4 of
 * docs/design/rx-frame-description.md). The description is copied (without
 * its sequences), so the caller may free it at once. This is the one
 * constructor: acquisition, refine and demodulation composed behind one
 * push(), with the look-back span DERIVED from the geometry rather than
 * asked of the caller.
 *
 * @param acq_code            preamble code, 0/1 chips.
 * @param acq_code_len        its length, chips.
 * @param data_code           payload spreading code, 0/1 chips.
 * @param data_code_len       its length, chips.
 * @param frame               the description (`const dp_wfm_frame_desc_t *`).
 * @param reps                preamble code repetitions.
 * @param spc                 samples per chip.
 * @param chip_rate           chips per second.
 * @param cn0_dbhz            design C/N0 for the acquisition, dB-Hz (or NaN).
 * @param doppler_uncertainty Doppler search half-range, Hz (0 = native, half
 *                            a cycle a code period).
 * @param pfa                 false-alarm probability, in (0, 1).
 * @param pd                  detection probability, in (0, 1).
 * @param carrier_hz          the RF carrier, Hz: the chip clock then moves
 *                            with the Doppler found, and the window captured
 *                            for a burst holds the longest one in the range
 *                            searched. 0 = the clock is taken as nominal.
 *                            Any other value must be above the Doppler range
 *                            searched, which is @p doppler_uncertainty and at
 *                            least half a cycle a code period.
 * @param max_rate            the Doppler rate expected, cycles/sample^2.
 * @param est_segments        partials per acquisition period.
 * @param why                 on a NULL return, a static sentence naming the
 *                            fix; may be `NULL`.
 * @return the receiver, or NULL with @p why set.
 *
 * @code
 * const uint8_t   sb[3] = { 1, 0, 1 }, acq[7] = { 1, 1, 1, 0, 1, 0, 0 };
 * const uint8_t   dcode[4] = { 1, 0, 1, 1 };
 * const dp_wfm_seq_t sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sb, .len = 3 };
 * const dp_wfm_seq_t data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
 * dp_wfm_frame_desc_t f;
 * dp_wfm_frame_fixed (&f, NULL, 0, &sync, &data, 1); // sync|data:8|crc16
 * const char *why = NULL;
 * dp_dsss_burst_receiver_state_t *rx = dp_dsss_burst_receiver_create_desc (
 *     acq, 7, dcode, 4, &f, 3, 2, 1e6, 60.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10,
 *     &why);
 * if (!rx || rx->frame_syms != 3 + 8 + 16)
 *   return 1;
 * dp_dsss_burst_receiver_destroy (rx);
 * @endcode
 */
dp_dsss_burst_receiver_state_t *dp_dsss_burst_receiver_create_desc(
    const uint8_t *acq_code, size_t acq_code_len, const uint8_t *data_code,
    size_t data_code_len, const dp_wfm_frame_desc_t *frame, size_t reps,
    size_t spc, double chip_rate, double cn0_dbhz, double doppler_uncertainty,
    double pfa, double pd, double carrier_hz, double max_rate,
    size_t est_segments, const char **why);

/**
 * @brief Destroy a dsss_burst_receiver instance and release all memory.
 * @param state  May be NULL.
 */
void dp_dsss_burst_receiver_destroy(dp_dsss_burst_receiver_state_t *state);

/**
 * @brief Return to searching: drop the history and clear every read-back.
 *
 * Resets the embedded acquisition, discards the retained look-back, and
 * clears all the event fields, so a fresh stream cannot inherit the
 * previous burst's verdict. The lifetime counters (`n_bursts`, `dropped`)
 * deliberately survive -- a reset that zeroed them could hide that this
 * receiver had already lost samples. Construction parameters are untouched.
 *
 * @param state  Must be non-NULL.
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import DsssBurstReceiver
 * >>> from doppler.wfm import Frame
 * >>> rng = np.random.default_rng(0)
 * >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
 * ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
 * >>> rx = DsssBurstReceiver(
 * ...     rng.integers(0, 2, 31).astype(np.uint8),
 * ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
 * >>> _ = rx.push(np.zeros(1024, dtype=np.complex64))
 * >>> rx.reset()
 *
 * @endcode
 */
void dp_dsss_burst_receiver_reset(dp_dsss_burst_receiver_state_t *state);









/**
 * @brief Max bits push() can write for an input of @p x_len samples.
 *
 * push() returns EVERY burst it completed, so the bound scales with the
 * input: distinct bursts cannot overlap, so they are at least one window
 * apart, and a push of @p x_len samples can complete at most
 * `x_len/window_len + 1` of them -- plus every detection already queued from
 * an earlier call, which is `q_cap`.
 *
 * @param state  Must be non-NULL.
 * @param x_len  Number of input samples the caller is about to push.
 * @return `(x_len/window_len + 1 + q_cap) * frame_syms`.
 */
size_t dp_dsss_burst_receiver_push_max_out(dp_dsss_burst_receiver_state_t *state, size_t x_len);

/**
 * @brief Stream samples; return the payload of EVERY burst that completed.
 *
 * Retains @p x in the history ring and feeds the embedded acquisition.
 * When a detection fires, the refine stage correlates the whole preamble to
 * recover the exact preamble start -- the quantity acquisition structurally
 * cannot report, its code phase being a lag modulo one code period -- and
 * the burst is demodulated once its last sample has arrived.
 *
 * EVERY SAMPLE OF @p x IS CONSUMED, and every burst that completes is
 * returned by the call that completed it. Payloads are concatenated, so
 * burst `i` occupies `out` from `i*frame_syms`, and
 * `events()` returns the matching record for each. Returning 0 is normal,
 * not an error: it means no burst completed in this call.
 *
 * This is the contract doppler#1008 broke. push() used to return at most one
 * burst per call AND abandon the rest of its input to do it, so a block
 * carrying several bursts lost all but the first -- measured at 6/6 decoded
 * with 333-sample blocks against 1/6 with one large one. The history ring is
 * a contiguous window over the stream and is never reset between bursts, so
 * a payload whose tail falls outside one call is completed by a later one.
 *
 * @param state  Must be non-NULL.
 * @param x  Input samples (cf32), @p x_len long.
 * @param x_len  Number of input samples.
 * @param out  Payload bits, caller-owned, @p max_out long.
 * @param max_out  Capacity of @p out; see push_max_out().
 * @return Bits written to @p out -- `n_bursts_returned * frame_syms`.
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import DsssBurstReceiver
 * >>> from doppler.wfm import Frame
 * >>> rng = np.random.default_rng(0)
 * >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
 * ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
 * >>> rx = DsssBurstReceiver(
 * ...     rng.integers(0, 2, 31).astype(np.uint8),
 * ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
 * >>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
 * >>> bits.size            # silence carries no burst
 * 0
 *
 * @endcode
 */
size_t dp_dsss_burst_receiver_push(dp_dsss_burst_receiver_state_t *state, const float _Complex *x, size_t x_len, uint8_t *out, size_t max_out);

/**
 * @brief Max records events() writes: one per burst the last push() returned.
 *
 * @param state  Must be non-NULL.
 * @return The number of bursts the most recent push() completed.
 */
size_t dp_dsss_burst_receiver_events_max_out(dp_dsss_burst_receiver_state_t *state);

/**
 * @brief The SOFT bits of every burst the last push() returned.
 *
 * `crealf(sym * derot)` IS the log-likelihood ratio up to a scale, and the
 * demodulator used to compute it, slice it to one bit and free it. A hard
 * decision throws away roughly 2 dB of the coding gain a soft-input decoder
 * exists to deliver (`mpsk_soft_demap`'s own docstring), which is what makes
 * a coded burst worth coding.
 *
 * Concatenated the same way push()'s payloads are, one row of `frame_syms`
 * per burst: burst @c i starts at `i * frame_syms`, in the order events()
 * reports. The convention
 * is `mpsk_soft_demap`'s — positive means bit 0, so `L < 0` reproduces
 * exactly the bits push() returned. Spans the WHOLE frame rather than the
 * payload alone, because a code covers what its description says it covers.
 *
 * Valid until the next push(), reset() or set_state(); deliberately not
 * serialized, for the same reason events() is not: it describes one call.
 *
 * @param state    Receiver handle.
 * @param n        Ignored — the count is the last push's, not a request.
 * @param out      Receives the LLRs.
 * @param max_out  Capacity of @p out; see llrs_max_out().
 * @return LLRs written.
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import DsssBurstReceiver
 * >>> from doppler.wfm import Frame
 * >>> rng = np.random.default_rng(0)
 * >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
 * ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
 * >>> rx = DsssBurstReceiver(
 * ...     rng.integers(0, 2, 31).astype(np.uint8),
 * ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
 * >>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
 * >>> len(bits), len(rx.llrs(rx.llrs_max_out(1)))   # nothing decoded
 * (0, 0)
 *
 * @endcode
 */
size_t dp_dsss_burst_receiver_llrs(dp_dsss_burst_receiver_state_t *state, size_t n, float *out, size_t max_out);

/**
 * @brief Max LLRs llrs() writes: frame bits x the bursts the last push
 *        returned.
 *
 * @param state  Receiver handle.
 * @param n      Ignored, as in llrs().
 * @return LLRs the last push() produced (`bursts * frame_syms`); 0 after
 *         create, reset() or set_state().
 */
size_t dp_dsss_burst_receiver_llrs_max_out(dp_dsss_burst_receiver_state_t *state, size_t n);


/**
 * @brief The event record for each burst the last push() returned.
 *
 * Row `i` describes the payload at `out[i*frame_syms ...]` of that push.
 * A single push can complete many bursts and each needs its own event, so
 * these are a list rather than the scalar read-backs -- those still exist
 * and still describe the LAST burst, but they cannot speak for the others.
 *
 * `checked`, `units`, `ok`, `corrected` and `symbols` are what the frame's
 * own `check()` counts. With an outer code, `symbols` rises before frames are
 * lost. The bits push() returned are as received, not repaired: `deframe()`
 * gives the repaired ones.
 *
 * Valid until the next push(), reset() or set_state(). Deliberately not
 * serialized: it describes one call, and keeping it out of the blob is what
 * holds state_bytes() to a pure function of configuration.
 *
 * @param state  Must be non-NULL.
 * @param n  Ignored. The record count is whatever the last push() produced,
 *           not something a caller chooses; this parameter exists because
 *           every variable-output method carries one, and the binding uses
 *           it only as a floor on the buffer it allocates.
 * @param out  Records, caller-owned, @p max_out long.
 * @param max_out  Capacity of @p out; see events_max_out().
 * @return Records written to @p out -- `min(events_max_out(), max_out)`.
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import DsssBurstReceiver
 * >>> from doppler.wfm import Frame
 * >>> rng = np.random.default_rng(0)
 * >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
 * ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
 * >>> rx = DsssBurstReceiver(
 * ...     rng.integers(0, 2, 31).astype(np.uint8),
 * ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
 * >>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
 * >>> len(rx.events()) == bits.size // 32   # one record per payload
 * True
 *
 * @endcode
 */
size_t dp_dsss_burst_receiver_events(dp_dsss_burst_receiver_state_t *state, size_t n, dp_dsss_br_event_t *out, size_t max_out);
/**
 * @brief Pin the acquisition search grid, bypassing the auto-sizing.
 *
 * The escape hatch for a caller who wants a specific (doppler_bins,
 * n_noncoh) rather than the grid the cn0_dbhz/pfa/pd sizing chooses.
 * Forwards to the embedded engine unchanged.
 *
 * @param state  Must be non-NULL.
 * @param doppler_bins  Coherent depth to pin, in `[1, reps]`.
 * @param n_noncoh  Non-coherent looks to combine.
 * @return 0 on success; DP_ERR_INVALID if the grid is out of range (this
 *         receiver's capture or its engine refused it); DP_ERR_MEMORY if
 *         the engine's rebuild could not allocate (its prior grid stays).
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import DsssBurstReceiver
 * >>> from doppler.wfm import Frame
 * >>> rng = np.random.default_rng(0)
 * >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
 * ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
 * >>> rx = DsssBurstReceiver(
 * ...     rng.integers(0, 2, 31).astype(np.uint8),
 * ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
 * >>> rx.configure_search_raw(doppler_bins=1, n_noncoh=1)
 *
 * @endcode
 */
int dp_dsss_burst_receiver_configure_search_raw(dp_dsss_burst_receiver_state_t *state, size_t doppler_bins, size_t n_noncoh);
/**
 * @brief Stream-absolute preamble start of the most recent burst, samples.
 *
 * The scalar read-backs below all describe the LAST burst demodulated;
 * events() has one record per burst of the last push().  Each reads 0
 * after create and reset().
 *
 * @param state  Must be non-NULL.
 * @return Sample index of the preamble, counted from the first sample
 *         pushed since create or reset().
 */
uint64_t dp_dsss_burst_receiver_get_preamble_start(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Signed coarse Doppler of the most recent burst, from acquisition.
 * @param state  Must be non-NULL.
 * @return Doppler estimate, Hz.
 */
double dp_dsss_burst_receiver_get_doppler_hz_est(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Width of the coarse Doppler estimate (acquisition's bin), Hz.
 * @param state  Must be non-NULL.
 * @return Doppler resolution, Hz.
 */
double dp_dsss_burst_receiver_get_doppler_res_hz(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Acquisition's C/N0 estimate for the most recent burst.
 *
 * Backed out of the detection hit's statistic, so it saturates at the
 * code's autocorrelation-sidelobe floor at high C/N0; not a measurement on
 * the decoded symbols; compare dp_dsss_burst_receiver_get_demod_cn0_dbhz().
 *
 * @param state  Must be non-NULL.
 * @return C/N0, dB-Hz.
 */
double dp_dsss_burst_receiver_get_cn0_dbhz_est(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief The demodulator's residual-frequency estimate, most recent burst.
 * @param state  Must be non-NULL.
 * @return Residual frequency, Hz.
 */
double dp_dsss_burst_receiver_get_est_freq_hz(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief The demodulator's Doppler-rate estimate, most recent burst.
 * @param state  Must be non-NULL.
 * @return Doppler rate, Hz/s.
 */
double dp_dsss_burst_receiver_get_est_rate_hz(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief The demodulator's C/N0 for the most recent burst.
 *
 * Measured on the decoded symbols, referred to the channel and corrected
 * for the sub-chip start error (see the @c demod_cn0_dbhz field).
 *
 * @param state  Must be non-NULL.
 * @return C/N0, dB-Hz.
 */
double dp_dsss_burst_receiver_get_demod_cn0_dbhz(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Burst-start error the demodulator measured, most recent burst.
 * @param state  Must be non-NULL.
 * @return Signed start error, chips (the sub-sample remainder after whole
 *         samples were removed).
 */
double dp_dsss_burst_receiver_get_demod_timing_chips(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Detections the capture holds whose burst has not yet completed.
 *
 * A queued burst is emitted by the push() that delivers its last sample
 * plus the trailing context (retain_span).
 *
 * @param state  Must be non-NULL.
 * @return Queued detections, forwarded from the embedded capture.
 */
size_t dp_dsss_burst_receiver_get_pending(const dp_dsss_burst_receiver_state_t *state);
/** @brief Samples of look-back the capture discarded while a queued burst
 *  still needed them -- never refused input, which push() does not do. A
 *  LOST BURST, not a statistic -- a lifetime count that survives reset().
 *  @param state  Must be non-NULL.
 *  @return Dropped samples, lifetime; forwarded from the embedded capture. */
uint64_t dp_dsss_burst_receiver_get_dropped(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Bursts demodulated over this receiver's lifetime.
 *
 * Survives reset() (set_state() restores it).  Differs from the capture's
 * count of windows emitted by any window the demodulator refused.
 *
 * @param state  Must be non-NULL.
 * @return Lifetime burst count.
 */
uint64_t dp_dsss_burst_receiver_get_n_bursts(const dp_dsss_burst_receiver_state_t *state);

/* ── Serializable state — the elastic / pure-transducer face ──────────────
 *
 * The composition's checkpoint boundary is BETWEEN bursts, which is what
 * makes burst_demod's deliberate statelessness cost nothing: a burst
 * completes inside one demod() call or is lost (its own validation report
 * certifies that as correct), so there is no mid-demod position to save.
 * What must travel is this object's own stream bookkeeping, the retained
 * look-back the next burst may still need, and the acquisition engine's
 * own state -- delegated to its triplet, never re-packed here.
 */

/** @brief Per-object envelope tag: "DBRX" (DsssBurstReceiver). */
#define DP_DSSS_BURST_RECEIVER_STATE_MAGIC DP_FOURCC('D', 'B', 'R', 'X')
/** @brief Layout version of the DsssBurstReceiver state blob. 8: the
 *  capture's search child is the correlator's search flavor ('CORL',
 *  #2752 3.4b). */
#define DP_DSSS_BURST_RECEIVER_STATE_VERSION 8u

/**
 * @brief Byte size of @p state's blob (envelope + payload + child).
 *
 * A pure function of configuration, so a blob restores into any instance
 * built the same way.
 *
 * @param state  Must be non-NULL.
 * @return Envelope + 2 uint64 + 7 doubles + the capture's blob size.
 */
size_t dp_dsss_burst_receiver_state_bytes(const dp_dsss_burst_receiver_state_t *state);

/**
 * @brief Serialize @p state's cross-call state into @p blob (caller-owned,
 *        dp_dsss_burst_receiver_state_bytes() long).
 *
 * Carries n_bursts and the last burst's read-backs, then the capture's
 * nested blob (look-back, detection queue, acquisition).  Not carried:
 * the codes and geometry (create() restores them), the last push's
 * events/LLRs, and @c frame_valid.
 *
 * @param state  Must be non-NULL.
 * @param[out] blob  Caller-owned buffer.
 */
void dp_dsss_burst_receiver_get_state(const dp_dsss_burst_receiver_state_t *state, void *blob);

/**
 * @brief Restore cross-call state from @p blob (replacing it).
 *
 * Clears the last push's events and LLRs, and @c frame_valid: it is not
 * in the blob, and this instance's last verdict would otherwise sit beside
 * read-backs restored from another stream (doppler#2642).  A rejected outer envelope changes nothing,
 * but this object's scalars are written before the capture's child blob
 * is checked, so a rejected child leaves them already restored.
 *
 * @param state  Must be non-NULL; built with the same configuration as the
 *               blob's source.
 * @param blob   A blob produced by dp_dsss_burst_receiver_get_state().
 * @return DP_OK, or DP_ERR_INVALID if the envelope or any child rejects.
 */
int dp_dsss_burst_receiver_set_state(dp_dsss_burst_receiver_state_t *state, const void *blob);
/**
 * @brief Dead air a caller must leave BETWEEN bursts, edge to edge.
 *
 * Derived by the embedded capture from the geometry (see
 * dp_burst_capture_state_t::min_gap); 0 is a real answer. With @c carrier_hz
 * set it also holds behind the shortest burst in the Doppler range, whose
 * chip clock runs fast.
 *
 * @param state  Must be non-NULL.
 * @return Minimum gap, samples.
 */
size_t dp_dsss_burst_receiver_get_min_gap (
    const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Candidate preamble offsets the refine stage searches.
 *
 * Bounds start-to-start separation of two bursts the claim rule keeps
 * apart; it is not the gap between them (see get_min_gap()).
 *
 * @param state  Must be non-NULL.
 * @return Refine span, samples.
 */
size_t dp_dsss_burst_receiver_get_refine_span(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Look-back that must stay reachable: refine span + one burst.
 *
 * Also the minimum trailing context: a burst closer than this to the end
 * of what has been pushed is not emitted until more samples arrive.
 *
 * @param state  Must be non-NULL.
 * @return Retain span, samples.
 */
size_t dp_dsss_burst_receiver_get_retain_span(const dp_dsss_burst_receiver_state_t *state);
/**
 * @brief Whether the most recent burst's frame passed its check.
 *
 * The verdict of the frame's own check(): its stages are undone, a codeword
 * is repaired where it can be, and every check has to come out good.  Always
 * false for a frame with nothing to check.  Cleared by
 * reset(); not serialized.
 *
 * @param state  Must be non-NULL.
 * @return true if the last demodulated frame checked.
 */
bool dp_dsss_burst_receiver_get_frame_valid(const dp_dsss_burst_receiver_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* DSSS_BURST_RECEIVER_CORE_H */

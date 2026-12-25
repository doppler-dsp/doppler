/**
 * @file burst_capture_core.h
 * @brief BurstCapture — acquisition's output turned into aligned bursts.
 *
 * Between a detector and whatever consumes a burst there is a stage nobody
 * owned: acquisition reports an END anchor and a code phase that is a lag
 * MODULO one code period, so it fixes the alignment WITHIN a repetition and
 * never says WHICH one. A burst has a frame that begins in one specific
 * repetition, so somebody has to resolve the period and reach BACK to a
 * start that has already gone past. This object is that somebody.
 *
 * It searches, refines, retains, and emits the burst's SAMPLES. It stops
 * there — demodulating, recording, or shipping a window elsewhere is the
 * caller's business. `DsssBurstReceiver` is this plus `BurstDemod`.
 *
 * It OWNS its acquisition engine rather than accepting someone else's
 * results, and that is a correctness choice rather than a convenience one:
 * `dp_correlator_hit_t::samples_consumed` is stream-absolute only for an engine fed
 * continuously and never reset, in the caller's own sample coordinates. An
 * object taking foreign results would have to require that and could not
 * check it — and a violated assumption is not a slightly wrong window, it is
 * refine searching the wrong repetition, which returns noise rather than a
 * degraded frame. `push()` defining the coordinate system makes the
 * invariant internal. See docs/design/dsss-burst-receiver.md §11.
 *
 * Lifecycle: create, then push() repeatedly, then destroy. There is no
 * step()/steps(): a burst is a frame, not a sample.
 *
 * @code
 * // a 31-chip code held 4 samples a chip (bin_to_nrz, then the hold)
 * uint8_t code[31];
 * for (size_t i = 0; i < 31; i++) code[i] = (uint8_t)(i & 1u);
 * float nrz[31];
 * bin_to_nrz (code, 31, nrz, 31);
 * float _Complex pre[124];
 * for (size_t i = 0; i < 124; i++) pre[i] = nrz[i / 4];
 * dp_burst_capture_state_t *cap = dp_burst_capture_create (
 *     pre, 124, 4096, 4, 4.0e6, 55.0, 0.0, 1e-3, 0.9, 0, 0.0, 1);
 * float _Complex x[2048] = { 0 };
 * float _Complex win[4096];
 * size_t n = dp_burst_capture_push (cap, x, 2048, win, 4096);
 * // n is a multiple of burst_len: burst i starts at i*burst_len
 * dp_burst_capture_destroy (cap);
 * @endcode
 */
#ifndef DP_BURST_CAPTURE_CORE_H
#define DP_BURST_CAPTURE_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/buffer/buffer.h"
#include "doppler/dp_state.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/fft2d/fft2d_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/cvt/cvt_core.h"

/**
 * @brief Detections collected from acquisition per batch.
 *
 * A BATCHING parameter, never a correctness one: push() keeps looping until
 * acq has absorbed the whole chunk, offering it the rest again after every
 * call, so a smaller array means more iterations and nothing else.
 */
#define DP_BURST_CAPTURE_HITS 16u

/**
 * Refine's Doppler cells per native bin at depth `reps`: twice acquisition's
 * own zero-padding. Choosing a repetition compares two close scores, and the
 * straddle that costs a detection little tips that comparison: measured on
 * Zadoff-Chu 127 x 8, 2 cells a bin chose the wrong period for 45 of 656
 * engine hits at D = 5, 4 for 26, and 8 for 25 (doppler#1502).
 */
#define DP_BURST_CAPTURE_REFINE_INTERP 4u

/**
 * Distinct code phases a pending burst remembers for refine to score. Two
 * is what a Zadoff-Chu preamble at the edge of the native span produces
 * (doppler#1519); the rest is room for a false alarm merged into the same
 * burst. A phase past the cap is not recorded, and refine then behaves as
 * it did before phases were kept.
 */
#define DP_BURST_CAPTURE_MAX_PHASES 4u

/** Extra Doppler cells refine scores at the other alias when a cell sits
 *  at the edge of the native span (doppler#1519). */
#define DP_BURST_CAPTURE_EDGE_TWINS 4u

/** @brief State blob magic — a wrong blob is rejected, not reinterpreted. */
#define DP_BURST_CAPTURE_STATE_MAGIC DP_FOURCC ('B', 'C', 'A', 'P')
/** @brief State blob layout version. 7: the search's child blob is the
 *  correlator's search flavor ('CORL', the flavor word first; doppler#2752
 *  step 3.4b), not acq's 'ACQR'. 6: every queued burst and the last
 *  event carry refine's winning rate hypothesis (doppler#2219). 5: the blob
 *  carries the whole ring, and `dropped` counts look-back discarded while a
 *  burst still needed it, not refused input (doppler#2015). An older blob is
 *  refused rather than carried over: a v5 blob, written by v0.66.0 through
 *  v0.71.0, is restored by the release that wrote it. */
#define DP_BURST_CAPTURE_STATE_VERSION 7u

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief One captured burst's event, as `events()` hands it back.
 *
 * push() returns the SAMPLES of every burst it completed, concatenated; this
 * is the parallel record for row `i` of that return. It exists because a
 * single push() can complete many bursts and each one needs its own event --
 * a single set of scalar read-backs would describe only the last
 * (docs/design/dsss-burst-receiver.md §4: the record must be sufficient on
 * its own, for EVERY burst, not just the most recent).
 *
 * Everything here is acquisition's or refine's. A consumer's own estimates
 * (a demodulator's residual frequency, its post-decode SNR) belong to the
 * consumer's record, not to this one.
 */
typedef struct
{
  uint64_t preamble_start; /**< Refined stream position of the preamble.   */
  double   doppler_hz_est; /**< Signed coarse Doppler, Hz.                 */
  double   doppler_res_hz; /**< Acquisition's native bin width, Hz.        */
  double   cn0_dbhz_est;   /**< C/N0 estimate from the hit, dB-Hz.         */
  double   doppler_rate_hz_s; /**< Refine's winning rate hypothesis, Hz/s:
                            the rate whose de-chirp made the whole
                            preamble's coherent sum largest at
                            preamble_start. One of refine's R grid points
                            from -doppler_rate to +doppler_rate, spaced
                            2*doppler_rate/(R - 1); 0 without a declared
                            rate (doppler_rate 0). Refine searches the
                            grid whenever a rate is declared, with one
                            acquisition hypothesis or many (doppler#2219).
                            A hypothesis, not a fit, from the
                            whole preamble rather than one dwell: it is the
                            grid point nearest the carrier's rate in every
                            event 23 dB over the design point, on or off the
                            grid. At the design point it is in 82% to 89% of
                            events whose rate is ON a grid point, but in 51%
                            of those 0.4 of a step off one, where the
                            neighbouring point is only 0.6 of a step away
                            (validate_acq_rate_pd's event-rate rows;
                            docs/design/burst-capture.md).
                            Appended last, so positional initialisers do
                            not shift (doppler#2219). */
} dp_burst_capture_event_t;

/**
 * @brief One raw detection, as the search reported it.
 *
 * What `detections()` hands back: everything acquisition found in the last
 * push, BEFORE the claim rule merged anything and before the suppression
 * window dropped anything. `events()` is the other end of the same pipe --
 * the bursts that survived all of that and whose windows arrived.
 *
 * Both exist because they answer different questions and arrive at different
 * times. A detection is available the moment a frame clears threshold; a
 * burst is not available until its LAST sample has, which is `retain_span`
 * later and never for a burst that was cut off. A caller watching a band for
 * activity wants the first; a caller decoding wants the second; a bank doing
 * both would otherwise have to run two acquisition engines over one stream.
 *
 * The epoch is stream-absolute, which `dp_correlator_hit_t::code_phase` is not --
 * that is a lag modulo one code period, and making it absolute is the first
 * thing this object does with a hit.
 */
typedef struct
{
  uint64_t epoch;      /**< Stream-absolute code epoch of the hit.         */
  double   doppler_hz; /**< Signed coarse Doppler, folded, Hz.            */
  double   cn0_dbhz;   /**< C/N0 estimate from the hit, dB-Hz.         */
  double   test_stat;  /**< The CFAR gating statistic, peak over noise.   */
  double   peak_mag;   /**< Raw CFAR peak magnitude.                      */
} dp_burst_capture_detection_t;

/**
 * @brief One detection between acquisition and emission.
 *
 * A hit cannot always be refined the moment it arrives -- the refine window
 * reaches BACKWARDS and forwards, so some of it may not have been pushed
 * yet -- and a detection dropped because its window was incomplete is a lost
 * burst. So a hit is queued here with the event fields acquisition supplied,
 * refined when its window is reachable, and emitted when the burst has fully
 * arrived.
 */
typedef struct
{
  uint64_t anchor;     /**< Coarse code epoch from the hit (stream-absolute).*/
  uint64_t start;      /**< Refined preamble start; valid once `refined`.   */
  double   doppler_hz; /**< Signed coarse Doppler, Hz.                      */
  double   cn0_dbhz;   /**< C/N0 estimate from the hit, dB-Hz.           */
  double   peak_mag;   /**< The hit's RAW CFAR peak. Two detections naming
                            the same preamble keep the stronger, so a weak
                            hit that merely arrived first cannot own the
                            slot a real burst needs (doppler#1004).
                            Deliberately not `test_stat`: that is
                            peak/noise_est, and the noise estimate is a mean
                            over the surface, so a BARE preamble -- which
                            raises no floor -- outscores a real burst whose
                            payload does. The raw peak measures what the
                            comparison actually means, how much preamble the
                            frame holds.                                   */
  uint32_t phase[DP_BURST_CAPTURE_MAX_PHASES]; /**< Distinct code phases
                            (epoch mod period) among the detections merged
                            into this burst, the anchor's first. Refine
                            scores every one: at the edge of the native
                            span a Zadoff-Chu preamble's detections split
                            between the true phase and one u^-1 samples
                            along its delay-Doppler ridge, and the stronger
                            is not always the true one (doppler#1519).    */
  uint32_t n_phase;    /**< Entries used in `phase`.                        */
  int      refined;    /**< Non-zero once `start` is known.                 */
  int      shadowed;   /**< Inside the span of a window already EMITTED.
                            Held rather than dropped, because whether that
                            window was a burst is a consumer's verdict (a
                            CRC), not this object's: dp_burst_capture_release()
                            gives the span back, and the next push() drops
                            whatever is still shadowed (doppler#1181).      */
  double   doppler_rate_hz_s; /**< Refine's winning rate hypothesis, Hz/s;
                            valid once `refined` (doppler#2219).           */
} dp_burst_capture_pending_t;

/**
 * @brief BurstCapture state.
 *
 * Allocate with dp_burst_capture_create().
 */
typedef struct
{
  /* ── Configuration, copied at create() ──────────────────────────────── */
  size_t reps; /**< Preamble repetitions. The preamble itself is not kept:
                    the acquisition engine holds it, at unit RMS, as its
                    reference row, and that is all refine reads.        */

  /* ── Derived geometry ───────────────────────────────────────────────── */
  size_t code_period; /**< One preamble repetition, in SAMPLES. The modulus
                           acq's code_phase is a residue of, so every epoch
                           ambiguity in this object is stated against it.  */
  size_t burst_len;   /**< Samples in one emitted window. Acquisition has
                           no notion of this -- dp_correlator_create_burst() takes
                           search parameters only -- which is exactly why it
                           is a parameter HERE: for a capture, the burst
                           length is what gets captured.                   */

  /* ── The composed child ─────────────────────────────────────────────── */
  dp_correlator_state_t *acq; /**< Search stage, the burst search flavor
                                  (dp_correlator_create_burst()),
                                  certified separately.              */

  /* ── Look-back (docs/design/dsss-burst-receiver.md §7.1) ────────────── */
  dp_f32_t *hist;      /**< History ring. Double-mapped, so a window that
                            spans the wrap is ONE contiguous pointer. This
                            object keeps its own rather than borrowing
                            acq's, which consumes every frame it processes
                            and has therefore released what is still
                            needed.                                        */
  uint64_t samples_fed; /**< Stream position: total samples ever pushed.
                             What makes an epoch stream-ABSOLUTE, and the
                             reason preamble_start is a quantity only this
                             object can compute.                           */

  /* ── The event describing the most recent window emitted ────────────── */
  uint64_t preamble_start; /**< Stream-absolute preamble start.             */
  double   doppler_hz_est; /**< Signed coarse Doppler, Hz.                  */
  double   doppler_res_hz; /**< Width of that estimate.                     */
  double   cn0_dbhz_est;   /**< C/N0 estimate, dB-Hz (saturating).          */
  double   doppler_rate_hz_s; /**< Refine's winning rate hypothesis, Hz/s. */

  /* ── Refine scratch (docs/design/dsss-burst-receiver.md §3.4) ───────── */
  double _Complex *cell_buf; /**< Refine's cells: dp_correlator_cell_corr_grid() of
                                 every candidate preamble POSITION (one code
                                 period each) at every Doppler cell inside
                                 the detecting engine's bin, position-major,
                                 `corr_len * max_cells`. Computed once; each
                                 candidate sums `reps` consecutive rows of
                                 one cell coherently. The statistic is
                                 ACQUISITION'S, evaluated at the settled
                                 code phase: refine resolves which
                                 repetition, nothing else (doppler#1502). */
  double *cell_f;           /**< Those cells' frequencies, Hz: `max_cells`. */
  double _Complex *rate_ph; /**< Refine's rate hypotheses as phasors over
                                 the preamble's periods, `rate_ph_n * reps`,
                                 built once at create.                    */
  size_t rate_ph_n;         /**< Rows of `rate_ph`; 1 without hypotheses.  */
  size_t max_cells;         /**< Doppler cells refine can need: the most an
                                 engine bin spans at depth `reps`, which is
                                 at D = 1 -- `2 * ceil(reps *
                                 DP_BURST_CAPTURE_REFINE_INTERP / 2) + 3`, plus
                                 the cells a rate hypothesis shifts the
                                 preamble's Doppler by, per side, when the
                                 engine searches rates.                   */
  size_t refine_span;  /**< Candidate offsets searched, in samples:
                            `(k_lo + k_hi + reps) * code_period`. Read it
                            rather than restating the formula -- the design
                            doc's own prose for it was 2.4x low at reps=5
                            until it was measured.

                            The merge test compares two resolved code
                            epochs -- burst START against burst START -- so
                            it bounds start-to-start separation, NOT the
                            dead air between bursts (doppler#1085). The gap
                            actually required is NOT
                            `max(0, refine_span - burst_len)` either: swept,
                            a pair needs about two code periods of dead air,
                            against the 32 samples that formula gives at the
                            test geometry (doppler#1172).                 */
  size_t corr_len;     /**< Candidate positions refine can score.         */
  size_t min_gap;      /**< Dead air a caller must leave BETWEEN bursts, in
                            samples -- edge to edge, not start to start.

                            DERIVED, and the derivation is the point. A
                            detection's anchor is the code epoch of whichever
                            frame detected, and acquisition's framing is not
                            aligned to the preamble, so the last frame that
                            can detect sits up to `reps * code_period` past
                            the true start (the detection lag,
                            docs/design/dsss-burst-receiver.md §7.1). CLAIM
                            merges two anchors closer than `refine_span`, so
                            with the first burst detected LATE and the second
                            EARLY the pair survives only when

                              gap >= refine_span + reps*P - burst_len

                            ZERO is a real answer -- a burst longer than
                            `refine_span + reps*P` needs no gap for the claim
                            rule's sake. It does not mean zero is wise: a
                            zero gap is a continuous stream rather than a
                            burst link (the design's own non-goal), and it
                            measures 88% at a geometry where this reads 0.

                            The prose this replaces said
                            `max(0, refine_span - burst_len)` and was short by
                            the whole detection-lag term -- 32 samples against
                            528 at the C suite's geometry (doppler#1172).   */
  size_t retain_span;  /**< Samples that must stay reachable: refine span +
                            one whole burst. Also the caller-facing minimum
                            TRAILING context -- a burst closer than this to
                            the end of what has been pushed is not emitted
                            until more samples arrive.                     */
  size_t chunk_max;    /**< Largest slice of one push processed at a time,
                            so any block size is accepted without the ring
                            overrunning its own retention.                 */
  size_t k_lo;         /**< Whole code periods searched BEFORE the anchor:
                            `3*reps + 2`, the detection lag's bound.      */
  size_t k_hi;         /**< ...and AFTER: `reps`. The detecting frame can
                            start before the preamble, so the anchor can be
                            up to `coherent_bins - 1` periods early. It was
                            2, and at reps=10 refine returned one period
                            early with a resolved-looking margin
                            (doppler#1181).                                 */

  /* ── Detections in flight ────────────────────────────────────────────
   * In ANCHOR ORDER, which set_state() checks, and emitted in that order:
   * an unshadowed detection whose window has arrived is emitted before
   * push() returns unless one queued ahead of it has not arrived, and one a
   * release() gave back after the push is emitted by the next push first. A
   * detection whose history is gone is swept, counted in `dropped` unless
   * it was shadowed. That is what bounds retention (see the trim rule in the
   * implementation). */
  dp_burst_capture_pending_t
        *q;       /**< Detections, anchor order; `q_cap` long.  */
  size_t q_cap;   /**< DERIVED, not a constant. Entries sit about
                       `refine_span` apart inside the history trim keeps,
                       so the count scales with burst_len/refine_span --
                       about 1 at a short-burst test geometry but 5.5x at a
                       real link. A fixed 8 silently dropped the hit AND the
                       rest of the batch on anything else.                 */
  size_t q_head;  /**< Index of the oldest entry.                          */
  size_t pending; /**< Detections held because their burst window has NOT
                       fully arrived -- the caller-facing "there is not
                       enough data yet" read-back. push() deliberately emits
                       nothing for these: a window is returned when it is
                       complete, not when it is guessed at. What it exists
                       for is the other end -- a caller closing a file while
                       this is non-zero is discarding a burst that would
                       have been captured.                                 */

  /* ── The windows of the LAST push ────────────────────────────────────
   * Scratch, deliberately NOT serialized: it describes the most recent
   * push() only, so keeping it out of the blob is what lets state_bytes()
   * stay a pure function of configuration.
   *
   * The windows are COPIED here rather than left in the ring. A window in
   * the ring is a borrow whose lifetime the retention rule would have to
   * extend across the whole call, and one push can complete several bursts
   * -- so the ring would have to hold every one of them at once, which its
   * derived capacity does not promise. The cost is one memcpy per BURST,
   * not per sample, which is a different order of magnitude from the copy
   * §6.1 weighs (that one is the whole stream). It is also what lets a C
   * consumer borrow a window through dp_burst_capture_window() and hand it
   * onward with no further copy. */
  dp_burst_capture_detection_t *det;     /**< Raw hits of the LAST push -- what
                                           the SEARCH found, before the claim
                                           rule and the suppression window.  */
  size_t                     det_cap; /**< Allocated records.               */
  size_t                     det_len; /**< Records the last push wrote.     */
  float _Complex *win;     /**< Emitted windows, burst_len apart.          */
  size_t          win_cap; /**< Allocated samples.                          */
  dp_burst_capture_event_t *ev; /**< One record per window returned. */
  size_t ev_cap;           /**< Allocated records.                          */
  size_t ev_len;           /**< Records the last push() wrote.              */
  uint8_t *released;       /**< Per row of `ev`: the consumer said "not a
                                burst". Scratch, like the rows.            */

  uint64_t suppress_until; /**< Detections below this stream position fall
                                inside a burst already EMITTED, so they are
                                the payload firing against the acquisition
                                code rather than new bursts. Armed when a
                                window is emitted -- refine resolved a start
                                here and this object handed out the whole
                                span, which is the fact it owns. Arming it
                                on every DETECTION instead let one spurious
                                hit blind the search for a whole burst and
                                discard the next real one (doppler#1004).
                                Coalescing the several frames of ONE
                                preamble is a separate job, done by
                                `refine_span` proximity plus a greatest-of
                                tie-break.                                 */
  uint64_t horizon;        /**< Scratch, inside push(): the stream position
                                a window must END by to count as arrived.
                                Claiming a detection first emits what was
                                complete when that detection was MADE, so
                                what a push returns follows stream time
                                rather than the caller's block size
                                (doppler#1527). UINT64_MAX outside the claim
                                loop; never serialized.                    */
  uint64_t suppress_base;  /**< `suppress_until` as the last push() began:
                                what EARLIER pushes' windows own, which a
                                release() of this push's window must not
                                give back.                                 */
  size_t acq_blob_max;     /**< Fixed upper bound on the acquisition child's
                                blob. state_bytes() must be a pure function
                                of CONFIGURATION -- jm's binding compares an
                                incoming blob's length against it -- yet both
                                the retained look-back and acq's own
                                unconsumed ring vary with the stream. Both
                                are therefore written into fixed-size regions
                                with a length prefix.                      */

  /* ── Persistence (docs/design/burst-capture.md §9) ───────────────────── */
  int backed;   /**< Non-zero when the ring's pages are a FILE's. Fixed at
                     create(), so state_bytes() stays a pure function of
                     configuration -- a backed blob and an in-RAM one are
                     different sizes on purpose, and neither restores into
                     the other.                                            */
  int recovered; /**< Non-zero when create() found the backing file already
                      holding a ring of exactly this geometry, so its
                      samples ARE the look-back. Zero when the file was
                      created or resized, which zeroes it -- and then a blob
                      claiming retained history has nothing to reach back
                      into, which set_state() refuses rather than resuming
                      into silence.                                        */

  /* ── Diagnostics ────────────────────────────────────────────────────
   * Mirrored from the engine at create() rather than read through it on
   * demand, because jm's declared warning needs a bare field on THIS
   * struct; the burst search (a `Correlator`) carries its own `underpowered`
   * field for the same reason. */
  int underpowered; /**< The search cannot meet the requested pd at this
                         cn0_dbhz and geometry. It still builds a
                         best-effort grid, so the symptom is bursts that are
                         never captured rather than an error.             */

  /* ── Bookkeeping ────────────────────────────────────────────────────── */
  uint64_t dropped;  /**< Samples of look-back discarded while a queued
                          detection still needed them -- the part of a dead
                          detection's span (one whose history is gone, so it
                          can never be emitted) behind the ring's tail.
                          push() never refuses input. A LOST BURST each, not
                          a statistic -- lifetime, survives reset().      */
  uint64_t n_bursts; /**< Windows emitted, lifetime.                       */
/*<<property_struct_fields>>*/
} dp_burst_capture_state_t;

/**
 * @brief Create a burst capture: acquisition, refine and retention behind
 *        one push().
 *
 * Give it the preamble -- one period of its SAMPLES -- and the geometry, say
 * how long a burst is, and stream samples in. It searches blindly, recovers
 * the exact preamble start, and hands back the burst's samples once they have
 * all arrived. A @p doppler_uncertainty wider than the native span
 * `+/- fs/(2n)` is searched in window tiles, and the event carries the
 * absolute Doppler, tile included (doppler#1512) -- for a preamble with a
 * single-peak ambiguity, such as a PN code. A Zadoff-Chu preamble cannot be
 * resolved past the native span: its delay-Doppler ridge correlates at full
 * magnitude at (k tiles, k*u^-1 samples) for every k, so keep its Doppler
 * inside the span.
 *
 * The look-back buffer is NOT a parameter. Its span is derived from the
 * geometry here (detection lag + refine search + the burst itself), because
 * every term is already known and a caller asked to size a history buffer is
 * a caller handed a way to lose bursts silently.
 *
 * Any repeated preamble: a chirp, a Zadoff-Chu sequence, shaped PSK, or a
 * PN code mapped by dp_bin_to_nrz() and held `spc` samples a chip (at
 * `fs = chip_rate*spc`). One chip is one sample: a period is
 * @p preamble_len samples.
 * Refine correlates each candidate position against the acquisition
 * engine's own reference row -- the preamble at unit RMS -- so there is
 * one replica of it (doppler#1470).
 *
 * @param preamble      One period of the preamble, @p preamble_len samples;
 *                      not all zero, every sample finite. Read, not kept.
 * @param preamble_len  Samples per repetition (>= 1).
 * @param burst_len     Samples in one burst -- what gets captured.
 * @param reps          Preamble repetitions (>= 1).
 * @param fs            Sample rate, Hz (> 0); 1 for normalized units.
 * @param cn0_dbhz      C/N0 the search is sized for, dB-Hz, of the
 *                      preamble's mean power: any finite value, or NaN
 *                      (DP_CORRELATOR_CN0_NONE) for no design point.
 * @param doppler_uncertainty  Doppler search half-range, Hz (0 = native).
 * @param pfa           Target false-alarm probability, in (0, 1).
 * @param pd            Target detection probability, in (0, 1).
 * @param noise_mode    CFAR reference: 0=mean, 1=median, 2=min, 3=max.
 * @param doppler_rate  Doppler rate, Hz/s (>= 0), that caps the
 *                      acquisition's coherent depth at
 *                      `f_epoch/sqrt(2*doppler_rate)` repetitions
 *                      (doppler#1482); 0 is no bound. With
 *                      @p rate_hypotheses > 1 it is the span instead.
 * @param rate_hypotheses  Doppler-rate hypotheses to search (0 = auto,
 *                      else 1 to DP_CORRELATOR_RATE_HYPS_MAX; auto picks the fewest the
 *                      span needs, see dp_correlator_create_burst(), and
 *                      dp_burst_capture_get_rate_hypotheses() reads the
 *                      choice); 1 searches none and
 *                      @p doppler_rate only caps the depth. Above 1 the
 *                      capture COMPENSATES the rate: `doppler_rate` is the
 *                      span `[-R, +R]`, the acquisition de-chirps its
 *                      coherent block at this many rates across it, and the
 *                      depth is bounded by the RESIDUAL, `R/(n - 1)` -- deeper
 *                      blocks, more sensitivity, about `n` times the per-dwell
 *                      cost, and a false-alarm budget split over the
 *                      hypotheses (dp_correlator_create_burst() owns the semantics).
 *                      Refine follows the engine: its coherent sum over the
 *                      preamble's periods tries the rates too, on a finer
 *                      grid because it integrates the whole preamble, and
 *                      its Doppler cells widen by the shift a rate puts
 *                      between the detecting dwell's middle and the
 *                      preamble's -- so a burst the engine found by rate is
 *                      placed by rate. Needs a non-zero @p doppler_rate (the
 *                      span). Measured: validate_acq_rate_pd.
 * @return Heap state, or NULL if any parameter is out of range.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> cap.burst_len
 * 512
 * >>> cap.retain_span == cap.refine_span + cap.burst_len
 * True
 *
 * A carrier that sweeps caps the coherent depth at its rate; searching
 * Doppler-rate hypotheses compensates it, and buys the depth back:
 *
 * >>> import warnings
 * >>> from doppler.wfm import zadoff_chu
 * >>> zc = zadoff_chu(5, 127)
 * >>> def make(**kw):
 * ...     with warnings.catch_warnings():
 * ...         warnings.simplefilter("ignore")   # under-powered, below
 * ...         return BurstCapture(zc, burst_len=2432, reps=16, fs=1.0,
 * ...                             cn0_dbhz=-12.5, doppler_rate=9e-7, **kw)
 * >>> make().doppler_bins, make().underpowered      # the rate caps it
 * (5, True)
 * >>> c = make(rate_hypotheses=9)
 * >>> c.rate_hypotheses, c.doppler_bins, c.underpowered
 * (9, 9, False)
 * @endcode
 */
dp_burst_capture_state_t *dp_burst_capture_create (
    const float _Complex *preamble, size_t preamble_len, size_t burst_len,
    size_t reps,
    double fs, double cn0_dbhz, double doppler_uncertainty, double pfa,
    double pd, int noise_mode, double doppler_rate, size_t rate_hypotheses);

/**
 * @brief Create a capture whose look-back lives in a FILE.
 *
 * Same object, same behaviour, one difference in where the history ring's
 * pages come from: they are a `MAP_SHARED` mapping of @p path, so the ring's
 * samples ARE the file's contents. There is no copy and no separate flush
 * path — the kernel writes the pages back, and `get_state()` forces the point
 * so a checkpoint and its history agree.
 *
 * Two things follow, and they are the reason to reach for this constructor:
 *
 * - **The blob stops carrying the look-back.** For an in-RAM capture the
 *   retained history IS the blob (measured 2026-10-10: 8.47 MB at a
 *   1029-symbol frame, 33.64 MB at 8029). Backed, `state_bytes()` is the
 *   detection queue plus the acquisition child (83-88 kB there), because the
 *   samples are already durable and the blob only has to name where in the
 *   ring they sit.
 * - **The history outlives the process.** Point a new capture at the same
 *   path and the samples are there; restore the blob and it reaches back
 *   across the restart into a burst that began before it.
 *
 * The file is created if absent and truncated to the ring's mapped size,
 * which zeroes it. An existing file of exactly that size is adopted as it
 * stands. That size is the capacity in bytes,
 * `capacity * sizeof(float _Complex)`, rounded up to a whole page -- do not
 * compute it from `burst_len`. The blob saves exactly the capacity in bytes;
 * on a large-page system the file can be bigger.
 *
 * A blob from a backed capture does NOT restore into an in-RAM one, or the
 * reverse: `state_bytes()` differs, so jm's length check rejects it. That is
 * the intent — they are different configurations, and silently accepting one
 * for the other would resume a capture whose history was somewhere else.
 *
 * @param path          File to back the ring with; not NULL and not empty.
 * @param preamble      One period of the preamble, @p preamble_len samples.
 * @param preamble_len  Samples per repetition (>= 1).
 * @param burst_len     Samples in one burst -- what gets captured.
 * @param reps          Preamble repetitions (>= 1).
 * @param fs            Sample rate, Hz (> 0).
 * @param cn0_dbhz      C/N0 the search is sized for, dB-Hz: any finite
 *                      value, or NaN (DP_CORRELATOR_CN0_NONE) for no design point.
 * @param doppler_uncertainty  Doppler search half-range, Hz (0 = native).
 * @param pfa           Target false-alarm probability, in (0, 1).
 * @param pd            Target detection probability, in (0, 1).
 * @param noise_mode    CFAR reference: 0=mean, 1=median, 2=min, 3=max.
 * @param doppler_rate  Doppler rate, Hz/s (>= 0), that caps the
 *                      acquisition's coherent depth at
 *                      `f_epoch/sqrt(2*doppler_rate)` repetitions
 *                      (doppler#1482); 0 is no bound. With
 *                      @p rate_hypotheses > 1 it is the span instead.
 * @param rate_hypotheses  Doppler-rate hypotheses to search; see
 *                      dp_burst_capture_create().
 * @return Heap state, or NULL if a parameter is out of range or the file
 *         could not be opened, sized or mapped.
 *
 * @code
 * >>> import numpy as np, tempfile, os
 * >>> from doppler.acquire import BurstCapture, PersistentBurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> path = os.path.join(tempfile.mkdtemp(), "ring.cf32")
 * >>> cap = PersistentBurstCapture(path, pre, burst_len=512,
 * ...                             reps=4, fs=2e6)
 * >>> ram = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> _ = cap.push(np.zeros(4096, dtype=np.complex64))
 * >>> # the look-back is in the file, so the blob stops carrying the
 * >>> # ring: twice retain_span rounded up to a power of two, 8 B a sample
 * >>> ring = 1 << (2 * ram.retain_span - 1).bit_length()
 * >>> ram.state_bytes() - cap.state_bytes() == ring * 8
 * True
 * >>> os.path.getsize(path) >= ring * 8   # rounded up to a page
 * True
 * @endcode
 */
dp_burst_capture_state_t *dp_burst_capture_create_backed (
    const char *path, const float _Complex *preamble, size_t preamble_len,
    size_t burst_len, size_t reps, double fs, double cn0_dbhz,
    double doppler_uncertainty, double pfa, double pd, int noise_mode,
    double doppler_rate, size_t rate_hypotheses);

/**
 * @brief Release a capture and everything it owns. NULL-safe.
 * @param state  Capture from either create, or NULL.
 */
void dp_burst_capture_destroy (dp_burst_capture_state_t *state);

/**
 * @brief Return to the searching state.
 *
 * Resets the embedded acquisition, rewinds the history ring, clears every
 * queued detection and every read-back. Construction parameters are
 * untouched; `dropped` and `n_bursts` deliberately survive, because a lost
 * burst stays lost and a lifetime count is a lifetime count.
 *
 * @param state  Capture. Must be non-NULL.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> cap.push(np.zeros(4096, dtype=np.complex64)).size
 * 0
 * >>> cap.reset()
 * >>> cap.pending
 * 0
 * @endcode
 */
void dp_burst_capture_reset (dp_burst_capture_state_t *state);

/**
 * @brief Upper bound on samples push() can return for @p x_len input.
 *
 * Distinct bursts cannot overlap, so `x_len` samples complete at most
 * `x_len/burst_len + 1` of them, plus whatever is already queued.
 *
 * @param state  Capture. Must be non-NULL.
 * @param x_len  Samples the next push() will be given.
 * @return `(x_len/burst_len + 1 + queue capacity) * burst_len` samples.
 */
size_t dp_burst_capture_push_max_out (dp_burst_capture_state_t *state,
                                   size_t x_len);

/**
 * @brief Stream samples; get back every burst whose window has arrived.
 *
 * Windows are concatenated: burst `i` occupies `burst_len` samples starting
 * at `i*burst_len`, and events() returns the matching record for each. Every
 * sample of @p x is consumed. An empty return is normal -- it means no burst
 * completed in this call.
 *
 * It aborts the process in two places, both a defect in this object and
 * neither reachable from any input or from any blob set_state() accepts: a
 * history ring with no room after trim (the bound in the implementation's
 * trim proves room), and an acquisition call that took nothing while input
 * was left (each call starts with its result empty, and a push with its
 * result empty takes at least the next frame, or the rest as carry). Each
 * stops rather than spinning forever -- and in a Python host it ends the
 * interpreter.
 *
 * @param state    Capture.
 * @param x        Input samples, @p x_len long.
 * @param x_len    Samples in @p x.
 * @param out      Written with the completed windows; may be NULL to drop.
 * @param max_out  Capacity of @p out, in samples.
 * @return Samples written -- always a multiple of `burst_len`.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> win = cap.push(np.zeros(4096, dtype=np.complex64))
 * >>> win.size % cap.burst_len        # whole windows, never a partial
 * 0
 * >>> win.size                        # silence, so no burst completed
 * 0
 * @endcode
 */
size_t dp_burst_capture_push (dp_burst_capture_state_t *state,
                           const float _Complex *x, size_t x_len,
                           float _Complex *out, size_t max_out);

/**
 * @brief Raw detections available from the last push(). @p n is ignored.
 * @param state  Capture. Must be non-NULL.
 * @param n      Ignored: the count is the last push's, not a request.
 * @return Rows detections() can copy out now (0 before any push).
 */
size_t dp_burst_capture_detections_max_out (dp_burst_capture_state_t *state,
                                         size_t n);

/**
 * @brief Every hit the search made in the last push(), unfiltered.
 *
 * BEFORE the claim rule and the suppression window: several rows can name one
 * preamble, and a row can be a false alarm. That is the point -- this is what
 * acquisition FOUND, and `events()` is what survived. Valid until the next
 * push(), reset() or set_state().
 *
 * @param state    Capture. Must be non-NULL.
 * @param n        Ignored (the binding's request size).
 * @param out      Destination rows; may be NULL to copy nothing (the
 *                 count is still returned).
 * @param max_out  Capacity of @p out, in rows.
 * @return min(detections held, @p max_out): the rows copied, or with a
 *         NULL @p out the rows that would have been.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> _ = cap.push(np.zeros(4096, dtype=np.complex64))
 * >>> # what the search found, against what became a burst
 * >>> len(cap.detections()) >= len(cap.events())
 * True
 * @endcode
 */
size_t dp_burst_capture_detections (dp_burst_capture_state_t *state, size_t n,
                                 dp_burst_capture_detection_t *out,
                                 size_t max_out);

/**
 * @brief Records available from the last push(). @p n is ignored.
 * @param state  Capture. Must be non-NULL.
 * @param n      Ignored: the count is the last push's, not a request.
 * @return Event rows events() can copy out now: one per window returned.
 */
size_t dp_burst_capture_events_max_out (dp_burst_capture_state_t *state, size_t n);

/**
 * @brief The event record for each burst the last push() returned.
 *
 * Row `i` describes the window at `i*burst_len`. Valid until the next
 * push(), reset() or set_state().
 *
 * @param state    Capture. Must be non-NULL.
 * @param n        Ignored (the binding's request size).
 * @param out      Destination rows; may be NULL to copy nothing (the
 *                 count is still returned).
 * @param max_out  Capacity of @p out, in rows.
 * @return min(windows of the last push, @p max_out): the rows copied, or
 *         with a NULL @p out the rows that would have been.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> win = cap.push(np.zeros(4096, dtype=np.complex64))
 * >>> len(cap.events()) == win.size // cap.burst_len
 * True
 * @endcode
 */
size_t dp_burst_capture_events (dp_burst_capture_state_t *state, size_t n,
                             dp_burst_capture_event_t *out, size_t max_out);

/**
 * @brief Windows the last push() completed.
 *
 * The C consumer's face, and the reason a composing object pays no second
 * copy: dp_burst_capture_window() borrows straight out of the scratch that
 * push() filled.
 *
 * @param state  Capture. Must be non-NULL.
 * @return Number of windows (and events) the last push() completed.
 */
size_t dp_burst_capture_ready (const dp_burst_capture_state_t *state);

/**
 * @brief Borrow window @p i of the last push(), or NULL if out of range.
 *
 * Contiguous, `burst_len` samples, valid until the next push(), reset() or
 * set_state(). The caller must not free it.
 *
 * @param state  Capture. Must be non-NULL.
 * @param i      Window index, 0 .. dp_burst_capture_ready() - 1.
 * @return Borrowed pointer to the window's samples, or NULL.
 */
const float _Complex *dp_burst_capture_window (const dp_burst_capture_state_t *state,
                                           size_t i);

/**
 * @brief Borrow event @p i of the last push(), or NULL if out of range.
 * @param state  Capture. Must be non-NULL.
 * @param i      Event index, 0 .. dp_burst_capture_ready() - 1.
 * @return Borrowed record, valid until the next push(), reset() or
 *         set_state(); NULL when @p i is out of range.
 */
const dp_burst_capture_event_t *
dp_burst_capture_event_at (const dp_burst_capture_state_t *state, size_t i);

/**
 * @brief Give back the span that window @p i of the last push() claimed.
 *
 * An emitted window owns its whole span: a detection inside it is the
 * payload firing against the acquisition code, not a new burst, so it is
 * HELD rather than reported. Whether the window WAS a burst is a verdict this
 * object cannot reach -- it stops at samples; error detection, whatever form
 * the frame gives it, is the consumer's -- so
 * a consumer that knows better calls this for that window, and the held
 * detections are searched again on the next push(). Unreleased, they are
 * dropped when the next push() begins, which is exactly the behaviour a
 * consumer with no verdict always had.
 *
 * What it prevents (doppler#1181): a spurious window ending just after a
 * real burst begins used to swallow that burst's first detections -- the
 * receiver's own design says only a DECODED burst may own a span (§10.3,
 * doppler#1004), and the capture underneath had been owning it on emission.
 *
 * Must be called BEFORE the next push(): `i` indexes THIS push's windows.
 *
 * @param state  Capture. Must be non-NULL.
 * @param i      Window index from the last push().
 * @return DP_OK, or DP_ERR_INVALID if @p i is not a window of the last push().
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> _ = cap.push(np.zeros(4096, dtype=np.complex64))
 * >>> cap.release(0)   # no window 0 in a quiet push
 * Traceback (most recent call last):
 *   ...
 * ValueError: release failed (rc=-4)
 * @endcode
 */
int dp_burst_capture_release (dp_burst_capture_state_t *state, size_t i);

/**
 * @brief Pin the embedded acquisition's search grid directly.
 *
 * The escape hatch for a caller who wants a specific (doppler_bins,
 * n_noncoh). Forwards to the engine, with one refusal of this object's own:
 * a grid whose anchor can lag the preamble by more than refine reaches --
 * `n_noncoh * doppler_bins` code periods against `k_lo` -- is rejected
 * rather than accepted and silently mis-refined. Acquisition stamps a hit at
 * the end of the LAST accumulated look, so every look past the one holding
 * the preamble moves the anchor a whole frame later; a burst has one frame
 * of preamble, so `n_noncoh = 1` is the grid a capture wants and the sizer
 * now always picks (doppler#1181).
 *
 * @param state         Capture. Must be non-NULL.
 * @param doppler_bins  Coherent depth to pin (see
 *                      dp_correlator_configure_search_raw()).
 * @param n_noncoh      Non-coherent looks to pin; `n_noncoh *
 *                      doppler_bins` must not exceed the refine reach.
 * @return DP_OK; DP_ERR_INVALID if this object or the engine refused the
 *         grid; DP_ERR_MEMORY if the engine's rebuild could not allocate
 *         (it keeps its prior grid).
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.acquire import BurstCapture
 * >>> code = np.array([1, 1, 1, 0, 1, 0, 0], dtype=np.uint8)
 * >>> pre = np.repeat(np.where(code, -1.0, 1.0), 2).astype(np.complex64)
 * >>> cap = BurstCapture(pre, burst_len=512, reps=4, fs=2e6)
 * >>> cap.configure_search_raw(4, 1)   # 4 Doppler bins, coherent only
 * @endcode
 */
int dp_burst_capture_configure_search_raw (dp_burst_capture_state_t *state,
                                        size_t doppler_bins,
                                        size_t n_noncoh);

/* ── Serializable state — the elastic / pure-transducer face ──────────── */

/* ── The search this capture will do, as numbers ──────────────────────
 *
 * A capture is only as good as the search under it, and a caller sizing a
 * link needs to see that search rather than infer it. These forward the
 * engine's own figures: what a detection must clear, how deep the sizer
 * went, and how wide in Doppler and code phase it will look.
 *
 * They are read-backs, not knobs -- every one is derived at create() from
 * the parameters above, and `configure_search_raw()` is the one call that
 * moves them. */

/** @brief Dead air a caller must leave between bursts, edge to edge.
 *  @param state  Capture. Must be non-NULL.
 *  @return The minimum gap in samples, fixed at create. */
size_t dp_burst_capture_get_min_gap (const dp_burst_capture_state_t *state);

/** @brief Coherent detection gate; in force when `n_noncoh == 1`.
 *  @param state  Capture. Must be non-NULL.
 *  @return The engine's raw per-cell Rayleigh amplitude threshold. */
double dp_burst_capture_get_eta (const dp_burst_capture_state_t *state);
/** @brief Non-coherent gate; in force only when `n_noncoh > 1`, which a
 *  burst search never chooses (it reads 0 unless a pin sets looks).
 *  @param state  Capture. Must be non-NULL.
 *  @return The engine's non-coherent CFAR threshold, or 0. */
double dp_burst_capture_get_eta_nc (const dp_burst_capture_state_t *state);
/** @brief Correlation kept, worst case, by a burst landing between bins.
 *  @param state  Capture. Must be non-NULL.
 *  @return The engine's straddle_loss: an amplitude derating factor
 *          (linear; 20*log10 of it is the loss in dB). */
double dp_burst_capture_get_straddle_loss (const dp_burst_capture_state_t *state);
/** @brief Detection probability of one dwell wholly inside the preamble.
 *  @param state  Capture. Must be non-NULL.
 *  @return Predicted Pd, 0 to 1; NAN when no design C/N0 was given. */
double dp_burst_capture_get_pd_predicted (const dp_burst_capture_state_t *state);
/** @brief Detection probability of one burst: any dwell its preamble spans,
 *         at a uniform alignment (doppler#1498). What `underpowered` reads.
 *
 * It models the ENGINE; what refine loses afterwards is not in the model.
 * Measured on a Zadoff-Chu 127 x 8 preamble at every depth, the capture
 * delivers at least this at a 0.6 design point and at 0.9 (the default
 * `pd`): its loss against the engine is refine naming the wrong repetition,
 * about 2% of trials (native/validation/capture_dwell_pd.c; validation
 * report §2.8). Until doppler#1519 it also lost a code phase along the ZC
 * delay-Doppler ridge and fell 0.026 short at 0.9.
 *
 * @param state  Capture. Must be non-NULL.
 * @return Predicted per-burst Pd, 0 to 1; NAN with no design C/N0 or
 *         with n_noncoh > 1. */
double dp_burst_capture_get_pd_burst (const dp_burst_capture_state_t *state);
/** @brief The preamble's peak sidelobe level, dB: dp_correlator_psl_db() of the
 *         engine. A burst clearing the threshold by more than `-psl_db`
 *         also detects its own sidelobe, outside the peak zone; -INFINITY
 *         for a perfect sequence.
 *  @param state  Capture. Must be non-NULL.
 *  @return Peak sidelobe level in dB, or -INFINITY. */
double dp_burst_capture_get_psl_db (const dp_burst_capture_state_t *state);
/** @brief Doppler rate (Hz/s) the coherent depth is bounded against; 0 is
 *         no bound.
 *  @param state  Capture. Must be non-NULL.
 *  @return The declared Doppler rate, Hz/s. */
double dp_burst_capture_get_doppler_rate (const dp_burst_capture_state_t *state);
/** @brief Doppler-rate hypotheses searched; 1 is none -- `doppler_rate` then
 *         only caps the coherent depth.
 *  @param state  Capture. Must be non-NULL.
 *  @return Rate hypotheses on the acquisition grid (>= 1). */
size_t dp_burst_capture_get_rate_hypotheses (
    const dp_burst_capture_state_t *state);
/** @brief Doppler hypotheses searched: the coherent depth, or the window-tile
 *         count past the native span -- dp_correlator_grid_bins() (doppler#1512).
 *  @param state  Capture. Must be non-NULL.
 *  @return Doppler hypotheses on the grid. */
size_t dp_burst_capture_get_doppler_bins (const dp_burst_capture_state_t *state);
/** @brief Non-coherent looks combined per decision.
 *  @param state  Capture. Must be non-NULL.
 *  @return The engine's n_noncoh (1 unless pinned). */
size_t dp_burst_capture_get_n_noncoh (const dp_burst_capture_state_t *state);
/** @brief Code-phase hypotheses per Doppler row.
 *  @param state  Capture. Must be non-NULL.
 *  @return The engine's code_bins, in samples. */
size_t dp_burst_capture_get_code_bins (const dp_burst_capture_state_t *state);
/** @brief Unambiguous Doppler half-range, Hz (+/- this).
 *  @param state  Capture. Must be non-NULL.
 *  @return The engine's native Doppler half-range, Hz. */
double dp_burst_capture_get_doppler_span_hz (const dp_burst_capture_state_t *state);

/** @brief Bytes one blob occupies: a pure function of CONFIGURATION.
 *  @param state  Capture. Must be non-NULL.
 *  @return Blob size in bytes. Differs between a backed capture (no
 *          look-back samples) and an in-RAM one; changes only with
 *          configure_search_raw(). */
size_t dp_burst_capture_state_bytes (const dp_burst_capture_state_t *state);
/** @brief Serialize into @p blob, which must be state_bytes() long.
 *  @param state  Capture. Must be non-NULL.
 *  @param blob   Destination of dp_burst_capture_state_bytes() bytes. */
void dp_burst_capture_get_state (const dp_burst_capture_state_t *state, void *blob);
/**
 * @brief Restore from @p blob.
 *
 * @param state  Capture of the same configuration and flavor as the writer.
 * @param blob   A blob from dp_burst_capture_get_state().
 * @return DP_OK or DP_ERR_INVALID.
 *
 * A refusal writes nothing of the capture: every check runs before any of it
 * is written. The acquisition child is restored to check where it stands,
 * and on a mismatch handed its own blob back, which resets the acq
 * read-backs no blob carries (`dwells`, `surface_at`). So the capture's next
 * get_state() is byte-identical to its last, and its next push() is the one
 * it would have made.
 *
 * A wrong-object, wrong-version, wrong-size or foreign-endian blob is
 * refused, never reinterpreted; so is a blob from the other flavour (a
 * backed and an in-RAM capture have different `state_bytes()`). A backed
 * capture restores POSITIONS only -- the samples are the file's -- so it
 * also refuses a blob whose retained span the file cannot hold: a file
 * create() made fresh that this capture has not written that far into,
 * or a span the ring has since wrapped past (more than the ring's
 * capacity pushed since the checkpoint). A capture restoring a checkpoint
 * it took itself is the normal case and is accepted (doppler#1190):
 * `set_state(blob) -> push(chunk) -> get_state()` per call is a service
 * shape this object supports, on both flavours.
 *
 * The blob holds all the look-back the ring held, so a capture resumes with
 * every burst it would have emitted. A blob is checked rather than trusted:
 * a stream position below 2^63 and a suppression span that ends by it; the
 * queue's phases within their array, its readings finite, its anchors in
 * order and none past the stream position, and a refined start within the
 * range refine chooses from; a look-back no longer than the stream; and an
 * acquisition child that fits its region and stands at the same stream
 * position as the capture. A queued entry its look-back
 * cannot reach is dropped -- counted in `dropped` if it was a burst,
 * uncounted if it was shadowed -- as a forged blob can name one.
 *
 * @return DP_OK; DP_ERR_INVALID for a blob refused above; DP_ERR_MEMORY
 *         when the acquisition child's blob is at another carrier and the
 *         rebuild it needs cannot allocate. A refused blob, either way,
 *         changes nothing.
 */
int dp_burst_capture_set_state (dp_burst_capture_state_t *state, const void *blob);

/**
 * @brief Stream-absolute sample index the most recent window's preamble
 *        starts at.
 *
 * Never late is refine's design goal, not a guarantee: refine takes the
 * strongest whole-period position over a range reaching both sides of the
 * anchor, so at low C/N0 it can pick a wrong repetition, early or late.
 *
 * @param state  Capture. Must be non-NULL.
 * @return The start sample; 0 before the first window and after reset().
 */
uint64_t dp_burst_capture_get_preamble_start(const dp_burst_capture_state_t *state);
/**
 * @brief Signed coarse Doppler estimate of the most recent window, Hz.
 *
 * Acquisition's bin, folded by the fftfreq convention.
 *
 * @param state  Capture. Must be non-NULL.
 * @return Doppler estimate in Hz; 0 before the first window.
 */
double dp_burst_capture_get_doppler_hz_est(const dp_burst_capture_state_t *state);
/**
 * @brief Acquisition's native Doppler bin width, Hz.
 *
 * Read from the engine, so it is valid from create on, before any burst.
 * dp_burst_capture_get_doppler_hz_est() is the center of a bin this wide,
 * so it places the true Doppler only to within half this width either
 * side.
 *
 * @param state  Capture. Must be non-NULL.
 * @return Bin width, Hz.
 */
double dp_burst_capture_get_doppler_res_hz(const dp_burst_capture_state_t *state);
/**
 * @brief Estimated C/N0 of the most recent window, dB-Hz.
 *
 * Backed out of the hit's test statistic. It tracks the true C/N0 while
 * receiver noise dominates the CFAR noise estimate, and saturates at the
 * code's autocorrelation-sidelobe floor once the true C/N0 is higher.
 *
 * @param state  Capture. Must be non-NULL.
 * @return C/N0 estimate, dB-Hz; 0 before the first window.
 */
double dp_burst_capture_get_cn0_dbhz_est(const dp_burst_capture_state_t *state);
/**
 * @brief Refine's winning Doppler-rate hypothesis for the most recent
 *        window, Hz/s.
 * @param state  Capture. Must be non-NULL.
 * @return The rate, Hz/s; 0 without a declared rate or before the first
 *         window.
 */
double dp_burst_capture_get_doppler_rate_hz_s(const dp_burst_capture_state_t *state);
/**
 * @brief Detections held because their burst window has not fully arrived.
 *
 * Non-zero means stopping now discards a burst that would have been
 * captured. Detections shadowed by an emitted window are not counted.
 *
 * @param state  Capture. Must be non-NULL.
 * @return Queued, unshadowed detections.
 */
size_t dp_burst_capture_get_pending(const dp_burst_capture_state_t *state);
/**
 * @brief Samples of look-back discarded while a queued detection still
 *        needed them, lifetime.
 *
 * 0 on a live stream; non-zero means a lost burst. Survives reset().
 *
 * @param state  Capture. Must be non-NULL.
 * @return Dropped samples since create.
 */
uint64_t dp_burst_capture_get_dropped(const dp_burst_capture_state_t *state);
/**
 * @brief Windows emitted, lifetime. Survives reset().
 * @param state  Capture. Must be non-NULL.
 * @return Windows emitted since create (or as restored by set_state()).
 */
uint64_t dp_burst_capture_get_n_bursts(const dp_burst_capture_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* BURST_CAPTURE_CORE_H */

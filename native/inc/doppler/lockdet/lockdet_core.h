/**
 * @file lockdet_core.h
 * @brief Portable lock detector — level + time hysteresis over any scalar
 *        lock metric, embeddable in every loop that makes a lock decision.
 *
 * A tracking loop that computes a lock statistic (a CFAR ratio, a coherence
 * metric, an error variance) still needs a *decision rule*: when is the
 * statistic "high enough, long enough" to declare lock, and "low enough,
 * long enough" to drop it? This component is that rule, factored out once:
 *
 *  - **Level hysteresis**: separate declare (@c up_thresh) and drop
 *    (@c down_thresh) thresholds. With `up_thresh >= down_thresh` the band
 *    between them is sticky in both directions — a metric wobbling around a
 *    single threshold cannot chatter the flag.
 *  - **Time hysteresis**: @c n_up consecutive looks above @c up_thresh to
 *    declare, @c n_down consecutive looks below @c down_thresh to drop. A
 *    single contrary look resets the run (consecutive, not cumulative), so
 *    the verify counts compose probabilistically. At per-look false-alarm
 *    rate p the false-declare rate per look is
 *    `p^n_up * (1 - p) / (1 - p^n_up)`, whose reciprocal is exactly
 *    det_verify_delay(p, n_up), the mean looks to a declare. `p^n_up`
 *    alone is the **p -> 0 limit** of that, and is what
 *    dp_det_verify_count() sizes against -- correct to 0.001% at p = 1e-5,
 *    10% at p = 0.1, and **+87% at p = 0.5 with n_up = 4**. Use it as the
 *    budget (it errs high, so it over-provisions n_up) and
 *    dp_det_verify_delay() for the number a caller actually observes.
 *    Measured across p from 0.1 to 0.5 and n_up from 1 to 4:
 *    native/validation/lockdet_verify.c.
 *
 *    (Both the formula and those ranges are written without an indented
 *    block or square brackets on purpose: mkdoxy renders this comment into
 *    markdown, where an indented line is swallowed into the paragraph
 *    before it and a bare `p in [0.1, 0.5]` parses as a link reference and
 *    fails the --strict docs build.)
 *
 *  - **Non-finite looks**: a NaN look is a **miss in both states** — it never
 *    advances a declare, and while locked it advances the drop run like any
 *    other miss, so a metric that goes NaN drops the lock after @c n_down
 *    rather than holding it lit. An unknown lock is not a lock. The policy is
 *    not implemented here: the look is passed through util_core.h's
 *    dp_saturate(), whose @c nan_to parameter documents a lock statistic as the
 *    caller that wants the floor. Only NaN is unordered — the infinities are
 *    ordinary looks (+inf a hit, -inf a miss), and the exclusive edges are
 *    unchanged.
 *
 * The state struct is **public** so a tracker embeds it by value (no heap)
 * and drives it with dp_lockdet_init()/dp_lockdet_step() — e.g. the DLL steps one
 * on its CFAR statistic each N-look decision, the MPSK receiver steps one on
 * the carrier lock metric each recovered symbol. dp_lockdet_create() is the
 * heap path used by the Python wrapper. Pointer-free POD: it rides an
 * embedding composer's whole-struct state snapshot with no extra packing.
 *
 * Lifecycle: `create -> (step / steps / configure / reset)* -> destroy`
 *
 * @code
 * dp_lockdet_state_t d;
 * dp_lockdet_init (&d, 1.5, 1.2, 2, 3);       // declare: 2 looks > 1.5
 * dp_lockdet_reset (&d);                      // cnt = 0, locked = 0
 * double metric = 2.0;                      // one lock-metric look
 * int locked = dp_lockdet_step (&d, metric);  // one look -> current flag
 * @endcode
 */
#ifndef DP_LOCKDET_CORE_H
#define DP_LOCKDET_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/util/util_core.h" /* dp_saturate() — the NaN policy, shared */
#include <math.h>
#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Lock-detector state (embeddable by value; pointer-free POD).
   */
  typedef struct
  {
    double up_thresh;   /**< declare side: hit when metric > up_thresh.   */
    double down_thresh; /**< drop side: miss when metric < down_thresh.   */
    uint32_t n_up;      /**< consecutive hits required to declare (>= 1). */
    uint32_t n_down;    /**< consecutive misses required to drop (>= 1).  */
    uint32_t cnt;       /**< running consecutive-look verify counter.     */
    int locked;         /**< current decision (1 = locked).               */
    double interval;    /**< samples between checks; 0 = not stated.      */
    double p_miss;      /**< chance a check misses, signal present.       */
    double p_false;     /**< chance a check passes, on noise.             */
  } dp_lockdet_state_t;

  /**
   * @brief Whether three rates are ones a detector can state.
   *
   * The one predicate dp_lockdet_set_rates() and dp_lockdet_state_ok()
   * both ask, so a blob cannot carry rates the setter would refuse.
   *
   * @param interval  Time between checks.
   * @param p_miss    Chance that one check misses, signal present.
   * @param p_false   Chance that one check passes, on noise.
   * @return Non-zero when the interval is finite and positive and both
   *         chances lie strictly between 0 and 1.
   */
  JM_FORCEINLINE int
  dp_lockdet_rates_ok (double interval, double p_miss, double p_false)
  {
    return isfinite (interval) && interval > 0.0 && p_miss > 0.0
           && p_miss < 1.0 && p_false > 0.0 && p_false < 1.0;
  }

  /**
   * @brief A lock-detector state a blob may carry: a decision that is 0
   *        or 1, and rates that could have been stated.
   *
   * step() only ever stores 0 or 1, so a decision of 7 is a forged blob,
   * not a state: it surfaced as `locked` and read back through every
   * embedder (#2142). The by-value embedders that refuse a snapshot this
   * rejects are carrier_nda, costas and symsync. dll, ratesync, mpsk_receiver
   * and the async sym_lockdet do not yet; they are on #2142's checklist.
   * The counts are not checked:
   * init() clamps them to >= 1, but an embedding holds the all-zero state
   * until its init runs, and that round-trips (a count of 0 steps as 1).
   *
   * @param s  Decoded detector state. Must be non-NULL.
   * @return Non-zero when `locked` is 0 or 1 and the rates are either all
   *         unstated (0) or ones dp_lockdet_set_rates() accepts.
   */
  JM_FORCEINLINE int
  dp_lockdet_state_ok (const dp_lockdet_state_t *s)
  {
    if (!(s->locked == 0 || s->locked == 1))
      return 0;
    return dp_lockdet_rates_ok (s->interval, s->p_miss, s->p_false)
           || (s->interval == 0.0 && s->p_miss == 0.0 && s->p_false == 0.0);
  }

  /**
   * @brief A lock detector's RULE: its levels and verify counts, without its
   *        running count or decision.
   *
   * What a caller plotting a lock statistic needs beside it: the level the
   * statistic must exceed to count a hit, the level it must fall under to
   * count a miss, and how many consecutive of each move the decision. A
   * statistic that crosses @c up_thresh fewer than @c n_up times in a row
   * declares nothing; the decision probe shows where the rule actually
   * fired, and this says why.
   */
  typedef struct
  {
    double   up_thresh;   /**< hit when the metric is above this.          */
    double   down_thresh; /**< miss when the metric is below this.         */
    uint32_t n_up;        /**< consecutive hits that declare.              */
    uint32_t n_down;      /**< consecutive misses that drop.               */
  } dp_lockdet_rule_t;

  /**
   * @brief The rule a lock detector decides by, read from its state.
   *
   * The one reader every embedding object's `get_*lock_rule()` returns
   * through, so the four fields are copied in one place.
   *
   * @param s  Must be non-NULL.
   * @return Its thresholds and verify counts.
   * @code
   * dp_lockdet_state_t d;
   * dp_lockdet_init (&d, 0.85, 0.78, 8, 32);
   * dp_lockdet_rule_t r = dp_lockdet_rule (&d);
   * // r.up_thresh 0.85, r.down_thresh 0.78, r.n_up 8, r.n_down 32
   * @endcode
   */
  JM_FORCEINLINE dp_lockdet_rule_t
  dp_lockdet_rule (const dp_lockdet_state_t *s)
  {
    dp_lockdet_rule_t r;
    r.up_thresh   = s->up_thresh;
    r.down_thresh = s->down_thresh;
    r.n_up        = s->n_up;
    r.n_down      = s->n_down;
    return r;
  }

  /**
   * @brief Initialise a lock detector in place (no allocation).
   *
   * Stores the thresholds and verify counts (each count clamped to >= 1; a
   * count of 1 means no time hysteresis on that side). Does **not** touch
   * @c cnt / @c locked, so it doubles as a reconfigure that preserves the
   * current decision. Use this for a `dp_lockdet_state_t` embedded by value;
   * dp_lockdet_create() is calloc + dp_lockdet_init().
   *
   * It clears the rates dp_lockdet_set_rates() stated: they were true of the
   * old thresholds, so whoever re-tunes the detector states them again.
   *
   * @param state        Must be non-NULL.
   * @param up_thresh    Declare threshold (hit when metric > up_thresh).
   * @param down_thresh  Drop threshold (miss when metric < down_thresh);
   *                     choose <= up_thresh for level hysteresis.
   * @param n_up         Consecutive hits to declare; clamped to >= 1.
   * @param n_down       Consecutive misses to drop; clamped to >= 1.
   */
  void dp_lockdet_init(dp_lockdet_state_t *state, double up_thresh,
                    double down_thresh, uint32_t n_up, uint32_t n_down);

  /**
   * @brief Create a lockdet instance.
   * @param up_thresh    Declare threshold (hit when metric > up_thresh).
   * @param down_thresh  Drop threshold (miss when metric < down_thresh).
   * @param n_up         Consecutive hits to declare; clamped >= 1 (default 1).
   * @param n_down       Consecutive misses to drop; clamped >= 1 (default 1).
   * @return Heap-allocated state, or NULL on allocation failure.
   * @note Caller must call dp_lockdet_destroy() when done.
   */
  dp_lockdet_state_t *dp_lockdet_create(double up_thresh, double down_thresh,
                                  uint32_t n_up, uint32_t n_down);

  /**
   * @brief Destroy a lockdet instance and release all memory.
   * @param state  May be NULL.
   */
  void dp_lockdet_destroy(dp_lockdet_state_t *state);

  /**
   * @brief Re-tune thresholds and verify counts; preserve the decision.
   *
   * The current @c locked flag survives (a live lock is not dropped by a
   * re-tune); the in-flight verify counter is cleared so the next run is
   * counted entirely under the new config.
   *
   * @param state        Must be non-NULL.
   * @param up_thresh    Declare threshold (hit when metric > up_thresh).
   * @param down_thresh  Drop threshold (miss when metric < down_thresh).
   * @param n_up         Consecutive hits to declare; clamped to >= 1.
   * @param n_down       Consecutive misses to drop; clamped to >= 1.
   * @code
   * >>> from doppler.detection import LockDet
   * >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)
   * >>> d.configure(up_thresh=3.0, down_thresh=2.5, n_up=1, n_down=1)
   * >>> d.up_thresh          # thresholds re-tuned in place
   * 3.0
   * >>> d.step(4.0)          # a single hit now declares (n_up=1)
   * 1
   *
   * @endcode
   */
  void dp_lockdet_configure(dp_lockdet_state_t *state, double up_thresh,
                         double down_thresh, uint32_t n_up, uint32_t n_down);

  /**
   * @brief The declare threshold.
   * @param state  Must be non-NULL.
   * @return The level in use.
   */
  double dp_lockdet_get_up_thresh(const dp_lockdet_state_t *state);

  /**
   * @brief Move the declare threshold alone, keeping the decision and the
   *        verify run.
   *
   * Clears the rates dp_lockdet_set_rates() stated, which were true of the
   * old level.
   *
   * @param state  Must be non-NULL.
   * @param val    The new level.
   */
  void dp_lockdet_set_up_thresh(dp_lockdet_state_t *state, double val);

  /**
   * @brief The drop threshold.
   * @param state  Must be non-NULL.
   * @return The level in use.
   */
  double dp_lockdet_get_down_thresh(const dp_lockdet_state_t *state);

  /**
   * @brief Move the drop threshold alone, keeping the decision and the
   *        verify run.
   *
   * Clears the rates dp_lockdet_set_rates() stated, which were true of the
   * old level.
   *
   * @param state  Must be non-NULL.
   * @param val    The new level.
   */
  void dp_lockdet_set_down_thresh(dp_lockdet_state_t *state, double val);

  /**
   * @brief State how often this detector checks, and how often a check is
   *        wrong.
   *
   * A detector sees only numbers, so it cannot know what its thresholds were
   * sized for. Whoever sized them says so here, and the verify counts can
   * then be sized for a chance over a span of time. The decision itself does
   * not read these.
   *
   * The interval is in samples into whatever feeds the detector, because an
   * object that tracks has no sample rate; whoever sizes the counts supplies
   * it (dp_lock_flag_t::rate). A detector stepped by hand may count in
   * anything, seconds included.
   *
   * Each check must be independent of the last: a statistic smoothed over
   * many looks and checked on every one of them repeats itself, and rates
   * stated for it promise more than it delivers.
   *
   * Every call that moves a threshold clears all three (dp_lockdet_init(),
   * dp_lockdet_configure() and the two threshold setters), because they
   * belong to the thresholds they were measured at. A change that alters the
   * checks without moving a threshold, such as another block length or loop
   * bandwidth, makes them stale too: whoever makes it states them again.
   *
   * @param state     Must be non-NULL.
   * @param interval  Time between checks, in samples; finite and > 0.
   * @param p_miss    Chance that one check misses with the signal present,
   *                  strictly between 0 and 1.
   * @param p_false   Chance that one check passes on noise, strictly between
   *                  0 and 1.
   * @return DP_OK, or DP_ERR_INVALID with nothing changed.
   * @code
   * >>> from doppler.detection import LockDet
   * >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=3)
   * >>> d.interval                       # not stated yet
   * 0.0
   * >>> d.set_rates(interval=4000, p_miss=0.01, p_false=1e-3)
   * >>> d.p_miss
   * 0.01
   * >>> d.configure(3.0, 2.5, 2, 3)      # new thresholds: state them again
   * >>> d.interval
   * 0.0
   *
   * @endcode
   */
  int dp_lockdet_set_rates(dp_lockdet_state_t *state, double interval,
                        double p_miss, double p_false);

  /**
   * @brief Change the verify counts alone.
   *
   * The thresholds, the stated rates and the current decision stay; the
   * in-flight verify run restarts, so it is counted wholly under the new
   * counts.
   *
   * @param state   Must be non-NULL.
   * @param n_up    Consecutive hits to declare; clamped to >= 1.
   * @param n_down  Consecutive misses to drop; clamped to >= 1.
   *
   * @code
   * >>> from doppler.detection import LockDet
   * >>> d = LockDet(2.0, 1.5)
   * >>> d.set_rates(4000, 0.01, 1e-3)
   * >>> d.set_counts(3, 5)
   * >>> d.n_up, d.n_down, d.p_miss
   * (3, 5, 0.01)
   *
   * @endcode
   */
  void dp_lockdet_set_counts(dp_lockdet_state_t *state, uint32_t n_up,
                          uint32_t n_down);

  /**
   * @brief Drop the lock and clear the verify counter; keep the config.
   * Returns the detector to the unlocked state with an empty verify run, as if
   * freshly constructed with the same thresholds. Call it at a segment boundary
   * so a decision made on one capture does not leak into an unrelated next one.
   * @param state  Must be non-NULL.
   * @code
   * >>> from doppler.detection import LockDet
   * >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=1, n_down=1)
   * >>> d.step(2.0)          # one hit declares lock (n_up=1)
   * 1
   * >>> d.reset()            # drop it and clear the verify run
   * >>> d.locked
   * False
   *
   * @endcode
   */
  void dp_lockdet_reset(dp_lockdet_state_t *state);

  /* ── Serializable state (standard bytes interface; see dp_state.h) ────────
   * Whole-struct POD snapshot (pointer-free); the decision flag and the
   * in-flight verify run resume exactly.
   */
/** @brief State-blob magic for the lock detector (FourCC "LKDT"). */
#define LOCKDET_STATE_MAGIC DP_FOURCC('L', 'K', 'D', 'T')
/** @brief State-blob layout version for the lock detector. */
#define LOCKDET_STATE_VERSION 2u /* v2: the stated rates (#4046) */

  /**
   * @brief Serialized-state byte size.
   * @param state  Must be non-NULL (its contents do not affect the size).
   * @return Bytes: the dp_state_hdr_t envelope plus the whole struct.
   */
  size_t dp_lockdet_state_bytes(const dp_lockdet_state_t *state);
  /**
   * @brief Serialize the detector state into @p blob.
   *
   * A whole-struct snapshot: thresholds, run lengths, the verify-run
   * counter and the lock flag.
   *
   * @param state  Must be non-NULL.
   * @param blob   Caller-owned buffer of at least dp_lockdet_state_bytes()
   *               bytes.
   */
  void dp_lockdet_get_state(const dp_lockdet_state_t *state, void *blob);
  /**
   * @brief Restore a state written by dp_lockdet_get_state().
   *
   * The envelope is validated and the payload decoded into a temporary and
   * checked (dp_lockdet_state_ok) first; on rejection @p state is untouched.
   * Being a whole-struct snapshot, it also restores the sender's
   * thresholds and run lengths.
   *
   * @param state  Must be non-NULL.
   * @param blob   Blob from dp_lockdet_get_state().
   * @return DP_OK, or DP_ERR_INVALID on a magic, version, endian or size
   *         mismatch or a payload the object's check refuses.
   */
  int dp_lockdet_set_state(dp_lockdet_state_t *state, const void *blob);

  /**
   * @brief Feed one look of the lock metric; return the current decision.
   *
   * Unlocked: a hit (`x > up_thresh`) advances the verify run and the
   * n_up-th consecutive hit declares lock; any miss resets the run. Locked:
   * a miss (`x < down_thresh`) advances the run and the n_down-th
   * consecutive miss drops the lock; any hit (`x >= down_thresh`) resets
   * it. A metric inside the `[down_thresh, up_thresh]` band is sticky — it
   * neither advances a declare nor a drop.
   *
   * A **non-finite look is a miss in both states**: it never advances a
   * declare, and while locked it advances the drop run like any other miss.
   * An unknown lock is not a lock, which is the rule util_core.h states for
   * lock statistics generally. So a metric that goes NaN drops the lock
   * after @c n_down looks rather than holding it lit indefinitely.
   *
   * @param state  Must be non-NULL.
   * @param x      Lock metric for this look. Non-finite counts as a miss.
   * @return Decision after this look (1 = locked, 0 = not).
   *
   * @code
   * >>> from doppler.detection import LockDet
   * >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=3)
   * >>> [d.step(2.0), d.step(2.0)]     # declared on the 2nd straight hit
   * [0, 1]
   * >>> d.step(1.3)                    # in the hysteresis band: stays up
   * 1
   * >>> [d.step(1.0), d.step(1.0), d.step(1.0)]  # 3rd straight miss drops
   * [1, 1, 0]
   *
   * @endcode
   */
  JM_FORCEINLINE JM_HOT int
  dp_lockdet_step (dp_lockdet_state_t *state, double x)
  {
    /* An unknown lock is not a lock. Send a non-finite look to the floor
       through the SHARED primitive rather than encoding the policy here:
       saturate()'s own documentation names a lock statistic as the caller
       that wants NaN at the floor, and until now no lock detector called
       it, so that paragraph described a caller who did not exist.
       Doing the substitution once, up front, is also what keeps the two
       comparisons below plain. NaN fails every comparison, so a detector
       that handles it inline has to encode the policy in the SPELLING of a
       predicate (`!(x >= t)` rather than `x < t`) — which is subtle enough
       that the drop side was written the other way and held the lock lit
       forever on a dead metric.
       The bounds are infinite because the substitution is the only job:
       every finite look, and both infinities, pass through untouched. */
    x = dp_saturate (x, -INFINITY, INFINITY, -INFINITY);

    if (!state->locked)
      {
        if (x > state->up_thresh)
          {
            if (++state->cnt >= state->n_up)
              {
                state->locked = 1;
                state->cnt    = 0;
              }
          }
        else
          state->cnt = 0;
      }
    else
      {
        if (x < state->down_thresh)
          {
            if (++state->cnt >= state->n_down)
              {
                state->locked = 0;
                state->cnt    = 0;
              }
          }
        else
          state->cnt = 0;
      }
    return state->locked;
  }

  /**
   * @brief Run a block of lock-metric looks through the detector.
   * Applies dp_lockdet_step() to each look in turn, so the decision flag and the
   * in-flight verify run carry across the block exactly as they would look by
   * look — a signal can be processed in frames of any size with no seam.
   * @param state  Component state (mutated). Must be non-NULL.
   * @param x      Lock-metric looks, one scalar per look (length >= n).
   * @param out    Per-look decision output, 0 or 1 (length >= n).
   * @param n      Number of looks to process.
   * @code
   * >>> import numpy as np
   * >>> from doppler.detection import LockDet
   * >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)
   * >>> x = np.array([2.0, 2.0, 1.0, 2.0])   # declares on the 2nd hit
   * >>> d.steps(x).tolist()
   * [0, 1, 1, 1]
   *
   * @endcode
   */
  void dp_lockdet_steps (dp_lockdet_state_t *state, const double *x, int *out,
                      size_t n);

#ifdef __cplusplus
}
#endif

#endif /* LOCKDET_CORE_H */

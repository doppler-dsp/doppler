/**
 * @file lock_combine_core.h
 * @brief One lock answer from several lock flags, sized from one budget.
 *
 * A receiver has several lock flags and its caller wants one answer: is
 * everything locked. dp_lock_combine() gives it. dp_lock_combine_size()
 * chooses every flag's verify counts, so that the answer holds on a good
 * signal and no flag declares on noise, over a stated span of time.
 *
 * Those two take the caller's own array of flags. Sizing writes the counts
 * into the caller's detectors, and the answer is a function of them, so
 * nothing is owned, nothing is destroyed and nothing needs saving.
 * dp_lock_combine_state_t is that array kept for a caller who has nowhere to
 * keep it: it is what Python's LockCombine holds.
 *
 * Why the sizing is what it is: docs/design/lock-combine.md.
 *
 * Example -- a code flag and a timing flag, checked every 4000 and 30000
 * samples at 1 MHz:
 * @code
 * #include "doppler/lock_combine/lock_combine_core.h"
 * #include <assert.h>
 *
 * int main (void)
 * {
 *   dp_lockdet_state_t *code   = dp_lockdet_create (3.0, 3.0, 1, 1);
 *   dp_lockdet_state_t *timing = dp_lockdet_create (0.3, 0.3, 1, 1);
 *   dp_lockdet_set_rates (code, 4000, 0.01, 1e-3);
 *   dp_lockdet_set_rates (timing, 30000, 0.01, 1e-3);
 *
 *   dp_lock_flag_t flags[] = { { code, 1e6 }, { timing, 1e6 } };
 *   dp_lock_report_t r     = dp_lock_combine_size (flags, 2, NULL);
 *   assert (r.status == DP_OK);
 *   assert (r.drop_chance <= 1e-3);  // over 600 s of good signal
 *   assert (r.loss_time < 0.03);     // seconds to report a lost signal
 *
 *   uint64_t down;
 *   assert (!dp_lock_combine (flags, 2, &down));
 *   assert (down == 3);              // both flags are down
 *
 *   dp_lockdet_destroy (code);
 *   dp_lockdet_destroy (timing);
 *   return 0;
 * }
 * @endcode
 */
#ifndef DP_LOCK_COMBINE_CORE_H
#define DP_LOCK_COMBINE_CORE_H

#include "doppler/lockdet/lockdet_core.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "doppler/detection/detection_core.h" /* jm:depends_on detection */

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief The most flags one answer takes: one bit each in `down`. */
#define DP_LOCK_COMBINE_MAX 64u

/** @brief Default span the chances are over, in seconds. */
#define DP_LOCK_COMBINE_SPAN 600.0
/** @brief Default chance that the answer drops in the span, signal good. */
#define DP_LOCK_COMBINE_DROP 1e-3
/** @brief Default chance that any ONE flag declares in the span, on noise. */
#define DP_LOCK_COMBINE_DECLARE 1e-2

  /** @brief One flag, and what turns its samples into seconds. */
  typedef struct
  {
    dp_lockdet_state_t *det; /**< The detector; borrowed, never freed.   */
    double rate; /**< Samples a second into it: the unit its `interval`
                      counts in. 1 when that is already seconds.      */
  } dp_lock_flag_t;

  /**
   * @brief What the caller will accept. A field of 0 takes its default, so
   *        `{ .drop = 1e-4 }` changes one thing.
   */
  typedef struct
  {
    double span;    /**< Seconds the two chances are over.              */
    double drop;    /**< Chance the answer drops, on a good signal.     */
    double declare; /**< Chance any one flag declares, on noise.        */
  } dp_lock_budget_t;

  /**
   * @brief What a set of counts gives, for one flag or for several.
   *
   * The drop figures count only time on a good signal, and the declare
   * figures only time on noise.
   *
   * With one flag every figure is that flag's own. With several, the drop
   * figures are for independent flags, which drop the answer most often. The
   * declare figures are bounds that hold however the flags are related: the
   * chance is at most `declare_chance` and the gap at least `declare_gap`.
   *
   * The two times assume the thresholds are level (`up_thresh` equal to
   * `down_thresh`). A flag with a gap between them is slower than this both
   * to report a loss and to declare, because a value in the gap counts as
   * neither.
   */
  typedef struct
  {
    int    status; /**< DP_OK, or DP_ERR_INVALID with all else but `bad`
                        zero.                                           */
    size_t bad; /**< On refusal, the flag at fault; the flag count when it
                     is another argument.                               */
    double drop_chance;    /**< Chance of a false drop in the span.      */
    double drop_gap;       /**< Average seconds between false drops.     */
    double declare_chance; /**< Chance of a false declare in the span.   */
    double declare_gap;    /**< Average seconds between false declares.  */
    double loss_time;      /**< Average seconds until a vanished signal is
                                reported: the first flag to fall.        */
    double declare_time;   /**< Average seconds for the slowest flag to
                                declare on a good signal. The answer
                                itself takes longer: it waits for
                                whichever flag is last.                  */
  } dp_lock_report_t;

  /**
   * @brief Choose every flag's verify counts, and say what they give.
   *
   * Call it once, after the detectors have been created and have stated
   * their rates (dp_lockdet_set_rates()); again if any of them changes. It
   * writes `n_up` and `n_down` and keeps thresholds, rates and the current
   * decision.
   *
   * The counts are dp_det_verify_count()'s, one flag's chance in a span is
   * dp_det_pfa_cell()'s, and the times are dp_det_verify_delay()'s.
   *
   * Nothing is written unless every flag can be sized. A flag is refused,
   * and `bad` names it, when its detector is NULL, its `rate` is not a
   * positive number, it has not stated its rates, or its checks are wrong so
   * often that no count meets the budget.
   *
   * @param flags   The flags; 1 to DP_LOCK_COMBINE_MAX of them.
   * @param n       How many.
   * @param budget  What to accept; NULL for the defaults.
   * @return The report, for the answer. dp_lock_combine_report() on a single
   *         flag gives that flag's.
   */
  dp_lock_report_t dp_lock_combine_size (const dp_lock_flag_t *flags, size_t n,
                                         const dp_lock_budget_t *budget);

  /**
   * @brief What the counts in use give, changing nothing.
   *
   * @param flags  The flags; 1 to DP_LOCK_COMBINE_MAX of them.
   * @param n      How many; 1 reads one flag on its own.
   * @param span   Seconds the chances are over; 0 for the default.
   * @return The report. Refuses what dp_lock_combine_size() refuses, but for
   *         the budget, which it does not have.
   */
  dp_lock_report_t dp_lock_combine_report (const dp_lock_flag_t *flags,
                                           size_t n, double span);

  /**
   * @brief Is everything locked, now.
   *
   * It needs no sizing first, only the detectors' current decisions. Every
   * flag must have a detector: unlike the sizing, this does not check, because
   * it is read once a symbol.
   *
   * @param flags  The flags; at most DP_LOCK_COMBINE_MAX of them.
   * @param n      How many.
   * @param down   Written when not NULL: bit i is set when flag i is down.
   * @return 1 when there is at least one flag and all are locked, else 0.
   *         More than DP_LOCK_COMBINE_MAX flags read 0 with every bit set.
   */
  int dp_lock_combine (const dp_lock_flag_t *flags, size_t n, uint64_t *down);

/** @brief The most flags one dp_lock_combine_state_t watches. */
#define DP_LOCK_COMBINE_WATCH_MAX 8u

  /**
   * @brief The flags one answer is made of.
   *
   * It borrows the detectors: each must outlive it, or be replaced by another
   * dp_lock_combine_watch(). It has no running state, so there is nothing to
   * serialize.
   */
  typedef struct
  {
    dp_lock_flag_t flags[DP_LOCK_COMBINE_WATCH_MAX]; /**< Rate 0: not sized. */
    size_t         n;        /**< How many are watched.                      */
    double         span;     /**< Seconds the last sizing was for.           */
    char           why[160]; /**< The last refusal, in words.                */
  } dp_lock_combine_state_t;

  /**
   * @brief One lock answer from several lock flags.
   *
   * Watch the objects whose locks matter, then read `locked`. That needs no
   * numbers. size() is for a promise about the answer: how often it may drop
   * on a good signal, and how often a flag may declare on noise.
   *
   * @return A combiner that watches nothing and reads not locked, or NULL
   *         when out of memory. Free it with dp_lock_combine_destroy().
   *
   * @code
   * >>> from doppler.detection import LockCombine, LockDet
   * >>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)
   * >>> lock = LockCombine()
   * >>> lock.watch(code, timing)
   * >>> code.step(5.0), lock.locked, lock.down
   * (1, False, 2)
   * >>> timing.step(0.9), lock.locked, lock.down
   * (1, True, 0)
   *
   * @endcode
   */
  dp_lock_combine_state_t *dp_lock_combine_create (void);

  /**
   * @brief Free a combiner; the detectors are the caller's and stay.
   * @param state May be NULL.
   */
  void dp_lock_combine_destroy (dp_lock_combine_state_t *state);

  /**
   * @brief Choose the flags the answer is made of, replacing any before.
   *
   * Give a LockDet, or an object with one lock of its own: a Dll, a Costas, a
   * CarrierNda, a SymbolSync or a RateSync. A Despreader has two, given as
   * `code_lock` and `carrier_lock`. The objects are watched, not copied: the
   * answer follows them.
   *
   * On a refusal the flags watched before are kept.
   *
   * @param state Must be non-NULL.
   * @param a     The first flag: flag 0, bit 0 of `down`.
   * @param b     Flag 1.
   * @param c     Flag 2.
   * @param d     Flag 3.
   * @param e     Flag 4.
   * @param f     Flag 5.
   * @param g     Flag 6.
   * @param h     Flag 7.
   * @param why   Receives the refusal in words, valid until the next call on
   *              `state`; may be NULL.
   * @return DP_OK, or DP_ERR_INVALID when a flag is given twice or one is
   *         left out before another.
   *
   * @code
   * >>> from doppler.detection import LockCombine, LockDet
   * >>> flag = LockDet(3.0, 3.0)
   * >>> LockCombine().watch(flag, flag)
   * Traceback (most recent call last):
   *     ...
   * ValueError: flag 1 is flag 0 again; give each flag once
   *
   * @endcode
   */
  int dp_lock_combine_watch (dp_lock_combine_state_t *state,
                             dp_lockdet_state_t *a, dp_lockdet_state_t *b,
                             dp_lockdet_state_t *c, dp_lockdet_state_t *d,
                             dp_lockdet_state_t *e, dp_lockdet_state_t *f,
                             dp_lockdet_state_t *g, dp_lockdet_state_t *h,
                             const char **why);

  /**
   * @brief State how often one watched flag checks, and how often a check is
   *        wrong.
   *
   * For a flag inside another object, whose detector has no set_rates() to
   * call. A SymbolSync has stated its own. The numbers are cleared when the
   * object's lock rule changes, and are then stated again.
   *
   * Every check must be independent of the last one, so a lock that looks at
   * a smoothed value on every symbol has no honest numbers to give.
   *
   * @param state    Must be non-NULL.
   * @param flag     Which flag, from 0, in the order watch() took them.
   * @param interval Samples between checks; > 0.
   * @param p_miss   Chance that one check misses on a good signal; in (0, 1).
   * @param p_false  Chance that one check passes on noise; in (0, 1).
   * @param why      As dp_lock_combine_watch().
   * @return DP_OK, or DP_ERR_INVALID with nothing changed.
   *
   * @code
   * >>> from doppler.detection import LockCombine, LockDet
   * >>> lock = LockCombine()
   * >>> lock.watch(LockDet(3.0, 3.0))
   * >>> lock.set_rates(0, interval=4000, p_miss=0.01, p_false=1e-3)
   * >>> lock.size([1e6])
   * >>> lock.report().drop_chance < 1e-3
   * True
   *
   * @endcode
   */
  int dp_lock_combine_watch_rates (dp_lock_combine_state_t *state, size_t flag,
                                   double interval, double p_miss,
                                   double p_false, const char **why);

  /**
   * @brief Choose every watched flag's verify counts, so the answer keeps a
   *        promise.
   *
   * On a good signal the answer drops with chance at most `drop` in `span`
   * seconds. On noise each flag declares with chance at most `declare` in the
   * same time. report() says what the counts chosen give.
   *
   * A flag is refused when it has not stated its rates: a guessed rate would
   * size a count that means nothing. State them with set_rates().
   *
   * @param state   Must be non-NULL.
   * @param rates   Samples a second into each flag's object, one a flag; a
   *                single one is for all of them.
   * @param n_rates How many.
   * @param span    Seconds the two chances are over.
   * @param drop    Chance the answer drops, on a good signal; in (0, 1).
   * @param declare Chance any one flag declares, on noise; in (0, 1).
   * @param why     As dp_lock_combine_watch().
   * @return DP_OK, or DP_ERR_INVALID with no count changed.
   *
   * @code
   * >>> from doppler.detection import LockCombine, LockDet
   * >>> lock = LockCombine()
   * >>> lock.watch(LockDet(3.0, 3.0))
   * >>> lock.size([1e6])  # doctest: +ELLIPSIS
   * Traceback (most recent call last):
   *     ...
   * ValueError: flag 0 has not stated how often its checks are wrong; ...
   *
   * @endcode
   */
  int dp_lock_combine_watch_size (dp_lock_combine_state_t *state,
                                  const double *rates, size_t n_rates,
                                  double span, double drop, double declare,
                                  const char **why);

  /**
   * @brief What the watched flags' counts give, over the span last sized for.
   *
   * The drop figures count only time on a good signal, and the declare
   * figures only time on noise. The declare figures are bounds, however the
   * flags are related: the chance is at most `declare_chance` and the average
   * gap at least `declare_gap`.
   *
   * The two times assume level thresholds (`up_thresh` equal to
   * `down_thresh`). With a gap between them the real times are longer.
   *
   * @param state Must be non-NULL.
   * @return The report. Every figure is NaN before a size(), and after a flag
   *         has lost its stated rates.
   *
   * @code
   * >>> from doppler.detection import LockCombine, LockDet
   * >>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)
   * >>> code.set_rates(4000, 0.01, 1e-3)
   * >>> timing.set_rates(30000, 0.01, 1e-3)
   * >>> lock = LockCombine()
   * >>> lock.watch(code, timing)
   * >>> lock.size([1e6])
   * >>> r = lock.report()
   * >>> r.drop_chance < 1e-3, r.loss_time < 0.03
   * (True, True)
   *
   * @endcode
   */
  dp_lock_report_t
  dp_lock_combine_watch_report (const dp_lock_combine_state_t *state);

  /**
   * @brief Is every watched flag locked, now. False while none is watched.
   * @param state Must be non-NULL.
   * @return True when at least one flag is watched and all are locked.
   */
  bool dp_lock_combine_get_locked (const dp_lock_combine_state_t *state);

  /**
   * @brief Which watched flags are down: bit i for flag i, in the order
   *        watch() took them. 0 when none is.
   * @param state Must be non-NULL.
   * @return The bits.
   */
  uint64_t dp_lock_combine_get_down (const dp_lock_combine_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* DP_LOCK_COMBINE_CORE_H */

/**
 * @file lock_combine_core.h
 * @brief One lock answer from several lock flags, sized from one budget.
 *
 * A receiver has several lock flags and its caller wants one answer: is
 * everything locked. dp_lock_combine() gives it. dp_lock_combine_size()
 * chooses every flag's verify counts, so that the answer holds on a good
 * signal and no flag declares on noise, over a stated span of time.
 *
 * There is no object here. Sizing writes the counts into the caller's own
 * detectors, and the answer is a function of them, so nothing is owned,
 * nothing is destroyed and nothing needs saving.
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
#include <stddef.h>
#include <stdint.h>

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
                                declare on a good signal.                */
  } dp_lock_report_t;

  /**
   * @brief Choose every flag's verify counts, and say what they give.
   *
   * Call it once, after the detectors have been created and have stated
   * their rates (dp_lockdet_set_rates()); again if any of them changes. It
   * writes `n_up` and `n_down` and keeps thresholds, rates and the current
   * decision.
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
   * It needs no sizing first, only the detectors' current decisions.
   *
   * @param flags  The flags; at most DP_LOCK_COMBINE_MAX of them.
   * @param n      How many.
   * @param down   Written when not NULL: bit i is set when flag i is down.
   * @return 1 when there is at least one flag and all are locked, else 0.
   *         More than DP_LOCK_COMBINE_MAX flags read 0 with every bit set.
   */
  int dp_lock_combine (const dp_lock_flag_t *flags, size_t n, uint64_t *down);

#ifdef __cplusplus
}
#endif

#endif /* DP_LOCK_COMBINE_CORE_H */

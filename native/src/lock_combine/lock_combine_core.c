#include "doppler/lock_combine/lock_combine_core.h"
#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* A refusal: `bad` is the flag at fault, or the flag count. */
static dp_lock_report_t
refuse (size_t bad)
{
  dp_lock_report_t r = { 0 };
  r.status           = DP_ERR_INVALID;
  r.bad              = bad;
  return r;
}

static int
positive (double x)
{
  return isfinite (x) && x > 0.0;
}

/* A detector's count as the sizing functions take it. */
static int
whole (uint32_t n)
{
  return n > (uint32_t)INT_MAX ? INT_MAX : (int)n;
}

/* The first flag that cannot be read, or n when all can. */
static size_t
first_bad (const dp_lock_flag_t *flags, size_t n)
{
  for (size_t i = 0; i < n; i++)
    {
      const dp_lockdet_state_t *d = flags[i].det;
      if (!d || !positive (flags[i].rate)
          || !dp_lockdet_rates_ok (d->interval, d->p_miss, d->p_false)
          || !positive (d->interval / flags[i].rate))
        return i;
    }
  return n;
}

/* The count at which a check wrong with chance p completes a false run in
   the span with chance at most `chance`; INT_MAX when none does. */
static int
count_for (double p, double chance, double checks)
{
  /* A flag that checks less than once in the span still gets one check. */
  return dp_det_verify_count (
      p, dp_det_pfa_cell (chance, checks > 1.0 ? checks : 1.0));
}

dp_lock_report_t
dp_lock_combine_report (const dp_lock_flag_t *flags, size_t n, double span)
{
  if (span == 0.0)
    span = DP_LOCK_COMBINE_SPAN;
  if (!flags || n < 1 || n > DP_LOCK_COMBINE_MAX || !positive (span))
    return refuse (n);
  const size_t bad = first_bad (flags, n);
  if (bad < n)
    return refuse (bad);

  /* Any one flag's drop drops the answer, so the rates add. The answer can
     only rise falsely when some flag does, so the same sum bounds its false
     declares. */
  dp_lock_report_t r            = { 0 };
  double           drop_rate    = 0.0;
  double           declare_rate = 0.0;
  r.loss_time                   = INFINITY;
  for (size_t i = 0; i < n; i++)
    {
      const dp_lockdet_state_t *d    = flags[i].det;
      const double              t    = d->interval / flags[i].rate;
      const int                 up   = whole (d->n_up);
      const int                 down = whole (d->n_down);
      drop_rate += 1.0 / (dp_det_verify_delay (d->p_miss, down) * t);
      declare_rate += 1.0 / (dp_det_verify_delay (d->p_false, up) * t);
      /* On noise a check misses unless it passes falsely, and on signal it
         hits unless it misses. */
      r.loss_time    = fmin (r.loss_time,
                             dp_det_verify_delay (1.0 - d->p_false, down) * t);
      r.declare_time = fmax (r.declare_time,
                             dp_det_verify_delay (1.0 - d->p_miss, up) * t);
    }
  r.status         = DP_OK;
  r.bad            = n;
  r.drop_gap       = 1.0 / drop_rate;
  r.declare_gap    = 1.0 / declare_rate;
  r.drop_chance    = -expm1 (-span * drop_rate);
  r.declare_chance = -expm1 (-span * declare_rate);
  return r;
}

dp_lock_report_t
dp_lock_combine_size (const dp_lock_flag_t *flags, size_t n,
                      const dp_lock_budget_t *budget)
{
  dp_lock_budget_t b = { 0 };
  if (budget)
    b = *budget;
  if (b.span == 0.0)
    b.span = DP_LOCK_COMBINE_SPAN;
  if (b.drop == 0.0)
    b.drop = DP_LOCK_COMBINE_DROP;
  if (b.declare == 0.0)
    b.declare = DP_LOCK_COMBINE_DECLARE;
  if (!flags || n < 1 || n > DP_LOCK_COMBINE_MAX || !positive (b.span)
      || !(b.drop > 0.0 && b.drop < 1.0)
      || !(b.declare > 0.0 && b.declare < 1.0))
    return refuse (n);
  const size_t bad = first_bad (flags, n);
  if (bad < n)
    return refuse (bad);

  /* Equal shares: giving one flag the whole budget moves a count by less
     than one check (docs/design/lock-combine.md, section 5). */
  const double share = dp_det_pfa_cell (b.drop, (double)n);
  int          up[DP_LOCK_COMBINE_MAX];
  int          down[DP_LOCK_COMBINE_MAX];
  for (size_t i = 0; i < n; i++)
    {
      const dp_lockdet_state_t *d      = flags[i].det;
      const double              checks = b.span * flags[i].rate / d->interval;
      up[i]   = count_for (d->p_false, b.declare, checks);
      down[i] = count_for (d->p_miss, share, checks);
      if (up[i] < 1 || up[i] == INT_MAX || down[i] < 1 || down[i] == INT_MAX)
        return refuse (i);
    }
  for (size_t i = 0; i < n; i++)
    dp_lockdet_set_counts (flags[i].det, (uint32_t)up[i], (uint32_t)down[i]);
  return dp_lock_combine_report (flags, n, b.span);
}

int
dp_lock_combine (const dp_lock_flag_t *flags, size_t n, uint64_t *down)
{
  uint64_t bits = 0;
  if (n > DP_LOCK_COMBINE_MAX)
    bits = UINT64_MAX;
  else
    for (size_t i = 0; i < n; i++)
      bits |= (uint64_t)!flags[i].det->locked << i;
  if (down)
    *down = bits;
  return n > 0 && bits == 0;
}

dp_lock_combine_state_t *
dp_lock_combine_create (void)
{
  return dp_xcalloc (1, sizeof (dp_lock_combine_state_t));
}

void
dp_lock_combine_destroy (dp_lock_combine_state_t *state)
{
  free (state);
}

/* A refusal in words, kept in the state so that it can name a flag. */
static int
say (dp_lock_combine_state_t *s, const char **why, const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  (void)vsnprintf (s->why, sizeof s->why, fmt, ap);
  va_end (ap);
  if (why)
    *why = s->why;
  return DP_ERR_INVALID;
}

int
dp_lock_combine_watch (dp_lock_combine_state_t *state, dp_lockdet_state_t *a,
                       dp_lockdet_state_t *b, dp_lockdet_state_t *c,
                       dp_lockdet_state_t *d, dp_lockdet_state_t *e,
                       dp_lockdet_state_t *f, dp_lockdet_state_t *g,
                       dp_lockdet_state_t *h, const char **why)
{
  dp_lockdet_state_t *const det[DP_LOCK_COMBINE_WATCH_MAX]
      = { a, b, c, d, e, f, g, h };
  size_t n = 0;
  for (size_t i = 0; i < DP_LOCK_COMBINE_WATCH_MAX; i++)
    {
      if (!det[i])
        continue;
      if (i != n)
        return say (state, why, "flag %zu is left out before flag %zu", n, i);
      for (size_t j = 0; j < i; j++)
        if (det[j] == det[i])
          return say (state, why,
                      "flag %zu is flag %zu again; give each flag once", i, j);
      n++;
    }
  if (n < 1)
    return say (state, why, "flag 0 is left out");
  for (size_t i = 0; i < n; i++)
    state->flags[i] = (dp_lock_flag_t){ det[i], 0.0 };
  state->n = n;
  return DP_OK;
}

int
dp_lock_combine_watch_rates (dp_lock_combine_state_t *state, size_t flag,
                             double interval, double p_miss, double p_false,
                             const char **why)
{
  if (flag >= state->n)
    return say (state, why, "flag %zu is not watched; %zu are, from 0", flag,
                state->n);
  if (dp_lockdet_set_rates (state->flags[flag].det, interval, p_miss, p_false)
      != DP_OK)
    return say (state, why,
                "flag %zu: interval must be finite and > 0, and p_miss and "
                "p_false strictly between 0 and 1",
                flag);
  return DP_OK;
}

int
dp_lock_combine_watch_size (dp_lock_combine_state_t *state,
                            const double *rates, size_t n_rates, double span,
                            double drop, double declare, const char **why)
{
  const size_t n = state->n;
  if (n < 1)
    return say (state, why, "no flag is watched; call watch() first");
  if (n_rates != n && n_rates != 1)
    return say (state, why, "%zu rates for %zu flags; give one a flag, or one",
                n_rates, n);
  /* The sizing reads a 0 as "the default", so it is refused here. */
  if (!positive (span) || !(drop > 0.0 && drop < 1.0)
      || !(declare > 0.0 && declare < 1.0))
    return say (state, why,
                "span must be finite and > 0, and drop and declare strictly "
                "between 0 and 1");
  dp_lock_flag_t flags[DP_LOCK_COMBINE_WATCH_MAX];
  for (size_t i = 0; i < n; i++)
    {
      const dp_lockdet_state_t *d = state->flags[i].det;
      const double              r = rates[n_rates == 1 ? 0 : i];
      if (!positive (r))
        return say (state, why, "flag %zu: its rate must be finite and > 0",
                    i);
      if (!dp_lockdet_rates_ok (d->interval, d->p_miss, d->p_false))
        return say (state, why,
                    "flag %zu has not stated how often its checks are wrong; "
                    "state it with set_rates(%zu, interval, p_miss, p_false)",
                    i, i);
      flags[i] = (dp_lock_flag_t){ state->flags[i].det, r };
    }
  const dp_lock_budget_t budget = { span, drop, declare };
  const dp_lock_report_t rep    = dp_lock_combine_size (flags, n, &budget);
  if (rep.status != DP_OK)
    return say (state, why,
                "flag %zu: its checks are wrong too often for any count to "
                "keep the promise",
                rep.bad);
  for (size_t i = 0; i < n; i++)
    state->flags[i] = flags[i];
  state->span = span;
  return DP_OK;
}

dp_lock_report_t
dp_lock_combine_watch_report (const dp_lock_combine_state_t *state)
{
  dp_lock_report_t r
      = dp_lock_combine_report (state->flags, state->n, state->span);
  if (r.status != DP_OK)
    r.drop_chance = r.drop_gap = r.declare_chance = r.declare_gap = r.loss_time
        = r.declare_time                                          = NAN;
  return r;
}

bool
dp_lock_combine_get_locked (const dp_lock_combine_state_t *state)
{
  return dp_lock_combine (state->flags, state->n, NULL) != 0;
}

uint64_t
dp_lock_combine_get_down (const dp_lock_combine_state_t *state)
{
  uint64_t down;
  (void)dp_lock_combine (state->flags, state->n, &down);
  return down;
}

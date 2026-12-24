/**
 * @file lock_combine_verify.c
 * @brief lock_combine's figures against flags that really drop.
 *
 * The shipped sizing promises one drop in 1,000 spans of 600 s, which cannot
 * be counted. So this counts where drops are common: short counts and checks
 * that are often wrong, on real detectors (dp_lockdet_step()) fed by the
 * library's noise (awgn), with the answer read by dp_lock_combine(). A
 * flag's value is one Gaussian draw, and its threshold is dp_det_q_inv() of
 * its false-pass chance, so its rates are set by construction and not tuned.
 *
 * Intervals are dp_ber_ci()'s: events in exposures. A drop is an event and a
 * tick of the clock an exposure.
 *
 * Every prediction is held beside one that is wrong in a way the sizing could
 * be wrong, and the wrong one must fall outside the interval.
 *
 *   validate_lock_combine_verify            the sweep
 *   validate_lock_combine_verify --check    the regression subset
 *   ... --emit                              CSV blocks, for the report
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/lock_combine/lock_combine_core.h"
#include "dp_ber_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAXF 5
#define BLK 4096
#define CONF 0.999

static int g_emit;

/* One Gaussian draw at a time from the library's generator. */
typedef struct
{
  dp_awgn_state_t *g;
  float _Complex buf[BLK];
  size_t at;
} src_t;

static double
draw (src_t *s)
{
  if (s->at == BLK)
    {
      DP_REQUIRE (dp_awgn_generate (s->g, BLK, s->buf, BLK) == BLK);
      s->at = 0;
    }
  return (double)crealf (s->buf[s->at++]);
}

/* A set of flags on one clock: flag i checks every `every[i]` ticks. */
typedef struct
{
  const char *name;
  int         n;
  int         every[MAXF];
  double      p_miss[MAXF];
  double      p_false[MAXF];
  uint32_t    n_up[MAXF];
  uint32_t    n_down[MAXF];
  int         same; /* every flag sees the same draw */
} set_t;

typedef struct
{
  dp_lockdet_state_t d[MAXF];
  dp_lock_flag_t     f[MAXF];
  double             mean[MAXF]; /* the value's mean with a signal */
} rig_t;

static void
rig (rig_t *r, const set_t *s)
{
  memset (r, 0, sizeof *r);
  for (int i = 0; i < s->n; i++)
    {
      const double thr = dp_det_q_inv (s->p_false[i]);
      dp_lockdet_init (&r->d[i], thr, thr, s->n_up[i], s->n_down[i]);
      DP_CHECK (dp_lockdet_set_rates (&r->d[i], s->every[i], s->p_miss[i],
                                      s->p_false[i])
                == DP_OK);
      r->f[i]    = (dp_lock_flag_t){ &r->d[i], 1.0 };
      r->mean[i] = thr + dp_det_q_inv (s->p_miss[i]);
    }
}

/* Step every flag that checks on tick t. */
static void
tick (rig_t *r, const set_t *s, src_t *g, uint64_t t, int signal)
{
  const double shared = s->same ? draw (g) : 0.0;
  for (int i = 0; i < s->n; i++)
    if (t % (uint64_t)s->every[i] == 0)
      (void)dp_lockdet_step (&r->d[i], (s->same ? shared : draw (g))
                                           + (signal ? r->mean[i] : 0.0));
}

static void
force (rig_t *r, int n, int locked)
{
  for (int i = 0; i < n; i++)
    {
      dp_lockdet_reset (&r->d[i]);
      r->d[i].locked = locked;
    }
}

/* False drops of the answer in `ticks` of good signal. A flag that dropped
   is put back at once, so every tick is time spent locked. */
static unsigned long
count_drops (const set_t *s, uint64_t ticks, src_t *g)
{
  rig_t         r;
  unsigned long k = 0;
  uint64_t      down;
  rig (&r, s);
  force (&r, s->n, 1);
  for (uint64_t t = 1; t <= ticks; t++)
    {
      tick (&r, s, g, t, 1);
      if (dp_lock_combine (r.f, (size_t)s->n, &down))
        continue;
      k++;
      for (int i = 0; i < s->n; i++)
        if (down >> i & 1u)
          r.d[i].locked = 1;
    }
  return k;
}

/* False declares of the answer in `ticks` of noise, the flags left to rise
   and fall as they do. */
static unsigned long
count_declares (const set_t *s, uint64_t ticks, src_t *g)
{
  rig_t         r;
  unsigned long k   = 0;
  int           was = 0;
  rig (&r, s);
  for (uint64_t t = 1; t <= ticks; t++)
    {
      tick (&r, s, g, t, 0);
      const int now = dp_lock_combine (r.f, (size_t)s->n, NULL);
      k += (unsigned long)(now && !was);
      was = now;
    }
  return k;
}

/* Total ticks, over `trials`, for the answer to change after the signal goes
   (signal 0, from locked) or comes (signal 1, from unlocked). */
static uint64_t
time_change (const set_t *s, int trials, int signal, src_t *g)
{
  rig_t    r;
  uint64_t total = 0;
  rig (&r, s);
  for (int k = 0; k < trials; k++)
    {
      force (&r, s->n, !signal);
      uint64_t t = 0;
      do
        tick (&r, s, g, ++t, signal);
      while (dp_lock_combine (r.f, (size_t)s->n, NULL) != signal);
      total += t;
    }
  return total;
}

static int
within (dp_ber_ci_t c, double p)
{
  return p >= c.lo && p <= c.hi;
}

/* What the report predicts for a set, in events a tick. */
static dp_lock_report_t
predict (const set_t *s)
{
  rig_t r;
  rig (&r, s);
  dp_lock_report_t p = dp_lock_combine_report (r.f, (size_t)s->n, 1e4);
  DP_CHECK (p.status == DP_OK);
  return p;
}

static const set_t SETS[] = {
  { "one flag", 1, { 4 }, { 0.2 }, { 0.2 }, { 3 }, { 3 }, 0 },
  { "three unlike flags",
    3,
    { 4, 7, 16 },
    { 0.2, 0.25, 0.3 },
    { 0.2, 0.25, 0.3 },
    { 3, 3, 2 },
    { 3, 3, 2 },
    0 },
  { "five flags",
    5,
    { 4, 5, 6, 7, 16 },
    { 0.2, 0.2, 0.2, 0.2, 0.3 },
    { 0.3, 0.3, 0.3, 0.3, 0.3 },
    { 2, 2, 2, 2, 2 },
    { 3, 3, 3, 3, 3 },
    0 },
  { "two unrelated flags",
    2,
    { 4, 4 },
    { 0.2, 0.2 },
    { 0.2, 0.2 },
    { 2, 2 },
    { 3, 3 },
    0 },
  { "one flag twice",
    2,
    { 4, 4 },
    { 0.2, 0.2 },
    { 0.2, 0.2 },
    { 2, 2 },
    { 3, 3 },
    1 },
};
#define NSETS (sizeof SETS / sizeof SETS[0])

static void
drops (uint64_t ticks, src_t *g)
{
  if (g_emit)
    printf ("# drops\nset,flags,same,ticks,counted,lo,hi,predicted,short_by_"
            "one,one_flag,no_interval\n");
  for (size_t k = 0; k < NSETS; k++)
    {
      const set_t        *s    = &SETS[k];
      const unsigned long hit  = count_drops (s, ticks, g);
      const dp_ber_ci_t   c    = dp_ber_ci (hit, ticks, CONF);
      const double        want = 1.0 / predict (s).drop_gap;

      /* Three ways to size it wrong. */
      set_t less = *s, one = *s, flat = *s;
      for (int i = 0; i < s->n; i++)
        {
          less.n_down[i]--;
          flat.every[i] = 1;
        }
      one.n                 = 1;
      const double w_less   = 1.0 / predict (&less).drop_gap;
      const double w_one    = 1.0 / predict (&one).drop_gap;
      const double w_flat   = 1.0 / predict (&flat).drop_gap;
      const int    together = s->same;

      if (g_emit)
        printf ("%zu,%d,%d,%llu,%lu,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g\n", k, s->n,
                s->same, (unsigned long long)ticks, hit, c.lo, c.hi, want,
                w_less, w_one, w_flat);
      else
        printf ("drops     %-20s counted %.3e [%.3e, %.3e] predicted %.3e\n",
                s->name, c.p_hat, c.lo, c.hi, want);
      if (together)
        {
          /* Flags that move as one drop as one: the figure is safe. */
          DP_CHECK_MSG (c.hi < want, "related flags drop less often");
          DP_CHECK_MSG (within (c, w_one), "and exactly as one of them does");
          continue;
        }
      DP_CHECK_MSG (within (c, want), "the predicted drop rate is counted");
      DP_CHECK_MSG (!within (c, w_less), "a count one short is seen");
      DP_CHECK_MSG (!within (c, w_flat), "an ignored interval is seen");
      if (s->n > 1)
        DP_CHECK_MSG (!within (c, w_one), "one flag's rate alone is seen");
    }
}

static void
declares (uint64_t ticks, src_t *g)
{
  if (g_emit)
    printf ("# declares\nset,flags,same,ticks,counted,lo,hi,bound\n");
  for (size_t k = 0; k < NSETS; k++)
    {
      const set_t        *s     = &SETS[k];
      const unsigned long hit   = count_declares (s, ticks, g);
      const dp_ber_ci_t   c     = dp_ber_ci (hit, ticks, CONF);
      const double        bound = 1.0 / predict (s).declare_gap;
      if (g_emit)
        printf ("%zu,%d,%d,%llu,%lu,%.6g,%.6g,%.6g\n", k, s->n, s->same,
                (unsigned long long)ticks, hit, c.lo, c.hi, bound);
      else
        printf ("declares  %-20s counted %.3e [%.3e, %.3e] at most   %.3e\n",
                s->name, c.p_hat, c.lo, c.hi, bound);
      DP_CHECK_MSG (hit > 0, "the noise makes the answer rise at all");
      DP_CHECK_MSG (c.lo < bound, "no more false declares than the bound");
      if (s->n > 1)
        continue;
      /* For one flag the bound is the rate itself, so one that counts a
         check too many must be seen to promise too little. */
      set_t more = *s;
      more.n_up[0]++;
      DP_CHECK_MSG (c.lo > 1.0 / predict (&more).declare_gap,
                    "a count one long is seen");
    }
}

static void
times (int trials, src_t *g)
{
  if (g_emit)
    printf ("# times\nset,flags,same,trials,loss,loss_said,declare,declare_"
            "said\n");
  for (size_t k = 0; k < NSETS; k++)
    {
      const set_t           *s    = &SETS[k];
      const dp_lock_report_t p    = predict (s);
      const uint64_t         gone = time_change (s, trials, 0, g);
      const uint64_t         came = time_change (s, trials, 1, g);
      /* The answer changes `trials` times in that many ticks. */
      const dp_ber_ci_t cg
          = dp_ber_ci ((unsigned long)trials, (unsigned long)gone, CONF);
      const dp_ber_ci_t cc
          = dp_ber_ci ((unsigned long)trials, (unsigned long)came, CONF);
      if (g_emit)
        printf ("%zu,%d,%d,%d,%.6g,%.6g,%.6g,%.6g\n", k, s->n, s->same, trials,
                (double)gone / trials, p.loss_time, (double)came / trials,
                p.declare_time);
      else
        printf ("times     %-20s loss %6.2f (said %6.2f)  declare %6.2f "
                "(said %6.2f)\n",
                s->name, (double)gone / trials, p.loss_time,
                (double)came / trials, p.declare_time);
      if (s->n == 1 || s->same)
        {
          DP_CHECK_MSG (within (cg, 1.0 / p.loss_time), "one flag's loss");
          DP_CHECK_MSG (within (cc, 1.0 / p.declare_time),
                        "one flag's declare");
          continue;
        }
      /* The first of several to fall is sooner than any one's average, and
         the last to rise later. */
      DP_CHECK_MSG (cg.hi > 1.0 / p.loss_time, "a loss is reported in time");
      DP_CHECK_MSG (cc.lo < 1.0 / p.declare_time,
                    "declaring takes at least the slowest flag's time");
    }
}

/* The promise itself, at a budget loose enough to count: flags sized by
   dp_lock_combine_size(), then many spans, each asked whether it dropped. */
static void
promise (int spans, src_t *g)
{
  const double budgets[] = { 0.3, 0.1 };
  if (g_emit)
    printf ("# promise\nbudget,flags,spans,dropped,lo,hi,said\n");
  for (size_t b = 0; b < sizeof budgets / sizeof budgets[0]; b++)
    {
      const double span = 2000.0;
      set_t        s    = SETS[1];
      rig_t        r;
      rig (&r, &s);
      const dp_lock_budget_t want
          = { .span = span, .drop = budgets[b], .declare = budgets[b] };
      const dp_lock_report_t p
          = dp_lock_combine_size (r.f, (size_t)s.n, &want);
      DP_CHECK (p.status == DP_OK);
      for (int i = 0; i < s.n; i++)
        {
          s.n_up[i]   = r.d[i].n_up;
          s.n_down[i] = r.d[i].n_down;
        }
      unsigned long hit = 0;
      for (int k = 0; k < spans; k++)
        hit += count_drops (&s, (uint64_t)span, g) > 0;
      const dp_ber_ci_t c = dp_ber_ci (hit, (unsigned long)spans, CONF);
      if (g_emit)
        printf ("%g,%d,%d,%lu,%.6g,%.6g,%.6g\n", budgets[b], s.n, spans, hit,
                c.lo, c.hi, p.drop_chance);
      else
        printf ("promise   budget %.2f: %lu of %d spans dropped [%.4f, %.4f], "
                "said %.4f\n",
                budgets[b], hit, spans, c.lo, c.hi, p.drop_chance);
      DP_CHECK_MSG (within (c, p.drop_chance), "spans drop as often as said");
      DP_CHECK_MSG (p.drop_chance <= budgets[b], "and within the budget");
      DP_CHECK_MSG (c.lo < budgets[b], "as counted too");
    }
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      g_emit |= strcmp (argv[i], "--emit") == 0;
    }
  static src_t g;
  g.g  = dp_awgn_create (4046u, 1.0f);
  g.at = BLK;
  DP_REQUIRE (g.g != NULL);

  const uint64_t ticks = check ? 400000u : 40000000u;
  drops (ticks, &g);
  declares (ticks, &g);
  times (check ? 20000 : 1000000, &g);
  promise (check ? 1000 : 50000, &g);
  dp_awgn_destroy (g.g);
  if (g_emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_lock_combine_verify");
}

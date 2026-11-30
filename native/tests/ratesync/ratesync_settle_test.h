/**
 * @file ratesync_settle_test.h
 * @brief RateSync run from a stated timing offset, and the error it has left.
 *
 * Shared by the pin (test_ratesync_core.c) and the sweep
 * (native/validation/ratesync_settle.c), so both measure one thing.
 *
 * Noise-free, default bn and zeta unless a caller passes another bn,
 * Gardner unless rs_settle_run_ted() names another detector. The error of an
 * emitted symbol is the input instant the terminal stage read it at
 * (dp_ratesync_next_read()) less the stimulus' eye, in symbols. One run cannot
 * show a 2% transient: Gardner's own data jitter on a shaped stream is several
 * hundredths of a symbol. So the error is averaged over data patterns at one
 * offset, which leaves the deterministic transient. The start is the mean
 * error at symbol 0 and the residual the mean error at symbol n, both from
 * where the mean ends up, which absorbs the loop's constant offset of about a
 * thousandth of a symbol.
 */
#ifndef RATESYNC_SETTLE_TEST_H
#define RATESYNC_SETTLE_TEST_H

#include "doppler/ratesync/ratesync_core.h"
#include "doppler/ratesync/ratesync_private.h"
#include "dp_rng_test.h"
#include "dp_tx_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The bound's width in standard errors: a count of comparisons, worked in
   test_ratesync_core.c above `test_settle_time_from_an_offset`. */
#define RS_SETTLE_K 5.0
#define RS_SETTLE_END 450  /* last symbol held to the bound             */
#define RS_SETTLE_TAIL 150 /* symbols after it, whose mean is the final */
#define RS_SETTLE_N (RS_SETTLE_END + RS_SETTLE_TAIL)

/* One run at loop bandwidth `bn`: the timing error of the first `want`
   symbols, unwrapped, and the detector's output beside each when `ted` is
   not NULL. The eye is dp_tx_center()'s (a rectangle is sample-and-hold,
   centered past its origin, doppler#3473), and `tau * sps` has to be a whole
   number of samples. Returns 1 when all were emitted. */
static inline int
rs_settle_run_acq (int pulse, double sps, size_t m, double bn, double tau,
                   uint32_t seed, size_t want, double *e, double *ted,
                   int detector, double esn0_db, double start, long *locked_at,
                   size_t acq_symbols, double acq_quality, double *handoff,
                   double *lstat, long *handoff_at, unsigned char *lflag,
                   int handover)
{
  dp_tx_cfg_t c = dp_tx_defaults ();
  c.sps         = sps;
  c.beta        = 0.35;
  c.span        = 8;
  c.tau         = tau;
  c.seed        = seed;
  c.nsym        = want + 40u;
  if (pulse == RATESYNC_PULSE_IANDD)
    c.pulse = DP_TX_NRZ;
  double          eye = dp_tx_center (&c, 0);
  size_t          n   = 0;
  float _Complex *x   = dp_tx_make (&c, NULL, &n);
  if (isfinite (esn0_db) && pulse != RATESYNC_PULSE_IANDD)
    {
      /* the root-raised cosine's Es is the stimulus' pulse energy, which
         this harness does not state yet: refused, not guessed */
      free (x);
      return 0;
    }
  if (x && isfinite (esn0_db))
    {
      /* complex AWGN at the stated Es/N0: a unit-amplitude NRZ symbol
         carries energy sps in input samples, and dp_cgauss() is unit power,
         so sigma^2 is the noise power a sample. The noise stream is the
         suite's convention, seed ^ 0x9e3779b9. */
      const double sigma = sqrt (sps / pow (10.0, esn0_db / 10.0));
      uint32_t     nst   = seed ^ 0x9e3779b9u;
      for (size_t i = 0; i < n; i++)
        x[i] += (float)sigma * dp_cgauss (&nst);
    }
  dp_ratesync_state_t *s = dp_ratesync_create (sps, pulse, c.beta, c.span, m,
                                               1024, bn, 0.707, detector);
  /* `handover` (a development configuration, not a shipped one): the
     derivative's converter (RC_ARM_SYMBOL), the loop run as Gardner on it
     with Gardner's own slope, switched in place to the derivative, with
     its slope from the tables, at the first lock declaration; nothing is
     reset. `detector` must be RATESYNC_TED_DERIVATIVE. `handover` 2 runs
     Gardner on those arms and never switches. */
  double deriv_scale = 0.0;
  if (s && handover)
    {
      deriv_scale = s->loop.ted_scale;
      s->loop.ted = RATESYNC_TED_GARDNER;
      const double k
          = dp_symsync_ted_slope (RATESYNC_TED_GARDNER, pulse, c.beta, c.span);
      s->loop.ted_scale = 1.0 / k;
    }
  /* a start `start` symbols late of the eye, when finite: the seed places
     the loop there, at any fraction (the stimulus moves only by whole
     samples); otherwise RateSync's own start */
  if (s && isfinite (start))
    (void)dp_ratesync_seed (s, eye + start * sps, 0.0);
  /* the built-in acquisition: the estimator seeds the loop, and `handoff`
     gets the timing error of the first symbol the closed loop emits */
  if (s && acq_symbols)
    (void)dp_ratesync_configure_acquisition (s, acq_symbols, acq_quality);
  if (handoff)
    *handoff = NAN;
  if (handoff_at)
    *handoff_at = -1;
  if (locked_at)
    *locked_at = -1;
  size_t ne = 0;
  for (size_t i = 0; x && s && i < n && ne < want; i++)
    {
      const ratesync_loop_t *l    = &s->loop;
      const double           next = dp_ratesync_next_read (s);
      /* one output period, and how many outputs ahead the next strobe is */
      const double per = s->decim / (l->term_rate + l->ctrl);
      const size_t k   = (l->m - l->out_count % l->m) % l->m;
      float _Complex y;
      if (ratesync_step (s, x[i], &y))
        {
          double d = (next + (double)k * per - eye) / sps;
          d -= floor (d + 0.5);
          if (ne)
            d -= floor (d - e[ne - 1] + 0.5);
          if (ted)
            ted[ne] = dp_ratesync_get_timing_error (s);
          if (lstat)
            lstat[ne] = s->loop.lock_stat; /* the last decision's */
          if (lflag)
            lflag[ne] = (unsigned char)s->loop.lock.locked;
          if (locked_at && *locked_at < 0 && s->loop.lock.locked)
            *locked_at = (long)ne;
          if (handover == 1 && s->loop.ted == RATESYNC_TED_GARDNER
              && s->loop.lock.locked)
            {
              s->loop.ted       = RATESYNC_TED_DERIVATIVE;
              s->loop.ted_scale = deriv_scale;
            }
          if (handoff && isnan (*handoff) && s->loop.state == RATESYNC_TRACKING
              && !s->loop.seed_left)
            {
              *handoff = d - floor (d + 0.5);
              if (handoff_at)
                *handoff_at = (long)ne;
              /* the record restarts its unwrap at the hand-off, so a
                 symbol picked before it is not a symbol moved after it */
            }
          e[ne++] = d;
        }
    }
  free (x);
  dp_ratesync_destroy (s);
  return ne == want;
}

/* rs_settle_run_acq() with no acquisition. */
static inline int
rs_settle_run_from (int pulse, double sps, size_t m, double bn, double tau,
                    uint32_t seed, size_t want, double *e, double *ted,
                    int detector, double esn0_db, double start,
                    long *locked_at)
{
  return rs_settle_run_acq (pulse, sps, m, bn, tau, seed, want, e, ted,
                            detector, esn0_db, start, locked_at, 0, 0.0, NULL,
                            NULL, NULL, NULL, 0);
}

/* rs_settle_run_from() from RateSync's own start. */
static inline int
rs_settle_run_noisy (int pulse, double sps, size_t m, double bn, double tau,
                     uint32_t seed, size_t want, double *e, double *ted,
                     int detector, double esn0_db)
{
  return rs_settle_run_from (pulse, sps, m, bn, tau, seed, want, e, ted,
                             detector, esn0_db, NAN, NULL);
}

/* rs_settle_run_noisy() with no noise. */
static inline int
rs_settle_run_ted (int pulse, double sps, size_t m, double bn, double tau,
                   uint32_t seed, size_t want, double *e, double *ted,
                   int detector)
{
  return rs_settle_run_noisy (pulse, sps, m, bn, tau, seed, want, e, ted,
                              detector, INFINITY);
}

/* rs_settle_run_ted() on Gardner, the detector the settle figure is
   stated for. */
static inline int
rs_settle_run (int pulse, double sps, size_t m, double bn, double tau,
               uint32_t seed, size_t want, double *e, double *ted)
{
  return rs_settle_run_ted (pulse, sps, m, bn, tau, seed, want, e, ted,
                            RATESYNC_TED_GARDNER);
}

typedef struct
{
  double start; /* mean error at symbol 0, from where it ends       */
  double worst; /* largest |mean residual| in [from, RS_SETTLE_END) */
  int    from;  /* ceil(settle_time) of an object at the defaults   */
  int    over;  /* symbols there over 2% of the start + K se        */
} rs_settle_t;

/* `seeds` data patterns at one offset, the loop at `bn`; `from` is read
   from an object at the default bn, which is the figure under test.
   Returns 1, or 0 when a run came up short. */
static inline int
rs_settle_measure (int pulse, double sps, size_t m, double tau, int seeds,
                   rs_settle_t *r)
{
  static double e[RS_SETTLE_N], sum[RS_SETTLE_N], sq[RS_SETTLE_N];
  memset (sum, 0, sizeof sum);
  memset (sq, 0, sizeof sq);
  dp_ratesync_state_t *s = dp_ratesync_create (
      sps, pulse, 0.35, 8, m, 1024, 0.01, 0.707, RATESYNC_TED_GARDNER);
  if (!s)
    return 0;
  r->from = (int)ceil (dp_ratesync_get_settle_time (s));
  dp_ratesync_destroy (s);
  for (int k = 0; k < seeds; k++)
    {
      if (!rs_settle_run (pulse, sps, m, 0.01, tau, 7u + 31u * (uint32_t)k,
                          RS_SETTLE_N, e, NULL))
        return 0;
      /* each run against where it ends itself, so the noise of that
         reference is in the standard error; this also takes out a run that
         settled a whole symbol over */
      double end = 0.0;
      for (int n = RS_SETTLE_END; n < RS_SETTLE_N; n++)
        end += e[n] / RS_SETTLE_TAIL;
      for (int n = 0; n < RS_SETTLE_N; n++)
        {
          sum[n] += e[n] - end;
          sq[n] += (e[n] - end) * (e[n] - end);
        }
    }
  r->start = sum[0] / seeds;
  r->over  = 0;
  r->worst = 0.0;
  for (int n = r->from; n < RS_SETTLE_END; n++)
    {
      const double mean = sum[n] / seeds;
      const double se   = sqrt (fabs (sq[n] / seeds - mean * mean) / seeds);
      const double left = fabs (mean);
      r->over += left > 0.02 * fabs (r->start) + RS_SETTLE_K * se;
      if (left > r->worst)
        r->worst = left;
    }
  return 1;
}

#endif /* RATESYNC_SETTLE_TEST_H */

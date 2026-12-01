/**
 * @file ratesync_derivative_curve.c
 * @brief RateSync's derivative-bank detector held to its tables: the
 *        open-loop error curve over +-0.24 symbol on every pulse RateSync
 *        builds it for, and the noiseless settling from a seed.
 *
 * The full checks, moved here unchanged from test_ratesync_core.c (#3491):
 * the tables' walk under a thread sanitizer costs about 27 s for 75 places
 * on the root-raised cosine, too much for the instrumented suites. Reduced
 * copies stay in test_ratesync_core.c (test_derivative_curve_reduced,
 * test_derivative_settles_reduced), so the sanitizers, coverage and every
 * platform still run the detector's sign, slope and gain; they read the
 * root-raised cosine at sps 4, m 2, whose create is the cheaper one under
 * a thread sanitizer, and these full checks keep it at 8/2. These full
 * versions run only in the `sweep validators` job: x86_64 Linux on the
 * pinned image.
 *
 * Sabotages, each red under --check: the slope's reciprocal doubled or its
 * sign flipped in dp_ratesync_loop_bind_cascade() (the curve's slope
 * check), and halved (the settle rows).
 *
 * Usage:  validate_ratesync_derivative_curve [--check]
 *         (both modes run the same checks: they are the spot check)
 */
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/ratesync/ratesync_core.h"
#include "doppler/ratesync/ratesync_private.h"
#include "dp_test.h"
#include "dp_tx_test.h"
#include "ratesync/ratesync_settle_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define _BETA 0.35
#define _SPAN 8

/* The derivative detector's open-loop error curve is the tables'
 * (dp_RateConverter_derivative_error()): its sign, its slope and where its
 * zero is, with no assumption that the zero is at the eye.
 *
 * Open loop: bn = 0, a loop that does not steer, and RateSync built for a
 * symbol 1/512 longer than the stimulus', so with the control at zero the
 * strobe reads 1/512 symbol later each symbol and slides through the whole
 * symbol every 512, visiting the arms and the places in them evenly. The
 * stimulus is at a whole sps, as the plans RateSync is tested and used on
 * are. The stimulus is noiseless, so
 * what scatters the error is the data pattern alone. Each emitted symbol's
 * place is read from the terminal stage (dp_ratesync_next_read(), against
 * the stimulus' eye, as rs_run() does) and its normalized error from the
 * loop (dp_ratesync_get_timing_error(), the raw error over the tables'
 * slope). They are binned over +-0.24 symbol about the tables' zero, 0.02
 * wide, and each bin's mean is held to the tables' mean error at the bin's
 * mean place, over the same slope:
 *
 *   |mean - expected| <= K se + bend
 *
 * `se` is the standard error of the bin's mean from its mean in each of the
 * 16 passes through the symbol, which are 512 symbols apart (the symbols
 * inside one pass are neighbors and are not independent). `K` = 5: 100
 * comparisons (at most 25 bins, four plans) at a t of 15 degrees of freedom
 * have a chance under 2e-2 that any is over by noise alone, and the run is
 * deterministic, so a pass is a pass every run. `bend` is what reading the
 * curve at the bin's mean place instead of meaning it across the bin can
 * leave, from the tables themselves: |e(lo) + e(hi) - 2 e(mid)| / 6 over
 * the slope. The plan's converter is built for the 1/512-longer symbol;
 * reading a stimulus that much shorter moves the curve by about 1/512 of
 * itself, under 5e-4 here, inside the bound and stated rather than
 * removed.
 *
 * Each plan's slope against the tables', fitted through the zero over its
 * held bins pass by pass, is also held to 1 within K standard errors of
 * the 16 passes: a gain error moves every bin together, which one bin's
 * scatter hides.
 *
 * Plans: every pulse RateSync builds the detector for, on the arms it
 * builds it on (RC_ARM_SYMBOL): the rectangle at m 2, 4 and 8 and the
 * root-raised cosine at m 2, all at sps 8. The root-raised cosine is held
 * over the whole +-0.24. The rectangle is held only in the bins inside
 * half an input sample of the zero (+-1/16 symbol at sps 8): the tables
 * average over where the symbol's edges fall among the input samples, and
 * at a whole sps those are fixed, so further out a rectangle's curve has a
 * structure every input sample (1/8 symbol here) that the tables mean
 * away. That is measured, printed below the bins, and not held to them.
 * Sabotages: the slope's
 * reciprocal doubled, and its sign flipped (both in the bind) -> the
 * bins off the zero go over. */
#define RS_CURVE_PASSES 16
#define RS_CURVE_BINS 25
#define RS_CURVE_W 0.02
#define RS_CURVE_K 5.0

static int
test_derivative_open_loop_curve (void)
{
  static const struct
  {
    int    pulse;
    size_t m;
  } plans[]        = { { RATESYNC_PULSE_IANDD, 2 },
                       { RATESYNC_PULSE_IANDD, 4 },
                       { RATESYNC_PULSE_IANDD, 8 },
                       { RATESYNC_PULSE_RRC, 2 } };
  const double sps = 8.0, eps = 1.0 / 512.0;
  const size_t lead = 64, nsym = lead + RS_CURVE_PASSES * 512 + 8;
  size_t       over = 0, filled = 0, held = 0;
  double       worst = 0.0, worst_slope = 0.0;
  for (size_t pi = 0; pi < sizeof plans / sizeof plans[0]; pi++)
    {
      dp_tx_cfg_t c = dp_tx_defaults ();
      c.sps         = sps;
      c.beta        = _BETA;
      c.span        = _SPAN;
      c.seed        = 7u;
      c.nsym        = nsym + 120u;
      if (plans[pi].pulse == RATESYNC_PULSE_IANDD)
        c.pulse = DP_TX_NRZ;
      const double         eye = dp_tx_center (&c, 0);
      size_t               n   = 0;
      float _Complex      *x   = dp_tx_make (&c, NULL, &n);
      dp_ratesync_state_t *s   = dp_ratesync_create (
          sps * (1.0 + eps), plans[pi].pulse, _BETA, _SPAN, plans[pi].m, 1024,
          0.0, 0.707, RATESYNC_TED_DERIVATIVE);
      DP_REQUIRE (x != NULL && s != NULL);
      double zero = 0.0, k = 0.0;
      DP_REQUIRE (dp_RateConverter_derivative_ted (s->mf, &zero, &k) == DP_OK);
      static double sum[RS_CURVE_BINS][RS_CURVE_PASSES],
          sd[RS_CURVE_BINS][RS_CURVE_PASSES];
      static size_t cnt[RS_CURVE_BINS][RS_CURVE_PASSES];
      memset (sum, 0, sizeof sum);
      memset (sd, 0, sizeof sd);
      memset (cnt, 0, sizeof cnt);
      size_t ne = 0;
      for (size_t i = 0; i < n && ne < nsym; i++)
        {
          const ratesync_loop_t *l    = &s->loop;
          const double           next = dp_ratesync_next_read (s);
          const double           per  = s->decim / (l->term_rate + l->ctrl);
          const size_t           kk   = (l->m - l->out_count % l->m) % l->m;
          float _Complex y;
          if (!ratesync_step (s, x[i], &y))
            continue;
          if (ne++ < lead)
            continue;
          double d = (next + (double)kk * per - eye) / sps;
          d -= floor (d + 0.5);
          const double u = (d - zero) / RS_CURVE_W + 0.5 * RS_CURVE_BINS;
          if (!(u >= 0.0) || !(u < (double)RS_CURVE_BINS))
            continue;
          const size_t b = (size_t)u;
          const size_t g = (size_t)((double)(ne - lead) * eps);
          if (g >= RS_CURVE_PASSES)
            continue;
          sum[b][g] += dp_ratesync_get_timing_error (s);
          sd[b][g] += d;
          cnt[b][g]++;
        }
      DP_CHECK (ne == nsym);
      /* the tables at each bin's mean place, and either side of the bin */
      double at[3 * RS_CURVE_BINS], et[3 * RS_CURVE_BINS];
      double mean[RS_CURVE_BINS], se[RS_CURVE_BINS];
      int    ok[RS_CURVE_BINS];
      for (size_t b = 0; b < RS_CURVE_BINS; b++)
        {
          double sm = 0.0, dm = 0.0, s2 = 0.0;
          size_t nb = 0, ng = 0;
          for (size_t g = 0; g < RS_CURVE_PASSES; g++)
            if (cnt[b][g])
              {
                const double mg = sum[b][g] / (double)cnt[b][g];
                sm += mg;
                s2 += mg * mg;
                dm += sd[b][g];
                nb += cnt[b][g];
                ng++;
              }
          ok[b] = ng == RS_CURVE_PASSES;
          filled += ok[b];
          mean[b] = ng ? sm / (double)ng : 0.0;
          se[b]   = ng > 1
                        ? sqrt (fmax (0.0, s2 / (double)ng - mean[b] * mean[b])
                                / (double)(ng - 1))
                        : INFINITY;
          const double dbar = nb ? dm / (double)nb : zero;
          const double lo
              = zero + ((double)b - 0.5 * RS_CURVE_BINS) * RS_CURVE_W;
          at[3 * b]     = dbar;
          at[3 * b + 1] = lo;
          at[3 * b + 2] = lo + RS_CURVE_W;
        }
      DP_REQUIRE (
          dp_RateConverter_derivative_error (s->mf, 3 * RS_CURVE_BINS, at, et)
          == DP_OK);
      double bx[RS_CURVE_PASSES] = { 0 }, bxx[RS_CURVE_PASSES] = { 0 };
      /* a rectangle: the bins wholly inside half an input sample of the
         zero */
      const double reach = plans[pi].pulse == RATESYNC_PULSE_IANDD
                               ? 0.5 / sps - 0.5 * RS_CURVE_W
                               : INFINITY;
      for (size_t b = 0; b < RS_CURVE_BINS; b++)
        {
          if (!ok[b])
            continue;
          const double want = et[3 * b] / k;
          const double mid
              = ((double)b + 0.5 - 0.5 * RS_CURVE_BINS) * RS_CURVE_W;
          if (fabs (mid) > reach + 1e-12)
            {
              printf ("    %s m %zu, not held: at %+.3f the error is %+.4f, "
                      "the tables' %+.4f\n",
                      plans[pi].pulse == RATESYNC_PULSE_RRC ? "RRC" : "rect",
                      plans[pi].m, at[3 * b], mean[b], want);
              continue;
            }
          held++;
          /* the slope through the held bins, pass by pass: a gain error
             moves every bin off the zero together */
          for (size_t g = 0; g < RS_CURVE_PASSES; g++)
            {
              bx[g] += want * sum[b][g] / (double)cnt[b][g];
              bxx[g] += want * want;
            }
          const double bend
              = fabs (et[3 * b + 1] + et[3 * b + 2] - 2.0 * et[3 * b]) / 6.0
                / fabs (k);
          const double bound = RS_CURVE_K * se[b] + bend;
          const double r     = fabs (mean[b] - want) / bound;
          if (r > worst)
            worst = r;
          if (r > 1.0)
            {
              over++;
              DP_TEST_ERR ("  %s m %zu: at %+.3f the error is %+.4f, the "
                           "tables' %+.4f (bound %.4f)\n",
                           plans[pi].pulse == RATESYNC_PULSE_RRC ? "RRC"
                                                                 : "rect",
                           plans[pi].m, at[3 * b], mean[b], want, bound);
            }
        }
      /* the measured slope over the tables', 1 when they agree */
      double bs = 0.0, bs2 = 0.0;
      for (size_t g = 0; g < RS_CURVE_PASSES; g++)
        {
          const double bg = bx[g] / bxx[g];
          bs += bg;
          bs2 += bg * bg;
        }
      const double beta = bs / RS_CURVE_PASSES;
      const double bse  = sqrt (fmax (0.0, bs2 / RS_CURVE_PASSES - beta * beta)
                                / (RS_CURVE_PASSES - 1));
      const double br   = fabs (beta - 1.0) / (RS_CURVE_K * bse);
      if (br > worst_slope)
        worst_slope = br;
      if (br > 1.0)
        {
          over++;
          DP_TEST_ERR ("  %s m %zu: slope %.3f of the tables' (se %.3f)\n",
                       plans[pi].pulse == RATESYNC_PULSE_RRC ? "RRC" : "rect",
                       plans[pi].m, beta, bse);
        }
      printf ("  derivative open loop, %s m %zu: zero %+.4f, slope %.3f a "
              "symbol; measured %.3f of it (se %.3f)\n",
              plans[pi].pulse == RATESYNC_PULSE_RRC ? "RRC" : "rect",
              plans[pi].m, zero, k, beta, bse);
      dp_ratesync_destroy (s);
      free (x);
    }
  /* every bin filled in every pass, so no comparison was skipped */
  /* the root-raised cosine's 25 and the rectangles' 5 each */
  DP_CHECK (filled == 4 * RS_CURVE_BINS);
  DP_CHECK (held == RS_CURVE_BINS + 3 * 5);
  DP_CHECK (over == 0);
  printf ("  derivative open loop: worst bin at %.2f of its bound, worst "
          "slope at %.2f\n",
          worst, worst_slope);
  return 0;
}

/* The derivative detector's noiseless settling, held to the bound
   test_settle_time_from_an_offset() holds Gardner to (its comment says why
   five standard errors): from ceil(settle_time) on, the mean error over
   data patterns is at or under 2% of the start plus RS_SETTLE_K standard
   errors. settle_time is the linear loop's, its slope taken as 1, so the
   start is put where the tables' curve is within 20% of that line: the
   loop is seeded (dp_ratesync_seed()) +-0.04 symbol from the eye, and the
   tables' mean error there over 0.04 times their slope is asserted to be at
   least 0.8 before the runs. 60 data patterns a row; rows: the
   root-raised cosine at m 2, sps 8, both signs.

   Not the rectangle. At sps 8 its noiseless data-pattern jitter is so
   much larger than 2% of a start inside its linear range that its rows
   pass with the loop at half its gain (25% to 33% of the start left at
   symbol 260, all inside five standard errors at 60 patterns): a row that
   cannot fail. The rectangle's slope, which sets its settling, is held by
   test_derivative_open_loop_curve(), where half the gain fails.

   Sabotage: the slope's reciprocal halved in the bind, a loop at half its
   gain -> 60 and 66 symbols over the bound. */
static int
test_derivative_settles_from_a_seed (void)
{
  static const struct
  {
    int    pulse;
    size_t m;
  } plans[] = { { RATESYNC_PULSE_RRC, 2 } };
  for (size_t pi = 0; pi < sizeof plans / sizeof plans[0]; pi++)
    {
      dp_ratesync_state_t *s = dp_ratesync_create (
          8.0, plans[pi].pulse, _BETA, _SPAN, plans[pi].m, 1024, 0.01, 0.707,
          RATESYNC_TED_DERIVATIVE);
      DP_REQUIRE (s != NULL);
      double zero = 0.0, k = 0.0, at[2], et[2];
      DP_REQUIRE (dp_RateConverter_derivative_ted (s->mf, &zero, &k) == DP_OK);
      at[0] = zero - 0.04;
      at[1] = zero + 0.04;
      DP_REQUIRE (dp_RateConverter_derivative_error (s->mf, 2, at, et)
                  == DP_OK);
      if (pi == 0)
        {
          /* a reset object runs as a fresh one, which the sweep relies on */
          static double ea[RS_SETTLE_N], eb[RS_SETTLE_N];
          rs_run_t      q = { 0 };
          q.pulse         = plans[pi].pulse;
          q.sps           = 8.0;
          q.m             = plans[pi].m;
          q.bn            = 0.01;
          q.seed          = 38u;
          q.detector      = RATESYNC_TED_DERIVATIVE;
          q.seeded        = 1;
          q.start         = 0.04;
          rs_rec_t o      = { 0 };
          o.e             = ea;
          DP_CHECK (rs_run (&q, RS_SETTLE_N, &o));
          /* leave it somewhere else first */
          for (size_t i = 0; i < 4000; i++)
            {
              float _Complex y;
              (void)ratesync_step (s, (float)(i % 13) * 0.1f - 0.6f, &y);
            }
          q.reuse = s;
          o.e     = eb;
          DP_CHECK (rs_run (&q, RS_SETTLE_N, &o));
          DP_CHECK (memcmp (ea, eb, sizeof ea) == 0);
        }
      dp_ratesync_destroy (s);
      for (int side = 0; side < 2; side++)
        {
          const double lin = et[side] / k / (at[side] - zero);
          DP_CHECK (lin >= 0.8);
          rs_settle_t r;
          const int   ran = rs_settle_measure_seeded (
              plans[pi].pulse, 8.0, plans[pi].m, side ? 0.04 : -0.04,
              RATESYNC_TED_DERIVATIVE, 60, NULL, 0, &r);
          DP_CHECK (ran);
          if (!ran)
            continue;
          printf ("  derivative settle, %s m %zu: start %+.4f symbol (the "
                  "tables' curve %.2f of its line there), worst residual "
                  "from symbol %d %.1f%% of it, %d symbols over the bound\n",
                  plans[pi].pulse == RATESYNC_PULSE_RRC ? "RRC" : "rect",
                  plans[pi].m, r.start, lin, r.from,
                  100.0 * r.worst / fabs (r.start), r.over);
          DP_CHECK (r.from < RS_SETTLE_END);
          /* the seed's 0.04 from the eye, less the loop's standing offset,
             which the start is measured from */
          DP_CHECK (fabs (r.start) > 0.025);
          DP_CHECK (r.over == 0);
        }
    }
  return 0;
}

int
main (int argc, char **argv)
{
  (void)argc;
  (void)argv;
  (void)test_derivative_open_loop_curve ();
  (void)test_derivative_settles_from_a_seed ();
  DP_TEST_END ("validate_ratesync_derivative_curve");
}

/**
 * @file ppe_screen.c
 * @brief What PolynomialPhaseEstimator's first pass can cost it: how far
 *        under its own full row the full search's winner reads there.
 *
 * A long rate search looks at every rate with a short transform and again,
 * at full length, from the highest down, until one is more than 0.25 dB under
 * the best full row so far (ppe_core.h, dp_ppe_estimate()). An estimate
 * differs from the whole surface's only if the surface's winner read further
 * than that under its own full row, and no step to a higher neighbour reaches
 * it. Each draw makes the estimate both ways, on the shipped noise. The whole
 * surface is the estimator with its screen off, as it searches eight rates or
 * fewer.
 *
 * Rows: the two searches of a CCSDS 415.1 hand-over (dp_ppe_grid()'s 729
 * rates at 4,106 samples and 1,085 at 5,652) and the certified report's (53
 * rates at 512 samples), each with a tone at -11 dB a sample chirping
 * anywhere in the span, with one near the noise's own peaks, with noise
 * alone, where the rates' heights are nearest each other, and with a tone
 * present for only a half to a twelfth of the segment, anywhere in it, whose
 * peak is as wide as it is short.
 *
 * What a miss does. A winner that read too low is nearly always beside a
 * rate that did not, and the search steps to it. Where it is not, the rate
 * returned has a full row at least as high as the bar's, and the winner read
 * under the bar less the margin, so the peak returned is lower than the best
 * by less than what the winner read low by, less 0.25 dB: a second peak level
 * with the first, which noise could as well have put on top. A step is 1 / (2
 * T^2) Hz/s for a segment of T seconds. Each miss is counted, with the most it
 * lost and the furthest it went.
 *
 * The margin is measured and not a bound. The bound is
 * -20 log10 cos(pi (n - 1) / (2 scr_nfft)), 3 dB at twice the length: no
 * spectrum of n samples can peak higher over its samples. In noise most
 * rates are within that of each other. Each row prints the most full rows a
 * draw needed, and how many the bound in the margin's place would need.
 *
 * Asserted: with the tone at -11 dB every answer is equal, and so is every
 * one of --check's. In the other rows at most 1 in 1,000 differs, and by no
 * more than that. No draw takes more points than dp_ppe_cost() says, counted
 * where each transform runs, no row is transformed twice, and none
 * of a tone or noise needs a quarter of a long search's full rows. The draw
 * that needs the most is timed, the longest call a receiver's hand-over makes;
 * no time is asserted. A row's draws with no miss still allow a rate of
 * misses: the last lines print its 95% limit for each group of sizes.
 *
 * A pulse is the signal that costs the most: one sample with 50 dB more energy
 * than the noise of the whole segment, anywhere in its middle half (nearer an
 * end the taper takes it away). Its spectrum is flat at every chirp rate, so
 * no rate can be ruled out, and it takes the points dp_ppe_cost() says to the
 * last one. At 30 dB some draws still rule rates out. Its rows
 * are the grids of the two CCSDS 415.1 receivers, read off receivers built for
 * the floor and the most Doppler rate of a link without pre-compensation,
 * 1,335 Hz/s at 2.2 GHz and 1,700 at 2.8. Without --check they are timed, and
 * so are two longer searches: 859 rates over 25,808 sums, which a receiver of
 * 17 partials makes at 400 Hz/s, and 113 over 200,000, transforms of 2^20
 * points. Their time a point is what DP_ASYNC_DSSS_RX_FINE_MAX_POINTS is set
 * from.
 *
 * --check: 1,026 samples, 60 draws a row, and four rows of 25 draws, each
 * with a draw one part of the search decides: the margin, the step to a
 * neighbour, the bar taken from a full row and not the highest screened
 * height, and the parabola through a screened peak. Without that part its row
 * is red.
 *
 * Without --check a row is N draws, and 20 N of the short one; --short
 * leaves the hand-over's sizes out, for the many draws a rare miss needs.
 * --size runs noise alone at one other size, N samples and R rates, and
 * times it; with --pulse, the pulse.
 *
 * Usage:  validate_ppe_screen [--check] [--emit] [--short] [--draws N]
 *                             [--seed S] [--size N R [--pulse]]
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_parallel.h"
#include "doppler/ppe/ppe_core.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SC_MARGIN_DB 0.25 /* ppe_core.c's, as the header states it */
#define SC_DRAWS 2000u
#define SC_TIMED 21      /* estimates a timing is the median of */
#define SC_TIMED_PULSE 5 /* the same, of a pulse: seconds each */
#define SC_PULSE 2       /* sc_row_t.part: a pulse */
#define SC_BLOCK 25u /* draws an estimator makes before the next is built */

typedef struct
{
  size_t n, n_rate;
  double snr_db; /* a sample; -INFINITY for noise alone */
  size_t draws;
  int    exact; /* every answer has to be equal */
  int    timed; /* time the draw with the most full rows */
  int    past;  /* and a winner has to read past the margin */
  int    part;  /* 1: the tone is there for a half to a twelfth of it;
                   SC_PULSE: a pulse and no tone */
  uint64_t seed;
  double  *gap;   /* a draw: how far under its full row the winner read, dB */
  int     *moved; /* a draw: the winner was not the highest screened */
  int     *same;  /* a draw: the two answers equal             */
  double  *off;   /* a draw: how many steps from the winner the answer is */
  double  *low;   /* and how much lower its peak, dB */
  size_t  *full;  /* a draw: full rows it made */
  size_t  *wide;  /* and what the bound for a margin would make */
  double  *took;  /* a draw: the transform points, counted as they ran */
} sc_row_t;

static int
cmp (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/* The next draw of a block, into y. */
static void
sc_draw (const sc_row_t *r, double max_rate, dp_awgn_state_t *g, uint64_t *st,
         float _Complex *y)
{
  (void)dp_awgn_generate (g, r->n, y, r->n);
  if (r->part == SC_PULSE)
    {
      y[(size_t)((0.25 + 0.5 * dp_uni64 (st)) * (double)r->n)]
          = (float)sqrt (1e5 * (double)r->n);
      return;
    }
  const double f    = 0.9 * (dp_uni64 (st) - 0.5);
  const double rate = 2.0 * max_rate * (dp_uni64 (st) - 0.5);
  const double a    = pow (10.0, r->snr_db / 20.0);
  size_t       from = 0, len = r->n;
  if (r->part)
    {
      len  = (size_t)((double)r->n / (2.0 + 10.0 * dp_uni64 (st)));
      from = (size_t)((double)(r->n - len) * dp_uni64 (st));
    }
  for (size_t m = from; m < from + len; m++)
    {
      const double t = (double)m;
      y[m] += (float _Complex) (
          a * cexp (2.0 * M_PI * I * (f * t + 0.5 * rate * t * t)));
    }
}

/* The median time of SC_TIMED, or SC_TIMED_PULSE, estimates of draw d on one
 * thread, ms. */
static double
sc_time (const sc_row_t *r, size_t d)
{
  const size_t     b        = d / SC_BLOCK;
  const double     n        = (double)r->n;
  const double     max_rate = ((double)r->n_rate - 0.5) / (4.0 * n * n);
  dp_ppe_state_t  *p        = dp_xnn (dp_ppe_create (r->n, max_rate));
  dp_awgn_state_t *g
      = dp_xnn (dp_awgn_create (r->seed + 1000u * b, (float)M_SQRT1_2));
  float _Complex *y  = dp_xmallocn (r->n, sizeof *y);
  uint64_t        st = r->seed + 1000u * b + 1u;
  double          ms[SC_TIMED];
  for (size_t i = b * SC_BLOCK; i <= d; i++)
    sc_draw (r, max_rate, g, &st, y);
  const int runs = r->part == SC_PULSE ? SC_TIMED_PULSE : SC_TIMED;
  for (int i = 0; i < runs; i++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      (void)dp_ppe_estimate (p, y, r->n);
      ms[i] = 1e3 * jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  qsort (ms, (size_t)runs, sizeof *ms, cmp);
  free (y);
  dp_awgn_destroy (g);
  dp_ppe_destroy (p);
  return ms[runs / 2];
}

static void
sc_block (size_t b, void *ctx)
{
  const sc_row_t  *r        = ctx;
  const double     n        = (double)r->n;
  const double     max_rate = ((double)r->n_rate - 0.5) / (4.0 * n * n);
  dp_ppe_state_t  *p        = dp_xnn (dp_ppe_create (r->n, max_rate));
  dp_ppe_state_t  *q        = dp_xnn (dp_ppe_create (r->n, max_rate));
  dp_awgn_state_t *g
      = dp_xnn (dp_awgn_create (r->seed + 1000u * b, (float)M_SQRT1_2));
  float _Complex *y  = dp_xmallocn (r->n, sizeof *y);
  uint64_t        st = r->seed + 1000u * b + 1u;
  q->scr_nfft        = 0; /* no screen: every rate at full length */
  for (size_t d = b * SC_BLOCK; d < (b + 1) * SC_BLOCK && d < r->draws; d++)
    {
      sc_draw (r, max_rate, g, &st, y);
      const dp_ppe_result_t e  = dp_ppe_estimate (p, y, r->n);
      const dp_ppe_result_t w  = dp_ppe_estimate (q, y, r->n);
      size_t                hi = 0, top = 0;
      for (size_t i = 0; i < p->n_rate; i++)
        {
          hi  = q->rowpk[i] > q->rowpk[hi] ? i : hi;
          top = p->scr_pk[i] > p->scr_pk[top] ? i : top;
        }
      r->gap[d]   = q->rowpk[hi] - p->scr_pk[hi];
      r->moved[d] = hi != top;
      const double bound
          = -20.0
            * log10 (cos (M_PI * (n - 1.0) / (2.0 * (double)p->scr_nfft)));
      r->took[d] = (double)p->points;
      r->full[d] = r->wide[d] = 0;
      for (size_t i = 0; i < p->n_rate; i++)
        {
          r->full[d] += !isnan (p->rowpk[i]);
          r->wide[d] += p->scr_pk[i] >= q->rowpk[hi] - bound;
        }
      size_t got = top; /* the rate the two passes answered with */
      for (size_t i = 0; i < p->n_rate; i++)
        got = p->rowpk[i] > p->rowpk[got] ? i : got;
      r->same[d] = memcmp (&e, &w, sizeof e) == 0;
      r->off[d]  = r->same[d] ? 0.0 : fabs ((double)got - (double)hi);
      r->low[d]  = r->same[d] ? 0.0 : q->rowpk[hi] - q->rowpk[got];
    }
  free (y);
  dp_awgn_destroy (g);
  dp_ppe_destroy (p);
  dp_ppe_destroy (q);
}

/* Runs one row and returns how many of its answers differ. */
static size_t
run_row (sc_row_t r, int emit)
{
  r.gap   = dp_xmallocn (r.draws, sizeof *r.gap);
  r.same  = dp_xmallocn (r.draws, sizeof *r.same);
  r.off   = dp_xmallocn (r.draws, sizeof *r.off);
  r.moved = dp_xmallocn (r.draws, sizeof *r.moved);
  r.low   = dp_xmallocn (r.draws, sizeof *r.low);
  r.full  = dp_xmallocn (r.draws, sizeof *r.full);
  r.wide  = dp_xmallocn (r.draws, sizeof *r.wide);
  r.took  = dp_xmallocn (r.draws, sizeof *r.took);
  dp_parallel_for ((r.draws + SC_BLOCK - 1) / SC_BLOCK, sc_block, &r, 0);
  size_t same = 0, moved = 0, full = 0, wide = 0, slow = 0;
  double off = 0.0, low = 0.0;
  for (size_t d = 0; d < r.draws; d++)
    {
      same += r.same[d] != 0;
      moved += r.moved[d] != 0;
      slow = r.full[d] > full ? d : slow;
      full = r.full[d] > full ? r.full[d] : full;
      wide = r.wide[d] > wide ? r.wide[d] : wide;
      off  = fmax (off, r.off[d]);
      low  = fmax (low, r.low[d]);
    }
  qsort (r.gap, r.draws, sizeof *r.gap, cmp);
  const double p99 = r.gap[(size_t)(0.99 * (double)(r.draws - 1))];
  const double max = r.gap[r.draws - 1];
  /* The most points a draw took, and what was said before. A draw's are one
     short row a rate and one long one for each rate that has a full row, so a
     row made twice is seen. */
  const double half
      = ((double)r.n_rate - 0.5) / (4.0 * (double)r.n * (double)r.n);
  dp_ppe_state_t *p    = dp_xnn (dp_ppe_create (r.n, half));
  const size_t    nfft = p->nfft;
  double          took = 0.0;
  size_t          once = 0;
  for (size_t d = 0; d < r.draws; d++)
    {
      took = fmax (took, r.took[d]);
      once += r.took[d]
              == (double)p->n_rate * (double)p->scr_nfft
                     + (double)r.full[d] * (double)nfft;
    }
  const double cost = dp_ppe_cost (r.n, half);
  dp_ppe_destroy (p);
  if (emit)
    printf (
        "%zu,%zu,%.0f,%d,%zu,%zu,%zu,%.4f,%.4f,%.0f,%.4f,%zu,%zu,%.0f,%.0f\n",
        r.n, r.n_rate, r.snr_db, r.part, r.draws, same, moved, p99, max, off,
        low, full, wide, took, cost);
  else
    printf (
        "  %zu samples, %zu rates, %.0f dB%s: %zu of %zu equal; the winner "
        "read at most %.3f dB under its full row, and was not the "
        "highest screened in %zu. A miss: at most %.0f steps off and "
        "%.3f dB lower. Full rows: at most %zu, %zu with the bound for a "
        "margin. %.3g points, and at most %.3g said before\n",
        r.n, r.n_rate, r.snr_db,
        r.part == SC_PULSE ? ", a pulse"
        : r.part           ? ", partly there"
                           : "",
        same, r.draws, max, moved, off, low, full, wide, took, cost);
  if (r.timed && !emit)
    {
      const double ms = sc_time (&r, slow);
      printf ("    the draw with %zu full rows takes %.1f ms on one thread, "
              "%.1f ns a point\n",
              full, ms, 1e6 * ms / took);
    }
  if (r.exact)
    DP_CHECK_MSG (same == r.draws,
                  "the two passes answer as the surface does");
  DP_CHECK_MSG ((r.draws - same) * 1000 <= r.draws, "a miss is rare");
  DP_CHECK_MSG (low <= fmax (0.0, max - SC_MARGIN_DB),
                "and loses less than the winner read low by");
  DP_CHECK_MSG (took <= cost, "within the cost stated");
  DP_CHECK_MSG (once == r.draws, "and no row is transformed twice");
  if (r.part == SC_PULSE)
    DP_CHECK_MSG (took >= cost, "a pulse takes all of it");
  else if (r.n_rate > 100)
    DP_CHECK_MSG (4 * full < r.n_rate, "most rates are ruled out");
  if (r.past)
    DP_CHECK_MSG (max > SC_MARGIN_DB, "a winner read past the margin");
  if (r.part != SC_PULSE)
    DP_CHECK_MSG (moved > 0, "the control: a margin of 0 would lose some");
  free (r.gap);
  free (r.same);
  free (r.off);
  free (r.moved);
  free (r.low);
  free (r.full);
  free (r.wide);
  free (r.took);
  return r.draws - same;
}

/* The grid of the hand-over of a receiver built for the 415.1-B-1 floor at
   this carrier and Doppler rate, with the shipped code. */
static int
sc_grid_415 (double fc, double rate, size_t *n, size_t *n_rate)
{
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, DP_CCSDS_415_SF, dp_ccsds_415_chip_rate (fc),
      DP_CCSDS_415_SYM_TEST, DP_CCSDS_415_FS, 2,
      dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST),
      1e-3, 0.9, DP_CCSDS_415_SPAN_HZ, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false,
      100000, fc, 0.0, false, dp_ccsds_415_frame_default (), rate, true, -1, 0,
      0.0);
  DP_REQUIRE (rx != NULL && rx->fine_on);
  size_t nfft;
  *n = rx->fine_cap;
  DP_CHECK (dp_ppe_grid (*n, rx->fine.max_rate, &nfft, n_rate) == DP_OK);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

int
main (int argc, char **argv)
{
  int      emit = 0, chk = 0, brief = 0, pulse = 0;
  size_t   draws = SC_DRAWS, one_n = 0, one_r = 0;
  uint64_t seed = 1;
  for (int i = 1; i < argc; i++)
    {
      emit |= strcmp (argv[i], "--emit") == 0;
      chk |= strcmp (argv[i], "--check") == 0;
      brief |= strcmp (argv[i], "--short") == 0;
      pulse |= strcmp (argv[i], "--pulse") == 0;
      if (strcmp (argv[i], "--draws") == 0 && i + 1 < argc)
        draws = strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--seed") == 0 && i + 1 < argc)
        seed = strtoull (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--size") == 0 && i + 2 < argc)
        {
          one_n = strtoul (argv[++i], NULL, 10);
          one_r = strtoul (argv[++i], NULL, 10);
        }
    }
  DP_REQUIRE (draws >= 1);
  /* Fewer rates have no first pass to compare. */
  DP_REQUIRE (one_n == 0 || one_r > 8);
  if (emit)
    printf ("# "
            "screen\nn,n_rate,snr_db,part,draws,same,moved,p99_db,max_db,off_"
            "steps,"
            "off_db,full,wide,took,cost\n");
  if (one_n)
    {
      sc_row_t r = { .n      = one_n,
                     .n_rate = one_r,
                     .snr_db = -INFINITY,
                     .draws  = draws,
                     .seed   = seed,
                     .part   = pulse ? SC_PULSE : 0,
                     .timed  = 1 };
      (void)run_row (r, emit);
      if (emit)
        DP_TEST_EMIT_END ("validate_ppe_screen");
      DP_TEST_END ("validate_ppe_screen");
    }
  static const struct
  {
    size_t n, n_rate;
    double weak; /* a tone whose peak is near the noise's highest, dB */
  } size[]
      = { { 4106, 729, -24.0 }, { 5652, 1085, -25.0 }, { 512, 53, -16.0 } };
  /* [a tone partly there][512 samples] */
  size_t tried[2][2] = { { 0 } }, missed[2][2] = { { 0 } };
  for (int k = brief && !chk ? 2 : 0; k < 3; k++)
    for (int i = 0; i < (chk ? 1 : 4); i++)
      {
        const double weak = chk ? -18.0 : size[k].weak;
        /* a fifth of the segment, about the middle of the range, has the
           weak tone's peak at 14 dB more */
        const double snr[] = { -11.0, weak, -INFINITY, weak + 14.0 };
        sc_row_t     r     = { .seed = seed, .n = 1026, .n_rate = 183 };
        r.snr_db           = snr[chk ? k : i];
        r.draws            = 60;
        r.exact            = chk || i == 0;
        if (!chk)
          {
            r.n      = size[k].n;
            r.n_rate = size[k].n_rate;
            r.timed  = r.n_rate > 100;
            r.draws  = r.n < 1000 ? 20 * draws : draws;
          }
        const int s = r.n < 1000;
        r.part      = !chk && i == 3;
        tried[r.part][s] += r.draws;
        missed[r.part][s] += run_row (r, emit);
      }
  for (int k = 0; !emit && !chk && k < 4; k++)
    {
      const size_t bad = missed[k / 2][k % 2], of = tried[k / 2][k % 2];
      if (of == 0)
        continue;
      printf ("  %s, %s: %zu of %zu differ, at most %.4f%% of the time "
              "(95%%)\n",
              k % 2 ? "512 samples" : "the hand-over's sizes",
              k / 2 ? "a tone partly there" : "noise and a whole tone", bad,
              of,
              100.0 * dp_det_rate_interval ((double)bad, (double)of, 0.95).hi);
    }
  if (chk)
    {
      /* The margin decides one of these: the winner is 25 rates from the
         highest screened, and is lost at a margin of 0.15 dB or less. */
      sc_row_t m = { .n      = 512,
                     .n_rate = 53,
                     .snr_db = -INFINITY,
                     .draws  = 25,
                     .seed   = 416005,
                     .exact  = 1 };
      (void)run_row (m, emit);
      /* and the step to a neighbour one of these: the winner screens 0.272 dB
         low, under the margin, beside a rate that is kept. */
      sc_row_t r = { .n      = 512,
                     .n_rate = 53,
                     .snr_db = -16.0,
                     .draws  = 25,
                     .seed   = 241077,
                     .exact  = 1,
                     .past   = 1 };
      (void)run_row (r, emit);
      /* The highest screened rate of one of these is some dB over its own
         full row: a bar taken from it stops the search before the winner. */
      sc_row_t b = { .n      = 64,
                     .n_rate = 53,
                     .snr_db = -INFINITY,
                     .draws  = 25,
                     .seed   = 12056,
                     .exact  = 1 };
      (void)run_row (b, emit);
      /* The winner of one of these is lost where a screened peak is the
         highest sample and not the parabola through it. */
      sc_row_t p = { .n      = 512,
                     .n_rate = 53,
                     .snr_db = -3.0,
                     .draws  = 25,
                     .seed   = 701940,
                     .exact  = 1,
                     .part   = 1 };
      (void)run_row (p, emit);
    }
  sc_row_t u[4] = { { .n = 0 },
                    { .n = 0 },
                    { .n = 25808, .n_rate = 859 },
                    { .n = 200000, .n_rate = 113 } };
  DP_REQUIRE (sc_grid_415 (DP_CCSDS_415_FC_LO, 1335.0, &u[0].n, &u[0].n_rate)
              == 0);
  DP_REQUIRE (sc_grid_415 (DP_CCSDS_415_FC_HI, 1700.0, &u[1].n, &u[1].n_rate)
              == 0);
  for (int i = 0; i < (chk ? 2 : 4); i++)
    {
      u[i].snr_db = -INFINITY;
      u[i].part   = SC_PULSE;
      u[i].draws  = chk ? 1 : 5;
      u[i].seed   = seed;
      u[i].exact  = 1;
      u[i].timed  = !chk;
      (void)run_row (u[i], emit);
    }
  if (emit)
    DP_TEST_EMIT_END ("validate_ppe_screen");
  DP_TEST_END ("validate_ppe_screen");
}

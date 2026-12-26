#include "doppler/detection/detection_core.h"
#include "doppler/dp_complex.h"
#include "doppler/ppe/ppe_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* y[m] = exp(j2π(f·m + ½·r·m²)) — a unit-amplitude linear chirp. */
static void
synth_chirp (float _Complex *y, size_t L, double f, double r)
{
  for (size_t m = 0; m < L; m++)
    {
      double ph
          = 2.0 * M_PI * (f * (double)m + 0.5 * r * (double)m * (double)m);
      y[m] = (float)cos (ph) + (float)sin (ph) * I;
    }
}

/* The noise threshold (doppler#3293): what the header says of it.
 *
 * Noise passes at the probability asked for: 3,000 dwells of 1,024 Gaussian
 * samples at a pfa of 0.1, the count within 4 standard deviations of 300. The
 * control is the count of a separate cell a sample, ln(n / pfa) bin means:
 * its own passes on the same dwells must fall outside that band. The larger
 * run is native/validation/ppe_noise_threshold.c.
 *
 * The numbers the header states, the definition that ties the count to the
 * threshold, its growth with the length and the rate span, and the refusals.
 * Sabotage: the count n -> the passes and the numbers, red; the 2.51 dB
 * dropped -> the passes, red; the rate term dropped -> its growth, red; the
 * length check dropped -> max_len + 1, red. */
static int
_test_noise_threshold (void)
{
  const size_t    n   = 1024;
  const double    pfa = 0.1;
  const int       nd  = 3000;
  dp_ppe_state_t *p   = dp_ppe_create (n, 0.0);
  float _Complex *y   = malloc (n * sizeof *y);
  DP_REQUIRE (p && y);
  double       t   = 0.0;
  const double thr = dp_ppe_noise_threshold_db (p, n, pfa);
  DP_CHECK (thr == dp_ppe_noise_design (n, 0.0, pfa, &t));
  const double sep = thr + 10.0 * log10 (log ((double)n / pfa) / t);
  uint32_t     st  = 3293u;
  int          k = 0, k_sep = 0;
  for (int d = 0; d < nd; d++)
    {
      for (size_t i = 0; i < n; i++)
        y[i] = dp_cgauss (&st);
      const double s = dp_ppe_estimate (p, y, n).snr_db;
      k += s > thr;
      k_sep += s > sep;
    }
  const double want = pfa * nd, sd = sqrt (want * (1.0 - pfa));
  printf ("  noise threshold: %d of %d dwells pass, %.0f designed; a separate "
          "cell a sample %d\n",
          k, nd, want, k_sep);
  DP_CHECK (fabs (k - want) <= 4.0 * sd);
  DP_CHECK_MSG (k_sep - want > 4.0 * sd, "the control is outside the band");

  /* The header's numbers, and the two functions' definition. */
  const double db = dp_ppe_noise_design (3268, 0.0, 1e-3, &t);
  DP_CHECK_NEAR (db, 14.44, 0.005);
  DP_CHECK_NEAR (t, 15.62, 0.005);
  DP_CHECK_NEAR (dp_ppe_noise_cells (3268, 0.0, t) / 3268.0, 1.86, 0.005);
  const double spans[] = { 0.0, 1e-6, 1e-4 };
  double       prev    = 0.0;
  for (int i = 0; i < 3; i++)
    {
      const double d = dp_ppe_noise_design (512, spans[i], 1e-3, &t);
      DP_CHECK_NEAR (-expm1 (-dp_ppe_noise_cells (512, spans[i], t) * exp (-t))
                         / 1e-3,
                     1.0, 1e-9);
      DP_CHECK (d > prev);
      prev = d;
    }
  DP_CHECK (dp_ppe_noise_design (1024, 0.0, 1e-3, NULL)
            > dp_ppe_noise_design (512, 0.0, 1e-3, NULL));
  /* A length read from a shorter window scales with it. */
  DP_CHECK_NEAR (dp_ppe_noise_cells (40960, 0.0, 15.0)
                     / dp_ppe_noise_cells (4096, 0.0, 15.0),
                 10.0, 1e-9);

  /* Refusals, each beside the nearest value it takes. */
  DP_CHECK (isfinite (dp_ppe_noise_threshold_db (p, 4, pfa)));
  DP_CHECK (isnan (dp_ppe_noise_threshold_db (p, 3, pfa)));
  DP_CHECK (isnan (dp_ppe_noise_threshold_db (p, n + 1, pfa)));
  t = 7.0;
  DP_CHECK (isnan (dp_ppe_noise_design (n, 0.0, 0.0, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, 0.0, 1.0, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, 0.0, NAN, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, -1.0, pfa, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, INFINITY, pfa, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (4, 0.0, 0.5, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (16, 0.0, 0.9, &t)));
  DP_CHECK (t == 7.0);
  DP_CHECK (isfinite (dp_ppe_noise_design (4, 0.0, 0.3, NULL)));
  DP_CHECK (isfinite (dp_ppe_noise_design (16, 0.0, 0.8, NULL)));
  DP_CHECK (isfinite (dp_ppe_noise_cells (n, 0.0, 1.0)));
  DP_CHECK (isnan (dp_ppe_noise_cells (n, 0.0, 0.5)));
  DP_CHECK (isnan (dp_ppe_noise_cells (3, 0.0, 2.0)));
  free (y);
  dp_ppe_destroy (p);
  return 0;
}

/* What the estimator says of itself, against what it then does. */
typedef struct
{
  size_t n;
  double snr_db, rate, max_rate;
} perf_row_t;

typedef struct
{
  double wrong, miss; /* fractions of the dwells */
  double sd;          /* of freq_norm, cycles a sample */
  double sd_mid;      /* the same, carried to mid-segment */
} perf_got_t;

/* `nd` tones in unit noise, each chirping at r->rate about its center. An
   estimate over two bins (1/n) from the center's frequency is wrong; a right
   one under the threshold is missed. Without a rate search the frequency
   found is the center's, and with one it is the first sample's. */
static int
perf_measure (const perf_row_t *r, double thr, int nd, uint32_t seed,
              perf_got_t *g)
{
  dp_ppe_state_t *p = dp_ppe_create (r->n, r->max_rate);
  float _Complex *y = malloc (r->n * sizeof *y);
  DP_REQUIRE (p && y);
  const double half  = 0.5 * (double)(r->n - 1);
  const double first = r->max_rate > 0.0 ? -r->rate * half : 0.0;
  const double a     = pow (10.0, r->snr_db / 20.0);
  int          wrong = 0, miss = 0;
  double       sum = 0.0, mid = 0.0;
  for (int d = 0; d < nd; d++)
    {
      const double f = 0.3 * (double)d / nd - 0.1;
      for (size_t i = 0; i < r->n; i++)
        {
          const double m  = (double)i - half;
          const double ph = 2.0 * M_PI * (f * m + 0.5 * r->rate * m * m);
          y[i]            = (float)(a * cos (ph)) + (float)(a * sin (ph)) * I
                            + dp_cgauss (&seed);
        }
      const dp_ppe_result_t e   = dp_ppe_estimate (p, y, r->n);
      const double          err = e.freq_norm - f - first;
      const double          at  = e.freq_norm + e.rate_norm * half - f;
      if (fabs (at) * (double)r->n > 2.0)
        {
          wrong++;
          continue;
        }
      miss += e.snr_db < thr;
      sum += err * err;
      mid += at * at;
    }
  g->wrong  = (double)wrong / nd;
  g->miss   = (double)miss / nd;
  g->sd     = sqrt (sum / (nd - wrong));
  g->sd_mid = sqrt (mid / (nd - wrong));
  free (y);
  dp_ppe_destroy (p);
  return 0;
}

/* dp_ppe_performance(): the header's promises, each on the shipped estimator.
 *
 * 2,000 dwells a row. A steady tone of 1,024 samples at -15 dB: the misses
 * are at most what is said and within 4 standard deviations of it, the wrong
 * peaks are at most, the frequency error is within 10%. Its control is the
 * miss a rectangular window would have, outside the band. A strong tone of 16
 * samples: misses that only the lift of the tone's own lobe explains, so a
 * model without it says none. A chirp nobody searches: more misses than a
 * steady tone's, and no more than is said. Then what freq_sd leaves out.
 * Sabotage: perf_level_lift() returning 0 -> the 16-sample row red; the chirp
 * loss dropped -> the chirp row red; pw = 1 -> the first row red;
 * PPE_WINDOW_DB at 80 in perf_window() alone -> the first row red. */
static int
_test_performance (void)
{
  const double     pfa    = 1e-3;
  const int        nd     = 2000;
  const perf_row_t rows[] = { { 1024, -15.0, 0.0, 0.0 },
                              { 16, 6.0, 0.0, 0.0 },
                              { 1024, -15.0, 4e-6, 0.0 } };
  double           steady = 0.0;
  for (int i = 0; i < 3; i++)
    {
      const perf_row_t          *r   = &rows[i];
      const double               snr = pow (10.0, r->snr_db / 10.0);
      const dp_ppe_performance_t e
          = dp_ppe_performance_design (r->n, snr, r->rate, 0.0, pfa, 0);
      perf_got_t g;
      DP_REQUIRE (perf_measure (r, e.threshold_db, nd, 4098u + (uint32_t)i, &g)
                  == 0);
      const double sd = sqrt (e.p_miss * (1.0 - e.p_miss) / nd);
      printf ("  %4zu samples, %+.0f dB, chirp %g: missed %.4f of at most "
              "%.4f, wrong %.4f of %.4f, sd %.2e of %.2e\n",
              r->n, r->snr_db, r->rate, g.miss, e.p_miss, g.wrong, e.p_wrong,
              g.sd, e.freq_sd);
      DP_CHECK (e.threshold_db == dp_ppe_noise_design (r->n, 0.0, pfa, NULL));
      DP_CHECK (g.miss <= e.p_miss + 4.0 * sd);
      DP_CHECK (g.wrong <= e.p_wrong + 4.0 * sqrt (e.p_wrong / nd) + 1.0 / nd);
      if (i == 0)
        {
          steady = e.p_miss;
          DP_CHECK (fabs (g.miss - e.p_miss) <= 4.0 * sd);
          DP_CHECK (fabs (g.sd / e.freq_sd - 1.0) < 0.10);
          DP_CHECK (e.chirp_loss_db == 0.0 && e.rho == 1024.0 * snr);
          double t;
          (void)dp_ppe_noise_design (r->n, 0.0, pfa, &t);
          const double rect
              = 1.0 - dp_marcum_q (1, sqrt (2.0 * e.rho), sqrt (2.0 * t));
          DP_CHECK_MSG (fabs (g.miss - rect) > 4.0 * sd,
                        "the control: a rectangular window's miss");
        }
      else if (i == 1)
        DP_CHECK (g.miss > 0.01);
      else
        {
          DP_CHECK (e.chirp_loss_db > 0.5);
          DP_CHECK_MSG (g.miss > steady + 4.0 * sd,
                        "the control: a steady tone's miss");
        }
    }

  /* How far under the truth freq_sd is with a chirp or a search: the numbers
     in the header, each within 15%. The first row is the control, where it
     is right. */
  const struct
  {
    perf_row_t row;
    double     off, off_mid;
  } drift[] = { { { 1024, -11.0, 0.0, 0.0 }, 1.0, 1.0 },
                { { 1024, -11.0, 4e-6, 0.0 }, 1.5, 1.5 },
                { { 1024, -11.0, 8e-6, 0.0 }, 4.6, 4.6 },
                { { 512, -11.0, 2e-5, 4e-5 }, 4.6, 1.3 } };
  for (int i = 0; i < 4; i++)
    {
      const perf_row_t          *r = &drift[i].row;
      const dp_ppe_performance_t e = dp_ppe_performance_design (
          r->n, pow (10.0, r->snr_db / 10.0), r->rate, r->max_rate, pfa, 0);
      perf_got_t g;
      DP_REQUIRE (perf_measure (r, e.threshold_db, nd, 77u + (uint32_t)i, &g)
                  == 0);
      printf ("  %4zu samples, %.0f dB, chirp %g of %g searched, loss %.2f "
              "dB: sd %.2f times what is said, %.2f mid-segment\n",
              r->n, r->snr_db, r->rate, r->max_rate, e.chirp_loss_db,
              g.sd / e.freq_sd, g.sd_mid / e.freq_sd);
      DP_CHECK (fabs (g.sd / e.freq_sd / drift[i].off - 1.0) < 0.15);
      DP_CHECK (fabs (g.sd_mid / e.freq_sd / drift[i].off_mid - 1.0) < 0.15);
    }

  /* A search counts its rates as more noise and takes the chirp's loss out;
     samples that may be missing cost a miss and move no threshold. */
  const dp_ppe_performance_t off
      = dp_ppe_performance_design (512, 0.05, 1e-5, 0.0, pfa, 0),
      on      = dp_ppe_performance_design (512, 0.05, 1e-5, 4e-5, pfa, 0),
      shorter = dp_ppe_performance_design (512, 0.05, 1e-5, 0.0, pfa, 64);
  DP_CHECK (off.chirp_loss_db > 0.0 && on.chirp_loss_db == 0.0);
  DP_CHECK (on.threshold_db > off.threshold_db);
  DP_CHECK (shorter.p_miss > off.p_miss);
  DP_CHECK (shorter.threshold_db == off.threshold_db);
  /* The bound stays a probability where the noise wins. */
  DP_CHECK (dp_ppe_performance_design (1024, 1e-3, 0.0, 0.0, pfa, 0).p_wrong
            == 1.0);

  /* dp_ppe_meets() is the same answer, past 4,096 samples too, where it reads
     a shorter window: each side of the probability itself, and far off. */
  const size_t lens[]  = { 512, 4096, 5000, 20000, 20000 };
  const double chirp[] = { 0.0, 0.0, 0.0, 0.0, 5e-9 };
  for (int i = 0; i < 5; i++)
    {
      const double               snr = 45.0 / (double)lens[i];
      const dp_ppe_performance_t e
          = dp_ppe_performance_design (lens[i], snr, chirp[i], 0.0, pfa, 0);
      const double right = 1.0 - (e.p_wrong + e.p_miss);
      DP_CHECK (right > 0.5 && right < 1.0);
      const double off_by[] = { 1e-9, 1e-3, 0.1 };
      for (int k = 0; k < 3; k++)
        {
          const double d = off_by[k] * (1.0 - right);
          DP_CHECK (
              dp_ppe_meets (lens[i], snr, chirp[i], 0.0, pfa, 0, right - d)
              == 1);
          DP_CHECK (
              dp_ppe_meets (lens[i], snr, chirp[i], 0.0, pfa, 0, right + d)
              == 0);
        }
    }

  /* The estimator's own face is the same function, at its rate span. */
  dp_ppe_state_t *p = dp_ppe_create (512, 4e-5);
  DP_REQUIRE (p != NULL);
  volatile double            db = -13.0; /* so pow() is libm's, not folded */
  const dp_ppe_performance_t a
      = dp_ppe_performance (p, 512, db, 1e-5, pfa),
      b = dp_ppe_performance_design (512, pow (10.0, db / 10.0), 1e-5, 4e-5,
                                     pfa, 0);
  DP_CHECK (a.p_miss == b.p_miss && a.p_wrong == b.p_wrong
            && a.freq_sd == b.freq_sd);

  /* Refusals, each beside the nearest value it takes. */
  DP_CHECK (isfinite (dp_ppe_performance (p, 512, 0.0, 4e-5, pfa).p_miss));
  DP_CHECK (isnan (dp_ppe_performance (p, 513, 0.0, 0.0, pfa).p_miss));
  DP_CHECK (isnan (dp_ppe_performance (p, 512, 0.0, 4.1e-5, pfa).p_miss));
  const struct
  {
    size_t n;
    double snr, rate, max_rate, pfa;
    size_t n_short;
    int    ok;
  } c[] = { { 8, 1.0, 0.0, 0.0, pfa, 4, 1 },
            { 8, 1.0, 0.0, 0.0, pfa, 5, 0 },
            { 4, 1.0, 0.0, 0.0, pfa, 0, 1 },
            { 3, 1.0, 0.0, 0.0, pfa, 0, 0 },
            { 64, 0.0, 0.0, 0.0, pfa, 0, 0 },
            { 64, -1.0, 0.0, 0.0, pfa, 0, 0 },
            { 64, NAN, 0.0, 0.0, pfa, 0, 0 },
            { 64, INFINITY, 0.0, 0.0, pfa, 0, 0 },
            { 64, 1.0, NAN, 0.0, pfa, 0, 0 },
            { 64, 1.0, 0.0, -1.0, pfa, 0, 0 },
            { 64, 1.0, 0.0, INFINITY, pfa, 0, 0 },
            { 64, 1.0, 0.0, 0.0, 0.0, 0, 0 },
            { 64, 1.0, 0.0, 0.0, 1.0, 0, 0 },
            { 16, 1.0, 0.0, 0.0, 0.9, 0, 0 } };
  for (size_t i = 0; i < sizeof c / sizeof *c; i++)
    {
      const dp_ppe_performance_t e = dp_ppe_performance_design (
          c[i].n, c[i].snr, c[i].rate, c[i].max_rate, c[i].pfa, c[i].n_short);
      const int all  = isfinite (e.p_miss) && isfinite (e.p_wrong)
                       && isfinite (e.freq_sd) && isfinite (e.threshold_db)
                       && isfinite (e.chirp_loss_db) && isfinite (e.rho);
      const int none = isnan (e.p_miss) && isnan (e.p_wrong)
                       && isnan (e.freq_sd) && isnan (e.threshold_db)
                       && isnan (e.chirp_loss_db) && isnan (e.rho);
      if (!(c[i].ok ? all : none))
        printf ("  refusal row %zu\n", i);
      DP_CHECK (c[i].ok ? all : none);
      DP_CHECK (c[i].ok
                || !dp_ppe_meets (c[i].n, c[i].snr, c[i].rate, c[i].max_rate,
                                  c[i].pfa, c[i].n_short, 1e-6));
    }
  DP_CHECK (dp_ppe_meets (64, 10.0, 0.0, 0.0, pfa, 0, 0.5) == 1);
  DP_CHECK (dp_ppe_meets (64, 10.0, 0.0, 0.0, pfa, 0, 0.0) == 0);
  DP_CHECK (dp_ppe_meets (64, 10.0, 0.0, 0.0, pfa, 0, 1.0) == 0);
  dp_ppe_destroy (p);
  return 0;
}

int
main (void)
{
  DP_REQUIRE (_test_noise_threshold () == 0);
  DP_REQUIRE (_test_performance () == 0);
  const size_t L    = 512;
  const float  ftol = 5e-3f, rtol = 5e-6f;

  /* Argument validation. */
  DP_CHECK (dp_ppe_create (2, 0.0) == NULL);   /* max_len < 4 */
  DP_CHECK (dp_ppe_create (64, -1.0) == NULL); /* negative rate span */
  /* A length whose 4x power-of-two FFT is not a size: the smallest is
     SIZE_MAX/8 + 2 (2^61 + 1 on LP64), whose next power of two quadrupled
     wraps. Refused before any allocation, so no huge request is made. */
  DP_CHECK (dp_ppe_create (SIZE_MAX / 8u + 2u, 0.0) == NULL);

  /* dp_ppe_grid() is what create sizes itself with, counted without
     building: the same answers, the same refusals, and the rate count
     capped (8,193) where the span asks for more than a size_t holds.
     Sabotage: the cap dropped -> the last row red. */
  {
    size_t nfft = 7, n_rate = 7;
    DP_CHECK (dp_ppe_grid (2, 0.0, &nfft, &n_rate) == DP_ERR_INVALID);
    DP_CHECK (dp_ppe_grid (64, -1.0, &nfft, &n_rate) == DP_ERR_INVALID);
    DP_CHECK (dp_ppe_grid (64, NAN, &nfft, &n_rate) == DP_ERR_INVALID);
    DP_CHECK (dp_ppe_grid (SIZE_MAX / 8u + 2u, 0.0, &nfft, &n_rate)
              == DP_ERR_INVALID);
    DP_CHECK (nfft == 7 && n_rate == 7);
    const double spans[] = { 0.0, 1e-9, 5e-5, 1e-3 };
    const size_t rows[]  = { 1, 3, 53, 1049 };
    for (int i = 0; i < 4; i++)
      {
        dp_ppe_state_t *p = dp_ppe_create (L, spans[i]);
        DP_REQUIRE (p != NULL);
        DP_CHECK (dp_ppe_grid (L, spans[i], &nfft, &n_rate) == DP_OK);
        DP_CHECK (nfft == 4 * L && n_rate == rows[i]);
        DP_CHECK (p->nfft == nfft && p->n_rate == n_rate);
        dp_ppe_destroy (p);
      }
    DP_CHECK (dp_ppe_grid ((size_t)1 << 40, 1.0, &nfft, &n_rate) == DP_OK);
    DP_CHECK (n_rate == 8193);
  }

  /* dp_ppe_cost(): the points of the transforms an estimator makes, counted
     from the built one's own lengths. One transform, eight rates or fewer in
     full, then a first pass over every rate and every rate again. It never
     falls with either argument, which lets a designer bisect on it, and it is
     never more than twice the grid, `n_rate * nfft`, from 5 samples up, which
     is what a caller that counted the grid needs to know. At 4 the first pass
     is the longer transform, so that size is the control. Sabotage: a quarter
     of the full length -> every row red; the first pass counted five times ->
     the last two and twice the grid are red. */
  {
    const double spans[] = { 0.0, 1e-9, 5e-5, 1e-3 };
    const size_t again[] = { 1, 3, 53, 1049 };
    for (int i = 0; i < 4; i++)
      {
        dp_ppe_state_t *p = dp_ppe_create (L, spans[i]);
        DP_REQUIRE (p != NULL);
        const size_t want = p->n_rate * p->scr_nfft + again[i] * p->nfft;
        DP_CHECK (dp_ppe_cost (L, spans[i]) == (double)want);
        dp_ppe_destroy (p);
      }
    DP_CHECK (isnan (dp_ppe_cost (2, 0.0)));
    DP_CHECK (isnan (dp_ppe_cost (64, -1.0)));
    double was  = 0.0;
    int    fell = 0, over = 0;
    for (double r = 0.0; r < 2e-3; r += 2e-6)
      {
        const double c = dp_ppe_cost (L, r);
        fell += c < was;
        was = c;
      }
    was = 0.0;
    for (size_t n = 4; n < 2000; n++)
      {
        const double c = dp_ppe_cost (n, 1e-3);
        size_t       nfft, n_rate;
        DP_REQUIRE (dp_ppe_grid (n, 0.5, &nfft, &n_rate) == DP_OK);
        DP_REQUIRE (n_rate > 8);
        const int twice
            = dp_ppe_cost (n, 0.5) <= 2.0 * (double)nfft * (double)n_rate;
        DP_CHECK (n > 4 || !twice);
        over += n > 4 && !twice;
        fell += c < was;
        was = c;
      }
    DP_CHECK (fell == 0);
    DP_CHECK (over == 0);
  }

  float _Complex *y = malloc (L * sizeof *y);
  DP_CHECK (y != NULL);

  /* ── Doppler-only knob (max_rate = 0): a single FFT, rate forced to 0. ────
   */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 0.0);
    DP_CHECK (p != NULL && p->n_rate == 1);
    synth_chirp (y, L, 0.1, 0.0);
    dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm - 0.1) <= ftol);
    DP_CHECK (e.rate_norm == 0.0);
    dp_ppe_destroy (p);
  }

  /* ── Joint (frequency × chirp-rate) search via the coherent surface. ─────
   */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 5e-5);
    DP_CHECK (p != NULL && p->n_rate > 1);

    synth_chirp (y, L, 0.05, 1e-5); /* +freq, +chirp */
    dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm - 0.05) <= ftol);
    DP_CHECK (fabs (e.rate_norm - 1e-5) <= rtol);

    synth_chirp (y, L, -0.08, -2e-5); /* sign handling */
    e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm + 0.08) <= ftol);
    DP_CHECK (fabs (e.rate_norm + 2e-5) <= rtol);

    synth_chirp (y, L, 0.12, 0.0); /* zero rate inside a rate search */
    e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm - 0.12) <= ftol);
    DP_CHECK (fabs (e.rate_norm) <= rtol);

    /* Out-of-range length → zeroed result, no crash. */
    e = dp_ppe_estimate (p, y, L + 1);
    DP_CHECK (e.freq_norm == 0.0 && e.rate_norm == 0.0);
    dp_ppe_destroy (p);
  }

  /* ── the two passes answer as the whole surface does ──────────────────
   *
   * The reference is the same estimator with its screen off, so that every
   * rate gets a full row: the answers are equal to the bit, for a tone in
   * noise and for noise alone, where the rates' peaks are nearest each other.
   * Sabotage: a neighbour left NaN -> red; the step from rate to rate
   * dropped -> red. The margin is held by validate_ppe_screen --check. */
  for (int noise = 0; noise < 2; noise++)
    {
      const size_t    len = 700; /* no power of two, and under max_len */
      dp_ppe_state_t *p   = dp_ppe_create (721, 1e-4);
      dp_ppe_state_t *q   = dp_ppe_create (721, 1e-4);
      float _Complex *seg = malloc (len * sizeof *seg);
      DP_REQUIRE (p != NULL && q != NULL && seg != NULL);
      DP_REQUIRE (p->scr_nfft >= 2 * 721 && p->n_rate > 100);
      q->scr_nfft       = 0; /* no screen */
      uint32_t st       = 11u + (uint32_t)noise;
      size_t   left_out = 0;
      enum
      {
        n_rate_max = 512
      };
      double pk1[n_rate_max];
      for (int t = 0; t < 40; t++)
        {
          const double u = dp_uni (&st);
          const double v = dp_uni (&st);
          synth_chirp (seg, len, 0.8 * (u - 0.5), 1.9e-4 * (v - 0.5));
          for (size_t i = 0; i < len; i++)
            seg[i] = (noise ? 0.0f : 0.28f) * seg[i] + dp_cgauss (&st);
          const dp_ppe_result_t a = dp_ppe_estimate (p, seg, len);
          const dp_ppe_result_t b = dp_ppe_estimate (q, seg, len);
          DP_CHECK (a.freq_norm == b.freq_norm && a.rate_norm == b.rate_norm
                    && a.snr_db == b.snr_db);
          /* and the same again at each count of threads, to the screened
             height of every rate. Sabotage: a share's rows stepped from the
             last share's instead of started afresh -> red; the last share
             stopped short -> red. */
          DP_REQUIRE (n_rate_max >= p->n_rate);
          memcpy (pk1, p->scr_pk, p->n_rate * sizeof *pk1);
          for (int k = 0; t < 4 && k < 3; k++)
            {
              static const int counts[3] = { 2, 3, 7 };
              DP_CHECK (dp_ppe_set_threads (p, counts[k]) == DP_OK);
              DP_CHECK (dp_ppe_get_threads (p) == counts[k]);
              DP_CHECK (p->pool == NULL); /* none until an estimate */
              for (size_t i = 0; i < p->n_rate; i++)
                p->scr_pk[i] = -1.0; /* a rate no share takes shows */
              const dp_ppe_result_t c = dp_ppe_estimate (p, seg, len);
              DP_CHECK (p->pool != NULL);
              DP_CHECK (memcmp (&c, &a, sizeof c) == 0);
              DP_CHECK (memcmp (pk1, p->scr_pk, p->n_rate * sizeof *pk1) == 0);
            }
          DP_CHECK (dp_ppe_set_threads (p, 1) == DP_OK && p->pool == NULL);
          for (size_t i = 0; i < p->n_rate; i++)
            left_out += isnan (p->rowpk[i]) != 0;
        }
      /* A segment of zeros: every rate is level, the first is the answer,
         and it costs one full row and not all. Sabotage: the empty screen not
         known -> every row full, red. */
      memset (seg, 0, len * sizeof *seg);
      const dp_ppe_result_t z0 = dp_ppe_estimate (p, seg, len);
      const dp_ppe_result_t z1 = dp_ppe_estimate (q, seg, len);
      DP_CHECK (memcmp (&z0, &z1, sizeof z0) == 0);
      DP_CHECK (!isnan (p->rowpk[0]) && isnan (p->rowpk[1]));
      /* A search with nothing to share stays on the caller. */
      dp_ppe_state_t *one = dp_ppe_create (len, 0.0);
      DP_REQUIRE (one != NULL);
      DP_CHECK (dp_ppe_set_threads (one, 4) == DP_OK);
      DP_CHECK (dp_ppe_get_threads (one) == 1);
      dp_ppe_destroy (one);
      /* and it did leave most of them out: under a tenth had a full row */
      DP_CHECK (left_out > 40 * p->n_rate * 9 / 10);
      /* but not on a sixteenth of the length, where the rates are level */
      for (size_t i = 0; i < 721 / 16; i++)
        seg[i] = dp_cgauss (&st);
      (void)dp_ppe_estimate (p, seg, 721 / 16);
      size_t again = 0;
      for (size_t i = 0; i < p->n_rate; i++)
        again += isnan (p->rowpk[i]) == 0;
      DP_CHECK_MSG (2 * again > p->n_rate, "most are transformed twice");
      free (seg);
      dp_ppe_destroy (p);
      dp_ppe_destroy (q);
    }

  /* A capped grid's steps are wide: at 64 samples and a span of 2 the 8,193
     rates are 2 / L^2 apart, so the best one's neighbours are well under it
     and the screen leaves them out. The parabola needs them all the same.
     Sabotage: the neighbours not filled in -> the rate is NaN, red. */
  {
    const size_t    len = 64;
    dp_ppe_state_t *p   = dp_ppe_create (len, 2.0),
                   *q   = dp_ppe_create (len, 2.0);
    DP_REQUIRE (p != NULL && q != NULL && p->n_rate == 8193);
    q->scr_nfft    = 0;
    int      alone = 0;
    uint32_t st    = 3u;
    for (int t = 0; t < 4; t++)
      {
        synth_chirp (y, len, 0.1, 0.01 + 0.3 * p->drate * t);
        for (size_t i = 0; i < len; i++)
          y[i] += 0.1f * dp_cgauss (&st);
        const dp_ppe_result_t a = dp_ppe_estimate (p, y, len);
        const dp_ppe_result_t b = dp_ppe_estimate (q, y, len);
        DP_CHECK (a.freq_norm == b.freq_norm && a.rate_norm == b.rate_norm
                  && a.snr_db == b.snr_db);
        const size_t i = (size_t)lround ((a.rate_norm + 2.0) / p->drate);
        DP_REQUIRE (i > 0 && i + 1 < p->n_rate);
        alone += p->scr_pk[i - 1] < p->scr_pk[i] - 0.25
                 || p->scr_pk[i + 1] < p->scr_pk[i] - 0.25;
      }
    DP_CHECK (alone > 0); /* the case is the one described */
    dp_ppe_destroy (p);
    dp_ppe_destroy (q);
  }

  /* ── sub-bin refinement, at a tolerance that can actually see it ──────
   *
   * The header claims the peak is "refined sub-bin in both axes by
   * parabolic interpolation". The tolerances above cannot check that: at
   * L = 512 an FFT bin is 1/512 = 1.95e-3, so `ftol` of 5e-3 is 2.6 BINS
   * -- wide enough to pass with the interpolation deleted and the raw
   * argmax returned.
   *
   * Measured, the estimator resolves a noiseless tone to about 1e-4 of a
   * bin, so the gate below is set at 0.01 bins: a hundred times tighter
   * than the old tolerance and a hundred times looser than the object
   * achieves, which leaves headroom for a float32 transform without
   * leaving room for the refinement to vanish. */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 0.0);
    DP_CHECK (p != NULL);
    const double binw = 1.0 / (double)L;
    for (int k = 0; k < 8; k++)
      {
        double frac = (double)k / 8.0;
        double f    = (40.0 + frac) * binw;
        synth_chirp (y, L, f, 0.0);
        dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
        DP_CHECK (fabs (e.freq_norm - f) < 0.01 * binw);
      }
    dp_ppe_destroy (p);
  }

  /* ── snr_db carries the COHERENT PROCESSING GAIN ──────────────────────
   *
   * snr_db is documented only as a "winning-row peak-to-mean (rough
   * confidence)" and was checked by nothing at all. It is a peak-to-mean
   * measured AFTER the coherent transform, so it reads roughly
   * 10*log10(L) above the input SNR -- 27 dB at L = 512. A caller
   * thresholding on it without knowing that is comparing an integrated
   * quantity against an input-referred number.
   *
   * Asserted as the RELATIONSHIP, not a literal: doubling the segment
   * length must add about 3 dB on the same input. A literal would pin the
   * noise draw as much as the estimator. */
  {
    const size_t    la = 256, lb = 1024;
    float _Complex *ya = malloc (lb * sizeof *ya);
    DP_CHECK (ya != NULL);
    if (ya)
      {
        double snr[2];
        size_t lens[2] = { la, lb };
        for (int i = 0; i < 2; i++)
          {
            dp_ppe_state_t *p = dp_ppe_create (lens[i], 0.0);
            DP_CHECK (p != NULL);
            synth_chirp (ya, lens[i], 0.05, 0.0);
            dp_ppe_result_t e = dp_ppe_estimate (p, ya, lens[i]);
            snr[i]            = e.snr_db;
            DP_CHECK (e.snr_db > 0.0);
            dp_ppe_destroy (p);
          }
        /* 4x the length is 6.02 dB of coherent gain; allow a wide band
           because the mean of the surface is not exactly the noise floor
           for a noiseless input. */
        DP_CHECK (snr[1] - snr[0] > 3.0);
        DP_CHECK (snr[1] > snr[0]);
        free (ya);
      }
  }

  /* ── the documented input-length floor, and the range of freq_norm ────
   *
   * n_in is documented as `[4, max_len]` and only the upper bound was
   * checked. Below the floor every field must be zeroed rather than the
   * estimator running on a segment too short to have a spectrum.
   *
   * freq_norm is documented as `[-0.5, 0.5)`. Checked at both shoulders,
   * where an off-by-one in the bin-to-frequency mapping would wrap a
   * near-Nyquist tone to the wrong sign -- the failure that reads as a
   * receiver locking to the negative image. */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 0.0);
    DP_CHECK (p != NULL);

    synth_chirp (y, L, 0.05, 0.0);
    for (size_t n = 0; n < 4; n++)
      {
        dp_ppe_result_t e = dp_ppe_estimate (p, y, n);
        DP_CHECK (e.freq_norm == 0.0 && e.rate_norm == 0.0 && e.snr_db == 0.0);
      }
    /* ... and the floor itself works, so the check above is a boundary
       and not a blanket refusal. */
    dp_ppe_result_t ok = dp_ppe_estimate (p, y, 4);
    DP_CHECK (ok.snr_db != 0.0);

    const double edges[4] = { 0.45, 0.499, -0.45, -0.499 };
    for (int i = 0; i < 4; i++)
      {
        synth_chirp (y, L, edges[i], 0.0);
        dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
        DP_CHECK (e.freq_norm >= -0.5 && e.freq_norm < 0.5);
        DP_CHECK (fabs (e.freq_norm - edges[i]) < 1e-4);
        /* The sign survives: a wrapped estimate would land on the far
           shoulder, which |diff| < 1e-4 already excludes, but assert it
           directly so the intent is readable. */
        DP_CHECK ((e.freq_norm > 0.0) == (edges[i] > 0.0));
      }
    dp_ppe_destroy (p);
  }

  /* ── nfft is 4x next_pow_two(max_len), and the header said otherwise ─────
   *
   * The struct field was documented as "next pow2 of max_len" while the
   * implementation uses `next_pow_two (max_len) << 2`. That is not a cosmetic
   * slip: nfft sizes `buf`, `spec` and `mag`, so a caller budgeting memory
   * from the header was out by 4x, and the same 4x is what makes the
   * sub-bin refinement above as accurate as it is. Pinned so the comment
   * and the code cannot drift apart again. */
  {
    const size_t lens[3] = { 100, 512, 800 };
    for (int i = 0; i < 3; i++)
      {
        dp_ppe_state_t *p = dp_ppe_create (lens[i], 0.0);
        DP_CHECK (p != NULL);
        size_t np2 = 1;
        while (np2 < lens[i])
          np2 <<= 1;
        DP_CHECK (p->nfft == np2 * 4);
        DP_CHECK (p->max_len == lens[i]);
        dp_ppe_destroy (p);
      }
  }

  /* ── spectrum() is the row estimate() read ────────────────────────────
   *
   * Its peak is at the estimate's frequency and its snr_db high, within a
   * point's spacing and the interpolation, for a tone and for a chirp with
   * the estimate's rate taken out; without the rate the chirp's peak is
   * lower. Its mean is 0. What it refuses writes nothing. The segment is in
   * noise, 10 dB a sample, as any real one is: without it the height is over
   * the window's own floor, which moves with the rate.
   * Sabotage: the mean left in -> the mean and the height red; the halves
   * not swapped -> the place red; the rate ignored -> the chirp red. */
  for (int chirp = 0; chirp < 2; chirp++)
    {
      const size_t    len = 1024;
      dp_ppe_state_t *p   = dp_ppe_create (len, chirp ? 5e-5 : 0.0);
      float          *db  = p ? malloc (p->nfft * sizeof *db) : NULL;
      float _Complex *seg = malloc (len * sizeof *seg);
      DP_REQUIRE (p != NULL && db != NULL && seg != NULL);
      synth_chirp (seg, len, 0.077, chirp ? 2e-5 : 0.0);
      uint32_t st = 5u;
      for (size_t i = 0; i < len; i++)
        seg[i] += (float)sqrt (0.1) * dp_cgauss (&st);
      const dp_ppe_result_t e = dp_ppe_estimate (p, seg, len);
      const size_t          n = p->nfft;
      DP_CHECK (dp_ppe_spectrum_max_out (p) == n);
      double top[2];
      for (int k = 0; k < 2; k++) /* the rate taken out, then not */
        {
          DP_REQUIRE (
              dp_ppe_spectrum (p, seg, len, k ? 0.0 : e.rate_norm, db, n)
              == n);
          size_t at  = 0;
          double sum = 0.0;
          for (size_t i = 0; i < n; i++)
            {
              sum += db[i];
              at = db[i] > db[at] ? i : at;
            }
          top[k] = db[at];
          DP_CHECK (fabs (sum / (double)n) < 1e-4);
          if (k == 0)
            DP_CHECK (fabs ((double)at / (double)n - 0.5 - e.freq_norm)
                      <= 1.0 / (double)n);
        }
      DP_CHECK (fabs (top[0] - e.snr_db) < 0.2);
      DP_CHECK (chirp ? top[1] < top[0] - 3.0 : top[1] == top[0]);
      db[0] = 7.0f;
      DP_CHECK (dp_ppe_spectrum (p, seg, 3, 0.0, db, n) == 0);
      DP_CHECK (dp_ppe_spectrum (p, seg, len + 1, 0.0, db, n) == 0);
      DP_CHECK (dp_ppe_spectrum (p, seg, len, NAN, db, n) == 0);
      DP_CHECK (dp_ppe_spectrum (p, seg, len, 0.0, db, n - 1) == 0);
      DP_CHECK (db[0] == 7.0f);
      free (db);
      free (seg);
      dp_ppe_destroy (p);
    }

  /* ── reset really is a no-op ──────────────────────────────────────────
   *
   * The header says the estimator keeps no running state and that reset
   * exists only to satisfy the common object protocol. Asserted rather
   * than assumed: an estimate either side of a reset must be bit-identical,
   * which also rules out a reset that clears scratch the next estimate
   * depends on. */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 5e-5);
    DP_CHECK (p != NULL);
    synth_chirp (y, L, 0.077, 8e-6);
    dp_ppe_result_t a = dp_ppe_estimate (p, y, L);
    dp_ppe_reset (p);
    dp_ppe_result_t b = dp_ppe_estimate (p, y, L);
    DP_CHECK (a.freq_norm == b.freq_norm);
    DP_CHECK (a.rate_norm == b.rate_norm);
    DP_CHECK (a.snr_db == b.snr_db);
    dp_ppe_reset (NULL); /* must not crash */
    dp_ppe_destroy (p);
  }

  free (y);
  DP_TEST_END ("test_ppe_core");
}

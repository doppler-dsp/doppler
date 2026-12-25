/**
 * @file symsync_lock.c
 * @brief Monte-Carlo validation: SymbolSync's timing-lock detector actually
 *        hits its configured (pfa, pd) operating point.
 *
 * dp_symsync_configure_lock()'s (avgs, threshold) sizing is a formula supplied
 * directly by a doppler user (not re-derived against a primary source --
 * see symsync_core.c's SYMSYNC_LOCK_DEFAULT_* comment). This harness is the
 * empirical check that formula actually delivers the (pfa, pd) it claims,
 * rather than trusting the derivation on faith:
 *
 *  - PFA: feed pure AWGN, recompute lock_signal independently per symbol
 *    (reading the object's public on-time/mid state directly, bypassing its
 *    own dp_lockdet_step/locked hysteresis so this measures the *raw*
 *    per-block declare rate, not the sticky whole-run flag), block-average
 *    over the configured avgs looks, and count how often that average
 *    exceeds the configured threshold.
 *  - PD: same block-averaging over a real raised-cosine BPSK stream at
 *    exactly the esno_min design SNR.
 *
 * Prior finding (this file's origin): a first Monte Carlo pass found ZERO
 * false declares over 500,000 independent noise-only blocks against a
 * nominal pfa=1e-3 (which would predict ~500) -- the formula's "8"
 * variance-role scale factor is ~6x larger than this statistic's real
 * measured per-look variance (~1.33), so the real declare threshold sits at
 * ~5.4 true standard deviations above the noise mean instead of the ~3.09 a
 * true pfa=1e-3 needs. Both pfa and pd come out safe (fewer false
 * declares, more reliable true declares than the nominal numbers promise)
 * at the cost of larger-than-minimal avgs (declare latency, not
 * reliability). This harness's --check gate is intentionally loose (it
 * confirms the safe-margin direction holds, not the exact 500,000-trial
 * numbers above -- that scale is validation-script territory, not a CI
 * gate) so it stays fast and non-flaky.
 *
 * Usage: symsync_lock [--check]
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/dp_complex.h"
#include "doppler/symsync/symsync_core.h"
#include "dp_rng_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SPS 4

/* Nyquist raised-cosine pulse (matched-filtered), unit symbol period T. */
static double
rc (double t, double beta, double T)
{
  double x = t / T;
  double s = (fabs (x) < 1e-9) ? 1.0 : sin (M_PI * x) / (M_PI * x);
  double d = 1.0 - (2.0 * beta * x) * (2.0 * beta * x);
  double c = (fabs (d) < 1e-9) ? M_PI / 4.0 : cos (M_PI * beta * x) / d;
  return s * c;
}

/* Same statistic as dp_symsync_step_ted()'s lock_signal, recomputed
 * independently so the block average here is untouched by the object's own
 * dp_lockdet_step/n_up/n_down hysteresis (which would make a raw pfa/pd
 * measurement whole-run-sticky rather than per-decision). */
static double
lock_signal (float complex y, float complex mid)
{
  double a = crealf (y) * crealf (y) + cimagf (y) * cimagf (y);
  double b = crealf (mid) * crealf (mid) + cimagf (mid) * cimagf (mid);
  return 2.0 * (a - b) / (a + b + 1e-12);
}

/* The one stimulus both modes read (the Pfa and Pd measurements, the
 * moments and the block grid). Noise-only (h1 = 0) feeds pure AWGN straight
 * into the object, as the false-alarm measurement always did. H1 (h1 = 1)
 * renders raised-cosine BPSK at 4 sps, adds AWGN at esno_db on the samples
 * (per rail, from that chunk's own power), and runs the object over it. The
 * first emitted symbol is skipped to clear the acquisition transient. Each
 * emitted symbol contributes one per-symbol statistic, in order. */
#define STAT_CHUNK_SYM 6000

typedef struct
{
  dp_symsync_state_t *s;
  dp_awgn_state_t    *g;
  uint32_t            bit_st, noise_st;
  int                 h1, warmed, perrail;
  double              esno_db;
  float complex      *rx, *nz;
  double             *buf;
  size_t              nbuf, ibuf;
} stat_src_t;

/* perrail selects the SNR convention for the H1 noise: 0 is TOTAL (the
 * noise power over both rails is P / SNR), 1 is PER-RAIL (each rail carries
 * P / SNR). PER-RAIL is TOTAL at SNR lowered by 10 log10(2) = 3.01 dB, so the
 * one answer dp_awgn_amplitude_for_snr() gives is reused, not re-derived. */
static void
stat_src_create (stat_src_t *src, int h1, double esno_db, uint32_t seed,
                 int perrail)
{
  const size_t n = (size_t)STAT_CHUNK_SYM * SPS;
  memset (src, 0, sizeof *src);
  src->s = dp_symsync_create (SPS, 0.01, 0.707, DP_FARROW_CUBIC,
                              DP_SYMSYNC_TED_GARDNER);
  /* Every stream draws from its own seed, so independent replicates are
   * independent realizations (a fixed seed here made all H1 replicates
   * identical). */
  src->g        = dp_awgn_create (seed ^ 0x5bd1e995u, 1.0f);
  src->bit_st   = seed * 2654435761u + 1u;
  src->noise_st = seed;
  src->h1       = h1;
  src->perrail  = perrail;
  src->esno_db  = esno_db;
  src->rx       = malloc (n * sizeof *src->rx);
  src->nz       = malloc (n * sizeof *src->nz);
  src->buf      = malloc (n * sizeof *src->buf);
  if (!(src->s && src->g && src->rx && src->nz && src->buf))
    abort (); /* out of memory: nothing here can recover */
}

static void
stat_src_destroy (stat_src_t *src)
{
  free (src->rx);
  free (src->nz);
  free (src->buf);
  dp_awgn_destroy (src->g);
  dp_symsync_destroy (src->s);
}

/* Render one chunk of input and run the object over it, appending the
 * per-symbol statistics it emits. */
static void
stat_src_refill (stat_src_t *src)
{
  const size_t   n    = (size_t)STAT_CHUNK_SYM * SPS;
  const double   beta = 0.35, T = SPS, span = 8 * SPS;
  float complex *rx = src->rx;
  src->nbuf = src->ibuf = 0;
  if (!src->h1)
    {
      for (size_t i = 0; i < n; i++)
        rx[i] = dp_cgauss (&src->noise_st);
    }
  else
    {
      for (size_t i = 0; i < n; i++)
        rx[i] = 0.0f;
      for (size_t k = 0; k < (size_t)STAT_CHUNK_SYM; k++)
        {
          int    b = dp_bit (&src->bit_st);
          double c = (double)k * SPS + 1.3;
          if (c + span >= (double)n)
            continue;
          long lo = (long)(c - span), hi = (long)(c + span);
          if (lo < 0)
            lo = 0;
          for (long i = lo; i <= hi && i < (long)n; i++)
            rx[i] += (float)(b * rc ((double)i - c, beta, T));
        }
      double p = 0;
      for (size_t i = 0; i < n; i++)
        p += crealf (rx[i]) * crealf (rx[i]) + cimagf (rx[i]) * cimagf (rx[i]);
      double snr_total_db = src->esno_db - (src->perrail ? 3.0102999566 : 0.0);
      if (dp_awgn_set_amplitude (
              src->g, dp_awgn_amplitude_for_snr ((float)snr_total_db,
                                                 (float)(p / (double)n)))
          != DP_OK)
        abort (); /* the level is always finite here: a hard fault */
      (void)dp_awgn_generate (src->g, n, src->nz, n);
      for (size_t i = 0; i < n; i++)
        rx[i] += src->nz[i];
    }
  for (size_t i = 0; i < n; i++)
    {
      float complex y;
      if (dp_symsync_step (src->s, rx[i], &y))
        {
          if (!src->warmed)
            {
              src->warmed = 1;
              continue;
            }
          src->buf[src->nbuf++] = lock_signal (y, src->s->mid);
        }
    }
}

/* The next per-symbol statistic, in stream order. */
static double
stat_src_next (stat_src_t *src)
{
  while (src->ibuf == src->nbuf)
    stat_src_refill (src);
  return src->buf[src->ibuf++];
}

/* False-alarm rate: pure noise in, count block-average exceedances over
 * n_blocks independent avgs-symbol blocks. */
static double
measure_pfa (size_t avgs, double threshold, long n_blocks, uint32_t seed)
{
  stat_src_t src;
  stat_src_create (&src, 0, 0.0, seed, 0);
  long exceed = 0;
  for (long b = 0; b < n_blocks; b++)
    {
      double sum = 0.0;
      for (size_t k = 0; k < avgs; k++)
        sum += stat_src_next (&src);
      if (sum / (double)avgs > threshold)
        exceed++;
    }
  stat_src_destroy (&src);
  return (double)exceed / (double)n_blocks;
}

/* Detection probability: raised-cosine BPSK + AWGN at exactly esno_db. */
static double
measure_pd (size_t avgs, double threshold, double esno_db, long n_blocks)
{
  stat_src_t src;
  stat_src_create (&src, 1, esno_db, 0u, 0);
  long exceed = 0;
  for (long b = 0; b < n_blocks; b++)
    {
      double sum = 0.0;
      for (size_t k = 0; k < avgs; k++)
        sum += stat_src_next (&src);
      if (sum / (double)avgs > threshold)
        exceed++;
    }
  stat_src_destroy (&src);
  return (double)exceed / (double)n_blocks;
}

/* Independent replication. Each replicate is a fresh loop from create with
 * its own seed and L symbols. The symsync timing loop wanders (a random walk
 * under noise), so the symbols inside one run are not independent: the
 * replicate is the unit. Returns, per replicate, its mean and its S(0) short
 * part; the replicate means carry the low-frequency wander. */
static int
cmp_double (const void *a, const void *b)
{
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

static void
replicate_moments (const char *name, int h1, double esno_db, int perrail,
                   size_t R, size_t L)
{
  double *m  = malloc (R * sizeof *m);
  double *Si = malloc (R * sizeof *Si);
  for (size_t r = 0; r < R; r++)
    {
      stat_src_t src;
      stat_src_create (&src, h1, esno_db, 1000u + (uint32_t)r, perrail);
      double s1 = 0, s2 = 0, s11 = 0, last = 0;
      for (size_t i = 0; i < L; i++)
        {
          double x = stat_src_next (&src);
          s1 += x;
          s2 += x * x;
          if (i > 0)
            s11 += last * x;
          last = x;
        }
      stat_src_destroy (&src);
      double mr = s1 / (double)L;
      double g0 = s2 / (double)L - mr * mr;
      double g1 = s11 / (double)(L - 1) - mr * mr;
      m[r]      = mr;
      Si[r]     = g0 + 2.0 * g1;
    }
  double mu = 0, si = 0, vm = 0;
  for (size_t r = 0; r < R; r++)
    {
      mu += m[r];
      si += Si[r];
    }
  mu /= (double)R;
  si /= (double)R;
  for (size_t r = 0; r < R; r++)
    vm += (m[r] - mu) * (m[r] - mu);
  vm /= (double)(R - 1);
  double se_mu  = sqrt (vm / (double)R);
  double S_low  = (double)L * vm;
  double se_low = S_low * sqrt (2.0 / (double)(R - 1));
  qsort (m, R, sizeof *m, cmp_double);
  printf ("%-17s R=%zu L=%zu\n", name, R, L);
  printf ("  mean of replicate means %+.5f (se %.5f)\n", mu, se_mu);
  printf ("  S(0) short-lag  (mean of g0+2g1 per replicate) %.5f\n", si);
  printf ("  S(0) low-freq   (L x var of replicate means)    %.5f (se %.5f)\n",
          S_low, se_low);
  printf ("  replicate means: min %+.4f  q05 %+.4f  q25 %+.4f  med %+.4f  "
          "q75 %+.4f  q95 %+.4f  max %+.4f\n",
          m[0], m[R / 20], m[R / 4], m[R / 2], m[(3 * R) / 4],
          m[(19 * R) / 20], m[R - 1]);
  free (m);
  free (Si);
}

/* Validity grid for symsync's own key, replicated. Thresholds are the
 * Gaussian at each B from the sizer's mean (0.440) and S(0) (1.3426), as the
 * key is given. Blocks are pooled per replicate: each replicate yields a
 * ratio, and the CI comes from the spread of those ratios over sqrt(R). */
static void
grid_report (size_t R, size_t Tper, int nB, const size_t *Bs, int perrail)
{
  const double mu = 0.440, S0 = 1.3426, pfa = 1e-3, pd = 0.9;
  /* Quantiles from the shared primitive: H0 tail at Q^-1(pfa), H1 at
   * Q^-1(pd) < 0. */
  const double z_fa = dp_det_q_inv (1e-3), z_det = dp_det_q_inv (0.9);
  long        *fa  = calloc ((size_t)nB * R, sizeof *fa);
  long        *det = calloc ((size_t)nB * R, sizeof *det);
  for (size_t r = 0; r < R; r++)
    {
      stat_src_t h0, h1;
      stat_src_create (&h0, 0, 0.0, 50000u + (uint32_t)r, 0);
      stat_src_create (&h1, 1, 10.0, 60000u + (uint32_t)r, perrail);
      for (int bi = 0; bi < nB; bi++)
        {
          size_t B  = Bs[bi];
          double t0 = z_fa * sqrt (S0 / (double)B);
          double t1 = mu + z_det * sqrt (S0 / (double)B);
          for (size_t t = 0; t < Tper; t++)
            {
              double s0 = 0.0, s1 = 0.0;
              for (size_t k = 0; k < B; k++)
                {
                  s0 += stat_src_next (&h0);
                  s1 += stat_src_next (&h1);
                }
              if (s0 / (double)B > t0)
                fa[bi * R + r]++;
              if (s1 / (double)B > t1)
                det[bi * R + r]++;
            }
        }
      stat_src_destroy (&h0);
      stat_src_destroy (&h1);
    }
  printf ("symsync key, %s H1 noise: mu %.3f (sizer), S(0) %.4f (sizer), "
          "pfa %g, pd %g, esno 10 dB; R=%zu replicates x %zu blocks\n",
          perrail ? "PER-RAIL" : "TOTAL", mu, S0, pfa, pd, R, Tper);
  printf ("   B   t0(B)    Pfa_pooled  ratio mean [95%% rep CI]     t1(B)    "
          "Pd_pooled  miss ratio mean [95%% rep CI]\n");
  for (int bi = 0; bi < nB; bi++)
    {
      size_t B  = Bs[bi];
      double t0 = z_fa * sqrt (S0 / (double)B);
      double t1 = mu + z_det * sqrt (S0 / (double)B);
      double rs = 0, rq = 0, ms = 0, mq = 0, Fp = 0, Dp = 0;
      for (size_t r = 0; r < R; r++)
        {
          double pf  = (double)fa[bi * R + r] / (double)Tper;
          double pdd = (double)det[bi * R + r] / (double)Tper;
          double rf = pf / pfa, rm = (1.0 - pdd) / (1.0 - pd);
          rs += rf;
          rq += rf * rf;
          ms += rm;
          mq += rm * rm;
          Fp += pf;
          Dp += pdd;
        }
      double n = (double)R;
      Fp /= n;
      Dp /= n;
      double rmean = rs / n, mmean = ms / n;
      double rse = sqrt ((rq / n - rmean * rmean) * n / (n - 1) / n);
      double mse = sqrt ((mq / n - mmean * mmean) * n / (n - 1) / n);
      printf ("%4zu  %+.4f  %.3e  %.3f [%.3f,%.3f]          %+.4f  %.4f   "
              "%.3f [%.3f,%.3f]\n",
              B, t0, Fp, rmean, rmean - 1.96 * rse, rmean + 1.96 * rse, t1, Dp,
              mmean, mmean - 1.96 * mse, mmean + 1.96 * mse);
    }
  free (fa);
  free (det);
}

/* Block-variance wander check. Each replicate's H0 stream is generated once
 * (L symbols), then the non-overlapping block means at each B are formed from
 * that same stream. B * Var(block mean) is pooled over replicates; the CI
 * comes from the replicate spread. A component with a correlation time much
 * longer than B adds a B-independent variance sigma_w^2, so B * Var is a line
 * in B: intercept S_short, slope sigma_w^2. */
static void
wander_report (size_t R, size_t L)
{
  static const size_t Bs[]
      = { 1, 2, 4, 8, 16, 24, 32, 48, 64, 80, 96, 112, 128, 144, 160 };
  const int nB  = (int)(sizeof Bs / sizeof Bs[0]);
  double   *buf = malloc (L * sizeof *buf);
  double   *y   = calloc ((size_t)nB * R, sizeof *y);
  for (size_t r = 0; r < R; r++)
    {
      stat_src_t src;
      stat_src_create (&src, 0, 0.0, 1000u + (uint32_t)r, 0);
      for (size_t i = 0; i < L; i++)
        buf[i] = stat_src_next (&src);
      stat_src_destroy (&src);
      for (int bi = 0; bi < nB; bi++)
        {
          size_t B    = Bs[bi];
          size_t nb   = L / B;
          double mbar = 0, v = 0;
          for (size_t k = 0; k < nb; k++)
            {
              double m = 0;
              for (size_t j = 0; j < B; j++)
                m += buf[k * B + j];
              mbar += m / (double)B;
              v += (m / (double)B) * (m / (double)B);
            }
          /* Var of block means, about their own mean. */
          mbar /= (double)nb;
          double var = v / (double)nb - mbar * mbar;
          y[(size_t)bi * R + r]
              = (double)B * var * (double)nb / (double)(nb - 1);
        }
    }
  double xs = 0, ys = 0, xy = 0, xx = 0;
  printf ("wander: B * Var(block mean), H0, R=%zu replicates, L=%zu\n", R, L);
  printf ("   B   B*Var (mean)    se (replicate spread)\n");
  for (int bi = 0; bi < nB; bi++)
    {
      double m = 0, q = 0;
      for (size_t r = 0; r < R; r++)
        m += y[(size_t)bi * R + r];
      m /= (double)R;
      for (size_t r = 0; r < R; r++)
        q += (y[(size_t)bi * R + r] - m) * (y[(size_t)bi * R + r] - m);
      double se = sqrt (q / (double)(R - 1) / (double)R);
      double x  = (double)Bs[bi];
      printf ("%4zu  %10.5f    %.5f\n", Bs[bi], m, se);
      xs += x;
      ys += m;
      xy += x * m;
      xx += x * x;
    }
  double n     = (double)nB;
  double slope = (n * xy - xs * ys) / (n * xx - xs * xs);
  double inter = (ys - slope * xs) / n;
  printf (
      "fit B*Var = S_short + sigma_w^2 * B:  S_short %.5f  sigma_w^2 %.6f\n",
      inter, slope);
  printf ("tau = 0.35 / (2 sigma_w^2) = %.1f symbols\n", 0.35 / (2.0 * slope));
  free (buf);
  free (y);
}

int
main (int argc, char **argv)
{
  if (argc >= 4 && strcmp (argv[1], "moments") == 0)
    {
      size_t R = (size_t)strtoull (argv[2], NULL, 10);
      size_t L = (size_t)strtoull (argv[3], NULL, 10);
      replicate_moments ("H0 noise-only", 0, 0.0, 0, R, L);
      replicate_moments ("H1 TOTAL 10dB", 1, 10.0, 0, R, L);
      replicate_moments ("H1 PERRAIL 10dB", 1, 10.0, 1, R, L);
      return 0;
    }
  if (argc >= 4 && strcmp (argv[1], "wander") == 0)
    {
      wander_report ((size_t)strtoull (argv[2], NULL, 10),
                     (size_t)strtoull (argv[3], NULL, 10));
      return 0;
    }
  if (argc >= 5 && strcmp (argv[1], "grid") == 0)
    {
      static const size_t dflt[] = { 1, 2, 4, 8, 16, 33, 64, 100, 133, 160 };
      size_t              Bs[64];
      int                 nB = 0;
      for (int i = 4; i < argc && nB < 64; i++)
        Bs[nB++] = (size_t)strtoull (argv[i], NULL, 10);
      if (nB == 0)
        {
          nB = (int)(sizeof dflt / sizeof dflt[0]);
          memcpy (Bs, dflt, sizeof dflt);
        }
      size_t R    = (size_t)strtoull (argv[2], NULL, 10);
      size_t Tper = (size_t)strtoull (argv[3], NULL, 10);
      grid_report (R, Tper, nB, Bs, 0);
      grid_report (R, Tper, nB, Bs, 1);
      return 0;
    }
  int check = (argc > 1 && strcmp (argv[1], "--check") == 0);

  const double rolloff = 0.35, esno_min_db = 10.0, pfa = 1e-3, pd = 0.9;

  /* Derive (avgs, threshold) exactly as dp_symsync_configure_lock() does, so
   * this harness stays honest about what the *shipped* defaults produce
   * (not a hand-copied constant that could drift from the real formula). */
  dp_symsync_state_t *probe = dp_symsync_create (
      SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
  (void)dp_symsync_configure_lock (probe, rolloff, esno_min_db, pfa, pd);
  size_t avgs = probe->avgs;
  double threshold
      = probe->lock.up_thresh; /* configure_lock sets up == down */
  dp_symsync_destroy (probe);

  long pfa_blocks = check ? 5000 : 500000;
  long pd_blocks  = check ? 500 : 2000;

  printf ("SymbolSync lock detector: rolloff=%.2f esno_min=%.1fdB "
          "pfa_target=%.1e pd_target=%.2f -> avgs=%zu threshold=%.4f\n",
          rolloff, esno_min_db, pfa, pd, avgs, threshold);

  double emp_pfa = measure_pfa (avgs, threshold, pfa_blocks, 12345u);
  printf ("  empirical pfa: %ld/%ld blocks false-declared (%.2e), nominal "
          "target %.1e\n",
          (long)(emp_pfa * (double)pfa_blocks), pfa_blocks, emp_pfa, pfa);

  double emp_pd = measure_pd (avgs, threshold, esno_min_db, pd_blocks);
  printf ("  empirical pd:  %ld/%ld blocks true-declared (%.4f), nominal "
          "target %.2f\n",
          (long)(emp_pd * (double)pd_blocks), pd_blocks, emp_pd, pd);

  int fail = 0;
  if (check)
    {
      /* Loose, non-flaky bounds: confirm the safe-margin direction found
       * during development, not the exact numbers (those are a longer,
       * standalone validation run's job -- see this file's doc comment). */
      if (emp_pfa > pfa)
        fail
            = 1; /* real false-alarm rate must not exceed the nominal target */
      if (emp_pd < 0.95)
        fail = 1; /* real detection rate must comfortably clear the target */
    }
  if (fail)
    {
      fprintf (stderr,
               "SymbolSync lock detector missed its (pfa, pd) target — "
               "FAIL\n");
      return 1;
    }
  if (check)
    printf ("PASS: SymbolSync's lock detector meets its configured (pfa, "
            "pd) target with margin\n");
  return 0;
}

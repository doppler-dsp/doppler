/*
 * Monte-Carlo validation of the two-sample (on-time and mid) lock statistic
 * sized by dp_det_size_onmid() (D9 §12 row 7).
 *
 * Model (the I&D pulse, ideal timing, the async receiver's
 * DP_MPSK_RX_PULSE_IANDD). Each symbol k is two halves, h[2k] and h[2k+1],
 * each circular complex Gaussian with E|h|^2 = 1/2, so a symbol's noise has N0
 * = 1. Then
 *
 *   on_k  = A a_k + h[2k]   + h[2k+1]
 *   mid_k = A (a_k + a_{k+1}) / 2 + h[2k+1] + h[2k+2]
 *   s_k   = 2 (|on_k|^2 - |mid_k|^2) / (|on_k|^2 + |mid_k|^2)
 *
 * with A = sqrt(Es/N0) and a_k random BPSK (H1), a_k = 1 for a constant
 * (gap) run, or A = 0 (H0, noise only). on_k and mid_k share h[2k+1]
 * (correlation 1/2), and term k shares h[2k+2] with term k+1, so the
 * statistic has lag-1 dependence only and S(0) = g0 + 2 g1 exactly.
 *
 * Modes (run on purpose, never from CI):
 *   detection_onmid moments N   the per-symbol mean, g0, g1 and S(0) over N
 *                               terms, with standard errors.
 *   detection_onmid grid T      Pfa (H0) and Pd (H1) of the B-block mean at
 *                               the sizer's threshold, for each B on the grid,
 *                               over T blocks each.
 *   detection_onmid --check     a fast seeded run for CTest.
 */
#include "doppler/detection/detection_core.h"
#include "dp_rng_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SNR_DB 3.37

typedef struct
{
  uint32_t st;
  double   A;
  int      const_data;
  double   a_cur;
  double   h_even_re, h_even_im;
} source_t;

static double
data_sym (source_t *g)
{
  if (g->const_data)
    return 1.0;
  return (double)dp_bit (&g->st); /* already +1 or -1 */
}

static void
half (source_t *g, double *re, double *im)
{
  float _Complex z = dp_cgauss (&g->st);
  double s         = sqrt (0.5);
  *re              = s * (double)crealf (z);
  *im              = s * (double)cimagf (z);
}

static void
source_init (source_t *g, uint32_t seed, double A, int const_data)
{
  memset (g, 0, sizeof *g);
  g->st         = seed ? seed : 1u;
  g->A          = A;
  g->const_data = const_data;
  g->a_cur      = data_sym (g);
  half (g, &g->h_even_re, &g->h_even_im);
}

/* One term s_k of the statistic; advances the source by one symbol. */
static double
next_term (source_t *g)
{
  double h_odd_re, h_odd_im, h_next_re, h_next_im;
  half (g, &h_odd_re, &h_odd_im);
  half (g, &h_next_re, &h_next_im);
  double a_next = data_sym (g);

  double on_re  = g->A * g->a_cur + g->h_even_re + h_odd_re;
  double on_im  = g->h_even_im + h_odd_im;
  double mid_re = g->A * 0.5 * (g->a_cur + a_next) + h_odd_re + h_next_re;
  double mid_im = h_odd_im + h_next_im;
  double po     = on_re * on_re + on_im * on_im;
  double pm     = mid_re * mid_re + mid_im * mid_im;

  g->a_cur     = a_next;
  g->h_even_re = h_next_re;
  g->h_even_im = h_next_im;
  return 2.0 * (po - pm) / (po + pm);
}

typedef struct
{
  double s1, s2, s3, s4, s11;
  size_t n, n1;
  double last;
} moments_t;

static void
moments_run (source_t *g, size_t N, moments_t *m)
{
  memset (m, 0, sizeof *m);
  for (size_t i = 0; i < N; i++)
    {
      double x = next_term (g);
      m->s1 += x;
      m->s2 += x * x;
      m->s3 += x * x * x;
      m->s4 += x * x * x * x;
      if (i > 0)
        m->s11 += m->last * x;
      m->last = x;
    }
  m->n  = N;
  m->n1 = N - 1;
}

static void
report (const char *name, moments_t *m, double se_S0)
{
  double n    = (double)m->n;
  double mean = m->s1 / n;
  double g0   = m->s2 / n - mean * mean;
  double g1   = m->s11 / (double)m->n1 - mean * mean;
  double S0   = g0 + 2.0 * g1;
  double m4   = m->s4 / n;
  /* Standard errors. The mean's is sqrt(S(0)/N): the lag-1 sum is what makes
   * it S(0), not g0. g0's is the i.i.d. approximation sqrt((m4 - g0^2)/N),
   * which ignores the lag-1 dependence and so understates it slightly. S(0)'s
   * is the spread of S(0) over independent chunks divided by sqrt(chunks),
   * which is the only estimate here that includes the lag-1 dependence. */
  double se_mean = sqrt (S0 / n);
  double se_g0   = sqrt ((m4 - g0 * g0) / n);
  printf ("%-16s N=%zu mean % .5f (se %.5f)  g0 %.5f (se~%.5f)  "
          "g1 % .5f  S(0) %.5f (se %.5f)\n",
          name, m->n, mean, se_mean, g0, se_g0, g1, S0, se_S0);
}

/* Moments over `chunks` independent chunks of `per` terms each: pooled
 * moments for the point estimate, and S(0) per chunk for its standard error.
 */
static void
moments_chunked (source_t *g, size_t chunks, size_t per, moments_t *pool,
                 double *se_S0)
{
  double *S = malloc (chunks * sizeof *S);
  memset (pool, 0, sizeof *pool);
  for (size_t c = 0; c < chunks; c++)
    {
      moments_t m;
      moments_run (g, per, &m);
      S[c] = (m.s2 / (double)m.n - (m.s1 / (double)m.n) * (m.s1 / (double)m.n))
             + 2.0
                   * (m.s11 / (double)m.n1
                      - (m.s1 / (double)m.n) * (m.s1 / (double)m.n));
      pool->s1 += m.s1;
      pool->s2 += m.s2;
      pool->s3 += m.s3;
      pool->s4 += m.s4;
      pool->s11 += m.s11;
      pool->n += m.n;
      pool->n1 += m.n1;
    }
  double mu = 0.0, v = 0.0;
  for (size_t c = 0; c < chunks; c++)
    mu += S[c];
  mu /= (double)chunks;
  for (size_t c = 0; c < chunks; c++)
    v += (S[c] - mu) * (S[c] - mu);
  *se_S0 = sqrt (v / (double)(chunks - 1)) / sqrt ((double)chunks);
  free (S);
}

static double
A_of_snr (void)
{
  return sqrt (pow (10.0, SNR_DB / 10.0));
}

static int
run_moments (size_t N, uint32_t seed)
{
  /* 100 chunks of N/100 terms: pooled moments, and S(0)'s chunk spread. */
  const size_t chunks = 100;
  size_t       per    = N / chunks;
  moments_t    m;
  double       se;
  source_t     g;
  source_init (&g, seed, 0.0, 0);
  moments_chunked (&g, chunks, per, &m, &se);
  report ("H0 noise-only", &m, se);
  source_init (&g, seed + 1, A_of_snr (), 1);
  moments_chunked (&g, chunks, per, &m, &se);
  report ("H0 gap", &m, se);
  source_init (&g, seed + 2, A_of_snr (), 0);
  moments_chunked (&g, chunks, per, &m, &se);
  report ("H1 random", &m, se);
  return 0;
}

/* Measured Pfa over the target at block length B, with the threshold the
 * Gaussian sets from S0_thr (the sizer's S(0) in every real use). */
static double
pfa_ratio (size_t B, size_t T, double S0_thr, uint32_t seed)
{
  const double pfa = 1e-3, z_fa = dp_det_q_inv (pfa);
  double       t0 = z_fa * sqrt (S0_thr / (double)B);
  source_t     g;
  source_init (&g, seed, 0.0, 0);
  size_t fa = 0;
  for (size_t t = 0; t < T; t++)
    {
      double s0 = 0.0;
      for (size_t k = 0; k < B; k++)
        s0 += next_term (&g);
      if (s0 / (double)B > t0)
        fa++;
    }
  return ((double)fa / (double)T) / pfa;
}

/* Block-mean validity grid. For each B the threshold is the one the Gaussian
 * sets to hit the target at that B, not the B = 126 value: H0 Pfa at
 * t0(B) = z(1-pfa) sqrt(S0/B), and H1 detection at
 * t1(B) = mu + z(1-pd) sqrt(S0/B) (z(1-pd) < 0), the sizer's H0 variance.
 * The ratio measured/target against B shows where the Gaussian tail fails.
 * Ratios are reported with their binomial 95% intervals. */
static int
run_grid (size_t T, uint32_t seed, int nB, const size_t *Bs)
{
  const double mu = 0.462, S0 = 0.914, pfa = 1e-3, pd = 0.99;
  /* The quantiles come from the shared primitive, not typed literals: the
   * H0 tail is at z_fa = Q^-1(pfa), the H1 tail at z_det = Q^-1(pd) < 0. */
  const double z_fa = dp_det_q_inv (pfa), z_det = dp_det_q_inv (pd);
  printf ("target pfa %g, pd %g; mu %.3f, S(0) %.3f (sizer's H0 variance)\n",
          pfa, pd, mu, S0);
  printf ("   B   t0(B)    Pfa_meas     ratio [95%%]          "
          "t1(B)    Pd_meas   miss ratio [95%%]\n");
  for (int bi = 0; bi < nB; bi++)
    {
      size_t   B   = Bs[bi];
      double   sig = sqrt (S0 / (double)B);
      double   t0 = z_fa * sig, t1 = mu + z_det * sig;
      size_t   fa = 0, det = 0;
      source_t g0s, g1s;
      source_init (&g0s, seed + (uint32_t)bi, 0.0, 0);
      source_init (&g1s, seed + 1000u + (uint32_t)bi, A_of_snr (), 0);
      for (size_t t = 0; t < T; t++)
        {
          double s0 = 0.0, s1 = 0.0;
          for (size_t k = 0; k < B; k++)
            {
              s0 += next_term (&g0s);
              s1 += next_term (&g1s);
            }
          if (s0 / (double)B > t0)
            fa++;
          if (s1 / (double)B > t1)
            det++;
        }
      double pf = (double)fa / (double)T, pdh = (double)det / (double)T;
      double se_f = sqrt (pf * (1 - pf) / (double)T);
      double se_m = sqrt (pdh * (1 - pdh) / (double)T);
      double rf = pf / pfa, rm = (1.0 - pdh) / (1.0 - pd);
      printf ("%4zu  %+.4f  %.3e  %.3f [%.3f,%.3f]   %+.4f  %.4f   "
              "%.3f [%.3f,%.3f]\n",
              B, t0, pf, rf, (pf - 1.96 * se_f) / pfa,
              (pf + 1.96 * se_f) / pfa, t1, pdh, rm,
              ((1.0 - pdh) - 1.96 * se_m) / (1.0 - pd),
              ((1.0 - pdh) + 1.96 * se_m) / (1.0 - pd));
    }
  return 0;
}

/* Figure 1's data: block means of B = `B` terms, H0 (noise only) and H1
 * (random data at the sizer's SNR), counted into 0.01-wide bins over
 * [-0.6, 1.0), with the exceedance counts above the sizer's threshold. The
 * output is counts, not samples, so the committed file stays small. */
static void
run_hist (size_t B, size_t N)
{
  const int      nb = 160;
  const double   lo = -0.6, w = 0.01;
  dp_det_onmid_t z   = dp_det_size_onmid (0.462, 0.914, 1e-3, 0.99, 1e-6);
  unsigned long *h0  = calloc ((size_t)nb, sizeof *h0);
  unsigned long *h1  = calloc ((size_t)nb, sizeof *h1);
  size_t         ex0 = 0, ex1 = 0;
  source_t       g0, g1;
  source_init (&g0, 101u, 0.0, 0);
  source_init (&g1, 202u, A_of_snr (), 0);
  for (size_t n = 0; n < N; n++)
    {
      double m0 = 0, m1 = 0;
      for (size_t k = 0; k < B; k++)
        {
          m0 += next_term (&g0);
          m1 += next_term (&g1);
        }
      m0 /= (double)B;
      m1 /= (double)B;
      int b0 = (int)floor ((m0 - lo) / w);
      int b1 = (int)floor ((m1 - lo) / w);
      if (b0 < 0)
        b0 = 0;
      if (b0 >= nb)
        b0 = nb - 1;
      if (b1 < 0)
        b1 = 0;
      if (b1 >= nb)
        b1 = nb - 1;
      h0[b0]++;
      h1[b1]++;
      if (m0 > z.threshold)
        ex0++;
      if (m1 > z.threshold)
        ex1++;
    }
  printf ("# hist B=%zu N=%zu threshold=%.6f avgs=%zu\n", B, N, z.threshold,
          z.avgs);
  printf ("# exceed_H0 %zu exceed_H1 %zu\n", ex0, ex1);
  printf ("# lo h0 h1\n");
  for (int i = 0; i < nb; i++)
    printf ("%.2f %lu %lu\n", lo + i * w, h0[i], h1[i]);
  free (h0);
  free (h1);
}

/* Figure 3's data: the transition count of iid decision errors. Each block
 * draws B errors at probability pe and counts adjacent flips; the output is
 * the count histogram per pe, which the exact gap tail is compared with. */
static void
run_transition (size_t B, size_t N, const double *pes, int npe)
{
  uint32_t st = 303u;
  printf ("# transition B=%zu N=%zu\n", B, N);
  printf ("# pe k count\n");
  for (int j = 0; j < npe; j++)
    {
      size_t *c = calloc (B, sizeof *c);
      for (size_t n = 0; n < N; n++)
        {
          int    prev = dp_uni (&st) < pes[j];
          size_t f    = 0;
          for (size_t i = 1; i < B; i++)
            {
              int cur = dp_uni (&st) < pes[j];
              f += (cur != prev);
              prev = cur;
            }
          c[f]++;
        }
      for (size_t k = 0; k < B; k++)
        printf ("%.6f %zu %zu\n", pes[j], k, c[k]);
      free (c);
    }
}

int
main (int argc, char **argv)
{
  if (argc >= 2 && strcmp (argv[1], "--check") == 0)
    {
      /* A small fixed-seed run: the pinned moments at a tolerance the
       * standard errors allow at N = 2e6, and a sizer check at the pinned
       * point through the library's own sizer. */
      moments_t m;
      source_t  g;
      source_init (&g, 7u, 0.0, 0);
      moments_run (&g, 2000000, &m);
      double mean = m.s1 / (double)m.n;
      double g0   = m.s2 / (double)m.n - mean * mean;
      double g1   = m.s11 / (double)m.n1 - mean * mean;
      int    ok   = fabs (g0 + 2.0 * g1 - 0.91301) < 0.02;
      source_init (&g, 9u, A_of_snr (), 0);
      moments_run (&g, 2000000, &m);
      mean             = m.s1 / (double)m.n;
      ok               = ok && fabs (mean - 0.46214) < 0.01;
      dp_det_onmid_t z = dp_det_size_onmid (0.462, 0.914, 1e-3, 0.99, 1e-6);
      ok               = ok && z.avgs == 126;
      /* The Pfa tail at B = 33 with the sizer's own S(0). The ratio must sit
       * in [0.7, 1.3] (measured 1.00 +- 0.06 at 2e6 blocks). A threshold built
       * from half the S(0) puts the ratio near 14 and must fail here. */
      double r = pfa_ratio (33, 400000, 0.914, 21u);
      ok       = ok && r > 0.7 && r < 1.3;
      printf ("detection_onmid --check: %s\n", ok ? "OK" : "FAIL");
      return ok ? 0 : 1;
    }
  if (argc >= 4 && strcmp (argv[1], "hist") == 0)
    {
      run_hist ((size_t)strtoull (argv[2], NULL, 10),
                (size_t)strtoull (argv[3], NULL, 10));
      return 0;
    }
  if (argc >= 4 && strcmp (argv[1], "transition") == 0)
    {
      double pes[16];
      int    npe = 0;
      for (int i = 4; i < argc && npe < 16; i++)
        pes[npe++] = strtod (argv[i], NULL);
      run_transition ((size_t)strtoull (argv[2], NULL, 10),
                      (size_t)strtoull (argv[3], NULL, 10), pes, npe);
      return 0;
    }
  if (argc >= 3 && strcmp (argv[1], "moments") == 0)
    return run_moments ((size_t)strtoull (argv[2], NULL, 10), 7u);
  if (argc >= 3 && strcmp (argv[1], "grid") == 0)
    {
      /* B values come from the command line; with none, the default grid. */
      static const size_t dflt[] = { 33, 48, 63, 80, 100, 126, 160 };
      size_t              Bs[64];
      int                 nB = 0;
      for (int i = 3; i < argc && nB < 64; i++)
        Bs[nB++] = (size_t)strtoull (argv[i], NULL, 10);
      if (nB == 0)
        {
          nB = (int)(sizeof dflt / sizeof dflt[0]);
          memcpy (Bs, dflt, sizeof dflt);
        }
      return run_grid ((size_t)strtoull (argv[2], NULL, 10), 11u, nB, Bs);
    }
  fprintf (stderr,
           "usage: detection_onmid moments N | grid T [B ...] | --check\n");
  return 2;
}

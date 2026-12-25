/*
 * Monte-Carlo validation of the two-sample lock statistic for a root-raised
 * cosine (RRC, beta = 0.35) pulse in the MATCHED-FILTER convention, the
 * sizer's own noise model (D9 §11, §12 row 7). The stimulus is the library's
 * pulse, dp_wfm_rrc_h(), the one dp_tx_make() renders.
 *
 * Model. Symbols a_k are random BPSK (H1) or absent (H0). The transmit pulse
 * is p (unit energy, sum p^2 = 1 over its taps). The receiver matched-filters
 * white complex noise of unit variance per sample, so the matched output's
 * noise has variance sum p^2 = 1 at every instant, and its autocorrelation is
 * R(e) = sum_u p[u] p[u+e]. With A = sqrt(Es/N0), the matched output at
 * sample n is
 *
 *   y[n] = A sum_j a_j R(n - j*sps) + sum_d w[n+d] p[d],
 *
 * sampled at on_k = y[q sps] and mid_k = y[q sps + sps/2] with q the symbol.
 * The per-symbol statistic is s_k = 2(|on|^2 - |mid|^2)/(|on|^2 + |mid|^2),
 * the rectangle's statistic, unchanged.
 *
 * Noise and signal are generated per chunk of KCH symbols. Chunks are
 * independent: a block that straddles a chunk boundary sees the two chunks'
 * statistics as if they were adjacent, which drops the correlation across
 * the boundary (a fraction 1/KCH of the terms). That is the only
 * approximation, and it is stated here rather than hidden.
 *
 * Modes (run on purpose, never from CI):
 *   detection_rrc moments N     H1 mean, H0 lag covariances g0..g12, and the
 *                               long-run variance S(0) = sum_k gamma_k, from
 *                               N symbols, with replicate standard errors.
 *   detection_rrc grid T B...   the moments (N = 4e6), then the Pfa and Pd of
 *                               the B-block mean at the thresholds the
 *                               Gaussian sets from the measured S(0), over T
 *                               blocks each, and the sizer's own (B,
 * threshold) for the same moments.
 */
#include "doppler/detection/detection_core.h"
#include "doppler/wfm/wfm_dsp.h"
#include "dp_rng_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SPS 8             /* samples per symbol                 */
#define SPAN 8            /* one-sided pulse span: dp_tx_defaults() */
#define HALF (SPAN * SPS) /* pulse half-length, samples         */
#define MG (2 * SPAN)     /* symbol margin each side of a chunk */
#define KCH 4096          /* symbols per independent chunk      */
#define BETA 0.35         /* RRC roll-off                       */
#define ESN0_DB 10.0      /* Es/N0 at the matched output        */
#define LAGS 12           /* covariance lags summed for S(0)    */

typedef struct
{
  uint32_t st_d; /* data bits */
  uint32_t st_n; /* noise     */
  double   A;    /* sqrt(Es/N0); 0 for H0 (noise only) */
} rsrc_t;

static double p_tap[2 * HALF + 1]; /* p[d], d = -HALF..HALF          */
static double R_tab[4 * HALF + 1]; /* R(e), e = -2 HALF..2 HALF      */

/* The unit-energy matched pulse and its autocorrelation. The taps come from
 * the library's RRC, so the stimulus is the generator's own shape. */
static void
pulse_init (void)
{
  double energy = 0.0;
  for (int d = -HALF; d <= HALF; d++)
    {
      p_tap[d + HALF] = dp_wfm_rrc_h ((double)d / SPS, BETA);
      energy += p_tap[d + HALF] * p_tap[d + HALF];
    }
  double s = 1.0 / sqrt (energy);
  for (int i = 0; i <= 2 * HALF; i++)
    p_tap[i] *= s;
  for (int e = -2 * HALF; e <= 2 * HALF; e++)
    {
      double r = 0.0;
      for (int d = -HALF; d <= HALF; d++)
        {
          int u = d + e; /* p[u] p[u+e] with u = d */
          if (u >= -HALF && u <= HALF)
            r += p_tap[d + HALF] * p_tap[u + HALF];
        }
      R_tab[e + 2 * HALF] = r;
    }
}

/* One chunk of KCH per-symbol statistics, s[0..KCH). */
static void
chunk_stats (rsrc_t *g, double *s)
{
  enum
  {
    M = KCH + 2 * MG
  };
  const size_t  NW = (size_t)M * SPS + 2 * HALF + SPS;
  static double wr[(KCH + 2 * MG) * SPS + 2 * HALF + SPS];
  static double wi[(KCH + 2 * MG) * SPS + 2 * HALF + SPS];
  static double a[KCH + 2 * MG];

  for (size_t u = 0; u < NW; u++)
    {
      float _Complex z = dp_cgauss (&g->st_n);
      wr[u]            = (double)crealf (z);
      wi[u]            = (double)cimagf (z);
    }
  for (int j = 0; j < M; j++)
    a[j] = g->A == 0.0 ? 0.0 : (double)dp_bit (&g->st_d);

  for (int i = 0; i < KCH; i++)
    {
      int    q    = i + MG;
      double on_r = 0, on_i = 0, mid_r = 0, mid_i = 0;
      for (int pos = 0; pos < 2; pos++)
        {
          long   n  = (long)q * SPS + (pos ? SPS / 2 : 0);
          double sr = 0.0, nr = 0.0, ni = 0.0;
          for (int j = q - MG; j <= q + MG; j++)
            {
              long e = n - (long)j * SPS;
              if (e >= -2 * HALF && e <= 2 * HALF)
                sr += a[j] * R_tab[e + 2 * HALF];
            }
          sr *= g->A;
          for (int d = -HALF; d <= HALF; d++)
            {
              nr += wr[n + d] * p_tap[d + HALF];
              ni += wi[n + d] * p_tap[d + HALF];
            }
          if (pos)
            {
              mid_r = sr + nr;
              mid_i = ni;
            }
          else
            {
              on_r = sr + nr;
              on_i = ni;
            }
        }
      double pon = on_r * on_r + on_i * on_i;
      double pmd = mid_r * mid_r + mid_i * mid_i;
      s[i]       = 2.0 * (pon - pmd) / (pon + pmd);
    }
}

typedef struct
{
  double mean;    /* H1 mean */
  double S0;      /* H0 long-run variance, sum_k gamma_k */
  double S0_se;   /* replicate standard error of S0      */
  double h0mean;  /* H0 mean, which the Gaussian tails assume zero */
  double Bvar[2]; /* B * Var(block mean) at B = 16, 64, H0 */
  double mean_se; /* replicate standard error of mean    */
  double g[LAGS + 1];
} moments_t;

/* Replicate-based moments from nrep chunks per stream. The H1 mean is over
 * all terms; S(0) is KCH times the variance of the chunk means (the
 * low-frequency estimate), with its spread over the chunks as the error. The
 * lag covariances are the within-chunk sample autocovariances of the H0
 * stream, and S(0) is also reported as their sum, as a cross-check. */
static moments_t
measure (size_t N, uint32_t seed)
{
  size_t nrep = N / KCH;
  if (nrep < 2)
    nrep = 2;
  rsrc_t g1
      = { seed, seed * 2654435761u + 1u, sqrt (pow (10.0, ESN0_DB / 10.0)) };
  rsrc_t  g0          = { seed + 77u, seed * 40503u + 9u, 0.0 };
  double *s           = malloc (sizeof (double) * KCH);
  double *mr1         = malloc (sizeof (double) * nrep);
  double *mr0         = malloc (sizeof (double) * nrep);
  double  g[LAGS + 1] = { 0 };
  double  bs1[2] = { 0 }, bs2[2] = { 0 }, bcnt[2] = { 0 };
  double *gs0 = malloc (sizeof (double) * nrep);
  if (!s || !mr1 || !mr0 || !gs0)
    abort ();
  for (size_t r = 0; r < nrep; r++)
    {
      chunk_stats (&g1, s);
      double m = 0.0;
      for (int i = 0; i < KCH; i++)
        m += s[i];
      mr1[r] = m / KCH;
    }
  for (size_t r = 0; r < nrep; r++)
    {
      chunk_stats (&g0, s);
      double m = 0.0;
      for (int i = 0; i < KCH; i++)
        m += s[i];
      mr0[r] = m / KCH;
      /* This chunk's full long-run sum, gamma0 + 2 sum_{k>=1} gamma_k, from
       * its own within-chunk autocovariances: one replicate of S(0). */
      double gsum = 0.0;
      for (int k = 0; k <= LAGS; k++)
        {
          double acc = 0.0;
          for (int i = 0; i + k < KCH; i++)
            acc += (s[i] - mr0[r]) * (s[i + k] - mr0[r]);
          double c = acc / (double)(KCH - k);
          g[k] += c;
          gsum += (k == 0 ? 1.0 : 2.0) * c;
        }
      gs0[r] = gsum;
      /* Independent S(0) check: B * Var(block mean) over non-overlapping
       * blocks, for B = 16 and 64, pooled over every chunk. */
      for (int bi = 0; bi < 2; bi++)
        {
          int b = bi ? 64 : 16;
          for (int j = 0; j + b <= KCH; j += b)
            {
              double bm = 0.0;
              for (int i = 0; i < b; i++)
                bm += s[j + i];
              bm /= b;
              bs1[bi] += bm;
              bs2[bi] += bm * bm;
              bcnt[bi] += 1.0;
            }
        }
    }
  moments_t out = { 0 };
  double    mu  = 0.0;
  for (size_t r = 0; r < nrep; r++)
    {
      mu += mr1[r];
    }
  mu /= (double)nrep;
  double var_m1 = 0.0;
  for (size_t r = 0; r < nrep; r++)
    {
      var_m1 += (mr1[r] - mu) * (mr1[r] - mu);
    }
  var_m1 /= (double)(nrep - 1);
  out.mean    = mu;
  out.mean_se = sqrt (var_m1 / (double)nrep);
  double gbar = 0.0, gvar = 0.0;
  for (size_t r = 0; r < nrep; r++)
    gbar += gs0[r];
  gbar /= (double)nrep;
  for (size_t r = 0; r < nrep; r++)
    gvar += (gs0[r] - gbar) * (gs0[r] - gbar);
  gvar /= (double)(nrep - 1);
  out.S0     = gbar;
  out.h0mean = 0.0;
  for (size_t r = 0; r < nrep; r++)
    out.h0mean += mr0[r];
  out.h0mean /= (double)nrep;
  for (int bi = 0; bi < 2; bi++)
    {
      double m1 = bs1[bi] / bcnt[bi], var = bs2[bi] / bcnt[bi] - m1 * m1;
      out.Bvar[bi] = (bi ? 64.0 : 16.0) * var;
    }
  out.S0_se = sqrt (gvar / (double)nrep);
  for (int k = 0; k <= LAGS; k++)
    out.g[k] = g[k] / (double)nrep;
  free (s);
  free (mr1);
  free (mr0);
  free (gs0);
  return out;
}

static void
print_moments (const moments_t *m)
{
  double gsum = m->g[0];
  for (int k = 1; k <= LAGS; k++)
    gsum += 2.0 * m->g[k];
  printf ("# H1 mean %.5f (se %.5f)\n", m->mean, m->mean_se);
  printf ("# H0 mean %+.5f\n", m->h0mean);
  printf ("# H0 B*Var(block mean): B=16 %.5f, B=64 %.5f\n", m->Bvar[0],
          m->Bvar[1]);
  printf ("# H0 S(0) replicate %.5f (se %.5f); sum_k gamma_k %.5f\n", m->S0,
          m->S0_se, gsum);
  for (int k = 0; k <= 4; k++)
    printf ("# H0 gamma_%d %+.5f\n", k, m->g[k]);
}

static int
run_grid (size_t T, int nB, const size_t *Bs, const moments_t *m)
{
  const double   pfa = 1e-3, pd = 0.9;
  const double   z_fa = dp_det_q_inv (pfa), z_det = dp_det_q_inv (pd);
  dp_det_onmid_t z = dp_det_size_onmid (m->mean, m->S0, pfa, pd, 1e-6);
  printf ("# sizer (mean %.5f, S(0) %.5f, pfa %g, pd %g): B %zu, "
          "threshold %.5f, n_up %u, n_down %u\n",
          m->mean, m->S0, pfa, pd, z.avgs, z.threshold, z.n_up, z.n_down);
  printf ("target pfa %g, pd %g; mu %.5f, S(0) %.5f (matched-filter RRC "
          "beta %.2f, Es/N0 %.0f dB)\n",
          pfa, pd, m->mean, m->S0, BETA, ESN0_DB);
  printf ("   B   t0(B)    Pfa_meas     ratio [95%%]          "
          "t1(B)    Pd_meas   miss ratio [95%%]\n");
  for (int bi = 0; bi < nB; bi++)
    {
      size_t  B   = Bs[bi];
      double  sig = sqrt (m->S0 / (double)B);
      double  t0 = z_fa * sig, t1 = m->mean + z_det * sig;
      size_t  fa = 0, det = 0;
      rsrc_t  g0 = { 1000u + (uint32_t)bi, 4000u + (uint32_t)bi * 7u, 0.0 };
      rsrc_t  g1 = { 2000u + (uint32_t)bi, 6000u + (uint32_t)bi * 11u,
                     sqrt (pow (10.0, ESN0_DB / 10.0)) };
      double *s0 = malloc (sizeof (double) * KCH);
      double *s1 = malloc (sizeof (double) * KCH);
      if (!s0 || !s1)
        abort ();
      size_t need = T * B; /* terms per stream */
      size_t done = 0, nblk = 0;
      double acc0 = 0.0, acc1 = 0.0;
      size_t cnt = 0;
      while (done < need)
        {
          chunk_stats (&g0, s0);
          chunk_stats (&g1, s1);
          for (int i = 0; i < KCH && done < need; i++, done++)
            {
              acc0 += s0[i];
              acc1 += s1[i];
              if (++cnt == B)
                {
                  if (acc0 / (double)B > t0)
                    fa++;
                  if (acc1 / (double)B > t1)
                    det++;
                  nblk++;
                  acc0 = acc1 = 0.0;
                  cnt         = 0;
                }
            }
        }
      free (s0);
      free (s1);
      double pf = (double)fa / (double)nblk, pdh = (double)det / (double)nblk;
      double se_f = sqrt (pf * (1 - pf) / (double)nblk);
      double se_m = sqrt (pdh * (1 - pdh) / (double)nblk);
      double rf = pf / pfa, rm = (1.0 - pdh) / (1.0 - pd);
      printf ("%4zu  %+.4f  %.3e  %.3f [%.3f,%.3f]   %+.4f  %.4f   "
              "%.3f [%.3f,%.3f]\n",
              B, t0, pf, rf, (pf - 1.96 * se_f) / pfa,
              (pf + 1.96 * se_f) / pfa, t1, pdh, rm,
              ((1.0 - pdh) - 1.96 * se_m) / (1.0 - pd),
              ((1.0 - pdh) + 1.96 * se_m) / (1.0 - pd));
      fflush (stdout);
    }
  return 0;
}

/* Variance and shape of the H0 block mean, from one contiguous H0 stream of
 * N terms: B * Var(block mean) for every B = 1..160 against the finite-block
 * prediction sum_{|k|<B} (1 - |k|/B) gamma_k, and the skewness of the block
 * mean at B = 33 and 160. The gamma table is pooled over the whole stream. */
static void
varcheck (size_t N)
{
  double *x = malloc (sizeof (double) * N);
  if (!x)
    abort ();
  rsrc_t  g0 = { 99u, 123457u, 0.0 };
  double *s  = malloc (sizeof (double) * KCH);
  if (!s)
    abort ();
  for (size_t done = 0; done < N; done += KCH)
    {
      chunk_stats (&g0, s);
      for (int i = 0; i < KCH && done + (size_t)i < N; i++)
        x[done + (size_t)i] = s[i];
    }
  double m = 0.0;
  for (size_t i = 0; i < N; i++)
    m += x[i];
  m /= (double)N;
  double gam[LAGS + 1];
  for (int k = 0; k <= LAGS; k++)
    {
      double acc = 0.0;
      for (size_t i = 0; i + (size_t)k < N; i++)
        acc += (x[i] - m) * (x[i + (size_t)k] - m);
      gam[k] = acc / (double)(N - (size_t)k);
    }
  printf ("# H0 stream N=%zu, mean %+.5f\n", N, m);
  printf ("# gamma_k, k = 0..%d:", LAGS);
  for (int k = 0; k <= LAGS; k++)
    printf (" %+.5f", gam[k]);
  printf ("\n");
  printf ("#   B   B*Var(meas)   se      predicted   meas-pred   skew\n");
  for (size_t B = 1; B <= 160; B++)
    {
      size_t nb = N / B;
      double s1 = 0.0, s2 = 0.0, s3 = 0.0, s4 = 0.0;
      for (size_t b = 0; b < nb; b++)
        {
          double bmean = 0.0;
          for (size_t i = 0; i < B; i++)
            bmean += x[b * B + i];
          bmean /= (double)B;
          s1 += bmean;
          s2 += bmean * bmean;
          s3 += bmean * bmean * bmean;
          s4 += bmean * bmean * bmean * bmean;
        }
      double mu   = s1 / (double)nb;
      double var  = s2 / (double)nb - mu * mu;
      double Bvar = (double)B * var;
      double pred = gam[0];
      for (size_t k = 1; k <= LAGS && k < B; k++)
        pred += 2.0 * (1.0 - (double)k / (double)B) * gam[k];
      double    se = Bvar * sqrt (2.0 / (double)nb);
      double    sk = 0.0, kx = 0.0, kse = 0.0;
      const int kurt_here
          = B == 8 || B == 16 || B == 33 || B == 64 || B == 100 || B == 160;
      if (kurt_here)
        {
          /* Central third and fourth moments from the raw power sums. */
          double m3 = s3 / (double)nb - 3.0 * mu * s2 / (double)nb
                      + 2.0 * mu * mu * mu;
          double m4 = s4 / (double)nb - 4.0 * mu * s3 / (double)nb
                      + 6.0 * mu * mu * s2 / (double)nb
                      - 3.0 * mu * mu * mu * mu;
          sk        = m3 / pow (var, 1.5);
          kx        = m4 / (var * var) - 3.0;
          /* Standard error of the sample excess kurtosis, the usual
           * sqrt(24 / n) for n blocks, so a noisy B can be read as one. */
          kse = sqrt (24.0 / (double)nb);
        }
      if (B <= 8 || B == 16 || B == 33 || B % 16 == 0 || B == 160)
        printf ("%5zu  %10.5f  %.5f  %10.5f  %+9.5f\n", B, Bvar, se, pred,
                Bvar - pred);
      if (kurt_here)
        printf ("#  block mean at B = %zu: skewness %+.4f, excess kurtosis "
                "%+.4f (se %.4f)\n",
                B, sk, kx, kse);
    }
  free (x);
  free (s);
}

int
main (int argc, char **argv)
{
  pulse_init ();
  if (argc >= 3 && strcmp (argv[1], "moments") == 0)
    {
      moments_t m = measure ((size_t)strtoull (argv[2], NULL, 10), 7u);
      print_moments (&m);
      return 0;
    }
  if (argc >= 3 && strcmp (argv[1], "grid") == 0)
    {
      size_t Bs[64];
      int    nB = 0;
      for (int i = 3; i < argc && nB < 64; i++)
        Bs[nB++] = (size_t)strtoull (argv[i], NULL, 10);
      moments_t m = measure (4000000u, 7u);
      print_moments (&m);
      return run_grid ((size_t)strtoull (argv[2], NULL, 10), nB, Bs, &m);
    }
  if (argc >= 3 && strcmp (argv[1], "varcheck") == 0)
    {
      varcheck ((size_t)strtoull (argv[2], NULL, 10));
      return 0;
    }
  fprintf (stderr,
           "usage: detection_rrc moments N | grid T B... | varcheck N\n");
  return 2;
}

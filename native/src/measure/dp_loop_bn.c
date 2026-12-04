/*
 * dp_loop_bn.c — the delivered noise bandwidth of a tracking loop, from a
 * drive and S independent readings (docs/design/loop-enbw.md; the header,
 * measure_core.h, has the contract and the formula).
 *
 * Per record s the complex ratio H_s,k = Y_s,k / X_k is averaged over the
 * record's M segments; across the S records
 *
 *     |H_k|^2 = | mean_s H_s,k |^2  -  var_s (H_s,k) / S
 *
 * is unbiased because the records are independent. Bn T is the trapezoid on
 * bins 0 .. L/2 (bin 0 = 1 known, bin L/2 at half weight). The interval is a
 * leave-one-record-out jackknife of that estimator, t on S - 1 degrees of
 * freedom, centred on the estimate itself.
 *
 * dp_loop_bn_twin() (the end of this file) is the other route: the loop run
 * twice on the same data, with and without noise, Bn T = var(d) / (2 S_d(0))
 * from the difference's variance and its density at f = 0 by batch means.
 */
#include "doppler/clib_common.h"
#include "doppler/fft/fft_core.h"
#include "doppler/measure/measure_core.h"

#include <complex.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Student t, two-sided 95%, for 1 .. 30 degrees of freedom (the standard
   table); beyond 30 the normal 1.96 with the 1/dof correction. */
static double
t95 (size_t dof)
{
  static const double t[30]
      = { 12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306,
          2.262,  2.228, 2.201, 2.179, 2.160, 2.145, 2.131, 2.120,
          2.110,  2.101, 2.093, 2.086, 2.080, 2.074, 2.069, 2.064,
          2.060,  2.056, 2.052, 2.048, 2.045, 2.042 };
  if (dof == 0)
    return NAN;
  if (dof <= 30)
    return t[dof - 1];
  return 1.960 + 2.4 / (double)dof;
}

/* The trapezoid on bins 0 .. L/2 of p[0 .. L/2] (p[0] taken as 1). When
   share is non-NULL it adds each decade's part (decade d holds bins
   10^d .. 10^(d+1) - 1). */
static double
trapezoid (const double *p, size_t half, double *share, size_t L)
{
  double sum = 0.5; /* bin 0: |H(0)|^2 = 1, half weight */
  for (size_t k = 1; k <= half; k++)
    {
      const double w = (k == half) ? 0.5 : 1.0;
      sum += w * p[k];
      if (share)
        {
          size_t d = 0;
          for (size_t v = k; v >= 10; v /= 10)
            d++;
          if (d >= DP_LOOP_BN_DECADES)
            d = DP_LOOP_BN_DECADES - 1;
          share[d] += w * p[k] / (double)L;
        }
    }
  return sum / (double)L;
}

/* The unbiased |H_k|^2 across the records in `use` (a 0/1 mask, `count` of
   them), into p[1 .. half]; the negative bins are counted, never clipped.
   hbar, when non-NULL, gets the mean H_k. */
static size_t
unbiased (const double complex *hs, size_t records, size_t half,
          const unsigned char *use, size_t count, double *p,
          double complex *hbar)
{
  const size_t w   = half + 1;
  size_t       neg = 0;
  for (size_t k = 1; k <= half; k++)
    {
      double complex m = 0.0;
      for (size_t s = 0; s < records; s++)
        if (use[s])
          m += hs[s * w + k];
      m /= (double)count;
      double v = 0.0;
      for (size_t s = 0; s < records; s++)
        if (use[s])
          {
            const double complex d = hs[s * w + k] - m;
            v += creal (d) * creal (d) + cimag (d) * cimag (d);
          }
      v /= (double)(count - 1); /* the sample variance of H_s,k */
      p[k] = creal (m) * creal (m) + cimag (m) * cimag (m) - v / (double)count;
      if (p[k] < 0.0)
        neg++;
      if (hbar)
        hbar[k] = m;
    }
  return neg;
}

dp_loop_bn_t
dp_loop_bn (const double *x, const double *y, size_t records, size_t n,
            size_t L, size_t transient)
{
  dp_loop_bn_t r;
  memset (&r, 0, sizeof r);
  r.bn = r.lo = r.hi = r.se = r.r1 = NAN;
  r.status                         = DP_LOOP_BN_ARGS;
  if (!x || !y || L < 8 || (L & 1u) || n < transient + L)
    {
      if (x && y && L >= 8 && !(L & 1u))
        r.status = DP_LOOP_BN_SHORT;
      return r;
    }
  if (records < 3)
    {
      r.status = DP_LOOP_BN_FEW;
      return r;
    }
  const size_t half = L / 2, w = half + 1;
  const size_t M = (n - transient) / L;
  r.records      = records;
  r.segments     = M;
  r.dof          = (double)(records - 1);

  /* trusted internal allocations: the abort-on-OOM helpers */
  dp_fft_state_t *f    = dp_xnn (dp_fft_create (L, -1, 1));
  double complex *buf  = dp_xcalloc (L, sizeof *buf);
  double complex *out  = dp_xcalloc (L, sizeof *out);
  double complex *X    = dp_xcalloc (w, sizeof *X);
  double complex *hs   = dp_xcallocn (records, w, sizeof *hs);
  double         *bseg = dp_xcalloc (M, sizeof *bseg);
  double         *p    = dp_xcalloc (w, sizeof *p);
  unsigned char  *use  = dp_xcalloc (records, 1);

  /* the drive's spectrum, one period */
  for (size_t i = 0; i < L; i++)
    buf[i] = x[transient + i];
  if (dp_fft_execute_cf64 (f, buf, L, out, L) != L)
    {
      r.status = DP_LOOP_BN_ARGS;
      goto done;
    }
  double xmax = 0.0;
  for (size_t k = 1; k <= half; k++)
    {
      X[k] = out[k];
      if (cabs (X[k]) > xmax)
        xmax = cabs (X[k]);
    }
  for (size_t k = 1; k <= half; k++)
    if (!(cabs (X[k]) > 1e-9 * xmax))
      { /* every bin must be excited */
        r.status = DP_LOOP_BN_ARGS;
        goto done;
      }

  /* per record: H_s,k averaged over its segments; the segment Bn series for
     the lag-1 diagnostic */
  double r1sum = 0.0;
  size_t r1n   = 0;
  for (size_t s = 0; s < records; s++)
    {
      double complex *h = hs + s * w;
      for (size_t k = 0; k <= half; k++)
        h[k] = 0.0;
      for (size_t m = 0; m < M; m++)
        {
          const double *seg = y + s * n + transient + m * L;
          for (size_t i = 0; i < L; i++)
            buf[i] = seg[i];
          (void)dp_fft_execute_cf64 (f, buf, L, out, L);
          double b = 0.5;
          for (size_t k = 1; k <= half; k++)
            {
              const double complex q = out[k] / X[k];
              h[k] += q;
              b += ((k == half) ? 0.5 : 1.0)
                   * (creal (q) * creal (q) + cimag (q) * cimag (q));
            }
          bseg[m] = b / (double)L;
        }
      for (size_t k = 1; k <= half; k++)
        h[k] /= (double)M;
      if (M >= 3)
        {
          double mean = 0.0, num = 0.0, den = 0.0;
          for (size_t m = 0; m < M; m++)
            mean += bseg[m];
          mean /= (double)M;
          for (size_t m = 0; m < M; m++)
            {
              den += (bseg[m] - mean) * (bseg[m] - mean);
              if (m + 1 < M)
                num += (bseg[m] - mean) * (bseg[m + 1] - mean);
            }
          if (den > 0.0)
            {
              r1sum += num / den;
              r1n++;
            }
        }
    }
  if (r1n)
    r.r1 = r1sum / (double)r1n;

  /* the estimate on all S records */
  for (size_t s = 0; s < records; s++)
    use[s] = 1;
  double complex *hb = dp_xcalloc (w, sizeof *hb);
  p[0]               = 1.0;
  r.neg_bins         = unbiased (hs, records, half, use, records, p, hb);
  r.bn               = trapezoid (p, half, r.decade_share, L);
  for (size_t d = 0; d < DP_LOOP_BN_DECADES; d++)
    r.decade_share[d] /= r.bn;
  for (size_t k = 1; k <= 3 && k <= half; k++)
    {
      r.h_low[k - 1]     = cabs (hb[k]);
      r.phase_low[k - 1] = carg (hb[k]);
    }
  free (hb);

  /* leave-one-record-out jackknife */
  double  jmean = 0.0;
  double *jv    = dp_xcalloc (records, sizeof *jv);
  for (size_t s = 0; s < records; s++)
    {
      use[s] = 0;
      (void)unbiased (hs, records, half, use, records - 1, p, NULL);
      jv[s]  = trapezoid (p, half, NULL, L);
      use[s] = 1;
      jmean += jv[s];
    }
  jmean /= (double)records;
  double ss = 0.0;
  for (size_t s = 0; s < records; s++)
    ss += (jv[s] - jmean) * (jv[s] - jmean);
  free (jv);
  r.se     = sqrt ((double)(records - 1) / (double)records * ss);
  r.lo     = r.bn - t95 (records - 1) * r.se;
  r.hi     = r.bn + t95 (records - 1) * r.se;
  r.status = DP_LOOP_BN_OK;

done:
  if (f)
    dp_fft_destroy (f);
  free (buf);
  free (out);
  free (X);
  free (hs);
  free (bseg);
  free (p);
  free (use);
  return r;
}

/* The Schroeder phases of the multisine: phi_k = -2 pi sum_{j<k} (k - j) p_j
   with p_j = A_j^2 / sum A^2, by the running sums; the Nyquist bin's phase is
   forced to 0 (a real cosine there is only cos(pi n)). phi[0] is 0. */
int
dp_loop_multisine_phases (double *phi, size_t L, const double *amp,
                          const double *power)
{
  if (!phi || !amp || L < 8 || (L & 1u))
    return DP_LOOP_BN_ARGS;
  const size_t half = L / 2;
  double       tot  = 0.0;
  for (size_t k = 1; k <= half; k++)
    tot += power ? power[k - 1] : amp[k - 1] * amp[k - 1];
  if (!(tot > 0.0))
    return DP_LOOP_BN_ARGS;
  const double two_pi = 2.0 * acos (-1.0);
  double       sum_p = 0.0, sum_jp = 0.0;
  phi[0] = 0.0;
  for (size_t k = 1; k <= half; k++)
    {
      phi[k]          = -two_pi * ((double)k * sum_p - sum_jp);
      const double pk = (power ? power[k - 1] : amp[k - 1] * amp[k - 1]) / tot;
      sum_p += pk;
      sum_jp += (double)k * pk;
    }
  phi[half] = 0.0;
  return DP_LOOP_BN_OK;
}

/* One period of the Schroeder-phased multisine, tiled to n samples. The
   amplitude of bin k is amp[k - 1] for k = 1 .. L/2 (phases above). */
void
dp_loop_multisine (double *x, size_t n, size_t L, const double *amp)
{
  if (!x || !amp || L < 8 || (L & 1u))
    return;
  const size_t half = L / 2;
  double      *phi  = dp_xcalloc (half + 1, sizeof *phi);
  if (dp_loop_multisine_phases (phi, L, amp, NULL) != DP_LOOP_BN_OK)
    {
      free (phi);
      return;
    }
  double      *per    = dp_xcalloc (L, sizeof *per);
  const double two_pi = 2.0 * acos (-1.0);
  for (size_t i = 0; i < L; i++)
    {
      double v = 0.0;
      for (size_t k = 1; k <= half; k++)
        v += amp[k - 1]
             * cos (two_pi * (double)((k * i) % L) / (double)L + phi[k]);
      per[i] = v;
    }
  for (size_t i = 0; i < n; i++)
    x[i] = per[i % L];
  free (phi);
  free (per);
}

/* ---- dp_loop_bn_twin: Bn T from a noisy loop and its noiseless twin ------
 */

/* b times the sample variance of the batch means of x[0 .. n): the long-run
   variance (the two-sided density at f = 0, per symbol) by batch means; the
   batch-means average removed (divisor batches - 1). NAN under 2 batches. */
static double
twin_batch_var (const double *x, size_t n, size_t b, double *bm)
{
  const size_t nb = b ? n / b : 0;
  if (nb < 2)
    return NAN;
  double mean = 0.0;
  for (size_t k = 0; k < nb; k++)
    {
      double s = 0.0;
      for (size_t i = 0; i < b; i++)
        s += x[k * b + i];
      bm[k] = s / (double)b;
      mean += bm[k] / (double)nb;
    }
  double q = 0.0;
  for (size_t k = 0; k < nb; k++)
    q += (bm[k] - mean) * (bm[k] - mean);
  return (double)b * q / (double)(nb - 1u);
}

/* mean and 95% half-width of v[0 .. r) across records */
static void
twin_mean_hw (const double *v, size_t r, double *m, double *hw)
{
  double s = 0.0, q = 0.0;
  for (size_t i = 0; i < r; i++)
    s += v[i];
  *m = s / (double)r;
  for (size_t i = 0; i < r; i++)
    q += (v[i] - *m) * (v[i] - *m);
  *hw = t95 (r - 1u) * sqrt (q / (double)(r - 1u) / (double)r);
}

dp_loop_bn_twin_t
dp_loop_bn_twin (const double *d, size_t records, size_t n, size_t batch,
                 const double *w, size_t w_records, size_t w_n, size_t w_batch)
{
  dp_loop_bn_twin_t t;
  memset (&t, 0, sizeof t);
  t.bn = t.lo = t.hi = t.se = t.var_d = t.s_d = t.s_d_half = NAN;
  t.s_w = t.s_w_half = t.k_pair = t.k_pair_lo = t.k_pair_hi = NAN;
  t.plateau_w                                               = 1;
  t.status                                                  = DP_LOOP_BN_ARGS;
  if (!d || n < 4)
    return t;
  if (!batch)
    batch = n / 10u;
  if (batch < 2 || n / batch < 2 || (w && (w_records < 3 || w_n < 4)))
    {
      t.status = DP_LOOP_BN_SHORT;
      return t;
    }
  if (records < 3)
    {
      t.status = DP_LOOP_BN_FEW;
      return t;
    }
  t.batch   = batch;
  t.records = records;
  t.batches = records * (n / batch);

  double *bm  = dp_xcalloc (n / 2u + 2u, sizeof *bm);
  double *vd  = dp_xcalloc (records, sizeof *vd);
  double *sd  = dp_xcalloc (records, sizeof *sd);
  double *shf = dp_xcalloc (records, sizeof *shf);
  for (size_t r = 0; r < records; r++)
    {
      const double *x = d + r * n;
      double        m = 0.0, v = 0.0;
      for (size_t i = 0; i < n; i++)
        m += x[i] / (double)n;
      for (size_t i = 0; i < n; i++)
        v += (x[i] - m) * (x[i] - m);
      vd[r]  = v / (double)(n - 1u);
      sd[r]  = twin_batch_var (x, n, batch, bm);
      shf[r] = twin_batch_var (x, n, batch / 2u, bm);
    }
  double sv = 0.0, ss = 0.0, sh = 0.0;
  for (size_t r = 0; r < records; r++)
    {
      sv += vd[r];
      ss += sd[r];
      sh += shf[r];
    }
  t.var_d    = sv / (double)records;
  t.s_d      = ss / (double)records;
  t.s_d_half = sh / (double)records;
  t.bn       = 0.5 * t.var_d / t.s_d;
  t.plateau  = fabs (t.s_d - t.s_d_half) <= 0.02 * t.s_d_half;
  /* leave-one-record-out jackknife of 0.5 mean(var) / mean(S) */
  double jm = 0.0, *jv = dp_xcalloc (records, sizeof *jv);
  for (size_t r = 0; r < records; r++)
    {
      jv[r] = 0.5 * (sv - vd[r]) / (ss - sd[r]);
      jm += jv[r] / (double)records;
    }
  double q = 0.0;
  for (size_t r = 0; r < records; r++)
    q += (jv[r] - jm) * (jv[r] - jm);
  t.se = sqrt ((double)(records - 1u) / (double)records * q);
  t.lo = t.bn - t95 (records - 1u) * t.se;
  t.hi = t.bn + t95 (records - 1u) * t.se;
  free (jv);

  if (w)
    {
      if (!w_batch)
        w_batch = w_n / 200u;
      if (w_batch < 4 || w_n / (w_batch / 2u) < 2)
        {
          t.status = DP_LOOP_BN_SHORT;
          goto done;
        }
      t.w_batch  = w_batch;
      double *bw = dp_xcalloc (w_n / 2u + 2u, sizeof *bw);
      double *pw = dp_xcalloc (w_records, sizeof *pw);
      double  hwd, hww, hwh, sdm;
      twin_mean_hw (sd, records, &sdm, &hwd); /* S_d across its records */
      for (size_t r = 0; r < w_records; r++)
        pw[r] = twin_batch_var (w + r * w_n, w_n, w_batch, bw);
      twin_mean_hw (pw, w_records, &t.s_w, &hww);
      for (size_t r = 0; r < w_records; r++)
        pw[r] = twin_batch_var (w + r * w_n, w_n, w_batch / 2u, bw);
      twin_mean_hw (pw, w_records, &t.s_w_half, &hwh);
      t.plateau_w      = fabs (t.s_w - t.s_w_half) <= 0.02 * t.s_w_half;
      t.k_pair         = sqrt (t.s_w / t.s_d);
      const double rel = sqrt ((hww / t.s_w) * (hww / t.s_w)
                               + (hwd / t.s_d) * (hwd / t.s_d));
      t.k_pair_lo      = t.k_pair * (1.0 - 0.5 * rel);
      t.k_pair_hi      = t.k_pair * (1.0 + 0.5 * rel);
      free (bw);
      free (pw);
    }
  t.status = DP_LOOP_BN_OK;
done:
  free (bm);
  free (vd);
  free (sd);
  free (shf);
  return t;
}

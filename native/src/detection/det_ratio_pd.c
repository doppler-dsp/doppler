#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"
#include <math.h>
#include <stdint.h>

/* The detection probability of a block of n at the threshold for (n,
   pfa): P(R > r) = P(W > 0), W = sum over the block of (1 - r) I^2 - (1 +
   r) Q^2, I and Q unit-variance Gaussians about A cos(theta) and A sin(theta)
   (A^2 = 2 gamma, theta Gaussian at the jitter, independent a update).
   Exact for that model, by inverting W's characteristic function
   (Gil-Pelaez): P(W > 0) = 1/2 + (1/pi) int_0^inf Im phi_W(t) / t dt. Given
   theta, a X^2 with X ~ N(mu, 1) has phi = (1 - 2iat)^(-1/2) exp(i a t
   mu^2 / (1 - 2iat)); the theta average is a quadrature over +/-8 sigma
   with the Gaussian's weights, and phi_W is the update's to the power len.
   The t axis is scaled by W's own sd and integrated by Simpson to 40 sd's
   reciprocal, past which |phi_W| is negligible for a long block (it falls
   as a power len of t; the header says what a short one loses), or
   to where a bound on it is, DET_RATIO_PD_TAIL. With q(x) = 1 + 4 x^2 t^2 the
   bound is (q(a) q(b))^(-len/4) exp(-2 len A^2 x^2 t^2 / q(x)), x the smaller
   of a and b: each theta's magnitude is under it, so their average is, and it
   only falls with t. A long block's is there by u = 9, a short block's not
   before 40. On that axis the integrand oscillates at about w = |E[W]| / sd(W)
   radians a unit (sin(len ang) with ang ~ t E[term]), which grows as sqrt(n
   gamma): the step is scaled to it, DET_RATIO_PD_PTS points a period and never
   fewer panels than DET_RATIO_PD_NT, so a fixed step cannot alias at high n
   gamma. Past DET_RATIO_PD_NT_MAX panel pairs (w past about 9.8e3) it returns
   the limit instead: Chebyshev on W bounds P(W <= 0) by Var W / (E[W])^2 = 1 /
   w^2 when E[W] > 0 (and P(W > 0) the same when E[W] < 0), under 1.04e-8
   there, so 1 (or 0) is within that.

   DET_RATIO_PD_NT is measured, against four times the steps on the same axis
   (so not against the truth, for a short block), over n 1 to
   2,000, pfa 0.1 to 1e-8, gamma 0 to 3,000 and a jitter of 0 to 2 rad^2: 400
   are within 1.1e-10 up to n 5, and within 4e-13 from n 8 up; 100 are 8e-7 off
   at n 1. */
#define DET_RATIO_PD_NTH 33         /* theta nodes (odd: one at 0)        */
#define DET_RATIO_PD_NT 400         /* Simpson panel pairs, the least     */
#define DET_RATIO_PD_NT_MAX 1000000 /* and the most                      */
#define DET_RATIO_PD_PTS 32.0       /* points a period of the oscillation */
#define DET_RATIO_PD_U 40.0         /* the t axis's end, in 1 / sd(W)     */
#define DET_RATIO_PD_TAIL 37.0      /* -log |phi_W| that is nothing: 1e-16 */
double
dp_det_ratio_pd (int n, double pfa, double gamma, double phase_var)
{
  if (n < 1 || !(isfinite (gamma) && gamma >= 0.0)
      || !(isfinite (phase_var) && phase_var >= 0.0))
    return NAN;
  const double r = dp_det_ratio_threshold (pfa, n);
  if (!isfinite (r))
    return NAN;
  const uint32_t len = (uint32_t)n;
  const double   a = 1.0 - r, b = 1.0 + r, a2 = 2.0 * gamma;
  const double   sg = sqrt (phase_var);
  double c2[DET_RATIO_PD_NTH], s2[DET_RATIO_PD_NTH], wt[DET_RATIO_PD_NTH];
  int    nth = 1;
  c2[0] = 1.0, s2[0] = 0.0, wt[0] = 1.0;
  if (sg > 0.0)
    {
      double tot = 0.0;
      nth        = DET_RATIO_PD_NTH;
      for (int j = 0; j < nth; j++)
        {
          const double th = 8.0 * sg * (2.0 * j / (nth - 1.0) - 1.0);
          c2[j]           = cos (th) * cos (th);
          s2[j]           = sin (th) * sin (th);
          wt[j]           = exp (-th * th / (2.0 * phase_var));
          tot += wt[j];
        }
      for (int j = 0; j < nth; j++)
        wt[j] /= tot;
    }
  /* One update's mean and variance of (1 - r) I^2 - (1 + r) Q^2. */
  double ec = 0.0, es = 0.0;
  for (int j = 0; j < nth; j++)
    ec += wt[j] * c2[j], es += wt[j] * s2[j];
  const double m = a * (1.0 + a2 * ec) - b * (1.0 + a2 * es);
  double v = a * a * (2.0 + 4.0 * a2 * ec) + b * b * (2.0 + 4.0 * a2 * es);
  for (int j = 0; j < nth; j++)
    {
      const double dm = a2 * (a * (c2[j] - ec) - b * (s2[j] - es));
      v += wt[j] * dm * dm;
    }
  const double sdw = sqrt ((double)len * v);
  /* Panel pairs: h = U / (2 nt) <= 2 pi / (PTS w). */
  const double w       = fabs ((double)len * m) / sdw;
  const double nt_need = ceil (DET_RATIO_PD_PTS * w * DET_RATIO_PD_U
                               / (4.0 * 3.141592653589793));
  if (!(nt_need <= (double)DET_RATIO_PD_NT_MAX))
    return m > 0.0 ? 1.0 : 0.0; /* within 1 / w^2 (Chebyshev, above) */
  const long nt  = nt_need > DET_RATIO_PD_NT ? (long)nt_need : DET_RATIO_PD_NT;
  const double h = DET_RATIO_PD_U / (2.0 * (double)nt);
  const double x2  = a < b ? a * a : b * b; /* the tail bound's */
  double       acc = (double)len * m / sdw; /* the integrand's limit at 0 */
  /* In real arithmetic, so no complex library is needed (dp_complex.h
     routes only the float names): with da = 1 - 2iat and db = 1 + 2ibt,
     a c2 / da - b s2 / db = X_r + i X_i, the update's theta term is
     exp(-t a2 X_i) (cos + i sin)(t a2 X_r), and phi_W is taken in polar
     form, its log-magnitude and its angle each times len. */
  for (long k = 1; k <= 2 * nt; k++)
    {
      const double u = h * k, t = u / sdw;
      const double qa = 1.0 + 4.0 * a * a * t * t,
                   qb = 1.0 + 4.0 * b * b * t * t;
      const double lq = 0.25 * (log (qa) + log (qb));
      if ((double)len * (lq + 2.0 * a2 * x2 * t * t / (1.0 + 4.0 * x2 * t * t))
          > DET_RATIO_PD_TAIL)
        break;
      double er = 0.0, ei = 0.0;
      for (int j = 0; j < nth; j++)
        {
          const double xr = a * c2[j] / qa - b * s2[j] / qb;
          const double xi
              = 2.0 * t * (a * a * c2[j] / qa + b * b * s2[j] / qb);
          const double mg = wt[j] * exp (-t * a2 * xi);
          er += mg * cos (t * a2 * xr);
          ei += mg * sin (t * a2 * xr);
        }
      const double lmag = 0.5 * log (er * er + ei * ei) - lq;
      const double ang
          = atan2 (ei, er)
            - 0.5 * (atan2 (-2.0 * a * t, 1.0) + atan2 (2.0 * b * t, 1.0));
      const double f = exp ((double)len * lmag) * sin ((double)len * ang) / u;
      acc += (k == 2 * nt ? 1.0 : k % 2 ? 4.0 : 2.0) * f;
    }
  return 0.5 + h / 3.0 * acc / 3.141592653589793;
}

#include "doppler/state_filter/state_filter_core.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ── The exact loop (docs/design/loop-filter.md section 11.1) ────────────
 *
 * The loop is a linear system whose state is what the simulation of it
 * carries: the oscillator phase, the frequency estimate, the rate estimate
 * (order 3) and the detector's delay line of past errors. Written that way
 * every entry is a small combination of the gains and of 1, so a slow loop
 * (gains of order 1e-3 and below) is a matrix close to the identity and
 * nothing cancels; the polynomial form `D(z)` of the page does, and loses
 * the digits the small gains live in. The bandwidth is Parseval on the
 * impulse response, `Bn = (1/2) (d^2 + c P c^T)` with `P = A P A^T + b b^T`
 * solved exactly (a linear system in the entries of P); and since (A, b) is
 * controllable, A is stable exactly when that P is positive definite. */

/* States: phase, frequency, [rate], then the delay line. The line holds up
 * to k + 1 past errors for a delay k + f: at most 3 + 4 = 7. */
#define SF_MAXN 7

/* Build A, b and the output row c, d of the loop. Returns the number of
 * states, or 0 for an argument outside the domain. */
static int
sf_loop (int order, double kp, double ki, double kr, double delay, double gain,
         double A[SF_MAXN][SF_MAXN], double *b, double *c, double *d)
{
  if ((order != 2 && order != 3) || !isfinite (kp) || !isfinite (ki)
      || !isfinite (kr)
      || !(delay >= 0.0 && delay <= DP_STATE_FILTER_DELAY_LIMIT)
      || !(gain > 0.0) || !isfinite (gain))
    return 0;
  const int    nl = order == 3 ? 3 : 2; /* phase, frequency, [rate] */
  const int    k  = (int)floor (delay);
  const double f  = delay - (double)k;
  const int    H  = f > 0.0 ? k + 1 : k; /* past errors the detector reads */
  const int    n  = nl + H;
  if (n > SF_MAXN)
    return 0;

  /* The detector's error e = gain * ((1-f) r[n-k] + f r[n-k-1]), with
   * r[n] = w[n] - phi[n]: a row over the states and a coefficient on the
   * input w. r[n-j] for j >= 1 is the delay line's entry j. */
  double ev[SF_MAXN] = { 0 };
  double ew          = 0.0;
  for (int pass = 0; pass < 2; pass++)
    {
      const int    j     = k + pass;
      const double coeff = (pass == 0 ? 1.0 - f : f) * gain;
      if (pass == 1 && f == 0.0)
        break;
      if (j == 0)
        {
          ev[0] -= coeff;
          ew += coeff;
        }
      else
        ev[nl + j - 1] += coeff;
    }

  for (int i = 0; i < SF_MAXN; i++)
    {
      b[i] = 0.0;
      for (int j = 0; j < SF_MAXN; j++)
        A[i][j] = 0.0;
    }
  double rate_row[SF_MAXN] = { 0 }, int_row[SF_MAXN] = { 0 },
         phi_row[SF_MAXN] = { 0 };
  double rate_b           = 0.0, int_b, phi_b;
  /* rate += kr*e; integ += rate + ki*e; control = integ + kp*e;
   * phi += control. The order-2 filter has no rate. */
  if (order == 3)
    {
      for (int j = 0; j < n; j++)
        rate_row[j] = kr * ev[j];
      rate_row[2] += 1.0;
      rate_b = kr * ew;
    }
  for (int j = 0; j < n; j++)
    int_row[j] = (order == 3 ? rate_row[j] : 0.0) + ki * ev[j];
  int_row[1] += 1.0;
  int_b = (order == 3 ? rate_b : 0.0) + ki * ew;
  for (int j = 0; j < n; j++)
    phi_row[j] = int_row[j] + kp * ev[j];
  phi_row[0] += 1.0;
  phi_b = int_b + kp * ew;

  for (int j = 0; j < n; j++)
    {
      A[0][j] = phi_row[j];
      A[1][j] = int_row[j];
      if (order == 3)
        A[2][j] = rate_row[j];
    }
  b[0] = phi_b;
  b[1] = int_b;
  if (order == 3)
    b[2] = rate_b;
  if (H >= 1)
    {
      A[nl][0] = -1.0; /* the newest error: w - phi */
      b[nl]    = 1.0;
      for (int j = 1; j < H; j++)
        A[nl + j][nl + j - 1] = 1.0; /* the line shifts */
    }
  for (int j = 0; j < n; j++)
    c[j] = phi_row[j];
  *d = phi_b;
  return n;
}

/* Balance the loop's coordinates: a diagonal similarity x = D x' with D a
 * power of two per state (exact in floating point), chosen so each state's
 * row and column of A carry comparable weight (the LAPACK dgebal rule, with
 * b counted in the row). The gains of a slow loop span six decades (kr is
 * about 1e-9 where kp is 4e-3), so in the raw coordinates the entries of A^k
 * and of P span as many; balanced, they are comparable and squaring A keeps
 * its digits. P' = D^-1 P D^-T and c' = c D, so the stability verdict and the
 * bandwidth are those of the unbalanced loop: only the conditioning changes.
 */
static void
sf_balance (double A[SF_MAXN][SF_MAXN], double *b, double *c, int n)
{
  for (int sweep = 0; sweep < 30; sweep++)
    {
      int changed = 0;
      for (int i = 0; i < n; i++)
        {
          double r = fabs (b[i]), col = 0.0;
          for (int j = 0; j < n; j++)
            if (j != i)
              {
                r += fabs (A[i][j]);
                col += fabs (A[j][i]);
              }
          if (!(r > 0.0) || !(col > 0.0))
            continue;
          /* scaling state i by 2^g divides its row by 2^g and multiplies
           * its column by 2^g: equalize at g = round (log2 (r / col) / 2) */
          const int g = (int)lround (0.5 * log2 (r / col));
          if (g == 0)
            continue;
          const double f = ldexp (1.0, g);
          for (int j = 0; j < n; j++)
            if (j != i)
              {
                A[i][j] /= f;
                A[j][i] *= f;
              }
          b[i] /= f;
          c[i] *= f;
          changed = 1;
        }
      if (!changed)
        break;
    }
}

/* The stationary covariance of a loop driven by white noise of unit variance,
 * and with it the verdict on stability. Returns 1 and fills P when the loop
 * (A, b) of n states is stable, 0 otherwise. A is destroyed.
 *
 * P = sum over k >= 0 of A^k b b^T (A^T)^k, and the loop is stable exactly
 * when A^k goes to zero. Both come from the doubling iteration
 *
 *   P <- P + A P A^T,   A <- A A,
 *
 * which after j passes holds the first 2^j terms of the sum and A^(2^j): the
 * sum's terms are positive semidefinite (it cannot lose definiteness by
 * cancellation, so P keeps its digits at every scale the gains span; single
 * entries may be negative), a loop at radius 1 - delta is decided in
 * about log2 (40/delta) passes (one at delta 1e-9 needs 36), an unstable one
 * overflows or stalls at order one and a marginal one (a gain at zero, a
 * pole at z = 1: the loop is not driven or does not decay) never goes to
 * zero, which is how the "not controllable reads as not stable" rule falls
 * out. Raising the delay line to the 2^j power by repeated squaring costs
 * only digits close to the edge: a loop within about 1e-12 of the unit
 * circle is within rounding of it, and either answer is correct there.
 *
 * A positivity test on the solved Lyapunov equation loses pivots to rounding
 * when the gains span six decades (a loop stable with margin 1e-4 reads
 * unstable); the sum does not, because its terms are positive semidefinite.
 */
static int
sf_covariance (double A[SF_MAXN][SF_MAXN], const double *b, int n,
               double P[SF_MAXN][SF_MAXN])
{
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++)
      P[i][j] = b[i] * b[j];
  for (int pass = 0; pass < 64; pass++)
    {
      double T[SF_MAXN][SF_MAXN], N[SF_MAXN][SF_MAXN], A2[SF_MAXN][SF_MAXN];
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          {
            double t = 0.0, u = 0.0;
            for (int k = 0; k < n; k++)
              {
                t += A[i][k] * P[k][j];
                u += A[i][k] * A[k][j];
              }
            T[i][j]  = t;
            A2[i][j] = u;
          }
      double amax = 0.0;
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          {
            double t = 0.0;
            for (int k = 0; k < n; k++)
              t += T[i][k] * A[j][k];
            N[i][j] = t;
          }
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          {
            P[i][j] += 0.5 * (N[i][j] + N[j][i]); /* keep P symmetric */
            A[i][j] = A2[i][j];
            /* fmax would skip a NaN entry: test each one, so a non-finite
             * power of A is never read as small */
            if (!isfinite (A2[i][j]))
              return 0;
            amax = fmax (amax, fabs (A2[i][j]));
          }
      if (amax > 1e150)
        return 0; /* the powers of A grow without bound */
      if (amax < 1e-12)
        return 1; /* A^(2^pass) is gone: every later term is negligible */
    }
  return 0;
}

/* c P c^T: the variance of the output c of the loop's state. */
static double
sf_variance (const double *c, double P[SF_MAXN][SF_MAXN], int n)
{
  double sum = 0.0;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++)
      sum += c[i] * P[i][j] * c[j];
  return sum;
}

/* Stability and bandwidth of the loop in one computation. Returns 1 and sets
 * *bn when the loop is stable, 0 otherwise (or outside the domain). */
static int
sf_response (int order, double kp, double ki, double kr, double delay,
             double gain, double *bn)
{
  double    A[SF_MAXN][SF_MAXN], P[SF_MAXN][SF_MAXN];
  double    b[SF_MAXN], c[SF_MAXN], d;
  const int n = sf_loop (order, kp, ki, kr, delay, gain, A, b, c, &d);
  if (n == 0)
    return 0;
  sf_balance (A, b, c, n);
  if (!sf_covariance (A, b, n, P))
    return 0;
  const double sum = d * d + sf_variance (c, P, n);
  if (!isfinite (sum))
    return 0;
  *bn = 0.5 * sum;
  return 1;
}

int
dp_state_filter_loop_stable (int order, double kp, double ki, double kr,
                             double delay, double gain)
{
  double bn;
  return sf_response (order, kp, ki, kr, delay, gain, &bn);
}

double
dp_state_filter_loop_bandwidth (int order, double kp, double ki, double kr,
                                double delay, double gain)
{
  double bn;
  return sf_response (order, kp, ki, kr, delay, gain, &bn) ? bn : NAN;
}

/* The margins are read off the open loop on the unit circle, z = e^{jw}. With
 * th = w/2, s = sin th, u = 1/z and the delay k + f,
 *
 *   1 - u = 2 j s e^{-j th},
 *   order 3: G = (j / (8 s^3)) sum_p a_p e^{-j(2p-1)th} B,
 *            B = kr + 2 j ki s e^{-j th} - 4 kp s^2 e^{-2 j th},
 *   order 2: G = -(1 / (4 s^2)) sum_p a_p e^{-2 j p th} (ki + 2 j kp s
 *            e^{-j th}),
 *
 * over p = k with weight 1-f and p = k+1 with weight f. Every sine and cosine
 * is a polynomial in x = s^2 (times s, cos th or both), so "G is real" and
 * "|G| is 1" are both roots of a polynomial in x on (0, 1]. Written this way
 * the small gains of a slow loop sit in the low coefficients, where its small
 * roots are, and are not lost to the large ones. */
#define SF_POLY 8

static double
sf_poly (const double *p, int n, double x)
{
  double v = 0.0;
  for (int i = n; i-- > 0;)
    v = v * x + p[i];
  return v;
}

/* Every sign change of p (n coefficients) on [0, 1], ascending: between two
 * neighboring roots of its derivative p is monotone, so it has at most one
 * there, and bisection cannot miss it. */
static int
sf_poly_roots (const double *p, int n, double *root)
{
  if (n < 2)
    return 0;
  double dp[SF_POLY], at[SF_POLY + 2];
  for (int i = 1; i < n; i++)
    dp[i - 1] = (double)i * p[i];
  const int m = sf_poly_roots (dp, n - 1, at + 1);
  at[0]       = 0.0;
  at[m + 1]   = 1.0;
  int found   = 0;
  for (int i = 0; i <= m; i++)
    {
      double    lo = at[i], hi = at[i + 1];
      const int up = sf_poly (p, n, lo) < 0.0;
      if (up == (sf_poly (p, n, hi) < 0.0))
        continue;
      for (int it = 0; it < 1100; it++) /* to neighboring doubles */
        {
          const double mid = 0.5 * (lo + hi);
          if (!(mid > lo && mid < hi))
            break;
          if ((sf_poly (p, n, mid) < 0.0) == up)
            lo = mid;
          else
            hi = mid;
        }
      root[found++] = hi;
    }
  return found;
}

/* p += a * x^shift * q, q of n coefficients and p of SF_POLY, which hold the
 * product: a coefficient past them is zero. */
static void
sf_poly_add (double *p, double a, int shift, const double *q, int n)
{
  for (int i = 0; i < n && i + shift < SF_POLY; i++)
    if (q[i] != 0.0)
      p[i + shift] += a * q[i];
}

/* q <- (2 - 4x) q1 - q0: the step of both cos((2p+1)th)/cos th and
 * sin(2p th)/(s cos th) in p. */
static void
sf_poly_next (double *q, const double *q1, const double *q0)
{
  for (int i = 0; i < SF_POLY; i++)
    q[i] = 2.0 * q1[i] - (i ? 4.0 * q1[i - 1] : 0.0) - q0[i];
}

/* G at x = sin^2(w/2). */
static void
sf_open_loop (int order, double kp, double ki, double kr, int k, double f,
              double x, double *re, double *im)
{
  const double s = sqrt (x), th = asin (fmin (s, 1.0));
  double       a = 0.0, b = 0.0;
  for (int j = 0; j < 2; j++)
    {
      const double wt = j ? f : 1.0 - f;
      const double p2 = 2.0 * (double)(k + j) * th;
      if (order == 3)
        {
          a += wt
               * (kr * cos (p2 - th) + 2.0 * ki * s * sin (p2)
                  - 4.0 * kp * x * cos (p2 + th));
          b += wt
               * (-kr * sin (p2 - th) + 2.0 * ki * s * cos (p2)
                  + 4.0 * kp * x * sin (p2 + th));
        }
      else
        {
          a += wt * (ki * cos (p2) + 2.0 * kp * s * sin (p2 + th));
          b += wt * (-ki * sin (p2) + 2.0 * kp * s * cos (p2 + th));
        }
    }
  if (order == 3)
    {
      *re = -b / (8.0 * x * s);
      *im = a / (8.0 * x * s);
    }
  else
    {
      *re = -a / (4.0 * x);
      *im = -b / (4.0 * x);
    }
}

dp_state_filter_margins_t
dp_state_filter_loop_margins (int order, double kp, double ki, double kr,
                              double delay)
{
  dp_state_filter_margins_t m = { NAN, NAN, NAN, NAN };
  if (!dp_state_filter_loop_stable (order, kp, ki, kr, delay, 1.0))
    return m;
  const int    k = (int)floor (delay);
  const double f = delay - (double)k;

  /* Where G is real: at w = pi always, and at the roots of the rest. */
  double rm[SF_POLY] = { 1.0 }, r0[SF_POLY] = { 1.0 }; /* p-1 and p, p = 0 */
  double q0[SF_POLY] = { 0.0 }, q1[SF_POLY] = { 2.0 };
  double ph[SF_POLY] = { 0.0 }, root[SF_POLY + 1], next[SF_POLY];
  for (int p = 0; p <= k + 1; p++)
    {
      const double wt = p == k ? 1.0 - f : p == k + 1 ? f : 0.0;
      if (wt > 0.0 && order == 3)
        {
          sf_poly_add (ph, wt * kr, 0, rm, SF_POLY);
          sf_poly_add (ph, wt * 2.0 * ki, 1, q0, SF_POLY);
          sf_poly_add (ph, wt * -4.0 * kp, 1, r0, SF_POLY);
        }
      else if (wt > 0.0)
        {
          sf_poly_add (ph, -wt * ki, 0, q0, SF_POLY);
          sf_poly_add (ph, wt * 2.0 * kp, 0, r0, SF_POLY);
        }
      sf_poly_next (next, r0, rm);
      memcpy (rm, r0, sizeof rm);
      memcpy (r0, next, sizeof r0);
      sf_poly_next (next, q1, q0);
      memcpy (q0, q1, sizeof q0);
      memcpy (q1, next, sizeof q1);
    }
  int n       = sf_poly_roots (ph, SF_POLY, root);
  root[n++]   = 1.0;
  m.gain_low  = 0.0;
  m.gain_high = INFINITY;
  double re, im;
  for (int i = 0; i < n; i++)
    {
      sf_open_loop (order, kp, ki, kr, k, f, root[i], &re, &im);
      if (!(re < 0.0))
        continue;
      const double g = -1.0 / re;
      if (g < 1.0)
        m.gain_low = fmax (m.gain_low, g);
      else
        m.gain_high = fmin (m.gain_high, g);
    }

  /* Where |G| is 1: |B|^2 |interpolation|^2 = (4x)^order. */
  double mag[SF_POLY] = { 0.0 }, b2[3] = { 0.0 };
  if (order == 3)
    {
      b2[0] = kr * kr;
      b2[1] = 4.0 * ki * ki + 4.0 * kr * ki - 8.0 * kr * kp;
      b2[2] = 16.0 * kp * (kp + kr + ki);
    }
  else
    {
      b2[0] = ki * ki;
      b2[1] = 4.0 * kp * (kp + ki);
    }
  sf_poly_add (mag, 1.0, 0, b2, 3);
  sf_poly_add (mag, -4.0 * f * (1.0 - f), 1, b2, 3);
  mag[order] -= order == 3 ? 64.0 : 16.0;
  n           = sf_poly_roots (mag, SF_POLY, root);
  m.phase_deg = m.delay = INFINITY;
  for (int i = 0; i < n; i++)
    {
      sf_open_loop (order, kp, ki, kr, k, f, root[i], &re, &im);
      const double pm = atan2 (-im, -re); /* the phase past -180 degrees */
      if (fabs (pm) * (180.0 / M_PI) < fabs (m.phase_deg))
        m.phase_deg = pm * (180.0 / M_PI);
      m.delay = fmin (m.delay, (pm < 0.0 ? pm + 2.0 * M_PI : pm)
                                   / (2.0 * asin (sqrt (root[i]))));
    }
  return m;
}

/* A loop with kp under this is answered on longer updates. */
#define SF_SETTLE_KP 1e-3

double
dp_state_filter_loop_settle_time (int order, double kp, double ki, double kr,
                                  double delay, double eps)
{
  if (!(eps > 0.0) || !(delay >= 0.0) || !(kp > 0.0) || !isfinite (delay))
    return INFINITY;
  if (eps >= 1.0)
    return 0.0;
  /* Updates q long: the same response in time where the loop is slow. */
  const double q = fmax (
      1.0, fmax (delay / DP_STATE_FILTER_DELAY_LIMIT, SF_SETTLE_KP / kp));
  delay = fmin (delay / q, DP_STATE_FILTER_DELAY_LIMIT);
  double    A[SF_MAXN][SF_MAXN], M[SF_MAXN][SF_MAXN], P[SF_MAXN][SF_MAXN];
  double    b[SF_MAXN], c[SF_MAXN], d;
  const int n = sf_loop (order, kp * q, ki * q * q, kr * q * q * q, delay, 1.0,
                         A, b, c, &d);
  if (n == 0)
    return INFINITY;

  /* The step seen from where the loop ends up: the phase starts 1 behind, all
   * else at rest, and nothing drives it. With M the transpose of A and x a
   * row, x <- x M, and the error is -x b with b picking the phase out. P sums
   * the squares of every error still to come as x P x^T, so once that is at
   * most eps^2 none of them can pass eps. */
  for (int i = 0; i < n; i++)
    {
      for (int j = 0; j < n; j++)
        M[i][j] = A[j][i];
      b[i] = i == 0 ? 1.0 : 0.0;
      c[i] = i == 0 ? -1.0 : 0.0;
    }
  sf_balance (M, b, c, n);
  memcpy (A, M, sizeof A);
  if (!sf_covariance (A, b, n, P))
    return INFINITY;
  double at = 0.0, settled = 0.0;
  while (at <= DP_STATE_FILTER_SETTLE_MAX)
    {
      double e = 0.0, x[SF_MAXN];
      for (int i = 0; i < n; i++)
        e += c[i] * b[i];
      if (fabs (e) > eps)
        settled = at + 1.0;
      else if (sf_variance (c, P, n) <= eps * eps)
        return settled * q;
      for (int j = 0; j < n; j++)
        {
          x[j] = 0.0;
          for (int i = 0; i < n; i++)
            x[j] += c[i] * M[i][j];
        }
      memcpy (c, x, (size_t)n * sizeof *c);
      at += 1.0;
    }
  return INFINITY; /* all but unstable */
}

double
dp_state_filter_settle_time (const dp_state_filter_state_t *state,
                             double delay, double eps)
{
  return state->t
         * dp_state_filter_loop_settle_time (3, state->kp, state->ki,
                                             state->kr, delay, eps);
}

double
dp_state_filter_steady_error (int order, double ki, double kr, int input_order,
                              double x)
{
  if (order != 2 && order != 3)
    return NAN;
  if (input_order == 1)
    return 0.0;
  if (order == 2 && input_order == 2)
    return ki == 0.0 ? copysign (INFINITY, x) : x / ki;
  if (order == 2 && input_order == 3)
    return x == 0.0 ? 0.0 : copysign (INFINITY, x);
  if (order == 3 && input_order == 2)
    return 0.0;
  if (order == 3 && input_order == 3)
    return kr == 0.0 ? (x == 0.0 ? 0.0 : copysign (INFINITY, x)) : x / kr;
  return NAN;
}

/* ── The gains ───────────────────────────────────────────────────────── */

/* The exact noise bandwidth of the delay-free order-3 loop, in closed form
 * (the Lyapunov solution of docs/design/loop-filter.md section 11.1 step 5).
 * The solve below runs on it; the general function above is the independent
 * route the C test compares it to. */
static double
sf_bn3 (double kp, double ki, double kr)
{
  const double num = 2.0 * ki * ki * kp + 4.0 * ki * ki + 4.0 * ki * kp * kp
                     + 3.0 * ki * kp * kr + 4.0 * ki * kr + 4.0 * kp * kp * kr
                     + kp * kr * kr - 4.0 * kp * kr + kr * kr;
  const double den
      = 2.0 * (ki * kp + kp * kr - kr) * (8.0 - 2.0 * ki - 4.0 * kp - kr);
  return num / den;
}

/* One compiled body for the gains, out of line, so every caller (create, a
 * restore's check) gets the same bits under -ffast-math; the reason is the
 * loop filter's own (loop_filter_core.c). */
#if defined(_MSC_VER)
#define SF_GAINS_OUT_OF_LINE __declspec (noinline)
#elif defined(__GNUC__) && !defined(__clang__)
#define SF_GAINS_OUT_OF_LINE __attribute__ ((noinline, noclone))
#else
#define SF_GAINS_OUT_OF_LINE __attribute__ ((noinline))
#endif

static SF_GAINS_OUT_OF_LINE void
sf_gains (double bn, double t, double *kp, double *ki, double *kr)
{
  const double B = bn * t;
  if (!(B > 0.0))
    {
      *kp = *ki = *kr = 0.0;
      return;
    }
  const double a = DP_STATE_FILTER_SHAPE_A;
  const double b = DP_STATE_FILTER_SHAPE_B;
  /* The analog prototype's noise bandwidth over w0 gives the starting
   * scale; the exact discrete bandwidth is slightly wider at that scale, so
   * the solution lies in [0.5, 1] of it. Bisect the exact expression. */
  const double c  = (a * b * b + a * a - b) / (4.0 * (a * b - 1.0));
  const double s0 = B / c;
  double       lo = 0.5 * s0, hi = 1.01 * s0;
  for (int i = 0; i < 100; i++)
    {
      const double th = 0.5 * (lo + hi);
      if (sf_bn3 (b * th, a * th * th, th * th * th) < B)
        lo = th;
      else
        hi = th;
    }
  const double th = 0.5 * (lo + hi);
  *kp             = b * th;
  *ki             = a * th * th;
  *kr             = th * th * th;
}

/* The weight of a new rate in its average: the first-order step response over
 * one update, exact at any ratio of the two times. */
static double
sf_avg_gain (double t, double t_avg)
{
  return t_avg > 0.0 ? -expm1 (-t / t_avg) : 1.0;
}

int
dp_state_filter_params_ok (double bn, double t)
{
  /* A NaN fails every comparison; a negative bn gives a negative product,
   which is under the floor; an infinite product is over the bound. */
  if (!(t > 0.0))
    return 0;
  const double B = bn * t; /* negative for a negative bn; NaN fails below */
  return B == 0.0
         || (B >= DP_STATE_FILTER_BNT_MIN && B <= DP_STATE_FILTER_BNT_MAX);
}

void
dp_state_filter_init (dp_state_filter_state_t *state, double bn, double t)
{
  state->bn = bn;
  state->t  = t;
  sf_gains (bn, t, &state->kp, &state->ki, &state->kr);
  state->t_avg  = 0.0;
  state->g_avg  = 1.0;
  state->w_avg  = 1.0;
  state->held_w = 1.0;
}

int
dp_state_filter_state_ok (const dp_state_filter_state_t *s)
{
  if (!dp_state_filter_params_ok (s->bn, s->t)
      || !(s->t_avg >= 0.0 && isfinite (s->t_avg)))
    return 0;
  const double g = sf_avg_gain (s->t, s->t_avg);
  double       kp, ki, kr;
  sf_gains (s->bn, s->t, &kp, &ki, &kr);
  return fabs (s->kp - kp) <= 1e-9 * fabs (kp) + DBL_MIN
         && fabs (s->ki - ki) <= 1e-9 * fabs (ki) + DBL_MIN
         && fabs (s->kr - kr) <= 1e-9 * fabs (kr) + DBL_MIN
         && fabs (s->g_avg - g) <= 1e-9 * g + DBL_MIN && s->w_avg >= s->g_avg
         && s->w_avg <= 1.0 && s->held_w >= s->g_avg && s->held_w <= 1.0;
}

const char *
dp_state_filter_params_why (double bn, double t)
{
  if (!(t > 0.0) || !isfinite (t))
    return "t must be a positive, finite update period";
  if (isnan (bn))
    return "bn must not be NaN";
  if (isinf (bn))
    return "bn must be finite";
  if (bn < 0.0)
    return "bn must be >= 0";
  const double B = bn * t;
  if (B != 0.0 && B < DP_STATE_FILTER_BNT_MIN)
    return "bn*t is below the smallest the filter accepts";
  if (B > DP_STATE_FILTER_BNT_MAX)
    return "bn*t is above the largest the filter accepts, the bound the "
           "third-order loop is stable to";
  return NULL;
}

dp_state_filter_state_t *
dp_state_filter_create_why (double bn, double t, const char **why)
{
  const char *w = dp_state_filter_params_why (bn, t);
  if (why)
    *why = w;
  return w ? NULL : dp_state_filter_create (bn, t);
}

dp_state_filter_state_t *
dp_state_filter_create (double bn, double t)
{
  if (!dp_state_filter_params_ok (bn, t))
    return NULL;
  dp_state_filter_state_t *obj = dp_xcalloc (1, sizeof (*obj));
  dp_state_filter_init (obj, bn, t); /* the estimates zeroed by calloc */
  return obj;
}

void
dp_state_filter_destroy (dp_state_filter_state_t *state)
{
  free (state);
}

int
dp_state_filter_configure (dp_state_filter_state_t *state, double bn, double t)
{
  if (!dp_state_filter_params_ok (bn, t))
    return DP_ERR_INVALID;
  const double t_avg = state->t_avg, w = state->w_avg, hw = state->held_w;
  dp_state_filter_init (state, bn, t);
  state->w_avg  = w; /* the average goes on from where it is */
  state->held_w = hw;
  return dp_state_filter_set_rate_average (state, t_avg);
}

void
dp_state_filter_reset (dp_state_filter_state_t *state)
{
  dp_state_filter_seed (state, 0.0, 0.0);
}

/* ── Mark, coast and seed (docs/design/loop-filter.md section 16) ──────── */

void
dp_state_filter_seed (dp_state_filter_state_t *state, double integ,
                      double rate)
{
  state->integ      = integ;
  state->rate       = rate;
  state->rate_avg   = rate;
  state->w_avg      = 1.0;
  state->held_integ = integ;
  state->held_rate  = rate;
  state->held_w     = 1.0;
}

int
dp_state_filter_set_rate_average (dp_state_filter_state_t *state, double t_avg)
{
  if (!(t_avg >= 0.0) || !isfinite (t_avg))
    return DP_ERR_INVALID;
  state->t_avg = t_avg;
  state->g_avg = sf_avg_gain (state->t, t_avg);
  /* A mean still growing grows on, to the new weight; a settled average that
     is made longer grows from the weight it has. */
  if (state->w_avg < state->g_avg)
    state->w_avg = state->g_avg;
  if (state->held_w < state->g_avg)
    state->held_w = state->g_avg;
  return DP_OK;
}

void
dp_state_filter_mark (dp_state_filter_state_t *state)
{
  state->held_integ = state->integ;
  /* With no averaging, the rate itself: the average equals it only to
   * rounding, and not at all after a direct write to `rate`. */
  state->held_rate = state->t_avg > 0.0 ? state->rate_avg : state->rate;
  state->held_w    = state->w_avg;
}

double
dp_state_filter_coast (dp_state_filter_state_t *state)
{
  state->held_integ += state->held_rate;
  dp_state_filter_to_mark (state);
  return state->integ;
}

void
dp_state_filter_to_mark (dp_state_filter_state_t *state)
{
  state->integ    = state->held_integ;
  state->rate     = state->held_rate;
  state->rate_avg = state->held_rate;
  /* With the average, or it would count as a mean of the steps it forgets. */
  state->w_avg = state->held_w;
}

double
dp_state_filter_coast_noise (const dp_state_filter_state_t *state, double s,
                             size_t n, double s_d, size_t d)
{
  double       A[SF_MAXN][SF_MAXN], P[SF_MAXN][SF_MAXN], b[SF_MAXN], dump;
  double       c[SF_MAXN];
  const double g = state->g_avg;
  if (sf_loop (3, state->kp, state->ki, state->kr, 0.0, 1.0, A, b, c, &dump)
      == 0)
    return NAN;

  /* The error as a row (cf, cr, ca) over frequency, rate and averaged rate:
   * at the mark, the frequency's error and n times the averaged rate's. Taken
   * back over the d updates on noise, where the detector has no slope and the
   * three run open: each update's noise enters as the row times its kick. */
  double       cf = 1.0, cr = 0.0, ca = (double)n, noise = 0.0;
  const double ki = state->ki, kr = state->kr;
  for (size_t i = 0; i < d; i++)
    {
      const double kick = cf * (ki + kr) + cr * kr + ca * g * kr;
      noise += kick * kick;
      cr += cf + ca * g;
      ca *= 1.0 - g;
    }

  /* The settled loop, with the average as a fourth state: a copy of the rate
   * state's row weighed by g. It is added after the balancing, in the rate's
   * own scale, which a unit entry of c brings back. */
  c[0] = 0.0;
  c[1] = 1.0;
  c[2] = 1.0;
  sf_balance (A, b, c, 3);
  for (int j = 0; j < 3; j++)
    A[3][j] = g * A[2][j];
  A[3][3] = 1.0 - g;
  b[3]    = g * b[2];
  c[3]    = c[2] * ca;
  c[1] *= cf;
  c[2] *= cr;
  if (!sf_covariance (A, b, 4, P))
    return NAN;
  return sqrt (s * s * sf_variance (c, P, 4) + s_d * s_d * noise);
}

double
dp_state_filter_coast_lag (const dp_state_filter_state_t *state, double j,
                           size_t n)
{
  if (j == 0.0)
    return 0.0;
  if (state->kr == 0.0)
    return copysign (INFINITY, j); /* a frozen loop never follows */
  const double g = state->g_avg, m = (double)n;
  return j
         * (state->kp / state->kr + m * (state->ki / state->kr + (1.0 - g) / g)
            + 0.5 * m * (m + 1.0));
}

bool
dp_state_filter_stable (const dp_state_filter_state_t *state, double delay,
                        double gain)
{
  return dp_state_filter_loop_stable (3, state->kp, state->ki, state->kr,
                                      delay, gain);
}

double
dp_state_filter_bandwidth (const dp_state_filter_state_t *state, double delay,
                           double gain)
{
  return dp_state_filter_loop_bandwidth (3, state->kp, state->ki, state->kr,
                                         delay, gain);
}

dp_state_filter_margins_t
dp_state_filter_margins (const dp_state_filter_state_t *state, double delay)
{
  return dp_state_filter_loop_margins (3, state->kp, state->ki, state->kr,
                                       delay);
}

void
dp_state_filter_steps (dp_state_filter_state_t *state, const double *x,
                       double *out, size_t n)
{
  for (size_t i = 0; i < n; i++)
    out[i] = dp_state_filter_step (state, x[i]);
}

/* ── Serializable state ──────────────────────────────────────────────────
 * [envelope][flavor u32 = 0][pad u32][kp ki kr integ rate bn t rate_avg
 * g_avg t_avg held_integ held_rate w_avg held_w]. */

#define SF_PAYLOAD_BYTES (2 * sizeof (uint32_t) + 14 * sizeof (double))

size_t
dp_state_filter_state_bytes (const dp_state_filter_state_t *state)
{
  (void)state;
  return sizeof (dp_state_hdr_t) + SF_PAYLOAD_BYTES;
}

void
dp_state_filter_get_state (const dp_state_filter_state_t *state, void *blob)
{
  const size_t total = dp_state_filter_state_bytes (state);
  dp_writer_t  w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, DP_STATE_FILTER_STATE_MAGIC, DP_STATE_FILTER_STATE_VERSION,
            total);
  dp_w_u32 (&w, 0u); /* flavor: fixed-gain */
  dp_w_u32 (&w, 0u);
  dp_w_f64 (&w, state->kp);
  dp_w_f64 (&w, state->ki);
  dp_w_f64 (&w, state->kr);
  dp_w_f64 (&w, state->integ);
  dp_w_f64 (&w, state->rate);
  dp_w_f64 (&w, state->bn);
  dp_w_f64 (&w, state->t);
  dp_w_f64 (&w, state->rate_avg);
  dp_w_f64 (&w, state->g_avg);
  dp_w_f64 (&w, state->t_avg);
  dp_w_f64 (&w, state->held_integ);
  dp_w_f64 (&w, state->held_rate);
  dp_w_f64 (&w, state->w_avg);
  dp_w_f64 (&w, state->held_w);
}

int
dp_state_filter_set_state (dp_state_filter_state_t *state, const void *blob)
{
  const size_t total = dp_state_filter_state_bytes (state);
  int rc = dp_state_validate (blob, total, DP_STATE_FILTER_STATE_MAGIC,
                              DP_STATE_FILTER_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t r   = dp_reader_init (blob, total);
  r.off           = sizeof (dp_state_hdr_t);
  uint32_t flavor = 0xFFFFFFFFu, pad = 0u; /* a failed read refuses */
  dp_r_bytes (&r, &flavor, sizeof flavor);
  dp_r_bytes (&r, &pad, sizeof pad);
  if (flavor != 0u || pad != 0u)
    return DP_ERR_INVALID; /* another flavor's blob, or a pad that is not 0 */
  dp_state_filter_state_t c;
  dp_r_bytes (&r, &c.kp, sizeof c.kp);
  dp_r_bytes (&r, &c.ki, sizeof c.ki);
  dp_r_bytes (&r, &c.kr, sizeof c.kr);
  dp_r_bytes (&r, &c.integ, sizeof c.integ);
  dp_r_bytes (&r, &c.rate, sizeof c.rate);
  dp_r_bytes (&r, &c.bn, sizeof c.bn);
  dp_r_bytes (&r, &c.t, sizeof c.t);
  dp_r_bytes (&r, &c.rate_avg, sizeof c.rate_avg);
  dp_r_bytes (&r, &c.g_avg, sizeof c.g_avg);
  dp_r_bytes (&r, &c.t_avg, sizeof c.t_avg);
  dp_r_bytes (&r, &c.held_integ, sizeof c.held_integ);
  dp_r_bytes (&r, &c.held_rate, sizeof c.held_rate);
  dp_r_bytes (&r, &c.w_avg, sizeof c.w_avg);
  dp_r_bytes (&r, &c.held_w, sizeof c.held_w);
  if (!dp_state_filter_state_ok (&c))
    return DP_ERR_INVALID;
  *state = c;
  return DP_OK;
}

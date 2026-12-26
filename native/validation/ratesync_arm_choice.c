/**
 * @file ratesync_arm_choice.c
 * @brief Validation: which arms the derivative detector reads on a matched
 *        rectangle behind a cascade (doppler#3442).
 *
 * Four candidates on one stream, the timing HELD at each one's own eye and
 * no loop (docs/design/ratesync-timing.md, 9.1):
 *
 *   - (s)  the sampled arms, DP_RC_ARM_SAMPLED, at their data eye;
 *   - (o1) the optimum arms, DP_RC_ARM_UNIT_NOISE, at the designed position;
 *   - (o2) the same arms at the data eye, where a derivative detector sits;
 *   - (m)  the ISI-aware arm, R + sum_{n != 0} q_n q_n', re-solved, at its
 *     data eye. (m4) is the same with the noise weighted for the Es/N0 the
 *     run is at, s2 R + sum_{n != 0} q_n q_n', s2 the input noise variance
 *     per real sample over the symbol amplitude squared.
 *
 * q_n is neighbor n's pulse in the arm's window. The converter keeps no q,
 * so it is built here from the cascade's measured response by the
 * placement rc_ml_bank() uses, and q_0 is held to the converter's own:
 * q = c R u, u the unit-noise arm and c DP_RC_ARM_SYMBOL's ml_c.
 *
 *   - **Stimulus.** Random +-1 held rectangles of S input samples, each
 *     sample the waveform's average over its own interval. Symbol j's start
 *     is placed so that output j*m + j0 is `delta` symbols after its
 *     center, on the converter's group delay.
 *   - **Eye.** From lone symbols, one in EYE_LONE: L(delta) at the on-time
 *     output and its neighbors. A lone symbol's eye peaks L^2; random
 *     data's peaks sum_n L(delta + n)^2, which no data pattern enters.
 *   - **BER.** The converter is linear and the input noise white, so an
 *     output is its noiseless value plus a Gaussian of variance
 *     s2 h'Rh for the arm h that made it. BER is the mean of
 *     Q(a y0 / sigma) over a noiseless run: no error counting, so a
 *     difference of 0.01 dB between candidates is resolved. A noisy run
 *     counted through dp_ber_test.h holds the figure to what it claims.
 *   - **Loss.** The Es/N0 less the Es/N0 at which BPSK theory gives that
 *     BER.
 *
 * Plans: sps 16, 32 and 64 at m 2 and 67.3 at m 4 (a CIC ahead), 4 at m 2
 * (a halfband), 4.004 at m 2 (nothing ahead) and 33.65 at m 1.
 *
 * Every figure is averaged over nu places of the symbol on the converter's
 * sample grid. At a whole number of samples a symbol one record holds one
 * place, and a held rectangle there carries no timing finer than a sample.
 * The place is moved by starting the terminal stage's phase `u` of one of
 * its inputs later and the stimulus `u D` input samples later, which keeps
 * `delta` and the plan. Outputs come from the per-sample control call, the
 * path RateSync and the derivative detector read.
 *
 * The second table is the seed: the timing estimator's error with main's
 * sampled arms in front of it, and with the optimum arms (whose |c y|^2 is
 * the GLRT's statistic). Main's front end is held to
 * dp_timing_est_create_matched()'s own eye.
 *
 * Asserted, the instrument:
 *   - q_0 against the converter's, and the neighbors' q_n against it too:
 *     a noiseless random-data run is sum_n a_n q_n'h at every output;
 *   - the ISI-aware arms against their own equation, formed as products
 *     with h and not as the matrix that was solved;
 *   - h'Rh against the measured output of noise alone. The counted BER sits
 *     within 2.5% of the computed one on either side, by the noise seed;
 *   - the optimum arms' lone eye at the designed position, the counted BER
 *     against the computed one, no candidate beating theory, no clipping,
 *     and the seed's anchor.
 *
 * At one output a symbol the noise-weighted arm, (m4), passes the rule
 * registered for it on #3442 before its plans (sps 16.825, 67.3, 134.6)
 * were run. Their data eyes sum every neighbor the arm reaches, held to the
 * eye derived from the tables: summed to +-3 symbols, as at m >= 2, the
 * measured eye there is wrong by 0.0016 to 0.004 symbol.
 *
 * Asserted, the result: on the plans the rule was registered over, the
 * ISI-aware arm meets it only on sps 4 (a halfband); the optimum arms'
 * data eye is within 0.002 symbol of the designed position wherever m > 1;
 * they gain 0.2 dB over the sampled arms behind a CIC at m 2; and reading
 * them at the data eye changes nothing.
 *
 * Usage:  ratesync_arm_choice [--check]
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/ber/ber_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/timing_est/timing_est_core.h"
#include "doppler/wfm/wfm_dsp.h"
#include "dp_ber_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "ratesync_model.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define ESN0_DB 4.0
#define NPHASE 1024u
#define AMP                                                                   \
  0.1 /* symbol amplitude: the noise stays under the CIC's                    \
         full scale                                      */
/* How much each figure is averaged: the full run's sizes, and the
   regression subset's, which main() takes under --check. */
static int    nu       = 256;  /* places on the grid                      */
static size_t nsym     = 1024; /* symbols a computed BER, each place      */
static size_t nsym_eye = 288;  /* symbols a lone-symbol run, each place   */
static size_t nsym_mc  = 4096; /* symbols counted, each place             */
static int    seed_n   = 1024; /* estimates a seed figure                 */
/* A data eye sums the response to one symbol over every output it reaches.
   The arm's window spans its taps over the bank samples a symbol: about 5
   symbols at m >= 2 and 10 at m 1, so the neighbors counted, and the
   spacing of the lone symbols that keeps their responses apart, follow m.
   SKIP is a multiple of both spacings. */
static int eye_lone = 8; /* one lone symbol in this many             */
static int eye_span = 3; /* neighbors counted, each side             */
#define EYE_LONE eye_lone
/* The root-raised cosine stimulus: the shape while its rows run, else a
   held rectangle. */
static double rrc_beta = 0.0;
static int    rrc_span = 0; /* 0: the rectangle */
/* symbols left at each end of a lone record: a multiple of EYE_LONE */
static size_t eye_skip = 16;
#define SKIP 16       /* symbols left for the cascade to fill            */
#define EYE_SPAN 0.08 /* delta searched, each side, symbols              */
#define EYE_STEP 0.004
#define EYE_N 41
#define EYE_FIT 10     /* grid points each side of the largest: +-0.04    */
#define LONE_TOL 0.002 /* the optimum's lone eye off the designed place   */
#define Q_TOL 2e-3     /* q_0 against the converter's, of its peak        */
#define MC_SIGMA 5.0

enum
{
  C_S,
  C_O1,
  C_O2,
  C_M,
  C_M4,
  C_N
};

static int cands = C_N; /* candidates run */

static const char *const NAME[C_N] = { "s", "o1", "o2", "m", "m4" };

typedef struct
{
  double sps;        /* input samples a symbol                       */
  size_t m;          /* outputs a symbol                             */
  int    registered; /* one of the plans the rule is read over       */
  int    isi_wins;   /* what it read: the ISI-aware arm meets it     */
  int    cic_m2;     /* a CIC ahead, two outputs a symbol            */
  int    m1_reg;     /* registered for the m 1 candidate, (m4)       */
} plan_t;

/* One bank on one converter: the plan's stages, the terminal stage holding
   these arms. */
typedef struct
{
  dp_RateConverter_state_t *rc;
  dp_resamp_state_t        *rs;
  double                   *nv; /* per arm, h'Rh                         */
  double                    gd;
} bank_t;

static dp_resamp_state_t *
terminal (const dp_RateConverter_state_t *rc)
{
  return (dp_resamp_state_t *)rc->stage_ptrs[rc->n_stages - 1];
}

static dp_RateConverter_state_t *
build (const plan_t *p, double sps, int arms)
{
  return dp_RateConverter_create_matched_scaled ((double)p->m / sps, 1,
                                                 DP_RC_PULSE_IANDD, 0.0, 1,
                                                 (double)p->m, NPHASE, arms);
}

/* r[k] = sum_n g[n] g[n + k D], k < nt: white input noise at the bank. */
static void
noise_corr (const double *g, size_t d, size_t nt, double *r)
{
  for (size_t k = 0; k < nt; k++)
    {
      double v = 0.0;
      for (long n = -(long)GOFF; n < (long)(GLEN - GOFF); n++)
        v += gat (g, n) * gat (g, n + (long)(k * d));
      r[k] = v;
    }
}

static double
quad (const double *r, const float *h, size_t nt)
{
  double v = 0.0;
  for (size_t t = 0; t < nt; t++)
    for (size_t u = 0; u < nt; u++)
      v += (double)h[t] * (double)h[u] * r[t > u ? t - u : u - t];
  return v;
}

static int
bank_init (bank_t *b, dp_RateConverter_state_t *rc, const double *g, size_t d)
{
  b->rc = rc;
  if (!rc)
    return -1;
  b->rs           = terminal (rc);
  b->gd           = dp_RateConverter_get_group_delay (rc);
  const size_t nt = b->rs->num_taps;
  if (nt > MAXT)
    return -1;
  double r[MAXT];
  noise_corr (g, d, nt, r);
  b->nv = malloc (b->rs->num_phases * sizeof *b->nv);
  if (!b->nv)
    return -1;
  for (size_t a = 0; a < b->rs->num_phases; a++)
    b->nv[a] = quad (r, b->rs->bank + a * nt, nt);
  return 0;
}

static void
bank_free (bank_t *b)
{
  free (b->nv);
  dp_RateConverter_destroy (b->rc);
}

/* ── The neighbors' pulses, and the ISI-aware arm ─────────────────────── */

typedef struct
{
  const double *g;
  size_t        d, len; /* decimation; the response's length          */
  double        cg;     /* its centroid, input samples                */
  double        bank_sps, margin;
  size_t        nt;
} place_t;

/* The pulse of the symbol `n` symbols after the arm's own, at `lag` bank
   samples, placed as rc_ml_pulse() places it. */
static void
pulse_at (const place_t *pl, double lag, double n, double *q)
{
  const double D = (double)pl->d, S = pl->bank_sps * D;
  const double tau
      = -pl->cg + 0.5 - D * (0.5 * pl->bank_sps - lag + 0.5 + pl->margin);
  const double lo = tau - 0.5 * S + n * S, hi = tau + 0.5 * S + n * S;
  for (size_t t = 0; t < pl->nt; t++)
    {
      double acc = 0.0;
      for (size_t k = 0; k < pl->len; k++)
        {
          const double x = -D * (double)t - (double)k;
          const double a = x > lo ? x : lo;
          const double b = x + 1.0 < hi ? x + 1.0 : hi;
          if (b > a)
            acc += pl->g[GOFF + k] * (b - a);
        }
      q[t] = acc;
    }
}

/* Find the whole-sample margin under which q_0 is the converter's own,
   c R u. Returns the worst difference over the arms, of the pulse's peak. */
static double
place_find (place_t *pl, const dp_resamp_state_t *u, const double *c,
            const double *r)
{
  const size_t nt = pl->nt, np = u->num_phases;
  double       best = 1e30, margin = 0.0;
  for (int mg = 0; mg <= 32; mg++)
    {
      pl->margin   = mg;
      double worst = 0.0;
      for (size_t a = 0; a < np; a += np / 16)
        {
          double q[MAXT], peak = 0.0, diff = 0.0;
          pulse_at (pl, (double)a / (double)np, 0, q);
          for (size_t t = 0; t < nt; t++)
            {
              double w = 0.0;
              for (size_t v = 0; v < nt; v++)
                w += r[t > v ? t - v : v - t] * (double)u->bank[a * nt + v];
              w *= c[a];
              diff = fmax (diff, fabs (w - q[t]));
              peak = fmax (peak, fabs (q[t]));
            }
          worst = fmax (worst, peak > 0.0 ? diff / peak : 1e30);
        }
      if (worst < best)
        {
          best   = worst;
          margin = mg;
        }
    }
  pl->margin = margin;
  return best;
}

/* Overwrite `bank` with the arms (s2 R + sum_{n != 0} q_n q_n')^-1 q_0,
   each at unit noise gain. */
static int
isi_arms (const place_t *pl, const double *r, double s2, float *bank,
          size_t np)
{
  const size_t nt  = pl->nt;
  const int    nn  = (int)((double)(nt * pl->d) / (pl->bank_sps * pl->d)) + 3;
  double      *mat = malloc (nt * nt * sizeof *mat);
  if (!mat)
    return -1;
  for (size_t a = 0; a < np; a++)
    {
      const double lag = (double)a / (double)np;
      double       h[MAXT], q[MAXT];
      for (size_t t = 0; t < nt; t++)
        for (size_t u = 0; u < nt; u++)
          mat[t * nt + u] = s2 * r[t > u ? t - u : u - t];
      for (int n = -nn; n <= nn; n++)
        {
          if (!n)
            continue;
          pulse_at (pl, lag, n, q);
          for (size_t t = 0; t < nt; t++)
            for (size_t u = 0; u < nt; u++)
              mat[t * nt + u] += q[t] * q[u];
        }
      pulse_at (pl, lag, 0, h);
      if (solve (mat, h, nt))
        {
          free (mat);
          return -1;
        }
      float f[MAXT];
      for (size_t t = 0; t < nt; t++)
        f[t] = (float)h[t];
      const double e = sqrt (quad (r, f, nt));
      for (size_t t = 0; t < nt; t++)
        bank[a * nt + t] = (float)(h[t] / e);
    }
  free (mat);
  return 0;
}

/* ── The runs ─────────────────────────────────────────────────────────── */

typedef enum
{
  DATA_RANDOM,
  DATA_LONE,
  DATA_RUN,
  DATA_NONE
} data_t;

typedef struct
{
  float          *sym;
  float _Complex *x, *y;
  uint32_t       *arm;
  size_t          nsym, n_in, n_out, cap, j0;
} run_t;

static void
run_free (run_t *w)
{
  free (w->sym);
  free (w->x);
  free (w->y);
  free (w->arm);
}

/* The place on the grid of record `i`: one in each of `nu` equal steps,
   at an uneven point within its step. Even steps alone put every place the
   same way into a converter arm (0.5 / places lands on arm boundaries),
   which loses the half arm a truncated phase is past one; a golden-ratio
   sequence alone converges so slowly at a whole sps that 256 places read
   an eye 5e-4 symbol off (it was once taken for the converter's). Records
   past `nu` go round again. */
static double
place_u (int i)
{
  const double f = (double)i * 0.6180339887498949;
  return ((double)(i % nu) + (f - floor (f))) / (double)nu;
}

/* `nsym` symbols through the bank's converter, the on-time output of symbol
   j (output j m + j0) sitting `delta` symbols after its center, at place
   `u` of the grid, `d` input samples to a terminal one. `sigma` is the
   noise's standard deviation per real input sample. With `arms` the paired
   call is used and the arm of each output kept. */
static int
run (run_t *w, const bank_t *b, const plan_t *p, double delta, int iu,
     size_t d, size_t nsym, data_t data, double sigma, int arms)
{
  const double sps = p->sps, rate = (double)p->m / sps, u = place_u (iu);
  memset (w, 0, sizeof *w);
  w->j0            = (size_t)ceil ((double)p->m * (b->gd / sps + 2.0));
  const double tau = (double)w->j0 * sps / (double)p->m - b->gd + 0.5
                     - (delta + 0.5) * sps + u * (double)d;
  w->nsym          = nsym;
  w->n_in = (size_t)(tau + (double)(nsym + 16) * sps) + (size_t)b->gd + 8;
  w->cap  = (size_t)((double)w->n_in * rate) + 64;
  w->sym  = calloc (nsym, sizeof *w->sym);
  w->x    = calloc (w->n_in, sizeof *w->x);
  w->y    = malloc (w->cap * sizeof *w->y);
  w->arm  = malloc (w->cap * sizeof *w->arm);
  if (!w->sym || !w->x || !w->y || !w->arm)
    return -1;
  uint32_t st = 0x3442u + 977u * (uint32_t)iu;
  for (size_t j = 0; j < nsym; j++)
    {
      const float a = dp_uni (&st) < 0.5 ? -1.0f : 1.0f;
      w->sym[j]     = data == DATA_RUN                  ? 1.0f
                      : data == DATA_RANDOM             ? a
                      : (j % EYE_LONE) == EYE_LONE / 2u ? a
                                                        : 0.0f;
      if (data == DATA_NONE)
        w->sym[j] = 0.0f;
    }
  for (size_t j = 0; rrc_span && j < nsym; j++)
    {
      /* point samples of the shaped symbol, about the index its center is */
      const double at   = tau + ((double)j + 0.5) * sps - 0.5;
      const double half = (double)rrc_span * sps;
      const double from = ceil (at - half);
      if (w->sym[j] == 0.0f)
        continue;
      for (size_t k = from > 0.0 ? (size_t)from : 0u;
           (double)k <= at + half && k < w->n_in; k++)
        w->x[k] += (float)(AMP * w->sym[j]
                           * dp_wfm_rrc_h (((double)k - at) / sps, rrc_beta));
    }
  for (size_t j = 0; !rrc_span && j < nsym; j++)
    {
      const double lo = tau + (double)j * sps, hi = lo + sps;
      for (size_t i = (size_t)lo; (double)i < hi && i < w->n_in; i++)
        {
          const double c0 = (double)i > lo ? (double)i : lo;
          const double c1 = (double)i + 1.0 < hi ? (double)i + 1.0 : hi;
          if (c1 > c0)
            w->x[i] += (float)(AMP * w->sym[j] * (c1 - c0));
        }
    }
  if (sigma > 0.0)
    {
      /* awgn's amplitude is the deviation of one component, as sigma is */
      dp_awgn_state_t *ng
          = dp_awgn_create (0x1d44u + (uint64_t)iu, (float)sigma);
      float _Complex *z  = malloc (w->n_in * sizeof *z);
      const int       ok = ng && z;
      if (ok)
        (void)dp_awgn_generate (ng, w->n_in, z, w->n_in);
      for (size_t i = 0; ok && i < w->n_in; i++)
        w->x[i] += z[i];
      free (z);
      dp_awgn_destroy (ng);
      if (!ok)
        return -1;
    }
  dp_RateConverter_reset (b->rc);
  b->rs->ctrl_phase = (uint32_t)(u * 4294967296.0);
  for (size_t i = 0; i < w->n_in; i++)
    {
      float _Complex y[8], dy[8];
      uint32_t     a[8];
      double       cu[8];
      const size_t k
          = arms ? dp_RateConverter_execute_ctrl_push_pair (
                       b->rc, w->x[i], 0.0, y, dy, a, cu, 8, NULL, NULL)
                 : dp_RateConverter_execute_ctrl_push (b->rc, w->x[i], 0.0, y,
                                                       8);
      for (size_t q = 0; q < k && w->n_out < w->cap; q++, w->n_out++)
        {
          w->y[w->n_out]   = y[q];
          w->arm[w->n_out] = arms ? a[q] : 0u;
          if (rrc_span && arms)
            w->y[w->n_out] *= (float)b->rc->ml_c[a[q]];
        }
    }
  return 0;
}

static double
qfunc (double x)
{
  return 0.5 * erfc (x / sqrt (2.0));
}

/* ── The eye ──────────────────────────────────────────────────────────── */

/* Vertex of a quadratic fitted over EYE_FIT grid points each side of the
   largest. */
static double
peak (const double *v)
{
  int bm = 0;
  for (int i = 1; i < EYE_N; i++)
    bm = v[i] > v[bm] ? i : bm;
  if (bm < EYE_FIT)
    bm = EYE_FIT;
  if (bm > EYE_N - 1 - EYE_FIT)
    bm = EYE_N - 1 - EYE_FIT;
  double s2 = 0, s4 = 0, y0 = 0, y1 = 0, y2 = 0;
  for (int k = -EYE_FIT; k <= EYE_FIT; k++)
    {
      const double x = k * EYE_STEP;
      s2 += x * x;
      s4 += x * x * x * x;
      y0 += v[bm + k];
      y1 += x * v[bm + k];
      y2 += x * x * v[bm + k];
    }
  const double n = 2 * EYE_FIT + 1;
  const double a = (n * y2 - s2 * y0) / (n * s4 - s2 * s2);
  return -EYE_SPAN + bm * EYE_STEP - (y1 / s2) / (2.0 * a);
}

static int
eyes (const bank_t *b, const plan_t *p, size_t d, double *lone, double *data)
{
  double vl[EYE_N], vd[EYE_N];
  for (int i = 0; i < EYE_N; i++)
    {
      vl[i] = vd[i] = 0.0;
      for (int iu = 0; iu < nu; iu++)
        {
          run_t w;
          if (run (&w, b, p, -EYE_SPAN + i * EYE_STEP, iu, d, nsym_eye,
                   DATA_LONE, 0.0, rrc_span != 0))
            return -1;
          for (size_t j = eye_skip + EYE_LONE / 2u; j + eye_skip < w.nsym;
               j += EYE_LONE)
            for (int n = -eye_span; n <= eye_span; n++)
              {
                const size_t k
                    = (size_t)((long)(j * p->m + w.j0) + (long)n * (long)p->m);
                if (k >= w.n_out)
                  continue;
                const double v = (double)crealf (w.y[k]);
                vd[i] += v * v;
                if (!n)
                  vl[i] += v * v;
              }
          run_free (&w);
        }
    }
  *lone = peak (vl);
  *data = peak (vd);
  return 0;
}

/* ── One candidate at one delta ───────────────────────────────────────── */

typedef struct
{
  double ber, loss, isi_rms, run_lone, mc, mc_sig;
} res_t;

/* `arm[iu]` is the arm sequence at place iu, and `pr` the bank the arms
   were read with. */
static int
measure (const bank_t *b, const bank_t *pr, const plan_t *p, size_t d,
         double delta, double sigma, res_t *res)
{
  double sum = 0.0, m1 = 0.0, m2 = 0.0, sa = 0.0, sl = 0.0;
  size_t c = 0;
  for (int iu = 0; iu < nu; iu++)
    {
      run_t w, ph;
      /* the arm of each output depends on neither the data nor the bank */
      if (run (&w, b, p, delta, iu, d, nsym + 2 * SKIP, DATA_RANDOM, 0.0, 0)
          || run (&ph, pr, p, delta, iu, d, nsym + 2 * SKIP, DATA_RANDOM, 0.0,
                  1))
        return -1;
      for (size_t j = SKIP; j + SKIP < w.nsym; j++)
        {
          const size_t k = j * p->m + w.j0;
          if (k >= w.n_out || k >= ph.n_out)
            break;
          /* the output per unit of its arm's noise gain */
          const double v
              = w.sym[j] * (double)crealf (w.y[k]) / sqrt (b->nv[ph.arm[k]]);
          sum += qfunc (v / sigma);
          m1 += v;
          m2 += v * v;
          c++;
        }
      run_free (&w);
      run_free (&ph);

      /* a run of one symbol against a lone one, at the same outputs */
      run_t a, l;
      if (run (&a, b, p, delta, iu, d, nsym_eye, DATA_RUN, 0.0, 0)
          || run (&l, b, p, delta, iu, d, nsym_eye, DATA_LONE, 0.0, 0))
        return -1;
      for (size_t j = SKIP + EYE_LONE / 2u; j + SKIP < l.nsym; j += EYE_LONE)
        {
          const size_t k = j * p->m + l.j0;
          if (k >= l.n_out || k >= a.n_out)
            break;
          sa += (double)crealf (a.y[k]);
          sl += l.sym[j] * (double)crealf (l.y[k]);
        }
      run_free (&a);
      run_free (&l);
    }
  if (!c)
    return -1;
  res->ber  = sum / (double)c;
  res->loss = ESN0_DB - dp_ber_esn0_db_for_ser (2, res->ber);
  m1 /= (double)c;
  m2 /= (double)c;
  res->isi_rms  = sqrt (fmax (m2 - m1 * m1, 0.0)) / m1;
  res->run_lone = sa / sl;
  return 0;
}

/* The BER counted on noisy runs through the harness. */
static int
count (const bank_t *b, const plan_t *p, size_t d, double delta, double sigma,
       res_t *res, int *clipped)
{
  dp_ber_t ber;
  dp_ber_init (&ber, 2, 1000000ul);
  for (int iu = 0; iu < nu; iu++)
    {
      run_t w;
      if (run (&w, b, p, delta, iu, d, nsym_mc, DATA_RANDOM, sigma, 0))
        return -1;
      *clipped |= dp_RateConverter_get_clipped (b->rc);
      float _Complex *on = malloc (w.nsym * sizeof *on);
      uint8_t        *tr = malloc (w.nsym * sizeof *tr);
      if (!on || !tr)
        return -1;
      size_t n = 0;
      for (; n < w.nsym && n * p->m + w.j0 < w.n_out; n++)
        {
          on[n] = w.y[n * p->m + w.j0];
          /* BPSK as mpsk_core.h maps it */
          tr[n] = w.sym[n] > 0.0f ? 0u : 1u;
        }
      (void)dp_ber_measure (&ber, on, n, tr, n, ESN0_DB, SKIP, 1, NULL);
      free (on);
      free (tr);
      run_free (&w);
    }
  const dp_ber_ci_t ci = dp_ber_ci (ber.errors, ber.symbols, 0.95);
  res->mc              = ci.p_hat;
  res->mc_sig          = ci.p_hat * ci.rel;
  dp_ber_free (&ber);
  return 0;
}

/* ── The pins on what the figures are computed from ───────────────────── */

#define NPIN 16 /* places the neighbor pin reads                  */
#define PULSE_TOL                                                             \
  5e-3                  /* predicted output against the converter's, of the   \
                           symbol's own                                    */
#define SOLVE_TOL 1e-4  /* the ISI-aware arm's own equation, relative      */
#define NOISE_TOL 0.025 /* measured output noise against h'Rh             */

static int
span_of (const place_t *pl)
{
  return (int)((double)(pl->nt * pl->d) / (pl->bank_sps * (double)pl->d)) + 3;
}

/* The neighbors against the converter: every on-time output of a noiseless
   random-data run, at the designed position, is sum_n a_{j+n} q_n'h for the
   arm h that made it. Returns the worst difference, of the symbol's own
   share; negative on a failure to run. */
static double
pulse_pin (const bank_t *b, const place_t *pl, const plan_t *p, size_t d)
{
  const int    nn = span_of (pl);
  const size_t nt = pl->nt, np = b->rs->num_phases;
  const size_t wid   = (size_t)(2 * nn + 1);
  double      *c     = malloc (np * wid * sizeof *c);
  char        *have  = calloc (np, 1);
  double       worst = 0.0;
  if (!c || !have)
    return -1.0;
  for (int iu = 0; iu < NPIN; iu++)
    {
      run_t     w, ph;
      const int at = iu * (nu / NPIN); /* across the grid */
      if (run (&w, b, p, 0.0, at, d, 256, DATA_RANDOM, 0.0, 0)
          || run (&ph, b, p, 0.0, at, d, 256, DATA_RANDOM, 0.0, 1))
        return -1.0;
      for (size_t j = SKIP + (size_t)nn; j + SKIP + (size_t)nn < w.nsym; j++)
        {
          const size_t k = j * p->m + w.j0;
          if (k >= w.n_out || k >= ph.n_out)
            break;
          const size_t a = ph.arm[k];
          if (!have[a])
            {
              for (int n = -nn; n <= nn; n++)
                {
                  double q[MAXT], v = 0.0;
                  pulse_at (pl, (double)a / (double)np, n, q);
                  for (size_t t = 0; t < nt; t++)
                    v += q[t] * (double)b->rs->bank[a * nt + t];
                  c[a * wid + (size_t)(n + nn)] = v;
                }
              have[a] = 1;
            }
          double y = 0.0;
          for (int n = -nn; n <= nn; n++)
            y += AMP * (double)w.sym[(long)j + n]
                 * c[a * wid + (size_t)(n + nn)];
          worst = fmax (worst, fabs ((double)crealf (w.y[k]) - y)
                                   / (AMP * fabs (c[a * wid + (size_t)nn])));
        }
      run_free (&w);
      run_free (&ph);
    }
  free (c);
  free (have);
  return worst;
}

/* The ISI-aware arms satisfy their own equation,
   s2 R h + sum_{n != 0} q_n (q_n'h) = lambda q_0, formed here as products
   with h and not as the matrix isi_arms() assembled. Returns the worst
   relative residual over the arms. */
static double
solve_pin (const place_t *pl, const double *r, double s2, const float *bank,
           size_t np)
{
  const int    nn    = span_of (pl);
  const size_t nt    = pl->nt;
  double       worst = 0.0;
  for (size_t a = 0; a < np; a += 7)
    {
      const double lag = (double)a / (double)np;
      const float *h   = bank + a * nt;
      double       v[MAXT], q[MAXT];
      for (size_t t = 0; t < nt; t++)
        {
          v[t] = 0.0;
          for (size_t u = 0; u < nt; u++)
            v[t] += s2 * r[t > u ? t - u : u - t] * (double)h[u];
        }
      for (int n = -nn; n <= nn; n++)
        {
          if (!n)
            continue;
          pulse_at (pl, lag, n, q);
          double qh = 0.0;
          for (size_t t = 0; t < nt; t++)
            qh += q[t] * (double)h[t];
          for (size_t t = 0; t < nt; t++)
            v[t] += q[t] * qh;
        }
      pulse_at (pl, lag, 0, q);
      double qv = 0.0, qq = 0.0, ee = 0.0, rr = 0.0;
      for (size_t t = 0; t < nt; t++)
        {
          qv += q[t] * v[t];
          qq += q[t] * q[t];
        }
      for (size_t t = 0; t < nt; t++)
        {
          const double want = qv / qq * q[t];
          ee += (v[t] - want) * (v[t] - want);
          rr += want * want;
        }
      worst = fmax (worst, sqrt (ee / rr));
    }
  return worst;
}

/* The noise the computed BER assumes: noise alone through the converter,
   each on-time output's power over sigma^2 h'Rh of its arm. 1 if the
   model is the converter's. */
static double
noise_pin (const bank_t *b, const plan_t *p, size_t d, double sigma)
{
  double sum = 0.0;
  size_t c   = 0;
  for (int iu = 0; iu < nu; iu++)
    {
      run_t w, ph;
      if (run (&w, b, p, 0.0, iu, d, nsym_mc, DATA_NONE, sigma, 0)
          || run (&ph, b, p, 0.0, iu, d, nsym_mc, DATA_NONE, 0.0, 1))
        return -1.0;
      for (size_t j = SKIP; j + SKIP < w.nsym; j++)
        {
          const size_t k = j * p->m + w.j0;
          if (k >= w.n_out || k >= ph.n_out)
            break;
          const double y = (double)crealf (w.y[k]);
          sum += y * y / (sigma * sigma * b->nv[ph.arm[k]]);
          c++;
        }
      run_free (&w);
      run_free (&ph);
    }
  return c ? sum / (double)c : -1.0;
}

/* ── The m 1 candidate ────────────────────────────────────────────────── */

#define OFF_ESN0_DB 10.0 /* the second level the same bank is read at     */
/* The library's eye against the measured one, symbols. What moves the
   measured one is where in its step each grid place falls: over 16 offsets
   of it every eye row at --check size is within 1.5e-4 of the tables', and
   this is four times that. A measurement cut at three neighbors a side
   reads 1.6e-3 short at m 1. */
#define DERIVED_TOL 6e-4

/* (m4)'s rule, as posted on #3442 before these plans were run: 0.1 dB on
   the better of (o1), (o2); its eye derivable within 0.002 symbol; and, the
   4 dB bank read at 10 dB, no worse than they are. */
static int
m1_rule (const plan_t *p, size_t d, const bank_t *const bank[],
         const double *data, const double *delta, const res_t *res)
{
  const double sigma
      = AMP * sqrt (p->sps / (2.0 * pow (10.0, OFF_ESN0_DB / 10.0)));
  double off[C_N] = { 0 };
  for (int c = C_O1; c < C_N; c++)
    {
      res_t at;
      if (c == C_M)
        continue;
      if (measure (bank[c], bank[C_O1], p, d, delta[c], sigma, &at))
        return -1;
      /* measure() states a loss against ESN0_DB */
      off[c] = OFF_ESN0_DB - (ESN0_DB - at.loss);
    }
  const double from_o  = dp_RateConverter_get_data_eye (bank[C_O1]->rc);
  const double from_m4 = dp_RateConverter_get_data_eye (bank[C_M4]->rc);
  const double gain   = fmin (res[C_O1].loss, res[C_O2].loss) - res[C_M4].loss;
  const double miss   = fabs (from_m4 - data[C_M4]);
  const double worse  = off[C_M4] - fmin (off[C_O1], off[C_O2]);
  const int    passes = gain >= 0.1 && miss <= DERIVED_TOL && worse <= 0.0;
  printf ("  m1 rule: gain %+.3f dB (bar 0.1); eye derived %+.4f, measured "
          "%+.4f (o: %+.4f, %+.4f); at %.0f dB loss o1 %.3f o2 %.3f m4 %.3f: "
          "%s\n",
          gain, from_m4, data[C_M4], from_o, data[C_O1], OFF_ESN0_DB,
          off[C_O1], off[C_O2], off[C_M4],
          passes ? "(m4) passes" : "keep (o)");
  DP_CHECK_MSG (passes, "(m4) passes the rule registered for m 1");
  return 0;
}

/* ── One plan ─────────────────────────────────────────────────────────── */

static int
run_plan (const plan_t *p)
{
  const double sps                  = p->sps;
  const size_t eye_len              = nsym_eye;
  eye_lone                          = p->m == 1 ? 16 : 8;
  eye_span                          = p->m == 1 ? 7 : 3;
  nsym_eye                          = eye_len * (size_t)eye_lone / 8u;
  int                       clipped = 0;
  dp_RateConverter_state_t *probe   = build (p, sps, DP_RC_ARM_UNIT_NOISE);
  static double             g[GLEN];
  size_t                    first = 0;
  const size_t              d     = probe ? measure_g (probe, g, &first) : 0;
  dp_RateConverter_destroy (probe);
  if (!d)
    return 1;

  bank_t bs, bo, bm, bm4;
  if (bank_init (&bs, build (p, sps, DP_RC_ARM_SAMPLED), g, d)
      || bank_init (&bo, build (p, sps, DP_RC_ARM_UNIT_NOISE), g, d)
      || bank_init (&bm, build (p, sps, DP_RC_ARM_UNIT_NOISE), g, d)
      || bank_init (&bm4, build (p, sps, DP_RC_ARM_UNIT_NOISE), g, d))
    return 1;
  dp_RateConverter_state_t *sym = build (p, sps, DP_RC_ARM_SYMBOL);
  if (!sym || !sym->ml_c || bo.rs->num_phases != NPHASE)
    return 1;

  /* where the converter puts a pulse in an arm's window */
  place_t pl  = { 0 };
  pl.g        = g;
  pl.d        = d;
  pl.nt       = bo.rs->num_taps;
  pl.bank_sps = dp_RateConverter_get_bank_sps (bo.rc);
  double sg = 0.0, skg = 0.0;
  for (long n = 0; n < (long)(GLEN - GOFF); n++)
    if (fabs (gat (g, n)) > 1e-12)
      {
        sg += gat (g, n);
        skg += (double)n * gat (g, n);
        pl.len = (size_t)n + 1;
      }
  pl.cg = skg / sg;
  double r[MAXT];
  noise_corr (g, d, pl.nt, r);
  const double qerr = place_find (&pl, bo.rs, sym->ml_c, r);

  /* Es = AMP^2 sps, N0 = 2 sigma^2 for the real input sample */
  const double esn0  = pow (10.0, ESN0_DB / 10.0);
  const double sigma = AMP * sqrt (sps / (2.0 * esn0));
  const double s2    = (sigma / AMP) * (sigma / AMP);
  /* isi_arms() overwrites the arms, so only in a bank the stage owns: the
     built-in one is shared by every default resampler. */
  if (!bm.rs->bank_own || !bm4.rs->bank_own
      || isi_arms (&pl, r, 1.0, bm.rs->bank_own, NPHASE)
      || isi_arms (&pl, r, s2, bm4.rs->bank_own, NPHASE))
    return 1;
  for (size_t a = 0; a < NPHASE; a++)
    {
      bm.nv[a]  = quad (r, bm.rs->bank + a * pl.nt, pl.nt);
      bm4.nv[a] = quad (r, bm4.rs->bank + a * pl.nt, pl.nt);
    }

  const bank_t *bank[C_N] = { &bs, &bo, &bo, &bm, &bm4 };
  double        lone[C_N], data[C_N], delta[C_N];
  res_t         res[C_N];
  /* At a whole sps behind a halfband the places alone set where the symbol
     meets the grid, and 64 of them leave the eye -5e-4..+2e-4 from the
     tables' over the places' offsets: 256 there, whatever the run's
     size. */
  const int run_nu = nu;
  if (p->sps == 4.0)
    nu = 256;
  for (int c = 0; c < cands; c++)
    {
      if (c == C_O2)
        {
          lone[c] = lone[C_O1];
          data[c] = data[C_O1];
        }
      else if (eyes (bank[c], p, d, &lone[c], &data[c]))
        return 1;
      delta[c] = c == C_O1 ? 0.0 : data[c];
    }
  nu = run_nu;

  printf ("\nsps %.3f, m %zu: D %zu, %.3f bank samples a symbol, %zu taps, "
          "margin %.0f; q_0 within %.1e of the converter's\n",
          sps, p->m, d, pl.bank_sps, pl.nt, pl.margin, qerr);
  printf ("  stages:");
  for (size_t i = 0; i < dp_RateConverter_num_stages (bo.rc); i++)
    printf (" %s", dp_RateConverter_stages_value (bo.rc, i));
  printf ("\n");
  printf ("  %-3s %9s %9s %9s %8s %8s %8s %9s %9s\n", "arm", "lone eye",
          "data eye", "held at", "BER", "loss dB", "ISI rms", "run/lone",
          "counted");
  for (int c = 0; c < cands; c++)
    {
      const bank_t *at = bank[c];
      if (measure (at, &bo, p, d, delta[c], sigma, &res[c]))
        return 1;
      if (count (at, p, d, delta[c], sigma, &res[c], &clipped))
        return 1;
      printf ("  %-3s %+9.4f %+9.4f %+9.4f %8.5f %8.3f %8.4f %9.4f %9.5f\n",
              NAME[c], lone[c], data[c], delta[c], res[c].ber, res[c].loss,
              res[c].isi_rms, res[c].run_lone, res[c].mc);
      char msg[96];
      snprintf (msg, sizeof msg, "sps %.3f %s: counted against computed BER",
                sps, NAME[c]);
      DP_CHECK_MSG (fabs (res[c].mc - res[c].ber) <= MC_SIGMA * res[c].mc_sig,
                    msg);
      snprintf (msg, sizeof msg, "sps %.3f %s: no loss below theory's", sps,
                NAME[c]);
      DP_CHECK_MSG (res[c].loss > -0.02, msg);
    }
  /* the rule, as fixed on the issue before the run */
  for (int c = C_M; c < cands; c++)
    {
      const double gain = fmin (res[C_O1].loss, res[C_O2].loss) - res[c].loss;
      const int    pull = fabs (data[c]) < 0.002 && fabs (data[C_O1]) >= 0.002;
      printf ("  rule (%s): %+.3f dB on the better of o1, o2; pull %+.4f "
              "against %+.4f: %s\n",
              NAME[c], gain, data[c], data[C_O1],
              gain >= 0.1 || pull ? "the ISI-aware arm" : "keep the optimum");
    }
  if (p->m1_reg && cands == C_N && m1_rule (p, d, bank, data, delta, res))
    return 1;
  /* the library's eye from the tables, held to the one measured through
     the converter */
  const double tables = dp_RateConverter_get_data_eye (bo.rc);
  printf ("  eye of (o) from the tables %+.5f, measured %+.5f\n", tables,
          data[C_O1]);
  DP_CHECK_MSG (fabs (tables - data[C_O1]) <= DERIVED_TOL,
                "the tables' eye is the measured one");
  nsym_eye = eye_len;
  /* the instrument */
  const double q_pin = pulse_pin (&bo, &pl, p, d);
  const double m_pin = solve_pin (&pl, r, 1.0, bm.rs->bank, NPHASE);
  const double m4_pin
      = cands > C_M4 ? solve_pin (&pl, r, s2, bm4.rs->bank, NPHASE) : 0.0;
  const double nz_o = noise_pin (&bo, p, d, sigma);
  const double nz_s = noise_pin (&bs, p, d, sigma);
  printf ("  pins: neighbors %.1e of the symbol; ISI arm's equation %.1e "
          "(m4 %.1e); measured noise / h'Rh %.4f (sampled %.4f)\n",
          q_pin, m_pin, m4_pin, nz_o, nz_s);
  DP_CHECK_MSG (q_pin >= 0.0 && q_pin <= PULSE_TOL,
                "the neighbors' pulses are the converter's");
  DP_CHECK_MSG (m_pin <= SOLVE_TOL && m4_pin <= SOLVE_TOL,
                "the ISI-aware arms satisfy their own equation");
  DP_CHECK_MSG (fabs (nz_o - 1.0) <= NOISE_TOL
                    && fabs (nz_s - 1.0) <= NOISE_TOL,
                "the output's noise is h'Rh");
  DP_CHECK_MSG (qerr <= Q_TOL, "q_0 is the converter's own pulse");
  DP_CHECK_MSG (fabs (lone[C_O1]) <= LONE_TOL,
                "the optimum arms' lone eye is the designed position");
  DP_CHECK_MSG (!clipped, "the stimulus stays under the CIC's full scale");
  /* the result */
  const double best = fmin (res[C_O1].loss, res[C_O2].loss);
  const int wins = best - res[C_M].loss >= 0.1
                   || (fabs (data[C_M]) < 0.002 && fabs (data[C_O1]) >= 0.002);
  if (p->registered)
    DP_CHECK_MSG (wins == p->isi_wins,
                  "the ISI-aware arm meets the rule where it did");
  if (p->m > 1)
    DP_CHECK_MSG (fabs (data[C_O1]) < 0.002,
                  "the optimum arms' data eye is the designed position");
  if (p->cic_m2)
    DP_CHECK_MSG (res[C_S].loss - res[C_O1].loss >= 0.2,
                  "the optimum arms gain over the sampled ones");
  DP_CHECK_MSG (fabs (res[C_O2].loss - res[C_O1].loss) <= 0.01,
                "the data eye reads as the designed position does");

  dp_RateConverter_destroy (sym);
  bank_free (&bs);
  bank_free (&bo);
  bank_free (&bm);
  bank_free (&bm4);
  return 0;
}

/* ── The identity, on few arms ────────────────────────────────────────── */

/* A detector locks `get_group_delay() + data_eye * S` input samples after
   a symbol's center. Held through the converter on 64 arms, where half an
   arm, 0.5 / (64 bank_sps) symbol, is not negligible: the eyes below are
   measured against the group delay's instant, with the terminal phase
   visiting the arms evenly. */
static int
arms_row (double sps, size_t m, size_t np)
{
  bank_t b = { 0 };
  b.rc     = dp_RateConverter_create_matched_scaled (
      (double)m / sps, 1, DP_RC_PULSE_IANDD, 0.0, 1, (double)m, np,
      DP_RC_ARM_UNIT_NOISE);
  if (!b.rc)
    return -1;
  b.rs            = terminal (b.rc);
  b.gd            = dp_RateConverter_get_group_delay (b.rc);
  const plan_t pl = { sps, m, 0, 0, 0, 0 };
  const size_t d
      = (size_t)llround (sps / dp_RateConverter_get_bank_sps (b.rc));
  const size_t keep = nsym_eye;
  eye_lone          = m == 1 ? 16 : 8;
  eye_span          = m == 1 ? 7 : 3;
  nsym_eye          = keep * (size_t)eye_lone / 8u;
  double lone = 0.0, data = 0.0;
  /* 256 places whatever the run's size: at 64 the one output a symbol
     row's gap spans -6e-4..+6e-4 over the places' offsets, at 256
     -1.5e-4..+1.2e-4 */
  const int keep_nu = nu;
  nu                = 256;
  const int bad     = eyes (&b, &pl, d, &lone, &data);
  nsym_eye          = keep;
  nu                = keep_nu;
  if (bad)
    return -1;
  const double t = dp_RateConverter_get_data_eye (b.rc);
  printf ("%zu arms, sps %.3f m %zu: data eye %+.5f from the tables, %+.5f "
          "measured; half an arm is %.5f\n",
          np, sps, m, t, data,
          0.5 / ((double)np * dp_RateConverter_get_bank_sps (b.rc)));
  DP_CHECK_MSG (fabs (t - data) <= DERIVED_TOL,
                "group delay plus the eye is where the power peaks");
  dp_RateConverter_destroy (b.rc);
  return 0;
}

/* ── The root-raised cosine's eyes ────────────────────────────────────── */

typedef struct
{
  double sps;
  size_t m;
  double beta;
  int    span;
} rrc_plan_t;

/* The library's eyes against those measured through the converter, on the
   shaped stimulus. The pulse reaches `span` symbols each side and the arm
   as many again, so the neighbors counted and the lone symbols' spacing
   follow the span. */
static int
rrc_row (const rrc_plan_t *p)
{
  bank_t b = { 0 };
  b.rc     = dp_RateConverter_create_matched_scaled (
      (double)p->m / p->sps, 1, DP_RC_PULSE_RRC, p->beta, (size_t)p->span,
      (double)p->m, NPHASE, DP_RC_ARM_UNIT_NOISE);
  if (!b.rc)
    return -1;
  b.rs            = terminal (b.rc);
  b.gd            = dp_RateConverter_get_group_delay (b.rc);
  const plan_t pl = { p->sps, p->m, 0, 0, 0, 0 };
  const size_t d
      = (size_t)llround (p->sps / dp_RateConverter_get_bank_sps (b.rc));
  const size_t keep_eye = nsym_eye;
  rrc_beta              = p->beta;
  rrc_span              = p->span;
  eye_span              = 2 * p->span + 2;
  eye_lone              = 2 * eye_span + 2;
  eye_skip              = (size_t)eye_lone;
  nsym_eye              = 6u * (size_t)eye_lone;
  double    lone = 0.0, data = 0.0;
  const int bad = eyes (&b, &pl, d, &lone, &data);
  rrc_span      = 0;
  nsym_eye      = keep_eye;
  eye_skip      = 16;
  if (bad)
    return -1;
  const double t_data = dp_RateConverter_get_data_eye (b.rc);
  const double t_lone = dp_RateConverter_get_lone_eye (b.rc);
  printf ("rrc sps %.3f m %zu beta %.2f span %d: data eye %+.5f from the "
          "tables, %+.5f measured; lone %+.5f, %+.5f\n",
          p->sps, p->m, p->beta, p->span, t_data, data, t_lone, lone);
  fflush (stdout);
  DP_CHECK_MSG (
      fabs (t_data - data) <= DERIVED_TOL,
      "the tables' data eye is the measured one, root-raised cosine");
  DP_CHECK_MSG (
      fabs (t_lone - lone) <= DERIVED_TOL,
      "the tables' lone eye is the measured one, root-raised cosine");
  dp_RateConverter_destroy (b.rc);
  return 0;
}

/* ── The seed ─────────────────────────────────────────────────────────── */

#define SEED_L 128       /* symbols an estimate reads                     */
#define SEED_ANCHOR 1e-6 /* samples: main's front end is the estimator's  */
#define SEED_MEAN 0.01   /* symbols: the estimate is not offset           */

/* The timing estimate's error, mean and rms in symbols, with the arms of
   `arms` in front of it at DP_TIMING_EST_MATCHED_SPS outputs a symbol, as the
   matched flavor builds its front end. Each estimate is a fresh noisy record
   at its own place on the grid and its own timing. With `anchor`, one record
   is also given to dp_timing_est_create_matched() and the two eyes are
   compared. */
static int
seed_row (double sps, int arms, double sigma, double *mean, double *rms,
          double *anchor)
{
  const plan_t p = { sps, (size_t)DP_TIMING_EST_MATCHED_SPS, 0, 0, 0, 0 };
  bank_t       b = { 0 };
  b.rc           = dp_RateConverter_create_matched_scaled (
      DP_TIMING_EST_MATCHED_SPS / sps, 1, DP_RC_PULSE_IANDD, 0.0, 1,
      DP_TIMING_EST_MATCHED_SPS, DP_TIMING_EST_MATCHED_PHASES, arms);
  dp_timing_est_state_t *te = dp_timing_est_create (DP_TIMING_EST_MATCHED_SPS);
  if (!b.rc || !te)
    return -1;
  b.rs              = terminal (b.rc);
  b.gd              = dp_RateConverter_get_group_delay (b.rc);
  const double rate = DP_TIMING_EST_MATCHED_SPS / sps;
  const size_t lead
      = (size_t)ceil ((double)dp_RateConverter_get_memory (b.rc) * rate) + 1;
  const size_t n_est = (size_t)(SEED_L * DP_TIMING_EST_MATCHED_SPS);
  const size_t d     = (size_t)llround (sps / b.rc->bank_sps);
  const size_t n_rec = SEED_L + lead / (size_t)DP_TIMING_EST_MATCHED_SPS + 32;
  double       m1 = 0.0, m2 = 0.0;
  for (int i = 0; i < seed_n; i++)
    {
      /* the on-time offset, anywhere in a symbol */
      const double delta = place_u (i + 17) - 0.5;
      run_t        w;
      if (run (&w, &b, &p, delta, i, d, n_rec, DATA_RANDOM, sigma, 0)
          || w.n_out < lead + n_est)
        return -1;
      dp_timing_est_reset (te);
      const dp_timing_estimate_t e
          = dp_timing_est_estimate (te, w.y + lead, n_est);
      /* output k reads input k / rate - gd + u d, u the place the terminal
         phase was started at; a symbol's center, as an input index, is
         output j0's less delta symbols */
      const double shift = place_u (i) * (double)d;
      const double truth = (double)w.j0 / rate - b.gd + shift - delta * sps;
      const double at    = ((double)lead + e.eye) / rate - b.gd + shift;
      const double err   = (at - truth) / sps;
      const double wr    = err - floor (err + 0.5);
      m1 += wr;
      m2 += wr * wr;
      if (anchor && i == 0)
        {
          dp_timing_est_state_t *mt
              = dp_timing_est_create_matched (sps, DP_RC_PULSE_IANDD, 0.0, 1);
          if (!mt)
            return -1;
          dp_RateConverter_reset (b.rc);
          const size_t n
              = dp_RateConverter_execute (b.rc, w.x, w.n_in, w.y, w.cap);
          dp_timing_est_reset (te);
          const dp_timing_estimate_t mine
              = dp_timing_est_estimate (te, w.y + lead, n - lead);
          const dp_timing_estimate_t theirs
              = dp_timing_est_estimate (mt, w.x, w.n_in);
          *anchor
              = fabs (((double)lead + mine.eye) / rate - b.gd - theirs.eye);
          dp_timing_est_destroy (mt);
        }
      run_free (&w);
    }
  *mean = m1 / seed_n;
  *rms  = sqrt (m2 / seed_n);
  dp_timing_est_destroy (te);
  dp_RateConverter_destroy (b.rc);
  return 0;
}

static int
seed_table (void)
{
  static const double sps_l[] = { 16.0, 32.0, 64.0, 67.3, 4.0, 4.004, 33.65 };
  const double        esn0    = pow (10.0, ESN0_DB / 10.0);
  printf ("\nthe seed: the estimate's error over %d symbols, %d estimates, "
          "in symbols\n",
          SEED_L, seed_n);
  printf ("  %-7s %22s %22s %9s\n", "sps", "main's arms mean, rms",
          "optimum arms mean, rms", "anchor");
  for (size_t i = 0; i < sizeof sps_l / sizeof *sps_l; i++)
    {
      const double sps   = sps_l[i];
      const double sigma = AMP * sqrt (sps / (2.0 * esn0));
      double       ms, rs, mo, ro, anchor = 1e30;
      DP_REQUIRE (
          !seed_row (sps, DP_RC_ARM_SAMPLED, sigma, &ms, &rs, &anchor));
      DP_REQUIRE (
          !seed_row (sps, DP_RC_ARM_UNIT_NOISE, sigma, &mo, &ro, NULL));
      printf ("  %-7.3f     %+.5f %.5f       %+.5f %.5f %9.1e\n", sps, ms, rs,
              mo, ro, anchor);
      DP_CHECK_MSG (anchor <= SEED_ANCHOR,
                    "main's front end is the estimator's own");
      DP_CHECK_MSG (fabs (ms) <= SEED_MEAN && fabs (mo) <= SEED_MEAN,
                    "the seed's mean error is none");
    }
  return 0;
}

int
main (int argc, char **argv)
{
  if (argc > 1 && strcmp (argv[1], "--check") == 0)
    {
      nu       = 64;
      nsym_eye = 112;
      nsym     = 768;
      cands    = C_M4; /* (m4) is asserted at m 1 alone */
      nsym_mc  = 1024;
      seed_n   = 64;
    }
  /* sps, m; registered, the ISI-aware arm wins there; a CIC at m 2 */
  static const plan_t plans[] = {
    { 16.0, 2, 1, 0, 1, 0 },  { 32.0, 2, 1, 0, 1, 0 },
    { 64.0, 2, 1, 0, 1, 0 },  { 67.3, 4, 1, 0, 0, 0 },
    { 4.0, 2, 1, 1, 0, 0 },   { 4.004, 2, 0, 0, 0, 0 },
    { 33.65, 1, 0, 0, 0, 0 }, { 16.825, 1, 0, 0, 0, 1 },
    { 67.3, 1, 0, 0, 0, 1 },  { 134.6, 1, 0, 0, 0, 1 },
  };
  printf ("Es/N0 %.1f dB, BPSK held rectangle; eyes and delta in symbols\n",
          ESN0_DB);
  /* --check leaves (m4) out, and the m 1 plans it is registered over, but
     for the first of them, which holds the rule's verdict */
  const int subset = cands;
  int       held   = 0;
  for (size_t i = 0; i < sizeof plans / sizeof *plans; i++)
    {
      const int m1 = plans[i].m1_reg;
      if (m1 && subset != C_N && held++)
        continue;
      cands = m1 ? C_N : subset;
      DP_REQUIRE (!run_plan (&plans[i]));
    }
  DP_REQUIRE (!seed_table ());
  DP_REQUIRE (!arms_row (16.0, 2, 64));
  DP_REQUIRE (!arms_row (33.65, 1, 64));
  /* the first three are --check's: a halfband, a CIC, and a CIC with a
     fractional terminal stage */
  static const rrc_plan_t shaped[] = {
    { 4.0, 2, 0.35, 8 },   { 16.0, 2, 0.35, 4 }, { 67.3, 4, 0.35, 8 },
    { 4.004, 2, 0.35, 8 }, { 16.0, 2, 0.35, 8 }, { 16.0, 2, 0.2, 8 },
    { 33.65, 1, 0.35, 8 },
  };
  const size_t n_shaped = subset == C_N ? sizeof shaped / sizeof *shaped : 3u;
  for (size_t i = 0; i < n_shaped; i++)
    DP_REQUIRE (!rrc_row (&shaped[i]));
  DP_TEST_END ("validate_ratesync_arm_choice");
}

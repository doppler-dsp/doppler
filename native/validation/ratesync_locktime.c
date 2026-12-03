/**
 * @file ratesync_locktime.c
 * @brief RateSync's lock time under a clock-rate offset: characterization.
 *
 * A CHARACTERIZATION program, not a check: it has no add_test, no budget row
 * and asserts nothing about a lock time. What it measures, and how each
 * number is defined, is the reviewed lock-time plan (v3.2), written before
 * any run.
 *
 * Stage 1 (this file's `--pair` and `--time`): the rate-offset mode is proved
 * before any draw is counted.
 *
 *  --pair  The clock-sign pair check at -2500 and +2500 ppm (df = -/+ 0.5 bn
 *          at bn 0.005), noiseless, both detectors. The right clock sign
 *          must leave the late-run error with no ramp; a scorer built on the
 *          wrong sign must show the ramp 2 df a symbol. The existing pair
 *          check (timing_loop_noise.c) proves the sign at 1 ppm only.
 *  --time N  N discarded draws of the 4 dB rectangle with the acquisition on,
 *          to measure the seconds one draw costs. Nothing it prints is a
 *          lock time.
 *
 * Usage:  validate_ratesync_locktime --pair | --time N
 */
#include "doppler/dp_complex.h"
#include "doppler/ratesync/ratesync_core.h"
#include "doppler/symsync/symsync_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "dp_tx_test.h"
#include "ratesync/ratesync_front_test.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The MVP setting (the 4 dB harness's own): rectangle, 8 samples a symbol
   from 64 per symbol averaged by 8, eight arms. */
#define LT_SPS 8.0
#define LT_U 64u
#define LT_D 8u
#define LT_M 8u
#define LT_BN 0.005
#define LT_ACQ 128u
#define LT_QUALITY 0.100306 /* timing_loop_noise.c's P4_QUALITY */
#define LT_ESN0_DB 4.0
/* One record: 12 / bn symbols, plus the first outputs a start skips. */
#define LT_RECORD 2400u
#define LT_OVER 20u

typedef struct
{
  int      det;
  int      noisy;
  double   esn0_db;
  uint64_t data, noise;
  double   ppm; /* the clock offset, df * 1e6                  */
  size_t   pad, o;
  int      acq; /* 1: the 128-symbol estimator start as shipped */
  size_t   nsym;
  int      seeded;    /* 1: start at the eye, already locked: a band record */
  int      rrc;       /* 1: the root-raised cosine at sps 4, m 2, noiseless */
  double   tau;       /* RRC: the start, symbols, a multiple of 1/4         */
  uint32_t mls;       /* RRC: the stimulus' MLS phase                       */
  int      want_ctrl; /* 1: also record the loop filter output (ctrl_now) */
  dp_ratesync_state_t *reuse; /* non-NULL: run on this loop (rs_run reuse) */
} lt_cfg_t;

typedef struct
{
  int      ran;
  size_t   n;
  rs_rec_t r;
  double   cmax; /* the largest |control| any symbol saw */
} lt_out_t;

static void
lt_free (lt_out_t *o)
{
  free (o->r.e);
  free (o->r.pos);
  free (o->r.sym);
  free (o->r.dec);
  free (o->r.truth);
  free (o->r.state);
  free (o->r.valid);
  free (o->r.ctrl);
  free (o->r.ctrl_now);
  free (o->r.lflag);
  free (o->r.es);
  free (o->r.sent);
}

/* The stimulus' output buffer has a fixed 64 samples of slack past
   pad + total / front_d (ratesync_front_test.h); a clock period longer than
   the nominal by |ppm| makes the channel emit about total |ppm| 1e-6 more.
   Past 64 the stimulus fails and rs_run() returns 0 (a latent defect of that
   header, filed). A record that would pass it is not run: the draws print it
   as "record limit" (last = -3) and the report counts it. 1 sample of
   margin. */
#define LT_SLACK 64.0
static int
lt_slack_ok (const lt_cfg_t *c, size_t want)
{
  const double total = (double)(want + 40u) * (double)LT_U;
  const double extra = total / (double)LT_D * fabs (c->ppm) * 1e-6 / 0.99;
  return c->rrc || extra + 1.0 < LT_SLACK;
}

/* One draw, run through rs_run() as the 4 dB harness runs it. 0 when it
   cannot be run as asked. */
static int
lt_run (const lt_cfg_t *c, lt_out_t *o)
{
  const size_t want = c->nsym + LT_OVER;
  memset (o, 0, sizeof *o);
  if (!lt_slack_ok (c, want))
    return 0; /* the draws print this as the record limit, never abort */
  rs_run_t q    = { 0 };
  q.pulse       = c->rrc ? RATESYNC_PULSE_RRC : RATESYNC_PULSE_IANDD;
  q.sps         = c->rrc ? 4.0 : LT_SPS;
  q.m           = c->rrc ? 2u : LT_M;
  q.bn          = LT_BN;
  q.detector    = c->det;
  q.seeded      = c->seeded;
  q.reuse       = c->reuse;
  q.acq_symbols = c->acq ? LT_ACQ : 0u;
  q.acq_quality = c->acq ? LT_QUALITY : 0.0;
  if (c->rrc)
    {
      /* dp_tx_make(): its data is ONE 15-bit MLS, so draws from different
         seeds are shifts of the same 32767 symbols and overlap. Noiseless,
         df 0, whole samples only. */
      q.tau  = c->tau;
      q.seed = c->mls;
    }
  else
    {
      q.noisy      = c->noisy;
      q.esn0_db    = c->esn0_db;
      q.indep      = c->data;
      q.noise_seed = c->noise;
      q.source     = 2;
      q.make       = rs_front_stimulus;
      q.front_u    = LT_U;
      q.front_d    = LT_D;
      q.front_o    = c->o;
      q.pad        = c->pad;
      q.clock_ppm  = c->ppm;
      q.last       = c->nsym - 1u;
    }
  o->r.e     = (double *)malloc (want * sizeof *o->r.e);
  o->r.pos   = (double *)malloc (want * sizeof *o->r.pos);
  o->r.sym   = (long *)malloc (want * sizeof *o->r.sym);
  o->r.dec   = (signed char *)malloc (want);
  o->r.truth = (signed char *)malloc (want);
  o->r.state = (unsigned char *)malloc (want);
  o->r.valid = (unsigned char *)malloc (want);
  o->r.ctrl  = (double *)malloc (want * sizeof *o->r.ctrl);
  if (c->want_ctrl)
    {
      o->r.ctrl_now = (double *)malloc (want * sizeof *o->r.ctrl_now);
      o->r.lflag    = (unsigned char *)malloc (want);
    }
  o->r.es   = (double *)malloc ((want + 40u) * sizeof *o->r.es);
  o->r.sent = (signed char *)malloc (want + 40u);
  if (!o->r.e || !o->r.pos || !o->r.sym || !o->r.dec || !o->r.truth
      || !o->r.state || !o->r.valid || !o->r.ctrl || !o->r.es || !o->r.sent
      || (c->want_ctrl && (!o->r.ctrl_now || !o->r.lflag)))
    {
      lt_free (o);
      return 0;
    }
  o->ran = rs_run (&q, want, &o->r);
  o->n   = o->ran ? want : 0;
  for (size_t i = 0; i < o->n; i++)
    if (!(fabs (o->r.ctrl[i]) <= o->cmax))
      o->cmax = isnan (o->cmax) ? o->cmax : fabs (o->r.ctrl[i]);
  return 1;
}

/* Least-squares slope of y against the index over [a, b). */
static double
lt_slope (const double *y, size_t a, size_t b)
{
  const double n  = (double)(b - a);
  double       sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
  for (size_t i = a; i < b; i++)
    {
      const double x = (double)i;
      sx += x;
      sy += y[i];
      sxx += x * x;
      sxy += x * y[i];
    }
  return (n * sxy - sx * sy) / (n * sxx - sx * sx);
}

/* The pair check, one detector, one sign of df. The right clock sign leaves
   the late half of the error with no ramp. A scorer that takes the clock as
   the other sign reads the stream's symbols at the wrong period: its error
   is the right one less 2 df a symbol (timing_loop_noise.c does the same to
   its positions). Bounds are fractions of that ramp, not fitted. */
static void
pair (int det, double ppm, int asserted)
{
  lt_cfg_t c = { 0 };
  c.det      = det;
  c.data     = 20250101u;
  c.ppm      = ppm;
  c.nsym     = LT_RECORD;
  lt_out_t  o;
  const int ok = lt_run (&c, &o);
  DP_CHECK (ok && o.ran);
  if (!ok || !o.ran)
    {
      if (ok)
        lt_free (&o);
      return;
    }
  const double df    = ppm * 1e-6;
  const size_t half  = o.n / 2;
  double      *wrong = (double *)malloc (o.n * sizeof *wrong);
  DP_CHECK (wrong != NULL);
  for (size_t i = 0; wrong && i < o.n; i++)
    {
      /* the position the other sign's period puts this output at, less its
         symbol */
      const double pw = o.r.pos[i] * (1.0 - ppm * 1e-6) / (1.0 + ppm * 1e-6);
      wrong[i]        = pw - (double)o.r.sym[i];
    }
  const double s_right = lt_slope (o.r.e, half, o.n);
  const double s_wrong = wrong ? lt_slope (wrong, half, o.n) : 0.0;
  const double ramp    = 2.0 * df;
  printf ("pair det %d ppm %+.0f: late-run slope right sign %+.3e, wrong "
          "sign %+.3e, the ramp 2df %+.3e; peak |ctrl| %.4g\n",
          det, ppm, s_right, s_wrong, ramp, o.cmax);
  /* The right sign leaves a twentieth of the ramp or less; the wrong sign
     shows nine tenths of it or more. */
  if (asserted)
    {
      DP_CHECK (fabs (s_right) <= 0.05 * fabs (ramp));
      DP_CHECK (fabs (s_wrong - (-ramp)) <= 0.1 * fabs (ramp)
                || fabs (s_wrong - ramp) <= 0.1 * fabs (ramp));
    }
  free (wrong);
  lt_free (&o);
}

/* N discarded 4 dB draws, acquisition on, from the reserved-free seeds
   used for nothing else; the seconds one costs. */
static void
timing (long n)
{
  struct timespec t0, t1;
  DP_CHECK (clock_gettime (CLOCK_MONOTONIC, &t0) == 0);
  long ran = 0;
  for (long k = 0; k < n; k++)
    {
      lt_cfg_t c = { 0 };
      c.det      = RATESYNC_TED_DERIVATIVE;
      c.noisy    = 1;
      c.esn0_db  = LT_ESN0_DB;
      c.data     = 7000000u + 3u * (uint64_t)k;
      c.noise    = 7000000u + 3u * (uint64_t)k + 1u;
      c.ppm      = 1250.0;
      c.pad      = (size_t)(k % 8);
      c.o        = (size_t)((k / 8) % 8);
      c.acq      = 1;
      c.nsym     = LT_RECORD;
      lt_out_t o;
      if (lt_run (&c, &o))
        {
          ran += o.ran;
          lt_free (&o);
        }
    }
  DP_CHECK (clock_gettime (CLOCK_MONOTONIC, &t1) == 0);
  const double s = (double)(t1.tv_sec - t0.tv_sec)
                   + 1e-9 * (double)(t1.tv_nsec - t0.tv_nsec);
  printf ("time: %ld of %ld draws ran, %.3f s, %.4f s a draw (discarded)\n",
          ran, n, s, n ? s / (double)n : 0.0);
  DP_CHECK (ran == n);
}

/* ---- the characterization runs ------------------------------------------ */

#define LT_W 200u        /* the smoothing window, 1 / bn symbols */
#define LT_D_SETTLE LT_W /* the dwell that makes a settle: W outputs */
#define LT_SETS 6
#define LT_ROWS 58

typedef struct
{
  const char *name;
  int         rrc, det, noisy;
} lt_set_t;

static const lt_set_t lt_set[LT_SETS] = {
  { "rect-gardner-clean", 0, RATESYNC_TED_GARDNER, 0 },
  { "rect-gardner-4dB", 0, RATESYNC_TED_GARDNER, 1 },
  { "rect-deriv-clean", 0, RATESYNC_TED_DERIVATIVE, 0 },
  { "rect-deriv-4dB", 0, RATESYNC_TED_DERIVATIVE, 1 },
  { "rrc-gardner-clean", 1, RATESYNC_TED_GARDNER, 0 },
  { "rrc-deriv-clean", 1, RATESYNC_TED_DERIVATIVE, 0 },
};

/* df in units of bn, by index: 0, +-0.1, +-0.25, +-0.5 */
static const double lt_df[7] = { 0.0, 0.1, -0.1, 0.25, -0.25, 0.5, -0.5 };

/* Row r: 56 rectangle rows (4 sets x acquisition off/on x 7 offsets), then
   the two RRC rows at df 0. */
static void
lt_row (int r, int *set, int *acq, int *dfi)
{
  if (r < 56)
    {
      *set = r / 14;
      *acq = (r % 14) / 7;
      *dfi = r % 7;
    }
  else
    {
      *set = 4 + (r - 56);
      *acq = 0;
      *dfi = 0;
    }
}

/* The seed rule, written down before any run (README.md beside the data):
   a draw's data seed is DRAW0 + 3 (row N + k), its noise seed one more, its
   offset seed two more; the band sets and the steady state have their own
   disjoint ranges. None is in 1730600001 .. 1730600400. */
#define LT_N_PER_ROW 10000u
#define LT_DRAW0 2000000000ull
#define LT_STEADY0 3000000000ull
#define LT_S1_0 5000000000ull
#define LT_S2_0 6000000000ull
/* The re-registered S2 (plan v3.3): its records start on the draws' grid and
   draw df and acquisition like a draw does. */
#define LT_S2B_0 7000000000ull
/* Development probes only (--probe): above every counted stage's span. */
#define LT_PROBE_0 7006300000ull
#define LT_PER_SET 300000ull

static uint64_t
lt_mix (uint64_t x)
{
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}

/* The start offset of draw (row, k): on a 64-point grid of 1/64 symbol over
   one symbol (rectangle), 4 points of 1/4 (RRC), with the grid point
   returned; `start` is that point wrapped to [-0.5, 0.5), -0.5 included. */
static void
lt_start (const lt_set_t *s, uint64_t offs, int *g, double *start, lt_cfg_t *c)
{
  const int pts  = s->rrc ? 4 : 64;
  *g             = (int)(lt_mix (offs) % (uint64_t)pts);
  const double f = (double)*g / (double)pts;
  *start         = f < 0.5 ? f : f - 1.0;
  if (s->rrc)
    c->tau = f;
  else
    {
      c->pad = (size_t)(*g / 8);
      c->o   = (size_t)(*g % 8);
    }
}

/* The eye a record settled on (plan v3.4): the whole symbol nearest the mean
   of (e - steady) over its last W outputs; *resid is how far that mean is
   from that eye. The scorer takes k off the whole unwrapped record. Never
   wrapped sample by sample: a mod-1 wrap near +-0.5 would corrupt the
   centered mean. */
static long
lt_eye (const double *e, size_t n, double steady, double *resid)
{
  double sum = 0.0;
  for (size_t i = n - LT_W; i < n; i++)
    sum += e[i] - steady;
  const double m = sum / (double)LT_W;
  const long   k = lround (m);
  *resid         = fabs (m - (double)k);
  return k;
}

/* Centered mean of e - steady over [n - W/2, n + W/2) for n in [from, to],
   less the eye k: its peak |.|, the last n where |.| > band (-1 none), and
   the first n at which the loop SETTLED on some eye j: the smoothed error
   stays within band of j for D = W consecutive outputs from n (-1 none; the
   dwell must end inside the scored range) and that eye. Without a dwell a
   record passing an eye while it pulls in, or ramping at a rate offset,
   would count as having entered. cs is scratch of nout + 1. */
static void
lt_score (const double *e, size_t nout, size_t from, size_t to, double steady,
          double band, long k, double *cs, double *peak, long *last,
          double *sumsq, long *first, long *kfirst)
{
  cs[0] = 0.0;
  for (size_t i = 0; i < nout; i++)
    cs[i + 1] = cs[i] + (e[i] - steady);
  *peak      = 0.0;
  *last      = -1;
  *sumsq     = 0.0;
  *first     = -1;
  *kfirst    = 0;
  long   run = 0, run_eye = 0;
  size_t run_from = from;
  for (size_t n = from; n <= to; n++)
    {
      const double raw = (cs[n + LT_W / 2] - cs[n - LT_W / 2]) / (double)LT_W;
      const double s   = raw - (double)k;
      const double a   = fabs (s);
      if (a > *peak)
        *peak = a;
      if (a > band)
        *last = (long)n;
      *sumsq += s * s;
      const long j = lround (raw);
      if (fabs (raw - (double)j) <= band && run > 0 && j == run_eye)
        run++;
      else if (fabs (raw - (double)j) <= band)
        {
          run      = 1;
          run_eye  = j;
          run_from = n;
        }
      else
        run = 0;
      if (*first < 0 && run >= (long)LT_D_SETTLE)
        {
          *first  = (long)run_from;
          *kfirst = run_eye;
        }
    }
}

/* A configuration for a setting and its draw seeds. */
static void
lt_cfg (const lt_set_t *s, uint64_t base, size_t nsym, lt_cfg_t *c)
{
  memset (c, 0, sizeof *c);
  c->det     = s->det;
  c->noisy   = s->noisy;
  c->esn0_db = LT_ESN0_DB;
  c->data    = base;
  c->noise   = base + 1u;
  c->nsym    = nsym;
  c->rrc     = s->rrc;
  c->mls     = (uint32_t)(1u + base % 32766u);
}

/* --steady SET N: the noiseless locked mean of the setting's detector and
   pulse: N seeded df-0 records of 2 R, the first R discarded, the mean of
   the next R's centered range. */
static void
steady_mode (int set, long n)
{
  const lt_set_t *s   = &lt_set[set];
  double          sum = 0.0, sum2 = 0.0;
  long            cnt = 0;
  double         *cs  = (double *)malloc ((2u * LT_RECORD + 1u) * sizeof *cs);
  for (long k = 0; cs && k < n; k++)
    {
      lt_cfg_t c;
      lt_cfg (s, LT_STEADY0 + 3ull * (uint64_t)(set * 1000 + k),
              2u * LT_RECORD, &c);
      c.noisy  = 0;
      c.seeded = 1;
      lt_out_t o;
      if (!lt_run (&c, &o))
        continue;
      if (o.ran)
        for (size_t i = LT_RECORD + LT_W / 2; i < 2u * LT_RECORD - LT_W / 2;
             i++)
          {
            sum += o.r.e[i];
            sum2 += o.r.e[i] * o.r.e[i];
            cnt++;
          }
      lt_free (&o);
    }
  free (cs);
  const double m = cnt ? sum / (double)cnt : 0.0;
  printf ("steady,%s,%ld,%.9f,%.9f,%ld\n", s->name, n, m,
          cnt ? sqrt (sum2 / (double)cnt - m * m) : 0.0, cnt);
}

/* --band SET WHICH FIRST N STEADY: records of a locked loop at df 0, seeded
   at the eye, 2 R outputs long, the first R (12 / bn) discarded. Each prints
   the peak |centered error - steady - k| over the scored range
   R + W/2 .. 2 R - W/2 (k the record's eye, 0 for any record that stayed
   locked) and the sum of squares. which = 1 (S1), 2 (S2 as first run: never
   used again) and 3 (S2 of plan v3.3, fresh seeds; its line also prints k). */
static void
band_mode (int set, int which, long first, long n, double steady)
{
  const lt_set_t *s  = &lt_set[set];
  double         *cs = (double *)malloc ((2u * LT_RECORD + 1u) * sizeof *cs);
  for (long k = first; cs && k < first + n; k++)
    {
      const uint64_t base
          = (which == 1   ? LT_S1_0
             : which == 2 ? LT_S2_0
                          : LT_S2B_0)
            + 3ull * ((uint64_t)set * LT_PER_SET + (uint64_t)k);
      lt_cfg_t c;
      lt_cfg (s, base, 2u * LT_RECORD, &c);
      c.seeded = 1;
      lt_out_t o;
      if (!lt_run (&c, &o))
        continue;
      double peak = NAN, sumsq = NAN, resid = NAN;
      long   last, f, kf, eye = 0;
      if (o.ran)
        {
          eye = lt_eye (o.r.e, 2u * LT_RECORD, steady, &resid);
          lt_score (o.r.e, 2u * LT_RECORD, LT_RECORD + LT_W / 2,
                    2u * LT_RECORD - LT_W / 2, steady, 1e30, eye, cs, &peak,
                    &last, &sumsq, &f, &kf);
        }
      printf ("band,%s,%d,%ld,%d,%.7f,%.9g", s->name, which, k, o.ran, peak,
              sumsq);
      if (which == 3)
        printf (",%ld", eye);
      printf ("\n");
      lt_free (&o);
    }
  free (cs);
}

/* One draw's scored line (plan v3.4); see draws_mode(). */
typedef struct
{
  double peak, cmax, resid;
  long   last, first, eye_first, eye, handoff;
  int    grid;
} lt_draw_t;

/* Run and score draw k of row `row` (seeds from seed0 + 3 (row stride + k)).
   Returns 1 when the draw ran (o is then the caller's to free), else 0 with
   d->last -2 (did not run) or -3 (the record limit), nothing to free. */
static int
draw_one (int row, long k, double steady, double band, uint64_t seed0,
          uint64_t stride, int want_ctrl, double *cs, lt_out_t *o,
          lt_draw_t *d)
{
  int set, acq, dfi;
  lt_row (row, &set, &acq, &dfi);
  const lt_set_t *s    = &lt_set[set];
  const uint64_t  base = seed0 + 3ull * ((uint64_t)row * stride + (uint64_t)k);
  lt_cfg_t        c;
  lt_cfg (s, base, LT_RECORD, &c);
  double start;
  lt_start (s, base + 2u, &d->grid, &start, &c);
  c.acq       = acq;
  c.ppm       = lt_df[dfi] * LT_BN * 1e6;
  c.want_ctrl = want_ctrl;
  d->peak = d->cmax = d->resid = NAN;
  d->last                      = -2;
  d->first                     = -1;
  d->eye_first = d->eye = 0;
  d->handoff            = -1;
  if (!lt_slack_ok (&c, LT_RECORD + LT_OVER))
    {
      d->last = -3;
      return 0;
    }
  if (!lt_run (&c, o))
    return 0;
  double sumsq;
  long   f = -1, kf = 0, eye = 0, last = -2;
  double peak = NAN, resid = NAN;
  if (o->ran)
    {
      eye = lt_eye (o->r.e, LT_RECORD, steady, &resid);
      lt_score (o->r.e, LT_RECORD, LT_W / 2, LT_RECORD - LT_W / 2, steady,
                band, eye, cs, &peak, &last, &sumsq, &f, &kf);
    }
  d->peak      = peak;
  d->last      = last;
  d->cmax      = o->cmax;
  d->handoff   = o->r.handoff_at;
  d->eye       = eye;
  d->first     = f;
  d->eye_first = kf;
  d->resid     = resid;
  return 1;
}

static void
draw_print (int row, long k, const lt_draw_t *d)
{
  if (d->last == -3 || d->last == -2)
    {
      printf ("%d,%ld,%d,nan,%ld,nan,-1,0,-1,0,nan\n", row, k, d->grid,
              d->last);
      return;
    }
  printf ("%d,%ld,%d,%.5f,%ld,%.5f,%ld,%ld,%ld,%ld,%.5f\n", row, k, d->grid,
          d->peak, d->last, d->cmax, d->handoff, d->eye, d->first,
          d->eye_first, d->resid);
}

/* --draws ROW FIRST N STEADY BAND: the lock time of draws FIRST .. FIRST+N-1
   of a row (seeds from SEED0; the counted draws' base unless --probe).
   `eye` is the whole symbol the record settled on (net slip when not 0);
   `last` is the last scored output outside +-BAND of that eye (-1: none, so
   settled by the first scored output; -2: it did not run; -3: the record
   would pass the stimulus' slack, "record limit"); the settle symbol is
   last + 1. `first` is the first output from which the smoothed error stays
   within BAND of ONE whole symbol for D = W = 200 outputs (-1 never) and
   `eye_first` that eye: a draw with eye_first != eye slipped after it first
   settled. `resid` is how far the tail mean is from its eye; a draw whose
   resid exceeds BAND is unresolved (the report's rule). */
static void
draws_mode (int row, long first, long n, double steady, double band,
            uint64_t seed0, uint64_t row_stride)
{
  double *cs = (double *)malloc ((LT_RECORD + 1u) * sizeof *cs);
  for (long k = first; cs && k < first + n; k++)
    {
      lt_out_t  o;
      lt_draw_t d;
      const int ran
          = draw_one (row, k, steady, band, seed0, row_stride, 0, cs, &o, &d);
      draw_print (row, k, &d);
      if (ran)
        lt_free (&o);
    }
  free (cs);
}

/* --envelope ROW FIRST N STEADY BAND: the SAME draws as --draws (the same
   function, seeds and scoring) printed the same way, then per output index
   the count, minimum, maximum and sum of the loop filter output (ctrl_now,
   ppm) in two groups: 0 the draws that settled (resolved, settle within
   10 / bn), 1 every other draw that ran. The lines `envcount`, `envmin`,
   `envmax`, `envsum` follow the draw lines. */
static void
envelope_mode (int row, long first, long n, double steady, double band)
{
  double *cs = (double *)malloc ((LT_RECORD + 1u) * sizeof *cs);
  double *mn[2], *mx[2], *sm[2];
  long    cnt[2] = { 0, 0 };
  for (int g = 0; g < 2; g++)
    {
      mn[g] = (double *)malloc (LT_RECORD * sizeof (double));
      mx[g] = (double *)malloc (LT_RECORD * sizeof (double));
      sm[g] = (double *)calloc (LT_RECORD, sizeof (double));
      for (size_t i = 0; mn[g] && mx[g] && i < LT_RECORD; i++)
        {
          mn[g][i] = INFINITY;
          mx[g][i] = -INFINITY;
        }
    }
  for (long k = first; cs && k < first + n; k++)
    {
      lt_out_t  o;
      lt_draw_t d;
      const int ran = draw_one (row, k, steady, band, LT_DRAW0, LT_N_PER_ROW,
                                1, cs, &o, &d);
      draw_print (row, k, &d);
      if (!ran)
        continue;
      const long t = d.last == -1 ? (long)(LT_W / 2) : d.last + 1;
      const int  g = (d.resid <= band && t <= 2000) ? 0 : 1;
      /* the lifecycle: how often the loop fell from tracking back to
         acquiring, and whether the lock flag was up at the record's end;
         `fb,ROW,K,FALLBACKS,LOCKED_AT_END,UNSETTLED` */
      {
        long falls = 0;
        for (size_t i = 1; i < LT_RECORD; i++)
          falls += o.r.state[i - 1] == RATESYNC_TRACKING
                   && o.r.state[i] == RATESYNC_ACQUIRING;
        printf ("fb,%d,%ld,%ld,%d,%d\n", row, k, falls,
                (int)o.r.lflag[LT_RECORD - 1], g);
      }
      cnt[g]++;
      for (size_t i = 0; i < LT_RECORD; i++)
        {
          const double v = o.r.ctrl_now[i];
          if (v < mn[g][i])
            mn[g][i] = v;
          if (v > mx[g][i])
            mx[g][i] = v;
          sm[g][i] += v;
        }
      lt_free (&o);
    }
  static const char *const what[] = { "envmin", "envmax", "envsum" };
  for (int g = 0; g < 2; g++)
    {
      printf ("envcount,%d,%d,%ld\n", row, g, cnt[g]);
      double *v[3] = { mn[g], mx[g], sm[g] };
      for (int w = 0; w < 3; w++)
        {
          printf ("%s,%d,%d", what[w], row, g);
          for (size_t i = 0; i < LT_RECORD; i++)
            printf (",%.7g", v[w][i]);
          printf ("\n");
        }
    }
  for (int g = 0; g < 2; g++)
    {
      free (mn[g]);
      free (mx[g]);
      free (sm[g]);
    }
  free (cs);
}

/* --trace-draw ROW K STEADY BAND [DET]: one draw of the counted rows,
   reproduced from its seeds (the --draws path) on a loop the shipped
   telemetry is attached to, and everything printed as lines for a plot:
   the draw's own scored line (equal to draws.csv's when DET is not given),
   the library's probes (e, ctrl, rate, lock, locked, mu, and the filter's
   prop and integ) per recovered symbol, and the harness's scored error and
   loop state. DET (0 Gardner, 1 derivative) swaps the detector and keeps
   everything else: the seed, the start, df and acquisition. */
static void
trace_draw (int row, long k, double steady, double band, int det)
{
  int set, acq, dfi;
  lt_row (row, &set, &acq, &dfi);
  const lt_set_t *st = &lt_set[set];
  const uint64_t  base
      = LT_DRAW0 + 3ull * ((uint64_t)row * LT_N_PER_ROW + (uint64_t)k);
  lt_cfg_t c;
  lt_cfg (st, base, LT_RECORD, &c);
  int    g;
  double start;
  lt_start (st, base + 2u, &g, &start, &c);
  c.acq       = acq;
  c.ppm       = lt_df[dfi] * LT_BN * 1e6;
  c.want_ctrl = 1;
  if (det >= 0)
    c.det = det ? RATESYNC_TED_DERIVATIVE : RATESYNC_TED_GARDNER;
  dp_ratesync_state_t *s = dp_ratesync_create (
      LT_SPS, RATESYNC_PULSE_IANDD, 0.35, 8, LT_M, 1024, LT_BN, 0.707, c.det);
  dp_tlm_t *t = dp_tlm_create (1u << 16);
  DP_CHECK (s && t);
  if (!s || !t)
    return;
  DP_CHECK (dp_ratesync_set_telemetry (s, t, "rs", 1) == DP_OK);
  DP_CHECK (dp_ratesync_loop_set_filter_telemetry (&s->loop, t, "rs", 1)
            == DP_OK);
  c.reuse = s;
  lt_out_t o;
  DP_CHECK (lt_run (&c, &o) && o.ran);
  double    *cs = (double *)malloc ((LT_RECORD + 1u) * sizeof *cs);
  lt_draw_t  d  = { 0 };
  double     sumsq;
  long       f, kf;
  double     resid;
  const long eye = lt_eye (o.r.e, LT_RECORD, steady, &resid);
  lt_score (o.r.e, LT_RECORD, LT_W / 2, LT_RECORD - LT_W / 2, steady, band,
            eye, cs, &d.peak, &d.last, &sumsq, &f, &kf);
  d.grid      = g;
  d.cmax      = o.cmax;
  d.handoff   = o.r.handoff_at;
  d.eye       = eye;
  d.first     = f;
  d.eye_first = kf;
  d.resid     = resid;
  draw_print (row, k, &d);
  printf ("meta,row,%d,k,%ld,det,%d,seed,%" PRIu64 ",grid,%d,start_label,%.6f,"
          "e0,%.6f,df_ppm,%.1f,acq,%d,steady,%.9g,band,%.9g,eye,%ld,"
          "resid,%.6f,term_rate,%.9g,bn,%g,handoff,%ld\n",
          row, k, (int)c.det, base, g, start, o.r.e[0], c.ppm, acq, steady,
          band, eye, resid, s->loop.term_rate, LT_BN, o.r.handoff_at);
  static dp_tlm_rec_t      rec[1u << 16];
  const size_t             got = dp_tlm_read (t, 1u << 16, rec, 1u << 16);
  static const char *const names[]
      = { "rs.e",      "rs.ctrl", "rs.rate", "rs.lock",
          "rs.locked", "rs.mu",   "rs.prop", "rs.integ" };
  for (size_t w = 0; w < sizeof names / sizeof *names; w++)
    {
      const int id = dp_tlm_probe_id (t, names[w]);
      printf ("trace,%s", names[w]);
      for (size_t j = 0; j < got; j++)
        if ((int)rec[j].probe == id)
          printf (",%.7g", (double)rec[j].value);
      printf ("\n");
    }
  printf ("trace,herr");
  for (size_t i = 0; i < LT_RECORD; i++)
    printf (",%.6f", o.r.e[i]);
  printf ("\ntrace,state");
  for (size_t i = 0; i < LT_RECORD; i++)
    printf (",%d", (int)o.r.state[i]);
  printf ("\ntrace,ctrl_now");
  for (size_t i = 0; i < LT_RECORD; i++)
    printf (",%.7g", o.r.ctrl_now ? o.r.ctrl_now[i] : 0.0);
  printf ("\n");
  free (cs);
  lt_free (&o);
  dp_tlm_destroy (t);
  dp_ratesync_destroy (s);
}

/* The error every 200 outputs of one noiseless run, to see what a loop
   does at an offset; development, prints no verdict. */
static void
trace (int det, double ppm)
{
  lt_cfg_t c = { 0 };
  c.det      = det;
  c.data     = 20250101u;
  c.ppm      = ppm;
  c.nsym     = LT_RECORD;
  lt_out_t o;
  if (!lt_run (&c, &o))
    return;
  printf ("trace det %d ppm %+.0f (ran %d):", det, ppm, o.ran);
  for (size_t i = 0; i < o.n; i += 200)
    printf (" %zu:%+.4f/%.4f", i, o.r.e[i], o.r.ctrl[i]);
  printf ("\n");
  lt_free (&o);
}

int
main (int argc, char **argv)
{
  /* Development only: the first output's error of the RRC at each of the
     four start points, both detectors, to see where `tau` puts the loop's
     first strobe against the eye (not a counted run). */
  /* Development only, the rectangle's: the first output's error at grid
     points of the draws' start grid, against the label `lt_start` gives. */
  if (argc > 1 && !strcmp (argv[1], "--rect-start"))
    {
      for (int g = 0; g < 64; g += 4)
        {
          lt_cfg_t c = { 0 };
          c.det      = RATESYNC_TED_GARDNER;
          c.data     = 12345u;
          c.nsym     = 400;
          c.pad      = (size_t)(g / 8);
          c.o        = (size_t)(g % 8);
          lt_out_t o;
          if (lt_run (&c, &o) && o.ran)
            printf ("rect grid %2d: label %+.4f e[0] %+.4f\n", g,
                    g / 64.0 < 0.5 ? g / 64.0 : g / 64.0 - 1.0, o.r.e[0]);
          lt_free (&o);
        }
      return 0;
    }
  if (argc > 1 && !strcmp (argv[1], "--rrc-start"))
    {
      for (int det = 0; det < 2; det++)
        for (int g = 0; g < 4; g++)
          for (uint32_t m = 1; m <= 3; m++)
            {
              lt_cfg_t c = { 0 };
              c.det  = det ? RATESYNC_TED_DERIVATIVE : RATESYNC_TED_GARDNER;
              c.rrc  = 1;
              c.tau  = g / 4.0;
              c.mls  = m * 1000u;
              c.nsym = 400;
              lt_out_t o;
              if (lt_run (&c, &o) && o.ran)
                printf ("rrc det %d grid %d (tau %.2f) mls %u: e[0] %+.4f "
                        "e[1] %+.4f e[399] %+.4f\n",
                        det, g, c.tau, m * 1000u, o.r.e[0], o.r.e[1],
                        o.r.e[399]);
              lt_free (&o);
            }
      return 0;
    }
  if (argc > 1 && !strcmp (argv[1], "--header"))
    {
      printf ("row,k,grid,peak,last,cmax,handoff,eye,first,eye_first,resid\n");
      return 0;
    }
  if (argc > 3 && !strcmp (argv[1], "--steady"))
    {
      steady_mode (atoi (argv[2]), strtol (argv[3], NULL, 10));
      return 0;
    }
  if (argc > 6 && !strcmp (argv[1], "--band"))
    {
      band_mode (atoi (argv[2]), atoi (argv[3]), strtol (argv[4], NULL, 10),
                 strtol (argv[5], NULL, 10), strtod (argv[6], NULL));
      return 0;
    }
  if (argc > 5 && !strcmp (argv[1], "--trace-draw"))
    {
      trace_draw (atoi (argv[2]), strtol (argv[3], NULL, 10),
                  strtod (argv[4], NULL), strtod (argv[5], NULL),
                  argc > 6 ? atoi (argv[6]) : -1);
      return 0;
    }
  if (argc > 6 && !strcmp (argv[1], "--envelope"))
    {
      envelope_mode (atoi (argv[2]), strtol (argv[3], NULL, 10),
                     strtol (argv[4], NULL, 10), strtod (argv[5], NULL),
                     strtod (argv[6], NULL));
      return 0;
    }
  if (argc > 6 && !strcmp (argv[1], "--draws"))
    {
      draws_mode (atoi (argv[2]), strtol (argv[3], NULL, 10),
                  strtol (argv[4], NULL, 10), strtod (argv[5], NULL),
                  strtod (argv[6], NULL), LT_DRAW0, LT_N_PER_ROW);
      return 0;
    }
  /* Development only: the draws' path on seeds no counted stage uses (above
     S2's 6 sets x PER_SET), to check the scorer. Not a counted run. */
  if (argc > 6 && !strcmp (argv[1], "--probe"))
    {
      draws_mode (atoi (argv[2]), strtol (argv[3], NULL, 10),
                  strtol (argv[4], NULL, 10), strtod (argv[5], NULL),
                  strtod (argv[6], NULL), LT_PROBE_0, 1000000ull);
      return 0;
    }
  if (argc > 3 && !strcmp (argv[1], "--trace"))
    {
      trace (atoi (argv[2]), strtod (argv[3], NULL));
      return 0;
    }
  if (argc > 1 && !strcmp (argv[1], "--pair"))
    {
      /* Gardner holds both signs of +-2500 ppm. The derivative loop does
         not pull in at 2500 ppm (its error ramps at df a symbol over the
         whole record, a result for the 0.5 bn rows): its sign is proved at
         +-1250 ppm, and its +-2500 ppm is printed, not asserted. */
      static const double big[] = { -2500.0, 2500.0 };
      static const double mid[] = { -1250.0, 1250.0 };
      for (size_t i = 0; i < 2; i++)
        {
          pair (RATESYNC_TED_GARDNER, big[i], 1);
          pair (RATESYNC_TED_DERIVATIVE, mid[i], 1);
          pair (RATESYNC_TED_DERIVATIVE, big[i], 0);
        }
    }
  else if (argc > 2 && !strcmp (argv[1], "--time"))
    timing (strtol (argv[2], NULL, 10));
  else
    {
      fprintf (stderr, "usage: %s --pair | --time N\n", argv[0]);
      return 2;
    }
  DP_TEST_END ("validate_ratesync_locktime");
}

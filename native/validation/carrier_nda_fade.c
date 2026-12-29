/**
 * @file carrier_nda_fade.c
 * @brief The third-order carrier loop with its real detector: its slope, a
 *        ramp, a fade, and the way back.
 *
 * What docs/design/carrier-nda.md asks to be measured:
 *
 *   slope   (section 5) the detector's slope when the signal drops, against
 *           the gain under which the third-order loop is unstable
 *   ramp    the steady phase error and the slips on the steepest pass
 *   fade    a signal that weakens or stops, at both orders
 *   told    a fade against how wrong the rate the loop was given is
 *   start   (section 4) what the averaged rate should start from
 *   rate    the rate's error a coast hands to the return
 *   norate  (section 2b) a start with no rate given, at three bandwidths
 *   hold    how steep a rate the second-order loop starts on and holds
 *   pullin  (section 6) a coast that ends some hertz off, on a rate that is
 *           off too: the share that comes back, and the time it takes
 *
 * `slope`, `ramp`, `hold`, `fade`, `told` and pullin's `shipped` run
 * CarrierNda itself. The alternatives `start` and `pullin` compare it with are
 * not in the library: a StateFilter closes those loops here, and CarrierNda,
 * at a bandwidth of 0, is the detector and the lock.
 *
 * The operating point is the CCSDS 415.1 one, and the loop's bandwidth, the
 * lock's length and its counts are the receiver's own rules. The Doppler rates
 * are the pass geometry's (dp_pass_limits()): `raw`, a pass overhead from 350
 * km, and `steered`, what a prediction leaves of it.
 *
 * The signal is a carrier with random BPSK data, at the arm sum's own rate.
 * A code period is four segments; the arm sum covers four, and ends `age` of
 * them before the update: two, unless the command line says otherwise. The
 * receiver's look-back leaves none to three, and the place its code period
 * closes at within an update up to four more, so 0 to 7 is all of its range
 * (async_dsss_receiver_delay.c reads it off the receiver).
 *
 * Usage:
 *   carrier_nda_fade                 every sweep, as tables
 *   carrier_nda_fade --check         the cells that decide, asserted (CI)
 *   carrier_nda_fade --check --emit  the same, and stdout is its tables alone
 *   carrier_nda_fade <sweep> [draws [age]] one of them
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/dp_complex.h"
#include "doppler/state_filter/state_filter_core.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEG 4u
/** The most segments the arm sum may end before the update. */
#define AGE_MAX (2 * SEG - 1)
#define TWO_PI DP_RNG_TWO_PI

/** The averaging time of the held rate, s. */
#define AVG_S 0.3
/** One carrier's operating point. */
typedef struct
{
  double   up_s;     /* updates a second */
  double   gamma;    /* the arm sum's SNR, linear */
  double   bn;       /* the loop's bandwidth, an update */
  uint32_t blk;      /* the lock's block, updates */
  uint32_t up, down; /* the lock's counts, blocks */
  double   raw;      /* the largest Doppler rate, Hz/s */
  double   steered;  /* the largest a prediction leaves, Hz/s */
  double   jerk;     /* the raw rate's largest change, Hz/s^2 */
} point_t;

/** Read off the receiver built at the specification point, so the bandwidth,
 *  the lock's length and its counts are the ones it runs with. */
static point_t
point (double fc)
{
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fc, true);
  point_t                         p  = { 0 };
  DP_CHECK (rx != NULL);
  if (!rx)
    return p;
  p.up_s  = rx->chip_rate / (double)rx->code_len;
  p.gamma = rx->car_gamma;
  p.bn    = rx->bn_carrier;
  p.blk   = rx->car_blk;
  p.up    = rx->car_up;
  p.down  = rx->car_down;
  dp_async_dsss_receiver_destroy (rx);
  const dp_pass_scope_t sc = dp_s415_scope_all ();
  dp_pass_limits_t      l;
  dp_pass_limits (&sc, fc, &l);
  p.raw     = l.rate_hz_s;
  p.steered = l.residual_hz_s;
  dp_pass_geo_t g;
  DP_CHECK (dp_pass_geometry (sc.alt_lo, 90.0, sc.mask_deg, sc.omega_e, &g));
  const double h = 0.1; /* s, a second difference's step */
  for (double t = -g.tmax; t <= g.tmax; t += h)
    p.jerk = fmax (p.jerk, fabs (dp_pass_f_at (&g, fc, t + h)
                                 - 2.0 * dp_pass_f_at (&g, fc, t)
                                 + dp_pass_f_at (&g, fc, t - h))
                               / (h * h));
  return p;
}

/** From the signal's end to the lock's fall, updates, at the longest: its
 *  count of missed blocks, and the block the signal ended in. The loop runs
 *  on noise until then, and is still marked. */
static long
flag_delay (const point_t *p)
{
  return ((long)p->down + 1) * (long)p->blk;
}

/** How many segments the arm sum ends before the update. */
static unsigned arm_age = 2;

/** The loop and its scene. Frequencies are in cycles an update, rates in
 *  cycles an update an update. */
typedef struct
{
  point_t                 p;
  dp_carrier_nda_state_t  det;     /* the detector and the lock */
  dp_state_filter_state_t sf;      /* the loop */
  double                  cmd;     /* the NCO's frequency this update */
  double                  e;       /* carrier less NCO, cycles */
  double                  f, r, j; /* the carrier's frequency, rate, change */
  double                  seg[3 * SEG]; /* phase at the last segments */
  double                  gamma;        /* the arm sum's SNR at amplitude 1 */
  uint64_t                rng;
} loop_t;

static void
loop_init (loop_t *l, const point_t *p, uint64_t seed)
{
  memset (l, 0, sizeof *l);
  l->p     = *p;
  l->gamma = p->gamma;
  l->rng   = seed;
  dp_carrier_nda_init (&l->det, 0.0, 0.707, 0.0, 8, 1, 2);
  DP_CHECK (dp_carrier_nda_set_denominator (
                &l->det, DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA, p->gamma)
            == DP_OK);
  DP_CHECK (dp_carrier_nda_set_block_lock (
                &l->det, p->blk, DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, p->up, p->down)
            == DP_OK);
  dp_state_filter_init (&l->sf, p->bn, 1.0);
}

/** The shipped loop in the same scene: CarrierNda closes it itself. */
static void
ship_init (loop_t *l, const point_t *p, int order, uint64_t seed)
{
  loop_init (l, p, seed);
  DP_CHECK (dp_carrier_nda_set_order (&l->det, order, p->bn) == DP_OK);
  if (order == 3)
    DP_CHECK (dp_carrier_nda_set_rate_average (&l->det, AVG_S * p->up_s)
              == DP_OK);
}

/** One update period at signal amplitude @p a: the carrier and the NCO move
 *  on, and the detector takes the arm sum. Returns the loop's error, cycles.
 */
static double
observe (loop_t *l, double a)
{
  for (unsigned i = 0; i < SEG; i++)
    {
      memmove (l->seg, l->seg + 1, (3 * SEG - 1) * sizeof l->seg[0]);
      const double h      = (l->f - l->cmd) / SEG;
      l->seg[3 * SEG - 1] = l->e + 0.5 * h; /* the segment's middle */
      l->e += h;
      l->f += l->r / SEG;
      l->r += l->j / SEG;
    }
  double complex z = 0.0;
  for (unsigned i = 0; i < SEG; i++)
    z += cexp (I * TWO_PI * l->seg[2 * SEG - arm_age + i]);
  const double sg = sqrt (0.5 / l->gamma);
  const double d  = (dp_xs64 (&l->rng) >> 63) ? a : -a;
  const double nr = dp_gauss64 (&l->rng);
  const double ni = dp_gauss64 (&l->rng);
  z               = z * d / SEG + sg * (nr + I * ni);
  dp_carrier_nda_update (&l->det, (float complex)z, 1.0 / l->gamma);
  return dp_carrier_nda_loop_error (dp_carrier_nda_get_last_error (&l->det))
         / TWO_PI;
}

/** observe(), and the shipped loop's own command for the next period. */
static void
ship_step (loop_t *l, double a)
{
  (void)observe (l, a);
  l->cmd = dp_carrier_nda_get_nco_freq (&l->det);
}

/* ── 1. What the average starts from ───────────────────────────────────────
 */

enum
{
  ST_RAW,   /* no average: the mark holds the loop's rate */
  ST_SEED,  /* the average starts at the seed, at its settled weight */
  ST_FIRST, /* it restarts at the loop's rate at the first mark */
  ST_GROW,  /* a plain mean first, as StateFilter has it */
  ST_N
};
static const char *const ST_NAME[ST_N] = { "raw", "seed", "first", "grow" };

/** One fade: the loop starts on the carrier with a random phase, is lost
 *  after @p lock_s, and coasts to the end of @p fade_s. Returns the frequency
 *  error there, Hz, and the rate's in @p rate_err, Hz/s. @p seed_r is the
 *  seeded rate's error, Hz/s. */
static double
fade_error (const point_t *p, int start, double lock_s, double fade_s,
            double seed_r, double r_hz_s, double j_hz_s2, uint64_t seed,
            double *rate_err)
{
  const double u = p->up_s;
  loop_t       l;
  loop_init (&l, p, seed);
  l.r = r_hz_s / (u * u);
  l.j = j_hz_s2 / (u * u * u);
  l.e = dp_uni64 (&l.rng) - 0.5;
  dp_state_filter_seed (&l.sf, 0.0, (r_hz_s + seed_r) / (u * u));
  if (start != ST_RAW)
    DP_CHECK (dp_state_filter_set_rate_average (&l.sf, AVG_S * u) == DP_OK);
  if (start != ST_GROW) /* the filter's own start is the growing one */
    l.sf.w_avg = l.sf.g_avg;
  const long n_on  = lround (lock_s * u);
  const long n_dly = flag_delay (p);
  const long n_end = lround ((lock_s + fade_s) * u);
  int        first = 1;
  for (long n = 0; n < n_end; n++)
    {
      const double x = observe (&l, n < n_on ? 1.0 : 0.0);
      if (n >= n_on + n_dly)
        {
          l.cmd = dp_state_filter_coast (&l.sf);
          continue;
        }
      l.cmd = dp_state_filter_step (&l.sf, x);
      if (n < n_on && !dp_carrier_nda_get_locked (&l.det))
        continue;
      if (start == ST_FIRST && first)
        l.sf.rate_avg = l.sf.rate;
      first = 0;
      dp_state_filter_mark (&l.sf);
    }
  *rate_err = (l.sf.rate - l.r) * u * u;
  return (l.cmd - l.f) * u;
}

static int
cmp_d (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/** @p trials fades from one start, sorted into @p v: |frequency error|, Hz. */
static void
start_cell (const point_t *p, int start, double lock_s, double seed_r,
            double j, double *v, int trials)
{
  for (int t = 0; t < trials; t++)
    {
      double re;
      v[t] = fabs (fade_error (p, start, lock_s, 0.5, seed_r, p->raw, j,
                               0x4145u + 7919u * (uint64_t)t, &re));
    }
  qsort (v, (size_t)trials, sizeof *v, cmp_d);
}

static void
sweep_start (int trials)
{
  static const double lock_s[] = { 0.1, 0.2, 0.3, 0.5, 1.0, 2.0, 5.0 };
  static const double off[]    = { 0.0, 25.0, 100.0, 300.0 };
  double             *v        = dp_xmalloc ((size_t)trials * sizeof *v);
  dp_say ("start: |frequency error| at the end of a 0.5 s fade, Hz, median "
          "and 95th percentile, %d draws\n",
          trials);
  printf ("# start\n"
          "fc_ghz,seed_err_hz_s,rate_change_hz_s2,lock_s");
  for (int s = 0; s < ST_N; s++)
    printf (",%s_50,%s_95", ST_NAME[s], ST_NAME[s]);
  printf ("\n");
  for (int c = 0; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (size_t o = 0; o < sizeof off / sizeof off[0]; o++)
        for (int j = 0; j < 2; j++)
          for (size_t k = 0; k < sizeof lock_s / sizeof lock_s[0]; k++)
            {
              const double jj = j * p.jerk;
              printf ("%.1f,%.0f,%.1f,%.1f", fc / 1e9, off[o], jj, lock_s[k]);
              for (int s = 0; s < ST_N; s++)
                {
                  start_cell (&p, s, lock_s[k], off[o], jj, v, trials);
                  printf (",%.2f,%.2f", v[trials / 2],
                          v[(int)(0.95 * trials)]);
                }
              printf ("\n");
            }
    }
  free (v);
}

/** What a coast hands the pull-in, with the growing average: how far off the
 *  rate is, and whether it carries the frequency further off. */
static void
sweep_rate (int trials)
{
  static const double lock_s[] = { 0.1, 0.2, 0.3, 0.5, 1.0, 5.0 };
  static const double off[]    = { 0.0, 25.0, 100.0 };
  static const double fade[]   = { 0.3, 0.5 };
  double             *v        = dp_xmalloc ((size_t)trials * sizeof *v);
  dp_say ("rate: |rate error| at the end of a coast, Hz/s, growing average, "
          "%d draws; over25, over50, over100 and opposite (in sign to the "
          "frequency's) are shares, percent\n",
          trials);
  printf ("# rate\n"
          "fc_ghz,fade_s,rate_change_hz_s2,seed_err_hz_s,lock_s,p50,p95,p99,"
          "over25,over50,over100,opposite\n");
  for (int c = 0; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (size_t f = 0; f < sizeof fade / sizeof fade[0]; f++)
        for (int j = 0; j < 2; j++)
          for (size_t o = 0; o < sizeof off / sizeof off[0]; o++)
            for (size_t k = 0; k < sizeof lock_s / sizeof lock_s[0]; k++)
              {
                const double jj      = j * p.jerk;
                int          over[3] = { 0, 0, 0 }, opp = 0;
                for (int t = 0; t < trials; t++)
                  {
                    double       re;
                    const double fe = fade_error (
                        &p, ST_GROW, lock_s[k], fade[f], off[o], p.raw, jj,
                        0x4145u + 7919u * (uint64_t)t, &re);
                    v[t] = fabs (re);
                    over[0] += v[t] > 25.0;
                    over[1] += v[t] > 50.0;
                    over[2] += v[t] > 100.0;
                    opp += re * fe < 0.0;
                  }
                qsort (v, (size_t)trials, sizeof *v, cmp_d);
                const double pc = 100.0 / trials;
                printf ("%.1f,%.1f,%.1f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,"
                        "%.1f,%.1f\n",
                        fc / 1e9, fade[f], jj, off[o], lock_s[k],
                        v[trials / 2], v[(int)(0.95 * trials)],
                        v[(int)(0.99 * trials)], pc * over[0], pc * over[1],
                        pc * over[2], pc * opp);
              }
    }
  free (v);
}

/* ── 2. Coming back ────────────────────────────────────────────────────────
 */

enum
{
  BK_AS_IS, /* the third-order loop as it is */
  BK_HELD,  /* its rate held until the lock is declared again */
  BK_SHIP,  /* CarrierNda: held until lock or for 5 / bn updates */
  BK_N
};
static const char *const BK_NAME[BK_N] = { "as_is", "held", "shipped" };

/** A frequency error under this is on the carrier, Hz: the loop's own noise
 *  at 4 dB stays well inside it, and the lock's false points are half the
 *  update rate away. */
#define ON_HZ 5.0
/** The one in use: ON_HZ, but for a loop of another bandwidth. */
static double on_hz = ON_HZ;

/** One return, over @p secs from the signal's: the loop's average power is
 *  that of a loop that was locked, its frequency is @p df Hz off and its rate
 *  @p dr Hz/s off. Returns the time from which the frequency stays on the
 *  carrier, s, or @p secs when it is off it in the last half second; and the
 *  largest error on the way in @p worst. */
static double
come_back (const point_t *p, int how, double df, double dr, double secs,
           uint64_t seed, double *worst)
{
  const double u = p->up_s;
  loop_t       l;
  if (how == BK_SHIP)
    ship_init (&l, p, 3, seed);
  else
    loop_init (&l, p, seed);
  for (int i = 0; i < 1024; i++) /* the denominator, on the carrier */
    (void)observe (&l, 1.0);
  dp_lockdet_reset (&l.det.lockdet);
  l.det.blk_n   = 0;
  l.det.blk_num = l.det.blk_den = 0.0;
  l.e                           = dp_uni64 (&l.rng) - 0.5;
  dp_state_filter_state_t *sf   = how == BK_SHIP ? &l.det.sf : &l.sf;
  dp_state_filter_seed (sf, df / u, dr / (u * u));
  if (how == BK_SHIP) /* as a coast that ends here leaves it */
    {
      dp_carrier_nda_set_coast (&l.det, 1);
      dp_carrier_nda_set_coast (&l.det, 0);
    }
  l.cmd          = sf->integ;
  const long n   = lround (secs * u);
  long       off = 0;
  int        up  = 0;
  *worst         = 0.0;
  for (long i = 0; i < n; i++)
    {
      if (how == BK_SHIP)
        ship_step (&l, 1.0);
      else
        {
          const double x = observe (&l, 1.0);
          up |= dp_carrier_nda_get_locked (&l.det);
          l.cmd = how == BK_HELD && !up ? dp_state_filter_step_held (&l.sf, x)
                                        : dp_state_filter_step (&l.sf, x);
        }
      const double fe = fabs (sf->integ - l.f) * u;
      *worst          = fe > *worst ? fe : *worst;
      if (fe > on_hz)
        off = i + 1;
    }
  return (double)off > (secs - 0.5) * u ? secs : (double)off / u;
}

/** How long a return is watched, s. */
#define BACK_S 3.0

/** @p trials returns, their times sorted into @p v. Returns how many were not
 *  on the carrier at the end; the largest error on the way in @p worst. */
static int
pullin_cell (const point_t *p, int how, double df, double dr, double *v,
             int trials, double *worst)
{
  int lost = 0;
  *worst   = 0.0;
  for (int t = 0; t < trials; t++)
    {
      double w;
      v[t] = come_back (p, how, df, dr, BACK_S, 0x982u + 7919u * (uint64_t)t,
                        &w);
      lost += v[t] >= BACK_S;
      *worst = w > *worst ? w : *worst;
    }
  qsort (v, (size_t)trials, sizeof *v, cmp_d);
  return lost;
}

static void
sweep_pullin (int trials, int quick)
{
  static const double df[] = { 5.0, 10.0, 12.5, 15.0, 20.0, 30.0 };
  static const double dr[]
      = { -50.0, -30.0, -25.0, 0.0, 25.0, 30.0, 40.0, 50.0, 100.0 };
  double *v = dp_xmalloc ((size_t)trials * sizeof *v);
  dp_say ("pullin: draws of %d not back on the carrier 2.5 s after the "
          "signal, with the 95%% interval of the share in percent; the 95th "
          "percentile of the time it took, s; the worst error on the way, "
          "Hz\n",
          trials);
  printf ("# pullin\nfc_ghz,df_hz,dr_hz_s,draws");
  for (int h = 0; h < BK_N; h++)
    printf (",%s_lost,%s_lo,%s_hi,%s_95_s,%s_worst_hz", BK_NAME[h], BK_NAME[h],
            BK_NAME[h], BK_NAME[h], BK_NAME[h]);
  printf ("\n");
  for (int c = quick; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (size_t a = 0; a < sizeof df / sizeof df[0]; a++)
        for (size_t r = 0; r < sizeof dr / sizeof dr[0]; r++)
          {
            /* the report's row: a coast that ends 15 Hz off */
            if (quick
                && (df[a] != 15.0
                    || !(fabs (dr[r]) == 50.0 || fabs (dr[r]) == 30.0
                         || dr[r] == 0.0)))
              continue;
            printf ("%.1f,%.1f,%.0f,%d", fc / 1e9, df[a], dr[r], trials);
            for (int h = 0; h < BK_N; h++)
              {
                double    worst;
                const int lost
                    = pullin_cell (&p, h, df[a], dr[r], v, trials, &worst);
                double lo, hi;
                dp_wilson (lost, trials, &lo, &hi);
                printf (",%d,%.2f,%.2f,%.3f,%.0f", lost, 100.0 * lo,
                        100.0 * hi, v[(int)(0.95 * trials)], worst);
              }
            printf ("\n");
          }
    }
  free (v);
}

/* ── 2b. How wrong a rate the loop starts from without one ─────────────────
 */

/** @p p's loop at another bandwidth and the SNR that gives it the same phase
 *  variance, `bn (1 + 1/(2 g)) / g`: a caller has a wider loop where its
 *  signal is stronger. */
static point_t
at_bandwidth (const point_t *p, double bn)
{
  point_t      q = *p;
  const double v = p->bn * (1.0 + 0.5 / p->gamma) / p->gamma;
  /* v g^2 - bn g - bn / 2 = 0 */
  q.gamma = (bn + sqrt (bn * bn + 2.0 * v * bn)) / (2.0 * v);
  q.bn    = bn;
  return q;
}

/** @p trials starts of the shipped loop at bandwidth @p bn (0 for the
 *  receiver's), its rate @p x of `bn^2` off, its frequency @p e of the edge
 *  off. Returns how many never pulled in. */
static int
norate_cell (int c, double bn, double x, double e, double *v, int trials,
             double *worst)
{
  const point_t p0 = point (c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO);
  const point_t p  = bn > 0.0 ? at_bandwidth (&p0, bn) : p0;
  const double  k  = p.bn / p0.bn;
  on_hz            = ON_HZ * k;
  const int lost   = pullin_cell (
      &p, BK_SHIP, e * DP_CARRIER_NDA_START_FREQ * p.bn * p.up_s,
      x * p.bn * p.bn * p.up_s * p.up_s, v, trials, worst);
  on_hz = ON_HZ;
  return lost;
}

/** @p quick: the report's rows, one carrier at 0.04 with each error at its
 *  limit alone, half of each, and both at once. */
static void
sweep_norate (int trials, int quick)
{
  static const double bns[] = { 0.0, 0.02, 0.04 };
  static const double xs[]  = { 0.0, 0.025, 0.05, 0.075, 0.1, 0.15, 0.3 };
  static const double es[]  = { 0.0, 0.25, 0.5, 0.75, 1.0 };
  double             *v     = dp_xmalloc ((size_t)trials * sizeof *v);
  dp_say ("norate: starts of %d that never pull in, the rate off by x bn^2 "
          "and the frequency by e of the no-slip edge; bn 0 is the "
          "receiver's own\n",
          trials);
  printf ("# norate\nfc_ghz,bn,x,e,draws,lost,lo,hi,t95_s,worst_hz\n");
  for (int c = quick; c < 2; c++)
    for (size_t b = quick ? 2 : 0; b < sizeof bns / sizeof *bns; b++)
      for (size_t i = 0; i < sizeof xs / sizeof *xs; i++)
        for (size_t j = 0; j < sizeof es / sizeof *es; j++)
          {
            double w, lo, hi;
            if (quick
                && !((xs[i] == 0.1 && (es[j] == 0.0 || es[j] == 1.0))
                     || (xs[i] == 0.05 && es[j] == 0.5)
                     || (xs[i] == 0.0 && es[j] == 1.0)))
              continue;
            const int lost
                = norate_cell (c, bns[b], xs[i], es[j], v, trials, &w);
            dp_wilson (lost, trials, &lo, &hi);
            printf ("%.1f,%.2f,%.3f,%.2f,%d,%d,%.2f,%.2f,%.3f,%.0f\n",
                    c ? 2.8 : 2.2, bns[b], xs[i], es[j], trials, lost,
                    100.0 * lo, 100.0 * hi, v[(int)(0.95 * trials)], w);
            /* dp_carrier_nda_start_share()'s claim, and its control: each
               error at its own limit. */
            if (dp_carrier_nda_start_share (1.0, xs[i],
                                            es[j] * DP_CARRIER_NDA_START_FREQ)
                <= 1.0 + 1e-9)
              DP_CHECK (lost == 0);
            if (xs[i] == 0.1 && es[j] == 1.0)
              DP_CHECK (lost > 0);
          }
  free (v);
}

/* ── 3. The shipped loop ───────────────────────────────────────────────────
 */

/** The smallest loop gain a third-order loop at @p p is stable at, with the
 *  arm sum's own delay: its middle is `0.5 + age/4` updates back. */
static double
gain_floor (const point_t *p)
{
  dp_state_filter_state_t sf = { 0 };
  dp_state_filter_init (&sf, p->bn, 1.0);
  const double d  = 0.5 + (double)arm_age / SEG;
  double       lo = 0.0, hi = 1.0;
  DP_CHECK (dp_state_filter_stable (&sf, d, 1.0));
  for (int i = 0; i < 40; i++)
    {
      const double k = 0.5 * (lo + hi);
      if (dp_state_filter_stable (&sf, d, k))
        hi = k;
      else
        lo = k;
    }
  return hi;
}

enum
{
  DN_LIMITER,
  DN_AVERAGED,
  DN_UNIT,
  DN_N
};
static const char *const DN_NAME[DN_N] = { "limiter", "averaged", "unit" };

/** The detector's slope at amplitude @p a as a share of its slope on a clean
 *  signal, its average settled at amplitude @p a_avg: the errors 0.02 of a
 *  cycle either side of lock, on the same noise and data. */
static double
slope_at (const point_t *p, int den, int m, double gamma, double a_avg,
          double a, int n)
{
  const double           off = 0.02;
  dp_carrier_nda_state_t d;
  uint64_t               rng = 0x3123u;
  dp_carrier_nda_init (&d, 0.0, 0.707, 0.0, 8, 1, m);
  if (den != DN_LIMITER)
    DP_CHECK (dp_carrier_nda_set_denominator (&d,
                                              DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA,
                                              den == DN_UNIT ? p->gamma : 0.0)
              == DP_OK);
  const double sg  = sqrt (0.5 / gamma);
  double       sum = 0.0;
  for (int i = -4096; i < n; i++)
    {
      const double   nr = sg * dp_gauss64 (&rng);
      const double   ni = sg * dp_gauss64 (&rng);
      const unsigned k  = (unsigned)(dp_xs64 (&rng) % (uint64_t)m);
      const double   dm = TWO_PI * (double)k / m;
      if (i < 0) /* the average settles */
        {
          dp_carrier_nda_update (
              &d, (float complex) (a_avg * cexp (I * dm) + nr + I * ni),
              1.0 / gamma);
          continue;
        }
      double e[2];
      for (int q = 0; q < 2; q++)
        {
          dp_carrier_nda_state_t t  = d; /* one update from the settled one */
          const double           ph = dm + TWO_PI * (q ? off : -off);
          dp_carrier_nda_update (
              &t, (float complex) (a * cexp (I * ph) + nr + I * ni),
              1.0 / gamma);
          e[q] = dp_carrier_nda_loop_error (dp_carrier_nda_get_last_error (&t))
                 / TWO_PI;
        }
      sum += e[1] - e[0];
    }
  /* a clean signal's, over the same step: sin (M ph) / M, in cycles */
  const double clean = 2.0 * sin (TWO_PI * m * off) / (TWO_PI * m);
  return sum / n / clean;
}

/** The Es/N0, dB, at which the detector's slope at @p m reaches the least
 *  gain a third-order loop is stable at. The arm sum's SNR is as far above
 *  the point's as this is above the floor's Es/N0. */
static double
order3_needs_db (const point_t *p, int m, int n)
{
  const double k  = gain_floor (p);
  double       lo = -10.0, hi = 20.0;
  for (int i = 0; i < 12; i++)
    {
      const double db = 0.5 * (lo + hi), a = pow (10.0, db / 20.0);
      if (slope_at (p, m == 2 ? DN_UNIT : DN_LIMITER, m, p->gamma, a, a, n)
          > k)
        hi = db;
      else
        lo = db;
    }
  return DP_CCSDS_415_FLOOR_ESN0_DB + hi;
}

static void
sweep_need (int n, int quick)
{
  dp_say ("need: the Es/N0 the third order needs at each M, held for good, "
          "and the arm sum's SNR there, dB\n");
  printf ("# need\nfc_ghz,m,esn0_db,snr_update_db\n");
  for (int c = quick; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (int m = 2; m <= 8; m *= 2)
        {
          const double es = order3_needs_db (&p, m, n);
          printf ("%.1f,%d,%.1f,%.1f\n", fc / 1e9, m, es,
                  es - DP_CCSDS_415_FLOOR_ESN0_DB + 10.0 * log10 (p.gamma));
        }
    }
}

static void
sweep_slope (int n, int quick)
{
  static const double drop[2][6] = {
    { 0.0, 3.0, 6.0, 8.0, 10.0, 12.0 },      /* a fade, M = 2 */
    { 0.0, -3.0, -6.0, -9.0, -12.0, -15.0 }, /* what M = 4 and 8 need */
  };
  dp_say ("slope: the detector's slope over a clean signal's, the signal "
          "drop_db under the point's level: at the drop, and once the average "
          "has followed; floor is the gain the third-order loop is unstable "
          "under\n");
  printf ("# slope\nfc_ghz,m,denominator,drop_db,at_drop,settled,floor\n");
  for (int c = quick; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      const double  k  = gain_floor (&p);
      for (int m = 2; m <= 8; m *= 2)
        for (int den = 0; den < (m == 2 ? DN_N : 1); den++)
          for (size_t i = 0; i < 6; i++)
            {
              const double a       = pow (10.0, -drop[m > 2][i] / 20.0);
              const double at      = slope_at (&p, den, m, p.gamma, 1.0, a, n);
              const double settled = slope_at (&p, den, m, p.gamma, a, a, n);
              printf ("%.1f,%d,%s,%.0f,%.4f,%.4f,%.4f\n", fc / 1e9, m,
                      DN_NAME[den], drop[m > 2][i], at, settled, k);
            }
    }
}

/** One loop on a ramp for @p secs after 2 s to settle: the mean phase error,
 *  degrees, and its rms about that; and how many times it moved to another
 *  lock point, half a cycle on. */
static int
ramp_run (const point_t *p, int order, double esn0_db, double r_hz_s,
          double secs, uint64_t seed, double *mean, double *rms)
{
  const double u = p->up_s;
  loop_t       l;
  ship_init (&l, p, order, seed);
  l.gamma
      = p->gamma * pow (10.0, (esn0_db - DP_CCSDS_415_FLOOR_ESN0_DB) / 10.0);
  l.r = r_hz_s / (u * u);
  if (order == 3)
    DP_CHECK (dp_carrier_nda_set_norm_rate (&l.det, l.r) == DP_OK);
  const long n0 = lround (2.0 * u), n = n0 + lround (secs * u);
  double     s1 = 0.0, s2 = 0.0, at = 0.0;
  int        slips = 0;
  for (long i = 0; i < n; i++)
    {
      ship_step (&l, 1.0);
      if (i < n0)
        {
          at = 0.5 * round (2.0 * l.e);
          continue;
        }
      if (fabs (l.e - at) > 0.5) /* a whole lock point away */
        {
          at = 0.5 * round (2.0 * l.e);
          slips++;
        }
      s1 += l.e - at;
      s2 += (l.e - at) * (l.e - at);
    }
  const double k = (double)(n - n0);
  *mean          = 360.0 * s1 / k;
  *rms           = 360.0 * sqrt (fmax (0.0, s2 / k - s1 / k * s1 / k));
  return slips;
}

static void
ramp_cell (const point_t *p, int order, double esn0_db, double r, int trials,
           double secs, double *mean, double *rms, int *slips)
{
  *mean = *rms = 0.0;
  *slips       = 0;
  for (int t = 0; t < trials; t++)
    {
      double m, s;
      *slips += ramp_run (p, order, esn0_db, r, secs,
                          0x515u + 7919u * (uint64_t)t, &m, &s);
      *mean += m / trials;
      *rms += s / trials;
    }
}

/** How long one ramp is watched, s. */
#define RAMP_S 10.0

static void
sweep_ramp (int trials, int quick)
{
  static const double es[] = { 4.0, 6.0, 8.0, 10.0 };
  dp_say ("ramp: the shipped loop on a constant Doppler rate, %d runs of %.0f "
          "s: phase error's mean and rms about it, degrees, and moves to "
          "another lock point\n",
          trials, RAMP_S);
  printf ("# ramp\nfc_ghz,order,rate_hz_s,esn0_db,seconds,mean_deg,rms_deg,"
          "slips\n");
  for (int c = quick; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (int order = 2; order <= 3; order++)
        for (int r = 0; r < 2; r++)
          for (size_t e = 0; e < (quick ? 1 : sizeof es / sizeof es[0]); e++)
            {
              double       m, s;
              int          k;
              const double rate = r ? p.raw : p.steered;
              ramp_cell (&p, order, es[e], rate, trials, RAMP_S, &m, &s, &k);
              printf ("%.1f,%d,%.1f,%.0f,%.0f,%.2f,%.2f,%d\n", fc / 1e9, order,
                      rate, es[e], trials * RAMP_S, m, s, k);
            }
    }
}

/** The steepest rate each order of the receiver's loop holds
 *  (dp_carrier_nda_max_norm_rate() at the designed slope), Hz/s. */
static void
max_rate_rows (void)
{
  printf ("# maxrate\nfc_ghz,order,max_hz_s\n");
  for (int c = 0; c < 2; c++)
    for (int order = 2; order <= 3; order++)
      {
        const point_t p = point (c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO);
        loop_t        l;
        ship_init (&l, &p, order, 1u);
        printf ("%.1f,%d,%.1f\n", c ? 2.8 : 2.2, order,
                dp_carrier_nda_max_norm_rate (&l.det, 1.0) * p.up_s * p.up_s);
      }
}

/** The receiver's loop at carrier @p fc, designed for @p es dB Es/N0. */
static point_t
point_at (double fc, double es)
{
  point_t      p    = point (fc);
  const double cn0  = dp_ccsds_415_cn0 (es, DP_CCSDS_415_SYM_TEST);
  const double chip = (double)DP_CCSDS_415_SF * p.up_s;
  p.gamma           = pow (10.0, cn0 / 10.0) / p.up_s;
  p.bn  = dp_async_dsss_receiver_carrier_bn (cn0, chip, DP_CCSDS_415_SF);
  p.blk = dp_async_dsss_receiver_carrier_lock_n_noncoh (
      cn0, chip, DP_CCSDS_415_SF, SEG, 2);
  return p;
}

/** The second-order loop on @p share of the rate its detector could just
 *  stand, for @p n updates. From rest it is watched for a slip; with
 *  @p start it begins at a random phase, @p df cycles an update off, and is
 *  watched for being lost: five cycles off at the end. 1 where that happened.
 */
static int
hold_run (const point_t *p, double share, int start, double df, long n,
          uint64_t seed)
{
  loop_t l;
  ship_init (&l, p, 2, seed);
  l.r = share / DP_CARRIER_NDA_HOLD_SHARE
        * dp_carrier_nda_max_norm_rate (&l.det, 1.0);
  l.e = start ? dp_uni64 (&l.rng) - 0.5
              : dp_carrier_nda_rest_phase (&l.det, l.r, 1.0) / TWO_PI;
  l.f = start ? (seed & 1u ? df : -df) : 0.0;
  for (long i = 0; i < n; i++)
    {
      ship_step (&l, 1.0);
      if (!start && !(fabs (l.e) <= 0.5))
        return 1;
    }
  return !(fabs (l.e) <= (start ? 5.0 : 0.5));
}

/** How long one hold is watched, s, and one start, in 1/bn updates. */
#define HOLD_S 600.0
#define HOLD_START 30.0
/** The frequency errors a start is given, in units of bn. */
static const double hold_df[] = { 0.0, 0.05, 0.1, 0.2, 0.3 };
#define HOLD_NDF (int)(sizeof hold_df / sizeof hold_df[0])

/** One row: runs that slipped, and starts lost at each frequency error. */
static void
hold_row (double fc, double es, double share, int runs, double secs,
          int starts, int *slips, int lost[])
{
  const point_t p = point_at (fc, es);
  *slips          = 0;
  for (int t = 0; t < runs; t++)
    *slips += hold_run (&p, share, 0, 0.0, lround (secs * p.up_s),
                        0x4099u + 7919u * (uint64_t)t);
  for (int f = 0; f < HOLD_NDF; f++)
    {
      lost[f] = 0;
      for (int t = 0; t < starts; t++)
        lost[f] += hold_run (&p, share, 1, hold_df[f] * p.bn,
                             lround (HOLD_START / p.bn),
                             0x515u + 7919u * (uint64_t)t);
    }
  printf ("%.1f,%.0f,%.5f,%u,%.2f,%d,%.0f,%d,%d", fc / 1e9, es, p.bn, arm_age,
          share, runs, secs, *slips, starts);
  for (int f = 0; f < HOLD_NDF; f++)
    printf (",%d", lost[f]);
  printf ("\n");
  fflush (stdout);
}

static void
sweep_hold (int trials, int quick)
{
  static const double es[] = { 4.0, 7.0, 10.0 };
  static const double sh[] = { 0.5, 0.6 };
  dp_say ("hold: the second-order loop on a share of ki / m: runs that "
          "slipped, and starts lost by the frequency they began off, in "
          "bn\n");
  printf ("# hold\nfc_ghz,design_esn0_db,bn,age,share,runs,seconds,slipped,"
          "starts,lost_0,lost_0p05,lost_0p1,lost_0p2,lost_0p3\n");
  int slips, lost[HOLD_NDF];
  for (int c = 0; c < 2; c++)
    for (int e = 0; e < (quick ? 2 : 3); e++)
      for (int k = 0; k < (quick ? 1 : 2); k++)
        {
          hold_row (c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO, es[e], sh[k],
                    quick ? 4 : trials, quick ? 30.0 : HOLD_S,
                    quick ? 50 : 4000, &slips, lost);
          DP_CHECK_MSG (slips == 0 && lost[0] + lost[1] + lost[2] == 0,
                        "at its limit the loop starts and holds");
        }
  if (!quick)
    return;
  /* The failing side, past where the loop alone holds. */
  hold_row (DP_CCSDS_415_FC_HI, 4.0, 0.9, 4, 30.0, 50, &slips, lost);
  DP_CHECK_MSG (slips == 4, "well past it every run slips");
}

enum
{
  FD_RUN,    /* the flags never fall: the loop runs through the fade */
  FD_COAST,  /* they fall, and the loop coasts */
  FD_BROKEN, /* and rise once in the middle: the coast ends and starts again */
  FD_N
};
static const char *const FD_NAME[FD_N] = { "run", "coast", "broken" };

/** One fade of the shipped loop: 2 s on the ramp, then @p loss_db down for
 *  @p fade_s, then BACK_S watched. The flags fall flag_delay() after the
 *  signal does and rise as long after it is back. At order 3 the loop is given
 *  the rate @p told_hz_s before it starts. Returns whether the loop is
 *  off the carrier at the end; the frequency error when the signal returns,
 *  Hz, in @p err, and the coasts in @p coasts. */
static int
fade_run (const point_t *p, int order, int how, double loss_db, double fade_s,
          double r_hz_s, double told_hz_s, uint64_t seed, double *err,
          int *coasts)
{
  const double u = p->up_s;
  loop_t       l;
  ship_init (&l, p, order, seed);
  l.r = r_hz_s / (u * u);
  if (order == 3)
    DP_CHECK (dp_carrier_nda_set_norm_rate (&l.det, told_hz_s / (u * u))
              == DP_OK);
  const double a    = isinf (loss_db) ? 0.0 : pow (10.0, -loss_db / 20.0);
  const long   on   = lround (2.0 * u);
  const long   dly  = flag_delay (p);
  const long   back = on + lround (fade_s * u);
  const long   mid  = (on + back) / 2;
  const long   n    = back + lround (BACK_S * u);
  long         off  = 0;
  int          was  = 0;
  *coasts           = 0;
  *err              = 0.0;
  for (long i = 0; i < n; i++)
    {
      int coast = how != FD_RUN && i >= on + dly && i < back + dly;
      if (how == FD_BROKEN && i >= mid && i < mid + dly)
        coast = 0;
      if (!coast && (i < on + dly || i >= back + dly || how == FD_RUN))
        dp_carrier_nda_hold_here (&l.det); /* the flags are up */
      dp_carrier_nda_set_coast (&l.det, coast);
      *coasts += coast && !was;
      was = coast;
      ship_step (&l, i >= on && i < back ? a : 1.0);
      const double fe = (dp_carrier_nda_get_norm_freq (&l.det) - l.f) * u;
      if (i == back - 1)
        *err = fabs (fe);
      if (fabs (fe) > ON_HZ)
        off = i + 1;
    }
  return (double)off > (double)n - 0.5 * u;
}

/** @p trials fades: how many are lost; the median and 95th percentile of the
 *  frequency error, Hz, off the sorted @p v. */
static int
fade_cell (const point_t *p, int order, int how, double loss_db, double fade_s,
           double r, double told, double *v, int trials, int *coasts)
{
  int lost = 0;
  for (int t = 0; t < trials; t++)
    lost += fade_run (p, order, how, loss_db, fade_s, r, told,
                      0x4145u + 7919u * (uint64_t)t, &v[t], coasts);
  qsort (v, (size_t)trials, sizeof *v, cmp_d);
  return lost;
}

static void
sweep_fade (int trials, int quick)
{
  static const double db[] = { 6.0, 8.0, 10.0, 12.0, INFINITY };
  static const double T[]  = { 0.3, 0.5 };
  double             *v    = dp_xmalloc ((size_t)trials * sizeof *v);
  dp_say ("fade: draws not on the carrier 2.5 s after a fade; the frequency "
          "error when the signal returns, Hz; coasts is how many each fade "
          "took\n");
  printf ("# fade\nfc_ghz,order,rate_hz_s,loss_db,fade_s,how,coasts,draws,"
          "lost,lost_lo_pct,lost_hi_pct,err50_hz,err95_hz\n");
  for (int c = quick; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (int order = 2; order <= 3; order++)
        for (int r = 0; r < 2; r++)
          for (size_t d = quick ? 4 : 0; d < 5; d++)
            for (size_t f = quick; f < 2; f++)
              for (int how = quick; how < FD_N; how++)
                {
                  int          k = 0;
                  double       lo, hi;
                  const double rate = r ? p.raw : p.steered;
                  const int    lost = fade_cell (&p, order, how, db[d], T[f],
                                                 rate, rate, v, trials, &k);
                  dp_wilson (lost, trials, &lo, &hi);
                  printf ("%.1f,%d,%.1f,%.0f,%.1f,%s,%d,%d,%d,%.2f,%.2f,%.2f,"
                          "%.2f\n",
                          fc / 1e9, order, rate, isinf (db[d]) ? -1.0 : db[d],
                          T[f], FD_NAME[how], k, trials, lost, 100.0 * lo,
                          100.0 * hi, v[trials / 2], v[(int)(0.95 * trials)]);
                }
    }
  free (v);
}

/** What the loop is told of the rate @p r, Hz/s. */
enum
{
  TD_EXACT,
  TD_LOW,  /* 10 % under */
  TD_HIGH, /* 10 % over */
  TD_LESS, /* 100 Hz/s under */
  TD_MORE, /* 100 Hz/s over */
  TD_NONE, /* nothing: 0 */
  TD_N
};
static const char *const TD_NAME[TD_N]
    = { "exact",          "10% under",     "10% over",
        "100 Hz/s under", "100 Hz/s over", "nothing" };

static double
told_rate (int td, double r)
{
  return td == TD_EXACT  ? r
         : td == TD_LOW  ? 0.9 * r
         : td == TD_HIGH ? 1.1 * r
         : td == TD_LESS ? r - 100.0
         : td == TD_MORE ? r + 100.0
                         : 0.0;
}

static void
sweep_told (int trials, int quick)
{
  double *v = dp_xmalloc ((size_t)trials * sizeof *v);
  dp_say ("told: order 3, coasted through 0.5 s with no signal, against the "
          "rate it was given 2 s before the fade; rate_bn2 is the ramp in "
          "bn^2 cycles an update squared\n");
  printf ("# told\nfc_ghz,rate_hz_s,rate_bn2,told,draws,lost,lost_lo_pct,"
          "lost_hi_pct,err50_hz,err95_hz\n");
  for (int c = quick; c < 2; c++)
    {
      const double  fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const point_t p  = point (fc);
      for (int r = 0; r < 2; r++)
        for (int td = 0; td < TD_N; td++)
          {
            int          k = 0;
            double       lo, hi;
            const double rate = r ? p.raw : p.steered;
            const int lost = fade_cell (&p, 3, FD_COAST, INFINITY, 0.5, rate,
                                        told_rate (td, rate), v, trials, &k);
            dp_wilson (lost, trials, &lo, &hi);
            printf ("%.1f,%.1f,%.3f,%s,%d,%d,%.2f,%.2f,%.2f,%.2f\n", fc / 1e9,
                    rate, rate / (p.up_s * p.up_s * p.bn * p.bn), TD_NAME[td],
                    trials, lost, 100.0 * lo, 100.0 * hi, v[trials / 2],
                    v[(int)(0.95 * trials)]);
          }
    }
  free (v);
}

/** The shipped loop's limits, each beside the case that fails it. */
static void
check_shipped (void)
{
  enum
  {
    FEW = 24
  };
  double        v[FEW], m2, m3, s2, s3;
  int           k2 = 0, k3 = 0;
  const point_t p = point (DP_CCSDS_415_FC_HI);

  /* the steepest pass, gone for half a second: order 2 is the failing case */
  const int two
      = fade_cell (&p, 2, FD_COAST, INFINITY, 0.5, p.raw, 0.0, v, FEW, &k2);
  const int three
      = fade_cell (&p, 3, FD_COAST, INFINITY, 0.5, p.raw, p.raw, v, FEW, &k3);
  int       kb = 0;
  const int again
      = fade_cell (&p, 3, FD_BROKEN, INFINITY, 0.5, p.raw, p.raw, v, FEW, &kb);
  dp_say ("fade, %.0f Hz/s, 0.5 s: lost %d of %d at order 2, %d at order 3, "
          "%d with the coast broken\n",
          p.raw, two, FEW, three, again);
  DP_CHECK (two == FEW);
  DP_CHECK (three == 0 && k3 == 1);
  DP_CHECK (again == 0 && kb == 2);

  /* told the rate roughly it holds; told nothing it never had the carrier */
  for (int td = 0; td < TD_N; td++)
    {
      int       k    = 0;
      const int lost = fade_cell (&p, 3, FD_COAST, INFINITY, 0.5, p.raw,
                                  told_rate (td, p.raw), v, FEW, &k);
      dp_say ("told %s of %.0f Hz/s: lost %d of %d\n", TD_NAME[td], p.raw,
              lost, FEW);
      DP_CHECK (lost == (td == TD_NONE ? FEW : 0));
    }

  /* no rate given: the two errors share one budget (sweep_norate) */
  {
    double    w;
    const int in   = norate_cell (0, 0.04, 0.05, 0.5, v, FEW, &w);
    const int both = norate_cell (0, 0.04, 0.1, 1.0, v, FEW, &w);
    dp_say ("norate at 0.04: lost %d of %d at a sum of 1, %d at 2\n", in, FEW,
            both);
    DP_CHECK (in == 0);
    DP_CHECK (both > 0);
  }

  /* the delay those fades use is what the loop's own lock takes to fall */
  long slowest = 0;
  for (int t = 0; t < FEW; t++)
    {
      loop_t l;
      ship_init (&l, &p, 3, 0x982u + (uint64_t)t);
      const long on = lround (2.0 * p.up_s);
      long       n  = 0;
      for (long i = 0; i < on; i++)
        ship_step (&l, 1.0);
      DP_CHECK (dp_carrier_nda_get_locked (&l.det));
      for (; dp_carrier_nda_get_locked (&l.det) && n < on; n++)
        ship_step (&l, 0.0);
      slowest = n > slowest ? n : slowest;
    }
  dp_say ("flag: the lock fell %ld updates after the signal at the slowest, "
          "of the %ld allowed\n",
          slowest, flag_delay (&p));
  DP_CHECK (slowest <= flag_delay (&p));
  DP_CHECK (slowest > flag_delay (&p) - 2 * (long)p.blk);

  /* M of 4 and 8 have no margin at the floor's Es/N0, where 2 has */
  double need[3];
  for (int i = 0; i < 3; i++)
    need[i] = order3_needs_db (&p, 2 << i, 8000);
  dp_say (
      "need: order 3 needs an Es/N0 of %.1f, %.1f and %.1f dB at M of 2, 4 "
      "and 8\n",
      need[0], need[1], need[2]);
  /* as dp_carrier_nda_set_order()'s doc has them, to its rounding and the
     draws' own spread */
  DP_CHECK_NEAR (need[0], -6.0, 0.3);
  DP_CHECK_NEAR (need[1], 5.8, 0.3);
  DP_CHECK_NEAR (need[2], 11.9, 0.3);

  /* a steered pass: order 2 stands off by rate / ki, order 3 by nothing */
  ramp_cell (&p, 2, 4.0, p.steered, 4, RAMP_S, &m2, &s2, &k2);
  ramp_cell (&p, 3, 4.0, p.steered, 4, RAMP_S, &m3, &s3, &k3);
  dp_loop_filter_state_t lf = { 0 };
  dp_loop_filter_init (&lf, p.bn, 0.707, 1.0);
  const double lag = 360.0 * p.steered / (p.up_s * p.up_s) / lf.ki;
  dp_say ("ramp, %.1f Hz/s: order 2 stands %.2f deg off (rate / ki is %.2f), "
          "order 3 %.2f\n",
          p.steered, m2, lag, m3);
  DP_CHECK (fabs (m2 - lag) < 0.25 * lag);
  DP_CHECK (fabs (m3) < 0.25 * lag);
}

/** The two choices, each on the cell of its sweep where the other one fails:
 *  what CI runs. The loser is the failing case, asserted beside the winner. */
static void
check (void)
{
  enum
  {
    N   = 200,
    FEW = 24
  };
  double        v[N], w;
  const point_t p = point (DP_CCSDS_415_FC_HI);

  /* 0.3 s of lock from a rate seeded 100 Hz/s off, then 0.5 s away */
  start_cell (&p, ST_GROW, 0.3, 100.0, 0.0, v, FEW);
  const double grow = v[FEW / 2];
  start_cell (&p, ST_SEED, 0.3, 100.0, 0.0, v, FEW);
  const double seed = v[FEW / 2];
  dp_say ("start: median error after the fade %.2f Hz growing, %.2f Hz from "
          "the seed\n",
          grow, seed);
  DP_CHECK (grow < seed / 1.5);

  /* a kept rate far off, 50 Hz/s: the hold needs its limit */
  const int held = pullin_cell (&p, BK_HELD, 15.0, 50.0, v, FEW, &w);
  const int ship = pullin_cell (&p, BK_SHIP, 15.0, 50.0, v, FEW, &w);
  dp_say ("pullin, 15 Hz and 50 Hz/s off: lost %d of %d held to lock, %d with "
          "the limit\n",
          held, FEW, ship);
  DP_CHECK (held > FEW / 2);
  DP_CHECK (ship <= FEW / 6);

  /* errors of opposite sign: the loop as it is learns a wrong rate */
  const int asis = pullin_cell (&p, BK_AS_IS, 20.0, -50.0, v, N, &w);
  const int lim  = pullin_cell (&p, BK_SHIP, 20.0, -50.0, v, N, &w);
  dp_say ("pullin, 20 Hz and -50 Hz/s off: lost %d of %d as it is, %d with "
          "the rate held\n",
          asis, N, lim);
  DP_CHECK (asis >= 3);
  DP_CHECK (lim == 0);
}

int
main (int argc, char **argv)
{
  const char *what   = argc > 1 ? argv[1] : "";
  const int   chk    = strcmp (what, "--check") == 0;
  const int   emit   = chk && argc > 2 && strcmp (argv[2], "--emit") == 0;
  const int   trials = argc > 2 && !emit ? atoi (argv[2]) : 1000;
  DP_SAY_TO (emit ? stderr : stdout);
  DP_REQUIRE_MSG (trials > 0, "the draws are a positive count");
  if (argc > 3)
    {
      const int age = atoi (argv[3]);
      DP_REQUIRE_MSG (age >= 0 && age <= (int)AGE_MAX,
                      "the arm sum ends 0 to 7 segments before the update");
      arm_age = (unsigned)age;
    }
  dp_say ("the arm sum's middle is %.2f updates before the update\n",
          0.5 + (double)arm_age / SEG);
  for (int c = 0; c < 2; c++)
    {
      const point_t p = point (c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO);
      dp_say ("point %d: %.1f updates/s, SNR an update %.2f dB, bn %.5f, lock "
              "block %u, counts %u and %u; %.1f Hz/s raw, changing at %.1f "
              "Hz/s^2, %.1f steered\n",
              c, p.up_s, 10.0 * log10 (p.gamma), p.bn, p.blk, p.up, p.down,
              p.raw, p.jerk, p.steered);
      DP_CHECK (dp_state_filter_params_ok (p.bn, 1.0) && p.blk > 1);
    }
  if (chk)
    {
      check ();
      check_shipped ();
      if (emit)
        {
          sweep_slope (20000, 1);
          sweep_need (20000, 1);
          sweep_ramp (4, 1);
          sweep_fade (50, 1);
          sweep_told (50, 1);
          sweep_pullin (50, 1);
          sweep_norate (50, 1);
          max_rate_rows ();
          sweep_hold (4, 1);
          DP_TEST_EMIT_END ("carrier_nda_fade");
        }
      DP_TEST_END ("carrier_nda_fade");
    }
  if (!*what || strcmp (what, "slope") == 0)
    {
      sweep_slope (100000, 0);
      sweep_need (100000, 0);
    }
  if (strcmp (what, "need") == 0)
    sweep_need (100000, 0);
  if (!*what || strcmp (what, "ramp") == 0)
    sweep_ramp (trials / 10 + 1, 0);
  if (strcmp (what, "hold") == 0) /* hours: by name only */
    sweep_hold (trials, 0);
  if (!*what || strcmp (what, "fade") == 0)
    sweep_fade (trials, 0);
  if (!*what || strcmp (what, "told") == 0)
    sweep_told (trials, 0);
  if (!*what || strcmp (what, "start") == 0)
    sweep_start (trials);
  if (!*what || strcmp (what, "rate") == 0)
    sweep_rate (trials);
  if (!*what || strcmp (what, "pullin") == 0)
    sweep_pullin (trials, 0);
  if (!*what || strcmp (what, "norate") == 0)
    sweep_norate (trials, 0);
  DP_TEST_END ("carrier_nda_fade");
}

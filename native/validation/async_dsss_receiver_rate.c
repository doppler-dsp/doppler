/**
 * @file async_dsss_receiver_rate.c
 * @brief How steep a Doppler rate the receiver's second-order carrier loop
 *        starts on and holds, on the 415.1-B-1 scene.
 *
 * A pool's receivers, and one with no refine to start a third-order loop from,
 * track with a second-order loop, and create() refuses them a rate steeper
 * than dp_async_dsss_receiver_max_doppler_rate(): a share of what that loop
 * holds, DP_ASYNC_DSSS_RX_FLAG_RATE_SHARE, at the slope of the detector in
 * this receiver, DP_ASYNC_DSSS_RX_CAR_SLOPE. This prints and holds both.
 *
 * But for `search`, one pool's receiver, seeded at the truth of one emitter on
 * a steady rate, through its own refine and hand-over. The ramp is centered on
 * zero, so its length is kept inside the +/-1,500 Hz the receiver is built
 * for; under `search` its middle is drawn, and it stays inside. A draw draws
 * the frame's start, the data, the noise and the ramp's sign.
 *
 *   slope   the angle the output symbols rest at, half that of the mean of
 *           their squares; `share / sin (2 angle)` is the detector's slope
 *   hold    starts and holds at the limit: started (the five flags up within
 *           START_S of the hand-over), slips (the loop's phase against the
 *           channel's, moved to another lock point), and flags lost after
 *   search  the same, a receiver on its own with no refine, from its own
 *           search on a carrier anywhere in the span, at its own limit
 *   past    both past their limits: how they fail
 *   third   a receiver on its own, third order, at the steepest rate whose
 *           refine leaves the rate out: the start that uses the most of
 *           dp_carrier_nda_start_share()'s budget
 *   pass    the link without pre-compensation: the receiver a user gets there,
 *           from its own search, for a minute of the pass model's steepest
 *           pass (the lowest altitude, overhead, the Earth turning against
 *           it), the peak of its rate in the middle. The code phase and the
 *           frame's start are drawn. `locked` within DP_CCSDS_415_LOCK_S,
 *           then up to the end, with no slip and never let go
 *   pass-norate  its failing case: the rate the refine gives the carrier loop
 *           taken away at every hand-over
 *   limits  no signal: the time `locked` is due in, for the report
 *   later   no signal: how much later than the two-loop receiver's this one's
 *           loops have settled, for the report. Its loop ahead of the
 *           despreader is third order and not second, at the same bandwidth;
 *           the timing loop is the same; and the demodulator's carrier loop,
 *           whose bandwidth and damping are given, is gone
 *
 * Usage:
 *   async_dsss_receiver_rate --check [--emit]     a few draws, asserted (CI)
 *   async_dsss_receiver_rate slope|hold|search|past|third|pass|
 *                            pass-norate [draws [first]]
 *   async_dsss_receiver_rate limits [--emit]
 *   async_dsss_receiver_rate later BN ZETA [--emit]
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/dp_complex.h"
#include "dp_air_test.h"
#include "dp_dsss_test.h"
#include "dp_pass_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PUSH 4096
/** A start has the five flags up this long after the hand-over, s. */
#define START_S 2.0
/** The slope is read from this long after the hand-over, s. */
#define SETTLE_S 0.5

/** A pass's run, s, its peak in the middle. */
#define PASS_S 60.0

typedef struct
{
  double   ho_s;   /* the hand-over, s; -1 for none                    */
  double   lock_s; /* from it to the five flags up; -1 for never       */
  double   held_s; /* from there to the end                            */
  int      slips;  /* moves to another lock point after it             */
  int      drops;  /* pushes after it at which a flag had gone down    */
  double   angle;  /* what the output symbols rest at, radians         */
  uint32_t car_blk, sym_blk;
} run_t;

/** Whose receiver, and what starts its loop. */
typedef enum
{
  POOLED, /* a pool's: second order, seeded, from its refine            */
  OWN,    /* on its own: third order, seeded, from its refine           */
  SEARCH, /* on its own with no refine: second order, from its search   */
  PASS,   /* the raw link's, as a user gets it, on a pass               */
  NO_RATE /* the same, its loop's rate taken away at each hand-over     */
} who_t;
static const char *const WHO[] = { "pool", "own", "search" };

/** The steepest pass in the raw link's scope. */
static dp_pass_t
steepest_pass (void)
{
  const dp_pass_scope_t sc = dp_s415_scope_all ();
  dp_pass_t             p;
  DP_CHECK_MSG (dp_pass_worst (&p, sc.alt_lo, sc.mask_deg),
                "the scope has an overhead pass");
  return p;
}

/** A receiver of the 415.1 point's table but for its C/N0, its rate and
 *  what @p who says. */
static dp_async_dsss_receiver_state_t *
build (const uint8_t *code, double fc, double es, double rate, who_t who,
       const char **why)
{
  const bool        pooled = who == POOLED;
  dp_ccsds_415_rx_t a;
  if (dp_ccsds_415_rx (&a, DP_CCSDS_415_SF, fc, 0.0, true, DP_CCSDS_415_FS,
                       true, DP_CCSDS_415_SYM_TEST, why)
      != 0)
    return NULL;
  dp_async_dsss_receiver_state_t *rx
      = (pooled ? dp__async_dsss_receiver_create_cold
                : dp_async_dsss_receiver_create_why) (
          code, DP_CCSDS_415_SF, a.chip_rate, a.symbol_rate, a.sample_rate,
          a.m, dp_ccsds_415_cn0 (es, DP_CCSDS_415_SYM_TEST), a.pfa, a.pd,
          a.doppler_uncertainty, a.segments, a.sps, a.differential,
          a.refine_max_error_db, a.refine_samples_per_symbol,
          a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
          a.refine_sequential, a.refine_max_n_blocks, a.carrier_freq_hz, 0.0,
          false, dp_ccsds_415_frame_default (), rate,
          a.refine && who != SEARCH, -1, 0, 0.0, why);
  if (rx && pooled)
    (void)dp_async_dsss_receiver_set_pooled (rx, true);
  return rx;
}

/** The limit of the loop such a receiver runs, Hz/s: what create() takes. */
static double
limit (double fc, double es, who_t who)
{
  return dp_async_dsss_receiver_max_doppler_rate (
      dp_ccsds_415_cn0 (es, DP_CCSDS_415_SYM_TEST),
      dp_ccsds_415_chip_rate (fc), DP_CCSDS_415_SF, who != SEARCH);
}

/** The loop's phase less the channel's, cycles in [-0.5, 0.5), at the last
 *  sample the loop has taken. */
static double
phase_error (const dp_async_dsss_receiver_state_t *rx, const dp_air_t *air)
{
  const dp_air_truth_t t
      = dp_air_truth (air, 0, rx->samples_in - rx->car_carry_len);
  const double e = (double)rx->car.nco.phase / 4294967296.0 - t.car_cycles;
  return e - floor (e + 0.5);
}

/** One receiver, told @p told Hz/s, on a carrier moving at @p rate; for the
 *  two of a pass, told nothing and on the pass. */
static int
run (const uint8_t *code, double fc, double es, double told, double rate,
     who_t who, double secs, unsigned seed, run_t *r)
{
  *r = (run_t){ .ho_s = -1.0, .lock_s = -1.0, .angle = NAN };
  const double                    fs = DP_CCSDS_415_FS,
                                  cn0 = dp_ccsds_415_cn0 (es, DP_CCSDS_415_SYM_TEST);
  const double                    sgn     = seed & 1u ? 1.0 : -1.0;
  const int                       on_pass = who == PASS || who == NO_RATE;
  const int                       hears   = who == SEARCH || on_pass;
  dp_async_dsss_receiver_state_t *rx
      = on_pass ? dp_s415_rx_shipped (code, fc, fs, false)
                : build (code, fc, es, told, who, NULL);
  DP_REQUIRE_MSG (rx != NULL, "a rate up to the limit is taken");
  r->car_blk = rx->car_blk;
  r->sym_blk = rx->sym_blk;
  /* A search finds the carrier wherever it is, and how well depends on where
     that is between its bins. */
  uint64_t     rng = (0x982u + (uint64_t)seed) * 0x9e3779b97f4a7c15u;
  const double mid
      = who != SEARCH
            ? 0.0
            : (2.0 * dp_uni64 (&rng) - 1.0)
                  * (0.95 * DP_CCSDS_415_SPAN_HZ - 0.5 * rate * secs);
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, mid - 0.5 * sgn * rate * secs, sgn * rate,
                         cn0, DP_S415_START_DRAWN, 100u + seed);
  dp_air_track_t track = { 0 };
  if (on_pass)
    {
      const dp_pass_t p = steepest_pass ();
      dp_pass_track (&p, fc, p.peak_s - 0.5 * secs, secs + 1.0, NAN, &track);
      e.f0_hz = e.rate_hz_s = 0.0;
      e.track               = &track;
      e.frame_off           = dp_s415_start_sym (100u + seed);
    }
  dp_air_t air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, fs, cn0, 4242u + seed, PUSH));
  float _Complex *x = dp_xmalloc (PUSH * sizeof *x);
  float _Complex *y = dp_xmalloc (PUSH * sizeof *y);
  DP_REQUIRE (dp_air_next (&air, x, PUSH));
  const dp_air_truth_t t0   = dp_air_truth (&air, 0, air.n_out);
  const double         chip = dp_ccsds_415_chip_rate (fc);
  if (hears) /* it has heard the scene from the start */
    (void)dp_async_dsss_receiver_steps (rx, x, PUSH, y, PUSH);
  else
    rx->samples_in = air.n_out;
  DP_REQUIRE (hears
              || dp_async_dsss_receiver_seed (
                     rx,
                     fmod (t0.code_chips - 0.5 * chip / fs + DP_CCSDS_415_SF,
                           DP_CCSDS_415_SF),
                     t0.car_hz, 41.0)
                     == DP_OK);
  double was = 0.0, turned = 0.0, at = 0.0;
  int    tracked     = 0;
  double _Complex z2 = 0.0;
  while ((double)rx->samples_in < secs * fs)
    {
      DP_REQUIRE (dp_air_next (&air, x, PUSH));
      const size_t n = dp_async_dsss_receiver_steps (rx, x, PUSH, y, PUSH);
      const double t = (double)rx->samples_in / fs;
      if (rx->state != DP_ASYNC_DSSS_RX_TRACKING)
        {
          r->drops += r->lock_s >= 0.0; /* let go */
          tracked = 0;
          continue;
        }
      if (who == NO_RATE && !tracked)
        DP_REQUIRE (dp_carrier_nda_set_norm_rate (&rx->car, 0.0) == DP_OK);
      tracked         = 1;
      const double ph = phase_error (rx, &air);
      if (r->ho_s < 0.0)
        {
          r->ho_s = t;
          was     = ph;
        }
      const double d = ph - was;
      turned += d - floor (d + 0.5);
      was = ph;
      if (t > r->ho_s + SETTLE_S)
        for (size_t i = 0; i < n; i++)
          z2 += (double _Complex)y[i] * (double _Complex)y[i];
      const dp_async_dsss_receiver_status_t q
          = dp_async_dsss_receiver_status (rx);
      if (r->lock_s < 0.0)
        {
          if (!q.locked)
            continue;
          r->lock_s = t - r->ho_s;
          at        = turned;
        }
      r->held_s = t - r->ho_s - r->lock_s;
      r->drops += !(q.locked && q.code_locked && q.carrier_locked
                    && q.sync_locked && q.symbol_locked);
      if (fabs (turned - at) > 0.4) /* the lock points are 0.5 apart */
        {
          r->slips++;
          at = turned;
        }
    }
  r->angle = 0.5 * fabs (carg (z2));
  free (x);
  free (y);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  if (on_pass)
    dp_pass_track_free (&track);
  return 0;
}

/** The share of the limit the sweeps run at: the limit itself is taken, and
 *  this keeps its rounding out of it. */
#define AT_LIMIT 0.999

static const double FC[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };

/** How long a ramp may last and stay inside the span, at most @p most s. */
static double
inside (double rate, double most)
{
  return fmin (most, 1.9 * DP_CCSDS_415_SPAN_HZ / rate);
}

/** @p draws runs at @p of times the limit, told no more than the limit.
 *  Prints one row; returns the runs that started, slipped nowhere and kept
 *  every flag. */
static int
hold_cell (const uint8_t *code, double fc, double es, who_t who, double of,
           int draws, int first, double most_s)
{
  const double lim = limit (fc, es, who), rate = of * lim;
  int          lost = 0, slipped = 0, dropped = 0, good = 0;
  double       late = 0.0, least = INFINITY;
  run_t        r = { 0 };
  for (int k = 0; k < draws; k++)
    {
      (void)run (code, fc, es, fmin (rate, AT_LIMIT * lim), rate, who,
                 inside (rate, most_s), (unsigned)(first + k), &r);
      const int up = r.lock_s >= 0.0 && r.lock_s <= START_S;
      lost += !up;
      slipped += up && r.slips > 0;
      dropped += up && r.drops > 0;
      good += up && !r.slips && !r.drops;
      late  = fmax (late, r.lock_s);
      least = fmin (least, r.held_s);
    }
  printf ("%.1f,%.0f,%s,%.3f,%.1f,%u,%u,%d,%d,%d,%d,%.2f,%.1f\n", fc / 1e9, es,
          WHO[who], of, rate, r.car_blk, r.sym_blk, draws, lost, slipped,
          dropped, late, least);
  fflush (stdout);
  return good;
}

static void
hold_header (const char *block)
{
  printf ("# %s\nfc_ghz,esn0_db,start,of_limit,rate_hz_s,carrier_block,"
          "symbol_block,draws,starts_lost,slipped,flag_down,latest_lock_s,"
          "shortest_hold_s\n",
          block);
}

/** The detector's slope at one point, over @p draws runs at the limit. */
static double
slope_cell (const uint8_t *code, double fc, double es, int draws, int first,
            double most_s)
{
  const double lim = limit (fc, es, POOLED), rate = AT_LIMIT * lim;
  const double share = AT_LIMIT * DP_ASYNC_DSSS_RX_FLAG_RATE_SHARE
                       * DP_CARRIER_NDA_HOLD_SHARE
                       * DP_ASYNC_DSSS_RX_CAR_SLOPE;
  double       sum = 0.0, sq = 0.0;
  for (int k = 0; k < draws; k++)
    {
      run_t r;
      (void)run (code, fc, es, rate, rate, POOLED, inside (rate, most_s),
                 (unsigned)(first + k), &r);
      const double s = share / sin (2.0 * r.angle);
      sum += s / draws;
      sq += s * s / draws;
    }
  printf ("%.1f,%.0f,%.1f,%d,%.3f,%.3f\n", fc / 1e9, es, rate, draws, sum,
          sqrt (fmax (0.0, sq - sum * sum)));
  fflush (stdout);
  return sum;
}

/** The steepest rate, Hz/s, at which a receiver on its own still leaves the
 *  rate out of its fine estimate, and the start budget it then uses. */
static double
rate_left_out (const uint8_t *code, double fc, double es, double *share)
{
  double lo = 0.0, hi = 2000.0;
  *share = NAN;
  for (int i = 0; i < 12; i++)
    {
      const double                    mid = 0.5 * (lo + hi);
      dp_async_dsss_receiver_state_t *rx
          = build (code, fc, es, mid, OWN, NULL);
      const int out = rx && rx->fine_on && rx->fine.max_rate == 0.0;
      if (out)
        {
          lo     = mid;
          *share = rx->fine.start_share;
        }
      else
        hi = mid;
      dp_async_dsss_receiver_destroy (rx);
    }
  return lo;
}

static int
third_cell (const uint8_t *code, double fc, double es, int draws, int first,
            double secs)
{
  double       share;
  const double rate = rate_left_out (code, fc, es, &share);
  int          lost = 0, slipped = 0;
  double       late = 0.0;
  for (int k = 0; k < draws; k++)
    {
      run_t r;
      (void)run (code, fc, es, rate, rate, OWN, secs, (unsigned)(first + k),
                 &r);
      const int up = r.lock_s >= 0.0 && r.lock_s <= START_S;
      lost += !up;
      slipped += up && r.slips > 0;
      late = fmax (late, r.lock_s);
    }
  printf ("%.1f,%.0f,%.1f,%.3f,%d,%d,%d,%.2f\n", fc / 1e9, es, rate, share,
          draws, lost, slipped, late);
  fflush (stdout);
  return draws - lost;
}

/** @p draws of @p secs seconds about the pass's peak. Prints one row; returns
 *  the ones `locked` in time that then slipped nowhere and kept every flag. */
static int
pass_cell (const uint8_t *code, double fc, double es, who_t who, int draws,
           int first, double secs)
{
  const dp_pass_t p    = steepest_pass ();
  const double    h    = 0.5 * DP_PASS_DT;
  const double    peak = fabs (dp_pass_f (&p, fc, p.peak_s + h)
                               - dp_pass_f (&p, fc, p.peak_s - h))
                         / DP_PASS_DT;
  int             late = 0, slipped = 0, dropped = 0, good = 0;
  double          last = 0.0, least = INFINITY;
  for (int k = 0; k < draws; k++)
    {
      run_t r;
      (void)run (code, fc, es, 0.0, 0.0, who, secs, (unsigned)(first + k), &r);
      const double t  = r.ho_s + r.lock_s;
      const int    up = r.lock_s >= 0.0 && t <= DP_CCSDS_415_LOCK_S;
      late += !up;
      slipped += up && r.slips > 0;
      dropped += up && r.drops > 0;
      good += up && !r.slips && !r.drops;
      if (up)
        {
          last  = fmax (last, t);
          least = fmin (least, r.held_s);
        }
    }
  printf ("%.1f,%.0f,%s,%.1f,%d,%d,%d,%d,%.2f,%.1f\n", fc / 1e9, es,
          who == PASS ? "refine" : "none", peak, draws, late, slipped, dropped,
          last, least);
  fflush (stdout);
  return good;
}

static const char PASS_HEADER[]
    = "# pass\nfc_ghz,esn0_db,rate_from,peak_hz_s,draws,late,slipped,"
      "flag_down,latest_lock_s,shortest_hold_s\n";
static const char THIRD_HEADER[]
    = "# third\nfc_ghz,esn0_db,rate_hz_s,start_share,draws,starts_lost,"
      "slipped,latest_lock_s\n";
static const char SLOPE_HEADER[]
    = "# slope\nfc_ghz,esn0_db,rate_hz_s,draws,slope,spread\n";

static void
later (const uint8_t *code, double bn, double zeta)
{
  printf ("# later\nfc_ghz,bn_demod,zeta_demod,third_ms,second_ms,demod_ms,"
          "later_ms\n");
  for (int c = 0; c < 2; c++)
    {
      dp_async_dsss_receiver_state_t *rx
          = dp_s415_rx_shipped (code, FC[c], DP_CCSDS_415_FS, true);
      DP_REQUIRE_EXIT (rx != NULL, "the point's receiver");
      dp_carrier_nda_state_t car = rx->car;
      const double           ms  = 1e3 / (rx->chip_rate * (double)rx->spc);
      const double delay = DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (rx->segments);
      DP_CHECK_MSG (car.order == 3, "the point's loop is third order");
      const double third = ms * dp_carrier_nda_settle_time (&car, delay);
      DP_CHECK (dp_carrier_nda_set_order (&car, 2, car.bn) == DP_OK);
      const double second = ms * dp_carrier_nda_settle_time (&car, delay);
      const double demod
          = 1e3 / rx->symbol_rate
            * dp_loop_filter_settle_time (bn, zeta, DP_LOOP_FILTER_SETTLE_EPS);
      DP_CHECK_MSG (isfinite (third) && isfinite (demod) && second > 0.0,
                    "every loop settles");
      printf ("%.1f,%g,%g,%.1f,%.1f,%.1f,%.1f\n", FC[c] / 1e9, bn, zeta, third,
              second, demod, third - second - demod);
      dp_async_dsss_receiver_destroy (rx);
    }
}

static void
check (const uint8_t *code)
{
  hold_header ("hold");
  for (int c = 0; c < 2; c++)
    for (int k = 0; k < 2; k++)
      DP_CHECK_MSG (
          hold_cell (code, FC[c], k ? 7.0 : 4.0, POOLED, AT_LIMIT, 1, 1, 4.0)
              == 1,
          "at the limit it starts, slips nowhere and keeps its "
          "flags");
  /* The pre-compensated link's own rate, a small part of the limit. */
  for (int c = 0; c < 2; c++)
    DP_CHECK_MSG (
        hold_cell (code, FC[c], 4.0, POOLED,
                   DP_CCSDS_415_R_ENV_HZ_S / limit (FC[c], 4.0, POOLED), 1, 1,
                   3.0)
            == 1,
        "the link's own rate is held");
  for (int c = 0; c < 2; c++)
    DP_CHECK_MSG (hold_cell (code, FC[c], 4.0, SEARCH, AT_LIMIT, 1, 1, 4.0)
                      == 1,
                  "from the search alone it starts and holds at its limit");
  for (int c = 0; c < 2; c++)
    DP_CHECK_MSG (hold_cell (code, FC[c], 4.0, POOLED, 3.0, 1, 1, 4.0) == 0,
                  "well past the limit it does not hold");
  printf (THIRD_HEADER);
  DP_CHECK_MSG (third_cell (code, FC[1], 7.0, 1, 1, 3.0) == 1,
                "third order starts at the most of its budget it uses");
  printf (PASS_HEADER);
  DP_CHECK_MSG (pass_cell (code, FC[1], 4.0, PASS, 1, 1, 8.0) == 1,
                "over the peak of the steepest pass it locks and holds");
  DP_CHECK_MSG (pass_cell (code, FC[1], 4.0, NO_RATE, 1, 1, 8.0) == 0,
                "and does not with the loop's rate taken away");
  printf (SLOPE_HEADER);
  const double s = slope_cell (code, FC[1], 4.0, 1, 1, 6.0);
  DP_CHECK_MSG (s > 0.9 * DP_ASYNC_DSSS_RX_CAR_SLOPE
                    && s < 1.1 * DP_ASYNC_DSSS_RX_CAR_SLOPE,
                "the detector's slope is the one the limit rests on");
}

int
main (int argc, char **argv)
{
  const char *what  = argc > 1 ? argv[1] : "--check";
  const int   chk   = strcmp (what, "--check") == 0;
  const int   emit  = argc > 2 && strcmp (argv[argc - 1], "--emit") == 0;
  const int   n     = argc - emit;
  const int   lat   = strcmp (what, "later") == 0;
  const int   draws = n > 2 && !lat ? atoi (argv[2]) : 600;
  const int   first = n > 3 && !lat ? atoi (argv[3]) : 1;
  DP_SAY_TO (emit ? stderr : stdout);
  DP_REQUIRE_MSG (draws > 0 && first >= 0, "draws are a positive count");
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  if (chk)
    {
      check (code);
      if (emit)
        DP_TEST_EMIT_END ("async_dsss_receiver_rate");
      DP_TEST_END ("async_dsss_receiver_rate");
    }
  if (strcmp (what, "limits") == 0)
    printf ("# limits\nlock_s\n%g\n", DP_CCSDS_415_LOCK_S);
  else if (lat)
    {
      DP_REQUIRE_MSG (n == 4, "later takes a bandwidth and a damping");
      later (code, atof (argv[2]), atof (argv[3]));
    }
  else if (strcmp (what, "slope") == 0)
    {
      printf (SLOPE_HEADER);
      for (int c = 0; c < 2; c++)
        for (int e = 0; e < 3; e++)
          (void)slope_cell (code, FC[c], 4.0 + 3.0 * e, draws, first, 20.0);
    }
  else if (strcmp (what, "hold") == 0)
    {
      hold_header ("hold");
      for (int c = 0; c < 2; c++)
        DP_CHECK_MSG (
            hold_cell (code, FC[c], 4.0, POOLED, AT_LIMIT, draws, first, 20.0)
                == draws,
            "at the limit every draw starts and holds");
    }
  else if (strcmp (what, "search") == 0)
    {
      hold_header ("hold");
      for (int c = 0; c < 2; c++)
        DP_CHECK_MSG (
            hold_cell (code, FC[c], 4.0, SEARCH, AT_LIMIT, draws, first, 20.0)
                == draws,
            "at its limit every start from the search holds");
    }
  else if (strcmp (what, "past") == 0)
    {
      /* What gives first: a flag from the refine, the start from a search. */
      hold_header ("past");
      for (int c = 0; c < 2; c++)
        {
          (void)hold_cell (code, FC[c], 4.0, POOLED, 1.6, draws, first, 20.0);
          (void)hold_cell (code, FC[c], 4.0, SEARCH, 2.0, draws, first, 20.0);
        }
    }
  else if (strcmp (what, "third") == 0)
    {
      printf (THIRD_HEADER);
      for (int c = 0; c < 2; c++)
        for (int e = 0; e < 3; e++)
          DP_CHECK_MSG (
              third_cell (code, FC[c], 4.0 + 3.0 * e, draws, first, 4.0)
                  == draws,
              "every start pulls in");
    }
  else if (strcmp (what, "pass") == 0 || strcmp (what, "pass-norate") == 0)
    {
      const who_t who = strcmp (what, "pass") == 0 ? PASS : NO_RATE;
      printf (PASS_HEADER);
      for (int c = 0; c < 2; c++)
        for (int e = 0; e < 2; e++)
          {
            const int good = pass_cell (code, FC[c], e ? 10.0 : 4.0, who,
                                        draws, first, PASS_S);
            DP_CHECK_MSG (who == NO_RATE || good == draws,
                          "every pass is locked in time and held to its end");
          }
    }
  else
    DP_REQUIRE_MSG (
        0,
        "limits, later, slope, hold, search, past, third, pass, pass-norate "
        "or --check");
  if (emit)
    DP_TEST_EMIT_END ("async_dsss_receiver_rate");
  DP_TEST_END ("async_dsss_receiver_rate");
}

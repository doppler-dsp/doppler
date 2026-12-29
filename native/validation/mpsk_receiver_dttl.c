/**
 * @file mpsk_receiver_dttl.c
 * @brief Validation: BPSK symbol timing with the DTTL on both rails and on
 *        the in-phase rail alone, from every starting carrier phase.
 *
 * MpskReceiver builds the in-phase DTTL for BPSK
 * (DP_RATESYNC_TED_DTTL_INPHASE, doppler#3598): once the carrier is removed
 * the other rail holds only noise. Before that the signal can sit on the other
 * rail, where the in-phase detector reads none of it, and the carrier loop
 * needs strobes that hold the symbol. This says whether the two wait for each
 * other: it starts the carrier at 0, 45, 80 and 90 degrees and the strobe
 * anywhere in the symbol, and times how long the strobe takes to settle and
 * how often it leaves the symbol after.
 *
 *   - **Stimulus.** Random +-1 symbols, rectangles SPS samples long with a
 *     fractional start, each edge sample holding the two symbols in
 *     proportion, turned to the starting phase, in complex white noise at
 *     Es/N0. No carrier offset: the pre-despread loop ahead of this one in
 *     the async receiver leaves a phase and no steady rate.
 *   - **Receiver.** dp__mpsk_receiver_create_ted() at AsyncDsssReceiver's
 *     sps 8 and timing bandwidth, with its own carrier loop on at BN_CARRIER.
 *     AsyncDsssReceiver turns that loop off (doppler#982), its symbols coming
 *     on the axis already; here they start at any phase, so it has to be on.
 *     The `both` rows set the timing loop's detector to the DTTL on both
 *     rails after the create, which is the receiver before #3598.
 *   - **Strobe error.** dp__mpsk_receiver_steps_at() gives each symbol's
 *     strobe on the input clock; less the truth, in symbols, it is the
 *     timing error, any whole symbol being on time.
 *   - **Settled.** The first symbol from which HOLD in a row sit within
 *     CENTERED of a whole symbol.
 *   - **Slip.** After that, the error passing three quarters of a symbol
 *     from where it was holding, which moves the hold.
 *
 * The two detectors take the same trials, sample for sample.
 *
 * `--check` holds, at 4 dB and from each phase, that every trial settles
 * inside the NSYM symbols it has and never slips after. Settling alone is
 * not enough: a loop fed noise alone wanders and passes HOLD symbols near a
 * whole one by chance, and then leaves. How much later the in-phase detector
 * settles is printed and not held. The failing case is the in-phase detector
 * with the carrier loop opened at 90 degrees, which has nothing to hold on
 * to: most trials there never settle or slip.
 *
 * ## Gaps (`--gaps N`)
 *
 * Random data with the gaps of a 415.1-B-1 link: DP_CCSDS_415_CODE_ONLY_SYM
 * symbols with no transitions, then data, DP_CCSDS_415_FRAME_SYM in all. That
 * is a period, not a frame: it has no start sequence and no header, and
 * nothing here reads one. A timing loop sees the transitions alone. N
 * periods a row, in runs of RUN_PERIODS from a random phase and strobe; every
 * row takes the same runs, sample for sample. Each row is one timing loop:
 *
 *   both       the DTTL on both rails, bn DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING
 *   inphase    the DTTL on the in-phase rail, the same bn: what
 *              MpskReceiver builds for BPSK
 *
 * A slip while the loops pull in is the loop getting to the signal; one
 * after is a loss of the symbol count. The line between them is the
 * receiver's own, not read from where slips stop: `settle_sym`,
 * dp_mpsk_receiver_get_settle_time(), the timing loop's
 * dp_ratesync_loop_settle_time() plus the carrier loop's, which the
 * in-phase detector waits for. A slip counts at the symbol it completes, a
 * strobe three quarters of a symbol from where it was holding. It holds
 * from the first of HOLD symbols in a row within CENTERED of a whole one,
 * or from both locks, whichever is first.
 *
 *   slips          every slip of the row's starts
 *   slips_half     those after half of settle_sym
 *   slips_after    those after settle_sym: tracking's
 *   slips_twice    those after twice settle_sym
 *   after_window, after_data   slips_after by where in the period the strobe
 *                  last left its hold: the code-only window or the data
 *   after_p50, after_p90, after_last   symbols from settle_sym to them
 *   starts_slipped starts with a slip in slips_after
 *   starts_slipped_only  of them, those the other row's loop, on the same
 *                  samples, ran without one
 *   lock_p50, lock_p90, lock_never   the symbol at which the carrier and
 *                  the timing lock flags have both come up
 *   slips_locked   slips after that symbol, the ones a caller sees
 *   starts_locked  starts with one of those
 *   starts_locked_only  of them, those the other row's loop ran without one
 *   late           starts not holding by settle_sym
 *   tracked_sym    symbols after settle_sym, over every start
 *
 * `drift` is the rms change of the strobe error across a window, `jitter`
 * its rms over the last half of the period's data, both over the whole
 * periods after settle_sym with no slip in them.
 *
 * ## The settle rule (`--settle N`)
 *
 * The four measured numbers of dp_ratesync_settle_rule(), the
 * DP_RATESYNC_SETTLE_* of ratesync_private.h, at 4, 5.5, 7 and 10 dB and
 * timing bandwidths of 0.0025, 0.005 and 0.01. N trials a cell, random data:
 *
 *   jitter, shift  settle, move the strobe D symbols off and set the loop's
 *                  rate to R at the same instant, and count the trials that
 *                  end in the next symbol. The chance is a normal tail,
 *                  Q((0.5 - shift R / bn - D) / sqrt (jitter bn)); one cell at
 *                  R = 0 gives the jitter and one at R = MAP_X bn the shift.
 *   open, scatter  after both locks, wherever the loop's rate is past a tenth
 *                  of bn: the strobe is off by open x rate / bn, `scatter`
 *                  symbols rms about that.
 *
 * `rule_ppm` is the rate the rule returns for the point's window, `meas_ppm`
 * the same formula on the row's own four. `--check` holds, at 4 dB and the
 * shipped bandwidth, that none of the four understates what is measured.
 *
 * ## The timing lock on noise (`--noise N`)
 *
 * N decisions of the BPSK timing lock with no signal, for each pulse: how
 * many pass DP_RATESYNC_LOCK_TRANS_THRESH. Its looks are the symbols whose
 * sign changed, and a sign change picked out of noise reads above 0, so the
 * count is on the receiver's own looks. `--check` holds the rate to
 * DP_RATESYNC_LOCK_PFA; its failing case is the level of the lock that looks
 * at every symbol, 0.311.
 *
 * Usage:  mpsk_receiver_dttl [--check] [--emit] [--trials N] [--esn0 DB]
 *                            [--gaps N] [--seed0 S] [--settle N]
 *                            [--noise N]
 *         (`--emit`: a CSV block, `# dttl`, `# settle`, `# noise`, or
 *          `# gaps` and a row for every slip, `# slip`;
 *          `--seed0`: the first run's seed, so machines split the periods)
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dp_complex.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_private.h"
#include "doppler/ratesync/ratesync_private.h"
#include "dp_rng_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SPS 8
#define BN_CARRIER 0.01 /* the demodulator's own loop, a symbol */
#define NSYM 6000       /* two seconds at 3,000 symbols a second */
#define HOLD 200
#define CENTERED 0.2

static const double phases[] = { 0.0, 45.0, 80.0, 90.0 };
#define N_PH (sizeof phases / sizeof phases[0])

typedef struct
{
  int settled; /* symbols, -1 never */
  int slips;
} trial_t;

static float _Complex g_x[SPS * NSYM], g_y[NSYM + 8];
static double g_at[NSYM + 8];

/* A run draws millions of words, more runs than a 32-bit generator's period
   has room for: every draw here is the 64-bit one's. */
static uint64_t
run_state (uint32_t seed)
{
  return (uint64_t)seed * 0x9e3779b97f4a7c15u;
}

/* Complex noise, E|z|^2 = 1. */
static float _Complex noise (uint64_t *st)
{
  const double re = dp_gauss64 (st);
  const double im = dp_gauss64 (st);
  return (float)(re * M_SQRT1_2) + (float)(im * M_SQRT1_2) * I;
}

static double
render (uint32_t seed, double phase_deg, double esn0_db)
{
  uint64_t     st           = run_state (seed);
  const double tau          = dp_uni64 (&st); /* the first edge, symbols */
  const float  sg           = (float)sqrt (SPS / pow (10.0, esn0_db / 10.0));
  const float _Complex turn = cexpf (I * (float)(phase_deg * M_PI / 180.0));
  float  now = 1.0f, next = -1.0f;
  double edge = tau * SPS;
  for (int i = 0; i < SPS * NSYM; i++)
    {
      float v = now;
      if (edge < i + 1.0)
        {
          const float w = (float)(edge - i);
          v             = w * now + (1.0f - w) * next;
          now           = next;
          next          = dp_uni64 (&st) < 0.5 ? -1.0f : 1.0f;
          edge += SPS;
        }
      g_x[i] = v * turn + sg * noise (&st);
    }
  return tau;
}

static trial_t
run (double tau, int ted, double bn_carrier)
{
  dp_mpsk_receiver_state_t *rx = dp__mpsk_receiver_create_ted (
      2, SPS, 0, DP_MPSK_RX_PULSE_IANDD, DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA,
      DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN, bn_carrier, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
      DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING, DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH,
      0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO,
      DP_RATESYNC_TED_DTTL);
  if (!rx)
    abort ();
  rx->l.timing.ted = ted;
  const size_t n
      = dp__mpsk_receiver_steps_at (rx, g_x, SPS * NSYM, g_y, g_at, NSYM + 8);
  dp_mpsk_receiver_destroy (rx);
  trial_t t    = { -1, 0 };
  int     run0 = 0;
  double  hold = 0.0;
  for (size_t k = 0; k < n; k++)
    {
      /* A symbol's strobe is on time at its center. */
      const double e = (g_at[k] + 0.5) / SPS - tau - 0.5 - (double)k;
      if (t.settled < 0)
        {
          run0 = fabs (e - round (e)) < CENTERED ? run0 + 1 : 0;
          if (run0 == HOLD)
            {
              t.settled = (int)k + 1 - HOLD;
              hold      = round (e);
            }
        }
      else if (fabs (e - hold) > 0.75)
        {
          t.slips++;
          hold = round (e);
        }
    }
  return t;
}

#define RUN_PERIODS 30
#define RUN_SYMS ((long)RUN_PERIODS * DP_CCSDS_415_FRAME_SYM)
/* What the symbol clock can be off by at the point: 1 ppm of its own and
   the search's 1,500 Hz at 2.2 GHz (async-dsss-receiver.md section 1). */
#define RATE_MAX (1e-6 + DP_CCSDS_415_SPAN_HZ / DP_CCSDS_415_FC_LO)

typedef struct
{
  const char *name;
  int         ted;
} loop_t;
static const loop_t loops[] = {
  { "both", DP_RATESYNC_TED_DTTL },
  { "inphase", DP_RATESYNC_TED_DTTL_INPHASE },
};
#define N_LOOPS (sizeof loops / sizeof loops[0])
_Static_assert (N_LOOPS == 2, "the _only columns pair two loops");

typedef struct
{
  double settle_sym;
  long   slips, half, after, twice, after_win, starts, locked;
  long   late, never, lock_never, tracked;
  double drift2, jit2;
  long   n_drift, n_jit;
  int   *settle, *lock; /* a start each; RUN_SYMS never */
  char  *hit;           /* a start each: a slip after both locks */
  char  *hit_after;     /* a start each: a slip after settle_sym */
  int   *lag;           /* slips_after's, symbols after settle_sym */
  size_t n_lag, cap_lag;
} tally_t;

/* --emit: one row a slip, after the gaps block. */
static FILE *g_slips = NULL;

/* One run's samples: periods from a random phase, a random first edge, the
   symbol clock RATE_MAX fast on odd seeds and slow on even. `*first` is the
   place in its period of symbol 0. */
static double
render_periods (float _Complex *x, uint32_t seed, double esn0_db, long *first)
{
  uint64_t     st           = run_state (seed);
  const double tau          = dp_uni64 (&st);
  const double ph           = 2.0 * M_PI * dp_uni64 (&st);
  const double len          = SPS / (1.0 + (seed & 1u ? RATE_MAX : -RATE_MAX));
  const float  sg           = (float)sqrt (SPS / pow (10.0, esn0_db / 10.0));
  *first                    = (long)(dp_uni64 (&st) * DP_CCSDS_415_FRAME_SYM);
  const float _Complex turn = cexpf (I * (float)ph);
  long   k                  = -1; /* the symbol now; `edge` ends it */
  float  now = 1.0f, next = 1.0f;
  double edge = tau * SPS;
  for (long i = 0; i < (long)SPS * RUN_SYMS; i++)
    {
      float v = now;
      if (edge < (double)i + 1.0)
        {
          const float w = (float)(edge - (double)i);
          v             = w * now + (1.0f - w) * next;
          now           = next;
          k++;
          next = (k + 1 + *first) % DP_CCSDS_415_FRAME_SYM
                         < DP_CCSDS_415_CODE_ONLY_SYM
                     ? 1.0f
                 : dp_uni64 (&st) < 0.5 ? -1.0f
                                        : 1.0f;
          edge = tau * SPS + (double)(k + 1) * len;
        }
      x[i] = v * turn + sg * noise (&st);
    }
  return tau;
}

static void
run_periods (const float _Complex *x, double tau, uint32_t seed, long first,
             const loop_t *lp, tally_t *t, long run)
{
  dp_mpsk_receiver_state_t *rx = dp__mpsk_receiver_create_ted (
      2, SPS, 0, DP_MPSK_RX_PULSE_IANDD, DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA,
      DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN, BN_CARRIER, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
      DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING, DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH,
      0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO,
      DP_RATESYNC_TED_DTTL);
  if (!rx)
    abort ();
  rx->l.timing.ted = lp->ted;
  if (lp->ted == DP_RATESYNC_TED_DTTL) /* with the lock that goes with it */
    dp_ratesync_loop_configure_lock_raw (&rx->l.timing, 133, 0.311, 0.311, 2,
                                         6);
  const double settle = dp_mpsk_receiver_get_settle_time (rx);
  const double len    = 1.0 / (1.0 + (seed & 1u ? RATE_MAX : -RATE_MAX));
  long         k = 0, settled = -1, locked = -1, open = -1, left = 0;
  long         n_after = 0;
  int          run0 = 0, held = 0;
  double       hold = 0.0;
  /* The period now open, added to the row when the next one opens: a whole
     one, opened after settle_sym, with no slip. */
  struct
  {
    int    use;
    double e_win, drift, jit;
    long   n_jit;
  } fr          = { 0, NAN, NAN, 0.0, 0 };
  t->settle_sym = settle;
  for (long i = 0; i < RUN_SYMS; i++)
    {
      float _Complex y[4];
      double       at[4];
      const size_t n
          = dp__mpsk_receiver_steps_at (rx, x + i * SPS, SPS, y, at, 4);
      for (size_t j = 0; j < n; j++, k++)
        {
          /* The strobe in transmitted symbols: a center is s + 1/2. Sample
             i is the waveform over [i, i + 1), so its time is i + 1/2. */
          const double s
              = (((double)(i * SPS) + at[j] + 0.5) / SPS - tau) / len;
          const double e = s - 0.5 - (double)k;
          const long   f = ((long)floor (s) + first + DP_CCSDS_415_FRAME_SYM)
                           % DP_CCSDS_415_FRAME_SYM;
          if (settled < 0)
            {
              run0 = fabs (e - round (e)) < CENTERED ? run0 + 1 : 0;
              if (run0 == HOLD)
                {
                  settled = k + 1 - HOLD;
                  if (!held)
                    hold = round (e);
                  held = 1;
                }
            }
          if (locked < 0 && dp_mpsk_receiver_get_locked (rx)
              && dp_mpsk_receiver_get_sync_locked (rx))
            {
              locked = k;
              if (!held)
                hold = round (e);
              held = 1;
            }
          if (!held)
            continue;
          /* A period opens at the first strobe in it, by its count in the
             transmitted stream: a strobe repeated or skipped there opens it
             once. */
          const long nf = ((long)floor (s) + first) / DP_CCSDS_415_FRAME_SYM;
          if (open < 0)
            open = nf;
          if (nf > open)
            {
              if (fr.use)
                {
                  t->jit2 += fr.jit;
                  t->n_jit += fr.n_jit;
                  if (!isnan (fr.drift))
                    {
                      t->drift2 += fr.drift * fr.drift;
                      t->n_drift++;
                    }
                }
              fr.use   = (double)k > settle;
              fr.e_win = e;
              fr.drift = NAN;
              fr.jit   = 0.0;
              fr.n_jit = 0;
              open     = nf;
            }
          if (fabs (e - hold) < CENTERED)
            left = f;
          else if (fabs (e - hold) > 0.75)
            {
              const double lag = (double)k - settle;
              t->slips++;
              t->half += (double)k > 0.5 * settle;
              t->twice += (double)k > 2.0 * settle;
              if (locked >= 0 && k > locked)
                {
                  t->locked++;
                  t->hit[run] = 1;
                }
              if (lag > 0.0)
                {
                  t->after++;
                  n_after++;
                  t->after_win += left < DP_CCSDS_415_CODE_ONLY_SYM;
                  if (t->n_lag == t->cap_lag)
                    {
                      t->cap_lag = t->cap_lag ? 2 * t->cap_lag : 256;
                      t->lag = realloc (t->lag, t->cap_lag * sizeof *t->lag);
                      if (!t->lag)
                        abort ();
                    }
                  t->lag[t->n_lag++] = (int)lag;
                }
              if (g_slips)
                fprintf (g_slips, "%s,%u,%ld,%ld,%ld,%ld,%.6f\n", lp->name,
                         seed, k, settled, locked, left,
                         rx->l.timing.lf.integ);
              hold   = round (e);
              fr.use = 0;
            }
          if (isnan (fr.drift) && f >= DP_CCSDS_415_CODE_ONLY_SYM)
            fr.drift = e - fr.e_win;
          if (f >= (DP_CCSDS_415_FRAME_SYM + DP_CCSDS_415_CODE_ONLY_SYM) / 2)
            {
              fr.jit += (e - hold) * (e - hold);
              fr.n_jit++;
            }
        }
    }
  t->settle[run] = settled < 0 ? RUN_SYMS : (int)settled;
  t->lock[run]   = locked < 0 ? RUN_SYMS : (int)locked;
  t->never += settled < 0;
  t->lock_never += locked < 0;
  t->late += settled < 0 || (double)settled > settle;
  t->starts += n_after > 0;
  t->hit_after[run] = n_after > 0;
  t->tracked += (double)k > settle ? k - (long)settle : 0;
  dp_mpsk_receiver_destroy (rx);
}

static int
by_int (const void *a, const void *b)
{
  return *(const int *)a - *(const int *)b;
}

/* The q quantile of n sorted ints; -1 of none. */
static int
quant (const int *v, size_t n, double q)
{
  return n ? v[(size_t)(q * (double)(n - 1) + 0.5)] : -1;
}

static int
gaps_mode (long periods, uint32_t seed0, double es, int emit)
{
  const long      runs = (periods + RUN_PERIODS - 1) / RUN_PERIODS;
  float _Complex *x    = dp_xmalloc ((size_t)SPS * RUN_SYMS * sizeof *x);
  tally_t         t[N_LOOPS];
  if (emit)
    {
      g_slips = tmpfile ();
      if (!g_slips)
        abort ();
    }
  memset (t, 0, sizeof t);
  for (size_t l = 0; l < N_LOOPS; l++)
    {
      t[l].settle = dp_xmalloc ((size_t)runs * sizeof *t[l].settle);
      t[l].lock   = dp_xmalloc ((size_t)runs * sizeof *t[l].lock);
      t[l].hit    = dp_xmalloc ((size_t)runs);
      memset (t[l].hit, 0, (size_t)runs);
      t[l].hit_after = dp_xmalloc ((size_t)runs);
    }
  for (long r = 0; r < runs; r++)
    {
      long         first = 0;
      const double tau   = render_periods (x, seed0 + (uint32_t)r, es, &first);
      for (size_t l = 0; l < N_LOOPS; l++)
        run_periods (x, tau, seed0 + (uint32_t)r, first, &loops[l], &t[l], r);
    }
  if (emit)
    printf ("# gaps\nesn0_db,loop,seed0,starts,settle_sym,tracked_sym,"
            "slips,slips_half,slips_after,slips_twice,after_window,"
            "after_data,after_p50,after_p90,after_last,starts_slipped,"
            "starts_slipped_only,"
            "slips_locked,starts_locked,starts_locked_only,lock_p50,"
            "lock_p90,lock_never,late,never,settle_p50,settle_p90,"
            "settle_max,drift_rms,jitter_rms\n");
  long hits[N_LOOPS] = { 0 }, only[N_LOOPS] = { 0 },
       after_only[N_LOOPS] = { 0 };
  for (size_t l = 0; l < N_LOOPS; l++)
    for (long r = 0; r < runs; r++)
      {
        hits[l] += t[l].hit[r];
        only[l] += t[l].hit[r] && !t[1 - l].hit[r];
        after_only[l] += t[l].hit_after[r] && !t[1 - l].hit_after[r];
      }
  for (size_t l = 0; l < N_LOOPS; l++)
    {
      tally_t *c = &t[l];
      qsort (c->settle, (size_t)runs, sizeof (int), by_int);
      qsort (c->lock, (size_t)runs, sizeof (int), by_int);
      if (c->n_lag)
        qsort (c->lag, c->n_lag, sizeof (int), by_int);
      const size_t n = (size_t)runs;
      const double d = sqrt (c->drift2 / (double)c->n_drift),
                   j = sqrt (c->jit2 / (double)c->n_jit);
      printf (
          emit ? "%g,%s,%u,%ld,%.0f,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%d,%d,%d,"
                 "%ld,%ld,%ld,%ld,%ld,%d,%d,%ld,%ld,%ld,%d,%d,%d,%.4f,%.4f\n"
               : "  %g dB, %-7s: seeds from %u, %ld starts, settle time "
                 "%.0f, %ld symbols after it; slips %ld, after half of it "
                 "%ld, after it %ld, after twice %ld; after it: window "
                 "%ld, data %ld, 50%% %d, 90%% %d, last %d symbols on, in "
                 "%ld starts, %ld of them this loop's alone; "
                 "after both locks %ld, in %ld starts, %ld of "
                 "them this loop's alone (locks 50%% %d, 90%% "
                 "%d, never %ld); not holding by the settle time %ld, "
                 "never %ld; holds 50%% %d, 90%% %d, most %d; drift %.4f, "
                 "jitter %.4f symbol rms\n",
          es, loops[l].name, seed0, runs, c->settle_sym, c->tracked, c->slips,
          c->half, c->after, c->twice, c->after_win, c->after - c->after_win,
          quant (c->lag, c->n_lag, 0.5), quant (c->lag, c->n_lag, 0.9),
          quant (c->lag, c->n_lag, 1.0), c->starts, after_only[l], c->locked,
          hits[l], only[l], quant (c->lock, n, 0.5), quant (c->lock, n, 0.9),
          c->lock_never, c->late, c->never, quant (c->settle, n, 0.5),
          quant (c->settle, n, 0.9), quant (c->settle, n, 1.0), d, j);
      free (c->settle);
      free (c->lock);
      free (c->hit);
      free (c->hit_after);
      free (c->lag);
    }
  free (x);
  if (emit)
    {
      printf ("# slip\nloop,seed,symbol,settled,locked,left_at_phase,"
              "integ\n");
      rewind (g_slips);
      for (int c; (c = fgetc (g_slips)) != EOF;)
        putchar (c);
      fclose (g_slips);
      DP_TEST_EMIT_END ("mpsk_receiver_dttl --gaps");
    }
  return 0;
}

/* The demodulator as AsyncDsssReceiver builds it, at a timing bandwidth. */
static dp_mpsk_receiver_state_t *
settle_rx (double bn)
{
  dp_mpsk_receiver_state_t *rx = dp__mpsk_receiver_create_ted (
      2, SPS, 0, DP_MPSK_RX_PULSE_IANDD, DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA,
      DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN, BN_CARRIER, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
      bn, DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH, 0.0, 0, DP_MPSK_RX_NUM_PHASES, 1,
      DP_MPSK_RX_AGC_BW_RATIO, DP_RATESYNC_TED_DTTL);
  if (!rx)
    abort ();
  rx->l.timing.ted = DP_RATESYNC_TED_DTTL_INPHASE;
  return rx;
}

/* Whether the strobe ends in the next symbol after it is put `d` symbols off
   with the loop's rate at `r`; -1 when it was not settled before. */
static int
settle_trial (uint32_t seed, double es, double bn, double d, double r)
{
  dp_mpsk_receiver_state_t *rx = settle_rx (bn);
  uint64_t                  st = run_state (seed);
  const float               sg = (float)sqrt (SPS / pow (10.0, es / 10.0));
  const long phase = (long)fmax (700.0, 7.5 / bn); /* symbols: settle, end */
  double     edge = dp_uni64 (&st) * SPS, base = edge, e = 0.0, hold = NAN;
  float      now = 1.0f, next = -1.0f;
  long       k    = 0;
  int        run0 = 0;
  for (long i = 0; i < 2 * phase * SPS; i++)
    {
      if (i == phase * SPS)
        {
          if (isnan (hold) || fabs (e - hold) >= CENTERED)
            {
              dp_mpsk_receiver_destroy (rx);
              return -1;
            }
          /* The signal moves, not the strobe: the same thing to the loop. */
          const double move = (d + (e - hold)) * SPS;
          edge += move;
          base += move;
          rx->l.timing.lf.integ = r;
        }
      float v = now;
      if (edge < (double)i + 1.0)
        {
          const float w = (float)fmax (edge - (double)i, 0.0);
          v             = w * now + (1.0f - w) * next;
          now           = next;
          next          = dp_uni64 (&st) < 0.5 ? -1.0f : 1.0f;
          edge += SPS;
        }
      const float _Complex x = v + sg * noise (&st);
      float _Complex y[2];
      double       at[2];
      const size_t n = dp__mpsk_receiver_steps_at (rx, &x, 1, y, at, 2);
      for (size_t j = 0; j < n; j++, k++)
        {
          e = ((double)i + at[j] + 0.5 - base) / SPS - 0.5 - (double)k;
          if (i < phase * SPS)
            {
              run0 = fabs (e - round (e)) < CENTERED ? run0 + 1 : 0;
              if (run0 >= HOLD)
                hold = round (e);
            }
        }
    }
  dp_mpsk_receiver_destroy (rx);
  return fabs (e - hold) > 0.5;
}

/* The strobe's error against the loop's rate, in units of bn, after both
   locks. sums: n, x^2, x e, e^2. */
static void
settle_open (uint32_t seed, double es, double bn, double *sum)
{
  const double tau = render (seed, 360.0 * dp_uni64 (&(uint64_t){ seed }), es);
  dp_mpsk_receiver_state_t *rx = settle_rx (bn);
  long                      k  = 0;
  int                       up = 0;
  for (long i = 0; i < NSYM; i++)
    {
      float _Complex y[4];
      double       at[4];
      const size_t n
          = dp__mpsk_receiver_steps_at (rx, g_x + i * SPS, SPS, y, at, 4);
      for (size_t j = 0; j < n; j++, k++)
        {
          const double t = ((double)(i * SPS) + at[j] + 0.5) / SPS - tau;
          double       e = t - 0.5 - (double)k;
          e -= round (e);
          up |= dp_mpsk_receiver_get_locked (rx)
                && dp_mpsk_receiver_get_sync_locked (rx);
          const double x = rx->l.timing.lf.integ / bn;
          /* Within 0.45, or the whole symbol it belongs to is not known. */
          if (up && fabs (x) >= 0.1 && fabs (e) < 0.45)
            {
              sum[0] += 1.0;
              sum[1] += x * x;
              sum[2] -= x * e;
              sum[3] += e * e;
            }
        }
    }
  dp_mpsk_receiver_destroy (rx);
}

/* How often one decision of the BPSK timing lock passes its level on noise
   alone, over `want` decisions. The looks are the symbols whose sign changed,
   so this runs the receiver's own choice of them. `old` counts the decisions
   over 0.311, the level of the lock that looks at every symbol. */
static long
noise_passes (int pulse, uint32_t seed, long want, long *old)
{
  dp_mpsk_receiver_state_t *rx = dp__mpsk_receiver_create_ted (
      2, SPS, 0, pulse, DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA,
      DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN, BN_CARRIER, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
      DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING, DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH,
      0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO,
      DP_RATESYNC_TED_DTTL);
  if (!rx)
    abort ();
  uint64_t st  = run_state (seed);
  double   was = rx->l.timing.lock_stat;
  long     n = 0, pass = 0;
  *old = 0;
  while (n < want)
    {
      float _Complex x[SPS], y[4];
      double at[4];
      for (int i = 0; i < SPS; i++)
        x[i] = noise (&st);
      (void)dp__mpsk_receiver_steps_at (rx, x, SPS, y, at, 4);
      const double v = rx->l.timing.lock_stat;
      if (v != was)
        {
          n++;
          pass += v > rx->l.timing.lock.up_thresh;
          *old += v > 0.311;
          was = v;
        }
    }
  dp_mpsk_receiver_destroy (rx);
  return pass;
}

static int
noise_mode (long want, uint32_t seed, int check, int emit)
{
  static const int pulse[2] = { DP_MPSK_RX_PULSE_IANDD, DP_MPSK_RX_PULSE_RRC };
  static const char *name[2] = { "rectangular", "rrc" };
  if (emit)
    printf ("# noise\npulse,seed0,decisions,passes,lo,hi,passes_0p311\n");
  for (int p = 0; p < 2; p++)
    {
      long       old;
      const long k = noise_passes (pulse[p], seed, want, &old);
      double     lo, hi;
      dp_wilson ((double)k, (double)want, &lo, &hi);
      printf (emit
                  ? "%s,%u,%ld,%ld,%.3g,%.3g,%ld\n"
                  : "  timing lock on noise, %s pulse, seed %u: %ld decisions,"
                    " %ld pass (%.2g to %.2g); %ld over 0.311\n",
              name[p], seed, want, k, lo, hi, old);
      if (check)
        {
          DP_CHECK_MSG (lo <= DP_RATESYNC_LOCK_PFA,
                        "noise passes the BPSK timing lock's level no oftener "
                        "than DP_RATESYNC_LOCK_PFA");
          dp_wilson ((double)old, (double)want, &lo, &hi);
          DP_CHECK_MSG (
              lo > DP_RATESYNC_LOCK_PFA,
              "control: at the every-symbol level it passes oftener");
        }
    }
  return 0;
}

#define MAP_X 0.2 /* the rate of the shift's cell, in bn */

/* The chance of a slip by the rule's numbers, from `d` off at MAP rate `x`. */
static double
settle_tail (double jitter, double shift, double bn, double d, double x)
{
  return 0.5 * erfc ((0.5 - shift * x - d) / sqrt (jitter * bn) * M_SQRT1_2);
}

static int
settle_mode (int trials, uint32_t seed0, int check, int emit)
{
  static const double ess[] = { 4.0, 5.5, 7.0, 10.0 };
  static const double bns[]
      = { DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING, 0.0025, 0.01 };
  if (emit)
    printf ("# settle\nesn0_db,bn,seed0,trials,used0,slips0,used1,slips1,"
            "jitter,shift,windows,open,scatter,rule_ppm,meas_ppm\n");
  for (size_t a = 0; a < (check ? 1u : 4u); a++)
    for (size_t b = 0; b < (check ? 1u : 3u); b++)
      {
        const double es = ess[a], bn = bns[b];
        const double sd = sqrt (DP_RATESYNC_SETTLE_JITTER * bn);
        /* One and a half deviations inside the edge, and the edge itself. */
        const double d[2]
            = { 0.5 - 1.5 * sd, 0.5 - DP_RATESYNC_SETTLE_SHIFT * MAP_X };
        long   used[2] = { 0, 0 }, slip[2] = { 0, 0 };
        double z[2], sum[4]                = { 0.0 };
        for (int q = 0; q < 2; q++)
          {
            for (int i = 0; i < trials; i++)
              {
                const int s = settle_trial (seed0 + (uint32_t)i, es, bn, d[q],
                                            q ? MAP_X * bn : 0.0);
                used[q] += s >= 0;
                slip[q] += s > 0;
              }
            DP_REQUIRE (slip[q] > 0 && slip[q] < used[q]);
            z[q] = dp_det_q_inv ((double)slip[q] / (double)used[q]);
          }
        for (int i = 0; i < trials; i++)
          settle_open (seed0 + (uint32_t)i, es, bn, sum);
        DP_REQUIRE (sum[0] > 0.0);
        const double s0 = (0.5 - d[0]) / z[0], jit = s0 * s0 / bn,
                     shift = (0.5 - d[1] - z[1] * s0) / MAP_X,
                     open  = sum[2] / sum[1],
                     scat  = sqrt ((sum[3] - open * sum[2]) / sum[0]);
        double       rule  = 0.0;
        uint32_t     trans;
        DP_REQUIRE (dp_ratesync_settle_rule (bn, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
                                             DP_CCSDS_415_CODE_ONLY_SYM, &rule,
                                             &trans)
                    == DP_OK);
        const double meas
            = (0.5 - 3.72 * sqrt (jit * bn + scat * scat))
              / (DP_CCSDS_415_CODE_ONLY_SYM + (open + shift) / bn);
        printf (emit ? "%g,%g,%u,%d,%ld,%ld,%ld,%ld,%.4f,%.4f,%.0f,%.4f,"
                       "%.4f,%.1f,%.1f\n"
                     : "  settle rule, %g dB, bn %g, seeds from %u, %d "
                       "trials: of %ld settled %ld slip, of %ld %ld; "
                       "jitter %.4f, shift %.4f; %.0f strobes: open %.4f, "
                       "scatter %.4f; rule %.1f ppm, on these %.1f\n",
                es, bn, seed0, trials, used[0], slip[0], used[1], slip[1], jit,
                shift, sum[0], open, scat, rule * 1e6, meas * 1e6);
        for (int q = 0; check && q < 2; q++)
          {
            double lo, hi;
            dp_wilson ((double)slip[q], (double)used[q], &lo, &hi);
            DP_CHECK_MSG (lo <= settle_tail (DP_RATESYNC_SETTLE_JITTER,
                                             DP_RATESYNC_SETTLE_SHIFT, bn,
                                             d[q], q ? MAP_X : 0.0),
                          "the strobe slips no oftener than the settle rule "
                          "allows for");
          }
        if (check)
          {
            DP_CHECK_MSG (open <= DP_RATESYNC_SETTLE_OPEN,
                          "the opening error a rate leaves");
            DP_CHECK_MSG (scat <= DP_RATESYNC_SETTLE_SCATTER,
                          "and its scatter");
          }
      }
  return 0;
}

int
main (int argc, char **argv)
{
  int      check = 0, emit = 0, trials = 2000;
  long     periods  = 0;
  int      settle   = 0;
  long     on_noise = 0;
  uint32_t seed0    = 1;
  double   es       = 4.0;
  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--check") == 0)
        check = 1;
      else if (strcmp (argv[i], "--emit") == 0)
        emit = 1;
      else if (strcmp (argv[i], "--trials") == 0 && i + 1 < argc)
        trials = atoi (argv[++i]);
      else if (strcmp (argv[i], "--gaps") == 0 && i + 1 < argc)
        periods = atol (argv[++i]);
      else if (strcmp (argv[i], "--settle") == 0 && i + 1 < argc)
        settle = atoi (argv[++i]);
      else if (strcmp (argv[i], "--noise") == 0 && i + 1 < argc)
        on_noise = atol (argv[++i]);
      else if (strcmp (argv[i], "--seed0") == 0 && i + 1 < argc)
        seed0 = (uint32_t)strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--esn0") == 0 && i + 1 < argc)
        es = strtod (argv[++i], NULL);
      else
        {
          fprintf (stderr, "refused: %s\n", argv[i]);
          return 2;
        }
    }
  if (check)
    trials = 200;
  DP_REQUIRE (trials > 0);
  DP_REQUIRE (!(check && (periods || settle || on_noise)));
  if (settle > 0)
    {
      const int rc = settle_mode (settle, seed0, 0, emit);
      if (rc || !emit)
        return rc;
      DP_TEST_EMIT_END ("mpsk_receiver_dttl --settle");
    }
  if (on_noise > 0)
    {
      const int rc = noise_mode (on_noise, seed0, 0, emit);
      if (rc || !emit)
        return rc;
      DP_TEST_EMIT_END ("mpsk_receiver_dttl --noise");
    }
  if (periods > 0)
    return gaps_mode (periods, seed0, es, emit);
  DP_SAY_TO (emit ? stderr : stdout);
  static const int teds[2]
      = { DP_RATESYNC_TED_DTTL, DP_RATESYNC_TED_DTTL_INPHASE };
  static const char *name[2] = { "both", "inphase" };
  int               *s[2];
  for (int d = 0; d < 2; d++)
    s[d] = dp_xmalloc ((size_t)trials * sizeof *s[d]);
  if (emit)
    printf ("# dttl\nesn0_db,phase_deg,detector,trials,unsettled,p50_sym,"
            "p90_sym,p99_sym,max_sym,slips,slip_trials,slips_lo_per_s,"
            "slips_hi_per_s,tracked_s\n");
  for (size_t p = 0; p < N_PH; p++)
    {
      int    never[2] = { 0, 0 }, slips[2] = { 0, 0 }, slipped[2] = { 0, 0 };
      double syms[2] = { 0.0, 0.0 };
      for (int i = 0; i < trials; i++)
        {
          const double tau = render ((uint32_t)(i + 1) + 100000u * (uint32_t)p,
                                     phases[p], es);
          for (int d = 0; d < 2; d++)
            {
              const trial_t t = run (tau, teds[d], BN_CARRIER);
              never[d] += t.settled < 0;
              s[d][i] = t.settled < 0 ? NSYM : t.settled;
              slips[d] += t.slips;
              slipped[d] += t.slips > 0;
              syms[d] += t.settled < 0 ? 0 : NSYM - t.settled;
            }
        }
      for (int d = 0; d < 2; d++)
        {
          qsort (s[d], (size_t)trials, sizeof *s[d], by_int);
          double lo, hi;
          dp_wilson (slipped[d], trials, &lo, &hi);
          const double sec = syms[d] / 3000.0;
          const int    p50 = s[d][trials / 2], p90 = s[d][trials * 9 / 10],
                       p99 = s[d][trials * 99 / 100], mx = s[d][trials - 1];
          if (emit)
            printf ("%g,%g,%s,%d,%d,%d,%d,%d,%d,%d,%d,%.5f,%.5f,%.1f\n", es,
                    phases[p], name[d], trials, never[d], p50, p90, p99, mx,
                    slips[d], slipped[d], lo * trials / sec, hi * trials / sec,
                    sec);
          else
            printf ("  %g dB, phase %2.0f, %-7s: settled 50%% %d, 90%% %d, "
                    "99%% %d, most %d symbols; unsettled %d of %d; slips %d "
                    "in %d trials, %.0f s\n",
                    es, phases[p], name[d], p50, p90, p99, mx, never[d],
                    trials, slips[d], slipped[d], sec);
        }
      if (check)
        DP_CHECK_MSG (never[1] == 0 && slips[1] == 0,
                      "the in-phase DTTL settles every trial, and stays");
    }
  if (check)
    {
      DP_REQUIRE (settle_mode (400, 1, 1, 0) == 0);
      DP_REQUIRE (noise_mode (3000, 1, 1, 0) == 0);
      int lost = 0;
      for (int i = 0; i < 50; i++)
        {
          const trial_t t = run (render ((uint32_t)(i + 1), 90.0, es),
                                 DP_RATESYNC_TED_DTTL_INPHASE, 0.0);
          lost += t.settled < 0 || t.slips > 0;
        }
      printf ("  carrier loop opened at 90: %d of 50 never settle or slip\n",
              lost);
      DP_CHECK_MSG (lost > 25, "control: with the carrier held a quarter turn "
                               "off, most trials never settle or slip");
    }
  for (int d = 0; d < 2; d++)
    free (s[d]);
  if (emit)
    DP_TEST_EMIT_END ("mpsk_receiver_dttl");
  if (!check)
    return 0;
  DP_TEST_END ("mpsk_receiver_dttl");
}

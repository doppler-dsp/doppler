/**
 * @file async_dsss_receiver_refine.c
 * @brief The refine at the 415.1-B-1 point: how often it decides on noise,
 *        and what it hands over.
 *
 * The refine (docs/design/async-dsss-receiver.md §4.7) despreads a seed
 * and, at its dwell, runs the fine estimate once on the squared sums. It is
 * handed over when it passes its check; else the seed is refused and the
 * receiver searches again (doppler#3791). The check is one test a dwell, so
 * the design's per-dwell false-alarm rate is the receiver's pfa.
 *
 * Stimulus: the use-case scene, native/tests/dp_air_test.h, at the 415.1
 * point (11 MSa/s, 3,000 sym/s, the 275-in-1,000 code-only window), C/N0
 * at the antenna. Receiver: the specification's configuration, seeded by
 * hand (dp_async_dsss_receiver_seed()) as the search would seed it.
 *
 * NOISE. The scene with no emitter, the noise at the design C/N0's
 * reference. Each dwell: a reset, a seed at a drawn code phase and a drawn
 * Doppler in +/-1,500 Hz, then the receiver fed until it leaves refining.
 * Whether the fine check passed (get_handover_source()): the rate with its
 * Wilson 95% interval against pfa.
 *
 * HAND-OVER. The emitter on the air, static or on a +/-R_env ramp
 * (dp_s415_r_env(), the residual's rate the receiver meets; the
 * sign by seed), at the floor (4 dB) and 7 dB. Each dwell is seeded on the
 * truth's code phase at that sample, as the receiver's code NCO would read
 * it (half a receive sample before the continuous phase, the dwell-start
 * convention of rx.phase.code), and on the truth's Doppler plus an offset
 * from a grid of OFFSETS across one search row; the emitters' own offsets
 * are RF_OFFSETS points evenly inside the use case's +/-1,500 Hz
 * (DP_CCSDS_415_SPAN_HZ), and each dwell's stream starts at a drawn point
 * of a symbol and of two frames, so a data transition falls anywhere in the
 * refine's first code period (doppler#4044). Recorded against the
 * channel's own offset at the hand-over sample: the error of what was
 * handed over.
 *
 * Asserted, the same in the sweep and --check: every dwell leaves
 * refining (a hand-over or a refusal, never stuck); a hand-over is the fine
 * estimate and nothing else, and every other dwell's seed is refused; and on
 * noise the check's rate is not shown to exceed its design: its interval
 * starts at or under pfa. Printed: the rate,
 * and the hand-over errors as median, 90th percentile and worst.
 * --check: 2.8 GHz, 300 noise dwells and the static 7 dB hand-over grid
 * at one noise seed.
 *
 * `--fallback-sweep` runs only the hand-over ring's fallback sweep
 * (fallback_sweep() below): how many noise geometries make the refine
 * decide further past its estimate than the ring holds. It measures and
 * prints; it gates nothing.
 *
 * `--noise-only` runs the noise dwells and no hand-over: the certified
 * report's gated run (section 2.4), with --check and --emit. `--fc GHZ`
 * keeps one of the two carriers, and `--rates` emits each carrier's counts
 * in place of a row a dwell: the report's committed run is
 * `--noise-only --rates --emit --dwells 96000`. That the check's rate is
 * not shown to exceed its design is asserted there too. At that size it
 * is a count of at most 115 of each carrier's 96,000, and a check counting
 * one cell a sum (doppler#3293) gave 185 and 164. It is a regression check:
 * that the fine check's rate is under its design is shown on the estimator
 * alone, by native/validation/ppe_noise_threshold.c.
 *
 * `--signal-rates` is the other side: how often a real signal at the design
 * C/N0 (the 4 dB floor) is refused. The hand-over dwells above, static and on
 * the ramp, N of them a cell (--dwells, a multiple of RF_OFFSETS), each cell's
 * counts emitted. Asserted: no cell's refusals are shown to exceed
 * 1 - DP_ASYNC_DSSS_RX_FINE_P_HO, the miss the fine hand-over is designed for
 * (the interval starts at or under it), and only the fine estimate is tracked.
 *
 * `--search-noise` is the same question asked end to end: the receiver's
 * own search on noise alone, for SECS seconds a stream and STREAMS streams a
 * carrier, each seed a false detection the search made itself. Asserted: the
 * streams held false seeds at all, each is refused or handed over by the
 * fine estimate, and hand-overs are not shown to exceed the check's design
 * rate. The tests the search made, its own count of decided dwells, are
 * printed, and at each carrier its false detections a test are not shown to
 * exceed the receiver's pfa (doppler#4042). The control: the same test
 * rejects 1.8 times pfa, what a threshold priced over too few cells gave
 * (doppler#2218), on as many tests. It is the report's committed run. A seed
 * the check passes is tracked until the receiver's own release, in the 415.1
 * defaults, and watched as `--track-noise` watches it.
 *
 * `--track-noise` asks what no search on noise can: whether `locked` comes up
 * while the receiver tracks noise (doppler#3143). So few false seeds pass the
 * fine check that its rate, the receiver's pfa, is raised here to RF_PASS_ALL
 * once the receiver is built, where nothing but that one decision reads it.
 * All else is the 415.1 receiver: the same seed, estimate, hand-over and
 * third-order loops, and its release after DP_CCSDS_415_FADE_HOLD_S. Each of
 * `--seeds N` a carrier is given a code phase and a Doppler anywhere in the
 * searched range, both drawn, on noise of its own, and is followed until the
 * receiver lets go by itself. Every RF_LOOK samples, under a code period, the
 * flags are read: how often each came up and for how long, and the most of the
 * four tests up at once. Asserted: every seed is tracked and let go, but for
 * the few that even that rate refuses, which are named and counted, and
 * `locked` rose zero times; the report asserts too that a single flag came up
 * in the whole run, else nothing was watched. A rise prints its seed, which
 * `--seed0 D --seeds 1` runs again. With `--signal` a real one at the 4 dB
 * floor stands on each seed's place, and `locked` must rise: the control, by
 * the same loop and count, in a run of its own. `--fc` keeps one carrier and
 * `--shard i/n` every n-th seed. --check runs a few of both.
 * `--raw` builds the receiver of the link with no pre-compensation, whose
 * range is +/-DP_CCSDS_415_RAW_SPAN_PPM of the carrier; `--search-noise` takes
 * it too.
 *
 * `--hits` asks whether the fine estimate is right (doppler#4006). A cell is
 * a carrier, an Es/N0 of 4 to 0 dB at the antenna (the receiver stays
 * designed at 4), static or on the +/-R_env ramp, and a range of starting
 * errors:
 *   - `search`: what the receiver's own search makes, unseeded: its first
 *     hit on the emitter, a hit more than a chip off in code phase (a false
 *     one) passed over and counted, passed_over. The one range the receiver
 *     produces by itself; the others are drawn evenly and given by hand;
 *   - `row`: within one search row, as the hand-over dwells above;
 *   - `bound`: across the design's bound, twice the +/-1,500 Hz span
 *     (3,000 Hz: a signal at one end taken at the other);
 *   - `past`: beyond the bound, on either side, up to K / (M T), one alias
 *     of the fine estimate.
 * The estimate is RIGHT within DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ, at the
 * receiver's own loop bandwidth, of the channel's offset at the hand-over
 * sample: the error the carrier loop is designed to pull in. Counted per
 * cell, a partition of its dwells: right (handed over, and right), wrong
 * (handed over, and not) and refused; and beside them how many twentieths of
 * a symbol the seeds fell in, how many of a code period the next symbol
 * edges did, and in how many dwells the signal's sign turned in the middle
 * half of the refine's first code period, where it cancels that period's sum.
 * An edge between equal bits, or inside the code-only window, where the search
 * finds most of its hits, turns nothing. Asserted: at 200 dwells some turned
 * and the seeds fell in every twentieth of a symbol, and at 1,000 the edges
 * in every twentieth of a code period;
 * every dwell leaves refining, what is handed over is the fine estimate, and
 * the three are the dwells. With --check, on the receiver's own hits at the 4
 * dB floor, on the ramp, at both carriers, also that it is right on every one;
 * the same test must reject a cell of `past`, where seeds are refused.
 * `--dwells N` a cell, whole RF_OFFSETS grids; `--fc` and `--esn0` keep one
 * carrier and one Es/N0, so a sweep runs its cells side by side.
 *
 * Usage:  validate_async_dsss_receiver_refine [--check] [--emit]
 *             [--dwells N] [--noise-only [--fc GHZ] [--rates]]
 *             [--fallback-sweep] [--signal-rates [--fc GHZ]]
 *         validate_async_dsss_receiver_refine --hits [--emit] [--dwells N]
 *             [--fc GHZ] [--esn0 DB] [--range search|row|bound|past]
 *         validate_async_dsss_receiver_refine --hits --check
 *         validate_async_dsss_receiver_refine --search-noise [--emit]
 *             [--raw] [--fc GHZ] [--streams N] [--secs S]
 *         validate_async_dsss_receiver_refine --track-noise [--signal]
 *             [--raw] [--emit] [--seeds N] [--seed0 D] [--shard i/n]
 *             [--fc GHZ]
 */
#include "async_dsss_receiver_common.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "dp_air_test.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RF_PUSH 4096u
#define RF_DWELLS 2000u
#define RF_CHECK_DWELLS 300u
#define RF_OFFSETS 20u
#define RF_NOISE_SEEDS 4u
#define RF_MAX_S 3.0  /* a refine longer than this is stuck */
#define RF_LOOK 2048u /* samples between two looks at the flags: 0.19 ms */
#define RF_LEAD 16    /* looks before a seed: 3 ms */
#define RF_PASS_ALL 0.999999 /* the fine check's rate: it passes noise */
#define RF_SEEDS 2000u
#define RF_CHECK_SEEDS 5u
#define RF_CHECK_SIGNALS 1u
#define RF_LET_GO_S 60.0 /* a track of noise longer than this is stuck */
#define RF_SIGNAL_S 2.0  /* how long a real signal is watched */

static dp_async_dsss_receiver_state_t *
rf_rx (const uint8_t *code, double fc)
{
  return dp_s415_rx (code, fc, true);
}

/* Feed `rx` from `air` until it leaves refining; the samples fed, or 0 if
   it was still refining after RF_MAX_S. */
static uint64_t
rf_until_decided (dp_async_dsss_receiver_state_t *rx, dp_air_t *air,
                  float complex *x, float complex *out, size_t ocap)
{
  const uint64_t max = (uint64_t)(RF_MAX_S * DP_CCSDS_415_FS);
  uint64_t       fed = 0;
  while (rx->state == DP_ASYNC_DSSS_RX_REFINING && fed < max)
    {
      DP_REQUIRE (dp_air_next (air, x, RF_PUSH));
      (void)dp_async_dsss_receiver_steps (rx, x, RF_PUSH, out, ocap);
      fed += RF_PUSH;
    }
  return rx->state == DP_ASYNC_DSSS_RX_REFINING ? 0 : fed;
}

/* The Doppler either receiver searches, one side, Hz. */
static double
rf_span (double fc, int raw)
{
  return raw ? DP_CCSDS_415_RAW_SPAN_PPM * 1e-6 * fc : DP_CCSDS_415_SPAN_HZ;
}

/* What is read at each look: four tests, the fourth under its two names,
   whether the timing rate has settled, and the answer, `locked`. */
enum
{
  RF_CODE,
  RF_CARRIER,
  RF_TIMING,
  RF_SYMBOL,
  RF_DEMOD,
  RF_SETTLED,
  RF_LOCKED,
  RF_FLAGS
};
#define RF_TESTS 4 /* RF_CODE to RF_SYMBOL */
static const char *const rf_flag[RF_FLAGS]
    = { "code", "carrier", "timing", "symbol", "demod", "settled", "locked" };

typedef struct
{
  size_t   rises[RF_FLAGS];
  uint64_t up[RF_FLAGS]; /* samples each was up, by whole looks */
  int      was[RF_FLAGS];
  int      most;  /* of the four tests, up at one look */
  uint64_t three; /* samples with three of them up or more */
} rf_watch_t;

/* One look, after `len` more samples. Out of tracking every flag is down. */
static void
rf_look (const dp_async_dsss_receiver_state_t *rx, size_t len, rf_watch_t *w)
{
  const dp_async_dsss_receiver_status_t q = dp_async_dsss_receiver_status (rx);
  const int tr            = q.state == DP_ASYNC_DSSS_RX_TRACKING;
  const int now[RF_FLAGS] = { tr && q.code_locked,
                              tr && q.carrier_locked,
                              tr && q.sync_locked,
                              tr && q.symbol_locked,
                              tr && q.demod_carrier_locked,
                              tr && rx->rx->l.timing.settled,
                              q.locked };
  int       n             = 0;
  for (int i = 0; i < RF_FLAGS; i++)
    {
      w->rises[i] += now[i] && !w->was[i];
      w->up[i] += now[i] ? len : 0;
      w->was[i] = now[i];
      n += i < RF_TESTS && now[i];
    }
  w->most = n > w->most ? n : w->most;
  w->three += n >= RF_TESTS - 1 ? len : 0;
}

static void
rate_row (const char *what, size_t k, size_t n, double design, int emit)
{
  double lo, hi;
  dp_wilson ((double)k, (double)n, &lo, &hi);
  if (!emit)
    printf ("    %-34s %4zu of %zu = %.2e [%.2e, %.2e], design %.1e\n", what,
            k, n, (double)k / (double)n, lo, hi, design);
  DP_CHECK_MSG (lo <= design,
                "no false-alarm rate is shown to exceed its design");
}

/* NOISE: `n` dwells at carrier `fc`; emitted a row a dwell, or with `rates`
   as the carrier's counts. */
static int
noise_rows (const uint8_t *code, double fc, size_t n, int emit, int rates)
{
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  dp_air_t air;
  DP_REQUIRE (
      dp_air_init (&air, NULL, 0, DP_CCSDS_415_FS, cn0, 4242u, RF_PUSH));
  dp_async_dsss_receiver_state_t *rx = rf_rx (code, fc);
  DP_REQUIRE (rx != NULL);
  const double   pfa   = rx->pfa;
  const size_t   ocap  = 1u << 14;
  float complex *x     = dp_xmalloc (RF_PUSH * sizeof *x);
  float complex *out   = dp_xmalloc (ocap * sizeof *out);
  uint32_t       st    = trial_rng ((uint32_t)(fc / 1e8));
  size_t         stuck = 0, refused = 0;
  size_t         src[4]  = { 0, 0, 0, 0 };
  uint64_t       fed_sum = 0;
  if (emit && !rates)
    printf ("# noise\nfc_ghz,dwell,ho_src,samples\n");
  for (size_t d = 0; d < n; d++)
    {
      dp_async_dsss_receiver_reset (rx);
      const double ph = 1023.0 * dp_uni (&st);
      const double dop
          = -DP_CCSDS_415_SPAN_HZ + 2.0 * DP_CCSDS_415_SPAN_HZ * dp_uni (&st);
      DP_REQUIRE (dp_async_dsss_receiver_seed (rx, ph, dop, cn0) == DP_OK);
      const uint64_t fed = rf_until_decided (rx, &air, x, out, ocap);
      stuck += fed == 0;
      const int hs = dp_async_dsss_receiver_get_handover_source (rx);
      if (hs >= 0 && hs < 4)
        src[hs]++;
      refused += rx->refused_hits == 1 && hs == DP_ASYNC_DSSS_RX_HO_NONE
                 && rx->state != DP_ASYNC_DSSS_RX_TRACKING;
      fed_sum += fed;
      if (emit && !rates)
        printf ("%.1f,%zu,%d,%llu\n", fc / 1e9, d, hs,
                (unsigned long long)fed);
    }
  DP_CHECK_MSG (stuck == 0, "every noise dwell leaves refining");
  DP_CHECK_MSG (refused == n - src[DP_ASYNC_DSSS_RX_HO_FINE],
                "every noise dwell the fine check does not pass is refused");
  if (emit && rates)
    printf ("%.1f,%zu,%zu,%zu,%.4f\n", fc / 1e9, n, refused,
            src[DP_ASYNC_DSSS_RX_HO_FINE],
            (double)fed_sum / (double)n / DP_CCSDS_415_FS);
  if (!emit)
    printf ("  noise at %.1f GHz: %zu dwells (seed refused %zu, handed over "
            "%zu)\n",
            fc / 1e9, n, refused, src[DP_ASYNC_DSSS_RX_HO_FINE]);
  rate_row ("fine estimate passes its check", src[DP_ASYNC_DSSS_RX_HO_FINE], n,
            pfa, emit);
  free (x);
  free (out);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  return 0;
}

/* SEARCH ON NOISE: `streams` streams of `secs` seconds a carrier, noise
   alone, the receiver seeding itself. A seed is the search leaving
   searching; a hand-over is counted by its source, and what is handed over is
   tracked until the receiver lets go by itself, its flags watched. */
static int
search_noise (const uint8_t *code, unsigned streams, double secs, int raw,
              double only_fc, int emit)
{
  static const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const double        cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const size_t   ocap   = 1u << 14;
  const size_t   pushes = (size_t)(secs * DP_CCSDS_415_FS / RF_LOOK);
  float complex *x      = dp_xmalloc (RF_LOOK * sizeof *x);
  float complex *out    = dp_xmalloc (ocap * sizeof *out);
  size_t         seeds = 0, refused = 0;
  size_t         tests[2] = { 0, 0 }, hits[2] = { 0, 0 };
  double         pfa = 0.0;
  if (emit)
    printf ("# search_noise\n"
            "fc_ghz,raw,stream,secs,tests,seeds,refused,fine,open,tracked_s,"
            "locked_rises,locked_s\n");
  for (int f = 0; f < 2; f++)
    for (unsigned s = 0; (only_fc == 0.0 || only_fc == fcs[f]) && s < streams;
         s++)
      {
        dp_air_t air;
        DP_REQUIRE (dp_air_init (&air, NULL, 0, DP_CCSDS_415_FS, cn0,
                                 9001u + 2u * s + (unsigned)f, RF_LOOK));
        dp_async_dsss_receiver_state_t *rx
            = dp_s415_rx_shipped (code, fcs[f], DP_CCSDS_415_FS, !raw);
        DP_REQUIRE (rx != NULL);
        pfa          = rx->pfa;
        size_t     n = 0, no = 0, fine = 0;
        size_t     made = 0;
        rf_watch_t w;
        uint64_t   tracked = 0;
        memset (&w, 0, sizeof w);
        for (size_t k = 0; k < pushes; k++)
          {
            const int      was = rx->state;
            const uint64_t d0  = rx->acq->search->dwells;
            DP_REQUIRE (dp_air_next (&air, x, RF_LOOK));
            (void)dp_async_dsss_receiver_steps (rx, x, RF_LOOK, out, ocap);
            const int      now = rx->state;
            const uint64_t d1  = rx->acq->search->dwells;
            /* A push is shorter than a dwell, so it decides one at most. The
               count restarts with the search, so a detection, the end of
               its own dwell, is counted by the state it leaves. */
            made += (d1 != d0 && d1 != 0)
                    || (was == DP_ASYNC_DSSS_RX_SEARCHING && now != was);
            n += was == DP_ASYNC_DSSS_RX_SEARCHING && now != was;
            no += was == DP_ASYNC_DSSS_RX_REFINING
                  && now == DP_ASYNC_DSSS_RX_SEARCHING;
            fine += now == DP_ASYNC_DSSS_RX_TRACKING && now != was
                    && dp_async_dsss_receiver_get_handover_source (rx)
                           == DP_ASYNC_DSSS_RX_HO_FINE;
            tracked += now == DP_ASYNC_DSSS_RX_TRACKING ? RF_LOOK : 0;
            rf_look (rx, RF_LOOK, &w);
          }
        const size_t open = rx->state == DP_ASYNC_DSSS_RX_REFINING;
        DP_CHECK_MSG (n == no + fine + open,
                      "every false seed is refused or handed over by the "
                      "fine estimate");
        DP_CHECK_MSG (w.rises[RF_LOCKED] == 0, "`locked` never rose on noise");
        if (emit)
          printf ("%.1f,%d,%u,%.0f,%zu,%zu,%zu,%zu,%zu,%.3f,%zu,%.4f\n",
                  fcs[f] / 1e9, raw, s, secs, made, n, no, fine, open,
                  (double)tracked / DP_CCSDS_415_FS, w.rises[RF_LOCKED],
                  (double)w.up[RF_LOCKED] / DP_CCSDS_415_FS);
        seeds += n - open;
        tests[f] += made;
        hits[f] += n;
        refused += no;
        dp_async_dsss_receiver_destroy (rx);
        dp_air_free (&air);
      }
  /* The control: a run that met no false seed has shown nothing. */
  DP_CHECK_MSG (seeds > 0, "the search made false seeds to refuse");
  if (!emit)
    printf ("  search on noise: %.0f s, %zu false seeds, %zu refused\n",
            (only_fc == 0.0 ? 2.0 : 1.0) * streams * secs, seeds, refused);
  if (seeds > 0)
    rate_row ("a false seed is handed over", seeds - refused, seeds, pfa,
              emit);
  for (int f = 0; f < 2; f++)
    {
      if (only_fc != 0.0 && only_fc != fcs[f])
        continue;
      DP_CHECK_MSG (tests[f] > hits[f], "the search made tests");
      if (!emit)
        printf ("  %.1f GHz: ", fcs[f] / 1e9);
      rate_row ("the search declares on noise", hits[f], tests[f], pfa, emit);
      /* Only a run long enough to show it: a short one asserts less. */
      double lo, hi;
      dp_wilson (1.8 * pfa * (double)tests[f], (double)tests[f], &lo, &hi);
      if (secs * streams >= 5400.0)
        DP_CHECK_MSG (lo > pfa, "the control: 1.8 times pfa is rejected");
    }
  free (x);
  free (out);
  return 0;
}

static int
cmp_dbl (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

static void
err_col (const char *what, double *v, size_t n)
{
  size_t m = 0;
  for (size_t i = 0; i < n; i++)
    if (!isnan (v[i]))
      v[m++] = fabs (v[i]);
  if (!m)
    {
      printf ("      %-14s none decided\n", what);
      return;
    }
  qsort (v, m, sizeof *v, cmp_dbl);
  printf ("      %-14s %3zu decided, |err| %.1f / %.1f / %.1f Hz\n", what, m,
          v[m / 2], v[(size_t)(0.9 * (double)m)], v[m - 1]);
}

/* What one dwell's seed and its hand-over were, beside the error. */
typedef struct
{
  double reach;     /* the error the carrier loop pulls in              */
  double seed_err;  /* the seed's own error, at the sample it was given */
  size_t passed;    /* false hits passed over before the seed           */
  double sym_at;    /* where in a symbol the seed's sample lies, [0, 1) */
  double edge_at;   /* the next symbol edge, over the refine's first
                       code period: 0.5 is its middle, past 1 outside it */
  int turns;        /* 1: the signal's sign turns at that edge, and the edge is
                       in the middle half of that period: what cancels its
                       sum (doppler#4044) */
  int    in_window; /* 1: the seed's sample is in the code-only window */
  double edge_code; /* that edge's own place in the code period, [0, 1) */
} rf_hit_t;

/* Feed an unseeded `rx` until its own search hits the emitter; the hit's
   Doppler. A false hit (its code phase more than a chip from the truth's) is
   passed over by resetting the receiver, and counted in `passed`. */
static double
rf_search_hit (dp_async_dsss_receiver_state_t *rx, dp_air_t *air, double chip,
               float complex *x, float complex *out, size_t ocap,
               size_t *passed)
{
  const uint64_t max = air->n_out + (uint64_t)(20.0 * DP_CCSDS_415_FS);
  while (air->n_out < max)
    {
      while (rx->state == DP_ASYNC_DSSS_RX_SEARCHING && air->n_out < max)
        {
          DP_REQUIRE (dp_air_next (air, x, RF_PUSH));
          (void)dp_async_dsss_receiver_steps (rx, x, RF_PUSH, out, ocap);
        }
      if (rx->state != DP_ASYNC_DSSS_RX_REFINING)
        break;
      /* The seed names the sample its refine started at. */
      const double truth
          = dp_air_truth (air, 0, air->n_out - rx->refine_samples_fed)
                .code_chips
            - 0.5 * chip / DP_CCSDS_415_FS;
      const double apart = remainder (rx->seed_chip_phase - truth, 1023.0);
      if (fabs (apart) <= 1.0)
        return rx->seed_doppler_hz_est;
      ++*passed;
      dp_async_dsss_receiver_reset (rx);
    }
  DP_REQUIRE_MSG (0, "the search finds the emitter within 20 s");
  return NAN;
}

/* A dwell's payload, bits: 6 s of data symbols and more. */
#define RF_BITS 20000u

/* One hand-over dwell: the emitter at the 415.1 point, the receiver seeded
   on the truth's code phase and the truth's Doppler plus `off`, or, with
   `off_hz` NAN, plus `off_frac` search rows, or, with it infinite, by its own
   search. Returns the
   error of what was handed over against the channel's offset at the hand-over
   sample (NAN if it stuck, or the seed was refused) and the source (NONE for
   a refusal, -1 if it stuck), and in `hit`, unless NULL, the seed's own. */
static int
one_handover (const uint8_t *code, double fc, double cn0, double rate,
              uint32_t s, size_t o, double off_frac, double off_hz,
              double *err, int *src, rf_hit_t *hit)
{
  const double                    chip = dp_ccsds_415_chip_rate (fc);
  const size_t                    ocap = 1u << 14;
  float complex                  *x    = dp_xmalloc (RF_PUSH * sizeof *x);
  float complex                  *out  = dp_xmalloc (ocap * sizeof *out);
  dp_async_dsss_receiver_state_t *rx   = rf_rx (code, fc);
  DP_REQUIRE (rx != NULL);
  const double off
      = isnan (off_hz) ? rx->acq->search->doppler_res_hz * off_frac : off_hz;
  dp_air_emitter_t e = dp_s415_emitter (
      code, fc,
      -DP_CCSDS_415_SPAN_HZ
          + 2.0 * DP_CCSDS_415_SPAN_HZ * ((double)o + 0.5)
                / (double)RF_OFFSETS,
      rate == 0.0 ? 0.0 : (s & 1u ? rate : -rate), cn0,
      /* a start a dwell: the emitter's seed is one for
         all the offsets */
      dp_s415_start_s (9001u + 31u * s + (uint32_t)o), 100u + s);
  e.frame_off = dp_s415_start_sym (9001u + 31u * s + (uint32_t)o);
  /* The harness's own payload, so it knows where the sign turns; more than
     the search and the refine can use, which the read below requires. */
  uint32_t       st   = trial_rng (5077u + 1000u * s + (uint32_t)o);
  uint8_t *const bits = draw_bits (&st, RF_BITS);
  e.bits              = bits;
  e.n_bits            = RF_BITS;
  dp_air_t air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0,
                           9001u + 31u * s + (uint32_t)o, RF_PUSH));
  /* A block of signal first, so the refine starts mid-run; the seed's
     code phase is the scene's next sample's, as the receiver's code NCO
     reads it (half a receive sample before the continuous phase). */
  DP_REQUIRE (dp_air_next (&air, x, RF_PUSH));
  const uint64_t       at0 = air.n_out;
  const dp_air_truth_t t0  = dp_air_truth (&air, 0, at0);
  const double         ph
      = fmod (t0.code_chips - 0.5 * chip / DP_CCSDS_415_FS + 1023.0, 1023.0);
  double seed_hz = t0.car_hz + off;
  size_t passed  = 0;
  if (isinf (off_hz))
    seed_hz = rf_search_hit (rx, &air, chip, x, out, ocap, &passed);
  else
    DP_REQUIRE (dp_async_dsss_receiver_seed (rx, ph, seed_hz, cn0) == DP_OK);
  const double seed_err0 = seed_hz - dp_air_truth (&air, 0, air.n_out).car_hz;
  const double cps       = chip / DP_CCSDS_415_SYM_TEST;
  const dp_air_truth_t ts
      = dp_air_truth (&air, 0, air.n_out - rx->refine_samples_fed);
  const double tx        = ts.tx_chips;
  const double sym_at    = fmod (tx / cps, 1.0);
  const double edge_code = fmod ((floor (tx / cps) + 1.0) * cps, SF) / SF;
  const double edge_at
      = (1.0 - sym_at) * cps / ((double)SF - rx->seed_chip_phase);
  const int b0 = dp_air_symbol_bit (&air, 0, ts.symbol);
  const int b1 = dp_air_symbol_bit (&air, 0, ts.symbol + 1);
  DP_REQUIRE (b0 >= 0 && b1 >= 0);
  const int      turns = b0 != b1 && edge_at > 0.25 && edge_at < 0.75;
  const uint64_t fed   = rf_until_decided (rx, &air, x, out, ocap);
  const uint64_t at    = at0 + (rx->samples_in - rx->state_samples);
  const int      kept  = fed && rx->state == DP_ASYNC_DSSS_RX_TRACKING;
  *err                 = kept ? dp_async_dsss_receiver_get_doppler_hz (rx)
                                    - dp_air_truth (&air, 0, at).car_hz
                              : NAN;
  *src = fed ? dp_async_dsss_receiver_get_handover_source (rx) : -1;
  if (hit)
    {
      hit->seed_err  = seed_err0;
      hit->passed    = passed;
      hit->sym_at    = sym_at;
      hit->edge_at   = edge_at;
      hit->edge_code = edge_code;
      hit->turns     = turns;
      hit->in_window = dp_air_frame_class (&air, 0, ts.symbol);
      hit->reach
          = DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (rx->bn_carrier, chip, SF);
    }
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  free (x);
  free (out);
  free (bits);
  return 0;
}

/* HAND-OVER: the offset grid at carrier `fc`, Es/N0 `esn0`, ramp
   magnitude `rate`. */
static int
handover_rows (const uint8_t *code, double fc, double esn0, double rate,
               size_t seeds, int emit, int rates)
{
  const double cn0 = dp_ccsds_415_cn0 (esn0, DP_CCSDS_415_SYM_TEST);
  const size_t n   = RF_OFFSETS * seeds;
  double      *eb  = dp_xmalloc (n * sizeof *eb);
  size_t       k = 0, stuck = 0, sb[4] = { 0 };
  size_t       mid = 0; /* dwells whose sign turns in mid first period */
  for (uint32_t s = 1; s <= seeds; s++)
    for (size_t o = 0; o < RF_OFFSETS; o++, k++)
      {
        const double frac
            = -1.0 + 2.0 * ((double)o + 0.5) / (double)RF_OFFSETS;
        int      hb = 0;
        rf_hit_t at = { 0 };
        DP_REQUIRE (one_handover (code, fc, cn0, rate, s, o, frac, NAN, &eb[k],
                                  &hb, &at)
                    == 0);
        mid += (size_t)at.turns;
        stuck += hb < 0;
        if (hb >= 0 && hb < 4)
          sb[hb]++;
        if (emit && !rates)
          printf ("%.1f,%.1f,%.0f,%u,%.3f,%.2f,%d\n", fc / 1e9, esn0,
                  rate == 0.0 ? 0.0 : (s & 1u ? rate : -rate), s, frac, eb[k],
                  hb);
      }
  DP_CHECK_MSG (stuck == 0, "every hand-over dwell leaves refining");
  DP_CHECK_MSG (
      sb[DP_ASYNC_DSSS_RX_HO_FINE] + sb[DP_ASYNC_DSSS_RX_HO_NONE] + stuck == n,
      "a hand-over is the fine estimate");
  /* Without these a count of no refusals shows nothing (doppler#4044). */
  if (n >= 200)
    DP_CHECK_MSG (mid > 0, "some dwells turn sign in mid first period");
  if (emit && rates)
    printf ("%.1f,%.1f,%.0f,%zu,%zu,%zu,%zu\n", fc / 1e9, esn0, rate, n,
            sb[DP_ASYNC_DSSS_RX_HO_NONE], sb[DP_ASYNC_DSSS_RX_HO_FINE], mid);
  if (rates)
    {
      double lo, hi;
      dp_wilson ((double)sb[DP_ASYNC_DSSS_RX_HO_NONE], (double)n, &lo, &hi);
      DP_CHECK_MSG (lo <= 1.0 - DP_ASYNC_DSSS_RX_FINE_P_HO,
                    "a signal at the design C/N0 is not shown to be refused "
                    "more often than the hand-over is designed to miss");
    }
  if (!emit)
    {
      printf ("    %.1f GHz %4.1f dB %s: %zu dwells (handed over %zu, "
              "refused %zu)\n",
              fc / 1e9, esn0, rate == 0.0 ? "static" : "+/-R_env", n,
              sb[DP_ASYNC_DSSS_RX_HO_FINE], sb[DP_ASYNC_DSSS_RX_HO_NONE]);
      err_col ("handed over", eb, n);
    }
  free (eb);
  return 0;
}

/* HITS: one cell of `n` dwells, each seed's estimate against the truth. The
   dwell's scene is the hand-over rows' (offset grid o, noise seed s), the
   same at every Es/N0 and range, so cells differ in what they name alone. */
enum
{
  RF_SEARCH,
  RF_ROW,
  RF_BOUND,
  RF_PAST,
  RF_RANGES
};
/* The symbol's twentieths a cell's seeds are counted into. */
#define RF_PHASES 20
static const char *const RF_RANGE[RF_RANGES]
    = { "search", "row", "bound", "past" };

static int
hits_cell (const uint8_t *code, double fc, double esn0, double rate, int range,
           size_t n, int emit, int *all_right)
{
  const double cn0 = dp_ccsds_415_cn0 (esn0, DP_CCSDS_415_SYM_TEST);
  /* The ranges' edges, from the receiver itself. */
  dp_async_dsss_receiver_state_t *rx = rf_rx (code, fc);
  DP_REQUIRE (rx != NULL && rx->fine_on);
  const double T     = (double)rx->code_len / rx->chip_rate;
  const double row   = rx->acq->search->doppler_res_hz;
  const double bound = 2.0 * DP_CCSDS_415_SPAN_HZ;
  const double alias = (double)rx->fine.k / ((double)rx->m * T);
  dp_async_dsss_receiver_destroy (rx);
  DP_REQUIRE (row < bound && bound < alias);
  size_t   right = 0, wrong = 0, refused = 0, passed = 0;
  size_t   mid = 0, bins[RF_PHASES] = { 0 };
  size_t   ebins[RF_PHASES] = { 0 };
  size_t   window           = 0; /* seeds inside the code-only window */
  double   worst            = 0.0;
  uint32_t st
      = trial_rng (71u + (uint32_t)(fc / 1e8) + 1000u * (uint32_t)range);
  for (size_t d = 0; d < n; d++)
    {
      const double u = 2.0 * dp_uni (&st) - 1.0;
      const double off
          = range == RF_SEARCH ? INFINITY
            : range == RF_ROW  ? row * u
            : range == RF_BOUND
                ? bound * u
                : copysign (bound + (alias - bound) * fabs (u), u);
      double   err;
      int      src;
      rf_hit_t b;
      DP_REQUIRE (one_handover (code, fc, cn0, rate,
                                1u + (uint32_t)(d / RF_OFFSETS),
                                d % RF_OFFSETS, 0.0, off, &err, &src, &b)
                  == 0);
      passed += b.passed;
      mid += (size_t)b.turns;
      window += (size_t)b.in_window;
      bins[(size_t)(b.sym_at * RF_PHASES) % RF_PHASES]++;
      ebins[(size_t)(b.edge_code * RF_PHASES) % RF_PHASES]++;
      if (fabs (b.seed_err) > worst)
        worst = fabs (b.seed_err);
      const int fine = src == DP_ASYNC_DSSS_RX_HO_FINE;
      right += (size_t)(fine && fabs (err) <= b.reach);
      wrong += (size_t)(fine && !(fabs (err) <= b.reach));
      refused += (size_t)(src == DP_ASYNC_DSSS_RX_HO_NONE);
    }
  DP_CHECK_MSG (right + wrong + refused == n,
                "every dwell is handed over by the fine estimate or refused");
  if (all_right)
    *all_right = right == n;
  size_t phases = 0, edges = 0;
  for (size_t i = 0; i < RF_PHASES; i++)
    {
      phases += bins[i] > 0;
      edges += ebins[i] > 0;
    }
  /* The dwells must meet the case that cancels a first period's sum, or a
     cell with no refusal has shown nothing. */
  if (n >= 200)
    {
      DP_CHECK_MSG (mid > 0, "some dwells turn sign in mid first period");
      DP_CHECK_MSG (phases == RF_PHASES, "the seeds take every symbol phase");
    }
  /* The search's hits crowd into the frame's code-only window, so they meet
     few symbol numbers and need more dwells to reach every place. */
  if (n >= 1000)
    DP_CHECK_MSG (edges == RF_PHASES,
                  "the symbol edges take every place in a code period");
  if (emit)
    {
      printf ("%.1f,%.0f,%.0f,%s,%zu", fc / 1e9, esn0, rate, RF_RANGE[range],
              n);
      const size_t k[] = { right, wrong, refused };
      for (size_t i = 0; i < sizeof k / sizeof *k; i++)
        {
          double lo, hi;
          dp_wilson ((double)k[i], (double)n, &lo, &hi);
          printf (",%zu,%.5f,%.5f", k[i], lo, hi);
        }
      printf (",%.0f,%zu,%zu,%zu,%zu,%zu\n", worst, passed, phases, edges, mid,
              window);
    }
  else
    printf ("    %.1f GHz %.0f dB %-8s %-6s: right %zu, wrong %zu, refused "
            "%zu of %zu; worst seed %.0f Hz, false hits passed over %zu; "
            "symbol phases %zu and edge places %zu of %d, sign turned in mid "
            "first period %zu, seeds in the code-only window %zu\n",
            fc / 1e9, esn0, rate == 0.0 ? "static" : "+/-R_env",
            RF_RANGE[range], right, wrong, refused, n, worst, passed, phases,
            edges, RF_PHASES, mid, window);
  return 0;
}

/* The hand-over ring's fallback (async_dsss_receiver_core.c, "The
   fallback"; test_async_dsss_receiver_core.c's
   _test_fallback_is_chunk_invariant): a refine that decides further past
   its estimate than refine_hist_cap starts the live chain at the first
   whole period at or past D - cap. Reached when D > cap and the chain
   started exactly there. A refused seed starts no chain, and its search
   restarts at that same sample, so the start is read from there. CODE7 at
   1 Mcps, seeded at phase 0 / 0 Hz, fed complex unit noise (dp_cgauss, seeds
   0x2974 + i), 8 sample rates x 5 symbol rates x 3 refine_max_error_db x 11
   seeds, 1,320 geometries with each estimator: the fine one, whose
   start is never behind its last block, so it reaches none (asserted); and
   CarrierAcquisition, at a design of 46 dB-Hz and refine_max_n_blocks 7,
   where no fine dwell fits under the cap, whose count is printed
   with each geometry that reached it. */
static const uint8_t RF_CODE7[7] = { 1, 1, 1, 0, 1, 0, 0 };

static uint64_t
fb_start_at (double period, uint64_t at)
{
  uint64_t k = (uint64_t)floor ((double)at / period);
  while (k > 0 && (uint64_t)ceil ((double)(k - 1) * period - 1e-9) >= at)
    k--;
  while ((uint64_t)ceil ((double)k * period - 1e-9) < at)
    k++;
  return (uint64_t)ceil ((double)k * period - 1e-9);
}

static int
fallback_sweep (int fine)
{
  static const double fsc[8] = { 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 7.25 };
  static const double sym[5] = { 3000.0, 5000.0, 10000.0, 20000.0, 35714.29 };
  static const double err[3] = { 0.5, 1.0, 2.0 };
  const size_t        n      = 60000;
  float _Complex     *x      = dp_xmalloc (n * sizeof *x);
  float _Complex     *out    = dp_xmalloc (n * sizeof *out);
  size_t              total = 0, refused = 0, undecided = 0, reached = 0;
  size_t              tracked = 0, tracked_reached = 0;
  for (int a = 0; a < 8; a++)
    for (int b = 0; b < 5; b++)
      for (int c = 0; c < 3; c++)
        for (uint32_t sd = 0; sd < 11; sd++)
          {
            total++;
            uint32_t rng = 0x2974u + sd;
            for (size_t i = 0; i < n; i++)
              x[i] = dp_cgauss (&rng);
            dp_async_dsss_receiver_state_t *rx
                = dp_async_dsss_receiver_create (
                    RF_CODE7, 7, 1.0e6, sym[b], fsc[a] * 1.0e6, 2,
                    fine ? 58.0 : 46.0, 1e-2, 0.9, 500.0, 4, 8, 0, err[c], 4,
                    14.0, 32, 8, false, fine ? 100000 : 7, 0.0, 0.0, false,
                    NULL, 0.0, true, -1, 0, 0.0);
            if (!rx)
              {
                refused++;
                continue;
              }
            /* The estimator this row is about, and no other. */
            if (rx->fine_on != fine)
              {
                refused++;
                dp_async_dsss_receiver_destroy (rx);
                continue;
              }
            (void)dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 58.0);
            /* Up to the decision and no further, in short calls: the start
               is the same at any chunking, and a refused receiver's search
               is then read before it can restart again. */
            for (size_t at = 0;
                 rx->state == DP_ASYNC_DSSS_RX_REFINING && at + 32 <= n;
                 at += 32)
              (void)dp_async_dsss_receiver_steps (rx, x + at, 32, out, n);
            const int kept = dp_async_dsss_receiver_get_tracking (rx) == 1;
            if (!kept && rx->refused_hits != 1)
              {
                undecided++;
                dp_async_dsss_receiver_destroy (rx);
                continue;
              }
            tracked += (size_t)kept;
            const uint64_t d   = rx->refine_periods * rx->tsamps;
            const uint64_t cap = rx->refine_hist_cap;
            const uint64_t start
                = kept ? rx->samples_in - rx->state_samples : rx->srch_origin;
            if (d > cap && start == fb_start_at (7.0 * fsc[a], d - cap))
              {
                reached++;
                tracked_reached += (size_t)kept;
                printf ("  reached: %.2f samples a chip, %.2f sym/s, "
                        "refine_max_error_db %.1f, seed 0x%x: D %llu cap "
                        "%llu start %llu\n",
                        fsc[a], sym[b], err[c], 0x2974u + sd,
                        (unsigned long long)d, (unsigned long long)cap,
                        (unsigned long long)start);
              }
            dp_async_dsss_receiver_destroy (rx);
          }
  printf (
      "fallback sweep, fine %d: %zu geometries, refused %zu, undecided %zu, "
      "scored %zu (handed over %zu, seed refused %zu), reached the "
      "fallback %zu (handed over %zu)\n",
      fine, total, refused, undecided, total - refused - undecided, tracked,
      total - refused - undecided - tracked, reached, tracked_reached);
  DP_CHECK_MSG (total - refused - undecided > 0,
                "the sweep scored geometries");
  if (fine)
    DP_CHECK_MSG (reached == 0, "the fine estimate reaches no fallback");
  free (x);
  free (out);
  return 0;
}

/* TRACKING NOISE: `n` seeds at carrier `fc` from number `d0`, every
   `shards`-th; with `signal` a real signal under each. A row a shard. */
static int
track_rows (const uint8_t *code, double fc, uint32_t d0, uint32_t n,
            unsigned shard, unsigned shards, int raw, int signal, int emit)
{
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const double                    chip = dp_ccsds_415_chip_rate (fc);
  const size_t                    ocap = 1u << 14;
  float complex                  *x    = dp_xmalloc (RF_LOOK * sizeof *x);
  float complex                  *out  = dp_xmalloc (ocap * sizeof *out);
  dp_async_dsss_receiver_state_t *rx
      = dp_s415_rx_shipped (code, fc, DP_CCSDS_415_FS, !raw);
  DP_REQUIRE (rx != NULL && rx->fine_on && rx->reacquire);
  rx->pfa = RF_PASS_ALL;
  rf_watch_t w;
  memset (&w, 0, sizeof w);
  size_t   seeds = 0, tracks = 0, refused = 0, held = 0, with_lock = 0;
  uint64_t sum = 0, least = UINT64_MAX, longest = 0;
  for (uint32_t d = d0 + shard; d < d0 + n; d += shards)
    {
      /* A stream a seed, so that any one runs again alone. */
      const uint32_t id  = 2u * d + (fc > 2.5e9);
      uint32_t       st  = trial_rng (700001u + id);
      double         ph  = SF * dp_uni (&st);
      const double   dop = rf_span (fc, raw) * (2.0 * dp_uni (&st) - 1.0);
      dp_air_t       air;
      uint8_t       *bits = NULL;
      if (signal)
        {
          dp_air_emitter_t e
              = dp_s415_emitter (code, fc, dop, 0.0, cn0,
                                 dp_s415_start_s (700001u + id), 700001u + id);
          e.frame_off = dp_s415_start_sym (700001u + id);
          bits        = draw_bits (&st, RF_BITS);
          e.bits      = bits;
          e.n_bits    = RF_BITS;
          DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0,
                                   700001u + id, RF_LOOK));
        }
      else
        DP_REQUIRE (dp_air_init (&air, NULL, 0, DP_CCSDS_415_FS, cn0,
                                 700001u + id, RF_LOOK));
      /* The seed is given in the middle of a stream, the emitter's start
         behind it. */
      for (int k = 0; k < RF_LEAD; k++)
        DP_REQUIRE (dp_air_next (&air, x, RF_LOOK));
      if (signal) /* where the code NCO reads it, as one_handover() has it */
        ph = fmod (dp_air_truth (&air, 0, air.n_out).code_chips
                       - 0.5 * chip / DP_CCSDS_415_FS + SF,
                   SF);
      dp_async_dsss_receiver_reset (rx);
      DP_REQUIRE (dp_async_dsss_receiver_seed (rx, ph, dop, cn0) == DP_OK);
      seeds++;
      const size_t   rose = w.rises[RF_LOCKED];
      const uint64_t had  = w.up[RF_LOCKED];
      uint64_t       from = 0, to = 0;
      const uint64_t most
          = (uint64_t)((signal ? RF_SIGNAL_S : RF_LET_GO_S) * DP_CCSDS_415_FS);
      const uint64_t start = air.n_out;
      while (!to && air.n_out - (from ? from : start) < most)
        {
          DP_REQUIRE (dp_air_next (&air, x, RF_LOOK));
          (void)dp_async_dsss_receiver_steps (rx, x, RF_LOOK, out, ocap);
          rf_look (rx, RF_LOOK, &w);
          if (rx->state == DP_ASYNC_DSSS_RX_TRACKING && !from)
            from = air.n_out - rx->state_samples;
          else if (rx->state == DP_ASYNC_DSSS_RX_SEARCHING)
            to = air.n_out - rx->state_samples;
        }
      if (from)
        {
          const uint64_t len = (to ? to : air.n_out) - from;
          tracks++;
          held += !to;
          sum += len;
          least   = len < least ? len : least;
          longest = len > longest ? len : longest;
        }
      /* RF_PASS_ALL is not 1: a seed whose estimate has next to no peak is
         refused still, and never tracked. */
      if (!from && rx->refused_hits == 1)
        {
          refused++;
          fprintf (
              stderr,
              "refused: %.1f GHz%s seed %u, a peak of %.2f dB where the "
              "check asks %.2f\n",
              fc / 1e9, raw ? " raw" : "", d, rx->fine_snr_db,
              dp_ppe_noise_threshold_db (rx->fine_ppe, rx->fine_cap, rx->pfa));
        }
      with_lock += w.rises[RF_LOCKED] > rose;
      if (!signal && w.rises[RF_LOCKED] > rose)
        fprintf (
            stderr,
            "`locked` on noise: %.1f GHz%s seed %u (phase %.3f chips, "
            "%.1f Hz), %zu times, %.1f ms, in a track of %.1f ms\n",
            fc / 1e9, raw ? " raw" : "", d, ph, dop, w.rises[RF_LOCKED] - rose,
            1e3 * (double)(w.up[RF_LOCKED] - had) / DP_CCSDS_415_FS,
            1e3 * (double)((to ? to : air.n_out) - from) / DP_CCSDS_415_FS);
      /* The next seed starts with every flag down. */
      memset (w.was, 0, sizeof w.was);
      dp_air_free (&air);
      free (bits);
    }
  const double fs = DP_CCSDS_415_FS;
  if (emit)
    {
      printf ("%.1f,%d,%d,%zu,%zu,%zu,%zu,%zu,%.3f,%.4f,%.4f", fc / 1e9, raw,
              signal, seeds, refused, tracks, held, with_lock,
              (double)sum / fs, tracks ? (double)least / fs : 0.0,
              (double)longest / fs);
      for (int i = 0; i < RF_FLAGS; i++)
        printf (",%zu,%.4f", w.rises[i], (double)w.up[i] / fs);
      printf (",%d,%.4f\n", w.most, (double)w.three / fs);
    }
  else
    {
      printf (
          "  %s at %.1f GHz%s: %zu seeds, %zu tracked, %.1f s in all, %.2f "
          "to %.2f s each; at most %d of four tests up at once, three or "
          "more for %.1f ms\n    came up:",
          signal ? "a real signal" : "tracking noise", fc / 1e9,
          raw ? ", not pre-compensated" : "", seeds, tracks, (double)sum / fs,
          tracks ? (double)least / fs : 0.0, (double)longest / fs, w.most,
          1e3 * (double)w.three / fs);
      for (int i = 0; i < RF_FLAGS; i++)
        printf (" %s %zu (%.1f ms)%s", rf_flag[i], w.rises[i],
                1e3 * (double)w.up[i] / fs, i + 1 < RF_FLAGS ? "," : "\n");
    }
  DP_CHECK_MSG (tracks > 0 && tracks + refused == seeds,
                "every seed is tracked, or refused by the fine check");
  if (signal)
    DP_CHECK_MSG (
        w.rises[RF_LOCKED] > 0,
        "the control: the same count sees `locked` rise on a signal");
  else
    {
      DP_CHECK_MSG (held == 0, "the receiver lets every track of noise go");
      DP_CHECK_MSG (w.rises[RF_LOCKED] == 0, "`locked` never rose on noise");
    }
  free (x);
  free (out);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

int
main (int argc, char **argv)
{
  int         check = 0, emit = 0, fb = 0, noise = 0, search = 0, nrates = 0;
  int         signal = 0, hits = 0, track = 0, real = 0, raw = 0;
  unsigned    seeds = RF_SEEDS, seed0 = 0, shard = 0, shards = 1;
  double      only_es    = NAN;
  const char *only_range = NULL;
  double      only_fc    = 0.0;
  unsigned    dwells = RF_DWELLS, streams = 9;
  double      secs = 600.0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      emit |= strcmp (argv[i], "--emit") == 0;
      fb |= strcmp (argv[i], "--fallback-sweep") == 0;
      noise |= strcmp (argv[i], "--noise-only") == 0;
      search |= strcmp (argv[i], "--search-noise") == 0;
      nrates |= strcmp (argv[i], "--rates") == 0;
      signal |= strcmp (argv[i], "--signal-rates") == 0;
      hits |= strcmp (argv[i], "--hits") == 0;
      track |= strcmp (argv[i], "--track-noise") == 0;
      real |= strcmp (argv[i], "--signal") == 0;
      raw |= strcmp (argv[i], "--raw") == 0;
      if (strcmp (argv[i], "--seeds") == 0 && i + 1 < argc)
        seeds = (unsigned)strtoul (argv[++i], NULL, 10);
      if (strcmp (argv[i], "--seed0") == 0 && i + 1 < argc)
        seed0 = (unsigned)strtoul (argv[++i], NULL, 10);
      if (strcmp (argv[i], "--shard") == 0 && i + 1 < argc)
        DP_REQUIRE (sscanf (argv[++i], "%u/%u", &shard, &shards) == 2
                    && shards > 0 && shard < shards);
      if (strcmp (argv[i], "--range") == 0 && i + 1 < argc)
        only_range = argv[++i];
      if (strcmp (argv[i], "--esn0") == 0 && i + 1 < argc)
        only_es = strtod (argv[++i], NULL);
      if (strcmp (argv[i], "--fc") == 0 && i + 1 < argc)
        only_fc = strtod (argv[++i], NULL) * 1e9;
      if (strcmp (argv[i], "--streams") == 0 && i + 1 < argc)
        streams = (unsigned)strtoul (argv[++i], NULL, 10);
      if (strcmp (argv[i], "--secs") == 0 && i + 1 < argc)
        secs = strtod (argv[++i], NULL);
      if (strcmp (argv[i], "--dwells") == 0 && i + 1 < argc)
        dwells = (unsigned)strtoul (argv[++i], NULL, 10);
    }
  if (fb)
    {
      DP_REQUIRE (fallback_sweep (1) == 0);
      DP_REQUIRE (fallback_sweep (0) == 0);
      DP_TEST_END ("validate_async_dsss_receiver_refine --fallback-sweep");
    }
  if (check)
    dwells = RF_CHECK_DWELLS;
  DP_REQUIRE (dwells >= 1);
  uint8_t code[SF];
  dp_dsss_gold_1023 (code);
  if (search)
    {
      DP_REQUIRE (streams >= 1 && secs > 0.0);
      DP_REQUIRE (search_noise (code, streams, secs, raw, only_fc, emit) == 0);
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --search-noise");
    }
  static const double fcs[2]   = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double esn0s[2] = { 4.0, 7.0 };
  const double        rates[2] = { 0.0, dp_s415_r_env () };
  if (!emit)
    printf ("refine: 415.1-B-1, 11 MSa/s, 3000 sym/s; one fine "
            "estimate a dwell; C/N0 at the antenna\n");
  DP_REQUIRE_MSG (only_fc == 0.0 || only_fc == fcs[0] || only_fc == fcs[1],
                  "--fc is one of the two carriers");
  if (track)
    {
      DP_REQUIRE_MSG (seeds > shard, "a shard has a seed");
      if (emit)
        {
          printf ("# track_noise\nfc_ghz,raw,signal,seeds,refused,tracks,held,"
                  "with_lock,tracked_s,shortest_s,longest_s");
          for (int i = 0; i < RF_FLAGS; i++)
            printf (",%s_rises,%s_s", rf_flag[i], rf_flag[i]);
          printf (",most_up,three_s\n");
        }
      for (int f = 0; f < 2; f++)
        if (only_fc == 0.0 || only_fc == fcs[f])
          DP_REQUIRE (track_rows (code, fcs[f], seed0, seeds, shard, shards,
                                  raw, real, emit)
                      == 0);
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --track-noise");
    }
  if (hits && check)
    {
      int always = 0;
      for (int f = 0; f < 2; f++)
        {
          DP_REQUIRE (hits_cell (code, fcs[f], 4.0, rates[1], RF_SEARCH,
                                 RF_OFFSETS, 0, &always)
                      == 0);
          DP_CHECK_MSG (always, "the search's own hits all hand over a right "
                                "fine estimate");
        }
      DP_REQUIRE (hits_cell (code, fcs[1], 4.0, rates[1], RF_PAST, RF_OFFSETS,
                             0, &always)
                  == 0);
      DP_CHECK_MSG (!always, "the same test rejects seeds past the bound");
      DP_TEST_END ("validate_async_dsss_receiver_refine --hits --check");
    }
  if (hits)
    {
      DP_REQUIRE_MSG (dwells % RF_OFFSETS == 0,
                      "--dwells is whole offset grids");
      if (emit)
        {
          printf ("# hits\nfc_ghz,esn0_db,rate_hz_s,range,dwells");
          static const char *const c[] = { "right", "wrong", "refused" };
          for (size_t i = 0; i < sizeof c / sizeof *c; i++)
            printf (",%s,%s_lo,%s_hi", c[i], c[i], c[i]);
          printf (",worst_seed_err_hz,passed_over,symbol_phases,edge_places,"
                  "turn_mid,in_window\n");
        }
      size_t cells = 0;
      for (int f = 0; f < 2; f++)
        for (int es = 4; es >= 0; es--)
          for (int r = 0; r < 2; r++)
            for (int g = 0; g < RF_RANGES; g++)
              if ((only_fc == 0.0 || only_fc == fcs[f])
                  && (isnan (only_es) || only_es == (double)es)
                  && (!only_range || strcmp (only_range, RF_RANGE[g]) == 0))
                {
                  DP_REQUIRE (hits_cell (code, fcs[f], (double)es, rates[r], g,
                                         dwells, emit, NULL)
                              == 0);
                  cells++;
                }
      DP_REQUIRE_MSG (cells > 0,
                      "--esn0 is one of 4, 3, 2, 1 and 0, --range one "
                      "of search, row, bound and past");
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --hits");
    }
  if (signal)
    {
      DP_REQUIRE_MSG (dwells % RF_OFFSETS == 0,
                      "--dwells is whole offset grids");
      if (emit)
        printf ("# signal_rates\n"
                "fc_ghz,esn0_db,rate_hz_s,dwells,refused,fine,turn_mid\n");
      for (int f = check ? 1 : 0; f < 2; f++)
        for (int r = 0; r < (check ? 1 : 2); r++)
          if (only_fc == 0.0 || only_fc == fcs[f])
            DP_REQUIRE (handover_rows (code, fcs[f],
                                       DP_CCSDS_415_FLOOR_ESN0_DB, rates[r],
                                       dwells / RF_OFFSETS, emit, 1)
                        == 0);
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --signal-rates");
    }
  if (emit && nrates)
    printf ("# noise_rates\n"
            "fc_ghz,dwells,refused,fine,mean_s\n");
  for (int f = check ? 1 : 0; f < 2; f++)
    if (only_fc == 0.0 || only_fc == fcs[f])
      DP_REQUIRE (noise_rows (code, fcs[f], dwells, emit, nrates) == 0);
  if (noise)
    {
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --noise-only");
    }
  if (check && !emit)
    for (int k = 0; k < 4; k++)
      {
        const double fc = fcs[k % 2];
        DP_REQUIRE (track_rows (code, fc, 0, RF_CHECK_SEEDS, 0, 1, k / 2, 0, 0)
                    == 0);
        DP_REQUIRE (
            track_rows (code, fc, 0, RF_CHECK_SIGNALS, 0, 1, k / 2, 1, 0)
            == 0);
      }
  if (emit)
    printf ("# handover\nfc_ghz,esn0_db,rate_hz_s,seed,offset_rows,"
            "err_hz,ho_src\n");
  else
    printf ("  hand-over: %u offsets across one search row, the error "
            "against the channel's offset at the hand-over sample\n",
            RF_OFFSETS);
  for (int f = check ? 1 : 0; f < 2; f++)
    for (int e = check ? 1 : 0; e < 2; e++)
      for (int r = 0; r < (check ? 1 : 2); r++)
        DP_REQUIRE (handover_rows (code, fcs[f], esn0s[e], rates[r],
                                   check ? 1u : RF_NOISE_SEEDS, emit, 0)
                    == 0);
  if (emit)
    DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
  DP_TEST_END ("validate_async_dsss_receiver_refine");
}

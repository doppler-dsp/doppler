/**
 * @file async_dsss_near_far.c
 * @brief How far below a stronger emitter a weaker one is still taken, over
 *        the operating range: the weak one at the specification's floor,
 *        the strong one up to 20 dB above it.
 *
 * Rule 2 of the receiver's pick (async_dsss_receiver_core.c, adr_pick())
 * takes a second emitter only if its statistic clears what the stronger
 * emitters' sidelobes can read at its cell by the gate. This measures what
 * that leaves a caller, at the operating point of the certification
 * (async_dsss_receiver_common.h: Gold-1023 at 3.069 Mcps, two samples a
 * chip, 2,700 sym/s): the weak emitter W at the floor, Es/N0 5 dB (39.3
 * dB-Hz, docs/design/async-dsss-receiver.md §1), the strong one S clean
 * and `delta` dB above it, both carrying data, at independent random code
 * phases and carriers inside the native span. Every receiver is sized for
 * the floor.
 *
 * Per trial, three searches on one stream:
 *
 *   truth  a rank-0 receiver on W alone (with W's noise) and one on S alone
 *          give each emitter's code phase at the hand-off;
 *   rank 1 a rank-1 receiver on S + W: the second emitter rule 2 lets
 *          through. Taken when it seeds within a chip of W -- or of S,
 *          when W read the stronger and rank 0 took it, which a few dB
 *          apart noise and straddle decide (counted as `swapped`); a
 *          SIDELOBE when it seeds anywhere else -- the error rule 2 exists
 *          to prevent.
 *
 * and, per strong level, the same rank-1 search on S alone (W's noise, no
 * W): every seed there is a sidelobe or a noise false alarm.
 *
 * Two searches: one epoch deep over data (D = 1, the certification's own
 * receiver), and the specification frame's deep block (D = 90 inside 450
 * code-only symbols of 500, the receivers' slow-time search). Each row is a
 * share of trials with its Wilson 95% interval (dp_stats_test.h).
 *
 * Gated, in --check and the sweep alike: no sidelobe is taken with W on
 * the air, at any level; with S alone, the rank-1 search's seeds (a
 * sidelobe, or noise the search's own gate passes) are a RATE, held under
 * ALONE_RATE_BOUND over every row of a run (see it); from 4 dB apart the
 * rank-1 search never takes S (no `swapped`: the sweep measured none
 * there, at either depth,
 * so rank 1 picking the strongest peak is red even where `taken` counts
 * a swap as a take); and in --check, at D = 1, W is taken in every valid
 * trial at 10 dB. The rest is measured, not claimed: the reach is
 * a finding for the design page's near-far table, and the deep block keeps
 * the code's worst sidelobe as a floor under its per-cell bound until a
 * strong emitter's data splatter is modelled (doppler#2730).
 *
 * Usage:
 *   validate_async_dsss_near_far           the sweep: 0..20 dB, both depths
 *   ... --level DB --trials N [--shard i/n]
 *                                          one level, D = 1 only, N trials
 *                                          (seeds 31 k, k = 0..N-1: at 0 dB
 *                                          its first 40 are the sweep's);
 *                                          --shard runs every n-th k from i,
 *                                          for a rate read in parallel
 *   validate_async_dsss_near_far --check   the regression points: D = 1 at
 *                                          10 and 20 dB, 6 trials each
 *   ... --emit                             also a `# near_far` CSV block
 */
#include "async_dsss_receiver_common.h"
#include "dp_dsss_test.h"
#include "dp_gap_frame_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The specification's floor, docs/design/async-dsss-receiver.md §1. */
#define FLOOR_ESN0_DB 5.0
#define CODE_ONLY 450u /* the deep frame: code-only symbols ...       */
#define FRAME 500u     /* ... of every FRAME                          */

/* The rank-1 search on S alone seeds on some trials: a sidelobe whose
   noise clears the gate, or noise alone, "the rate the search already
   runs at" (async_dsss_receiver_core.h, the sidelobe rule). Rule 2's gate
   is set per cell while the search takes the maximum over its cells, so
   that rate is not the per-cell one; deriving it is doppler#3293.

   MEASURED, until then: docs/design/async-dsss-receiver-measurements/
   near-far-alone-9de3b8120/ (read_alone.py), D = 1 at 0 dB, the sweep's
   own seeds: 3 seeds in 1,783 valid trials, 0.168%, Wilson 95% 0.057% to
   0.494%. The bound is that interval's upper end. DERIVED: the test. A
   run is red only when its own Wilson interval, over all its rows, lies
   wholly above the bound: the sweep (about 480 valid trials) from 6
   S-alone seeds, --check (12 trials at most) from 1. A bound of 0 is red
   on the record's 3.

   A red --check is a draw, not yet a regression. --check is
   deterministic per tree, but any change to the receiver reshuffles which
   fixed draw seeds where, and at the record's rate a 12-trial check meets
   one S-alone seed about 2.0% of the time (1 - (1 - 0.00168)^12). Before
   treating one as a regression, read the run-wide rate: the full sweep's
   line, or a record like this one at the new head. */
#define ALONE_RATE_BOUND 0.0049

typedef struct
{
  int    deep;   /* 0: D = 1 over data; 1: the D = 90 frame       */
  size_t n_sym;  /* symbols a trial: room for the floor's dwells  */
  size_t trials; /* per level                                     */
} depth_t;

/* A receiver sized for the floor, the certification's flavor, one epoch
   deep, or the frame's deep block (code_only_s and a Doppler rate). */
static dp_async_dsss_receiver_state_t *
near_far_rx (const uint8_t *code, int deep, size_t rank)
{
  dp_async_dsss_receiver_state_t *r = dp_async_dsss_receiver_create (
      code, SF, CHIP_RATE, SYM_RATE, FS, 2, cn0_of (FLOOR_ESN0_DB), 1e-3, 0.9,
      SPAN, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (deep ? (double)CODE_ONLY / SYM_RATE : 0.0, SYM_RATE),
      deep ? 500.0 : 0.0, true, -1, 0, 0.0);
  if (r && rank)
    (void)dp_async_dsss_receiver_set_rank (r, rank);
  return r;
}

/* Push whole epochs until the receiver leaves its search; 1 and its seed
   phase if it did, 0 if the stream ran out first. */
static int
seeded (dp_async_dsss_receiver_state_t *r, const float _Complex *x, size_t n,
        double *phase)
{
  static float _Complex out[4096];
  for (size_t off = 0; off + (size_t)TE <= n; off += (size_t)TE)
    {
      (void)dp_async_dsss_receiver_steps (r, x + off, (size_t)TE, out, 4096);
      if (r->state != DP_ASYNC_DSSS_RX_SEARCHING)
        {
          *phase = r->seed_chip_phase;
          return 1;
        }
    }
  return 0;
}

/* A uniform draw in [0, 1) from the trial's stream. */
static double
u01 (uint32_t *st)
{
  return (double)dp_xs32 (st) / 4294967296.0;
}

static double
chip_dist (double a, double b)
{
  double d = fabs (a - b);
  d        = fmod (d, (double)SF);
  return d > SF / 2.0 ? SF - d : d;
}

typedef struct
{
  size_t trials, valid, taken, swapped, side, alone_side;
} tally_t;

/* One trial at `delta` dB: the truth searches, rank 1 on S + W, and rank 1
   on S alone. A trial whose truth searches did not both seed, or whose two
   emitters landed within 50 chips of each other, is not counted (`valid`). */
static int
trial (const uint8_t *code, const depth_t *dp, double delta, uint32_t seed,
       tally_t *t)
{
  uint32_t        st   = trial_rng (seed);
  const double    tsym = FS / SYM_RATE;
  const double    fw   = (u01 (&st) - 0.5) * 0.8 * SPAN; /* inside the span */
  const double    fs_  = (u01 (&st) - 0.5) * 0.8 * SPAN;
  const size_t    pw   = (size_t)(u01 (&st) * (double)TE);
  const size_t    ps   = (size_t)(u01 (&st) * (double)TE);
  float _Complex *w, *s, *nz;
  size_t          nw, ns, nn;
  double         *data;
  const size_t    win = dp->deep ? CODE_ONLY : 0, fr = dp->deep ? FRAME : 0;
  /* W carries the floor's noise; S is rendered clean. The noise alone is
     W's capture at the same seed less W: rendered as a second capture of
     no emitter would draw it differently, so take it as W's own. */
  dp_dsss_windowed_capture (code, SF, SPC, FS, tsym, fw,
                            cn0_of (FLOOR_ESN0_DB), dp->n_sym, pw, seed, win,
                            fr, &w, &nw, &data);
  free (data);
  dp_dsss_windowed_capture (code, SF, SPC, FS, tsym, fw, 300.0, dp->n_sym, pw,
                            seed, win, fr, &nz, &nn, &data);
  free (data);
  dp_dsss_windowed_capture (code, SF, SPC, FS, tsym, fs_, 300.0, dp->n_sym, ps,
                            seed + 7777u, win, fr, &s, &ns, &data);
  free (data);
  size_t n              = nw < ns ? nw : ns;
  n                     = n < nn ? n : nn;
  const float     g     = (float)pow (10.0, delta / 20.0);
  float _Complex *both  = dp_xmalloc (n * sizeof *both);
  float _Complex *alone = dp_xmalloc (n * sizeof *alone);
  for (size_t i = 0; i < n; i++)
    {
      const float _Complex noise = w[i] - nz[i]; /* W's noise alone */
      both[i]                    = w[i] + g * s[i];
      alone[i]                   = noise + g * s[i];
      s[i]                       = noise + g * s[i];
    }
  double                          ph_w, ph_s, ph_1;
  dp_async_dsss_receiver_state_t *rw = near_far_rx (code, dp->deep, 0);
  dp_async_dsss_receiver_state_t *rs = near_far_rx (code, dp->deep, 0);
  DP_REQUIRE (rw && rs);
  const int ok = seeded (rw, w, n, &ph_w) && seeded (rs, s, n, &ph_s)
                 && chip_dist (ph_w, ph_s) > 50.0;
  dp_async_dsss_receiver_destroy (rw);
  dp_async_dsss_receiver_destroy (rs);
  t->trials++;
  if (ok)
    {
      t->valid++;
      dp_async_dsss_receiver_state_t *r1 = near_far_rx (code, dp->deep, 1);
      DP_REQUIRE (r1);
      if (seeded (r1, both, n, &ph_1))
        {
          /* The second emitter found: W, or S when W read the stronger
             and rank 0 took it (at a few dB apart, noise and straddle
             decide the order). A seed on neither is a sidelobe. */
          if (chip_dist (ph_1, ph_w) <= 1.0)
            t->taken++;
          else if (chip_dist (ph_1, ph_s) <= 1.0)
            {
              t->taken++;
              t->swapped++;
            }
          else
            t->side++;
        }
      dp_async_dsss_receiver_destroy (r1);
      dp_async_dsss_receiver_state_t *ra = near_far_rx (code, dp->deep, 1);
      DP_REQUIRE (ra);
      t->alone_side += (size_t)seeded (ra, alone, n, &ph_1);
      dp_async_dsss_receiver_destroy (ra);
    }
  free (w);
  free (s);
  free (nz);
  free (both);
  free (alone);
  return 0;
}

int
main (int argc, char **argv)
{
  int      check = 0, emit = 0;
  double   one_level = NAN;
  unsigned n_trials = 0, shard = 0, shards = 1;
  for (int a = 1; a < argc; a++)
    {
      check |= strcmp (argv[a], "--check") == 0;
      emit |= strcmp (argv[a], "--emit") == 0;
      if (strcmp (argv[a], "--level") == 0 && a + 1 < argc)
        one_level = strtod (argv[++a], NULL);
      else if (strcmp (argv[a], "--trials") == 0 && a + 1 < argc)
        n_trials = (unsigned)strtoul (argv[++a], NULL, 10);
      else if (strcmp (argv[a], "--shard") == 0 && a + 1 < argc)
        DP_REQUIRE (sscanf (argv[++a], "%u/%u", &shard, &shards) == 2
                    && shards > 0 && shard < shards);
    }
  /* Under --emit stdout is the CSV a report parses with the strict
     block reader; the readable text goes to stderr (#3801). */
  DP_SAY_TO (emit ? stderr : stdout);
  /* --level and --trials: one level, one depth (D = 1), N trials. */
  const int one = !check && !isnan (one_level) && n_trials > 0;
  uint8_t   code[SF];
  dp_dsss_gold_1023 (code);

  const depth_t       depths[2] = { { 0, 1500,
                                      check ? 6
                                      : one ? n_trials
                                            : 40 },
                                    { 1, 2000,
                                      check ? 4
                                      : one ? 0
                                            : 20 } };
  static const double sweep[]   = { 0, 4, 8, 10, 12, 14, 16, 18, 20 };
  static const double spot[]    = { 10, 20 };
  const double       *levels    = check ? spot : one ? &one_level : sweep;
  const size_t n_lv = check ? 2 : one ? 1 : sizeof sweep / sizeof *sweep;

  if (emit)
    printf ("# near_far\ndepth,delta_db,trials,valid,taken,taken_lo,"
            "taken_hi,swapped,sidelobe,alone_sidelobe\n");
  dp_say ("near-far at the floor (W at Es/N0 %.0f dB, %.1f dB-Hz), S "
          "delta dB above:\n",
          FLOOR_ESN0_DB, cn0_of (FLOOR_ESN0_DB));
  size_t alone_all = 0, valid_all = 0;
  for (int d = 0; d < 2; d++)
    for (size_t l = 0; l < n_lv && depths[d].trials; l++)
      {
        tally_t t = { 0 };
        /* Seeds keyed by the level's place in the sweep, so a --check row
           is the sweep's own first trials at that level, not a different
           draw (the deep row read 1 valid trial in 4 at its --check seeds,
           against 19 in 20 in the sweep). */
        size_t li = l;
        for (size_t j = 0; j < sizeof sweep / sizeof *sweep; j++)
          if (sweep[j] == levels[l])
            li = j;
        for (size_t k = shard; k < depths[d].trials; k += shards)
          DP_REQUIRE (trial (code, &depths[d], levels[l],
                             1000u * (uint32_t)li + 31u * (uint32_t)k, &t)
                      == 0);
        double lo = 0.0, hi = 1.0;
        if (t.valid)
          dp_wilson ((double)t.taken, (double)t.valid, &lo, &hi);
        dp_say ("  %-5s %4.0f dB  W taken %3zu/%-3zu (%.2f-%.2f, %zu "
                "swapped)  sidelobe %zu, alone %zu\n",
                depths[d].deep ? "D=90" : "D=1", levels[l], t.taken, t.valid,
                lo, hi, t.swapped, t.side, t.alone_side);
        if (emit)
          printf ("%s,%.0f,%zu,%zu,%zu,%.4f,%.4f,%zu,%zu,%zu\n",
                  depths[d].deep ? "deep" : "one", levels[l], t.trials,
                  t.valid, t.taken, lo, hi, t.swapped, t.side, t.alone_side);
        /* The gates. A sidelobe taken beside W is the defect rule 2
           exists to prevent, at any level and either depth. With S alone
           the seeds are a rate, gated over the whole run below. */
        DP_CHECK (t.side == 0);
        alone_all += t.alone_side;
        valid_all += t.valid;
        DP_CHECK (t.valid * 2 >= t.trials); /* the truth searches ran */
        /* A rank inversion: from 4 dB apart, S is read the stronger every
           time (the sweep, 2026-11-01: 0 swapped at 4 dB and above, both
           depths), so a rank-1 seed on S means rank 1 took the strongest
           peak -- which `taken` alone, counting a swap as a take, misses. */
        if (levels[l] >= 4.0)
          DP_CHECK (t.swapped == 0);
        /* Measured (the sweep, 2026-11-01): one epoch deep, W is taken in
           every valid trial up to 10 dB; past it the reach falls off (21%
           at 20 dB), so 20 dB is gated on its sidelobes alone. */
        if (check && !depths[d].deep && levels[l] <= 10.0)
          DP_CHECK (t.taken == t.valid);
      }
  {
    double lo = 0.0, hi = 1.0;
    if (valid_all)
      dp_wilson ((double)alone_all, (double)valid_all, &lo, &hi);
    dp_say ("S alone, every row: %zu seeds in %zu valid trials (%.3f%%, "
            "Wilson %.3f-%.3f%%), bound %.3f%% (doppler#3293)\n",
            alone_all, valid_all,
            valid_all ? 100.0 * (double)alone_all / (double)valid_all : 0.0,
            100.0 * lo, 100.0 * hi, 100.0 * ALONE_RATE_BOUND);
    DP_CHECK_MSG (lo <= ALONE_RATE_BOUND,
                  "the S-alone seed rate is not shown to exceed its bound");
  }
  if (emit)
    DP_TEST_EMIT_END ("validate_async_dsss_near_far");
  DP_TEST_END ("validate_async_dsss_near_far");
}

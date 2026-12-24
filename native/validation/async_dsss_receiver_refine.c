/**
 * @file async_dsss_receiver_refine.c
 * @brief The refine at the 415.1-B-1 point: how often it decides on noise,
 *        and what it hands over.
 *
 * The refine (docs/design/async-dsss-receiver.md §4.7) runs one
 * CarrierAcquisition estimator, the data template's, on the despread
 * stream of a seed, and the fine estimate on the squared sums. The
 * hand-over takes the fine one when it passes its check, else the data
 * template's when it decided; with neither, the seed is refused and the
 * receiver searches again (doppler#3791). At the use case's configuration
 * the refine is NOT sequential (refine_sequential false, the binding's
 * default for the receiver and the pool): the estimator tests ONCE, at its
 * dwell target, so the design's per-dwell false-alarm rate is its pfa.
 *
 * Stimulus: the use-case scene, native/tests/dp_air_test.h, at the 415.1
 * point (11 MSa/s, 3,000 sym/s, the 275-in-1,000 code-only window), C/N0
 * at the antenna. Receiver: the specification's configuration, seeded by
 * hand (dp_async_dsss_receiver_seed()) as the search would seed it.
 *
 * NOISE. The scene with no emitter, the noise at the design C/N0's
 * reference. Each dwell: a reset, a seed at a drawn code phase and a drawn
 * Doppler in +/-1,500 Hz, then the receiver fed until it leaves refining.
 * Whether the estimator decided (its `ready`), and which estimate the
 * hand-over took (get_handover_source()). The rate with its Wilson 95%
 * interval against pfa.
 *
 * HAND-OVER. The emitter on the air, static or on a +/-R_env ramp
 * (dp_s415_r_env(), the residual's rate the receiver meets; the
 * sign by seed), at the floor (4 dB) and 7 dB. Each dwell is seeded on the
 * truth's code phase at that sample, as the receiver's code NCO would read
 * it (half a receive sample before the continuous phase, the dwell-start
 * convention of rx.phase.code), and on the truth's Doppler plus an offset
 * from a grid of OFFSETS across one search row; the emitters' own offsets
 * are RF_OFFSETS points evenly inside the use case's +/-1,500 Hz
 * (DP_CCSDS_415_SPAN_HZ). Recorded against the
 * channel's own offset at the hand-over sample: the error of what was
 * handed over, and which estimate it took.
 *
 * Asserted, the same in the sweep and --check: every dwell leaves
 * refining (a hand-over or a refusal, never stuck); no dwell hands over the
 * bare seed, and on noise every dwell neither estimator decided is refused;
 * and on noise neither
 * decision's rate (the data template's, the fine check's) is shown to
 * exceed its design: each interval starts at or under pfa. Printed: the rate,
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
 * `--noise-only --rates --emit --dwells 96000`. That neither decision's
 * rate is shown to exceed its design is asserted there too. At that size it
 * is a count of at most 115 of each carrier's 96,000, and a check counting
 * one cell a sum (doppler#3293) gave 185 and 164. It is a regression check:
 * that the fine check's rate is under its design is shown on the estimator
 * alone, by native/validation/ppe_noise_threshold.c.
 *
 * `--signal-rates` is the other side: how often a real signal at the design
 * C/N0 (the 4 dB floor) is refused. The hand-over dwells above, static and on
 * the ramp, N of them a cell (--dwells, a multiple of RF_OFFSETS), each cell's
 * counts emitted. Asserted: no cell's refusals are shown to exceed
 * 1 - ASYNC_DSSS_RX_FINE_P_HO, the miss the fine hand-over is designed for
 * (the interval starts at or under it), and the bare seed is never tracked.
 *
 * `--search-noise` is the same question asked end to end: the receiver's
 * own search on noise alone, for SECS seconds a stream and STREAMS streams a
 * carrier, each seed a false detection the search made itself. Asserted: the
 * streams held false seeds at all, each is refused or handed over by an
 * estimator, none on the bare seed, and hand-overs are not shown to exceed
 * the two checks' design rate. It is the report's committed run.
 *
 * Usage:  validate_async_dsss_receiver_refine [--check] [--emit]
 *             [--dwells N] [--noise-only [--fc GHZ] [--rates]]
 *             [--fallback-sweep] [--signal-rates [--fc GHZ]]
 *         validate_async_dsss_receiver_refine --search-noise [--emit]
 *             [--streams N] [--secs S]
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
#define RF_MAX_S 3.0 /* a refine longer than this is stuck */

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
  while (rx->state == ASYNC_DSSS_RX_REFINING && fed < max)
    {
      DP_REQUIRE (dp_air_next (air, x, RF_PUSH));
      (void)dp_async_dsss_receiver_steps (rx, x, RF_PUSH, out, ocap);
      fed += RF_PUSH;
    }
  return rx->state == ASYNC_DSSS_RX_REFINING ? 0 : fed;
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
  const double cn0 = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB);
  dp_air_t     air;
  DP_REQUIRE (
      dp_air_init (&air, NULL, 0, DP_CCSDS_415_FS, cn0, 4242u, RF_PUSH));
  dp_async_dsss_receiver_state_t *rx = rf_rx (code, fc);
  DP_REQUIRE (rx != NULL);
  const double   pfa  = rx->pfa;
  const size_t   ocap = 1u << 14;
  float complex *x    = dp_xmalloc (RF_PUSH * sizeof *x);
  float complex *out  = dp_xmalloc (ocap * sizeof *out);
  uint32_t       st   = trial_rng ((uint32_t)(fc / 1e8));
  size_t         data = 0, stuck = 0, refused = 0;
  size_t         src[4]  = { 0, 0, 0, 0 };
  uint64_t       fed_sum = 0;
  if (emit && !rates)
    printf ("# noise\nfc_ghz,dwell,data_ready,ho_src,samples\n");
  for (size_t d = 0; d < n; d++)
    {
      dp_async_dsss_receiver_reset (rx);
      const double ph = 1023.0 * dp_uni (&st);
      const double dop
          = -DP_CCSDS_415_SPAN_HZ + 2.0 * DP_CCSDS_415_SPAN_HZ * dp_uni (&st);
      DP_REQUIRE (dp_async_dsss_receiver_seed (rx, ph, dop, cn0) == DP_OK);
      const uint64_t fed = rf_until_decided (rx, &air, x, out, ocap);
      stuck += fed == 0;
      const int dr = rx->ca->ready;
      data += (size_t)dr;
      const int hs = dp_async_dsss_receiver_get_handover_source (rx);
      if (hs >= 0 && hs < 4)
        src[hs]++;
      refused += rx->refused_hits == 1 && hs == ASYNC_DSSS_RX_HO_NONE
                 && rx->state != ASYNC_DSSS_RX_TRACKING;
      fed_sum += fed;
      if (emit && !rates)
        printf ("%.1f,%zu,%d,%d,%llu\n", fc / 1e9, d, dr, hs,
                (unsigned long long)fed);
    }
  DP_CHECK_MSG (stuck == 0, "every noise dwell leaves refining");
  DP_CHECK_MSG (src[ASYNC_DSSS_RX_HO_SEED] == 0,
                "noise never hands over the bare seed");
  DP_CHECK_MSG (
      refused == n - src[ASYNC_DSSS_RX_HO_DATA] - src[ASYNC_DSSS_RX_HO_FINE],
      "every noise dwell no estimator decided is refused");
  if (emit && rates)
    printf ("%.1f,%zu,%zu,%zu,%zu,%zu,%zu,%.4f\n", fc / 1e9, n, refused, data,
            src[ASYNC_DSSS_RX_HO_DATA], src[ASYNC_DSSS_RX_HO_FINE],
            src[ASYNC_DSSS_RX_HO_SEED],
            (double)fed_sum / (double)n / DP_CCSDS_415_FS);
  if (!emit)
    printf ("  noise at %.1f GHz: %zu dwells (seed refused %zu, handed over "
            "from data %zu, fine %zu)\n",
            fc / 1e9, n, refused, src[ASYNC_DSSS_RX_HO_DATA],
            src[ASYNC_DSSS_RX_HO_FINE]);
  rate_row ("data template decides", data, n, pfa, emit);
  /* The fine check is a second decision on the same dwell, at the same
     pfa (dp_ppe_noise_threshold_db()): how often it passes on noise is held to
     it too. */
  rate_row ("fine estimate passes its check", src[ASYNC_DSSS_RX_HO_FINE], n,
            pfa, emit);
  free (x);
  free (out);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  return 0;
}

/* SEARCH ON NOISE: `streams` streams of `secs` seconds a carrier, noise
   alone, the receiver seeding itself. A seed is the search leaving
   searching; a hand-over is counted by its source, and the receiver reset,
   so each false seed is one trial. */
static int
search_noise (const uint8_t *code, unsigned streams, double secs, int emit)
{
  static const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const double        cn0    = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB);
  const size_t        ocap   = 1u << 14;
  const size_t        pushes = (size_t)(secs * DP_CCSDS_415_FS / RF_PUSH);
  float complex      *x      = dp_xmalloc (RF_PUSH * sizeof *x);
  float complex      *out    = dp_xmalloc (ocap * sizeof *out);
  size_t              seeds = 0, refused = 0, src[4] = { 0, 0, 0, 0 };
  double              pfa = 0.0;
  if (emit)
    printf ("# search_noise\n"
            "fc_ghz,stream,secs,seeds,refused,data,fine,seed,open\n");
  for (int f = 0; f < 2; f++)
    for (unsigned s = 0; s < streams; s++)
      {
        dp_air_t air;
        DP_REQUIRE (dp_air_init (&air, NULL, 0, DP_CCSDS_415_FS, cn0,
                                 9001u + 2u * s + (unsigned)f, RF_PUSH));
        dp_async_dsss_receiver_state_t *rx = rf_rx (code, fcs[f]);
        DP_REQUIRE (rx != NULL);
        pfa      = rx->pfa;
        size_t n = 0, no = 0, by[4] = { 0, 0, 0, 0 };
        for (size_t k = 0; k < pushes; k++)
          {
            const int was = rx->state;
            DP_REQUIRE (dp_air_next (&air, x, RF_PUSH));
            (void)dp_async_dsss_receiver_steps (rx, x, RF_PUSH, out, ocap);
            const int now = rx->state;
            n += was == ASYNC_DSSS_RX_SEARCHING && now != was;
            no += was == ASYNC_DSSS_RX_REFINING
                  && now == ASYNC_DSSS_RX_SEARCHING;
            if (now == ASYNC_DSSS_RX_TRACKING)
              {
                by[dp_async_dsss_receiver_get_handover_source (rx) & 3]++;
                dp_async_dsss_receiver_reset (rx);
              }
          }
        const size_t open = rx->state == ASYNC_DSSS_RX_REFINING;
        DP_CHECK_MSG (n == no + by[1] + by[2] + by[3] + open,
                      "every false seed is refused or handed over");
        if (emit)
          printf ("%.1f,%u,%.0f,%zu,%zu,%zu,%zu,%zu,%zu\n", fcs[f] / 1e9, s,
                  secs, n, no, by[ASYNC_DSSS_RX_HO_DATA],
                  by[ASYNC_DSSS_RX_HO_FINE], by[ASYNC_DSSS_RX_HO_SEED], open);
        seeds += n - open;
        refused += no;
        for (int i = 0; i < 4; i++)
          src[i] += by[i];
        dp_async_dsss_receiver_destroy (rx);
        dp_air_free (&air);
      }
  /* The control: a run that met no false seed has shown nothing. */
  DP_CHECK_MSG (seeds > 0, "the search made false seeds to refuse");
  DP_CHECK_MSG (src[ASYNC_DSSS_RX_HO_SEED] == 0,
                "noise never hands over the bare seed");
  if (!emit)
    printf ("  search on noise: %.0f s, %zu false seeds, %zu refused\n",
            2.0 * streams * secs, seeds, refused);
  if (seeds > 0)
    /* Two decisions a seed, each at pfa. */
    rate_row ("a false seed is handed over", seeds - refused, seeds, 2.0 * pfa,
              emit);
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

/* One hand-over dwell: the emitter at the 415.1 point, the receiver seeded
   on the truth's code phase and the truth's Doppler plus `off`. Returns the
   error of what was handed over against the channel's offset at the hand-over
   sample (NAN if it stuck, or the seed was refused) and the source (NONE for
   a refusal, -1 if it stuck). */
static int
one_handover (const uint8_t *code, double fc, double cn0, double rate,
              uint32_t s, size_t o, double off_frac, double *err, int *src)
{
  const double                    chip = dp_ccsds_415_chip_rate (fc);
  const size_t                    ocap = 1u << 14;
  float complex                  *x    = dp_xmalloc (RF_PUSH * sizeof *x);
  float complex                  *out  = dp_xmalloc (ocap * sizeof *out);
  dp_async_dsss_receiver_state_t *rx   = rf_rx (code, fc);
  DP_REQUIRE (rx != NULL);
  const double     off = rx->acq->search->doppler_res_hz * off_frac;
  dp_air_emitter_t e   = dp_s415_emitter (
      code, fc,
      -DP_CCSDS_415_SPAN_HZ
          + 2.0 * DP_CCSDS_415_SPAN_HZ * ((double)o + 0.5)
                / (double)RF_OFFSETS,
      rate == 0.0 ? 0.0 : (s & 1u ? rate : -rate), cn0, 0.0, 100u + s);
  e.frame_off
      = (size_t)(37u * (unsigned)o + 101u * s) % DP_CCSDS_415_FRAME_SYM;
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
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, ph, t0.car_hz + off, cn0)
              == DP_OK);
  const uint64_t fed  = rf_until_decided (rx, &air, x, out, ocap);
  const uint64_t at   = at0 + (rx->samples_in - rx->state_samples);
  const int      kept = fed && rx->state == ASYNC_DSSS_RX_TRACKING;
  *err                = kept ? dp_async_dsss_receiver_get_doppler_hz (rx)
                                   - dp_air_truth (&air, 0, at).car_hz
                             : NAN;
  *src = fed ? dp_async_dsss_receiver_get_handover_source (rx) : -1;
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  free (x);
  free (out);
  return 0;
}

/* HAND-OVER: the offset grid at carrier `fc`, Es/N0 `esn0`, ramp
   magnitude `rate`. */
static int
handover_rows (const uint8_t *code, double fc, double esn0, double rate,
               size_t seeds, int emit, int rates)
{
  const double cn0 = dp_ccsds_415_cn0 (esn0);
  const size_t n   = RF_OFFSETS * seeds;
  double      *eb  = dp_xmalloc (n * sizeof *eb);
  size_t       k = 0, stuck = 0, sb[4] = { 0 };
  for (uint32_t s = 1; s <= seeds; s++)
    for (size_t o = 0; o < RF_OFFSETS; o++, k++)
      {
        const double frac
            = -1.0 + 2.0 * ((double)o + 0.5) / (double)RF_OFFSETS;
        int hb = 0;
        DP_REQUIRE (one_handover (code, fc, cn0, rate, s, o, frac, &eb[k], &hb)
                    == 0);
        stuck += hb < 0;
        if (hb >= 0 && hb < 4)
          sb[hb]++;
        if (emit && !rates)
          printf ("%.1f,%.1f,%.0f,%u,%.3f,%.2f,%d\n", fc / 1e9, esn0,
                  rate == 0.0 ? 0.0 : (s & 1u ? rate : -rate), s, frac, eb[k],
                  hb);
      }
  DP_CHECK_MSG (stuck == 0, "every hand-over dwell leaves refining");
  DP_CHECK_MSG (sb[ASYNC_DSSS_RX_HO_SEED] == 0,
                "a signal never hands over the bare seed");
  if (emit && rates)
    printf ("%.1f,%.1f,%.0f,%zu,%zu,%zu,%zu,%zu\n", fc / 1e9, esn0, rate, n,
            sb[ASYNC_DSSS_RX_HO_NONE], sb[ASYNC_DSSS_RX_HO_DATA],
            sb[ASYNC_DSSS_RX_HO_FINE], sb[ASYNC_DSSS_RX_HO_SEED]);
  if (rates)
    {
      double lo, hi;
      dp_wilson ((double)sb[ASYNC_DSSS_RX_HO_NONE], (double)n, &lo, &hi);
      DP_CHECK_MSG (lo <= 1.0 - ASYNC_DSSS_RX_FINE_P_HO,
                    "a signal at the design C/N0 is not shown to be refused "
                    "more often than the hand-over is designed to miss");
    }
  if (!emit)
    {
      printf ("    %.1f GHz %4.1f dB %s: %zu dwells (fine %zu, data %zu, "
              "refused %zu)\n",
              fc / 1e9, esn0, rate == 0.0 ? "static" : "+/-R_env", n,
              sb[ASYNC_DSSS_RX_HO_FINE], sb[ASYNC_DSSS_RX_HO_DATA],
              sb[ASYNC_DSSS_RX_HO_NONE]);
      err_col ("handed over", eb, n);
    }
  free (eb);
  return 0;
}

/* The hand-over ring's fallback (async_dsss_receiver_core.c, "The
   fallback"; test_async_dsss_receiver_core.c's
   _test_fallback_is_chunk_invariant): a refine that decides further past
   its estimate than refine_hist_cap starts the live chain at the first
   whole period at or past D - cap. Reached when D > cap and the chain
   started exactly there. A refused seed starts no chain, and its search
   restarts at that same sample, so the start is read from there. The
   sweep is refine_sequential false (the default) only: with it true an
   estimator that fires early leaves the start behind the ring, and the
   fallback is that mode's ordinary hand-over
   (test_async_dsss_receiver_core.c's _test_sequential_handover_on_a_ramp).
   CODE7 at 1 Mcps, seeded at phase 0 / 0 Hz, fed complex unit noise
   (dp_cgauss, seeds 0x2974 + i), 8 sample rates x 5 symbol rates x 3
   refine_max_error_db x 11 seeds, 1,320 geometries. It reads 29 of 1,089
   decided (231 never decide), 6 of them handed over and 23 refused; before the
   refusal (doppler#3791) the same 29 all tracked. The record
   fallback-454049484 reads 0 with the refine Dll's output sized for two epochs
   (#3281) and 423 at one epoch's dumps (doppler#3393 holds the 0 against the
   29). Prints the counts and each geometry that reached it. */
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
fallback_sweep (void)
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
                    RF_CODE7, 7, 1.0e6, sym[b], fsc[a] * 1.0e6, 2, 58.0, 1e-2,
                    0.9, 500.0, 4, 8, 0, err[c], 4, 14.0, 32, 8, false, 100000,
                    0.0, 0.0, false, 0.0, 0.0, true);
            if (!rx)
              {
                refused++;
                continue;
              }
            (void)dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 58.0);
            /* Up to the decision and no further, in short calls: the start
               is the same at any chunking, and a refused receiver's search
               is then read before it can restart again. */
            for (size_t at = 0;
                 rx->state == ASYNC_DSSS_RX_REFINING && at + 32 <= n; at += 32)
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
  printf ("fallback sweep: %zu geometries, refused %zu, undecided %zu, "
          "scored %zu (handed over %zu, seed refused %zu), reached the "
          "fallback %zu (handed over %zu)\n",
          total, refused, undecided, total - refused - undecided, tracked,
          total - refused - undecided - tracked, reached, tracked_reached);
  DP_CHECK_MSG (total - refused - undecided > 0,
                "the sweep scored geometries");
  free (x);
  free (out);
  return 0;
}

int
main (int argc, char **argv)
{
  int      check = 0, emit = 0, fb = 0, noise = 0, search = 0, nrates = 0;
  int      signal  = 0;
  double   only_fc = 0.0;
  unsigned dwells = RF_DWELLS, streams = 9;
  double   secs = 600.0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      emit |= strcmp (argv[i], "--emit") == 0;
      fb |= strcmp (argv[i], "--fallback-sweep") == 0;
      noise |= strcmp (argv[i], "--noise-only") == 0;
      search |= strcmp (argv[i], "--search-noise") == 0;
      nrates |= strcmp (argv[i], "--rates") == 0;
      signal |= strcmp (argv[i], "--signal-rates") == 0;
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
      DP_REQUIRE (fallback_sweep () == 0);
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
      DP_REQUIRE (search_noise (code, streams, secs, emit) == 0);
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --search-noise");
    }
  static const double fcs[2]   = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double esn0s[2] = { 4.0, 7.0 };
  const double        rates[2] = { 0.0, dp_s415_r_env () };
  if (!emit)
    printf ("refine: 415.1-B-1, 11 MSa/s, 3000 sym/s; refine_sequential "
            "false (one test an estimator); C/N0 at the antenna\n");
  DP_REQUIRE_MSG (only_fc == 0.0 || only_fc == fcs[0] || only_fc == fcs[1],
                  "--fc is one of the two carriers");
  if (signal)
    {
      DP_REQUIRE_MSG (dwells % RF_OFFSETS == 0,
                      "--dwells is whole offset grids");
      if (emit)
        printf ("# signal_rates\n"
                "fc_ghz,esn0_db,rate_hz_s,dwells,refused,data,fine,seed\n");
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
            "fc_ghz,dwells,refused,data_ready,data,fine,seed,mean_s\n");
  for (int f = check ? 1 : 0; f < 2; f++)
    if (only_fc == 0.0 || only_fc == fcs[f])
      DP_REQUIRE (noise_rows (code, fcs[f], dwells, emit, nrates) == 0);
  if (noise)
    {
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_refine");
      DP_TEST_END ("validate_async_dsss_receiver_refine --noise-only");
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

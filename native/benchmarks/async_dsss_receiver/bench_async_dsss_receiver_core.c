/* bench_async_dsss_receiver_core.c -- the receiver, per sample, at the
 * CCSDS 415.1-B-1 specification point: one receiver searching, one refining
 * and one tracking, at the two band ends.
 *
 * The point (docs/design/async-dsss-receiver.md section 1): a 1,023-chip
 * code at fc x 31/21216 chips a second (the CCSDS 415.1-B-1 forward-link
 * coherence ratio), 3,000 sym/s, fed 11 MSa/s directly (its search resamples
 * to the 2,048-sample epoch; refine and tracking run at 11 MSa/s), +/-1,500
 * Hz, the residual's rate bound R_env (dp_s415_r_env(), 11 Hz/s), a
 * 275-symbol data-free window in every 1,000-symbol frame, and the carrier
 * set, so the code rate is aided from the carrier. The design C/N0 is 4 dB
 * Es/N0 (38.77 dB-Hz), the shipped awgn. Two carriers, the band's ends:
 * 2.2 GHz (3.215 Mcps) and 2.8 GHz (4.091 Mcps).
 *
 * The emitter is the CCSDS default Gold code through the on-air pool rows'
 * chain (spec_src_init()): the library's continuous DSSS synth, a
 * RateConverter to 11 MSa/s, then a DopplerChannel at the carrier at
 * -1,000 Hz, so its clocks dilate with the carrier as the receiver's aiding
 * assumes. It is made a block at a time, outside the timed call.
 *
 * SEARCH is fed noise alone, one dwell (D code periods of input) a round, so
 * every round carries one decide pass: a round shorter than a dwell would
 * let the fastest-round statistic skip it. The row is recorded only if the
 * receiver searched for every sample fed.
 *
 * REFINE seeds the receiver by hand and times 65,536-sample rounds inside the
 * dwell, before it decides (run_spec_refine()). The decision itself, once a
 * seed, is in the push that starts tracking, below.
 *
 * TRACK lets the receiver search, hand over, refine and pull in on its own
 * (no seed), bounded at SPEC_MAX_LOCK_S, then times 65,536-sample rounds
 * with both locks up and no state change (run_spec_track()). The emitter
 * holds its Doppler: the tracking cost does not depend on a ramp, and a row
 * must lock to be timed at all.
 *
 * Each rate is per receiver. The rows run on one thread; those named
 * `threads=all` run the search on every core, asked for by name
 * (set_threads (0)): a receiver's own default is at most four.
 *
 * The same receiver is then watched (run_spec_watched(), doppler#4164): every
 * probe on, thinned by a count or on a cadence, the records read after each
 * round and that in the time. steps[track,...] is what they compare with.
 *
 * FRAMES is the same tracking on a signal that carries CCSDS 415.1-B-1 frames
 * of 64 octets, which the receiver finds, decodes and checks
 * (run_spec_frames()). The rows above carry random data and no frame.
 *
 * PUSH times single calls of PUSH_N samples, the ones that do far more work
 * than the rest (doppler#3972): the push that finds a signal, the push that
 * starts tracking, and the push that ends a dwell of a search that finds
 * nothing. Each has a typical and a worst row; see push_rows() for what
 * the two are. The search fed the same way, every push of its dwells
 * counted, is steps[search,...,push=4096].
 *
 * CREATE, PUSH[first-dwell] and PUSH[first-track] time a receiver in a process
 * of its own, which is what a caller's first receiver costs (run_fresh()).
 *
 * With DP_RX_THREADS set to a list such as "1 2 4 all" it records none of
 * these: it prints the search's slow pushes and its whole cost at each of
 * those thread counts, and stops (`make bench-rx-threads`, doppler#4024).
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/gold/gold_core.h"
#include "doppler/timing/timing_core.h"
#include "dp_air_test.h"
#include "dp_bench.h"
#include "dp_host.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "jm_bench.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <sys/wait.h> /* a new process a round */
#include <unistd.h>
#endif

/* Samples per timed round of the tracking row, and the rounds timed. */
#define BLOCK 65536
/* Timed rounds of steps[track] after TRACK_SETTLE untimed blocks. The
 * Python face (bench_async_dsss_receiver.py) times the same 10 rounds after
 * the same 2 untimed calls, so the two faces share one window. */
#define ITERATIONS 10

static double
min_sec (const double *t, int n)
{
  double m = t[0];
  for (int r = 1; r < n; r++)
    if (t[r] < m)
      m = t[r];
  return m;
}

/* Searching for EVERY sample fed so far, or a message naming what broke.
   The state alone is not enough: a false alarm that refines and is then
   refused at the hand-over comes back to SEARCHING within the run, and its
   refine would be timed as search. Entering a state zeroes state_samples,
   so `state_samples == fed` says it never left; a refused hit (one that
   never refines) still counts in refused_hits, which must not move. */
static int
searching (const dp_async_dsss_receiver_state_t *rx, uint64_t fed,
           uint64_t refused0, const char *when)
{
  dp_async_dsss_receiver_status_t st = dp_async_dsss_receiver_status (rx);
  if (st.state == DP_ASYNC_DSSS_RX_SEARCHING && st.state_samples == fed
      && st.refused_hits == refused0)
    return 1;
  (void)fprintf (stderr,
                 "bench_async_dsss_receiver[search]: %s, state=%d, "
                 "state_samples=%llu of %llu fed, refused_hits=%llu (was "
                 "%llu) -- a timing would measure a receiver that did not "
                 "search all along\n",
                 when, st.state, (unsigned long long)st.state_samples,
                 (unsigned long long)fed, (unsigned long long)st.refused_hits,
                 (unsigned long long)refused0);
  return 0;
}

/* Tracking with both locks, or a message naming what was lost. */
static int
tracking (const dp_async_dsss_receiver_state_t *rx, const char *when)
{
  dp_async_dsss_receiver_status_t st = dp_async_dsss_receiver_status (rx);
  int cl = dp_async_dsss_receiver_get_code_locked (rx);
  int sl = dp_async_dsss_receiver_get_symbol_locked (rx);
  if (st.state == DP_ASYNC_DSSS_RX_TRACKING && cl == 1 && sl == 1)
    return 1;
  (void)fprintf (stderr,
                 "bench_async_dsss_receiver[track]: %s, state=%d "
                 "code_locked=%d locked=%d -- a timing would measure a "
                 "receiver that is not tracking with both locks\n",
                 when, st.state, cl, sl);
  return 0;
}

/* Tracking with the code lock up, or a message naming what was lost: the
   requirement of the specification rows after the timed rounds. The code
   flag is the presence flag and is sized through the detection module. The
   symbol flag is NOT required here: on main its rule is the literal 0.5 up
   after 30 symbols, 0.3 down after 15, with no rates behind it (#3253), and
   at the certified 4 dB Es/N0 its metric lives at 0.3 to 0.55, straddling
   both thresholds, so it drops in some timed windows and not in others on
   any head. The row prints it instead, with the fraction of timed blocks it
   was up. When the
   sized symbol lock lands (#3253), these rows require both flags again and
   this function goes. */
static int
tracking_code_locked (const dp_async_dsss_receiver_state_t *rx,
                      const char                           *when)
{
  dp_async_dsss_receiver_status_t st = dp_async_dsss_receiver_status (rx);
  int cl = dp_async_dsss_receiver_get_code_locked (rx);
  if (st.state == DP_ASYNC_DSSS_RX_TRACKING && cl == 1)
    return 1;
  (void)fprintf (stderr,
                 "bench_async_dsss_receiver[spec track]: %s, state=%d "
                 "code_locked=%d -- a timing would measure a receiver "
                 "that is not tracking with the code lock\n",
                 when, st.state, cl);
  return 0;
}

/* Blocks fed after both locks come up and before the timed rounds: the
   lock-up settles there. run_spec_track() feeds them untimed. */
#define TRACK_SETTLE 2u
/* ── At the 415.1-B-1 specification point ─────────────────────────────────
 * The receiver as docs/design/async-dsss-receiver.md §1 specifies it: a
 * 1,023-chip code at fc x 31/21216 chips a second (the CCSDS 415.1-B-1
 * forward-link coherence ratio), 3,000 sym/s, fed 11 MSa/s directly (its
 * search resamples to the 2,048-sample epoch; refine and tracking run at
 * 11 MSa/s), +/-1,500 Hz, the residual's rate R_env as the rate bound
 * (dp_s415_r_env(), 11 Hz/s; v0.85.0 and earlier measured a 400 Hz/s
 * bound, which searched shallower), a 275-symbol code-only
 * window and the carrier set, so the code rate is aided from the carrier.
 * The design C/N0 is 4 dB Es/N0 (38.77 dB-Hz), the shipped awgn. Two
 * carriers, the band's ends: 2.2 GHz (3.215 Mcps) and 2.8 GHz (4.091 Mcps).
 *
 * The emitter is the CCSDS default Gold code through the on-air pool rows'
 * chain (spec_src_init()): the library's continuous DSSS synth, a
 * RateConverter to 11 MSa/s, then a DopplerChannel at the carrier at
 * -1,000 Hz, so its clocks dilate with the carrier as the
 * receiver's aiding assumes: the on-air pool rows' chain. It is made a block
 * at a time, outside the timed call. The emitter holds its Doppler: the
 * tracking cost does not depend on a ramp (9.0 to 9.9 ns a sample with and
 * without +400 Hz/s, measured when these rows were written), and a row must
 * lock to be timed at all.
 *
 * SEARCH is fed noise alone, one dwell (D code periods of input) a round, so
 * every round carries one decide pass: a round shorter than a dwell would
 * let the fastest-round statistic skip it. TRACK lets the receiver search,
 * hand over, refine and pull in on its own (no seed), bounded at
 * SPEC_MAX_LOCK_S, then times 65,536-sample rounds with both locks up and
 * no state change (run_spec_track()). */
#define SPEC_MAX_LOCK_S 3.0
/* Timed rounds of steps[search] after 2 untimed blocks; the Python face
 * times the same 10 after the same 2 (bench_async_dsss_receiver.py). */
#define SPEC_ITERS 10

typedef struct
{
  const char *tag; /* "2.2GHz" */
  double      carrier_hz;
  int         threads; /* 1, or 0 for every core */
} spec_pt_t;

/* The spec-point stream at 11 MSa/s, a block at a time: the use-case
   scene (native/tests/dp_air_test.h -- the library's continuous DSSS synth
   with PRBS data and a 275-symbol code-only window opening every
   1,000-symbol frame, the front end's converter to 11 MSa/s, a
   DopplerChannel 1 kHz off, the shipped AWGN); `amp` 0 is noise alone. */
typedef struct
{
  dp_air_t air;
} spec_src_t;

static void
spec_src_free (spec_src_t *s)
{
  dp_air_free (&s->air);
}

/* `life` picks one of the scenes the push rows time: its own noise, and the
   frame starting life/LIVES of the way in, so the code-only window falls
   elsewhere against the dwells. 0 is the scene of the other rows. */
#define LIVES 9
static int
spec_src_init (spec_src_t *s, const uint8_t *code, double fc, double cn0,
               double fs_in, float amp, size_t block, unsigned life)
{
  /* on the edge: a time is compared with the same scene's in an earlier
     build */
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, -1000.0, 0.0,
                         cn0 + (amp > 0.0f ? 20.0 * log10 ((double)amp) : 0.0),
                         DP_S415_START_ON_EDGE, 100u);
  e.frame_off = e.frame_sym * life / LIVES;
  return dp_air_init (&s->air, &e, amp > 0.0f ? 1 : 0, fs_in, cn0,
                      7919u + life, block);
}

static int
spec_src_next (spec_src_t *s, float _Complex *x, size_t n)
{
  return dp_air_next (&s->air, x, n);
}

/* The point's receiver on the row's thread count. One thread is the
   receiver's speed goal; every core is a count a caller asks for, and a row
   of it is wall time, named so. */
static dp_async_dsss_receiver_state_t *
spec_rx (const uint8_t *code, const spec_pt_t *pt)
{
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, pt->carrier_hz, true);
  if (rx)
    (void)dp_async_dsss_receiver_set_threads (rx, pt->threads);
  return rx;
}

/* kind[params], with threads=all where the row runs on every core. */
static void
row_name (char *name, size_t n, const char *kind, const char *params,
          const spec_pt_t *pt)
{
  (void)snprintf (name, n, pt->threads == 1 ? "%s[%s]" : "%s[%s,threads=all]",
                  kind, params);
}

static void
spec_print (const char *name, double sec, size_t n, double fs_in)
{
  printf ("  %-32s %8.3f ms/round  %7.2f ns/sample  %6.2fx real time\n", name,
          sec * 1e3, sec / (double)n * 1e9, (double)n / sec / fs_in);
}

static int
run_spec_search (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  const double fs_in = DP_CCSDS_415_FS,
               chip  = dp_ccsds_415_chip_rate (pt->carrier_hz);
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  dp_async_dsss_receiver_state_t *rx = spec_rx (code, pt);
  if (!rx)
    return 1;
  const size_t    D     = dp_async_dsss_receiver_get_coherent_bins (rx);
  const size_t    block = (size_t)llround ((double)D * 1023.0 / chip * fs_in);
  float _Complex *x     = malloc (block * sizeof *x);
  float _Complex *out   = malloc (block * sizeof *out);
  spec_src_t      src;
  if (!x || !out
      || !spec_src_init (&src, code, pt->carrier_hz, cn0, fs_in, 0.0f, block,
                         0u))
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[spec search %s]: "
                     "setup failed\n",
                     pt->tag);
      return 1;
    }
  const uint64_t  refused0 = dp_async_dsss_receiver_status (rx).refused_hits;
  volatile size_t sink     = 0;
  uint64_t        pos      = 0;
  for (int b = 0; b < 2; b++, pos += block)
    {
      (void)spec_src_next (&src, x, block);
      sink += dp_async_dsss_receiver_steps (rx, x, block, out, block);
    }
  double times[SPEC_ITERS];
  for (int r = 0; r < SPEC_ITERS; r++, pos += block)
    {
      (void)spec_src_next (&src, x, block);
      uint64_t t0 = jm_bench_now_ns ();
      sink += dp_async_dsss_receiver_steps (rx, x, block, out, block);
      uint64_t t1 = jm_bench_now_ns ();
      times[r]    = jm_bench_elapsed_sec (t0, t1);
    }
  if (!searching (rx, pos, refused0, "after the timed rounds"))
    return 1;
  char name[64], params[48];
  (void)snprintf (params, sizeof params, "search,415.1,%s", pt->tag);
  row_name (name, sizeof name, "steps", params, pt);
  jm_bench_add_unit (bench, name, times, SPEC_ITERS, block, JM_BENCH_SAMPLE);
  spec_print (name, min_sec (times, SPEC_ITERS), block, fs_in);
  printf ("    D = %zu, dwell %.1f ms = %zu input samples\n", D,
          (double)block / fs_in * 1e3, block);
  (void)sink;
  dp_async_dsss_receiver_destroy (rx);
  spec_src_free (&src);
  free (x);
  free (out);
  return 0;
}

/* Refining: the receiver seeded by hand on the emitter's Doppler, so no
   search is timed, and every round inside the dwell. What the refine costs a
   sample does not depend on what it hears. */
static int
run_spec_refine (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  const double fs_in = DP_CCSDS_415_FS;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  dp_async_dsss_receiver_state_t *rx  = spec_rx (code, pt);
  float _Complex                 *x   = malloc ((size_t)BLOCK * sizeof *x);
  float _Complex                 *out = malloc ((size_t)BLOCK * sizeof *out);
  spec_src_t                      src;
  if (!rx || !x || !out
      || !spec_src_init (&src, code, pt->carrier_hz, cn0, fs_in, 1.0f, BLOCK,
                         0u)
      || dp_async_dsss_receiver_seed (rx, 0.0, -1000.0, cn0) != DP_OK)
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[spec refine %s]: "
                     "setup failed\n",
                     pt->tag);
      return 1;
    }
  volatile size_t sink = 0;
  double          times[ITERATIONS];
  for (int r = -2; r < ITERATIONS; r++) /* two blocks untimed */
    {
      (void)spec_src_next (&src, x, BLOCK);
      uint64_t t0 = jm_bench_now_ns ();
      sink += dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
      uint64_t t1 = jm_bench_now_ns ();
      if (r >= 0)
        times[r] = jm_bench_elapsed_sec (t0, t1);
    }
  const dp_async_dsss_receiver_status_t st
      = dp_async_dsss_receiver_status (rx);
  if (st.state != DP_ASYNC_DSSS_RX_REFINING
      || st.state_samples != (uint64_t)(ITERATIONS + 2) * BLOCK)
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[spec refine %s]: it left "
                     "refining in between (state=%d)\n",
                     pt->tag, st.state);
      return 1;
    }
  char name[64];
  (void)snprintf (name, sizeof name, "steps[refine,415.1,%s]", pt->tag);
  jm_bench_add_unit (bench, name, times, ITERATIONS, BLOCK, JM_BENCH_SAMPLE);
  spec_print (name, min_sec (times, ITERATIONS), BLOCK, fs_in);
  (void)sink;
  dp_async_dsss_receiver_destroy (rx);
  spec_src_free (&src);
  free (x);
  free (out);
  return 0;
}

/* What a user can choose when watching the receiver: every event of every
   probe, a tenth or a hundredth of them, or a row each 1,000 or 10,000 input
   samples. */
static const struct
{
  const char *tag;
  uint32_t    decim;
  uint64_t    cadence; /* 0: none */
} WATCHES[] = { { "watched", 1, 0 },
                { "watched,decim=10", 10, 0 },
                { "watched,decim=100", 100, 0 },
                { "watched,cadence=1000", 1, 1000 },
                { "watched,cadence=10000", 1, 10000 } };
enum
{
  N_WATCH  = sizeof WATCHES / sizeof WATCHES[0],
  TLM_RING = 1 << 18
};

/* `rx`, tracking the stream of `src` at input sample `at`, timed with each of
   WATCHES. The settings take turns, a block each, so all are timed over the
   same stretch of signal. */
static int
run_spec_watched (jm_bench_t *bench, dp_async_dsss_receiver_state_t *rx,
                  spec_src_t *src, uint64_t at, float _Complex *x,
                  float _Complex *out, const spec_pt_t *pt)
{
  dp_tlm_t     *t[N_WATCH] = { NULL };
  dp_tlm_rec_t *rec        = malloc ((size_t)TLM_RING * sizeof *rec);
  double        times[N_WATCH][ITERATIONS];
  size_t        got[N_WATCH] = { 0 };
  int           ok           = rec != NULL;
  for (int w = 0; w < N_WATCH; w++)
    ok = ok && (t[w] = dp_tlm_create (TLM_RING)) != NULL;
  for (int r = 0; ok && r < ITERATIONS; r++)
    for (int w = 0; ok && w < N_WATCH; w++)
      {
        ok = dp_async_dsss_receiver_set_telemetry (rx, t[w], "rx",
                                                   WATCHES[w].decim)
                 == DP_OK
             && (!WATCHES[w].cadence
                 || dp_tlm_set_cadence (t[w], "rx", WATCHES[w].cadence, "last")
                        == DP_OK)
             && spec_src_next (src, x, BLOCK);
        const uint64_t t0 = jm_bench_now_ns ();
        dp_tlm_set_now (t[w], at);
        (void)dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
        got[w] += dp_tlm_read (t[w], 0, rec, TLM_RING);
        times[w][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        at += BLOCK;
      }
  (void)dp_async_dsss_receiver_set_telemetry (rx, NULL, NULL, 1);
  for (int w = 0; w < N_WATCH; w++)
    {
      ok = ok && got[w] > 0 && dp_tlm_dropped (t[w]) == 0;
      char name[JM_BENCH_NAME_LEN];
      (void)snprintf (name, sizeof name, "steps[track,415.1,%s,%s]", pt->tag,
                      WATCHES[w].tag);
      if (ok)
        {
          jm_bench_add_unit (bench, name, times[w], ITERATIONS, BLOCK,
                             JM_BENCH_SAMPLE);
          spec_print (name, min_sec (times[w], ITERATIONS), BLOCK,
                      DP_CCSDS_415_FS);
        }
      dp_tlm_destroy (t[w]);
    }
  free (rec);
  if (!ok)
    (void)fprintf (stderr,
                   "bench_async_dsss_receiver[watched %s]: no records, or "
                   "some were dropped\n",
                   pt->tag);
  return ok && tracking_code_locked (rx, "after the watched rounds") ? 0 : 1;
}

static int
run_spec_track (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  const double fs_in = DP_CCSDS_415_FS;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const size_t maxb = (size_t)(SPEC_MAX_LOCK_S * fs_in) / BLOCK;
  dp_async_dsss_receiver_state_t *rx  = spec_rx (code, pt);
  float _Complex                 *x   = malloc ((size_t)BLOCK * sizeof *x);
  float _Complex                 *out = malloc ((size_t)BLOCK * sizeof *out);
  spec_src_t                      src;
  if (!rx || !x || !out
      || !spec_src_init (&src, code, pt->carrier_hz, cn0, fs_in, 1.0f, BLOCK,
                         0u))
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[spec track %s]: "
                     "setup failed\n",
                     pt->tag);
      return 1;
    }
  volatile size_t sink = 0;
  size_t          b    = 0;
  for (; b < maxb; b++)
    {
      (void)spec_src_next (&src, x, BLOCK);
      sink += dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
      if (dp_async_dsss_receiver_get_tracking (rx)
          && dp_async_dsss_receiver_get_code_locked (rx)
          && dp_async_dsss_receiver_get_symbol_locked (rx))
        break;
    }
  if (b == maxb)
    {
      dp_async_dsss_receiver_status_t st = dp_async_dsss_receiver_status (rx);
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[spec track %s]: no lock "
                     "within %.0f s (state=%d code_locked=%d locked=%d, "
                     "%.0f Hz)\n",
                     pt->tag, SPEC_MAX_LOCK_S, st.state,
                     dp_async_dsss_receiver_get_code_locked (rx),
                     dp_async_dsss_receiver_get_symbol_locked (rx),
                     dp_async_dsss_receiver_get_doppler_hz (rx));
      return 1;
    }
  for (size_t k = 0; k < TRACK_SETTLE; k++)
    {
      (void)spec_src_next (&src, x, BLOCK);
      sink += dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
    }
  if (!tracking (rx, "after the lead-in"))
    return 1;
  const uint64_t s0 = dp_async_dsss_receiver_status (rx).state_samples;
  double         times[ITERATIONS];
  int            symbol_up_blocks = 0;
  for (int r = 0; r < ITERATIONS; r++)
    {
      (void)spec_src_next (&src, x, BLOCK);
      uint64_t t0 = jm_bench_now_ns ();
      sink += dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
      uint64_t t1 = jm_bench_now_ns ();
      times[r]    = jm_bench_elapsed_sec (t0, t1);
      symbol_up_blocks += dp_async_dsss_receiver_get_symbol_locked (rx) == 1;
    }
  if (!tracking_code_locked (rx, "after the timed rounds"))
    return 1;
  if (dp_async_dsss_receiver_status (rx).state_samples - s0
      != (uint64_t)ITERATIONS * BLOCK)
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[spec track %s]: it "
                     "left tracking in between\n",
                     pt->tag);
      return 1;
    }
  char name[64];
  (void)snprintf (name, sizeof name, "steps[track,415.1,%s]", pt->tag);
  jm_bench_add_unit (bench, name, times, ITERATIONS, BLOCK, JM_BENCH_SAMPLE);
  spec_print (name, min_sec (times, ITERATIONS), BLOCK, fs_in);
  printf ("    locked after %.2f s, tracking at %.0f Hz\n",
          (double)(b + 1) * BLOCK / fs_in,
          dp_async_dsss_receiver_get_doppler_hz (rx));
  printf ("    symbol lock %s at the end, up in %d of %d timed blocks "
          "(printed, not required: #3253)\n",
          dp_async_dsss_receiver_get_symbol_locked (rx) == 1 ? "up" : "DOWN",
          symbol_up_blocks, ITERATIONS);
  (void)sink;
  const int bad = run_spec_watched (
      bench, rx, &src, (uint64_t)(b + 1 + TRACK_SETTLE + ITERATIONS) * BLOCK,
      x, out, pt);
  dp_async_dsss_receiver_destroy (rx);
  spec_src_free (&src);
  free (x);
  free (out);
  return bad;
}

/* ── Tracking a signal with frames ────────────────────────────────────────
 * A round lasts as long as one frame with the run ahead of it, a third of a
 * second. A shorter round has no frame's end in it most of the time, and the
 * tools that compare two builds keep a row's fastest round. 10 dB Es/N0, where
 * a frame of 64 octets nearly always arrives whole; a round that gives out no
 * good frame is refused. */
#define FRAME_OCTETS 64u
/* The emitter sends its bits once: 6.6 s, for up to 3 s of lead-in and
 * ITERATIONS rounds. */
#define FRAME_PERIODS 20u
#define FRAME_ESN0_DB 10.0

static int
run_spec_frames (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  static uint8_t bits[FRAME_PERIODS * 1024u], data[8u * FRAME_OCTETS];
  static float _Complex x[BLOCK], out[BLOCK];
  const double cn0  = dp_ccsds_415_cn0 (FRAME_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  uint32_t     seed = 415u;
  size_t       n    = 0;
  for (size_t k = 0; k < FRAME_PERIODS; k++)
    {
      for (size_t i = 0; i < sizeof data; i++)
        data[i] = dp_bit (&seed) < 0;
      n += dp_ccsds_415_period (NULL, data, FRAME_OCTETS, bits + n,
                                sizeof bits - n, NULL, NULL);
    }
  dp_air_emitter_t e = dp_s415_emitter (code, pt->carrier_hz, -1000.0, 0.0,
                                        cn0, DP_S415_START_ON_EDGE, 100u);
  e.code_only_sym = e.frame_sym = 0; /* the gap is in the bits */
  e.bits                        = bits;
  e.n_bits                      = n;
  const double period_s = (double)n / FRAME_PERIODS / DP_CCSDS_415_SYM_TEST;
  const size_t blocks   = (size_t)ceil (period_s * DP_CCSDS_415_FS / BLOCK);
  const size_t lead     = (size_t)(SPEC_MAX_LOCK_S * DP_CCSDS_415_FS) / BLOCK;
  dp_air_t     air;
  dp_async_dsss_receiver_state_t *rx = spec_rx (code, pt);
  if (!rx || !dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 7919u, BLOCK))
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_receiver[frames %s]: setup "
                     "failed\n",
                     pt->tag);
      return 1;
    }
  volatile size_t sink = 0;
  size_t          b    = 0;
  while (b++ < lead && !dp_async_dsss_receiver_get_good_frames (rx))
    {
      (void)dp_air_next (&air, x, BLOCK);
      sink += dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
    }
  double times[ITERATIONS];
  int    ok = tracking (rx, "after its first frame");
  for (int r = 0; ok && r < ITERATIONS; r++)
    {
      const size_t had = dp_async_dsss_receiver_get_good_frames (rx);
      times[r]         = 0.0;
      for (size_t k = 0; k < blocks; k++)
        {
          (void)dp_air_next (&air, x, BLOCK);
          const uint64_t t0 = jm_bench_now_ns ();
          sink += dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
          times[r] += jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        }
      ok = dp_async_dsss_receiver_get_good_frames (rx) > had;
    }
  (void)sink;
  ok = ok && tracking (rx, "after the timed frames");
  if (ok)
    {
      char name[64];
      (void)snprintf (name, sizeof name, "steps[track,415.1,%s,frames]",
                      pt->tag);
      jm_bench_add_unit (bench, name, times, ITERATIONS, blocks * BLOCK,
                         JM_BENCH_SAMPLE);
      spec_print (name, min_sec (times, ITERATIONS), blocks * BLOCK,
                  DP_CCSDS_415_FS);
    }
  else
    (void)fprintf (stderr,
                   "bench_async_dsss_receiver[frames %s]: a round "
                   "gave out no good frame\n",
                   pt->tag);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  return !ok;
}

/* ── The slow pushes (doppler#3972) ───────────────────────────────────────
 * A caller feeding PUSH_N samples at a time has that much signal's time,
 * PUSH_N / 11 MSa/s = 372 us, before the next push is due. A push that takes
 * longer must be ridden over with a buffer, and a row that times whole
 * dwells averages it away. */
#define PUSH_N 4096
#define PUSH_ITERS 10
/* Dwells of noise timed: every one the receiver decides from its create. */
#define DWELLS 9

/* Record one kind of slow push as two rows. t[r * events + e] is event e in
 * round r, and every round replays the same events from the same samples.
 *   typical: a round is the MEDIAN over its events
 *   worst:   a round is the SLOWEST of its events
 * The tools that compare two builds keep a row's fastest round. A row whose
 * rounds were single events would then report the best event and call it the
 * worst. Here an interrupt can only slow some of the rounds, and the fastest
 * one still holds the event that does the most work. */
static void
push_rows (jm_bench_t *bench, const char *kind, const spec_pt_t *pt,
           const double *t, int events)
{
  static const char *const stat[2] = { "typical", "worst" };
  double                   rows[2][PUSH_ITERS];
  for (int r = 0; r < PUSH_ITERS; r++)
    {
      double v[LIVES > DWELLS ? LIVES : DWELLS];
      memcpy (v, t + (size_t)r * (size_t)events, (size_t)events * sizeof *v);
      qsort (v, (size_t)events, sizeof *v, jm_dcmp);
      rows[0][r] = v[events / 2];
      rows[1][r] = v[events - 1];
    }
  for (int k = 0; k < 2; k++)
    {
      char name[64], params[48];
      (void)snprintf (params, sizeof params, "%s,415.1,%s,%s", kind, pt->tag,
                      stat[k]);
      row_name (name, sizeof name, "push", params, pt);
      jm_bench_add_unit (bench, name, rows[k], PUSH_ITERS, 1, JM_BENCH_CALL);
      const double sec = min_sec (rows[k], PUSH_ITERS);
      printf ("  %-36s %8.3f ms  %5.1f pushes of signal\n", name, sec * 1e3,
              sec * DP_CCSDS_415_FS / PUSH_N);
    }
}

static int
push_failed (const char *tag, const char *what)
{
  (void)fprintf (stderr, "bench_async_dsss_receiver[push %s]: %s\n", tag,
                 what);
  return 1;
}

/* The push that finds a signal and the push that starts tracking. A life is
 * one receiver from its create to its first tracking push, on its own scene
 * (spec_src_init()'s `life`), found and handed over by itself. Its samples
 * are kept, and each round is a new receiver over the same ones, so a round
 * must find and start tracking in the same pushes or the row is refused. */
static int
run_push_life (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  const double fs_in = DP_CCSDS_415_FS;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const size_t    maxp = (size_t)(SPEC_MAX_LOCK_S * fs_in) / PUSH_N;
  double          find[PUSH_ITERS * LIVES], start[PUSH_ITERS * LIVES];
  double          other = 0.0; /* the slowest push of no recorded kind */
  size_t          kept  = 0;   /* pushes x holds */
  float _Complex *x     = malloc (maxp * PUSH_N * sizeof *x);
  float _Complex *out   = malloc ((size_t)PUSH_N * sizeof *out);
  double         *t     = malloc (maxp * sizeof *t);
  double         *lo    = malloc (maxp * sizeof *lo);
  if (!x || !out || !t || !lo)
    return push_failed (pt->tag, "out of memory");
  volatile size_t sink = 0;
  for (unsigned life = 0; life < LIVES; life++)
    {
      spec_src_t src;
      if (!spec_src_init (&src, code, pt->carrier_hz, cn0, fs_in, 1.0f, PUSH_N,
                          life))
        return push_failed (pt->tag, "setup failed");
      size_t found0 = 0, track0 = 0;
      kept = 0;
      for (int r = 0; r < PUSH_ITERS; r++)
        {
          dp_async_dsss_receiver_state_t *rx = spec_rx (code, pt);
          if (!rx)
            return push_failed (pt->tag, "no receiver");
          size_t found = maxp, track = maxp;
          for (size_t p = 0; p < maxp && track == maxp; p++)
            {
              float _Complex *xp = x + p * PUSH_N;
              if (p == kept)
                {
                  (void)spec_src_next (&src, xp, PUSH_N);
                  kept++;
                }
              const int      was = dp_async_dsss_receiver_status (rx).state;
              const uint64_t dw  = rx->acq->search->dwells;
              const uint64_t t0  = jm_bench_now_ns ();
              sink += dp_async_dsss_receiver_steps (rx, xp, PUSH_N, out,
                                                    PUSH_N);
              const uint64_t t1  = jm_bench_now_ns ();
              const int      now = dp_async_dsss_receiver_status (rx).state;
              t[p]               = jm_bench_elapsed_sec (t0, t1);
              /* A dwell's end is run_push_dwell()'s row, not another kind. */
              if (rx->acq->search->dwells != dw)
                lo[p] = 0.0;
              else if (r == 0 || t[p] < lo[p])
                lo[p] = t[p];
              if (was == DP_ASYNC_DSSS_RX_SEARCHING && now != was)
                found = p;
              if (now == DP_ASYNC_DSSS_RX_TRACKING)
                track = p;
            }
          const double hz = dp_async_dsss_receiver_get_doppler_hz (rx);
          dp_async_dsss_receiver_destroy (rx);
          if (track == maxp || found >= track)
            return push_failed (pt->tag, "it did not find, refine and then "
                                         "track, each in its own push");
          /* The emitter is at -1,000 Hz: anything else is a false alarm. */
          if (fabs (hz + 1000.0) > 50.0)
            return push_failed (pt->tag, "it tracks something else");
          if (r == 0)
            {
              found0 = found;
              track0 = track;
            }
          if (found != found0 || track != track0)
            return push_failed (pt->tag, "a replay took other pushes");
          find[(size_t)r * LIVES + life]  = t[found];
          start[(size_t)r * LIVES + life] = t[track];
        }
      for (size_t p = 0; p <= track0; p++)
        if (p != found0 && p != track0 && lo[p] > other)
          other = lo[p];
      spec_src_free (&src);
    }
  push_rows (bench, "find", pt, find, LIVES);
  push_rows (bench, "start-track", pt, start, LIVES);
  printf ("    slowest push of any other kind, %d lives: %.3f ms\n", LIVES,
          other * 1e3);
  (void)sink;
  free (x);
  free (out);
  free (t);
  free (lo);
  return 0;
}

/* The push that ends a dwell of noise, which decides it and finds nothing:
 * the ones that advance the engine's count of decided dwells. And what the
 * search costs in all when it is fed this way, a push at a time: the same
 * dwells, every push of them, per sample. */
static int
run_push_dwell (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  const double fs_in = DP_CCSDS_415_FS;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  double          ends[PUSH_ITERS * DWELLS];
  const size_t    maxp = (size_t)(SPEC_MAX_LOCK_S * fs_in) / PUSH_N;
  float _Complex *x    = malloc (maxp * PUSH_N * sizeof *x);
  float _Complex *out  = malloc ((size_t)PUSH_N * sizeof *out);
  spec_src_t      src;
  if (!x || !out
      || !spec_src_init (&src, code, pt->carrier_hz, cn0, fs_in, 0.0f, PUSH_N,
                         0u))
    return push_failed (pt->tag, "setup failed");
  volatile size_t sink            = 0;
  size_t          kept            = 0;
  double          all[PUSH_ITERS] = { 0 };
  for (int r = 0; r < PUSH_ITERS; r++)
    {
      dp_async_dsss_receiver_state_t *rx = spec_rx (code, pt);
      if (!rx)
        return push_failed (pt->tag, "no receiver");
      size_t p = 0;
      for (int d = 0; d < DWELLS && p < maxp; p++)
        {
          float _Complex *xp = x + p * PUSH_N;
          if (p == kept)
            {
              (void)spec_src_next (&src, xp, PUSH_N);
              kept++;
            }
          const uint64_t was = rx->acq->search->dwells;
          const uint64_t t0  = jm_bench_now_ns ();
          sink += dp_async_dsss_receiver_steps (rx, xp, PUSH_N, out, PUSH_N);
          const uint64_t t1 = jm_bench_now_ns ();
          const double   dt = jm_bench_elapsed_sec (t0, t1);
          all[r] += dt;
          if (rx->acq->search->dwells != was)
            ends[r * DWELLS + d++] = dt;
        }
      if (p == maxp || rx->acq->search->dwells != DWELLS)
        return push_failed (pt->tag, "a push did not end one dwell");
      if (!searching (rx, (uint64_t)p * PUSH_N, 0, "after the dwells"))
        return 1;
      dp_async_dsss_receiver_destroy (rx);
    }
  push_rows (bench, "dwell-end", pt, ends, DWELLS);
  /* Every replay ends its last dwell at the same push, the last one made. */
  char name[64], params[48];
  (void)snprintf (params, sizeof params, "search,415.1,%s,push=%d", pt->tag,
                  PUSH_N);
  row_name (name, sizeof name, "steps", params, pt);
  jm_bench_add_unit (bench, name, all, PUSH_ITERS, kept * PUSH_N,
                     JM_BENCH_SAMPLE);
  spec_print (name, min_sec (all, PUSH_ITERS), kept * PUSH_N, fs_in);
  (void)sink;
  spec_src_free (&src);
  free (x);
  free (out);
  return 0;
}

/* ── The search against its thread count (doppler#4024) ───────────────────
 * What a wider fan buys and what it costs: the slow pushes, and the whole
 * search with the CPU time beside the wall time. Every count is fed the same
 * samples, made beforehand, and the counts take turns inside a round, so a
 * drift of the machine falls on all of them.
 *
 * Each count runs twice a round. BACK TO BACK, a push follows the last at
 * once, so the search's workers are fed as fast as they can go. PACED, push
 * k is made no earlier than k times its duration, as a live stream makes it,
 * and the workers sleep in between and must be woken: the price a benchmark
 * that never waits cannot see. The schedule is absolute, so a late push does
 * not move the ones after it. */
#define SWEEP_MAX 16
#define SWEEP_ROUNDS 3

/* One entry of the table. */
typedef struct
{
  int  ask; /* what set_threads() is given; 0 is every core */
  int  run; /* what get_threads() then says */
  char note[48];
} sweep_n_t;

/* One pass over a stretch of samples. */
typedef struct
{
  double   wall, cpu; /* seconds inside steps(), and of the process ... */
  size_t   fed;       /* ... over these samples: see sweep_pass() */
  double   end, last; /* the slowest push that ended a dwell; the last one */
  double   slowest;
  unsigned late, pushes, dwells;
  int      left; /* pushes after which it was no longer searching */
} sweep_pass_t;

/* What a row prints: a round's slowest, from the round where it was least,
   and the search's cost from its fastest round. `any` and `late` are over
   every push of every round. */
typedef struct
{
  double       end, find, any;
  unsigned     late, pushes;
  sweep_pass_t whole[2]; /* fed PUSH_N at a time, and a dwell at a time */
} sweep_cell_t;

/* A new receiver over pushes of @p n samples from @p x: @p pushes of them,
 * or fewer if it decides DWELLS dwells of noise first. The wall and CPU time
 * start when it has decided its first dwell, so they cover as many decisions
 * as dwells of samples whatever the size of a push. */
static int
sweep_pass (sweep_pass_t *o, const uint8_t *code, const spec_pt_t *pt,
            const float _Complex *x, size_t pushes, size_t n,
            float _Complex *out, int paced)
{
  dp_async_dsss_receiver_state_t *rx = spec_rx (code, pt);
  if (!rx)
    return 0;
  dp_sample_clock_t clk;
  *o         = (sweep_pass_t){ 0 };
  double cpu = 0.0;
  size_t p   = 0;
  dp_sample_clock_init (&clk, DP_CCSDS_415_FS, 0);
  for (; p < pushes && rx->acq->search->dwells < DWELLS; p++)
    {
      const uint64_t was = rx->acq->search->dwells;
      const uint64_t t0  = jm_bench_now_ns ();
      (void)dp_async_dsss_receiver_steps (rx, x + p * n, n, out, n);
      const uint64_t t1 = jm_bench_now_ns ();
      /* Sleeps until the next push is due. One that is past due is late. */
      if (paced)
        (void)dp_sample_clock_pace (&clk, n);
      const double dt = jm_bench_elapsed_sec (t0, t1);
      o->last         = dt;
      if (was)
        {
          o->wall += dt;
          o->fed += n;
        }
      else if (rx->acq->search->dwells)
        cpu = dp_host_cpu_us ();
      if (dt > o->slowest)
        o->slowest = dt;
      if (rx->acq->search->dwells != was && dt > o->end)
        o->end = dt;
      o->left += dp_async_dsss_receiver_status (rx).state
                 != DP_ASYNC_DSSS_RX_SEARCHING;
    }
  o->cpu    = (dp_host_cpu_us () - cpu) * 1e-6;
  o->late   = (unsigned)clk.underruns;
  o->pushes = (unsigned)p;
  o->dwells = (unsigned)rx->acq->search->dwells;
  dp_async_dsss_receiver_destroy (rx);
  return 1;
}

/* Count a pass's pushes into the row. */
static void
sweep_count (sweep_cell_t *c, const sweep_pass_t *o)
{
  if (o->slowest > c->any)
    c->any = o->slowest;
  c->late += o->late;
  c->pushes += o->pushes;
}

/* DP_RX_THREADS into entries, each count once, the default's among them. */
static int
sweep_counts (const char *list, const uint8_t *code, sweep_n_t *v)
{
  dp_async_dsss_receiver_state_t *rx
      = dp_s415_rx (code, DP_CCSDS_415_FC_LO, true);
  if (!rx)
    return 0;
  const int def = dp_async_dsss_receiver_get_threads (rx);
  int       n = 0, has_default = 0;
  for (const char *s = list;;)
    {
      s += strspn (s, " ,");
      const size_t len = strcspn (s, " ,");
      char        *end;
      long         ask = 0;
      if (!len && has_default)
        break;
      if (!len)
        ask = def; /* the list lacks it */
      else if (len != 3 || strncmp (s, "all", 3) != 0)
        {
          ask = strtol (s, &end, 10);
          if (end != s + len || ask < 1 || ask > 1024)
            {
              (void)fprintf (stderr,
                             "DP_RX_THREADS: \"%.*s\" is not a thread count "
                             "or \"all\"\n",
                             (int)len, s);
              n = 0;
              break;
            }
        }
      s += len;
      (void)dp_async_dsss_receiver_set_threads (rx, (int)ask);
      const int run = dp_async_dsss_receiver_get_threads (rx);
      int       k   = 0;
      while (k < n && v[k].run != run)
        k++;
      if (k == SWEEP_MAX)
        {
          (void)fprintf (stderr, "DP_RX_THREADS: more than %d counts\n",
                         SWEEP_MAX);
          n = 0;
          break;
        }
      if (k == n)
        {
          v[n++] = (sweep_n_t){ .ask = (int)ask, .run = run };
          if (run == def)
            {
              (void)snprintf (v[k].note, sizeof v[k].note, "default");
              has_default = 1;
            }
        }
      /* A count that runs as another is that row, and the row says so. */
      const size_t at = strlen (v[k].note);
      if (ask == 0)
        (void)snprintf (v[k].note + at, sizeof v[k].note - at, "%sall",
                        at ? ", " : "");
      else if (ask != run)
        (void)snprintf (v[k].note + at, sizeof v[k].note - at, "%s%ld asked",
                        at ? ", " : "", ask);
    }
  dp_async_dsss_receiver_destroy (rx);
  return n;
}

static void
sweep_print (const sweep_n_t *v, int n, const sweep_cell_t *c, int paced)
{
  printf ("\n%s\n", paced ? "PACED: each push when a live stream makes it"
                          : "BACK TO BACK: each push follows the last");
  printf ("%-20s | %-34s | %-37s | %s\n", "", "slowest push of 4,096, ms",
          "search, 4,096 a push", "search, a dwell a push");
  printf ("%-20s | %7s %7s %7s %10s | %6s %6s %8s %6s %6s | %6s %6s %8s %6s "
          "%6s\n",
          "threads", "dwell", "find", "any", "late", "wall", "CPU", "CPU/wall",
          "MS/s", "x real", "wall", "CPU", "CPU/wall", "MS/s", "x real");
  for (int i = 0; i < n; i++, c++)
    {
      char name[64], late[32] = "-";
      (void)snprintf (name, sizeof name, v[i].note[0] ? "%d (%s)" : "%d",
                      v[i].run, v[i].note);
      if (paced)
        (void)snprintf (late, sizeof late, "%u/%u", c->late, c->pushes);
      printf ("%-20s | %7.3f %7.3f %7.3f %10s", name, c->end * 1e3,
              c->find * 1e3, c->any * 1e3, late);
      for (int k = 0; k < 2; k++)
        {
          const sweep_pass_t *w    = &c->whole[k];
          const double        rate = (double)w->fed / w->wall;
          printf (" | %6.1f %6.1f %8.2f %6.0f %6.1f", w->wall * 1e3,
                  w->cpu * 1e3, w->cpu / w->wall, rate / 1e6,
                  rate / DP_CCSDS_415_FS);
        }
      printf ("\n");
    }
}

static int
run_sweep_carrier (const uint8_t *code, spec_pt_t pt, const sweep_n_t *v,
                   int n, int rounds)
{
  const double fs_in = DP_CCSDS_415_FS;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const size_t    maxp = (size_t)(SPEC_MAX_LOCK_S * fs_in) / PUSH_N;
  sweep_cell_t    cell[2][SWEEP_MAX] = { 0 };
  float _Complex *x                  = malloc (maxp * PUSH_N * sizeof *x);
  float _Complex *out                = malloc (maxp * PUSH_N * sizeof *out);
  if (!x || !out)
    return push_failed (pt.tag, "out of memory");

  /* Stretch 0 is noise, DWELLS dwells of it; the others are the lives of
     run_push_life(), each up to the push that finds the signal. */
  for (unsigned s = 0; s <= LIVES; s++)
    {
      spec_src_t src;
      pt.threads                         = 1;
      dp_async_dsss_receiver_state_t *rx = spec_rx (code, &pt);
      if (!rx
          || !spec_src_init (&src, code, pt.carrier_hz, cn0, fs_in,
                             s ? 1.0f : 0.0f, PUSH_N, s ? s - 1u : 0u))
        return push_failed (pt.tag, "setup failed");
      const size_t block = (size_t)llround (
          (double)dp_async_dsss_receiver_get_coherent_bins (rx) * 1023.0
          / dp_ccsds_415_chip_rate (pt.carrier_hz) * fs_in);
      size_t pushes = 0;
      /* A dwell is decided up to two of these pushes late. */
      const size_t dwells = DWELLS + 2;
      for (size_t p = 0; p < maxp; p++)
        {
          (void)spec_src_next (&src, x + p * PUSH_N, PUSH_N);
          (void)dp_async_dsss_receiver_steps (rx, x + p * PUSH_N, PUSH_N, out,
                                              PUSH_N);
          const int state = dp_async_dsss_receiver_status (rx).state;
          if (!pushes
              && (s ? state != DP_ASYNC_DSSS_RX_SEARCHING
                    : rx->acq->search->dwells == DWELLS))
            pushes = p + 1;
          if (s ? state == DP_ASYNC_DSSS_RX_TRACKING
                : pushes && (p + 1) * PUSH_N >= dwells * block)
            break;
        }
      const double hz = dp_async_dsss_receiver_get_doppler_hz (rx);
      dp_async_dsss_receiver_destroy (rx);
      spec_src_free (&src);
      if (!pushes || (s && fabs (hz + 1000.0) > 50.0))
        return push_failed (pt.tag, s ? "it did not find the signal"
                                      : "it did not decide the dwells");
      if (!s)
        {
          printf ("\n%s: a dwell is %zu samples, %.1f ms; the search is "
                  "timed over %d of them, noise alone\n",
                  pt.tag, block, (double)block / fs_in * 1e3, DWELLS - 1);
        }

      double best[2][SWEEP_MAX];
      for (int r = 0; r < rounds; r++)
        for (int m = 0; m < 2; m++)
          for (int i = 0; i < n; i++)
            {
              sweep_cell_t *c = &cell[m][i];
              sweep_pass_t  o, d;
              pt.threads = v[i].ask;
              if (!sweep_pass (&o, code, &pt, x, pushes, PUSH_N, out, m))
                return push_failed (pt.tag, "no receiver");
              sweep_count (c, &o);
              if (s)
                {
                  if (o.left != 1)
                    return push_failed (pt.tag, "a replay found it in "
                                                "another push");
                  if (r == 0 || o.last < best[m][i])
                    best[m][i] = o.last;
                  continue;
                }
              if (!sweep_pass (&d, code, &pt, x, dwells, block, out, m))
                return push_failed (pt.tag, "no receiver");
              if (o.left || d.left || o.dwells != DWELLS || d.dwells != DWELLS)
                return push_failed (pt.tag, "it did not search throughout");
              if (r == 0 || o.end < c->end)
                c->end = o.end;
              if (r == 0 || o.wall < c->whole[0].wall)
                c->whole[0] = o;
              if (r == 0 || d.wall < c->whole[1].wall)
                c->whole[1] = d;
            }
      /* The slowest scene, each at its fastest round. */
      for (int m = 0; s && m < 2; m++)
        for (int i = 0; i < n; i++)
          if (best[m][i] > cell[m][i].find)
            cell[m][i].find = best[m][i];
    }
  for (int m = 0; m < 2; m++)
    sweep_print (v, n, cell[m], m);
  free (x);
  free (out);
  return 0;
}

static int
run_threads_sweep (const char *list, const uint8_t *code)
{
  sweep_n_t   v[SWEEP_MAX];
  const char *e      = getenv ("DP_RX_THREADS_ROUNDS");
  const int   rounds = e && *e ? atoi (e) : SWEEP_ROUNDS;
  const int   n      = sweep_counts (list, code, v);
  if (rounds < 1)
    (void)fprintf (stderr, "DP_RX_THREADS_ROUNDS: \"%s\" is not a count\n", e);
  if (n < 1 || rounds < 1)
    return 1;
  char cpu[160];
  dp_host_cpu_model (cpu, sizeof cpu);
  printf ("AsyncDsssReceiver's search against its threads: CCSDS 415.1-B-1, "
          "11 MSa/s, 4 dB Es/N0\n%s, %d logical cores; %d rounds, the counts "
          "in turn. Wall and CPU in ms.\n"
          "4,096 samples last %.3f ms: a push that takes longer needs a "
          "buffer ahead of it.\n",
          cpu, dp_host_cores (), rounds, PUSH_N / DP_CCSDS_415_FS * 1e3);
  static const spec_pt_t pts[] = { { "2.2GHz", DP_CCSDS_415_FC_LO, 1 },
                                   { "2.8GHz", DP_CCSDS_415_FC_HI, 1 } };
  for (size_t i = 0; i < sizeof pts / sizeof *pts; i++)
    if (run_sweep_carrier (code, pts[i], v, n, rounds) != 0)
      return 1;
  printf (
      "\ndwell: the slowest push that ends a dwell and finds nothing. find: "
      "the slowest that finds the\nsignal, over %d scenes. Both are taken "
      "from the fastest round. any: the slowest push of all rounds.\nlate: "
      "pushes done after the next one was due, over all rounds. CPU: every "
      "thread's, waiting between\npushes included; wall is the time inside "
      "steps(). Starting to track is left out: it never fans out.\n",
      LIVES);
  return 0;
}

#ifndef _WIN32
/* A receiver's create and its first dwell in a process that has made none
 * before (doppler#4048). Every row above replays a receiver, and a replay
 * takes its memory from the one before it, already in use; here each round
 * is a new process, so the memory's first use is in the figures. It is run
 * before the others for the same reason: a child starts with its parent's
 * heap. The first dwell's row is the slowest push up to the one that decides
 * it, on noise; with `track` the scene has a signal and the row is the push
 * that starts tracking it. The source runs, and both buffers are used, before
 * the create; each push's samples are made outside its time. */
static int
fresh_round (const uint8_t *code, const spec_pt_t *pt, bool track,
             double sec[2])
{
  const double fs_in = DP_CCSDS_415_FS;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const size_t    maxp = (size_t)(SPEC_MAX_LOCK_S * fs_in) / PUSH_N;
  float _Complex *x    = malloc ((size_t)PUSH_N * sizeof *x);
  float _Complex *out  = malloc ((size_t)PUSH_N * sizeof *out);
  spec_src_t      src;
  if (!x || !out
      || !spec_src_init (&src, code, pt->carrier_hz, cn0, fs_in,
                         track ? 1.0f : 0.0f, PUSH_N, 0u))
    return 0;
  for (size_t i = 0; i < PUSH_N; i++)
    out[i] = 1.0f;
  (void)spec_src_next (&src, x, PUSH_N);
  uint64_t                        t0 = jm_bench_now_ns ();
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, pt->carrier_hz, true);
  sec[0] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
  sec[1] = 0.0;
  if (!rx)
    return 0;
  (void)dp_async_dsss_receiver_set_threads (rx, 1);
  volatile size_t sink = 0;
  int             now  = DP_ASYNC_DSSS_RX_SEARCHING;
  for (size_t p = 0; p < maxp && now != DP_ASYNC_DSSS_RX_TRACKING
                     && (track || !rx->acq->search->dwells);
       p++)
    {
      if (p > 0)
        (void)spec_src_next (&src, x, PUSH_N);
      t0 = jm_bench_now_ns ();
      sink += dp_async_dsss_receiver_steps (rx, x, PUSH_N, out, PUSH_N);
      const double dt = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      if (track || dt > sec[1])
        sec[1] = dt;
      now = dp_async_dsss_receiver_status (rx).state;
    }
  (void)sink;
  return track ? now == DP_ASYNC_DSSS_RX_TRACKING
               : rx->acq->search->dwells == 1;
}

static int
run_fresh (jm_bench_t *bench, const uint8_t *code, const spec_pt_t *pt)
{
  double t[3][PUSH_ITERS];
  for (int r = 0; r < 2 * PUSH_ITERS; r++)
    {
      const bool track = r >= PUSH_ITERS;
      int        fd[2], status = 0;
      double     sec[2];
      (void)fflush (NULL);
      if (pipe (fd) != 0)
        return push_failed (pt->tag, "no pipe");
      const pid_t pid = fork ();
      if (pid == 0)
        {
          const int ok = fresh_round (code, pt, track, sec)
                         && write (fd[1], sec, sizeof sec) == sizeof sec;
          _exit (ok ? 0 : 1);
        }
      (void)close (fd[1]);
      const int got = pid > 0 && read (fd[0], sec, sizeof sec) == sizeof sec;
      (void)close (fd[0]);
      if (pid < 0 || waitpid (pid, &status, 0) != pid || status != 0 || !got)
        return push_failed (pt->tag, "a new process did not reach its push");
      if (track)
        t[2][r - PUSH_ITERS] = sec[1];
      else
        {
          t[0][r] = sec[0];
          t[1][r] = sec[1];
        }
    }
  static const char *const row[3]
      = { "create[415.1,%s]", "push[first-dwell,415.1,%s]",
          "push[first-track,415.1,%s]" };
  for (int k = 0; k < 3; k++)
    {
      char name[64];
      (void)snprintf (name, sizeof name, row[k], pt->tag);
      jm_bench_add_unit (bench, name, t[k], PUSH_ITERS, 1, JM_BENCH_CALL);
      qsort (t[k], PUSH_ITERS, sizeof t[k][0], jm_dcmp);
      printf ("  %-36s %8.3f ms  median of %d new processes, %.3f to %.3f\n",
              name, t[k][PUSH_ITERS / 2] * 1e3, PUSH_ITERS, t[k][0] * 1e3,
              t[k][PUSH_ITERS - 1] * 1e3);
    }
  return 0;
}
#endif

int
main (void)
{
  jm_bench_t _bench = { 0 };

  static const spec_pt_t pts[] = { { "2.2GHz", DP_CCSDS_415_FC_LO, 1 },
                                   { "2.8GHz", DP_CCSDS_415_FC_HI, 1 },
                                   { "2.2GHz", DP_CCSDS_415_FC_LO, 0 },
                                   { "2.8GHz", DP_CCSDS_415_FC_HI, 0 } };
  /* The CCSDS default Gold code, as wfm.Gold() makes it. */
  static uint8_t   gold[1023];
  dp_gold_state_t *gs = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  if (!gs || dp_gold_generate (gs, 1023, gold, 1023) != 1023)
    return 1;
  dp_gold_destroy (gs);

  const char *sweep = getenv ("DP_RX_THREADS");
  if (sweep && *sweep)
    return run_threads_sweep (sweep, gold);

  printf ("=== async_dsss_receiver at the 415.1-B-1 specification point: "
          "11 MSa/s in, 3,000 sym/s, 4 dB Es/N0 ===\n");
#ifndef _WIN32
  for (size_t i = 0; i < sizeof pts / sizeof *pts; i++)
    if (pts[i].threads == 1 && run_fresh (&_bench, gold, &pts[i]) != 0)
      return 1;
#endif
  for (size_t i = 0; i < sizeof pts / sizeof *pts; i++)
    if (run_spec_search (&_bench, gold, &pts[i]) != 0
        /* refining and tracking never fan: one row a carrier says it all */
        || (pts[i].threads == 1
            && (run_spec_refine (&_bench, gold, &pts[i]) != 0
                || run_spec_track (&_bench, gold, &pts[i]) != 0))
        /* one row for what a frame costs: it is the same at each carrier */
        || (i == 0 && run_spec_frames (&_bench, gold, &pts[i]) != 0)
        || run_push_life (&_bench, gold, &pts[i]) != 0
        || run_push_dwell (&_bench, gold, &pts[i]) != 0)
      return 1;

  jm_bench_write_json (&_bench, "async_dsss_receiver");
  return 0;
}

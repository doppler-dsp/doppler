/* bench_async_dsss_pool_core.c -- what a pool of receivers costs per input
 * sample at the CCSDS 415.1-B-1 specification point, at the two band ends.
 *
 * The point (docs/design/async-dsss-receiver.md section 1): a 1,023-chip
 * Gold code at fc x 31/21216 chips a second, 3,000 sym/s, 4 dB Es/N0,
 * captured at 11 MSa/s and fed to the pool directly (its search resamples
 * to the 2,048-sample epoch itself). The search's rate bound is the
 * residual's R_env (dp_s415_r_env()), the span +/-1,500 Hz, and the
 * data-free window 275 symbols in every 1,000-symbol frame. The carriers
 * are the band's ends, 2.2 GHz and 2.8 GHz. Every push is the pool's own
 * dwell, D code periods at the receivers' rate, so every row times the same
 * number of samples per carrier.
 *
 * Each row runs the pool with emitters on the air and times a push only in
 * steady state: each expected emitter held by its own receiver (by tracked
 * Doppler), nothing released since the push before, one settled push after
 * lock skipped, and the search run as the row expects (every period while a
 * receiver is idle; not at all when none is). So a row is the cost of
 * holding those signals while searching, not of acquiring them
 * (acquisitions and refines are excluded). A row whose pool does not reach
 * that state is refused, not timed.
 *
 * The emitters are the use-case scene of native/tests/dp_air_test.h: the
 * library's continuous DSSS synth, each with its own random payload and the
 * point's data-free window, a converter to 11 MSa/s, a DopplerChannel on the
 * carrier, and the shipped AWGN at the design C/N0 (38.77 dB-Hz). The nine
 * emitters sit 311 Hz apart from -1,335 Hz to +1,154 Hz and hold their
 * Doppler; a tracked Doppler is matched within 150 Hz. The stream is made a
 * push at a time, outside the timed call.
 *
 * Rows per carrier:
 *   K=0, n=1, threads=1:   one receiver, searching on noise alone;
 *   K=9, threads=1/4/8:    ten receivers, nine held and the tenth idle, so the
 *                          search runs every period, on that many threads;
 *   K=10, no-search, t=1:  ten receivers, all ten held, so no receiver is
 *                          idle and the search does NOT run, by design. This
 *                          row is a holding cost, not a search cost.
 *
 * The search's expected periods for a push follow from the row: the periods
 * fed when a receiver is idle, 0 when none is (K < n, else 0). A push that
 * does not match its row's expectation is not steady state, and a row with
 * no steady pushes is refused.
 *
 * The join rows time what the others exclude: one receiver on one thread
 * takes one emitter from silence to tracking, fed one group at a time (16
 * code periods, DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN), and the row is the
 * slowest of those pushes: the search's detection or the refine's estimate,
 * whichever costs more. A stream stays on time while that push takes no
 * longer than its samples last. Two sample rates, because the estimate's
 * cost once depended on how the rate factored: at 10 MSa/s, 3,182 samples a
 * period, it took 1.8 s (doppler#3785).
 *
 * The keep-up rows leave nothing out (doppler#3359). Ten receivers are fed
 * one group at a time and every push counts, the slow ones that end a dwell
 * or refine a signal among them: `keepup` is the time of all of them, so its
 * ratio to real time is the average a stream has to stay under 1 on, and
 * `latest` is how long after a group's last sample its push returned at
 * worst, which is what a buffer in front of the pool has to cover besides
 * the group itself. The groups arrive on the sample clock, and a push that
 * runs over delays the ones behind it. Three scenes: ten emitters that
 * arrive at once, from the first sample until all ten are held; ten held;
 * and nine held while the tenth receiver searches. The sources send on one
 * frame clock, as the use case has it, so the code-only gaps line up in all
 * three: an emitter lags the first by its code phase alone, 0.28 ms at most
 * for ten. Every receiver is then in its gap, and back on data, at one
 * moment. `make bench-pool-keepup`
 * prints the table over both carriers, 11 and 12 MSa/s, 1, 4 and 8 threads,
 * and telemetry on; the published set has one thread at 11 MSa/s.
 *
 * On one thread the ten-receiver row answers: a pool of N idle receivers
 * costs one search, or N (docs/design/async-dsss-receiver.md section 5). */
#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/gold/gold_core.h"
#include "dp_air_test.h"
#include "dp_host.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "jm_bench.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CODE_LEN 1023
/* Timed pushes per row, each in steady state. Untimed pushes run until the
 * steady rule first holds for one push (settled == 1); the next push is the
 * first timed one, as in the Python face (bench_async_dsss_pool.py). A push
 * that is not steady inside the window is not timed: the loop pushes on, up
 * to AIR_MAX_PUSHES, and a change of held set drops the times taken on the
 * other set. The Python face refuses the row at that push instead. */
#define AIR_ITERS 10
#define AIR_MAX_PUSHES 80
#define AIR_MAX_K 16
#define AIR_FRAME_SYM 1000u

static double
min_sec (const double *t, int n)
{
  double m = t[0];
  for (int r = 1; r < n; r++)
    if (t[r] < m)
      m = t[r];
  return m;
}

/* The operating point a row runs at: one band end. */
typedef struct
{
  double chip;        /* chips a second */
  double cn0;         /* the design C/N0, dB-Hz */
  double carrier_hz;  /* RF carrier */
  double span_hz;     /* the receivers' doppler_uncertainty, +/- */
  double code_only_s; /* the search's code-only window */
  double rate_hz_s;   /* the search's rate bound */
  double f_lo, f_hi;  /* emitters spread over [f_lo, f_hi] at the start */
  double ramp_hz_s;   /* every emitter's Doppler rate */
  double tol_hz;      /* a tracked Doppler within this of its emitter's */
  size_t code_only_sym, frame_sym; /* the synth's data-free window */
} air_pt_t;

typedef struct
{
  const char *name;
  int         k;       /* emitters on the air; each is held */
  size_t      rx;      /* receivers in the pool; the rest idle */
  int         threads; /* the pool's worker threads */
} air_row_t;

/* Emitter k's Doppler, Hz, t seconds into the stream: spread over the
   point's [f_lo, f_hi], all on the point's ramp. */
static double
air_doppler (const air_pt_t *pt, int k, int k_on, double t)
{
  return pt->f_lo + (pt->f_hi - pt->f_lo) * ((double)k + 0.37) / (double)k_on
         + pt->ramp_hz_s * t;
}

/* K emitters and the noise as one stream at 11 MSa/s, made a push at a
   time: the use-case scene (native/tests/dp_air_test.h) -- each emitter the
   library's continuous DSSS synth with its own payload and the point's
   code-only window, the front end's converter to 11 MSa/s, a DopplerChannel at
   its Doppler on the point's ramp -- plus the shipped AWGN at the point's
   C/N0. */
typedef struct
{
  dp_air_t air;
  uint8_t *bits; /* the emitters' payloads, one after another */
} air_src_t;

static void
air_src_free (air_src_t *a)
{
  dp_air_free (&a->air);
  free (a->bits);
  a->bits = NULL;
}

static int
air_src_init (air_src_t *a, const uint8_t *code, const air_row_t *w,
              const air_pt_t *pt, double sym, double fs_in, size_t block,
              double secs)
{
  dp_air_emitter_t e[DP_AIR_MAX_K];
  /* A payload is sent once, so each holds more symbols than `secs` does. */
  const size_t n_bits = (size_t)(secs * sym) + 1000u;
  if (w->k > DP_AIR_MAX_K)
    return 0;
  a->bits = malloc (w->k > 0 ? (size_t)w->k * n_bits : 1u);
  if (!a->bits)
    return 0;
  uint32_t st = 8807u;
  for (size_t i = 0; i < (size_t)w->k * n_bits; i++)
    a->bits[i] = dp_bit (&st) > 0;
  for (int k = 0; k < w->k; k++)
    {
      e[k]               = (dp_air_emitter_t){ 0 };
      e[k].code          = code;
      e[k].code_len      = CODE_LEN;
      e[k].chip_rate     = pt->chip;
      e[k].sym_rate      = sym;
      e[k].carrier_hz    = pt->carrier_hz;
      e[k].f0_hz         = air_doppler (pt, k, w->k, 0.0);
      e[k].rate_hz_s     = pt->ramp_hz_s;
      e[k].cn0_dbhz      = pt->cn0;
      e[k].code_only_sym = pt->code_only_sym;
      e[k].frame_sym     = pt->frame_sym;
      /* 98.5 chips apart, so no two emitters share a lag. */
      e[k].lag_s  = 98.5 * (double)k / pt->chip;
      e[k].seed   = 100u + (uint32_t)k;
      e[k].bits   = a->bits + (size_t)k * n_bits;
      e[k].n_bits = n_bits;
    }
  return dp_air_init (&a->air, e, w->k, fs_in, pt->cn0, 8807u, block);
}

/* The set of emitters the pool holds (bit j: emitter j), or -1 when it
   holds anything the row does not expect: every tracking receiver must sit
   within tol of a different emitter's Doppler, so a duplicate, a ghost, a
   sidelobe or a track on no emitter fails it. Every emitter must be held
   by exactly one receiver. */
static int
air_holds (dp_async_dsss_pool_state_t *p, const air_row_t *w,
           const air_pt_t *pt, double t)
{
  int held[AIR_MAX_K] = { 0 }, n = 0;
  for (size_t i = 0; i < w->rx; i++)
    {
      dp_async_dsss_receiver_status_t st = dp_async_dsss_pool_status (p, i);
      if (st.state != DP_ASYNC_DSSS_RX_TRACKING)
        continue;
      int k = -1;
      for (int j = 0; j < w->k && k < 0; j++)
        if (!held[j]
            && fabs (st.doppler_hz - air_doppler (pt, j, w->k, t))
                   < pt->tol_hz)
          k = j;
      if (k < 0)
        return -1;
      held[k] = 1;
      n++;
    }
  if (n != w->k)
    return -1;
  int set = 0;
  for (int j = 0; j < w->k; j++)
    set |= held[j] << j;
  return set;
}

/* The next `n` samples of the stream into `x`. */
static int
air_src_next (air_src_t *a, float _Complex *x, size_t n)
{
  /* A payload run dry is silence, and a push of it times nothing. */
  return dp_air_next (&a->air, x, n) && !dp_air_data_ended (&a->air);
}

/* The pool a row runs: every receiver at the point, at fs_in. */
static dp_async_dsss_pool_state_t *
air_pool (const uint8_t *code, const air_pt_t *pt, double sym, double fs_in,
          size_t rx, int threads)
{
  return dp_async_dsss_pool_create (
      code, CODE_LEN, rx, pt->chip, sym, fs_in, 2, pt->cn0, 1e-3, 0.9,
      pt->span_hz, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, pt->carrier_hz,
      2.0, false, pt->code_only_s, pt->rate_hz_s, threads, true);
}

/* Joins timed per row, each a new pool on the same stream, and the longest
   stream one may take. */
#define JOIN_ITERS 10
#define JOIN_MAX_S 4.0

/* One join row: the slowest one-group push from the stream's first sample
   to the push after which the receiver tracks, at fs_in. */
static int
bench_join (jm_bench_t *bench, const uint8_t *code, const air_pt_t *pt,
            double sym, double fs_in, const char *name)
{
  const air_row_t w = { name, 1, 1, 1 };
  double          times[JOIN_ITERS];
  size_t          block    = 0;
  double          joined_s = 0.0;
  int             ok       = 1;
  for (int it = 0; it < JOIN_ITERS && ok; it++)
    {
      air_src_t                   src = { 0 };
      dp_async_dsss_pool_state_t *p   = air_pool (code, pt, sym, fs_in, 1, 1);
      block                           = p ? p->group : 1;
      float _Complex *x               = malloc (block * sizeof *x);
      ok            = p && x
                      && air_src_init (&src, code, &w, pt, sym, fs_in, block,
                                       JOIN_MAX_S + (double)block / fs_in);
      int    tracks = 0;
      double worst = 0.0, t = 0.0;
      while (ok && !tracks && t < JOIN_MAX_S)
        {
          ok                = air_src_next (&src, x, block);
          const uint64_t t0 = jm_bench_now_ns ();
          (void)dp_async_dsss_pool_push (p, x, block);
          const uint64_t t1  = jm_bench_now_ns ();
          const double   sec = jm_bench_elapsed_sec (t0, t1);
          worst              = sec > worst ? sec : worst;
          t += (double)block / fs_in;
          tracks = air_holds (p, &w, pt, t) >= 0;
        }
      ok        = ok && tracks;
      times[it] = worst;
      joined_s  = t;
      dp_async_dsss_pool_destroy (p);
      air_src_free (&src);
      free (x);
    }
  if (!ok)
    {
      (void)fprintf (stderr,
                     "bench_async_dsss_pool[%s]: the receiver did not take "
                     "the emitter in %.0f s\n",
                     name, JOIN_MAX_S);
      return 0;
    }
  jm_bench_add_unit (bench, name, times, JOIN_ITERS, block, JM_BENCH_SAMPLE);
  const double sec = min_sec (times, JOIN_ITERS);
  printf ("  %-42s slowest push %8.2f ms of %.2f ms of samples, tracking "
          "at %.2f s\n",
          name, sec * 1e3, (double)block / fs_in * 1e3, joined_s);
  return 1;
}

static int
bench_on_air (jm_bench_t *bench, const uint8_t *code, const air_pt_t *pt,
              double sym, const air_row_t *rows, int n_rows)
{
  const double fs_in = 11e6, chip = pt->chip;
  int          ok = 1;
  for (int r = 0; r < n_rows && ok; r++)
    {
      const air_row_t            *w   = &rows[r];
      air_src_t                   src = { 0 };
      dp_async_dsss_pool_state_t *p
          = air_pool (code, pt, sym, fs_in, w->rx, w->threads);
      /* One push: the pool's own dwell, D code periods at 11 MSa/s. */
      const size_t periods = p ? dp_async_dsss_pool_get_coherent_bins (p) : 1;
      const size_t block
          = (size_t)llround ((double)periods * CODE_LEN / chip * fs_in);
      float _Complex *x = malloc (block * sizeof *x);
      if (!p || !x
          || !air_src_init (&src, code, w, pt, sym, fs_in, block,
                            AIR_MAX_PUSHES * (double)block / fs_in))
        {
          (void)fprintf (stderr, "bench_async_dsss_pool[%s]: setup failed\n",
                         w->name);
          dp_async_dsss_pool_destroy (p);
          air_src_free (&src);
          free (x);
          ok = 0;
          break;
        }
      double   times[AIR_ITERS];
      int      got = 0, pushes = 0, settled = 0, stim_ok = 1;
      int      set = -1, timed_set = -1;
      uint64_t pushed = 0, released = 0;
      while (got < AIR_ITERS && pushes < AIR_MAX_PUSHES)
        {
          if (!air_src_next (&src, x, block))
            {
              stim_ok = 0;
              break;
            }
          const uint64_t fed0 = (pushed - p->carry_len) / p->period;
          const uint64_t s0   = p->search_periods;
          const uint64_t t0   = jm_bench_now_ns ();
          (void)dp_async_dsss_pool_push (p, x, block);
          const uint64_t t1 = jm_bench_now_ns ();
          pushed += block;
          pushes++;
          const uint64_t fed = (pushed - p->carry_len) / p->period - fed0;
          const uint64_t rel
              = p->released_duplicate + p->released_ghost + p->released_lost;
          /* Steady state: the held set the row expects, the same as the
             push before, nothing released since it, and one settled push
             skipped after lock. Every timed push holds ONE set: when it
             changes, the times taken on the other are dropped, so a row is
             the cost of holding one known set, never a mix. */
          const int now   = air_holds (p, w, pt, (double)pushed / fs_in);
          const int holds = now >= 0 && rel == released;
          released        = rel;
          settled         = holds && now == set ? settled + 1 : holds;
          set             = now;
          /* One rule for every row: the search runs every period a receiver
             is idle, so a row with an idle receiver expects the periods
             fed, and a row with none expects 0. */
          const uint64_t want_search = (size_t)w->k < w->rx ? fed : 0;
          if (settled >= 2 && p->search_periods - s0 == want_search)
            {
              if (set != timed_set)
                got = 0;
              timed_set    = set;
              times[got++] = jm_bench_elapsed_sec (t0, t1);
            }
        }
      if (!stim_ok)
        {
          (void)fprintf (stderr,
                         "bench_async_dsss_pool[%s]: the stimulus ran out of "
                         "buffer or payload\n",
                         w->name);
          ok = 0;
        }
      else if (got < AIR_ITERS)
        {
          (void)fprintf (
              stderr,
              "bench_async_dsss_pool[%s]: %d of %d pushes in steady "
              "state (one expected set held throughout, nothing "
              "released, the search as the row expects it), in %d\n",
              w->name, got, AIR_ITERS, pushes);
          ok = 0;
        }
      else
        {
          jm_bench_add_unit (bench, w->name, times, AIR_ITERS, block,
                             JM_BENCH_SAMPLE);
          const double sec = min_sec (times, AIR_ITERS);
          printf ("  %-42s D=%-3zu %7.2f ns/sample  %6.2fx real time  (%d "
                  "pushes; released dup %llu ghost %llu lost %llu)\n",
                  w->name, dp_async_dsss_pool_get_coherent_bins (p),
                  sec / (double)block * 1e9, (double)block / sec / fs_in,
                  pushes, (unsigned long long)p->released_duplicate,
                  (unsigned long long)p->released_ghost,
                  (unsigned long long)p->released_lost);
        }
      dp_async_dsss_pool_destroy (p);
      air_src_free (&src);
      free (x);
    }
  return ok;
}

/* Keeping up: the longest an arrival may take, and what a held window lasts.
   A scene is made once and kept, so a pass times the pool and not the
   source: 9 s at 12 MSa/s is 864 MB. The published rows hold for less. */
#define KEEP_JOIN_S 4.0
#define KEEP_HOLD_S 5.0
#define KEEP_HOLD_PUB_S 2.0
#define KEEP_ROUNDS 3
#define KEEP_RX 10u
#define KEEP_TLM_RING ((size_t)1 << 17)

/* What a window of consecutive pushes cost. */
typedef struct
{
  size_t pushes;
  double busy;    /* time inside push(), s */
  double slowest; /* the longest push, s */
  double latest;  /* a group's last sample to its push's return, longest, s */
  double done;    /* when the last push returned, on the sample clock, s */
} keep_t;

/* One push of `sec`, of a group that lasts `last`: it starts when the group is
   whole or when the push before it is done, whichever is later. */
static void
keep_add (keep_t *k, double sec, double last)
{
  const double due = (double)++k->pushes * last;
  k->done          = (k->done > due ? k->done : due) + sec;
  k->busy += sec;
  k->slowest = sec > k->slowest ? sec : k->slowest;
  k->latest  = k->done - due > k->latest ? k->done - due : k->latest;
}

/* How the pool runs a pass. */
typedef struct
{
  int threads;
  int tlm; /* every probe on, and the rings read after each push */
} keep_cfg_t;

/* Every probe of every receiver on. One context holds the names of fewer
   than ten receivers (DP_TLM_MAX_PROBES), so dp_async_dsss_pool_set_telemetry()
   refuses ten, and each has its own here. The pool's rule against it is about
   threads, and this is for one. */
static int
keep_watch (dp_async_dsss_pool_state_t *p, dp_tlm_t **tlm, size_t rx)
{
  for (size_t i = 0; i < rx; i++)
    {
      tlm[i] = dp_tlm_create (KEEP_TLM_RING);
      if (!tlm[i]
          || dp_async_dsss_receiver_set_telemetry (
                 dp_async_dsss_pool_receiver (p, i), tlm[i], "rx", 1)
                 != DP_OK)
        return 0;
    }
  return 1;
}

/* One pass over a scene of w->k emitters: `join` is its first sample to the
   push after which every emitter is held, `hold` the `hold_s` after that.
   Returns 1, or 0 with the reason printed. */
static int
keep_pass (const uint8_t *code, const air_pt_t *pt, double sym, double fs_in,
           const air_row_t *w, keep_cfg_t cfg, const float _Complex *x,
           size_t n, double hold_s, keep_t *join, keep_t *hold)
{
  dp_async_dsss_pool_state_t *p
      = air_pool (code, pt, sym, fs_in, w->rx, cfg.threads);
  dp_tlm_t     *tlm[KEEP_RX] = { NULL };
  dp_tlm_rec_t *rec = cfg.tlm ? malloc (KEEP_TLM_RING * sizeof *rec) : NULL;
  const char   *why = NULL;
  *join             = (keep_t){ 0 };
  *hold             = (keep_t){ 0 };
  if (!p
      || (cfg.tlm
          && (!rec || w->rx > KEEP_RX || cfg.threads != 1
              || !keep_watch (p, tlm, w->rx))))
    why = "setup failed";
  const size_t block = p ? p->group : 1;
  const double last  = (double)block / fs_in;
  const size_t want  = (size_t)ceil (hold_s / last);
  int          held  = 0;
  uint64_t     recs  = 0;
  for (size_t at = 0; !why && hold->pushes < want; at += block)
    {
      if (at + block > n)
        {
          why = held ? "the stream ended early" : "not every emitter is held";
          break;
        }
      const uint64_t t0 = jm_bench_now_ns ();
      for (size_t i = 0; cfg.tlm && i < w->rx; i++)
        dp_tlm_set_now (tlm[i], at);
      (void)dp_async_dsss_pool_push (p, x + at, block);
      for (size_t i = 0; cfg.tlm && i < w->rx; i++)
        recs += dp_tlm_read (tlm[i], 0, rec, KEEP_TLM_RING);
      keep_add (held ? hold : join,
                jm_bench_elapsed_sec (t0, jm_bench_now_ns ()), last);
      const int all = air_holds (p, w, pt, (double)(at + block) / fs_in) >= 0;
      if (!held)
        held = all;
      else if (!all && hold->pushes == want)
        why = "an emitter was lost, or a receiver holds what is none";
    }
  uint64_t dropped = 0;
  for (size_t i = 0; cfg.tlm && i < w->rx; i++)
    dropped += tlm[i] ? dp_tlm_dropped (tlm[i]) : 1;
  if (!why && cfg.tlm && (dropped || !recs))
    why = "telemetry records were dropped, or there were none";
  if (why)
    {
      printf ("  %d emitters, %.1f GHz, %.0f MSa/s, threads=%d%s: %s\n", w->k,
              pt->carrier_hz / 1e9, fs_in / 1e6, cfg.threads,
              cfg.tlm ? ", telemetry" : "", why);
      if (p)
        for (size_t i = 0; i < w->rx; i++)
          {
            const dp_async_dsss_receiver_status_t st
                = dp_async_dsss_pool_status (p, i);
            printf ("    receiver %zu: state %d, %.0f Hz\n", i, (int)st.state,
                    st.doppler_hz);
          }
    }
  dp_async_dsss_pool_destroy (p);
  for (size_t i = 0; i < KEEP_RX; i++)
    dp_tlm_destroy (tlm[i]);
  free (rec);
  return !why;
}

/* `secs` of a scene of w->k emitters, kept whole; NULL when it cannot be
   made. *n is its length, whole groups of the pool. */
static float _Complex *
keep_scene (const uint8_t *code, const air_pt_t *pt, double sym, double fs_in,
            const air_row_t *w, double secs, size_t *n)
{
  dp_async_dsss_pool_state_t *p = air_pool (code, pt, sym, fs_in, w->rx, 1);
  const size_t                block = p ? p->group : 0;
  dp_async_dsss_pool_destroy (p);
  if (!block)
    return NULL;
  const size_t    groups = (size_t)ceil (secs * fs_in / (double)block);
  air_src_t       src    = { 0 };
  float _Complex *x      = malloc (groups * block * sizeof *x);
  int             ok     = x
                           && air_src_init (&src, code, w, pt, sym, fs_in, block,
                                            secs + 1.0);
  for (size_t g = 0; ok && g < groups; g++)
    ok = air_src_next (&src, x + g * block, block);
  air_src_free (&src);
  *n = groups * block;
  if (ok)
    return x;
  free (x);
  return NULL;
}

static const char *const KEEP_WHAT[]
    = { "ten arrive", "ten held", "nine held" };

/* A line of the table: the passes' average, and the worst of them all. */
static void
keep_print (const air_pt_t *pt, double fs_in, keep_cfg_t cfg, const char *what,
            const keep_t *k, int rounds, double last)
{
  double busy = 0.0, span = 0.0, slowest = 0.0, latest = 0.0, most = 0.0;
  for (int r = 0; r < rounds; r++)
    {
      const double s = (double)k[r].pushes * last;
      busy += k[r].busy;
      span += s;
      most    = k[r].busy / s > most ? k[r].busy / s : most;
      slowest = k[r].slowest > slowest ? k[r].slowest : slowest;
      latest  = k[r].latest > latest ? k[r].latest : latest;
    }
  printf ("  %-10s  %.1f  %3.0f  %3d  %-3s  %7.3f %7.3f  %7.2f  %7.2f  %7.2f  "
          "%7.2f\n",
          what, pt->carrier_hz / 1e9, fs_in / 1e6, cfg.threads,
          cfg.tlm ? "on" : "off", busy / span, most, slowest / last,
          latest * 1e3, latest > last ? (latest - last) * 1e3 : 0.0,
          (latest + last) * 1e3);
}

/* The keep-up scenes at one carrier and rate, each configuration in turn, the
   passes on the outside. Recorded in `bench` when it is given, else printed as
   the table's lines. */
static int
bench_keepup (jm_bench_t *bench, const uint8_t *code, const air_pt_t *pt,
              double sym, double fs_in, const keep_cfg_t *cfg, int n_cfg,
              double hold_s, int rounds)
{
  enum
  {
    MOST = 8
  };
  int ok = n_cfg <= MOST && rounds <= MOST;
  for (int s = 0; ok && s < 2; s++)
    {
      const air_row_t w     = { "keepup", s ? 9 : 10, KEEP_RX, 1 };
      size_t          n     = 0;
      float _Complex *x     = keep_scene (code, pt, sym, fs_in, &w,
                                          KEEP_JOIN_S + hold_s, &n);
      static keep_t   k[3][MOST][MOST];
      double          last  = 0.0;
      size_t          block = 0;
      ok                    = x != NULL;
      for (int r = 0; ok && r < rounds; r++)
        for (int c = 0; ok && c < n_cfg; c++)
          {
            keep_t join, hold;
            ok = keep_pass (code, pt, sym, fs_in, &w, cfg[c], x, n, hold_s,
                            &join, &hold);
            k[s ? 2 : 1][c][r] = hold;
            if (!s)
              k[0][c][r] = join;
          }
      free (x);
      if (ok)
        {
          dp_async_dsss_pool_state_t *p
              = air_pool (code, pt, sym, fs_in, 1, 1);
          block = p ? p->group : 0;
          last  = (double)block / fs_in;
          dp_async_dsss_pool_destroy (p);
        }
      for (int q = s ? 2 : 0; ok && q < (s ? 3 : 2); q++)
        for (int c = 0; c < n_cfg; c++)
          {
            keep_print (pt, fs_in, cfg[c], KEEP_WHAT[q], k[q][c], rounds,
                        last);
            if (!bench)
              continue;
            static const char *const tag[] = { "arrive", "held", "search" };
            double                   busy[MOST], late[MOST];
            char                     name[JM_BENCH_NAME_LEN];
            /* One pass ends its arrival a group sooner than another: each
               round is scaled to the first one's length. */
            const size_t len = k[q][c][0].pushes * block;
            for (int r = 0; r < rounds; r++)
              {
                busy[r] = k[q][c][r].busy * (double)k[q][c][0].pushes
                          / (double)k[q][c][r].pushes;
                late[r] = k[q][c][r].latest;
              }
            (void)snprintf (name, sizeof name, "keepup[%s,415.1,%.1fGHz]",
                            tag[q], pt->carrier_hz / 1e9);
            jm_bench_add_unit (bench, name, busy, rounds, (int)len,
                               JM_BENCH_SAMPLE);
            (void)snprintf (name, sizeof name, "latest[%s,415.1,%.1fGHz]",
                            tag[q], pt->carrier_hz / 1e9);
            jm_bench_add_unit (bench, name, late, rounds, 1, JM_BENCH_CALL);
          }
      (void)fflush (stdout);
    }
  return ok;
}

static void
keep_head (int rounds)
{
  char cpu[160];
  dp_host_cpu_model (cpu, sizeof cpu);
  printf ("\nAsyncDsssPool, ten receivers, against real time: CCSDS 415.1-B-1, "
          "4 dB Es/N0, one group a push\n%s, %d logical cores; %d passes\n"
          "  %-10s  %-3s  %-3s  %-3s  %-3s  %7s %7s  %7s  %7s  %7s  %7s\n",
          cpu, dp_host_cores (), rounds, "scene", "GHz", "MSa", "thr", "tlm",
          "average", "worst", "slowest", "latest", "behind", "buffer");
}

static void
keep_foot (void)
{
  printf (
      "\naverage: time in push() over the time the samples last, all passes; "
      "worst: the pass with the\nhighest. slowest: the longest push over its "
      "group's time. The rest in ms, the longest of all\npasses. latest: from "
      "a group's last sample to its push's return. behind: how much of that "
      "is\npast the next group's arrival. buffer: what a ring in front holds "
      "at most, the group and latest.\nWith telemetry every probe is on and "
      "its records are read after each push, both in the time.\n");
}

/* The 415.1-B-1 rows at 2.2 GHz and 2.8 GHz. The one-receiver row has no
   emitter, so it searches noise alone; the ten-receiver rows hold nine
   emitters and leave the tenth idle, so the search runs every period. */
static const air_row_t AIR_SPEC_22_ROWS[] = {
  { "push[415.1,2.2GHz,K=0,n=1,threads=1]", 0, 1, 1 },
  { "push[415.1,2.2GHz,K=9,threads=1]", 9, 10, 1 },
  { "push[415.1,2.2GHz,K=9,threads=4]", 9, 10, 4 },
  { "push[415.1,2.2GHz,K=9,threads=8]", 9, 10, 8 },
  { "push[415.1,2.2GHz,K=10,no-search,threads=1]", 10, 10, 1 },
};
static const air_row_t AIR_SPEC_28_ROWS[] = {
  { "push[415.1,2.8GHz,K=0,n=1,threads=1]", 0, 1, 1 },
  { "push[415.1,2.8GHz,K=9,threads=1]", 9, 10, 1 },
  { "push[415.1,2.8GHz,K=9,threads=4]", 9, 10, 4 },
  { "push[415.1,2.8GHz,K=9,threads=8]", 9, 10, 8 },
  { "push[415.1,2.8GHz,K=10,no-search,threads=1]", 10, 10, 1 },
};

int
main (void)
{
  jm_bench_t _bench = { 0 };

  /* The CCSDS default Gold code, as wfm.Gold() makes it. */
  uint8_t          code[CODE_LEN];
  dp_gold_state_t *gold = dp_gold_create (934, 350, 567, 73, 10);
  if (!gold || dp_gold_generate (gold, CODE_LEN, code, CODE_LEN) != CODE_LEN)
    {
      (void)fprintf (stderr, "bench_async_dsss_pool: gold failed\n");
      return 1;
    }
  dp_gold_destroy (gold);

  const double     sym      = 3000.0;
  const double     spec_cn0 = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB);
  const double     fcs[2]   = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const air_row_t *spec_rows[2] = { AIR_SPEC_22_ROWS, AIR_SPEC_28_ROWS };
  const char      *sweep        = getenv ("DP_POOL_KEEPUP");
  if (sweep && *sweep)
    keep_head (KEEP_ROUNDS);
  for (int i = 0; i < 2; i++)
    {
      /* The residual's rate bound (dp_s415_r_env(), 11 Hz/s), a 275-symbol
         code-only window in every 1,000-symbol frame, +/-1,500 Hz. The nine
         emitters sit 311 Hz apart from -1,335 Hz to +1,154 Hz. */
      const air_pt_t sp = { .chip          = dp_ccsds_415_chip_rate (fcs[i]),
                            .cn0           = spec_cn0,
                            .carrier_hz    = fcs[i],
                            .span_hz       = DP_CCSDS_415_SPAN_HZ,
                            .code_only_s   = (double)DP_CCSDS_415_CODE_ONLY_SYM
                                             / DP_CCSDS_415_SYM,
                            .rate_hz_s     = dp_s415_r_env (),
                            .f_lo          = -1450.0,
                            .f_hi          = 1350.0,
                            .ramp_hz_s     = 0.0,
                            .tol_hz        = 150.0,
                            .code_only_sym = DP_CCSDS_415_CODE_ONLY_SYM,
                            .frame_sym     = AIR_FRAME_SYM };
      if (sweep && *sweep)
        {
          static const keep_cfg_t all[]
              = { { 1, 0 }, { 4, 0 }, { 8, 0 }, { 1, 1 } };
          for (double fs = 11e6; fs < 12.5e6; fs += 1e6)
            if (!bench_keepup (NULL, code, &sp, sym, fs, all, 4, KEEP_HOLD_S,
                               KEEP_ROUNDS))
              return 1;
          continue;
        }
      printf ("\n=== async_dsss_pool at 415.1-B-1, %.1f GHz: %.4f Mcps, "
              "11 MSa/s in, 4 dB Es/N0, 9 emitters, 10 receivers ===\n",
              fcs[i] / 1e9, sp.chip / 1e6);
      if (!bench_on_air (&_bench, code, &sp, sym, spec_rows[i], 5))
        return 1;
      if (i == 0
          && !bench_join (&_bench, code, &sp, sym, 11e6,
                          "join[415.1,2.2GHz,11MSa/s,threads=1]"))
        return 1;
      if (i == 0
          && !bench_join (&_bench, code, &sp, sym, 10e6,
                          "join[415.1,2.2GHz,10MSa/s,threads=1]"))
        return 1;
      static const keep_cfg_t one = { 1, 0 };
      keep_head (KEEP_ROUNDS);
      if (!bench_keepup (&_bench, code, &sp, sym, 11e6, &one, 1,
                         KEEP_HOLD_PUB_S, KEEP_ROUNDS))
        return 1;
    }
  if (sweep && *sweep)
    {
      keep_foot ();
      return 0;
    }
  jm_bench_write_json (&_bench, "async_dsss_pool");
  return 0;
}

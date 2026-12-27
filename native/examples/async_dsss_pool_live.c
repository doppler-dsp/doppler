/**
 * async_dsss_pool_live.c -- a pool of ten receivers keeping up with a live
 * stream: one thread writes samples at the real rate, another feeds the pool.
 *
 * The C twin of `src/doppler/examples/async_dsss_pool_live.py`, which says
 * more about the scene. A receiver front end does not wait: it hands over
 * samples at their rate, and what a busy program does not take is lost unless
 * a buffer holds it. So:
 *
 *   - the WRITER is the front end. dp_sample_clock_pace() says when each block
 *     is due, counted from the start, so a late wake-up is made up by the next
 *     block and the rate stays right where sleeps are coarse. dp_f32_write()
 *     never blocks: what does not fit is lost, and counted in `dropped`.
 *   - the READER takes one group of code periods at a time with dp_f32_peek(),
 *     which lends the ring's own memory, and pushes it. When there is none it
 *     sleeps for a moment. dp_f32_wait() would do too, but it spins, and the
 *     pool's workers want the core.
 *
 * A block may take longer than it lasts, as when ten signals arrive together,
 * as long as the average is faster than real time and the buffer covers the
 * rest. The run prints both, and every such block with what the pool was
 * doing.
 *
 * The signal is ten emitters at the CCSDS 415.1-B-1 point, on one frame clock,
 * rendered first and then played in a loop of whole frames. At the loop's end
 * every emitter has been off the air for longer than the pool takes to let go,
 * so the seam falls in noise.
 *
 * Build:
 *   make build
 *   ./build/native/examples/async_dsss_pool_live
 *   ./build/native/examples/async_dsss_pool_live seconds=300 threads=1
 *
 * The other arguments: buffer_ms=500, carrier_ghz=2.2, msps=11, telemetry=1
 * (every probe on; one thread), and most=0.8, the share of real time above
 * which a computer is too slow to run it live. That prints "NOT RUN" and is
 * no failure, unless must=1. `make bench-pool-live` sets it.
 */
#include "dp_air_test.h" /* from native/tests: the scene */
#include "dp_rng_test.h" /* the payloads */
#include "dp_test.h"     /* from native/tests: copy them with their includes */
#include <doppler/doppler.h>
#include <doppler/dp_thread.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 10 /* emitters, and receivers */
/* The loop: nine frames, 3 s, the emitters on the air for seven. */
#define FRAME_S (DP_CCSDS_415_FRAME_SYM / DP_CCSDS_415_SYM)
#define LOOP_S 3
#define ON_S (7 * FRAME_S)
#define WRITES 1000    /* the writer's blocks a second */
#define IDLE_US 500u   /* the reader's sleep when no group is ready */
#define MAX_SLOW 1000u /* printed; all are counted */
#define RECORDS ((size_t)1 << 18) /* the telemetry ring */

/** @brief The program's arguments, name=value; every one a number. */
enum
{
  SECONDS,
  BUFFER_MS,
  THREADS,
  CARRIER_GHZ,
  MSPS,
  TELEMETRY,
  MOST,
  MUST,
  N_ARGS
};
static const char *const NAMES[N_ARGS]
    = { "seconds", "buffer_ms", "threads", "carrier_ghz",
        "msps",    "telemetry", "most",    "must" };
static double ARG[N_ARGS]
    = { LOOP_S, 500.0, 0.0, DP_CCSDS_415_FC_LO / 1e9, DP_CCSDS_415_FS / 1e6,
        0.0,    0.8,   0.0 };

static int
read_args (int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
    {
      const char  *eq = strchr (argv[i], '=');
      const size_t n  = eq ? (size_t)(eq - argv[i]) : 0;
      int          k  = 0;
      while (k < N_ARGS
             && (strlen (NAMES[k]) != n || strncmp (NAMES[k], argv[i], n)))
        k++;
      if (k == N_ARGS)
        return 0;
      ARG[k] = atof (eq + 1);
    }
  return ARG[SECONDS] >= LOOP_S && ARG[BUFFER_MS] > 0.0 && ARG[THREADS] >= 0.0
         && ARG[MSPS] >= 1.0;
}

/** @brief Emitter @p k's Doppler @p t seconds into the loop, Hz. */
static double
emitter_hz (int k, double t)
{
  const double rate = DP_CCSDS_415_R_ENV_HZ_S;
  return -1350.0 + 300.0 * k + (k % 2 ? -rate : rate) * t;
}

/** @brief The loop's samples: ten emitters at the link's floor, each with its
 *  own code phase, Doppler and data, and the noise. NULL if one fails. */
static float _Complex *
render (const uint8_t *code, double carrier_hz, double fs)
{
  static uint8_t   bits[N][8000]; /* a payload outlasts its time on the air */
  dp_air_emitter_t e[N] = { 0 };
  uint32_t         seed = 8807u;
  for (int k = 0; k < N; k++)
    {
      for (size_t i = 0; i < sizeof bits[k]; i++)
        bits[k][i] = dp_bit (&seed) > 0;
      e[k].code          = code;
      e[k].code_len      = DP_CCSDS_415_SF;
      e[k].chip_rate     = dp_ccsds_415_chip_rate (carrier_hz);
      e[k].sym_rate      = DP_CCSDS_415_SYM;
      e[k].carrier_hz    = carrier_hz;
      e[k].f0_hz         = emitter_hz (k, 0.0);
      e[k].rate_hz_s     = emitter_hz (k, 1.0) - emitter_hz (k, 0.0);
      e[k].cn0_dbhz      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB);
      e[k].code_only_sym = DP_CCSDS_415_CODE_ONLY_SYM;
      e[k].frame_sym     = DP_CCSDS_415_FRAME_SYM;
      e[k].lag_s         = 98.5 * k / e[k].chip_rate; /* its code phase */
      e[k].off_s         = ON_S;
      e[k].bits          = bits[k];
      e[k].n_bits        = sizeof bits[k];
      e[k].seed          = 100u + (uint32_t)k;
    }
  dp_air_t        air;
  const size_t    block = (size_t)(fs / WRITES);
  float _Complex *x     = malloc (LOOP_S * WRITES * block * sizeof *x);
  int             ok = dp_air_init (&air, e, N, fs, e[0].cn0_dbhz, 5u, block);
  for (size_t i = 0; ok && x && i < LOOP_S * WRITES; i++)
    ok = dp_air_next (&air, x + i * block, block);
  dp_air_free (&air);
  if (!ok)
    {
      free (x);
      return NULL;
    }
  return x;
}

/** @brief What the reader saw of one pass over the stream. */
struct watch
{
  dp_async_dsss_pool_state_t *pool;
  dp_tlm_t                   *tlm; /* NULL: telemetry off */
  dp_tlm_rec_t               *rec;
  double                      fs;
  size_t                      pushes, slow, turns_held;
  uint64_t                    records;
  double                      busy_s, worst_s;
  struct look
  {
    size_t   tracking, refining;
    uint64_t searched, let_go;
  } before;
};

static struct look
look (dp_async_dsss_pool_state_t *pool)
{
  struct look l = { 0 };
  for (size_t i = 0; i < N; i++)
    {
      const int s = dp_async_dsss_pool_status (pool, i).state;
      l.tracking += s == DP_ASYNC_DSSS_RX_TRACKING;
      l.refining += s == DP_ASYNC_DSSS_RX_REFINING;
    }
  l.searched = pool->search_periods;
  l.let_go   = pool->released_lost;
  return l;
}

/** @brief Each emitter has a receiver at its Doppler, with every lock up. */
static int
all_held (dp_async_dsss_pool_state_t *pool, double t)
{
  size_t n = 0;
  for (int k = 0; k < N; k++)
    for (size_t i = 0; i < N; i++)
      {
        const dp_async_dsss_receiver_status_t st
            = dp_async_dsss_pool_status (pool, i);
        n += st.locked && fabs (st.doppler_hz - emitter_hz (k, t)) < 50.0;
      }
  return n == N;
}

/** @brief Push one group, and read its telemetry if it is on; time it, and
 *  say so if it took longer than it lasts. */
static void
push_group (struct watch *w, const float _Complex *x)
{
  const size_t   group = w->pool->group;
  const double   lasts = (double)group / w->fs;
  const uint64_t t0    = dp_mono_ns ();
  dp_tlm_set_now (w->tlm, w->pushes * group);
  (void)dp_async_dsss_pool_push (w->pool, x, group);
  if (w->tlm)
    w->records += dp_tlm_read (w->tlm, 0, w->rec, RECORDS);
  const double      took = 1e-9 * (double)(dp_mono_ns () - t0);
  const struct look now = look (w->pool), was = w->before;
  if (took > lasts && w->slow++ < MAX_SLOW)
    printf ("  block %zu: %.2f ms of %.2f; tracking %zu -> %zu, refining "
            "%zu -> %zu, searched %llu periods, let go %llu\n",
            w->pushes, took * 1e3, lasts * 1e3, was.tracking, now.tracking,
            was.refining, now.refining,
            (unsigned long long)(now.searched - was.searched),
            (unsigned long long)(now.let_go - was.let_go));
  w->before = now;
  w->busy_s += took;
  w->worst_s = took > w->worst_s ? took : w->worst_s;
  w->pushes++;
  /* The emitters' last whole group of this turn. */
  const double at = fmod ((double)(w->pushes * group) / w->fs, LOOP_S);
  if (at > ON_S - lasts && at <= ON_S)
    w->turns_held += (size_t)all_held (w->pool, at);
}

/** @brief The front end: a block of samples each time one is due. */
struct writer
{
  dp_f32_t             *ring;
  const float _Complex *signal;
  double                fs;
  size_t                blocks, fullest;
};

DP_THREAD_FN (front_end, arg)
{
  struct writer    *w = arg;
  dp_sample_clock_t clock;
  const size_t      n = (size_t)(w->fs / WRITES);
  dp_sample_clock_init (&clock, w->fs, 0);
  for (size_t i = 0; i < w->blocks; i++)
    {
      /* Sleeps until the block's last sample is due. */
      (void)dp_sample_clock_pace (&clock, n);
      const float _Complex *x = w->signal + i % (LOOP_S * WRITES) * n;
      (void)dp_f32_write (w->ring, (const float *)x, n);
      const size_t held = dp_f32_available (w->ring);
      w->fullest        = held > w->fullest ? held : w->fullest;
    }
  dp_f32_close (w->ring); /* the reader's only way to tell slow from done */
  DP_THREAD_RETURN;
}

int
main (int argc, char **argv)
{
  DP_REQUIRE_FMT (read_args (argc, argv),
                  "name=value arguments; the file's head lists them");
  const double carrier_hz = ARG[CARRIER_GHZ] * 1e9;
  const double fs         = ARG[MSPS] * 1e6;
  const size_t loop       = LOOP_S * WRITES * (size_t)(fs / WRITES);

  uint8_t          code[DP_CCSDS_415_SF];
  dp_gold_state_t *gold = dp_gold_create (934, 350, 567, 73, 10);
  DP_REQUIRE_FMT (gold != NULL, "the Gold generator opens");
  dp_gold_generate (gold, sizeof code, code, sizeof code);
  dp_gold_destroy (gold);
  float _Complex *signal = render (code, carrier_hz, fs);
  DP_REQUIRE_FMT (signal != NULL, "the signal renders");

  const char                 *why  = NULL;
  dp_async_dsss_pool_state_t *pool = dp_async_dsss_pool_create_ccsds415 (
      code, sizeof code, N, carrier_hz, DP_CCSDS_415_FADE_HOLD_S,
      (int)ARG[THREADS], true, fs, &why);
  DP_REQUIRE_FMT (pool != NULL, "the pool opens: %s", why ? why : "?");
  const size_t  group = pool->group;
  const double  lasts = (double)group / fs;
  dp_tlm_t     *tlm   = NULL;
  dp_tlm_rec_t *rec   = NULL;
  if (ARG[TELEMETRY] != 0.0)
    {
      tlm = dp_tlm_create (RECORDS);
      rec = malloc (RECORDS * sizeof *rec);
      DP_REQUIRE_FMT (tlm && rec, "the telemetry opens");
      DP_REQUIRE_FMT (dp_async_dsss_pool_set_telemetry (pool, tlm, NULL, 1)
                          == DP_OK,
                      "telemetry is for a pool on one thread: threads=1");
    }

  /* First as fast as it goes: is this computer fast enough at all? */
  struct watch w = {
    .pool = pool, .tlm = tlm, .rec = rec, .fs = fs, .before = look (pool)
  };
  for (size_t at = 0; at + group <= loop; at += group)
    push_group (&w, signal + at);
  DP_REQUIRE_FMT (w.turns_held == 1, "not every emitter was held");
  const double share = w.busy_s / ((double)w.pushes * lasts);
  printf ("unpaced: %d receivers take %.3f of real time on average\n", N,
          share);
  if (share <= ARG[MOST])
    {
      dp_async_dsss_pool_reset (pool);
      w = (struct watch){
        .pool = pool, .tlm = tlm, .rec = rec, .fs = fs, .before = look (pool)
      };
      struct writer fe
          = { .ring   = dp_f32_create ((size_t)(ARG[BUFFER_MS] * 1e-3 * fs)),
              .signal = signal,
              .fs     = fs,
              .blocks = (size_t)(ARG[SECONDS] * WRITES) };
      DP_REQUIRE_FMT (fe.ring != NULL, "the buffer opens");
      printf ("live:\n");
      dp_thread_t tid;
      DP_REQUIRE_FMT (dp_thread_create (&tid, front_end, &fe) == 0,
                      "the writer starts");
      /* The receiver: a group at a time, as soon as it is there. */
      for (;;)
        {
          /* Before the peek: closed first and empty after means done. */
          const int    done = dp_f32_closed (fe.ring);
          const float *x    = dp_f32_peek (fe.ring, group);
          if (x)
            {
              push_group (&w, (const float _Complex *)x);
              dp_f32_consume (fe.ring, group);
            }
          else if (done)
            break;
          else
            dp_thread_sleep_us (IDLE_US);
        }
      dp_thread_join (tid);

      const double lasted = (double)fe.blocks / WRITES;
      const size_t lost   = fe.ring->dropped;
      printf ("  %.1f s at %.1f GHz, %.0f MSa/s, %zu lost\n", lasted,
              ARG[CARRIER_GHZ], ARG[MSPS], lost);
      printf ("  the pool took %.3f of real time on average; its slowest "
              "block %.2f ms of %.2f\n",
              w.busy_s / lasted, w.worst_s * 1e3, lasts * 1e3);
      printf ("  the buffer held %.1f ms at the most, of %.0f\n",
              (double)fe.fullest / fs * 1e3,
              (double)fe.ring->capacity / fs * 1e3);
      printf ("  %zu blocks took longer than they last\n", w.slow);
      const size_t turns
          = (w.pushes * group + loop - (size_t)(ON_S * fs)) / loop;
      DP_REQUIRE_FMT (lost == 0, "the buffer was too small: samples were "
                                 "lost");
      if (tlm)
        printf ("  telemetry: %llu records, %llu dropped\n",
                (unsigned long long)w.records,
                (unsigned long long)dp_tlm_dropped (tlm));
      DP_REQUIRE_FMT (dp_tlm_dropped (tlm) == 0, "telemetry was dropped");
      DP_REQUIRE_FMT (w.turns_held == turns,
                      "every emitter held in %zu of %zu turns", w.turns_held,
                      turns);
      printf ("  all %d emitters held in each of %zu turns of the loop\n", N,
              turns);
      dp_f32_destroy (fe.ring);
    }
  else
    {
      printf ("NOT RUN: the live part; this computer needs %.2f of real time "
              "and at most %.2f is allowed\n",
              share, ARG[MOST]);
      DP_REQUIRE_FMT (ARG[MUST] == 0.0, "the live part had to run");
    }

  dp_async_dsss_pool_destroy (pool);
  dp_tlm_destroy (tlm);
  free (rec);
  free (signal);
  printf ("OK\n");
  return 0;
}

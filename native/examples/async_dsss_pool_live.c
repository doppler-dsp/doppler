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
 *   ./build/native/examples/async_dsss_pool_live 300       # seconds
 *   ./build/native/examples/async_dsss_pool_live 300 50 4  # ms, threads
 */
#include "dp_air_test.h" /* from native/tests: the scene */
#include "dp_rng_test.h" /* the payloads */
#include "dp_test.h"     /* from native/tests: copy them with their includes */
#include <doppler/doppler.h>
#include <doppler/dp_thread.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define N 10 /* emitters, and receivers */
#define FS DP_CCSDS_415_FS
#define CARRIER_HZ DP_CCSDS_415_FC_LO
/* The loop: nine frames, 3 s, the emitters on the air for seven. */
#define FRAME_S (DP_CCSDS_415_FRAME_SYM / DP_CCSDS_415_SYM)
#define LOOP ((size_t)33000000)
#define ON_S (7 * FRAME_S)
#define WRITE ((size_t)11000) /* the writer's block, 1 ms: divides LOOP */
#define IDLE_US 500u          /* the reader's sleep when no group is ready */
#define MAX_SLOW 32u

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
render (const uint8_t *code)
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
      e[k].chip_rate     = dp_ccsds_415_chip_rate (CARRIER_HZ);
      e[k].sym_rate      = DP_CCSDS_415_SYM;
      e[k].carrier_hz    = CARRIER_HZ;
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
  float _Complex *x  = malloc (LOOP * sizeof *x);
  int             ok = dp_air_init (&air, e, N, FS, e[0].cn0_dbhz, 5u, WRITE);
  for (size_t at = 0; ok && x && at < LOOP; at += WRITE)
    ok = dp_air_next (&air, x + at, WRITE);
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
  size_t                      pushes, slow, turns_held;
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

/** @brief Push one group, time it, and say so if it took longer than it
 *  lasts. */
static void
push_group (struct watch *w, const float _Complex *x)
{
  const size_t   group = w->pool->group;
  const double   lasts = (double)group / FS;
  const uint64_t t0    = dp_mono_ns ();
  (void)dp_async_dsss_pool_push (w->pool, x, group);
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
  const double at = (double)(w->pushes * group % LOOP) / FS;
  if (at > ON_S - lasts && at <= ON_S)
    w->turns_held += (size_t)all_held (w->pool, at);
}

/** @brief The front end: a block of samples each time one is due. */
struct writer
{
  dp_f32_t             *ring;
  const float _Complex *signal;
  size_t                blocks, fullest;
};

DP_THREAD_FN (front_end, arg)
{
  struct writer    *w = arg;
  dp_sample_clock_t clock;
  dp_sample_clock_init (&clock, FS, 0);
  for (size_t i = 0; i < w->blocks; i++)
    {
      /* Sleeps until the block's last sample is due. */
      (void)dp_sample_clock_pace (&clock, WRITE);
      const float _Complex *x = w->signal + i * WRITE % LOOP;
      (void)dp_f32_write (w->ring, (const float *)x, WRITE);
      const size_t held = dp_f32_available (w->ring);
      w->fullest        = held > w->fullest ? held : w->fullest;
    }
  dp_f32_close (w->ring); /* the reader's only way to tell slow from done */
  DP_THREAD_RETURN;
}

int
main (int argc, char **argv)
{
  const double secs    = argc > 1 ? atof (argv[1]) : 3.0;
  const double buf_ms  = argc > 2 ? atof (argv[2]) : 500.0;
  const int    threads = argc > 3 ? atoi (argv[3]) : 0; /* the pool's own */
  DP_REQUIRE_FMT (secs >= 3.0 && buf_ms > 0.0 && threads >= 0,
                  "usage: async_dsss_pool_live [seconds >= 3] [buffer ms] "
                  "[threads]");

  uint8_t          code[DP_CCSDS_415_SF];
  dp_gold_state_t *gold = dp_gold_create (934, 350, 567, 73, 10);
  DP_REQUIRE_FMT (gold != NULL, "the Gold generator opens");
  dp_gold_generate (gold, sizeof code, code, sizeof code);
  dp_gold_destroy (gold);
  float _Complex *signal = render (code);
  DP_REQUIRE_FMT (signal != NULL, "the signal renders");

  const char                 *why  = NULL;
  dp_async_dsss_pool_state_t *pool = dp_async_dsss_pool_create_ccsds415 (
      code, sizeof code, N, CARRIER_HZ, DP_CCSDS_415_FADE_HOLD_S, threads,
      true, FS, &why);
  DP_REQUIRE_FMT (pool != NULL, "the pool opens: %s", why ? why : "?");
  const size_t group = pool->group;

  /* First as fast as it goes: is this computer fast enough at all? */
  struct watch w = { .pool = pool, .before = look (pool) };
  for (size_t at = 0; at + group <= LOOP; at += group)
    push_group (&w, signal + at);
  DP_REQUIRE_FMT (w.turns_held == 1, "not every emitter was held");
  const double share = w.busy_s * FS / (double)(w.pushes * group);
  printf ("unpaced: %d receivers take %.3f of real time on average\n", N,
          share);
  if (share <= 0.8)
    {
      dp_async_dsss_pool_reset (pool);
      w = (struct watch){ .pool = pool, .before = look (pool) };
      struct writer fe
          = { .ring   = dp_f32_create ((size_t)(buf_ms * 1e-3 * FS)),
              .signal = signal,
              .blocks = (size_t)(secs * FS) / WRITE };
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

      const double lasted = (double)(fe.blocks * WRITE) / FS;
      const size_t lost   = fe.ring->dropped;
      printf ("  %.1f s at %.0f MSa/s, %zu lost\n", lasted, FS / 1e6, lost);
      printf ("  the pool took %.3f of real time on average; its slowest "
              "block %.2f ms of %.2f\n",
              w.busy_s / lasted, w.worst_s * 1e3, (double)group / FS * 1e3);
      printf ("  the buffer held %.1f ms at the most, of %.0f\n",
              (double)fe.fullest / FS * 1e3,
              (double)fe.ring->capacity / FS * 1e3);
      printf ("  %zu blocks took longer than they last\n", w.slow);
      const size_t turns
          = (w.pushes * group + LOOP - (size_t)(ON_S * FS)) / LOOP;
      DP_REQUIRE_FMT (lost == 0, "the buffer was too small: samples were "
                                 "lost");
      DP_REQUIRE_FMT (w.turns_held == turns,
                      "every emitter held in %zu of %zu turns", w.turns_held,
                      turns);
      printf ("  all %d emitters held in each of %zu turns of the loop\n", N,
              turns);
      dp_f32_destroy (fe.ring);
    }
  else
    printf ("this computer is too slow to run it live; stopping here\n");

  dp_async_dsss_pool_destroy (pool);
  free (signal);
  printf ("OK\n");
  return 0;
}

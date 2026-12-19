/**
 * pool_demo.c — one computation on several threads, three ways.
 *
 * The work is the power spectrum of every frame in a block: many
 * independent pieces, each writing only its own row. It runs
 *
 *   1. once, on threads made for the call (dp_parallel_for);
 *   2. many times, on a pool whose helpers are parked between blocks
 *      (dp_pool_run);
 *   3. behind a gate that keeps a block too small to pay on the caller.
 *
 * What a caller of either primitive manages, and what is shown here:
 *
 *   - the body is called once for each index, by whichever thread gets to
 *     it: write only what belongs to that index, and sum afterwards;
 *   - an object with scratch (an FFT plan here) is never shared by two
 *     threads: the block is cut into chunks, and each chunk has its own;
 *   - so the answer is the serial loop's, byte for byte, at any thread
 *     count. The program checks that and fails if it is not.
 *
 * Build and run:
 *   cmake --build build
 *   ./build/native/examples/pool_demo
 */

#include <doppler/dp_parallel.h>
#include <doppler/fft/fft_core.h>

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
  N          = 1024, /* samples a frame              */
  FRAMES     = 256,  /* frames in a large block      */
  SMALL      = 2,    /* frames in a small one        */
  MAX_CHUNKS = 8     /* workers, and states, at most */
};

/* --8<-- [start:body] */
/* One state per chunk, never one per index or one for all: two threads
   must not share a plan, and a plan per frame would cost more than the
   frame does. */
typedef struct
{
  const float _Complex *x;      /* frames * N samples, read only */
  float                *power;  /* frames * N bins, a row each   */
  size_t                frames; /* in this block                 */
  size_t                chunks; /* the block is cut into         */
  dp_fft_state_t       *plan[MAX_CHUNKS];
  float _Complex       *spec[MAX_CHUNKS]; /* N bins of scratch each */
} block_t;

/* Chunk c owns frames [c, c + 1) * frames / chunks, and nothing else. */
static void
chunk_body (size_t c, void *ctx)
{
  const block_t *b  = ctx;
  const size_t   hi = (c + 1) * b->frames / b->chunks;
  for (size_t f = c * b->frames / b->chunks; f < hi; f++)
    {
      dp_fft_execute_cf32 (b->plan[c], b->x + f * N, N, b->spec[c], N);
      for (size_t k = 0; k < N; k++)
        {
          const float re = crealf (b->spec[c][k]), im = cimagf (b->spec[c][k]);
          b->power[f * N + k] = re * re + im * im;
        }
    }
}
/* --8<-- [end:body] */

/* --8<-- [start:gate] */
/* The least frames worth a worker. A fan-out pays from some microseconds of
   work a share; docs/guide/threads.md has the measured table, and a frame
   here takes a few. Measured for YOUR work, it is one named constant. */
#define MIN_FRAMES_A_WORKER 16

/* How many chunks to cut a block into: no more than the pool has threads,
   and no more than the work can keep busy. One means: do not hand it out. */
static size_t
chunks_for (size_t frames, int threads)
{
  const size_t by_work = frames / MIN_FRAMES_A_WORKER;
  const size_t most    = by_work < (size_t)threads ? by_work : (size_t)threads;
  return most > 1 ? most : 1;
}
/* --8<-- [end:gate] */

static int
same (const float *a, const float *b, size_t frames, const char *what)
{
  const int ok = memcmp (a, b, frames * N * sizeof *a) == 0;
  printf ("  %-46s %s\n", what, ok ? "same bytes as serial" : "DIFFERS");
  return ok;
}

int
main (void)
{
  float _Complex *x      = malloc (FRAMES * N * sizeof *x);
  float          *serial = malloc (FRAMES * N * sizeof *serial);
  float          *power  = malloc (FRAMES * N * sizeof *power);
  int             ok     = x && serial && power;
  block_t         b      = { .x = x, .power = serial, .chunks = 1 };
  for (size_t c = 0; c < MAX_CHUNKS; c++)
    {
      b.plan[c] = dp_fft_create (N, -1, 1);
      b.spec[c] = malloc (N * sizeof *b.spec[c]);
      ok        = ok && b.plan[c] && b.spec[c];
    }
  if (!ok)
    {
      fprintf (stderr, "pool_demo: out of memory\n");
      return 1;
    }
  for (size_t i = 0; i < FRAMES * N; i++) /* a tone, its bin by frame */
    {
      const double ph = 2.0 * 3.14159265358979323846
                        * (double)((i / N) * (i % N) % N) / (double)N;
      x[i]            = (float)cos (ph) + I * (float)sin (ph);
    }

  /* The reference: one chunk, on this thread. */
  b.frames = FRAMES;
  chunk_body (0, &b);
  b.power = power;

  /* --8<-- [start:for] */
  /* 1. Once: threads made for this call, joined before it returns. */
  const int threads = dp_threads_resolve (0, MAX_CHUNKS); /* 0: every core */
  b.chunks          = (size_t)threads;
  dp_parallel_for (b.chunks, chunk_body, &b, threads);
  /* --8<-- [end:for] */
  printf ("%d thread(s)\n", threads);
  ok = same (serial, power, FRAMES, "dp_parallel_for, one block") && ok;

  /* --8<-- [start:pool] */
  /* 2. Again and again: the helpers are made once and sleep in between. */
  dp_pool_t *pool = dp_pool_create (threads);
  for (int block = 0; block < 100; block++)
    {
      memset (power, 0, FRAMES * N * sizeof *power);
      dp_pool_run (pool, b.chunks, chunk_body, &b);
    }
  /* --8<-- [end:pool] */
  ok = same (serial, power, FRAMES, "dp_pool_run, the last of 100 blocks")
       && ok;

  /* --8<-- [start:gated] */
  /* 3. Gated: a small block is one chunk, and one chunk wakes nobody. */
  for (int short_n = 0; short_n < 2; short_n++)
    {
      b.frames = short_n ? SMALL : FRAMES;
      b.chunks = chunks_for (b.frames, dp_pool_threads (pool));
      dp_pool_run (pool, b.chunks, chunk_body, &b);
    }
  /* --8<-- [end:gated] */
  ok = b.chunks == 1 && ok;
  ok = same (serial, power, SMALL, "gated, 2 frames on the caller") && ok;

  dp_pool_destroy (pool);
  for (size_t c = 0; c < MAX_CHUNKS; c++)
    {
      dp_fft_destroy (b.plan[c]);
      free (b.spec[c]);
    }
  free (x);
  free (serial);
  free (power);
  return ok ? 0 : 1;
}

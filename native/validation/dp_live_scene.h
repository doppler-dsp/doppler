/**
 * @file dp_live_scene.h
 * @brief What the two measurements of the live values share, dp_live_cost.c
 *        and console_cost.c: up to ten CCSDS 415.1-B-1 links at 2.2 GHz and
 *        10 dB Es/N0, and the look at the clock that is in every time.
 */
#ifndef DP_LIVE_SCENE_H
#define DP_LIVE_SCENE_H
#include "doppler/dp_live/dp_live_async_dsss.h"
#include "dp_live_test.h"
#include "jm_bench.h"

#include <stdlib.h>
#include <string.h>

#define FC DP_CCSDS_415_FC_LO
#define FS DP_CCSDS_415_FS
#define OCTETS 256u
#define MOST 10

static uint8_t code[DP_CCSDS_415_SF];
static size_t  octets = OCTETS; /* of data in a frame        */

typedef struct
{
  int             k;
  dp_live_sent_t  sent[MOST];
  dp_air_t        air;
  float _Complex *x;
} scene_t;

/* Emitter e's Doppler: 290 Hz apart inside the span. */
static inline double
doppler (int e)
{
  return -1300.0 + 290.0 * e;
}

static inline int
scene_make (scene_t *s, int k, double end_s, size_t push)
{
  dp_air_emitter_t           em[MOST];
  dp_ccsds_415_frame_t       f;
  dp_wfm_frame_desc_layout_t l;
  memset (s, 0, sizeof *s);
  s->k = k;
  DP_REQUIRE (!dp_ccsds_415_frame_desc (&f, NULL, octets, NULL));
  DP_REQUIRE (!dp_wfm_frame_desc_layout (&f.desc, &l));
  const size_t n
      = 1u + (size_t)(end_s * DP_CCSDS_415_SYM_TEST / (double)l.frame_bits);
  for (int e = 0; e < k; e++)
    {
      if (dp_live_sent_make (&s->sent[e], n, octets, 77u + (uint32_t)e))
        return 1;
      /* And 31 us apart in time. */
      em[e] = dp_live_emitter (&s->sent[e], code, FC, doppler (e),
                               0.0101 + 31e-6 * e, 5u + (uint32_t)e);
    }
  s->x = (float _Complex *)malloc (push * sizeof *s->x);
  DP_REQUIRE (s->x);
  DP_REQUIRE (dp_air_init (&s->air, em, k, FS, em[0].cn0_dbhz, 99u, push));
  return 0;
}

static inline void
scene_free (scene_t *s)
{
  for (int e = 0; e < s->k; e++)
    dp_live_sent_free (&s->sent[e]);
  dp_air_free (&s->air);
  free (s->x);
}

static inline int
ascending (const void *a, const void *b)
{
  const double d = *(const double *)a - *(const double *)b;
  return (d > 0) - (d < 0);
}

static inline int
all_locked (const dp_async_dsss_pool_state_t *p)
{
  for (size_t i = 0; i < p->n_receivers; i++)
    if (!dp_async_dsss_pool_status (p, i).locked)
      return 0;
  return 1;
}

/* What one look at the clock takes: each timed span has one in it. */
static inline double
clock_read (void)
{
  enum
  {
    N = 100000
  };
  const uint64_t t0 = jm_bench_now_ns ();
  for (int i = 1; i < N; i++)
    (void)jm_bench_now_ns ();
  return jm_bench_elapsed_sec (t0, jm_bench_now_ns ()) / N;
}

#endif /* DP_LIVE_SCENE_H */

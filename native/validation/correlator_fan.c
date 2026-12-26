/* Where fanning a search's two gated stages over a pool starts to pay: the
 * measurement behind DP__DD_FAN_WORK and DP__DD_STRIP_WEIGHT
 * (correlator_map.h).
 *
 * dp__dd_map_ready() transforms a push's epochs and dp__dd_map_strips()
 * decides a block's columns. Each runs on the caller's thread below a count
 * of work and over the pool from it up. Here each runs both ways at sizes
 * either side of the gate, on two workers, four, and every core:
 *
 *   validate_correlator_fan          the table, medians in microseconds,
 *                                    serial / fanned, and for each row the
 *                                    count from which fanning never loses
 *   validate_correlator_fan --check  the two ways give the same bits, at
 *                                    small sizes and with no clock (CTest)
 *
 * The workers are parked when a call begins, as they are in a receiver
 * whose pushes come one by one: the caller spins GAP_US before each call,
 * which keeps its own core awake and lets the workers go to sleep. Serial
 * and fanned calls alternate, so a drift of the clock falls on both. */
#include "correlator_map.h"
#include "dp_test.h"

#include "doppler/awgn/awgn_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_parallel.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CALLS 101    /* timed calls a cell, each way           */
#define WARM 6       /* and untimed ones before them           */
#define GAP_US 300.0 /* long enough for the workers to park    */
#define SPAN 256     /* the search's span (DP_DET_PEAK_BLOCK)     */
#define D_MAX 144    /* the deepest block: 415.1's at 2.2 GHz  */

static const size_t depths[] = { 4, 8, 12, 16, 24, 32, 48, 64, 96, D_MAX };
#define NDEPTH (sizeof depths / sizeof *depths)

/* A strip's decision, as a search makes one: magnitudes, their sum, and
   the largest in each SPAN cells. */
typedef struct
{
  size_t l, rows;
  float *mag, *top;
  double sum[4096 / SPAN];
} decide_t;

static void
decide (void *ctx, size_t l0, const float _Complex *z)
{
  decide_t *d     = (decide_t *)ctx;
  const int first = l0 % SPAN == 0;
  double    sum   = first ? 0.0 : d->sum[l0 / SPAN];
  for (size_t i = 0; i < d->rows; i++, z += DP__DD_STRIP)
    {
      float *mag  = d->mag + i * d->l + l0;
      float *kept = &d->top[(i * d->l + l0) / SPAN];
      float  part = 0.0f, top = 0.0f;
      for (size_t c = 0; c < DP__DD_STRIP; c++)
        mag[c] = cabsf (z[c]);
      for (size_t c = 0; c < DP__DD_STRIP; c++)
        part += mag[c];
      for (size_t c = 0; c < DP__DD_STRIP; c++)
        top = mag[c] > top ? mag[c] : top;
      sum += (double)part;
      *kept = first || top > *kept ? top : *kept;
    }
  d->sum[l0 / SPAN] = sum;
}

static double
median (double *v, size_t n)
{
  for (size_t i = 1; i < n; i++)
    for (size_t j = i; j && v[j] < v[j - 1]; j--)
      {
        const double t = v[j];
        v[j]           = v[j - 1];
        v[j - 1]       = t;
      }
  return v[n / 2];
}

/* One stage at one size, both ways. */
typedef struct
{
  dp__dd_map_t         *map;
  size_t                depth;
  const float _Complex *x;
  float _Complex       *spec, *blk;
  dp__dd_tile_t         tile;
  decide_t              d;
} cell_t;

static void
run_stage (cell_t *c, int strips, dp_pool_t *pool)
{
  if (strips)
    dp__dd_map_strips (c->map, pool, c->blk, SPAN, decide, &c->d);
  else
    dp__dd_map_ready (c->map, pool, c->x, c->spec, 0, c->depth, &c->tile, 1,
                      c->blk);
}

static int
cell_open (cell_t *c, size_t l, size_t depth, int slots,
           const float _Complex *x, const size_t *rows)
{
  const size_t        di = 2 * depth;
  const dp__dd_geom_t g  = { l, l, depth, di, 1, 1 };
  memset (c, 0, sizeof *c);
  c->map       = dp__dd_map_create (&g, slots);
  c->depth     = depth;
  c->x         = x;
  c->spec      = calloc (depth * l, sizeof *c->spec);
  c->blk       = calloc (depth * l, sizeof *c->blk);
  c->tile.rows = rows;
  c->d.l       = l;
  c->d.rows    = di;
  c->d.mag     = calloc (di * l, sizeof *c->d.mag);
  c->d.top     = calloc (di * l / SPAN, sizeof *c->d.top);
  if (!c->map || !c->spec || !c->blk || !c->d.mag || !c->d.top)
    return -1;
  dp__dd_map_fan (c->map, 0.0); /* the pool handed in is the pool used */
  return 0;
}

static void
cell_close (cell_t *c)
{
  dp__dd_map_destroy (c->map);
  free (c->spec), free (c->blk), free (c->d.mag), free (c->d.top);
}

/* The stage's count, as the map takes it. */
static double
stage_work (int strips, size_t l, size_t depth)
{
  const double di = 2.0 * (double)depth;
  return strips ? DP__DD_STRIP_WEIGHT * (double)l * di * log2 (di)
                : (double)depth * 2.0 * (double)l * log2 ((double)l);
}

static int
table (const float _Complex *x, const size_t *rows)
{
  const size_t ls[]      = { 1024, 2048, 4096 };
  const int    workers[] = { 2, 4, 0 };
  double       t[2][CALLS];
  printf ("gate %.3g, a strip's count weighs %.1f; serial/fanned, us\n",
          DP__DD_FAN_WORK, DP__DD_STRIP_WEIGHT);
  for (int strips = 0; strips < 2; strips++)
    for (size_t il = 0; il < 3; il++)
      for (size_t iw = 0; iw < 3; iw++)
        {
          dp_pool_t *pool = dp_pool_create (workers[iw]);
          double     from = INFINITY;
          printf ("%s %zu lags, %d workers:", strips ? "strips" : "epochs",
                  ls[il], dp_pool_threads (pool));
          for (size_t id = 0; id < NDEPTH; id++)
            {
              cell_t c;
              if (cell_open (&c, ls[il], depths[id], dp_pool_threads (pool), x,
                             rows))
                return 1;
              run_stage (&c, 0, NULL); /* the strips' block */
              for (int k = -WARM; k < CALLS; k++)
                for (int way = 0; way < 2; way++)
                  {
                    uint64_t t0 = jm_bench_now_ns (), t1;
                    while (jm_bench_elapsed_sec (t0, jm_bench_now_ns ())
                           < GAP_US * 1e-6)
                      ;
                    t0 = jm_bench_now_ns ();
                    run_stage (&c, strips, way ? pool : NULL);
                    t1 = jm_bench_now_ns ();
                    if (k >= 0)
                      t[way][k] = jm_bench_elapsed_sec (t0, t1) * 1e6;
                  }
              const double work   = stage_work (strips, ls[il], depths[id]);
              const double serial = median (t[0], CALLS);
              const double fanned = median (t[1], CALLS);
              printf ("  %.2gM %.0f/%.0f", work / 1e6, serial, fanned);
              if (fanned > serial)
                from = INFINITY;
              else if (isinf (from))
                from = work;
              cell_close (&c);
            }
          if (isinf (from))
            printf ("  | fanning still loses at the largest\n");
          else
            printf ("  | never loses from %.2gM\n", from / 1e6);
          dp_pool_destroy (pool);
        }
  return 0;
}

static int
check (const float _Complex *x, const size_t *rows)
{
  const size_t l = 512, depth = 12, di = 2 * depth;
  dp_pool_t   *pool = dp_pool_create (3);
  cell_t       a, b;
  DP_REQUIRE (cell_open (&a, l, depth, 3, x, rows) == 0);
  DP_REQUIRE (cell_open (&b, l, depth, 3, x, rows) == 0);
  for (int strips = 0; strips < 2; strips++)
    {
      run_stage (&a, strips, NULL);
      run_stage (&b, strips, pool);
    }
  const size_t n = depth * l;
  DP_CHECK_MSG (memcmp (a.spec, b.spec, n * sizeof *a.spec) == 0
                    && memcmp (a.blk, b.blk, n * sizeof *a.blk) == 0,
                "epochs: fanned and serial give the same bits");
  DP_CHECK_MSG (
      memcmp (a.d.mag, b.d.mag, di * l * sizeof *a.d.mag) == 0
          && memcmp (a.d.top, b.d.top, di * l / SPAN * sizeof *a.d.top) == 0
          && memcmp (a.d.sum, b.d.sum, l / SPAN * sizeof *a.d.sum) == 0,
      "strips: fanned and serial give the same bits");
  /* The control: another epoch's samples are other bits. */
  dp__dd_map_ready (b.map, NULL, x + l, b.spec, 0, 1, &b.tile, 1, b.blk);
  DP_CHECK (memcmp (a.spec, b.spec, n * sizeof *a.spec) != 0);
  cell_close (&a), cell_close (&b);
  dp_pool_destroy (pool);
  return 0;
}

int
main (int argc, char **argv)
{
  const int checking = argc == 2 && !strcmp (argv[1], "--check");
  if (argc > 1 && !checking)
    {
      (void)fprintf (stderr, "usage: %s [--check]\n", argv[0]);
      return 2;
    }
  const size_t    n = (size_t)4096 * D_MAX;
  float _Complex *x = malloc (n * sizeof *x);
  size_t          rows[2 * D_MAX];
  DP_REQUIRE (x);
  dp_awgn_state_t *noise = dp_awgn_create (0xFA2u, 1.0f);
  DP_REQUIRE (noise);
  DP_REQUIRE (dp_awgn_generate (noise, n, x, n) == n);
  dp_awgn_destroy (noise);
  for (size_t i = 0; i < 2 * D_MAX; i++)
    rows[i] = i;
  int rc = check (x, rows);
  if (!rc && !checking)
    rc = table (x, rows);
  free (x);
  DP_CHECK (rc == 0);
  DP_TEST_END ("validate_correlator_fan");
}

/* bench_cellular_core.c -- a Downlink radio frame, and its creation.
 *
 * Rows, per radio frame (140 OFDM symbols, 10 ms):
 *   frame[lte,100rb]   LTE 20 MHz, 64-QAM, at 30.72 MHz
 *   frame[nr,106rb]    NR 20 MHz, 64-QAM, at 30.72 MHz
 *   frame[nr,270rb]    NR 50 MHz, 256-QAM, at 61.44 MHz
 *   points[nr,106rb]   the mapper alone, no transform
 *   create[nr,106rb]   the layout built: the grid, the sequences, the
 *                      Ofdm's fixed entries
 *
 * Each row's unit is one frame (one create); ns/sample is printed beside
 * it, against frame_len.
 */
#include "doppler/cellular/cellular_core.h"
#include "jm_bench.h"
#include <stdio.h>
#include <stdlib.h>

#define ITERATIONS 30

static double
min_sec (const double *t, int n)
{
  double m = t[0];
  for (int i = 1; i < n; i++)
    m = t[i] < m ? t[i] : m;
  return m;
}

int
main (void)
{
  jm_bench_t _bench = { 0 };
  printf ("=== cellular benchmark ===\n");
  printf ("per radio frame, %d rounds\n\n", ITERATIONS);

  static double t[5][ITERATIONS];
  const struct
  {
    int         standard;
    uint32_t    n_rb;
    int         constellation;
    int         what; /* 0 frame, 1 points, 2 create */
    const char *name;
  } rows[5] = {
    { DP_CELLULAR_LTE, 100u, DP_CELLULAR_QAM64, 0, "frame[lte,100rb]" },
    { DP_CELLULAR_NR, 106u, DP_CELLULAR_QAM64, 0, "frame[nr,106rb]" },
    { DP_CELLULAR_NR, 270u, DP_CELLULAR_QAM256, 0, "frame[nr,270rb]" },
    { DP_CELLULAR_NR, 106u, DP_CELLULAR_QAM64, 1, "points[nr,106rb]" },
    { DP_CELLULAR_NR, 106u, DP_CELLULAR_QAM64, 2, "create[nr,106rb]" },
  };

  for (int row = 0; row < 5; row++)
    {
      dp_cellular_state_t *d
          = dp_cellular_create (rows[row].standard, rows[row].n_rb, 1u,
                                rows[row].constellation, 0u, 0u, 0u, NULL);
      if (!d)
        return 1;
      uint8_t        *bits = malloc (d->data_bits);
      float _Complex *pts  = malloc (d->n_points * sizeof *pts);
      float _Complex *x    = malloc (d->frame_len * sizeof *x);
      if (!bits || !pts || !x)
        return 1;
      uint32_t s = 2463534242u; /* xorshift32 payload */
      for (size_t j = 0; j < d->data_bits; j++)
        {
          s ^= s << 13;
          s ^= s >> 17;
          s ^= s << 5;
          bits[j] = (uint8_t)(s & 1u);
        }
      for (int r = 0; r < ITERATIONS; r++)
        {
          const uint64_t t0 = jm_bench_now_ns ();
          if (rows[row].what == 0)
            {
              if (dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len,
                                     NULL)
                  != (int64_t)d->frame_len)
                return 1;
            }
          else if (rows[row].what == 1)
            {
              if (dp_cellular_points (d, bits, d->data_bits, pts, d->n_points,
                                      NULL)
                  != (int64_t)d->n_points)
                return 1;
            }
          else
            {
              dp_cellular_state_t *e = dp_cellular_create (
                  rows[row].standard, rows[row].n_rb, 1u,
                  rows[row].constellation, 0u, 0u, 0u, NULL);
              if (!e)
                return 1;
              dp_cellular_destroy (e);
            }
          const uint64_t t1 = jm_bench_now_ns ();
          t[row][r]         = jm_bench_elapsed_sec (t0, t1);
        }
      jm_bench_add_unit (&_bench, rows[row].name, t[row], ITERATIONS, 1,
                         rows[row].what == 2 ? "create" : "frame");
      const double m = min_sec (t[row], ITERATIONS);
      printf ("  %-20s %9.3f ms  %8.2f ns/sample\n", rows[row].name, m * 1e3,
              m / (double)d->frame_len * 1e9);
      free (bits);
      free (pts);
      free (x);
      dp_cellular_destroy (d);
    }

  jm_bench_write_json (&_bench, "cellular");
  return 0;
}

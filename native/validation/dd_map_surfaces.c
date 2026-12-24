/* The delay-Doppler map's surfaces, written out whole so two builds can be
 * compared byte for byte.
 *
 * dp__dd_map_run (correlator_map.h) has two schedules -- rows first and
 * slow time first -- and an optional per-epoch weight (the Doppler-rate
 * de-chirp).  This harness runs both schedules, weighted and not, at four
 * geometries: 16 surfaces from one fixed, seeded stimulus.
 *
 *   --dump FILE  write every surface to FILE in case order, and print one
 *                FNV-1a hash per case (each hash covers that case alone).
 *                Two builds give the same bytes when `cmp` says so: this
 *                is how the column-FFT migration onto
 *                dp_fft_execute_many_cf32 was shown to move no bit
 *                (#3746).
 *   --check      the two schedules agree on every case within
 *                SCHED_TOL * u * peak (u = 2^-24), and every value is
 *                finite.  CTest runs this.
 *
 * Re-run the migration check:
 *   git checkout <A> && make build && \
 *     ./build/native/validation/validate_dd_map_surfaces --dump a.bin
 *   git checkout <B> && make build && \
 *     ./build/native/validation/validate_dd_map_surfaces --dump b.bin
 *   cmp a.bin b.bin
 */
#include "correlator_map.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NGEOM 4
#define NCASE (NGEOM * 4)

/* Schedule agreement bound, in u * peak.  Measured worst over the 16
   cases: 3.05 (aarch64, GCC 15.2); 8 leaves room for another platform's
   rounding, while a wrong row, lag or weight is an O(peak) error, about
   2^24 u * peak, and nowhere near it. */
#define SCHED_TOL 8.0

static FILE           *dump_f;
static uint64_t        case_hash;
static size_t          cur_l;
static float _Complex *cur_surface;

/* dp__dd_fold_fn: called once per rate @p r, in rate order, with that
   rate's whole surface (*ctx rows of L); @p out is reused between calls,
   so each surface is copied out here. */
static void
fold (void *ctx, size_t r, const float _Complex *out)
{
  const size_t         nv = *(size_t *)ctx * cur_l, nb = nv * sizeof *out;
  const unsigned char *b = (const unsigned char *)out;
  for (size_t i = 0; i < nb; i++)
    case_hash = (case_hash ^ b[i]) * 1099511628211ull;
  if (dump_f)
    (void)fwrite (out, sizeof *out, nv, dump_f);
  memcpy (cur_surface + r * nv, out, nb);
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    {
      if (!strcmp (argv[i], "--check"))
        check = 1;
      else if (!strcmp (argv[i], "--dump") && i + 1 < argc)
        {
          dump_f = fopen (argv[++i], "wb");
          if (!dump_f)
            {
              perror (argv[i]);
              return 2;
            }
        }
      else
        {
          fprintf (stderr, "usage: %s [--check] [--dump FILE]\n", argv[0]);
          return 2;
        }
    }

  /* { n, d, di, l, oversample }: square and not, a delay span that is
     and is not a multiple of the gather, one and four lags per chip. */
  const dp__dd_geom_t geoms[NGEOM] = { { 64, 128, 20, 32, 4, 0 },
                                       { 64, 128, 20, 32, 1, 0 },
                                       { 50, 50, 17, 17, 4, 0 },
                                       { 64, 96, 37, 40, 1, 0 } };
  uint32_t            st           = 12345;
  double              worst        = 0;
  int                 nonfinite    = 0;

  for (size_t gi = 0; gi < NGEOM; gi++)
    {
      const dp__dd_geom_t *g = &geoms[gi];
      const size_t         N = g->n, D = g->d, DI = g->di;
      cur_l                 = g->l;
      float _Complex *X     = malloc (D * N * sizeof *X);
      float _Complex *rates = malloc (3 * D * sizeof *rates);
      size_t         *rows  = malloc (DI * sizeof *rows);
      float _Complex *out   = calloc (DI * g->l, sizeof *out);
      float _Complex *surf[2][2];
      for (size_t i = 0; i < D * N; i++)
        {
          const float a = (float)dp_uni (&st);
          const float b = (float)dp_uni (&st);
          X[i]          = a - 0.5f + I * (b - 0.5f);
        }
      /* three quadratic-phase rates: the de-chirp weights */
      for (size_t r = 0; r < 3; r++)
        for (size_t k = 0; k < D; k++)
          rates[r * D + k]
              = cexpf (-I * 3.14159265f * 1e-3f * (float)((r + 1) * k * k));
      /* the tile lists its rows out of order, as a search's tile may */
      for (size_t i = 0; i < DI; i++)
        rows[i] = (i + DI / 2) % DI;
      dp__dd_tile_t tile = { 3, NULL, NULL, rows };

      for (int sched = 0; sched < 2; sched++)
        for (int wi = 0; wi < 2; wi++)
          {
            /* room for every rate's surface: 3 weighted, 1 not */
            surf[sched][wi] = calloc (3 * DI * g->l, sizeof (float _Complex));
            cur_surface     = surf[sched][wi];
            case_hash       = 1469598103934665603ull; /* per case */
            dp__dd_map_t *m = dp__dd_map_create (g, 1);
            DP_CHECK_MSG (m != NULL, "dp__dd_map_create");
            dp__dd_map_force (m, sched);
            const size_t    wl = dp__dd_map_work_len (m, 1, wi ? 3 : 1);
            float _Complex *work
                = calloc (wl ? wl : 1, sizeof (float _Complex));
            size_t rowsn = DI;
            dp__dd_map_run (m, NULL, 0, X, wi ? rates : NULL, wi ? 3 : 1,
                            &tile, 1, work, out, 0, fold, &rowsn);
            if (dump_f)
              printf ("geom %zu sched %d weights %d: %016llx\n", gi, sched, wi,
                      (unsigned long long)case_hash);
            free (work);
            dp__dd_map_destroy (m);
          }

      /* the two schedules compute the same surfaces */
      for (int wi = 0; wi < 2; wi++)
        {
          const float _Complex *a = surf[0][wi], *b = surf[1][wi];
          const size_t          nv   = (wi ? 3 : 1) * DI * g->l;
          double                peak = 0, err = 0;
          for (size_t i = 0; i < nv; i++)
            {
              if (!isfinite (crealf (a[i])) || !isfinite (cimagf (a[i]))
                  || !isfinite (crealf (b[i])) || !isfinite (cimagf (b[i])))
                nonfinite++;
              const double pa = cabs ((double _Complex)a[i]);
              peak            = pa > peak ? pa : peak;
              const double e
                  = cabs ((double _Complex)a[i] - (double _Complex)b[i]);
              err = e > err ? e : err;
            }
          const double r = peak > 0 ? err / (0x1p-24 * peak) : 0;
          worst          = r > worst ? r : worst;
          printf ("geom %zu weights %d: schedules differ by %.2f u*peak\n", gi,
                  wi, r);
        }
      for (int s = 0; s < 2; s++)
        for (int w = 0; w < 2; w++)
          free (surf[s][w]);
      free (X);
      free (rates);
      free (rows);
      free (out);
    }
  if (dump_f)
    fclose (dump_f);

  printf ("worst schedule disagreement: %.2f u*peak (bound %.0f)\n", worst,
          SCHED_TOL);
  if (check)
    {
      DP_CHECK_MSG (nonfinite == 0, "every surface value is finite");
      DP_CHECK_MSG (worst <= SCHED_TOL,
                    "the two schedules agree within SCHED_TOL u*peak");
    }
  if (!check) /* a dump is data: no floor on checks, failures still fail */
    DP_TEST_EMIT_END ("validate_dd_map_surfaces");
  DP_TEST_END ("validate_dd_map_surfaces");
}

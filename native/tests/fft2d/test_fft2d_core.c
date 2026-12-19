#include "doppler/dp_complex.h"
#include "doppler/fft2d/fft2d_core.h"
#include "dp_fft_bound_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "dp_thread_test.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOL64 1e-9
#define TOL32 5e-4f

static inline int
ceq64 (double _Complex a, double _Complex b)
{
  return fabs (creal (a) - creal (b)) < TOL64
         && fabs (cimag (a) - cimag (b)) < TOL64;
}

static inline int
ceq32 (float _Complex a, float _Complex b)
{
  return fabsf (crealf (a) - crealf (b)) < TOL32
         && fabsf (cimagf (a) - cimagf (b)) < TOL32;
}

/* ── separate instances on separate threads (#3746 item 2) ────────────
 * The binding releases the GIL around every execute, which is safe only if
 * the kernel shares nothing between instances. Each slot owns one FFT2D on
 * a non-square grid and runs all four executes on its own seeded stimulus;
 * the threaded run must give the serial run's bytes. */
#define TT_NY 48
#define TT_NX 40
#define TT_N (TT_NY * TT_NX)
#define TT_SLOT                                                               \
  (TT_N * (2 * sizeof (double _Complex) + 2 * sizeof (float _Complex)))

static void
tt_fft2d_body (size_t i, void *vctx)
{
  dp_thread_test_ctx_t *ctx = (dp_thread_test_ctx_t *)vctx;
  unsigned char        *o   = ctx->out + i * ctx->slot_bytes;
  double _Complex      *y64 = (double _Complex *)o;
  double _Complex      *z64 = y64 + TT_N;
  float _Complex       *y32 = (float _Complex *)(z64 + TT_N);
  float _Complex       *z32 = y32 + TT_N;
  double _Complex      *x64 = (double _Complex *)malloc (TT_N * sizeof *x64);
  float _Complex       *x32 = (float _Complex *)malloc (TT_N * sizeof *x32);
  uint32_t              st  = 0x9E3779B9u ^ (uint32_t)(i + 1);
  for (size_t k = 0; k < TT_N; k++)
    {
      x32[k] = dp_cgauss (&st);
      x64[k] = (double _Complex)x32[k];
    }
  dp_fft2d_state_t *f = dp_fft2d_create (TT_NY, TT_NX, -1, 1);
  /* several rounds, so two workers are inside the kernels together */
  for (int r = 0; r < 8; r++)
    {
      dp_fft2d_execute_cf64 (f, x64, TT_N, y64, TT_N);
      dp_fft2d_execute_inplace_cf64 (f, x64, TT_N, z64, TT_N);
      dp_fft2d_execute_cf32 (f, x32, TT_N, y32, TT_N);
      dp_fft2d_execute_inplace_cf32 (f, x32, TT_N, z32, TT_N);
    }
  dp_fft2d_destroy (f);
  free (x64);
  free (x32);
}

/* ── accuracy: each bin within (B(nx) + B(ny)) u sum|x| (fft2d_core.h) ──
 * The exact 2-D DFT is taken separably in long double from twiddles
 * computed once per axis, and every execute's bin is held to the header's
 * bound, B from the shared test header.  The reference's own error,
 * (ny + nx + 8) eps_R sum|x| at most, is added as slack rather than
 * assumed away: on the UCRT long double is double.  The shapes put each
 * axis on each 1-D route: pffft (48, 64), the float lanes (40, 90),
 * pocketfft's passes in double (CF64 everywhere) and Bluestein (1021).
 *
 * B is a worst case, 78 to 1076 here, so on its own it would pass a real
 * defect quietly.  FFT2D_PIN is the measured margin, a regression check
 * and not the contract: the worst ratio seen on these shapes is 0.25, CF32
 * at 48 x 64 (pffft on both axes), and the pin leaves four times that for
 * other platforms.  fft2d_worst keeps the worst ratio seen, printed at the
 * end. */
#define FFT2D_PIN 1.0
static double fft2d_worst;

static void
fft2d_note (double r)
{
  if (!isnan (fft2d_worst) && !(r <= fft2d_worst))
    fft2d_worst = r;
}

/* x is ny*nx; ref receives its exact DFT (long double, interleaved). */
static void
exact_2d (const double _Complex *x, size_t ny, size_t nx, int sign,
          long double *ref)
{
  const long double pi = 3.141592653589793238462643383279503L;
  long double      *cx = (long double *)calloc (2 * nx, sizeof *cx);
  long double      *cy = (long double *)calloc (2 * ny, sizeof *cy);
  long double      *t  = (long double *)calloc (2 * ny * nx, sizeof *t);
  for (size_t m = 0; m < nx; m++)
    {
      long double a = sign * 2.0L * pi * (long double)m / (long double)nx;
      cx[2 * m] = cosl (a), cx[2 * m + 1] = sinl (a);
    }
  for (size_t m = 0; m < ny; m++)
    {
      long double a = sign * 2.0L * pi * (long double)m / (long double)ny;
      cy[2 * m] = cosl (a), cy[2 * m + 1] = sinl (a);
    }
  for (size_t r = 0; r < ny; r++)
    for (size_t k = 0; k < nx; k++)
      {
        long double sr = 0, si = 0;
        for (size_t j = 0; j < nx; j++)
          {
            size_t      q  = (j * k) % nx;
            long double ar = creal (x[r * nx + j]), ai = cimag (x[r * nx + j]);
            sr += ar * cx[2 * q] - ai * cx[2 * q + 1];
            si += ar * cx[2 * q + 1] + ai * cx[2 * q];
          }
        t[2 * (r * nx + k)] = sr, t[2 * (r * nx + k) + 1] = si;
      }
  for (size_t m = 0; m < ny; m++)
    for (size_t k = 0; k < nx; k++)
      {
        long double sr = 0, si = 0;
        for (size_t r = 0; r < ny; r++)
          {
            size_t      q  = (r * m) % ny;
            long double ar = t[2 * (r * nx + k)], ai = t[2 * (r * nx + k) + 1];
            sr += ar * cy[2 * q] - ai * cy[2 * q + 1];
            si += ar * cy[2 * q + 1] + ai * cy[2 * q];
          }
        ref[2 * (m * nx + k)] = sr, ref[2 * (m * nx + k) + 1] = si;
      }
  free (cx);
  free (cy);
  free (t);
}

static const char *const face_name[4]
    = { "cf64", "inplace_cf64", "cf32", "inplace_cf32" };

/* Every execute of one shape and sign against the exact DFT. */
static int
fft2d_accuracy (size_t ny, size_t nx, int sign, uint32_t seed)
{
  const size_t      n   = ny * nx;
  double _Complex  *x64 = (double _Complex *)malloc (n * sizeof *x64);
  float _Complex   *x32 = (float _Complex *)malloc (n * sizeof *x32);
  double _Complex  *y64 = (double _Complex *)malloc (n * sizeof *y64);
  float _Complex   *y32 = (float _Complex *)malloc (n * sizeof *y32);
  long double      *ref = (long double *)malloc (2 * n * sizeof *ref);
  dp_fft2d_state_t *f   = dp_fft2d_create (ny, nx, sign, 1);
  DP_REQUIRE (x64 && x32 && y64 && y32 && ref && f);
  uint32_t    st = seed;
  long double s1 = 0;
  for (size_t i = 0; i < n; i++)
    {
      x32[i] = dp_cgauss (&st);
      x64[i] = (double _Complex)x32[i]; /* exact, so one reference serves */
      s1 += hypotl (creal (x64[i]), cimag (x64[i]));
    }
  exact_2d (x64, ny, nx, sign, ref);
  const double B     = dp_fft_bound (nx) + dp_fft_bound (ny);
  const double slack = (double)(ny + nx + 8) * LDBL_EPSILON;
  for (int face = 0; face < 4; face++)
    {
      const int    is32 = face >= 2;
      const double u    = is32 ? FLT_EPSILON / 2 : DBL_EPSILON / 2;
      size_t       got
          = face == 0   ? dp_fft2d_execute_cf64 (f, x64, n, y64, n)
            : face == 1 ? dp_fft2d_execute_inplace_cf64 (f, x64, n, y64, n)
            : face == 2 ? dp_fft2d_execute_cf32 (f, x32, n, y32, n)
                        : dp_fft2d_execute_inplace_cf32 (f, x32, n, y32, n);
      DP_CHECK (got == n);
      long double emax = 0;
      for (size_t i = 0; i < n; i++)
        {
          long double re = is32 ? crealf (y32[i]) : creal (y64[i]);
          long double im = is32 ? cimagf (y32[i]) : cimag (y64[i]);
          long double e  = hypotl (re - ref[2 * i], im - ref[2 * i + 1]);
          if (!isnan (emax) && !(e <= emax))
            emax = e; /* a NaN, once seen, stays the worst */
        }
      const double ratio = (double)(emax / ((long double)u * s1));
      fft2d_note (ratio);
      DP_CHECK_MSG (emax <= (long double)(B * u + slack) * s1,
                    "every bin within (B(nx) + B(ny)) u sum|x|");
      DP_CHECK_MSG (ratio <= FFT2D_PIN, "the measured margin holds");
      printf ("  fft2d %4zux%-4zu sign %+d %-12s %.2f u sum|x| (B %.0f)\n", ny,
              nx, sign, face_name[face], ratio, B);
    }
  dp_fft2d_destroy (f);
  free (x64);
  free (x32);
  free (y64);
  free (y32);
  free (ref);
  return 0;
}

/* ── one instance's workers ──────────────────────────────────────────
 * dp_fft2d_create() splits each pass (the rows, then the columns) across
 * nthreads workers and promises the bytes of one worker.  Each grid runs
 * at nthreads 1 and, with both passes forced to split at any batch (split
 * work 0), at 2, 3, 4 and every core; cf32 and cf64.  8x8 and 16x16 are
 * the small grids a split must not reach by default (the bench says what
 * they cost); 128x1024 is the refinement grid; 33x90 and 90x33 put the
 * lanes' tail in the last share of each pass.  The reference is a second
 * instance with one worker, and both instances' passes are checked to have
 * run in the shares they were forced to. */
static size_t
fft2d_shares (const dp_fft_state_t *e, size_t count)
{
  const size_t c = count / 4;
  return c < 2 ? 1 : c < (size_t)e->threads ? c : (size_t)e->threads;
}

#define FFT2D_THR(SUF, T)                                                     \
  static int fft2d_thr_##SUF (size_t ny, size_t nx, int nt, const T *x, T *a, \
                              T *b)                                           \
  {                                                                           \
    const size_t      n   = ny * nx;                                          \
    dp_fft2d_state_t *one = dp_fft2d_create (ny, nx, -1, 1);                  \
    dp_fft2d_state_t *f   = dp_fft2d_create (ny, nx, -1, nt);                 \
    int               ok  = one && f;                                         \
    if (ok)                                                                   \
      {                                                                       \
        f->row->many_split_work = 0;                                          \
        f->col->many_split_work = 0;                                          \
        memset (a, 0x5a, n * sizeof (T));                                     \
        memset (b, 0xa5, n * sizeof (T));                                     \
        ok = dp_fft2d_execute_##SUF (one, x, n, a, n) == n                    \
             && dp_fft2d_execute_##SUF (f, x, n, b, n) == n                   \
             && memcmp (a, b, n * sizeof (T)) == 0;                           \
        DP_CHECK_MSG (one->row->last_shares == 1                              \
                          && one->col->last_shares == 1,                      \
                      "the reference ran on one worker");                     \
        DP_CHECK_MSG (f->row->last_shares == fft2d_shares (f->row, ny)        \
                          && f->col->last_shares                              \
                                 == fft2d_shares (f->col, nx),                \
                      "both passes split as far as the grid allows");         \
      }                                                                       \
    dp_fft2d_destroy (one);                                                   \
    dp_fft2d_destroy (f);                                                     \
    return ok;                                                                \
  }
FFT2D_THR (cf32, float _Complex)
FFT2D_THR (cf64, double _Complex)

static int
test_fft2d_threads (void)
{
  static const size_t shp[][2]
      = { { 8, 8 }, { 16, 16 }, { 128, 1024 }, { 33, 90 }, { 90, 33 } };
  static const int nts[] = { 2, 3, 4, 0 };
  const size_t     cap   = 128 * 1024;
  float _Complex  *x32   = malloc (cap * sizeof *x32);
  double _Complex *x64   = malloc (cap * sizeof *x64);
  float _Complex  *a32   = malloc (cap * sizeof *a32);
  float _Complex  *b32   = malloc (cap * sizeof *b32);
  double _Complex *a64   = malloc (cap * sizeof *a64);
  double _Complex *b64   = malloc (cap * sizeof *b64);
  DP_REQUIRE (x32 && x64 && a32 && b32 && a64 && b64);
  uint32_t st = 0x2d7u;
  for (size_t i = 0; i < cap; i++)
    {
      x32[i] = dp_cgauss (&st);
      x64[i] = (double _Complex)x32[i];
    }
  int bad = 0, cases = 0;
  for (size_t k = 0; k < sizeof shp / sizeof *shp; k++)
    for (size_t t = 0; t < sizeof nts / sizeof *nts; t++)
      {
        cases += 2;
        bad += !fft2d_thr_cf32 (shp[k][0], shp[k][1], nts[t], x32, a32, b32);
        bad += !fft2d_thr_cf64 (shp[k][0], shp[k][1], nts[t], x64, a64, b64);
      }
  dp_fft2d_state_t *f = dp_fft2d_create (16, 16, -1, 3);
  DP_REQUIRE (f != NULL);
  DP_CHECK_MSG (f->threads == 3, "threads is nthreads as asked");
  dp_fft2d_destroy (f);
  printf ("fft2d split across workers: %d of %d cases differ from one "
          "worker\n",
          bad, cases);
  DP_CHECK_MSG (bad == 0, "every nthreads gives the bytes of one worker");
  free (x32);
  free (x64);
  free (a32);
  free (b32);
  free (a64);
  free (b64);
  return 0;
}

int
main (void)
{
  const size_t NY = 8, NX = 8, N = NY * NX;

  /* ── lifecycle ──────────────────────────────────────────────────── */
  {
    dp_fft2d_state_t *obj = dp_fft2d_create (NY, NX, -1, 1);
    DP_CHECK (obj != NULL);
    DP_CHECK (obj->ny == NY);
    DP_CHECK (obj->nx == NX);
    DP_CHECK (obj->sign == -1);
    /* The structure pin: a row engine of length nx and a column engine of
       length ny.  FFT2D_PIN pins the result class, not the path: a new
       non-separable path that stayed under the pin would pass it, and
       only these checks catch it, and only if the struct changes. */
    DP_CHECK (obj->row != NULL && obj->row->n == NX);
    DP_CHECK (obj->col != NULL && obj->col->n == NY);
    dp_fft2d_reset (obj);
    dp_fft2d_destroy (obj);
    dp_fft2d_destroy (NULL);
    /* A side vendored pocketfft cannot size its plan for (its Bluestein
       count, up to 10n doubles, would wrap) is refused before the vendor
       code runs, on either axis (#2958). */
    DP_CHECK (dp_fft2d_create (SIZE_MAX / 8, 4, -1, 1) == NULL);
    DP_CHECK (dp_fft2d_create (4, SIZE_MAX / 8, -1, 1) == NULL);
  }

  /* ── max_out == ny*nx ───────────────────────────────────────────── */
  {
    dp_fft2d_state_t *obj = dp_fft2d_create (NY, NX, -1, 1);
    DP_CHECK (dp_fft2d_execute_cf64_max_out (obj) == N);
    DP_CHECK (dp_fft2d_execute_cf32_max_out (obj) == N);
    DP_CHECK (dp_fft2d_execute_inplace_cf64_max_out (obj) == N);
    DP_CHECK (dp_fft2d_execute_inplace_cf32_max_out (obj) == N);
    dp_fft2d_destroy (obj);
  }

  /* ── CF64 forward/inverse round-trip ────────────────────────────── */
  {
    dp_fft2d_state_t *fwd = dp_fft2d_create (NY, NX, -1, 1);
    dp_fft2d_state_t *inv = dp_fft2d_create (NY, NX, +1, 1);
    DP_CHECK (fwd != NULL && inv != NULL);

    double _Complex in[64], spec[64], rec[64];
    for (size_t i = 0; i < N; i++)
      in[i] = (double)(i + 1) + 0.0 * I;

    dp_fft2d_execute_cf64 (fwd, in, N, spec, N);
    dp_fft2d_execute_cf64 (inv, spec, N, rec, N);

    /* IDFT without normalisation: rec[k] == N * in[k] */
    for (size_t i = 0; i < N; i++)
      DP_CHECK (ceq64 (rec[i], (double)N * in[i]));

    dp_fft2d_destroy (fwd);
    dp_fft2d_destroy (inv);
  }

  /* ── CF32 forward/inverse round-trip ────────────────────────────── */
  {
    dp_fft2d_state_t *fwd = dp_fft2d_create (NY, NX, -1, 1);
    dp_fft2d_state_t *inv = dp_fft2d_create (NY, NX, +1, 1);

    float _Complex in[64], spec[64], rec[64];
    for (size_t i = 0; i < N; i++)
      in[i] = (float)(i + 1) + 0.0f * I;

    dp_fft2d_execute_cf32 (fwd, in, N, spec, N);
    dp_fft2d_execute_cf32 (inv, spec, N, rec, N);

    for (size_t i = 0; i < N; i++)
      DP_CHECK (ceq32 (rec[i], (float)N * in[i]));

    dp_fft2d_destroy (fwd);
    dp_fft2d_destroy (inv);
  }

  /* ── DC input: only bin (0,0) is non-zero ───────────────────────── */
  {
    dp_fft2d_state_t *obj = dp_fft2d_create (NY, NX, -1, 1);
    double _Complex in[64], out[64];
    for (size_t i = 0; i < N; i++)
      in[i] = 1.0 + 0.0 * I;
    dp_fft2d_execute_cf64 (obj, in, N, out, N);

    DP_CHECK (ceq64 (out[0], (double)N + 0.0 * I));
    for (size_t k = 1; k < N; k++)
      DP_CHECK (ceq64 (out[k], 0.0 + 0.0 * I));
    dp_fft2d_destroy (obj);
  }

  /* ── inplace CF64 matches out-of-place ──────────────────────────── */
  {
    dp_fft2d_state_t *obj = dp_fft2d_create (NY, NX, -1, 1);
    double _Complex in[64], out_oop[64], out_ip[64];
    for (size_t i = 0; i < N; i++)
      in[i] = (double)(i % 5) - 2.0 + (double)(i % 3) * I;

    dp_fft2d_execute_cf64 (obj, in, N, out_oop, N);
    dp_fft2d_execute_inplace_cf64 (obj, in, N, out_ip, N);

    for (size_t k = 0; k < N; k++)
      DP_CHECK (ceq64 (out_ip[k], out_oop[k]));
    dp_fft2d_destroy (obj);
  }

  /* ── short out: prefix of the full surface, nothing past max_out ──── */
  {
    dp_fft2d_state_t *obj = dp_fft2d_create (NY, NX, -1, 1);
    double _Complex in[64], full[64], part[64];
    float _Complex in32[64], full32[64], part32[64];
    for (size_t i = 0; i < N; i++)
      {
        in[i]   = (double)(i % 7) - 3.0 + (double)(i % 5) * I;
        in32[i] = (float)(i % 7) - 3.0f + (float)(i % 5) * I;
      }
    const double _Complex CANARY  = -12345.0 - 6789.0 * I;
    const float _Complex CANARY32 = -12345.0f - 6789.0f * I;
    const size_t K                = 10;

    dp_fft2d_execute_cf64 (obj, in, N, full, N);
    for (size_t k = 0; k < N; k++)
      part[k] = CANARY;
    DP_CHECK (dp_fft2d_execute_cf64 (obj, in, N, part, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq64 (part[k], full[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq64 (part[k], CANARY));

    dp_fft2d_execute_inplace_cf64 (obj, in, N, full, N);
    for (size_t k = 0; k < N; k++)
      part[k] = CANARY;
    DP_CHECK (dp_fft2d_execute_inplace_cf64 (obj, in, N, part, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq64 (part[k], full[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq64 (part[k], CANARY));

    dp_fft2d_execute_cf32 (obj, in32, N, full32, N);
    for (size_t k = 0; k < N; k++)
      part32[k] = CANARY32;
    DP_CHECK (dp_fft2d_execute_cf32 (obj, in32, N, part32, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq32 (part32[k], full32[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq32 (part32[k], CANARY32));

    dp_fft2d_execute_inplace_cf32 (obj, in32, N, full32, N);
    for (size_t k = 0; k < N; k++)
      part32[k] = CANARY32;
    DP_CHECK (dp_fft2d_execute_inplace_cf32 (obj, in32, N, part32, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq32 (part32[k], full32[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq32 (part32[k], CANARY32));

    for (size_t k = 0; k < N; k++)
      part[k] = CANARY;
    DP_CHECK (dp_fft2d_execute_cf64 (obj, in, N, part, 0) == 0);
    for (size_t k = 0; k < N; k++)
      DP_CHECK (ceq64 (part[k], CANARY));

    dp_fft2d_destroy (obj);
  }

  /* ── n_in must equal ny*nx: any other length is REFUSED (#1925) ──────
   * Heap arrays of exactly the wrong length (ASan sees a regression) and a
   * canary-filled out that a refusal must not touch; see test_fft_core.c. */
  {
    const size_t      bad[] = { 0, 1, N - 1, N + 1, 2 * N };
    dp_fft2d_state_t *obj   = dp_fft2d_create (NY, NX, -1, 1);
    DP_CHECK (obj != NULL);
    for (size_t k = 0; k < sizeof bad / sizeof *bad; k++)
      {
        const size_t     m  = bad[k];
        float _Complex  *in = (float _Complex *)calloc (m ? m : 1, sizeof *in);
        double _Complex *in64
            = (double _Complex *)calloc (m ? m : 1, sizeof *in64);
        float _Complex out[2 * 64 + 1];
        double _Complex out64[2 * 64 + 1];
        for (size_t i = 0; i < 2 * N + 1; i++)
          out[i] = out64[i] = CMPLXF (-7.0f, -7.0f);
        DP_CHECK (dp_fft2d_execute_cf32 (obj, in, m, out, N) == SIZE_MAX);
        DP_CHECK (dp_fft2d_execute_cf64 (obj, in64, m, out64, N) == SIZE_MAX);
        DP_CHECK (dp_fft2d_execute_inplace_cf32 (obj, in, m, out, N)
                  == SIZE_MAX);
        DP_CHECK (dp_fft2d_execute_inplace_cf64 (obj, in64, m, out64, N)
                  == SIZE_MAX);
        int untouched = 1;
        for (size_t i = 0; i < 2 * N + 1; i++)
          untouched &= crealf (out[i]) == -7.0f && creal (out64[i]) == -7.0;
        DP_CHECK (untouched);
        free (in);
        free (in64);
      }
    float _Complex x[64], y[64];
    for (size_t i = 0; i < N; i++)
      x[i] = (i == 0) ? 1.0f : 0.0f;
    DP_CHECK (dp_fft2d_execute_cf32 (obj, x, N, y, N) == N);
    DP_CHECK (dp_nearf (crealf (y[5]), 1.0f, 1e-6f));
    dp_fft2d_destroy (obj);
  }

  /* ── accuracy against the exact 2-D DFT ─────────────────────────── */
  {
    static const size_t shp[][2]
        = { { 48, 64 }, { 40, 90 }, { 90, 40 }, { 64, 90 }, { 17, 1021 } };
    for (size_t k = 0; k < sizeof shp / sizeof *shp; k++)
      for (int sign = -1; sign <= 1; sign += 2)
        fft2d_accuracy (shp[k][0], shp[k][1], sign,
                        0x5bd1e995u ^ (uint32_t)(k * 2 + (sign > 0)));
    printf ("  fft2d worst %.2f u sum|x| (pin %.1f)\n", fft2d_worst,
            FFT2D_PIN);
  }

  /* ── separate instances on separate threads ─────────────────────── */
  DP_CHECK_MSG (dp_thread_test_mismatches (8, tt_fft2d_body, NULL, TT_SLOT, 4)
                    == 0,
                "8 FFT2D instances on 4 threads give the serial bytes");

  DP_CHECK (test_fft2d_threads () == 0);

  DP_TEST_END ("test_fft2d_core");
}

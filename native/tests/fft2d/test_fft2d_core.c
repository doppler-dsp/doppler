#include "doppler/dp_complex.h"
#include "doppler/fft2d/fft2d_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "dp_thread_test.h"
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
    DP_CHECK (obj->plan_f64 != NULL);
    DP_CHECK (obj->plan_f32 != NULL);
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

  /* ── separate instances on separate threads ─────────────────────── */
  DP_CHECK_MSG (dp_thread_test_mismatches (8, tt_fft2d_body, NULL, TT_SLOT, 4)
                    == 0,
                "8 FFT2D instances on 4 threads give the serial bytes");

  DP_TEST_END ("test_fft2d_core");
}

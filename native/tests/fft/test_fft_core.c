#include "doppler/arith/arith_core.h"
#include "doppler/dp_complex.h"
#include "doppler/fft/fft_core.h"
#include "doppler/fft/fft_private.h"
#include "dp_alloc_inject_test.h"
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
 * The binding releases the GIL around every execute, including the
 * hand-written ci16/ci8 ones, which is safe only if the kernel shares
 * nothing between instances. Each slot owns one FFT of a length with a
 * large prime factor (1022 = 2 * 7 * 73, pocketfft's generic pass) and runs
 * all six executes on its own seeded stimulus; the threaded run must give
 * the serial run's bytes. */
#define TT_N 1022
#define TT_SLOT                                                               \
  (TT_N * (2 * sizeof (double _Complex) + 4 * sizeof (float _Complex)))

static void
tt_fft_body (size_t i, void *vctx)
{
  dp_thread_test_ctx_t *ctx = (dp_thread_test_ctx_t *)vctx;
  double _Complex *y64 = (double _Complex *)(ctx->out + i * ctx->slot_bytes);
  double _Complex *z64 = y64 + TT_N;
  float _Complex  *y32 = (float _Complex *)(z64 + TT_N);
  float _Complex  *z32 = y32 + TT_N;
  float _Complex  *c16 = z32 + TT_N;
  float _Complex  *c8  = c16 + TT_N;
  double _Complex *x64 = (double _Complex *)malloc (TT_N * sizeof *x64);
  float _Complex  *x32 = (float _Complex *)malloc (TT_N * sizeof *x32);
  int16_t         *i16 = (int16_t *)malloc (2 * TT_N * sizeof *i16);
  int8_t          *i8  = (int8_t *)malloc (2 * TT_N * sizeof *i8);
  uint32_t         st  = 0x9E3779B9u ^ (uint32_t)(i + 1);
  for (size_t k = 0; k < TT_N; k++)
    {
      x32[k]         = 0.25f * dp_cgauss (&st);
      x64[k]         = (double _Complex)x32[k];
      i16[2 * k]     = (int16_t)(crealf (x32[k]) * 8192.0f);
      i16[2 * k + 1] = (int16_t)(cimagf (x32[k]) * 8192.0f);
      i8[2 * k]      = (int8_t)(i16[2 * k] >> 8);
      i8[2 * k + 1]  = (int8_t)(i16[2 * k + 1] >> 8);
    }
  dp_fft_state_t *f = dp_fft_create (TT_N, -1, 1);
  /* several rounds, so two workers are inside the kernels together */
  for (int r = 0; r < 16; r++)
    {
      dp_fft_execute_cf64 (f, x64, TT_N, y64, TT_N);
      dp_fft_execute_inplace_cf64 (f, x64, TT_N, z64, TT_N);
      dp_fft_execute_cf32 (f, x32, TT_N, y32, TT_N);
      dp_fft_execute_inplace_cf32 (f, x32, TT_N, z32, TT_N);
      dp_fft_execute_ci16 (f, i16, TT_N, c16);
      dp_fft_execute_ci8 (f, i8, TT_N, c8);
    }
  dp_fft_destroy (f);
  free (x64);
  free (x32);
  free (i16);
  free (i8);
}

/* ── execute_many: many sequences, zero-padded, at any strides ─────────
 * Each case runs dp_fft_execute_many_*() and, independently, the
 * per-sequence reference: gather sequence k at the stated strides, weight
 * it in long double and round once to T, pad it to n, run
 * dp_fft_execute_* on it.  Each bin must be within the header's bound,
 * MANY_TOL u sum_j |x_j w_j|: the weighting may round each product
 * differently from the reference (2 u |x_j w_j| at most), and the DFT adds
 * those up with unit gain.  many_worst records the largest ratio seen, so
 * the bound is a measured margin and not a guess.  One macro, both
 * element types, each read through its own crealf/creal and widened after:
 * the UCRT's creall takes a struct _Lcomplex, not a long double _Complex,
 * so the type's own accessor is the one that builds on Windows.  The ratio is
 * in each type's own u, so one relative error reads about 2^29 times larger in
 * a cf64 case than in a cf32 one. Where sum_j |x_j w_j| is 0 the exact
 * transform is 0, and so is every product the gather forms: any error there is
 * infinitely many u.  A NaN fails the bound (it compares false) and stays the
 * recorded worst once seen, so the printed figure cannot read as a pass beside
 * a failure. */
#define MANY_TOL 4.0
static double many_worst;
#define MANY_CASE_DEFINE(SUF, T, RE, IM, EXEC, U)                             \
  static int many_case_##SUF (dp_fft_state_t *f, const T *base, size_t len,   \
                              size_t count, ptrdiff_t is, ptrdiff_t id,       \
                              const T *w, ptrdiff_t os, ptrdiff_t od,         \
                              size_t out_elems, ptrdiff_t out_off)            \
  {                                                                           \
    const size_t n   = f->n;                                                  \
    T           *out = (T *)calloc (out_elems, sizeof (T));                   \
    T           *seq = (T *)calloc (n, sizeof (T));                           \
    T           *ref = (T *)calloc (n, sizeof (T));                           \
    size_t       got = dp_fft_execute_many_##SUF (                            \
        f, base, len, count, is, id, w, out + out_off, os, od, count * n);    \
    int ok = got == count * n;                                                \
    for (size_t k = 0; ok && k < count; k++)                                  \
      {                                                                       \
        long double l1 = 0;                                                   \
        memset (seq, 0, n * sizeof (T));                                      \
        for (size_t j = 0; j < len; j++)                                      \
          {                                                                   \
            T           x  = base[(ptrdiff_t)k * id + (ptrdiff_t)j * is];     \
            long double xr = RE (x), xi = IM (x);                             \
            long double wr = w ? RE (w[j]) : 1.0L;                            \
            long double wi = w ? IM (w[j]) : 0.0L;                            \
            long double pr = xr * wr - xi * wi, pi = xr * wi + xi * wr;       \
            seq[j] = (T)(pr + pi * I);                                        \
            l1 += sqrtl (pr * pr + pi * pi);                                  \
          }                                                                   \
        EXEC (f, seq, n, ref, n);                                             \
        for (size_t b = 0; b < n; b++)                                        \
          {                                                                   \
            T      y = out[out_off + (ptrdiff_t)k * od + (ptrdiff_t)b * os];  \
            double e = cabs ((double _Complex)y - (double _Complex)ref[b]);   \
            double r = l1 > 0 ? e / (double)((U) * l1)                        \
                              : (e == 0 ? 0.0 : INFINITY);                    \
            if (!isnan (many_worst) && !(r <= many_worst))                    \
              many_worst = r;                                                 \
            ok &= r <= MANY_TOL;                                              \
          }                                                                   \
      }                                                                       \
    free (out);                                                               \
    free (seq);                                                               \
    free (ref);                                                               \
    return ok;                                                                \
  }
MANY_CASE_DEFINE (cf32, float _Complex, crealf, cimagf, dp_fft_execute_cf32,
                  0x1p-24)
MANY_CASE_DEFINE (cf64, double _Complex, creal, cimag, dp_fft_execute_cf64,
                  0x1p-53)

/* An R x C row-major grid of seeded samples, both precisions. */
#define MANY_R 40
#define MANY_C 33
static float _Complex many_g32[MANY_R * MANY_C], many_w32[MANY_R];
static double _Complex many_g64[MANY_R * MANY_C], many_w64[MANY_R];

static void
many_fill (void)
{
  uint32_t st = 0xC0FFEEu;
  for (size_t i = 0; i < MANY_R * MANY_C; i++)
    {
      many_g32[i] = dp_cgauss (&st);
      many_g64[i] = (double _Complex)dp_cgauss (&st);
    }
  for (size_t j = 0; j < MANY_R; j++)
    {
      /* a de-chirp phase, the use the weights exist for */
      double ph   = -3.14159265358979 * 1e-3 * (double)(j * j);
      many_w64[j] = cos (ph) + I * sin (ph);
      many_w32[j] = (float _Complex)many_w64[j];
    }
}

/* Every geometry the contract names, at one precision and one gather width. */
#define MANY_SWEEP(SUF, G, W, N)                                              \
  do                                                                          \
    {                                                                         \
      dp_fft_state_t *f = dp_fft_create ((N), -1, 1);                         \
      DP_CHECK (f != NULL);                                                   \
      if (!f)                                                                 \
        return;                                                               \
      if (tile_override)                                                      \
        f->many_gather = tile_override;                                       \
      const size_t n = (N);                                                   \
      for (int wi = 0; wi < 2; wi++)                                          \
        {                                                                     \
          const void *w = wi ? (const void *)(W) : NULL;                      \
          /* rows, len < n (pad), counts around the gather */                 \
          size_t counts[] = { 1, 15, 16, 17, MANY_R };                        \
          for (size_t c = 0; c < 5; c++)                                      \
            DP_CHECK_MSG (many_case_##SUF (f, (G), MANY_C, counts[c], 1,      \
                                           MANY_C, w, 1, (ptrdiff_t)n,        \
                                           counts[c] * n, 0),                 \
                          #SUF " rows");                                      \
          /* columns: every column, then a +/-K slice of them */              \
          DP_CHECK_MSG (many_case_##SUF (f, (G), MANY_R, MANY_C, MANY_C, 1,   \
                                         w, 1, (ptrdiff_t)n, MANY_C * n, 0),  \
                        #SUF " columns");                                     \
          DP_CHECK_MSG (many_case_##SUF (f, (G) + 14, MANY_R, 5, MANY_C, 1,   \
                                         w, 1, (ptrdiff_t)n, 5 * n, 0),       \
                        #SUF " column slice");                                \
          /* bins written down columns (a strided out) */                     \
          DP_CHECK_MSG (many_case_##SUF (f, (G), MANY_R, 17, MANY_C, 1, w,    \
                                         17, 1, 17 * n, 0),                   \
                        #SUF " strided out");                                 \
          /* reversed: negative stride and distance, read and written */      \
          DP_CHECK_MSG (                                                      \
              many_case_##SUF (f, (G) + (MANY_R - 1) * MANY_C + MANY_C - 1,   \
                               MANY_R, 17, -MANY_C, -1, w, -1, -(ptrdiff_t)n, \
                               17 * n, (ptrdiff_t)(17 * n - 1)),              \
              #SUF " negative strides");                                      \
          /* every other row, every other sample */                           \
          DP_CHECK_MSG (many_case_##SUF (f, (G), MANY_C / 2, 17, 2,           \
                                         2 * MANY_C, w, 1, (ptrdiff_t)n,      \
                                         17 * n, 0),                          \
                        #SUF " step 2");                                      \
        }                                                                     \
      /* len == n, contiguous, no weights: the direct path */                 \
      DP_CHECK_MSG (many_case_##SUF (f, (G), n, 3, 1, (ptrdiff_t)n, NULL, 1,  \
                                     (ptrdiff_t)n, 3 * n, 0),                 \
                    #SUF " len == n direct");                                 \
      DP_CHECK_MSG (many_case_##SUF (f, (G), n, 3, 1, (ptrdiff_t)n, NULL, 3,  \
                                     1, 3 * n, 0),                            \
                    #SUF " len == n direct, strided out");                    \
      dp_fft_destroy (f);                                                     \
    }                                                                         \
  while (0)

static void
test_many (size_t tile_override)
{
  /* n = MANY_R: a column is exactly one transform (len == n); n = 48:
     every sequence is padded; both run every geometry above */
  MANY_SWEEP (cf32, many_g32, many_w32, MANY_R);
  MANY_SWEEP (cf32, many_g32, many_w32, 48);
  MANY_SWEEP (cf64, many_g64, many_w64, MANY_R);
  MANY_SWEEP (cf64, many_g64, many_w64, 48);
}

/* A shorter call after a longer one on the same plan: the gather's zero
   padding past len must be restored, or the old samples leak into the
   bins; and a CF64 call after a CF32 one on the same gather. */
static void
test_many_shrinking_len (void)
{
  dp_fft_state_t *f = dp_fft_create (48, -1, 1);
  DP_CHECK (f != NULL);
  if (!f)
    return;
  DP_CHECK (many_case_cf32 (f, many_g32, MANY_R, 17, MANY_C, 1, NULL, 1, 48,
                            17 * 48, 0));
  DP_CHECK_MSG (
      many_case_cf32 (f, many_g32, 5, 17, MANY_C, 1, NULL, 1, 48, 17 * 48, 0),
      "len 5 after len 40 reads no stale samples");
  /* and a CF64 call on the same gather after a CF32 one */
  DP_CHECK_MSG (
      many_case_cf64 (f, many_g64, 7, 17, MANY_C, 1, NULL, 1, 48, 17 * 48, 0),
      "cf64 after cf32 reads no stale bytes");
  DP_CHECK (
      many_case_cf32 (f, many_g32, 3, 17, MANY_C, 1, NULL, 1, 48, 17 * 48, 0));
  /* All-zero weights: every sequence is zero, the metric's zero-sum
     branch, which only an exact zero passes. */
  static const float _Complex z32[MANY_R];
  static const double _Complex z64[MANY_R];
  DP_CHECK_MSG (
      many_case_cf32 (f, many_g32, 40, 17, MANY_C, 1, z32, 1, 48, 17 * 48, 0),
      "zero weights give exactly zero bins (cf32)");
  DP_CHECK_MSG (
      many_case_cf64 (f, many_g64, 40, 17, MANY_C, 1, z64, 1, 48, 17 * 48, 0),
      "zero weights give exactly zero bins (cf64)");
  dp_fft_destroy (f);
}

/* Refusals: nothing read, written or counted. */
static void
test_many_refusals (void)
{
  dp_fft_state_t *f = dp_fft_create (16, -1, 1);
  DP_CHECK (f != NULL);
  if (!f)
    return;
  float _Complex out[64];
  for (size_t i = 0; i < 64; i++)
    out[i] = 7.0f;
  DP_CHECK (
      dp_fft_execute_many_cf32 (f, many_g32, 0, 2, 1, 16, NULL, out, 1, 16, 64)
      == SIZE_MAX);
  DP_CHECK (dp_fft_execute_many_cf32 (f, many_g32, 17, 2, 1, 17, NULL, out, 1,
                                      16, 64)
            == SIZE_MAX);
  DP_CHECK (dp_fft_execute_many_cf32 (f, many_g32, 16, 2, 1, 16, NULL, out, 0,
                                      16, 64)
            == SIZE_MAX);
  DP_CHECK_MSG (dp_fft_execute_many_cf32 (f, many_g32, 16, 5, 1, 16, NULL, out,
                                          1, 16, 64)
                    == SIZE_MAX,
                "a short out (5 * 16 > 64) is refused");
  DP_CHECK (dp_fft_execute_many_cf32 (f, many_g32, 16, SIZE_MAX / 8, 1, 16,
                                      NULL, out, 1, 16, SIZE_MAX)
            == SIZE_MAX);
  double _Complex o64[4];
  DP_CHECK (
      dp_fft_execute_many_cf64 (f, many_g64, 17, 1, 1, 17, NULL, o64, 1, 16, 4)
      == SIZE_MAX);
  int untouched = 1;
  for (size_t i = 0; i < 64; i++)
    untouched &= out[i] == 7.0f;
  DP_CHECK_MSG (untouched, "a refused call writes nothing");
  DP_CHECK_MSG (f->many_in == NULL, "a refused call allocates nothing");
  DP_CHECK (
      dp_fft_execute_many_cf32 (f, many_g32, 16, 0, 1, 16, NULL, out, 1, 16, 0)
      == 0);
  dp_fft_destroy (f);
}

/* execute_many's scratch is the plan's own (allocated on the first gathering
 * call, gather_alloc), so the same rule holds: each slot owns one plan and
 * runs the strided, zero-padded, weighted column case and the cf64 rows. A
 * static or shared gather in fft_core.c turns this red. */
#define TT_MANY_N 48
#define TT_MANY_ROWS 37
#define TT_MANY_COLS 29
#define TT_MANY_SLOT                                                          \
  (TT_MANY_COLS * TT_MANY_N * sizeof (float _Complex)                         \
   + TT_MANY_ROWS * TT_MANY_N * sizeof (double _Complex))

static void
tt_many_body (size_t i, void *vctx)
{
  dp_thread_test_ctx_t *ctx = (dp_thread_test_ctx_t *)vctx;
  float _Complex  *o32   = (float _Complex *)(ctx->out + i * ctx->slot_bytes);
  double _Complex *o64   = (double _Complex *)(o32 + TT_MANY_COLS * TT_MANY_N);
  const size_t     cells = (size_t)TT_MANY_ROWS * TT_MANY_COLS;
  float _Complex  *g32   = (float _Complex *)malloc (cells * sizeof *g32);
  double _Complex *g64   = (double _Complex *)malloc (cells * sizeof *g64);
  float _Complex w[TT_MANY_ROWS];
  uint32_t st = 0x3746u ^ (uint32_t)(i + 1);
  for (size_t k = 0; k < cells; k++)
    {
      g32[k] = dp_cgauss (&st);
      g64[k] = (double _Complex)g32[k];
    }
  for (size_t k = 0; k < TT_MANY_ROWS; k++)
    w[k] = cexpf (0.01f * (float)(k * k) * I);
  dp_fft_state_t *f = dp_fft_create (TT_MANY_N, -1, 1);
  for (int r = 0; r < 16; r++)
    {
      /* columns: stride TT_MANY_COLS, len < n, weighted */
      (void)dp_fft_execute_many_cf32 (f, g32, TT_MANY_ROWS, TT_MANY_COLS,
                                      TT_MANY_COLS, 1, w, o32, 1, TT_MANY_N,
                                      TT_MANY_COLS * TT_MANY_N);
      /* rows: contiguous, len < n, unweighted, cf64 after cf32 */
      (void)dp_fft_execute_many_cf64 (f, g64, TT_MANY_COLS, TT_MANY_ROWS, 1,
                                      TT_MANY_COLS, NULL, o64, 1, TT_MANY_N,
                                      TT_MANY_ROWS * TT_MANY_N);
    }
  dp_fft_destroy (f);
  free (g32);
  free (g64);
}

/* A refused gather degrades, never fails (fft_core.c, gather_alloc): with
 * every request over 200 KB refused, a 4096-point plan cannot have its
 * 512 KB 16-wide gather or its 256 KB 8-wide one, takes a 4-wide one, and
 * still gives the bytes a 1-wide plan gives (unweighted, the gather is a copy,
 * so the width cannot change a bit). Without the injection (sanitizers,
 * another libc) the test says so and checks nothing. */
static void
test_many_tile_fallback (void)
{
#ifdef DP_ALLOC_INJECT
  enum
  {
    N    = 4096,
    LEN  = 300,
    COLS = 37
  };
  float _Complex *g   = malloc (sizeof (float _Complex) * LEN * COLS);
  float _Complex *ref = malloc (sizeof (float _Complex) * N * COLS);
  float _Complex *got = malloc (sizeof (float _Complex) * N * COLS);
  uint32_t        st  = 0x2805u;
  DP_CHECK (g && ref && got);
  if (!g || !ref || !got)
    return;
  for (size_t i = 0; i < (size_t)LEN * COLS; i++)
    g[i] = dp_cgauss (&st);

  dp_fft_state_t *one = dp_fft_create (N, -1, 1);
  dp_fft_state_t *cap = dp_fft_create (N, -1, 1);
  DP_CHECK (one && cap);
  if (!one || !cap)
    return;
  one->many_gather = 1;
  DP_CHECK (dp_fft_execute_many_cf32 (one, g, LEN, COLS, COLS, 1, NULL, ref, 1,
                                      N, (size_t)N * COLS)
            == (size_t)N * COLS);

  dp_alloc_fail_over = 200 * 1024;
  size_t r = dp_fft_execute_many_cf32 (cap, g, LEN, COLS, COLS, 1, NULL, got,
                                       1, N, (size_t)N * COLS);
  dp_alloc_fail_over = 0;
  DP_CHECK_MSG (r == (size_t)N * COLS, "a refused gather is not a refusal");
  DP_CHECK_MSG (cap->many_bytes == 4 * (size_t)N * sizeof (float _Complex),
                "the gather halved to the largest the allocator gave");
  DP_CHECK_MSG (memcmp (ref, got, sizeof (float _Complex) * N * COLS) == 0,
                "a degraded gather gives the 1-wide bytes");
  dp_fft_destroy (one);
  dp_fft_destroy (cap);
  free (g);
  free (ref);
  free (got);
#else
  printf ("test_many_tile_fallback: skipped (no allocator injection on "
          "this build)\n");
#endif
}

int
main (void)
{
  const size_t N = 16;

  /* ── lifecycle ──────────────────────────────────────────────────── */
  {
    dp_fft_state_t *obj = dp_fft_create (N, -1, 1);
    DP_CHECK (obj != NULL);
    DP_CHECK (obj->n == N);
    DP_CHECK (obj->sign == -1);
    DP_CHECK (obj->plan_f64 != NULL);
    DP_CHECK (obj->plan_f32 != NULL);
    dp_fft_reset (obj); /* no-op; must not crash */
    dp_fft_destroy (obj);
    dp_fft_destroy (NULL); /* must not crash */
    /* A length vendored pocketfft cannot size its plan for (its Bluestein
       count, up to 10n doubles, would wrap) is refused before the vendor
       code runs: ASan caught the wrapped request (#2958). */
    DP_CHECK (dp_fft_create (SIZE_MAX / 8, -1, 1) == NULL);
  }

  /* ── CF64 forward/inverse round-trip ────────────────────────────── */
  {
    dp_fft_state_t *fwd = dp_fft_create (N, -1, 1);
    dp_fft_state_t *inv = dp_fft_create (N, +1, 1);
    DP_CHECK (fwd != NULL && inv != NULL);

    double _Complex in[16], spec[16], rec[16];
    for (size_t i = 0; i < N; i++)
      in[i] = (double)(i + 1) + 0.0 * I;

    dp_fft_execute_cf64 (fwd, in, N, spec, N);
    dp_fft_execute_cf64 (inv, spec, N, rec, N);

    /* IDFT without normalisation: rec[k] == N * in[k] */
    for (size_t i = 0; i < N; i++)
      DP_CHECK (ceq64 (rec[i], (double)N * in[i]));

    dp_fft_destroy (fwd);
    dp_fft_destroy (inv);
  }

  /* ── CF32 forward/inverse round-trip ────────────────────────────── */
  {
    dp_fft_state_t *fwd = dp_fft_create (N, -1, 1);
    dp_fft_state_t *inv = dp_fft_create (N, +1, 1);
    DP_CHECK (fwd != NULL && inv != NULL);

    float _Complex in[16], spec[16], rec[16];
    for (size_t i = 0; i < N; i++)
      in[i] = (float)(i + 1) + 0.0f * I;

    dp_fft_execute_cf32 (fwd, in, N, spec, N);
    dp_fft_execute_cf32 (inv, spec, N, rec, N);

    for (size_t i = 0; i < N; i++)
      DP_CHECK (ceq32 (rec[i], (float)N * in[i]));

    dp_fft_destroy (fwd);
    dp_fft_destroy (inv);
  }

  /* ── DC tone: only bin 0 is non-zero ────────────────────────────── */
  {
    dp_fft_state_t *obj = dp_fft_create (N, -1, 1);
    double _Complex in[16], out[16];
    for (size_t i = 0; i < N; i++)
      in[i] = 1.0 + 0.0 * I;
    dp_fft_execute_cf64 (obj, in, N, out, N);

    /* bin 0 = N; all others = 0 */
    DP_CHECK (ceq64 (out[0], (double)N + 0.0 * I));
    for (size_t k = 1; k < N; k++)
      DP_CHECK (ceq64 (out[k], 0.0 + 0.0 * I));
    dp_fft_destroy (obj);
  }

  /* ── inplace CF64 matches out-of-place ──────────────────────────── */
  {
    dp_fft_state_t *obj = dp_fft_create (N, -1, 1);
    double _Complex in[16], out_oop[16], out_ip[16];
    for (size_t i = 0; i < N; i++)
      in[i] = (double)i - 7.5 + (double)i * I;

    dp_fft_execute_cf64 (obj, in, N, out_oop, N);
    dp_fft_execute_inplace_cf64 (obj, in, N, out_ip, N);

    for (size_t k = 0; k < N; k++)
      DP_CHECK (ceq64 (out_ip[k], out_oop[k]));
    dp_fft_destroy (obj);
  }

  /* ── inplace CF32 matches out-of-place ──────────────────────────── */
  {
    dp_fft_state_t *obj = dp_fft_create (N, -1, 1);
    float _Complex in[16], out_oop[16], out_ip[16];
    for (size_t i = 0; i < N; i++)
      in[i] = (float)i - 7.5f + (float)i * I;

    dp_fft_execute_cf32 (obj, in, N, out_oop, N);
    dp_fft_execute_inplace_cf32 (obj, in, N, out_ip, N);

    for (size_t k = 0; k < N; k++)
      DP_CHECK (ceq32 (out_ip[k], out_oop[k]));
    dp_fft_destroy (obj);
  }

  /* ── max_out always returns n ────────────────────────────────────── */
  {
    dp_fft_state_t *obj = dp_fft_create (N, -1, 1);
    DP_CHECK (dp_fft_execute_cf64_max_out (obj) == N);
    DP_CHECK (dp_fft_execute_cf32_max_out (obj) == N);
    DP_CHECK (dp_fft_execute_inplace_cf64_max_out (obj) == N);
    DP_CHECK (dp_fft_execute_inplace_cf32_max_out (obj) == N);
    dp_fft_destroy (obj);
  }

  /* ── short out: prefix of the full transform, nothing past max_out ──
   * The plan is fixed at n and writes all n bins, so a short buffer is
   * served from scratch and truncated -- see fft_core.c.  The canary
   * proves the tail is never touched. */
  {
    dp_fft_state_t *obj = dp_fft_create (N, -1, 1);
    double _Complex in[16], full[16], part[16];
    float _Complex in32[16], full32[16], part32[16];
    for (size_t i = 0; i < N; i++)
      {
        in[i]   = (double)(i % 7) - 3.0 + (double)(i % 5) * I;
        in32[i] = (float)(i % 7) - 3.0f + (float)(i % 5) * I;
      }
    const double _Complex CANARY  = -12345.0 - 6789.0 * I;
    const float _Complex CANARY32 = -12345.0f - 6789.0f * I;
    const size_t K                = 4;

    dp_fft_execute_cf64 (obj, in, N, full, N);
    for (size_t k = 0; k < N; k++)
      part[k] = CANARY;
    DP_CHECK (dp_fft_execute_cf64 (obj, in, N, part, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq64 (part[k], full[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq64 (part[k], CANARY));

    dp_fft_execute_inplace_cf64 (obj, in, N, full, N);
    for (size_t k = 0; k < N; k++)
      part[k] = CANARY;
    DP_CHECK (dp_fft_execute_inplace_cf64 (obj, in, N, part, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq64 (part[k], full[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq64 (part[k], CANARY));

    dp_fft_execute_cf32 (obj, in32, N, full32, N);
    for (size_t k = 0; k < N; k++)
      part32[k] = CANARY32;
    DP_CHECK (dp_fft_execute_cf32 (obj, in32, N, part32, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq32 (part32[k], full32[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq32 (part32[k], CANARY32));

    dp_fft_execute_inplace_cf32 (obj, in32, N, full32, N);
    for (size_t k = 0; k < N; k++)
      part32[k] = CANARY32;
    DP_CHECK (dp_fft_execute_inplace_cf32 (obj, in32, N, part32, K) == K);
    for (size_t k = 0; k < K; k++)
      DP_CHECK (ceq32 (part32[k], full32[k]));
    for (size_t k = K; k < N; k++)
      DP_CHECK (ceq32 (part32[k], CANARY32));

    /* max_out == 0 writes nothing at all. */
    for (size_t k = 0; k < N; k++)
      part[k] = CANARY;
    DP_CHECK (dp_fft_execute_cf64 (obj, in, N, part, 0) == 0);
    for (size_t k = 0; k < N; k++)
      DP_CHECK (ceq64 (part[k], CANARY));

    dp_fft_destroy (obj);
  }

  /* ── n_in must equal n: any other length is REFUSED (#1925) ──────────
   * The plan reads state->n samples whatever n_in was, so a shorter array
   * was a heap over-read and a longer one silently truncated. Each call
   * below hands over a heap array of EXACTLY the wrong length -- under ASan
   * a regression is a report, not a lucky read -- and an out buffer
   * pre-filled with a canary, which a refusal must leave alone. */
  {
    const size_t    bad[] = { 0, 1, N - 1, N + 1, 2 * N };
    dp_fft_state_t *obj   = dp_fft_create (N, -1, 1);
    DP_CHECK (obj != NULL);
    for (size_t k = 0; k < sizeof bad / sizeof *bad; k++)
      {
        const size_t     m  = bad[k];
        float _Complex  *in = (float _Complex *)calloc (m ? m : 1, sizeof *in);
        double _Complex *in64
            = (double _Complex *)calloc (m ? m : 1, sizeof *in64);
        int16_t *in16 = (int16_t *)calloc (2 * (m ? m : 1), sizeof *in16);
        int8_t  *in8  = (int8_t *)calloc (2 * (m ? m : 1), sizeof *in8);
        float _Complex out[2 * 16 + 1];
        double _Complex out64[2 * 16 + 1];
        for (size_t i = 0; i < 2 * N + 1; i++)
          out[i] = out64[i] = CMPLXF (-7.0f, -7.0f);
        DP_CHECK (dp_fft_execute_cf32 (obj, in, m, out, N) == SIZE_MAX);
        DP_CHECK (dp_fft_execute_cf64 (obj, in64, m, out64, N) == SIZE_MAX);
        DP_CHECK (dp_fft_execute_inplace_cf32 (obj, in, m, out, N)
                  == SIZE_MAX);
        DP_CHECK (dp_fft_execute_inplace_cf64 (obj, in64, m, out64, N)
                  == SIZE_MAX);
        DP_CHECK (dp_fft_execute_ci16 (obj, in16, m, out) == SIZE_MAX);
        DP_CHECK (dp_fft_execute_ci8 (obj, in8, m, out) == SIZE_MAX);
        int untouched = 1;
        for (size_t i = 0; i < 2 * N + 1; i++)
          untouched &= crealf (out[i]) == -7.0f && creal (out64[i]) == -7.0;
        DP_CHECK (untouched);
        free (in);
        free (in64);
        free (in16);
        free (in8);
      }
    /* and the right length still works, on the same object */
    float _Complex x[16], y[16];
    for (size_t i = 0; i < N; i++)
      x[i] = (i == 0) ? 1.0f : 0.0f;
    DP_CHECK (dp_fft_execute_cf32 (obj, x, N, y, N) == N);
    DP_CHECK (dp_nearf (crealf (y[3]), 1.0f, 1e-6f));
    dp_fft_destroy (obj);
  }

  /* dp_fft_smooth_floor(): against the 7-smooth numbers built from their
     definition, 2^a 3^b 5^c 7^d, not by the function's own divide-out
     walk. */
  {
    enum
    {
      LIM = 4096
    };
    static unsigned char is_smooth[LIM + 1];
    for (size_t p2 = 1; p2 <= LIM; p2 *= 2)
      for (size_t p3 = p2; p3 <= LIM; p3 *= 3)
        for (size_t p5 = p3; p5 <= LIM; p5 *= 5)
          for (size_t p7 = p5; p7 <= LIM; p7 *= 7)
            is_smooth[p7] = 1;
    size_t expect = 0, bad = 0;
    for (size_t n = 0; n <= LIM; n++)
      {
        if (is_smooth[n])
          expect = n;
        bad += dp_fft_smooth_floor (n) != expect;
      }
    DP_CHECK (bad == 0);
    /* The design point that motivated it (doppler#2457). */
    DP_CHECK (dp_fft_smooth_floor (94) == 90);
  }

  /* dp_fft_pad_spectrum: a sequence's spectrum padded k-fold and inverted
     gives the sequence back at every k-th output, exactly (unnormalised
     inverses, so both are n times it), and m == n is a copy. Even and odd
     n: the even one has a Nyquist bin, split between +n/2 and -n/2. The
     split changes nothing ON the grid (both halves land on the same
     value there); BETWEEN points it is what keeps a real sequence's
     interpolation real, so the input is real and every output's imaginary
     part is checked. Sabotage, each red: keep the whole Nyquist bin at
     +n/2 (the even row's imaginary parts), shift the high half by
     m - n - 1 (both rows). */
  {
    const size_t ns[2] = { 6, 7 };
    for (int t = 0; t < 2; t++)
      {
        const size_t n = ns[t], m = 3 * n;
        float _Complex x[7], X[7], Q[21], y[21];
        dp_fft_state_t *f = dp_fft_create (n, -1, 1);
        dp_fft_state_t *g = dp_fft_create (m, +1, 1);
        DP_REQUIRE (f && g);
        for (size_t k = 0; k < n; k++)
          x[k] = (float)(3 * k * k % 7) - 2.5f; /* X[n/2] = -3 at n = 6 */
        dp_fft_execute_cf32 (f, x, n, X, n);
        if (n % 2 == 0)
          DP_REQUIRE (cabsf (X[n / 2]) > 1.0f); /* the split has work */
        dp_fft_pad_spectrum (X, n, Q, m);
        dp_fft_execute_cf32 (g, Q, m, y, m);
        double err = 0.0;
        for (size_t k = 0; k < n; k++)
          err = fmax (err, cabs (y[3 * k] - (float)n * x[k]));
        DP_CHECK (err < 1e-4);
        double im = 0.0;
        for (size_t k = 0; k < m; k++)
          im = fmax (im, fabs (cimagf (y[k])));
        DP_CHECK (im < 1e-4);
        dp_fft_pad_spectrum (X, n, Q, n);
        DP_CHECK (memcmp (Q, X, n * sizeof *X) == 0);
        dp_fft_destroy (f);
        dp_fft_destroy (g);
      }
    /* Outside the domain -- no bins, or no room -- nothing is written:
       n == 0 used to split a Nyquist bin at q[m], past the end. */
    float _Complex in[4] = { 1, 2, 3, 4 }, out[4];
    for (size_t k = 0; k < 4; k++)
      out[k] = 7.0f;
    dp_fft_pad_spectrum (in, 0, out, 2);
    dp_fft_pad_spectrum (in, 4, out, 2);
    int untouched = 1;
    for (size_t k = 0; k < 4; k++)
      untouched &= out[k] == 7.0f;
    DP_CHECK_MSG (untouched, "a pad outside its domain writes nothing");
  }

  /* ── execute_many ─────────────────────────────────────────────── */
  many_fill ();
  test_many (0);
  test_many (1); /* one sequence a gather: the plain per-sequence path */
  test_many (DP_FFT_MANY_GATHER);
  test_many_shrinking_len ();
  test_many_refusals ();
  test_many_tile_fallback ();

  printf ("execute_many: worst error %.3f u sum|x w| (bound %.1f)\n",
          many_worst, MANY_TOL);

  /* ── separate instances on separate threads ─────────────────────── */
  DP_CHECK_MSG (dp_thread_test_mismatches (8, tt_fft_body, NULL, TT_SLOT, 4)
                    == 0,
                "8 FFT instances on 4 threads give the serial bytes");
  DP_CHECK_MSG (
      dp_thread_test_mismatches (8, tt_many_body, NULL, TT_MANY_SLOT, 4) == 0,
      "8 execute_many instances on 4 threads give the serial "
      "bytes");

  DP_TEST_END ("test_fft_core");
}

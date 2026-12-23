#include "doppler/arith/arith_core.h"
#include "doppler/dp_complex.h"
#include "doppler/fft/fft_core.h"
#include "doppler/fft/fft_private.h"
#include "doppler/pocketfft/pocketfft_private.h"
#include "dp_alloc_inject_test.h"
/* What CMake registered has to be what this build is, or the refusals would
   be skipped where they can run. */
#if defined(DP_ALLOC_INJECT) != DP_EXPECT_ALLOC_INJECT
#error "DP_EXPECT_ALLOC_INJECT: set by native/src/fft/CMakeLists.txt"
#endif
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
 * Each case runs dp_fft_execute_many_*() and, independently, the exact
 * transform: gather sequence k at the stated strides, weight it exactly,
 * and take its n-point DFT in R -- double for CF32, whose u it beats by
 * 2^29, and long double for CF64.  Each bin must be within the header's
 * bound, B(n) u sum_j |x_j w_j|, B from n's radices (dp_fft_bound(), the
 * formula fft_core.h states and docs/design/fft-many-simd.md derives).
 * The same sequence, weighted and rounded once to T, also goes through
 * dp_fft_execute_* on its own and is held to the same bound: one contract
 * for the batched path (the float lanes, or one at a time), the single
 * path (pffft, or pocketfft in double), CF32 and CF64.  The reference's
 * own error, (len + 4) u_R sum_j |x_j w_j| at most, is added as slack
 * rather than assumed away: on the UCRT long double is double.
 *
 * B is a worst case, tens of times what any input here reaches, so on its
 * own it would let a real defect through.  MANY_PIN is the measured
 * margin, a regression check and not the contract: the worst ratio seen on
 * these cases is 4.08, CF64 at the Bluestein length 1021; at the radix
 * lengths it is 3.07, pffft's single transform at n = 48 (also the batched
 * path there when there are no lanes), and the float lanes reach 2.5.  Each
 * item 8 sabotage (a wrong twiddle sign, a swapped lane, a twiddle table read
 * one place off) errs by 1.2e7 to 2.7e7 u, past B as well as the pin. many_tab
 * keeps the worst ratio per path and length beside its B, and prints it.  The
 * ratio is in each type's own u.  Where sum_j |x_j w_j| is 0 the exact
 * transform is 0: any error there is infinitely many u.  A NaN fails both (it
 * compares false) and stays the recorded worst once seen, so the printed
 * figure cannot read as a pass beside a failure. */
#define MANY_PIN 6.0
static double many_worst;

/* The worst ratio and share of B, per (type, n), for the printed table. */
static struct
{
  const char *suf;
  size_t      n;
  double      worst, bound;
} many_tab[24];
static size_t many_ntab;
static void
many_note (const char *suf, size_t n, double r, double bound)
{
  size_t i = 0;
  while (i < many_ntab
         && !(many_tab[i].n == n && !strcmp (many_tab[i].suf, suf)))
    i++;
  if (i == many_ntab)
    {
      if (many_ntab == sizeof many_tab / sizeof *many_tab)
        return;
      many_tab[i].suf   = suf;
      many_tab[i].n     = n;
      many_tab[i].worst = 0;
      many_tab[i].bound = bound;
      many_ntab++;
    }
  if (!isnan (many_tab[i].worst) && !(r <= many_tab[i].worst))
    many_tab[i].worst = r;
  if (!isnan (many_worst) && !(r <= many_worst))
    many_worst = r;
}

#define MANY_CASE_DEFINE(SUF, T, RE, IM, EXEC, U, R, R_EPS)                   \
  static int many_case_##SUF (dp_fft_state_t *f, const T *base, size_t len,   \
                              size_t count, ptrdiff_t is, ptrdiff_t id,       \
                              const T *w, ptrdiff_t os, ptrdiff_t od,         \
                              size_t out_elems, ptrdiff_t out_off)            \
  {                                                                           \
    const size_t n   = f->n;                                                  \
    T           *out = (T *)calloc (out_elems, sizeof (T));                   \
    T           *seq = (T *)calloc (n, sizeof (T));                           \
    T           *one = (T *)calloc (n, sizeof (T));                           \
    R           *xr  = (R *)calloc (len, sizeof (R));                         \
    R           *xi  = (R *)calloc (len, sizeof (R));                         \
    R           *cs  = (R *)calloc (2 * n, sizeof (R));                       \
    size_t       got = dp_fft_execute_many_##SUF (                            \
        f, base, len, count, is, id, w, out + out_off, os, od, count * n);    \
    const double bound = dp_fft_bound (n);                                    \
    int          ok    = got == count * n;                                    \
    for (size_t m = 0; m < n; m++)                                            \
      {                                                                       \
        long double a = -2.0L * 3.141592653589793238462643383279503L          \
                        * (long double)m / (long double)n;                    \
        cs[2 * m]     = (R)cosl (a);                                          \
        cs[2 * m + 1] = (R)sinl (a);                                          \
      }                                                                       \
    for (size_t k = 0; ok && k < count; k++)                                  \
      {                                                                       \
        long double l1 = 0;                                                   \
        memset (seq, 0, n * sizeof (T));                                      \
        for (size_t j = 0; j < len; j++)                                      \
          {                                                                   \
            T           x  = base[(ptrdiff_t)k * id + (ptrdiff_t)j * is];     \
            long double ar = RE (x), ai = IM (x);                             \
            long double wr = w ? RE (w[j]) : 1.0L;                            \
            long double wi = w ? IM (w[j]) : 0.0L;                            \
            xr[j]          = (R)(ar * wr - ai * wi);                          \
            xi[j]          = (R)(ar * wi + ai * wr);                          \
            seq[j]         = (T)(xr[j] + xi[j] * I);                          \
            l1 += sqrtl ((long double)xr[j] * xr[j]                           \
                         + (long double)xi[j] * xi[j]);                       \
          }                                                                   \
        EXEC (f, seq, n, one, n);                                             \
        const double slack                                                    \
            = (double)((long double)(len + 4) * ((R_EPS) / 2) / (U));         \
        for (size_t b = 0; b < n; b++)                                        \
          {                                                                   \
            R er = 0, ei = 0;                                                 \
            for (size_t j = 0; j < len; j++)                                  \
              {                                                               \
                const size_t m = (b * j) % n;                                 \
                er += xr[j] * cs[2 * m] - xi[j] * cs[2 * m + 1];              \
                ei += xr[j] * cs[2 * m + 1] + xi[j] * cs[2 * m];              \
              }                                                               \
            T ys[2] = { out[out_off + (ptrdiff_t)k * od + (ptrdiff_t)b * os], \
                        one[b] };                                             \
            for (int v = 0; v < 2; v++)                                       \
              {                                                               \
                long double dr = (long double)RE (ys[v]) - er;                \
                long double di = (long double)IM (ys[v]) - ei;                \
                double      e  = (double)sqrtl (dr * dr + di * di);           \
                double      r  = l1 > 0 ? e / (double)((U) * l1)              \
                                        : (e == 0 ? 0.0 : INFINITY);          \
                many_note (v ? #SUF " one" : #SUF " many", n, r, bound);      \
                ok &= r <= bound + slack;                                     \
                ok &= r <= MANY_PIN + slack;                                  \
              }                                                               \
          }                                                                   \
      }                                                                       \
    free (out);                                                               \
    free (seq);                                                               \
    free (one);                                                               \
    free (xr);                                                                \
    free (xi);                                                                \
    free (cs);                                                                \
    return ok;                                                                \
  }
MANY_CASE_DEFINE (cf32, float _Complex, crealf, cimagf, dp_fft_execute_cf32,
                  0x1p-24, double, DBL_EPSILON)
MANY_CASE_DEFINE (cf64, double _Complex, creal, cimag, dp_fft_execute_cf64,
                  0x1p-53, long double, LDBL_EPSILON)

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
      /* len == n, contiguous, no weights: the direct path, where the grid    \
         holds three whole sequences */                                       \
      if (3 * n <= MANY_R * MANY_C)                                           \
        DP_CHECK_MSG (many_case_##SUF (f, (G), n, 3, 1, (ptrdiff_t)n, NULL,   \
                                       1, (ptrdiff_t)n, 3 * n, 0),            \
                      #SUF " len == n direct");                               \
      if (3 * n <= MANY_R * MANY_C)                                           \
        DP_CHECK_MSG (many_case_##SUF (f, (G), n, 3, 1, (ptrdiff_t)n, NULL,   \
                                       3, 1, 3 * n, 0),                       \
                      #SUF " len == n direct, strided out");                  \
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
  /* the slow-time 90 and #3047's 2046 = 2 3 11 31: the lanes' generic
     pass, and the lengths item 8 exists for */
  MANY_SWEEP (cf32, many_g32, many_w32, 90);
  MANY_SWEEP (cf32, many_g32, many_w32, 2046);
  /* a prime pocketfft runs by Bluestein: no lane plan, one at a time; B is
     derived for the radix passes, and here it is held as measured.  Once,
     not at every gather width: CF64's reference is long double, which is
     software on aarch64. */
  if (tile_override == 0)
    {
      MANY_SWEEP (cf32, many_g32, many_w32, 1021);
      MANY_SWEEP (cf64, many_g64, many_w64, 1021);
    }
}

/* A CF64 batch runs its sequences in pairs and dp_fft_execute_cf64() runs
   one, so their last bits may differ (#3768).  Every figure here is in
   u sum_j |x_j w_j|.  Two checks, as above: the header's guarantee, 2 B(n)
   with B computed for each length, and MANY_DIFF_PIN, tighter at every
   length (2 B is 48 at the least), a regression check.  Both are the
   triangle inequality, |batch - one| <= |batch - exact| + |one - exact|:
   B bounds each term for the first, MANY_PIN for the second.  Three sequences:
   a pair, and an odd last one.  13, 17 and 97 run the odd generic pass alone.
   The control sits just past the pin: one lane's imaginary part, 16 u sum_j
   |x_j w_j| high, must fail. */
#define MANY_DIFF_PIN (2 * MANY_PIN)
#define MANY_DIFF_CONTROL 16.0
static int
test_many_cf64_against_one (void)
{
  static const size_t ns[]
      = { 8, 13, 16, 17, 40, 64, 90, 97, 128, 800, 1021, 1024, 2046, 4096 };
  enum
  {
    COUNT = 3,
    MAX_N = 4096
  };
  double _Complex *x   = malloc (sizeof *x * COUNT * MAX_N);
  double _Complex *y   = malloc (sizeof *y * COUNT * MAX_N);
  double _Complex *w   = malloc (sizeof *w * MAX_N);
  double _Complex *seq = malloc (sizeof *seq * MAX_N);
  double _Complex *one = malloc (sizeof *one * COUNT * MAX_N);
  uint32_t         st  = 0x3768u;
  DP_REQUIRE (x && y && w && seq && one);
  for (size_t i = 0; i < COUNT * MAX_N; i++)
    x[i] = dp_cgauss (&st) / 3.0;
  for (size_t j = 0; j < MAX_N; j++)
    w[j] = dp_cgauss (&st) / 3.0;
  for (size_t i = 0; i < 2 * (sizeof ns / sizeof *ns); i++)
    {
      const size_t    n        = ns[i / 2];
      const int       weighted = i % 2;
      const size_t    len      = weighted ? n * 3 / 4 : n;
      dp_fft_state_t *f        = dp_fft_create (n, -1, 1);
      double          worst = 0, control = INFINITY, l1[COUNT];
      DP_REQUIRE (f != NULL);
      DP_CHECK (dp_fft_execute_many_cf64 (f, x, len, COUNT, 1, (ptrdiff_t)len,
                                          weighted ? w : NULL, y, 1,
                                          (ptrdiff_t)n, COUNT * n)
                == COUNT * n);
      for (size_t k = 0; k < COUNT; k++)
        {
          memset (seq, 0, n * sizeof *seq);
          memcpy (seq, x + k * len, len * sizeof *seq);
          if (weighted)
            dp_cmul_cf64 (seq, len, w, len, seq);
          l1[k] = 0;
          for (size_t j = 0; j < len; j++)
            l1[k] += cabs (seq[j]);
          dp_fft_execute_cf64 (f, seq, n, one + k * n, n);
        }
      for (size_t k = 0; k < COUNT; k++)
        {
          const double u = 0x1p-53 * l1[k];
          for (size_t b = 0; b < n; b++)
            {
              const double _Complex d = y[k * n + b] - one[k * n + b];
              worst                   = fmax (worst, cabs (d) / u);
              control
                  = fmin (control, cabs (d + MANY_DIFF_CONTROL * u * I) / u);
            }
        }
      printf ("  cf64 batch against one, n %5zu%s: %.3f u sum|x w| "
              "(2 B = %.0f, pin %.1f)\n",
              n, weighted ? " weighted" : "", worst, 2 * dp_fft_bound (n),
              MANY_DIFF_PIN);
      DP_CHECK_MSG (worst <= 2 * dp_fft_bound (n),
                    "a CF64 batch is within 2 B(n) of execute_cf64");
      DP_CHECK_MSG (worst <= MANY_DIFF_PIN, "and within twice the pin");
      DP_CHECK_MSG (control > MANY_DIFF_PIN,
                    "control: a lane 16 u high is not");
      dp_fft_destroy (f);
    }
  free (x);
  free (y);
  free (w);
  free (seq);
  free (one);
  return 0;
}

/* The bound's second term, B(n) 2 n m: what underflow can cost, m the
   smallest normal number.  Samples are whole numbers of a unit 2^e, with e
   from the bottom of the subnormals up to where the first term rules again;
   the weighted rows have normal samples and weights whose products are the
   ones that underflow.  This binary may flush subnormals to zero, so they
   are built and read back by their bits, and the reference runs in units of
   2^e, where nothing is small.  The control: B(n) u sum_j |x_j w_j| alone,
   the bound without the term, must fail somewhere. */
#define TINY_DEFINE(SUF, T, F, UINT, MANT, EMIN, BIAS_MASK, U)                \
  /* k 2^e, |k| < 2^20, as bits: normal or subnormal, never rounded. */       \
  static F tiny_make_##SUF (int64_t k, int e)                                 \
  {                                                                           \
    UINT a = (UINT)(k < 0 ? -k : k), bits = 0;                                \
    F    v;                                                                   \
    int  top = -1;                                                            \
    for (UINT t = a; t; t >>= 1)                                              \
      top++;                                                                  \
    if (a && e + top >= (EMIN))                                               \
      bits = (UINT)((UINT)(e + top - (EMIN) + 1) << (MANT))                   \
             | (UINT)((a << ((MANT) - top)) & (((UINT)1 << (MANT)) - 1));     \
    else if (a)                                                               \
      bits = a << (e - ((EMIN) - (MANT)));                                    \
    if (k < 0)                                                                \
      bits |= (UINT)1 << (8 * sizeof (F) - 1);                                \
    memcpy (&v, &bits, sizeof v);                                             \
    return v;                                                                 \
  }                                                                           \
  /* v / 2^e, read from the bits. */                                          \
  static double tiny_read_##SUF (F v, int e)                                  \
  {                                                                           \
    UINT bits;                                                                \
    memcpy (&bits, &v, sizeof bits);                                          \
    const int    ex = (int)((bits >> (MANT)) & (BIAS_MASK));                  \
    const UINT   fr = bits & (((UINT)1 << (MANT)) - 1);                       \
    const double m  = (double)(ex ? fr | ((UINT)1 << (MANT)) : fr);           \
    const double r  = ldexp (m, (ex ? ex : 1) - 1 + (EMIN) - (MANT) - e);     \
    return bits >> (8 * sizeof (F) - 1) ? -r : r;                             \
  }                                                                           \
  static double tiny_case_##SUF (size_t n, int e, int weighted,               \
                                 double *without)                             \
  {                                                                           \
    enum                                                                      \
    {                                                                         \
      COUNT = 5,                                                              \
      MAX_N = 1024                                                            \
    };                                                                        \
    static T x[COUNT * MAX_N], w[MAX_N], y[COUNT * MAX_N];                    \
    static double _Complex p[MAX_N], cs[MAX_N];                               \
    uint32_t        st    = 0x7137u;                                          \
    double          worst = 0;                                                \
    dp_fft_state_t *f     = dp_fft_create (n, -1, 1);                         \
    /* weights of 2^we times up to 2^8, samples of 2^(e - we) */              \
    const int we = weighted ? (EMIN) / 2 : 0;                                 \
    int64_t   xi[2 * MAX_N * COUNT], wi[2 * MAX_N];                           \
    if (!f || n > MAX_N)                                                      \
      return INFINITY;                                                        \
    for (size_t i = 0; i < 2 * n * COUNT; i++)                                \
      xi[i] = (int64_t)(dp_xs32 (&st) % 4095) - 2047;                         \
    for (size_t i = 0; i < 2 * n; i++)                                        \
      wi[i] = weighted ? (int64_t)(dp_xs32 (&st) % 511) - 255 : !(i & 1);     \
    for (size_t i = 0; i < n * COUNT; i++)                                    \
      {                                                                       \
        F c[2] = { tiny_make_##SUF (xi[2 * i], e - we),                       \
                   tiny_make_##SUF (xi[2 * i + 1], e - we) };                 \
        memcpy (&x[i], c, sizeof c);                                          \
      }                                                                       \
    for (size_t j = 0; j < n; j++)                                            \
      {                                                                       \
        F c[2] = { tiny_make_##SUF (wi[2 * j], we),                           \
                   tiny_make_##SUF (wi[2 * j + 1], we) };                     \
        memcpy (&w[j], c, sizeof c);                                          \
        const double a = -2 * 3.14159265358979323846 * (double)j / (double)n; \
        cs[j]          = cos (a) + I * sin (a);                               \
      }                                                                       \
    if (dp_fft_execute_many_##SUF (f, x, n, COUNT, 1, (ptrdiff_t)n,           \
                                   weighted ? w : NULL, y, 1, (ptrdiff_t)n,   \
                                   COUNT * n)                                 \
        != COUNT * n)                                                         \
      worst = INFINITY;                                                       \
    for (size_t k = 0; k < COUNT; k++)                                        \
      {                                                                       \
        double l1 = 0;                                                        \
        for (size_t j = 0; j < n; j++)                                        \
          {                                                                   \
            const int64_t *a = xi + 2 * (k * n + j), *b = wi + 2 * j;         \
            p[j] = (double)(a[0] * b[0] - a[1] * b[1])                        \
                   + I * (double)(a[0] * b[1] + a[1] * b[0]);                 \
            l1 += cabs (p[j]);                                                \
          }                                                                   \
        /* the reference's own error, double on doubles, is the slack */      \
        const double B     = dp_fft_bound (n);                                \
        const double slack = (double)(n + 4) * 0x1p-53 * l1;                  \
        const double first = B * (U) * l1;                                    \
        const double full                                                     \
            = first + B * 2 * (double)n * ldexp (1, (EMIN) - e);              \
        for (size_t b = 0; b < n; b++)                                        \
          {                                                                   \
            double _Complex r = 0;                                            \
            F c[2];                                                           \
            for (size_t j = 0; j < n; j++)                                    \
              r += p[j] * cs[b * j % n];                                      \
            memcpy (c, &y[k * n + b], sizeof c);                              \
            const double err = hypot (tiny_read_##SUF (c[0], e) - creal (r),  \
                                      tiny_read_##SUF (c[1], e) - cimag (r)); \
            worst            = fmax (worst, err / (full + slack));            \
            *without         = fmax (*without, err / (first + slack));        \
          }                                                                   \
      }                                                                       \
    dp_fft_destroy (f);                                                       \
    return worst;                                                             \
  }
TINY_DEFINE (cf32, float _Complex, float, uint32_t, 23, -126, 0xff, 0x1p-24)
TINY_DEFINE (cf64, double _Complex, double, uint64_t, 52, -1022, 0x7ff,
             0x1p-53)

static void
test_many_underflow (void)
{
  static const size_t ns[] = { 13, 40, 48, 90, 128, 1024 };
  /* above the smallest subnormal: into it, across the smallest normal, and
     past where the second term matters */
  static const int up32[] = { 0, 8, 16, 23, 40, 70 };
  static const int up64[] = { 0, 20, 40, 52, 80, 160 };
  double           w32 = 0, w64 = 0, no32 = 0, no64 = 0;
  for (size_t i = 0; i < sizeof ns / sizeof *ns; i++)
    for (size_t j = 0; j < sizeof up32 / sizeof *up32; j++)
      for (int weighted = 0; weighted < 2; weighted++)
        {
          w32 = fmax (w32,
                      tiny_case_cf32 (ns[i], -149 + up32[j], weighted, &no32));
          w64 = fmax (
              w64, tiny_case_cf64 (ns[i], -1074 + up64[j], weighted, &no64));
        }
  printf ("  underflow: worst share of B(n) (u sum|x w| + 2 n m) is %.2g "
          "CF32, %.2g CF64; of B(n) u sum|x w| alone, %.2g and %.2g\n",
          w32, w64, no32, no64);
  DP_CHECK_MSG (w32 <= 1, "CF32 is within the bound where it underflows");
  DP_CHECK_MSG (w64 <= 1, "CF64 is within the bound where it underflows");
  DP_CHECK_MSG (no32 > 1, "control: CF32 is not, without the 2 n m");
  DP_CHECK_MSG (no64 > 1, "control: CF64 is not, without the 2 n m");
}

/* How many pairs a CF64 batch gathers, on both sides of the byte limit, and
   that the scratch is sized to them.  The limit is passed in, so this holds
   on every target; the last rows are the shipped one. */
static int
test_many_width_cf64 (void)
{
  const size_t G = DP_FFT_MANY_GATHER, L = 64 * 1024;
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (512, 512, 512, G, L) == 4,
                "eight columns that just fit the limit are gathered");
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (513, 513, 513, G, L) == 2,
                "and half as many where eight would pass it");
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (65536, 8, 8, G, L) == 2,
                "halved once, however long");
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (65536, 8, 8, G, SIZE_MAX) == 4,
                "no limit, never halved");
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (16, 1, 1, G, L) == 1,
                "contiguous sequences go a pair at a time");
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (16, 1, 3, G, L) == 4
                    && dp__fft_many_pairs_cf64 (16, 3, 1, G, L) == 4,
                "strided on one side is strided");
  DP_CHECK_MSG (dp__fft_many_pairs_cf64 (4096, 8, 8, 2 * G, L) == 4
                    && dp__fft_many_pairs_cf64 (4096, 8, 8, 8, L) == 2
                    && dp__fft_many_pairs_cf64 (4096, 8, 8, 1, L) == 1,
                "a width a bench sets is not limited");
#if defined(__aarch64__) || defined(_M_ARM64)
  const size_t past = 2;
#else
  const size_t past = 4;
#endif
  DP_CHECK_MSG (
      dp__fft_many_pairs_cf64 (512, 8, 8, G, DP_FFT_MANY_GATHER64_BYTES) == 4,
      "as shipped: eight columns at 512 points");
  DP_CHECK_MSG (
      dp__fft_many_pairs_cf64 (513, 8, 8, G, DP_FFT_MANY_GATHER64_BYTES)
          == past,
      "as shipped: four past it on aarch64, eight elsewhere");

  enum
  {
    N = 1024,
    C = 8
  };
  double _Complex *x = calloc (N * C, sizeof *x);
  double _Complex *y = calloc (N * C, sizeof *y);
  dp_fft_state_t  *f = dp_fft_create (N, -1, 1);
  DP_REQUIRE (x && y && f);
  if (DP_EXPECT_LANES)
    {
      const size_t one = N * sizeof *x;
      DP_CHECK (
          dp_fft_execute_many_cf64 (f, x, N, C, 1, N, NULL, y, 1, N, N * C)
          == N * C);
      DP_CHECK_MSG (f->many_bytes == 2 * one && !f->many_out,
                    "a contiguous CF64 batch holds one pair, no more");
      DP_CHECK (
          dp_fft_execute_many_cf64 (f, x, N, C, C, 1, NULL, y, C, 1, N * C)
          == N * C);
      DP_CHECK_MSG (f->many_bytes == 2 * past * one && !f->many_out,
                    "a strided one the pairs it gathers, and no scatter");
    }
  dp_fft_destroy (f);
  free (x);
  free (y);
  return 0;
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

/* Adjacent sequences, columns of a row-major grid, are gathered by a path of
   their own (gather_adjacent_* in fft_core.c), which may change the cost and
   not a byte.  Each column is held, as bytes, to a batch of that column
   alone.  Every count to 18, past the gather width of
   16, and every len, even and odd, reach each tail.  The samples start one
   float off a 16-byte boundary, as a caller's may, and the rows are wider
   than the batch: the columns beside it must stay as they were. */
#define ADJ_N 48
#define ADJ_C 23
#define MANY_ADJACENT_DEFINE(SUF, T, SCALAR)                                  \
  static int many_adjacent_##SUF (const T *grid, size_t gather)               \
  {                                                                           \
    static SCALAR raw[2 * ADJ_N * ADJ_C + 1], res[2 * ADJ_N * ADJ_C + 1];     \
    T            *in = (T *)(raw + 1), *out = (T *)(res + 1);                 \
    T             col[ADJ_N], want[ADJ_N];                                    \
    int           bad = 0;                                                    \
    memcpy (in, grid, ADJ_N * ADJ_C * sizeof (T));                            \
    dp_fft_state_t *f = dp_fft_create (ADJ_N, -1, 1);                         \
    if (!f)                                                                   \
      return 1;                                                               \
    if (gather)                                                               \
      f->many_gather = gather;                                                \
    for (size_t count = 1; count <= 18; count++)                              \
      for (size_t len = 1; len <= ADJ_N; len++)                               \
        {                                                                     \
          for (size_t i = 0; i < ADJ_N * ADJ_C; i++)                          \
            out[i] = 7;                                                       \
          bad += dp_fft_execute_many_##SUF (f, in, len, count, ADJ_C, 1,      \
                                            NULL, out, ADJ_C, 1,              \
                                            ADJ_N * count)                    \
                 != ADJ_N * count;                                            \
          for (size_t k = 0; k < ADJ_C; k++)                                  \
            {                                                                 \
              for (size_t j = 0; j < ADJ_N; j++)                              \
                {                                                             \
                  col[j]  = j < len ? in[j * ADJ_C + k] : 0;                  \
                  want[j] = 7;                                                \
                }                                                             \
              if (k < count)                                                  \
                dp_fft_execute_many_##SUF (f, col, ADJ_N, 1, 1, 1, NULL,      \
                                           want, 1, 1, ADJ_N);                \
              for (size_t b = 0; b < ADJ_N; b++)                              \
                bad += memcmp (&want[b], &out[b * ADJ_C + k], sizeof (T))     \
                       != 0;                                                  \
            }                                                                 \
        }                                                                     \
    dp_fft_destroy (f);                                                       \
    return bad;                                                               \
  }
MANY_ADJACENT_DEFINE (cf32, float _Complex, float)
MANY_ADJACENT_DEFINE (cf64, double _Complex, double)

/* A few packed columns (in_stride equal to the count) run one at a time
 * up to the plan's many_alone (DP_FFT_MANY_ALONE): every column at counts
 * 1 to 8, at every input length, is the bytes of that column alone, with
 * many_alone at the shipped value, at 3 and at 8, so both sides of the
 * boundary are held on every target, aarch64's 0 included.  The output
 * is laid out two ways: interleaved like the input (out_dist 1), and one
 * spectrum after another (out_dist ADJ_N), so a column written at out + k
 * rather than k * out_dist turns it red.  One float off alignment, as
 * test_many_adjacent's grid is. */
#define MANY_PACKED_DEFINE(SUF, T, SCALAR)                                    \
  static int many_packed_##SUF (const T *grid)                                \
  {                                                                           \
    static SCALAR       raw[2 * ADJ_N * 8 + 1], res[2 * ADJ_N * 8 + 1];       \
    T                  *in = (T *)(raw + 1), *out = (T *)(res + 1);           \
    T                   col[ADJ_N], want[ADJ_N];                              \
    static const size_t alone[] = { DP_FFT_MANY_ALONE, 3, 8 };                \
    int                 bad     = 0;                                          \
    memcpy (in, grid, ADJ_N * 8 * sizeof (T));                                \
    dp_fft_state_t *f = dp_fft_create (ADJ_N, -1, 1);                         \
    if (!f)                                                                   \
      return 1;                                                               \
    for (int lay = 0; lay < 2; lay++)                                         \
      for (size_t a = 0; a < 3; a++)                                          \
        for (size_t count = 1; count <= 8; count++)                           \
          for (size_t len = 1; len <= ADJ_N; len++)                           \
            {                                                                 \
              const ptrdiff_t os = lay ? 1 : (ptrdiff_t)count;                \
              const ptrdiff_t od = lay ? ADJ_N : 1;                           \
              f->many_alone      = alone[a];                                  \
              for (size_t i = 0; i < ADJ_N * count; i++)                      \
                out[i] = 7;                                                   \
              bad += dp_fft_execute_many_##SUF (f, in, len, count,            \
                                                (ptrdiff_t)count, 1, NULL,    \
                                                out, os, od, ADJ_N * count)   \
                     != ADJ_N * count;                                        \
              for (size_t k = 0; k < count; k++)                              \
                {                                                             \
                  for (size_t j = 0; j < ADJ_N; j++)                          \
                    col[j] = j < len ? in[j * count + k] : 0;                 \
                  dp_fft_execute_many_##SUF (f, col, ADJ_N, 1, 1, 1, NULL,    \
                                             want, 1, 1, ADJ_N);              \
                  for (size_t b = 0; b < ADJ_N; b++)                          \
                    bad += memcmp (                                           \
                               &want[b],                                      \
                               &out[(ptrdiff_t)b * os + (ptrdiff_t)k * od],   \
                               sizeof (T))                                    \
                           != 0;                                              \
                }                                                             \
            }                                                                 \
    dp_fft_destroy (f);                                                       \
    return bad;                                                               \
  }
MANY_PACKED_DEFINE (cf32, float _Complex, float)
MANY_PACKED_DEFINE (cf64, double _Complex, double)

/* A gather one sequence wide, longer than 256 samples (#3951): the last
 * sequence of a call of 1, or of 17, which the gather of 16 leaves over.
 * It is the bytes of that sequence alone, and the output past the call's
 * columns is untouched.  It starts one element into the grid.  CF64 with
 * its lanes refused: with them no call reaches this gather. */
#define ONE_WIDE_DEFINE(SUF, T, REFUSE)                                       \
  static int one_wide_##SUF (size_t count, ptrdiff_t is, ptrdiff_t id)        \
  {                                                                           \
    enum                                                                      \
    {                                                                         \
      N = 512                                                                 \
    };                                                                        \
    static T            g[N * 36 + N], o[N * 17], col[N], want[N];            \
    static const size_t lens[] = { 257, N - 1, N };                           \
    const size_t        last   = count - 1;                                   \
    int                 bad    = 0;                                           \
    dp_fft_state_t     *f      = dp_fft_create (N, -1, 1);                    \
    DP_REQUIRE (f != NULL);                                                   \
    for (size_t i = 0; i < sizeof g / sizeof *g; i++)                         \
      g[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);                   \
    (void)dp_fft_execute_many_##SUF (f, g, N, 1, 1, 1, NULL, o, 1, 1, N);     \
    REFUSE;                                                                   \
    for (size_t l = 0; l < 3; l++)                                            \
      {                                                                       \
        for (size_t i = 0; i < N * 17; i++)                                   \
          o[i] = 7;                                                           \
        bad += dp_fft_execute_many_##SUF (f, g + 1, lens[l], count, is, id,   \
                                          NULL, o, 17, 1, N * count)          \
               != N * count;                                                  \
        for (size_t j = 0; j < N; j++)                                        \
          col[j] = j < lens[l] ? g[1 + (ptrdiff_t)last * id                   \
                                   + (ptrdiff_t)j * is]                       \
                               : 0;                                           \
        dp_fft_execute_many_##SUF (f, col, N, 1, 1, 1, NULL, want, 1, 1, N);  \
        for (size_t b = 0; b < N; b++)                                        \
          {                                                                   \
            bad += memcmp (&want[b], &o[b * 17 + last], sizeof (T)) != 0;     \
            for (size_t q = count; q < 17; q++)                               \
              bad += o[b * 17 + q] != (T)7;                                   \
          }                                                                   \
      }                                                                       \
    dp_fft_destroy (f);                                                       \
    return bad;                                                               \
  }
ONE_WIDE_DEFINE (cf32, float _Complex, (void)0)
ONE_WIDE_DEFINE (cf64, double _Complex,
                 dp_pocketfft_drop_lanes_cf64 (f->plan_f64))

static void
test_many_adjacent (void)
{
  DP_CHECK_MSG (one_wide_cf32 (1, 3, 1) == 0,
                "cf32 one wide: a count of 1, in_dist 1");
  DP_CHECK_MSG (one_wide_cf32 (1, 3, 0) == 0,
                "cf32 one wide: a count of 1, in_dist 0");
  DP_CHECK_MSG (one_wide_cf32 (1, 3, 512) == 0,
                "cf32 one wide: a count of 1, in_dist n");
  DP_CHECK_MSG (one_wide_cf32 (17, 17, 1) == 0,
                "cf32 one wide: the 17th of 17 adjacent");
  DP_CHECK_MSG (one_wide_cf32 (17, 36, 2) == 0,
                "cf32 one wide: the 17th of 17, two apart");
  DP_CHECK_MSG (one_wide_cf64 (1, 3, 1) == 0,
                "cf64 one wide: a count of 1, in_dist 1");
  DP_CHECK_MSG (one_wide_cf64 (1, 3, 0) == 0,
                "cf64 one wide: a count of 1, in_dist 0");
  DP_CHECK_MSG (one_wide_cf64 (1, 3, 512) == 0,
                "cf64 one wide: a count of 1, in_dist n");
  DP_CHECK_MSG (one_wide_cf64 (17, 17, 1) == 0,
                "cf64 one wide: the 17th of 17 adjacent");
  DP_CHECK_MSG (one_wide_cf64 (17, 36, 2) == 0,
                "cf64 one wide: the 17th of 17, two apart");
  DP_CHECK_MSG (many_adjacent_cf32 (many_g32, 0) == 0,
                "cf32: adjacent columns are the bytes of each alone");
  DP_CHECK_MSG (many_adjacent_cf64 (many_g64, 0) == 0,
                "cf64: adjacent columns are the bytes of each alone");
  /* A gather one sequence wide, as a refused allocation leaves it: every
     count then runs the one-wide copies a batch of one runs (count 1
     above). */
  DP_CHECK_MSG (many_adjacent_cf32 (many_g32, 1) == 0,
                "cf32: one wide, each column is the bytes of it alone");
  DP_CHECK_MSG (many_adjacent_cf64 (many_g64, 1) == 0,
                "cf64: one wide, each column is the bytes of it alone");
  DP_CHECK_MSG (many_packed_cf32 (many_g32) == 0,
                "cf32: packed columns, either side of many_alone, are the "
                "bytes of each alone");
  DP_CHECK_MSG (many_packed_cf64 (many_g64) == 0,
                "cf64: packed columns are the bytes of each alone");
}

/* Did a call run its sequences one at a time (last_alone)?  len is below
 * n, so no call here is a contiguous sequence transformed in place. */
#define ALONE_RAN_DEFINE(SUF, T)                                              \
  static int alone_ran_##SUF (int nthreads, size_t alone, size_t count,       \
                              ptrdiff_t stride, size_t *shares)               \
  {                                                                           \
    enum                                                                      \
    {                                                                         \
      N = 64                                                                  \
    };                                                                        \
    static T        g[N * 16], o[N * 16];                                     \
    dp_fft_state_t *f = dp_fft_create (N, -1, nthreads);                      \
    DP_REQUIRE (f != NULL);                                                   \
    if (alone != SIZE_MAX)                                                    \
      f->many_alone = alone;                                                  \
    DP_REQUIRE (dp_fft_execute_many_##SUF (f, g, N / 2, count, stride, 1,     \
                                           NULL, o, stride, 1, N * 16)        \
                == N * count);                                                \
    const int ran = f->last_alone;                                            \
    if (shares)                                                               \
      *shares = f->last_shares;                                               \
    dp_fft_destroy (f);                                                       \
    return ran;                                                               \
  }
ALONE_RAN_DEFINE (cf32, float _Complex)
ALONE_RAN_DEFINE (cf64, double _Complex)

/* Packed by stride but not by start: 3 columns with rows 3 wide, a
 * column 2 elements after the last (in_dist 2), so column k starts at 2k
 * and the three never share an element.  The stride equals the count, so
 * only in_dist keeps this batch from running one at a time; it must
 * gather, and every column must be the bytes of that column alone, which
 * a call that went alone and read column k at in + k would not be. */
static int
alone_in_dist_cf32 (void)
{
  enum
  {
    N = 64,
    C = 3,
    D = 2
  };
  static float _Complex g[N * C + D * C], o[N * C], col[N], want[N];
  for (size_t i = 0; i < sizeof g / sizeof *g; i++)
    g[i] = (float)(i % 13) - 6.0f + I * (float)(i % 7);
  dp_fft_state_t *f = dp_fft_create (N, -1, 1);
  DP_REQUIRE (f != NULL);
  f->many_alone = 3;
  int bad = dp_fft_execute_many_cf32 (f, g, N, C, C, D, NULL, o, C, 1, N * C)
            != N * C;
  bad += f->last_alone != 0;
  for (size_t k = 0; k < C; k++)
    {
      for (size_t j = 0; j < N; j++)
        col[j] = g[k * D + j * C];
      dp_fft_execute_cf32 (f, col, N, want, N);
      for (size_t b = 0; b < N; b++)
        bad += memcmp (&want[b], &o[b * C + k], sizeof *o) != 0;
    }
  /* An empty batch after one that went alone: last_alone back to 0. */
  f->many_alone = 3;
  bad += dp_fft_execute_many_cf32 (f, g, N, C, C, 1, NULL, o, C, 1, N * C)
         != N * C;
  bad += f->last_alone != 1;
  bad += dp_fft_execute_many_cf32 (f, g, N, 0, C, 1, NULL, o, C, 1, N * C)
         != 0;
  bad += f->last_alone != 0;
  dp_fft_destroy (f);
  return bad;
}

/* Which batches run one at a time.  The shipped value first (SIZE_MAX
 * leaves the plan's many_alone as dp_fft_create() set it): on x86-64, 3
 * packed CF32 columns run one at a time and 4 gather; anywhere else, even
 * 2 gather.  Then many_alone forced to 3 on every target, so the rule is
 * held where the shipped value is 0: the count, the stride (a row exactly
 * the count wide) and CF32 only.  A batch that runs one at a time is one
 * share on a plan with workers, decided on the whole batch: at the
 * shipped values that is every batch under four sequences, which never
 * split, so it is held with many_alone forced to 8, where the same 8
 * columns gathered split in two. */
static void
test_many_alone_decision (void)
{
  size_t sh = 0;
#if defined(__x86_64__) || defined(_M_X64)
  DP_CHECK_MSG (alone_ran_cf32 (1, SIZE_MAX, 3, 3, NULL),
                "x86-64: 3 packed CF32 columns run one at a time");
  DP_CHECK_MSG (!alone_ran_cf32 (1, SIZE_MAX, 4, 4, NULL),
                "x86-64: 4 packed CF32 columns gather");
#else
  DP_CHECK_MSG (!alone_ran_cf32 (1, SIZE_MAX, 2, 2, NULL),
                "not x86-64: 2 packed CF32 columns gather");
#endif
  DP_CHECK_MSG (alone_ran_cf32 (1, 3, 1, 1, NULL),
                "forced to 3: one packed column runs alone");
  DP_CHECK_MSG (alone_ran_cf32 (1, 3, 3, 3, NULL),
                "forced to 3: 3 packed columns run one at a time");
  DP_CHECK_MSG (!alone_ran_cf32 (1, 3, 4, 4, NULL),
                "forced to 3: 4 packed columns gather");
  DP_CHECK_MSG (!alone_ran_cf32 (1, 3, 3, 4, NULL),
                "forced to 3: 3 columns of rows 4 wide gather");
  DP_CHECK_MSG (!alone_ran_cf32 (1, 0, 1, 1, NULL),
                "forced to 0: nothing runs one at a time");
  DP_CHECK_MSG (!alone_ran_cf64 (1, 3, 2, 2, NULL),
                "forced to 3: CF64 gathers");
  DP_CHECK_MSG (!alone_ran_cf32 (4, 3, 8, 8, &sh) && sh == 2,
                "4 workers: 8 packed columns gather in two shares");
  DP_CHECK_MSG (alone_ran_cf32 (4, 8, 8, 8, &sh) && sh == 1,
                "4 workers, forced to 8: one at a time is one share");
  DP_CHECK_MSG (alone_in_dist_cf32 () == 0,
                "forced to 3: packed rows with in_dist 2 gather, each "
                "column its bytes alone; an empty batch clears last_alone");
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

/* Which build this is: the float lanes on GCC and Clang, the stubs under
 * POCKETFFT_NO_VECTORS or another compiler (DP_EXPECT_LANES, set by
 * native/src/fft/CMakeLists.txt).  A lane build that fell back to the
 * stubs would pass every accuracy check here on the slow path, so it is
 * asked directly.  A pffft length has no CF32 lane plan, and a Bluestein
 * length none of either type, in either build. */
#ifndef DP_EXPECT_LANES
#error "DP_EXPECT_LANES: set by native/src/fft/CMakeLists.txt"
#endif
/* Does this instance run CF64 batches in lanes?  Asked after a batch, which
   is what makes them; an instance that has run none must hold none. */
static int
lanes_after_a_batch (dp_fft_state_t *f)
{
  static double _Complex x[2046], y[2046];
  DP_CHECK_MSG (!dp_pocketfft_has_lanes_cf64 (f->plan_f64),
                "no CF64 lane scratch before the first CF64 batch");
  DP_CHECK (dp_fft_execute_many_cf64 (f, x, f->n, 1, 1, 1, NULL, y, 1, 1, f->n)
            == f->n);
  return dp_pocketfft_has_lanes_cf64 (f->plan_f64);
}

static int
test_many_lane_build (void)
{
  static const size_t promoted[] = { 40, 90, 2046 };
  for (size_t i = 0; i < sizeof promoted / sizeof *promoted; i++)
    {
      dp_fft_state_t *f = dp_fft_create (promoted[i], -1, 1);
      DP_REQUIRE (f != NULL);
      DP_CHECK_MSG (dp_pocketfft_has_lanes (f->plan_f32) == DP_EXPECT_LANES,
                    "the lane build is the one CMake asked for");
      DP_CHECK_MSG (lanes_after_a_batch (f) == DP_EXPECT_LANES,
                    "and the CF64 pair lanes come with it");
      dp_fft_destroy (f);
    }
  /* pffft one at a time beats the lanes at its own lengths, so a pffft
   * length gets no lane plan (docs/design/fft-many-simd.md, Dispatch). */
  static const size_t native[] = { 48, 128, 1024 };
  for (size_t i = 0; i < sizeof native / sizeof *native; i++)
    {
      dp_fft_state_t *f = dp_fft_create (native[i], -1, 1);
      DP_REQUIRE (f != NULL);
      DP_CHECK_MSG (!dp_pocketfft_has_lanes (f->plan_f32),
                    "a pffft length keeps pffft, not the lanes");
      DP_CHECK_MSG (lanes_after_a_batch (f) == DP_EXPECT_LANES,
                    "CF64 has no pffft: it takes the lanes there too");
      dp_fft_destroy (f);
    }
  dp_fft_state_t *f = dp_fft_create (1021, -1, 1);
  DP_REQUIRE (f != NULL);
  DP_CHECK_MSG (!dp_pocketfft_has_lanes (f->plan_f32),
                "a Bluestein length has no lane plan");
  DP_CHECK_MSG (!lanes_after_a_batch (f), "in either type");
  dp_fft_destroy (f);
  printf ("  execute_many: %s build\n",
          DP_EXPECT_LANES ? "float-lane" : "one-at-a-time (no lanes)");
  return 0;
}

/* A refused gather degrades, never fails (fft_core.c, gather_alloc): with
 * every request over 200 KB refused, a 4096-point plan cannot have its
 * 512 KB 16-wide gather or its 256 KB 8-wide one, takes a 4-wide one, and
 * still gives the bytes a 4-wide plan gives (unweighted, the gather is a
 * copy, so the width cannot change a bit). 4 rather than 1: a 4-wide
 * gather is the narrowest that holds one group of the float lanes, so
 * below it the sequences go one at a time, a different path with
 * different last bits. */
#ifdef DP_ALLOC_INJECT
static void
test_many_tile_fallback (void)
{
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
  one->many_gather = 4;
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
                "a degraded gather gives the 4-wide bytes");
  dp_fft_destroy (one);
  dp_fft_destroy (cap);
  free (g);
  free (ref);
  free (got);
}
#endif

/* ── a transform allocates nothing (#3767) ─────────────────────────────
 * pocketfft's passes take their scratch from the plan, made with it, so
 * an execute after the first makes no allocation at all: the allocator
 * is armed to refuse the very next request and must still be armed after
 * the call.  The control is a Bluestein length, whose per-call buffer is
 * upstream's (vendor/pocketfft/README.md, change 4; #3769): there the
 * same check must see the allocation, and it is the tripwire that turns
 * red when #3769 moves that buffer into the plan too.  Then every
 * allocation dp_fft_create() makes is refused in turn, the plan scratch
 * among them: each either fails the create or leaves an engine whose
 * double transform gives the reference bytes. */
#ifdef DP_ALLOC_INJECT
static int
test_no_alloc_per_transform (void)
{
  enum
  {
    NMAX = 2046,
    C    = 8
  };
  static double _Complex x64[NMAX], y64[NMAX], r64[NMAX];
  static float _Complex g[NMAX * C], o[NMAX * C];
  uint32_t st = 0x3767u;
  for (size_t i = 0; i < NMAX; i++)
    x64[i] = (double _Complex)dp_cgauss (&st);
  for (size_t i = 0; i < (size_t)NMAX * C; i++)
    g[i] = dp_cgauss (&st);

  /* 8: the 8 x 8 correlator's rows; 90: the lanes; 2046 = 2 3 11 31:
     the generic pass (passg); 64: pffft for cf32. */
  static const size_t ns[] = { 8, 64, 90, 2046 };
  for (size_t i = 0; i < sizeof ns / sizeof *ns; i++)
    {
      const size_t    n = ns[i];
      dp_fft_state_t *f = dp_fft_create (n, -1, 1);
      DP_REQUIRE (f != NULL);
      /* the first calls make the lazily allocated gather */
      DP_REQUIRE (dp_fft_execute_cf64 (f, x64, n, y64, n) == n);
      DP_REQUIRE (dp_fft_execute_many_cf32 (f, g, n, C, 1, (ptrdiff_t)n, NULL,
                                            o, 1, (ptrdiff_t)n, C * n)
                  == C * n);
      dp_alloc_fail_at = 0;
      (void)dp_fft_execute_cf64 (f, x64, n, y64, n);
      (void)dp_fft_execute_cf32 (f, g, n, o, n);
      (void)dp_fft_execute_many_cf32 (f, g, n, C, 1, (ptrdiff_t)n, NULL, o, 1,
                                      (ptrdiff_t)n, C * n);
      const int clean  = dp_alloc_fail_at == 0;
      dp_alloc_fail_at = -1;
      DP_CHECK_MSG (clean, "an execute after the first allocates nothing");
      if (!clean)
        printf ("  n = %zu allocated during an execute\n", n);
      dp_fft_destroy (f);
    }
  {
    dp_fft_state_t *f = dp_fft_create (1021, -1, 1);
    DP_REQUIRE (f != NULL);
    DP_REQUIRE (dp_fft_execute_cf64 (f, x64, 1021, y64, 1021) == 1021);
    dp_alloc_fail_at = 0;
    (void)dp_fft_execute_cf64 (f, x64, 1021, y64, 1021);
    const int seen   = dp_alloc_fail_at < 0;
    dp_alloc_fail_at = -1;
    DP_CHECK_MSG (seen, "control: Bluestein's per-call buffer is seen");
    dp_fft_destroy (f);
  }

  /* Every allocation of a create refused once, at a lane length and a
     generic one. */
  static const size_t sn[] = { 90, 2046 };
  for (size_t i = 0; i < sizeof sn / sizeof *sn; i++)
    {
      const size_t    n   = sn[i];
      dp_fft_state_t *ref = dp_fft_create (n, -1, 1);
      DP_REQUIRE (ref != NULL);
      DP_REQUIRE (dp_fft_execute_cf64 (ref, x64, n, r64, n) == n);
      int nulls = 0, made = 0, bad = 0;
      for (long k = 0;; k++)
        {
          dp_alloc_fail_at     = k;
          dp_fft_state_t *f    = dp_fft_create (n, -1, 1);
          const int       done = dp_alloc_fail_at >= 0;
          dp_alloc_fail_at     = -1;
          if (done)
            {
              dp_fft_destroy (f);
              break;
            }
          if (!f)
            {
              nulls++;
              continue;
            }
          made++;
          bad += dp_fft_execute_cf64 (f, x64, n, y64, n) != n
                 || memcmp (y64, r64, n * sizeof *y64) != 0;
          dp_fft_destroy (f);
        }
      printf ("  create(%zu) under each refused allocation: %d NULL, %d "
              "degraded engines, %d differ\n",
              n, nulls, made, bad);
      DP_CHECK_MSG (nulls > 0, "a refused plan scratch fails the create");
      DP_CHECK_MSG (bad == 0, "a degraded engine's double path is unchanged");
      dp_fft_destroy (ref);
    }
  return 0;
}
#endif

/* ── a sequence's place in the batch ──────────────────────────────────
 * One column, with and without weights, put at every place of batches of
 * 1 to 33 among columns of noise.  Its bins must be the bytes it gives
 * alone, or, where a CF32 group of four runs in the float lanes, the bytes
 * it gives as column 0 of four: the lanes are the one path allowed to
 * round differently (fft_core.h).  A weighted column's bins are also the
 * bytes of its dp_cmul() product transformed unweighted (#3806): a product
 * fused under fast math rounds alike in the vector body and the scalar
 * tail on x86-64 with FMA, so it is the same at every place and only that
 * comparison sees it.  What each build can show: where the target has FMA
 * (aarch64, x86-64 at -march=native) a fused product is red here; on the
 * portable x86-64 baseline (x86-64-v2) there is no fused instruction, so
 * fast math has nothing to fuse and the test cannot go red there.  The
 * / 3.0 fills a double's fraction:
 * dp_cgauss() is float, and a product of two widened floats is exact in
 * double, so nothing would round and nothing could differ.  It failed on
 * aarch64 for weighted columns while the weight was multiplied across the
 * gather. */
enum
{
  PLC_LEN = 37,
  PLC_MAX = 33
};
#define PLC_COLUMN(SUF, T)                                                    \
  static int plc_##SUF (size_t n, const T *w, int lanes)                      \
  {                                                                           \
    T              *x    = malloc (sizeof *x * PLC_LEN * PLC_MAX);            \
    T              *y    = malloc (sizeof *y * n * PLC_MAX);                  \
    T              *one  = malloc (sizeof *one * n);                          \
    T              *lane = malloc (sizeof *lane * n);                         \
    T               col[PLC_LEN];                                             \
    uint32_t        st  = 0x3a7u;                                             \
    dp_fft_state_t *f   = dp_fft_create (n, -1, 1);                           \
    int             bad = 0;                                                  \
    if (!x || !y || !one || !lane || !f)                                      \
      bad = -1;                                                               \
    for (size_t j = 0; bad == 0 && j < PLC_LEN; j++)                          \
      col[j] = (T)(dp_cgauss (&st) / 3.0);                                    \
    /* count 0 and -1 stand for the two references */                         \
    for (int c = -1; bad >= 0 && c <= PLC_MAX; c++)                           \
      {                                                                       \
        const size_t count = c == -1 ? 4 : c == 0 ? 1 : (size_t)c;            \
        for (size_t p = 0; p < (c < 1 ? 1 : count); p++)                      \
          {                                                                   \
            for (size_t i = 0; i < PLC_LEN * count; i++)                      \
              x[i] = (T)dp_cgauss (&st);                                      \
            for (size_t j = 0; j < PLC_LEN; j++)                              \
              x[j * count + p] = col[j];                                      \
            if (dp_fft_execute_many_##SUF (f, x, PLC_LEN, count,              \
                                           (ptrdiff_t)count, 1, w, y, 1,      \
                                           (ptrdiff_t)n, n * count)           \
                != n * count)                                                 \
              bad++;                                                          \
            if (c < 1)                                                        \
              memcpy (c ? lane : one, y, n * sizeof *y);                      \
            else                                                              \
              bad += memcmp (y + p * n,                                       \
                             lanes && p < count / 4 * 4 ? lane : one,         \
                             n * sizeof *y)                                   \
                     != 0;                                                    \
          }                                                                   \
      }                                                                       \
    /* and the bytes are dp_cmul()'s product transformed: where vector and */ \
    /* scalar code contract alike, a fused product is the same at every */    \
    /* place, so only this comparison sees it */                              \
    if (w && bad == 0)                                                        \
      {                                                                       \
        T xw[PLC_LEN];                                                        \
        dp_cmul_##SUF (col, PLC_LEN, w, PLC_LEN, xw);                         \
        if (dp_fft_execute_many_##SUF (f, xw, PLC_LEN, 1, 1, 1, NULL, y, 1,   \
                                       (ptrdiff_t)n, n)                       \
            != n)                                                             \
          bad++;                                                              \
        bad += memcmp (y, one, n * sizeof *y) != 0;                           \
      }                                                                       \
    dp_fft_destroy (f);                                                       \
    free (x);                                                                 \
    free (y);                                                                 \
    free (one);                                                               \
    free (lane);                                                              \
    return bad;                                                               \
  }
PLC_COLUMN (cf32, float _Complex)
PLC_COLUMN (cf64, double _Complex)

static int
test_many_place (void)
{
  static const size_t ns[]  = { 40, 64, 90, 1021 };
  const int           total = PLC_MAX * (PLC_MAX + 1) / 2;
  float _Complex w32[PLC_LEN];
  double _Complex w64[PLC_LEN];
  uint32_t st = 0x51u;
  for (size_t j = 0; j < PLC_LEN; j++)
    {
      w64[j] = dp_cgauss (&st) / 3.0;
      w32[j] = (float _Complex)w64[j];
    }
  for (size_t i = 0; i < sizeof ns / sizeof *ns; i++)
    {
      const size_t n     = ns[i];
      const int    lanes = DP_EXPECT_LANES && (n == 40 || n == 90);
      const int    p32   = plc_cf32 (n, NULL, lanes),
                   w_32  = plc_cf32 (n, w32, lanes);
      const int    p64 = plc_cf64 (n, NULL, 0), w_64 = plc_cf64 (n, w64, 0);
      printf ("  one column at %d places, n = %4zu: cf32 %d differ, "
              "weighted %d; cf64 %d, weighted %d\n",
              total, n, p32, w_32, p64, w_64);
      DP_CHECK_MSG (p32 == 0 && p64 == 0,
                    "a column's bytes do not depend on its place");
      DP_CHECK_MSG (w_32 == 0 && w_64 == 0,
                    "a weighted column's bytes are its dp_cmul() product's, "
                    "at every place");
    }
  return 0;
}

/* ── one instance's workers (the batch split) ─────────────────────────
 * dp_fft_create() promises the same bytes for every nthreads: a batch is
 * split by whole sequences in groups of four, the tail to the last share,
 * so every sequence takes the path (float lanes or one at a time) it
 * takes with one worker.  Every count is compared, byte for byte, with a
 * second instance made with nthreads = 1. */
enum
{
  THR_LEN = 37,  /* a sequence: shorter than every n below, so padded */
  THR_MAX = 257, /* the most sequences a call takes */
};

/* One call, one geometry: 0 rows (contiguous in, contiguous bins), 1
 * columns (in and bins strided across the batch), 2 whole contiguous
 * sequences (len == n, the direct path; no weights). */
#define THR_CALL(SUF, T)                                                      \
  static size_t thr_call_##SUF (dp_fft_state_t *f, const T *x, size_t count,  \
                                int geo, const T *w, T *out)                  \
  {                                                                           \
    const size_t n = f->n;                                                    \
    if (geo == 0)                                                             \
      return dp_fft_execute_many_##SUF (f, x, THR_LEN, count, 1, THR_LEN, w,  \
                                        out, 1, (ptrdiff_t)n, count * n);     \
    if (geo == 1)                                                             \
      return dp_fft_execute_many_##SUF (f, x, THR_LEN, count,                 \
                                        (ptrdiff_t)count, 1, w, out,          \
                                        (ptrdiff_t)count, 1, count * n);      \
    return dp_fft_execute_many_##SUF (f, x, n, count, 1, (ptrdiff_t)n, NULL,  \
                                      out, 1, (ptrdiff_t)n, count * n);       \
  }
THR_CALL (cf32, float _Complex)
THR_CALL (cf64, double _Complex)

/* The shares a call runs in: one a worker, at least a group of four each,
   and 1 (the caller) when there are not two groups. */
static size_t
thr_shares (const dp_fft_state_t *f, size_t count)
{
  const size_t c = count / 4;
  return c < 2 ? 1 : c < (size_t)f->threads ? c : (size_t)f->threads;
}

/* Split on f, then serial on one (nthreads = 1): 1 when the bytes agree.
 * Each call must have run in the shares its instance asks for, or the
 * comparison is of two like runs and says nothing. */
#define THR_SAME(SUF, T)                                                      \
  static int thr_same_##SUF (dp_fft_state_t *f, dp_fft_state_t *one,          \
                             const T *x, size_t count, int geo, const T *w,   \
                             T *a, T *b)                                      \
  {                                                                           \
    const size_t bytes = count * f->n * sizeof (T);                           \
    memset (a, 0x5a, bytes);                                                  \
    memset (b, 0xa5, bytes);                                                  \
    const size_t ra = thr_call_##SUF (f, x, count, geo, w, a);                \
    DP_CHECK_MSG (f->last_shares == thr_shares (f, count),                    \
                  "a batch is split as far as its groups of four allow");     \
    const size_t rb = thr_call_##SUF (one, x, count, geo, w, b);              \
    DP_CHECK_MSG (one->last_shares == 1, "nthreads = 1 never splits");        \
    return ra == count * f->n && rb == ra && memcmp (a, b, bytes) == 0;       \
  }
THR_SAME (cf32, float _Complex)
THR_SAME (cf64, double _Complex)

/* The workers that ran a batch one sequence at a time, seen by what they
 * wrote and not by how it rounds: the two paths can round alike (Clang 21 on
 * x86-64 gave CF64 the same bytes on both at 63 of 71 lengths measured, 4 to
 * 4096), so a comparison of outputs cannot be relied on to tell them apart.
 * The lanes transform in the engine's own gather buffer; whole contiguous
 * sequences one at a time go from in to out and leave it alone.  So each
 * engine's buffer is marked, the batch is run, and a mark still there is a
 * worker without the lanes.  A first batch has to have made the buffers.
 * An engine with no buffer at all never gathered, so it ran one at a time:
 * it is counted as such and never written through (#3904), so a library
 * that sends a worker down the scalar path fails here by name, not by a
 * crash.
 *
 * That a contiguous sequence alone does not use the buffer is how fft_core.c
 * is written, not something fft_core.h promises; if it changes, the controls
 * below find no mark left and go red, they do not go blind. */
static dp_fft_state_t *
thr_engine (dp_fft_state_t *f, int t)
{
  return t ? f->sub[t - 1] : f;
}

#define THR_SCALAR(SUF, T, REAL, MARK)                                        \
  static int thr_scalar_workers_##SUF (dp_fft_state_t *f, const T *x,         \
                                       size_t count, T *out)                  \
  {                                                                           \
    for (int t = 0; t < f->threads; t++)                                      \
      if (thr_engine (f, t)->many_in)                                         \
        ((REAL *)thr_engine (f, t)->many_in)[0] = (MARK);                     \
    DP_CHECK (thr_call_##SUF (f, x, count, 2, NULL, out) == count * f->n);    \
    DP_CHECK_MSG (f->last_shares == (size_t)f->threads, "every worker ran");  \
    int scalar = 0;                                                           \
    for (int t = 0; t < f->threads; t++)                                      \
      {                                                                       \
        const REAL *in = (const REAL *)thr_engine (f, t)->many_in;            \
        scalar += in == NULL || in[0] == (MARK);                              \
      }                                                                       \
    return scalar;                                                            \
  }
THR_SCALAR (cf32, float _Complex, float, 0x1p100f)
THR_SCALAR (cf64, double _Complex, double, 0x1p1000)

/* After a CF32 batch: the workers whose last group of four did not start at a
 * multiple of four in it.  The group is still in the worker's buffer, bin 0
 * first (four real parts, then four imaginary), and is looked up in out.  A
 * share runs its groups from its first sequence, so a share that starts
 * inside a group is counted here, whatever the bytes it gives.  A worker with
 * no buffer holds no group, so it is counted too, without a read (#3904). */
static int
thr_groups_off (dp_fft_state_t *f, size_t count, const float _Complex *out)
{
  int off = 0;
  for (int t = 0; t < f->threads; t++)
    {
      const float *l     = (const float *)thr_engine (f, t)->many_in;
      int          found = 0;
      if (l == NULL)
        {
          off++;
          continue;
        }
      for (size_t k = 0; k + 4 <= count; k += 4)
        {
          int same = 1;
          for (size_t q = 0; q < 4; q++)
            same &= l[q] == crealf (out[(k + q) * f->n])
                    && l[4 + q] == cimagf (out[(k + q) * f->n]);
          found |= same;
        }
      off += !found;
    }
  return off;
}

/* Every worker of a CF32 batch takes the lanes, in the batch's own groups of
 * four.  The control gives one worker at a time a buffer too narrow for a
 * group, which sends it one at a time on any build.  A worker that got a new
 * buffer during the call has lost its mark and is not counted by it; it holds
 * no group of the batch either, so the second check sees it.  61 sequences
 * leave the last worker a tail of one. */
static int
test_many_threads_lanes_cf32 (void)
{
  if (!DP_EXPECT_LANES)
    {
      printf ("test_many_threads_lanes_cf32: skipped (no lanes on this "
              "build)\n");
      return 0;
    }
  static const size_t ns[]       = { 40, 90 };
  static const int    nthreads[] = { 1, 2, 3, 7 };
  enum
  {
    C = 61
  };
  float _Complex *x = malloc (sizeof *x * 90 * C);
  float _Complex *y = malloc (sizeof *y * 90 * C);
  DP_REQUIRE (x && y);
  uint32_t st = 0x3897u;
  for (size_t i = 0; i < 90 * C; i++)
    x[i] = dp_cgauss (&st);
  int runs = 0;
  for (size_t ni = 0; ni < sizeof ns / sizeof *ns; ni++)
    for (size_t ti = 0; ti < sizeof nthreads / sizeof *nthreads; ti++)
      for (int lose = 0; lose < nthreads[ti]; lose++)
        {
          const size_t    n = ns[ni];
          const int       T = nthreads[ti];
          dp_fft_state_t *f = dp_fft_create (n, -1, T);
          DP_REQUIRE (f != NULL && f->threads == T);
          DP_CHECK (thr_call_cf32 (f, x, C, 2, NULL, y) == C * n);
          DP_CHECK_MSG (thr_scalar_workers_cf32 (f, x, C, y) == 0,
                        "every worker of a CF32 batch runs in lanes");
          DP_CHECK_MSG (thr_groups_off (f, C, y) == 0,
                        "a CF32 share starts at a group of four");
          DP_CHECK_MSG (thr_groups_off (f, C - 2, y + 2 * n) > 0,
                        "control: a group off by two sequences is seen");
          dp_fft_state_t *e = thr_engine (f, lose);
          free (e->many_in);
          e->many_bytes = n * sizeof *x;
          e->many_in    = calloc (1, e->many_bytes);
          e->many_hi    = 0;
          DP_REQUIRE (e->many_in != NULL);
          f->many_gather = 1; /* or the call would widen it again */
          DP_CHECK_MSG (thr_scalar_workers_cf32 (f, x, C, y) == 1,
                        "control: a CF32 worker on the scalar path is seen");
          dp_fft_destroy (f);
          runs++;
        }
  printf ("  CF32 workers seen by path: %d instances, one worker's lanes "
          "taken in each\n",
          runs);
  free (x);
  free (y);
  return 0;
}

/* Every worker of a CF64 batch takes the lanes.  The control takes them from
 * one worker at a time, which needs no refused allocation and so runs on
 * every build, and that one is counted.  With none left the batch is each
 * sequence alone, byte for byte: what a refused instance gives. */
static int
test_many_threads_lanes_cf64 (void)
{
  if (!DP_EXPECT_LANES)
    {
      printf ("test_many_threads_lanes_cf64: skipped (no lanes on this "
              "build)\n");
      return 0;
    }
  static const size_t ns[]       = { 40, 64, 90 };
  static const int    nthreads[] = { 1, 2, 3, 7 };
  enum
  {
    C = 64
  };
  double _Complex *x   = malloc (sizeof *x * 90 * C);
  double _Complex *y   = malloc (sizeof *y * 90 * C);
  double _Complex *one = malloc (sizeof *one * 90 * C);
  DP_REQUIRE (x && y && one);
  uint32_t st = 0x3896u;
  for (size_t i = 0; i < 90 * C; i++)
    x[i] = (double _Complex)dp_cgauss (&st);
  int runs = 0;
  for (size_t ni = 0; ni < sizeof ns / sizeof *ns; ni++)
    for (size_t ti = 0; ti < sizeof nthreads / sizeof *nthreads; ti++)
      {
        const size_t n = ns[ni];
        const int    T = nthreads[ti];
        for (int lose = 0; lose < T; lose++)
          {
            dp_fft_state_t *f = dp_fft_create (n, -1, T);
            DP_REQUIRE (f != NULL && f->threads == T);
            DP_CHECK (thr_call_cf64 (f, x, C, 2, NULL, y) == C * n);
            DP_CHECK_MSG (thr_scalar_workers_cf64 (f, x, C, y) == 0,
                          "every worker of a CF64 batch runs in lanes");
            dp_fft_state_t *e = thr_engine (f, lose);
            dp_pocketfft_drop_lanes_cf64 (e->plan_f64);
            DP_CHECK_MSG (thr_scalar_workers_cf64 (f, x, C, y) == 1,
                          "control: a CF64 worker on the scalar path is seen");
            dp_pocketfft_drop_lanes_cf64 (f->plan_f64);
            for (int t = 1; t < T; t++)
              dp_pocketfft_drop_lanes_cf64 (f->sub[t - 1]->plan_f64);
            DP_CHECK_MSG (thr_scalar_workers_cf64 (f, x, C, y) == T,
                          "control: and so is every one");
            for (size_t k = 0; k < C; k++)
              DP_CHECK (dp_fft_execute_cf64 (f, x + k * n, n, one + k * n, n)
                        == n);
            DP_CHECK_MSG (memcmp (y, one, sizeof *y * C * n) == 0,
                          "with no lanes a batch is each sequence alone");
            dp_fft_destroy (f);
            runs++;
          }
      }
  printf ("  CF64 workers seen by path: %d instances, one worker's lanes "
          "taken in each\n",
          runs);
  free (x);
  free (y);
  free (one);
  return 0;
}

static int
test_many_threads (void)
{
  /* 40 and 90: the float lanes (promoted lengths); 64: pffft one at a
     time; 1021: Bluestein, no lane plan. */
  static const size_t ns[]       = { 40, 64, 90, 1021 };
  static const int    nthreads[] = { 2, 3, 4, 7, 0 };
  static const size_t counts[]   = { 1, 3, 4, 5, 7, 8, 9, 13, 64, THR_MAX };
  const size_t        cap        = THR_MAX * 1024;
  float _Complex     *x32        = malloc (cap * sizeof *x32);
  double _Complex    *x64        = malloc (cap * sizeof *x64);
  float _Complex     *a32        = malloc (cap * sizeof *a32);
  float _Complex     *b32        = malloc (cap * sizeof *b32);
  double _Complex    *a64        = malloc (cap * sizeof *a64);
  double _Complex    *b64        = malloc (cap * sizeof *b64);
  float _Complex w32[THR_LEN];
  double _Complex w64[THR_LEN];
  DP_REQUIRE (x32 && x64 && a32 && b32 && a64 && b64);
  uint32_t st = 0x7e4du;
  for (size_t i = 0; i < cap; i++)
    {
      x32[i] = dp_cgauss (&st);
      x64[i] = (double _Complex)x32[i];
    }
  for (size_t j = 0; j < THR_LEN; j++)
    {
      double ph = -3.14159265358979 * 1e-3 * (double)(j * j);
      w64[j]    = cos (ph) + I * sin (ph);
      w32[j]    = (float _Complex)w64[j];
    }

  /* That the bytes agree is the promise.  It cannot also show that every
     worker took the same path, since the two can round alike:
     test_many_threads_lanes_cf32() and _cf64() look at the path itself. */
  int cases = 0, bad = 0;
  printf ("execute_many, split against the caller alone (cases whose bytes "
          "differ / cases that split):\n");
  for (size_t ni = 0; ni < sizeof ns / sizeof *ns; ni++)
    for (size_t ti = 0; ti < sizeof nthreads / sizeof *nthreads; ti++)
      {
        dp_fft_state_t *f   = dp_fft_create (ns[ni], -1, nthreads[ti]);
        dp_fft_state_t *one = dp_fft_create (ns[ni], -1, 1);
        DP_REQUIRE (f != NULL && one != NULL);
        const int want
            = nthreads[ti] > 0 ? nthreads[ti] : (int)dp_cpu_count ();
        DP_CHECK_MSG (f->threads == want, "threads is nthreads as asked");
        int b32n = 0, b64n = 0, nsplit = 0;
        for (size_t ci = 0; ci < sizeof counts / sizeof *counts; ci++)
          for (int geo = 0; geo < 3; geo++)
            for (int wi = 0; wi < (geo == 2 ? 1 : 2); wi++)
              {
                const size_t c = counts[ci];
                cases += 2;
                nsplit += thr_shares (f, c) > 1;
                b32n += !thr_same_cf32 (f, one, x32, c, geo, wi ? w32 : NULL,
                                        a32, b32);
                b64n += !thr_same_cf64 (f, one, x64, c, geo, wi ? w64 : NULL,
                                        a64, b64);
              }
        printf ("  n = %4zu, %2d workers: cf32 %d / %d, cf64 %d / %d\n",
                ns[ni], f->threads, b32n, nsplit, b64n, nsplit);
        bad += b32n + b64n;
        dp_fft_destroy (f);
        dp_fft_destroy (one);
      }
  printf ("execute_many split across workers: %d of %d cases differ from "
          "the caller alone\n",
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

#ifdef DP_ALLOC_INJECT
/* No CF64 batch of contiguous sequences can end the process: refused any one
   allocation it makes, the first runs as dp_fft_execute_cf64() does, byte
   for byte, as it did before there were lanes.  And no refusal takes the
   lanes' pair away later: a strided batch that is refused a wider gather runs
   in the pair, and a CF32 one that is refused does not shrink it.  An
   abort here is the failure. */
static void
test_cf64_refusals (void)
{
  enum
  {
    N = 40,
    C = 8
  };
  double _Complex x[N * C], one[N * C], batch[N * C], y[N * C];
  float _Complex x32[N * C], y32[N * C], z32[N * C] = { 0 };
  uint32_t st    = 0x3768u;
  int      calls = 0, scalar = 0, lanes = 0, bad = 0;
  int      grow = 0, narrow = 0, least = 0;
  for (size_t i = 0; i < N * C; i++)
    x[i] = x32[i] = dp_cgauss (&st);
  dp_fft_state_t *f = dp_fft_create (N, -1, 1);
  if (!f)
    {
      DP_CHECK (f != NULL);
      return;
    }
  for (size_t k = 0; k < C; k++)
    dp_fft_execute_cf64 (f, x + k * N, N, one + k * N, N);
  dp_fft_execute_many_cf64 (f, x, N, C, 1, N, NULL, batch, 1, N, N * C);
  dp_fft_destroy (f);
  for (long k = 0;; k++)
    {
      f                = dp_fft_create (N, -1, 1);
      dp_alloc_fail_at = k;
      dp_fft_execute_many_cf64 (f, x, N, C, 1, N, NULL, y, 1, N, N * C);
      const int past   = dp_alloc_fail_at >= 0;
      dp_alloc_fail_at = -1;
      const int has    = dp_pocketfft_has_lanes_cf64 (f->plan_f64);
      bad += memcmp (y, has ? batch : one, sizeof y) != 0;
      lanes += has;
      scalar += !has;
      if (has)
        {
          /* CF32 with a strided output wants two wide buffers, CF64 with
             strides one: the first of each is refused. */
          dp_alloc_fail_at = 0;
          dp_fft_execute_many_cf32 (f, x32, N, C, 1, N, NULL, y32, C, 1,
                                    N * C);
          grow += f->many_bytes < 2 * N * sizeof *x;
          dp_alloc_fail_at = 0;
          dp_fft_execute_many_cf64 (f, x, N, C, 1, N, NULL, y, C, 1, N * C);
          dp_alloc_fail_at = -1;
          for (size_t c = 0; c < C; c++)
            for (size_t b = 0; b < N; b++)
              grow
                  += memcmp (&y[b * C + c], &batch[c * N + b], sizeof *y) != 0;
          /* Unrefused, the same batch makes the gather wide enough for CF32,
             with no scatter.  A strided CF32 batch asks for one, once, and is
             refused: it runs in the pair, which CF64 still has after it. */
          dp_fft_execute_many_cf64 (f, x, N, C, 1, N, NULL, y, C, 1, N * C);
          narrow += f->many_out != NULL
                    || f->many_bytes < f->many_gather * N * sizeof *x32;
          dp_fft_state_t *g = dp_fft_create (N, -1, 1);
          DP_CHECK (g != NULL);
          if (g)
            dp_fft_execute_many_cf32 (g, x32, N, C, 1, N, NULL, z32, C, 1,
                                      N * C);
          dp_fft_destroy (g);
          memset (y32, 0, sizeof y32);
          dp_alloc_fail_at = 0;
          dp_fft_execute_many_cf32 (f, x32, N, C, 1, N, NULL, y32, C, 1,
                                    N * C);
          least += dp_alloc_fail_at != -1;
          dp_alloc_fail_at = -1;
          least += f->many_bytes != 2 * N * sizeof *x;
          least += memcmp (y32, z32, sizeof y32) != 0;
          dp_fft_execute_many_cf64 (f, x, N, C, 1, N, NULL, y, 1, N, N * C);
          least += memcmp (y, batch, sizeof y) != 0;
        }
      dp_fft_destroy (f);
      calls++;
      if (past)
        break;
    }
  printf ("  a first CF64 batch refused each of its %d allocations: %d ran "
          "one at a time, %d in lanes\n",
          calls - 1, scalar, lanes);
  DP_CHECK_MSG (bad == 0, "a refused CF64 batch gives a plan's own bytes");
  DP_CHECK_MSG (grow == 0, "a refused wider gather leaves the lanes' pair");
  DP_CHECK_MSG (narrow == 0, "CF64 columns leave a wide gather, no scatter");
  DP_CHECK_MSG (least == 0, "a refused scatter falls to the lanes' pair");
  if (DP_EXPECT_LANES)
    DP_CHECK_MSG (lanes == 1 && scalar == calls - 1 && scalar >= 4,
                  "any refusal, the pair's included, means no lanes");
}

/* A worker whose engine cannot be built is dropped, never a failed
 * create, and threads says so.  Every allocation dp_fft_create() makes
 * before its pool is refused once in turn: the instance's own engine
 * (create returns NULL), the engines' table (no workers), each worker's
 * engine (the workers before it), and inside a worker's plans, where a
 * refused pffft or lane setup leaves a plan that WOULD build but takes
 * another path, which must count as not built.  The pool's own
 * allocations abort on OOM by design and are not reached.  Whatever is
 * granted, the split gives the bytes of the instance alone: the reference
 * is the SAME instance, four sequences a call, which run on the caller.  A
 * second, intact instance would not do, since a refusal inside this one's
 * own plans leaves it on a path with other last bits. */
static int
test_many_threads_degrade (void)
{
  enum
  {
    N = 90,
    T = 4,
    C = 64
  };
  float _Complex *x = malloc (sizeof *x * THR_LEN * C);
  float _Complex *a = malloc (sizeof *a * N * C);
  float _Complex *b = malloc (sizeof *b * N * C);
  DP_REQUIRE (x && a && b);
  uint32_t st = 0x9d1u;
  for (size_t i = 0; i < (size_t)THR_LEN * C; i++)
    x[i] = dp_cgauss (&st);

  /* Allocations in one engine: the first refusal that leaves the knob
     armed is past them all. */
  long per = 0;
  for (;; per++)
    {
      dp_alloc_fail_at     = per;
      dp_fft_state_t *e    = dp_fft_create (N, -1, 1);
      const int       done = dp_alloc_fail_at >= 0;
      dp_alloc_fail_at     = -1;
      dp_fft_destroy (e);
      if (done)
        break;
    }
  DP_REQUIRE (per > 0);

  int seen[T + 1] = { 0 }, nulls = 0, bad = 0;
  for (long k = 0; k < per * T + 1; k++)
    {
      dp_alloc_fail_at  = k;
      dp_fft_state_t *f = dp_fft_create (N, -1, T);
      dp_alloc_fail_at  = -1;
      if (!f)
        {
          nulls++;
          continue;
        }
      DP_CHECK (f->threads >= 1 && f->threads <= T);
      if (f->threads >= 1 && f->threads <= T)
        seen[f->threads]++;
      DP_CHECK (thr_call_cf32 (f, x, C, 0, NULL, a) == N * C);
      DP_CHECK (f->last_shares == thr_shares (f, C));
      for (size_t c = 0; c < C; c += 4)
        {
          DP_CHECK (thr_call_cf32 (f, x + c * THR_LEN, 4, 0, NULL, b + c * N)
                    == N * 4);
          DP_CHECK (f->last_shares == 1);
        }
      bad += memcmp (a, b, sizeof *a * N * C) != 0;
      dp_fft_destroy (f);
    }
  printf ("execute_many workers under refused allocations: %ld refusals, "
          "%d failed creates, granted 1/2/3/4 = %d/%d/%d/%d\n",
          per * T + 1, nulls, seen[1], seen[2], seen[3], seen[4]);
  DP_CHECK_MSG (nulls > 0, "a refusal in the instance's own engine is NULL");
  for (int t = 1; t < T; t++)
    DP_CHECK_MSG (seen[t] > 0, "every smaller worker count is reached");
  DP_CHECK_MSG (bad == 0, "a degraded instance still gives its own bytes");
  free (x);
  free (a);
  free (b);

  /* The CF64 lanes come with the first CF64 batch, so a refusal lands
     there: every engine has them or none does, whichever was refused, and
     the split batch still gives the bytes of four sequences a call.  N64 is
     a length whose two paths differ under GCC on both architectures; Clang
     on x86-64 rounds them alike, and there the counts below are the check. */
  enum
  {
    N64 = 40
  };
  double _Complex *x64 = malloc (sizeof *x64 * THR_LEN * C);
  double _Complex *a64 = malloc (sizeof *a64 * N64 * C);
  double _Complex *b64 = malloc (sizeof *b64 * N64 * C);
  DP_REQUIRE (x64 && a64 && b64);
  for (size_t i = 0; i < (size_t)THR_LEN * C; i++)
    x64[i] = (double _Complex)dp_cgauss (&st);
  int with = 0, without = 0, mixed = 0, bad64 = 0;
  for (long k = 0;; k++)
    {
      dp_fft_state_t *f = dp_fft_create (N64, -1, T);
      DP_REQUIRE (f != NULL && f->threads == T);
      /* one sequence runs on the caller, so nothing else is counting */
      dp_alloc_fail_at = k;
      DP_CHECK (thr_call_cf64 (f, x64, 1, 0, NULL, a64) == N64);
      const int past   = dp_alloc_fail_at >= 0;
      dp_alloc_fail_at = -1;
      const int has    = dp_pocketfft_has_lanes_cf64 (f->plan_f64);
      for (int t = 1; t < T; t++)
        mixed += dp_pocketfft_has_lanes_cf64 (f->sub[t - 1]->plan_f64) != has;
      with += has;
      without += !has;
      DP_CHECK (thr_call_cf64 (f, x64, C, 0, NULL, a64) == N64 * C);
      DP_CHECK (f->last_shares == thr_shares (f, C));
      for (size_t c = 0; c < C; c += 4)
        DP_CHECK (
            thr_call_cf64 (f, x64 + c * THR_LEN, 4, 0, NULL, b64 + c * N64)
            == N64 * 4);
      bad64 += memcmp (a64, b64, sizeof *a64 * N64 * C) != 0;
      dp_fft_destroy (f);
      if (past)
        break;
    }
  printf ("  CF64 lanes under refused allocations: %d instances with them, "
          "%d without, %d mixed\n",
          with, without, mixed);
  DP_CHECK_MSG (mixed == 0, "every engine has the CF64 lanes or none does");
  DP_CHECK_MSG (bad64 == 0, "so a refusal changes no byte across workers");
  if (DP_EXPECT_LANES)
    DP_CHECK_MSG (with > 0 && without >= 2 * T,
                  "each engine was refused its scratch and its pair");
  free (x64);
  free (a64);
  free (b64);
  return 0;
}

/* Everything above that refuses an allocation: `test_fft_core --refusals`,
 * a CTest entry of its own (test_fft_refusals).  A build that cannot refuse
 * one reports that entry as skipped, where a line printed by a passing test
 * was counted by nobody (#3821). */
static void
test_refusals (void)
{
  test_many_tile_fallback ();
  DP_CHECK (test_no_alloc_per_transform () == 0);
  DP_CHECK (test_many_threads_degrade () == 0);
  test_cf64_refusals ();
}
#endif

/* ── the split decision ───────────────────────────────────────────────
 * A thread count the caller passes is a switch: above 1, every batch of
 * two groups of four sequences is split, at the shortest length as at a
 * long one, into a share a worker and never fewer than four sequences a
 * share.  Below 8 sequences, and at nthreads = 1 at any count, the call
 * runs on the caller.  last_shares reads what a call used.  Sabotage,
 * each red: ask for a least work a share (the rule this replaced), split
 * from one group, split by sequences and not by groups, ignore the
 * worker count. */
static int
test_many_split_decision (void)
{
  enum
  {
    T   = 4,
    MAX = 4 * T + 4
  };
  static const struct
  {
    size_t count, shares;
  } cs[] = { { 0, 1 },     { 1, 1 },  { 4, 1 },  { 7, 1 },
             { 8, 2 },     { 11, 2 }, { 12, 3 }, { 4 * T - 1, T - 1 },
             { 4 * T, T }, { MAX, T } };
  static const size_t ns[] = { 2, 64, 1024 };
  for (size_t i = 0; i < sizeof ns / sizeof *ns; i++)
    {
      const size_t     n   = ns[i];
      dp_fft_state_t  *f   = dp_fft_create (n, -1, T);
      dp_fft_state_t  *one = dp_fft_create (n, -1, 1);
      float _Complex  *g   = calloc (MAX * n, sizeof *g);
      float _Complex  *o   = calloc (MAX * n, sizeof *o);
      double _Complex *g64 = calloc (MAX * n, sizeof *g64);
      double _Complex *o64 = calloc (MAX * n, sizeof *o64);
      DP_REQUIRE (f && one && g && o && g64 && o64);
      DP_REQUIRE (f->threads == T && one->threads == 1);
      for (size_t k = 0; k < sizeof cs / sizeof *cs; k++)
        {
          const size_t c = cs[k].count;
          (void)dp_fft_execute_many_cf32 (f, g, n, c, 1, (ptrdiff_t)n, NULL, o,
                                          1, (ptrdiff_t)n, c * n);
          DP_CHECK_MSG (f->last_shares == cs[k].shares,
                        "a call's shares follow its count alone (cf32)");
          (void)dp_fft_execute_many_cf64 (f, g64, n, c, 1, (ptrdiff_t)n, NULL,
                                          o64, 1, (ptrdiff_t)n, c * n);
          DP_CHECK_MSG (f->last_shares == cs[k].shares,
                        "a call's shares follow its count alone (cf64)");
          (void)dp_fft_execute_many_cf32 (one, g, n, c, 1, (ptrdiff_t)n, NULL,
                                          o, 1, (ptrdiff_t)n, c * n);
          DP_CHECK_MSG (one->last_shares == 1, "nthreads = 1 is off");
        }
      free (g);
      free (o);
      free (g64);
      free (o64);
      dp_fft_destroy (f);
      dp_fft_destroy (one);
    }
  return 0;
}

int
main (int argc, char **argv)
{
  if (argc > 1)
    {
      DP_REQUIRE (argc == 2 && strcmp (argv[1], "--refusals") == 0);
#ifdef DP_ALLOC_INJECT
      test_refusals ();
#else
      DP_CHECK_MSG (0, "--refusals needs a build that can refuse");
#endif
      DP_TEST_END ("test_fft_core --refusals");
    }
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
  test_many_adjacent ();
  test_many_alone_decision ();
  test_many_refusals ();
  DP_CHECK (test_many_lane_build () == 0);
  DP_CHECK (test_many_place () == 0);
  DP_CHECK (test_many_cf64_against_one () == 0);
  test_many_underflow ();
  DP_CHECK (test_many_width_cf64 () == 0);
  DP_CHECK (test_many_threads () == 0);
  DP_CHECK (test_many_threads_lanes_cf32 () == 0);
  DP_CHECK (test_many_threads_lanes_cf64 () == 0);
  DP_CHECK (test_many_split_decision () == 0);

  printf ("execute_many (many) and execute (one) against the exact DFT, "
          "worst per length, u sum|x w| (pin %.1f):\n",
          MANY_PIN);
  for (size_t i = 0; i < many_ntab; i++)
    printf ("  %-9s n %5zu: %.3f of B %5.1f (%.0fx under)\n", many_tab[i].suf,
            many_tab[i].n, many_tab[i].worst, many_tab[i].bound,
            many_tab[i].bound / many_tab[i].worst);
  printf ("execute_many: worst error %.3f u sum|x w| (pin %.1f)\n", many_worst,
          MANY_PIN);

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

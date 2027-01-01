/* dp_simd.h's composite reductions: dp_dot_rows_f32 against a long double
   oracle over lengths on both sides of the SIMD width, with negative
   controls that show the tolerance rejects a wrong row and a swapped
   real/imaginary reading. */
#include "dp_rng_test.h"
#include "dp_test.h"

#include "doppler/dp_simd.h"

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* A fixed xorshift stream, so every run tests the same inputs and a failure
   reproduces without a seed to remember. dp_xs32 is the shared generator the
   private-generator gate names; it never reaches the zero state. */
static uint32_t rng_state = 12345u;

static float
lcg_unit (void)
{
  return (float)((int32_t)dp_xs32 (&rng_state) >> 8) / (float)(1 << 23);
}

/* Oracle: each dot in long double, with each part's magnitude sum, which sets
   its tolerance. Holds nothing in common with the kernel's lane order. */
static void
oracle (const float *x_re, const float *x_im, const float *rows, size_t nrows,
        size_t n, long double *re, long double *im, long double *m_re,
        long double *m_im)
{
  for (size_t r = 0; r < nrows; r++)
    {
      long double sr = 0.0L, si = 0.0L, mr = 0.0L, mi = 0.0L;
      for (size_t i = 0; i < n; i++)
        {
          const long double k = rows[r * n + i];
          sr += (long double)x_re[i] * k;
          si += (long double)x_im[i] * k;
          mr += fabsl ((long double)x_re[i] * k);
          mi += fabsl ((long double)x_im[i] * k);
        }
      re[r]   = sr;
      im[r]   = si;
      m_re[r] = mr;
      m_im[r] = mi;
    }
}

/* The header's bound on one output: n eps times the sum of the magnitudes of
   its own products. */
static long double
bound (long double mag, size_t n)
{
  return (long double)n * FLT_EPSILON * mag;
}

static int
within_bound (double got, long double want, long double mag, size_t n)
{
  return fabsl ((long double)got - want) <= bound (mag, n);
}

/* Two ways to the same dot product, each within the bound of the exact sum:
   the sum of both bounds apart. */
static int
same_dot (double a, double b, long double mag, size_t n)
{
  return fabsl ((long double)a - b) <= 2.0L * bound (mag, n);
}

/* Each allocation carries one spare byte: malloc (0) may return NULL, and
   the zero-length case must still have buffers to hand the kernel. */
static int
check_case (size_t nrows, size_t n)
{
  float       *x_re = malloc (n * sizeof *x_re + 1);
  float       *x_im = malloc (n * sizeof *x_im + 1);
  float       *rows = malloc (nrows * n * sizeof *rows + 1);
  float       *o_re = malloc (nrows * sizeof *o_re + 1);
  float       *o_im = malloc (nrows * sizeof *o_im + 1);
  long double *w_re = malloc (nrows * sizeof *w_re + 1);
  long double *w_im = malloc (nrows * sizeof *w_im + 1);
  long double *m_re = malloc (nrows * sizeof *m_re + 1);
  long double *m_im = malloc (nrows * sizeof *m_im + 1);
  int          ok   = 1;

  for (size_t i = 0; i < n; i++)
    {
      x_re[i] = lcg_unit ();
      x_im[i] = lcg_unit ();
    }
  for (size_t i = 0; i < nrows * n; i++)
    rows[i] = lcg_unit ();

  dp_dot_rows_f32 (x_re, x_im, rows, nrows, n, o_re, o_im);
  oracle (x_re, x_im, rows, nrows, n, w_re, w_im, m_re, m_im);

  for (size_t r = 0; r < nrows; r++)
    {
      ok &= within_bound (o_re[r], w_re[r], m_re[r], n);
      ok &= within_bound (o_im[r], w_im[r], m_im[r], n);
    }

  free (x_re);
  free (x_im);
  free (rows);
  free (o_re);
  free (o_im);
  free (w_re);
  free (w_im);
  free (m_re);
  free (m_im);
  return ok;
}

int
main (void)
{
  /* lengths straddle the SIMD width (4 on NEON and SSE, 8 on AVX2, 16 on
     AVX-512): none, one, a partial vector, exactly one vector, and the
     multi-vector bulk with a scalar tail. */
  static const size_t lens[] = { 0, 1, 3, 4, 5, 8, 17, 33, 800 };
  /* row counts straddle the group of four: one and two are the remainder
     alone, four is exactly one group, five is a group and one remainder row,
     and nine is two groups and a remainder. */
  static const size_t rowc[] = { 1, 2, 3, 4, 5, 6, 7, 9 };
  int                 all    = 1;
  for (size_t a = 0; a < sizeof lens / sizeof lens[0]; a++)
    for (size_t b = 0; b < sizeof rowc / sizeof rowc[0]; b++)
      all &= check_case (rowc[b], lens[a]);
  DP_CHECK_MSG (all, "dp_dot_rows_f32 within the bound on every case");

  /* Row independence: row r of a nine-row call and the same row alone
     (nrows = 1) are each within the header's bound of the exact sum, and
     within both bounds of each other. Nine rows put rows 0 to 7 in groups and
     row 8 in the remainder, so both paths are on the comparison. The lengths
     are whole vectors at every SIMD width (32, 64, 800), at some (4, 8), and
     with a scalar tail at every one (13, 15, 799). Equal bits are not asked
     for: Clang 23 orders a lone row's sum differently at 4, 8, 32, 64 and 800
     in the portable build.
     What the comparison refuses: the row alone without its largest product,
     and the neighboring row. */
  {
    enum
    {
      NMAX   = 800,
      R      = 9,
      TRIALS = 64
    };
    static const size_t ns[] = { 4, 8, 13, 15, 32, 64, 799, 800 };
    static float        x_re[NMAX], x_im[NMAX], rows[R * NMAX];
    static float        big_re[R], big_im[R], one_re[1], one_im[1];
    static long double  w_re[R], w_im[R], m_re[R], m_im[R];
    for (size_t k = 0; k < sizeof ns / sizeof ns[0]; k++)
      {
        const size_t N     = ns[k];
        int          exact = 1, same = 1, short_of_one = 0, next_row = 0;
        for (int t = 0; t < TRIALS; t++)
          {
            for (size_t i = 0; i < N; i++)
              {
                x_re[i] = lcg_unit ();
                x_im[i] = lcg_unit ();
              }
            for (size_t i = 0; i < R * N; i++)
              rows[i] = lcg_unit ();
            dp_dot_rows_f32 (x_re, x_im, rows, R, N, big_re, big_im);
            oracle (x_re, x_im, rows, R, N, w_re, w_im, m_re, m_im);
            for (size_t r = 0; r < R; r++)
              {
                float *row = rows + r * N;
                dp_dot_rows_f32 (x_re, x_im, row, 1, N, one_re, one_im);
                exact &= within_bound (big_re[r], w_re[r], m_re[r], N)
                         && within_bound (big_im[r], w_im[r], m_im[r], N)
                         && within_bound (one_re[0], w_re[r], m_re[r], N)
                         && within_bound (one_im[0], w_im[r], m_im[r], N);
                same &= same_dot (one_re[0], big_re[r], m_re[r], N)
                        && same_dot (one_im[0], big_im[r], m_im[r], N);
                next_row
                    += same_dot (one_re[0], big_re[(r + 1) % R], m_re[r], N);
                size_t top = 0;
                for (size_t i = 1; i < N; i++)
                  if (fabsf (x_re[i] * row[i]) > fabsf (x_re[top] * row[top]))
                    top = i;
                row[top] = 0.0f;
                dp_dot_rows_f32 (x_re, x_im, row, 1, N, one_re, one_im);
                short_of_one += same_dot (one_re[0], big_re[r], m_re[r], N);
              }
          }
        printf ("  %zu long: %d of %d rows pass short of a product, %d as "
                "their neighbor\n",
                N, short_of_one, TRIALS * R, next_row);
        DP_CHECK_MSG (exact, "a row alone and in a nine-row call are both "
                             "within the bound of the exact sum");
        DP_CHECK_MSG (same, "and within both bounds of each other");
        DP_CHECK_MSG (!short_of_one, "a row short of a product is not");
        /* Two dots of 800 products may lie within both bounds by chance. */
        DP_CHECK_MSG (next_row * 50 < TRIALS * R, "nor the neighboring row");
      }
  }

  /* Negative control 1: reading row r+1 for row r is a different number,
     and the bound must refuse it. A tolerance wide enough to accept a
     neighbouring row would pass a row-indexing bug. */
  {
    enum
    {
      N = 800,
      R = 2
    };
    float       x_re[N], x_im[N], rows[R * N], o_re[R], o_im[R];
    long double w_re[R], w_im[R], m_re[R], m_im[R];
    for (size_t i = 0; i < N; i++)
      {
        x_re[i] = lcg_unit ();
        x_im[i] = lcg_unit ();
      }
    for (size_t i = 0; i < R * N; i++)
      rows[i] = lcg_unit ();
    dp_dot_rows_f32 (x_re, x_im, rows, 1, N, o_re, o_im);
    oracle (x_re, x_im, rows + N, 1, N, w_re, w_im, m_re, m_im);
    DP_CHECK (!within_bound (o_re[0], w_re[0], m_re[0], N));
  }

  /* Negative control 2: the real and imaginary readings are different
     numbers. Swapping them must be refused, so the bound actually
     separates the two parts. */
  {
    enum
    {
      N = 33,
      R = 1
    };
    float       x_re[N], x_im[N], rows[R * N], o_re[R], o_im[R];
    long double w_re[R], w_im[R], m_re[R], m_im[R];
    for (size_t i = 0; i < N; i++)
      {
        x_re[i] = lcg_unit ();
        x_im[i] = lcg_unit ();
      }
    for (size_t i = 0; i < R * N; i++)
      rows[i] = lcg_unit ();
    dp_dot_rows_f32 (x_re, x_im, rows, R, N, o_re, o_im);
    oracle (x_re, x_im, rows, R, N, w_re, w_im, m_re, m_im);
    DP_CHECK (!within_bound (o_im[0], w_re[0], m_re[0], N));
  }

  /* Canary: a remainder of two or three is padded into a group whose spare
     outputs go to a dump. Its spare slots must never reach the caller's
     buffer, so out_re and out_im carry guard elements past nrows, and those
     must hold the sentinel after the call. A dump aimed at out + nrows writes
     the guard and turns this red. */
  {
    enum
    {
      N = 37,
      G = 4
    };
    const float sentinel  = 1234.5f;
    int         guards_ok = 1;
    for (size_t nrows = 2; nrows <= 3; nrows++)
      {
        float x_re[N], x_im[N], rows[3 * N];
        float out_re[3 + G], out_im[3 + G];
        for (size_t i = 0; i < N; i++)
          {
            x_re[i] = lcg_unit ();
            x_im[i] = lcg_unit ();
          }
        for (size_t i = 0; i < 3 * N; i++)
          rows[i] = lcg_unit ();
        for (size_t g = 0; g < G; g++)
          {
            out_re[nrows + g] = sentinel;
            out_im[nrows + g] = sentinel;
          }
        dp_dot_rows_f32 (x_re, x_im, rows, nrows, N, out_re, out_im);
        for (size_t g = 0; g < G; g++)
          {
            guards_ok &= out_re[nrows + g] == sentinel;
            guards_ok &= out_im[nrows + g] == sentinel;
          }
      }
    DP_CHECK_MSG (guards_ok,
                  "padded remainder writes no element past nrows (canary)");
  }

  /* Edge cases: zero rows writes nothing, zero length writes zeros. */
  {
    float x_re[1] = { 2.0f }, x_im[1] = { 3.0f }, rows[1] = { 5.0f };
    float o_re[1] = { -1.0f }, o_im[1] = { -1.0f };
    dp_dot_rows_f32 (x_re, x_im, rows, 0, 1, o_re, o_im);
    DP_CHECK (o_re[0] == -1.0f && o_im[0] == -1.0f);
    dp_dot_rows_f32 (x_re, x_im, rows, 1, 0, o_re, o_im);
    DP_CHECK (o_re[0] == 0.0f && o_im[0] == 0.0f);
  }

  DP_TEST_END ("test_dp_simd");
}

/**
 * @file test_dft_matrix_core.c
 * @brief Pins for the matrix DFT object's claims (docs/design/matrix-dft.md).
 *
 * Each claim has a test, and each test has a case it rejects. The oracle is a
 * long-double direct sum written here, not an FFT. The negative controls show
 * that the tolerance and the assertions can fail, so a green run is evidence.
 */
#include "dft_matrix_oracle.h"
#include "dp_chunk_inv.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"

#include "doppler/dft_matrix/dft_matrix_core.h"
#include "doppler/dp_complex.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Sentinel written past the output, to catch any write beyond max_out. */
#define GUARD_VAL 1234.5f
#define GUARD_LEN 8

/* ── inputs and oracle ─────────────────────────────────────────────────── */

/** Deterministic input in [-1, 1), so every run sees the same section. */
static void
fill_input (float _Complex *x, size_t n, uint32_t seed)
{
  uint32_t s = seed;
  for (size_t i = 0; i < n; i++)
    {
      const float re = (float)((int32_t)dp_xs32 (&s) >> 8) / (float)(1 << 23);
      const float im = (float)((int32_t)dp_xs32 (&s) >> 8) / (float)(1 << 23);
      x[i]           = re + I * im;
    }
}

/** The bound of decision 5 at test sizes: a few `u` per term, times A. */
static double
bound (size_t ly, size_t lx, double amag)
{
  return 2.0 * (double)(ly + lx + 8) * (double)FLT_EPSILON * amag;
}

/* The largest deviation between an output and the oracle, relative to the
 * bound for its bin. A value above 1 is a failure. */
static double
worst_ratio (const float _Complex *got, const long double *yre,
             const long double *yim, const long double *a, size_t n, size_t ly,
             size_t lx)
{
  double worst = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double dr    = (double)crealf (got[i]) - (double)yre[i];
      const double di    = (double)cimagf (got[i]) - (double)yim[i];
      const double dev   = sqrt (dr * dr + di * di);
      const double tol   = bound (ly, lx, (double)a[i]);
      const double ratio = dev / tol;
      if (ratio > worst)
        worst = ratio;
    }
  return worst;
}

/* ── the sweep geometry ────────────────────────────────────────────────── */

/* Odd and even counts on both axes, one and several bins. 8 and 9 are past
 * the four-row group, so the padded remainder and the full group both run. */
static const size_t COUNTS[] = { 1, 2, 3, 4, 5, 9 };
#define N_COUNTS (sizeof COUNTS / sizeof COUNTS[0])

/* Off-grid centres: neither lands on a bin of the FFT grid of its length. */
#define FC_R 0.3137
#define DF_R 0.0717
#define FC_C 0.2291
#define DF_C 0.1103

static dp_dft_axis_t
axis (double fc, double df, size_t count)
{
  dp_dft_axis_t a = { fc, df, count };
  return a;
}

/* ── claim: every bin agrees with the direct sum, odd and even, both signs ─
 */

static int
test_oracle_sweep (void)
{
  static const size_t SIZES[][2] = { { 4, 8 }, { 3, 5 }, { 1, 1 }, { 5, 2 } };
  for (size_t si = 0; si < sizeof SIZES / sizeof SIZES[0]; si++)
    {
      const size_t ly = SIZES[si][0], lx = SIZES[si][1];
      float _Complex x[5 * 8];
      fill_input (x, ly * lx, 7u + (uint32_t)si);
      for (int sign = -1; sign <= 1; sign += 2)
        for (size_t ir = 0; ir < N_COUNTS; ir++)
          for (size_t ic = 0; ic < N_COUNTS; ic++)
            {
              const size_t           nr = COUNTS[ir], nc = COUNTS[ic];
              dp_dft_matrix_state_t *s
                  = dp_dft_matrix_create (ly, lx, axis (FC_R, DF_R, nr),
                                          axis (FC_C, DF_C, nc), sign, 1);
              DP_REQUIRE (s != NULL);
              float _Complex y[9 * 9];
              const size_t got
                  = dp_dft_matrix_execute (s, x, ly * lx, lx, y, nr * nc);
              DP_CHECK_MSG (got == nr * nc, "sweep returns R * C");
              long double yr[81], yi[81], a[81];
              oracle (x, lx, ly, lx, FC_R, DF_R, nr, FC_C, DF_C, nc, sign, yr,
                      yi, a);
              const double w = worst_ratio (y, yr, yi, a, nr * nc, ly, lx);
              DP_CHECK_MSG (w <= 1.0,
                            "every bin is within the decision-5 bound");
              dp_dft_matrix_destroy (s);
            }
    }
  return 0;
}

/* ── claim: the test can fail. A wrong bin or a wrong sign is outside it ───
 */

static int
test_negative_controls (void)
{
  const size_t ly = 4, lx = 8, nr = 3, nc = 5;
  float _Complex x[4 * 8];
  fill_input (x, ly * lx, 99u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);
  float _Complex y[15];
  DP_REQUIRE (dp_dft_matrix_execute (s, x, ly * lx, lx, y, nr * nc)
              == nr * nc);

  /* A bin shifted by one spacing is a different DFT. The oracle must see
   * it: its worst ratio is far above the bound, or the sweep is vacuous. */
  long double yr[15], yi[15], a[15];
  oracle (x, lx, ly, lx, FC_R, DF_R, nr, FC_C + DF_C, DF_C, nc, -1, yr, yi, a);
  DP_CHECK_MSG (worst_ratio (y, yr, yi, a, nr * nc, ly, lx) > 1.0,
                "a column shifted by one spacing is outside the bound");

  /* The conjugate sign is also a different transform. */
  oracle (x, lx, ly, lx, FC_R, DF_R, nr, FC_C, DF_C, nc, +1, yr, yi, a);
  DP_CHECK_MSG (worst_ratio (y, yr, yi, a, nr * nc, ly, lx) > 1.0,
                "the inverse sign is outside the bound");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: the two stage orders agree with the oracle and each other ───────
 */

static int
test_stage_orders_agree (void)
{
  const size_t ly = 5, lx = 9, nr = 4, nc = 3;
  float _Complex x[5 * 9];
  fill_input (x, ly * lx, 13u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);
  float _Complex xf[12], yf[12];
  DP_REQUIRE (dp_dft_matrix_execute_order (s, x, ly * lx, lx, xf, nr * nc, 1)
              == nr * nc);
  DP_REQUIRE (dp_dft_matrix_execute_order (s, x, ly * lx, lx, yf, nr * nc, 0)
              == nr * nc);
  long double yr[12], yi[12], a[12];
  oracle (x, lx, ly, lx, FC_R, DF_R, nr, FC_C, DF_C, nc, -1, yr, yi, a);
  DP_CHECK_MSG (worst_ratio (xf, yr, yi, a, nr * nc, ly, lx) <= 1.0,
                "stage x first is within the bound");
  DP_CHECK_MSG (worst_ratio (yf, yr, yi, a, nr * nc, ly, lx) <= 1.0,
                "stage y first is within the bound");

  /* The two orders differ by rounding only, so they agree within twice the
   * bound. The formula picks one of them, and this is why either is safe. */
  double worst = 0.0;
  for (size_t i = 0; i < nr * nc; i++)
    {
      const double dr = (double)crealf (xf[i]) - (double)crealf (yf[i]);
      const double di = (double)cimagf (xf[i]) - (double)cimagf (yf[i]);
      const double r
          = sqrt (dr * dr + di * di) / (2.0 * bound (ly, lx, (double)a[i]));
      if (r > worst)
        worst = r;
    }
  DP_CHECK_MSG (worst <= 1.0, "the two stage orders agree within the bound");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: retune then execute equals a fresh create, bit for bit ──────── */

static int
test_retune_equals_fresh_create (void)
{
  const size_t ly = 4, lx = 6, nr = 3, nc = 4;
  float _Complex x[4 * 6], y_re[12], y_fresh[12];
  fill_input (x, ly * lx, 21u);

  dp_dft_matrix_state_t *a = dp_dft_matrix_create (
      ly, lx, axis (0.11, DF_R, nr), axis (0.42, DF_C, nc), -1, 1);
  DP_REQUIRE (a != NULL);
  dp_dft_matrix_retune (a, FC_R, FC_C);
  DP_REQUIRE (dp_dft_matrix_execute (a, x, ly * lx, lx, y_re, nr * nc)
              == nr * nc);

  dp_dft_matrix_state_t *b = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (b != NULL);
  DP_REQUIRE (dp_dft_matrix_execute (b, x, ly * lx, lx, y_fresh, nr * nc)
              == nr * nc);

  DP_CHECK_MSG (memcmp (y_re, y_fresh, sizeof y_re) == 0,
                "retuned output equals a fresh create, bit for bit");
  dp_dft_matrix_destroy (a);
  dp_dft_matrix_destroy (b);
  return 0;
}

/* ── claim: a reset returns the centres given at create ─────────────────── */

static int
test_reset_restores_create_centres (void)
{
  const size_t ly = 3, lx = 5, nr = 2, nc = 3;
  float _Complex x[15], before[6], after[6];
  fill_input (x, ly * lx, 31u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (dp_dft_matrix_execute (s, x, ly * lx, lx, before, nr * nc)
              == nr * nc);
  dp_dft_matrix_retune (s, 0.4, 0.05);
  dp_dft_matrix_reset (s);
  DP_REQUIRE (dp_dft_matrix_execute (s, x, ly * lx, lx, after, nr * nc)
              == nr * nc);
  DP_CHECK_MSG (memcmp (before, after, sizeof before) == 0,
                "reset restores the create centres");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: the flat constructor is the struct constructor ─────────────── */

static int
test_flat_equals_struct_create (void)
{
  const size_t ly = 4, lx = 5, nr = 3, nc = 2;
  float _Complex x[20], y_struct[6], y_flat[6];
  fill_input (x, ly * lx, 41u);
  dp_dft_matrix_state_t *a = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  dp_dft_matrix_state_t *b = dp_dft_matrix_create_flat (ly, lx, FC_R, DF_R, nr,
                                                        FC_C, DF_C, nc, -1, 1);
  DP_REQUIRE (a != NULL && b != NULL);
  DP_REQUIRE (dp_dft_matrix_execute (a, x, ly * lx, lx, y_struct, 6) == 6);
  DP_REQUIRE (dp_dft_matrix_execute (b, x, ly * lx, lx, y_flat, 6) == 6);
  DP_CHECK_MSG (memcmp (y_struct, y_flat, sizeof y_struct) == 0,
                "flat and struct creates give bit-identical output");
  dp_dft_matrix_destroy (a);
  dp_dft_matrix_destroy (b);
  return 0;
}

/* ── claim: a stride reads the same section as a contiguous copy ───────────
 */

static int
test_stride_reads_a_window (void)
{
  const size_t ly = 3, lx = 4, nr = 2, nc = 3, stride = 11;
  float _Complex wide[3 * 11], packed[12], y_wide[6], y_pack[6];
  fill_input (wide, sizeof wide / sizeof wide[0], 51u);
  for (size_t y = 0; y < ly; y++)
    for (size_t x = 0; x < lx; x++)
      packed[y * lx + x] = wide[y * stride + x];

  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);
  /* Both stage orders read the strided input, since the formula picks one
   * for this geometry and the other path must be exercised too. */
  for (int xf = 0; xf <= 1; xf++)
    {
      DP_REQUIRE (dp_dft_matrix_execute_order (s, wide,
                                               sizeof wide / sizeof wide[0],
                                               stride, y_wide, 6, xf)
                  == 6);
      DP_REQUIRE (
          dp_dft_matrix_execute_order (s, packed, ly * lx, lx, y_pack, 6, xf)
          == 6);
      DP_CHECK_MSG (memcmp (y_wide, y_pack, sizeof y_wide) == 0,
                    "a strided window equals its contiguous copy in both "
                    "stage orders, bit for bit");
    }
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: at Lx = 1 a stride is still the same section, bit for bit ─────
 */

/* With one column, the packed block is a unit-stride column and a strided
 * block is not: the y stage reads the column at stride 1 in one case and at
 * the row stride in the other. A mix loop that the compiler versions by
 * stride, contracting multiply-adds differently in each version, changes
 * the last bits here and nowhere a window is wider than one column. The
 * first case is the one the review found; the rest are drawn at random. */
#define LX1_CASES 2000

static int
test_stride_lx1_is_bit_exact (void)
{
  uint32_t rng      = 0x5eedf00du;
  int      mismatch = 0;
  for (int t = 0; t < LX1_CASES && !mismatch; t++)
    {
      size_t ly = 6, nr = 9, nc = 2, stride = 4;
      int    sign = -1;
      double fcr = FC_R, dfr = DF_R, fcc = FC_C, dfc = DF_C;
      if (t > 0)
        {
          ly     = 1 + dp_xs32 (&rng) % 64;
          nr     = 1 + dp_xs32 (&rng) % 17;
          nc     = 1 + dp_xs32 (&rng) % 5;
          stride = 2 + dp_xs32 (&rng) % 15;
          sign   = (dp_xs32 (&rng) & 1u) ? 1 : -1;
          fcr    = (double)(int32_t)dp_xs32 (&rng) / 4294967296.0;
          dfr    = (double)(dp_xs32 (&rng) % 100000u + 1u) / 1.0e6;
          fcc    = (double)(int32_t)dp_xs32 (&rng) / 4294967296.0;
          dfc    = (double)(dp_xs32 (&rng) % 100000u + 1u) / 1.0e6;
        }
      const size_t    n_wide = (ly - 1) * stride + 1, nout = nr * nc;
      float _Complex *wide   = malloc (n_wide * sizeof *wide);
      float _Complex *packed = malloc (ly * sizeof *packed);
      float _Complex *y_wide = malloc (nout * sizeof *y_wide);
      float _Complex *y_pack = malloc (nout * sizeof *y_pack);
      DP_REQUIRE (wide && packed && y_wide && y_pack);
      fill_input (wide, n_wide, 9000u + (uint32_t)t);
      for (size_t y = 0; y < ly; y++)
        packed[y] = wide[y * stride];

      dp_dft_matrix_state_t *s = dp_dft_matrix_create (
          ly, 1, axis (fcr, dfr, nr), axis (fcc, dfc, nc), sign, 1);
      DP_REQUIRE (s != NULL);
      /* -1 lets the formula pick; 0 and 1 force each stage order. */
      for (int order = -1; order <= 1 && !mismatch; order++)
        {
          DP_REQUIRE (dp_dft_matrix_execute_order (s, wide, n_wide, stride,
                                                   y_wide, nout, order)
                      == nout);
          DP_REQUIRE (dp_dft_matrix_execute_order (s, packed, ly, 1, y_pack,
                                                   nout, order)
                      == nout);
          if (memcmp (y_wide, y_pack, nout * sizeof *y_wide) != 0)
            {
              mismatch = 1;
              printf ("  Lx = 1 stride case %d differs: ly %zu R %zu C %zu "
                      "sign %d stride %zu order %d\n",
                      t, ly, nr, nc, sign, stride, order);
            }
        }
      dp_dft_matrix_destroy (s);
      free (wide);
      free (packed);
      free (y_wide);
      free (y_pack);
    }
  DP_CHECK_MSG (!mismatch, "at Lx = 1 a strided column equals its packed "
                           "copy, bit for bit, over every random case");
  return 0;
}

/* ── claim: the phasor's phase reduction is exact ────────────────────────
 */

/* A 1 x 2 section with an impulse at n = 1 and one bin per axis puts the
 * column phasor a[1] = exp(sign j 2 pi fc) straight into the output: the row
 * stage and the kernel multiply by exact ones. Two centres hold the
 * reduction cyc - rint(cyc):
 *
 * - fc = -1e-20: exactly reduced, the phase is -2 pi 1e-20 and the
 *   imaginary part about 6.3e-20. Reduced by floor, 1 - 1e-20 rounds to 1,
 *   the phase to 2 pi, and the imaginary part to about 2.4e-16.
 * - fc = 2^40 + 1/8: reduced, the phase is pi / 4. Not reduced, 2 pi times
 *   1.1e12 rounds by about 1e-3 radians, far past a float's precision. */
static int
test_phasor_reduction_is_exact (void)
{
  const float _Complex x[2] = { 0.0f, 1.0f };
  float _Complex y[1];

  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      1, 2, axis (0.0, 0.1, 1), axis (-1e-20, 0.1, 1), -1, 1);
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (dp_dft_matrix_execute (s, x, 2, 0, y, 1) == 1);
  const double want_im = sin (2.0 * 3.14159265358979323846 * 1e-20);
  DP_CHECK_MSG (fabs ((double)cimagf (y[0]) - want_im) <= 1e-6 * want_im,
                "a tiny negative centre's phase is reduced exactly");
  dp_dft_matrix_destroy (s);

  const double fc = 1099511627776.125; /* 2^40 + 1/8, exact in double */
  s = dp_dft_matrix_create (1, 2, axis (0.0, 0.1, 1), axis (fc, 0.1, 1), -1,
                            1);
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (dp_dft_matrix_execute (s, x, 2, 0, y, 1) == 1);
  const double r = sqrt (0.5); /* exp(-j pi / 4) */
  DP_CHECK_MSG (fabs ((double)crealf (y[0]) - r) <= 1e-6
                    && fabs ((double)cimagf (y[0]) + r) <= 1e-6,
                "a large centre's phase is reduced before the 2 pi multiply");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: stride 0 selects the contiguous block, bit for bit ─────────── */

static int
test_stride_zero_is_contiguous (void)
{
  const size_t ly = 3, lx = 4, nr = 2, nc = 3;
  float _Complex x[12], y0[6], yl[6];
  fill_input (x, ly * lx, 81u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (dp_dft_matrix_execute (s, x, ly * lx, 0, y0, 6) == 6);
  DP_REQUIRE (dp_dft_matrix_execute (s, x, ly * lx, lx, yl, 6) == 6);
  DP_CHECK_MSG (memcmp (y0, yl, sizeof y0) == 0,
                "stride 0 and stride Lx give bit-identical output");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── refusals: each condition refuses, and writes nothing ───────────────── */

/* Run one execute with @p n_in, @p stride and @p max_out, and check it
 * refused with SIZE_MAX and left the output's guard region untouched. */
static void
expect_refusal (dp_dft_matrix_state_t *s, const float _Complex *in,
                size_t n_in, size_t stride, size_t max_out, const char *what)
{
  float _Complex out[6 + GUARD_LEN];
  for (size_t i = 0; i < 6 + GUARD_LEN; i++)
    out[i] = GUARD_VAL + I * GUARD_VAL;
  const size_t got = dp_dft_matrix_execute (s, in, n_in, stride, out, max_out);
  /* Both parts are compared: a write of only the imaginary part is a write. */
  int untouched = 1;
  for (size_t i = 0; i < 6 + GUARD_LEN; i++)
    if (crealf (out[i]) != GUARD_VAL || cimagf (out[i]) != GUARD_VAL)
      untouched = 0;
  DP_CHECK_MSG (got == SIZE_MAX, what);
  DP_CHECK_MSG (untouched, "a refusal writes nothing");
}

static int
test_refusals (void)
{
  const size_t ly = 3, lx = 4, nr = 2, nc = 3;
  float _Complex x[3 * 4];
  fill_input (x, ly * lx, 61u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);

  /* A stride between 1 and Lx - 1: rows would overlap. 0 is not refused,
   * it selects Lx (tested above). */
  expect_refusal (s, x, ly * lx, lx - 1, nr * nc,
                  "a stride below Lx is refused");

  /* A stride so large that (Ly - 1) * stride wraps size_t. */
  expect_refusal (s, x, SIZE_MAX, SIZE_MAX / 2 + 1, nr * nc,
                  "an overflowing row extent is refused");

  /* One sample short of the last row's end. */
  expect_refusal (s, x, ly * lx - 1, lx, nr * nc, "a short input is refused");

  /* One bin short of the output. */
  expect_refusal (s, x, ly * lx, lx, nr * nc - 1, "a short output is refused");

  /* The accepted boundary still runs: exactly the input and output. */
  float _Complex out[6];
  DP_CHECK_MSG (dp_dft_matrix_execute (s, x, ly * lx, lx, out, 6) == 6,
                "the exact input and output lengths are accepted");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: a roomy output gets R * C bins and nothing past them ───────────
 */

/* max_out larger than R * C is accepted, R * C is returned, and every slot
 * from R * C on keeps its guard, in both parts, in every stage order. */
static int
test_roomy_output_is_not_written_past_nout (void)
{
  const size_t ly = 3, lx = 4, nr = 2, nc = 3, nout = nr * nc;
  float _Complex x[3 * 4], out[6 + GUARD_LEN];
  fill_input (x, ly * lx, 63u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
  DP_REQUIRE (s != NULL);
  for (int order = -1; order <= 1; order++)
    {
      for (size_t i = 0; i < nout + GUARD_LEN; i++)
        out[i] = GUARD_VAL + I * GUARD_VAL;
      const size_t got
          = order < 0 ? dp_dft_matrix_execute (s, x, ly * lx, lx, out,
                                               nout + GUARD_LEN)
                      : dp_dft_matrix_execute_order (s, x, ly * lx, lx, out,
                                                     nout + GUARD_LEN, order);
      DP_CHECK_MSG (got == nout, "a roomy output returns R * C");
      int untouched = 1;
      for (size_t i = nout; i < nout + GUARD_LEN; i++)
        if (crealf (out[i]) != GUARD_VAL || cimagf (out[i]) != GUARD_VAL)
          untouched = 0;
      DP_CHECK_MSG (untouched, "nothing is written past R * C");
    }
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: the cost formula picks the cheaper order, a tie runs x first ──
 */

/* x first costs Ly C (Lx + R), y first Lx R (Ly + C). execute must give the
 * bits of the order the formula names. Each geometry first requires that
 * the two orders differ in some bit, or the comparison could not tell them
 * apart. */
static int
test_cost_formula_and_tie (void)
{
  static const struct
  {
    size_t      ly, lx, nr, nc;
    int         x_first;
    const char *what;
  } geo[] = {
    /* 6*2*(9+7)=192 vs 9*7*(6+2)=504: x first. */
    { 6, 9, 7, 2, 1, "x first when it costs less" },
    /* 9*7*(6+2)=504 vs 6*2*(9+7)=192: y first. */
    { 9, 6, 2, 7, 0, "y first when it costs less" },
    /* 8*5*(8+5)=520 both ways: the tie runs x first. */
    { 8, 8, 5, 5, 1, "a tie runs x first" },
  };
  for (size_t g = 0; g < sizeof geo / sizeof geo[0]; g++)
    {
      const size_t    ly = geo[g].ly, lx = geo[g].lx, nr = geo[g].nr,
                      nc = geo[g].nc, n = ly * lx, nout = nr * nc;
      float _Complex *x  = malloc (n * sizeof *x);
      float _Complex *ya = malloc (nout * sizeof *ya);
      float _Complex *yx = malloc (nout * sizeof *yx);
      float _Complex *yy = malloc (nout * sizeof *yy);
      DP_REQUIRE (x && ya && yx && yy);
      fill_input (x, n, 700u + (uint32_t)g);
      dp_dft_matrix_state_t *s = dp_dft_matrix_create (
          ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), -1, 1);
      DP_REQUIRE (s != NULL);
      DP_REQUIRE (dp_dft_matrix_execute (s, x, n, lx, ya, nout) == nout);
      DP_REQUIRE (dp_dft_matrix_execute_order (s, x, n, lx, yx, nout, 1)
                  == nout);
      DP_REQUIRE (dp_dft_matrix_execute_order (s, x, n, lx, yy, nout, 0)
                  == nout);
      DP_REQUIRE (memcmp (yx, yy, nout * sizeof *yx) != 0);
      DP_CHECK_MSG (memcmp (ya, geo[g].x_first ? yx : yy, nout * sizeof *ya)
                        == 0,
                    geo[g].what);
      dp_dft_matrix_destroy (s);
      free (x);
      free (ya);
      free (yx);
      free (yy);
    }
  return 0;
}

/* ── refusals at create: a refused argument gives NULL ──────────────────── */

static int
test_create_refusals (void)
{
  dp_dft_axis_t ok = axis (0.1, 0.1, 3);
  DP_CHECK_MSG (dp_dft_matrix_create (0, 4, ok, ok, -1, 1) == NULL,
                "zero Ly is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 0, ok, ok, -1, 1) == NULL,
                "zero Lx is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, axis (0.1, 0.1, 0), ok, -1, 1)
                    == NULL,
                "zero R is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, ok, axis (0.1, 0.1, 0), -1, 1)
                    == NULL,
                "zero C is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, axis (NAN, 0.1, 3), ok, -1, 1)
                    == NULL,
                "a NaN centre is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, ok, axis (0.1, INFINITY, 3), -1, 1)
                    == NULL,
                "an infinite spacing is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, axis (0.1, NAN, 3), ok, -1, 1)
                    == NULL,
                "a NaN row spacing is refused");
  /* With one bin the kernel forms no phase, so only the spacing's own
   * check can refuse it. */
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, axis (0.1, NAN, 1), ok, -1, 1)
                    == NULL,
                "a NaN spacing on a one-bin axis is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, ok, axis (INFINITY, 0.1, 3), -1, 1)
                    == NULL,
                "an infinite column centre is refused");
  /* Finite but huge: the phase overflows inside the object. 1e308 times
   * (Lx - 1) = 7 is infinite in the phasor; 2 pi times offset 1 times 1e308
   * is infinite in the kernel. */
  DP_CHECK_MSG (dp_dft_matrix_create (1, 8, axis (0.0, 0.1, 1),
                                      axis (1e308, 0.1, 3), -1, 1)
                    == NULL,
                "a centre whose largest phase overflows is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (1, 8, axis (0.0, 0.1, 1),
                                      axis (0.1, 1e308, 3), -1, 1)
                    == NULL,
                "a spacing whose largest phase overflows is refused");
  /* Found by the implementer's re-check: at L = 1 the kernel forms only
   * n = 0, but 2 pi d df at d = 10.5 and df = 1e307 is infinite, and
   * infinity times zero is NaN; a check that mirrored the product could be
   * regrouped to 0 and pass. max(L - 1, 1) holds it. */
  DP_CHECK_MSG (dp_dft_matrix_create (1, 1, axis (0.0, 0.1, 1),
                                      axis (0.1, 1e307, 22), -1, 1)
                    == NULL,
                "a one-sample axis's spacing past the range is refused");
  /* Within one rounding of overflow: 2 pi 7.5 df 3 is DBL_MAX to a few
   * ulps, which a regrouped product can tip over. The headroom refuses it. */
  DP_CHECK_MSG (dp_dft_matrix_create (1, 4, axis (0.0, 0.1, 1),
                                      axis (0.0, 1.2716077714475679e+306, 16),
                                      -1, 1)
                    == NULL,
                "a spacing within a rounding of overflow is refused");
  /* K = 21: offsets 1 to 10. 2 pi 1e305 (Lx - 1 = 7) fits at offset 1
   * (4.4e306) and not at offset 10 (4.4e307, past DBL_MAX / 8), so only a
   * check at the largest offset refuses it. */
  DP_CHECK_MSG (dp_dft_matrix_create (1, 8, axis (0.0, 0.1, 1),
                                      axis (0.1, 1e305, 21), -1, 1)
                    == NULL,
                "the range is checked at the largest offset, not the first");
  {
    /* Large but representable: accepted, and every bin is finite. */
    dp_dft_matrix_state_t *big = dp_dft_matrix_create (
        1, 8, axis (0.0, 0.1, 1), axis (1e300, 1e300, 3), -1, 1);
    DP_CHECK_MSG (big != NULL, "a large centre and spacing whose phases fit "
                               "are accepted");
    if (big)
      {
        float _Complex xin[8], yb[3];
        fill_input (xin, 8, 17u);
        DP_REQUIRE (dp_dft_matrix_execute (big, xin, 8, 0, yb, 3) == 3);
        int finite = 1;
        for (int i = 0; i < 3; i++)
          finite &= isfinite (crealf (yb[i])) && isfinite (cimagf (yb[i]));
        DP_CHECK_MSG (finite, "an accepted large centre gives finite bins");
        dp_dft_matrix_destroy (big);
      }
  }
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, ok, ok, 0, 1) == NULL,
                "sign zero is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (4, 4, ok, ok, 2, 1) == NULL,
                "sign two is refused");
  DP_CHECK_MSG (dp_dft_matrix_create (SIZE_MAX / 2 + 1, 4, ok, ok, -1, 1)
                    == NULL,
                "an overflowing Ly * C is refused");
  /* Ly = (SIZE_MAX / 3) + 1: Ly * 3 wraps to 2, so the product alone would
   * allocate a tiny block. Overflow is held by three guards (the product
   * checks, the allocator and the kernel size). Only the case where all
   * three are removed is pinned red; removing one alone stays green, by
   * design. The three are not pinned individually. */
  DP_CHECK_MSG (dp_dft_matrix_create ((SIZE_MAX / 3) + 1, 4, ok,
                                      axis (0.1, 0.1, 3), -1, 1)
                    == NULL,
                "a Ly whose product with C wraps is refused");
  /* Ly = (SIZE_MAX / 4) + 2: Ly * sizeof(float) wraps to 8. Refused by the
   * same layered guards as the case above; see that comment. */
  DP_CHECK_MSG (dp_dft_matrix_create ((SIZE_MAX / 4) + 2, 4, ok, ok, -1, 1)
                    == NULL,
                "a Ly whose byte count wraps is refused");
  return 0;
}

/* ── claim: the blob round-trips, and a rejected blob changes nothing ───── */

static int
test_state_round_trip_and_rejections (void)
{
  const size_t ly = 4, lx = 5, nr = 3, nc = 4;
  float _Complex x[20], want[12], got[12];
  fill_input (x, ly * lx, 71u);

  /* The source is retuned, so the blob must carry the new centres. */
  dp_dft_matrix_state_t *src = dp_dft_matrix_create (
      ly, lx, axis (0.2, DF_R, nr), axis (0.3, DF_C, nc), -1, 1);
  DP_REQUIRE (src != NULL);
  dp_dft_matrix_retune (src, FC_R, FC_C);
  DP_REQUIRE (dp_dft_matrix_execute (src, x, ly * lx, lx, want, 12) == 12);

  const size_t   nb   = dp_dft_matrix_state_bytes (src);
  unsigned char *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  dp_dft_matrix_get_state (src, blob);

  /* A fresh object restores it. The thread count is not in the blob, so a
   * different nthreads is accepted and gives the same output. */
  dp_dft_matrix_state_t *dst = dp_dft_matrix_create (
      ly, lx, axis (0.9, DF_R, nr), axis (0.9, DF_C, nc), -1, 4);
  DP_REQUIRE (dst != NULL);
  DP_CHECK_MSG (dp_dft_matrix_set_state (dst, blob) == DP_OK,
                "a blob restores into an object with the same geometry");
  DP_REQUIRE (dp_dft_matrix_execute (dst, x, ly * lx, lx, got, 12) == 12);
  DP_CHECK_MSG (memcmp (want, got, sizeof want) == 0,
                "a restored object gives the source's output, bit for bit");

  /* A clobbered magic is rejected, and the object still gives the output
   * it gave before the attempt. */
  unsigned char *bad = malloc (nb);
  DP_REQUIRE (bad != NULL);
  memcpy (bad, blob, nb);
  bad[0] ^= 0xFF;
  DP_CHECK_MSG (dp_dft_matrix_set_state (dst, bad) == DP_ERR_INVALID,
                "a clobbered envelope is rejected");

  /* A blob for another geometry is rejected: a different Ly. */
  /* Rejected blobs carry centres unlike the object's, so a rejection that
   * still moved a centre would show up in the output below. */
  dp_dft_matrix_state_t *other = dp_dft_matrix_create (
      ly + 1, lx, axis (0.05, DF_R, nr), axis (0.6, DF_C, nc), -1, 1);
  DP_REQUIRE (other != NULL);
  dp_dft_matrix_get_state (other, bad);
  DP_CHECK_MSG (dp_dft_matrix_set_state (dst, bad) == DP_ERR_INVALID,
                "a blob with another Ly is rejected");
  dp_dft_matrix_destroy (other);

  /* A different sign is a different transform: rejected. */
  dp_dft_matrix_state_t *flip = dp_dft_matrix_create (
      ly, lx, axis (0.05, DF_R, nr), axis (0.6, DF_C, nc), 1, 1);
  DP_REQUIRE (flip != NULL);
  dp_dft_matrix_get_state (flip, bad);
  DP_CHECK_MSG (dp_dft_matrix_set_state (dst, bad) == DP_ERR_INVALID,
                "a blob with the other sign is rejected");
  dp_dft_matrix_destroy (flip);

  /* Each other reject key, one at a time: a blob that differs from the
   * object in that field alone is rejected. */
  static const struct
  {
    size_t      dly, dlx, dnr, dnc;
    double      dfr, dfc;
    const char *what;
  } key[] = {
    { 0, 1, 0, 0, DF_R, DF_C, "a blob with another Lx is rejected" },
    { 0, 0, 1, 0, DF_R, DF_C, "a blob with another R is rejected" },
    { 0, 0, 0, 1, DF_R, DF_C, "a blob with another C is rejected" },
    { 0, 0, 0, 0, 2 * DF_R, DF_C,
      "a blob with another row spacing is rejected" },
    { 0, 0, 0, 0, DF_R, 2 * DF_C,
      "a blob with another column spacing is rejected" },
  };
  for (size_t k = 0; k < sizeof key / sizeof key[0]; k++)
    {
      dp_dft_matrix_state_t *o = dp_dft_matrix_create (
          ly + key[k].dly, lx + key[k].dlx,
          axis (0.05, key[k].dfr, nr + key[k].dnr),
          axis (0.6, key[k].dfc, nc + key[k].dnc), -1, 1);
      DP_REQUIRE (o != NULL);
      DP_REQUIRE (dp_dft_matrix_state_bytes (o) == nb);
      dp_dft_matrix_get_state (o, bad);
      DP_CHECK_MSG (dp_dft_matrix_set_state (dst, bad) == DP_ERR_INVALID,
                    key[k].what);
      dp_dft_matrix_destroy (o);
    }

  /* A blob with this geometry but a non-finite centre is rejected. create
   * and retune refuse such a centre, so the blob is made by writing one
   * over the row centre of a good blob. The offset is checked first: a
   * finite value written there must move the output. */
  const size_t fc_off = sizeof (dp_state_hdr_t) + 4 * sizeof (uint64_t)
                        + sizeof (uint32_t) + 2 * sizeof (double);
  const double moved = 0.125, nan = NAN;
  memcpy (bad, blob, nb);
  memcpy (bad + fc_off, &moved, sizeof moved);
  DP_REQUIRE (dp_dft_matrix_set_state (dst, bad) == DP_OK);
  DP_REQUIRE (dp_dft_matrix_execute (dst, x, ly * lx, lx, got, 12) == 12);
  DP_REQUIRE (memcmp (want, got, sizeof want) != 0);
  DP_REQUIRE (dp_dft_matrix_set_state (dst, blob) == DP_OK);
  memcpy (bad + fc_off, &nan, sizeof nan);
  DP_CHECK_MSG (dp_dft_matrix_set_state (dst, bad) == DP_ERR_INVALID,
                "a blob with a non-finite centre is rejected");
  /* Finite, but 1e308 times (Lx - 1) = 4 overflows in the phasor. It goes
   * in the column centre, the field after the row centre, with the row
   * centre good again, so each centre's check is on a test. */
  const double huge = 1e308;
  memcpy (bad, blob, nb);
  memcpy (bad + fc_off + sizeof (double), &huge, sizeof huge);
  DP_CHECK_MSG (dp_dft_matrix_set_state (dst, bad) == DP_ERR_INVALID,
                "a blob with a centre whose phase overflows is rejected");

  DP_REQUIRE (dp_dft_matrix_execute (dst, x, ly * lx, lx, got, 12) == 12);
  DP_CHECK_MSG (memcmp (want, got, sizeof want) == 0,
                "rejected blobs leave the object unchanged");

  free (bad);
  free (blob);
  dp_dft_matrix_destroy (src);
  dp_dft_matrix_destroy (dst);
  return 0;
}

/* ── claim: the accessors and the output size report the geometry ───────── */

static int
test_accessors (void)
{
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      7, 9, axis (FC_R, DF_R, 3), axis (FC_C, DF_C, 5), -1, 1);
  DP_REQUIRE (s != NULL);
  DP_CHECK (dp_dft_matrix_get_ly (s) == 7);
  DP_CHECK (dp_dft_matrix_get_lx (s) == 9);
  DP_CHECK (dp_dft_matrix_get_count_rows (s) == 3);
  DP_CHECK (dp_dft_matrix_get_count_cols (s) == 5);
  DP_CHECK (dp_dft_matrix_execute_max_out (s, 63) == 15);
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: nthreads is accepted and changes neither output nor blob ───── */

/* The create argument is documented as ignored until the threads step lands.
 * The statement is only true if 1, 4 and 0 give the same bits and the same
 * serialized state, so both are compared. */
static int
test_nthreads_is_accepted_and_ignored (void)
{
  enum
  {
    LY   = 5,
    LX   = 7,
    NR   = 3,
    NC   = 4,
    NOUT = NR * NC
  };
  const int nt[3] = { 1, 4, 0 };
  float _Complex x[LY * LX];
  fill_input (x, LY * LX, 7u);
  dp_dft_matrix_state_t *s[3];
  float _Complex y[3][NOUT];
  void  *blob[3];
  size_t nbytes[3];
  for (int i = 0; i < 3; i++)
    {
      s[i] = dp_dft_matrix_create (LY, LX, axis (FC_R, DF_R, NR),
                                   axis (FC_C, DF_C, NC), -1, nt[i]);
      DP_REQUIRE (s[i] != NULL);
      DP_REQUIRE (dp_dft_matrix_execute (s[i], x, LY * LX, 0, y[i], NOUT)
                  == NOUT);
      nbytes[i] = dp_dft_matrix_state_bytes (s[i]);
      blob[i]   = malloc (nbytes[i]);
      DP_REQUIRE (blob[i] != NULL);
      dp_dft_matrix_get_state (s[i], blob[i]);
    }
  DP_CHECK_MSG (memcmp (y[0], y[1], sizeof y[0]) == 0
                    && memcmp (y[0], y[2], sizeof y[0]) == 0,
                "nthreads 1, 4 and 0 give bit-identical output");
  DP_CHECK_MSG (nbytes[0] == nbytes[1] && nbytes[0] == nbytes[2]
                    && memcmp (blob[0], blob[1], nbytes[0]) == 0
                    && memcmp (blob[0], blob[2], nbytes[0]) == 0,
                "nthreads 1, 4 and 0 give bit-identical state blobs");
  for (int i = 0; i < 3; i++)
    {
      free (blob[i]);
      dp_dft_matrix_destroy (s[i]);
    }
  return 0;
}

/* ── claim: a non-finite centre is refused, and writes nothing ─────────── */

static int
test_retune_refuses_nonfinite (void)
{
  float _Complex x[8];
  fill_input (x, 8, 3u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      2, 4, axis (FC_R, DF_R, 1), axis (FC_C, DF_C, 1), -1, 1);
  DP_REQUIRE (s != NULL);
  float _Complex before[1], after[1];
  DP_REQUIRE (dp_dft_matrix_execute (s, x, 8, 0, before, 1) == 1);

  DP_CHECK_MSG (dp_dft_matrix_retune (s, NAN, FC_C) == DP_ERR_INVALID,
                "a NaN row centre is refused");
  DP_CHECK_MSG (dp_dft_matrix_retune (s, FC_R, INFINITY) == DP_ERR_INVALID,
                "an infinite column centre is refused");
  DP_CHECK_MSG (dp_dft_matrix_retune (s, -INFINITY, NAN) == DP_ERR_INVALID,
                "two bad centres are refused");
  /* Finite, but 1e308 times (Lx - 1) = 3 overflows in the phasor. */
  DP_CHECK_MSG (dp_dft_matrix_retune (s, FC_R, 1e308) == DP_ERR_INVALID,
                "a centre whose largest phase overflows is refused");
  DP_REQUIRE (dp_dft_matrix_execute (s, x, 8, 0, after, 1) == 1);
  DP_CHECK_MSG (memcmp (before, after, sizeof before) == 0,
                "a refused retune leaves the output unchanged");

  DP_CHECK_MSG (dp_dft_matrix_retune (s, 0.4, 0.05) == DP_OK,
                "a finite retune is accepted");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: scratch left by one call never reaches the next ────────────── */

/* Execute A then B on one state must equal B on a fresh state, bit for bit,
 * in both stage orders and after a reset. The memset that reset used to do
 * is gone; this is the test that says it was not needed. Scratch that an
 * execute left unwritten would carry A's values into B and fail here. */
static int
test_scratch_does_not_leak (void)
{
  enum
  {
    LY   = 5,
    LX   = 7,
    NR   = 3,
    NC   = 4,
    NOUT = NR * NC
  };
  float _Complex a[LY * LX], b[LY * LX];
  fill_input (a, LY * LX, 11u);
  fill_input (b, LY * LX, 23u);
  for (int ord = 0; ord < 2; ord++)
    {
      const int              x_first = ord == 0;
      dp_dft_matrix_state_t *s       = dp_dft_matrix_create (
          LY, LX, axis (FC_R, DF_R, NR), axis (FC_C, DF_C, NC), -1, 1);
      dp_dft_matrix_state_t *f = dp_dft_matrix_create (
          LY, LX, axis (FC_R, DF_R, NR), axis (FC_C, DF_C, NC), -1, 1);
      DP_REQUIRE (s != NULL && f != NULL);
      float _Complex scratch[NOUT], fresh[NOUT], again[NOUT];
      DP_REQUIRE (dp_dft_matrix_execute_order (s, a, LY * LX, 0, scratch, NOUT,
                                               x_first)
                  == NOUT);
      DP_REQUIRE (
          dp_dft_matrix_execute_order (s, b, LY * LX, 0, again, NOUT, x_first)
          == NOUT);
      DP_REQUIRE (
          dp_dft_matrix_execute_order (f, b, LY * LX, 0, fresh, NOUT, x_first)
          == NOUT);
      DP_CHECK_MSG (memcmp (again, fresh, sizeof fresh) == 0,
                    x_first ? "x-first: B after A equals B fresh"
                            : "y-first: B after A equals B fresh");

      dp_dft_matrix_reset (s);
      DP_REQUIRE (
          dp_dft_matrix_execute_order (s, b, LY * LX, 0, again, NOUT, x_first)
          == NOUT);
      DP_CHECK_MSG (memcmp (again, fresh, sizeof fresh) == 0,
                    "B after a reset equals B fresh");
      dp_dft_matrix_destroy (s);
      dp_dft_matrix_destroy (f);
    }
  return 0;
}

/* ── claim: the phase 2 pi d df n holds to the oracle at a large argument ─ */

/* With df = 0.37 and offsets up to 4 over 4096 samples the argument reaches
 * about 4e4 radians. The kernel computes it in double (axis_build_kernel), and
 * the oracle reduces its phase in long double, so it is the exact reference.
 *
 * This is a regression guard at a large argument. It does NOT detect a float
 * phase: the oracle's bound scales with the sum of |x| and is far looser than
 * the float error. The phase lemma is measured by the certification harness,
 * which reads the stored phasors back through dft_matrix_private.h and checks
 * them against the exact phase (native/validation/dft_matrix_certify.c,
 * phase). */
static int
test_large_phase_argument (void)
{
  enum
  {
    LX   = 4096,
    NC   = 9,
    NOUT = NC
  };
  float _Complex x[LX];
  fill_input (x, LX, 5u);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (
      1, LX, axis (FC_R, DF_R, 1), axis (0.2291, 0.37, NC), -1, 1);
  DP_REQUIRE (s != NULL);
  float _Complex y[NOUT];
  long double yre[NOUT], yim[NOUT], a[NOUT];
  DP_REQUIRE (dp_dft_matrix_execute (s, x, LX, 0, y, NOUT) == NOUT);
  oracle (x, LX, 1, LX, FC_R, DF_R, 1, 0.2291, 0.37, NC, -1, yre, yim, a);
  const double ratio = worst_ratio (y, yre, yim, a, NOUT, 1, LX);
  DP_CHECK_MSG (ratio <= 1.0,
                "the large-argument bins agree with the oracle within the "
                "float bound");
  dp_dft_matrix_destroy (s);
  return 0;
}

/* ── claim: the state round trip is bit-exact, after a retune ───────────── */

/* The shared macro checks determinism, bit-exact resume and the envelope
 * rejects. The source is retuned first, so the blob carries centres other
 * than the create's, which is what a round trip has to preserve. */
static int
test_state_round_trip (void)
{
  dp_dft_matrix_state_t *a = dp_dft_matrix_create (
      5, 7, axis (FC_R, DF_R, 3), axis (FC_C, DF_C, 4), -1, 1);
  dp_dft_matrix_state_t *b = dp_dft_matrix_create (
      5, 7, axis (FC_R, DF_R, 3), axis (FC_C, DF_C, 4), -1, 1);
  DP_REQUIRE (a != NULL && b != NULL);
  DP_REQUIRE (dp_dft_matrix_retune (a, 0.4, 0.05) == DP_OK);
  DP_STATE_ROUNDTRIP_TEST (dp_dft_matrix, a, b);
  dp_dft_matrix_destroy (a);
  dp_dft_matrix_destroy (b);
  return 0;
}

/* ── claim: call independence, by stage order and geometry ─────────────────
 *
 * Each call gives the output a fresh object gives, whatever calls came before
 * it on the same object, and across a get_state / set_state between them. The
 * harness runs the live object, a resumed copy and a fresh one per call, so
 * the scratch an execute leaves behind (A then B on one object) and the state
 * that crosses a blob are both held. Three stage orders, two geometries.
 */

/** The object the harness drives: the matrix state and the stage order. */
typedef struct
{
  dp_dft_matrix_state_t *s;
  int                    order; /* -1 the formula's choice, 0 y, 1 x */
} mxo_t;

/** The configuration a spec's `arg` carries into create. */
typedef struct
{
  size_t        ly, lx;
  dp_dft_axis_t rows, cols;
  int           order;
} mx_cfg_t;

static void *
mx_create (void *arg)
{
  const mx_cfg_t *c = arg;
  mxo_t          *o = malloc (sizeof *o);
  if (!o)
    return NULL;
  o->s     = dp_dft_matrix_create (c->ly, c->lx, c->rows, c->cols, -1, 1);
  o->order = c->order;
  if (!o->s)
    {
      free (o);
      return NULL;
    }
  return o;
}

static void
mx_destroy (void *p)
{
  mxo_t *o = p;
  dp_dft_matrix_destroy (o->s);
  free (o);
}

static size_t
mx_process (void *p, const void *in, size_t n, void *out, size_t cap)
{
  const mxo_t *o = p;
  return o->order < 0 ? dp_dft_matrix_execute (o->s, in, n, 0, out, cap)
                      : dp_dft_matrix_execute_order (o->s, in, n, 0, out, cap,
                                                     o->order);
}

static size_t
mx_state_bytes (const void *p)
{
  return dp_dft_matrix_state_bytes (((const mxo_t *)p)->s);
}

static void
mx_get_state (const void *p, void *blob)
{
  dp_dft_matrix_get_state (((const mxo_t *)p)->s, blob);
}

static int
mx_set_state (void *p, const void *blob)
{
  return dp_dft_matrix_set_state (((mxo_t *)p)->s, blob);
}

static int
test_call_independence (void)
{
  static const struct
  {
    size_t      ly, lx, r, c;
    const char *name;
  } geo[2]
      = { { 7, 9, 4, 5, "7x9 into 4x5" }, { 16, 9, 3, 3, "16x9 into 3x3" } };
  static const int   orders[3] = { -1, 0, 1 };
  static const char *oname[3]  = { "formula", "y first", "x first" };

  for (size_t g = 0; g < 2; g++)
    for (size_t k = 0; k < 3; k++)
      {
        const size_t n = geo[g].ly * geo[g].lx, nout = geo[g].r * geo[g].c;
        mx_cfg_t     cfg
            = { geo[g].ly, geo[g].lx, axis (0.2345678, 0.0517, geo[g].r),
                axis (-0.3141592, 0.0823, geo[g].c), orders[k] };
        uint32_t        seed = 11000u + (uint32_t)(10 * g + k);
        float _Complex *x    = malloc (3 * n * sizeof *x);
        fill_input (x, 3 * n, seed);
        const size_t sizes[3] = { n, n, n };

        char name[64];
        (void)snprintf (name, sizeof name, "dft_matrix %s, %s", geo[g].name,
                        oname[k]);
        dp_ci_spec_t spec = { .name        = name,
                              .create      = mx_create,
                              .destroy     = mx_destroy,
                              .process     = mx_process,
                              .arg         = &cfg,
                              .in_size     = sizeof (float _Complex),
                              .out_size    = sizeof (float _Complex),
                              .out_cap     = nout,
                              .state_bytes = mx_state_bytes,
                              .get_state   = mx_get_state,
                              .set_state   = mx_set_state };
        DP_CHECK_MSG (dp_call_independence (&spec, x, sizes, 3) == 0,
                      "a call must not depend on the calls before it, nor on "
                      "a checkpoint between them");
        free (x);
      }
  return 0;
}

/* ── claim: an even count is real: its bins sit at half-odd offsets ────── */

/* Even counts measured to 64. Each is paired with count 2 on the other axis,
 * so the even axis is the one under test. */
static const size_t EVEN_COUNTS[] = { 2, 4, 6, 8, 10, 16, 24, 32, 48, 64 };
#define N_EVEN (sizeof EVEN_COUNTS / sizeof EVEN_COUNTS[0])

static int
test_even_counts_to_64 (void)
{
  const size_t ly = 3, lx = 5;
  float _Complex x[3 * 5];
  fill_input (x, ly * lx, 401u);
  for (int sign = -1; sign <= 1; sign += 2)
    for (size_t ie = 0; ie < N_EVEN; ie++)
      for (int side = 0; side < 2; side++)
        {
          const size_t           nr = side ? 2 : EVEN_COUNTS[ie];
          const size_t           nc = side ? EVEN_COUNTS[ie] : 2;
          const size_t           n  = nr * nc;
          dp_dft_matrix_state_t *s  = dp_dft_matrix_create (
              ly, lx, axis (FC_R, DF_R, nr), axis (FC_C, DF_C, nc), sign, 1);
          DP_REQUIRE (s != NULL);
          float _Complex *y  = malloc (n * sizeof *y);
          long double    *yr = malloc (n * sizeof *yr);
          long double    *yi = malloc (n * sizeof *yi);
          long double    *a  = malloc (n * sizeof *a);
          DP_REQUIRE (y && yr && yi && a);
          DP_CHECK_MSG (dp_dft_matrix_execute (s, x, ly * lx, lx, y, n) == n,
                        "an even count returns R * C bins");
          oracle (x, lx, ly, lx, FC_R, DF_R, nr, FC_C, DF_C, nc, sign, yr, yi,
                  a);
          DP_CHECK_MSG (worst_ratio (y, yr, yi, a, n, ly, lx) <= 1.0,
                        "every even-count bin is within the decision-5 bound");
          free (y);
          free (yr);
          free (yi);
          free (a);
          dp_dft_matrix_destroy (s);
        }
  return 0;
}

/* ── claim: the two-bin example in the header, against its closed form ─── */

/* Count 2 on the column axis puts its bins at fc - df/2 and fc + df/2. A row
 * of two ones transforms to 1 + exp(sign 2 pi i f) at a bin's frequency f, so
 * the bins are checked against that expression, not against the oracle. A
 * sabotage that drops the half-bin offset moves both bins and fails here. */
static int
test_two_bin_example (void)
{
  const double fc = 0.25, df = 0.5;
  const float _Complex x[2] = { 1.0f, 1.0f };
  for (int sign = -1; sign <= 1; sign += 2)
    {
      dp_dft_matrix_state_t *s = dp_dft_matrix_create (
          1, 2, axis (0.0, 1.0, 1), axis (fc, df, 2), sign, 1);
      DP_REQUIRE (s != NULL);
      float _Complex y[2];
      DP_CHECK_MSG (dp_dft_matrix_execute (s, x, 2, 2, y, 2) == 2,
                    "the two-bin example returns two bins");
      for (size_t c = 0; c < 2; c++)
        {
          const double f  = fc + ((double)c - 0.5) * df;
          const double th = 2.0 * 3.14159265358979323846 * f;
          const double re = 1.0 + cos (th);
          const double im = (double)sign * sin (th);
          const double err
              = fabs (crealf (y[c]) - re) + fabs (cimagf (y[c]) - im);
          DP_CHECK_MSG (err < 1e-5, "a two-bin example bin is at fc +- df/2");
        }
      dp_dft_matrix_destroy (s);
    }
  return 0;
}

int
main (void)
{
  test_oracle_sweep ();
  test_state_round_trip ();
  test_call_independence ();
  test_nthreads_is_accepted_and_ignored ();
  test_retune_refuses_nonfinite ();
  test_scratch_does_not_leak ();
  test_large_phase_argument ();
  test_negative_controls ();
  test_stage_orders_agree ();
  test_retune_equals_fresh_create ();
  test_reset_restores_create_centres ();
  test_flat_equals_struct_create ();
  test_stride_reads_a_window ();
  test_stride_zero_is_contiguous ();
  test_stride_lx1_is_bit_exact ();
  test_phasor_reduction_is_exact ();
  test_refusals ();
  test_roomy_output_is_not_written_past_nout ();
  test_cost_formula_and_tie ();
  test_create_refusals ();
  test_state_round_trip_and_rejections ();
  test_accessors ();
  test_even_counts_to_64 ();
  test_two_bin_example ();
  DP_TEST_END ("test_dft_matrix_core");
}

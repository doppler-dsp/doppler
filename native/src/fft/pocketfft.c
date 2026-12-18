/*
 * pocketfft.c — pure-C99 wrapper exposing doppler's small FFT C API
 * (native/inc/doppler/pocketfft/pocketfft.h) over the upstream pure-C
 * pocketfft core (pocketfft_c99.c).  Replaces the former C++ wrapper
 * (pocketfft.cc over the header-only C++ pocketfft); doppler links only -lm
 * now.
 *
 * The upstream `cfft` core is double-precision, 1-D, and transforms
 * in-place on an interleaved double[2*n] (re,im,...).  This wrapper adds
 * the three things doppler's API needs on top of it:
 *
 *   1. out-of-place execution        — memcpy in -> out, transform out.
 *   2. single-precision (cf32) paths — promote float->double, transform,
 *                                       demote double->float.
 *   3. 2-D transforms                — row passes (contiguous) followed by
 *                                       column passes (gather/scatter), since
 *                                       the core is 1-D only.
 *
 * Scratch buffers live in the plan and are sized at create time.  An
 * instance is therefore single-threaded (matching fft_core.h, which
 * documents pocketfft as single-threaded); doppler's thread-per-shard
 * model uses a distinct instance per thread.
 */

#include "doppler/dp_format.h"
#include "doppler/i16_to_f32/i16_to_f32_core.h"
#include "doppler/i8_to_f32/i8_to_f32_core.h"
#include "doppler/pocketfft/pocketfft_private.h"
#include "pffft/pffft.h"
#include "pocketfft/pocketfft_c99.h"

#include "doppler/dp_complex.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct pocketfft_plan
{
  int    sign; /* -1 forward (e^-i), +1 inverse; unnormalised. */
  size_t n, ny, nx;
  int    is2d;

  cfft_plan row; /* length nx for 2-D, length n for 1-D. */
  cfft_plan col; /* length ny for 2-D; NULL for 1-D.      */

  int use_transpose; /* 2-D: 1 ⇒ transpose pass, 0 ⇒ column gather/scatter. */

  /* Pre-allocated scratch (interleaved doubles), sized at create:
   *   1-D : promote    = 2*n         (cf32 promote/demote)
   *   2-D : rowscratch = 2*nx        (cf32 fallback per-row promote/demote)
   *   2-D : colscratch = 2*ny        (cf32 fallback col gather; cf64 !pow2)
   *   2-D transpose    : tbuf        = 2*ny*nx (cf64 pow2 transposed copy)  */
  double *promote;
  double *rowscratch;
  double *colscratch;
  double *tbuf;

  /* Native-float SIMD path (PFFFT) for the cf32/integer-IQ executes, used when
   * the size is PFFFT-friendly (see pffft_cf32_ok).  NULL ⇒ fall back to the
   * promote-to-double pocketfft path above.  pf is the 1-D plan; pf_row/pf_col
   * the 2-D per-axis plans.  fa/fb are 16-byte-aligned interleaved-float work
   * buffers (2*N each); fw is the PFFFT per-call work buffer (2*max-dim). */
  PFFFT_Setup *pf, *pf_row, *pf_col;
  float       *fa, *fb, *fw;

  /* Four 1-D cf32 transforms at once, in float (#3746 item 8): `row`'s
   * factors and twiddles, built over four-float vectors by the vendored
   * pocketfft.  NULL for a 2-D plan, a Bluestein length, a compiler
   * without the vector extension, or a refused allocation. */
  cfft4_plan row4;
};

/* PFFFT complex needs N a multiple of 16 (SIMD_SZ²) and 5-smooth (factors
 * 2/3/5), N ≥ 16.  PFFFT only assert()s these (a no-op in release), so we gate
 * ourselves and never hand it a bad size. */
static int
pffft_cf32_ok (size_t n)
{
  if (n < 16 || n % 16 != 0)
    return 0;
  size_t m = n;
  while (m % 2 == 0)
    m /= 2;
  while (m % 3 == 0)
    m /= 3;
  while (m % 5 == 0)
    m /= 5;
  return m == 1;
}

/* A power-of-two column stride (nx) is the worst case for the strided column
 * pass: consecutive column elements land in conflicting cache sets, so the
 * gather/scatter thrashes.  For those (the common FFT sizes) we instead make
 * both passes contiguous via a blocked transpose; for other strides the gather
 * is already fine and the double transpose would only add overhead. */
static int
is_pow2 (size_t n)
{
  return n != 0 && (n & (n - 1)) == 0;
}

/* Free any partially-set-up PFFFT state and clear the fields, so execute falls
 * back to the pocketfft path. */
static void
pffft_clear (pocketfft_plan *p)
{
  if (p->pf)
    pffft_destroy_setup (p->pf);
  if (p->pf_row)
    pffft_destroy_setup (p->pf_row);
  if (p->pf_col)
    pffft_destroy_setup (p->pf_col);
  if (p->fa)
    pffft_aligned_free (p->fa);
  if (p->fb)
    pffft_aligned_free (p->fb);
  if (p->fw)
    pffft_aligned_free (p->fw);
  p->pf = p->pf_row = p->pf_col = NULL;
  p->fa = p->fb = p->fw = NULL;
}

/* Try to set up the native-float PFFFT fast path for the cf32/integer
 * executes. Non-fatal: on any failure (unsupported size, alloc/setup fail) it
 * leaves the fields NULL and the executes use the pocketfft promote-to-double
 * path. */
static void
pffft_try_setup (pocketfft_plan *p)
{
  size_t data, work; /* complex element counts */
  if (!p->is2d)
    {
      if (!pffft_cf32_ok (p->n))
        return;
      p->pf = pffft_new_setup ((int)p->n, PFFFT_COMPLEX);
      if (!p->pf)
        return;
      data = p->n;
      work = p->n;
    }
  else
    {
      if (!pffft_cf32_ok (p->nx) || !pffft_cf32_ok (p->ny))
        return;
      p->pf_row = pffft_new_setup ((int)p->nx, PFFFT_COMPLEX);
      p->pf_col = pffft_new_setup ((int)p->ny, PFFFT_COMPLEX);
      if (!p->pf_row || !p->pf_col)
        {
          pffft_clear (p);
          return;
        }
      data = p->ny * p->nx;
      work = p->nx > p->ny ? p->nx : p->ny;
    }
  p->fa = (float *)pffft_aligned_malloc (sizeof (float) * 2 * data);
  p->fb = (float *)pffft_aligned_malloc (sizeof (float) * 2 * data);
  p->fw = (float *)pffft_aligned_malloc (sizeof (float) * 2 * work);
  if (!p->fa || !p->fb || !p->fw)
    pffft_clear (p);
}

/* ----------------------------------------------------------------------
 * Plan lifecycle
 * -------------------------------------------------------------------- */
/* Whether vendored pocketfft can size a plan of length @p n. Its Bluestein
   plan (make_fftblue_plan) allocates 2n + 2*n2 doubles with n2 =
   good_size(2n - 1) < 4n, so at most 10n doubles, and computes that count
   unchecked: a length past this bound wraps it (#2958, found by ASan). The
   check belongs to the caller of the vendored code, which is this file. */
static int
plan_len_ok (size_t n)
{
  size_t bytes;
  return dp_size_mul (n, 10 * sizeof (double), &bytes);
}

pocketfft_plan *
dp_pocketfft_plan_1d (size_t n, int sign)
{
  if (!plan_len_ok (n))
    return NULL;
  pocketfft_plan *p = (pocketfft_plan *)calloc (1, sizeof (*p));
  if (!p)
    return NULL;
  p->n       = n;
  p->sign    = sign;
  p->is2d    = 0;
  p->row     = make_cfft_plan (n);
  p->promote = (double *)dp_mallocn (dp_size_mul_sat (2, n), sizeof (double));
  if (!p->row || !p->promote)
    {
      dp_pocketfft_destroy_plan (p);
      return NULL;
    }
  pffft_try_setup (p); /* non-fatal native-float fast path for cf32 */
  /* The four-lane build only where pffft does not run: at a pffft length
   * pffft one at a time beats four lanes of pocketfft's passes (rows 64:
   * 19-28% slower in lanes, docs/design/fft-many-simd.md).  Non-fatal:
   * NULL keeps the one-at-a-time path. */
  if (!p->pf)
    p->row4 = make_cfft4_plan (p->row);
  return p;
}

pocketfft_plan *
dp_pocketfft_plan_2d (size_t ny, size_t nx, int sign)
{
  if (!plan_len_ok (ny) || !plan_len_ok (nx))
    return NULL;
  pocketfft_plan *p = (pocketfft_plan *)calloc (1, sizeof (*p));
  if (!p)
    return NULL;
  p->ny            = ny;
  p->nx            = nx;
  p->sign          = sign;
  p->is2d          = 1;
  p->use_transpose = is_pow2 (nx);
  p->row           = make_cfft_plan (nx);
  p->col           = make_cfft_plan (ny);
  p->rowscratch
      = (double *)dp_mallocn (dp_size_mul_sat (2, nx), sizeof (double));
  p->colscratch
      = (double *)dp_mallocn (dp_size_mul_sat (2, ny), sizeof (double));
  if (p->use_transpose)
    p->tbuf = (double *)dp_mallocn (
        dp_size_mul_sat (dp_size_mul_sat (2, ny), nx), sizeof (double));
  if (!p->row || !p->col || !p->rowscratch || !p->colscratch
      || (p->use_transpose && !p->tbuf))
    {
      dp_pocketfft_destroy_plan (p);
      return NULL;
    }
  pffft_try_setup (p); /* non-fatal native-float fast path for cf32 */
  return p;
}

void
dp_pocketfft_destroy_plan (pocketfft_plan *p)
{
  if (!p)
    return;
  if (p->row)
    destroy_cfft_plan (p->row);
  if (p->col)
    destroy_cfft_plan (p->col);
  destroy_cfft4_plan (p->row4);
  free (p->promote);
  free (p->rowscratch);
  free (p->colscratch);
  free (p->tbuf);
  pffft_clear (p);
  free (p);
}

/* Blocked complex transpose: t[j,i] = s[i,j] for an src*[ny][nx] ->
 * dst*[nx][ny] (interleaved doubles).  Cache-blocked so neither side strides
 * badly. */
#define DP_TBLK 16
static void
transpose_cplx (const double *s, double *t, size_t ny, size_t nx)
{
  for (size_t i0 = 0; i0 < ny; i0 += DP_TBLK)
    for (size_t j0 = 0; j0 < nx; j0 += DP_TBLK)
      {
        size_t imax = i0 + DP_TBLK < ny ? i0 + DP_TBLK : ny;
        size_t jmax = j0 + DP_TBLK < nx ? j0 + DP_TBLK : nx;
        for (size_t i = i0; i < imax; i++)
          for (size_t j = j0; j < jmax; j++)
            {
              t[2 * (j * ny + i)]     = s[2 * (i * nx + j)];
              t[2 * (j * ny + i) + 1] = s[2 * (i * nx + j) + 1];
            }
      }
}

/* Float twin of transpose_cplx, for the PFFFT 2-D path. */
static void
transpose_cplx_f (const float *s, float *t, size_t ny, size_t nx)
{
  for (size_t i0 = 0; i0 < ny; i0 += DP_TBLK)
    for (size_t j0 = 0; j0 < nx; j0 += DP_TBLK)
      {
        size_t imax = i0 + DP_TBLK < ny ? i0 + DP_TBLK : ny;
        size_t jmax = j0 + DP_TBLK < nx ? j0 + DP_TBLK : nx;
        for (size_t i = i0; i < imax; i++)
          for (size_t j = j0; j < jmax; j++)
            {
              t[2 * (j * ny + i)]     = s[2 * (i * nx + j)];
              t[2 * (j * ny + i) + 1] = s[2 * (i * nx + j) + 1];
            }
      }
}

/* ----------------------------------------------------------------------
 * Internal helpers
 * -------------------------------------------------------------------- */

/* PFFFT direction for our sign convention (sign<0 forward), unscaled —
 * matching the pocketfft path's unnormalised contract. */
static pffft_direction_t
pf_dir (int sign)
{
  return sign < 0 ? PFFFT_FORWARD : PFFFT_BACKWARD;
}

/* PFFFT requires 16-byte-aligned in/out.  numpy's complex64 buffers are
 * aligned in practice, so we transform straight in→out (no copy); only an
 * unaligned caller pays the bounce through fa/fb. */
static int
aligned16 (const void *p)
{
  return ((uintptr_t)p & 15u) == 0;
}

/* In-place 1-D transform of one interleaved (re,im) double vector. The
 * length is not an argument: `plan` was made for it. */
static void
xform (cfft_plan plan, int sign, double *c)
{
  /* The upstream core uses fct=1.0 (unnormalised); the inverse does NOT
   * divide by the length, matching doppler's documented contract. */
  if (sign < 0)
    cfft_forward (plan, c, 1.0);
  else
    cfft_backward (plan, c, 1.0);
}

/* ----------------------------------------------------------------------
 * 1-D execute
 * -------------------------------------------------------------------- */
void
dp_pocketfft_execute_1d (pocketfft_plan *p, const void *in, void *out)
{
  /* cf64: copy in -> out, transform out in place. */
  if (in != out)
    memcpy (out, in, sizeof (double _Complex) * p->n);
  xform (p->row, p->sign, (double *)out);
}

void
dp_pocketfft_execute_1d_cf32 (pocketfft_plan *p, const void *in, void *out)
{
  size_t n = p->n;

  /* Native-float SIMD fast path. Transform straight in→out when both are
   * aligned (the common case); otherwise bounce the unaligned side through
   * fa/fb. */
  if (p->pf)
    {
      pffft_direction_t dir = pf_dir (p->sign);
      if (aligned16 (in) && aligned16 (out))
        pffft_transform_ordered (p->pf, (const float *)in, (float *)out, p->fw,
                                 dir);
      else
        {
          memcpy (p->fa, in, sizeof (float _Complex) * n);
          pffft_transform_ordered (p->pf, p->fa, p->fb, p->fw, dir);
          memcpy (out, p->fb, sizeof (float _Complex) * n);
        }
      return;
    }

  /* Fallback: promote to double, transform, demote. */
  const float _Complex *fin  = (const float _Complex *)in;
  float _Complex       *fout = (float _Complex *)out;
  double               *d    = p->promote;
  for (size_t i = 0; i < n; ++i)
    {
      d[2 * i]     = (double)crealf (fin[i]);
      d[2 * i + 1] = (double)cimagf (fin[i]);
    }
  xform (p->row, p->sign, d);
  for (size_t i = 0; i < n; ++i)
    fout[i] = (float)d[2 * i] + (float)d[2 * i + 1] * I;
}

int
dp_pocketfft_has_lanes (const pocketfft_plan *p)
{
  return p->row4 != NULL;
}

int
dp_pocketfft_execute_1d_lanes_cf32 (pocketfft_plan *p, float *g)
{
  if (!p->row4)
    return -1;
  return p->sign < 0 ? cfft4_forward (p->row4, g)
                     : cfft4_backward (p->row4, g);
}

/* Integer-IQ 1-D execute (ci16/ci8).  The int->float scale is folded into the
 * input read — no separate conversion pass.  is8 selects int8 vs int16.
 *
 * The scale is not written out here: it is the cvt converters', applied by
 * calling them.  This used to be four hand-written multiplies whose comment
 * asserted they "match the cvt module's convention" -- an agreement nothing
 * checked, which is the shape of doppler#1117 (three such copies in wfm, one
 * of which had drifted).  dp_i8_to_f32_step/dp_i16_to_f32_step are
 * always_inline, so the generated loop is unchanged, and every value is
 * identical: the inverse scales are powers of two and an int8/int16 converts
 * to float exactly, so neither the float nor the double path loses a bit by
 * going through them. */
static void
exec_1d_int (pocketfft_plan *p, const void *in, void *out, int is8)
{
  size_t               n = p->n, n2 = 2 * n;
  const int8_t        *s8  = (const int8_t *)in;
  const int16_t       *s16 = (const int16_t *)in;
  dp_i8_to_f32_state_t c8
      = { .iscale = 1.0f / (float)dp_format_full_scale (CI8) };
  dp_i16_to_f32_state_t c16
      = { .iscale = 1.0f / (float)dp_format_full_scale (CI16) };

  if (p->pf)
    {
      float *fa = p->fa;
      if (is8)
        for (size_t i = 0; i < n2; ++i)
          fa[i] = dp_i8_to_f32_step (&c8, s8[i]);
      else
        for (size_t i = 0; i < n2; ++i)
          fa[i] = dp_i16_to_f32_step (&c16, s16[i]);

      pffft_direction_t dir = pf_dir (p->sign);
      if (aligned16 (out))
        pffft_transform_ordered (p->pf, fa, (float *)out, p->fw, dir);
      else
        {
          pffft_transform_ordered (p->pf, fa, p->fb, p->fw, dir);
          memcpy (out, p->fb, sizeof (float _Complex) * n);
        }
      return;
    }

  /* Fallback: convert straight into the double promote buffer, transform,
   * demote. */
  double *d = p->promote;
  if (is8)
    for (size_t i = 0; i < n2; ++i)
      d[i] = (double)dp_i8_to_f32_step (&c8, s8[i]);
  else
    for (size_t i = 0; i < n2; ++i)
      d[i] = (double)dp_i16_to_f32_step (&c16, s16[i]);
  xform (p->row, p->sign, d);
  float _Complex *fout = (float _Complex *)out;
  for (size_t i = 0; i < n; ++i)
    fout[i] = (float)d[2 * i] + (float)d[2 * i + 1] * I;
}

void
dp_pocketfft_execute_1d_ci16 (pocketfft_plan *p, const void *in, void *out)
{
  exec_1d_int (p, in, out, 0);
}

void
dp_pocketfft_execute_1d_ci8 (pocketfft_plan *p, const void *in, void *out)
{
  exec_1d_int (p, in, out, 1);
}

/* ----------------------------------------------------------------------
 * 2-D execute (row passes, then column passes)
 * -------------------------------------------------------------------- */

/* Transform an interleaved double[2*ny*nx] array in place: FFT every row
 * (contiguous), then every column.  The column pass is the only choice point —
 * see is_pow2()/use_transpose: for a power-of-two column stride we transpose
 * so the column FFTs run on contiguous data (avoiding cache-conflict thrash);
 * otherwise we gather each column through colscratch. */
static void
xform_2d (pocketfft_plan *p, double *d)
{
  size_t ny = p->ny, nx = p->nx;

  for (size_t r = 0; r < ny; ++r)
    xform (p->row, p->sign, d + 2 * r * nx);

  if (p->use_transpose)
    {
      double *t = p->tbuf;
      transpose_cplx (d, t, ny, nx);  /* d[ny][nx] -> t[nx][ny]            */
      for (size_t r = 0; r < nx; ++r) /* each t-row is an original column */
        xform (p->col, p->sign, t + 2 * r * ny);
      transpose_cplx (t, d, nx, ny); /* t[nx][ny] -> d[ny][nx]            */
      return;
    }

  for (size_t c = 0; c < nx; ++c)
    {
      double *col = p->colscratch;
      for (size_t r = 0; r < ny; ++r)
        {
          col[2 * r]     = d[2 * (r * nx + c)];
          col[2 * r + 1] = d[2 * (r * nx + c) + 1];
        }
      xform (p->col, p->sign, col);
      for (size_t r = 0; r < ny; ++r)
        {
          d[2 * (r * nx + c)]     = col[2 * r];
          d[2 * (r * nx + c) + 1] = col[2 * r + 1];
        }
    }
}

void
dp_pocketfft_execute_2d (pocketfft_plan *p, const void *in, void *out)
{
  size_t total = p->ny * p->nx;
  if (in != out)
    memcpy (out, in, sizeof (double _Complex) * total);
  xform_2d (p, (double *)out);
}

void
dp_pocketfft_execute_2d_cf32 (pocketfft_plan *p, const void *in, void *out)
{
  size_t ny = p->ny, nx = p->nx, total = ny * nx;

  /* Native-float SIMD fast path: rows via pf_row, float transpose, cols via
   * pf_col, transpose back.  fa/fb are 16-byte-aligned; per-row sub-pointers
   * stay aligned because nx and ny are multiples of 16 (pffft_cf32_ok). */
  if (p->pf_row && p->pf_col)
    {
      float            *a = p->fa, *b = p->fb;
      pffft_direction_t dir = pf_dir (p->sign);
      memcpy (a, in, sizeof (float _Complex) * total);
      for (size_t r = 0; r < ny; ++r)
        pffft_transform_ordered (p->pf_row, a + 2 * r * nx, b + 2 * r * nx,
                                 p->fw, dir);
      transpose_cplx_f (b, a, ny, nx); /* b[ny][nx] -> a[nx][ny] */
      for (size_t r = 0; r < nx; ++r)
        pffft_transform_ordered (p->pf_col, a + 2 * r * ny, b + 2 * r * ny,
                                 p->fw, dir);
      transpose_cplx_f (b, (float *)out, nx,
                        ny); /* b[nx][ny] -> out[ny][nx] */
      return;
    }

  /* Fallback: row-by-row promote+transform+demote, then column gather/scatter.
   * rowscratch (2*nx) and colscratch (2*ny) are tiny — both fit in L1.
   * This avoids the O(ny*nx) promote buffer and the cache thrash it caused. */
  if (in != out)
    memcpy (out, in, sizeof (float _Complex) * total);
  float _Complex *fout = (float _Complex *)out;

  double *rb = p->rowscratch;
  for (size_t r = 0; r < ny; ++r)
    {
      float _Complex *row = fout + r * nx;
      for (size_t c = 0; c < nx; ++c)
        {
          rb[2 * c]     = (double)crealf (row[c]);
          rb[2 * c + 1] = (double)cimagf (row[c]);
        }
      xform (p->row, p->sign, rb);
      for (size_t c = 0; c < nx; ++c)
        row[c] = (float)rb[2 * c] + (float)rb[2 * c + 1] * I;
    }

  double *col = p->colscratch;
  for (size_t c = 0; c < nx; ++c)
    {
      for (size_t r = 0; r < ny; ++r)
        {
          col[2 * r]     = (double)crealf (fout[r * nx + c]);
          col[2 * r + 1] = (double)cimagf (fout[r * nx + c]);
        }
      xform (p->col, p->sign, col);
      for (size_t r = 0; r < ny; ++r)
        fout[r * nx + c] = (float)col[2 * r] + (float)col[2 * r + 1] * I;
    }
}

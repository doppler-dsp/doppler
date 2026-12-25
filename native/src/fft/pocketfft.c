/*
 * pocketfft.c — pure-C99 wrapper exposing doppler's small FFT C API
 * (native/inc/doppler/pocketfft/pocketfft.h) over the upstream pure-C
 * pocketfft core (pocketfft_c99.c).  Replaces the former C++ wrapper
 * (pocketfft.cc over the header-only C++ pocketfft); doppler links only -lm
 * now.
 *
 * The upstream `cfft` core is double-precision, 1-D, and transforms
 * in-place on an interleaved double[2*n] (re,im,...).  This wrapper adds
 * the two things doppler's API needs on top of it:
 *
 *   1. out-of-place execution        — memcpy in -> out, transform out.
 *   2. single-precision (cf32) paths — pffft in float where it takes the
 *                                       length, else promote float->double,
 *                                       transform, demote double->float.
 *
 * It is 1-D only: a 2-D transform is fft2d_core.c's two passes of
 * dp_fft_execute_many_*() over these plans.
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

struct dp_pocketfft_plan
{
  int    sign; /* -1 forward (e^-i), +1 inverse; unnormalised. */
  size_t n;

  cfft_plan row; /* the length-n plan */

  /* Pre-allocated scratch (interleaved doubles), sized at create:
   * promote = 2*n, the cf32 promote/demote. */
  double *promote;

  /* Native-float SIMD path (PFFFT) for the cf32/integer-IQ executes, used when
   * the size is PFFFT-friendly (see pffft_cf32_ok).  NULL ⇒ fall back to the
   * promote-to-double pocketfft path above.  fa/fb are 16-byte-aligned
   * interleaved-float work buffers (2*n each); fw is the PFFFT per-call work
   * buffer (2*n). */
  PFFFT_Setup *pf;
  float       *fa, *fb, *fw;

  /* Four 1-D cf32 transforms at once, in float (#3746 item 8): `row`'s
   * factors and twiddles, built over four-float vectors by the vendored
   * pocketfft.  NULL for a Bluestein length, a compiler
   * without the vector extension, or a refused allocation. */
  cfft4_plan row4;

  /* Two 1-D cf64 transforms at once (#3768), over `row`'s own twiddles.
   * NULL until dp_pocketfft_add_lanes_cf64(), and after it for a Bluestein
   * length, no vector extension or a refused allocation; row2_asked says
   * which. */
  cfft2d_plan row2;
  int         row2_asked;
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

/* Free any partially-set-up PFFFT state and clear the fields, so execute falls
 * back to the pocketfft path. */
static void
pffft_clear (dp_pocketfft_plan *p)
{
  if (p->pf)
    pffft_destroy_setup (p->pf);
  if (p->fa)
    pffft_aligned_free (p->fa);
  if (p->fb)
    pffft_aligned_free (p->fb);
  if (p->fw)
    pffft_aligned_free (p->fw);
  p->pf = NULL;
  p->fa = p->fb = p->fw = NULL;
}

/* Try to set up the native-float PFFFT fast path for the cf32/integer
 * executes. Non-fatal: on any failure (unsupported size, alloc/setup fail) it
 * leaves the fields NULL and the executes use the pocketfft promote-to-double
 * path. */
static void
pffft_try_setup (dp_pocketfft_plan *p)
{
  if (!pffft_cf32_ok (p->n))
    return;
  p->pf = pffft_new_setup ((int)p->n, PFFFT_COMPLEX);
  if (!p->pf)
    return;
  p->fa = (float *)pffft_aligned_malloc (sizeof (float) * 2 * p->n);
  p->fb = (float *)pffft_aligned_malloc (sizeof (float) * 2 * p->n);
  p->fw = (float *)pffft_aligned_malloc (sizeof (float) * 2 * p->n);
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

dp_pocketfft_plan *
dp_pocketfft_plan_1d (size_t n, int sign)
{
  if (!plan_len_ok (n))
    return NULL;
  dp_pocketfft_plan *p = (dp_pocketfft_plan *)calloc (1, sizeof (*p));
  if (!p)
    return NULL;
  p->n       = n;
  p->sign    = sign;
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

void
dp_pocketfft_destroy_plan (dp_pocketfft_plan *p)
{
  if (!p)
    return;
  destroy_cfft2d_plan (p->row2); /* before row, whose twiddles it reads */
  if (p->row)
    destroy_cfft_plan (p->row);
  destroy_cfft4_plan (p->row4);
  free (p->promote);
  pffft_clear (p);
  free (p);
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
dp_pocketfft_execute_1d (dp_pocketfft_plan *p, const void *in, void *out)
{
  /* cf64: copy in -> out, transform out in place. */
  if (in != out)
    memcpy (out, in, sizeof (double _Complex) * p->n);
  xform (p->row, p->sign, (double *)out);
}

void
dp_pocketfft_execute_1d_cf32 (dp_pocketfft_plan *p, const void *in, void *out)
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
dp_pocketfft_has_lanes (const dp_pocketfft_plan *p)
{
  return p->row4 != NULL;
}

int
dp_pocketfft_same_paths (const dp_pocketfft_plan *a,
                         const dp_pocketfft_plan *b)
{
  return (a->pf != NULL) == (b->pf != NULL)
         && (a->row4 != NULL) == (b->row4 != NULL);
}

int
dp_pocketfft_execute_1d_lanes_cf32 (dp_pocketfft_plan *p, float *g)
{
  if (!p->row4)
    return -1;
  return p->sign < 0 ? cfft4_forward (p->row4, g)
                     : cfft4_backward (p->row4, g);
}

int
dp_pocketfft_add_lanes_cf64 (dp_pocketfft_plan *p)
{
  if (!p->row2_asked)
    p->row2 = make_cfft2d_plan (p->row);
  p->row2_asked = 1;
  return p->row2 != NULL;
}

int
dp_pocketfft_asked_lanes_cf64 (const dp_pocketfft_plan *p)
{
  return p->row2_asked;
}

void
dp_pocketfft_drop_lanes_cf64 (dp_pocketfft_plan *p)
{
  if (p->row2)
    destroy_cfft2d_plan (p->row2);
  p->row2       = NULL;
  p->row2_asked = 1;
}

int
dp_pocketfft_has_lanes_cf64 (const dp_pocketfft_plan *p)
{
  return p->row2 != NULL;
}

int
dp_pocketfft_execute_1d_lanes_cf64 (dp_pocketfft_plan *p, double *g)
{
  if (!p->row2)
    return -1;
  return p->sign < 0 ? cfft2d_forward (p->row2, g)
                     : cfft2d_backward (p->row2, g);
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
exec_1d_int (dp_pocketfft_plan *p, const void *in, void *out, int is8)
{
  size_t               n = p->n, n2 = 2 * n;
  const int8_t        *s8  = (const int8_t *)in;
  const int16_t       *s16 = (const int16_t *)in;
  dp_i8_to_f32_state_t c8
      = { .iscale = 1.0f / (float)dp_format_full_scale (DP_CI8) };
  dp_i16_to_f32_state_t c16
      = { .iscale = 1.0f / (float)dp_format_full_scale (DP_CI16) };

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
dp_pocketfft_execute_1d_ci16 (dp_pocketfft_plan *p, const void *in, void *out)
{
  exec_1d_int (p, in, out, 0);
}

void
dp_pocketfft_execute_1d_ci8 (dp_pocketfft_plan *p, const void *in, void *out)
{
  exec_1d_int (p, in, out, 1);
}

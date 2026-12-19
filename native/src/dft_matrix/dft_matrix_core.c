/**
 * @file dft_matrix_core.c
 * @brief Matrix DFT: implementation. See dft_matrix_core.h for the contract.
 *
 * How one axis is evaluated
 * -------------------------
 * An axis of `K` bins over `L` samples splits its bins into `P = K / 2` pairs
 * of offsets `+-d`, plus one zero-offset bin when `K` is odd. For a pair, the
 * two bins are `exp(j s theta)` and `exp(-j s theta)`, with `theta` the
 * phase of the offset. Both are fixed by the kernel rows alone. So each
 * input line costs one pass of `dp_dot_rows_f32`, not one per bin:
 *
 *     z[n]  = x[n] a[n]                          (mix, per line)
 *     cos_p = sum z cos(theta_p), sin_p = sum z sin(theta_p)     (one pass)
 *     Y(+p) = (rc - s is) + j (ic + s rs)
 *     Y(-p) = (rc + s is) + j (ic - s rs)
 *
 * where `rc, ic` are the real and imaginary parts of `cos_p` and `rs, is`
 * those of `sin_p`. The four dots are shared by the two bins of a pair, which
 * halves the multiplies. The zero-offset bin is the one kernel row of ones.
 */

#include "doppler/dft_matrix/dft_matrix_core.h"
#include "dft_matrix_private.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "doppler/dp_simd.h"
#include "doppler/dp_state.h"

/* 2 pi, spelled out: M_PI is not guaranteed by every C library we build
 * with (clang-cl on Windows). */
#define DFT_TWO_PI 6.283185307179586476925286766559

/* a * b + c as one fused rounding wherever the compiler may emit a fused
 * multiply-add, else the plain expression. The mix in axis_apply uses it so
 * its bits cannot depend on how the compiler versions the loop; see the
 * comment there.
 *
 * The guard is keyed to the instruction, not to one compiler's macro:
 * __FMA__ is what gcc and clang define when x86 code may use FMA (clang 21
 * does not define __FP_FAST_FMAF there, even with -march=native), aarch64
 * always has it, and __FP_FAST_FMAF covers any other target whose compiler
 * says fmaf is fast. Where none holds, the compiler has no fused instruction
 * it may emit, so the plain form cannot be contracted.
 *
 * What is guaranteed: with the fusion spelled out, every compiled copy of
 * the mix loop computes the same roundings. What is measured, not proved:
 * that no other target this file is built for can contract the plain form,
 * and that the bits are the same at every stride, which
 * test_stride_lx1_is_bit_exact holds on the builds it runs on. */
#if defined(__FMA__) || defined(__aarch64__) || defined(__FP_FAST_FMAF)
#define DFT_MIX_MAC(a, b, c) fmaf ((a), (b), (c))
#else
#define DFT_MIX_MAC(a, b, c) ((a) * (b) + (c))
#endif

/** Magic and version of this object's state blob (decision 9). */
#define DFT_MATRIX_STATE_MAGIC DP_FOURCC ('D', 'F', 'M', 'X')
#define DFT_MATRIX_STATE_VERSION 1u

/* The largest phase product the object will form, with a factor of 8 of
 * headroom under DBL_MAX: the kernel's 2 pi d df n and the phasor's fc n
 * stay below it, so no regrouping of those products, which -ffast-math
 * permits, can overflow. See centre_in_range and spacing_in_range. */
#define DFT_PHASE_LIMIT (DBL_MAX / 8.0)

/* ── axis construction ─────────────────────────────────────────────────── */

/**
 * @brief Build the baseband kernel rows of an axis. Called once at create.
 *
 * Row `p-1` is `cos(2 pi d_p df n)` and row `P+p-1` is `sin(...)`, both in
 * double and stored as float, so each row's error is one float rounding
 * (decision 5, the kernel term's `sqrt(2) u_f`). An odd `K` appends a row of
 * ones.
 */
static int
axis_build_kernel (axis_t *ax)
{
  const size_t L = ax->L;
  const size_t P = ax->P;
  for (size_t p = 1; p <= P; p++)
    {
      const double d       = pair_offset (ax->K, p);
      float       *cos_row = ax->kern + (p - 1) * L;
      float       *sin_row = ax->kern + (P + p - 1) * L;
      for (size_t n = 0; n < L; n++)
        {
          /* The phase of bin offset d at sample n, in radians, computed as
           * ((2 pi) * d) * df * n in double. The phase lemma (also used for
           * the phasor, and stated in docs/design/matrix-dft.md, "The phase
           * lemma"): every double operation rounds once, so a result differs
           * from its exact value by at most u times its magnitude, u = 2^-53.
           * The constant 2 pi is rounded once and three products follow, so
           * the relative error is at most 4u and
           *
           *     |theta_computed - theta_exact| <= 4u |theta|.
           *
           * At |d df n| <= 2^20 cycles that is under 3e-9 rad. The stored
           * float cos and sin add at most sqrt(2) 2^-24 on top. The harness
           * reads these rows back through dft_matrix_private.h and checks the
           * sum against the exact phase
           * (native/validation/dft_matrix_certify.c, "phase"), so computing
           * theta in float is caught, not argued. */
          const double theta = DFT_TWO_PI * d * ax->df * (double)n;
          cos_row[n]         = (float)cos (theta);
          sin_row[n]         = (float)sin (theta);
        }
    }
  if (ax->K & 1u)
    {
      float *ones = ax->kern + 2 * P * L;
      for (size_t n = 0; n < L; n++)
        ones[n] = 1.0f;
    }
  return 1;
}

/**
 * @brief Rebuild the phasors `a[n] = exp(j sign 2 pi fc n)` of an axis.
 *
 * The phase is `fc * n` in double, reduced to `[-1/2, 1/2]` cycles before
 * the `cos`/`sin`, so a large `n` does not lose the fraction. Under the phase
 * lemma (docs/design/matrix-dft.md) the product `fc * n` has error at most
 * `u |fc| n` cycles, the reduction `cyc - rint(cyc)` is exact, and the
 * `2 pi` multiply adds two roundings, so the phase error is at most
 * `2 pi u (|fc| n + 2)` radians. Only this rebuild runs on retune: the
 * kernel does not depend on the centre.
 *
 * Why the reduction is exact: with `r = rint(cyc)`, `cyc` and `r` are within
 * half a cycle of each other, so either `r = 0` (the difference is `cyc`
 * itself) or `r/2 <= cyc <= 2r` and Sterbenz's lemma makes `cyc - r` exact.
 * `cyc - floor(cyc)` was not: for `-1/2 < cyc < 0` it rounds, and at
 * `fc = -1e-20` it gives `1.0` where the exact value is `1 - 1e-20 n`.
 */
static void
axis_build_phasor (axis_t *ax, int sign)
{
  for (size_t n = 0; n < ax->L; n++)
    {
      const double cyc   = ax->fc * (double)n;
      const double frac  = cyc - rint (cyc);
      const double theta = DFT_TWO_PI * frac;
      ax->a_re[n]        = (float)cos (theta);
      ax->a_im[n]        = (float)(sign * sin (theta));
    }
}

/**
 * @brief `count` elements of `elem` bytes, or NULL when the product wraps.
 *
 * Every allocation in create goes through here. An unchecked `count * sizeof`
 * on a huge length wraps to a small block, and the writes then run past it.
 */
static void *
checked_alloc (size_t count, size_t elem)
{
  size_t bytes = 0;
  if (!dp_size_mul (count, elem, &bytes))
    return NULL;
  return malloc (bytes);
}

/** max(L - 1, 1): the largest sample index, or 1 for a one-sample axis. */
static double
span_samples (size_t L)
{
  return L > 1 ? (double)(L - 1) : 1.0;
}

/**
 * @brief Whether a centre is within range: `|fc| max(L - 1, 1)` at most
 * DFT_PHASE_LIMIT.
 *
 * axis_build_phasor forms `fc * n` for `n < L`. The check does not mirror
 * that arithmetic: under -ffast-math the compiler may regroup it, and at
 * `L = 1` a product with zero can come out 0 in one grouping and NaN in
 * another. Instead `|fc|` is compared with the limit divided by the span,
 * a division that cannot overflow, and the limit leaves a factor of 8 under
 * DBL_MAX. A NaN compares false, so it is refused; so is an infinity.
 *
 * The only range check on a centre: create, retune and set_state call it.
 */
static int
centre_in_range (size_t L, double fc)
{
  return fabs (fc) <= DFT_PHASE_LIMIT / span_samples (L);
}

/**
 * @brief Whether a spacing is within range: `2 pi d_max |df| max(L - 1, 1)`
 * at most DFT_PHASE_LIMIT, with `d_max = (K - 1) / 2` the largest bin offset.
 *
 * The same shape as centre_in_range: `|df|` against the limit divided by
 * the span `2 pi d_max max(L - 1, 1)`, which cannot overflow. The span uses
 * the largest offset, `pair_offset (K, K / 2)`. With no pair (`K = 1`) the
 * kernel is a row of ones and forms no phase, so the spacing need only be
 * finite: the contract refuses a non-finite spacing whatever the count.
 *
 * The only range check on a spacing.
 */
static int
spacing_in_range (size_t L, size_t K, double df)
{
  if (K / 2 == 0)
    return isfinite (df);
  const double span = DFT_TWO_PI * pair_offset (K, K / 2) * span_samples (L);
  return fabs (df) <= DFT_PHASE_LIMIT / span;
}

/**
 * @brief Allocate and fill one axis. Returns 0 when memory or size runs out.
 *
 * `L` and `K` are non-zero, checked by dp_dft_matrix_create. The kernel size
 * `nrows * L` is checked here, so a huge geometry fails cleanly.
 */
static int
axis_init (axis_t *ax, size_t L, size_t K, double fc, double df)
{
  memset (ax, 0, sizeof *ax);
  ax->L     = L;
  ax->K     = K;
  ax->P     = K / 2;
  ax->nrows = 2 * ax->P + ((K & 1u) ? 1u : 0u);
  ax->fc    = fc;
  ax->df    = df;
  size_t kn = 0;
  if (!dp_size_mul (ax->nrows, L, &kn))
    return 0;
  ax->kern = checked_alloc (kn, sizeof *ax->kern);
  ax->a_re = checked_alloc (L, sizeof *ax->a_re);
  ax->a_im = checked_alloc (L, sizeof *ax->a_im);
  if (!ax->kern || !ax->a_re || !ax->a_im)
    return 0;
  axis_build_kernel (ax);
  return 1;
}

static void
axis_free (axis_t *ax)
{
  free (ax->kern);
  free (ax->a_re);
  free (ax->a_im);
  memset (ax, 0, sizeof *ax);
}

/* ── one line through one axis ─────────────────────────────────────────── */

/**
 * @brief Evaluate one axis on one line: mix, one dot pass, combine the pairs.
 *
 * @param ax         The axis (its kernel and phasors).
 * @param sign       -1 or +1, as in the phasors.
 * @param src        The line's first sample. Sample `n` is `src[n *
 * src_stride]`.
 * @param src_stride Distance between the line's samples in the source.
 * @param dst        Receives the `K` bins. Bin `k` is `dst[k * dst_stride]`.
 * @param dst_stride Distance between bins in the destination.
 * @param zr, zi     Scratch for the mixed line, `L` floats each.
 * @param dre, dim   Scratch for the dot outputs, `nrows` floats each.
 */
static void
axis_apply (const axis_t *ax, int sign, const float _Complex *src,
            size_t src_stride, float _Complex *dst, size_t dst_stride,
            float *zr, float *zi, float *dre, float *dim)
{
  const size_t L = ax->L;
  const size_t P = ax->P;

  /* z[n] = x[n] a[n]: the one complex multiply per sample (decision 1).
   * Each part is written as one fused multiply-add, DFT_MIX_MAC, wherever
   * the compiler may emit FMA. Left as `a*c - b*d`, the tree's -ffast-math
   * lets the compiler contract it into a multiply-add of its own choosing, and
   * it versions this loop by stride (unit stride vectorized, any other stride
   * a second copy), choosing differently in each: a column read at stride 1
   * and the same column read at the row stride gave different last bits
   * (pinned by test_stride_lx1_is_bit_exact). With the
   * fusion spelled out, every version of the loop computes the same
   * rounding, so every stride gets the same bits and the loop keeps its
   * speed. Where the compiler may not emit FMA it has nothing to contract
   * into; DFT_MIX_MAC's comment says what is guaranteed and what is only
   * measured. */
  for (size_t n = 0; n < L; n++)
    {
      const float _Complex x = src[n * src_stride];
      const float xr = crealf (x), xi = cimagf (x);
      const float ar = ax->a_re[n], ai = ax->a_im[n];
      zr[n] = DFT_MIX_MAC (xr, ar, -(xi * ai));
      zi[n] = DFT_MIX_MAC (xr, ai, xi * ar);
    }

  dp_dot_rows_f32 (zr, zi, ax->kern, ax->nrows, L, dre, dim);

  const double s = (double)sign;
  for (size_t p = 1; p <= P; p++)
    {
      /* rc, ic: the cosine dots; rs, is: the sine dots (decision 2). */
      const double rc = dre[p - 1], ic = dim[p - 1];
      const double rs = dre[P + p - 1], is = dim[P + p - 1];
      /* Pair p has plus offset d_p and minus offset -d_p. For an odd K the
       * plus bin sits at P + p; for an even K at P + p - 1, because the
       * centre is half a bin below index P. */
      const size_t plus  = (ax->K & 1u) ? P + p : P + p - 1;
      const size_t minus = P - p;
      const float _Complex yp
          = (float)(rc - s * is) + I * (float)(ic + s * rs);
      const float _Complex ym
          = (float)(rc + s * is) + I * (float)(ic - s * rs);
      dst[plus * dst_stride]  = yp;
      dst[minus * dst_stride] = ym;
    }
  if (ax->K & 1u)
    dst[P * dst_stride] = (float)dre[2 * P] + I * (float)dim[2 * P];
}

/* ── lifecycle ─────────────────────────────────────────────────────────── */

/** Largest scratch dimension used by a line or a kernel. */
static size_t
max_size (size_t a, size_t b)
{
  return a > b ? a : b;
}

dp_dft_matrix_state_t *
dp_dft_matrix_create (size_t ly, size_t lx, dp_dft_axis_t rows,
                      dp_dft_axis_t cols, int sign, int nthreads)
{
  (void)nthreads; /* accepted; the threads step is not built yet */

  if (ly == 0 || lx == 0 || rows.count == 0 || cols.count == 0)
    return NULL;
  /* A NaN or infinite centre or spacing, or a finite one whose largest
   * phase is past DFT_PHASE_LIMIT: either could put NaN into the phasors
   * or kernels. */
  if (!centre_in_range (ly, rows.fc) || !centre_in_range (lx, cols.fc)
      || !spacing_in_range (ly, rows.count, rows.df)
      || !spacing_in_range (lx, cols.count, cols.df))
    return NULL;
  if (sign != -1 && sign != 1)
    return NULL;

  size_t nout = 0, tlen = 0, ulen = 0;
  if (!dp_size_mul (rows.count, cols.count, &nout)
      || !dp_size_mul (ly, cols.count, &tlen)
      || !dp_size_mul (lx, rows.count, &ulen))
    return NULL;

  dp_dft_matrix_state_t *s = calloc (1, sizeof *s);
  if (!s)
    return NULL;
  s->ly    = ly;
  s->lx    = lx;
  s->nr    = rows.count;
  s->nc    = cols.count;
  s->nout  = nout;
  s->sign  = sign;
  s->fc_r0 = rows.fc;
  s->fc_c0 = cols.fc;

  const size_t nrmax
      = max_size (2 * (rows.count / 2) + 1, 2 * (cols.count / 2) + 1);
  const size_t linemax = max_size (ly, lx);
  s->t                 = checked_alloc (tlen, sizeof *s->t);
  s->u                 = checked_alloc (ulen, sizeof *s->u);
  s->zr                = checked_alloc (linemax, sizeof *s->zr);
  s->zi                = checked_alloc (linemax, sizeof *s->zi);
  s->dre               = checked_alloc (nrmax, sizeof *s->dre);
  s->dim               = checked_alloc (nrmax, sizeof *s->dim);

  const int ok = s->t && s->u && s->zr && s->zi && s->dre && s->dim
                 && axis_init (&s->ay, ly, rows.count, rows.fc, rows.df)
                 && axis_init (&s->ax, lx, cols.count, cols.fc, cols.df);
  if (!ok)
    {
      dp_dft_matrix_destroy (s);
      return NULL;
    }
  axis_build_phasor (&s->ay, sign);
  axis_build_phasor (&s->ax, sign);
  return s;
}

dp_dft_matrix_state_t *
dp_dft_matrix_create_flat (size_t ly, size_t lx, double fc_rows,
                           double df_rows, size_t count_rows, double fc_cols,
                           double df_cols, size_t count_cols, int sign,
                           int nthreads)
{
  const dp_dft_axis_t rows = { fc_rows, df_rows, count_rows };
  const dp_dft_axis_t cols = { fc_cols, df_cols, count_cols };
  return dp_dft_matrix_create (ly, lx, rows, cols, sign, nthreads);
}

void
dp_dft_matrix_destroy (dp_dft_matrix_state_t *s)
{
  if (!s)
    return;
  axis_free (&s->ay);
  axis_free (&s->ax);
  free (s->t);
  free (s->u);
  free (s->zr);
  free (s->zi);
  free (s->dre);
  free (s->dim);
  free (s);
}

int
dp_dft_matrix_retune (dp_dft_matrix_state_t *s, double fc_rows, double fc_cols)
{
  /* A NaN or infinite centre, or one past DFT_PHASE_LIMIT, could put NaN
   * into every phasor. Refused before anything is written, so the object
   * keeps its old centres. */
  if (!centre_in_range (s->ay.L, fc_rows)
      || !centre_in_range (s->ax.L, fc_cols))
    return DP_ERR_INVALID;
  s->ay.fc = fc_rows;
  s->ax.fc = fc_cols;
  axis_build_phasor (&s->ay, s->sign);
  axis_build_phasor (&s->ax, s->sign);
  return DP_OK;
}

void
dp_dft_matrix_reset (dp_dft_matrix_state_t *s)
{
  /* No scratch is cleared here. An execute in x-first order fills all of t
   * (one row per input row) before stage y reads it; the y-first order fills
   * all of u the same way. So each call overwrites, before reading, every
   * element of the scratch its order uses, and a value left by an earlier
   * call is overwritten, never read. `test_scratch_does_not_leak` holds that:
   * execute A then B on one state equals a fresh state on B, bit for bit,
   * with no reset between. */
  dp_dft_matrix_retune (s, s->fc_r0, s->fc_c0);
}

/* ── execute ───────────────────────────────────────────────────────────── */

size_t
dp_dft_matrix_execute_max_out (const dp_dft_matrix_state_t *s, size_t n_in)
{
  (void)n_in;
  return s->nout;
}

/**
 * @brief Whether the cost formula runs stage x first (decision 4).
 *
 * x first costs `Ly C (Lx + R)` and y first costs `Lx R (Ly + C)`. The
 * smaller total runs first, and a tie runs x first.
 */
static int
x_first_by_formula (const dp_dft_matrix_state_t *s)
{
  const double xf = (double)s->ly * (double)s->nc * (double)(s->lx + s->nr);
  const double yf = (double)s->lx * (double)s->nr * (double)(s->ly + s->nc);
  return xf <= yf;
}

size_t
dp_dft_matrix_execute_order (dp_dft_matrix_state_t *s,
                             const float _Complex *in, size_t n_in,
                             size_t in_row_stride, float _Complex *out,
                             size_t max_out, int x_first)
{
  /* 0 names the contiguous block. It is not a usable stride, so it cannot
   * be confused with one, and the Python default relies on it. */
  if (in_row_stride == 0)
    in_row_stride = s->lx;
  /* Refusals next: nothing is written when any of them holds. */
  if (in_row_stride < s->lx)
    return SIZE_MAX;
  size_t extent = 0;
  if (!dp_size_mul (s->ly - 1, in_row_stride, &extent))
    return SIZE_MAX;
  if (extent > SIZE_MAX - s->lx)
    return SIZE_MAX;
  extent += s->lx;
  if (n_in < extent)
    return SIZE_MAX;
  if (max_out < s->nout)
    return SIZE_MAX;

  const size_t ly = s->ly, lx = s->lx, nr = s->nr, nc = s->nc;
  if (x_first)
    {
      /* Stage x: each input row y to C bins, T[y][c]. */
      for (size_t y = 0; y < ly; y++)
        axis_apply (&s->ax, s->sign, in + y * in_row_stride, 1, s->t + y * nc,
                    1, s->zr, s->zi, s->dre, s->dim);
      /* Stage y: each column c of T to R bins, written straight to Y. */
      for (size_t c = 0; c < nc; c++)
        axis_apply (&s->ay, s->sign, s->t + c, nc, out + c, nc, s->zr, s->zi,
                    s->dre, s->dim);
    }
  else
    {
      /* Stage y: each input column x to R bins, U[x][r]. */
      for (size_t x = 0; x < lx; x++)
        axis_apply (&s->ay, s->sign, in + x, in_row_stride, s->u + x * nr, 1,
                    s->zr, s->zi, s->dre, s->dim);
      /* Stage x: each row r of U to C bins, written straight to Y. */
      for (size_t r = 0; r < nr; r++)
        axis_apply (&s->ax, s->sign, s->u + r, nr, out + r * nc, 1, s->zr,
                    s->zi, s->dre, s->dim);
    }
  return s->nout;
}

size_t
dp_dft_matrix_execute (dp_dft_matrix_state_t *s, const float _Complex *in,
                       size_t n_in, size_t in_row_stride, float _Complex *out,
                       size_t max_out)
{
  return dp_dft_matrix_execute_order (s, in, n_in, in_row_stride, out, max_out,
                                      x_first_by_formula (s));
}

/* ── getters ───────────────────────────────────────────────────────────── */

size_t
dp_dft_matrix_get_ly (const dp_dft_matrix_state_t *s)
{
  return s->ly;
}
size_t
dp_dft_matrix_get_lx (const dp_dft_matrix_state_t *s)
{
  return s->lx;
}
size_t
dp_dft_matrix_get_count_rows (const dp_dft_matrix_state_t *s)
{
  return s->nr;
}
size_t
dp_dft_matrix_get_count_cols (const dp_dft_matrix_state_t *s)
{
  return s->nc;
}

/* ── state blob (decision 9) ───────────────────────────────────────────── */

/**
 * The blob: the geometry (`ly`, `lx`, both counts, `sign`, both spacings) and
 * the two centres. The geometry is a reject key; the centres are restored.
 * The thread count is absent, so it is not a reject key.
 */
#define DFT_MATRIX_BLOB_BYTES                                                 \
  (sizeof (dp_state_hdr_t) + 4 * sizeof (uint64_t) + sizeof (uint32_t)        \
   + 4 * sizeof (double))

size_t
dp_dft_matrix_state_bytes (const dp_dft_matrix_state_t *s)
{
  (void)s;
  return DFT_MATRIX_BLOB_BYTES;
}

void
dp_dft_matrix_get_state (const dp_dft_matrix_state_t *s, void *blob)
{
  DP_GET_OPEN (DFT_MATRIX_STATE_MAGIC, DFT_MATRIX_STATE_VERSION,
               DFT_MATRIX_BLOB_BYTES);
  dp_w_u64 (&_w, (uint64_t)s->ly);
  dp_w_u64 (&_w, (uint64_t)s->lx);
  dp_w_u64 (&_w, (uint64_t)s->nr);
  dp_w_u64 (&_w, (uint64_t)s->nc);
  dp_w_u32 (&_w, (uint32_t)(int32_t)s->sign);
  dp_w_f64 (&_w, s->ay.df);
  dp_w_f64 (&_w, s->ax.df);
  dp_w_f64 (&_w, s->ay.fc);
  dp_w_f64 (&_w, s->ax.fc);
}

int
dp_dft_matrix_set_state (dp_dft_matrix_state_t *s, const void *blob)
{
  DP_SET_OPEN (DFT_MATRIX_STATE_MAGIC, DFT_MATRIX_STATE_VERSION,
               DFT_MATRIX_BLOB_BYTES);

  /* Decode the whole blob into locals before anything is written, so a
   * rejected blob leaves the object as it was. */
  const uint64_t ly  = dp_r_u64 (&_r);
  const uint64_t lx  = dp_r_u64 (&_r);
  const uint64_t nr  = dp_r_u64 (&_r);
  const uint64_t nc  = dp_r_u64 (&_r);
  const int      sg  = (int32_t)dp_r_u32 (&_r);
  const double   dfr = dp_r_f64 (&_r);
  const double   dfc = dp_r_f64 (&_r);
  const double   fcr = dp_r_f64 (&_r);
  const double   fcc = dp_r_f64 (&_r);

  if (ly != s->ly || lx != s->lx || nr != s->nr || nc != s->nc || sg != s->sign
      || dfr != s->ay.df || dfc != s->ax.df)
    return DP_ERR_INVALID;
  if (!centre_in_range (s->ay.L, fcr) || !centre_in_range (s->ax.L, fcc))
    return DP_ERR_INVALID;

  dp_dft_matrix_retune (s, fcr, fcc);
  return DP_OK;
}

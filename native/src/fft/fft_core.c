#include "doppler/fft/fft_core.h"
#include "doppler/fft/fft_private.h"
#include "doppler/pocketfft/pocketfft_private.h"
#include <stdint.h>
#include <string.h>

/* A pocketfft plan is fixed at state->n and writes every one of those n
 * bins, so it can never be pointed at a buffer smaller than n.  When a
 * caller's capacity is short, transform into scratch and hand back the
 * prefix that fits -- the same answer the sized call would have put in
 * those slots, just fewer of them.  The scratch is sized for CF64 so one
 * allocation serves both plans, and it is allocated on first use: every
 * in-tree caller (and the Python binding, which sizes from *_max_out())
 * passes max_out == n and never touches this path. */
static double _Complex *
trunc_buf (dp_fft_state_t *state)
{
  if (!state->work_trunc)
    state->work_trunc
        = (double _Complex *)dp_xcalloc (state->n, sizeof *state->work_trunc);
  return state->work_trunc;
}

/* Walk down from n until the remaining cofactor, after dividing out every
 * 2, 3, 5 and 7, is 1. The gaps between 7-smooth numbers are small at the
 * lengths a caller bounds (a few percent of m), so the walk is short. */
size_t
dp_fft_smooth_floor (size_t n)
{
  for (size_t m = n; m > 0; m--)
    {
      size_t r = m;
      while (r % 2 == 0)
        r /= 2;
      while (r % 3 == 0)
        r /= 3;
      while (r % 5 == 0)
        r /= 5;
      while (r % 7 == 0)
        r /= 7;
      if (r == 1)
        return m;
    }
  return 0;
}

void
dp_fft_pad_spectrum (const float _Complex *p, size_t n, float _Complex *q,
                     size_t m)
{
  if (n == 0 || m < n) /* outside the domain: nothing to pad, no room */
    return;
  if (m == n)
    {
      memcpy (q, p, n * sizeof (*q));
      return;
    }
  memset (q, 0, m * sizeof (*q));
  const size_t h = n / 2;
  for (size_t k = 0; k <= h; k++)
    q[k] = p[k];
  for (size_t k = h + 1; k < n; k++)
    q[m - n + k] = p[k];
  if (n % 2 == 0)
    {
      /* The Nyquist bin is both +n/2 and -n/2: half to each. */
      q[h] *= 0.5f;
      q[m - h] = q[h];
    }
}

dp_fft_state_t *
dp_fft_create (size_t n, int sign, int nthreads)
{
  (void)nthreads;
  dp_fft_state_t *state = malloc (sizeof (*state));
  if (!state)
    return NULL;
  state->plan_f64 = dp_pocketfft_plan_1d (n, sign);
  state->plan_f32 = dp_pocketfft_plan_1d (n, sign);
  if (!state->plan_f64 || !state->plan_f32)
    {
      dp_pocketfft_destroy_plan (state->plan_f64);
      dp_pocketfft_destroy_plan (state->plan_f32);
      free (state);
      return NULL;
    }
  state->n           = n;
  state->sign        = sign;
  state->work_trunc  = NULL;
  state->many_in     = NULL;
  state->many_out    = NULL;
  state->many_bytes  = 0;
  state->many_hi     = 0;
  state->many_es     = 0;
  state->many_gather = DP_FFT_MANY_GATHER;
  return state;
}

void
dp_fft_destroy (dp_fft_state_t *state)
{
  if (!state)
    return;
  dp_pocketfft_destroy_plan (state->plan_f64);
  dp_pocketfft_destroy_plan (state->plan_f32);
  free (state->work_trunc);
  free (state->many_in);
  free (state->many_out);
  free (state);
}

void
dp_fft_reset (dp_fft_state_t *state)
{
  (void)state; /* plans are immutable after creation */
}

size_t
dp_fft_execute_cf64_max_out (dp_fft_state_t *state)
{
  return state->n;
}

size_t
dp_fft_execute_cf64 (dp_fft_state_t *state, const double _Complex *in,
                     size_t n_in, double _Complex *out, size_t max_out)
{
  /* n_in is documented "must equal state->n" and is the only thing that
   * says how long the caller's array is: the plan reads state->n samples
   * whatever n_in was, so a shorter array is a heap over-read and a longer
   * one is silently truncated. Refuse before touching anything (#1925). */
  if (n_in != state->n)
    return SIZE_MAX;
  if (max_out >= state->n)
    {
      dp_pocketfft_execute_1d (state->plan_f64, in, out);
      return state->n;
    }
  double _Complex *scratch = trunc_buf (state);
  dp_pocketfft_execute_1d (state->plan_f64, in, scratch);
  memcpy (out, scratch, max_out * sizeof (*out));
  return max_out;
}

size_t
dp_fft_execute_cf32_max_out (dp_fft_state_t *state)
{
  return state->n;
}

size_t
dp_fft_execute_cf32 (dp_fft_state_t *state, const float _Complex *in,
                     size_t n_in, float _Complex *out, size_t max_out)
{
  /* n_in is documented "must equal state->n" and is the only thing that
   * says how long the caller's array is: the plan reads state->n samples
   * whatever n_in was, so a shorter array is a heap over-read and a longer
   * one is silently truncated. Refuse before touching anything (#1925). */
  if (n_in != state->n)
    return SIZE_MAX;
  if (max_out >= state->n)
    {
      dp_pocketfft_execute_1d_cf32 (state->plan_f32, in, out);
      return state->n;
    }
  float _Complex *scratch = (float _Complex *)trunc_buf (state);
  dp_pocketfft_execute_1d_cf32 (state->plan_f32, in, scratch);
  memcpy (out, scratch, max_out * sizeof (*out));
  return max_out;
}

size_t
dp_fft_execute_inplace_cf64_max_out (dp_fft_state_t *state)
{
  return state->n;
}

size_t
dp_fft_execute_inplace_cf64 (dp_fft_state_t *state, const double _Complex *in,
                             size_t n_in, double _Complex *out, size_t max_out)
{
  /* Copy in→out so the plan can transform the buffer in place.
   * Avoids a scratch allocation inside pocketfft at the cost of
   * one memcpy per call.  n_in must equal state->n (#1925): a shorter
   * input used to transform a buffer whose tail was never written. */
  if (n_in != state->n)
    return SIZE_MAX;
  const size_t n = state->n;
  if (max_out >= state->n)
    {
      memcpy (out, in, n * sizeof (*out));
      dp_pocketfft_execute_1d (state->plan_f64, out, out);
      return state->n;
    }
  double _Complex *scratch = trunc_buf (state);
  memcpy (scratch, in, n * sizeof (*scratch));
  dp_pocketfft_execute_1d (state->plan_f64, scratch, scratch);
  memcpy (out, scratch, max_out * sizeof (*out));
  return max_out;
}

size_t
dp_fft_execute_inplace_cf32_max_out (dp_fft_state_t *state)
{
  return state->n;
}

size_t
dp_fft_execute_inplace_cf32 (dp_fft_state_t *state, const float _Complex *in,
                             size_t n_in, float _Complex *out, size_t max_out)
{
  if (n_in != state->n)
    return SIZE_MAX;
  const size_t n = state->n;
  if (max_out >= state->n)
    {
      memcpy (out, in, n * sizeof (*out));
      dp_pocketfft_execute_1d_cf32 (state->plan_f32, out, out);
      return state->n;
    }
  float _Complex *scratch = (float _Complex *)trunc_buf (state);
  memcpy (scratch, in, n * sizeof (*scratch));
  dp_pocketfft_execute_1d_cf32 (state->plan_f32, scratch, scratch);
  memcpy (out, scratch, max_out * sizeof (*out));
  return max_out;
}

size_t
dp_fft_execute_ci16_max_out (dp_fft_state_t *state)
{
  return state->n;
}

size_t
dp_fft_execute_ci16 (dp_fft_state_t *state, const int16_t *in, size_t n_in,
                     float _Complex *out)
{
  /* n_in is documented "must equal state->n" and is the only thing that
   * says how long the caller's array is: the plan reads state->n samples
   * whatever n_in was, so a shorter array is a heap over-read and a longer
   * one is silently truncated. Refuse before touching anything (#1925). */
  if (n_in != state->n)
    return SIZE_MAX;
  dp_pocketfft_execute_1d_ci16 (state->plan_f32, in, out);
  return state->n;
}

size_t
dp_fft_execute_ci8_max_out (dp_fft_state_t *state)
{
  return state->n;
}

size_t
dp_fft_execute_ci8 (dp_fft_state_t *state, const int8_t *in, size_t n_in,
                    float _Complex *out)
{
  /* n_in is documented "must equal state->n" and is the only thing that
   * says how long the caller's array is: the plan reads state->n samples
   * whatever n_in was, so a shorter array is a heap over-read and a longer
   * one is silently truncated. Refuse before touching anything (#1925). */
  if (n_in != state->n)
    return SIZE_MAX;
  dp_pocketfft_execute_1d_ci8 (state->plan_f32, in, out);
  return state->n;
}

/* ── many sequences at any strides ─────────────────────────────────────── */

/* The geometry dp_fft_execute_many_*() refuse, checked before anything is
 * touched: 0 when the call may run. */
static int
many_refused (const dp_fft_state_t *s, size_t len, size_t count,
              ptrdiff_t out_stride, size_t max_out)
{
  size_t need;
  if (len == 0 || len > s->n || out_stride == 0)
    return 1;
  if (!dp_size_mul (count, s->n, &need))
    return 1;
  return max_out < need;
}

/* Sequences gathered side by side for an element of @p es bytes. */
static size_t
gather_width (const dp_fft_state_t *s, size_t es)
{
  size_t t = s->many_gather * sizeof (float _Complex) / es;
  return t < 1 ? 1 : t;
}

/* The gather (and, when @p scatter, the scatter) buffer for up to @p width
 * sequences of @p es-byte elements, with every element at or past @p len
 * of each column zero; returns the sequences the buffer actually holds.
 *
 * A gather is 16 * n elements, which at a large n is a large allocation
 * made by an ordinary call, so it is asked for with the non-aborting
 * allocator and halved on refusal: the error bound holds at any width, so
 * a narrower one costs only speed (the "degrade, never fail" rule
 * dp_parallel.h states).  One sequence is the floor, O(n) like
 * work_trunc, and is allocated the way every grow-on-demand buffer here
 * is.  The zeros are kept rather than rewritten: a column is only ever
 * written below the len of the call writing it, so many_hi bounds what a
 * later, shorter call has to clear. */
static size_t
gather_alloc (dp_fft_state_t *s, size_t width, size_t es, size_t len,
              int scatter)
{
  const size_t n = s->n, row = n * es;
  if (s->many_bytes / row < width || (scatter && !s->many_out))
    {
      free (s->many_in);
      free (s->many_out);
      size_t t = width;
      for (;; t /= 2)
        {
          if (t <= 1)
            {
              t           = 1;
              s->many_in  = dp_xcallocn (1, n, es);
              s->many_out = scatter ? dp_xcallocn (1, n, es) : NULL;
              break;
            }
          s->many_in  = dp_callocn (t, n, es);
          s->many_out = scatter ? dp_callocn (t, n, es) : NULL;
          if (s->many_in && (!scatter || s->many_out))
            break;
          free (s->many_in);
          free (s->many_out);
        }
      s->many_bytes = t * row;
      s->many_hi    = 0;
      s->many_es    = es;
    }
  if (es != s->many_es)
    {
      memset (s->many_in, 0, s->many_bytes);
      s->many_hi = 0;
      s->many_es = es;
    }
  const size_t held = s->many_bytes / row;
  if (len < s->many_hi)
    {
      unsigned char *b = (unsigned char *)s->many_in;
      for (size_t q = 0; q < held; q++)
        memset (b + (q * n + len) * es, 0, (s->many_hi - len) * es);
    }
  s->many_hi = len;
  return held < width ? held : width;
}

/* Sequences dp_fft_execute_many_cf32() runs four at a time through the
 * float lane build of the passes: a multiple of four, or none when the
 * plan has no lane build (docs/design/fft-many-simd.md). */
static size_t
lanes_cf32 (const dp_fft_state_t *s, size_t count)
{
  return dp_pocketfft_has_lanes (s->plan_f32) ? count / 4 * 4 : 0;
}

/* Runs sequences [0, nl) four at a time, gathered straight into the lane
 * layout (sample j of the four is 8 floats: real parts, then imaginary
 * parts) in many_in and scattered straight from it, so the lanes need no
 * second buffer.  Returns the sequences done: fewer than nl only when
 * many_in holds less than one group or a transform's scratch was
 * refused, and the caller runs the rest one at a time.  The lanes write
 * whole columns of many_in, so many_hi is raised to n and the next
 * gather_alloc() restores the zero tail the one-at-a-time path keeps. */
static size_t
many_lanes_cf32 (dp_fft_state_t *s, const float _Complex *in, size_t len,
                 size_t nl, ptrdiff_t is, ptrdiff_t id,
                 const float _Complex *w, float _Complex *out, ptrdiff_t os,
                 ptrdiff_t od)
{
  const size_t n = s->n;
  float       *L = (float *)s->many_in;
  size_t       k = 0;
  if (s->many_bytes / (n * sizeof (float _Complex)) < 4)
    return 0;
  for (; k < nl; k += 4)
    {
      const float _Complex *src = in + (ptrdiff_t)k * id;
      for (size_t j = 0; j < len; j++, src += is)
        {
          float *l = L + 8 * j;
          for (int q = 0; q < 4; q++)
            {
              const float _Complex x
                  = w ? src[(ptrdiff_t)q * id] * w[j] : src[(ptrdiff_t)q * id];
              l[q]     = crealf (x);
              l[4 + q] = cimagf (x);
            }
        }
      memset (L + 8 * len, 0, 8 * (n - len) * sizeof *L);
      if (dp_pocketfft_execute_1d_lanes_cf32 (s->plan_f32, L) != 0)
        break;
      float _Complex *dst = out + (ptrdiff_t)k * od;
      for (size_t b = 0; b < n; b++, dst += os)
        {
          const float *l = L + 8 * b;
          for (int q = 0; q < 4; q++)
            {
              /* A float _Complex is two floats, real first (C99 6.2.5). */
              float *d = (float *)(dst + (ptrdiff_t)q * od);
              d[0]     = l[q];
              d[1]     = l[4 + q];
            }
        }
    }
  s->many_hi = n;
  return k;
}

/* CF64 has no lane build. */
static size_t
lanes_none (const dp_fft_state_t *s, size_t count)
{
  (void)s;
  (void)count;
  return 0;
}

static size_t
many_lanes_none (dp_fft_state_t *s, const double _Complex *in, size_t len,
                 size_t nl, ptrdiff_t is, ptrdiff_t id,
                 const double _Complex *w, double _Complex *out, ptrdiff_t os,
                 ptrdiff_t od)
{
  (void)s, (void)in, (void)len, (void)nl, (void)is, (void)id, (void)w;
  (void)out, (void)os, (void)od;
  return 0;
}

/* One body, two element types.  T is the element, EXEC the single
 * transform each sequence runs through, LANES how many sequences go four
 * at a time through LANES_RUN first. */
#define DP_FFT_MANY_DEFINE(SUFFIX, T, EXEC, LANES, LANES_RUN)                   \
  size_t dp_fft_execute_many_##SUFFIX (                                         \
      dp_fft_state_t *state, const T *in, size_t len, size_t count,             \
      ptrdiff_t in_stride, ptrdiff_t in_dist, const T *w, T *out,               \
      ptrdiff_t out_stride, ptrdiff_t out_dist, size_t max_out)                 \
  {                                                                             \
    if (many_refused (state, len, count, out_stride, max_out))                  \
      return SIZE_MAX;                                                          \
    const size_t n = state->n;                                                  \
    if (count == 0)                                                             \
      return 0;                                                                 \
    /* A whole contiguous sequence needs no gather: transform it where it       \
       lies.  Bins are those of the same samples either way. */                 \
    const int    direct  = in_stride == 1 && len == n && !w;                    \
    const int    scatter = out_stride != 1;                                     \
    size_t       width   = gather_width (state, sizeof (T));                    \
    size_t       k_first = 0;                                                   \
    const size_t nl      = LANES (state, count);                                \
    if (nl)                                                                     \
      {                                                                         \
        width   = gather_alloc (state, width, sizeof (T), len, scatter);        \
        k_first = LANES_RUN (state, in, len, nl, in_stride, in_dist, w, out,    \
                             out_stride, out_dist);                             \
      }                                                                         \
    if (k_first < count && (!direct || scatter))                                \
      width = gather_alloc (state, width, sizeof (T), len, scatter);            \
    T *g = (T *)state->many_in, *o = (T *)state->many_out;                      \
    for (size_t k0 = k_first; k0 < count; k0 += width)                          \
      {                                                                         \
        const size_t nc = count - k0 < width ? count - k0 : width;              \
        if (!direct)                                                            \
          {                                                                     \
            /* Row-major over the gather: for a column access each j reads      \
               nc neighbours in one run (#2666). */                             \
            /* The weight is applied as the sample is gathered: one pass        \
               over the input instead of two (bench_fft_core's                  \
               many_cols_weighted row). */                                      \
            for (size_t j = 0; j < len; j++)                                    \
              {                                                                 \
                const T *src = in + (ptrdiff_t)k0 * in_dist                     \
                               + (ptrdiff_t)j * in_stride;                      \
                if (w)                                                          \
                  {                                                             \
                    const T wj = w[j];                                          \
                    for (size_t q = 0; q < nc; q++)                             \
                      g[q * n + j] = src[(ptrdiff_t)q * in_dist] * wj;          \
                  }                                                             \
                else                                                            \
                  for (size_t q = 0; q < nc; q++)                               \
                    g[q * n + j] = src[(ptrdiff_t)q * in_dist];                 \
              }                                                                 \
          }                                                                     \
        for (size_t q = 0; q < nc; q++)                                         \
          {                                                                     \
            const size_t k = k0 + q;                                            \
            const T *src   = direct ? in + (ptrdiff_t)k * in_dist : g + q * n;  \
            T       *dst = scatter ? o + q * n : out + (ptrdiff_t)k * out_dist; \
            EXEC (state, src, n, dst, n);                                       \
          }                                                                     \
        if (scatter)                                                            \
          for (size_t b = 0; b < n; b++)                                        \
            {                                                                   \
              T *dst = out + (ptrdiff_t)k0 * out_dist                           \
                       + (ptrdiff_t)b * out_stride;                             \
              for (size_t q = 0; q < nc; q++)                                   \
                dst[(ptrdiff_t)q * out_dist] = o[q * n + b];                    \
            }                                                                   \
      }                                                                         \
    return count * n;                                                           \
  }

DP_FFT_MANY_DEFINE (cf32, float _Complex, dp_fft_execute_cf32, lanes_cf32,
                    many_lanes_cf32)
DP_FFT_MANY_DEFINE (cf64, double _Complex, dp_fft_execute_cf64, lanes_none,
                    many_lanes_none)

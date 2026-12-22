#include "doppler/fft/fft_core.h"
#include "doppler/fft/fft_private.h"
#include "doppler/pocketfft/pocketfft_private.h"
#include "fft_wgather.h"
#include <stdint.h>
#include <string.h>

/* One at a time must stop below a full group of lanes: a group of four
   runs in lanes and gives other last bits than each sequence alone
   (many_alone forced to 8, CF32 n = 90 changed bytes at counts 4 to 8). */
_Static_assert (DP_FFT_MANY_ALONE < DP_FFT_MANY_LANES,
                "one at a time stops below a full group of lanes");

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

/* One engine: the two plans and empty scratch, no workers. */
static dp_fft_state_t *
engine_create (size_t n, int sign)
{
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
  state->many_alone  = DP_FFT_MANY_ALONE;
  state->last_alone  = 0;
  state->threads     = 1;
  state->pool        = NULL;
  state->sub         = NULL;
  state->last_shares = 0;
  return state;
}

/* The workers: nthreads resolved by dp_threads_resolve() (<= 0 is every
 * usable processor), one engine per helper, then a pool of the
 * helpers that were built.  A helper whose engine cannot be built is
 * dropped and the ones after it are not tried, so a degraded instance is
 * a smaller pool, never a failed create (dp_parallel.h's rule); threads
 * says what was granted. */
dp_fft_state_t *
dp_fft_create (size_t n, int sign, int nthreads)
{
  dp_fft_state_t *state = engine_create (n, sign);
  if (!state)
    return NULL;
  const int nt = dp_threads_resolve (nthreads, SIZE_MAX);
  if (nt <= 1)
    return state;
  state->sub = (dp_fft_state_t **)dp_callocn (1, (size_t)(nt - 1),
                                              sizeof *state->sub);
  if (!state->sub)
    return state;
  /* A worker's engine must run the caller's paths: a plan whose pffft or
     lane setup was refused takes a slower path with other last bits, and
     its share would not be the bytes one worker gives. */
  int built = 0;
  for (; built < nt - 1; built++)
    {
      dp_fft_state_t *e = engine_create (n, sign);
      if (e
          && !(dp_pocketfft_same_paths (e->plan_f32, state->plan_f32)
               && dp_pocketfft_same_paths (e->plan_f64, state->plan_f64)))
        {
          dp_fft_destroy (e);
          e = NULL;
        }
      if (!e)
        break;
      state->sub[built] = e;
    }
  if (built == 0)
    {
      free (state->sub);
      state->sub = NULL;
      return state;
    }
  state->pool = dp_pool_create (built + 1);
  /* A helper thread that failed to start leaves a smaller pool; the
     engines past it would never be handed a share. */
  state->threads = dp_pool_threads (state->pool);
  for (int t = state->threads - 1; t < built; t++)
    {
      dp_fft_destroy (state->sub[t]);
      state->sub[t] = NULL;
    }
  if (state->threads == 1)
    {
      dp_pool_destroy (state->pool);
      state->pool = NULL;
      free (state->sub);
      state->sub = NULL;
    }
  return state;
}

void
dp_fft_destroy (dp_fft_state_t *state)
{
  if (!state)
    return;
  dp_pool_destroy (state->pool);
  if (state->sub)
    for (int t = 0; t < state->threads - 1; t++)
      dp_fft_destroy (state->sub[t]);
  free (state->sub);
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

/* The narrowest gather: one sequence, or the pair the CF64 lanes read. */
static size_t
gather_least (const dp_fft_state_t *s, size_t es)
{
  return es == sizeof (double _Complex)
                 && dp_pocketfft_has_lanes_cf64 (s->plan_f64)
             ? 2
             : 1;
}

/* The gather (and, when @p scatter, the scatter) buffer for up to @p width
 * sequences of @p es-byte elements, with every element at or past @p len
 * of each column zero; returns the sequences the buffer actually holds.
 *
 * A gather is 16 * n elements, which at a large n is a large allocation
 * made by an ordinary call, so it is asked for with the non-aborting
 * allocator and halved on refusal: the error bound holds at any width, so
 * a narrower one costs only speed (the "degrade, never fail" rule
 * dp_parallel.h states).  gather_least() is the floor, O(n) like
 * work_trunc, and is allocated the way every grow-on-demand buffer here
 * is; the CF64 lanes never reach it, since they exist only with their
 * pair.  The zeros are kept rather than rewritten: a column is only ever
 * written below the len of the call writing it, so many_hi bounds what a
 * later, shorter call has to clear. */
static __attribute__ ((noinline)) size_t
gather_make (dp_fft_state_t *s, size_t width, size_t es, size_t len,
             int scatter)
{
  const size_t n = s->n, row = n * es, least = gather_least (s, es);
  if (width < least)
    width = least;
  if (s->many_bytes / row < width || (scatter && !s->many_out))
    {
      /* What is there is let go only once something wider replaces it, so a
         refusal never leaves less than there was: the CF64 lanes count on
         the pair lanes_ready_cf64() gave them. */
      const size_t had  = s->many_bytes / row;
      const int    keep = had >= least;
      for (size_t t = width;; t /= 2)
        {
          if (keep && t <= had)
            {
              if (scatter && !s->many_out)
                s->many_out = dp_callocn (1, s->many_bytes, 1);
              if (scatter && !s->many_out)
                {
                  /* Refused: a scatter of the floor's size, and that much of
                     the gather used with it.  With CF64 lanes the floor is
                     their pair, whatever this call's element is. */
                  const size_t two = 2 * n * sizeof (double _Complex);
                  s->many_bytes
                      = dp_pocketfft_has_lanes_cf64 (s->plan_f64) ? two : row;
                  s->many_out = dp_xcallocn (1, s->many_bytes, 1);
                }
              break;
            }
          const int last = t <= least;
          if (last)
            t = least;
          void *in  = last ? dp_xcallocn (t, n, es) : dp_callocn (t, n, es);
          void *out = !scatter ? NULL
                      : last   ? dp_xcallocn (t, n, es)
                               : dp_callocn (t, n, es);
          if (in && (!scatter || out))
            {
              free (s->many_in);
              free (s->many_out);
              s->many_in    = in;
              s->many_out   = out;
              s->many_bytes = t * row;
              s->many_hi    = 0;
              s->many_es    = es;
              break;
            }
          free (in);
          free (out);
        }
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

/* gather_make() for a call that needs it.  Nearly every one finds the buffers
 * the last call left, and asking gather_make() that cost 5 columns of 16
 * points, 110 ns in all, 7% on x86-64. */
static JM_FORCEINLINE size_t
gather_alloc (dp_fft_state_t *s, size_t width, size_t es, size_t len,
              int scatter)
{
  if (s->many_bytes < width * s->n * es || (scatter && !s->many_out)
      || es != s->many_es || len < s->many_hi)
    return gather_make (s, width, es, len, scatter);
  s->many_hi = len;
  return width;
}

/* gather_alloc() as a call, for columns run one at a time: inline there, two
 * of 16 points took 1.09 to 1.18 times as long on x86-64. */
static __attribute__ ((noinline)) size_t
gather_call (dp_fft_state_t *s, size_t width, size_t es, size_t len,
             int scatter)
{
  return gather_alloc (s, width, es, len, scatter);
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
 * many_in holds less than one group, and the caller runs the rest one
 * at a time.  The lanes write
 * whole columns of many_in, so many_hi is raised to n and the next
 * gather_alloc() restores the zero tail the one-at-a-time path keeps. */
static size_t
many_lanes_cf32 (dp_fft_state_t *s, const float _Complex *in, size_t len,
                 size_t nl, ptrdiff_t is, ptrdiff_t id,
                 const float _Complex *w, float _Complex *out, ptrdiff_t os,
                 ptrdiff_t od)
{
  const size_t n = s->n;
  size_t       k = 0;
  gather_alloc (s, gather_width (s, sizeof *in), sizeof *in, len, os != 1);
  float *L = (float *)s->many_in;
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

/* An engine's lanes: their scratch and the pair of sequences they run in,
 * 32 bytes a point each.  0 when either is refused. */
static int
lanes_make_cf64 (dp_fft_state_t *e)
{
  const size_t pair = 2 * e->n * sizeof (double _Complex);
  if (!dp_pocketfft_add_lanes_cf64 (e->plan_f64))
    return 0;
  if (e->many_bytes >= pair)
    return 1;
  void *in = dp_callocn (1, pair, 1);
  if (!in)
    return 0;
  free (e->many_in);
  free (e->many_out);
  e->many_in    = in;
  e->many_out   = NULL;
  e->many_bytes = pair;
  e->many_hi    = 0;
  e->many_es    = sizeof (double _Complex);
  return 1;
}

/* The CF64 lanes, 64 bytes a point an engine, are made by the first
 * CF64 batch: an instance that never runs one does not carry them.  A refusal
 * is not an abort: the instance then runs CF64 one sequence at a time, as
 * dp_fft_execute_cf64() does, which for contiguous sequences needs no
 * memory at all.  All of the instance's engines have the lanes or none does,
 * decided once, here on the caller before any worker runs: the lanes and the
 * scalar passes round differently, so a refused allocation may cost speed but
 * not make a bin depend on the worker, or on the call, that computed it. */
static void
lanes_ready_cf64 (dp_fft_state_t *s)
{
  if (dp_pocketfft_asked_lanes_cf64 (s->plan_f64))
    return;
  int all = lanes_make_cf64 (s);
  for (int t = 1; t < s->threads; t++)
    all = all && lanes_make_cf64 (s->sub[t - 1]);
  if (all)
    return;
  dp_pocketfft_drop_lanes_cf64 (s->plan_f64);
  for (int t = 1; t < s->threads; t++)
    dp_pocketfft_drop_lanes_cf64 (s->sub[t - 1]->plan_f64);
}

/* CF64 runs two at a time (#3768), every sequence of the batch: an odd last
 * one fills both lanes.  A pair costs about what one sequence alone does, so
 * that is close to free, and it leaves no sequence on a path that rounds
 * differently. */
static size_t
lanes_cf64 (const dp_fft_state_t *s, size_t count)
{
  return dp_pocketfft_has_lanes_cf64 (s->plan_f64) ? count : 0;
}

/* Read np pairs of sequences side by side: sample j of pair p is 4 doubles at
 * L + 4 * (p * n + j), real parts then imaginary parts.  id is the distance
 * between the sequences, 0 to read one into both lanes. */
static JM_FORCEINLINE void
lanes_gather_cf64 (const double _Complex *in, size_t len, size_t np, size_t n,
                   ptrdiff_t is, ptrdiff_t id, double *L)
{
  for (size_t j = 0; j < len; j++, in += is)
    {
      const double _Complex *src = in;
      for (size_t p = 0; p < np; p++, src += 2 * id)
        {
          double *l = L + 4 * (p * n + j);
          l[0]      = creal (src[0]);
          l[1]      = creal (src[id]);
          l[2]      = cimag (src[0]);
          l[3]      = cimag (src[id]);
        }
    }
}

/* The bins of np pairs, written out as lanes_gather_cf64() reads them in. */
static JM_FORCEINLINE void
lanes_scatter_cf64 (const double *L, size_t np, size_t n, ptrdiff_t os,
                    ptrdiff_t od, double _Complex *out)
{
  for (size_t b = 0; b < n; b++, out += os)
    {
      double _Complex *dst = out;
      for (size_t p = 0; p < np; p++, dst += 2 * od)
        {
          const double *l  = L + 4 * (p * n + b);
          double       *d0 = (double *)dst, *d1 = (double *)(dst + od);
          d0[0] = l[0];
          d0[1] = l[2];
          d1[0] = l[1];
          d1[1] = l[3];
        }
    }
}

/* many_lanes_cf32()'s CF64 form.  Strided sequences are gathered
 * dp__fft_many_pairs_cf64() pairs side by side, so a cache line is read once
 * for all the sequences it holds: a pair at a time, 1024 columns of 1024
 * points ran 10% slower than one sequence at a time did on aarch64.  How many
 * it is changes no byte.  The gather is sized to them, and there is no scatter
 * buffer: the bins are written out from where the lanes left them.  The loops
 * are compiled for 4, 2 and 1 pairs: with a variable count, 16 x 16 gave back
 * half its gain on x86-64. */
static size_t
many_lanes_cf64 (dp_fft_state_t *s, const double _Complex *in, size_t len,
                 size_t nl, ptrdiff_t is, ptrdiff_t id,
                 const double _Complex *w, double _Complex *out, ptrdiff_t os,
                 ptrdiff_t od)
{
  const size_t n    = s->n;
  const size_t want = dp__fft_many_pairs_cf64 (n, is, os, s->many_gather,
                                               DP_FFT_MANY_GATHER64_BYTES);
  const size_t most = gather_alloc (s, 2 * want, sizeof *in, len, 0) / 2;
  double      *L    = (double *)s->many_in;
  for (size_t k = 0; k < nl;)
    {
      /* The odd one runs last and alone: both lanes read it, and both write
         its bins. */
      const size_t           left = (nl - k) / 2;
      const ptrdiff_t        i1 = left ? id : 0, o1 = left ? od : 0;
      const size_t           np  = most >= 4 && left >= 4   ? 4
                                   : most >= 2 && left >= 2 ? 2
                                                            : 1;
      const double _Complex *src = in + (ptrdiff_t)k * id;
      if (w)
        dp__fft_gather_w_pair_cf64 (src, len, np, n, is, i1, w, L);
      else if (np == 1)
        lanes_gather_cf64 (src, len, 1, n, is, i1, L);
      else if (np == 2)
        lanes_gather_cf64 (src, len, 2, n, is, i1, L);
      else
        lanes_gather_cf64 (src, len, 4, n, is, i1, L);
      for (size_t p = 0; p < np; p++)
        {
          double *l = L + 4 * p * n;
          memset (l + 4 * len, 0, 4 * (n - len) * sizeof *l);
          (void)dp_pocketfft_execute_1d_lanes_cf64 (s->plan_f64, l);
        }
      if (np == 1)
        lanes_scatter_cf64 (L, 1, n, os, o1, out + (ptrdiff_t)k * od);
      else if (np == 2)
        lanes_scatter_cf64 (L, 2, n, os, o1, out + (ptrdiff_t)k * od);
      else
        lanes_scatter_cf64 (L, 4, n, os, o1, out + (ptrdiff_t)k * od);
      k += 2 * np;
    }
  s->many_hi = n;
  return nl;
}

/* ── the gather when neighbouring sequences are adjacent ───────────────── */

/* Columns of a row-major grid: element q of sample j's row is sequence q.
 * At 16 to 64 points the copies are a third of a column, and one sample at
 * a time they lost to a loop that copies a single column in and back
 * (#3788).  Two rows at a time, samples j and j + 1 of a sequence are
 * written by one 16-byte store, the width the transform reads them back
 * at.
 *
 * A pair is two CF32 samples, one vector of two doubles that is only ever
 * moved, never computed with: the bytes written are the bytes read.
 * aligned (4) because that is all a caller's float _Complex promises. */
typedef double cf32_pair
    __attribute__ ((vector_size (16), aligned (4), may_alias));
typedef double cf32_bits __attribute__ ((aligned (4), may_alias));

/* Where two rows at a time was never slower than one: from 8 sequences up,
 * or up to 256 samples.  A few long sequences, 2 to 5 of 1024 or more, were
 * up to 10% slower on x86-64 (docs/design/fft-many.md). */
static int
gather_by_pairs (size_t nc, size_t len)
{
  return nc >= 8 || len <= 256;
}

/* g[q * n + j] = in[j * is + q]. */
static void
gather_adjacent_cf32 (const float _Complex *in, size_t len, size_t nc,
                      size_t n, ptrdiff_t is, float _Complex *g)
{
  size_t j = 0;
  for (; j + 2 <= len; j += 2)
    {
      const float _Complex *a = in + (ptrdiff_t)j * is, *b = a + is;
      size_t                q = 0;
      for (; q + 2 <= nc; q += 2)
        {
          const cf32_pair x                   = *(const cf32_pair *)(a + q);
          const cf32_pair y                   = *(const cf32_pair *)(b + q);
          *(cf32_pair *)(g + q * n + j)       = (cf32_pair){ x[0], y[0] };
          *(cf32_pair *)(g + (q + 1) * n + j) = (cf32_pair){ x[1], y[1] };
        }
      if (q < nc)
        *(cf32_pair *)(g + q * n + j)
            = (cf32_pair){ *(const cf32_bits *)(a + q),
                           *(const cf32_bits *)(b + q) };
    }
  if (j < len)
    for (size_t q = 0; q < nc; q++)
      g[q * n + j] = in[(ptrdiff_t)j * is + (ptrdiff_t)q];
}

/* CF64: a sample is 16 bytes already; what is left to gain is the order. */
static void
gather_adjacent_cf64 (const double _Complex *in, size_t len, size_t nc,
                      size_t n, ptrdiff_t is, double _Complex *g)
{
  size_t j = 0;
  for (; j + 2 <= len; j += 2)
    {
      const double _Complex *a = in + (ptrdiff_t)j * is, *b = a + is;
      for (size_t q = 0; q < nc; q++)
        {
          g[q * n + j]     = a[q];
          g[q * n + j + 1] = b[q];
        }
    }
  if (j < len)
    for (size_t q = 0; q < nc; q++)
      g[q * n + j] = in[(ptrdiff_t)j * is + (ptrdiff_t)q];
}

/* ── a few packed columns ─────────────────────────────────────────────── */

/* Does this batch run one sequence at a time?  CF32 only, the packed
   columns of a grid (a row holds exactly these sequences), and no more
   than the plan's many_alone of them; fft_private.h states the criterion
   and what prints it.  Rows any further apart gather faster: 8 elements
   apart already lost at 1024 points.  CF64 always gathers: one at a time
   gained it under 10%, and not at every length. */
static int
many_alone (const dp_fft_state_t *s, size_t es, size_t count,
            ptrdiff_t in_stride, ptrdiff_t in_dist)
{
  return es == sizeof (float _Complex) && in_dist == 1
         && in_stride == (ptrdiff_t)count && count <= s->many_alone;
}

/* ── the split across an instance's workers ───────────────────────────── */

/* A batch is split by whole sequences, in groups of four: lanes_cf32()
 * sends sequences [0, count / 4 * 4) through the float lanes and the rest
 * one at a time, and the two paths may round differently, so every
 * boundary is a multiple of four and the tail stays with the last share.
 * Each sequence then takes the path it takes with one worker, which is
 * what makes the output byte-identical for every thread count. */

/* Shares a call is split into: one a worker, but no more than the batch has
 * groups of four.  The caller asked for the workers, so how much work a
 * share holds decides nothing.  Fewer than two runs the call on the
 * caller. */
static size_t
many_chunks (const dp_fft_state_t *s, size_t count)
{
  if (s->threads < 2)
    return 1;
  const size_t groups = count / 4;
  return groups < (size_t)s->threads ? groups : (size_t)s->threads;
}

/* Share t of @p chunks: groups split evenly, the tail to the last. */
static void
many_share (size_t count, size_t chunks, size_t t, size_t *k0, size_t *k1)
{
  const size_t groups = count / 4;
  *k0                 = 4 * (t * groups / chunks);
  *k1 = t + 1 == chunks ? count : 4 * ((t + 1) * groups / chunks);
}

/* One body, two element types.  T is the element, EXEC the single
 * transform each sequence runs through, LANES how many sequences go four
 * at a time through LANES_RUN first. */
#define DP_FFT_MANY_DEFINE(SUFFIX, T, EXEC, LANES, LANES_RUN)                   \
  /* A function of its own so that many_one keeps its registers: inlined,       \
     two CF32 columns of 16 points ran up to 9% slower than before the          \
     pairs on aarch64. */                                                       \
  static __attribute__ ((noinline)) void gather_pairs_##SUFFIX (                \
      const T *in, size_t len, size_t nc, size_t n, ptrdiff_t is, T *g)         \
  {                                                                             \
    gather_adjacent_##SUFFIX (in, len, nc, n, is, g);                           \
  }                                                                             \
                                                                                \
  static JM_FORCEINLINE void many_run_##SUFFIX (                                \
      dp_fft_state_t *state, const T *in, size_t len, size_t count,             \
      ptrdiff_t in_stride, ptrdiff_t in_dist, const T *w, T *out,               \
      ptrdiff_t out_stride, ptrdiff_t out_dist, int alone)                      \
  {                                                                             \
    const size_t n = state->n;                                                  \
    /* A whole contiguous sequence needs no gather: transform it where it       \
       lies.  Bins are those of the same samples either way. */                 \
    const int    direct  = in_stride == 1 && len == n && !w;                    \
    const int    scatter = out_stride != 1;                                     \
    size_t       width   = gather_width (state, sizeof (T));                    \
    size_t       k_first = 0;                                                   \
    const size_t nl      = LANES (state, count);                                \
    if (nl)                                                                     \
      k_first = LANES_RUN (state, in, len, nl, in_stride, in_dist, w, out,      \
                           out_stride, out_dist);                               \
    if (direct && !scatter)                                                     \
      {                                                                         \
        /* A loop of its own: sharing the one below, with its copies, cost      \
           one 16-point sequence 8% on aarch64. */                              \
        for (size_t k = k_first; k < count; k++)                                \
          EXEC (state, in + (ptrdiff_t)k * in_dist, n,                          \
                out + (ptrdiff_t)k * out_dist, n);                              \
        return;                                                                 \
      }                                                                         \
    if (k_first < count)                                                        \
      width = alone ? gather_call (state, width, sizeof (T), len, scatter)      \
                    : gather_alloc (state, width, sizeof (T), len, scatter);    \
    T *g = (T *)state->many_in, *o = (T *)state->many_out;                      \
    for (size_t k0 = k_first; k0 < count; k0 += width)                          \
      {                                                                         \
        const size_t nc = count - k0 < width ? count - k0 : width;              \
        if (!direct && w)                                                       \
          /* Weighted: the same gather, each sample multiplied as it is         \
             read by the product whose bits do not depend on position           \
             (fft_wgather.c, #3806). */                                         \
          dp__fft_gather_w_##SUFFIX (in + (ptrdiff_t)k0 * in_dist, len, nc,     \
                                     n, in_stride, in_dist, w, g);              \
        else if (!direct && in_dist == 1 && gather_by_pairs (nc, len))          \
          {                                                                     \
            /* One sequence wide: copied as a caller's loop copies it.  The     \
               pairs are built for several, and at one they cost a 2-column     \
               call of 16 points twice that loop's time.  Only here: the        \
               same loop in place of the row loop below cost 512 columns of     \
               16384 points 1.7x on aarch64. */                                 \
            if (nc == 1)                                                        \
              for (size_t j = 0; j < len; j++)                                  \
                g[j] = in[(ptrdiff_t)k0 + (ptrdiff_t)j * in_stride];            \
            else                                                                \
              gather_pairs_##SUFFIX (in + (ptrdiff_t)k0, len, nc, n,            \
                                     in_stride, g);                             \
          }                                                                     \
        else if (!direct)                                                       \
          {                                                                     \
            /* Row-major over the gather: for a column access each j reads      \
               nc neighbours in one run (#2666).  It stays inline: called,      \
               1 to 4 CF32 columns of 4096 points ran 3 to 6% slower on         \
               aarch64. */                                                      \
            for (size_t j = 0; j < len; j++)                                    \
              {                                                                 \
                const T *src = in + (ptrdiff_t)k0 * in_dist                     \
                               + (ptrdiff_t)j * in_stride;                      \
                for (size_t q = 0; q < nc; q++)                                 \
                  g[q * n + j] = src[(ptrdiff_t)q * in_dist];                   \
              }                                                                 \
          }                                                                     \
        for (size_t q = 0; q < nc; q++)                                         \
          {                                                                     \
            const size_t k = k0 + q;                                            \
            const T *src   = direct ? in + (ptrdiff_t)k * in_dist : g + q * n;  \
            T       *dst = scatter ? o + q * n : out + (ptrdiff_t)k * out_dist; \
            EXEC (state, src, n, dst, n);                                       \
          }                                                                     \
        if (scatter && nc == 1)                                                 \
          {                                                                     \
            T *dst = out + (ptrdiff_t)k0 * out_dist;                            \
            for (size_t b = 0; b < n; b++)                                      \
              dst[(ptrdiff_t)b * out_stride] = o[b];                            \
          }                                                                     \
        else if (scatter)                                                       \
          for (size_t b = 0; b < n; b++)                                        \
            {                                                                   \
              T *dst = out + (ptrdiff_t)k0 * out_dist                           \
                       + (ptrdiff_t)b * out_stride;                             \
              for (size_t q = 0; q < nc; q++)                                   \
                dst[(ptrdiff_t)q * out_dist] = o[q * n + b];                    \
            }                                                                   \
      }                                                                         \
  }                                                                             \
                                                                                \
  static __attribute__ ((noinline)) void many_one_##SUFFIX (                    \
      dp_fft_state_t *state, const T *in, size_t len, size_t count,             \
      ptrdiff_t in_stride, ptrdiff_t in_dist, const T *w, T *out,               \
      ptrdiff_t out_stride, ptrdiff_t out_dist)                                 \
  {                                                                             \
    many_run_##SUFFIX (state, in, len, count, in_stride, in_dist, w, out,       \
                       out_stride, out_dist, 0);                                \
  }                                                                             \
                                                                                \
  typedef struct                                                                \
  {                                                                             \
    dp_fft_state_t *s;                                                          \
    const T        *in;                                                         \
    const T        *w;                                                          \
    T              *out;                                                        \
    size_t          len, count, chunks;                                         \
    ptrdiff_t       is, id, os, od;                                             \
  } many_job_##SUFFIX;                                                          \
                                                                                \
  /* Worker t's share: its sequences [k0, k1) on its own engine. */             \
  static void many_body_##SUFFIX (size_t t, void *ctx)                          \
  {                                                                             \
    const many_job_##SUFFIX *j = (const many_job_##SUFFIX *)ctx;                \
    size_t                   k0, k1;                                            \
    many_share (j->count, j->chunks, t, &k0, &k1);                              \
    dp_fft_state_t *e = t == 0 ? j->s : j->s->sub[t - 1];                       \
    many_one_##SUFFIX (e, j->in + (ptrdiff_t)k0 * j->id, j->len, k1 - k0,       \
                       j->is, j->id, j->w, j->out + (ptrdiff_t)k0 * j->od,      \
                       j->os, j->od);                                           \
  }                                                                             \
                                                                                \
  size_t dp_fft_execute_many_##SUFFIX (                                         \
      dp_fft_state_t *state, const T *in, size_t len, size_t count,             \
      ptrdiff_t in_stride, ptrdiff_t in_dist, const T *w, T *out,               \
      ptrdiff_t out_stride, ptrdiff_t out_dist, size_t max_out)                 \
  {                                                                             \
    if (many_refused (state, len, count, out_stride, max_out))                  \
      return SIZE_MAX;                                                          \
    if (count == 0)                                                             \
      {                                                                         \
        state->last_shares = 1;                                                 \
        state->last_alone  = 0;                                                 \
        return 0;                                                               \
      }                                                                         \
    if (sizeof (T) == sizeof (double _Complex))                                 \
      lanes_ready_cf64 (state);                                                 \
    /* A few packed columns: each a batch of one, on the caller, the path       \
       a single sequence takes.  many_one is not given a flag for it: that      \
       cost a 256 x 4096 column call 9 to 11% on aarch64, where it never        \
       runs. */                                                                 \
    state->last_alone                                                           \
        = many_alone (state, sizeof (T), count, in_stride, in_dist);            \
    if (state->last_alone)                                                      \
      {                                                                         \
        for (size_t k = 0; k < count; k++)                                      \
          /* Compiled here for a count of 1: called instead, three              \
             columns of 4096 points took 1.27 times as long on                  \
             x86-64. */                                                         \
          many_run_##SUFFIX (state, in + (ptrdiff_t)k, len, 1, in_stride, 1,    \
                             w, out + (ptrdiff_t)k * out_dist, out_stride,      \
                             out_dist, 1);                                      \
        state->last_shares = 1;                                                 \
        return count * state->n;                                                \
      }                                                                         \
    const size_t chunks = many_chunks (state, count);                           \
    state->last_shares  = chunks < 2 ? 1 : chunks;                              \
    if (chunks < 2)                                                             \
      many_one_##SUFFIX (state, in, len, count, in_stride, in_dist, w, out,     \
                         out_stride, out_dist);                                 \
    else                                                                        \
      {                                                                         \
        many_job_##SUFFIX j                                                     \
            = { state,  in,        w,       out,        len,     count,         \
                chunks, in_stride, in_dist, out_stride, out_dist };             \
        /* Before the run: every share reads the caller's, so no                \
           worker may write one. */                                             \
        for (size_t t = 1; t < chunks; t++)                                     \
          state->sub[t - 1]->many_gather = state->many_gather;                  \
        dp_pool_run (state->pool, chunks, many_body_##SUFFIX, &j);              \
      }                                                                         \
    return count * state->n;                                                    \
  }

DP_FFT_MANY_DEFINE (cf32, float _Complex, dp_fft_execute_cf32, lanes_cf32,
                    many_lanes_cf32)
DP_FFT_MANY_DEFINE (cf64, double _Complex, dp_fft_execute_cf64, lanes_cf64,
                    many_lanes_cf64)

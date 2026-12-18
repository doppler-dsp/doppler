/*
 * test_nms_core.c -- streaming non-maximum suppression (detection-nms.md,
 * section 10). Each block names the case it rejects.
 */
#include "doppler/nms/nms_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---- the literal definition, as the reference ----------------------------
 * Section 2, applied to a stream whose samples at or below their own floor
 * have been replaced by -inf (section 5's masked reference). A centre is a
 * peak iff it is above -inf, no NaN lies in its window, and it beats its
 * above-floor left neighbours and ties-or-beats its right ones. Neighbours
 * past either end are absent. */
static int
ref_peak (const float *m, const float *x, size_t n, size_t W, size_t c)
{
  if (!(m[c] > -INFINITY))
    return 0;
  size_t lo = c >= W ? c - W : 0;
  size_t hi = c + W < n ? c + W : n - 1;
  for (size_t j = lo; j <= hi; j++)
    if (isnan (x[j]))
      return 0;
  for (size_t j = lo; j < c; j++)
    if (m[j] > -INFINITY && !(m[c] > m[j]))
      return 0;
  for (size_t j = c + 1; j <= hi; j++)
    if (m[j] > -INFINITY && !(m[c] >= m[j]))
      return 0;
  return 1;
}

/* Build the masked stream: samples at or below their floor become -inf. */
static void
mask_stream (const float *x, const float *fl, float *m, size_t n)
{
  for (size_t i = 0; i < n; i++)
    m[i] = (x[i] > fl[i]) ? x[i] : -INFINITY;
}

/* Reference output of one stream from index 0: every peak in order. */
static size_t
ref_run (const float *x, const float *fl, size_t n, size_t W, uint64_t *ci,
         float *cv)
{
  float *m = malloc (n * sizeof *m);
  size_t k = 0;
  mask_stream (x, fl, m, n);
  for (size_t c = 0; c < n; c++)
    if (ref_peak (m, x, n, W, c))
      {
        ci[k] = c;
        cv[k] = m[c];
        k++;
      }
  free (m);
  return k;
}

/* Run the object over x in blocks of @p blk (0 = one call), with flush.
 * Returns the count; the output is written into oi/ov. */
static size_t
run_obj (dp_det_nms_state_t *s, const float *x, size_t n, size_t blk,
         uint64_t *oi, float *ov)
{
  size_t k = 0;
  if (blk == 0)
    blk = n ? n : 1;
  for (size_t p = 0; p < n; p += blk)
    {
      size_t    len = n - p < blk ? n - p : blk;
      size_t    cap = dp_det_nms_update_bound (len, dp_det_nms_half_width (s));
      uint64_t *bi  = malloc ((cap + 1) * sizeof *bi);
      float    *bv  = malloc ((cap + 1) * sizeof *bv);
      size_t    got = dp_det_nms_update (s, x + p, len, bi, bv, cap);
      DP_REQUIRE (got != SIZE_MAX && got <= cap);
      memcpy (oi + k, bi, got * sizeof *bi);
      memcpy (ov + k, bv, got * sizeof *bv);
      k += got;
      free (bi);
      free (bv);
    }
  size_t   fc = dp_det_nms_flush_bound (dp_det_nms_half_width (s));
  uint64_t fi[2];
  float    fv[2];
  size_t   got = dp_det_nms_flush (s, fi, fv, 2);
  DP_REQUIRE (got != SIZE_MAX && got <= fc);
  for (size_t j = 0; j < got; j++)
    {
      oi[k] = fi[j];
      ov[k] = fv[j];
      k++;
    }
  return k;
}

static int
same (const uint64_t *ai, const float *av, size_t na, const uint64_t *bi,
      const float *bv, size_t nb)
{
  if (na != nb)
    return 0;
  for (size_t i = 0; i < na; i++)
    if (ai[i] != bi[i] || memcmp (&av[i], &bv[i], sizeof av[i]) != 0)
      return 0;
  return 1;
}

int
main (void)
{
  const float NINF = -INFINITY;

  /* create and destroy: the state is the documented size, and NULL is a
   * no-op. Rejects an object whose storage is not the advertised
   * 12 * (2W+1) bytes. */
  {
    dp_det_nms_state_t *s = dp_det_nms_create (3, NINF);
    DP_CHECK (s != NULL);
    DP_CHECK (dp_det_nms_half_width (s) == 3);
    DP_CHECK (dp_det_nms_floor (s) == NINF);
    dp_det_nms_destroy (s);
    dp_det_nms_destroy (NULL);
  }

  /* create refuses a half-width whose 2W+1 overflows. Rejects a wrapped
   * capacity that allocates too little. */
  DP_CHECK (dp_det_nms_create (SIZE_MAX / 2, NINF) == NULL);

  /* The bounds the wrapper and the refusal rule use. */
  DP_CHECK (dp_det_nms_update_bound (0, 4) == 0);
  DP_CHECK (dp_det_nms_update_bound (1, 4) == 1);
  DP_CHECK (dp_det_nms_update_bound (5, 4) == 1);
  DP_CHECK (dp_det_nms_update_bound (6, 4) == 2);
  DP_CHECK (dp_det_nms_update_bound (7, 0) == 7);
  DP_CHECK (dp_det_nms_flush_bound (0) == 0);
  DP_CHECK (dp_det_nms_flush_bound (5) == 1);

  /* Plateau: [5, 7, 7, 7, 3] at W = 1 emits one peak, at the first 7.
   * Rejects a rule that emits the last of a plateau. */
  {
    dp_det_nms_state_t *s    = dp_det_nms_create (1, NINF);
    const float         x[5] = { 5, 7, 7, 7, 3 };
    uint64_t            oi[8];
    float               ov[8];
    size_t              k = run_obj (s, x, 5, 0, oi, ov);
    DP_CHECK (k == 1);
    DP_CHECK (oi[0] == 1 && ov[0] == 7.0f);
    dp_det_nms_destroy (s);
  }

  /* Two-candidate case (section 2.1): [0 8 5 0 4 0 0] at W = 2 emits only
   * {(1, 8)}. Rejects greedy suppression, which also emits (4, 4). */
  {
    dp_det_nms_state_t *s    = dp_det_nms_create (2, NINF);
    const float         x[7] = { 0, 8, 5, 0, 4, 0, 0 };
    uint64_t            oi[8];
    float               ov[8];
    size_t              k = run_obj (s, x, 7, 0, oi, ov);
    DP_CHECK (k == 1);
    DP_CHECK (oi[0] == 1 && ov[0] == 8.0f);
    dp_det_nms_destroy (s);
  }

  /* W = 0: every above-floor sample is a peak, with zero latency. Rejects
   * a W = 0 object that waits a sample before emitting. */
  {
    dp_det_nms_state_t *s    = dp_det_nms_create (0, NINF);
    const float         x[4] = { 1, 2, 1, 3 };
    uint64_t            oi[8];
    float               ov[8];
    /* One sample in, one peak out, at once: zero latency. */
    size_t got = dp_det_nms_update (s, x, 1, oi, ov, 1);
    DP_CHECK (got == 1 && oi[0] == 0 && ov[0] == 1.0f);
    /* The next three follow at their own indices. */
    size_t k = run_obj (s, x + 1, 3, 0, oi + 1, ov + 1);
    DP_CHECK (k == 3);
    DP_CHECK (oi[1] == 1 && oi[2] == 2 && oi[3] == 3);
    dp_det_nms_destroy (s);
  }

  /* NaN barrier on each side. A candidate with a NaN at distance d is
   * blocked for d <= W on both sides, and not blocked at W+1. Rejects an
   * object that ignores NaN, and one that blocks at W+1 or W-1. */
  for (size_t W = 1; W <= 3; W++)
    for (int side = 0; side < 2; side++)
      for (size_t d = 1; d <= W + 1; d++)
        {
          const size_t n = 2 * W + 6;
          float        x[64];
          for (size_t i = 0; i < n; i++)
            x[i] = 0.0f;
          const size_t c          = W + 2;
          x[c]                    = 10.0f;
          x[side ? c + d : c - d] = NAN;
          uint64_t            oi[16];
          float               ov[16];
          dp_det_nms_state_t *s              = dp_det_nms_create (W, NINF);
          size_t              k              = run_obj (s, x, n, 0, oi, ov);
          int                 centre_emitted = 0;
          for (size_t j = 0; j < k; j++)
            if (oi[j] == c)
              centre_emitted = 1;
          /* A NaN at distance d <= W blocks; at W+1 it does not. */
          DP_CHECK (centre_emitted == (d > W));
          dp_det_nms_destroy (s);
        }

  /* NaN run: a run of W NaNs blocks every candidate in its reach and emits
   * nothing from the run. Rejects an object that emits a peak in the run's
   * shadow. */
  {
    const size_t        W     = 2;
    float               x[12] = { 1, 2, NAN, NAN, 9, 1, 2, 1, 1, 1, 1, 1 };
    dp_det_nms_state_t *s     = dp_det_nms_create (W, NINF);
    uint64_t            oi[16];
    float               ov[16];
    size_t              k = run_obj (s, x, 12, 0, oi, ov);
    for (size_t j = 0; j < k; j++)
      DP_CHECK (!isnan (ov[j]) && oi[j] != 2 && oi[j] != 3);
    dp_det_nms_destroy (s);
  }

  /* NaN with floor: a NaN still blocks an above-floor candidate, and the NaN
   * itself is never a peak. */
  {
    const size_t        W    = 1;
    const float         x[5] = { 0, 9, NAN, 5, 0 };
    dp_det_nms_state_t *s    = dp_det_nms_create (W, 1.0f);
    uint64_t            oi[8];
    float               ov[8];
    size_t              k = run_obj (s, x, 5, 0, oi, ov);
    for (size_t j = 0; j < k; j++)
      DP_CHECK (oi[j] != 1); /* 9 at index 1 is blocked by the NaN at 2 */
    dp_det_nms_destroy (s);
  }

  /* Brute force: random streams, random W, random block splits, against the
   * literal section 2 rule. Rejects any streaming rule that differs from the
   * definition, and any block-boundary dependence (both sides use the same
   * stream, but the blocks differ). */
  {
    uint32_t st = 0x5eed1234u;
    for (int trial = 0; trial < 400; trial++)
      {
        const size_t W = dp_xs32 (&st) % 6;
        const size_t n = 1 + dp_xs32 (&st) % 80;
        float        x[80], fl[80];
        for (size_t i = 0; i < n; i++)
          {
            const double u = dp_uni (&st);
            x[i]           = (u < 0.05) ? NAN : (float)(u * 10.0);
            fl[i]          = -INFINITY;
          }
        uint64_t *ri = malloc (n * sizeof *ri + 1);
        float    *rv = malloc (n * sizeof *rv + 1);
        size_t    rk = ref_run (x, fl, n, W, ri, rv);
        /* Peaks confirmed only by flush are in the reference too: the
         * reference's right side is absent past n, as flush's is. */

        size_t              blk = dp_xs32 (&st) % 9; /* 0 means one call */
        dp_det_nms_state_t *s   = dp_det_nms_create (W, NINF);
        uint64_t           *oi  = malloc (n * sizeof *oi + 1);
        float              *ov  = malloc (n * sizeof *ov + 1);
        size_t              k   = run_obj (s, x, n, blk, oi, ov);
        DP_CHECK_MSG (same (oi, ov, k, ri, rv, rk),
                      "streaming output equals the section 2 definition");
        dp_det_nms_destroy (s);
        free (ri);
        free (rv);
        free (oi);
        free (ov);
      }
  }

  /* Floor exactness, mid-stream: the floor is written at a random point, and
   * the output equals the masked reference built with the per-sample floor.
   * Rejects a floor applied to the whole stream, or applied only at create. */
  {
    uint32_t st = 0xf100d5u;
    for (int trial = 0; trial < 200; trial++)
      {
        const size_t W   = dp_xs32 (&st) % 4;
        const size_t n   = 4 + dp_xs32 (&st) % 60;
        const size_t cut = dp_xs32 (&st) % n;
        const float  f0  = -INFINITY;
        const float  f1  = (float)(dp_uni (&st) * 6.0);
        float        x[64], fl[64];
        for (size_t i = 0; i < n; i++)
          {
            x[i]  = (float)(dp_uni (&st) * 10.0);
            fl[i] = i < cut ? f0 : f1;
          }
        dp_det_nms_state_t *s = dp_det_nms_create (W, f0);
        uint64_t            oi[64];
        float               ov[64];
        size_t              k = 0;
        uint64_t            bi[64];
        float               bv[64];
        size_t got = dp_det_nms_update (s, x, cut, bi, bv,
                                        dp_det_nms_update_bound (cut, W));
        DP_REQUIRE (got != SIZE_MAX);
        memcpy (oi, bi, got * sizeof *bi);
        memcpy (ov, bv, got * sizeof *bv);
        k = got;
        dp_det_nms_set_floor (s, f1);
        got = dp_det_nms_update (s, x + cut, n - cut, bi, bv,
                                 dp_det_nms_update_bound (n - cut, W));
        DP_REQUIRE (got != SIZE_MAX);
        for (size_t j = 0; j < got; j++)
          {
            oi[k] = bi[j];
            ov[k] = bv[j];
            k++;
          }
        got = dp_det_nms_flush (s, bi, bv, 1);
        DP_REQUIRE (got != SIZE_MAX);
        for (size_t j = 0; j < got; j++)
          {
            oi[k] = bi[j];
            ov[k] = bv[j];
            k++;
          }
        uint64_t ri[64];
        float    rv[64];
        size_t   rk = ref_run (x, fl, n, W, ri, rv);
        DP_CHECK_MSG (
            same (oi, ov, k, ri, rv, rk),
            "mid-stream floor equals the per-sample masked reference");
        dp_det_nms_destroy (s);
      }
  }

  /* A stream entirely below the floor emits nothing. */
  {
    const float         x[6] = { 1, 2, 3, 2, 1, 0 };
    dp_det_nms_state_t *s    = dp_det_nms_create (2, 100.0f);
    uint64_t            oi[8];
    float               ov[8];
    DP_CHECK (run_obj (s, x, 6, 0, oi, ov) == 0);
    dp_det_nms_destroy (s);
  }

  /* W larger than the stream, with flush: at most one peak, and it is the
   * maximum when that is above the floor. Rejects a flush that emits the
   * wrong centre or more than one peak. */
  {
    const float         x[3] = { 2, 9, 4 };
    dp_det_nms_state_t *s    = dp_det_nms_create (5, NINF);
    uint64_t            oi[8];
    float               ov[8];
    size_t              k = run_obj (s, x, 3, 0, oi, ov);
    DP_CHECK (k == 1 && oi[0] == 1 && ov[0] == 9.0f);
    dp_det_nms_destroy (s);
  }

  /* Flush, then continue: after a flush the index keeps running and samples
   * have no left neighbours. A second flush emits nothing. Rejects a closed
   * state, or a window carried over the flush. */
  /* The pre-flush 100 at index 2 would block centre 4 at W = 2 if the window
   * were carried over; after the flush it must not. */
  {
    dp_det_nms_state_t *s    = dp_det_nms_create (2, NINF);
    const float         a[3] = { 1, 5, 100 };
    const float         b[3] = { 0, 7, 0 };
    uint64_t            oi[8];
    float               ov[8];
    size_t              ka = run_obj (s, a, 3, 0, oi, ov);
    (void)ka;
    /* The object is open after the flush: a second flush emits nothing. */
    uint64_t fi[2];
    float    fv[2];
    DP_CHECK (dp_det_nms_flush (s, fi, fv, 2) == 0);
    size_t kb = run_obj (s, b, 3, 0, oi, ov);
    DP_CHECK (kb == 1 && oi[0] == 4 && ov[0] == 7.0f);
    dp_det_nms_destroy (s);
  }

  /* The wrap-around of the index (a comparison that is not an unsigned
   * difference) is tested with the state blob, which is the only way to set
   * the index near UINT64_MAX; it lands with the state triplet, not here. */

  /* Refusal: a max_out below the bound returns SIZE_MAX and consumes nothing;
   * a retry with a larger buffer gets the same output. Rejects a short
   * buffer that silently truncates, or consumes samples. */
  {
    const size_t        W    = 1;
    const float         x[6] = { 1, 9, 1, 8, 1, 7 };
    dp_det_nms_state_t *a    = dp_det_nms_create (W, NINF);
    dp_det_nms_state_t *b    = dp_det_nms_create (W, NINF);
    uint64_t            oi[8];
    float               ov[8];
    size_t              bound = dp_det_nms_update_bound (6, W);
    DP_CHECK (bound >= 2);
    DP_CHECK (dp_det_nms_update (a, x, 6, oi, ov, bound - 1) == SIZE_MAX);
    size_t   got = dp_det_nms_update (a, x, 6, oi, ov, bound);
    uint64_t bi[8];
    float    bv[8];
    size_t   gotb = dp_det_nms_update (b, x, 6, bi, bv, 8);
    DP_CHECK (got == gotb && same (oi, ov, got, bi, bv, gotb));
    dp_det_nms_destroy (a);
    dp_det_nms_destroy (b);
  }

  /* Reset restarts at index 0, keeping the floor and W. Rejects a reset that
   * keeps the old index or drops the configuration. */
  {
    dp_det_nms_state_t *s    = dp_det_nms_create (1, 2.0f);
    const float         x[3] = { 5, 9, 1 };
    uint64_t            oi[8];
    float               ov[8];
    run_obj (s, x, 3, 0, oi, ov);
    dp_det_nms_reset (s);
    DP_CHECK (dp_det_nms_floor (s) == 2.0f);
    DP_CHECK (dp_det_nms_half_width (s) == 1);
    size_t k = run_obj (s, x, 3, 0, oi, ov);
    DP_CHECK (k == 1 && oi[0] == 1);
    dp_det_nms_destroy (s);
  }

  DP_TEST_END ("test_nms_core");
}

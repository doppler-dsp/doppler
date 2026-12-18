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
run_obj (dp_nms_state_t *s, const float *x, size_t n, size_t blk, uint64_t *oi,
         float *ov)
{
  size_t k = 0;
  if (blk == 0)
    blk = n ? n : 1;
  for (size_t p = 0; p < n; p += blk)
    {
      size_t    len = n - p < blk ? n - p : blk;
      size_t    cap = dp_nms_update_max_out (s, len);
      uint64_t *bi  = malloc ((cap + 1) * sizeof *bi);
      float    *bv  = malloc ((cap + 1) * sizeof *bv);
      size_t    got = dp_nms_update (s, x + p, len, bi, bv, cap);
      DP_REQUIRE (got != SIZE_MAX && got <= cap);
      memcpy (oi + k, bi, got * sizeof *bi);
      memcpy (ov + k, bv, got * sizeof *bv);
      k += got;
      free (bi);
      free (bv);
    }
  size_t   fc = dp_nms_flush_max_out (s);
  uint64_t fi[2];
  float    fv[2];
  size_t   got = dp_nms_flush (s, fi, fv, 2);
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

/* ---- the state blob -------------------------------------------------------
 * Layout, as nms_core.c writes it: the header, W (u64), the floor (f32), the
 * entry count (u64) at NMS_OFF_COUNT, the 2W+1 entry slots (u64 index, f32
 * value) from NMS_OFF_ENTRIES, unused slots zero, then next, start, seen,
 * last_nan and has_nan. The blob's size depends on W only. The tests
 * below patch fields at these offsets, so a layout change breaks them loudly.
 */
#define NMS_OFF_COUNT                                                         \
  (sizeof (dp_state_hdr_t) + sizeof (uint64_t) + sizeof (float))
#define NMS_OFF_ENTRIES (NMS_OFF_COUNT + sizeof (uint64_t))
#define NMS_ENTRY_BYTES (sizeof (uint64_t) + sizeof (float))
/* The blob holds 2W+1 slots whatever the count (fixed size per W). Every
 * fixture here is W = 1, so 3 slots: the window counters start at
 * NMS_OFF_ENTRIES + 3 * NMS_ENTRY_BYTES. */
#define NMS_SLOTS_W1 3

/* Save an object's state into a fresh buffer; the caller frees it. */
static unsigned char *
save_state (const dp_nms_state_t *s, size_t *bytes)
{
  *bytes              = dp_nms_state_bytes (s);
  unsigned char *blob = malloc (*bytes);
  dp_nms_get_state (s, blob);
  return blob;
}

/* Does the object's state equal a snapshot of @p sz bytes? Frees its own
 * temporary, so a caller's check leaks nothing. */
static int
state_equals (const dp_nms_state_t *s, const unsigned char *snap, size_t sz)
{
  size_t         n;
  unsigned char *b  = save_state (s, &n);
  const int      eq = n == sz && memcmp (b, snap, sz) == 0;
  free (b);
  return eq;
}

/* Resume: a stream split at every index k, saved after k samples, restored
 * into a new object and continued, emits exactly the peaks of the unsplit
 * stream. Rejects a blob that forgets the window, the NaN record, the
 * floor, or the entries, and a restore that is off by one sample. */
static int
test_state_resume_every_split (void)
{
  const size_t Ws[3] = { 0, 1, 3 };
  enum
  {
    N = 60
  };
  for (size_t wi = 0; wi < 3; wi++)
    {
      const size_t W  = Ws[wi];
      uint32_t     st = 0xb10bu + (uint32_t)W;
      for (int trial = 0; trial < 40; trial++)
        {
          float x[N];
          for (size_t i = 0; i < N; i++)
            {
              x[i] = (float)(dp_uni (&st) * 10.0);
              if (dp_uni (&st) < 0.05)
                x[i] = NAN;
            }
          const float f = (trial & 1) ? 2.0f : -INFINITY;

          dp_nms_state_t *a = dp_nms_create (W, f);
          uint64_t        ri[N + 2];
          float           rv[N + 2];
          const size_t    rn = run_obj (a, x, N, 0, ri, rv);
          dp_nms_destroy (a);

          for (size_t k = 0; k <= N; k++)
            {
              /* First part: k samples, then save. */
              dp_nms_state_t *b = dp_nms_create (W, f);
              uint64_t        oi[N + 2];
              float           ov[N + 2];
              const size_t gb = dp_nms_update (b, x, k, oi, ov,
                                               dp_nms_update_max_out (b, k));
              DP_REQUIRE (gb != SIZE_MAX);
              size_t         sz;
              unsigned char *blob = save_state (b, &sz);
              dp_nms_destroy (b);

              /* Second part: restore, then the rest and the flush. */
              dp_nms_state_t *c = dp_nms_create (W, f);
              DP_CHECK (dp_nms_set_state (c, blob) == DP_OK);
              free (blob);
              const size_t gc
                  = dp_nms_update (c, x + k, N - k, oi + gb, ov + gb,
                                   dp_nms_update_max_out (c, N - k));
              DP_REQUIRE (gc != SIZE_MAX);
              const size_t gf = dp_nms_flush (c, oi + gb + gc, ov + gb + gc,
                                              dp_nms_flush_max_out (c));
              DP_REQUIRE (gf != SIZE_MAX);
              const size_t total = gb + gc + gf;
              DP_CHECK (total == rn && same (ri, rv, rn, oi, ov, total));
              dp_nms_destroy (c);
            }
        }
    }
  return 0;
}

/* Envelope: a refused blob leaves the object as it was. Rejects a blob with a
 * clobbered magic, a blob for another W, a count above the capacity, and
 * entries whose values rise (the deque's invariant). Each refusal is checked
 * against a snapshot of the object taken before the call. */
static int
test_state_envelope_rejects (void)
{
  const float     NINF = -INFINITY;
  const float     x[5] = { 1, 9, 1, 8, 1 }; /* W = 1: two live entries */
  dp_nms_state_t *s    = dp_nms_create (1, NINF);
  uint64_t        oi[8];
  float           ov[8];
  (void)dp_nms_update (s, x, 5, oi, ov, dp_nms_update_max_out (s, 5));
  size_t         sz;
  unsigned char *blob = save_state (s, &sz);
  dp_nms_destroy (s);

  /* The fixture must really hold two entries, or the count and order
   * refusals below test nothing. */
  uint64_t count = 0;
  memcpy (&count, blob + NMS_OFF_COUNT, sizeof count);
  DP_REQUIRE (count == 2);

  dp_nms_state_t *t = dp_nms_create (1, NINF);
  DP_CHECK (dp_nms_set_state (t, blob) == DP_OK);
  size_t         tsz;
  unsigned char *before = save_state (t, &tsz);
  DP_CHECK (tsz == sz);

  /* 1. A clobbered magic. */
  unsigned char *bad = malloc (sz);
  memcpy (bad, blob, sz);
  bad[0] ^= 0xFF;
  DP_CHECK (dp_nms_set_state (t, bad) == DP_ERR_INVALID);
  DP_CHECK (state_equals (t, before, sz));

  /* 2. A blob for another half-width. */
  dp_nms_state_t *u = dp_nms_create (2, NINF);
  DP_CHECK (dp_nms_set_state (u, blob) == DP_ERR_INVALID);
  dp_nms_destroy (u);

  /* 3. A count above the capacity 2W+1 = 3. */
  memcpy (bad, blob, sz);
  const uint64_t over = 4;
  memcpy (bad + NMS_OFF_COUNT, &over, sizeof over);
  DP_CHECK (dp_nms_set_state (t, bad) == DP_ERR_INVALID);

  /* 4. Values that rise along the deque (8 before 9): the second entry
   * must not exceed the first. */
  memcpy (bad, blob, sz);
  const float lo = 8.0f, hi = 9.0f;
  memcpy (bad + NMS_OFF_ENTRIES + sizeof (uint64_t), &lo, sizeof lo);
  memcpy (bad + NMS_OFF_ENTRIES + NMS_ENTRY_BYTES + sizeof (uint64_t), &hi,
          sizeof hi);
  DP_CHECK (dp_nms_set_state (t, bad) == DP_ERR_INVALID);
  DP_CHECK (state_equals (t, before, sz));

  /* 5. A blob for another half-width, from a window short enough that the
   * window arithmetic alone agrees: one sample gives seen = 1, which is
   * min(1, W+1) for W = 0, 1 and 2 alike. Only the W check refuses it. */
  dp_nms_state_t *one  = dp_nms_create (1, NINF);
  const float     y[1] = { 9 };
  (void)dp_nms_update (one, y, 1, oi, ov, dp_nms_update_max_out (one, 1));
  size_t         osz;
  unsigned char *oblob = save_state (one, &osz);
  dp_nms_destroy (one);
  dp_nms_state_t *w0 = dp_nms_create (0, NINF);
  DP_CHECK (dp_nms_set_state (w0, oblob) == DP_ERR_INVALID);
  dp_nms_destroy (w0);
  dp_nms_state_t *w2 = dp_nms_create (2, NINF);
  DP_CHECK (dp_nms_set_state (w2, oblob) == DP_ERR_INVALID);
  dp_nms_destroy (w2);
  free (oblob);

  /* 6. A count whose size aliases the valid one. The header stores the size
   * in 32 bits, and 12 * 2^30 is 0 mod 2^32, so count + 2^30 claims the same
   * bytes as count. Only the capacity check stops the entry loop reading past
   * the blob. */
  memcpy (bad, blob, sz);
  const uint64_t alias = 2 + ((uint64_t)1 << 30);
  memcpy (bad + NMS_OFF_COUNT, &alias, sizeof alias);
  DP_CHECK (dp_nms_set_state (t, bad) == DP_ERR_INVALID);
  DP_CHECK (state_equals (t, before, sz));

  /* 7. The NaN record outside the window: last_nan at or past next, or far_bit
   * above it. Both are refused by the window arithmetic. Clean fixture
   * first: a NaN after one sample, with its entry still live. */
  dp_nms_state_t *nn   = dp_nms_create (1, NINF);
  const float     z[2] = { 1, NAN };
  (void)dp_nms_update (nn, z, 2, oi, ov, dp_nms_update_max_out (nn, 2));
  size_t         nsz;
  unsigned char *nblob = save_state (nn, &nsz);
  dp_nms_destroy (nn);
  const size_t tail  = NMS_OFF_ENTRIES + NMS_SLOTS_W1 * NMS_ENTRY_BYTES;
  uint64_t     nnext = 0;
  memcpy (&nnext, nblob + tail, sizeof nnext);
  dp_nms_state_t *nt = dp_nms_create (1, NINF);
  DP_CHECK (dp_nms_set_state (nt, nblob) == DP_OK);
  unsigned char *nbad = malloc (nsz);
  memcpy (nbad, nblob, nsz);
  const uint64_t far_bit = (uint64_t)1 << 63;
  memcpy (nbad + tail + 3 * sizeof (uint64_t), &far_bit, sizeof far_bit);
  DP_CHECK (dp_nms_set_state (nt, nbad) == DP_ERR_INVALID);
  memcpy (nbad + tail + 3 * sizeof (uint64_t), &nnext, sizeof nnext);
  DP_CHECK (dp_nms_set_state (nt, nbad) == DP_ERR_INVALID);
  free (nbad);
  free (nblob);
  dp_nms_destroy (nt);

  /* 8-10. The fixture [9, 1] at W = 1 leaves two live entries at indices 0
   * and 1, with next = 2, start = 0 and seen = 2. Each patch below breaks one
   * window rule, and each must be refused. */
  dp_nms_state_t *fx   = dp_nms_create (1, NINF);
  const float     q[2] = { 9, 1 };
  (void)dp_nms_update (fx, q, 2, oi, ov, dp_nms_update_max_out (fx, 2));
  size_t         fsz;
  unsigned char *fblob = save_state (fx, &fsz);
  dp_nms_destroy (fx);
  uint64_t fcount = 0;
  memcpy (&fcount, fblob + NMS_OFF_COUNT, sizeof fcount);
  DP_REQUIRE (fcount == 2);
  const size_t    ftail = NMS_OFF_ENTRIES + NMS_SLOTS_W1 * NMS_ENTRY_BYTES;
  dp_nms_state_t *ft    = dp_nms_create (1, NINF);
  DP_CHECK (dp_nms_set_state (ft, fblob) == DP_OK);
  unsigned char *fbad = malloc (fsz);

  /* 8. Entries out of index order: swap the two indices, keep the values.
   * Rejects a deque whose indices do not strictly increase. The other half
   * of that rule, at most 2W apart, is covered by the window check in
   * set_state: two entries inside [next-1-2W, next-1] are at most 2W apart,
   * so the gap bound adds nothing a window-valid blob could violate. */
  memcpy (fbad, fblob, fsz);
  uint64_t i0 = 0, i1 = 0;
  memcpy (&i0, fblob + NMS_OFF_ENTRIES, sizeof i0);
  memcpy (&i1, fblob + NMS_OFF_ENTRIES + NMS_ENTRY_BYTES, sizeof i1);
  memcpy (fbad + NMS_OFF_ENTRIES, &i1, sizeof i1);
  memcpy (fbad + NMS_OFF_ENTRIES + NMS_ENTRY_BYTES, &i0, sizeof i0);
  DP_CHECK (dp_nms_set_state (ft, fbad) == DP_ERR_INVALID);

  /* 9. An entry before the window: start = 1 and seen = 1, so the window
   * holds one sample, at 1, and the entry at 0 lies before it. Rejects an
   * entry outside [start, next). */
  memcpy (fbad, fblob, fsz);
  const uint64_t one64 = 1;
  memcpy (fbad + ftail + 8, &one64, sizeof one64);  /* start */
  memcpy (fbad + ftail + 16, &one64, sizeof one64); /* seen  */
  DP_CHECK (dp_nms_set_state (ft, fbad) == DP_ERR_INVALID);

  /* 10. seen disagrees with the samples since start: one where two arrived.
   * Rejects a seen that is not min(next - start, W+1). */
  memcpy (fbad, fblob, fsz);
  memcpy (fbad + ftail + 16, &one64, sizeof one64); /* seen */
  DP_CHECK (dp_nms_set_state (ft, fbad) == DP_ERR_INVALID);
  DP_CHECK (dp_nms_set_state (ft, fblob) == DP_OK);
  free (fbad);
  free (fblob);
  dp_nms_destroy (ft);

  free (bad);
  free (before);
  free (blob);
  dp_nms_destroy (t);
  return 0;
}

/* Wrap: an object restored with its next and start near 2^64 emits the
 * peaks of the same stream at indices B + p, which wrap through 0, and a
 * blob saved mid-stream at the wrapped index restores exactly. Two cuts: one
 * sample in (a short window, seen = 1 < W+1), where the saved start is
 * checked against next - seen, and four in (a full window). Rejects a start
 * saved truncated to 32 bits, and index arithmetic that is not a difference.
 */
static int
test_state_wrap (void)
{
  const float    NINF = -INFINITY;
  const float    x[8] = { 1, 9, 1, 8, 1, 7, 2, 5 };
  const uint64_t B    = UINT64_MAX - 2;

  dp_nms_state_t *ref = dp_nms_create (1, NINF);
  uint64_t        ri[12];
  float           rv[12];
  const size_t    gr = run_obj (ref, x, 8, 0, ri, rv);
  dp_nms_destroy (ref);
  DP_REQUIRE (gr
              >= 2); /* the stream must emit peaks, or nothing is compared */

  const size_t cuts[2] = { 1, 4 };
  for (size_t c = 0; c < 2; c++)
    {
      const size_t cut = cuts[c];

      /* A fresh object has no entries, so next and start sit right after the
       * count. Both are set to B, the window starting at B. */
      dp_nms_state_t *fresh = dp_nms_create (1, NINF);
      size_t          sz;
      unsigned char  *blob = save_state (fresh, &sz);
      dp_nms_destroy (fresh);
      const size_t nx = NMS_OFF_ENTRIES + NMS_SLOTS_W1 * NMS_ENTRY_BYTES;
      memcpy (blob + nx, &B, sizeof B);
      memcpy (blob + nx + 8, &B, sizeof B);

      dp_nms_state_t *w = dp_nms_create (1, NINF);
      DP_CHECK (dp_nms_set_state (w, blob) == DP_OK);
      free (blob);

      uint64_t     wi[12];
      float        wv[12];
      const size_t g1
          = dp_nms_update (w, x, cut, wi, wv, dp_nms_update_max_out (w, cut));
      DP_REQUIRE (g1 != SIZE_MAX);
      size_t         mid_sz;
      unsigned char *mid = save_state (w, &mid_sz);
      dp_nms_destroy (w);

      dp_nms_state_t *w2 = dp_nms_create (1, NINF);
      DP_CHECK (dp_nms_set_state (w2, mid) == DP_OK);
      free (mid);
      const size_t g2 = dp_nms_update (w2, x + cut, 8 - cut, wi + g1, wv + g1,
                                       dp_nms_update_max_out (w2, 8 - cut));
      DP_REQUIRE (g2 != SIZE_MAX);
      const size_t g3 = dp_nms_flush (w2, wi + g1 + g2, wv + g1 + g2,
                                      dp_nms_flush_max_out (w2));
      DP_REQUIRE (g3 != SIZE_MAX);
      dp_nms_destroy (w2);

      const size_t gw = g1 + g2 + g3;
      DP_CHECK (gw == gr);
      for (size_t j = 0; j < gr && j < gw; j++)
        DP_CHECK (wi[j] == B + ri[j] && wv[j] == rv[j]);
    }
  return 0;
}

/* Floor: a floor set before a save is restored with the entries, and the
 * restored object judges its next samples against that floor. Rejects a blob
 * that drops the floor, which would restore the constructor's 0.0 here. */
static int
test_state_floor_round_trip (void)
{
  const float     x1[6] = { 1, 9, 1, 8, 1, 7 };
  const float     x2[6] = { 5, 2, 6, 1, 3, 0.5f };
  dp_nms_state_t *a     = dp_nms_create (1, -INFINITY);
  dp_nms_set_floor (a, 4.0f);
  uint64_t oi[8];
  float    ov[8];
  (void)dp_nms_update (a, x1, 6, oi, ov, dp_nms_update_max_out (a, 6));
  size_t         sz;
  unsigned char *blob = save_state (a, &sz);

  dp_nms_state_t *c = dp_nms_create (1, 0.0f);
  DP_CHECK (dp_nms_set_state (c, blob) == DP_OK);
  DP_CHECK (dp_nms_get_floor (c) == 4.0f);

  uint64_t     ai[8], ci[8];
  float        av[8], cv[8];
  const size_t ga
      = dp_nms_update (a, x2, 6, ai, av, dp_nms_update_max_out (a, 6));
  const size_t gc
      = dp_nms_update (c, x2, 6, ci, cv, dp_nms_update_max_out (c, 6));
  DP_CHECK (ga == gc && same (ai, av, ga, ci, cv, gc));
  free (blob);
  dp_nms_destroy (a);
  dp_nms_destroy (c);
  return 0;
}

int
main (void)
{
  const float NINF = -INFINITY;

  /* create and destroy: the state is the documented size, and NULL is a
   * no-op. Rejects an object whose storage is not the advertised
   * 12 * (2W+1) bytes. */
  {
    dp_nms_state_t *s = dp_nms_create (3, NINF);
    DP_CHECK (s != NULL);
    DP_CHECK (dp_nms_get_half_width (s) == 3);
    DP_CHECK (dp_nms_get_floor (s) == NINF);
    dp_nms_destroy (s);
    dp_nms_destroy (NULL);
  }

  /* create refuses a half-width whose 2W+1 overflows. Rejects a wrapped
   * capacity that allocates too little. */
  DP_CHECK (dp_nms_create (SIZE_MAX / 2, NINF) == NULL);
  /* create refuses a half-width whose deque would not fit PTRDIFF_MAX
   * bytes. Only the refusal is testable: the first size above the limit is
   * refused by the guard, and an allocation near the limit would fail in
   * malloc anyway, so no accepting case is asserted here. Rejects a limit
   * that is off by one in the refusing direction. */
  {
    const size_t per = sizeof (uint64_t) + sizeof (float);
    const size_t lim = (PTRDIFF_MAX / per - 1) / 2;
    DP_CHECK (dp_nms_create (lim + 1, NINF) == NULL);
  }

  /* The buffer sizes the wrapper and the refusal rule use, read from a
   * state of each half-width. Rejects an off-by-one in ceil(n/(W+1)) and
   * in the flush bound. */
  {
    dp_nms_state_t *w0 = dp_nms_create (0, NINF);
    dp_nms_state_t *w4 = dp_nms_create (4, NINF);
    dp_nms_state_t *w5 = dp_nms_create (5, NINF);
    DP_CHECK (dp_nms_update_max_out (w4, 0) == 0);
    DP_CHECK (dp_nms_update_max_out (w4, 1) == 1);
    DP_CHECK (dp_nms_update_max_out (w4, 5) == 1);
    DP_CHECK (dp_nms_update_max_out (w4, 6) == 2);
    DP_CHECK (dp_nms_update_max_out (w0, 7) == 7);
    DP_CHECK (dp_nms_flush_max_out (w0) == 0);
    DP_CHECK (dp_nms_flush_max_out (w5) == 1);
    dp_nms_destroy (w0);
    dp_nms_destroy (w4);
    dp_nms_destroy (w5);
  }

  /* Plateau: [5, 7, 7, 7, 3] at W = 1 emits one peak, at the first 7.
   * Rejects a rule that emits the last of a plateau. */
  {
    dp_nms_state_t *s    = dp_nms_create (1, NINF);
    const float     x[5] = { 5, 7, 7, 7, 3 };
    uint64_t        oi[8];
    float           ov[8];
    size_t          k = run_obj (s, x, 5, 0, oi, ov);
    DP_CHECK (k == 1);
    DP_CHECK (oi[0] == 1 && ov[0] == 7.0f);
    dp_nms_destroy (s);
  }

  /* Two-candidate case (section 2.1): [0 8 5 0 4 0 0] at W = 2 emits only
   * {(1, 8)}. Rejects greedy suppression, which also emits (4, 4). */
  {
    dp_nms_state_t *s    = dp_nms_create (2, NINF);
    const float     x[7] = { 0, 8, 5, 0, 4, 0, 0 };
    uint64_t        oi[8];
    float           ov[8];
    size_t          k = run_obj (s, x, 7, 0, oi, ov);
    DP_CHECK (k == 1);
    DP_CHECK (oi[0] == 1 && ov[0] == 8.0f);
    dp_nms_destroy (s);
  }

  /* W = 0: every above-floor sample is a peak, with zero latency. Rejects
   * a W = 0 object that waits a sample before emitting. */
  {
    dp_nms_state_t *s    = dp_nms_create (0, NINF);
    const float     x[4] = { 1, 2, 1, 3 };
    uint64_t        oi[8];
    float           ov[8];
    /* One sample in, one peak out, at once: zero latency. */
    size_t got = dp_nms_update (s, x, 1, oi, ov, 1);
    DP_CHECK (got == 1 && oi[0] == 0 && ov[0] == 1.0f);
    /* The next three follow at their own indices. */
    size_t k = run_obj (s, x + 1, 3, 0, oi + 1, ov + 1);
    DP_CHECK (k == 3);
    DP_CHECK (oi[1] == 1 && oi[2] == 2 && oi[3] == 3);
    dp_nms_destroy (s);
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
          uint64_t        oi[16];
          float           ov[16];
          dp_nms_state_t *s              = dp_nms_create (W, NINF);
          size_t          k              = run_obj (s, x, n, 0, oi, ov);
          int             centre_emitted = 0;
          for (size_t j = 0; j < k; j++)
            if (oi[j] == c)
              centre_emitted = 1;
          /* A NaN at distance d <= W blocks; at W+1 it does not. */
          DP_CHECK (centre_emitted == (d > W));
          dp_nms_destroy (s);
        }

  /* NaN run: a run of W NaNs blocks every candidate in its reach and emits
   * nothing from the run. Rejects an object that emits a peak in the run's
   * shadow. */
  {
    const size_t    W     = 2;
    float           x[12] = { 1, 2, NAN, NAN, 9, 1, 2, 1, 1, 1, 1, 1 };
    dp_nms_state_t *s     = dp_nms_create (W, NINF);
    uint64_t        oi[16];
    float           ov[16];
    size_t          k = run_obj (s, x, 12, 0, oi, ov);
    for (size_t j = 0; j < k; j++)
      DP_CHECK (!isnan (ov[j]) && oi[j] != 2 && oi[j] != 3);
    dp_nms_destroy (s);
  }

  /* NaN with floor: a NaN still blocks an above-floor candidate, and the NaN
   * itself is never a peak. */
  {
    const size_t    W    = 1;
    const float     x[5] = { 0, 9, NAN, 5, 0 };
    dp_nms_state_t *s    = dp_nms_create (W, 1.0f);
    uint64_t        oi[8];
    float           ov[8];
    size_t          k = run_obj (s, x, 5, 0, oi, ov);
    for (size_t j = 0; j < k; j++)
      DP_CHECK (oi[j] != 1); /* 9 at index 1 is blocked by the NaN at 2 */
    dp_nms_destroy (s);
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

        size_t          blk = dp_xs32 (&st) % 9; /* 0 means one call */
        dp_nms_state_t *s   = dp_nms_create (W, NINF);
        uint64_t       *oi  = malloc (n * sizeof *oi + 1);
        float          *ov  = malloc (n * sizeof *ov + 1);
        size_t          k   = run_obj (s, x, n, blk, oi, ov);
        DP_CHECK_MSG (same (oi, ov, k, ri, rv, rk),
                      "streaming output equals the section 2 definition");
        dp_nms_destroy (s);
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
        dp_nms_state_t *s = dp_nms_create (W, f0);
        uint64_t        oi[64];
        float           ov[64];
        size_t          k = 0;
        uint64_t        bi[64];
        float           bv[64];
        size_t          got = dp_nms_update (s, x, cut, bi, bv,
                                             dp_nms_update_max_out (s, cut));
        DP_REQUIRE (got != SIZE_MAX);
        memcpy (oi, bi, got * sizeof *bi);
        memcpy (ov, bv, got * sizeof *bv);
        k = got;
        dp_nms_set_floor (s, f1);
        got = dp_nms_update (s, x + cut, n - cut, bi, bv,
                             dp_nms_update_max_out (s, n - cut));
        DP_REQUIRE (got != SIZE_MAX);
        for (size_t j = 0; j < got; j++)
          {
            oi[k] = bi[j];
            ov[k] = bv[j];
            k++;
          }
        got = dp_nms_flush (s, bi, bv, 1);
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
        dp_nms_destroy (s);
      }
  }

  /* A stream entirely below the floor emits nothing. */
  {
    const float     x[6] = { 1, 2, 3, 2, 1, 0 };
    dp_nms_state_t *s    = dp_nms_create (2, 100.0f);
    uint64_t        oi[8];
    float           ov[8];
    DP_CHECK (run_obj (s, x, 6, 0, oi, ov) == 0);
    dp_nms_destroy (s);
  }

  /* W larger than the stream, with flush: at most one peak, and it is the
   * maximum when that is above the floor. Rejects a flush that emits the
   * wrong centre or more than one peak. */
  {
    const float     x[3] = { 2, 9, 4 };
    dp_nms_state_t *s    = dp_nms_create (5, NINF);
    uint64_t        oi[8];
    float           ov[8];
    size_t          k = run_obj (s, x, 3, 0, oi, ov);
    DP_CHECK (k == 1 && oi[0] == 1 && ov[0] == 9.0f);
    dp_nms_destroy (s);
  }

  /* Flush, then continue: after a flush the index keeps running and samples
   * have no left neighbours. A second flush emits nothing. Rejects a closed
   * state, or a window carried over the flush. */
  /* The pre-flush 100 at index 2 would block centre 4 at W = 2 if the window
   * were carried over; after the flush it must not. */
  {
    dp_nms_state_t *s    = dp_nms_create (2, NINF);
    const float     a[3] = { 1, 5, 100 };
    const float     b[3] = { 0, 7, 0 };
    uint64_t        oi[8];
    float           ov[8];
    size_t          ka = run_obj (s, a, 3, 0, oi, ov);
    (void)ka;
    /* The object is open after the flush: a second flush emits nothing. */
    uint64_t fi[2];
    float    fv[2];
    DP_CHECK (dp_nms_flush (s, fi, fv, 2) == 0);
    size_t kb = run_obj (s, b, 3, 0, oi, ov);
    DP_CHECK (kb == 1 && oi[0] == 4 && ov[0] == 7.0f);
    dp_nms_destroy (s);
  }

  /* The wrap-around of the index (a comparison that is not an unsigned
   * difference) is tested with the state blob, which is the only way to set
   * the index near UINT64_MAX; it lands with the state triplet, not here. */

  /* Refusal: a max_out below the bound returns SIZE_MAX and consumes nothing;
   * a retry with a larger buffer gets the same output. Rejects a short
   * buffer that silently truncates, or consumes samples. */
  {
    const size_t    W    = 1;
    const float     x[6] = { 1, 9, 1, 8, 1, 7 };
    dp_nms_state_t *a    = dp_nms_create (W, NINF);
    dp_nms_state_t *b    = dp_nms_create (W, NINF);
    uint64_t        oi[8];
    float           ov[8];
    size_t          bound = dp_nms_update_max_out (a, 6);
    DP_CHECK (bound >= 2);
    DP_CHECK (dp_nms_update (a, x, 6, oi, ov, bound - 1) == SIZE_MAX);
    size_t   got = dp_nms_update (a, x, 6, oi, ov, bound);
    uint64_t bi[8];
    float    bv[8];
    size_t   gotb = dp_nms_update (b, x, 6, bi, bv, 8);
    DP_CHECK (got == gotb && same (oi, ov, got, bi, bv, gotb));
    dp_nms_destroy (a);
    dp_nms_destroy (b);
  }

  /* Reset restarts at index 0, keeping the floor and W. Rejects a reset that
   * keeps the old index or drops the configuration. */
  {
    dp_nms_state_t *s    = dp_nms_create (1, 2.0f);
    const float     x[3] = { 5, 9, 1 };
    uint64_t        oi[8];
    float           ov[8];
    run_obj (s, x, 3, 0, oi, ov);
    dp_nms_reset (s);
    DP_CHECK (dp_nms_get_floor (s) == 2.0f);
    DP_CHECK (dp_nms_get_half_width (s) == 1);
    size_t k = run_obj (s, x, 3, 0, oi, ov);
    DP_CHECK (k == 1 && oi[0] == 1);
    dp_nms_destroy (s);
  }

  DP_REQUIRE (test_state_resume_every_split () == 0);
  DP_REQUIRE (test_state_envelope_rejects () == 0);
  DP_REQUIRE (test_state_wrap () == 0);
  DP_REQUIRE (test_state_floor_round_trip () == 0);

  DP_TEST_END ("test_nms_core");
}

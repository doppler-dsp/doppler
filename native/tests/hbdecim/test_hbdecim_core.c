/**
 * @file test_hbdecim_core.c
 * @brief Unit tests for dp_hbdecim_state_t.
 *
 * Mirrors c/tests/test_hbdecim.c (cf32 section only).
 *
 * Test coefficients: 4-tap FIR branch from the 7-point sinc prototype
 * with phases=2.  N=4 is even so fir_on_even=1.
 *
 *   Prototype h[n], n=0..6, centre=3:
 *     h[3]=0.5, h[1]=h[5]=0, h[0]=h[6]≈-0.1061, h[2]=h[4]≈0.3183
 *   bank[0] = g[0,2,4,6] with g=2h → [-0.2122, 0.6366, 0.6366, -0.2122]
 *   bank[1] = [0, 1.0, 0, 0]  (delay branch)
 *
 * FIR branch = bank[0]; pass this to dp_hbdecim_create.
 */

#define DP_TEST_VERBOSE 1
#include "doppler/hbdecim/hbdecim_core.h"
#include "dp_long_call_test.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include <stddef.h>
#include <stdint.h>

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================== */
/* Minimal test harness                                                */
/* ================================================================== */

/* ================================================================== */
/* Reference 4-tap FIR branch (even-length, symmetric)                */
/* ================================================================== */

#define N_TAPS 4

static const float H4_FIR[N_TAPS] = { -0.2122f, 0.6366f, 0.6366f, -0.2122f };

/* ================================================================== */
/* Helper: complex sinusoidal tone                                     */
/* ================================================================== */

static void
tone (float _Complex *out, size_t n, double freq)
{
  for (size_t k = 0; k < n; k++)
    {
      double ph = 2.0 * M_PI * freq * (double)k;
      out[k]    = CMPLXF ((float)cos (ph), (float)sin (ph));
    }
}

/* ================================================================== */
/* Helper: RMS power in dB                                             */
/* ================================================================== */

static double
rms_db (const float _Complex *x, size_t n)
{
  double s = 0.0;
  for (size_t k = 0; k < n; k++)
    s += (double)crealf (x[k]) * crealf (x[k])
         + (double)cimagf (x[k]) * cimagf (x[k]);
  return 10.0 * log10 (s / (double)n + 1e-20);
}

/* ================================================================== */
/* Tests                                                               */
/* ================================================================== */

static void
test_create_destroy (void)
{
  printf ("\n-- Lifecycle --\n");

  dp_hbdecim_state_t *r = dp_hbdecim_create (N_TAPS, H4_FIR);
  DP_CHECK_MSG (r != NULL, "create returns non-NULL");
  DP_CHECK_MSG (dp_hbdecim_get_num_taps (r) == N_TAPS, "num_taps reported");
  DP_CHECK_MSG (dp_hbdecim_get_rate (r) == 0.5, "rate is 0.5");
  dp_hbdecim_destroy (r);
  DP_CHECK_MSG (1, "destroy does not crash");

  dp_hbdecim_destroy (NULL);
  DP_CHECK_MSG (1, "destroy(NULL) is safe");

  /* NULL h must be rejected */
  dp_hbdecim_state_t *bad = dp_hbdecim_create (N_TAPS, NULL);
  DP_CHECK_MSG (bad == NULL, "create rejects NULL h");

  /* zero num_taps must be rejected */
  bad = dp_hbdecim_create (0, H4_FIR);
  DP_CHECK_MSG (bad == NULL, "create rejects zero num_taps");

  /* A tap count too large to size is refused: 2^(w-2) float taps is 2^w
     bytes, which used to wrap to a 0-byte copy create() then wrote every
     tap into. Positive control: the same taps at a sane count build, so
     the refusal comes from the wrapping count. */
  bad = dp_hbdecim_create (SIZE_MAX / sizeof (float) + 1u, H4_FIR);
  DP_CHECK_MSG (bad == NULL, "create rejects a num_taps it cannot size");
  bad = dp_hbdecim_create (N_TAPS, H4_FIR);
  DP_CHECK_MSG (bad != NULL, "the same taps at N_TAPS build");
  dp_hbdecim_destroy (bad);
}

static void
test_output_length (void)
{
  printf ("\n-- Output length --\n");

  dp_hbdecim_state_t *r = dp_hbdecim_create (N_TAPS, H4_FIR);

  float _Complex in[512] = { 0 };
  float _Complex out[300];

  size_t n = dp_hbdecim_execute (r, in, 512, out, 300);
  DP_CHECK_MSG (n == 256, "512 in -> 256 out");

  dp_hbdecim_reset (r);

  /* Odd-length: 511 in → 255 out, 1 pending */
  n = dp_hbdecim_execute (r, in, 511, out, 300);
  DP_CHECK_MSG (n == 255, "511 in -> 255 out (1 pending)");

  /* Next: 1 in → 1 out (consumes pending) */
  float _Complex one = CMPLXF (0.0f, 0.0f);
  n                  = dp_hbdecim_execute (r, &one, 1, out, 300);
  DP_CHECK_MSG (n == 1, "1 in -> 1 out after pending");

  dp_hbdecim_destroy (r);
}

static void
test_stateful (void)
{
  printf ("\n-- Statefulness --\n");

  dp_hbdecim_state_t *r1 = dp_hbdecim_create (N_TAPS, H4_FIR);
  dp_hbdecim_state_t *r2 = dp_hbdecim_create (N_TAPS, H4_FIR);

  float _Complex in[512];
  tone (in, 512, 0.1);

  float _Complex full[260], half_a[140], half_b[140];
  size_t nf = dp_hbdecim_execute (r1, in, 512, full, 260);
  size_t na = dp_hbdecim_execute (r2, in, 256, half_a, 140);
  size_t nb = dp_hbdecim_execute (r2, in + 256, 256, half_b, 140);

  DP_CHECK_MSG (nf == na + nb, "two half-blocks == one full block (count)");

  int    match = 1;
  size_t check = (nf < 10) ? nf : 10;
  for (size_t k = 0; k < check; k++)
    {
      float ref_i = (k < na) ? crealf (half_a[k]) : crealf (half_b[k - na]);
      float ref_q = (k < na) ? cimagf (half_a[k]) : cimagf (half_b[k - na]);
      if (fabsf (crealf (full[k]) - ref_i) > 1e-5f
          || fabsf (cimagf (full[k]) - ref_q) > 1e-5f)
        {
          match = 0;
          break;
        }
    }
  DP_CHECK_MSG (match, "half-block outputs match full-block outputs");

  dp_hbdecim_destroy (r1);
  dp_hbdecim_destroy (r2);
}

static void
test_reset (void)
{
  printf ("\n-- Reset --\n");

  dp_hbdecim_state_t *r = dp_hbdecim_create (N_TAPS, H4_FIR);

  float _Complex in[64], out1[40], out2[40];
  tone (in, 64, 0.05);

  size_t n1 = dp_hbdecim_execute (r, in, 64, out1, 40);
  dp_hbdecim_reset (r);
  size_t n2 = dp_hbdecim_execute (r, in, 64, out2, 40);

  DP_CHECK_MSG (n1 == n2, "reset: same output count");

  int    match = 1;
  size_t check = (n1 < 5) ? n1 : 5;
  for (size_t k = 0; k < check; k++)
    {
      if (fabsf (crealf (out1[k]) - crealf (out2[k])) > 1e-5f
          || fabsf (cimagf (out1[k]) - cimagf (out2[k])) > 1e-5f)
        {
          match = 0;
          break;
        }
    }
  DP_CHECK_MSG (match, "reset: outputs reproduce");

  dp_hbdecim_destroy (r);
}

static void
test_dc_passthrough (void)
{
  printf ("\n-- Spectral: DC pass-through --\n");

  dp_hbdecim_state_t *r = dp_hbdecim_create (N_TAPS, H4_FIR);

  float _Complex in[2048], out[1040];
  for (size_t k = 0; k < 2048; k++)
    in[k] = CMPLXF (1.0f, 0.0f);

  size_t n = dp_hbdecim_execute (r, in, 2048, out, 1040);

  /* Skip initial transient; the 4-tap prototype has modest gain
   * (~-0.7 dB); allow ±2 dB.                                     */
  size_t skip = N_TAPS;
  if (skip >= n)
    skip = 0;
  double pwr = rms_db (out + skip, n - skip);
  DP_CHECK_MSG (pwr > -2.0 && pwr < 2.0, "DC power near 0 dBFS");

  dp_hbdecim_destroy (r);
}

static void
test_alias_rejection (void)
{
  printf ("\n-- Spectral: alias rejection --\n");

  dp_hbdecim_state_t *r = dp_hbdecim_create (N_TAPS, H4_FIR);

  float _Complex pass_in[2048], stop_in[2048];
  float _Complex out_p[1040], out_s[1040];

  tone (pass_in, 2048, 0.05); /* well inside passband          */
  tone (stop_in, 2048, 0.45); /* near Nyquist, deep stopband   */

  size_t np = dp_hbdecim_execute (r, pass_in, 2048, out_p, 1040);
  dp_hbdecim_reset (r);
  size_t ns = dp_hbdecim_execute (r, stop_in, 2048, out_s, 1040);

  size_t skip  = N_TAPS;
  size_t use_p = (np > skip) ? np - skip : 1;
  size_t use_s = (ns > skip) ? ns - skip : 1;
  double pwr_p = rms_db (out_p + skip, use_p);
  double pwr_s = rms_db (out_s + skip, use_s);

  /* 4-tap prototype is modest; require ≥ 6 dB attenuation.
   * Production quality is validated by the Python spectral tests
   * which use kaiser_prototype(phases=2) coefficients.           */
  DP_CHECK_MSG (pwr_p - pwr_s > 6.0, "stopband tone attenuated > 6 dB");

  dp_hbdecim_destroy (r);
}

/* ================================================================== */
/* State serialization: round-trip resume                              */
/* ================================================================== */

static void
test_state_roundtrip (void)
{
  printf ("\n-- Serializable state round-trip --\n");

  const size_t L = 400;
  float _Complex in[400], outA[200], outB[200];
  tone (in, L, 0.07);

  /* Run A — uninterrupted. */
  dp_hbdecim_state_t *ra = dp_hbdecim_create (N_TAPS, H4_FIR);
  size_t              nA = dp_hbdecim_execute (ra, in, L, outA, 200);
  dp_hbdecim_destroy (ra);

  /* Run B — split at an odd cut (exercises has_pending), hand the state to
   * a fresh decimator built from the same num_taps/coeffs. */
  const size_t        cut  = 157;
  dp_hbdecim_state_t *r1   = dp_hbdecim_create (N_TAPS, H4_FIR);
  size_t              nB   = dp_hbdecim_execute (r1, in, cut, outB, 200);
  size_t              sb   = dp_hbdecim_state_bytes (r1);
  void               *blob = malloc (sb);
  dp_hbdecim_get_state (r1, blob);
  dp_hbdecim_destroy (r1);

  dp_hbdecim_state_t *r2 = dp_hbdecim_create (N_TAPS, H4_FIR);
  DP_CHECK_MSG (dp_hbdecim_set_state (r2, blob) == DP_OK,
                "set_state accepts the blob");
  /* standard envelope: a magic-clobbered blob is rejected, r2 untouched */
  ((char *)blob)[0] ^= (char)0xFF;
  DP_CHECK_MSG (dp_hbdecim_set_state (r2, blob) == DP_ERR_INVALID,
                "set_state rejects a clobbered envelope");
  ((char *)blob)[0] ^= (char)0xFF;
  nB += dp_hbdecim_execute (r2, in + cut, L - cut, outB + nB, 200 - nB);
  dp_hbdecim_destroy (r2);
  free (blob);

  int ok = (nA == nB);
  for (size_t k = 0; k < nA && k < nB; k++)
    if (crealf (outA[k]) != crealf (outB[k])
        || cimagf (outA[k]) != cimagf (outB[k]))
      ok = 0;
  DP_CHECK_MSG (ok, "resume from serialized state is bit-exact");
}

/* The blob is a function of the object: a held even sample is state, but
 * once consumed, or after reset, `pending` used to keep the stale sample
 * while has_pending was 0, so it rode into every composition's blob
 * (RateConverter's halfband stages). Feeding the same input in one call or
 * split at an odd cut leaves the same state, so the blobs must match, each
 * written into a differently poisoned buffer. */
static void
test_blob_carries_no_stale_pending (void)
{
  const size_t L = 400;
  float _Complex in[400], out[200];
  tone (in, L, 0.07);

  dp_hbdecim_state_t *whole = dp_hbdecim_create (N_TAPS, H4_FIR);
  dp_hbdecim_state_t *split = dp_hbdecim_create (N_TAPS, H4_FIR);
  dp_hbdecim_state_t *reset = dp_hbdecim_create (N_TAPS, H4_FIR);
  dp_hbdecim_state_t *fresh = dp_hbdecim_create (N_TAPS, H4_FIR);
  DP_CHECK (whole && split && reset && fresh);
  if (!(whole && split && reset && fresh))
    return;
  dp_hbdecim_execute (whole, in, L, out, 200);
  size_t got = dp_hbdecim_execute (split, in, 157, out, 200);
  DP_CHECK (split->has_pending == 1); /* the odd cut really held one */
  dp_hbdecim_execute (split, in + 157, L - 157, out + got, 200 - got);
  dp_hbdecim_execute (reset, in, 157, out, 200);
  DP_CHECK (reset->has_pending == 1);
  dp_hbdecim_reset (reset);

  const size_t   sb = dp_hbdecim_state_bytes (whole);
  unsigned char *bw = malloc (sb), *bs = malloc (sb);
  unsigned char *br = malloc (sb), *bf = malloc (sb);
  DP_CHECK (bw && bs && br && bf);
  if (!(bw && bs && br && bf))
    return;
  memset (bw, 0xA5, sb);
  memset (bs, 0x5A, sb);
  memset (br, 0xA5, sb);
  memset (bf, 0x5A, sb);
  dp_hbdecim_get_state (whole, bw);
  dp_hbdecim_get_state (split, bs);
  dp_hbdecim_get_state (reset, br);
  dp_hbdecim_get_state (fresh, bf);
  DP_CHECK_MSG (memcmp (bw, bs, sb) == 0,
                "a consumed pending sample leaves no trace in the blob");
  DP_CHECK_MSG (memcmp (br, bf, sb) == 0,
                "reset leaves no stale pending sample in the blob");
  free (bw);
  free (bs);
  free (br);
  free (bf);
  dp_hbdecim_destroy (whole);
  dp_hbdecim_destroy (split);
  dp_hbdecim_destroy (reset);
  dp_hbdecim_destroy (fresh);
}

/* dp_hbdecim_get_group_delay() against the delay a tone sees, for both
 * parities of num_taps: the two run different branches (the FIR on the even
 * line or the odd one), and the converter's plans use only the odd. A tone
 * at f cycles an input comes out as exp (j 2 pi f (2 m - D)); the outputs
 * are rotated back by that and summed, and the sum's angle is the miss.
 * The taps are a symmetric pair set, which is all the delay depends on.
 * Sabotage: the delay as num_taps / 2 misses by 1.0 input (N 4) and 4.0
 * (N 9); as num_taps, by 1.0 on both. */
static int
test_group_delay_both_parities (void)
{
  static const float h[9]
      = { -0.02f, 0.05f, -0.1f, 0.31f, 0.31f, -0.1f, 0.05f, -0.02f, 0.0f };
  static const float  h4[4] = { -0.06f, 0.3f, 0.3f, -0.06f };
  static const size_t ns[2] = { 4, 9 };
  const double        f     = 0.002;
  enum
  {
    N_IN = 8000
  };
  static float _Complex x[N_IN], y[N_IN / 2];
  for (size_t i = 0; i < N_IN; i++)
    x[i] = cexpf ((float)(2.0 * M_PI * fmod (f * (double)i, 1.0)) * I);
  for (size_t c = 0; c < 2; c++)
    {
      dp_hbdecim_state_t *r = dp_hbdecim_create (ns[c], ns[c] == 4 ? h4 : h);
      DP_REQUIRE (r != NULL);
      const double D = dp_hbdecim_get_group_delay (r);
      DP_CHECK (D == (double)ns[c] - 1.0);
      const size_t m      = dp_hbdecim_execute (r, x, N_IN, y, N_IN / 2);
      double _Complex acc = 0.0;
      DP_CHECK (m == N_IN / 2);
      for (size_t k = m / 4; k < 3 * m / 4; k++)
        acc += (double _Complex)y[k]
               * cexp (-2.0 * M_PI * fmod (f * (2.0 * (double)k - D), 1.0)
                       * I);
      const double miss = fabs (carg (acc) / (2.0 * M_PI) / f);
      printf ("  group delay, %zu taps: %.1f inputs, miss %.4f\n", ns[c], D,
              miss);
      DP_CHECK (cabs (acc) > 0.0);
      DP_CHECK (miss < 0.01);
      dp_hbdecim_destroy (r);
    }
  return 0;
}

DP_LONG_CALL_TEST (dp_hbdecim, float _Complex)

/* A long call lays a block of pairs out before it filters them, a short one
   reads the rings (doppler#4295). Nothing may tell them apart: not the
   outputs, not the counts, not the saved state. The 129-tap filter is longer
   than the blocks take. */
static void
test_long_calls (void)
{
  static float _Complex x[2000];
  float    h[129];
  uint32_t rng = 4295u;
  long_call_fill ((float *)x, 2u * LONG_CALL_COUNT (x), &rng);
  long_call_fill (h, LONG_CALL_COUNT (h), &rng);
  for (size_t t = 0; t < LONG_CALL_COUNT (LONG_CALL_TAPS); t++)
    for (size_t l = 0; l < LONG_CALL_COUNT (LONG_CALL_N); l++)
      for (size_t held = 0; held < 2; held++)
        for (size_t r = 0; r < LONG_CALL_COUNT (LONG_CALL_ROOM); r++)
          {
            const size_t taps = LONG_CALL_TAPS[t], n = LONG_CALL_N[l];
            DP_CHECK_MSG (
                dp_hbdecim_long_call (dp_hbdecim_create (taps, h),
                                      dp_hbdecim_create (taps, h), x, n, held,
                                      LONG_CALL_ROOM[r]),
                long_call_name (taps, 0.5, n, held, LONG_CALL_ROOM[r]));
          }

  /* Filtering in place: output m is written after inputs 2m and 2m + 1 are
     read, so it has always worked. */
  for (size_t t = 0; t < LONG_CALL_COUNT (LONG_CALL_TAPS); t++)
    {
      static float _Complex y[1000], buf[2000];
      unsigned char       sa[16384], sb[16384];
      dp_hbdecim_state_t *a = dp_hbdecim_create (LONG_CALL_TAPS[t], h);
      dp_hbdecim_state_t *b = dp_hbdecim_create (LONG_CALL_TAPS[t], h);
      DP_REQUIRE_EXIT (a && b && dp_hbdecim_state_bytes (a) <= sizeof sa,
                       "two filters, and room for their state");
      memcpy (buf, x, sizeof x);
      const size_t g = dp_hbdecim_execute (a, x, 300, y, 1000);
      DP_CHECK (
          dp_hbdecim_execute (b, (const float _Complex *)buf, 300, buf, 1000)
          == g);
      DP_CHECK (memcmp (y, buf, g * sizeof *y) == 0);
      dp_hbdecim_get_state (a, sa);
      dp_hbdecim_get_state (b, sb);
      DP_CHECK (memcmp (sa, sb, dp_hbdecim_state_bytes (a)) == 0);
      dp_hbdecim_destroy (a);
      dp_hbdecim_destroy (b);
    }
}

/* ================================================================== */
/* main                                                                */
/* ================================================================== */

int
main (void)
{
  printf ("=== hbdecim_core unit tests ===\n");

  test_create_destroy ();
  test_output_length ();
  test_stateful ();
  test_reset ();
  test_dc_passthrough ();
  test_alias_rejection ();
  test_state_roundtrip ();
  test_blob_carries_no_stale_pending ();
  test_long_calls ();

  /* A short out drops nothing (doppler#2643): every call stops at a pair
     boundary, consumed() says how much it took, and re-offering the rest
     gives output identical to one whole call. Capacities cycle through 0
     (which used to lose the whole block), 1, 2 and 3; the input is odd
     so a held sample crosses calls too. */
  {
    enum
    {
      L = 101
    };
    float _Complex in[L], ref[L], got[L];
    for (size_t i = 0; i < L; i++)
      in[i]
          = (float)cos (0.37 * (double)i) + I * (float)sin (0.11 * (double)i);
    dp_hbdecim_state_t *a    = dp_hbdecim_create (N_TAPS, H4_FIR);
    size_t              nref = dp_hbdecim_execute (a, in, L, ref, L);
    DP_CHECK (dp_hbdecim_consumed (a) == L);
    dp_hbdecim_state_t *b   = dp_hbdecim_create (N_TAPS, H4_FIR);
    size_t              off = 0, ngot = 0, k = 0, calls = 0;
    while (off < L && calls++ < 4 * L)
      {
        size_t cap = (k++) % 4;
        ngot += dp_hbdecim_execute (b, in + off, L - off, got + ngot, cap);
        DP_CHECK (dp_hbdecim_consumed (b) <= L - off);
        off += dp_hbdecim_consumed (b);
      }
    DP_CHECK (off == L);
    DP_CHECK (ngot == nref);
    DP_CHECK (memcmp (ref, got, nref * sizeof *ref) == 0);
    dp_hbdecim_destroy (a);
    dp_hbdecim_destroy (b);
  }

  /* ---------------------------------------------------------------- *
   * #2142: a forged head or flag is refused, the object untouched          *
   * ---------------------------------------------------------------- */
  {
    /* Blob: [hdr][even_head][odd_head][has_pending int][pending]... A head
       indexes its ring; has_pending is a flag. */
    dp_hbdecim_state_t *r = dp_hbdecim_create (N_TAPS, H4_FIR);
    DP_CHECK (r != NULL);
    const size_t eh  = sizeof (dp_state_hdr_t);
    const size_t oh  = eh + sizeof (size_t);
    const size_t hp  = oh + sizeof (size_t);
    const size_t cap = r->even_cap;
    const int    two = 2;
    DP_STATE_FORGE_TEST (dp_hbdecim, r, DP_HBDECIM_STATE_MAGIC,
                         DP_HBDECIM_STATE_VERSION, eh, &cap, sizeof cap);
    DP_STATE_FORGE_TEST (dp_hbdecim, r, DP_HBDECIM_STATE_MAGIC,
                         DP_HBDECIM_STATE_VERSION, oh, &cap, sizeof cap);
    DP_STATE_FORGE_TEST (dp_hbdecim, r, DP_HBDECIM_STATE_MAGIC,
                         DP_HBDECIM_STATE_VERSION, hp, &two, sizeof two);
    /* ...and the last index inside the ring is a state (the first push on
       a fresh ring lands there), so a bound one too tight goes red. */
    const size_t last = cap - 1;
    DP_STATE_ACCEPT_TEST (dp_hbdecim, r, eh, &last, sizeof last);
    DP_STATE_ACCEPT_TEST (dp_hbdecim, r, oh, &last, sizeof last);
    dp_hbdecim_destroy (r);
  }

  DP_CHECK (test_group_delay_both_parities () == 0);

  DP_TEST_END ("test_hbdecim_core");
}

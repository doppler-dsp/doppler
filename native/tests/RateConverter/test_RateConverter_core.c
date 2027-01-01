/*
 * test_RateConverter_core.c — C-level unit tests for RateConverter.
 *
 * Tests cover:
 *   - Invalid rate returns NULL
 *   - Stage plan and labels for every selection regime
 *   - Output length from execute()
 *   - DC gain approximately 1.0 across all rate regimes
 *   - set_rate() rebuilds cascade and changes output length
 *   - reset() yields reproducible output
 *   - execute_max_out() holds every block's output, and little more
 *   - how the input is cut into calls does not matter, for each kind of stage
 *   - compensate flag: CIC+FIR compound stage label
 *   - matched-filter terminal bank: always-append rule, bank sizing,
 *     droop fold, symbol recovery, push==block, state, set_rate
 */

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/cic/cic_core.h"
#include "doppler/dp_thread.h"
#include "doppler/fir/fir_core.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "dp_chunk_inv.h"
#include "dp_long_call_test.h"
#include "dp_rc_phase_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "dp_thread_test.h"

#include "doppler/resamp/resamp_core.h"
#include "doppler/wfm/wfm_dsp.h"

#include "doppler/dp_complex.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Allocation-failure injection (glibc, no sanitizer) ──────────────────
 *
 * dp_RateConverter_set_rate() builds the new cascade on a scratch copy and
 * commits it only once all of it exists (doppler#2640). Every rate it can
 * plan builds, so the rollback runs only when an allocation fails, and the
 * review of #2659 showed the old destroy-first body passing the suite.
 * The refusal is dp_alloc_inject_test.h's: where a sanitizer or another
 * libc rules it out, the test reports itself skipped. */
#include "dp_alloc_inject_test.h"
#include "dp_consumed_test.h"

static inline int
_near (double a, double b, double tol)
{
  return fabs (a - b) <= tol;
}

static float _Complex *
_dc_block (size_t n)
{
  float _Complex *b = malloc (n * sizeof (float _Complex));
  if (!b)
    return NULL;
  for (size_t i = 0; i < n; i++)
    b[i] = 1.0f + 0.0f * I;
  return b;
}

/* ------------------------------------------------------------------ */

static void
test_invalid_rate (void)
{
  DP_CHECK (dp_RateConverter_create (0.0, 0) == NULL);
  DP_CHECK (dp_RateConverter_create (-1.0, 0) == NULL);
  /* NaN passed `rate <= 0.0` and reached `(int)round(NaN)` in the planner
     (doppler#2640); an infinite rate is no ratio either. */
  DP_CHECK (dp_RateConverter_create (NAN, 0) == NULL);
  DP_CHECK (dp_RateConverter_create (INFINITY, 0) == NULL);
  DP_CHECK (dp_RateConverter_create_matched (INFINITY, 0, DP_RC_PULSE_RRC,
                                             0.35, 8, 2.0, 1024)
            == NULL);
}

/* A refused set_rate leaves the converter exactly as it was: same rate, same
   cascade, same filter memory, so the stream continues as if the call never
   happened (doppler#2640). The comparison is against an untouched twin fed
   the same input, bit for bit, and against the serialized state. */
static void
test_set_rate_refusal_changes_nothing (void)
{
  enum
  {
    N = 512
  };
  float _Complex *in = malloc (N * sizeof (float _Complex));
  float _Complex *ya = malloc (N * sizeof (float _Complex));
  float _Complex *yb = malloc (N * sizeof (float _Complex));
  DP_CHECK (in && ya && yb);
  for (int k = 0; k < N; k++)
    in[k] = CMPLXF ((float)cos (0.05 * k), (float)sin (0.03 * k));

  dp_RateConverter_state_t *a = dp_RateConverter_create (0.3, 1);
  dp_RateConverter_state_t *b = dp_RateConverter_create (0.3, 1);
  DP_CHECK (a && b);
  dp_RateConverter_execute (a, in, N, ya, N);
  dp_RateConverter_execute (b, in, N, yb, N);

  size_t nbytes = dp_RateConverter_state_bytes (a);
  char  *snap   = malloc (nbytes);
  char  *now    = malloc (nbytes);
  DP_CHECK (snap && now);
  dp_RateConverter_get_state (a, snap);
  int   ns0    = a->n_stages;
  void *stage0 = a->stage_ptrs[0];

  const double bad[] = { 0.0, -2.0, NAN, INFINITY };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
      dp_RateConverter_set_rate (a, bad[i]);
      DP_CHECK (dp_RateConverter_get_rate (a) == 0.3);
      DP_CHECK (a->n_stages == ns0 && a->stage_ptrs[0] == stage0);
      DP_CHECK (dp_RateConverter_state_bytes (a) == nbytes);
    }
  dp_RateConverter_get_state (a, now);
  DP_CHECK (memcmp (snap, now, nbytes) == 0);

  size_t na = dp_RateConverter_execute (a, in, N, ya, N);
  size_t nb = dp_RateConverter_execute (b, in, N, yb, N);
  DP_CHECK (na == nb && na > 0);
  DP_CHECK (memcmp (ya, yb, na * sizeof (float _Complex)) == 0);

  /* A good rate still re-plans, and an enabled AGC survives it. */
  dp_RateConverter_set_rate (a, 2.0);
  DP_CHECK (dp_RateConverter_get_rate (a) == 2.0 && a->n_stages == 1);

  dp_RateConverter_state_t *m = dp_RateConverter_create_matched (
      0.5, 0, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_CHECK (m != NULL);
  if (m)
    {
      DP_CHECK (dp_RateConverter_enable_agc (m, 0.01, 0.05) == DP_OK);
      DP_CHECK (m->agc != NULL);
      dp_RateConverter_set_rate (m, NAN);
      DP_CHECK (m->agc != NULL && dp_RateConverter_get_rate (m) == 0.5);
      dp_RateConverter_set_rate (m, 0.25);
      DP_CHECK (m->agc != NULL && dp_RateConverter_get_rate (m) == 0.25);
      dp_RateConverter_destroy (m);
    }

  free (snap);
  free (now);
  dp_RateConverter_destroy (a);
  dp_RateConverter_destroy (b);
  free (in);
  free (ya);
  free (yb);
}

/* A failed rebuild changes nothing (doppler#2640, review of #2659). Fail
 * the 1st, 2nd, ... allocation set_rate makes, each on its own attempt,
 * until one attempt makes them all: every failed attempt must leave the
 * converter at its old rate with its old stages and AGC, and running on
 * bit-identical to a twin that was never asked -- the destroy-first body
 * left a stageless converter that emitted nothing. A matched converter
 * with the AGC on reaches every allocation the rebuild makes, the AGC's
 * last, so the sweep also covers an AGC that cannot be rebuilt: the whole
 * change is refused rather than the AGC dropped. */
static void
test_set_rate_rollback_on_a_failed_build (int pulse, int arms)
{
#ifndef DP_ALLOC_INJECT
  printf ("  SKIP set_rate rollback: no allocation injection on this "
          "toolchain\n");
#else
  enum
  {
    N = 256
  };
  float _Complex *in = malloc (N * sizeof (float _Complex));
  float _Complex *ya = malloc (2 * N * sizeof (float _Complex));
  float _Complex *yb = malloc (2 * N * sizeof (float _Complex));
  DP_CHECK (in && ya && yb);
  for (int k = 0; k < N; k++)
    in[k] = CMPLXF ((float)cos (0.05 * k), (float)sin (0.03 * k));
  dp_RateConverter_state_t *a = dp_RateConverter_create_matched_scaled (
      0.5, 1, pulse, 0.35, 8, 2.0, 1024, arms);
  dp_RateConverter_state_t *b = dp_RateConverter_create_matched_scaled (
      0.5, 1, pulse, 0.35, 8, 2.0, 1024, arms);
  DP_CHECK (a && b);
  if (a && b && in && ya && yb)
    {
      DP_CHECK (dp_RateConverter_enable_agc (a, 0.01, 0.05) == DP_OK);
      DP_CHECK (dp_RateConverter_enable_agc (b, 0.01, 0.05) == DP_OK);
      size_t failed = 0, k = 0;
      for (; k < 10000; k++)
        {
          (void)dp_RateConverter_execute (a, in, N, ya, 2 * N);
          (void)dp_RateConverter_execute (b, in, N, yb, 2 * N);
          int   ns         = a->n_stages;
          void *first      = a->stage_ptrs[0];
          void *agc        = a->agc;
          dp_alloc_fail_at = (long)k;
          dp_RateConverter_set_rate (a, 0.125);
          /* The counter reaches -1 only by failing the k-th allocation;
             fewer than k + 1 allocations leave it armed. */
          int fired        = dp_alloc_fail_at == -1;
          dp_alloc_fail_at = -1;
          if (!fired)
            {
              /* Every allocation succeeded: the change took. */
              DP_CHECK (dp_RateConverter_get_rate (a) == 0.125);
              break;
            }
          failed++;
          DP_CHECK (dp_RateConverter_get_rate (a) == 0.5);
          DP_CHECK (a->n_stages == ns && a->stage_ptrs[0] == first);
          DP_CHECK (a->agc == agc && a->agc != NULL);
          size_t na = dp_RateConverter_execute (a, in, N, ya, 2 * N);
          size_t nb = dp_RateConverter_execute (b, in, N, yb, 2 * N);
          DP_CHECK (na == nb && na > 0);
          DP_CHECK (memcmp (ya, yb, na * sizeof *ya) == 0);
        }
      /* Non-vacuous: several allocations were failed, and the sweep ended
         because one attempt finally built. */
      DP_CHECK (failed >= 3);
      DP_CHECK (dp_RateConverter_get_rate (a) == 0.125 && a->agc != NULL);
    }
  dp_RateConverter_destroy (a);
  dp_RateConverter_destroy (b);
  free (in);
  free (ya);
  free (yb);
#endif
}

static size_t
consumed_ctrl (dp_RateConverter_state_t *s, const float _Complex *in, size_t n,
               float _Complex *out, size_t max_out)
{
  return dp_RateConverter_execute_ctrl (s, in, n, 0.0, out, max_out);
}
/* `_consumed()` against room and memory. Sabotage: answer n_in always,
   or leave out either `s->consumed = 0`. */
#define CONSUMED_CREATE(rate) dp_RateConverter_create (rate, 0)
#define CONSUMED_FORGET(s) ((s)->buf_cap = 0)
DP_CONSUMED_TEST (test_consumed_says_what_was_lost, dp_RateConverter,
                  float _Complex, CONSUMED_CREATE, dp_RateConverter_execute,
                  consumed_ctrl, CONSUMED_FORGET, 1, 0.0625, 2.0, 0.3, 0.05,
                  0.5)

static dp_RateConverter_state_t *
twin_create (double rate, int matched)
{
  if (matched)
    return dp_RateConverter_create_matched (rate, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                            4.0, 256);
  return dp_RateConverter_create (rate, 0);
}
static size_t
twin_ctrl (dp_RateConverter_state_t *s, const float _Complex *in, size_t n,
           double ctrl, float _Complex *out, size_t max_out)
{
  return dp_RateConverter_execute_ctrl (s, in, n, ctrl, out, max_out);
}
/* `_consumed()` against a twin. Sabotage, in RateConverter_core.c: 0 for
   `owes`, or 1 for `fits`. */
DP_CONSUMED_TWIN_TEST (test_consumed_against_a_twin, dp_RateConverter,
                       float _Complex, twin_create, dp_RateConverter_execute,
                       twin_ctrl, dp_RateConverter_execute_max_out,
                       dp_RateConverter_execute_ctrl_max_out, 0.0625, 1.4,
                       0.02, 2.7)

/* `_consumed()` after any mix of calls. Sabotage: dp__resamp_owes() answers 0;
   a push does not set the count; a push without room sets 1. */
static void *
mix_create (double rate, int matched)
{
  if (matched)
    return dp_RateConverter_create_matched (rate, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                            4.0, 256);
  return dp_RateConverter_create (rate, 0);
}
static size_t
mix_call (void *s, int kind, const void *in, size_t n, double c,
          float _Complex *y, size_t room)
{
  const float _Complex *x = in;
  float _Complex dy[16], tap[2];
  uint32_t arm[16];
  double   cu[16];
  int      m[2];
  (void)dy, (void)tap, (void)arm, (void)cu, (void)m;
  switch (kind)
    {
    case 0:
      return dp_RateConverter_execute (s, x, n, y, room);
    case 1:
      return dp_RateConverter_execute_ctrl (s, x, n, c, y, room);
    case 2:
      return dp_RateConverter_execute_ctrl_push (s, *x, c, y, room);
    case 3:
      return dp_RateConverter_execute_ctrl_push_tap (s, *x, c, y, room, tap,
                                                     m);
    default:
      return dp_RateConverter_execute_ctrl_push_pair (s, *x, c, y, dy, arm, cu,
                                                      room, tap, m);
    }
}
static size_t
mix_room (void *s, int kind, size_t n, double c)
{
  if (kind == 0)
    return dp_RateConverter_execute_max_out (s, n);
  if (kind == 1)
    return dp_RateConverter_execute_ctrl_max_out (s, n, c);
  return dp_RateConverter_execute_ctrl_push_max_out (s, c);
}
static void
mix_destroy (void *s)
{
  dp_RateConverter_destroy (s);
}
static size_t
mix_consumed (const void *s)
{
  return dp_RateConverter_consumed (s);
}
static void
mix_reset (void *s)
{
  dp_RateConverter_reset (s);
}
static size_t
mix_state_bytes (const void *s)
{
  return dp_RateConverter_state_bytes (s);
}
static void
mix_get_state (const void *s, void *blob)
{
  dp_RateConverter_get_state (s, blob);
}
static int
mix_set_state (void *s, const void *blob)
{
  return dp_RateConverter_set_state (s, blob);
}
static void
test_consumed_after_any_call (void)
{
  static const dp_consumed_ops_t ops = { "dp_RateConverter",
                                         mix_create,
                                         mix_destroy,
                                         mix_call,
                                         mix_room,
                                         mix_consumed,
                                         mix_reset,
                                         mix_state_bytes,
                                         mix_get_state,
                                         mix_set_state,
                                         2,
                                         5,
                                         0,
                                         0,
                                         0.0625,
                                         1.4,
                                         0.02,
                                         2.7 };
  dp_consumed_mix_test (&ops);
}

/* One place short, where the last sample's output is the one without room:
   the steered call at 1.4 keeps it for the next call, and the CIC that ends
   1/16 drops it. With exactly enough room neither has lost anything.
   Sabotage: as above. */
static void
test_one_place_short_is_said (void)
{
  static const double rates[] = { 1.4, 0.0625 };
  static const size_t len[]   = { 1000, 1008 }; /* 1/16: to an output */
  static const size_t gives[] = { 1401, 63 };
  float _Complex     *in      = calloc (1008, sizeof *in);
  float _Complex     *y       = calloc (2000, sizeof *y);
  DP_REQUIRE_EXIT (in && y, "no memory");
  for (int k = 0; k < 2; k++)
    {
      dp_RateConverter_state_t *s = dp_RateConverter_create (rates[k], 0);
      DP_REQUIRE_EXIT (s != NULL, "rate %g", rates[k]);
      const size_t n = len[k], full = gives[k];
      DP_CHECK (consumed_ctrl (s, in, n, y, 2000) == full);
      dp_RateConverter_reset (s);
      DP_CHECK (consumed_ctrl (s, in, n, y, full - 1) == full - 1);
      DP_CHECK (dp_RateConverter_consumed (s) == 0);
      dp_RateConverter_reset (s);
      DP_CHECK (consumed_ctrl (s, in, n, y, full) == full);
      DP_CHECK (dp_RateConverter_consumed (s) == n);
      dp_RateConverter_destroy (s);
    }
  free (in);
  free (y);
}

/* bank_shape_value() read the last stage as a Resampler without asking
   whether there was one; a C caller is not bounded by num_bank_shape the way
   the generated loop is (doppler#2640). A cascade ending in an integer
   decimator has no bank, and the answer is 0. */
static void
test_bank_shape_value_without_a_bank (void)
{
  dp_RateConverter_state_t *rc = dp_RateConverter_create (0.25, 0);
  DP_CHECK (rc != NULL);
  if (!rc)
    return;
  DP_CHECK (rc->stage_types[rc->n_stages - 1] == DP_RC_STAGE_HB);
  DP_CHECK (dp_RateConverter_num_bank_shape (rc) == 0);
  DP_CHECK (dp_RateConverter_bank_shape_value (rc, 0) == 0);
  DP_CHECK (dp_RateConverter_bank_shape_value (rc, 1) == 0);
  dp_RateConverter_destroy (rc);
}

/* ------------------------------------------------------------------ */

static void
test_stage_labels (void)
{
  char buf[64];

  /* rate >= 1: Resampler */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (2.0, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strncmp (buf, "Resampler", 9) == 0);
    DP_CHECK (dp_RateConverter_stage_label (rc, 1, buf, sizeof (buf)) == 0);
    dp_RateConverter_destroy (rc);
  }

  /* rate = 1.0: Resampler(1) */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (1.0, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strncmp (buf, "Resampler", 9) == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 2 (rate = 0.5): single HalfbandDecimator */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.5, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strcmp (buf, "HalfbandDecimator") == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 4 (rate = 0.25): two HalfbandDecimator stages */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.25, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 2);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strcmp (buf, "HalfbandDecimator") == 0);
    DP_CHECK (dp_RateConverter_stage_label (rc, 1, buf, sizeof (buf)));
    DP_CHECK (strcmp (buf, "HalfbandDecimator") == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 8 (rate = 0.125): CIC(8), no comp */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.125, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strcmp (buf, "CIC(8)") == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 8, compensate=1: CIC(8)+FIR */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.125, 1);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strcmp (buf, "CIC(8)+FIR") == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 16 (rate = 1/16): CIC(16), exact power-of-2, n>=3 */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (1.0 / 16.0, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strcmp (buf, "CIC(16)") == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 12 (rate = 1/12): non-power-of-2, D >= 8.
   * Nearest power-of-2 to 12 is 16; plan: CIC(16) + Resampler. */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (1.0 / 12.0, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 2);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strncmp (buf, "CIC", 3) == 0);
    DP_CHECK (dp_RateConverter_stage_label (rc, 1, buf, sizeof (buf)));
    DP_CHECK (strncmp (buf, "Resampler", 9) == 0);
    dp_RateConverter_destroy (rc);
  }

  /* D = 3 (2 <= D < 8, non-integer): Resampler */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (1.0 / 3.0, 0);
    DP_CHECK (rc != NULL);
    DP_CHECK (rc->n_stages == 1);
    DP_CHECK (dp_RateConverter_stage_label (rc, 0, buf, sizeof (buf)));
    DP_CHECK (strncmp (buf, "Resampler", 9) == 0);
    dp_RateConverter_destroy (rc);
  }
}

/* ------------------------------------------------------------------ */

static void
test_output_length (void)
{
  enum
  {
    N_IN  = 1024,
    N_OUT = 1024
  };
  float _Complex *in  = _dc_block (N_IN);
  float _Complex *out = malloc (N_OUT * sizeof (float _Complex));
  DP_CHECK (in && out);

  /* rate = 0.5: expect exactly 512 out */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.5, 0);
    DP_CHECK (rc != NULL);
    size_t n = dp_RateConverter_execute (rc, in, N_IN, out, N_OUT);
    DP_CHECK (n == N_IN / 2);
    dp_RateConverter_destroy (rc);
  }

  /* rate = 0.25: expect exactly 256 out */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.25, 0);
    DP_CHECK (rc != NULL);
    size_t n = dp_RateConverter_execute (rc, in, N_IN, out, N_OUT);
    DP_CHECK (n == N_IN / 4);
    dp_RateConverter_destroy (rc);
  }

  /* rate = 0.125: expect exactly 128 out */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.125, 0);
    DP_CHECK (rc != NULL);
    size_t n = dp_RateConverter_execute (rc, in, N_IN, out, N_OUT);
    DP_CHECK (n == N_IN / 8);
    dp_RateConverter_destroy (rc);
  }

  free (in);
  free (out);
}

/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */

static void
test_set_rate (void)
{
  enum
  {
    N = 512
  };
  float _Complex *in  = _dc_block (N);
  float _Complex *out = malloc (N * sizeof (float _Complex));
  DP_CHECK (in && out);

  dp_RateConverter_state_t *rc = dp_RateConverter_create (0.5, 0);
  DP_CHECK (rc != NULL);

  size_t n1 = dp_RateConverter_execute (rc, in, N, out, N);
  DP_CHECK (n1 == N / 2);

  dp_RateConverter_set_rate (rc, 0.25);
  DP_CHECK (_near (dp_RateConverter_get_rate (rc), 0.25, 1e-9));

  size_t n2 = dp_RateConverter_execute (rc, in, N, out, N);
  DP_CHECK (n2 == N / 4);

  /* A rate outside dp_resamp_rate_ok() is refused, not ignored. */
  dp_RateConverter_set_rate (rc, 0.0);
  DP_CHECK (_near (dp_RateConverter_get_rate (rc), 0.25, 1e-9));

  dp_RateConverter_destroy (rc);
  free (in);
  free (out);
}

/* ------------------------------------------------------------------ */

static void
test_reset_reproducible (void)
{
  enum
  {
    N = 256
  };
  float _Complex *in   = _dc_block (N);
  float _Complex *out1 = malloc (N * sizeof (float _Complex));
  float _Complex *out2 = malloc (N * sizeof (float _Complex));
  DP_CHECK (in && out1 && out2);

  dp_RateConverter_state_t *rc = dp_RateConverter_create (0.125, 0);
  DP_CHECK (rc != NULL);

  size_t n1 = dp_RateConverter_execute (rc, in, N, out1, N);
  dp_RateConverter_reset (rc);
  size_t n2 = dp_RateConverter_execute (rc, in, N, out2, N);

  DP_CHECK (n1 == n2);
  if (n1 == n2 && n1 > 0)
    DP_CHECK (memcmp (out1, out2, n1 * sizeof (float _Complex)) == 0);

  dp_RateConverter_destroy (rc);
  free (in);
  free (out1);
  free (out2);
}

/* ------------------------------------------------------------------ */

/* ── How the input is cut into calls does not matter (dp_chunk_inv.h) ─────
 *
 * One case for each kind of stage, alone and in a cascade, plain and matched,
 * below and above rate 1. The stages are named and checked, so a change of
 * plan that leaves a kind out fails here. Every call gets exactly the room
 * dp_RateConverter_execute_max_out() asks for: a size call that is short
 * loses samples in the long calls and not in the short ones. The input is
 * long enough that rate 1.711 owes more than 65,536 samples in one call. */
typedef struct
{
  double      rate;
  int         compensate;
  int         pulse;
  const char *stages;
} ci_rc_case_t;

static void *
ci_rc_create (void *arg)
{
  const ci_rc_case_t *c = arg;
  if (c->pulse == DP_RC_PULSE_NONE)
    return dp_RateConverter_create (c->rate, c->compensate);
  return dp_RateConverter_create_matched (c->rate, c->compensate, c->pulse,
                                          0.35, 8, 4.0, 64);
}

static void
ci_rc_destroy (void *o)
{
  dp_RateConverter_destroy (o);
}

static size_t
ci_rc_execute (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  const size_t room = dp_RateConverter_execute_max_out (o, n);
  return dp_RateConverter_execute (o, in, n, out,
                                   room < out_cap ? room : out_cap);
}

static int
test_chunk_invariance (void)
{
  static const ci_rc_case_t cases[] = {
    { 0.5, 0, DP_RC_PULSE_NONE, "HalfbandDecimator" },
    { 0.25, 0, DP_RC_PULSE_NONE, "HalfbandDecimator HalfbandDecimator" },
    { 0.125, 0, DP_RC_PULSE_NONE, "CIC(8)" },
    { 0.125, 1, DP_RC_PULSE_NONE, "CIC(8)+FIR" },
    { 0.1, 0, DP_RC_PULSE_NONE, "CIC(8) Resampler(0.8)" },
    { 0.1, 1, DP_RC_PULSE_NONE, "CIC(8)+FIR Resampler(0.8)" },
    { 0.37, 0, DP_RC_PULSE_NONE, "Resampler(0.37)" },
    { 0.9, 0, DP_RC_PULSE_NONE, "Resampler(0.9)" },
    { 1.0, 0, DP_RC_PULSE_NONE, "Resampler(1)" },
    { 1.711, 0, DP_RC_PULSE_NONE, "Resampler(1.711)" },
    { 4.0, 0, DP_RC_PULSE_NONE, "Resampler(4)" },
    { 0.5, 1, DP_RC_PULSE_IANDD, "HalfbandDecimator Resampler(1,iandd)" },
    { 0.1, 1, DP_RC_PULSE_RRC, "CIC(8) Resampler(0.8,rrc)" },
    { 0.37, 1, DP_RC_PULSE_IANDD, "Resampler(0.37,iandd)" },
    { 1.711, 1, DP_RC_PULSE_RRC, "Resampler(1.711,rrc)" },
  };
  enum
  {
    L = 40000
  };
  float _Complex *in = dp_mallocn (L, sizeof *in);
  DP_REQUIRE (in != NULL);
  uint32_t rng = 0x2660u;
  for (size_t i = 0; i < L; i++)
    in[i] = dp_cgauss (&rng);
  for (size_t k = 0; k < sizeof cases / sizeof *cases; k++)
    {
      dp_RateConverter_state_t *rc = ci_rc_create ((void *)&cases[k]);
      DP_REQUIRE (rc != NULL);
      char   plan[256] = "", one[64];
      size_t at        = 0;
      for (size_t i = 0; dp_RateConverter_stage_label (rc, i, one, sizeof one);
           i++)
        at += (size_t)snprintf (plan + at, sizeof plan - at, "%s%s",
                                i ? " " : "", one);
      if (strcmp (plan, cases[k].stages) != 0)
        {
          printf ("rate %g plans \"%s\", not \"%s\"\n", cases[k].rate, plan,
                  cases[k].stages);
          DP_CHECK (0);
        }
      dp_ci_spec_t spec = {
        .name     = plan,
        .create   = ci_rc_create,
        .destroy  = ci_rc_destroy,
        .process  = ci_rc_execute,
        .arg      = (void *)&cases[k],
        .in_size  = sizeof (float _Complex),
        .out_size = sizeof (float _Complex),
        .out_cap  = dp_RateConverter_execute_max_out (rc, L) + 64,
      };
      dp_RateConverter_destroy (rc);
      DP_CHECK (dp_chunk_invariance (&spec, in, L) == 0);
    }
  free (in);
  return 0;
}

/* ------------------------------------------------------------------ */

static int
test_execute_max_out (void)
{
  /* Every kind of plan, plain and matched, below and above rate 1. Just over
     1/5, a matched 1,001 from a fresh converter needs one place more than the
     plain path does: the two step their phase by different words there. */
  static const double rates[]
      = { 1.0 / 8192, 1.0 / 200, 0.1, 0.125, 0.2 + 1e-12, 0.25, 0.37,
          0.5,        0.9,       1.0, 1.3,   1.711,       2.0,  4.0 };
  enum
  {
    LONG = 200000
  };
  for (size_t k = 0; k < sizeof rates / sizeof *rates; k++)
    for (int pulse = 0; pulse < 3; pulse++)
      {
        static const int kind[]
            = { DP_RC_PULSE_NONE, DP_RC_PULSE_RRC, DP_RC_PULSE_IANDD };
        dp_RateConverter_state_t *a, *b;
        if (pulse)
          {
            a = dp_RateConverter_create_matched (rates[k], 1, kind[pulse],
                                                 0.35, 8, 4.0, 64);
            b = dp_RateConverter_create_matched (rates[k], 1, kind[pulse],
                                                 0.35, 8, 4.0, 64);
          }
        else
          {
            a = dp_RateConverter_create (rates[k], 1);
            b = dp_RateConverter_create (rates[k], 1);
          }
        DP_REQUIRE (a && b);
        DP_CHECK (dp_RateConverter_execute_max_out (a, 0) == 0);
        /* sized before the first block, for the longest */
        const size_t    cap  = dp_RateConverter_execute_max_out (a, LONG);
        const size_t    room = cap + 64;
        float _Complex *in   = dp_mallocn (LONG, sizeof *in);
        float _Complex *ya   = dp_mallocn (cap + 1, sizeof *ya);
        float _Complex *yb   = dp_mallocn (room, sizeof *yb);
        DP_REQUIRE (in && ya && yb);
        for (size_t i = 0; i < LONG; i++)
          in[i] = CMPLXF ((float)cos (0.013 * (double)i),
                          (float)sin (0.0071 * (double)i));
        static const size_t n[]
            = { 1001, LONG, 1, 0, 1, 2, 3, 7, 64, LONG - 1, LONG, LONG };
        size_t most = 0;
        for (size_t j = 0; j < sizeof n / sizeof *n; j++)
          {
            /* the block's own size, never more than the longest one's */
            const size_t c = dp_RateConverter_execute_max_out (a, n[j]);
            DP_CHECK (c <= cap);
            const size_t ga = dp_RateConverter_execute (a, in, n[j], ya, c);
            const size_t gb = dp_RateConverter_execute (b, in, n[j], yb, room);
            DP_CHECK (ga == gb);
            DP_CHECK (memcmp (ya, yb, (ga < gb ? ga : gb) * sizeof *ya) == 0);
            if (n[j] == LONG && gb > most)
              most = gb;
          }
        /* A count, not a guess: two over at most. A matched terminal stage
           below rate 1 is bounded by its input instead. */
        if (!pulse || rates[k] >= 1.0)
          DP_CHECK (cap <= most + 2);
        else
          DP_CHECK (cap <= LONG);
        free (in);
        free (ya);
        free (yb);
        dp_RateConverter_destroy (a);
        dp_RateConverter_destroy (b);
      }

  /* It follows the rate. */
  dp_RateConverter_state_t *rc = dp_RateConverter_create (2.0, 0);
  DP_REQUIRE (rc != NULL);
  DP_CHECK (dp_RateConverter_execute_max_out (rc, 1000) == 2000);
  dp_RateConverter_set_rate (rc, 4.0);
  DP_CHECK (dp_RateConverter_execute_max_out (rc, 1000) == 4000);
  dp_RateConverter_destroy (rc);

  /* A push whose room ran out took its sample ahead: the next block still
     owes that sample's output, and there is room for it. */
  dp_RateConverter_state_t *p[2];
  float _Complex y[2][64];
  static const float _Complex x[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
  size_t got[2];
  for (int i = 0; i < 2; i++)
    {
      p[i] = dp_RateConverter_create_matched (4.0, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                              4.0, 64);
      DP_REQUIRE (p[i] != NULL);
      DP_CHECK (dp_RateConverter_execute_ctrl_push (p[i], 1.0f, 0.0, y[i], 1)
                == 1);
      const size_t cap = i ? 64 : dp_RateConverter_execute_max_out (p[i], 4);
      DP_REQUIRE (cap <= 64);
      got[i] = dp_RateConverter_execute (p[i], x, 4, y[i], cap);
    }
  DP_CHECK (got[0] == got[1] && got[0] > 16);
  /* and every input went in: the next output is the same */
  for (int i = 0; i < 2; i++)
    {
      got[i] = dp_RateConverter_execute (p[i], x, 4, y[i], 64);
      dp_RateConverter_destroy (p[i]);
    }
  DP_CHECK (got[0] == got[1]);
  DP_CHECK (memcmp (y[0], y[1], got[0] * sizeof y[0][0]) == 0);
  return 0;
}

/* ------------------------------------------------------------------ */
/* test_convert: one-shot matches create+execute+destroy.             */
/* ------------------------------------------------------------------ */
static void
test_convert (void)
{
  printf ("\n-- dp_RateConverter_convert --\n");

  const size_t N_IN  = 256;
  const size_t N_OUT = 256; /* rate=1.0 → same length */
  float _Complex in[256], ref[256], out[256];
  for (size_t i = 0; i < N_IN; i++)
    in[i] = 1.0f + 0.0f * _Complex_I;

  /* Reference: stateful path */
  dp_RateConverter_state_t *rc = dp_RateConverter_create (1.0, 0);
  DP_CHECK (rc != NULL);
  size_t n_ref = dp_RateConverter_execute (rc, in, N_IN, ref, N_OUT);
  dp_RateConverter_destroy (rc);

  /* One-shot */
  size_t n_out = dp_RateConverter_convert (1.0, 0, in, N_IN, out, N_OUT);
  DP_CHECK (n_out == n_ref);
  DP_CHECK (memcmp (ref, out, n_ref * sizeof *ref) == 0);

  /* Decimation: rate=0.5 → n_out ≈ n_in/2 */
  float _Complex dec_in[256], dec_out[256];
  for (size_t i = 0; i < 256; i++)
    dec_in[i] = 1.0f + 0.0f * _Complex_I;
  size_t n_dec = dp_RateConverter_convert (0.5, 0, dec_in, 256, dec_out, 256);
  DP_CHECK (n_dec == 128);
}

/* ------------------------------------------------------------------ */
/* test_state_roundtrip: serialize mid-stream, restore into a fresh */
/* converter, resume bit-for-bit; a clobbered envelope rejects. */
/* ------------------------------------------------------------------ */
static void
test_state_roundtrip (void)
{
  enum
  {
    L   = 1024,
    CUT = 401,
    CAP = 1024
  };
  float _Complex *in   = malloc (L * sizeof (float _Complex));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  DP_CHECK (in && outA && outB);
  for (size_t i = 0; i < L; i++)
    in[i] = (float)cos (0.03 * (double)i) + I * (float)sin (0.03 * (double)i);

  dp_RateConverter_state_t *ra = dp_RateConverter_create (0.5, 0);
  size_t nA = dp_RateConverter_execute (ra, in, L, outA, CAP);
  dp_RateConverter_destroy (ra);

  dp_RateConverter_state_t *r1 = dp_RateConverter_create (0.5, 0);
  size_t nB   = dp_RateConverter_execute (r1, in, CUT, outB, CAP);
  size_t sb   = dp_RateConverter_state_bytes (r1);
  void  *blob = malloc (sb);
  dp_RateConverter_get_state (r1, blob);
  dp_RateConverter_destroy (r1);

  dp_RateConverter_state_t *r2 = dp_RateConverter_create (0.5, 0);
  DP_CHECK (dp_RateConverter_set_state (r2, blob) == DP_OK);
  ((char *)blob)[0] ^= (char)0xFF; /* clobber envelope -> reject */
  DP_CHECK (dp_RateConverter_set_state (r2, blob) == DP_ERR_INVALID);
  ((char *)blob)[0] ^= (char)0xFF;
  nB += dp_RateConverter_execute (r2, in + CUT, L - CUT, outB + nB, CAP - nB);
  dp_RateConverter_destroy (r2);
  free (blob);

  DP_CHECK (nA == nB);
  for (size_t i = 0; i < nA && i < nB; i++)
    DP_CHECK (crealf (outA[i]) == crealf (outB[i])
              && cimagf (outA[i]) == cimagf (outB[i]));

  free (in);
  free (outA);
  free (outB);
}

/* A blob restores only into a converter at the rate that wrote it
 * (doppler#2642). 1/64 and 1/128 build chains that differ only in the CIC's
 * R, so their blobs are the same size and the envelope passes; the CIC child
 * restores the R its sub-blob carries, so before the rate became a reject key
 * a 1/64 blob ran a 1/64 chain inside a converter reporting 1/128 (64
 * outputs per 4096 inputs against a fresh 1/128's 32). The refusal leaves
 * the target byte-identical, and the same-rate restore is the control. */
static void
test_cross_rate_restore_is_refused (void)
{
  static const double pairs[][2] = {
    { 1.0 / 64, 1.0 / 128 },
    { 1.0 / 128, 1.0 / 64 },
    { 1.0 / 32, 1.0 / 64 },
  };
  for (size_t k = 0; k < sizeof pairs / sizeof pairs[0]; k++)
    {
      dp_RateConverter_state_t *src = dp_RateConverter_create (pairs[k][0], 0);
      dp_RateConverter_state_t *dst = dp_RateConverter_create (pairs[k][1], 0);
      DP_CHECK (src && dst);
      if (!src || !dst)
        {
          dp_RateConverter_destroy (src);
          dp_RateConverter_destroy (dst);
          continue;
        }
      size_t sb = dp_RateConverter_state_bytes (src);
      /* Non-vacuous: the size check alone does not tell these apart. */
      DP_CHECK (sb == dp_RateConverter_state_bytes (dst));
      unsigned char *blob   = malloc (sb);
      unsigned char *before = malloc (sb);
      unsigned char *after  = malloc (sb);
      DP_CHECK (blob && before && after);
      if (blob && before && after)
        {
          dp_RateConverter_get_state (src, blob);
          dp_RateConverter_get_state (dst, before);
          DP_CHECK (dp_RateConverter_set_state (dst, blob) == DP_ERR_INVALID);
          dp_RateConverter_get_state (dst, after);
          DP_CHECK (memcmp (before, after, sb) == 0);
          DP_CHECK (dp_RateConverter_get_rate (dst) == pairs[k][1]);
          /* Control: the blob restores at its own rate. */
          dp_RateConverter_state_t *same
              = dp_RateConverter_create (pairs[k][0], 0);
          DP_CHECK (same && dp_RateConverter_set_state (same, blob) == DP_OK);
          dp_RateConverter_destroy (same);
        }
      free (blob);
      free (before);
      free (after);
      dp_RateConverter_destroy (src);
      dp_RateConverter_destroy (dst);
    }
}

/* A stage that refuses its part of the blob is reported (doppler#2104).
 * set_state discarded every stage's return, so a refused stage reported a
 * restore. Each stage's part is found by its own envelope magic, and the
 * `nth` occurrence (0 = first, -1 = last) is clobbered: set_state must say
 * DP_ERR_INVALID. The unclobbered blob is accepted, the control. Returns 1
 * on success. */
static int
stage_refusal_is_returned (double rate, int compensate, uint32_t magic,
                           int nth)
{
  dp_RateConverter_state_t *s    = dp_RateConverter_create (rate, compensate);
  const size_t              cb   = s ? dp_RateConverter_state_bytes (s) : 0;
  unsigned char            *blob = malloc (cb ? cb : 1);
  int                       ok   = s && blob;
  if (ok)
    {
      dp_RateConverter_get_state (s, blob);
      ok = dp_RateConverter_set_state (s, blob) == DP_OK;
      /* The stage parts start after the RateConverter's own envelope. */
      size_t at = 0, found = 0;
      for (size_t i = sizeof (dp_state_hdr_t); i + 4 <= cb; i++)
        if (memcmp (blob + i, &magic, sizeof magic) == 0)
          {
            if (nth < 0 || found == (size_t)nth)
              at = i;
            found++;
          }
      ok = ok && at > 0;
      if (ok)
        {
          blob[at] ^= 0xFFu;
          ok = dp_RateConverter_set_state (s, blob) == DP_ERR_INVALID;
        }
      if (!ok)
        DP_TEST_ERR ("  rate %g: a refused stage part was not reported\n",
                     rate);
    }
  free (blob);
  dp_RateConverter_destroy (s);
  return ok;
}

/* ------------------------------------------------------------------ */

/* execute_ctrl forwards a scalar rate deviation to the terminal resamp stage:
 * ctrl == 0 reproduces execute() bit-for-bit; ctrl != 0 changes the output
 * (the steered accumulator crosses at different times); and a cascade with no
 * terminal resamp stage falls through to execute() with ctrl ignored. */
static void
test_execute_ctrl (void)
{
  enum
  {
    N   = 4096,
    CAP = 8192
  };
  float _Complex *in = malloc (N * sizeof (float _Complex));
  float _Complex *o0 = malloc (CAP * sizeof (float _Complex));
  float _Complex *oc = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < (size_t)N; i++)
    {
      double ph = 2.0 * M_PI * 0.02 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }

  /* NB: for decimation dp_resamp_execute uses the transposed-form polyphase
   * path while the ctrl port uses the unified accumulator (a different
   * algorithm), so execute_ctrl(ctrl=0) != execute() by construction — we
   * assert the ctrl port's own invariants (reproducible + a non-zero deviation
   * steers). */

  /* rate 0.8 → a single Resampler stage. */
  {
    dp_RateConverter_state_t *a = dp_RateConverter_create (0.8, 0);
    dp_RateConverter_state_t *b = dp_RateConverter_create (0.8, 0);
    DP_CHECK (a && b && a->stage_types[a->n_stages - 1] == DP_RC_STAGE_RESAMP);
    size_t n0 = dp_RateConverter_execute_ctrl (a, in, N, 0.0, o0, CAP);
    size_t nr = dp_RateConverter_execute_ctrl (b, in, N, 0.0, oc, CAP);
    DP_CHECK (n0 == nr); /* deterministic */
    int repro = (n0 == nr);
    for (size_t i = 0; i < n0 && i < nr; i++)
      if (o0[i] != oc[i])
        repro = 0;
    DP_CHECK (repro);
    for (size_t i = 0; i < n0; i++)
      DP_CHECK (isfinite (crealf (o0[i])) && isfinite (cimagf (o0[i])));
    dp_RateConverter_destroy (b);
    b            = dp_RateConverter_create (0.8, 0);
    size_t nc    = dp_RateConverter_execute_ctrl (b, in, N, 0.05, oc, CAP);
    int    moved = (nc != n0);
    for (size_t i = 0; i < n0 && i < nc && !moved; i++)
      if (o0[i] != oc[i])
        moved = 1;
    DP_CHECK (moved); /* a non-zero deviation actually steers the stage */
    dp_RateConverter_destroy (a);
    dp_RateConverter_destroy (b);
  }

  /* rate 0.1 → CIC + Resampler cascade: ctrl steers the terminal stage. */
  {
    dp_RateConverter_state_t *a = dp_RateConverter_create (0.1, 0);
    dp_RateConverter_state_t *b = dp_RateConverter_create (0.1, 0);
    DP_CHECK (a && b && a->n_stages >= 2
              && a->stage_types[a->n_stages - 1] == DP_RC_STAGE_RESAMP);
    size_t n0    = dp_RateConverter_execute_ctrl (a, in, N, 0.0, o0, CAP);
    size_t nc    = dp_RateConverter_execute_ctrl (b, in, N, 0.05, oc, CAP);
    int    moved = (nc != n0);
    for (size_t i = 0; i < n0 && i < nc && !moved; i++)
      if (o0[i] != oc[i])
        moved = 1;
    DP_CHECK (moved);
    for (size_t i = 0; i < n0; i++)
      DP_CHECK (isfinite (crealf (o0[i])) && isfinite (cimagf (o0[i])));
    dp_RateConverter_destroy (a);
    dp_RateConverter_destroy (b);
  }

  /* rate 0.5 → HalfbandDecimator only (no resamp stage): execute_ctrl falls
   * through to execute, ctrl ignored. */
  {
    dp_RateConverter_state_t *a = dp_RateConverter_create (0.5, 0);
    dp_RateConverter_state_t *b = dp_RateConverter_create (0.5, 0);
    DP_CHECK (a && b && a->stage_types[a->n_stages - 1] != DP_RC_STAGE_RESAMP);
    size_t na   = dp_RateConverter_execute (a, in, N, o0, CAP);
    size_t nb   = dp_RateConverter_execute_ctrl (b, in, N, 0.05, oc, CAP);
    int    same = (na == nb);
    for (size_t i = 0; i < na && i < nb; i++)
      if (o0[i] != oc[i])
        same = 0;
    DP_CHECK (same); /* no fractional stage → ctrl has no effect */
    dp_RateConverter_destroy (a);
    dp_RateConverter_destroy (b);
  }

  free (in);
  free (o0);
  free (oc);
}

/* ------------------------------------------------------------------ */
/* Matched-filter terminal bank                                        */
/* ------------------------------------------------------------------ */

#define _MF_BETA 0.35
#define _MF_SPAN 8
#define _MF_NSYM 500
/* Transmitted symbol amplitude: what a unity-gain matched cascade returns. */
#define _MF_TX_AMP 0.25

/* Deterministic +-1 BPSK. */
static int
_mf_bit (int k)
{
  unsigned x = (unsigned)k * 1103515245u + 12345u;
  return ((x >> 16) & 1) ? 1 : -1;
}

/* Analytic RRC-shaped BPSK at `sps' samples/symbol, timing phase `phi'
 * symbols.  Amplitude is kept well inside cic_core's Q15 full scale: a CIC
 * stage quantizes at its boundary, so overdriving it clips and the measured
 * EVM collapses for reasons unrelated to the matched filter. */
static float _Complex *
_mf_tx_beta (double sps, double beta, double phi, size_t *n_out)
{
  size_t          n = (size_t)(_MF_NSYM * sps) + 64;
  float _Complex *x = calloc (n, sizeof *x);
  if (!x)
    return NULL;
  for (size_t i = 0; i < n; i++)
    {
      double a = 0.0;
      for (int k = 0; k < _MF_NSYM; k++)
        {
          double t = ((double)i - (k + _MF_SPAN) * sps) / sps - phi;
          if (fabs (t) > _MF_SPAN)
            continue;
          a += _mf_bit (k) * dp_wfm_rrc_h (t, beta);
        }
      x[i] = (float)(_MF_TX_AMP * a);
    }
  *n_out = n;
  return x;
}

static float _Complex *
_mf_tx (double sps, double phi, size_t *n_out)
{
  return _mf_tx_beta (sps, _MF_BETA, phi, n_out);
}

/* Best EVM over strobe alignment: open loop, the cascade's own strobe phase
 * is arbitrary, so the minimum isolates the filter from the timing loop that
 * does not exist yet (that is Layer 2's job). */
static double
_mf_evm (const float _Complex *y, size_t ny)
{
  double best = 1e9;
  for (int par = 0; par < 2; par++)
    for (int lag = 0; lag < 140; lag++)
      {
        double num = 0.0;
        int    cnt = 0;
        for (int k = 40; k < _MF_NSYM - 40; k++)
          {
            size_t i = (size_t)(lag + par + 2 * k);
            if (i >= ny)
              break;
            num += _mf_bit (k) * creal (y[i]);
            cnt++;
          }
        if (cnt < 100)
          continue;
        double g = num / cnt, e = 0.0, p = 0.0;
        for (int k = 40; k < _MF_NSYM - 40; k++)
          {
            size_t i = (size_t)(lag + par + 2 * k);
            if (i >= ny)
              break;
            double d = creal (y[i]) - g * _mf_bit (k);
            e += d * d + cimag (y[i]) * cimag (y[i]);
            p += g * g;
          }
        double v = sqrt (e / p);
        if (v < best)
          best = v;
      }
  return best;
}

/* Min EVM in dB over a sweep of transmit timing phases. */
static double
_mf_best_evm_db (double sps, int compensate)
{
  double best = 1e9;
  for (int j = 0; j < 16; j++)
    {
      size_t          n = 0;
      float _Complex *x = _mf_tx (sps, j / 16.0, &n);
      float _Complex *y = calloc (n, sizeof *y);
      if (!x || !y)
        {
          free (x);
          free (y);
          return 0.0;
        }
      dp_RateConverter_state_t *rc = dp_RateConverter_create_matched (
          2.0 / sps, compensate, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0,
          1024);
      DP_CHECK (rc != NULL);
      if (rc)
        {
          size_t ny = dp_RateConverter_execute (rc, x, n, y, n);
          double e  = _mf_evm (y, ny);
          if (e < best)
            best = e;
          dp_RateConverter_destroy (rc);
        }
      free (x);
      free (y);
    }
  return 20.0 * log10 (best);
}

static size_t
_mf_terminal_taps (const dp_RateConverter_state_t *s)
{
  return dp_resamp_get_num_taps (
      (const dp_resamp_state_t *)s->stage_ptrs[s->n_stages - 1]);
}

static void
test_matched_invalid_params (void)
{
  /* rate, beta, span, pulse_sps, num_phases and the pulse tag are all
     rejected rather than silently coerced. */
  DP_CHECK (dp_RateConverter_create_matched (0.0, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                             2.0, 1024)
            == NULL);
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 1.5, 8,
                                             2.0, 1024)
            == NULL);
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, -0.1, 8,
                                             2.0, 1024)
            == NULL);
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35, 0,
                                             2.0, 1024)
            == NULL);
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                             0.0, 1024)
            == NULL);
  /* num_phases must be a power of two >= 2 (the arm index is a bit field). */
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                             2.0, 1000)
            == NULL);
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                             2.0, 1)
            == NULL);
  /* DP_RC_PULSE_NONE is not a matched filter — use dp_RateConverter_create().
   */
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_NONE, 0.35, 8,
                                             2.0, 1024)
            == NULL);
  /* NaN must be rejected, not accepted by a comparison that is false. */
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, NAN, 8,
                                             2.0, 1024)
            == NULL);
}

/* num_phases past DP_RESAMP_MAX_PHASES (2^32) is refused at the top of
   create_matched, before the terminal stage's num_phases x ntaps bank is
   built: dp_resamp_create_custom() would refuse it too, but only after that
   bank existed. 2^33 is the first power of two past the cap. Sabotage, red
   under make test-asan: drop the cap from create_matched, and the bank
   build asks ASan for 2^33 x ntaps floats and aborts (a plain build's
   calloc refuses that and returns NULL for that other reason). */
static int
test_matched_num_phases_cap_refused_before_the_bank (void)
{
#if SIZE_MAX > UINT32_MAX
  const size_t over = (size_t)1 << 33;
  DP_REQUIRE ((over & (over - 1u)) == 0u);
  DP_REQUIRE ((uint64_t)over > DP_RESAMP_MAX_PHASES);
  dp_RateConverter_state_t *ok = dp_RateConverter_create_matched (
      0.5, 0, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_REQUIRE (ok != NULL);
  dp_RateConverter_destroy (ok);
  DP_CHECK (dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35, 8,
                                             2.0, over)
            == NULL);
#endif
  return 1;
}

static void
test_matched_always_has_terminal_stage (void)
{
  /* The whole point: the plain planner drops the fractional stage whenever
     the integer stages already land the rate, leaving nothing for a timing
     loop to steer.  A pulse forces it to exist — at rate 1.0 if need be. */
  const double sps[] = { 4.0, 8.0, 16.0, 17.333333333, 64.0, 256.0 };
  char         buf[64];
  for (size_t i = 0; i < sizeof sps / sizeof sps[0]; i++)
    {
      dp_RateConverter_state_t *m = dp_RateConverter_create_matched (
          2.0 / sps[i], 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
      DP_CHECK (m != NULL);
      if (!m)
        continue;
      DP_CHECK (m->stage_types[m->n_stages - 1] == DP_RC_STAGE_RESAMP);
      /* The label names the pulse, so a caller can see the matched filter is
         IN the cascade rather than a stage still to be appended. */
      DP_CHECK (
          dp_RateConverter_stage_label (m, m->n_stages - 1, buf, sizeof buf));
      DP_CHECK (strstr (buf, "rrc") != NULL);
      dp_RateConverter_destroy (m);
    }

  /* rate = 2/64 is the case that motivated the rule: exactly CIC(32) before,
     CIC(32) + a steerable Resampler(1.0) now. */
  dp_RateConverter_state_t *p = dp_RateConverter_create (2.0 / 64.0, 0);
  dp_RateConverter_state_t *m = dp_RateConverter_create_matched (
      2.0 / 64.0, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (p && m);
  if (p && m)
    {
      DP_CHECK (p->n_stages == 1 && p->stage_types[0] == DP_RC_STAGE_CIC);
      DP_CHECK (m->n_stages == 2 && m->stage_types[1] == DP_RC_STAGE_RESAMP);
      DP_CHECK (
          _near (dp_resamp_get_rate ((dp_resamp_state_t *)m->stage_ptrs[1]),
                 1.0, 1e-12));
    }
  dp_RateConverter_destroy (p);
  dp_RateConverter_destroy (m);
}

static void
test_matched_bank_is_constant_in_input_rate (void)
{
  /* Sizing the bank by the POST-decimation rate is what makes this usable:
     matched-filtering at the input rate costs taps proportional to the input
     samples per symbol (thousands at sps=256).  Here the integer stages have
     already done the bulk decimation, so the tap count barely moves. */
  size_t                    t4 = 0, t256 = 0;
  dp_RateConverter_state_t *a = dp_RateConverter_create_matched (
      2.0 / 4.0, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  dp_RateConverter_state_t *b = dp_RateConverter_create_matched (
      2.0 / 256.0, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (a && b);
  if (a && b)
    {
      t4   = _mf_terminal_taps (a);
      t256 = _mf_terminal_taps (b);
      /* A 64x span of input rates, and the bank does not grow. */
      DP_CHECK (t4 == t256);
      /* ~2*span*pulse_sps taps, not ~2*span*sps. */
      DP_CHECK (t256 < 4 * _MF_SPAN * 2 + 8);
    }
  dp_RateConverter_destroy (a);
  dp_RateConverter_destroy (b);

  /* The rectangle is one symbol wide whatever span says, so it is smaller
     still. */
  dp_RateConverter_state_t *r = dp_RateConverter_create_matched (
      2.0 / 17.333333333, 0, DP_RC_PULSE_IANDD, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (r != NULL);
  if (r)
    {
      DP_CHECK (_mf_terminal_taps (r) < t256);
      dp_RateConverter_destroy (r);
    }
}

static void
test_matched_droop_folds_into_bank (void)
{
  dp_RateConverter_state_t *off = dp_RateConverter_create_matched (
      2.0 / 17.333333333, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  dp_RateConverter_state_t *on = dp_RateConverter_create_matched (
      2.0 / 17.333333333, 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (off && on);
  if (off && on)
    {
      char buf[64];
      /* Same stage count, same shape — compensation costs taps, not a pass
         over the data.  A separate comp FIR would have made this "CIC(8)+FIR".
       */
      DP_CHECK (off->n_stages == on->n_stages);
      DP_CHECK (dp_RateConverter_stage_label (on, 0, buf, sizeof buf));
      DP_CHECK (strstr (buf, "FIR") == NULL);
      /* The fold is a per-arm convolution with the 7-tap compensator. */
      DP_CHECK (_mf_terminal_taps (on) == _mf_terminal_taps (off) + 6);
    }
  dp_RateConverter_destroy (off);
  dp_RateConverter_destroy (on);

  /* And it works: on a CIC cascade the fold is worth ~28 dB of EVM, which is
     why `compensate` is effectively mandatory on this path. */
  double no_comp = _mf_best_evm_db (17.333333333, 0);
  double comp    = _mf_best_evm_db (17.333333333, 1);
  DP_CHECK (comp < -45.0);
  DP_CHECK (comp < no_comp - 20.0);
  if (!(comp < -45.0) || !(comp < no_comp - 20.0))
    DP_TEST_ERR ("  droop fold: comp=%.1f dB  no_comp=%.1f dB\n", comp,
                 no_comp);
}

/* ------------------------------------------------------------------ */
/* Unity gain — the cascade must remove every gain it introduces, and  */
/* must be able to SAY what it introduced without being measured.      */
/* ------------------------------------------------------------------ */

/* The cascade's realised gain, end to end, from a complex tone at 1/512 of
 * the output rate — the mean |.| of a pure complex tone IS its amplitude, so
 * no phase reference is needed.
 *
 * A tone rather than DC, and the mutation test is why: a CIC's DC output is
 * insensitive to its own normalisation shift, because the offset-binary
 * conversion removes a bias derived from that same shift. Halving the shift
 * doubles the filter's gain on everything that matters and leaves a DC probe
 * reading exactly 1.000 — measured. At 1/512 the droop is below 1e-4, so the
 * tone reads the same as DC on a healthy cascade (verified at every rate
 * here) while still seeing a scaling error DC cannot. */
static double
_gain_measured (double rate, int compensate)
{
  enum
  {
    N_IN = 32768
  };
  dp_RateConverter_state_t *rc = dp_RateConverter_create (rate, compensate);
  if (!rc)
    return 0.0 / 0.0;
  size_t          cap = (size_t)(N_IN * (rate > 1.0 ? rate : 1.0)) + 64;
  float _Complex *in  = malloc (N_IN * sizeof *in);
  float _Complex *out = malloc (cap * sizeof *out);
  double          g   = 0.0 / 0.0;
  if (in && out)
    {
      double f = rate / 512.0;
      for (size_t i = 0; i < N_IN; i++)
        in[i] = (float _Complex)cexp (I * 2.0 * M_PI * f * (double)i);
      dp_RateConverter_execute (rc, in, N_IN, out, cap);
      size_t n = dp_RateConverter_execute (rc, in, N_IN, out, cap);
      if (n)
        {
          double s    = 0.0;
          size_t skip = n / 8; /* drop the block edge */
          for (size_t i = skip; i < n; i++)
            s += cabs (out[i]);
          g = (n > skip) ? s / (double)(n - skip) : 0.0 / 0.0;
        }
    }
  free (in);
  free (out);
  dp_RateConverter_destroy (rc);
  return g;
}

static void
test_plain_cascade_is_unity_gain (void)
{
  /* A rate conversion that changes the signal LEVEL is a defect: every
     stage here is normalised (halfband 2*sum(h)+0.5, CIC's R^N removed by
     its shift, the resampler's arm sum), so their product is one at every
     rate the planner can produce.
       Bounds are the bank designs', not arbitrary: a 60 dB Kaiser has ~1e-3
     of passband ripple, and the realised numbers sit at 5.9e-4 (calculated)
     and 3.4e-4 (calculated vs measured), so 2e-3 and 1e-3 keep ~3x margin
     over the design and would still catch any real normalisation error.
       This replaces a +-15% DC check that covered only compensate=0 and
     would have passed a cascade with 7 dB of invented gain. */
  static const double rates[] = {
    2.0,
    1.5,
    1.0,
    0.5,
    0.25,
    1.0 / 3.0,
    0.4,
    0.125,
    1.0 / 12.0,
    1.0 / 32.0,
    2.0 / 17.333333333,
    2.0 / 64.0,
  };
  for (size_t r = 0; r < sizeof rates / sizeof *rates; r++)
    for (int comp = 0; comp < 2; comp++)
      {
        dp_RateConverter_state_t *rc
            = dp_RateConverter_create (rates[r], comp);
        DP_CHECK (rc != NULL);
        if (!rc)
          continue;
        double calc = dp_RateConverter_gain (rc);
        double meas = _gain_measured (rates[r], comp);
        dp_RateConverter_destroy (rc);

        int ok = fabs (calc - 1.0) < 2e-3 && fabs (meas - calc) < 1e-3;
        DP_CHECK (ok);
        if (!ok)
          DP_TEST_ERR ("  gain rate=%.6g comp=%d: calculated %.6f, measured "
                       "%.6f\n",
                       rates[r], comp, calc, meas);
      }
}

/* Best |LS gain| of y against the known symbols, over strobe alignment —
 * the very quantity _mf_evm() forms and then divides out, which is why no
 * EVM assertion here can see a gain error. */
/* Correlate the recovered stream against the transmitted bits from symbol
 * `first' on. `first' matters once an AGC is in the cascade: a converter
 * starts from silence, so the opening symbols carry the signal-off-to-on
 * transient and the loop walking out of whatever the seed measured there.
 * That transient is real and is not gated away, so a gate that wants the
 * SETTLED gain has to say where settled begins. */
static double
_mf_gain_from (const float _Complex *y, size_t ny, int first)
{
  double best = 0.0;
  for (int par = 0; par < 2; par++)
    for (int lag = 0; lag < 140; lag++)
      {
        double num = 0.0;
        int    cnt = 0;
        for (int k = first; k < _MF_NSYM - 40; k++)
          {
            size_t i = (size_t)(lag + par + 2 * k);
            if (i >= ny)
              break;
            num += _mf_bit (k) * creal (y[i]);
            cnt++;
          }
        if (cnt < 100)
          continue;
        double g = num / (double)cnt;
        if (fabs (g) > fabs (best))
          best = g;
      }
  return best;
}

static double
_mf_gain_at (const float _Complex *y, size_t ny)
{
  return _mf_gain_from (y, ny, 40);
}

/* Recovered symbol amplitude, maximised over transmit timing phase: the
 * cascade runs open loop, so without the sweep this reads the composite
 * pulse at a residual timing offset rather than the gain. */
static double
_mf_recovered_amp (double sps, double beta, int compensate)
{
  double best = 0.0;
  for (int j = 0; j < 16; j++)
    {
      size_t          n = 0;
      float _Complex *x = _mf_tx_beta (sps, beta, j / 16.0, &n);
      float _Complex *y = calloc (n, sizeof *y);
      if (x && y)
        {
          dp_RateConverter_state_t *rc = dp_RateConverter_create_matched (
              2.0 / sps, compensate, DP_RC_PULSE_RRC, beta, _MF_SPAN, 2.0,
              1024);
          if (rc)
            {
              size_t ny = dp_RateConverter_execute (rc, x, n, y, n);
              double g  = _mf_gain_at (y, ny);
              if (fabs (g) > fabs (best))
                best = g;
              dp_RateConverter_destroy (rc);
            }
        }
      free (x);
      free (y);
    }
  return best;
}

static void
test_matched_cascade_returns_the_symbol_amplitude (void)
{
  /* The matched cascade's unity is at the SYMBOL level, not at DC — its
     terminal stage is a matched filter and is deliberately not flat. Send
     +-A and A must come back, at every sps, every beta, compensated or not.
       That holds by construction once the bank is scaled by the PULSE's own
     energy E = sum h(t)^2: a symbol A*h correlated against h/E returns
     A*E/E = A. Scaling by 1/sqrt(E) — unit energy — returns A*||h||
     instead, which is an accident of sps and beta: measured 0.2284 to
     0.3537 against a transmitted 0.2500, i.e. -9% to +41%.
       Nothing else in this file can catch that. Every EVM assertion here
     fits the gain and divides it out, and the timing loop downstream
     normalises by power, so a cascade with 3 dB of invented gain passes all
     of them. */
  static const double sps[]  = { 4.0, 8.0, 17.333333333, 64.0 };
  static const double beta[] = { 0.2, 0.35, 0.5 };
  for (size_t s = 0; s < sizeof sps / sizeof *sps; s++)
    for (size_t b = 0; b < sizeof beta / sizeof *beta; b++)
      {
        int    comp = (sps[s] > 8.0); /* the CIC plans need the fold */
        double amp  = _mf_recovered_amp (sps[s], beta[b], comp);
        /* 2% — three times the worst realised error (0.7%), and far inside
           the +41% the unit-energy scaling produced. */
        int ok = fabs (fabs (amp) - _MF_TX_AMP) < 0.02 * _MF_TX_AMP;
        DP_CHECK (ok);
        if (!ok)
          DP_TEST_ERR ("  matched gain sps=%.4g beta=%.2f comp=%d: sent %.4f, "
                       "recovered %.4f\n",
                       sps[s], beta[b], comp, _MF_TX_AMP, amp);
      }
}

/* Recovered symbol amplitude with the transmit level scaled by `scale' and
 * the pre-terminal AGC optionally enabled. sps = 4 with no compensation
 * plans a pure halfband cascade — deliberately: a CIC stage bounds its input
 * to +-1.0 and clips silently, which would confound a LEVEL sweep with a
 * clipping artefact. Halfband plans are scale-free, so what this measures is
 * the AGC and nothing else. */
static double
_mf_amp_scaled (double scale, int use_agc)
{
  const double sps = 4.0, beta = _MF_BETA;
  double       best = 0.0;
  for (int j = 0; j < 16; j++)
    {
      size_t          n = 0;
      float _Complex *x = _mf_tx_beta (sps, beta, j / 16.0, &n);
      float _Complex *y = calloc (n, sizeof *y);
      if (x && y)
        {
          for (size_t i = 0; i < n; i++)
            x[i] *= (float)scale;
          dp_RateConverter_state_t *rc = dp_RateConverter_create_matched (
              2.0 / sps, 0, DP_RC_PULSE_RRC, beta, _MF_SPAN, 2.0, 1024);
          if (rc)
            {
              /* bn_sym here is about the MEASUREMENT, not the design: the
                 record is 500 symbols, so the loop has to settle inside it
                 for a settled-gain assertion to mean anything. What is under
                 test is that the level it settles to does not depend on the
                 level that arrived. */
              if (use_agc)
                DP_CHECK (dp_RateConverter_enable_agc (rc, 0.05, 0.05)
                          == DP_OK);
              size_t ny = dp_RateConverter_execute (rc, x, n, y, n);
              /* Settled window: past the turn-on transient either way. */
              double g = _mf_gain_from (y, ny, use_agc ? 250 : 40);
              if (fabs (g) > fabs (best))
                best = g;
              dp_RateConverter_destroy (rc);
            }
        }
      free (x);
      free (y);
    }
  return best;
}

static void
test_agc_is_off_unless_asked_and_needs_a_pulse (void)
{
  /* Off is what every constructor builds, and the unity-gain contract is
     what proves the wedge did not leak into the default path. */
  dp_RateConverter_state_t *plain = dp_RateConverter_create (1.0 / 12.0, 1);
  DP_CHECK (plain != NULL);
  if (plain)
    {
      /* Same tolerance the unity-gain gate above uses: the planner lands
         the rate to within a fraction of a percent, not to the bit. */
      DP_CHECK (fabs (dp_RateConverter_gain (plain) - 1.0) < 1e-2);
      DP_CHECK (dp_RateConverter_agc_gain_db (plain) == 0.0);
      /* A plain cascade has no pulse, so `bank_e0 / bank_sps` describes
         nothing — refused rather than given a guessed reference.
           Two independent mechanisms enforce this (the contract check in
         enable_agc and the bank_sps precondition in rc_agc_build, which
         set_rate needs anyway), so this pins the BEHAVIOUR and deleting
         either one alone will not turn it red. That is the intent. */
      DP_CHECK (dp_RateConverter_enable_agc (plain, 1e-3, 0.05)
                == DP_ERR_INVALID);
      DP_CHECK (dp_RateConverter_agc_gain_db (plain) == 0.0);
      dp_RateConverter_destroy (plain);
    }

  dp_RateConverter_state_t *mf = dp_RateConverter_create_matched (
      0.5, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (mf != NULL);
  if (mf)
    {
      DP_CHECK (dp_RateConverter_agc_gain_db (mf)
                == 0.0); /* off until asked */
      /* The reference describes the BANK, so it is defined either way. */
      DP_CHECK (dp_RateConverter_agc_ref_db (mf) != 0.0);
      /* Bad parameters leave it off rather than half-configured. */
      DP_CHECK (dp_RateConverter_enable_agc (mf, 0.0, 0.05) == DP_ERR_INVALID);
      DP_CHECK (dp_RateConverter_enable_agc (mf, 1e-3, 0.0) == DP_ERR_INVALID);
      DP_CHECK (dp_RateConverter_enable_agc (mf, 1e-3, 2.0) == DP_ERR_INVALID);
      DP_CHECK (dp_RateConverter_agc_gain_db (mf) == 0.0);
      DP_CHECK (dp_RateConverter_enable_agc (mf, 1e-3, 0.05) == DP_OK);
      dp_RateConverter_destroy (mf);
    }
}

static void
test_agc_telemetry_forwards_and_survives_a_replan (void)
{
  /* The cascade has no loop of its own to report, so set_telemetry exists
     only to reach the one child that does. Three properties, and the third is
     the one that is easy to get wrong. */

  /* 1. No AGC is not an error -- whether this cascade has one is the
        composing receiver's construction-time choice, and a caller attaching
        telemetry should not have to know which way that went. DP_OK, and
        nothing registered, so a reader sees an honest empty probe set. */
  {
    dp_tlm_t                 *t     = dp_tlm_create (256);
    dp_RateConverter_state_t *plain = dp_RateConverter_create (1.0 / 12.0, 1);
    DP_CHECK (t != NULL && plain != NULL);
    if (t && plain)
      {
        DP_CHECK (dp_RateConverter_set_telemetry (plain, t, "agc", 1)
                  == DP_OK);
        DP_CHECK (dp_tlm_probe_count (t) == 0);
        dp_RateConverter_destroy (plain);
      }
    dp_tlm_destroy (t);
  }

  /* 2. With an AGC, both of its probes land under the prefix VERBATIM (no
        component name appended -- there is nothing here to disambiguate it
        from), and running the cascade actually fills them. */
  {
    dp_tlm_t                 *t  = dp_tlm_create (1 << 12);
    dp_RateConverter_state_t *mf = dp_RateConverter_create_matched (
        0.5, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
    DP_CHECK (t != NULL && mf != NULL);
    if (t && mf)
      {
        DP_CHECK (dp_RateConverter_enable_agc (mf, 1e-3, 0.05) == DP_OK);
        DP_CHECK (dp_RateConverter_set_telemetry (mf, t, "rx.agc", 1)
                  == DP_OK);
        DP_CHECK (dp_tlm_probe_count (t) == 2);
        DP_CHECK (dp_tlm_probe_id (t, "rx.agc.gain_db") >= 0);
        DP_CHECK (dp_tlm_probe_id (t, "rx.agc.level_db") >= 0);

        float _Complex in[512], out[1024];
        for (int i = 0; i < 512; i++)
          in[i] = 0.5f + 0.0f * I;
        (void)dp_RateConverter_execute (mf, in, 512, out, 1024);
        dp_tlm_rec_t r[64];
        DP_CHECK (dp_tlm_read (t, 64, r, 64) > 0);

        /* 3. THE ONE THAT BITES: rc_agc_build() destroys and rebuilds the AGC
              on a re-plan, and the AGC is documented to survive a rate change
              "the way the pulse does". Its instrumentation has to survive
              too, or a rate change silently stops the gain trajectory being
              recorded -- with no error anywhere to say so. Re-attaching by
              name is idempotent, so the ids a reader already holds stay
              valid and the table does not grow. */
        int id_gain = dp_tlm_probe_id (t, "rx.agc.gain_db");
        dp_RateConverter_set_rate (mf, 0.25);
        DP_CHECK (dp_tlm_probe_count (t) == 2); /* no leaked duplicates */
        DP_CHECK (dp_tlm_probe_id (t, "rx.agc.gain_db") == id_gain);
        while (dp_tlm_read (t, 64, r, 64) > 0)
          ; /* drain */
        (void)dp_RateConverter_execute (mf, in, 512, out, 1024);
        DP_CHECK (dp_tlm_read (t, 64, r, 64) > 0); /* still emitting */

        /* Detach reaches the child too, and stays detached across a re-plan
           (the request is dropped, not merely unapplied). */
        DP_CHECK (dp_RateConverter_set_telemetry (mf, NULL, "rx.agc", 1)
                  == DP_OK);
        dp_RateConverter_set_rate (mf, 0.5);
        while (dp_tlm_read (t, 64, r, 64) > 0)
          ;
        (void)dp_RateConverter_execute (mf, in, 512, out, 1024);
        DP_CHECK (dp_tlm_read (t, 64, r, 64) == 0);

        dp_RateConverter_destroy (mf);
      }
    dp_tlm_destroy (t);
  }

  /* 4. Attach BEFORE the AGC exists: the request is remembered and applied
        when enable_agc builds it. Documented on
     dp_RateConverter_set_telemetry() as the ordering that returns DP_OK
     without registering yet. */
  {
    dp_tlm_t                 *t  = dp_tlm_create (256);
    dp_RateConverter_state_t *mf = dp_RateConverter_create_matched (
        0.5, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
    DP_CHECK (t != NULL && mf != NULL);
    if (t && mf)
      {
        DP_CHECK (dp_RateConverter_set_telemetry (mf, t, "agc", 1) == DP_OK);
        DP_CHECK (dp_tlm_probe_count (t) == 0); /* nothing to register yet */
        DP_CHECK (dp_RateConverter_enable_agc (mf, 1e-3, 0.05) == DP_OK);
        DP_CHECK (dp_tlm_probe_count (t) == 2); /* applied on build */
        dp_RateConverter_destroy (mf);
      }
    dp_tlm_destroy (t);
  }
}

static void
test_agc_delivers_unit_symbol_amplitude (void)
{
  /* The point of the wedge. dp_symsync_ted_slope() is computed at construct
     FOR A UNIT-AMPLITUDE SYMBOL STREAM, and amplitude enters a TED's raw error
     as A^2 (Gardner) or A^1 (DTTL) — so a level error IS a loop-gain error,
     16x for a 4x level at Gardner. With the AGC on, the cascade delivers unit
     symbol amplitude whatever arrived, which is what makes that construct-
     time constant honest.
       Without it, the output tracks the input exactly (the cascade is
     unity-gain at the symbol level, which is the correct behaviour for a
     converter and precisely why something else has to do the levelling). */
  static const double scales[] = { 0.25, 1.0, 4.0 };
  for (size_t i = 0; i < sizeof scales / sizeof *scales; i++)
    {
      double off = _mf_amp_scaled (scales[i], 0);
      double on  = _mf_amp_scaled (scales[i], 1);

      /* AGC off: amplitude in, amplitude out — the level survives. */
      double want_off = scales[i] * _MF_TX_AMP;
      int    ok_off   = fabs (fabs (off) - want_off) < 0.02 * want_off;
      DP_CHECK (ok_off);

      /* AGC on: unity, whatever went in. 3% covers the residual the loop
         leaves after the seed plus the pulse-energy approximation. */
      int ok_on = fabs (fabs (on) - 1.0) < 0.03;
      DP_CHECK (ok_on);
      if (!ok_off || !ok_on)
        DP_TEST_ERR (
            "  agc scale=%.2f: off %.4f (want %.4f), on %.4f (want 1)\n",
            scales[i], off, want_off, on);
    }
}

static void
test_matched_recovers_symbols (void)
{
  /* A halfband cascade has no quantizing stage, so it shows what the bank
     itself is worth; the CIC path is limited by the CIC, not by the fold. */
  double hb  = _mf_best_evm_db (4.0, 0);
  double cic = _mf_best_evm_db (17.333333333, 1);
  DP_CHECK (hb < -55.0);
  DP_CHECK (cic < -45.0);
  if (!(hb < -55.0) || !(cic < -45.0))
    DP_TEST_ERR ("  matched EVM: halfband=%.1f dB  cic=%.1f dB\n", hb, cic);
}

static int
_cmp_float (const void *a, const void *b)
{
  float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y);
}

/* The widest hole in a set of values once sorted. */
static float
_widest_gap (float *v, size_t n)
{
  qsort (v, n, sizeof *v, _cmp_float);
  float g = 0.0f;
  for (size_t i = 1; i < n; i++)
    if (v[i] - v[i - 1] > g)
      g = v[i] - v[i - 1];
  return g;
}

/* The rectangle's arms follow the fraction of an input interval.
 *
 * A rectangle SAMPLED on the input grid has a tap either in the symbol or
 * out of it, so arms a fraction of an input apart are the same taps and the
 * output cannot move until the instant crosses a whole input: one input
 * interval of dead zone, which a timing loop steering the bank cannot see
 * into (doppler#3362: no lock at all at 2 samples a symbol).  The bank
 * weighs each edge tap by the share of its input interval inside the symbol
 * instead.
 *
 * Two properties, each red on the sampled rectangle:
 *
 *  1. Alternating symbols at 4 samples a symbol, converted at a rate just
 *     under 1 so the sampling instant creeps through every fraction.  The
 *     matched output is a triangle wave and the creep visits it densely.
 *     Sampled arms can only return multiples of 1/2 here.
 *  2. A constant input on a grid of 3.7 samples a symbol returns the
 *     constant at every fraction: the default's sampled arms
 *     (DP_RC_ARM_SAMPLED) sum to one symbol of weight whatever the grid, and
 *     carry no optimum tables.
 *  3. On the optimum arms (DP_RC_ARM_SYMBOL), a lone symbol on the same grid
 *     returns itself, 1, at its eye, wherever its edges fall: each arm is
 *     the optimum for its own edge position scaled so its symbol comes
 *     back whole (h'q = 1, docs/design/ratesync-timing.md 9.1; #3366).
 *     The sampled arms return 0.88 to 0.96 of it.
 */
static int
test_rectangle_arms_follow_the_fraction (void)
{
  enum
  {
    N    = 4000,
    SKIP = 64
  };
  float _Complex *in  = malloc (N * sizeof *in);
  float _Complex *out = malloc (N * sizeof *out);
  float          *v   = malloc (N * sizeof *v);
  float          *q   = malloc (N * sizeof *q);
  DP_REQUIRE (in && out && v && q);

  /* 1. bank grid = pulse_sps / rate = 3.96 / 0.99 = 4 samples a symbol. */
  for (size_t i = 0; i < N; i++)
    in[i] = (i / 4u) % 2u ? -1.0f : 1.0f;
  dp_RateConverter_state_t *rc = dp_RateConverter_create_matched (
      0.99, 0, DP_RC_PULSE_IANDD, 0.0, 1, 3.96, 1024);
  DP_REQUIRE (rc != NULL);
  size_t n = dp_RateConverter_execute (rc, in, N, out, N);
  dp_RateConverter_destroy (rc);
  DP_REQUIRE (n > 2000);
  size_t m = 0;
  for (size_t i = SKIP; i < n; i++, m++)
    {
      v[m] = crealf (out[i]);
      q[m] = 0.5f * roundf (2.0f * v[m]); /* what sampled arms return */
    }
  float gap = _widest_gap (v, m);
  DP_CHECK (v[0] < -0.99f && v[m - 1] > 0.99f); /* the whole triangle */
  DP_CHECK (gap < 0.05f);
  /* The control: the same values snapped to the sampled rectangle's levels
     leave holes of a half, which the check above rejects. */
  DP_CHECK (_widest_gap (q, m) > 0.45f);
  if (!(gap < 0.05f))
    DP_TEST_ERR ("  rectangle: widest gap in the output %.3f\n", (double)gap);

  /* 2. bank grid = 3.663 / 0.99 = 3.7 samples a symbol. */
  for (size_t i = 0; i < N; i++)
    in[i] = 1.0f;
  rc = dp_RateConverter_create_matched (0.99, 0, DP_RC_PULSE_IANDD, 0.0, 1,
                                        3.663, 1024);
  DP_REQUIRE (rc != NULL);
  DP_CHECK (rc->ml_c == NULL && rc->ml_dh == NULL);
  n = dp_RateConverter_execute (rc, in, N, out, N);
  dp_RateConverter_destroy (rc);
  DP_REQUIRE (n > 2000);
  float lo = 2.0f, hi = 0.0f;
  for (size_t i = SKIP; i < n; i++)
    {
      float y = crealf (out[i]);
      lo      = y < lo ? y : lo;
      hi      = y > hi ? y : hi;
    }
  DP_CHECK (lo > 0.9999f && hi < 1.0001f);
  if (!(lo > 0.9999f && hi < 1.0001f))
    DP_TEST_ERR ("  rectangle: a constant came back as %.4f .. %.4f\n",
                 (double)lo, (double)hi);

  /* 3. The same grid on the optimum arms, nothing ahead of the bank. A
     lone symbol of 3.7 input samples, each sample its average
     over its own interval, centred where output k reads the input: k /
     rate - group delay, in sample indices, and sample i's interval is
     [i, i + 1), so the centre is half a sample on. 40 outputs, whose
     instants take 40 fractions of an input. The bound is the bank's phase
     resolution: the instant's fraction is truncated to one of 1024 arms,
     and the response moves with the symbol's position at under 0.2 a
     sample (measured 1.6e-04 worst). */
  {
    const double rate = 0.99, S = 3.663 / 0.99;
    double       worst = 0.0;
    for (size_t k = 400; k < 440; k++)
      {
        dp_RateConverter_state_t *r1 = dp_RateConverter_create_matched_scaled (
            rate, 0, DP_RC_PULSE_IANDD, 0.0, 1, 3.663, 1024, DP_RC_ARM_SYMBOL);
        DP_REQUIRE (r1 != NULL);
        const double c
            = (double)k / rate - dp_RateConverter_get_group_delay (r1) + 0.5;
        const double lo = c - 0.5 * S, hi = c + 0.5 * S;
        for (size_t i = 0; i < N; i++)
          {
            const double a0 = (double)i > lo ? (double)i : lo;
            const double a1 = (double)i + 1.0 < hi ? (double)i + 1.0 : hi;
            in[i]           = CMPLXF (a1 > a0 ? (float)(a1 - a0) : 0.0f, 0.0f);
          }
        n = dp_RateConverter_execute (r1, in, N, out, N);
        dp_RateConverter_destroy (r1);
        DP_REQUIRE (n > k);
        const double d = fabs ((double)crealf (out[k]) - 1.0);
        worst          = d > worst ? d : worst;
      }
    printf ("  rectangle: a lone symbol at its eye comes back as 1 to within "
            "%.2e over 40 edge positions\n",
            worst);
    DP_CHECK (worst < 5e-4);
  }

  /* 4. The same grid's optimum arms scaled to unit noise instead
     (DP_RC_ARM_UNIT_NOISE): white input noise of unit power comes out at unit
     power. With nothing ahead of the bank the noise reaching it is white,
     so each arm passes sum h^2, which the scale makes 1; scaled to return
     the symbol it is 1 / (q'q), about 1/3.7 here. 2^17 samples hold the
     power to 1% (3 standard errors of a mean of exponentials averaged over
     the arms' correlated outputs: under 0.5%). */
  {
    DP_CHECK (dp_RateConverter_create_matched_scaled (
                  0.99, 0, DP_RC_PULSE_IANDD, 0.0, 1, 3.663, 1024, 3)
              == NULL);
    const size_t    M  = (size_t)1 << 17;
    float _Complex *nz = malloc (M * sizeof *nz);
    float _Complex *ny = malloc (M * sizeof *ny);
    DP_REQUIRE (nz != NULL && ny != NULL);
    uint32_t st = 0x5eedu;
    for (size_t i = 0; i < M; i++)
      nz[i] = dp_cgauss (&st);
    dp_RateConverter_state_t *u = dp_RateConverter_create_matched_scaled (
        0.99, 0, DP_RC_PULSE_IANDD, 0.0, 1, 3.663, 1024, DP_RC_ARM_UNIT_NOISE);
    DP_REQUIRE (u != NULL);
    const size_t m = dp_RateConverter_execute (u, nz, M, ny, M);
    /* ml_c is the factor from THIS bank's y to the unit-noise arm, so 1 on
       a bank that already is the unit-noise arm. */
    int all_one = 1;
    for (size_t a = 0; a < 1024; a++)
      all_one &= u->ml_c[a] == 1.0;
    DP_CHECK (all_one);
    dp_RateConverter_destroy (u);
    double p = 0.0;
    for (size_t i = 64; i < m; i++)
      p += (double)(crealf (ny[i]) * crealf (ny[i])
                    + cimagf (ny[i]) * cimagf (ny[i]));
    p /= (double)(m - 64);
    printf ("  rectangle: unit-noise arms pass white noise at power %.4f\n",
            p);
    DP_CHECK (fabs (p - 1.0) < 0.01);

    /* On a symbol-out bank, ml_c is that factor measured: at a whole
       decimation (rate 1/4, so every output reads one arm) the unit-noise
       and symbol-out converters' noise powers differ by c^2 at that arm,
       and the measured c must be one of the stored ones. */
    double                    pw[2] = { 0.0, 0.0 };
    dp_RateConverter_state_t *sy    = NULL;
    for (int k = 0; k < 2; k++)
      {
        dp_RateConverter_state_t *r = dp_RateConverter_create_matched_scaled (
            0.25, 0, DP_RC_PULSE_IANDD, 0.0, 1, 4.0, 1024,
            k ? DP_RC_ARM_SYMBOL : DP_RC_ARM_UNIT_NOISE);
        DP_REQUIRE (r != NULL);
        const size_t mk = dp_RateConverter_execute (r, nz, M, ny, M);
        for (size_t i = 64; i < mk; i++)
          pw[k] += (double)(crealf (ny[i]) * crealf (ny[i])
                            + cimagf (ny[i]) * cimagf (ny[i]));
        pw[k] /= (double)(mk - 64);
        if (k)
          sy = r;
        else
          dp_RateConverter_destroy (r);
      }
    const double cm   = sqrt (pw[0] / pw[1]);
    double       best = INFINITY;
    for (size_t a = 0; a < 1024; a++)
      best = fmin (best, fabs (sy->ml_c[a] - cm) / cm);
    printf ("  rectangle: symbol-out ml_c is the measured factor %.4f to "
            "within %.1e\n",
            cm, best);
    DP_CHECK (best < 1e-3);
    dp_RateConverter_destroy (sy);
    free (nz);
    free (ny);
  }

  free (in);
  free (out);
  free (v);
  free (q);
  return 0;
}

/* The optimum arms place their symbol on the converter's input grid behind
 * the stages ahead of the bank, and the group delay reads it there: a lone
 * rectangle of 2 / rate input samples, placed where output k reads the
 * input (k / rate - group delay, plus half an input sample for the
 * interval convention), comes back as 1 at output k. At 2 samples a symbol
 * out, sps 8 to 64 put a halfband and a CIC ahead of the bank (D up to 16)
 * with every output on arm 0; sps 67.3 visits the arms, and the delay is
 * the mean of their designed positions over the fractions visited. With
 * the droop compensator on, so the arms carry it. Each output reads its own
 * arm, its fraction truncated to 1/num_phases of a bank sample. On arm 0
 * alone the bound is float rounding, 1e-5 (measured under 6e-8); visiting
 * the arms adds one arm spacing in symbols at unit slope,
 * 1 / (num_phases bank_sps): bound 4.7e-4 at sps 67.3, measured 2.2e-5.
 * Two sabotages go red here:
 * the +1/2 in rc_ml_pulse() taken as half an INPUT sample (it moves the
 * symbol (D - 1) / 2 inputs, which only D > 1 shows), and the delay read
 * from the arms' centroid (0.9988 at sps 64). */
/* dp_RateConverter_output_model() is the converter: for symbols driven
 * through the paired call, each output y and its derivative dy is the
 * model's response to those symbols, and for white noise the outputs'
 * covariance is the model's. The model is told where the converter put
 * each output from the terminal stage's own phase word (ctrl_phase, read
 * before a push that emits one output), so the two agree to float
 * rounding on the rectangle (measured under 3e-7; bound 2e-6 of the
 * row's largest |y| or |dy|), and so on the root-raised cosine, whose r(v)
 * table is summed exactly where the nodes read hold a step of the pulse cut at
 * the span and interpolated by a cubic elsewhere: a straight line across the
 * steps read 7e-5 on y and 1e-3 on dy behind a CIC (measured), a cubic alone
 * 6.5e-5, and the exact sum with the cubic 5e-7 and 6e-6. The
 * transmitted pulse is the converter's own: the root-raised cosine cut at
 * the span. One model call describes a run of OM_RUN consecutive outputs,
 * whose places on the bank grid all follow from the first's. The noise
 * covariance is held at lags 0, 1 and m outputs to four standard errors
 * of its estimate. */
#define OM_RUN 32
#define OM_NS 128
/* Two model reads of the same arguments agree within the tolerances this
   test already holds the model to: y and dy within the converter check's
   float-accumulation bound at unit amplitude (om_case_beta's ytol for a
   row on the bank, dytol for one on the derivative bank: 4 sqrt (nt)
   FLT_EPSILON times that bank's largest absolute row sum), the covariance
   within the carry case's 1e-9 of its own variance, es within om_es_case's
   1e-4. Arms exactly. Not bytes: the reader and the one-call function share
   one body, and a compiler may still build the two callers differently. */
/* the worst |difference| / tolerance of om_model_close()'s last call, over
   every value it compared */
static double om_last_ratio;

static int
om_model_close (const dp_resamp_state_t *rs, size_t n_out, size_t n_sym,
                const int *deriv, const double *r1, const double *r2,
                const double *c1, const double *c2, const uint32_t *a1,
                const uint32_t *a2, double e1, double e2)
{
  double fy = 0.0, fd = 0.0;
  for (size_t aa = 0; aa < rs->num_phases; aa++)
    {
      double sy = 0.0, sd = 0.0;
      for (size_t t = 0; t < rs->num_taps; t++)
        {
          sy += fabs ((double)rs->bank[aa * rs->num_taps + t]);
          sd += fabs ((double)rs->dbank[aa * rs->num_taps + t]);
        }
      fy = fmax (fy, sy);
      fd = fmax (fd, sd);
    }
  const double acc = 4.0 * sqrt ((double)rs->num_taps) * FLT_EPSILON;
  double       var = 0.0;
  for (size_t i = 0; i < n_out; i++)
    var = fmax (var, fabs (c2[i * n_out + i]));
  int    ok    = 1;
  double worst = 0.0;
  for (size_t i = 0; i < n_out * n_sym; i++)
    {
      const double tol = acc * (deriv && deriv[i / n_sym] ? fd : fy);
      ok               = ok && fabs (r1[i] - r2[i]) <= tol;
      worst            = fmax (worst, fabs (r1[i] - r2[i]) / tol);
    }
  for (size_t i = 0; i < n_out * n_out; i++)
    {
      ok    = ok && fabs (c1[i] - c2[i]) <= 1e-9 * var;
      worst = fmax (worst, fabs (c1[i] - c2[i]) / (1e-9 * var));
    }
  for (size_t i = 0; i < n_out; i++)
    ok = ok && a1[i] == a2[i];
  ok            = ok && fabs (e1 - e2) <= 1e-4 * fabs (e2);
  worst         = fmax (worst, fabs (e1 - e2) / (1e-4 * fabs (e2)));
  om_last_ratio = worst;
  return ok;
}

/* The reader's first read against the one-call function, every output,
   into buffers filled with a pattern first so a stale buffer cannot pass;
   1 when they agree as om_model_close() holds them. */
static int
om_reader_is_the_call (const dp_RateConverter_state_t *rc,
                       const dp_rc_reader_t *rd, size_t n_out,
                       const double *at, const int *dv, double ph, int n0,
                       size_t n_sym)
{
  const size_t nr = n_out * n_sym, nc = n_out * n_out;
  double      *r1 = malloc (nr * sizeof *r1), *r2 = malloc (nr * sizeof *r2);
  double      *c1 = malloc (nc * sizeof *c1), *c2 = malloc (nc * sizeof *c2);
  uint32_t    *a1 = malloc (n_out * sizeof *a1),
           *a2    = malloc (n_out * sizeof *a2);
  double e1 = 0.0, e2 = 0.0;
  int    same = r1 && r2 && c1 && c2 && a1 && a2;
  if (same)
    {
      memset (r1, 0x5a, nr * sizeof *r1);
      memset (r2, 0xa5, nr * sizeof *r2);
      memset (c1, 0x5a, nc * sizeof *c1);
      memset (c2, 0xa5, nc * sizeof *c2);
      memset (a1, 0x5a, n_out * sizeof *a1);
      memset (a2, 0xa5, n_out * sizeof *a2);
      memset (&e1, 0x5a, sizeof e1);
      memset (&e2, 0xa5, sizeof e2);
      const int x1 = dp_RateConverter_output_model (rc, n_out, at, dv, ph, n0,
                                                    n_sym, r1, c1, a1, &e1);
      const int x2 = dp_rc_reader_output_model (rd, n_out, at, dv, ph, n0,
                                                n_sym, r2, c2, a2, &e2);
      same = x1 == DP_OK && x2 == DP_OK
             && om_model_close (rc->stage_ptrs[rc->n_stages - 1], n_out, n_sym,
                                dv, r1, r2, c1, c2, a1, a2, e1, e2);
    }
  free (r1);
  free (r2);
  free (c1);
  free (c2);
  free (a1);
  free (a2);
  return same;
}

static int
om_case_beta (double S, double m, int pulse, double c0f, size_t np,
              double beta)
{
  const double rate = m / S;
  /* about 4000 outputs, whatever the plan */
  const size_t              N  = (size_t)(4000.0 / rate) + 1024u;
  dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
      rate, 1, pulse, beta, 8, m, np, DP_RC_ARM_SYMBOL);
  DP_REQUIRE (rc != NULL);
  const dp_resamp_state_t *rs  = rc->stage_ptrs[rc->n_stages - 1];
  const double             gd  = dp_RateConverter_get_group_delay (rc);
  const size_t             nsy = (size_t)((double)N / S) + 4u;
  const size_t             ny  = (size_t)((double)N * rate) + 64u;
  double                  *a   = malloc (nsy * sizeof *a);
  float _Complex          *x   = calloc (N, sizeof *x);
  double                  *yo  = malloc (ny * sizeof *yo);
  double                  *dyo = malloc (ny * sizeof *dyo);
  double                  *uo  = malloc (ny * sizeof *uo);
  double *resp = malloc ((size_t)OM_RUN * 2u * OM_NS * sizeof *resp);
  double *cov  = malloc ((size_t)OM_RUN * 2u * OM_RUN * 2u * sizeof *cov);
  DP_REQUIRE (a && x && yo && dyo && uo && resp && cov);
  uint32_t st = 0x3473u;
  for (size_t j = 0; j < nsy; j++)
    a[j] = dp_uni (&st) < 0.5 ? -1.0 : 1.0;
  /* symbol j's center at c0 + j S in index coordinates: the rectangle is
     each sample's average over [i, i + 1); the root-raised cosine its
     point sample at the sample's center, cut at the span */
  const double c0 = 0.5 * S + c0f;
  for (size_t i = 0; i < N; i++)
    {
      double     v  = 0.0;
      const long jc = (long)floor (((double)i - c0) / S);
      for (long j = jc - 10; j <= jc + 10; j++)
        {
          if (j < 0 || (size_t)j >= nsy)
            continue;
          const double cj = c0 + (double)j * S;
          if (pulse == DP_RC_PULSE_IANDD)
            {
              const double lo = cj - 0.5 * S, hi = lo + S;
              const double q0 = (double)i > lo ? (double)i : lo;
              const double q1 = (double)i + 1.0 < hi ? (double)i + 1.0 : hi;
              if (q1 > q0)
                v += a[j] * (q1 - q0);
            }
          else
            {
              const double t = ((double)i + 0.5 - cj) / S;
              if (fabs (t)
                  <= 8.0 + 1e-9) /* inclusive, as the model and a FIR */
                v += a[j] * dp_wfm_rrc_h (t, beta);
            }
        }
      x[i] = (float)v;
    }
  size_t k = 0;
  for (size_t i = 0; i < N; i++)
    {
      float _Complex y[8], dy[8];
      uint32_t     arm[8];
      double       cu[8];
      const double u0 = (double)rs->ctrl_phase / 4294967296.0;
      const size_t n  = dp_RateConverter_execute_ctrl_push_pair (
          rc, x[i], 0.0, y, dy, arm, cu, 8, NULL, NULL);
      for (size_t o = 0; o < n && k < ny; o++, k++)
        {
          yo[k]  = (double)crealf (y[o]);
          dyo[k] = (double)crealf (dy[o]);
          uo[k]  = n == 1u ? u0 : -1.0; /* known only for a lone output */
        }
    }
  double worst = 0.0, worstd = 0.0;
  size_t held = 0;
  /* Both pulses to rounding: the model sums r(v) exactly wherever the
     nodes it reads hold a step of the cut pulse, and interpolates a cubic
     elsewhere (rc_eye_pulse()). The bound is float accumulation over an
     arm, its errors independent (Higham's probabilistic bound):
     |dy| <= 4 sqrt (nt) FLT_EPSILON max_a sum_t |f_a[t]| max |x|, the
     bank f for y and the derivative bank for dy, x the samples ahead of
     the bank, whose stages have unit gain, so the stimulus's largest |x|.
     Measured at 2 to 30% of it over ten stimulus offsets on every plan
     here; the straight line across the cut's steps reads 2 to 10 times
     it. */
  double xmax = 0.0;
  for (size_t i = 0; i < N; i++)
    xmax = fmax (xmax, fabs ((double)crealf (x[i])));
  double fy = 0.0, fd = 0.0;
  for (size_t aa = 0; aa < rs->num_phases; aa++)
    {
      double sy = 0.0, sd = 0.0;
      for (size_t t = 0; t < rs->num_taps; t++)
        {
          sy += fabs ((double)rs->bank[aa * rs->num_taps + t]);
          sd += fabs ((double)rs->dbank[aa * rs->num_taps + t]);
        }
      fy = fmax (fy, sy);
      fd = fmax (fd, sd);
    }
  const double acc  = 4.0 * sqrt ((double)rs->num_taps) * FLT_EPSILON * xmax;
  const double ytol = acc * fy, dytol = acc * fd;
  /* one reader for every run's model (#3514); its first read is held to
     the one-call function (om_model_close) */
  dp_rc_reader_t rd       = { 0 };
  int            compared = 0;
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &rd) == DP_OK);
  for (size_t k0 = 300; k0 + OM_RUN + 300 < k; k0 += 2 * OM_RUN)
    {
      if (uo[k0] < 0.0)
        continue;
      /* the run's outputs on the symbols' timeline, relative to symbol j0 */
      /* the run's times are the converter's, not k / rate: a sample on
         the root-raised cosine's cut falls by the phase word's drift
         (dp_rc_phase_test.h) */
      const double off = dp_rc_phase_offset (rs, k0, uo[k0], S, rc->bank_sps);
      const double at0 = ((double)k0 / rate - off - gd + 0.5 - c0) / S;
      /* the symbols every output of the run reads: an arm reaches up to
         its taps times the decimation ahead of it plus the pulse's span,
         30 symbols at sps 50.3, m 2 behind a CIC of 32, so the window is
         centered on the run with OM_NS / 2 symbols each side */
      const int j0 = (int)floor (at0) - OM_NS / 2 + OM_RUN / 4;
      double    atv[2 * OM_RUN];
      int       dv[2 * OM_RUN];
      for (int r = 0; r < OM_RUN; r++)
        {
          atv[2 * r] = atv[2 * r + 1]
              = (((double)(k0 + (size_t)r) / rate - off - gd + 0.5 - c0) / S)
                - (double)j0;
          dv[2 * r]     = 0;
          dv[2 * r + 1] = 1;
        }
      double ph = fmod (uo[k0] - atv[0] * rc->bank_sps, 1.0);
      ph        = ph < 0.0 ? ph + 1.0 : ph;
      if (!compared)
        {
          DP_CHECK (om_reader_is_the_call (rc, &rd, 2 * OM_RUN, atv, dv, ph, 0,
                                           OM_NS));
          printf ("  output model reader: S %.2f, m %.0f: its read against "
                  "the call, worst %.2e of the tolerance\n",
                  S, m, om_last_ratio);
          compared = 1;
        }
      DP_REQUIRE (dp_rc_reader_output_model (&rd, 2 * OM_RUN, atv, dv, ph, 0,
                                             OM_NS, resp, cov, NULL, NULL)
                  == DP_OK);
      for (int r = 0; r < OM_RUN; r++)
        {
          double py = 0.0, pdy = 0.0;
          for (int j = 0; j < OM_NS; j++)
            if (j0 + j >= 0 && (size_t)(j0 + j) < nsy)
              {
                py += resp[(2 * r) * OM_NS + j] * a[j0 + j];
                pdy += resp[(2 * r + 1) * OM_NS + j] * a[j0 + j];
              }
          worst  = fmax (worst, fabs (py - yo[k0 + (size_t)r]));
          worstd = fmax (worstd, fabs (pdy - dyo[k0 + (size_t)r]));
          held++;
        }
    }
  dp_rc_reader_close (&rd);
  printf ("  output model: S %.2f, m %.0f, %s%s: %zu outputs, y within %.2e "
          "(bound %.1e), dy within %.2e (bound %.1e)\n",
          S, m, pulse == DP_RC_PULSE_RRC ? "rrc" : "rect",
          beta != 0.35 ? " beta 0.2" : "", held, worst, ytol, worstd, dytol);
  DP_CHECK (compared);
  DP_CHECK (held > 500u);
  DP_CHECK (worst < ytol);
  DP_CHECK (worstd < dytol);
  dp_RateConverter_destroy (rc);
  free (a);
  free (x);
  free (yo);
  free (dyo);
  free (uo);
  free (resp);
  free (cov);
  return 0;
}

/* The noise half: white complex noise of unit variance a sample in, and
 * the outputs' covariance at lags 0, 1 and m against the model's for the
 * same runs of outputs, each run from its first output's phase word. */

static int
om_case_np (double S, double m, int pulse, double c0f, size_t np)
{
  return om_case_beta (S, m, pulse, c0f, np, 0.35);
}

static int
om_case (double S, double m, int pulse, double c0f)
{
  return om_case_np (S, m, pulse, c0f, 1024u);
}

static int
om_noise_case (double S, double m, int pulse)
{
  enum
  {
    N = 1 << 20
  };
  const double              rate = m / S;
  dp_RateConverter_state_t *rc   = dp_RateConverter_create_matched_scaled (
      rate, 1, pulse, 0.35, 8, m, 1024, DP_RC_ARM_SYMBOL);
  DP_REQUIRE (rc != NULL);
  const dp_resamp_state_t *rs  = rc->stage_ptrs[rc->n_stages - 1];
  const size_t             ny  = (size_t)((double)N * rate) + 64u;
  float _Complex          *yo  = malloc (ny * sizeof *yo);
  float _Complex          *dyo = malloc (ny * sizeof *dyo);
  double                  *uo  = malloc (ny * sizeof *uo);
  DP_REQUIRE (yo && dyo && uo);
  uint32_t st = 0x5eedu;
  size_t   k  = 0;
  for (size_t i = 0; i < N; i++)
    {
      float _Complex y[8], dy[8];
      uint32_t     arm[8];
      double       cu[8];
      const double u0 = (double)rs->ctrl_phase / 4294967296.0;
      const size_t n  = dp_RateConverter_execute_ctrl_push_pair (
          rc, dp_cgauss (&st), 0.0, y, dy, arm, cu, 8, NULL, NULL);
      for (size_t o = 0; o < n && k < ny; o++, k++)
        {
          yo[k]  = y[o];
          dyo[k] = dy[o];
          uo[k]  = n == 1u ? u0 : -1.0;
        }
    }
  /* y with y at lags 0, 1 and m (m only where it is not 1), then y with
     dy at lags +1, -1, +m and -m: the derivative arm is odd about its
     center, so the cross-covariance changes sign with the lag's, and a
     lag read the wrong way round is wrong by the whole of it */
  dp_rc_reader_t rd       = { 0 };
  int            compared = 0;
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &rd) == DP_OK);
  static const int xd[7]   = { 0, 0, 0, 1, 1, 1, 1 };
  const long       mi      = (long)m;
  const long       lags[7] = { 0, 1, mi, 1, -1, mi, -mi };
  for (int li = 0; li < 7; li++)
    {
      const long L = lags[li];
      if (mi == 1 && (li == 2 || li >= 5))
        continue; /* lag m is lag 1 */
      const size_t AL = (size_t)(L < 0 ? -L : L);
      double       me = 0.0, me2 = 0.0, mm = 0.0;
      size_t       cnt = 0;
      for (size_t i = 300 + AL; i + AL + 300 < k; i += 5)
        {
          const size_t jx        = (size_t)((long)i + L);
          const float _Complex b = xd[li] ? dyo[jx] : yo[jx];
          const double e         = (double)(crealf (yo[i]) * crealf (b)
                                            + cimagf (yo[i]) * cimagf (b));
          me += e;
          me2 += e * e;
          cnt++;
        }
      /* the model averaged over a sample of the same pairs */
      size_t mc = 0;
      for (size_t i = 300 + AL; i + AL + 300 < k; i += 997)
        {
          if (uo[i] < 0.0)
            continue;
          double atv[2] = { 0.0, (double)L / m }, resp[2], cov[4];
          int    dv[2]  = { 0, xd[li] };
          if (!compared)
            {
              DP_CHECK (
                  om_reader_is_the_call (rc, &rd, 2, atv, dv, uo[i], 0, 1));
              compared = 1;
            }
          DP_REQUIRE (dp_rc_reader_output_model (&rd, 2, atv, dv, uo[i], 0, 1,
                                                 resp, cov, NULL, NULL)
                      == DP_OK);
          mm += cov[1];
          mc++;
        }
      me /= (double)cnt;
      mm /= (double)mc;
      const double se = sqrt ((me2 / (double)cnt - me * me) / (double)cnt);
      printf ("  output model noise: S %.2f, m %.0f, %s, %s lag %+ld: "
              "measured %+.5f, model %+.5f (%.1f se)\n",
              S, m, pulse == DP_RC_PULSE_RRC ? "rrc" : "rect",
              xd[li] ? "y.dy" : "y.y ", L, me, mm, fabs (me - mm) / se);
      DP_CHECK (fabs (me - mm) < 4.0 * se + 1e-6);
    }
  dp_rc_reader_close (&rd);
  DP_CHECK (compared);
  dp_RateConverter_destroy (rc);
  free (yo);
  free (dyo);
  free (uo);
  return 0;
}

/* `es`, the transmitted symbol's energy Es/N0 is referenced to: the
 * rectangle's is exactly S (unit amplitude for S samples); the root-raised
 * cosine's is the energy of the stimulus's own point samples of one symbol,
 * averaged over 64 places of the symbol on the sample grid (one place
 * alone depends on it at a small S, printed beside it). */
static int
om_es_case (double S, double m, int pulse)
{
  dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
      m / S, 1, pulse, 0.35, 8, m, 1024, DP_RC_ARM_SYMBOL);
  DP_REQUIRE (rc != NULL);
  double at = 0.0, resp[1], cov[1], es = 0.0;
  DP_REQUIRE (dp_RateConverter_output_model (rc, 1, &at, NULL, 0.0, 0, 1, resp,
                                             cov, NULL, &es)
              == DP_OK);
  dp_RateConverter_destroy (rc);
  double ref = S, one = S;
  if (pulse == DP_RC_PULSE_RRC)
    {
      ref = 0.0;
      for (int k = 0; k < 64; k++)
        {
          const double c   = ((double)k + 0.5) / 64.0;
          double       sum = 0.0;
          for (long i = (long)floor (c - 8.0 * S) - 1;
               i <= (long)ceil (c + 8.0 * S) + 1; i++)
            {
              const double t = ((double)i + 0.5 - c) / S;
              if (fabs (t)
                  <= 8.0 + 1e-9) /* inclusive, as the model and a FIR */
                {
                  const double h = dp_wfm_rrc_h (t, 0.35);
                  sum += h * h;
                }
            }
          ref += sum / 64.0;
          if (k == 0)
            one = sum;
        }
    }
  printf ("  output model es: S %.2f, %s: %.6f, the stimulus's symbol "
          "%.6f (one place %.6f)\n",
          S, pulse == DP_RC_PULSE_RRC ? "rrc" : "rect", es, ref, one);
  DP_CHECK (fabs (es - ref) <= 1e-4 * ref);
  return 0;
}

/* The carry: a place a hair short of a whole window (1e-11 of a bank
 * sample, under half a phase word, 1.2e-10) is the window, and must read
 * as a place just past it does: the same arm (0), the same response, and
 * the same noise covariance with a fixed output, whose window is the one
 * place this shows. Dropping the carry leaves it in the window before,
 * one bank sample early. */
static int
om_carry_case (void)
{
  dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
      2.0 / 40.0, 1, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024, DP_RC_ARM_SYMBOL);
  DP_REQUIRE (rc != NULL);
  const double bs = rc->bank_sps, ph = 0.25;
  double       short_[2] = { 0.0, (3.0 - 1e-11 - ph) / bs };
  double       past_[2]  = { 0.0, (3.0 + 1e-9 - ph) / bs };
  double       r1[2 * 24], r2[2 * 24], c1[4], c2[4];
  uint32_t     a1[2], a2[2];
  DP_REQUIRE (dp_RateConverter_output_model (rc, 2, short_, NULL, ph, -12, 24,
                                             r1, c1, a1, NULL)
              == DP_OK);
  DP_REQUIRE (dp_RateConverter_output_model (rc, 2, past_, NULL, ph, -12, 24,
                                             r2, c2, a2, NULL)
              == DP_OK);
  double dr = 0.0;
  for (int j = 0; j < 24; j++)
    dr = fmax (dr, fabs (r1[24 + j] - r2[24 + j]));
  printf ("  output model carry: arms %u and %u, responses within %.1e, "
          "covariance %.6f and %.6f\n",
          a1[1], a2[1], dr, c1[1], c2[1]);
  DP_CHECK (a1[1] == 0u && a2[1] == 0u);
  DP_CHECK (dr < 1e-6);
  DP_CHECK (fabs (c1[1] - c2[1]) <= 1e-9 * fabs (c2[0]));
  dp_RateConverter_destroy (rc);
  return 0;
}

/* The model's reader (#3514, RateConverter_private.h): one reader for a
 * group of reads, the same bytes as the one-call function, and never an
 * answer from a converter that has changed since it opened. Cheap on
 * purpose: model calls over a few symbols, no data-eye search. */
#define RD_NOUT 6
#define RD_NSYM 24
static void
rd_args (double *at, int *dv)
{
  for (int r = 0; r < RD_NOUT; r++)
    {
      at[r] = (double)(r / 2) * 0.5 + 0.03;
      dv[r] = r & 1;
    }
}

/* two readers' reads of the same arguments, as om_model_close() holds them */
static int
rd_same (const dp_rc_reader_t *a, const dp_rc_reader_t *b)
{
  double   at[RD_NOUT], ra[RD_NOUT * RD_NSYM], rb[RD_NOUT * RD_NSYM];
  double   ca[RD_NOUT * RD_NOUT], cb[RD_NOUT * RD_NOUT], ea, eb;
  uint32_t aa[RD_NOUT], ab[RD_NOUT];
  int      dv[RD_NOUT];
  rd_args (at, dv);
  memset (ra, 0x5a, sizeof ra);
  memset (rb, 0xa5, sizeof rb);
  memset (ca, 0x5a, sizeof ca);
  memset (cb, 0xa5, sizeof cb);
  memset (aa, 0x5a, sizeof aa);
  memset (ab, 0xa5, sizeof ab);
  memset (&ea, 0x5a, sizeof ea);
  memset (&eb, 0xa5, sizeof eb);
  return dp_rc_reader_output_model (a, RD_NOUT, at, dv, 0.31, -12, RD_NSYM, ra,
                                    ca, aa, &ea)
             == DP_OK
         && dp_rc_reader_output_model (b, RD_NOUT, at, dv, 0.31, -12, RD_NSYM,
                                       rb, cb, ab, &eb)
                == DP_OK
         && om_model_close (a->rs, RD_NOUT, RD_NSYM, dv, ra, rb, ca, cb, aa,
                            ab, ea, eb);
}

/* a reader's read against the one-call function on its converter */
static int
rd_is_the_call (const dp_RateConverter_state_t *rc, const dp_rc_reader_t *rd)
{
  double at[RD_NOUT];
  int    dv[RD_NOUT];
  rd_args (at, dv);
  return om_reader_is_the_call (rc, rd, RD_NOUT, at, dv, 0.31, -12, RD_NSYM);
}

static int
rd_is_zero (const dp_rc_reader_t *r)
{
  static const dp_rc_reader_t z = { 0 };
  return memcmp (r, &z, sizeof z) == 0;
}

typedef struct
{
  const dp_rc_reader_t *rd;
  double                resp[RD_NOUT * RD_NSYM], cov[RD_NOUT * RD_NOUT];
  int                   rc;
} rd_job_t;

DP_THREAD_FN (rd_worker, arg)
{
  rd_job_t *j = (rd_job_t *)arg;
  double    at[RD_NOUT];
  int       dv[RD_NOUT];
  rd_args (at, dv);
  for (int k = 0; k < 4; k++)
    j->rc = dp_rc_reader_output_model (j->rd, RD_NOUT, at, dv, 0.31, -12,
                                       RD_NSYM, j->resp, j->cov, NULL, NULL);
  DP_THREAD_RETURN;
}

static int
test_the_model_reader (void)
{
  /* what leaves a reader current: execute, reset, the CIC word, the AGC,
     a refused set_state; what does not: a set_state that succeeds */
  dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
      2.0 / 67.3, 1, DP_RC_PULSE_RRC, 0.2, 8, 2.0, 1024, DP_RC_ARM_SYMBOL);
  DP_REQUIRE (rc != NULL);
  dp_rc_reader_t rd = { 0 }, before = { 0 };
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &rd) == DP_OK);
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &before) == DP_OK);
  float _Complex in[512], out[512];
  for (int i = 0; i < 512; i++)
    in[i] = CMPLXF ((float)cos (0.07 * i), (float)sin (0.05 * i));
  (void)dp_RateConverter_execute (rc, in, 512, out, 512);
  dp_RateConverter_reset (rc);
  DP_CHECK (dp_RateConverter_set_cic_precision (rc, DP_CIC_PRECISION_32)
            == DP_OK);
  DP_CHECK (dp_RateConverter_enable_agc (rc, 0.01, 0.05) == DP_OK);
  DP_CHECK (rd_is_the_call (rc, &rd));
  DP_CHECK (rd_same (&rd, &before));
  /* a refused set_state: one that fails at the terminal stage after the
     stages ahead of it took theirs, so the converter puts itself back */
  const size_t nb   = dp_RateConverter_state_bytes (rc);
  char        *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  dp_RateConverter_get_state (rc, blob);
  /* the terminal stage's sub-blob is the last before the AGC's */
  DP_REQUIRE (rc->agc != NULL);
  const size_t off
      = nb - dp_agc_state_bytes (rc->agc)
        - dp_resamp_state_bytes (rc->stage_ptrs[rc->n_stages - 1]);
  DP_REQUIRE (rc->stage_types[rc->n_stages - 1] == DP_RC_STAGE_RESAMP);
  const size_t bad = (size_t)-1; /* delay_head past the ring */
  memcpy (blob + off + sizeof (dp_state_hdr_t) + sizeof (uint32_t), &bad,
          sizeof bad);
  const uint64_t g0 = rc->reader_gen;
  DP_CHECK (dp_RateConverter_set_state (rc, blob) == DP_ERR_INVALID);
  DP_CHECK (rc->reader_gen == g0);
  DP_CHECK (rd_is_the_call (rc, &rd));
  /* one that succeeds: the reader is no longer current */
  dp_RateConverter_get_state (rc, blob);
  DP_CHECK (dp_RateConverter_set_state (rc, blob) == DP_OK);
  DP_CHECK (rc->reader_gen != g0);
  double at[RD_NOUT], resp[RD_NOUT * RD_NSYM], cov[RD_NOUT * RD_NOUT];
  int    dv[RD_NOUT];
  rd_args (at, dv);
  DP_CHECK (dp_rc_reader_output_model (&rd, RD_NOUT, at, dv, 0.31, -12,
                                       RD_NSYM, resp, cov, NULL, NULL)
            == DP_ERR_INVALID);
  free (blob);
  dp_rc_reader_close (&rd);
  dp_rc_reader_close (&before);

  static const struct
  {
    int    pulse, arms;
    double beta;
  } kinds[] = { { DP_RC_PULSE_RRC, DP_RC_ARM_SYMBOL, 0.2 },
                { DP_RC_PULSE_RRC, DP_RC_ARM_UNIT_NOISE, 0.35 },
                { DP_RC_PULSE_IANDD, DP_RC_ARM_SYMBOL, 0.0 } };
  for (size_t k = 0; k < sizeof kinds / sizeof *kinds; k++)
    {
      dp_RateConverter_state_t *a = dp_RateConverter_create_matched_scaled (
          2.0 / 16.0, 1, kinds[k].pulse, kinds[k].beta, 8, 2.0, 1024,
          kinds[k].arms);
      dp_RateConverter_state_t *b = dp_RateConverter_create_matched_scaled (
          2.0 / 67.3, 1, kinds[k].pulse, kinds[k].beta, 8, 2.0, 1024,
          kinds[k].arms);
      DP_REQUIRE (a && b && a->reader_gen == 1u);
      dp_rc_reader_t ra = { 0 }, rb = { 0 };
      DP_REQUIRE (dp_rc_reader_open (a, 1, &ra) == DP_OK);
      DP_CHECK (rd_is_the_call (a, &ra));
      /* a rebuild: the reader is no longer current, and says so */
      dp_RateConverter_set_rate (a, 2.0 / 67.3);
      DP_CHECK (a->reader_gen == 2u);
      double at[RD_NOUT], resp[RD_NOUT * RD_NSYM], cov[RD_NOUT * RD_NOUT];
      int    dv[RD_NOUT];
      rd_args (at, dv);
      memset (resp, 0x5a, sizeof resp);
      DP_CHECK (dp_rc_reader_output_model (&ra, RD_NOUT, at, dv, 0.31, -12,
                                           RD_NSYM, resp, cov, NULL, NULL)
                == DP_ERR_INVALID);
      /* nothing written on the refusal */
      double pat[RD_NOUT * RD_NSYM];
      memset (pat, 0x5a, sizeof pat);
      DP_CHECK (memcmp (resp, pat, sizeof pat) == 0);
      /* reopened, it reads as one built at the new rate, and is the call */
      dp_rc_reader_close (&ra);
      DP_REQUIRE (dp_rc_reader_open (a, 1, &ra) == DP_OK);
      DP_REQUIRE (dp_rc_reader_open (b, 1, &rb) == DP_OK);
      DP_CHECK (rd_same (&ra, &rb));
      DP_CHECK (rd_is_the_call (a, &ra));
      dp_rc_reader_close (&ra);
      dp_rc_reader_close (&rb);
      printf ("  model reader: pulse %d, arms %d: the call before and after "
              "set_rate, stale between\n",
              kinds[k].pulse, kinds[k].arms);
      dp_RateConverter_destroy (a);
      dp_RateConverter_destroy (b);
    }

  /* several threads read one open reader at once, each its own outputs */
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &rd) == DP_OK);
  double want_r[RD_NOUT * RD_NSYM], want_c[RD_NOUT * RD_NOUT];
  DP_REQUIRE (dp_RateConverter_output_model (rc, RD_NOUT, at, dv, 0.31, -12,
                                             RD_NSYM, want_r, want_c, NULL,
                                             NULL)
              == DP_OK);
  enum
  {
    NTH = 4
  };
  static rd_job_t jobs[NTH];
  dp_thread_t     th[NTH];
  for (int t = 0; t < NTH; t++)
    {
      memset (&jobs[t], 0, sizeof jobs[t]);
      jobs[t].rd = &rd;
      jobs[t].rc = -99;
      DP_REQUIRE (dp_thread_create (&th[t], rd_worker, &jobs[t]) == 0);
    }
  int                   threads_ok      = 1;
  static const uint32_t no_arm[RD_NOUT] = { 0 };
  for (int t = 0; t < NTH; t++)
    {
      dp_thread_join (th[t]);
      threads_ok = threads_ok && jobs[t].rc == DP_OK
                   && om_model_close (rd.rs, RD_NOUT, RD_NSYM, dv,
                                      jobs[t].resp, want_r, jobs[t].cov,
                                      want_c, no_arm, no_arm, 1.0, 1.0);
    }
  DP_CHECK (threads_ok);
  dp_rc_reader_close (&rd);

  /* open and close: refusals hold nothing, an open reader is refused and
     left as it was, close is safe twice and on a zeroed reader, a reader
     opened without the noise table refuses the model */
  dp_RateConverter_state_t *sampled = dp_RateConverter_create_matched_scaled (
      2.0 / 16.0, 1, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024, DP_RC_ARM_SAMPLED);
  dp_RateConverter_state_t *rsamp = dp_RateConverter_create_matched_scaled (
      2.0 / 16.0, 1, DP_RC_PULSE_IANDD, 0.0, 1, 2.0, 1024, DP_RC_ARM_SAMPLED);
  dp_RateConverter_state_t *plain = dp_RateConverter_create (2.0 / 16.0, 1);
  DP_REQUIRE (sampled && rsamp && plain);
  const dp_RateConverter_state_t *none[3] = { sampled, rsamp, plain };
  for (int i = 0; i < 3; i++)
    {
      DP_CHECK (dp_rc_reader_open (none[i], 1, &rd) == DP_ERR_INVALID);
      DP_CHECK (rd_is_zero (&rd));
    }
  dp_rc_reader_close (&rd);
  DP_CHECK (rd_is_zero (&rd));
  DP_REQUIRE (dp_rc_reader_open (rc, 0, &rd) == DP_OK);
  dp_rc_reader_t copy;
  memcpy (&copy, &rd, sizeof copy);
  DP_CHECK (dp_rc_reader_open (rc, 1, &rd) == DP_ERR_INVALID);
  DP_CHECK (memcmp (&copy, &rd, sizeof copy) == 0);
  DP_CHECK (dp_rc_reader_output_model (&rd, RD_NOUT, at, dv, 0.31, -12,
                                       RD_NSYM, resp, cov, NULL, NULL)
            == DP_ERR_INVALID);
  dp_rc_reader_close (&rd);
  dp_rc_reader_close (&rd);
  DP_CHECK (rd_is_zero (&rd));
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &rd) == DP_OK);
  DP_CHECK (rd_is_the_call (rc, &rd));
  dp_rc_reader_close (&rd);

#ifdef DP_ALLOC_INJECT
  /* every allocation of open refused in turn: DP_ERR_MEMORY, nothing held */
  size_t failed = 0, clean = 0;
  for (long n = 0; n < 1000; n++)
    {
      dp_alloc_fail_at = n;
      const int x      = dp_rc_reader_open (rc, 1, &rd);
      const int hit    = dp_alloc_fail_at == -1;
      dp_alloc_fail_at = -1;
      if (!hit)
        {
          DP_CHECK (x == DP_OK);
          break;
        }
      failed++;
      clean += x == DP_ERR_MEMORY && rd_is_zero (&rd);
      dp_rc_reader_close (&rd);
    }
  dp_rc_reader_close (&rd);
  printf ("  model reader: %zu refused allocations in open, %zu held "
          "nothing\n",
          failed, clean);
  DP_CHECK (failed >= 3 && clean == failed);
  /* a set_rate() refused at each allocation leaves the reader current and
     its reads unchanged */
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &rd) == DP_OK);
  DP_REQUIRE (dp_rc_reader_open (rc, 1, &before) == DP_OK);
  size_t rfail = 0, held = 0;
  for (long n = 0; n < 100000; n++)
    {
      dp_alloc_fail_at = n;
      dp_RateConverter_set_rate (rc, 2.0 / 16.0);
      const int hit    = dp_alloc_fail_at == -1;
      dp_alloc_fail_at = -1;
      if (!hit)
        break;
      rfail++;
      held += rd_same (&rd, &before) && rd_is_the_call (rc, &rd);
    }
  printf ("  model reader: %zu refused set_rate allocations, the reader "
          "current after %zu\n",
          rfail, held);
  DP_CHECK (rfail >= 3 && held == rfail);
  DP_CHECK (dp_RateConverter_get_rate (rc) == 2.0 / 16.0);
  DP_CHECK (dp_rc_reader_output_model (&rd, RD_NOUT, at, dv, 0.31, -12,
                                       RD_NSYM, resp, cov, NULL, NULL)
            == DP_ERR_INVALID);
  dp_rc_reader_close (&rd);
  dp_rc_reader_close (&before);
#else
  printf ("  SKIP model reader under refused allocations: no allocation "
          "injection on this toolchain\n");
#endif
  dp_RateConverter_destroy (sampled);
  dp_RateConverter_destroy (rsamp);
  dp_RateConverter_destroy (plain);
  dp_RateConverter_destroy (rc);
  return 0;
}

static int
test_output_model_is_the_converter (void)
{
  DP_REQUIRE (om_carry_case () == 0);
  DP_REQUIRE (om_case (3.7, 1.0, DP_RC_PULSE_IANDD, 0.0) == 0);
  DP_REQUIRE (om_case (4.0, 2.0, DP_RC_PULSE_IANDD, 0.0) == 0);
  DP_REQUIRE (om_case (67.3, 2.0, DP_RC_PULSE_IANDD, 0.3) == 0);
  DP_REQUIRE (om_case (8.0, 2.0, DP_RC_PULSE_RRC, 0.0) == 0);
  DP_REQUIRE (om_case (67.3, 4.0, DP_RC_PULSE_RRC, 0.2) == 0);
  DP_REQUIRE (om_case (33.65, 2.0, DP_RC_PULSE_RRC, 0.4) == 0);
  /* where the arm-boundary snap and the inclusive cut are the case:
     sps 40 lands outputs exactly on arm boundaries (29 of 1728 read the
     lower arm before the snap, 2.8e-3 off), its c0 0.5 puts stimulus
     samples exactly on the cut, and the compensator is folded in */
  DP_REQUIRE (om_case (40.0, 2.0, DP_RC_PULSE_RRC, 0.2) == 0);
  DP_REQUIRE (om_case (40.0, 2.0, DP_RC_PULSE_RRC, 0.5) == 0);
  /* a stimulus sample exactly on the cut (c0 = 0.5 - (n + 0.5) S mod 1):
     at sps 50.3, m 2 the converter's own times, not k / rate, decide its
     side (0.15 read 6e-5 on k / rate) */
  DP_REQUIRE (om_case (50.3, 2.0, DP_RC_PULSE_RRC, 0.15) == 0);
  DP_REQUIRE (om_case (50.3, 2.0, DP_RC_PULSE_RRC, 0.25) == 0);
  /* the arm the converter picks from its phase word, at a coarse grid
     where a neighbor arm differs (a nudge toward the upper arm read 1e-2
     here, ml-reviewer), and at sps 40, m 2, where 1/rate is exact in 32
     bits and outputs land exactly on boundaries */
  DP_REQUIRE (om_case_np (3.7, 1.0, DP_RC_PULSE_IANDD, 0.0, 64u) == 0);
  DP_REQUIRE (om_case_np (67.3, 2.0, DP_RC_PULSE_IANDD, 0.3, 64u) == 0);
  DP_REQUIRE (om_case_np (40.0, 2.0, DP_RC_PULSE_RRC, 0.2, 64u) == 0);
  DP_REQUIRE (om_case_np (33.65, 1.0, DP_RC_PULSE_RRC, 0.2, 256u) == 0);
  DP_REQUIRE (om_case (33.65, 1.0, DP_RC_PULSE_RRC, 0.2) == 0);
  /* a roll-off other than 0.35, which every case above uses: the pulse
     the model reads is built from the converter's own beta (#3514) */
  DP_REQUIRE (om_case_beta (16.0, 2.0, DP_RC_PULSE_RRC, 0.1, 1024u, 0.2) == 0);
  DP_REQUIRE (om_noise_case (67.3, 2.0, DP_RC_PULSE_IANDD) == 0);
  DP_REQUIRE (om_noise_case (8.0, 2.0, DP_RC_PULSE_RRC) == 0);

  DP_REQUIRE (om_es_case (67.3, 2.0, DP_RC_PULSE_IANDD) == 0);
  DP_REQUIRE (om_es_case (4.0, 2.0, DP_RC_PULSE_RRC) == 0);
  DP_REQUIRE (om_es_case (67.3, 2.0, DP_RC_PULSE_RRC) == 0);
  return 0;
}

static int
test_rectangle_optimum_arms_behind_the_stages (void)
{
  enum
  {
    N = 1 << 14
  };
  static const double sps[] = { 8.0, 16.0, 32.0, 64.0, 67.3 };
  float _Complex     *in    = malloc (N * sizeof *in);
  float _Complex     *out   = malloc (N * sizeof *out);
  DP_REQUIRE (in && out);
  for (size_t r = 0; r < sizeof sps / sizeof *sps; r++)
    {
      const double rate = 2.0 / sps[r], S = sps[r];
      double       worst = 0.0, bound = 0.0;
      for (size_t k = 60; k < 80; k++)
        {
          dp_RateConverter_state_t *rc
              = dp_RateConverter_create_matched_scaled (
                  rate, 1, DP_RC_PULSE_IANDD, 0.0, 1, 2.0, 1024,
                  DP_RC_ARM_SYMBOL);
          DP_REQUIRE (rc != NULL);
          bound = 1e-5 + (r < 4 ? 0.0 : 1.0 / (1024.0 * rc->bank_sps));
          const double c
              = (double)k / rate - dp_RateConverter_get_group_delay (rc) + 0.5;
          const double lo = c - 0.5 * S, hi = c + 0.5 * S;
          for (size_t i = 0; i < N; i++)
            {
              const double a0 = (double)i > lo ? (double)i : lo;
              const double a1 = (double)i + 1.0 < hi ? (double)i + 1.0 : hi;
              in[i] = CMPLXF (a1 > a0 ? (float)(a1 - a0) : 0.0f, 0.0f);
            }
          const size_t n = dp_RateConverter_execute (rc, in, N, out, N);
          dp_RateConverter_destroy (rc);
          DP_REQUIRE (n > k);
          const double d = fabs ((double)crealf (out[k]) - 1.0);
          worst          = d > worst ? d : worst;
        }
      printf ("  rectangle behind the stages: sps %.1f, a lone symbol comes "
              "back as 1 to within %.2e (bound %.1e)\n",
              sps[r], worst, bound);
      DP_CHECK (worst < bound);
    }
  free (in);
  free (out);
  return 0;
}

/* Where a lone symbol's unit-noise power peaks through the converter
 * itself, in symbols past the instant get_group_delay() names: what
 * dp_RateConverter_get_lone_eye() says from the tables. The tables place
 * the symbol by the arms' own design and never read the group delay's
 * figure, so this is what holds the two together.
 *
 * Held +-1 rectangles of S input samples, each sample the waveform's average
 * over [i, i + 1), one symbol in `lone`. Output j m + j0 is the on-time one
 * of symbol j, and the symbols are placed `delta` symbols before it on the
 * group delay. The whole record is repeated at EYE_PLACES places of the
 * symbol on the converter's sample grid (the terminal phase started `u` of
 * a terminal input later, the symbols moved u D input samples with it): one
 * place, or the few a whole creep visits, moves an eye by hundredths of a
 * symbol. Every `delta` uses the same symbols and places, so the curve is
 * smooth. The eye is the vertex of a parabola over EYE_PTS deltas. */
/* Places on the grid: one in each equal step, unevenly within it. What
   moves the reading is where in its step each place falls (a symbol's sign
   squares away, so no seed does): over 16 offsets of it the gap to the
   tables spans -1.1e-4..+1.3e-4 symbol on 1024 arms at 96 places, and
   -1.1e-4..+0.7e-4 on 64 arms at 192. */
#define EYE_PLACES 96
#define EYE_PLACES_FEW 192
#define EYE_REPS 6 /* lone symbols a place                           */
#define EYE_PTS 9
#define EYE_STEP 0.01 /* symbols                              */
/* about four times the worst of those */
#define EYE_THROUGH_TOL 5e-4

static int
lone_eye_through (double S, size_t m, size_t np, int places, uint32_t seed,
                  double *eye)
{
  dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
      (double)m / S, 1, DP_RC_PULSE_IANDD, 0.0, 1, (double)m, np,
      DP_RC_ARM_UNIT_NOISE);
  DP_REQUIRE (rc != NULL);
  dp_resamp_state_t *rs
      = (dp_resamp_state_t *)rc->stage_ptrs[rc->n_stages - 1];
  const double gd = dp_RateConverter_get_group_delay (rc);
  const double D  = (double)llround (S / dp_RateConverter_get_bank_sps (rc));
  /* far enough apart that one symbol's response is over before the next */
  const size_t lone = m == 1 ? 16 : 8;
  const size_t nsym = lone * (EYE_REPS + 2);
  const size_t j0   = (size_t)ceil ((double)m * (gd / S + 2.0));
  double       v[EYE_PTS];
  for (int i = 0; i < EYE_PTS; i++)
    {
      const double delta = (i - EYE_PTS / 2) * EYE_STEP;
      uint32_t     st    = seed;
      v[i]               = 0.0;
      for (int iu = 0; iu < places; iu++)
        {
          /* one place in each of `places` equal steps, unevenly within its
             step: even steps alone would put every place the same way into an
             arm */
          const double f   = (double)iu * 0.6180339887498949;
          const double u   = ((double)iu + (f - floor (f))) / (double)places;
          const double tau = (double)j0 * S / (double)m - gd + 0.5
                             - (delta + 0.5) * S + u * D;
          float        sign[EYE_REPS + 2];
          for (size_t r = 0; r < EYE_REPS + 2; r++)
            sign[r] = dp_uni (&st) < 0.5 ? -1.0f : 1.0f;
          const size_t n_in = (size_t)(tau + (double)nsym * S) + 1u;
          dp_RateConverter_reset (rc);
          rs->ctrl_phase = (uint32_t)(u * 4294967296.0);
          size_t k       = 0;
          for (size_t n = 0; n < n_in; n++)
            {
              /* symbol j spans [tau + j S, tau + (j + 1) S) */
              double       x = 0.0;
              const double f = ((double)n - tau) / S;
              for (long j = (long)floor (f); j <= (long)floor (f) + 1; j++)
                {
                  if (j < 0 || (size_t)j >= nsym
                      || (size_t)j % lone != lone / 2)
                    continue;
                  const double lo = tau + (double)j * S, hi = lo + S;
                  const double c0 = (double)n > lo ? (double)n : lo;
                  const double c1
                      = (double)n + 1.0 < hi ? (double)n + 1.0 : hi;
                  if (c1 > c0)
                    x += (double)sign[(size_t)j / lone] * (c1 - c0) / S;
                }
              float _Complex y[8];
              const size_t got = dp_RateConverter_execute_ctrl_push (
                  rc, (float)x, 0.0, y, 8);
              for (size_t q = 0; q < got; q++, k++)
                {
                  if (k < j0 || (k - j0) % m)
                    continue;
                  const size_t j = (k - j0) / m;
                  /* the first of each end is the cascade filling */
                  if (j % lone == lone / 2 && j >= lone && j < nsym - lone)
                    v[i] += (double)crealf (y[q]) * (double)crealf (y[q]);
                }
            }
        }
    }
  dp_RateConverter_destroy (rc);
  double s2 = 0.0, s4 = 0.0, y0 = 0.0, y1 = 0.0, y2 = 0.0;
  for (int i = 0; i < EYE_PTS; i++)
    {
      const double x = (i - EYE_PTS / 2) * EYE_STEP;
      s2 += x * x;
      s4 += x * x * x * x;
      y0 += v[i];
      y1 += x * v[i];
      y2 += x * x * v[i];
    }
  const double a = (EYE_PTS * y2 - s2 * y0) / (EYE_PTS * s4 - s2 * s2);
  *eye           = -(y1 / s2) / (2.0 * a);
  return 0;
}

/* The optimum arms' eyes sit where the converter says its group delay is
 * (docs/design/ratesync-timing.md 9.1, #3359, #3459).
 *
 * (i) From the tables, with no signal run: a lone symbol's eye is within
 * 0.002 symbol of that instant on 1024 arms, and random data's is too where
 * two or more outputs a symbol keep the neighbors out of the arm.
 * (ii) Through the converter: the lone eye measured there is the tables'
 * own, which holds the group delay's figure. On 64 arms the eye is not near
 * zero (the phase is truncated to an arm), and the two still agree. */
static int
test_rectangle_optimum_eye_is_the_designed_position (void)
{
  static const struct
  {
    double S;
    size_t m, np;
  } rows[] = {
    { 3.7, 1, 1024 },   /* nothing ahead of the bank */
    { 4.0, 2, 1024 },   /* a halfband, the e23b95bd4 seed row */
    { 8.0, 2, 1024 },   /* a halfband and more */
    { 20.7, 2, 1024 },  /* a CIC of 8, the compensator on */
    { 64.0, 2, 1024 },  /* a CIC of 32, a whole decimation */
    { 67.3, 2, 1024 },  /* a CIC of 32, every arm */
    { 50.3, 2, 1024 },  /* a CIC of 32, 1.6 bank samples a symbol */
    { 67.3, 4, 1024 },  /* m 4 */
    { 33.65, 1, 1024 }, /* m 1, 1.05 bank samples a symbol */
    { 16.0, 2, 64 },    /* few arms: half an arm is 0.0039 symbol */
    { 33.65, 1, 64 },
  };
  for (size_t r = 0; r < sizeof rows / sizeof *rows; r++)
    {
      dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
          (double)rows[r].m / rows[r].S, 1, DP_RC_PULSE_IANDD, 0.0, 1,
          (double)rows[r].m, rows[r].np, DP_RC_ARM_UNIT_NOISE);
      DP_REQUIRE (rc != NULL);
      const double lone = dp_RateConverter_get_lone_eye (rc);
      const double data = dp_RateConverter_get_data_eye (rc);
      dp_RateConverter_destroy (rc);
      double through = 0.0;
      DP_REQUIRE (
          lone_eye_through (rows[r].S, rows[r].m, rows[r].np,

                            rows[r].np < 1024 ? EYE_PLACES_FEW : EYE_PLACES,
                            0x3359u, &through)
          == 0);
      printf ("  optimum eye: sps %.2f, m %zu, %4zu arms: lone %+.5f from "
              "the tables, %+.5f through the converter; data %+.5f\n",
              rows[r].S, rows[r].m, rows[r].np, lone, through, data);
      DP_CHECK (fabs (through - lone) < EYE_THROUGH_TOL);
      if (rows[r].np >= 1024)
        {
          DP_CHECK (fabs (lone) < 0.002);
          if (rows[r].m > 1)
            DP_CHECK (fabs (data) < 0.002);
        }
    }
  return 0;
}

/* The eyes read from the tables (docs/design/ratesync-timing.md 9.1;
 * validate_ratesync_arm_choice holds them to the eye measured through the
 * converter). A lone symbol's is the designed position. Random data's is
 * too where an arm's neighbors barely reach it, two outputs a symbol or
 * more; at one output a symbol an arm spans about ten symbols and the
 * data eye is 0.0078 later. A sum cut at three neighbors a side reads
 * 0.0062 there, so the value below is also the case for the span. */
static int
test_eyes_from_the_tables (void)
{
  static const struct
  {
    double sps, m, data;
  } rows[] = {
    { 16.0, 2, 0.0 }, { 64.0, 2, 0.0 },  { 67.3, 4, 0.0 },
    { 4.0, 2, 0.0 },  { 4.004, 2, 0.0 }, { 33.65, 1, 0.0078 },
  };
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      double got[2];
      for (int k = 0; k < 2; k++)
        {
          dp_RateConverter_state_t *rc
              = dp_RateConverter_create_matched_scaled (
                  rows[i].m / rows[i].sps, 1, DP_RC_PULSE_IANDD, 0.0, 1,
                  rows[i].m, 1024,
                  k ? DP_RC_ARM_SYMBOL : DP_RC_ARM_UNIT_NOISE);
          DP_REQUIRE (rc != NULL);
          got[k] = dp_RateConverter_get_data_eye (rc);
          DP_CHECK_NEAR (got[k], rows[i].data, 5e-4);
          DP_CHECK_NEAR (dp_RateConverter_get_lone_eye (rc), 0.0, 5e-4);
          dp_RateConverter_destroy (rc);
        }
      /* the two kinds scale the same arms, and the eye reads them at unit
         noise gain */
      DP_CHECK_NEAR (got[0], got[1], 1e-6);
    }
  /* Few arms: the power is averaged across each arm's width, finely
     enough to follow its kinks. Pinned as the eye's instant, in input samples:
     where outputs land exactly on an arm boundary, as here, the group delay
     and the eye each depend on the build's rounding (#3480), and the eye's
     instant does not. Four points an arm put it 0.0095 input samples later. */
  dp_RateConverter_state_t *few = dp_RateConverter_create_matched_scaled (
      1.0 / 33.65, 1, DP_RC_PULSE_IANDD, 0.0, 1, 1.0, 64,
      DP_RC_ARM_UNIT_NOISE);
  DP_REQUIRE (few != NULL);
  DP_CHECK_NEAR (dp_RateConverter_get_group_delay (few)
                     + dp_RateConverter_get_data_eye (few) * 33.65,
                 192.338277, 3e-3);
  dp_RateConverter_destroy (few);
  return 0;
}

/* The root-raised cosine's eyes. Its group delay names the arms' centroid,
 * not the pulse's center, so they are not zero; the neighbors barely move
 * them (a matched pulse leaks little), so the case for the span is small
 * and held tight: at span 4 a sum cut at three neighbors a side reads
 * 1.2e-4 later. The values are the tables' own, which
 * validate_ratesync_arm_choice holds to the converter's. */
static int
test_eyes_of_the_root_raised_cosine (void)
{
  static const struct
  {
    double sps, beta;
    size_t m, span;
    double data, lone;
  } rows[] = {
    { 16.0, 0.35, 2, 4, 0.02619, 0.02643 },
    { 4.0, 0.35, 2, 8, -0.00193, -0.00194 },
    { 67.3, 0.35, 4, 8, -0.01092, -0.01093 },
  };
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
          (double)rows[i].m / rows[i].sps, 1, DP_RC_PULSE_RRC, rows[i].beta,
          rows[i].span, (double)rows[i].m, 1024, DP_RC_ARM_UNIT_NOISE);
      DP_REQUIRE (rc != NULL);
      DP_CHECK_NEAR (dp_RateConverter_get_data_eye (rc), rows[i].data, 3e-5);
      DP_CHECK_NEAR (dp_RateConverter_get_lone_eye (rc), rows[i].lone, 3e-5);
      dp_RateConverter_destroy (rc);
    }
  return 0;
}

/* No optimum bank, no eye: NaN, never a number that reads as "at the
   designed position". */
static void
test_eyes_refused_without_optimum_arms (void)
{
  dp_RateConverter_state_t *rc[3] = {
    dp_RateConverter_create_matched (0.125, 1, DP_RC_PULSE_IANDD, 0.0, 1, 2.0,
                                     1024),
    dp_RateConverter_create (0.125, 1),
    dp_RateConverter_create_matched (0.125, 1, DP_RC_PULSE_RRC, 0.35, 8, 2.0,
                                     1024),
  };
  for (int i = 0; i < 3; i++)
    {
      DP_CHECK (rc[i] != NULL);
      if (!rc[i])
        continue;
      DP_CHECK (isnan (dp_RateConverter_get_data_eye (rc[i])));
      DP_CHECK (isnan (dp_RateConverter_get_lone_eye (rc[i])));
      dp_RateConverter_destroy (rc[i]);
    }
}

static void
test_pre_terminal_tap_on_a_cascade_with_no_fractional_tail (void)
{
  /* The pre-terminal tap has two code paths and only one of them runs on a
     matched cascade: MpskReceiver always plans a fractional terminal stage,
     so its `mf_in` validator never reaches the branch taken when the last
     stage is an integer decimator. A plain cascade at an integer rate is the
     shape that does, and the branch is the one where the AGC tap does NOT
     apply — the pre-terminal sample is the integer cascade's output as it
     stands.

     The invariant that makes it checkable: with a SINGLE stage there is no
     earlier stage to run, so `cur` is still the input and the tap must hand
     back exactly the sample that went in. Anything else means the tap is
     reading the wrong node.

     A power-of-two rate is what plans an integer tail: 1/12 gets a
     Resampler(1.3333) and would make this test vacuous. 0.25 is two
     halfbands, so it also covers the case where a non-terminal stage swallows
     the input between its decimation strobes and the tap correctly does NOT
     fire. */
  static const double rates[] = { 0.5, 0.25, 0.125, 1.0 / 32.0 };
  for (size_t rc_i = 0; rc_i < 2 * (sizeof rates / sizeof *rates); rc_i++)
    {
      size_t r    = rc_i / 2;
      int    comp = (int)(rc_i % 2); /* comp=1 adds the CIC's FIR trim */
      dp_RateConverter_state_t *a = dp_RateConverter_create (rates[r], comp);
      dp_RateConverter_state_t *b = dp_RateConverter_create (rates[r], comp);
      DP_CHECK (a && b);
      if (!a || !b)
        {
          dp_RateConverter_destroy (a);
          dp_RateConverter_destroy (b);
          continue;
        }
      /* Non-vacuity: this test means nothing if the planner gave us a
         fractional tail after all, so say so rather than passing quietly. */
      DP_CHECK (a->n_stages > 0);
      DP_CHECK (a->stage_types[a->n_stages - 1] != DP_RC_STAGE_RESAMP);

      {
        int    saw_tap = 0;
        size_t single  = (a->n_stages == 1);
        for (int i = 0; i < 512; i++)
          {
            float _Complex x = (float)(0.5 * cos (0.031 * i))
                               + (float)(0.5 * sin (0.017 * i)) * I;
            float _Complex ya[4], yb[4], pre = 12345.0f;
            int    n_pre = -1;
            size_t na    = dp_RateConverter_execute_ctrl_push_tap (
                a, x, 0.0, ya, 4, &pre, &n_pre);
            /* The NULL-tap wrapper must be the same filter: same outputs,
               and no crash when the tap pointers are absent. */
            size_t nb = dp_RateConverter_execute_ctrl_push (b, x, 0.0, yb, 4);
            DP_CHECK (na == nb);
            for (size_t k = 0; k < na; k++)
              DP_CHECK (ya[k] == yb[k]);

            DP_CHECK (n_pre == 0 || n_pre == 1);
            /* A terminal output cannot exist without the terminal stage
               having run, so an emission implies the tap fired. */
            if (na > 0)
              DP_CHECK (n_pre == 1);
            if (n_pre == 1)
              {
                saw_tap = 1;
                if (single)
                  DP_CHECK (pre == x);
              }
            else
              DP_CHECK (pre == 12345.0f); /* untouched when it did not fire */
          }
        DP_CHECK (saw_tap);
      }
      dp_RateConverter_destroy (a);
      dp_RateConverter_destroy (b);
    }
}

static void
test_matched_push_equals_block (void)
{
  /* The per-input streaming form is the one a closed loop can use; it has to
     agree with the cheap block form at constant ctrl or the loop and the
     open-loop path would be different filters. */
  const double sps[] = { 4.0, 17.333333333, 64.0 };
  for (size_t s = 0; s < 3; s++)
    {
      size_t          n = 0;
      float _Complex *x = _mf_tx (sps[s], 0.3, &n);
      float _Complex *y = calloc (n, sizeof *y);
      float _Complex *z = calloc (n, sizeof *z);
      DP_CHECK (x && y && z);
      if (!x || !y || !z)
        {
          free (x);
          free (y);
          free (z);
          continue;
        }
      dp_RateConverter_state_t *a = dp_RateConverter_create_matched (
          2.0 / sps[s], 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
      dp_RateConverter_state_t *b = dp_RateConverter_create_matched (
          2.0 / sps[s], 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
      dp_RateConverter_state_t *c = dp_RateConverter_create_matched (
          2.0 / sps[s], 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
      DP_CHECK (a && b && c);
      /* The AGC is ON for this comparison, which is the whole reason its tap
         is per-sample in BOTH paths. dp_agc_steps() would vectorise the block
         form and is documented as NOT bit-identical to the per-sample loop,
         so taking it would break this equality -- and with it the guarantee
         that the closed-loop (push) and open-loop (block) paths are the same
         filter. */
      if (a && b && c)
        {
          DP_CHECK (dp_RateConverter_enable_agc (a, 1e-3, 0.05) == DP_OK);
          DP_CHECK (dp_RateConverter_enable_agc (b, 1e-3, 0.05) == DP_OK);
          DP_CHECK (dp_RateConverter_enable_agc (c, 1e-3, 0.05) == DP_OK);
        }
      if (a && b && c)
        {
          size_t ny = dp_RateConverter_execute_ctrl (a, x, n, 0.0, y, n);
          size_t nz = 0;
          for (size_t i = 0; i < n; i++)
            nz += dp_RateConverter_execute_ctrl_push (b, x[i], 0.0, z + nz,
                                                      n - nz);
          int same = (ny == nz);
          for (size_t i = 0; same && i < nz; i++)
            same = (y[i] == z[i]);
          DP_CHECK (same);

          /* execute() on a matched cascade must be the SAME algorithm: the
             pulse bank is laid out for the unified accumulator, while
             dp_resamp_execute()'s decimating path is transposed-form and
             indexes arms the other way. */
          size_t nw    = dp_RateConverter_execute (c, x, n, z, n);
          int    same2 = (ny == nw);
          for (size_t i = 0; same2 && i < nw; i++)
            same2 = (y[i] == z[i]);
          DP_CHECK (same2);
        }
      dp_RateConverter_destroy (a);
      dp_RateConverter_destroy (b);
      dp_RateConverter_destroy (c);
      free (x);
      free (y);
      free (z);
    }
}

static void
test_matched_state_roundtrip (void)
{
  size_t          n = 0;
  float _Complex *x = _mf_tx (17.333333333, 0.2, &n);
  float _Complex *y = calloc (n, sizeof *y);
  float _Complex *z = calloc (n, sizeof *z);
  DP_CHECK (x && y && z);
  if (!x || !y || !z)
    {
      free (x);
      free (y);
      free (z);
      return;
    }

  dp_RateConverter_state_t *a = dp_RateConverter_create_matched (
      2.0 / 17.333333333, 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  dp_RateConverter_state_t *b = dp_RateConverter_create_matched (
      2.0 / 17.333333333, 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (a && b);
  if (a && b)
    {
      size_t half = n / 2;
      /* Run a to mid-stream, hand its state to a fresh b, and require the
         remainder to match bit-for-bit. */
      dp_RateConverter_execute (a, x, half, y, n);
      size_t nb = dp_RateConverter_state_bytes (a);
      void  *bl = malloc (nb);
      DP_CHECK (bl != NULL);
      if (bl)
        {
          dp_RateConverter_get_state (a, bl);
          DP_CHECK (dp_RateConverter_set_state (b, bl) == DP_OK);
          size_t na   = dp_RateConverter_execute (a, x + half, n - half, y, n);
          size_t nz   = dp_RateConverter_execute (b, x + half, n - half, z, n);
          int    same = (na == nz);
          for (size_t i = 0; same && i < nz; i++)
            same = (y[i] == z[i]);
          DP_CHECK (same);
          /* Envelope reject: a clobbered blob must not be reinterpreted. */
          ((char *)bl)[0] ^= 0xFF;
          DP_CHECK (dp_RateConverter_set_state (b, bl) == DP_ERR_INVALID);
          free (bl);
        }
    }
  dp_RateConverter_destroy (a);
  dp_RateConverter_destroy (b);
  free (x);
  free (y);
  free (z);
}

static void
test_agc_state_roundtrip_mid_convergence (void)
{
  /* Split while the AGC is still SEEDING. The seed's running mean and its two
     counters are live only inside that window, so a round-trip that splits
     after it cannot see them — and every other round-trip in this file
     splits at n/2, long past it. Cut at a handful of pre-terminal samples
     instead, which is where the state actually exists. */
  const double    sps = 4.0;
  size_t          n   = 0;
  float _Complex *x   = _mf_tx_beta (sps, _MF_BETA, 0.0, &n);
  float _Complex *y   = calloc (n, sizeof *y);
  float _Complex *z   = calloc (n, sizeof *z);
  DP_CHECK (x && y && z);
  if (!x || !y || !z)
    {
      free (x);
      free (y);
      free (z);
      return;
    }

  dp_RateConverter_state_t *a = dp_RateConverter_create_matched (
      2.0 / sps, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  dp_RateConverter_state_t *b = dp_RateConverter_create_matched (
      2.0 / sps, 0, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (a && b);
  if (a && b)
    {
      DP_CHECK (dp_RateConverter_enable_agc (a, 1e-3, 0.05) == DP_OK);
      DP_CHECK (dp_RateConverter_enable_agc (b, 1e-3, 0.05) == DP_OK);

      /* A short prefix: long enough that the loop has moved off unity,
         short enough that it is nowhere near settled. */
      size_t cut = n / 20;
      dp_RateConverter_execute (a, x, cut, y, n);
      /* Non-vacuous: the gain really is mid-flight at the split. */
      double g_cut = dp_RateConverter_agc_gain_db (a);
      DP_CHECK (g_cut != 0.0);
      DP_CHECK (fabs (g_cut) < 20.0);

      size_t nb = dp_RateConverter_state_bytes (a);
      void  *bl = malloc (nb);
      DP_CHECK (bl != NULL);
      if (bl)
        {
          dp_RateConverter_get_state (a, bl);
          DP_CHECK (dp_RateConverter_set_state (b, bl) == DP_OK);
          size_t na   = dp_RateConverter_execute (a, x + cut, n - cut, y, n);
          size_t nz   = dp_RateConverter_execute (b, x + cut, n - cut, z, n);
          int    same = (na == nz && na > 0);
          for (size_t i = 0; same && i < nz; i++)
            same = (y[i] == z[i]);
          DP_CHECK (same);
          ((char *)bl)[0] ^= 0xFF;
          DP_CHECK (dp_RateConverter_set_state (b, bl) == DP_ERR_INVALID);
          free (bl);
        }
    }
  dp_RateConverter_destroy (a);
  dp_RateConverter_destroy (b);
  free (x);
  free (y);
  free (z);
}

static void
test_matched_set_rate_keeps_pulse (void)
{
  /* set_rate() re-plans; the pulse is configuration, not part of the plan,
     so it must survive — including the always-append rule. */
  dp_RateConverter_state_t *m = dp_RateConverter_create_matched (
      2.0 / 17.333333333, 1, DP_RC_PULSE_RRC, _MF_BETA, _MF_SPAN, 2.0, 1024);
  DP_CHECK (m != NULL);
  if (m)
    {
      dp_RateConverter_set_rate (m, 2.0 / 64.0);
      char buf[64];
      DP_CHECK (m->stage_types[m->n_stages - 1] == DP_RC_STAGE_RESAMP);
      DP_CHECK (
          dp_RateConverter_stage_label (m, m->n_stages - 1, buf, sizeof buf));
      DP_CHECK (strstr (buf, "rrc") != NULL);
      /* Still folded, still no comp FIR stage. */
      DP_CHECK (dp_RateConverter_stage_label (m, 0, buf, sizeof buf));
      DP_CHECK (strstr (buf, "FIR") == NULL);
      dp_RateConverter_destroy (m);
    }
  /* The rectangle re-plans with its optimum arms' tables: rebuilt for the
     new plan, and the old ones freed once, with the old stages. A copy
     that carried the old tables into the rebuild freed them twice
     (glibc: "double free or corruption", abort). */
  dp_RateConverter_state_t *r = dp_RateConverter_create_matched_scaled (
      0.99, 0, DP_RC_PULSE_IANDD, 0.0, 1, 3.663, 1024, DP_RC_ARM_SYMBOL);
  DP_CHECK (r != NULL);
  if (r)
    {
      const double *c0 = r->ml_c;
      dp_RateConverter_set_rate (r, 0.5);
      DP_CHECK (r->ml_c != NULL && r->ml_dh != NULL);
      DP_CHECK (r->ml_c != c0);
      dp_RateConverter_set_rate (r, 0.125);
      DP_CHECK (r->ml_c != NULL && r->ml_dh != NULL);
      dp_RateConverter_destroy (r);
    }
}

/* A capped CIC must not cost the cascade its RATE.
 *
 * The plan caps a single CIC stage at DP_CIC_R_MAX and hands the residual to a
 * Resampler. That residual was gated on the matched-terminal flag alone, so a
 * plain RateConverter at a power-of-two D past the cap decimated by R and
 * claimed D -- twice the rate asked for at D = 8192, four times at 16384, with
 * no error and a plausible-looking output. Exactly the shape of failure that
 * cannot be seen from the sample stream.
 *
 * Checked as a RATIO of outputs to inputs against 1/D, which is the property
 * a caller depends on and the one the defect broke. The rates below straddle
 * the cap deliberately: at and under it the CIC does the whole job, past it
 * the residual stage has to exist. */
static void
test_capped_cic_still_delivers_the_requested_rate (void)
{
  static const double Ds[] = { 512.0, 2048.0, 4096.0, 8192.0, 16384.0 };
  size_t              i;

  for (i = 0; i < sizeof Ds / sizeof *Ds; i++)
    {
      double                    D  = Ds[i];
      dp_RateConverter_state_t *rc = dp_RateConverter_create (1.0 / D, 1);
      size_t                    n  = (size_t)(D * 40.0);
      float _Complex           *x, *o;
      size_t                    m;
      double                    got;

      DP_CHECK (rc != NULL);
      if (!rc)
        continue;
      x = (float _Complex *)malloc (n * sizeof *x);
      o = (float _Complex *)malloc (n * sizeof *o);
      DP_CHECK (x != NULL && o != NULL);
      if (!x || !o)
        {
          free (x);
          free (o);
          dp_RateConverter_destroy (rc);
          continue;
        }
      /* Well inside the CIC's +-2.0 input bound, so this measures the RATE
         and not the clip. */
      for (m = 0; m < n; m++)
        x[m] = 0.25f + 0.0f * I;
      m   = dp_RateConverter_execute (rc, x, n, o, n);
      got = (double)m / (double)n;
      /* 2% covers the cascade's startup transient at these lengths; the
         defect was a factor of 2, 4 and 8, so the tolerance is nowhere near
         it. Verified by sabotage: re-gating the residual takes this red. */
      DP_CHECK_MSG (fabs (got - 1.0 / D) <= 0.02 / D, "capped CIC lost rate");
      free (x);
      free (o);
      dp_RateConverter_destroy (rc);
    }
}

/* The cap itself: dp_cic_create refuses past DP_CIC_R_MAX, and the planner
 * never asks. Both halves matter -- a cap the planner honours while the
 * constructor does not is one bad call site away from the accumulator it
 * protects. */
static void
test_cic_ratio_is_capped_at_both_layers (void)
{
  {
    /* One create, asserted AND released. The assertion used to be its own
       throwaway `dp_cic_create(...) != NULL`, which proved the same thing and
       leaked the state it proved. */
    dp_cic_state_t *c = dp_cic_create (DP_CIC_R_MAX);
    DP_CHECK (c != NULL);
    if (c)
      dp_cic_destroy (c);
  }
  DP_CHECK (dp_cic_create (DP_CIC_R_MAX * 2u) == NULL);
  DP_CHECK (dp_cic_create (DP_CIC_R_MAX * 4u) == NULL);
}

/* A block too long to size is refused, the state untouched.
 *
 * A cascade grows two ping-pong buffers of n_in complex samples. n_in =
 * 2^(w-3) is 2^w bytes, which used to wrap to two 0-byte buffers the first
 * stage then wrote into. Both block forms now return 0 before reading any
 * input. 1/12 is CIC(16) + Resampler, a cascade ending in the Resampler, so
 * the buffers are used and execute_ctrl takes its own path. The positive
 * control: the same object then runs a sane block bit-exact against a fresh
 * twin, so the refusal came from the wrapping length and freed nothing the
 * next call needs. */
static int
test_huge_block_refused (void)
{
  enum
  {
    N = 512
  };
  const size_t wrap = SIZE_MAX / sizeof (float _Complex) + 1u;
  float _Complex x[N], ya[N], yb[N];
  for (int k = 0; k < N; k++)
    x[k] = CMPLXF ((float)cos (0.05 * k), (float)sin (0.03 * k));

  dp_RateConverter_state_t *a = dp_RateConverter_create (1.0 / 12.0, 0);
  dp_RateConverter_state_t *b = dp_RateConverter_create (1.0 / 12.0, 0);
  DP_REQUIRE (a && b);
  DP_REQUIRE (a->n_stages > 1
              && a->stage_types[a->n_stages - 1] == DP_RC_STAGE_RESAMP);
  DP_CHECK (dp_RateConverter_execute (a, x, wrap, ya, N) == 0);
  DP_CHECK (dp_RateConverter_execute_ctrl (a, x, wrap, 0.0, ya, N) == 0);

  size_t na = dp_RateConverter_execute (a, x, N, ya, N);
  size_t nb = dp_RateConverter_execute (b, x, N, yb, N);
  DP_CHECK (na > 0 && na == nb);
  DP_CHECK (memcmp (ya, yb, na * sizeof ya[0]) == 0);
  na = dp_RateConverter_execute_ctrl (a, x, N, 0.0, ya, N);
  nb = dp_RateConverter_execute_ctrl (b, x, N, 0.0, yb, N);
  DP_CHECK (na > 0 && na == nb);
  DP_CHECK (memcmp (ya, yb, na * sizeof ya[0]) == 0);
  dp_RateConverter_destroy (a);
  dp_RateConverter_destroy (b);
  return 0;
}

/* The worst of `m * rate - outputs` over the call boundaries of one feed:
 * a fresh converter of @p row's plan fed @p n zeros, one sample a call
 * (@p rng NULL, so every m is a boundary) or in seeded random calls of
 * 1..257. In outputs. */
static double
count_lag_measured (double rate, int compensate, int matched, size_t n,
                    uint32_t *rng)
{
  dp_RateConverter_state_t *rc
      = matched ? dp_RateConverter_create_matched (rate, 0, DP_RC_PULSE_RRC,
                                                   0.35, 4, 4.0, 32)
                : dp_RateConverter_create (rate, compensate);
  if (!rc)
    return 1e9;
  static float _Complex in[257], out[1024];
  size_t got = 0, m = 0;
  double worst = -1e9;
  while (m < n)
    {
      size_t c = rng ? 1 + dp_xs32 (rng) % 257u : 1;
      if (c > n - m)
        c = n - m;
      got += dp_RateConverter_execute (rc, in, c, out, 1024);
      m += c;
      const double lag = (double)m * rate - (double)got;
      if (lag > worst)
        worst = lag;
    }
  dp_RateConverter_destroy (rc);
  return worst;
}

/* The miss, in input samples, between where a tone at `f` cycles an input
 * sample says the converter's content sits and the delay `D` it reports. A
 * complex tone comes out as exp (j 2 pi f (k / rate - D)), so the output's
 * own phase gives D modulo 1 / f, and a passband gain error cannot move it
 * (a ramp's level would). The outputs are rotated back by the predicted
 * phase and summed over the middle half, clear of both ends: the sum's
 * angle is the mean miss, which is what a group delay is, and one output's
 * own scatter about it (a CIC's quantizer, a bank's arm) is not in it. */
static double
group_delay_miss (dp_RateConverter_state_t *rc, double rate, double D,
                  double f)
{
  const size_t    n   = (size_t)(12000.0 / rate);
  const size_t    cap = (size_t)((double)n * rate) + 64;
  float _Complex *x   = malloc (n * sizeof *x);
  float _Complex *y   = malloc (cap * sizeof *y);
  DP_REQUIRE (x != NULL && y != NULL);
  for (size_t i = 0; i < n; i++)
    x[i] = 0.25f * cexpf ((float)(2.0 * M_PI * fmod (f * (double)i, 1.0)) * I);
  dp_RateConverter_reset (rc);
  const size_t m      = dp_RateConverter_execute (rc, x, n, y, cap);
  double _Complex acc = 0.0;
  DP_CHECK (m > 1000);
  for (size_t k = m / 4; k < 3 * m / 4; k++)
    acc += (double _Complex)y[k]
           * cexp (-2.0 * M_PI * fmod (f * ((double)k / rate - D), 1.0) * I);
  free (x);
  free (y);
  DP_CHECK (cabs (acc) > 0.0);
  return fabs (carg (acc) / (2.0 * M_PI) / f);
}

/* dp_RateConverter_get_group_delay() against the delay a tone actually
 * sees, on every kind of plan the planner builds: one resampler (the two
 * 415.1-B-1 front-end ratios, 11 MSa/s from twice 4.0913 and twice 3.2147
 * Mcps, and a decimating one), one and two halfbands, a CIC alone and with
 * its droop compensator, a CIC then a resampler that interpolates and one
 * that decimates, and matched plans of each shape for both pulses, with
 * the compensator folded into the bank and without. Two tones a row, 0.002
 * and 0.0025 cycles an OUTPUT sample: one fixes the delay modulo 500
 * outputs and the other modulo 400, so a figure wrong by a whole number of
 * either still misses. Held to 0.005 of an output sample. The tones are
 * that slow because the figure is the delay at low frequency and a
 * truncated root-raised cosine's arms are not symmetric, so their delay
 * moves with frequency: at 0.005 cycles an output it is up to 0.008
 * outputs from the figure, and the plain and rectangle rows do not move.
 * Sabotages, each shown red on the rows named:
 *   the halfband's delay as num_taps / 2           -> every halfband row;
 *   the CIC's delay as 0                           -> every CIC row;
 *   the compensator's center dropped               -> the plain comp rows;
 *   a later stage not scaled by the rate before it -> every row of two or
 *                                                     more stages;
 *   the matched terminal read as the plain one
 *   (dp_resamp_get_execute_delay)                  -> every matched row;
 *   the matched terminal's one input dropped       -> every matched row;
 *   the bank's delay read from arm 0 alone         -> the matched rows
 *                                                     whose terminal rate
 *                                                     is not 1 (five). */
static int
test_group_delay_is_the_signal_delay (void)
{
  static const struct
  {
    double rate;
    int    compensate;
    int    pulse; /* DP_RC_PULSE_NONE: a plain plan */
  } rows[] = {
    { 11.0e6 / (2.0 * 4.0913e6), 0, DP_RC_PULSE_NONE },
    { 11.0e6 / (2.0 * 3.2147e6), 0, DP_RC_PULSE_NONE },
    { 0.83, 0, DP_RC_PULSE_NONE },
    { 0.5, 0, DP_RC_PULSE_NONE },
    { 0.25, 0, DP_RC_PULSE_NONE },
    { 0.125, 0, DP_RC_PULSE_NONE },
    { 0.125, 1, DP_RC_PULSE_NONE },
    { 1.0 / 12.0, 0, DP_RC_PULSE_NONE },
    { 1.0 / 12.0, 1, DP_RC_PULSE_NONE },
    { 0.0588235, 0, DP_RC_PULSE_NONE },
    { 0.028, 1, DP_RC_PULSE_NONE },
    { 0.0125, 0, DP_RC_PULSE_NONE },
    { 1.0, 0, DP_RC_PULSE_RRC },
    { 0.8, 0, DP_RC_PULSE_RRC },
    { 0.5, 0, DP_RC_PULSE_RRC },
    { 0.3, 0, DP_RC_PULSE_RRC },
    { 0.25, 0, DP_RC_PULSE_RRC },
    { 4.0 / 17.333, 1, DP_RC_PULSE_RRC },
    { 0.125, 1, DP_RC_PULSE_RRC },
    { 0.0625, 0, DP_RC_PULSE_RRC },
    { 0.0625, 1, DP_RC_PULSE_RRC },
    { 2.0 / 17.333, 1, DP_RC_PULSE_RRC },
    { 1.0, 1, DP_RC_PULSE_IANDD },
    { 0.5, 1, DP_RC_PULSE_IANDD },
    { 0.25, 1, DP_RC_PULSE_IANDD },
    { 4.0 / 17.333, 1, DP_RC_PULSE_IANDD },
    { 0.0625, 1, DP_RC_PULSE_IANDD },
    { 4.0 / 67.3, 1, DP_RC_PULSE_IANDD },
  };
  for (size_t r = 0; r < sizeof rows / sizeof *rows; r++)
    {
      const double              rate = rows[r].rate;
      dp_RateConverter_state_t *rc
          = rows[r].pulse == DP_RC_PULSE_NONE
                ? dp_RateConverter_create (rate, rows[r].compensate)
                : dp_RateConverter_create_matched (rate, rows[r].compensate,
                                                   rows[r].pulse, 0.35, 8, 4.0,
                                                   1024);
      DP_REQUIRE (rc != NULL);
      const double D = dp_RateConverter_get_group_delay (rc);
      DP_CHECK (isfinite (D) && D > 0.0);
      const double a = group_delay_miss (rc, rate, D, 0.002 * rate);
      const double b = group_delay_miss (rc, rate, D, 0.0025 * rate);
      printf ("  group delay at rate %.5f, comp %d, pulse %d, %d stage(s): "
              "%.3f input samples, miss %.4f and %.4f outputs\n",
              rate, rows[r].compensate, rows[r].pulse,
              (int)dp_RateConverter_num_stages (rc), D, a * rate, b * rate);
      DP_CHECK (a * rate < 0.005);
      DP_CHECK (b * rate < 0.005);
      dp_RateConverter_destroy (rc);
    }
  return 0;
}

/* dp_RateConverter_get_memory() against a converter fed two unit samples
 * and then zeros (one on each of a halfband's two lines): every output
 * from index ceil ((memory + 1) * rate) + 1 on, the memory past the second
 * of them, is exactly zero (the impulse has left every delay line, and so has
 * a CIC's startup burst, doppler#3365), and the last output that is not zero
 * sits past 0.4 of the memory on the input's timeline, so the figure is the
 * memory and not a loose ceiling over it. Each kind of plan the
 * group-delay rows cover.
 * Sabotages, each shown red on the rows named: the halfband as N - 1
 * inputs -> the four rows with a halfband; the CIC's term as 1 -> three
 * of the plain CIC rows; the compensator's taps dropped -> the three plain
 * comp rows; the plain decimator's registers counted at the input rate ->
 * the 0.51 row; a later stage not scaled -> seven rows of two or more
 * stages; half the Resampler's taps -> thirteen rows. The CIC's term at
 * half is NOT caught: the one output of slack is a whole ratio of inputs,
 * so the row cannot tell DP_CIC_N (R - 1) + 1 from half of it. */
static int
test_memory_is_when_the_start_has_left (void)
{
  static const struct
  {
    double rate;
    int    compensate;
    int    pulse;
  } rows[] = {
    { 1.7, 0, DP_RC_PULSE_NONE },
    { 0.83, 0, DP_RC_PULSE_NONE },
    { 0.51, 0, DP_RC_PULSE_NONE },
    { 0.5, 0, DP_RC_PULSE_NONE },
    { 0.25, 0, DP_RC_PULSE_NONE },
    { 0.125, 0, DP_RC_PULSE_NONE },
    { 0.125, 1, DP_RC_PULSE_NONE },
    { 1.0 / 12.0, 1, DP_RC_PULSE_NONE },
    { 0.0588235, 0, DP_RC_PULSE_NONE },
    { 0.028, 1, DP_RC_PULSE_NONE },
    { 1.0, 0, DP_RC_PULSE_RRC },
    { 0.8, 0, DP_RC_PULSE_RRC },
    { 0.25, 0, DP_RC_PULSE_RRC },
    { 4.0 / 17.333, 1, DP_RC_PULSE_RRC },
    { 0.0625, 1, DP_RC_PULSE_RRC },
    { 0.5, 1, DP_RC_PULSE_IANDD },
    { 4.0 / 17.333, 1, DP_RC_PULSE_IANDD },
    { 0.0625, 1, DP_RC_PULSE_IANDD },
    { 4.0 / 67.3, 1, DP_RC_PULSE_IANDD },
  };
  for (size_t r = 0; r < sizeof rows / sizeof *rows; r++)
    {
      const double              rate = rows[r].rate;
      dp_RateConverter_state_t *rc
          = rows[r].pulse == DP_RC_PULSE_NONE
                ? dp_RateConverter_create (rate, rows[r].compensate)
                : dp_RateConverter_create_matched (rate, rows[r].compensate,
                                                   rows[r].pulse, 0.35, 8, 4.0,
                                                   1024);
      DP_REQUIRE (rc != NULL);
      const double mem = dp_RateConverter_get_memory (rc);
      DP_CHECK (isfinite (mem) && mem > 0.0);
      /* the last input that is not zero is index 1 */
      const size_t    clean = (size_t)ceil ((mem + 1.0) * rate) + 1;
      const size_t    n     = (size_t)(3.0 * mem) + 64;
      const size_t    cap   = (size_t)((double)n * rate) + 64;
      float _Complex *x     = calloc (n, sizeof *x);
      float _Complex *y     = malloc (cap * sizeof *y);
      DP_REQUIRE (x != NULL && y != NULL);
      x[0]              = 1.0f; /* one on each of a halfband's two lines */
      x[1]              = 1.0f;
      const size_t m    = dp_RateConverter_execute (rc, x, n, y, cap);
      size_t       last = 0;
      for (size_t k = 0; k < m; k++)
        if (y[k] != 0.0f)
          last = k;
      printf ("  memory at rate %.5f, comp %d, pulse %d: %.1f inputs, clean "
              "from output %zu, last nonzero %zu of %zu\n",
              rate, rows[r].compensate, rows[r].pulse, mem, clean, last, m);
      DP_CHECK (m > clean);
      DP_CHECK (last < clean);
      DP_CHECK ((double)(last + 1) / rate > 0.4 * mem);
      free (x);
      free (y);
      dp_RateConverter_destroy (rc);
    }
  return 0;
}

/* dp_RateConverter_get_count_lag() against the count, at every call size:
 * fed one sample a call, the worst of `m * rate - outputs` over every m,
 * in outputs, must be at most the computed lag (times the rate) and within
 * a hundredth of an output of it (of 0 where the count runs ahead) -- the
 * bound is reached, not just respected; fed in seeded random calls of
 * 1..257, the worst at every call boundary must still be at most it. One
 * rate per plan: Resampler decimating and interpolating, one and two
 * halfbands, CIC alone, CIC with its droop compensator, CIC then
 * Resampler, and matched cascades (their terminal runs the push path, never
 * behind), one of them two halfbands and a rate-1 terminal. Sabotages:
 * count the halfband as 0 -> the 0.5, 0.25 and matched 0.25 rows; drop the
 * Resampler's term -> the decimating Resampler rows; scale a later stage
 * by the wrong rate -> the CIC + Resampler rows; give the matched terminal
 * the decimator's term -> the matched 0.3 and 0.0588 rows. */
static int
test_count_lag_matches_the_count (void)
{
  static const struct
  {
    double rate;
    int    compensate, matched;
  } rows[] = { { 0.91, 0, 0 },       { 0.51, 0, 0 },      { 1.01, 0, 0 },
               { 1.5, 0, 0 },        { 3.7, 0, 0 },       { 0.5, 0, 0 },
               { 0.25, 0, 0 },       { 0.125, 0, 0 },     { 0.125, 1, 0 },
               { 1.0 / 12.0, 1, 0 }, { 0.0588235, 0, 0 }, { 0.028, 0, 0 },
               { 0.0125, 0, 0 },     { 0.3, 0, 1 },       { 0.0588235, 0, 1 },
               { 0.25, 0, 1 } };
  for (size_t r = 0; r < sizeof rows / sizeof rows[0]; r++)
    {
      const double rate = rows[r].rate;
      const size_t n    = (size_t)(400.0 / (rate < 1.0 ? rate : 1.0));
      dp_RateConverter_state_t *rc
          = rows[r].matched
                ? dp_RateConverter_create_matched (rate, 0, DP_RC_PULSE_RRC,
                                                   0.35, 4, 4.0, 32)
                : dp_RateConverter_create (rate, rows[r].compensate);
      DP_REQUIRE (rc != NULL);
      const double computed = dp_RateConverter_get_count_lag (rc) * rate;
      dp_RateConverter_destroy (rc);
      const double one = count_lag_measured (rate, rows[r].compensate,
                                             rows[r].matched, n, NULL);
      uint32_t     rng = 0x2974u + (uint32_t)r;
      const double any = count_lag_measured (rate, rows[r].compensate,
                                             rows[r].matched, 4 * n, &rng);
      /* A stage that is never behind can run ahead (negative): the bound
         it is held to is then 0. */
      const double reached = one > 0.0 ? one : 0.0;
      const int    ok      = one <= computed + 1e-9 && any <= computed + 1e-9
                             && computed - reached <= 0.01;
      if (!ok)
        printf ("  rate %.6g comp %d matched %d: lag %.4f outputs, "
                "measured %.4f one a call, %.4f random calls\n",
                rate, rows[r].compensate, rows[r].matched, computed, one, any);
      DP_CHECK (ok);
    }
  return 0;
}

/* c is the factor from the bank's own output to the unit-noise arm, for
   every pulse on either optimum kind: c y passes white input noise at unit
   power. Whole decimations, so every output reads arm 0: nothing ahead of
   the bank, and a CIC with its droop folded in. On the sampled arms
   neither pulse has a table.

   Sabotage, each shown red: the root-raised cosine given no tables; given
   them on the sampled arms too; its c from the arm's own energy (R = I);
   the rectangle at unit noise storing the symbol arm's sqrt(q'R^-1 q). */
static int
test_c_is_the_banks_own_unit_noise_factor (void)
{
  static const int    pulse[] = { DP_RC_PULSE_IANDD, DP_RC_PULSE_RRC };
  static const int    arms[]  = { DP_RC_ARM_SYMBOL, DP_RC_ARM_UNIT_NOISE };
  static const double rate[]  = { 1.0, 0.0625 };
  /* the matched filter correlates its outputs over about the 4 samples of
     a symbol, so 2^17 of them are some 2^15 independent powers: a standard
     error of 0.55%, and 2% is over three */
  const size_t no = (size_t)1 << 17;
  for (size_t pi = 0; pi < 2; pi++)
    {
      dp_RateConverter_state_t *s = dp_RateConverter_create_matched (
          0.0625, 1, pulse[pi], _MF_BETA, _MF_SPAN, 4.0, 1024);
      DP_REQUIRE (s != NULL);
      DP_CHECK (s->ml_c == NULL && s->ml_dh == NULL);
      DP_CHECK (dp_RateConverter_has_derivative (s) == 0);
      dp_RateConverter_destroy (s);
    }
  for (size_t pi = 0; pi < 2; pi++)
    for (size_t si = 0; si < 2; si++)
      for (size_t ri = 0; ri < 2; ri++)
        {
          dp_RateConverter_state_t *r
              = dp_RateConverter_create_matched_scaled (rate[ri], 1, pulse[pi],
                                                        _MF_BETA, _MF_SPAN,
                                                        4.0, 1024, arms[si]);
          const size_t    M = (size_t)((double)no / rate[ri]);
          float _Complex *x = malloc (M * sizeof *x);
          float _Complex *y = malloc ((no + 64) * sizeof *y);
          DP_REQUIRE (r && x && y);
          DP_REQUIRE (r->ml_c != NULL && r->ml_dh != NULL);
          uint32_t st = 0x1234u;
          for (size_t k = 0; k < M; k++)
            x[k] = dp_cgauss (&st);
          const size_t m = dp_RateConverter_execute (r, x, M, y, no + 64);
          double       p = 0.0;
          for (size_t k = 256; k < m; k++)
            p += (double)(crealf (y[k]) * crealf (y[k])
                          + cimagf (y[k]) * cimagf (y[k]));
          p /= (double)(m - 256);
          const double c    = r->ml_c[0];
          const double unit = p * c * c;
          printf ("  c: %s %s rate %g: c %.4f, c y passes white noise at "
                  "power %.4f\n",
                  pulse[pi] == DP_RC_PULSE_RRC ? "rrc" : "rect",
                  arms[si] == DP_RC_ARM_UNIT_NOISE ? "unit-noise" : "symbol",
                  rate[ri], c, unit);
          DP_CHECK (fabs (unit - 1.0) < 0.02);
          /* the sampled bank is not rescaled, so its factor is not 1 under
             either kind; the rectangle's at unit noise is */
          if (pulse[pi] == DP_RC_PULSE_RRC)
            DP_CHECK (fabs (c - 1.0) > 0.1);
          else if (arms[si] == DP_RC_ARM_UNIT_NOISE)
            DP_CHECK (c == 1.0);
          free (x);
          free (y);
          dp_RateConverter_destroy (r);
        }
  return 0;
}

/* The derivative arms of both pulses: dh, the unit-noise arm's derivative
   in the timing, per symbol, on plans with nothing, two halfbands and a
   CIC ahead of the bank.

   tau's sign, for both: positive when the symbol arrives LATER than the
   arm assumes. So dh' s is positive while the instant read is before the
   symbol's center (it arrives later than the instant) and negative past
   it.

   The size is held to the bank's own rows: c b differenced across arms,
   an arm being 1 / (np bank_sps) of a symbol. The root-raised cosine is
   smooth, so adjacent arms; the rectangle's arm moves with an edge's share
   of one input interval, so the 1/64 of a bank sample its dh is defined
   over, 16 arms of 1024.

   Sabotage, each shown red, for each pulse's builder: dh without the
   samples-a-symbol factor; dh with its sign turned. And the rectangle's
   arm differenced before it is scaled to unit noise; a sampled pulse's
   noise gain barely moves from arm to arm, so that one is not seen on the
   root-raised cosine. */
static int
test_derivative_arms (void)
{
  /* whole decimations, so every output reads arm 0 */
  static const double rate[]  = { 1.0, 0.25, 0.0625 };
  static const int    pulse[] = { DP_RC_PULSE_RRC, DP_RC_PULSE_IANDD };
  for (size_t pi = 0; pi < 2; pi++)
    {
      const int    rrc  = pulse[pi] == DP_RC_PULSE_RRC;
      const char  *name = rrc ? "rrc" : "rect";
      const size_t step = rrc ? 1u : 16u;
      for (size_t i = 0; i < sizeof rate / sizeof *rate; i++)
        {
          dp_RateConverter_state_t *r
              = dp_RateConverter_create_matched_scaled (
                  rate[i], 1, pulse[pi], _MF_BETA, _MF_SPAN, 4.0, 1024,
                  DP_RC_ARM_SYMBOL);
          DP_REQUIRE (r != NULL);
          DP_REQUIRE (r->ml_c != NULL && r->ml_dh != NULL);
          const dp_resamp_state_t *rs
              = (const dp_resamp_state_t *)r->stage_ptrs[r->n_stages - 1];
          const size_t nt = rs->num_taps, np = r->num_phases;
          const double per   = (double)np * r->bank_sps / (2.0 * (double)step);
          double       worst = 0.0, top = 0.0;
          for (size_t a = step; a + step < np; a++)
            for (size_t t = 0; t < nt; t++)
              {
                const size_t hi = a + step, lo = a - step;
                const double dd
                    = (r->ml_c[hi] * (double)rs->bank[hi * nt + t]
                       - r->ml_c[lo] * (double)rs->bank[lo * nt + t])
                      * per;
                const double d = (double)r->ml_dh[a * nt + t];
                if (fabs (dd - d) > worst)
                  worst = fabs (dd - d);
                if (fabs (d) > top)
                  top = fabs (d);
              }
          printf ("  %s: rate %g, dh against the arms' central difference: "
                  "%.2e of its largest tap\n",
                  name, rate[i], worst / top);
          /* the bank is single precision: 2^-24 of a tap, differenced over
             two arms, is under 1e-3 of the derivative's largest */
          DP_CHECK (top > 0.0 && worst < 1e-3 * top);
          dp_RateConverter_destroy (r);
        }

      /* the sign: a lone symbol centered at c0, in input sample indices.
         An output reads the input the group delay before it. */
      const double              sps = 4.0, c0 = 200.0;
      dp_RateConverter_state_t *r = dp_RateConverter_create_matched_scaled (
          1.0, 0, pulse[pi], _MF_BETA, _MF_SPAN, sps, 1024, DP_RC_ARM_SYMBOL);
      DP_REQUIRE (r != NULL);
      const dp_resamp_state_t *rs
          = (const dp_resamp_state_t *)r->stage_ptrs[r->n_stages - 1];
      const size_t nt    = rs->num_taps;
      const double delay = dp_RateConverter_get_group_delay (r);
      /* the rectangle's sample i is the symbol's share of [i, i + 1), so
         its center in sample indices is half a sample earlier */
      const double mid = rrc ? c0 : c0 - 0.5;
      for (int side = -1; side <= 1; side += 2)
        {
          const size_t n  = (size_t)llround (mid + delay + side);
          double       dy = 0.0;
          /* the newest input output n reads, from the converter's own
             response: nothing ahead of the bank, so tap t reads
             newest - t */
          double *h = malloc (dp_RateConverter_response_len (r) * sizeof *h);
          int64_t newest = 0;
          DP_REQUIRE (h != NULL);
          DP_REQUIRE (dp_RateConverter_response (r, n, 1, h, &newest)
                      == DP_OK);
          free (h);
          for (size_t t = 0; t < nt && (int64_t)t <= newest; t++)
            {
              const double i = (double)(newest - (int64_t)t);
              double       x;
              if (rrc)
                x = dp_wfm_rrc_h ((i - c0) / sps, _MF_BETA);
              else
                x = fmax (0.0, fmin (i + 1.0, c0 + 0.5 * sps)
                                   - fmax (i, c0 - 0.5 * sps));
              dy += (double)r->ml_dh[t] * x;
            }
          printf ("  %s: reading %+d samples from the center, dh' s %+.3f\n",
                  name, side, dy);
          DP_CHECK (side < 0 ? dy > 0.1 : dy < -0.1);
        }
      dp_RateConverter_destroy (r);
    }
  return 0;
}

/* The plan's response, derived: on every kind of matched plan the outputs
   of a random input are the response's sums over that input. One stage,
   halfbands, a CIC with its compensator folded into the bank, whole and
   not whole decimations, one to four outputs a symbol, both pulses.
     The input is under the CIC's clip and far above its step, and the
   bound is what the response says it leaves out: single precision.
     Sabotages, each shown red: the halfband's delay tap one input off; the
   CIC with three boxcars for four; its output formed one input early; the
   bank's taps read newest-last; the arm taken from the next output's
   phase; the whole inputs of an output interval left out of the load. */
static void
test_response (void)
{
  static const struct
  {
    double sps, m;
    int    pulse;
  } plan[] = {
    { 4.0, 4.0, DP_RC_PULSE_IANDD },   { 4.0, 2.0, DP_RC_PULSE_RRC },
    { 5.0, 4.0, DP_RC_PULSE_IANDD },   { 8.0, 4.0, DP_RC_PULSE_IANDD },
    { 8.0, 2.0, DP_RC_PULSE_RRC },     { 17.333, 4.0, DP_RC_PULSE_RRC },
    { 32.0, 4.0, DP_RC_PULSE_IANDD },  { 64.0, 4.0, DP_RC_PULSE_RRC },
    { 67.3, 4.0, DP_RC_PULSE_IANDD },  { 67.3, 2.0, DP_RC_PULSE_RRC },
    { 300.0, 4.0, DP_RC_PULSE_IANDD },
  };
  /* a plain plan has no matched terminal stage and no response here */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create (0.3, 1);
    DP_CHECK (rc != NULL);
    if (rc)
      {
        double  h[4] = { 7.0, 7.0, 7.0, 7.0 };
        int64_t nw   = -7;
        DP_CHECK (dp_RateConverter_response_len (rc) == 0);
        DP_CHECK (dp_RateConverter_response (rc, 0, 1, h, &nw)
                  == DP_ERR_INVALID);
        DP_CHECK (h[0] == 7.0 && nw == -7);
      }
    dp_RateConverter_destroy (rc);
  }
  /* the header's example, as written there */
  {
    dp_RateConverter_state_t *rc = dp_RateConverter_create_matched (
        4.0 / 8.0, 1, DP_RC_PULSE_IANDD, 0.35, 8, 4.0, 1024);
    DP_CHECK (rc != NULL);
    if (rc)
      {
        double  h[64];
        int64_t nw = 0;
        DP_CHECK (dp_RateConverter_response_len (rc) == 48);
        DP_CHECK (dp_RateConverter_response (rc, 100, 1, h, &nw) == DP_OK);
        printf ("  response: the header's example reads %zu %lld\n",
                dp_RateConverter_response_len (rc), (long long)nw);
        DP_CHECK (nw == 199);
      }
    dp_RateConverter_destroy (rc);
  }
  for (size_t pi = 0; pi < sizeof plan / sizeof *plan; pi++)
    {
      const double              sps = plan[pi].sps, rate = plan[pi].m / sps;
      dp_RateConverter_state_t *rc = dp_RateConverter_create_matched (
          rate, 1, plan[pi].pulse, 0.35, 8, plan[pi].m, 1024);
      DP_CHECK (rc != NULL);
      if (!rc)
        continue;
      int has_cic = 0;
      for (int i = 0; i < rc->n_stages; i++)
        has_cic |= rc->stage_types[i] == DP_RC_STAGE_CIC;
      const size_t len = dp_RateConverter_response_len (rc);
      enum
      {
        NK = 97 /* outputs compared: not a multiple of any arm cycle */
      };
      /* past the plan's own start, and far enough in for a full response */
      const uint64_t k0
          = (uint64_t)ceil ((dp_RateConverter_get_memory (rc) + (double)len)
                            * rate)
            + 8u;
      const size_t    n_in = (size_t)((double)(k0 + NK + 8u) / rate) + 16u;
      float _Complex *x    = malloc (n_in * sizeof *x);
      float _Complex *y    = malloc ((size_t)(k0 + NK + 64u) * sizeof *y);
      double         *h    = malloc ((size_t)NK * len * sizeof *h);
      int64_t         newest[NK];
      DP_CHECK (len > 0 && x != NULL && y != NULL && h != NULL);
      if (len && x && y && h)
        {
          uint32_t st = 0x5eedu + (uint32_t)pi;
          for (size_t i = 0; i < n_in; i++)
            {
              const float re = (float)(dp_xs32 (&st) / 4294967296.0 - 0.5);
              const float im = (float)(dp_xs32 (&st) / 4294967296.0 - 0.5);
              x[i]           = CMPLXF (re, im);
            }
          size_t ny = 0;
          float _Complex o[8];
          for (size_t i = 0; i < n_in; i++)
            {
              size_t g
                  = dp_RateConverter_execute_ctrl_push (rc, x[i], 0.0, o, 8);
              for (size_t q = 0; q < g && ny < k0 + NK + 64u; q++)
                y[ny++] = o[q];
            }
          DP_CHECK (ny >= k0 + NK);
          DP_CHECK (dp_RateConverter_response (rc, k0, NK, h, newest)
                    == DP_OK);
          double worst = 0.0, pw = 0.0;
          for (size_t k = 0; k < NK && ny >= k0 + NK; k++)
            {
              double re = 0.0, im = 0.0;
              DP_CHECK (newest[k] >= (int64_t)len - 1
                        && newest[k] < (int64_t)n_in);
              if (newest[k] < (int64_t)len - 1 || newest[k] >= (int64_t)n_in)
                continue;
              for (size_t j = 0; j < len; j++)
                {
                  re += h[k * len + j]
                        * (double)crealf (x[(size_t)newest[k] - j]);
                  im += h[k * len + j]
                        * (double)cimagf (x[(size_t)newest[k] - j]);
                }
              double dr = re - (double)crealf (y[k0 + k]);
              double di = im - (double)cimagf (y[k0 + k]);
              double d  = sqrt (dr * dr + di * di);
              pw += re * re + im * im;
              if (d > worst)
                worst = d;
            }
          double rms = sqrt (pw / (double)NK);
          printf ("  response: sps %.3f m %.0f pulse %d, %d stage(s)%s, %zu "
                  "taps, output off by %.2e of rms %.3f\n",
                  sps, plan[pi].m, plan[pi].pulse, rc->n_stages,
                  has_cic ? " with a CIC" : "", len, worst, rms);
          DP_CHECK (rms > 0.01);
          /* Single precision over the taps, with a CIC or without: a
             CIC's word is far finer than a float at this level. */
          DP_CHECK (worst < 1e-6);
        }
      free (x);
      free (y);
      free (h);
      dp_RateConverter_destroy (rc);
    }
}

/* The word a converter gives its CIC stages: the setting reaches every
   CIC the plan has and every CIC a re-plan builds, the bound and the step
   read back through the converter, and both settings travel in the blob.
     Sabotages, each shown red: the setting not applied to the stages; a
   re-plan's CIC built at the default; the headroom not put back by a
   precision; the two words left out of the blob; a plan with no CIC
   answering a bound. */
static void
test_cic_word (void)
{
  dp_RateConverter_state_t *rc = dp_RateConverter_create (0.01, 0);
  dp_RateConverter_state_t *hb = dp_RateConverter_create (0.5, 0);
  DP_CHECK (rc != NULL && hb != NULL);
  if (rc && hb)
    {
      /* as built */
      DP_CHECK (dp_RateConverter_get_cic_precision (rc)
                == DP_CIC_PRECISION_DEFAULT);
      DP_CHECK (dp_RateConverter_get_cic_headroom_bits (rc)
                == DP_CIC_HEADROOM_BITS_WIDE);
      DP_CHECK (dp_RateConverter_get_full_scale (rc)
                == (double)DP_CIC_PAPR_WIDE);
      DP_CHECK (dp_RateConverter_get_step (rc) > 0.0
                && dp_RateConverter_get_step (rc) < 1e-9);
      /* no CIC: no bound and no step, and that is the answer */
      DP_CHECK (isinf (dp_RateConverter_get_full_scale (hb)));
      DP_CHECK (dp_RateConverter_get_step (hb) == 0.0);

      /* one rule for a precision's headroom: a converter and a CIC built
         or set to the same precision have the same word */
      {
        dp_cic_state_t *c = dp_cic_create (64);
        DP_CHECK (c != NULL);
        DP_CHECK (
            dp_RateConverter_get_cic_headroom_bits (rc)
                == dp_cic_get_headroom_bits (c)
            && dp_cic_get_headroom_bits (c)
                   == dp_cic_precision_headroom (DP_CIC_PRECISION_DEFAULT));
        static const uint32_t ps[]
            = { DP_CIC_PRECISION_16, DP_CIC_PRECISION_32,
                DP_CIC_PRECISION_64 };
        for (size_t k = 0; c && k < 3; k++)
          {
            DP_CHECK (dp_RateConverter_set_cic_precision (rc, ps[k]) == DP_OK);
            DP_CHECK (dp_cic_set_precision (c, ps[k]) == DP_OK);
            DP_CHECK (dp_RateConverter_get_cic_headroom_bits (rc)
                          == dp_cic_get_headroom_bits (c)
                      && dp_cic_get_headroom_bits (c)
                             == dp_cic_precision_headroom (ps[k]));
          }
        dp_cic_destroy (c);
        DP_CHECK (
            dp_RateConverter_set_cic_precision (rc, DP_CIC_PRECISION_DEFAULT)
            == DP_OK);
      }
      /* the matched constructor builds its CIC by the same rule */
      {
        dp_RateConverter_state_t *mc = dp_RateConverter_create_matched (
            2.0 / 64.0, 1, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
        DP_CHECK (mc != NULL);
        if (mc)
          {
            DP_CHECK (dp_RateConverter_get_cic_precision (mc)
                      == DP_CIC_PRECISION_DEFAULT);
            DP_CHECK (dp_RateConverter_get_cic_headroom_bits (mc)
                      == dp_cic_precision_headroom (DP_CIC_PRECISION_DEFAULT));
            DP_CHECK (dp_RateConverter_get_full_scale (mc)
                      == dp_RateConverter_get_full_scale (rc));
          }
        dp_RateConverter_destroy (mc);
      }
      /* a precision reaches the stage, with its own headroom */
      DP_CHECK (dp_RateConverter_set_cic_headroom_bits (rc, 5) == DP_OK);
      DP_CHECK (dp_RateConverter_get_full_scale (rc) == 32.0);
      DP_CHECK (dp_RateConverter_set_cic_precision (rc, DP_CIC_PRECISION_16)
                == DP_OK);
      DP_CHECK (dp_RateConverter_get_cic_headroom_bits (rc)
                == DP_CIC_HEADROOM_BITS_16);
      DP_CHECK (dp_RateConverter_get_full_scale (rc)
                == (double)DP_CIC_PAPR_16);
      DP_CHECK (dp_RateConverter_get_step (rc)
                == (double)DP_CIC_PAPR_16
                       / ldexp (1.0, (int)DP_CIC_PRECISION_16 - 1));

      /* refusals change nothing */
      DP_CHECK (dp_RateConverter_set_cic_precision (rc, 24) == DP_ERR_INVALID);
      DP_CHECK (dp_RateConverter_set_cic_headroom_bits (
                    rc, DP_CIC_HEADROOM_BITS_MAX + 1u)
                == DP_ERR_INVALID);
      DP_CHECK (dp_RateConverter_get_cic_precision (rc) == DP_CIC_PRECISION_16
                && dp_RateConverter_get_cic_headroom_bits (rc)
                       == DP_CIC_HEADROOM_BITS_16);

      /* a setting made on a plan with no CIC is the one a re-plan builds */
      DP_CHECK (dp_RateConverter_set_cic_precision (hb, DP_CIC_PRECISION_16)
                == DP_OK);
      DP_CHECK (isinf (dp_RateConverter_get_full_scale (hb)));
      dp_RateConverter_set_rate (hb, 0.01);
      DP_CHECK (dp_RateConverter_get_rate (hb) == 0.01);
      DP_CHECK (dp_RateConverter_get_full_scale (hb)
                == (double)DP_CIC_PAPR_16);

      /* a setting starts the converter over */
      enum
      {
        N = 4096
      };
      float _Complex *x = malloc (N * sizeof *x), *y = malloc (N * sizeof *y);
      float _Complex *z = malloc (N * sizeof *z);
      DP_CHECK (x && y && z);
      if (x && y && z)
        {
          for (size_t i = 0; i < N; i++)
            x[i] = CMPLXF (3.0f * (float)cos (0.01 * (double)i), 0.5f);
          (void)dp_RateConverter_execute (rc, x, N, y, N);
          DP_CHECK (dp_RateConverter_get_clipped (rc)); /* 3 of 2 */
          DP_CHECK (
              dp_RateConverter_set_cic_precision (rc, DP_CIC_PRECISION_64)
              == DP_OK);
          DP_CHECK (!dp_RateConverter_get_clipped (rc));
          /* every stage, not only the CIC: from here it is a converter
             that was built this way and has seen nothing */
          dp_RateConverter_state_t *fresh = dp_RateConverter_create (0.01, 0);
          DP_CHECK (fresh != NULL && rc->n_stages > 1);
          if (fresh)
            {
              size_t ka = dp_RateConverter_execute (rc, x, N / 2, y, N);
              size_t kb = dp_RateConverter_execute (fresh, x, N / 2, z, N);
              DP_CHECK (ka == kb && ka > 8
                        && memcmp (y, z, ka * sizeof *y) == 0);
            }
          dp_RateConverter_destroy (fresh);
          DP_CHECK (!dp_RateConverter_get_clipped (rc)); /* 3 of 4 */

          /* both words travel: a twin built with nothing set resumes */
          DP_CHECK (dp_RateConverter_set_cic_headroom_bits (rc, 3) == DP_OK);
          (void)dp_RateConverter_execute (rc, x, N / 2, y, N);
          dp_RateConverter_state_t *tw   = dp_RateConverter_create (0.01, 0);
          size_t                    nb   = dp_RateConverter_state_bytes (rc);
          char                     *blob = malloc (nb);
          DP_CHECK (tw != NULL && blob != NULL
                    && nb == dp_RateConverter_state_bytes (tw));
          if (tw && blob)
            {
              dp_RateConverter_get_state (rc, blob);
              DP_CHECK (dp_RateConverter_set_state (tw, blob) == DP_OK);
              DP_CHECK (dp_RateConverter_get_cic_headroom_bits (tw) == 3
                        && dp_RateConverter_get_full_scale (tw) == 8.0);
              size_t ka
                  = dp_RateConverter_execute (rc, x + N / 2, N / 2, y, N);
              size_t kb
                  = dp_RateConverter_execute (tw, x + N / 2, N / 2, z, N);
              DP_CHECK (ka == kb && memcmp (y, z, ka * sizeof *y) == 0);
              /* and the copy a re-plan builds from came with them */
              dp_RateConverter_set_rate (tw, 0.005);
              DP_CHECK (dp_RateConverter_get_rate (tw) == 0.005);
              DP_CHECK (dp_RateConverter_get_full_scale (tw) == 8.0);
              /* A blob whose own copy of the word is not its CIC's:
                 refused, and nothing changes. Then one whose terminal
                 stage refuses after the CIC stage has taken its part:
                 refused, and the CIC stage is put back too. */
              {
                /* a twin at the blob's own rate, so the rate key is not
                   what refuses */
                dp_RateConverter_state_t *t2
                    = dp_RateConverter_create (0.01, 0);
                char *before = malloc (nb), *after = malloc (nb);
                DP_CHECK (t2 && before && after
                          && dp_RateConverter_state_bytes (t2) == nb);
                if (t2 && before && after)
                  {
                    dp_RateConverter_get_state (t2, before);
                    /* the CIC's word is the precision and headroom it was
                       given; each field differs alone, so each half of the
                       check is shown needed */
                    const uint32_t prec
                        = dp_RateConverter_get_cic_precision (rc);
                    const uint32_t hb
                        = dp_RateConverter_get_cic_headroom_bits (rc);
                    const uint32_t other[2][2]
                        = { { prec == DP_CIC_PRECISION_32
                                  ? DP_CIC_PRECISION_64
                                  : DP_CIC_PRECISION_32,
                              hb },
                            { prec, hb == 0u ? 1u : hb - 1u } };
                    for (int k = 0; k < 2; k++)
                      {
                        dp_RateConverter_get_state (rc, blob);
                        memcpy (blob + sizeof (dp_state_hdr_t)
                                    + sizeof (double),
                                other[k], sizeof other[k]);
                        DP_CHECK (dp_RateConverter_set_state (t2, blob)
                                  == DP_ERR_INVALID);
                        dp_RateConverter_get_state (t2, after);
                        DP_CHECK (memcmp (before, after, nb) == 0);
                      }
                    dp_RateConverter_get_state (rc, blob);
                    const dp_resamp_state_t *term
                        = rc->stage_ptrs[rc->n_stages - 1];
                    DP_CHECK (rc->stage_types[0] == DP_RC_STAGE_CIC
                              && rc->stage_types[rc->n_stages - 1]
                                     == DP_RC_STAGE_RESAMP);
                    blob[nb - dp_resamp_state_bytes (term)] ^= 0x5a;
                    DP_CHECK (dp_RateConverter_set_state (t2, blob)
                              == DP_ERR_INVALID);
                    dp_RateConverter_get_state (t2, after);
                    DP_CHECK (memcmp (before, after, nb) == 0);
                  }
                free (before);
                free (after);
                dp_RateConverter_destroy (t2);
              }
              dp_RateConverter_get_state (rc, blob);
              /* a word no CIC takes is refused */
              uint32_t bad = 24;
              memcpy (blob + sizeof (dp_state_hdr_t) + sizeof (double), &bad,
                      sizeof bad);
              DP_CHECK (dp_RateConverter_set_state (rc, blob)
                        == DP_ERR_INVALID);
            }
          free (blob);
          dp_RateConverter_destroy (tw);
        }
      free (x);
      free (y);
      free (z);
    }
  dp_RateConverter_destroy (rc);
  dp_RateConverter_destroy (hb);
}

/* The paired output (docs/design/ratesync-timing.md §9.1, §9.6 step 3):
 * dp_RateConverter_execute_ctrl_push_pair() on a matched converter.
 *   R1 its `out` is the tap call's, bit for bit (Rejects: the pair path
 *      steering the terminal stage differently);
 *   R2 `cu` is the factor from THIS bank's y to the unit-noise arm, held to
 *      an oracle that is not `ml_c`: 1 exactly on a converter built
 *      DP_RC_ARM_UNIT_NOISE, and on one built DP_RC_ARM_SYMBOL the projection
 * of the unit-noise bank's arm onto the symbol bank's, from the two built
 *      banks of one plan (Rejects: an arm off by one; `ml_c` stored as
 *      sqrt(q'R^-1 q) under unit noise too, which `cu == ml_c[arm]` would
 *      call right);
 *   R3 the second bank the terminal stage reads is `ml_dh`, byte for byte
 *      (Rejects: the table left unattached, or attached before A's arms are
 *      final);
 *   R5 after set_rate, the rebuilt terminal stage carries the new plan's
 *      ml_dh, and the converter pairs bit for bit as one created at that
 *      rate (Rejects: the second bank not re-attached on the rebuild);
 *   R4 has_derivative is 0 on the sampled arms (the root-raised cosine's
 *      here) and on a plain converter, and the pair there returns dy 0 and
 *      cu 0 with `out` unchanged;
 *   R6 it is 1 on the root-raised cosine's optimum arms, whose bank is not
 *      rescaled under either kind: `cu` times the arm's own noise gain is
 *      1, the gain taken from the converter's published response (the sum
 *      of squares of the filter each output is), not from `ml_c`; `dy` is
 *      live and the terminal's second bank is ml_dh (Rejects: `cu` 1 on a
 *      unit-noise converter; `cu` from the arm's own energy, as if the
 *      noise reaching the bank were white behind a CIC).
 * On two plans: nothing ahead of the bank (rate 0.99), and a CIC ahead of
 * it (rate 0.0625). Returns 0 ok. */
static size_t
pair_run (dp_RateConverter_state_t *rc, int paired, float _Complex *out,
          float _Complex *dout, uint32_t *arm, double *cu, size_t cap)
{
  uint32_t st = 0x3359u;
  size_t   n  = 0;
  for (size_t i = 0; i < 20000 && n < cap; i++)
    {
      /* the shared harness's generator (dp_rng_test.h) */
      const float  re   = (float)(dp_xs32 (&st) >> 8) / 16777216.0f - 0.5f;
      const float  im   = (float)(dp_xs32 (&st) >> 8) / 16777216.0f - 0.5f;
      const double ctrl = 0.002 * sin (0.001 * (double)i);
      const float _Complex x = CMPLXF (re, im);
      n += paired ? dp_RateConverter_execute_ctrl_push_pair (
                        rc, x, ctrl, out + n, dout + n, arm + n, cu + n,
                        cap - n, NULL, NULL)
                  : dp_RateConverter_execute_ctrl_push_tap (
                        rc, x, ctrl, out + n, cap - n, NULL, NULL);
    }
  return n;
}

static int
test_paired_output (void)
{
  enum
  {
    CAP = 8192
  };
  static float _Complex o0[CAP], o1[CAP], d1[CAP];
  static uint32_t     a1[CAP];
  static double       c1[CAP];
  static const double rates[2] = { 0.99, 0.0625 };
  static const double psps[2]  = { 3.663, 4.0 };
  for (int k = 0; k < 2; k++)
    for (int sc = 0; sc < 2; sc++)
      {
        const int arm_scale = sc ? DP_RC_ARM_UNIT_NOISE : DP_RC_ARM_SYMBOL;
        dp_RateConverter_state_t *t = dp_RateConverter_create_matched_scaled (
            rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arm_scale);
        dp_RateConverter_state_t *p = dp_RateConverter_create_matched_scaled (
            rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arm_scale);
        DP_REQUIRE (t && p);
        DP_CHECK (dp_RateConverter_has_derivative (p) == 1);
        const size_t n0 = pair_run (t, 0, o0, NULL, NULL, NULL, CAP);
        const size_t n1 = pair_run (p, 1, o1, d1, a1, c1, CAP);
        DP_CHECK (n1 == n0 && n1 > 100);
        /* R2's oracle is not ml_c: the two built banks of one plan. The
           unit-noise arm is the symbol arm times c_u (h/c against h/e), so
           c_u at arm a is the projection (u . s) / (s . s) of the
           unit-noise converter's terminal arm onto the symbol one's. */
        dp_RateConverter_state_t *os = dp_RateConverter_create_matched_scaled (
            rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024,
            DP_RC_ARM_SYMBOL);
        dp_RateConverter_state_t *ou = dp_RateConverter_create_matched_scaled (
            rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024,
            DP_RC_ARM_UNIT_NOISE);
        DP_REQUIRE (os && ou);
        const dp_resamp_state_t *bs
            = (const dp_resamp_state_t *)os->stage_ptrs[os->n_stages - 1];
        const dp_resamp_state_t *bu
            = (const dp_resamp_state_t *)ou->stage_ptrs[ou->n_stages - 1];
        DP_REQUIRE (bs->num_taps == bu->num_taps
                    && bs->num_phases == bu->num_phases);
        int r1 = 1, r2 = 1, live = 0;
        for (size_t j = 0; j < n0 && j < n1; j++)
          {
            r1 &= memcmp (&o0[j], &o1[j], sizeof o0[j]) == 0;
            const size_t a  = a1[j];
            double       us = 0.0, ss = 0.0;
            for (size_t t = 0; a < bs->num_phases && t < bs->num_taps; t++)
              {
                us += (double)bu->bank[a * bu->num_taps + t]
                      * (double)bs->bank[a * bs->num_taps + t];
                ss += (double)bs->bank[a * bs->num_taps + t]
                      * (double)bs->bank[a * bs->num_taps + t];
              }
            const double want = sc ? 1.0 : us / ss;
            r2 &= a < p->num_phases
                  && (sc ? c1[j] == 1.0 : fabs (c1[j] - want) <= 1e-5 * want);
            live |= crealf (d1[j]) != 0.0f || cimagf (d1[j]) != 0.0f;
          }
        dp_RateConverter_destroy (ou);
        dp_RateConverter_destroy (os);
        DP_CHECK_MSG (r1, "R1: the pair's out is the tap call's");
        DP_CHECK_MSG (r2, "R2: cu is ml_c at the arm, or 1 on unit noise");
        DP_CHECK_MSG (live, "the derivative bank returns a live dy");
        /* R3 */
        const dp_resamp_state_t *term
            = (const dp_resamp_state_t *)p->stage_ptrs[p->n_stages - 1];
        DP_CHECK_MSG (
            term->dbank && p->ml_dh
                && memcmp (term->dbank, p->ml_dh,
                           term->num_phases * term->num_taps * sizeof (float))
                       == 0,
            "R3: the terminal stage's second bank is ml_dh");
        dp_RateConverter_destroy (p);
        dp_RateConverter_destroy (t);
      }
  /* R5: set_rate rebuilds the stages, and the rebuilt terminal stage carries
     the NEW plan's derivative bank. A converter moved by set_rate pairs
     exactly as one created at that rate: the same y, dy, arm and cu, bit for
     bit, on the same stream. Rejects: the second bank left off (or left on
     the old stage) after the rebuild. Run under make test-asan, where a dy
     read through a freed bank is a report, not a number. */
  for (int sc = 0; sc < 2; sc++)
    {
      const int arm_scale = sc ? DP_RC_ARM_UNIT_NOISE : DP_RC_ARM_SYMBOL;
      dp_RateConverter_state_t *mv = dp_RateConverter_create_matched_scaled (
          rates[0], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[1], 1024, arm_scale);
      dp_RateConverter_state_t *fr = dp_RateConverter_create_matched_scaled (
          rates[1], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[1], 1024, arm_scale);
      DP_REQUIRE (mv && fr);
      /* the old plan's table, to show the re-plan moved bank_sps: a stale
         bank equal to the new one would pass the comparison below */
      const dp_resamp_state_t *t0
          = (const dp_resamp_state_t *)mv->stage_ptrs[mv->n_stages - 1];
      const size_t old_len = t0->num_phases * t0->num_taps;
      const double old_sps = mv->bank_sps;
      float       *old_dh  = malloc (old_len * sizeof *old_dh);
      DP_REQUIRE (old_dh && mv->ml_dh);
      memcpy (old_dh, mv->ml_dh, old_len * sizeof *old_dh);
      dp_RateConverter_set_rate (mv, rates[1]);
      DP_CHECK_MSG (mv->bank_sps != old_sps,
                    "premise: the re-plan moves bank_sps");
      DP_CHECK (dp_RateConverter_get_rate (mv) == rates[1]);
      DP_CHECK (dp_RateConverter_has_derivative (mv) == 1);
      const dp_resamp_state_t *term
          = (const dp_resamp_state_t *)mv->stage_ptrs[mv->n_stages - 1];
      DP_CHECK_MSG (
          term->dbank && mv->ml_dh
              && memcmp (term->dbank, mv->ml_dh,
                         term->num_phases * term->num_taps * sizeof (float))
                     == 0,
          "R5: after set_rate the terminal's second bank is ml_dh");
      DP_CHECK_MSG (
          term->num_phases * term->num_taps != old_len
              || memcmp (term->dbank, old_dh, old_len * sizeof (float)) != 0,
          "premise: the new plan's ml_dh is not the old one");
      free (old_dh);
      static float _Complex o2[CAP], d2[CAP];
      static uint32_t a2[CAP];
      static double   c2[CAP];
      const size_t    nf = pair_run (fr, 1, o1, d1, a1, c1, CAP);
      const size_t    nm = pair_run (mv, 1, o2, d2, a2, c2, CAP);
      int             r5 = nf == nm && nf > 100;
      for (size_t j = 0; j < nf && j < nm; j++)
        r5 &= memcmp (&o1[j], &o2[j], sizeof o1[j]) == 0
              && memcmp (&d1[j], &d2[j], sizeof d1[j]) == 0 && a1[j] == a2[j]
              && c1[j] == c2[j];
      DP_CHECK_MSG (r5, "R5: after set_rate it pairs as one created there");
      dp_RateConverter_destroy (fr);
      dp_RateConverter_destroy (mv);
    }

  /* R4: the sampled arms, which have no tables, and a plain converter */
  for (int k = 0; k < 2; k++)
    {
      dp_RateConverter_state_t *t
          = k ? dp_RateConverter_create (0.37, 0)
              : dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35,
                                                 8, 2.0, 1024);
      dp_RateConverter_state_t *p
          = k ? dp_RateConverter_create (0.37, 0)
              : dp_RateConverter_create_matched (0.5, 0, DP_RC_PULSE_RRC, 0.35,
                                                 8, 2.0, 1024);
      DP_REQUIRE (t && p);
      DP_CHECK (dp_RateConverter_has_derivative (p) == 0);
      const size_t n0 = pair_run (t, 0, o0, NULL, NULL, NULL, CAP);
      const size_t n1 = pair_run (p, 1, o1, d1, a1, c1, CAP);
      DP_CHECK (n1 == n0 && n1 > 100);
      int r4 = 1;
      for (size_t j = 0; j < n0 && j < n1; j++)
        r4 &= memcmp (&o0[j], &o1[j], sizeof o0[j]) == 0 && c1[j] == 0.0
              && crealf (d1[j]) == 0.0f && cimagf (d1[j]) == 0.0f;
      DP_CHECK_MSG (r4, "R4: no tables: out unchanged, dy and cu 0");
      dp_RateConverter_destroy (p);
      dp_RateConverter_destroy (t);
    }
  /* R6: the root-raised cosine's optimum arms, nothing ahead of the bank
     and a CIC ahead of it, at rates whose outputs walk the arms.
     Unsteered, so output j is the one dp_RateConverter_response()
     describes. */
  for (int k = 0; k < 2; k++)
    for (int sc = 0; sc < 2; sc++)
      {
        enum
        {
          NO = 48
        };
        static const double       rrc_rate[2] = { 0.99, 0.0594 };
        dp_RateConverter_state_t *p = dp_RateConverter_create_matched_scaled (
            rrc_rate[k], 1, DP_RC_PULSE_RRC, 0.35, 8, 4.0, 1024,
            sc ? DP_RC_ARM_UNIT_NOISE : DP_RC_ARM_SYMBOL);
        DP_REQUIRE (p != NULL);
        DP_CHECK (dp_RateConverter_has_derivative (p) == 1);
        const size_t len = dp_RateConverter_response_len (p);
        double      *h   = malloc (len * sizeof *h);
        int64_t      newest;
        uint32_t     st = 0x3422u, arms = 0, first = 0;
        size_t       n  = 0;
        int          r6 = 1, live = 0;
        DP_REQUIRE (len > 0 && h != NULL);
        for (size_t i = 0; i < 100000 && n < NO; i++)
          {
            const float re = (float)(dp_xs32 (&st) >> 8) / 16777216.0f - 0.5f;
            const float im = (float)(dp_xs32 (&st) >> 8) / 16777216.0f - 0.5f;
            float _Complex y[4], dy[4];
            uint32_t     a[4];
            double       cu[4];
            const size_t m = dp_RateConverter_execute_ctrl_push_pair (
                p, CMPLXF (re, im), 0.0, y, dy, a, cu, 4, NULL, NULL);
            for (size_t j = 0; j < m && n < NO; j++, n++)
              {
                DP_REQUIRE (dp_RateConverter_response (p, n, 1, h, &newest)
                            == DP_OK);
                double e = 0.0;
                for (size_t t = 0; t < len; t++)
                  e += h[t] * h[t];
                r6 &= fabs (cu[j] * sqrt (e) - 1.0) < 1e-5;
                live |= crealf (dy[j]) != 0.0f || cimagf (dy[j]) != 0.0f;
                if (!n)
                  first = a[j];
                arms += a[j] != first;
              }
          }
        DP_CHECK_MSG (n == NO && arms > 0, "premise: the outputs walk arms");
        DP_CHECK_MSG (r6, "R6: cu times the arm's noise gain is 1");
        DP_CHECK_MSG (live, "R6: the derivative bank returns a live dy");
        const dp_resamp_state_t *term
            = (const dp_resamp_state_t *)p->stage_ptrs[p->n_stages - 1];
        DP_CHECK_MSG (
            term->dbank && p->ml_dh
                && memcmp (term->dbank, p->ml_dh,
                           term->num_phases * term->num_taps * sizeof (float))
                       == 0,
            "R6: the terminal stage's second bank is ml_dh");
        free (h);
        dp_RateConverter_destroy (p);
      }
  return 0;
}

/* ── separate instances on separate threads (#3746 item 2) ────────────
 * The binding releases the GIL around execute, execute_ctrl and
 * execute_ctrl_push, which is safe only if the cascade shares nothing
 * between instances. Each slot owns one compensated converter at a rate
 * that plans CIC + droop FIR + a fractional Resampler, and drives all three
 * entry points over a seeded stream; the threaded run must give the serial
 * run's bytes. Output regions are fixed-size and zero-filled past n_out. */
#define TT_BLK 4096
#define TT_NBLK 4
#define TT_PUSH 512
#define TT_RATE 0.0731
#define TT_CAP (TT_BLK / 8)
#define TT_SLOT                                                               \
  ((2 * TT_NBLK * TT_CAP + TT_PUSH * 4) * sizeof (float _Complex)             \
   + (2 * TT_NBLK + TT_PUSH) * sizeof (size_t))

static void
tt_rc_body (size_t i, void *vctx)
{
  dp_thread_test_ctx_t *ctx  = (dp_thread_test_ctx_t *)vctx;
  unsigned char        *o    = ctx->out + i * ctx->slot_bytes;
  size_t               *cnt  = (size_t *)o;
  float _Complex       *yblk = (float _Complex *)(cnt + 2 * TT_NBLK + TT_PUSH);
  float _Complex       *yctl = yblk + TT_NBLK * TT_CAP;
  float _Complex       *ypsh = yctl + TT_NBLK * TT_CAP;
  float _Complex       *x
      = (float _Complex *)malloc (TT_BLK * sizeof (float _Complex));
  uint32_t                  st = 0x9E3779B9u ^ (uint32_t)(i + 1);
  dp_RateConverter_state_t *rc = dp_RateConverter_create (TT_RATE, 1);
  for (int b = 0; b < TT_NBLK; b++)
    {
      for (size_t k = 0; k < TT_BLK; k++)
        x[k] = dp_cgauss (&st);
      cnt[b] = dp_RateConverter_execute (rc, x, TT_BLK, yblk + b * TT_CAP,
                                         TT_CAP);
    }
  for (int b = 0; b < TT_NBLK; b++)
    {
      for (size_t k = 0; k < TT_BLK; k++)
        x[k] = dp_cgauss (&st);
      cnt[TT_NBLK + b] = dp_RateConverter_execute_ctrl (
          rc, x, TT_BLK, 1e-4 * (b - 1.5), yctl + b * TT_CAP, TT_CAP);
    }
  for (size_t k = 0; k < TT_PUSH; k++)
    cnt[2 * TT_NBLK + k] = dp_RateConverter_execute_ctrl_push (
        rc, dp_cgauss (&st), 2e-5, ypsh + 4 * k, 4);
  dp_RateConverter_destroy (rc);
  free (x);
}

/* Rate 2 and a control of 2: four outputs an input, and the
 * room the size call asks for holds them all. Two blocks, so that the second
 * is asked for in midstream (#2660).
 *
 * Sabotage: leave the control out of dp_RateConverter_execute_ctrl_max_out()
 * -> red. */
static int
test_a_steered_block_comes_out_whole (void)
{
  enum
  {
    N = 1000
  };
  dp_RateConverter_state_t *s = dp_RateConverter_create (2.0, 0);
  DP_REQUIRE (s != NULL);
  float _Complex *x = calloc (N, sizeof *x);
  DP_REQUIRE (x != NULL);
  for (int k = 0; k < 2; k++)
    {
      const size_t    room = dp_RateConverter_execute_ctrl_max_out (s, N, 2.0);
      float _Complex *out  = malloc ((room + 1) * sizeof *out);
      DP_REQUIRE (out != NULL);
      const size_t wrote
          = dp_RateConverter_execute_ctrl (s, x, N, 2.0, out, room);
      DP_CHECK (wrote + 1 >= 4 * N && wrote <= 4 * N + 1);
      free (out);
    }
  free (x);
  dp_RateConverter_destroy (s);
  return 0;
}

/* dp__RateConverter_push_block() and dp__RateConverter_inputs_until() against
 * single pushes (#4302): a block gives their outputs, their state and what
 * consumed() says of them, and the k-th output comes on the input named and on
 * none before, whatever the stages ahead hold. On every plan that ends in a
 * resampler, and with the stages' memory refused where the build can.
 *
 * Sabotage: what a CIC or a half-band ahead holds left out of the count, the
 * AGC left out of the block, a block the stages refuse dropped, or the count
 * made with the control as given, not as held -> red. */
static int
test_a_block_of_pushes (void)
{
  enum
  {
    N    = 20000,
    M    = 700,
    ROOM = 16 * M /* a full one is a failure: it hides what was dropped */
  };
  static const double rates[]
      = { 0.9, 0.5, 0.4, 0.25, 0.23, 0.11, 0.05, 0.03, 0.013, 0.006 };
  static float _Complex ya[ROOM], yb[ROOM];
  float _Complex *x     = malloc (N * sizeof *x);
  uint32_t        rng   = 4302u;
  size_t          plans = 0;
  unsigned        kinds = 0;
  DP_REQUIRE (x != NULL);
  long_call_fill ((float *)x, 2 * N, &rng);
  for (size_t r = 0; r < sizeof rates / sizeof *rates; r++)
    for (int form = 0; form < 3; form++) /* plain, matched, with the AGC */
      {
        dp_RateConverter_state_t *ab[2];
        for (int i = 0; i < 2; i++)
          {
            ab[i] = form ? dp_RateConverter_create_matched (rates[r], 1,
                                                            DP_RC_PULSE_IANDD,
                                                            0.35, 8, 2.0, 64)
                         : dp_RateConverter_create (rates[r], 1);
            DP_REQUIRE (ab[i] != NULL);
            if (form == 2)
              DP_CHECK (dp_RateConverter_enable_agc (ab[i], 1e-2, 0.1)
                        == DP_OK);
          }
        dp_RateConverter_state_t *const a = ab[0], *const b = ab[1];
        for (int i = 0; i < a->n_stages; i++)
          kinds |= 1u << a->stage_types[i];
        const int steers
            = a->stage_types[a->n_stages - 1] == DP_RC_STAGE_RESAMP;
        /* A bound as a timing loop sets one; without it nothing is held. */
        if (steers)
          a->ctrl_rate_max = b->ctrl_rate_max
              = 1.5
                * ((const dp_resamp_state_t *)a->stage_ptrs[a->n_stages - 1])
                      ->rate;
        const size_t   sz = dp_RateConverter_state_bytes (a);
        unsigned char *sa = calloc (1, sz), *sb = calloc (1, sz);
        DP_REQUIRE (sa && sb);
        int ok = 1;
        plans += (size_t)steers;
        for (size_t at = 0, turn = 0; ok && steers && at < N; turn++)
          {
            size_t       m = 1 + (size_t)(dp_uni (&rng) * M);
            const size_t k = 1 + (size_t)(dp_uni (&rng) * 3);
            /* Now and then past the bound, where it is held. */
            const double ctrl
                = turn % 7 == 3 ? 4.0 : 0.1 * rates[r] * (dp_uni (&rng) - 0.5);
            m                  = m < N - at ? m : N - at;
            const size_t until = dp__RateConverter_inputs_until (a, k, ctrl);
            if (turn % 5 == 4)
              {
                a->buf_cap = 0; /* it allocates again, and is refused */
#ifdef DP_ALLOC_INJECT
                dp_alloc_fail_at = 0;
#endif
              }
            const size_t ga
                = dp__RateConverter_push_block (a, x + at, m, ctrl, ya, ROOM);
#ifdef DP_ALLOC_INJECT
            dp_alloc_fail_at = -1;
#endif
            size_t gb = 0, came = 0;
            for (size_t i = 0; i < m; i++)
              {
                gb += dp_RateConverter_execute_ctrl_push (b, x[at + i], ctrl,
                                                          yb + gb, ROOM - gb);
                if (gb >= k && !came)
                  came = i + 1;
              }
            dp_RateConverter_get_state (a, sa);
            dp_RateConverter_get_state (b, sb);
            ok = ga == gb && ga < ROOM && memcmp (ya, yb, ga * sizeof *ya) == 0
                 && memcmp (sa, sb, sz) == 0
                 && dp_RateConverter_consumed (a)
                        == dp_RateConverter_consumed (b)
                 && (came ? came == until : until > m);
            if (!ok)
              printf ("  rate %g, form %d, at %zu: %zu of %zu outputs, the "
                      "%zu-th at %zu, said %zu\n",
                      rates[r], form, at, ga, gb, k, came, until);
            at += m;
          }
        DP_CHECK (ok);
        free (sa);
        free (sb);
        dp_RateConverter_destroy (a);
        dp_RateConverter_destroy (b);
      }
  DP_CHECK (plans >= 2 * sizeof rates / sizeof *rates);
  DP_CHECK (kinds
            == (1u << DP_RC_STAGE_HB | 1u << DP_RC_STAGE_CIC
                | 1u << DP_RC_STAGE_RESAMP)); /* each kind was ahead */
  free (x);
  return 0;
}

int
main (void)
{
  test_invalid_rate ();
  DP_CHECK (test_paired_output () == 0);
  test_huge_block_refused ();
  DP_CHECK (test_count_lag_matches_the_count () == 0);
  DP_CHECK (test_group_delay_is_the_signal_delay () == 0);
  DP_CHECK (test_memory_is_when_the_start_has_left () == 0);
  test_set_rate_refusal_changes_nothing ();
  /* the rectangle's optimum arms too: they allocate on the rebuild's path */
  test_set_rate_rollback_on_a_failed_build (DP_RC_PULSE_RRC,
                                            DP_RC_ARM_SAMPLED);
  test_set_rate_rollback_on_a_failed_build (DP_RC_PULSE_IANDD,
                                            DP_RC_ARM_SYMBOL);
  /* the root-raised cosine's tables allocate there too */
  test_set_rate_rollback_on_a_failed_build (DP_RC_PULSE_RRC, DP_RC_ARM_SYMBOL);
  test_bank_shape_value_without_a_bank ();
  test_consumed_says_what_was_lost ();
  test_consumed_against_a_twin ();
  test_consumed_after_any_call ();
  test_one_place_short_is_said ();
  test_capped_cic_still_delivers_the_requested_rate ();
  test_cic_ratio_is_capped_at_both_layers ();
  test_stage_labels ();
  test_output_length ();
  test_plain_cascade_is_unity_gain ();
  test_set_rate ();
  test_reset_reproducible ();
  DP_CHECK (test_execute_max_out () == 0);
  DP_CHECK (test_chunk_invariance () == 0);
  test_convert ();
  test_state_roundtrip ();
  test_cross_rate_restore_is_refused ();
  /* Each stage type's refusal is returned, first and last of a cascade. */
  DP_CHECK (stage_refusal_is_returned (0.25, 0, DP_HBDECIM_STATE_MAGIC, 0));
  DP_CHECK (stage_refusal_is_returned (0.25, 0, DP_HBDECIM_STATE_MAGIC, -1));
  DP_CHECK (stage_refusal_is_returned (0.125, 1, DP_CIC_STATE_MAGIC, 0));
  DP_CHECK (stage_refusal_is_returned (0.125, 1, DP_FIR_STATE_MAGIC, -1));
  DP_CHECK (stage_refusal_is_returned (0.37, 0, DP_RESAMP_STATE_MAGIC, -1));
  test_execute_ctrl ();
  test_matched_invalid_params ();
  DP_CHECK (test_matched_num_phases_cap_refused_before_the_bank ());
  test_matched_always_has_terminal_stage ();
  test_matched_bank_is_constant_in_input_rate ();
  test_matched_droop_folds_into_bank ();
  test_matched_recovers_symbols ();
  DP_CHECK (test_rectangle_arms_follow_the_fraction () == 0);
  DP_CHECK (test_rectangle_optimum_arms_behind_the_stages () == 0);
  DP_CHECK (test_output_model_is_the_converter () == 0);
  DP_CHECK (test_the_model_reader () == 0);
  DP_CHECK (test_rectangle_optimum_eye_is_the_designed_position () == 0);
  DP_CHECK (test_eyes_from_the_tables () == 0);
  test_eyes_refused_without_optimum_arms ();
  DP_CHECK (test_eyes_of_the_root_raised_cosine () == 0);
  test_matched_cascade_returns_the_symbol_amplitude ();
  test_matched_push_equals_block ();
  test_pre_terminal_tap_on_a_cascade_with_no_fractional_tail ();
  test_agc_is_off_unless_asked_and_needs_a_pulse ();
  test_agc_telemetry_forwards_and_survives_a_replan ();
  test_agc_delivers_unit_symbol_amplitude ();
  test_agc_state_roundtrip_mid_convergence ();
  test_matched_state_roundtrip ();
  test_matched_set_rate_keeps_pulse ();
  DP_CHECK (test_c_is_the_banks_own_unit_noise_factor () == 0);
  DP_CHECK (test_derivative_arms () == 0);
  test_response ();
  test_cic_word ();

  /* ── separate instances on separate threads ─────────────────────── */
  DP_CHECK_MSG (dp_thread_test_mismatches (8, tt_rc_body, NULL, TT_SLOT, 4)
                    == 0,
                "8 RateConverters on 4 threads give the serial bytes");
  DP_CHECK (test_a_steered_block_comes_out_whole () == 0);
  DP_CHECK (test_a_block_of_pushes () == 0);

  DP_TEST_END ("test_RateConverter_core");
}

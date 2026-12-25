/**
 * @file test_farrow_core.c
 * @brief Unit tests for the Farrow fractional-delay interpolator.
 *
 * Tests:
 *   1. Lifecycle / order / init==create parity
 *   2. Endpoints — mu=0 returns d[1], mu->1 returns d[2]
 *   3. Polynomial exactness — each order is exact for its degree
 *   4. Fractional delay of a sinusoid matches the expected phase shift
 *   5. Reset clears the delay line
 */
#include "doppler/dp_complex.h"
#include "doppler/farrow/farrow_core.h"
#include "dp_chunk_inv.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Interpolate a length-N real sequence f[] at continuous position `pos`
 * (= integer index + fraction) by streaming through the Farrow, accounting for
 * the 2-sample group delay (d[1] lags the newest pushed sample by 2). */
static float _Complex interp_at (int order, const float *f, int n, double pos)
{
  dp_farrow_state_t s;
  dp_farrow_init (&s, order);
  int    base      = (int)floor (pos);
  double mu        = pos - base;
  float _Complex y = 0.0f;
  for (int i = 0; i <= base + 2 && i < n; i++)
    {
      dp_farrow_push (&s, f[i] + 0.0f * I);
      if (i == base + 2)
        y = dp_farrow_eval (&s, (float)mu);
    }
  return y;
}

/* dp_chunk_invariance plumbing: a fresh object per partition, and one block
   call per chunk. */
static void *
ci_create (void *arg)
{
  (void)arg;
  return dp_farrow_create (DP_FARROW_CUBIC);
}

static void
ci_destroy (void *obj)
{
  dp_farrow_destroy (obj);
}

static size_t
ci_process (void *obj, const void *in, size_t n, void *out, size_t out_cap)
{
  return dp_farrow_delay (obj, in, n, 0.3, out, out_cap);
}

int
main (void)
{

  /* 1. Lifecycle / order / parity */
  {
    dp_farrow_state_t *c = dp_farrow_create (DP_FARROW_CUBIC);
    DP_CHECK (c != NULL);
    if (!c)
      return 1;
    DP_CHECK (c->order == DP_FARROW_CUBIC);
    DP_CHECK (dp_farrow_get_group_delay (c) == 2);
    dp_farrow_state_t v;
    dp_farrow_init (&v, DP_FARROW_CUBIC);
    DP_CHECK (v.order == c->order);
    dp_farrow_destroy (c);
  }

  /* 2. Endpoints: mu=0 -> d[1], mu->1 -> d[2] (ramp d = {0,1,2,3}) */
  {
    for (int order = 0; order <= 2; order++)
      {
        dp_farrow_state_t s;
        dp_farrow_init (&s, order);
        for (int i = 0; i < 4; i++)
          dp_farrow_push (&s, (float)i + 0.0f * I);
        DP_CHECK (cabsf (dp_farrow_eval (&s, 0.0f) - 1.0f) < 1e-5f); /* d[1] */
        DP_CHECK (cabsf (dp_farrow_eval (&s, 0.999f) - 1.999f)
                  < 1e-2f); /* ->d[2] */
      }
  }

  /* 3. Polynomial exactness — order p is exact for a degree-p polynomial. */
  {
    const int n = 24;
    /* linear & the symmetric piecewise-parabolic are exact for degree 1;
     * cubic is exact for degree 3. */
    int deg[3] = { 1, 1, 3 };
    for (int order = 0; order <= 2; order++)
      {
        float f[24];
        for (int i = 0; i < n; i++)
          {
            double t = (double)i, v = 0.0;
            for (int p = 0; p <= deg[order]; p++)
              v += (p % 2 ? -0.7 : 0.4) * pow (t - 8.0, p);
            f[i] = (float)v;
          }
        int bad = 0;
        for (double pos = 8.0; pos <= 14.0; pos += 0.137)
          {
            double exact = 0.0;
            for (int p = 0; p <= deg[order]; p++)
              exact += (p % 2 ? -0.7 : 0.4) * pow (pos - 8.0, p);
            float _Complex got = interp_at (order, f, n, pos);
            if (fabsf (crealf (got) - (float)exact) > 1e-2f)
              bad++;
          }
        DP_CHECK (bad == 0); /* exact for its own degree */
      }
  }

  /* 4. Fractional delay of a complex sinusoid -> expected phase shift.
   * Cubic is accurate to a couple percent at a modest frequency. */
  {
    const int         n     = 64;
    double            fnorm = 0.05; /* cycles/sample */
    dp_farrow_state_t s;
    dp_farrow_init (&s, DP_FARROW_CUBIC);
    double mu     = 0.5;
    int    errors = 0;
    float _Complex sig[64];
    for (int i = 0; i < n; i++)
      sig[i] = cexpf ((float)(2.0 * M_PI * fnorm * i) * I);
    for (int i = 0; i < n; i++)
      {
        dp_farrow_push (&s, sig[i]);
        if (i >= 3)
          {
            float _Complex got = dp_farrow_eval (&s, (float)mu);
            double pos         = (double)i - 2.0 + mu;
            float _Complex want
                = cexpf ((float)(2.0 * M_PI * fnorm * pos) * I);
            if (cabsf (got - want) > 0.02f)
              errors++;
          }
      }
    DP_CHECK (errors == 0);
  }

  /* 5. Reset clears the delay line */
  {
    dp_farrow_state_t *s = dp_farrow_create (DP_FARROW_LINEAR);
    dp_farrow_push (s, 5.0f + 0.0f * I);
    dp_farrow_push (s, 6.0f + 0.0f * I);
    dp_farrow_reset (s);
    DP_CHECK (cabsf (dp_farrow_eval (s, 0.5f)) < 1e-6f);
    dp_farrow_destroy (s);
  }

  /* serializable state — POD snapshot round-trips + rejects a bad envelope. */
  {
    dp_farrow_state_t *a = dp_farrow_create (DP_FARROW_CUBIC);
    dp_farrow_state_t *b = dp_farrow_create (DP_FARROW_CUBIC);
    DP_CHECK (a != NULL && b != NULL);
    dp_farrow_push (a, 1.0f + 0.0f * I);
    dp_farrow_push (a, 0.0f + 2.0f * I);
    dp_farrow_push (a, -1.0f + 0.5f * I);
    dp_farrow_push (a, 0.5f - 0.5f * I);
    DP_STATE_ROUNDTRIP_TEST (dp_farrow, a, b);
    DP_CHECK (dp_farrow_eval (b, 0.3f) == dp_farrow_eval (a, 0.3f));
    dp_farrow_destroy (a);
    dp_farrow_destroy (b);
  }

  /* #2645: an unknown order is refused; dp_farrow_eval() would have run it
     as cubic, an order the caller did not name. */
  DP_CHECK (dp_farrow_create (3) == NULL);
  DP_CHECK (dp_farrow_create (-1) == NULL);
  {
    dp_farrow_state_t *lin = dp_farrow_create (DP_FARROW_LINEAR);
    DP_CHECK (lin != NULL);
    dp_farrow_destroy (lin);
  }

  /* ---------------------------------------------------------------- *
   * #2142: a forged order is refused, the object untouched          *
   * ---------------------------------------------------------------- */
  {
    /* create() refuses any order but the three (above); the blob may not
       carry one either (dp_farrow_eval would read it as cubic). */
    dp_farrow_state_t *f = dp_farrow_create (DP_FARROW_PARABOLIC);
    DP_CHECK (f != NULL);
    const size_t off
        = sizeof (dp_state_hdr_t) + offsetof (dp_farrow_state_t, order);
    const int bad[] = { DP_FARROW_CUBIC + 1, -1 };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
      DP_STATE_FORGE_TEST (dp_farrow, f, DP_FARROW_STATE_MAGIC,
                           DP_FARROW_STATE_VERSION, off, &bad[i],
                           sizeof bad[i]);
    dp_farrow_destroy (f);
  }

  /* #2142: init stores the order dp_farrow_eval uses, so an out-of-range
   * order comes out as cubic and the state's own predicate accepts it.
   * create() still refuses such an order (see the test above). */
  {
    dp_farrow_state_t f;
    dp_farrow_init (&f, DP_FARROW_CUBIC + 1);
    DP_CHECK (f.order == DP_FARROW_CUBIC);
    DP_CHECK (dp_farrow_state_ok (&f));
    dp_farrow_init (&f, -1);
    DP_CHECK (f.order == DP_FARROW_CUBIC);
    dp_farrow_init (&f, DP_FARROW_PARABOLIC);
    DP_CHECK (f.order == DP_FARROW_PARABOLIC);
  }

  /* A block delay is the same however the input is cut: the delay line
   * carries across calls. */
  {
    enum
    {
      N = 5000 /* past the harness's longest chunk */
    };
    static float _Complex x[N];
    for (int i = 0; i < N; i++)
      x[i] = (float)cos (0.11 * i) + (float)sin (0.7 * i) * I;
    dp_ci_spec_t spec = {
      .name     = "farrow",
      .create   = ci_create,
      .destroy  = ci_destroy,
      .process  = ci_process,
      .in_size  = sizeof (float _Complex),
      .out_size = sizeof (float _Complex),
      .out_cap  = N,
    };
    DP_CHECK (dp_chunk_invariance (&spec, x, N) == 0);
  }

  DP_TEST_END ("test_farrow_core");
}

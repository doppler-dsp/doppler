#include "doppler/Resampler/Resampler_core.h"
#include "doppler/dp_complex.h"
#include "dp_chunk_inv.h"
#include "dp_rng_test.h"
#include "dp_round_test.h"
#include "dp_test.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Floating-point helpers — use inline functions, not macros, so arguments
 * are evaluated exactly once.  Safe to call with stateful step() results. */
/* The face's create and paired call (#3423), against their own oracles:
   - create_banks with a NULL bank is the built-in bank's create, a dbank
     of another shape is refused, and one of the bank's shape is accepted;
   - the pair's out is execute_ctrl's from the same bank, and its
     second-bank values are what a Resampler built with that bank as its
     only bank gives under the same ctrl (the arm a sample is read at
     depends on the rate and ctrl, never on the taps). Both to a T-tap dot
     product's rounding, T * FLT_EPSILON * sum|h[arm]| * max|x|, never to
     the byte: each side is ctrl_push_impl inlined at its own call site,
     and -O3 with fast math reassociates each copy's reduction in its own
     order (measured at 1 float32 ULP, #3462's flag bisection);
   - a dbank over the built-in 4096 x 19 bank is read the same way;
   - every arm is in range. */

static int
test_create_banks_and_pair (void)
{
  enum
  {
    P   = 8,
    T   = 5,
    N   = 600,
    CAP = 1024
  };
  static float b[P * T], d[P * T];
  static float _Complex x[N], o0[CAP], o1[CAP], d1[CAP], od[CAP];
  static double   ctrl[N];
  static uint32_t arm[CAP];
  for (size_t i = 0; i < P * T; i++)
    {
      b[i] = (float)(0.5 + 0.25 * sin (0.7 * (double)i));
      d[i] = (float)(0.3 * cos (1.3 * (double)i));
    }
  for (size_t n = 0; n < N; n++)
    {
      x[n]    = (float _Complex) (cosf (0.21f * (float)n)
                                  + I * sinf (0.13f * (float)n));
      ctrl[n] = 3e-3 * sin (0.011 * (double)n);
    }

  /* NULL bank: the built-in bank, and a dbank must be its shape */
  dp_Resampler_state_t *z
      = dp_Resampler_create_banks (0.73, NULL, 0, 0, NULL, 0, 0);
  DP_REQUIRE (z != NULL);
  DP_CHECK (dp_resamp_get_num_phases (z) == 4096u);
  dp_Resampler_destroy (z);
  DP_CHECK (dp_Resampler_create_banks (0.73, NULL, 0, 0, d, P, T) == NULL);
  DP_CHECK (dp_Resampler_create_banks (0.73, b, P, T, d, P, T - 1) == NULL);
  DP_CHECK (dp_Resampler_create_banks (0.73, b, P, T, d, P / 2, T) == NULL);

  dp_Resampler_state_t *plain
      = dp_Resampler_create_banks (0.73, b, P, T, NULL, 0, 0);
  dp_Resampler_state_t *pair
      = dp_Resampler_create_banks (0.73, b, P, T, d, P, T);
  dp_Resampler_state_t *dfirst
      = dp_Resampler_create_banks (0.73, d, P, T, NULL, 0, 0);
  DP_REQUIRE (plain && pair && dfirst);
  const int64_t n0 = dp_Resampler_execute_ctrl (plain, x, N, ctrl, N, o0, CAP);
  const int64_t n1
      = dp_Resampler_execute_ctrl_pair (pair, x, N, ctrl, N, o1, d1, arm, CAP);
  const int64_t nd
      = dp_Resampler_execute_ctrl (dfirst, x, N, ctrl, N, od, CAP);
  DP_CHECK (n0 > 100 && n1 == n0 && nd == n0);
  float xmax = 0.0f;
  for (size_t n = 0; n < N; n++)
    xmax = fmaxf (xmax, cabsf (x[n]));
  int arm_ok = 1, live = 0;
  for (int64_t j = 0; j < n0; j++)
    {
      arm_ok &= arm[j] < (uint32_t)P;
      live |= crealf (d1[j]) != 0.0f || cimagf (d1[j]) != 0.0f;
    }
  DP_CHECK_MSG (arm_ok, "every arm is in range");
  const double ry
      = dp_round_worst_ratio (o0, o1, arm, (size_t)n0, b, P, T, xmax);
  const double rd
      = dp_round_worst_ratio (d1, od, arm, (size_t)n0, d, P, T, xmax);
  printf ("pair vs single-bank calls, worst |diff| / bound: y %.3g, dy %.3g\n",
          ry, rd);
  DP_CHECK_MSG (ry <= 1.0, "the pair's out is execute_ctrl's, to rounding");
  DP_CHECK_MSG (rd <= 1.0, "dy is the second bank read as the only bank");
  DP_CHECK_MSG (arm_ok, "every arm is in range");
  DP_CHECK_MSG (live, "the second bank is read");
  /* a ctrl shorter than x is refused, as execute_ctrl refuses it */
  DP_CHECK (dp_Resampler_execute_ctrl_pair (pair, x, N, ctrl, N - 1, o1, d1,
                                            arm, CAP)
            == DP_ERR_INVALID);
  dp_Resampler_destroy (dfirst);
  dp_Resampler_destroy (pair);
  dp_Resampler_destroy (plain);

  /* A dbank over the BUILT-IN bank (bank NULL): read at the built-in
     bank's arm, so it is what that dbank gives as the only bank. */
  enum
  {
    BP = 4096,
    BT = 19
  };
  float *big = malloc (sizeof (float) * BP * BT);
  DP_REQUIRE (big != NULL);
  for (size_t i = 0; i < (size_t)BP * BT; i++)
    big[i] = (float)(0.2 * cos (0.37 * (double)i));
  dp_Resampler_state_t *bi
      = dp_Resampler_create_banks (0.73, NULL, 0, 0, big, BP, BT);
  dp_Resampler_state_t *bo
      = dp_Resampler_create_banks (0.73, big, BP, BT, NULL, 0, 0);
  DP_REQUIRE (bi && bo);
  const int64_t m1
      = dp_Resampler_execute_ctrl_pair (bi, x, N, ctrl, N, o1, d1, arm, CAP);
  const int64_t mo = dp_Resampler_execute_ctrl (bo, x, N, ctrl, N, od, CAP);
  DP_CHECK (m1 > 100 && mo == m1);
  int blive = 0;
  for (int64_t j = 0; j < m1; j++)
    blive |= crealf (d1[j]) != 0.0f || cimagf (d1[j]) != 0.0f;
  const double rb
      = dp_round_worst_ratio (d1, od, arm, (size_t)m1, big, BP, BT, xmax);
  printf ("dbank over the built-in bank, worst |diff| / bound: %.3g\n", rb);
  DP_CHECK_MSG (blive && rb <= 1.0,
                "a dbank over the built-in bank is read at its arm");
  dp_Resampler_destroy (bo);
  dp_Resampler_destroy (bi);
  free (big);
  return 0;
}

/* How the input is cut into calls does not matter (dp_chunk_inv.h), below, at
   and above rate 1. Every call gets exactly the room
   dp_Resampler_execute_max_out() asks for, and rate 1.711 owes more than
   65,536 samples in the one long call. */
static void *
ci_create (void *arg)
{
  return dp_Resampler_create (*(const double *)arg);
}

static void
ci_destroy (void *o)
{
  dp_Resampler_destroy (o);
}

static size_t
ci_execute (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  const size_t room = dp_Resampler_execute_max_out (o, n);
  return dp_Resampler_execute (o, in, n, out, room < out_cap ? room : out_cap);
}

static int
test_chunk_invariance (void)
{
  static const double rates[] = { 0.1, 0.37, 0.5, 0.9, 1.0, 1.711, 4.0 };
  enum
  {
    L = 40000
  };
  float _Complex *in = malloc (L * sizeof *in);
  DP_REQUIRE (in != NULL);
  uint32_t rng = 0x2660u;
  for (size_t i = 0; i < L; i++)
    {
      const float re = (float)(dp_uni (&rng) - 0.5);
      const float im = (float)(dp_uni (&rng) - 0.5);
      in[i]          = CMPLXF (re, im);
    }
  for (size_t k = 0; k < sizeof rates / sizeof *rates; k++)
    {
      dp_Resampler_state_t *r = dp_Resampler_create (rates[k]);
      DP_REQUIRE (r != NULL);
      char name[32];
      snprintf (name, sizeof name, "Resampler(%g)", rates[k]);
      dp_ci_spec_t spec = {
        .name     = name,
        .create   = ci_create,
        .destroy  = ci_destroy,
        .process  = ci_execute,
        .arg      = (void *)&rates[k],
        .in_size  = sizeof (float _Complex),
        .out_size = sizeof (float _Complex),
        .out_cap  = dp_Resampler_execute_max_out (r, L) + 64,
      };
      dp_Resampler_destroy (r);
      DP_CHECK (dp_chunk_invariance (&spec, in, L) == 0);
    }
  free (in);
  return 0;
}

/* The room for a block whose control moves inside it. With what the size call
 * answers, the block is taken whole and gives what it gives with room to
 * spare. Five kinds of block: a control at random in every sample, the first
 * one low; one peak, anywhere; high controls, then NaNs, then none; NaN
 * alone; and one control for all. A NaN runs at the lowest rate, which puts
 * the next output a million samples away, so both are reset after one: a block
 * that owes nothing shows nothing. Every third block follows a push that found
 * its output full, whose sample is still to be served.
 *
 * Sabotage: the first control in place of the largest -> kinds 0 and 1 red;
 * the comparison turned round, which lets a NaN replace the largest so far ->
 * kind 2 red; ctrl_ahead left out of the count -> red. */
static int
the_room_for_a_moving_control (void)
{
  enum
  {
    B     = 257,
    CAP   = 8 * B,
    KINDS = 5,
    RUNS  = 300
  };
  const double    rates[] = { 0.3, 1.0, 1.711, 4.0 };
  float _Complex *in      = malloc (B * sizeof *in);
  float _Complex *few     = malloc (CAP * sizeof *few);
  float _Complex *all     = malloc (2 * CAP * sizeof *all);
  double         *ctrl    = malloc (B * sizeof *ctrl);
  DP_REQUIRE (in && few && all && ctrl);
  uint32_t rng = 2660u;
  for (size_t r = 0; r < sizeof rates / sizeof rates[0]; r++)
    {
      dp_Resampler_state_t *s          = dp_Resampler_create (rates[r]);
      dp_Resampler_state_t *t          = dp_Resampler_create (rates[r]);
      size_t                bad[KINDS] = { 0 };
      DP_REQUIRE (s && t);
      DP_CHECK (dp_Resampler_execute_ctrl_max_out (s, 0, ctrl, 0) == 0);
      DP_CHECK (dp_Resampler_execute_ctrl_max_out (s, B, ctrl, B - 1) == 0);
      for (int k = 0; k < RUNS; k++)
        {
          const int    kind = k % KINDS;
          const size_t n    = 2u + dp_xs32 (&rng) % (B - 1);
          const size_t at   = 1u + dp_xs32 (&rng) % (n - 1u);
          for (size_t i = 0; i < n; i++)
            {
              in[i]   = (float)dp_uni (&rng);
              ctrl[i] = kind == 0   ? 3.0 * dp_uni (&rng) - 0.2
                        : kind == 2 ? (i < at ? 3.0 : 0.0)
                        : kind == 3 ? (double)NAN
                        : kind == 4 ? 0.7
                                    : 0.0;
            }
          if (kind == 0)
            ctrl[0] = -0.2;
          if (kind == 1)
            ctrl[at] = 3.0;
          /* as many as the search has running maxima */
          for (size_t i = at; kind == 2 && i < n && i < at + 16; i++)
            ctrl[i] = (double)NAN;
          if (k % 3 == 0)
            {
              dp_resamp_execute_ctrl_push (s, 1.0f, 0.0, few, 0);
              dp_resamp_execute_ctrl_push (t, 1.0f, 0.0, all, 0);
            }
          const size_t room
              = dp_Resampler_execute_ctrl_max_out (s, n, ctrl, n);
          DP_REQUIRE (room <= CAP);
          DP_CHECK (dp_Resampler_execute_ctrl_pair_max_out (s, n, ctrl, n)
                    == room);
          const int64_t a
              = dp_Resampler_execute_ctrl (s, in, n, ctrl, n, few, room);
          const int64_t b
              = dp_Resampler_execute_ctrl (t, in, n, ctrl, n, all, 2 * CAP);
          bad[kind] += a != b || dp_Resampler_get_consumed (s) != n
                       || memcmp (few, all, (size_t)a * sizeof *few) != 0;
          if (kind == 2 || kind == 3)
            {
              dp_Resampler_reset (s);
              dp_Resampler_reset (t);
            }
        }
      for (int kind = 0; kind < KINDS; kind++)
        DP_CHECK_MSG (bad[kind] == 0, "a block of each kind is taken whole");
      dp_Resampler_destroy (s);
      dp_Resampler_destroy (t);
    }
  free (in);
  free (few);
  free (all);
  free (ctrl);
  return 0;
}

int
main (void)
{
  /* A rate outside dp_resamp_rate_ok() is refused (doppler#2640): rate 0
     used to build an all-zero resampler, and 0.0 was this test's rate. */
  DP_CHECK (dp_Resampler_create (0.0) == NULL);
  DP_CHECK (dp_Resampler_create (NAN) == NULL);

  dp_Resampler_state_t *obj = dp_Resampler_create (1.0);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;
  DP_CHECK (dp_Resampler_set_rate (obj, -1.0) == DP_ERR_INVALID);
  DP_CHECK (dp_Resampler_get_rate (obj) == 1.0);
  DP_CHECK (dp_Resampler_set_rate (obj, 0.5) == DP_OK);
  DP_CHECK (dp_Resampler_get_rate (obj) == 0.5);

  /* no step() generated (--no-step) */

  DP_CHECK (test_chunk_invariance () == 0);

  /* reset */
  dp_Resampler_reset (obj);

  dp_Resampler_destroy (obj);

  /* serializable state — forwarded to the resamp leaf; split a stream, hand
   * the state to a fresh Resampler, and resume bit-for-bit. */
  {
    const size_t    L = 512, cut = 157, CAP = 1024;
    float _Complex *in   = malloc (L * sizeof (float _Complex));
    float _Complex *outA = malloc (CAP * sizeof (float _Complex));
    float _Complex *outB = malloc (CAP * sizeof (float _Complex));
    for (size_t i = 0; i < L; i++)
      in[i]
          = (float)cos (0.03 * (double)i) + I * (float)sin (0.03 * (double)i);

    dp_Resampler_state_t *ra = dp_Resampler_create (0.5);
    size_t                nA = dp_Resampler_execute (ra, in, L, outA, L);
    dp_Resampler_destroy (ra);

    dp_Resampler_state_t *r1   = dp_Resampler_create (0.5);
    size_t                nB   = dp_Resampler_execute (r1, in, cut, outB, cut);
    size_t                sb   = dp_Resampler_state_bytes (r1);
    void                 *blob = malloc (sb);
    dp_Resampler_get_state (r1, blob);
    dp_Resampler_destroy (r1);

    dp_Resampler_state_t *r2 = dp_Resampler_create (0.5);
    DP_CHECK (dp_Resampler_set_state (r2, blob) == DP_OK);
    ((char *)blob)[0] ^= (char)0xFF; /* clobber envelope -> reject */
    DP_CHECK (dp_Resampler_set_state (r2, blob) == DP_ERR_INVALID);
    ((char *)blob)[0] ^= (char)0xFF;
    nB += dp_Resampler_execute (r2, in + cut, L - cut, outB + nB, L - cut);
    dp_Resampler_destroy (r2);
    free (blob);

    DP_CHECK (nA == nB);
    for (size_t i = 0; i < nA && i < nB; i++)
      DP_CHECK (crealf (outA[i]) == crealf (outB[i])
                && cimagf (outA[i]) == cimagf (outB[i]));
    free (in);
    free (outA);
    free (outB);
  }
  /* ── pass_capacity: emission stops at max_out (jm gh-138) ────────── */
  {
    /* The wrapper used to hand the leaf a fixed capacity no
     * matter what the caller had allocated; it now forwards the real
     * capacity, so an under-sized buffer truncates instead of overruns. */
    dp_Resampler_state_t *r = dp_Resampler_create (1.0);
    float _Complex in[64], out[64];
    DP_CHECK (r != NULL);
    for (int i = 0; i < 64; i++)
      {
        in[i]  = (float)i + 0.0f * I;
        out[i] = 42.0f + 42.0f * I;
      }
    size_t n = dp_Resampler_execute (r, in, 64, out, 5);
    DP_CHECK (n <= 5);
    for (size_t i = n; i < 64; i++)
      DP_CHECK (out[i] == 42.0f + 42.0f * I); /* tail untouched */

    /* Zero capacity emits nothing at all. */
    DP_CHECK (dp_Resampler_execute (r, in, 64, out, 0) == 0);

    double ctrl[64];
    for (int i = 0; i < 64; i++)
      ctrl[i] = 0.0;
    int64_t n3 = dp_Resampler_execute_ctrl (r, in, 64, ctrl, 64, out, 3);
    DP_CHECK (n3 >= 0 && n3 <= 3);

    /* A ctrl shorter than x is a refusal, distinct from an empty result. */
    DP_CHECK (dp_Resampler_execute_ctrl (r, in, 64, ctrl, 32, out, 64)
              == DP_ERR_INVALID);
    DP_CHECK (dp_Resampler_execute_ctrl (r, in, 0, ctrl, 0, out, 64) == 0);
    dp_Resampler_destroy (r);
  }

  DP_CHECK (test_create_banks_and_pair () == 0);
  DP_CHECK (the_room_for_a_moving_control () == 0);

  DP_TEST_END ("test_Resampler_core");
}

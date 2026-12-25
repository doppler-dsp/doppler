/**
 * @file correlator_dwell.c
 * @brief dp_correlator_dwell_fill() against where the decisions fall.
 *
 * A search on a signal that is always there reports a hit at the end of every
 * dwell, so the hits' own positions say how long a dwell is and where each
 * began. The stream goes in a few samples at a time, and after each call the
 * fill is held to the samples in since the last hit over the samples between
 * two hits. The control reads the fill as if a dwell were one code period.
 *
 *   validate_correlator_dwell [--check] [--emit]
 */
#include "doppler/correlator/correlator_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int
main (int argc, char **argv)
{
  enum
  {
    SF   = 31,
    SPC  = 4,
    STEP = 5
  };
  int check = 0, emit = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      emit |= strcmp (argv[i], "--emit") == 0;
    }
  static const struct
  {
    double span; /* native half-spans searched */
    int    epochs;
  } c[]               = { { 0.0, 1 }, { 3.5, 1 }, { 3.5, 7 } };
  const double native = 1e6 / (2.0 * SF);
  uint8_t      code[SF];
  uint32_t     st = 17u;
  for (size_t i = 0; i < SF; i++)
    code[i] = dp_bit (&st) > 0 ? 0u : 1u;
  if (emit)
    printf ("# dwell_fill\nspans,epochs,decisions,dwell,at_decision,highest,"
            "worst,by_period\n");
  for (size_t k = 0; k < sizeof c / sizeof *c; k++)
    {
      dp_correlator_state_t *d = dp_correlator_create_continuous (
          code, SF, SPC * 1e6, 1e6, 2700.0, 55.0, c[k].span * native, 1e-3,
          0.9, 0, c[k].epochs, 0.0);
      DP_REQUIRE (d != NULL);
      const size_t n    = check ? 400000u : 8000000u;
      double      *fill = malloc (n / STEP * sizeof *fill);
      size_t      *hit  = malloc (n / STEP * sizeof *hit);
      DP_REQUIRE (fill != NULL && hit != NULL);
      size_t   calls = 0, nh = 0, last = 0, dwell = 0;
      int      even = 1;
      uint32_t ns   = 5u;
      for (size_t t = 0; t + STEP <= n; t += STEP, calls++)
        {
          float _Complex x[STEP];
          dp_correlator_hit_t h[4];
          for (size_t i = 0; i < STEP; i++)
            x[i] = 0.4f * dp_cgauss (&ns)
                   + (code[(t + i) / SPC % SF] ? -1.0f : 1.0f);
          const size_t m = dp_correlator_push (d, x, STEP, h, 4);
          if (m)
            {
              const size_t at = (size_t)h[m - 1].samples_consumed;
              if (nh++ == 1)
                dwell = at - last;
              else if (nh > 2)
                even &= at - last == dwell;
              last = at;
            }
          hit[calls]  = nh ? last : SIZE_MAX;
          fill[calls] = dp_correlator_dwell_fill (d);
        }
      DP_CHECK_MSG (nh > 100 && even, "a decision every dwell");
      double worst = 0.0, by_period = 0.0, at_hit = 0.0, high = 0.0;
      for (size_t q = 0; q < calls; q++)
        {
          if (hit[q] == SIZE_MAX)
            continue;
          const double in = (double)((q + 1) * STEP - hit[q]);
          worst           = fmax (worst, fabs (fill[q] - in / (double)dwell));
          by_period = fmax (by_period, fabs (fmod (in, SF * SPC) / (SF * SPC)
                                             - in / (double)dwell));
          high      = fmax (high, fill[q]);
          if (in < STEP)
            at_hit = fmax (at_hit, fill[q]);
        }
      DP_CHECK_MSG (worst < 1e-12, "the fill is the share of it that is in");
      DP_CHECK_MSG (high < 1.0 && high > 1.0 - 2.0 * STEP / (double)dwell,
                    "and nears 1 without reaching it");
      DP_CHECK_MSG (by_period > 0.5, "one period is not the dwell");
      if (emit)
        printf ("%.1f,%d,%zu,%zu,%.4f,%.4f,%.1e,%.3f\n", c[k].span,
                c[k].epochs, nh, dwell, at_hit, high, worst, by_period);
      free (fill);
      free (hit);
      dp_correlator_destroy (d);
    }
  if (emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_correlator_dwell");
}

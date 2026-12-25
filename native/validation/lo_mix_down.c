/**
 * @file lo_mix_down.c
 * @brief Validation: how far the LO's two ways of mixing a block down are
 *        from the exact product, over phase step and block length.
 *
 * Usage:  lo_mix_down [--check]
 *
 * dp_lo_mix_down() and the per-sample form (x conj (dp_lo_step_ctrl())) against
 * x exp (-2 pi i ph / 2^32), ph the integer phase, in double. A row is one
 * block length: the worst error of each form over every phase step tried,
 * as a fraction of the sample's magnitude, and the step it was at. The steps
 * are the ones with structure (0, 1, half and one table entry, a quarter and
 * half a cycle, each a word either side) and drawn ones.
 *
 * Asserted on every run: both forms within the header's bound, one step of
 * the phase table (2 pi / 65536), and the block's final phase word the
 * per-sample form's. The control: the same block against a phase one table
 * step on breaks the bound. --check draws fewer steps.
 */
#include "doppler/dp_complex.h"
#include "doppler/lo/lo_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_MAX 65536u
#define TURN 4294967296.0

int
main (int argc, char **argv)
{
  const int           check = argc > 1 && strcmp (argv[1], "--check") == 0;
  const size_t        drawn = check ? 8 : 400;
  static const size_t lens[]
      = { 1, 2, 64, 127, 128, 129, 1000, 3500, 4096, N_MAX };
  static const uint32_t marks[]
      = { 0u, 1u << 15, 1u << 16, 1u << 25, 1u << 30, 1u << 31 };
  const double    bound  = 2.0 * M_PI / 65536.0;
  const size_t    n_mark = sizeof marks / sizeof *marks;
  float _Complex *x      = malloc (N_MAX * sizeof *x);
  float _Complex *y      = malloc (N_MAX * sizeof *y);
  DP_REQUIRE (x && y);
  uint32_t r = 3971u;
  for (size_t i = 0; i < N_MAX; i++)
    {
      const double t = 2.0 * M_PI * (double)dp_xs32 (&r) / TURN;
      x[i]           = (float _Complex)cexp (I * t);
    }
  printf ("bound %.3e of the sample's magnitude\n", bound);
  printf ("%8s %12s %10s %12s %10s\n", "length", "block", "at step",
          "per sample", "at step");
  double shifted = 0.0;
  for (size_t li = 0; li < sizeof lens / sizeof *lens; li++)
    {
      double   wb = 0.0, ws = 0.0;
      uint32_t ab = 0, as = 0;
      int      words = 1;
      for (size_t k = 0; k < 3 * n_mark + drawn; k++)
        {
          const uint32_t inc = k < 3 * n_mark
                                   ? marks[k / 3] + (uint32_t)(k % 3) - 1u
                                   : dp_xs32 (&r);
          dp_lo_state_t  a, b;
          dp_lo_init (&a, 0.0);
          a.phase_inc = inc;
          dp_lo_set_phase (&a, dp_xs32 (&r));
          b           = a;
          uint32_t ph = a.phase;
          DP_REQUIRE (dp_lo_mix_down (&a, x, lens[li], 0.0, y, N_MAX)
                      == lens[li]);
          for (size_t i = 0; i < lens[li]; i++, ph += inc)
            {
              const double t          = 2.0 * M_PI * (double)ph / TURN;
              const double _Complex e = (double _Complex)x[i] * cexp (-I * t);
              const float _Complex p  = x[i] * conjf (dp_lo_step (&b));
              const double m          = cabs ((double _Complex)x[i]);
              const double eb         = cabs ((double _Complex)y[i] - e) / m;
              const double es         = cabs ((double _Complex)p - e) / m;
              if (eb > wb)
                wb = eb, ab = inc;
              if (es > ws)
                ws = es, as = inc;
              shifted = fmax (shifted, cabs ((double _Complex)y[i]
                                             - e * cexp (-I * 1.1 * bound))
                                           / m);
            }
          words &= a.phase == b.phase && a.phase == ph;
        }
      printf ("%8zu %12.3e 0x%08x %12.3e 0x%08x\n", lens[li], wb, (unsigned)ab,
              ws, (unsigned)as);
      DP_CHECK_MSG (words, "the block ends on the per-sample phase word");
      DP_CHECK_MSG (wb <= bound, "the block is within the header's bound");
      /* the table's own rounding rides on its step */
      DP_CHECK_MSG (ws <= bound + 1e-6, "so is the per-sample form");
    }
  DP_CHECK_MSG (shifted > bound, "the bound rejects a phase one step off");
  free (x);
  free (y);
  DP_TEST_END ("lo_mix_down");
}

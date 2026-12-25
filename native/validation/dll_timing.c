/**
 * @file dll_timing.c
 * @brief What the Dll says about its own time, against what it does.
 *
 *   lock_interval  dp_dll_get_lock_interval() beside the samples between two
 *                  changes of the lock statistic, counted: one segment, four,
 *                  and four with the data-symbol period on, on data that turns
 *                  over every symbol, on random data and on noise alone. The
 *                  control is the interval a reader would take from the
 *                  correlation window, which is shorter than the symbol.
 *   code_wraps     dp_dll_get_code_wraps() beside a second Dll fed the same
 *                  samples one at a time, whose dp_dll_get_code_phase() falls
 *                  at each wrap. Calls of a period, of several, of under one
 *                  and of drawn lengths, on a code fast enough that the wrap
 *                  slides across the calls' edges. The control puts the wraps
 *                  at whole periods from the call's start.
 *
 *   validate_dll_timing            the long run
 *   validate_dll_timing --check    the regression subset
 *   ... --emit                     CSV blocks, for the report
 */
#include "doppler/dll/dll_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_emit;

static void
make_code (uint8_t *code, size_t sf)
{
  uint32_t st = 17u;
  for (size_t i = 0; i < sf; i++)
    code[i] = dp_bit (&st) > 0 ? 0u : 1u;
}

static int
lock_interval (size_t periods)
{
  enum
  {
    SF    = 63,
    SPS   = 4,
    TE    = SF * SPS,
    LOOKS = 10
  };
  static const struct
  {
    size_t segments;
    double period;
  } c[] = { { 1, 0.0 }, { 4, 0.0 }, { 4, 4.0 }, { 4, 4.19 }, { 4, 5.33 } };
  static const char *const sigs[] = { "none", "random", "turning over" };
  uint8_t                  code[SF];
  make_code (code, SF);
  if (g_emit)
    printf ("# lock_interval\n"
            "segments,period,data,decisions,counted,said,by_window\n");
  for (size_t k = 0; k < sizeof c / sizeof *c; k++)
    for (int sig = 2; sig >= 0; sig--)
      {
        dp_dll_state_t *d = dp_dll_create (code, SF, SPS, 0.0, 0.002, 0.707,
                                           0.5, c[k].segments);
        DP_REQUIRE (d != NULL);
        if (c[k].period > 0.0)
          DP_REQUIRE (dp_dll_set_symbol_period (d, c[k].period) == DP_OK);
        DP_REQUIRE (dp_dll_configure_lock (d, 1e-3, LOOKS, 0.0) == DP_OK);
        /* The symbol in samples; without a period, one that never ends. */
        const double sym = c[k].period * TE / (double)c[k].segments;
        uint32_t     nst = 77u, bst = 5u;
        float _Complex x[TE], y[8];
        double bit = 1.0, next = sym, was = 0.0;
        size_t t = 0, first = 0, last = 0, n = 0;
        for (size_t p = 0; p < periods; p++)
          {
            for (size_t i = 0; i < TE; i++, t++)
              {
                if (sym > 0.0 && (double)t >= next)
                  {
                    bit = sig == 2 ? -bit : dp_bit (&bst) > 0 ? 1.0 : -1.0;
                    next += sym;
                  }
                const double s
                    = (sig > 0) * bit * (code[i / SPS] ? -1.0 : 1.0);
                x[i] = (float)s + dp_cgauss (&nst);
              }
            (void)dp_dll_steps (d, x, TE, y, 8);
            const double now = dp_dll_get_lock_stat (d);
            /* The first eighth is the window being found. */
            if (now != was && p >= periods / 8)
              {
                if (!n++)
                  first = t;
                last = t;
              }
            was = now;
          }
        DP_REQUIRE (n > 100);
        const double got   = (double)(last - first) / (double)(n - 1);
        const double said  = dp_dll_get_lock_interval (d);
        const double win   = c[k].period > 0.0
                                 ? (double)dp_dll_get_symbol_window (d) * LOOKS
                                       * TE / (double)c[k].segments
                                 : 0.0;
        const int    exact = sig == 2 || c[k].period == 0.0;
        DP_CHECK_MSG (got > 0.999 * said
                          && got < (exact ? 1.001 : 1.03) * said,
                      "the decisions come as often as said");
        DP_CHECK_MSG (win == 0.0 || got > 1.1 * win,
                      "and not as often as the window would say");
        if (g_emit)
          printf ("%zu,%.2f,%s,%zu,%.2f,%.2f,%.2f\n", c[k].segments,
                  c[k].period, sigs[sig], n - 1, got, said, win);
        dp_dll_destroy (d);
      }
  return 0;
}

static int
code_wraps (int calls)
{
  enum
  {
    SF  = 31,
    SPS = 4,
    TE  = SF * SPS,
    MAX = 5 * TE
  };
  static const struct
  {
    const char *name;
    size_t      len; /* 0: drawn, 1 to MAX */
  } c[] = { { "a period", TE },
            { "five periods", MAX },
            { "7 samples", 7 },
            { "one and a half", 3 * TE / 2 },
            { "drawn", 0 } };
  uint8_t code[SF];
  make_code (code, SF);
  if (g_emit)
    printf ("# code_wraps\n"
            "call,calls,wraps,said,none,two,worst,by_period\n");
  for (size_t k = 0; k < sizeof c / sizeof *c; k++)
    {
      /* a reports; b is the truth, one sample at a time. */
      dp_dll_state_t *a
          = dp_dll_create (code, SF, SPS, 11.3, 1e-4, 0.707, 0.5, 4);
      dp_dll_state_t *b
          = dp_dll_create (code, SF, SPS, 11.3, 1e-4, 0.707, 0.5, 4);
      DP_REQUIRE (a != NULL && b != NULL);
      dp_dll_set_rate_aid (a, 2e-3);
      dp_dll_set_rate_aid (b, 2e-3);
      static float _Complex x[MAX], y[64];
      double   at[16], worst = 0.0, naive = 0.0;
      uint32_t st = 3u, lst = 9u;
      size_t   wraps = 0, said = 0, none = 0, two = 0;
      for (int q = 0; q < calls; q++)
        {
          const size_t len = c[k].len ? c[k].len : 1u + dp_xs32 (&lst) % MAX;
          for (size_t i = 0; i < len; i++)
            x[i] = dp_cgauss (&st);
          (void)dp_dll_steps (a, x, len, y, 64);
          const size_t n = dp_dll_get_code_wraps (a, at, 16);
          size_t       w = 0;
          for (size_t i = 0; i < len; i++)
            {
              const double was = dp_dll_get_code_phase (b);
              (void)dp_dll_steps (b, x + i, 1, y, 64);
              if (dp_dll_get_code_phase (b) >= was)
                continue;
              /* It wrapped within sample i: from i to i + 1. */
              if (w < n)
                worst = fmax (
                    worst, fmax ((double)i - at[w], at[w] - (double)i - 1.0));
              w++;
              naive = fmax (naive, fabs ((double)(w * TE) - (double)i));
            }
          DP_CHECK_MSG (w == n, "as many wraps as said");
          wraps += w;
          said += n;
          none += w == 0;
          two += w == 2;
        }
      DP_CHECK_MSG (worst < 0.05, "each in the sample it fell in");
      DP_CHECK_MSG (naive > 1.0, "and not at whole periods from the start");
      if (g_emit)
        printf ("%s,%d,%zu,%zu,%zu,%zu,%.4f,%.1f\n", c[k].name, calls, wraps,
                said, none, two, worst, naive);
      dp_dll_destroy (a);
      dp_dll_destroy (b);
    }
  return 0;
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      g_emit |= strcmp (argv[i], "--emit") == 0;
    }
  DP_CHECK (lock_interval (check ? 8000 : 80000) == 0);
  DP_CHECK (code_wraps (check ? 600 : 20000) == 0);
  if (g_emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_dll_timing");
}

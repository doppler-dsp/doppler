/*
 * test_wfm_dsss_cps.c -- the continuous-DSSS chip rate is the correctly
 * rounded quotient on every compiler.
 *
 * dp_wfm_source_dsss_cps returns chips per data symbol, (fs / sps) /
 * symbol_rate, and dp_wfm_dsss_cont_edge places every symbol edge from it.
 * An edge is a decision, so the number must not depend on how a compiler
 * rewrites two divisions under -ffast-math: fs / (sps * symbol_rate) or a
 * reciprocal multiply is a few ulps off, and that moves an edge wherever
 * k * cps sits within rounding of a whole chip (#3833).
 *
 * This file is compiled WITHOUT fast math (wfmcompose/CMakeLists.txt), so
 * the expression below is IEEE's: two correctly rounded divisions in the
 * order written. The library's value must equal it bit for bit over a sweep
 * of rates that includes the CLI golden's 6138000 / 2 / 2700. On 1080 sweep
 * points the reassociated form differs on 35 and the reciprocal form on
 * 243, so either rewrite inside the library turns this red.
 */
#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_defaults.h" /* DP_WFM_SOURCE_DEFAULTS */
#include "dp_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

int
main (void)
{
  static const double fss[] = { 6138000.0, 1e6,      2.048e6, 3.069e6, 5.115e6,
                                10.23e6,   1.2288e6, 61.44e6, 250e3,   4e6 };
  static const int    spss[] = { 1, 2, 3, 4, 5, 7, 8, 10, 16 };
  static const double srs[]
      = { 2700.0, 50.0,   1000.0, 12500.0, 3300.0, 999.7,
          1200.0, 9600.0, 250.0,  4800.0,  700.0,  2400.0 };

  dp_wfm_source_t src = DP_WFM_SOURCE_DEFAULTS;
  src.type            = DP_WFM_SYNTH_DSSS;

  size_t n = 0, bad = 0;
  for (size_t a = 0; a < sizeof fss / sizeof *fss; a++)
    for (size_t b = 0; b < sizeof spss / sizeof *spss; b++)
      for (size_t c = 0; c < sizeof srs / sizeof *srs; c++)
        {
          src.sps          = spss[b];
          src.symbol_rate  = srs[c];
          const double got = dp_wfm_source_dsss_cps (&src, fss[a]);
          const double want
              = (fss[a] / (double)spss[b]) / srs[c]; /* IEEE, as written */
          n++;
          if (memcmp (&got, &want, sizeof got) != 0)
            {
              if (bad++ < 5)
                printf ("  fs %.17g sps %d symbol_rate %.17g: got %.17g, "
                        "want %.17g\n",
                        fss[a], spss[b], srs[c], got, want);
            }
        }
  printf ("dsss cps: %zu of %zu sweep points differ from the correctly "
          "rounded quotient\n",
          bad, n);
  DP_CHECK_MSG (bad == 0, "the chip rate is the correctly rounded "
                          "(fs / sps) / symbol_rate at every sweep point");

  /* The CLI golden's geometry, named: 6138000 / 2 / 2700. */
  src.sps         = 2;
  src.symbol_rate = 2700.0;
  const double g  = dp_wfm_source_dsss_cps (&src, 6138000.0);
  const double w  = (6138000.0 / 2.0) / 2700.0;
  DP_CHECK_MSG (memcmp (&g, &w, sizeof g) == 0,
                "6138000 / 2 / 2700 is the correctly rounded quotient");
  DP_TEST_END ("wfm_dsss_cps");
}

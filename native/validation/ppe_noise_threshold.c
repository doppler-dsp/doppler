/**
 * @file ppe_noise_threshold.c
 * @brief How often noise alone passes PolynomialPhaseEstimator's noise
 *        threshold, against the probability it was asked for.
 *
 * ppe_core.h derives the threshold from the search's expected upcrossings
 * (dp_ppe_noise_cells()) and says how close the delivered rate is. This is
 * where that is measured: noise from the shipped awgn, the shipped
 * estimator, and dp_ppe_noise_threshold_db() at the length estimated over.
 *
 * Six rows. Gaussian noise at 3,352 and 4,692 samples, the lengths
 * AsyncDsssReceiver's hand-over estimates over at 415.1-B-1; the same with
 * each sample squared, the noise that hand-over's squaring leaves; Gaussian
 * noise at 512 samples; and 3,352 samples with a chirp-rate search.
 *
 * Each dwell is held to two thresholds: the derived one, and the one that
 * counts a separate cell a sample, ln(n / pfa) bin means, which is what the
 * receiver used before doppler#3293. The second is the failing case: it must
 * read over.
 *
 * Asserted at the two lengths, without a rate search: on Gaussian noise the
 * rate is not shown to be outside 10% of the design, on squared noise not
 * shown to exceed it, and the separate-cell threshold is shown to pass more
 * than 1.1 times the design. The 512-sample row and the rate-search row are
 * printed. The report (src/doppler/estimation/tests/validation/ppe) runs
 * enough dwells to put the whole interval inside, and asserts that.
 *
 * --check: 1,024 samples at a pfa of 0.1, 4,000 dwells of Gaussian noise:
 * the count within 4 standard deviations of the design, and the
 * separate-cell threshold's outside it.
 *
 * Usage:  validate_ppe_noise_threshold [--check] [--emit]
 *             [--row N] [--dwells N] [--seed S]
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/dp_complex.h"
#include "doppler/ppe/ppe_core.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PN_PFA 1e-3
#define PN_DWELLS 200000u
#define PN_TOL 0.1

typedef struct
{
  size_t n;
  int    squared;
  double max_rate;
} pn_row_t;

static const pn_row_t ROWS[]
    = { { 3352, 0, 0.0 }, { 4692, 0, 0.0 }, { 3352, 1, 0.0 },
        { 4692, 1, 0.0 }, { 512, 0, 0.0 },  { 3352, 0, 2e-7 } };
#define N_ROWS (sizeof ROWS / sizeof *ROWS)

/* Dwells of noise that pass the derived threshold (k) and the separate-cell
   one (k_sep), of `dwells`. */
static int
count_passes (const pn_row_t *r, double pfa, size_t dwells, uint64_t seed,
              size_t *k, size_t *k_sep)
{
  dp_ppe_state_t  *p = dp_ppe_create (r->n, r->max_rate);
  dp_awgn_state_t *g = dp_awgn_create (seed, 1.0f);
  float _Complex  *y = malloc (r->n * sizeof *y);
  DP_REQUIRE (p && g && y);
  double       t   = 0.0;
  const double thr = dp_ppe_noise_threshold_db (p, r->n, pfa);
  DP_REQUIRE (dp_ppe_noise_design (r->n, r->max_rate, pfa, &t) == thr);
  /* The same dB scale, at a separate cell a sample and a rate row. */
  const double sep
      = thr + 10.0 * log10 (log ((double)r->n * (double)p->n_rate / pfa) / t);
  *k = *k_sep = 0;
  for (size_t d = 0; d < dwells; d++)
    {
      DP_REQUIRE (dp_awgn_generate (g, r->n, y, r->n) == r->n);
      if (r->squared)
        for (size_t i = 0; i < r->n; i++)
          y[i] *= y[i];
      const double s = dp_ppe_estimate (p, y, r->n).snr_db;
      *k += s > thr;
      *k_sep += s > sep;
    }
  free (y);
  dp_awgn_destroy (g);
  dp_ppe_destroy (p);
  return 0;
}

static int
check (void)
{
  const pn_row_t r   = { 1024, 0, 0.0 };
  const double   pfa = 0.1;
  const size_t   n   = 4000;
  size_t         k, k_sep;
  DP_REQUIRE (count_passes (&r, pfa, n, 3293u, &k, &k_sep) == 0);
  const double want = pfa * (double)n;
  const double sd   = sqrt (want * (1.0 - pfa));
  printf ("  %zu samples, pfa %.1f: %zu of %zu dwells pass, %.0f designed; "
          "a separate cell a sample %zu\n",
          r.n, pfa, k, n, want, k_sep);
  DP_CHECK_MSG (fabs ((double)k - want) <= 4.0 * sd,
                "noise passes at the probability asked for");
  DP_CHECK_MSG ((double)k_sep - want > 4.0 * sd,
                "the control: a separate cell a sample passes more");
  DP_TEST_END ("validate_ppe_noise_threshold --check");
}

int
main (int argc, char **argv)
{
  int      emit = 0, chk = 0;
  long     only   = -1;
  size_t   dwells = PN_DWELLS;
  uint64_t seed   = 1;
  for (int i = 1; i < argc; i++)
    {
      emit |= strcmp (argv[i], "--emit") == 0;
      chk |= strcmp (argv[i], "--check") == 0;
      if (strcmp (argv[i], "--row") == 0 && i + 1 < argc)
        only = strtol (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--dwells") == 0 && i + 1 < argc)
        dwells = strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--seed") == 0 && i + 1 < argc)
        seed = strtoull (argv[++i], NULL, 10);
    }
  if (chk)
    return check ();
  DP_REQUIRE (dwells >= 1 && only < (long)N_ROWS);
  if (emit)
    printf ("# noise\nn,squared,max_rate,pfa,dwells,passed,separate\n");
  for (size_t i = 0; i < N_ROWS; i++)
    {
      if (only >= 0 && (size_t)only != i)
        continue;
      const pn_row_t *r = &ROWS[i];
      size_t          k, k_sep;
      DP_REQUIRE (
          count_passes (r, PN_PFA, dwells, 1000u * seed + i, &k, &k_sep) == 0);
      double lo, hi, slo, shi;
      dp_wilson ((double)k, (double)dwells, &lo, &hi);
      dp_wilson ((double)k_sep, (double)dwells, &slo, &shi);
      if (emit)
        printf ("%zu,%d,%g,%g,%zu,%zu,%zu\n", r->n, r->squared, r->max_rate,
                PN_PFA, dwells, k, k_sep);
      else
        printf ("  %4zu samples%s, max_rate %g: %.2e [%.2e, %.2e] of %zu "
                "dwells; a separate cell a sample %.2e [%.2e, %.2e]\n",
                r->n, r->squared ? " squared" : "", r->max_rate,
                (double)k / (double)dwells, lo, hi, dwells,
                (double)k_sep / (double)dwells, slo, shi);
      /* A shard of a larger run is judged by the run. */
      if (emit || r->n < 3000 || r->max_rate > 0.0)
        continue;
      DP_CHECK_MSG (lo <= PN_PFA * (r->squared ? 1.0 : 1.0 + PN_TOL),
                    "the rate is not shown to exceed what is claimed");
      if (!r->squared)
        DP_CHECK_MSG (hi >= PN_PFA * (1.0 - PN_TOL),
                      "the rate is not shown to be under what is claimed");
      DP_CHECK_MSG (slo > PN_PFA * (1.0 + PN_TOL),
                    "the control: a separate cell a sample passes more");
    }
  if (emit)
    DP_TEST_EMIT_END ("validate_ppe_noise_threshold");
  DP_TEST_END ("validate_ppe_noise_threshold");
}

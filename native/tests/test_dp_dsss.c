/**
 * @file test_dp_dsss.c
 * @brief `dp_dsss_test.h`'s self-test: the capture's level and structure.
 *
 * The DSSS receiver suites take their capture from this header, so the
 * level it labels is the level every one of their claims is stated at.
 *
 * ## The level is the label (#689)
 *
 * Until #689 the header scaled `dp_cgauss` (`E|z|^2 = 1`) by
 * `sigma / sqrt(2)`, the factor for the other complex-Gaussian convention,
 * so every capture ran 3.01 dB quieter than it claimed, and this file
 * asserted that measured defect so it could not drift unseen. The noise now
 * comes from the shipped `awgn`, sized by dp_awgn_amplitude_for_snr(), and
 * this file asserts the corrected contract: a capture asking for a C/N0
 * delivers it, its noise power counted over both rails. Restoring the
 * `/ sqrt(2)` (or any other per-rail reading) turns it red.
 */
#include "dp_dsss_test.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/** @brief The length-7 m-sequence the DSSS suites use. Kept local for the
 * reason the header states: a `static const` array in a shared header draws
 * `-Wunused-const-variable` from every includer that does not touch it. */
static const uint8_t CODE7[7] = { 1, 1, 1, 0, 1, 0, 0 };

/** @brief Mean |x|^2 over `[lo, hi)`. */
static double
mean_power (const float _Complex *x, size_t lo, size_t hi)
{
  double s = 0.0;
  size_t i;
  for (i = lo; i < hi; i++)
    {
      double re = (double)crealf (x[i]), im = (double)cimagf (x[i]);
      s += re * re + im * im;
    }
  return (hi > lo) ? s / (double)(hi - lo) : 0.0;
}

/* dp_dsss_sync_ber() measures, aligned by the meter's sync and scored at
 * that alignment (doppler#3396). Three cases, each one a best-lag search
 * gets wrong or a placement rule must hold:
 *   1. a link at a lag of hundreds, its decisions exact but 1 in 40 flipped
 *      in the back half: the rate it returns is that rate, to the symbol;
 *   2. symbols that carry OTHER data: NAN, where a search over lags and
 *      sign returns its best reading, about 0.4 at this length, as if it
 *      were a rate;
 *   3. a constant run (a code-only window) where the back half's marker
 *      would sit: the placement moves the marker off it and the rate is
 *      still measured, 0;
 *   4. a payload that repeats, so two tiles align at different lags: NAN,
 *      an ambiguous record and not a rate;
 *   5. the least record, of random data at 4 dB, is refused under 2 % of
 *      the time, and one a symbol shorter always.
 * Sabotage: return a best-lag minimum where no tile aligns -> case 2 reads
 * a number, red; place the marker where it falls (no
 * dp_ber_marker_place()) -> case 3 refuses, red; take the first tile's
 * alignment when two disagree -> case 4 reads a rate, red; a 64-symbol
 * marker, or half the search, at that least -> case 5 refuses more, red. */
static void
sync_ber_case (size_t n_sym, long lag, size_t n_rx, int other, size_t run_at,
               size_t run_len, size_t flip_every, size_t period, double *out)
{
  double         *data  = malloc (n_sym * sizeof *data);
  double         *alt   = malloc (n_sym * sizeof *alt);
  float _Complex *rx    = malloc (n_rx * sizeof *rx);
  uint32_t        st    = 0x3396u;
  size_t          flips = 0;
  for (size_t i = 0; i < n_sym; i++)
    {
      data[i] = (dp_xs32 (&st) >> 31) ? 1.0 : -1.0;
      alt[i]  = (dp_xs32 (&st) >> 31) ? 1.0 : -1.0;
    }
  for (size_t i = run_at; i < run_at + run_len && i < n_sym; i++)
    data[i] = 1.0; /* a code-only window: the code alone, symbol +1 */
  /* a repeating payload: data[i] = data[i mod period] */
  for (size_t i = period; period && i < n_sym; i++)
    data[i] = data[i % period];
  for (size_t i = 0; i < n_rx; i++)
    {
      const long   k = (long)i + lag;
      const double v
          = (k >= 0 && (size_t)k < n_sym) ? (other ? alt : data)[k] : 1.0;
      /* a flip every flip_every-th symbol of the back half */
      const int f = flip_every && i >= n_rx / 2 && (i % flip_every) == 0;
      flips += (size_t)f;
      rx[i] = (float)(f ? -v : v);
    }
  out[0] = dp_dsss_sync_ber (rx, n_rx, data, n_sym);
  out[1] = (double)flips;
  free (rx);
  free (alt);
  free (data);
}

static void
test_sync_ber (void)
{
  double r[2];
  /* 1. lag 600 of a 2,000-symbol record, 1,200 out, 1 in 40 flipped in the
     back half: the back half's 600 symbols carry 15 flips, all scored */
  sync_ber_case (2000, 600, 1200, 0, 0, 0, 40, 0, r);
  DP_CHECK_MSG (r[0] == r[0], "an aligned link is measured");
  DP_CHECK_MSG (fabs (r[0] - 15.0 / 600.0) < 1.5 / 600.0,
                "the rate is the back half's flips, to the symbol");
  /* 2. the same length carrying other data */
  sync_ber_case (2000, 600, 1200, 1, 0, 0, 0, 0, r);
  DP_CHECK_MSG (r[0] != r[0], "unrelated symbols are not a rate: NAN");
  /* 3. a constant run under every marker that searches lag 200: the back
     half starts at rx 600 (data 800), and its two tiles' markers sit at
     data 804 and 1072 (S = 268, centres -64 and 204), so the run is
     [780, 1200), 420 symbols */
  sync_ber_case (2000, 200, 1200, 0, 780, 420, 0, 0, r);
  DP_CHECK_MSG (r[0] == 0.0,
                "the marker moves off a constant run and the link reads 0");
  /* 4. a payload repeating every 900 symbols: syms[i] carries data[i + 300]
     and data[i + 1200] alike. 900 is past one tile's search (S = 368, 737
     lags), so the data alone still places a marker in each tile, and the
     tile searching lag 300 and the one searching lag 1200 both align. Two
     lags are an ambiguous record, not a rate */
  sync_ber_case (3000, 300, 1600, 0, 0, 0, 0, 900, r);
  DP_CHECK_MSG (r[0] != r[0], "two tiles at different lags: NAN");
  /* 5. the least record is refused rarely: random data at 4 dB, counted,
     through the same call the receivers' tests make */
  {
    enum
    {
      RECORDS = 2000,
      LAG     = 20,
      N       = DP_DSSS_SYNC_LEAST
    };
    const double sigma   = sqrt (0.5 * pow (10.0, -0.4));
    uint32_t     st      = 0x3568u;
    int          refused = 0;
    for (int k = 0; k < RECORDS; k++)
      {
        double data[N + 2 * LAG];
        float _Complex rx[N];
        for (size_t i = 0; i < N + 2 * LAG; i++)
          data[i] = (dp_xs32 (&st) >> 31) ? 1.0 : -1.0;
        for (size_t i = 0; i < N; i++)
          {
            const double re = data[i + LAG] + sigma * dp_gauss (&st);
            const double im = sigma * dp_gauss (&st);
            rx[i]           = CMPLXF ((float)re, (float)im);
          }
        refused += isnan (dp_dsss_sync_ber (rx, N, data, N + 2 * LAG)) != 0;
      }
    printf ("  sync: %d of %d least records refused at 4 dB\n", refused,
            RECORDS);
    DP_CHECK_MSG (refused < RECORDS / 50, "under 2% of least records are");
    sync_ber_case (400, 20, DP_DSSS_SYNC_LEAST - 1, 0, 0, 0, 0, 0, r);
    DP_CHECK_MSG (r[0] != r[0], "a record under the least is NAN");
  }
}

int
main (void)
{
  const size_t SF = 7, SPC = 4, NSYM = 40, PRE = 200000;
  const double FS   = 1.0e6;
  const double TSYM = (double)(SF * SPC);

  printf ("dp_dsss_test.h self-test — the DSSS capture, and its level\n");

  /* ── 1. The capture delivers the C/N0 it is asked for (#689) ─────────── */

  /* cn0 = 60 dB-Hz at fs = 1e6 is a per-sample SNR of 0 dB against the
     unit-power signal, so the noise power must be 1.0, both rails counted:
     any discrepancy is a convention rather than arithmetic. */
  {
    float _Complex *x    = NULL;
    double         *data = NULL;
    size_t          n    = 0;
    double          p;

    dp_dsss_capture (CODE7, SF, SPC, FS, TSYM, 0.0, 60.0, NSYM, PRE, 7u, &x,
                     &n, &data);
    DP_REQUIRE (x != NULL && data != NULL);

    /* The pre-silence is noise ONLY, which is what makes this a clean read of
       the noise level rather than of the capture. 2e5 draws: the mean's
       relative spread is about 1/sqrt(2e5), 0.2%. */
    p = mean_power (x, 0, PRE);
    printf ("  noise power at 60 dB-Hz over 1 MSa/s: %.4f (label 1.0)\n", p);
    DP_CHECK_MSG (fabs (p - 1.0) < 0.02,
                  "the noise power is the label's, sigma^2 over both rails, "
                  "not sigma^2/2 (doppler#689)");
    DP_CHECK_NEAR (10.0 * log10 (p), 0.0, 0.1); /* the label, in dB */
    /* Both rails counted: each carries half, so neither reading of
       "per rail" can pass for the other. */
    {
      double re = 0.0;
      for (size_t i = 0; i < PRE; i++)
        re += (double)crealf (x[i]) * (double)crealf (x[i]);
      DP_CHECK (fabs (re / (double)PRE - 0.5) < 0.01);
    }

    free (x);
    free (data);
  }

  /* ── 2. The capture's structure ───────────────────────────────────────── */

  {
    float _Complex *x    = NULL;
    double         *data = NULL;
    size_t          n = 0, idx, bad = 0;
    /* A very high cn0 makes sigma tiny, so the signal region can be compared
       against its closed form directly. */
    const double CN0 = 120.0;

    dp_dsss_capture (CODE7, SF, SPC, FS, TSYM, 0.0, CN0, NSYM, 64, 7u, &x, &n,
                     &data);
    DP_REQUIRE (x != NULL && data != NULL);

    /* The documented length: pre_silence + n_sym*tsym + 4*sf*spc. */
    DP_CHECK (n == 64 + (size_t)((double)NSYM * TSYM) + 4 * SF * SPC);

    /* The pre-silence really is signal-free — everything before `pre_silence`
       must be noise alone, or every acquisition test built on this file is
       starting mid-signal. */
    DP_CHECK_MSG (mean_power (x, 0, 64) < 1e-4,
                  "the pre-silence carries noise only, at this cn0 "
                  "effectively nothing");

    /* And the signal region is exactly data * code * carrier. At doppler = 0
       the carrier is 1, so each sample is a real +-1 -- the spreading, the
       chip phase and the symbol clock all pinned in one comparison. */
    for (idx = 0; idx < 200; idx++)
      {
        size_t si   = (size_t)((double)idx / TSYM);
        size_t cph  = (idx / SPC) % SF;
        double want = data[si] * (CODE7[cph] & 1 ? -1.0 : 1.0);
        if (fabs ((double)crealf (x[64 + idx]) - want) > 1e-2)
          bad++;
        if (fabs ((double)cimagf (x[64 + idx])) > 1e-2)
          bad++;
      }
    DP_CHECK_MSG (bad == 0,
                  "the signal is data * code * carrier, and at doppler = 0 it "
                  "is strictly real");

    /* The data symbols are +-1, or a BER scored against them is meaningless.
     */
    bad = 0;
    for (idx = 0; idx < NSYM; idx++)
      if (data[idx] != 1.0 && data[idx] != -1.0)
        bad++;
    DP_CHECK_MSG (bad == 0, "the data symbols are exactly +-1");

    free (x);
    free (data);
  }

  /* ── 3. Reproducible from the seed, and only from the seed ────────────── */

  {
    float _Complex *x1 = NULL, *x2 = NULL, *x3 = NULL;
    double         *d1 = NULL, *d2 = NULL, *d3 = NULL;
    size_t          n1 = 0, n2 = 0, n3 = 0, i, same = 0, diff = 0;

    dp_dsss_capture (CODE7, SF, SPC, FS, TSYM, 0.0, 60.0, NSYM, 64, 7u, &x1,
                     &n1, &d1);
    dp_dsss_capture (CODE7, SF, SPC, FS, TSYM, 0.0, 60.0, NSYM, 64, 7u, &x2,
                     &n2, &d2);
    dp_dsss_capture (CODE7, SF, SPC, FS, TSYM, 0.0, 60.0, NSYM, 64, 11u, &x3,
                     &n3, &d3);
    DP_REQUIRE (x1 && x2 && x3 && d1 && d2 && d3);
    DP_CHECK (n1 == n2 && n1 == n3);
    for (i = 0; i < n1; i++)
      {
        if (x1[i] == x2[i])
          same++;
        if (x1[i] != x3[i])
          diff++;
      }
    DP_CHECK_MSG (same == n1,
                  "the same seed gives a bit-identical capture — goal 7, a "
                  "run reproducible from its description");
    DP_CHECK_MSG (diff > n1 / 2,
                  "...and a different seed gives a different one, so "
                  "reproducibility is not a constant");

    /* The header says the data bits and the noise SHARE one stream, which is
       why the seed changes both. */
    same = 0;
    for (i = 0; i < NSYM; i++)
      if (d1[i] != d3[i])
        same++;
    DP_CHECK_MSG (same > 5,
                  "the seed drives the data bits too — one stream, as the "
                  "header states");

    free (x1);
    free (x2);
    free (x3);
    free (d1);
    free (d2);
    free (d3);
  }

  /* ── 4. Doppler: the fixed residual, and the ramp ─────────────────────── */

  /* A fixed residual rotates at exactly `doppler_hz`. Read the phase the
     capture carries against the closed form the docstring states, at a sample
     chosen inside the first symbol so `data` and `code` are both +1-signed and
     known. */
  {
    float _Complex *x    = NULL;
    double         *data = NULL;
    size_t          n = 0, idx = 3;
    double          want, got, sgn;
    const double    DOP = 1000.0;

    dp_dsss_capture (CODE7, SF, SPC, FS, TSYM, DOP, 120.0, NSYM, 0, 7u, &x, &n,
                     &data);
    DP_REQUIRE (x != NULL && data != NULL);
    sgn  = data[0] * (CODE7[(idx / SPC) % SF] & 1 ? -1.0 : 1.0);
    want = 2.0 * DP_DSSS_PI * DOP / FS * (double)idx;
    got  = carg ((double _Complex)x[idx] * sgn);
    DP_CHECK_NEAR (got, want, 1e-3);
    free (x);
    free (data);
  }

  /* The ramp's phase is the INTEGRAL of a linear frequency, `pi*rate*t^2` —
     a factor of two away from the obvious wrong answer, which is exactly the
     kind of thing that reads as a receiver failing to track. */
  {
    float _Complex *x    = NULL;
    double         *data = NULL;
    size_t          n = 0, idx = 997;
    double          t, want, got, sgn;
    const double    RATE = 5.0e5; /* Hz/s */

    dp_dsss_ramp_capture (CODE7, SF, SPC, FS, TSYM, RATE, 120.0, NSYM, 0, 7u,
                          &x, &n, &data);
    DP_REQUIRE (x != NULL && data != NULL);
    t    = (double)idx / FS;
    sgn  = data[(size_t)((double)idx / TSYM)]
           * (CODE7[(idx / SPC) % SF] & 1 ? -1.0 : 1.0);
    want = 2.0 * DP_DSSS_PI * (0.5 * RATE * t * t);
    got  = carg ((double _Complex)x[idx] * sgn);
    DP_CHECK_NEAR (got, want, 1e-3);
    DP_CHECK_MSG (fabs (want) > 1e-3,
                  "the ramp has actually accumulated phase by this sample, so "
                  "the comparison above is not against zero");
    free (x);
    free (data);
  }

  /* At rate = 0 the ramp builder must reduce to a carrier-free capture — the
     degenerate case, which is where a `t^2` sign or factor error would still
     look fine and then diverge everywhere else. */
  {
    float _Complex *x    = NULL;
    double         *data = NULL;
    size_t          n = 0, idx, bad = 0;

    dp_dsss_ramp_capture (CODE7, SF, SPC, FS, TSYM, 0.0, 120.0, NSYM, 0, 7u,
                          &x, &n, &data);
    DP_REQUIRE (x != NULL && data != NULL);
    for (idx = 0; idx < 200; idx++)
      if (fabs ((double)cimagf (x[idx])) > 1e-2)
        bad++;
    DP_CHECK_MSG (bad == 0, "a zero Doppler rate leaves a strictly real "
                            "capture");
    free (x);
    free (data);
  }

  test_sync_ber ();
  DP_TEST_END ("test_dp_dsss");
}

#include "doppler/dp_complex.h"
#include "doppler/ppe/ppe_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* y[m] = exp(j2π(f·m + ½·r·m²)) — a unit-amplitude linear chirp. */
static void
synth_chirp (float _Complex *y, size_t L, double f, double r)
{
  for (size_t m = 0; m < L; m++)
    {
      double ph
          = 2.0 * M_PI * (f * (double)m + 0.5 * r * (double)m * (double)m);
      y[m] = (float)cos (ph) + (float)sin (ph) * I;
    }
}

/* The noise threshold (doppler#3293): what the header says of it.
 *
 * Noise passes at the probability asked for: 3,000 dwells of 1,024 Gaussian
 * samples at a pfa of 0.1, the count within 4 standard deviations of 300. The
 * control is the count of a separate cell a sample, ln(n / pfa) bin means:
 * its own passes on the same dwells must fall outside that band. The larger
 * run is native/validation/ppe_noise_threshold.c.
 *
 * The numbers the header states, the definition that ties the count to the
 * threshold, its growth with the length and the rate span, and the refusals.
 * Sabotage: the count n -> the passes and the numbers, red; the 2.51 dB
 * dropped -> the passes, red; the rate term dropped -> its growth, red; the
 * length check dropped -> max_len + 1, red. */
static int
_test_noise_threshold (void)
{
  const size_t    n   = 1024;
  const double    pfa = 0.1;
  const int       nd  = 3000;
  dp_ppe_state_t *p   = dp_ppe_create (n, 0.0);
  float _Complex *y   = malloc (n * sizeof *y);
  DP_REQUIRE (p && y);
  double       t   = 0.0;
  const double thr = dp_ppe_noise_threshold_db (p, n, pfa);
  DP_CHECK (thr == dp_ppe_noise_design (n, 0.0, pfa, &t));
  const double sep = thr + 10.0 * log10 (log ((double)n / pfa) / t);
  uint32_t     st  = 3293u;
  int          k = 0, k_sep = 0;
  for (int d = 0; d < nd; d++)
    {
      for (size_t i = 0; i < n; i++)
        y[i] = dp_cgauss (&st);
      const double s = dp_ppe_estimate (p, y, n).snr_db;
      k += s > thr;
      k_sep += s > sep;
    }
  const double want = pfa * nd, sd = sqrt (want * (1.0 - pfa));
  printf ("  noise threshold: %d of %d dwells pass, %.0f designed; a separate "
          "cell a sample %d\n",
          k, nd, want, k_sep);
  DP_CHECK (fabs (k - want) <= 4.0 * sd);
  DP_CHECK_MSG (k_sep - want > 4.0 * sd, "the control is outside the band");

  /* The header's numbers, and the two functions' definition. */
  const double db = dp_ppe_noise_design (3268, 0.0, 1e-3, &t);
  DP_CHECK_NEAR (db, 14.44, 0.005);
  DP_CHECK_NEAR (t, 15.62, 0.005);
  DP_CHECK_NEAR (dp_ppe_noise_cells (3268, 0.0, t) / 3268.0, 1.86, 0.005);
  const double spans[] = { 0.0, 1e-6, 1e-4 };
  double       prev    = 0.0;
  for (int i = 0; i < 3; i++)
    {
      const double d = dp_ppe_noise_design (512, spans[i], 1e-3, &t);
      DP_CHECK_NEAR (-expm1 (-dp_ppe_noise_cells (512, spans[i], t) * exp (-t))
                         / 1e-3,
                     1.0, 1e-9);
      DP_CHECK (d > prev);
      prev = d;
    }
  DP_CHECK (dp_ppe_noise_design (1024, 0.0, 1e-3, NULL)
            > dp_ppe_noise_design (512, 0.0, 1e-3, NULL));
  /* A length read from a shorter window scales with it. */
  DP_CHECK_NEAR (dp_ppe_noise_cells (40960, 0.0, 15.0)
                     / dp_ppe_noise_cells (4096, 0.0, 15.0),
                 10.0, 1e-9);

  /* Refusals, each beside the nearest value it takes. */
  DP_CHECK (isfinite (dp_ppe_noise_threshold_db (p, 4, pfa)));
  DP_CHECK (isnan (dp_ppe_noise_threshold_db (p, 3, pfa)));
  DP_CHECK (isnan (dp_ppe_noise_threshold_db (p, n + 1, pfa)));
  t = 7.0;
  DP_CHECK (isnan (dp_ppe_noise_design (n, 0.0, 0.0, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, 0.0, 1.0, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, 0.0, NAN, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, -1.0, pfa, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (n, INFINITY, pfa, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (4, 0.0, 0.5, &t)));
  DP_CHECK (isnan (dp_ppe_noise_design (16, 0.0, 0.9, &t)));
  DP_CHECK (t == 7.0);
  DP_CHECK (isfinite (dp_ppe_noise_design (4, 0.0, 0.3, NULL)));
  DP_CHECK (isfinite (dp_ppe_noise_design (16, 0.0, 0.8, NULL)));
  DP_CHECK (isfinite (dp_ppe_noise_cells (n, 0.0, 1.0)));
  DP_CHECK (isnan (dp_ppe_noise_cells (n, 0.0, 0.5)));
  DP_CHECK (isnan (dp_ppe_noise_cells (3, 0.0, 2.0)));
  free (y);
  dp_ppe_destroy (p);
  return 0;
}

int
main (void)
{
  DP_REQUIRE (_test_noise_threshold () == 0);
  const size_t L    = 512;
  const float  ftol = 5e-3f, rtol = 5e-6f;

  /* Argument validation. */
  DP_CHECK (dp_ppe_create (2, 0.0) == NULL);   /* max_len < 4 */
  DP_CHECK (dp_ppe_create (64, -1.0) == NULL); /* negative rate span */
  /* A length whose 4x power-of-two FFT is not a size: the smallest is
     SIZE_MAX/8 + 2 (2^61 + 1 on LP64), whose next power of two quadrupled
     wraps. Refused before any allocation, so no huge request is made. */
  DP_CHECK (dp_ppe_create (SIZE_MAX / 8u + 2u, 0.0) == NULL);

  /* dp_ppe_grid() is what create sizes itself with, counted without
     building: the same answers, the same refusals, and the rate count
     capped (8,193) where the span asks for more than a size_t holds.
     Sabotage: the cap dropped -> the last row red. */
  {
    size_t nfft = 7, n_rate = 7;
    DP_CHECK (dp_ppe_grid (2, 0.0, &nfft, &n_rate) == DP_ERR_INVALID);
    DP_CHECK (dp_ppe_grid (64, -1.0, &nfft, &n_rate) == DP_ERR_INVALID);
    DP_CHECK (dp_ppe_grid (64, NAN, &nfft, &n_rate) == DP_ERR_INVALID);
    DP_CHECK (dp_ppe_grid (SIZE_MAX / 8u + 2u, 0.0, &nfft, &n_rate)
              == DP_ERR_INVALID);
    DP_CHECK (nfft == 7 && n_rate == 7);
    const double spans[] = { 0.0, 1e-9, 5e-5, 1e-3 };
    const size_t rows[]  = { 1, 3, 53, 1049 };
    for (int i = 0; i < 4; i++)
      {
        dp_ppe_state_t *p = dp_ppe_create (L, spans[i]);
        DP_REQUIRE (p != NULL);
        DP_CHECK (dp_ppe_grid (L, spans[i], &nfft, &n_rate) == DP_OK);
        DP_CHECK (nfft == 4 * L && n_rate == rows[i]);
        DP_CHECK (p->nfft == nfft && p->n_rate == n_rate);
        dp_ppe_destroy (p);
      }
    DP_CHECK (dp_ppe_grid ((size_t)1 << 40, 1.0, &nfft, &n_rate) == DP_OK);
    DP_CHECK (n_rate == 8193);
  }

  float _Complex *y = malloc (L * sizeof *y);
  DP_CHECK (y != NULL);

  /* ── Doppler-only knob (max_rate = 0): a single FFT, rate forced to 0. ────
   */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 0.0);
    DP_CHECK (p != NULL && p->n_rate == 1);
    synth_chirp (y, L, 0.1, 0.0);
    dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm - 0.1) <= ftol);
    DP_CHECK (e.rate_norm == 0.0);
    dp_ppe_destroy (p);
  }

  /* ── Joint (frequency × chirp-rate) search via the coherent surface. ─────
   */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 5e-5);
    DP_CHECK (p != NULL && p->n_rate > 1);

    synth_chirp (y, L, 0.05, 1e-5); /* +freq, +chirp */
    dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm - 0.05) <= ftol);
    DP_CHECK (fabs (e.rate_norm - 1e-5) <= rtol);

    synth_chirp (y, L, -0.08, -2e-5); /* sign handling */
    e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm + 0.08) <= ftol);
    DP_CHECK (fabs (e.rate_norm + 2e-5) <= rtol);

    synth_chirp (y, L, 0.12, 0.0); /* zero rate inside a rate search */
    e = dp_ppe_estimate (p, y, L);
    DP_CHECK (fabs (e.freq_norm - 0.12) <= ftol);
    DP_CHECK (fabs (e.rate_norm) <= rtol);

    /* Out-of-range length → zeroed result, no crash. */
    e = dp_ppe_estimate (p, y, L + 1);
    DP_CHECK (e.freq_norm == 0.0 && e.rate_norm == 0.0);
    dp_ppe_destroy (p);
  }

  /* ── sub-bin refinement, at a tolerance that can actually see it ──────
   *
   * The header claims the peak is "refined sub-bin in both axes by
   * parabolic interpolation". The tolerances above cannot check that: at
   * L = 512 an FFT bin is 1/512 = 1.95e-3, so `ftol` of 5e-3 is 2.6 BINS
   * -- wide enough to pass with the interpolation deleted and the raw
   * argmax returned.
   *
   * Measured, the estimator resolves a noiseless tone to about 1e-4 of a
   * bin, so the gate below is set at 0.01 bins: a hundred times tighter
   * than the old tolerance and a hundred times looser than the object
   * achieves, which leaves headroom for a float32 transform without
   * leaving room for the refinement to vanish. */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 0.0);
    DP_CHECK (p != NULL);
    const double binw = 1.0 / (double)L;
    for (int k = 0; k < 8; k++)
      {
        double frac = (double)k / 8.0;
        double f    = (40.0 + frac) * binw;
        synth_chirp (y, L, f, 0.0);
        dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
        DP_CHECK (fabs (e.freq_norm - f) < 0.01 * binw);
      }
    dp_ppe_destroy (p);
  }

  /* ── snr_db carries the COHERENT PROCESSING GAIN ──────────────────────
   *
   * snr_db is documented only as a "winning-row peak-to-mean (rough
   * confidence)" and was checked by nothing at all. It is a peak-to-mean
   * measured AFTER the coherent transform, so it reads roughly
   * 10*log10(L) above the input SNR -- 27 dB at L = 512. A caller
   * thresholding on it without knowing that is comparing an integrated
   * quantity against an input-referred number.
   *
   * Asserted as the RELATIONSHIP, not a literal: doubling the segment
   * length must add about 3 dB on the same input. A literal would pin the
   * noise draw as much as the estimator. */
  {
    const size_t    la = 256, lb = 1024;
    float _Complex *ya = malloc (lb * sizeof *ya);
    DP_CHECK (ya != NULL);
    if (ya)
      {
        double snr[2];
        size_t lens[2] = { la, lb };
        for (int i = 0; i < 2; i++)
          {
            dp_ppe_state_t *p = dp_ppe_create (lens[i], 0.0);
            DP_CHECK (p != NULL);
            synth_chirp (ya, lens[i], 0.05, 0.0);
            dp_ppe_result_t e = dp_ppe_estimate (p, ya, lens[i]);
            snr[i]            = e.snr_db;
            DP_CHECK (e.snr_db > 0.0);
            dp_ppe_destroy (p);
          }
        /* 4x the length is 6.02 dB of coherent gain; allow a wide band
           because the mean of the surface is not exactly the noise floor
           for a noiseless input. */
        DP_CHECK (snr[1] - snr[0] > 3.0);
        DP_CHECK (snr[1] > snr[0]);
        free (ya);
      }
  }

  /* ── the documented input-length floor, and the range of freq_norm ────
   *
   * n_in is documented as `[4, max_len]` and only the upper bound was
   * checked. Below the floor every field must be zeroed rather than the
   * estimator running on a segment too short to have a spectrum.
   *
   * freq_norm is documented as `[-0.5, 0.5)`. Checked at both shoulders,
   * where an off-by-one in the bin-to-frequency mapping would wrap a
   * near-Nyquist tone to the wrong sign -- the failure that reads as a
   * receiver locking to the negative image. */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 0.0);
    DP_CHECK (p != NULL);

    synth_chirp (y, L, 0.05, 0.0);
    for (size_t n = 0; n < 4; n++)
      {
        dp_ppe_result_t e = dp_ppe_estimate (p, y, n);
        DP_CHECK (e.freq_norm == 0.0 && e.rate_norm == 0.0 && e.snr_db == 0.0);
      }
    /* ... and the floor itself works, so the check above is a boundary
       and not a blanket refusal. */
    dp_ppe_result_t ok = dp_ppe_estimate (p, y, 4);
    DP_CHECK (ok.snr_db != 0.0);

    const double edges[4] = { 0.45, 0.499, -0.45, -0.499 };
    for (int i = 0; i < 4; i++)
      {
        synth_chirp (y, L, edges[i], 0.0);
        dp_ppe_result_t e = dp_ppe_estimate (p, y, L);
        DP_CHECK (e.freq_norm >= -0.5 && e.freq_norm < 0.5);
        DP_CHECK (fabs (e.freq_norm - edges[i]) < 1e-4);
        /* The sign survives: a wrapped estimate would land on the far
           shoulder, which |diff| < 1e-4 already excludes, but assert it
           directly so the intent is readable. */
        DP_CHECK ((e.freq_norm > 0.0) == (edges[i] > 0.0));
      }
    dp_ppe_destroy (p);
  }

  /* ── nfft is 4x next_pow_two(max_len), and the header said otherwise ─────
   *
   * The struct field was documented as "next pow2 of max_len" while the
   * implementation uses `next_pow_two (max_len) << 2`. That is not a cosmetic
   * slip: nfft sizes `buf`, `spec` and `mag`, so a caller budgeting memory
   * from the header was out by 4x, and the same 4x is what makes the
   * sub-bin refinement above as accurate as it is. Pinned so the comment
   * and the code cannot drift apart again. */
  {
    const size_t lens[3] = { 100, 512, 800 };
    for (int i = 0; i < 3; i++)
      {
        dp_ppe_state_t *p = dp_ppe_create (lens[i], 0.0);
        DP_CHECK (p != NULL);
        size_t np2 = 1;
        while (np2 < lens[i])
          np2 <<= 1;
        DP_CHECK (p->nfft == np2 * 4);
        DP_CHECK (p->max_len == lens[i]);
        dp_ppe_destroy (p);
      }
  }

  /* ── reset really is a no-op ──────────────────────────────────────────
   *
   * The header says the estimator keeps no running state and that reset
   * exists only to satisfy the common object protocol. Asserted rather
   * than assumed: an estimate either side of a reset must be bit-identical,
   * which also rules out a reset that clears scratch the next estimate
   * depends on. */
  {
    dp_ppe_state_t *p = dp_ppe_create (L, 5e-5);
    DP_CHECK (p != NULL);
    synth_chirp (y, L, 0.077, 8e-6);
    dp_ppe_result_t a = dp_ppe_estimate (p, y, L);
    dp_ppe_reset (p);
    dp_ppe_result_t b = dp_ppe_estimate (p, y, L);
    DP_CHECK (a.freq_norm == b.freq_norm);
    DP_CHECK (a.rate_norm == b.rate_norm);
    DP_CHECK (a.snr_db == b.snr_db);
    dp_ppe_reset (NULL); /* must not crash */
    dp_ppe_destroy (p);
  }

  free (y);
  DP_TEST_END ("test_ppe_core");
}

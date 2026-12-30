/*
 * test_scene_esn0.c -- a composed 415.1-B-1 scene has the Es/N0 it was asked
 * for where a receiver takes it: after the converter to the capture rate.
 *
 * The scene is the one a user builds: a spread, dilated signal and the noise
 * as a source of its own, whose level is worked out from Es/N0 at the scene's
 * own rate. The converter then narrows the band, by 2.3 dB at 2.2 GHz and
 * 1.3 dB at 2.8 GHz, so a level that belongs to the wrong rate, or a converter
 * that lets the noise outside its band fold in, reads a different Es/N0.
 *
 * What is measured: the same scene without its noise goes through an equal
 * converter, and the difference is the noise. Over a sixth of a symbol at a
 * time that is correlated with the clean signal: Es is a symbol's clean
 * energy, N0 the correlation's variance over the piece's. The noise in one
 * piece is not that in another, so six pieces are six draws of N0.
 *
 * Sabotage: the noise level taken at the capture rate, or 0.35 dB off -> red
 * at both carriers.
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/dp_complex.h"
#include "doppler/wfm/wfm_compose.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum
{
  N_SYM  = 1500,
  PIECES = 6, /* of a symbol: 0.05 dB of scatter, one standard error */
  N_CODE = 1023,
  BLOCK  = 4096,
  LEAD_S = 100 /* the noise runs 1 / LEAD_S s before the signal */
};

/* The scene, after its converter: how many samples `out` got. */
static size_t
scene (uint8_t *code, uint8_t *data, double fc, double esn0_db, int noisy,
       float _Complex *out, size_t cap)
{
  const double               secs = (double)N_SYM / DP_CCSDS_415_SYM_TEST;
  const dp_ccsds_415_scene_t s    = dp_ccsds_415_scene (
      fc, 2.0, -DP_CCSDS_415_R_ENV_HZ_S * secs / 2.0, DP_CCSDS_415_FS);
  const double fs = 2.0 * s.chip_rate;

  dp_wfm_source_t src[2] = { 0 };
  src[0].type            = DP_WFM_SYNTH_DSSS;
  src[0].snr             = DP_WFM_SYNTH_SNR_CLEAN;
  src[0].sps             = 2;
  src[0].level           = -40.0;
  src[0].symbol_rate     = DP_CCSDS_415_SYM_TEST;
  src[0].data_code.kind  = DP_WFM_SEQ_LITERAL;
  src[0].data_code.bits  = code;
  src[0].data_code.len   = N_CODE;
  src[0].data.kind       = DP_WFM_SEQ_LITERAL;
  src[0].data.bits       = data;
  src[0].data.len        = N_SYM;
  src[0].carrier_hz      = fc;
  src[0].doppler         = s.start_ppm;
  src[0].doppler_rate    = s.rate_ppm_s;
  src[1].type            = DP_WFM_SYNTH_NOISE;
  src[1].snr             = DP_WFM_SYNTH_SNR_CLEAN;
  src[1].seed            = 1;
  src[1].level
      = src[0].level + 10.0 * log10 (fs / DP_CCSDS_415_SYM_TEST) - esn0_db;

  dp_wfm_segment_t seg = { 0 };
  seg.sources          = src;
  seg.n_sources        = noisy ? 2 : 1;
  seg.fs               = fs;
  seg.delay_samples    = (size_t)(fs / LEAD_S);

  const char             *why = NULL;
  dp_wfm_compose_state_t *c = dp_wfm_compose_create_why (&seg, 1, 0, 0, &why);
  dp_RateConverter_state_t *rc = dp_RateConverter_create (s.ratio, 0);
  static float _Complex raw[BLOCK];
  size_t n = 0, got;
  DP_CHECK_MSG (c != NULL, why ? why : "the scene");
  DP_CHECK (rc != NULL);
  while (c && rc && (got = dp_wfm_compose_execute (c, raw, BLOCK)) > 0)
    n += dp_RateConverter_execute (rc, raw, got, out + n, cap - n);
  dp_RateConverter_destroy (rc);
  dp_wfm_compose_destroy (c);
  return n;
}

static int
check_esn0 (uint8_t *code, uint8_t *data, double fc, double asked)
{
  const double    sps  = DP_CCSDS_415_FS / DP_CCSDS_415_SYM_TEST;
  const size_t    span = (size_t)(sps / PIECES);
  const size_t    cap  = (size_t)((N_SYM + 100) * sps);
  float _Complex *x = malloc (cap * sizeof *x), *y = malloc (cap * sizeof *y);
  DP_REQUIRE (x && y);
  const size_t n = scene (code, data, fc, asked, 1, x, cap);
  DP_CHECK (n < cap && n == scene (code, data, fc, asked, 0, y, cap));

  double es = 0.0, n0 = 0.0;
  size_t draws = 0;
  /* From past the signal's arrival. */
  for (size_t at = 2 * (size_t)(DP_CCSDS_415_FS / LEAD_S); at + span <= n;
       at += span, draws++)
    {
      double _Complex corr = 0.0;
      double energy        = 0.0;
      for (size_t i = at; i < at + span; i++)
        {
          const double _Complex c = y[i];
          corr += ((double _Complex)x[i] - c) * conj (c);
          energy += creal (c * conj (c));
        }
      es += energy;
      n0 += creal (corr * conj (corr)) / energy;
    }
  free (x);
  free (y);
  DP_REQUIRE (draws > (N_SYM - 100) * PIECES);
  /* N0 is the mean of `draws` exponential draws: five standard errors, dB. */
  const double tol = 5.0 * 10.0 / log (10.0) / sqrt ((double)draws);
  /* A symbol's energy: that of all the samples taken, for its share. */
  const double got
      = 10.0
        * log10 (es / (double)(draws * span) * sps / (n0 / (double)draws));
  printf ("  %.1f GHz: Es/N0 asked for %.1f dB, %.2f after the converter "
          "(+/- %.2f, %zu draws)\n",
          fc / 1e9, asked, got, tol, draws);
  DP_CHECK_MSG (fabs (got - asked) <= tol, "the scene's Es/N0");
  return 0;
}

int
main (void)
{
  static uint8_t code[N_CODE], data[N_SYM];
  uint32_t       st = 4212u;
  dp_dsss_gold_1023 (code);
  for (size_t i = 0; i < N_SYM; i++)
    data[i] = (uint8_t)(dp_xs32 (&st) >> 31);
  DP_CHECK (
      check_esn0 (code, data, DP_CCSDS_415_FC_LO, DP_CCSDS_415_FLOOR_ESN0_DB)
      == 0);
  DP_CHECK (check_esn0 (code, data, DP_CCSDS_415_FC_HI, 10.0) == 0);
  DP_TEST_END ("test_scene_esn0");
}

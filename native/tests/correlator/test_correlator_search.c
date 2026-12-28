/*
 * test_correlator_search.c — DSSS acquisition engine C-level tests.
 *
 * Covers: argument validation, physics auto-config (C/N0 -> snr, the chosen
 * coherent depth coherent_bins, threshold/eta) for both
 * dp_correlator_create_burst() and dp_correlator_create_continuous(),
 * noise-free localization of a streamed burst to the injected (Doppler bin,
 * code phase), and a real AWGN calibration check that
 * dp_correlator_hit_t::cn0_dbhz_est tracks a known injected C/N0.
 *
 * The peak list (docs/design/async-dsss-receiver.md §7.1):
 * dp_det_peak_list() itself on a synthetic surface -- the gate ends the list,
 * a zone is circular on both axes, a masked cell is never a candidate,
 * strongest first, never more than asked -- and the engine's face of it:
 * set_max_peaks' bounds, and the held twins riding the state blob (v2).
 * The list on real emitters (two found, a data-split twin held) is the
 * shipped generator's job: validate_acq_peak_list's --check.
 */
#include "../../src/correlator/correlator_map.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/correlator/correlator_private.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/gold/gold_core.h"
#include "doppler/wfm/wfm_dsp.h"
#include "dp_chunk_inv.h"
#include "dp_preamble_test.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_swept_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A length-7 maximal-length sequence (one period). */
static const uint8_t CODE7[7] = { 1, 1, 1, 0, 1, 0, 0 };

/* A length-31 maximal-length sequence (one period): PN(mls_poly(5),
 * seed=1). */
static const uint8_t CODE31[31]
    = { 1, 0, 1, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 1,
        1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0 };

/* A burst engine from a PN code: the preamble is the code's samples, mapped
 * by dp_bin_to_nrz() and held `spc` a chip (dp_preamble_test.h), at
 * fs = chip_rate * spc -- how a caller builds one. A missing or empty code
 * still reaches dp_correlator_create_burst(), so its refusal is what is
 * tested. */
static dp_correlator_state_t *
burst_with_rates (const uint8_t *code, size_t code_len, size_t reps,
                  size_t spc, double chip_rate, double cn0_dbhz,
                  double doppler_uncertainty, double pfa, double pd,
                  int noise_mode, double doppler_rate, size_t rate_hypotheses)
{
  const size_t    n        = (code && code_len && spc) ? code_len * spc : 0;
  float _Complex *pre      = n ? dp_code_preamble (code, code_len, spc) : NULL;
  dp_correlator_state_t *a = dp_correlator_create_burst (
      pre, n, reps, chip_rate * (double)spc, cn0_dbhz, doppler_uncertainty,
      pfa, pd, noise_mode, doppler_rate, rate_hypotheses);
  free (pre);
  return a;
}

/* The same, searching no rate hypotheses: what almost every test wants. */
static dp_correlator_state_t *
burst_from_code (const uint8_t *code, size_t code_len, size_t reps, size_t spc,
                 double chip_rate, double cn0_dbhz, double doppler_uncertainty,
                 double pfa, double pd, int noise_mode, double doppler_rate)
{
  return burst_with_rates (code, code_len, reps, spc, chip_rate, cn0_dbhz,
                           doppler_uncertainty, pfa, pd, noise_mode,
                           doppler_rate, 1);
}

/* The cells a dwell's maximum ranges over, counted from the engine's own
 * band mask (1 = outside the searched band): what the gate's Sidak split
 * must be over (doppler#2218). `native_only` keeps the native rows. */
static size_t
band_cells (const dp_correlator_state_t *a, int native_only)
{
  const size_t itp = a->search->interp ? a->search->interp : 1;
  size_t       c   = 0;
  for (size_t k = 0; k < a->search->n_surf; k++)
    c += !a->band_mask[k]
         && (!native_only || (k / a->search->code_bins) % itp == 0);
  return c;
}

/* ── dp_correlator_run pure-transducer (state in/out) round-trip
 * ───────────────────── The stateless elastic face: state_in == NULL resets
 * then processes; a fresh engine + state_in reproduces an uninterrupted run; a
 * corrupted blob is rejected (dp_correlator_run returns 0). Driven at two
 * explicitly PINNED grids (via dp_correlator_configure_search_raw --
 * deterministic, not left to the auto-sizer's own physics-driven choice, since
 * there's no caller-facing max_noncoh knob left to lean on) so both the
 * coherent and the non-coherent (nc_surface) serialization paths are covered:
 * @p n_noncoh_pin == 1 (coherent-only) vs. > 1 (exercises nc_surface). @p s0d
 * is the oversampled, code-phase-rolled BPSK replica (length @p nx). */
static int
_acq_run_roundtrip (const float _Complex *s0d, size_t nx, size_t spc,
                    double crate, double cn0, size_t n_noncoh_pin)
{
  const double PI = acos (-1.0);

  dp_correlator_state_t *ra
      = burst_from_code (CODE7, 7, 8, spc, crate, cn0, 0.0, 1e-2, 0.9, 0, 0.0);
  DP_CHECK (ra != NULL);
  if (!ra)
    return 0;
  DP_CHECK (dp_correlator_configure_search_raw (ra, 8, n_noncoh_pin, NULL)
            == 0);
  DP_CHECK (ra->search->n_noncoh == n_noncoh_pin);

  const size_t rn = ra->search->n;
  /* A non-coherent dump lands every n_noncoh frames; size for >= 2 dumps. */
  const size_t L   = (2 * ra->search->n_noncoh + 1) * rn + 5;
  const size_t cut = rn + rn / 2; /* split mid first accumulation         */
  const double rf  = 1.0 / (double)rn; /* inject Doppler bin u = 1 */

  float _Complex *s = malloc (L * sizeof (float _Complex));
  for (size_t k = 0; k < L; k++)
    {
      double ph = 2.0 * PI * rf * (double)k;
      s[k]      = s0d[k % nx] * (float _Complex) (cos (ph) + I * sin (ph));
    }

  /* reference: the whole stream via dp_correlator_run, state_in == NULL (->
   * reset).
   */
  dp_correlator_hit_t hA[16];
  size_t              nA = dp_correlator_run (ra, NULL, NULL, s, L, hA, 16);
  dp_correlator_destroy (ra);

  /* split: engine1 emits state_out; a fresh engine2 restores it via state_in.
   */
  dp_correlator_state_t *r1
      = burst_from_code (CODE7, 7, 8, spc, crate, cn0, 0.0, 1e-2, 0.9, 0, 0.0);
  dp_correlator_state_t *r2
      = burst_from_code (CODE7, 7, 8, spc, crate, cn0, 0.0, 1e-2, 0.9, 0, 0.0);
  DP_CHECK (r1 && r2);
  if (r1 && r2)
    {
      DP_CHECK (dp_correlator_configure_search_raw (r1, 8, n_noncoh_pin, NULL)
                == 0);
      DP_CHECK (dp_correlator_configure_search_raw (r2, 8, n_noncoh_pin, NULL)
                == 0);
      size_t              cb   = dp_correlator_state_bytes (r1);
      void               *blob = malloc (cb);
      dp_correlator_hit_t hB[16];
      size_t nB = dp_correlator_run (r1, NULL, blob, s, cut, hB, 16);
      nB += dp_correlator_run (r2, blob, NULL, s + cut, L - cut, hB + nB,
                               16 - nB);

      DP_CHECK (nA >= 1 && nB == nA);
      for (size_t i = 0; i < nA && i < nB; i++)
        {
          DP_CHECK (hA[i].row == hB[i].row);
          DP_CHECK (hA[i].col == hB[i].col);
          DP_CHECK (fabsf (hA[i].test_stat - hB[i].test_stat) < 1e-4f);
        }

      /* a corrupted blob must make dp_correlator_run reject (set_state != 0)
       * -> 0 out.
       */
      dp_correlator_state_t *r3 = burst_from_code (
          CODE7, 7, 8, spc, crate, cn0, 0.0, 1e-2, 0.9, 0, 0.0);
      DP_CHECK (dp_correlator_configure_search_raw (r3, 8, n_noncoh_pin, NULL)
                == 0);
      dp_correlator_get_state (r3, blob);
      ((char *)blob)[0] ^= (char)0xFF; /* clobber the state header magic */
      DP_CHECK (dp_correlator_run (r3, blob, NULL, s, cut, hB, 16) == 0);
      dp_correlator_destroy (r3);

      free (blob);
    }
  dp_correlator_destroy (r1);
  dp_correlator_destroy (r2);
  free (s);
  return 0;
}

/* C/N0 calibration: dp_correlator_hit_t::cn0_dbhz_est should track a known
 * injected C/N0 while AWGN dominates the CFAR noise estimate -- the entire
 * point of reporting a bandwidth-normalised C/N0 instead of a raw per-sample
 * or coherently-integrated ratio (both scale with spc/reps and so aren't
 * portable across configurations). A 31-chip MLS code at 4x oversample, 16
 * coherent reps (the header's own @code example geometry) keeps the code's
 * autocorrelation-sidelobe floor well below a 55 dB-Hz injected AWGN floor,
 * so the estimate should land within a couple dB of truth -- previously
 * nothing checked this field (formerly snr_est) against ground truth, only
 * finiteness and cross-call determinism. */
static int
_acq_cn0_calibration (void)
{
  const size_t spc      = 4;
  const double crate    = 1.0e6;
  const double fs       = crate * (double)spc;
  const double cn0_true = 55.0;

  dp_correlator_state_t *a = burst_from_code (CODE31, 31, 16, spc, crate, 45.0,
                                              0.0, 1e-3, 0.9, 0, 0.0);
  DP_CHECK (a != NULL);
  if (!a)
    return 0;
  /* Pin coherent-only (n_noncoh == 1): the test below pushes exactly one
   * frame expecting exactly one immediate dump. */
  DP_CHECK (dp_correlator_configure_search_raw (a, 16, 1, NULL) == 0);

  const size_t    n = a->search->n; /* coherent_bins * code_bins */
  float _Complex *x = malloc (n * sizeof (float _Complex));
  DP_CHECK (x != NULL);
  if (!x)
    {
      dp_correlator_destroy (a);
      return 0;
    }

  /* Exact inverse of the sizing transform: amp_snr = sqrt(C/N0 / fs); sigma
   * is the total complex noise RMS matching a unit chip amplitude. */
  const double amp_snr = sqrt (pow (10.0, cn0_true / 10.0) / fs);
  const float  sigma   = (float)(1.0 / amp_snr);
  uint32_t     st      = 12345u;
  for (size_t k = 0; k < n; k++)
    {
      uint8_t chip = CODE31[(k / spc) % 31];
      float   c    = (chip & 1u) ? -1.0f : 1.0f; /* unit chip amplitude */
      x[k]         = c + sigma * dp_cgauss (&st);
    }

  dp_correlator_hit_t hits[4];
  size_t              nh = dp_correlator_push (a, x, n, hits, 4);
  DP_CHECK (nh == 1);
  if (nh == 1)
    DP_CHECK (fabsf (hits[0].cn0_dbhz_est - (float)cn0_true) < 3.0f);

  free (x);
  dp_correlator_destroy (a);
  return 0;
}

/* configure_search_raw: the advanced escape hatch. Bounds violations leave
 * the engine untouched at its prior grid; a valid pin resizes every
 * grid-dependent buffer/plan, re-derives the threshold ladder, and the
 * result actually detects a noise-free burst at that geometry. */
static int
_acq_configure_search_raw_check (void)
{
  const size_t spc = 2;

  dp_correlator_state_t *a = burst_from_code (CODE7, 7, 8, spc, 1.0e6, 45.0,
                                              0.0, 1e-2, 0.9, 0, 0.0);
  DP_CHECK (a != NULL);
  if (!a)
    return 0;

  size_t orig_db = a->search->coherent_bins, orig_nc = a->search->n_noncoh;

  DP_CHECK (dp_correlator_configure_search_raw (a, 0, 1, NULL)
            == DP_ERR_INVALID); /* doppler_bins < 1 */
  DP_CHECK (dp_correlator_configure_search_raw (a, 9, 1, NULL)
            == DP_ERR_INVALID); /* > reps (8) */
  DP_CHECK (dp_correlator_configure_search_raw (a, 1, 0, NULL)
            == DP_ERR_INVALID); /* n_noncoh < 1 */
  DP_CHECK (dp_correlator_configure_search_raw (
                a, 1, DP_CORRELATOR_N_NONCOH_SAFETY_CEILING + 1, NULL)
            == DP_ERR_INVALID); /* > the internal safety-valve ceiling */
  DP_CHECK (a->search->coherent_bins == orig_db
            && a->search->n_noncoh == orig_nc);

  DP_CHECK (dp_correlator_configure_search_raw (a, 3, 2, NULL) == 0);
  DP_CHECK (a->search->coherent_bins == 3 && a->search->n_noncoh == 2);
  DP_CHECK (a->search->n == 3 * a->search->code_bins);
  DP_CHECK (a->search->eta_nc > 0.0f && a->threshold == 0.0f);

  const size_t    n     = a->search->n;
  float _Complex *burst = malloc (2 * n * sizeof (float _Complex));
  DP_CHECK (burst != NULL);
  if (burst)
    {
      for (size_t k = 0; k < 2 * n; k++)
        {
          uint8_t chip = CODE7[(k / spc) % 7];
          burst[k]     = (chip & 1u) ? -1.0f : 1.0f;
        }
      dp_correlator_hit_t hits[4];
      size_t              nh = dp_correlator_push (a, burst, 2 * n, hits, 4);
      DP_CHECK (nh == 1);
      if (nh == 1)
        {
          DP_CHECK (hits[0].row == 0);
          DP_CHECK (hits[0].col == 0);
        }
      free (burst);
    }

  dp_correlator_destroy (a);
  return 0;
}

/* Wideband mode (doppler_uncertainty > the native span): coherent_bins is
 * forced to 1 and the uncertainty is tiled with window_bins parallel
 * roll-FFT frequency-window hypotheses (see correlator_core.h's file doc
 * comment, and the frequency-bank benchmark for the roll-vs-bank comparison
 * that settled roll-FFT over a tuned-mixer bank). One noise-free epoch
 * (frame_n
 * == code_bins here, not a multi-epoch tile like the native localization
 * test above needs) should localize to the injected (frequency window, code
 * phase) -- including a NEGATIVE frequency window, which exercises the
 * modulo-nx wraparound the roll amount needs (a naive modulo-window_bins
 * roll would silently fold negative windows back onto the positive side).
 * dp_correlator_configure_search_raw can't pin a wideband grid (it always
 * exits wideband mode, per its own documented contract -- see the exit check
 * below), so nc=1 here comes from a deliberately very strong cn0_dbhz
 * (rather than a caller cap, which no longer exists) making the auto-sizer's
 * n_noncoh ascend land on 1 -- the actual pushed burst is noise-free anyway,
 * so cn0_dbhz only steers the SIZING decision, not detectability. */
/* doppler#1183: the full-band search reaches its EDGE, at every coherent
 * depth.
 *
 * `acq_in_doppler_band()` admitted a row when
 * `fold <= ((searched_bins-1)/2) * interp`. For a narrowed prior that is
 * right (its edge is a bin centre). For the FULL band, `searched_bins == D`,
 * and at an even D `(D-1)/2 = D/2 - 1` dropped the Nyquist bin -- with
 * interpolation, every row of that native bin, 1/D of a uniform Doppler
 * prior. Measured before the fix at 55 dB-Hz: D=8 read Pd 0.00 from
 * 0.94*span, D=4 read 0.07 at 0.75*span, and D=7 (odd) reached the edge. Over
 * a uniform prior that is a Pd CEILING of (D-1)/D no C/N0 can lift, and it is
 * the hole the coarse-Doppler bank fell into between two channels
 * (doppler#1179).
 *
 * The claim is a burst detected at 0.95*span and at the edge itself, at both
 * signs, at an even AND an odd depth -- a strong burst, so the only thing
 * that can fail it is the band rule. */
static int
_acq_band_edge_check (void)
{
  const double   PI  = acos (-1.0);
  const size_t   spc = 4, sf = 31;
  const double   crate = 1.0e6;
  static uint8_t code31[31];
  for (size_t i = 0; i < sf; i++)
    code31[i] = (uint8_t)(((i * 2654435761u) >> 13) & 1u);
  const size_t depths[3] = { 8u, 4u, 7u };
  for (size_t di = 0; di < 3u; di++)
    {
      const size_t           reps = depths[di];
      dp_correlator_state_t *a
          = burst_from_code (code31, sf, reps, spc, crate,
                             DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0);
      DP_REQUIRE (a != NULL);
      DP_CHECK (dp_correlator_configure_search_raw (a, reps, 1, NULL) == 0);
      DP_CHECK (a->search->coherent_bins == reps);
      const size_t nx = sf * spc, n = reps * nx;
      /* Native span in cycles/sample is 1/(2*nx): one half-cycle per code
         period. */
      const double span = 0.5 / (double)nx;
      static float _Complex frame[8 * 31 * 4];
      const double fracs[2] = { 0.95, 1.0 };
      for (int fi = 0; fi < 2; fi++)
        for (int sign = -1; sign <= 1; sign += 2)
          {
            const double f = (double)sign * fracs[fi] * span;
            dp_correlator_reset (a);
            for (size_t k = 0; k < n; k++)
              {
                uint8_t chip = code31[((k % nx) / spc) % sf];
                float   c    = chip ? -1.0f : 1.0f;
                double  ph   = 2.0 * PI * f * (double)k;
                frame[k]     = c * (float _Complex) (cos (ph) + I * sin (ph));
              }
            dp_correlator_hit_t r[4];
            size_t              nd = dp_correlator_push (a, frame, n, r, 4);
            DP_CHECK_MSG (nd >= 1, "band edge missed");
          }
      /* ...and the model derates scalloping over the bin the search SAMPLES:
         half an interpolated bin, not half a native one. 0.714 was the
         native-bin figure at D=8, spc=4, full span, with the analytic
         delay triangle; the sampled-bin figure with the band-limited delay
         straddle of the preamble's samples is 0.834 (it was 0.76-0.80 with
         the triangle). */
      if (reps == 8u)
        {
          DP_CHECK (a->search->interp > 1);
          DP_CHECK (a->search->straddle_loss > 0.82
                    && a->search->straddle_loss < 0.85);
        }
      dp_correlator_destroy (a);
    }
  return 0;
}

/* The gate is priced over the cells its maximum ranges over (doppler#2218).
 * A dwell's statistic is the largest cell of the Doppler-INTERPOLATED
 * surface inside the band mask, and an interpolated row is nearly a fresh
 * chance for noise in the deep tail: priced over the native cells instead,
 * every D > 1 engine fired at 1.86-1.93x its pfa. So on every grid shape --
 * the full band at even D, a band a prior narrows (sb < D) at even and odd
 * D, no interpolation (D = 1), a non-coherent grid, and a tiled continuous
 * engine -- pfa_cell is the Sidak split over exactly the mask's in-band
 * cells, which is more than the native ones wherever the surface is
 * interpolated. An exact equality: the engine counts the band by formula
 * (search_band_cells), this counts the mask cell by cell, so a drift either
 * way is red. */
static int
_acq_pfa_split_check (void)
{
  const size_t spc = 4, sf = 31, reps = 8;
  const double crate = 1.0e6, bin_hz = crate / (double)sf / (double)reps;
  struct
  {
    double du;
    size_t D, nc;
  } grids[] = {
    { 0.0, 8, 1 },    /* the full band, even D            */
    { bin_hz, 8, 1 }, /* narrowed: sb = 3 of 8             */
    { bin_hz, 7, 1 }, /* narrowed at odd D: sb = 3 of 7    */
    { 0.0, 1, 1 },    /* D = 1: nothing to interpolate     */
    { 0.0, 4, 3 },    /* non-coherent looks over the surface */
  };
  for (size_t g = 0; g < sizeof grids / sizeof grids[0]; g++)
    {
      dp_correlator_state_t *a = burst_from_code (
          CODE31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE, grids[g].du,
          1e-3, 0.9, 0, 0.0);
      DP_REQUIRE (a != NULL);
      DP_REQUIRE (
          dp_correlator_configure_search_raw (a, grids[g].D, grids[g].nc, NULL)
          == 0);
      DP_REQUIRE (a->search->coherent_bins == grids[g].D);
      if (grids[g].du > 0.0)
        DP_CHECK (a->search->searched_bins == 3
                  && a->search->searched_bins < a->search->coherent_bins);
      DP_CHECK_MSG (a->search->pfa_cell
                        == dp_det_pfa_cell (1e-3, (double)band_cells (a, 0)),
                    "the Sidak split is over the band mask's surface cells");
      if (a->search->interp > 1)
        DP_CHECK_MSG (band_cells (a, 0) > band_cells (a, 1),
                      "an interpolated surface offers more cells than its "
                      "native rows");
      else
        DP_CHECK (band_cells (a, 0) == band_cells (a, 1));
      dp_correlator_destroy (a);
    }
  /* A tiled continuous engine with block depth inside the tiles. */
  dp_correlator_state_t *c = dp_correlator_create_continuous (
      CODE7, 7, 2.0 * crate, crate, 0.0, 60.0, 200.0e3, 1e-2, 0.9, 0, 7, 0.0);
  DP_REQUIRE (c != NULL && c->search->window_bins > 1
              && c->search->interp > 1);
  DP_CHECK (c->search->pfa_cell
            == dp_det_pfa_cell (1e-2, (double)band_cells (c, 0)));
  dp_correlator_destroy (c);
  return 0;
}

/* The searched band's bin count at a prior on, just over and just under a
 * whole number of bins (acq_ceil_bins, the one rounding every prior-sized
 * count takes). At D = 8 the prior in bins is the ceil's argument: k bins
 * either side is 2k + 1 searched bins. Exactly k must give 2k + 1 on every
 * compiler (the division may land a ULP above k: GCC 13 on aarch64 read
 * 2k + 3 before the guard); a millionth of a bin over must give 2k + 3, so
 * the guard is not a fudge that swallows a real excess; and a hair under
 * must give 2k + 1. */
static int
_acq_searched_bins_boundary_check (void)
{
  const size_t spc = 4, sf = 31, reps = 8;
  const double crate = 1.0e6, bin_hz = crate / (double)sf / (double)reps;
  for (size_t k = 1; k <= 2; k++)
    {
      const struct
      {
        double scale;
        size_t want;
      } at[] = { { 1.0, 2 * k + 1 },
                 { 1.0 + 1e-6, 2 * k + 3 },
                 { 1.0 - 1e-12, 2 * k + 1 } };
      for (size_t i = 0; i < sizeof at / sizeof at[0]; i++)
        {
          dp_correlator_state_t *a = burst_from_code (
              CODE31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE,
              (double)k * bin_hz * at[i].scale, 1e-3, 0.9, 0, 0.0);
          DP_REQUIRE (a != NULL);
          DP_REQUIRE (dp_correlator_configure_search_raw (a, reps, 1, NULL)
                      == 0);
          DP_CHECK_MSG (a->search->searched_bins == at[i].want,
                        "a prior of k bins searches 2k+1; a real excess "
                        "searches 2k+3");
          dp_correlator_destroy (a);
        }
    }
  return 0;
}

/* The band mask reaches every pick: on an engine whose Doppler prior is
 * narrower than the native span, with two emitters inside the band and an
 * equal one outside it, each at its own code phase, the list holds exactly
 * the two -- the third is never a hit, nor the inspection pick (`peak_row`
 * is what the classic detector's maximum became). The first scan reads the
 * band mask itself; every later scan reads the working mask, which is the
 * band mask copied per chunk on the pool plus the zones (#1243). The second
 * in-band emitter is what pins the copy: the working mask is not
 * zero-initialised, so a skipped copy either lists the outsider or loses
 * the second insider, and dp_det_peak_list's own unit test sees neither. */
static int
_acq_band_mask_check (void)
{
  const double PI  = acos (-1.0);
  const size_t spc = 4, sf = 31, reps = 8;
  const double crate = 1.0e6;
  /* A real m-sequence (x^5 + x^3 + 1): three emitters at three code
     phases need sidelobes of -1/31, and the hashed code the edge check
     above gets away with is nearly periodic every five chips. */
  static uint8_t code31[31];
  for (size_t i = 0, lfsr = 1; i < sf; i++)
    {
      const size_t bit = ((lfsr >> 4) ^ (lfsr >> 2)) & 1u;
      lfsr             = ((lfsr << 1) | bit) & 0x1fu;
      code31[i]        = (uint8_t)bit;
    }
  /* A prior of one bin either side: the span is +/-D/2 bins, the bin
     crate/(sf*D). */
  const double           bin_hz = crate / (double)sf / (double)reps;
  dp_correlator_state_t *a
      = burst_from_code (code31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE,
                         bin_hz, 1e-3, 0.9, 0, 0.0);
  DP_REQUIRE (a != NULL && dp_correlator_set_max_peaks (a, 4, NULL) == 0);
  DP_CHECK (dp_correlator_configure_search_raw (a, reps, 1, NULL) == 0);
  DP_REQUIRE (a->search->coherent_bins == reps
              && a->search->searched_bins == 3);
  const size_t nx = sf * spc, n = reps * nx;
  static float _Complex frame[8 * 31 * 4];
  /* Bins +1 and -1, in the band, the second 0.9 of the first; bin -3, out
     of it, as strong as the first; 20 and 9 chips apart in code phase
     (f in cycles per sample: bins/(D*nx)). */
  const double f_in  = 1.0 / (double)(reps * nx);
  const double f_in2 = -1.0 / (double)(reps * nx);
  const double f_out = -3.0 / (double)(reps * nx);
  const size_t d_in2 = 20 * spc, d_out = 40 * spc;
  for (size_t k = 0; k < n; k++)
    {
      uint8_t chip  = code31[((k % nx) / spc) % sf];
      float   c     = chip ? -1.0f : 1.0f;
      double  ph    = 2.0 * PI * f_in * (double)k;
      frame[k]      = c * (float _Complex) (cos (ph) + I * sin (ph));
      uint8_t chip2 = code31[(((k + nx - d_in2) % nx) / spc) % sf];
      float   c2    = 0.9f * (chip2 ? -1.0f : 1.0f);
      double  ph2   = 2.0 * PI * f_in2 * (double)k;
      frame[k] += c2 * (float _Complex) (cos (ph2) + I * sin (ph2));
      uint8_t chip3 = code31[(((k + nx - d_out) % nx) / spc) % sf];
      float   c3    = chip3 ? -1.0f : 1.0f;
      double  ph3   = 2.0 * PI * f_out * (double)k;
      frame[k] += c3 * (float _Complex) (cos (ph3) + I * sin (ph3));
    }
  dp_correlator_hit_t r[4];
  size_t              nd = dp_correlator_push (a, frame, n, r, 4);
  DP_CHECK_MSG (
      nd == 2 && r[0].row == 1 && r[1].row == reps - 1,
      "exactly the two in-band emitters are listed, strongest first");
  for (size_t i = 0; i < nd; i++)
    {
      size_t fold = r[i].row <= reps - r[i].row ? r[i].row : reps - r[i].row;
      DP_CHECK_MSG (fold <= 1, "a hit is never outside the band");
    }
  const size_t pr   = a->peak_row;
  const size_t fold = pr <= reps - pr ? pr : reps - pr;
  DP_CHECK_MSG (fold <= 1, "an out-of-band emitter is never the pick: the "
                           "band mask reaches the working mask");
  dp_correlator_destroy (a);
  return 0;
}

/* gh-1002: a burst at exactly HALF a coherent Doppler bin must still be
 * detected.
 *
 * The slow-time FFT's scalloping loss is ~3.9 dB at the worst case, exactly
 * between two bins -- and that was not a margin a caller could buy back with
 * signal, because `test_stat` saturates against the code's own
 * autocorrelation-sidelobe floor. A half-bin burst was therefore invisible
 * at ANY C/N0. The engine now zero-pads its column transform, so the surface
 * is sampled between the native bins too.
 *
 * The geometry is chosen so the defect actually EXISTS here: a 31-chip code
 * at reps=4 buys a coherent depth of 4, which is where the slow-time null is
 * sharp. The first attempt used the 7-chip code the rest of this file shares
 * (coherent depth 2) and passed with the fix reverted -- a regression test
 * that cannot fail is decoration, and the structural `interp > 1` assert
 * below would have hidden that had it been the only check.
 *
 * The sweep runs the ends as well as the half: half a bin alone would pass
 * against an engine that had merely lowered its threshold. The claim is a
 * FLAT response across the bin. */
static int
_acq_half_bin_check (void)
{
  const double   PI  = acos (-1.0);
  const size_t   spc = 4, sf = 31, reps = 4;
  const double   crate = 1.0e6;
  static uint8_t code31[31];
  for (size_t i = 0; i < sf; i++)
    code31[i] = (uint8_t)(((i * 2654435761u) >> 13) & 1u);

  dp_correlator_state_t *a = burst_from_code (code31, sf, reps, spc, crate,
                                              55.0, 0.0, 1e-3, 0.9, 0, 0.0);
  DP_CHECK (a != NULL);
  if (!a)
    return 0;

  /* The depth that makes the null sharp -- PINNED, not asserted of the
     sizer: sizing on the burst's alignment picks a shallower depth here
     (doppler#1498), and this test is about the geometry, not the sizer. */
  DP_REQUIRE (dp_correlator_configure_search_raw (a, reps, 1, NULL) == 0);
  DP_CHECK (a->search->coherent_bins == reps);
  DP_CHECK (a->search->interp > 1);
  DP_CHECK (a->search->n_surf == a->search->n * a->search->interp);

  const size_t nx  = sf * spc;        /* code_bins                   */
  const size_t n   = reps * nx;       /* one frame = the preamble    */
  const double res = 1.0 / (double)n; /* one Doppler bin, cyc/sample */

  /* A whole DWELL, not one frame: at this C/N0 the sizer may buy
     non-coherent looks, and a single frame then never completes one -- the
     first version of this test read that as "not detected" and failed with
     the fix in place. */
  const size_t looks = a->search->n_noncoh;
  DP_REQUIRE (looks >= 1 && looks <= 8);
  const size_t n_tot = looks * n;

  static float _Complex frame[8 * 4 * 31 * 4];
  for (int q = 0; q <= 4; q++) /* 0, 1/4, 1/2, 3/4, 1 bin */
    {
      double f_norm = 0.25 * (double)q * res;
      dp_correlator_reset (a);
      for (size_t k = 0; k < n_tot; k++)
        {
          uint8_t chip = code31[((k % nx) / spc) % sf];
          double  s    = (chip & 1u) ? -1.0 : 1.0;
          double  ph   = 2.0 * PI * f_norm * (double)k;
          frame[k]     = (float _Complex) (s * cos (ph) + I * s * sin (ph));
        }

      dp_correlator_hit_t hits[8];
      size_t              nh = dp_correlator_push (a, frame, n_tot, hits, 8);
      DP_CHECK_MSG (nh >= 1, "no detection at this quarter-bin offset");
      if (nh >= 1)
        {
          /* Reported on the NATIVE grid whatever the surface resolved: the
             half-bin case may legitimately name either neighbour, but never
             a row that does not exist on the caller's grid. */
          DP_CHECK (hits[0].row < a->search->coherent_bins);
          DP_CHECK (hits[0].test_stat > a->threshold);
        }
    }

  dp_correlator_destroy (a);
  return 0;
}

static int
_acq_wideband_check (void)
{
  const double PI    = acos (-1.0);
  const size_t spc   = 2;
  const size_t nx    = 7 * spc; /* code_bins = sf*spc = 14 */
  const double crate = 1.0e6;
  const double span  = crate / (2.0 * 7.0);

  /* 3.5 * span -> window_bins = ceil(3.5) = 4 (even, so window_bins/2 = 2
   * lands exactly on the convention's positive/negative boundary). */
  dp_correlator_state_t *w
      = burst_from_code (CODE7, 7, 8, spc, crate, 90.0 /* strong:
                forces n_noncoh=1 -- see doc above */
                         ,
                         3.5 * span, 1e-2, 0.9, 0, 0.0);
  DP_CHECK (w != NULL);
  if (!w)
    return 0;

  DP_CHECK (w->search->coherent_bins == 1);
  /* Coverage-sized and ODD: du = 3.5*span, bins are spaced doppler_res_hz =
     2*span apart, so each side needs ceil((3.5 - 0.5)*span / (2*span)) = 2
     hypotheses beyond DC -> 5.  Odd is required, not incidental: an even
     count folds asymmetrically and puts a bin at exactly n/2, the one index
     the search and dp_correlator_build_handoff() used to read with opposite
     signs. */
  DP_CHECK (w->search->window_bins == 5);
  DP_CHECK (w->search->window_bins % 2 == 1);
  DP_CHECK (w->search->n == w->search->window_bins * nx);
  DP_CHECK (w->search->frame_n == nx); /* one epoch, not window_bins epochs */
  DP_CHECK (w->search->n_noncoh == 1);
  DP_CHECK (w->search->searched_bins == w->search->window_bins);
  DP_CHECK (fabs (w->search->doppler_res_hz - crate / 7.0)
            < 1e-6); /* chip_rate/sf */

  /* row r=3 -> signed_r = 3 - 4 = -1 (one window NEGATIVE of DC): the
   * wraparound case. */
  const size_t row      = 3;
  const long   signed_r = (long)row - (long)w->search->window_bins;
  const double f_norm   = (double)signed_r / (double)nx; /* cycles/sample */
  const size_t d        = 5;                             /* code phase */

  float _Complex s0d[14];
  for (size_t q = 0; q < nx; q++)
    {
      size_t  src  = (q + nx - (d % nx)) % nx; /* roll by +d */
      uint8_t chip = CODE7[(src / spc) % 7];
      s0d[q]       = (chip & 1u) ? -1.0f : 1.0f;
    }
  float _Complex burst[14];
  for (size_t k = 0; k < nx; k++)
    {
      double ph = 2.0 * PI * f_norm * (double)k;
      burst[k]  = s0d[k] * (float _Complex) (cos (ph) + I * sin (ph));
    }

  dp_correlator_hit_t hits[8];
  size_t              nh = dp_correlator_push (w, burst, nx, hits, 8);
  DP_CHECK (nh == 1); /* one epoch -> one dump */
  if (nh == 1)
    {
      DP_CHECK (hits[0].row == row);
      DP_CHECK (hits[0].col == d);
      DP_CHECK (hits[0].test_stat > w->threshold);
      DP_CHECK (isfinite (hits[0].cn0_dbhz_est)
                && hits[0].cn0_dbhz_est > 0.0f);
    }

  /* configure_search_raw always exits wideband mode back to the native
   * (doppler_bins, n_noncoh) grid, per its documented contract. */
  DP_CHECK (dp_correlator_configure_search_raw (w, 2, 1, NULL) == 0);
  DP_CHECK (w->search->window_bins == 1 && w->search->coherent_bins == 2);

  dp_correlator_destroy (w);
  return 0;
}

/* Full-span burst acquisition tiles coarse Doppler while retaining a
 * coherent slow-time FFT inside every tile. This is the geometry needed by
 * a long repeated preamble: the old wideband early-return forced D=1 and
 * threw away the repetitions' coherent gain. */
static int
_acq_wideband_coherent_center_check (void)
{
  const double           PI  = acos (-1.0);
  const size_t           spc = 2, sf = 7, nx = sf * spc, reps = 8;
  const double           crate = 1.0e6, span = crate / (2.0 * (double)sf);
  const size_t           windows = 5; /* du = 3.5 * native span */
  dp_correlator_state_t *a       = burst_from_code (
      CODE7, sf, reps, spc, crate, 60.0, 3.5 * span, 1e-2, 0.9, 0, 0.0);
  DP_REQUIRE (a != NULL);
  DP_CHECK (a->search->window_bins == windows);
  DP_CHECK_MSG (a->search->coherent_bins > 1,
                "wideband burst sizing retains coherent depth per tile");
  DP_CHECK (a->search->coherent_bins <= reps);
  DP_CHECK (a->search->frame_n == nx);
  DP_CHECK (a->search->n == windows * a->search->coherent_bins * nx);
  DP_CHECK (a->search->searched_bins == windows * a->search->coherent_bins);
  DP_CHECK (a->search->n_noncoh == 1);
  DP_CHECK (!a->search->underpowered);
  DP_CHECK (fabs (a->search->doppler_res_hz
                  - crate / ((double)sf * (double)a->search->coherent_bins))
            < 1e-6);

  const size_t    delay = 5;
  float _Complex *block
      = malloc (a->search->coherent_bins * nx * sizeof *block);
  DP_REQUIRE (block != NULL);
  for (size_t epoch = 0; epoch < a->search->coherent_bins; epoch++)
    for (size_t q = 0; q < nx; q++)
      {
        const size_t  src  = (q + nx - delay) % nx;
        const uint8_t chip = CODE7[(src / spc) % sf];
        /* DC in the centre tile; all D repetitions add coherently. */
        const double phase = 2.0 * PI * 0.0 * (double)(epoch * nx + q);
        block[epoch * nx + q]
            = ((chip & 1u) ? -1.0f : 1.0f)
              * (float _Complex) (cos (phase) + I * sin (phase));
      }
  dp_correlator_hit_t hit[8];
  const size_t        nh
      = dp_correlator_push (a, block, a->search->coherent_bins * nx, hit, 8);
  DP_CHECK (nh == 1);
  if (nh == 1)
    {
      DP_CHECK (hit[0].row < windows * a->search->coherent_bins);
      DP_CHECK (hit[0].col == delay);
      DP_CHECK (hit[0].test_stat > a->threshold);
    }
  free (block);
  dp_correlator_destroy (a);
  return 0;
}

/* A BURST search tiled with a coherent depth INSIDE the tiles reports a hit's
 * bin, its Hz and its hand-off on the one combined grid -- off the centre
 * tile, and on a NEGATIVE one.
 *
 * #2210 gave the tiles a depth, so a hit's `doppler_bin` indexes
 * window_bins * D rows of `doppler_res_hz = chip_rate/(sf*D)` in native FFT
 * order (0 = DC, ascending, then wrapping negative). The existing tiled
 * checks put the tone at DC or ask the continuous engine; this puts a tone
 * at +1.2 and -1.2 native spans and at -1.9 (tile -2), exactly on a bin, and
 * asserts the bin NUMBER the fold predicts, the Hz
 * dp_correlator_bin_doppler_hz() makes of it, and what
 * dp_correlator_build_handoff() reports -- all three the one fold over
 * dp_correlator_grid_bins(), so a fold over anything else (the depth, the tile
 * count) reads these as a different bin or the wrong sign.
 */
static int
_acq_tiled_burst_offcentre_check (void)
{
  const size_t           sf = 7, spc = 2, nx = sf * spc, reps = 8;
  const double           crate = 1.0e6, fs = crate * (double)spc;
  const double           span = crate / (2.0 * (double)sf);
  dp_correlator_state_t *a    = burst_from_code (
      CODE7, sf, reps, spc, crate, 60.0, 3.5 * span, 1e-3, 0.9, 0, 0.0);
  DP_REQUIRE (a != NULL);
  DP_REQUIRE (a->search->window_bins > 1 && a->search->coherent_bins > 1);
  const size_t grid = dp_correlator_grid_bins (a);
  DP_CHECK (grid == a->search->window_bins * a->search->coherent_bins);
  const double res = a->search->doppler_res_hz;
  DP_CHECK (
      fabs (res - crate / ((double)sf * (double)a->search->coherent_bins))
      < 1e-6);

  const double native = 2.0 * span; /* one tile's width, Hz */
  const double want[] = { 1.2 * native, -1.2 * native, -1.9 * native };
  for (size_t i = 0; i < sizeof want / sizeof *want; i++)
    {
      /* Exactly on a bin of the combined grid. */
      const long   m = lround (want[i] / res);
      const double f = (double)m * res;
      const size_t expect_bin
          = (size_t)(((m % (long)grid) + (long)grid) % (long)grid);

      const size_t    len = 6 * a->search->coherent_bins * nx;
      float _Complex *x   = malloc (len * sizeof *x);
      DP_REQUIRE (x != NULL);
      for (size_t k = 0; k < len; k++)
        {
          const double ph = 2.0 * M_PI * f * (double)k / fs;
          x[k]            = ((CODE7[(k % nx) / spc] & 1u) ? -1.0f : 1.0f)
                            * (float _Complex) (cos (ph) + I * sin (ph));
        }
      dp_correlator_reset (a);
      dp_correlator_hit_t hit[8];
      const size_t        nh = dp_correlator_push (a, x, len, hit, 8);
      free (x);
      DP_REQUIRE (nh >= 1);

      DP_CHECK (hit[0].row == expect_bin);
      DP_CHECK (fabs (dp_correlator_bin_doppler_hz (a, hit[0].row) - f)
                < 1e-6);
      dp_correlator_handoff_t ho;
      dp_correlator_build_handoff (a, &hit[0], sf, &ho);
      DP_CHECK (fabs (ho.doppler_hz_est - f) < 1e-6);
      DP_CHECK (ho.doppler_res_hz == res);
      /* The sign survives, which a fold over the wrong count loses. */
      DP_CHECK ((f < 0.0) == (ho.doppler_hz_est < 0.0));
    }

  /* Tones straddling a tile BOUNDARY, +-0.5 and +-1.5 native spans, +-0.02
     native either side in steps of 0.005, off the bin grid. Such a tone reads
     almost equally in both tiles (the tile de-rotates by its own center, and
     the slow-time transform folds it to the same row index of each), so the
     engine's raw pick can be the neighbor; dp_search_resolve_tile_alias() asks
     the block at the row's frequency and one span down and up and moves the
     pick. That hop is only exercised here: the on-bin tones above never need
     it, and a sign slip in it passed test_correlator_search until it was swept
     (doppler#2232). Each must come back within a bin of the truth, in the
     right tile. */
  const double edge[] = { 0.5, -0.5, 1.5, -1.5 };
  for (size_t i = 0; i < sizeof edge / sizeof *edge; i++)
    for (int q = -4; q <= 4; q++)
      {
        const double    f   = (edge[i] + 0.005 * (double)q) * native;
        const size_t    len = 6 * a->search->coherent_bins * nx;
        float _Complex *x   = malloc (len * sizeof *x);
        DP_REQUIRE (x != NULL);
        for (size_t k = 0; k < len; k++)
          {
            const double ph = 2.0 * M_PI * f * (double)k / fs;
            x[k]            = ((CODE7[(k % nx) / spc] & 1u) ? -1.0f : 1.0f)
                              * (float _Complex) (cos (ph) + I * sin (ph));
          }
        dp_correlator_reset (a);
        dp_correlator_hit_t hit[8];
        const size_t        nh = dp_correlator_push (a, x, len, hit, 8);
        free (x);
        DP_REQUIRE (nh >= 1);
        DP_CHECK (fabs (dp_correlator_bin_doppler_hz (a, hit[0].row) - f)
                  <= res);
      }
  dp_correlator_destroy (a);
  return 0;
}

/* The tile-edge alias's hop, pinned directly (#2275).
 *
 * dp_search_resolve_tile_alias() decides which of two neighbouring tiles an
 * edge tone belongs to by asking the block, at the row's frequency and one
 * span down and up. A sweep of tones through the engine goes red under a
 * flipped hop only for the tones whose RAW pick is the alias; nothing asserted
 * that any tone still needs the hop, so an engine change that made every raw
 * pick right would have left the sweep green with the hop sign flipped. Here
 * the raw pick is taken out of the question: the engine reads a tone on a bin
 * of the combined grid, and the resolver is HANDED the row of the wrong
 * neighbouring tile -- the same fold index one tile down, then one tile up --
 * and must return the true one. A row that is already right must come back
 * unchanged, and an engine that is not block-coherent and tiled (D = 1:
 * no raw block to ask) must return the row it was given. */
static int
_acq_tile_alias_hop_check (void)
{
  const size_t           sf = 7, spc = 2, nx = sf * spc, reps = 8;
  const double           crate = 1.0e6, fs = crate * (double)spc;
  const double           span = crate / (2.0 * (double)sf);
  dp_correlator_state_t *a    = burst_from_code (
      CODE7, sf, reps, spc, crate, 60.0, 3.5 * span, 1e-3, 0.9, 0, 0.0);
  DP_REQUIRE (a != NULL);
  DP_REQUIRE (a->search->window_bins > 1 && a->search->coherent_bins > 1
              && a->search->blk_raw);
  const size_t D = a->search->coherent_bins, rows = a->search->window_bins * D;
  const double res    = a->search->doppler_res_hz;
  const double native = 2.0 * span; /* one tile's width, Hz */

  const double want[] = { 1.2 * native, -1.2 * native };
  for (size_t i = 0; i < sizeof want / sizeof *want; i++)
    {
      const long   m = lround (want[i] / res);
      const double f = (double)m * res;
      const size_t true_row
          = (size_t)(((m % (long)rows) + (long)rows) % (long)rows);

      const size_t    len = 6 * D * nx; /* whole blocks: ends on a boundary */
      float _Complex *x   = malloc (len * sizeof *x);
      DP_REQUIRE (x != NULL);
      for (size_t k = 0; k < len; k++)
        {
          const double ph = 2.0 * M_PI * f * (double)k / fs;
          x[k]            = ((CODE7[(k % nx) / spc] & 1u) ? -1.0f : 1.0f)
                            * (float _Complex) (cos (ph) + I * sin (ph));
        }
      dp_correlator_reset (a);
      dp_correlator_hit_t hit[8];
      const size_t        nh = dp_correlator_push (a, x, len, hit, 8);
      free (x);
      DP_REQUIRE (nh >= 1);
      const size_t col = hit[0].col;

      /* The block the engine just closed is in blk_raw. One tile down and one
         tile up, wrapped on the combined grid: the same fold index, the other
         tile. */
      const size_t wrong_dn = (true_row + rows - D) % rows;
      const size_t wrong_up = (true_row + D) % rows;
      DP_CHECK (dp_search_resolve_tile_alias (a, wrong_dn, col) == true_row);
      DP_CHECK (dp_search_resolve_tile_alias (a, wrong_up, col) == true_row);
      DP_CHECK (dp_search_resolve_tile_alias (a, true_row, col) == true_row);
    }
  dp_correlator_destroy (a);

  /* D = 1 (no design C/N0): no raw block, so nothing to ask; the row is
     returned as given. */
  dp_correlator_state_t *b
      = burst_from_code (CODE7, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE,
                         3.5 * span, 1e-3, 0.9, 0, 0.0);
  DP_REQUIRE (b != NULL);
  DP_REQUIRE (b->search->window_bins > 1 && b->search->coherent_bins == 1
              && !b->search->blk_raw);
  DP_CHECK (dp_search_resolve_tile_alias (b, 3, 0) == 3);
  dp_correlator_destroy (b);
  return 0;
}

/* The tile-edge alias, fanned: search_report_peaks() resolves a dwell's
 * picks as (pick, hypothesis) tasks on the search's pool, each summing in
 * one fixed order, so what it reports cannot depend on the worker count.
 * The edge tones of _acq_tile_doppler_check() (the ones whose rows the hop
 * moves) are pushed a dwell at a time through one engine at 1 worker and
 * one at 4: every field of every hit and every carried twin row must be
 * bit-identical, and every row the 4-worker engine reports must be the one
 * the serial dp_search_resolve_tile_alias() gives its pick. The 1-vs-4
 * comparison alone runs one task body twice, so it is red only on a race;
 * the serial one is red on a wrong body. */
static int
_hit_same (const dp_correlator_hit_t *a, const dp_correlator_hit_t *b)
{
#define DP_SAME_FIELD(f) (memcmp (&a->f, &b->f, sizeof a->f) == 0)
  return DP_SAME_FIELD (row) && DP_SAME_FIELD (col) && DP_SAME_FIELD (peak_mag)
         && DP_SAME_FIELD (noise_est) && DP_SAME_FIELD (test_stat)
         && DP_SAME_FIELD (cn0_dbhz_est) && DP_SAME_FIELD (samples_consumed)
         && DP_SAME_FIELD (chip_phase) && DP_SAME_FIELD (doppler_rate_hz_s)
         && DP_SAME_FIELD (test_stat_peak);
#undef DP_SAME_FIELD
}

/* Is the last dwell's peak list the one dp_det_peak_list() makes, which scans
   the whole surface again for every peak? Over the engine's own surface,
   gate, zone and band, on the coherent path, where the surface is mag_buf
   after the push. This is what holds the engine's indexing of its kept
   block values (search_chunk_tops()); test_correlator_detector_2d.c holds
   the picks from them. */
static int
_list_is_rescanned (const dp_correlator_state_t *st)
{
  const dp_correlator_search_t *srch = st->search;
  const size_t                  n = srch->n_surf, nx = srch->lag_bins;
  const float                   gate
      = st->noise_est > 0.0f ? st->threshold * st->noise_est : HUGE_VALF;
  dp_det_peak_t want[DP_CORRELATOR_MAX_PEAKS];
  uint8_t      *mask = dp_xmalloc (n);
  memcpy (mask, st->band_mask, n);
  const size_t nw = dp_det_peak_list (
      st->mag_buf, n / nx, nx, gate,
      st->zone_all_doppler ? n / nx / 2 : srch->interp,
      dp_search_list_zone_cols (st), mask, want, st->max_peaks);
  free (mask);
  int same = srch->n_noncoh <= 1 && nw == st->n_peaks;
  for (size_t i = 0; same && i < nw; i++)
    same = want[i].row == st->peaks[i].row && want[i].col == st->peaks[i].col
           && want[i].value == st->peaks[i].value;
  return same;
}

static int
_acq_tile_alias_fanned_check (void)
{
  const size_t           sf = 7, spc = 2, nx = sf * spc, reps = 8;
  const double           crate = 1.0e6, fs = crate * (double)spc;
  const double           span = crate / (2.0 * (double)sf);
  dp_correlator_state_t *one  = burst_from_code (
      CODE7, sf, reps, spc, crate, 60.0, 3.5 * span, 1e-3, 0.9, 0, 0.0);
  dp_correlator_state_t *four = burst_from_code (
      CODE7, sf, reps, spc, crate, 60.0, 3.5 * span, 1e-3, 0.9, 0, 0.0);
  DP_REQUIRE (one != NULL && four != NULL);
  DP_REQUIRE (one->search->window_bins > 1 && one->search->coherent_bins > 1
              && one->search->blk_raw);
  DP_REQUIRE (dp_correlator_set_threads (one, 1) == DP_OK);
  DP_REQUIRE (dp_correlator_set_threads (four, 4) == DP_OK);
  DP_REQUIRE_MSG (four->search->threads == 4 && four->pool != NULL,
                  "the fanned engine runs on 4 workers");
  DP_REQUIRE (dp_correlator_set_max_peaks (one, 8, NULL) == DP_OK);
  DP_REQUIRE (dp_correlator_set_max_peaks (four, 8, NULL) == DP_OK);
  /* The coherent path, so the dwell's surface is mag_buf after the push. */
  DP_REQUIRE (four->search->n_noncoh <= 1);
  const double native = 2.0 * span;
  const double edge[] = { 0.5, -0.5, 1.5, -1.5 };
  const size_t dwell  = one->search->coherent_bins * nx;
  size_t       dwells = 0, fewest = DP_CORRELATOR_MAX_PEAKS;
  for (size_t i = 0; i < sizeof edge / sizeof *edge; i++)
    for (int q = -4; q <= 4; q++)
      {
        const double    f   = (edge[i] + 0.005 * (double)q) * native;
        const size_t    len = 6 * dwell;
        float _Complex *x   = malloc (len * sizeof *x);
        DP_REQUIRE (x != NULL);
        for (size_t k = 0; k < len; k++)
          {
            const double ph = 2.0 * M_PI * f * (double)k / fs;
            x[k]            = ((CODE7[(k % nx) / spc] & 1u) ? -1.0f : 1.0f)
                              * (float _Complex) (cos (ph) + I * sin (ph));
          }
        dp_correlator_reset (one);
        dp_correlator_reset (four);
        size_t hits = 0;
        for (size_t off = 0; off < len; off += dwell)
          {
            dp_correlator_hit_t h1[8], h4[8];
            const size_t n1 = dp_correlator_push (one, x + off, dwell, h1, 8);
            const size_t n4 = dp_correlator_push (four, x + off, dwell, h4, 8);
            DP_CHECK (n4 == n1);
            DP_CHECK_MSG (_list_is_rescanned (one)
                              && _list_is_rescanned (four),
                          "many tiles: the list is the rescans' at 1 worker "
                          "and at 4");
            for (size_t k = 0; k < n1 && k < n4; k++)
              DP_CHECK (_hit_same (&h1[k], &h4[k]));
            DP_CHECK (four->n_twins == one->n_twins);
            for (size_t k = 0; k < one->n_twins && k < four->n_twins; k++)
              DP_CHECK (four->twin_row[k] == one->twin_row[k]
                        && four->twin_col[k] == one->twin_col[k]);
            if (n4 == 0)
              continue;
            /* The dwell's hits are its listed picks in order (a held twin
               takes none): each one's row, against the serial resolve of
               that pick's native row. */
            size_t p = 0;
            for (size_t k = 0; k < n4; k++)
              {
                while (p < four->n_peaks && four->peaks[p].col != h4[k].col)
                  p++;
                DP_REQUIRE_MSG (p < four->n_peaks, "every hit is a pick");
                const size_t col = four->peaks[p].col;
                const size_t nat = dp_search_native_row (
                    four, four->mag_buf, four->peaks[p].row, col);
                DP_CHECK_MSG (
                    h4[k].row == dp_search_resolve_tile_alias (four, nat, col),
                    "a fanned row is the serial resolve's");
                p++;
              }
            hits += n4;
            dwells++;
            if (four->n_peaks < fewest)
              fewest = four->n_peaks;
          }
        free (x);
        DP_REQUIRE (hits >= 1);
      }
  /* Several picks every dwell that lists one, or the fan had nothing to
     spread: two at the least, on each of them. */
  DP_CHECK (dwells >= 36);
  DP_CHECK_MSG (fewest >= 2, "every dwell fans two picks or more");

  /* Each pick its own hypotheses: two emitters in one dwell, each found at
     its own code phase within a bin of its own tone. A (the stronger, so
     the first pick) sits just past the +0.5 tile edge, where its raw pick
     is one tile low at every q and only the alias check moves it back; B
     sits just past the -0.5 edge, where its raw pick is already right at
     every q. A fan that hands a pick another pick's powers (pw + 3 * i) or
     another pick's row or column (k / 3) hops B with A, at every q; with
     the check off, A stays a tile low at every q. Matching by column as
     well as row keeps a sidelobe landing on a tone from standing in. On
     CODE31, as CODE7's seven chips cannot hold two emitters apart. */
  {
    const size_t           sf2 = 31, nx2 = sf2 * spc;
    const double           span2   = crate / (2.0 * (double)sf2);
    const double           native2 = 2.0 * span2;
    dp_correlator_state_t *two     = burst_from_code (
        CODE31, sf2, reps, spc, crate, 50.0, 3.5 * span2, 1e-3, 0.9, 0, 0.0);
    DP_REQUIRE (two != NULL);
    DP_REQUIRE (two->search->window_bins > 1 && two->search->coherent_bins > 1
                && two->search->blk_raw);
    DP_REQUIRE (dp_correlator_set_threads (two, 4) == DP_OK);
    DP_REQUIRE (dp_correlator_set_max_peaks (two, 8, NULL) == DP_OK);
    const double res2  = two->search->doppler_res_hz;
    const size_t lag_b = 7 * spc;              /* B seven chips late */
    DP_REQUIRE (two->search->lag_bins == nx2); /* a column is a sample */
    for (int q = -4; q <= 4; q++)
      {
        const double    fa  = (0.5 + 0.005 * (double)q) * native2;
        const double    fb  = (-0.5 + 0.005 * (double)q) * native2;
        const size_t    len = 6 * two->search->coherent_bins * nx2;
        float _Complex *x   = malloc (len * sizeof *x);
        DP_REQUIRE (x != NULL);
        for (size_t k = 0; k < len; k++)
          {
            const double pa = 2.0 * M_PI * fa * (double)k / fs;
            const double pb = 2.0 * M_PI * fb * (double)k / fs;
            const size_t kb = (k + nx2 - lag_b) % nx2;
            x[k] = ((CODE31[(k % nx2) / spc] & 1u) ? -1.0f : 1.0f)
                       * (float _Complex) (cos (pa) + I * sin (pa))
                   + 0.8f * ((CODE31[kb / spc] & 1u) ? -1.0f : 1.0f)
                         * (float _Complex) (cos (pb) + I * sin (pb));
          }
        dp_correlator_reset (two);
        dp_correlator_hit_t h[8];
        const size_t        nh = dp_correlator_push (two, x, len, h, 8);
        free (x);
        DP_REQUIRE (nh >= 2);
        /* Each emitter's own pick: the hit at its column (A at lag 0, B
           at lag_b), whose row must be its own tone's. */
        int got_a = 0, got_b = 0;
        for (size_t k = 0; k < nh; k++)
          {
            const double f = dp_correlator_bin_doppler_hz (two, h[k].row);
            if (h[k].col == 0)
              got_a = fabs (f - fa) <= res2;
            else if (h[k].col == lag_b)
              got_b = fabs (f - fb) <= res2;
          }
        DP_CHECK (got_a && got_b);
      }
    dp_correlator_destroy (two);
  }
  dp_correlator_destroy (one);
  dp_correlator_destroy (four);
  return 0;
}

/* A tiled burst search with NO design C/N0 is D = 1, as it always was.
 *
 * Only a stated C/N0 asks for a depth inside the tiles. Without one the
 * sizer's "integrate the whole preamble" default would hand a tiled search
 * d_max = reps: window_bins * reps epochs of buffer (sf 127, reps 64,
 * du 10 * span: ~0.1 MB -> ~14.5 MB), a reps-epoch decision latency, and a
 * blob carrying the block, for every default-built object. Checked on two
 * geometries, one of them that one.
 */
static int
_acq_wideband_default_depth_check (void)
{
  const struct
  {
    size_t sf, reps, spc;
    double du_spans;
  } g[] = { { 7, 8, 2, 3.5 }, { 127, 64, 1, 10.0 } };
  for (size_t i = 0; i < sizeof g / sizeof *g; i++)
    {
      const double crate = 1.0e6;
      const double span  = crate / (2.0 * (double)g[i].sf);
      uint8_t     *code  = malloc (g[i].sf);
      DP_REQUIRE (code != NULL);
      for (size_t k = 0; k < g[i].sf; k++)
        code[k] = (uint8_t)((k * 5u + (k >> 2)) & 1u);
      dp_correlator_state_t *none = burst_from_code (
          code, g[i].sf, g[i].reps, g[i].spc, crate, DP_CORRELATOR_CN0_NONE,
          g[i].du_spans * span, 1e-3, 0.9, 0, 0.0);
      DP_REQUIRE (none != NULL);
      DP_CHECK (none->search->window_bins > 1);
      DP_CHECK (none->search->coherent_bins == 1);
      /* No block buffers at all: the default object is the D = 1 engine. */
      DP_CHECK (none->search->blk_raw == NULL);
      DP_CHECK (none->search->n
                == none->search->window_bins * none->search->code_bins);
      /* And a stated C/N0 still buys depth (the point of the sizer). */
      dp_correlator_state_t *some
          = burst_from_code (code, g[i].sf, g[i].reps, g[i].spc, crate, 60.0,
                             g[i].du_spans * span, 1e-3, 0.9, 0, 0.0);
      DP_REQUIRE (some != NULL);
      DP_CHECK (some->search->window_bins == none->search->window_bins);
      dp_correlator_destroy (none);
      dp_correlator_destroy (some);
      free (code);
    }
  return 0;
}

/* A repeated preamble whose carrier SWEEPS: `n` samples of `code` (chips
 * held `spc` samples, repeating), mixed by exp(j 2 pi (f_mid u + rate u^2/2))
 * with u the time from the middle of the `n` samples, seconds. The sweep is
 * the library's own operator (dp_swept_test.h), not a private phase ramp. */
static void
_chirp_stream (const uint8_t *code, size_t sf, size_t spc, double fs, size_t n,
               double f_mid, double rate, float _Complex *x)
{
  const size_t nx = sf * spc;
  for (size_t k = 0; k < n; k++)
    x[k] = (code[(k % nx) / spc] & 1u) ? -1.0f : 1.0f;
  dp_swept_rotate (x, n, fs, f_mid, rate, 0.5 * (double)n);
}

/* rate_hypotheses = 0 (auto): the engine picks the smallest count whose
 * residual rate stops limiting the depth. Over a sweep of design points --
 * a weak one that wants the whole preamble (the most hypotheses), a strong
 * one a capped engine already serves (one) and the range between -- check:
 *   - it is the engine an explicit count of the same size builds (the same
 *     depth, the same gate), so the choice is readable and repeatable;
 *   - it is MINIMAL: one hypothesis fewer leaves the drift bound binding and
 *     the engine shallower. This is what a "choose the maximum" mistake
 *     fails -- the maximum is correct and costs 64 passes a dwell;
 *   - it is not TOO FEW: an explicit engine at the same count over a span so
 *     small that the drift bound cannot bind has the sizer's own, unbounded
 *     depth at that count, and auto's must equal it. Without this, auto could
 *     pick a count whose residual still caps the depth (say by pricing D* at
 *     one look) and every check above would stay green, since "equal to the
 *     explicit engine of the same size" holds by construction. */
static int
_acq_rate_auto_check (void)
{
  const size_t sf = 31, spc = 2, reps = 16;
  const double crate = 1.0e6, rate = 2.0e7;
  const double cn0s[]  = { 30.0, 42.0, 48.0, 50.0, 52.0, 54.0, 56.0 };
  size_t       last_n  = DP_CORRELATOR_RATE_HYPS_MAX + 1;
  int          saw_one = 0, saw_many = 0;
  for (size_t k = 0; k < sizeof cn0s / sizeof *cn0s; k++)
    {
      dp_correlator_state_t *a = burst_with_rates (
          CODE31, sf, reps, spc, crate, cn0s[k], 0.0, 1e-3, 0.9, 0, rate, 0);
      DP_REQUIRE (a != NULL);
      const size_t n = a->search->rate_hyps;
      DP_CHECK (n >= 1 && n <= DP_CORRELATOR_RATE_HYPS_MAX);
      /* A weaker design point never needs fewer hypotheses. */
      DP_CHECK (n <= last_n);
      last_n = n;
      saw_one |= (n == 1);
      saw_many |= (n > 2);

      dp_correlator_state_t *e = burst_with_rates (
          CODE31, sf, reps, spc, crate, cn0s[k], 0.0, 1e-3, 0.9, 0, rate, n);
      DP_REQUIRE (e != NULL);
      DP_CHECK (e->search->coherent_bins == a->search->coherent_bins);
      DP_CHECK (e->search->searched_bins == a->search->searched_bins);
      DP_CHECK (e->search->eta == a->search->eta);
      dp_correlator_destroy (e);

      /* Not too few: the same count with the drift bound switched off by a
         vanishing span. Its depth is D*(n); auto must have reached it. */
      dp_correlator_state_t *u
          = burst_with_rates (CODE31, sf, reps, spc, crate, cn0s[k], 0.0, 1e-3,
                              0.9, 0, rate * 1.0e-9, n > 1 ? n : 1);
      DP_REQUIRE (u != NULL);
      DP_CHECK_MSG (u->search->coherent_bins == a->search->coherent_bins,
                    "auto's depth is the unbounded depth at its count: the "
                    "residual no longer caps it");
      dp_correlator_destroy (u);

      if (n > 1)
        {
          dp_correlator_state_t *fewer
              = burst_with_rates (CODE31, sf, reps, spc, crate, cn0s[k], 0.0,
                                  1e-3, 0.9, 0, rate, n - 1);
          DP_REQUIRE (fewer != NULL);
          DP_CHECK_MSG (fewer->search->coherent_bins
                            < a->search->coherent_bins,
                        "one hypothesis fewer must cost depth: auto is "
                        "minimal");
          dp_correlator_destroy (fewer);
        }
      dp_correlator_destroy (a);
    }
  DP_CHECK_MSG (saw_one && saw_many,
                "the sweep covers both ends: no compensation needed, and "
                "several hypotheses");

  /* No design point: the sizer integrates the whole preamble, so the answer
     is the count that lets the residual allow `reps`. At this geometry that
     is also the count dp_correlator_rate_hypotheses_for() names, the two being
     the same drift inversion; a check of this geometry, not a general
     contract. */
  {
    dp_correlator_state_t *a = burst_with_rates (CODE31, sf, reps, spc, crate,
                                                 DP_CORRELATOR_CN0_NONE, 0.0,
                                                 1e-3, 0.9, 0, rate, 0);
    DP_REQUIRE (a != NULL);
    DP_CHECK (a->search->coherent_bins == reps);
    DP_CHECK (
        a->search->rate_hyps
        == dp_correlator_rate_hypotheses_for (crate / (double)sf, rate, reps));
    dp_correlator_destroy (a);
  }
  return 0;
}

/* Doppler-rate compensation (dp_correlator_create_burst's rate_hypotheses):
 * the rate bound on the coherent depth applies to the RESIDUAL, `rate/(n -
 * 1)`, so a rate that capped the depth at 5 repetitions lets the engine run 10
 * -- and the engine finds the rate. Checked on the narrowband grid, the tiled
 * one (du past the native span, PR 2210's path), and the blob. */
static int
_acq_rate_hypotheses_check (void)
{
  const size_t sf = 31, spc = 2, nx = sf * spc, reps = 16;
  const double crate = 1.0e6, fs = crate * (double)spc;
  const double f_epoch = crate / (double)sf;
  const double rate    = 2.0e7;

  /* The argument rules: out of range, or a span of nothing, or a continuous
     engine, is refused; one hypothesis is always fine. */
  {
    /* 0 is auto, and auto needs a span like any n > 1. */
    DP_CHECK (burst_with_rates (CODE31, sf, reps, spc, crate,
                                DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0,
                                0)
              == NULL);
    DP_CHECK (burst_with_rates (CODE31, sf, reps, spc, crate,
                                DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0,
                                rate, DP_CORRELATOR_RATE_HYPS_MAX + 1)
              == NULL);
    /* Hypotheses over a span of nothing have nothing to span. */
    DP_CHECK (burst_with_rates (CODE31, sf, reps, spc, crate,
                                DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0,
                                3)
              == NULL);
    dp_correlator_state_t *z
        = burst_with_rates (CODE31, sf, reps, spc, crate,
                            DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0, 1);
    dp_correlator_state_t *m = burst_with_rates (
        CODE31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9,
        0, rate, DP_CORRELATOR_RATE_HYPS_MAX);
    DP_CHECK (z != NULL && z->search->rate_hyps == 1);
    DP_CHECK (m != NULL
              && m->search->rate_hyps == DP_CORRELATOR_RATE_HYPS_MAX);
    dp_correlator_destroy (z);
    dp_correlator_destroy (m);
  }

  /* Sizing: with no design point the whole preamble is integrated, up to
     the drift bound -- of the RESIDUAL. D = floor(f_epoch /
     sqrt(2 * rate / (n - 1))), at least one, at most reps. */
  {
    size_t last = 0;
    for (size_t n = 1; n <= 9; n += (n == 1 ? 1 : 2))
      {
        dp_correlator_state_t *a = burst_with_rates (
            CODE31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
            0.9, 0, rate, n);
        DP_REQUIRE (a != NULL);
        const double res  = n > 1 ? rate / (double)(n - 1) : rate;
        size_t       want = (size_t)floor (f_epoch / sqrt (2.0 * res));
        want              = want > reps ? reps : want < 1 ? 1 : want;
        DP_CHECK (a->search->coherent_bins == want);
        DP_CHECK (a->search->coherent_bins >= last);
        /* And every hypothesis is another look at each cell the maximum
           ranges over: the gate is the one for n times the band's cells. */
        DP_CHECK (fabs ((double)a->search->eta
                        - dp_det_threshold (dp_det_pfa_cell (
                            1e-3, (double)(band_cells (a, 0) * n))))
                  < 1e-4);
        last = a->search->coherent_bins;
        dp_correlator_destroy (a);
      }
    DP_CHECK_MSG (last > 5, "compensation buys depth over the capped 5");
  }

  /* The engine finds the rate, either sign, and gains over the capped depth:
     a noise-free burst sweeping at +-1e7 Hz/s with a Doppler of 3 kHz. */
  for (int sign = -1; sign <= 1; sign += 2)
    {
      const double    true_rate = 1.0e7 * sign;
      float _Complex *x         = malloc (3 * reps * nx * sizeof *x);
      DP_REQUIRE (x != NULL);
      _chirp_stream (CODE31, sf, spc, fs, 3 * reps * nx, 3.0e3, true_rate, x);
      dp_correlator_hit_t hit[8];
      float               stat[2];
      for (int comp = 0; comp < 2; comp++)
        {
          dp_correlator_state_t *a = burst_with_rates (
              CODE31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
              0.9, 0, rate, comp ? 5 : 1);
          DP_REQUIRE (a != NULL);
          const size_t nh = dp_correlator_push (a, x, 3 * reps * nx, hit, 8);
          DP_CHECK (nh >= 1);
          stat[comp] = nh ? hit[0].test_stat : 0.0f;
          if (nh)
            {
              DP_CHECK (hit[0].col == 0);
              /* The hypotheses are -2e7, -1e7, 0, 1e7, 2e7: the truth is on
                 one, and it wins. Without hypotheses there is no rate. */
              DP_CHECK (hit[0].doppler_rate_hz_s == (comp ? true_rate : 0.0));
            }
          dp_correlator_destroy (a);
        }
      DP_CHECK_MSG (stat[1] > 1.3f * stat[0],
                    "the compensated statistic beats the capped depth's");
      free (x);
    }

  /* The rate search's pick, as a rule. A dwell whose every statistic is NaN
     (power overflowing float is inf/inf) must still pick hypothesis 0, or the
     search restores the PREVIOUS dwell's winning surface -- a stale hit. The
     end-to-end route to a NaN statistic depends on the compiler's math flags
     (fast-math lowers |z| to an overflowing sqrt; clang's cabsf does not), so
     it is pinned here directly, the same on every build. */
  {
    const float nan = NAN, inf = INFINITY;
    /* Hypothesis 0 takes the first place whatever it reads. */
    DP_CHECK (dp_search_rate_better (0, nan, -1.0f));
    DP_CHECK (dp_search_rate_better (0, nan, nan));
    DP_CHECK (dp_search_rate_better (0, 0.0f, 5.0f));
    DP_CHECK (dp_search_rate_better (0, -inf, inf));
    /* After it, strictly better wins; NaN never displaces, ties keep. */
    DP_CHECK (dp_search_rate_better (1, 2.0f, 1.0f));
    DP_CHECK (!dp_search_rate_better (1, 1.0f, 1.0f));
    DP_CHECK (!dp_search_rate_better (3, 0.5f, 1.0f));
    DP_CHECK (!dp_search_rate_better (1, nan, 1.0f));
    DP_CHECK (!dp_search_rate_better (1, nan, nan));
    DP_CHECK (!dp_search_rate_better (2, 1.0f, nan));
    DP_CHECK (dp_search_rate_better (1, inf, 1.0f));
    DP_CHECK (!dp_search_rate_better (1, inf, inf));
    /* An all-NaN dwell: the search's loop picks 0 and nothing displaces it. */
    {
      const float stats[5] = { nan, nan, nan, nan, nan };
      float       best     = -1.0f;
      size_t      best_h   = 99;
      for (size_t h = 0; h < 5; h++)
        if (dp_search_rate_better (h, stats[h], best))
          {
            best   = stats[h];
            best_h = h;
          }
      DP_CHECK (best_h == 0);
    }
  }

  /* Rate hypotheses do not compose with non-coherent looks: a pinned grid
     with n_noncoh > 1 is refused (the search scores each hypothesis with the
     coherent statistic against a gate the non-coherent path zeroes). */
  {
    dp_correlator_state_t *a = burst_with_rates (CODE31, sf, reps, spc, crate,
                                                 DP_CORRELATOR_CN0_NONE, 0.0,
                                                 1e-3, 0.9, 0, rate, 5);
    dp_correlator_state_t *z = burst_with_rates (CODE31, sf, reps, spc, crate,
                                                 DP_CORRELATOR_CN0_NONE, 0.0,
                                                 1e-3, 0.9, 0, rate, 1);
    DP_REQUIRE (a != NULL && z != NULL);
    DP_CHECK (dp_correlator_configure_search_raw (a, 3, 2, NULL)
              == DP_ERR_INVALID);
    DP_CHECK (dp_correlator_configure_search_raw (a, 3, 1, NULL) == 0);
    DP_CHECK (dp_correlator_configure_search_raw (z, 3, 2, NULL) == 0);
    dp_correlator_destroy (a);
    dp_correlator_destroy (z);
  }

  /* The count refine (and anyone composing the engine) needs for a depth is
     the drift rule inverted, from the engine's own home: an engine built
     with it, and no design point, runs at least that deep. */
  for (size_t depth = 3; depth <= reps; depth++)
    {
      const size_t n
          = dp_correlator_rate_hypotheses_for (f_epoch, rate, depth);
      DP_CHECK (n >= 2 && n <= DP_CORRELATOR_RATE_HYPS_MAX);
      dp_correlator_state_t *a = burst_with_rates (
          CODE31, sf, reps, spc, crate, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9,
          0, rate, n);
      DP_REQUIRE (a != NULL);
      DP_CHECK (a->search->coherent_bins >= depth);
      dp_correlator_destroy (a);
    }
  DP_CHECK (dp_correlator_rate_hypotheses_for (f_epoch, 0.0, 5) == 1);
  /* Non-finite inputs mean no compensation, not a NaN cast to size_t. */
  DP_CHECK (dp_correlator_rate_hypotheses_for (NAN, rate, 5) == 1);
  DP_CHECK (dp_correlator_rate_hypotheses_for (f_epoch, NAN, 5) == 1);
  DP_CHECK (dp_correlator_rate_hypotheses_for (f_epoch, INFINITY, 5) == 1);
  DP_CHECK (dp_correlator_rate_hypotheses_for (0.0, rate, 5) == 1);
  DP_CHECK (dp_correlator_rate_hypothesis (rate, 5, 0) == -rate
            && dp_correlator_rate_hypothesis (rate, 5, 2) == 0.0
            && dp_correlator_rate_hypothesis (rate, 5, 4) == rate
            && dp_correlator_rate_hypothesis (rate, 1, 0) == 0.0);

  /* A block of one or two epochs cannot see a rate: at D = 1 the de-chirp is
     t = 0, at D = 2 it is t = +-T/2, and either way every hypothesis is ONE
     constant phase. An engine sized there (a strong design point makes the
     sizer pick the smallest depth) searches ONE look: it has the gate of an
     engine without hypotheses, not the gate for N looks that are one look,
     and it reports no rate rather than hypothesis 0's -R whatever the
     carrier does (doppler#2221 review: 1240 of 1240 hits at -R for a true
     rate of 0). */
  {
    dp_correlator_state_t *one = burst_with_rates (
        CODE31, sf, reps, spc, crate, 60.0, 0.0, 1e-3, 0.9, 0, rate, 1);
    dp_correlator_state_t *many = burst_with_rates (
        CODE31, sf, reps, spc, crate, 60.0, 0.0, 1e-3, 0.9, 0, rate, 9);
    DP_REQUIRE (one != NULL && many != NULL);
    DP_REQUIRE (many->search->coherent_bins <= 2);
    DP_CHECK (many->search->eta == one->search->eta
              && many->search->pfa_cell == one->search->pfa_cell);
    DP_CHECK (many->search->coherent_bins == one->search->coherent_bins);
    for (int k = -1; k <= 1; k++)
      {
        float _Complex *x = malloc (3 * reps * nx * sizeof *x);
        DP_REQUIRE (x != NULL);
        _chirp_stream (CODE31, sf, spc, fs, 3 * reps * nx, 3.0e3, 1.0e7 * k,
                       x);
        dp_correlator_reset (many);
        dp_correlator_hit_t hit[8];
        const size_t nh = dp_correlator_push (many, x, 3 * reps * nx, hit, 8);
        DP_CHECK (nh >= 1);
        for (size_t i = 0; i < nh; i++)
          DP_CHECK (hit[i].doppler_rate_hz_s == 0.0);
        free (x);
      }
    dp_correlator_destroy (one);
    dp_correlator_destroy (many);
  }

  /* The tiled grid: du past the native span, a block-coherent slow-time
     axis inside each tile (PR 2210). The rate is a property of the block,
     so it is found here too, and a Doppler off the centre tile. A design
     C/N0 asks for the depth (none stays at D = 1, #2230); 45 dB-Hz is below
     what pd = 0.9 needs, so the sizer takes the whole preamble the drift
     bound allows -- the depth the hypotheses lift. */
  {
    const size_t           sf7 = 7, nx7 = sf7 * spc, reps7 = 8;
    const double           span7 = crate / (2.0 * (double)sf7);
    const double           rate7 = 4.0e8;
    dp_correlator_state_t *c1
        = burst_with_rates (CODE7, sf7, reps7, spc, crate, 45.0, 3.5 * span7,
                            1e-3, 0.9, 0, rate7, 1);
    dp_correlator_state_t *a
        = burst_with_rates (CODE7, sf7, reps7, spc, crate, 45.0, 3.5 * span7,
                            1e-3, 0.9, 0, rate7, 5);
    DP_REQUIRE (a != NULL && c1 != NULL);
    DP_CHECK (a->search->window_bins > 1 && c1->search->window_bins > 1);
    DP_CHECK (a->search->coherent_bins > c1->search->coherent_bins);
    for (int sign = -1; sign <= 1; sign += 2)
      {
        float _Complex *x = malloc (4 * reps7 * nx7 * sizeof *x);
        DP_REQUIRE (x != NULL);
        _chirp_stream (CODE7, sf7, spc, crate * (double)spc, 4 * reps7 * nx7,
                       60.0e3 * sign, 2.0e8 * sign, x);
        dp_correlator_reset (a);
        dp_correlator_hit_t hit[8];
        const size_t nh = dp_correlator_push (a, x, 4 * reps7 * nx7, hit, 8);
        DP_CHECK (nh >= 1);
        if (nh)
          DP_CHECK (hit[0].doppler_rate_hz_s == 2.0e8 * sign);
        free (x);
      }
    dp_correlator_destroy (a);
    dp_correlator_destroy (c1);
  }

  /* The blob: the count is a reject key. A blob from an engine with other
     hypotheses (a different search, a different meaning for a surface) is
     refused, not reinterpreted; the same engine round-trips. Two
     hypotheses leave the residual at the whole span, so they land on the
     depth one does: same grid, same size, and only the count tells the
     blobs apart -- the reject key, not the length check. */
  {
    dp_correlator_state_t *a = burst_with_rates (CODE31, sf, reps, spc, crate,
                                                 DP_CORRELATOR_CN0_NONE, 0.0,
                                                 1e-3, 0.9, 0, rate, 2);
    dp_correlator_state_t *b = burst_with_rates (CODE31, sf, reps, spc, crate,
                                                 DP_CORRELATOR_CN0_NONE, 0.0,
                                                 1e-3, 0.9, 0, rate, 1);
    dp_correlator_state_t *c = burst_with_rates (CODE31, sf, reps, spc, crate,
                                                 DP_CORRELATOR_CN0_NONE, 0.0,
                                                 1e-3, 0.9, 0, rate, 2);
    DP_REQUIRE (a != NULL && b != NULL && c != NULL);
    const size_t bytes = dp_correlator_state_bytes (a);
    DP_REQUIRE (dp_correlator_state_bytes (b) == bytes);
    void *blob  = malloc (bytes);
    void *again = malloc (bytes);
    DP_REQUIRE (blob != NULL && again != NULL);
    dp_correlator_get_state (a, blob);
    DP_CHECK (dp_correlator_set_state (b, blob) == DP_ERR_INVALID);
    DP_CHECK (dp_correlator_set_state (c, blob) == DP_OK);
    dp_correlator_get_state (c, again);
    DP_CHECK (memcmp (blob, again, bytes) == 0);
    free (blob);
    free (again);
    dp_correlator_destroy (a);
    dp_correlator_destroy (b);
    dp_correlator_destroy (c);
  }
  return 0;
}

/* The hit's own chip_phase (filled in acq_report_peaks) and the hand-off
 * (dp_correlator_build_handoff) are one helper, so for every real hit they
 * agree to rounding. Checked on a drifted emitter (a Doppler bin off DC,
 * carrier set: the dwell advance is nonzero and must be in both) and
 * uncoupled (carrier 0: no advance, the phase is the inverted lag
 * alone). */
static double
_chip_sep (double a, double b, double sf)
{
  double d = fabs (a - b);
  d        = fmod (d, sf);
  return d > sf / 2.0 ? sf - d : d;
}

static int
_acq_hit_chip_phase_check (void)
{
  const size_t spc = 2, sf = 7, nx = sf * spc;
  const double PI_ = acos (-1.0);
  for (int coupled = 0; coupled < 2; coupled++)
    {
      dp_correlator_state_t *c = dp_correlator_create_continuous (
          CODE7, sf, 1.0e6 * (double)spc, 1.0e6, 0.0, 60.0, 200.0e3, 1e-2, 0.9,
          0, 1, 0.0);
      DP_CHECK (c != NULL);
      if (!c)
        return 0;
      DP_CHECK (coupled ? dp_correlator_set_carrier_freq_hz (c, 2.5e9) == DP_OK
                        : dp_correlator_set_carrier_freq_hz (c, 0.0) == DP_OK);
      const size_t    ndw = 4, per_dwell = c->search->n_noncoh * nx;
      const size_t    n = ndw * per_dwell;
      float _Complex *x = malloc (n * sizeof *x);
      DP_REQUIRE (x != NULL);
      const size_t d = 5; /* code phase of the emitter, in chips*spc */
      for (size_t k = 0; k < n; k++)
        {
          size_t  q    = k % nx;
          size_t  src  = (q + nx - (d % nx)) % nx;
          uint8_t chip = CODE7[(src / spc) % sf];
          double  ph   = 2.0 * PI_ * (double)k / (double)nx;
          x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                         * (float _Complex) (cos (ph) + I * sin (ph));
        }
      dp_correlator_hit_t hits[16];
      size_t              nh = dp_correlator_push (c, x, n, hits, 16);
      free (x);
      DP_CHECK (nh >= 1);
      int off_dc = 0;
      for (size_t h = 0; h < nh; h++)
        {
          dp_correlator_handoff_t ho;
          dp_correlator_build_handoff (c, &hits[h], sf, &ho);
          DP_CHECK_MSG (
              _chip_sep (hits[h].chip_phase, ho.chip_phase, (double)sf) < 1e-9,
              "hit.chip_phase is the hand-off's phase");
          double lag     = (double)sf - (double)hits[h].col / (double)spc;
          double advance = _chip_sep (hits[h].chip_phase, lag, (double)sf);
          if (coupled && hits[h].row != 0)
            {
              off_dc = 1;
              DP_CHECK_MSG (advance > 1e-3,
                            "a drifted hit carries the dwell advance");
            }
          if (!coupled)
            DP_CHECK_MSG (advance < 1e-9,
                          "uncoupled: no advance, the phase is the lag");
        }
      if (coupled)
        DP_CHECK_MSG (off_dc, "the drifted case reached a non-DC Doppler bin");
      dp_correlator_destroy (c);
    }
  return 0;
}

/* The tile path's code-rate ramp over an ODD period (#2815). Every tile's
 * per-epoch row of one block (dp_correlator_block_prompt) must equal a direct
 * double-precision reference built from the block's raw epochs: the
 * epoch's DFT, rolled to the tile, times the engine's template spectrum,
 * times the exact ramp exp(-j 2 pi s j'/N) over numpy's signed bins j'
 * (dp_fftfreq_index), inverted, at the one scale 1/N. A 7-chip code at one
 * sample a chip makes N = 7, whose middle bin j = 3 is +3, not -4. Sabotage:
 * switch acq_ramp's signed branch at n/2 rather than n/2 + n%2 (the old
 * private copy's rule) -> red on the ramped tiles. */
static int
_acq_ramp_odd_period_check (void)
{
  const double           PI_ = acos (-1.0);
  dp_correlator_state_t *c   = dp_correlator_create_continuous (
      CODE7, 7, 1.0e6, 1.0e6, 0.0, 60.0, 200.0e3, 1e-2, 0.9, 0, 8, 0.0);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (c, 2.5e9) == DP_OK);
  const size_t N = c->search->code_bins, D = c->search->coherent_bins,
               W = c->search->window_bins;
  DP_REQUIRE_MSG (N % 2 == 1 && c->search->lag_bins == N,
                  "an odd, unpadded period");
  DP_REQUIRE_MSG (D > 1 && W > 1, "a tiled block, so the ramp runs");
  /* One whole block of noise, so every bin carries energy. */
  float _Complex *x = malloc (D * N * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t rng = 0x2815u;
  for (size_t k = 0; k < D * N; k++)
    x[k] = dp_cgauss (&rng);
  dp_correlator_hit_t hits[4];
  (void)dp_correlator_push (c, x, D * N, hits, 4);
  free (x);
  float _Complex *raw = malloc (D * N * sizeof *raw);
  float _Complex *got = malloc (D * sizeof *got);
  DP_REQUIRE (raw != NULL && got != NULL);
  DP_REQUIRE_MSG (dp_correlator_block_raw (c, raw, D * N) == D * N,
                  "the block is whole");
  double worst = 0.0, scale = 0.0;
  for (size_t r = 0; r < W; r++)
    {
      const long   sr   = dp_fftfreq_index (r, W);
      const size_t roll = (size_t)(((sr % (long)N) + (long)N) % (long)N);
      const double d = (double)sr * c->search->fs / c->search->carrier_freq_hz;
      for (size_t m = 0; m < N; m++)
        {
          DP_REQUIRE (dp_correlator_block_prompt (c, r, m, got, D) == D);
          for (size_t k = 0; k < D; k++)
            {
              const double s    = ((double)k - 0.5 * (double)(D - 1)) * d;
              double _Complex z = 0.0;
              for (size_t j = 0; j < N; j++)
                {
                  const size_t jj   = (j + roll) % N;
                  double _Complex X = 0.0;
                  for (size_t n = 0; n < N; n++)
                    X += (double _Complex)raw[k * N + n]
                         * cexp (-2.0 * PI_ * I * (double)(jj * n % N)
                                 / (double)N);
                  const double jp = (double)dp_fftfreq_index (j, N);
                  z += X * (double _Complex)c->search->ref_spec[j] / (double)N
                       * cexp (-2.0 * PI_ * I * s * jp / (double)N)
                       * cexp (2.0 * PI_ * I * (double)(j * m % N)
                               / (double)N);
                }
              const double e = cabs ((double _Complex)got[k] - z);
              if (e > worst)
                worst = e;
              if (cabs (z) > scale)
                scale = cabs (z);
            }
        }
    }
  DP_CHECK_MSG (scale > 0.0 && worst <= 1e-4 * scale,
                "every tile's ramped row matches the exact signed-bin ramp");
  free (raw);
  free (got);
  dp_correlator_destroy (c);
  return 0;
}

/* ── The map's equivalence (#2752 step 2.2, docs/design/acq-surface.md
 *    §18.4)
 * ────────────────────────────────────────────────────────────────────
 *
 * acq's decided complex surface, cell for cell, against the delay-Doppler
 * map's definition (§18.1) evaluated in double precision by direct DFTs:
 * the oracle today's two paths and the one map that replaces them must
 * both meet. For one block of D epochs x_k (N samples each), tile q of W
 * (signed index s_q, roll s_q mod N) and rate hypothesis h:
 *
 *   P_k[j]   = X_k[(j + roll) mod N] conj(T[j]) ramp_qk[j]
 *   row_k[l] = IDFT_L(pad_L(P_k))[l]
 *   Z[i, l]  = sum_k chirp_h[k] row_k[l] e^{-j 2 pi k i / DI}
 *
 * written to surface row m(q, i) = (s_q DI + i') mod (W DI), i' the signed
 * slow row. X_k and T are the epoch's and the template's N-point DFTs,
 * pad_L splits an even N's Nyquist bin like dp_fft_pad_spectrum, ramp_qk is
 * the exact code-rate ramp exp(-j 2 pi s_k j' / N) over the signed bins j',
 * s_k = (k - (D-1)/2) s_q fs / carrier (a carrier set, D > 1, a tiled
 * engine), and chirp_h is the rate de-chirp at the block's middle.
 *
 * Nothing here is acq's code: the transforms are direct sums, the signed
 * index is written out (eq_signed), the ramp and the de-chirp are their
 * closed forms, and only the engine's template, its grid and its public
 * rate grid (dp_correlator_rate_hypothesis) are read. */

/* The bound's constant, in the map's units (a correlation, scale 1/N):
   |d| <= EQ_C eps_f32 (log2 N + log2 L + log2 DI) sqrt(D) |x|_2 |r|_2 over
   the block x and the template r. Measured over this file's scenes and
   EQ_SEEDS draws each, D = 1 to 150, the worst scene needs 0.050 (at
   D = 1; it falls to 0.025 at D = 150); 0.1 is twice that. The sqrt(D)
   stays: without it the constant a scene needs grows with D, to 0.31 at
   D = 150, because the rounding grows faster than sqrt(D) (between it and
   D: a coherent peak grows as D). */
#define EQ_C 0.1
/* A carrier scene's peak against the reference's, dB either way. The map
   reads the ramp on a grid 4 times finer than the padded slow-time rows
   (§18.1) and loses what that rounding costs: at most 0.086 dB over 33
   tones and three dilations on the prototype (record §18.2), and 0.026 dB
   on this file's carrier scenes on the rounded-ramp scratch engine (record
   §18.5), where a missing or wrongly scaled or signed ramp costs 1.2 dB or
   more. 0.2 dB is 2.3 times the worst. Not a bound derived from the
   grid: a tone between rows reads the slow-time kernel on its slope, where
   the same rounding costs more than on its top. */
#define EQ_PEAK_DB 0.2
#define EQ_SEEDS 8

/* The surface's scale: the map's one scale, 1/N on every path
   (docs/design/acq-surface.md §18.1; before step 2.3 the wideband path's
   inverse was unscaled). */
static double
eq_today_scale (const dp_correlator_state_t *st)
{
  return 1.0 / (double)st->search->code_bins;
}

/* The rate hypotheses the engine runs for a block (acq: none below D = 3). */
static size_t
eq_rate_count (const dp_correlator_state_t *st)
{
  return st->search->coherent_bins > 2 ? st->search->rate_hyps : 1;
}

/* numpy's fftfreq index of bin j of n, written out here rather than read
   from dp_fftfreq_index(), the fold acq's own code uses (#2815 was a
   wrong one): an odd n's middle bin is positive, an even n's is -n/2. */
static long
eq_signed (size_t j, size_t n)
{
  return j <= (n - 1) / 2 ? (long)j : (long)j - (long)n;
}

/* e^{-j 2 pi m / M} for m in [0, M): the direct DFTs' twiddles. */
static double _Complex *
eq_twiddles (size_t M)
{
  double _Complex *w = malloc (M * sizeof *w);
  if (w)
    for (size_t m = 0; m < M; m++)
      w[m] = cexp (-2.0 * M_PI * I * (double)m / (double)M);
  return w;
}

/* The map's definition for engine `st`, block `x` (D * N samples, the
   epochs in stream order) and rate hypothesis `h`, at the map's own scale
   times eq_today_scale(), into `out` (n_surf cells, acq's row-major
   layout). Returns 0, or -1 when an allocation fails. */
static int
eq_map_reference (const dp_correlator_state_t *st, const float _Complex *x,
                  size_t h, double _Complex *out)
{
  const size_t N = st->search->code_bins, L = st->search->lag_bins,
               D  = st->search->coherent_bins;
  const size_t W  = st->search->window_bins > 1 ? st->search->window_bins : 1;
  const size_t DI = D * st->search->interp, rows = W * DI;
  const double scale  = eq_today_scale (st);
  double _Complex *wN = eq_twiddles (N), *wL = eq_twiddles (L),
                  *wS = eq_twiddles (DI);
  double _Complex *T = calloc (N, sizeof *T), *X = calloc (D * N, sizeof *X);
  double _Complex *P     = calloc (L, sizeof *P),
                  *row   = calloc (D * L, sizeof *row);
  double _Complex *chirp = calloc (D, sizeof *chirp);
  int              rc    = -1;
  if (!wN || !wL || !wS || !T || !X || !P || !row || !chirp)
    goto done;
  for (size_t j = 0; j < N; j++)
    {
      double _Complex t = 0.0;
      for (size_t n = 0; n < N; n++)
        t += (double _Complex)st->search->ref[n] * wN[(j * n) % N];
      T[j] = conj (t);
      for (size_t k = 0; k < D; k++)
        {
          double _Complex s = 0.0;
          for (size_t n = 0; n < N; n++)
            s += (double _Complex)x[k * N + n] * wN[(j * n) % N];
          X[k * N + j] = s;
        }
    }
  const size_t R  = eq_rate_count (st);
  const double Te = (double)st->search->sf / st->search->chip_rate;
  for (size_t k = 0; k < D; k++)
    {
      /* The de-chirp in closed form, exp(-j pi a t^2), t from the block's
         middle; only the public rate grid is the engine's. */
      const double a
          = dp_correlator_rate_hypothesis (st->search->doppler_rate, R, h);
      const double t = ((double)k - 0.5 * (double)(D - 1)) * Te;
      chirp[k]       = R > 1 ? cexp (-I * M_PI * a * t * t) : 1.0;
    }
  for (size_t q = 0; q < W; q++)
    {
      const long   sq   = eq_signed (q, W);
      const size_t roll = (size_t)(((sq % (long)N) + (long)N) % (long)N);
      const int    ramp
          = W > 1 && D > 1 && st->search->carrier_freq_hz > 0.0 && sq;
      const double d
          = ramp ? (double)sq * st->search->fs / st->search->carrier_freq_hz
                 : 0;
      for (size_t k = 0; k < D; k++)
        {
          const double s = ((double)k - 0.5 * (double)(D - 1)) * d;
          /* P_k, padded to L the way dp_fft_pad_spectrum pads. */
          for (size_t l = 0; l < L; l++)
            P[l] = 0.0;
          for (size_t j = 0; j < N; j++)
            {
              const long jp     = eq_signed (j, N);
              double _Complex v = X[k * N + (j + roll) % N] * T[j];
              if (ramp)
                v *= cexp (-2.0 * M_PI * I * s * (double)jp / (double)N);
              if (L == N)
                P[j] = v;
              else if (N % 2 == 0 && (size_t)labs (jp) == N / 2)
                {
                  P[N / 2] += 0.5 * v; /* the Nyquist bin, half each side */
                  P[L - N / 2] += 0.5 * v;
                }
              else
                P[jp >= 0 ? (size_t)jp : L - (size_t)(-jp)] = v;
            }
          for (size_t l = 0; l < L; l++)
            {
              double _Complex z = 0.0;
              for (size_t j = 0; j < L; j++)
                z += P[j] * conj (wL[(j * l) % L]);
              row[k * L + l] = z;
            }
        }
      for (size_t i = 0; i < DI; i++)
        {
          const long   m = sq * (long)DI + eq_signed (i, DI);
          const size_t dst
              = (size_t)(((m % (long)rows) + (long)rows) % (long)rows);
          for (size_t l = 0; l < L; l++)
            {
              double _Complex z = 0.0;
              for (size_t k = 0; k < D; k++)
                z += chirp[k] * row[k * L + l] * wS[(k * i) % DI];
              out[dst * L + l] = scale * z;
            }
        }
    }
  rc = 0;
done:
  free (wN);
  free (wL);
  free (wS);
  free (T);
  free (X);
  free (P);
  free (row);
  free (chirp);
  return rc;
}

/* One scene's result: what the test learned over its draws. */
typedef struct
{
  double c_flat;    /* c with the bound's sqrt(D) dropped */
  double c_sqrt;    /* c with it: the bound EQ_C holds */
  double peak_db;   /* 20 log10 |acq peak| / |reference peak| */
  int    same_cell; /* acq's peak cell is the reference's */
  int    hit_ok;    /* the first hit is within one native row of it */
  long   peak_tile; /* the signed tile of the reference's peak */
  size_t rate_h;    /* the rate hypothesis the engine kept */
  double bound;     /* the cell bound's value at c = 1, with sqrt(D) */
} eq_score_t;

/* Push one block of `x` (D * N samples) into a reset engine, read its
   decided complex surface and score it against the reference for the
   hypothesis the engine kept. Returns 0, or -1 when the engine decided no
   coherent surface or an allocation failed. */
static int
eq_score (dp_correlator_state_t *st, const float _Complex *x, eq_score_t *sc,
          float _Complex *keep)
{
  const size_t N = st->search->code_bins, L = st->search->lag_bins,
               D  = st->search->coherent_bins;
  const size_t DI = D * st->search->interp, n = st->search->n_surf, cols = L;
  dp_correlator_reset (st);
  dp_correlator_hit_t hit[4];
  const size_t        nh   = dp_correlator_push (st, x, D * N, hit, 4);
  float _Complex     *got  = malloc (n * sizeof *got);
  double _Complex    *want = malloc (n * sizeof *want);
  if (!got || !want || dp_correlator_surface_complex (st, got, n) != n
      || eq_map_reference (st, x, st->search->rate_best_h, want) != 0)
    {
      free (got);
      free (want);
      return -1;
    }
  double worst = 0.0, xx = 0.0, rr = 0.0;
  size_t ga = 0, wa = 0;
  for (size_t k = 0; k < n; k++)
    {
      const double e = cabs ((double _Complex)got[k] - want[k]);
      if (e > worst)
        worst = e;
      if (cabsf (got[k]) > cabsf (got[ga]))
        ga = k;
      if (cabs (want[k]) > cabs (want[wa]))
        wa = k;
    }
  for (size_t k = 0; k < D * N; k++)
    xx += cabsf (x[k]) * cabsf (x[k]);
  for (size_t k = 0; k < N; k++)
    rr += cabsf (st->search->ref[k]) * cabsf (st->search->ref[k]);
  const double eps = 1.1920928955078125e-07;
  /* In the map's units, a correlation (scale 1/N): today's output is
     eq_today_scale() * N of that, so the bound carries the same factor. */
  const double flat
      = eq_today_scale (st) * (double)N * eps
        * (log2 ((double)N) + log2 ((double)L) + log2 ((double)DI)) * sqrt (xx)
        * sqrt (rr);
  if (keep)
    memcpy (keep, got, n * sizeof *got);
  sc->bound     = flat * sqrt ((double)D);
  sc->c_flat    = worst / flat;
  sc->c_sqrt    = worst / (flat * sqrt ((double)D));
  sc->peak_db   = 20.0 * log10 (cabsf (got[ga]) / cabs (want[wa]));
  sc->same_cell = ga == wa;
  sc->rate_h    = st->search->rate_best_h;
  /* The reference peak's tile: its row is s_q DI + i', i' in
     [-DI/2, DI/2), signed over the W DI rows. */
  const size_t rows = n / cols, wr = wa / cols, wc = wa % cols;
  sc->peak_tile = (long)floor (
      ((double)eq_signed (wr, rows) + 0.5 * (double)DI) / (double)DI);
  /* A hit reports the native row (acq_native_row): an interpolated pick
     reads as row / interp, the strongest native row within its zone, so
     "on the cell" is within one native row (interp surface rows). */
  size_t dr = nh ? (hit[0].row * st->search->interp + rows - wr) % rows : rows;
  if (dr > rows / 2)
    dr = rows - dr;
  sc->hit_ok = nh >= 1 && hit[0].col == wc && dr <= st->search->interp;
  free (got);
  free (want);
  return 0;
}

/* Run the engine's map in one schedule (correlator_map.h), or by its rule
   (-1), and give it the scratch that schedule needs: the test runs every
   scene in both, which compute one function (docs/design/acq-surface.md
   §18.1). Its gate on waking the workers is opened too: these scenes are
   far under it, and a thread count that never fans tests nothing. */
static void
eq_force (dp_correlator_state_t *a, int schedule)
{
  const size_t W = a->search->window_bins > 1 ? a->search->window_bins : 1;
  dp__dd_map_force (a->dd_map, schedule);
  dp__dd_map_fan (a->dd_map, 0.0);
  const size_t wl = dp__dd_map_work_len (a->dd_map, W, eq_rate_count (a));
  free (a->search->map_work);
  a->search->map_work = malloc ((wl ? wl : 1) * sizeof *a->search->map_work);
}

/* The code at `spc` samples a chip, its chip clock dilated by (1 + f/fc)
   when a carrier fc is given (the code Doppler that rides a carrier
   Doppler f), times a carrier at f Hz at the block's middle sweeping at
   `rate` Hz/s (phase 2 pi f t + pi rate (t - tc)^2, tc the middle of the
   `len` samples), plus seeded noise of power 2 sigma^2. */
static float _Complex *
eq_signal (const uint8_t *code, size_t sf, double spc, size_t len, double f,
           double rate, double fs, double fc, double sigma, uint32_t *rng)
{
  float _Complex *x = malloc (len * sizeof *x);
  if (!x)
    return NULL;
  const double dil = fc > 0.0 ? 1.0 + f / fc : 1.0;
  const double tc  = 0.5 * (double)len / fs;
  for (size_t k = 0; k < len; k++)
    {
      const size_t chip = (size_t)floor ((double)k * dil / spc) % sf;
      const double t    = (double)k / fs;
      const double ph = 2.0 * M_PI * f * t + M_PI * rate * (t - tc) * (t - tc);
      x[k] = ((code[chip] & 1u) ? -1.0f : 1.0f) * (float _Complex)cexp (I * ph)
             + (float)sigma * dp_cgauss (rng);
    }
  return x;
}

/* One scene: how its engine is built and the regime it must be in. */
typedef struct
{
  const char *name;
  size_t      N, L, D, Ip, W; /* the grid the scene claims (Ip: interp) */
  long        tile;           /* the signed tile its peak must land in */
  size_t      rate_h;         /* the hypothesis that must win; SIZE_MAX none */
} eq_scene_t;

/* Scene table: every regime the map must cover (§18.4). The engines are
 * small so the direct reference stays cheap, and each scene asserts the
 * grid, the peak's tile and the rate hypothesis it claims, so none can
 * pass in a regime it was not built for. A scene without a carrier is
 * held cell by cell to the bound (EQ_C). A carrier scene is held to its
 * peak (EQ_PEAK_DB) and not its cells, although today's engine meets the
 * cell bound there too: the map rounds the ramp to a grid F times finer
 * (§18.1), and no float bound covers that. Every scene is held to the
 * reference's peak cell and the first hit on it. The constant is printed
 * with and without the bound's sqrt(D), so the D dependence stays in view.
 * The carrier scenes run D = 16 on both signs of tile, so a ramp that is
 * missing, scaled, or built from an unsigned or absolute tile index costs
 * decibels; the rate scenes carry a chirp at a grid rate of either sign.
 * Sabotage (correlator_core.c, one at a time; record §18.5): the ramp's sign,
 * no ramp, the ramp 1.5 times too long, the ramp's tile index unsigned or
 * absolute, the de-chirp conjugated, the slow-time pad misplaced, the slow
 * row read unsigned in acq_block_row -> red. */
static int
_acq_map_equivalence_check (void)
{
  const double span31 = 1.0e6 / (2.0 * 31.0), span7 = 1.0e6 / (2.0 * 7.0);
  enum
  {
    NS = 13
  };
  uint32_t rng     = 0x2752u;
  double   worst_c = 0.0, worst_db = 0.0;
  size_t   ns = 0;

  for (size_t s = 0; s < NS; s++)
    {
      dp_correlator_state_t *a  = NULL;
      eq_scene_t             sc = { 0 };
      double                 f = 0.0, rate = 0.0, fc = 0.0, spc = 2.0;
      const uint8_t         *code   = CODE31;
      size_t                 sf     = 31;
      size_t                 pin_db = 0;
      sc.rate_h                     = SIZE_MAX;
      switch (s)
        {
        case 0: /* narrow, D = 1 */
        case 1: /* narrow, D = 4: the slow-time pad */
          sc = (eq_scene_t){ s == 0 ? "narrow D=1" : "narrow D=4",
                             62,
                             62,
                             s == 0 ? 1 : 4,
                             s == 0 ? 1 : 2,
                             1,
                             0,
                             SIZE_MAX };
          a = burst_from_code (CODE31, 31, 16, 2, 1.0e6,
                               DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0);
          pin_db = sc.D;
          f      = 0.3 * span31;
          break;
        case 2: /* narrow, rate hypotheses: a chirp at the grid's +span */
          sc   = (eq_scene_t){ "narrow rates", 62, 62, 7, 2, 1, 0, 2 };
          a    = burst_with_rates (CODE31, 31, 16, 2, 1.0e6,
                                   DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0,
                                   2.0e7, 3);
          f    = 0.2 * span31;
          rate = 2.0e7;
          break;
        case 3: /* wideband, D = 1 */
          sc = (eq_scene_t){ "tiles D=1", 62, 62, 1, 1, 5, 1, SIZE_MAX };
          a = burst_from_code (CODE31, 31, 8, 2, 1.0e6, DP_CORRELATOR_CN0_NONE,
                               3.5 * span31, 1e-3, 0.9, 0, 0.0);
          f = 1.9 * span31;
          break;
        case 4: /* wideband, D > 1: a tone in a side tile, the hop's case */
          sc = (eq_scene_t){ "tiles D>1 side", 14, 14, 5, 2, 5, -1, SIZE_MAX };
          code = CODE7, sf = 7;
          a = burst_from_code (CODE7, 7, 8, 2, 1.0e6, 60.0, 3.5 * span7, 1e-3,
                               0.9, 0, 0.0);
          f = -2.4 * span7;
          break;
        case 5: /* wideband, padded lag axis (124 -> 128), D > 1 */
          sc  = (eq_scene_t){ "tiles padded", 124, 128, 4, 2, 5, 1, SIZE_MAX };
          a   = dp_correlator_create_continuous (CODE31, 31, 4.0e6, 1.0e6, 0.0,
                                                 75.0, 3.5 * span31, 1e-3, 0.9,
                                                 0, 8, 0.0);
          spc = 4.0;
          f   = 2.2 * span31;
          break;
        case 6: /* wideband, rate hypotheses: a chirp at the grid's -span */
          sc   = (eq_scene_t){ "tiles rates", 14, 14, 5, 2, 5, 1, 0 };
          code = CODE7, sf = 7;
          a    = burst_with_rates (CODE7, 7, 16, 2, 1.0e6, 60.0, 3.5 * span7,
                                   1e-3, 0.9, 0, 4.0e8, 3);
          f    = 1.7 * span7;
          rate = -4.0e8;
          break;
        case 7: /* a carrier, even period (124, padded), a positive tile */
        case 8: /* the same, a negative tile */
          sc  = (eq_scene_t){ s == 7 ? "carrier even+" : "carrier even-",
                              124,
                              128,
                              16,
                              2,
                              5,
                              s == 7 ? 1 : -1,
                              SIZE_MAX };
          a   = dp_correlator_create_continuous (CODE31, 31, 4.0e6, 1.0e6, 0.0,
                                                 75.0, 3.5 * span31, 1e-3, 0.9,
                                                 0, 31, 0.0);
          spc = 4.0, fc = 1.0e7;
          f = (s == 7 ? 2.2 : -2.2) * span31;
          break;
        case 9: /* a carrier, odd period (#2815: N = 31, read on 32 lags) */
          sc  = (eq_scene_t){ "carrier odd", 31, 32, 16, 2, 7, 2, SIZE_MAX };
          spc = 1.0, fc = 5.0e6;
          a = dp_correlator_create_continuous (CODE31, 31, 1.0e6, 1.0e6, 0.0,
                                               75.0, 3.5 * span31 * 2.0, 1e-3,
                                               0.9, 0, 31, 0.0);
          f = 4.2 * span31;
          break;
        case 10: /* narrow, deep: D = 32 */
          sc = (eq_scene_t){ "narrow D=32", 62, 62, 32, 2, 1, 0, SIZE_MAX };
          a = burst_from_code (CODE31, 31, 32, 2, 1.0e6,
                               DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0);
          pin_db = 32;
          f      = 0.3 * span31;
          break;
        case 11: /* wideband, deep: D = 16 tiles */
          sc = (eq_scene_t){ "tiles D=16", 62, 64, 16, 2, 5, -1, SIZE_MAX };
          a  = dp_correlator_create_continuous (CODE31, 31, 2.0e6, 1.0e6, 0.0,
                                                75.0, 3.5 * span31, 1e-3, 0.9,
                                                0, 31, 0.0);
          f  = -1.3 * span31;
          break;
        case 12: /* narrow, the depth acq runs at: D = 150 */
          sc = (eq_scene_t){ "narrow D=150", 62, 62, 150, 2, 1, 0, SIZE_MAX };
          a = burst_from_code (CODE31, 31, 150, 2, 1.0e6,
                               DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0);
          pin_db = 150;
          f      = 0.3 * span31;
          break;
        default:
          DP_REQUIRE_MSG (0, "a scene without a case");
        }
      DP_REQUIRE_MSG (a != NULL, sc.name);
      if (pin_db)
        DP_REQUIRE (dp_correlator_configure_search_raw (a, pin_db, 1, NULL)
                    == 0);
      DP_REQUIRE_MSG (a->search->n_noncoh == 1,
                      "a coherent dwell, so a surface");
      if (fc > 0.0)
        DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, fc) == DP_OK);
      /* The regime the scene claims; the oracle reads this grid. */
      const size_t W = a->search->window_bins > 1 ? a->search->window_bins : 1;
      DP_REQUIRE_MSG (a->search->code_bins == sc.N
                          && a->search->lag_bins == sc.L
                          && a->search->coherent_bins == sc.D
                          && a->search->interp == sc.Ip && W == sc.W,
                      sc.name);
      DP_REQUIRE_MSG (sc.rate_h == SIZE_MAX || eq_rate_count (a) > 1, sc.name);
      DP_REQUIRE_MSG (fc == 0.0 || (sc.D > 1 && sc.W > 1 && sc.tile != 0),
                      "a carrier scene runs the ramp");

      /* EQ_SEEDS draws of the noise per scene; the scene keeps its worst. */
      const size_t len = a->search->coherent_bins * a->search->code_bins;
      eq_score_t   r   = { 0 };
      r.same_cell = r.hit_ok = 1;
      /* Each draw runs in both of the map's schedules: each is held to
         the scene's tolerances against the reference, and the two to
         each other at the cell bound, carrier scenes included -- they
         compute one function, the rounded ramp and all (§18.1). */
      float _Complex *both[2];
      both[0]      = malloc (a->search->n_surf * sizeof *both[0]);
      both[1]      = malloc (a->search->n_surf * sizeof *both[1]);
      double sch_c = 0.0; /* the schedules against each other */
      DP_REQUIRE (both[0] && both[1]);
      for (size_t seed = 0; seed < EQ_SEEDS; seed++)
        {
          float _Complex *x = eq_signal (code, sf, spc, len, f, rate,
                                         a->search->fs, fc, 0.2, &rng);
          DP_REQUIRE (x != NULL);
          double bound = 0.0;
          for (int sch = DP__DD_SLOW_FIRST; sch <= DP__DD_ROWS_FIRST; sch++)
            {
              eq_score_t one = { 0 };
              eq_force (a, sch);
              DP_REQUIRE_MSG (eq_score (a, x, &one, both[sch]) == 0, sc.name);
              bound     = one.bound;
              r.c_flat  = fmax (r.c_flat, one.c_flat);
              r.c_sqrt  = fmax (r.c_sqrt, one.c_sqrt);
              r.peak_db = fabs (one.peak_db) > fabs (r.peak_db) ? one.peak_db
                                                                : r.peak_db;
              r.same_cell &= one.same_cell;
              r.hit_ok &= one.hit_ok;
              DP_CHECK_MSG (one.peak_tile == sc.tile, sc.name);
              DP_CHECK_MSG (sc.rate_h == SIZE_MAX || one.rate_h == sc.rate_h,
                            sc.name);
            }
          double d = 0.0;
          for (size_t k = 0; k < a->search->n_surf; k++)
            d = fmax (d, cabsf (both[0][k] - both[1][k]));
          sch_c = fmax (sch_c, d / bound);
          free (x);
        }
      eq_force (a, -1);
      free (both[0]);
      free (both[1]);
      DP_CHECK_MSG (sch_c <= EQ_C, "the two schedules are one map");
      printf ("  map equivalence %-14s N=%3zu L=%3zu D=%3zu I=%zu W=%zu "
              "tile=%+ld R=%zu: c=%.3f (with sqrt(D): %.3f), peak %+.4f "
              "dB, schedules apart c=%.3f%s%s\n",
              sc.name, sc.N, sc.L, sc.D, sc.Ip, sc.W, sc.tile,
              eq_rate_count (a), r.c_flat, r.c_sqrt, r.peak_db, sch_c,
              r.same_cell ? "" : " MOVED", r.hit_ok ? "" : " HIT-OFF");
      DP_CHECK_MSG (r.same_cell, sc.name);
      DP_CHECK_MSG (r.hit_ok, sc.name);
      if (fc == 0.0)
        {
          DP_CHECK_MSG (r.c_sqrt <= EQ_C, sc.name);
          worst_c = fmax (worst_c, r.c_sqrt);
        }
      else
        {
          DP_CHECK_MSG (fabs (r.peak_db) <= EQ_PEAK_DB, sc.name);
          worst_db = fmax (worst_db, fabs (r.peak_db));
        }
      dp_correlator_destroy (a);
      ns++;
    }
  printf ("  map equivalence: %zu scenes, worst c %.3f (EQ_C %.2f), worst "
          "carrier peak %.4f dB (EQ_PEAK_DB %.2f)\n",
          ns, worst_c, (double)EQ_C, worst_db, (double)EQ_PEAK_DB);
  return 0;
}

/* The wideband grid's real contract is COVERAGE, not bin count: every
 * Doppler in [-du, +du] must have a hypothesis within half a bin, and
 * the search and dp_correlator_build_handoff() must agree on which one.
 *
 * This is the regression test for the bug that motivated
 * dp_fftfreq_index(). The two used to carry separate fold formulas that
 * disagreed at exactly one index -- bin == window_bins/2, reachable only
 * for an EVEN window_bins. The search read that row as +n/2 and the
 * handoff as -n/2, so a true Doppler landing there was reported with the
 * wrong sign and a full-span magnitude error (at the specification's
 * geometry, docs/design/async-dsss-receiver.md §1: +50 kHz truth -> -51 kHz
 * estimate, 101 kHz off, while the receiver still reported tracking == 1).
 *
 * Asserting bin counts would not have caught it; asserting coverage
 * does. */
static int
_acq_wideband_coverage_check (void)
{

  /* The specification's geometry (docs/design/async-dsss-receiver.md §1)
     -- span 1500 Hz, doppler_res_hz 3000 Hz, and a +/-50 kHz uncertainty
     whose maximum is exactly where the bug lived. */
  const size_t sf = 1023, spc = 2;
  const double crate = 3.069e6, du = 50000.0;
  uint8_t     *code = malloc (sf);
  DP_CHECK (code != NULL);
  if (!code)
    return 0;
  for (size_t i = 0; i < sf; i++)
    code[i] = (uint8_t)(i & 1u);

  dp_correlator_state_t *w = dp_correlator_create_continuous (
      code, sf, crate * (double)spc, crate, 2700.0, 44.31, du, 1e-3, 0.9, 0, 1,
      0.0);
  DP_CHECK (w != NULL);
  if (!w)
    {
      free (code);
      return 0;
    }

  /* Odd, so the fold is symmetric and no ambiguous n/2 index exists. */
  DP_CHECK (w->search->window_bins % 2 == 1);

  const double res  = w->search->doppler_res_hz;
  const long   kmax = (long)(w->search->window_bins / 2);

  /* Reach must cover the requested uncertainty on BOTH sides. The old
     sizing reached [-48000, +51000] for this config -- symmetric on
     paper, short by 2 kHz at -50 kHz in practice. */
  DP_CHECK ((double)kmax * res >= du - 0.5 * res);

  /* Every bin round-trips: the search's row->signed mapping and the
     handoff's bin->signed mapping are now the same function, so this
     holds by construction -- the assertion documents the invariant and
     fails loudly if either side ever grows a private copy again. */
  for (size_t b = 0; b < w->search->window_bins; b++)
    {
      long k = dp_fftfreq_index (b, w->search->window_bins);
      DP_CHECK (k >= -kmax && k <= kmax);
      dp_correlator_hit_t     hit = { .row = b, .col = 0 };
      dp_correlator_handoff_t ho;
      dp_correlator_build_handoff (w, &hit, sf, &ho);
      DP_CHECK (fabs (ho.doppler_hz_est - (double)k * res) < 1e-6);

      /* doppler#1254: with the carrier given, the phase is advanced by
         the chip drift over half the dwell -- a positive Doppler (fast
         chip clock) advances it, a negative one retards it, and the fold
         stays in [0, sf). Without the carrier, the phase is the raw
         peak's. */
      dp_correlator_handoff_t hc;
      DP_CHECK (dp_correlator_set_carrier_freq_hz (w, 2.5e9) == DP_OK);
      dp_correlator_build_handoff (w, &hit, sf, &hc);
      DP_CHECK (dp_correlator_set_carrier_freq_hz (w, 0.0) == DP_OK);
      double expect = (double)k * res / 2.5e9 * 0.5
                      * (double)w->search->n_noncoh
                      * (double)w->search->coherent_bins * (double)sf;
      double got    = hc.chip_phase - ho.chip_phase;
      if (got > (double)sf / 2.0)
        got -= (double)sf;
      if (got < -(double)sf / 2.0)
        got += (double)sf;
      DP_CHECK (fabs (got - expect) < 1e-9);
      DP_CHECK (hc.chip_phase >= 0.0 && hc.chip_phase < (double)sf);
    }

  /* Coverage sweep: every true Doppler across the band has a hypothesis
     within half a bin. */
  for (double truth = -du; truth <= du + 1.0; truth += res / 4.0)
    {
      double best = 1e300;
      for (size_t b = 0; b < w->search->window_bins; b++)
        {
          double hz
              = (double)dp_fftfreq_index (b, w->search->window_bins) * res;
          double e = fabs (hz - truth);
          if (e < best)
            best = e;
        }
      DP_CHECK (best <= 0.5 * res + 1e-6);
    }

  dp_correlator_destroy (w);
  free (code);
  return 0;
}

/* dp_correlator_create_continuous: ALWAYS window-tiles, even when
 * doppler_uncertainty is narrower than one native span -- unlike
 * dp_correlator_create_burst's wideband fallback (only gated on du > span),
 * this is unconditional and never attempts coherent multi-epoch
 * combining at all (coherent_bins pinned to 1 regardless of du). This is
 * the one behavior with zero prior coverage (today's wideband path used
 * to be exercised only via du > span). */
static int
_acq_continuous_check (void)
{
  const size_t spc      = 4;
  const double crate    = 1.0e6;
  const double sf       = 31.0;
  const double span     = crate / (2.0 * sf);
  const double sym_rate = 2700.0;
  const double cn0_dbhz = 55.0;

  /* du == 0 (no uncertainty prior at all): still window-tiled at
   * window_bins == 1 -- native span, single window -- never a coherent
   * axis. */
  dp_correlator_state_t *narrow = dp_correlator_create_continuous (
      CODE31, 31, crate * (double)spc, crate, sym_rate, cn0_dbhz, 0.0, 1e-3,
      0.9, 0, 1, 0.0);
  DP_CHECK (narrow != NULL);
  if (narrow)
    {
      DP_CHECK (narrow->search->coherent_bins == 1);
      DP_CHECK (narrow->search->window_bins == 1);
      dp_correlator_destroy (narrow);
    }

  /* 0 < du <= span: still window-tiled (window_bins == 1, same as above)
   * -- the point being it's the SAME mechanism/formula as the du > span
   * case below, not a different code path. */
  dp_correlator_state_t *within = dp_correlator_create_continuous (
      CODE31, 31, crate * (double)spc, crate, sym_rate, cn0_dbhz, 0.5 * span,
      1e-3, 0.9, 0, 1, 0.0);
  DP_CHECK (within != NULL);
  if (within)
    {
      DP_CHECK (within->search->coherent_bins == 1);
      DP_CHECK (within->search->window_bins == 1);
      dp_correlator_destroy (within);
    }

  /* du > span: window_bins tiles the uncertainty, exactly like
   * dp_correlator_create_burst's wideband fallback -- coherent_bins stays
   * pinned at 1 either way. */
  dp_correlator_state_t *wide = dp_correlator_create_continuous (
      CODE31, 31, crate * (double)spc, crate, sym_rate, cn0_dbhz, 3.5 * span,
      1e-3, 0.9, 0, 1, 0.0);
  DP_CHECK (wide != NULL);
  if (wide)
    {
      DP_CHECK (wide->search->coherent_bins == 1);
      DP_CHECK (wide->search->window_bins == 5); /* covers +/-3.5*span, odd */
      DP_CHECK (wide->search->window_bins % 2 == 1);
      DP_CHECK (wide->search->symbol_rate == sym_rate);
      DP_CHECK (
          fabs (wide->search->epochs_per_symbol - (crate / sf) / sym_rate)
          < 1e-6);
      dp_correlator_destroy (wide);
    }

  return 0;
}

/* The surface sink of the observability section below: counts the calls
   and keeps the last surface's shape and maximum. */
typedef struct
{
  size_t calls, rows, cols;
  float  last_max;
} acq_obs_sink_t;

static void
acq_obs_sink (void *ctx, const float *s, size_t rows, size_t cols, uint64_t at)
{
  acq_obs_sink_t *c = (acq_obs_sink_t *)ctx;
  (void)at;
  c->calls++;
  c->rows = rows;
  c->cols = cols;
  float m = s[0];
  for (size_t k = 1; k < rows * cols; k++)
    if (s[k] > m)
      m = s[k];
  c->last_max = m;
}

/* ── the template constructor (doppler#1470 phase 2)
 * ───────────────────── Any repeated complex preamble, not only a code.
 * Each claim is checked against something the constructor did not
 * compute: the analytic chip shape, a closed form, an unscaled twin, or
 * where the signal was put. */

/* |sin(pi d) / (n sin(pi d / n))|: the autocorrelation of any sequence
   whose power spectrum is FLAT, at fractional lag d -- a Zadoff-Chu
   sequence is one, so this is its delay straddle in closed form. */
static double
_dirichlet (double d, size_t n)
{
  return fabs (sin (M_PI * d) / ((double)n * sin (M_PI * d / (double)n)));
}

/* x[i] = amp * t[(i - delay) mod n] * e^{j 2 pi f i}, `len` samples. */
static void
_tile (float _Complex *x, size_t len, const float _Complex *t, size_t n,
       size_t delay, double f, float amp)
{
  for (size_t i = 0; i < len; i++)
    x[i] = amp * t[(i + n - delay % n) % n]
           * (float _Complex)cexp (I * 2.0 * M_PI * f * (double)i);
}

static int
_acq_template_check (void)
{
  const double fs   = 1.0e6;
  const size_t reps = 8;

  /* Rejects: no template, no samples, no energy, a non-finite sample,
     and (through the shared builder) no sample rate. */
  {
    float _Complex z[4]    = { 0 };
    float _Complex nan4[4] = { 1, 1, NAN, 1 };
    float _Complex inf4[4] = { 1, 1, INFINITY, 1 };
    DP_CHECK (dp_correlator_create_burst (NULL, 4, reps, fs,
                                          DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
                                          0.9, 0, 0.0, 1)
              == NULL);
    DP_CHECK (dp_correlator_create_burst (z, 0, reps, fs,
                                          DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
                                          0.9, 0, 0.0, 1)
              == NULL);
    DP_CHECK (dp_correlator_create_burst (z, 4, reps, fs,
                                          DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
                                          0.9, 0, 0.0, 1)
              == NULL);
    DP_CHECK (dp_correlator_create_burst (nan4, 4, reps, fs,
                                          DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
                                          0.9, 0, 0.0, 1)
              == NULL);
    DP_CHECK (dp_correlator_create_burst (inf4, 4, reps, fs,
                                          DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
                                          0.9, 0, 0.0, 1)
              == NULL);
    z[0] = 1.0f;
    DP_CHECK (dp_correlator_create_burst (z, 4, reps, 0.0,
                                          DP_CORRELATOR_CN0_NONE, 0.0, 1e-3,
                                          0.9, 0, 0.0, 1)
              == NULL);
  }

  /* A code's peak zone lands at one chip: a 31-chip code held 4 samples
     a chip has its autocorrelation floor from lag spc on, which is what
     an ideal rectangular pulse's triangle puts there too -- the zone is
     the one term of the shape the two models agree on. 31 chips, not
     CODE7: a 7-chip code's floor (1/7) already equals its sampled
     triangle at lag 3, so its first null is honestly 3 (see
     acq_shape_of_template). */
  {
    const size_t           spc = 4;
    dp_correlator_state_t *cp
        = burst_from_code (CODE31, 31, reps, spc, fs / 4.0,
                           DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0);
    DP_REQUIRE (cp != NULL);
    DP_CHECK (cp->search->shape.zone == spc);
    dp_correlator_destroy (cp);
  }

  /* Zadoff-Chu: a flat spectrum, so a perfect autocorrelation (null at
     the first lag) and a Dirichlet straddle, in closed form. */
  {
    enum
    {
      N = 127
    };
    float _Complex zc[N];
    DP_CHECK (dp_wfm_zadoff_chu (5, N, zc, N, NULL) == N);
    dp_correlator_state_t *a = dp_correlator_create_burst (
        zc, N, reps, fs, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0, 1);
    DP_REQUIRE (a != NULL);
    DP_CHECK (a->search->shape.zone == 1);
    const int nk   = DP_CORRELATOR_DELAY_LOSS_NODES;
    double    mean = 0.0;
    for (int k = 0; k < nk; k++)
      {
        double d = 0.5 * ((double)k + 0.5) / (double)nk;
        DP_CHECK_NEAR (a->search->shape.delay_loss[k], _dirichlet (d, N),
                       1e-6);
      }
    /* the mean, by an independent quadrature (fine midpoint) */
    for (int i = 0; i < 4000; i++)
      mean += _dirichlet (0.5 * ((double)i + 0.5) / 4000.0, N) / 4000.0;
    DP_CHECK_NEAR (a->search->shape.delay_loss_mean, mean, 1e-6);
    dp_correlator_destroy (a);
  }

  /* The same for an EVEN length, whose Nyquist bin belongs to both
     halves of the spectrum and contributes only cos(pi d): the
     band-limited kernel is then |sin(pi d) cot(pi d / n)| / n, not the
     odd Dirichlet. An even Zadoff-Chu is flat-spectrum too. */
  {
    enum
    {
      N = 128
    };
    float _Complex zc[N];
    DP_CHECK (dp_wfm_zadoff_chu (3, N, zc, N, NULL) == N);
    dp_correlator_state_t *a = dp_correlator_create_burst (
        zc, N, reps, fs, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 0.0, 1);
    DP_REQUIRE (a != NULL);
    DP_CHECK (a->search->shape.zone == 1);
    for (int k = 0; k < DP_CORRELATOR_DELAY_LOSS_NODES; k++)
      {
        double d
            = 0.5 * ((double)k + 0.5) / (double)DP_CORRELATOR_DELAY_LOSS_NODES;
        double want = fabs (sin (M_PI * d) / tan (M_PI * d / N)) / N;
        DP_CHECK_NEAR (a->search->shape.delay_loss[k], want, 1e-6);
      }
    dp_correlator_destroy (a);
  }

  /* Amplitude is not shape: the template x 7 is the same engine -- the
     same grid and thresholds exactly, and the same prediction and
     detections to float rounding (t*g and 7t*g' round differently in the
     last bit, so bit-equality is not the claim). */
  {
    enum
    {
      N = 64
    };
    float _Complex c[N], c7[N], x[N * 30];
    for (size_t k = 0; k < N; k++)
      {
        c[k]  = (float _Complex)cexp (I * M_PI * (double)(k * k) / (double)N);
        c7[k] = 7.0f * c[k];
      }
    dp_correlator_state_t *a = dp_correlator_create_burst (
        c, N, reps, fs, 45.0, 0.0, 1e-3, 0.9, 0, 0.0, 1);
    dp_correlator_state_t *b = dp_correlator_create_burst (
        c7, N, reps, fs, 45.0, 0.0, 1e-3, 0.9, 0, 0.0, 1);
    DP_REQUIRE (a != NULL && b != NULL);
    DP_CHECK (a->search->coherent_bins == b->search->coherent_bins);
    DP_CHECK (a->threshold == b->threshold
              && a->search->eta == b->search->eta);
    DP_CHECK_NEAR (a->search->pd_predicted, b->search->pd_predicted, 1e-6);
    DP_CHECK_NEAR (a->search->straddle_loss, b->search->straddle_loss, 1e-6);
    _tile (x, N * 30, c, N, 23, 0.0, 1.0f);
    dp_correlator_hit_t ha[16], hb[16];
    size_t              na = dp_correlator_push (a, x, N * 30, ha, 16);
    size_t              nb = dp_correlator_push (b, x, N * 30, hb, 16);
    DP_CHECK (na > 0 && na == nb);
    for (size_t i = 0; i < na && i < nb; i++)
      {
        DP_CHECK (ha[i].col == hb[i].col);
        DP_CHECK_NEAR (ha[i].test_stat, hb[i].test_stat,
                       1e-5 * ha[i].test_stat);
        DP_CHECK_NEAR (ha[i].cn0_dbhz_est, hb[i].cn0_dbhz_est, 1e-4);
        /* the one output unit-RMS scaling decides: the raw peak is in
           the SIGNAL's units, not the template's (x 7 here without it)
         */
        DP_CHECK_NEAR (ha[i].peak_mag, hb[i].peak_mag, 1e-5 * ha[i].peak_mag);
      }
    DP_CHECK (na > 0 && ha[0].col == 23 && ha[0].row == 0);
    dp_correlator_destroy (a);
    dp_correlator_destroy (b);
  }

  /* Found where it was put, on three kinds of preamble. No design C/N0,
     so the whole preamble is one coherent look (coherent_bins = reps)
     and a Doppler of `bin` slow-time bins is `bin / (n * reps)`
     cycles/sample. Doppler is tested on random-phase QPSK, whose
     ambiguity is a thumbtack; a chirp and a Zadoff-Chu sequence couple
     delay to Doppler by design, so they are held at zero Doppler here.
   */
  {
    enum
    {
      N = 96
    };
    float _Complex q[N], ch[N], shaped[N], x[N * 30];
    uint32_t st = 1471u;
    for (size_t k = 0; k < N; k++)
      {
        q[k]  = (float _Complex)cexp (I * M_PI / 2.0
                                      * (double)(dp_xs32 (&st) >> 30));
        ch[k] = (float _Complex)cexp (I * M_PI * (double)(k * k) / (double)N);
      }
    /* shaped QPSK: the QPSK above, periodically low-passed by a 5-tap
       window, so its envelope varies */
    const double w[5] = { 0.1, 0.25, 0.3, 0.25, 0.1 };
    for (size_t k = 0; k < N; k++)
      {
        float _Complex acc = 0;
        for (int j = 0; j < 5; j++)
          acc += (float)w[j] * q[(k + N + (size_t)j - 2) % N];
        shaped[k] = acc;
      }
    struct
    {
      const float _Complex *t;
      size_t                delay;
      long                  bin;
    } cases[4]
        = { { q, 41, 0 }, { q, 7, 3 }, { ch, 55, 0 }, { shaped, 90, 0 } };
    for (int c = 0; c < 4; c++)
      {
        dp_correlator_state_t *a = dp_correlator_create_burst (
            cases[c].t, N, reps, fs, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0,
            0.0, 1);
        DP_REQUIRE (a != NULL);
        DP_CHECK (a->search->coherent_bins == reps);
        double f = (double)cases[c].bin / (double)(N * reps);
        _tile (x, N * 30, cases[c].t, N, cases[c].delay, f, 1.0f);
        dp_correlator_hit_t h[16];
        size_t              nh = dp_correlator_push (a, x, N * 30, h, 16);
        DP_CHECK (nh > 0);
        if (nh > 0)
          {
            DP_CHECK (h[0].col == cases[c].delay);
            DP_CHECK (h[0].row == (size_t)cases[c].bin);
          }
        dp_correlator_destroy (a);
      }
  }
  return 0;
}

/* A burst engine is judged on the BURST (doppler#1498): its dwells are
 * aligned to the stream, so a preamble of R repetitions at a uniform
 * offset spans about R/D of them, whole or partial, and is detected when
 * any one is. pd_burst is that Pd; pd_predicted stays ONE aligned dwell.
 *
 * Two facts hold by construction, at every C/N0, and are what this pins:
 * while D <= (R + 1)/2 every alignment holds a whole dwell, so the burst
 * can only add (pd_burst >= pd_predicted); at D = R almost no alignment
 * does, so it must lose (pd_burst < pd_predicted). Then the sizer's
 * three branches, on Zadoff-Chu 127 at R = 8 and fs = 1 (C/N0 is the
 * per-sample SNR): a design point it meets picks the smallest D whose
 * BURST Pd meets pd (-9 dB: D = 3); one it cannot meet takes the depth
 * with the most burst Pd, not the deepest (-13 dB: D = 5, not 8); one no
 * depth gives the signal anything integrates the whole preamble, as no
 * design C/N0 does
 * (-30 dB: D = 8). Zadoff-Chu, not a code: its correlation is clean, so
 * the sizer's branches are not confounded with a code's sidelobes
 * filling the CFAR reference (doppler#1501) -- the 31-chip code this
 * used first needs D = R at every design point for that reason. The
 * Monte-Carlo evidence that the number itself is right is
 * native/validation/capture_dwell_pd.c. */
static int
_acq_burst_pd_check (void)
{
  const size_t n = 127, reps = 8;
  static float _Complex zc[127];
  DP_CHECK (dp_wfm_zadoff_chu (5, n, zc, n, NULL) == n);

  /* Pinned at every depth: the by-construction ordering. */
  {
    dp_correlator_state_t *a = dp_correlator_create_burst (
        zc, n, reps, 1.0, -13.0, 0.0, 1e-3, 0.9, 0, 0.0, 1);
    DP_REQUIRE (a != NULL);
    for (size_t d = 1; d <= reps; d++)
      {
        DP_REQUIRE (dp_correlator_configure_search_raw (a, d, 1, NULL) == 0);
        DP_CHECK (!isnan (a->search->pd_burst));
        if (2 * d <= reps + 1)
          DP_CHECK (a->search->pd_burst >= a->search->pd_predicted);
      }
    DP_CHECK (a->search->pd_burst < a->search->pd_predicted); /* d == reps */
    /* underpowered reads the burst, at a depth where the two differ. */
    DP_REQUIRE (dp_correlator_configure_search_raw (a, 6, 1, NULL) == 0);
    DP_CHECK (a->search->underpowered == (a->search->pd_burst < 0.9));
    /* Non-coherent looks on a burst have no alignment model. */
    DP_REQUIRE (dp_correlator_configure_search_raw (a, 2, 2, NULL) == 0);
    DP_CHECK (isnan (a->search->pd_burst) && !isnan (a->search->pd_predicted));
    dp_correlator_destroy (a);
  }

  /* The sizer, at each of its three branches. */
  {
    const double cn0[3]   = { -9.0, -13.0, -30.0 };
    const size_t depth[3] = { 3, 5, reps };
    const int    under[3] = { 0, 1, 1 };
    for (int k = 0; k < 3; k++)
      {
        dp_correlator_state_t *a = dp_correlator_create_burst (
            zc, n, reps, 1.0, cn0[k], 0.0, 1e-3, 0.9, 0, 0.0, 1);
        DP_REQUIRE (a != NULL);
        DP_CHECK (a->search->coherent_bins == depth[k]);
        DP_CHECK (a->search->underpowered == under[k]);
        DP_CHECK (a->search->underpowered == (a->search->pd_burst < 0.9));
        dp_correlator_destroy (a);
      }
  }

  /* A continuous engine has no burst to align -- checked where it runs
     ONE coherent look, since non-coherent looks are NAN for their own
     reason and would pass this vacuously (a first version did, at 50
     dB-Hz). */
  {
    dp_correlator_state_t *c = dp_correlator_create_continuous (
        CODE7, 7, 2.0 * 1.0e6, 1.0e6, 0.0, 80.0, 200.0e3, 1e-2, 0.9, 0, 1,
        0.0);
    DP_REQUIRE (c != NULL);
    DP_CHECK (c->search->n_noncoh == 1);
    DP_CHECK (isnan (c->search->pd_burst) && !isnan (c->search->pd_predicted));
    dp_correlator_destroy (c);
  }
  return 0;
}

/* The burst engine's coherent depth is bounded by a Doppler rate
 * (doppler#1482): at most floor(f_epoch / sqrt(2 * rate)) repetitions,
 * so the carrier's drift over one block stays inside half a slow-time
 * row -- the rule dp_correlator_create_continuous() already applies to its
 * block depth. f_epoch = chip_rate / sf. */
static int
_acq_doppler_rate_check (void)
{
  const size_t spc = 2, reps = 8;
  const double crate = 1.0e6, f_epoch = crate / 7.0;
  /* 142857 / sqrt(1.6e9) = 3.57: a ceiling of 3 repetitions. */
  const double rate = 8.0e8;
  const size_t cap  = (size_t)floor (f_epoch / sqrt (2.0 * rate));
  DP_REQUIRE (cap == 3);

  /* Refused: a negative, NaN or infinite rate, on both constructors. */
  {
    const double bad[] = { -1.0, NAN, INFINITY };
    float _Complex t[7];
    for (size_t i = 0; i < 7; i++)
      t[i] = (CODE7[i] & 1u) ? -1.0f : 1.0f;
    for (size_t i = 0; i < 3; i++)
      {
        DP_CHECK (burst_from_code (CODE7, 7, reps, spc, crate,
                                   DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0,
                                   bad[i])
                  == NULL);
        DP_CHECK (dp_correlator_create_burst (t, 7, reps, crate,
                                              DP_CORRELATOR_CN0_NONE, 0.0,
                                              1e-3, 0.9, 0, bad[i], 1)
                  == NULL);
      }
  }

  /* No design point integrates the whole preamble -- up to the ceiling.
     A rate of 0 is no bound: exactly today's depth. */
  {
    dp_correlator_state_t *free_
        = burst_from_code (CODE7, 7, reps, spc, crate, DP_CORRELATOR_CN0_NONE,
                           0.0, 1e-3, 0.9, 0, 0.0);
    dp_correlator_state_t *held
        = burst_from_code (CODE7, 7, reps, spc, crate, DP_CORRELATOR_CN0_NONE,
                           0.0, 1e-3, 0.9, 0, rate);
    DP_REQUIRE (free_ != NULL && held != NULL);
    DP_CHECK (free_->search->coherent_bins == reps);
    DP_CHECK (held->search->coherent_bins == cap);
    DP_CHECK (held->search->doppler_rate == rate);
    dp_correlator_destroy (free_);
    dp_correlator_destroy (held);
  }

  /* A design point that needs more depth than the rate allows is sized
     AT the ceiling and says so: under-powered, with the Pd that depth
     predicts -- not the depth the Pd target alone would pick. Find the
     C/N0 where the unbounded sizer first needs >= 5 repetitions. */
  {
    double cn0 = 0.0;
    for (double c = 70.0; c > 30.0; c -= 0.5)
      {
        dp_correlator_state_t *a = burst_from_code (CODE7, 7, reps, spc, crate,
                                                    c, 0.0, 1e-3, 0.9, 0, 0.0);
        DP_REQUIRE (a != NULL);
        const int deep
            = a->search->coherent_bins >= 5 && !a->search->underpowered;
        dp_correlator_destroy (a);
        if (deep)
          {
            cn0 = c;
            break;
          }
      }
    DP_REQUIRE (cn0 > 0.0);
    dp_correlator_state_t *free_ = burst_from_code (
        CODE7, 7, reps, spc, crate, cn0, 0.0, 1e-3, 0.9, 0, 0.0);
    dp_correlator_state_t *held = burst_from_code (
        CODE7, 7, reps, spc, crate, cn0, 0.0, 1e-3, 0.9, 0, rate);
    DP_REQUIRE (free_ != NULL && held != NULL);
    DP_CHECK (held->search->coherent_bins == cap);
    DP_CHECK (held->search->underpowered);
    DP_CHECK (held->search->pd_predicted < free_->search->pd_predicted);
    /* A strong signal meets pd below the ceiling: the rate changes
     * nothing. */
    dp_correlator_state_t *s0 = burst_from_code (CODE7, 7, reps, spc, crate,
                                                 90.0, 0.0, 1e-3, 0.9, 0, 0.0);
    dp_correlator_state_t *s1 = burst_from_code (
        CODE7, 7, reps, spc, crate, 90.0, 0.0, 1e-3, 0.9, 0, rate);
    DP_REQUIRE (s0 != NULL && s1 != NULL);
    DP_CHECK (s0->search->coherent_bins < cap);
    DP_CHECK (s1->search->coherent_bins == s0->search->coherent_bins);
    DP_CHECK (s1->threshold == s0->threshold);
    dp_correlator_destroy (s0);
    dp_correlator_destroy (s1);
    dp_correlator_destroy (free_);
    dp_correlator_destroy (held);
  }

  /* A template reads the same rule, with f_epoch = fs / n. */
  {
    float _Complex t[7];
    for (size_t i = 0; i < 7; i++)
      t[i] = (CODE7[i] & 1u) ? -1.0f : 1.0f;
    dp_correlator_state_t *tp = dp_correlator_create_burst (
        t, 7, reps, crate, DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, rate, 1);
    DP_REQUIRE (tp != NULL);
    DP_CHECK (tp->search->coherent_bins == cap);
    dp_correlator_destroy (tp);
  }
  return 0;
}

/* dp_correlator_cell_corr_grid() against dp_correlator_cell_corr(), cell for
 * cell (doppler#1538). An engine with a 510-sample epoch -- uneven blocks
 * (510/16), a mixer resync mid-epoch -- and three epochs at an odd t0
 * and code phase, so a wrong block edge, resync or epoch advance shows.
 * Frequencies: a fine grid plus twins, spread just under a cycle per
 * epoch either side, scored on a coherent tone at the residual's worst
 * and on noise, where the error is normalized by the epoch's sum |x *
 * ref| (what either face of a correlation can reach). Spread wider than
 * that, it is the primitive itself, equal to rounding. */
static int
_acq_cell_corr_grid_check (void)
{
  const size_t    P = 510, E = 3, col = 37;
  const double    fs = 1.0e6, span = fs / (double)P, t0 = 1234.0;
  uint32_t        rng = 20260924u;
  float _Complex *pre = malloc (P * sizeof *pre);
  float _Complex *x   = malloc (E * P * sizeof *x);
  DP_REQUIRE (pre && x);
  for (size_t m = 0; m < P; m++)
    pre[m] = dp_cgauss (&rng);
  dp_correlator_state_t *a = dp_correlator_create_burst (
      pre, P, 4, fs, 45.0, 0.0, 1e-3, 0.9, 0, 0.0, 1);
  DP_REQUIRE (a != NULL && a->search->code_bins == P);

  enum
  {
    NF = 45
  };
  double f[NF];
  /* A fine grid over +-0.8 of a span about fc, twins 0.99 of a span out
     -- the widest spread the grid expands, so the most blocks -- and two
     cells near either edge, where the residual turns fastest. */
  const double fc = 3.1e3;
  for (size_t j = 0; j < 41; j++)
    f[j] = fc + ((double)j - 20.0) * span / 25.0;
  f[41] = fc - 0.99 * span;
  f[42] = fc + 0.99 * span;
  f[43] = fc + 0.95 * span;
  f[44] = fc - 0.97 * span;
  double _Complex got[E * NF];

  for (int kind = 0; kind < 2; kind++)
    {
      /* kind 0: the replica at f[43], delayed by col; kind 1: noise. */
      for (size_t n = 0; n < E * P; n++)
        {
          const double t = t0 + (double)n;
          x[n] = kind == 0 ? pre[(n + P - col) % P]
                                 * (float _Complex)cexp (2.0 * M_PI * I * f[43]
                                                         * t / fs)
                           : dp_cgauss (&rng);
        }
      dp_correlator_cell_corr_grid (a, x, E, col, f, NF, t0, got);
      double worst = 0.0;
      for (size_t e = 0; e < E; e++)
        {
          double norm = 0.0;
          for (size_t m = 0; m < P; m++)
            norm += cabsf (x[e * P + m] * pre[(m + P - col) % P]);
          for (size_t j = 0; j < NF; j++)
            {
              const double _Complex want = dp_correlator_cell_corr (
                  a, x + e * P, col, f[j], t0 + (double)(e * P));
              const double err = cabs (got[e * NF + j] - want) / norm;
              if (err > worst)
                worst = err;
            }
        }
      printf ("  grid worst relative error (%s): %.3g\n",
              kind ? "noise" : "tone", worst);
      DP_CHECK (worst < 1e-5);
    }

  /* Spread two cycles either side: the fallback, the primitive itself.
     Equal to rounding, not bit for bit: arm64 clang contracts to FMA by
     default, and differently where dp_correlator_cell_corr() is inlined than
     where it is called.
   */
  /* Off the whole-cycle grid: at a multiple of `span` an epoch's time
     offset is whole turns, and a wrong one would pass unseen. */
  const double g5[5]
      = { 0.3 * span, 1.3 * span, 2.3 * span, -0.7 * span, -1.7 * span };
  double _Complex out5[E * 5];
  dp_correlator_cell_corr_grid (a, x, E, col, g5, 5, t0, out5);
  double worst5 = 0.0;
  for (size_t e = 0; e < E; e++)
    for (size_t j = 0; j < 5; j++)
      {
        const double _Complex want = dp_correlator_cell_corr (
            a, x + e * P, col, g5[j], t0 + (double)(e * P));
        const double err = cabs (out5[e * 5 + j] - want) / (cabs (want) + 1.0);
        if (err > worst5)
          worst5 = err;
      }
  DP_CHECK (worst5 < 1e-12);

  dp_correlator_destroy (a);
  free (x);
  free (pre);
  return 0;
}

/* ── chunk invariance (dp_chunk_inv.h)
 * ──────────────────────────────────── */

/** One engine, handed to the harness as its `arg`: @c kind 0 is a burst
 *  engine on its auto-sized grid, 1 the same pinned to 2 Doppler bins x
 * 3 non-coherent looks, 2 a continuous engine at its native span, 3 one
 *  window-tiled (wideband), 4 the same with a block of D = 4 coherent
 *  epochs per tile, so three frames of every four end no dwell. */
typedef struct
{
  int                   kind;
  const float _Complex *tmpl; /* the burst preamble, 64 samples x 4 reps */
} ci_acq_cfg_t;

static void *
ci_acq_create (void *arg)
{
  const ci_acq_cfg_t    *c    = (const ci_acq_cfg_t *)arg;
  const double           span = 1.0e6 / (2.0 * 31.0);
  dp_correlator_state_t *a
      = c->kind < 2 ? dp_correlator_create_burst (c->tmpl, 64, 4, 1.0e6, 50.0,
                                                  0.0, 1e-3, 0.9, 0, 0.0, 1)
                    : dp_correlator_create_continuous (
                          CODE31, 31, 4.0 * 1.0e6, 1.0e6, 2700.0, 55.0,
                          c->kind >= 3 ? 3.5 * span : 0.0, 1e-3, 0.9, 0,
                          c->kind == 4 ? 7 : 1, 0.0);
  if (a
      && ((c->kind == 1
           && dp_correlator_configure_search_raw (a, 2, 3, NULL) != 0)
          || dp_correlator_set_max_peaks (a, 4, NULL) != 0))
    {
      dp_correlator_destroy (a);
      return NULL;
    }
  return a;
}

static void
ci_acq_destroy (void *obj)
{
  dp_correlator_destroy ((dp_correlator_state_t *)obj);
}

/* out_cap is the result cap: sized so no call can fill it (max_peaks per
   frame at most), so every frame of every partition is drained. */
static size_t
ci_acq_push (void *obj, const void *in, size_t n, void *out, size_t out_cap)
{
  return dp_correlator_push ((dp_correlator_state_t *)obj,
                             (const float _Complex *)in, n,
                             (dp_correlator_hit_t *)out, out_cap);
}

/* The burst preamble the kinds 0 and 1 engines are built from: 64
   samples of seeded QPSK-ish symbols. */
static void
ci_acq_template (uint32_t *st, float _Complex tmpl[64])
{
  for (size_t i = 0; i < 64; i++)
    {
      const float re = (float)dp_bit (st);
      const float im = (float)dp_bit (st);
      tmpl[i]        = re + I * im;
    }
}

/* The stream kind `kind` is fed, 37 1/3 frames long: the burst at
   irregular offsets in noise, or the continuous code throughout, at a
   code phase that is not a frame boundary. NULL if it cannot be
   allocated. */
static float _Complex *
ci_acq_stream (int kind, const float _Complex *tmpl, size_t frame_n,
               uint32_t *st, size_t *len)
{
  *len              = 37 * frame_n + frame_n / 3;
  float _Complex *x = malloc (*len * sizeof *x);
  if (!x)
    return NULL;
  for (size_t i = 0; i < *len; i++)
    x[i] = 0.4f * dp_cgauss (st);
  if (kind < 2)
    for (size_t at = 41; at + 256 <= *len; at += 3 * 256 + 97)
      for (size_t i = 0; i < 256; i++)
        x[at + i] += tmpl[i % 64];
  else
    for (size_t i = 0; i < *len; i++)
      x[i] += CODE31[((i + 23) / 4) % 31] ? -1.0f : 1.0f;
  return x;
}

/* Two runs' hits, field by field, each floating-point field by its bytes
 * (so -0.0 and +0.0 still differ). Not a memcmp of the records:
 * dp_correlator_hit_t carries trailing padding since test_stat_peak (60 bytes
 * of members, 8-byte aligned), and a padding byte holds whatever the stack did
 * -- zeroed by GCC 15's initializers, not by GCC 13's, so a memcmp was green
 * on one compiler and red on the other with identical hits. */
static int
acq_results_equal (const void *pa, const void *pb, size_t n)
{
  const dp_correlator_hit_t *a = (const dp_correlator_hit_t *)pa;
  const dp_correlator_hit_t *b = (const dp_correlator_hit_t *)pb;
#define ACQ_SAME_BITS(f) (memcmp (&a[i].f, &b[i].f, sizeof a[i].f) == 0)
  for (size_t i = 0; i < n; i++)
    if (a[i].row != b[i].row || a[i].col != b[i].col
        || a[i].samples_consumed != b[i].samples_consumed
        || !ACQ_SAME_BITS (peak_mag) || !ACQ_SAME_BITS (noise_est)
        || !ACQ_SAME_BITS (test_stat) || !ACQ_SAME_BITS (cn0_dbhz_est)
        || !ACQ_SAME_BITS (chip_phase) || !ACQ_SAME_BITS (doppler_rate_hz_s)
        || !ACQ_SAME_BITS (test_stat_peak))
      return 0;
#undef ACQ_SAME_BITS
  return 1;
}
/* The layout acq_results_equal() was written against, every field's offset
   and the size: a field added, removed or moved fails the build here until
   the comparison is checked against it. (The comparison names fields, so a
   reorder alone cannot fool it; a new field could, and that moves an
   offset or the size: the named _pad at 60 leaves no unnamed padding for
   a small field to hide in.) The offsets are the 64-bit layout every CI leg
   builds; a 32-bit size_t moves them, so the pin is 64-bit only. */
#if SIZE_MAX > 0xffffffffu
#define ACQ_AT(f, o) (offsetof (dp_correlator_hit_t, f) == (o))
_Static_assert (ACQ_AT (row, 0) && ACQ_AT (col, 8) && ACQ_AT (peak_mag, 16)
                    && ACQ_AT (noise_est, 20) && ACQ_AT (test_stat, 24)
                    && ACQ_AT (cn0_dbhz_est, 28)
                    && ACQ_AT (samples_consumed, 32) && ACQ_AT (chip_phase, 40)
                    && ACQ_AT (doppler_rate_hz_s, 48)
                    && ACQ_AT (test_stat_peak, 56) && ACQ_AT (_pad, 60)
                    && sizeof (dp_correlator_hit_t) == 64,
                "dp_correlator_hit_t changed: compare the new field in "
                "acq_results_equal");
#undef ACQ_AT
#endif

/* The carrier rides in the state blob, and a restore takes it through its
 * setter's rebuild (docs/design/acq-surface.md §18.2, #2831). The map
 * ramps a tiled block's raw epochs at the block's end on a fine grid the
 * carrier sizes, so a blob taken mid-block at a carrier and restored into
 * an engine built without one must rebuild that grid and every tile's
 * tables, then resume bit for bit against the run that was never split.
 * The other way round too; and a blob whose carrier is not one is refused
 * with the engine's bytes untouched. Sabotage: set_state writes the field
 * instead of the regrid -> the restored engine keeps F = 1 and its surface
 * moves. */
static int
_acq_set_state_carrier_check (void)
{
  const double span31 = 1.0e6 / (2.0 * 31.0), fc = 1.0e7;
  uint32_t     rng = 0x2831u;
  for (int way = 0; way < 2; way++)
    {
      /* way 0: the blob is taken at fc and restored into a carrier-0
         engine; way 1: taken at 0 and restored into an fc engine. */
      const double from = way == 0 ? fc : 0.0, into = way == 0 ? 0.0 : fc;
      dp_correlator_state_t *a = dp_correlator_create_continuous (
          CODE31, 31, 4.0e6, 1.0e6, 0.0, 75.0, 3.5 * span31, 1e-3, 0.9, 0, 31,
          0.0);
      dp_correlator_state_t *p = dp_correlator_create_continuous (
          CODE31, 31, 4.0e6, 1.0e6, 0.0, 75.0, 3.5 * span31, 1e-3, 0.9, 0, 31,
          0.0);
      dp_correlator_state_t *b = dp_correlator_create_continuous (
          CODE31, 31, 4.0e6, 1.0e6, 0.0, 75.0, 3.5 * span31, 1e-3, 0.9, 0, 31,
          0.0);
      DP_REQUIRE (a && p && b);
      DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, from) == DP_OK);
      DP_REQUIRE (dp_correlator_set_carrier_freq_hz (p, from) == DP_OK);
      DP_REQUIRE (dp_correlator_set_carrier_freq_hz (b, into) == DP_OK);
      const size_t D = a->search->coherent_bins, N = a->search->code_bins;
      DP_REQUIRE_MSG (a->search->window_bins > 1 && D > 1, "a tiled block");
      DP_REQUIRE_MSG (p->search->map_f == (from > 0.0 ? DP__DD_MAP_FINE : 1u)
                          && b->search->map_f
                                 == (into > 0.0 ? DP__DD_MAP_FINE : 1u),
                      "the carrier sets the fine grid");
      const size_t    len = 3 * D * N;
      float _Complex *x   = eq_signal (CODE31, 31, 4.0, len, 2.2 * span31, 0.0,
                                       a->search->fs, fc, 0.2, &rng);
      DP_REQUIRE (x != NULL);
      const size_t    n_surf = a->search->n_surf;
      float _Complex *sa     = malloc (n_surf * sizeof *sa);
      float _Complex *sb     = malloc (n_surf * sizeof *sb);
      DP_REQUIRE (sa && sb);

      /* The run that is never split. */
      dp_correlator_hit_t ha[16], hp[16], hb[16];
      const size_t        na = dp_correlator_push (a, x, len, ha, 16);
      DP_REQUIRE_MSG (na >= 2, "the emitter is found in every block");
      DP_REQUIRE (dp_correlator_surface_complex (a, sa, n_surf) == n_surf);

      /* The split: 1.5 blocks and 3 samples, mid-block. */
      const size_t cut = D * N + (D / 2) * N + 3;
      const size_t np  = dp_correlator_push (p, x, cut, hp, 16);
      DP_REQUIRE_MSG (p->search->blk_epoch > 0 && p->search->blk_epoch < D,
                      "mid-block");
      void *blob = malloc (dp_correlator_state_bytes (p));
      DP_REQUIRE (blob != NULL);
      dp_correlator_get_state (p, blob);
      DP_CHECK (dp_correlator_set_state (b, blob) == DP_OK);
      DP_CHECK_MSG (b->search->carrier_freq_hz == from,
                    "the carrier is restored");
      DP_CHECK_MSG (b->search->map_f == p->search->map_f,
                    "and its fine grid rebuilt");
      const size_t nb = dp_correlator_push (b, x + cut, len - cut, hb, 16);
      DP_CHECK_MSG (np + nb == na, "the split finds what the run found");
      DP_CHECK_MSG (nb <= na && acq_results_equal (hb, ha + (na - nb), nb),
                    "the resumed engine's hits are the run's, bit for bit");
      DP_CHECK (dp_correlator_surface_complex (b, sb, n_surf) == n_surf);
      DP_CHECK_MSG (memcmp (sa, sb, n_surf * sizeof *sa) == 0,
                    "and so is its surface");

      /* A blob whose carrier is not one is refused, before anything is
         written: the engine's own blob is the same bytes after. */
      const size_t sz     = dp_correlator_state_bytes (b);
      void        *before = malloc (sz), *after = malloc (sz);
      DP_REQUIRE (before && after);
      dp_correlator_get_state (b, before);
      for (int bad = 0; bad < 2; bad++)
        {
          dp_search_extra_t ex;
          memcpy (&ex, (char *)blob + DP_CORRELATOR_SEARCH_EXTRA_OFF,
                  sizeof ex);
          ex.carrier_freq_hz
              = bad == 0 ? NAN : 0.25 * a->search->fs; /* < fs/2 */
          memcpy ((char *)blob + DP_CORRELATOR_SEARCH_EXTRA_OFF, &ex,
                  sizeof ex);
          DP_CHECK (dp_correlator_set_state (b, blob) == DP_ERR_INVALID);
          dp_correlator_get_state (b, after);
          DP_CHECK_MSG (memcmp (before, after, sz) == 0,
                        "a refused carrier leaves the engine untouched");
        }
      free (before), free (after), free (blob), free (x), free (sa);
      free (sb);
      dp_correlator_destroy (a), dp_correlator_destroy (p),
          dp_correlator_destroy (b);
    }
  return 0;
}

/* An engine transforms each epoch of a block at the push that completes it,
 * at every thread count. The control is an engine given each block in ONE
 * push, which has nothing to do early, and the two must decide the same
 * surface and the same hits, bit for bit.
 *
 * The work is COUNTED, not timed: epoch transforms (each forward FFT, and
 * each tile's inverse in the rows-first order) a push, at every epoch of
 * two blocks, so the first, the middle and the last are all in it. Every
 * push of one epoch does one epoch's transforms, the push that ends the
 * block included.
 *
 * Then what sets the work done early to nothing, each mid-block and each
 * held to the same bits: a restore into a fresh engine, whose next push
 * does the restored epochs again; a change of carrier, which ramps the
 * whole block, the epochs already transformed included; a reset; and
 * another thread count halfway.
 *
 * Kinds: a narrow continuous block, held in the ring; a tiled one, held in
 * blk_raw; a burst engine's searched over three Doppler rates. Each in both
 * schedules. */
enum
{
  EARLY_KINDS = 3
};

static dp_correlator_state_t *
early_create (int kind, int sched, int threads, const float _Complex *tmpl)
{
  const double           span = 1.0e6 / (2.0 * 31.0);
  dp_correlator_state_t *a    = dp_xnn (
      kind == 2 ? dp_correlator_create_burst (tmpl, 64, 16, 1.0e6, 40.0, 0.0,
                                              1e-3, 0.9, 0, 3.0e5, 3)
                : dp_correlator_create_continuous (
                      CODE31, 31, 4.0e6, 1.0e6, 0.0, 55.0,
                      kind == 1 ? 3.5 * span : 0.0, 1e-3, 0.9, 0, 31, 0.0));
  if (kind == 2) /* a block deep enough to cut in the middle */
    DP_CHECK (dp_correlator_configure_search_raw (a, 8, 1, NULL) == 0);
  DP_CHECK (dp_correlator_set_threads (a, threads) == DP_OK);
  eq_force (a, sched);
  return a;
}

static int
_search_epochs_early_check (void)
{
  uint32_t rng = 0x3972u;
  float _Complex tmpl[64];
  ci_acq_template (&rng, tmpl);
  for (int kind = 0; kind < EARLY_KINDS; kind++)
    for (int run = 0; run < 4; run++)
      {
        const int              sched = run & 1, nt = 1 + (run >> 1);
        dp_correlator_state_t *a = early_create (kind, sched, nt, tmpl);
        dp_correlator_state_t *w = early_create (kind, sched, 3 - nt, tmpl);
        const size_t D = a->search->coherent_bins, N = a->search->code_bins;
        const size_t W = a->search->window_bins;
        DP_REQUIRE (D >= 4 && w->search->coherent_bins == D);
        DP_REQUIRE ((kind == 1) == (W > 1)
                    && (kind == 1) == (a->search->blk_raw != NULL));
        DP_REQUIRE ((kind == 2) == (a->search->rate_hyps > 1));
        const size_t    each   = 1 + (sched == DP__DD_ROWS_FIRST ? W : 0);
        const size_t    n_surf = a->search->n_surf, len = 2 * D * N;
        float _Complex *x = eq_signal (CODE31, 31, 4.0, len, 0.0, 0.0,
                                       a->search->fs, 0.0, 0.3, &rng);
        DP_REQUIRE (x != NULL);
        if (kind == 2)
          for (size_t k = 0; k < len; k++)
            x[k] += tmpl[k % 64];
        float _Complex *sa   = malloc (n_surf * sizeof *sa);
        float _Complex *sw   = malloc (n_surf * sizeof *sw);
        void           *blob = malloc (dp_correlator_state_bytes (a));
        DP_REQUIRE (sa && sw && blob);
        dp_correlator_hit_t ha[64], hw[64];

        /* The count, an epoch a push. */
        size_t wrong = 0, hits = 0;
        for (size_t e = 0; e < 2 * D; e++)
          {
            const size_t a0 = dp__dd_map_epoch_ffts (a->dd_map);
            const size_t na = dp_correlator_push (a, x + e * N, N, ha, 64);
            wrong += dp__dd_map_epoch_ffts (a->dd_map) - a0 != each;
            hits += na;
            if ((e + 1) % D)
              {
                wrong += na != 0;
                continue;
              }
            const size_t nw
                = dp_correlator_push (w, x + (e + 1 - D) * N, D * N, hw, 64);
            wrong += na != nw || !acq_results_equal (ha, hw, na);
            DP_CHECK (dp_correlator_surface_complex (a, sa, n_surf) == n_surf);
            DP_CHECK (dp_correlator_surface_complex (w, sw, n_surf) == n_surf);
            DP_CHECK_MSG (memcmp (sa, sw, n_surf * sizeof *sa) == 0,
                          "the surface does not depend on when its epochs "
                          "were transformed");
          }
        DP_CHECK_MSG (wrong == 0, "one epoch's transforms a push, and the "
                                  "hits of a block given whole");
        DP_CHECK_MSG (hits >= 2, "and the emitter is found in both blocks");

        /* Mid-block: `half` epochs and 3 samples in, one of five things,
           then the rest of the block. */
        const size_t half = D / 2, cut = half * N + 3;
        for (int what = 0; what < 5; what++)
          {
            dp_correlator_state_t *b = early_create (kind, sched, nt, tmpl);
            dp_correlator_reset (w);
            DP_CHECK (dp_correlator_push (b, x, cut, ha, 64) == 0);
            DP_CHECK (b->search->map_epochs == half);
            size_t from = cut, redo = half;
            if (what == 0) /* nothing: the control on `redo` */
              redo = 0;
            else if (what == 1)
              {
                dp_correlator_get_state (b, blob);
                dp_correlator_destroy (b);
                b = early_create (kind, sched, nt, tmpl);
                /* mid-block of another stream, whose epochs must not
                   pass for the restored ones */
                (void)dp_correlator_push (b, x + 5, cut + N, ha, 64);
                DP_CHECK (dp_correlator_set_state (b, blob) == DP_OK);
              }
            else if (what == 2)
              {
                if (kind != 1) /* a carrier ramps side tiles only */
                  {
                    dp_correlator_destroy (b);
                    continue;
                  }
                DP_CHECK (dp_correlator_set_carrier_freq_hz (b, 1.0e7)
                          == DP_OK);
                DP_CHECK (dp_correlator_set_carrier_freq_hz (w, 1.0e7)
                          == DP_OK);
                /* the rebuilt maps, at the schedule under test */
                eq_force (b, sched);
                eq_force (w, sched);
              }
            else if (what == 3)
              {
                dp_correlator_reset (b);
                from = 7; /* another block than the one begun */
                redo = 0;
              }
            else
              {
                DP_CHECK (dp_correlator_set_threads (b, 3 - nt) == DP_OK);
                redo = 0;
              }
            const size_t f0  = dp__dd_map_epoch_ffts (b->dd_map);
            const size_t end = from == 7 ? D * N + 7 : D * N;
            const size_t nb
                = dp_correlator_push (b, x + from, end - from, ha, 64);
            const size_t nw
                = dp_correlator_push (w, x + (end - D * N), D * N, hw, 64);
            DP_CHECK (dp__dd_map_epoch_ffts (b->dd_map) - f0
                      == (what == 3 ? D : D - half + redo) * each);
            DP_CHECK (nb == nw && acq_results_equal (ha, hw, nb));
            DP_CHECK (dp_correlator_surface_complex (b, sa, n_surf) == n_surf);
            DP_CHECK (dp_correlator_surface_complex (w, sw, n_surf) == n_surf);
            DP_CHECK_MSG (memcmp (sa, sw, n_surf * sizeof *sa) == 0,
                          "work done early never outlives what it was "
                          "done for");
            DP_CHECK (b->search->map_epochs == 0);
            if (what == 2)
              {
                DP_CHECK (dp_correlator_set_carrier_freq_hz (w, 0.0) == DP_OK);
                eq_force (w, sched);
              }
            dp_correlator_destroy (b);
          }
        free (x), free (sa), free (sw), free (blob);
        dp_correlator_destroy (a), dp_correlator_destroy (w);
      }
  return 0;
}

/* How long the complex surface is readable: from the push that decides a
 * dwell to the one that decides the next, whatever is gathered or asked for
 * in between. It is read here after every epoch of the next block, after a
 * change of carrier (which rebuilds the map the surface was made on) and
 * after a change of threads, and it is the first dwell's to the bit each
 * time. The next decided dwell replaces it. A reset and a restore forget
 * it: the engine has then decided nothing, and it reads 0.
 *
 * The control is the second dwell, on other samples: its surface differs,
 * so an engine that served whatever block it holds would be red. Kinds and
 * schedules are early_create()'s, serial and with two workers. */
static int
_surface_complex_lifetime_check (void)
{
  uint32_t rng = 0x5C39u;
  float _Complex tmpl[64];
  ci_acq_template (&rng, tmpl);
  for (int kind = 0; kind < EARLY_KINDS; kind++)
    for (int sched = 0; sched < 2; sched++)
      for (int threads = 1; threads < 3; threads++)
        {
          dp_correlator_state_t *a = early_create (kind, sched, threads, tmpl);
          const size_t D = a->search->coherent_bins, N = a->search->code_bins;
          const size_t n_surf = a->search->n_surf, len = 2 * D * N;
          const size_t bytes = n_surf * sizeof (float _Complex);
          float _Complex *x  = eq_signal (CODE31, 31, 4.0, len, 0.0, 0.0,
                                          a->search->fs, 0.0, 0.3, &rng);
          float _Complex *s1 = malloc (bytes), *s = malloc (bytes);
          DP_REQUIRE (x && s1 && s);
          dp_correlator_hit_t h[64];

          DP_CHECK_MSG (dp_correlator_surface_complex (a, s, n_surf) == 0,
                        "no dwell decided: no surface");
          (void)dp_correlator_push (a, x, D * N, h, 64);
          DP_REQUIRE (a->search->dwells == 1);
          DP_CHECK (dp_correlator_surface_complex (a, s1, n_surf) == n_surf);

          size_t moved = 0;
          for (size_t e = 0; e + 1 < D; e++)
            {
              (void)dp_correlator_push (a, x + (D + e) * N, N, h, 64);
              moved += dp_correlator_surface_complex (a, s, n_surf) != n_surf
                       || memcmp (s, s1, bytes) != 0;
              if (e != D / 2)
                continue;
              if (kind != 2) /* a carrier is a continuous search's */
                {
                  DP_CHECK (dp_correlator_set_carrier_freq_hz (a, 1.0e7)
                            == DP_OK);
                  eq_force (a, sched);
                  moved
                      += dp_correlator_surface_complex (a, s, n_surf) != n_surf
                         || memcmp (s, s1, bytes) != 0;
                }
              DP_CHECK (dp_correlator_set_threads (a, 3 - threads) == DP_OK);
              moved += dp_correlator_surface_complex (a, s, n_surf) != n_surf
                       || memcmp (s, s1, bytes) != 0;
            }
          DP_CHECK_MSG (moved == 0, "the last decided surface is kept, to the "
                                    "bit, until the next dwell is decided");

          const size_t sz   = dp_correlator_state_bytes (a);
          void        *blob = malloc (sz);
          DP_REQUIRE (blob);
          dp_correlator_get_state (a, blob);
          DP_REQUIRE (a->search->dwells == 1);
          (void)dp_correlator_push (a, x + (2 * D - 1) * N, N, h, 64);
          DP_REQUIRE (a->search->dwells == 2);
          DP_CHECK (dp_correlator_surface_complex (a, s, n_surf) == n_surf);
          DP_CHECK_MSG (memcmp (s, s1, bytes) != 0,
                        "the next decided dwell replaces it");

          DP_CHECK (dp_correlator_set_state (a, blob) == DP_OK);
          DP_CHECK_MSG (dp_correlator_surface_complex (a, s, n_surf) == 0,
                        "a restore has decided nothing");
          (void)dp_correlator_push (a, x + (2 * D - 1) * N, N, h, 64);
          DP_CHECK (dp_correlator_surface_complex (a, s, n_surf) == n_surf);
          dp_correlator_reset (a);
          DP_CHECK_MSG (dp_correlator_surface_complex (a, s, n_surf) == 0,
                        "a reset has decided nothing");

          free (blob), free (x), free (s1), free (s);
          dp_correlator_destroy (a);
        }
  return 0;
}

static void
idle_task (size_t t, void *ctx)
{
  (void)t, (void)ctx;
}

/* When a push wakes the workers: for the work it brings, never for its
 * being a push. Counted in runs of the pool (dp_pool_t's gen).
 *
 *   as built    an epoch a push wakes nobody until the block's last
 *   at a gate   put at five epochs' work, a push of four epochs wakes
 *               nobody and one of five wakes them once
 *   open, shut  the push that ends a block wakes them twice more with the
 *               gate open (its epochs, its strips) than with it shut
 *   tiled       a search of several tiles handed a whole block fans its
 *               epochs with the gate shut: it wakes them as often as with it
 *               open. Sabotage: every block's epochs gated -> one fewer, red
 */
static int
_search_fan_gate_check (void)
{
  enum
  {
    SF = 512
  };
  uint8_t  code[SF];
  uint32_t rng = 0xFA2u;
  for (size_t k = 0; k < SF; k++)
    code[k] = crealf (dp_cgauss (&rng)) > 0.0f ? 1 : 0;
  dp_correlator_state_t *a = dp_xnn (dp_correlator_create_continuous (
      code, SF, 6.0e6, 3.0e6, 0.0, 40.0, 0.0, 1e-3, 0.9, 0, 200, 0.0));
  DP_CHECK (dp_correlator_set_threads (a, 3) == DP_OK);
  const size_t D = a->search->coherent_bins, N = a->search->code_bins;
  DP_REQUIRE (D > 12 && a->search->map_last != NULL);
  float _Complex *x = malloc (D * N * sizeof *x);
  DP_REQUIRE (x);
  for (size_t k = 0; k < D * N; k++)
    x[k] = dp_cgauss (&rng);
  dp_correlator_hit_t h[16];
  (void)dp_correlator_push (a, x, D * N, h, 16); /* the pool is up */
  DP_REQUIRE (a->pool && dp_pool_threads (a->pool) == 3);

  unsigned long g = a->pool->gen;
  for (size_t e = 0; e + 1 < D; e++)
    (void)dp_correlator_push (a, x + e * N, N, h, 16);
  DP_CHECK_MSG (a->pool->gen == g, "an epoch a push wakes nobody");
  DP_CHECK (a->search->map_epochs == D - 1);

  const double each
      = (double)N * log2 ((double)N)
        + (double)a->search->lag_bins * log2 ((double)a->search->lag_bins);
  dp_correlator_reset (a);
  dp__dd_map_fan (a->dd_map, 4.5 * each);
  g = a->pool->gen;
  (void)dp_correlator_push (a, x, 4 * N, h, 16);
  DP_CHECK_MSG (a->pool->gen == g, "four epochs are under the gate");
  (void)dp_correlator_push (a, x + 4 * N, 5 * N, h, 16);
  DP_CHECK_MSG (a->pool->gen == g + 1, "five are over it, in one wake");

  unsigned long wakes[2];
  for (int open = 0; open < 2; open++)
    {
      dp_correlator_reset (a);
      dp__dd_map_fan (a->dd_map, open ? 0.0 : INFINITY);
      g = a->pool->gen;
      (void)dp_correlator_push (a, x, D * N, h, 16);
      wakes[open] = a->pool->gen - g;
    }
  DP_CHECK_MSG (wakes[1] == wakes[0] + 2,
                "a whole block: once for its epochs, once for its strips");
  free (x);
  dp_correlator_destroy (a);

  a = dp_xnn (dp_correlator_create_continuous (
      code, SF, 6.0e6, 3.0e6, 0.0, 40.0, 20000.0, 1e-3, 0.9, 0, 200, 0.0));
  DP_CHECK (dp_correlator_set_threads (a, 3) == DP_OK);
  const size_t Dt = a->search->coherent_bins, Nt = a->search->code_bins;
  DP_REQUIRE (Dt > 1 && a->search->window_bins > 1 && !a->search->map_last);
  x = malloc (Dt * Nt * sizeof *x);
  DP_REQUIRE (x);
  for (size_t k = 0; k < Dt * Nt; k++)
    x[k] = dp_cgauss (&rng);
  (void)dp_correlator_push (a, x, Dt * Nt, h, 16); /* the pool is up */
  DP_REQUIRE (a->pool && dp_pool_threads (a->pool) == 3);
  for (int open = 0; open < 2; open++)
    {
      dp_correlator_reset (a);
      dp__dd_map_fan (a->dd_map, open ? 0.0 : INFINITY);
      g = a->pool->gen;
      (void)dp_correlator_push (a, x, Dt * Nt, h, 16);
      wakes[open] = a->pool->gen - g;
    }
  DP_CHECK_MSG (wakes[0] == wakes[1] && wakes[0] >= 2,
                "several tiles: a whole block's epochs fan at any gate");
  free (x);
  dp_correlator_destroy (a);
  return 0;
}

/* A search in strips against the same search building its surface whole:
 * the two decide the same samples, one dwell after another.
 *
 *   surface     surface_complex()'s modulus is the surface decided on, and
 *               its cells are the whole-surface engine's, phase included, to
 *               1e-5 of the largest
 *   reference   noise_est is the mean of those magnitudes, taken here in
 *               double, within DP__DD_STRIP roundings and the last one
 *   borderline  a dwell 1e-4 of its gate either side of it is decided alike,
 *               and rightly: the gate is put there from the dwell's own
 *               statistic
 *   detections  the same hits in the same cells, at a pfa of 1e-3 and of
 *               0.5, where about half the noise dwells pass
 *   threads     one, two and three workers: the same bits
 *
 * The whole-surface engine is this one with its second buffer taken away
 * (map_last), which is what tells an engine it cannot run in strips. */
static int
_search_strips_check (void)
{
  enum
  {
    SF     = 512,
    TRIALS = 12
  };
  uint8_t  code[SF];
  uint32_t rng = 0xC3972u;
  for (size_t k = 0; k < SF; k++)
    code[k] = crealf (dp_cgauss (&rng)) > 0.0f ? 1 : 0;
  size_t n_hits = 0, counts = 0, cells = 0, bits = 0, dwells = 0, off = 0;
  size_t edge = 0, phase = 0;
  double worst = 0.0;
  for (int trial = 0; trial < TRIALS; trial++)
    {
      dp_correlator_state_t *e[4]; /* strips at 1, 2, 3 threads; whole */
      for (int q = 0; q < 4; q++)
        {
          e[q] = dp_xnn (dp_correlator_create_continuous (
              code, SF, 6.0e6, 3.0e6, 0.0, 40.0, 0.0, trial & 1 ? 0.5 : 1e-3,
              0.9, 0, 200, 0.0));
          DP_CHECK (dp_correlator_set_threads (e[q], q < 3 ? q + 1 : 1)
                    == DP_OK);
          DP_CHECK (dp_correlator_set_max_peaks (e[q], 4, NULL) == DP_OK);
          dp__dd_map_fan (e[q]->dd_map, 0.0); /* two and three do fan */
          DP_REQUIRE_MSG (e[q]->search->map_last != NULL
                              && e[q]->search->out_buf == NULL,
                          "this grid is decided in strips");
        }
      free (e[3]->search->map_last);
      e[3]->search->map_last = NULL;
      const size_t D         = e[0]->search->coherent_bins;
      const size_t n = e[0]->search->n_surf, len = D * e[0]->search->code_bins;
      /* a quarter of the trials are noise alone */
      const double    amp = 0.028 * (trial % 4);
      float _Complex *x
          = eq_signal (code, SF, 2.0, 2 * len, 3.7 * (trial - TRIALS / 2), 0.0,
                       6.0e6, 0.0, 0.0, &rng);
      float _Complex *z = malloc (2 * n * sizeof *z), *zw = z + n;
      DP_REQUIRE (x && z);
      for (size_t k = 0; k < 2 * len; k++)
        x[k] = (float)amp * x[k] + dp_cgauss (&rng);
      for (int d = 0; d < 2; d++, dwells++)
        {
          dp_correlator_hit_t h[4][16];
          size_t              m[4];
          for (int q = 0; q < 4; q++)
            m[q] = dp_correlator_push (e[q], x + (size_t)d * len, len, h[q],
                                       16);
          for (int q = 1; q < 3; q++)
            bits
                += m[q] != m[0] || !acq_results_equal (h[0], h[q], m[0])
                   || e[q]->noise_est != e[0]->noise_est
                   || memcmp (e[q]->mag_buf, e[0]->mag_buf, n * sizeof (float))
                          != 0;
          counts += m[3] != m[0];
          for (size_t k = 0; k < m[0] && k < m[3]; k++, n_hits++)
            cells += h[0][k].row != h[3][k].row || h[0][k].col != h[3][k].col;
          double sum = 0.0;
          DP_CHECK (dp_correlator_surface_complex (e[0], z, n) == n);
          DP_CHECK (dp_correlator_surface_complex (e[3], zw, n) == n);
          for (size_t k = 0; k < n; k++)
            {
              sum += (double)e[0]->mag_buf[k];
              phase += cabsf (z[k] - zw[k]) > 1e-5f * e[3]->peak_mag;
              off += fabsf (cabsf (z[k]) - e[0]->mag_buf[k])
                     > 8.0f * FLT_EPSILON * e[0]->mag_buf[k];
            }
          const double err
              = fabs ((double)e[0]->noise_est / (sum / (double)n) - 1.0);
          worst = err > worst ? err : worst;
        }
      const float stat = e[0]->test_stat, gate0 = e[0]->threshold;
      for (int side = 0; side < 2; side++)
        for (int q = 0; q < 4; q++)
          {
            dp_correlator_hit_t h[16];
            dp_correlator_reset (e[q]);
            e[q]->threshold = stat * (side ? 1.0001f : 0.9999f);
            edge += (dp_correlator_push (e[q], x + len, len, h, 16) > 0)
                    != (side == 0);
            e[q]->threshold = gate0;
          }
      for (int q = 0; q < 4; q++)
        dp_correlator_destroy (e[q]);
      free (x), free (z);
    }
  printf ("  strips: %zu dwells, %zu hits; the reference within %.1e of the "
          "mean\n",
          dwells, n_hits, worst);
  DP_CHECK_MSG (bits == 0, "strips: one answer at every thread count");
  DP_CHECK_MSG (counts == 0 && cells == 0,
                "strips: the whole surface's hits, in its cells");
  DP_CHECK_MSG (edge == 0, "strips: a dwell at the gate's edge, either side");
  DP_CHECK (n_hits >= TRIALS / 2);
  DP_CHECK_MSG (off == 0, "surface_complex() is the surface decided on");
  DP_CHECK_MSG (phase == 0, "surface_complex(): the whole surface's cells");
  DP_CHECK_MSG (worst <= (DP__DD_STRIP + 1) * 0.5 * FLT_EPSILON,
                "the reference is the cells' mean to DP__DD_STRIP roundings");
  return 0;
}

/* The hits are a function of the input stream, not of how push() calls
 * cut it: a partial frame, a dwell's coherent sum, its non-coherent
 * looks and the stream position every hit is stamped with
 * (samples_consumed) are all carried between calls. Compared field by
 * field (acq_results_equal), never as bytes. */
static int
_acq_chunk_invariance_check (void)
{
  uint32_t st = 0x1895u;
  float _Complex tmpl[64];
  ci_acq_template (&st, tmpl);
  for (int kind = 0; kind < 5; kind++)
    {
      const ci_acq_cfg_t     cfg   = { kind, tmpl };
      dp_correlator_state_t *probe = ci_acq_create ((void *)&cfg);
      DP_CHECK (probe != NULL);
      if (!probe)
        continue;
      const size_t frame_n = probe->search->frame_n;
      dp_correlator_destroy (probe);

      size_t          len;
      float _Complex *x = ci_acq_stream (kind, tmpl, frame_n, &st, &len);
      DP_CHECK (x != NULL);
      if (!x)
        return 1;

      static const char *names[]
          = { "acq push, burst", "acq push, burst 2 x 3 looks",
              "acq push, continuous", "acq push, continuous wideband",
              "acq push, continuous wideband, D = 4" };
      dp_ci_spec_t spec = {
        .name     = names[kind],
        .create   = ci_acq_create,
        .destroy  = ci_acq_destroy,
        .process  = ci_acq_push,
        .arg      = (void *)&cfg,
        .in_size  = sizeof (float _Complex),
        .out_size = sizeof (dp_correlator_hit_t),
        .equal    = acq_results_equal,
        .out_cap  = 4 * (len / frame_n + 1),
        .frame_n  = frame_n,
      };
      DP_CHECK (dp_chunk_invariance (&spec, x, len) == 0);
      free (x);
    }
  return 0;
}

/* dp_correlator_sidelobe_ratio() at one cell of the zero tile, from plain
 * sums over the replica: the largest cell the emitter puts there, over the
 * points its row and column span, against its own peak in the tile it is in,
 * which is never more than half a tile away. A row's point past the end of the
 * axis is an emitter just inside the other end. */
static double
_sidelobe_ratio_plain (dp_correlator_state_t *w, size_t from_row,
                       size_t from_col, size_t to_col)
{
  const dp_correlator_search_t *const a = w->search;
  const size_t                        N = a->code_bins, L = a->lag_bins;
  const double                        fe = a->fs / (double)N;
  const double     f  = dp_correlator_bin_doppler_hz (w, from_row) / fe;
  double _Complex *tw = dp_xmallocn (N, sizeof *tw);
  double _Complex *C  = dp_xmallocn (N, sizeof *C);
  double _Complex *at = dp_xmallocn (N, sizeof *at);
  for (size_t i = 0; i < N; i++)
    tw[i] = cexp (2.0 * I * M_PI * (double)i / (double)N);
  double r0 = 0.0;
  for (size_t b = 0; b < N; b++)
    {
      C[b] = 0.0;
      for (size_t n = 0; n < N; n++)
        C[b] += (double _Complex)a->ref[n] * conj (tw[b * n % N]);
      r0 += (double)crealf (a->ref[b]) * crealf (a->ref[b]);
    }
  /* the replica `lag` samples late, band-limited; q < 0: at the cell's */
  double worst = 0.0;
  for (int q = -1; q < DP_CORRELATOR_SIDELOBE_LAG_PTS; q++)
    {
      const double lag
          = (q < 0 ? (double)to_col
                   : (double)from_col
                         + (double)q
                               / (double)(DP_CORRELATOR_SIDELOBE_LAG_PTS - 1)
                         - 0.5)
            * (double)N / (double)L;
      double _Complex *late = dp_xcalloc (N, sizeof *late);
      for (size_t b = 0; b < N; b++)
        {
          const double _Complex z
              = C[b] / (double)N
                * cexp (-2.0 * I * M_PI * lag * (double)dp_fftfreq_index (b, N)
                        / (double)N);
          for (size_t n = 0; n < N; n++)
            late[n] += z * tw[b * n % N];
        }
      if (q < 0)
        memcpy (at, late, N * sizeof *at);
      else
        for (int p = 0; p < DP_CORRELATOR_SIDELOBE_DOPPLER_PTS; p++)
          {
            double x
                = f
                  + a->doppler_res_hz / fe
                        * ((double)p
                               / (double)(DP_CORRELATOR_SIDELOBE_DOPPLER_PTS
                                          - 1)
                           - 0.5);
            if (fabs (x) > 0.5 * (double)a->window_bins + 1e-9)
              x -= copysign ((double)a->window_bins, x);
            const double u       = fabs (x - rint (x));
            double _Complex cell = 0.0;
            for (size_t n = 0; n < N; n++)
              cell += late[n] * conj (at[n])
                      * cexp (2.0 * I * M_PI * x * (double)n / (double)N);
            const double own
                = u > 1e-9 ? sin (M_PI * u) / sin (M_PI * u / (double)N)
                           : (double)N;
            worst = fmax (worst, cabs (cell) / (own * r0 / (double)N));
          }
      free (late);
    }
  free (tw);
  free (C);
  free (at);
  return fmin (1.0, worst);
}

/* The row at the wrap of a deep Doppler axis holds emitters from both ends of
 * it. Its ratios are the plain sums', as its neighbors' are, on a search of
 * several tiles and of one, and an emitter reads 1 at its own cell.
 * Sabotage: take the row's points along the axis and not around it -> the wrap
 * row reads 0.27 over the sums with three tiles, 0.006 with one. Fold
 * only the distance to the emitter's own tile -> this row again, and
 * the 1.45-tile emitter below reads over its bound. */
static int
_sidelobe_wrap_row_check (const uint8_t *gold)
{
  static const double span[] = { 3600.0, 1500.0 }; /* three tiles, and one */
  for (int g = 0; g < 2; g++)
    {
      dp_correlator_state_t *w = dp_xnn (dp_correlator_create_continuous (
          gold, 1023, 6.138e6, 3.069e6, 3000.0, 50.0, span[g], 1e-3, 0.9, 0,
          32, 0.0));
      const dp_correlator_search_t *const a = w->search;
      DP_REQUIRE (a->window_bins == (g ? 1 : 3) && a->coherent_bins > 2
                  && a->coherent_bins % 2 == 0);
      const size_t wrap = a->window_bins * a->coherent_bins / 2;
      DP_REQUIRE (
          fabs (dp_correlator_bin_doppler_hz (w, wrap)
                + 0.5 * (double)a->window_bins * a->fs / (double)a->code_bins)
          < 1e-6);
      for (size_t row = wrap - 1; row <= wrap + 1; row++)
        {
          const dp_correlator_hit_t from = { .row = row, .col = 700 };
          double                    off = 0.0, most = 0.0;
          for (size_t c = 0; c < 4; c++)
            {
              const dp_correlator_hit_t to
                  = { .col = (700 + 211 * (c + 1)) % a->lag_bins };
              const double want = _sidelobe_ratio_plain (w, row, 700, to.col);
              const double got  = dp_correlator_sidelobe_ratio (w, &from, &to);
              off               = fmax (off, fabs (got - want));
              most              = fmax (most, want);
            }
          printf ("  row %zu of a %zu-row axis: ratios within %.1e of the "
                  "sums, up to %.3f\n",
                  row, 2 * wrap, off, most);
          DP_CHECK_MSG (off < 1e-5, "a ratio is the plain sums'");
          DP_CHECK_MSG (most > 0.0 && most < 0.5, "and it is a sidelobe's");
          DP_CHECK_MSG (
              fabs (dp_correlator_sidelobe_ratio (w, &from, &from) - 1.0)
                  < 1e-5,
              "an emitter reads 1 at its own cell");
          /* The ceiling holds both ends too: over every column, in every
             tile. Sabotage: one end only -> under the ratio. */
          double least = INFINITY;
          for (size_t r = 0; r < 2 * wrap; r += a->coherent_bins)
            for (size_t c = 0; c < a->lag_bins; c++)
              {
                const dp_correlator_hit_t to = { .row = r, .col = c };
                least                        = fmin (
                    least, dp__search_sidelobe_ceiling (w, &from, &to)
                               - dp_correlator_sidelobe_ratio (w, &from, &to));
              }
          DP_CHECK_MSG (least >= 0.0, "the ceiling is over every ratio");
        }
      dp_correlator_destroy (w);
    }
  return 0;
}

/* dp__search_sidelobe_ceiling() is at least what it is derived to bound: the
 * sum over ALL of a period's rates of |E_k| |chi_k|, relative to the emitter's
 * own peak, formed here from plain sums over the replica. The rates its table
 * holds are in both, so any part it left out would show at once, where its
 * distance from dp_correlator_sidelobe_ratio() would hide it.
 * Sabotage: keep the tile's own rate alone, or leave out the bound on the
 * rates past the table -> red. (The mirrored lag reads the same: a real code's
 * ambiguity is even.) */
static int
_sidelobe_ceiling_check (const uint8_t *gold)
{
  const double fs = 6.138e6, cr = 3.069e6, fe = fs / 2046.0;
  for (int tiles = 1; tiles <= 3; tiles += 2)
    {
      dp_correlator_state_t *w = dp_xnn (dp_correlator_create_continuous (
          gold, 1023, fs, cr, 3000.0, 50.0, tiles > 1 ? 1.2 * fe : 0.49 * fe,
          1e-3, 0.9, 0, 32, 0.0));
      const dp_correlator_search_t *const a = w->search;
      DP_REQUIRE (a->window_bins == (size_t)tiles && a->coherent_bins > 8);
      const size_t N = a->code_bins, L = a->lag_bins,
                   rows = a->window_bins * a->coherent_bins;
      DP_REQUIRE (N == 2046);
      /* e^{j 2 pi i / N}, and the replica's spectrum */
      double _Complex *tw = dp_xmallocn (N, sizeof *tw);
      double _Complex *C  = dp_xmallocn (N, sizeof *C);
      for (size_t i = 0; i < N; i++)
        tw[i] = cexp (2.0 * I * M_PI * (double)i / (double)N);
      double r0 = 0.0;
      for (size_t b = 0; b < N; b++)
        {
          C[b] = 0.0;
          for (size_t n = 0; n < N; n++)
            C[b] += (double _Complex)a->ref[n] * conj (tw[b * n % N]);
          r0 += (double)crealf (a->ref[b]) * crealf (a->ref[b])
                + (double)cimagf (a->ref[b]) * cimagf (a->ref[b]);
        }
      uint32_t rng   = 0x1023u;
      double   least = INFINITY, largest = 0.0;
      for (int t = 0; t < 12; t++)
        {
          dp_correlator_hit_t from = { 0 }, to = { 0 };
          from.row = dp_xs32 (&rng) % rows;
          to.row   = dp_xs32 (&rng) % rows;
          from.col = dp_xs32 (&rng) % L;
          to.col   = dp_xs32 (&rng) % L;
          const double lag
              = ((double)to.col - (double)from.col) / (double)L; /* periods */
          const double x_from
              = dp_correlator_bin_doppler_hz (w, from.row) / fe;
          const double x
              = x_from - rint (dp_correlator_bin_doppler_hz (w, to.row) / fe);
          const double r = fabs (x - rint (x));
          const double own
              = r > 1e-9
                    ? sin (M_PI * r) / ((double)N * sin (M_PI * r / (double)N))
                    : 1.0;
          double _Complex *ph = dp_xmallocn (N, sizeof *ph);
          for (size_t b = 0; b < N; b++)
            ph[b] = conj (C[b])
                    * cexp (2.0 * I * M_PI * lag
                            * (double)dp_fftfreq_index (b, N));
          double sum = 0.0;
          for (size_t k = 0; k < N; k++)
            {
              double _Complex chi = 0.0;
              for (size_t b = 0; b < N; b++)
                chi += C[(b + N - k) % N] * ph[b];
              const double u = x - (double)dp_fftfreq_index (k, N);
              const double e
                  = fabs (u) > 1e-9
                        ? fabs (sin (M_PI * u)
                                / ((double)N * sin (M_PI * u / (double)N)))
                        : 1.0;
              sum += e * cabs (chi) / ((double)N * r0);
            }
          free (ph);
          const double u = dp__search_sidelobe_ceiling (w, &from, &to);
          least          = fmin (least, u - fmin (1.0, sum / own));
          largest        = fmax (largest, u);
        }
      printf ("  %d tiles: the ceiling at least %.4f over the whole sum\n",
              tiles, least);
      DP_CHECK_MSG (least >= 0.0, "the ceiling covers every rate");
      DP_CHECK_MSG (largest < 1.0, "and it is one");
      free (C);
      free (tw);
      dp_correlator_destroy (w);
    }
  return 0;
}

/* ── stop and resume (doppler#1895)
 * ─────────────────────────────────────── */

/* Push x through a in seeded random chunks of 1..max_chunk samples with
   room for `cap` results a call, each chunk re-offered from
   dp_correlator_consumed() until it is used up, and return the results in
   got[]. Counts the calls that stopped short, the stops anywhere but on
   a frame boundary, the calls that took nothing (a stall: with room for
   one, a call can always take a frame), and any call that wrote past its
   room -- literally: the slot just past the room holds a byte pattern
   during the call, and a call that changed it, or reports more than its
   room, counts. */
static size_t
ci_acq_resume (dp_correlator_state_t *a, const float _Complex *x, size_t len,
               size_t frame_n, size_t cap, size_t max_chunk,
               dp_correlator_hit_t *got, size_t got_len, size_t *stops,
               size_t *wrong_stop, size_t *stalls, size_t *overfull)
{
  size_t              n_got = 0, off = 0;
  uint32_t            r = 0x2019u;
  dp_correlator_hit_t sentinel;
  memset (&sentinel, 0xA5, sizeof sentinel);
  *stops = *wrong_stop = *stalls = *overfull = 0;
  while (off < len)
    {
      size_t m = 1 + dp_xs32 (&r) % max_chunk;
      if (m > len - off)
        m = len - off;
      for (size_t end = off + m; off < end;)
        {
          const size_t offered = end - off;
          const int    guard   = n_got + cap < got_len;
          if (guard)
            got[n_got + cap] = sentinel;
          const size_t k
              = dp_correlator_push (a, x + off, offered, got + n_got, cap);
          const size_t took = dp_correlator_consumed (a);
          if (k > cap
              || (guard
                  && memcmp (&got[n_got + cap], &sentinel, sizeof sentinel)
                         != 0))
            (*overfull)++;
          n_got += k;
          off += took;
          if (took < offered)
            {
              (*stops)++;
              if (off % frame_n != 0)
                (*wrong_stop)++;
            }
          if (took == 0)
            {
              (*stalls)++;
              return n_got; /* rather than spin, and let the caller fail
                             */
            }
        }
    }
  return n_got;
}

/* A full result[] stops a push and never loses input. A frame that ends
 * a dwell reports up to max_peaks results, so it is taken only while
 * that many slots are left; a frame that ends none needs none. Every
 * kind:
 *
 * - resumed from dp_correlator_consumed() at room 4 (exactly max_peaks), 5 and
 * 9, in random chunks of up to three frames (cutting frames) and of up
 * to the whole stream (so calls span dwells, and stop at rooms 4 and 5:
 *   room 9 fills only on six results in one call), the results equal one
 *   push with room for all, no call writes past its room, every stop is
 * on a frame boundary, and no call stalls;
 * - at room 1, under max_peaks 4, a dwell's list is cut to its strongest
 *   pick, and every call still takes input: exactly the picks of an
 * engine whose max_peaks is 1 (cutting the list cuts what the next
 * dwell's twin rule sees too, so the one-shot run's first picks are not
 * the reference -- an engine that lists one is);
 * - a FULL push takes nothing more: at room 1 it stops at its hit, so
 *   dp_correlator_consumed() is where the hit's frame ended -- on the engines
 *   with looks or blocks too, whose next frames decide nothing and were
 *   taken anyway before #2042's round 1, so a receiver handed the rest
 *   started tracking frames late;
 * - with no room the push is full from the start: it takes nothing that
 *   completes a frame, and a rest that completes no frame. */
static int
_acq_resume_check (void)
{
  uint32_t st = 0x1895u;
  float _Complex tmpl[64];
  ci_acq_template (&st, tmpl);
  for (int kind = 0; kind < 5; kind++)
    {
      const ci_acq_cfg_t     cfg = { kind, tmpl };
      dp_correlator_state_t *one = ci_acq_create ((void *)&cfg);
      DP_CHECK (one != NULL);
      if (!one)
        continue;
      const size_t frame_n = one->search->frame_n;
      DP_CHECK (kind != 4
                || (one->search->window_bins > 1
                    && one->search->coherent_bins == 4));
      size_t               len;
      float _Complex      *x = ci_acq_stream (kind, tmpl, frame_n, &st, &len);
      const size_t         all  = 4 * (len / frame_n + 1);
      dp_correlator_hit_t *want = malloc (all * sizeof *want);
      dp_correlator_hit_t *got  = malloc ((all + 16) * sizeof *got);
      DP_CHECK (x != NULL && want != NULL && got != NULL);
      if (!x || !want || !got)
        return 1;
      const size_t n_want = dp_correlator_push (one, x, len, want, all);
      DP_CHECK (dp_correlator_consumed (one) == len); /* room: all of it */
      DP_CHECK (n_want > 0);
      dp_correlator_destroy (one);

      static const size_t caps[] = { 4, 5, 9 };
      for (size_t c = 0; c < 2 * (sizeof caps / sizeof *caps); c++)
        {
          const int whole          = c % 2; /* chunks up to the whole stream */
          dp_correlator_state_t *d = ci_acq_create ((void *)&cfg);
          DP_REQUIRE (d != NULL);
          size_t       stops, wrong_stop, stalls, overfull;
          const size_t n_got = ci_acq_resume (
              d, x, len, frame_n, caps[c / 2], whole ? len : 3 * frame_n, got,
              all + 16, &stops, &wrong_stop, &stalls, &overfull);
          DP_CHECK (stops > 0 || !whole || caps[c / 2] > 5);
          DP_CHECK (wrong_stop == 0);
          DP_CHECK (stalls == 0);
          DP_CHECK (overfull == 0);
          DP_CHECK (n_got == n_want && acq_results_equal (got, want, n_want));
          dp_correlator_destroy (d);
        }

      /* Truncation: room 1 under max_peaks 4, against max_peaks 1. */
      {
        dp_correlator_state_t *ref = ci_acq_create ((void *)&cfg);
        dp_correlator_state_t *d   = ci_acq_create ((void *)&cfg);
        DP_REQUIRE (ref != NULL && d != NULL);
        DP_CHECK (dp_correlator_set_max_peaks (ref, 1, NULL) == 0);
        const size_t n_ref = dp_correlator_push (ref, x, len, want, all);
        size_t       stops, wrong_stop, stalls, overfull;
        const size_t n_got
            = ci_acq_resume (d, x, len, frame_n, 1, 3 * frame_n, got, all + 16,
                             &stops, &wrong_stop, &stalls, &overfull);
        DP_CHECK (n_ref > 0);
        DP_CHECK (stalls == 0);
        DP_CHECK (wrong_stop == 0);
        DP_CHECK (overfull == 0);
        DP_CHECK (n_got == n_ref && acq_results_equal (got, want, n_ref));
        dp_correlator_destroy (ref);
        dp_correlator_destroy (d);
      }

      /* Full stops the push at its hit. The kinds were built so that it
         matters: a dwell is D epochs per look (D > 1 only when tiled)
         times its looks, and the frames after a hit up to the next
         dwell's end decide nothing -- two of the 2 x 3 engine's three
         looks, every epoch but a dwell's last on a tiled one. */
      {
        dp_correlator_state_t *d = ci_acq_create ((void *)&cfg);
        DP_REQUIRE (d != NULL);
        const size_t looks
            = (d->search->window_bins > 1 ? d->search->coherent_bins : 1)
                  * (d->search->n_noncoh > 1 ? d->search->n_noncoh : 1)
              - 1;
        DP_CHECK (kind != 0 || looks == 0);
        DP_CHECK (kind != 1 || looks == 2);
        DP_CHECK (kind != 4 || looks >= 3);
        dp_correlator_hit_t hit;
        DP_CHECK (dp_correlator_push (d, x, len, &hit, 1) == 1);
        /* The rest completes frames, so none of it is the carry. */
        DP_CHECK (len - hit.samples_consumed >= frame_n);
        DP_CHECK (dp_correlator_consumed (d) == hit.samples_consumed);
        dp_correlator_destroy (d);

        /* ...but a rest that completes no frame IS taken, as the carry,
           after the hit: consumed() is then past the hit's frame, and
           the hit's own position is what a hand-off reads. */
        dp_correlator_state_t *e = ci_acq_create ((void *)&cfg);
        DP_REQUIRE (e != NULL);
        dp_correlator_hit_t h2;
        const size_t        upto = (size_t)hit.samples_consumed + 3;
        DP_CHECK (dp_correlator_push (e, x, upto, &h2, 1) == 1);
        DP_CHECK (h2.samples_consumed == hit.samples_consumed);
        DP_CHECK (dp_correlator_consumed (e) == upto);
        DP_CHECK (dp_correlator_position (e) == upto);
        /* The hit ended a dwell, so three samples of the next are in, and
           none were when it was made. Sabotage: the looks left out of the
           dwell -> the kinds with looks red. */
        const double dwell = (double)(frame_n * (looks + 1));
        DP_CHECK (dp_correlator_dwell_fill (e) == 3.0 / dwell);
        dp_correlator_destroy (e);
      }

      /* dp_correlator_run stops where a push does, and resumes the same way:
         from dp_correlator_consumed(), with the state it handed out as the
         next call's state in. Room max_peaks keeps every list whole, so two
         runs must equal one run with room for all. The reference is its
         own: the truncation check above reuses `want`. */
      {
        dp_correlator_state_t *d   = ci_acq_create ((void *)&cfg);
        dp_correlator_hit_t   *ref = malloc (all * sizeof *ref);
        void *blob = d ? malloc (dp_correlator_state_bytes (d)) : NULL;
        DP_REQUIRE (d != NULL && ref != NULL && blob != NULL);
        const size_t n_ref
            = dp_correlator_run (d, NULL, NULL, x, len, ref, all);
        DP_CHECK (dp_correlator_consumed (d) == len);
        const size_t n1
            = dp_correlator_run (d, NULL, blob, x, len, got, d->max_peaks);
        const size_t took = dp_correlator_consumed (d);
        DP_CHECK (took < len); /* the premise: the first run stopped */
        const size_t n2 = dp_correlator_run (
            d, blob, blob, x + took, len - took, got + n1, all + 16 - n1);
        DP_CHECK (dp_correlator_consumed (d) == len - took);
        DP_CHECK (n_ref > 0 && n1 + n2 == n_ref
                  && acq_results_equal (got, ref, n_ref));
        /* A refused state_in runs nothing, so it took nothing: a resume
           loop adding consumed() must not add the previous call's. */
        DP_CHECK (dp_correlator_consumed (d) > 0);
        ((unsigned char *)blob)[0] ^= 0xFF;
        DP_CHECK (dp_correlator_run (d, blob, NULL, x, len, got, all) == 0);
        DP_CHECK (dp_correlator_consumed (d) == 0);
        free (ref);
        free (blob);
        dp_correlator_destroy (d);
      }

      /* set_state holds the stream position to the carry's frames: a
         blob whose samples_consumed is off by a frame, or by one sample,
         is refused, and the target is left exactly as an untouched twin.
       */
      {
        dp_correlator_state_t *a    = ci_acq_create ((void *)&cfg);
        dp_correlator_state_t *t    = ci_acq_create ((void *)&cfg);
        dp_correlator_state_t *twin = ci_acq_create ((void *)&cfg);
        DP_REQUIRE (a && t && twin);
        const size_t   cut  = 3 * frame_n + 5; /* frames, and a carry */
        const size_t   sb   = dp_correlator_state_bytes (a);
        unsigned char *blob = malloc (sb), *bad = malloc (sb);
        unsigned char *bt = malloc (sb), *bw = malloc (sb);
        DP_REQUIRE (blob && bad && bt && bw);
        (void)dp_correlator_push (a, x, cut, got, all);
        (void)dp_correlator_push (t, x, 2 * frame_n, got, all);
        (void)dp_correlator_push (twin, x, 2 * frame_n, got, all);
        DP_REQUIRE (a->search->samples_consumed == 3 * frame_n);
        dp_correlator_get_state (a, blob);
        static const int64_t deltas[] = { 1, -1 };
        for (size_t dk = 0; dk < 4; dk++)
          {
            const int64_t step = dk < 2 ? (int64_t)frame_n : 1;
            uint64_t      sc;
            const size_t at = DP_CORRELATOR_SEARCH_EXTRA_OFF
                              + offsetof (dp_search_extra_t, samples_consumed);
            memcpy (bad, blob, sb);
            memcpy (&sc, bad + at, sizeof sc);
            sc += (uint64_t)(deltas[dk % 2] * step);
            memcpy (bad + at, &sc, sizeof sc);
            DP_CHECK (dp_correlator_set_state (t, bad) == DP_ERR_INVALID);
            dp_correlator_get_state (t, bt);
            dp_correlator_get_state (twin, bw);
            DP_CHECK (memcmp (bt, bw, sb) == 0);
          }
        /* ...and the block's epoch and the dwell's looks, which follow
           from the same frame count: each one off, either way, refused.
         */
        static const size_t fields[]
            = { offsetof (dp_search_extra_t, blk_epoch),
                offsetof (dp_search_extra_t, nc_count) };
        for (size_t fk = 0; fk < 2; fk++)
          for (int sgn = -1; sgn <= 1; sgn += 2)
            {
              uint32_t     v;
              const size_t at = DP_CORRELATOR_SEARCH_EXTRA_OFF + fields[fk];
              memcpy (bad, blob, sb);
              memcpy (&v, bad + at, sizeof v);
              v += (uint32_t)sgn;
              memcpy (bad + at, &v, sizeof v);
              DP_CHECK (dp_correlator_set_state (t, bad) == DP_ERR_INVALID);
              dp_correlator_get_state (t, bt);
              dp_correlator_get_state (twin, bw);
              DP_CHECK (memcmp (bt, bw, sb) == 0);
            }
        DP_CHECK (dp_correlator_set_state (t, blob)
                  == DP_OK); /* the control */
        free (blob);
        free (bad);
        free (bt);
        free (bw);
        dp_correlator_destroy (a);
        dp_correlator_destroy (t);
        dp_correlator_destroy (twin);
      }

      /* A blob is a function of the stream (#2052): two identical
         engines fed the same input give the same bytes, mid-block and on
         a block boundary. The tiled engine's block was copied whole, so
         the epochs not yet written shipped heap. And the whole block a
         completed dwell leaves -- what dp_correlator_block_raw hands out --
         survives a round trip. */
      {
        dp_correlator_state_t *p = ci_acq_create ((void *)&cfg);
        dp_correlator_state_t *q = ci_acq_create ((void *)&cfg);
        DP_REQUIRE (p && q);
        const size_t   sb = dp_correlator_state_bytes (p);
        unsigned char *bp = malloc (sb), *bq = malloc (sb);
        DP_REQUIRE (bp && bq);
        /* Different HISTORIES, the same stream from here: p framed
           another part of the input first and was reset, so its block
           holds that stream's epochs; q is fresh, and a fresh allocation
           may well be zero pages, which would let a whole-block copy
           pass. */
        (void)dp_correlator_push (
            p, x + len / 2, 2 * p->search->coherent_bins * frame_n, got, all);
        dp_correlator_reset (p);
        int same = 1;
        for (size_t f = 1; f <= 2 * p->search->coherent_bins + 1; f++)
          {
            (void)dp_correlator_push (p, x + (f - 1) * frame_n, frame_n, got,
                                      all);
            (void)dp_correlator_push (q, x + (f - 1) * frame_n, frame_n, got,
                                      all);
            dp_correlator_get_state (p, bp);
            dp_correlator_get_state (q, bq);
            if (memcmp (bp, bq, sb) != 0)
              same = 0;
          }
        DP_CHECK (same);
        if (p->search->blk_raw)
          {
            /* Step to a block boundary, then compare the block it hands
               out before and after a round trip into a fresh engine. */
            while (p->search->blk_epoch != 0)
              (void)dp_correlator_push (p, x, frame_n, got, all);
            const size_t nb = p->search->coherent_bins * p->search->code_bins;
            float _Complex        *b1 = malloc (nb * sizeof *b1);
            float _Complex        *b2 = malloc (nb * sizeof *b2);
            dp_correlator_state_t *r  = ci_acq_create ((void *)&cfg);
            DP_REQUIRE (b1 && b2 && r);
            DP_CHECK (dp_correlator_block_raw (p, b1, nb) == nb);
            dp_correlator_get_state (p, bp);
            DP_CHECK (dp_correlator_set_state (r, bp) == DP_OK);
            DP_CHECK (dp_correlator_block_raw (r, b2, nb) == nb
                      && memcmp (b1, b2, nb * sizeof *b1) == 0);
            free (b1);
            free (b2);
            dp_correlator_destroy (r);
          }
        free (bp);
        free (bq);
        dp_correlator_destroy (p);
        dp_correlator_destroy (q);
      }

      /* No room: full from the start. Nothing that completes a frame is
         taken -- not even the frames that end no dwell -- and a rest
         that completes no frame is the carry; one that would, not. */
      {
        dp_correlator_state_t *d = ci_acq_create ((void *)&cfg);
        DP_REQUIRE (d != NULL);
        DP_CHECK (dp_correlator_push (d, x, 2 * frame_n, got, 0) == 0);
        DP_CHECK (dp_correlator_consumed (d) == 0);
        DP_CHECK (dp_correlator_push (d, x, frame_n - 3, got, 0) == 0);
        DP_CHECK (dp_correlator_consumed (d) == frame_n - 3);
        DP_CHECK (dp_correlator_push (d, x + frame_n - 3, 3, got, 0) == 0);
        DP_CHECK (dp_correlator_consumed (d) == 0);
        dp_correlator_destroy (d);
      }
      free (x);
      free (want);
      free (got);
    }
  return 0;
}

/* dp__search_dwell_ends_in() says before a push what the push then does:
 * whole dwells are walked on every engine above -- one look and several, a
 * frame a block and a tiled block of four -- in pushes from a few samples to
 * several frames. The control is the wrong answer, "a frame is completed":
 * on an engine whose dwell is more than a frame it must differ.
 * Sabotage: leave the looks, the block's epochs or the framer's carry out of
 * the count -> an answer differs. */
static int
_dwell_ends_in_check (void)
{
  uint32_t st = 0x3359u;
  float _Complex tmpl[64];
  ci_acq_template (&st, tmpl);
  int several_looks = 0, blocks = 0;
  for (int kind = 0; kind < 5; kind++)
    {
      const ci_acq_cfg_t     cfg = { kind, tmpl };
      dp_correlator_state_t *d   = ci_acq_create ((void *)&cfg);
      DP_REQUIRE (d != NULL);
      const dp_correlator_search_t *const s       = d->search;
      const size_t                        frame_n = s->frame_n;
      const size_t per = (s->window_bins > 1 ? s->coherent_bins : 1)
                         * (s->n_noncoh > 1 ? s->n_noncoh : 1);
      several_looks |= s->n_noncoh > 1;
      blocks |= s->window_bins > 1 && s->coherent_bins > 1;
      size_t               len;
      float _Complex      *x = ci_acq_stream (kind, tmpl, frame_n, &st, &len);
      dp_correlator_hit_t *hits = malloc ((len + 4) * sizeof *hits);
      DP_REQUIRE (x != NULL && hits != NULL);
      size_t wrong = 0, ends = 0, control = 0, into = 0;
      for (size_t pos = 0; pos < len;)
        {
          size_t n = 1 + dp_xs32 (&st) % (pos % 3 ? frame_n : 3 * frame_n);
          n        = n < len - pos ? n : len - pos;
          const int    said   = dp__search_dwell_ends_in (d, n);
          const size_t before = s->dwells;
          (void)dp_correlator_push (d, x + pos, n, hits, len + 4);
          DP_REQUIRE (dp_correlator_consumed (d) == n);
          const int did = s->dwells != before;
          wrong += said != did;
          ends += did;
          control += (into + n >= frame_n) != did;
          into = (into + n) % frame_n;
          pos += n;
        }
      DP_CHECK_MSG (wrong == 0, "the answer is what the push then does");
      DP_CHECK_MSG (ends > 0, "the walk ends a dwell");
      DP_CHECK_MSG (per == 1 || control > 0,
                    "a completed frame alone is not a dwell's end");
      free (hits);
      free (x);
      dp_correlator_destroy (d);
    }
  DP_CHECK (several_looks && blocks);
  return 0;
}

/* A coupled carrier is 0 or above half the sample rate, and the Doppler
 * prior is finite (doppler#2103). A tiny carrier sent doppler / carrier
 * to inf and the hand-off's seed phase to NaN, which a receiver then
 * aborted on; a NaN or infinite prior reached a float-to-size conversion
 * in the bin and window counts. Pinned at the edges: half the sample
 * rate refused, the next double above it taken. Returns the number of
 * failed checks. */
static int
carrier_and_prior_domain (void)
{
  int          fails = 0;
  const double fs    = 2.0e6; /* 1 Mchip/s at 2 samples a chip */
  struct
  {
    double hz;
    int    ok;
  } cases[] = {
    { 0.0, 1 },      { 2.5e9, 1 },    { nextafter (0.5 * fs, INFINITY), 1 },
    { 0.5 * fs, 0 }, { 1e-305, 0 },   { 5e-324, 0 },
    { -1.0, 0 },     { INFINITY, 0 }, { NAN, 0 },
  };
  for (size_t k = 0; k < sizeof cases / sizeof *cases; k++)
    if (dp_correlator_carrier_freq_ok (cases[k].hz, fs) != cases[k].ok)
      {
        DP_TEST_ERR ("  carrier %g Hz: ok=%d\n", cases[k].hz, !cases[k].ok);
        fails++;
      }

  dp_correlator_state_t *c = dp_correlator_create_continuous (
      CODE7, 7, 2.0 * 1.0e6, 1.0e6, 0.0, 60.0, 200.0e3, 1e-2, 0.9, 0, 1, 0.0);
  if (!c)
    return fails + 1;
  /* The setter takes the predicate at the engine's own rate, and a
     refusal keeps the carrier already set. */
  fails += dp_correlator_set_carrier_freq_hz (c, 2.5e9) != DP_OK;
  fails += dp_correlator_set_carrier_freq_hz (c, 1e-305) != DP_ERR_INVALID;
  fails += dp_correlator_set_carrier_freq_hz (c, 0.5 * fs) != DP_ERR_INVALID;
  fails += c->search->carrier_freq_hz != 2.5e9;
  dp_correlator_destroy (c);

  const double priors[] = { NAN, INFINITY };
  for (size_t k = 0; k < 2; k++)
    {
      dp_correlator_state_t *bad = dp_correlator_create_continuous (
          CODE7, 7, 2.0 * 1.0e6, 1.0e6, 0.0, 60.0, priors[k], 1e-2, 0.9, 0, 1,
          0.0);
      if (bad)
        {
          DP_TEST_ERR ("  doppler_uncertainty %g taken\n", priors[k]);
          fails++;
          dp_correlator_destroy (bad);
        }
    }
  return fails;
}

/* dp_correlator_dsl_db()'s value summed directly, O(n^2) per point: residuals
 * at the engine's 129 points across one tile, fs / n wide, and every tile
 * offset -(W-1)..W-1; the worst off-mainlobe lag relative to the best own
 * peak at each residual. The template's scale cancels in the ratio. */
static double
_brute_dsl_db (const float _Complex *ref, size_t n, double fs, size_t w,
               size_t zone)
{
  const double ft    = fs / (double)n;
  const long   kmax  = (long)w - 1;
  double       worst = 0.0;
  for (int p = 0; p <= 128; p++)
    {
      const double r   = -0.5 * ft + ft * (double)p / 128.0;
      double       own = 0.0, side = 0.0;
      for (long k = -kmax; k <= kmax; k++)
        for (size_t m = 0; m < n; m++)
          {
            double _Complex acc = 0.0;
            for (size_t i = 0; i < n; i++)
              {
                const size_t j = (i + m) % n;
                acc += (double _Complex)ref[j]
                       * cexp (I * 2.0 * M_PI * (r + (double)k * ft)
                               * (double)j / fs)
                       * conj ((double _Complex)ref[i]);
              }
            const double v = cabs (acc);
            if (m == 0 && v > own)
              own = v;
            if (m >= zone && m <= n - zone && v > side)
              side = v;
          }
      if (side / own > worst)
        worst = side / own;
    }
  return 20.0 * log10 (worst);
}

/* A blob restores only into its own flavor (#2930 review). Continuous and
   burst engines of one configuration can serialize to the same size, the
   same grid and the same keys, so the flavor word is then the one thing a
   cross-load has to be refused by: the pair is built so that it is (the
   DP_REQUIRE), and a set_state that skipped the flavor check would take
   the other door's blob whole. A detector's blob and a search's differ in
   size as well; that pair is held too, both ways. Every refusal leaves the
   target's own blob as it was. Sabotage: drop the flavor test in
   search_state_check -> red. */
static int
_search_flavor_cross_load_check (void)
{
  const size_t           spc = 2;
  const double           cr  = 1.0e6;
  dp_correlator_state_t *c   = dp_correlator_create_continuous (
      CODE7, 7, cr * (double)spc, cr, 0.0, 60.0, 0.0, 1e-3, 0.9, 0, 1, 0.0);
  dp_correlator_state_t *b
      = burst_from_code (CODE7, 7, 1, spc, cr, 60.0, 0.0, 1e-3, 0.9, 0, 0.0);
  float _Complex ref[14]   = { 1.0f };
  dp_correlator_state_t *d = dp_correlator_create_detector_1d (
      ref, 14, 1, 1, 13, DP_DET_NOISE_MEAN, 0.0f, 1);
  DP_REQUIRE (c && b && d);
  /* One look at depth 1 on both: the grid, n, n_noncoh, max_peaks, the
     rate count and the carrier then agree, and so does the size. */
  DP_REQUIRE (dp_correlator_configure_search_raw (c, 1, 1, NULL) == 0);
  DP_REQUIRE (dp_correlator_state_bytes (c) == dp_correlator_state_bytes (b));
  /* Three frames into each, so no blob is a fresh one. */
  float _Complex x[42];
  for (size_t k = 0; k < 42; k++)
    x[k] = (k % 3) ? 1.0f : -1.0f;
  dp_correlator_hit_t hits[DP_CORRELATOR_MAX_PEAKS];
  (void)dp_correlator_push (c, x, 42, hits, DP_CORRELATOR_MAX_PEAKS);
  (void)dp_correlator_push (b, x, 42, hits, DP_CORRELATOR_MAX_PEAKS);
  (void)dp_correlator_push (d, x, 42, hits, DP_CORRELATOR_MAX_PEAKS);

  dp_correlator_state_t *const pairs[][2]
      = { { c, b }, { b, c }, { c, d }, { d, c }, { b, d }, { d, b } };
  for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++)
    {
      dp_correlator_state_t *from = pairs[i][0], *to = pairs[i][1];
      const size_t           fs   = dp_correlator_state_bytes (from);
      const size_t           ts   = dp_correlator_state_bytes (to);
      unsigned char         *blob = malloc (fs), *before = malloc (ts),
                    *after = malloc (ts);
      DP_REQUIRE (blob && before && after);
      dp_correlator_get_state (from, blob);
      dp_correlator_get_state (to, before);
      DP_CHECK_MSG (dp_correlator_set_state (to, blob) == DP_ERR_INVALID,
                    "a blob restores only into its own flavor");
      dp_correlator_get_state (to, after);
      DP_CHECK_MSG (memcmp (before, after, ts) == 0,
                    "a refused cross-load leaves the target as it was");
      free (blob);
      free (before);
      free (after);
    }
  dp_correlator_destroy (c);
  dp_correlator_destroy (b);
  dp_correlator_destroy (d);
  return 0;
}

/* dp_correlator_set_peak_zone() (doppler#3067). A burst engine on a deep
 * block (D = 16) fed a strong pure-code preamble 0.37 bin off a row: the
 * emitter's slow-time sidelobes clear the gate on rows either side of its
 * own, at its lag. Never set, the zone is one native row, so the raw list
 * holds the emitter's lag more than once in a dwell; set to its default
 * explicitly, the list is identical, peak for peak; with the whole-Doppler
 * zone at one chip, no two listed peaks sit within that chip. Sabotage:
 * the default zone covering every row -> the first check red. */
static int
_test_peak_zone (void)
{
  const size_t           spc = 4, reps = 16, n = 31 * spc;
  dp_correlator_state_t *a[3];
  for (int k = 0; k < 3; k++)
    {
      a[k] = burst_from_code (CODE31, 31, reps, spc, 1.0e6, 70.0, 0.0, 1e-3,
                              0.9, 0, 0.0);
      DP_REQUIRE (a[k] != NULL);
      DP_REQUIRE (dp_correlator_configure_search_raw (a[k], reps, 1, NULL)
                  == 0);
      DP_REQUIRE (dp_correlator_set_max_peaks (a[k], 16, NULL) == 0);
    }
  DP_REQUIRE (dp_correlator_set_peak_zone (a[1], 0, 0.0, NULL) == 0);
  /* A burst engine's sf is its template's samples, so its "chip" is a
     sample: one chip of this code is spc of them. */
  DP_REQUIRE (a[0]->search->sf == n);
  DP_REQUIRE (dp_correlator_set_peak_zone (a[2], 1, (double)spc, NULL) == 0);
  /* The preamble, repeated, 0.37 bin off, plus a little noise. */
  float _Complex *pre = dp_code_preamble (CODE31, 31, spc);
  const size_t    len = n * reps * 3;
  float _Complex *x   = malloc (len * sizeof *x);
  DP_REQUIRE (pre && x);
  const double f  = 0.37 / (double)(n * reps); /* cycles a sample */
  uint32_t     st = 12345u;
  for (size_t i = 0; i < len; i++)
    {
      const double ph = 2.0 * M_PI * f * (double)i;
      x[i]            = pre[i % n] * (float _Complex) (cos (ph) + I * sin (ph))
                        + 0.03f * dp_cgauss (&st);
    }
  dp_correlator_hit_t hits[64];
  for (int k = 0; k < 3; k++)
    (void)dp_correlator_push (a[k], x, len, hits, 64);
  const size_t nx = a[0]->search->lag_bins;
  /* One tile: many blocks in one chunk, under the narrow zone and the
     whole-Doppler one. */
  DP_REQUIRE (a[0]->search->n_surf > 4 * DP_DET_PEAK_BLOCK);
  DP_CHECK_MSG (_list_is_rescanned (a[0]) && _list_is_rescanned (a[2]),
                "one tile: the list is the rescans'");
  /* Never set: a lag listed twice. */
  int repeat = 0;
  for (size_t i = 0; i < a[0]->n_peaks; i++)
    for (size_t j = i + 1; j < a[0]->n_peaks; j++)
      repeat |= a[0]->peaks[i].col == a[0]->peaks[j].col;
  DP_CHECK_MSG (a[0]->n_peaks > 1 && repeat,
                "the default zone lets an emitter's lag be listed again");
  /* The default, set explicitly: the same list. */
  int same = a[0]->n_peaks == a[1]->n_peaks;
  for (size_t i = 0; same && i < a[0]->n_peaks; i++)
    same = a[0]->peaks[i].row == a[1]->peaks[i].row
           && a[0]->peaks[i].col == a[1]->peaks[i].col
           && a[0]->peaks[i].value == a[1]->peaks[i].value;
  DP_CHECK_MSG (same, "the default, set explicitly, lists the same peaks");
  /* The whole-Doppler zone: no two peaks within a chip (spc columns at
     lag_bins == code_bins). */
  int close = 0;
  for (size_t i = 0; i < a[2]->n_peaks; i++)
    for (size_t j = i + 1; j < a[2]->n_peaks; j++)
      {
        const size_t c1 = a[2]->peaks[i].col, c2 = a[2]->peaks[j].col;
        size_t       d = c1 > c2 ? c1 - c2 : c2 - c1;
        d              = d < nx - d ? d : nx - d;
        close |= d <= spc;
      }
  DP_CHECK_MSG (a[2]->n_peaks >= 1 && !close,
                "the whole-Doppler zone lists an emitter once");
  /* On the burst search sf is the template's samples, so half_chips is a
     width in samples: at 3, the working mask covers the first peak's lag
     +/- 3 samples (lag_bins == code_bins: a column a sample) in its row,
     and not +/- 4. */
  dp_correlator_state_t *w = burst_from_code (CODE31, 31, reps, spc, 1.0e6,
                                              70.0, 0.0, 1e-3, 0.9, 0, 0.0);
  DP_REQUIRE (w != NULL && w->search->lag_bins == w->search->code_bins);
  DP_REQUIRE (dp_correlator_configure_search_raw (w, reps, 1, NULL) == 0);
  /* Two peaks: the list marks the first one's zone before seeking the
     second (with one it stops first and marks nothing). */
  DP_REQUIRE (dp_correlator_set_max_peaks (w, 2, NULL) == 0);
  DP_REQUIRE (dp_correlator_set_peak_zone (w, 1, 3.0, NULL) == 0);
  (void)dp_correlator_push (w, x, len, hits, 64);
  /* The first peak's zone is marked once it is listed (n_peaks < 2 then);
     a second, if one clears the gate, must lie clear of c0 +/- 4 so its
     own zone cannot mark those columns. */
  DP_REQUIRE (w->n_peaks >= 1);
  {
    const size_t c0 = w->peaks[0].col, r0 = w->peaks[0].row;
    if (w->n_peaks == 2)
      {
        const size_t c1 = w->peaks[1].col;
        const size_t d1 = c1 > c0 ? c1 - c0 : c0 - c1;
        DP_REQUIRE ((d1 < nx - d1 ? d1 : nx - d1) > 8);
      }
    const uint8_t *m = w->peak_mask + r0 * nx;
    DP_CHECK_MSG (m[(c0 + 3) % nx] && m[(c0 + nx - 3) % nx],
                  "half_chips 3 masks 3 samples either side on a burst");
    DP_CHECK_MSG (!m[(c0 + 4) % nx] && !m[(c0 + nx - 4) % nx],
                  "and not 4: a burst's chip is a sample");
  }
  dp_correlator_destroy (w);
  /* The zone is a mutator's value (#2022): it travels in the blob and a
     restore applies it; a clobbered flag or a NaN width is refused, the
     engine untouched. */
  {
    dp_correlator_state_t *src = a[2], *dst = a[0];
    const size_t           sb = dp_correlator_state_bytes (src);
    DP_REQUIRE (sb == dp_correlator_state_bytes (dst));
    unsigned char *blob = malloc (sb), *bad = malloc (sb);
    DP_REQUIRE (blob && bad);
    dp_correlator_get_state (src, blob);
    DP_CHECK (dp_correlator_set_state (dst, blob) == DP_OK);
    DP_CHECK (dst->zone_all_doppler == 1
              && dst->zone_half_chips == (double)spc);
    const size_t   at_flag = DP_CORRELATOR_SEARCH_EXTRA_OFF
                             + offsetof (dp_search_extra_t, zone_all_doppler);
    const size_t   at_half = DP_CORRELATOR_SEARCH_EXTRA_OFF
                             + offsetof (dp_search_extra_t, zone_half_chips);
    const uint32_t two     = 2;
    const double   nan     = NAN;
    DP_REQUIRE (dp_correlator_set_peak_zone (dst, 0, 0.0, NULL) == 0);
    memcpy (bad, blob, sb);
    memcpy (bad + at_flag, &two, sizeof two);
    DP_CHECK (dp_correlator_set_state (dst, bad) == DP_ERR_INVALID);
    memcpy (bad, blob, sb);
    memcpy (bad + at_half, &nan, sizeof nan);
    DP_CHECK (dp_correlator_set_state (dst, bad) == DP_ERR_INVALID);
    DP_CHECK_MSG (dst->zone_all_doppler == 0 && dst->zone_half_chips == 0.0,
                  "a refused blob leaves the zone as it was");
    free (blob);
    free (bad);
  }
  for (int k = 0; k < 3; k++)
    dp_correlator_destroy (a[k]);
  free (pre);
  free (x);
  return 0;
}

static int
dp_correlator_place_attach (void *o, dp_tlm_t *t, const char *p, int en)
{
  return dp_correlator_set_telemetry_on (o, t, p, 1, en, NULL);
}

static void
dp_correlator_place_steps (void *o, const float _Complex *x, size_t n)
{
  dp_correlator_hit_t hit[256]; /* room for all, so all is taken */
  (void)dp_correlator_push (o, x, n, hit, 256);
}

DP_TLM_PLACE_OPS_OF (dp_correlator, dp_correlator_state_t)

/* A dwell's records are on its last sample, which is one before where a hit
 * of that dwell says it ended, also where a push had no room and the rest of
 * its input came again. */
static int
_test_telemetry_is_placed_on_the_input (void)
{
  enum
  {
    SF = 7,
    NX = 2 * SF,
    N  = 200 * NX + 5
  };
  float _Complex *x = malloc (N * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t st = 8u;
  for (size_t k = 0; k < N; k++)
    x[k] = ((CODE7[(k / 2) % SF] & 1u) ? -1.0f : 1.0f)
           + 0.2f * (float)dp_gauss (&st);
  dp_correlator_state_t *c = dp_correlator_create_continuous (
      CODE7, SF, 2.0e6, 1.0e6, 0.0, 60.0, 200.0e3, 1e-2, 0.9, 0, 1, 0.0);
  dp_tlm_t *t = dp_tlm_create (1 << 14);
  DP_REQUIRE (c != NULL && t != NULL);
  DP_TLM_PLACE_CHECK (dp_correlator, c, x, N);

  dp_correlator_reset (c);
  DP_CHECK (dp_correlator_set_telemetry (c, t, "acq", 1, NULL) == DP_OK);
  const uint16_t id   = (uint16_t)dp_tlm_probe_id (t, "acq.hit");
  size_t         seen = 0, off = 0, hits = 0;
  while (off < N)
    {
      dp_correlator_hit_t hit;
      const size_t        want = off + 100 * NX < N ? 100 * NX : N - off;
      const size_t        k = dp_correlator_push (c, x + off, want, &hit, 1);
      off += dp_correlator_consumed (c);
      static dp_tlm_rec_t r[1 << 14];
      const size_t        n = dp_tlm_read (t, 0, r, 1 << 14);
      hits += k;
      for (size_t i = 0; i < n; i++)
        if (r[i].probe == id && r[i].value > 0.0f)
          {
            seen++;
            DP_CHECK (k == 1 && r[i].n + 1 == hit.samples_consumed);
          }
    }
  DP_CHECK (seen > 5 && seen == hits);
  dp_tlm_destroy (t);
  dp_correlator_destroy (c);
  free (x);
  return 0;
}

int
main (void)
{
  const double PI = acos (-1.0);

  const size_t spc   = 2;
  const size_t nx    = 7 * spc; /* code_bins = sf*spc = 14 */
  const double crate = 1.0e6;   /* 1 MHz chips */
  const double span  = crate / (2.0 * 7.0);

  /* ── argument validation
   * ────────────────────────────────────────────── */
  DP_CHECK (
      burst_from_code (NULL, 0, 8, spc, crate, 45.0, 0.0, 1e-3, 0.9, 0, 0.0)
      == NULL);
  DP_CHECK (
      burst_from_code (CODE7, 7, 8, spc, 0.0, 45.0, 0.0, 1e-3, 0.9, 0, 0.0)
      == NULL); /* chip_rate <= 0 */
  /* Every FINITE design C/N0 is one, negative included (doppler#1484):
     at fs = 1 it is the per-sample SNR, negative wherever acquisition is
     hard. What is not a design point is an infinite one. */
  {
    dp_correlator_state_t *neg = burst_from_code (
        CODE7, 7, 8, spc, crate, -1.0, 0.0, 1e-3, 0.9, 0, 0.0);
    DP_CHECK (neg != NULL);
    if (neg)
      {
        DP_CHECK (neg->search->underpowered); /* -1 dB-Hz is a real, */
        DP_CHECK (
            !isnan (neg->search->pd_predicted)); /* hopeless design point */
        dp_correlator_destroy (neg);
      }
  }
  DP_CHECK (burst_from_code (CODE7, 7, 8, spc, crate, INFINITY, 0.0, 1e-3, 0.9,
                             0, 0.0)
            == NULL);
  DP_CHECK (burst_from_code (CODE7, 7, 8, spc, crate, -INFINITY, 0.0, 1e-3,
                             0.9, 0, 0.0)
            == NULL);
  /* A continuous engine has no sizing without a design C/N0 --
     non-coherent looks are its only lever -- so "none" is an argument
     error THERE; a finite value, 0 included, is a design point. */
  DP_CHECK (dp_correlator_create_continuous (
                CODE7, 7, crate * (double)spc, crate, 0.0,
                DP_CORRELATOR_CN0_NONE, 0.0, 1e-3, 0.9, 0, 1, 0.0)
            == NULL);
  {
    dp_correlator_state_t *zero = dp_correlator_create_continuous (
        CODE7, 7, crate * (double)spc, crate, 0.0, 0.0, 0.0, 1e-3, 0.9, 0, 1,
        0.0);
    DP_CHECK (zero != NULL);
    dp_correlator_destroy (zero);
  }

  /* ── the design C/N0 is OPTIONAL on a burst engine (doppler#1181)
   * ────── DP_CORRELATOR_CN0_NONE (NaN, doppler#1484) means none was given:
   * the whole preamble is integrated in ONE look, the threshold comes from pfa
   * alone, and there is no target to be under
   * -- pd_predicted is NAN and underpowered stays clear. */
  {
    dp_correlator_state_t *free_
        = burst_from_code (CODE7, 7, 8, spc, crate, DP_CORRELATOR_CN0_NONE,
                           0.0, 1e-3, 0.9, 0, 0.0);
    DP_CHECK (free_ != NULL);
    if (free_)
      {
        DP_CHECK (free_->search->coherent_bins == 8);
        DP_CHECK (free_->search->n_noncoh == 1);
        DP_CHECK (!free_->search->underpowered);
        DP_CHECK (isnan (free_->search->pd_predicted));
        DP_CHECK (free_->threshold > 0.0f); /* pfa alone sets the gate */
        /* Re-deriving the thresholds keeps the contract: still no
         * target. */
        DP_CHECK (dp_correlator_configure_search_raw (free_, 4, 1, NULL) == 0);
        DP_CHECK (!free_->search->underpowered
                  && isnan (free_->search->pd_predicted));
        dp_correlator_destroy (free_);
      }
  }

  /* ── the shared round trip, mid-stream (doppler#1471)
   * ───────────────── acq's own round trips are hand-written, so the
   * shared macro -- and its every-byte-written check -- never saw the
   * engine that broke it: the blob reserved ring_cap samples and
   * dp_correlator_get_state wrote only the unconsumed ones. The carry is the
   * framer's snapshot now, which pads its own unused slots, and this
   * still holds every byte to it. Each engine here holds a PARTIAL
   * frame, so the carry has slots to leave unwritten; one is burst, one
   * continuous with a block and non-coherent looks (the blob's optional
   * regions present). The fourth is built from a COMPLEX preamble --
   * Zadoff-Chu root 5 over 31 samples -- since every other round trip in
   * the tree builds its engine from a +-1 code, and the burst engines
   * take any preamble (doppler#1470).
   */
  {
    const size_t        n_in = 3 * nx + 5; /* not a whole frame of any grid */
    float _Complex     *x    = malloc (n_in * sizeof *x);
    dp_correlator_hit_t hits[16];
    DP_REQUIRE (x != NULL);
    for (size_t i = 0; i < n_in; i++)
      x[i] = cosf (0.3f * (float)i) + I * sinf (0.7f * (float)i);
    dp_correlator_state_t *pairs[4][2];
    float _Complex zc[31];
    DP_CHECK (dp_wfm_zadoff_chu (5, 31, zc, 31, NULL) == 31);
    for (int k = 0; k < 2; k++)
      {
        pairs[3][k] = dp_correlator_create_burst (zc, 31, 8, 1.0e6, 50.0, 0.0,
                                                  1e-3, 0.9, 0, 0.0, 1);
        pairs[0][k] = burst_from_code (CODE7, 7, 8, spc, crate, 45.0, 0.0,
                                       1e-3, 0.9, 0, 0.0);
        pairs[1][k] = dp_correlator_create_continuous (
            CODE7, 7, crate * (double)spc, crate, 0.0, 40.0, 3.5 * span, 1e-3,
            0.9, 0, 3, 0.0);
        pairs[2][k] = burst_from_code (CODE7, 7, 16, spc, crate, 45.0, 0.0,
                                       1e-3, 0.9, 0, 0.0);
      }
    DP_CHECK (dp_correlator_configure_search_raw (pairs[2][0], 8, 2, NULL)
              == 0);
    DP_CHECK (dp_correlator_configure_search_raw (pairs[2][1], 8, 2, NULL)
              == 0);
    /* not a whole frame of the template's grid either */
    DP_CHECK (n_in % (pairs[3][0]->search->coherent_bins * 31) != 0);
    for (int e = 0; e < 4; e++)
      {
        DP_REQUIRE (pairs[e][0] != NULL && pairs[e][1] != NULL);
        (void)dp_correlator_push (pairs[e][0], x, n_in, hits, 16);
        DP_STATE_ROUNDTRIP_TEST (dp_correlator, pairs[e][0], pairs[e][1]);
        dp_correlator_destroy (pairs[e][0]);
        dp_correlator_destroy (pairs[e][1]);
      }
    free (x);
  }

  /* ── a burst engine NEVER buys non-coherent looks (doppler#1181)
   * ─────── A burst has one frame of preamble, so looks beyond it add
   * noise and move the hit's anchor a whole frame later each. When even
   * the full coherent ceiling cannot meet pd the honest answer is
   * `underpowered`, not looks. The continuous engine at the same C/N0
   * still escalates: looks are its only lever and every one of them
   * carries signal. */
  {
    dp_correlator_state_t *weak = burst_from_code (
        CODE7, 7, 8, spc, crate, 20.0, 0.0, 1e-3, 0.9, 0, 0.0);
    DP_CHECK (weak != NULL);
    if (weak)
      {
        DP_CHECK (weak->search->coherent_bins == 8); /* the ceiling */
        DP_CHECK (weak->search->n_noncoh == 1);
        DP_CHECK (weak->search->underpowered);
        DP_CHECK (weak->search->pd_predicted < 0.9);
        dp_correlator_destroy (weak);
      }
    dp_correlator_state_t *cont = dp_correlator_create_continuous (
        CODE7, 7, crate * (double)spc, crate, 0.0, 20.0, 0.0, 1e-3, 0.9, 0, 1,
        0.0);
    DP_CHECK (cont != NULL);
    if (cont)
      {
        DP_CHECK (cont->search->n_noncoh > 1);
        dp_correlator_destroy (cont);
      }
  }
  DP_CHECK (
      burst_from_code (CODE7, 7, 8, spc, crate, 45.0, 0.0, 0.0, 0.9, 0, 0.0)
      == NULL); /* pfa out of range */
  /* doppler_uncertainty > span used to be rejected; it now engages
   * wideband mode instead (see _acq_wideband_check below) -- must
   * succeed here. */
  {
    dp_correlator_state_t *wide = burst_from_code (
        CODE7, 7, 8, spc, crate, 45.0, span * 2.0, 1e-3, 0.9, 0, 0.0);
    DP_CHECK (wide != NULL);
    if (wide)
      {
        /* 45 dB-Hz cannot meet pd=0.9 over 3 tiles at any depth, so the
           sizer takes the best-effort fallback -- the whole preamble.
           Pinned exactly: a depth inside the tiles is the point of
           #2210, and a bound of >= 1 holds for every size_t the engine
           could return. */
        DP_CHECK (wide->search->coherent_bins == 8);
        DP_CHECK (wide->search->underpowered);
        DP_CHECK (wide->search->window_bins == 3); /* covers +/-2*span, odd */
        DP_CHECK (wide->search->n
                  == wide->search->window_bins * wide->search->coherent_bins
                         * wide->search->code_bins);
        DP_CHECK (wide->search->window_bins % 2 == 1);
        dp_correlator_destroy (wide);
      }
  }

  /* ── auto-config: a strong C/N0 needs only a few coherent reps
   * ───────── */
  dp_correlator_state_t *a = burst_from_code (CODE7, 7, 8, spc, crate, 65.0,
                                              0.0, 1e-2, 0.9, 0, 0.0);
  DP_CHECK (a != NULL);
  if (!a)
    return 1;
  /* A preamble is its samples: one chip is one sample, so sf is the
     period in samples (doppler#1470). */
  DP_CHECK (a->search->sf == nx && a->search->code_bins == a->search->sf);
  DP_CHECK (a->search->code_bins == nx);
  /* Sizing averages Pd over the straddle priors (Jensen-honest) and
   * prices the CFAR reference the gate divides by (doppler#1501). This
   * said one rep met 0.9 here, predicting 0.920; the engine delivered
   * 0.229 at one rep, 20000 trials. Its reference is 14 cells, and the
   * code's own triangle and sidelobes inflated it 72%. Priced, the burst
   * meets pd at three. */
  DP_CHECK (a->search->coherent_bins == 3);
  DP_CHECK (a->search->n == a->search->coherent_bins * nx);
  DP_CHECK (!a->search->underpowered && a->search->pd_burst >= 0.9);
  /* The CFAR reference spans the SURFACE, which is the interpolated grid
     the peak search runs over -- not the native cell count `n`. The two
     differ by `interp` since gh-1002; asserting `n - 1` here would pin
     the reference to a fraction of the cells it actually reads. */
  DP_CHECK (a->search->n_surf == a->search->n * a->search->interp);
  DP_CHECK (a->noise_lo == 0 && a->noise_hi == a->search->n_surf - 1);
  DP_CHECK (a->search->fs == crate * (double)spc);
  DP_CHECK (fabs (a->search->doppler_span_hz - span) < 1e-6);
  /* threshold = eta * sqrt(2/pi); eta = sqrt(-2 ln pfa_cell) > 0 */
  DP_CHECK (a->search->eta > 0.0f);
  DP_CHECK (fabsf (a->threshold - a->search->eta * 0.7978845608f) < 1e-4f);
  dp_correlator_destroy (a);

  /* ── noise-free localization (force a multi-bin Doppler axis)
   * ─────────── */
  /* A very weak target C/N0 makes the D-search exhaust to reps, so
   * coherent_bins == reps and the slow-time axis has bins to localize
   * on. The injected burst is noise-free, so it clears the (best-effort)
   * gate anyway. Pinned explicitly to n_noncoh=1 (rather than left to
   * the auto-sizer's non-coherent fallback, which would now ascend past
   * 1 with no caller cap to stop it) since the test below pushes exactly
   * one frame expecting exactly one immediate dump. */
  dp_correlator_state_t *b = burst_from_code (CODE7, 7, 8, spc, crate, 20.0,
                                              0.0, 1e-2, 0.9, 0, 0.0);
  DP_CHECK (b != NULL);
  if (!b)
    return 1;
  DP_CHECK (b->search->coherent_bins == 8); /* exhausted to reps */
  DP_CHECK (dp_correlator_configure_search_raw (b, 8, 1, NULL) == 0);
  const size_t ny = b->search->coherent_bins;
  const size_t n  = b->search->n; /* ny * nx */

  const size_t u = 1;                             /* Doppler bin           */
  const size_t d = 5;                             /* code phase (samples)  */
  const double f = (double)u / (double)(nx * ny); /* carrier, f*nx*ny = u  */

  /* Oversampled, code-phase-rolled BPSK replica (one segment, length
   * nx). */
  float _Complex s0d[14];
  for (size_t q = 0; q < nx; q++)
    {
      size_t  src  = (q + nx - (d % nx)) % nx; /* roll by +d */
      uint8_t chip = CODE7[(src / spc) % 7];
      s0d[q]       = (chip & 1u) ? -1.0f : 1.0f;
    }

  /* Tile ny segments with the continuous carrier; push the raw frame. */
  float _Complex *burst = malloc (n * sizeof (float _Complex));
  for (size_t k = 0; k < n; k++)
    {
      double ph = 2.0 * PI * f * (double)k;
      burst[k]  = s0d[k % nx] * (float _Complex) (cos (ph) + I * sin (ph));
    }

  dp_correlator_hit_t hits[8];
  size_t              nh = dp_correlator_push (b, burst, n, hits, 8);
  DP_CHECK (nh == 1); /* one frame -> one dump */
  if (nh == 1)
    {
      DP_CHECK (hits[0].row == u);
      DP_CHECK (hits[0].col == d);
      DP_CHECK (hits[0].test_stat > b->threshold);
      DP_CHECK (isfinite (hits[0].cn0_dbhz_est)
                && hits[0].cn0_dbhz_est > 0.0f);
    }

  /* reset drains the ring and clears the accumulator. */
  dp_correlator_reset (b);

  free (burst);
  dp_correlator_destroy (b);
  dp_correlator_destroy (NULL); /* must not crash */

  /* ── state round-trip: split a stream across two engines
   * ───────────────── A fresh engine + the state blob must reproduce an
   * uninterrupted run exactly — the elastic-resume (pod handoff)
   * guarantee. */
  {
    dp_correlator_state_t *ra = burst_from_code (CODE7, 7, 8, spc, crate, 20.0,
                                                 0.0, 1e-2, 0.9, 0, 0.0);
    DP_CHECK (ra != NULL);
    if (ra)
      {
        DP_CHECK (dp_correlator_configure_search_raw (ra, 8, 1, NULL)
                  == 0);                  /* pin nc=1 */
        const size_t rn  = ra->search->n; /* frame size (ny*nx)            */
        const size_t L3  = 3 * rn + 5;    /* 3 full frames + a partial tail */
        const size_t cut = rn + rn / 2;   /* split mid-frame (1.5 frames)   */
        const double rf  = 1.0 / (double)rn; /* Doppler bin u=1 (rf*rn = 1)  */

        float _Complex *s = malloc (L3 * sizeof (float _Complex));
        for (size_t k = 0; k < L3; k++)
          {
            double ph = 2.0 * PI * rf * (double)k;
            s[k] = s0d[k % nx] * (float _Complex) (cos (ph) + I * sin (ph));
          }

        /* Run A — uninterrupted. */
        dp_correlator_hit_t hA[8];
        size_t              nA = dp_correlator_push (ra, s, L3, hA, 8);

        /* Run B — engine1 takes [0,cut), hands its state to a fresh
         * engine2 which takes [cut,L3). */
        dp_correlator_state_t *r1 = burst_from_code (
            CODE7, 7, 8, spc, crate, 20.0, 0.0, 1e-2, 0.9, 0, 0.0);
        dp_correlator_state_t *r2 = burst_from_code (
            CODE7, 7, 8, spc, crate, 20.0, 0.0, 1e-2, 0.9, 0, 0.0);
        DP_CHECK (r1 && r2);
        if (r1 && r2)
          {
            DP_CHECK (dp_correlator_configure_search_raw (r1, 8, 1, NULL)
                      == 0);
            DP_CHECK (dp_correlator_configure_search_raw (r2, 8, 1, NULL)
                      == 0);
            dp_correlator_hit_t hB[8];
            size_t              nB = dp_correlator_push (r1, s, cut, hB, 8);

            size_t cb   = dp_correlator_state_bytes (r1);
            void  *blob = malloc (cb);
            dp_correlator_get_state (r1, blob);
            DP_CHECK (dp_correlator_set_state (r2, blob) == DP_OK);
            /* standard envelope: a magic-clobbered blob is rejected
             * directly, r2 left untouched (validate runs before any
             * mutation). */
            ((char *)blob)[0] ^= (char)0xFF;
            DP_CHECK (dp_correlator_set_state (r2, blob) == DP_ERR_INVALID);
            ((char *)blob)[0] ^= (char)0xFF;

            nB += dp_correlator_push (r2, s + cut, L3 - cut, hB + nB, 8 - nB);

            DP_CHECK (nA == 3 && nB == nA); /* both see all 3 full frames */
            for (size_t i = 0; i < nA && i < nB; i++)
              {
                DP_CHECK (hA[i].row == hB[i].row);
                DP_CHECK (hA[i].col == hB[i].col);
                DP_CHECK (fabsf (hA[i].peak_mag - hB[i].peak_mag) < 1e-5f);
                DP_CHECK (fabsf (hA[i].test_stat - hB[i].test_stat) < 1e-5f);
                DP_CHECK (fabsf (hA[i].cn0_dbhz_est - hB[i].cn0_dbhz_est)
                          < 1e-5f);
              }
            free (blob);
          }
        dp_correlator_destroy (r1);
        dp_correlator_destroy (r2);
        free (s);
      }
    dp_correlator_destroy (ra);
  }

  /* dp_correlator_run pure-transducer round-trip at two explicitly pinned
   * grids: n_noncoh_pin == 1 (coherent-only) and > 1, the latter
   * covering the nc_surface serialize/restore paths. */
  (void)_acq_run_roundtrip (s0d, nx, spc, crate, 20.0, 1);
  (void)_acq_run_roundtrip (s0d, nx, spc, crate, 30.0, 8);

  (void)_acq_cn0_calibration ();
  (void)_acq_configure_search_raw_check ();
  (void)_acq_template_check ();
  (void)_acq_doppler_rate_check ();
  (void)_acq_rate_hypotheses_check ();
  (void)_acq_rate_auto_check ();
  (void)_acq_cell_corr_grid_check ();
  (void)_acq_burst_pd_check ();
  (void)_acq_half_bin_check ();
  (void)_acq_band_edge_check ();
  (void)_acq_band_mask_check ();
  (void)_acq_pfa_split_check ();
  (void)_acq_searched_bins_boundary_check ();
  (void)_test_peak_zone ();
  (void)_acq_wideband_check ();
  (void)_acq_wideband_coherent_center_check ();
  (void)_acq_wideband_default_depth_check ();
  (void)_acq_tiled_burst_offcentre_check ();
  (void)_acq_tile_alias_hop_check ();
  (void)_acq_tile_alias_fanned_check ();
  (void)_acq_hit_chip_phase_check ();
  (void)_acq_ramp_odd_period_check ();
  (void)_acq_map_equivalence_check ();
  (void)_acq_set_state_carrier_check ();
  (void)_search_epochs_early_check ();
  (void)_search_fan_gate_check ();
  (void)_search_strips_check ();
  (void)_surface_complex_lifetime_check ();
  (void)_acq_wideband_coverage_check ();
  (void)_acq_chunk_invariance_check ();
  (void)_acq_resume_check ();
  (void)_dwell_ends_in_check ();
  (void)_acq_continuous_check ();

  /* ── samples_consumed: a per-hit anchor, not a per-call one
   * ───────────
   *
   * dp_correlator_hit_t::samples_consumed is documented as "the raw sample
   * offset (since this engine's own stream start) this detection's epoch
   * ended at ... the per-hit anchor a caller needs to derive a precise
   * timestamp instead of reusing one message-level timestamp for every
   * hit -- a single push() call spanning multiple epochs can emit
   * several hits at different sample offsets."
   *
   * That is a specific claim about the SHAPE of the answer, and it had
   * zero mentions in this file and zero in test_acq.py. The failure it
   * guards against is quiet and plausible: stamping every hit from one
   * call with the same offset still produces detections in the right
   * place, and only a caller correlating hits to wall-clock would ever
   * notice.
   *
   * One push, many epochs, and the offsets must be strictly increasing
   * and land on epoch boundaries. */
  {
    const size_t           sf = 7, spcl = 2, nxl = sf * spcl;
    dp_correlator_state_t *a = burst_from_code (CODE7, sf, 8, spcl, 1.0e6,
                                                60.0, 0.0, 1e-2, 0.9, 0, 0.0);
    DP_CHECK (a != NULL);
    if (a)
      {
        const size_t    eps = 24;
        float _Complex *x   = malloc (eps * nxl * sizeof *x);
        DP_CHECK (x != NULL);
        if (x)
          {
            for (size_t k = 0; k < eps * nxl; k++)
              {
                uint8_t chip = CODE7[((k % nxl) / spcl) % sf];
                x[k]         = (chip & 1u) ? -1.0f : 1.0f;
              }
            /* Pinned for the same reason as the noise-mode section
               below: an auto-sized n_noncoh > 1 makes one dump span
               several frames, and the anchor stride would then be a
               multiple of that rather than of a->n. Pinning makes the
               stride claim exact instead of approximately right. */
            DP_CHECK (dp_correlator_configure_search_raw (a, 8, 1, NULL) == 0);
            dp_correlator_hit_t hits[32];
            size_t nh = dp_correlator_push (a, x, eps * nxl, hits, 32);
            DP_CHECK (nh >= 2); /* several epochs in ONE call */
            for (size_t i = 1; i < nh; i++)
              {
                /* strictly increasing -- not one stamp reused */
                DP_CHECK (hits[i].samples_consumed
                          > hits[i - 1].samples_consumed);
                /* and the stride is a whole number of frames */
                uint64_t d
                    = hits[i].samples_consumed - hits[i - 1].samples_consumed;
                DP_CHECK (d % (uint64_t)a->search->n == 0);
              }
            if (nh >= 1)
              {
                /* the first anchor is one frame in, not zero */
                DP_CHECK (hits[0].samples_consumed >= (uint64_t)a->search->n);
                /* and no anchor runs past what was pushed */
                DP_CHECK (hits[nh - 1].samples_consumed
                          <= (uint64_t)(eps * nxl));
              }
            free (x);
          }
        dp_correlator_destroy (a);
      }
  }

  /* ── noise_mode: four CFAR references, ~15 dB apart
   * ───────────────────
   *
   * The constructor's last argument selects the CFAR noise aggregation
   * (0=mean, 1=median, 2=min, 3=max) and had zero mentions in this file
   * and zero in test_acq.py -- only the default was ever used. noise_est
   * is the denominator of the gating statistic, so the choice moves the
   * effective sensitivity of the whole engine.
   *
   * Measured rather than assumed: on the same burst the statistic spans
   * more than an order of magnitude across the four, because dividing by
   * the smallest reference cell is a far more optimistic detector than
   * dividing by the largest. Asserted as the ORDERING, which is a
   * property of the aggregation and not of the draw: min is the most
   * sensitive, max the least, and mean/median sit between. */
  {
    const size_t    sf = 7, spcl = 2, nxl = sf * spcl, eps = 16;
    float _Complex *x = malloc (eps * nxl * sizeof *x);
    DP_CHECK (x != NULL);
    if (x)
      {
        uint32_t st = 99u;
        for (size_t k = 0; k < eps * nxl; k++)
          {
            uint8_t chip = CODE7[((k % nxl) / spcl) % sf];
            float   s    = (chip & 1u) ? -1.0f : 1.0f;
            /* Named locals, not two draws in one expression: the order
               of the two dp_gauss() calls would be the compiler's, and
               gcc and clang differ -- so the same seed gave a different
               noise realization per toolchain (make tests-ssot). */
            float re = (float)(0.30 * dp_gauss (&st));
            float im = (float)(0.30 * dp_gauss (&st));
            x[k]     = s + re + im * I;
          }
        double stat[4];
        int    have[4] = { 0, 0, 0, 0 };
        for (int m = 0; m < 4; m++)
          {
            dp_correlator_state_t *a = burst_from_code (
                CODE7, sf, 8, spcl, 1.0e6, 55.0, 0.0, 1e-2, 0.9, m, 0.0);
            DP_CHECK (a != NULL);
            if (a)
              {
                /* Pin the grid, for the reason the localization section
                   above already gives: the auto-sizer ascends past
                   n_noncoh = 1 with no caller cap, and at these settings
                   it picks 4 -- so one dump needs 4*n samples and a push
                   sized in epochs quietly produces NO hits in every
                   mode. Measured while writing this, and it reads as
                   "the modes are broken" rather than "the dwell never
                   completed". */
                DP_CHECK (dp_correlator_configure_search_raw (a, 8, 1, NULL)
                          == 0);
                dp_correlator_hit_t hits[16];
                size_t nh = dp_correlator_push (a, x, eps * nxl, hits, 16);
                if (nh >= 1)
                  {
                    stat[m] = hits[0].test_stat;
                    have[m] = 1;
                    DP_CHECK (hits[0].noise_est > 0.0f);
                    DP_CHECK (hits[0].test_stat > 0.0f);
                  }
                dp_correlator_destroy (a);
              }
          }
        /* min divides by the smallest reference cell, so it is the most
           optimistic; mean and median sit between it and max. Only the
           pairs that both produced a hit can be compared -- an
           aggressive enough reference legitimately suppresses detection
           entirely, which is itself the point of offering the choice. */
        if (have[2] && have[0])
          DP_CHECK (stat[2] > stat[0]);
        if (have[2] && have[1])
          DP_CHECK (stat[2] > stat[1]);
        if (have[3] && have[0])
          DP_CHECK (stat[3] <= stat[0]);
        /* At least the default and the most optimistic must detect, or
           the comparison above is vacuous. */
        DP_CHECK (have[0] && have[2]);
        free (x);
      }
  }

  /* ── the peak list's primitive, on a surface built to exercise each
   * rule ──
   */
  {
    /* correlator_private.h's other statics are the engine's; naming them keeps
       the compiler quiet about a header-only helper this test does not
       call. */
    (void)dp_det_ring_create;
    (void)dp_det_cmp_f32_asc;
    enum
    {
      NY = 5,
      NX = 8
    };
    float   surf[NY * NX];
    uint8_t mask[NY * NX];
    for (int k = 0; k < NY * NX; k++)
      surf[k] = 1.0f;
    surf[1 * NX + 2] = 10.0f; /* A                                     */
    surf[1 * NX + 3] = 9.0f;  /* A's shoulder: inside A's zone         */
    surf[2 * NX + 2] = 9.5f;  /* A's shoulder on the next row: inside  */
    surf[3 * NX + 6] = 8.0f;  /* B: its own peak                       */
    surf[4 * NX + 0] = 5.0f;  /* C: under the gate                     */
    dp_det_peak_t out[4];
    memset (mask, 0, sizeof mask);
    size_t n = dp_det_peak_list (surf, NY, NX, 6.0f, 1, 1, mask, out, 4);
    DP_CHECK (n == 2); /* A and B; the shoulders are A's, C is under */
    DP_CHECK (out[0].row == 1 && out[0].col == 2 && out[0].value == 10.0f);
    DP_CHECK (out[1].row == 3 && out[1].col == 6 && out[1].value == 8.0f);
    /* Never more than asked: the same surface, one slot. */
    memset (mask, 0, sizeof mask);
    out[1].value = -1.0f;
    n            = dp_det_peak_list (surf, NY, NX, 6.0f, 1, 1, mask, out, 1);
    DP_CHECK (n == 1 && out[1].value == -1.0f);
    /* Under the gate for everything: nothing, and the strongest cell is
       what the gate refused (so a caller may still read it at gate -1).
     */
    memset (mask, 0, sizeof mask);
    DP_CHECK (dp_det_peak_list (surf, NY, NX, 11.0f, 1, 1, mask, out, 4) == 0);
    memset (mask, 0, sizeof mask);
    DP_CHECK (dp_det_peak_list (surf, NY, NX, -1.0f, 1, 1, mask, out, 1) == 1
              && out[0].value == 10.0f);
    /* The zone is circular on both axes: a peak in the corner (0,0) owns
       the cell diagonally across the wrap, (NY-1, NX-1). */
    for (int k = 0; k < NY * NX; k++)
      surf[k] = 1.0f;
    surf[0]                        = 10.0f;
    surf[(NY - 1) * NX + (NX - 1)] = 9.0f;
    surf[2 * NX + 4]               = 7.0f;
    memset (mask, 0, sizeof mask);
    n = dp_det_peak_list (surf, NY, NX, 6.0f, 1, 1, mask, out, 4);
    DP_CHECK (n == 2 && out[1].row == 2 && out[1].col == 4);
    /* A masked cell is never a candidate, however large: the band mask.
     */
    memset (mask, 0, sizeof mask);
    mask[0] = 1;
    n       = dp_det_peak_list (surf, NY, NX, 6.0f, 1, 1, mask, out, 4);
    DP_CHECK (n == 2 && out[0].row == NY - 1 && out[0].col == NX - 1);
    /* Zero zone: only the cell itself is excluded, so the shoulder
     * lists. */
    for (int k = 0; k < NY * NX; k++)
      surf[k] = 1.0f;
    surf[1 * NX + 2] = 10.0f;
    surf[1 * NX + 3] = 9.0f;
    memset (mask, 0, sizeof mask);
    n = dp_det_peak_list (surf, NY, NX, 6.0f, 0, 0, mask, out, 4);
    DP_CHECK (n == 2 && out[1].col == 3);
  }

  /* ── one peak, NULL mask: the argmax, and the SAME pick as the masked
   * loop (doppler#1208 -- the detector's default path pays for no mask)
   * ──── */
  {
    enum
    {
      NY = 7,
      NX = 10 /* 70 cells: not 1 mod 4, so an unrolled loop has a tail */
    };
    float    surf[NY * NX];
    uint8_t  mask[NY * NX];
    uint32_t rng  = 0x1234567u;
    int      same = 1, ties_seen = 0;
    for (int trial = 0; trial < 200; trial++)
      {
        /* Small integer surfaces so ties are common and the first-max
           rule is exercised, not just the value. */
        for (int k = 0; k < NY * NX; k++)
          {
            surf[k] = (float)(dp_xs32 (&rng) % 5);
          }
        dp_det_peak_t a = { 0 }, b = { 0 }; /* unset if a list is empty */
        memset (mask, 0, sizeof mask);
        size_t na = dp_det_peak_list (surf, NY, NX, -1.0f, 1, 1, mask, &a, 1);
        size_t nb = dp_det_peak_list (surf, NY, NX, -1.0f, 1, 1, NULL, &b, 1);
        if (na != 1 || nb != 1 || a.row != b.row || a.col != b.col
            || a.value != b.value)
          same = 0;
        int dup = 0;
        for (int k = 0; k < NY * NX; k++)
          if (surf[k] == a.value && (size_t)k != a.row * NX + a.col)
            dup = 1;
        ties_seen += dup;
      }
    DP_CHECK_MSG (same, "NULL mask at one peak picks what the masked loop "
                        "picks, ties included");
    DP_CHECK_MSG (ties_seen > 100, "the surfaces actually carried ties");
    /* The gate still ends the list, and an empty surface lists nothing.
     */
    dp_det_peak_t g;
    for (int k = 0; k < NY * NX; k++)
      surf[k] = 1.0f;
    DP_CHECK (dp_det_peak_list (surf, NY, NX, 1.0f, 0, 0, NULL, &g, 1) == 0);
    DP_CHECK (dp_det_peak_list (surf, 0, NX, -1.0f, 0, 0, NULL, &g, 1) == 0);
  }

  /* ── the engine's face: max_peaks bounds, and the held twins in the
   * blob ──
   */
  {
    dp_correlator_state_t *a = dp_correlator_create_continuous (
        CODE7, 7, 4.0 * 1.0e6, 1.0e6, 1000.0, 50.0, 0.0, 1e-3, 0.9, 0, 1, 0.0);
    DP_REQUIRE (a != NULL);
    DP_CHECK (a->max_peaks == 1);
    DP_CHECK (dp_correlator_set_max_peaks (a, 0, NULL) == DP_ERR_INVALID
              && a->max_peaks == 1);
    DP_CHECK (
        dp_correlator_set_max_peaks (a, DP_CORRELATOR_MAX_PEAKS + 1, NULL)
        == DP_ERR_INVALID);
    DP_CHECK (dp_correlator_set_max_peaks (a, 4, NULL) == 0
              && a->max_peaks == 4);
    /* Held twins are running state: they ride the blob and come back. */
    a->n_twins               = 2;
    a->twin_row[0]           = 3;
    a->twin_col[0]           = 11;
    a->twin_row[1]           = 0;
    a->twin_col[1]           = 27;
    dp_correlator_state_t *b = dp_correlator_create_continuous (
        CODE7, 7, 4.0 * 1.0e6, 1.0e6, 1000.0, 50.0, 0.0, 1e-3, 0.9, 0, 1, 0.0);
    DP_REQUIRE (b != NULL && dp_correlator_set_max_peaks (b, 4, NULL) == 0);
    size_t nb   = dp_correlator_state_bytes (a);
    void  *blob = malloc (nb);
    dp_correlator_get_state (a, blob);
    DP_CHECK (dp_correlator_set_state (b, blob) == DP_OK);
    DP_CHECK (b->n_twins == 2 && b->twin_row[0] == 3 && b->twin_col[0] == 11
              && b->twin_row[1] == 0 && b->twin_col[1] == 27);
    /* A blob from a list of another capacity is refused, not resized
     * from. */
    DP_CHECK (dp_correlator_set_max_peaks (b, 2, NULL) == 0);
    DP_CHECK (dp_correlator_set_state (b, blob) == DP_ERR_INVALID);
    free (blob);
    /* set_max_peaks clears the held candidates. */
    DP_CHECK (dp_correlator_set_max_peaks (a, 4, NULL) == 0
              && a->n_twins == 0);
    dp_correlator_destroy (b);
    dp_correlator_destroy (a);
  }

  /* ── observability (docs/design/async-dsss-receiver.md §2.4): probes, the
   * surface tap, its axes
   * ────── A continuous engine tiled over +-200 kHz (3 tiles at 7 chips
   * x 2), one noise-free emitter on tile +1 at code phase 5. Every claim
   * below is one the header makes: the surface's maximum IS the dwell's
   * test statistic; its argmax is the reported cell; the axes are the
   * hand-off's numbers; the sink sees every decim-th dwell; ten records
   * per decided dwell. */
  {
    const size_t           spc = 2, sf = 7, nx = sf * spc;
    const double           crate = 1.0e6;
    dp_correlator_state_t *c     = dp_correlator_create_continuous (
        CODE7, sf, crate * (double)spc, crate, 0.0, 60.0, 200.0e3, 1e-2, 0.9,
        0, 1, 0.0);
    DP_REQUIRE (c != NULL);
    DP_CHECK (c->search->window_bins == 3);
    const size_t rows = c->search->n_surf / c->search->code_bins;
    DP_CHECK (rows == 3); /* rows = tiles at D = 1 */
    dp_tlm_t *t = dp_tlm_create (1 << 12);
    DP_REQUIRE (t != NULL);
    DP_CHECK (dp_correlator_set_telemetry (c, t, "acq", 1, NULL) == DP_OK);
    DP_CHECK (dp_tlm_probe_count (t) == 10);
    DP_CHECK (dp_tlm_probe_id (t, "acq.conc") >= 0);
    DP_CHECK (c->search->keep_surface == 0); /* off until a reader asks */
    acq_obs_sink_t sc = { 0, 0, 0, 0.0f };
    DP_CHECK (dp_correlator_set_surface_sink (c, acq_obs_sink, &sc, 2)
              == DP_OK);
    DP_CHECK (c->search->keep_surface == 1); /* the sink arms the tap */

    /* One emitter: the rolled replica on the carrier of tile +1, which
       is one bin of the epoch-length FFT -- f = 1/nx cycles per sample.
     */
    const size_t    d   = 5;
    const size_t    ndw = 4, per_dwell = c->search->n_noncoh * nx;
    const size_t    n = ndw * per_dwell;
    float _Complex *x = malloc (n * sizeof *x);
    DP_REQUIRE (x != NULL);
    for (size_t k = 0; k < n; k++)
      {
        size_t  q    = k % nx;
        size_t  src  = (q + nx - (d % nx)) % nx;
        uint8_t chip = CODE7[(src / spc) % sf];
        double  ph   = 2.0 * PI * (double)k / (double)nx;
        x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                       * (float _Complex) (cos (ph) + I * sin (ph));
      }
    dp_correlator_hit_t hits[16];
    size_t              nh = dp_correlator_push (c, x, n, hits, 16);
    DP_CHECK (nh >= ndw); /* every dwell lists the emitter */
    DP_CHECK (c->search->dwells == ndw);
    DP_CHECK (c->peak_row == 1 && c->peak_col == d);

    /* Ten records per decided dwell, the hit probe 1 on every one. */
    DP_CHECK (dp_tlm_emitted (t, dp_tlm_probe_id (t, "acq.hit")) == ndw);
    DP_CHECK (dp_tlm_avail (t) == 10 * ndw);
    {
      dp_tlm_rec_t recs[64];
      size_t       nr      = dp_tlm_read (t, 64, recs, 64);
      int          hid     = dp_tlm_probe_id (t, "acq.hit");
      int          sid     = dp_tlm_probe_id (t, "acq.stat");
      int          all_hit = 1, stat_seen = 0;
      for (size_t i = 0; i < nr; i++)
        {
          if (recs[i].probe == (uint16_t)hid && recs[i].value != 1.0f)
            all_hit = 0;
          if (recs[i].probe == (uint16_t)sid && recs[i].value == c->test_stat)
            stat_seen = 1;
        }
      DP_CHECK (nr == 10 * ndw);
      DP_CHECK_MSG (all_hit,
                    "a noise-free emitter fires the gate every dwell");
      DP_CHECK_MSG (stat_seen, "the stat probe carries test_stat itself");
    }

    /* The surface: the gate's units, the reported cell, the same dwell.
     */
    float *s = malloc (c->search->n_surf * sizeof *s);
    DP_REQUIRE (s != NULL);
    DP_CHECK (dp_correlator_surface (c, s, c->search->n_surf - 1)
              == 0); /* too small */
    DP_CHECK (dp_correlator_surface (c, s, c->search->n_surf)
              == c->search->n_surf);
    DP_CHECK (c->search->surface_at == c->search->samples_consumed);
    size_t am = 0;
    for (size_t k = 1; k < c->search->n_surf; k++)
      if (s[k] > s[am])
        am = k;
    /* To a float rounding: the SIMD build's fast-math may normalise the
       surface with a reciprocal where the statistic took a divide. */
    DP_CHECK_MSG (fabsf (s[am] - c->test_stat) <= 4.0f * FLT_EPSILON * s[am],
                  "the surface's maximum is the dwell's test statistic");
    DP_CHECK (am / nx == c->peak_row && am % nx == c->peak_col);
    DP_CHECK_MSG (c->search->peak_conc > 0.5f,
                  "one clean emitter: concentrated");
    /* The complex intermediates
       (docs/design/async-dsss-receiver-measurements.md §12.21). This
       engine decides on
       seven looks, so its dwell is a power sum and the complex surface
       rightly reads 0; a coherent engine's is the same cells before the
       magnitude -- its modulus the gate's own `mag_buf` to a rounding,
       its maximum the reported cell -- and at D = 1 no block is
       gathered. */
    {
      float _Complex     *sc = malloc (c->search->n_surf * sizeof *sc);
      dp_correlator_hit_t own[16]; /* not `hits`: a later check reads it */
      DP_REQUIRE (sc != NULL);
      DP_CHECK (c->search->n_noncoh > 1);
      DP_CHECK (dp_correlator_surface_complex (c, sc, c->search->n_surf) == 0);
      /* 80 dB-Hz: 70 did until the model priced the CFAR reference
         (doppler#1501); a 7-chip code's sidelobes fill it, and 75 is the
         first design point one look meets. */
      dp_correlator_state_t *cc = dp_correlator_create_continuous (
          CODE7, sf, crate * (double)spc, crate, 0.0, 80.0, 200.0e3, 1e-2, 0.9,
          0, 1, 0.0);
      DP_REQUIRE (cc != NULL);
      DP_REQUIRE_MSG (cc->search->n_noncoh == 1
                          && cc->search->n_surf == c->search->n_surf,
                      "80 dB-Hz sizes one look on the same grid");
      DP_CHECK (dp_correlator_surface_complex (cc, sc, c->search->n_surf)
                == 0); /* no dwell */
      (void)dp_correlator_push (cc, x, nx, own, 16);
      DP_CHECK (cc->search->dwells == 1);
      DP_CHECK (dp_correlator_surface_complex (cc, sc, c->search->n_surf - 1)
                == 0);
      DP_CHECK (dp_correlator_surface_complex (cc, sc, c->search->n_surf)
                == c->search->n_surf);
      size_t cam     = 0;
      int    modulus = 1;
      for (size_t k = 0; k < c->search->n_surf; k++)
        {
          if (cabsf (sc[k]) > cabsf (sc[cam]))
            cam = k;
          if (fabsf (cabsf (sc[k]) - cc->mag_buf[k])
              > 4.0f * FLT_EPSILON * cc->mag_buf[k] + 1e-6f)
            modulus = 0;
        }
      DP_CHECK_MSG (modulus, "|surface_complex| is the magnitude surface");
      DP_CHECK (cam / nx == cc->peak_row && cam % nx == cc->peak_col);
      float _Complex one[2];
      DP_CHECK (dp_correlator_block_prompt (cc, 0, cc->peak_col, one, 2) == 0);
      DP_CHECK (dp_correlator_block_raw (cc, one, 2) == 0);
      dp_correlator_destroy (cc);
      free (sc);
    }
    /* The block taps on a block-coherent engine: a baseband emitter
       (tile 0's centre) at code phase d for D whole epochs. The raw
       block is the samples as pushed; the prompt column at (0, d) is D
       equal values, phase-continuous; a partial block reads 0 and a
       whole one again does not; indices out of range read 0. */
    {
      dp_correlator_state_t *bc = dp_correlator_create_continuous (
          CODE7, sf, crate * (double)spc, crate, 0.0, 70.0, 200.0e3, 1e-2, 0.9,
          0, 7, 0.0);
      dp_correlator_hit_t own[16];
      DP_REQUIRE (bc != NULL);
      const size_t D = bc->search->coherent_bins;
      DP_REQUIRE_MSG (D > 1 && bc->search->blk_raw != NULL,
                      "code_only_epochs 7: a depth");
      float _Complex *xb = malloc (D * nx * sizeof *xb);
      float _Complex *rb = malloc (D * nx * sizeof *rb);
      float _Complex *pb = malloc (D * sizeof *pb);
      DP_REQUIRE (xb && rb && pb);
      for (size_t k = 0; k < D * nx; k++)
        {
          size_t  q    = k % nx;
          size_t  src  = (q + nx - (d % nx)) % nx;
          uint8_t chip = CODE7[(src / spc) % sf];
          xb[k]        = (chip & 1u) ? -1.0f : 1.0f;
        }
      DP_CHECK (dp_correlator_block_raw (bc, rb, D * nx)
                == 0); /* nothing yet */
      (void)dp_correlator_push (bc, xb, D * nx, own, 16);
      DP_CHECK (dp_correlator_block_raw (bc, rb, D * nx - 1)
                == 0); /* too small */
      DP_CHECK (dp_correlator_block_raw (bc, rb, D * nx) == D * nx);
      int same = 1;
      for (size_t k = 0; k < D * nx; k++)
        if (rb[k] != xb[k])
          same = 0;
      DP_CHECK_MSG (same, "the raw block is the samples as pushed");
      DP_CHECK (dp_correlator_block_prompt (bc, 0, d, pb, D - 1) == 0);
      DP_CHECK (
          dp_correlator_block_prompt (bc, bc->search->window_bins, d, pb, D)
          == 0);
      DP_CHECK (dp_correlator_block_prompt (bc, 0, nx, pb, D) == 0);
      DP_CHECK (dp_correlator_block_prompt (bc, 0, d, pb, D) == D);
      int flat = 1;
      for (size_t k = 1; k < D; k++)
        if (cabsf (pb[k] - pb[0]) > 1e-3f * cabsf (pb[0]))
          flat = 0;
      DP_CHECK_MSG (flat && cabsf (pb[0]) > 0.0f,
                    "the prompt column is D equal, phase-continuous values");
      /* The emitter's column is the largest over every column of the
         tile: a read off by even one cell is half a chip down. */
      float _Complex off[16];
      int largest = 1;
      for (size_t j = 0; j < nx; j++)
        {
          DP_CHECK (dp_correlator_block_prompt (bc, 0, j, off, 16) == D);
          if (j != d && cabsf (off[0]) >= 0.9f * cabsf (pb[0]))
            largest = 0;
        }
      DP_CHECK_MSG (largest, "column d is the prompt: every other column "
                             "reads under 0.9 of it");
      (void)dp_correlator_push (bc, xb, nx, own, 16); /* one epoch: partial */
      DP_CHECK (dp_correlator_block_prompt (bc, 0, d, pb, D) == 0);
      DP_CHECK (dp_correlator_block_raw (bc, rb, D * nx) == 0);
      (void)dp_correlator_push (bc, xb + nx, (D - 1) * nx, own,
                                16); /* whole */
      DP_CHECK (dp_correlator_block_prompt (bc, 0, d, pb, D) == D);
      free (pb);
      free (rb);
      free (xb);
      dp_correlator_destroy (bc);
    }
    /* Its axes are the hand-off's numbers for the same cell. */
    dp_correlator_handoff_t ho;
    dp_correlator_build_handoff (c, &hits[0], sf, &ho);
    double hz[3], chips[14];
    DP_CHECK (dp_correlator_surface_doppler_hz (c, hz, 2)
              == 0); /* too small */
    DP_CHECK (dp_correlator_surface_doppler_hz (c, hz, rows) == rows);
    DP_CHECK (dp_correlator_surface_chip_phase (c, chips, nx) == nx);
    DP_CHECK_MSG (hz[c->peak_row] == ho.doppler_hz_est,
                  "the Doppler axis is the hand-off's estimate");
    DP_CHECK (hz[1] == crate / (double)sf && hz[2] == -hz[1]);
    DP_CHECK_MSG (chips[c->peak_col] == ho.chip_phase,
                  "the chip-phase axis is the hand-off's phase");
    /* The sink saw dwells 2 and 4, this shape, this surface. */
    DP_CHECK (sc.calls == ndw / 2);
    DP_CHECK (sc.rows == rows && sc.cols == nx);
    DP_CHECK (fabsf (sc.last_max - c->test_stat)
              <= 4.0f * FLT_EPSILON * sc.last_max);

    /* Detach the sink and the probes: nothing more is written or kept.
     */
    DP_CHECK (dp_correlator_set_surface_sink (c, NULL, NULL, 0) == DP_OK);
    DP_CHECK (dp_correlator_set_telemetry (c, NULL, NULL, 1, NULL) == DP_OK);
    c->search->keep_surface = 0;
    dp_correlator_reset (c);
    DP_CHECK (c->search->surface_at == 0 && c->search->dwells == 0);
    DP_CHECK (dp_correlator_surface (c, s, c->search->n_surf)
              == 0); /* nothing kept */
    (void)dp_correlator_push (c, x, per_dwell, hits, 16);
    DP_CHECK (c->search->dwells == 1);
    DP_CHECK (dp_correlator_surface (c, s, c->search->n_surf)
              == 0); /* still off */
    DP_CHECK (dp_tlm_avail (t) == 0 && sc.calls == ndw / 2);
    /* An emitter halfway between two tiles straddles them (0.5 bins:
       tiles 0 and +1 share it): its main lobe is both, so the
       concentration must not charge it for its own scalloping -- the
       lobe over the column, not the cell over the column. */
    {
      dp_correlator_reset (c);
      for (size_t k = 0; k < per_dwell; k++)
        {
          size_t  q    = k % nx;
          size_t  src  = (q + nx - (d % nx)) % nx;
          uint8_t chip = CODE7[(src / spc) % sf];
          double  ph   = 2.0 * PI * 0.5 * (double)k / (double)nx;
          x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                         * (float _Complex) (cos (ph) + I * sin (ph));
        }
      (void)dp_correlator_push (c, x, per_dwell, hits, 16);
      DP_CHECK (c->peak_col == d);
      DP_CHECK_MSG (c->search->peak_conc > 0.8f,
                    "a half-tile straddle is one main lobe, not splatter");
    }

    /* A restored engine has decided nothing since the restore. */
    c->search->keep_surface = 1;
    (void)dp_correlator_push (c, x, per_dwell, hits, 16);
    DP_CHECK (c->search->surface_at != 0);
    {
      size_t nb   = dp_correlator_state_bytes (c);
      void  *blob = malloc (nb);
      dp_correlator_get_state (c, blob);
      DP_CHECK (dp_correlator_set_state (c, blob) == DP_OK);
      DP_CHECK (c->search->surface_at == 0);
      free (blob);
    }
    /* A full probe table refuses the attach whole; the engine stays off.
     */
    dp_tlm_t *full = dp_tlm_create (1 << 8);
    DP_REQUIRE (full != NULL);
    for (size_t i = 0; dp_tlm_probe_count (full) < DP_TLM_MAX_PROBES - 3; i++)
      {
        char nm[DP_TLM_NAME_MAX];
        (void)snprintf (nm, sizeof nm, "pad.%zu", i);
        (void)dp_tlm_probe (full, nm, 1);
      }
    const size_t n_pad = dp_tlm_probe_count (full);
    DP_CHECK (dp_correlator_set_telemetry (c, full, "acq", 1, NULL)
              == DP_ERR_INVALID);
    DP_CHECK (c->search->tlm.ctx == NULL);
    /* Nothing registered: the refused attach used to leave its first three
       names behind in the caller's table (#2647). */
    DP_CHECK (dp_tlm_probe_count (full) == n_pad);
    /* ... and a refused RE-attach leaves the previous attachment whole
       (#2647). The table has room for three of the ten probes: the old
       attach registered those three on `full` and overwrote the first
       three ids with full's, while ctx stayed on `t`, so later emits went
       to t's records under full's ids. Now nothing registers on `full`
       and every id is still t's. */
    DP_REQUIRE (dp_correlator_set_telemetry (c, t, "acq", 1, NULL) == DP_OK);
    const dp_correlator_tlm_t before = c->search->tlm;
    const size_t              n_full = dp_tlm_probe_count (full);
    DP_CHECK (dp_correlator_set_telemetry (c, full, "acq", 1, NULL)
              == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_count (full) == n_full);
    DP_CHECK (memcmp (&before, &c->search->tlm, sizeof before) == 0);
    DP_CHECK (c->search->tlm.ctx == t);
    /* A decim of 0 is refused the same way, before anything registers. */
    DP_CHECK (dp_correlator_set_telemetry (c, full, "acq", 0, NULL)
              == DP_ERR_INVALID);
    DP_CHECK (memcmp (&before, &c->search->tlm, sizeof before) == 0);
    DP_CHECK (dp_correlator_set_telemetry (c, NULL, NULL, 1, NULL) == DP_OK);
    dp_tlm_destroy (full);
    free (s);
    free (x);
    dp_tlm_destroy (t);
    dp_correlator_destroy (c);
  }

  /* ── block-coherent depth inside the tiles
   * (docs/design/async-dsss-receiver.md §2.1, docs/design/acq-surface.md
   * §4)
   * ─────────── A continuous engine tiled over +-200 kHz (3 tiles at 7
   * chips x 2) with a 7-epoch pure-code window: D = (7+1)/2 = 4 epochs
   * per block, 4 rows per tile, one combined Doppler grid of 12 native
   * bins (24 interpolated rows) of chip_rate/(sf*4). Pinned: the depth's
   * two bounds; where an emitter one row above tile +1 is reported and
   * what the hand-off makes of it; the CFAR cell count; a mid-block
   * state split; and a block that straddles a data transition -- a low
   * concentration at the same code phase, as
   * docs/design/async-dsss-receiver.md §2.4 promises. */
  {
    const size_t spc = 2, sf = 7, nx = sf * spc, tiles = 3, D = 4;
    const double crate = 1.0e6, f_epoch = crate / (double)sf;
    /* The window bound, and the rate bound below it. */
    dp_correlator_state_t *w1 = dp_correlator_create_continuous (
        CODE7, sf, crate * (double)spc, crate, 0.0, 60.0, 200.0e3, 1e-2, 0.9,
        0, 1, 0.0);
    dp_correlator_state_t *w7 = dp_correlator_create_continuous (
        CODE7, sf, crate * (double)spc, crate, 0.0, 60.0, 200.0e3, 1e-2, 0.9,
        0, 7, 0.0);
    DP_REQUIRE (w1 && w7);
    DP_CHECK_MSG (w7->search->n_noncoh < w1->search->n_noncoh,
                  "the depth buys looks: fewer non-coherent dwells at D = 4");
    /* f_epoch/sqrt(2*rate) = 2.9 at this rate: the drift bound wins */
    const double           rate = f_epoch * f_epoch / (2.0 * 2.9 * 2.9);
    dp_correlator_state_t *wr   = dp_correlator_create_continuous (
        CODE7, sf, crate * (double)spc, crate, 0.0, 60.0, 200.0e3, 1e-2, 0.9,
        0, 7, rate);
    DP_REQUIRE (w1 && w7 && wr);
    DP_CHECK (w1->search->coherent_bins == 1 && w1->search->blk_raw == NULL);
    DP_CHECK_MSG (w7->search->coherent_bins == D,
                  "D = (code_only_epochs + 1) / 2");
    DP_CHECK_MSG (wr->search->coherent_bins == 2, "the Doppler rate bounds D");
    /* Both bounds are ceilings, and D runs at the largest 7-smooth length
       under them (dp_fft_smooth_floor(), #1247): a window of 25 epochs
       gives (25+1)/2 = 13, which runs as 12. */
    {
      dp_correlator_state_t *w25 = dp_correlator_create_continuous (
          CODE7, sf, crate * (double)spc, crate, 0.0, 60.0, 200.0e3, 1e-2, 0.9,
          0, 25, 0.0);
      DP_REQUIRE (w25 != NULL);
      DP_CHECK_MSG (w25->search->coherent_bins == 12,
                    "13 runs as 7-smooth 12");
      dp_correlator_destroy (w25);
    }
    /* The operating points on a 1023-chip code, 2 samples a chip, under
       500 Hz/s: 5 Mcps's window of 813 epochs and rate bound give 154,
       which runs as 150; the async-DSSS design point (3.069 Mcps, rate
       bound 94.9) gives 94 = 2 x 47, which runs as 90. Sabotage: drop the
       round-down in acq_block_depth() -> both red. */
    {
      static uint8_t code1023[1023];
      uint32_t       st = 7u;
      for (size_t k = 0; k < 1023; k++)
        code1023[k] = (uint8_t)(dp_xs32 (&st) & 1u);
      dp_correlator_state_t *op5 = dp_correlator_create_continuous (
          code1023, 1023, 2.0 * 5.0e6, 5.0e6, 0.0, 45.0, 0.0, 1e-2, 0.9, 0,
          813, 500.0);
      dp_correlator_state_t *spec = dp_correlator_create_continuous (
          code1023, 1023, 2.0 * 3.069e6, 3.069e6, 0.0, 45.0, 0.0, 1e-2, 0.9, 0,
          999, 500.0);
      DP_REQUIRE (op5 != NULL && spec != NULL);
      DP_CHECK_MSG (op5->search->coherent_bins == 150,
                    "154 runs as 7-smooth 150");
      DP_CHECK_MSG (spec->search->coherent_bins == 90,
                    "94 runs as 7-smooth 90");
      dp_correlator_destroy (op5);
      dp_correlator_destroy (spec);
    }
    DP_CHECK (dp_correlator_create_continuous (CODE7, sf, crate * (double)spc,
                                               crate, 0.0, 60.0, 200.0e3, 1e-2,
                                               0.9, 0, 0, 0.0)
              == NULL); /* code_only_epochs < 1 */
    DP_CHECK (dp_correlator_create_continuous (CODE7, sf, crate * (double)spc,
                                               crate, 0.0, 60.0, 200.0e3, 1e-2,
                                               0.9, 0, 7, -1.0)
              == NULL); /* a negative rate */
    dp_correlator_destroy (w1);
    dp_correlator_destroy (wr);

    dp_correlator_state_t *c = w7;
    DP_CHECK (c->search->window_bins == tiles && c->search->interp == 2);
    DP_CHECK (c->search->n == tiles * D * nx
              && c->search->n_surf == 2 * c->search->n);
    DP_CHECK (c->search->blk_raw != NULL && c->search->frame_n == nx);
    DP_CHECK_MSG (c->search->searched_bins == tiles * D,
                  "the CFAR counts every row of every tile");
    /* ...and the gate's split is over every one of those rows, all
       interpolated: the maximum ranges over the whole surface. */
    DP_CHECK (band_cells (c, 0) == c->search->n_surf);
    DP_CHECK (
        fabs (c->search->pfa_cell
              - (1.0 - pow (1.0 - 1e-2, 1.0 / (double)c->search->n_surf)))
        < 1e-12);
    DP_CHECK (fabs (c->search->doppler_res_hz - f_epoch / (double)D) < 1e-9);
    /* At 70 dB-Hz the sizer needs one look (measured: 7 at D = 1 and 60
       dB-Hz, 2 at D = 4, 1 at D = 8), so one block is one decision. */
    dp_correlator_destroy (c);
    c = dp_correlator_create_continuous (CODE7, sf, crate * (double)spc, crate,
                                         0.0, 70.0, 200.0e3, 1e-2, 0.9, 0, 7,
                                         0.0);
    DP_REQUIRE (c != NULL);
    DP_CHECK (c->search->n_noncoh == 1 && c->search->coherent_bins == D);

    /* One emitter, one row above the centre of tile +1: (1 + 1/D) bins
       of the epoch-length FFT. On the combined grid that is bin 1*D + 1
       = 5. */
    const size_t    d    = 5;
    const size_t    nblk = 3, per_blk = D * nx, n = nblk * per_blk;
    const double    f_bins = 1.0 + 1.0 / (double)D;
    float _Complex *x      = malloc (n * sizeof *x);
    DP_REQUIRE (x != NULL);
    for (size_t k = 0; k < n; k++)
      {
        size_t  q    = k % nx;
        size_t  src  = (q + nx - (d % nx)) % nx;
        uint8_t chip = CODE7[(src / spc) % sf];
        double  ph   = 2.0 * PI * f_bins * (double)k / (double)nx;
        x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                       * (float _Complex) (cos (ph) + I * sin (ph));
      }
    dp_correlator_hit_t hits[16];
    size_t              nh = dp_correlator_push (c, x, n, hits, 16);
    DP_CHECK_MSG (nh == nblk, "one decision per whole block, none mid-block");
    DP_CHECK (c->search->dwells == nblk && c->search->blk_epoch == 0);
    DP_CHECK_MSG (hits[0].row == 1 * D + 1,
                  "the combined grid: tile * D + row, in FFT order");
    DP_CHECK (hits[0].col == d);
    dp_correlator_handoff_t ho;
    dp_correlator_build_handoff (c, &hits[0], sf, &ho);
    DP_CHECK_MSG (fabs (ho.doppler_hz_est - f_bins * f_epoch) < 1e-6,
                  "the hand-off folds over tiles * D and scales by f_epoch/D");
    /* The surface axis agrees with the hand-off at the reported row. */
    double *hz = malloc ((c->search->n_surf / nx) * sizeof *hz);
    DP_REQUIRE (hz != NULL);
    DP_CHECK (dp_correlator_surface_doppler_hz (c, hz, c->search->n_surf / nx)
              == c->search->n_surf / nx);
    DP_CHECK (fabs (hz[hits[0].row * c->search->interp] - ho.doppler_hz_est)
              < 1e-9);
    const float aligned_mag  = c->peak_mag;
    const float aligned_conc = c->search->peak_conc;
    DP_CHECK_MSG (aligned_conc > 0.8f, "an aligned block: one main lobe");

    /* The same emitter one row BELOW tile +1's centre: (1 - 1/D) bins,
       bin 1*D - 1 = 3 on the combined grid. A tile-major layout without
       the fold would put a negative row at the tile's far end (native
       row 7); the one grid keeps it adjacent to the centre. */
    {
      const double f_neg = 1.0 - 1.0 / (double)D;
      dp_correlator_reset (c);
      for (size_t k = 0; k < per_blk; k++)
        {
          size_t  q    = k % nx;
          size_t  src  = (q + nx - (d % nx)) % nx;
          uint8_t chip = CODE7[(src / spc) % sf];
          double  ph   = 2.0 * PI * f_neg * (double)k / (double)nx;
          x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                         * (float _Complex) (cos (ph) + I * sin (ph));
        }
      dp_correlator_hit_t hn[4];
      DP_CHECK (dp_correlator_push (c, x, per_blk, hn, 4) >= 1);
      DP_CHECK_MSG (hn[0].row == 1 * D - 1,
                    "a negative row folds next to its tile's centre");
      dp_correlator_build_handoff (c, &hn[0], sf, &ho);
      DP_CHECK (fabs (ho.doppler_hz_est - f_neg * f_epoch) < 1e-6);
      /* And on tile -1 (index 2), one row below its centre: (-1 - 1/D)
         bins, bin -D - 1 = -5, i.e. tiles*D - 5 = 7 in FFT order -- both
         folds move this one. */
      const double f_nt = -1.0 - 1.0 / (double)D;
      dp_correlator_reset (c);
      for (size_t k = 0; k < per_blk; k++)
        {
          size_t  q    = k % nx;
          size_t  src  = (q + nx - (d % nx)) % nx;
          uint8_t chip = CODE7[(src / spc) % sf];
          double  ph   = 2.0 * PI * f_nt * (double)k / (double)nx;
          x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                         * (float _Complex) (cos (ph) + I * sin (ph));
        }
      DP_CHECK (dp_correlator_push (c, x, per_blk, hn, 4) >= 1);
      DP_CHECK_MSG (hn[0].row == tiles * D - D - 1,
                    "a negative tile's negative row folds to the grid's end");
      dp_correlator_build_handoff (c, &hn[0], sf, &ho);
      DP_CHECK (fabs (ho.doppler_hz_est - f_nt * f_epoch) < 1e-6);
      for (size_t k = 0; k < n; k++) /* back to the row-above emitter */
        {
          size_t  q    = k % nx;
          size_t  src  = (q + nx - (d % nx)) % nx;
          uint8_t chip = CODE7[(src / spc) % sf];
          double  ph   = 2.0 * PI * f_bins * (double)k / (double)nx;
          x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                         * (float _Complex) (cos (ph) + I * sin (ph));
        }
    }

    /* A mid-block state split resumes bit-for-bit: engine A runs 1.5
       blocks, its state moves to B, both finish; the same hits. */
    {
      dp_correlator_state_t *b = dp_correlator_create_continuous (
          CODE7, sf, crate * (double)spc, crate, 0.0, 70.0, 200.0e3, 1e-2, 0.9,
          0, 7, 0.0);
      DP_REQUIRE (b != NULL);
      dp_correlator_reset (c);
      const size_t        cut = per_blk + per_blk / 2;
      dp_correlator_hit_t ha[16], hb[16];
      size_t              na = dp_correlator_push (c, x, cut, ha, 16);
      DP_CHECK (na == 1 && c->search->blk_epoch == D / 2);
      size_t nb   = dp_correlator_state_bytes (c);
      void  *blob = malloc (nb);
      DP_REQUIRE (blob != NULL);
      /* The block's raw epochs ride in the blob (v8): the map runs on
         them at the block's end, so they are all a resumed engine needs. */
      DP_CHECK (nb >= D * c->search->code_bins * sizeof (float _Complex));
      dp_correlator_get_state (c, blob);
      DP_CHECK (dp_correlator_set_state (b, blob) == DP_OK);
      DP_CHECK (b->search->blk_epoch == D / 2);
      na += dp_correlator_push (c, x + cut, n - cut, ha + na, 16 - na);
      size_t nb2 = dp_correlator_push (b, x + cut, n - cut, hb, 16);
      DP_CHECK_MSG (na == nblk && nb2 == nblk - 1,
                    "the resumed engine finishes the block it was given");
      for (size_t i = 0; i < nb2; i++)
        {
          DP_CHECK (hb[i].row == ha[i + 1].row);
          DP_CHECK (hb[i].col == ha[i + 1].col);
          DP_CHECK (hb[i].peak_mag == ha[i + 1].peak_mag);
        }
      ((uint8_t *)blob)[0] ^= 0xFFu;
      DP_CHECK (dp_correlator_set_state (b, blob) == DP_ERR_INVALID);
      free (blob);
      dp_correlator_destroy (b);
    }

    /* A block that straddles a data transition: the sign flips halfway,
       and the emitter's energy leaves its row for the others of its
       column -- weaker, spread, at the same code phase. */
    {
      dp_correlator_reset (c);
      for (size_t k = 0; k < per_blk; k++)
        if (k >= per_blk / 2)
          x[k] = -x[k];
      (void)dp_correlator_push (c, x, per_blk, hits, 16);
      DP_CHECK (c->search->dwells == 1);
      DP_CHECK_MSG (c->peak_col == d, "the splatter stays at its code phase");
      DP_CHECK_MSG (c->peak_mag < 0.8f * aligned_mag,
                    "a straddling block is weaker than an aligned one");
      DP_CHECK_MSG (c->search->peak_conc < 0.6f
                        && c->search->peak_conc < aligned_conc,
                    "and spread: the concentration reads it");
    }
    free (hz);
    free (x);
    dp_correlator_destroy (c);
  }

  /* ── the roll per thread (docs/design/acq-surface.md §13): bit-identical
   * at any count
   * ──── The tiled block engine of the section above with TWO emitters
   * -- the same one, and a weaker one on another tile at another code
   * phase, a list of four to take both -- the surface and the hits at 1,
   * 2, 4 and 8 threads: byte for byte the same, since every tile owns
   * its rows and its scratch, and every per-cell pass after the fan (the
   * magnitude, the reference, each scan of the list) runs per chunk of
   * whole rows into a slot of its own and merges in chunk order (#1243),
   * the chunk count the grid's, never the pool's (#3047). A block of
   * D > 1 epochs fans finer than its tiles, so 4 and 8 threads run more
   * workers than the 3 tiles: the comparison covers a pool larger than
   * the tile count. The second
   * emitter is what makes the list's second scan -- a fanned pick over
   * the working mask -- part of the comparison. And the pool's
   * lifecycle: a tiled continuous engine starts one at its first push, a
   * burst engine has none until asked, one tile at D = 1 never has one,
   * set_threads starts and re-sizes it. */
  {
    const size_t           spc = 2, sf = 7, nx = sf * spc, D = 4;
    const double           crate = 1.0e6;
    dp_correlator_state_t *c     = dp_correlator_create_continuous (
        CODE7, sf, crate * (double)spc, crate, 0.0, 70.0, 200.0e3, 1e-2, 0.9,
        0, 7, 0.0);
    DP_REQUIRE (c != NULL);
    DP_CHECK (c->search->window_bins == 3 && c->search->coherent_bins == D);
    DP_REQUIRE (dp_correlator_set_max_peaks (c, 4, NULL) == 0);
    DP_CHECK_MSG (c->search->threads >= 1 && c->pool == NULL,
                  "a tiled engine counts its workers and starts none "
                  "before its first push");
    /* A standalone engine fans its per-epoch stages too (#2775); only a
       composition clears it. Sabotage: create's default 0 -> red. */
    DP_CHECK_MSG (c->search->epoch_fan == 1,
                  "the per-epoch stages fan by default");
    DP_CHECK (c->dd_map != NULL && c->search->map_tiles != NULL);
    dp_correlator_state_t *one = dp_correlator_create_continuous (
        CODE7, sf, crate * (double)spc, crate, 0.0, 70.0, 0.0, 1e-2, 0.9, 0, 1,
        0.0);
    DP_REQUIRE (one != NULL);
    DP_REQUIRE (one->search->window_bins == 1
                && one->search->coherent_bins == 1);
    DP_CHECK_MSG (one->search->threads == 1 && one->pool == NULL,
                  "a single-tile engine at D = 1 runs serially");
    DP_CHECK (dp_correlator_set_threads (one, 4) == DP_OK
              && one->search->threads == 1);
    dp_correlator_destroy (one);
    dp_correlator_state_t *b = burst_from_code (CODE7, sf, 8, spc, crate, 20.0,
                                                0.0, 1e-2, 0.9, 0, 0.0);
    DP_REQUIRE (b != NULL);
    DP_CHECK_MSG (b->search->threads == 1 && b->pool == NULL,
                  "a burst engine runs serially");
    dp_correlator_destroy (b);

    const size_t    nblk = 3, n = nblk * D * nx, d = 5, d2 = 10;
    float _Complex *x   = malloc (n * sizeof *x);
    float          *ref = malloc (c->search->n_surf * sizeof *ref);
    float          *got = malloc (c->search->n_surf * sizeof *got);
    DP_REQUIRE (x && ref && got);
    uint32_t rng = 7;
    for (size_t k = 0; k < n; k++)
      {
        size_t  q    = k % nx;
        size_t  src  = (q + nx - (d % nx)) % nx;
        uint8_t chip = CODE7[(src / spc) % sf];
        double  ph   = 2.0 * PI * 1.25 * (double)k / (double)nx;
        x[k]         = ((chip & 1u) ? -1.0f : 1.0f)
                       * (float _Complex) (cos (ph) + I * sin (ph));
        /* the second emitter: tile -1 (the last chunk of the merge), a
           row BELOW its centre so that it lands on its own slow-time bin
           -- every tile sees every emitter at its residual modulo one
           cycle per epoch, and 1.25 and -1.25 differ in that -- inside
           the band, code phase d2, 0.9 of the first (above the first's
           smear on the other tiles, which this code's 14 cells cannot
           make small) */
        size_t  src2  = (q + nx - (d2 % nx)) % nx;
        uint8_t chip2 = CODE7[(src2 / spc) % sf];
        double  ph2   = 2.0 * PI * -1.25 * (double)k / (double)nx;
        x[k] += 0.9f * ((chip2 & 1u) ? -1.0f : 1.0f)
                * (float _Complex) (cos (ph2) + I * sin (ph2));
        /* and a little noise, so the surface's sums round: a clean
           two-emitter surface sums to the same float in any order, and
           would hide a reference that moves with the chunk count */
        x[k] += 0.08f * dp_cgauss (&rng);
      }
    c->search->keep_surface = 1;
    dp_correlator_hit_t href[16], hgot[16];
    DP_CHECK (dp_correlator_set_threads (c, 1) == DP_OK
              && c->search->threads == 1 && c->pool == NULL);
    size_t      nref      = dp_correlator_push (c, x, n, href, 16);
    const float noise_ref = c->noise_est;
    DP_CHECK_MSG (nref >= 2 * nblk && href[0].col == d && href[1].col == d2,
                  "both emitters are listed, strongest first");
    DP_CHECK (dp_correlator_surface (c, ref, c->search->n_surf)
              == c->search->n_surf);
    const int counts[3] = { 2, 4, 8 };
    for (int i = 0; i < 3; i++)
      {
        DP_CHECK (dp_correlator_set_threads (c, counts[i]) == DP_OK);
        /* Sabotage: cap the pool at window_bins at every D (the rule
           before #3047) -> red at 4 and 8. */
        DP_CHECK_MSG (c->search->threads == counts[i],
                      "a D > 1 block takes every worker asked for, "
                      "past its tiles");
        dp_correlator_reset (c);
        size_t ngot = dp_correlator_push (c, x, n, hgot, 16);
        DP_CHECK (ngot == nref);
        DP_CHECK (dp_correlator_surface (c, got, c->search->n_surf)
                  == c->search->n_surf);
        DP_CHECK_MSG (memcmp (ref, got, c->search->n_surf * sizeof *ref) == 0,
                      "the surface is byte-identical at any thread count");
        DP_CHECK_MSG (memcmp (&c->noise_est, &noise_ref, sizeof noise_ref)
                          == 0,
                      "the CFAR reference is bit-identical at any count");
        /* The reference is a mean of the chunks' means, so test_stat is
           bit-identical only while the chunk count is the grid's.
           Sabotage: split a tile's rows only when pooled (search_chunks)
           -> red here, on the noisy stimulus; the clean one hid it. */
        for (size_t h = 0; h < ngot && h < nref; h++)
          DP_CHECK (hgot[h].row == href[h].row && hgot[h].col == href[h].col
                    && hgot[h].peak_mag == href[h].peak_mag
                    && hgot[h].test_stat == href[h].test_stat);
        /* The per-epoch stages inline, the per-block ones fanned (the
           pool's search, #2775): the same bytes. */
        c->search->epoch_fan = 0;
        dp_correlator_reset (c);
        DP_CHECK (dp_correlator_push (c, x, n, hgot, 16) == nref);
        DP_CHECK (dp_correlator_surface (c, got, c->search->n_surf)
                  == c->search->n_surf);
        DP_CHECK_MSG (memcmp (ref, got, c->search->n_surf * sizeof *ref) == 0,
                      "the surface is byte-identical with the epoch fan off");
        c->search->epoch_fan = 1;
      }
    /* One tile at D > 1 takes the request too (#3055): its map fans by
       epoch, bin and row as a tiled block's does, and its decide pass is
       one chunk at every count, so no byte can move. A burst engine is
       that search, and asks for one worker until told otherwise.
       Sabotage: ask for workers only at window_bins > 1 (the rule before
       #3055) -> the count reads 1 at 2, 4 and 8. */
    {
      dp_correlator_state_t *o = burst_from_code (
          CODE7, sf, 8, spc, crate, 20.0, 0.0, 1e-2, 0.9, 0, 0.0);
      DP_REQUIRE (o != NULL);
      DP_REQUIRE_MSG (o->search->window_bins == 1
                          && o->search->coherent_bins > 1
                          && n >= o->search->frame_n,
                      "one tile, a block of several epochs, and a stream "
                      "that fills one");
      /* The coherent surface: a burst engine keeps no decided one. */
      const size_t    ns   = o->search->n_surf;
      float _Complex *oref = malloc (ns * sizeof *oref);
      float _Complex *ogot = malloc (ns * sizeof *ogot);
      DP_REQUIRE (oref && ogot);
      DP_CHECK (o->search->threads == 1 && o->pool == NULL);
      const size_t noref  = dp_correlator_push (o, x, n, href, 16);
      const float  onoise = o->noise_est;
      DP_CHECK (dp_correlator_surface_complex (o, oref, ns) == ns);
      for (int i = 0; i < 3; i++)
        {
          DP_CHECK (dp_correlator_set_threads (o, counts[i]) == DP_OK);
          DP_CHECK_MSG (o->search->threads == counts[i] && o->pool != NULL,
                        "a one-tile D > 1 block takes every worker asked "
                        "for");
          dp_correlator_reset (o);
          const size_t ngot = dp_correlator_push (o, x, n, hgot, 16);
          DP_CHECK (ngot == noref);
          DP_CHECK (dp_correlator_surface_complex (o, ogot, ns) == ns);
          DP_CHECK_MSG (memcmp (oref, ogot, ns * sizeof *oref) == 0,
                        "one tile: the surface is byte-identical at any "
                        "thread count");
          DP_CHECK_MSG (memcmp (&o->noise_est, &onoise, sizeof onoise) == 0,
                        "one tile: the CFAR reference is bit-identical at "
                        "any count");
          for (size_t h = 0; h < ngot && h < noref; h++)
            DP_CHECK (hgot[h].row == href[h].row && hgot[h].col == href[h].col
                      && hgot[h].peak_mag == href[h].peak_mag
                      && hgot[h].test_stat == href[h].test_stat);
        }
      /* The request is a mutator's value (#2022): it travels in the blob
         and a restore applies it through set_threads, so a target at one
         worker resumes at three. A blob whose tail is not zero is refused
         and leaves the target's request as it was. Sabotage: drop the
         restore, or the write, in get/set_state -> the request reads 1. */
      {
        DP_REQUIRE (dp_correlator_set_threads (o, 3) == DP_OK
                    && o->search->threads == 3);
        dp_correlator_state_t *t = burst_from_code (
            CODE7, sf, 8, spc, crate, 20.0, 0.0, 1e-2, 0.9, 0, 0.0);
        DP_REQUIRE (t != NULL && t->search->threads_req == 1);
        const size_t sb = dp_correlator_state_bytes (o);
        DP_REQUIRE (sb == dp_correlator_state_bytes (t));
        unsigned char *blob = malloc (sb), *bad = malloc (sb);
        DP_REQUIRE (blob && bad);
        dp_correlator_get_state (o, blob);
        DP_CHECK (dp_correlator_set_state (t, blob) == DP_OK);
        DP_CHECK_MSG (t->search->threads_req == 3 && t->search->threads == 3,
                      "the thread request travels in the blob");
        const size_t   at_pad = DP_CORRELATOR_SEARCH_EXTRA_OFF
                                + offsetof (dp_search_extra_t, _pad);
        const uint32_t one    = 1;
        DP_REQUIRE (dp_correlator_set_threads (t, 1) == DP_OK);
        memcpy (bad, blob, sb);
        memcpy (bad + at_pad, &one, sizeof one);
        DP_CHECK (dp_correlator_set_state (t, bad) == DP_ERR_INVALID);
        DP_CHECK_MSG (t->search->threads_req == 1,
                      "a refused blob leaves the request as it was");
        free (blob);
        free (bad);
        dp_correlator_destroy (t);
      }
      /* A restore at the request the target already has keeps its running
         pool: the same workers, which have run (their generation counts
         the fans). Two things hold it: set_state applies the request only
         when it moved, and set_threads() at the running count keeps the
         pool. The second has its own row below; the first, alone, has the
         unpushed-engine row after this block. Sabotage: both at once ->
         a new pool, generation 0. */
      {
        DP_REQUIRE (dp_correlator_set_threads (o, 3) == DP_OK);
        /* Run by hand: a search this small never wakes its workers. */
        dp_pool_run (o->pool, 3, idle_task, NULL);
        const dp_pool_t    *pool = o->pool;
        const unsigned long gen  = pool ? pool->gen : 0;
        DP_REQUIRE_MSG (pool != NULL && gen > 0, "a pool that has run");
        const size_t   sb   = dp_correlator_state_bytes (o);
        unsigned char *blob = malloc (sb);
        DP_REQUIRE (blob != NULL);
        dp_correlator_get_state (o, blob);
        DP_CHECK (dp_correlator_set_state (o, blob) == DP_OK);
        DP_CHECK_MSG (o->pool == pool && o->pool->gen == gen,
                      "a restore at the same request keeps the running "
                      "pool");
        /* The setter's own half. Sabotage: rebuild the pool in
           search_apply_threads() at an unchanged count -> red. */
        DP_CHECK (dp_correlator_set_threads (o, 3) == DP_OK);
        DP_CHECK_MSG (o->pool == pool && o->pool->gen == gen,
                      "set_threads at the running count keeps the pool");
        free (blob);
      }
      free (ogot);
      free (oref);
      dp_correlator_destroy (o);
    }
    /* A restore at the request the target already has starts nothing: a
       tiled engine before its first push has counted its workers and
       started none, and a blob at its own request leaves it so. Sabotage:
       apply the request in set_state even when it has not moved ->
       set_threads() starts the workers by name. Needs two cores for the
       count to be more than one; on one, there are no workers to start. */
    {
      dp_correlator_state_t *f = dp_correlator_create_continuous (
          CODE7, sf, crate * (double)spc, crate, 0.0, 70.0, 200.0e3, 1e-2, 0.9,
          0, 7, 0.0);
      DP_REQUIRE (f != NULL && f->pool == NULL && f->search->threads_req == 0);
      const size_t   sb   = dp_correlator_state_bytes (f);
      unsigned char *blob = malloc (sb);
      DP_REQUIRE (blob != NULL);
      dp_correlator_get_state (f, blob);
      DP_CHECK (dp_correlator_set_state (f, blob) == DP_OK);
      if (f->search->threads > 1)
        DP_CHECK_MSG (f->pool == NULL,
                      "a restore at the same request starts no workers");
      free (blob);
      dp_correlator_destroy (f);
    }
    /* A count that drops gives the map's worker slots back: each holds
       its own FFT plans and scratch. Explicit counts, so a one-core box
       grows and trims the same. Sabotage: drop dp__dd_map_trim() from
       search_apply_threads() -> the map keeps 4. */
    DP_REQUIRE (dp_correlator_set_threads (c, 4) == DP_OK
                && c->search->threads == 4);
    DP_CHECK (dp__dd_map_slots (c->dd_map) == 4);
    DP_REQUIRE (dp_correlator_set_threads (c, 2) == DP_OK
                && c->search->threads == 2);
    DP_CHECK_MSG (dp__dd_map_slots (c->dd_map) == 2,
                  "a dropped thread count frees the map's extra slots");
    DP_CHECK (dp_correlator_set_threads (c, 0) == DP_OK
              && c->search->threads >= 1);
    /* After a regrid to one tile at D = 1 the engine runs serially, with
       no pool (#2746) -- not the workers the tiled grid had. Two asked for
       explicitly, so the premise holds on a one-core box too. (The D = 1
       cap at the tiles is test_correlator_regrid_failure's: a D = 1 regrid
       is reachable only there.) */
    DP_REQUIRE (dp_correlator_set_threads (c, 2) == DP_OK
                && c->search->threads == 2);
    DP_REQUIRE (dp_correlator_configure_search_raw (c, 1, 1, NULL) == 0);
    DP_CHECK_MSG (c->search->window_bins == 1 && c->search->threads == 1
                      && c->pool == NULL,
                  "a regrid to one tile re-applies the thread cap");
    free (got);
    free (ref);
    free (x);
    dp_correlator_destroy (c);
  }

  /* The tolerance on psl and dsl against the double brute forces below.
   * The engine computes psl's R on the correlator's single-row path and
   * dsl's sweep on the one delay-Doppler map, both in cf32 (design
   * archive/correlator-step3.md U4), so each agrees with its oracle to cf32's
   * rounding, not double's: measured over every acq-family test, validator and
   * bench (#2752: 2,626 setup calls in 3.4a, 372 sweeps in 3.4b-pre),
   * the worst psl change was 6.2e-6 dB and the worst dsl 6.4e-7 dB. The
   * budget is 1e-4 dB: well above both, and 100x tighter than the nearest
   * stated use, the -16.95 dB Doppler-sidelobe pin's 0.01 dB. The oracles
   * stay double and independent; only their tolerance moved, from 1e-6. */
#define ACQ_SL_TOL_DB 1e-4

  /* ── dp_correlator_psl_db: the preamble's peak sidelobe (doppler#1470)
   * ───────── Checked against a brute-force periodic autocorrelation
   * computed here, O(n^2) and FFT-free, over the lags outside the
   * engine's own peak zone
   * -- the same boundary the peak list excludes. Three shapes: a code,
   * whose answer is known (an m-sequence's periodic floor is 1/N); a
   * perfect sequence, which has none (-INFINITY, not the rounding
   * noise's -170 dB); and random QPSK, where only the brute force knows.
   */
  {
    float _Complex zc[31], qpsk[64];
    uint32_t st = 1470u;
    DP_CHECK (dp_wfm_zadoff_chu (5, 31, zc, 31, NULL) == 31);
    for (size_t i = 0; i < 64; i++)
      qpsk[i] = (float _Complex)cexp (I * M_PI / 2.0
                                      * (double)(dp_xs32 (&st) >> 30));
    float _Complex *code_pre = dp_code_preamble (CODE7, 7, 4);
    const struct
    {
      const float _Complex *t;
      size_t                n;
    } cases[3] = { { code_pre, 28 }, { zc, 31 }, { qpsk, 64 } };
    double got[3];
    for (int c = 0; c < 3; c++)
      {
        dp_correlator_state_t *a = dp_xnn (
            dp_correlator_create_burst (cases[c].t, cases[c].n, 4, 1.0e6, 50.0,
                                        0.0, 1e-3, 0.9, 0, 0.0, 1));
        const size_t n = cases[c].n, z = a->search->shape.zone;
        double       r0 = 0.0, best = 0.0;
        for (size_t m = 0; m < n; m++)
          {
            double _Complex r = 0.0;
            for (size_t i = 0; i < n; i++)
              r += (double _Complex)cases[c].t[(i + m) % n]
                   * conj ((double _Complex)cases[c].t[i]);
            if (m == 0)
              r0 = cabs (r);
            else if (m >= z && m <= n - z && cabs (r) > best)
              best = cabs (r);
          }
        const double want
            = best / r0 < 1e-6 ? -INFINITY : 20.0 * log10 (best / r0);
        got[c] = dp_correlator_psl_db (a);
        if (isinf (want))
          DP_CHECK (isinf (got[c]) && got[c] < 0.0);
        else
          DP_CHECK (fabs (got[c] - want) < ACQ_SL_TOL_DB);
        dp_correlator_destroy (a);
      }
    free (code_pre);
    DP_CHECK (fabs (got[0] - 20.0 * log10 (1.0 / 7.0))
              < ACQ_SL_TOL_DB); /* 1/N */
    DP_CHECK (isinf (got[1]));  /* perfect: none */
    DP_CHECK (isfinite (got[2]) && got[2] < 0.0 && got[2] > -40.0);
  }

  /* ── dp_correlator_dsl_db: computed on its first read, on the built grid ───
   * The sweep is pts x (2W - 1) transforms that only a peak-list consumer
   * reads, so the constructor does not run it: an engine that never asks
   * pays nothing. Asked after a grid was pinned (which leaves wideband
   * mode, window_bins 3 -> 1), it still reads the grid the engine was
   * built on. Sabotage, each red: run the sweep in the constructor; sweep
   * the current window_bins on the first read. */
  {
    const double           cr = 1.0e6;
    dp_correlator_state_t *a  = dp_xnn (dp_correlator_create_continuous (
        CODE7, 7, 4.0 * cr, cr, cr / 28.0, 60.0, 200e3, 1e-3, 0.9, 0, 1, 0.0));
    dp_correlator_state_t *b  = dp_xnn (dp_correlator_create_continuous (
        CODE7, 7, 4.0 * cr, cr, cr / 28.0, 60.0, 200e3, 1e-3, 0.9, 0, 1, 0.0));
    DP_REQUIRE (a->search->window_bins == 3);
    DP_CHECK (!a->search->dsl_ready && a->search->shape.dsl == 0.0);
    const double built = dp_correlator_dsl_db (a);
    DP_CHECK (a->search->dsl_ready && isfinite (built));
    DP_REQUIRE (dp_correlator_configure_search_raw (b, 1, 1, NULL) == 0);
    DP_REQUIRE (b->search->window_bins == 1);
    DP_CHECK (dp_correlator_dsl_db (b) == built);
    dp_correlator_destroy (a);
    dp_correlator_destroy (b);
  }

  /* ── dp_correlator_dsl_db: the Doppler-offset sidelobe (#2525) ─────────────
   * Checked against the ambiguity summed directly (_brute_dsl_db(),
   * FFT-free) on the engine's own sweep, for a real code and for a complex
   * template, whose ambiguity is not symmetric in Doppler, so the roll's
   * direction and the negative offsets count. Then the receivers' the
   * specification search against an independent numpy sweep of the same
   * ambiguity every 10 Hz over +-5 kHz (-16.95 dB, at -4500 Hz; design
   * acq-surface.md §8); then du = 0, where it is psl; then the gate. Sabotage,
   * each red: ignore the roll; sweep offsets 0..W-1 only (the complex
   * template). Rolling by -k is no defect: the offsets are swept
   * symmetrically, so each residual sees the same set either way. */
  {
    const double           cr = 1.0e6;
    dp_correlator_state_t *a  = dp_xnn (dp_correlator_create_continuous (
        CODE7, 7, 4.0 * cr, cr, cr / 28.0, 60.0, 200e3, 1e-3, 0.9, 0, 1, 0.0));
    DP_REQUIRE (a->search->window_bins == 3);
    float _Complex *ref = dp_code_preamble (CODE7, 7, 4);
    DP_CHECK (fabs (dp_correlator_dsl_db (a)
                    - _brute_dsl_db (ref, 28, cr * 4.0, a->search->window_bins,
                                     a->search->shape.zone))
              < ACQ_SL_TOL_DB);
    DP_CHECK (dp_correlator_dsl_db (a) >= dp_correlator_psl_db (a));
    DP_CHECK (dp_correlator_gate_stat (a) == (double)a->threshold
              || a->search->n_noncoh > 1);
    free (ref);
    dp_correlator_destroy (a);

    float _Complex qpsk[64];
    uint32_t st = 2525u;
    for (size_t i = 0; i < 64; i++)
      qpsk[i] = (float _Complex)cexp (I * M_PI / 2.0
                                      * (double)(dp_xs32 (&st) >> 30));
    a = dp_xnn (dp_correlator_create_burst (qpsk, 64, 4, 1.0e6, 50.0, 20e3,
                                            1e-3, 0.9, 0, 0.0, 1));
    DP_REQUIRE (a->search->window_bins == 3);
    DP_CHECK (fabs (dp_correlator_dsl_db (a)
                    - _brute_dsl_db (qpsk, 64, 1.0e6, a->search->window_bins,
                                     a->search->shape.zone))
              < ACQ_SL_TOL_DB);
    dp_correlator_destroy (a);

    uint8_t          gold[1023];
    dp_gold_state_t *g = dp_gold_create (934, 350, 567, 73, 10);
    dp_gold_generate (g, 1023, gold, 1023);
    dp_gold_destroy (g);
    a = dp_xnn (dp_correlator_create_continuous (gold, 1023, 2.0 * 3.069e6,
                                                 3.069e6, 2700.0, 47.0, 5000.0,
                                                 1e-3, 0.9, 0, 1, 0.0));
    DP_CHECK (a->search->window_bins == 5 && a->search->n_noncoh > 1);
    DP_CHECK (fabs (dp_correlator_dsl_db (a) - (-16.95)) < 0.01);
    DP_CHECK (fabs (dp_correlator_psl_db (a) - 20.0 * log10 (65.0 / 1023.0))
              < ACQ_SL_TOL_DB);
    DP_CHECK (dp_correlator_gate_stat (a) == (double)a->search->eta_nc);
    dp_correlator_destroy (a);
    a = dp_xnn (dp_correlator_create_continuous (gold, 1023, 2.0 * 3.069e6,
                                                 3.069e6, 2700.0, 47.0, 0.0,
                                                 1e-3, 0.9, 0, 1, 0.0));
    DP_CHECK (fabs (dp_correlator_dsl_db (a) - dp_correlator_psl_db (a))
              < 1e-9);
    dp_correlator_destroy (a);
  }

  /* The search period is derived, and need not hold a whole number of
   * samples a chip. dp_correlator_period_samples() is the smallest power of
   * two of at least two samples a chip. An engine at 2048 samples a 1023-chip
   * period samples the chip waveform at each sample's centre and finds the
   * delay a signal sampled the same way carries, with the hand-off's chip
   * phase in chips; a rate whose period is fractional, or shorter than the
   * code, is refused. Sabotage, each red: hold chips n_period/code_len
   * samples (integer division), or map a lag back by code_len/... with the
   * old col/spc arithmetic; drop the whole-number check. */
  {
    DP_CHECK (dp_correlator_period_samples (1023) == 2048);
    DP_CHECK (dp_correlator_period_samples (1024) == 2048);
    DP_CHECK (dp_correlator_period_samples (31) == 64);
    DP_CHECK (dp_correlator_period_samples (1) == 2);
    DP_CHECK (dp_correlator_period_samples (0) == 0);
    /* The caller's own period whenever it is whole, smooth or not -- an
       awkward length is the lag axis's to pad (lag_bins), not a reason to
       resample -- else the power of two: 4 a chip of 7 chips keeps 28, 2 a
       chip of 1,023 chips keeps 2,046 (2 * 3 * 11 * 31), 2 a chip of 31
       keeps 62; 11 MSa/s over 5 Mcps (2,250.6) takes 2,048. Sabotage, red:
       restore the smoothness test (the 1,023 case takes 2,048). */
    DP_CHECK (dp_correlator_search_period (7, 4.0e6, 1.0e6) == 28);
    DP_CHECK (dp_correlator_search_period (1023, 2.0 * 3.069e6, 3.069e6)
              == 2046);
    DP_CHECK (dp_correlator_search_period (1023, 11.0e6, 5.0e6) == 2048);
    DP_CHECK (dp_correlator_search_period (31, 2.0e6, 1.0e6) == 62);
    DP_CHECK (dp_correlator_search_period (1023, 0.0, 5.0e6) == 0);
    /* An infinite rate is outside the domain, not a fractional period. */
    DP_CHECK (dp_correlator_search_period (1023, INFINITY, 5.0e6) == 0);
    DP_CHECK (dp_correlator_search_period (1023, 11.0e6, INFINITY) == 0);

    uint8_t          gold[1023];
    dp_gold_state_t *g = dp_gold_create (934, 350, 567, 73, 10);
    dp_gold_generate (g, 1023, gold, 1023);
    dp_gold_destroy (g);
    const double cr = 5.0e6, n = 2048.0, fs = cr * n / 1023.0;
    DP_CHECK (dp_correlator_create_continuous (gold, 1023, 11.0e6, cr, 3000.0,
                                               60.0, 0.0, 1e-3, 0.9, 0, 1, 0.0)
              == NULL);
    DP_CHECK (dp_correlator_create_continuous (gold, 1023, 0.5 * cr, cr,
                                               3000.0, 60.0, 0.0, 1e-3, 0.9, 0,
                                               1, 0.0)
              == NULL);
    dp_correlator_state_t *a = dp_xnn (dp_correlator_create_continuous (
        gold, 1023, fs, cr, 3000.0, 60.0, 0.0, 1e-3, 0.9, 0, 1, 0.0));
    DP_REQUIRE (a->search->code_bins == 2048);
    DP_CHECK (fabs (a->search->fs - fs) < 1e-6 * fs);

    /* The chip waveform sampled at fs, a whole period, delayed by LAG
       samples, repeated: chip floor(t * chip_rate) at t = (k + 1/2) / fs. */
    enum
    {
      LAG  = 777,
      REPS = 8
    };
    float _Complex *x = dp_xmalloc (2048 * REPS * sizeof *x);
    for (size_t k = 0; k < 2048 * REPS; k++)
      {
        const size_t m = (k + 2048 - LAG) % 2048;
        const size_t c = (size_t)(((double)m + 0.5) / fs * cr);
        x[k]           = (gold[c] & 1u) ? -1.0f : 1.0f;
      }
    dp_correlator_hit_t hit[4];
    size_t              nh = dp_correlator_push (a, x, 2048 * REPS, hit, 4);
    DP_REQUIRE (nh >= 1);
    DP_CHECK (hit[0].col == LAG);
    dp_correlator_handoff_t ho;
    dp_correlator_build_handoff (a, &hit[0], 1023, &ho);
    DP_CHECK (fabs (ho.chip_phase - (1023.0 - LAG * 1023.0 / 2048.0)) < 1e-9);
    DP_CHECK (a->search->lag_bins == 2048); /* a power of two is not padded */
    free (x);
    dp_correlator_destroy (a);

    /* The padded lag axis: 2 samples a chip gives 2,046 samples a period,
       not 7-smooth, so the surface is read on 2,048 lags -- the forward
       transform at 2,046, the inverse zero-padded. Column c is lag
       c * 2046 / 2048 samples, and the hand-off maps the hit's column to
       chips on that axis: every delay lands within half a column (a
       quarter chip) of the truth, at every tenth sample of the period.
       A 7-smooth period is not padded (CODE7 at 28). A burst engine never
       pads. Sabotage, each red: skip the tile's pad (its inverse reads
       the unpadded bins), build the narrow correlator without nx_out, map
       the column by code_bins instead of lag_bins in
       acq_handoff_chip_phase (up to a chip of drift across the period).
       The Nyquist split is test_fft_core's to pin. */
    /* Both transform paths pad: the narrow engine through corr2d's
       decoupled inverse, a tiled one (doppler_uncertainty past the native
       span) through each tile's own inverse. */
    const double fs2 = 2.0 * cr;
    for (int tiled = 0; tiled <= 1; tiled++)
      {
        dp_correlator_state_t *b = dp_xnn (dp_correlator_create_continuous (
            gold, 1023, fs2, cr, 3000.0, 60.0, tiled ? 7000.0 : 0.0, 1e-3, 0.9,
            0, 1, 0.0));
        DP_REQUIRE (b->search->code_bins == 2046);
        DP_REQUIRE ((b->search->window_bins > 1) == tiled);
        DP_CHECK (b->search->lag_bins == 2048);
        float _Complex *y     = dp_xmalloc (2046 * REPS * sizeof *y);
        size_t          bad   = 0;
        double          worst = 0.0;
        for (size_t lag = 0; lag < 2046; lag += 10)
          {
            for (size_t k = 0; k < 2046 * REPS; k++)
              {
                const size_t m = (k + 2046 - lag) % 2046;
                y[k]           = (gold[m / 2] & 1u) ? -1.0f : 1.0f;
              }
            dp_correlator_reset (b);
            if (dp_correlator_push (b, y, 2046 * REPS, hit, 4) < 1)
              {
                bad++;
                continue;
              }
            dp_correlator_build_handoff (b, &hit[0], 1023, &ho);
            /* the chip phase a delay of `lag` samples carries */
            double want = fmod (1023.0 - (double)lag / 2.0, 1023.0);
            double d    = fabs (ho.chip_phase - want);
            worst       = fmax (worst, fmin (d, 1023.0 - d));
          }
        DP_CHECK (bad == 0);
        DP_CHECK (worst <= 0.25 + 1e-9);
        free (y);
        dp_correlator_destroy (b);
      }

    static const uint8_t   code7[7] = { 1, 1, 1, 0, 0, 1, 0 };
    dp_correlator_state_t *c7       = dp_xnn (dp_correlator_create_continuous (
        code7, 7, 4.0e6, 1.0e6, 1000.0, 60.0, 0.0, 1e-3, 0.9, 0, 1, 0.0));
    DP_CHECK (c7->search->code_bins == 28 && c7->search->lag_bins == 28);
    dp_correlator_destroy (c7);
    DP_CHECK (_sidelobe_wrap_row_check (gold) == 0);

    (void)_sidelobe_ceiling_check (gold);
    /* dp_correlator_sidelobe_ratio bounds every sidelobe one emitter puts on
       the surface. One noise-free emitter, delayed off the lag grid (2,046
       samples on 2,048 columns), on a three-tile search, twice: one epoch
       deep with the emitter 0.45 of a tile off its tile's centre, and two
       deep (a six-row axis whose wrap row, +-1.5 tiles, belongs to both
       outer tiles) with it at +1.45 tiles, by that edge. The surface is
       read in the gate's units, a cell as its statistic; its 20 strongest
       cells on native rows past the emitter's mainlobe are its worst
       sidelobes, and each must read no more than the ratio times the
       emitter's on-lag statistic. With no noise the CFAR reference is the
       sidelobe floor, so none of them clears the gate to be listed -- the
       surface is where they are. Sabotage, each red: apply the Doppler
       before the delay (it wraps at the period), give a cell only the
       tiles its unfolded frequency touches (the wrap row reads one), or
       drop test_stat_peak's straddle (the bound reads low); weight the
       row by C instead of conj(C).

       The ratio's own precision budget is 1e-6 relative. Its transforms
       run on the one delay-Doppler map (#2752 3.4b-pre): plans, pad and
       transforms bit-identical to the private ones they replaced, and the
       complex product, evaluated in the map's vectorized row loop under
       -ffast-math, an ulp apart -- measured over every acq-family test,
       validator and bench, 24,482 calls, worst 9.1e-8 (about 1e-7
       relative), no pick changed. The budget is 10x that; the 1e-3 margin
       below is the bound's physical slack, three orders above it. */
    {
      const double fe = fs2 / 2046.0; /* the epoch rate: a tile */
      const struct
      {
        size_t co, D;
        double fd;
      } sc[2] = { { 1, 1, 0.45 }, { 3, 2, 1.45 } };
      for (int c = 0; c < 2; c++)
        {
          dp_correlator_state_t *w = dp_xnn (dp_correlator_create_continuous (
              gold, 1023, fs2, cr, 3000.0, 60.0, 1.2 * fe, 1e-3, 0.9, 0,
              sc[c].co, 0.0));
          DP_REQUIRE (w->search->window_bins == 3
                      && w->search->coherent_bins == sc[c].D);
          w->search->keep_surface = 1;
          const size_t    n_x     = 2046 * 8;
          float _Complex *xs      = dp_xmalloc (n_x * sizeof *xs);
          for (size_t k = 0; k < n_x; k++)
            {
              const size_t m  = (k + 2046 - 1371) % 2046;
              const double ph = 2.0 * M_PI * sc[c].fd * fe * (double)k / fs2;
              xs[k]           = ((gold[m / 2] & 1u) ? -1.0f : 1.0f)
                                * (float _Complex)cexp (I * ph);
            }
          dp_correlator_hit_t hs[4];
          DP_REQUIRE (dp_correlator_push (w, xs, n_x, hs, 4) >= 1);
          const size_t cols = w->search->lag_bins,
                       rows = w->search->n_surf / cols;
          const size_t nat = w->search->window_bins * w->search->coherent_bins;
          float       *sf  = dp_xmalloc (rows * cols * sizeof *sf);
          DP_REQUIRE (dp_correlator_surface (w, sf, rows * cols)
                      == rows * cols);
          size_t checked = 0, over = 0;
          for (int t = 0; t < 20; t++)
            {
              size_t best = rows * cols;
              for (size_t k = 0; k < rows * cols; k++)
                {
                  size_t d = k % cols > hs[0].col ? k % cols - hs[0].col
                                                  : hs[0].col - k % cols;
                  d        = d > cols / 2 ? cols - d : d;
                  /* the mainlobe, a half row, or already taken */
                  if (d <= 4 || (k / cols) % w->search->interp || sf[k] < 0.0f)
                    continue;
                  if (best == rows * cols || sf[k] > sf[best])
                    best = k;
                }
              DP_REQUIRE (best < rows * cols);
              /* the surface row's native bin: the same frequency */
              const long          fi   = dp_fftfreq_index (best / cols, rows)
                                         / (long)w->search->interp;
              dp_correlator_hit_t cell = { .col = best % cols };
              cell.row = (size_t)((fi % (long)nat + (long)nat) % (long)nat);
              const double bound
                  = dp_correlator_sidelobe_ratio (w, &hs[0], &cell)
                    * (double)hs[0].test_stat_peak;
              over += (double)sf[best] > bound * (1.0 + 1e-3);
              checked++;
              sf[best] = -1.0f;
            }
          DP_CHECK (checked == 20);
          DP_CHECK (over == 0);
          free (sf);
          free (xs);
          dp_correlator_destroy (w);
        }
    }

    /* Its cache returns what an empty cache would, bit for bit: 34 hits
       (more than DP_CORRELATOR_SIDELOBE_SLOTS, so the round robin evicts and
       fills again) read twice against a cell on every native row, against an
       engine whose cache is emptied before every read. Three tiled grids:
       continuous one deep and two deep (the wrap row both outer tiles read
       is one of its rows), and a burst engine at least two deep. Each is then
       regridded to one tile (configure_search_raw), newest hits first:
       - continuous two deep -> one deep: D and the resolution change;
       - burst, D KEPT: the resolution is unchanged and the 0 Hz
         tile survives, but a row r >= D/2 moves from +r to r - D bins
         (#2746) -- the case a key on the grid's resolution missed.
       The one-deep continuous pair is no pin: rows and tiles read the same
       on both grids, so a stale slot equals a fresh one there. Sabotage:
       drop dp_correlator_regrid()'s reset (the D = 2 and burst cases go red),
       or key a slot on the hit alone (red). */
    {
      const double fe    = fs2 / 2046.0;
      const size_t nfrom = DP_CORRELATOR_SIDELOBE_SLOTS + 2;
      float _Complex tm2[2046];
      for (size_t k = 0; k < 2046; k++)
        tm2[k] = (gold[k / 2] & 1u) ? -1.0f : 1.0f;
      for (int c = 0; c < 3; c++)
        {
          dp_correlator_state_t *eng[2];
          for (int e = 0; e < 2; e++)
            eng[e] = dp_xnn (
                c < 2 ? dp_correlator_create_continuous (
                            gold, 1023, fs2, cr, 3000.0, 60.0, 1.2 * fe, 1e-3,
                            0.9, 0, c == 0 ? 1 : 3, 0.0)
                      : dp_correlator_create_burst (tm2, 2046, 4, fs2, 45.0,
                                                    1.2 * fe, 1e-3, 0.9, 0,
                                                    0.0, 1));
          dp_correlator_state_t *w = eng[0], *fresh = eng[1];
          const size_t           D0 = w->search->coherent_bins;
          /* one deep, two deep, and a burst grid deep enough that rows
             r >= D/2 exist to move */
          DP_REQUIRE (w->search->window_bins == 3
                      && (c < 2 ? D0 == (size_t)c + 1 : D0 >= 2));
          /* the grid one tile keeps: one deep, or (burst) the same D */
          const size_t d1   = c == 2 ? w->search->coherent_bins : 1;
          size_t       same = 0, reads = 0;
          for (int grid = 0; grid < 2; grid++)
            {
              const size_t rows
                  = w->search->window_bins * w->search->coherent_bins;
              for (int pass = 0; pass < 2; pass++)
                for (size_t k = 0; k < nfrom; k++)
                  for (size_t j = 0; j < rows; j++)
                    {
                      /* after the regrid, newest first: the slots the
                         old grid left are read before they are evicted */
                      const size_t              i = grid ? nfrom - 1 - k : k;
                      const dp_correlator_hit_t from
                          = { .row = i % rows,
                              .col = (137 * i + 11) % w->search->lag_bins };
                      const dp_correlator_hit_t to
                          = { .row = j,
                              .col = (911 * j + 5) % w->search->lag_bins };
                      fresh->search->sl_cn = fresh->search->sl_cnext = 0;
                      const double want
                          = dp_correlator_sidelobe_ratio (fresh, &from, &to);
                      same += dp_correlator_sidelobe_ratio (w, &from, &to)
                              == want;
                      reads++;
                    }
              if (grid == 0)
                for (int e = 0; e < 2; e++)
                  {
                    DP_REQUIRE (dp_correlator_configure_search_raw (eng[e], d1,
                                                                    1, NULL)
                                == 0);
                    DP_REQUIRE (eng[e]->search->window_bins == 1
                                && eng[e]->search->coherent_bins == d1);
                  }
            }
          for (int e = 0; e < 2; e++)
            dp_correlator_destroy (eng[e]);
          /* two passes over 34 hits, at 3*D rows, then D1 */
          DP_CHECK (reads == 2 * nfrom * (3 * D0 + d1));
          if (same != reads)
            DP_TEST_ERR ("sidelobe cache: grid %d, %zu of %zu stale\n", c,
                         reads - same, reads);
          DP_CHECK_MSG (same == reads,
                        "a cached sidelobe ratio is the uncached one");
        }
    }

    /* A burst engine keeps its template's length, smooth or not. */
    float _Complex tm[62];
    for (size_t k = 0; k < 62; k++)
      tm[k] = (gold[k / 2] & 1u) ? -1.0f : 1.0f;
    dp_correlator_state_t *bu = dp_xnn (dp_correlator_create_burst (
        tm, 62, 4, 2.0e6, 60.0, 0.0, 1e-3, 0.9, 0, 0.0, 1));
    DP_CHECK (bu->search->code_bins == 62 && bu->search->lag_bins == 62);
    dp_correlator_destroy (bu);
  }

  /* A coupled carrier and the Doppler prior (doppler#2103). */
  DP_CHECK (carrier_and_prior_domain () == 0);

  /* A blob restores only into its own flavor (#2930 review). */
  DP_CHECK (_search_flavor_cross_load_check () == 0);

  DP_REQUIRE (_test_telemetry_is_placed_on_the_input () == 0);
  DP_TEST_END ("test_correlator_search");
}

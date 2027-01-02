/*
 * test_async_dsss_receiver_core.c — composed AsyncDsssReceiver C-level
 * tests.
 *
 * Covers: argument validation, a real Acquisition -> refine
 * (CarrierAcquisition) -> Dll/Costas/RateConverter/MpskReceiver run over
 * synthetic continuous DSSS-BPSK signals (searching -> refining ->
 * tracking transitions, correct decode), the refine stage's give-up cap
 * (the data template never fires: the fine estimate hands over, or on
 * noise the seed is refused and the receiver searches again; it never
 * stalls), the
 * state-serialization round trip in all three phases, an envelope-reject
 * check, and the specification's own combined-scenario geometry (500 Hz/s
 * Doppler (docs/design/async-dsss-receiver.md) ramp, Gold-1023-style code /
 * async BPSK data clock) at two operating points: a moderately-stressed Es/N0
 * where full decode is verified
 * (_test_spec_ramp_decode(), proving this object's own new machinery --
 * the refine stage and its per-code-period carrier cadence -- works
 * correctly under a real ramp), and the specification's own literal 5dB floor
 * (_test_spec_combined_scenario_at_spec_floor(), which only checks the
 * state machine doesn't stall and produces a finite estimate -- see its
 * own comment for the decisive finding that full decode failure at this
 * exact operating point is a PRE-EXISTING limitation shared by the
 * already-shipped `DsssReceiver`, not a defect in this object). Uses the
 * same signal-generation helpers test_dsss_receiver_core.c's own
 * _test_sustained_doppler_rate() uses, ported to this object's API (no
 * shared test-utils header exists yet for these generators, matching
 * this project's own established per-test-file convention).
 *
 * The multi-emitter additions (docs/design/async-dsss-receiver.md section
 * 11.1-11.2): seed() and its range checks, assigned once, the release rule
 * (both flags down past fade_hold_s -> lost, not before, never at 0)
 * and the state round trip.
 */
#include "../src/correlator/correlator_map.h" /* the map's work counter */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/ber/ber_core.h" /* dp_ber_lock_all: the observed-lock window */
#include "doppler/carrier_acq/carrier_acq_core.h" /* its blob magic, for forging */
#include "doppler/correlator/correlator_private.h" /* the search's extra block */
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/ppe/ppe_core.h" /* the fine hand-over's estimator */
#include "doppler/spectral/spectral_core.h" /* dp_kaiser_window */
#include "dp_air_test.h"
#include "dp_chunk_inv.h"
#include "dp_dsss_test.h"
#include "dp_gap_frame_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_state_test.h"
#include "dp_sym_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"

#include "doppler/dp_complex.h"
#include "doppler/dp_thread.h" /* dp_cpu_count */
#include "doppler/wfm/wfm_dsp.h" /* dp_wfm_cont_dsss_chips: the wfmgen C API       */
#include "doppler/wfm_synth/wfm_synth_core.h"
#include <limits.h>
#include <math.h>
#if defined(__linux__)
#include <sched.h> /* the default on a machine with few cores */
#endif
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A length-7 maximal-length sequence -- same fixture test_dsss_receiver_
 * core.c/test_correlator_search.c use for fast, real (not mocked) unit tests.
 */
static const uint8_t CODE7[7] = { 1, 1, 1, 0, 1, 0, 0 };

/* Stream `x` through `rx` in fixed-size chunks, collecting every emitted
 * symbol; return the symbol count and fill `*syms_out` (caller frees). */
static size_t
_stream (dp_async_dsss_receiver_state_t *rx, const float _Complex *x, size_t n,
         size_t chunk, float _Complex **syms_out)
{
  float _Complex *syms = malloc (n * sizeof *syms); /* generous upper bound */
  size_t          n_syms = 0;
  for (size_t pos = 0; pos < n; pos += chunk)
    {
      size_t take = (pos + chunk <= n) ? chunk : (n - pos);
      n_syms += dp_async_dsss_receiver_steps (rx, x + pos, take, syms + n_syms,
                                              n - n_syms);
    }
  *syms_out = syms;
  return n_syms;
}

/* Both truth-free validators live in dp_sym_test.h so every receiver test
 * gets them; see that header for why a BER on its own is not evidence. */

static int
_test_arg_validation (void)
{
  DP_CHECK (dp_async_dsss_receiver_create (
                NULL, 0, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL);
  /* A 1-chip code: refused, where the Dll built under dp_xnn used to abort
     the process once it refused the code (doppler#2103). */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 1, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL);
  /* Refused by create itself, where each reached a dp_xnn build and
     aborted the process (doppler#2103): the searcher's own domain (a pfa of
     2), sps = 1, which carries no m_out, and a carrier so small that
     doppler / carrier overflows. The control is the same receiver at good
     values, so it is the one argument that is refused. */
  {
    dp_async_dsss_receiver_state_t *ok = dp_async_dsss_receiver_create (
        CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8, 0, 0.5,
        4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL, 0.0, true, -1,
        0, 0.0);
    DP_CHECK (ok != NULL);
    dp_async_dsss_receiver_destroy (ok);
  }
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 2.0, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* pfa */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 1,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* sps */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 1e-305, 0.0, false,
                NULL, 0.0, true, -1, 0, 0.0)
            == NULL); /* carrier */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 1.5, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* pd */
  /* A symbol rate at either extreme: 5e-324 underflowed the chain's ratio
     to 0, and one past the chip rate sized the scratch at ~4e12 samples.
     The 2^20-partial cap holds at one segment too (doppler#2103). */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 5e-324, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4,
                8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false,
                NULL, 0.0, true, -1, 0, 0.0)
            == NULL); /* symbol_rate underflows the ratio */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e15, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4,
                8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false,
                NULL, 0.0, true, -1, 0, 0.0)
            == NULL); /* symbol_rate past the chip rate */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 0.1, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 1, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* 1e6 / (7 * 0.1) partials at ONE segment */
  /* A symbol of more than 2^20 Dll partials -- here 4 * 1e6 / (7 * 0.1),
     about 5.7e6 -- is refused at create by the receiver's own chain-ratio
     clause, segments * chip_rate / (code_len * symbol_rate) <= 2^20. That
     is the same count the Dll's aid refuses past, so this case pins the
     receiver's clause, not the aid's: the tracker sets the period
     mid-stream, where a refusal used to drop the aid silently (#2103). */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 0.1, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL);
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 0.0, 1e3, 2.0 * 0.0, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* chip_rate <= 0 */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 3, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* m not 2 */
  /* BPSK only (doppler#4159): 4 and 8 are refused and the sentence names the
     order; 2 builds and leaves none, over one a refusal left; create() refuses
     alike; and another argument's refusal is not blamed on the order. The
     failing case is the rule before it, 2 or 4: the 4 row builds, red. */
  static const int orders[] = { 4, 8, 2 };
  const char      *why      = NULL;
  for (size_t i = 0; i < 3; i++)
    {
      const int                       m = orders[i];
      dp_async_dsss_receiver_state_t *q = dp_async_dsss_receiver_create_why (
          CODE7, 7, 1e6, 1e3, 2.0 * 1e6, m, 55.0, 1e-3, 0.9, 100.0, 4, 8, 0,
          0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true,
          -1, 0, 0.0, &why);
      dp_async_dsss_receiver_state_t *p = dp_async_dsss_receiver_create (
          CODE7, 7, 1e6, 1e3, 2.0 * 1e6, m, 55.0, 1e-3, 0.9, 100.0, 4, 8, 0,
          0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true,
          -1, 0, 0.0);
      DP_CHECK ((q != NULL) == (m == 2) && (p != NULL) == (m == 2));
      char named[16];
      (void)snprintf (named, sizeof named, "m = %d ", m);
      DP_CHECK (m == 2 ? why == NULL
                       : why && strstr (why, named) && strstr (why, "BPSK"));
      dp_async_dsss_receiver_destroy (q);
      dp_async_dsss_receiver_destroy (p);
    }
  why = "stale";
  DP_CHECK (dp_async_dsss_receiver_create_why (
                CODE7, 7, -1.0, 1e3, 0.0, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8, 0,
                0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0,
                true, -1, 0, 0.0, &why)
                == NULL
            && why && strncmp (why, "chip_rate is -1 ", 16) == 0);
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 0, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* segments < 1 */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, -1.0, 0.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* carrier_freq_hz < 0 */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, -1.0, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* fade_hold_s < 0 */
  DP_CHECK (dp_async_dsss_receiver_create (
                CODE7, 7, 1e6, 1e3, 2.0 * 1e6, 2, 55.0, 1e-3, 0.9, 100.0, 4, 8,
                0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, NAN, false, NULL,
                0.0, true, -1, 0, 0.0)
            == NULL); /* fade_hold_s NaN */

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 4.0 * 1.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4, 8,
      0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true,
      -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (rx)
    {
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 0);
      DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 0);
      DP_CHECK (dp_async_dsss_receiver_get_segments (rx) == 4);
      DP_CHECK (dp_async_dsss_receiver_get_sps (rx) == 8);
      /* `n` is MpskReceiver's m_out (terminal outputs per symbol) since the
         cascade rebuild, so it derives to the coherent-bound default rather
         than the retired arm rule's "largest divisor of sps in {4,2,1}". */
      DP_CHECK (dp_async_dsss_receiver_get_n (rx) == DP_MPSK_RX_M_OUT_DEFAULT);
      DP_CHECK (dp_async_dsss_receiver_get_chip_phase (rx) == 0.0);
      DP_CHECK (dp_async_dsss_receiver_get_code_rate (rx) == 1.0);
      dp_async_dsss_receiver_destroy (rx);
    }
  return 0;
}

static int
_test_acquire_and_decode (void)
{

  const size_t sf          = 7;
  const size_t spc         = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (x);
      free (data);
      return 1;
    }

  float _Complex *syms;
  size_t          n_syms = _stream (rx, x, n, te, &syms);

  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 0);
  DP_CHECK (n_syms > 20);
  DP_CHECK (dp_async_dsss_receiver_get_cn0_dbhz_est (rx) > 0.0);

  double ber = dp_dsss_sync_ber (syms, n_syms, data, n_sym + 4);
  DP_CHECK (ber < 0.05);
  /* Truth-free corroboration: a real lock, not a lucky BER lag/polarity. */
  DP_CHECK (dp_test_evm_db_hard (syms, n_syms) < -8.0);
  DP_CHECK (dp_test_m2m4_snr_db (syms, n_syms) > 8.0);

  /* ── state-serialization round trip, while tracking ─────────────────── */
  size_t cb   = dp_async_dsss_receiver_state_bytes (rx);
  void  *blob = malloc (cb);
  dp_async_dsss_receiver_get_state (rx, blob);

  dp_async_dsss_receiver_state_t *rx2 = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx2 != NULL);
  if (rx2)
    {
      DP_CHECK (dp_async_dsss_receiver_set_state (rx2, blob) == DP_OK);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx2) == 1);
      DP_CHECK (fabs (dp_async_dsss_receiver_get_chip_phase (rx2)
                      - dp_async_dsss_receiver_get_chip_phase (rx))
                < 1e-9);

      /* a corrupted envelope must be rejected, not reinterpreted. */
      ((char *)blob)[0] ^= (char)0xFF;
      DP_CHECK (dp_async_dsss_receiver_set_state (rx2, blob)
                == DP_ERR_INVALID);
      dp_async_dsss_receiver_destroy (rx2);
    }
  free (blob);

  /* ── state-serialization round trip, while searching ─────────────────── */
  dp_async_dsss_receiver_state_t *rx3 = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx3 != NULL);
  if (rx3)
    {
      size_t cb3   = dp_async_dsss_receiver_state_bytes (rx3);
      void  *blob3 = malloc (cb3);
      dp_async_dsss_receiver_get_state (rx3, blob3);

      dp_async_dsss_receiver_state_t *rx4 = dp_async_dsss_receiver_create (
          CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
          500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
          NULL, 0.0, true, -1, 0, 0.0);
      DP_CHECK (rx4 != NULL);
      if (rx4)
        {
          DP_CHECK (dp_async_dsss_receiver_set_state (rx4, blob3) == DP_OK);
          DP_CHECK (dp_async_dsss_receiver_get_tracking (rx4) == 0);
          DP_CHECK (dp_async_dsss_receiver_get_refining (rx4) == 0);
          dp_async_dsss_receiver_destroy (rx4);
        }
      free (blob3);
      dp_async_dsss_receiver_destroy (rx3);
    }

  /* ── reset() returns to searching ─────────────────────────────────────── */
  dp_async_dsss_receiver_reset (rx);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_get_chip_phase (rx) == 0.0);

  free (syms);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* A receiver with no fine estimate, whose refine is CarrierAcquisition, two
 * ways; every test that uses one requires fine_on 0.
 *
 * A seed error the refine's segments cannot cover: it grows with the Doppler
 * uncertainty, and refine_max_error_db 1 leaves 5 segments. CODE7 at 1 Mchip/s
 * and 35,714 symbols/s, and Gold-1023 at 3 to 5 Mchip/s. */
#define NO_FINE_DB 1.0
#define NO_FINE_CODE7_HZ 1.0e5
#define NO_FINE_GOLD_HZ 4.0e3
/* A design whose dwell is longer than refine_max_n_blocks: CODE7 at 46 dB-Hz
 * needs 11 blocks or more. It leaves the segments, and with them the refine's
 * lag and the hand-over's ring, as the fine receiver's are. */
#define NO_FINE_CN0 46.0
#define NO_FINE_BLOCKS 7

/* The refine at a one-block cap (`refine_max_n_blocks` 1), with each
 * estimator, never stalls the receiver. CarrierAcquisition's (NO_FINE_*):
 * sequential, it cannot reach a detection off a single block however strong
 * the signal, so it gives up there (required) and the bare seed is handed
 * over. The fine estimate's: at 70 dB-Hz its designed dwell fits under
 * the cap, there is no CarrierAcquisition to give up, and the hand-over is
 * the fine one. */
static int
_test_give_up_cap (void)
{

  const size_t sf          = 7;
  const size_t spc         = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 300;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 9,
                   &x, &n, &data);

  for (int fine = 1; fine >= 0; fine--)
    {
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
          fine ? 500.0 : NO_FINE_CODE7_HZ, 4, 8, 0, fine ? 0.5 : NO_FINE_DB, 4,
          14.0, 16, 4, true, 1 /* refine_max_n_blocks */,
          0.0 /* carrier_freq_hz: aiding off */, 0.0, false, NULL, 0.0, true,
          -1, 0, 0.0);
      DP_REQUIRE (rx != NULL && rx->fine_on == fine);
      float _Complex *syms;
      size_t          n_syms = _stream (rx, x, n, te, &syms);
      DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 0);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
      /* The seed's Doppler is the coarse search's 0 (required), and the
         capture injects none, so the truth is 0 Hz: predicted |fine_hz|
         inside three of the design's own sd_hz at this C/N0. */
      DP_REQUIRE_MSG (rx->seed_doppler_hz_est == 0.0, "the seed is at 0 Hz");
      printf (
          "  one-block cap, fine %d: ho_src %d, fine %g Hz (truth 0, design "
          "sd %g Hz)\n",
          fine, dp_async_dsss_receiver_get_handover_source (rx), rx->fine_hz,
          rx->fine.sd_hz);
      if (fine)
        {
          DP_CHECK (rx->ca == NULL && rx->refine_rc == NULL);
          DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx)
                    == DP_ASYNC_DSSS_RX_HO_FINE);
          DP_CHECK (fabs (rx->fine_hz - 0.0) <= 3.0 * rx->fine.sd_hz);
        }
      else
        {
          DP_REQUIRE_MSG (!rx->ca->ready && rx->ca->n_blocks >= 1,
                          "CarrierAcquisition gave up at its one-block cap");
          DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx)
                    == DP_ASYNC_DSSS_RX_HO_SEED);
          DP_CHECK (dp_async_dsss_receiver_get_doppler_hz (rx) == 0.0);
        }
      DP_CHECK (n_syms > 20);
      free (syms);
      dp_async_dsss_receiver_destroy (rx);
    }
  free (x);
  free (data);
  return 0;
}

/* The full Acquisition -> CarrierAcquisition refine -> Costas/Dll/
 * RateConverter/MpskReceiver chain, at the specification's own real
 * operating-point RATIOS (chip_rate=3.069e6, code_len=1023, symbol_rate=2700
 * -- CCSDS Gold-1023 @ 3.069 Mcps / async BPSK @ 2700 bps) against a 500 Hz/s
 * Doppler ramp (the specification's corrected worst case), run once at a
 * moderately stressed Es/N0 where the shared MpskReceiver/Dll chain is known
 * able to lock at all (see _test_spec_combined_scenario_at_spec_floor()'s own
 * comment for why the specification's literal 5dB floor is NOT used here).
 * Proves THIS object's own new machinery -- the refine stage's frequency
 * estimate and the per-code-period (not per-partial -- see
 * adr_build_track_chain()'s comment) carrier cadence -- correctly closes
 * the loop and decodes under a real Doppler RAMP, the scenario the
 * reverted C-port attempt (FINISHING_PLAN.md's "C port attempt #1")
 * never got this far with. The carrier error is the code-period window's,
 * and the loop ends on the ramp's truth. Sabotage: a code-period error of
 * 0 -> it ends 52 Hz off, red. */
static int
_test_spec_ramp_decode (void)
{

  const size_t sf        = 1023;
  const size_t spc       = 2;
  const double chip_rate = 3.069e6;
  const double fs        = chip_rate * (double)spc;
  const double sym_rate  = 2700.0; /* chip_rate/(sf*sym_rate) ~= 1.111
                                       periods/symbol -- deliberately NOT
                                       an integer, the genuinely-async
                                       clock relationship the specification's
                                      own  waveform has. */
  const double tsym          = fs / sym_rate;
  const size_t te            = sf * spc;
  const double rate_hz_per_s = 500.0;
  const size_t n_sym         = 2430;
  const size_t pre_silence   = te * 5 + 3;
  const double esn0_db       = 30.0; /* moderately stressed -- see the
                                         comment above; not the specification's own
                                         5dB floor. */
  const double cn0
      = esn0_db + 10.0 * log10 (sym_rate); /* es_n0_to_cn0_dbhz() */

  uint8_t *code = malloc (sf);
  uint32_t cst  = 13;
  for (size_t i = 0; i < sf; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_ramp_capture (code, sf, spc, fs, tsym, rate_hz_per_s, cn0, n_sym,
                        pre_silence, 21, &x, &n, &data);

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, sf, chip_rate, sym_rate, chip_rate * (double)spc, 2, cn0, 1e-2,
      0.9, 500.0, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (code);
      free (x);
      free (data);
      return 1;
    }

  float _Complex *syms;
  size_t          n_syms = _stream (rx, x, n, te, &syms);

  double ber = dp_dsss_sync_ber (syms, n_syms, data, n_sym + 4);

  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (n_syms > (n_sym / 2));
  DP_CHECK (ber < 0.05);
  /* Loop 1 itself followed the ramp: its NCO, cycles a sample at the
     front-end rate, against the ramp's truth at the last sample. */
  {
    const double loop1 = dp_async_dsss_receiver_get_car_nco_freq (rx) * fs;
    const double truth = rate_hz_per_s * (double)(n - pre_silence) / fs;
    /* Measured: within 1.8 Hz (partials) and 0.6 Hz (code_period); with
       the code-period error zeroed, 52 Hz off. */
    DP_CHECK (fabs (loop1 - truth) < 10.0);
  }
  /* Truth-free corroboration under the ramp: a real lock, not a lucky lag. */
  DP_CHECK (dp_test_evm_db_hard (syms, n_syms) < -8.0);
  DP_CHECK (dp_test_m2m4_snr_db (syms, n_syms) > 8.0);

  free (syms);
  free (x);
  free (data);
  free (code);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* The symbol's domain: the carrier error is formed once a code period on
 * the code-period window, which is free of data transitions only while a
 * symbol is at least a code period (symbol_rate * code_len <= chip_rate),
 * so a shorter symbol is refused. CODE7: at 1 Mchip/s a code period is
 * 7 us; the edge row runs at 1.4 Mchip/s, where 200,000 sym/s is exactly
 * one symbol a code period. Sabotage: drop the refusal -> the short-symbol
 * row red; compare the other way -> the edge row red. */
static int
_test_symbol_domain (void)
{
  static const struct
  {
    double chip, sym;
    int    built;
  } rows[] = {
    { 1.0e6, 35714.29, 1 },
    { 1.4e6, 2e5, 1 },
    { 1.0e6, 2e5, 0 },
  };
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          CODE7, 7, rows[i].chip, rows[i].sym, 3.0 * rows[i].chip, 2, 58.0,
          1e-2, 0.9, 500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0,
          0.0, false, NULL, 0.0, true, -1, 0, 0.0);
      DP_CHECK ((rx != NULL) == rows[i].built);
      dp_async_dsss_receiver_destroy (rx);
    }
  return 0;
}

/* Both hand-overs under a CLOCK OFFSET, at two operating points.
 *
 * doppler#1249, the refine -> track hand-over: the live chain used to
 * start from the seed's code phase, rounded to whole code periods -- zero
 * net advance only on an undilated clock. At 20 ppm the code runs
 * 100 chips/s ahead, 4 chips over the 42 ms refine the floor's C/N0
 * sizes, and a Dll seeded 4 chips off never pulls in: the receiver
 * reported tracking, code lock never came, and after `fade_hold_s` it
 * released an emitter that was there all along. The hand-over now
 * advances the seed's phase by the refined Doppler's dilation over the
 * refine's whole periods. Sabotage: seed the live chain with the original
 * phase -> every seed red.
 *
 * doppler#1254, the search -> refine hand-off, one hand-over earlier: the
 * searcher decides a hit on a non-coherent sum over its dwell, and the
 * code phase it reports is that sum's peak -- the phase at the MIDDLE of
 * the dwell -- while the seed is applied at its end. At 45 dB-Hz the dwell
 * is 15 epochs (0.15 chip of drift, inside the refine Dll's pull-in); at
 * the 40 dB-Hz floor it is 88 epochs, 0.9 chip, past it: the refine Dll
 * sat where it was seeded, its detector saw no lobe, and the hand-over
 * was the unrefined seed, 1.1 kHz off, which the carrier loop can never
 * acquire. dp_correlator_build_handoff() now advances the phase by the drift
 * over half the dwell. Sabotage: pass 0.0 for the carrier at the receiver's
 * call site -> the floor's seeds red (the 45 dB-Hz ones survive it, which
 * is why the floor is in the test).
 *
 * The stimulus is the shipped channel at the specification's 20 ppm of a 2.5
 * GHz carrier with no rate (the specification's two worst cases do not
 * coincide); three seeds closing and one opening, every one must lock the code
 * and decode, at 45 dB-Hz with the margin the old test used and at the floor
 * with the shipped one. */
static int
_test_handover_under_clock_offset (void)
{
  const size_t sf        = 1023;
  const size_t spc       = 2;
  const double chip_rate = 5.0e6;
  const double fs        = chip_rate * (double)spc;
  const double sym_rate  = 2700.0;
  const double tsym      = fs / sym_rate;
  const size_t te        = sf * spc;
  const double carrier   = 2.5e9;
  /* the specification's 20 ppm: 50 kHz, 100 chips/s of dilation. Two operating
     points: 45 dB-Hz with a design margin of 19 dB, which sizes the same
     7-block, 42 ms refine dwell that the shipped 14 dB does at 40 dB-Hz
     (validate_refine_bias prints the margin -> dwell table) -- so #1249's
     old hand-over is 4 chips off, unambiguously outside the Dll's pull-in
     (over its 12 ms dwell it was 1.2 chips, a coin toss) -- and the
     40 dB-Hz floor itself with the shipped margin, where the searcher's
     dwell is long enough for #1254's smear to bite. */
  const double ppm         = 20.0;
  const size_t n_sym       = 2700; /* one second */
  const size_t pre_silence = te * 5 + 3;
  const double cn0s[2]     = { 45.0, 40.0 }; /* Es/N0 10.7 and 5.7 dB */
  const double margins[2]  = { 19.0, 14.0 };

  uint8_t *code = malloc (sf);
  uint32_t cst  = 13;
  for (size_t i = 0; i < sf; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);

  /* Three seeds closing (the code clock fast, the phase advancing), one
     opening (negative ppm: the clock slow, the phase retreating), at each
     operating point. */
  int decoded = 0, floor_decoded = 0;
  for (uint32_t trial = 0; trial < 8; trial++)
    {
      const uint32_t  seed      = 100 + trial % 4;
      const double    cn0       = cn0s[trial / 4];
      const double    margin_db = margins[trial / 4];
      const double    sign      = seed == 103 ? -1.0 : 1.0;
      float _Complex *x;
      size_t          n;
      double         *data;
      dp_dsss_dilated_capture (code, sf, spc, fs, tsym, carrier, sign * ppm,
                               0.0, cn0, n_sym, pre_silence, seed, &x, &n,
                               &data);
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          code, sf, chip_rate, sym_rate, chip_rate * (double)spc, 2, cn0, 1e-2,
          0.9, 1.2 * ppm * 1e-6 * carrier, 4, 8, 0, 0.5, 4, margin_db, 64, 8,
          false, 100000, carrier, 0.0, false, NULL, 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (rx != NULL);
      float _Complex *syms;
      size_t          n_syms = _stream (rx, x, n, te, &syms);
      double          ber = dp_dsss_sync_ber (syms, n_syms, data, n_sym + 4);
      printf ("  hand-over at %+.0f ppm, %.0f dB-Hz, seed %u: tracking %d, "
              "code %d, symbol %d, %zu symbols, BER %.3f, Doppler est "
              "%.0f Hz (truth %.0f), chip %.2f\n",
              sign * ppm, cn0, seed, dp_async_dsss_receiver_get_tracking (rx),
              dp_async_dsss_receiver_get_code_locked (rx),
              dp_async_dsss_receiver_get_symbol_locked (rx), n_syms, ber,
              dp_async_dsss_receiver_get_doppler_hz (rx),
              sign * ppm * 1e-6 * carrier,
              dp_async_dsss_receiver_get_chip_phase (rx));
      /* The hand-over's own claim, per seed: the live chain locks the
         dilated code. The carrier and the decode ride on the refine's
         Doppler; on the shipped look-back (0.5 dB, ten dumps per
         epoch) it lands within tens of Hz and every seed decodes. On
         the retired 100 dB look-back this test used to pass, the
         estimate keeps a third of the seed's error (#1252, measured by
         validate_refine_bias) and only a majority decoded. */
      DP_CHECK_MSG (dp_async_dsss_receiver_get_tracking (rx) == 1
                        && dp_async_dsss_receiver_get_code_locked (rx) == 1,
                    "the live chain locks the dilated code from the "
                    "hand-over");
      /* The decode inside this one second is claimed at 45 dB-Hz only:
         the floor's decode is held to the owner's 20 s lock allocation
         (_test_clock_offset_decodes_inside_the_allocation, below). */
      if (cn0 == 45.0)
        decoded += dp_async_dsss_receiver_get_symbol_locked (rx) == 1
                   && n_syms > n_sym / 2 && ber < 0.05;
      /* At the floor the code locks at about 0.4 s of the second, and
         the back half decodes (0.001 to 0.012 measured, doppler#3391).
         The first output there carries payload symbol 746 to 788, past a
         +-250 lag search, which read these rows as 0.45:
         dp_dsss_sync_ber() detects the lag wherever the data holds it. */
      else
        floor_decoded += ber < 0.05;
      free (syms);
      free (x);
      free (data);
      dp_async_dsss_receiver_destroy (rx);
    }
  DP_CHECK_MSG (decoded == 4, "and at 45 dB-Hz the carrier locks and "
                              "decodes on every seed inside a second");
  DP_CHECK_MSG (floor_decoded == 4, "and at the floor every seed's back half "
                                    "decodes, read at its own alignment");
  free (code);
  return 0;
}

/* The hand-over under the clock offset at the floor (40 dB-Hz, Es/N0
 * 5.7 dB), held to the owner's lock allocation, not to the one second the
 * test above runs: DP_CCSDS_415_LOCK_S (20 s, 2026-11-22). The scene is the
 * shipped channel streamed (dp_air_test.h: the synth, the front end's
 * converter, a DopplerChannel at 2.5 GHz, 20 ppm, so the code clock
 * dilates; the shipped awgn), since 20 s at 10 MSa/s does not fit a
 * capture. Per seed (three closing, one opening): the declared lock is the
 * first symbol from which all five flags (dp_s415_lock_flags) have been up
 * for 200 symbols, and it must come inside 20 s of arrival; from it, one
 * second of symbols is scored against the payload, aligned from the
 * scene's own truth (the symbol the first output sample carries,
 * dp_air_truth(), and the payload's bits, dp_air_symbol_bit()) within the
 * lag span dp_dsss_sync_ber() detects over, and must be under 0.05. The run
 * stops one second after the lock, so a draw that locks early costs about two
 * seconds. Each must hand over the fine estimate (ho_src 3): the fine design's
 * seed bound is Rs plus the search's row, not the span (+-60 kHz here), under
 * which no divisor of refine_segments covered it, the fine hand-over was
 * off, and two of the four seeds (102, 103) were handed over 1,124 and
 * 273 Hz off by the fallback and never locked. Sabotage: the span as the
 * bound -> ho_src is never 3 and 102 and 103 do not lock, red; the
 * allocation at 0.5 s -> red on the seeds that lock later; drop the truth's
 * base (s0 = 0) -> the payload lies past the lag search and the rate is
 * chance, red. */
static int
_test_clock_offset_decodes_inside_the_allocation (void)
{
  const size_t sf        = 1023;
  const size_t spc       = 2;
  const double chip_rate = 5.0e6;
  const double fs        = chip_rate * (double)spc;
  const double sym_rate  = 2700.0;
  const double carrier   = 2.5e9;
  const double ppm       = 20.0;
  const double cn0       = 40.0;
  const size_t push      = 4096;
  const size_t sustain   = 200;
  const size_t win       = (size_t)sym_rate; /* one second scored */
  uint8_t      code[1023];
  uint32_t     cst = 13;
  for (size_t i = 0; i < sf; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  const size_t n_bits
      = (size_t)(sym_rate * (DP_CCSDS_415_LOCK_S + 2.0)) + 1000;
  uint8_t        *bits = malloc (n_bits);
  const size_t    cap  = n_bits;
  float _Complex *syms = malloc (cap * sizeof *syms);
  float _Complex *x    = malloc (push * sizeof *x);
  DP_REQUIRE (bits && syms && x);
  int decoded = 0;
  for (uint32_t seed = 100; seed <= 103; seed++)
    {
      const double sign = seed == 103 ? -1.0 : 1.0;
      uint32_t     bst  = 0x5eedu + seed;
      for (size_t i = 0; i < n_bits; i++)
        bits[i] = (uint8_t)(dp_xs32 (&bst) & 1u);
      dp_air_emitter_t e = { 0 };
      e.code             = code;
      e.code_len         = sf;
      e.chip_rate        = chip_rate;
      e.sym_rate         = sym_rate;
      e.carrier_hz       = carrier;
      e.f0_hz            = sign * ppm * 1e-6 * carrier;
      e.cn0_dbhz         = cn0;
      e.lag_s            = 0.001;
      e.seed             = seed;
      e.bits             = bits;
      e.n_bits           = n_bits;
      /* Rendered at 2 samples a chip, the receive rate itself: at
         DP_AIR_SPC (4) the front end decimates by exactly 2, a plan whose
         group delay the converter does not publish, and the scene's
         truth (the symbol a sample carries) would be NaN. */
      e.spc = (unsigned)spc;
      dp_air_t air;
      DP_REQUIRE (dp_air_init (&air, &e, 1, fs, cn0, 7700u + seed, push));
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          code, sf, chip_rate, sym_rate, fs, 2, cn0, 1e-2, 0.9,
          1.2 * ppm * 1e-6 * carrier, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false,
          100000, carrier, 0.0, false, NULL, 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (rx != NULL);
      size_t ns = 0, run = 0, lock = SIZE_MAX;
      /* Each flag's longest sustained run, symbols: a draw that never
         locks says which flag never held. */
      size_t   qrun[DP_S415_N_FLAGS] = { 0 }, qbest[DP_S415_N_FLAGS] = { 0 };
      uint64_t first_in = UINT64_MAX;
      /* The hand-over's carrier against the truth at the first tracking
         call, and its source: a carrier that never locks may have been
         started outside the loop's edge. */
      double ho_err = NAN, seed_err = NAN;
      int    ho_src = -1;
      double t      = 0.0;
      for (uint64_t pos = 0;; pos += push)
        {
          t = (double)(pos + push) / fs;
          if (t > DP_CCSDS_415_LOCK_S + 2.0
              || (lock != SIZE_MAX && ns >= lock + win))
            break;
          DP_REQUIRE (dp_air_next (&air, x, push));
          const size_t k = dp_async_dsss_receiver_steps (
              rx, x, push, syms + ns, ns < cap ? cap - ns : 0);
          if (k && first_in == UINT64_MAX)
            first_in = pos + push; /* the first output's block */
          /* The seed's error against the truth, at the first refining
             call, in symbol rates: the fine design's bound is Rs plus the
             search's row, so a configuration that pushes toward it shows
             here before it fails. */
          if (isnan (seed_err) && rx->state == DP_ASYNC_DSSS_RX_REFINING)
            seed_err = rx->seed_doppler_hz_est
                       - dp_air_truth (&air, 0, pos + push).car_hz;
          if (isnan (ho_err) && rx->state == DP_ASYNC_DSSS_RX_TRACKING)
            {
              ho_err = dp_async_dsss_receiver_get_doppler_hz (rx)
                       - dp_air_truth (&air, 0, pos + push).car_hz;
              ho_src = dp_async_dsss_receiver_get_handover_source (rx);
            }
          unsigned char f[DP_S415_N_FLAGS];
          dp_s415_lock_flags (rx, f);
          int all = 1;
          for (size_t q = 0; q < DP_S415_N_FLAGS; q++)
            {
              all &= f[q] != 0;
              qrun[q]  = f[q] ? qrun[q] + k : 0;
              qbest[q] = qrun[q] > qbest[q] ? qrun[q] : qbest[q];
            }
          for (size_t j = 0; j < k && lock == SIZE_MAX; j++)
            {
              run = all ? run + 1 : 0;
              if (run >= sustain)
                lock = ns + j + 1 - sustain;
            }
          ns += k;
        }
      const double t_lock
          = lock == SIZE_MAX ? NAN
                             : (double)first_in / fs + (double)lock / sym_rate;
      double ber = 0.5;
      if (lock != SIZE_MAX && ns >= lock + win)
        {
          /* The payload symbol the first output carries, from the truth
             at its block, less the 250 symbols the block's span and the
             hand-over's own offset may move it: the window is MEASURED
             against that stretch of the truth by the one helper
             (dp_dsss_sync_ber(), aligned by the BER meter's sync, its lag
             then 0 to 500), not searched for its best lag (#3396). */
          const long s0 = dp_air_truth (&air, 0, first_in).symbol;
          DP_REQUIRE_MSG (s0 >= 0, "the scene's truth places the first "
                                   "output symbol");
          const size_t n_tr = win + 500;
          double      *tr   = malloc (n_tr * sizeof *tr);
          DP_REQUIRE_MSG (tr != NULL, "the truth's stretch allocates");
          for (size_t j = 0; j < n_tr; j++)
            {
              const int b = dp_air_symbol_bit (
                  &air, 0, s0 + (long)lock - 250 + (long)j);
              /* +1 is BPSK's symbol 0; off the truth (b < 0) a constant */
              tr[j] = b == 1 ? -1.0 : 1.0;
            }
          ber = dp_dsss_sync_ber (syms + lock, win, tr, n_tr);
          free (tr);
        }
      printf ("  clock offset %+.0f ppm, %.0f dB-Hz, seed %u: lock at %.2f s "
              "(allocation %.0f s), BER %.4f over the back half of the "
              "second after it; "
              "seed %+.1f Hz off (%+.3f Rs), hand-over %+.2f Hz off "
              "(ho_src %d); "
              "longest run up, symbols: sym %zu code %zu car %zu demod %zu "
              "sync %zu\n",
              sign * ppm, cn0, seed, t_lock, DP_CCSDS_415_LOCK_S, ber,
              seed_err, seed_err / sym_rate, ho_err, ho_src,
              qbest[DP_S415_FLAG_SYM], qbest[DP_S415_FLAG_CODE],
              qbest[DP_S415_FLAG_CAR], qbest[DP_S415_FLAG_DEMOD],
              qbest[DP_S415_FLAG_SYNC]);
      decoded += !isnan (t_lock) && t_lock <= DP_CCSDS_415_LOCK_S && ber < 0.05
                 && ho_src == DP_ASYNC_DSSS_RX_HO_FINE;
      dp_async_dsss_receiver_destroy (rx);
      dp_air_free (&air);
    }
  DP_CHECK_MSG (decoded == 4, "at the floor the clock-offset hand-over "
                              "locks inside the allocation and decodes");
  free (bits);
  free (syms);
  free (x);
  return 0;
}

/* the specification's own literal Es/N0=5dB floor, same geometry/ramp as
 * _test_spec_ramp_decode() above. task #99's own cliff at this exact
 * operating point was ALREADY characterized as "pure-SNR, rate-
 * independent" with "Acquisition's own hit quality/reliability... the
 * leading remaining candidate, not yet directly inspected" (FINISHING_
 * PLAN.md). Direct measurement while building this object CONFIRMED that
 * diagnosis and ruled out this object's own refine stage as the fix:
 * the ALREADY-SHIPPED, already-validated `DsssReceiver` fails to decode
 * (BER~0.43, lock~0.55) at this exact Es/N0 even given a trivial STATIC
 * ZERO Doppler offset -- no frequency estimation error at all, coarse or
 * refined. So this object cannot be expected to decode at the specification's
 * literal floor either (task #99's real fix is elsewhere -- see the comment
 * above); this test instead checks the two things THIS object's own
 * refine stage is actually responsible for: the state machine reaches
 * tracking (doesn't stall) and the refined Doppler estimate is finite/
 * sane (not NaN/garbage), not full decode. */
static int
_test_spec_combined_scenario_at_spec_floor (void)
{

  const size_t sf            = 1023;
  const size_t spc           = 2;
  const double chip_rate     = 3.069e6;
  const double fs            = chip_rate * (double)spc;
  const double sym_rate      = 2700.0;
  const double tsym          = fs / sym_rate;
  const size_t te            = sf * spc;
  const double rate_hz_per_s = 500.0;
  const size_t n_sym         = 2430;
  const size_t pre_silence   = te * 5 + 3;
  const double esn0_db       = 5.0; /* the specification's own floor */
  const double cn0
      = esn0_db + 10.0 * log10 (sym_rate); /* es_n0_to_cn0_dbhz() */

  uint8_t *code = malloc (sf);
  uint32_t cst  = 13;
  for (size_t i = 0; i < sf; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_ramp_capture (code, sf, spc, fs, tsym, rate_hz_per_s, cn0, n_sym,
                        pre_silence, 21, &x, &n, &data);

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, sf, chip_rate, sym_rate, chip_rate * (double)spc, 2, cn0, 1e-2,
      0.9, 500.0, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (code);
      free (x);
      free (data);
      return 1;
    }

  float _Complex *syms;
  size_t          n_syms = _stream (rx, x, n, te, &syms);
  (void)n_syms;

  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  double dh = dp_async_dsss_receiver_get_doppler_hz (rx);
  DP_CHECK (isfinite (dh));

  free (syms);
  free (x);
  free (data);
  free (code);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* AWGN-only Es/N0 decode floor at the specification's own geometry
 * (Gold-1023, 3.069 Mcps, 2700 bps asynchronous BPSK, spc=2), ZERO Doppler --
 * characterizes the decode floor, independent of Doppler and of the aiding
 * path. Generated with the wfmgen C API (dp_wfm_cont_dsss_chips) so this test
 * exercises the same continuous-DSSS builder the wfmgen tool ships. Sweeps
 * Es/N0 and prints three metrics (visible under `ctest -V`) so the floor is
 * a tracked, inspectable quantity: the truth-referenced BER PLUS two
 * truth-free validators that cannot be fooled by a lucky BER lag/polarity --
 * the self-referenced EVM (each symbol vs its OWN hard decision, no lag) and
 * the blind M2M4 SNR (snr_m2m4_db, moment-based, no reference symbols).
 * AWGN-only, this receiver decodes at the use case's floor, 4 dB
 * (DP_CCSDS_415_FLOOR_ESN0_DB), and above. The BER is scored from the symbol
 * the first output carries (the record's own timing), so the receiver's
 * latency, which grows toward the floor, never moves the payload out of the
 * lag search (scoring from a fixed symbol reads a false floor; the EVM/M2M4
 * corroboration is what tells the two apart).
 */
static int
_test_awgn_esn0_floor (void)
{
  const size_t sf = 1023, spc = 2;
  const double chip_rate = 3.069e6, sym_rate = 2700.0;
  const double fs  = chip_rate * (double)spc;
  const double cps = chip_rate / sym_rate; /* 1136.67, non-integer */
  /* 2 s: the observed-lock window needs the pull-in inside the record. A
     hand-over at the search's edge (the 8 dB draw's, -100 Hz, 1.3 B_L of
     the carrier loop at the rule's bn) pulls in in about 1 s, well inside
     the 20 s allocation; a record much shorter than that ends mid
     pull-in. */
  const size_t n_sym = 5400;
  /* The draw's first n_head bits and its noise come from one stream and
     the bits past them from a stream of their own. */
  const size_t n_head = 1508;

  uint8_t *code = malloc (sf);
  dp_dsss_gold_1023 (code);
  size_t ones = 0;
  for (size_t i = 0; i < sf; i++)
    ones += code[i];
  DP_CHECK (ones > 480 && ones < 544); /* a valid Gold-1023 is ~balanced */

  printf ("  AWGN-only Es/N0 floor (Gold-1023, 3.069 Mcps, 2700 bps, "
          "no Doppler):\n");
  const double esn0_pts[] = { 4.0, 5.0, 6.0, 8.0, 10.0 };
  const size_t n_pts      = sizeof esn0_pts / sizeof esn0_pts[0];
  double       ber_at[5]  = { 1, 1, 1, 1, 1 };
  double       evm_at[5]  = { 0, 0, 0, 0, 0 };
  double       snr_at[5]  = { 0, 0, 0, 0, 0 };
  size_t       win_at[5]  = { 0, 0, 0, 0, 0 }; /* symbols M2M4 read */
  /* The status record's three loop flags (doppler#3350), read against the
     detectors they publish after every call: each equal to its own, each
     seen up, and each pair seen apart, so a field filled from a sibling
     detector is red. */
  int rec_same = 1, rec_up[3] = { 0, 0, 0 }, rec_apart[3] = { 0, 0, 0 };

  for (size_t p = 0; p < n_pts; p++)
    {
      double   cn0    = esn0_pts[p] + 10.0 * log10 (sym_rate);
      size_t   n_data = n_sym + 8;
      uint8_t *dbits  = malloc (n_data);
      double  *dsym   = malloc (n_data * sizeof *dsym);
      uint32_t st     = 0x51ced00du + (uint32_t)p;
      uint32_t st2    = 0x9e3779b9u + (uint32_t)p;
      for (size_t i = 0; i < n_data; i++)
        {
          dbits[i] = (uint8_t)(dp_xs32 (i < n_head ? &st : &st2) & 1u);
          dsym[i]  = 1.0 - 2.0 * (double)dbits[i]; /* transmitted BPSK sym */
        }

      size_t   n_chips = (size_t)((double)n_sym * cps) + 2 * sf;
      uint8_t *chips   = malloc (n_chips);
      dp_wfm_cont_dsss_chips (code, sf, dbits, n_data, cps, n_chips, chips);

      size_t          pre = sf * spc * 5 + 3;
      size_t          n   = n_chips * spc;
      size_t          tot = pre + n;
      float _Complex *x   = calloc (tot, sizeof *x);
      dp_dsss_add_awgn (x, tot, fs, cn0, st); /* the shipped noise, #689 */
      for (size_t i = 0; i < n; i++)
        x[pre + i] += (float)(1.0 - 2.0 * (double)chips[i / spc]);

      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          code, sf, chip_rate, sym_rate, chip_rate * (double)spc, 2, cn0, 1e-3,
          0.9, 100.0, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0,
          false, NULL, 0.0, true, -1, 0, 0.0);
      /* The observed-lock window (dp_ber_lock_all, the five flags the
         receiver publishes, each sustained): every metric is read from
         the moment the link is locked, so a pull-in is never scored. A
         link that never locks scores chance. */
      float _Complex *syms   = malloc (tot * sizeof *syms);
      unsigned char  *fl     = calloc (DP_S415_N_FLAGS * tot, 1);
      size_t          n_syms = 0, first_in = 0;
      for (size_t pos = 0; rx && pos < tot; pos += sf * spc)
        {
          const size_t take = pos + sf * spc <= tot ? sf * spc : tot - pos;
          const size_t k    = dp_async_dsss_receiver_steps (
              rx, x + pos, take, syms + n_syms, tot - n_syms);
          if (k && !first_in)
            first_in = pos + take; /* the first output's call */
          unsigned char f[DP_S415_N_FLAGS];
          dp_s415_lock_flags (rx, f);
          {
            const dp_async_dsss_receiver_status_t sr
                = dp_async_dsss_receiver_status (rx);
            const int fl3[3] = { sr.carrier_locked, sr.demod_carrier_locked,
                                 sr.sync_locked };
            /* The detectors themselves: the truth the record is held to,
               and the precondition that tells them apart, read without
               the face under test. */
            const int det[3] = { dp_carrier_nda_get_locked (&rx->car),
                                 rx->rx ? rx->rx->l.car_lock.locked : 0,
                                 rx->rx ? rx->rx->l.timing.lock.locked
                                              && rx->rx->l.timing.settled
                                        : 0 };
            for (int q = 0; q < 3; q++)
              {
                rec_same &= fl3[q] == det[q];
                rec_up[q] |= fl3[q];
                rec_apart[q] |= det[q] != det[(q + 1) % 3];
              }
          }
          for (size_t j = 0; j < k; j++)
            for (size_t q = 0; q < DP_S415_N_FLAGS; q++)
              fl[q * tot + n_syms + j] = f[q];
          n_syms += k;
        }
      const unsigned char *fp[DP_S415_N_FLAGS];
      for (size_t q = 0; q < DP_S415_N_FLAGS; q++)
        fp[q] = fl + q * tot;
      const int64_t at = dp_ber_lock_all (fp, DP_S415_N_FLAGS, n_syms, 200,
                                          0.9, n_syms, NULL);
      const size_t  w0 = at >= 0 ? (size_t)at : 0;
      /* The symbol the first output carries: the record's own timing, the
         sample of the first output's call less the silence, over the
         samples a symbol. The receiver's latency (search, refine, the fine
         dwell) grows toward the floor; scored from symbol 0 instead, the
         +-250 lag search missed it at 4 and 5 dB (best lag 522 and 318)
         and read chance on a link that decodes. */
      const size_t base
          = first_in > pre
                ? (size_t)((double)(first_in - pre) / (cps * (double)spc))
                : 0;
      double ber
          = at >= 0 && w0 + base < n_data
                ? dp_dsss_sync_ber (syms + w0, n_syms - w0, dsym + w0 + base,
                                    n_data - w0 - base)
                : 0.5;
      double evm = dp_test_evm_db_hard (syms + w0, n_syms - w0); /* no lag */
      double snr = dp_test_m2m4_snr_db (syms + w0, n_syms - w0); /* blind */
      /* dp_test_m2m4_snr_db() reads the window's second half. */
      win_at[p] = (n_syms - w0) - (n_syms - w0) / 2;
      free (fl);
      ber_at[p] = ber;
      evm_at[p] = evm;
      snr_at[p] = snr;
      /* Print all three: ber is the truth-referenced number; evm (self-
         referenced, no lag) and the blind M2M4 SNR are the independent
         validators that can't be fooled by a lucky-lag false pass. */
      printf ("    Es/N0=%4.1f dB  cn0=%5.1f dB-Hz  tracking=%d  locked at "
              "%.2f s  ber=%.4f  evm=%6.1f dB  m2m4_snr=%5.1f dB\n",
              esn0_pts[p], cn0,
              rx ? dp_async_dsss_receiver_get_tracking (rx) : 0,
              at >= 0 ? (double)at / sym_rate : -1.0, ber, evm, snr);

      free (syms);
      dp_async_dsss_receiver_destroy (rx);
      free (x);
      free (chips);
      free (dsym);
      free (dbits);
    }
  free (code);
  DP_CHECK (rec_same);
  for (int q = 0; q < 3; q++)
    {
      DP_CHECK (rec_up[q]);
      DP_REQUIRE (rec_apart[q]); /* the control's precondition */
    }

  /* AWGN-only, the receiver decodes at every point down to the use case's
     floor, 4 dB (scored from the record's own timing, above). Failing case:
     score from symbol 0 (base 0) and 4 and 5 dB read chance, red. */
  for (size_t p = 0; p < n_pts; p++)
    DP_CHECK (ber_at[p] < 0.05);

  /* Independent, truth-free corroboration (no lag, no reference symbols):
     the self-referenced EVM and blind M2M4 SNR must AGREE with the BER
     verdict and degrade monotonically toward the floor -- this is what makes
     the floor call robust rather than a BER-lag artifact. A locked
     constellation is tight (EVM ~ -Es/N0) with real symbol SNR; toward the
     floor both worsen. */
  DP_CHECK (evm_at[4] < -8.0); /* 10 dB locked: tight */
  /* 10 dB locked: real symbol SNR. The bound tells the label from one
     3 dB off (its failing case: a 7 dB link read at 10): their midpoint,
     8.5 dB, which holds while M2M4's own spread at the window this row read
     leaves that half-gap three sd wide. The spread is measured here, on
     clean BPSK in AWGN at the same length, at 10 dB and at 7. The receiver's
     own loss (EVM -9.5 dB at 10 dB) sits inside the half-gap; a bound at
     the label (10.0) would count none of it (#689). */
  {
    const size_t win = win_at[4];
    DP_REQUIRE (win >= 100);
    float _Complex *clean = malloc (win * sizeof *clean);
    DP_REQUIRE (clean != NULL);
    double mean[2] = { 0, 0 }, sd[2] = { 0, 0 };
    for (int lv = 0; lv < 2; lv++)
      {
        const double esn0 = lv ? 7.0 : 10.0;
        /* dp_cgauss() has E|z|^2 = 1, so sigma^2 is N0 at Es = 1. */
        const double sig = sqrt (pow (10.0, -esn0 / 10.0));
        double       s1 = 0.0, s2 = 0.0;
        for (uint32_t r = 0; r < 16; r++)
          {
            uint32_t st = 0x2d2d2d2du + 977u * r + 31u * (uint32_t)lv;
            for (size_t i = 0; i < win; i++)
              {
                const double _Complex z = dp_cgauss (&st);
                clean[i] = (float _Complex) ((dp_bit (&st) > 0 ? 1.0 : -1.0)
                                             + sig * z);
              }
            const double e = dp_snr_m2m4_db (clean, win);
            s1 += e;
            s2 += e * e;
          }
        mean[lv] = s1 / 16.0;
        sd[lv]   = sqrt (fmax (s2 / 16.0 - mean[lv] * mean[lv], 0.0));
      }
    free (clean);
    printf ("  M2M4 over %zu symbols: %.2f +- %.2f dB at 10 dB, %.2f +- "
            "%.2f at 7 dB; the row read %.2f, the bound 8.5\n",
            win, mean[0], sd[0], mean[1], sd[1], snr_at[4]);
    DP_CHECK (3.0 * sd[0] < 1.5 && 3.0 * sd[1] < 1.5);
    DP_CHECK (mean[1] < 8.5); /* the failing case is refused */
    DP_CHECK (snr_at[4] > 8.5);
  }
  DP_CHECK (evm_at[0]
            > evm_at[3] + 3.0); /* 4 dB EVM >= 3 dB worse than 8 dB */
  DP_CHECK (snr_at[0]
            < snr_at[3] - 2.0); /* 4 dB blind SNR collapses vs 8 dB */
  return 0;
}

/* Exercise every read-only accessor and the three raw sub-loop reconfigure
 * entry points (search grid / lock detector / track chain), including the
 * chain-reconfigure rejection paths. These are thin delegations the algorithm
 * tests above never call, so they carry no signal dependence — a freshly
 * created (pre-lock) receiver reaches all of them. */
/* Noise alone at the capture's own sigma for `cn0_dbhz` -- the emitter
 * switched off, the channel still there. */
static float _Complex *
_noise_tail (size_t n, double fs, double cn0_dbhz, uint32_t seed)
{
  float _Complex *x = calloc (n, sizeof *x);
  dp_dsss_add_awgn (x, n, fs, cn0_dbhz, seed); /* the shipped noise, #689 */
  return x;
}

/* The CODE7 fixture's receiver: every number the lifecycle tests use, the
 * release interval and reacquire given. Most of them seed it (seed())
 * rather than wait on its own search. `fine` is 1 except where a test
 * needs the receiver whose refine is CarrierAcquisition, which tracks a
 * seed unconfirmed (NO_FINE_*). */
static dp_async_dsss_receiver_state_t *
_searching_rx_est (int fine, double cn0, double sym_rate, double fade_hold_s,
                   bool reacquire)
{
  return dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, sym_rate, 4.0 * 1.0e6, 2, cn0, 1e-2, 0.9,
      fine ? 500.0 : NO_FINE_CODE7_HZ, 4, 8, 0, fine ? 0.5 : NO_FINE_DB, 4,
      14.0, 32, 8, false, 100000, 0.0, fade_hold_s, reacquire, NULL, 0.0, true,
      -1, 0, 0.0);
}

static dp_async_dsss_receiver_state_t *
_searching_rx (double cn0, double sym_rate, double fade_hold_s, bool reacquire)
{
  return _searching_rx_est (1, cn0, sym_rate, fade_hold_s, reacquire);
}

/* Records a probe has written, from the context's own table (the
 * post-decimation, post-drop count), or UINT64_MAX when the name is not
 * registered -- so a missing probe and a silent one read differently. */
static uint64_t
_tlm_emitted (const dp_tlm_t *t, const char *name)
{
  for (uint32_t i = 0; i < t->n_probes; i++)
    if (strcmp (t->probes[i].name, name) == 0)
      return t->probes[i].emitted;
  return UINT64_MAX;
}

/* set_telemetry is a forwarder, and its contract is what the forwarding
 * survives. A seed destroys the Dll, the resampler and the demodulator and
 * builds new ones, so an attach made once must be re-applied to the new
 * loops; the hold puts back the carrier loop's state but not its attachment;
 * and dp_costas_update() emits nothing, so the receiver must flush the
 * carrier's probes itself. Each of those, if missed, leaves a probe silent
 * that this test requires to keep counting. */
static int
_test_telemetry_follows_the_loops (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double tsym        = fs / 35714.29;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, 35714.29, 0.0, false);
  dp_tlm_t *t = dp_tlm_create (1 << 18);
  DP_CHECK (rx != NULL && t != NULL);
  if (!rx || !t)
    return 1;

  /* Refusals register nothing: decim 0, and a prefix that leaves even the
     receiver's first-level names ("<p>.car") no room. */
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 0)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (
                rx, t, "abcdefghijklmnopqrstuvwxyz0123", 1)
            == DP_ERR_INVALID);
  DP_CHECK (dp_tlm_probe_count (t) == 0);
  /* A prefix the carrier's names fit ("<p>.car.locked") and the
     demodulator's deepest does not ("<p>.demod.agc.level_db"): the loops
     are attached to a scratch context first, which finds the refusal, so
     nothing registers here either -- no dead slots (#1897). */
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, t, "abcdefghijklmnop", 1)
            == DP_ERR_INVALID);
  DP_CHECK (dp_tlm_probe_count (t) == 0);
  DP_CHECK (rx->tlm == NULL);

  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  const size_t n_probes = dp_tlm_probe_count (t);
  DP_CHECK (rx->car.tlm.ctx == t);
  /* The carrier, the code loop, the demodulator and the search, all
     registered and none run yet. The loop-filter outputs are among them, both
     views of each (the integrator, ".freq"/".rate", and the whole command,
     ".nco"), and so is the receiver's own symbol-lock decision. */
  const char *outputs[]
      = { "rx.car.freq", "rx.car.nco",     "rx.code.rate",
          "rx.code.nco", "rx.demod.car.e", "rx.demod.sync.rate",
          "rx.sym.lock", "rx.sym.locked",  "rx.sym.num",
          "rx.sym.den" };
  enum
  {
    N_OUT = sizeof outputs / sizeof outputs[0]
  };
  for (size_t i = 0; i < N_OUT; i++)
    DP_CHECK_MSG (_tlm_emitted (t, outputs[i]) == 0, outputs[i]);
  /* The demodulator's carrier loop is off: no frequency of its own. */
  DP_CHECK (dp_tlm_probe_id (t, "rx.demod.car.freq") < 0);
  DP_CHECK (dp_tlm_probe_id (t, "rx.demod.car.nco") < 0);
  DP_CHECK (_tlm_emitted (t, "rx.acq.stat") == 0);

  /* Tracking: every loop's output is reporting. */
  float _Complex *syms;
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  size_t n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1 && n_syms > 20);
  /* The symbol-lock pair: one record each per emitted symbol, and the
     last of each is the receiver's own decision as it stands. */
  DP_CHECK (_tlm_emitted (t, "rx.sym.lock") == n_syms);
  DP_CHECK (_tlm_emitted (t, "rx.sym.locked") == n_syms);
  DP_CHECK (_tlm_emitted (t, "rx.sym.num") == n_syms
            && _tlm_emitted (t, "rx.sym.den") == n_syms);
  /* The steer set reports at the steers, one record a steer, and the
     timing loop's terms with its other probes. */
  DP_CHECK_MSG (_tlm_emitted (t, "rx.code.steer.e") > 0
                    && _tlm_emitted (t, "rx.code.steer.e")
                           == _tlm_emitted (t, "rx.code.steer.integ"),
                "the code loop's steer set reports");
  DP_CHECK (_tlm_emitted (t, "rx.demod.sync.integ")
            == _tlm_emitted (t, "rx.demod.sync.e"));
  {
    const int id_lock   = dp_tlm_probe_id (t, "rx.sym.lock");
    const int id_locked = dp_tlm_probe_id (t, "rx.sym.locked");
    /* The instrumentation of async-dsss-receiver-measurements.md §4.11 (as
       planned) B: the symbol metric's two sums, the code loop's filter at each
       steer, and the timing loop's two filter terms. Each one's last record is
       the field it reads, as the receiver ends. */
    const int     id_num = dp_tlm_probe_id (t, "rx.sym.num");
    const int     id_den = dp_tlm_probe_id (t, "rx.sym.den");
    const int     id_se  = dp_tlm_probe_id (t, "rx.code.steer.e");
    const int     id_si  = dp_tlm_probe_id (t, "rx.code.steer.integ");
    const int     id_sp  = dp_tlm_probe_id (t, "rx.code.steer.prop");
    const int     id_ti  = dp_tlm_probe_id (t, "rx.demod.sync.integ");
    const int     id_tp  = dp_tlm_probe_id (t, "rx.demod.sync.prop");
    dp_tlm_rec_t *recs   = malloc ((1u << 18) * sizeof *recs);
    DP_REQUIRE (recs != NULL);
    DP_REQUIRE (id_num >= 0 && id_den >= 0 && id_se >= 0 && id_si >= 0
                && id_sp >= 0 && id_ti >= 0 && id_tp >= 0);
    const size_t n_rec     = dp_tlm_read (t, 1u << 18, recs, 1u << 18);
    float        last_lock = NAN, last_locked = NAN, l_num = NAN, l_den = NAN,
                 l_se = NAN, l_si = NAN, l_sp = NAN, l_ti = NAN, l_tp = NAN;
    for (size_t j = 0; j < n_rec; j++)
      {
        const int   pr = (int)recs[j].probe;
        const float v  = recs[j].value;
        if (pr == id_lock)
          last_lock = v;
        else if (pr == id_locked)
          last_locked = v;
        else if (pr == id_num)
          l_num = v;
        else if (pr == id_den)
          l_den = v;
        else if (pr == id_se)
          l_se = v;
        else if (pr == id_si)
          l_si = v;
        else if (pr == id_sp)
          l_sp = v;
        else if (pr == id_ti)
          l_ti = v;
        else if (pr == id_tp)
          l_tp = v;
      }
    DP_CHECK (last_lock == (float)dp_async_dsss_receiver_get_lock_metric (rx));
    DP_CHECK (last_locked
              == (float)dp_async_dsss_receiver_get_symbol_locked (rx));
    DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
    DP_CHECK_MSG (l_num == (float)rx->rx->l.blk_num
                      && l_den == (float)rx->rx->l.blk_den,
                  "sym.num and sym.den are the filling block's two sums");
    DP_CHECK_MSG (l_se == (float)rx->dll->last_error
                      && l_si == (float)rx->dll->lf.integ
                      && l_sp == (float)(rx->dll->lf.kp * rx->dll->last_error),
                  "the steer set is the code loop's filter at its last steer");
    DP_CHECK_MSG (l_ti == (float)rx->rx->l.timing.lf.integ
                      && l_tp
                             == (float)(rx->rx->l.timing.lf.kp
                                        * rx->rx->l.timing.last_error),
                  "the timing loop's filter terms, at its last symbol");
    free (recs);
  }
  uint64_t before[N_OUT];
  for (size_t i = 0; i < N_OUT; i++)
    {
      before[i] = _tlm_emitted (t, outputs[i]);
      DP_CHECK_MSG (before[i] > 0 && before[i] != UINT64_MAX, outputs[i]);
      if (before[i] == 0 || before[i] == UINT64_MAX)
        DP_TEST_ERR ("  %s wrote %llu records while tracking\n", outputs[i],
                     (unsigned long long)before[i]);
    }

  /* reset() and a new seed rebuild the chain twice: the new loops report
     under the same names, so the same ids and nothing new registers. */
  dp_async_dsss_receiver_reset (rx);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (dp_tlm_probe_count (t) == n_probes);
  for (size_t i = 0; i < N_OUT; i++)
    {
      const uint64_t now = _tlm_emitted (t, outputs[i]);
      DP_CHECK_MSG (now > before[i] && now != UINT64_MAX, outputs[i]);
      if (now <= before[i] || now == UINT64_MAX)
        DP_TEST_ERR ("  %s: %llu records after the re-seed, %llu before\n",
                     outputs[i], (unsigned long long)now,
                     (unsigned long long)before[i]);
      before[i] = now;
    }

  /* A restore keeps the attachment: the blob carries none, and the
     children keep theirs live. */
  void *blob = malloc (dp_async_dsss_receiver_state_bytes (rx));
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK);
  free (blob);
  n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  for (size_t i = 0; i < N_OUT; i++)
    {
      const uint64_t now = _tlm_emitted (t, outputs[i]);
      DP_CHECK_MSG (now > before[i] && now != UINT64_MAX, outputs[i]);
      if (now <= before[i] || now == UINT64_MAX)
        DP_TEST_ERR ("  %s: %llu records after the restore, %llu before\n",
                     outputs[i], (unsigned long long)now,
                     (unsigned long long)before[i]);
      before[i] = now;
    }

  /* A refused re-attach leaves the receiver as it was, as a leaf's does:
     the dry run moves every loop off `t`, so the refusal must put them
     back. A second context and a prefix only the demodulator's deepest
     name refuses: nothing registers there, and `t` keeps counting. */
  dp_tlm_t *t2 = dp_tlm_create (1 << 10);
  DP_CHECK (t2 != NULL);
  DP_CHECK (
      dp_async_dsss_receiver_set_telemetry (rx, t2, "abcdefghijklmnop", 1)
      == DP_ERR_INVALID);
  DP_CHECK (dp_tlm_probe_count (t2) == 0);
  DP_CHECK (dp_tlm_probe_count (t) == n_probes);
  DP_CHECK (rx->tlm == t && strcmp (rx->tlm_prefix, "rx") == 0);
  DP_CHECK (rx->car.tlm.ctx == t);
  n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  for (size_t i = 0; i < N_OUT; i++)
    {
      const uint64_t now = _tlm_emitted (t, outputs[i]);
      DP_CHECK_MSG (now > before[i] && now != UINT64_MAX, outputs[i]);
      if (now <= before[i] || now == UINT64_MAX)
        DP_TEST_ERR ("  %s: %llu records after a refused re-attach, %llu "
                     "before\n",
                     outputs[i], (unsigned long long)now,
                     (unsigned long long)before[i]);
      before[i] = now;
    }
  dp_tlm_destroy (t2);

  /* A table one slot short of the attach is refused with nothing
     registered (the scratch knows every name, so it knows the count), and
     one with exactly enough room takes it. Filler names never collide with
     the receiver's. */
  for (size_t room = n_probes - 1; room <= n_probes; room++)
    {
      dp_tlm_t *full = dp_tlm_create (1 << 10);
      DP_CHECK (full != NULL);
      if (!full)
        break;
      for (size_t i = 0; i < DP_TLM_MAX_PROBES - room; i++)
        {
          char nm[DP_TLM_NAME_MAX];
          (void)snprintf (nm, sizeof nm, "fill.%zu", i);
          DP_CHECK (dp_tlm_probe (full, nm, 1) >= 0);
        }
      const size_t before_n = dp_tlm_probe_count (full);
      const int r = dp_async_dsss_receiver_set_telemetry (rx, full, "rx", 1);
      if (room < n_probes)
        {
          DP_CHECK_MSG (r == DP_ERR_INVALID, "one slot short attached");
          DP_CHECK_MSG (dp_tlm_probe_count (full) == before_n,
                        "a refused attach left names behind");
          DP_CHECK (rx->tlm == t);
        }
      else
        {
          DP_CHECK_MSG (r == DP_OK, "exactly enough room was refused");
          DP_CHECK (dp_tlm_probe_count (full) == DP_TLM_MAX_PROBES);
          DP_CHECK (rx->tlm == full);
          DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1)
                    == DP_OK);
          dp_tlm_every_event (t);
        }
      dp_tlm_destroy (full);
    }
  DP_CHECK (rx->tlm == t && dp_tlm_probe_count (t) == n_probes);

  /* NULL detaches every loop: the live chain first -- a rebuild would hand
     back fresh, unattached loops and hide a detach that missed one. Then
     across a rebuild too. */
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, NULL, NULL, 1) == DP_OK);
  DP_CHECK (rx->tlm == NULL);
  DP_CHECK (rx->car.tlm.ctx == NULL);
  n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  for (size_t i = 0; i < N_OUT; i++)
    DP_CHECK_MSG (_tlm_emitted (t, outputs[i]) == before[i], outputs[i]);
  dp_async_dsss_receiver_reset (rx);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  for (size_t i = 0; i < N_OUT; i++)
    DP_CHECK_MSG (_tlm_emitted (t, outputs[i]) == before[i], outputs[i]);

  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  free (x);
  free (data);
  return 0;
}

/* The searching flavor carries a fourth instrumented child, its search
 * engine, which no rebuild touches: attached with the loops, kept by a
 * refused re-attach, and detached with them -- or a searching receiver
 * would keep a context the caller may destroy. */
static int
_test_telemetry_reaches_the_search (void)
{
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 4.0 * 1.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4, 8,
      0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true,
      -1, 0, 0.0);
  dp_tlm_t *t  = dp_tlm_create (1 << 12);
  dp_tlm_t *t2 = dp_tlm_create (1 << 12);
  DP_CHECK (rx != NULL && rx->acq != NULL && t != NULL && t2 != NULL);
  if (!rx || !rx->acq || !t || !t2)
    return 1;
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  DP_CHECK (rx->acq->search->tlm.ctx == t);
  DP_CHECK (dp_tlm_probe_id (t, "rx.acq.stat") >= 0);
  DP_CHECK (
      dp_async_dsss_receiver_set_telemetry (rx, t2, "abcdefghijklmnop", 1)
      == DP_ERR_INVALID);
  DP_CHECK (rx->acq->search->tlm.ctx == t && dp_tlm_probe_count (t2) == 0);
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, NULL, NULL, 1) == DP_OK);
  DP_CHECK (rx->acq->search->tlm.ctx == NULL);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t2);
  dp_tlm_destroy (t);
  return 0;
}

/* seed() is a method of the searching flavor too -- an outside hit beats
 * its own search and skips it -- and it checks its arguments: the phase is
 * a code phase, so [0, code_len), and nothing non-finite. */
static int
_test_seed_on_searching_flavor (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (x);
      free (data);
      return 1;
    }
  DP_CHECK (dp_async_dsss_receiver_status (rx).state
            == DP_ASYNC_DSSS_RX_SEARCHING);

  /* Range: the code has 7 chips, so 7.0 is one past the end. */
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 7.0, 0.0, cn0) == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, -0.5, 0.0, cn0)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, NAN, 0.0, cn0) == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, INFINITY, cn0)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 0); /* untouched */

  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 1);
  /* Assigned once: a receiver that holds a seed refuses another, refining
     or tracking, until reset() releases it. Sabotage: accept a seed in any
     state but lost -> red. */
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 3.0, 0.0, cn0) == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 1);

  float _Complex *syms;
  size_t n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 3.0, 0.0, cn0) == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (n_syms > 20);
  DP_CHECK (dp_dsss_sync_ber (syms, n_syms, data, n_sym + 4) < 0.05);
  DP_CHECK (dp_test_evm_db_hard (syms, n_syms) < -8.0);

  /* reset() on this flavor is still the search. */
  dp_async_dsss_receiver_reset (rx);
  DP_CHECK (dp_async_dsss_receiver_status (rx).state
            == DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 0);

  free (syms);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* Feed `x` in `chunk`-sample blocks to a tracking receiver, keeping the
 * release clock's own book: the longest run of both flags down, in samples,
 * at the moment lost first reads 1 (or at the end). Returns 1 if lost
 * fired. */
static int
_feed_until_lost (dp_async_dsss_receiver_state_t *rx, const float _Complex *x,
                  size_t n, size_t chunk, uint64_t *both_down_run_at_lost,
                  uint64_t *fed_at_lost)
{
  float _Complex *tmp  = malloc (chunk * sizeof *tmp);
  uint64_t        run  = 0;
  uint64_t        fed  = 0;
  int             lost = 0;
  for (size_t pos = 0; pos < n && !lost; pos += chunk)
    {
      size_t take = (pos + chunk <= n) ? chunk : n - pos;
      (void)dp_async_dsss_receiver_steps (rx, x + pos, take, tmp, chunk);
      fed += take;
      lost = dp_async_dsss_receiver_get_lost (rx);
      /* Read AFTER the call, as the object does; a lost receiver's flags
       * are frozen where they were. */
      if (dp_async_dsss_receiver_get_code_locked (rx)
          || dp_async_dsss_receiver_get_symbol_locked (rx))
        run = 0;
      else
        run += take;
    }
  free (tmp);
  *both_down_run_at_lost = run;
  *fed_at_lost           = fed;
  return lost;
}

/* The release rule, section 11.2: both flags down, without a break, for
 * longer than fade_hold_s -> lost; not a sample before; never at 0; and
 * lost is inert until reset(), which hands the object back idle. */
static int
_test_lost_after_switch_off (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;
  const double confirm_s   = 0.02;                /* 80 000 samples at fs */
  const size_t tail_n      = (size_t)(0.25 * fs); /* 0.25 s of "off"  */
  const size_t chunk       = 1024;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);
  float _Complex *off = _noise_tail (tail_n, fs, cn0, 99);

  /* Three receivers on the same capture: the rule armed, the rule off, and
   * the rule armed past the tail's length. */
  const double intervals[3] = { confirm_s, 0.0, 10.0 };
  const int    expect[3]    = { 1, 0, 0 };
  for (int k = 0; k < 3; k++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx (cn0, 35714.29, intervals[k], false);
      DP_CHECK (rx != NULL);
      if (!rx)
        continue;
      DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
      float _Complex *syms;
      size_t          n_syms
          = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
      free (syms);
      DP_CHECK (n_syms > 20);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
      DP_CHECK (dp_async_dsss_receiver_get_code_locked (rx) == 1);
      DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
      DP_CHECK (dp_async_dsss_receiver_get_lost (rx) == 0);

      uint64_t run = 0, fed = 0;
      int      lost = _feed_until_lost (rx, off, tail_n, chunk, &run, &fed);
      DP_CHECK (lost == expect[k]);
      if (k == 0)
        {
          /* Not a sample early: the run of both-down at the transition is
           * longer than the interval, and the interval is what it was
           * asked to be. */
          DP_CHECK (rx->fade_hold_samples
                    == (uint64_t)llround (confirm_s * fs));
          DP_CHECK (run > rx->fade_hold_samples);
          /* Nor late (#2461 #15): the clock is read after every period, so
           * the release lands within one call past the interval. */
          DP_CHECK (run <= rx->fade_hold_samples + (uint64_t)chunk);
          DP_CHECK (fed < (uint64_t)tail_n); /* well inside the tail */
          DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 0);

          /* Lost is inert: samples are discarded, a seed is refused, the
           * blob carries the state, and reset() gives the object back. */
          float _Complex tmp[64];
          double chip_before = dp_async_dsss_receiver_get_chip_phase (rx);
          DP_CHECK (
              dp_async_dsss_receiver_steps (rx, x + pre_silence, 64, tmp, 64)
              == 0);
          DP_CHECK (dp_async_dsss_receiver_get_lost (rx) == 1);
          DP_CHECK (dp_async_dsss_receiver_get_chip_phase (rx) == chip_before);
          DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0)
                    == DP_ERR_INVALID);

          size_t cb   = dp_async_dsss_receiver_state_bytes (rx);
          void  *blob = malloc (cb);
          dp_async_dsss_receiver_get_state (rx, blob);
          dp_async_dsss_receiver_state_t *rx2
              = _searching_rx (cn0, 35714.29, intervals[k], false);
          DP_CHECK (rx2 != NULL);
          if (rx2)
            {
              DP_CHECK (dp_async_dsss_receiver_set_state (rx2, blob) == DP_OK);
              DP_CHECK (dp_async_dsss_receiver_get_lost (rx2) == 1);
              dp_async_dsss_receiver_destroy (rx2);
            }
          free (blob);

          dp_async_dsss_receiver_reset (rx);
          DP_CHECK (dp_async_dsss_receiver_get_lost (rx) == 0);
          DP_CHECK (dp_async_dsss_receiver_status (rx).state
                    == DP_ASYNC_DSSS_RX_SEARCHING);
          DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
        }
      else
        {
          /* Still tracking, on noise: the rule did not fire. */
          DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
          DP_CHECK (dp_async_dsss_receiver_get_lost (rx) == 0);
        }
      dp_async_dsss_receiver_destroy (rx);
    }

  free (off);
  free (x);
  free (data);
  return 0;
}

/* reacquire, the pool's release (async-dsss-receiver.md section 10): a
 * searching receiver created with it releases on symbol lock alone and goes
 * back to SEARCHING by itself -- never lost, never waiting for reset() -- and
 * locks the next signal that arrives. Three phases on one object: the signal
 * (it tracks and decodes), the emitter switched off past the hold time
 * (it returns to searching, and keeps searching: samples are consumed, nothing
 * is emitted), and the signal back (it acquires and decodes again). The same
 * object without reacquire goes lost on the same tail, which is the flag's
 * whole difference. And reacquire with no hold time is refused at
 * create: its release is the only way back to searching. Sabotage: enter lost
 * instead of resetting -> phase 2 red; never release -> phase 2 red. */
/* The release clock across stretches with no data transitions
 * (async-dsss-receiver.md section 10). The clock reads the symbol lock (a
 * power-weighted cos 2 phi, a carrier-phase lock) and, without reacquire,
 * the Dll's code lock: neither depends on data transitions, so a run of
 * equal symbols cannot trip it. The flag that does depend on them --
 * RateSync's sync lock inside the demodulator, which reads no timing
 * information off a constant run -- is report-only here.
 *
 * Frames of 400 symbols whose first 300 are +1, so three quarters of the
 * stream after lock has no transition; reacquire on, and a hold time of
 * 200 symbols: longer than the symbol lock's own rise after tracking starts
 * (its run of blocks, checked below, during which the clock already counts),
 * and well inside the 300-symbol constant stretch, so a flag that fell there
 * would release the receiver. It must track to the end and never reach
 * searching or lost, and decode. The same run holds the detector choice:
 * the timing loop must stand still through the constant runs, which DTTL
 * does and Gardner does not.
 *
 * Its failing case: point the clock at the demodulator's sync lock
 * (dp_mpsk_receiver_get_sync_locked(s->rx)) and the receiver resets inside
 * the first constant stretch -> this goes red. */
static int
_test_release_clock_ignores_constant_runs (void)
{
  const size_t sf = 7, spc = 4;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29;
  const double tsym     = fs / sym_rate;
  const size_t te       = sf * spc;
  const size_t n_sym    = 2400;
  const double cn0      = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_windowed_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym,
                            te * 5 + 3, 11, 300, 400, &x, &n, &data);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, sym_rate, 200.0 / sym_rate, true);
  DP_REQUIRE (rx != NULL);
  DP_CHECK (rx->sym_up * rx->sym_blk < 200u);

  float _Complex *syms    = malloc (n * sizeof *syms);
  size_t          n_out   = 0;
  int             tracked = 0, released = 0, locked = 0;
  size_t          n_strobed = 0, n_still = 0;
  double          integ = 0.0;
  for (size_t pos = 0; pos < n; pos += te)
    {
      const size_t k   = n - pos < te ? n - pos : te;
      const size_t got = dp_async_dsss_receiver_steps (
          rx, x + pos, k, syms + n_out, n - n_out);
      n_out += got;
      /* The timing loop's integrator, read once a call after the symbol
         lock: a call that strobed a symbol and left it bit-for-bit
         unchanged had a timing error of exactly zero. */
      if (locked && rx->rx)
        {
          const double g = rx->rx->l.timing.lf.integ;
          if (got)
            {
              n_strobed++;
              n_still += g == integ;
            }
          integ = g;
        }
      else if (dp_async_dsss_receiver_get_symbol_locked (rx) && rx->rx)
        {
          locked = 1;
          integ  = rx->rx->l.timing.lf.integ;
        }
      const int st = dp_async_dsss_receiver_status (rx).state;
      if (st == DP_ASYNC_DSSS_RX_TRACKING)
        tracked = 1;
      else if (tracked
               && (st == DP_ASYNC_DSSS_RX_SEARCHING
                   || st == DP_ASYNC_DSSS_RX_LOST))
        released = 1;
    }
  DP_CHECK (tracked == 1);
  DP_CHECK (released == 0);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (n_out > n_sym / 2);
  DP_CHECK (dp_dsss_sync_ber (syms, n_out, data, n_sym + 4) < 0.05);
  /* The demodulator times on DTTL: its error is exactly zero on equal
     decisions, so the timing loop holds still across a constant run.
     Gardner's error is noise there, never exactly zero. Measured on this
     capture: 1076 of 2313 strobed calls left the integrator unchanged under
     DTTL, and 0 of 2313 under Gardner. A quarter is far from both. */
  DP_CHECK (n_strobed > n_sym / 2);
  DP_CHECK (4 * n_still >= n_strobed);

  free (syms);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_reacquire_after_switch_off (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;
  const double confirm_s   = 0.02;                /* 80 000 samples at fs */
  const size_t tail_n      = (size_t)(0.25 * fs); /* 0.25 s of "off"  */
  const size_t chunk       = 1024;

  /* Refused: a release that never fires would never search again -- at
     zero, and at a hold time under one input sample (1e-9 s), which is
     the disabled clock. One sample is the smallest accepted. */
  DP_CHECK (_searching_rx (cn0, sym_rate, 0.0, true) == NULL);
  DP_CHECK (_searching_rx (cn0, sym_rate, 1e-9, true) == NULL);
  {
    dp_async_dsss_receiver_state_t *one_sample
        = _searching_rx (cn0, sym_rate, 1.0 / fs, true);
    DP_CHECK (one_sample != NULL);
    if (one_sample)
      dp_async_dsss_receiver_destroy (one_sample);
  }

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);
  float _Complex *off = _noise_tail (tail_n, fs, cn0, 99);

  for (int reacquire = 1; reacquire >= 0; reacquire--)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx (cn0, sym_rate, confirm_s, reacquire != 0);
      DP_CHECK (rx != NULL);
      if (!rx)
        continue;

      /* Phase 1: the signal. */
      float _Complex *syms;
      size_t          n_syms = _stream (rx, x, n, te, &syms);
      free (syms);
      DP_CHECK (n_syms > 20);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
      DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);

      /* Phase 2: the emitter off. Watch every chunk: with reacquire the
       * state must reach searching and never read lost; without it, lost. */
      int             searched = 0, lost = 0, dropped = 0;
      size_t          fed_at_release = 0, first_drop = 0;
      float _Complex *junk = malloc (chunk * 8 * sizeof *junk);
      for (size_t pos = 0; pos < tail_n; pos += chunk)
        {
          size_t k = tail_n - pos < chunk ? tail_n - pos : chunk;
          (void)dp_async_dsss_receiver_steps (rx, off + pos, k, junk,
                                              chunk * 8);
          int st = dp_async_dsss_receiver_status (rx).state;
          lost |= st == DP_ASYNC_DSSS_RX_LOST;
          /* The chunk symbol lock first reads down after: the release
             clock counts code periods, from the one that dropped it. */
          if (!dropped && st == DP_ASYNC_DSSS_RX_TRACKING
              && !dp_async_dsss_receiver_get_symbol_locked (rx))
            {
              dropped    = 1;
              first_drop = pos;
            }
          if (!searched && st == DP_ASYNC_DSSS_RX_SEARCHING)
            fed_at_release = pos + k;
          searched |= st == DP_ASYNC_DSSS_RX_SEARCHING;
        }
      free (junk);
      if (reacquire)
        {
          /* It reached searching and never read lost. Where it is at the
           * tail's end is not the claim: at this fixture's pfa the search
           * may take a noise hit, refine, track and release again. */
          DP_CHECK (lost == 0);
          DP_CHECK (searched == 1);
          /* On time, to the call: from the start of the chunk symbol
           * lock first read down after, the release lands past
           * fade_hold_s and within one more call of it -- the clock
           * counts code periods, the flag is read once a call. Neither
           * early nor late. */
          DP_CHECK (rx->fade_hold_samples
                    == (uint64_t)llround (confirm_s * fs));
          DP_CHECK (dropped == 1);
          DP_CHECK (fed_at_release - first_drop > rx->fade_hold_samples);
          DP_CHECK (fed_at_release - first_drop
                    <= rx->fade_hold_samples + chunk);

          /* Phase 3: the signal back -- found again, with no reset(). */
          n_syms = _stream (rx, x, n, te, &syms);
          DP_CHECK (n_syms > 20);
          DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
          DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
          double ber = dp_dsss_sync_ber (syms, n_syms, data, n_sym + 4);
          DP_CHECK (ber < 0.05);
          free (syms);
        }
      else
        {
          DP_CHECK (lost == 1); /* the release rule as it always was */

          /* Its lost blob: a reacquire receiver cannot be lost, so it
           * refuses the blob; a plain one, the control, takes it. */
          size_t cb   = dp_async_dsss_receiver_state_bytes (rx);
          void  *blob = malloc (cb);
          dp_async_dsss_receiver_get_state (rx, blob);
          dp_async_dsss_receiver_state_t *re
              = _searching_rx (cn0, sym_rate, confirm_s, true);
          dp_async_dsss_receiver_state_t *plain
              = _searching_rx (cn0, sym_rate, confirm_s, false);
          DP_CHECK (re != NULL && plain != NULL);
          if (re && plain)
            {
              DP_CHECK (dp_async_dsss_receiver_set_state (re, blob)
                        == DP_ERR_INVALID);
              DP_CHECK (dp_async_dsss_receiver_status (re).state
                        == DP_ASYNC_DSSS_RX_SEARCHING);
              DP_CHECK (dp_async_dsss_receiver_set_state (plain, blob)
                        == DP_OK);
              DP_CHECK (dp_async_dsss_receiver_get_lost (plain) == 1);
            }
          if (re)
            dp_async_dsss_receiver_destroy (re);
          if (plain)
            dp_async_dsss_receiver_destroy (plain);
          free (blob);
        }
      dp_async_dsss_receiver_destroy (rx);
    }
  free (off);
  free (x);
  free (data);
  return 0;
}

/* reacquire's trigger is symbol lock ALONE: a 20 kHz carrier step breaks
 * the carrier loop -- symbol lock drops and stays down -- while the
 * carrier-blind Dll keeps code lock up the whole time. That is the case
 * the two rules decide differently. With reacquire the receiver releases
 * and returns to searching though code lock is still up; without it the
 * both-flags rule never fires, and the receiver goes on tracking. Measured
 * at this fixture: code held throughout, symbol lock down for ~0.138 s
 * unbroken, past the 0.02 s interval (16 kHz re-locks the loop and 28 kHz
 * also loses code lock, so 20 kHz sits mid-band). Sabotage: give reacquire
 * the both-flags test -> its row red. */
/* The fine hand-over's design (dp_async_dsss_receiver_fine_design()).
 * The numbers: at the 415.1-B-1 floor (Gold-1023's 544 of 1,023 boundaries
 * changing sign, 3,000 symbols a second, refine_segments 10, e 3,000 Hz,
 * eps 0.25, blocks of 5.33 ms, pfa 1e-3) K is 5 and the dwell is 40 blocks
 * at 2.2 GHz and 43 at 2.8 at p_ho 0.99, 30 / 33 at 0.9 and 49 / 52 at
 * 0.999, and at R_env, 11 Hz/s, 41 and 44 with no rate search. The
 * measurement: at a design whose sums carry no symbol edge, a Monte Carlo
 * through PolynomialPhaseEstimator itself, 400 draws of n_s sums z = sqrt(g)
 * e^{j 2 pi f k} + n (n unit complex Gaussian), squared: a draw fails if the
 * check refuses (snr_db under thr_db) or the peak is more than a bin from 2f.
 * The failures stay under (1 - p_ho) plus 3 sigma. M other than 2, and an e no
 * divisor covers, are refused. Sabotage: the window's beta at the
 * filter-design 50 dB (4.55) in place of the estimator's (6.85) -> red on the
 * numbers; the noise counted as one cell a sum (doppler#3293's defect) ->
 * short at R_env, red; the rate axis never turned on -> the 400 Hz/s rows
 * red. */
static int
_test_fine_design (void)
{
  const double fcs[2] = { 2.2e9, 2.8e9 }, ph[3] = { 0.9, 0.99, 0.999 };
  const size_t want[2][3]  = { { 30, 40, 49 }, { 33, 43, 52 } };
  const size_t want_env[2] = { 41, 44 };
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  for (int f = 0; f < 2; f++)
    for (int i = 0; i < 3; i++)
      {
        dp_async_dsss_receiver_fine_t o;
        DP_CHECK (dp_async_dsss_receiver_fine_design (
                      cn0, fcs[f] * 31.0 / 21216.0, 1023, 544.0 / 1023.0,
                      3000.0, 2, 10, 3000.0, 0.0, 0.25, 64.0 / 12000.0, 1e-3,
                      ph[i], 400, &o)
                  == DP_OK);
        printf ("  fine design: %.1f GHz p_ho %.3f: K %d, %zu blocks, n_s "
                "%zu, rho %.2f dB, P_w %.1e, P_miss %.1e, thr %.2f dB, sd "
                "%.3f Hz\n",
                fcs[f] / 1e9, ph[i], o.k, o.blocks, o.n_s,
                10.0 * log10 (o.rho), o.p_w, o.p_miss, o.thr_db, o.sd_hz);
        DP_CHECK (o.k == 5 && o.blocks == want[f][i]);
        DP_CHECK (o.max_rate == 0.0 && o.n_rate == 1);
        /* The numbers are the estimator's own answer at that length, not a
           model of it kept here (doppler#4098): its window changed alone
           moves both. The last period of sums may be missing. */
        const dp_ppe_performance_t e = dp_ppe_performance_design (
            o.n_s, o.gamma_sq, 0.0, 0.0, 1e-3, (size_t)o.k);
        DP_CHECK (o.p_w == e.p_wrong && o.p_miss == e.p_miss);
        DP_CHECK (o.rho == e.rho && o.thr_db == e.threshold_db);
      }
  /* The rate axis: the chirp at R_env (11 Hz/s) and at 400 Hz/s over the
     p_ho 0.99 dwell, printed with what the rule decides. The code error is
     the receiver's own, half a search sample: it is that near the edge. */
  const double eps = 0.5 * DP_CCSDS_415_SF / 2048.0;
  for (int f = 0; f < 2; f++)
    for (int ri = 0; ri < 2; ri++)
      {
        dp_async_dsss_receiver_fine_t o;
        const double                  rate = ri ? 400.0 : 11.0;
        DP_CHECK (dp_async_dsss_receiver_fine_design (
                      cn0, fcs[f] * 31.0 / 21216.0, 1023, 544.0 / 1023.0,
                      3000.0, 2, 10, 3000.0, rate, eps, 64.0 / 12000.0, 1e-3,
                      0.99, 400, &o)
                  == DP_OK);
        printf ("  fine design: %.1f GHz at %.0f Hz/s: chirp loss %.2f dB at "
                "max_rate 0; rate axis %s (%zu rows), %zu blocks, thr %.2f "
                "dB, P_w + P_miss %.6f\n",
                fcs[f] / 1e9, rate, o.chirp_loss_db,
                o.max_rate > 0.0 ? "on" : "off", o.n_rate, o.blocks, o.thr_db,
                o.p_w + o.p_miss);
        /* At R_env the axis stays off: 41 blocks at 2.2 GHz read 0.0083 of
           the 0.01 allowed, 44 at 2.8 GHz 0.0094. At 400 Hz/s the chirp
           costs 9 dB: the axis is on. */
        if (ri == 0)
          DP_CHECK (o.max_rate == 0.0 && o.n_rate == 1
                    && o.blocks == want_env[f]);
        else
          DP_CHECK (o.max_rate > 0.0 && o.n_rate > 1 && o.chirp_loss_db > 3.0);
      }
  /* The rate the carrier loop could not start without (doppler#4130), at the
     three levels where a design by the chirp's loss alone leaves it out: at
     400 Hz/s the loop has room for it, at a pass's own rate it has not.
     Sabotage: the design by the loss alone -> the last two red; the drift
     over the dwell, or the estimate's scatter, left out of the sum -> its
     value red. */
  static const struct
  {
    double fc, db, hz_s;
    int    on;
  } start[] = { { 2.8e9, 4.0, 400.0, 0 },
                { 2.2e9, 5.5, 1335.0, 1 },
                { 2.8e9, 5.75, 1700.0, 1 } };
  for (int i = 0; i < 3; i++)
    {
      dp_async_dsss_receiver_fine_t o;
      const double                  chip = start[i].fc * 31.0 / 21216.0;
      const double                  c = cn0 + start[i].db, T = 1023.0 / chip;
      DP_REQUIRE (dp_async_dsss_receiver_fine_design (
                      c, chip, 1023, 544.0 / 1023.0, 3000.0, 2, 10, 3000.0,
                      start[i].hz_s, eps, 64.0 / 12000.0, 1e-3, 0.99, 400, &o)
                  == DP_OK);
      printf ("  start without the rate, %.1f GHz, floor + %.2f dB, %.0f "
              "Hz/s: share %.3f, %zu blocks, %zu rates\n",
              start[i].fc / 1e9, start[i].db, start[i].hz_s, o.start_share,
              o.blocks, o.n_rate);
      DP_CHECK ((o.max_rate > 0.0) == start[i].on);
      const double off
          = 0.5 * start[i].hz_s * (double)o.blocks * 64.0 / 12000.0
            + 3.0 * o.sd_hz;
      const double want_share
          = start[i].on
                ? 0.0
                : dp_carrier_nda_start_share (
                      dp_async_dsss_receiver_carrier_bn (c, chip, 1023),
                      start[i].hz_s * T * T, off * T);
      DP_CHECK (fabs (o.start_share - want_share) < 1e-9 && want_share <= 1.0);
    }
  dp_async_dsss_receiver_fine_t o;
  DP_CHECK (dp_async_dsss_receiver_fine_design (
                38.77, 3.2e6, 1023, 0.5, 3000.0, 4, 10, 3000.0, 0.0, 0.25,
                64.0 / 12000.0, 1e-3, 0.99, 400, &o)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_fine_design (
                38.77, 3.2e6, 1023, 0.5, 3000.0, 2, 10, 1e6, 0.0, 0.25,
                64.0 / 12000.0, 1e-3, 0.99, 400, &o)
            == DP_ERR_INVALID);
  /* The Monte Carlo: no symbol edge (a symbol rate far under the sums'),
     so the model's sum is a tone in Gaussian noise. */
  const double chip = 2.2e9 * 31.0 / 21216.0, T = 1023.0 / chip;
  DP_REQUIRE (dp_async_dsss_receiver_fine_design (
                  38.77, chip, 1023, 544.0 / 1023.0, 1e-6, 2, 10, 3000.0, 0.0,
                  0.25, 64.0 / 12000.0, 1e-3, 0.99, 400, &o)
              == DP_OK);
  const size_t    n = o.n_s;
  dp_ppe_state_t *p = dp_ppe_create (n, 0.0);
  float _Complex *y = malloc (n * sizeof *y);
  DP_REQUIRE (p && y);
  const double f   = 0.7 * 3000.0 * T / (double)o.k; /* cycles a sum */
  const double amp = sqrt (o.g);
  uint32_t     st  = 3240u;
  int          bad = 0;
  const int    nd  = 400;
  for (int d = 0; d < nd; d++)
    {
      for (size_t k = 0; k < n; k++)
        {
          const double ph = 2.0 * M_PI * f * (double)k;
          const float _Complex z
              = (float _Complex) (amp * cos (ph) + I * amp * sin (ph))
                + dp_cgauss (&st);
          y[k] = z * z;
        }
      const dp_ppe_result_t r  = dp_ppe_estimate (p, y, n);
      double                df = r.freq_norm - 2.0 * f;
      df -= floor (df + 0.5);
      bad += r.snr_db < o.thr_db || fabs (df) * (double)n > 1.0;
    }
  const double fail = (double)bad / nd;
  printf ("  fine design, Monte Carlo: %zu blocks, %zu sums, %d of %d "
          "failed (designed %.1e)\n",
          o.blocks, n, bad, nd, o.p_w + o.p_miss);
  DP_CHECK (fail <= 0.01 + 3.0 * sqrt (0.01 * 0.99 / nd));
  free (y);
  dp_ppe_destroy (p);
  return 0;
}

/* One estimate's longest time at 20 ns a point, above what the header gives
   for an x86-64 core (DP_ASYNC_DSSS_RX_FINE_MAX_POINTS). */
static double
_fine_cost_s (size_t len, double max_rate)
{
  const double points = dp_ppe_cost (len, max_rate);
  return isnan (points) ? INFINITY : points * 20e-9;
}

/* The fine design does not depend on how the sample rate factors
 * (doppler#3785). At both 415.1-B-1 carriers, rates from 7 to 20 MSa/s build,
 * and each meets three bounds against the design with the fewest sums a
 * period that cover the seed's error (K_min, 4 here): K at most twice K_min,
 * the dwell at most half as long again, and one estimate inside one pool
 * group, 16 code periods, so a hand-over costs a push at most one group. At
 * 2.2 GHz 9.5 and 11.5 MSa/s have a prime number of samples a period (3,023
 * and 3,659), and 10 MSa/s has 2 x 37 x 43. The control: the same bounds
 * refuse a design at 37 sums a period, what 10 MSa/s used to get. */
static int
_fine_fits (const dp_async_dsss_receiver_fine_t *f, double cost, int k_min,
            size_t ref_blocks, double period_s)
{
  return f->k <= 2 * k_min && 2 * f->blocks <= 3 * ref_blocks
         && cost <= 16.0 * period_s;
}

static dp_async_dsss_receiver_state_t *
_fine_receiver (const uint8_t *code, double fc, double fs, double max_err_db,
                bool refine)
{
  return dp_async_dsss_receiver_create (
      code, 1023, dp_ccsds_415_chip_rate (fc), DP_CCSDS_415_SYM_TEST, fs, 2,
      dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST),
      1e-3, 0.9, DP_CCSDS_415_SPAN_HZ, 4, 8, 0, max_err_db, 4, 14.0, 64, 8,
      false, 100000, fc, 0.0, false, dp_ccsds_415_frame_default (),
      dp_s415_r_env (), refine, -1, 0, 0.0);
}

static int
_test_fine_every_rate (void)
{
  const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const double mhz[] = {
    7.0,  8.0,  9.0,  10.0, 10.5, 11.0, 11.5, 12.0,
    12.5, 13.0, 14.0, 16.0, 18.0, 20.0, 9.5
  }; /* last: it once asked for 6 GB */
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  for (int c = 0; c < 2; c++)
    {
      const double chip = dp_ccsds_415_chip_rate (fcs[c]), T = 1023.0 / chip;
      int          k_min = 1;
      while (!((double)k_min / (4.0 * T) > 3000.0))
        k_min++;
      dp_async_dsss_receiver_fine_t ref, bad;
      DP_REQUIRE (dp_async_dsss_receiver_fine_design (
                      cn0, chip, 1023, 544.0 / 1023.0, DP_CCSDS_415_SYM_TEST,
                      2, (size_t)k_min, 3000.0, dp_s415_r_env (), 0.25,
                      64.0 / 12000.0, 1e-3, 0.99, 100000, &ref)
                  == DP_OK);
      for (size_t i = 0; i < sizeof mhz / sizeof *mhz; i++)
        {
          dp_async_dsss_receiver_state_t *rx
              = _fine_receiver (code, fcs[c], mhz[i] * 1e6, 0.5, true);
          DP_CHECK (rx != NULL);
          if (!rx)
            {
              printf ("  fine, %.1f GHz at %.1f MSa/s: refused\n",
                      fcs[c] / 1e9, mhz[i]);
              continue;
            }
          DP_CHECK (rx->fine_on);
          const double cost = _fine_cost_s (rx->fine_cap, rx->fine.max_rate);
          printf ("  fine, %.1f GHz at %.1f MSa/s: %zu samples a period, "
                  "%zu partials, K %d, %zu blocks, %zu rows, %.2f ms an "
                  "estimate\n",
                  fcs[c] / 1e9, mhz[i], rx->tsamps, rx->refine_segments,
                  rx->fine.k, rx->fine.blocks, rx->fine.n_rate, cost * 1e3);
          DP_CHECK (_fine_fits (&rx->fine, cost, k_min, ref.blocks, T));
          dp_async_dsss_receiver_destroy (rx);
        }
      /* 37 sums a period, no rate to search: within the design's limit,
         so it is built, and past these bounds. */
      DP_REQUIRE (dp_async_dsss_receiver_fine_design (
                      cn0, chip, 1023, 544.0 / 1023.0, DP_CCSDS_415_SYM_TEST,
                      2, 37, 3000.0, 0.0, 0.25, 64.0 / 12000.0, 1e-3, 0.99,
                      100000, &bad)
                  == DP_OK);
      DP_CHECK (bad.k == 37
                && !_fine_fits (&bad, _fine_cost_s (bad.n_s, 0.0), k_min,
                                ref.blocks, T));
    }
  return 0;
}

/* A design whose estimate is past DP_ASYNC_DSSS_RX_FINE_MAX_POINTS is refused,
 * by count: too_costly says so, and nothing the size of the estimate is asked
 * for (a prime 3,023 partials asked for 6 GB, doppler#3785). Every other
 * refusal leaves too_costly 0. create() refuses with it, unless refine is
 * false and no estimate will run: 0.0451 dB asks for 97 partials, prime, at a
 * prime 3,023 samples a period. The 47-partial design is the one that meets
 * its probability, at a dwell past the limit. Sabotage: adr_fine_affordable()
 * always 1 -> the 97-partial design is accepted, red (run it under a memory
 * limit); the check of the dwell found dropped -> the 47-partial design is
 * accepted.
 *
 * v0.94.0 counted the estimator's grid against 10^8 points, and no design it
 * accepted is refused: the cost is never over twice the grid
 * (test_ppe_core.c), and the limit is twice that one. The 11-partial design
 * at 1,000 Hz/s is one of those, at 1.17 x 10^8 points. Sabotage: the limit
 * back at 10^8 -> both are red.
 *
 * The two ends of one block. A block of 10^6 s is past the limit by itself
 * and is refused before its window is allocated (sabotage: the check of one
 * block dropped -> 60 GB asked for). A block of one period at one sum a
 * period holds fewer sums than an estimate needs: too short, not too costly,
 * so the search goes on to the dwell that does (sabotage: a length with no
 * grid counted as past the limit -> refused as too costly). */
static int
_test_fine_too_costly (void)
{
  const double chip = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO);
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  /* The last two have no rate to search, and once took minutes to refuse. */
  const struct
  {
    size_t segs;
    double hz_s;
    int    rc, too_costly;
  } rows[] = { { 10, dp_s415_r_env (), DP_OK, 0 },
               { 3, dp_s415_r_env (), DP_ERR_INVALID, 0 },
               { 47, dp_s415_r_env (), DP_ERR_INVALID, 1 },
               { 97, dp_s415_r_env (), DP_ERR_INVALID, 1 },
               { 3023, dp_s415_r_env (), DP_ERR_INVALID, 1 },
               { 11, 1000.0, DP_OK, 0 },
               { 17, 400.0, DP_OK, 0 },
               { 23, 400.0, DP_ERR_INVALID, 1 },
               { 1009, 0.0, DP_ERR_INVALID, 1 },
               { 3023, 0.0, DP_ERR_INVALID, 1 } };
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      dp_async_dsss_receiver_fine_t o = { .too_costly = 0 };
      DP_CHECK (dp_async_dsss_receiver_fine_design (
                    cn0, chip, 1023, 544.0 / 1023.0, DP_CCSDS_415_SYM_TEST, 2,
                    rows[i].segs, 3000.0, rows[i].hz_s, 0.25, 64.0 / 12000.0,
                    1e-3, 0.99, 100000, &o)
                == rows[i].rc);
      DP_CHECK (o.too_costly == rows[i].too_costly);
    }
  DP_CHECK (DP_ASYNC_DSSS_RX_FINE_MAX_POINTS >= 2u * 100000000u);
  dp_async_dsss_receiver_fine_t e = { .too_costly = 0 };
  DP_CHECK (dp_async_dsss_receiver_fine_design (
                cn0, chip, 1023, 544.0 / 1023.0, DP_CCSDS_415_SYM_TEST, 2, 10,
                3000.0, 0.0, 0.25, 1e6, 1e-3, 0.99, 100000, &e)
            == DP_ERR_INVALID);
  DP_CHECK (e.too_costly == 1);
  const double T1 = 1023.0 / 2e5; /* 5.1 ms: 1/(4 T1) is 48.9 Hz */
  DP_CHECK (dp_async_dsss_receiver_fine_design (45.0, 2e5, 1023, 0.25, 50.0, 2,
                                                10, 10.0, 0.0, 0.0, T1, 1e-3,
                                                0.99, 100000, &e)
            == DP_OK);
  DP_CHECK (e.too_costly == 0 && e.k == 1 && e.blocks >= 4
            && e.n_s == e.blocks);
  /* A start the loop cannot make is no design. At 17 dB and 8,000 Hz/s, in
     blocks of one period, 13 blocks meet the detection with no rate searched,
     and the loop's start budget is spent several times over; the rate search
     needs 14. Sabotage: refused only where neither dwell is found -> the 13
     are taken, red. */
  for (size_t most = 13; most <= 14; most++)
    {
      dp_async_dsss_receiver_fine_t o = { .too_costly = 0 };
      DP_CHECK (dp_async_dsss_receiver_fine_design (
                    dp_ccsds_415_cn0 (17.0, DP_CCSDS_415_SYM_TEST), chip, 1023,
                    544.0 / 1023.0, DP_CCSDS_415_SYM_TEST, 2, 10, 3000.0,
                    8000.0, 0.25, 1023.0 / chip, 1e-3, 0.99, most, &o)
                == (most == 13 ? DP_ERR_INVALID : DP_OK));
      if (most == 14)
        DP_CHECK (o.blocks == 14 && o.n_rate > 1);
    }
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  DP_CHECK (_fine_receiver (code, DP_CCSDS_415_FC_LO, 9.5e6, 0.0451, true)
            == NULL);
  dp_async_dsss_receiver_state_t *rx
      = _fine_receiver (code, DP_CCSDS_415_FC_LO, 9.5e6, 0.0451, false);
  DP_CHECK (rx != NULL);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* A dwell too short for the check to have a threshold at the pfa is passed
 * over, not taken with none: at a pfa of 0.9 the estimator refuses one of 16
 * sums. A block of 4 sums on a signal strong enough for any length, so the
 * threshold alone decides, and the dwell is the first with one. Sabotage:
 * the refusal ignored -> a NaN threshold, red. */
static int
_test_fine_design_has_a_threshold (void)
{
  const double T = 1023.0 / 1e6;
  for (size_t b = 1; b <= 16; b *= 2)
    {
      dp_async_dsss_receiver_fine_t o;
      DP_CHECK (dp_async_dsss_receiver_fine_design (
                    70.0, 1e6, 1023, 0.0, 100.0, 2, 1, 1.0, 0.0, 0.0,
                    (double)(4 * b) * T, 0.9, 0.99, 1000, &o)
                == DP_OK);
      DP_CHECK (isfinite (o.thr_db) && o.n_s >= 20);
      if (4 * b <= 16)
        DP_REQUIRE_MSG (isnan (dp_ppe_noise_design (4 * b, 0.0, 0.9, NULL)),
                        "the first length tried has no threshold");
    }
  return 0;
}

/* The share of nd dwells of n squared sums a design's check refuses, or whose
   peak is more than a bin off: async BPSK at o's sum SNR and q symbols a sum,
   or a plain tone at q 0, every dwell at its own symbol phase, data, carrier
   and noise. */
static double
_fine_short_fail (const dp_async_dsss_receiver_fine_t *o, double q, size_t n,
                  int nd, uint32_t seed)
{
  dp_ppe_state_t *p = dp_ppe_create (n, o->max_rate);
  float _Complex *y = malloc (n * sizeof *y);
  if (!p || !y)
    {
      free (y);
      dp_ppe_destroy (p);
      return NAN;
    }
  const double thr = dp_ppe_noise_threshold_db (p, n, 1e-3);
  uint32_t     st  = seed;
  int          bad = 0;
  for (int d = 0; d < nd; d++)
    {
      const double f  = 0.4 * (dp_uni (&st) - 0.5); /* cycles a sum */
      const double p0 = dp_uni (&st);
      const double u  = dp_uni (&st);
      double       to = q > 0.0 ? u / q : INFINITY; /* to the next edge */
      double       a  = 1.0;
      for (size_t i = 0; i < n; i++)
        {
          double m = 0.0, left = 1.0;
          while (to < left)
            {
              m += a * to;
              left -= to;
              to = 1.0 / q;
              a  = (double)dp_bit (&st);
            }
          m += a * left;
          to -= left;
          const double ph = 2.0 * M_PI * (p0 + f * (double)i);
          const float _Complex z
              = (float _Complex) (sqrt (o->g) * m * (cos (ph) + I * sin (ph)))
                + dp_cgauss (&st);
          y[i] = z * z;
        }
      const dp_ppe_result_t r  = dp_ppe_estimate (p, y, n);
      double                df = r.freq_norm - 2.0 * f;
      df -= floor (df + 0.5);
      bad += r.snr_db < thr || fabs (df) * (double)n > 1.0;
    }
  free (y);
  dp_ppe_destroy (p);
  return (double)bad / nd;
}

/* The least dwell of the formula this design replaced: the check's miss at
   the noise's own level, 1 - Q1, with neither the tone's lift of that level
   nor its scatter. */
static size_t
_fine_unlifted_sums (const dp_async_dsss_receiver_fine_t *o)
{
  for (size_t n = 6; n < 100000; n++)
    {
      double t = 0.0, sw = 0.0, sw2 = 0.0;
      if (isnan (dp_ppe_noise_design (n, o->max_rate, 1e-3, &t)))
        continue;
      float *w = malloc (n * sizeof *w);
      if (!w)
        return 0;
      dp_kaiser_window (w, n, (float)dp_kaiser_beta_for_sidelobe (50.0));
      for (size_t i = 0; i < n; i++)
        {
          sw += (double)w[i];
          sw2 += (double)w[i] * (double)w[i];
        }
      free (w);
      if (1.0
              - dp_marcum_q (1, sqrt (2.0 * sw * sw / sw2 * o->gamma_sq),
                             sqrt (2.0 * t))
          <= 0.01)
        return n;
    }
  return 0;
}

/* A strong signal's short dwell keeps p_ho (doppler#4006). The check divides
 * the peak by the mean of the whole spectrum, which the tone's own lobe
 * raises: over few sums that, and not the noise, is what refuses it. The
 * first row is a plain tone, no data at all; the rest are asynchronous BPSK.
 * Each dwell is measured a code period of sums short, the fewest the receiver
 * can have. Control: the dwell the formula without the lift and scatter would
 * take fails the same bound, on the tone too. Sabotage: the lift and scatter
 * left out of the design -> red on the same rows. */
static int
_test_fine_short_dwells (void)
{
  const double T = 1023.0 / 3.069e6, block = 0.25 / 2700.0;
  const int    nd    = 4000;
  const double bound = 0.01 + 3.0 * sqrt (0.01 * 0.99 / nd);
  const struct
  {
    double cn0, sym;
    int    control;
  } rows[] = { { 55.6, 0.0, 1 },
               { 70.0, 2700.0, 1 },
               { 60.0, 2700.0, 1 },
               { 50.0, 2700.0, 1 },
               { 45.0, 2700.0, 0 } };
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      dp_async_dsss_receiver_fine_t o;
      DP_REQUIRE (dp_async_dsss_receiver_fine_design (
                      rows[i].cn0, 3.069e6, 1023, 0.5,
                      rows[i].sym > 0.0 ? rows[i].sym : 1e-6, 2, 10, 1000.0,
                      0.0, 0.25, block, 1e-3, 0.99, 100000, &o)
                  == DP_OK);
      const double   q    = T * rows[i].sym / o.k;
      const size_t   n    = o.n_s - (size_t)o.k;
      const size_t   old  = _fine_unlifted_sums (&o);
      const uint32_t seed = 4006u + 100u * (uint32_t)i;
      DP_REQUIRE (old >= 4);
      const double fail = _fine_short_fail (&o, q, n, nd, seed);
      const double was  = _fine_short_fail (&o, q, old, nd, seed + 50u);
      printf ("  fine design, short: %s at %.1f dB-Hz, gamma_sq %.2f: %zu "
              "sums, %.4f refused over %zu (designed %.4f); without the "
              "lift %zu sums, %.4f refused\n",
              rows[i].sym > 0.0 ? "BPSK" : "tone", rows[i].cn0, o.gamma_sq,
              o.n_s, fail, n, o.p_w + o.p_miss, old, was);
      DP_CHECK (fail <= bound);
      if (rows[i].control)
        DP_CHECK (was > bound);
    }
  return 0;
}

/* The same through the receiver: the shortest refine block, one sample at
 * four a symbol, on a 70 dB-Hz signal seeded 300 Hz off. Every stream of 60
 * is handed over but the 1% the design allows (3 of 60 is 1 in 400 by
 * chance). Sabotage: the lift and scatter left out of the design -> all 60
 * refused. */
static int
_test_fine_short_dwell_hands_over (void)
{
  const double chip = 3.069e6, fs = 2.0 * chip, sym = 2700.0;
  uint8_t      code[1023];
  dp_dsss_gold_1023 (code);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, 1023, chip, sym, fs, 2, 70.0, 1e-3, 0.9, 500.0, 4, 8, 0, 0.5, 4,
      14.0, 1, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true, -1, 0, 0.0);
  DP_REQUIRE (rx != NULL && rx->fine_on);
  const size_t    te   = 2046;
  const size_t    cap  = dp_async_dsss_receiver_steps_max_out (rx, te);
  float _Complex *out  = malloc ((cap + 1) * sizeof *out);
  int             lost = 0;
  DP_REQUIRE (out);
  for (uint32_t s = 0; s < 60; s++)
    {
      float _Complex *x;
      double         *data;
      size_t          n;
      dp_dsss_capture (code, 1023, 2, fs, fs / sym, 300.0, 70.0, 60, 0,
                       4006u + s, &x, &n, &data);
      dp_async_dsss_receiver_reset (rx);
      DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 70.0) == DP_OK);
      for (size_t i = 0; i + te <= n && rx->state == DP_ASYNC_DSSS_RX_REFINING;
           i += te)
        (void)dp_async_dsss_receiver_steps (rx, x + i, te, out, cap);
      lost += rx->state != DP_ASYNC_DSSS_RX_TRACKING;
      free (x);
      free (data);
    }
  printf ("  fine hand-over, shortest block at 70 dB-Hz: %d of 60 refused, "
          "%zu sums designed\n",
          lost, rx->fine.n_s);
  DP_CHECK (lost <= 3);
  free (out);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* A long design's answer, and what a refusal costs (doppler#3997). The
 * design settles most lengths from a short stand-in for their window, and the
 * answers are the full windows': each row's dwell was read from this design
 * with ADR_FINE_PROXY_N past every length, so that it built every window, over
 * the stand-in's length in most of them, with the rate off, on, and off under
 * a chirp. The two last are refused.
 *
 * The refusal's cost is counted in windows, so a slow machine or an
 * instrumented build does not move it: the last row's processor time over
 * that of one Kaiser window at the longest length it tries. It reads about 12
 * here, and about 170 when every length builds its own. Sabotage: the
 * stand-in never asked -> the cost, red; the stand-in's chirp loss left out,
 * or its answer 0.5 dB off -> the rows, red. */
static int
_test_fine_long_designs (void)
{
  const struct
  {
    double cn0, chip, e_hz, hz_s;
    size_t segs;
    int    rc, k;
    size_t blocks, n_rate;
  } rows[] = {
    { 38.77, 4.0913e6, 3000.0, 11.0, 10, DP_OK, 5, 50, 7 },
    { 36.5, 5e6, 3000.0, 0.5, 4, DP_OK, 4, 130, 1 },
    { 45.0, 3.2146e6, 60000.0, 11.0, 109, DP_OK, 109, 42, 5 },
    { 45.0, 5e6, 3000.0, 11.0, 218, DP_OK, 109, 54, 9 },
    { 38.77, 5e6, 3000.0, 100.0, 15, DP_OK, 3, 49, 55 },
    { 45.0, 4.0913e6, 60000.0, 100.0, 109, DP_OK, 109, 53, 65 },
    { 34.0, 5e6, 3000.0, 0.5, 10, DP_OK, 5, 481, 27 },
    { 40.0, 5e6, 3000.0, 5000.0, 10, DP_OK, 5, 41, 1911 },
    { 36.5, 4.0913e6, 3000.0, 0.0, 15, DP_OK, 5, 131, 1 },
    { 25.0, 3.2146e6, 300.0, 0.0, 4, DP_OK, 1, 7262, 1 },
    { 38.77, 3.2146e6, 3000.0, 11.0, 109, DP_ERR_INVALID, 0, 0, 0 },
    { 38.77, 3.2146e6, 3000.0, 11.0, 218, DP_ERR_INVALID, 0, 0, 0 },
  };
  const size_t n_rows = sizeof rows / sizeof *rows;
  double       cost   = 0.0;
  for (size_t i = 0; i < n_rows; i++)
    {
      dp_async_dsss_receiver_fine_t o  = { .too_costly = 0 };
      const clock_t                 t0 = clock ();
      const int                     rc = dp_async_dsss_receiver_fine_design (
          rows[i].cn0, rows[i].chip, 1023, 0.95, 3000.0, 2, rows[i].segs,
          rows[i].e_hz, rows[i].hz_s, 0.25, 0.00533, 1e-3, 0.99, 100000, &o);
      cost = (double)(clock () - t0);
      DP_CHECK (rc == rows[i].rc && o.too_costly == (rc != DP_OK));
      if (rc == DP_OK)
        {
          printf ("  fine design, long: %.2f dB-Hz, %.4f Mcps, %.1f Hz/s: "
                  "K %d, %zu blocks, %zu rows\n",
                  rows[i].cn0, rows[i].chip / 1e6, rows[i].hz_s, o.k, o.blocks,
                  o.n_rate);
          DP_CHECK (o.k == rows[i].k && o.blocks == rows[i].blocks
                    && o.n_rate == rows[i].n_rate);
        }
    }
  /* The longest length the last row tries: 512 blocks of 109 sums a
     period. */
  const size_t n = (size_t)(109.0 * 512.0 * 0.00533 * 3.2146e6 / 1023.0);
  float       *w = malloc (n * sizeof *w);
  DP_REQUIRE (w);
  clock_t one = 0;
  for (int i = 0; i < 5; i++)
    {
      const clock_t t0 = clock ();
      dp_kaiser_window (w, n, 6.85f);
      one += clock () - t0;
    }
  free (w);
  DP_REQUIRE (one > 0);
  const double windows = cost / ((double)one / 5.0);
  printf ("  fine design: a refusal costs %.1f windows of %zu points\n",
          windows, n);
  DP_CHECK_MSG (windows < 60.0, "a design is refused for its cost without "
                                "building a window at every length");
  return 0;
}

/* The fine hand-over at work. Gold-1023 at 3.2 Mcps, 3 samples a chip,
 * 3,000 symbols a second, 50 dB-Hz, the carrier 500 Hz off, the refine
 * seeded at 1,700 Hz: a seed error of 1,200 Hz, past a whole-period sum's
 * unambiguous 1/(4T) (781 Hz), inside K's range (K 5 here, 3,910 Hz). The
 * hand-over is the fine estimate's (ho_src 3) and, on this one draw, within
 * three of the fine design's own sd of the truth (fine.sd_hz: 7.26 Hz here,
 * 0.58 Hz for the long-dwell fixture; 3 sd is 99.7% of a
 * Gaussian estimate, a coverage choice, and one draw cannot tell an sd of 5
 * from 15: the refine path's sizing has its own deterministic pin,
 * _test_refine_keeps_every_dump). The control: noise alone, seeded the same,
 * does not pass the estimate's check, so the seed is refused (doppler#3791):
 * searching, one refused hit, no source and no Doppler left to read. At
 * NO_FINE_* there is no fine hand-over, and the same noise still hands the
 * bare seed to tracking. Sabotage: the refusal dropped -> the noise tracks,
 * red; the refusal without its fine_on test -> the NO_FINE_* row is refused,
 * red; K forced to 1 (the dumps summed to the whole period) -> the estimate
 * lands one image off (about 1,563 Hz), red. The check's threshold is
 * PolynomialPhaseEstimator's, and test_ppe_core.c holds it. */
/* What _fine_run reads of the refine path while it refines (NULL: not
   read): the fine design's sd; whether the refine Dll's epoch boundary
   crossed a call's edge (its code phase ahead wrapping from the period's
   top half to its bottom half between two calls: a call that then holds two
   epoch ends); and, while the fine buffer is not full, the least and most
   of fine_n less fine.k sums for every whole period fed. */
typedef struct
{
  double sd_hz;
  int    crossed;
  long   k, lag_min, lag_max;
} fine_trace_t;

/* Returns 1 when the refine ended in tracking, -1 when it ended in a refused
   seed (searching, counted once), 0 for anything else. */
static int
_fine_run (int signal, int long_dwell, int fine, double *ho_hz, int *src,
           fine_trace_t *tr)
{
  const size_t sf = 1023, spc = 3;
  const double chip = 3.2e6, fs = chip * (double)spc, sym = 3000.0;
  const double cn0 = 50.0, truth = 500.0, seed_hz = 1700.0;
  /* Long: the receiver is built for a weaker signal than it is fed, so the
     fine dwell is long, and the stream is long enough to hold it. */
  const double design = long_dwell ? 41.0 : cn0;
  uint8_t      code[1023];
  dp_dsss_gold_1023 (code);
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (code, sf, spc, fs, fs / sym, truth, cn0,
                   long_dwell ? 9000 : 2400, 0, 77u, &x, &n, &data);
  if (!signal)
    {
      memset (x, 0, n * sizeof *x);
      dp_dsss_add_awgn (x, n, fs, cn0, 78u);
    }
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, sf, chip, sym, fs, 2, design, 1e-3, 0.9,
      fine ? 1500.0 : NO_FINE_GOLD_HZ, 4, 8, 0, fine ? 0.5 : NO_FINE_DB, 4,
      14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true, -1, 0,
      0.0);
  /* K is the geometry's: here refine_segments is 10 and K 5. */
  DP_REQUIRE (rx != NULL
              && (fine ? rx->fine_on && rx->fine.k > 1 : !rx->fine_on));
  /* For a trace the calls start one sample in, so the true epoch ends a
     third of a chip inside each call, and the seed is 0.3 chip short of the
     epoch: the loop pulls the boundary over the calls' edge. */
  const size_t skip = tr ? 1 : 0;
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, tr ? (double)sf - 0.3 : 0.0,
                                           seed_hz, design)
              == DP_OK);
  float _Complex *out   = malloc (n * sizeof *out);
  const size_t    te    = sf * spc;
  size_t          pos   = 0;
  double          ahead = NAN;
  if (tr)
    {
      tr->sd_hz   = rx->fine.sd_hz;
      tr->k       = rx->fine.k;
      tr->crossed = 0;
      tr->lag_min = LONG_MAX;
      tr->lag_max = LONG_MIN;
    }
  for (; pos + te <= n && rx->state == DP_ASYNC_DSSS_RX_REFINING; pos += te)
    {
      (void)dp_async_dsss_receiver_steps (rx, x + skip + pos, te, out, n);
      if (tr && rx->state == DP_ASYNC_DSSS_RX_REFINING && rx->refine_dll
          && rx->fine_n < rx->fine_cap)
        {
          const double a = dp_dll_get_code_phase_ahead (rx->refine_dll, 0);
          tr->crossed |= ahead > 0.5 * (double)sf && a < 0.5 * (double)sf;
          ahead = a;
          const long lag
              = (long)rx->fine_n - (long)rx->fine.k * (long)(pos / te);
          tr->lag_min = lag < tr->lag_min ? lag : tr->lag_min;
          tr->lag_max = lag > tr->lag_max ? lag : tr->lag_max;
        }
    }
  *src   = dp_async_dsss_receiver_get_handover_source (rx);
  *ho_hz = rx->doppler_hz_est;
  printf ("  fine hand-over, %s: ho_src %d, handed over at %.2f Hz (truth "
          "%.0f), fine %.2f Hz at snr_db %.1f over %zu sums, %llu periods\n",
          signal ? "signal" : "noise", *src, *ho_hz, truth,
          rx->fine_hz + seed_hz, rx->fine_snr_db, rx->fine_n,
          (unsigned long long)rx->refine_periods);
  const int end
      = rx->state == DP_ASYNC_DSSS_RX_TRACKING                             ? 1
        : rx->state == DP_ASYNC_DSSS_RX_SEARCHING && rx->refused_hits == 1 ? -1
                                                                           : 0;
  free (out);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return end;
}

/* The near-far levels the design page declares (async-dsss-receiver.md,
 * "The near-far limit"), computed from the code, never typed.
 *
 * Tracking, the full period: another emitter on the same Gold-1023 code
 * reaches the tracked one's correlator at its autocorrelation at their
 * offset, which takes three values, 63, -65 and -1 of 1023 (t(10) = 2^6 + 1
 * and its partners). The tolerance at each is -20 log10 (|R| / 1023):
 * 24.2, 23.9 and 60.2 dB: the two sidelobe values on 136 lags each, a
 * quarter of the 1022 between them, and -1 on the other 750.
 *
 * The fine hand-over, a K-th of a period: a partial correlation over N / K
 * chips is a sum of about N / K terms of random sign whatever the lag, so
 * its power over the partial peak's is about K / N: 10 log10 (K / N) =
 * -23.1 dB at K 5 and -20.1 dB at K 10 (N 1023). Computed: the mean over
 * every non-zero lag and every one of the K windows (boundaries at
 * round(j N / K)), each window's sum squared over its own length squared,
 * within 0.5 dB of the derivation at both K. The failing case: K 10's
 * computed level against K 5's derivation, 3 dB off, is refused. */
static double
_partial_leak_db (const uint8_t *code, size_t n, size_t k)
{
  double acc = 0.0;
  size_t cnt = 0;
  for (size_t d = 1; d < n; d++)
    for (size_t w = 0; w < k; w++)
      {
        const size_t a = (size_t)llround ((double)(w * n) / (double)k);
        const size_t b = (size_t)llround ((double)((w + 1) * n) / (double)k);
        long         r = 0;
        for (size_t i = a; i < b; i++)
          r += code[i] == code[(i + d) % n] ? 1 : -1;
        acc += ((double)r * (double)r) / ((double)(b - a) * (double)(b - a));
        cnt++;
      }
  return 10.0 * log10 (acc / (double)cnt);
}

static int
_test_near_far_levels (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const size_t n   = 1023;
  size_t       c63 = 0, c65 = 0, c1 = 0, other = 0;
  for (size_t d = 1; d < n; d++)
    {
      long r = 0;
      for (size_t i = 0; i < n; i++)
        r += code[i] == code[(i + d) % n] ? 1 : -1;
      c63 += r == 63;
      c65 += r == -65;
      c1 += r == -1;
      other += r != 63 && r != -65 && r != -1;
    }
  DP_CHECK_MSG (other == 0, "the full-period sidelobes take three values");
  const double t63 = -20.0 * log10 (63.0 / 1023.0),
               t65 = -20.0 * log10 (65.0 / 1023.0),
               t1  = -20.0 * log10 (1.0 / 1023.0);
  printf ("  near-far, tracking (full period): %.1f dB on %zu lags (+63), "
          "%.1f dB on %zu (-65), %.1f dB on %zu (-1) of %zu\n",
          t63, c63, t65, c65, t1, c1, n - 1);
  /* The page's shares: a quarter of the lags at the sidelobe level, three
     quarters at -1. */
  DP_CHECK (c63 == 136 && c65 == 136 && c1 == 750);
  double              leak[2];
  static const size_t ks[2] = { 5, 10 };
  for (int j = 0; j < 2; j++)
    {
      leak[j]            = _partial_leak_db (code, n, ks[j]);
      const double deriv = 10.0 * log10 ((double)ks[j] / (double)n);
      printf ("  near-far, hand-over (a %zu-th of a period): leak computed "
              "%.2f dB, derived 10 log10 (K / N) %.2f dB\n",
              ks[j], leak[j], deriv);
      DP_CHECK (fabs (leak[j] - deriv) < 0.5);
    }
  DP_CHECK_MSG (fabs (leak[1] - 10.0 * log10 (5.0 / (double)n)) >= 0.5,
                "control: K 10's level is not K 5's");
  return 0;
}

/* The carrier lock is sized or the receiver is refused (owner,
 * 2026-11-23: "no lock length reaches the detection probability means
 * raise"). At the 415.1-B-1 point the count is 34 at 2.2 GHz and 43 at 2.8
 * GHz at the floor and 4 segments, sized at the loop's delivered bandwidth
 * at its detector delay (DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY), read back through
 * the getter and the status record. Sabotage: the delay forced to 0 (the
 * rule's bandwidth) -> 33 at 2.2 GHz, red.
 * Falling C/N0 grows it until no count up to DP_CARRIER_NDA_BLOCK_MAX_LEN
 * reaches Pd DP_ASYNC_DSSS_RX_CAR_LOCK_PD: the edge is found through the
 * public count itself on the 7-chip fixture, create() refuses a design at
 * it, at once (before the search is sized), and one half-dB step above it
 * constructs at the model's count. The scan assumes the count is monotone
 * in C/N0. The edge is printed as the update SNR, C/N0 x T, either side.
 * The failing case is the fallback this replaced: a receiver built there
 * with the count 0 and carrier_nda's unsized EMA lock, which this reads
 * as non-NULL. */
/* The header's carrier design figures, each at the value it prints
   (#3267, R5, R8, R11):
   - DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ is 97.8 Hz at 5 Mcps over Gold-1023
     and bn 0.04 (R5);
   - at the 415.1-B-1 floor, the loop's noise bandwidth bn / T is 31.2 /
     29.8 Hz and its acquisition bound 15.6 / 14.9 Hz at 2.2 / 2.8 GHz,
     each to the header's 0.1 Hz (R8);
   - the carrier lock count is 712 at 30 dB-Hz at 2.8 GHz (R11);
   - the phase variance the lock is sized at: the rule's bandwidth alone
     gives 1/200 rad^2, and the delivered B_d at the detector delay is
     1.059 / 1.044 times the rule's at 2.2 / 2.8 GHz, read as the
     delivered variance over the rule's (R9).
   Sabotage: the bound's half (2 T) taken as T -> R5 and R8 red; the
   lock's Pd DP_ASYNC_DSSS_RX_CAR_LOCK_PD moved -> R11 red; the detector
   delay taken as 0 -> R9's ratio reads 1, red. */
static int
_test_carrier_design_figures (void)
{
  DP_CHECK_MSG (
      fabs (DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (0.04, 5.0e6, 1023) - 97.8)
          < 0.05,
      "the acquisition bound is 97.8 Hz at 5 Mcps, bn 0.04");
  const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const double floor_cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  for (int f = 0; f < 2; f++)
    {
      const double chip = dp_ccsds_415_chip_rate (fcs[f]);
      const double bn   = dp_async_dsss_receiver_carrier_bn (floor_cn0, chip,
                                                             DP_CCSDS_415_SF);
      const double t_code = (double)DP_CCSDS_415_SF / chip;
      const double bl     = bn / t_code;
      const double acq
          = DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (bn, chip, DP_CCSDS_415_SF);
      printf ("  carrier at the floor, %.1f GHz: B_L %.1f Hz, acquisition "
              "bound %.1f Hz\n",
              fcs[f] / 1e9, bl, acq);
      static const double bl_hz[2]  = { 31.2, 29.8 },
                          acq_hz[2] = { 15.6, 14.9 };
      DP_CHECK_MSG (fabs (bl - bl_hz[f]) < 0.05,
                    "the loop noise bandwidth is 31.2 / 29.8 Hz");
      DP_CHECK_MSG (fabs (acq - acq_hz[f]) < 0.05,
                    "the acquisition bound is 15.6 / 14.9 Hz");
      /* R9: the rule's variance B (1 + 1/(2 gamma)) / gamma, gamma the
         update SNR C/N0 T, and the delivered one over it. */
      static const double ratio[2] = { 1.059, 1.044 };
      const double        gamma    = pow (10.0, floor_cn0 / 10.0) * t_code;
      const double        v_rule   = bn * (1.0 + 1.0 / (2.0 * gamma)) / gamma;
      const double        v        = dp_async_dsss_receiver_carrier_phase_var (
          floor_cn0, chip, DP_CCSDS_415_SF, 4, 2);
      DP_CHECK_MSG (fabs (v_rule * 200.0 - 1.0) < 1e-3,
                    "the rule's bandwidth alone gives 1/200 rad^2");
      DP_CHECK_MSG (fabs (v / v_rule - ratio[f]) < 5e-4,
                    "the delivered B_d is 1.059 / 1.044 times the rule's");
      static const double ratio3[2] = { 1.045, 1.033 };
      const double        v3 = dp_async_dsss_receiver_carrier_phase_var (
          floor_cn0, chip, DP_CCSDS_415_SF, 4, 3);
      DP_CHECK_MSG (fabs (v3 / v_rule - ratio3[f]) < 5e-4,
                    "at third order it is 1.045 / 1.033 times");
    }
  DP_CHECK_MSG (dp_async_dsss_receiver_carrier_lock_n_noncoh (
                    30.0, dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI),
                    DP_CCSDS_415_SF, 4, 2)
                    == 712u,
                "the carrier lock count is 712 at 30 dB-Hz, 2.8 GHz");
  /* A strong signal alone would take 2 looks, whose threshold is 0.998. The
     count is the least whose threshold is no higher than the symbol
     lock's. */
  const int strong = (int)dp_async_dsss_receiver_carrier_lock_n_noncoh (
      70.0, dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI), DP_CCSDS_415_SF, 4,
      2);
  DP_CHECK (strong == 34);
  DP_CHECK (
      dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, strong)
          <= DP_ASYNC_DSSS_RX_LOCK_UP
      && dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, strong - 1)
             > DP_ASYNC_DSSS_RX_LOCK_UP);
  return 0;
}

/* Symbols the pre-despread carrier loop takes to come within 2 % of a phase
 * step for good, on a code-only signal with no noise. The step is small, so
 * the detector stays on its line; the run without it is taken off. @p scale
 * multiplies the loop's bandwidth. */
static double
_carrier_settles (const uint8_t *code, double fc, double scale)
{
  enum
  {
    AT  = 1500, /* periods before the step: the hand-over's own transient */
    N   = 3000,
    SPC = 2
  };
  const double step = 0.05;
  double      *e[2];
  double       sym = 0.0;
  for (int r = 0; r < 2; r++)
    {
      e[r] = dp_xcalloc (N, sizeof *e[r]);
      /* two samples a chip, which the generator can give */
      dp_async_dsss_receiver_state_t *rx
          = dp_s415_rx_at (code, fc, false, SPC * dp_ccsds_415_chip_rate (fc));
      DP_REQUIRE (rx != NULL && rx->spc == SPC);
      DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 60.0) == DP_OK);
      DP_REQUIRE (dp_carrier_nda_set_bn (&rx->car, scale * rx->bn_carrier)
                  == DP_OK);
      const double fs           = rx->chip_rate * (double)rx->spc;
      sym                       = (double)rx->tsamps / fs * rx->symbol_rate;
      dp_wfm_synth_state_t *syn = dp_dsss_cont_emitter (
          code, DP_CCSDS_415_SF, SPC, fs, 0.0, rx->chip_rate / rx->symbol_rate,
          1u, DP_WFM_DSSS_DATA_NONE, NULL, 0);
      DP_REQUIRE (syn != NULL);
      float _Complex *x = dp_xmalloc (rx->tsamps * sizeof *x);
      float _Complex out[64];
      for (int k = 0; k < N; k++)
        {
          dp_wfm_synth_steps (syn, x, rx->tsamps);
          if (r && k >= AT)
            for (size_t i = 0; i < rx->tsamps; i++)
              x[i] *= (float)cos (step) + (float)sin (step) * I;
          (void)dp_async_dsss_receiver_steps (rx, x, rx->tsamps, out, 64);
          e[r][k] = dp_async_dsss_receiver_get_car_last_error (rx);
        }
      free (x);
      dp_wfm_synth_destroy (syn);
      dp_async_dsss_receiver_destroy (rx);
    }
  double top  = 0.0;
  int    last = AT;
  for (int k = AT; k < N; k++)
    top = fmax (top, fabs (e[1][k] - e[0][k]));
  for (int k = AT; k < N; k++)
    if (fabs (e[1][k] - e[0][k]) > DP_LOOP_FILTER_SETTLE_EPS * top)
      last = k;
  free (e[0]);
  free (e[1]);
  DP_CHECK (last < N - 1);
  return (last + 1 - AT) * sym;
}

/* settle_time is the pre-despread carrier loop's settling, measured here on
 * the receiver, plus the timing loop's own figure; the demodulator's carrier
 * loop is off and adds nothing, and the AGC, a fraction of the slowest loop,
 * is where it was. The failing case is a carrier loop at half the bandwidth.
 * Sabotaged by returning the demodulator's figure alone, and by turning its
 * carrier loop back on at 0.01. */
static int
_test_settle_time_is_measured (void)
{
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (int f = 0; f < 2; f++)
    {
      dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fcs[f], false);
      DP_REQUIRE (rx != NULL);
      const double all    = dp_async_dsss_receiver_get_settle_time (rx);
      const double timing = dp_loop_filter_settle_time (
          DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
          DP_LOOP_FILTER_SETTLE_EPS);
      const double car  = all - timing;
      const double got  = _carrier_settles (code, fcs[f], 1.0);
      const double slow = _carrier_settles (code, fcs[f], 0.5);
      printf ("  settle time, %.1f GHz: %.0f symbols, the carrier's %.0f "
              "(measured %.0f, %.0f at half the bandwidth)\n",
              fcs[f] / 1e9, all, car, got, slow);
      DP_CHECK_MSG (fabs (car / got - 1.0) < 0.02,
                    "the carrier's part is what the loop takes");
      DP_CHECK_MSG (fabs (car / slow - 1.0) > 0.3,
                    "control: a loop half as wide takes longer");
      DP_CHECK_MSG (rx->rx->l.bn_carrier == 0.0,
                    "the demodulator's carrier loop is off");
      DP_CHECK_MSG (rx->rx->fe.c->rc->agc_bn_sym
                        == DP_MPSK_RX_AGC_BW_RATIO
                               * DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING,
                    "the AGC follows the timing loop, the slowest there is");
      dp_async_dsss_receiver_destroy (rx);
    }
  return 0;
}

static dp_async_dsss_receiver_state_t *_car_twin (double cn0);

/* A state saved by a release before the timing loop's change (v26, as
 * v0.92.0 wrote it) is refused with the receiver as it was. Its size and
 * every child's envelope still match, and its detector is the DTTL on both
 * rails, which the demodulator refuses only after the children ahead of it
 * are restored: the version refuses it before any of them. The blob is a
 * tracking receiver's; the target is a fresh one, so any child restored
 * shows. Sabotage: put the version back to 26 and the target's bytes
 * change. */
static int
_test_an_older_state_is_refused_whole (void)
{
  dp_async_dsss_receiver_state_t *a = _car_twin (70.0), *b = _car_twin (70.0);
  DP_REQUIRE (a && b);
  DP_REQUIRE (dp_async_dsss_receiver_seed (a, 1.25, 40.0, 70.0) == DP_OK);
  a->rx->l.timing.ted = DP_RATESYNC_TED_DTTL; /* what v26 ran at m = 2 */
  const size_t nb     = dp_async_dsss_receiver_state_bytes (a);
  DP_REQUIRE (nb == dp_async_dsss_receiver_state_bytes (b));
  unsigned char *old = malloc (nb), *was = malloc (nb), *now = malloc (nb);
  DP_REQUIRE (old && was && now);
  dp_async_dsss_receiver_get_state (a, old);
  ((dp_state_hdr_t *)old)->version = 26;
  dp_async_dsss_receiver_get_state (b, was);
  DP_REQUIRE (memcmp (old, was, nb) != 0);
  DP_CHECK (dp_async_dsss_receiver_set_state (b, old) == DP_ERR_INVALID);
  dp_async_dsss_receiver_get_state (b, now);
  DP_CHECK_MSG (memcmp (was, now, nb) == 0,
                "a refused older state changes nothing");
  free (old);
  free (was);
  free (now);
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  return 0;
}

/* Three designs whose locks have no length are refused, each for its own
 * reason. The refine's cap of one block leaves it no design; the 7-chip
 * fixture's search is cheap to size at the edge.
 *
 * - A receiver asked for a rate, whose refine then has no design, runs the
 *   second-order loop, and its locks are sized again for that: the one
 *   create() that sizes them twice. The angle that loop rests at is why.
 * - A pool's, at a rate its loop would hold with a fine estimate, is refused
 *   by the first sizing, for the same angle.
 * - A third-order receiver rests at no angle: no reason, its C/N0 is too low.
 *
 * Sabotage: the second sizing's answer ignored -> the build aborts, red; the
 * first one's reason dropped -> the pool's is NULL, red; the first one's
 * answer ignored at third order -> the last is refused for its rate, red. */
static int
_an_unsizable_lock_says_why (const uint8_t *code, double edge)
{
  dp_async_dsss_receiver_state_t *flat = NULL;
  double                          c    = edge;
  while (!flat && c < edge + 0.5)
    flat = dp_async_dsss_receiver_create (
        CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, c += 0.05, 1e-2, 0.9, 500.0, 4, 8,
        0, 0.5, 4, 14.0, 32, 8, false, 1, 0.0, 0.0, false, NULL, 0.0, true, -1,
        0, 0.0);
  DP_REQUIRE (flat != NULL && !flat->fine_on && flat->car_order == 2);
  dp_async_dsss_receiver_destroy (flat);
  const double top
      = dp_async_dsss_receiver_max_doppler_rate (c, 1.0e6, 7, false);
  printf ("  at %.2f dB-Hz the locks have a length at rest and none at "
          "%.2g Hz/s\n",
          c, 0.999 * top);
  for (int pooled = 0; pooled < 2; pooled++)
    {
      const char                     *why = NULL;
      dp_async_dsss_receiver_state_t *rx
          = (pooled ? dp__async_dsss_receiver_create_cold
                    : dp_async_dsss_receiver_create_why) (
              CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, c, 1e-2, 0.9, 500.0, 4, 8,
              0, 0.5, 4, 14.0, 32, 8, false, 1, 0.0, 0.0, false, NULL,
              (pooled ? 1.5 : 0.999) * top, true, -1, 0, 0.0, &why);
      DP_CHECK_MSG (rx == NULL && why && strstr (why, "have no length"),
                    "refused for the angle the loop rests at");
      dp_async_dsss_receiver_destroy (rx);
    }
  const char                     *why = "unset";
  dp_async_dsss_receiver_state_t *rx  = dp_async_dsss_receiver_create_why (
      code, 1023, 3.069e6, 2700.0, 6.138e6, 2, 3.0, 1e-3, 0.9, 5000.0, 4, 8, 0,
      0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (0.02, 2700.0), 100.0, true, -1, 0, 0.0, &why);
  DP_CHECK_MSG (rx == NULL && why && strstr (why, "cn0_dbhz is 3 dB-Hz"),
                "refused before its rate is asked");
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* Every rule of create() has a sentence of its own, which opens with the
   argument it is about and gives the value (#3275). One wrong value at a
   time in a design that is built without it. The Python face has the longer
   table, read from its stub: test_async_dsss_refusals.py. */
static int
_test_a_refusal_names_its_argument (void)
{
  enum
  {
    CHIP,
    SYM,
    FS,
    CN0,
    PFA,
    PD,
    SPAN,
    FC,
    HOLD,
    RATE,
    N_ARG
  };
  static const double good[N_ARG]
      = { 3.069e6, 2700.0, 6.138e6, 0.0, 1e-3, 0.9, 500.0, 0.0, 0.3, 0.0 };
  static const struct
  {
    int         arg;
    double      value;
    const char *opens;
  } rows[] = {
    { N_ARG, 0.0, NULL }, /* the good design itself */
    { CHIP, -1.0, "chip_rate is -1 " },
    { SYM, 0.0, "symbol_rate is 0 " },
    { SYM, 6000.0, "symbol_rate is 6000 " },
    { FS, 1.0, "sample_rate is 1 " },
    { CN0, 3.0, "cn0_dbhz is 3 " },
    { PFA, 1.0, "pfa is 1 " },
    { PD, 0.0, "pd is 0 " },
    { SPAN, -1.0, "doppler_uncertainty must be finite and >= 0, not -1 " },
    { FC, 1.0, "carrier_freq_hz is 1 " },
    { HOLD, -1.0, "fade_hold_s is -1 " },
    { HOLD, 0.0, "fade_hold_s is 0 " },
    { RATE, -1.0, "doppler_rate must be finite and >= 0, not -1 " },
  };
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    {
      double v[N_ARG];
      memcpy (v, good, sizeof v);
      if (rows[i].arg < N_ARG)
        v[rows[i].arg] = rows[i].value;
      const char                     *why = NULL;
      dp_async_dsss_receiver_state_t *rx  = dp_async_dsss_receiver_create_why (
          code, sizeof code, v[CHIP], v[SYM], v[FS], 2, v[CN0], v[PFA], v[PD],
          v[SPAN], 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, v[FC], v[HOLD],
          true, NULL, v[RATE], true, -1, 0, 0.0, &why);
      if (!rows[i].opens)
        DP_REQUIRE_MSG (rx && !why, "the design the rows spoil is built");
      else
        DP_CHECK_MSG (
            !rx && why
                && strncmp (why, rows[i].opens, strlen (rows[i].opens)) == 0,
            rows[i].opens);
      dp_async_dsss_receiver_destroy (rx);
    }
  return 0;
}

static int
_test_unsized_carrier_lock_is_refused (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  static const uint32_t want[2] = { 34u, 43u };
  /* The symbol lock's, sized for the phase noise of the loop that turns the
     symbols, the pre-despread one: 1 fewer with none, red. */
  static const uint32_t want_sym[2] = { 38u, 39u };
  const double          fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (int f = 0; f < 2; f++)
    {
      const double chip = dp_ccsds_415_chip_rate (fcs[f]);
      DP_CHECK (dp_async_dsss_receiver_carrier_lock_n_noncoh (
                    dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB,
                                      DP_CCSDS_415_SYM_TEST),
                    chip, DP_CCSDS_415_SF, 4, 2)
                == want[f]);
      dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fcs[f], true);
      DP_REQUIRE (rx != NULL);
      DP_CHECK (dp_async_dsss_receiver_get_carrier_lock_n_noncoh (rx)
                == want[f]);
      DP_CHECK (dp_async_dsss_receiver_status (rx).carrier_lock_n_noncoh
                == want[f]);
      printf ("  symbol lock at the floor, %.1f GHz: %u symbols\n",
              fcs[f] / 1e9, rx->sym_blk);
      DP_CHECK (rx->sym_blk == want_sym[f]);
      /* The flag declares after 3 in a row, the least that keeps false
         declares to the header's budget over its span. The control: 2 are
         over it. Sabotage: adr_size_loop_locks() keeps n_up - 1 and both
         carriers are red. */
      const uint32_t up = dp_async_dsss_receiver_get_car_lock_rule (rx).n_up;
      const double   decision_s = want[f] * (double)DP_CCSDS_415_SF / chip;
      const double   looks      = DP_ASYNC_DSSS_RX_LOCK_SPAN_S / decision_s;
      const double   pfa        = DP_ASYNC_DSSS_RX_CAR_LOCK_PFA;
      printf ("  carrier lock at the floor, %.1f GHz: %.2f ms a decision, %u "
              "to declare, %.1f ms\n",
              fcs[f] / 1e9, 1e3 * decision_s, up, 1e3 * up * decision_s);
      DP_CHECK_MSG (up == 3u, "the carrier flag declares after 3 decisions");
      DP_CHECK (looks * pow (pfa, 3.0) <= DP_ASYNC_DSSS_RX_LOCK_DECLARE);
      DP_CHECK (looks * pow (pfa, 2.0) > DP_ASYNC_DSSS_RX_LOCK_DECLARE);
      dp_async_dsss_receiver_destroy (rx);
    }
  /* The edge, found through the public count on the 7-chip fixture
     (_car_twin's geometry: 1 Mcps, T = 7 us), where the search is cheap
     to size either side of it; at 415.1-B-1's edge, sizing the search
     alone takes minutes. */
  double edge = NAN;
  for (double c = 40.0; c > 0.0; c -= 0.5)
    if (dp_async_dsss_receiver_carrier_lock_n_noncoh (c, 1.0e6, 7, 4, 2) == 0u)
      {
        edge = c;
        break;
      }
  DP_REQUIRE_MSG (!isnan (edge), "the model has an edge above 0 dB-Hz");
  const uint32_t above = dp_async_dsss_receiver_carrier_lock_n_noncoh (
      edge + 0.5, 1.0e6, 7, 4, 2);
  const double t7 = 7.0 / 1.0e6; /* the fixture's code period, s */
  printf ("  carrier lock, 7 chips at 1 Mcps (T %.0f us): refused at update "
          "SNR gamma = C/N0 T %.4g (%.1f dB-Hz) and below; built at gamma "
          "%.4g (%.1f dB-Hz), %u updates\n",
          t7 * 1e6, pow (10.0, edge / 10.0) * t7, edge,
          pow (10.0, (edge + 0.5) / 10.0) * t7, edge + 0.5, above);
  dp_async_dsss_receiver_state_t *lo = _car_twin (edge);
  DP_CHECK_MSG (lo == NULL, "a design whose carrier lock cannot be sized "
                            "is refused");
  if (lo)
    dp_async_dsss_receiver_destroy (lo);
  /* One step above it constructs, at the count the model gives (a create()
     that refused more than the rule asks would be red here). */
  dp_async_dsss_receiver_state_t *hi = _car_twin (edge + 0.5);
  DP_CHECK_MSG (hi != NULL, "one step above the edge constructs");
  if (hi)
    {
      DP_CHECK (dp_async_dsss_receiver_get_carrier_lock_n_noncoh (hi)
                == above);
      dp_async_dsss_receiver_destroy (hi);
    }
  DP_CHECK (_an_unsizable_lock_says_why (code, edge) == 0);
  return 0;
}

/* The seed's error bound the fine hand-over is designed to (create():
 * min(2 doppler_uncertainty, symbol_rate + the search's row); the design
 * page's "The seed's error bound"). At the 415.1-B-1 point it changes
 * nothing: the span's 3,000 Hz and Rs + row's 3,022 Hz both design K 5,
 * 41 blocks at 2.2 GHz and 44 at 2.8 (at R_env), with no rate search. At a 5
 * Mcps, 1023-chip search one period deep (row 4,888 Hz) told a 20 ppm span
 * at 2.5 GHz
 * (+-60 kHz), the span asked for K > 98 sums a period, no divisor of
 * refine_segments (10) covered it, and the fine hand-over was off; at
 * Rs + row it designs K 10 and 42 blocks. That configuration's blob, the
 * largest fine ring any fixture holds, round-trips with a partly filled
 * ring, and a twin built at the certified point refuses it on size.
 * Sabotage: the span alone as the bound -> item 4's design refuses and
 * fine_on reads 0, red. */
static int
_test_fine_seed_bound (void)
{
  uint8_t g[1023];
  dp_dsss_gold_1023 (g);
  dp_async_dsss_receiver_state_t *lo
      = dp_s415_rx (g, DP_CCSDS_415_FC_LO, true);
  dp_async_dsss_receiver_state_t *hi
      = dp_s415_rx (g, DP_CCSDS_415_FC_HI, true);
  DP_REQUIRE (lo && hi);
  DP_CHECK (lo->fine_on && lo->fine.k == 5 && lo->fine.blocks == 41
            && lo->fine.max_rate == 0.0);
  DP_CHECK (hi->fine_on && hi->fine.k == 5 && hi->fine.blocks == 44
            && hi->fine.max_rate == 0.0);

  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  const double span = 1.2 * 20e-6 * 2.5e9; /* the 20 ppm row's */
  dp_async_dsss_receiver_state_t *a = dp_async_dsss_receiver_create (
      code, 1023, 5.0e6, 2700.0, 1.0e7, 2, 40.0, 1e-2, 0.9, span, 4, 8, 0, 0.5,
      4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL, 0.0, true, -1, 0,
      0.0);
  dp_async_dsss_receiver_state_t *b = dp_async_dsss_receiver_create (
      code, 1023, 5.0e6, 2700.0, 1.0e7, 2, 40.0, 1e-2, 0.9, span, 4, 8, 0, 0.5,
      4, 14.0, 64, 8, false, 100000, 2.5e9, 0.0, false, NULL, 0.0, true, -1, 0,
      0.0);
  DP_REQUIRE (a && b);
  printf ("  seed bound: 415 point K %d / %zu and %d / %zu blocks; 5 Mcps, "
          "+-%.0f Hz: K %d, %zu blocks, fine_cap %zu\n",
          lo->fine.k, lo->fine.blocks, hi->fine.k, hi->fine.blocks, span,
          a->fine.k, a->fine.blocks, a->fine_cap);
  DP_CHECK (a->fine_on && a->fine.k == 10 && a->fine.blocks == 42);
  /* Mid-refine, the ring partly filled: seeded, then fed a dwell's half. */
  DP_REQUIRE (dp_async_dsss_receiver_seed (a, 0.0, 0.0, 40.0) == DP_OK);
  {
    const size_t    n   = (size_t)(0.1 * 1.0e7);
    const size_t    cap = dp_async_dsss_receiver_steps_max_out (a, n);
    float _Complex *x   = calloc (n, sizeof *x);
    float _Complex *out = malloc (cap * sizeof *out);
    DP_REQUIRE (x != NULL && out != NULL);
    for (size_t i = 0; i < n; i++)
      x[i] = (float _Complex) (code[(i / 2) % 1023] ? -1.0f : 1.0f);
    (void)dp_async_dsss_receiver_steps (a, x, n, out, cap);
    DP_CHECK (dp_async_dsss_receiver_get_consumed (a) == n);
    free (out);
    free (x);
  }
  DP_CHECK (a->state == DP_ASYNC_DSSS_RX_REFINING && a->fine_n > 0
            && a->fine_n < a->fine_cap);
  DP_STATE_ROUNDTRIP_TEST (dp_async_dsss_receiver, a, b);
  {
    const size_t cb   = dp_async_dsss_receiver_state_bytes (a);
    void        *blob = malloc (cb);
    DP_REQUIRE (blob != NULL);
    dp_async_dsss_receiver_get_state (a, blob);
    DP_CHECK (dp_async_dsss_receiver_state_bytes (lo) != cb);
    DP_CHECK (dp_async_dsss_receiver_set_state (lo, blob) == DP_ERR_INVALID);
    free (blob);
  }
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  dp_async_dsss_receiver_destroy (lo);
  dp_async_dsss_receiver_destroy (hi);
  return 0;
}

static int
_test_fine_hands_over (void)
{
  double       hz;
  int          src;
  fine_trace_t tr;
  DP_CHECK (_fine_run (1, 0, 1, &hz, &src, &tr) == 1);
  DP_CHECK (src == DP_ASYNC_DSSS_RX_HO_FINE);
  DP_CHECK (fabs (hz - 500.0) < 3.0 * tr.sd_hz);
  DP_CHECK (_fine_run (0, 0, 1, &hz, &src, NULL) == -1);
  DP_CHECK (src == DP_ASYNC_DSSS_RX_HO_NONE && hz == 0.0);
  DP_CHECK (_fine_run (0, 0, 0, &hz, &src, NULL) == 1);
  DP_CHECK (src == DP_ASYNC_DSSS_RX_HO_SEED);
  return 0;
}

/* The refine path keeps every dump (#3281). adr_refine_period() feeds the
 * refine Dll a code period's samples a call, and such a call holds two
 * epoch ends whenever the boundary sits on its edge: its output must take
 * two periods' dumps, or dp_dll_steps() drops the second period's
 * silently (#3282) and the fine buffer, which assumes contiguous sums, gets
 * a phase step (a 6 Hz hand-over error at 10 of the design's sd, before
 * the fix). The traced long-dwell fixture is made to cross that edge
 * (_fine_run): the premise, a DP_REQUIRE, is that its epoch
 * boundary crossed a call's edge while the fine buffer filled. The claim:
 * after c whole periods the buffer holds fine.k c sums until that call, and
 * fine.k (c + 1) from it on, never fewer. Sabotage: the refine Dll's output
 * back to refine_segments -> the two-ends call keeps one period, the count
 * never gains the other fine.k, red. */
static int
_test_refine_keeps_every_dump (void)
{
  double       hz;
  int          src;
  fine_trace_t tr;
  (void)_fine_run (1, 1, 1, &hz, &src, &tr);
  printf ("  refine dumps: the epoch crossed a call edge %d; fine_n less "
          "fine.k a period %ld to %ld\n",
          tr.crossed, tr.lag_min, tr.lag_max);
  DP_REQUIRE_MSG (tr.crossed, "the fixture's refine Dll crosses a call's "
                              "edge while the fine buffer fills");
  DP_CHECK_MSG (tr.lag_min >= 0, "no call's dumps are dropped");
  DP_CHECK_MSG (tr.lag_max == tr.k, "the call with two epoch ends keeps "
                                    "both periods' dumps");
  return 0;
}

/* A receiver at a 415.1-B-1 carrier, seeded at the truth of a 50 dB-Hz
 * emitter on +R_env, one push into the scene; the receiver is built at
 * 41 dB-Hz. The three arguments only CarrierAcquisition reads are the
 * caller's. */
static dp_async_dsss_receiver_state_t *
_at_truth (double fc, double margin_db, size_t zero_pad, bool sequential,
           const dp_air_truth_t *t0, uint64_t at)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double                    chip = dp_ccsds_415_chip_rate (fc);
  dp_async_dsss_receiver_state_t *rx   = dp_async_dsss_receiver_create (
      code, DP_CCSDS_415_SF, chip, DP_CCSDS_415_SYM_TEST, DP_CCSDS_415_FS, 2,
      41.0, 1e-3, 0.9, DP_CCSDS_415_SPAN_HZ, 4, 8, 0, 0.5, 4, margin_db, 64,
      zero_pad, sequential, 100000, fc, 0.0, false,
      dp_ccsds_415_frame_default (), dp_s415_r_env (), true, -1, 0, 0.0);
  if (rx == NULL)
    return NULL;
  rx->samples_in = at; /* the scene's own count, so starts compare */
  if (dp_async_dsss_receiver_seed (rx,
                                   fmod (t0->code_chips
                                             - 0.5 * chip / DP_CCSDS_415_FS
                                             + (double)DP_CCSDS_415_SF,
                                         (double)DP_CCSDS_415_SF),
                                   t0->car_hz, 41.0)
      != DP_OK)
    {
      dp_async_dsss_receiver_destroy (rx);
      return NULL;
    }
  return rx;
}

/* The fine estimate's hand-over on a ramp, against the truth at the live
 * chain's first sample (doppler review Q3), and the arguments that are only
 * CarrierAcquisition's. At the 415.1-B-1 point, 2.8 GHz (_at_truth()): the
 * hand-over is the fine estimate's, within 2 Hz of the truth at the start
 * sample, and the live code phase within a quarter chip. A second receiver
 * given another refine_design_margin_db, refine_zero_pad and
 * refine_sequential gives the same symbols, bit for bit, and has neither
 * estimator nor resampler to give them to. Sabotage: the code phase not
 * advanced over the refine -> the chip check is red. */
static int
_test_fine_handover_on_a_ramp (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double     fc = DP_CCSDS_415_FC_HI, chip = dp_ccsds_415_chip_rate (fc);
  const double     cn0 = 50.0;
  dp_air_emitter_t e
      /* on the edge: one scene, seeded at the truth, so no search meets it */
      = dp_s415_emitter (code, fc, -400.0, dp_s415_r_env (), cn0,
                         DP_S415_START_ON_EDGE, 41u);
  const size_t push = 4096;
  dp_air_t     air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 4242u, push));
  float _Complex *x  = malloc (push * sizeof *x);
  float _Complex *oa = malloc (push * sizeof *oa);
  float _Complex *ob = malloc (push * sizeof *ob);
  DP_REQUIRE (x && oa && ob);
  /* One push in: the scene's first chip is past sample 0. */
  DP_REQUIRE (dp_air_next (&air, x, push));
  const dp_air_truth_t t0 = dp_air_truth (&air, 0, air.n_out);
  DP_REQUIRE (!isnan (t0.code_chips));
  dp_async_dsss_receiver_state_t *rx
      = _at_truth (fc, 14.0, 8, false, &t0, air.n_out);
  dp_async_dsss_receiver_state_t *other
      = _at_truth (fc, 3.0, 2, true, &t0, air.n_out);
  DP_REQUIRE (rx != NULL && other != NULL && rx->fine_on);
  DP_CHECK (rx->ca == NULL && rx->refine_rc == NULL);
  DP_CHECK (other->ca == NULL && other->refine_rc == NULL);
  double ho_err = NAN, chip_err = NAN;
  size_t n_sym = 0;
  int    same  = 1;
  for (int k = 0; k < 2000 && n_sym < 200; k++)
    {
      const int was = rx->state;
      DP_REQUIRE (dp_air_next (&air, x, push));
      const size_t na = dp_async_dsss_receiver_steps (rx, x, push, oa, push);
      const size_t nb
          = dp_async_dsss_receiver_steps (other, x, push, ob, push);
      same = same && na == nb && memcmp (oa, ob, na * sizeof *oa) == 0;
      n_sym += na;
      if (was == DP_ASYNC_DSSS_RX_REFINING
          && rx->state == DP_ASYNC_DSSS_RX_TRACKING)
        {
          const uint64_t start = rx->samples_in - rx->state_samples;
          ho_err               = dp_async_dsss_receiver_get_doppler_hz (rx)
                                 - dp_air_truth (&air, 0, start).car_hz;
          const double tr = dp_air_truth (&air, 0, rx->samples_in).code_chips
                            - 0.5 * chip / DP_CCSDS_415_FS;
          chip_err
              = remainder (dp_async_dsss_receiver_status (rx).chip_phase - tr,
                           (double)DP_CCSDS_415_SF);
        }
    }
  printf ("  fine hand-over on +R_env: ho_src %d, %+.2f Hz and %+.3f chip off "
          "the truth\n",
          dp_async_dsss_receiver_get_handover_source (rx), ho_err, chip_err);
  DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx)
            == DP_ASYNC_DSSS_RX_HO_FINE);
  DP_CHECK (fabs (ho_err) < 2.0);
  DP_CHECK (fabs (chip_err) < 0.25);
  DP_CHECK_MSG (same && n_sym >= 200,
                "CarrierAcquisition's own arguments change nothing");
  free (x);
  free (oa);
  free (ob);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_receiver_destroy (other);
  return 0;
}

/* Without pre-compensation the table takes the pass's own Doppler: the two
   constants are the pass model's, rounded up in the last digit they are
   written with, at both carriers. Every other field is the same. Sabotage:
   a pass from 351 km, or the limits unrounded -> red. */
static int
_test_the_link_without_precompensation (void)
{
  const dp_pass_scope_t sc     = dp_s415_scope_all ();
  static const double   fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (int f = 0; f < 2; f++)
    {
      dp_pass_limits_t l;
      dp_pass_limits (&sc, fcs[f], &l);
      const double span = 1e6 * l.offset_hz / fcs[f];
      const double rate = 1e6 * l.rate_hz_s / fcs[f];
      printf ("  a pass, %.1f GHz: %.4f ppm, %.5f ppm/s\n", fcs[f] / 1e9, span,
              rate);
      DP_CHECK (span <= DP_CCSDS_415_RAW_SPAN_PPM
                && span > DP_CCSDS_415_RAW_SPAN_PPM - 0.01);
      DP_CHECK (rate <= DP_CCSDS_415_RAW_RATE_PPM_S
                && rate > DP_CCSDS_415_RAW_RATE_PPM_S - 0.001);
      dp_ccsds_415_rx_t pre, raw;
      memset (&pre, 0, sizeof pre);
      memset (&raw, 0, sizeof raw);
      DP_REQUIRE (dp_s415_table (&pre, fcs[f], 0.0, true, DP_CCSDS_415_FS,
                                 DP_CCSDS_415_SYM_TEST, true, NULL)
                  == 0);
      DP_REQUIRE (dp_s415_table (&raw, fcs[f], 0.0, true, DP_CCSDS_415_FS,
                                 DP_CCSDS_415_SYM_TEST, false, NULL)
                  == 0);
      DP_CHECK (raw.doppler_uncertainty
                == DP_CCSDS_415_RAW_SPAN_PPM * 1e-6 * fcs[f]);
      DP_CHECK (raw.doppler_rate
                == DP_CCSDS_415_RAW_RATE_PPM_S * 1e-6 * fcs[f]);
      raw.doppler_uncertainty = pre.doppler_uncertainty;
      raw.doppler_rate        = pre.doppler_rate;
      DP_CHECK (memcmp (&raw, &pre, sizeof raw) == 0);
    }
  return 0;
}

#define SLOW_CR 3.069e6
#define SLOW_RS 2700.0
#define SLOW_SPC 2

static dp_async_dsss_receiver_state_t *_slow_rx (const uint8_t *code,
                                                 double cn0, double du,
                                                 double code_only_s,
                                                 double doppler_rate);

/* The 415.1-B-1 point's receiver at another rate: a pool's, or one of its
 * own. */
static dp_async_dsss_receiver_state_t *
_point_rx (const uint8_t *code, double fc, double hz_s, bool pooled,
           bool refine, size_t most_blocks, const char **why)
{
  dp_ccsds_415_rx_t a;
  if (dp_s415_table (&a, fc, 0.0, refine, DP_CCSDS_415_FS,
                     DP_CCSDS_415_SYM_TEST, true, why)
      != 0)
    return NULL;
  return (pooled ? dp__async_dsss_receiver_create_cold
                 : dp_async_dsss_receiver_create_why) (
      code, DP_CCSDS_415_SF, a.chip_rate, a.symbol_rate, a.sample_rate, a.m,
      a.cn0_dbhz, a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps,
      a.differential, a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, most_blocks, a.carrier_freq_hz, 0.0, false,
      dp_ccsds_415_frame_default (), hz_s, a.refine, -1, 0, 0.0, why);
}

/* A second-order loop holds a rate up to its own limit, whoever runs it: a
 * pool's receiver, one with no refine, and one whose refine has no design.
 * Each takes the limit's 0.999 and refuses 1.001 with the limit in the
 * sentence and what to do about it; with a fine estimate a receiver on its own
 * takes it, third order. The locks are sized for the angle the loop rests at:
 * longer at the limit, and at the link's own 11 Hz/s what a loop at rest at 0
 * is given. A loop that the search alone starts takes half. That the loop
 * starts and holds at the limit is async_dsss_receiver_rate.c's.
 *
 * Sabotage: any of the four shares a quarter higher, or the search's left out
 * -> the limit's number, red; only a pool's checked -> the two others are
 * built, red; the locks left at angle 0 -> not longer, red. */
static int
_a_rate_past_the_loop_is_refused (const uint8_t *code)
{
  static const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const struct
  {
    bool        pooled, refine;
    size_t      blocks; /* the refine's cap: 1 is too few for a design */
    const char *says;
  } who[] = { { true, true, 100000u, "for each" },
              { false, false, 100000u, "turn refine on" },
              { false, true, 1u, "none of" } };
  for (int f = 0; f < 2; f++)
    for (int w = 0; w < 3; w++)
      {
        const double                    env = DP_CCSDS_415_R_ENV_HZ_S;
        dp_async_dsss_receiver_state_t *rx
            = _point_rx (code, fcs[f], env, who[w].pooled, who[w].refine,
                         who[w].blocks, NULL);
        DP_REQUIRE (rx != NULL && rx->car_order == 2);
        const double top = dp_async_dsss_receiver_max_doppler_rate (
            rx->cn0_dbhz, rx->chip_rate, DP_CCSDS_415_SF, w == 0);
        /* The number itself, at the point's floor: the runs behind it are
           `async_dsss_receiver_rate.c hold` and `search`, and no run short
           enough for here tells it from one a quarter higher. */
        DP_CHECK (fabs (top - (f ? 62.1 : 67.9) * (w == 0 ? 1.0 : 0.5)) < 0.1);
        const uint32_t flat = dp_async_dsss_receiver_carrier_lock_n_noncoh (
            rx->cn0_dbhz, rx->chip_rate, DP_CCSDS_415_SF, 4, 2);
        const uint32_t car0 = rx->car_blk, sym0 = rx->sym_blk;
        DP_CHECK (car0 == flat);
        dp_async_dsss_receiver_destroy (rx);
        rx = _point_rx (code, fcs[f], 0.999 * top, who[w].pooled,
                        who[w].refine, who[w].blocks, NULL);
        DP_REQUIRE (rx != NULL);
        if (w < 2)
          printf (
              "  %.1f GHz, %s: second order takes %.1f Hz/s, the link's %.0f "
              "is %.2f of it; lock blocks %u and %u there, %u and %u at "
              "the limit\n",
              fcs[f] / 1e9, w ? "no refine" : "refine", top, env, env / top,
              car0, sym0, rx->car_blk, rx->sym_blk);
        DP_CHECK (rx->car_blk > car0 && rx->sym_blk > sym0);
        dp_async_dsss_receiver_destroy (rx);
        const char *why = NULL;
        rx              = _point_rx (code, fcs[f], 1.001 * top, who[w].pooled,
                                     who[w].refine, who[w].blocks, &why);
        DP_CHECK (rx == NULL);
        char most[32];
        (void)snprintf (most, sizeof most, "at most %.0f Hz/s", floor (top));
        DP_CHECK (why && strstr (why, most) && strstr (why, who[w].says));
        dp_async_dsss_receiver_destroy (rx);
        rx = _point_rx (code, fcs[f], 1.001 * top, false, true, 100000u, NULL);
        DP_CHECK (rx != NULL && rx->car_order == 3);
        dp_async_dsss_receiver_destroy (rx);
      }
  const char *why = NULL;
  DP_CHECK (dp_s415_build (code, DP_CCSDS_415_FC_LO, 0.0, false,
                           DP_CCSDS_415_FS, DP_CCSDS_415_SYM_TEST, false,
                           dp_ccsds_415_frame_default (), &why)
            == NULL);
  DP_CHECK (why && strstr (why, "turn refine on"));
  return 0;
}

/* The carrier loop's order: third where a rate is named and the fine estimate
 * is there to start it from, second otherwise; and a blob from one is refused
 * by the other. Sabotage: the order test dropped from set_state() -> red. */
static int
_test_the_carrier_loops_order (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  dp_async_dsss_receiver_state_t *two
      = _slow_rx (code, 45.0, 5000.0, 0.02, 0.0);
  dp_async_dsss_receiver_state_t *three
      = _slow_rx (code, 45.0, 5000.0, 0.02, 100.0);
  DP_REQUIRE (two != NULL && three != NULL);
  DP_CHECK (two->car_order == 2 && two->car.order == 2);
  DP_CHECK (three->car_order == 3 && three->car.order == 3);
  dp_async_dsss_receiver_state_t *raw
      = dp_s415_rx (code, DP_CCSDS_415_FC_LO, false);
  DP_REQUIRE (raw != NULL && raw->doppler_rate > 0.0);
  DP_CHECK_MSG (raw->car_order == 2, "no refine, no estimate to start from");
  dp_async_dsss_receiver_destroy (raw);
  DP_CHECK (_a_rate_past_the_loop_is_refused (code) == 0);

  /* The lock is sized for the loop that runs. The two orders' phase noise
     differs by 1 %, so it shows only at a design where that turns the count:
     the first one up from 30 dB-Hz. */
  double c = 30.0;
  while (
      c < 60.0
      && dp_async_dsss_receiver_carrier_lock_n_noncoh (c, SLOW_CR, 1023, 4, 2)
             == dp_async_dsss_receiver_carrier_lock_n_noncoh (c, SLOW_CR, 1023,
                                                              4, 3))
    c += 0.05;
  DP_REQUIRE_MSG (c < 60.0, "a design where the order turns the count");
  for (int order = 2; order <= 3; order++)
    {
      dp_async_dsss_receiver_state_t *q
          = _slow_rx (code, c, 5000.0, 0.02, order == 3 ? 100.0 : 0.0);
      DP_REQUIRE (q != NULL && q->car_order == order);
      DP_CHECK (q->car_blk
                == dp_async_dsss_receiver_carrier_lock_n_noncoh (
                    c, SLOW_CR, 1023, 4, order));
      DP_CHECK (q->car.blk_len == q->car_blk);
      dp_async_dsss_receiver_destroy (q);
    }

  /* One size, so the refusal below is the order's and not the size's. */
  const size_t n = dp_async_dsss_receiver_state_bytes (three);
  DP_REQUIRE (n == dp_async_dsss_receiver_state_bytes (two));
  void *blob = malloc (n);
  DP_REQUIRE (blob != NULL);
  dp_async_dsss_receiver_get_state (three, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (three, blob) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_set_state (two, blob) == DP_ERR_INVALID);
  free (blob);
  DP_CHECK (two->car.order == 2);
  dp_async_dsss_receiver_destroy (two);
  dp_async_dsss_receiver_destroy (three);
  return 0;
}

/* The link with no pre-compensation, at its steepest: the fine estimate's
 * rate starts the loop and the loop keeps it. The receiver of
 * `precompensated` false, seeded at the
 * truth of a 50 dB-Hz emitter moving at the design rate; at the hand-over the
 * loop's rate is within 5 % of the truth. A second into the signal the
 * tracking grid is changed, and the new chain starts at the rate the old one
 * had. At the signal's end the frequency is within 1 Hz, and when the signal
 * then stops for 0.4 s the frequency goes on moving, and the code with it: 0.2
 * chip is what the rate moves the code past a held aid in that time.
 *
 * Sabotage: the rate not handed over -> the first check red; the rate dropped
 * at the grid change -> the check of it red; the aid
 * refreshed only on an update -> the last red. */
static int
_test_a_raw_pass_hands_its_rate_over (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double     fc = DP_CCSDS_415_FC_HI, chip = dp_ccsds_415_chip_rate (fc);
  const double     rate = DP_CCSDS_415_RAW_RATE_PPM_S * 1e-6 * fc;
  const double     cn0 = 50.0, fs = DP_CCSDS_415_FS;
  dp_air_emitter_t e = dp_s415_emitter (code, fc, -3000.0, rate, cn0,
                                        DP_S415_START_ON_EDGE, 41u);
  e.off_s            = 2.0;
  const size_t push  = 4096;
  dp_air_t     air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, fs, cn0, 4242u, push));
  dp_async_dsss_receiver_state_t *rx
      = dp_s415_build (code, fc, 0.0, true, fs, DP_CCSDS_415_SYM_TEST, false,
                       dp_ccsds_415_frame_default (), NULL);
  float _Complex *x = malloc (push * sizeof *x);
  float _Complex *y = malloc (push * sizeof *y);
  DP_REQUIRE (rx != NULL && x && y && rx->car_order == 3);
  DP_CHECK (rx->doppler_rate == rate);
  DP_REQUIRE (dp_air_next (&air, x, push));
  const dp_air_truth_t t0 = dp_air_truth (&air, 0, air.n_out);
  rx->samples_in          = air.n_out;
  DP_REQUIRE (dp_async_dsss_receiver_seed (
                  rx,
                  fmod (t0.code_chips - 0.5 * chip / fs + DP_CCSDS_415_SF,
                        DP_CCSDS_415_SF),
                  t0.car_hz, 41.0)
              == DP_OK);
  double ho_rate = NAN, ho_chip = NAN, f_late = NAN, f_end = NAN, chips = NAN;
  double kept = NAN; /* the rate after the grid change, of that before */
  for (int was = rx->state; rx->samples_in < (uint64_t)(2.4 * fs);)
    {
      DP_REQUIRE (dp_air_next (&air, x, push));
      (void)dp_async_dsss_receiver_steps (rx, x, push, y, push);
      const dp_air_truth_t t = dp_air_truth (&air, 0, rx->samples_in);
      const double         df
          = dp_carrier_nda_get_norm_freq (&rx->car) * fs - t.car_hz;
      if (was != rx->state && rx->state == DP_ASYNC_DSSS_RX_TRACKING)
        {
          ho_rate = dp_carrier_nda_get_norm_rate (&rx->car) * fs * fs;
          ho_chip = remainder (dp_async_dsss_receiver_status (rx).chip_phase
                                   - (t.code_chips - 0.5 * chip / fs),
                               DP_CCSDS_415_SF);
        }
      was = rx->state;
      if (isnan (kept) && rx->samples_in > (uint64_t)fs)
        {
          DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_TRACKING);
          const double had = dp_carrier_nda_get_norm_rate (&rx->car);
          DP_REQUIRE (dp_async_dsss_receiver_configure_chain_raw (
                          rx, 4, 16, (int)dp_async_dsss_receiver_get_n (rx))
                      == 0);
          kept = dp_carrier_nda_get_norm_rate (&rx->car) / had;
        }
      if (rx->samples_in < (uint64_t)(1.99 * fs))
        f_late = df;
      f_end = df;
      chips = remainder (dp_async_dsss_receiver_status (rx).chip_phase
                             - (t.code_chips - 0.5 * chip / fs),
                         DP_CCSDS_415_SF);
    }
  printf ("  a raw pass, %.0f Hz/s: handed over %.0f Hz/s, %+.3f chip off; "
          "%+.2f Hz off while it lasts, %+.2f Hz and %+.3f chip after 0.4 s "
          "without it\n",
          rate, ho_rate, ho_chip, f_late, f_end, chips);
  DP_CHECK (fabs (ho_rate / rate - 1.0) < 0.05);
  DP_CHECK (fabs (ho_chip) < 0.03);
  DP_CHECK_NEAR (kept, 1.0, 1e-9);
  DP_CHECK (fabs (f_late) < 1.0);
  DP_CHECK (fabs (f_end) < 20.0);
  DP_CHECK (fabs (chips) < 0.1);
  free (x);
  free (y);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* Where the live chain starts, to the sample, at each 415.1-B-1 carrier and
 * 11 MSa/s, of the receiver dp_async_dsss_receiver_create_ccsds415() builds:
 * the first whole code period that holds the fine dwell. By hand, D blocks of
 * 16 symbols (41 and 44) are k = ceil (D 16 / 3000 chip_rate / 1023) periods,
 * 688 and 939, and the start is ceil (k 1023 fs / chip_rate) samples after
 * the seed, 2,408,441 and 2,582,723. The refine runs k
 * blocks of floor (1023 fs / chip_rate) samples, 3,500 of 3,500.64 at
 * 2.2 GHz and 2,750 of 2,750.50 at 2.8 GHz, so after its last one the start
 * is still k fractions of a sample away, 441 and 473 samples: the receiver has
 * decided and waits, refining, until the call that brings the start's last
 * sample before it.
 *
 * Fed exactly those blocks, then one sample short of the start, then one:
 * refining, refining, tracking. A twin restored from a blob taken in the
 * middle of the dwell, and another from one taken in the wait, start on the
 * same sample. The clock in the blob is checked: a count one more or one
 * less than the samples fed make, and a dwell no floor can give, are
 * refused, and refuse without changing the target. The control: the honest
 * blob is taken.
 *
 * Sabotages: start at k blocks and not k periods -> tracking early, red; the
 * count left out of set_state() -> the twins start late, red. Each check
 * alone is _test_refine_clock_blob()'s. */
static int
_test_fine_start_sample (void)
{
  static const uint64_t want_k[2]     = { 688, 939 };
  static const uint64_t want_start[2] = { 2408441, 2582723 };
  static const size_t   want_wait[2]  = { 441, 473 };
  uint8_t               code[1023];
  dp_dsss_gold_1023 (code);
  const double carriers[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const size_t block[2]    = { 3500, 2750 };
  for (int c = 0; c < 2; c++)
    {
      const double     fc = carriers[c], chip = dp_ccsds_415_chip_rate (fc);
      const double     cn0 = 50.0;
      dp_air_emitter_t e = dp_s415_emitter (code, fc, -400.0, dp_s415_r_env (),
                                            cn0, DP_S415_START_ON_EDGE, 41u);
      const size_t     push = block[c];
      dp_air_t         air;
      DP_REQUIRE (
          dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 4242u, push));
      float _Complex *x   = malloc (push * sizeof *x);
      float _Complex *out = malloc (push * sizeof *out);
      DP_REQUIRE (x && out);
      DP_REQUIRE (dp_air_next (&air, x, push));
      DP_REQUIRE (dp_air_next (&air, x, push));
      const dp_air_truth_t            t0 = dp_air_truth (&air, 0, air.n_out);
      dp_async_dsss_receiver_state_t *rx[3];
      for (int i = 0; i < 3; i++)
        {
          rx[i] = dp_s415_rx (code, fc, true);
          DP_REQUIRE (rx[i] != NULL && rx[i]->fine_on
                      && rx[i]->tsamps == push);
          DP_REQUIRE (dp_async_dsss_receiver_seed (
                          rx[i],
                          fmod (t0.code_chips - 0.5 * chip / DP_CCSDS_415_FS
                                    + (double)DP_CCSDS_415_SF,
                                (double)DP_CCSDS_415_SF),
                          t0.car_hz, 41.0)
                      == DP_OK);
        }
      const double   period = 1023.0 * DP_CCSDS_415_FS / chip;
      const uint64_t k
          = (uint64_t)ceil ((double)rx[0]->fine.blocks * 16.0
                            / DP_CCSDS_415_SYM_TEST * chip / 1023.0);
      const uint64_t start = (uint64_t)ceil ((double)k * period);
      const size_t   wait  = (size_t)(start - k * push);
      DP_CHECK (k == want_k[c] && start == want_start[c]
                && wait == want_wait[c]);
      DP_REQUIRE (wait > 1 && wait < push);
      const size_t cb   = dp_async_dsss_receiver_state_bytes (rx[0]);
      void        *blob = malloc (cb);
      DP_REQUIRE (blob != NULL);
      for (uint64_t p = 0; p < k; p++)
        {
          DP_REQUIRE (dp_air_next (&air, x, push));
          (void)dp_async_dsss_receiver_steps (rx[0], x, push, out, push);
          if (p > k / 2)
            (void)dp_async_dsss_receiver_steps (rx[1], x, push, out, push);
          if (p == k / 2)
            {
              DP_CHECK (rx[0]->refine_periods == p + 1);
              dp_async_dsss_receiver_get_state (rx[0], blob);
              DP_REQUIRE (dp_async_dsss_receiver_set_state (rx[1], blob)
                          == DP_OK);
            }
        }
      DP_CHECK (rx[0]->state == DP_ASYNC_DSSS_RX_REFINING);
      DP_CHECK (rx[0]->refine_periods == k
                && rx[0]->refine_dwell_periods == k);
      dp_async_dsss_receiver_get_state (rx[0], blob);
      DP_REQUIRE (dp_async_dsss_receiver_set_state (rx[2], blob) == DP_OK);

      const size_t off_n
          = sizeof (dp_state_hdr_t)
            + offsetof (dp_async_dsss_receiver_extra_t, refine_periods);
      const size_t off_d
          = sizeof (dp_state_hdr_t)
            + offsetof (dp_async_dsss_receiver_extra_t, refine_dwell_periods);
      const uint64_t bad_n[2] = { k - 1, k + 1 };
      const uint64_t bad_d[3] = { 0, k - 1, (uint64_t)1 << 60 };
      for (int i = 0; i < 2; i++)
        DP_STATE_FORGE_TEST (dp_async_dsss_receiver, rx[0],
                             DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
                             DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_n,
                             &bad_n[i], sizeof bad_n[i]);
      for (int i = 0; i < 3; i++)
        DP_STATE_FORGE_TEST (dp_async_dsss_receiver, rx[0],
                             DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
                             DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_d,
                             &bad_d[i], sizeof bad_d[i]);
      DP_STATE_ACCEPT_TEST (dp_async_dsss_receiver, rx[0], off_n, &k,
                            sizeof k);

      DP_REQUIRE (dp_air_next (&air, x, push));
      uint64_t began[3];
      for (int i = 0; i < 3; i++)
        {
          (void)dp_async_dsss_receiver_steps (rx[i], x, wait - 1, out, push);
          DP_CHECK (rx[i]->state == DP_ASYNC_DSSS_RX_REFINING);
          (void)dp_async_dsss_receiver_steps (rx[i], x + wait - 1, 1, out,
                                              push);
          DP_CHECK (rx[i]->state == DP_ASYNC_DSSS_RX_TRACKING);
          DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx[i])
                    == DP_ASYNC_DSSS_RX_HO_FINE);
          began[i] = rx[i]->samples_in - rx[i]->state_samples;
          DP_CHECK (began[i] == start);
          DP_CHECK (rx[i]->doppler_hz_est == rx[0]->doppler_hz_est);
        }
      printf ("  fine start at %.1f GHz: %zu blocks, %llu periods, sample "
              "%llu, %zu past the last block\n",
              fc / 1e9, rx[0]->fine.blocks, (unsigned long long)k,
              (unsigned long long)began[0], wait);
      free (blob);
      free (x);
      free (out);
      dp_air_free (&air);
      for (int i = 0; i < 3; i++)
        dp_async_dsss_receiver_destroy (rx[i]);
    }
  return 0;
}

/* The refine's clock in the blob, each of its checks alone. Forged on a full
 * dwell, a bad count or dwell trips two checks at once and shows neither; so
 * each is forged where no other refuses it. At 2.2 GHz the design's dwell is
 * 688 code periods; a floor of 50 blocks makes it 838. The receiver is fed
 * silence: the clock does not read it.
 *   - Half way, count 300 of 688: a dwell of 687 is under any floor's, and a
 *     count of 688 is a dwell the samples have not made.
 *   - Past the design, count 700 of 838: a dwell of 688 is a floor's own, and
 *     the count is past it.
 *   - With no fine estimate (NO_FINE_*) there is no such dwell: 1 is refused.
 * And a receiver at the default floor restored from the second waits out
 * that one's dwell. The controls: the honest values are taken.
 *
 * Sabotages, each red here alone: drop the check under the design's dwell;
 * the count past the dwell; the count past the samples; the zero with no fine;
 * refine_dwell_periods left out of set_state(). */
static int
_test_refine_clock_blob (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const size_t hdr = sizeof (dp_state_hdr_t);
  const size_t off_n
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, refine_periods);
  const size_t off_d
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, refine_dwell_periods);
  enum
  {
    PUSH = 3500
  };
  float _Complex *x   = calloc (PUSH, sizeof *x);
  float _Complex *out = malloc (PUSH * sizeof *out);
  DP_REQUIRE (x && out);
  dp_async_dsss_receiver_state_t *rx
      = dp_s415_rx (code, DP_CCSDS_415_FC_LO, true);
  DP_REQUIRE (rx != NULL && rx->fine_on && rx->tsamps == PUSH);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 41.0) == DP_OK);
  DP_REQUIRE (rx->refine_dwell_periods == 688);
  for (int p = 0; p < 300; p++)
    (void)dp_async_dsss_receiver_steps (rx, x, PUSH, out, PUSH);
  DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_REFINING
              && rx->refine_periods == 300);
  const uint64_t under = 687, full = 688, mid = 300, one = 1;
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_d, &under, sizeof under);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_n, &full, sizeof full);
  DP_STATE_ACCEPT_TEST (dp_async_dsss_receiver, rx, off_n, &mid, sizeof mid);

  dp_async_dsss_receiver_reset (rx);
  dp_async_dsss_receiver_set_refine_min_blocks (rx, 50);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 41.0) == DP_OK);
  DP_REQUIRE (rx->refine_dwell_periods == 838);
  for (int p = 0; p < 700; p++)
    (void)dp_async_dsss_receiver_steps (rx, x, PUSH, out, PUSH);
  DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_REFINING
              && rx->refine_periods == 700);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_d, &full, sizeof full);

  dp_async_dsss_receiver_state_t *twin
      = dp_s415_rx (code, DP_CCSDS_415_FC_LO, true);
  DP_REQUIRE (twin != NULL && twin->refine_dwell_periods != 838);
  void *blob = malloc (dp_async_dsss_receiver_state_bytes (rx));
  DP_REQUIRE (blob != NULL);
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (twin, blob) == DP_OK);
  DP_CHECK (twin->refine_dwell_periods == 838 && twin->refine_periods == 700);

  dp_async_dsss_receiver_state_t *off = dp_async_dsss_receiver_create (
      code, 1023, 3.069e6, 2700.0, 6.138e6, 2, 47.0, 1e-3, 0.9,
      NO_FINE_GOLD_HZ, 4, 8, 0, NO_FINE_DB, 4, 14.0, 64, 8, false, 100000, 0.0,
      0.0, false, NULL, 0.0, true, -1, 0, 0.0);
  DP_REQUIRE (off != NULL && !off->fine_on);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, off, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_d, &one, sizeof one);
  free (blob);
  free (x);
  free (out);
  dp_async_dsss_receiver_destroy (off);
  dp_async_dsss_receiver_destroy (twin);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* A receiver restored in the middle of a refine runs the LO its blob's
 * receiver ran. The LO's own blob is its phase, so set_state() sets its
 * frequency from the seed the blob carries: a fresh twin, never seeded, is
 * given the blob of a receiver seeded at -400 Hz with the refine under way,
 * at each 415.1-B-1 carrier. status() reports the same Doppler, the seed's
 * own bits and not the oscillator's 32-bit increment, and from there on both
 * give the same symbols and the same hand-over, bit for bit. The control: the
 * twin does not report it before the restore. Sabotage: drop
 * adr_set_refine_lo() from set_state() -> the twin mixes at 0 Hz, red. */
static int
_test_refine_lo_restores (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double carriers[] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (size_t c = 0; c < 2; c++)
    {
      const double     fc = carriers[c], chip = dp_ccsds_415_chip_rate (fc);
      const double     rate = dp_s415_r_env (), cn0 = 50.0;
      const size_t     push = 4096;
      dp_air_emitter_t e    = dp_s415_emitter (code, fc, -400.0, rate, cn0,
                                               DP_S415_START_ON_EDGE, 43u);
      dp_air_t         air;
      DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 911u, push));
      dp_async_dsss_receiver_state_t *rx[2];
      for (int i = 0; i < 2; i++)
        {
          rx[i] = dp_async_dsss_receiver_create (
              code, DP_CCSDS_415_SF, chip, DP_CCSDS_415_SYM_TEST,
              DP_CCSDS_415_FS, 2, 41.0, 1e-3, 0.9, DP_CCSDS_415_SPAN_HZ, 4, 8,
              0, 0.5, 4, 14.0, 64, 8, false, 100000, fc, 0.0, false,
              dp_ccsds_415_frame_default (), rate, true, -1, 0, 0.0);
          DP_REQUIRE (rx[i] != NULL && rx[i]->fine_on);
        }
      /* Half the fine dwell: blocks of 64 points at 4 a symbol. */
      const size_t split
          = (size_t)(0.5 * (double)rx[0]->fine.blocks * 64.0 / 4.0
                     / DP_CCSDS_415_SYM_TEST * DP_CCSDS_415_FS)
            / push;
      float _Complex *x    = malloc (push * sizeof *x);
      float _Complex *oa   = malloc (push * sizeof *oa);
      float _Complex *ob   = malloc (push * sizeof *ob);
      const size_t    nb   = dp_async_dsss_receiver_state_bytes (rx[0]);
      void           *blob = malloc (nb);
      DP_REQUIRE (x && oa && ob && blob);
      /* One push in, then the seed at the truth. */
      DP_REQUIRE (dp_air_next (&air, x, push));
      (void)dp_async_dsss_receiver_steps (rx[0], x, push, oa, push);
      const dp_air_truth_t t0 = dp_air_truth (&air, 0, air.n_out);
      DP_REQUIRE (!isnan (t0.code_chips));
      DP_REQUIRE (dp_async_dsss_receiver_seed (
                      rx[0],
                      fmod (t0.code_chips - 0.5 * chip / DP_CCSDS_415_FS
                                + (double)DP_CCSDS_415_SF,
                            (double)DP_CCSDS_415_SF),
                      t0.car_hz, 41.0)
                  == DP_OK);
      for (size_t k = 0; k < split; k++)
        {
          DP_REQUIRE (dp_air_next (&air, x, push));
          (void)dp_async_dsss_receiver_steps (rx[0], x, push, oa, push);
        }
      DP_REQUIRE_MSG (rx[0]->state == DP_ASYNC_DSSS_RX_REFINING,
                      "the split is inside the refine");
      const double fs = rx[0]->chip_rate * (double)rx[0]->spc;
      const double hz = dp_async_dsss_receiver_status (rx[0]).doppler_hz;
      DP_CHECK (hz == t0.car_hz / fs * fs);
      DP_CHECK (dp_async_dsss_receiver_status (rx[1]).doppler_hz != hz);
      dp_async_dsss_receiver_get_state (rx[0], blob);
      DP_REQUIRE (dp_async_dsss_receiver_set_state (rx[1], blob) == DP_OK);
      DP_CHECK (dp_async_dsss_receiver_status (rx[1]).doppler_hz == hz);
      size_t n_sym = 0;
      int    same  = 1;
      for (int k = 0; k < 1000 && n_sym < 200; k++)
        {
          DP_REQUIRE (dp_air_next (&air, x, push));
          const size_t na
              = dp_async_dsss_receiver_steps (rx[0], x, push, oa, push);
          const size_t n2
              = dp_async_dsss_receiver_steps (rx[1], x, push, ob, push);
          same = same && na == n2 && memcmp (oa, ob, na * sizeof *oa) == 0;
          n_sym += na;
        }
      DP_CHECK (same);
      DP_CHECK (n_sym >= 200);
      DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx[0])
                == DP_ASYNC_DSSS_RX_HO_FINE);
      DP_CHECK (dp_async_dsss_receiver_get_doppler_hz (rx[0])
                == dp_async_dsss_receiver_get_doppler_hz (rx[1]));
      free (blob);
      free (ob);
      free (oa);
      free (x);
      dp_air_free (&air);
      dp_async_dsss_receiver_destroy (rx[0]);
      dp_async_dsss_receiver_destroy (rx[1]);
    }
  return 0;
}

/* The carrier children's configuration is a reject key. A receiver's blob
 * restores into its twin (the control); one field of the source's carrier
 * changed through carrier_nda's own setters (so the child itself is a valid
 * carrier_nda blob) is refused, one row per key: the update period, the
 * denominator's form, its design gamma, its weight, the block length, bn,
 * zeta. So is a blob from a receiver built at another C/N0: at 45 dB-Hz
 * (key 8) it is not even the same size, since create's C/N0 sizes the fine
 * hand-over's buffer (fine_cap, from fine.blocks; no mutator reaches either),
 * and the envelope refuses it on size. No other C/N0 builds a twin of the
 * same size: on this fixture the fine dwell moves at every 0.01 dB (3,696
 * blocks at 38.77 dB-Hz, 3,610 at 38.82), so the carrier key's C/N0-derived
 * fields (the denominator's design gamma, the block length) are exercised
 * at the same size by keys 3 and 5. The twin is untouched by a refusal of
 * its carrier children. Sabotage: drop the adr_carrier_is_built() check ->
 * every forged row but key 8 restores, red. */
static dp_async_dsss_receiver_state_t *
_car_twin (double cn0)
{
  return dp_async_dsss_receiver_create (CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2,
                                        cn0, 1e-2, 0.9, 500.0, 4, 8, 0, 0.5, 4,
                                        14.0, 32, 8, false, 100000, 0.0, 0.0,
                                        false, NULL, 0.0, true, -1, 0, 0.0);
}

/* A carrier-configuration refusal, and any child sub-blob's envelope
 * refusal, change nothing: set_state checks both on a peek pass before the
 * first child commits. The source is refining (its search, refine chain and
 * estimator have moved from a fresh receiver's; required, so the leading
 * children's bytes differ from the twin's and a commit would show). Two
 * forgeries of its blob, each refused, must each leave the refused
 * receiver byte for byte its fresh twin: its carrier's bn halved through
 * carrier_nda's own setter, and the live Dll's sub-blob header clobbered
 * (its magic). Red before the peek (doppler review C2, Q1): the search,
 * the frozen carrier, the refine Dll, its resampler and CarrierAcquisition
 * were restored before either refusal, and the carrier pair too before
 * the Dll's. A child whose envelope passes and whose own payload check
 * refuses still commits those ahead of it: doppler#2104. */
static int
_test_a_refused_blob_changes_nothing (void)
{
  for (int kind = 0; kind < 2; kind++)
    {
      dp_async_dsss_receiver_state_t *a = _car_twin (38.77);
      dp_async_dsss_receiver_state_t *b = _car_twin (38.77);
      dp_async_dsss_receiver_state_t *c = _car_twin (38.77);
      DP_REQUIRE (a && b && c);
      {
        const size_t    n = (size_t)(0.05 * 3.0e6);
        float _Complex *x = calloc (n, sizeof *x);
        float _Complex out[64];
        DP_REQUIRE (x != NULL);
        for (size_t i = 0; i < n; i++)
          x[i] = (float _Complex) (CODE7[(i / 3) % 7] ? -1.0f : 1.0f);
        for (size_t pos = 0; pos < n && a->state != DP_ASYNC_DSSS_RX_REFINING;
             pos += 64)
          (void)dp_async_dsss_receiver_steps (
              a, x + pos, n - pos < 64 ? n - pos : 64, out, 64);
        free (x);
      }
      DP_REQUIRE_MSG (a->state == DP_ASYNC_DSSS_RX_REFINING,
                      "the source is refining");
      const size_t sz = dp_async_dsss_receiver_state_bytes (a);
      DP_REQUIRE (sz == dp_async_dsss_receiver_state_bytes (b));
      unsigned char *blob = malloc (sz), *bb = malloc (sz), *cb = malloc (sz);
      DP_REQUIRE (blob && bb && cb);
      if (kind == 0)
        DP_REQUIRE (dp_carrier_nda_set_bn (&a->car, 0.5 * a->bn_carrier)
                    == DP_OK);
      dp_async_dsss_receiver_get_state (a, blob);
      if (kind == 1)
        {
          /* The live Dll's sub-blob: the one after the two carriers. Its
             offset is the sum of what precedes it, read off the writer's
             own children. */
          size_t off = sz - dp_dll_state_bytes (a->dll)
                       - dp_RateConverter_state_bytes (a->rc)
                       - dp_mpsk_receiver_state_bytes (a->rx)
                       - (a->srch_rs ? dp_resamp_state_bytes (a->srch_rs) : 0)
                       - a->srch_hist_cap * sizeof (float _Complex)
                       - a->tsamps * sizeof (float _Complex)
                       - a->refine_hist_cap * sizeof (float _Complex)
                       - a->fine_cap * sizeof (float _Complex)
                       - a->hold_cap * sizeof (float _Complex);
          const dp_state_hdr_t *h = (const dp_state_hdr_t *)(blob + off);
          DP_REQUIRE_MSG (h->magic == DP_DLL_STATE_MAGIC,
                          "the offset names the live Dll's header");
          blob[off] ^= 0xFF;
        }
      dp_async_dsss_receiver_get_state (b, bb);
      DP_REQUIRE_MSG (memcmp (blob, bb, sz) != 0,
                      "the source's blob differs from a fresh twin's");
      DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID);
      dp_async_dsss_receiver_get_state (b, bb);
      dp_async_dsss_receiver_get_state (c, cb);
      DP_CHECK_MSG (memcmp (bb, cb, sz) == 0,
                    kind ? "a clobbered child header leaves the receiver as "
                           "it was"
                         : "a carrier refusal leaves the receiver as it was");
      free (blob);
      free (bb);
      free (cb);
      dp_async_dsss_receiver_destroy (a);
      dp_async_dsss_receiver_destroy (b);
      dp_async_dsss_receiver_destroy (c);
    }
  return 0;
}

static int
_test_carrier_config_is_a_reject_key (void)
{
  for (int key = 0; key <= 8; key++)
    {
      dp_async_dsss_receiver_state_t *a = _car_twin (key == 8 ? 45.0 : 38.77);
      dp_async_dsss_receiver_state_t *b = _car_twin (38.77);
      DP_REQUIRE (a && b);
      dp_carrier_nda_state_t *c = &a->car;
      switch (key)
        {
        case 1:
          DP_REQUIRE (dp_carrier_nda_set_update_period (c, 1.0) == DP_OK);
          break;
        case 2:
          DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, 0.0)
                      == DP_OK);
          break;
        case 3:
          DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 256.0,
                                                      2.0 * a->car_gamma)
                      == DP_OK);
          break;
        case 4:
          DP_REQUIRE (
              dp_carrier_nda_set_denominator (c, 1.0 / 128.0, a->car_gamma)
              == DP_OK);
          break;
        case 5:
          DP_REQUIRE (
              dp_carrier_nda_set_block_lock (c, a->car_blk + 1u, 1e-3, 2, 3)
              == DP_OK);
          break;
        case 6:
          DP_REQUIRE (dp_carrier_nda_set_bn (c, 0.5 * a->bn_carrier) == DP_OK);
          break;
        case 7:
          DP_REQUIRE (dp_loop_filter_configure (&c->lf, c->bn, 0.9, 1.0)
                      == DP_OK);
          c->lf.kp *= 0.15915494309189535;
          c->lf.ki *= 0.15915494309189535;
          c->zeta = 0.9;
          break;
        default:
          break;
        }
      const size_t sz = dp_async_dsss_receiver_state_bytes (a);
      /* Key 8 is refused by size, every other row by its carrier. */
      DP_CHECK ((sz == dp_async_dsss_receiver_state_bytes (b)) == (key != 8));
      void *blob = malloc (sz);
      dp_async_dsss_receiver_get_state (a, blob);
      const dp_carrier_nda_state_t before = b->car;
      const int rc = dp_async_dsss_receiver_set_state (b, blob);
      DP_CHECK_MSG (key == 0 ? rc == DP_OK : rc == DP_ERR_INVALID,
                    "a carrier the receiver did not build is refused");
      if (key != 0)
        DP_CHECK (b->car.bn == before.bn && b->car.t_upd == before.t_upd
                  && b->car.den_gamma == before.den_gamma);
      free (blob);
      dp_async_dsss_receiver_destroy (a);
      dp_async_dsss_receiver_destroy (b);
    }
  return 0;
}

/* The coast runs the carrier on its integrator. Locked at 70 dB-Hz on the
 * CODE7 fixture, then the emitter is cut (silence): both flags fall, the
 * receiver coasts, and on every period of the coast the carrier's NCO
 * command is exactly the integrator's frequency, integ / t_upd, with no
 * repeat of the held update's proportional step (dp_carrier_nda_steer()
 * spreads that step over one update; a coast that kept it would run a
 * frequency bias of kp e / t_upd for the whole dropout). Sabotage: drop
 * the hold on entering the coast -> red on the first coasting period. */
static int
_test_coast_runs_on_the_integrator (void)
{
  const size_t    sf = 7, spc = 4;
  const double    fs       = 1.0e6 * (double)spc;
  const double    sym_rate = 35714.29;
  const size_t    te       = sf * spc;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, fs / sym_rate, 0.0, 70.0, 3000,
                   te * 5 + 3, 7, &x, &n, &data);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (70.0, sym_rate, 1.0, false);
  DP_REQUIRE (rx != NULL);
  float _Complex *syms;
  (void)_stream (rx, x, n, te, &syms);
  free (syms);
  DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
  float _Complex *z        = calloc (te, sizeof *z);
  float _Complex *junk     = malloc (te * 8 * sizeof *junk);
  size_t          coasting = 0, held = 0;
  for (size_t k = 0; k < 4000; k++)
    {
      (void)dp_async_dsss_receiver_steps (rx, z, te, junk, te * 8);
      if (rx->car.coast)
        {
          coasting++;
          held += rx->car.ctl_cyc == rx->car.lf.integ / rx->car.t_upd;
        }
    }
  printf ("  coast: %zu coasting periods, %zu on the integrator alone\n",
          coasting, held);
  DP_CHECK (coasting > 0 && held == coasting);
  free (junk);
  free (z);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_reacquire_is_symbol_lock_alone (void)
{
  const size_t sf = 7, spc = 4;
  const double fs        = 1.0e6 * (double)spc;
  const double sym_rate  = 35714.29;
  const double tsym      = fs / sym_rate;
  const size_t te        = sf * spc;
  const size_t n_sym     = 6000;
  const size_t pre       = te * 5 + 3;
  const double cn0       = 70.0;
  const double confirm_s = 0.02;
  const double step_hz   = 20.0e3;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  const size_t    head = n / 6; /* locks in the first sixth */
  const size_t    tail = n - head;
  float _Complex *y    = malloc (tail * sizeof *y);
  for (size_t i = 0; i < tail; i++)
    y[i] = x[head + i]
           * (float _Complex)cexp (I * 2.0 * M_PI * step_hz * (double)i / fs);

  for (int reacquire = 1; reacquire >= 0; reacquire--)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx (cn0, sym_rate, confirm_s, reacquire != 0);
      DP_CHECK (rx != NULL);
      if (!rx)
        continue;
      float _Complex *syms;
      (void)_stream (rx, x, head, te, &syms);
      free (syms);
      DP_CHECK (dp_async_dsss_receiver_get_code_locked (rx) == 1);
      DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);

      int             searched = 0, lost = 0, code_held = 1;
      size_t          run = 0, longest = 0; /* symbol lock down, samples */
      float _Complex *junk = malloc (te * 8 * sizeof *junk);
      for (size_t pos = 0; pos < tail; pos += te)
        {
          size_t k            = tail - pos < te ? tail - pos : te;
          int    was_tracking = dp_async_dsss_receiver_get_tracking (rx);
          if (was_tracking && !dp_async_dsss_receiver_get_code_locked (rx))
            code_held = 0;
          (void)dp_async_dsss_receiver_steps (rx, y + pos, k, junk, te * 8);
          if (dp_async_dsss_receiver_get_tracking (rx)
              && !dp_async_dsss_receiver_get_symbol_locked (rx))
            {
              run += k;
              longest = run > longest ? run : longest;
            }
          else
            run = 0;
          int st = dp_async_dsss_receiver_status (rx).state;
          lost |= st == DP_ASYNC_DSSS_RX_LOST;
          searched |= st == DP_ASYNC_DSSS_RX_SEARCHING;
          if (searched)
            break; /* released: the claim is made */
        }
      free (junk);
      /* Code lock stayed up for as long as the receiver tracked: the
       * release, when it came, was on symbol lock alone. */
      DP_CHECK (code_held == 1);
      DP_CHECK (lost == 0);
      if (reacquire)
        DP_CHECK (searched == 1);
      else
        {
          DP_CHECK (searched == 0);
          DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
          /* The case itself, measured on the run that never released:
           * symbol lock down unbroken for longer than the interval (about
           * 0.138 s against 0.02 s), with code lock up throughout. */
          DP_CHECK (longest > (size_t)llround (confirm_s * fs));
          printf ("reacquire symbol-lock-alone: symbol lock down %.4f s "
                  "unbroken, interval %.3f s\n",
                  (double)longest / fs, confirm_s);
        }
      dp_async_dsss_receiver_destroy (rx);
    }
  free (y);
  free (x);
  free (data);
  return 0;
}

/* reacquire's clock restarts on symbol lock: the emitter cut four times
 * for 0.02 s each, against a 0.03 s interval, with 0.04 s of signal between
 * cuts for the loops to re-lock. The cuts add to 0.08 s, so a clock that
 * accumulated instead of restarting would release; a clock that restarts
 * on every re-lock never reaches the interval and never does. The test
 * also requires that symbol lock really dropped in at least two of the
 * cuts, or the clock would never have counted and the claim would be
 * vacuous. Sabotage: drop the restart -> red. */
static int
_test_reacquire_clock_restarts_on_lock (void)
{
  const size_t sf = 7, spc = 4;
  const double fs        = 1.0e6 * (double)spc;
  const double sym_rate  = 35714.29;
  const double tsym      = fs / sym_rate;
  const size_t te        = sf * spc;
  const size_t n_sym     = 11000;
  const size_t pre       = te * 5 + 3;
  const double cn0       = 70.0;
  const double confirm_s = 0.03;
  const size_t head      = (size_t)(0.05 * fs); /* lock first */
  const size_t off_n     = (size_t)(0.02 * fs);
  const size_t on_n      = (size_t)(0.04 * fs);
  const int    cuts      = 4;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  const size_t span = head + (size_t)cuts * (off_n + on_n);
  DP_CHECK (n >= span);
  float _Complex *noise = _noise_tail (off_n, fs, cn0, 31);
  /* The emitter off in each cut: noise alone over the capture's time, so
     the signal resumes where it would have been. */
  for (int c = 0; c < cuts; c++)
    {
      size_t at = head + (size_t)c * (off_n + on_n);
      memcpy (x + at, noise, off_n * sizeof *x);
    }

  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, sym_rate, confirm_s, true);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (noise);
      free (x);
      free (data);
      return 1;
    }
  float _Complex *junk       = malloc (te * 8 * sizeof *junk);
  int             dropped[4] = { 0, 0, 0, 0 }, searched = 0, locked_head = 0;
  for (size_t pos = 0; pos < span; pos += te)
    {
      size_t k = span - pos < te ? span - pos : te;
      (void)dp_async_dsss_receiver_steps (rx, x + pos, k, junk, te * 8);
      if (pos + k <= head)
        locked_head = dp_async_dsss_receiver_get_symbol_locked (rx);
      else if (dp_async_dsss_receiver_status (rx).state
               == DP_ASYNC_DSSS_RX_SEARCHING)
        searched = 1;
      else if (!dp_async_dsss_receiver_get_symbol_locked (rx))
        {
          size_t c = (pos - head) / (off_n + on_n);
          if (c < 4)
            dropped[c] = 1;
        }
    }
  free (junk);
  DP_CHECK (locked_head == 1);
  DP_CHECK (dropped[0] + dropped[1] + dropped[2] + dropped[3] >= 2);
  DP_CHECK (searched == 0); /* never released: the clock restarted */
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  dp_async_dsss_receiver_destroy (rx);
  free (noise);
  free (x);
  free (data);
  return 0;
}

/* doppler#2414: configure_chain_raw() on a tracking receiver re-seeds the
 * rebuilt chain from the carrier status() reports, the pre-despread loop's,
 * and not from the demodulator's, which is 0. This fixture's
 * fast carrier loop pulls a chain rebuilt at 0 back in up to 12 kHz
 * (measured at 3, 8 and 12 kHz), so the carrier is 16 kHz, where the
 * re-seed from 0 lost lock and read -7.8 kHz. Locked, retuned onto
 * the same grid, streamed on: still symbol locked, still decoding, still
 * reading ~16 kHz. Sabotage: re-seed from 0 -> red. */
static int
_test_configure_chain_raw_keeps_the_carrier (void)
{
  const size_t sf = 7, spc = 4;
  const double fs         = 1.0e6 * (double)spc;
  const double sym_rate   = 35714.29;
  const double tsym       = fs / sym_rate;
  const size_t te         = sf * spc;
  const size_t n_sym      = 2000;
  const size_t pre        = te * 5 + 3;
  const double cn0        = 70.0;
  const double carrier_hz = 16000.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, carrier_hz, cn0, n_sym, pre, 7,
                   &x, &n, &data);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
      20000.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (x);
      free (data);
      return 1;
    }
  const size_t    half = n / 2;
  float _Complex *syms;
  (void)_stream (rx, x, half, te, &syms);
  free (syms);
  DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
  DP_CHECK (fabs (dp_async_dsss_receiver_status (rx).doppler_hz - carrier_hz)
            < 100.0);

  const double before = dp_async_dsss_receiver_status (rx).doppler_hz;
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (
                rx, 4, 8, (int)dp_async_dsss_receiver_get_n (rx))
            == 0);
  /* The rebuilt chain starts where the old one was: the carrier carried
     across. */
  DP_CHECK (fabs (dp_async_dsss_receiver_status (rx).doppler_hz - before)
            < 1.0);
  size_t n_syms = _stream (rx, x + half, n - half, te, &syms);
  DP_CHECK (n_syms > 100);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
  DP_CHECK (fabs (dp_async_dsss_receiver_status (rx).doppler_hz - carrier_hz)
            < 100.0);
  /* The rebuilt chain decodes, not just reads locked: EVM over the last
     half, measured -8.0 dB re-seeded from the sum, -1.3 dB from the
     residual (a BER needs the data's alignment, which a mid-capture
     stream does not start at). */
  DP_CHECK (dp_test_evm_db_hard (syms + n_syms / 2, n_syms - n_syms / 2)
            < -5.0);
  free (syms);
  dp_async_dsss_receiver_destroy (rx);
  free (x);
  free (data);
  return 0;
}

/* doppler#3063: configure_chain_raw() on a tracking receiver whose chain is
 * carrying part of a period re-seeds from the phase at the stream's next
 * sample. The live chain runs whole periods and holds the rest; the rebuild
 * drops what it held, so the new chain's first sample is the stream's next,
 * and the phase the rebuild starts from must be that sample's, not the old
 * Dll's (the phase of the first held sample). Fed in odd-sized blocks so the
 * carry is not 0 at the rebuild (asserted), the phase read before and after
 * the rebuild is the same, and the chain stays locked and decodes after it.
 * Sabotage: re-seed from dp_dll_get_code_phase() -> the phase jumps by the
 * carry, which the equality trips (here the jump is a few chips of a
 * 7-chip code, inside the Dll's pull-in, so lock alone would not show
 * it). */
static int
_test_configure_chain_raw_keeps_the_phase (void)
{
  const size_t sf = 7, spc = 4;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29;
  const double tsym     = fs / sym_rate;
  const size_t te       = sf * spc;
  const size_t n_sym    = 2000;
  const size_t pre      = te * 5 + 3;
  const double cn0      = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 2000.0, cn0, n_sym, pre, 7, &x,
                   &n, &data);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, fs, 2, cn0, 1e-2, 0.9, 20000.0, 4, 8, 0, 0.5,
      4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true, -1, 0,
      0.0);
  DP_REQUIRE (rx != NULL);
  /* 13-sample blocks: never a whole period (28), so the chain carries. */
  size_t          half = n / 2;
  float _Complex *syms;
  (void)_stream (rx, x, half, 13, &syms);
  free (syms);
  while (rx->car_carry_len == 0 && half < n)
    {
      float _Complex none[1];
      (void)dp_async_dsss_receiver_steps (rx, x + half, 1, none, 0);
      half++;
    }
  DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
  DP_CHECK (rx->car_carry_len > 0);
  const double before = dp_async_dsss_receiver_get_chip_phase (rx);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (
                rx, 4, 8, (int)dp_async_dsss_receiver_get_n (rx))
            == 0);
  DP_CHECK (rx->car_carry_len == 0);
  DP_CHECK_MSG (fabs (dp_async_dsss_receiver_get_chip_phase (rx) - before)
                    < 1e-9,
                "the rebuild starts from the stream's next sample's phase");
  size_t n_syms = _stream (rx, x + half, n - half, 13, &syms);
  DP_CHECK (n_syms > 100);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
  DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);
  DP_CHECK (dp_test_evm_db_hard (syms + n_syms / 2, n_syms - n_syms / 2)
            < -5.0);
  free (syms);
  dp_async_dsss_receiver_destroy (rx);
  free (x);
  free (data);
  return 0;
}

/* doppler#2395: the call in which the refine decides stops folding code
 * periods into the refine at the decision. The rest of that call is the
 * tracking chain's (steps() hands it the tail), so folding it into the
 * refine as well paid for those samples twice. One capture, two receivers:
 * one fed a code period a call, one fed the whole capture in a single
 * call. Each refine processes the same number of periods (within one, the
 * carry's alignment); before the fix the single call folded every period
 * it held. Both decode. Sabotage: drop the loop's decided test -> red. */
static int
_test_refine_stops_at_its_decision (void)
{
  const size_t sf = 7, spc = 4;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29;
  const double tsym     = fs / sym_rate;
  const size_t te       = sf * spc;
  const size_t n_sym    = 400;
  const size_t pre      = te * 5 + 3;
  const double cn0      = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  dp_async_dsss_receiver_state_t *chunked
      = _searching_rx (cn0, sym_rate, 0.0, false);
  dp_async_dsss_receiver_state_t *whole
      = _searching_rx (cn0, sym_rate, 0.0, false);
  DP_CHECK (chunked != NULL && whole != NULL);
  if (chunked && whole)
    {
      float _Complex *s1, *s2;
      size_t          n1 = _stream (chunked, x, n, te, &s1);
      size_t          n2 = _stream (whole, x, n, n, &s2);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (chunked) == 1);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (whole) == 1);
      uint64_t pc = chunked->refine_periods, pw = whole->refine_periods;
      DP_CHECK (pc > 0);
      DP_CHECK ((pc > pw ? pc - pw : pw - pc) <= 1);
      /* Before the fix the single call folded the whole capture's worth. */
      DP_CHECK (pw < (uint64_t)(n / te) / 2);
      /* Same symbols, bit for bit: the fix moves cost, not output. */
      DP_CHECK (n1 == n2 && n1 > 20);
      DP_CHECK (n1 == n2 && memcmp (s1, s2, n1 * sizeof *s1) == 0);
      DP_CHECK (dp_dsss_sync_ber (s1, n1, data, n_sym + 4) < 0.05);
      free (s1);
      free (s2);
    }
  if (chunked)
    dp_async_dsss_receiver_destroy (chunked);
  if (whole)
    dp_async_dsss_receiver_destroy (whole);
  free (x);
  free (data);
  return 0;
}

/* set_refine_min_blocks() is a mutator, so its value travels in the blob
 * (#2022, v9): a searching receiver given a non-default refine floor, then
 * serialized, restores into a default-built one with that floor. Sabotage:
 * leave it out of the blob -> red.
 */
static int
_test_refine_min_blocks_travels (void)
{
  const double                    sym_rate = 35714.29, cn0 = 70.0;
  dp_async_dsss_receiver_state_t *a
      = _searching_rx (cn0, sym_rate, 0.0, false);
  dp_async_dsss_receiver_state_t *b
      = _searching_rx (cn0, sym_rate, 0.0, false);
  DP_CHECK (a != NULL && b != NULL);
  if (a && b)
    {
      const size_t floor0 = a->refine_min_blocks;
      DP_CHECK (dp_async_dsss_receiver_set_refine_min_blocks (a, floor0 + 5)
                == DP_OK);
      size_t cb   = dp_async_dsss_receiver_state_bytes (a);
      void  *blob = malloc (cb);
      dp_async_dsss_receiver_get_state (a, blob);
      DP_CHECK (b->refine_min_blocks == floor0);
      DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_OK);
      DP_CHECK (b->refine_min_blocks == floor0 + 5);
      free (blob);
    }
  if (a)
    dp_async_dsss_receiver_destroy (a);
  if (b)
    dp_async_dsss_receiver_destroy (b);

  return 0;
}

/* A hand-off that never locks is released (#2461 #76, #78): the release
 * clock runs from the first tracking sample, before either flag has come
 * up, so a track on noise -- a false alarm nothing refused before it was
 * tracked -- is let go. The receiver is seeded onto noise alone, at NO_FINE_*:
 * it has no fine hand-over, so the seed is tracked unconfirmed, where an
 * receiver with one would refuse it (#3791). Required: it is that first seed
 * the receiver tracks, with nothing refused before it. Without reacquire it
 * reaches lost; with reacquire it goes back to searching and never reads lost.
 * The precondition is asserted too: each reached tracking, on noise, with no
 * flag up, before it let go. And it is let go on time, as the header says
 * ("released the same way as an emitter that leaves"): the samples fed since
 * tracking began, counted here from the status record's state_samples at the
 * first tracking read, land in (L, L + chunk] at the release, L =
 * fade_hold_samples plus the symbol lock's run of blocks -- #15's bound.
 * Sabotages: start the clock only once a flag has been up -> red; release a
 * never-locked track 8x late -> red. */
static int
_test_a_handoff_that_never_locks_is_released (void)
{
  const size_t sf = 7, spc = 4;
  const double fs        = 1.0e6 * (double)spc;
  const double sym_rate  = 35714.29;
  const double cn0       = 70.0;
  const double confirm_s = 0.02;
  const size_t n         = (size_t)(0.5 * fs);
  const size_t chunk     = 1024;
  (void)sf;
  float _Complex *noise = _noise_tail (n, fs, cn0, 7);
  float _Complex *junk  = malloc (chunk * 8 * sizeof *junk);

  /* rows: plain, reacquire */
  for (int row = 0; row < 2; row++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx_est (0, cn0, sym_rate, confirm_s, row == 1);
      DP_REQUIRE (rx != NULL);
      DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
      int      tracked = 0, any_flag = 0, lost = 0, searched_after = 0;
      uint64_t since_track = 0; /* samples fed since tracking began */
      for (size_t pos = 0; pos < n; pos += chunk)
        {
          size_t k = n - pos < chunk ? n - pos : chunk;
          (void)dp_async_dsss_receiver_steps (rx, noise + pos, k, junk,
                                              chunk * 8);
          int st = dp_async_dsss_receiver_status (rx).state;
          if (tracked)
            since_track += k;
          if (st == DP_ASYNC_DSSS_RX_TRACKING)
            {
              if (!tracked)
                {
                  const dp_async_dsss_receiver_status_t s0
                      = dp_async_dsss_receiver_status (rx);
                  since_track = s0.state_samples;
                  DP_REQUIRE (s0.refused_hits == 0); /* the seed given */
                }
              tracked = 1;
              any_flag |= dp_async_dsss_receiver_get_code_locked (rx)
                          | dp_async_dsss_receiver_get_symbol_locked (rx);
            }
          lost |= st == DP_ASYNC_DSSS_RX_LOST;
          if (tracked && st == DP_ASYNC_DSSS_RX_SEARCHING)
            searched_after = 1;
          if (lost || searched_after)
            break;
        }
      DP_CHECK (tracked == 1);  /* the precondition: it held a track */
      DP_CHECK (any_flag == 0); /* on noise, with no flag ever up */
      if (row == 1)
        {
          DP_CHECK (searched_after == 1);
          DP_CHECK (lost == 0);
        }
      else
        DP_CHECK (lost == 1);
      const uint64_t L
          = rx->fade_hold_samples
            + (uint64_t)ceil (rx->sym_up * rx->sym_blk * fs / sym_rate);
      DP_CHECK (since_track > L);
      DP_CHECK (since_track <= L + (uint64_t)chunk);
      dp_async_dsss_receiver_destroy (rx);
    }
  free (junk);
  free (noise);
  return 0;
}

/* The plain rule's clock restarts when a flag comes back (#2461 #16): its
 * release needs BOTH flags down without a break. The emitter cut four
 * times for 0.02 s against a 0.03 s interval, 0.04 s of signal between for
 * the loops to re-lock; the cuts add to 0.08 s, so a clock that
 * accumulated would release, and one that restarts on a returning flag
 * never does. Requires that both flags really dropped together in at least
 * two cuts, or the clock never counted. Sabotage: drop the restart -> red. */
static int
_test_plain_clock_restarts_on_a_flag (void)
{
  const size_t sf = 7, spc = 4;
  const double fs        = 1.0e6 * (double)spc;
  const double sym_rate  = 35714.29;
  const double tsym      = fs / sym_rate;
  const size_t te        = sf * spc;
  const size_t n_sym     = 11000;
  const size_t pre       = te * 5 + 3;
  const double cn0       = 70.0;
  const double confirm_s = 0.03;
  const size_t head      = (size_t)(0.05 * fs);
  const size_t off_n     = (size_t)(0.02 * fs);
  const size_t on_n      = (size_t)(0.04 * fs);
  const int    cuts      = 4;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  const size_t span = head + (size_t)cuts * (off_n + on_n);
  DP_CHECK (n >= span);
  float _Complex *noise = _noise_tail (off_n, fs, cn0, 31);
  for (int c = 0; c < cuts; c++)
    memcpy (x + head + (size_t)c * (off_n + on_n), noise, off_n * sizeof *x);

  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, sym_rate, confirm_s, false);
  DP_CHECK (rx != NULL);
  if (rx)
    {
      float _Complex *junk    = malloc (te * 8 * sizeof *junk);
      int             both[4] = { 0, 0, 0, 0 }, lost = 0;
      int             locked_head = 0;
      for (size_t pos = 0; pos < span; pos += te)
        {
          size_t k = span - pos < te ? span - pos : te;
          (void)dp_async_dsss_receiver_steps (rx, x + pos, k, junk, te * 8);
          if (pos + k <= head)
            locked_head = dp_async_dsss_receiver_get_symbol_locked (rx);
          else
            {
              lost |= dp_async_dsss_receiver_get_lost (rx);
              if (dp_async_dsss_receiver_get_tracking (rx)
                  && !dp_async_dsss_receiver_get_code_locked (rx)
                  && !dp_async_dsss_receiver_get_symbol_locked (rx))
                {
                  size_t c = (pos - head) / (off_n + on_n);
                  if (c < 4)
                    both[c] = 1;
                }
            }
        }
      free (junk);
      DP_CHECK (locked_head == 1);
      DP_CHECK (both[0] + both[1] + both[2] + both[3] >= 2);
      DP_CHECK (lost == 0);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
      dp_async_dsss_receiver_destroy (rx);
    }
  free (noise);
  free (x);
  free (data);
  return 0;
}

/* The symbol-lock detector, symbol by symbol (#2461 #36, #129, #130): the
 * metric is sum(I^2 - Q^2) / sum(I^2 + Q^2) over disjoint blocks of sym_blk
 * emitted symbols from a fresh chain, held between blocks; `symbol_locked`
 * declares after sym_up blocks in a row strictly above the threshold and
 * drops after sym_down strictly below. The test recomputes the metric
 * from the symbols steps() returned with its own arithmetic and replays
 * the counts with its own counters -- not the library's step or lockdet
 * -- and holds the receiver's per-symbol telemetry (rx.sym.lock,
 * rx.sym.locked) to both, over a signal that locks and a noise tail that
 * drops it (fade_hold_s 0, so the track rides on). It requires the
 * lock to rise AND fall. A locked metric reads near +1 there, and
 * `demod_carrier_locked` is the same flag throughout. Sabotage: declare at
 * sym_up - 1, or emit the records once a call -> red. */
static int
_test_symbol_lock_detector_symbol_by_symbol (void)
{
  const size_t sf = 7, spc = 4;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29;
  const double tsym     = fs / sym_rate;
  const size_t te       = sf * spc;
  const size_t n_sym    = 800;
  const size_t pre      = te * 5 + 3;
  const double cn0      = 70.0;
  const size_t tail_n   = (size_t)(0.02 * fs);

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  float _Complex                 *off = _noise_tail (tail_n, fs, cn0, 5);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, sym_rate, 0.0, false);
  dp_tlm_t *t = dp_tlm_create (1 << 18);
  DP_REQUIRE (rx != NULL && t != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, NULL, 1) == 0);
  dp_tlm_every_event (t);
  float _Complex *s1, *s2;
  size_t          n1 = _stream (rx, x, n, te, &s1);
  size_t          n2 = _stream (rx, off, tail_n, te, &s2);
  const size_t    ns = n1 + n2;
  float _Complex *sy = malloc (ns * sizeof *sy);
  memcpy (sy, s1, n1 * sizeof *sy);
  memcpy (sy + n1, s2, n2 * sizeof *sy);

  const int     id_lock   = dp_tlm_probe_id (t, "rx.sym.lock");
  const int     id_locked = dp_tlm_probe_id (t, "rx.sym.locked");
  dp_tlm_rec_t *recs      = malloc ((1u << 18) * sizeof *recs);
  const size_t  n_rec     = dp_tlm_read (t, 1u << 18, recs, 1u << 18);
  float        *metric    = malloc (ns * sizeof *metric);
  float        *flag      = malloc (ns * sizeof *flag);
  size_t        nm = 0, nf = 0;
  for (size_t j = 0; j < n_rec; j++)
    {
      if (recs[j].probe == id_lock && nm < ns)
        metric[nm++] = recs[j].value;
      else if (recs[j].probe == id_locked && nf < ns)
        flag[nf++] = recs[j].value;
    }
  DP_CHECK (nm == ns && nf == ns);

  /* The rule, independently: the block's sums, the ratio, the counts. */
  const double thr = dp_async_dsss_receiver_status (rx).lock_threshold;
  double       num = 0.0, den = 0.0, m = 0.0;
  size_t       in_blk = 0;
  int          locked = 0, rose = 0, fell = 0, mismatch = 0;
  unsigned     cnt  = 0;
  double       peak = -1.0;
  for (size_t i = 0; i < ns && i < nm && i < nf; i++)
    {
      double re = crealf (sy[i]), im = cimagf (sy[i]);
      num += re * re - im * im;
      den += re * re + im * im;
      const int looked = ++in_blk == rx->sym_blk;
      if (looked)
        m = num / den, num = den = 0.0, in_blk = 0;
      if (fabs (m - (double)metric[i]) > 1e-5)
        mismatch++;
      if (looked && !locked)
        {
          cnt = m > thr ? cnt + 1 : 0;
          if (cnt >= rx->sym_up)
            locked = 1, cnt = 0, rose = 1;
        }
      else if (looked)
        {
          cnt = m < thr ? cnt + 1 : 0;
          if (cnt >= rx->sym_down)
            locked = 0, cnt = 0, fell = 1;
        }
      if ((float)locked != flag[i])
        mismatch++;
      if (locked && m > peak)
        peak = m;
    }
  DP_CHECK (mismatch == 0);
  DP_CHECK (rose == 1 && fell == 1); /* the replay was exercised both ways */
  DP_CHECK (peak > 0.9);             /* a locked metric reads near +1 */
  DP_CHECK (thr
            == dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_SYM_LOCK_PFA,
                                       (int)rx->sym_blk));
  free (recs);
  free (metric);
  free (flag);
  free (sy);
  free (s1);
  free (s2);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  free (off);
  free (x);
  free (data);
  return 0;
}

/* What each state emits, and destroy(NULL) (#2461 #110, #96). The
 * receiver emits nothing in a call it spends refining, and destroy(NULL) is
 * a no-op. It asserts its precondition (calls observed in the state).
 * Sabotage: emitting from the refine chain -> red. */
static int
_test_emission_by_state (void)
{
  const size_t sf = 7, spc = 4;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29;
  const double tsym     = fs / sym_rate;
  const size_t te       = sf * spc;
  const size_t n_sym    = 400;
  const size_t pre      = te * 5 + 3;
  const double cn0      = 70.0;

  dp_async_dsss_receiver_destroy (NULL); /* #96: safe, does nothing */

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  float _Complex *out = malloc (te * 8 * sizeof *out);

  /* Every call that ends refining emitted 0 (#110). */
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, sym_rate, 0.0, false);
  DP_REQUIRE (rx != NULL);
  int refining_calls = 0, refining_emitted = 0, tracked = 0;
  for (size_t pos = 0; pos + te <= n; pos += te)
    {
      size_t k = dp_async_dsss_receiver_steps (rx, x + pos, te, out, te * 8);
      if (dp_async_dsss_receiver_status (rx).state
          == DP_ASYNC_DSSS_RX_REFINING)
        {
          refining_calls++;
          refining_emitted += (int)k;
        }
      tracked |= dp_async_dsss_receiver_get_tracking (rx);
    }
  DP_CHECK (refining_calls > 0); /* precondition: it was seen refining */
  DP_CHECK (refining_emitted == 0);
  DP_CHECK (tracked == 1);
  dp_async_dsss_receiver_destroy (rx);

  free (out);
  free (x);
  free (data);
  return 0;
}

/* Output capacity (#2469): steps() never writes past max_out, and what does
 * not fit is held and delivered by the next call, in order -- no symbol is
 * dropped. Two receivers on one capture, one sample a call: B with out
 * sized by steps_max_out(), so it never holds, and A starved: each
 * sample's first call has no room and every retry ONE slot, called again
 * on the same sample until it consumes it, then with no input until
 * nothing is held. So every symbol A makes passes through the store. A's
 * stream equals B's symbol for symbol, a guard past max_out is never
 * written, and A did hold. (Capacity 1 alone never makes this receiver
 * hold: create() refuses a symbol shorter than a code period, and a call
 * it can take at capacity 1 makes one symbol at most, measured here. A call
 * that makes more than max_out is held to the store itself, in
 * test_dsss_receiver_core.c, _test_more_symbols_than_max_out().) Then a
 * third receiver never drains (max_out 0): once it holds, a call neither
 * consumes nor changes what is held, and a call with room delivers exactly
 * those symbols, B's first ones, and consumes again. Sabotages: discard the
 * held symbols -> A's stream is short, red; consume while holding -> the
 * never-draining receiver takes input, red; write one past max_out -> the
 * guard, red. */
static int
_test_output_capacity (void)
{
  const size_t sf = 7, spc = 4;
  const double fs = 1.0e6 * (double)spc;
  /* just under one symbol a code period: te = 28, a symbol 28.6 samples */
  const double    sym_rate = 140000.0;
  const double    tsym     = fs / sym_rate;
  const size_t    te       = sf * spc;
  const size_t    n_sym    = 400;
  const size_t    pre      = te * 5 + 3;
  const size_t    guard    = 16;
  float _Complex *x;
  size_t          n;
  double         *data;
  int             fails = 0;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, 70.0, n_sym, pre, 7, &x, &n,
                   &data);
  dp_async_dsss_receiver_state_t *a
      = _searching_rx (70.0, sym_rate, 0.0, false);
  dp_async_dsss_receiver_state_t *b
      = _searching_rx (70.0, sym_rate, 0.0, false);
  dp_async_dsss_receiver_state_t *c
      = _searching_rx (70.0, sym_rate, 0.0, false);
  DP_REQUIRE (a != NULL && b != NULL && c != NULL);
  const size_t    capb = dp_async_dsss_receiver_steps_max_out (b, 1);
  const size_t    most = 2 * n_sym + capb;
  float _Complex *ob   = malloc (capb * sizeof *ob);
  float _Complex *oa   = malloc ((1 + guard) * sizeof *oa);
  float _Complex *sa   = malloc (most * sizeof *sa);
  float _Complex *sb   = malloc (most * sizeof *sb);
  DP_REQUIRE (ob && oa && sa && sb);
  size_t la = 0, lb = 0;
  int    held = 0, wrote_past = 0;
  for (size_t g = 0; g < guard; g++)
    oa[1 + g] = 12345.0f;
  for (size_t pos = 0; pos < n; pos++)
    {
      const size_t kb = dp_async_dsss_receiver_steps (b, x + pos, 1, ob, capb);
      DP_REQUIRE (lb + kb <= most);
      memcpy (sb + lb, ob, kb * sizeof *ob);
      lb += kb;
      /* A sample's first call has no room, so whatever it makes is held;
         each retry has one slot, delivering a held symbol, until the store
         is empty and the sample is taken. */
      size_t tries = 0;
      do
        {
          const size_t ka = dp_async_dsss_receiver_steps (a, x + pos, 1, oa,
                                                          tries++ ? 1 : 0);
          DP_REQUIRE (la + ka <= most);
          memcpy (sa + la, oa, ka * sizeof *oa);
          la += ka;
          held |= a->hold_len > 0;
        }
      while (dp_async_dsss_receiver_get_consumed (a) == 0);
    }
  /* Then empty calls: what is still held comes out, one at a time. */
  size_t ka;
  while ((ka = dp_async_dsss_receiver_steps (a, x, 0, oa, 1)) > 0)
    {
      DP_REQUIRE (la + ka <= most);
      memcpy (sa + la, oa, ka * sizeof *oa);
      la += ka;
    }
  for (size_t g = 0; g < guard; g++)
    wrote_past |= oa[1 + g] != 12345.0f;
  DP_CHECK_MSG (held, "at capacity 1, a call held symbols (the premise)");
  DP_CHECK_MSG (la == lb && memcmp (sa, sb, lb * sizeof *sa) == 0,
                "held and delivered in order: A's stream is B's");
  if (la != lb)
    DP_TEST_ERR ("  A gave %zu symbols, B %zu\n", la, lb);
  DP_CHECK_MSG (wrote_past == 0, "nothing is written past max_out");
  DP_CHECK (lb > n_sym * 3 / 4);

  /* Never draining: max_out 0 until it holds, then once more. */
  size_t pos = 0;
  while (pos < n && c->hold_len == 0)
    (void)dp_async_dsss_receiver_steps (c, x + pos++, 1, oa, 0);
  DP_REQUIRE (c->hold_len > 0);
  const size_t was = c->hold_len;
  DP_CHECK (dp_async_dsss_receiver_steps (c, x + pos, 1, oa, 0) == 0);
  DP_CHECK_MSG (dp_async_dsss_receiver_get_consumed (c) == 0
                    && c->hold_len == was,
                "held, a call of no room takes nothing and keeps the hold");
  const size_t    capc = dp_async_dsss_receiver_steps_max_out (c, 1);
  float _Complex *oc   = malloc (capc * sizeof *oc);
  DP_REQUIRE (oc && capc >= was);
  const size_t kc = dp_async_dsss_receiver_steps (c, x + pos, 1, oc, capc);
  DP_CHECK_MSG (kc >= was && memcmp (oc, sb, was * sizeof *oc) == 0,
                "a call with room delivers the held symbols first, in order");
  DP_CHECK_MSG (dp_async_dsss_receiver_get_consumed (c) == 1,
                "and consumes again");
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  dp_async_dsss_receiver_destroy (c);
  free (oc);
  free (oa);
  free (ob);
  free (sa);
  free (sb);
  free (x);
  free (data);
  return fails;
}

/* Held symbols ride the blob (#2469): a receiver holding symbols, restored
 * into a twin, delivers the same stream as the original from there on --
 * the held ones first. The store is a fixed size, padded like the carry,
 * so the blob keeps one size per object, and a blob claiming more held
 * symbols than the store holds is refused with the twin untouched.
 * Sabotages: leave the store out of get_state/set_state -> the twin's
 * stream lacks the held symbols, red; drop the hold_len check -> the
 * oversized count is accepted, red. */
static int
_test_held_symbols_round_trip (void)
{
  const size_t    sf = 7, spc = 4;
  const double    fs       = 1.0e6 * (double)spc;
  const double    sym_rate = 140000.0;
  const size_t    te       = sf * spc;
  float _Complex *x;
  size_t          n;
  double         *data;
  int             fails = 0;
  dp_dsss_capture (CODE7, sf, spc, fs, fs / sym_rate, 0.0, 70.0, 300,
                   te * 5 + 3, 7, &x, &n, &data);
  dp_async_dsss_receiver_state_t *a
      = _searching_rx (70.0, sym_rate, 0.0, false);
  dp_async_dsss_receiver_state_t *b
      = _searching_rx (70.0, sym_rate, 0.0, false);
  DP_REQUIRE (a != NULL && b != NULL);
  /* Starved (max_out 0) until it holds, then a couple more symbols' worth
     so the store holds several. */
  float _Complex none[1];
  size_t pos = 0;
  while (pos < n && a->hold_len < 2)
    {
      (void)dp_async_dsss_receiver_steps (a, x + pos, 1, none, 0);
      pos += dp_async_dsss_receiver_get_consumed (a);
      if (a->hold_len && !dp_async_dsss_receiver_get_consumed (a))
        break; /* holding: a no-room call takes nothing more */
    }
  DP_REQUIRE (a->hold_len > 0);
  const size_t sz = dp_async_dsss_receiver_state_bytes (a);
  DP_CHECK_MSG (sz == dp_async_dsss_receiver_state_bytes (b),
                "one size per object, holding or not");
  uint8_t *blob = malloc (sz);
  DP_REQUIRE (blob);
  dp_async_dsss_receiver_get_state (a, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_OK);
  DP_CHECK (b->hold_len == a->hold_len);
  /* From here both see the same calls: the same stream comes out. */
  const size_t    cap = dp_async_dsss_receiver_steps_max_out (a, te);
  float _Complex *oa  = malloc (cap * sizeof *oa);
  float _Complex *ob  = malloc (cap * sizeof *ob);
  DP_REQUIRE (oa && ob);
  size_t total = 0;
  for (; pos + te <= n; pos += te)
    {
      const size_t ka = dp_async_dsss_receiver_steps (a, x + pos, te, oa, cap);
      const size_t kb = dp_async_dsss_receiver_steps (b, x + pos, te, ob, cap);
      if (ka != kb || memcmp (oa, ob, ka * sizeof *oa) != 0)
        fails++;
      total += ka;
    }
  DP_CHECK_MSG (fails == 0, "the twin delivers the original's stream");
  DP_CHECK (total > 0);
  /* A count past the store is refused, the twin as it was. */
  dp_async_dsss_receiver_get_state (a, blob);
  dp_async_dsss_receiver_extra_t *ex
      = (dp_async_dsss_receiver_extra_t *)(blob + sizeof (dp_state_hdr_t));
  ex->hold_len        = (uint64_t)a->hold_cap + 1;
  const size_t before = b->hold_len;
  DP_CHECK_MSG (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID
                    && b->hold_len == before,
                "a held count past the store is refused");
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  free (blob);
  free (oa);
  free (ob);
  free (x);
  free (data);
  return fails;
}

/* A grid change waits for the store (the review of #3397): refused while
 * symbols are held, and once nothing is held the store is resized to the new
 * grid's bound. Sabotages: drop the refusal -> taken while holding, red;
 * skip the resize -> the old grid's capacity, red. */
static int
_test_a_grid_change_waits_for_the_store (void)
{
  const size_t    sf = 7, spc = 4;
  const double    fs = 1.0e6 * (double)spc, sym_rate = 140000.0;
  float _Complex *x;
  size_t          n;
  double         *data;
  int             fails = 0;
  dp_dsss_capture (CODE7, sf, spc, fs, fs / sym_rate, 0.0, 70.0, 300,
                   sf * spc * 5 + 3, 7, &x, &n, &data);
  dp_async_dsss_receiver_state_t *a
      = _searching_rx (70.0, sym_rate, 0.0, false);
  DP_REQUIRE (a);
  float _Complex none[1];
  size_t pos = 0;
  while (pos < n && a->hold_len == 0)
    (void)dp_async_dsss_receiver_steps (a, x + pos++, 1, none, 0);
  DP_REQUIRE (a->hold_len > 0);
  const size_t was = a->hold_len, old_cap = a->hold_cap;
  /* sps moves the bound (the converter's ratio is proportional to it;
     segments cancels between the Dll's partials and the ratio) */
  const size_t seg = a->segments, sps = 2 * a->sps;
  const int    m = (int)dp_mpsk_rx_derive_m_out ((double)sps, 0);
  DP_CHECK_MSG (dp_async_dsss_receiver_configure_chain_raw (a, seg, sps, m)
                        == -1
                    && a->hold_len == was && a->sps == sps / 2,
                "a grid change is refused while symbols are held");
  const size_t    cap = dp_async_dsss_receiver_steps_max_out (a, 0);
  float _Complex *o   = malloc (cap * sizeof *o);
  DP_REQUIRE (o);
  DP_CHECK (dp_async_dsss_receiver_steps (a, x, 0, o, cap) == was);
  DP_REQUIRE (a->hold_len == 0);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (a, seg, sps, m) == 0);
  DP_CHECK (a->hold_cap != old_cap); /* the premise: the bound moved */
  DP_CHECK_MSG (a->hold_cap
                    == dp_async_dsss_receiver_steps_max_out (a, a->tsamps),
                "the store is resized to the new grid's bound");
  dp_async_dsss_receiver_destroy (a);
  free (o);
  free (x);
  free (data);
  return fails;
}

/* `differential` does not change what steps() returns (#2461 #70). It is
 * handed to the internal MpskReceiver, whose differential demap acts in its
 * bits() -- a hard decision this receiver does not offer: steps() returns
 * the soft symbols, before any demap. Pinned so the header can say so and
 * a caller knows the flag is inert here (#2471): two receivers that
 * differ only in `differential` give bit-identical symbols. Sabotage:
 * negate the output when differential is set -> red. */
static int
_test_differential_does_not_change_the_symbols (void)
{
  const size_t    sf = 7, spc = 4;
  const double    fs          = 1.0e6 * (double)spc;
  const double    sym_rate    = 35714.29;
  const double    tsym        = fs / sym_rate;
  const size_t    te          = sf * spc;
  const size_t    n_sym       = 300;
  const size_t    pre_silence = te * 5 + 3;
  const double    cn0         = 60.0;
  float _Complex *x, *syms[2];
  size_t          n, n_syms[2];
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 11,
                   &x, &n, &data);
  for (int d = 0; d < 2; d++)
    {
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          CODE7, 7, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
          0.0, 4, 8, d, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
          NULL, 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (rx != NULL);
      DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
      n_syms[d] = _stream (rx, x + pre_silence, n - pre_silence, te, &syms[d]);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);
      dp_async_dsss_receiver_destroy (rx);
    }
  DP_CHECK (n_syms[0] > 100);
  DP_CHECK (n_syms[0] == n_syms[1]);
  DP_CHECK (memcmp (syms[0], syms[1], n_syms[0] * sizeof *syms[0]) == 0);
  free (syms[0]);
  free (syms[1]);
  free (x);
  free (data);
  return 0;
}

/* doppler#4040: `locked` is all five flags, sync_locked waits for the timing
 * rate, and in a coast the carrier flag claims nothing (#3505). One flag at a
 * time is taken down by hand, and each alone must take the answer down. */
static int
_test_locked_is_all_five (void)
{
  const size_t sf = 7, spc = 4, te = sf * spc, pre = te * 5 + 3;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29, tsym = fs / sym_rate, cn0 = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, 4000, pre, 7, &x, &n,
                   &data);
  dp_async_dsss_receiver_state_t *rx = _searching_rx (cn0, sym_rate, 0, false);
  DP_REQUIRE (rx != NULL);
  DP_CHECK (dp_async_dsss_receiver_get_locked (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);

  float _Complex tmp[1024];
  /* The answer comes with the last flag, and not before the rate held. */
  size_t pos = pre, sym_at = 0, all_at = 0, early = 0;
  size_t track_at = 0, before = 0;
  for (; pos + te <= n / 2; pos += te)
    {
      const size_t got
          = dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
      if (dp_async_dsss_receiver_get_tracking (rx) && !track_at)
        track_at = pos;
      if (!all_at && !dp_async_dsss_receiver_get_locked (rx))
        before += got;
      const dp_async_dsss_receiver_status_t st
          = dp_async_dsss_receiver_status (rx);
      const int all = st.code_locked && st.carrier_locked
                      && st.demod_carrier_locked && st.symbol_locked
                      && st.sync_locked;
      DP_CHECK (st.locked == (all && st.state == DP_ASYNC_DSSS_RX_TRACKING));
      DP_CHECK (st.locked == dp_async_dsss_receiver_get_locked (rx));
      DP_CHECK (st.symbol_locked == st.demod_carrier_locked);
      DP_CHECK (!st.sync_locked
                || rx->rx->l.timing.settle_run
                       == rx->rx->l.timing.settle_need);
      early += rx->rx->l.timing.lock.locked && !st.sync_locked;
      if (st.symbol_locked && !sym_at)
        sym_at = pos;
      if (st.locked && !all_at)
        all_at = pos;
    }
  DP_CHECK (sym_at > 0 && all_at > sym_at);
  /* Every symbol comes out from the start of tracking, `locked` or not: by
     the time it reads 1 the caller has them all, to within the few the
     first periods fill the chain with. Held back until the lock, none. */
  const double sent = (double)(all_at - track_at) / tsym;
  printf ("symbols before locked: %zu of %.1f sent\n", before, sent);
  DP_CHECK (sent > 100.0 && fabs ((double)before - sent) < 5.0);
  DP_CHECK (early > 0); /* the eye was open and the flag waited */
  DP_REQUIRE (dp_async_dsss_receiver_get_locked (rx) == 1);

  int *const flag[]
      = { &rx->dll->lock.locked, &rx->car.lockdet.locked,
          &rx->rx->l.car_lock.locked, &rx->rx->l.timing.lock.locked,
          &rx->rx->l.timing.settled };
  for (size_t i = 0; i < sizeof flag / sizeof flag[0]; i++)
    {
      *flag[i] = 0;
      DP_CHECK (dp_async_dsss_receiver_get_locked (rx) == 0);
      *flag[i] = 1;
      DP_CHECK (dp_async_dsss_receiver_get_locked (rx) == 1);
    }

  /* A rate out of bounds holds the flag down for good: the count restarts. */
  const double keep        = rx->rx->l.timing.settle_rate;
  rx->rx->l.timing.settled = 0, rx->rx->l.timing.settle_run = 0,
  rx->rx->l.timing.settle_rate = -1.0;
  for (size_t i = 0; i < 400; i++, pos += te)
    (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  DP_CHECK (rx->rx->l.timing.lock.locked == 1
            && rx->rx->l.timing.settle_run == 0);
  DP_CHECK (dp_async_dsss_receiver_status (rx).sync_locked == 0);
  rx->rx->l.timing.settle_rate = keep;
  for (size_t i = 0; i < 4000 && pos + te <= n && !rx->rx->l.timing.settled;
       i++, pos += te)
    (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  DP_CHECK (dp_async_dsss_receiver_get_locked (rx) == 1);

  /* The signal stops: once coasting, no flag is left up. */
  const size_t    off   = (size_t)(0.03 * fs) / te * te;
  float _Complex *noise = _noise_tail (off, fs, cn0, 31);
  size_t          coast = 0, held_up = 0, unseen = 0;
  DP_CHECK (rx->car.lockdet.locked == 1); /* what a coast must drop */
  for (size_t p = 0; p < off; p += te)
    {
      (void)dp_async_dsss_receiver_steps (rx, noise + p, te, tmp, 1024);
      coast += rx->car.coast != 0;
      held_up += rx->car.coast
                 && dp_async_dsss_receiver_status (rx).carrier_locked;
      /* Nor does the hold keep its answer, or count on noise, while the
         timing lock has yet to see the loss. */
      if (rx->car.coast)
        DP_CHECK (!rx->rx->l.timing.settled
                  && rx->rx->l.timing.settle_run == 0);
      unseen += rx->car.coast && rx->rx->l.timing.lock.locked;
    }
  DP_CHECK (unseen > 0); /* the case: a coast under a timing lock still up */
  DP_CHECK (coast > 100 && held_up == 0);
  DP_CHECK (dp_async_dsss_receiver_get_locked (rx) == 0);

  free (noise);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* The settle hold, one rule at a time (doppler#4040): it counts transitions
 * and not symbols, a rate out of bounds restarts the count, a timing lock
 * that drops ends it, a new window sizes it again, and a blob carries both
 * the count and the answer. */
static int
_test_the_settle_hold (void)
{
  const size_t sf = 7, spc = 4, te = sf * spc, pre = te * 5 + 3;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29, tsym = fs / sym_rate, cn0 = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, 4000, pre, 7, &x, &n,
                   &data);
  dp_async_dsss_receiver_state_t *rx = _searching_rx (cn0, sym_rate, 0, false);
  dp_async_dsss_receiver_state_t *rx2
      = _searching_rx (cn0, sym_rate, 0, false);
  DP_REQUIRE (rx != NULL && rx2 != NULL);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  float _Complex tmp[1024];
  size_t pos = pre;
  for (; pos + te <= n / 2 && !rx->rx->l.timing.settled; pos += te)
    (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  DP_REQUIRE (rx->rx->l.timing.settled
              && rx->rx->l.timing.settle_run == rx->rx->l.timing.settle_need);

  /* The answer, carried by a blob. */
  const size_t   nb   = dp_async_dsss_receiver_state_bytes (rx);
  unsigned char *blob = dp_xmalloc (nb);
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_CHECK (rx2->rx->l.timing.settled == 0
            && rx2->rx->l.timing.settle_run == 0);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (rx2, blob) == DP_OK);
  DP_CHECK (rx2->rx->l.timing.settled == 1
            && rx2->rx->l.timing.settle_run == rx->rx->l.timing.settle_need);

  /* Transitions, not symbols: counted here from the symbols that came out.
     A rule too long to meet keeps the count running. */
  const uint32_t need      = rx->rx->l.timing.settle_need;
  rx->rx->l.timing.settled = 0, rx->rx->l.timing.settle_run = 0,
  rx->rx->l.timing.settle_need = 1000000u;
  uint32_t trans = 0, syms = 0;
  int      last = rx->rx->l.timing.settle_sign;
  for (size_t i = 0; i < 2000; i++, pos += te)
    {
      const size_t k
          = dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
      DP_REQUIRE (rx->rx->l.timing.lock.locked
                  && fabs (rx->rx->l.timing.lf.integ)
                         <= rx->rx->l.timing.settle_rate);
      for (size_t j = 0; j < k; j++)
        {
          const int sign = crealf (tmp[j]) < 0.0f ? -1 : 1;
          trans += sign != last;
          last = sign;
        }
      syms += (uint32_t)k;
    }
  DP_CHECK (trans > 100 && syms > trans + 100); /* the two differ */
  DP_CHECK (rx->rx->l.timing.settle_run == trans);

  /* A count under way, carried by a blob. The rule's length is not in it. */
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx2, blob) != DP_OK);
  rx->rx->l.timing.settle_run = need / 2;
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (rx2, blob) == DP_OK);
  DP_CHECK (rx2->rx->l.timing.settled == 0
            && rx2->rx->l.timing.settle_run == need / 2);
  DP_CHECK (rx2->rx->l.timing.settle_sign == rx->rx->l.timing.settle_sign);

  /* Out of bounds: the count under way starts again. In bounds, the control,
     it goes on. */
  const double keep = rx->rx->l.timing.settle_rate;
  (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  pos += te;
  DP_CHECK (rx->rx->l.timing.settle_run >= need / 2);
  rx->rx->l.timing.settle_rate = -1.0;
  (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  pos += te;
  DP_CHECK (rx->rx->l.timing.settle_run == 0);
  rx->rx->l.timing.settle_rate = keep;

  /* The timing lock drops: the answer does not survive it. */
  rx->rx->l.timing.settled = 1, rx->rx->l.timing.settle_run = need,
  rx->rx->l.timing.settle_need = need;
  (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  pos += te;
  DP_CHECK (rx->rx->l.timing.settled == 1);
  rx->rx->l.timing.lock.locked = 0;
  (void)dp_async_dsss_receiver_steps (rx, x + pos, te, tmp, 1024);
  DP_CHECK (rx->rx->l.timing.lock.locked == 0);
  DP_CHECK (rx->rx->l.timing.settled == 0 && rx->rx->l.timing.settle_run == 0);

  /* A window sizes the hold: the rule at 275 is not the rule at none, and
     taking the window away puts the first one back. */
  const size_t win[] = { 275, 0 };
  uint32_t     was   = rx->rx->l.timing.settle_need;
  for (size_t i = 0; i < 2; i++)
    {
      double   rate            = 0.0;
      uint32_t count           = 0;
      rx->rx->l.timing.settled = 1;
      DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx, win[i])
                  == DP_OK);
      DP_CHECK (dp_ratesync_settle_rule (0.005, 0.707, win[i], &rate, &count)
                == DP_OK);
      DP_CHECK (rx->rx->l.timing.settle_rate == rate
                && rx->rx->l.timing.settle_need == count);
      DP_CHECK (rx->rx->l.timing.settle_need != was
                && rx->rx->l.timing.settled == 0);
      was = rx->rx->l.timing.settle_need;
    }

  free (blob);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_receiver_destroy (rx2);
  return 0;
}

/* `locked` speaks of signals at or above cn0_dbhz (doppler#4040). The same
 * capture, 19 dB under what the receiver was told: it decodes, the symbol
 * flag is up, and `locked` reads 0. Told the truth, it reads 1. */
static int
_test_locked_is_a_statement_at_cn0 (void)
{
  const size_t sf = 7, spc = 4, te = sf * spc, pre = te * 5 + 3;
  const size_t n_sym    = 6000;
  const double fs       = 1.0e6 * (double)spc;
  const double sym_rate = 35714.29, tsym = fs / sym_rate, cn0 = 53.0;
  const double told[2] = { 72.0, 53.0 };

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre, 7, &x, &n,
                   &data);
  for (int k = 0; k < 2; k++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx (told[k], sym_rate, 0, false);
      DP_REQUIRE (rx != NULL);
      DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
      float _Complex *syms;
      const size_t    m   = _stream (rx, x + pre, n - pre, te, &syms);
      const double    ber = dp_dsss_sync_ber (syms, m, data, n_sym);
      const dp_async_dsss_receiver_status_t st
          = dp_async_dsss_receiver_status (rx);
      DP_CHECK (ber < 0.05);
      DP_CHECK (st.symbol_locked == 1);
      DP_CHECK (st.locked == (k == 1));
      printf ("  told %.0f at %.0f dB-Hz: ber %.4f sym %d code %d car %d "
              "demod %d sync %d locked %d\n",
              told[k], cn0, ber, st.symbol_locked, st.code_locked,
              st.carrier_locked, st.demod_carrier_locked, st.sync_locked,
              st.locked);
      free (syms);
      dp_async_dsss_receiver_destroy (rx);
    }
  free (x);
  free (data);
  return 0;
}

/* One flag down is a degrade, not a release (section 11.2): with the code
 * detector pinned to a threshold no statistic reaches, code lock drops on a
 * healthy signal while symbol lock holds -- and the release clock, which
 * needs BOTH down, must never run out. Nor does the code loop count as run on
 * the signal: the periods toward its settling (doppler#4055) are those with
 * the code flag up, and a down flag puts the count back to 0. Sabotage: count
 * with either flag up -> red. */
static int
_test_one_flag_down_is_a_degrade (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 4800; /* ~0.12 s of signal after the split  */
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;
  const double confirm_s   = 0.005; /* the 0.12 s that follow are 24x it */

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);

  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, 35714.29, confirm_s, false);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (x);
      free (data);
      return 1;
    }
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  const size_t    split = pre_silence + (size_t)(400.0 * tsym);
  float _Complex *syms;
  size_t          n_syms
      = _stream (rx, x + pre_silence, split - pre_silence, te, &syms);
  free (syms);
  DP_CHECK (n_syms > 20);
  DP_CHECK (dp_async_dsss_receiver_get_code_locked (rx) == 1);
  DP_CHECK (dp_async_dsss_receiver_get_symbol_locked (rx) == 1);

  /* Pin the code detector out of reach: it drops within its own down-count
   * and never comes back, while the symbol detector is untouched. */
  dp_async_dsss_receiver_configure_lock_raw (rx, 1e30, 1e30, 8, 0.1, 1, 1);

  size_t code_down_blocks = 0, sym_up_blocks = 0, blocks = 0;
  float _Complex tmp[1024];
  for (size_t pos = split; pos < n; pos += 1024)
    {
      size_t take = (pos + 1024 <= n) ? 1024 : n - pos;
      (void)dp_async_dsss_receiver_steps (rx, x + pos, take, tmp, 1024);
      blocks++;
      code_down_blocks += !dp_async_dsss_receiver_get_code_locked (rx);
      sym_up_blocks += dp_async_dsss_receiver_get_symbol_locked (rx);
      DP_CHECK (dp_async_dsss_receiver_get_lost (rx) == 0);
      if (dp_async_dsss_receiver_get_lost (rx))
        break;
    }
  /* The premise held: code lock was down for nearly all of it and symbol
   * lock up for all of it, over many hold times. */
  DP_CHECK ((double)(n - split) / fs > 5.0 * confirm_s);
  DP_CHECK (code_down_blocks > blocks * 9 / 10);
  DP_CHECK (sym_up_blocks == blocks);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rx) == 1);

  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* The blob round-trips: a seeded receiver's state resumes bit-for-bit
 * into another, and a receiver of another configuration refuses it. */
/* #1265: the refine's dwell is floored at refine_min_blocks and clamped to
   refine_max_n_blocks, with either estimator. CarrierAcquisition (NO_FINE_*):
   at 45 dB-Hz with the shipped margin det_n_noncoh sizes two blocks, and the
   default floor makes it seven. The fine estimate:
   its design here is 4 blocks, so the default floor binds too; the dwell is
   counted in code periods, the fewest that hold the blocks.
   Sabotage: drop the floor in adr_refine_dwell() -> CarrierAcquisition's dwell
   reads 2 and the fine dwells stay at the design's, red. */
static int
_test_refine_dwell_floor (void)
{
  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  /* A block is 16 symbols; a period 1,023 chips. */
  const double block_periods = 16.0 / 2700.0 * 5.0e6 / 1023.0;
  const size_t cap           = 100000;
  for (int fine = 1; fine >= 0; fine--)
    {
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9,
          fine ? 100.0 : NO_FINE_GOLD_HZ, 4, 8, 0, fine ? 0.5 : NO_FINE_DB, 4,
          14.0, 64, 8, false, cap, 2.5e9, 2.0, false, NULL, 0.0, true, -1, 0,
          0.0);
      DP_REQUIRE (rx != NULL && rx->fine_on == fine);
      DP_CHECK (rx->refine_min_blocks == DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS);
      /* The default floor, none, one above the design, one above the cap. */
      const size_t floors[4]  = { DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS, 0,
                                  rx->fine.blocks + 9, 10 * cap };
      size_t       blocks[4]  = { 0 };
      uint64_t     periods[4] = { 0 };
      for (int i = 0; i < 4; i++)
        {
          dp_async_dsss_receiver_reset (rx);
          DP_CHECK (
              dp_async_dsss_receiver_set_refine_min_blocks (rx, floors[i])
              == DP_OK);
          DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 45.0) == DP_OK);
          blocks[i]  = rx->ca ? rx->ca->dwell_target : 0;
          periods[i] = rx->refine_dwell_periods;
        }
      printf (
          "  refine dwell, fine %d, floors 7, 0, %zu, over the cap: blocks "
          "%zu %zu %zu %zu, periods %llu %llu %llu %llu (design %zu "
          "blocks)\n",
          fine, floors[2], blocks[0], blocks[1], blocks[2], blocks[3],
          (unsigned long long)periods[0], (unsigned long long)periods[1],
          (unsigned long long)periods[2], (unsigned long long)periods[3],
          rx->fine.blocks);
      if (!fine)
        {
          DP_CHECK (blocks[0] == DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS);
          DP_CHECK_MSG (blocks[1] < DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS,
                        "with the floor removed the detection sizing is "
                        "shorter -- the floor was binding");
          DP_CHECK (blocks[2] == floors[2] && blocks[3] == cap);
          DP_CHECK (!periods[0] && !periods[1] && !periods[2] && !periods[3]);
        }
      else
        {
          DP_REQUIRE (rx->fine.blocks < DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS);
          const double want[4]
              = { (double)DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS,
                  (double)rx->fine.blocks, (double)floors[2], (double)cap };
          for (int i = 0; i < 4; i++)
            DP_CHECK (periods[i] == (uint64_t)ceil (want[i] * block_periods));
          DP_CHECK (periods[2] > periods[0]);
        }
      dp_async_dsss_receiver_destroy (rx);
    }
  return 0;
}

/* The blob's carry region is the live carry, then zeros (#2076's sibling).
 * A restore fills the whole buffer with real samples at car_carry_len 0,
 * the state a completed period leaves behind; the next get_state, into a
 * poisoned blob, must ship none of them. Writing the whole buffer again
 * turns this red. */
static int
_test_carry_tail_is_zeros (void)
{
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 4.0 * 1.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4, 8,
      0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true,
      -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    return 1;
  const size_t cb    = dp_async_dsss_receiver_state_bytes (rx);
  const size_t carry = rx->tsamps * sizeof (float _Complex);
  /* What the writer packs after the carry, in its order
     (dp_async_dsss_receiver_state_bytes): the hand-over ring (v17), then
     the fine hand-over's sums (v23). */
  const size_t ring
      = (rx->refine_hist_cap + rx->fine_cap) * sizeof (float _Complex);
  unsigned char *blob = malloc (cb);
  unsigned char *back = malloc (cb);
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_CHECK (rx->car_carry_len == 0);
  for (size_t i = 0; i < rx->tsamps; i++)
    {
      const float re_im[2] = { (float)(i + 1), 0.5f };
      memcpy (blob + cb - ring - carry + i * sizeof re_im, re_im,
              sizeof re_im);
    }
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK);
  /* The restore really put real samples in the buffer: a set_state that
     read only car_carry_len samples would leave this test nothing to see. */
  size_t dirty = 0;
  for (size_t i = 0; i < carry; i++)
    dirty += ((const unsigned char *)rx->car_carry_buf)[i] != 0;
  DP_CHECK (dirty > 0);
  memset (back, 0xA5, cb);
  dp_async_dsss_receiver_get_state (rx, back);
  size_t nonzero = 0;
  for (size_t i = cb - ring - carry; i < cb; i++)
    nonzero += back[i] != 0;
  DP_CHECK (nonzero == 0);

  /* A live carry is 0..tsamps-1 samples, so a blob claiming tsamps is
     refused (offsetof on the public extra, checked against the live value
     before it is patched). */
  const size_t at = sizeof (dp_state_hdr_t)
                    + offsetof (dp_async_dsss_receiver_extra_t, car_carry_len);
  uint64_t     v;
  memcpy (&v, blob + at, sizeof v);
  DP_CHECK (v == 0);
  v = rx->tsamps - 1;
  memcpy (blob + at, &v, sizeof v);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK);
  v = rx->tsamps;
  memcpy (blob + at, &v, sizeof v);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_ERR_INVALID);
  free (blob);
  free (back);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_seeded_blob_round_trip (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);

  /* A searching receiver's round trip first: before any seed. */
  dp_async_dsss_receiver_state_t *ra
      = _searching_rx (cn0, 35714.29, 2.0, false);
  dp_async_dsss_receiver_state_t *rb
      = _searching_rx (cn0, 35714.29, 2.0, false);
  DP_CHECK (ra != NULL && rb != NULL);
  if (!ra || !rb)
    {
      free (x);
      free (data);
      return 1;
    }
  {
    size_t cb   = dp_async_dsss_receiver_state_bytes (ra);
    void  *blob = malloc (cb);
    dp_async_dsss_receiver_get_state (ra, blob);
    DP_CHECK (dp_async_dsss_receiver_set_state (rb, blob) == DP_OK);
    DP_CHECK (dp_async_dsss_receiver_status (rb).state
              == DP_ASYNC_DSSS_RX_SEARCHING);
    free (blob);
  }

  /* Tracking: split the stream, resume the second receiver from the blob,
   * and require the two to emit identical symbols from there on. */
  DP_CHECK (dp_async_dsss_receiver_seed (ra, 0.0, 0.0, cn0) == DP_OK);
  /* 900 epochs before the split: the refine's dwell is floored at seven
     blocks (#1265), 3 ms at this rate, and the split must find the
     receiver tracking with symbols already out. */
  const size_t    split = pre_silence + te * 900;
  float _Complex *syms;
  size_t n_a = _stream (ra, x + pre_silence, split - pre_silence, te, &syms);
  free (syms);
  DP_CHECK (n_a > 20);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (ra) == 1);
  /* The shared harness: every byte written, b re-serializes as a, the
     envelope reject (dp_state_test.h). */
  DP_STATE_ROUNDTRIP_TEST (dp_async_dsss_receiver, ra, rb);
  /* A blob shorter by a child's growth (a third-order loop filter and its
     order word, what one loop's blob once gained) is refused by its size:
     the envelope's size check, at a shortfall a stale writer would leave
     (docs/design/costas.md 3.3). */
  DP_STATE_SHRUNK_TEST (
      dp_async_dsss_receiver, rb,
      (sizeof (dp_state_filter_state_t) + 2 * sizeof (int32_t)));

  size_t cb   = dp_async_dsss_receiver_state_bytes (ra);
  void  *blob = malloc (cb);
  dp_async_dsss_receiver_get_state (ra, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (rb, blob) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (rb) == 1);

  float _Complex *sa, *sb;
  size_t          na = _stream (ra, x + split, n - split, te, &sa);
  size_t          nb = _stream (rb, x + split, n - split, te, &sb);
  DP_CHECK (na == nb && na > 20);
  int same = (na == nb);
  for (size_t i = 0; same && i < na; i++)
    same = (sa[i] == sb[i]);
  DP_CHECK (same);
  free (sa);
  free (sb);

  /* Across configurations (another sps, a layout key): refused both ways,
     and the envelope reject still holds. */
  dp_async_dsss_receiver_state_t *rs = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, sym_rate, 1.0e6 * (double)spc, 2, cn0, 1e-2, 0.9,
      500.0, 4, 16, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 2.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (rs != NULL);
  if (rs)
    {
      DP_CHECK (dp_async_dsss_receiver_set_state (rs, blob) == DP_ERR_INVALID);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rs) == 0);
      size_t cbs   = dp_async_dsss_receiver_state_bytes (rs);
      void  *blobs = malloc (cbs);
      dp_async_dsss_receiver_get_state (rs, blobs);
      DP_CHECK (cbs != cb); /* sps sizes the blob: refused on size first */
      DP_CHECK (dp_async_dsss_receiver_set_state (rb, blobs)
                == DP_ERR_INVALID);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (rb) == 1); /* untouched */
      free (blobs);
      dp_async_dsss_receiver_destroy (rs);
    }
  /* A state this receiver cannot be in: 3 is idle, which only a pooled
     receiver reaches (rb is not pooled), and 5 is past the last. Forged
     into a valid blob, each is refused and rb is left as it was. Sabotage:
     drop either refusal in set_state() -> red. */
  {
    dp_async_dsss_receiver_extra_t *ex
        = (dp_async_dsss_receiver_extra_t *)((char *)blob
                                             + sizeof (dp_state_hdr_t));
    const uint8_t was = ex->state;
    for (int k = 0; k < 2; k++)
      {
        ex->state = k == 0 ? (uint8_t)DP_ASYNC_DSSS_RX_IDLE : 5u;
        DP_CHECK (dp_async_dsss_receiver_set_state (rb, blob)
                  == DP_ERR_INVALID);
        DP_CHECK (dp_async_dsss_receiver_get_tracking (rb) == 1);
      }
    ex->state = was;
  }
  ((char *)blob)[0] ^= (char)0xFF;
  DP_CHECK (dp_async_dsss_receiver_set_state (rb, blob) == DP_ERR_INVALID);
  free (blob);

  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (ra);
  dp_async_dsss_receiver_destroy (rb);
  return 0;
}

/* The status record (section 11.3) is the getters' other face: every field
 * equals its getter in every state, the live Doppler follows the loop that
 * owns it (nothing while searching, the seed while refining, the live carrier
 * loop once tracking), and the two clocks are the ones the release rule runs.
 */
static int
_test_status_record (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);

  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, 35714.29, 0.02, false);
  DP_CHECK (rx != NULL);
  if (!rx)
    {
      free (x);
      free (data);
      return 1;
    }

  /* Searching: nothing to report but the state and the clock. */
  dp_async_dsss_receiver_status_t st = dp_async_dsss_receiver_status (rx);
  DP_CHECK (st.state == DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (st.doppler_hz == 0.0);
  DP_CHECK (st.code_locked == 0 && st.symbol_locked == 0);
  DP_CHECK (st.state_samples == 0 && st.both_down_samples == 0);
  float _Complex tmp[64];
  (void)dp_async_dsss_receiver_steps (rx, x, 37, tmp, 64);
  DP_CHECK (dp_async_dsss_receiver_status (rx).state_samples == 37);

  /* Refining: the seed IS the estimate, and the clock restarted. */
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 2.5, -1234.0, 51.0) == DP_OK);
  st = dp_async_dsss_receiver_status (rx);
  DP_CHECK (st.state == DP_ASYNC_DSSS_RX_REFINING);
  DP_CHECK (fabs (st.doppler_hz + 1234.0) < 1e-6);
  DP_CHECK (st.cn0_dbhz_est == 51.0);
  DP_CHECK (st.state_samples == 0);
  dp_async_dsss_receiver_reset (rx);

  /* Tracking on the real capture: every field equals its getter, and the
   * live Doppler is the carrier loop's, in Hz at the front-end rate. */
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 0.0, cn0) == DP_OK);
  float _Complex *syms;
  size_t n_syms = _stream (rx, x + pre_silence, n - pre_silence, te, &syms);
  free (syms);
  DP_CHECK (n_syms > 20);
  st = dp_async_dsss_receiver_status (rx);
  DP_CHECK (st.state == DP_ASYNC_DSSS_RX_TRACKING);
  DP_CHECK (st.chip_phase == dp_async_dsss_receiver_get_chip_phase (rx));
  DP_CHECK (st.code_rate == dp_async_dsss_receiver_get_code_rate (rx));
  DP_CHECK (st.cn0_dbhz_est == dp_async_dsss_receiver_get_cn0_dbhz_est (rx));
  DP_CHECK (st.code_locked == dp_async_dsss_receiver_get_code_locked (rx));
  DP_CHECK (st.symbol_locked == dp_async_dsss_receiver_get_symbol_locked (rx));
  DP_CHECK (st.code_locked == 1 && st.symbol_locked == 1);
  DP_CHECK (st.lock_metric == dp_async_dsss_receiver_get_lock_metric (rx));
  DP_CHECK (st.lock_threshold
            == dp_async_dsss_receiver_get_lock_threshold (rx));
  DP_CHECK (st.car_last_error
            == dp_async_dsss_receiver_get_car_last_error (rx));
  DP_CHECK (st.mpsk_last_error
            == dp_async_dsss_receiver_get_mpsk_last_error (rx));
  /* doppler#1261: the carrier loop's estimate, the one
     configure_chain_raw() re-seeds from. */
  DP_CHECK (fabs (st.doppler_hz - dp_carrier_nda_get_norm_freq (&rx->car) * fs)
            < 1e-9);
  DP_CHECK (fabs (st.doppler_hz) < 50.0); /* the capture has no Doppler */
  DP_CHECK (st.state_samples == rx->state_samples && st.state_samples > 0);
  DP_CHECK (st.both_down_samples == 0); /* both flags up */

  /* The two flags are two fields: pin the code detector out of reach and
   * feed more signal, so code lock is down while symbol lock holds. */
  float _Complex *x2;
  size_t          n2;
  double         *data2;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, cn0, n_sym, 0, 11, &x2, &n2,
                   &data2);
  {
    dp_async_dsss_receiver_state_t *rd
        = _searching_rx (cn0, 35714.29, 0.0, false);
    DP_CHECK (rd != NULL);
    if (rd)
      {
        DP_CHECK (dp_async_dsss_receiver_seed (rd, 0.0, 0.0, cn0) == DP_OK);
        float _Complex *sd;
        size_t n_sd = _stream (rd, x + pre_silence, n - pre_silence, te, &sd);
        free (sd);
        DP_CHECK (n_sd > 20);
        dp_async_dsss_receiver_configure_lock_raw (rd, 1e30, 1e30, 8, 0.1, 1,
                                                   1);
        n_sd = _stream (rd, x2, n2, 1024, &sd);
        free (sd);
        dp_async_dsss_receiver_status_t sd_st
            = dp_async_dsss_receiver_status (rd);
        DP_CHECK (sd_st.state == DP_ASYNC_DSSS_RX_TRACKING);
        DP_CHECK (sd_st.code_locked == 0 && sd_st.symbol_locked == 1);
        DP_CHECK (sd_st.code_locked
                  == dp_async_dsss_receiver_get_code_locked (rd));
        DP_CHECK (sd_st.symbol_locked
                  == dp_async_dsss_receiver_get_symbol_locked (rd));
        dp_async_dsss_receiver_destroy (rd);
      }
  }
  free (x2);
  free (data2);

  /* Lost: the record says so, the estimate is frozen (more input moves
   * nothing it reports), and the release clock reports how long it ran. */
  float _Complex *off = _noise_tail ((size_t)(0.25 * fs), fs, cn0, 99);
  uint64_t        run = 0, fed = 0;
  DP_CHECK (_feed_until_lost (rx, off, (size_t)(0.25 * fs), 1024, &run, &fed));
  st = dp_async_dsss_receiver_status (rx);
  DP_CHECK (st.state == DP_ASYNC_DSSS_RX_LOST);
  DP_CHECK (st.both_down_samples > rx->fade_hold_samples);
  DP_CHECK (st.both_down_samples == rx->both_down_samples);
  DP_CHECK (st.code_locked == 0 && st.symbol_locked == 0);
  /* Frozen: more input changes nothing the record reports. */
  (void)dp_async_dsss_receiver_steps (rx, off, 1024, tmp, 64);
  dp_async_dsss_receiver_status_t st2 = dp_async_dsss_receiver_status (rx);
  DP_CHECK (st2.doppler_hz == st.doppler_hz);
  DP_CHECK (st2.both_down_samples == st.both_down_samples + 1024);
  DP_CHECK (st2.state_samples == st.state_samples + 1024);

  free (off);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_accessor_coverage (void)
{
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 4.0 * 1.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4, 8,
      0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true,
      -1, 0, 0.0);
  DP_CHECK (rx != NULL);
  if (!rx)
    return 1;

  /* Read-only accessors: each executes its one-line body on live state. */
  (void)dp_async_dsss_receiver_get_lock (rx);
  (void)dp_async_dsss_receiver_get_lost (rx);
  (void)dp_async_dsss_receiver_get_symbol_locked (rx);
  (void)dp_async_dsss_receiver_get_code_locked (rx);
  (void)dp_async_dsss_receiver_get_lock_metric (rx);
  DP_CHECK (dp_async_dsss_receiver_get_lock_threshold (rx) > 0.0);
  (void)dp_async_dsss_receiver_get_car_nco_freq (rx);
  (void)dp_async_dsss_receiver_get_car_last_error (rx);
  (void)dp_async_dsss_receiver_get_mpsk_last_error (rx);
  (void)dp_async_dsss_receiver_steps_max_out (rx, 0);

  /* Raw sub-loop reconfiguration: valid grids/detectors, then the chain's
   * accept + both reject branches (segments < 1, and sps not a multiple of n).
   */
  DP_CHECK (dp_async_dsss_receiver_configure_search_raw (rx, 1, 1) == 0);
  DP_CHECK (dp_async_dsss_receiver_configure_search_raw (rx, 100000, 1)
            == DP_ERR_INVALID);
  dp_async_dsss_receiver_configure_lock_raw (rx, 12.0, 6.0, 8, 0.1, 3, 3);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 8, 4) == 0);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 0, 8, 4) == -1);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 8, 3) == -1);
  /* The new grid meets what create() checked, before anything is rebuilt
     (doppler#2103). This code's symbol is 4 code periods, so 262145
     segments is 4 partials past the 2^20 the Dll's aid takes, where the
     rebuild aborted; and sps = 1 carries no m_out, where MpskReceiver's
     NULL aborted. Each refusal leaves the receiver on its grid. */
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 262145, 8, 4)
            == -1);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 1, 1) == -1);
  /* An n outside dp_ratesync_m_ok() that still divides sps: odd, under 2,
     over DP_RATESYNC_MAX_M. Each passed the old n >= 1 && sps % n == 0 check
     and aborted in the rebuild's MpskReceiver create (doppler#2421). */
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 6, 3) == -1);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 8, 1) == -1);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 10, 10) == -1);
  DP_CHECK (dp_async_dsss_receiver_configure_chain_raw (rx, 4, 8, -2) == -1);
  DP_CHECK (rx->segments == 4 && rx->sps == 8 && rx->n == 4);
  dp_async_dsss_receiver_destroy (rx);

  /* create's derived n is one configure_chain_raw accepts (doppler#2650):
     2 at sps 3, 4 at 5, 8 at 10, none dividing sps. The same rule as
     DsssReceiver's, dp_mpsk_rx_m_out_ok(). */
  static const size_t odd_sps[] = { 3, 5, 10 };
  for (size_t k = 0; k < sizeof odd_sps / sizeof *odd_sps; k++)
    {
      dp_async_dsss_receiver_state_t *r = dp_async_dsss_receiver_create (
          CODE7, 7, 1.0e6, 35714.29, 4.0 * 1.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4,
          odd_sps[k], 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
          NULL, 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (r != NULL);
      const int n = dp_async_dsss_receiver_get_n (r);
      DP_CHECK ((size_t)n == dp_mpsk_rx_derive_m_out ((double)odd_sps[k], 0));
      DP_CHECK (
          dp_async_dsss_receiver_configure_chain_raw (r, 4, odd_sps[k], n)
          == 0);
      DP_CHECK (dp_async_dsss_receiver_get_n (r) == n);
      dp_async_dsss_receiver_destroy (r);
    }
  return 0;
}

/* The hand-off resumes where the HIT's frame ended (#2042). At a design
 * C/N0 of 58 dB-Hz the auto-sizer picks several non-coherent looks, so the
 * frames after a hit decide nothing; before #2042's round 1 the embedded
 * acquisition kept framing them, and the receiver took its tail from the
 * engine's live counter, so a call that carried input past the hit began
 * tracking whole frames late and lost those symbols without a word. One
 * call over the whole capture must therefore equal the same capture in
 * one-epoch chunks -- where no call carries a frame past the hit -- bit
 * for bit. */
static int
_test_handoff_resumes_at_the_hit (void)
{
  const size_t sf = 7, spc = 4, te = sf * spc, n_sym = 400;
  const double fs = 1.0e6 * (double)spc, tsym = fs / 35714.29;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, 90.0, n_sym, te * 5 + 3, 7,
                   &x, &n, &data);

  dp_async_dsss_receiver_state_t *one = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *chunked = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (one != NULL && chunked != NULL);
  if (!one || !chunked)
    {
      dp_async_dsss_receiver_destroy (one);
      dp_async_dsss_receiver_destroy (chunked);
      free (x);
      free (data);
      return 1;
    }
  /* The premise: frames after a hit that decide nothing. */
  DP_CHECK (one->acq->search->n_noncoh > 1);

  float _Complex *a, *b;
  size_t          n_a = _stream (one, x, n, n, &a);
  size_t          n_b = _stream (chunked, x, n, te, &b);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (one) == 1);
  DP_CHECK (n_a > 20);
  DP_CHECK (n_a == n_b && memcmp (a, b, n_a * sizeof *a) == 0);

  free (a);
  free (b);
  dp_async_dsss_receiver_destroy (one);
  dp_async_dsss_receiver_destroy (chunked);
  free (x);
  free (data);
  return 0;
}

/* The hand-off's two counts must be one timebase (#2042's final round).
 * The tail is where the hit's frame ended in the ENGINE's position; a count
 * of what this receiver fed was a second timebase that configure_search_raw
 * (an engine reset) and set_state (an engine restore) left behind, and the
 * tail then started late or read outside x. Cut in the leading silence --
 * two frames and a carry, no hit yet -- then (a) reconfigure and (b) carry
 * the state into a fresh receiver: each must equal the run it stands for,
 * bit for bit. */
static int
_test_handoff_survives_reconfigure_and_restore (void)
{
  const size_t    sf = 7, spc = 4, te = sf * spc, n_sym = 400;
  const double    fs = 1.0e6 * (double)spc, tsym = fs / 35714.29;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, 0.0, 90.0, n_sym, te * 5 + 3, 7,
                   &x, &n, &data);
  const size_t cut = 2 * te + 5; /* inside the silence: frames and a carry */

  dp_async_dsss_receiver_state_t *a = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *ref = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *b = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *whole = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (a && ref && b && whole);
  if (!a || !ref || !b || !whole)
    {
      dp_async_dsss_receiver_destroy (a);
      dp_async_dsss_receiver_destroy (ref);
      dp_async_dsss_receiver_destroy (b);
      dp_async_dsss_receiver_destroy (whole);
      free (x);
      free (data);
      return 1;
    }
  float _Complex *o1 = malloc (n * sizeof *o1), *o2 = malloc (n * sizeof *o2);
  DP_CHECK (o1 && o2);

  /* (a) Reconfigured mid-search: the engine restarts at 0 on the next
     block boundary of the receiver's own count (one epoch here, D = 1;
     get_coherent_bins()); a fresh receiver configured the same way and fed
     the rest from that boundary is the truth. */
  const size_t on_grid = (cut + te - 1) / te * te;
  DP_CHECK (dp_async_dsss_receiver_steps (a, x, cut, o1, n) == 0);
  DP_CHECK (dp_async_dsss_receiver_configure_search_raw (a, 1, 4) == 0);
  DP_CHECK (dp_async_dsss_receiver_configure_search_raw (ref, 1, 4) == 0);
  size_t na = dp_async_dsss_receiver_steps (a, x + cut, n - cut, o1, n);
  size_t nr
      = dp_async_dsss_receiver_steps (ref, x + on_grid, n - on_grid, o2, n);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (a) == 1);
  DP_CHECK (na > 20 && na == nr && memcmp (o1, o2, na * sizeof *o1) == 0);

  /* (b) Restored mid-search into a fresh receiver: the uninterrupted run
     over the whole capture is the truth. */
  dp_async_dsss_receiver_state_t *src = dp_async_dsss_receiver_create (
      CODE7, sf, 1.0e6, 35714.29, 1.0e6 * (double)spc, 2, 58.0, 1e-2, 0.9,
      500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      NULL, 0.0, true, -1, 0, 0.0);
  DP_CHECK (src != NULL);
  if (src)
    {
      DP_CHECK (dp_async_dsss_receiver_steps (src, x, cut, o1, n) == 0);
      void *blob = malloc (dp_async_dsss_receiver_state_bytes (src));
      DP_CHECK (blob != NULL);
      if (blob)
        {
          dp_async_dsss_receiver_get_state (src, blob);
          DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_OK);
          size_t nb
              = dp_async_dsss_receiver_steps (b, x + cut, n - cut, o1, n);
          size_t nw = dp_async_dsss_receiver_steps (whole, x, n, o2, n);
          DP_CHECK (dp_async_dsss_receiver_get_tracking (b) == 1);
          DP_CHECK (nb > 20 && nb == nw
                    && memcmp (o1, o2, nb * sizeof *o1) == 0);
          free (blob);
        }
      dp_async_dsss_receiver_destroy (src);
    }

  free (o1);
  free (o2);
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (ref);
  dp_async_dsss_receiver_destroy (b);
  dp_async_dsss_receiver_destroy (whole);
  free (x);
  free (data);
  return 0;
}

/* A forged seed in a live blob is refused, and the target is left alone
 * (doppler#2103). set_state() restored seed_chip_phase and seed_doppler_hz_est
 * unchecked: a NaN phase went into the refine chain's Dll create, which
 * aborts, and a Doppler of 1e308 sent the hand-off's phase to NaN. The
 * forged value is located by its bytes: a seed writes its phase and Doppler
 * as doubles, so a distinctive value's first occurrence in the blob is the
 * extra record's field, which precedes the children. Asserted: each forged
 * blob refused with the target's state byte-identical. Returns the number of
 * failed checks. */
static int
_test_forged_seed_is_refused (void)
{
  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  int fails = 0;

  struct
  {
    double      seed_phase, seed_doppler, forge_at_phase, forge_at_doppler;
    const char *what;
  } forge[] = {
    { 512.25, 1000.5, NAN, 1000.5, "a NaN seed phase" },
    { 512.25, 1000.5, 512.25, 1.0e308, "a seed Doppler of 1e308" },
  };
  for (size_t k = 0; k < sizeof forge / sizeof *forge; k++)
    {
      dp_async_dsss_receiver_state_t *src = dp_async_dsss_receiver_create (
          code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9, 100.0, 4,
          8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL,
          0.0, true, -1, 0, 0.0);
      dp_async_dsss_receiver_state_t *dst = dp_async_dsss_receiver_create (
          code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9, 100.0, 4,
          8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL,
          0.0, true, -1, 0, 0.0);
      DP_REQUIRE (src != NULL && dst != NULL);
      DP_REQUIRE (dp_async_dsss_receiver_seed (src, forge[k].seed_phase,
                                               forge[k].seed_doppler, 45.0)
                  == DP_OK);
      const size_t   cb   = dp_async_dsss_receiver_state_bytes (src);
      unsigned char *blob = malloc (cb);
      dp_async_dsss_receiver_get_state (src, blob);

      /* The seed field, by offset: the extra record follows the blob's header
         (dp_async_dsss_receiver_extra_t, in the public header), and the seed's
         two doubles are named fields of it. */
      const size_t at = sizeof (dp_state_hdr_t)
                        + (k == 0 ? offsetof (dp_async_dsss_receiver_extra_t,
                                              seed_chip_phase)
                                  : offsetof (dp_async_dsss_receiver_extra_t,
                                              seed_doppler_hz_est));
      DP_CHECK (at + sizeof (double) <= cb);
      if (at + sizeof (double) <= cb)
        {
          const double forged
              = k == 0 ? forge[k].forge_at_phase : forge[k].forge_at_doppler;
          memcpy (blob + at, &forged, sizeof forged);
          const size_t   cbd    = dp_async_dsss_receiver_state_bytes (dst);
          unsigned char *before = malloc (cbd), *after = malloc (cbd);
          dp_async_dsss_receiver_get_state (dst, before);
          if (dp_async_dsss_receiver_set_state (dst, blob) != DP_ERR_INVALID)
            {
              DP_TEST_ERR ("  forged blob accepted: %s\n", forge[k].what);
              fails++;
            }
          dp_async_dsss_receiver_get_state (dst, after);
          if (memcmp (after, before, cbd) != 0)
            {
              DP_TEST_ERR ("  refused blob changed target: %s\n",
                           forge[k].what);
              fails++;
            }
          free (before);
          free (after);
        }
      free (blob);
      dp_async_dsss_receiver_destroy (src);
      dp_async_dsss_receiver_destroy (dst);
    }
  return fails;
}

/* The hand-over holds the refined Doppler to the seed domain (#2461 #122),
 * from either estimate it hands over. The refine is made decided on the
 * source receiver itself, before its get_state(), so the blob is laid out by
 * the writer and no offset is written here: on NO_FINE_* receivers
 * CarrierAcquisition ready with a +-5 kHz residual at its dwell, on the fine
 * one the refine's clock at its dwell and the samples that make it. The
 * restored twin's hand-over follows. Every seed is in
 * range at fs = 10 MHz; the refined Doppler (seed plus residual) is not
 * always:
 *   4.990 MHz + 5 kHz =  4.995 MHz  inside: tracks at exactly that;
 *  -4.990 MHz - 5 kHz = -4.995 MHz  inside, the negative side;
 *   4.995 MHz + 5 kHz =  5.000 MHz  AT fs/2: refused ("at or past");
 *  -4.998 MHz - 5 kHz = -5.003 MHz  past -fs/2: refused.
 * The rows above hand over CarrierAcquisition's residual (ho_src _DATA); the
 * fifth is the fine estimate's, its buffer holding a clean tone at 0.3
 * cycles a sum (inside the estimator's +-0.5), fine_hz = 0.3 k / (M T), so its
 * check passes and it is handed over, from a seed half of fine_hz under fs/2:
 * past it by the other half, refused. A refused hand-over is refused like a
 * hit: not tracking, searching again, one refused hit counted -- and the
 * Doppler it refused is not left readable: both estimates read 0, as after
 * reset(). Sabotages: drop the hand-over's domain test -> the refused rows
 * track, red; keep the refused seed's Doppler -> get_doppler_hz() reads it,
 * red. Returns the number of failed checks. */
static int
_test_handover_holds_the_refined_doppler_to_the_domain (void)
{
  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  const double fs          = 2.0 * 5.0e6;
  double       seeds[5]    = { 4.990e6, -4.990e6, 4.995e6, -4.998e6, 0.0 };
  const double residual[5] = { 5.0e3, -5.0e3, 5.0e3, -5.0e3, 0.0 };
  const int    inside[5]   = { 1, 1, 0, 0, 0 };
  int          fails       = 0;
  for (int k = 0; k < 5; k++)
    {
      const double residual_hz            = residual[k];
      const int    fine_row               = k == 4;
      const double half                   = fine_row ? 100.0 : NO_FINE_GOLD_HZ;
      const double err                    = fine_row ? 0.5 : NO_FINE_DB;
      dp_async_dsss_receiver_state_t *src = dp_async_dsss_receiver_create (
          code, 1023, 5.0e6, 2700.0, fs, 2, 45.0, 1e-3, 0.9, half, 4, 8, 0,
          err, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL, 0.0,
          true, -1, 0, 0.0);
      dp_async_dsss_receiver_state_t *dst = dp_async_dsss_receiver_create (
          code, 1023, 5.0e6, 2700.0, fs, 2, 45.0, 1e-3, 0.9, half, 4, 8, 0,
          err, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL, 0.0,
          true, -1, 0, 0.0);
      DP_REQUIRE (src != NULL && dst != NULL);
      DP_REQUIRE (src->fine_on == fine_row);
      /* The fine row's tone, and the seed it is handed over from. */
      const double T       = 1023.0 / 5.0e6;
      const double fine_hz = 0.3 * (double)src->fine.k / ((double)src->m * T);
      if (fine_row)
        seeds[k] = 0.5 * fs - 0.5 * fine_hz;
      DP_REQUIRE (dp_async_dsss_receiver_seed (src, 0.0, seeds[k], 45.0)
                  == DP_OK);
      /* Off the block grid: 100 samples in, so a restart owes 1946. */
      src->samples_in = 100;
      if (fine_row)
        {
          for (size_t i = 0; i < src->fine_cap; i++)
            src->fine_buf[i]
                = (float _Complex)cexp (2.0 * M_PI * I * 0.3 * (double)i);
          src->fine_n             = src->fine_cap;
          src->refine_periods     = src->refine_dwell_periods;
          src->refine_samples_fed = src->refine_periods * src->tsamps;
          src->samples_in += src->refine_samples_fed;
          memset (src->refine_hist, 0,
                  src->refine_hist_cap * sizeof *src->refine_hist);
          src->refine_hist_len = src->refine_hist_cap;
        }
      else
        {
          DP_REQUIRE (src->ca != NULL);
          src->ca->ready       = 1;
          src->ca->residual_hz = residual_hz;
          src->ca->n_blocks    = src->ca->dwell_target;
        }
      const size_t   cb   = dp_async_dsss_receiver_state_bytes (src);
      unsigned char *blob = malloc (cb);
      DP_REQUIRE (blob != NULL);
      dp_async_dsss_receiver_get_state (src, blob);
      DP_CHECK (dp_async_dsss_receiver_set_state (dst, blob) == DP_OK);
      const uint64_t refused0 = dst->refused_hits;
      /* The live chain starts the refine's dwell after the seed, a whole
         number of periods on: fed in calls of 64 samples until the
         receiver leaves refining, so the call that hands over carries
         less than the 1,946 samples a refused search still owes to the
         grid. Bounded at a second. */
      float _Complex x[64] = { 0 }, out[64];
      for (size_t fed = 0;
           dst->state == DP_ASYNC_DSSS_RX_REFINING && fed < (size_t)fs;
           fed += 64)
        (void)dp_async_dsss_receiver_steps (dst, x, 64, out, 64);
      if (inside[k])
        {
          /* Inside: tracks at seed plus residual, exactly, from
             CarrierAcquisition's estimate. */
          DP_CHECK (dp_async_dsss_receiver_get_tracking (dst) == 1);
          DP_CHECK (dp_async_dsss_receiver_get_handover_source (dst)
                    == DP_ASYNC_DSSS_RX_HO_DATA);
          if (dp_async_dsss_receiver_get_doppler_hz (dst)
              != seeds[k] + residual_hz)
            {
              DP_TEST_ERR ("  hand-off Doppler %g, not seed + residual "
                           "%g\n",
                           dp_async_dsss_receiver_get_doppler_hz (dst),
                           seeds[k] + residual_hz);
              fails++;
            }
          DP_CHECK (dst->refused_hits == refused0);
        }
      else
        {
          /* Past fs/2: refused, searching again, counted. In the fine row
             the estimate refused is the tone's, within half of the
             estimator's bin over the buffer (0.5 / fine_cap cycles a sum),
             in Hz. */
          if (fine_row)
            DP_CHECK (fabs (dst->fine_hz - fine_hz)
                      < 0.5 / (double)src->fine_cap * (double)src->fine.k
                            / ((double)src->m * T));
          DP_CHECK (dp_async_dsss_receiver_get_tracking (dst) == 0);
          DP_CHECK (dp_async_dsss_receiver_status (dst).state
                    == DP_ASYNC_DSSS_RX_SEARCHING);
          DP_CHECK (dst->refused_hits == refused0 + 1);
          DP_CHECK (dp_async_dsss_receiver_get_doppler_hz (dst) == 0.0);
          DP_CHECK (dst->seed_doppler_hz_est == 0.0);
          /* The search restarts on the grid: 1124 in, owed to 2046. */
          DP_CHECK (dst->align_pending
                    && dp_correlator_position (dst->acq) == 0);
        }
      free (blob);
      dp_async_dsss_receiver_destroy (src);
      dp_async_dsss_receiver_destroy (dst);
    }
  return fails;
}

/* The seed domain, pinned at its edges (doppler#2103): the predicate that
 * seed(), set_state(), the searching hit path and the pool all use. A phase
 * must be finite and inside [0, code_len); a Doppler strictly inside
 * (-fs/2, fs/2), fs = chip_rate * spc. Here fs = 10 MHz (5 Mchip/s at 2
 * samples a chip), so fs/2 = 5 MHz: that is refused, the next float below it
 * accepted, and NaN or infinity refused on either axis.
 * Returns the number of failed checks. */
static int
_test_seed_domain (void)
{
  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9, 100.0, 4, 8,
      0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL, 0.0,
      true, -1, 0, 0.0);
  DP_REQUIRE (rx != NULL);
  int          fails   = 0;
  const double fs_half = 0.5 * 5.0e6 * 2.0; /* chip_rate * spc / 2 */
  struct
  {
    double      phase, doppler;
    int         ok;
    const char *what;
  } cases[] = {
    { 0.0, 0.0, 1, "the origin" },
    { 1022.99, 0.0, 1, "the last chip" },
    { 1023.0, 0.0, 0, "a phase at code_len" },
    { -0.5, 0.0, 0, "a negative phase" },
    { NAN, 0.0, 0, "a NaN phase" },
    { 0.0, fs_half, 0, "a Doppler at fs/2" },
    { 0.0, nextafter (fs_half, 0.0), 1, "a Doppler just under fs/2" },
    { 0.0, -fs_half, 0, "a Doppler at -fs/2" },
    { 0.0, NAN, 0, "a NaN Doppler" },
    { 0.0, INFINITY, 0, "an infinite Doppler" },
  };
  for (size_t k = 0; k < sizeof cases / sizeof *cases; k++)
    {
      const int got = dp_async_dsss_receiver_seed_ok (rx, cases[k].phase,
                                                      cases[k].doppler);
      if ((got != 0) != (cases[k].ok != 0))
        {
          DP_TEST_ERR ("  seed domain: %s gave %d\n", cases[k].what, got);
          fails++;
        }
    }
  dp_async_dsss_receiver_destroy (rx);
  return fails;
}

/* A forged carrier residual in an async blob is refused (doppler#2103). The
 * carrier estimator's record sits inside the async blob under its own magic,
 * and its residual is at a fixed offset in its extra record: four uint64
 * fields, the ready byte and seven padding bytes, so byte 40 (the layout in
 * carrier_acq_core.c's carrier_acq_extra_t). A residual of NaN, or one past
 * half the sample rate, was restored unchecked and reached the hand-off's Dll
 * build under dp_xnn. At NO_FINE_*, where the refine runs that estimator.
 * Asserted: each forged blob is refused. Returns the number of failed
 * checks. */
static int
_test_forged_residual_refused (void)
{
  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  dp_async_dsss_receiver_state_t *src = dp_async_dsss_receiver_create (
      code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9,
      NO_FINE_GOLD_HZ, 4, 8, 0, NO_FINE_DB, 4, 14.0, 64, 8, false, 100000,
      2.5e9, 2.0, false, NULL, 0.0, true, -1, 0, 0.0);
  DP_REQUIRE (src != NULL && !src->fine_on);
  const size_t   cb   = dp_async_dsss_receiver_state_bytes (src);
  unsigned char *blob = malloc (cb);
  dp_async_dsss_receiver_get_state (src, blob);

  /* Find the carrier estimator's record by its magic. */
  uint32_t magic = DP_CARRIER_ACQ_STATE_MAGIC;
  size_t   at    = cb;
  for (size_t i = 0; i + sizeof magic <= cb && at == cb; i++)
    if (memcmp (blob + i, &magic, sizeof magic) == 0)
      at = i;
  int fails = 0;
  DP_CHECK (at < cb);
  const size_t residual = at + sizeof (dp_state_hdr_t) + 40;
  const double nan = NAN, huge = 1.0e298;
  const double forged[] = { nan, huge };
  for (size_t k = 0; at < cb && k < 2; k++)
    {
      dp_async_dsss_receiver_state_t *dst = dp_async_dsss_receiver_create (
          code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9,
          NO_FINE_GOLD_HZ, 4, 8, 0, NO_FINE_DB, 4, 14.0, 64, 8, false, 100000,
          2.5e9, 2.0, false, NULL, 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (dst != NULL);
      unsigned char *bad = malloc (cb);
      memcpy (bad, blob, cb);
      memcpy (bad + residual, &forged[k], sizeof forged[k]);
      if (dp_async_dsss_receiver_set_state (dst, bad) != DP_ERR_INVALID)
        {
          DP_TEST_ERR ("  forged residual accepted: %s\n",
                       k == 0 ? "a NaN residual" : "a residual past fs/2");
          fails++;
        }
      free (bad);
      dp_async_dsss_receiver_destroy (dst);
    }
  free (blob);
  dp_async_dsss_receiver_destroy (src);
  return fails;
}

/* refused_hits is part of the blob, so a resumed receiver's status reports the
 * count it had: set 7, round-trip, and the restored status reads 7
 * (doppler#2103). Returns the number of failed checks. */
static int
_test_refused_hits_round_trips (void)
{
  uint8_t  code[1023];
  uint32_t cst = 13;
  for (size_t i = 0; i < 1023; i++)
    code[i] = (uint8_t)(dp_bit (&cst) > 0 ? 0u : 1u);
  dp_async_dsss_receiver_state_t *src = dp_async_dsss_receiver_create (
      code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9, 100.0, 4, 8,
      0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL, 0.0,
      true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *dst = dp_async_dsss_receiver_create (
      code, 1023, 5.0e6, 2700.0, 2.0 * 5.0e6, 2, 45.0, 1e-3, 0.9, 100.0, 4, 8,
      0, 0.5, 4, 14.0, 64, 8, false, 100000, 2.5e9, 2.0, false, NULL, 0.0,
      true, -1, 0, 0.0);
  DP_REQUIRE (src != NULL && dst != NULL);
  src->refused_hits   = 7;
  const size_t   cb   = dp_async_dsss_receiver_state_bytes (src);
  unsigned char *blob = malloc (cb);
  dp_async_dsss_receiver_get_state (src, blob);
  int fails = 0;
  if (dp_async_dsss_receiver_set_state (dst, blob) != DP_OK)
    {
      DP_TEST_ERR ("  honest blob refused\n");
      fails++;
    }
  if (dp_async_dsss_receiver_status (dst).refused_hits != 7)
    {
      DP_TEST_ERR ("  restored refused_hits %llu, not 7\n",
                   (unsigned long long)dp_async_dsss_receiver_status (dst)
                       .refused_hits);
      fails++;
    }
  free (blob);
  dp_async_dsss_receiver_destroy (src);
  dp_async_dsss_receiver_destroy (dst);
  return fails;
}

/* Drain every record a call wrote and pick out the receiver's lifecycle
 * trio: how many records each probe wrote, and the last value of each. */
typedef struct
{
  size_t n_state, n_handover, n_refused;
  float  state, handover, refused;
} _tlm_trio_t;

static _tlm_trio_t
_tlm_read_trio (dp_tlm_t *t, int id_state, int id_handover, int id_refused)
{
  _tlm_trio_t  r = { 0, 0, 0, NAN, NAN, NAN };
  dp_tlm_rec_t recs[1024];
  size_t       m;
  while ((m = dp_tlm_read (t, 1024, recs, 1024)) > 0)
    for (size_t j = 0; j < m; j++)
      {
        if (recs[j].probe == id_state)
          r.n_state++, r.state = recs[j].value;
        else if (recs[j].probe == id_handover)
          r.n_handover++, r.handover = recs[j].value;
        else if (recs[j].probe == id_refused)
          r.n_refused++, r.refused = recs[j].value;
      }
  return r;
}

/* The receiver's own lifecycle probes (set_telemetry(): ".state",
 * ".handover_hz", ".refused") through a whole life: searching, a hit, the
 * refine, the hand-over, tracking, and lost after the emitter leaves. There is
 * one record a probe for each nominal code period and one more at each change
 * of state, so the last one reads what the accessors read once the call
 * returns, and the states arrive in the life's order. The emitter sits 20 kHz
 * off: the coarse seed is 0 Hz and the refine hands over within one of its own
 * zero-padded FFT bins of the emitter. Sabotage: no record at
 * a change of state -> red (the hand-over's call ends on refining, and the
 * count is short); emit the seed's Doppler -> red at the hand-over; a period
 * reported twice -> red. */
static int
_test_tlm_lifecycle_probes (void)
{
  const size_t sf = 7, spc = 4;
  const double fs          = 1.0e6 * (double)spc;
  const double sym_rate    = 35714.29;
  const double tsym        = fs / sym_rate;
  const size_t te          = sf * spc;
  const size_t n_sym       = 400;
  const size_t pre_silence = te * 5 + 3;
  const double cn0         = 70.0;
  const double doppler_hz  = 20.0e3;
  const double confirm_s   = 0.02;
  const size_t tail_n      = (size_t)(0.25 * fs);
  const size_t chunk       = 1024;

  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, doppler_hz, cn0, n_sym,
                   pre_silence, 7, &x, &n, &data);
  float _Complex                 *off = _noise_tail (tail_n, fs, cn0, 99);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, sym_rate, confirm_s, false);
  dp_tlm_t *t = dp_tlm_create (1 << 16);
  DP_REQUIRE (rx != NULL && t != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  const int id_state    = dp_tlm_probe_id (t, "rx.state");
  const int id_handover = dp_tlm_probe_id (t, "rx.handover_hz");
  const int id_refused  = dp_tlm_probe_id (t, "rx.refused");
  DP_REQUIRE (id_state >= 0 && id_handover >= 0 && id_refused >= 0);

  float _Complex *out = malloc (chunk * 8 * sizeof *out);
  DP_REQUIRE (out != NULL);
  /* An empty call changed nothing, so it reports nothing. */
  (void)dp_async_dsss_receiver_steps (rx, x, 0, out, chunk * 8);
  DP_CHECK (_tlm_emitted (t, "rx.state") == 0);

  size_t      calls = 0, bad = 0, rows = 0, changes = 0;
  int         was     = DP_ASYNC_DSSS_RX_SEARCHING;
  _tlm_trio_t last    = { 0 };
  int         seen[5] = { 0 }, order[5], n_order = 0;
  double      seed_hz = NAN, handed_hz = NAN;
  for (int part = 0; part < 2; part++)
    {
      const float _Complex *src  = part ? off : x;
      const size_t          len  = part ? tail_n : n;
      const size_t          step = part ? chunk : te;
      for (size_t pos = 0; pos < len; pos += step)
        {
          size_t k = len - pos < step ? len - pos : step;
          (void)dp_async_dsss_receiver_steps (rx, src + pos, k, out,
                                              chunk * 8);
          calls++;
          _tlm_trio_t r
              = _tlm_read_trio (t, id_state, id_handover, id_refused);
          const int    st = dp_async_dsss_receiver_status (rx).state;
          const double ho = dp_async_dsss_receiver_get_doppler_hz (rx);
          const float  rf = (float)rx->refused_hits;
          if (r.n_state)
            last = r;
          rows += r.n_state;
          changes += st != was;
          was = st;
          if (r.n_state != r.n_handover || r.n_state != r.n_refused || !rows
              || last.state != (float)st || last.handover != (float)ho
              || last.refused != rf)
            {
              if (bad++ < 3)
                DP_TEST_ERR ("  call %zu: records %zu/%zu/%zu, state %g "
                             "(%d), handover %g (%g), refused %g (%g)\n",
                             calls, r.n_state, r.n_handover, r.n_refused,
                             (double)last.state, st, (double)last.handover, ho,
                             (double)last.refused, (double)rf);
            }
          if (st >= 0 && st < 5 && !seen[st])
            {
              seen[st]         = 1;
              order[n_order++] = st;
            }
          if (st == DP_ASYNC_DSSS_RX_REFINING)
            seed_hz = ho;
          if (st == DP_ASYNC_DSSS_RX_TRACKING && isnan (handed_hz))
            handed_hz = ho;
        }
    }
  DP_CHECK (bad == 0);
  /* The periods that began, @c te samples each, and the changes. */
  DP_CHECK (changes == 3 && rows == (n + tail_n + te - 1) / te + changes);
  /* The life, in order: searching, refining, tracking, lost. */
  DP_CHECK (n_order == 4);
  if (n_order == 4)
    DP_CHECK (order[0] == DP_ASYNC_DSSS_RX_SEARCHING
              && order[1] == DP_ASYNC_DSSS_RX_REFINING
              && order[2] == DP_ASYNC_DSSS_RX_TRACKING
              && order[3] == DP_ASYNC_DSSS_RX_LOST);
  /* The hand-over reported the refined Doppler, not the seed's: within one
     bin of the refine that produced it -- its own rate over its zero-padded
     FFT -- of the emitter's. */
  const double refine_bin_hz
      = (double)rx->refine_samples_per_symbol * rx->symbol_rate
        / (double)(rx->refine_n_fft * rx->refine_zero_pad);
  DP_CHECK (isfinite (seed_hz) && isfinite (handed_hz));
  printf ("  lifecycle probes: seed %g Hz, handed over %g Hz, emitter %g Hz, "
          "%zu calls\n",
          seed_hz, handed_hz, doppler_hz, calls);
  DP_CHECK (handed_hz != seed_hz);
  DP_CHECK (fabs (handed_hz - doppler_hz) < refine_bin_hz);

  free (out);
  free (off);
  free (data);
  free (x);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  return 0;
}

/* Two things the life above never shows: a call that only searches, and
 * the refused count, which no stimulus here can raise -- so it is set in
 * place, as _test_refused_hits_round_trips does, and the probe must read
 * it. A seed reports at once, and reset() returns the probes to searching
 * on the same ids. The searching calls are shorter than one code period, so
 * no dwell decides and noise cannot hand off. Sabotage: emit 0 for
 * ".refused" -> red; report nothing while searching or lost (emit only
 * from the tracking path) -> red. */
static int
_test_tlm_searching_and_refused (void)
{
  const double                    cn0 = 70.0;
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, 35714.29, 0.0, false);
  dp_tlm_t *t = dp_tlm_create (1 << 14);
  DP_REQUIRE (rx != NULL && t != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  const int id_state    = dp_tlm_probe_id (t, "rx.state");
  const int id_handover = dp_tlm_probe_id (t, "rx.handover_hz");
  const int id_refused  = dp_tlm_probe_id (t, "rx.refused");
  DP_REQUIRE (id_state >= 0 && id_handover >= 0 && id_refused >= 0);

  float _Complex *noise = _noise_tail (256, 4.0e6, cn0, 5);
  float _Complex out[2048];

  /* Searching: the call emits nothing, and is still reported. */
  (void)dp_async_dsss_receiver_steps (rx, noise, 16, out, 2048);
  _tlm_trio_t r = _tlm_read_trio (t, id_state, id_handover, id_refused);
  DP_CHECK (r.n_state == 1 && r.state == (float)DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (r.n_handover == 1 && r.handover == 0.0f);
  DP_CHECK (r.n_refused == 1 && r.refused == 0.0f);

  rx->refused_hits = 5;
  (void)dp_async_dsss_receiver_steps (rx, noise, 16, out, 2048);
  r = _tlm_read_trio (t, id_state, id_handover, id_refused);
  DP_CHECK (r.n_refused == 1 && r.refused == 5.0f);

  /* A seed: the refine reports refining, at the seed's Doppler. */
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 0.0, 1234.5, cn0) == DP_OK);
  (void)dp_async_dsss_receiver_steps (rx, noise, 256, out, 2048);
  r = _tlm_read_trio (t, id_state, id_handover, id_refused);
  /* On the first sample after it, and for the nine periods of 28 samples that
     begin in input samples 32 to 287. */
  DP_CHECK (r.n_state == 10 && r.state == (float)DP_ASYNC_DSSS_RX_REFINING);
  DP_CHECK (r.n_handover == 10 && r.handover == 1234.5f);

  /* reset(): searching again, on the same ids, and nothing new registers. */
  const size_t n_probes = dp_tlm_probe_count (t);
  dp_async_dsss_receiver_reset (rx);
  (void)dp_async_dsss_receiver_steps (rx, noise, 16, out, 2048);
  r = _tlm_read_trio (t, id_state, id_handover, id_refused);
  DP_CHECK (r.n_state == 1 && r.state == (float)DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (r.n_handover == 1 && r.handover == 0.0f);
  DP_CHECK (dp_tlm_probe_count (t) == n_probes);

  /* Detached: nothing more is written. */
  DP_CHECK (dp_async_dsss_receiver_set_telemetry (rx, NULL, NULL, 1) == DP_OK);
  (void)dp_async_dsss_receiver_steps (rx, noise, 256, out, 2048);
  r = _tlm_read_trio (t, id_state, id_handover, id_refused);
  DP_CHECK (r.n_state == 0 && r.n_handover == 0 && r.n_refused == 0);

  free (noise);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  return 0;
}

/* set_telemetry()'s probe list is the header's claim about what a caller
 * will find, so every name it registers sits under a prefix the header
 * documents -- ".car", ".code", ".demod", ".acq", ".ref", ".ref_fine" --
 * or is one of the receiver's own (`own` below); and ".rc"
 * registers nothing, as the header says,
 * because the rate converter is built without an AGC. Sabotage: rename a probe
 * -> red; register an undocumented one -> red; register one under ".rc" ->
 * red. */
static int
_test_tlm_names_documented (void)
{
  static const char *const children[]
      = { "rx.car.", "rx.code.", "rx.demod.",
          "rx.acq.", "rx.ref.",  "rx.ref_fine." };
  static const char *const own[] = {
    "rx.state",          "rx.handover_hz", "rx.refused",   "rx.sym.lock",
    "rx.sym.locked",     "rx.ho_src",      "rx.cn0",       "rx.phase.car",
    "rx.phase.code",     "rx.had_lock",    "rx.coast",     "rx.hold",
    "rx.release",        "rx.sym.num",     "rx.sym.den",   "rx.epoch.n",
    "rx.polarity_known", "rx.despread.i",  "rx.despread.q"
  };
  enum
  {
    N_CHILD = sizeof children / sizeof children[0],
    N_OWN   = sizeof own / sizeof own[0]
  };
  for (int fine = 1; fine >= 0; fine--)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx_est (fine, 70.0, 35714.29, 0.0, false);
      dp_tlm_t *t = dp_tlm_create (1 << 12);
      DP_REQUIRE (rx != NULL && t != NULL);
      DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1)
                  == DP_OK);
      for (size_t i = 0; i < N_OWN; i++)
        DP_CHECK_MSG (dp_tlm_probe_id (t, own[i]) >= 0, own[i]);
      size_t acq = 0, ref = 0;
      for (uint32_t i = 0; i < t->n_probes; i++)
        {
          const char *name   = t->probes[i].name;
          int         listed = 0;
          for (size_t j = 0; j < N_OWN && !listed; j++)
            listed = strcmp (name, own[j]) == 0;
          for (size_t j = 0; j < N_CHILD && !listed; j++)
            listed = strncmp (name, children[j], strlen (children[j])) == 0;
          acq += strncmp (name, "rx.acq.", 7) == 0;
          ref += strncmp (name, "rx.ref.", 7) == 0;
          DP_CHECK_MSG (listed, name);
          DP_CHECK_MSG (strncmp (name, "rx.rc.", 6) != 0, name);
        }
      DP_CHECK (acq > 0); /* the search registers */
      /* CarrierAcquisition's five, where the refine runs it. */
      DP_CHECK (ref == (fine ? 0u : 5u));
      dp_async_dsss_receiver_destroy (rx);
      dp_tlm_destroy (t);
    }
  return 0;
}

/* The probes added for measuring the receiver in situ say what the header
 * says they do, call by call:
 * - ".phase.car" and ".phase.code" are the NCO phases on the record's sample:
 *   the leaf getters asked, before the call, for the phase that many samples
 *   past the first the chain has not run;
 * - ".ho_src" is the hand-over's choice: NONE while refining, then the
 *   estimate the refine decided with, the fine one at this 70 dB-Hz;
 * - ".ref.*" are registered where the refine runs CarrierAcquisition
 *   (NO_FINE_* here), and report while refining;
 * - ".cn0" is the code lock's, so there is none before the chain tracks; the
 *   seed's estimate stays in the status.
 * And ho_src rides the blob: a restored receiver reports the hand-over it
 * made, and a forged value past _FINE is refused. */
static int
_test_tlm_in_situ_probes (void)
{
  const size_t    sf = 7, spc = 4;
  const double    fs          = 1.0e6 * (double)spc;
  const double    tsym        = fs / 35714.29;
  const size_t    te          = sf * spc;
  const size_t    n_sym       = 400;
  const size_t    pre_silence = te * 5 + 3;
  const double    cn0         = 70.0;
  float _Complex *x;
  size_t          n;
  double         *data;
  /* Off zero, so a phase says which sample it is of. */
  const double hz = 2000.0;
  dp_dsss_capture (CODE7, sf, spc, fs, tsym, hz, cn0, n_sym, pre_silence, 7,
                   &x, &n, &data);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (cn0, 35714.29, 0.0, false);
  dp_tlm_t *t = dp_tlm_create (1 << 20);
  DP_REQUIRE (rx != NULL && t != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  /* The receiver counts its periods from its first sample, the chain from the
     seed: 11 samples of silence set the two apart, so a status is well inside
     a period of the chain's. */
  float _Complex none[1];
  DP_CHECK (
      dp_async_dsss_receiver_steps (rx, x + pre_silence - 11, 11, none, 1)
      == 0);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 0.0, hz, cn0) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx)
            == DP_ASYNC_DSSS_RX_HO_NONE);
  const int id_car  = dp_tlm_probe_id (t, "rx.phase.car");
  const int id_code = dp_tlm_probe_id (t, "rx.phase.code");
  const int id_ho   = dp_tlm_probe_id (t, "rx.ho_src");
  const int id_cn0  = dp_tlm_probe_id (t, "rx.cn0");
  const int id_st   = dp_tlm_probe_id (t, "rx.state");
  DP_REQUIRE (id_car >= 0 && id_code >= 0 && id_ho >= 0 && id_cn0 >= 0);
  dp_tlm_rec_t   *recs = malloc ((1u << 20) * sizeof *recs);
  float _Complex *syms = malloc (n * sizeof *syms);
  DP_REQUIRE (recs != NULL && syms != NULL);
  size_t calls = 0, tracked = 0, refining = 0, inside = 0;
  int    ho_seen = DP_ASYNC_DSSS_RX_HO_NONE;
  /* Not a whole period a call: the chain then carries a varying part of
     one between calls, which is what the phase probes must look past. */
  const size_t chunk   = te + te / 2 + 1;
  size_t       carried = 0;
  for (size_t pos = pre_silence; pos + chunk <= n; pos += chunk)
    {
      /* The next period the chain runs, a value for each of its samples. */
      const int      ran   = dp_async_dsss_receiver_get_tracking (rx);
      const uint64_t next0 = rx->samples_in - rx->car_carry_len;
      float          want_car[28], want_code[28];
      DP_REQUIRE (te == 28 && rx->tsamps == te);
      for (size_t a = 0; a < te; a++)
        {
          want_car[a]
              = (float)dp_carrier_nda_get_nco_phase_ahead (&rx->car, a);
          want_code[a] = (float)dp_dll_get_code_phase_ahead (rx->dll, a);
        }
      carried += rx->car_carry_len > 0;
      (void)dp_async_dsss_receiver_steps (rx, x + pos, chunk, syms, n);
      calls++;
      const size_t k  = dp_tlm_read (t, 0, recs, 1u << 20);
      float        ho = NAN, c0 = NAN, st = NAN;
      size_t       n_car = 0, n_code = 0;
      for (size_t j = 0; j < k; j++)
        {
          const int here = ran && recs[j].n >= next0 && recs[j].n < next0 + te;
          if (here && recs[j].probe == id_car)
            {
              n_car++;
              inside += recs[j].n > next0;
              DP_CHECK (recs[j].value == want_car[recs[j].n - next0]);
            }
          else if (here && recs[j].probe == id_code)
            {
              n_code++;
              DP_CHECK (recs[j].value == want_code[recs[j].n - next0]);
            }
          else if (recs[j].probe == id_ho)
            ho = recs[j].value;
          else if (recs[j].probe == id_cn0)
            c0 = recs[j].value;
          else if (recs[j].probe == id_st)
            st = recs[j].value;
        }
      DP_CHECK (ran || dp_async_dsss_receiver_get_tracking (rx) || isnan (c0));
      DP_CHECK (dp_async_dsss_receiver_status (rx).cn0_dbhz_est == cn0);
      DP_CHECK ((int)ho == dp_async_dsss_receiver_get_handover_source (rx));
      DP_CHECK ((int)st == (int)rx->state);
      /* One nominal period begins in it; a call before may have said so. */
      if (ran && dp_async_dsss_receiver_get_tracking (rx))
        {
          DP_CHECK (n_car <= 1 && n_car == n_code);
          tracked += n_car;
        }
      if (rx->state == DP_ASYNC_DSSS_RX_REFINING)
        {
          refining++;
          DP_CHECK ((int)ho == DP_ASYNC_DSSS_RX_HO_NONE);
        }
      if ((int)ho != DP_ASYNC_DSSS_RX_HO_NONE)
        ho_seen = (int)ho;
    }
  DP_CHECK (tracked > 20 && refining > 0);
  DP_CHECK_MSG (inside > tracked / 2, "a status is inside a period");
  DP_CHECK (carried > tracked / 2); /* the look-past is exercised */
  /* At 70 dB-Hz the fine estimate passes its check by far, so the
     hand-over is the fine one: asserted outright, not read back from the
     receiver's own end state (which would follow a broken fine estimate
     to DATA and stay green). */
  DP_CHECK (ho_seen == DP_ASYNC_DSSS_RX_HO_FINE);
  DP_CHECK (_tlm_emitted (t, "rx.ref_fine.hz") == 1);
  /* CarrierAcquisition's set: none on this receiver, which has no such
     estimator; on a NO_FINE_* one each test beside its threshold. */
  DP_CHECK (_tlm_emitted (t, "rx.ref.stat") == UINT64_MAX);
  {
    dp_async_dsss_receiver_state_t *r4
        = _searching_rx_est (0, cn0, 35714.29, 0.0, false);
    dp_tlm_t *t4 = dp_tlm_create (1 << 20);
    DP_REQUIRE (r4 != NULL && t4 != NULL);
    DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (r4, t4, "rx", 1)
                == DP_OK);
    dp_tlm_every_event (t4);
    DP_REQUIRE (dp_async_dsss_receiver_seed (r4, 0.0, hz, cn0) == DP_OK);
    for (size_t pos = pre_silence; pos + te <= n; pos += te)
      (void)dp_async_dsss_receiver_steps (r4, x + pos, te, syms, n);
    DP_CHECK (_tlm_emitted (t4, "rx.ref.stat") > 0
              && _tlm_emitted (t4, "rx.ref.stat") != UINT64_MAX);
    DP_CHECK (_tlm_emitted (t4, "rx.ref.stat")
              == _tlm_emitted (t4, "rx.ref.thr"));
    dp_async_dsss_receiver_destroy (r4);
    dp_tlm_destroy (t4);
  }

  /* ho_src in the blob: kept across a round trip, and refused past 3. */
  {
    dp_async_dsss_receiver_state_t *dst
        = _searching_rx (cn0, 35714.29, 0.0, false);
    DP_REQUIRE (dst != NULL);
    const size_t   cb   = dp_async_dsss_receiver_state_bytes (rx);
    unsigned char *blob = malloc (cb);
    DP_REQUIRE (blob != NULL);
    dp_async_dsss_receiver_get_state (rx, blob);
    DP_CHECK (dp_async_dsss_receiver_set_state (dst, blob) == DP_OK);
    DP_CHECK (dp_async_dsss_receiver_get_handover_source (dst)
              == DP_ASYNC_DSSS_RX_HO_FINE);
    const size_t at = sizeof (dp_state_hdr_t)
                      + offsetof (dp_async_dsss_receiver_extra_t, ho_src);
    DP_REQUIRE (at + sizeof (uint64_t) <= cb);
    const uint64_t forged = DP_ASYNC_DSSS_RX_HO_FINE + 1;
    memcpy (blob + at, &forged, sizeof forged);
    DP_CHECK (dp_async_dsss_receiver_set_state (dst, blob) == DP_ERR_INVALID);
    free (blob);
    dp_async_dsss_receiver_destroy (dst);
  }
  printf ("  in-situ probes: %zu calls, %zu refining, %zu tracked, "
          "hand-over source %d\n",
          calls, refining, tracked, ho_seen);
  free (recs);
  free (syms);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  return 0;
}

/* The five lock rules a caller draws beside the statistics. The symbol
 * rule is the header's constants; the four children's are their own
 * objects' (each forward returns what the child's getter does, on the
 * child the receiver tracks with), and configure_lock_raw() moves the
 * code rule alone. */
static int
_test_lock_rules (void)
{
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (70.0, 35714.29, 0.0, false);
  DP_REQUIRE (rx != NULL);
  dp_lockdet_rule_t s = dp_async_dsss_receiver_get_sym_lock_rule (rx);
  DP_CHECK (s.up_thresh
            == dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_SYM_LOCK_PFA,
                                       (int)rx->sym_blk));
  DP_CHECK (s.down_thresh == s.up_thresh);
  DP_CHECK (s.n_up == rx->sym_up && s.n_down == rx->sym_down);
  /* A strong signal: the least block whose threshold is no higher than
     DP_ASYNC_DSSS_RX_LOCK_UP, as the pre-despread lock's. */
  DP_CHECK (s.up_thresh <= DP_ASYNC_DSSS_RX_LOCK_UP
            && dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_SYM_LOCK_PFA,
                                       (int)rx->sym_blk - 1)
                   > DP_ASYNC_DSSS_RX_LOCK_UP);
  {
    /* At the 415.1 design point, 4 dB in a symbol: the worst report,
       (sym_down + 1) blocks, inside 40 ms. */
    dp_async_dsss_receiver_state_t *w
        = _searching_rx (4.0 + 10.0 * log10 (3000.0), 3000.0, 0.0, false);
    DP_REQUIRE (w != NULL);
    printf ("  symbol lock at 4 dB: %u symbols, %u up, %u down\n", w->sym_blk,
            w->sym_up, w->sym_down);
    DP_CHECK (w->sym_down >= 2 && w->sym_blk > rx->sym_blk);
    DP_CHECK ((w->sym_down + 1) * w->sym_blk <= 120u); /* 40 ms, 3 kSym/s */
    /* The other three tests of `locked`, each at its quarter of the budget:
       the chance of one run of misses in the span, at the miss rate the
       header states. Control: one miss fewer is over it. */
    const struct
    {
      const char       *name;
      double            secs, miss;
      dp_lockdet_rule_t rule;
    } f[3] = {
      { "code",
        (double)w->code_n_looks * (double)dp_dll_get_symbol_window (w->dll)
            * (double)(w->tsamps / w->segments) / (w->chip_rate * w->spc),
        DP_ASYNC_DSSS_RX_CODE_LOCK_MISS,
        dp_async_dsss_receiver_get_code_lock_rule (w) },
      { "carrier", (double)w->car_blk * (double)w->code_len / w->chip_rate,
        DP_ASYNC_DSSS_RX_CAR_LOCK_MISS,
        dp_async_dsss_receiver_get_car_lock_rule (w) },
      { "timing", 2.0 * DP_RATESYNC_LOCK_TRANS_AVGS / w->symbol_rate,
        DP_ASYNC_DSSS_RX_SYNC_LOCK_MISS,
        dp_async_dsss_receiver_get_demod_sync_lock_rule (w) },
    };
    for (int k = 0; k < 3; k++)
      {
        const double looks = DP_ASYNC_DSSS_RX_LOCK_SPAN_S / f[k].secs;
        const double share
            = DP_ASYNC_DSSS_RX_LOCK_DROP / DP_ASYNC_DSSS_RX_LOCK_TESTS;
        printf ("  %s lock at 4 dB: %.1f ms a decision, %u to drop\n",
                f[k].name, 1e3 * f[k].secs, f[k].rule.n_down);
        DP_CHECK (looks * pow (f[k].miss, f[k].rule.n_down) <= share);
        DP_CHECK (looks * pow (f[k].miss, f[k].rule.n_down - 1.0) > share);
      }
    dp_async_dsss_receiver_destroy (w);
  }
  dp_async_dsss_receiver_configure_lock_raw (rx, 0.61, 0.27, 16, 0.05, 11, 6);
  dp_lockdet_rule_t c = dp_async_dsss_receiver_get_code_lock_rule (rx);
  DP_CHECK (c.up_thresh == 0.61 && c.down_thresh == 0.27);
  DP_CHECK (c.n_up == 11 && c.n_down == 6);
  dp_lockdet_rule_t s2 = dp_async_dsss_receiver_get_sym_lock_rule (rx);
  DP_CHECK (memcmp (&s, &s2, sizeof s) == 0);

  dp_lockdet_rule_t a = dp_async_dsss_receiver_get_car_lock_rule (rx);
  dp_lockdet_rule_t b = dp_carrier_nda_get_lock_rule (&rx->car);
  DP_CHECK (memcmp (&a, &b, sizeof a) == 0 && a.n_up >= 1);
  a = dp_async_dsss_receiver_get_code_lock_rule (rx);
  b = dp_dll_get_lock_rule (rx->dll);
  DP_CHECK (memcmp (&a, &b, sizeof a) == 0 && a.n_up >= 1);
  a = dp_async_dsss_receiver_get_demod_lock_rule (rx);
  b = dp_mpsk_receiver_get_lock_rule (rx->rx);
  DP_CHECK (memcmp (&a, &b, sizeof a) == 0 && a.n_up >= 1);
  a = dp_async_dsss_receiver_get_demod_sync_lock_rule (rx);
  b = dp_mpsk_receiver_get_sync_lock_rule (rx->rx);
  DP_CHECK (memcmp (&a, &b, sizeof a) == 0 && a.n_up >= 1);
  /* And they are five different rules, not one read five times. */
  DP_CHECK (dp_async_dsss_receiver_get_car_lock_rule (rx).up_thresh
            != dp_async_dsss_receiver_get_code_lock_rule (rx).up_thresh);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* The earlier design point of docs/design/async-dsss-receiver.md (§1): the
 * Gold-1023 receiver at 3.069 Mchip/s and 2700 symbols/s, two samples a chip.
 */
#define FINE_RATE_HZ_S 4000.0 /* turns the hand-over's rate search on */

#define DP_CHECK_EQ_SZ(a, b) DP_CHECK ((size_t)(a) == (size_t)(b))
#define DP_CHECK_EQ_INT(a, b) DP_CHECK ((int)(a) == (int)(b))
#define DP_CHECK_EQ_U64(a, b) DP_CHECK ((uint64_t)(a) == (uint64_t)(b))

static dp_async_dsss_receiver_state_t *
_slow_rx_by (bool cold, const uint8_t *code, double cn0, double du,
             double code_only_s, double doppler_rate)
{
  if (cold)
    return dp__async_dsss_receiver_create_cold (
        code, 1023, SLOW_CR, SLOW_RS, SLOW_CR * (double)SLOW_SPC, 2, cn0, 1e-3,
        0.9, du, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
        dp_gap_frame (code_only_s, SLOW_RS), doppler_rate, true, -1, 0, 0.0,
        NULL);
  return dp_async_dsss_receiver_create (
      code, 1023, SLOW_CR, SLOW_RS, SLOW_CR * (double)SLOW_SPC, 2, cn0, 1e-3,
      0.9, du, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (code_only_s, SLOW_RS), doppler_rate, true, -1, 0, 0.0);
}

static dp_async_dsss_receiver_state_t *
_slow_rx (const uint8_t *code, double cn0, double du, double code_only_s,
          double doppler_rate)
{
  return _slow_rx_by (false, code, cn0, du, code_only_s, doppler_rate);
}

/* The slow-time depth comes from the physical inputs (create()'s
 * @param frame, its gap W, / doppler_rate): code_only_epochs = floor(W *
 * chip_rate / sf) - 1, D at most (epochs + 1)/2 and f_epoch /
 * sqrt(2 * rate), run 7-smooth. Sabotage: pass the old `1, 0.0` -> red at
 * the design point; drop the `- 1` -> the 7.5-epoch row reads 4, not 3;
 * drop the rate -> the 2000 Hz/s row reads 90, not 45. */
static int
_test_slow_time_depth_from_physical_inputs (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double f_epoch = SLOW_CR / 1023.0; /* 3000 Hz */
  static const struct
  {
    double code_only_s, doppler_rate;
    size_t d;
  } rows[] = {
    { 0.0, 0.0, 1 },              /* no window: the epoch-by-epoch search */
    { 170.0 / SLOW_RS, 0.0, 90 }, /* 187 epochs: 94, run 7-smooth          */
    { 0.0627, 0.0, 90 },          /* the header's worked example           */
    { 1.5 / 3000.0, 0.0, 1 },     /* under two epochs: no window           */
    { 7.5 / 3000.0, 0.0, 3 },     /* floor 7 - 1 = 6 epochs: (6 + 1)/2 = 3 */
    { 170.0 / SLOW_RS, 2000.0, 45 }, /* the rate bounds it: 47 -> 45      */
    { 450.0 / SLOW_RS, 500.0,
      90 }, /* the specification: 499 epochs, 500 Hz/s -> 94  */
  };
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    {
      dp_async_dsss_receiver_state_t *rx = _slow_rx (
          code, 45.0, 500.0, rows[i].code_only_s, rows[i].doppler_rate);
      DP_REQUIRE (rx != NULL);
      DP_CHECK_EQ_SZ (dp_async_dsss_receiver_get_coherent_bins (rx),
                      rows[i].d);
      dp_async_dsss_receiver_destroy (rx);
    }
  (void)f_epoch;
  /* Refused at create: a rate that is not one. The window is a frame's gap,
     a count of symbols, so no bad one can be given. */
  DP_CHECK (_slow_rx (code, 45.0, 500.0, 0.0, -1.0) == NULL);
  DP_CHECK (_slow_rx (code, 45.0, 500.0, 0.0, NAN) == NULL);
  return 0;
}

/* One check of the default on the CPUs this process may use now: the count
   asked for and run is min(4, cores), written out here so a changed constant
   is red, and create() starts no worker. */
static int
_default_threads_are (const uint8_t *code, int want)
{
  dp_async_dsss_receiver_state_t *rx = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  DP_REQUIRE (rx != NULL);
  DP_REQUIRE (rx->acq->search->window_bins == 5); /* tiles do not cap it */
  DP_CHECK_EQ_INT (rx->acq->search->threads_req, want);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (rx), want);
  DP_CHECK_MSG (rx->acq->pool == NULL, "create starts no worker");
  /* The first push starts them: one code period in, an epoch to search. */
  enum
  {
    N_IN = 2 * 1023 * SLOW_SPC
  };
  static const float _Complex quiet[N_IN];
  float _Complex sym[64];
  (void)dp_async_dsss_receiver_steps (rx, quiet, N_IN, sym, 64);
  DP_CHECK_MSG ((rx->acq->pool != NULL) == (want > 1),
                "the first push starts the workers");
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (rx), want);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* A new receiver's search asks for four threads, or the online cores when
 * there are fewer (#4037), and so does the 415.1-B-1 view. set_threads(0)
 * still asks for every core, and the standalone engine still does by
 * default. The default travels in a blob as the count asked for, both ways.
 * Sabotage: drop the plan from create() -> the request reads 0, red; plan 4
 * whatever the cores -> red on two CPUs; call dp_correlator_set_threads()
 * there -> a pool exists before any push, red. */
static int
_test_search_threads_default (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const int cores = dp_cpu_count ();
  const int want  = cores < 4 ? cores : 4;
  DP_CHECK (_default_threads_are (code, want) == 0);

  dp_async_dsss_receiver_state_t *a = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  dp_async_dsss_receiver_state_t *v = dp_s415_rx (code, 2.2e9, true);
  DP_REQUIRE (a != NULL && v != NULL);
  DP_CHECK_EQ_INT (v->acq->search->threads_req, want);
  dp_async_dsss_receiver_destroy (v);
  DP_REQUIRE (dp_async_dsss_receiver_set_threads (a, 0) == DP_OK);
  DP_CHECK_EQ_INT (a->acq->search->threads_req, 0);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (a),
                   cores < 5 ? cores : 5); /* one a tile at D = 1 */
  dp_async_dsss_receiver_destroy (a);

  dp_correlator_state_t *c = dp_correlator_create_continuous (
      code, 1023, SLOW_CR * SLOW_SPC, SLOW_CR, SLOW_RS, 45.0, 5000.0, 1e-3,
      0.9, 0, 1, 0.0);
  DP_REQUIRE (c != NULL);
  DP_CHECK_EQ_INT (c->search->threads_req, 0);
  dp_correlator_destroy (c);

#if defined(__linux__)
  /* The machine with fewer cores than four: this process on two of its CPUs
     (one, where that is all it has). */
  cpu_set_t all, few;
  CPU_ZERO (&all);
  CPU_ZERO (&few);
  DP_REQUIRE (sched_getaffinity (0, sizeof all, &all) == 0);
  int n_few = 0;
  for (int i = 0; i < CPU_SETSIZE && n_few < 2; i++)
    if (CPU_ISSET (i, &all))
      {
        CPU_SET (i, &few);
        n_few++;
      }
  dp_async_dsss_receiver_state_t *big
      = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  DP_REQUIRE (big != NULL);
  DP_REQUIRE (sched_setaffinity (0, sizeof few, &few) == 0);
  const int                       ok = _default_threads_are (code, n_few);
  dp_async_dsss_receiver_state_t *two_a
      = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  dp_async_dsss_receiver_state_t *two_b
      = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  DP_REQUIRE (two_a != NULL && two_b != NULL);
  const size_t   nb   = dp_async_dsss_receiver_state_bytes (big);
  unsigned char *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  /* The larger machine's count, taken whole on two CPUs. */
  dp_async_dsss_receiver_get_state (big, blob);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_set_state (two_b, blob), DP_OK);
  DP_CHECK_EQ_INT (two_b->acq->search->threads_req, want);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (two_b), want);
  DP_REQUIRE (sched_setaffinity (0, sizeof all, &all) == 0);
  DP_CHECK (ok == 0);
  /* And the smaller one's, kept on all of them. */
  dp_async_dsss_receiver_get_state (two_a, blob);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_set_state (big, blob), DP_OK);
  DP_CHECK_EQ_INT (big->acq->search->threads_req, n_few);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (big), n_few);
  free (blob);
  dp_async_dsss_receiver_destroy (big);
  dp_async_dsss_receiver_destroy (two_a);
  dp_async_dsss_receiver_destroy (two_b);
#endif
  return 0;
}

/* Two receivers of one configuration, blob against blob. */
static int
_same_blob (const dp_async_dsss_receiver_state_t *a,
            const dp_async_dsss_receiver_state_t *b, const char *when)
{
  const size_t n = dp_async_dsss_receiver_state_bytes (a);
  DP_REQUIRE_MSG (n == dp_async_dsss_receiver_state_bytes (b), when);
  unsigned char *ba = malloc (n), *bb = malloc (n);
  DP_REQUIRE (ba != NULL && bb != NULL);
  dp_async_dsss_receiver_get_state (a, ba);
  dp_async_dsss_receiver_get_state (b, bb);
  DP_CHECK_MSG (memcmp (ba, bb, n) == 0, when);
  free (ba);
  free (bb);
  return 0;
}

/* create() uses the search's memory once and leaves no trace of it
 * (doppler#4048): a created receiver and a cold one (the pool's) have the
 * same blob when new, give the same symbols and end on the same blob, on one
 * thread and on four: one epoch deep with looks summed non-coherently, a
 * coherent block deep, and a block decided in strips. create() builds the
 * planned workers' scratch and starts no worker; the cold one does neither.
 * Sabotage: drop dp__search_reset() from dp__search_warm() -> the new blobs
 * differ, red; call it from the cold create -> its map has run, red; drop
 * the reserve -> one slot, red. The fine estimator's memory is used by both
 * creates: its window is the one an estimate on zeros leaves. Sabotage: drop
 * that estimate from adr_create() -> red. */
static int
_test_create_warms_the_search (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double fs = SLOW_CR * SLOW_SPC;
  static const struct
  {
    double window_s, span_hz, at_hz;
  } rows[]  = { { 0.0, 5000.0, 2500.0 },
                { 0.02, 5000.0, 2500.0 },
                { 0.02, 1500.0, 1000.0 } };
  int looks = 0, deep = 0, strips = 0;
  for (size_t i = 0; i < 2 * (sizeof rows / sizeof rows[0]); i++)
    {
      const double    w = rows[i / 2].window_s, du = rows[i / 2].span_hz;
      float _Complex *x;
      size_t          n;
      double         *data;
      dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS,
                       rows[i / 2].at_hz, 45.0, 300, 5003, 7, &x, &n, &data);
      const int                       threads = i % 2 ? 4 : 1;
      dp_async_dsss_receiver_state_t *a
          = _slow_rx_by (false, code, 45.0, du, w, 0.0);
      dp_async_dsss_receiver_state_t *b
          = _slow_rx_by (true, code, 45.0, du, w, 0.0);
      DP_REQUIRE (a != NULL && b != NULL);
      looks += a->acq->search->n_noncoh > 1;
      deep += a->acq->search->coherent_bins > 1;
      strips += a->acq->search->map_last != NULL;
      DP_CHECK_MSG (dp__dd_map_epoch_ffts (a->acq->dd_map) > 0,
                    "create ran the search's map");
      DP_CHECK_MSG (dp__dd_map_epoch_ffts (b->acq->dd_map) == 0,
                    "a cold create did not");
      DP_CHECK_EQ_INT (dp__dd_map_slots (a->acq->dd_map),
                       dp_async_dsss_receiver_get_threads (a));
      DP_CHECK_EQ_INT (dp__dd_map_slots (b->acq->dd_map), 1);
      DP_CHECK_MSG (a->acq->pool == NULL, "create starts no worker");
      DP_REQUIRE (a->fine_on && b->fine_on);
      dp_ppe_state_t *e = dp_ppe_create (a->fine_cap, a->fine.max_rate);
      float _Complex *z = calloc (a->fine_cap, sizeof *z);
      DP_REQUIRE (e != NULL && z != NULL);
      (void)dp_ppe_estimate (e, z, a->fine_cap);
      const size_t nw = a->fine_cap * sizeof *e->win;
      DP_CHECK_MSG (memcmp (a->fine_ppe->win, e->win, nw) == 0,
                    "create ran the fine estimator");
      DP_CHECK_MSG (memcmp (b->fine_ppe->win, e->win, nw) == 0,
                    "so did a cold create");
      dp_ppe_destroy (e);
      free (z);
      DP_REQUIRE (_same_blob (a, b, "a new receiver's blob") == 0);
      DP_REQUIRE (dp_async_dsss_receiver_set_threads (a, threads) == DP_OK);
      DP_REQUIRE (dp_async_dsss_receiver_set_threads (b, threads) == DP_OK);
      float _Complex *sa, *sb;
      const size_t    na = _stream (a, x, n, 4093, &sa);
      const size_t    nb = _stream (b, x, n, 4093, &sb);
      DP_CHECK (a->state == DP_ASYNC_DSSS_RX_TRACKING);
      DP_CHECK_EQ_SZ (na, nb);
      DP_CHECK (na > 0 && memcmp (sa, sb, na * sizeof *sa) == 0);
      DP_REQUIRE (_same_blob (a, b, "the blob after the stream") == 0);
      free (sa);
      free (sb);
      free (x);
      free (data);
      dp_async_dsss_receiver_destroy (a);
      dp_async_dsss_receiver_destroy (b);
    }
  DP_REQUIRE_MSG (looks > 0 && deep > strips && strips > 0,
                  "every kind of dwell was run");
  return 0;
}

/* The hand-over's estimate runs on the count set_threads() asked for, where it
 * searches chirp rates, and the symbols are the same. create() has its threads
 * up already, but for a cold one (the pool's), which runs it on one. Sabotage:
 * do not hand the count on -> one thread, red; set it in the hand-over alone,
 * or in both creates -> red. */
static int
_test_fine_estimate_takes_the_threads (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = SLOW_CR * SLOW_SPC;
  float _Complex *x, *sym[2];
  size_t          n, n_sym[2];
  double         *data;
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, 2500.0, 45.0, 300,
                   5003, 7, &x, &n, &data);
  for (int k = 0; k < 2; k++)
    {
      const int                       threads = k ? 2 : 1;
      dp_async_dsss_receiver_state_t *rx
          = _slow_rx (code, 45.0, 5000.0, 0.0, FINE_RATE_HZ_S);
      DP_REQUIRE (rx != NULL && rx->fine_on);
      DP_REQUIRE_MSG (rx->fine_ppe->n_rate > 16, "it searches rates");
      /* the searcher's count, at most one for every eight rates */
      const int most = (int)((rx->fine_ppe->n_rate + 7) / 8);
      const int ask  = rx->acq->search->threads_req;
      const int up   = ask < most ? ask : most;
      DP_CHECK_EQ_INT (dp_ppe_get_threads (rx->fine_ppe), up);
      DP_CHECK ((rx->fine_ppe->pool != NULL) == (up > 1));
      /* A pool's receiver refuses that rate; at its steepest it runs on one.
       */
      DP_CHECK (_slow_rx_by (true, code, 45.0, 5000.0, 0.0, FINE_RATE_HZ_S)
                == NULL);
      dp_async_dsss_receiver_state_t *cold
          = _slow_rx_by (true, code, 45.0, 5000.0, 0.0, 0.0);
      DP_REQUIRE (cold != NULL);
      const double steepest = dp_async_dsss_receiver_max_doppler_rate (
          cold->cn0_dbhz, cold->chip_rate, 1023, true);
      dp_async_dsss_receiver_destroy (cold);
      DP_CHECK (_slow_rx_by (true, code, 45.0, 5000.0, 0.0, 1.001 * steepest)
                == NULL);
      cold = _slow_rx_by (true, code, 45.0, 5000.0, 0.0, 0.999 * steepest);
      DP_REQUIRE (cold != NULL && cold->fine_on && cold->car_order == 2);
      DP_CHECK_EQ_INT (dp_ppe_get_threads (cold->fine_ppe), 1);
      DP_CHECK (cold->fine_ppe->pool == NULL);
      dp_async_dsss_receiver_destroy (cold);
      DP_REQUIRE (dp_async_dsss_receiver_set_threads (rx, threads) == DP_OK);
      n_sym[k] = _stream (rx, x, n, 4093, &sym[k]);
      DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_TRACKING);
      DP_CHECK_EQ_INT (dp_ppe_get_threads (rx->fine_ppe), threads);
      dp_async_dsss_receiver_destroy (rx);
    }
  DP_CHECK_EQ_SZ (n_sym[0], n_sym[1]);
  DP_CHECK (n_sym[0] > 0
            && memcmp (sym[0], sym[1], n_sym[0] * sizeof *sym[0]) == 0);
  free (sym[0]);
  free (sym[1]);
  free (x);
  free (data);
  return 0;
}

/* set_threads() changes the cost and nothing else: five Doppler tiles
 * searched serially and on a pool give the same symbols and the same
 * status, sample for sample. Sabotage: let a tile's rows depend on its
 * worker -> red. */
static int
_test_threads_change_nothing_but_cost (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = SLOW_CR * SLOW_SPC;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, 2500.0, 45.0, 300,
                   5003, 7, &x, &n, &data);
  dp_async_dsss_receiver_state_t *a = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  dp_async_dsss_receiver_state_t *b = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
  DP_REQUIRE (a != NULL && b != NULL);
  DP_REQUIRE (a->acq->search->window_bins == 5); /* something to fan out */
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_set_threads (a, 1), DP_OK);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_set_threads (b, 4), DP_OK);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (a), 1);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (b), 4);
  float _Complex *sa, *sb;
  const size_t    na = _stream (a, x, n, 4093, &sa);
  const size_t    nb = _stream (b, x, n, 4093, &sb);
  DP_CHECK (a->state
            == DP_ASYNC_DSSS_RX_TRACKING); /* the search ran and hit */
  DP_CHECK_EQ_SZ (na, nb);
  DP_CHECK (na > 0 && memcmp (sa, sb, na * sizeof *sa) == 0);
  /* Every running field, through the blob: equal but for the one thread
     count it carries, the search's request (a mutator's value of the
     Correlator's, #2022), found in the blob as the search's own blob. The
     receiver keeps no copy of its own. */
  const size_t   nbytes = dp_async_dsss_receiver_state_bytes (a);
  unsigned char *ba = malloc (nbytes), *bb = malloc (nbytes);
  dp_async_dsss_receiver_get_state (a, ba);
  dp_async_dsss_receiver_get_state (b, bb);
  {
    const size_t   cb  = dp_correlator_state_bytes (a->acq);
    unsigned char *cba = malloc (cb);
    DP_REQUIRE (cba != NULL && cb <= nbytes);
    dp_correlator_get_state (a->acq, cba);
    size_t at = SIZE_MAX;
    for (size_t i = 0; i + cb <= nbytes && at == SIZE_MAX; i++)
      if (memcmp (ba + i, cba, cb) == 0)
        at = i;
    DP_REQUIRE_MSG (at != SIZE_MAX, "the search's blob nests whole");
    const int32_t one = 1;
    memcpy (bb + at + DP_CORRELATOR_SEARCH_EXTRA_OFF
                + offsetof (dp_search_extra_t, threads_req),
            &one, sizeof one);
    free (cba);
  }
  DP_CHECK (memcmp (ba, bb, nbytes) == 0);
  free (ba);
  free (bb);
  /* A regrid to one tile re-applies the cap (#2746) and keeps the request:
     the 4-thread, five-tile receiver runs 1 on one tile, its blob carries
     the 4 it asked for, and a receiver on the same one-tile grid restores
     the 4 and runs 1. Sabotage: drop the re-cap in
     dp_correlator_configure_search_raw -> it runs 4. */
  DP_REQUIRE (dp_async_dsss_receiver_configure_search_raw (b, 1, 1) == 0);
  DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (b), 1);
  DP_CHECK_EQ_INT (b->acq->search->threads_req, 4);
  {
    const size_t   nr   = dp_async_dsss_receiver_state_bytes (b);
    unsigned char *blob = malloc (nr);
    DP_REQUIRE (blob != NULL);
    dp_async_dsss_receiver_get_state (b, blob);
    dp_async_dsss_receiver_state_t *c
        = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
    DP_REQUIRE (c != NULL);
    DP_REQUIRE (dp_async_dsss_receiver_configure_search_raw (c, 1, 1) == 0);
    DP_CHECK_EQ_INT (dp_async_dsss_receiver_set_state (c, blob), DP_OK);
    DP_CHECK_EQ_INT (c->acq->search->threads_req, 4);
    DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (c), 1);
    dp_async_dsss_receiver_destroy (c);
    free (blob);
  }
  /* The request has one home, the search's blob, and a restore reads it
     back as asked: a writer at 0 (the online cores) restores as 0 into a
     reader that asked for 2, whatever either machine's core count. Sabotage:
     have the receiver re-apply the count its writer RAN after the search
     restored its request (the v17 copy) -> the reader asks for that count,
     at least 1, not 0. */
  {
    DP_REQUIRE (dp_async_dsss_receiver_set_threads (a, 0) == DP_OK);
    DP_REQUIRE (a->acq->search->threads_req == 0);
    dp_async_dsss_receiver_state_t *c
        = _slow_rx (code, 45.0, 5000.0, 0.0, 0.0);
    DP_REQUIRE (c != NULL);
    DP_REQUIRE (dp_async_dsss_receiver_set_threads (c, 2) == DP_OK);
    const size_t   nr   = dp_async_dsss_receiver_state_bytes (a);
    unsigned char *blob = malloc (nr);
    DP_REQUIRE (blob != NULL && nr == dp_async_dsss_receiver_state_bytes (c));
    dp_async_dsss_receiver_get_state (a, blob);
    DP_CHECK_EQ_INT (dp_async_dsss_receiver_set_state (c, blob), DP_OK);
    DP_CHECK_EQ_INT (c->acq->search->threads_req, 0);
    DP_CHECK_EQ_INT (dp_async_dsss_receiver_get_threads (c),
                     dp_async_dsss_receiver_get_threads (a));
    dp_async_dsss_receiver_destroy (c);
    free (blob);
  }
  free (sa);
  free (sb);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  return 0;
}

/* A restarted search starts its next dwell on a multiple of one block,
 * D * sf * spc input samples, counted from create (the header's
 * get_coherent_bins()): the engine's own position after the restart is what
 * was fed less what was owed to the boundary. The debt survives a split
 * through the blob, and chunking does not move it. Sabotage: skip the
 * alignment -> the position reads every sample fed; drop samples_in from the
 * blob -> the resumed receiver pays a different debt. */
static int
_test_dwells_start_on_the_block_grid (void)
{
  /* CODE7 at 1 Mchip/s: a 7 us epoch. A symbol of 4.5 of them and a gap of
     three: 13.5 epochs of window -> 12 whole -> D = 6, a block of
     6 * 7 * 4 = 168 samples. */
  const double    rs          = 1.0e6 / (7.0 * 4.5);
  const double    code_only_s = 3.0 / rs;
  const size_t    block       = 6 * 7 * 4;
  const size_t    fed_before  = 1000; /* 1000 % 168 = 160: 8 owed after */
  const size_t    owed        = block - fed_before % block;
  float _Complex *pre         = _noise_tail (fed_before, 4.0e6, 40.0, 3);
  float _Complex *post        = _noise_tail (500, 4.0e6, 40.0, 4);
  float _Complex out[600];

  for (size_t chunk = 1; chunk <= 500; chunk = chunk * 3 + 4)
    {
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          CODE7, 7, 1.0e6, rs, 4.0 * 1.0e6, 2, 40.0, 1e-9, 0.9, 500.0, 4, 8, 0,
          0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
          dp_gap_frame (code_only_s, rs), 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (rx != NULL);
      DP_REQUIRE (dp_async_dsss_receiver_get_coherent_bins (rx) == 6);
      (void)dp_async_dsss_receiver_steps (rx, pre, fed_before, out, 600);
      /* From create the grid starts at sample 0: nothing was owed. */
      DP_CHECK_EQ_U64 (dp_correlator_position (rx->acq), (uint64_t)fed_before);
      dp_async_dsss_receiver_reset (rx);
      for (size_t pos = 0; pos < 500; pos += chunk)
        {
          const size_t take = pos + chunk <= 500 ? chunk : 500 - pos;
          (void)dp_async_dsss_receiver_steps (rx, post + pos, take, out, 600);
          const size_t fed = pos + take;
          DP_CHECK_EQ_U64 (dp_correlator_position (rx->acq),
                           (uint64_t)(fed > owed ? fed - owed : 0));
        }
      DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_SEARCHING);
      dp_async_dsss_receiver_destroy (rx);
    }

  /* Split mid-debt: 3 of the 8 paid, the blob taken, the rest fed to both. */
  dp_async_dsss_receiver_state_t *a = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, rs, 4.0 * 1.0e6, 2, 40.0, 1e-9, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (code_only_s, rs), 0.0, true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *b = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, rs, 4.0 * 1.0e6, 2, 40.0, 1e-9, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (code_only_s, rs), 0.0, true, -1, 0, 0.0);
  DP_REQUIRE (a != NULL && b != NULL);
  (void)dp_async_dsss_receiver_steps (a, pre, fed_before, out, 600);
  dp_async_dsss_receiver_reset (a);
  (void)dp_async_dsss_receiver_steps (a, post, 3, out, 600);
  DP_CHECK (a->align_pending);
  const size_t   nbytes = dp_async_dsss_receiver_state_bytes (a);
  unsigned char *blob   = malloc (nbytes);
  dp_async_dsss_receiver_get_state (a, blob);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (b, blob) == DP_OK);
  (void)dp_async_dsss_receiver_steps (a, post + 3, 497, out, 600);
  (void)dp_async_dsss_receiver_steps (b, post + 3, 497, out, 600);
  DP_CHECK_EQ_U64 (dp_correlator_position (a->acq), (uint64_t)(500 - owed));
  DP_CHECK_EQ_U64 (dp_correlator_position (b->acq), (uint64_t)(500 - owed));
  /* A flag that is not a flag is a forged blob. */
  dp_async_dsss_receiver_extra_t *extra
      = (dp_async_dsss_receiver_extra_t *)(blob + sizeof (dp_state_hdr_t));
  extra->align_pending = 2;
  DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID);
  free (blob);
  free (pre);
  free (post);
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  return 0;
}

/* What the depth is for: a signal too weak for the epoch-by-epoch search to
 * decide inside one code-only window is found inside it at D = 90. 32 dB-Hz
 * at the design point: D = 90 decides on one 30 ms block, D = 1 sized for
 * the same C/N0 needs 256 looks (85 ms), past the 63 ms window. The found
 * Doppler is the emitter's to within one D = 90 bin (33 Hz), so the hit is
 * the signal and not a false alarm. Sabotage: create the engine at D = 1
 * regardless -> red. */
static int
_test_depth_finds_what_one_epoch_misses (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double fs      = SLOW_CR * SLOW_SPC;
  const double tsym    = fs / SLOW_RS;
  const size_t w_sym   = 170;
  const double doppler = 150.0;
  for (uint32_t seed = 1; seed <= 3; seed++)
    {
      float _Complex *x;
      size_t          n;
      double         *data;
      dp_dsss_windowed_capture (code, 1023, SLOW_SPC, fs, tsym, doppler, 32.0,
                                w_sym, 0, seed, w_sym, w_sym + 400, &x, &n,
                                &data);
      const size_t    win = (size_t)((double)w_sym * tsym);
      float _Complex *out = malloc (win * sizeof *out);
      for (int deep = 0; deep < 2; deep++)
        {
          dp_async_dsss_receiver_state_t *rx = _slow_rx (
              code, 32.0, 500.0, deep ? (double)w_sym / SLOW_RS : 0.0, 0.0);
          DP_REQUIRE (rx != NULL);
          DP_REQUIRE (dp_async_dsss_receiver_get_coherent_bins (rx)
                      == (deep ? 90u : 1u));
          (void)dp_async_dsss_receiver_steps (rx, x, win, out, win);
          if (deep)
            {
              DP_CHECK_MSG (rx->state != DP_ASYNC_DSSS_RX_SEARCHING,
                            "D = 90 finds it inside the window");
              DP_CHECK (fabs (rx->seed_doppler_hz_est - doppler)
                        < SLOW_CR / 1023.0 / 90.0);
            }
          else
            DP_CHECK_MSG (rx->state == DP_ASYNC_DSSS_RX_SEARCHING
                              && rx->refused_hits == 0,
                          "D = 1 has not decided inside the window");
          dp_async_dsss_receiver_destroy (rx);
        }
      free (out);
      free (x);
      free (data);
    }
  return 0;
}

/* Two emitters on one Gold code at the design point, their code phases
 * ~400 chips apart: A at 50 dB-Hz carries the noise, and B, rendered all
 * but clean and scaled by 10^(-below_db / 20), sits below_db under it (the
 * capture's cn0_dbhz sets the NOISE; the signal is unit amplitude), over
 * n_sym symbols. The stream the rank tests feed. `which` 1 = A alone, 2 =
 * B alone, 3 = both. Caller frees. */
#define TWO_A_DBHZ 50.0
static float _Complex *
_two_emitters (const uint8_t *code, int which, double below_db, size_t n_sym,
               size_t *n_out)
{
  const double    fs = SLOW_CR * SLOW_SPC, tsym = fs / SLOW_RS;
  float _Complex *a, *b;
  size_t          na, nb;
  double         *da, *db;
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, tsym, 200.0, TWO_A_DBHZ, n_sym,
                   1000, 11, &a, &na, &da);
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, tsym, -300.0, 120.0, n_sym, 200,
                   12, &b, &nb, &db);
  const size_t n  = na < nb ? na : nb;
  const float  gb = (float)pow (10.0, -below_db / 20.0);
  for (size_t i = 0; i < n; i++)
    a[i] = (which & 1 ? a[i] : 0) + (which & 2 ? gb * b[i] : 0);
  free (b);
  free (da);
  free (db);
  *n_out = n;
  return a;
}

/* Feed `rx` until it leaves searching (or the stream ends); return the
 * samples fed. */
static size_t
_until_seeded (dp_async_dsss_receiver_state_t *rx, const float _Complex *x,
               size_t n)
{
  float _Complex out[4096];
  size_t pos = 0;
  while (pos < n && rx->state == DP_ASYNC_DSSS_RX_SEARCHING)
    {
      const size_t take = n - pos < 3001 ? n - pos : 3001;
      (void)dp_async_dsss_receiver_steps (rx, x + pos, take, out, 4096);
      pos += take;
    }
  return pos;
}

static double
_chip_dist (double a, double b, double l)
{
  double d = fabs (a - b);
  return d > l / 2 ? l - d : d;
}

/* The rank tests' search: designed at B's level less the worst case A's
 * code can take off B's peak, for a per-dwell Pd of `pd`. The worst case
 * is Gold-1023's largest sidelobe, t(10) = 2^6 + 1 = 65 of 1023, from an A
 * `below_db` stronger, adding against B's amplitude: a margin of
 * -20 log10 (1 - 10^(below_db / 20) 65 / 1023) dB. Returns the receiver and
 * the Pd its search predicts at that design point (the correlator's
 * dp_det_pd_noncoherent() model, averaged over the straddle priors:
 * dp_correlator_get_pd_predicted()); a lower bound for B, which is the
 * margin stronger. */
#define TWO_PD 0.999999
static dp_async_dsss_receiver_state_t *
_rank_rx (const uint8_t *code, double below_db, double pd, double *margin_db,
          double *pd_pred)
{
  *margin_db
      = -20.0 * log10 (1.0 - pow (10.0, below_db / 20.0) * 65.0 / 1023.0);
  const double                    design = TWO_A_DBHZ - below_db - *margin_db;
  dp_async_dsss_receiver_state_t *r      = dp_async_dsss_receiver_create (
      code, 1023, SLOW_CR, SLOW_RS, SLOW_CR * (double)SLOW_SPC, 2, design,
      1e-3, pd, 500.0, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0,
      false, NULL, 0.0, true, -1, 0, 0.0);
  /* NaN when it was not built or does not serve it: the caller's
     requirement on the Pd then refuses it. */
  *pd_pred = NAN;
  if (r && dp_correlator_get_pd_predicted (r->acq, pd_pred) != DP_OK)
    *pd_pred = NAN;
  return r;
}

/* The controller's levers (design async-dsss-receiver.md §7.2): two
 * searchers on one stream at ranks 0 and 1 take the two signals, the
 * stronger at rank 0, in the SAME dwell; an excluded code phase is never
 * taken, so rank 0 with A excluded takes B; and a dwell with no peak at the
 * rank seeds nothing. Each signal's own phase comes from a rank-0
 * receiver fed it alone.
 *
 * "The same dwell" is a certainty only where B's Pd a dwell is: B sits 10
 * dB under A (the ranking is never in doubt) and the search is designed
 * at B's level less the worst sidelobe margin for Pd 1 - 1e-6
 * (_rank_rx()). The failing case is the scene this test first ran: B 3 dB
 * under A, designed at 47 dB-Hz for Pd 0.9 -- B is detected in a given
 * dwell at about 0.9, so "the same dwell" failed about one run in ten
 * (at0 == at1); its derivation is refused below. Sabotage: ignore the
 * rank -> both take A; ignore the exclusions -> the excluded receiver
 * takes A; drop the duplicate rule -> rank 1 takes A's neighbouring
 * cell. */
static int
_test_ranks_and_exclusions_split_two_signals (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    below = 10.0;
  size_t          n, na, nb;
  float _Complex *both = _two_emitters (code, 3, below, 200, &n);
  float _Complex *xa   = _two_emitters (code, 1, below, 200, &na);
  float _Complex *xb   = _two_emitters (code, 2, below, 200, &nb);

  double                          margin, pd, margin3, pd3;
  dp_async_dsss_receiver_state_t *ra
      = _rank_rx (code, below, TWO_PD, &margin, &pd);
  dp_async_dsss_receiver_state_t *rb
      = _rank_rx (code, below, TWO_PD, &margin, &pd);
  dp_async_dsss_receiver_state_t *r0
      = _rank_rx (code, below, TWO_PD, &margin, &pd);
  dp_async_dsss_receiver_state_t *r1
      = _rank_rx (code, below, TWO_PD, &margin, &pd);
  dp_async_dsss_receiver_state_t *rx
      = _rank_rx (code, below, TWO_PD, &margin, &pd);
  /* The failing case: the old scene's design, 3 dB, Pd 0.9. */
  dp_async_dsss_receiver_state_t *r3
      = _rank_rx (code, 3.0, 0.9, &margin3, &pd3);
  printf ("  rank split: B %.0f dB under a %.0f dB-Hz A, worst sidelobe "
          "margin %.2f dB, search designed at %.2f dB-Hz: predicted Pd a "
          "dwell %.7f (needs >= %.6f); the 3 dB scene at Pd 0.9: margin "
          "%.2f dB, predicted %.4f\n",
          below, TWO_A_DBHZ, margin, TWO_A_DBHZ - below - margin, pd, TWO_PD,
          margin3, pd3);
  DP_REQUIRE (ra && rb && r0 && r1 && rx && r3);
  DP_REQUIRE_MSG (pd >= TWO_PD, "B is found in a given dwell");
  DP_CHECK_MSG (pd3 < TWO_PD, "control: the 3 dB scene's design does not "
                              "make 'the same dwell' a certainty");
  dp_async_dsss_receiver_destroy (r3);
  /* From two epochs in, where both emitters are on: every dwell then sees
     both whole, so their strengths alone order them. */
  const size_t on = 2 * 2046;
  (void)_until_seeded (ra, xa + on, na - on);
  (void)_until_seeded (rb, xb + on, nb - on);
  DP_REQUIRE (ra->state != DP_ASYNC_DSSS_RX_SEARCHING
              && rb->state != DP_ASYNC_DSSS_RX_SEARCHING);
  const double pa = ra->seed_chip_phase, pb = rb->seed_chip_phase;
  DP_REQUIRE (_chip_dist (pa, pb, 1023.0) > 100.0);

  DP_CHECK (dp_async_dsss_receiver_set_rank (r1, 1) == DP_OK);
  const size_t at0 = _until_seeded (r0, both + on, n - on);
  const size_t at1 = _until_seeded (r1, both + on, n - on);
  DP_CHECK (r0->state != DP_ASYNC_DSSS_RX_SEARCHING
            && r1->state != DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (at0 == at1); /* one dwell: the same call seeded both */
  DP_CHECK (_chip_dist (r0->seed_chip_phase, pa, 1023.0) <= 1.0);
  DP_CHECK (_chip_dist (r1->seed_chip_phase, pb, 1023.0) <= 1.0);

  /* A excluded, rank 0: takes B. The exclusion is given a chip off A's
     phase and across the wrap (+1023), so the zone, not equality, and the
     fold both carry it. */
  const double ex[1] = { pa + 0.9 + 1023.0 };
  DP_CHECK (dp_async_dsss_receiver_set_exclusions (rx, ex, 1) == DP_OK);
  (void)_until_seeded (rx, both + on, n - on);
  DP_CHECK (rx->state != DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (_chip_dist (rx->seed_chip_phase, pb, 1023.0) <= 1.0);

  dp_async_dsss_receiver_destroy (ra);
  dp_async_dsss_receiver_destroy (rb);
  dp_async_dsss_receiver_destroy (r0);
  dp_async_dsss_receiver_destroy (r1);
  dp_async_dsss_receiver_destroy (rx);

  /* A alone: excluded, it is never taken at any Doppler, dwell after
     dwell; and at rank 1 there is no second signal to take. Either way the
     search goes on, and the engine is fed every sample exactly once -- its
     position is what was fed (the rest resumes at dp_correlator_consumed(),
     not at the hit: resuming at the hit re-fed the carry). */
  for (int k = 0; k < 2; k++)
    {
      dp_async_dsss_receiver_state_t *r = _slow_rx (code, 47.0, 500.0, 0, 0);
      DP_REQUIRE (r != NULL);
      if (k == 0)
        DP_CHECK (dp_async_dsss_receiver_set_exclusions (r, &pa, 1) == DP_OK);
      else
        DP_CHECK (dp_async_dsss_receiver_set_rank (r, 1) == DP_OK);
      const size_t fed = _until_seeded (r, xa, na);
      DP_CHECK_MSG (r->state == DP_ASYNC_DSSS_RX_SEARCHING,
                    k ? "rank 1 of one signal" : "excluded signal taken");
      DP_CHECK_EQ_U64 (dp_correlator_position (r->acq), (uint64_t)fed);
      DP_CHECK_EQ_U64 (dp_async_dsss_receiver_status (r).state_samples,
                       (uint64_t)fed);
      dp_async_dsss_receiver_destroy (r);
    }
  free (both);
  free (xa);
  free (xb);
  return 0;
}

/* The sidelobe rule's near-far range does not narrow with the number of
 * signals on the air (doppler#2554). Five strong emitters, each 10 dB
 * above a weak one W and all excluded, on one Gold code at distinct code
 * phases and carriers, each on a Doppler row of its own (modulo the epoch
 * rate): a rank-0 search must take W. 10 dB is well inside the -16.95 dB
 * sidelobe level, so W is a signal against any one of them; a bound summed
 * over all five read W as their sidelobes and never took it. Run on a
 * one-epoch search over data and on the specification frame's deep block (D =
 * 90, 450 code-only symbols in 500). Each emitter's phase comes from a rank-0
 * receiver fed it alone. Sabotage: sum every stronger emitter in
 * adr_sidelobe_bound() -> red at D = 1; sum them regardless of row at
 * D > 1 -> red at D = 90. */
static int
_near_far_many (int deep)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double fs = SLOW_CR * SLOW_SPC, tsym = fs / SLOW_RS;
  enum
  {
    NS = 5
  };
  const double dop[NS + 1]
      = { 700.0, 200.0, -1200.0, 2300.0, -2900.0, 4100.0 };
  const size_t    pre[NS + 1] = { 900, 0, 300, 600, 1300, 1700 };
  const float     gain        = 3.16227766f; /* +10 dB */
  float _Complex *x[NS + 1];
  size_t          len[NS + 1], n = (size_t)-1;
  double         *data;
  /* W carries the noise at 50 dB-Hz; the strong ones are rendered clean. */
  for (size_t k = 0; k <= NS; k++)
    {
      dp_dsss_windowed_capture (code, 1023, SLOW_SPC, fs, tsym, dop[k],
                                k ? 120.0 : 50.0, deep ? 600 : 60, pre[k],
                                21 + (uint32_t)k, deep ? 450 : 0,
                                deep ? 500 : 0, &x[k], &len[k], &data);
      free (data);
      if (len[k] < n)
        n = len[k];
    }
  float _Complex *all   = malloc (n * sizeof *all);
  float _Complex *alone = malloc (n * sizeof *alone);
  DP_REQUIRE (all && alone);
  double phase[NS + 1];
  for (size_t i = 0; i < n; i++)
    {
      all[i] = x[0][i];
      for (size_t k = 1; k <= NS; k++)
        all[i] += gain * x[k][i];
    }
  /* From two epochs in, where every emitter is on. */
  const size_t on = 2 * 2046 + 1700;
  for (size_t k = 0; k <= NS; k++)
    {
      for (size_t i = 0; i < n; i++)
        alone[i] = (k ? gain : 1.0f) * x[k][i];
      dp_async_dsss_receiver_state_t *r = _slow_rx (
          code, 47.0, 5000.0, deep ? 450.0 / SLOW_RS : 0, deep ? 500.0 : 0);
      DP_REQUIRE (r != NULL);
      (void)_until_seeded (r, alone + on, n - on);
      DP_REQUIRE (r->state != DP_ASYNC_DSSS_RX_SEARCHING);
      phase[k] = r->seed_chip_phase;
      dp_async_dsss_receiver_destroy (r);
    }
  for (size_t j = 0; j <= NS; j++)
    for (size_t k = j + 1; k <= NS; k++)
      DP_REQUIRE (_chip_dist (phase[j], phase[k], 1023.0) > 50.0);
  dp_async_dsss_receiver_state_t *rx = _slow_rx (
      code, 47.0, 5000.0, deep ? 450.0 / SLOW_RS : 0, deep ? 500.0 : 0);
  DP_REQUIRE (rx != NULL);
  DP_REQUIRE ((dp_async_dsss_receiver_get_coherent_bins (rx) > 1) == deep);
  DP_CHECK (dp_async_dsss_receiver_set_exclusions (rx, phase + 1, NS)
            == DP_OK);
  (void)_until_seeded (rx, all + on, n - on);
  DP_CHECK_MSG (rx->state != DP_ASYNC_DSSS_RX_SEARCHING,
                deep ? "D=90: W was not taken beside five stronger signals"
                     : "D=1: W was not taken beside five stronger signals");
  DP_CHECK (_chip_dist (rx->seed_chip_phase, phase[0], 1023.0) <= 1.0);
  dp_async_dsss_receiver_destroy (rx);
  for (size_t k = 0; k <= NS; k++)
    free (x[k]);
  free (all);
  free (alone);
  return 0;
}

static int
_test_near_far_range_holds_with_many_signals (void)
{
  DP_CHECK (_near_far_many (0) == 0);
  DP_CHECK (_near_far_many (1) == 0);
  return 0;
}

/* The pool's two modes (docs/design/async-dsss-receiver.md §5, §6): one
 * search-only receiver and one pooled receiver fed the same stream in calls
 * of 3,001 samples -- not a code period, so a dwell ends inside a call and
 * its pick is carried to the call's end -- the pick seeding the idle one
 * after each call, as the controller does. The search-only receiver never
 * leaves its search and reports a pick; the pooled one runs no search of its
 * own (its engine never moves) until it is seeded from that pick, then tracks.
 * Reset sends the pooled one back to idle, and turning pooled off restarts its
 * search. Sabotage, each red: report the pick's phase at the dwell's end
 * instead of the call's (it misses the capture's chip clock at the call's end,
 * which the refine would otherwise pull in and hide); leave a pooled receiver
 * searching for itself (its engine moves); seed a search-only receiver itself
 * (it leaves its search). */
static int
_test_pooled_and_search_only (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = SLOW_CR * SLOW_SPC;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, 1500.0, 55.0, 900,
                   777, 41, &x, &n, &data);
  dp_async_dsss_receiver_state_t *srch = _slow_rx (code, 47.0, 5000.0, 0, 0);
  dp_async_dsss_receiver_state_t *rx   = _slow_rx (code, 47.0, 5000.0, 0, 0);
  DP_REQUIRE (srch && rx);
  DP_CHECK (dp_async_dsss_receiver_set_search_only (srch, 1) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_set_search_only (
                srch, DP_ASYNC_DSSS_RX_MAX_PEAKS + 1)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_set_pooled (rx, true) == DP_OK);
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_IDLE);
  static float _Complex out[8192];
  const size_t P      = 3001;
  size_t       seeded = 0, picks = 0;
  for (size_t off = 0; off + P <= n; off += P)
    {
      (void)dp_async_dsss_receiver_steps (srch, x + off, P, out, 8192);
      (void)dp_async_dsss_receiver_steps (rx, x + off, P, out, 8192);
      double       ph[4], dop[4], cn0[4];
      const size_t k
          = dp_async_dsss_receiver_take_picks (srch, ph, dop, cn0, 4);
      /* The pick's phase is at the call's end: the capture's chip clock
         there, (end - 777) / 2 chips from the code's start (777 samples
         of lead-in, two a chip, no dilation without a carrier). */
      if (k && picks == 0)
        {
          const double end = (double)(off + P);
          DP_CHECK (
              _chip_dist (ph[0], fmod ((end - 777.0) / 2.0, 1023.0), 1023.0)
              <= 0.5);
        }
      picks += k;
      if (k && rx->state == DP_ASYNC_DSSS_RX_IDLE)
        {
          DP_CHECK (dp_correlator_position (rx->acq)
                    == 0); /* never searched */
          DP_CHECK (dp_async_dsss_receiver_seed (rx, ph[0], dop[0], cn0[0])
                    == DP_OK);
          seeded = off;
        }
    }
  DP_CHECK (picks >= 1);
  DP_CHECK (srch->state == DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (seeded > 0);
  DP_CHECK_MSG (rx->state == DP_ASYNC_DSSS_RX_TRACKING,
                "a pooled receiver seeded from the pick does not track");
  DP_CHECK (dp_correlator_position (rx->acq) == 0);
  dp_async_dsss_receiver_reset (rx);
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_IDLE);
  /* A pick that waits, and a reset: it is of the old stream, so nothing is
     handed out, and the next stream gives picks again. Sabotage: reset()
     leaves the picks -> red. */
  for (int reset = 0; reset < 2; reset++)
    {
      for (size_t off = 0; off + P <= n; off += P)
        (void)dp_async_dsss_receiver_steps (srch, x + off, P, out, 8192);
      if (reset)
        dp_async_dsss_receiver_reset (srch);
      double       ph[4], dop[4], cn0[4];
      const size_t k
          = dp_async_dsss_receiver_take_picks (srch, ph, dop, cn0, 4);
      DP_CHECK_MSG (reset ? k == 0 : k >= 1,
                    "a pick waits until it is taken, or a reset");
    }
  /* Both mutators travel (#2022): a fresh receiver restored from each
     blob is pooled and idle, or search-only with the same pick count.
     Sabotage: drop either field from get_state() -> red. */
  {
    dp_async_dsss_receiver_state_t *fresh
        = _slow_rx (code, 47.0, 5000.0, 0, 0);
    DP_REQUIRE (fresh != NULL);
    void *blob = malloc (dp_async_dsss_receiver_state_bytes (rx));
    dp_async_dsss_receiver_get_state (rx, blob);
    DP_CHECK (dp_async_dsss_receiver_set_state (fresh, blob) == DP_OK);
    DP_CHECK (fresh->pooled && fresh->state == DP_ASYNC_DSSS_RX_IDLE);
    free (blob);
    (void)dp_async_dsss_receiver_set_search_only (srch, 3);
    blob = malloc (dp_async_dsss_receiver_state_bytes (srch));
    dp_async_dsss_receiver_get_state (srch, blob);
    DP_CHECK (dp_async_dsss_receiver_set_state (fresh, blob) == DP_OK);
    DP_CHECK (fresh->pick_want == 3 && !fresh->pooled);
    free (blob);
    dp_async_dsss_receiver_destroy (fresh);
  }
  DP_CHECK (dp_async_dsss_receiver_set_pooled (rx, false) == DP_OK);
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_SEARCHING);
  dp_async_dsss_receiver_destroy (srch);
  dp_async_dsss_receiver_destroy (rx);
  free (x);
  free (data);
  return 0;
}

/* A controller that reads the search once every several calls (the pool's
 * group, async-dsss-receiver.md §5) gets what one reading every call gets:
 * the capture of _test_pooled_and_search_only(), calls of 3,001 samples,
 * where the code phase at sample s is (s - 777) / 2 chips.
 *
 * - Picks taken only every take_every calls (two dwells or more, at least
 *   TAKE_EVERY) name the sample after the last
 *   one fed: the first is that sample's chip clock within half a chip,
 *   though its dwell ended calls before.
 * - Every dwell in between picked the one emitter; the waiting list holds
 *   it once.
 * - Exclusions set once, at sample 0, to the emitter's phase there keep it
 *   out of every dwell after, though each decides many calls later.
 *
 * Sabotages, each red: take a pick at its own call's end (no carry) -> the
 * phase check; append a repeated pick -> the count; carry exclusions from
 * the deciding call's first sample instead of the one they were set at ->
 * the emitter is picked. */
#define TAKE_EVERY 5u
static int
_test_picks_and_exclusions_carry (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = SLOW_CR * SLOW_SPC;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, 1500.0, 55.0, 900,
                   777, 41, &x, &n, &data);
  dp_async_dsss_receiver_state_t *srch = _slow_rx (code, 47.0, 5000.0, 0, 0);
  dp_async_dsss_receiver_state_t *excl = _slow_rx (code, 47.0, 5000.0, 0, 0);
  DP_REQUIRE (srch && excl);
  DP_REQUIRE (dp_async_dsss_receiver_set_search_only (srch, 4) == DP_OK);
  DP_REQUIRE (dp_async_dsss_receiver_set_search_only (excl, 4) == DP_OK);
  const double at0 = fmod (-777.0 / 2.0 + 1023.0, 1023.0);
  DP_REQUIRE (dp_async_dsss_receiver_set_exclusions (excl, &at0, 1) == DP_OK);
  static float _Complex out[8192];
  const size_t P     = 3001;
  size_t       takes = 0, most = 0, excluded_picks = 0, calls = 0;
  /* The premise the sabotages need: at least two dwells decide inside one
     take window, a dwell being coherent_bins x n_noncoh code periods of
     2,046 samples. The window is sized from the dwell (at least TAKE_EVERY
     calls), and the excluding twin is built the same, so its search
     decides the same dwells. */
  const dp_correlator_search_t *sr = srch->acq->search;
  const double                  dwell_samples
      = (double)(sr->coherent_bins * sr->n_noncoh) * 1023.0 * SLOW_SPC;
  size_t take_every = (size_t)ceil (2.0 * dwell_samples / (double)P);
  if (take_every < TAKE_EVERY)
    take_every = TAKE_EVERY;
  DP_REQUIRE_MSG ((double)(take_every * P) >= 2.0 * dwell_samples,
                  "two dwells decide inside one take window");
  DP_REQUIRE (excl->acq->search->coherent_bins == sr->coherent_bins
              && excl->acq->search->n_noncoh == sr->n_noncoh);
  for (size_t off = 0; off + P <= n; off += P, calls++)
    {
      (void)dp_async_dsss_receiver_steps (srch, x + off, P, out, 8192);
      (void)dp_async_dsss_receiver_steps (excl, x + off, P, out, 8192);
      if (srch->n_picks > most)
        most = srch->n_picks;
      double ph[8], dop[8], cn0[8];
      excluded_picks
          += dp_async_dsss_receiver_take_picks (excl, ph, dop, cn0, 8);
      if ((calls + 1) % take_every)
        continue;
      const size_t k
          = dp_async_dsss_receiver_take_picks (srch, ph, dop, cn0, 8);
      if (k && takes++ == 0)
        {
          const double end = (double)(off + P);
          DP_CHECK (
              _chip_dist (ph[0], fmod ((end - 777.0) / 2.0, 1023.0), 1023.0)
              <= 0.5);
        }
    }
  /* The positive control: the twin's search found the emitter at more
     than one take, so the excluding receiver's dwells decided too and its
     empty list is the exclusion's doing. */
  DP_REQUIRE (takes >= 2);
  DP_CHECK (most == 1);
  DP_CHECK (excluded_picks == 0);
  dp_async_dsss_receiver_destroy (srch);
  dp_async_dsss_receiver_destroy (excl);
  free (x);
  free (data);
  return 0;
}

/* Two equal emitters on ONE carrier stack their sidelobes on one cell
 * (doppler#2556, review 5630513120). On a deep block over a code-only
 * window an emitter's Doppler-offset sidelobes are fixed cells on its own
 * Doppler row, so two emitters on the same row can put theirs on one cell
 * and together pass a bound that only the stronger one sets. Hand-built
 * geometries from the reviews, D = 90 on the specification frame, B clean at
 * A's amplitude: A at 1500 Hz with B on its carrier 674 chips after it, or at
 * -4500 Hz (the same row modulo the epoch rate) 426 chips after it, two
 * draws each; and A at -994 Hz with B at -977 Hz, 367 chips after it,
 * draw 9 -- 17 Hz apart, the two quantize to ADJACENT rows (review
 * 5630995725). Neither a rank-2 search nor one with A and B excluded may
 * leave searching. Sabotage: bound by the strongest alone at D > 1 -> red;
 * reach half a row instead of a row and a half -> red on the third. */
static int
_test_two_emitters_sidelobes_stack (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double fs = SLOW_CR * SLOW_SPC, tsym = fs / SLOW_RS;
  const struct
  {
    double   lag, fa, fb;
    uint32_t sd;
  } cases[] = { { 674.0, 1500.0, 1500.0, 1 },
                { 674.0, 1500.0, 1500.0, 2 },
                { 426.0, 1500.0, -4500.0, 1 },
                { 426.0, 1500.0, -4500.0, 2 },
                { 367.0, -994.0, -977.0, 9 } };
  int taken = 0;
  for (size_t g = 0; g < sizeof cases / sizeof cases[0]; g++)
    {
      const uint32_t sd = cases[g].sd;
      {
        const size_t dB = (size_t)llround ((1023.0 - cases[g].lag) * SLOW_SPC);
        const size_t p0 = 300 + 37 * sd;
        float _Complex *a, *b;
        size_t          na, nb;
        double         *da, *db;
        dp_dsss_windowed_capture (code, 1023, SLOW_SPC, fs, tsym, cases[g].fa,
                                  80.0, 600, p0, sd, 450, 500, &a, &na, &da);
        dp_dsss_windowed_capture (code, 1023, SLOW_SPC, fs, tsym, cases[g].fb,
                                  300.0, 600, p0 + dB, 100 + sd, 450, 500, &b,
                                  &nb, &db);
        const size_t    n   = na < nb ? na : nb;
        float _Complex *all = malloc (n * sizeof *all);
        DP_REQUIRE (all != NULL);
        for (size_t i = 0; i < n; i++)
          all[i] = a[i] + b[i];
        const size_t    on = p0 + dB + 2 * 2046;
        double          ph[2];
        float _Complex *one[2] = { a, b };
        for (size_t k = 0; k < 2; k++)
          {
            dp_async_dsss_receiver_state_t *r
                = _slow_rx (code, 47.0, 5000.0, 450.0 / SLOW_RS, 500.0);
            DP_REQUIRE (r != NULL);
            (void)_until_seeded (r, one[k] + on, n - on);
            DP_REQUIRE (r->state != DP_ASYNC_DSSS_RX_SEARCHING);
            ph[k] = r->seed_chip_phase;
            dp_async_dsss_receiver_destroy (r);
          }
        dp_async_dsss_receiver_state_t *r2
            = _slow_rx (code, 47.0, 5000.0, 450.0 / SLOW_RS, 500.0);
        dp_async_dsss_receiver_state_t *rx
            = _slow_rx (code, 47.0, 5000.0, 450.0 / SLOW_RS, 500.0);
        DP_REQUIRE (r2 && rx);
        DP_REQUIRE (dp_async_dsss_receiver_get_coherent_bins (r2) == 90);
        DP_CHECK (dp_async_dsss_receiver_set_rank (r2, 2) == DP_OK);
        DP_CHECK (dp_async_dsss_receiver_set_exclusions (rx, ph, 2) == DP_OK);
        (void)_until_seeded (r2, all + on, n - on);
        (void)_until_seeded (rx, all + on, n - on);
        if (r2->state != DP_ASYNC_DSSS_RX_SEARCHING
            || rx->state != DP_ASYNC_DSSS_RX_SEARCHING)
          {
            DP_TEST_ERR ("  lag %.0f fa %+.0f fb %+.0f draw %u: rank 2 %d, "
                         "excluded %d\n",
                         cases[g].lag, cases[g].fa, cases[g].fb, sd, r2->state,
                         rx->state);
            taken++;
          }
        dp_async_dsss_receiver_destroy (r2);
        dp_async_dsss_receiver_destroy (rx);
        free (a);
        free (b);
        free (da);
        free (db);
        free (all);
      }
    }
  DP_CHECK_MSG (taken == 0, "two emitters' stacked sidelobes were taken");
  return 0;
}

/* One signal holds ONE place in the ranking. A strong emitter between two
 * Doppler tiles (1.5 kHz, tiles 3 kHz apart over +/-5 kHz) peaks in both
 * at its own code phase; the engine's own zone is per Doppler bin, so the
 * list carries it twice, and only the receiver's duplicate rule makes the
 * second copy no second signal. Rank 0 takes it; rank 1 finds nothing.
 * Sabotage: drop the duplicate rule -> rank 1 seeds on the copy. */
static int
_test_one_signal_holds_one_rank (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = SLOW_CR * SLOW_SPC;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, 1500.0, 70.0, 60, 0,
                   5, &x, &n, &data);
  for (size_t r = 0; r < 2; r++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _slow_rx (code, 60.0, 5000.0, 0.0, 0.0);
      DP_REQUIRE (rx != NULL && rx->acq->search->window_bins > 1);
      DP_CHECK (dp_async_dsss_receiver_set_rank (rx, r) == DP_OK);
      (void)_until_seeded (rx, x, n);
      DP_CHECK_MSG ((rx->state != DP_ASYNC_DSSS_RX_SEARCHING) == (r == 0),
                    r ? "rank 1 seeded on the one signal's copy"
                      : "rank 0 missed the signal");
      dp_async_dsss_receiver_destroy (rx);
    }
  free (x);
  free (data);
  return 0;
}

/* Rule 2 as written: every emitter's exact ratio, then the bound. What
   dp__async_dsss_receiver_is_sidelobe() has to answer with fewer. */
static bool
_sidelobe_rule (const dp_async_dsss_receiver_state_t *s,
                const dp_correlator_hit_t *cand, const dp_correlator_hit_t *em,
                const double *stat, size_t n, double gate, double *bound)
{
  const bool   deep = s->acq->search->coherent_bins > 1;
  const double fe   = s->acq->search->chip_rate / (double)s->code_len;
  const double fl
      = deep ? pow (10.0, dp_correlator_dsl_db (s->acq) / 20.0) : 0.0;
  double worst = 0.0, sum = 0.0;
  for (size_t j = 0; j < n; j++)
    {
      const double v
          = stat[j]
            * fmax (fl, dp_correlator_sidelobe_ratio (s->acq, &em[j], cand));
      const double d = dp_fmod_pos (
          dp_correlator_bin_doppler_hz (s->acq, cand->row)
              - dp_correlator_bin_doppler_hz (s->acq, em[j].row),
          fe);
      worst = fmax (worst, v);
      if (fmin (d, fe - d) <= 1.5 * s->acq->search->doppler_res_hz)
        sum += v;
    }
  *bound = deep ? fmax (worst, sum) : worst;
  return (double)cand->test_stat - *bound <= gate;
}

/* A peak's verdict is rule 2's, however few exact ratios it took: random
 * lists of up to eight emitters, on one-epoch and deep searches of one tile
 * and of several, a quarter of them with one on the row at the axis's wrap,
 * each candidate a little to either side of the line its own
 * bound and the gate draw, or well past it. And it takes few: a candidate
 * well past the line reads none at all. The ceiling under it is one: over the
 * same pairs it never reads below the ratio.
 * Sabotage: halve the ceiling, or keep a peak on the floor alone -> a verdict
 * differs; ask for every ratio -> the count. A part missing from the ceiling
 * is test_correlator_search's to see. */
static int
_test_sidelobe_verdict_needs_few_rows (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  /* A carrier: the 415.1 receiver there, pre-compensated or not. None: a
     search of that span with data on every epoch, one epoch deep. */
  static const struct
  {
    double fc, span;
    bool   pre;
  } sc[]       = { { 0.0, 500.0, false },
                   { 0.0, 5000.0, false },
                   { DP_CCSDS_415_FC_LO, 0.0, true },
                   { DP_CCSDS_415_FC_HI, 0.0, true },
                   { DP_CCSDS_415_FC_LO, 0.0, false } };
  bool shallow = false, deep = false, tiles = false;
  for (size_t c = 0; c < sizeof sc / sizeof *sc; c++)
    {
      dp_async_dsss_receiver_state_t *s = NULL;
      if (sc[c].fc > 0.0)
        s = dp_async_dsss_receiver_create_ccsds415 (
            code, 1023, sc[c].fc, DP_CCSDS_415_FS, DP_CCSDS_415_SYM_TEST,
            sc[c].pre, NULL);
      else
        s = _slow_rx (code, 47.0, sc[c].span, 0.0, 0.0);
      DP_REQUIRE (s != NULL);
      const dp_correlator_search_t *const a = s->acq->search;
      shallow |= a->coherent_bins == 1;
      deep |= a->coherent_bins > 1;
      tiles |= a->window_bins > 1;
      const size_t rows   = a->window_bins * a->coherent_bins;
      uint32_t     rng    = 0x2554u + (uint32_t)c;
      size_t       differ = 0, below = 0, near_rows = 0, far_rows = 0;
      size_t       asked = 0, dropped = 0, kept = 0;
      double       least = INFINITY;
      for (int t = 0; t < 60; t++)
        {
          dp_correlator_hit_t        em[8], cand = { 0 };
          const dp_correlator_hit_t *pe[8];
          double                     stat[8];
          const size_t               n = 1 + dp_xs32 (&rng) % 8;
          for (size_t j = 0; j < n; j++)
            {
              em[j]     = (dp_correlator_hit_t){ 0 };
              em[j].row = dp_xs32 (&rng) % rows;
              if (j == 0 && t % 4 == 0)
                em[j].row = rows / 2; /* the wrap row, or next to it */
              em[j].col = dp_xs32 (&rng) % a->lag_bins;
              stat[j]   = 20.0 * pow (10.0, dp_uni (&rng));
              pe[j]     = &em[j];
            }
          cand.row          = dp_xs32 (&rng) % rows;
          cand.col          = dp_xs32 (&rng) % a->lag_bins;
          const double gate = 4.0;
          double       bound;
          (void)_sidelobe_rule (s, &cand, em, stat, n, gate, &bound);
          for (size_t j = 0; j < n; j++)
            {
              const double r
                  = dp_correlator_sidelobe_ratio (s->acq, &em[j], &cand);
              const double u
                  = dp__search_sidelobe_ceiling (s->acq, &em[j], &cand);
              below += u < r;
              least = fmin (least, u - r);
            }
          for (int side = 0; side < 6; side++)
            {
              /* 0.1 and 5 percent to either side of the line, then four
                 times the strongest there is */
              static const double at[] = { 0.95, 0.999, 1.001, 1.05 };
              double              top  = 0.0;
              for (size_t j = 0; j < n; j++)
                top += stat[j];
              cand.test_stat = (float)(side < 4    ? at[side] * (bound + gate)
                                       : side == 4 ? 4.0 * top + gate
                                                   : 0.5 * gate);
              const bool want
                  = _sidelobe_rule (s, &cand, em, stat, n, gate, &bound);
              s->acq->search->sl_cn = s->acq->search->sl_cnext = 0;
              const bool got = dp__async_dsss_receiver_is_sidelobe (
                  s, &cand, pe, stat, n, gate);
              differ += got != want;
              dropped += want;
              kept += !want;
              *(side < 4 ? &near_rows : &far_rows) += s->acq->search->sl_cn;
              asked += side < 4 ? n : 0;
            }
        }
      printf ("  D %zu, %zu tiles: near the line %zu rows of %zu asked; "
              "ceiling at least %.4f over the ratio\n",
              a->coherent_bins, a->window_bins, near_rows, asked, least);
      DP_CHECK_MSG (below == 0, "the ceiling is never under the ratio");
      DP_CHECK_MSG (differ == 0, "the verdict is the rule's");
      DP_CHECK_MSG (dropped > 100 && kept > 100, "both verdicts are asked");
      DP_CHECK_MSG (far_rows == 0, "far from the line no row is built");
      DP_CHECK_MSG (near_rows < asked, "near it fewer than every row");
      dp_async_dsss_receiver_destroy (s);
    }
  DP_CHECK (shallow && deep && tiles);
  return 0;
}

/* A ranked or excluded search takes no sidelobe (#2525). One emitter's
 * dwell list also holds its code's Doppler-offset sidelobes, hundreds of
 * chips from its phase and up to dp_correlator_dsl_db() below it (design
 * acq-surface.md §8), and noise rides on them. A search that skips the
 * strongest peak must not take one as a second signal: on a stream holding
 * A alone, neither a rank-1 receiver nor a rank-0 receiver with A excluded
 * may leave searching. Draws: data throughout, the specification search (+-5
 * kHz, five tiles), two C/N0 and three Dopplers, one near a tile centre and
 * one on a tile edge, three noise seeds and starts each. Without the sidelobe
 * rule both seed on a sidelobe in every draw. Sabotage: drop the rule
 * (adr_pick()'s dsl term) -> red; leave the excluded peak out of the
 * strongest-statistic bound -> the excluded search seeds. */
static int
_test_ranked_search_takes_no_sidelobe (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double fs      = SLOW_CR * SLOW_SPC;
  const double cn0s[2] = { 60.0, 70.0 }, dops[3] = { 200.0, 1500.0, -2600.0 };
  int          taken = 0;
  for (size_t c = 0; c < 2; c++)
    for (size_t f = 0; f < 3; f++)
      for (uint32_t seed = 1; seed <= 3; seed++)
        {
          float _Complex *x;
          size_t          n;
          double         *data;
          dp_dsss_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, dops[f],
                           cn0s[c], 60, 300 * seed, seed, &x, &n, &data);
          dp_async_dsss_receiver_state_t *r0
              = _slow_rx (code, 47.0, 5000.0, 0.0, 0.0);
          dp_async_dsss_receiver_state_t *r1
              = _slow_rx (code, 47.0, 5000.0, 0.0, 0.0);
          dp_async_dsss_receiver_state_t *rx
              = _slow_rx (code, 47.0, 5000.0, 0.0, 0.0);
          DP_REQUIRE (r0 && r1 && rx);
          /* Rule 2 bounds per cell (dp_correlator_sidelobe_ratio()), so
             nothing here reads the code's worst sidelobe and its sweep (0.15 s
             on this search) is never paid. Sabotage: read
             dp_correlator_dsl_db() at create again -> red. */
          DP_CHECK (!r0->acq->search->dsl_ready);
          (void)_until_seeded (r0, x, n);
          DP_REQUIRE (r0->state != DP_ASYNC_DSSS_RX_SEARCHING);
          const double pa = r0->seed_chip_phase;
          DP_CHECK (dp_async_dsss_receiver_set_rank (r1, 1) == DP_OK);
          DP_CHECK (dp_async_dsss_receiver_set_exclusions (rx, &pa, 1)
                    == DP_OK);
          (void)_until_seeded (r1, x, n);
          (void)_until_seeded (rx, x, n);
          if (r1->state != DP_ASYNC_DSSS_RX_SEARCHING
              || rx->state != DP_ASYNC_DSSS_RX_SEARCHING)
            {
              DP_TEST_ERR ("  %.0f dB-Hz %+.0f Hz seed %u: A at %.1f, rank 1 "
                           "at %.1f (%d), excluded at %.1f (%d)\n",
                           cn0s[c], dops[f], seed, pa, r1->seed_chip_phase,
                           r1->state, rx->seed_chip_phase, rx->state);
              taken++;
            }
          dp_async_dsss_receiver_destroy (r0);
          dp_async_dsss_receiver_destroy (r1);
          dp_async_dsss_receiver_destroy (rx);
          free (x);
          free (data);
        }
  /* The deep block's thinnest margin (review 5606641242): D = 90 on the
     the specification frame (450 code-only symbols of 500), a strong emitter
     on a tile edge, where its own peak has lost the most and its sidelobe has
     not. */
  {
    float _Complex *x;
    size_t          n;
    double         *data;
    dp_dsss_windowed_capture (code, 1023, SLOW_SPC, fs, fs / SLOW_RS, 1500.0,
                              80.0, 600, 300, 7, 450, 500, &x, &n, &data);
    dp_async_dsss_receiver_state_t *r0
        = _slow_rx (code, 47.0, 5000.0, 450.0 / SLOW_RS, 500.0);
    dp_async_dsss_receiver_state_t *r1
        = _slow_rx (code, 47.0, 5000.0, 450.0 / SLOW_RS, 500.0);
    dp_async_dsss_receiver_state_t *rx
        = _slow_rx (code, 47.0, 5000.0, 450.0 / SLOW_RS, 500.0);
    DP_REQUIRE (r0 && r1 && rx);
    DP_REQUIRE (dp_async_dsss_receiver_get_coherent_bins (r0) == 90);
    (void)_until_seeded (r0, x, n);
    DP_REQUIRE (r0->state != DP_ASYNC_DSSS_RX_SEARCHING);
    const double pa = r0->seed_chip_phase;
    DP_CHECK (dp_async_dsss_receiver_set_rank (r1, 1) == DP_OK);
    DP_CHECK (dp_async_dsss_receiver_set_exclusions (rx, &pa, 1) == DP_OK);
    (void)_until_seeded (r1, x, n);
    (void)_until_seeded (rx, x, n);
    DP_CHECK_MSG (r1->state == DP_ASYNC_DSSS_RX_SEARCHING,
                  "D=90: rank 1 took a sidelobe");
    DP_CHECK_MSG (rx->state == DP_ASYNC_DSSS_RX_SEARCHING,
                  "D=90: the excluded search took a sidelobe");
    dp_async_dsss_receiver_destroy (r0);
    dp_async_dsss_receiver_destroy (r1);
    dp_async_dsss_receiver_destroy (rx);
    free (x);
    free (data);
  }
  DP_CHECK_MSG (taken == 0, "a ranked or excluded search took a sidelobe");
  return 0;
}

/* While refining, status().chip_phase names the signal held: the seed's
 * phase advanced over the samples since -- the nominal code clock and its
 * dilation by the Doppler -- the phase the hand-over starts the live chain
 * from, and the phase a tracking receiver's Dll reads for the same signal
 * at the same sample -- not the unbuilt live Dll's 0 (#2525). A controller
 * excludes this phase; at 0 the next searcher would take the refining
 * receiver's signal. 2,000 samples is not a whole number of periods, so
 * the nominal advance (500 chips, 3 mod 7) is in it: it used to be left
 * out, which agreed with a tracking receiver only when a pool fed whole
 * periods. The carrier is set so the dilation is not zero. Sabotage: read
 * the live Dll while refining -> 0; drop the nominal advance -> 3 chips
 * short. */
static int
_test_refining_reports_the_seed_phase (void)
{
  const double carrier = 2.2e6, dop = 2000.0, seed_phase = 3.25;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 4.0 * 1.0e6, 2, 60.0, 1e-2, 0.9, 5000.0, 4, 8,
      0, 0.5, 4, 14.0, 32, 8, false, 100000, carrier, 0.0, false, NULL, 0.0,
      true, -1, 0, 0.0);
  DP_REQUIRE (rx != NULL);
  DP_CHECK (dp_async_dsss_receiver_seed (rx, seed_phase, dop, 50.0) == DP_OK);
  float _Complex *z = calloc (2000, sizeof *z);
  float _Complex out[4096];
  (void)dp_async_dsss_receiver_steps (rx, z, 2000, out, 4096);
  DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_REFINING);
  const double want
      = fmod (seed_phase + (1.0 + dop / carrier) * (2000.0 / 4.0), 7.0);
  const dp_async_dsss_receiver_status_t st
      = dp_async_dsss_receiver_status (rx);
  DP_CHECK (fabs (st.chip_phase - want) < 1e-9);
  DP_CHECK (st.chip_phase > seed_phase); /* the dilation moved it */
  DP_CHECK (dp_async_dsss_receiver_get_chip_phase (rx) == st.chip_phase);
  free (z);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* The two setters' domains and their blob (#2022): rank below the list,
 * phases finite and at most 64, folded into [0, code_len); a refusal
 * leaves the value as it was; both travel, and a blob only set_exclusions()
 * could not leave is refused. Sabotage: drop rank or the list from the
 * blob -> the restored receiver differs; skip the fold -> 9 reads 9. */
static int
_test_rank_and_exclusions_domain_and_blob (void)
{
  dp_async_dsss_receiver_state_t *a = _searching_rx (60.0, 35714.29, 0, false);
  dp_async_dsss_receiver_state_t *b = _searching_rx (60.0, 35714.29, 0, false);
  DP_REQUIRE (a && b);
  DP_CHECK (dp_async_dsss_receiver_set_rank (a, DP_ASYNC_DSSS_RX_MAX_PEAKS)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_rank (a) == 0);
  DP_CHECK (dp_async_dsss_receiver_set_rank (a, 3) == DP_OK);

  const double ok[3] = { 9.0, -0.5, 2.25 };
  DP_CHECK (dp_async_dsss_receiver_set_exclusions (a, ok, 3) == DP_OK);
  DP_CHECK (a->excl[0] == 2.0 && a->excl[1] == 6.5 && a->excl[2] == 2.25);
  const double bad[2] = { 1.0, NAN };
  DP_CHECK (dp_async_dsss_receiver_set_exclusions (a, bad, 2)
            == DP_ERR_INVALID);
  double many[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS + 1] = { 0 };
  DP_CHECK (dp_async_dsss_receiver_set_exclusions (
                a, many, DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS + 1)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_set_exclusions (a, NULL, 1)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_n_exclusions (a) == 3
            && a->excl[0] == 2.0); /* refusals left it */

  const size_t   nb   = dp_async_dsss_receiver_state_bytes (a);
  unsigned char *blob = malloc (nb);
  dp_async_dsss_receiver_get_state (a, blob);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (b, blob) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_rank (b) == 3);
  DP_CHECK (dp_async_dsss_receiver_get_n_exclusions (b) == 3);
  DP_CHECK (memcmp (a->excl, b->excl, sizeof a->excl) == 0);

  dp_async_dsss_receiver_extra_t *e
      = (dp_async_dsss_receiver_extra_t *)(blob + sizeof (dp_state_hdr_t));
  const dp_async_dsss_receiver_extra_t keep = *e;
  e->rank                                   = DP_ASYNC_DSSS_RX_MAX_PEAKS;
  DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID);
  *e         = keep;
  e->excl[1] = 7.0; /* not folded */
  DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID);
  *e         = keep;
  e->excl[5] = 1.0; /* past n_excl: not zeroed */
  DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID);
  *e        = keep;
  e->n_excl = DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS + 1;
  DP_CHECK (dp_async_dsss_receiver_set_state (b, blob) == DP_ERR_INVALID);
  free (blob);
  dp_async_dsss_receiver_destroy (a);
  dp_async_dsss_receiver_destroy (b);
  return 0;
}

/* ── a version-2 AccTrace blob, nested in the receiver, is refused ──────
 * receiver -> CarrierAcquisition -> PSD -> AccTrace (#2094): a version-2
 * trace held the mean, which version 3 reads as a sum, so the receiver
 * refuses it, searching or seeded. NOT atomic: the receiver restores its
 * earlier children before the CarrierAcquisition's trace refuses, so a
 * refusal leaves those replaced (#2104). The refusal and the positive
 * control are asserted, at NO_FINE_*, where the refine runs
 * CarrierAcquisition; #2104's fix flips the last argument to 1, and this
 * then holds it. Returns the number of failed checks. */
static int
_test_nested_trace_version_refused (void)
{
  const size_t    n   = 4096;
  float _Complex *x   = malloc (n * sizeof *x);
  float _Complex *sym = malloc (n * sizeof *sym);
  uint32_t        rng = 0x2094u;
  DP_REQUIRE (x != NULL && sym != NULL);
  for (size_t i = 0; i < n; i++)
    x[i] = 0.1f * dp_cgauss (&rng);
  for (int k = 0; k < 2; k++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx_est (0, 55.0, 35714.29, 0.0, false);
      DP_REQUIRE (rx != NULL);
      if (k == 1) /* the seeded flavor: past the search, into the refine */
        DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 3.25, 0.0, 55.0)
                    == DP_OK);
      (void)dp_async_dsss_receiver_steps (rx, x, n / 2, sym, n);
      DP_STATE_NESTED_VERSION_TEST (
          dp_async_dsss_receiver, rx,
          (void)dp_async_dsss_receiver_steps (rx, x + n / 2, n / 2, sym, n),
          DP_ACC_TRACE_STATE_MAGIC, 2u, 1, 0);
      dp_async_dsss_receiver_destroy (rx);
    }
  free (sym);
  free (x);
  return 0;
}

/* A search at a rate that is not the input's (srch_rs) hands off into the
 * input it has already seen. At 2.5 samples a chip a 7-chip period is 17.5
 * samples, so the search runs resampled to a whole number a period, and
 * the hit it reports is a few samples behind the call that framed it: the
 * resampler's lag. When the hit lands before the current call's first
 * sample, the live chain starts from the history (srch_hist) joined to the
 * call's input. That join must be the input the receiver saw: one call
 * over the whole capture, where the hit is always inside the call, and the
 * same capture fed nine samples at a time, where it is not (the hit lands
 * three samples back), must decode the same symbols bit for bit.
 * Sabotage: copy the history from one sample later -> the chunked run's
 * symbols differ. */
static int
_test_resampled_search_hands_off_into_its_history (void)
{
  const size_t sf = 7, n_sym = 300;
  const double chip_rate = 1.0e6, fs = 2.5 * chip_rate;
  const double tsym = fs / 35714.29;
  const size_t pre  = 5 * 18 + 3; /* noise-only samples before the signal */

  /* A rectangular-chip capture at the fractional rate, clean enough that
     the hand-off is the only thing under test. */
  const size_t    n_sig = (size_t)((double)n_sym * tsym);
  const size_t    n     = pre + n_sig;
  float _Complex *x     = calloc (n, sizeof *x);
  dp_dsss_add_awgn (x, n, fs, 90.0, 11u); /* the shipped noise, #689 */
  for (size_t i = 0; i < n_sig; i++)
    {
      const size_t chip = (size_t)((double)i * chip_rate / fs) % sf;
      const size_t si   = (size_t)((double)i / tsym);
      const double d    = (si * 2654435761u >> 7) & 1u ? -1.0 : 1.0;
      x[pre + i] += (float)(d * (CODE7[chip] ? -1.0 : 1.0));
    }

  dp_async_dsss_receiver_state_t *one = dp_async_dsss_receiver_create (
      CODE7, sf, chip_rate, 35714.29, fs, 2, 58.0, 1e-2, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true, -1,
      0, 0.0);
  dp_async_dsss_receiver_state_t *chunked = dp_async_dsss_receiver_create (
      CODE7, sf, chip_rate, 35714.29, fs, 2, 58.0, 1e-2, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true, -1,
      0, 0.0);
  DP_REQUIRE (one != NULL && chunked != NULL);
  /* The premise: the search is resampled, with a history to reach into. */
  DP_REQUIRE (one->srch_rs != NULL && one->srch_hist != NULL);

  float _Complex *a, *b;
  const size_t    n_a = _stream (one, x, n, n, &a);
  const size_t    n_b = _stream (chunked, x, n, 9, &b);
  DP_CHECK (dp_async_dsss_receiver_get_tracking (one) == 1);
  DP_CHECK (n_a > 20);
  DP_CHECK (n_a == n_b && memcmp (a, b, n_a * sizeof *a) == 0);

  free (a);
  free (b);
  dp_async_dsss_receiver_destroy (one);
  dp_async_dsss_receiver_destroy (chunked);
  free (x);
  return 0;
}

/* A receiver that has searched for 20 minutes takes a new signal as a fresh
 * one does. The search reads a resampled stream and a pick's sample is mapped
 * back to the input's, by the rate the resampler really runs at: its step is
 * 32 bits, so the rate asked for is off by up to 2.3e-10 of a period a tick,
 * and counted since the search began that comes to a chip in some 14 minutes
 * (row 1; the least a row may part is DRIFT_MIN). A receiver handed over a
 * chip off finds nothing there.
 *
 * Two receivers in the same samples, one moved on by dp_search_runs_on() while
 * both search in noise; then the signal comes. Both track from the same push,
 * at the same code phase (within 0.05 chip) and Doppler, and both lock.
 *
 * And a search that starts again after so long keeps the block grid every
 * receiver of the stream counts from its first sample: its first dwell starts
 * a whole number of blocks on, to a search sample either way.
 *
 * Rows: the 415 point at both carriers, which decimate, and at 5 MSa/s, which
 * interpolates. Sabotage: srch_ratio left at the rate asked for -> red. */
static int
_test_a_long_search_takes_a_signal_as_a_fresh_one (void)
{
  enum
  {
    PUSH = 8192
  };
  const double DRIFT_MIN = 0.5; /* chips: half the code's correlation */
  static const struct
  {
    double fc, fs;
  } rows[] = { { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FS },
               { DP_CCSDS_415_FC_HI, DP_CCSDS_415_FS },
               { DP_CCSDS_415_FC_LO, 5.0e6 } };
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  float _Complex *x   = malloc (PUSH * sizeof *x);
  float _Complex *out = malloc (PUSH * sizeof *out);
  DP_REQUIRE (x != NULL && out != NULL);
  for (size_t r = 0; r < sizeof rows / sizeof rows[0]; r++)
    {
      const double fs       = rows[r].fs,
                   cn0      = dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST);
      const double signal_s = 0.2; /* after this much noise */
      dp_async_dsss_receiver_state_t *rx[2];
      for (int k = 0; k < 2; k++)
        {
          rx[k] = dp_s415_rx_at (code, rows[r].fc, true, fs);
          DP_REQUIRE (rx[k] != NULL && rx[k]->srch_rs != NULL);
        }
      dp_air_emitter_t e
          = dp_s415_emitter (code, rows[r].fc, 600.0, 0.0, cn0,
                             signal_s + dp_s415_start_s (7u), 7u);
      dp_air_t air;
      DP_REQUIRE (dp_air_init (&air, &e, 1, fs, cn0, 77u, PUSH));
      double drift = 0.0, after_s = 0.0, chip[2] = { 0 }, hz[2] = { 0 };
      size_t track[2] = { 0 }, push = 0;
      int    locked[2] = { 0 };
      for (; (double)push * PUSH < (signal_s + 0.9) * fs; push++)
        {
          DP_REQUIRE (dp_air_next (&air, x, PUSH));
          for (int k = 0; k < 2; k++)
            (void)dp_async_dsss_receiver_steps (rx[k], x, PUSH, out, PUSH);
          if (drift == 0.0 && (double)push * PUSH > 0.5 * signal_s * fs)
            {
              DP_REQUIRE (rx[1]->state == DP_ASYNC_DSSS_RX_SEARCHING
                          && !rx[1]->align_pending);
              drift = dp_search_runs_on (rx[1], fs, 1200.0, &after_s);
            }
          for (int k = 0; k < 2; k++)
            {
              const dp_async_dsss_receiver_status_t st
                  = dp_async_dsss_receiver_status (rx[k]);
              if (!track[k] && st.state == DP_ASYNC_DSSS_RX_TRACKING)
                {
                  track[k] = push;
                  chip[k]  = st.chip_phase;
                  hz[k]    = st.doppler_hz;
                }
              locked[k] |= st.locked;
            }
        }
      printf ("  a search %.0f s long, %.1f GHz at %.0f MSa/s: the rates part "
              "by %.2f chips; tracking %.0f and %.0f ms in\n",
              after_s, rows[r].fc / 1e9, fs / 1e6, drift,
              (double)track[0] * PUSH / fs * 1e3,
              (double)track[1] * PUSH / fs * 1e3);
      DP_CHECK_MSG (drift > DRIFT_MIN, "the row shows the error it is for");
      DP_CHECK (track[0] > 0 && track[1] == track[0]);
      DP_CHECK (fabs (remainder (chip[1] - chip[0], DP_CCSDS_415_SF)) < 0.05);
      DP_CHECK (fabs (hz[1] - hz[0]) < 1.0);
      DP_CHECK (locked[0] && locked[1]);

      /* The search again, by the one that has run on. */
      dp_async_dsss_receiver_reset (rx[1]);
      while (rx[1]->align_pending)
        {
          DP_REQUIRE (dp_air_next (&air, x, PUSH));
          (void)dp_async_dsss_receiver_steps (rx[1], x, PUSH, out, PUSH);
        }
      const double block = (double)(rx[1]->acq->search->coherent_bins
                                    * rx[1]->acq->search->code_bins);
      const double at    = (double)rx[1]->srch_origin
                           * dp_resamp_get_actual_rate (rx[1]->srch_rs);
      const double first = at + (double)rx[1]->srch_n
                           - (double)dp_correlator_position (rx[1]->acq);
      DP_CHECK_MSG (fabs (remainder (first, block)) <= 1.0,
                    "a new search's first dwell is on the block grid");
      dp_air_free (&air);
      for (int k = 0; k < 2; k++)
        dp_async_dsss_receiver_destroy (rx[k]);
    }
  free (x);
  free (out);
  return 0;
}

/* The #2974 tests' receiver, the harness's arg: CODE7 at 1 Mchip/s. */
typedef struct
{
  double fs;       /* sample rate, Hz */
  double sym_rate; /* symbols per second */
  double err_db;   /* refine_max_error_db */
  int    seeded;   /* seeded at phase 0, 0 Hz: refining from the start */
  int    fine;     /* 1: the fine estimate; 0: CarrierAcquisition, at
                      NO_FINE_CN0 and NO_FINE_BLOCKS */
} chunking_geom_t;

static void *
_chunking_create (void *arg)
{
  const chunking_geom_t          *g  = arg;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, g->sym_rate, g->fs, 2, g->fine ? 58.0 : NO_FINE_CN0,
      1e-2, 0.9, 500.0, 4, 8, 0, g->err_db, 4, 14.0, 32, 8, false,
      g->fine ? 100000 : NO_FINE_BLOCKS, 0.0, 0.0, false, NULL, 0.0, true, -1,
      0, 0.0);
  if (rx && rx->fine_on != g->fine)
    {
      dp_async_dsss_receiver_destroy (rx);
      return NULL;
    }
  if (rx && g->seeded)
    (void)dp_async_dsss_receiver_seed (rx, 0.0, 0.0, 58.0);
  return rx;
}

static void
_chunking_destroy (void *rx)
{
  dp_async_dsss_receiver_destroy (rx);
}

static size_t
_chunking_process (void *rx, const void *in, size_t n, void *out,
                   size_t out_cap)
{
  return dp_async_dsss_receiver_steps (rx, in, n, out, out_cap);
}

/* The #2974 tests' capture: the shared builder's (dp_dsss_capture()) at a
 * whole `dec * fs_chips` samples a chip, every `dec`-th sample kept --
 * rectangular chips at the fractional rate from the one stimulus, never
 * rendered here -- with its C/N0 raised by 10*log10(dec) so the kept
 * samples carry 90 dB-Hz. Returns the capture (caller frees) and fills
 * `*n` and `*data` (caller frees). */
static float _Complex *
_chunking_capture (double fs_chips, size_t dec, double sym_rate, size_t n_sym,
                   size_t *n, double **data)
{
  const double    chip_rate = 1.0e6, fs_r = fs_chips * chip_rate * (double)dec;
  float _Complex *xr;
  size_t          n_r;
  dp_dsss_capture (CODE7, 7, (size_t)llround (fs_r / chip_rate), fs_r,
                   fs_r / sym_rate, 0.0, 90.0 + 10.0 * log10 ((double)dec),
                   n_sym, (5 * 18 + 3) * dec, 11u, &xr, &n_r, data);
  *n                = n_r / dec;
  float _Complex *x = malloc (*n * sizeof *x);
  if (x)
    for (size_t i = 0; i < *n; i++)
      x[i] = xr[i * dec];
  free (xr);
  return x;
}

/* A streaming receiver gives the same answer for any chunking of the same
 * input (doppler#2974): dp_chunk_invariance() over 1..17 samples a call and
 * the harness's own sizes and random splits, each run the one-shot's symbols
 * bit for bit, same count. What chunking reached was the hand-over from
 * refine to tracking: the live chain starts at an estimate of where the
 * refine stopped, which ignores the refine chain's own lag, so the refine
 * decides past it or short of it, and the start was taken only from the
 * call that decided. Each row runs with both estimators: the fine one
 * starts a whole number of periods on, waited for where the period has a
 * fraction; CarrierAcquisition's start lies, by row:
 *
 *   2.5 samples a chip, 35714 sym/s: the refine decides 7 samples past the
 *       start, so a call of fewer reaches into the ring (the issue's table,
 *       BER up to 0.13 at 1-5 samples a call);
 *   3.5, 35714: 8 samples past it, and the fine estimate decides 112 samples
 *       SHORT of its start, which is waited for (it was started at once,
 *       early);
 *   7.5, 35714: CarrierAcquisition too decides short, by 8 samples, and
 *       waits;
 *   3.0, 35714: the control, decided exactly at the start;
 *   3.0, 3000 sym/s, refine_max_error_db 2: a whole period, no resampler,
 *       and the refine decides 231 samples (11 periods) past the start,
 *       inside the 516-sample ring (BER 0.008 at 100 a call before).
 *
 * The 2.5, 3.5 and 7.5 rows also run the search resampled (srch_rs): 17.5,
 * 24.5 and 52.5 samples a period.
 *
 * Sabotages: start a start that is still to come at once -> the 3.5 row (the
 * fine estimate's) and the 7.5 rows go red; take no tail from the ring (start
 * at the call when the start is behind it) -> the 2.5 and 3000 sym/s rows of
 * CarrierAcquisition's. */
static int
_test_chunking_changes_nothing (void)
{
  static const struct
  {
    double fs_chips; /* samples per chip at the receiver */
    size_t dec;      /* rendered at fs_chips * dec, kept 1 of dec */
    double sym_rate; /* symbols per second */
    double err_db;   /* refine_max_error_db */
    size_t n_sym;    /* symbols in the capture */
  } rows[] = { { 2.5, 2, 35714.29, 0.5, 300 },
               { 3.5, 2, 35714.29, 0.5, 300 },
               { 7.5, 2, 35714.29, 0.5, 300 },
               { 3.0, 1, 35714.29, 0.5, 300 },
               { 3.0, 1, 3000.0, 2.0, 300 } };
  /* With the harness's own 1, 7, 64 and 4093: 1..17, then past them. */
  static const size_t sizes[] = { 2,  3,  4,  5,  6,  8,  9,   10,  11,   12,
                                  13, 14, 15, 16, 17, 23, 230, 257, 1000, 0 };
  for (size_t i = 0; i < 2 * (sizeof rows / sizeof rows[0]); i++)
    {
      const size_t    r     = i / 2;
      const int       fine  = i % 2 == 0;
      const size_t    n_sym = rows[r].n_sym;
      chunking_geom_t g     = { rows[r].fs_chips * 1.0e6, rows[r].sym_rate,
                                rows[r].err_db, 0, fine };
      double         *data;
      size_t          n;
      float _Complex *x = _chunking_capture (rows[r].fs_chips, rows[r].dec,
                                             g.sym_rate, n_sym, &n, &data);
      DP_REQUIRE (x != NULL);

      /* The premise, on the one-shot: resampled exactly when the period is
         not whole, tracking, and every symbol right. */
      dp_async_dsss_receiver_state_t *one = _chunking_create (&g);
      DP_REQUIRE (one != NULL);
      DP_CHECK ((one->srch_rs != NULL) == (rows[r].dec != 1));
      float _Complex *a;
      const size_t    n_a = _stream (one, x, n, n, &a);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (one) == 1);
      DP_CHECK (n_a > n_sym / 2);
      if (fine)
        DP_CHECK (dp_dsss_sync_ber (a, n_a, data, n_sym + 4) == 0.0);
      /* Tracking after one call that refined and handed over: its blob is
         one set_state takes (the ring's count kept up through the
         hand-over), and a fresh receiver re-serializes it byte for byte. */
      dp_async_dsss_receiver_state_t *two = _chunking_create (&g);
      DP_REQUIRE (two != NULL);
      DP_STATE_ROUNDTRIP_TEST (dp_async_dsss_receiver, one, two);
      dp_async_dsss_receiver_destroy (two);
      dp_async_dsss_receiver_destroy (one);

      const dp_ci_spec_t spec = {
        .name        = "AsyncDsssReceiver",
        .create      = _chunking_create,
        .destroy     = _chunking_destroy,
        .process     = _chunking_process,
        .arg         = &g,
        .in_size     = sizeof (float _Complex),
        .out_size    = sizeof (float _Complex),
        .out_cap     = n,
        .frame_n     = (size_t)floor (7.0 * rows[r].fs_chips),
        .extra_sizes = sizes,
      };
      const int bad = dp_chunk_invariance (&spec, x, n);
      if (bad)
        printf ("  %.1f samples a chip, %.0f sym/s, fine %d: %d partition(s) "
                "differ\n",
                rows[r].fs_chips, g.sym_rate, fine, bad);
      DP_CHECK (bad == 0);
      free (a);
      free (x);
      free (data);
    }
  return 0;
}

/* Stopping points for _split_resumes(): where a checkpoint is taken. The
   refine's decision is the core's own predicate (the private header), not
   a copy: an older copy here had drifted (it lacked the fine dwell). */
static int
_refine_decided (const dp_async_dsss_receiver_state_t *rx)
{
  return dp__async_dsss_receiver_refine_decided (rx);
}

/* Refining, the refine decided, the live chain's start still to come. */
static int
_at_waiting (const dp_async_dsss_receiver_state_t *rx)
{
  return dp_async_dsss_receiver_status (rx).state == DP_ASYNC_DSSS_RX_REFINING
         && _refine_decided (rx);
}

/* Refining, undecided, the hand-over's ring full and wrapped. */
static int
_at_wrapped_ring (const dp_async_dsss_receiver_state_t *rx)
{
  return dp_async_dsss_receiver_status (rx).state == DP_ASYNC_DSSS_RX_REFINING
         && !_refine_decided (rx) && rx->refine_hist_len == rx->refine_hist_cap
         && rx->refine_hist_head != 0;
}

/* The refine samples fed when the call before the deciding one ends, from
   a run that went through: _at_last_refine_call()'s stopping point. */
static uint64_t split_fed_before_decision;

/* Refining, undecided, and the next call decides: what the hand-over reads
   from the ring is all in the checkpoint. */
static int
_at_last_refine_call (const dp_async_dsss_receiver_state_t *rx)
{
  return _at_wrapped_ring (rx)
         && rx->refine_samples_fed >= split_fed_before_decision;
}

/* Feed @p g's receiver @p x in calls of @p chunk until @p at holds (it
 * must: DP_REQUIRE, never an `if`), checkpoint it, restore the blob into a
 * fresh receiver, feed both the rest, and require the restored one's
 * symbols to be the uninterrupted one's, count included. Returns the number
 * of failed checks. */
static int
_split_resumes (const chunking_geom_t *g, const float _Complex *x, size_t n,
                size_t chunk,
                int (*at) (const dp_async_dsss_receiver_state_t *))
{
  float _Complex *a = malloc (n * sizeof *a);
  float _Complex *b = malloc (n * sizeof *b);
  DP_REQUIRE (a != NULL && b != NULL);
  dp_async_dsss_receiver_state_t *one = _chunking_create ((void *)g);
  DP_REQUIRE (one != NULL);
  size_t pos = 0, n_a = 0;
  int    there = 0;
  while (pos < n && !there)
    {
      const size_t take = n - pos < chunk ? n - pos : chunk;
      n_a += dp_async_dsss_receiver_steps (one, x + pos, take, a + n_a,
                                           n - n_a);
      pos += take;
      there = at (one);
    }
  /* The premise: stopped where asked, with nothing emitted yet. */
  DP_REQUIRE (there);
  DP_REQUIRE (n_a == 0);

  const size_t   nb   = dp_async_dsss_receiver_state_bytes (one);
  unsigned char *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  dp_async_dsss_receiver_get_state (one, blob);
  dp_async_dsss_receiver_state_t *two = _chunking_create ((void *)g);
  DP_REQUIRE (two != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (two, blob) == DP_OK);

  size_t n_b = 0;
  for (; pos < n; pos += chunk)
    {
      const size_t take = n - pos < chunk ? n - pos : chunk;
      n_a += dp_async_dsss_receiver_steps (one, x + pos, take, a + n_a,
                                           n - n_a);
      n_b += dp_async_dsss_receiver_steps (two, x + pos, take, b + n_b,
                                           n - n_b);
    }
  DP_CHECK (dp_async_dsss_receiver_get_tracking (one) == 1);
  DP_CHECK (n_a > 100);
  DP_CHECK (n_a == n_b && memcmp (a, b, n_a * sizeof *a) == 0);
  free (blob);
  dp_async_dsss_receiver_destroy (one);
  dp_async_dsss_receiver_destroy (two);
  free (b);
  free (a);
  return 0;
}

/* A receiver checkpointed inside the hand-over resumes bit for bit
 * (doppler#2974, the state rule), at the two places it holds what the
 * hand-over needs:
 *
 *   waiting: the refine decides short of the start, by 112 samples at 3.5
 *       samples a chip for the fine estimate, and by 8 at 7.5 for
 *       CarrierAcquisition, so fed 16 or 8 a call one call ends refining,
 *       the refine decided, no live chain yet. Sabotage: don't restore
 *       refine_samples_fed -> the restored receiver waits from 0 for a
 *       start ~5488 samples on, and its symbols differ.
 *   the ring: at 2.5 samples a chip fed 3 a call, CarrierAcquisition
 *       (the fine estimate is never past its start) decides 7
 *       past the start, so the hand-over reads 4 samples back into the
 *       ring. The checkpoint is taken the call before the deciding one
 *       (found by a run that went through), the ring full and wrapped, so
 *       what the hand-over reads is the restored ring's. Sabotage: restore
 *       the ring's count but not its samples -> the restored live chain
 *       starts on zeros, and its symbols differ. */
static int
_test_handover_round_trips (void)
{
  static const struct
  {
    double fs_chips;
    size_t dec, chunk;
    int (*at) (const dp_async_dsss_receiver_state_t *);
    int fine;
  } rows[] = { { 3.5, 2, 16, _at_waiting, 1 },
               { 7.5, 2, 8, _at_waiting, 0 },
               { 2.5, 2, 3, _at_last_refine_call, 0 } };
  for (size_t r = 0; r < sizeof rows / sizeof rows[0]; r++)
    {
      chunking_geom_t g
          = { rows[r].fs_chips * 1.0e6, 35714.29, 0.5, 0, rows[r].fine };
      double         *data;
      size_t          n;
      float _Complex *x = _chunking_capture (rows[r].fs_chips, rows[r].dec,
                                             g.sym_rate, 300, &n, &data);
      DP_REQUIRE (x != NULL);
      /* Where the refine decides at this chunking: the call before it is
         the ring row's stopping point. */
      dp_async_dsss_receiver_state_t *pre = _chunking_create (&g);
      DP_REQUIRE (pre != NULL);
      float _Complex out[64];
      size_t pos = 0;
      while (pos < n
             && dp_async_dsss_receiver_status (pre).state
                    != DP_ASYNC_DSSS_RX_TRACKING)
        {
          split_fed_before_decision = pre->refine_samples_fed;
          (void)dp_async_dsss_receiver_steps (pre, x + pos, rows[r].chunk, out,
                                              64);
          pos += rows[r].chunk;
        }
      dp_async_dsss_receiver_destroy (pre);
      DP_CHECK (_split_resumes (&g, x, n, rows[r].chunk, rows[r].at) == 0);
      free (x);
      free (data);
    }
  return 0;
}

/* The ring in the blob (v17): its size is a layout key, and its count must
 * be min(refine_samples_fed, cap), the only count a receiver reaches -- one
 * more, one fewer, or a samples-fed count that disagrees is refused; the
 * exact count is taken back byte for byte. Both regimes: a full ring (2.5
 * samples a chip, fed whole periods until the ring wraps) and one still
 * filling (seeded, fed under a ring's worth). A v16 blob is refused.
 * Sabotages: drop the size check -> the filling ring's size forge is taken;
 * hold the count only to `<= cap` and `<= samples fed` -> the one-fewer
 * forges are taken. The chunking test's round trip after a one-call
 * hand-over goes red if the hand-over call skips the ring. */
static int
_test_ring_blob_rejects (void)
{
  chunking_geom_t g = { 2.5e6, 35714.29, 0.5, 0, 1 };
  double         *data;
  size_t          n;
  float _Complex *x = _chunking_capture (2.5, 2, g.sym_rate, 300, &n, &data);
  DP_REQUIRE (x != NULL);
  dp_async_dsss_receiver_state_t *rx = _chunking_create (&g);
  DP_REQUIRE (rx != NULL);
  float _Complex out[64];
  size_t pos = 0;
  while (pos + 17 <= n && !_at_wrapped_ring (rx))
    {
      (void)dp_async_dsss_receiver_steps (rx, x + pos, 17, out, 64);
      pos += 17;
    }
  DP_REQUIRE (_at_wrapped_ring (rx));

  const size_t hdr = sizeof (dp_state_hdr_t);
  const size_t off_cap
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, refine_hist_cap);
  const size_t off_len
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, refine_hist_len);
  const size_t off_fed
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, refine_samples_fed);
  const uint64_t cap = rx->refine_hist_cap, fed = rx->refine_samples_fed;
  DP_REQUIRE (fed > cap);
  const uint64_t cap_plus = cap + 1, len_over = cap + 1, len_under = cap - 1,
                 small_fed = cap - 1;
  DP_STATE_FORGE_TEST (dp_async_dsss_receiver, rx,
                       DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
                       DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_cap,
                       &cap_plus, sizeof cap_plus);
  DP_STATE_FORGE_TEST (dp_async_dsss_receiver, rx,
                       DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
                       DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_len,
                       &len_over, sizeof len_over);
  DP_STATE_FORGE_TEST (dp_async_dsss_receiver, rx,
                       DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
                       DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_fed,
                       &small_fed, sizeof small_fed);
  DP_STATE_FORGE_TEST (dp_async_dsss_receiver, rx,
                       DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
                       DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_len,
                       &len_under, sizeof len_under);
  DP_STATE_ACCEPT_TEST (dp_async_dsss_receiver, rx, off_len, &cap, sizeof cap);

  /* Still filling: the count is the samples fed. */
  chunking_geom_t                 gs = { 2.5e6, 35714.29, 0.5, 1, 1 };
  dp_async_dsss_receiver_state_t *rf = _chunking_create (&gs);
  DP_REQUIRE (rf != NULL);
  (void)dp_async_dsss_receiver_steps (rf, x, 20, out, 64);
  DP_REQUIRE (rf->refine_samples_fed == 20 && rf->refine_hist_cap > 20
              && rf->refine_hist_len == 20);
  const uint64_t fed20 = 20, len19 = 19, cap_rf = rf->refine_hist_cap + 1;
  /* A size the count rule cannot tell apart (min(20, cap + 1) is still 20):
     only the layout key refuses it. */
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rf, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_cap, &cap_rf, sizeof cap_rf);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rf, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_len, &len19, sizeof len19);
  DP_STATE_ACCEPT_TEST (dp_async_dsss_receiver, rf, off_len, &fed20,
                        sizeof fed20);
  dp_async_dsss_receiver_destroy (rf);

  /* A v16 blob, its layout without the ring, is refused. */
  const size_t   nb   = dp_async_dsss_receiver_state_bytes (rx);
  unsigned char *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  dp_async_dsss_receiver_get_state (rx, blob);
  const uint16_t v16 = 16u;
  memcpy (blob + offsetof (dp_state_hdr_t, version), &v16, sizeof v16);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_ERR_INVALID);

  /* A v25 blob, its timing loop Gardner's, is refused: v26's child packs
     the detector. Restored to v26, the same blob is accepted, so the
     version alone is what refuses it. */
  dp_async_dsss_receiver_get_state (rx, blob);
  const uint16_t v25 = 25u;
  memcpy (blob + offsetof (dp_state_hdr_t, version), &v25, sizeof v25);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_ERR_INVALID);
  const uint16_t v26 = DP_ASYNC_DSSS_RECEIVER_STATE_VERSION;
  memcpy (blob + offsetof (dp_state_hdr_t, version), &v26, sizeof v26);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK);
  free (blob);
  dp_async_dsss_receiver_destroy (rx);
  free (x);
  free (data);
  return 0;
}

/* The fallback: a start older than the hand-over ring holds starts the live
 * chain at the first whole period at or past D - cap, the oldest sample held
 * at every chunking. No signal reaches it: the fine estimate's start is never
 * behind its last block, and CarrierAcquisition's is within the lag the ring
 * is sized for. Its refine Dll drifting on noise does, on 29 of 1,089
 * geometries (validate_async_dsss_receiver_refine --fallback-sweep), and this
 * is one of them: CODE7 at 2 samples a chip, 35,714 sym/s,
 * CarrierAcquisition's, seeded, on complex unit noise, seed 0x2976, where D is
 * 3,276 samples, the ring 54 and the start 3,234. The premise, a DP_REQUIRE:
 * that start. The claim: the output is the same at every chunking
 * dp_chunk_invariance() makes. Sabotage: fall back to the oldest sample this
 * call's ring holds (before - refine_hist_len) instead of D - cap -> the
 * chunkings differ. */
static int
_test_fallback_is_chunk_invariant (void)
{
  chunking_geom_t g   = { 2.0e6, 35714.29, 0.5, 1, 0 };
  const size_t    n   = 16384;
  float _Complex *x   = malloc (n * sizeof *x);
  uint32_t        rng = 0x2976u;
  DP_REQUIRE (x != NULL);
  for (size_t i = 0; i < n; i++)
    x[i] = dp_cgauss (&rng);
  dp_async_dsss_receiver_state_t *one = _chunking_create (&g);
  DP_REQUIRE (one != NULL);
  float _Complex *a;
  const size_t    n_a   = _stream (one, x, n, n, &a);
  const uint64_t  d     = one->refine_periods * one->tsamps,
                  start = one->samples_in - one->state_samples;
  printf ("  fallback: D %llu, ring %zu, start %llu, %zu symbols\n",
          (unsigned long long)d, one->refine_hist_cap,
          (unsigned long long)start, n_a);
  DP_REQUIRE (dp_async_dsss_receiver_get_tracking (one) == 1 && n_a > 0);
  /* A period is 14 samples, so whole periods are multiples of it. */
  DP_REQUIRE (start == (d - one->refine_hist_cap + 13) / 14 * 14);
  const size_t te = one->tsamps;
  free (a);
  dp_async_dsss_receiver_destroy (one);

  static const size_t sizes[] = { 2, 3, 5, 13, 15, 29, 230, 1000, 4096, 0 };
  const dp_ci_spec_t  spec    = {
    .name        = "AsyncDsssReceiver fallback",
    .create      = _chunking_create,
    .destroy     = _chunking_destroy,
    .process     = _chunking_process,
    .arg         = &g,
    .in_size     = sizeof (float _Complex),
    .out_size    = sizeof (float _Complex),
    .out_cap     = n,
    .frame_n     = te,
    .extra_sizes = sizes,
  };
  DP_CHECK (dp_chunk_invariance (&spec, x, n) == 0);
  free (x);
  return 0;
}

/* A false seed and a user (doppler#3791). At the 415.1-B-1 point, 2.2 GHz,
 * a seed at a phase and Doppler nobody transmits is given at the stream's
 * start. The user, at 4 dB Es/N0, comes on the air 0.3 s later, past the
 * refine's 0.21 s, or is on the air beside the false seed from the first
 * sample. The refine declines the seed (required in that window, so the case
 * is the one named) and the receiver goes back to searching, one refused hit
 * counted, no Doppler left to read. It then finds the user, hands over the
 * fine estimate and holds both locks, inside 1.2 s of the later of the two.
 * With no release rule set, nothing else would have freed it. Acquisition
 * only: read from the receiver's own locks, no symbol is scored. Sabotage:
 * the bare seed handed over, as it was -> tracking the false seed from
 * 0.21 s, red on both rows. */
static int
_false_seed_then_user (double lag_s)
{
  const double t_free = 0.3; /* the refine is over by then */
  uint8_t      code[1023];
  dp_dsss_gold_1023 (code);
  const double     fc   = DP_CCSDS_415_FC_LO;
  const double     cn0  = dp_ccsds_415_cn0 (4.0, DP_CCSDS_415_SYM_TEST);
  const size_t     push = 4096;
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, -700.0, dp_s415_r_env (), cn0, lag_s, 41u);
  dp_air_t air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 4242u, push));
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fc, true);
  DP_REQUIRE (rx != NULL && rx->fine_on);
  float _Complex *x   = malloc (push * sizeof *x);
  float _Complex *out = malloc (push * sizeof *out);
  DP_REQUIRE (x && out);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 512.0, 900.0, cn0) == DP_OK);

  while (rx->state == DP_ASYNC_DSSS_RX_REFINING
         && (double)air.n_out < t_free * DP_CCSDS_415_FS)
    {
      DP_REQUIRE (dp_air_next (&air, x, push));
      (void)dp_async_dsss_receiver_steps (rx, x, push, out, push);
    }
  const double t_decided = (double)air.n_out / DP_CCSDS_415_FS;
  DP_REQUIRE_MSG (t_decided < t_free, "the refine decided on the false seed");
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_SEARCHING);
  DP_CHECK (dp_async_dsss_receiver_status (rx).refused_hits == 1);
  DP_CHECK (dp_async_dsss_receiver_get_doppler_hz (rx) == 0.0);
  DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx)
            == DP_ASYNC_DSSS_RX_HO_NONE);

  double t_track = NAN, err = NAN, t_lock = NAN;
  int    src = DP_ASYNC_DSSS_RX_HO_NONE;
  while ((double)air.n_out < (t_free + 1.2) * DP_CCSDS_415_FS
         && isnan (t_lock))
    {
      DP_REQUIRE (dp_air_next (&air, x, push));
      (void)dp_async_dsss_receiver_steps (rx, x, push, out, push);
      if (rx->state != DP_ASYNC_DSSS_RX_TRACKING)
        continue;
      if (isnan (t_track))
        {
          t_track = (double)air.n_out / DP_CCSDS_415_FS;
          src     = dp_async_dsss_receiver_get_handover_source (rx);
          err     = dp_async_dsss_receiver_get_doppler_hz (rx)
                    - dp_air_truth (&air, 0, air.n_out).car_hz;
        }
      if (dp_async_dsss_receiver_get_code_locked (rx) == 1
          && dp_async_dsss_receiver_get_symbol_locked (rx) == 1)
        t_lock = (double)air.n_out / DP_CCSDS_415_FS;
    }
  printf ("  a false seed: declined at %.3f s, the user on the air from "
          "%.1f s found and tracked at %.3f s (ho_src %d, %+.2f Hz), both "
          "locks at "
          "%.3f s\n",
          t_decided, e.lag_s, t_track, src, err, t_lock);
  DP_CHECK (src == DP_ASYNC_DSSS_RX_HO_FINE);
  /* the carrier loop's no-slip edge at 2.2 GHz (the design page's) */
  DP_CHECK (fabs (err) < 11.9);
  DP_CHECK (!isnan (t_lock));
  free (x);
  free (out);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_a_false_seed_leaves_the_receiver_free (void)
{
  DP_CHECK (_false_seed_then_user (0.3) == 0);
  /* on the air from the first sample: the row's own case */
  DP_CHECK (_false_seed_then_user (DP_S415_START_ON_EDGE) == 0);
  return 0;
}

/* A declined seed is refused at the same sample at every chunking, and the
 * search restarts at the same one: the 7-chip fixture, seeded falsely on
 * noise, then a user, gives the one-call run's symbols bit for bit for every
 * partition dp_chunk_invariance() makes. Where that sample is, chunking
 * cannot show: _test_a_declined_seed_searches_as_new does. Sabotage: the
 * refused tail dropped instead of searched -> the search starts elsewhere at
 * each chunking, red. */
#define FS_PRE 12000u /* the noise before the user, samples */

static void *
_false_seed_create (void *arg)
{
  (void)arg;
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (70.0, 35714.29, 0.0, false);
  if (rx && dp_async_dsss_receiver_seed (rx, 3.0, 0.0, 70.0) != DP_OK)
    {
      dp_async_dsss_receiver_destroy (rx);
      return NULL;
    }
  return rx;
}

static int
_test_a_declined_seed_is_chunk_invariant (void)
{
  const double    fs = 4.0e6;
  float _Complex *x, *a;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, 7, 4, fs, fs / 35714.29, 0.0, 70.0, 400, FS_PRE, 7u,
                   &x, &n, &data);
  /* The premise: the seed is declined, inside the noise. */
  dp_async_dsss_receiver_state_t *rx = _false_seed_create (NULL);
  DP_REQUIRE (rx != NULL && rx->fine_on);
  const size_t te = rx->tsamps;
  float _Complex none[64];
  size_t at = 0;
  for (; rx->state == DP_ASYNC_DSSS_RX_REFINING && at + te <= FS_PRE; at += te)
    (void)dp_async_dsss_receiver_steps (rx, x + at, te, none, 64);
  DP_REQUIRE_MSG (rx->state == DP_ASYNC_DSSS_RX_SEARCHING
                      && rx->refused_hits == 1,
                  "the false seed is declined on noise");
  dp_async_dsss_receiver_destroy (rx);

  rx = _false_seed_create (NULL);
  DP_REQUIRE (rx != NULL);
  const size_t n_a = _stream (rx, x, n, n, &a);
  printf ("  a declined seed, one call: refused by sample %zu, then %zu "
          "symbols, ho_src %d\n",
          at, n_a, dp_async_dsss_receiver_get_handover_source (rx));
  DP_REQUIRE (dp_async_dsss_receiver_get_tracking (rx) == 1 && n_a > 200);
  free (a);
  dp_async_dsss_receiver_destroy (rx);

  static const size_t sizes[] = { 2, 3, 5, 13, 29, 230, 1000, 4096, 0 };
  const dp_ci_spec_t  spec    = {
    .name        = "AsyncDsssReceiver, a declined seed",
    .create      = _false_seed_create,
    .destroy     = _chunking_destroy,
    .process     = _chunking_process,
    .arg         = NULL,
    .in_size     = sizeof (float _Complex),
    .out_size    = sizeof (float _Complex),
    .out_cap     = n,
    .frame_n     = te,
    .extra_sizes = sizes,
  };
  DP_CHECK (dp_chunk_invariance (&spec, x, n) == 0);
  free (x);
  free (data);
  return 0;
}

/* What the search does after a declined seed is what a new receiver does:
 * the 7-chip fixture again, seeded a few samples in so that the restart
 * falls between block boundaries, against a receiver created at the first
 * block boundary past the restart sample and fed the stream from there. Same
 * symbols, bit for bit. The restart sample is the period start the live chain
 * would have had, so it lies within the last two code periods of the
 * decision. The control is a receiver created one block later, which must
 * differ. Sabotage: the restarted dwell started one block late, or the
 * alignment dropped -> red. */
static int
_test_a_declined_seed_searches_as_new (void)
{
  const double    fs = 4.0e6;
  float _Complex *x, *a, *b, *c, none[64];
  size_t          n, at = 10;
  double         *data;
  dp_dsss_capture (CODE7, 7, 4, fs, fs / 35714.29, 0.0, 70.0, 400, FS_PRE, 7u,
                   &x, &n, &data);
  dp_async_dsss_receiver_state_t *rx
      = _searching_rx (70.0, 35714.29, 0.0, false);
  DP_REQUIRE (rx != NULL && rx->fine_on);
  (void)dp_async_dsss_receiver_steps (rx, x, at, none, 64);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, 3.0, 0.0, 70.0) == DP_OK);
  /* The search runs at the input rate here, so the block grid counts input
     samples and there is no resampler start-up to wait out. */
  DP_REQUIRE (rx->srch_rs == NULL && rx->srch_warm == 0);
  const size_t te = rx->tsamps;
  for (; rx->state == DP_ASYNC_DSSS_RX_REFINING && at + te <= FS_PRE; at += te)
    (void)dp_async_dsss_receiver_steps (rx, x + at, te, none, 64);
  DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_SEARCHING
              && rx->refused_hits == 1);
  const size_t from = (size_t)rx->srch_origin;
  const size_t block
      = rx->acq->search->coherent_bins * (size_t)rx->acq->search->code_bins;
  const size_t start = (from + block - 1) / block * block;
  DP_CHECK (from <= at && at - from < 2 * te);
  /* The premise: there is something to wait out. */
  DP_REQUIRE (from % block != 0 && start + block < FS_PRE);
  const size_t n_a = _stream (rx, x + at, n - at, n, &a);

  dp_async_dsss_receiver_state_t *fresh
      = _searching_rx (70.0, 35714.29, 0.0, false);
  dp_async_dsss_receiver_state_t *late
      = _searching_rx (70.0, 35714.29, 0.0, false);
  DP_REQUIRE (fresh != NULL && late != NULL);
  const size_t n_b = _stream (fresh, x + start, n - start, n, &b);
  const size_t n_c
      = _stream (late, x + start + block, n - start - block, n, &c);
  printf ("  a declined seed: decided by sample %zu, restarted at %zu, first "
          "dwell at %zu (blocks of %zu); %zu symbols, a new receiver's %zu, "
          "one a block later %zu\n",
          at, from, start, block, n_a, n_b, n_c);
  DP_REQUIRE (n_a > 200);
  DP_CHECK (n_a == n_b && memcmp (a, b, n_a * sizeof *a) == 0);
  DP_CHECK (n_c != n_a || memcmp (a, c, n_a * sizeof *a) != 0);
  free (a);
  free (b);
  free (c);
  free (x);
  free (data);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_receiver_destroy (fresh);
  dp_async_dsss_receiver_destroy (late);
  return 0;
}

/* The first child of two receivers' chains whose serialized state differs,
 * or NULL. By child, not the receiver's blob: that carries samples_in, which
 * counts from create and is never reset. */
static const char *
_first_child_apart (const dp_async_dsss_receiver_state_t *a,
                    const dp_async_dsss_receiver_state_t *b)
{
#define CHILD_APART(pfx, pa, pb)                                              \
  do                                                                          \
    {                                                                         \
      const size_t nb   = pfx##_state_bytes (pa);                             \
      int          same = nb == pfx##_state_bytes (pb);                       \
      if (same)                                                               \
        {                                                                     \
          void *ba = calloc (1, nb), *bb = calloc (1, nb);                    \
          pfx##_get_state (pa, ba);                                           \
          pfx##_get_state (pb, bb);                                           \
          same = memcmp (ba, bb, nb) == 0;                                    \
          free (ba);                                                          \
          free (bb);                                                          \
        }                                                                     \
      if (!same)                                                              \
        return #pa;                                                           \
    }                                                                         \
  while (0)
  CHILD_APART (dp_lo, &a->refine_lo, &b->refine_lo);
  /* The LO's blob is its phase alone; its frequency is compared here. */
  if (a->refine_lo.phase_inc != b->refine_lo.phase_inc
      || a->refine_lo.norm_freq != b->refine_lo.norm_freq)
    return "refine_lo's frequency";
  CHILD_APART (dp_dll, a->refine_dll, b->refine_dll);
  if ((a->ca == NULL) != (b->ca == NULL))
    return "one has CarrierAcquisition";
  if (a->ca)
    {
      CHILD_APART (dp_RateConverter, a->refine_rc, b->refine_rc);
      CHILD_APART (dp_carrier_acq, a->ca, b->ca);
    }
  if (a->refine_dwell_periods != b->refine_dwell_periods
      || a->refine_periods != b->refine_periods)
    return "the refine's clock";
  CHILD_APART (dp_carrier_nda, &a->car, &b->car);
  CHILD_APART (dp_dll, a->dll, b->dll);
  CHILD_APART (dp_RateConverter, a->rc, b->rc);
  CHILD_APART (dp_mpsk_receiver, a->rx, b->rx);
#undef CHILD_APART
  return NULL;
}

/* A receiver that has tracked, coasted and been retuned gives, after
 * reset() and a second seed, what a new receiver gives for that seed: every
 * loop's state bit for bit after the reset, after the seed and after every
 * code period, and the same symbols (doppler#3972). With the refine and
 * without it, at a carrier that aids the code loop. The first pass leaves
 * behind everything a seed has to undo: a hold and a coast, a retuned code
 * lock, a rate aid; and the refine's floor is moved between the passes,
 * which the second seed must take. The control is a seed a tenth of a chip
 * away, which must differ.
 *
 * And no seed makes an object: the loops and the converters' buffers are
 * the ones create() made, already sized, through both passes (doppler#2504).
 *
 * Sabotages: any one child's reset, the lock rule, the rate aid or the
 * refine's floor left out of the seeding -> red; the converters not primed
 * at create -> the buffer checks red. */
static int
_test_a_second_seed_is_a_new_receiver (void)
{
  const size_t    n_sym = 1200, lead = 105;
  double         *data;
  float _Complex *x;
  size_t          n;
  dp_dsss_windowed_capture (CODE7, 7, 3, 3.0e6, 3.0e6 / 35714.29, 150.0, 90.0,
                            n_sym, lead, 11u, 80, 200, &x, &n, &data);
  DP_REQUIRE (x != NULL);
  /* No refine; the fine estimate's; CarrierAcquisition's. */
  for (int row = 0; row < 3; row++)
    {
      const int                       refine = row > 0, fine = row != 2;
      dp_async_dsss_receiver_state_t *r[3];
      for (int i = 0; i < 3; i++)
        {
          r[i] = dp_async_dsss_receiver_create (
              CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, fine ? 58.0 : NO_FINE_CN0,
              1e-2, 0.9, 500.0, 4, 8, 0, 0.5, 4, 14.0, 32, 8, false,
              fine ? 100000 : NO_FINE_BLOCKS, 2.2e9, 0.0, false,
              dp_gap_frame (0.002, 35714.29), 0.0, refine != 0, -1, 0, 0.0);
          DP_REQUIRE (r[i] != NULL && (r[i]->ca != NULL) == !fine);
        }
      dp_async_dsss_receiver_state_t *a = r[0], *b = r[1], *c = r[2];
      const size_t                    te = a->tsamps;
      const void *const               made[]
          = { a->refine_dll,  a->refine_rc,
              a->ca,          a->dll,
              a->rc,          a->rx,
              a->rc->bufs[0], a->refine_rc ? a->refine_rc->bufs[0] : NULL };
      const size_t cap_refine = a->refine_rc ? a->refine_rc->buf_cap : 0;
      const size_t cap_track  = a->rc->buf_cap;
      DP_CHECK (!a->refine_rc || cap_refine >= 2 * a->refine_segments
                || cap_refine == te);
      DP_CHECK (cap_track >= 2 * a->segments || cap_track == te);

      /* The first pass: track, then silence until the loops coast. */
      DP_REQUIRE (dp_async_dsss_receiver_seed (a, 0.0, 150.0, 58.0) == DP_OK);
      float _Complex *sa, *sb;
      (void)_stream (a, x + lead, n - lead, te, &sa);
      free (sa);
      DP_REQUIRE (a->state == DP_ASYNC_DSSS_RX_TRACKING);
      DP_REQUIRE (a->had_lock);
      float _Complex *z = calloc (te, sizeof *z), junk[64];
      for (size_t k = 0; k < 20000 && !a->car.coast; k++)
        (void)dp_async_dsss_receiver_steps (a, z, te, junk, 64);
      free (z);
      DP_REQUIRE (a->car.coast && a->dll->coast && a->dll->held_inc);
      dp_async_dsss_receiver_configure_lock_raw (a, 1e30, 1e30, 3, 0.4, 1, 9);
      DP_REQUIRE (_first_child_apart (a, b) != NULL);

      dp_async_dsss_receiver_reset (a);
      const char *apart = _first_child_apart (a, b);
      DP_CHECK_MSG (apart == NULL, apart ? apart : "after reset()");

      /* The second, from another place in the stream. */
      const size_t at = lead + 5 * te + 6; /* two chips into a period */
      for (int i = 0; i < 3; i++)
        {
          DP_REQUIRE (dp_async_dsss_receiver_set_refine_min_blocks (r[i], 11)
                      == DP_OK);
          DP_REQUIRE (dp_async_dsss_receiver_seed (r[i], i == 2 ? 2.1 : 2.0,
                                                   160.0, 58.0)
                      == DP_OK);
        }
      DP_CHECK (_first_child_apart (c, b) != NULL); /* the control */
      apart = _first_child_apart (a, b);
      DP_CHECK_MSG (apart == NULL, apart ? apart : "after the seed");

      sa        = malloc (n * sizeof *sa);
      sb        = malloc (n * sizeof *sb);
      size_t na = 0, nb = 0;
      for (size_t pos = at; pos + te <= n && !apart; pos += te)
        {
          na += dp_async_dsss_receiver_steps (a, x + pos, te, sa + na, n - na);
          nb += dp_async_dsss_receiver_steps (b, x + pos, te, sb + nb, n - nb);
          apart = _first_child_apart (a, b);
        }
      printf ("  a second seed, refine %d, fine %d: %zu symbols, a new "
              "receiver's %zu"
              "%s%s\n",
              refine, fine, na, nb, apart ? ", first apart: " : "",
              apart ? apart : "");
      DP_CHECK_MSG (apart == NULL, "every period, every loop");
      DP_CHECK (a->state == DP_ASYNC_DSSS_RX_TRACKING);
      DP_CHECK (na > n_sym / 2 && na == nb);
      DP_CHECK (memcmp (sa, sb, na * sizeof *sa) == 0);

      const void *const now[]
          = { a->refine_dll,  a->refine_rc,
              a->ca,          a->dll,
              a->rc,          a->rx,
              a->rc->bufs[0], a->refine_rc ? a->refine_rc->bufs[0] : NULL };
      DP_CHECK_MSG (memcmp (made, now, sizeof made) == 0,
                    "no seed makes an object");
      DP_CHECK (!a->refine_rc || a->refine_rc->buf_cap == cap_refine);
      DP_CHECK (a->rc->buf_cap == cap_track);
      free (sa);
      free (sb);
      for (int i = 0; i < 3; i++)
        dp_async_dsss_receiver_destroy (r[i]);
    }
  free (x);
  free (data);
  return 0;
}

/* refine false: the seed IS the hand-over (async-dsss-receiver.md §4.4).
 * CODE7 at 1 Mchip/s, 3 samples a chip, 35,714 sym/s, a 2 ms code-only
 * window (80 of every 200 symbols code only), so the search runs 140 deep.
 *
 * - An outside seed lands in tracking at once: state_samples 0, the chip
 *   phase read back is the seed's, and refining is never entered.
 * - Found by its own search, the receiver goes searching -> tracking at
 *   every chunking (never refining on any call), decodes every symbol, and
 *   gives the one-shot's symbols bit for bit for every partition
 *   dp_chunk_invariance() makes: the live chain starts on the seed's sample
 *   whichever call it lands in.
 * - A blob in the refining state (a refine-true receiver, seeded) is one
 *   this receiver cannot be in: set_state() refuses it, and a refine-true
 *   twin takes it.
 *
 * Sabotages: seed() refining whatever the knob says -> the state checks
 * red; the no-refine chain built half a chip late -> the phase readback
 * red (the loop still pulls in and decodes); set_state()'s refining check
 * removed -> the blob check red. */
static void *
_no_refine_create (void *arg)
{
  (void)arg;
  return dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, 58.0, 1e-2, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (0.002, 35714.29), 0.0, false, -1, 0, 0.0);
}

static int
_test_no_refine_hands_over_at_the_seed (void)
{
  /* The outside seed. */
  dp_async_dsss_receiver_state_t *rx = _no_refine_create (NULL);
  DP_REQUIRE (rx != NULL);
  DP_REQUIRE (rx->acq->search->coherent_bins
              >= DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS (rx->bn_carrier));
  DP_CHECK (dp_async_dsss_receiver_seed (rx, 3.25, 120.0, 58.0) == DP_OK);
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_TRACKING);
  DP_CHECK (dp_async_dsss_receiver_get_refining (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_status (rx).state_samples == 0);
  DP_CHECK (fabs (dp_async_dsss_receiver_get_chip_phase (rx) - 3.25) < 1e-9);
  DP_CHECK (dp_async_dsss_receiver_get_doppler_hz (rx) == 120.0);
  /* The seed is the hand-over, and the source says so. */
  DP_CHECK (dp_async_dsss_receiver_get_handover_source (rx)
            == DP_ASYNC_DSSS_RX_HO_SEED);

  /* A refining blob: refused here, taken by a refine-true twin. */
  dp_async_dsss_receiver_state_t *yes = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, 58.0, 1e-2, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (0.002, 35714.29), 0.0, true, -1, 0, 0.0);
  dp_async_dsss_receiver_state_t *twin = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, 58.0, 1e-2, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
      dp_gap_frame (0.002, 35714.29), 0.0, true, -1, 0, 0.0);
  DP_REQUIRE (yes && twin);
  DP_REQUIRE (dp_async_dsss_receiver_seed (yes, 3.25, 120.0, 58.0) == DP_OK);
  DP_REQUIRE (yes->state == DP_ASYNC_DSSS_RX_REFINING);
  const size_t nb = dp_async_dsss_receiver_state_bytes (yes);
  DP_REQUIRE (nb == dp_async_dsss_receiver_state_bytes (rx));
  void *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  dp_async_dsss_receiver_get_state (yes, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_ERR_INVALID);
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_TRACKING); /* refused: unchanged */
  DP_CHECK (dp_async_dsss_receiver_set_state (twin, blob) == DP_OK);
  free (blob);
  dp_async_dsss_receiver_destroy (twin);
  dp_async_dsss_receiver_destroy (yes);
  dp_async_dsss_receiver_destroy (rx);

  /* Its own search, at every chunking. */
  const size_t    n_sym = 400;
  double         *data;
  float _Complex *x;
  size_t          n;
  dp_dsss_windowed_capture (CODE7, 7, 3, 3.0e6, 3.0e6 / 35714.29, 0.0, 90.0,
                            n_sym, 0, 11u, 80, 200, &x, &n, &data);
  DP_REQUIRE (x != NULL);
  static const size_t chunks[] = { 1, 7, 64, 1000, 0 };
  for (size_t c = 0; c < sizeof chunks / sizeof *chunks; c++)
    {
      dp_async_dsss_receiver_state_t *r = _no_refine_create (NULL);
      DP_REQUIRE (r != NULL);
      const size_t    chunk = chunks[c] ? chunks[c] : n;
      float _Complex *syms  = malloc (n * sizeof *syms);
      size_t          ns = 0, refining = 0;
      DP_REQUIRE (syms != NULL);
      for (size_t pos = 0; pos < n; pos += chunk)
        {
          const size_t take = pos + chunk <= n ? chunk : n - pos;
          ns += dp_async_dsss_receiver_steps (r, x + pos, take, syms + ns,
                                              n - ns);
          refining += r->state == DP_ASYNC_DSSS_RX_REFINING;
        }
      DP_CHECK (refining == 0);
      DP_CHECK (dp_async_dsss_receiver_get_tracking (r) == 1);
      DP_CHECK (ns > n_sym / 2);
      DP_CHECK (dp_dsss_sync_ber (syms, ns, data, n_sym + 4) == 0.0);
      free (syms);
      dp_async_dsss_receiver_destroy (r);
    }
  const dp_ci_spec_t spec = {
    .name     = "AsyncDsssReceiver, refine false",
    .create   = _no_refine_create,
    .destroy  = _chunking_destroy,
    .process  = _chunking_process,
    .arg      = NULL,
    .in_size  = sizeof (float _Complex),
    .out_size = sizeof (float _Complex),
    .out_cap  = n,
    .frame_n  = 21,
  };
  DP_CHECK (dp_chunk_invariance (&spec, x, n) == 0);
  free (x);
  free (data);
  return 0;
}

/* The carrier loop's bandwidth from the loop-SNR rule
 * (async-dsss-receiver.md §1.3, and "Its bandwidth" under §4.10's
 * carrier loop): at the
 * 415.1-B-1 floor, C/N0 38.77 dB-Hz, rho = C/N0 T is 2.397 at 2.2 GHz and
 * 1.884 at 2.8 GHz (T = 1023 chips at the carrier times 31/21216), and
 * with the M = 2 detector's squaring loss S_L = 1 / (1 + 1/(2 rho)),
 * which the 20 dB counts, bn = rho S_L /
 * 200 is 0.00993 and 0.00744;
 * at a design C/N0 the rule allows wider, the release's 0.04. A receiver
 * built at the floor carries that bandwidth, and its tracking carrier loop
 * runs at it.
 *
 * The loop it builds is carrier_nda in the unit form at the design update
 * SNR, updated once a code period, with the block lock det_ratio_block_len()
 * sizes at the unit form's jitter.
 *
 * Sabotage: the release's constant restored in create() (bn_carrier =
 * DP_ASYNC_DSSS_RX_BN_CARRIER) -> every receiver row red; the block lock not
 * set in the build -> the block rows red; the cap dropped ->
 * the 70 dB-Hz row red; the rule's 200 as 100, or S_L dropped -> the floor
 * rows red. */
static int
_test_carrier_bn_follows_the_loop_snr_rule (void)
{
  const double chip22 = 2.2e9 * 31.0 / 21216.0,
               chip28 = 2.8e9 * 31.0 / 21216.0;
  DP_CHECK_MSG (
      fabs (dp_async_dsss_receiver_carrier_bn (38.77, chip22, 1023) - 0.009919)
          < 1e-5,
      "2.2 GHz at the floor: rho S_L / 200");
  DP_CHECK_MSG (
      fabs (dp_async_dsss_receiver_carrier_bn (38.77, chip28, 1023) - 0.007443)
          < 1e-5,
      "2.8 GHz at the floor: rho S_L / 200");
  DP_CHECK_MSG (dp_async_dsss_receiver_carrier_bn (70.0, chip22, 1023)
                    == DP_ASYNC_DSSS_RX_BN_CARRIER,
                "where the rule allows wider, the release's bandwidth");
  /* A receiver built at the floor carries the rule's bandwidth. */
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      CODE7, 7, 1.0e6, 35714.29, 3.0e6, 2, 38.77, 1e-2, 0.9, 500.0, 4, 8, 0,
      0.5, 4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0, true, -1,
      0, 0.0);
  DP_REQUIRE (rx != NULL);
  const double want = dp_async_dsss_receiver_carrier_bn (38.77, 1.0e6, 7);
  DP_CHECK_MSG (want < DP_ASYNC_DSSS_RX_BN_CARRIER && rx->bn_carrier == want,
                "the receiver's carrier bandwidth is the rule's at its C/N0");
  /* Its tracking chain's carrier loop, built by create(), runs at it. */
  DP_CHECK_MSG (dp_carrier_nda_get_bn (&rx->car) == want,
                "the tracking carrier loop is built at that bandwidth");
  /* The loop's form and lock, as create() derives them: the unit
     denominator at the design update SNR, and the block lock at the
     public count (dp_async_dsss_receiver_carrier_lock_n_noncoh()). */
  {
    const double g = pow (10.0, 38.77 / 10.0) * 7.0 / 1.0e6;
    const int    b = (int)dp_async_dsss_receiver_carrier_lock_n_noncoh (
        38.77, 1.0e6, 7, 4, 2);
    printf ("  carrier lock: gamma %.4f, block %u (derived %d), threshold "
            "%.3f\n",
            rx->car_gamma, rx->car_blk, b,
            dp_carrier_nda_get_block_thresh (&rx->car));
    DP_CHECK (fabs (rx->car_gamma / g - 1.0) < 1e-12);
    DP_CHECK (rx->car.den == DP_CARRIER_NDA_DEN_UNIT
              && rx->car.den_gamma == rx->car_gamma);
    DP_CHECK (b >= 2 && rx->car_blk == (uint32_t)b
              && rx->car.blk_len == rx->car_blk);
    DP_CHECK (dp_carrier_nda_get_block_thresh (&rx->car)
              == dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, b));
    DP_CHECK (rx->car.t_upd == (double)rx->tsamps);
  }
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* refine false needs a deep search: refused below
 * DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS at the receiver's carrier bandwidth, 25
 * at the widest (DP_ASYNC_DSSS_RX_BN_CARRIER, which a design C/N0 of 70 dB-Hz
 * takes here), built at it, and refine true built at every depth. CODE7 at
 * 1 Mchip/s, so a code period is 7 us: a
 * code-only window of 49.5 periods gives code_only_epochs 48 and D 24, one
 * of 50.5 gives 49 and D 25, and none gives D = 1, the one-epoch search.
 *
 * Sabotages: no refusal -> the D = 24 and D = 1 rows red; the rule moved a
 * bin (> in place of >=, or 1 / bn rounded down) -> the D = 25 row or the
 * D = 24 row red. */
static int
_test_no_refine_needs_a_deep_search (void)
{
  /* The rule is coherent_bins >= 1 / bn, a ceiling: a non-integer
     reciprocal rounds up, a whole one stands (review C6: rounding to
     nearest admitted 25 at 1 / bn = 25.4). */
  DP_CHECK (DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS (1.0 / 25.4) == 26);
  DP_CHECK (DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS (0.04) == 25);

  static const struct
  {
    double epochs; /* the gap's, 11 symbols of them */
    size_t d;
  } rows[] = { { 0.0, 1 }, { 49.5, 24 }, { 50.5, 25 } };
  DP_CHECK (DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS (DP_ASYNC_DSSS_RX_BN_CARRIER)
            == 25);
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      const double gap_s = rows[i].epochs * 7e-6;
      const double rs    = gap_s > 0.0 ? 11.0 / gap_s : 35714.29;
      dp_async_dsss_receiver_state_t *with = dp_async_dsss_receiver_create (
          CODE7, 7, 1.0e6, rs, 3.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4, 8, 0, 0.5,
          4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
          dp_gap_frame (gap_s, rs), 0.0, true, -1, 0, 0.0);
      DP_REQUIRE (with != NULL);
      DP_REQUIRE (with->bn_carrier == DP_ASYNC_DSSS_RX_BN_CARRIER);
      DP_REQUIRE (with->acq->search->coherent_bins == rows[i].d);
      dp_async_dsss_receiver_destroy (with);
      dp_async_dsss_receiver_state_t *without = dp_async_dsss_receiver_create (
          CODE7, 7, 1.0e6, rs, 3.0e6, 2, 70.0, 1e-2, 0.9, 500.0, 4, 8, 0, 0.5,
          4, 14.0, 32, 8, false, 100000, 0.0, 0.0, false,
          dp_gap_frame (gap_s, rs), 0.0, false, -1, 0, 0.0);
      DP_CHECK ((without != NULL) == (rows[i].d >= 25));
      dp_async_dsss_receiver_destroy (without);
    }
  return 0;
}

/* The hand-over with no refine on a Doppler ramp, at the 415.1-B-1
 * specification point (async-dsss-receiver.md §1, §4.4): the CCSDS Gold
 * code at 2.8 GHz x 31/21216 chips a second, 3,000 sym/s, 11 MSa/s in, 4 dB
 * Es/N0, +/-1,500 Hz, the residual's rate R_env as the rate bound
 * (dp_s415_r_env(), 11 Hz/s, async-dsss-receiver.md §1.8) and a 275-symbol
 * code-only window. At R_env the drift depth f_epoch / sqrt(2 R_env) is
 * far past the window, so the window's half binds: 275/3000 s is 366 whole
 * epochs at 3,999.3 a second, (366 + 1)/2 = 183, and the FFT-smooth floor
 * takes 180. The emitter is the 415.1 scene (dp_air_test.h: the shipped
 * synth with its window, the front end's converter to 11 MSa/s, a
 * DopplerChannel at the carrier) on a ramp at R_env from -1,000 and -500
 * Hz, plus the shipped AWGN; the truth at the hand-over is the channel's
 * own offset there.
 *
 * What the header claims for refine false, and nothing about the loops
 * after it: the receiver goes searching -> tracking without refining, and
 * the Doppler it hands over is the truth at the hand-over sample within
 * half a search row plus the block's half-dwell age at the rate bound,
 * both printed. Whether the loops then lock
 * is a rate, measured both ways in validate_async_dsss_receiver_lock's RAMP
 * rows.
 *
 * Sabotage: a seed() that refines whatever the knob says -> both rows red
 * (it reads refining, and hands over the refine's estimate). */
#define RAMP_CHUNK 16384u
static int
_ramp_handover (double f0, uint32_t seed, double *err_hz, double *bound_hz,
                int *never_refining)
{
  const double fc = DP_CCSDS_415_FC_HI, chip = dp_ccsds_415_chip_rate (fc);
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const double rate = dp_s415_r_env ();
  uint8_t      code[1023];
  dp_dsss_gold_1023 (code);
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fc, false);
  /* The emitter on the air (dp_air_test.h): the shipped synth with its
     window, the front end's converter, a Doppler channel on the ramp. */
  /* on the edge: fixed draws of the hand-over's bound. The bound over
     drawn starts is validate_async_dsss_receiver_lock's ramp. */
  dp_air_emitter_t e = dp_s415_emitter (code, fc, f0, rate, cn0,
                                        DP_S415_START_ON_EDGE, 100u + seed);
  dp_air_t         air;
  float _Complex  *x   = malloc (RAMP_CHUNK * sizeof *x);
  float _Complex  *out = malloc (RAMP_CHUNK * sizeof *out);
  DP_REQUIRE (rx && x && out
              && dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 7919u + seed,
                              RAMP_CHUNK));
  const size_t D = rx->acq->search->coherent_bins;
  /* The code-only window's half binds at R_env (the derivation above). */
  DP_REQUIRE (D == 180);
  /* Half a row, and the half-dwell age at the rate bound. */
  *bound_hz       = 0.5 * rx->acq->search->doppler_res_hz
                    + rate * 0.5 * (double)D * 1023.0 / chip;
  *never_refining = 1;
  *err_hz         = NAN;
  for (size_t fed = 0;
       fed < (size_t)(0.5 * DP_CCSDS_415_FS) && isnan (*err_hz);)
    {
      DP_REQUIRE (dp_air_next (&air, x, RAMP_CHUNK));
      (void)dp_async_dsss_receiver_steps (rx, x, RAMP_CHUNK, out, RAMP_CHUNK);
      fed += RAMP_CHUNK;
      if (rx->state == DP_ASYNC_DSSS_RX_REFINING)
        *never_refining = 0;
      if (rx->state == DP_ASYNC_DSSS_RX_TRACKING)
        {
          /* The hand-over's sample: tracking since state_samples ago; the
             truth there is the channel's own offset. */
          const uint64_t at = rx->samples_in - rx->state_samples;
          *err_hz           = dp_async_dsss_receiver_get_doppler_hz (rx)
                              - dp_air_truth (&air, 0, at).car_hz;
        }
    }
  free (x);
  free (out);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_no_refine_hands_over_the_search_doppler (void)
{
  static const double f0s[] = { -1000.0, -500.0 };
  for (size_t i = 0; i < 2; i++)
    {
      double err, bound;
      int    never_refining;
      DP_REQUIRE (_ramp_handover (f0s[i], 1u, &err, &bound, &never_refining)
                  == 0);
      printf ("  no-refine hand-over from %.0f Hz: %.1f Hz off the truth "
              "(bound %.1f)\n",
              f0s[i], err, bound);
      DP_CHECK (never_refining == 1);
      DP_CHECK (!isnan (err) && fabs (err) <= bound);
    }
  return 0;
}

/* What the code loop holds through a dropout (doppler#4055, doppler#4086,
 * doppler#4090). The hand-over's phase is on the search's grid, up to a
 * quarter of a chip off, and while the loop pulls that in its integrator
 * swings past a chip a second and back, with both lock flags up. With the
 * carrier's aid none of that is held: the hold is the seed's rate, 0, plus
 * the aid, always. Without it the integrator is all that knows the clock, so
 * its last rate with both flags up is held, from the first such period on.
 *
 * One emitter at the point, 2.8 GHz and 10 dB, a receiver seeded with the
 * truth plus `step` chips, and the signal cut for a second, the noise on.
 * The seed is exact, so each row's swing is the one asked for. Aided:
 *
 *   early:   a quarter chip off, cut while the integrator swings.
 *   second:  cut, back, and cut again while the loop pulls in what the first
 *            dropout left. The emitter moves a quarter chip while it is
 *            away, so that there is something to pull in.
 *   settled: a quarter chip off, cut long after.
 *
 * And unaided, on a clock 0.5 ppm off, 2 chips/s that only the integrator
 * knows, either sign:
 *
 *   clock:   cut long after the lock.
 *   soon:    cut 0.4 s after the seed, when the loop has the clock but is
 *            still settling. A rule that waits for the loop to settle holds
 *            the seed's rate here and walks two chips off.
 *
 * Not claimed, and not asserted: an unaided cut sooner than that, or soon
 * after a return, where the swing is held and the signal is often lost.
 *
 * Over each dropout the replica must drift under half a chip, the detector's
 * reach, and it must lock again within a second; an aided loop's own rate
 * must read exactly none at its end, and an unaided one's must be nearer the
 * clock's than none. The emitter's own move is no drift of the replica's, so
 * it is taken out: it is a whole number of samples, 0.37 chip each, so
 * `second`'s quarter chip is one of them.
 *
 * And the carrier's phase must run on through the coast's entry: the
 * oscillator advances at the held frequency and nothing else (doppler#4091).
 *
 * Sabotage: the held carrier restored with its phase -> every row red; the
 * mark with the aid on -> `early` and `second` red; no mark at
 * all -> the unaided rows red; the mark only after 1.3 s of the code flag up
 * -> `soon` red. */
typedef struct
{
  const char *name;
  double      step;     /* the seed's error, chips                    */
  int         aided;    /* the carrier aids the code loop             */
  double      cut_s[2]; /* tracking before each cut, s; 0: no cut     */
  double      jump;     /* the emitter's move in the first dropout, chips */
  double      f0;       /* the carrier offset, and so the clock's, Hz    */
} hold_row_t;

#define HOLD_PUSH 5500u /* half a millisecond */

/* One push on the air: the emitter at `amp`, 0 when gone, in the noise. */
static void
_hold_push (dp_async_dsss_receiver_state_t *rx, dp_air_t *air,
            dp_awgn_state_t *g, float amp, float _Complex *x,
            float _Complex *z, float _Complex *out)
{
  DP_CHECK (dp_air_next (air, x, HOLD_PUSH));
  dp_awgn_generate (g, HOLD_PUSH, z, HOLD_PUSH);
  for (size_t i = 0; i < HOLD_PUSH; i++)
    z[i] += amp * x[i];
  (void)dp_async_dsss_receiver_steps (rx, z, HOLD_PUSH, out, HOLD_PUSH);
}

/* The code NCO's word is the start of a sample's dwell and the prompt is
   taken at its centre, so on the code it reads half a sample low (the
   receiver header, "<prefix>.phase.code"). In chips. */
static double
_hold_half (const dp_async_dsss_receiver_state_t *rx)
{
  return 0.5 * rx->chip_rate / DP_CCSDS_415_FS;
}

static double
_hold_chip_err (const dp_async_dsss_receiver_state_t *rx, const dp_air_t *air)
{
  return remainder (dp_async_dsss_receiver_status (rx).chip_phase
                        + _hold_half (rx)
                        - dp_air_truth (air, 0, air->n_out).code_chips,
                    (double)DP_CCSDS_415_SF);
}

static int
_hold_both_up (const dp_async_dsss_receiver_state_t *rx)
{
  return dp_async_dsss_receiver_get_symbol_locked (rx) == 1
         && dp_async_dsss_receiver_get_code_locked (rx) == 1;
}

/* One push of noise alone, fed in pieces under a code period, so that a call
   runs one period at most. In a period that coasts the carrier's oscillator
   must advance by the held frequency (its own increment and the command)
   times the period, the one that enters the coast included (doppler#4091).
   Returns the worst of what it is off by, cycles, and adds the periods seen to
   `seen`. */
static double
_hold_push_away (dp_async_dsss_receiver_state_t *rx, dp_air_t *air,
                 dp_awgn_state_t *g, float _Complex *x, float _Complex *z,
                 float _Complex *out, size_t *seen)
{
  const size_t piece = HOLD_PUSH / 5;
  double       worst = 0.0;
  DP_CHECK (piece < rx->tsamps);
  DP_CHECK (dp_air_next (air, x, HOLD_PUSH));
  dp_awgn_generate (g, HOLD_PUSH, z, HOLD_PUSH);
  for (size_t i = 0; i < HOLD_PUSH; i += piece)
    {
      const uint32_t before = dp_lo_get_phase (&rx->car.nco);
      (void)dp_async_dsss_receiver_steps (rx, z + i, piece, out, HOLD_PUSH);
      const uint32_t after = dp_lo_get_phase (&rx->car.nco);
      if (!rx->car.coast || after == before)
        continue;
      const double off = (double)(uint32_t)(after - before) / 4294967296.0
                         - (dp_lo_get_phase_inc (&rx->car.nco) / 4294967296.0
                            + rx->car.ctl_cyc)
                               * (double)rx->tsamps;
      worst            = fmax (worst, fabs (remainder (off, 1.0)));
      (*seen)++;
    }
  return worst;
}

static int
_hold_row (const uint8_t *code, const hold_row_t *w)
{
  const double      fc = DP_CCSDS_415_FC_HI, f0 = w->f0, drop_s = 1.0;
  const double      cn0    = dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST);
  const double      sf     = (double)DP_CCSDS_415_SF;
  const double      push_s = HOLD_PUSH / DP_CCSDS_415_FS;
  dp_ccsds_415_rx_t a;
  DP_REQUIRE (dp_s415_table (&a, fc, 0.0, false, DP_CCSDS_415_FS,
                             DP_CCSDS_415_SYM_TEST, true, NULL)
              == 0);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, DP_CCSDS_415_SF, a.chip_rate, a.symbol_rate, a.sample_rate, a.m,
      a.cn0_dbhz, a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps,
      a.differential, a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, a.refine_max_n_blocks,
      w->aided ? a.carrier_freq_hz : 0.0, 0.0, false,
      dp_ccsds_415_frame_default (), a.doppler_rate, false, -1, 0, 0.0);
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, f0, 0.0, cn0, DP_S415_START_DRAWN, 77u);
  dp_air_t         air;
  dp_awgn_state_t *g = dp_awgn_create (
      4055u, dp_awgn_amplitude_for_snr (
                 (float)(cn0 - 10.0 * log10 (DP_CCSDS_415_FS)), 1.0f));
  float _Complex *x   = malloc (HOLD_PUSH * sizeof *x);
  float _Complex *z   = malloc (HOLD_PUSH * sizeof *z);
  float _Complex *out = malloc (HOLD_PUSH * sizeof *out);
  DP_REQUIRE (
      rx && g && x && z && out
      && dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, NAN, 0u, HOLD_PUSH));
  for (int i = 0; i < 20; i++) /* past the front end's start */
    DP_REQUIRE (dp_air_next (&air, x, HOLD_PUSH));
  const double seed = fmod (dp_air_truth (&air, 0, air.n_out).code_chips
                                - _hold_half (rx) + w->step + sf,
                            sf);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, seed, f0, cn0) == DP_OK);

  int alive = 1;
  for (int c = 0; c < 2 && w->cut_s[c] > 0.0 && alive; c++)
    {
      const long on   = lround (w->cut_s[c] / push_s);
      const long away = lround (drop_s / push_s);
      for (long k = 0; k < on; k++)
        _hold_push (rx, &air, g, 1.0f, x, z, out);
      DP_REQUIRE (_hold_both_up (rx)); /* the cut is of a locked receiver */
      const double e_cut = _hold_chip_err (rx, &air);
      const double car_hz
          = (rx->car.nco.norm_freq + rx->car.held_integ / rx->car.t_upd)
                * DP_CCSDS_415_FS
            - dp_air_truth (&air, 0, air.n_out).car_hz;
      /* Samples nobody hears: the emitter has moved on by as many. */
      const size_t n_jump
          = c == 0 ? (size_t)lround (w->jump * DP_CCSDS_415_FS / a.chip_rate)
                   : 0;
      const double jump = (double)n_jump * a.chip_rate / DP_CCSDS_415_FS;
      if (n_jump)
        DP_REQUIRE (dp_air_next (&air, x, n_jump));
      size_t coasted  = 0;
      double jump_cyc = 0.0;
      for (long k = 0; k < away; k++)
        jump_cyc = fmax (jump_cyc,
                         _hold_push_away (rx, &air, g, x, z, out, &coasted));
      const double e_ret = _hold_chip_err (rx, &air);
      const double own = (dp_dll_get_code_rate (rx->dll) - 1.0) * a.chip_rate;
      double       back_s = NAN;
      for (long k = 1; k <= lround (1.0 / push_s) && isnan (back_s); k++)
        {
          _hold_push (rx, &air, g, 1.0f, x, z, out);
          if (_hold_both_up (rx))
            back_s = (double)k * push_s;
        }
      printf ("  hold, %-8s dropout %d: %+.2f chip at the cut, the carrier "
              "%+.1f Hz off; %+.2f chip at the return, %.2f of it the "
              "emitter's move, back in %.0f ms; held %+.3f chip/s of the "
              "loop's own; the carrier's phase continuous to %.1e cycle "
              "over %zu coasting periods\n",
              w->name, c + 1, e_cut, car_hz, e_ret, -jump, back_s * 1e3, own,
              jump_cyc, coasted);
      DP_CHECK (coasted > 1000);
      DP_CHECK (jump_cyc < 1e-3);
      const double clock = w->f0 / fc * a.chip_rate;
      if (w->aided)
        DP_CHECK (own == 0.0);
      else
        DP_CHECK (fabs (own - clock) < fabs (own));
      DP_CHECK (fabs (e_ret + jump) < 0.5);
      DP_CHECK (!isnan (back_s));
      alive = !isnan (back_s);
    }
  free (x);
  free (z);
  free (out);
  dp_awgn_destroy (g);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
_test_what_a_hold_keeps (void)
{
  static const hold_row_t rows[] = {
    { "early", 0.25, 1, { 0.15, 0.0 }, 0.0, 1400.0 },
    { "early-", -0.25, 1, { 0.15, 0.0 }, 0.0, 1400.0 },
    { "second", 0.0, 1, { 2.0, 0.10 }, 0.25, 1400.0 },
    { "settled", 0.25, 1, { 2.0, 0.0 }, 0.0, 1400.0 },
    { "clock", 0.0, 0, { 2.0, 0.0 }, 0.0, 1400.0 },
    { "clock-", 0.0, 0, { 2.0, 0.0 }, 0.0, -1400.0 },
    { "soon", 0.0, 0, { 0.4, 0.0 }, 0.0, 1400.0 },
    { "soon-", 0.0, 0, { 0.4, 0.0 }, 0.0, -1400.0 },
  };
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    DP_REQUIRE (_hold_row (code, &rows[i]) == 0);
  return 0;
}

/* The receiver at the 415.1-B-1 point (Ccsds415Receiver) is
   dp_async_dsss_receiver_create() with dp_ccsds_415_rx()'s arguments, the
   one table of them: every argument is read back from the built object
   and equals the table's, at both carriers, with the release armed
   (dp_s415_rx_is_the_table), as is the receiver the tests build from the
   changed table, refine off (dp_s415_build()); and the table is the test's
   own typed expectation of it (dp_s415_table_is_expected). A state blob
   would not show it: pd, differential, the
   refine design margin and sequential flag, fade_hold_s, reacquire and
   doppler_rate are config no blob carries, so a view body passing pd 0.5
   or a hard 0.0 for fade_hold_s built a receiver whose blob was
   identical. Each refusal names its cause, and the carrier window's two
   edges are tested on both sides. And the point's R_env, a constant in
   the installed header, is the pass model's (dp_s415_r_env(), the
   derivation the harness keeps): a different constant is a fitted one. */
/* The view refuses with the sentence @p cause begins, NULL otherwise. */
static int
_refused_for (const uint8_t *code, size_t code_len, double fc, double fs,
              const char *cause)
{
  const char                     *why = NULL;
  dp_async_dsss_receiver_state_t *v = dp_async_dsss_receiver_create_ccsds415 (
      code, code_len, fc, fs, DP_CCSDS_415_SYM_TEST, true, &why);
  const int ok
      = v == NULL && why != NULL && strncmp (why, cause, strlen (cause)) == 0;
  if (!ok)
    printf ("  fc %.17g fs %g: %s\n", fc, fs, why ? why : "(built)");
  dp_async_dsss_receiver_destroy (v);
  return ok;
}

static int
_builds (const uint8_t *code, double fc, double fs)
{
  dp_async_dsss_receiver_state_t *v = dp_async_dsss_receiver_create_ccsds415 (
      code, DP_CCSDS_415_SF, fc, fs, DP_CCSDS_415_SYM_TEST, true, NULL);
  dp_async_dsss_receiver_destroy (v);
  return v != NULL;
}

static int
_test_the_ccsds415_view_is_the_point (void)
{
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  DP_CHECK (DP_CCSDS_415_R_ENV_HZ_S == dp_s415_r_env ());
  static const double fcs[] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  DP_CHECK (DP_CCSDS_415_FS == 11e6);
  for (size_t k = 0; k < 24; k++)
    {
      const size_t      f      = k % 2;
      const bool        refine = k / 2 % 2;
      const double      fs   = 1e6 * (double)(10 + k / 4 % 3); /* 10, 11, 12 */
      const double      sym  = k < 12 ? 3000.0 : 2000.0;
      const double      hold = refine ? DP_CCSDS_415_FADE_HOLD_S : 0.4;
      dp_ccsds_415_rx_t a;
      DP_REQUIRE ((refine ? dp_ccsds_415_rx (&a, DP_CCSDS_415_SF, fcs[f], fs,
                                             sym, true, NULL)
                          : dp_s415_table (&a, fcs[f], hold, false, fs, sym,
                                           true, NULL))
                  == 0);
      dp_s415_table_is_expected (&a, fcs[f], hold, refine, fs, sym);
      dp_async_dsss_receiver_state_t *v
          = refine ? dp_async_dsss_receiver_create_ccsds415 (
                         code, DP_CCSDS_415_SF, fcs[f], fs, sym, true, NULL)
                   : dp_s415_build (code, fcs[f], hold, false, fs, sym, true,
                                    dp_ccsds_415_frame_default (), NULL);
      DP_REQUIRE (v);
      dp_s415_rx_is_the_table (v, &a);
      dp_async_dsss_receiver_destroy (v);
    }
  /* With no hold time it never lets go, so there is nothing to search again
     after: dp_s415_table() turns reacquire off, which create() refuses with 0.
     Sabotage: reacquire left on -> nothing is built, red. */
  dp_async_dsss_receiver_state_t *v = dp_s415_build (
      code, DP_CCSDS_415_FC_LO, 0.0, true, DP_CCSDS_415_FS,
      DP_CCSDS_415_SYM_TEST, true, dp_ccsds_415_frame_default (), NULL);
  DP_REQUIRE (v != NULL);
  DP_CHECK (!v->reacquire && v->fade_hold_samples == 0);
  dp_async_dsss_receiver_destroy (v);
  /* The carrier window, each edge from both sides: inside builds, outside
     is refused with its own cause. The upper edge is the rate's: at 10 and
     at 12 MSa/s it is not the 11 MSa/s one, so an edge left at the default
     rate is red on one side at each. */
  const double lo = DP_CCSDS_415_RX_FC_MIN (DP_CCSDS_415_SYM_TEST);
  for (double fs = 10e6; fs < 12.5e6; fs += 1e6)
    {
      const double hi = DP_CCSDS_415_RX_FC_MAX (fs);
      DP_CHECK (_builds (code, lo * (1.0 + 1e-9), fs));
      DP_CHECK (
          _refused_for (code, DP_CCSDS_415_SF, lo * (1.0 - 1e-9), fs,
                        "carrier_freq_hz is below DP_CCSDS_415_RX_FC_MIN"));
      DP_CHECK (_builds (code, hi * (1.0 - 1e-9), fs));
      DP_CHECK (
          _refused_for (code, DP_CCSDS_415_SF, hi * (1.0 + 1e-9), fs,
                        "carrier_freq_hz is above DP_CCSDS_415_RX_FC_MAX"));
    }
  const double fs = DP_CCSDS_415_FS;
  DP_CHECK (_refused_for (code, DP_CCSDS_415_SF, NAN, fs,
                          "carrier_freq_hz must be finite"));
  DP_CHECK (_refused_for (code, 511, DP_CCSDS_415_FC_LO, fs,
                          "the code must be 1,023 chips"));
  /* The hold time is not the view's to give: the receiver refuses a bad
     one. */
  const char *why = NULL;
  DP_CHECK (dp_s415_build (code, DP_CCSDS_415_FC_LO, -1.0, true, fs,
                           DP_CCSDS_415_SYM_TEST, true,
                           dp_ccsds_415_frame_default (), &why)
                == NULL
            && why && strstr (why, "fade_hold_s is -1 s and must be from 0"));
  static const double bad_fs[] = { NAN, INFINITY, 0.0, -11e6 };
  for (size_t k = 0; k < sizeof bad_fs / sizeof bad_fs[0]; k++)
    DP_CHECK (_refused_for (code, DP_CCSDS_415_SF, DP_CCSDS_415_FC_LO,
                            bad_fs[k], "sample_rate must be finite and > 0"));
  return 0;
}

/* ── Where a strobe sits inside its symbol (doppler#3177) ──────────────────
 *
 * dp__async_dsss_receiver_get_strobes() says where each symbol's strobe sits
 * on the input clock: a value v of a call whose
 * first sample is n names input-sample time n + v. The scene knows where
 * every symbol was sent (dp_air_truth()'s tx_chips, through the channel's
 * dilation and delay), so at that time the true symbol phase is
 * p = frac(tx_chips / chips_per_symbol). A strobe that follows the symbols
 * reads the same p every symbol; its spread about the circular mean is the
 * probe's error plus the timing loop's jitter, and on a noiseless scene the
 * jitter is all but zero. The statistic is ml-implementer's stage-0 one
 * (#3177): locked symbols only, the circular mean, the rms of p less it
 * wrapped to [-0.5, 0.5). */

typedef struct
{
  double f0_hz;   /* carrier offset: the channel's dilation is f0 / fc */
  double sym_ppm; /* the emitter's symbol clock against the code's */
  double cn0;     /* emitter C/N0, dB-Hz; NAN: no noise */
  double settle_s, measure_s;
} sym_t_scene_t;

typedef struct
{
  size_t          n;         /* locked symbols scored */
  double          mean, rms; /* circular, symbols */
  double          se; /* the mean's standard error, symbols: 10 batch means */
  size_t          n_nan;  /* locked symbols the probe left NaN */
  size_t          n_syms; /* every symbol emitted while measuring */
  float _Complex *syms;
  dp_tlm_rec_t   *recs; /* every record of the run, in order */
  size_t          n_recs;
  double         *at; /* every strobe while measuring, an input time */
  size_t          n_at;
} sym_t_run_t;

static void
_sym_t_run_free (sym_t_run_t *r)
{
  free (r->syms);
  free (r->recs);
  free (r->at);
  memset (r, 0, sizeof *r);
}

static dp_async_dsss_receiver_state_t *
_sym_t_rx (const uint8_t *code, double chip, double fc)
{
  return dp_async_dsss_receiver_create (
      code, DP_CCSDS_415_SF, chip, DP_CCSDS_415_SYM_TEST, DP_CCSDS_415_FS, 2,
      41.0, 1e-3, 0.9, DP_CCSDS_415_SPAN_HZ, 4, 8, 0, 0.5, 4, 14.0, 64, 8,
      false, 100000, fc, 0.0, false, dp_ccsds_415_frame_default (), 0.0, true,
      -1, 0, 0.0);
}

/* What the receiver's rate converter really makes of @p n partials after a
   reset: the integer arithmetic of its 32-bit step, exact. n < 2^32 at a rate
   above 1/8, and less than 8 x 2^32 below. */
static uint64_t
_rc_outputs (const dp_RateConverter_state_t *rc, uint64_t n)
{
  const int last = rc->n_stages - 1;
  if (rc->stage_types[last] != DP_RC_STAGE_RESAMP)
    return n / (uint64_t)llround (1.0 / rc->rate);
  const dp_resamp_state_t *r = rc->stage_ptrs[last];
  n /= (uint64_t)llround (dp_resamp_get_rate (r) / rc->rate);
  if (r->phase_inc == 0) /* rate 1: the step, 2^32, is 0 in 32 bits */
    return n;
  return r->upsample ? ((n << 32) + r->phase_inc - 1u) / r->phase_inc
                     : (n * r->phase_inc) >> 32;
}

/* Turns a live blob into the one the same receiver saves hours later: every
   clock on by the same time, and the counts by a number of partials that is
   whole turns of the ring and, to 1 in 1,000, whole outputs of the converter.
   Returns the hours, or 0. */
static double
_sym_t_age (const dp_async_dsss_receiver_state_t *rx, uint8_t *blob)
{
  dp_async_dsss_receiver_extra_t e;
  uint8_t *const                 at = blob + sizeof (dp_state_hdr_t);
  memcpy (&e, at, sizeof e);
  const dp_RateConverter_state_t *rc = rx->rc;
  const dp_resamp_state_t        *r  = rc->stage_ptrs[0];
  if (rc->n_stages != 1 || rc->stage_types[0] != DP_RC_STAGE_RESAMP)
    return 0.0;
  const double rate = dp_resamp_get_actual_rate (r);
  uint64_t     more = 1u << 26;
  double       outs = 0.0;
  for (;; more += 1u << 16)
    {
      outs = (double)more * rate;
      if (fabs (outs - round (outs)) < 1e-3)
        break;
    }
  /* the ring: the places behind the extra struct, all near the last sample */
  size_t cap = 0;
  for (double t;; cap++)
    {
      memcpy (&t, at + sizeof e + cap * sizeof t, sizeof t);
      if (!(t > 0.0 && t <= (double)e.samples_in
            && t > 0.5 * (double)e.samples_in))
        break;
      t += (double)more;
      memcpy (at + sizeof e + cap * sizeof t, &t, sizeof t);
    }
  if (cap < 64 || (cap & (cap - 1)) || cap > (1u << 16) || e.place_n < cap)
    return 0.0;
  e.samples_in += more;
  e.place_wrap_t += (double)more;
  e.place_n += more;
  e.place_rc_out += (uint64_t)round (outs);
  memcpy (at, &e, sizeof e);
  return (double)more
         / (dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO) * (double)rx->segments
            / (double)DP_CCSDS_415_SF)
         / 3600.0;
}

/* One scene through one receiver, seeded at the truth as
   _at_truth() seeds it. `attach`: 0 never
   attached, 1 attached, 2 as 1 and handed over to a new receiver through a
   blob as the measurement opens, 3 as 2 with the blob aged by hours. With
   `keep` the symbols, the strobes and every record are kept for a comparison.
 */
static int
_sym_t_run (const sym_t_scene_t *sc, int attach, int keep, sym_t_run_t *r)
{
  memset (r, 0, sizeof *r);
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double fc = DP_CCSDS_415_FC_LO, chip = dp_ccsds_415_chip_rate (fc);
  /* on the edge: seeded at the truth, and long enough that the strobes
     pass every place in a symbol */
  dp_air_emitter_t e = dp_s415_emitter (code, fc, sc->f0_hz, 0.0,
                                        isnan (sc->cn0) ? 60.0 : sc->cn0,
                                        DP_S415_START_ON_EDGE, 41u);
  e.sym_rate *= 1.0 + sc->sym_ppm * 1e-6;
  const double cps  = e.chip_rate / e.sym_rate;
  const size_t push = 4096;
  dp_air_t     air;
  DP_REQUIRE (
      dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, sc->cn0, 4242u, push));
  dp_async_dsss_receiver_state_t *rx = _sym_t_rx (code, chip, fc);
  DP_REQUIRE (rx != NULL);
  dp_tlm_t *t = attach ? dp_tlm_create (1 << 16) : NULL;
  if (attach)
    DP_REQUIRE (
        t && dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  if (t)
    dp_tlm_every_event (t);
  float _Complex *x   = malloc (push * sizeof *x);
  float _Complex *out = malloc (push * sizeof *out);
  dp_tlm_rec_t   *got = malloc ((1u << 16) * sizeof *got);
  DP_REQUIRE (x && out && got);
  DP_REQUIRE (dp_air_next (&air, x, push));
  dp_tlm_set_now (t, 0);
  (void)dp_async_dsss_receiver_steps (rx, x, push, out, push);
  const dp_air_truth_t t0 = dp_air_truth (&air, 0, air.n_out);
  DP_REQUIRE (!isnan (t0.code_chips));
  DP_REQUIRE (dp_async_dsss_receiver_seed (
                  rx,
                  fmod (t0.code_chips - 0.5 * chip / DP_CCSDS_415_FS
                            + (double)DP_CCSDS_415_SF,
                        (double)DP_CCSDS_415_SF),
                  t0.car_hz, 41.0)
              == DP_OK);
  const int      id_lck      = t ? dp_tlm_probe_id (t, "rx.sym.locked") : -1;
  const uint64_t settle      = (uint64_t)(sc->settle_s * DP_CCSDS_415_FS);
  const uint64_t measure     = (uint64_t)(sc->measure_s * DP_CCSDS_415_FS);
  uint64_t       tracking_at = 0;
  double         sc_sum = 0.0, ss_sum = 0.0;
  double        *ps        = NULL;
  size_t         ps_cap    = 0;
  float          locked    = 0.0f;
  int            blob_done = 0;
  size_t         syms_cap = 0, recs_cap = 0, at_cap = 0;
  for (;;)
    {
      const uint64_t at = air.n_out;
      DP_REQUIRE (dp_air_next (&air, x, push));
      dp_tlm_set_now (t, at);
      if (attach >= 2 && !blob_done && tracking_at
          && at >= tracking_at + settle)
        {
          /* Once, ahead of the first measured call: a hand-off, into a
             receiver that has seen nothing. Restored into the one it came
             from, what the blob leaves out would still be there. */
          void *blob = malloc (dp_async_dsss_receiver_state_bytes (rx));
          DP_REQUIRE (blob);
          dp_async_dsss_receiver_get_state (rx, blob);
          dp_async_dsss_receiver_destroy (rx);
          rx = _sym_t_rx (code, chip, fc);
          DP_REQUIRE (rx != NULL);
          DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1)
                      == DP_OK);
          dp_tlm_every_event (t);
          if (attach == 3)
            {
              const double hours = _sym_t_age (rx, blob);
              printf ("  strobes: the state saved %.1f hours on\n", hours);
              DP_REQUIRE (hours > 1.0);
            }
          DP_REQUIRE (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK);
          free (blob);
          blob_done = 1;
        }
      const size_t n = dp_async_dsss_receiver_steps (rx, x, push, out, push);
      if (!tracking_at && rx->state == DP_ASYNC_DSSS_RX_TRACKING)
        tracking_at = at;
      const int measuring = tracking_at && at >= tracking_at + settle;
      if (measuring && keep && n)
        {
          if (r->n_syms + n > syms_cap)
            {
              syms_cap = 2 * (r->n_syms + n);
              r->syms  = realloc (r->syms, syms_cap * sizeof *r->syms);
              DP_REQUIRE (r->syms);
            }
          memcpy (r->syms + r->n_syms, out, n * sizeof *out);
        }
      if (measuring)
        r->n_syms += n;
      size_t ng = t ? dp_tlm_read (t, 1u << 16, got, 1u << 16) : 0;
      if (measuring && keep && ng)
        {
          if (r->n_recs + ng > recs_cap)
            {
              recs_cap = 2 * (r->n_recs + ng);
              r->recs  = realloc (r->recs, recs_cap * sizeof *r->recs);
              DP_REQUIRE (r->recs);
            }
          memcpy (r->recs + r->n_recs, got, ng * sizeof *got);
          r->n_recs += ng;
        }
      size_t        n_st   = 0;
      const double *strobe = dp__async_dsss_receiver_get_strobes (rx, &n_st);
      if (measuring && keep && n_st)
        {
          if (r->n_at + n_st > at_cap)
            {
              at_cap = 2 * (r->n_at + n_st);
              r->at  = realloc (r->at, at_cap * sizeof *r->at);
              DP_REQUIRE (r->at);
            }
          for (size_t q = 0; q < n_st; q++)
            r->at[r->n_at++] = (double)at + strobe[q];
        }
      /* The lock's records and the strobes are both one a symbol. */
      for (size_t j = 0, q = 0; measuring && j < ng; j++)
        {
          if ((int)got[j].probe != id_lck)
            continue;
          locked = got[j].value;
          DP_REQUIRE (q < n_st);
          const double T = (double)at + strobe[q++];
          if (locked < 0.5f)
            continue;
          if (!isfinite (T))
            {
              r->n_nan++;
              continue;
            }
          /* tx_chips at a fractional sample: the line between the two
             samples either side, which the closed form is to far under a
             chip. */
          const uint64_t k  = (uint64_t)floor (T);
          const double   c0 = dp_air_truth (&air, 0, k).tx_chips;
          const double   c1 = dp_air_truth (&air, 0, k + 1).tx_chips;
          const double   ph = (c0 + (T - (double)k) * (c1 - c0)) / cps;
          const double   p  = ph - floor (ph);
          if (r->n == ps_cap)
            {
              ps_cap = ps_cap ? 2 * ps_cap : 4096;
              ps     = realloc (ps, ps_cap * sizeof *ps);
              DP_REQUIRE (ps);
            }
          ps[r->n++] = p;
          sc_sum += cos (2.0 * M_PI * p);
          ss_sum += sin (2.0 * M_PI * p);
        }
      if (tracking_at && at >= tracking_at + settle + measure)
        break;
      DP_REQUIRE_MSG (air.n_out < (uint64_t)(4.0 * DP_CCSDS_415_FS) + settle
                                      + measure,
                      "the receiver tracks");
    }
  r->mean   = r->n ? atan2 (ss_sum, sc_sum) / (2.0 * M_PI) : NAN;
  double se = 0.0;
  for (size_t i = 0; i < r->n; i++)
    {
      double d = ps[i] - r->mean;
      d -= floor (d + 0.5);
      se += d * d;
    }
  r->rms = r->n ? sqrt (se / (double)r->n) : NAN;
  /* The mean's standard error from 10 batch means: the strobe's error is
     the timing loop's, correlated over its 1/bn ~ 200 symbols, so the
     symbols are not independent and sigma/sqrt(n) would flatter it. */
  enum
  {
    N_BATCH = 10
  };
  const size_t per = r->n / N_BATCH;
  double       bm[N_BATCH], bsum = 0.0, bss = 0.0;
  for (int b = 0; per && b < N_BATCH; b++)
    {
      double c = 0.0, sn = 0.0;
      for (size_t i = (size_t)b * per; i < (size_t)(b + 1) * per; i++)
        {
          c += cos (2.0 * M_PI * ps[i]);
          sn += sin (2.0 * M_PI * ps[i]);
        }
      double d = atan2 (sn, c) / (2.0 * M_PI) - r->mean;
      bm[b]    = d - floor (d + 0.5);
      bsum += bm[b];
    }
  for (int b = 0; per && b < N_BATCH; b++)
    bss += (bm[b] - bsum / N_BATCH) * (bm[b] - bsum / N_BATCH);
  r->se = per ? sqrt (bss / (N_BATCH - 1) / N_BATCH) : NAN;
  if (r->mean < 0.0)
    r->mean += 1.0;
  free (ps);
  free (x);
  free (out);
  free (got);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  return 0;
}

/* The strobes on the scenes they exist for, against the scene's own truth:
 *
 * - noiseless, the channel dilating the code by f0 / fc = +20 ppm (44 kHz
 *   at 2.2 GHz; the receiver seeded there and aided from it, as it runs):
 *   the strobe's time is on the truth to RMS_MAX symbol rms;
 * - the symbol clock +50 and +100 ppm against the code (stage 0d): the
 *   timing loop follows it, so the probe's times follow the truth's line,
 *   to the same rms;
 * - over those three, the mean is the I&D symbol's content, its centre,
 *   within MEAN_TOL. One scene's mean has a standard error near a sample,
 *   so they are read together, over 2.1 s each;
 * - 4 dB Es/N0, printed and not asserted: there the spread is the timing
 *   loop's own jitter (stage 0's Gardner at bn 0.005, about 0.04 symbol),
 *   the use the probe is built for.
 *
 * Sabotages, each red here: the demodulator's fraction dropped (its
 * strobe stamped at the sample it fired on) -> rms ~0.07; every partial
 * placed on the NOMINAL chip clock instead of between the code NCO's wraps
 * -> the +20 ppm scene drifts 220 samples a second off the truth; the
 * probe's value one input sample late, or early -> the mean moves past
 * MEAN_TOL. */
static int
_test_strobes_on_the_truth (void)
{
  enum
  {
    N_ROWS = 4
  };
  const double        rms_max  = 0.002;
  const double        mean_tol = 0.75; /* input samples */
  double              off = 0.0, var = 0.0;
  const sym_t_scene_t rows[N_ROWS] = {
    { 20e-6 * DP_CCSDS_415_FC_LO, 0.0, NAN, 1.0, 2.1 },
    { 20e-6 * DP_CCSDS_415_FC_LO, 50.0, NAN, 1.0, 2.1 },
    { 20e-6 * DP_CCSDS_415_FC_LO, 100.0, NAN, 1.0, 2.1 },
    { 20e-6 * DP_CCSDS_415_FC_LO, 0.0,
      4.0 + 10.0 * log10 (DP_CCSDS_415_SYM_TEST), 1.0, 0.7 },
  };
  const char *what[N_ROWS]
      = { "noiseless, code +20 ppm", "noiseless, symbol clock +50 ppm",
          "noiseless, symbol clock +100 ppm",
          "Es/N0 4 dB (printed, not asserted)" };
  for (int i = 0; i < N_ROWS; i++)
    {
      sym_t_run_t r;
      DP_REQUIRE (_sym_t_run (&rows[i], 1, 0, &r) == 0);
      const double spsym = DP_CCSDS_415_FS / DP_CCSDS_415_SYM_TEST;
      printf ("  strobe, %s: %zu locked symbols, mean %.5f (%+.2f samples, "
              "se %.2f), rms %.5f symbol (%zu NaN)\n",
              what[i], r.n, r.mean, (r.mean - 0.5) * spsym, r.se * spsym,
              r.rms, r.n_nan);
      if (i < 3)
        {
          DP_REQUIRE_MSG (r.n > 1000, "the scene gives a population");
          DP_CHECK_MSG (r.rms < rms_max, what[i]);
          /* Why 0.5. The demodulator's pulse is DP_MPSK_RX_PULSE_IANDD, which
             is DP_RC_PULSE_IANDD, so the I&D window's own delay (the matched
             terminal's bank_delay + 1) is inside
             dp_RateConverter_get_group_delay(): the tick less G is the
             window's CENTRE. An on-time strobe's window spans one symbol,
             so its content sits half a symbol past the symbol's start, and
             the truth's p reads 0.5. */
          off += (r.mean - 0.5) * spsym / 3.0;
          var += r.se * r.se * spsym * spsym / 9.0;
          DP_CHECK_MSG (r.n_nan == 0, "every locked symbol is placed");
        }
      _sym_t_run_free (&r);
    }
  printf ("  strobe, the three noiseless scenes: mean %+.2f samples, se %.2f, "
          "gate +-%.2f\n",
          off, sqrt (var), mean_tol);
  DP_CHECK_MSG (fabs (off) < mean_tol, "the strobe is at the symbol's centre");
  return 0;
}

/* The strobes are the stream's own. One noiseless scene, three receivers:
 * one with no telemetry, one with it, and one handed over to a new receiver
 * through a blob as the measurement opens. The symbols and their places are
 * byte-identical across all three, and every place is found.
 *
 * Then the blob's own checks, each forged alone: more partials than samples
 * fed, more rate-converter outputs than those partials make, a wrap past the
 * last sample, an infinite one. The control: no wrap seen yet, NaN, is taken.
 *
 * Sabotages, each red here: the partials placed only where telemetry is
 * attached; any of the counts, the wrap or the ring left out of get_state()
 * or set_state(); each check dropped. */
static int
_test_strobes_are_the_streams (void)
{
  const sym_t_scene_t sc = { 20e-6 * DP_CCSDS_415_FC_LO, 0.0, NAN, 0.1, 0.2 };
  const char         *what[3] = { "no telemetry", "telemetry", "handed over" };
  sym_t_run_t         r[3];
  for (int i = 0; i < 3; i++)
    {
      DP_REQUIRE (_sym_t_run (&sc, i, 1, &r[i]) == 0);
      size_t placed = 0;
      for (size_t k = 0; k < r[i].n_at; k++)
        placed += isfinite (r[i].at[k]) != 0;
      printf ("  strobes, %s: %zu symbols, %zu places, %zu found\n", what[i],
              r[i].n_syms, r[i].n_at, placed);
      DP_REQUIRE_MSG (r[i].n_syms > 100, "the scene emits symbols");
      DP_CHECK (r[i].n_at == r[i].n_syms && placed == r[i].n_at);
      DP_REQUIRE (r[i].n_syms == r[0].n_syms && r[i].n_at == r[0].n_at);
      DP_CHECK_MSG (
          memcmp (r[i].syms, r[0].syms, r[0].n_syms * sizeof *r[0].syms) == 0,
          what[i]);
      DP_CHECK_MSG (memcmp (r[i].at, r[0].at, r[0].n_at * sizeof *r[0].at)
                        == 0,
                    what[i]);
    }
  for (int i = 0; i < 3; i++)
    _sym_t_run_free (&r[i]);

  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  dp_async_dsss_receiver_state_t *rx = _sym_t_rx (
      code, dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO), DP_CCSDS_415_FC_LO);
  DP_REQUIRE (rx != NULL);
  const size_t hdr = sizeof (dp_state_hdr_t);
  const size_t off_n
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, place_n);
  const size_t off_rc
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, place_rc_out);
  const size_t off_t
      = hdr + offsetof (dp_async_dsss_receiver_extra_t, place_wrap_t);
  /* A new receiver has been fed nothing: 0 partials make 1 output at most. */
  const uint64_t one = 1, two = 2;
  const double   late = 1.0, inf = -INFINITY, early = -1.0;
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_n, &one, sizeof one);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_rc, &two, sizeof two);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_t, &late, sizeof late);
  DP_STATE_FORGE_TEST (
      dp_async_dsss_receiver, rx, DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
      DP_ASYNC_DSSS_RECEIVER_STATE_VERSION, off_t, &inf, sizeof inf);
  DP_STATE_ACCEPT_TEST (dp_async_dsss_receiver, rx, off_t, &early,
                        sizeof early);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* A lock may last. The rate converter does not run at quite the rate it was
 * asked for, and the counts since the hand-over show it:
 *
 * - every count the converter really gives is one set_state() takes back, at
 *   3,000 and 4,000 symbols a second and at two slow rates, where it decimates
 *   first: one so near a whole ratio that it gets no resampler, one with a
 *   residual above 1. A check against the asked rate refuses the first three;
 *   the last would take it more than a month. Four outputs more are refused;
 * - a receiver some hours into a lock places its symbols where the same one
 *   did at the start. Divided by the asked rate they are samples off.
 *
 * Sabotages, each red here: the asked rate in the check, and in the place. */
static int
_test_strobes_after_hours (void)
{
  static const float _Complex zero[4096];
  static float _Complex sink[8192 + 64];
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double lo = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO);
  const struct
  {
    double   chip, sym;
    uint64_t n;
    int      over; /* more than the asked rate allows by then */
  } row[] = {
    { lo, DP_CCSDS_415_SYM_TEST, 2916483072u, 1 },
    { dp_ccsds_415_chip_rate (2.803e9), 4000.0, 4294967295u, 1 },
    { lo, lo * 4.0 / 1023.0 / 8.0 / (8.0 * (1.0 + 5e-7)), 80000000u, 1 },
    { lo, lo * 4.0 / 1023.0 / 8.0 / 12.3, 4294967295u, 0 },
  };
  for (size_t i = 0; i < sizeof row / sizeof *row; i++)
    {
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          code, DP_CCSDS_415_SF, row[i].chip, row[i].sym, DP_CCSDS_415_FS, 2,
          41.0, 1e-3, 0.9, DP_CCSDS_415_SPAN_HZ, 4, 8, 0, 0.5, 4, 14.0, 64, 8,
          false, 100000, DP_CCSDS_415_FC_LO, 0.0, false, NULL, 0.0, true, -1,
          0, 0.0);
      DP_REQUIRE (rx != NULL);

      /* the arithmetic against the converter itself */
      dp_RateConverter_state_t *rc = dp_RateConverter_create (rx->rc->rate, 0);
      DP_REQUIRE (rc != NULL);
      uint64_t in = 0, made = 0;
      for (int k = 0; k < 256; k++, in += 4096)
        made += dp_RateConverter_execute (rc, zero, 4096, sink,
                                          sizeof sink / sizeof *sink);
      DP_CHECK_MSG (made == _rc_outputs (rx->rc, in),
                    "the converter's count is the one worked out");
      dp_RateConverter_destroy (rc);

      const uint64_t outs  = _rc_outputs (rx->rc, row[i].n);
      const double   asked = ceil (rx->rc->rate * (double)row[i].n) + 1.0;
      printf ("  strobes: %.0f sym/s, %d stage(s), rate %.6f: %.1f hours, "
              "%+.0f outputs on what the asked rate allows\n",
              row[i].sym, rx->rc->n_stages, rx->rc->rate,
              (double)row[i].n / (row[i].chip * 4.0 / 1023.0) / 3600.0,
              (double)outs - asked);
      if (i == 0)
        DP_CHECK_MSG (outs == 5568849439u,
                      "the count a converter gave, run that far");
      DP_CHECK_MSG (((double)outs > asked) == row[i].over,
                    "the failing case: a check at the asked rate refuses it");

      const size_t nb   = dp_async_dsss_receiver_state_bytes (rx);
      uint8_t     *blob = malloc (nb);
      DP_REQUIRE (blob != NULL);
      dp_async_dsss_receiver_get_state (rx, blob);
      dp_async_dsss_receiver_extra_t e;
      memcpy (&e, blob + sizeof (dp_state_hdr_t), sizeof e);
      e.samples_in   = row[i].n * 1000u;
      e.place_n      = row[i].n;
      e.place_rc_out = outs;
      memcpy (blob + sizeof (dp_state_hdr_t), &e, sizeof e);
      DP_CHECK_MSG (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK,
                    "a count the converter gives is taken");
      e.place_rc_out = outs + 4u;
      memcpy (blob + sizeof (dp_state_hdr_t), &e, sizeof e);
      DP_CHECK_MSG (dp_async_dsss_receiver_set_state (rx, blob)
                        == DP_ERR_INVALID,
                    "one it cannot give is refused");
      free (blob);
      dp_async_dsss_receiver_destroy (rx);
    }

  const sym_t_scene_t sc = { 20e-6 * DP_CCSDS_415_FC_LO, 0.0, NAN, 0.1, 0.2 };
  sym_t_run_t         r[2];
  for (int i = 0; i < 2; i++)
    DP_REQUIRE (_sym_t_run (&sc, 2 + i, 1, &r[i]) == 0);
  DP_REQUIRE (r[0].n_syms > 100 && r[1].n_syms == r[0].n_syms
              && r[1].n_at == r[0].n_at);
  DP_CHECK_MSG (memcmp (r[1].syms, r[0].syms, r[0].n_syms * sizeof *r[0].syms)
                    == 0,
                "the same symbols hours on");
  double worst  = 0.0;
  size_t placed = 0;
  for (size_t k = 0; k < r[0].n_at; k++)
    if (isfinite (r[0].at[k]) && isfinite (r[1].at[k]))
      {
        placed++;
        worst = fmax (worst, fabs (r[1].at[k] - r[0].at[k]));
      }
  DP_CHECK_MSG (placed == r[0].n_at, "every symbol has a place, in both");
  printf ("  strobes: hours on, places at most %.3f input samples apart\n",
          worst);
  /* 1 in 1,000 of an output is half a sample here */
  DP_CHECK_MSG (worst < 0.5, "and in the same places");
  for (int i = 0; i < 2; i++)
    _sym_t_run_free (&r[i]);
  return 0;
}

/* configure_reference() (v25): the 180 degree ambiguity is resolved from the
 * code-only window that opens every 415 frame. A stream is built as the
 * floor's: the 415 chips at the floor Es/N0 behind a silent lead-in, with
 * the first 275 symbols code-only (bit 0) and then a payload. The carrier's
 * start is set by negating the whole signal, which is the pi ambiguity the
 * receiver must resolve. The stream is run UNSEEDED through the 415 view
 * and scored raw, never as min(e, 1 - e): dp_dsss_sync_ber() cannot score
 * it, since its marker de-rotates the very inversion under test.
 *
 * `window` is configure_reference()'s argument (0 = off), `sign` is +1 or
 * -1 on the signal. Returns the raw BER, and reports the receiver's
 * detection (ref_known) and the polarity it applied (ref_pol). */
/* Raw BER of hard BPSK decisions against truth, at the lag where they
 * correlate most strongly in MAGNITUDE. The sign is not searched: an
 * inverted stream scores its raw error count, about 1 - BER. The shipped
 * dp_dsss_sync_ber() cannot score this: its marker resolves the absolute
 * constellation rotation and de-rotates by it, so it absorbs a pi
 * inversion and reads the same either way. */
static double
_ref_raw_ber (const float _Complex *syms, size_t n, const double *truth,
              size_t n_truth)
{
  const long span   = 40;
  long       best   = 0;
  double     best_m = -1.0;
  for (long L = -span; L <= span; L++)
    {
      double acc = 0.0;
      size_t cnt = 0;
      for (size_t j = 0; j < n; j++)
        {
          const long t = (long)j + L;
          if (t < 0 || (size_t)t >= n_truth)
            continue;
          acc += (crealf (syms[j]) >= 0.0f ? 1.0 : -1.0) * truth[t];
          cnt++;
        }
      const double m = cnt ? fabs (acc) / (double)cnt : 0.0;
      if (m > best_m)
        {
          best_m = m;
          best   = L;
        }
    }
  size_t err = 0, cnt = 0;
  for (size_t j = 0; j < n; j++)
    {
      const long t = (long)j + best;
      if (t < 0 || (size_t)t >= n_truth)
        continue;
      err += (crealf (syms[j]) >= 0.0f ? 1.0 : -1.0) != truth[t];
      cnt++;
    }
  return cnt ? (double)err / (double)cnt : NAN;
}

/* The 415 floor stream the reference tests share: the signal of `bits` at
 * `sign`, behind a silent lead-in of `*pre_out` samples, `*tot_out` samples
 * in all. The noise is seeded, so a run is repeatable. The caller frees it. */
static float _Complex *
_ref_signal (const uint8_t *code, const uint8_t *bits, size_t n_sym,
             double sign, uint32_t seed, size_t *pre_out, size_t *tot_out)
{
  const size_t sf = 1023, spc = 2;
  const double chip = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  const double cps  = chip / (double)DP_CCSDS_415_SYM_TEST;
  const double fs   = chip * (double)spc;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);

  size_t   n_chips = (size_t)((double)n_sym * cps) + 2 * sf;
  uint8_t *chips   = malloc (n_chips);
  dp_wfm_cont_dsss_chips (code, sf, bits, n_sym, cps, n_chips, chips);
  const size_t    pre = sf * spc * 5 + 3;
  const size_t    n   = n_chips * spc;
  const size_t    tot = pre + n;
  float _Complex *x   = calloc (tot, sizeof *x);
  dp_dsss_add_awgn (x, tot, fs, cn0, seed);
  for (size_t i = 0; i < n; i++)
    x[pre + i] += (float)(sign * (1.0 - 2.0 * (double)chips[i / spc]));
  free (chips);
  *pre_out = pre;
  *tot_out = tot;
  return x;
}

/* The receiver the reference tests run: the floor test's construction, a
 * 100 Hz search span, unseeded so the search finds the carrier. */
static dp_async_dsss_receiver_state_t *
_ref_rx_make (const uint8_t *code)
{
  const size_t sf = 1023, spc = 2;
  const double chip = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  const double fs   = chip * (double)spc;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  return dp_async_dsss_receiver_create (
      code, sf, chip, DP_CCSDS_415_SYM_TEST, fs, 2, cn0, 1e-3, 0.9, 100.0, 4,
      8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0,
      true, -1, 0, 0.0);
}

/* Feed x[from..to) one frame-sized chunk at a time (the last one shorter),
 * appending the outputs to `out`. The chunk edges sit at from + k * step, so
 * a split taken at an edge feeds the same chunks as an unsplit run. */
static size_t
_ref_feed (dp_async_dsss_receiver_state_t *rx, const float _Complex *x,
           size_t from, size_t to, float _Complex *out, size_t cap)
{
  const size_t step = 1023 * 2;
  size_t       n    = 0;
  for (size_t pos = from; pos < to; pos += step)
    {
      const size_t take = pos + step <= to ? step : to - pos;
      n += dp_async_dsss_receiver_steps (rx, x + pos, take, out + n, cap - n);
    }
  return n;
}

static double
_ref_run (const uint8_t *code, const uint8_t *bits, size_t n_sym, double sign,
          size_t window, uint32_t seed, int *known, int *pol, size_t *declared)
{
  const size_t    sf = 1023, spc = 2;
  const double    chip = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  const double    cps  = chip / (double)DP_CCSDS_415_SYM_TEST;
  size_t          pre = 0, tot = 0;
  float _Complex *x = _ref_signal (code, bits, n_sym, sign, seed, &pre, &tot);
  dp_async_dsss_receiver_state_t *rx = _ref_rx_make (code);
  DP_REQUIRE (rx != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx, window)
              == DP_OK);
  /* Before any symbol: the window reads back, and nothing is found yet. */
  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == window);
  DP_CHECK (dp_async_dsss_receiver_get_polarity_known (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_get_polarity (rx) == 1);

  /* The receiver emits from its lock on, which lands inside the first
     frame's window; the window it can use is the next frame's. So the score
     starts at the output where the window was found, and the truth is the
     floor test's: output j is truth symbol base + j, base from the first
     output's sample (the record's own timing). */
  float _Complex *syms  = malloc (tot * sizeof *syms);
  size_t          n_out = 0, k_det = 0, first_pos = 0;
  int             seen = 0;
  for (size_t pos = 0; pos < tot; pos += sf * spc)
    {
      const size_t take = pos + sf * spc <= tot ? sf * spc : tot - pos;
      const size_t k    = dp_async_dsss_receiver_steps (
          rx, x + pos, take, syms + n_out, tot - n_out);
      if (k && !seen)
        {
          seen      = 1;
          first_pos = pos + take;
        }
      n_out += k;
      if (!k_det && dp_async_dsss_receiver_get_polarity_known (rx))
        k_det = n_out;
    }
  const size_t base = first_pos > pre
                          ? (size_t)((double)(first_pos - pre) / (cps * spc))
                          : 0;
  double      *dsym = malloc (n_sym * sizeof *dsym);
  for (size_t i = 0; i < n_sym; i++)
    dsym[i] = 1.0 - 2.0 * (double)bits[i]; /* the library's 1 - 2b */
  double ber = NAN;
  if (k_det && k_det < n_out && base + k_det < n_sym)
    ber = _ref_raw_ber (syms + k_det, n_out - k_det, dsym + base + k_det,
                        n_sym - base - k_det);

  /* Read through the getters: the stream's end, so a window found in
     frame 1 that frame 2's window re-sets reads as the last detection. */
  *known = dp_async_dsss_receiver_get_polarity_known (rx);
  *pol   = dp_async_dsss_receiver_get_polarity (rx);
  dp_async_dsss_receiver_destroy (rx);
  /* Where it was declared: a call is one code period, so at most one symbol,
     and the one that declared is output k_det - 1. */
  *declared = k_det ? base + k_det - 1 : SIZE_MAX;
  free (dsym);
  free (syms);
  free (x);
  return ber;
}

static int
_test_reference_resolves_the_inverted_start (void)
{
  /* Three frames: each opens with its code-only window (bit 0) and then a
     payload. The receiver locks in frame 1 and can use frame 2's window. */
  const size_t sf = 1023, n_code = DP_CCSDS_415_CODE_ONLY_SYM, n_pay = 2000,
               frame = n_code + n_pay, n_frames = 3, n_sym = frame * n_frames;
  uint8_t     *code = malloc (sf);
  dp_dsss_gold_1023 (code);

  uint8_t *bits = malloc (n_sym);
  uint8_t *pay  = malloc (n_sym);
  uint32_t st   = 0x9e3779b9u;
  for (size_t i = 0; i < n_sym; i++)
    pay[i] = (uint8_t)(dp_xs32 (&st) & 1u);
  for (size_t i = 0; i < n_sym; i++)
    bits[i] = i % frame < n_code ? 0 : pay[i]; /* the code alone, then data */

  /* The emitter's side (dp_air): its code-only symbols are 0, and its first
     payload bit is the symbol after the window. The receiver is pinned to
     the emitter, not to the bits this test builds. */
  {
    const double cn0
        = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
    /* on the edge: only the frame's layout is read, nothing is received */
    dp_air_emitter_t e = dp_s415_emitter (code, DP_CCSDS_415_FC_HI, 0.0, 0.0,
                                          cn0, DP_S415_START_ON_EDGE, 41u);
    e.bits             = pay;
    e.n_bits           = n_pay;
    dp_air_t air;
    DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, cn0, 4242u, 4096));
    for (size_t i = 0; i < n_code; i++)
      DP_CHECK (dp_air_symbol_bit (&air, 0, (long)i) == 0);
    DP_CHECK (dp_air_symbol_bit (&air, 0, (long)n_code) == (int)pay[0]);
    dp_air_free (&air);
  }

  /* Declared on data, the sign would be a guess: so each is declared by a
     symbol of a window. Sabotage: adr_ref_detect() with neither its
     transition count nor its sign fraction -> declared among the data. With
     one of the two left it stays green: each refuses random data by itself.

     A start-and-seed sweep. The carrier's lock point, 0 or pi, is set by the
     noise, so no fixed seed is a reliable inverted start: the sweep must
     SEE both polarities before the flip is credited. Every run must
     resolve (raw BER under 5%, delivered sign correct) and every run must
     find its window. The sabotages are caught here: a never-flip leaves the
     inverted runs scoring about 0.98, an always-flip the upright ones. */
  int    n_pos = 0, n_neg = 0;
  size_t first = SIZE_MAX, last = 0;
  for (uint32_t seed = 0x51ced00du; seed < 0x51ced00du + 4u; seed++)
    for (int s = 0; s < 2; s++)
      {
        const double sign  = s ? -1.0 : 1.0;
        int          known = 0, pol = 0;
        size_t       at = 0;
        const double ber
            = _ref_run (code, bits, n_sym, sign, DP_CCSDS_415_CODE_ONLY_SYM,
                        seed, &known, &pol, &at);
        DP_CHECK (known == 1);
        DP_CHECK_MSG (at % frame < n_code,
                      "the sign is declared inside a code-only window");
        first = at % frame < first ? at % frame : first;
        last  = at % frame > last ? at % frame : last;
        DP_CHECK (ber < 0.05);
        if (pol < 0)
          n_neg++;
        else
          n_pos++;
      }
  printf (
      "  code-only reference sweep: %d runs with an upright lock, %d "
      "inverted; every run resolved, at symbols %zu to %zu of a %zu-symbol "
      "window\n",
      n_pos, n_neg, first, last, n_code);
  DP_CHECK (n_pos > 0 && n_neg > 0); /* both polarities exercised */

  /* A stream with no code-only window never detects one, so it never
     flips: random data over the same receiver. */
  for (size_t i = 0; i < n_sym; i++)
    bits[i] = (uint8_t)(dp_xs32 (&st) & 1u);
  int    k_none = 0, p_none = 0;
  size_t at_none = 0;
  (void)_ref_run (code, bits, n_sym, -1.0, DP_CCSDS_415_CODE_ONLY_SYM,
                  0x51ced00du, &k_none, &p_none, &at_none);
  DP_CHECK (k_none == 0 && p_none == 1);

  free (pay);
  free (bits);
  free (code);
  return 0;
}

/* The reference's readback (the three getters over configure_reference()'s
 * state). The window reads back what was taken, a refused window changes
 * nothing, and 0 turns it off. The contract the header states: a window is
 * refused when no transition count meets the target at its span, every
 * window of 43 or more is taken, and 1 is refused. Below 43 nothing is
 * promised, so the pin takes one small refused window and no more. */
static int
_test_reference_readback (void)
{
  const size_t sf   = 1023;
  uint8_t     *code = malloc (sf);
  dp_dsss_gold_1023 (code);
  const double chip = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  const double fs   = chip * 2.0;
  const double cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, sf, chip, DP_CCSDS_415_SYM_TEST, fs, 2, cn0, 1e-3, 0.9, 100.0, 4,
      8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0, false, NULL, 0.0,
      true, -1, 0, 0.0);
  DP_REQUIRE (rx != NULL);

  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, 275) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == 275);
  DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, 1)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == 275);
  DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, 0) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_get_polarity_known (rx) == 0);
  DP_CHECK (dp_async_dsss_receiver_get_polarity (rx) == 1);

  /* The contract: 1 and one small window are refused, and every window of
     43 or more is taken (43 to 126 each, then one above the span cap). */
  DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, 2)
            == DP_ERR_INVALID);
  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == 0);
  for (size_t w = 43; w <= 126; w++)
    {
      DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, w) == DP_OK);
      DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == w);
    }
  DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, 275) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_window_len (rx) == 275);

  dp_async_dsss_receiver_destroy (rx);
  free (code);
  return 0;
}

/* The pi flip survives a split: the state blob carries the polarity. A run
 * whose window has flipped its outputs is cut at a chunk edge, the blob is
 * restored into a fresh receiver, and the rest must match the unsplit run
 * bit for bit, with the polarity read back as -1. A blob that does not carry
 * ref_pol restores +1, and the outputs after the cut no longer match. */
static int
_test_reference_pi_flip_survives_a_split (void)
{
  const size_t sf = 1023, step = 1023 * 2, n_code = DP_CCSDS_415_CODE_ONLY_SYM,
               n_pay = 2000, frame = n_code + n_pay, n_frames = 3,
               n_sym  = frame * n_frames;
  const size_t window = DP_CCSDS_415_CODE_ONLY_SYM;
  uint8_t     *code   = malloc (sf);
  dp_dsss_gold_1023 (code);
  uint8_t *bits = malloc (n_sym);
  uint8_t *pay  = malloc (n_sym);
  uint32_t st   = 0x9e3779b9u;
  for (size_t i = 0; i < n_sym; i++)
    pay[i] = (uint8_t)(dp_xs32 (&st) & 1u);
  for (size_t i = 0; i < n_sym; i++)
    bits[i] = i % frame < n_code ? 0 : pay[i];

  /* The unsplit run, chunk by chunk, looking for the first seed whose
     window flips the outputs before the stream ends. */
  size_t          pre = 0, tot = 0, split_pos = 0, n_split = 0, n_a = 0;
  float _Complex *x     = NULL;
  float _Complex *out_a = NULL;
  for (uint32_t seed = 0x51ced00du; seed < 0x51ced00du + 4u && !split_pos;
       seed++)
    for (int s = 0; s < 2 && !split_pos; s++)
      {
        free (x);
        free (out_a);
        x = _ref_signal (code, bits, n_sym, s ? -1.0 : 1.0, seed, &pre, &tot);
        out_a                              = malloc (tot * sizeof *out_a);
        dp_async_dsss_receiver_state_t *rx = _ref_rx_make (code);
        DP_REQUIRE (rx != NULL);
        DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx, window)
                    == DP_OK);
        n_a = 0;
        for (size_t pos = 0; pos < tot; pos += step)
          {
            const size_t take = pos + step <= tot ? step : tot - pos;
            n_a += _ref_feed (rx, x, pos, pos + take, out_a + n_a, tot - n_a);
            /* The first chunk edge, short of the end, at which the window
               has flipped: the unsplit run continues past it to the end. */
            if (!split_pos && pos + take < tot
                && dp_async_dsss_receiver_get_polarity_known (rx)
                && dp_async_dsss_receiver_get_polarity (rx) < 0)
              {
                split_pos = pos + take;
                n_split   = n_a;
              }
          }
        dp_async_dsss_receiver_destroy (rx);
      }
  DP_REQUIRE (split_pos != 0); /* some run flips before its last chunk */

  /* The first half, and its blob. */
  dp_async_dsss_receiver_state_t *rx_b = _ref_rx_make (code);
  DP_REQUIRE (rx_b != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx_b, window)
              == DP_OK);
  float _Complex *out_b = malloc (tot * sizeof *out_b);
  const size_t    n_b   = _ref_feed (rx_b, x, 0, split_pos, out_b, tot);
  DP_CHECK (n_b == n_split);
  DP_CHECK (memcmp (out_b, out_a, n_b * sizeof *out_b) == 0);
  const size_t blob_n = dp_async_dsss_receiver_state_bytes (rx_b);
  void        *blob   = malloc (blob_n);
  dp_async_dsss_receiver_get_state (rx_b, blob);
  dp_async_dsss_receiver_destroy (rx_b);

  /* The second half, in a fresh receiver built the same way. */
  dp_async_dsss_receiver_state_t *rx_c = _ref_rx_make (code);
  DP_REQUIRE (rx_c != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx_c, window)
              == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx_c, blob) == DP_OK);
  DP_CHECK (dp_async_dsss_receiver_get_polarity_known (rx_c) == 1);
  DP_CHECK (dp_async_dsss_receiver_get_polarity (rx_c) == -1);
  float _Complex *out_c = malloc (tot * sizeof *out_c);
  const size_t    n_c   = _ref_feed (rx_c, x, split_pos, tot, out_c, tot);
  DP_CHECK (n_b + n_c == n_a);
  DP_CHECK (memcmp (out_c, out_a + n_split, n_c * sizeof *out_c) == 0);

  dp_async_dsss_receiver_destroy (rx_c);
  free (out_c);
  free (out_b);
  free (blob);
  free (out_a);
  free (x);
  free (pay);
  free (bits);
  free (code);
  return 0;
}

/* The bound the header states: a run of identical decisions at least span
 * long is taken for a window. A payload of all ones has no window in it, and
 * a receiver that holds a window takes it for one: its outputs are flipped
 * from the detection on, so nearly every output after it reads +1, whichever
 * way the carrier locked (all ones is bit 1, which reads -1 under 1 - 2b).
 * A caller that configured no window is not flipped, and there the outputs
 * keep their raw sign. The seed is one whose raw outputs read negative, so a
 * flip is visible: unflipped they would read mostly negative. */
static int
_test_reference_run_of_ones_is_taken_for_a_window (void)
{
  const size_t sf = 1023, step = 1023 * 2, n_sym = 3000;
  uint8_t     *code = malloc (sf);
  dp_dsss_gold_1023 (code);
  uint8_t *ones = malloc (n_sym);
  memset (ones, 1, n_sym);

  float _Complex *out = NULL;
  size_t          pre = 0, tot = 0;
  uint32_t        seed = 0x51ced00du;
  double          sgn  = 1.0; /* the carrier sign the seed's outputs read by */
  int             raw_neg = 0;
  for (uint32_t sd = 0x51ced00du; sd < 0x51ced00du + 4u && !raw_neg; sd++)
    for (int sp = 0; sp < 2 && !raw_neg; sp++)
      {
        seed = sd;
        sgn  = sp ? -1.0 : 1.0;
        free (out);
        float _Complex *x
            = _ref_signal (code, ones, n_sym, sgn, sd, &pre, &tot);
        out                                = malloc (tot * sizeof *out);
        dp_async_dsss_receiver_state_t *rx = _ref_rx_make (code);
        DP_REQUIRE (rx != NULL);
        const size_t n   = _ref_feed (rx, x, 0, tot, out, tot);
        size_t       neg = 0;
        for (size_t k = 0; k < n; k++)
          neg += crealf (out[k]) < 0.0f;
        raw_neg = n > 0 && neg * 10 >= n * 9; /* raw outputs mostly negative */
        dp_async_dsss_receiver_destroy (rx);
        free (x);
      }
  DP_REQUIRE (raw_neg);

  for (int on = 0; on < 2; on++)
    {
      float _Complex *x
          = _ref_signal (code, ones, n_sym, sgn, seed, &pre, &tot);
      dp_async_dsss_receiver_state_t *rx = _ref_rx_make (code);
      DP_REQUIRE (rx != NULL);
      if (on)
        DP_REQUIRE (dp_async_dsss_receiver_configure_reference (
                        rx, DP_CCSDS_415_CODE_ONLY_SYM)
                    == DP_OK);
      free (out);
      out          = malloc (tot * sizeof *out);
      size_t n_all = 0, k_det = 0;
      for (size_t pos = 0; pos < tot; pos += step)
        {
          const size_t take = pos + step <= tot ? step : tot - pos;
          n_all
              += _ref_feed (rx, x, pos, pos + take, out + n_all, tot - n_all);
          if (!k_det && dp_async_dsss_receiver_get_polarity_known (rx))
            k_det = n_all;
        }
      if (on)
        {
          size_t pos_after = 0;
          DP_CHECK (k_det > 0 && k_det < n_all);
          for (size_t k = k_det; k < n_all; k++)
            pos_after += crealf (out[k]) > 0.0f;
          DP_CHECK (n_all > k_det && pos_after * 10 >= (n_all - k_det) * 9);
        }
      else
        {
          DP_CHECK (dp_async_dsss_receiver_get_polarity_known (rx) == 0);
          DP_CHECK (dp_async_dsss_receiver_get_polarity (rx) == 1);
        }
      dp_async_dsss_receiver_destroy (rx);
      free (x);
    }

  free (out);
  free (ones);
  free (code);
  return 0;
}

/* A second detection re-sets the sign with the flag held. The stream is a
 * window, then 400 ones (a run the detector takes for a window, so it sets
 * the polarity to the sign of the ones), then a true window of zeros that
 * sets it back. The first window is long, since the ring takes only what
 * comes after the symbol lock. polarity_known must stay 1 from the first
 * detection to the end, and polarity must change sign while it does. */
static int
_test_reference_second_detection_resets_the_sign (void)
{
  const size_t sf = 1023, step = 1023 * 2, first = 1100, window = 275,
               n_ones = 400, n_tail = 300,
               n_sym = first + n_ones + window + n_tail;
  uint8_t     *code  = malloc (sf);
  dp_dsss_gold_1023 (code);
  uint8_t *bits = malloc (n_sym);
  uint32_t st   = 0x9e3779b9u;
  for (size_t i = 0; i < n_sym; i++)
    {
      if (i < first || (i >= first + n_ones && i < first + n_ones + window))
        bits[i] = 0;
      else if (i < first + n_ones)
        bits[i] = 1;
      else
        bits[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    }

  int flip_held = 0;
  for (uint32_t seed = 0x51ced00du; seed < 0x51ced00du + 4u && !flip_held;
       seed++)
    for (int s = 0; s < 2 && !flip_held; s++)
      {
        size_t          pre = 0, tot = 0;
        float _Complex *x = _ref_signal (code, bits, n_sym, s ? -1.0 : 1.0,
                                         seed, &pre, &tot);
        dp_async_dsss_receiver_state_t *rx = _ref_rx_make (code);
        DP_REQUIRE (rx != NULL);
        DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx, window)
                    == DP_OK);
        float _Complex *out       = malloc (tot * sizeof *out);
        size_t          n         = 0;
        int             was_known = 0, lost_flag = 0;
        int             last_pol = 0;
        for (size_t pos = 0; pos < tot; pos += step)
          {
            const size_t take = pos + step <= tot ? step : tot - pos;
            n += _ref_feed (rx, x, pos, pos + take, out + n, tot - n);
            const int known = dp_async_dsss_receiver_get_polarity_known (rx);
            const int pol   = dp_async_dsss_receiver_get_polarity (rx);
            if (was_known && !known)
              lost_flag = 1;
            if (known && was_known && pol != last_pol)
              flip_held = 1;
            if (known)
              {
                was_known = 1;
                last_pol  = pol;
              }
          }
        DP_CHECK (!lost_flag);
        dp_async_dsss_receiver_destroy (rx);
        free (out);
        free (x);
      }
  DP_REQUIRE (flip_held); /* some seed re-sets the sign with the flag held */

  free (bits);
  free (code);
  return 0;
}

/* A lost carrier can come back half a turn off, so a loss takes the sign down
 * and a window that began after the symbol flag rose brings it back
 * (dp_async_dsss_receiver_get_polarity_known()). The scene is one signal,
 * code only, so that a window is always there to be read: inverted, then cut
 * for `cut` symbols, then upright, on the same noise throughout. Held at
 * every code period:
 *
 * - the sign is known only while the symbol flag is up, and not before
 *   REF_SPAN outputs have come since it rose, the first lock's included;
 * - it stays known while that flag does;
 * - what comes out is the last sign times what a receiver without the
 *   reference gives, to the bit, in a loss too, and that receiver's lock is
 *   the same and its sign never known;
 * - after the return, no run of symbols is inverted once the sign is known,
 *   and some are before it (or the case shows nothing);
 * - with the input cut another way the outputs are the same;
 * - ".polarity_known" says, once a code period, whether the sign was known as
 *   that period began, on its first sample, and 0 after a reset().
 *
 * Sabotage: no record at the reset's change of state -> red; the probe read
 * from another flag, or after the period -> red; the sign left up in a loss ->
 * red; the ring kept through one, so that a window begins before the flag ->
 * red; the flip held off while the sign is unknown -> red; the signs applied
 * once a call -> red. */
static int
_test_reference_a_loss_takes_the_sign_down (void)
{
  const size_t sf = 1023, step = sf * 2, before = 1100, after = 1100;
  const size_t cuts[] = { 150, 400 }; /* symbols: 50 and 133 ms */
  uint8_t     *code   = malloc (sf);
  dp_dsss_gold_1023 (code);
  for (size_t c = 0; c < sizeof cuts / sizeof cuts[0]; c++)
    {
      const size_t    n_sym = before + cuts[c] + after;
      uint8_t        *bits  = calloc (n_sym, 1);
      size_t          pre = 0, tot = 0;
      float _Complex *x
          = _ref_signal (code, bits, n_sym, -1.0, 0x10c4u, &pre, &tot);
      float _Complex *quiet
          = _ref_signal (code, bits, n_sym, 0.0, 0x10c4u, &pre, &tot);
      float _Complex *up
          = _ref_signal (code, bits, n_sym, 1.0, 0x10c4u, &pre, &tot);
      const double sps = (double)(tot - pre) / (double)n_sym;
      const size_t off = pre + (size_t)((double)before * sps);
      const size_t on  = off + (size_t)((double)cuts[c] * sps);
      memcpy (x + off, quiet + off, (on - off) * sizeof *x);
      memcpy (x + on, up + on, (tot - on) * sizeof *x);
      free (quiet);
      free (up);

      /* 0: with the reference; 1: without; 2: with, cut another way. */
      dp_async_dsss_receiver_state_t *rx[3];
      float _Complex                 *out[3];
      size_t                          n[3] = { 0, 0, 0 };
      const size_t                    cap  = 2 * n_sym;
      for (int r = 0; r < 3; r++)
        {
          rx[r]  = _ref_rx_make (code);
          out[r] = malloc (cap * sizeof *out[r]);
          DP_REQUIRE (rx[r] != NULL && out[r] != NULL);
          if (r != 1)
            DP_REQUIRE (dp_async_dsss_receiver_configure_reference (
                            rx[r], DP_CCSDS_415_CODE_ONLY_SYM)
                        == DP_OK);
        }
      dp_tlm_t *tlm = dp_tlm_create (1u << 12);
      DP_REQUIRE (tlm != NULL);
      DP_REQUIRE (
          dp_async_dsss_receiver_set_telemetry (rx[0], tlm, "rx", UINT32_MAX)
          == DP_OK);
      DP_REQUIRE (dp_tlm_set_decim (tlm, "rx.polarity_known", 1) == DP_OK);
      const int id_known = dp_tlm_probe_id (tlm, "rx.polarity_known");
      size_t    reports = 0, unlike = 0;
      size_t    since = 0, unheld = 0, early = 0, dropped = 0, apart = 0,
                back_at = 0, losses = 0;
      int       was = 0, was_sym = 0, sign = 1;
      for (size_t pos = 0; pos < tot; pos += step)
        {
          const size_t take = pos + step <= tot ? step : tot - pos;
          const size_t n0   = n[0];
          /* A call that began tracking runs one period, from what is carried;
             the hand-over's own catches up on several. */
          const int      ran    = dp_async_dsss_receiver_get_tracking (rx[0]);
          const uint64_t begins = rx[0]->samples_in - rx[0]->car_carry_len;
          dp_tlm_set_now (tlm, pos);
          for (int r = 0; r < 2; r++)
            n[r] += dp_async_dsss_receiver_steps (rx[r], x + pos, take,
                                                  out[r] + n[r], cap - n[r]);
          dp_tlm_rec_t rec[256];
          for (size_t k = 0, m = dp_tlm_read (tlm, 0, rec, 256); k < m; k++)
            if (ran && rec[k].probe == id_known)
              {
                reports++;
                unlike += rec[k].n != begins || rec[k].value != (float)was;
              }
          const int sym = dp_async_dsss_receiver_get_symbol_locked (rx[0]);
          const int now = dp_async_dsss_receiver_get_polarity_known (rx[0]);
          const int pol = dp_async_dsss_receiver_get_polarity (rx[0]);
          since         = sym && was_sym ? since + n[0] - n0 : 0;
          unheld += now && !sym;
          early += now && !was && since < rx[0]->ref_span;
          dropped += was && !now && sym && was_sym;
          losses += was && !now;
          if (now && !was && pos > on)
            back_at = n[0];
          apart += n[0] != n[1];
          apart += dp_async_dsss_receiver_get_locked (rx[0])
                   != dp_async_dsss_receiver_get_locked (rx[1]);
          apart += dp_async_dsss_receiver_get_polarity_known (rx[1]) != 0;
          apart += dp_async_dsss_receiver_get_polarity (rx[1]) != 1;
          /* A sign that changes does so inside the call. */
          for (size_t k = n0; k < n[0] && n[0] == n[1]; k++)
            {
              if (sign != pol
                  && crealf (out[0][k]) != sign * crealf (out[1][k]))
                sign = pol;
              apart += out[0][k] != (float)sign * out[1][k];
            }
          apart += sign != pol;
          was     = now;
          was_sym = sym;
        }
      printf ("  a loss of %zu symbols: the sign down %zu times, back at "
              "output %zu of %zu\n",
              cuts[c], losses, back_at, n[0]);
      DP_CHECK_MSG (unheld == 0, "never known with the symbol flag down");
      DP_CHECK_MSG (early == 0, "known from a window wholly after the flag");
      DP_CHECK_MSG (dropped == 0, "and for as long as the flag is up");
      DP_CHECK_MSG (losses > 0, "the loss took the sign down");
      DP_CHECK_MSG (reports > tot / step / 2 && unlike == 0,
                    "the probe says so, on each period's first sample");
      DP_CHECK (dp_tlm_dropped (tlm) == 0);
      DP_CHECK_MSG (apart == 0, "nothing but the last sign was applied");
      DP_REQUIRE (back_at > 200 && back_at + 200 < n[0]);
      size_t inv_before = 0, inv_after = 0;
      for (size_t k = 0; k < 100; k++)
        inv_before += crealf (out[0][back_at - 150 + k]) < 0.0f;
      for (size_t k = back_at; k < n[0]; k++)
        inv_after += crealf (out[0][k]) < 0.0f;
      DP_CHECK_MSG (inv_before > 90, "it came back half a turn off");
      DP_CHECK_MSG (inv_after * 20 < n[0] - back_at,
                    "and is upright once the sign is known");
      DP_CHECK (dp_async_dsss_receiver_get_polarity_known (rx[0]) == 1);
      dp_async_dsss_receiver_reset (rx[0]);
      dp_tlm_set_now (tlm, tot);
      float _Complex none[1];
      (void)dp_async_dsss_receiver_steps (rx[0], x, step, none, 0);
      dp_tlm_rec_t rec[256];
      size_t       ends = 0, others = 0;
      for (size_t k = 0, m = dp_tlm_read (tlm, 0, rec, 256); k < m; k++)
        if (rec[k].probe == id_known)
          {
            const int end = rec[k].n == tot && rec[k].value == 0.0f;
            ends += end;
            others += !end;
          }
      DP_CHECK_MSG (ends == 1 && others == 0, "a reset takes the probe down");

      for (size_t pos = 0, k = 0; pos < tot; k++)
        {
          const size_t want = 1 + (k * 2654435761u) % (5 * step);
          const size_t take = pos + want <= tot ? want : tot - pos;
          n[2] += dp_async_dsss_receiver_steps (rx[2], x + pos, take,
                                                out[2] + n[2], cap - n[2]);
          pos += take;
        }
      DP_CHECK_MSG (n[2] == n[0]
                        && memcmp (out[2], out[0], n[0] * sizeof *out[0]) == 0,
                    "the same symbols however the input is cut");
      for (int r = 0; r < 3; r++)
        {
          dp_async_dsss_receiver_destroy (rx[r]);
          free (out[r]);
        }
      dp_tlm_destroy (tlm);
      free (x);
      free (bits);
    }
  free (code);
  return 0;
}

/* ".despread.i/.q" and ".cn0" show what is done to a signal. The
 * 415.1-B-1 one at its high band edge, at 10 dB Es/N0; its carrier jumps a
 * quarter turn, it drops 6 dB, and it goes.
 *
 * - Each code period gives the refine's sums, the last on the sample its
 *   ".epoch.n" is on. Until the jump the signal is on I, and the first sums
 *   wholly after it are on Q, whatever the data's signs. Noise puts part of
 *   its power on the other axis, and a sum a data transition cuts puts
 *   more. A quarter turn swaps the two
 *   shares, and the limits stand either side of a half.
 * - ".cn0" reads the signal's C/N0 before the drop and 6 dB less after it,
 *   and with the signal gone, in the coast, it has gone down too. A mean over
 *   D decisions of N looks strays by sqrt ((1 + 2 r) / (N D)) / r of itself,
 *   under 2 % here; 0.5 dB is that and what a tracking loop and a data
 *   transition the window did not dodge take.
 *
 * Sabotage: the sums after the period's end only, or one off, ".cn0" from the
 * seed, held in a coast, or without what the replica costs -> red. */
static int
_test_tlm_a_fault_shows (void)
{
  enum
  {
    JUMP = 1400,
    DROP = 1900,
    GONE = 3100,
    END  = 3700,
    CAP  = 1 << 20
  };
  const size_t sf = 1023, spc = 2, te = sf * spc;
  uint8_t     *code = malloc (sf), *bits = malloc (END);
  DP_REQUIRE (code != NULL && bits != NULL);
  dp_dsss_gold_1023 (code);
  uint32_t lfsr = 0x5a5au;
  for (size_t k = 0; k < END; k++)
    bits[k] = (uint8_t)(dp_xs32 (&lfsr) >> 31);
  size_t          pre = 0, tot = 0;
  float _Complex *x = _ref_signal (code, bits, END, 1.0, 0x6dbu, &pre, &tot);
  float _Complex *z = _ref_signal (code, bits, END, 0.0, 0x6dbu, &pre, &tot);
  const double    chip = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  const double    fs   = chip * (double)spc;
  const double    sps  = fs / DP_CCSDS_415_SYM_TEST;
  const uint64_t  jump = pre + (uint64_t)(JUMP * sps);
  const uint64_t  drop = pre + (uint64_t)(DROP * sps);
  const uint64_t  gone = pre + (uint64_t)(GONE * sps);
  /* _ref_signal()'s is 4 dB with amplitude 1: 10 dB with 2. */
  const double floor_cn0
      = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB, DP_CCSDS_415_SYM_TEST);
  const double up = pow (10.0, 6.0 / 20.0);
  for (size_t i = 0; i < tot; i++)
    {
      const float a = i < drop ? (float)up : i < gone ? 1.0f : 0.0f;
      x[i]          = z[i] + a * (x[i] - z[i]);
      if (i >= jump)
        x[i] *= I;
    }
  free (z);

  dp_async_dsss_receiver_state_t *rx  = _ref_rx_make (code);
  dp_tlm_t                       *t   = dp_tlm_create (CAP);
  dp_tlm_rec_t                   *rec = malloc (CAP * sizeof *rec);
  float _Complex                 *out = malloc (2 * END * sizeof *out);
  DP_REQUIRE (rx != NULL && t != NULL && rec != NULL && out != NULL);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  const int id_i = dp_tlm_probe_id (t, "rx.despread.i"),
            id_q = dp_tlm_probe_id (t, "rx.despread.q"),
            id_c = dp_tlm_probe_id (t, "rx.cn0"),
            id_s = dp_tlm_probe_id (t, "rx.demod.sym.i"),
            id_e = dp_tlm_probe_id (t, "rx.epoch.n");
  DP_REQUIRE (id_i >= 0 && id_q >= 0 && id_c >= 0 && id_s >= 0 && id_e >= 0);
  size_t   n_out = 0, sums = 0, unpaired = 0, closes = 0, astray = 0;
  size_t   values = 0, unlike = 0, elsewhere = 0;
  uint64_t at_sum  = 0;
  double   on_i[2] = { 0 }, on_q[2] = { 0 }, lin[3] = { 0 };
  size_t   n_on[2] = { 0 }, n_lin[3] = { 0 };
  float    i_was = 0.0f;
  int      half = 0, tracking = 0;
  size_t   per = 0, k_sums = 0;
  for (size_t pos = 0; pos < tot;)
    {
      const size_t take = tot - pos < 3 * te / 2 ? tot - pos : 3 * te / 2;
      const size_t got  = dp_async_dsss_receiver_steps (
          rx, x + pos, take, out + n_out, 2 * END - n_out);
      const size_t m  = dp_tlm_read (t, 0, rec, CAP);
      size_t       ks = n_out;
      for (size_t r = 0; r < m; r++)
        {
          const uint64_t at = rec[r].n;
          const float    v  = rec[r].value;
          if (rec[r].probe == id_i)
            {
              unpaired += half;
              half   = 1;
              i_was  = v;
              at_sum = at;
            }
          else if (rec[r].probe == id_q)
            {
              unpaired += !half || at != at_sum;
              half     = 0;
              tracking = 1;
              sums++;
              per++;
              /* Thirty periods before, and three after, before the loop has
                 moved; a sum is no longer than a period. */
              const int side = at < jump ? 0 : 1;
              if ((at < jump && at + 30 * te >= jump)
                  || (at >= jump + te && at < jump + 4 * te))
                {
                  on_i[side] += (double)i_was * i_was;
                  on_q[side] += (double)v * v;
                  n_on[side]++;
                }
            }
          else if (rec[r].probe == id_e && tracking)
            {
              /* The sums of a period come before its close. */
              closes++;
              astray += at != at_sum;
              k_sums = per > k_sums ? per : k_sums;
              astray += per != k_sums;
              per = 0;
            }
          else if (rec[r].probe == id_c)
            {
              const int    part = at < drop ? 0 : at < gone ? 1 : 2;
              const double t0   = part == 0   ? pre + 900.0 * sps
                                  : part == 1 ? drop + 200.0 * sps
                                              : gone + 200.0 * sps;
              if ((double)at > t0)
                {
                  lin[part] += pow (10.0, v / 10.0);
                  n_lin[part]++;
                }
            }
          else if (rec[r].probe == id_s)
            {
              if (ks < n_out + got)
                unlike += v != crealf (out[ks]);
              ks++;
              values++;
            }
        }
      elsewhere += ks != n_out + got;
      n_out += got;
      pos += take;
    }
  printf ("  faults: %zu sums, %zu a period; on Q %.3f before the jump, %.3f "
          "after; C/N0 %.2f, %.2f, %.2f dB-Hz of %.2f, %.2f, none, in %zu, "
          "%zu, %zu decisions; %zu symbols\n",
          sums, k_sums, on_q[0] / (on_i[0] + on_q[0]),
          on_q[1] / (on_i[1] + on_q[1]), 10.0 * log10 (lin[0] / n_lin[0]),
          10.0 * log10 (lin[1] / n_lin[1]), 10.0 * log10 (lin[2] / n_lin[2]),
          floor_cn0 + 6.0, floor_cn0, n_lin[0], n_lin[1], n_lin[2], n_out);
  DP_CHECK (dp_tlm_dropped (t) == 0);
  DP_CHECK_MSG (unpaired == 0 && sums > END, "each sum has its I and its Q");
  DP_CHECK_MSG (closes > END / 2 && astray == 0,
                "as many a period, the last on the sample that closed it");
  DP_REQUIRE (n_on[0] > 0 && n_on[1] > 0);
  DP_CHECK_MSG (on_q[0] < 0.35 * (on_i[0] + on_q[0]), "on I until the jump");
  DP_CHECK_MSG (on_q[1] > 0.65 * (on_i[1] + on_q[1]), "on Q right after it");
  DP_REQUIRE (n_lin[0] > 3 && n_lin[1] > 3 && n_lin[2] > 3);
  DP_CHECK_NEAR (10.0 * log10 (lin[0] / n_lin[0]), floor_cn0 + 6.0, 0.5);
  DP_CHECK_NEAR (10.0 * log10 (lin[1] / n_lin[1]), floor_cn0, 0.5);
  DP_CHECK_MSG (lin[2] / n_lin[2] < 0.15 * lin[1] / n_lin[1],
                "gone down with the signal");
  DP_CHECK_MSG (values == n_out && n_out > END / 2 && unlike == 0
                    && elsewhere == 0,
                "the k-th symbol's record is the k-th symbol out");
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  free (rec);
  free (out);
  free (x);
  free (bits);
  free (code);
  return 0;
}

/* The epoch axis and the records it carries (doppler#4079). One emitter at
 * the 415.1-B-1 point, 2.8 GHz and 10 dB, comes on after EP_ALONE_S of noise,
 * is found by the receiver's own search, refined, tracked, cut for EP_AWAY_S
 * and heard again.
 *
 * Held against what the receiver does not know, or computes elsewhere:
 *
 * - tracking, each close is on the emitter's own code period, and refining
 *   within the search's grid of it (dp_air_truth());
 * - the last number is the time run over the nominal period;
 * - numbers go up by one, but at the seed and the hand-over, where a
 *   despreader starts;
 * - the count and its times are the same at another push size;
 * - ".code.e" has as many records as the count, in order, while tracking;
 * - dp_ppe_estimate() on the recorded sums, squared here, reads the recorded
 *   estimate, and each epoch has fine.k of them;
 * - ".ref_fine.fill" rises evenly to 1 at the decision;
 * - ".acq.fill" falls when, and only when, a dwell was decided;
 * - through the cut the carrier reports one frequency, unchanged, an epoch,
 *   and no discriminator.
 *
 * Sabotage: every close two on -> the count red; the epoch ahead of its
 * group -> the order red; the coast's records dropped -> the coast red; the
 * fill over the frames alone -> the dwell red. */
#define EP_TRACK_S 0.35 /* tracking before the cut */
#define EP_AWAY_S 0.15
#define EP_ALONE_S 0.2 /* noise first, so that dwells pass */
#define EP_BACK_S 0.10
#define EP_MAX_PUSH 5500u

typedef struct
{
  dp_tlm_rec_t *recs;
  size_t        n_recs;
  int           id_n, id_i, id_q, id_fill, id_hz, id_snr, id_fn, id_thr;
  int           id_code_e, id_car_e, id_car_f, id_coast, id_afill, id_stat;
  uint64_t      track_at, cut_at, back_at, end;
  double       *truth; /* the emitter's code phase at each epoch, chips */
  double        re_hz, re_snr, re_thr; /* the sums' estimate, redone    */
  int           fine_k;
  double        period; /* nominal, samples */
} ep_run_t;

static void
_ep_run_free (ep_run_t *r)
{
  free (r->recs);
  free (r->truth);
  memset (r, 0, sizeof *r);
}

/* The scene's receiver, the 415.1-B-1 table's, which it leaves in @p a. */
static dp_async_dsss_receiver_state_t *
_ep_rx (const uint8_t *code, double fc, double fade_hold_s, bool reacquire,
        dp_ccsds_415_rx_t *a)
{
  if (dp_s415_table (a, fc, 0.0, false, DP_CCSDS_415_FS, DP_CCSDS_415_SYM_TEST,
                     true, NULL)
      != 0)
    return NULL;
  return dp_async_dsss_receiver_create (
      code, DP_CCSDS_415_SF, a->chip_rate, a->symbol_rate, a->sample_rate,
      a->m, a->cn0_dbhz, a->pfa, a->pd, a->doppler_uncertainty, a->segments,
      a->sps, a->differential, a->refine_max_error_db,
      a->refine_samples_per_symbol, a->refine_design_margin_db,
      a->refine_n_fft, a->refine_zero_pad, a->refine_sequential,
      a->refine_max_n_blocks, a->carrier_freq_hz, fade_hold_s, reacquire,
      dp_ccsds_415_frame_default (), a->doppler_rate, true, -1, 0, 0.0);
}

static int
_ep_run (const uint8_t *code, size_t push, ep_run_t *r)
{
  memset (r, 0, sizeof *r);
  const double      fc  = DP_CCSDS_415_FC_HI;
  const double      cn0 = dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST);
  dp_ccsds_415_rx_t a;
  dp_async_dsss_receiver_state_t *rx = _ep_rx (code, fc, 0.0, false, &a);
  dp_air_emitter_t                e
      = dp_s415_emitter (code, fc, 1200.0, 0.0, cn0, DP_S415_START_DRAWN, 79u);
  dp_air_t         air;
  dp_awgn_state_t *g = dp_awgn_create (
      4079u, dp_awgn_amplitude_for_snr (
                 (float)(cn0 - 10.0 * log10 (DP_CCSDS_415_FS)), 1.0f));
  float _Complex *x   = malloc (EP_MAX_PUSH * sizeof *x);
  float _Complex *z   = malloc (EP_MAX_PUSH * sizeof *z);
  float _Complex *out = malloc (EP_MAX_PUSH * sizeof *out);
  dp_tlm_t       *t   = dp_tlm_create (1 << 16);
  const size_t    cap = 1u << 19;
  r->recs             = malloc (cap * sizeof *r->recs);
  DP_REQUIRE (
      rx && g && x && z && out && t && r->recs && push <= EP_MAX_PUSH
      && dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, NAN, 0u, EP_MAX_PUSH));
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  r->id_n      = dp_tlm_probe_id (t, "rx.epoch.n");
  r->id_i      = dp_tlm_probe_id (t, "rx.ref_fine.i");
  r->id_q      = dp_tlm_probe_id (t, "rx.ref_fine.q");
  r->id_fill   = dp_tlm_probe_id (t, "rx.ref_fine.fill");
  r->id_hz     = dp_tlm_probe_id (t, "rx.ref_fine.hz");
  r->id_snr    = dp_tlm_probe_id (t, "rx.ref_fine.snr_db");
  r->id_fn     = dp_tlm_probe_id (t, "rx.ref_fine.n");
  r->id_thr    = dp_tlm_probe_id (t, "rx.ref_fine.thr_db");
  r->id_code_e = dp_tlm_probe_id (t, "rx.code.e");
  r->id_car_e  = dp_tlm_probe_id (t, "rx.car.e");
  r->id_car_f  = dp_tlm_probe_id (t, "rx.car.freq");
  r->id_coast  = dp_tlm_probe_id (t, "rx.coast");
  r->id_afill  = dp_tlm_probe_id (t, "rx.acq.fill");
  r->id_stat   = dp_tlm_probe_id (t, "rx.acq.stat");
  DP_REQUIRE (r->id_n >= 0 && r->id_i >= 0 && r->id_q >= 0 && r->id_fill >= 0
              && r->id_hz >= 0 && r->id_snr >= 0 && r->id_fn >= 0
              && r->id_thr >= 0 && r->id_code_e >= 0 && r->id_car_e >= 0
              && r->id_car_f >= 0 && r->id_coast >= 0 && r->id_afill >= 0
              && r->id_stat >= 0);
  r->period       = (double)DP_CCSDS_415_SF * DP_CCSDS_415_FS / a.chip_rate;
  uint64_t at     = 0;
  r->track_at     = UINT64_MAX;
  uint64_t cut_at = UINT64_MAX, back_at = UINT64_MAX, end = UINT64_MAX;
  while (at < end && at < (uint64_t)(2.0 * DP_CCSDS_415_FS))
    {
      dp_tlm_set_now (t, at);
      DP_REQUIRE (dp_air_next (&air, x, push));
      dp_awgn_generate (g, push, z, push);
      for (size_t i = 0; i < push; i++)
        if (at + i >= (uint64_t)(EP_ALONE_S * DP_CCSDS_415_FS)
            && (at + i < cut_at || at + i >= back_at))
          z[i] += x[i];
      (void)dp_async_dsss_receiver_steps (rx, z, push, out, push);
      at += push;
      size_t got = dp_tlm_read (t, cap - r->n_recs, r->recs + r->n_recs,
                                cap - r->n_recs);
      r->n_recs += got;
      DP_REQUIRE (r->n_recs < cap && dp_tlm_dropped (t) == 0);
      if (r->track_at == UINT64_MAX && rx->state == DP_ASYNC_DSSS_RX_TRACKING)
        {
          /* From the hand-over's own sample, so the cut falls on the same
             one at every push size. */
          r->track_at = rx->samples_in - rx->state_samples;
          cut_at      = r->track_at + (uint64_t)(EP_TRACK_S * DP_CCSDS_415_FS);
          back_at     = cut_at + (uint64_t)(EP_AWAY_S * DP_CCSDS_415_FS);
          end         = back_at + (uint64_t)(EP_BACK_S * DP_CCSDS_415_FS);
        }
    }
  DP_REQUIRE_MSG (at >= end, "the receiver came to track");
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_TRACKING && _hold_both_up (rx));
  r->cut_at  = cut_at;
  r->back_at = back_at;
  r->end     = at;
  r->fine_k  = rx->fine.k;

  /* The estimate again, from the records alone. */
  float _Complex *sq = malloc (r->n_recs * sizeof *sq);
  DP_REQUIRE (sq);
  size_t n_sq = 0, used = 0;
  float  i0 = 0.0f;
  for (size_t j = 0; j < r->n_recs; j++)
    {
      if ((int)r->recs[j].probe == r->id_i)
        i0 = r->recs[j].value;
      if ((int)r->recs[j].probe == r->id_q)
        {
          const float _Complex s = i0 + r->recs[j].value * I;
          sq[n_sq++]             = s * s;
        }
      if ((int)r->recs[j].probe == r->id_fn)
        used = (size_t)r->recs[j].value;
    }
  DP_REQUIRE (used >= 4 && n_sq >= used);
  const dp_ppe_result_t est
      = dp_ppe_estimate (rx->fine_ppe, sq + n_sq - used, used);
  r->re_hz  = (est.freq_norm + est.rate_norm * (double)(used - 1))
              * (double)r->fine_k * a.chip_rate / DP_CCSDS_415_SF / a.m;
  r->re_snr = est.snr_db;
  r->re_thr = dp_ppe_noise_threshold_db (rx->fine_ppe, used, rx->pfa);
  free (sq);

  /* The emitter's code phase where each epoch says it closed. */
  r->truth = malloc (r->n_recs * sizeof *r->truth);
  DP_REQUIRE (r->truth);
  for (size_t j = 0, k = 0; j < r->n_recs; j++)
    if ((int)r->recs[j].probe == r->id_n)
      /* A sample at the period's end is where the next one's first chip is. */
      r->truth[k++] = remainder (
          dp_air_truth (&air, 0, r->recs[j].n).code_chips - _hold_half (rx),
          (double)DP_CCSDS_415_SF);
  free (x);
  free (z);
  free (out);
  dp_awgn_destroy (g);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (t);
  return 0;
}

/* ── A record is on the receiver's input sample ─────────────────────
 *
 * One noiseless scene, seeded at the truth, into two receivers: in blocks of
 * 65,536, and cut into pieces of 1 to 30,011 samples. A code period is about
 * 3,600 samples, so a piece holds none or several.
 *
 *  - Every probe gives the same records from both, sample and value, but the
 *    ones that still report on the block (_pl_on_the_block()).
 *  - The air knows where the code was on each sample, and there a period
 *    closes: once pulled in, each ".code.e" and ".car.e" record is within half
 *    a chip of it. A sample is 0.28 of one.
 *  - A symbol's record comes after its strobe by the filters'
 *    delay, which is constant, and by its wait for the partial that brought it
 *    to close and for the demodulator's input that held it: so the delays
 *    differ by less than one of each.
 *
 * Sabotages: a part back on the block's enable, or placed at the block's first
 * sample -> the first claim; the carrier placed at its period's first sample
 * -> the second; the symbols on the first partial of their period -> the
 * third. */

enum
{
  PL_MAX  = 800000, /* records of one run */
  PL_SYMS = 8192    /* its symbols        */
};

typedef struct
{
  dp_tlm_rec_t *r;
  size_t        n;
  double       *strobe; /* each symbol's, an input-sample time */
  size_t        n_st;
} pl_recs_t;

/* The scene through @p rx, which it destroys, @p cut giving the k-th piece's
   length: seeded at sample @p first, or, with a phase of NAN, searching. Three
   quarters of the way through, its clocks and the context's are moved on by
   @p jump samples, as if it had tracked that long in between. With @p slow
   it is watched on that cadence, and else at every event; with @p change too,
   every second value is then on change, the odd probes for 1, the even for 2.
 */
static int
_pl_run (dp_async_dsss_receiver_state_t *rx, const float _Complex *x, size_t n,
         size_t first, double chip_phase, double car_hz, double cn0,
         size_t (*cut) (size_t k), uint64_t jump, uint64_t slow, int change,
         dp_tlm_t *t, pl_recs_t *got)
{
  float _Complex *out = malloc (65536 * sizeof *out);
  got->r              = malloc (PL_MAX * sizeof *got->r);
  got->strobe         = malloc (PL_SYMS * sizeof *got->strobe);
  got->n = got->n_st = 0;
  DP_REQUIRE (rx && out && got->r && got->strobe && t);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  if (slow)
    DP_REQUIRE (dp_tlm_set_cadence (t, "rx", slow, "next") == DP_OK);
  else
    dp_tlm_every_event (t);
  for (uint32_t p = 0; change && p < t->n_probes; p++)
    if (t->probes[p].kind == 0 && (int)p % 2 == change % 2)
      DP_REQUIRE (dp_tlm_set_cadence (t, t->probes[p].name, 1, "change")
                  == DP_OK);
  (void)dp_async_dsss_receiver_steps (rx, x, first, out, 65536);
  DP_REQUIRE (isnan (chip_phase)
              || dp_async_dsss_receiver_seed (rx, chip_phase, car_hz, cn0)
                     == DP_OK);
  uint64_t on = 0; /* the jump, once made */
  for (size_t at = first, k = 0; at < n; k++)
    {
      const size_t want = cut (k), take = want < n - at ? want : n - at;
      if (jump && !on && at >= n / 4 * 3)
        {
          DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_TRACKING);
          on = jump;
          rx->samples_in += on;
          rx->ep_t += (double)on;
          rx->tlm_due += on;
        }
      dp_tlm_set_now (t, on + at);
      (void)dp_async_dsss_receiver_steps (rx, x + at, take, out, 65536);
      size_t        n_st;
      const double *st = dp__async_dsss_receiver_get_strobes (rx, &n_st);
      DP_REQUIRE (got->n_st + n_st < PL_SYMS);
      for (size_t i = 0; i < n_st; i++)
        got->strobe[got->n_st++] = (double)at + st[i];
      at += take;
      got->n += dp_tlm_read (t, PL_MAX - got->n, got->r + got->n,
                             PL_MAX - got->n);
      DP_REQUIRE (got->n < PL_MAX);
    }
  if (slow)
    dp_tlm_flush (t);
  got->n += dp_tlm_read (t, PL_MAX - got->n, got->r + got->n, PL_MAX - got->n);
  DP_CHECK (dp_tlm_dropped (t) == 0);
  free (out);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static size_t
_pl_whole (size_t k)
{
  (void)k;
  return 65536;
}

static size_t
_pl_parts (size_t k)
{
  (void)k;
  return 1000;
}

static size_t
_pl_uneven (size_t k)
{
  static const size_t c[] = { 1, 7919, 30011, 2, 3583, 104, 17389, 1, 1, 911 };
  return c[k % (sizeof c / sizeof c[0])];
}

/* What still reports once a call, or on the call's first sample. */
static int
_pl_on_the_block (const char *name)
{
  static const char of[] = "rx.demod.agc.";
  return !strncmp (name, of, sizeof of - 1);
}

/* The first record of probe @p p at or past @p i that is on a sample before
   @p before; the count of records where there is none. */
static size_t
_pl_next (const pl_recs_t *got, size_t i, int p, uint64_t before)
{
  while (i < got->n && ((int)got->r[i].probe != p || got->r[i].n >= before))
    i++;
  return i;
}

/* Every probe's records before sample @p before are the same in both runs,
   sample and value. @p restored: the epoch count starts over at a restore, so
   it is left out. */
static void
_pl_same (dp_tlm_t *const t[2], const pl_recs_t got[2], uint64_t before,
          int restored, size_t *probes, size_t *records)
{
  for (uint32_t p = 0; p < t[0]->n_probes; p++)
    {
      const char *name = t[0]->probes[p].name;
      if (_pl_on_the_block (name) || (restored && strstr (name, ".epoch.n")))
        continue;
      const int q = dp_tlm_probe_id (t[1], name);
      size_t    i = 0, j = 0, m = 0, wrong = 0;
      for (;; i++, j++, m++)
        {
          i = _pl_next (&got[0], i, (int)p, before);
          j = _pl_next (&got[1], j, q, before);
          if (i == got[0].n || j == got[1].n)
            break;
          wrong += got[0].r[i].n != got[1].r[j].n
                   || memcmp (&got[0].r[i].value, &got[1].r[j].value,
                              sizeof got[0].r[i].value)
                          != 0;
        }
      DP_CHECK_MSG (i == got[0].n && j == got[1].n && !wrong, name);
      if (wrong || i < got[0].n || j < got[1].n)
        printf ("  %s: %zu of %zu records differ%s\n", name, wrong, m,
                i < got[0].n   ? ", and some are missing"
                : j < got[1].n ? ", and some are extra"
                               : "");
      *probes += m > 0;
      *records += m;
    }
}

static int
_test_tlm_part_places (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double     fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_LO;
  const size_t     push = 4096, n = 800 * push;
  const double     sf     = (double)DP_CCSDS_415_SF,
                   period = sf * fs / dp_ccsds_415_chip_rate (fc);
  dp_air_emitter_t e      = dp_s415_emitter (code, fc, 20e-6 * fc, 0.0, 60.0,
                                             DP_S415_START_ON_EDGE, 41u);
  dp_air_t         air;
  float _Complex  *x = malloc (n * sizeof *x);
  DP_REQUIRE (x && dp_air_init (&air, &e, 1, fs, NAN, 4242u, push));
  for (size_t i = 0; i < n; i += push)
    DP_REQUIRE (dp_air_next (&air, x + i, push));
  const dp_air_truth_t on = dp_air_truth (&air, 0, push);
  const double         half
      = 0.5 * dp_ccsds_415_chip_rate (fc) / fs; /* half a sample, chips */
  dp_tlm_t *t[2] = { dp_tlm_create (1 << 16), dp_tlm_create (1 << 16) };
  pl_recs_t got[2];
  dp_ccsds_415_rx_t a;
  for (int k = 0; k < 2; k++)
    DP_REQUIRE (_pl_run (_ep_rx (code, fc, 0.0, false, &a), x, n, push,
                         fmod (on.code_chips - half + sf, sf), on.car_hz, 60.0,
                         k ? _pl_uneven : _pl_whole, 0, 0, 0, t[k], &got[k])
                == 0);

  size_t probes = 0, records = 0;
  _pl_same (t, got, UINT64_MAX, 0, &probes, &records);
  DP_CHECK (probes > 15 && records > 5000);

  const int    id_code  = dp_tlm_probe_id (t[0], "rx.code.e");
  const int    id_car   = dp_tlm_probe_id (t[0], "rx.car.e");
  const int    id_sym   = dp_tlm_probe_id (t[0], "rx.demod.sym.i");
  const double from     = 0.15 * fs;
  double       worst[2] = { 0.0, 0.0 }, lo = INFINITY, hi = -INFINITY;
  size_t       n_on[2] = { 0, 0 }, n_sym = 0;
  size_t       s_at = 0;
  DP_REQUIRE (id_code >= 0 && id_car >= 0 && id_sym >= 0);
  for (size_t i = 0; i < got[0].n; i++)
    {
      const dp_tlm_rec_t *r = &got[0].r[i];
      const int           w = (int)r->probe == id_car;
      if ((w || (int)r->probe == id_code) && (double)r->n > from)
        {
          const double c
              = remainder (dp_air_truth (&air, 0, r->n).code_chips, sf);
          worst[w] = fmax (worst[w], fabs (c));
          n_on[w]++;
        }
      if ((int)r->probe != id_sym)
        continue;
      /* The k-th strobe and the k-th symbol are one. */
      DP_REQUIRE (s_at < got[0].n_st);
      const double strobe = got[0].strobe[s_at++];
      const double lag    = (double)r->n - strobe;
      if (isfinite (strobe) && strobe > from)
        {
          lo = fmin (lo, lag);
          hi = fmax (hi, lag);
          n_sym++;
        }
    }
  printf ("  parts' places: %zu records of %zu probes; %zu code and %zu "
          "carrier updates within %.3f and %.3f chip of the period's end; "
          "%zu symbols %.2f to %.2f periods after the strobe\n",
          records, probes, n_on[0], n_on[1], worst[0], worst[1], n_sym,
          lo / period, hi / period);
  DP_CHECK (n_on[0] > 200 && n_on[1] > 200 && n_sym > 100);
  DP_CHECK_MSG (worst[0] < 0.5, "a code update is where its period ended");
  DP_CHECK_MSG (worst[1] < 0.5, "and so is the carrier's");
  const double wait
      = period / (double)a.segments + fs / (a.symbol_rate * (double)a.sps);
  DP_CHECK_MSG (lo > 0.0 && hi - lo < wait,
                "a symbol is where its last partial closed");
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      free (got[k].strobe);
      dp_tlm_destroy (t[k]);
    }
  free (x);
  dp_air_free (&air);
  return 0;
}

/* A record's place does not drift: a receiver whose clocks jump on by ten
 * minutes while it tracks puts every record on the sample the one without the
 * jump does, that much later. The jump is a whole number of 25 code periods,
 * 87,516 samples at 2.2 GHz and 11 MSa/s, so the status's grid of periods is
 * the same after it. Sabotages, each -> red: a place that runs slow by a
 * resampler's 32-bit step, llround (at * (1 - 1.2e-10)); one kept in 32 bits.
 */
static int
_test_tlm_places_do_not_drift (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double   fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_LO;
  const size_t   push = 4096, n = 1200 * push;
  const uint64_t grid = 87516, jump = (uint64_t)(600.0 * fs) / grid * grid;
  const double   sf = (double)DP_CCSDS_415_SF;
  DP_REQUIRE (
      fabs (25.0 * sf * fs / dp_ccsds_415_chip_rate (fc) - (double)grid)
      < 1e-6);
  dp_air_emitter_t e = dp_s415_emitter (code, fc, 20e-6 * fc, 0.0, 60.0,
                                        DP_S415_START_ON_EDGE, 41u);
  dp_air_t         air;
  float _Complex  *x = malloc (n * sizeof *x);
  DP_REQUIRE (x && dp_air_init (&air, &e, 1, fs, NAN, 4242u, push));
  for (size_t i = 0; i < n; i += push)
    DP_REQUIRE (dp_air_next (&air, x + i, push));
  const dp_air_truth_t on   = dp_air_truth (&air, 0, push);
  const double         half = 0.5 * dp_ccsds_415_chip_rate (fc) / fs;
  dp_tlm_t *t[2] = { dp_tlm_create (1 << 16), dp_tlm_create (1 << 16) };
  pl_recs_t got[2];
  dp_ccsds_415_rx_t a;
  for (int k = 0; k < 2; k++)
    DP_REQUIRE (_pl_run (_ep_rx (code, fc, 0.0, false, &a), x, n, push,
                         fmod (on.code_chips - half + sf, sf), on.car_hz, 60.0,
                         _pl_uneven, k ? jump : 0, 0, 0, t[k], &got[k])
                == 0);
  size_t moved = 0, probes = 0, records = 0;
  for (size_t i = 0; i < got[1].n; i++)
    if (got[1].r[i].n >= jump)
      {
        got[1].r[i].n -= jump;
        moved++;
      }
  _pl_same (t, got, UINT64_MAX, 0, &probes, &records);
  printf ("  ten minutes on: %zu records of %zu probes on their samples, "
          "%zu after the jump of %llu\n",
          records, probes, moved, (unsigned long long)jump);
  DP_CHECK (probes > 15 && moved > 2000 && records > moved);
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      free (got[k].strobe);
      dp_tlm_destroy (t[k]);
    }
  free (x);
  dp_air_free (&air);
  return 0;
}

/* A 415.1-B-1 emitter at @p fc and 10 dB, in noise, for @p n samples: gone
   from sample @p off_at to @p back. NULL when a part of it is refused; the
   caller frees. */
static float _Complex *
_pl_life (const uint8_t *code, double fc, size_t n, size_t off_at, size_t back,
          size_t push)
{
  const double     fs  = DP_CCSDS_415_FS;
  const double     cn0 = dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST);
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, 1200.0, 0.0, cn0, DP_S415_START_DRAWN, 79u);
  dp_air_t         air;
  dp_awgn_state_t *g = dp_awgn_create (
      4164u,
      dp_awgn_amplitude_for_snr ((float)(cn0 - 10.0 * log10 (fs)), 1.0f));
  float _Complex *x = malloc (n * sizeof *x), *z = malloc (push * sizeof *z);
  int       ok = x && z && g && dp_air_init (&air, &e, 1, fs, NAN, 0u, push);
  const int built = ok;
  for (size_t i = 0; ok && i < n; i += push)
    {
      ok = dp_air_next (&air, z, push);
      dp_awgn_generate (g, push, x + i, push);
      for (size_t k = 0; k < push; k++)
        if (i + k < off_at || i + k >= back)
          x[i + k] += z[k];
    }
  if (built)
    dp_air_free (&air);
  dp_awgn_destroy (g);
  free (z);
  if (ok)
    return x;
  free (x);
  return NULL;
}

/* The same two cuts through a whole life: the search, a hit, the refine, the
 * tracking, the emitter gone, the release, the search again, and the emitter
 * back and tracked once more. Each change of state is on a sample of the
 * scene's and not of the pushes'. The second tracking's first ".cn0" waits for
 * a decision of its own code lock, as the first one's does. Sabotages: the
 * decisions reported kept from one tracking to the next -> a ".cn0" of 0 on
 * the second one's first period, red;
 * the search's periods reported up to the end of the call and not up to where
 * a hit can reach back -> red where the search has a resampler; a change of
 * state on the call's first sample, or a release on its last -> red; any of
 * the three changes one sample early or late -> red. */
static int
_test_tlm_life_places (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_LO;
  const double    cn0  = dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST);
  const size_t    push = 4096, n = (size_t)(2.2 * fs) / push * push;
  const size_t    off_at = (size_t)(0.9 * fs), back = (size_t)(1.2 * fs);
  float _Complex *x = _pl_life (code, fc, n, off_at, back, push);
  DP_REQUIRE (x);
  dp_tlm_t *t[2] = { dp_tlm_create (1 << 16), dp_tlm_create (1 << 16) };
  pl_recs_t got[2];
  dp_ccsds_415_rx_t a;
  for (int k = 0; k < 2; k++)
    /* It lets go of a signal lost for a tenth of a second. */
    DP_REQUIRE (_pl_run (_ep_rx (code, fc, 0.1, true, &a), x, n, 0, NAN, 0.0,
                         0.0, k ? _pl_uneven : _pl_whole, 0, 0, 0, t[k],
                         &got[k])
                == 0);
  /* Where each run's state changed, and to what. */
  int      path[2][8], n_path[2] = { 0, 0 };
  uint64_t on[2][8];
  for (int k = 0; k < 2; k++)
    {
      const int id_st = dp_tlm_probe_id (t[k], "rx.state");
      for (size_t i = 0; i < got[k].n; i++)
        if ((int)got[k].r[i].probe == id_st
            && (!n_path[k]
                || path[k][n_path[k] - 1] != (int)got[k].r[i].value))
          {
            DP_REQUIRE (n_path[k] < 8);
            on[k][n_path[k]]     = got[k].r[i].n;
            path[k][n_path[k]++] = (int)got[k].r[i].value;
          }
      DP_REQUIRE (n_path[k] >= 6);
    }
  DP_CHECK_MSG (on[0][3] == on[1][3], "both let go on one sample");
  size_t probes = 0, records = 0;
  _pl_same (t, got, UINT64_MAX, 0, &probes, &records);
  DP_CHECK (probes > 40 && records > 5000);

  printf ("  a life's places: %zu records of %zu probes; states", records,
          probes);
  for (int i = 0; i < n_path[0]; i++)
    printf (" %d at %.4f s", path[0][i], (double)on[0][i] / fs);
  printf ("\n");
  for (int k = 0; k < 2; k++)
    DP_CHECK (path[k][0] == DP_ASYNC_DSSS_RX_SEARCHING
              && path[k][1] == DP_ASYNC_DSSS_RX_REFINING
              && path[k][2] == DP_ASYNC_DSSS_RX_TRACKING
              && path[k][3] == DP_ASYNC_DSSS_RX_SEARCHING
              && path[k][4] == DP_ASYNC_DSSS_RX_REFINING
              && path[k][5] == DP_ASYNC_DSSS_RX_TRACKING);
  /* The first level of each tracking: the same wait, and a real level. */
  const double period = 1023.0 * fs / dp_ccsds_415_chip_rate (fc);
  const int    id_cn0 = dp_tlm_probe_id (t[0], "rx.cn0");
  double       wait[2];
  for (int k = 0; k < 2; k++)
    {
      size_t m = _pl_next (&got[0], 0, id_cn0, UINT64_MAX);
      while (m < got[0].n && got[0].r[m].n < on[0][k ? 5 : 2])
        m = _pl_next (&got[0], m + 1, id_cn0, UINT64_MAX);
      DP_REQUIRE (m < got[0].n);
      wait[k] = (double)(got[0].r[m].n - on[0][k ? 5 : 2]);
      printf ("  tracking %d: first .cn0 %.1f after %.0f samples\n", k + 1,
              (double)got[0].r[m].value, wait[k]);
      DP_CHECK_NEAR ((double)got[0].r[m].value, cn0, 6.0);
    }
  DP_CHECK (wait[0] > 2.0 * period);
  DP_CHECK_NEAR (wait[1], wait[0], period);
  /* Each change of state against probes that are not the status': a dwell with
     a hit is on the sample the refine begins to be told on, the first tracked
     period begins on the one after its change, and the release is on the last
     sample of the last period. The periods are a call of the loops apart. */
  const int id_hit    = dp_tlm_probe_id (t[0], "rx.acq.hit"),
            id_lock   = dp_tlm_probe_id (t[0], "rx.had_lock");
  uint64_t  hit_on[2] = { 0, 0 }, began[2] = { 0, 0 }, last = 0, call = 0;
  size_t    hits = 0, uneven = 0;
  for (size_t i = 0; i < got[0].n; i++)
    {
      const dp_tlm_rec_t *q = &got[0].r[i];
      if ((int)q->probe == id_hit && q->value > 0.0f && hits < 2)
        hit_on[hits++] = q->n;
      if ((int)q->probe != id_lock)
        continue;
      const int second = q->n > on[0][3];
      if (!began[second])
        began[second] = q->n;
      else if (!second)
        {
          uneven += call && q->n - last != call;
          call = q->n - last;
        }
      if (!second)
        last = q->n;
    }
  DP_REQUIRE (hits == 2 && began[0] && began[1] && call && !uneven);
  DP_CHECK_MSG (on[0][1] == hit_on[0] && on[0][4] == hit_on[1],
                "a refine begins on its hit's sample");
  DP_CHECK_MSG (on[0][2] + 1 == began[0] && on[0][5] + 1 == began[1],
                "a tracking begins on the sample before its first period");
  DP_CHECK_MSG (on[0][3] == last + call - 1,
                "a release is on its period's last sample");
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      free (got[k].strobe);
      dp_tlm_destroy (t[k]);
    }
  free (x);
  return 0;
}

/* The records of probe @p p at every event, in @p raw, put through the rule
   its sampler on @p on states, where it is @p q, against what it wrote there,
   in @p got. */
static size_t
_pl_sampled (const dp_tlm_t *t, const pl_recs_t *raw, int p,
             const dp_tlm_t *on, const pl_recs_t *got, int q, uint64_t slow)
{
  const char *name    = t->probes[p].name;
  uint32_t    sampler = 0;
  size_t      m;
  (void)dp_tlm_cadence (on, q, &sampler);
  const size_t wrong
      = dp_tlm_place_unlike_ (raw->r, raw->n, p, 0, got->r, got->n, q,
                              sampler == DP_TLM_CHANGE, slow, 0.0f, &m);
  DP_CHECK_MSG (!wrong, name);
  if (wrong)
    printf ("  %s: %zu of %zu wrong\n", name, wrong, m);
  return m;
}

/* Watched slowly, the receiver works nothing out for the periods nobody asked
 * about, and its records are those of a receiver that reports every event,
 * sampled by hand: each value is the first at or after its multiple, each
 * state and flag is there at every change, on the sample it changed on, and no
 * symbol differs. Through a whole life, with a fade that both loops coast
 * through. Sabotages, each -> red: a flag left out of the events nobody is due
 * in; the phases, the search's fill or the coasted error not asked for as they
 * begin to report; an event due one period late; due by one probe's cadence
 * alone. */
static int
_pl_slow_is_sampled (double len, double back, size_t least, uint64_t slow,
                     int change, size_t (*cut) (size_t k))
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_LO;
  const size_t    push = 4096, n = (size_t)(len * fs) / push * push;
  float _Complex *x
      = _pl_life (code, fc, n, (size_t)(0.9 * fs), (size_t)(back * fs), push);
  DP_REQUIRE (x);
  dp_tlm_t *t[2] = { dp_tlm_create (1 << 16), dp_tlm_create (1 << 16) };
  pl_recs_t got[2];
  dp_ccsds_415_rx_t a;
  for (int k = 0; k < 2; k++)
    DP_REQUIRE (_pl_run (_ep_rx (code, fc, 0.1, true, &a), x, n, 0, NAN, 0.0,
                         0.0, k ? cut : _pl_uneven, 0, k ? slow : 0,
                         k ? change : 0, t[k], &got[k])
                == 0);
  DP_REQUIRE (got[0].n_st == got[1].n_st && got[0].n_st > 500);
  DP_CHECK (memcmp (got[0].strobe, got[1].strobe,
                    got[0].n_st * sizeof *got[0].strobe)
            == 0);
  size_t states = 0, changes = 0, values = 0, rows = 0;
  for (uint32_t p = 0; p < t[0]->n_probes; p++)
    {
      /* On the pushes' first samples, so the same only in the same pushes. */
      if (cut != _pl_uneven && _pl_on_the_block (t[0]->probes[p].name))
        continue;
      const int    q = dp_tlm_probe_id (t[1], t[0]->probes[p].name);
      const size_t m
          = _pl_sampled (t[0], &got[0], (int)p, t[1], &got[1], q, slow);
      if (t[0]->probes[p].kind == DP_TLM_KIND_STATE)
        {
          states += m > 0;
          changes += m;
        }
      else
        {
          values += m > 0;
          rows += m;
        }
    }
  printf ("  watched slowly: %zu records for %zu; %zu changes of %zu states, "
          "%zu rows of %zu values\n",
          got[1].n, got[0].n, changes, states, rows, values);
  DP_CHECK (states == 14 && changes >= least && values > 40);
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      free (got[k].strobe);
      dp_tlm_destroy (t[k]);
    }
  free (x);
  return 0;
}

static int
_test_tlm_slow_is_the_full_one_sampled (void)
{
  /* Gone for 0.3 s, and let go; and for 0.05 s, which it holds through. At a
     hundred rows a second, in uneven pushes; and at 1,100, a row in every
     third code period and anywhere in it, in pushes of many periods and of a
     part of one. */
  DP_CHECK (_pl_slow_is_sampled (2.2, 1.2, 40, 110000, 0, _pl_uneven) == 0);
  DP_CHECK (_pl_slow_is_sampled (1.4, 0.95, 20, 110000, 0, _pl_uneven) == 0);
  DP_CHECK (_pl_slow_is_sampled (1.4, 0.95, 20, 10000, 0, _pl_whole) == 0);
  DP_CHECK (_pl_slow_is_sampled (1.4, 0.95, 20, 10000, 0, _pl_parts) == 0);
  /* A value put on change loses none to the others, which are on next. */
  for (int odd = 1; odd < 3; odd++)
    DP_CHECK (_pl_slow_is_sampled (1.4, 0.95, 20, 10000, odd, _pl_uneven)
              == 0);
  return 0;
}

/* The scene through a receiver in pushes of @p step, and of one sample from
   @p one[0] to @p one[1]. With @p moves it is replaced after every push by the
   other of @p rx, from its state: the two take turns, so what one still holds
   from its turn before is never the right value. @p in counts the pushes that
   ended in each state. Both of @p rx are destroyed. */
static int
_pl_restored (dp_async_dsss_receiver_state_t *rx[2], const float _Complex *x,
              size_t n, const uint64_t one[2], size_t step, int moves,
              dp_tlm_t *t, pl_recs_t *got, size_t in[8])
{
  DP_REQUIRE (rx[0] && rx[1] && t);
  void           *blob = malloc (dp_async_dsss_receiver_state_bytes (rx[0]));
  float _Complex *out  = malloc (65536 * sizeof *out);
  got->r               = malloc (PL_MAX * sizeof *got->r);
  got->strobe          = NULL;
  got->n = got->n_st = 0;
  memset (in, 0, 8 * sizeof *in);
  DP_REQUIRE (blob && out && got->r);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx[0], t, "rx", 1)
              == DP_OK);
  dp_tlm_every_event (t);
  int on = 0;
  for (size_t at = 0; at < n;)
    {
      dp_async_dsss_receiver_state_t *p = rx[on], *q = rx[!on];
      size_t                          to = at + step < n ? at + step : n;
      if (at < one[0] && to > one[0])
        to = one[0];
      if (at >= one[0] && at < one[1])
        to = at + 1;
      dp_tlm_set_now (t, at);
      (void)dp_async_dsss_receiver_steps (p, x + at, to - at, out, 65536);
      at = to;
      in[p->state]++;
      got->n += dp_tlm_read (t, PL_MAX - got->n, got->r + got->n,
                             PL_MAX - got->n);
      DP_REQUIRE (got->n < PL_MAX && dp_tlm_dropped (t) == 0);
      if (!moves)
        continue;
      dp_async_dsss_receiver_get_state (p, blob);
      DP_REQUIRE (
          dp_async_dsss_receiver_set_telemetry (p, NULL, "rx", 1) == DP_OK
          && dp_async_dsss_receiver_set_telemetry (q, t, "rx", 1) == DP_OK
          && dp_async_dsss_receiver_set_state (q, blob) == DP_OK);
      on = !on;
    }
  free (blob);
  free (out);
  dp_async_dsss_receiver_destroy (rx[0]);
  dp_async_dsss_receiver_destroy (rx[1]);
  return 0;
}

/* The sample of the first record of ".state" at or past @p from that says
   @p state; UINT64_MAX where there is none. */
static uint64_t
_pl_state_on (dp_tlm_t *t, const pl_recs_t *got, int state, uint64_t from)
{
  const int id = dp_tlm_probe_id (t, "rx.state");
  for (size_t i = 0; i < got->n; i++)
    if ((int)got->r[i].probe == id && (int)got->r[i].value == state
        && got->r[i].n >= from)
      return got->r[i].n;
  return UINT64_MAX;
}

/* The restored run @p got[1] against the whole one, and both given back. */
static void
_pl_restored_same (const char *what, dp_tlm_t *t[2], pl_recs_t got[2],
                   const size_t in[8])
{
  size_t probes = 0, records = 0, moves = 0;
  for (int k = 0; k < 8; k++)
    moves += in[k];
  _pl_same (t, got, UINT64_MAX, 1, &probes, &records);
  printf ("  restored, %s: %zu times; %zu records of %zu probes; %zu in the "
          "search, %zu in the refine, %zu tracking\n",
          what, moves, records, probes, in[DP_ASYNC_DSSS_RX_SEARCHING],
          in[DP_ASYNC_DSSS_RX_REFINING], in[DP_ASYNC_DSSS_RX_TRACKING]);
  DP_CHECK (probes > 40 && records > 5000);
  DP_CHECK (in[DP_ASYNC_DSSS_RX_SEARCHING] > 50
            && in[DP_ASYNC_DSSS_RX_REFINING] > 50
            && in[DP_ASYNC_DSSS_RX_TRACKING] > 50);
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      free (got[k].strobe);
      dp_tlm_destroy (t[k]);
    }
}

/* A restore loses no record, moves none and tells none twice: a life is run
 * once whole and once restored after every push of less than a period, so that
 * a push ends on every part of one, and after every single sample from the one
 * the refine decides on to the hand-over. Sabotage: the sample of the estimate
 * kept in the receiver and not taken from its state's counts -> ".ref_fine.*"
 * elsewhere, red; it one sample early or late in both runs -> red; the
 * status's periods from the restore's own sample on -> the search's records
 * missing, red. */
static int
_test_tlm_restored_places (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_LO;
  const size_t    push = 4096, n = (size_t)(1.2 * fs) / push * push;
  float _Complex *x = _pl_life (code, fc, n, (size_t)(0.9 * fs), n, push);
  DP_REQUIRE (x);
  dp_tlm_t *t[2] = { dp_tlm_create (1 << 16), dp_tlm_create (1 << 16) };
  pl_recs_t got[2];
  dp_ccsds_415_rx_t a;
  DP_REQUIRE (_pl_run (_ep_rx (code, fc, 0.1, true, &a), x, n, 0, NAN, 0.0,
                       0.0, _pl_whole, 0, 0, 0, t[0], &got[0])
              == 0);
  dp_async_dsss_receiver_state_t *rx[2]
      = { _ep_rx (code, fc, 0.1, true, &a), _ep_rx (code, fc, 0.1, true, &a) };
  DP_REQUIRE (rx[0] && rx[1]);
  const size_t fine = _pl_next (
      &got[0], 0, dp_tlm_probe_id (t[0], "rx.ref_fine.hz"), UINT64_MAX);
  DP_REQUIRE (fine < got[0].n);
  const uint64_t from = got[0].r[fine].n;
  const uint64_t began
      = _pl_state_on (t[0], &got[0], DP_ASYNC_DSSS_RX_REFINING, 0);
  const uint64_t track
      = _pl_state_on (t[0], &got[0], DP_ASYNC_DSSS_RX_TRACKING, 0);
  DP_REQUIRE (track != UINT64_MAX && track >= from && track - from < 4096);
  /* Both runs place the estimate by one rule, so it is held here to records
     that do not: whole periods after the refine began, and in the one its last
     sum closed in. */
  const int id_fill = dp_tlm_probe_id (t[0], "rx.ref_fine.fill");
  uint64_t  sum     = 0;
  for (size_t i = 0; i < got[0].n && got[0].r[i].n <= track; i++)
    if ((int)got[0].r[i].probe == id_fill)
      sum = got[0].r[i].n;
  DP_CHECK (sum > began && from > began);
  DP_CHECK_MSG ((from - began) % rx[0]->tsamps == 0 && sum <= from
                    && from - sum < rx[0]->tsamps,
                "the estimate is on its last period's last sample");
  const uint64_t one[2] = { from - 2, track + 2 };
  size_t         in[8];
  DP_REQUIRE (_pl_restored (rx, x, n, one, 2999, 1, t[1], &got[1], in) == 0);
  _pl_restored_same ("a life", t, got, in);
  free (x);
  return 0;
}

/* What waits is only the state's own: right after a change into a state whose
 * status waits, the periods before the change have been told, and a restore
 * does not tell them again. Restored after every sample from a release a few
 * samples past a period's start, less than the search holds back, to the end
 * of the next period; and through the first ten periods of a refine whose
 * estimator is CarrierAcquisition, which holds back more than two. The release
 * is put there by the hold: the receiver takes whole samples a period, so each
 * period more moves the release by the difference.
 * Sabotage: the whole wait due after a restore, whenever the state began ->
 * records told twice in both, red. */
static int
_test_tlm_restored_after_a_change (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double    fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_HI;
  const double    period = 1023.0 * fs / dp_ccsds_415_chip_rate (fc);
  const size_t    push = 4096, n = (size_t)(2.0 * fs) / push * push;
  float _Complex *x = _pl_life (code, fc, n, (size_t)(0.9 * fs), n, push);
  DP_REQUIRE (x);
  dp_ccsds_415_rx_t a;
  dp_tlm_t         *t[2] = { NULL, NULL };
  pl_recs_t         got[2];
  size_t            in[8], wait = 0;
  uint64_t          one[2] = { 0, 0 };
  double            past = INFINITY, hold = 0.1, took = 0.0;
  for (int k = 0; k < 3 && !(past >= 2.0 && past + 2.0 < (double)wait); k++)
    {
      if (k)
        {
          const double more = took - period,
                       by   = more > 0.0 ? 5.0 - past : past - 5.0;
          hold += floor (fmod (by + period, period) / fabs (more)) * took / fs;
          free (got[0].r);
          dp_tlm_destroy (t[0]);
        }
      dp_async_dsss_receiver_state_t *rx[2]
          = { _ep_rx (code, fc, hold, true, &a),
              _ep_rx (code, fc, hold, true, &a) };
      DP_REQUIRE (rx[0] && rx[1]);
      wait = rx[0]->srch_hist_cap;
      took = (double)rx[0]->tsamps;
      t[0] = dp_tlm_create (1 << 16);
      DP_REQUIRE (_pl_restored (rx, x, n, one, 65536, 0, t[0], &got[0], in)
                  == 0);
      const uint64_t track
          = _pl_state_on (t[0], &got[0], DP_ASYNC_DSSS_RX_TRACKING, 0);
      DP_REQUIRE (track != UINT64_MAX);
      const uint64_t gone
          = _pl_state_on (t[0], &got[0], DP_ASYNC_DSSS_RX_SEARCHING, track);
      DP_REQUIRE (gone != UINT64_MAX);
      /* The first sample of the search is the one after the release's. */
      past   = fmod ((double)gone + 1.0, period);
      one[0] = one[1] = 0;
      if (past >= 2.0 && past + 2.0 < (double)wait)
        {
          one[0] = gone;
          one[1] = gone + (uint64_t)(2.0 * period);
        }
    }
  printf ("  a release %.1f samples past a period's start, a hold of %.3f s, "
          "and %zu wait\n",
          past, hold, wait);
  DP_REQUIRE (one[0]);
  {
    dp_async_dsss_receiver_state_t *rx[2]
        = { _ep_rx (code, fc, hold, true, &a),
            _ep_rx (code, fc, hold, true, &a) };
    t[1] = dp_tlm_create (1 << 16);
    DP_REQUIRE (_pl_restored (rx, x, n, one, 2999, 1, t[1], &got[1], in) == 0);
    _pl_restored_same ("a release", t, got, in);
  }
  free (x);

  const size_t te  = 28;
  const double cn0 = 70.0, rate = 4.0e6, sym = 35714.29;
  double      *data;
  size_t       m;
  dp_dsss_capture (CODE7, 7, 4, rate, rate / sym, 2000.0, cn0, 400, te * 5 + 3,
                   7, &x, &m, &data);
  one[0] = one[1] = 0;
  for (int k = 0; k < 2; k++)
    {
      dp_async_dsss_receiver_state_t *rx[2]
          = { _searching_rx_est (0, cn0, sym, 0.0, false),
              _searching_rx_est (0, cn0, sym, 0.0, false) };
      DP_REQUIRE (rx[0] && rx[1] && !rx[0]->fine_on);
      wait = rx[0]->refine_hist_cap;
      t[k] = dp_tlm_create (1 << 18);
      DP_REQUIRE (
          _pl_restored (rx, x, m, one, k ? 17 : 65536, k, t[k], &got[k], in)
          == 0);
      const uint64_t began
          = _pl_state_on (t[k], &got[k], DP_ASYNC_DSSS_RX_REFINING, 0);
      DP_REQUIRE (began != UINT64_MAX);
      one[0] = began;
      one[1] = began + 10 * te;
    }
  DP_CHECK_MSG (wait > 2 * te, "more than two periods wait");
  size_t probes = 0, records = 0;
  _pl_same (t, got, UINT64_MAX, 1, &probes, &records);
  printf ("  restored, a refine without the fine estimate: %zu records of %zu "
          "probes, %zu wait\n",
          records, probes, wait);
  DP_CHECK (probes > 15 && records > 5000
            && in[DP_ASYNC_DSSS_RX_REFINING] > 50);
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      dp_tlm_destroy (t[k]);
    }
  free (x);
  free (data);
  return 0;
}

/* The refine whose estimator is CarrierAcquisition, which the 415.1 receiver
 * does not build: each ".ref.*" record is on the last sample of the code
 * period that brought its block, whatever the cut. Sabotages: on the call's
 * first sample -> red against the other cut; on the period's first -> red. */
static int
_test_tlm_refine_places (void)
{
  const size_t    te = 28, first = 11;
  const double    cn0 = 70.0, fs = 4.0e6, sym = 35714.29;
  float _Complex *x;
  size_t          n;
  double         *data;
  /* The chip under the first sample is 0 past the silence. */
  dp_dsss_capture (CODE7, 7, 4, fs, fs / sym, 2000.0, cn0, 400, te * 5 + 3, 7,
                   &x, &n, &data);
  const size_t from = te * 5 + 3 - first;
  dp_tlm_t    *t[2] = { dp_tlm_create (1 << 18), dp_tlm_create (1 << 18) };
  pl_recs_t    got[2];
  for (int k = 0; k < 2; k++)
    DP_REQUIRE (_pl_run (_searching_rx_est (0, cn0, sym, 0.0, false), x + from,
                         n - from, first, 0.0, 2000.0, cn0,
                         k ? _pl_uneven : _pl_whole, 0, 0, 0, t[k], &got[k])
                == 0);
  size_t probes = 0, records = 0;
  _pl_same (t, got, UINT64_MAX, 0, &probes, &records);
  const int id  = dp_tlm_probe_id (t[0], "rx.ref.stat");
  size_t    ref = 0, off = 0;
  DP_REQUIRE (id >= 0);
  for (size_t i = 0; i < got[0].n; i++)
    if ((int)got[0].r[i].probe == id)
      {
        ref++;
        off += (got[0].r[i].n - first) % te != te - 1;
      }
  printf ("  the refine's places: %zu records of %zu probes; %zu of the "
          "estimator's, %zu off a period's end\n",
          records, probes, ref, off);
  DP_CHECK (ref > 0 && off == 0 && probes > 15);
  for (int k = 0; k < 2; k++)
    {
      free (got[k].r);
      free (got[k].strobe);
      dp_tlm_destroy (t[k]);
    }
  free (x);
  free (data);
  return 0;
}

/* The receiver's symbol lock is the demodulator's, so a record of the one is a
 * record of the other: the same sample, the same value. Also where one code
 * period closes two symbols, on two of its partials, which a push of the
 * timing loop's rate brings about here. Sabotage: record a period's symbols
 * after it, all at once -> red, both land on the last one's sample. */
static int
_test_tlm_two_symbols_in_a_period (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const double      fs = DP_CCSDS_415_FS, fc = DP_CCSDS_415_FC_LO, sf = 1023.0;
  const size_t      push = 4096, n = (size_t)(0.4 * fs) / push * push;
  dp_air_emitter_t  e = dp_s415_emitter (code, fc, 1200.0, 0.0, 60.0,
                                         DP_S415_START_ON_EDGE, 79u);
  dp_air_t          air;
  dp_ccsds_415_rx_t a;
  dp_async_dsss_receiver_state_t *rx = _ep_rx (code, fc, 0.0, false, &a);
  dp_tlm_t                       *t  = dp_tlm_create (1 << 16);
  float _Complex                 *z  = malloc (push * sizeof *z),
                 *out                = malloc (push * sizeof *out);
  dp_tlm_rec_t *rec                  = malloc ((1u << 16) * sizeof *rec);
  DP_REQUIRE (rx && t && z && out && rec);
  DP_REQUIRE (dp_air_init (&air, &e, 1, fs, NAN, 4242u, push));
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  DP_REQUIRE (dp_air_next (&air, z, push));
  (void)dp_async_dsss_receiver_steps (rx, z, push, out, push);
  const dp_air_truth_t on = dp_air_truth (&air, 0, push);
  DP_REQUIRE (dp_async_dsss_receiver_seed (rx, fmod (on.code_chips + sf, sf),
                                           on.car_hz, 60.0)
              == DP_OK);
  const int id_a = dp_tlm_probe_id (t, "rx.sym.lock");
  const int id_b = dp_tlm_probe_id (t, "rx.demod.lock");
  const int id_p = dp_tlm_probe_id (t, "rx.coast");
  DP_REQUIRE (id_a >= 0 && id_b >= 0 && id_p >= 0);
  size_t n_lock = 0, differ = 0, twos = 0, uneven = 0;
  for (size_t at = push, k = 0; at < n; at += push, k++)
    {
      DP_REQUIRE (dp_air_next (&air, z, push));
      dp_tlm_set_now (t, at);
      /* A tenth of a symbol faster each symbol, for some twenty of them. */
      const double kick = 0.1;
      const int    now = k == 600, back = k == 616;
      if (now || back)
        {
          DP_REQUIRE (dp_async_dsss_receiver_get_tracking (rx));
          rx->rx->l.timing.lf.integ += now ? kick : -kick;
        }
      (void)dp_async_dsss_receiver_steps (rx, z, push, out, push);
      const size_t got = dp_tlm_read (t, 1u << 16, rec, 1u << 16);
      uint64_t     sa[64], sb[64];
      float        va[64], vb[64];
      size_t       na = 0, nb = 0;
      for (size_t i = 0; i < got; i++)
        {
          DP_REQUIRE (na < 64 && nb < 64);
          if ((int)rec[i].probe == id_a)
            sa[na] = rec[i].n, va[na++] = rec[i].value;
          if ((int)rec[i].probe == id_b)
            sb[nb] = rec[i].n, vb[nb++] = rec[i].value;
        }
      uneven += na != nb;
      for (size_t i = 0; i < na && i < nb; i++, n_lock++)
        differ += sa[i] != sb[i] || va[i] != vb[i];
      for (size_t i = 0; i < got; i++)
        if ((int)rec[i].probe == id_p)
          {
            size_t in = 0;
            for (size_t q = 0; q < nb; q++)
              in += sb[q] >= rec[i].n && sb[q] < rec[i].n + rx->tsamps;
            twos += in >= 2;
          }
    }
  printf ("  symbol lock: %zu records, %zu differ from the demodulator's; %zu "
          "periods closed two\n",
          n_lock, differ, twos);
  DP_CHECK (n_lock > 500 && differ == 0 && uneven == 0);
  DP_CHECK_MSG (twos > 0, "the case arose");
  free (rec);
  free (out);
  free (z);
  dp_tlm_destroy (t);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  return 0;
}

static int
_test_tlm_epoch_axis (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  ep_run_t r, o;
  DP_REQUIRE (_ep_run (code, EP_MAX_PUSH, &r) == 0);
  DP_REQUIRE (_ep_run (code, 4096, &o) == 0);

  size_t n_ep = 0, odd = 0, n_ref = 0, n_trk = 0, late = 0;
  size_t code_e = 0, trk_ep = 0, order = 0;
  size_t in_ep = 0, bad_k = 0, n_fill = 0, bad_fill = 0;
  size_t decided = 0, fell = 0, bad_dwell = 0, dwells = 0;
  size_t held = 0, moved = 0, measured = 0, away_ep = 0;
  double last_n = 0.0, last_t = -INFINITY, worst_ref = 0.0, worst_trk = 0.0;
  double fill = 0.0, afill = 0.0, f_held = NAN, step = 0.0;
  double hz = NAN, snr = NAN, thr = NAN;
  int    coast = 0;
  for (size_t j = 0; j < r.n_recs; j++)
    {
      const int    p = (int)r.recs[j].probe;
      const double v = (double)r.recs[j].value;
      if (p == r.id_n)
        {
          /* The first close of the refine, and of the tracking. */
          const int first = (n_fill == 1 && !code_e) || (code_e && !trk_ep);
          odd += n_ep && !first && v != last_n + 1.0;
          DP_CHECK (v >= last_n && v <= last_n + 2.0);
          last_n         = v;
          const double t = (double)r.recs[j].n;
          late += t <= last_t;
          last_t           = t;
          const double off = fabs (r.truth[n_ep++]);
          /* Refining: from the first sum on. Tracking: past the pull-in, a
             tenth of a second, and before the cut. */
          if (code_e == 0 && n_fill > 0 && !isnan (off))
            {
              n_ref++;
              worst_ref = fmax (worst_ref, off);
            }
          if (t > (double)r.track_at + 0.1 * DP_CCSDS_415_FS
              && t < (double)r.cut_at)
            {
              n_trk++;
              worst_trk = fmax (worst_trk, off);
            }
          if (code_e)
            {
              trk_ep++;
              order += code_e < trk_ep;
              /* The group ends here unless another close follows. */
              order += code_e != trk_ep
                       && !(j + 1 < r.n_recs
                            && (int)r.recs[j + 1].probe == r.id_n);
            }
          bad_k += n_fill && !code_e && in_ep != (size_t)r.fine_k;
          in_ep = 0;
          away_ep += coast;
        }
      else if (p == r.id_code_e)
        code_e++;
      else if (p == r.id_i)
        in_ep++;
      else if (p == r.id_fill)
        {
          n_fill++;
          bad_fill += !(v > fill);
          fill = v;
        }
      else if (p == r.id_hz)
        hz = v;
      else if (p == r.id_snr)
        snr = v;
      else if (p == r.id_thr)
        thr = v;
      else if (p == r.id_stat)
        decided++;
      else if (p == r.id_afill)
        {
          DP_CHECK (v >= 0.0 && v < 1.0);
          bad_dwell += (v < afill) != (decided > 0);
          fell += v < afill;
          dwells += decided;
          decided = 0;
          afill   = v;
        }
      else if (p == r.id_coast)
        {
          coast = v == 1.0;
          if (!coast)
            {
              f_held = NAN;
              step   = 0.0;
            }
        }
      else if (p == r.id_car_f && coast)
        {
          held++;
          if (!isnan (f_held))
            {
              /* Third order: it goes on at the rate it holds. This carrier
                 stands still, so that rate is what the noise left and an
                 epoch moves it by less than one step of the record's float,
                 7.3e-12: always one way, and never two steps at once. */
              const double st = v - f_held;
              if (step == 0.0)
                step = st;
              moved += st * step < 0.0 || fabs (st) > 1e-11;
            }
          f_held = v;
        }
      else if (p == r.id_car_e && coast)
        measured++;
    }
  const double run = (double)r.end / r.period;
  printf ("  epochs: %zu, last number %.0f of %.2f nominal periods run, %zu "
          "not one more; %zu refining to %.3f chip, %zu tracking to %.3f\n",
          n_ep, last_n, run, odd, n_ref, worst_ref, n_trk, worst_trk);
  printf ("  refine: %.4f Hz %.4f dB thr %.4f recorded, %.4f %.4f %.4f from "
          "the sums; %zu epochs of %d\n",
          hz, snr, thr, r.re_hz, r.re_snr, r.re_thr, n_fill, r.fine_k);
  printf ("  coast: %zu epochs, %zu frequencies; search: %zu dwells, %zu "
          "falls\n",
          away_ep, held, dwells, fell);
  /* The grid follows the emitter's code, 1200 Hz on 2.8 GHz: 0.002 of a
     period over this run. The seed and the hand-over may each move it by
     one, and up to 0.5 is open at the end. */
  DP_CHECK_MSG (fabs (last_n - run) <= 2.6, "the count is the time run");
  DP_CHECK_MSG (odd == 0 && late == 0, "one more an epoch but at a start");
  DP_CHECK_MSG (n_ref > 500 && worst_ref < 0.5, "refining, on the code");
  /* On the sample: a whole one, 0.36 of a chip here, is what rounds. */
  DP_CHECK_MSG (n_trk > 500 && worst_trk < 0.5, "tracking, on the code");
  DP_CHECK_MSG (order == 0 && trk_ep > 2000, "an epoch closes its group");
  DP_CHECK_MSG (bad_k == 0, "fine.k sums an epoch");
  DP_CHECK_MSG (bad_fill == 0 && fill == 1.0, "the dwell fills to 1");
  DP_CHECK_NEAR (hz, r.re_hz, 0.01);
  DP_CHECK_NEAR (snr, r.re_snr, 0.01);
  DP_CHECK_NEAR (thr, r.re_thr, 1e-4);
  DP_CHECK_MSG (dwells > 0 && fell > 0 && bad_dwell == 0,
                "the fill falls with a dwell");
  DP_CHECK_MSG (away_ep > 200 && held == away_ep && moved == 0
                    && measured == 0,
                "a coast reports what is held, moving at its rate");

  /* The other push size: the same epochs, but for the last push. */
  size_t a = 0, b = 0, same = 0, differ = 0;
  for (;; a++, b++)
    {
      while (a < r.n_recs && (int)r.recs[a].probe != r.id_n)
        a++;
      while (b < o.n_recs && (int)o.recs[b].probe != o.id_n)
        b++;
      if (a >= r.n_recs || b >= o.n_recs)
        break;
      if (r.recs[a].value == o.recs[b].value && r.recs[a].n == o.recs[b].n)
        same++;
      else
        differ++;
    }
  printf ("  epochs at another push: %zu the same, %zu not\n", same, differ);
  DP_CHECK (differ == 0 && same > n_ep - 20);
  _ep_run_free (&r);
  _ep_run_free (&o);
  return 0;
}

/* A probe observes; it decides nothing. One capture at the 415.1-B-1 point
 * into three receivers: one with no telemetry, one with every probe attached
 * from the start, and one attached in mid-track, detached there, and attached
 * again while it coasts. The emitter comes on in noise, is found by the
 * search, refined and tracked, leaves for PR_AWAY_S and returns before the
 * release clock runs out, then leaves for good, so that the receiver releases
 * and searches again. After every push the symbols and the flags are the same
 * bytes, and at each change of stage, coast or attachment and at the end so is
 * the whole state. Both 415 carriers.
 *
 * Each stage is required to have been reached, and every probe attached from
 * the start to have written a record: this is the one run that has every
 * stage in it, so a probe silent here is one nobody will ever see move.
 *
 * Sabotages, each a probe that writes into the loop it reads, and red here:
 * the code loop's steer set storing its kp * e into last_error -> the state;
 * the ".coast" emit adding to the carrier's held frequency -> the state in
 * the coast; one count of its NCO's phase there -> the symbols; the attach
 * zeroing the code loop's integrator -> the symbols of the receiver attached
 * in mid-track, and not those of the one attached from the start. And a probe
 * registered and never emitted, ".release" say -> its name. */
#define PR_TRACK_S 0.30 /* tracked before the first absence */
#define PR_AWAY_S 0.05
#define PR_BACK_S 0.10
#define PR_LOST_S 0.15  /* over PR_AWAY_S, so the first absence is coasted */
#define PR_AFTER_S 0.15 /* searching again, for more than one look */
#define PR_PUSH 4096u
#define PR_N 3

/* Every flag the receiver publishes, in one word. */
static unsigned
_pr_flags (const dp_async_dsss_receiver_state_t *rx)
{
  const int f[] = { dp_async_dsss_receiver_get_tracking (rx),
                    dp_async_dsss_receiver_get_refining (rx),
                    dp_async_dsss_receiver_get_lost (rx),
                    dp_async_dsss_receiver_get_locked (rx),
                    dp_async_dsss_receiver_get_symbol_locked (rx),
                    dp_async_dsss_receiver_get_code_locked (rx),
                    dp_async_dsss_receiver_get_polarity_known (rx) };
  unsigned  w   = 0;
  for (size_t i = 0; i < sizeof f / sizeof f[0]; i++)
    w |= (unsigned)(f[i] != 0) << i;
  return w;
}

/* The records a probe emitted: 0 too for a name nothing registered, which
 * _tlm_emitted() gives as UINT64_MAX. */
static uint64_t
_pr_emitted (const dp_tlm_t *t, const char *name)
{
  const uint64_t n = _tlm_emitted (t, name);
  return n == UINT64_MAX ? 0 : n;
}

static int
_probes_change_nothing_at (const uint8_t *code, double fc)
{
  const double                    fs = DP_CCSDS_415_FS,
                                  cn0 = dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST);
  dp_ccsds_415_rx_t               a;
  dp_async_dsss_receiver_state_t *rx[PR_N];
  dp_tlm_t                       *t[PR_N];
  float _Complex                 *out[PR_N];
  for (int k = 0; k < PR_N; k++)
    {
      rx[k]  = _ep_rx (code, fc, PR_LOST_S, true, &a);
      t[k]   = k ? dp_tlm_create (1 << 16) : NULL;
      out[k] = malloc (PR_PUSH * sizeof *out[k]);
      DP_REQUIRE (rx[k] && out[k] && (t[k] || !k));
    }
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx[1], t[1], "rx", 1)
              == DP_OK);
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, 1200.0, 0.0, cn0, DP_S415_START_DRAWN, 79u);
  dp_air_t         air;
  dp_awgn_state_t *g = dp_awgn_create (
      4102u,
      dp_awgn_amplitude_for_snr ((float)(cn0 - 10.0 * log10 (fs)), 1.0f));
  float _Complex *x   = malloc (PR_PUSH * sizeof *x);
  float _Complex *z   = malloc (PR_PUSH * sizeof *z);
  dp_tlm_rec_t   *rec = malloc ((1u << 16) * sizeof *rec);
  DP_REQUIRE (g && x && z && rec
              && dp_air_init (&air, &e, 1, fs, NAN, 0u, PR_PUSH));

  const uint64_t on = (uint64_t)(EP_ALONE_S * fs);
  uint64_t       at = 0, cut = UINT64_MAX, back = UINT64_MAX, off = UINT64_MAX;
  uint64_t       end = UINT64_MAX, looks = 0;
  size_t         n_syms = 0, n_blobs = 0;
  int            step = 0, was = rx[0]->state, refined = 0;
  int            coasting = 0, coasted = 0;
  while (at < end && at < (uint64_t)(3.0 * fs))
    {
      /* The third receiver's attachments, each between two calls. */
      int turned = 0;
      if (cut != UINT64_MAX)
        {
          const double   tr     = PR_TRACK_S * fs;
          const uint64_t on_at  = cut - (uint64_t)(tr * 2.0 / 3.0);
          const uint64_t off_at = cut - (uint64_t)(tr / 3.0);
          if ((step == 0 && at >= on_at) || (step == 1 && at >= off_at)
              || (step == 2 && coasting))
            {
              DP_REQUIRE_MSG (rx[2]->state == DP_ASYNC_DSSS_RX_TRACKING,
                              "attached and detached in mid-track");
              dp_tlm_t *to = step == 1 ? NULL : t[2];
              DP_REQUIRE (
                  dp_async_dsss_receiver_set_telemetry (rx[2], to, "rx", 1)
                  == DP_OK);
              step++;
              turned = 1;
            }
        }
      DP_REQUIRE (dp_air_next (&air, x, PR_PUSH));
      dp_awgn_generate (g, PR_PUSH, z, PR_PUSH);
      for (size_t i = 0; i < PR_PUSH; i++)
        if (at + i >= on && at + i < off && !(at + i >= cut && at + i < back))
          z[i] += x[i];
      size_t    n[PR_N];
      const int coast_was = coasting;
      for (int k = 0; k < PR_N; k++)
        {
          if (t[k])
            dp_tlm_set_now (t[k], at);
          n[k] = dp_async_dsss_receiver_steps (rx[k], z, PR_PUSH, out[k],
                                               PR_PUSH);
          /* Drained, so every emit writes a record. */
          const size_t got
              = t[k] ? dp_tlm_read (t[k], 1u << 16, rec, 1u << 16) : 0;
          const int id = k == 1 ? dp_tlm_probe_id (t[k], "rx.coast") : -1;
          for (size_t j = 0; id >= 0 && j < got; j++)
            if ((int)rec[j].probe == id)
              coasting = rec[j].value != 0.0f;
        }
      at += PR_PUSH;
      n_syms += n[0];
      const int now = rx[0]->state;
      refined |= now == DP_ASYNC_DSSS_RX_REFINING;
      coasted |= coasting;
      const int look = turned || now != was || coasting != coast_was;
      for (int k = 1; k < PR_N; k++)
        {
          DP_REQUIRE_MSG (n[k] == n[0]
                              && memcmp (out[k], out[0], n[0] * sizeof *out[0])
                                     == 0,
                          k == 1 ? "every probe attached: the same symbols"
                                 : "attached in mid-track: the same symbols");
          DP_REQUIRE_MSG (_pr_flags (rx[k]) == _pr_flags (rx[0]),
                          "the same flags");
          if (look)
            DP_REQUIRE (_same_blob (rx[k], rx[0], "the same state") == 0);
        }
      n_blobs += (size_t)look;
      if (cut == UINT64_MAX && now == DP_ASYNC_DSSS_RX_TRACKING)
        {
          cut  = at + (uint64_t)(PR_TRACK_S * fs);
          back = cut + (uint64_t)(PR_AWAY_S * fs);
          off  = back + (uint64_t)(PR_BACK_S * fs);
        }
      else if (cut != UINT64_MAX && at < off)
        DP_REQUIRE_MSG (now == DP_ASYNC_DSSS_RX_TRACKING,
                        "the first absence is coasted, not released");
      if (at > off && end == UINT64_MAX && was == DP_ASYNC_DSSS_RX_TRACKING
          && now == DP_ASYNC_DSSS_RX_SEARCHING)
        {
          end   = at + (uint64_t)(PR_AFTER_S * fs);
          looks = _pr_emitted (t[1], "rx.acq.stat");
        }
      was = now;
    }
  printf ("  probes change nothing, %.1f GHz: %zu symbols, %zu whole states, "
          "%.2f s\n",
          fc / 1e9, n_syms, n_blobs, (double)at / fs);
  DP_CHECK_MSG (end != UINT64_MAX && at >= end, "released, and searching");
  DP_CHECK (refined && coasted && step == 3 && n_syms > 500);
  for (uint32_t i = 0; i < t[1]->n_probes; i++)
    DP_CHECK_MSG (t[1]->probes[i].emitted > 0, t[1]->probes[i].name);
  DP_CHECK (looks > 0);
  DP_CHECK_MSG (_pr_emitted (t[1], "rx.acq.stat") > looks,
                "the search after the release decided too");
  DP_CHECK (_pr_emitted (t[2], "rx.code.steer.e") > 0);
  DP_CHECK (dp_tlm_dropped (t[1]) == 0 && dp_tlm_dropped (t[2]) == 0);
  for (int k = 1; k < PR_N; k++)
    DP_CHECK (_same_blob (rx[k], rx[0], "the same state at the end") == 0);
  for (int k = 0; k < PR_N; k++)
    {
      dp_async_dsss_receiver_destroy (rx[k]);
      dp_tlm_destroy (t[k]);
      free (out[k]);
    }
  dp_awgn_destroy (g);
  dp_air_free (&air);
  free (rec);
  free (x);
  free (z);
  return 0;
}

static int
_test_telemetry_moves_no_output (void)
{
  uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  DP_CHECK (_probes_change_nothing_at (code, DP_CCSDS_415_FC_LO) == 0);
  DP_CHECK (_probes_change_nothing_at (code, DP_CCSDS_415_FC_HI) == 0);
  return 0;
}

typedef struct
{
  uint32_t nco;
  double   chip, hz;
  uint64_t state_samples, down, in;
  size_t   carry;
} same_end_t;

/* The release and the search after it fall on the same input sample however
 * the input is cut into calls. The signal, 60 ms of nothing against a 20 ms
 * hold, and the signal again: fed a period at a time, in calls of 1,000 and
 * of 4,096 samples, and all at once, the symbols are the same to the bit, and
 * so is where each receiver ends (its blob is not compared: a search that is
 * over leaves its own buffers cut as the calls were). The last has the whole
 * release and the second hand-over inside one call.
 *
 * Then a flag inside a long call: cuts of 6 ms with the signal back between
 * them, against the same 20 ms. They add to more than the hold time, but no
 * loss is that long, so nothing is let go, however long the call.
 *
 * Every code period's number, ".epoch.n", and the sample it is on are the same
 * too, through the release: the count starts over where the signal was let
 * go, not where the call ended.
 * Sabotage: the clock read once a call, by the call's length -> both red; the
 * count started over at the call's end -> the first red. */
static int
_test_a_release_falls_on_one_sample (int flicker)
{
  enum
  {
    N_REC = 1 << 18
  };
  const size_t    sf = 7, spc = 4, te = sf * spc, n_sym = 3000;
  const double    fs = 4.0e6, sym_rate = 35714.29, cn0 = 70.0;
  float _Complex *x;
  size_t          n;
  double         *data;
  dp_dsss_capture (CODE7, sf, spc, fs, fs / sym_rate, 0.0, cn0, n_sym,
                   te * 5 + 3, 7, &x, &n, &data);
  const size_t    off = (size_t)(0.06 * fs), len = 2 * n + off;
  float _Complex *y    = malloc (len * sizeof *y);
  float _Complex *z    = _noise_tail (off, fs, cn0, 31);
  size_t          used = len;
  if (flicker)
    {
      const size_t cut = (size_t)(0.006 * fs), on = (size_t)(0.008 * fs);
      used = n;
      memcpy (y, x, n * sizeof *y);
      for (size_t at = (size_t)(0.02 * fs); at + cut + on < n; at += cut + on)
        memcpy (y + at, z, cut * sizeof *y);
    }
  else
    {
      memcpy (y, x, n * sizeof *y);
      memcpy (y + n, z, off * sizeof *y);
      memcpy (y + n + off, x, n * sizeof *y);
    }
  const size_t    calls[4] = { te, 1000, 4096, used };
  float _Complex *ref      = NULL;
  size_t          n_ref    = 0;
  same_end_t      end      = { 0 };
  dp_tlm_rec_t   *rec      = malloc (N_REC * sizeof *rec);
  dp_tlm_rec_t   *ep       = malloc (N_REC * sizeof *ep);
  size_t          n_ep     = 0;
  DP_REQUIRE (rec != NULL && ep != NULL);
  for (int k = 0; k < 4; k++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx (cn0, sym_rate, 0.02, true);
      dp_tlm_t *t = dp_tlm_create (N_REC);
      DP_REQUIRE (rx != NULL && t != NULL);
      /* Every record of this one, and only the first of any other. */
      DP_REQUIRE (
          dp_async_dsss_receiver_set_telemetry (rx, t, "rx", UINT32_MAX)
          == DP_OK);
      DP_REQUIRE (dp_tlm_set_decim (t, "rx.epoch.n", 1) == DP_OK);
      const int       id_n = dp_tlm_probe_id (t, "rx.epoch.n");
      float _Complex *s    = malloc (used * sizeof *s);
      size_t          m = 0, got = 0;
      DP_REQUIRE (s != NULL);
      for (size_t pos = 0; pos < used; pos += calls[k])
        {
          const size_t take = pos + calls[k] <= used ? calls[k] : used - pos;
          dp_tlm_set_now (t, pos);
          m += dp_async_dsss_receiver_steps (rx, y + pos, take, s + m,
                                             used - m);
        }
      got = dp_tlm_read (t, N_REC, rec, N_REC);
      DP_REQUIRE (got > 0 && got < N_REC && dp_tlm_dropped (t) == 0);
      size_t apart = 0, restarts = 0, n_e = 0;
      for (size_t i = 0; i < got; i++)
        {
          if ((int)rec[i].probe != id_n)
            continue;
          restarts += n_e > 0 && rec[i].value == 1.0f;
          if (k == 0)
            ep[n_e] = rec[i];
          else if (n_e < n_ep)
            apart += rec[i].n != ep[n_e].n || rec[i].value != ep[n_e].value;
          n_e++;
        }
      if (k == 0)
        n_ep = n_e;
      DP_CHECK_EQ_SZ (n_e, n_ep);
      DP_CHECK_EQ_SZ (apart, 0);
      DP_CHECK_EQ_SZ (restarts, flicker ? 0 : 1);
      const dp_async_dsss_receiver_status_t st
          = dp_async_dsss_receiver_status (rx);
      DP_CHECK (st.state == DP_ASYNC_DSSS_RX_TRACKING);
      /* Tracking since the second signal, or since the start of the one. */
      DP_CHECK (flicker ? st.state_samples > n - n / 4 : st.state_samples < n);
      /* Where it ends: the carrier's phase, the place in the code, the clocks
         and the phase of the loss. */
      const same_end_t e
          = { rx->car.nco.phase, st.chip_phase,        st.doppler_hz,
              st.state_samples,  st.both_down_samples, rx->samples_in,
              rx->car_carry_len };
      if (k == 0)
        {
          ref   = s;
          n_ref = m;
          end   = e;
        }
      else
        {
          DP_CHECK (m == n_ref && memcmp (s, ref, m * sizeof *s) == 0);
          DP_CHECK (e.nco == end.nco && e.chip == end.chip && e.hz == end.hz);
          DP_CHECK_EQ_SZ (e.state_samples, end.state_samples);
          DP_CHECK_EQ_SZ (e.down, end.down);
          DP_CHECK (e.in == end.in && e.carry == end.carry);
          free (s);
        }
      dp_async_dsss_receiver_destroy (rx);
      dp_tlm_destroy (t);
    }
  free (rec);
  free (ep);
  free (ref);
  free (x);
  free (y);
  free (z);
  free (data);
  return 0;
}

/* The bound on a call's output counts the hand-overs it can hold: with a
 * release that searches again, one more for every hold time it is long.
 * Without that release, one, whatever the length. */
static int
_test_the_output_bound_counts_the_handovers (void)
{
  const double sym_rate = 35714.29, hold = 0.02;
  size_t       more[2];
  for (int re = 0; re < 2; re++)
    {
      dp_async_dsss_receiver_state_t *rx
          = _searching_rx (70.0, sym_rate, hold, re != 0);
      dp_async_dsss_receiver_state_t *never
          = _searching_rx (70.0, sym_rate, 0.0, false);
      DP_REQUIRE (rx != NULL && never != NULL);
      const size_t len = 5 * (size_t)(rx->fade_hold_samples + 1);
      more[re]         = dp_async_dsss_receiver_steps_max_out (rx, len)
                         - dp_async_dsss_receiver_steps_max_out (never, len);
      if (re)
        DP_CHECK_EQ_SZ (
            more[re],
            5 * ((size_t)ceil ((double)rx->segments * rx->rc->rate) + 1));
      dp_async_dsss_receiver_destroy (rx);
      dp_async_dsss_receiver_destroy (never);
    }
  DP_CHECK_EQ_SZ (more[0], 0);
  return 0;
}

int
main (void)
{
  (void)_test_arg_validation ();
  DP_CHECK (_test_reference_resolves_the_inverted_start () == 0);
  DP_CHECK (_test_reference_readback () == 0);
  DP_CHECK (_test_reference_pi_flip_survives_a_split () == 0);
  DP_CHECK (_test_reference_run_of_ones_is_taken_for_a_window () == 0);
  DP_CHECK (_test_reference_second_detection_resets_the_sign () == 0);
  DP_CHECK (_test_reference_a_loss_takes_the_sign_down () == 0);
  DP_CHECK (_test_tlm_a_fault_shows () == 0);
  DP_CHECK (_test_the_ccsds415_view_is_the_point () == 0);
  DP_CHECK (_test_seed_domain () == 0);
  DP_CHECK (_test_forged_residual_refused () == 0);
  DP_CHECK (_test_handover_holds_the_refined_doppler_to_the_domain () == 0);
  DP_CHECK (_test_refused_hits_round_trips () == 0);
  DP_CHECK (_test_forged_seed_is_refused () == 0);
  (void)_test_acquire_and_decode ();
  (void)_test_handoff_resumes_at_the_hit ();
  (void)_test_handoff_survives_reconfigure_and_restore ();
  (void)_test_give_up_cap ();
  DP_CHECK (_test_spec_ramp_decode () == 0);
  DP_CHECK (_test_symbol_domain () == 0);
  (void)_test_handover_under_clock_offset ();
  (void)_test_clock_offset_decodes_inside_the_allocation ();
  (void)_test_spec_combined_scenario_at_spec_floor ();
  (void)_test_awgn_esn0_floor ();
  (void)_test_accessor_coverage ();
  (void)_test_telemetry_follows_the_loops ();
  (void)_test_telemetry_reaches_the_search ();
  (void)_test_seed_on_searching_flavor ();
  (void)_test_lost_after_switch_off ();
  DP_CHECK (_test_a_release_falls_on_one_sample (0) == 0);
  /* The flag that rises and falls inside a long call. */
  DP_CHECK (_test_a_release_falls_on_one_sample (1) == 0);
  DP_CHECK (_test_the_output_bound_counts_the_handovers () == 0);
  (void)_test_reacquire_after_switch_off ();
  (void)_test_release_clock_ignores_constant_runs ();
  (void)_test_reacquire_is_symbol_lock_alone ();
  DP_CHECK (_test_coast_runs_on_the_integrator () == 0);
  DP_CHECK (_test_what_a_hold_keeps () == 0);
  DP_CHECK (_test_carrier_config_is_a_reject_key () == 0);
  DP_CHECK (_test_a_refused_blob_changes_nothing () == 0);
  DP_CHECK (_test_fine_design () == 0);
  DP_CHECK (_test_the_link_without_precompensation () == 0);
  DP_CHECK (_test_the_carrier_loops_order () == 0);
  DP_CHECK (_test_a_raw_pass_hands_its_rate_over () == 0);
  DP_CHECK (_test_fine_too_costly () == 0);
  DP_CHECK (_test_fine_design_has_a_threshold () == 0);
  DP_CHECK (_test_fine_short_dwells () == 0);
  DP_CHECK (_test_fine_short_dwell_hands_over () == 0);
  DP_CHECK (_test_fine_long_designs () == 0);
  DP_CHECK (_test_fine_every_rate () == 0);
  DP_CHECK (_test_a_refusal_names_its_argument () == 0);
  DP_CHECK (_test_unsized_carrier_lock_is_refused () == 0);
  DP_CHECK (_test_an_older_state_is_refused_whole () == 0);
  DP_CHECK (_test_carrier_design_figures () == 0);
  DP_CHECK (_test_settle_time_is_measured () == 0);
  DP_CHECK (_test_fine_seed_bound () == 0);
  DP_CHECK (_test_refine_lo_restores () == 0);
  DP_CHECK (_test_near_far_levels () == 0);
  DP_CHECK (_test_fine_hands_over () == 0);
  DP_CHECK (_test_refine_keeps_every_dump () == 0);
  DP_CHECK (_test_fine_handover_on_a_ramp () == 0);
  DP_CHECK (_test_fine_start_sample () == 0);
  DP_CHECK (_test_refine_clock_blob () == 0);
  DP_CHECK (_test_strobes_on_the_truth () == 0);
  DP_CHECK (_test_strobes_are_the_streams () == 0);
  DP_CHECK (_test_strobes_after_hours () == 0);
  DP_CHECK (_test_tlm_part_places () == 0);
  DP_CHECK (_test_tlm_places_do_not_drift () == 0);
  DP_CHECK (_test_tlm_life_places () == 0);
  DP_CHECK (_test_tlm_slow_is_the_full_one_sampled () == 0);
  DP_CHECK (_test_tlm_restored_places () == 0);
  DP_CHECK (_test_tlm_restored_after_a_change () == 0);
  DP_CHECK (_test_tlm_refine_places () == 0);
  DP_CHECK (_test_tlm_two_symbols_in_a_period () == 0);
  DP_CHECK (_test_tlm_epoch_axis () == 0);
  DP_CHECK (_test_telemetry_moves_no_output () == 0);
  (void)_test_reacquire_clock_restarts_on_lock ();
  (void)_test_configure_chain_raw_keeps_the_carrier ();
  (void)_test_configure_chain_raw_keeps_the_phase ();
  (void)_test_refine_stops_at_its_decision ();
  (void)_test_refine_min_blocks_travels ();
  (void)_test_a_handoff_that_never_locks_is_released ();
  (void)_test_plain_clock_restarts_on_a_flag ();
  (void)_test_symbol_lock_detector_symbol_by_symbol ();
  (void)_test_emission_by_state ();
  DP_CHECK (_test_output_capacity () == 0);
  DP_CHECK (_test_held_symbols_round_trip () == 0);
  DP_CHECK (_test_a_grid_change_waits_for_the_store () == 0);
  DP_CHECK (_test_differential_does_not_change_the_symbols () == 0);
  (void)_test_the_settle_hold ();
  (void)_test_locked_is_all_five ();
  (void)_test_locked_is_a_statement_at_cn0 ();
  (void)_test_one_flag_down_is_a_degrade ();
  (void)_test_refine_dwell_floor ();
  (void)_test_seeded_blob_round_trip ();
  (void)_test_carry_tail_is_zeros ();
  (void)_test_status_record ();
  DP_CHECK (_test_tlm_lifecycle_probes () == 0);
  DP_CHECK (_test_tlm_searching_and_refused () == 0);
  DP_CHECK (_test_tlm_names_documented () == 0);
  DP_CHECK (_test_lock_rules () == 0);
  DP_CHECK (_test_tlm_in_situ_probes () == 0);
  DP_CHECK (_test_slow_time_depth_from_physical_inputs () == 0);
  DP_CHECK (_test_search_threads_default () == 0);
  DP_CHECK (_test_create_warms_the_search () == 0);
  DP_CHECK (_test_threads_change_nothing_but_cost () == 0);
  DP_CHECK (_test_fine_estimate_takes_the_threads () == 0);
  DP_CHECK (_test_dwells_start_on_the_block_grid () == 0);
  DP_CHECK (_test_depth_finds_what_one_epoch_misses () == 0);
  DP_CHECK (_test_ranks_and_exclusions_split_two_signals () == 0);
  DP_CHECK (_test_near_far_range_holds_with_many_signals () == 0);
  DP_CHECK (_test_two_emitters_sidelobes_stack () == 0);
  DP_CHECK (_test_rank_and_exclusions_domain_and_blob () == 0);
  DP_CHECK (_test_one_signal_holds_one_rank () == 0);
  DP_CHECK (_test_sidelobe_verdict_needs_few_rows () == 0);
  DP_CHECK (_test_ranked_search_takes_no_sidelobe () == 0);
  DP_CHECK (_test_refining_reports_the_seed_phase () == 0);
  DP_CHECK (_test_nested_trace_version_refused () == 0);
  DP_CHECK (_test_pooled_and_search_only () == 0);
  DP_CHECK (_test_picks_and_exclusions_carry () == 0);
  DP_CHECK (_test_resampled_search_hands_off_into_its_history () == 0);
  DP_CHECK (_test_a_long_search_takes_a_signal_as_a_fresh_one () == 0);
  DP_CHECK (_test_chunking_changes_nothing () == 0);
  DP_CHECK (_test_no_refine_hands_over_the_search_doppler () == 0);
  DP_CHECK (_test_no_refine_hands_over_at_the_seed () == 0);
  DP_CHECK (_test_carrier_bn_follows_the_loop_snr_rule () == 0);
  DP_CHECK (_test_no_refine_needs_a_deep_search () == 0);
  DP_CHECK (_test_handover_round_trips () == 0);
  DP_CHECK (_test_ring_blob_rejects () == 0);
  DP_CHECK (_test_fallback_is_chunk_invariant () == 0);
  DP_CHECK (_test_a_false_seed_leaves_the_receiver_free () == 0);
  DP_CHECK (_test_a_declined_seed_is_chunk_invariant () == 0);
  DP_CHECK (_test_a_declined_seed_searches_as_new () == 0);
  DP_CHECK (_test_a_second_seed_is_a_new_receiver () == 0);

  DP_TEST_END ("test_async_dsss_receiver_core");
}

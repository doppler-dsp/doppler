/**
 * @file async_dsss_receiver_delay.c
 * @brief How old the phase is that AsyncDsssReceiver's carrier loop steers on.
 *
 * The carrier loop is stable over a range of gains that shrinks as its
 * detector's delay grows (docs/design/loop-filter.md section 12), so the
 * delay has to be the built receiver's. Two things add to the half update a
 * plain average has: the despreader's look-back picks a window that can end
 * up to three segments early, and the code period closes inside the block the
 * update ends, not at its end.
 *
 *   delay  the carrier loop is frozen and the carrier put 50 Hz off, so
 *          its phase is a clock: the phase of each window sum says when the
 *          window's middle was. The delay is from there to the end of the
 *          block, where the update's command takes hold, in updates. The same
 *          run on the carrier itself takes out every fixed phase. It is
 *          0.5 + the part of a block from the period's close to the block's
 *          end + the look-back's 0 to 3 quarters: 0.5 to 2.25, and a drifting
 *          code visits all of it.
 *   margins  the gains the loop is stable between at the ends of that range,
 *          at the bandwidth the receiver chose.
 *   push   the loop closed, one capture fed in pieces of several sizes: the
 *          loop ends in the same state, bit for bit.
 *
 * Usage:
 *   async_dsss_receiver_delay           both, as tables
 *   async_dsss_receiver_delay --check   fewer cells, asserted (CI)
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/state_filter/state_filter_core.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWO_PI DP_RNG_TWO_PI
#define CODE DP_CCSDS_415_SF
/** The carrier's offset while the loop is frozen, Hz. */
#define OFF_HZ 50.0
/** The least and the largest delay, updates: half an update, then up to one
 *  for where the period closes and three quarters for the look-back. */
#define D_LO 0.5
#define D_HI 2.25
/** What the code's own correlation noise moves one window's phase by, as a
 *  delay: under one look-back step, or the steps would not be told apart. */
#define D_TOL 0.25
/** Es/N0 of the delay's runs, dB: the phase is the measurement, so the noise
 *  is kept off it. */
#define QUIET_DB 80.0

/** A capture of @p n samples whose code is @p chip chips into its period at
 *  the first of them, @p df hertz off, at @p esn0 dB. */
static float _Complex *
capture (const uint8_t *code, double chip_rate, double chip, double df,
         double esn0, size_t n)
{
  const double          fs   = 2.0 * chip_rate;
  const size_t          skip = (size_t)lround (2.0 * chip);
  dp_wfm_synth_state_t *syn  = dp_dsss_cont_emitter (
      code, CODE, 2, fs, df, chip_rate / DP_CCSDS_415_SYM_TEST, 0x415u,
      DP_WFM_DSSS_DATA_PRBS, NULL, 0);
  dp_awgn_state_t *noise = dp_awgn_create (
      0x982u,
      dp_awgn_amplitude_for_snr (
          (float)(esn0 + 10.0 * log10 (DP_CCSDS_415_SYM_TEST / fs)), 1.0f));
  float _Complex *x = dp_xmalloc ((n + skip) * sizeof *x);
  float _Complex *w = dp_xmalloc (n * sizeof *w);
  DP_CHECK (syn && noise);
  if (syn && noise)
    {
      dp_wfm_synth_steps (syn, x, n + skip);
      dp_awgn_generate (noise, n, w, n);
      for (size_t i = 0; i < n; i++)
        x[i] = x[i + skip] + w[i];
    }
  dp_wfm_synth_destroy (syn);
  dp_awgn_destroy (noise);
  free (w);
  return x;
}

/** The point's receiver, seeded @p chip chips into the code period. */
static dp_async_dsss_receiver_state_t *
receiver (const uint8_t *code, double fc, double chip_rate, double chip)
{
  dp_async_dsss_receiver_state_t *rx
      = dp_s415_rx_at (code, fc, false, 2.0 * chip_rate);
  DP_CHECK (rx != NULL);
  if (rx)
    DP_CHECK (dp_async_dsss_receiver_seed (rx, chip, 0.0, 50.0) == DP_OK);
  return rx;
}

/** Each update's window phase, cycles, and where its block ended, samples,
 *  with the carrier loop frozen. Returns the updates. */
static size_t
windows (const uint8_t *code, double fc, double chip_rate, double chip,
         double df, size_t n, double *ph, double *end, size_t max)
{
  dp_async_dsss_receiver_state_t *rx = receiver (code, fc, chip_rate, chip);
  if (!rx)
    return 0;
  DP_CHECK (dp_carrier_nda_set_bn (&rx->car, 0.0) == DP_OK);
  float _Complex *x = capture (code, chip_rate, chip, df, QUIET_DB, n);
  float _Complex out[64];
  size_t       k   = 0;
  const size_t blk = rx->tsamps;
  for (size_t i = 0; i + blk <= n && k < max; i += blk)
    {
      (void)dp_async_dsss_receiver_steps (rx, x + i, blk, out, 64);
      const float _Complex w = dp_dll_get_window_sum (rx->dll);
      ph[k]                  = carg ((double _Complex)w) / TWO_PI;
      end[k]                 = (double)(i + blk - rx->car_carry_len);
      k++;
    }
  DP_CHECK (dp_dll_get_locked (rx->dll));
  free (x);
  dp_async_dsss_receiver_destroy (rx);
  return k;
}

/** The point's chip rate at @p fc, read off its receiver. */
static double
chip_rate_at (const uint8_t *code, double fc)
{
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fc, false);
  DP_CHECK (rx != NULL);
  const double cr = rx ? rx->chip_rate : 0.0;
  dp_async_dsss_receiver_destroy (rx);
  return cr;
}

/** The delays at one carrier over @p nchip code phases: each phase's least,
 *  mean and largest, updates. Returns the largest of all, the least in
 *  @p lo. */
static double
sweep_delay (const uint8_t *code, double fc, int nchip, double secs,
             double *lo)
{
  const double cr = chip_rate_at (code, fc), up = cr / (double)CODE;
  const size_t n   = (size_t)(secs * 2.0 * cr);
  const size_t max = (size_t)(secs * up) + 8;
  double      *a   = dp_xmalloc (max * sizeof *a);
  double      *b   = dp_xmalloc (max * sizeof *b);
  double      *end = dp_xmalloc (max * sizeof *end);
  double       hi  = -1e9;
  *lo              = 1e9;
  for (int c = 0; c < nchip; c++)
    {
      const double chip = floor ((double)CODE * c / nchip);
      const size_t ka   = windows (code, fc, cr, chip, 0.0, n, a, end, max);
      const size_t kb   = windows (code, fc, cr, chip, OFF_HZ, n, b, end, max);
      DP_CHECK (ka == kb && ka > 8);
      /* the synth's carrier starts at the stream's first sample, `chip`
         chips before the capture's */
      const double t0 = 2.0 * chip;
      double       mn = 1e9, mx = -1e9, sum = 0.0;
      size_t       m = 0;
      for (size_t k = ka / 4; k < ka && ka == kb; k++)
        {
          const double at = OFF_HZ * (end[k] + t0) / (2.0 * cr);
          /* The window's phase is `at` less the delay's turn. The nearest
             half cycle is the whole turns and the data's sign; a delay of
             three updates turns 0.05 of a cycle, so nothing folds. */
          double d = at - (b[k] - a[k]);
          d -= 0.5 * rint (2.0 * d);
          d *= up / OFF_HZ;
          mn = fmin (mn, d);
          mx = fmax (mx, d);
          sum += d;
          m++;
        }
      printf ("%.1f,%.0f,%.3f,%.3f,%.3f\n", fc / 1e9, chip, mn,
              sum / (double)m, mx);
      /* The least is the phase's own: no step back, the period closed `chip`
         chips from the block's end. At phase 0 the close sits on the block's
         edge and falls either side of it. */
      if (c)
        {
          DP_CHECK_NEAR (mn, D_LO + chip / (double)CODE, D_TOL);
          /* the failing case: a block cut half a period elsewhere */
          DP_CHECK (fabs (mn - D_LO - fmod (chip / (double)CODE + 0.5, 1.0))
                    > D_TOL);
        }
      hi  = fmax (hi, mx);
      *lo = fmin (*lo, mn);
    }
  free (a);
  free (b);
  free (end);
  return hi;
}

/** The loop after @p n samples fed @p push at a time: its frequency, its last
 *  error, and the symbols delivered. */
static void
closed (const uint8_t *code, double fc, double cr, const float _Complex *x,
        size_t n, size_t push, double v[3])
{
  dp_async_dsss_receiver_state_t *rx = receiver (code, fc, cr, 300.0);
  if (!rx)
    return;
  const size_t    cap = push + 4096;
  float _Complex *out = dp_xmalloc (cap * sizeof *out);
  size_t          got = 0;
  for (size_t i = 0; i < n; i += push)
    {
      const size_t m = n - i < push ? n - i : push;
      got += dp_async_dsss_receiver_steps (rx, x + i, m, out, cap);
    }
  v[0] = dp_carrier_nda_get_norm_freq (&rx->car);
  v[1] = dp_carrier_nda_get_last_error (&rx->car);
  v[2] = (double)got;
  free (out);
  dp_async_dsss_receiver_destroy (rx);
}

static void
sweep_push (const uint8_t *code, double fc, double secs)
{
  static const size_t push[] = { 2046, 1, 777, 4096, 10007, 65536 };
  const double        cr     = chip_rate_at (code, fc);
  const size_t        n      = (size_t)(secs * 2.0 * cr);
  float _Complex     *x
      = capture (code, cr, 300.0, 3.0, DP_CCSDS_415_FLOOR_ESN0_DB, n);
  double ref[3] = { 0 };
  printf ("# push\nfc_ghz,push,freq,error,symbols\n");
  for (size_t i = 0; i < sizeof push / sizeof push[0]; i++)
    {
      double v[3] = { 0 };
      closed (code, fc, cr, x, n, push[i], v);
      printf ("%.1f,%zu,%.17g,%.17g,%.0f\n", fc / 1e9, push[i], v[0], v[1],
              v[2]);
      if (i == 0)
        memcpy (ref, v, sizeof ref);
      DP_CHECK (memcmp (v, ref, sizeof v) == 0 && v[2] > 0.0);
    }
  /* the failing case: a push that loses one sample is seen */
  double v[3] = { 0 };
  closed (code, fc, cr, x + 1, n - 1, push[0], v);
  DP_CHECK (memcmp (v, ref, sizeof v) != 0);
  free (x);
}

/** The third-order loop's margins at the receiver's bandwidth, at both ends
 *  of the delay. */
static void
sweep_margins (const uint8_t *code)
{
  printf ("# margins\nfc_ghz,bn_t,delay,gain_low,gain_high,phase_deg,"
          "delay_margin,bn_ratio\n");
  for (int c = 0; c < 2; c++)
    {
      const double fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fc, false);
      DP_CHECK (rx != NULL);
      if (!rx)
        return;
      const double bn = rx->bn_carrier;
      dp_async_dsss_receiver_destroy (rx);
      dp_state_filter_state_t sf;
      dp_state_filter_init (&sf, bn, 1.0);
      for (int i = 0; i < 2; i++)
        {
          const double                    d = i ? D_HI : D_LO;
          const dp_state_filter_margins_t m = dp_state_filter_margins (&sf, d);
          printf ("%.1f,%.5f,%.2f,%.3f,%.1f,%.1f,%.1f,%.3f\n", fc / 1e9, bn, d,
                  m.gain_low, m.gain_high, m.phase_deg, m.delay,
                  dp_state_filter_bandwidth (&sf, d, 1.0) / bn);
          DP_CHECK (m.gain_low < 0.5 && m.gain_high > 2.0);
        }
    }
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    check |= strcmp (argv[i], "--check") == 0;
  uint8_t code[CODE];
  dp_dsss_gold_1023 (code);
  printf ("# delay\nfc_ghz,chip,least,mean,largest\n");
  for (int c = check; c < 2; c++)
    {
      double       lo;
      const double hi
          = sweep_delay (code, c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO,
                         check ? 4 : 16, check ? 0.3 : 1.0, &lo);
      dp_say ("%.1f GHz: the delay is %.3f to %.3f updates\n",
              (c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO) / 1e9, lo, hi);
      DP_CHECK (lo > D_LO - D_TOL && hi < D_HI + D_TOL);
      DP_CHECK (hi > D_HI - D_TOL); /* and it is reached */
    }
  sweep_margins (code);
  sweep_push (code, DP_CCSDS_415_FC_HI, check ? 0.3 : 1.0);
  DP_TEST_END ("async_dsss_receiver_delay");
}

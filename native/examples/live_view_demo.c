/*
 * live_view_demo.c -- show what a running receiver is doing.
 *
 * A receiver works on two seconds of a CCSDS 415.1-B-1 signal. After each
 * push it puts its values where a screen can read them: lock, C/N0, Doppler,
 * code phase, frames. Here the same program reads them back at the end. Any
 * other program on the machine could have read them all along.
 *
 *   make build
 *   ./build/native/examples/live_view_demo
 */
#include <doppler/doppler.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SECONDS 2
#define CN0_DBHZ 50.0
#define OCTETS 2    /* of data in each frame */
#define PUSH 65536  /* samples */
#define VIEW "demo" /* "" or NULL is the default file */

/* A satellite's signal in noise, a frame after a frame, `n` samples of it. */
static int
make_signal (const uint8_t *code, double fs, float _Complex *x, size_t n)
{
  static uint8_t           bits[(size_t)DP_CCSDS_415_SYM_TEST * (SECONDS + 1)];
  dp_ccsds_415_frame_cfg_t cfg              = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  const uint8_t            data[8 * OCTETS] = { 1, 0, 1, 1 };
  const size_t frame = dp_ccsds_415_period (&cfg, data, OCTETS, bits,
                                            sizeof bits, NULL, NULL);
  size_t       len   = frame;
  for (; frame && len + frame <= sizeof bits; len += frame)
    memcpy (bits + len, bits, frame);

  const double          chips = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO);
  const double          snr   = CN0_DBHZ - 10.0 * log10 (fs);
  dp_wfm_synth_state_t *tx = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, fs, 400.0,
                                                  snr, 0, 1, 2, 15, 0, 0, 0.0);
  int ok = frame && tx
           && !dp_wfm_synth_set_dsss_cont (tx, code, DP_CCSDS_415_SF,
                                           chips / DP_CCSDS_415_SYM_TEST,
                                           DP_WFM_DSSS_DATA_BITS, bits, len);
  if (ok)
    dp_wfm_synth_steps (tx, x, n);
  /* Past its last bit the generator sends nothing, and says so. */
  ok = ok && !dp_wfm_synth_data_ended (tx);
  dp_wfm_synth_destroy (tx);
  return ok;
}

int
main (void)
{
  uint8_t          code[DP_CCSDS_415_SF];
  dp_gold_state_t *gold = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  if (!gold)
    return 1;
  dp_gold_generate (gold, sizeof code, code, sizeof code);
  dp_gold_destroy (gold);

  /* Two samples a chip: the signal's generator takes a whole number. */
  const double    fs  = 2 * dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO);
  const size_t    n   = (size_t)(SECONDS * fs) / PUSH * PUSH;
  float _Complex *x   = malloc (n * sizeof *x);
  float _Complex *out = malloc (PUSH * sizeof *out);
  const char     *why = "out of memory";

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, sizeof code, DP_CCSDS_415_FC_LO, fs, DP_CCSDS_415_SYM_TEST, true,
      &why);
  if (!x || !out || !rx || !make_signal (code, fs, x, n))
    {
      fprintf (stderr, "%s\n", why);
      return 1;
    }

  /* --8<-- [start:publish] */
  dp_live_t *live = dp_live_create (VIEW);
  if (!live)
    return 1; /* it has said why */
  for (size_t at = 0; at < n; at += PUSH)
    {
      dp_async_dsss_receiver_steps (rx, x + at, PUSH, out, PUSH);
      /* After each push. A message goes out five times a second. */
      dp_async_dsss_receiver_live (rx, live);
      dp_live_set (live, "elapsed", (double)(at + PUSH) / fs);
      dp_live_send (live);
    }
  /* The input has ended. The frames are right in the last message as it is.
     This makes the lock right there too, and not up to 0.2 s old. */
  dp_live_make_due (live);
  dp_async_dsss_receiver_live (rx, live);
  dp_live_destroy (live);
  /* --8<-- [end:publish] */

  /* --8<-- [start:read] */
  /* In another program, and at any time. */
  static char message[DP_LIVE_MAX_BYTES];
  dp_live_t  *view = dp_live_open (VIEW, &why);
  if (!view)
    {
      fprintf (stderr, "%s\n", why);
      return 1;
    }
  if (dp_live_read_json (view, message, sizeof message))
    printf ("%s\n", message);
  dp_live_destroy (view);
  /* --8<-- [end:read] */

  const int ok = strstr (message, "\"lock\":\"yes\"") != NULL
                 && strstr (message, "\"cn0\":null") == NULL
                 && dp_async_dsss_receiver_get_good_frames (rx) > 0;
  dp_async_dsss_receiver_destroy (rx);
  free (out);
  free (x);
  if (!ok)
    fprintf (stderr, "The receiver didn't lock.\n");
  return !ok;
}

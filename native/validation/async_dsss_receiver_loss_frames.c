/**
 * @file async_dsss_receiver_loss_frames.c
 * @brief What a loss of signal adds to the async receiver's count of bad
 *        frames.
 *
 * When the signal goes, the receiver tracks noise until its hold time is over
 * (#DP_CCSDS_415_FADE_HOLD_S), some 900 symbols at 3,000 a second. Two things
 * can count as bad there. One is the frame that was under way, which was sent
 * and did not arrive whole. The other is a run of noise that looks like the
 * start of a frame, which nobody sent. This counts both, so that a user knows
 * what a pass with many losses does to dp_async_dsss_receiver_fer().
 *
 * One receiver locks on the 415.1-B-1 point's signal at 2.2 GHz, at an Es/N0
 * where no bit is wrong, and is saved. Each trial goes on from that state: the
 * same signal up to a cut drawn over one period of the frames, then noise of
 * its own until the receiver lets go. What the count rose by after the cut is
 * the trial's. A cut while a frame is under way is told from the scene, so the
 * two causes are counted apart.
 *
 *   build/native/validation/validate_async_dsss_receiver_loss_frames
 *
 * `--check` is the subset ctest runs, `--trials N` sets their number.
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FC DP_CCSDS_415_FC_LO
#define FS DP_CCSDS_415_FS
#define SYM DP_CCSDS_415_SYM_TEST
#define BLOCK ((size_t)1 << 14)
#define OCTETS 64u /* a period of 987 symbols, near the point's 1,000 */
#define PERIODS 8u
#define LOCKED_S 1.5 /* the state is saved here */
#define ESN0_DB 14.0

typedef struct
{
  size_t under_way; /* cuts inside a frame                            */
  size_t cut_bad;   /* of those, the ones that added one at least     */
  size_t false_bad; /* bad frames beyond the one that was cut         */
  size_t added;     /* all of them                                    */
  size_t most;      /* in one trial                                   */
} loss_t;

int
main (int argc, char **argv)
{
  size_t trials = 1000;
  for (int i = 1; i < argc; i++)
    if (strcmp (argv[i], "--check") == 0)
      trials = 24;
    else if (strcmp (argv[i], "--trials") == 0 && i + 1 < argc)
      trials = (size_t)strtoull (argv[++i], NULL, 10);

  /* The frames: random data, one period behind the other, over and over. */
  static uint8_t code[DP_CCSDS_415_SF], data[8u * OCTETS];
  static uint8_t bits[PERIODS * 2048u];
  uint32_t       seed   = 31u;
  size_t         n_bits = 0;
  dp_dsss_gold_1023 (code);
  for (size_t k = 0; k < PERIODS; k++)
    {
      for (size_t i = 0; i < sizeof data; i++)
        data[i] = dp_bit (&seed) < 0;
      n_bits += dp_ccsds_415_period (NULL, data, OCTETS, bits + n_bits,
                                     sizeof bits - n_bits, NULL, NULL);
    }
  const size_t period = n_bits / PERIODS;
  DP_REQUIRE_EXIT (period * PERIODS == n_bits && period > 0,
                   "one length a period");

  const double     cn0 = dp_ccsds_415_cn0 (ESN0_DB, SYM);
  dp_air_emitter_t e
      = dp_s415_emitter (code, FC, 700.0, 5.0, cn0, DP_S415_START_ON_EDGE, 7u);
  e.code_only_sym = e.frame_sym = 0;
  e.bits                        = bits;
  e.n_bits                      = n_bits;
  /* Noise alone: the same scene, whose signal never comes. */
  dp_air_emitter_t never = e;
  never.lag_s            = 1e9;
  dp_air_t on, off;
  DP_REQUIRE_EXIT (dp_air_init (&on, &e, 1, FS, cn0, 7u, BLOCK)
                       && dp_air_init (&off, &never, 1, FS, cn0, 8u, BLOCK),
                   "the scenes open");

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, sizeof code, FC, DP_CCSDS_415_FADE_HOLD_S, true, FS, true, SYM,
      dp_ccsds_415_frame_default (), -1, 0, 0.0, NULL);
  DP_REQUIRE_EXIT (rx != NULL, "the receiver opens");
  static float _Complex x[BLOCK], out[BLOCK];
  const size_t lead = (size_t)(LOCKED_S * FS) / BLOCK;
  for (size_t b = 0; b < lead; b++)
    {
      DP_REQUIRE_EXIT (dp_air_next (&on, x, BLOCK), "the scene goes on");
      (void)dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
    }
  DP_REQUIRE_EXIT (dp_async_dsss_receiver_get_locked (rx)
                       && dp_async_dsss_receiver_get_good_frames (rx) > 0,
                   "locked, and reading frames");
  void *blob = dp_xmalloc (dp_async_dsss_receiver_state_bytes (rx));
  dp_async_dsss_receiver_get_state (rx, blob);

  /* One period more of the signal, for the cut to fall in. */
  const double          sps  = FS / SYM;
  const size_t          span = (size_t)((double)period * sps / BLOCK) + 1u;
  float _Complex *const sig  = dp_xmalloc (span * BLOCK * sizeof *sig);
  for (size_t b = 0; b < span; b++)
    DP_REQUIRE_EXIT (dp_air_next (&on, sig + b * BLOCK, BLOCK),
                     "the scene goes on");

  loss_t       l     = { 0 };
  const size_t from  = DP_CCSDS_415_CODE_ONLY_SYM + DP_CCSDS_415_ACQ_BITS;
  const size_t limit = (size_t)(4.0 * DP_CCSDS_415_FADE_HOLD_S * FS) / BLOCK;
  for (size_t t = 0; t < trials; t++)
    {
      const size_t cut = (size_t)(dp_xs32 (&seed) % (uint32_t)(span * BLOCK));
      DP_REQUIRE_EXIT (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK,
                       "the trial starts from the saved state");
      for (size_t at = 0; at < cut; at += BLOCK)
        (void)dp_async_dsss_receiver_steps (
            rx, sig + at, cut - at < BLOCK ? cut - at : BLOCK, out, BLOCK);
      const size_t before = dp_async_dsss_receiver_get_bad_frames (rx);
      size_t       b      = 0;
      while (rx->state == DP_ASYNC_DSSS_RX_TRACKING && b++ < limit)
        {
          DP_REQUIRE_EXIT (dp_air_next (&off, x, BLOCK), "noise goes on");
          (void)dp_async_dsss_receiver_steps (rx, x, BLOCK, out, BLOCK);
        }
      DP_CHECK_MSG (rx->state != DP_ASYNC_DSSS_RX_TRACKING, "it lets go");
      const size_t added = dp_async_dsss_receiver_get_bad_frames (rx) - before;
      /* Which bit of its period was on the air at the cut; the emitter's own
         start is under a symbol, and so is the Doppler over these 2 s. */
      const double bit = ((double)(lead * BLOCK) + (double)cut) / sps;
      const size_t in  = (size_t)bit % period;
      const int    mid = in > from + DP_CCSDS_415_START_BITS;
      l.under_way += (size_t)mid;
      l.cut_bad += mid && added;
      l.false_bad += added - (mid && added);
      l.added += added;
      if (added > l.most)
        l.most = added;
    }
  double lo, hi;
  dp_wilson (l.cut_bad, l.under_way, &lo, &hi);
  printf ("losses,cut_in_a_frame,counted_bad,noise_starts,added_a_loss,most\n"
          "%zu,%zu,%zu,%zu,%.3f,%zu\n",
          trials, l.under_way, l.cut_bad, l.false_bad,
          (double)l.added / (double)trials, l.most);
  dp_say ("a cut frame counts as bad: %.3f to %.3f of the time\n", lo, hi);
  /* Every cut frame counts, but the ones cut within a symbol or two of their
     end; and noise adds far less than one a loss. */
  DP_CHECK (l.under_way > 0
            && (double)l.cut_bad >= 0.95 * (double)l.under_way);
  DP_CHECK ((double)l.false_bad <= 0.25 * (double)trials);

  free (blob);
  free (sig);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&on);
  dp_air_free (&off);
  DP_TEST_END ("async_dsss_receiver_loss_frames");
}

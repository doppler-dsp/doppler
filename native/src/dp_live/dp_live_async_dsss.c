/**
 * @file dp_live_async_dsss.c
 * @brief What AsyncDsssReceiver and its pool show of themselves.
 *
 * At every call: a reading of the C/N0 and a frame that has ended, which the
 * next push would lose, and the frame counts, so that the last message of a
 * program is right about them. The rest is set when a message is due.
 */
#include "doppler/dp_live/dp_live_async_dsss.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "dp_live_private.h"

#include <math.h>
#include <stdlib.h>

/* The code's phase against one at the nominal rate that started at the first
   sample, in [0, code length). A pool feeds every sample to each receiver, so
   theirs are against the same one. */
static double
code_phase (const dp_async_dsss_receiver_state_t *rx, double phase)
{
  const double len = (double)rx->code_len;
  const double n   = (double)rx->samples_in;
  return dp_fmod_pos (phase - dp_fmod_pos (n / rx->spc, len), len);
}

/* Right behind the C/N0's, as they are set: values are found fastest in the
   order they were made in. */
static void
counts (const dp_async_dsss_receiver_state_t *rx, int due, dp_live_t *at)
{
  const int known = dp_async_dsss_receiver_frame_desc (rx) != NULL;
  if (!known && !due)
    return;
  const double good = (double)dp_async_dsss_receiver_get_good_frames (rx);
  const double bad  = (double)dp_async_dsss_receiver_get_bad_frames (rx);
  dp_live_set (at, "passed", known ? good : NAN);
  dp_live_set (at, "failed", known ? bad : NAN);
}

/* A frame that ended in the last call is shown even when the signal went with
   it, as it does in end(). */
static void
frames (const dp_async_dsss_receiver_state_t *rx, int due, int tracking,
        dp_live_t *at)
{
  const dp_wfm_frame_desc_t *d = dp_async_dsss_receiver_frame_desc (rx);
  const size_t n = d ? dp_async_dsss_receiver_frames_max_out (rx) : 0u;
  if (!d && due)
    dp_live_set (at, "frame", NAN);
  else if (d && due && !tracking && !n)
    dp__live_set_frame (at, d, NULL, 0);
  else if (n)
    {
      const size_t room = dp_async_dsss_receiver_frame_bits_max_out (rx);
      uint8_t     *bits = (uint8_t *)dp_xmalloc (room);
      const size_t got
          = dp_async_dsss_receiver_frame_bits (rx, n - 1u, bits, room, NULL);
      dp__live_set_frame (at, d, bits, got);
      free (bits);
    }
  (void)dp__live_list_frames (at, dp__async_dsss_receiver_reader (rx));
}

/* Did the last call end a frame? A signal that is lost ends one with no symbol
   beside it. */
static int
has_frames (const dp_async_dsss_receiver_state_t *rx)
{
  const dp_frame_reader_state_t *r = dp__async_dsss_receiver_reader (rx);
  dp__frame_told_t               t;
  return r && dp__frame_reader_told (r, 0, &t);
}

/* One reading for both, each a mean at the message. */
static void
levels (const dp_async_dsss_receiver_state_t *rx, dp_live_t *at)
{
  /* 0 is "no signal to measure", and no C/N0. */
  const double cn0   = dp_async_dsss_receiver_get_cn0_dbhz_now (rx);
  const double shown = cn0 > 0.0 ? cn0 : NAN;
  dp__live_set_mean (at, "cn0", shown);
  dp__live_set_mean (at, "esn0", shown - 10.0 * log10 (rx->symbol_rate));
}

static void
one (const dp_async_dsss_receiver_state_t *rx, int due, dp_live_t *at)
{
  static const char *const WHERE[]
      = { [DP_ASYNC_DSSS_RX_SEARCHING] = "searching",
          [DP_ASYNC_DSSS_RX_REFINING]  = "refining",
          [DP_ASYNC_DSSS_RX_TRACKING]  = "tracking",
          [DP_ASYNC_DSSS_RX_IDLE]      = "idle",
          [DP_ASYNC_DSSS_RX_LOST]      = "lost" };
  if (!due)
    {
      levels (rx, at);
      counts (rx, 0, at);
      frames (rx, 0, rx->state == DP_ASYNC_DSSS_RX_TRACKING, at);
      return;
    }
  const dp_async_dsss_receiver_status_t st
      = dp_async_dsss_receiver_status (rx);
  const int tracking = st.state == DP_ASYNC_DSSS_RX_TRACKING;
  const int held     = tracking || st.state == DP_ASYNC_DSSS_RX_REFINING;

  dp_live_set_text (at, "lock", st.locked ? "yes" : WHERE[st.state]);
  dp_live_set (at, "since", (double)st.state_samples / rx->sample_rate);
  levels (rx, at);
  counts (rx, 1, at);
  dp_live_set (at, "doppler", held ? st.doppler_hz : NAN);
  dp_live_set (at, "code_phase", held ? code_phase (rx, st.chip_phase) : NAN);
  frames (rx, 1, tracking, at);
}

static void
carrier (const dp_async_dsss_receiver_state_t *rx, dp_live_t *at)
{
  const double hz = rx->carrier_freq_hz;
  dp_live_set (at, "carrier", hz > 0.0 ? hz / 1e9 : NAN);
}

void
dp_async_dsss_receiver_live (const dp_async_dsss_receiver_state_t *rx,
                             dp_live_t                            *at)
{
  const int due = dp__live_due (at);
  if (due)
    carrier (rx, at);
  one (rx, due, at);
}

void
dp_async_dsss_pool_live (const dp_async_dsss_pool_state_t *pool,
                         dp_live_t                        *live)
{
  const int due = dp__live_due (live);
  if (due)
    carrier (pool->rx[0], live);
  for (size_t i = 0; i < pool->n_receivers; i++)
    {
      /* No symbol, so no reading and no frame that is new: most of the short
         pushes, which only fill the pool's group. With nothing in the group
         it may be end() that was called, which brings frames and no symbol. */
      if (!due && !pool->n_sym[i] && pool->carry_len
          && !has_frames (pool->rx[i]))
        continue;
      dp_live_t *at = dp_live_item (live, "rx", i);
      if (at)
        one (pool->rx[i], due, at);
    }
}

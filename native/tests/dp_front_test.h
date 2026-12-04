/**
 * @file dp_front_test.h
 * @brief A generated stream through a channel and a front end that averages
 *        over each kept sample's own interval, in blocks, and where its
 *        symbols are.
 *
 *     wfm_synth, `u` samples a symbol   (the caller's)
 *       -> doppler_channel              (optional: the clock offset)
 *       -> every `d`-th sample from `o`, the mean of the `d` up to it
 *          (dp_boxcar), or that one sample
 *
 * Every stage is a shipped object; nothing is synthesized here. The two
 * callers are `timing_est_noise.c` and the RateSync timing harness.
 *
 * ## Why a rectangle needs it
 *
 * dp_tx_make()'s DP_TX_NRZ is sample-and-hold: an edge is always on a
 * sample, so a +-1 ppm clock offset is a whole-sample step every 125,000
 * symbols at 8 samples a symbol, and a fractional samples a symbol varies
 * the symbols' widths. Here an edge moves on the generator's finer grid,
 * between its samples where the channel puts it, and the sample that holds
 * it takes the share of each symbol. That is the rectangle the matched
 * bank's arms are built for (RC_PULSE_IANDD). A generator sample is held
 * before the channel, so through the channel the edge has the channel's
 * filter on it.
 *
 * ## Streaming
 *
 * Every stage carries its own state, so a stream fed in blocks of any size
 * is the stream fed whole. `test_dp_front.c` holds that bit for bit,
 * through the channel, with a dropped state as its control.
 *
 * ## Truth
 *
 * dp_front_center() is a closed form: the generator's hold, the channel's
 * dilation and published delay, and the average's own. No receiver is in
 * it. `test_dp_front.c` holds it against a lone symbol's centroid, at both
 * ends of a 180,000-symbol stream.
 */
#ifndef DP_FRONT_TEST_H
#define DP_FRONT_TEST_H

#include "doppler/boxcar/boxcar_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_complex.h"

#include <stddef.h>

/** @brief The channel and front end, mid-stream. */
typedef struct
{
  dp_doppler_channel_state_t *ch;  /**< borrowed; NULL: no channel        */
  dp_boxcar_state_t           bx;  /**< the average, never stepped !avg   */
  size_t                      d;   /**< generator samples a kept sample   */
  size_t                      o;   /**< the first kept sample             */
  size_t                      j;   /**< samples past the channel so far   */
  int                         avg; /**< 1: the mean of `d`; 0: one sample */
  int                         bad; /**< an input wasn't all taken, or an output
                                                     didn't fit. Sticky: the stream is short   */
} dp_front_t;

/** @brief Start a stream. `ch` is reset, and stays the caller's. */
static inline void
dp_front_init (dp_front_t *f, dp_doppler_channel_state_t *ch, size_t d,
               size_t o, int avg)
{
  f->ch  = ch;
  f->d   = d;
  f->o   = o;
  f->j   = 0;
  f->avg = avg;
  f->bad = 0;
  if (ch)
    dp_doppler_channel_reset (ch);
  /* set either way: a state left unset with no average is never stepped,
     but the compiler can't tell, and warns */
  dp_boxcar_init (&f->bx, avg ? d : 1u, 1.0);
}

/**
 * @brief The next `nh` generator samples.
 *
 * @param f     The stream.
 * @param hi    The samples.
 * @param nh    How many.
 * @param work  The channel's output for this call; NULL with no channel.
 *              `nh + 64` samples hold it at the clock offsets used here.
 * @param nw    Its capacity.
 * @param out   Receives the kept samples.
 * @param cap   Its capacity.
 * @return      Kept samples written. Check `f->bad` after the last call.
 */
static inline size_t
dp_front_feed (dp_front_t *f, const float _Complex *hi, size_t nh,
               float _Complex *work, size_t nw, float _Complex *out,
               size_t cap)
{
  const float _Complex *src = hi;
  if (f->ch)
    {
      size_t done = 0, got = 0;
      while (done < nh)
        {
          size_t blk = nh - done;
          if (blk > DOPPLER_CHANNEL_MAX_BLOCK)
            blk = DOPPLER_CHANNEL_MAX_BLOCK;
          got += dp_doppler_channel_execute (f->ch, hi + done, blk, work + got,
                                             nw - got);
          size_t used = dp_doppler_channel_consumed (f->ch);
          if (!used)
            break;
          done += used;
        }
      if (done < nh)
        f->bad = 1;
      src = work;
      nh  = got;
    }
  size_t nl = 0;
  for (size_t i = 0; i < nh; i++, f->j++)
    {
      float _Complex v = f->avg ? dp_boxcar_step (&f->bx, src[i]) : src[i];
      if (f->j < f->o || (f->j - f->o) % f->d != 0)
        continue;
      if (nl == cap)
        {
          f->bad = 1;
          break;
        }
      out[nl++] = v;
    }
  return nl;
}

/**
 * @brief Where symbol `k`'s center is, in kept samples from the first.
 *
 * The generator holds symbol `k` on samples `k u .. k u + u - 1`, so its
 * center is `k u + (u - 1) / 2`. The channel's output sample `n` carries its
 * input at `n (1 + ppm 1e-6) - delay` (doppler_channel_core.h), so a
 * positive offset brings a symbol EARLIER. A kept sample `i` ends at
 * `o + i d`, and the mean of `d` is centered `(d - 1) / 2` before that.
 *
 * @param k      Symbol index.
 * @param u      Generator samples a symbol.
 * @param d      Generator samples a kept sample.
 * @param o      The first kept sample.
 * @param avg    1: averaged; 0: one sample in `d`.
 * @param ch     The channel, read for its delay; NULL: none.
 * @param ppm    The constant clock offset it was created with.
 * @return       The center. Symbols are `u / (d (1 + ppm 1e-6))` apart.
 */
static inline double
dp_front_center (size_t k, size_t u, size_t d, size_t o, int avg,
                 const dp_doppler_channel_state_t *ch, double ppm)
{
  double c = (double)k * (double)u + 0.5 * ((double)u - 1.0);
  if (ch)
    c = (c + dp_doppler_channel_get_delay_samples (ch)) / (1.0 + ppm * 1e-6);
  if (avg)
    c += 0.5 * ((double)d - 1.0);
  return (c - (double)o) / (double)d;
}

#endif /* DP_FRONT_TEST_H */

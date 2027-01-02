/**
 * @file dp_live_async_dsss.h
 * @brief The live values of AsyncDsssReceiver and of AsyncDsssPool.
 *
 * One call after each push keeps them right in a live view
 * (dp_live/dp_live_core.h). The receiver and the pool don't know of it.
 *
 * At every call it reads the C/N0, counts the frames and takes the last one,
 * so those are right in every message, the last one of a program included. It
 * sets the rest when a message is due. To have that right at the very end of
 * the input too, make one due before the last call:
 *
 *     dp_live_make_due (live);
 *     dp_async_dsss_pool_live (pool, live);
 *     dp_live_destroy (live);
 *
 * | name               | what it is                                         |
 * | ------------------ | -------------------------------------------------- |
 * | `lock`             | `yes` with `locked` up, else the state: `idle`,    |
 * |                    | `searching`, `refining`, `tracking` or `lost`      |
 * | `since`            | seconds of signal since that state began           |
 * | `cn0`, `esn0`      | C/N0 in dB-Hz and Es/N0 in dB while it tracks, the |
 * |                    | mean of the readings since the message before      |
 * | `doppler`          | Hz, while it refines or tracks                     |
 * | `code_phase`       | chips, while it refines or tracks, against a code  |
 * |                    | at the nominal rate that started at the first      |
 * |                    | sample: the same for any length of a push          |
 * | `passed`, `failed` | frames by their check                              |
 * | `frame.<field>`    | the last good frame, until the receiver no longer  |
 * |                    | tracks: a field of up to 32 bits is a number, a    |
 * |                    | longer one a text in hexadecimal                   |
 * | `frame.octets`     | what its length field counts, or its whole length  |
 * | `frames.total`     | how many frames there were, good and bad           |
 * | `frames.rows`      | the newest 16 of them, newest first, each with its |
 * |                    | `number`, its `check` (`ok`, `bad`, or `null` with |
 * |                    | none to make), its `seq` if it has such a field,   |
 * |                    | and its `bits` in hexadecimal from the marker on   |
 * | `carrier`          | the nominal carrier it was made for, GHz           |
 *
 * A value there is none of is sent as `null`. A receiver made without a frame
 * has `null` for `passed`, `failed`, `frame` and `frames`, so a reader can tell
 * it from a program that knows no frames.
 *
 * A frame that failed is known only when the longest frame would have ended,
 * because it may lie inside a good one. So it can join the list after a frame
 * that was sent later, and takes its place behind that one. Its `seq` is as
 * it came, and may be damaged too. All lists together take half of a message
 * at most: with very many receivers each is shorter.
 */
#ifndef DP_LIVE_ASYNC_DSSS_H
#define DP_LIVE_ASYNC_DSSS_H

#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/dp_live/dp_live_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Set a receiver's live values.
   *
   * Call it after every steps(), and after end(), from the same thread: the
   * frames it reads are those of the last one. It changes nothing in the receiver.
   *
   * @param rx  Must be non-NULL.
   * @param at  The live view, or an item of it. Must be non-NULL.
   */
  void dp_async_dsss_receiver_live (const dp_async_dsss_receiver_state_t *rx,
                                    dp_live_t                            *at);

  /**
   * @brief Set a pool's live values: an item `rx.0`, `rx.1` … for each of its
   *        receivers, and `carrier` for all.
   *
   * Call it after every push(), and after end(), from the same thread. The `code_phase` of its
   * receivers can be compared: all are at the same sample.
   *
   * @param pool  Must be non-NULL.
   * @param live  Must be non-NULL. Never an item.
   */
  void dp_async_dsss_pool_live (const dp_async_dsss_pool_state_t *pool,
                                dp_live_t                        *live);

#ifdef __cplusplus
}
#endif

#endif /* DP_LIVE_ASYNC_DSSS_H */

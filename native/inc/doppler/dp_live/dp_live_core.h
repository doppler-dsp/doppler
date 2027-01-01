/**
 * @file dp_live_core.h
 * @brief Live values: a program publishes named values, and a screen in the
 *        same program or in another one shows them.
 *
 * A program sets its values after each push and calls dp_live_send(). Five
 * times a second that makes one message of all of them, and puts it where a
 * viewer reads it: a small file, by default, that holds the latest message
 * only. Publishing never waits for a viewer and doesn't know of any.
 *
 * @code
 * #include "doppler/dp_live/dp_live_core.h"
 * #include <stdio.h>
 * #include <string.h>
 *
 * int
 * main (void)
 * {
 *   static char text[DP_LIVE_MAX_BYTES];
 *   dp_live_t  *live = dp_live_create ("header-example");
 *   if (!live)
 *     return 1; // it has said why
 *
 *   dp_live_set (live, "elapsed", 12.5);          // after each push
 *   dp_live_set_text (live, "lock", "yes");
 *   dp_live_send (live);
 *
 *   dp_live_read_json (live, text, sizeof text); // what a viewer gets
 *   printf ("%s\n", text);
 *   int ok = strstr (text, "\"elapsed\":12.5,\"lock\":\"yes\"") != NULL;
 *   dp_live_destroy (live);                      // the last values go out
 *   return !ok;
 * }
 * @endcode
 *
 * A receiver of this library sets its own values: see
 * dp_live/dp_live_async_dsss.h. Why it is built this way:
 * docs/design/live-view.md.
 *
 * **Threads.** One thread sets and sends. dp_live_read() may be called from
 * any thread at any time, and never holds the sender up.
 */
#ifndef DP_LIVE_CORE_H
#define DP_LIVE_CORE_H

#include "doppler/clib_common.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief The form of a message, its `form`. It changes when a message is
 *         built differently, and not for a new value. */
#define DP_LIVE_FORM 1

/** @brief The largest message, its header included: 1 MiB less the 64 bytes
 *         at the start of the file. */
#define DP_LIVE_MAX_BYTES ((1u << 20) - 64u)

/** @brief Seconds between two messages. */
#define DP_LIVE_PERIOD_S 0.2

  /** @brief A live view: a program's values, or those of one item in it
   *         (dp_live_item()). Opaque. */
  typedef struct dp_live dp_live_t;

  /**
   * @brief Start publishing at @p where.
   *
   * A file is made if there is none, for this user only. It is
   * `<name>.live` in `$XDG_RUNTIME_DIR/doppler` on Linux, or in
   * `/tmp/doppler-<user id>` without that; in `$TMPDIR/doppler` on macOS; in
   * `%LOCALAPPDATA%\Temp\doppler` on Windows.
   *
   * **It starts even where no file can be had**: another program writes to it,
   * the place can't be written to or has no room for it, or the file there is
   * something else, which is left as it is. The values are then only in this
   * program's memory, where dp_live_read() finds them. The file takes 1 MiB,
   * and has all of it before the first message, so a disk that fills up later
   * takes nothing from the program.
   *
   * What is wrong is printed on stderr: that there is no file and why, why
   * this returns NULL, and later a message that is too large, once until one
   * is sent again.
   *
   * @param where  NULL or "" for the file `default`; a name of letters,
   *               digits, `.`, `-` and `_`; or a path, which has a slash in
   *               it.
   * @return The live view, or NULL: @p where is no such name, or is a
   *         `nats://` address, which this version can't publish to.
   */
  dp_live_t *dp_live_create (const char *where);

  /**
   * @brief Send the values as they are now, and free everything.
   *
   * That last message has `"ended":true`, which no other has, so a viewer can
   * tell an end from a crash. The file stays, with it inside. A view from
   * dp_live_open() sends nothing. An item's pointers end here too.
   *
   * @param live  May be NULL. Never an item.
   */
  void dp_live_destroy (dp_live_t *live);

  /**
   * @brief The place for the values of one item: a receiver of several.
   *
   * Every call that sets a value takes it in place of the live view. The item
   * is made at the first call and stays: its name in the message is
   * `<prefix>.<i>`.
   *
   * @param live    Must be non-NULL.
   * @param prefix  What the items are, such as "rx".
   * @param i       Its number, from 0.
   * @return The place, owned by @p live; NULL for a view from dp_live_open(),
   *         or an empty or NULL prefix.
   */
  dp_live_t *dp_live_item (dp_live_t *live, const char *prefix, size_t i);

  /**
   * @brief Set a value.
   *
   * It is sent in every message from now on, until it is set again. A name
   * with a dot is a value in a group: `input.lost` is `lost` in `input`.
   *
   * A call takes about 10 ns when the values are set in the same order each
   * time, and some ten times that in another order, because each is then
   * looked for. So it can be called for every value after every push of a usual
   * size: ten of them take about 0.1 % of a receiver's push of 65,536 samples.
   * Pushes of one code period are 16 times more often, and there it can come
   * to a few percent. Call it every few pushes then, and once at the end.
   *
   * @param at     The live view, or an item. Must be non-NULL.
   * @param name   Its name. `form`, `version`, `items`, `name` and `ended`
   *               belong to the message.
   * @param value  The value. One that is not finite is sent as `null`, which
   *               a screen shows as "–".
   * @return DP_OK; DP_ERR_INVALID for one of those five names, an empty name
   *         or part of one, the name of a group, a name in something that is
   *         a value, or a view from dp_live_open(); DP_ERR_MEMORY.
   */
  int dp_live_set (dp_live_t *at, const char *name, double value);

  /**
   * @brief Set a value that is a text.
   * @param at    The live view, or an item. Must be non-NULL.
   * @param name  Its name, as for dp_live_set().
   * @param text  The text in UTF-8, copied; NULL is sent as `null`.
   * @return As dp_live_set().
   */
  int dp_live_set_text (dp_live_t *at, const char *name, const char *text);

  /**
   * @brief Set `speed` and `sample_rate`, both in MSa/s.
   * @param at  The live view, or an item. Must be non-NULL.
   * @param ns  The time taken for one sample, ns; 0 or less is not known.
   * @param fs  The rate the samples come at, Hz.
   * @return As dp_live_set().
   */
  int dp_live_set_speed (dp_live_t *at, double ns, double fs);

  /**
   * @brief Report that samples of the input never reached the receiver.
   *
   * It adds them up: `input.lost` is their number so far, and `input.lost_ago`
   * the seconds since the last of them, `null` while there are none. Call it
   * with 0 to say that none are known to be lost. A program that can't know
   * never calls it, and then neither is sent.
   *
   * @param live  Must be non-NULL. An item's are the program's.
   * @param n     Samples lost since the last call.
   * @return As dp_live_set().
   */
  int dp_live_lost (dp_live_t *live, uint64_t n);

  /**
   * @brief Report how far the program is behind its input: `input.behind`.
   * @param live     Must be non-NULL. An item's is the program's.
   * @param seconds  Seconds of input that wait.
   * @return As dp_live_set().
   */
  int dp_live_behind (dp_live_t *live, double seconds);

  /**
   * @brief Make the next message due now, whatever the time.
   *
   * For the end of the input, before the values are set for the last time. A
   * receiver's states, its `lock` and its Doppler for example, are set when a
   * message is due, so without this they are up to @ref DP_LIVE_PERIOD_S old
   * in the message that dp_live_destroy() sends. Its frame counts and its last
   * frame are right there without it, and so is every value a program sets
   * itself.
   *
   * @param live  The live view, or an item. Must be non-NULL.
   */
  void dp_live_make_due (dp_live_t *live);

  /**
   * @brief Send the values, if it is time to.
   *
   * The first call sends, and then one call in each @ref DP_LIVE_PERIOD_S.
   * Between those it reads the clock at most. Call it after every push,
   * outside the time you measure.
   *
   * @param live  Must be non-NULL. Never an item.
   * @return DP_OK, also when it is not time yet; DP_ERR_TOO_LARGE for a message
   *         over @ref DP_LIVE_MAX_BYTES, which is not sent and not cut: the
   *         one before stays; DP_ERR_INVALID for a view from dp_live_open();
   *         DP_ERR_MEMORY.
   */
  int dp_live_send (dp_live_t *live);

  /** @name For a viewer
   *  What a screen needs, in this program or in another. A program that only
   *  publishes calls none of these.
   *  @{ */

  /**
   * @brief Read what another program publishes at @p where.
   *
   * Either side can be first: a file is made if there is none, and
   * dp_live_read() gives 0 until something is in it. The setters and
   * dp_live_send() refuse a view opened this way.
   *
   * @param where  As dp_live_create() takes it.
   * @param why    On NULL, receives a static sentence; may be NULL.
   * @return The view, or NULL: the name is none, the file can't be opened, or
   *         it is not a live view's or one of another release, and is left as
   *         it is.
   */
  dp_live_t *dp_live_open (const char *where, const char **why);

  /**
   * @brief The latest message: a dp_header_t and one JSON object.
   *
   * The header's `kind` is DP_KIND_VALUES, its `timestamp_ns` says when the
   * message was made, and its `sequence` counts them from 0. The JSON object
   * begins with `form` (@ref DP_LIVE_FORM) and `version`, the release of
   * doppler that wrote it.
   *
   * @param live     The sender's own view or one from dp_live_open(). Must be
   *                 non-NULL. From any thread.
   * @param out      Receives the message.
   * @param max_out  Capacity of @p out, bytes; @ref DP_LIVE_MAX_BYTES holds
   *                 any.
   * @return Bytes written. 0 when there is no message yet, when one was being
   *         written just then (keep what you have and come back), or when
   *         @p out is too small.
   */
  size_t dp_live_read (const dp_live_t *live, void *out, size_t max_out);

  /**
   * @brief The latest message's JSON object as a C string.
   * @param live     As for dp_live_read().
   * @param out      Receives the text and its closing NUL.
   * @param max_out  Capacity of @p out; @ref DP_LIVE_MAX_BYTES holds any.
   * @return Its length, or 0 as dp_live_read() has it; @p out is then "" if it
   *         has room for that.
   */
  size_t dp_live_read_json (const dp_live_t *live, char *out, size_t max_out);

  /**
   * @brief What is wrong, as a sentence, or NULL when nothing is.
   *
   * Why there is no file, from the start, or why the last message was not
   * sent.
   *
   * @param live  Must be non-NULL.
   * @return A sentence, good until the next dp_live_send() or
   *         dp_live_destroy().
   */
  const char *dp_live_problem (const dp_live_t *live);

  /**
   * @brief The file's path.
   * @param live  Must be non-NULL.
   * @return The path, or NULL when the values are in memory only.
   */
  const char *dp_live_path (const dp_live_t *live);

  /** @} */

#ifdef __cplusplus
}
#endif

#endif /* DP_LIVE_CORE_H */

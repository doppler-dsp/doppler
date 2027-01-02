/**
 * @file console_core.h
 * @brief A screen in the terminal for a program's live values.
 *
 * The program publishes its values with a dp_live_t
 * (doppler/dp_live/dp_live_core.h), and this shows them from inside the same
 * program: a list when there are several receivers, panels for one, the last
 * frame and its data. It is in a library of its own, `doppler::console`.
 *
 * @code
 * #include "doppler/console/console_core.h"
 * #include "doppler/dp_interrupt.h"
 * #include <stdio.h>
 *
 * int
 * main (void)
 * {
 *   const char   *why  = "";
 *   dp_live_t    *live = dp_live_create ("console-example");
 *   dp_console_t *con  = dp_console_start (live, "preset:ccsds415", &why);
 *   if (!con)
 *     printf ("no screen: %s\n", why);      // it runs on without one
 *   for (int k = 0; k < 10 && !dp_interrupted (); k++) // q, Ctrl+C: stop
 *     {
 *       // push samples to a receiver and set its values here
 *       dp_live_set (live, "elapsed", k);
 *       dp_live_send (live);
 *     }
 *   // dp_console_wait (con) here keeps the last values until q
 *   dp_console_stop (con);                  // the terminal is as it was
 *   dp_live_destroy (live);
 *   return 0;
 * }
 * @endcode
 *
 * The screen is drawn in a thread of its own, five times a second. It reads
 * the values as any viewer does, so the program never waits for it.
 */
#ifndef DP_CONSOLE_CORE_H
#define DP_CONSOLE_CORE_H

#include "doppler/dp_live/dp_live_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /** @brief A screen that is being shown. Opaque. */
  typedef struct dp_console dp_console_t;

  /**
   * @brief Show a live view's values in this program's terminal.
   *
   * **`q` and one Ctrl+C ask the program to stop**: both set the library's
   * stop flag, so its loop has to look at dp_interrupted() and end by itself.
   * For that this calls dp_interrupt_on_signal() for `SIGINT` and `SIGTERM`,
   * and for `SIGHUP`, or `SIGBREAK` on Windows, and leaves them so at the end.
   * A program that doesn't look at the flag ends on the second `SIGTERM`, as
   * it would have without a screen on the first; the terminal is given back
   * before. A closed terminal is one request, however often its `SIGHUP`
   * comes, and ends nothing by itself. With several receivers the arrow keys
   * choose one, and Enter shows it alone. Ctrl+Z does nothing meanwhile.
   *
   * **What the program prints is kept** until dp_console_stop(), which prints
   * it: stdout and stderr, each only if it goes to the terminal. It is in a
   * file meanwhile, in the folder the program runs in, named after the screen
   * and the process, such as `ccsds415-4711.log`, or a temporary one when none
   * can be made there. The last line of the screen names it once something has
   * come. After a crash it is still there.
   *
   * @param live    The program's view from dp_live_create(), or one from
   *                dp_live_open(). Never an item. It must live until
   *                dp_console_stop().
   * @param screen  `preset:<name>`, such as `preset:ccsds415` or
   *                `preset:async`; the path of a screen file; or NULL to show
   *                every value by its name.
   * @param why     On NULL, receives a sentence that is good until the next
   *                call, and is left alone otherwise; may be NULL.
   * @return The screen, or NULL: @p screen can't be read, this is not a
   *         terminal, or a screen is already shown in this program. Nothing
   *         is printed or changed then.
   */
  dp_console_t *dp_console_start (const dp_live_t *live, const char *screen,
                                  const char **why);

  /**
   * @brief Wait until the user has pressed `q` or Ctrl+C.
   *
   * For a program that has come to its end by itself, so that its last values
   * stay. Returns at once when a stop has been asked for already.
   *
   * @param con  May be NULL: then it returns at once.
   */
  void dp_console_wait (const dp_console_t *con);

  /**
   * @brief Give the terminal back, and print what was kept.
   *
   * **It takes about 1 s at most, even when the terminal takes no output**: a
   * connection that is frozen, or text that is selected in a Windows console.
   * A program that calls exit() without this has it called for it.
   *
   * @param con  May be NULL. Freed.
   * @return DP_OK, or @ref DP_ERR_TIMEOUT when the terminal took nothing for
   *         that second. Then it may still show the screen, and what was kept
   *         is not printed but stays in its file, if that has a name.
   */
  int dp_console_stop (dp_console_t *con);

#ifdef __cplusplus
}
#endif

#endif /* DP_CONSOLE_CORE_H */

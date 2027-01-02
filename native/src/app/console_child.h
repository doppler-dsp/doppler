/**
 * @file console_child.h
 * @brief A program that doppler-console starts: start it, ask it to end, and
 *        learn what became of it.
 */
#ifndef CONSOLE_CHILD_H
#define CONSOLE_CHILD_H

#include <stddef.h>

/** Room for a sentence. */
#define DP_CHILD_SAY 512

/** A program that has been started. */
typedef struct dp_child dp_child_t;

/**
 * Find a command's program, before anything is started.
 *
 * @param command  The command. Its first word is a path from `folder`, or has
 *                 no slash and is looked for in PATH. Words with a space are
 *                 in double quotes.
 * @param folder   The folder it will run in.
 * @param say      Receives a sentence on NULL, DP_CHILD_SAY bytes.
 * @return Its path, as this program has to write it; free() it. NULL when
 *         there is none that can be run.
 */
char *dp__child_find (const char *command, const char *folder, char *say);

/**
 * Start a program. No shell is involved.
 *
 * It is in a process group of its own, so a Ctrl+C in this terminal doesn't
 * reach it, and its input is empty. When this program is killed, Linux asks it
 * to end as dp__child_ask() does, and Windows ends it; macOS has nothing for
 * that.
 *
 * @param path     From dp__child_find().
 * @param command  The command.
 * @param folder   The folder it runs in.
 * @param log      The file for all that it prints, emptied first.
 * @param say      Receives a sentence on NULL, DP_CHILD_SAY bytes.
 * @return It, or NULL.
 */
dp_child_t *dp__child_start (const char *path, const char *command,
                             const char *folder, const char *log, char *say);

/**
 * Ask it to end: SIGINT, or Ctrl+Break on Windows.
 *
 * @param c  The program.
 */
void dp__child_ask (dp_child_t *c);

/**
 * End it hard, with what it has started itself.
 *
 * @param c  The program.
 */
void dp__child_kill (dp_child_t *c);

/**
 * Whether it has ended. Doesn't wait.
 *
 * @param c    The program.
 * @param how  Receives "", or how it failed, such as "exited with 3" or
 *             "ended by signal 11 (Segmentation fault)"; 100 bytes, and only
 *             when it has ended. One that was asked and had no handler for
 *             it has not failed.
 * @return 1 when it has.
 */
int dp__child_over (dp_child_t *c, char *how);

/**
 * Free it. It has to have ended.
 *
 * @param c  The program; may be NULL.
 */
void dp__child_free (dp_child_t *c);

#endif /* CONSOLE_CHILD_H */

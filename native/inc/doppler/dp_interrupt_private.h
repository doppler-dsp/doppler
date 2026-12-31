/**
 * @file dp_interrupt_private.h
 * @brief How a host language joins doppler's waits. INTERNAL.
 *
 * Installed once, by the Python module that owns the interrupt state
 * (doppler.interrupt), and shared with every other module through that
 * state. A C program installs nothing.
 */
#ifndef DP_INTERRUPT_PRIVATE_H
#define DP_INTERRUPT_PRIVATE_H

#ifdef __cplusplus
extern "C"
{
#endif

  /** @brief Why the host is asked. */
  typedef enum
  {
    DP_INTERRUPT_WAITING,  /**< whether the wait on this thread should end */
    DP_INTERRUPT_SPINNING, /**< the same, from a wait that asks on every turn:
                                answer only once in an interrupt latency */
    DP_INTERRUPT_SIGNALLED, /**< a signal has ended it: run the host's own
                                 handler for that signal first */
    DP_INTERRUPT_RAISED    /**< whether this thread already has an exception
                                to raise when the call returns */
  } dp_interrupt_ask_t;

  /**
   * @brief Asks the host about the wait on this thread.
   * @param ask  The question.
   * @return 1 to end the wait, 0 to go on; for DP_INTERRUPT_SIGNALLED, 1 when
   *         this is the thread that runs the host's handlers.
   */
  typedef int (*dp_interrupt_host_fn) (dp_interrupt_ask_t ask);

  /**
   * @brief Install the host's question. Call it at import, before any wait
   *        can run.
   * @param fn  The question, or NULL for none.
   */
  void dp_interrupt_set_host (dp_interrupt_host_fn fn);

  /**
   * @brief Whether the host will raise for this stop when the call returns.
   *
   * For a wait that a stop ended with something lost.
   *
   * @return 1 if the host raises, so that the caller is told without the
   *         wait's help; 0 if not, which is always so in a C program.
   */
  int dp_interrupt_raised (void);

#ifndef _WIN32
  /**
   * @brief From now on a stop ends the system call it interrupts, with EINTR.
   *
   * Doppler's handlers let such a call go on (`SA_RESTART`). For a write that
   * has to block that would be a wait without end. It holds until
   * dp_restore_signal(), for the handlers that dp_interrupt_on_signal() has
   * installed by now.
   */
  void dp_interrupt_ends_calls (void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* DP_INTERRUPT_PRIVATE_H */

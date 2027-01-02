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

#include "doppler/dp_interrupt_guard/dp_interrupt_guard_procglobal.h"

#include <stdatomic.h>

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
    DP_INTERRUPT_RAISED,    /**< whether this thread already has an exception
                                 to raise when the call returns */
    DP_INTERRUPT_UNWINDING /**< whether a stop is ending the program that
                                makes this call */
  } dp_interrupt_ask_t;

  /**
   * @brief Asks the host about the wait on this thread.
   * @param ask  The question.
   * @return 1 to end the wait, 0 to go on; for DP_INTERRUPT_SIGNALLED, 1 when
   *         this is the thread that runs the host's handlers.
   */
  typedef int (*dp_interrupt_host_fn) (dp_interrupt_ask_t ask);

  /**
   * @brief The state one process shares: the flag, the wait slice, the host.
   *
   * The flag is an atomic, because a signal handler or dp_interrupt() on any
   * thread writes it while waits on other threads read it. A
   * `volatile sig_atomic_t` keeps a handler's write from tearing, but a read
   * in one thread and a write in another are still a data race (#1027).
   *
   * Its shape is here, and not in dp_interrupt.h, for doppler's own parts.
   */
  typedef struct
  {
    atomic_int flag;       /**< STOP_* while a stop is pending, else 0. */
    unsigned   latency_ms; /**< The wait slice, in milliseconds.        */
    /** The host's question, or NULL. Written once, at import, before any wait
        can run; it is here so that one module installs it for all. */
    dp_interrupt_host_fn host;
  } dp_interrupt_shared_t;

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

  /**
   * @brief Whether the host is on its way out because of a stop.
   *
   * For a close. Ctrl+C in Python code sets no flag here: it is an exception,
   * and this call is part of the cleaning up that follows.
   *
   * Inline, and it asks through dp_interrupt_guard_state_ptr(): the stream
   * library is a library of its own, and libdoppler exports public names only.
   *
   * @return 1 if so; 0 if not, which is always so in a C program.
   */
  static inline int
  dp_interrupt_unwinding (void)
  {
    const dp_interrupt_shared_t *state
        = (const dp_interrupt_shared_t *)dp_interrupt_guard_state_ptr ();
    return state->host ? state->host (DP_INTERRUPT_UNWINDING) : 0;
  }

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

/* dp_interrupt — the one flag every blocking wait in doppler consults.
 *
 * Moved here from native/src/stream/stream_core.c when it acquired a second
 * caller. That move is the whole point: stream_core lives in the optional
 * libdoppler_stream component, so a core-only build -- a file writer, a ring
 * buffer, no NATS anywhere -- could not link the primitive it needed. Nothing
 * had to be rewritten to move it, because it never had a NATS dependency: a
 * volatile sig_atomic_t and four accessors over libc.
 *
 * See docs/design/io-termination.md.
 */

#include "doppler/dp_interrupt.h"

#include "doppler/clib_common.h"
#include "doppler/dp_interrupt_guard/dp_interrupt_guard_procglobal.h"
#include "doppler/dp_interrupt_private.h"

#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* A signal handler may touch only a lock-free atomic: an atomic that falls
   back to a lock can deadlock when the handler interrupts a thread that
   already holds that lock. ATOMIC_INT_LOCK_FREE == 2 means "always lock
   free", so the handler's store below is a single machine store. */
_Static_assert (ATOMIC_INT_LOCK_FREE == 2,
                "dp_interrupt: the flag must be lock-free to be "
                "async-signal-safe");

/* The state one process shares: the flag, and the wait slice.

   An atomic, because the flag is written by a signal handler or by
   dp_interrupt() on any thread, and read by waits on other threads. A
   `volatile sig_atomic_t` keeps a handler's write from tearing, but says
   nothing about a read in one thread racing a write in another, which is a
   data race (#1027). A lock-free atomic gives both properties.

   INTERNAL -- it is not in dp_interrupt.h, because nothing outside this
   file has ever needed its shape. The rendezvous below hands it across as
   an opaque `void *`, which is jm's whole contract. */
enum
{
  STOP_BY_CALL   = 1,
  STOP_BY_SIGNAL = 2 /* the host may still have a handler to run for it */
};

typedef struct
{
  atomic_int flag;       /* STOP_* while a stop is pending, else 0 */
  unsigned   latency_ms; /* wait slice, milliseconds */
  /* The host language's question, or NULL. Written once, at import, before
     any wait can run; it is here so that one module installs it for all. */
  dp_interrupt_host_fn host;
} dp_interrupt_shared_t;

/* The state a C build uses: one archive, one copy, nothing to adopt.
   `dp_interrupt_own_state` is the storage; `dp_interrupt_shared` is what
   every read and write actually goes through. They are the same object
   until somebody adopts.

   That indirection exists for ONE reason, and it is not C. A Python
   extension links this file STATICALLY, so every module that wants the flag
   gets its own copy, and CPython loads extensions RTLD_LOCAL so the copies
   never unify -- a stop requested in doppler.interrupt could not reach a
   ring wait in doppler.buffer (doppler#976). One module now owns the state
   and the rest adopt a pointer to it.

   A C binary adopts nothing and pays one pointer dereference on a path
   measured at sub-nanosecond; wfmgen and the C tests behave exactly as
   before. */
static dp_interrupt_shared_t dp_interrupt_own_state
    = { 0, DP_INTERRUPT_LATENCY_DEFAULT_MS, NULL };

/* Read from a signal handler, so it is only ever assigned ONCE, at import,
   before any handler is installed. Never reassigned while a handler could
   run -- which is what makes dereferencing it from one safe. */
static dp_interrupt_shared_t *dp_interrupt_shared = &dp_interrupt_own_state;

#define dp_interrupt_flag (&dp_interrupt_shared->flag)
#define dp_interrupt_latency (dp_interrupt_shared->latency_ms)

/* ── the process-global rendezvous (just-makeit gh-1117) ─────────────────
   These two are the half jm cannot write, and they carry the COMPONENT's
   prefix -- `dp_interrupt_guard` -- rather than this file's, because the
   component is what jm binds: `dp_interrupt` has no manifest fragment,
   while `dp_interrupt_guard`'s core carries these objects. jm generates
   the other half: the owning module (doppler.interrupt) publishes a
   capsule over `_state_ptr()`, and every other linking module imports it
   and calls `_state_adopt()` from its own PyInit_.

   Their prototypes are in the generated
   dp_interrupt_guard/dp_interrupt_guard_procglobal.h, included above so a
   signature that drifts from jm's contract fails to COMPILE rather than
   failing to link in somebody's extension module. */
void *
dp_interrupt_guard_state_ptr (void)
{
  return (void *)dp_interrupt_shared;
}

void
dp_interrupt_guard_state_adopt (void *shared)
{
  /* Adopting the owner's state means adopting its latency too; a module
     that kept its own would answer latency_ms() with a number no wait in
     the process uses. NULL is ignored rather than fatal -- a failed
     rendezvous leaves this module on its own flag, which is exactly the
     pre-existing behaviour and strictly better than a crash at import. */
  if (shared)
    dp_interrupt_shared = (dp_interrupt_shared_t *)shared;
}

void
dp_interrupt (void)
{
  atomic_store (dp_interrupt_flag, STOP_BY_CALL);
}

void
dp_resume (void)
{
  atomic_store (dp_interrupt_flag, 0);
}

int
dp_interrupted (void)
{
  return atomic_load (dp_interrupt_flag) != 0;
}

void
dp_interrupt_set_host (dp_interrupt_host_fn fn)
{
  dp_interrupt_shared->host = fn;
}

static int
poll_stop (int pending, dp_interrupt_ask_t ask)
{
  const dp_interrupt_host_fn host = dp_interrupt_shared->host;
  int flag = pending ? 0 : atomic_load (dp_interrupt_flag);
  if (!flag)
    return host ? host (ask) : 0;
  /* One press sets the flag and also runs the host's own handler, a moment
     later. The wait lets it, once, or the press would end the call now and
     raise again from the caller's next line. */
  if (flag == STOP_BY_SIGNAL && host && host (DP_INTERRUPT_SIGNALLED))
    (void)atomic_compare_exchange_strong (dp_interrupt_flag, &flag,
                                          STOP_BY_CALL);
  return 1;
}

int
dp_interrupt_poll (int pending)
{
  return poll_stop (pending, DP_INTERRUPT_WAITING);
}

int
dp_interrupt_poll_spinning (void)
{
  return poll_stop (0, DP_INTERRUPT_SPINNING);
}

int
dp_interrupt_raised (void)
{
  const dp_interrupt_host_fn host = dp_interrupt_shared->host;
  return host ? host (DP_INTERRUPT_RAISED) : 0;
}

void
dp_set_interrupt_latency_ms (unsigned ms)
{
  dp_interrupt_latency = ms ? ms : DP_INTERRUPT_LATENCY_DEFAULT_MS;
}

unsigned
dp_interrupt_latency_ms (void)
{
  return dp_interrupt_latency;
}

#ifdef _WIN32

/* Windows: one console handler, one armed mask, and ONE table read both
 * ways.
 *
 * `SetConsoleCtrlHandler` REGISTERS into a list rather than replacing:
 * handlers run in reverse registration order, returning FALSE passes the
 * event to the next one, and the last one is the system's own, which ends
 * the process. So the slot table the POSIX path needs for save-and-restore
 * has no counterpart (removal is the same call with FALSE), but whether to
 * pass the event on has to be decided: dp_win_ctrl_handler() does.
 *
 * That is also why this does NOT use `signal(SIGINT, ...)`. The CRT
 * implements SIGINT on top of its own console handler, so installing over
 * it displaces whatever the CRT was about to tell -- CPython's SIGINT
 * handler, in an extension build. Registering alongside and passing the
 * event on lets the chain run through the CRT to the interpreter, which is
 * the property `dp_sig_forward` hand-builds on POSIX.
 */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifndef SIGBREAK
#define SIGBREAK 21
#endif

/* The mapping, and the only place it lives. Install reads sig -> events;
 * the handler reads event -> "is any armed signal interested". One table,
 * both directions, so the two cannot disagree.
 *
 * SIGINT and SIGBREAK are exact: Windows raises CTRL_C_EVENT and
 * CTRL_BREAK_EVENT and they mean what the signals mean.
 *
 * **SIGTERM is doppler's choice, not a platform fact.** The Windows CRT
 * accepts SIGTERM in signal() but the OS never raises it -- only
 * raise(SIGTERM) does. Mapping it onto the close/logoff/shutdown family is
 * this library deciding that "a supervisor is politely asking us to stop"
 * means those events, because that is what wfmgen installs SIGTERM FOR. The
 * alternative -- refusing SIGTERM on Windows -- makes a paced run
 * uninterruptible by anything except Ctrl+C, which is worse and quieter.
 * Stated here and in dp_interrupt.h so a reader does not assume parity.
 *
 * A signal with no entry is refused (DP_ERR_INVALID) rather than silently
 * accepted: an install that reports success and can never fire is the
 * failure this whole file exists to avoid.
 */
static const struct
{
  int   sig;
  DWORD events;
} dp_win_sig_map[] = {
  { SIGINT, 1u << CTRL_C_EVENT },
  { SIGBREAK, 1u << CTRL_BREAK_EVENT },
  { SIGTERM, (1u << CTRL_CLOSE_EVENT) | (1u << CTRL_LOGOFF_EVENT)
                 | (1u << CTRL_SHUTDOWN_EVENT) },
};

/* How often each of them has come, in the map's order. */
static atomic_uint dp_win_came[sizeof dp_win_sig_map / sizeof *dp_win_sig_map];

static DWORD dp_win_armed;     /* CTRL_* events we currently answer to */
static int   dp_win_installed; /* our handler is in the chain */

/* A close, logoff or shutdown is under way, and the handler is in it until
   the process ends. SetConsoleCtrlHandler() is not to be called from then
   on: Windows does not say whether it waits for a running handler, and one
   that did would hang the program in its last call, dp_restore_signal(). */
static atomic_int dp_win_ending;

static DWORD
dp_win_events_for (int sig)
{
  for (size_t i = 0; i < sizeof dp_win_sig_map / sizeof *dp_win_sig_map; i++)
    if (dp_win_sig_map[i].sig == sig)
      return dp_win_sig_map[i].events;
  return 0;
}

/* Whether the C runtime has somebody to tell: a signal() handler, or
 * SIG_IGN, for the signal it raises on this event. SIG_GET reads the
 * disposition without replacing it. SIG_ERR counts as nobody: a wrong "yes"
 * ends the process, a wrong "no" only leaves a handler uncalled. */
static int
dp_win_crt_listens (DWORD type)
{
  void (*h) (int) = signal (type == CTRL_C_EVENT ? SIGINT : SIGBREAK, SIG_GET);
  return h != SIG_DFL && h != SIG_ERR;
}

/* FALSE passes the event on, and past the last handler that means the
 * system ends the process (doppler#4132). So Ctrl+C and Ctrl+Break go on
 * only when the C runtime will answer them; otherwise the request is the
 * whole answer and TRUE ends the matter, as on POSIX, where a displaced
 * SIG_DFL is not run either.
 *
 * A handler registered directly with SetConsoleCtrlHandler() before ours
 * cannot be asked about, so it is not reached unless the runtime listens
 * too: a missed notification, against a killed process and a lost capture.
 *
 * Close, logoff and shutdown never return (doppler#4134). Windows ends the
 * process when its handlers do, or when its own time is up, so the time the
 * program has to finish is the time spent here. It needs no call to say it
 * has: a program that returns from main() ends without waiting for this
 * thread. */
static BOOL WINAPI
dp_win_ctrl_handler (DWORD type)
{
  if (type >= 32 || !(dp_win_armed & (1u << type)))
    return FALSE;

  const int ends = type != CTRL_C_EVENT && type != CTRL_BREAK_EVENT;
  if (ends)
    atomic_store (&dp_win_ending, 1);

  for (size_t i = 0; i < sizeof dp_win_sig_map / sizeof *dp_win_sig_map; i++)
    if (dp_win_sig_map[i].events & (1u << type))
      atomic_fetch_add (&dp_win_came[i], 1u);
  atomic_store (dp_interrupt_flag, STOP_BY_SIGNAL);

  while (ends)
    Sleep (INFINITE);
  return !dp_win_crt_listens (type);
}

int
dp_interrupt_on_signal (int sig)
{
  DWORD ev = dp_win_events_for (sig);
  if (!ev)
    return DP_ERR_INVALID;

  if (!dp_win_installed && !atomic_load (&dp_win_ending))
    {
      if (!SetConsoleCtrlHandler (dp_win_ctrl_handler, TRUE))
        return DP_ERR_INVALID;
      dp_win_installed = 1;
    }
  if (!(dp_win_armed & ev))
    for (size_t i = 0; i < sizeof dp_win_sig_map / sizeof *dp_win_sig_map; i++)
      if (dp_win_sig_map[i].sig == sig)
        atomic_store (&dp_win_came[i], 0u);
  dp_win_armed |= ev;
  return DP_OK;
}

unsigned
dp_interrupt_signals (int sig)
{
  for (size_t i = 0; i < sizeof dp_win_sig_map / sizeof *dp_win_sig_map; i++)
    if (dp_win_sig_map[i].sig == sig
        && (dp_win_armed & dp_win_sig_map[i].events))
      return atomic_load (&dp_win_came[i]);
  return 0;
}

int
dp_restore_signal (int sig)
{
  DWORD ev = dp_win_events_for (sig);
  if (!ev || !(dp_win_armed & ev))
    return DP_ERR_INVALID;

  dp_win_armed &= ~ev;
  if (!dp_win_armed && dp_win_installed && !atomic_load (&dp_win_ending))
    {
      SetConsoleCtrlHandler (dp_win_ctrl_handler, FALSE);
      dp_win_installed = 0;
    }
  return DP_OK;
}

#else /* POSIX */

/* Eight is not a budget anyone reasoned about, it is "more signals than a
   program sensibly interrupts on". Installing on a ninth fails loudly
   rather than silently forgetting the handler it replaced. */
#define DP_SIG_SLOTS ((int)DP_INTERRUPT_MAX_SIGNALS)
static struct
{
  int              sig;
  struct sigaction prev;
  int              used;
  atomic_uint      came; /* how often, since it was installed */
} dp_sig_slots[DP_SIG_SLOTS];

static void
dp_sig_forward (int sig, siginfo_t *info, void *uctx)
{
  /* A lock-free atomic (the static assert above), so this is
     async-signal-safe. */
  atomic_store (dp_interrupt_flag, STOP_BY_SIGNAL);

  /* Chain. The previous handler is usually an interpreter's own, and its
     absence is how "Ctrl+C works during a receive" turns into "Ctrl+C
     works ONLY during a receive". */
  for (int i = 0; i < DP_SIG_SLOTS; i++)
    {
      if (!dp_sig_slots[i].used || dp_sig_slots[i].sig != sig)
        continue;
      atomic_fetch_add (&dp_sig_slots[i].came, 1u);
      struct sigaction *p = &dp_sig_slots[i].prev;
      if ((p->sa_flags & SA_SIGINFO) && p->sa_sigaction)
        p->sa_sigaction (sig, info, uctx);
      else if (p->sa_handler != SIG_DFL && p->sa_handler != SIG_IGN
               && p->sa_handler)
        p->sa_handler (sig);
      return;
    }
}

int
dp_interrupt_on_signal (int sig)
{
  int slot = -1;
  for (int i = 0; i < DP_SIG_SLOTS; i++)
    {
      if (dp_sig_slots[i].used && dp_sig_slots[i].sig == sig)
        return DP_OK; /* already ours; installing twice chains to us */
      if (slot < 0 && !dp_sig_slots[i].used)
        slot = i;
    }
  if (slot < 0)
    return DP_ERR_INVALID;

  atomic_store (&dp_sig_slots[slot].came, 0u);
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = dp_sig_forward;
  sa.sa_flags     = SA_SIGINFO | SA_RESTART;
  sigemptyset (&sa.sa_mask);

  if (sigaction (sig, &sa, &dp_sig_slots[slot].prev) != 0)
    return DP_ERR_INVALID;

  dp_sig_slots[slot].sig  = sig;
  dp_sig_slots[slot].used = 1;
  return DP_OK;
}

unsigned
dp_interrupt_signals (int sig)
{
  for (int i = 0; i < DP_SIG_SLOTS; i++)
    if (dp_sig_slots[i].used && dp_sig_slots[i].sig == sig)
      return atomic_load (&dp_sig_slots[i].came);
  return 0;
}

void
dp_interrupt_ends_calls (void)
{
  for (int i = 0; i < DP_SIG_SLOTS; i++)
    {
      struct sigaction sa;
      if (!dp_sig_slots[i].used
          || sigaction (dp_sig_slots[i].sig, NULL, &sa) != 0
          || !(sa.sa_flags & SA_SIGINFO) || sa.sa_sigaction != dp_sig_forward)
        continue;
      sa.sa_flags &= ~SA_RESTART;
      (void)sigaction (dp_sig_slots[i].sig, &sa, NULL);
    }
}

int
dp_restore_signal (int sig)
{
  for (int i = 0; i < DP_SIG_SLOTS; i++)
    {
      if (!dp_sig_slots[i].used || dp_sig_slots[i].sig != sig)
        continue;
      int rc               = sigaction (sig, &dp_sig_slots[i].prev, NULL);
      dp_sig_slots[i].used = 0;
      return (rc == 0) ? DP_OK : DP_ERR_INVALID;
    }
  return DP_ERR_INVALID;
}

#endif /* _WIN32 */

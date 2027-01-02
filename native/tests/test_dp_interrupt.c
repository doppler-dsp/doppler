/* test_dp_interrupt — the flag every blocking wait in doppler consults.
 *
 * Small surface, and worth its own test for one reason: it is the primitive
 * three transports now depend on to be stoppable, so a regression here is
 * silent everywhere at once. See docs/design/io-termination.md.
 */

#include "doppler/dp_interrupt.h"
#include "doppler/dp_interrupt_private.h"

#include "doppler/dp_interrupt_guard/dp_interrupt_guard_procglobal.h"
#include "dp_test.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
/* Set by the previous handler, to prove chaining actually calls it. */
static volatile sig_atomic_t prior_ran = 0;

static void
prior_handler (int sig)
{
  (void)sig;
  prior_ran = 1;
}
#endif

static void
test_flag_round_trip (void)
{
  dp_resume ();
  DP_CHECK (dp_interrupted () == 0);

  dp_interrupt ();
  DP_CHECK (dp_interrupted () != 0);

  /* Sticky: asking twice does not clear it. One handler firing may have to
     release several parked loops. */
  DP_CHECK (dp_interrupted () != 0);

  dp_resume ();
  DP_CHECK (dp_interrupted () == 0);
}

/* The flag is a flag: however often a stop is asked for, it reads 1, and one
   dp_resume() clears it (#4269).

   Sabotage: `atomic_fetch_add (flag, 1)` in dp_interrupt(). */
static void
test_a_second_request_adds_nothing (void)
{
  dp_resume ();
  for (int i = 0; i < 5; i++)
    {
      dp_interrupt ();
      DP_CHECK (dp_interrupted () == 1);
    }
  dp_resume ();
  DP_CHECK (dp_interrupted () == 0);
}

/* What a wait asks. In C that is the flag, and a wait that began after the
   stop goes on; with a host language installed the host is asked too, and
   its stop ends that wait as well (#4269).

   Sabotage: ignore `pending`, or do not ask the host. */
static int                host_says, host_asked;
static dp_interrupt_ask_t host_ask;
static int
host (dp_interrupt_ask_t ask)
{
  host_asked++;
  host_ask = ask;
  return host_says;
}

static void
test_what_a_wait_asks (void)
{
  dp_resume ();
  DP_CHECK (dp_interrupt_poll (0) == 0);
  DP_CHECK (dp_interrupt_poll_spinning () == 0);
  dp_interrupt ();
  DP_CHECK (dp_interrupt_poll (0) == 1);
  DP_CHECK (dp_interrupt_poll_spinning () == 1);
  DP_CHECK (dp_interrupt_poll (1) == 0);
  dp_resume ();

  dp_interrupt_set_host (host);
  DP_CHECK (dp_interrupt_poll (0) == 0 && host_asked == 1);
  host_says = 1;
  DP_CHECK (dp_interrupt_poll (0) == 1 && host_ask == DP_INTERRUPT_WAITING);
  DP_CHECK (dp_interrupt_poll_spinning () == 1
            && host_ask == DP_INTERRUPT_SPINNING);
  DP_CHECK (dp_interrupted () == 0); /* the flag alone, always */
  dp_interrupt ();
  DP_CHECK (dp_interrupt_poll (1) == 1);
  host_asked = 0;
  DP_CHECK (dp_interrupt_poll (0) == 1 && host_asked == 0);
  dp_interrupt_set_host (NULL);
  dp_resume ();
}

static void
test_latency_knob (void)
{
  dp_set_interrupt_latency_ms (250);
  DP_CHECK (dp_interrupt_latency_ms () == 250);

  /* 0 selects the default rather than meaning "never wake". */
  dp_set_interrupt_latency_ms (0);
  DP_CHECK (dp_interrupt_latency_ms () == DP_INTERRUPT_LATENCY_DEFAULT_MS);
}

/* Everything from here to the matching #endif installs POSIX signal
 * handlers: SIGUSR1/2, SIGKILL, SIGCHLD and friends, `struct sigaction`,
 * `sigemptyset`. None of them exist on Windows, where dp_interrupt delivers
 * through console control events instead (SetConsoleCtrlHandler). raise()
 * there goes through the CRT's signal() table and never reaches a console
 * handler, so these cannot be ported by swapping signal numbers: the #else
 * half sends real console events instead. The tests outside this region run
 * on every platform. */
#ifndef _WIN32
static void
test_signal_sets_the_flag (void)
{
  dp_resume ();
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);

  raise (SIGUSR1);
  DP_CHECK (dp_interrupted () != 0);

  DP_CHECK (dp_restore_signal (SIGUSR1) == DP_OK);
  dp_resume ();
}

/* One signal sets the flag and runs the host's own handler. The first wait to
   end lets that handler run, so that it does not raise a second time later;
   the waits after it end at once, and so do those on another thread, whose
   host answers 0. Sabotage: ask for SIGNALLED never, or every time. */
static void
test_a_signal_lets_the_host_run_its_handler (void)
{
  dp_resume ();
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);
  dp_interrupt_set_host (host);
  raise (SIGUSR1);
  host_asked = host_says = 0; /* not the thread that runs handlers */
  DP_CHECK (dp_interrupt_poll (0) == 1 && host_asked == 1);
  host_says = 1;
  DP_CHECK (dp_interrupt_poll_spinning () == 1 && host_asked == 2);
  DP_CHECK (host_ask == DP_INTERRUPT_SIGNALLED);
  DP_CHECK (dp_interrupt_poll (0) == 1 && host_asked == 2);
  DP_CHECK (dp_interrupted () == 1);
  dp_interrupt_set_host (NULL);
  DP_CHECK (dp_restore_signal (SIGUSR1) == DP_OK);
  dp_resume ();
}

static void
test_installing_twice_is_not_an_error (void)
{
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);
  /* Second install must NOT chain to ourselves -- that would make the
     handler call itself through the saved slot. */
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);
  DP_CHECK (dp_restore_signal (SIGUSR1) == DP_OK);
}

/* Each arrival counts, for its own signal only, and from the install on. */
static void
test_arrivals_are_counted (void)
{
  DP_CHECK (dp_interrupt_signals (SIGUSR1) == 0);
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);
  DP_CHECK (dp_interrupt_on_signal (SIGUSR2) == DP_OK);
  DP_CHECK (dp_interrupt_signals (SIGUSR1) == 0);
  raise (SIGUSR1);
  raise (SIGUSR1);
  raise (SIGUSR2);
  dp_interrupt (); /* no signal */
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);
  DP_CHECK (dp_interrupt_signals (SIGUSR1) == 2);
  DP_CHECK (dp_interrupt_signals (SIGUSR2) == 1);
  dp_resume (); /* clears the flag, not the count */
  DP_CHECK (dp_interrupt_signals (SIGUSR1) == 2);
  dp_restore_signal (SIGUSR1);
  DP_CHECK (dp_interrupt_signals (SIGUSR1) == 0);
  DP_CHECK (dp_interrupt_on_signal (SIGUSR1) == DP_OK);
  DP_CHECK (dp_interrupt_signals (SIGUSR1) == 0);
  dp_restore_signal (SIGUSR1);
  dp_restore_signal (SIGUSR2);
  dp_resume ();
}

static void
test_chaining_calls_the_previous_handler (void)
{
  struct sigaction sa;
  sigemptyset (&sa.sa_mask);
  sa.sa_flags   = 0;
  sa.sa_handler = prior_handler;
  DP_CHECK (sigaction (SIGUSR2, &sa, NULL) == 0);

  prior_ran = 0;
  dp_resume ();
  DP_CHECK (dp_interrupt_on_signal (SIGUSR2) == DP_OK);

  raise (SIGUSR2);

  /* Both halves: ours ran, and so did the one we displaced. Without the
     chain, "Ctrl+C works during a receive" becomes "Ctrl+C works ONLY
     during a receive". */
  DP_CHECK (dp_interrupted () != 0);
  DP_CHECK (prior_ran == 1);

  DP_CHECK (dp_restore_signal (SIGUSR2) == DP_OK);
  dp_resume ();
}

static void
test_restoring_what_was_never_installed_fails (void)
{
  DP_CHECK (dp_restore_signal (SIGUSR2) == DP_ERR_INVALID);
}

static void
test_restore_puts_the_old_handler_back (void)
{
  struct sigaction sa;
  sigemptyset (&sa.sa_mask);
  sa.sa_flags   = 0;
  sa.sa_handler = prior_handler;
  DP_CHECK (sigaction (SIGUSR2, &sa, NULL) == 0);

  DP_CHECK (dp_interrupt_on_signal (SIGUSR2) == DP_OK);
  DP_CHECK (dp_restore_signal (SIGUSR2) == DP_OK);

  /* After restoring, the signal must reach the ORIGINAL handler and must
     no longer set our flag. */
  prior_ran = 0;
  dp_resume ();
  raise (SIGUSR2);
  DP_CHECK (prior_ran == 1);
  DP_CHECK (dp_interrupted () == 0);

  sa.sa_handler = SIG_DFL;
  DP_CHECK (sigaction (SIGUSR2, &sa, NULL) == 0);
}

/* Set by a SA_SIGINFO predecessor, to prove the three-argument chain. */
static volatile sig_atomic_t prior_si_ran = 0;

static void
prior_sigaction (int sig, siginfo_t *info, void *uctx)
{
  (void)sig;
  (void)info;
  (void)uctx;
  prior_si_ran = 1;
}

/* The displaced handler may be a SA_SIGINFO one -- CPython's is -- so the
   chain has to call it through sa_sigaction with all three arguments, not
   through sa_handler. Getting this wrong silently drops the interpreter's
   own handler. */
static void
test_chaining_calls_a_sigaction_predecessor (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = prior_sigaction;
  sa.sa_flags     = SA_SIGINFO;
  sigemptyset (&sa.sa_mask);
  DP_CHECK (sigaction (SIGUSR2, &sa, NULL) == 0);

  prior_si_ran = 0;
  dp_resume ();
  DP_CHECK (dp_interrupt_on_signal (SIGUSR2) == DP_OK);

  raise (SIGUSR2);

  DP_CHECK (dp_interrupted () != 0);
  DP_CHECK (prior_si_ran == 1);

  DP_CHECK (dp_restore_signal (SIGUSR2) == DP_OK);
  dp_resume ();

  memset (&sa, 0, sizeof sa);
  sa.sa_handler = SIG_DFL;
  DP_CHECK (sigaction (SIGUSR2, &sa, NULL) == 0);
}

/* A signal that cannot be caught fails the install rather than reporting a
   success nobody can rely on. */
static void
test_uncatchable_signal_is_refused (void)
{
  DP_CHECK (dp_interrupt_on_signal (SIGKILL) == DP_ERR_INVALID);
}

/* The slot table is finite. Filling it must refuse the next install rather
   than silently forget the handler it would have displaced. */
static void
test_slot_exhaustion_is_refused (void)
{
  static const int sigs[] = { SIGUSR1, SIGUSR2, SIGCHLD, SIGCONT,
                              SIGURG,  SIGXCPU, SIGXFSZ, SIGVTALRM };
  const int        n      = (int)(sizeof sigs / sizeof sigs[0]);

  for (int i = 0; i < n; i++)
    DP_CHECK (dp_interrupt_on_signal (sigs[i]) == DP_OK);

  /* A ninth, distinct from all eight above. */
  DP_CHECK (dp_interrupt_on_signal (SIGPROF) == DP_ERR_INVALID);

  for (int i = 0; i < n; i++)
    DP_CHECK (dp_restore_signal (sigs[i]) == DP_OK);
  dp_resume ();
}

#else /* _WIN32 */

/* Windows: a real Ctrl+C, and who hears it (doppler#4132), and a console
 * window that is closed (doppler#4134).
 *
 * A console event goes to every process on the console, and the outcome
 * under test is whether the process DIES, so each case is this program run
 * again as a child, in a console of its own, sending the event to itself.
 * The child's exit code is the evidence: what it survived with, or the
 * system's STATUS_CONTROL_C_EXIT.
 *
 * Sabotage: `return FALSE` always in dp_win_ctrl_handler() and every "armed
 * alone" case dies; `return TRUE` always and the signal() handlers are no
 * longer heard. Return from it at all on a close and "the window is closed,
 * armed" dies, and the program that never looks is ended too soon. */
#define WIN_DIED 0xC000013Aul
#define WIN_LIVED(flag, heard) (0x100ul | (flag) << 4 | (heard))

enum win_other
{
  OTHER_NONE,
  OTHER_SIGNAL_BEFORE,
  OTHER_IGNORE_BEFORE,
  OTHER_CONSOLE_BEFORE,
  OTHER_CONSOLE_AFTER,
  OTHER_SIGNAL_AFTER,
  OTHER_ANSWERS_AFTER, /* a console handler that returns TRUE */
  OTHER_BREAK_BEFORE,  /* signal(SIGBREAK, ...), for an event that is not */
  OTHER_BREAK_AFTER,   /*   Ctrl+Break */
  OTHER_NEVER_LOOKS    /* the program itself, which ignores the flag */
};

static const struct win_case
{
  const char    *what;
  int            sig;
  enum win_other other; /* who else is listening */
  int            arm, restore, presses;
  unsigned long  want;
} win_cases[] = {
  { "nothing armed: the event is real", SIGINT, OTHER_NONE, 0, 0, 1,
    WIN_DIED },
  { "armed alone", SIGINT, OTHER_NONE, 1, 0, 1, WIN_LIVED (1, 0) },
  { "armed alone, pressed twice", SIGINT, OTHER_NONE, 1, 0, 2,
    WIN_LIVED (1, 0) },
  { "armed, then restored", SIGINT, OTHER_NONE, 1, 1, 1, WIN_DIED },
  { "after a signal() handler", SIGINT, OTHER_SIGNAL_BEFORE, 1, 0, 1,
    WIN_LIVED (1, 1) },
  /* The CRT resets a handler to SIG_DFL as it calls it, so the second
     press finds nobody. */
  { "after a one-shot signal() handler, pressed twice", SIGINT,
    OTHER_SIGNAL_BEFORE, 1, 0, 2, WIN_LIVED (1, 1) },
  { "after SIG_IGN", SIGINT, OTHER_IGNORE_BEFORE, 1, 0, 1, WIN_LIVED (1, 0) },
  { "after a console handler, which is not reached", SIGINT,
    OTHER_CONSOLE_BEFORE, 1, 0, 1, WIN_LIVED (1, 0) },
  { "before a console handler", SIGINT, OTHER_CONSOLE_AFTER, 1, 0, 1,
    WIN_LIVED (1, 1) },
  { "before a signal() handler, which answers alone", SIGINT,
    OTHER_SIGNAL_AFTER, 1, 0, 1, WIN_LIVED (0, 1) },
  { "Ctrl+Break, armed alone", SIGBREAK, OTHER_NONE, 1, 0, 1,
    WIN_LIVED (1, 0) },
  { "Ctrl+Break, after a signal() handler", SIGBREAK, OTHER_SIGNAL_BEFORE, 1,
    0, 1, WIN_LIVED (1, 1) },
  { "the window is closed, nothing armed", SIGTERM, OTHER_NONE, 0, 0, 1,
    WIN_DIED },
  { "the window is closed, armed", SIGTERM, OTHER_NONE, 1, 0, 1,
    WIN_LIVED (1, 0) },
  { "the window is closed, and the program never looks", SIGTERM,
    OTHER_NEVER_LOOKS, 1, 0, 1, WIN_DIED },
  { "the window is closed, before a console handler that passes it on",
    SIGTERM, OTHER_CONSOLE_AFTER, 1, 0, 1, WIN_LIVED (1, 1) },
  { "the window is closed, before a console handler that answers", SIGTERM,
    OTHER_ANSWERS_AFTER, 1, 0, 1, WIN_DIED },
  { "the window is closed, after a SIGBREAK handler", SIGTERM,
    OTHER_BREAK_BEFORE, 1, 0, 1, WIN_LIVED (1, 0) },
  { "the window is closed, before a SIGBREAK handler", SIGTERM,
    OTHER_BREAK_AFTER, 1, 0, 1, WIN_DIED },
};
#define WIN_CASES (sizeof win_cases / sizeof *win_cases)

static volatile LONG win_heard;

static void
win_on_signal (int sig)
{
  (void)sig;
  InterlockedIncrement (&win_heard);
}

static BOOL WINAPI
win_on_event (DWORD type)
{
  (void)type;
  InterlockedIncrement (&win_heard);
  return FALSE;
}

static BOOL WINAPI
win_answers_event (DWORD type)
{
  (void)type;
  InterlockedIncrement (&win_heard);
  return TRUE;
}

/* The least a program that never looks must last. Windows allows it 5,000 ms
   by default, and ended it at once when our handler returned. A lower bound
   only: a slow machine adds to it. */
#define WIN_HELD_MS 3000

/* Longer than Windows gives a closed window's program, so that a program
   still here after it was not ended. */
#define WIN_CLOSE_MS 15000

/* Close this program's own console window, as its X button does, and finish
   as a program with files to close would: some time after the flag. */
static int
win_close_child (const struct win_case *c)
{
  const HWND window = GetConsoleWindow ();
  if (!window || !PostMessageA (window, WM_CLOSE, 0, 0))
    return 4;
  for (int ms = 0; ms < WIN_CLOSE_MS; ms += 10)
    {
      if (dp_interrupted () && c->other != OTHER_NEVER_LOOKS)
        {
          Sleep (1000);
          if (dp_restore_signal (c->sig) != DP_OK)
            return 3;
          return (int)WIN_LIVED ((unsigned long)dp_interrupted (),
                                 (unsigned long)win_heard);
        }
      Sleep (10);
    }
  return 5;
}

static int
win_child (const struct win_case *c)
{
  /* "Ignore Ctrl+C" is inherited, and a CI runner may have set it. */
  SetConsoleCtrlHandler (NULL, FALSE);

  if (c->other == OTHER_SIGNAL_BEFORE)
    signal (c->sig, win_on_signal);
  if (c->other == OTHER_IGNORE_BEFORE)
    signal (c->sig, SIG_IGN);
  if (c->other == OTHER_BREAK_BEFORE)
    signal (SIGBREAK, win_on_signal);
  if (c->other == OTHER_CONSOLE_BEFORE)
    SetConsoleCtrlHandler (win_on_event, TRUE);
  if (c->arm && dp_interrupt_on_signal (c->sig) != DP_OK)
    return 2;
  if (c->other == OTHER_SIGNAL_AFTER)
    signal (c->sig, win_on_signal);
  if (c->other == OTHER_BREAK_AFTER)
    signal (SIGBREAK, win_on_signal);
  if (c->other == OTHER_CONSOLE_AFTER)
    SetConsoleCtrlHandler (win_on_event, TRUE);
  if (c->other == OTHER_ANSWERS_AFTER)
    SetConsoleCtrlHandler (win_answers_event, TRUE);
  if (c->restore && dp_restore_signal (c->sig) != DP_OK)
    return 3;
  if (c->sig == SIGTERM)
    return win_close_child (c);

  /* What the case must end with. The first press leaves all of it: the CRT
     drops the signal() handler as it calls it. */
  const int flag  = c->want == WIN_DIED ? -1 : (int)(c->want >> 4 & 0xF);
  const int heard = (int)(c->want & 0xF);
  for (int i = 1; i <= c->presses; i++)
    {
      if (!GenerateConsoleCtrlEvent (
              c->sig == SIGINT ? CTRL_C_EVENT : CTRL_BREAK_EVENT, 0))
        return 4;
      /* The event arrives on a thread of its own, which sets the flag first
         and calls the next listener after. Wait for all that this press
         leaves, or for the system to end us, then a little for anything it
         should not. A second press leaves nothing new. */
      for (int ms = 0;
           ms < 5000 && (dp_interrupted () != flag || win_heard != heard);
           ms += 10)
        Sleep (10);
      Sleep (100);
    }
  /* Who set the flag has counted, each press once. */
  if (dp_interrupted ()
      && dp_interrupt_signals (c->sig) != (unsigned)c->presses)
    return 5;
  return (int)WIN_LIVED ((unsigned long)dp_interrupted (),
                         (unsigned long)win_heard);
}

static void
test_a_real_console_event (void)
{
  char exe[MAX_PATH], cmd[MAX_PATH + 32];
  DP_CHECK (GetModuleFileNameA (NULL, exe, sizeof exe) < sizeof exe);

  for (size_t i = 0; i < WIN_CASES; i++)
    {
      STARTUPINFOA        si = { sizeof si };
      PROCESS_INFORMATION pi;
      DWORD               got = 0;
      si.dwFlags              = STARTF_USESHOWWINDOW;
      si.wShowWindow          = SW_HIDE;
      snprintf (cmd, sizeof cmd, "\"%s\" %zu", exe, i);
      const ULONGLONG t0 = GetTickCount64 ();
      if (!CreateProcessA (NULL, cmd, NULL, NULL, FALSE, CREATE_NEW_CONSOLE,
                           NULL, NULL, &si, &pi))
        {
          DP_CHECK_MSG (0, "the child did not start");
          return;
        }
      if (WaitForSingleObject (pi.hProcess, 30000) != WAIT_OBJECT_0)
        TerminateProcess (pi.hProcess, 1);
      WaitForSingleObject (pi.hProcess, INFINITE);
      const ULONGLONG ms = GetTickCount64 () - t0;
      GetExitCodeProcess (pi.hProcess, &got);
      CloseHandle (pi.hThread);
      CloseHandle (pi.hProcess);
      if (got != win_cases[i].want)
        printf ("  exit 0x%lX, expected 0x%lX\n", got, win_cases[i].want);
      DP_CHECK_MSG (got == win_cases[i].want, win_cases[i].what);
      if (win_cases[i].other == OTHER_NEVER_LOOKS)
        {
          if (ms < WIN_HELD_MS)
            printf ("  ended after %llu ms\n", ms);
          DP_CHECK_MSG (ms >= WIN_HELD_MS, "the window was held open");
        }
    }
}

#endif /* _WIN32 */

/* The process-global rendezvous, at the layer that owns it.
 *
 * The DEFECT it exists for (doppler#976) is invisible here by construction:
 * it needs several `.so` files in one process, so the gate that reproduces
 * it is src/doppler/tests/test_interrupt_is_process_wide.py. What C can
 * pin, and what nothing else does, is that the two accessors just-makeit
 * generates calls to actually redirect the reads -- an adopt that silently
 * did nothing would leave that Python gate proving only that an import
 * succeeded.
 *
 * Restores the module's own state at the end, because every other test in
 * this file reads through the same pointer. */
static void
test_adopting_a_foreign_state_redirects_the_flag (void)
{
  void *own = dp_interrupt_guard_state_ptr ();
  DP_CHECK (own != NULL);

  dp_resume ();
  dp_set_interrupt_latency_ms (250);
  DP_CHECK (dp_interrupt_latency_ms () == 250);

  /* A second state. The contract is `void *` and carries no size, so the
     test cannot ask how big one is -- it over-allocates generously and
     over-aligns, which is sound for a buffer only ever WRITTEN through.
     It must not be seeded by copying the real state: `own` points at an
     object of the shape this TU uses, not at 64 bytes, and a memcpy of
     `sizeof foreign` from it reads past the end of a global. That is the
     bug ASAN caught here -- the buffer knew a size the source did not.
     Zero is the seed it wanted anyway: static storage is already zeroed,
     which for any layout of this state is a clear flag. */
  static union
  {
    unsigned char bytes[sizeof (void *) * 8];
    long double   align_ld;
    void         *align_p;
  } foreign;
  dp_interrupt_guard_state_adopt (&foreign);
  DP_CHECK (dp_interrupt_guard_state_ptr () == (void *)&foreign);

  /* Writes land in the adopted state, not the original. */
  dp_set_interrupt_latency_ms (37);
  DP_CHECK (dp_interrupt_latency_ms () == 37);
  dp_interrupt ();
  DP_CHECK (dp_interrupted ());

  /* NULL is ignored rather than obeyed: a failed rendezvous must not
     replace a working state with an unusable one. */
  dp_interrupt_guard_state_adopt (NULL);
  DP_CHECK (dp_interrupt_guard_state_ptr () == (void *)&foreign);

  /* Back to this TU's own state, which must still hold what it held. */
  dp_interrupt_guard_state_adopt (own);
  DP_CHECK (dp_interrupt_guard_state_ptr () == own);
  DP_CHECK (dp_interrupt_latency_ms () == 250);
  DP_CHECK (!dp_interrupted ());

  dp_set_interrupt_latency_ms (0);
  dp_resume ();
}

int
main (int argc, char **argv)
{
#ifdef _WIN32
  if (argc > 1)
    return win_child (&win_cases[(size_t)atoi (argv[1]) % WIN_CASES]);
#else
  (void)argc;
  (void)argv;
#endif
  test_flag_round_trip ();
  test_a_second_request_adds_nothing ();
  test_what_a_wait_asks ();
  test_adopting_a_foreign_state_redirects_the_flag ();
  test_latency_knob ();
#ifndef _WIN32
  test_signal_sets_the_flag ();
  test_a_signal_lets_the_host_run_its_handler ();
  test_installing_twice_is_not_an_error ();
  test_arrivals_are_counted ();
  test_chaining_calls_the_previous_handler ();
  test_restoring_what_was_never_installed_fails ();
  test_restore_puts_the_old_handler_back ();
  test_chaining_calls_a_sigaction_predecessor ();
  test_uncatchable_signal_is_refused ();
  test_slot_exhaustion_is_refused ();
#else
  test_a_real_console_event ();
#endif

  DP_TEST_END ("test_dp_interrupt");
}

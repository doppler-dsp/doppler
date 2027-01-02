/**
 * @file test_console_core.c
 * @brief A program with the console in it, run in a terminal whose other end
 *        is this test: what it shows, what its keys do, and that everything
 *        is given back at every end.
 */
#include "doppler/console/console_core.h"
#include "doppler/dp_interrupt.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include "term_run.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define KILL_ME() TerminateProcess (GetCurrentProcess (), 9)
#else
#define KILL_ME() raise (SIGKILL)
#endif

/* ── the program ──────────────────────────────────────────────────────── */

/* The terminal as the program sees it: the same before and after. */
static long
modes (void)
{
#ifdef _WIN32
  DWORD in = 0, out = 0;
  GetConsoleMode (GetStdHandle (STD_INPUT_HANDLE), &in);
  GetConsoleMode (GetStdHandle (STD_OUTPUT_HANDLE), &out);
  return (long)(in << 8 | out);
#else
  return 0; /* the test has the terminal open itself */
#endif
}

#ifndef _WIN32

/* A child of fork() has the memory of a thread that isn't there: no leak.
   The leak checker asks for this by name. */
static int    is_child;
static double child_end;
int           __lsan_is_turned_off (void);
int
__lsan_is_turned_off (void)
{
  return is_child;
}

/* Runs after the console's own handler. A child has no screen to give back,
   and must not wait for the thread that it doesn't have. */
static void
child_left (void)
{
  if (is_child && now_s () - child_end > 0.5)
    _exit (1);
}

#endif

static void
values (dp_live_t *live, const char *how, int k)
{
  if (!strcmp (how, "stuck"))
    for (int i = 0; i < 100; i++)
      {
        char name[16];
        snprintf (name, sizeof name, "v%d", i);
        dp_live_set (live, name, sin (k + i));
      }
  const int n = !strcmp (how, "many") ? 3 : 1;
  dp_live_set (live, "elapsed", k);
  dp_live_set (live, "carrier", 2.2);
  for (int i = 0; i < n; i++)
    {
      dp_live_t *at = n > 1 ? dp_live_item (live, "rx", (size_t)i) : live;
      dp_live_set_text (at, "lock", "yes");
      dp_live_set (at, "cn0", 40.0 + i);
      static const char *const NONE[]
          = { "esn0",         "doppler",        "code_phase",    "passed",
              "failed",       "frame.start",    "frame.version", "frame.spare",
              "frame.bypass", "frame.ctrl_cmd", "frame.scid",    "frame.vcid",
              "frame.length", "frame.octets",   "frame.seq",     "frame.fecf",
              "frame.data",   "frames" };
      for (size_t v = 0; v < sizeof NONE / sizeof *NONE; v++)
        dp_live_set (at, NONE[v], NAN);
    }
  dp_live_send (live);
}

/* What a user writes, and a line on a pipe of what became of it. */
static int
program (const char *how, FILE *tell)
{
  const char *const NOTHING = "";
  const char       *why     = NOTHING;
  const int         stuck   = !strcmp (how, "stuck");
  char              path[64];
  snprintf (path, sizeof path, "./console-test-%ld.live", (long)getpid ());
  /* Static, so that a leak checker still finds it after exit(). */
  static dp_live_t *live;
  live = dp_live_create (path);
  remove (path);
  const long was = modes ();
#ifndef _WIN32
  atexit (child_left);
#endif
  const int crash = !strcmp (how, "crash");
  if (!crash)
    printf ("before, ");
  dp_console_t *con
      = dp_console_start (live, stuck ? NULL : "preset:ccsds415", &why);
  if (!con)
    {
      fprintf (tell, "none: %s\n", why);
      return 1;
    }
  if (why != NOTHING)
    return 95;
  if (dp_console_start (live, NULL, &why))
    return 90;
  fprintf (tell, "second: %s\n", why);
  const double begin = now_s ();
  double       worst = 0.0;
  const int    deaf  = !strcmp (how, "deaf");
  for (int k = 0; deaf || !dp_interrupted (); k++)
    {
      const double a = now_s ();
      values (live, how, k);
      const double took = now_s () - a;
      worst             = took > worst ? took : worst;
      if (k == 2)
        {
          printf ("to stdout\n");
          DP_TEST_ERR ("to stderr\n");
        }
#ifndef _WIN32
      if (k == 4 && !strcmp (how, "fork"))
        {
          int         status;
          const pid_t child = fork ();
          if (!child)
            {
              is_child  = 1;
              child_end = now_s ();
              exit (0);
            }
          waitpid (child, &status, 0);
          if (status)
            return 92;
        }
#endif
      if (now_s () - begin > 1.0
          && (!strcmp (how, "exit") || !strcmp (how, "end")))
        break;
      if (crash && now_s () - begin > 1.0)
        KILL_ME ();
      if (stuck && now_s () - begin > 3.0)
        break;
      dp_thread_sleep_us (10000);
    }
  if (!strcmp (how, "exit"))
    exit (3);
  if (!strcmp (how, "end"))
    dp_console_wait (con);
  if (!strcmp (how, "closed"))
    dp_thread_sleep_us (500000); /* it closes its files */
  const double a  = now_s ();
  const int    rc = dp_console_stop (con);
  if (!stuck && strcmp (how, "closed") && modes () != was)
    return 93;
  fprintf (tell, "stop %d after %.3f s, a send took %.4f s\n", rc,
           now_s () - a, worst);
  if (!stuck)
    printf ("and after\n");
  if (!strcmp (how, "again"))
    {
      dp_resume ();
      con = dp_console_start (live, "preset:async", &why);
      if (!con)
        return 91;
      dp_console_wait (con);
      dp_thread_sleep_us (200000);
      dp_console_stop (con);
    }
  dp_live_destroy (live);
  return 0;
}

/* Where it tells: a descriptor, or a file on Windows. */
static int
as_program (char **argv)
{
#ifdef _WIN32
  FILE *tell = fopen (argv[2], "w");
#else
  FILE *tell = fdopen (atoi (argv[2]), "w");
#endif
  if (!tell)
    return 94;
  setvbuf (tell, NULL, _IONBF, 0);
  return program (argv[1], tell);
}

#ifndef _WIN32

/* ── its user ─────────────────────────────────────────────────────────── */

static char log_path[64]; /* what the program in hand prints goes there */

static int
begin_how (const char *self, const char *how)
{
  char *const argv[] = { (char *)self, (char *)how, (char *)"9", NULL };
  const int   stuck  = !strcmp (how, "stuck");
  if (begin (&run, argv, stuck ? TALL : ROWS))
    return 1;
  snprintf (log_path, sizeof log_path, "%s-%ld.log",
            stuck ? "console" : "ccsds415", run.pid);
  return 0;
}

static int
there (const char *path)
{
  return access (path, F_OK) == 0;
}

/* Each way to an end: what was printed comes once the screen is gone. */
static int
one_end (const char *self, const char *how, const char *keys, int status)
{
  char want[96];
  if (begin_how (self, how)
      || until (&run, 0, " CCSDS 415 receiver · 2.2 GHz"))
    return 1;
  if (until (&run, 3, "40.0 dB-Hz"))
    return 1;
  snprintf (want, sizeof want, "printed: %s  %s", log_path,
            keys ? "q quit" : "");
  if (until (&run, ROWS - 1, want))
    return 1;
  DP_CHECK_MSG (there (log_path) && !strcmp (s.plain, "before, "), s.plain);
  if (!strcmp (how, "fork") || !strcmp (how, "end"))
    {
      /* The child's end, and the loop's, leave the screen. */
      const double wait = now_s () + 1.5;
      while (now_s () < wait)
        if (until (&run, 0, "CCSDS"))
          return 1;
      DP_CHECK (s.second && !told (&run));
    }
  if (keys && type (&run, keys))
    return 1;
  if (!strcmp (how, "again")
      && (until (&run, 0, " Async DSSS receiver") || type (&run, "q")))
    return 1;
  if (over (&run, status))
    return 1;
  DP_CHECK_MSG (!there (log_path), "what was kept is printed and gone");
  DP_CHECK_MSG (!strcmp (s.plain, status ? "before, to stdout\r\nto stderr\r\n"
                                         : "before, to stdout\r\n"
                                           "to stderr\r\n"
                                           "and after\r\n"),
                s.plain);
  DP_CHECK (strstr (run.told, "second: this program shows a screen already"));
  DP_CHECK_MSG (status || strstr (run.told, "stop 0 after 0.0"), run.told);
  return 0;
}

static int
a_list (const char *self)
{
  if (begin_how (self, "many") || until (&run, 2, " > rx.0")
      || until (&run, ROWS - 1, "select") || type (&run, "\x1b[A\x1b[B")
      || until (&run, 3, " > rx.1") || type (&run, "\x1b[B\x1b[B")
      || until (&run, 4, " > rx.2"))
    return 1;
  DP_CHECK (!strstr (row_of (&s, 3), ">"));
  /* The end of the list is where it stays: one up is one up. */
  if (type (&run, "\x1b[B\x1b[B\x1b[B\x1b[A") || until (&run, 3, " > rx.1")
      || type (&run, "\r") || until (&run, 0, " rx.1 · CCSDS 415")
      || until (&run, 3, "41.0 dB-Hz") || until (&run, ROWS - 1, "⏎ list")
      || type (&run, "\r") || until (&run, 3, " > rx.1") || type (&run, "q"))
    return 1;
  return over (&run, 0);
}

/* What the program printed is in the file, and the file goes. */
static int
in_the_file (void)
{
  char  text[64] = "";
  FILE *f        = fopen (log_path, "r");
  DP_REQUIRE_MSG (f, log_path);
  text[fread (text, 1, sizeof text - 1u, f)] = 0;
  fclose (f);
  remove (log_path);
  DP_CHECK_MSG (!strcmp (text, "to stdout\nto stderr\n"), text);
  return 0;
}

/* A program that is killed: its output has not waited in a buffer. */
static int
a_crash (const char *self)
{
  if (begin_how (self, "crash") || until (&run, 0, "CCSDS")
      || until (&run, 0, NULL) || in_the_file ())
    return 1;
  DP_CHECK_MSG (strstr (run.told, "exit 1009"), run.told);
  done ();
  return 0;
}

/* SIGTERM: one is a stop, and a program that doesn't look at the flag ends on
   the second, by that signal, with everything given back. */
static int
terminated (const char *self)
{
  for (int deaf = 0; deaf < 2; deaf++)
    {
      if (begin_how (self, deaf ? "deaf" : "term")
          || until (&run, ROWS - 1, "printed: "))
        return 1;
      kill ((pid_t)run.pid, SIGTERM);
      if (deaf)
        {
          const double wait = now_s () + 1.0;
          if (until (&run, ROWS - 1, "stopping"))
            return 1;
          while (now_s () < wait)
            if (until (&run, 0, "CCSDS"))
              return 1;
          DP_CHECK_MSG (!told (&run), "one is not enough");
          kill ((pid_t)run.pid, SIGTERM);
        }
      if (over (&run, deaf ? 1000 + SIGTERM : 0))
        return 1;
      DP_CHECK_MSG (!strcmp (s.plain, deaf ? "before, to stdout\r\n"
                                             "to stderr\r\n"
                                           : "before, to stdout\r\n"
                                             "to stderr\r\nand after\r\n"),
                    s.plain);
      DP_CHECK (!there (log_path));
    }
  return 0;
}

/* One SIGTERM for each of two screens is no second one for either. */
static int
asked_again (const char *self)
{
  if (begin_how (self, "again") || until (&run, ROWS - 1, "printed: "))
    return 1;
  kill ((pid_t)run.pid, SIGTERM);
  if (until (&run, 0, " Async DSSS receiver"))
    return 1;
  kill ((pid_t)run.pid, SIGTERM);
  return over (&run, 0);
}

/* Its window is closed while it runs: a stop, and the program ends in order,
   also when that takes it a while and the signal comes twice. One that doesn't
   look at the flag runs on, until SIGTERM has come twice. What it printed
   can't be shown any more, so it stays in the file. */
static int
a_closed_one (const char *self)
{
  for (int deaf = 0; deaf < 2; deaf++)
    {
      if (begin_how (self, deaf ? "deaf" : "closed")
          || until (&run, ROWS - 1, "printed: "))
        return 1;
      close (run.keep);
      close (run.end);
      run.keep = run.end = -1;
      if (deaf)
        {
          dp_thread_sleep_us (1000000);
          DP_CHECK_MSG (!told (&run), run.told);
          kill ((pid_t)run.pid, SIGTERM);
          dp_thread_sleep_us (200000);
          DP_CHECK_MSG (!told (&run), run.told);
          kill ((pid_t)run.pid, SIGTERM);
        }
      const double last = now_s () + 5.0;
      while (!told (&run) && now_s () < last)
        dp_thread_sleep_us (2000);
      DP_REQUIRE_MSG (told (&run), "it ends");
      DP_CHECK_MSG (atoi (strstr (run.told, "exit ") + 5)
                        == (deaf ? 1000 + SIGTERM : 0),
                    run.told);
      if (!deaf)
        DP_CHECK_MSG (strstr (run.told, "stop 0 after 0.0"), run.told);
      done ();
      if (in_the_file ())
        return 1;
    }
  return 0;
}

/* Nobody reads the terminal any more. */
static int
a_stuck_one (const char *self)
{
  double took = 0.0, worst = 1.0;
  int    rc = 0;
  if (begin_how (self, "stuck") || until (&run, 1, "Values"))
    return 1;
  const double last = now_s () + 10.0;
  while (!told (&run) && now_s () < last)
    dp_thread_sleep_us (2000);
  DP_CHECK_MSG (strstr (run.told, "exit 0\n"), run.told);
  const char *stop = strstr (run.told, "stop ");
  DP_REQUIRE_MSG (stop
                      && sscanf (stop, "stop %d after %lf s, a send took %lf",
                                 &rc, &took, &worst)
                             == 3,
                  run.told);
  DP_CHECK_MSG (rc == DP_ERR_TIMEOUT && took > 0.9 && took < 1.5, run.told);
  DP_CHECK_MSG (worst < 0.2, "the program never waits for its screen");
  /* What it printed is not lost: it is in the file that the screen named. */
  if (in_the_file ())
    return 1;
  DP_CHECK (!strcmp (s.plain, "before, "));
  struct termios now;
  DP_REQUIRE (!tcgetattr (run.keep, &now));
  DP_CHECK (!((now.c_lflag ^ run.was.c_lflag) & ~(tcflag_t)PENDIN));
  done ();
  return 0;
}

/* Without a terminal: a sentence, and nothing is printed or changed. */
static int
no_terminal (const char *self)
{
  int pipes[2];
  DP_REQUIRE (!pipe (pipes));
  fflush (NULL);
  const pid_t pid = fork ();
  DP_REQUIRE (pid >= 0);
  if (!pid)
    {
      const int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (pipes[1], 1);
      dup2 (pipes[1], 2);
      dup2 (pipes[1], 9);
      execl (self, self, "quit", "9", (char *)NULL);
      _exit (99);
    }
  close (pipes[1]);
  char   told[512];
  size_t n = 0;
  for (ssize_t k; (k = read (pipes[0], told + n, sizeof told - 1u - n)) > 0;)
    n += (size_t)k;
  told[n] = 0;
  int status;
  DP_CHECK (waitpid (pid, &status, 0) == pid && WEXITSTATUS (status) == 1);
  DP_CHECK_MSG (strstr (told,
                        "before, none: this is not a terminal. Start the "
                        "program in one, or without its console.\n"),
                told);
  close (pipes[0]);
  return 0;
}

#else

/* ── its user on Windows ──────────────────────────────────────────────── */

/* Wait for its end, and take its file away: an open one can't be. */
static long
ended (char *told, size_t n_told)
{
  char       live[64];
  const long status = win_over (told, n_told);
  snprintf (live, sizeof live, "./console-test-%ld.live",
            (long)win.is.dwProcessId);
  remove (live);
  return status;
}

static int
windows (void)
{
  static const struct
  {
    const char *how, *keys;
    long        status;
  } END[] = { { "quit", "q", 0 },
              { "ctrl-c", "\x03", 0 },
              { "end", "q", 0 },
              { "exit", NULL, 3 } };
  char told[512], log[64];
  /* A parent can have switched Ctrl+C off, as some CI runners do, and every
     program started from there has it off too. */
  SetConsoleCtrlHandler (NULL, FALSE);
  for (size_t k = 0; k < sizeof END / sizeof *END; k++)
    {
      printf ("%s\n", END[k].how);
      if (win_begin (END[k].how, ROWS) || win_until ("CCSDS 415 receiver")
          || win_until ("40.0") || win_until ("printed: ccsds415-"))
        return 1;
      dp_thread_sleep_us (END[k].keys ? 1500000 : 0);
      dp_mutex_lock (&win.lock);
      DP_CHECK_MSG (!strstr (win.text, "to stdout"), "kept meanwhile");
      dp_mutex_unlock (&win.lock);
      if (END[k].keys && win_type (END[k].keys))
        return 1;
      const long status = ended (told, sizeof told);
      if (status != END[k].status)
        printf ("status %ld, told: %s\n", status, told);
      DP_CHECK (status == END[k].status);
      const char *a = strstr (win.text, "to stdout");
      const char *b = strstr (win.text, "to stderr");
      const char *c = strstr (win.text, "and after");
      DP_CHECK_MSG (a && b && a < b && (status || (c && b < c)),
                    win.text + win.first);
      DP_CHECK_MSG (win.first && a && a - win.text >= win.first,
                    "once its first screen is back");
      DP_CHECK_MSG (END[k].status || strstr (told, "stop 0 after 0."), told);
    }

  /* A list, and its keys. */
  if (win_begin ("many", ROWS) || win_until ("> rx.0") || win_type ("\x1b[B")
      || win_until ("> rx.1") || win_type ("\r")
      || win_until ("rx.1 \xc2\xb7 CCSDS") || win_type ("q"))
    return 1;
  DP_CHECK (ended (told, sizeof told) == 0);

  /* Its window is closed: a stop, well before the 5 s after which the system
     would end it. */
  if (win_begin ("closed", ROWS) || win_until ("printed: ccsds415-"))
    return 1;
  snprintf (log, sizeof log, "ccsds415-%ld.log", (long)win.is.dwProcessId);
  const double closed = now_s ();
  ClosePseudoConsole (win.con);
  win.con = NULL;
  DP_CHECK (ended (told, sizeof told) == 0);
  printf ("closed: over after %.1f s\n", now_s () - closed);
  DP_CHECK (now_s () - closed < 2.0);
  DP_CHECK_MSG (strstr (told, "stop "), told);
  (void)dp_thread_join (win.thread);
  CloseHandle (win.in);
  CloseHandle (win.out);
  remove (log);

  /* Nobody reads the terminal any more. */
  if (win_begin ("stuck", TALL) || win_until ("Values"))
    return 1;
  win.hold          = 1;
  const double last = now_s () + 12.0;
  while (WaitForSingleObject (win.is.hProcess, 100) != WAIT_OBJECT_0
         && now_s () < last)
    ;
  double     took = 0.0, worst = 1.0;
  int        rc     = 0;
  const long pid    = (long)win.is.dwProcessId;
  const long status = ended (told, sizeof told);
  printf ("stuck: status %ld, %s\n", status, told);
  const char *stop = strstr (told, "stop ");
  DP_REQUIRE_MSG (stop
                      && sscanf (stop, "stop %d after %lf s, a send took %lf",
                                 &rc, &took, &worst)
                             == 3,
                  told);
  DP_CHECK_MSG (rc == DP_ERR_TIMEOUT && took > 0.9 && took < 1.5, told);
  DP_CHECK_MSG (worst < 0.2, "the program never waits for its screen");
  snprintf (log, sizeof log, "console-%ld.log", pid);
  DP_CHECK_MSG (!remove (log), "what was kept is still there");

  /* No terminal at all. */
  if (win_begin ("quit", 0))
    return 1;
  DP_CHECK (ended (told, sizeof told) == 1);
  DP_CHECK_MSG (strstr (told, "none: this is not a terminal."), told);
  return 0;
}

#endif

int
main (int argc, char **argv)
{
  if (argc == 3)
    return as_program (argv);
#ifndef _WIN32
  static const struct
  {
    const char *how, *keys;
    int         status;
  } END[] = { { "quit", "q", 0 },       { "ctrl-c", "\x03", 0 },
              { "ctrl-z", "\x1aq", 0 }, { "fork", "q", 0 },
              { "end", "q", 0 },        { "exit", NULL, 3 },
              { "again", "q", 0 } };
  for (size_t k = 0; k < sizeof END / sizeof *END; k++)
    {
      printf ("%s\n", END[k].how);
      if (one_end (argv[0], END[k].how, END[k].keys, END[k].status))
        {
          done ();
          return 1;
        }
    }
  if (a_list (argv[0]) || a_crash (argv[0]) || terminated (argv[0])
      || asked_again (argv[0]) || a_closed_one (argv[0])
      || a_stuck_one (argv[0]) || no_terminal (argv[0]))
    {
      done ();
      return 1;
    }
#else
  if (windows ())
    return 1;
#endif
  /* A mistake in the screen file is known before anything starts. */
  const char *why  = NULL;
  dp_live_t  *live = dp_live_create ("./console-test.live");
  DP_REQUIRE (live);
  DP_CHECK (!dp_console_start (live, "preset:mpks", &why)
            && !strncmp (why, "there is no preset \"mpks\".", 26));
  DP_CHECK (!dp_console_start (live, "no/such.view", NULL));
  DP_CHECK (dp_console_stop (NULL) == DP_OK);
  dp_console_wait (NULL);
  dp_live_destroy (live);
  remove ("./console-test.live");
  DP_TEST_END ("test_console_core");
}

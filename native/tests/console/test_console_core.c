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
#include "term_screen.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double
now_s (void)
{
  return 1e-9 * (double)dp_mono_ns ();
}

#ifdef _WIN32
#include <io.h>
#include <process.h>
#define getpid _getpid
#define KILL_ME() TerminateProcess (GetCurrentProcess (), 9)
#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#ifndef PENDIN
#define PENDIN 0 /* macOS sets it by itself until the next read */
#endif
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
              "frame.data" };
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
  fprintf (tell, "pid %ld\n", (long)getpid ());
  char path[64];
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

typedef struct
{
  int            end;  /* the terminal's other end */
  int            keep; /* the terminal, held open */
  int            tell; /* what the program says on its pipe */
  pid_t          shell;
  long           pid;       /* the program's */
  char           told[512]; /* what has come on it */
  size_t         n_told;
  struct termios was;
  char           log[64];
} run_t;

static screen_t s;
static run_t    run; /* the one that is running; main() ends it in any case */

static pid_t shells_child;

/* As bash does it: it passes its own on, and ends, and then the system tells
   the programs that it has left behind. */
static void
pass_on (int sig)
{
  const struct timespec soon = { .tv_nsec = 100000000 };
  kill (shells_child, sig);
  nanosleep (&soon, NULL);
  kill (shells_child, sig);
}

/* What a shell is to a program: it holds the terminal before and after. macOS
   takes a terminal from everybody when its session's first process ends. */
static void
shell (const char *name, const char *self, const char *how, int tell)
{
  setsid ();
  const int fd = open (name, O_RDWR);
  ioctl (fd, TIOCSCTTY, 0);
  for (int k = 0; k < 3; k++)
    dup2 (fd, k);
  dup2 (tell, 9);
  for (int k = 3; k < 9; k++)
    close (k);
  const pid_t pid = fork ();
  if (!pid)
    execl (self, self, how, "9", (char *)NULL);
  signal (SIGINT, SIG_IGN);
  /* A terminal that closes tells the shell, and that its programs. */
  shells_child = pid;
  signal (SIGHUP, pass_on);
  int status;
  while (waitpid (pid, &status, 0) < 0 && errno == EINTR)
    ;
  dprintf (9, "exit %d\n",
           WIFEXITED (status) ? WEXITSTATUS (status)
                              : 1000 + WTERMSIG (status));
  for (;;)
    pause ();
}

/* Take what the program has told. Returns whether it has ended. */
static int
told (run_t *r)
{
  for (char c; r->n_told + 1u < sizeof r->told && read (r->tell, &c, 1) == 1;)
    r->told[r->n_told++] = c;
  r->told[r->n_told] = 0;
  return strstr (r->told, "exit ") && strchr (strstr (r->told, "exit "), '\n');
}

static int
begin (run_t *r, const char *self, const char *how)
{
  int pipes[2];
  *r     = (run_t){ 0 };
  s      = (screen_t){ .cursor = 1, .wrap = 1 };
  r->end = posix_openpt (O_RDWR | O_NOCTTY);
  DP_REQUIRE (r->end >= 0 && !grantpt (r->end) && !unlockpt (r->end));
  const char *name = ptsname (r->end);
  DP_REQUIRE (name && !pipe (pipes));
  const struct winsize size
      = { .ws_row = strcmp (how, "stuck") ? ROWS : TALL, .ws_col = COLS };
  r->keep = open (name, O_RDWR | O_NOCTTY);
  DP_REQUIRE (r->keep >= 0 && !tcgetattr (r->keep, &r->was));
  DP_REQUIRE (!ioctl (r->end, TIOCSWINSZ, &size));
  fflush (NULL);
  r->shell = fork ();
  DP_REQUIRE (r->shell >= 0);
  if (!r->shell)
    shell (name, self, how, pipes[1]);
  close (pipes[1]);
  r->tell = pipes[0];
  DP_REQUIRE (!fcntl (r->end, F_SETFL, O_NONBLOCK)
              && !fcntl (r->tell, F_SETFL, O_NONBLOCK));
  const double last = now_s () + 5.0;
  while (!r->pid && now_s () < last)
    if (!told (r))
      (void)(sscanf (r->told, "pid %ld", &r->pid) == 1
             || (dp_thread_sleep_us (1000), 0));
  DP_REQUIRE_MSG (r->pid, r->told);
  snprintf (r->log, sizeof r->log, "%s-%ld.log",
            strcmp (how, "stuck") ? "ccsds415" : "console", r->pid);
  return 0;
}

/* Read what comes until `text` is in row `y` of the screen, 5 s at most. */
static int
until (run_t *r, size_t y, const char *text)
{
  static char   in[1 << 20];
  static size_t n;
  const double  last = now_s () + 5.0;
  while (now_s () < last)
    {
      const ssize_t k = read (r->end, in + n, sizeof in - n);
      n += k > 0 ? (size_t)k : 0u;
      const size_t all = whole (in, n);
      if (feed (&s, in, all))
        return 1;
      memmove (in, in + all, n - all);
      n -= all;
      if (text && s.second && strstr (row_of (&s, y), text))
        return 0;
      if (k <= 0)
        {
          if (text && !*text)
            return 0;
          if (!text && told (r))
            text = ""; /* and once more, for its last words */
          dp_thread_sleep_us (2000);
        }
    }
  told (r);
  s.plain[s.n_plain] = 0;
  printf ("on its screen: %s\nbeside it: %s\ntold: %s\n", row_of (&s, y),
          s.plain, r->told);
  DP_CHECK_MSG (0, text ? text : "the program ends");
  return 1;
}

static int
type (run_t *r, const char *keys)
{
  const size_t n = strlen (keys);
  DP_REQUIRE (write (r->end, keys, n) == (ssize_t)n);
  return 0;
}

static void
done (void)
{
  run_t *const r = &run;
  if (!r->shell)
    return;
  /* The terminal first: macOS holds a process at its end until its terminal
     has taken everything. */
  close (r->tell);
  close (r->keep);
  close (r->end);
  if (r->pid > 0 && !strstr (r->told, "exit "))
    kill ((pid_t)r->pid, SIGKILL);
  kill (r->shell, SIGKILL);
  waitpid (r->shell, NULL, 0);
  r->shell = 0;
}

/* The program is over: its status, and the terminal as it was. */
static int
over (run_t *r, int status)
{
  struct termios now;
  if (until (r, 0, NULL))
    return 1;
  DP_CHECK_MSG (atoi (strstr (r->told, "exit ") + 5) == status, r->told);
  DP_CHECK (!s.second && s.cursor && s.wrap && !s.color && !s.look);
  DP_REQUIRE (!tcgetattr (r->keep, &now));
  DP_CHECK_MSG (!((now.c_lflag ^ r->was.c_lflag) & ~(tcflag_t)PENDIN)
                    && !memcmp (now.c_cc, r->was.c_cc, sizeof now.c_cc),
                "the terminal is as it was");
  s.plain[s.n_plain] = 0;
  done ();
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
  if (begin (&run, self, how)
      || until (&run, 0, " CCSDS 415 receiver · 2.2 GHz"))
    return 1;
  if (until (&run, 3, "40.0 dB-Hz"))
    return 1;
  snprintf (want, sizeof want, "printed: %s  %s", run.log,
            keys ? "q quit" : "");
  if (until (&run, ROWS - 1, want))
    return 1;
  DP_CHECK_MSG (there (run.log) && !strcmp (s.plain, "before, "), s.plain);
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
  DP_CHECK_MSG (!there (run.log), "what was kept is printed and gone");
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
  if (begin (&run, self, "many") || until (&run, 2, " > rx.0")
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
  FILE *f        = fopen (run.log, "r");
  DP_REQUIRE_MSG (f, run.log);
  text[fread (text, 1, sizeof text - 1u, f)] = 0;
  fclose (f);
  remove (run.log);
  DP_CHECK_MSG (!strcmp (text, "to stdout\nto stderr\n"), text);
  return 0;
}

/* A program that is killed: its output has not waited in a buffer. */
static int
a_crash (const char *self)
{
  if (begin (&run, self, "crash") || until (&run, 0, "CCSDS")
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
      if (begin (&run, self, deaf ? "deaf" : "term")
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
      DP_CHECK (!there (run.log));
    }
  return 0;
}

/* One SIGTERM for each of two screens is no second one for either. */
static int
asked_again (const char *self)
{
  if (begin (&run, self, "again") || until (&run, ROWS - 1, "printed: "))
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
      if (begin (&run, self, deaf ? "deaf" : "closed")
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
  if (begin (&run, self, "stuck") || until (&run, 1, "Values"))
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
                        "\nbefore, none: this is not a terminal. Start the "
                        "program in one, or without its console.\n")
                    && !strncmp (told, "pid ", 4),
                told);
  close (pipes[0]);
  return 0;
}

#else

/* ── its user on Windows ──────────────────────────────────────────────── */

/* A pseudo-terminal passes on what its window would show, in codes of its
   own, so this looks for the texts and not for their places. */
typedef struct
{
  HPCON               con;
  HANDLE              in, out;
  PROCESS_INFORMATION is;
  dp_thread_t         thread;
  dp_mutex_t          lock;
  char                text[1 << 20]; /* all that came, without the codes */
  size_t              n;
  int                 first; /* where its first screen came back, or 0 */
  int                 hold;  /* nobody reads it */
} win_t;

static win_t win;

DP_THREAD_FN (reader, arg)
{
  char  in[4096];
  DWORD got;
  int   code = 0; /* 1 after ESC, 2 in its code, 3 in a title */
  char  own[32];
  int   n_own = 0;
  (void)arg;
  while (ReadFile (win.out, in, sizeof in, &got, NULL) && got)
    {
      dp_mutex_lock (&win.lock);
      for (DWORD k = 0; k < got; k++)
        {
          const char c = in[k];
          if (c == 0x1b)
            code = 1, n_own = 0;
          else if (code == 1)
            code = c == '[' ? 2 : c == ']' ? 3 : 0;
          else if (code == 3)
            code = c == 7 ? 0 : 3;
          else if (code == 2)
            {
              if (n_own < 31)
                own[n_own++] = c;
              if (c < '@' || c > '~')
                continue;
              own[n_own] = 0;
              code       = 0;
              if (!strcmp (own, "?1049l"))
                win.first = (int)win.n;
              if (!strcmp (own, "6n"))
                {
                  DWORD some;
                  WriteFile (win.in, "\x1b[1;1R", 6, &some, NULL);
                }
            }
          else if (win.n + 1u < sizeof win.text)
            win.text[win.n++] = c;
        }
      win.text[win.n] = 0;
      dp_mutex_unlock (&win.lock);
      while (win.hold)
        dp_thread_sleep_us (1000);
    }
  DP_THREAD_RETURN;
}

static char tell_path[64];

static int
win_begin (const char *how, int terminal)
{
  static int     count;
  STARTUPINFOEXA si = { 0 };
  HANDLE         a = NULL, b = NULL;
  SIZE_T         n = 0;
  char           self[MAX_PATH], line[2 * MAX_PATH];
  memset (&win, 0, sizeof win);
  dp_mutex_init (&win.lock);
  snprintf (tell_path, sizeof tell_path, "console-told-%ld-%d.txt",
            (long)getpid (), count++);
  GetModuleFileNameA (NULL, self, sizeof self);
  snprintf (line, sizeof line, "\"%s\" %s %s", self, how, tell_path);
  si.StartupInfo.cb = sizeof si;
  /* None of ours: the console gives it its own. */
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  InitializeProcThreadAttributeList (NULL, 1, 0, &n);
  si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)calloc (1, n);
  DP_REQUIRE (
      si.lpAttributeList
      && InitializeProcThreadAttributeList (si.lpAttributeList, 1, 0, &n));
  DWORD flags = DETACHED_PROCESS;
  if (terminal)
    {
      const COORD size = { COLS, strcmp (how, "stuck") ? ROWS : TALL };
      DP_REQUIRE (CreatePipe (&a, &win.in, NULL, 0)
                  && CreatePipe (&win.out, &b, NULL, 0));
      DP_REQUIRE (CreatePseudoConsole (size, a, b, 0, &win.con) == S_OK);
      DP_REQUIRE (UpdateProcThreadAttribute (
          si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, win.con,
          sizeof win.con, NULL, NULL));
      flags = EXTENDED_STARTUPINFO_PRESENT;
      CloseHandle (a);
      CloseHandle (b);
      DP_REQUIRE (!dp_thread_create (&win.thread, reader, NULL));
    }
  DP_REQUIRE (CreateProcessA (NULL, line, NULL, NULL, FALSE, flags, NULL, NULL,
                              &si.StartupInfo, &win.is));
  free (si.lpAttributeList);
  return 0;
}

static int
win_until (const char *text)
{
  const double last = now_s () + 10.0;
  int          have = 0;
  while (!have && now_s () < last)
    {
      dp_thread_sleep_us (5000);
      dp_mutex_lock (&win.lock);
      have = strstr (win.text, text) != NULL;
      dp_mutex_unlock (&win.lock);
    }
  if (!have)
    printf ("it shows: %s\n", win.text);
  DP_CHECK_MSG (have, text);
  return !have;
}

static int
win_type (const char *keys)
{
  DWORD n;
  DP_REQUIRE (WriteFile (win.in, keys, (DWORD)strlen (keys), &n, NULL));
  return 0;
}

/* Wait for its end; what it told is in `told`. Returns its status. */
static long
win_over (char *told, size_t n_told)
{
  DWORD status = 9999;
  if (WaitForSingleObject (win.is.hProcess, 15000) != WAIT_OBJECT_0)
    TerminateProcess (win.is.hProcess, 9998);
  WaitForSingleObject (win.is.hProcess, INFINITE);
  GetExitCodeProcess (win.is.hProcess, &status);
  char live[64]; /* an open file can't be removed there, so it is now */
  snprintf (live, sizeof live, "./console-test-%ld.live",
            (long)win.is.dwProcessId);
  remove (live);
  CloseHandle (win.is.hProcess);
  CloseHandle (win.is.hThread);
  win.hold = 0;
  if (win.con)
    {
      dp_thread_sleep_us (200000); /* its last words */
      ClosePseudoConsole (win.con);
      (void)dp_thread_join (win.thread);
      CloseHandle (win.in);
      CloseHandle (win.out);
    }
  FILE *f = fopen (tell_path, "r");
  told[0] = 0;
  if (f)
    {
      told[fread (told, 1, n_told - 1u, f)] = 0;
      fclose (f);
      remove (tell_path);
    }
  return (long)status;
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
      if (win_begin (END[k].how, 1) || win_until ("CCSDS 415 receiver")
          || win_until ("40.0") || win_until ("printed: ccsds415-"))
        return 1;
      dp_thread_sleep_us (END[k].keys ? 1500000 : 0);
      dp_mutex_lock (&win.lock);
      DP_CHECK_MSG (!strstr (win.text, "to stdout"), "kept meanwhile");
      dp_mutex_unlock (&win.lock);
      if (END[k].keys && win_type (END[k].keys))
        return 1;
      const long status = win_over (told, sizeof told);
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
  if (win_begin ("many", 1) || win_until ("> rx.0") || win_type ("\x1b[B")
      || win_until ("> rx.1") || win_type ("\r")
      || win_until ("rx.1 \xc2\xb7 CCSDS") || win_type ("q"))
    return 1;
  DP_CHECK (win_over (told, sizeof told) == 0);

  /* Its window is closed: a stop, well before the 5 s after which the system
     would end it. */
  if (win_begin ("closed", 1) || win_until ("printed: ccsds415-"))
    return 1;
  snprintf (log, sizeof log, "ccsds415-%ld.log", (long)win.is.dwProcessId);
  const double closed = now_s ();
  ClosePseudoConsole (win.con);
  win.con = NULL;
  DP_CHECK (win_over (told, sizeof told) == 0);
  printf ("closed: over after %.1f s\n", now_s () - closed);
  DP_CHECK (now_s () - closed < 2.0);
  DP_CHECK_MSG (strstr (told, "stop "), told);
  (void)dp_thread_join (win.thread);
  CloseHandle (win.in);
  CloseHandle (win.out);
  remove (log);

  /* Nobody reads the terminal any more. */
  if (win_begin ("stuck", 1) || win_until ("Values"))
    return 1;
  win.hold          = 1;
  const double last = now_s () + 12.0;
  while (WaitForSingleObject (win.is.hProcess, 100) != WAIT_OBJECT_0
         && now_s () < last)
    ;
  double     took = 0.0, worst = 1.0;
  int        rc     = 0;
  const long pid    = (long)win.is.dwProcessId;
  const long status = win_over (told, sizeof told);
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
  DP_CHECK (win_over (told, sizeof told) == 1);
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

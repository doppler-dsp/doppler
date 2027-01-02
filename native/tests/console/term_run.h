/**
 * @file term_run.h
 * @brief A program in a terminal, for the console's tests: started, typed to,
 *        looked at, and its end.
 *
 * Linux and macOS have a shell around it and a screen that is read by its
 * rows (term_screen.h). Windows passes on what a window would show, in codes
 * of its own, and only what has changed: win_until() looks for a text in all
 * that came, and win_see() for one in a row as it stands.
 */
#ifndef TERM_RUN_H
#define TERM_RUN_H

#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include "term_screen.h"

static double
now_s (void)
{
  return 1e-9 * (double)dp_mono_ns ();
}

#ifdef _WIN32
#include <io.h>
#include <process.h>
#define getpid _getpid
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
#endif

#ifndef _WIN32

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
shell (const char *name, char *const *argv, int tell)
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
    {
      execv (argv[0], argv);
      _exit (99);
    }
  dprintf (9, "pid %ld\n", (long)pid);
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

/* Start `argv` in a terminal. It can tell something on descriptor 9. */
static int
begin (run_t *r, char *const *argv, int rows)
{
  int pipes[2];
  *r     = (run_t){ 0 };
  s      = (screen_t){ .cursor = 1, .wrap = 1 };
  r->end = posix_openpt (O_RDWR | O_NOCTTY);
  DP_REQUIRE (r->end >= 0 && !grantpt (r->end) && !unlockpt (r->end));
  const char *name = ptsname (r->end);
  DP_REQUIRE (name && !pipe (pipes));
  const struct winsize size
      = { .ws_row = (unsigned short)rows, .ws_col = COLS };
  r->keep = open (name, O_RDWR | O_NOCTTY);
  DP_REQUIRE (r->keep >= 0 && !tcgetattr (r->keep, &r->was));
  DP_REQUIRE (!ioctl (r->end, TIOCSWINSZ, &size));
  fflush (NULL);
  r->shell = fork ();
  DP_REQUIRE (r->shell >= 0);
  if (!r->shell)
    shell (name, argv, pipes[1]);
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

#else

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
  screen_t            s;     /* what a window would show */
} win_t;

static win_t win;

/* A character, or one of its later bytes, where the cursor is. */
static void
win_put (char c)
{
  screen_t *const s = &win.s;
  if (((unsigned char)c & 0xc0) == 0x80)
    {
      char *const  at = s->cell[s->y * COLS + s->x - 1u].c;
      const size_t n  = strlen (at);
      if (s->x && n < 4)
        at[n] = c, at[n + 1u] = 0;
    }
  else if (c == '\r')
    s->x = 0;
  else if (c == '\n')
    s->y += s->y + 1u < TALL;
  else if (c == '\b')
    s->x -= s->x > 0;
  else if ((unsigned char)c >= ' ')
    {
      if (s->x == COLS)
        {
          s->x = 0;
          s->y += s->y + 1u < TALL;
        }
      s->cell[s->y * COLS + s->x++] = (dp_view_cell_t){ .c = { c } };
    }
}

static void
win_blank (size_t from, size_t to)
{
  for (; from < to && from < TALL * COLS; from++)
    win.s.cell[from] = (dp_view_cell_t){ .c = " " };
}

/* A code such as "3;1H": where the cursor goes, and what is made empty. The
   looks are not kept. */
static void
win_code (const char *own)
{
  screen_t *const s    = &win.s;
  const char      what = own[strlen (own) - 1u];
  int             a = 0, b = 0;
  (void)sscanf (own, "%d;%d", &a, &b);
  const size_t n = a > 0 ? (size_t)a : 1u, m = b > 0 ? (size_t)b : 1u;
  const size_t row = s->y * COLS, at = row + s->x;
  if (what == 'H')
    {
      s->y = n - 1u;
      s->x = m - 1u;
    }
  else if (what == 'G')
    s->x = n - 1u;
  else if (what == 'd')
    s->y = n - 1u;
  else if (what == 'A')
    s->y -= n < s->y ? n : s->y;
  else if (what == 'B')
    s->y += n;
  else if (what == 'C')
    s->x += n;
  else if (what == 'D')
    s->x -= n < s->x ? n : s->x;
  else if (what == 'X')
    win_blank (at, at + n < row + COLS ? at + n : row + COLS);
  else if (what == 'K')
    win_blank (a ? row : at, a == 1 ? at + 1u : row + COLS);
  else if (what == 'J')
    win_blank (a ? 0 : at, TALL * COLS);
  s->y = s->y < TALL ? s->y : TALL - 1u;
  s->x = s->x < COLS ? s->x : COLS;
}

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
              if (*own != '?')
                win_code (own);
              if (!strcmp (own, "?1049l"))
                win.first = (int)win.n;
              if (!strcmp (own, "6n"))
                {
                  DWORD some;
                  WriteFile (win.in, "\x1b[1;1R", 6, &some, NULL);
                }
            }
          else if (win.n + 1u < sizeof win.text)
            {
              win.text[win.n++] = c;
              win_put (c);
            }
        }
      win.text[win.n] = 0;
      dp_mutex_unlock (&win.lock);
      while (win.hold)
        dp_thread_sleep_us (1000);
    }
  DP_THREAD_RETURN;
}

static char tell_path[64];

/* Start this test again with `args`, and behind them the path of the file that
   it can tell something in. `rows` of 0 is no terminal at all. */
static int
win_begin (const char *args, int rows)
{
  static int     count;
  STARTUPINFOEXA si = { 0 };
  HANDLE         a = NULL, b = NULL;
  SIZE_T         n = 0;
  char           self[MAX_PATH], line[4 * MAX_PATH];
  memset (&win, 0, sizeof win);
  dp_mutex_init (&win.lock);
  win_blank (0, TALL * COLS);
  snprintf (tell_path, sizeof tell_path, "console-told-%ld-%d.txt",
            (long)getpid (), count++);
  GetModuleFileNameA (NULL, self, sizeof self);
  snprintf (line, sizeof line, "\"%s\" %s %s", self, args, tell_path);
  si.StartupInfo.cb = sizeof si;
  /* None of ours: the console gives it its own. */
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  InitializeProcThreadAttributeList (NULL, 1, 0, &n);
  si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)calloc (1, n);
  DP_REQUIRE (
      si.lpAttributeList
      && InitializeProcThreadAttributeList (si.lpAttributeList, 1, 0, &n));
  DWORD flags = DETACHED_PROCESS;
  if (rows)
    {
      const COORD size = { COLS, (SHORT)rows };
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

/* Until `text` is in row `y`, 10 s at most. */
static inline int
win_see (size_t y, const char *text)
{
  const double last = now_s () + 10.0;
  int          have = 0;
  while (!have)
    {
      dp_mutex_lock (&win.lock);
      have = strstr (row_of (&win.s, y), text) != NULL;
      if (!have && now_s () > last)
        {
          for (size_t k = 0; k < ROWS; k++)
            printf ("%s\n", row_of (&win.s, k));
          dp_mutex_unlock (&win.lock);
          break;
        }
      dp_mutex_unlock (&win.lock);
      dp_thread_sleep_us (5000);
    }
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

#endif

#endif /* TERM_RUN_H */

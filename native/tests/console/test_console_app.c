/**
 * @file test_console_app.c
 * @brief doppler-console in a terminal whose other end is this test, with
 *        programs that stop, don't stop, fail, and have several receivers.
 *
 * This file is all three: the test, the console it starts, and the receivers
 * that the console starts.
 */
#include "console.h"
#include "doppler/dp_interrupt.h"
#include "term_run.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#define mkdir(path, mode) _mkdir (path)
#define popen(command, mode) _popen (command, mode)
#define pclose _pclose
#define NO_INPUT "<NUL"
#define put_env(name, value) _putenv_s (name, value)
#else
#include <sys/stat.h>
#define NO_INPUT "</dev/null"
#define put_env(name, value) setenv (name, value, 1)
#endif

/* ── a receiver ───────────────────────────────────────────────────────── */

/* `test receiver HOW PLACE [more]` */
static int
receiver (int argc, char **argv)
{
  const char *const how  = argv[2];
  const int         deaf = !strcmp (how, "deaf");
  printf ("began %ld\n", (long)getpid ());
  for (int k = 4; k < argc; k++)
    printf ("argument <%s>\n", argv[k]);
  fflush (stdout);
  if (!strcmp (how, "fails"))
    {
      for (int k = 1; k < 6; k++)
        printf ("line %d\n", k);
      dp_thread_sleep_us (300000);
      return 3;
    }
  if (!strcmp (how, "plain"))
    for (;;)
      dp_thread_sleep_us (100000);
  dp_interrupt_on_signal (SIGINT);
#ifdef _WIN32
  dp_interrupt_on_signal (SIGBREAK);
#endif
  /* The second run of "silent" doesn't get as far as its values. */
  char ran[300];
  snprintf (ran, sizeof ran, "%.200s.ran", argv[3]);
  FILE     *f     = fopen (ran, "r");
  const int quiet = f && !strcmp (how, "silent");
  if (f)
    fclose (f);
  else if ((f = fopen (ran, "w")))
    fclose (f);
  dp_live_t *live = quiet ? NULL : dp_live_create (argv[3]);
  if (!live && !quiet)
    return 1;
  const double first = now_s ();
  while (quiet && !dp_interrupted ())
    dp_thread_sleep_us (10000);
  while (deaf || !dp_interrupted ())
    {
      for (size_t k = 0; !strcmp (how, "pool") && k < 2; k++)
        dp_live_set (dp_live_item (live, "rx", k), "level", 10.0 + (double)k);
      dp_live_set (live, "number", 4711.0);
      dp_live_send (live);
      if (!strcmp (how, "short") && now_s () - first > 0.3)
        break;
      dp_thread_sleep_us (10000);
    }
  if (live)
    dp_live_destroy (live);
  /* Long enough for a second signal, if one came, and for a key that is meant
     for a program that is stopping. */
  dp_thread_sleep_us (500000);
#ifdef _WIN32
  const unsigned asked
      = dp_interrupt_signals (SIGINT) + dp_interrupt_signals (SIGBREAK);
#else
  const unsigned asked = dp_interrupt_signals (SIGINT);
#endif
  printf ("over, asked %u\n", asked);
  return 0;
}

/* ── the user ─────────────────────────────────────────────────────────── */

static char self[1024];
static char folder[1024]; /* of the files, with a space in its name */
static char shown[1 << 16];

static int
file (const char *name, const char *text)
{
  FILE *f = fopen (name, "w");
  DP_REQUIRE_MSG (f, name);
  fputs (text, f);
  fclose (f);
  return 0;
}

static const char *
text_in (const char *name)
{
  static char text[8192];
  FILE       *f = fopen (name, "r");
  text[0]       = 0;
  if (f)
    {
      text[fread (text, 1, sizeof text - 1u, f)] = 0;
      fclose (f);
    }
  return text;
}

/* `name = <this program> receiver HOW PLACE more`. */
static const char *
line (const char *name, const char *how, const char *place, const char *more)
{
  static char out[8][1400];
  static int  k;
  char *const at = out[k++ % 8];
  snprintf (at, sizeof out[0], "%s = \"%s\" receiver %s %s %s\n", name, self,
            how, place, more);
  return at;
}

static int
config (const char *name, const char *a, const char *b, const char *more)
{
  static char text[8192];
  snprintf (text, sizeof text, "[programs]\n%s%s%s", a, b, more);
  return file (name, text);
}

/* What came after the screen, in `shown`: its lines end in one character. */
static void
after (const char *text)
{
  size_t n = 0;
  for (const char *c = text; *c && n + 1u < sizeof shown; c++)
    if (*c != '\r')
      shown[n++] = *c;
  shown[n] = 0;
}

/* Wait until a program's log has `text`, 5 s at most. */
static int
logged (const char *name, const char *text)
{
  const double last = now_s () + 5.0;
  while (!strstr (text_in (name), text) && now_s () < last)
    dp_thread_sleep_us (5000);
  DP_CHECK_MSG (strstr (text_in (name), text), text_in (name));
  return !strstr (text_in (name), text);
}

static long
pid_in (const char *name)
{
  long        pid = 0;
  const char *at  = strstr (text_in (name), "began ");
  return at && sscanf (at, "began %ld", &pid) == 1 ? pid : 0;
}

#ifdef _WIN32

static int
console (const char *args)
{
  char all[1400];
  snprintf (all, sizeof all, "console %s", args);
  return win_begin (all, ROWS);
}

static int
see (size_t row, const char *text)
{
  return win_see (row, text);
}

static int
press (const char *keys)
{
  return win_type (keys);
}

/* Its end, with what came after the screen in `shown`. */
static int
ends (int status)
{
  char       told[16];
  const long is = win_over (told, sizeof told);
  after (win.text + win.first);
  if (is != status)
    printf ("status %ld, after the screen: %s\n", is, shown);
  DP_CHECK (is == status);
  return 0;
}

static void
kill_console (void)
{
  TerminateProcess (win.is.hProcess, 9);
}

/* After a look at what it had started: a terminal that closes ends that. */
static void
close_terminal (void)
{
  char told[16];
  (void)win_over (told, sizeof told);
}

static int
alive (long pid)
{
  HANDLE p = OpenProcess (SYNCHRONIZE, FALSE, (DWORD)pid);
  if (!p)
    return 0;
  const int is = WaitForSingleObject (p, 0) == WAIT_TIMEOUT;
  CloseHandle (p);
  return is;
}

#else

static int
console (const char *args)
{
  char  all[1400];
  char *argv[12] = { self, (char *)"console" };
  int   n        = 2;
  snprintf (all, sizeof all, "%s", args);
  for (char *w = strtok (all, " "); w && n < 11; w = strtok (NULL, " "))
    argv[n++] = w;
  return begin (&run, argv, ROWS);
}

static int
see (size_t row, const char *text)
{
  return until (&run, row, text);
}

static int
press (const char *keys)
{
  return type (&run, keys);
}

static int
ends (int status)
{
  if (over (&run, status))
    return 1;
  after (s.plain);
  return 0;
}

static void
kill_console (void)
{
  kill ((pid_t)run.pid, SIGKILL);
}

static void
close_terminal (void)
{
  done ();
}

static int
alive (long pid)
{
#ifdef __linux__
  /* One that has ended stays as a zombie until somebody collects it, and in a
     container without an init nobody does once its parent is gone. kill()
     still finds it. Its state stands behind the name, which may have brackets.
   */
  char path[64], text[512] = "";
  snprintf (path, sizeof path, "/proc/%ld/stat", pid);
  FILE *f = fopen (path, "r");
  if (!f)
    return 0;
  text[fread (text, 1, sizeof text - 1u, f)] = 0;
  fclose (f);
  const char *after = strrchr (text, ')');
  return after && after[1] == ' ' && after[2] != 'Z' && after[2] != 'X';
#else
  return !kill ((pid_t)pid, 0);
#endif
}

#endif

/* Until a program is gone, 5 s at most. */
static int
gone (long pid)
{
  const double last = now_s () + 5.0;
  while (pid && alive (pid) && now_s () < last)
    dp_thread_sleep_us (5000);
  return pid && !alive (pid);
}

/* Two programs, three rows: every key, and then all end with `end`. */
static int
two (const char *end)
{
  if (config ("two.view", line ("one", "good", "one", "\"two words\" \"\""),
              line ("pool", "pool", "pool", ""), "")
      || console ("two.view") || see (2, " > one") || see (3, "pool rx.0")
      || see (4, "pool rx.1") || see (ROWS - 1, "s stop one  q quit")
      || see (0, "Updated 0 s ago"))
    return 1;
  const long first = pid_in ("one.log"), pool = pid_in ("pool.log");
  DP_CHECK (strstr (text_in ("one.log"), "argument <two words>\nargument <>"));
  DP_CHECK (first && pool && alive (first) && alive (pool));
  /* One stops, and the other runs on. */
  if (press ("s") || logged ("one.log", "over, asked 1\n") || see (0, "Ended ")
      || see (ROWS - 1, "s start one"))
    return 1;
  DP_CHECK (gone (first) && alive (pool));
  /* A new run has a new log. */
  if (press ("s") || see (ROWS - 1, "s stop one")
      || logged ("one.log", "began "))
    return 1;
  DP_CHECK (!strstr (text_in ("one.log"), "over"));
  DP_CHECK (pid_in ("one.log") != first);
  /* A receiver of the pool: it is the pool that stops. */
  if (press ("\x1b[B") || see (3, " > pool rx.0") || press ("\x1b[B")
      || see (4, " > pool rx.1") || see (ROWS - 1, "s stop pool")
      || press ("s") || logged ("pool.log", "over, asked 1\n")
      || see (ROWS - 1, "s start pool"))
    return 1;
  DP_CHECK (gone (pool) && alive (pid_in ("one.log")));
  /* Both have ended: the last line says it for each. */
  if (press ("x") || logged ("one.log", "over, asked 1\n")
      || see (ROWS - 1, "s start pool") || press ("\x1b[A")
      || see (3, " > pool rx.0") || press ("\x1b[A")
      || see (ROWS - 1, "s start one") || press ("\x1b[B")
      || see (3, " > pool rx.0") || press ("\x1b[B")
      || see (4, " > pool rx.1"))
    return 1;
  /* z is no key, but comes with the a: what a starts has thrown its last
     values away. */
  if (press ("az") || see (ROWS - 1, "s stop pool")
      || logged ("one.log", "began ") || logged ("pool.log", "began "))
    return 1;
  /* Not before they look at their signals. */
  dp_thread_sleep_us (300000);
  const long a = pid_in ("one.log"), b = pid_in ("pool.log");
  /* One after the other: signals that wait together are one. */
  for (const char *k = end; *k; k++)
    {
      const char key[2] = { *k, 0 };
      if (press (key))
        return 1;
      dp_thread_sleep_us (30000);
    }
  if (ends (0))
    return 1;
  DP_CHECK (!alive (a) && !alive (b));
  DP_CHECK_MSG (
      !strcmp (text_in ("one.log") + strlen (text_in ("one.log")) - 14,
               "over, asked 1\n"),
      text_in ("one.log"));
  DP_CHECK_MSG (strstr (text_in ("pool.log"), "over, asked 1\n"),
                text_in ("pool.log"));
  DP_CHECK_MSG (
      strstr (shown, "one has ended. What it printed is in one.log.")
          && strstr (shown, "pool has ended. What it printed is in pool.log."),
      shown);
  DP_CHECK_MSG (!strstr (shown, "began"), "not the logs of two");
  return 0;
}

/* One that doesn't end: it is named, and k ends it. */
static int
a_deaf_one (void)
{
  if (config ("deaf.view", line ("good", "good", "good", ""),
              line ("deaf", "deaf", "deaf", ""), "")
      || console ("deaf.view") || see (3, "deaf") || see (0, "Updated")
      || logged ("deaf.log", "began "))
    return 1;
  dp_thread_sleep_us (300000);
  const long deaf = pid_in ("deaf.log");
  /* Before anything is asked to stop, k is no key. */
  if (press ("kq")
      || see (ROWS - 1,
              "Waiting for deaf to end, 1 s. k ends it without its report."))
    return 1;
  DP_CHECK (alive (deaf));
  DP_CHECK (strstr (text_in ("good.log"), "over, asked 1\n"));
  if (press ("k") || ends (1))
    return 1;
  DP_CHECK (!alive (deaf));
  DP_CHECK_MSG (strstr (shown,
                        "deaf was ended by k, without its report. What it "
                        "printed is in deaf.log.")
                    && strstr (shown, "good has ended."),
                shown);
  return 0;
}

/* One that fails: why, in place of its panels. The other runs on. */
static int
a_bad_one (void)
{
  if (config ("bad.view", line ("bad", "fails", "bad", ""),
              line ("good", "good", "good", ""), "")
      || console ("bad.view") || see (0, "Failed ") || see (4, "bad.log")
      || see (5, "It exited with 3.") || see (7, "line 3") || see (9, "line 5")
      || see (ROWS - 1, "s start bad"))
    return 1;
  DP_CHECK (alive (pid_in ("good.log")));
  if (press ("q") || ends (1))
    return 1;
  DP_CHECK_MSG (strstr (shown, "bad exited with 3. What it printed is in "
                               "bad.log."),
                shown);
  return 0;
}

/* One alone: no list, and all that it printed at the end. It may end by
   itself. Its second run shows nothing of the first. */
static int
one_alone (void)
{
  if (config ("short.view", line ("short", "short", "short", ""), "", "")
      || console ("short.view") || see (0, "Ended ")
      || see (ROWS - 1, "s start  q quit") || press ("q") || ends (0))
    return 1;
  DP_CHECK_MSG (strstr (shown, "short has ended. What it printed is in "
                               "short.log.\nbegan ")
                    && strstr (shown, "over, asked 0\n"),
                shown);
  if (config ("silent.view", line ("silent", "silent", "silent", ""), "", "")
      || console ("silent.view") || see (0, "Updated") || press ("s")
      || see (0, "Ended ") || press ("s") || see (0, "Waiting for values at ")
      || see (ROWS - 1, "s stop") || logged ("silent.log", "began "))
    return 1;
  dp_thread_sleep_us (500000);
  if (see (0, "Waiting for values at "))
    return 1;
  if (press ("q") || ends (0))
    return 1;
  /* One that has no handler at all is ended by being asked. */
  if (config ("plain.view", line ("plain", "plain", "plain", ""), "", "")
      || console ("plain.view") || logged ("plain.log", "began ")
      || see (ROWS - 1, "s stop") || press ("q") || ends (0))
    return 1;
  DP_CHECK_MSG (strstr (shown, "plain has ended."), shown);
  return 0;
}

/* A program's own screen and its own place, and one that is only watched. */
static int
of_their_own (void)
{
  if (file ("own.view", "[Mine]\nIts number = {number}\n")
      || config ("places.view", line ("a", "good", "./elsewhere.live", ""),
                 "b =\n",
                 "[program a]\nsource = ./elsewhere.live\nlayout = own.view\n"
                 "[Shared]\nA number = {number}\n")
      || console ("places.view") || see (4, "Mine") || see (5, "Its number")
      || see (ROWS - 1, "s stop a") || press ("\x1b[B") || see (4, "Shared")
      || see (0, "Waiting for values at ") || see (5, "A number")
      || press ("q") || ends (0))
    return 1;
  DP_CHECK_MSG (!strstr (shown, "b has"), "it wasn't started");
  return 0;
}

/* The console is killed: what becomes of its programs. */
static int
killed (void)
{
  if (console ("two.view") || see (3, "pool rx.0") || see (0, "Updated")
      || logged ("one.log", "began "))
    return 1;
  dp_thread_sleep_us (300000);
  const long a = pid_in ("one.log"), b = pid_in ("pool.log");
  kill_console ();
#ifdef __linux__
  DP_CHECK (gone (a) && gone (b));
  DP_CHECK (strstr (text_in ("one.log"), "over, asked 1\n"));
  DP_CHECK (strstr (text_in ("pool.log"), "over, asked 1\n"));
#elif defined(_WIN32)
  DP_CHECK (gone (a) && gone (b));
#else
  /* Nothing helps there, and the guide says so. */
  dp_thread_sleep_us (300000);
  DP_CHECK (alive (a) && alive (b));
  kill ((pid_t)a, SIGINT);
  kill ((pid_t)b, SIGINT);
  DP_CHECK (gone (a) && gone (b));
#endif
  close_terminal ();
  return 0;
}

#ifndef _WIN32

/* A shell script waits for its program and passes nothing on. */
static int
behind_a_script (void)
{
  char text[1400];
  snprintf (text, sizeof text,
            "#!/bin/sh\n\"%s\" receiver good script\necho last\n", self);
  if (file ("run.sh", text) || chmod ("run.sh", 0700)
      || file ("script.view", "[programs]\nscript = ./run.sh\n")
      || console ("script.view") || see (0, "Updated")
      || logged ("script.log", "began "))
    return 1;
  dp_thread_sleep_us (300000);
  const long pid = pid_in ("script.log");
  if (press ("q") || ends (0))
    return 1;
  DP_CHECK (!alive (pid));
  DP_CHECK_MSG (strstr (text_in ("script.log"), "over, asked 1\n"),
                text_in ("script.log"));
  return 0;
}

/* A terminal that closes, and a SIGTERM: all end in order. */
static int
asked_by_others (void)
{
  for (int closed = 0; closed < 2; closed++)
    {
      if (console ("two.view") || see (3, "pool rx.0") || see (0, "Updated")
          || logged ("one.log", "began ") || logged ("pool.log", "began "))
        return 1;
      dp_thread_sleep_us (300000);
      const long a = pid_in ("one.log"), b = pid_in ("pool.log");
      if (closed)
        {
          close (run.keep);
          close (run.end);
          run.keep = run.end = -1;
        }
      else
        kill ((pid_t)run.pid, SIGTERM);
      DP_CHECK (gone (a) && gone (b));
      DP_CHECK (strstr (text_in ("one.log"), "over, asked 1\n"));
      const double last = now_s () + 5.0;
      while (!told (&run) && now_s () < last)
        {
          char some[4096];
          if (run.end >= 0)
            (void)!read (run.end, some, sizeof some);
          dp_thread_sleep_us (2000);
        }
      DP_CHECK_MSG (strstr (run.told, "exit 0\n"), run.told);
      done ();
    }
  /* A second one ends what doesn't listen: nobody may be there to press k. */
  if (console ("deaf.view") || see (3, "deaf") || see (0, "Updated")
      || logged ("deaf.log", "began "))
    return 1;
  dp_thread_sleep_us (300000);
  const long deaf = pid_in ("deaf.log");
  kill ((pid_t)run.pid, SIGTERM);
  if (see (ROWS - 1, "Waiting for deaf to end"))
    return 1;
  kill ((pid_t)run.pid, SIGTERM);
  if (ends (1))
    return 1;
  DP_CHECK (!alive (deaf));
  return 0;
}

#endif

/* ── without a terminal ───────────────────────────────────────────────── */

/* Run it with `args`: its status, and all that it prints in `shown`. */
static int
says (const char *args)
{
  char command[2400];
#ifdef _WIN32
  /* Its shell takes the outer quotes away. */
  snprintf (command, sizeof command, "\"\"%s\" console %s %s 2>&1\"", self,
            args, NO_INPUT);
#else
  snprintf (command, sizeof command, "'%s' console %s %s 2>&1", self, args,
            NO_INPUT);
#endif
  fflush (NULL);
  FILE *f = popen (command, "r");
  if (!f)
    return -1;
  shown[fread (shown, 1, sizeof shown - 1u, f)] = 0;
  const int status                              = pclose (f);
#ifdef _WIN32
  return status;
#else
  return WIFEXITED (status) ? WEXITSTATUS (status) : -1;
#endif
}

static int
in_words (void)
{
  static const struct
  {
    const char *args;
    int         status;
    const char *text; /* all of it, or how it begins */
  } SAYS[] = {
    { "no.view", 1,
      "error: there is no no.view. Give a screen file, or none to see every "
      "value.\n" },
    { "--preset mpks", 1, "error: there is no preset \"mpks\". There are: " },
    { "--print-preset mpks", 1,
      "error: there is no preset \"mpks\". There are: " },
    { "gone.view", 1, "error: gone.view, line 3: there is no ./no-such in " },
    { "path.view", 1,
      "error: path.view, line 2: there is no program no-such-one in PATH. "
      "Install it, or write where it is, such as ./no-such-one.\n" },
    { "word.view", 1,
      "error: word.view, line 2: [program <name>] has \"run\", \"source\" and "
      "\"layout\".\n" },
    { "name.view", 1,
      "error: name.view, line 2: \"a/b\" is no program's name: use letters, "
      "digits, \".\", \"-\" and \"_\".\n" },
    { "twice.view", 1,
      "error: twice.view, line 3: there are two programs of the name "
      "\"a\".\n" },
    { "two.view", 1,
      "error: this is not a terminal. Use --once to print the screen one "
      "time.\n" },
    { "two.view --preset async", 2, "error: give a file or a preset, not " },
    { "two.view --live x", 2, "error: --live is for a screen without " },
    { "--what", 2, "error: \"--what\" is not understood. See " },
    { "--live", 2, "error: --live needs a value.\n" },
    { "--help", 0, "usage: doppler-console [FILE]" },
    { "--version", 0, "doppler-console " },
    { "--presets", 0, "async " },
  };
  if (config ("gone.view", line ("a", "good", "never", ""), "b = ./no-such\n",
              "")
      || config ("path.view", "b = no-such-one\n", "", "")
      || file ("word.view", "[program a]\nrum = x\n")
      || config ("name.view", "a/b = x\n", "", "")
      || config ("twice.view", "a = x\n", "a = y\n", ""))
    return 1;
  remove ("one.log");
  for (size_t k = 0; k < sizeof SAYS / sizeof *SAYS; k++)
    {
      const int    status = says (SAYS[k].args);
      const char  *text   = SAYS[k].text;
      const size_t n      = strlen (text);
      DP_CHECK_MSG (status == SAYS[k].status, SAYS[k].args);
      DP_CHECK_MSG (text[n - 1] == '\n' ? !strcmp (shown, text)
                                        : !strncmp (shown, text, n),
                    shown);
    }
  DP_CHECK_MSG (!*text_in ("a.log") || !strstr (text_in ("a.log"), "never"),
                "nothing is started before all is right");
  DP_CHECK_MSG (!*text_in ("one.log"), "nor without a terminal");

  /* A preset that is printed is a file that works. */
  DP_CHECK (says ("--print-preset ccsds415") == 0);
  DP_CHECK (!strcmp (shown, dp__view_preset ("ccsds415")));
  return 0;
}

/* Once: what is there now, and nothing starts. */
static int
just_once (void)
{
  dp_live_t *live = dp_live_create ("now");
  DP_REQUIRE (live);
  for (int k = 0; k < 150; k++)
    {
      char name[16];
      snprintf (name, sizeof name, "v%d", k);
      dp_live_set (live, name, k);
    }
  dp_live_send (live);
  DP_CHECK (says ("--live now --once") == 0);
  DP_CHECK_MSG (strstr (shown, "Updated 0 s ago") && strstr (shown, " v0 ")
                    && strstr (shown, " v149 "),
                "all of it, however much it is");
  DP_CHECK (says ("--preset ccsds415 --live now --once") == 0);
  DP_CHECK_MSG (strstr (shown, "Frames passed CRC") && !strstr (shown, " v0 "),
                shown);
  char path[1200];
  snprintf (path, sizeof path, "%s", dp_live_path (live));
  dp_live_destroy (live);
  DP_CHECK (says ("--live=now --once") == 0);
  DP_CHECK_MSG (strstr (shown, "Ended 0 s ago")
                    || strstr (shown, "Ended 1 s ago"),
                shown);

  /* The same message in a form that comes with a later release. */
  FILE *f = fopen (path, "r+b");
  DP_REQUIRE_MSG (f, path);
  static char  all[1 << 20];
  const size_t n  = fread (all, 1, sizeof all, f);
  const char  *at = NULL;
  for (size_t k = 0; !at && k + 8u < n; k++)
    if (!memcmp (all + k, "\"form\":1", 8))
      at = all + k;
  DP_REQUIRE (at && !fseek (f, (long)(at - all) + 7, SEEK_SET));
  fputc ('9', f);
  fclose (f);
  DP_CHECK (says ("--live now --once") == 1);
  DP_CHECK_MSG (!strncmp (shown, "error: this receiver is from doppler ", 37)
                    && strstr (shown, "can't read its values. Install the "
                                      "same version of both.\n"),
                shown);

  remove ("one.log");
  DP_CHECK (says ("two.view --once") == 0);
  DP_CHECK (strstr (shown, "one") && strstr (shown, "pool"));
  DP_CHECK (!*text_in ("one.log"));
  return 0;
}

int
main (int argc, char **argv)
{
  if (argc > 3 && !strcmp (argv[1], "receiver"))
    return receiver (argc, argv);
  if (argc > 1 && !strcmp (argv[1], "console"))
    {
#ifdef _WIN32
      /* The path that win_begin() adds is for other tests. */
      if (argc > 2 && !strncmp (argv[argc - 1], "console-told-", 13))
        argc--;
#endif
      return dp__console_main (argc - 1, argv + 1);
    }

#ifdef _WIN32
  GetModuleFileNameA (NULL, self, sizeof self);
  SetConsoleCtrlHandler (NULL, FALSE);
#else
  char *whole_self = realpath (argv[0], NULL);
  DP_REQUIRE (whole_self && strlen (whole_self) < sizeof self);
  strcpy (self, whole_self);
  free (whole_self);
  signal (SIGINT, SIG_DFL);
  atexit (done);
#endif
  /* Windows gives a process number again soon, and a run that failed has left
     its folder. */
  int taken = 0;
  do
    snprintf (folder, sizeof folder, "%s/console app %ld.%d",
              dp_test_tmpdir (), (long)getpid (), taken);
  while (mkdir (folder, 0700) && errno == EEXIST && ++taken < 100);
  DP_REQUIRE (!chdir (folder));
  /* The places of the live files, on each system. */
  put_env ("XDG_RUNTIME_DIR", folder);
  put_env ("TMPDIR", folder);
  put_env ("LOCALAPPDATA", folder);
#ifdef _WIN32
  DP_REQUIRE (!_mkdir ("Temp"));
#endif

  if (two ("q") || two ("\x03") || two ("xsq") || a_deaf_one () || a_bad_one ()
      || one_alone () || of_their_own () || killed ()
#ifndef _WIN32
      || behind_a_script () || asked_by_others ()
#endif
      || in_words () || just_once ())
    return 1;
  DP_TEST_END ("test_console_app");
}

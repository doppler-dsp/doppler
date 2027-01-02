/**
 * @file console_cost.c
 * @brief What a screen inside a program takes of its receivers' time, and what
 *        the program notices of a terminal that has stopped taking output.
 *
 * A pool of one and of ten receivers, each holding a CCSDS 415.1-B-1 link of
 * its own with frames of 256 octets (16 in --check), is pushed a group of
 * 56,000 samples at a time, 5.1 ms of signal. After each push it sets its live
 * values and sends them if it is time to. Push and values are timed together.
 * The pushes are held to real time, as a live input holds them. The screen is
 * up for one second of them and down for the next, in turn, on one pool and
 * one signal, so both rows are from the same run. The pool has one thread for
 * one receiver, and its own choice for ten.
 *
 * `bytes` is what the terminal was sent in a second. Another process takes it
 * there, as an ssh or a window does.
 *
 *   validate_console_cost           the table
 *   validate_console_cost --check   a short run with frames of 16 octets: the
 *                                   report is made from this one
 *   ... --emit                      as CSV blocks, for the report
 *
 * It makes its own terminal, runs itself in it, and prints what it measured to
 * the one it was started from, or to a file.
 */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#endif
#include "doppler/console/console_core.h"
#include "doppler/timing/timing_core.h"
#include "dp_live_scene.h"
#include "dp_tmpdir_test.h"

#include <stdio.h>
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#endif

#define PUSH 56000u

/* A drawn screen is more than this: the panels' eight rows of 78 columns,
   once. Taking the terminal and giving it back alone sends far less. */
#define DRAWN (8.0 * 78.0)

/* What the two processes tell each other: the terminal's reader counts what
   comes, and stops when told to. */
typedef struct
{
  uint64_t bytes;
  int      hold;
} seen_t;

static seen_t *seen;
static FILE   *out;

static uint64_t
bytes (void)
{
  return seen ? __atomic_load_n (&seen->bytes, __ATOMIC_RELAXED) : 0u;
}

typedef struct
{
  double *t;
  size_t  n;
  double  span;
  double  bytes;
} side_t;

/* `k` receivers, `n` blocks of `len` pushes with a screen and as many
   without. */
static int
row (int k, size_t n, size_t len, int emit)
{
  const double end_s = 6.0 + (double)(2u * n * len * PUSH) / FS;
  scene_t      s;
  if (scene_make (&s, k, end_s, PUSH))
    return 1;
  dp_async_dsss_pool_state_t *p
      = dp_s415_pool (code, FC, (size_t)k, 0.4, k == 1 ? 1 : 0);
  const char *why  = NULL;
  dp_live_t  *live = dp__live_create_why ("/no/such/place", &why);
  DP_REQUIRE_MSG (p && live, why ? why : "no pool");
  const double clock   = clock_read ();
  side_t       side[2] = { { 0 } };
  for (int i = 0; i < 2; i++)
    DP_REQUIRE (side[i].t = (double *)malloc (n * len * sizeof (double)));

  double t = 0.0;
  for (; !all_locked (p) && t < end_s; t += PUSH / FS)
    {
      DP_REQUIRE (dp_air_next (&s.air, s.x, PUSH));
      (void)dp_async_dsss_pool_push (p, s.x, PUSH);
    }
  for (size_t b = 0; b < 2u * n; b++)
    {
      side_t       *at  = &side[b & 1u];
      dp_console_t *con = NULL;
      if (b & 1u)
        {
          con = dp_console_start (live, "preset:ccsds415", &why);
          DP_REQUIRE_MSG (con, why);
        }
      dp_thread_sleep_us (50000); /* the last screen's end has been taken */
      dp_sample_clock_t pace;
      dp_sample_clock_init (&pace, FS, 0);
      const uint64_t from = jm_bench_now_ns (), before = bytes ();
      for (size_t i = 0; i < len; i++)
        {
          DP_REQUIRE (dp_air_next (&s.air, s.x, PUSH));
          const uint64_t t0 = jm_bench_now_ns ();
          (void)dp_async_dsss_pool_push (p, s.x, PUSH);
          dp_async_dsss_pool_live (p, live);
          (void)dp_live_send (live);
          at->t[at->n++]
              = jm_bench_elapsed_sec (t0, jm_bench_now_ns ()) - clock;
          dp_sample_clock_pace (&pace, PUSH);
        }
      at->span += jm_bench_elapsed_sec (from, jm_bench_now_ns ());
      at->bytes += (double)(bytes () - before);
      DP_CHECK (dp_console_stop (con) == DP_OK);
    }
  const int held = all_locked (p);
  DP_CHECK_MSG (held, "every signal was held for the whole run");
  for (int i = 0; i < 2; i++)
    {
      qsort (side[i].t, side[i].n, sizeof (double), ascending);
      fprintf (
          out,
          emit
              ? "%d,%d,%zu,%.1f,%.1f,%.1f,%.0f,%d\n"
              : "| %9d | %6d | %6zu | %9.1f | %9.1f | %9.1f | %7.0f | %4d |\n",
          k, i, side[i].n, side[i].t[side[i].n / 2] * 1e6,
          side[i].t[side[i].n * 99 / 100] * 1e6,
          side[i].t[side[i].n - 1] * 1e6, side[i].bytes / side[i].span, held);
      free (side[i].t);
    }
  DP_CHECK_MSG (side[1].bytes > (double)n * DRAWN, "the screen was drawn");
  DP_CHECK_MSG (side[0].bytes == 0.0, "and was not when it was down");
  dp_async_dsss_pool_destroy (p);
  dp_live_destroy (live);
  scene_free (&s);
  return 0;
}

/* Nobody takes the terminal's output any more: what a send and the end of
   the screen take then. */
static int
stuck (int emit)
{
  const char *why  = NULL;
  dp_live_t  *live = dp__live_create_why ("/no/such/place", &why);
  DP_REQUIRE_MSG (live, why);
  dp_console_t *con = dp_console_start (live, NULL, &why);
  DP_REQUIRE_MSG (con, why);
  __atomic_store_n (&seen->hold, 1, __ATOMIC_RELEASE);
  double         worst = 0.0;
  size_t         n     = 0;
  const uint64_t from  = jm_bench_now_ns ();
  for (; jm_bench_elapsed_sec (from, jm_bench_now_ns ()) < 3.0; n++)
    {
      char value[513];
      memset (value, (int)('a' + n % 26u), sizeof value - 1u);
      value[sizeof value - 1u] = '\0';
      const uint64_t t0        = jm_bench_now_ns ();
      for (int i = 0; i < 40; i++)
        {
          char name[16];
          snprintf (name, sizeof name, "value%d", i);
          (void)dp_live_set_text (live, name, value);
        }
      dp_live_make_due (live);
      (void)dp_live_send (live);
      worst = fmax (worst, jm_bench_elapsed_sec (t0, jm_bench_now_ns ()));
      dp_thread_sleep_us (1000);
    }
  const int      second = dp_console_start (live, NULL, &why) != NULL;
  const uint64_t t0     = jm_bench_now_ns ();
  const int      rc     = dp_console_stop (con);
  const double   took   = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
  __atomic_store_n (&seen->hold, 0, __ATOMIC_RELEASE);
  DP_CHECK_MSG (rc == DP_ERR_TIMEOUT, "the terminal was full");
  DP_CHECK_MSG (!second, "one screen at a time");
  fprintf (out, "%s\n%zu,%.2f,%.2f,%d,%d\n",
           emit ? "#stuck\nsends,worst_ms,stop_s,gave_up,second"
                : "\na stuck terminal: sends, the longest in ms, the stop in "
                  "s, whether "
                  "it gave up, whether a second screen started",
           n, worst * 1e3, took, rc == DP_ERR_TIMEOUT, second);
  dp_live_destroy (live);
  return 0;
}

static int
measure (int check, int emit)
{
  fputs (emit ? "#screen\nreceivers,screen,pushes,median_us,p99_us,worst_us,"
                "bytes,held\n"
              : "| receivers | screen | pushes | median us | 99 %, us  | "
                "worst us  | bytes   | held |\n",
         out);
  for (int k = 1; k <= MOST; k += MOST - 1)
    if (row (k, check ? 1u : 20u, 196u, emit))
      return 1;
  return stuck (emit);
}

static int
verdict (int emit)
{
  if (emit)
    DP_TEST_EMIT_END ("validate_console_cost");
  DP_TEST_END ("validate_console_cost");
}

#ifndef _WIN32
/* The terminal's other end: take what comes, and count it. */
static void
take (int end, pid_t child, int *status)
{
  static char in[65536];
  while (waitpid (child, status, WNOHANG) == 0)
    {
      struct pollfd f = { .fd = end, .events = POLLIN };
      if (__atomic_load_n (&seen->hold, __ATOMIC_ACQUIRE))
        {
          dp_thread_sleep_us (1000);
          continue;
        }
      if (poll (&f, 1, 10) > 0)
        {
          const ssize_t n = read (end, in, sizeof in);
          if (n > 0)
            __atomic_fetch_add (&seen->bytes, (uint64_t)n, __ATOMIC_RELAXED);
        }
    }
}

static int
in_a_terminal (int check, int emit)
{
  const int end = posix_openpt (O_RDWR | O_NOCTTY);
  DP_REQUIRE (end >= 0 && !grantpt (end) && !unlockpt (end));
  const char          *name = ptsname (end);
  const int            keep = open (name, O_RDWR | O_NOCTTY);
  const struct winsize size = { .ws_row = 40, .ws_col = 100 };
  DP_REQUIRE (keep >= 0 && !ioctl (keep, TIOCSWINSZ, &size));
  seen = (seen_t *)mmap (NULL, sizeof *seen, PROT_READ | PROT_WRITE,
                         MAP_SHARED | MAP_ANON, -1, 0);
  DP_REQUIRE (seen != MAP_FAILED);
  fflush (NULL);
  const pid_t child = fork ();
  DP_REQUIRE (child >= 0);
  if (!child)
    {
      out = fdopen (dup (1), "w");
      setsid ();
      ioctl (keep, TIOCSCTTY, 0);
      for (int k = 0; k < 2; k++) /* stderr stays, for what fails */
        dup2 (keep, k);
      int rc = measure (check, emit);
      fflush (out);
      /* The verdict goes where the table went. */
      dup2 (fileno (out), 1);
      rc |= verdict (emit);
      fflush (NULL);
      _exit (rc);
    }
  int status = 1;
  take (end, child, &status);
  return WIFEXITED (status) ? WEXITSTATUS (status) : 1;
}
#else

/* The terminal's other end: take what comes, and count it. */
DP_THREAD_FN (take, arg)
{
  static char in[65536];
  HANDLE      end = (HANDLE)arg;
  DWORD       n;
  for (;;)
    {
      if (__atomic_load_n (&seen->hold, __ATOMIC_ACQUIRE))
        {
          dp_thread_sleep_us (1000);
          continue;
        }
      if (!ReadFile (end, in, sizeof in, &n, NULL))
        break;
      __atomic_fetch_add (&seen->bytes, (uint64_t)n, __ATOMIC_RELAXED);
    }
  DP_THREAD_RETURN;
}

/* The memory that both processes count in. */
static int
share (const char *name)
{
  HANDLE map = CreateFileMappingA (INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
                                   0, sizeof *seen, name);
  seen       = map ? (seen_t *)MapViewOfFile (map, FILE_MAP_ALL_ACCESS, 0, 0,
                                              sizeof *seen)
                   : NULL;
  DP_REQUIRE (seen != NULL);
  return 0;
}

static int
in_a_terminal (int check, int emit)
{
  char                name[64], path[MAX_PATH], self[MAX_PATH];
  char                line[3 * MAX_PATH];
  HPCON               con;
  HANDLE              in, out_end, a, b;
  SIZE_T              n  = 0;
  STARTUPINFOEXA      si = { 0 };
  PROCESS_INFORMATION is;
  dp_thread_t         reader;
  snprintf (name, sizeof name, "dp-console-cost-%lu", GetCurrentProcessId ());
  snprintf (path, sizeof path, "%s/%s.txt", dp_test_tmpdir (), name);
  if (share (name))
    return 1;
  DP_REQUIRE (CreatePipe (&a, &in, NULL, 0)
              && CreatePipe (&out_end, &b, NULL, 0));
  const COORD size = { 100, 40 };
  DP_REQUIRE (CreatePseudoConsole (size, a, b, 0, &con) == S_OK);
  CloseHandle (a);
  CloseHandle (b);
  InitializeProcThreadAttributeList (NULL, 1, 0, &n);
  si.StartupInfo.cb = sizeof si;
  /* None of ours: the console gives it its own. */
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.lpAttributeList     = (LPPROC_THREAD_ATTRIBUTE_LIST)calloc (1, n);
  DP_REQUIRE (
      si.lpAttributeList
      && InitializeProcThreadAttributeList (si.lpAttributeList, 1, 0, &n)
      && UpdateProcThreadAttribute (si.lpAttributeList, 0,
                                    PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, con,
                                    sizeof con, NULL, NULL));
  GetModuleFileNameA (NULL, self, sizeof self);
  snprintf (line, sizeof line, "\"%s\" %s %s --inside %s \"%s\"", self,
            check ? "--check" : "", emit ? "--emit" : "", name, path);
  DP_REQUIRE (!dp_thread_create (&reader, take, out_end));
  DP_REQUIRE (CreateProcessA (NULL, line, NULL, NULL, FALSE,
                              EXTENDED_STARTUPINFO_PRESENT, NULL, NULL,
                              &si.StartupInfo, &is));
  DWORD rc = 1;
  WaitForSingleObject (is.hProcess, INFINITE);
  GetExitCodeProcess (is.hProcess, &rc);
  CloseHandle (is.hProcess);
  CloseHandle (is.hThread);
  __atomic_store_n (&seen->hold, 0, __ATOMIC_RELEASE);
  ClosePseudoConsole (con);
  (void)dp_thread_join (reader);
  FILE *f = fopen (path, "r");
  for (int c; f && (c = fgetc (f)) != EOF;)
    putchar (c);
  if (f)
    fclose (f);
  remove (path);
  free (si.lpAttributeList);
  return (int)rc;
}

/* The process in that terminal. */
static int
inside (const char *name, const char *path, int check, int emit)
{
  if (share (name))
    return 1;
  out = fopen (path, "w");
  DP_REQUIRE (out && freopen (path, "a", stderr));
  setvbuf (stderr, NULL, _IONBF, 0);
  int rc = measure (check, emit);
  fclose (out);
  DP_REQUIRE (freopen (path, "a", stdout));
  return rc | verdict (emit);
}
#endif

int
main (int argc, char **argv)
{
  int check = 0, emit = 0, in = 0;
  for (int i = 1; i < argc; i++)
    if (!strcmp (argv[i], "--check"))
      check = 1;
    else if (!strcmp (argv[i], "--emit"))
      emit = 1;
#ifdef _WIN32
    else if (!strcmp (argv[i], "--inside") && i + 2 < argc)
      {
        in = i;
        i += 2;
      }
#endif
    else
      {
        fprintf (stderr, "%s is no option of this program\n", argv[i]);
        return 2;
      }
  dp_dsss_gold_1023 (code);
  if (check)
    octets = 16;
#ifdef _WIN32
  if (in)
    return inside (argv[in + 1], argv[in + 2], check, emit);
#endif
  (void)in;
  return in_a_terminal (check, emit);
}

/**
 * @file dp_parallel_rod.c
 * @brief What dp_parallel_for() and dp_pool_run() cost, and what they buy,
 *        on the machine this runs on.
 *
 * The measuring instrument of docs/design/dp-parallel.md. It uses the public
 * API of dp_parallel.h, plus one macro over dp_cond_wait that counts the
 * times the caller went to sleep. One source therefore measures any version
 * of dp_parallel.h that stays header-only and sleeps through dp_cond_wait.
 *
 *   cells       every (primitive, threads T, items n, work per item W,
 *               arrival) of the grid: least, median and p99 wall time a run;
 *               overhead over the ideal n * W / min(n, T); speedup over the
 *               serial loop at the same n, W and arrival; processor time
 *               against wall time. A cell whose p99 exceeds 5x its median is
 *               flagged UNSTABLE, never averaged away. For the pool, also the
 *               caller's own wake: the time from the last item finished to
 *               the return, and the share of runs in which the caller slept.
 *   wake        the caller's call to each thread's first item, by order of
 *               arrival, and how long that item took (a slow core shows).
 *   lifecycle   creating and destroying a pool, and resident memory, per
 *               helper; creating and joining dp_parallel_for()'s helpers.
 *   break-even  for each primitive, T and arrival, the smallest work per
 *               share that beats the serial loop by 1.2x and from which no
 *               larger share loses to it. The design page says why 1.2.
 *               It is read off a grid, so it is printed as the two steps
 *               it lies between, and a threshold takes the upper one. With
 *               several passes it is the pass that needs the most work.
 *   structure   no timing: every index once, the serial loop's bytes, no
 *               more threads than the run can use, nothing after the return.
 *
 * The work is a chain of dependent multiply-adds, fitted at start to a
 * microsecond on the calling core. Three things stop a compiler that deletes
 * it from going unnoticed: the calibration band, every item's stored result
 * against its expected value, and a timed cell whose work took under a tenth
 * of what was asked.
 *
 * A processor changes speed, after an idle gap most of all, and a fit made
 * at one speed misstates the work done at another. So the serial loop is
 * timed again before and after every cell, under that cell's own arrival.
 * Off the work asked for by more than FIT_BAND before, the chain is fitted
 * again; after, the cell is measured again. The work a cell reports is what
 * its items took the serial loop, beside the nominal work of the grid. A
 * cell that never settled, or that the clock could not time, is flagged
 * UNHELD, counted, and left out of the break-evens.
 *
 * Arrival is back to back, or after an idle gap slept outside the timed
 * region, so the helpers are parked as they are between frames. Nothing
 * here spins.
 *
 * Run with no argument for a moderate grid, or:
 *   --full          the whole grid (tens of minutes)
 *   --check         seconds: the structure, the calibration and a few cells;
 *                   what CTest runs. No cell's time is asserted: work that
 *                   did not hold is a machine whose clock moved, and is
 *                   flagged as in any other run.
 *   --passes K      measure the cells K times over, a new pool each time
 *                   (3 with --full, else 1): a cell can settle differently
 *                   from one pool to the next
 *   --emit          one JSON document on stdout (the table goes to stderr)
 *   --check --emit  the --check run as the CSV blocks a validator parses
 *   --commit HASH   recorded in the JSON
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* sched_getcpu */
#endif
#include "doppler/clib_common.h"
#include "doppler/dp_thread.h"

/* Sleeps on a condition variable by this thread. dp_parallel.h is
   header-only, so the macro reaches its one wait on the caller's side. The
   parenthesized name is the real function. */
static _Thread_local unsigned tl_waits;
#define dp_cond_wait(c, m) (tl_waits++, (dp_cond_wait)(c, m))

#include "doppler/dp_parallel.h"
#include "dp_test.h"
#include "jm_bench.h"
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifdef __linux__
#include <sched.h>
#include <sys/wait.h>
#endif

/* ── the work ───────────────────────────────────────────────────────────── */

#define KA 6364136223846793005u
#define KC 1442695040888963407u

/* A dependent chain: each step needs the last, so it cannot be vectorized
   or reordered, and its result is stored, so it cannot be deleted.  The
   empty asm makes the compiler finish each step: unrolled, several steps
   of x * KA + KC fold into one multiply by a power of KA, which clang
   does, and then a step was not the same work from one compiler, or one
   loop length, to the next.  It is volatile so that a call has a side
   effect and stays between two clock reads: without that the result
   depends on the arguments alone, and GCC 11 moved the call out of them,
   so the fit read 0.02 us for 2^18 steps.  One body, never inlined: GCC
   15.2 on aarch64 kept the step count of one inlined copy on the stack,
   and the fit made with that copy took 2.3 times as long a step as the
   timed items. */
#if defined(_MSC_VER) && !defined(__clang__)
#define ONE_BODY __declspec (noinline)
#elif defined(__GNUC__) && !defined(__clang__)
#define ONE_BODY __attribute__ ((noinline, noclone))
#else
#define ONE_BODY __attribute__ ((noinline))
#endif
static ONE_BODY uint64_t
kernel (uint64_t x, uint64_t iters)
{
  for (uint64_t k = 0; k < iters; k++)
    {
      x = x * KA + KC;
#if defined(__GNUC__) || defined(__clang__)
      __asm__ volatile ("" : "+r"(x));
#endif
    }
  return x;
}

static volatile uint64_t sink;

static _Thread_local unsigned tl_run; /* the run this thread last joined */

static _Thread_local int tl_caller; /* set on the thread that calls the pool */

/* Where a caller's item waits until a helper is inside one of its own. */
typedef struct
{
  dp_mutex_t mu;
  dp_cond_t  cv;
  int        helper_in;
} meet_t;

typedef struct
{
  uint64_t      iters;     /* kernel steps per item                        */
  uint64_t     *slot;      /* one cache line per item: no false sharing    */
  atomic_ulong  calls;     /* body calls, checked against runs * n         */
  unsigned long last;      /* the value of calls that ends this run        */
  uint64_t      end_ns;    /* when the item that reached it finished       */
  double        tail_us;   /* from then to the return                      */
  int           slept;     /* the caller slept in this run                 */
  unsigned      nap_us;    /* a helper's item sleeps this long, and        */
  meet_t       *meet;      /* the caller's waits for one (a check only)    */
  int           track;     /* record each thread's first item of a run     */
  unsigned      run;       /* this run's id, 1 and up                      */
  uint64_t      t0;        /* the caller's clock just before the call      */
  atomic_int    nfirst;    /* threads that have recorded a first item      */
  int           cap;       /* room in first_ns / first_dur                 */
  uint64_t     *first_ns;  /* call to a thread's first item, ns            */
  uint64_t     *first_dur; /* that first item's own duration, ns           */
} rod_ctx_t;

/* The one clock every timing here reads.  check_stopped_clock() stops it, to
   show that a time of zero is flagged and never divided by. */
static int clock_stopped;

static uint64_t
now_ns (void)
{
  return clock_stopped ? 1u : jm_bench_now_ns ();
}

/* The caller's item returns once a helper has an item; the helper's then
   sleeps nap_us.  The wait is the real dp_cond_wait, not the counting
   macro: it is the check's sleep and not the pool's. */
static void
helper_ends_last (meet_t *m, unsigned nap_us)
{
  dp_mutex_lock (&m->mu);
  if (tl_caller)
    while (!m->helper_in)
      (dp_cond_wait) (&m->cv, &m->mu);
  else
    {
      m->helper_in = 1;
      dp_cond_signal (&m->cv);
    }
  dp_mutex_unlock (&m->mu);
  if (!tl_caller)
    dp_thread_sleep_us (nap_us);
}

static void
body (size_t i, void *arg)
{
  rod_ctx_t *c     = (rod_ctx_t *)arg;
  uint64_t   start = 0;
  int        first = 0;
  if (c->track && tl_run != c->run)
    {
      tl_run = c->run;
      first  = 1;
      start  = now_ns ();
    }
  c->slot[i * 8] = kernel ((uint64_t)i + 1u, c->iters);
  if (c->meet)
    helper_ends_last (c->meet, c->nap_us);
  if (atomic_fetch_add (&c->calls, 1ul) + 1ul == c->last)
    c->end_ns = now_ns ();
  if (first)
    {
      const int k = atomic_fetch_add (&c->nfirst, 1);
      if (k < c->cap)
        {
          c->first_ns[k]  = start - c->t0;
          c->first_dur[k] = now_ns () - start;
        }
    }
}

/* Read every item's result, so the work is live. */
static void
consume (const rod_ctx_t *c, size_t n)
{
  uint64_t s = 0;
  for (size_t i = 0; i < n; i++)
    s += c->slot[i * 8];
  sink = sink + s;
}

/* ── the host ───────────────────────────────────────────────────────────── */

static int
logical_cores (void)
{
#ifdef _WIN32
  SYSTEM_INFO si;
  GetSystemInfo (&si);
  return (int)si.dwNumberOfProcessors;
#else
  long n = sysconf (_SC_NPROCESSORS_ONLN);
  return n > 0 ? (int)n : 1;
#endif
}

/* Process CPU time (user + system), microseconds. */
static double
cpu_us (void)
{
#ifdef _WIN32
  FILETIME c, e, k, u;
  GetProcessTimes (GetCurrentProcess (), &c, &e, &k, &u);
  ULARGE_INTEGER kk, uu;
  kk.LowPart  = k.dwLowDateTime;
  kk.HighPart = k.dwHighDateTime;
  uu.LowPart  = u.dwLowDateTime;
  uu.HighPart = u.dwHighDateTime;
  return (double)(kk.QuadPart + uu.QuadPart) / 10.0; /* 100 ns units */
#else
  struct rusage r;
  getrusage (RUSAGE_SELF, &r);
  return (double)(r.ru_utime.tv_sec + r.ru_stime.tv_sec) * 1e6
         + (double)(r.ru_utime.tv_usec + r.ru_stime.tv_usec);
#endif
}

#ifdef __linux__
/* Resident memory in KiB, or -1. smaps_rollup walks the page tables;
   VmRSS lags them by up to a batch of pages a thread. */
static long
rss_kib (void)
{
  FILE *f = fopen ("/proc/self/smaps_rollup", "r");
  char  line[256];
  long  v = -1;
  if (!f)
    return -1;
  while (fgets (line, sizeof line, f))
    if (strncmp (line, "Rss:", 4) == 0)
      v = strtol (line + 4, NULL, 10);
  fclose (f);
  return v;
}
#endif

static void
touch_body (size_t i, void *arg)
{
  (void)i;
  atomic_fetch_add ((atomic_ulong *)arg, 1ul);
}

/* Resident memory per parked helper of a pool of @p threads, KiB, or -1
   where it is not read (Linux only). Measured in a forked child, so this
   must be called before the process starts a thread: libc keeps the stacks
   of finished threads, and a second pool in one process reuses them and
   appears to cost nothing. */
static double
rss_per_helper (int threads)
{
  double v = -1.0;
#ifdef __linux__
  int fd[2];
  if (threads < 2 || pipe (fd) != 0)
    return v;
  fflush (NULL);
  const pid_t pid = fork ();
  if (pid == 0)
    {
      atomic_ulong hits = 0;
      /* A first pool, kept: the process's first thread costs a fixed
         amount that is no helper's, and its stack must not be reused. */
      dp_pool_t *first = dp_pool_create (2);
      dp_pool_run (first, 2, touch_body, &hits);
      dp_thread_sleep_us (20000);
      const long a = rss_kib ();
      dp_pool_t *p = dp_pool_create (threads);
      dp_pool_run (p, (size_t)threads, touch_body, &hits);
      dp_thread_sleep_us (20000); /* every helper started, and parked */
      const long b = rss_kib ();
      double     each
          = a < 0 || b < 0 ? -1.0 : (double)(b - a) / (double)(threads - 1);
      const int bad = write (fd[1], &each, sizeof each) != sizeof each;
      _exit (bad);
    }
  close (fd[1]);
  if (pid < 0 || read (fd[0], &v, sizeof v) != sizeof v)
    v = -1.0;
  close (fd[0]);
  if (pid > 0)
    (void)waitpid (pid, NULL, 0);
#else
  (void)threads;
#endif
  return v;
}

/* The first line of path, newline dropped, or "" where it cannot be read. */
static void
read_line (const char *path, char *out, size_t cap)
{
  out[0]  = '\0';
  FILE *f = fopen (path, "r");
  if (!f)
    return;
  if (fgets (out, (int)cap, f))
    out[strcspn (out, "\n")] = '\0';
  fclose (f);
}

typedef struct
{
  char cpu_model[160];
  char online[64];
  char governor[64];
  char idle[160]; /* cpu0's idle states, and how long each takes to leave */
  int  wsl2;
  int  cores;
  int  cal_cpu; /* the core the calibration ran on, -1 if not known */
  char compiler[96];
} host_t;

static void
host_read (host_t *h)
{
  memset (h, 0, sizeof *h);
  h->cores   = logical_cores ();
  h->cal_cpu = -1;
  strcpy (h->cpu_model, "unknown");
#ifdef __linux__
  FILE *f = fopen ("/proc/cpuinfo", "r");
  if (f)
    {
      char line[256], impl[32] = "", part[32] = "";
      while (fgets (line, sizeof line, f))
        {
          char *v = strchr (line, ':');
          if (!v)
            continue;
          v += 1 + (v[1] == ' ');
          v[strcspn (v, "\n")] = '\0';
          if (strncmp (line, "model name", 10) == 0)
            {
              snprintf (h->cpu_model, sizeof h->cpu_model, "%s", v);
              break;
            }
          if (!impl[0] && strncmp (line, "CPU implementer", 15) == 0)
            snprintf (impl, sizeof impl, "%s", v);
          if (!part[0] && strncmp (line, "CPU part", 8) == 0)
            snprintf (part, sizeof part, "%s", v);
        }
      fclose (f);
      if (strcmp (h->cpu_model, "unknown") == 0 && impl[0])
        snprintf (h->cpu_model, sizeof h->cpu_model,
                  "arm implementer %s part %s", impl, part);
    }
  read_line ("/sys/devices/system/cpu/online", h->online, sizeof h->online);
  read_line ("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor",
             h->governor, sizeof h->governor);
  for (int k = 0; k < 16; k++)
    {
      char         path[96], name[32], us[24];
      const size_t at = strlen (h->idle);
      snprintf (path, sizeof path,
                "/sys/devices/system/cpu/cpu0/cpuidle/state%d/name", k);
      read_line (path, name, sizeof name);
      snprintf (path, sizeof path,
                "/sys/devices/system/cpu/cpu0/cpuidle/state%d/latency", k);
      read_line (path, us, sizeof us);
      if (!name[0])
        break;
      snprintf (h->idle + at, sizeof h->idle - at, "%s%s %s us",
                at ? ", " : "", name, us[0] ? us : "?");
    }
  char ver[512];
  read_line ("/proc/version", ver, sizeof ver);
  for (char *p = ver; *p; p++)
    if ((*p | 32) == 'm' && strncmp (p + 1, "icrosoft", 8) == 0)
      h->wsl2 = 1;
  h->cal_cpu = sched_getcpu ();
#endif
#if defined(__clang__)
  snprintf (h->compiler, sizeof h->compiler, "clang %s", __clang_version__);
#elif defined(__GNUC__)
  snprintf (h->compiler, sizeof h->compiler, "gcc %s", __VERSION__);
#elif defined(_MSC_VER)
  snprintf (h->compiler, sizeof h->compiler, "msvc %d", _MSC_VER);
#endif
}

/* Asks Windows to run this process at full speed. Left to choose, Windows 11
   gave a background run (a test, a CI job) only the slower cores of an ARM64
   laptop, at a clock that kept dropping to 0.4 of its best, so the
   work the fit had just timed ran 2.6x long (#3863). Other systems are not
   asked, and a refusal is said, since the figures then may not hold. */
static void
full_speed (void)
{
#ifdef _WIN32
  PROCESS_POWER_THROTTLING_STATE p = { 0 };

  p.Version     = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
  p.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
  if (!SetProcessInformation (GetCurrentProcess (), ProcessPowerThrottling, &p,
                              sizeof p))
    fprintf (stderr,
             "dp_parallel_rod: Windows refused full speed (error %lu)\n",
             (unsigned long)GetLastError ());
#endif
}

/* ── calibration ────────────────────────────────────────────────────────── */

typedef struct
{
  double iters_per_us;
  double target_us[4], achieved_us[4];
} cal_t;

/* Times reps runs of the kernel into us. */
static void
kernel_read_us (uint64_t iters, int reps, double *us)
{
  for (int r = 0; r < reps; r++)
    {
      uint64_t t0 = now_ns ();
      sink        = sink + kernel ((uint64_t)r + 1u, iters);
      us[r]       = (double)(now_ns () - t0) / 1e3;
    }
}

static double
least (const double *us, int n)
{
  double best = us[0];
  for (int k = 1; k < n; k++)
    if (us[k] < best)
      best = us[k];
  return best;
}

enum
{
  FIT_TRIES  = 5,  /* refits in a row                                 */
  FIT_READS  = 50, /* the most readings behind one figure             */
  PROBE_RUNS = 10, /* runs of the serial loop that time the work      */
  MAX_GAPS   = 4
};
static const double FIT_BAND    = 0.10; /* the work may miss by this share */
static const double FIT_FROM_US = 3.0;  /* below, the clock's reads show   */

/* Whether work of us missed want by more than the band; at its very edge it
   did not. As bounds, because us / want - 1 rounds there: two inlined copies
   of that read 33 for 30 one inside and one outside, a division in the one
   and a fused multiply by 1 / want in the other (#3910). */
static int
off_fit (double us, double want)
{
  return us < (1.0 - FIT_BAND) * want || us > (1.0 + FIT_BAND) * want;
}

/* Whether no work was done: half the readings of 2^18 dependent steps took
   under a microsecond. A kernel the compiler deleted makes every reading
   tiny, a clock that misreads once makes one, and the least of them cannot
   tell the two apart. */
static int
no_work (const double *us, int n)
{
  int tiny = 0;
  for (int k = 0; k < n; k++)
    tiny += us[k] < 1.0;
  return 2 * tiny >= n;
}

static void
check_no_work (void)
{
  double us[8] = { 0.2, 310, 305, 306, 900, 305, 307, 305 };
  DP_CHECK_MSG (!no_work (us, 8), "one bad reading is not a deleted kernel");
  for (int k = 0; k < 8; k++)
    us[k] = 0.04;
  us[3] = 250; /* preempted once */
  DP_CHECK_MSG (no_work (us, 8), "a deleted kernel is seen past a slow one");
}

/* Fit the kernel to a microsecond on this core; 0 if it measured nothing,
   with the readings on stderr. Fitted again while a longer run disagrees,
   because the processor may change speed under it, and when the least
   reading is one no work can give. */
static int
calibrate (cal_t *cal)
{
  const uint64_t      probe = (uint64_t)1 << 18;
  static const double w[4]  = { 1, 10, 100, 1000 };
  int                 off   = 1;
  double              r[FIT_READS];
  for (int a = 0; a < FIT_TRIES && off; a++)
    {
      kernel_read_us (probe, 40, r);
      const double us = least (r, 40);
      if (no_work (r, 40) || (us < 1.0 && a + 1 == FIT_TRIES))
        {
          fprintf (stderr, "2^18 steps, us a reading:");
          for (int k = 0; k < 40; k++)
            fprintf (stderr, " %.3f", r[k]);
          fputc ('\n', stderr);
          return 0;
        }
      if (us < 1.0)
        continue;
      cal->iters_per_us = (double)probe / us;
      off               = 0;
      for (int k = 0; k < 4; k++)
        {
          const int reads = k < 3 ? FIT_READS : 10;
          kernel_read_us ((uint64_t)llround (w[k] * cal->iters_per_us), reads,
                          r);
          cal->target_us[k]   = w[k];
          cal->achieved_us[k] = least (r, reads);
          off |= w[k] >= FIT_FROM_US && off_fit (cal->achieved_us[k], w[k]);
        }
    }
  return 1;
}

/* ── the structure: what must hold at any speed ─────────────────────────────
 */

enum
{
  ST_RUNS = 50
};

typedef struct
{
  uint64_t    iters;
  uint64_t   *slot;
  atomic_int *calls;
  atomic_int  open, late; /* open: 1 until the run returns */
  dp_mutex_t  mu;         /* guards who and nwho           */
  const void *who[64];
  int         nwho;
} st_ctx_t;

static _Thread_local char tl_tag; /* its address names the thread */

static void
st_body (size_t i, void *arg)
{
  st_ctx_t   *c  = (st_ctx_t *)arg;
  const void *me = &tl_tag;
  int         k  = 0;
  if (!atomic_load (&c->open))
    atomic_fetch_add (&c->late, 1);
  dp_mutex_lock (&c->mu);
  while (k < c->nwho && c->who[k] != me)
    k++;
  if (k == c->nwho && k < 64)
    c->who[c->nwho++] = me;
  dp_mutex_unlock (&c->mu);
  c->slot[i * 8] = kernel ((uint64_t)i + 1u, c->iters);
  atomic_fetch_add (&c->calls[i], 1);
  if (!atomic_load (&c->open))
    atomic_fetch_add (&c->late, 1);
}

typedef struct
{
  const char *what;
  int         threads;
  size_t      n;
  int         runs;
  long        calls_wrong;      /* indices not run exactly once             */
  long        bytes_wrong;      /* results unlike the serial loop's          */
  long        late;             /* bodies seen running after the return      */
  int         workers, allowed; /* most threads in a run; min(n, T)     */
  int         off_caller;       /* runs allowed one thread that used another */
} st_t;

/* ST_RUNS runs of n items; use_pool 0 is dp_parallel_for(). */
static st_t
structure (const char *what, int use_pool, dp_pool_t *pool, int threads,
           size_t n, double iters_per_us)
{
  st_t     r = { 0 };
  st_ctx_t c;
  memset (&c, 0, sizeof c);
  r.what = what, r.threads = threads, r.n = n, r.runs = ST_RUNS;
  r.allowed     = (size_t)threads < n ? threads : (int)n;
  c.iters       = (uint64_t)(2.0 * iters_per_us); /* helpers get items */
  c.slot        = (uint64_t *)calloc (n * 8, sizeof *c.slot);
  c.calls       = (atomic_int *)calloc (n, sizeof *c.calls);
  uint64_t *ref = (uint64_t *)calloc (n, sizeof *ref);
  if (!c.slot || !c.calls || !ref)
    abort ();
  for (size_t i = 0; i < n; i++)
    ref[i] = kernel ((uint64_t)i + 1u, c.iters);
  dp_mutex_init (&c.mu);
  for (int k = 0; k < ST_RUNS; k++)
    {
      for (size_t i = 0; i < n; i++)
        {
          c.slot[i * 8] = ~ref[i];
          atomic_store (&c.calls[i], 0);
        }
      c.nwho = 0;
      atomic_store (&c.open, 1);
      if (use_pool)
        dp_pool_run (pool, n, st_body, &c);
      else
        dp_parallel_for (n, st_body, &c, threads);
      atomic_store (&c.open, 0);
      for (size_t i = 0; i < n; i++)
        {
          r.calls_wrong += atomic_load (&c.calls[i]) != 1;
          r.bytes_wrong += c.slot[i * 8] != ref[i];
        }
      dp_mutex_lock (&c.mu);
      r.workers = c.nwho > r.workers ? c.nwho : r.workers;
      r.off_caller += r.allowed == 1 && (c.nwho != 1 || c.who[0] != &tl_tag);
      dp_mutex_unlock (&c.mu);
    }
  r.late = atomic_load (&c.late);
  dp_mutex_destroy (&c.mu);
  free (ref);
  free (c.slot);
  free (c.calls);
  return r;
}

static int
structure_all (st_t *out, double iters_per_us)
{
  static const size_t ns[] = { 1, 2, 3, 8, 40 };
  static const int    ts[] = { 1, 2, 8 };
  int                 m    = 0;
  for (size_t a = 0; a < sizeof ts / sizeof *ts; a++)
    {
      dp_pool_t *p = dp_pool_create (ts[a]);
      for (size_t b = 0; b < sizeof ns / sizeof *ns; b++)
        {
          out[m++] = structure ("parallel_for", 0, NULL, ts[a], ns[b],
                                iters_per_us);
          out[m++] = structure ("pool", 1, p, dp_pool_threads (p), ns[b],
                                iters_per_us);
        }
      dp_pool_destroy (p);
    }
  for (size_t b = 0; b < sizeof ns / sizeof *ns; b++)
    out[m++] = structure ("null_pool", 1, NULL, 1, ns[b], iters_per_us);
  for (int k = 0; k < m; k++)
    {
      DP_CHECK_MSG (out[k].calls_wrong == 0, "every index runs once");
      DP_CHECK_MSG (out[k].bytes_wrong == 0, "the serial loop's bytes");
      DP_CHECK_MSG (out[k].late == 0, "no body runs after the return");
      DP_CHECK_MSG (out[k].workers <= out[k].allowed,
                    "no more threads than min(n, T)");
      DP_CHECK_MSG (out[k].off_caller == 0,
                    "a run of one worker stays on the caller");
    }
  return m;
}

/* ── the grid ───────────────────────────────────────────────────────────── */

enum
{
  P_SERIAL,
  P_PFOR,
  P_POOL,
  N_PRIM
};
static const char *const prim_name[N_PRIM]
    = { "serial", "parallel_for", "pool" };

enum
{
  MAX_PASSES = 9
};

typedef struct
{
  int         passes; /* times the cells are measured, a new pool each */
  int         ts[8], nts;
  double      ws[8];
  int         nws;
  unsigned    gaps[MAX_GAPS];
  int         ngaps;
  int         min_runs, max_runs;
  double      budget_s;
  int         lives; /* repeats of the lifecycle timings */
  int         tries; /* attempts at a point whose work did not hold */
  const char *mode;
} grid_t;

typedef struct
{
  int      prim, threads, pass;
  size_t   n;
  double   nom_us; /* work an item, as the grid asks                 */
  double   w_us;   /* and as the serial loop took it here            */
  uint64_t iters;  /* kernel steps an item                           */
  int      off;    /* w_us is off the band, asked once: see off_fit  */
  int      held;   /* the work kept to nom_us before and after       */
  unsigned gap_us;
  int      runs;
  double   least_us, median_us, p99_us, ideal_us, overhead_us, speedup;
  double   mean_us, loop_cpu_us, cpu_per_run_us, cpu_over_wall;
  double   tail_us, slept; /* last item to return; share of runs asleep */
  int      unstable, calls_ok;
} cell_t;

/* A cell may say its work held only if the work it reports is in the band. */
static int
held_is_true (const cell_t *x)
{
  return !x->held || !x->off;
}

/* The band at its edge, both sides. The readings are volatile, so the test
   runs here as it does on a cell's and is not worked out by the compiler. */
static void
check_band_edge (void)
{
  static const double nom[] = { 3, 10, 30, 100, 300, 1000 };
  for (size_t k = 0; k < sizeof nom / sizeof *nom; k++)
    {
      volatile double lo = nom[k] * 9 / 10, hi = nom[k] * 11 / 10;
      volatile double want = nom[k];
      DP_CHECK_MSG (!off_fit (lo, want) && !off_fit (hi, want),
                    "work exactly at the band's edge is within it");
      lo = lo * 0.9999, hi = hi * 1.0001;
      DP_CHECK_MSG (off_fit (lo, want) && off_fit (hi, want),
                    "work just past the band's edge is off it");
    }
  cell_t x = { 0 };
  x.held = x.off = 1;
  DP_CHECK_MSG (!held_is_true (&x), "held work that is off the band is seen");
  x.off = 0;
  DP_CHECK_MSG (held_is_true (&x), "held work in the band is accepted");
}

static int
cmp_d (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

static double
pct (const double *s, int n, double q)
{
  int k = (int)ceil (q * (double)n) - 1;
  if (k < 0)
    k = 0;
  if (k >= n)
    k = n - 1;
  return s[k];
}

/* One run of the primitive; returns its wall time in microseconds. */
static double
one_run (int prim, dp_pool_t *pool, int threads, size_t n, rod_ctx_t *c)
{
  c->run++;
  atomic_store (&c->nfirst, 0);
  c->last   = atomic_load (&c->calls) + (unsigned long)n;
  c->end_ns = 0;
  tl_waits  = 0;
  c->t0     = now_ns ();
  if (prim == P_SERIAL)
    for (size_t i = 0; i < n; i++)
      body (i, c);
  else if (prim == P_PFOR)
    dp_parallel_for (n, body, c, threads);
  else
    dp_pool_run (pool, n, body, c);
  const uint64_t t1 = now_ns ();
  const double   us = (double)(t1 - c->t0) / 1e3;
  c->tail_us        = (double)(t1 - c->end_ns) / 1e3;
  c->slept          = tl_waits > 0;
  consume (c, n);
  return us;
}

/* Takes the measuring loop's own processor time off a cell's. */
static void
cpu_settle (cell_t *x, double loop_us)
{
  x->cpu_per_run_us -= loop_us > 0.0 ? loop_us : 0.0;
  if (x->cpu_per_run_us < 0.0)
    x->cpu_per_run_us = 0.0;
  x->cpu_over_wall = x->mean_us > 0.0 ? x->cpu_per_run_us / x->mean_us : 0.0;
}

static double *samples, *tails; /* max_runs of each, reused by every cell */

/* What an item of `iters` steps takes the serial loop of n items now, under
   this arrival: the median of PROBE_RUNS runs, a tenth of a cell at most. */
static double
serial_item_us (rod_ctx_t *c, uint64_t iters, size_t n, unsigned gap)
{
  double us[PROBE_RUNS];
  c->iters = iters;
  c->track = 0;
  for (int k = 0; k < PROBE_RUNS; k++)
    {
      if (gap)
        dp_thread_sleep_us (gap);
      us[k] = one_run (P_SERIAL, NULL, 1, n, c);
    }
  qsort (us, PROBE_RUNS, sizeof *us, cmp_d);
  return pct (us, PROBE_RUNS, 0.5) / (double)n;
}

/* Steps for an item of w us, starting from `iters`: fitted again, in *fit
   (steps a us), while the serial loop takes anything else. Returns how many
   times, and what the item took last in *took. A clock too coarse to time the
   item leaves *took at 0 and the fit as it was: fitting to it would ask for
   endless steps. */
static int
refit (rod_ctx_t *c, double *fit, uint64_t *iters, double w, size_t n,
       unsigned gap, double *took)
{
  int refits = 0;
  while (off_fit (*took = serial_item_us (c, *iters, n, gap), w) && *took > 0.0
         && *iters > 0 && refits < FIT_TRIES)
    {
      *fit   = (double)*iters / *took;
      *iters = (uint64_t)llround (w * *fit);
      refits++;
    }
  return refits;
}

/* w_us: what the serial loop took, or 0 when this cell is that loop. */
static cell_t
run_cell (const grid_t *g, rod_ctx_t *c, int prim, dp_pool_t *pool,
          int threads, size_t n, double nom, uint64_t iters, double w_us,
          unsigned gap)
{
  cell_t r = { 0 };
  r.prim = prim, r.threads = prim == P_SERIAL ? 1 : threads, r.n = n;
  r.nom_us = nom, r.iters = iters, r.gap_us = gap;
  c->iters = iters;
  c->track = 0;
  atomic_store (&c->calls, 0ul);
  (void)one_run (prim, pool, threads, n, c); /* warm */
  atomic_store (&c->calls, 0ul);
  const double cpu0  = cpu_us ();
  double       wall  = 0.0;
  uint64_t     start = now_ns ();
  int          k = 0, slept = 0;
  while (
      k < g->max_runs
      && (k < g->min_runs || (double)(now_ns () - start) / 1e9 < g->budget_s))
    {
      if (gap)
        dp_thread_sleep_us (gap);
      samples[k] = one_run (prim, pool, threads, n, c);
      tails[k]   = c->tail_us;
      slept += c->slept;
      wall += samples[k++];
    }
  const double cpu = cpu_us () - cpu0;
  qsort (samples, (size_t)k, sizeof *samples, cmp_d);
  qsort (tails, (size_t)k, sizeof *tails, cmp_d);
  r.tail_us        = pct (tails, k, 0.5);
  r.slept          = (double)slept / (double)k;
  r.runs           = k;
  r.least_us       = samples[0];
  r.median_us      = pct (samples, k, 0.5);
  r.p99_us         = pct (samples, k, 0.99);
  r.unstable       = r.p99_us > 5.0 * r.median_us;
  const size_t par = prim == P_SERIAL      ? 1
                     : (size_t)threads < n ? (size_t)threads
                                           : n;
  r.w_us     = prim != P_SERIAL ? w_us : iters ? r.median_us / (double)n : 0.0;
  r.ideal_us = (double)n * r.w_us / (double)(par ? par : 1);
  r.overhead_us    = r.median_us - r.ideal_us;
  r.cpu_per_run_us = cpu / (double)k;
  r.mean_us        = wall / (double)k;
  r.calls_ok       = atomic_load (&c->calls) == (unsigned long)k * n;
  return r;
}

/* What one pass had to do to keep the work what it was asked to be. */
typedef struct
{
  int refits; /* times the chain was fitted again                  */
  int reruns; /* times a point was measured again                  */
  int unheld; /* points whose work never kept to what was asked    */
} pass_t;

/* One point of the grid: the serial loop, unless this pass has it at a fit
   that still holds, then both primitives at the same steps an item. fit is
   this arrival's, in steps a us. */
static void
run_point (const grid_t *g, rod_ctx_t *c, dp_pool_t *pool, int pass, int T,
           size_t n, double nom, unsigned gap, double *fit, cell_t *cells,
           int *nc, pass_t *ps)
{
  const int judged = nom >= FIT_FROM_US;
  const int base   = *nc;
  int       had    = -1;
  for (int q = 0; q < base; q++)
    if (cells[q].prim == P_SERIAL && cells[q].pass == pass && cells[q].n == n
        && cells[q].nom_us == nom && cells[q].gap_us == gap)
      had = q;
  for (int a = 1;; a++)
    {
      int      si = a == 1 ? had : -1;
      uint64_t iters
          = si >= 0 ? cells[si].iters : (uint64_t)llround (nom * *fit);
      double took = 0.0;
      *nc         = base;
      if (judged)
        {
          const int k = refit (c, fit, &iters, nom, n, gap, &took);
          ps->refits += k;
          if (k)
            si = -1;
        }
      if (si < 0)
        {
          si        = (*nc)++;
          cell_t *x = &cells[si];
          *x = run_cell (g, c, P_SERIAL, NULL, 1, n, nom, iters, 0.0, gap);
          x->pass    = pass;
          x->speedup = 1.0;
          x->off     = judged && off_fit (x->w_us, nom);
          x->held    = 1;
          /* What a run burned beyond its own wall time is the measuring
             loop: the gap's sleep and the sum. */
          x->loop_cpu_us = x->cpu_per_run_us - x->mean_us;
          cpu_settle (x, x->loop_cpu_us);
        }
      int timed = cells[si].median_us > 0.0;
      for (int p = P_PFOR; p <= P_POOL; p++)
        {
          cell_t *x = &cells[(*nc)++];
          *x = run_cell (g, c, p, pool, T, n, nom, iters, cells[si].w_us, gap);
          x->pass = pass;
          x->off  = cells[si].off; /* its w_us is that loop's */
          timed &= x->median_us > 0.0;
          x->speedup
              = x->median_us > 0.0 ? cells[si].median_us / x->median_us : 0.0;
          cpu_settle (x, cells[si].loop_cpu_us);
        }
      /* Work the clock could not time was not held to anything. */
      const int held
          = (timed || nom <= 0.0)
            && (!judged
                || (took > 0.0 && !cells[si].off
                    && !off_fit (serial_item_us (c, iters, n, gap), nom)));
      for (int q = base; q < *nc; q++)
        cells[q].held = held;
      if (held || a == g->tries)
        {
          ps->unheld += !held;
          return;
        }
      ps->reruns++;
    }
}

/* The least, median and most steps a microsecond the serial loop ran at in
   a pass, at one arrival. Returns the cells behind them. */
static int
pass_rate (const cell_t *cells, int nc, int pass, unsigned gap, double r[3])
{
  double *v = (double *)calloc ((size_t)nc + 1, sizeof *v);
  int     k = 0;
  for (int i = 0; i < nc; i++)
    if (cells[i].prim == P_SERIAL && cells[i].pass == pass
        && cells[i].gap_us == gap && cells[i].nom_us >= FIT_FROM_US
        && cells[i].w_us > 0.0)
      v[k++] = (double)cells[i].iters / cells[i].w_us;
  if (k)
    {
      qsort (v, (size_t)k, sizeof *v, cmp_d);
      r[0] = v[0], r[1] = pct (v, k, 0.5), r[2] = v[k - 1];
    }
  free (v);
  return k;
}

/* A point measured by a clock that stands still ends, flagged: its fit is
   kept, its cells are not held, and nothing is divided by the zero. */
static void
check_stopped_clock (rod_ctx_t *c, double iters_per_us)
{
  const grid_t        g      = { .min_runs = 2, .max_runs = 2, .tries = 2 };
  static const double nom[2] = { 1, 10 }; /* not fitted, and fitted */
  dp_pool_t          *p      = dp_pool_create (2);
  clock_stopped              = 1;
  for (int k = 0; k < 2; k++)
    {
      cell_t x[N_PRIM] = { { 0 } };
      pass_t ps        = { 0 };
      double fit       = iters_per_us;
      int    nc        = 0;
      run_point (&g, c, p, 0, 2, 2, nom[k], 0, &fit, x, &nc, &ps);
      DP_CHECK_MSG (nc == N_PRIM && ps.unheld == 1 && ps.reruns == 1,
                    "a point the clock cannot time is tried and flagged");
      DP_CHECK_MSG (fit == iters_per_us && ps.refits == 0,
                    "a time of zero is never fitted to");
      for (int i = 0; i < nc; i++)
        DP_CHECK_MSG (!x[i].held && x[i].speedup <= 1.0,
                      "an untimed cell is not held and shows no gain");
      double r[3];
      DP_CHECK_MSG (pass_rate (x, nc, 0, 0, r) == 0,
                    "an untimed cell has no rate");
    }
  clock_stopped = 0;
  dp_pool_destroy (p);
}

/* A fit 64 times too large is found and redone. The size is what makes this
   about the refit and not the machine: a core was seen calibrated at 460
   steps a us and running at 1063 a moment later, so a small error could be
   its clock. Whether the work then held is not asked. */
static void
check_refit (rod_ctx_t *c, double iters_per_us)
{
  const grid_t g         = { .min_runs = 2, .max_runs = 2, .tries = 2 };
  dp_pool_t   *p         = dp_pool_create (2);
  cell_t       x[N_PRIM] = { { 0 } };
  pass_t       ps        = { 0 };
  double       fit       = 64.0 * iters_per_us;
  int          nc        = 0;
  run_point (&g, c, p, 0, 2, 2, 10, 0, &fit, x, &nc, &ps);
  DP_CHECK_MSG (ps.refits >= 1 && fit < 16.0 * iters_per_us,
                "a fit 64 times too large is redone");
  dp_pool_destroy (p);
}

/* The two figures a cell reports on the caller's own wake, on runs whose
   answer is known.  Two items on two threads, and the caller's returns
   while a helper is still asleep in its own: the caller finds the run
   unfinished and sleeps, and a stamp taken at any item but the last would
   read a whole nap.  The order is made, not timed.  With equal naps the
   helper ended last only by its later start, and a virtual machine that
   delivers timers and wakes on 1 ms ticks took that away.  One item stays
   on the caller, which never sleeps. */
static void
check_caller_wake (rod_ctx_t *c)
{
  enum
  {
    NAP_US = 5000 /* several ticks, so the caller is back well inside it */
  };
  dp_pool_t *p     = dp_pool_create (2);
  meet_t     m     = { .helper_in = 0 };
  double     least = 1e300;
  int        slept = 0, alone = 0;
  DP_CHECK_MSG (dp_pool_threads (p) == 2, "a pool of two has its helper");
  if (dp_pool_threads (p) != 2)
    {
      dp_pool_destroy (p); /* with no helper the caller would wait forever */
      return;
    }
  dp_mutex_init (&m.mu);
  dp_cond_init (&m.cv);
  tl_caller = 1;
  c->iters = 0, c->track = 0, c->nap_us = NAP_US;
  for (int k = 0; k < 20; k++)
    {
      m.helper_in = 0;
      c->meet     = &m;
      (void)one_run (P_POOL, p, 2, 2, c);
      slept += c->slept;
      least   = c->tail_us < least ? c->tail_us : least;
      c->meet = NULL;
      (void)one_run (P_POOL, p, 2, 1, c);
      alone += c->slept;
    }
  c->nap_us = 0;
  dp_pool_destroy (p);
  dp_cond_destroy (&m.cv);
  dp_mutex_destroy (&m.mu);
  DP_CHECK_MSG (slept > 0, "the caller's sleep is seen");
  DP_CHECK_MSG (least < NAP_US, "the tail starts at the last item");
  DP_CHECK_MSG (alone == 0, "a run on the caller alone never sleeps");
}

/* ── wake latency ───────────────────────────────────────────────────────── */

typedef struct
{
  int      prim, threads;
  unsigned gap_us;
  double   w_us; /* an item's work, as the serial loop took it */
  int      runs, ranks;
  double   lat_least_us[64], lat_median_us[64], lat_p99_us[64];
  double   item_median_us[64];
  int      seen[64]; /* runs in which this rank appeared */
} wake_t;

static wake_t
run_wake (const grid_t *g, double *fit, rod_ctx_t *c, int prim,
          dp_pool_t *pool, int threads, unsigned gap)
{
  wake_t r = { 0 };
  r.prim = prim, r.threads = threads, r.gap_us = gap;
  const int R     = threads < 64 ? threads : 64;
  r.ranks         = R;
  const int runs  = g->min_runs;
  double   *lat   = (double *)calloc ((size_t)(R * runs), sizeof *lat);
  double   *dur   = (double *)calloc ((size_t)(R * runs), sizeof *dur);
  int      *cnt   = (int *)calloc ((size_t)R, sizeof *cnt);
  uint64_t  iters = (uint64_t)llround (100.0 * *fit);
  (void)refit (c, fit, &iters, 100.0, 1, gap, &r.w_us);
  c->iters = iters;
  c->track = 1;
  (void)one_run (prim, pool, threads, (size_t)threads, c); /* warm */
  for (int k = 0; k < runs; k++)
    {
      if (gap)
        dp_thread_sleep_us (gap);
      (void)one_run (prim, pool, threads, (size_t)threads, c);
      int m = atomic_load (&c->nfirst);
      if (m > R)
        m = R;
      /* arrival order: sort this run's first-item times */
      for (int a = 1; a < m; a++)
        for (int b = a; b > 0 && c->first_ns[b] < c->first_ns[b - 1]; b--)
          {
            uint64_t t          = c->first_ns[b];
            c->first_ns[b]      = c->first_ns[b - 1];
            c->first_ns[b - 1]  = t;
            t                   = c->first_dur[b];
            c->first_dur[b]     = c->first_dur[b - 1];
            c->first_dur[b - 1] = t;
          }
      for (int a = 0; a < m; a++)
        {
          lat[a * runs + cnt[a]] = (double)c->first_ns[a] / 1e3;
          dur[a * runs + cnt[a]] = (double)c->first_dur[a] / 1e3;
          cnt[a]++;
        }
    }
  c->track = 0;
  r.runs   = runs;
  for (int a = 0; a < R; a++)
    {
      r.seen[a] = cnt[a];
      if (!cnt[a])
        continue;
      qsort (lat + a * runs, (size_t)cnt[a], sizeof *lat, cmp_d);
      qsort (dur + a * runs, (size_t)cnt[a], sizeof *dur, cmp_d);
      r.lat_least_us[a]   = lat[a * runs];
      r.lat_median_us[a]  = pct (lat + a * runs, cnt[a], 0.5);
      r.lat_p99_us[a]     = pct (lat + a * runs, cnt[a], 0.99);
      r.item_median_us[a] = pct (dur + a * runs, cnt[a], 0.5);
    }
  free (lat);
  free (dur);
  free (cnt);
  return r;
}

/* ── lifecycle ──────────────────────────────────────────────────────────── */

typedef struct
{
  int    threads;
  double create_per_helper_us, destroy_per_helper_us;
  double pfor_per_helper_us; /* dp_parallel_for create-and-join */
  double rss_per_helper_kib; /* -1: not read on this platform */
} life_t;

static life_t
run_life (rod_ctx_t *c, int threads, int reps, double rss_kib_each)
{
  life_t r            = { 0 };
  r.threads           = threads;
  const double h      = threads > 1 ? (double)(threads - 1) : 1.0;
  double       best_c = 1e300, best_d = 1e300, best_f = 1e300;
  c->iters = 0;
  c->track = 0;
  for (int k = 0; k < reps; k++)
    {
      uint64_t   t0 = now_ns ();
      dp_pool_t *p  = dp_pool_create (threads);
      double     cu = (double)(now_ns () - t0) / 1e3;
      dp_pool_run (p, (size_t)threads, body, c); /* every helper started */
      dp_thread_sleep_us (2000);                 /* and parked again    */
      t0 = now_ns ();
      dp_pool_destroy (p);
      double du = (double)(now_ns () - t0) / 1e3;
      t0        = now_ns ();
      dp_parallel_for ((size_t)threads, body, c, threads);
      double fu = (double)(now_ns () - t0) / 1e3;
      best_c    = cu < best_c ? cu : best_c;
      best_d    = du < best_d ? du : best_d;
      best_f    = fu < best_f ? fu : best_f;
    }
  r.create_per_helper_us  = best_c / h;
  r.destroy_per_helper_us = best_d / h;
  r.pfor_per_helper_us    = best_f / h;
  r.rss_per_helper_kib    = rss_kib_each;
  return r;
}

/* ── break-even ─────────────────────────────────────────────────────────── */

typedef struct
{
  int      prim, threads;
  unsigned gap_us;
  double   share_us; /* <0: never within the grid */
  double   below_share_us, below_speedup, at_speedup;
  double   by_pass[MAX_PASSES]; /* each pass's share_us */
} be_t;

/* Over one pass's held cells of (prim, T, gap) with n >= T: the smallest work
   per share at which every cell of that share is at least 1.2x the serial
   loop and every cell of a larger share at least 1.0x. */
static be_t
break_even_pass (const cell_t *cells, int ncells, int prim, int threads,
                 unsigned gap, int pass)
{
  be_t   r = { prim, threads, gap, -1.0, -1.0, 0.0, 0.0, { 0 } };
  double share[64], minsp[64]; /* by the grid's work, then */
  double took[64];             /* the most it took          */
  int    ns = 0;
  for (int i = 0; i < ncells; i++)
    {
      const cell_t *x = &cells[i];
      if (x->prim != prim || x->threads != threads || x->gap_us != gap
          || x->pass != pass || x->n < (size_t)threads || !x->held)
        continue;
      const double per
          = (double)((x->n + (size_t)threads - 1) / (size_t)threads);
      const double s = x->nom_us * per;
      int          j = 0;
      while (j < ns && share[j] != s)
        j++;
      if (j == ns && ns < 64)
        share[ns] = s, minsp[ns] = x->speedup, took[ns] = x->w_us * per, ns++;
      else if (j < ns)
        {
          minsp[j] = x->speedup < minsp[j] ? x->speedup : minsp[j];
          took[j]  = x->w_us * per > took[j] ? x->w_us * per : took[j];
        }
    }
  /* ascending by share */
  for (int a = 1; a < ns; a++)
    for (int b = a; b > 0 && share[b] < share[b - 1]; b--)
      {
        double t = share[b];
        share[b] = share[b - 1], share[b - 1] = t;
        t = minsp[b], minsp[b] = minsp[b - 1], minsp[b - 1] = t;
        t = took[b], took[b] = took[b - 1], took[b - 1] = t;
      }
  for (int a = 0; a < ns; a++)
    {
      if (minsp[a] < 1.2)
        continue;
      int holds = 1;
      for (int b = a + 1; b < ns; b++)
        holds &= minsp[b] >= 1.0;
      if (!holds)
        continue;
      r.share_us   = took[a];
      r.at_speedup = minsp[a];
      if (a > 0)
        r.below_share_us = took[a - 1], r.below_speedup = minsp[a - 1];
      break;
    }
  return r;
}

/* A cell that never settled says nothing about a split: three shares that pay
   from 10 us on, and the one that contradicts them not held. */
static void
check_break_even (void)
{
  static const double nom[3] = { 1, 10, 100 }, sp[3] = { 0.5, 1.5, 0.5 };
  cell_t              c[3] = { { 0 } };
  for (int i = 0; i < 3; i++)
    {
      c[i].prim = P_POOL, c[i].threads = 2, c[i].n = 2;
      c[i].nom_us = c[i].w_us = nom[i], c[i].speedup = sp[i];
      c[i].held = i < 2;
    }
  DP_CHECK_MSG (break_even_pass (c, 3, P_POOL, 2, 0, 0).share_us == 10.0,
                "a break-even leaves out a cell that never settled");
  c[2].held = 1;
  DP_CHECK_MSG (break_even_pass (c, 3, P_POOL, 2, 0, 0).share_us < 0.0,
                "a break-even counts every cell that held");
}

/* The pass that needs the most work per share, with every pass's answer:
   a split sized by it paid in all of them. "Never" is the most of all. */
static be_t
break_even (const cell_t *cells, int ncells, int prim, int threads,
            unsigned gap, int passes)
{
  be_t   worst = break_even_pass (cells, ncells, prim, threads, gap, 0);
  double by[MAX_PASSES];
  by[0] = worst.share_us;
  for (int q = 1; q < passes; q++)
    {
      const be_t b = break_even_pass (cells, ncells, prim, threads, gap, q);
      by[q]        = b.share_us;
      if (worst.share_us >= 0
          && (b.share_us < 0 || b.share_us > worst.share_us
              || (b.share_us == worst.share_us
                  && b.at_speedup < worst.at_speedup)))
        worst = b;
    }
  memcpy (worst.by_pass, by, (size_t)passes * sizeof *by);
  return worst;
}

/* ── output ─────────────────────────────────────────────────────────────── */

static int
is_unstable (const cell_t *x)
{
  return x->unstable;
}

static int
is_unheld (const cell_t *x)
{
  return !x->held;
}

/* Where the flagged cells are: how many of each (primitive, T, arrival), and
   the largest work per item among them. */
static void
print_flagged (FILE *txt, const cell_t *cells, int nc, const grid_t *g,
               int (*flagged) (const cell_t *), const char *what)
{
  int    all  = 0;
  double most = 0.0;
  for (int i = 0; i < nc; i++)
    if (flagged (&cells[i]))
      {
        all++;
        most = cells[i].nom_us > most ? cells[i].nom_us : most;
      }
  fprintf (txt, "\n%s: %d of %d", what, all, nc);
  if (all)
    fprintf (txt, ", all with at most %g us an item", most);
  fprintf (txt, "\n");
  for (int p = P_SERIAL; p <= P_POOL; p++)
    for (int ti = -1; ti < g->nts; ti++)
      for (int gi = 0; gi < g->ngaps; gi++)
        {
          const int threads = ti < 0 ? 1 : g->ts[ti];
          int       bad = 0, of = 0;
          for (int i = 0; i < nc; i++)
            if (cells[i].prim == p && cells[i].threads == threads
                && cells[i].gap_us == g->gaps[gi])
              of++, bad += flagged (&cells[i]) != 0;
          if (bad)
            fprintf (txt, "  %-12s T=%-3d gap %5u us: %d of %d\n",
                     prim_name[p], threads, g->gaps[gi], bad, of);
        }
}

static void
write_json (FILE *f, const char *commit, const host_t *h, const grid_t *g,
            const cal_t *cal, const pass_t *ps, const st_t *st, int nst,
            const cell_t *cells, int ncells, const wake_t *wk, int nwk,
            const life_t *lf, int nlf, const be_t *be, int nbe, double wall_s)
{
  fprintf (f,
           "{\n  \"schema\": 3,\n  \"host\": {\"cpu_model\": \"%s\", "
           "\"logical_cores\": %d, "
           "\"online\": \"%s\", \"governor\": \"%s\", "
           "\"idle_states\": \"%s\", \"wsl2\": %s, "
           "\"calibration_cpu\": %d, \"compiler\": \"%s\"},\n",
           h->cpu_model, h->cores, h->online, h->governor, h->idle,
           h->wsl2 ? "true" : "false", h->cal_cpu, h->compiler);
  fprintf (f,
           "  \"build\": {\"commit\": \"%s\", \"mode\": \"%s\", "
           "\"wall_s\": %.1f, \"passes\": %d, \"min_runs\": %d, "
           "\"max_runs\": %d, \"budget_s\": %.3f},\n",
           commit, g->mode, wall_s, g->passes, g->min_runs, g->max_runs,
           g->budget_s);
  fprintf (f, "  \"calibration\": {\"iters_per_us\": %.3f, \"points\": [",
           cal->iters_per_us);
  for (int k = 0; k < 4; k++)
    fprintf (f, "%s{\"target_us\": %.0f, \"achieved_us\": %.3f}",
             k ? ", " : "", cal->target_us[k], cal->achieved_us[k]);
  fprintf (f, "]},\n  \"passes\": [\n");
  for (int q = 0; q < g->passes; q++)
    {
      fprintf (f,
               "    {\"pass\": %d, \"refits\": %d, \"reruns\": %d, "
               "\"unheld\": %d, \"rates\": [",
               q, ps[q].refits, ps[q].reruns, ps[q].unheld);
      int first = 1;
      for (int gi = 0; gi < g->ngaps; gi++)
        {
          double r[3];
          if (!pass_rate (cells, ncells, q, g->gaps[gi], r))
            continue;
          fprintf (f,
                   "%s{\"gap_us\": %u, \"steps_per_us_least\": %.1f, "
                   "\"steps_per_us_median\": %.1f, "
                   "\"steps_per_us_most\": %.1f}",
                   first ? "" : ", ", g->gaps[gi], r[0], r[1], r[2]);
          first = 0;
        }
      fprintf (f, "]}%s\n", q + 1 < g->passes ? "," : "");
    }
  fprintf (f, "  ],\n  \"structure\": [\n");
  for (int i = 0; i < nst; i++)
    fprintf (f,
             "    {\"primitive\": \"%s\", \"threads\": %d, \"n\": %zu, "
             "\"runs\": %d, \"calls_wrong\": %ld, \"bytes_wrong\": %ld, "
             "\"late\": %ld, \"workers_max\": %d, "
             "\"workers_allowed\": %d, \"off_caller\": %d}%s\n",
             st[i].what, st[i].threads, st[i].n, st[i].runs, st[i].calls_wrong,
             st[i].bytes_wrong, st[i].late, st[i].workers, st[i].allowed,
             st[i].off_caller, i + 1 < nst ? "," : "");
  fprintf (f, "  ],\n  \"cells\": [\n");
  for (int i = 0; i < ncells; i++)
    {
      const cell_t *x = &cells[i];
      fprintf (f,
               "    {\"primitive\": \"%s\", \"pass\": %d, "
               "\"threads\": %d, \"n\": %zu, "
               "\"work_us\": %.4g, \"work_nominal_us\": %g, "
               "\"steps\": %llu, \"held\": %s, "
               "\"gap_us\": %u, \"runs\": %d, "
               "\"least_us\": %.3f, \"median_us\": %.3f, "
               "\"mean_us\": %.3f, \"p99_us\": %.3f, "
               "\"ideal_us\": %.3f, \"overhead_us\": %.3f, "
               "\"speedup\": %.4f, \"cpu_per_run_us\": %.3f, "
               "\"cpu_over_wall\": %.4f, \"tail_us\": %.3f, "
               "\"caller_slept\": %.4f, \"unstable\": %s, "
               "\"calls_ok\": %s}%s\n",
               prim_name[x->prim], x->pass, x->threads, x->n, x->w_us,
               x->nom_us, (unsigned long long)x->iters,
               x->held ? "true" : "false", x->gap_us, x->runs, x->least_us,
               x->median_us, x->mean_us, x->p99_us, x->ideal_us,
               x->overhead_us, x->speedup, x->cpu_per_run_us, x->cpu_over_wall,
               x->tail_us, x->slept, x->unstable ? "true" : "false",
               x->calls_ok ? "true" : "false", i + 1 < ncells ? "," : "");
    }
  fprintf (f, "  ],\n  \"wake\": [\n");
  for (int i = 0; i < nwk; i++)
    {
      const wake_t *w = &wk[i];
      fprintf (f,
               "    {\"primitive\": \"%s\", \"threads\": %d, \"gap_us\": %u, "
               "\"work_us\": %.4g, \"work_nominal_us\": 100, "
               "\"runs\": %d, \"ranks\": [",
               prim_name[w->prim], w->threads, w->gap_us, w->w_us, w->runs);
      int first = 1;
      for (int a = 0; a < w->ranks; a++)
        {
          if (!w->seen[a])
            continue;
          fprintf (f,
                   "%s{\"rank\": %d, \"seen_runs\": %d, "
                   "\"latency_least_us\": %.3f, "
                   "\"latency_median_us\": %.3f, \"latency_p99_us\": %.3f, "
                   "\"first_item_median_us\": %.3f}",
                   first ? "" : ", ", a, w->seen[a], w->lat_least_us[a],
                   w->lat_median_us[a], w->lat_p99_us[a],
                   w->item_median_us[a]);
          first = 0;
        }
      fprintf (f, "]}%s\n", i + 1 < nwk ? "," : "");
    }
  fprintf (f, "  ],\n  \"lifecycle\": [\n");
  for (int i = 0; i < nlf; i++)
    {
      fprintf (f,
               "    {\"threads\": %d, \"pool_create_per_helper_us\": %.3f, "
               "\"pool_destroy_per_helper_us\": %.3f, "
               "\"parallel_for_per_helper_us\": %.3f, "
               "\"rss_per_helper_kib\": ",
               lf[i].threads, lf[i].create_per_helper_us,
               lf[i].destroy_per_helper_us, lf[i].pfor_per_helper_us);
      if (lf[i].rss_per_helper_kib < 0)
        fprintf (f, "null");
      else
        fprintf (f, "%.1f", lf[i].rss_per_helper_kib);
      fprintf (f, "}%s\n", i + 1 < nlf ? "," : "");
    }
  fprintf (f, "  ],\n  \"break_even\": [\n");
  for (int i = 0; i < nbe; i++)
    {
      const be_t *b = &be[i];
      fprintf (f,
               "    {\"primitive\": \"%s\", \"threads\": %d, \"gap_us\": %u, "
               "\"share_us\": ",
               prim_name[b->prim], b->threads, b->gap_us);
      if (b->share_us < 0)
        fprintf (f, "null");
      else
        fprintf (f, "%.4g", b->share_us);
      fprintf (f,
               ", \"speedup_at\": %.4f, \"below_share_us\": ", b->at_speedup);
      if (b->below_share_us < 0)
        fprintf (f, "null");
      else
        fprintf (f, "%.4g", b->below_share_us);
      fprintf (f, ", \"speedup_below\": %.4f, \"share_us_by_pass\": [",
               b->below_speedup);
      for (int q = 0; q < g->passes; q++)
        if (b->by_pass[q] < 0)
          fprintf (f, "%snull", q ? ", " : "");
        else
          fprintf (f, "%s%.4g", q ? ", " : "", b->by_pass[q]);
      fprintf (f, "]}%s\n", i + 1 < nbe ? "," : "");
    }
  fprintf (f, "  ]\n}\n");
}

/* The CSV blocks of `--check --emit`, harness_blocks()'s protocol. */
static void
write_blocks (const cal_t *cal, const st_t *st, int nst, const cell_t *cells,
              int ncells)
{
  printf ("# calibration\ntarget_us,achieved_us\n");
  for (int k = 0; k < 4; k++)
    printf ("%g,%.4f\n", cal->target_us[k], cal->achieved_us[k]);
  printf ("# structure\nprimitive,threads,n,runs,calls_wrong,bytes_wrong,"
          "late,workers_max,workers_allowed,off_caller\n");
  for (int i = 0; i < nst; i++)
    printf ("%s,%d,%zu,%d,%ld,%ld,%ld,%d,%d,%d\n", st[i].what, st[i].threads,
            st[i].n, st[i].runs, st[i].calls_wrong, st[i].bytes_wrong,
            st[i].late, st[i].workers, st[i].allowed, st[i].off_caller);
  printf ("# "
          "cells\nprimitive,threads,n,work_us,work_nominal_us,held,gap_us,"
          "runs,least_us,"
          "median_us,p99_us,speedup,tail_us,caller_slept,calls_ok\n");
  for (int i = 0; i < ncells; i++)
    printf ("%s,%d,%zu,%.4g,%g,%d,%u,%d,%.3f,%.3f,%.3f,%.4f,%.3f,%.4f,%d\n",
            prim_name[cells[i].prim], cells[i].threads, cells[i].n,
            cells[i].w_us, cells[i].nom_us, cells[i].held, cells[i].gap_us,
            cells[i].runs, cells[i].least_us, cells[i].median_us,
            cells[i].p99_us, cells[i].speedup, cells[i].tail_us,
            cells[i].slept, cells[i].calls_ok);
}

/* ── the rod's driver ───────────────────────────────────────────────────── */

static void
add_t (grid_t *g, int t)
{
  if (t < 2)
    return;
  for (int k = 0; k < g->nts; k++)
    if (g->ts[k] == t)
      return;
  g->ts[g->nts++] = t;
}

static void
grid_of (grid_t *g, const char *mode, int cores)
{
  static const double   w_full[]  = { 0, 1, 3, 10, 30, 100, 300, 1000 };
  static const double   w_mid[]   = { 0, 3, 10, 30, 100, 300 };
  static const double   w_check[] = { 0, 10 };
  static const unsigned g_full[]  = { 0, 100, 1000, 10000 };
  static const unsigned g_short[] = { 0, 1000 };
  const double         *w         = w_mid;
  const unsigned       *gp        = g_short;
  memset (g, 0, sizeof *g);
  g->mode   = mode;
  g->passes = 1;
  g->nws = 6, g->ngaps = 2;
  g->min_runs = 40, g->max_runs = 400, g->budget_s = 0.05, g->lives = 10;
  g->tries = 5;
  add_t (g, 2);
  if (strcmp (mode, "check") == 0)
    {
      add_t (g, 4);
      w = w_check, g->nws = 2;
      g->min_runs = g->max_runs = 10, g->budget_s = 0.0, g->lives = 2;
      /* Ten short runs often straddle a change of clock, and cost little. */
      g->tries = 20;
    }
  else
    {
      if (strcmp (mode, "full") == 0)
        {
          add_t (g, 4), add_t (g, 8);
          w = w_full, g->nws = 8, gp = g_full, g->ngaps = 4;
          g->min_runs = 100, g->max_runs = 1000, g->budget_s = 0.25;
          g->lives = 20, g->passes = 3;
        }
      add_t (g, cores / 2), add_t (g, cores);
    }
  memcpy (g->ws, w, (size_t)g->nws * sizeof *w);
  memcpy (g->gaps, gp, (size_t)g->ngaps * sizeof *gp);
}

static int
rod (const char *mode, int emit, const char *commit, int passes)
{
  /* With --emit stdout is the data, so the table goes to stderr. */
  FILE  *txt = emit ? stderr : stdout;
  host_t h;
  grid_t g;
  host_read (&h);
  grid_of (&g, mode, h.cores);
  if (passes)
    g.passes = passes;
  const int full = strcmp (mode, "full") == 0;

  full_speed ();

  /* Before anything else runs a thread (rss_per_helper). */
  double rss[8];
  for (int k = 0; k < g.nts; k++)
    rss[k] = rss_per_helper (g.ts[k]);

  cal_t cal;
  if (!calibrate (&cal))
    {
      fprintf (stderr, "dp_parallel_rod: the work measured nothing: the "
                       "compiler deleted it, or the clock misread it in "
                       "every try\n");
      return 1;
    }
  /* Wide, because a shared runner is noisy and the least of many is not:
     it is there to refuse a kernel that does not do its work. */
  for (int k = 1; k < 4; k++)
    DP_CHECK_MSG (cal.achieved_us[k] > 0.5 * cal.target_us[k]
                      && cal.achieved_us[k] < 2.0 * cal.target_us[k],
                  "the calibrated work takes the time it was fitted to");
  check_break_even ();
  check_band_edge ();
  check_no_work ();
  st_t      st[40];
  const int nst  = structure_all (st, cal.iters_per_us);
  int       tmax = 1;
  for (int k = 0; k < g.nts; k++)
    tmax = g.ts[k] > tmax ? g.ts[k] : tmax;
  const size_t nmax = (size_t)tmax * 4;
  rod_ctx_t    c;
  memset (&c, 0, sizeof c);
  c.slot      = (uint64_t *)calloc (nmax * 8, sizeof *c.slot);
  c.cap       = tmax + 1;
  c.first_ns  = (uint64_t *)calloc ((size_t)c.cap, sizeof *c.first_ns);
  c.first_dur = (uint64_t *)calloc ((size_t)c.cap, sizeof *c.first_dur);
  samples     = (double *)calloc ((size_t)g.max_runs, sizeof *samples);
  tails       = (double *)calloc ((size_t)g.max_runs, sizeof *tails);
  check_caller_wake (&c);
  check_stopped_clock (&c, cal.iters_per_us);
  check_refit (&c, cal.iters_per_us);
  const int ncap = (N_PRIM * g.nts * 6 * g.nws * g.ngaps + 64) * g.passes;
  pass_t    ps[MAX_PASSES] = { { 0 } };
  double    fit[MAX_GAPS]; /* steps a us, by arrival: idling slows a clock */
  for (int gi = 0; gi < MAX_GAPS; gi++)
    fit[gi] = cal.iters_per_us;
  cell_t *cells = (cell_t *)calloc ((size_t)ncap, sizeof *cells);
  int     nc    = 0;

  fprintf (txt, "=== dp_parallel rod (%s) ===\n", mode);
  fprintf (txt, "cpu      %s\ncores    %d logical, online %s\n", h.cpu_model,
           h.cores, h.online[0] ? h.online : "?");
  fprintf (txt,
           "governor %s\nidle     %s\nwsl2     %s\ncompiler %s\n"
           "commit   %s\n",
           h.governor[0] ? h.governor : "?", h.idle[0] ? h.idle : "?",
           h.wsl2 ? "YES" : "no", h.compiler, commit);
  fprintf (txt, "calib.   %.1f steps/us on cpu %d;", cal.iters_per_us,
           h.cal_cpu);
  for (int k = 0; k < 4; k++)
    fprintf (txt, " %g us -> %.2f", cal.target_us[k], cal.achieved_us[k]);
  fprintf (txt, "\nstructure %d configurations x %d runs: %s\n\n", nst,
           ST_RUNS, dp_test_fails_ ? "FAILED" : "ok");

  const uint64_t t_start = now_ns ();
  /* Pass by pass over the whole grid, so a cell's repeats lie minutes
     apart and each has a pool of its own. */
  for (int q_gi = 0; q_gi < g.passes * g.ngaps; q_gi++)
    for (int ti = 0; ti < g.nts; ti++)
      {
        const int  pass = q_gi / g.ngaps, gi = q_gi % g.ngaps;
        const int  T     = g.ts[ti];
        dp_pool_t *pool  = dp_pool_create (T);
        size_t     ns[6] = { 1, 2, 4, 8, (size_t)T, (size_t)T * 4 };
        if (!full)
          ns[0] = ns[2] = ns[3] = 0; /* 2, T and 4T */
        for (int ni = 0; ni < 6; ni++)
          {
            const size_t n   = ns[ni];
            int          dup = n == 0;
            for (int q = 0; q < ni && !dup; q++)
              dup = ns[q] == n;
            if (dup)
              continue;
            for (int wi = 0; wi < g.nws; wi++)
              run_point (&g, &c, pool, pass, T, n, g.ws[wi], g.gaps[gi],
                         &fit[gi], cells, &nc, &ps[pass]);
          }
        dp_pool_destroy (pool);
      }
  fprintf (txt,
           "the work's rate, steps/us (least median most), by idle gap\n");
  for (int q = 0; q < g.passes; q++)
    {
      fprintf (txt, "  pass %d: %d refits, %d points again, %d never held;", q,
               ps[q].refits, ps[q].reruns, ps[q].unheld);
      for (int gi = 0; gi < g.ngaps; gi++)
        {
          double r[3];
          if (pass_rate (cells, nc, q, g.gaps[gi], r))
            fprintf (txt, "  %u us: %.0f %.0f %.0f", g.gaps[gi], r[0], r[1],
                     r[2]);
        }
      fprintf (txt, "\n");
    }
  fprintf (txt, "\nW_us: an item's work as the serial loop took it; nom_us: "
                "as the grid asked\n");
  fprintf (txt,
           "tail: the last item finished to the return; slept: share of runs "
           "in which the\ncaller went to sleep (pool only)\n"
           "%-12s %4s %4s %4s %7s %6s %6s %5s %10s %10s %10s %9s %7s %8s %8s "
           "%5s %s\n",
           "primitive", "pass", "T", "n", "W_us", "nom_us", "gap_us", "runs",
           "least_us", "median_us", "p99_us", "ovhd_us", "speedup", "cpu/wall",
           "tail_us", "slept", "flags");
  for (int i = 0; i < nc; i++)
    {
      const cell_t *x = &cells[i];
      DP_CHECK_MSG (x->calls_ok, "a timed cell ran every item");
      DP_CHECK_MSG (held_is_true (x),
                    "a cell that says its work held is within the band");
      /* No change of speed makes work ten times quicker; deleting it does.
         A clock too coarse to time the cell reads zero and says neither. */
      DP_CHECK_MSG (x->nom_us < FIT_FROM_US || x->median_us <= 0.0
                        || x->w_us > x->nom_us / 10,
                    "a timed cell did its work");
      fprintf (
          txt,
          "%-12s %4d %4d %4zu %7.4g %6g %6u %5d %10.2f %10.2f %10.2f %9.2f "
          "%7.2f %8.2f ",
          prim_name[x->prim], x->pass, x->threads, x->n, x->w_us, x->nom_us,
          x->gap_us, x->runs, x->least_us, x->median_us, x->p99_us,
          x->overhead_us, x->speedup, x->cpu_over_wall);
      if (x->prim == P_POOL)
        fprintf (txt, "%8.2f %5.2f ", x->tail_us, x->slept);
      else
        fprintf (txt, "%8s %5s ", "-", "-");
      fprintf (txt, "%s%s%s\n", x->unstable ? "UNSTABLE " : "",
               x->held ? "" : "UNHELD ", x->calls_ok ? "" : "CALLS-MISSING");
    }

  /* wake latency: n = T, W = 100 us, hot and the longest gap */
  wake_t wk[32];
  int    nw = 0;
  fprintf (txt, "\nwake latency (n = T, W = 100 us): call to each thread's "
                "first item, by arrival rank\n");
  for (int ti = 0; ti < g.nts; ti++)
    {
      const int      T     = g.ts[ti];
      dp_pool_t     *pool  = dp_pool_create (T);
      const unsigned gp[2] = { 0, g.gaps[g.ngaps - 1] };
      for (int gi = 0; gi < 2; gi++)
        for (int p = P_PFOR; p <= P_POOL && nw < 32; p++)
          {
            wk[nw] = run_wake (&g, &fit[gi ? g.ngaps - 1 : 0], &c, p, pool, T,
                               gp[gi]);
            const wake_t *w = &wk[nw++];
            fprintf (txt, "  %-12s T=%-3d gap %5u us:", prim_name[p], T,
                     gp[gi]);
            for (int a = 0; a < w->ranks; a++)
              if (w->seen[a])
                fprintf (txt, " r%d %.1f/%.1f/%.1f (item %.1f, %d runs)", a,
                         w->lat_least_us[a], w->lat_median_us[a],
                         w->lat_p99_us[a], w->item_median_us[a], w->seen[a]);
            fprintf (txt, "%s\n", w->w_us > 0.0 ? "" : " UNTIMED");
          }
      dp_pool_destroy (pool);
    }

  /* lifecycle */
  life_t lf[8];
  int    nl = 0;
  fprintf (txt, "\nlifecycle, per helper (least of %d)\n", g.lives);
  for (int ti = 0; ti < g.nts; ti++)
    {
      lf[nl] = run_life (&c, g.ts[ti], g.lives, rss[ti]);
      fprintf (txt,
               "  T=%-3d pool create %.1f us, destroy %.1f us, "
               "parallel_for create+join %.1f us, rss ",
               lf[nl].threads, lf[nl].create_per_helper_us,
               lf[nl].destroy_per_helper_us, lf[nl].pfor_per_helper_us);
      if (lf[nl].rss_per_helper_kib < 0)
        fprintf (txt, "not read here\n");
      else
        fprintf (txt, "%.1f KiB\n", lf[nl].rss_per_helper_kib);
      nl++;
    }

  print_flagged (txt, cells, nc, &g, is_unstable,
                 "unstable cells (p99 > 5x median)");
  print_flagged (txt, cells, nc, &g, is_unheld,
                 "cells whose work never settled, in no break-even");

  /* break-even */
  be_t be[64];
  int  nb = 0;
  fprintf (txt,
           "\nbreak-even work per share, between two steps of the grid: the "
           "upper is the\nfirst >= 1.2x serial with none above it under "
           "1.0x. %d pass%s in one process%s\n",
           g.passes, g.passes > 1 ? "es" : "",
           g.passes > 1 ? ", a new pool\neach; the pass that needs the most, "
                          "then every pass's upper step"
                        : ": a repeat can differ");
  for (int p = P_PFOR; p <= P_POOL; p++)
    for (int ti = 0; ti < g.nts; ti++)
      for (int gi = 0; gi < g.ngaps && nb < 64; gi++)
        {
          be[nb] = break_even (cells, nc, p, g.ts[ti], g.gaps[gi], g.passes);
          const be_t *b = &be[nb++];
          fprintf (txt, "  %-12s T=%-3d gap %5u us: ", prim_name[p],
                   b->threads, b->gap_us);
          if (b->share_us < 0)
            fprintf (txt, "never within the grid");
          else if (b->below_share_us < 0)
            fprintf (txt, "at most %.4g us (%.2fx)", b->share_us,
                     b->at_speedup);
          else
            fprintf (txt, "%.4g to %.4g us (%.2fx, %.2fx)", b->below_share_us,
                     b->share_us, b->below_speedup, b->at_speedup);
          for (int q = 0; g.passes > 1 && q < g.passes; q++)
            if (b->by_pass[q] < 0)
              fprintf (txt, "%s never", q ? "," : " ;");
            else
              fprintf (txt, "%s %.4g", q ? "," : " ;", b->by_pass[q]);
          fprintf (txt, "\n");
        }

  const double wall_s = (double)(now_ns () - t_start) / 1e9;
  fprintf (txt, "\nwall %.1f s\n", wall_s);
  if (emit && strcmp (mode, "check") == 0)
    write_blocks (&cal, st, nst, cells, nc);
  else if (emit)
    write_json (stdout, commit, &h, &g, &cal, ps, st, nst, cells, nc, wk, nw,
                lf, nl, be, nb, wall_s);
  free (cells);
  free (samples);
  free (tails);
  free (c.slot);
  free (c.first_ns);
  free (c.first_dur);
  return 0;
}

int
main (int argc, char **argv)
{
  const char *mode = "default", *commit = "unknown";
  int         emit = 0, passes = 0;
  for (int k = 1; k < argc; k++)
    if (strcmp (argv[k], "--full") == 0)
      mode = "full";
    else if (strcmp (argv[k], "--check") == 0)
      mode = "check";
    else if (strcmp (argv[k], "--emit") == 0)
      emit = 1;
    else if (strcmp (argv[k], "--commit") == 0 && k + 1 < argc)
      commit = argv[++k];
    else if (strcmp (argv[k], "--passes") == 0 && k + 1 < argc
             && (passes = atoi (argv[k + 1])) >= 1 && passes <= MAX_PASSES)
      k++;
    else
      {
        fprintf (stderr,
                 "usage: %s [--full | --check] [--passes 1..%d] [--emit] "
                 "[--commit HASH]\n",
                 argv[0], MAX_PASSES);
        return 2;
      }
  if (rod (mode, emit, commit, passes))
    return 1;
  if (emit)
    DP_TEST_EMIT_END ("dp_parallel_rod");
  DP_TEST_END ("dp_parallel_rod");
}

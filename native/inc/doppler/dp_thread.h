/**
 * @file dp_thread.h
 * @brief The threading primitives doppler uses, with one platform split.
 *
 * A mutex, a condition variable, a joinable thread, a processor count, a
 * yield and a coarse sleep, plus the one-time build of dp_once.h. The
 * library's threaded code uses these and no platform call of its own:
 * dp_parallel.h (the parallel-for and the pool), the telemetry capture's
 * writer thread and the NATS stream.
 *
 * Why a shim rather than `#ifdef` at each call site: scattering a platform
 * conditional through a working producer/consumer is how a deadlock gets
 * introduced by a port that "only changed includes". One home, both
 * platforms, and the call sites stay readable.
 *
 * The Windows side calls Win32 directly, deliberately not `pthreads-win32`:
 *
 * | pthread                  | Win32                                  |
 * |--------------------------|----------------------------------------|
 * | `pthread_mutex_t`        | `SRWLOCK` (one pointer, nothing to     |
 * |                          | free, and doppler never needs the      |
 * |                          | recursion of a `CRITICAL_SECTION`)     |
 * | `pthread_cond_t`         | `CONDITION_VARIABLE`                   |
 * | `pthread_cond_wait`      | `SleepConditionVariableSRW`            |
 * | `pthread_cond_timedwait`; macOS | the same, with a timeout        |
 * | `pthread_cond_timedwait_relative_np` |                            |
 * | `pthread_create`/`join`  | `_beginthreadex` / `WaitForSingleObject` |
 * | `sched_getaffinity` (Linux),    | `GetActiveProcessorCount`       |
 * | else `sysconf(_SC_NPROCESSORS_ONLN)` |                            |
 * | `pthread_once`           | `InitOnceExecuteOnce`, both behind     |
 * |                          | dp_once() (dp_once.h, included here)   |
 *
 * A one-time build has its own header and its own dp_once.c because the
 * tables it guards live in components that start no thread (AWGN, LO,
 * CCSDS): they include dp_once.h alone, and `<windows.h>` stays inside
 * dp_once.c (doppler#2328).
 *
 * `_beginthreadex` rather than `CreateThread`: a thread that touches the CRT
 * (these do -- malloc, and the capture writer does file I/O) needs the CRT's
 * per-thread state initialised, and `CreateThread` does not do it.
 *
 * Neither `SRWLOCK` nor `CONDITION_VARIABLE` has a destructor, so the destroy
 * calls are no-ops on Windows rather than absent -- the call sites keep their
 * symmetry and a reader is not left wondering which platform leaked.
 */
#ifndef DP_THREAD_H
#define DP_THREAD_H

#include "doppler/dp_once.h"

#ifdef _WIN32

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
/* windows.h otherwise defines macros named min and max, and a C++ caller's
   std::min and std::max no longer compile. */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <process.h>
#include <windows.h>

/** @brief A non-recursive mutex (an SRWLOCK on Windows). */
typedef SRWLOCK            dp_mutex_t;
/** @brief A condition variable, waited on with a dp_mutex_t held. */
typedef CONDITION_VARIABLE dp_cond_t;
/** @brief A joinable thread handle (from _beginthreadex on Windows). */
typedef HANDLE             dp_thread_t;

/** @brief Declares a thread entry point portably.
    `arg` is a declarator name, so it cannot be parenthesised.
    NOLINTNEXTLINE(bugprone-macro-parentheses) */
#define DP_THREAD_FN(name, arg) static unsigned __stdcall name (void *arg)
/** @brief Returns from a #DP_THREAD_FN body. */
#define DP_THREAD_RETURN return 0

/** @brief Initializes @p m, unlocked.
 *  @param m  Storage for the mutex. */
static inline void
dp_mutex_init (dp_mutex_t *m)
{
  InitializeSRWLock (m);
}
/** @brief Releases @p m (a no-op on Windows). @p m must be unlocked.
 *  @param m  Mutex from dp_mutex_init(). */
static inline void
dp_mutex_destroy (dp_mutex_t *m)
{
  (void)m; /* an SRWLOCK owns nothing to release */
}
/** @brief Locks @p m, blocking until it is free. Not recursive: locking
 *  a mutex this thread already holds deadlocks or is undefined.
 *  @param m  Mutex from dp_mutex_init(). */
static inline void
dp_mutex_lock (dp_mutex_t *m)
{
  AcquireSRWLockExclusive (m);
}
/** @brief Unlocks @p m, which this thread must hold.
 *  @param m  Mutex from dp_mutex_init(). */
static inline void
dp_mutex_unlock (dp_mutex_t *m)
{
  ReleaseSRWLockExclusive (m);
}

/** @brief Initializes @p c with no waiters.
 *  @param c  Storage for the condition variable. */
static inline void
dp_cond_init (dp_cond_t *c)
{
  InitializeConditionVariable (c);
}
/** @brief Releases @p c (a no-op on Windows); no thread may be waiting.
 *  @param c  Condition variable from dp_cond_init(). */
static inline void
dp_cond_destroy (dp_cond_t *c)
{
  (void)c; /* likewise */
}
/** @brief Atomically unlocks @p m and waits on @p c, relocking @p m
 *  before returning. No timeout. Wakeups may be spurious, so wait in a
 *  loop that re-checks the predicate.
 *  @param c  Condition variable to wait on.
 *  @param m  Mutex the caller holds. */
static inline void
dp_cond_wait (dp_cond_t *c, dp_mutex_t *m)
{
  SleepConditionVariableSRW (c, m, INFINITE, 0);
}
/** @brief dp_cond_wait() with a limit: returns after at most about @p us
 *  microseconds, whether anybody signaled or not. The limit is measured on a
 *  clock that no change of the system's time moves.
 *
 *  Wakeups may be spurious, and on Windows the limit can come up to a clock
 *  tick (16 ms) early. So take a deadline once, and wait in a loop for what
 *  is left of it until the predicate holds or the deadline has passed.
 *  @param c   Condition variable from dp_cond_init().
 *  @param m   Mutex the caller holds; held again on return, either way.
 *  @param us  Longest wait, microseconds.
 *  @return 1 when the time ran out, 0 when woken. */
static inline int
dp_cond_wait_for (dp_cond_t *c, dp_mutex_t *m, unsigned us)
{
  const DWORD ms = us / 1000u + (us % 1000u != 0);
  return !SleepConditionVariableSRW (c, m, ms, 0)
         && GetLastError () == ERROR_TIMEOUT;
}
/** @brief Wakes at least one thread waiting on @p c, if any is waiting.
 *  Usually exactly one, but POSIX allows more, so a woken thread must
 *  re-check its predicate.
 *  @param c  Condition variable from dp_cond_init(). */
static inline void
dp_cond_signal (dp_cond_t *c)
{
  WakeConditionVariable (c);
}
/** @brief Wakes every thread waiting on @p c.
 *  @param c  Condition variable from dp_cond_init(). */
static inline void
dp_cond_broadcast (dp_cond_t *c)
{
  WakeAllConditionVariable (c);
}

/** @brief Starts @p fn on a new thread. Returns 0 on success.
 *  @param[out] t    Handle of the new thread; join it with
 *              dp_thread_join().
 *  @param fn   Entry point, declared with #DP_THREAD_FN.
 *  @param arg  Passed to @p fn unchanged.
 *  @return 0 on success, -1 if the thread could not be started. */
static inline int
dp_thread_create (dp_thread_t *t, unsigned (__stdcall *fn) (void *), void *arg)
{
  uintptr_t h = _beginthreadex (NULL, 0, fn, arg, 0, NULL);
  if (!h)
    return -1;
  *t = (HANDLE)h;
  return 0;
}

/** @brief Waits for @p t to finish and releases it. Returns 0 on success,
 *  as pthread_join does, so a caller that asserted the join can still.
 *  @param t  Thread from dp_thread_create(); not usable afterward.
 *  @return 0 on success, -1 if the wait or the handle close failed. */
static inline int
dp_thread_join (dp_thread_t t)
{
  DWORD waited = WaitForSingleObject (t, INFINITE);
  BOOL  closed = CloseHandle (t);
  return (waited == WAIT_OBJECT_0 && closed) ? 0 : -1;
}

/** @brief Lets @p t run on with nobody to join it; it frees itself when
 *  its function returns. For a thread its creator stops waiting for.
 *  @param t  Thread from dp_thread_create(); not usable afterward, and not
 *            to be joined.
 *  @return 0 on success, -1 if the handle close failed. */
static inline int
dp_thread_detach (dp_thread_t t)
{
  return CloseHandle (t) ? 0 : -1;
}

/** @brief Processors this process may run on, or 1 if unknown.
 *
 *  On a machine with one processor group (64 logical CPUs or fewer) this is
 *  the size of the process affinity mask, so `start /affinity` and
 *  SetProcessAffinityMask() shrink it the way `taskset` does on Linux
 *  (doppler#2684). With several groups the mask describes the primary group
 *  only -- on Windows 11 a process spans every group by default -- so there
 *  the count is every active CPU in every group, as before.
 *
 *  @return Number of usable logical processors, always >= 1. */
static inline int
dp_cpu_count (void)
{
  DWORD_PTR proc = 0, sys = 0;
  if (GetActiveProcessorGroupCount () == 1
      && GetProcessAffinityMask (GetCurrentProcess (), &proc, &sys)
      && proc != 0)
    {
      int k = 0;
      for (; proc != 0; proc &= proc - 1) /* clears the lowest set bit */
        k++;
      return k;
    }
  DWORD n = GetActiveProcessorCount (ALL_PROCESSOR_GROUPS);
  return n ? (int)n : 1;
}

/** @brief Gives up the rest of this thread's time slice. */
static inline void
dp_thread_yield (void)
{
  SwitchToThread ();
}

/** @brief Sleeps for about @p us microseconds, rounded up to a millisecond.
 *
 *  Sleep() counts in ticks of the system timer, 15.6 ms by default, so this
 *  may take a tick longer than asked, and Windows documents that it can also
 *  return up to a tick early. (On POSIX the same call never returns early.)
 *  Use it for "let the other thread get there", never for timing --
 *  timing_core's waitable timer is the precise sleep.
 *  @param us  Requested sleep, microseconds. */
static inline void
dp_thread_sleep_us (unsigned us)
{
  Sleep ((DWORD)((us + 999u) / 1000u));
}

#else /* POSIX */

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

/** @brief A non-recursive mutex (a default pthread_mutex_t on POSIX). */
typedef pthread_mutex_t dp_mutex_t;
/** @brief A condition variable, waited on with a dp_mutex_t held. */
typedef pthread_cond_t  dp_cond_t;
/** @brief A joinable thread handle (a pthread_t on POSIX). */
typedef pthread_t       dp_thread_t;

/** @brief Declares a thread entry point portably.
    `arg` is a declarator name, so it cannot be parenthesised.
    NOLINTNEXTLINE(bugprone-macro-parentheses) */
#define DP_THREAD_FN(name, arg) static void *name (void *arg)
/** @brief Returns from a #DP_THREAD_FN body. */
#define DP_THREAD_RETURN return NULL

/** @brief Initializes @p m, unlocked.
 *  @param m  Storage for the mutex. */
static inline void
dp_mutex_init (dp_mutex_t *m)
{
  pthread_mutex_init (m, NULL);
}
/** @brief Releases @p m (a no-op on Windows). @p m must be unlocked.
 *  @param m  Mutex from dp_mutex_init(). */
static inline void
dp_mutex_destroy (dp_mutex_t *m)
{
  pthread_mutex_destroy (m);
}
/** @brief Locks @p m, blocking until it is free. Not recursive: locking
 *  a mutex this thread already holds deadlocks or is undefined.
 *  @param m  Mutex from dp_mutex_init(). */
static inline void
dp_mutex_lock (dp_mutex_t *m)
{
  pthread_mutex_lock (m);
}
/** @brief Unlocks @p m, which this thread must hold.
 *  @param m  Mutex from dp_mutex_init(). */
static inline void
dp_mutex_unlock (dp_mutex_t *m)
{
  pthread_mutex_unlock (m);
}

/** @brief Initializes @p c with no waiters.
 *  @param c  Storage for the condition variable. */
static inline void
dp_cond_init (dp_cond_t *c)
{
#ifdef __APPLE__
  pthread_cond_init (c, NULL); /* its timed wait is relative: no clock */
#else
  /* dp_cond_wait_for()'s deadline is on this clock, not on the wall's. */
  pthread_condattr_t a;
  pthread_condattr_init (&a);
  pthread_condattr_setclock (&a, CLOCK_MONOTONIC);
  pthread_cond_init (c, &a);
  pthread_condattr_destroy (&a);
#endif
}
/** @brief Releases @p c (a no-op on Windows); no thread may be waiting.
 *  @param c  Condition variable from dp_cond_init(). */
static inline void
dp_cond_destroy (dp_cond_t *c)
{
  pthread_cond_destroy (c);
}
/** @brief Atomically unlocks @p m and waits on @p c, relocking @p m
 *  before returning. No timeout. Wakeups may be spurious, so wait in a
 *  loop that re-checks the predicate.
 *  @param c  Condition variable to wait on.
 *  @param m  Mutex the caller holds. */
static inline void
dp_cond_wait (dp_cond_t *c, dp_mutex_t *m)
{
  pthread_cond_wait (c, m);
}
/** @brief dp_cond_wait() with a limit: returns after at most about @p us
 *  microseconds, whether anybody signaled or not. The limit is measured on a
 *  clock that no change of the system's time moves.
 *
 *  Wakeups may be spurious, and on Windows the limit can come up to a clock
 *  tick (16 ms) early. So take a deadline once, and wait in a loop for what
 *  is left of it until the predicate holds or the deadline has passed.
 *  @param c   Condition variable from dp_cond_init().
 *  @param m   Mutex the caller holds; held again on return, either way.
 *  @param us  Longest wait, microseconds.
 *  @return 1 when the time ran out, 0 when woken. */
static inline int
dp_cond_wait_for (dp_cond_t *c, dp_mutex_t *m, unsigned us)
{
  struct timespec ts;
#ifdef __APPLE__
  ts.tv_sec  = (time_t)(us / 1000000u);
  ts.tv_nsec = (long)(us % 1000000u) * 1000L;
  return pthread_cond_timedwait_relative_np (c, m, &ts) == ETIMEDOUT;
#else
  clock_gettime (CLOCK_MONOTONIC, &ts);
  ts.tv_sec += (time_t)(us / 1000000u);
  ts.tv_nsec += (long)(us % 1000000u) * 1000L;
  if (ts.tv_nsec >= 1000000000L)
    {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
  return pthread_cond_timedwait (c, m, &ts) == ETIMEDOUT;
#endif
}
/** @brief Wakes at least one thread waiting on @p c, if any is waiting.
 *  Usually exactly one, but POSIX allows more, so a woken thread must
 *  re-check its predicate.
 *  @param c  Condition variable from dp_cond_init(). */
static inline void
dp_cond_signal (dp_cond_t *c)
{
  pthread_cond_signal (c);
}
/** @brief Wakes every thread waiting on @p c.
 *  @param c  Condition variable from dp_cond_init(). */
static inline void
dp_cond_broadcast (dp_cond_t *c)
{
  pthread_cond_broadcast (c);
}

/** @brief Starts @p fn on a new thread. Returns 0 on success.
 *  @param[out] t    Handle of the new thread; join it with
 *              dp_thread_join().
 *  @param fn   Entry point, declared with #DP_THREAD_FN.
 *  @param arg  Passed to @p fn unchanged.
 *  @return 0 on success, else pthread_create()'s error number. */
static inline int
dp_thread_create (dp_thread_t *t, void *(*fn) (void *), void *arg)
{
  return pthread_create (t, NULL, fn, arg);
}

/** @brief Waits for @p t to finish and releases it. Returns 0 on success,
 *  as pthread_join does, so a caller that asserted the join can still.
 *  @param t  Thread from dp_thread_create(); not usable afterward.
 *  @return 0 on success, else pthread_join()'s error number. */
static inline int
dp_thread_join (dp_thread_t t)
{
  return pthread_join (t, NULL);
}

/** @brief Lets @p t run on with nobody to join it; it frees itself when
 *  its function returns. For a thread its creator stops waiting for.
 *  @param t  Thread from dp_thread_create(); not usable afterward, and not
 *            to be joined.
 *  @return 0 on success, else pthread_detach()'s error number. */
static inline int
dp_thread_detach (dp_thread_t t)
{
  return pthread_detach (t);
}

/** @brief Processors this process may run on, or 1 if unknown.
 *
 *  On Linux this is the size of the process's CPU affinity mask, so
 *  `taskset`, a container's cpuset and a cgroup cpuset all shrink it, and
 *  a "use every core" caller (`nthreads = 0`) starts one worker per CPU it
 *  can actually use rather than one per CPU the machine has (doppler#2679).
 *  The machine's online count is the fallback: on a platform without
 *  `sched_getaffinity`, where `CPU_COUNT` is not declared (it needs
 *  `_GNU_SOURCE`, which doppler's build and exported targets set), or when
 *  the mask does not fit a fixed `cpu_set_t` (more than 1024 CPUs).
 *
 *  A cgroup CPU *quota* (`docker --cpus=2`, `cpu.max`) is not a mask and
 *  is not read here.
 *
 *  @return Number of usable logical processors, always >= 1. */
static inline int
dp_cpu_count (void)
{
#if defined(__linux__) && defined(CPU_COUNT)
  cpu_set_t set;
  CPU_ZERO (&set);
  if (sched_getaffinity (0, sizeof set, &set) == 0)
    {
      int k = CPU_COUNT (&set);
      if (k > 0)
        return k;
    }
#endif
  long n = sysconf (_SC_NPROCESSORS_ONLN);
  return n > 0 ? (int)n : 1;
}

/** @brief Gives up the rest of this thread's time slice. */
static inline void
dp_thread_yield (void)
{
  sched_yield ();
}

/** @brief Sleeps for at least @p us microseconds. For "let the other thread
 *  get there", never for timing. A signal does not cut the sleep short:
 *  nanosleep() reports the time it had left, and the sleep resumes with
 *  that remainder until it is spent (#2647).
 *  @param us  Requested sleep, microseconds. */
static inline void
dp_thread_sleep_us (unsigned us)
{
  struct timespec ts;
  ts.tv_sec  = (time_t)(us / 1000000u);
  ts.tv_nsec = (long)(us % 1000000u) * 1000L;
  /* nanosleep writes the unslept remainder into its second argument when a
     signal interrupts it, so passing ts for both resumes where it stopped.
     Any failure other than EINTR (EINVAL cannot arise from these fields)
     ends the loop rather than spinning. */
  while (nanosleep (&ts, &ts) != 0 && errno == EINTR)
    ;
}

#endif /* _WIN32 */

#endif /* DP_THREAD_H */

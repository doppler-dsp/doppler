

# File dp\_thread.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_thread.h**](dp__thread_8h.md)

[Go to the documentation of this file](dp__thread_8h.md)


```C++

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

typedef SRWLOCK            dp_mutex_t;
typedef CONDITION_VARIABLE dp_cond_t;
typedef HANDLE             dp_thread_t;

#define DP_THREAD_FN(name, arg) static unsigned __stdcall name (void *arg)
#define DP_THREAD_RETURN return 0

static inline void
dp_mutex_init (dp_mutex_t *m)
{
  InitializeSRWLock (m);
}
static inline void
dp_mutex_destroy (dp_mutex_t *m)
{
  (void)m; /* an SRWLOCK owns nothing to release */
}
static inline void
dp_mutex_lock (dp_mutex_t *m)
{
  AcquireSRWLockExclusive (m);
}
static inline void
dp_mutex_unlock (dp_mutex_t *m)
{
  ReleaseSRWLockExclusive (m);
}

static inline void
dp_cond_init (dp_cond_t *c)
{
  InitializeConditionVariable (c);
}
static inline void
dp_cond_destroy (dp_cond_t *c)
{
  (void)c; /* likewise */
}
static inline void
dp_cond_wait (dp_cond_t *c, dp_mutex_t *m)
{
  SleepConditionVariableSRW (c, m, INFINITE, 0);
}
static inline int
dp_cond_wait_for (dp_cond_t *c, dp_mutex_t *m, unsigned us)
{
  const DWORD ms = us / 1000u + (us % 1000u != 0);
  return !SleepConditionVariableSRW (c, m, ms, 0)
         && GetLastError () == ERROR_TIMEOUT;
}
static inline void
dp_cond_signal (dp_cond_t *c)
{
  WakeConditionVariable (c);
}
static inline void
dp_cond_broadcast (dp_cond_t *c)
{
  WakeAllConditionVariable (c);
}

static inline int
dp_thread_create (dp_thread_t *t, unsigned (__stdcall *fn) (void *), void *arg)
{
  uintptr_t h = _beginthreadex (NULL, 0, fn, arg, 0, NULL);
  if (!h)
    return -1;
  *t = (HANDLE)h;
  return 0;
}

static inline int
dp_thread_join (dp_thread_t t)
{
  DWORD waited = WaitForSingleObject (t, INFINITE);
  BOOL  closed = CloseHandle (t);
  return (waited == WAIT_OBJECT_0 && closed) ? 0 : -1;
}

static inline int
dp_thread_detach (dp_thread_t t)
{
  return CloseHandle (t) ? 0 : -1;
}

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

static inline void
dp_thread_yield (void)
{
  SwitchToThread ();
}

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

typedef pthread_mutex_t dp_mutex_t;
typedef pthread_cond_t  dp_cond_t;
typedef pthread_t       dp_thread_t;

#define DP_THREAD_FN(name, arg) static void *name (void *arg)
#define DP_THREAD_RETURN return NULL

static inline void
dp_mutex_init (dp_mutex_t *m)
{
  pthread_mutex_init (m, NULL);
}
static inline void
dp_mutex_destroy (dp_mutex_t *m)
{
  pthread_mutex_destroy (m);
}
static inline void
dp_mutex_lock (dp_mutex_t *m)
{
  pthread_mutex_lock (m);
}
static inline void
dp_mutex_unlock (dp_mutex_t *m)
{
  pthread_mutex_unlock (m);
}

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
static inline void
dp_cond_destroy (dp_cond_t *c)
{
  pthread_cond_destroy (c);
}
static inline void
dp_cond_wait (dp_cond_t *c, dp_mutex_t *m)
{
  pthread_cond_wait (c, m);
}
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
static inline void
dp_cond_signal (dp_cond_t *c)
{
  pthread_cond_signal (c);
}
static inline void
dp_cond_broadcast (dp_cond_t *c)
{
  pthread_cond_broadcast (c);
}

static inline int
dp_thread_create (dp_thread_t *t, void *(*fn) (void *), void *arg)
{
  return pthread_create (t, NULL, fn, arg);
}

static inline int
dp_thread_join (dp_thread_t t)
{
  return pthread_join (t, NULL);
}

static inline int
dp_thread_detach (dp_thread_t t)
{
  return pthread_detach (t);
}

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

static inline void
dp_thread_yield (void)
{
  sched_yield ();
}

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
```



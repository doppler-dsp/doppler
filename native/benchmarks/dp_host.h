/**
 * @file dp_host.h
 * @brief What a measurement says about the machine it ran on, and the CPU
 *        time it used.
 *
 * For the programs that print a table to be read beside another machine's:
 * the core count, the processor's name and the process's CPU time. Nothing
 * here names the machine itself.
 */
#ifndef DP_HOST_H
#define DP_HOST_H

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

/** @brief Logical processors online, at least 1. */
static inline int
dp_host_cores (void)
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

/** @brief CPU time of the whole process, every thread, user and system,
 *         microseconds. */
static inline double
dp_host_cpu_us (void)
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

/** @brief The processor's name from /proc/cpuinfo, or the ARM implementer
 *         and part where there is no name; "unknown" elsewhere.
 *
 *  @param[out] out  Receives the name, always terminated.
 *  @param      n    Bytes @p out holds. */
static inline void
dp_host_cpu_model (char *out, size_t n)
{
  (void)snprintf (out, n, "unknown");
#ifdef __linux__
  FILE *f = fopen ("/proc/cpuinfo", "r");
  if (!f)
    return;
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
          (void)snprintf (out, n, "%s", v);
          fclose (f);
          return;
        }
      if (!impl[0] && strncmp (line, "CPU implementer", 15) == 0)
        (void)snprintf (impl, sizeof impl, "%s", v);
      if (!part[0] && strncmp (line, "CPU part", 8) == 0)
        (void)snprintf (part, sizeof part, "%s", v);
    }
  fclose (f);
  if (impl[0])
    (void)snprintf (out, n, "arm implementer %s part %s", impl, part);
#endif
}

#endif /* DP_HOST_H */

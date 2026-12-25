/**
 * @file bench_media.h
 * @brief The folder a file benchmark writes to, in memory or on disk.
 *
 * A row that writes a file is measured on both and says which in its name
 * (`[medium=memory]`, `[medium=disk]`). The folders are chosen and checked
 * in ONE place for C and Python, scripts/bench_media.py; `make bench` and
 * the other bench targets pass them here through the environment.
 */
#ifndef BENCH_MEDIA_H
#define BENCH_MEDIA_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <process.h>
#define bench_media_pid _getpid
#else
#include <unistd.h>
#define bench_media_pid getpid
#endif

/** The two media, in the order a benchmark measures them. */
static const char *const bench_media[] = { "memory", "disk" };
#define BENCH_MEDIA_N 2

/**
 * @brief Write the path of this process's own scratch file on @p medium.
 *
 * The process id keeps two copies of a benchmark running at once (bench-ab's
 * parallel mode) out of each other's file (#3640).
 *
 * @return 1, or 0 when no folder was proven to be @p medium. The caller then
 *         leaves the row out: a row is never recorded under a label nobody
 *         checked, and the run's row count shows that it is missing.
 */
static inline int
bench_media_path (char *path, size_t cap, const char *medium, const char *ext)
{
  const char *dir
      = getenv (strcmp (medium, "memory") == 0 ? "DOPPLER_BENCH_MEMORY_DIR"
                                               : "DOPPLER_BENCH_DISK_DIR");
  if (!dir || !*dir)
    {
      fprintf (stderr,
               "  not measured: no %s folder; run this through `make bench`"
               " (scripts/bench_media.py)\n",
               medium);
      return 0;
    }
  int n = snprintf (path, cap, "%s/dp_bench_%d.%s", dir,
                    (int)bench_media_pid (), ext);
  if (n < 0 || (size_t)n >= cap)
    {
      fprintf (stderr, "  not measured: the %s folder's path is too long\n",
               medium);
      return 0;
    }
  return 1;
}

#endif /* BENCH_MEDIA_H */

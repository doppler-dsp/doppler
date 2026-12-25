/**
 * @file dp_tmpdir_test.h
 * @brief The one scratch directory for tests and validators.
 *
 * `dp_test.h` includes this, so a test gets dp_test_tmpdir() as before. It
 * lives in its own header so a file with no use for dp_test.h's counters can
 * take the directory without the rest: `make warnings-check` fails on the two
 * counters where nothing uses them (#3640). A benchmark takes its folder from
 * `native/benchmarks/bench_media.h`: its row says which medium it wrote to.
 */
#ifndef DP_TMPDIR_TEST_H
#define DP_TMPDIR_TEST_H

#include <stdlib.h>

/**
 * @brief A writable directory for a test's scratch files, with no trailing
 *        separator.
 *
 * POSIX is exactly `/tmp`, as every test hard-coded before, so its paths and
 * their lengths do not change. Windows has no `/tmp`; it gets `%TEMP%`, then
 * `%TMP%`, then the current directory -- and a test that wrote to `/tmp`
 * there got a NULL `fopen` and failed on the open, not on anything it was
 * testing. Join with `/`: Windows accepts it as a separator.
 *
 * Size the buffer for the Windows case, which is the long one
 * (`C:\Users\...\AppData\Local\Temp`); 256 is ample.
 */
static inline const char *
dp_test_tmpdir (void)
{
#ifdef _WIN32
  const char *d = getenv ("TEMP");
  if (!d || !*d)
    d = getenv ("TMP");
  return (d && *d) ? d : ".";
#else
  return "/tmp";
#endif
}

#endif /* DP_TMPDIR_TEST_H */

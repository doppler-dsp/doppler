/* bench_wfm_reader_core.c — file type read throughput (MSa/s) per format.
 *
 * The dual of bench_wfm_writer. Each config is written once to a temp file
 * (page-cache-warm), then the timed loop opens + drains it, so the numbers
 * reflect the dequantise + byte-order + parse cost, not disk seeks. Covers the
 * cheap cf32 path, the integer rescale (ci16), BLUE (header parse + raw), and
 * the text path (CSV), then the random-access asymmetry: a strided seek is
 * constant time, a CSV seek scans. Emits pytest-benchmark JSON. */
#define _POSIX_C_SOURCE 200809L

#include "doppler/wfm_reader/wfm_reader_core.h"
#include "doppler/wfm_writer/wfm_writer_core.h"
#include "jm_bench.h"

/* dp_test_tmpdir(), the one scratch directory (TEMP on Windows), reached
   by path: this bench is the only one that needs it. Its own header, not
   dp_test.h, whose counters a bench never uses (-Wunused-variable). */
#include "../../tests/dp_tmpdir_test.h"

#include "doppler/dp_complex.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <process.h>
#define bench_getpid _getpid
#else
#include <unistd.h>
#define bench_getpid getpid
#endif

#define BENCH_N 65536
#define ITERATIONS 100

/* A scratch file of this process's own: `<tmpdir>/dp_bench_<pid>.<ext>`.
   The name was once fixed, so two copies of the bench running at once
   (bench-ab's parallel mode runs ten) truncated each other's capture
   mid-read and the reader segfaulted (#3640). The extension is kept because
   the reader picks the container from it. Each bench removes its file after
   use; the path is consumed before the next call overwrites the buffer. */
static const char *
scratch (const char *ext)
{
  static char path[512];
  snprintf (path, sizeof path, "%s/dp_bench_%d.%s", dp_test_tmpdir (),
            (int)bench_getpid (), ext);
  return path;
}

static void
bench_cfg (const char *name, const char *path, int ft, int stype,
           const float _Complex *x, float _Complex *out, jm_bench_t *bench)
{
  /* Write the capture once (kept warm in the page cache). */
  FILE                  *fp = fopen (path, "wb");
  dp_wfm_writer_state_t *w
      = dp_wfm_writer_open (fp, ft, stype, 0, 1e6, 0.0, BENCH_N, 0.0);
  dp_wfm_writer_write (w, x, BENCH_N);
  dp_wfm_writer_close (w);
  fclose (fp);

  uint64_t t0, t1;
  double   times[ITERATIONS];
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0                           = jm_bench_now_ns ();
      dp_wfm_reader_state_t *rd    = dp_wfm_reader_create (path, stype, 0);
      size_t                 total = 0, n;
      while ((n = dp_wfm_reader_read (rd, BENCH_N - total, out + total,
                                      BENCH_N - total))
             > 0)
        total += n;
      dp_wfm_reader_destroy (rd);
      t1       = jm_bench_now_ns ();
      times[r] = jm_bench_elapsed_sec (t0, t1);
    }
  printf ("  %-26s %8.1f MSa/s\n", name,
          BENCH_N / (times[0] > 0 ? times[0] : 1e-9) / 1e6);
  jm_bench_add_unit (bench, name, times, ITERATIONS, BENCH_N, JM_BENCH_SAMPLE);
  remove (path);
}

/* Random access, and the asymmetry docs/design/capture-files.md section 6
   claims: a strided container seeks in constant time, a CSV scans because it
   is delimited and has no offset to compute.

   Alternating between the midpoint and the start is what stops the CSV's
   forward-only scan from amortising itself away -- each PAIR pays one full
   walk to the midpoint, which is the cost a caller actually meets. `batch` is
   per container for that reason: a scan is four orders slower, so timing the
   same count of them would take minutes to say what ten already say. */
static void
bench_seek (const char *name, const char *path, int ft, int stype,
            size_t batch, const float _Complex *x, jm_bench_t *bench)
{
  FILE                  *fp = fopen (path, "wb");
  dp_wfm_writer_state_t *w
      = dp_wfm_writer_open (fp, ft, stype, 0, 1e6, 0.0, BENCH_N, 0.0);
  dp_wfm_writer_write (w, x, BENCH_N);
  dp_wfm_writer_close (w);
  fclose (fp);

  dp_wfm_reader_state_t *rd = dp_wfm_reader_create (path, stype, 0);
  uint64_t               t0, t1;
  double                 times[ITERATIONS];
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (size_t i = 0; i < batch; i++)
        {
          dp_wfm_reader_seek (rd, (int64_t)(BENCH_N / 2));
          dp_wfm_reader_seek (rd, 0);
        }
      t1       = jm_bench_now_ns ();
      times[r] = jm_bench_elapsed_sec (t0, t1);
    }
  dp_wfm_reader_destroy (rd);
  printf ("  %-26s %8.1f kseek/s\n", name,
          (double)(2 * batch) / (times[0] > 0 ? times[0] : 1e-9) / 1e3);
  jm_bench_add_unit (bench, name, times, ITERATIONS, 2 * batch, JM_BENCH_CALL);
  remove (path);
}

int
main (void)
{
  float _Complex *x   = malloc (BENCH_N * sizeof *x);
  float _Complex *out = malloc (BENCH_N * sizeof *out);
  if (!x || !out)
    return 1;
  for (int i = 0; i < BENCH_N; i++)
    x[i] = (float)(0.9 * (i % 100) / 100.0 - 0.45)
           + (float)(0.7 * (i % 64) / 64.0 - 0.35) * I;

  jm_bench_t bench = { 0 };
  printf ("=== wfm_reader benchmark ===\n");
  printf ("block = %d samples, %d iterations (page-cache-warm temp file)\n\n",
          BENCH_N, ITERATIONS);

  bench_cfg ("raw cf32 (reinterpret)", scratch ("cf32"), DP_WFM_FT_RAW, 0, x,
             out, &bench);
  bench_cfg ("raw ci16 (rescale)", scratch ("ci16"), DP_WFM_FT_RAW, 3, x, out,
             &bench);
  bench_cfg ("blue cf32 (parse+raw)", scratch ("blue"), DP_WFM_FT_BLUE, 0, x,
             out, &bench);
  bench_cfg ("csv cf32 (text parse)", scratch ("csv"), DP_WFM_FT_CSV, 0, x,
             out, &bench);

  printf ("\n");
  bench_seek ("blue seek (strided)", scratch ("blue"), DP_WFM_FT_BLUE, 0, 1000,
              x, &bench);
  bench_seek ("csv seek (scan)", scratch ("csv"), DP_WFM_FT_CSV, 0, 10, x,
              &bench);

  jm_bench_write_json (&bench, "wfm_reader");
  free (x);
  free (out);
  return 0;
}

/**
 * standalone/main.c — minimal doppler example.
 *
 * Generates 4096 complex AWGN samples with the one-shot dp_awgn() function,
 * then prints the empirical mean and per-component standard deviation.
 *
 * Build from source tree (doppler built but not installed):
 *   cmake -B build -DBUILD_PYTHON=OFF && cmake --build build -j
 *   cmake -B example-projects/standalone/build example-projects/standalone \
 *         -DDOPPLER_BUILD_DIR=$(pwd)/build
 *   cmake --build example-projects/standalone/build
 *   ./example-projects/standalone/build/awgn_example
 *
 * Build from installed artifact (after cmake --install):
 *   cmake -B example-projects/standalone/build example-projects/standalone
 *   cmake --build example-projects/standalone/build
 *   ./example-projects/standalone/build/awgn_example
 *
 * Or with plain gcc against the build tree (the core is pure C — the whole
 * link line is -lm -lpthread):
 *   gcc -o awgn_example example-projects/standalone/main.c \
 *       -Inative/inc -Ibuild/native/inc \
 *       build/libdoppler.a -lm -lpthread
 */

#include <doppler/awgn/awgn_core.h>
#include <doppler/clib_common.h>
#include <doppler/dp_complex.h> /* <complex.h>, and its Windows mapping */
#include <math.h>
#include <stdio.h>

#define N 4096

int
main (void)
{
  float complex out[N];

  /* One-shot: no persistent state needed. */
  if (dp_awgn (/*seed=*/42, /*amplitude=*/1.0f, N, out) != DP_OK)
    {
      fprintf (stderr, "awgn: allocation failed\n");
      return 1;
    }

  /* Compute mean and per-component standard deviation. */
  double sum_re = 0, sum_im = 0;
  for (int i = 0; i < N; i++)
    {
      sum_re += crealf (out[i]);
      sum_im += cimagf (out[i]);
    }
  double mean_re = sum_re / N;
  double mean_im = sum_im / N;

  double var_re = 0, var_im = 0;
  for (int i = 0; i < N; i++)
    {
      double dr = crealf (out[i]) - mean_re;
      double di = cimagf (out[i]) - mean_im;
      var_re += dr * dr;
      var_im += di * di;
    }
  double std_re = sqrt (var_re / N);
  double std_im = sqrt (var_im / N);

  printf ("samples : %d\n", N);
  printf ("mean    : %.4f + %.4fi  (expect ≈ 0)\n", mean_re, mean_im);
  printf ("std dev : %.4f (Re)  %.4f (Im)  (expect ≈ 1.0)\n", std_re, std_im);
  return 0;
}

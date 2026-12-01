/**
 * ratesync_derivative_demo.c — RateSync's opt-in derivative timing detector.
 *
 * ratesync_demo.c's link with the other detector: RATESYNC_TED_DERIVATIVE,
 * which reads the matched filter's derivative at the sampling instant and
 * needs no sample between symbols for it. It is opt-in and not certified,
 * and it does not start itself, so the built-in feedforward estimator
 * starts the loop here.
 *
 * Demonstrates:
 *   1. Creating a RateSync with the derivative detector for a rectangular
 *      pulse at 8 input samples per symbol.
 *   2. Turning the built-in acquisition on, with the 128-symbol block and
 *      the quality an estimate has to reach to start the loop.
 *   3. Feeding it noiseless BPSK whose first symbol starts three samples
 *      late, and reading back that its output is valid and its eye open.
 *
 * It checks its own result: the output must be valid and every symbol of
 * the second half must land within 10% of +1 or -1, or the program exits 1.
 *
 * Build:
 *   make build
 *   ./build/native/examples/ratesync_derivative_demo
 */

#include <doppler/ratesync/ratesync_core.h>

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define SPS 8.0     /* input samples per symbol                       */
#define TAU 0.375   /* where the first symbol starts, in symbols      */
#define M 8         /* RateSync's output samples per symbol           */
#define N_SYM 20000 /* symbols transmitted                            */
#define BN 0.005    /* loop noise bandwidth, per symbol               */
#define EST_SYMS 128
/* The quality set for this pulse, sps and block length; what it rests on is
   beside P4_QUALITY in native/validation/timing_loop_noise.c. */
#define EST_QUALITY 0.100306

int
main (void)
{
  printf ("=== RateSync Derivative Detector Demo ===\n\n");

  /* The transmitter: random BPSK symbols held for one symbol each. A
     symbol lasts SPS input samples and the first one starts TAU of a
     symbol late, so sample i belongs to symbol floor(i / SPS + 1 - TAU). */
  size_t          n   = (size_t)((N_SYM - 1) * SPS);
  float _Complex *x   = malloc (n * sizeof *x);
  float _Complex *y   = malloc (n * sizeof *y);
  float          *bit = malloc (N_SYM * sizeof *bit);
  if (!x || !y || !bit)
    return 1;
  uint32_t lfsr = 0xACE1u; /* any nonzero seed */
  for (size_t k = 0; k < N_SYM; k++)
    {
      lfsr   = (lfsr >> 1) ^ (uint32_t)(-(int32_t)(lfsr & 1u) & 0xB400u);
      bit[k] = (lfsr & 1u) ? 1.0f : -1.0f;
    }
  for (size_t i = 0; i < n; i++)
    x[i] = bit[(size_t)((double)i / SPS + 1.0 - TAU)];

  /* 1024 arms and damping 0.707, as for the other detectors; only the last
     argument chooses this one. */
  dp_ratesync_state_t *rs
      = dp_ratesync_create (SPS, RATESYNC_PULSE_IANDD, 0.0, 1, M, 1024, BN,
                            0.707, RATESYNC_TED_DERIVATIVE);
  if (!rs
      || dp_ratesync_configure_acquisition (rs, EST_SYMS, EST_QUALITY)
             != DP_OK)
    {
      fprintf (stderr, "ERROR: could not set up RateSync\n");
      return 1;
    }

  /* One call: every input in, one recovered symbol per symbol out. */
  size_t n_out = dp_ratesync_steps (rs, x, n, y, n);

  int valid = dp_ratesync_get_valid (rs);

  /* The eye at the recovered symbols, once the loop has settled: a symbol
     sampled at its center comes back as +1 or -1. */
  double worst = 0.0;
  for (size_t k = n_out / 2; k < n_out; k++)
    {
      double miss = fabs (fabs ((double)crealf (y[k])) - 1.0);
      worst       = miss > worst ? miss : worst;
    }

  printf ("Input:   %zu samples, %.1f samples per symbol, first symbol "
          "%.3f of a symbol late\n",
          n, SPS, TAU);
  printf ("Output:  %zu symbols\n\n", n_out);
  printf ("Output valid:            %s\n", valid ? "yes" : "no");
  printf ("Tracked samples/symbol:  %.5f\n", dp_ratesync_get_rate (rs));
  printf ("Worst symbol, 2nd half:  %.4f from +-1\n", worst);

  int ok = valid && n_out > N_SYM / 2 && worst < 0.1;
  printf ("\n%s\n", ok ? "PASS" : "FAIL");

  dp_ratesync_destroy (rs);
  free (x);
  free (y);
  free (bit);
  return ok ? 0 : 1;
}

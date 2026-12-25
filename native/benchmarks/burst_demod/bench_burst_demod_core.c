/* bench_burst_demod_core.c — one burst, end to end.
 *
 * A jm scaffold that recorded nothing until now (doppler#891), and the last
 * of the thirty to be filled along with async_dsss_receiver. Both needed a
 * real fixture rather than a block of noise: `dp_burst_demod_demod`
 * estimates frequency and chirp rate from the preamble, dechirps, despreads
 * the data section and finds the sync word, then slices the frame's bits;
 * it checks no CRC (burst_demod_core.h, doppler#1022). Those stages exit
 * early on a signal that is not there, so a benchmark over noise would time
 * the give-up path and report a burst demodulator four times faster than it
 * is.
 *
 * So this builds the burst the way `test_burst_demod_core.c` does --
 * ACQ_REPS repeats of an unmodulated acquisition code, a Barker-13 sync
 * word, a spread payload, a CRC, all under a carrier -- and REFUSES TO TIME
 * ANYTHING unless the demodulator returns the payload bit-for-bit with
 * number a demodulation rather than a rejection.
 *
 * Reported per burst AND per sample, because the two answer different
 * questions -- how many bursts a receiver can process per second, and
 * whether it keeps up with the sample rate feeding it.
 *
 * The rows are the rate search's two settings (doppler#2386):
 *
 *   offset        a real frequency offset with a matching prior, the rate
 *                 search off
 *   chirp         offset plus a Doppler rate, so the rate search engages
 *
 * A zero-offset carrier runs the offset row's code path and reads about the
 * same, so it is not a row.
 *
 * Timing is MIN over rounds, not mean, after a WARMUP_S settle.
 */
#include "doppler/burst_demod/burst_demod_core.h"
#include "doppler/dp_complex.h"
#include "doppler/wfm/wfm_frame.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ACQ_SF 500
#define ACQ_REPS 5
#define DATA_SF 50
#define SPC 4
#define SYNC_LEN 13
#define PAYLOAD 64
/* Scratch capacity for a frame's symbols and for the burst built from it: a
 * generous constant. The frame's own length is its description's layout. */
#define MAX_FRAME 256u
#define BURST_CAP ((ACQ_SF * ACQ_REPS + MAX_FRAME * DATA_SF) * SPC + 64)
#define CHIP_RATE 1.0e6
#define ITERATIONS 20
#define WARMUP_S 0.25

/* Barker-13 as 0/1 (0 -> +1, 1 -> -1), the same sync the tests pin. */
static const uint8_t SYNC[SYNC_LEN]
    = { 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0 };

static float
csign (uint8_t c)
{
  return (c & 1u) ? -1.0f : 1.0f;
}

/* The frame -- sync | payload | CRC-16 -- described ONCE. The burst is
 * spread from this description and the demodulator is built from it, so the
 * receiver's sync word and frame length are the transmitter's, not a second
 * count. Returns the frame's length in symbols (the layout's). */
static size_t
frame_desc (dp_wfm_frame_desc_t *f, const uint8_t *payload)
{
  const dp_wfm_seq_t sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = SYNC, .len = SYNC_LEN };
  const dp_wfm_seq_t pay
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = payload, .len = PAYLOAD };
  dp_wfm_frame_desc_layout_t l;
  if (dp_wfm_frame_fixed (f, NULL, 0, &sync, &pay, 1) != 0
      || dp_wfm_frame_desc_layout (f, &l) != 0)
    return 0;
  return l.frame_bits;
}

/* Spread the burst the description names (the unspread preamble, then the
 * spread frame), hold each chip SPC samples, and apply the carrier
 * exp(j2π(f0·n + ½μ·n²)). Returns the sample count, 0 on failure. */
static size_t
build_burst (float _Complex *y, const dp_wfm_frame_desc_t *f,
             const uint8_t *acode, const uint8_t *dcode, double f0, double mu)
{
  static uint8_t chips[BURST_CAP / SPC];
  const size_t   nc = dp_wfm_dsss_desc_chips (
      f, NULL, acode, ACQ_SF, ACQ_REPS, dcode, DATA_SF, chips, sizeof chips);
  size_t n = 0;
  for (size_t c = 0; c < nc; c++)
    for (size_t k = 0; k < SPC; k++)
      y[n++] = csign (chips[c]);

  for (size_t i = 0; i < n; i++)
    {
      double ph
          = 2.0 * M_PI * (f0 * (double)i + 0.5 * mu * (double)i * (double)i);
      y[i] *= (float)cos (ph) + (float)sin (ph) * I;
    }
  return n;
}

static double
min_sec (const double *t, int n)
{
  double m = t[0];
  for (int r = 1; r < n; r++)
    if (t[r] < m)
      m = t[r];
  return m;
}

int
main (void)
{
  uint64_t        t0, t1;
  jm_bench_t      _bench = { 0 };
  volatile size_t sink   = 0;

  static uint8_t acode[ACQ_SF], dcode[DATA_SF], payload[PAYLOAD];
  for (size_t i = 0; i < ACQ_SF; i++)
    acode[i] = (uint8_t)((i * 2654435761u >> 13) & 1u);
  for (size_t i = 0; i < DATA_SF; i++)
    dcode[i] = (uint8_t)((i * 40503u >> 7) & 1u);
  for (size_t i = 0; i < PAYLOAD; i++)
    payload[i] = (uint8_t)((i * 7u + 3u) & 1u);

  dp_wfm_frame_desc_t f;
  const size_t        frame_syms = frame_desc (&f, payload);
  float _Complex     *y          = malloc (BURST_CAP * sizeof *y);
  uint8_t            *bits       = malloc (MAX_FRAME);
  if (!frame_syms || frame_syms > MAX_FRAME || !y || !bits)
    return 1;

  printf ("=== burst_demod benchmark ===\n");
  printf ("preamble %dx%d, data SF %d, payload %d bits, spc %d, %d rounds\n\n",
          ACQ_REPS, ACQ_SF, DATA_SF, PAYLOAD, SPC, ITERATIONS);

  /* f0 in cycles/sample, mu the Doppler rate; max_rate must admit mu. */
  /* The test's own two working cases. `max_rate` is a
     chirp-rate half-span in cycles/sample^2 -- not Hz/s. Guessing 1.0e4
     which the precondition below refused to time. */
  const double      f0s[2]    = { 0.012, 0.012 };
  const double      priors[2] = { 0.012, 0.0115 };
  const double      mus[2]    = { 0.0, 6.0e-7 };
  const double      rates[2]  = { 0.0, 1.0e-6 };
  const char *const rname[2]  = { "demod[offset]", "demod[chirp]" };
  static double     t_dm[2][ITERATIONS];
  size_t            n_samples = 0;

  for (int k = 0; k < 2; k++)
    {
      size_t n  = build_burst (y, &f, acode, dcode, f0s[k], mus[k]);
      n_samples = n;

      const char             *why = NULL;
      dp_burst_demod_state_t *d   = dp_burst_demod_create_desc (
          dcode, DATA_SF, &f, SPC, CHIP_RATE, 0.0, rates[k], 10, &why);
      if (!d || !n)
        {
          (void)fprintf (stderr, "bench_burst_demod: create NULL (%s)\n",
                         why ? why : "burst build failed");
          return 1;
        }
      dp_burst_demod_set_preamble (d, acode, ACQ_SF, ACQ_REPS);
      dp_burst_demod_set_prior (d, priors[k], 0);

      /* The precondition. Every stage of this object exits early on a
         signal that is not there, so without proving a real demodulation
         first the loop below would faithfully time the give-up path. */
      memset (bits, 0, MAX_FRAME);
      size_t nb = dp_burst_demod_demod (d, y, n, bits, frame_syms);
      if (nb != frame_syms || memcmp (bits + SYNC_LEN, payload, PAYLOAD) != 0)
        {
          (void)fprintf (stderr,
                         "bench_burst_demod: %s did not demodulate (nb=%zu) "
                         "— the timings below would be a rejection, not a "
                         "demodulation\n",
                         rname[k], nb);
          return 1;
        }

      uint64_t w0, w1;
      w0 = jm_bench_now_ns ();
      do
        {
          dp_burst_demod_reset (d);
          dp_burst_demod_set_prior (d, priors[k], 0);
          sink += dp_burst_demod_demod (d, y, n, bits, frame_syms);
          w1 = jm_bench_now_ns ();
        }
      while (jm_bench_elapsed_sec (w0, w1) < WARMUP_S);

      for (int r = 0; r < ITERATIONS; r++)
        {
          dp_burst_demod_reset (d);
          dp_burst_demod_set_prior (d, priors[k], 0);
          t0 = jm_bench_now_ns ();
          sink += dp_burst_demod_demod (d, y, n, bits, frame_syms);
          t1         = jm_bench_now_ns ();
          t_dm[k][r] = jm_bench_elapsed_sec (t0, t1);
        }
      jm_bench_add_unit (&_bench, rname[k], t_dm[k], ITERATIONS, 1,
                         JM_BENCH_CALL);
      double sec = min_sec (t_dm[k], ITERATIONS);
      printf ("  %-18s %8.3f ms/burst  %7.2f ns/sample  %7.1f bursts/s\n",
              rname[k], sec * 1e3, sec / (double)n * 1e9, 1.0 / sec);
      dp_burst_demod_destroy (d);
    }

  printf (
      "\n  A burst is %zu samples (%.2f ms at %.0f MHz chip rate), so the\n"
      "  ns/sample column says whether a demodulator keeps up with the\n"
      "  stream feeding it and the bursts/s column says how many it can\n"
      "  retire. The chirp row costs %.2fx the offset one -- that is the\n"
      "  Doppler-rate search, and it is the price of admitting a moving\n"
      "  transmitter.\n",
      n_samples, (double)n_samples / CHIP_RATE / SPC * 1e3, CHIP_RATE / 1e6,
      min_sec (t_dm[1], ITERATIONS) / min_sec (t_dm[0], ITERATIONS));

  (void)sink;
  free (y);
  free (bits);
  jm_bench_write_json (&_bench, "burst_demod");
  return 0;
}

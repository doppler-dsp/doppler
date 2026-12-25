/**
 * cellular_downlink_demo.c -- an LTE and an NR downlink radio frame, and
 * one payload symbol read back out of each.
 *
 * The lifecycle a caller manages:
 *
 *   1. dp_cellular_create()          the carrier: standard, resource
 *                                    blocks, cell id, constellation; 0 for
 *                                    a size argument is the standard's
 *                                    default, and a refusal says why
 *   2. data_bits, n_points,          read from the state: the bits a frame
 *      frame_len                     takes, the points they map to, and the
 *                                    samples out. The CALLER allocates.
 *   3. dp_cellular_points(),         the constellation points in layout
 *      dp_cellular_frame()           order, and the frame's samples
 *   4. dp_cellular_destroy()         frees the carrier, never the caller's
 *                                    buffers
 *
 * The frame is 10 ms at fs = n_fft * 15 kHz, scaled so each occupied
 * element has unit power on average, so the frame's power is near 1. A forward
 * transform of one symbol's body, its prefix dropped and divided by n_fft /
 * sqrt(occupied), returns the grid: on the symbol after the control region,
 * the payload points, in order. That is checked here, and the demo exits
 * non-zero if it fails.
 *
 * Build and run:
 *   make build
 *   ./build/native/examples/cellular_downlink_demo
 */
#include "doppler/cellular/cellular_core.h"
#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Largest error between the grid of symbol `l` and `want`, over the
   occupied subcarriers: LTE's skip DC, NR's take it. A direct DFT, so the
   demo needs no transform object. */
static double
symbol_error (const dp_cellular_state_t *d, const float _Complex *x,
              unsigned l, const float _Complex *want)
{
  const unsigned n = d->n_fft, cl = 5u * n / 64u, cs = 9u * n / 128u;
  size_t         at = 0;
  for (unsigned j = 0; j < l; j++)
    at += (j % 7u ? cs : cl) + n;
  at += l % 7u ? cs : cl;
  const int half  = (int)d->n_occ / 2;
  double    worst = 0.0;
  for (int i = 0; i < (int)d->n_occ; i++)
    {
      int k = i - half;
      if (d->standard == DP_CELLULAR_LTE && k >= 0)
        k++; /* LTE's DC is empty */
      double _Complex s = 0.0;
      for (unsigned m = 0; m < n; m++)
        s += x[at + m] * cexp (-2.0 * I * M_PI * k * (double)m / n);
      s *= sqrt ((double)d->n_occ) / n;
      const double e = cabs (s - want[i]);
      worst          = e > worst || isnan (e) ? e : worst;
    }
  return worst;
}

static int
run (int standard, uint32_t n_rb, const char *name)
{
  const char          *why = NULL;
  dp_cellular_state_t *d   = dp_cellular_create (
      standard, n_rb, 1u, DP_CELLULAR_QAM64, 0u, 1u, 0u, &why);
  if (!d)
    {
      fprintf (stderr, "%s refused: %s\n", name, why);
      return 1;
    }
  uint8_t        *bits = malloc (d->data_bits);
  float _Complex *pts  = malloc (d->n_points * sizeof *pts);
  float _Complex *x    = malloc (d->frame_len * sizeof *x);
  if (!bits || !pts || !x)
    return 1;
  uint32_t r = 2463534242u; /* xorshift32: payload bits */
  for (size_t j = 0; j < d->data_bits; j++)
    {
      r ^= r << 13;
      r ^= r >> 17;
      r ^= r << 5;
      bits[j] = (uint8_t)(r & 1u);
    }
  if (dp_cellular_points (d, bits, d->data_bits, pts, d->n_points, &why) < 0
      || dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len, &why) < 0)
    {
      fprintf (stderr, "%s: %s\n", name, why);
      return 1;
    }
  double power = 0.0;
  for (size_t j = 0; j < d->frame_len; j++)
    power += crealf (x[j] * conjf (x[j]));
  power /= (double)d->frame_len;
  /* One control symbol, so symbol 1 is all payload (LTE's CRS is on
     symbols 0 and 4 of a slot). Its points follow symbol 0's, which are
     the control symbol's elements that are not fixed: the layout's kinds
     count them. */
  size_t first = 0;
  for (size_t i = 0; i < d->n_occ; i++)
    first += d->kind[i] != DP_CELLULAR_RE_FIXED;
  const double err = symbol_error (d, x, 1u, pts + first);
  printf ("%-4s %3u RB  n_fft %4u  fs %5.2f MHz  %6zu samples  "
          "%7zu bits  power %.3f  symbol 1 error %.1e\n",
          name, d->n_rb, d->n_fft, d->fs / 1e6, d->frame_len, d->data_bits,
          power, err);
  const int ok = d->frame_len == (size_t)lround (d->fs * 0.01) && err < 1e-4
                 && power > 0.95 && power < 1.05;
  free (bits);
  free (pts);
  free (x);
  dp_cellular_destroy (d);
  return !ok;
}

int
main (void)
{
  int bad
      = run (DP_CELLULAR_LTE, 25u, "LTE") | run (DP_CELLULAR_NR, 24u, "NR");

  /* A refusal names the argument: NR's SS/PBCH block is 20 RB. */
  const char *why = NULL;
  if (dp_cellular_create (DP_CELLULAR_NR, 15u, 0u, DP_CELLULAR_QPSK, 0u, 0u,
                          0u, &why)
      == NULL)
    printf ("NR at 15 RB refused: %s\n", why);
  else
    bad = 1;
  return bad;
}

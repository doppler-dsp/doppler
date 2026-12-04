/* test_dp_front.c -- dp_front_test.h against itself and against a closed
 * form that no receiver is in.
 *
 *   1. Blocks: a stream fed in blocks of several sizes is the stream fed
 *      whole, byte for byte, with and without the channel. Control: the
 *      same blocks with the average, or the channel, started again
 *      part-way must differ.
 *   2. Truth: dp_front_center() against a lone symbol's centroid, at
 *      symbol 40 and the last of 2,000, at -1, 0 and +1 ppm, on 64
 *      samples a symbol averaged by 8 and on 60 averaged by 7. The bound is
 *      1.59e-4 symbol, 1% of the 0.0159 symbol rms the RateSync harness
 *      judges: an offset moves an rms by at most its own size. Controls,
 *      each of which must miss the bound: the wrong sign of the clock
 *      offset, no clock offset, a center one generator sample out, and
 *      another samples a symbol.
 *      At 1 ppm a clock control moves by 1e-6 symbol a symbol, and must
 *      miss the bound even when the centroid is a whole bound out: that
 *      takes 2 * 1.59e-4 / 1e-6 = 318 symbols, so 2,000 is over six times
 *      that.
 *      `--full`, which ctest doesn't run, is 180,000 symbols, 60 s, and
 *      adds the points inside the range: -0.73, -0.31, +0.17 and +0.59
 *      ppm, and a symbol in the middle of the stream. Each is the same
 *      claim with the same controls. The centroid covers every starting
 *      generator sample, so it covers every start on one. These are the
 *      points tested, not every ppm or a finer start.
 *   3. Length: after the same 2,000 or 180,000 symbols the average's
 *      running sum reads silence as silence, to 1e-3 of the symbol
 *      amplitude, with the symbols and the clock offset there. Only
 *      `--full` gives its rounding a whole 60 s to build up: the short run
 *      holds the check and its control, not that length. Control: a
 *      dropped generator sample in the average's window must not read as
 *      silence.
 *
 * The centroid is sum(i x_i) / sum(x_i). Over ONE set of kept samples it is
 * the rectangle's center at any phase only when a symbol is a whole number
 * of them: then the two samples that hold its edges hold shares that add to
 * one, and their errors cancel. At 60 / 7 they don't, and it moves by up to
 * 1 / (8 w) kept samples, `w` of them a symbol: 1.7e-3 symbol, ten times the
 * bound. Over the `d` sets that start at 0 .. d - 1 together it is the
 * averaged pulse on every generator sample. A moving mean of `d` moves a
 * centroid by exactly (d - 1) / 2, whatever the pulse, so that one is used
 * at every rate. 64 / 8 is also held on one set. The channel's filter is
 * symmetric, so it does not move either.
 */
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "dp_front_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRUTH_BOUND 1.59e-4
#define SILENCE_BOUND 1e-3
#define NSYM_QUICK 2000u
#define NSYM_FULL 180000u
#define BLK ((size_t)1 << 16)

static float _Complex g_hi[BLK], g_work[BLK + 64], g_out[BLK];

static dp_wfm_synth_state_t *
synth (const float _Complex *sym, size_t nsym, int u)
{
  dp_wfm_synth_state_t *g = dp_xnn (
      dp_wfm_synth_create (WFM_SYNTH_SYMBOLS, 1.0, 0.0, WFM_SYNTH_SNR_CLEAN, 1,
                           1u, u, 7, 0, 0, 0.0));
  DP_CHECK (dp_wfm_synth_set_symbols (g, sym, nsym) == 0);
  return g;
}

/* ── 1. blocks ────────────────────────────────────────────────────────── */

/* `nh` samples in blocks of `blk`. `cut`: 1 starts the average again after
   the first block, 2 the channel. Returns the kept count. */
static size_t
in_blocks (const float _Complex *x, size_t nh, size_t blk, double ppm,
           int chan, int cut, float _Complex *out, size_t cap)
{
  dp_doppler_channel_state_t *ch
      = chan ? dp_xnn (dp_doppler_channel_create (64.0, 0.0, ppm, 0.0)) : NULL;
  dp_front_t f;
  dp_front_init (&f, ch, 8, 3, 1);
  size_t n = 0;
  for (size_t i = 0; i < nh; i += blk)
    {
      size_t b = nh - i < blk ? nh - i : blk;
      n += dp_front_feed (&f, x + i, b, g_work, BLK + 64, out + n, cap - n);
      if (i == 0 && cut == 1)
        dp_boxcar_init (&f.bx, f.d, 1.0);
      if (i == 0 && cut == 2)
        dp_doppler_channel_reset (ch);
    }
  DP_CHECK (!f.bad);
  dp_doppler_channel_destroy (ch);
  return n;
}

static void
test_blocks (void)
{
  enum
  {
    NS = 900
  };
  const size_t nh = (size_t)NS * 64u;
  float _Complex sym[NS];
  uint32_t rng = 20251201u;
  for (int k = 0; k < NS; k++)
    sym[k] = dp_uni (&rng) < 0.5 ? -1.0f : 1.0f;
  float _Complex       *x = dp_xnn (malloc (nh * sizeof *x));
  float _Complex       *a = dp_xnn (malloc (nh * sizeof *a));
  float _Complex       *b = dp_xnn (malloc (nh * sizeof *b));
  dp_wfm_synth_state_t *g = synth (sym, NS, 64);
  dp_wfm_synth_steps (g, x, nh);
  dp_wfm_synth_destroy (g);

  const size_t blks[] = { 1, 7, 64, 1000, 4096, 50001 };
  for (int chan = 0; chan < 2; chan++)
    for (int s = -1; s <= 1; s += 2)
      {
        const double ppm = (double)s;
        size_t       na  = in_blocks (x, nh, nh, ppm, chan, 0, a, nh);
        DP_CHECK (na > (size_t)NS * 8u - 16u);
        for (size_t i = 0; i < sizeof blks / sizeof *blks; i++)
          {
            size_t nb = in_blocks (x, nh, blks[i], ppm, chan, 0, b, nh);
            DP_CHECK (nb == na && memcmp (a, b, na * sizeof *a) == 0);
          }
        size_t nc = in_blocks (x, nh, 1001, ppm, chan, 1, b, nh);
        DP_CHECK (nc != na || memcmp (a, b, na * sizeof *a) != 0);
        if (chan)
          {
            nc = in_blocks (x, nh, 1001, ppm, chan, 2, b, nh);
            DP_CHECK (nc != na || memcmp (a, b, na * sizeof *a) != 0);
          }
      }

  /* a short output buffer is reported, not truncated in silence */
  dp_front_t f;
  dp_front_init (&f, NULL, 8, 0, 1);
  (void)dp_front_feed (&f, x, 4096, NULL, 0, b, 10);
  DP_CHECK (f.bad);
  free (x);
  free (a);
  free (b);
}

/* ── 2. truth ─────────────────────────────────────────────────────────── */

#define DMAX 8u

/* The centroid of a lone symbol `k`, from the stream up to `k + 8`, in
   averaged generator samples, over the sets of kept samples that start at
   `o0 .. o1 - 1`. The channel runs once and each set has its own average. */
static double
centroid (size_t k, int u, size_t d, size_t o0, size_t o1, int chan,
          double ppm)
{
  static float _Complex mid[BLK + 64];
  const size_t    nsym    = k + 8u;
  float _Complex *sym     = dp_xnn (calloc (nsym, sizeof *sym));
  sym[k]                  = 1.0f;
  dp_wfm_synth_state_t *g = synth (sym, nsym, u);
  free (sym);
  dp_doppler_channel_state_t *ch
      = chan ? dp_xnn (dp_doppler_channel_create ((double)u, 0.0, ppm, 0.0))
             : NULL;
  dp_front_t pass, set[DMAX];
  size_t     done[DMAX] = { 0 };
  dp_front_init (&pass, ch, 1, 0, 0);
  for (size_t o = o0; o < o1; o++)
    dp_front_init (&set[o], NULL, d, o, 1);
  /* about the truth's neighbourhood, so the sums keep their digits eleven
     million samples in */
  const long base
      = lround (dp_front_center (k, (size_t)u, d, 0, 1, ch, ppm) * (double)d);
  double s0 = 0.0, s1 = 0.0;
  size_t left = nsym * (size_t)u;
  while (left)
    {
      size_t b = left < BLK ? left : BLK;
      dp_wfm_synth_steps (g, g_hi, b);
      size_t nm
          = dp_front_feed (&pass, g_hi, b, g_work, BLK + 64, mid, BLK + 64);
      for (size_t o = o0; o < o1; o++)
        {
          size_t n = dp_front_feed (&set[o], mid, nm, NULL, 0, g_out, BLK);
          for (size_t i = 0; i < n; i++)
            {
              const double v = (double)crealf (g_out[i]);
              const long   r = (long)(o + (done[o] + i) * d) - base;
              s0 += v;
              s1 += v * (double)r;
            }
          done[o] += n;
        }
      left -= b;
    }
  DP_CHECK (!pass.bad);
  for (size_t o = o0; o < o1; o++)
    DP_CHECK (!set[o].bad);
  dp_wfm_synth_destroy (g);
  dp_doppler_channel_destroy (ch);
  DP_CHECK (s0 > 1.0);
  return (double)base + s1 / s0;
}

static void
test_truth (int full)
{
  const struct
  {
    int    u;
    size_t d;
  } rate[]                        = { { 64, 8 }, { 60, 7 } };
  static const double quick_ppm[] = { -1.0, 0.0, 1.0 };
  static const double full_ppm[]
      = { -1.0, -0.73, -0.31, 0.0, 0.17, 0.59, 1.0 };
  static const size_t quick_k[] = { 40u, NSYM_QUICK - 1u };
  static const size_t full_k[]  = { 40u, NSYM_FULL / 2u, NSYM_FULL - 1u };
  const double       *ppms      = full ? full_ppm : quick_ppm;
  const size_t       *ks        = full ? full_k : quick_k;
  const size_t        np        = full ? sizeof full_ppm / sizeof *full_ppm
                                       : sizeof quick_ppm / sizeof *quick_ppm;
  const size_t        nk        = full ? sizeof full_k / sizeof *full_k
                                       : sizeof quick_k / sizeof *quick_k;
  double              worst     = 0.0;
  for (size_t r = 0; r < 2; r++)
    for (size_t ki = 0; ki < nk; ki++)
      for (size_t pi = 0; pi < np; pi++)
        {
          const int    u = rate[r].u;
          const size_t d = rate[r].d, k = ks[ki], uz = (size_t)u;
          const double ppm = ppms[pi];
          dp_doppler_channel_state_t *ch
              = dp_xnn (dp_doppler_channel_create ((double)u, 0.0, ppm, 0.0));
          const double c = centroid (k, u, d, 0, d, 1, ppm);
          const double t
              = dp_front_center (k, uz, d, 0, 1, ch, ppm) * (double)d;
          const double e = fabs (c - t) / (double)u;
          if (e > worst)
            worst = e;
          if (e > TRUTH_BOUND)
            DP_TEST_ERR ("  u %d d %zu k %zu ppm %+g: %.3e symbols\n", u, d, k,
                         ppm, e);
          DP_CHECK (e <= TRUTH_BOUND);

          /* every starting sample names the same instant */
          for (size_t o = 1; o < d; o++)
            {
              const double to
                  = dp_front_center (k, uz, d, o, 1, ch, ppm) * (double)d
                    + (double)o;
              DP_CHECK (fabs (to - t) < 1e-6);
            }

          /* the controls, each the same claim with one thing wrong */
          if (ppm != 0.0 && ki + 1 == nk)
            {
              const double sg
                  = dp_front_center (k, uz, d, 0, 1, ch, -ppm) * (double)d;
              const double no
                  = dp_front_center (k, uz, d, 0, 1, ch, 0.0) * (double)d;
              DP_CHECK (fabs (c - sg) / (double)u > TRUTH_BOUND);
              DP_CHECK (fabs (c - no) / (double)u > TRUTH_BOUND);
            }
          DP_CHECK (fabs (c - (t + 1.0)) / (double)u > TRUTH_BOUND);
          DP_CHECK (fabs (c - (t - 1.0)) / (double)u > TRUTH_BOUND);
          const double rt
              = dp_front_center (k, uz + 1u, d, 0, 1, ch, ppm) * (double)d;
          DP_CHECK (fabs (c - rt) / (double)u > TRUTH_BOUND);
          dp_doppler_channel_destroy (ch);
        }
  printf ("  truth: worst error %.3e symbols (bound %.2e), %zu points\n",
          worst, TRUTH_BOUND, 2u * nk * np);

  /* 64 / 8 on one set of kept samples, through the channel and without it */
  for (int chan = 0; chan < 2; chan++)
    for (size_t o = 0; o < 8; o++)
      {
        dp_doppler_channel_state_t *ch
            = chan ? dp_xnn (dp_doppler_channel_create (64.0, 0.0, 1.0, 0.0))
                   : NULL;
        const double c = centroid (40u, 64, 8, o, o + 1u, chan, 1.0);
        const double t
            = dp_front_center (40u, 64, 8, o, 1, ch, 1.0) * 8.0 + (double)o;
        DP_CHECK (fabs (c - t) / 64.0 <= TRUTH_BOUND);
        dp_doppler_channel_destroy (ch);
      }
  /* and why 60 / 7 isn't: one set there misses by more than the bound */
  {
    const double c = centroid (40u, 60, 7, 5, 6, 0, 0.0);
    const double t = dp_front_center (40u, 60, 7, 5, 1, NULL, 0.0) * 7.0 + 5.0;
    DP_CHECK (fabs (c - t) / 60.0 > TRUTH_BOUND);
  }
}

/* ── 3. length ────────────────────────────────────────────────────────── */

/* `nrand` random symbols at `ppm`, then 64 of silence: the largest kept
   sample over the last 32. `drop` clears one ring entry without the sum. */
static double
after_silence (size_t nrand, double ppm, int drop)
{
  const size_t    nsym = nrand + 64u;
  float _Complex *sym  = dp_xnn (calloc (nsym, sizeof *sym));
  uint32_t        rng  = 20251202u;
  for (size_t k = 0; k < nrand; k++)
    sym[k] = dp_uni (&rng) < 0.5 ? -1.0f : 1.0f;
  dp_wfm_synth_state_t *g = synth (sym, nsym, 64);
  free (sym);
  dp_doppler_channel_state_t *ch
      = dp_xnn (dp_doppler_channel_create (64.0, 0.0, ppm, 0.0));
  dp_front_t f;
  dp_front_init (&f, ch, 8, 0, 1);
  const size_t tail = (nsym - 32u) * 8u;
  size_t       done = 0, left = nsym * 64u;
  double       mx = 0.0;
  while (left)
    {
      size_t b = left < BLK ? left : BLK;
      dp_wfm_synth_steps (g, g_hi, b);
      size_t n = dp_front_feed (&f, g_hi, b, g_work, BLK + 64, g_out, BLK);
      for (size_t i = 0; i < n; i++)
        if (done + i >= tail && cabsf (g_out[i]) > mx)
          mx = cabsf (g_out[i]);
      done += n;
      left -= b;
      if (drop && done > 1000u)
        {
          f.bx.ring[0] = 0.0f;
          drop         = 0;
        }
    }
  DP_CHECK (!f.bad && done > tail + 100u);
  dp_wfm_synth_destroy (g);
  dp_doppler_channel_destroy (ch);
  return mx;
}

static void
test_length (int full)
{
  const size_t nrand = full ? NSYM_FULL : NSYM_QUICK;
  for (int p = -1; p <= 1; p += 2)
    {
      const double q = after_silence (nrand, (double)p, 0);
      printf (
          "  length: %zu symbols, %+d ppm, silence reads %.3e (bound %.0e)\n",
          nrand, p, q, SILENCE_BOUND);
      DP_CHECK (q <= SILENCE_BOUND);
    }
  DP_CHECK (after_silence (nrand, 1.0, 1) > SILENCE_BOUND);
}

int
main (int argc, char **argv)
{
  const int full = argc > 1 && strcmp (argv[1], "--full") == 0;
  test_blocks ();
  test_truth (full);
  test_length (full);
  DP_TEST_END ("test_dp_front");
}

/**
 * @file wlan_tx_quality.c
 * @brief Transmit quality of the 802.11 non-HT PPDU against window and
 *        oversampling: the spectrum at 11, 20 and 30 MHz, the error the window
 *        adds to a symbol body, the L-LTF's spectral flatness (17.3.9.7.3)
 *        and PAPR (docs/design/wlan.md section 7, its fourth proof, and
 *        section 8).
 *
 * Every PPDU is the library's own (dp_wlan_ppdu, the standard tables, seeded
 * PSDUs); every spectrum is the library's PSD kernel (Hann, periodic); every
 * transform is the library's fft. The harness renders nothing itself.
 *
 * MASK. A Welch average of Hann frames of 512 M samples (bins of 39.0625
 * kHz at fs = 20 M MHz), zero-padded 8 times (bins of 4.88 kHz), hop 256 M,
 * taken only INSIDE one PPDU's SIGNAL and
 * Data samples: a frame never crosses from one PPDU to the next, because that
 * join is a cut no window smooths, and once per PPDU it would set the skirt
 * the windowed rows are trying to read. The 100 kHz resolution bandwidth is
 * realized by INTEGRATING: the level at f is the sum of the averaged padded
 * bins whose centres lie within 50 kHz of f (20 bins, 97.7 kHz realized, a
 * power-of-two transform cannot land on 100 kHz exactly at these rates; the
 * harness prints the width), against the largest such sum whose
 * centre is in band (|f| < 8.2 MHz). The Hann kernel's own 58.6 kHz ENBW
 * smears that rectangle by under a bin. A level is dBr against the in-band
 * peak. The references it is compared with, -20, -28 and -40 dBr at 11, 20
 * and 30 MHz, are not checked against IEEE's text, and three frequencies
 * aren't a mask, so no row here is a mask result. A second row per
 * configuration takes the frames over the whole PPDU (preamble included) for
 * comparison.
 *
 * The standard error of one level, in dB, for K frames of 50% overlapped
 * Hann (Welch 1967; the overlap correlation of Hann at half a frame is
 * rho = 1/6, so the variance is (1 + 2 rho^2) / K of one periodogram's), not
 * crediting the integration over bins:
 *   se_db = (10 / ln 10) * sqrt ((1 + 2 / 36) / K).
 * The harness prints K and se_db beside each level.
 *
 * EVM. Each SIGNAL and Data symbol's 64 M-sample transform, starting `start`
 * samples into the symbol (16 M: the last 64 M, a receiver's usual timing;
 * 8 M: eight 20 MHz samples early), is compared on its 52 occupied
 * subcarriers with the same transform of the UNWINDOWED render at the same
 * timing, so any known phase the timing puts on the grid cancels. Two checks:
 *   - exactness: for window <= start the bodies are the same samples, so the
 *     error is exactly zero;
 *   - Parseval: the unwindowed body is the IDFT of its grid, all its energy
 *     on the occupied subcarriers, so the occupied-subcarrier error is at
 *     most the time-domain error energy over the same samples:
 *     EVM^2 <= sum |x_w - x_0|^2 / sum |x_0|^2, exactly.
 * The expectation printed beside it, EVM^2 = 2 sum_{j=start}^{w-1} fall_j^2
 * / (64 M), assumes independent unit-power symbols (the prediction).
 *
 * FLATNESS. The L-LTF's second long symbol, transformed: each occupied
 * subcarrier's power in dB against the mean. Printed, not asserted.
 *
 * PAPR. Per Data symbol body (64 M samples): the fraction above 6, 8, 10 and
 * 12 dB with a Wilson 95% interval. Printed, not asserted.
 *
 *   wlan_tx_quality --instrument  the estimator's own checks alone: spectra
 *                                made here, and a tone. No PPDU.
 *   wlan_tx_quality              the full sweep, printed
 *   wlan_tx_quality --emit       the full sweep as CSV blocks
 *   wlan_tx_quality --check      the subset ctest runs (M = 4, w in {0, 8,
 *                                16, 32} for the EVM checks; the mask at
 *                                w = 0 and 2 M over two PPDUs, with the
 *                                fast pin below)
 *   wlan_tx_quality --check --emit
 */
#include "doppler/fft/fft_core.h"
#include "doppler/psd/psd_core.h"
#include "doppler/wlan/wlan_core.h"
#include "dp_rng_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include "dp_wlan_ref_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PSDU_LEN 4095u

typedef float _Complex cf;

static int emit_csv;

/* The PSDU and scrambler state of the last ppdu(), for the reference. */
static uint8_t  last_psdu[PSDU_LEN];
static unsigned last_state;

/* One PPDU of PSDU_LEN seeded octets at rate r, window w, oversample m. */
static cf *
ppdu (const dp_wlan_rate_t *r, unsigned w, unsigned m, uint32_t seed,
      size_t *n_out, size_t *n_sym)
{
  for (size_t i = 0; i < PSDU_LEN; i++)
    last_psdu[i] = (uint8_t)(dp_xs32 (&seed) >> 24);
  last_state     = 1u + seed % 127u;
  *n_sym         = dp_wlan_rate_n_sym (r, PSDU_LEN);
  const size_t n = dp_wlan_ppdu_len (*n_sym, w, m);
  cf          *x = malloc (n * sizeof *x);
  if (!x
      || dp_wlan_ppdu (dp_wlan_tables_standard (), r, last_psdu, PSDU_LEN,
                       (uint8_t)last_state, w, m, x, n)
             != n)
    {
      fprintf (stderr, "wlan_tx_quality: render refused (w %u, M %u)\n", w, m);
      exit (2);
    }
  *n_out = n;
  return x;
}

/* ── the levels at 11, 20 and 30 MHz ─────────────────────────────── */

typedef struct
{
  double rbw_hz;   /* the integrated width actually realized */
  double level[3]; /* dBr at 11, 20, 30 MHz: the larger of the two sides */
  double peak_over_mean_db;
  size_t frames;
} mask_t;

static mask_t
mask_levels (const dp_wlan_rate_t *r, unsigned m, unsigned w, unsigned ppdus,
             int whole)
{
  const size_t    n = 512u * m, hop = n / 2u;
  dp_psd_kernel_t k;
  if (dp_psd_kernel_init (&k, n, DP_PSD_WINDOW_HANN, 0.0f, 8, 1.0) != DP_OK)
    exit (2);
  const size_t nfft = k.nfft;
  double      *avg  = calloc (nfft, sizeof *avg);
  float       *lin  = malloc (nfft * sizeof *lin);
  mask_t       out  = { 0, { 0, 0, 0 }, 0, 0 };
  for (unsigned p = 0; p < ppdus; p++)
    {
      size_t       len, n_sym;
      cf          *x = ppdu (r, w, m, 1000u + p, &len, &n_sym);
      const size_t a = whole ? 0 : (size_t)m * 320u;
      const size_t b = (size_t)m * (400u + 80u * n_sym);
      for (size_t s = a; s + n <= b; s += hop)
        {
          dp_psd_frame_linear (&k, x + s, lin);
          for (size_t i = 0; i < nfft; i++)
            avg[i] += lin[i];
          out.frames++;
        }
      free (x);
    }
  /* bin i is (i - nfft/2) * fs / nfft; integrate 100 kHz around f */
  const double fs = 20e6 * m, df = fs / (double)nfft;
  double       peak = 0, mean = 0;
  size_t       n_in = 0;
  const long   half = lround (50e3 / df);
  for (long c = -(long)(8.2e6 / df); c <= (long)(8.2e6 / df); c++)
    {
      double band = 0;
      for (long j = c - half; j < c + half; j++)
        band += avg[(size_t)(j + (long)nfft / 2)];
      if (band > peak)
        peak = band;
      mean += avg[(size_t)(c + (long)nfft / 2)];
      n_in++;
    }
  mean                      = mean / (double)n_in * (double)(2 * half);
  out.rbw_hz                = (double)(2 * half) * df;
  out.peak_over_mean_db     = 10.0 * log10 (peak / mean);
  static const double fz[3] = { 11e6, 20e6, 30e6 };
  for (int q = 0; q < 3; q++)
    {
      double worst = 0;
      for (int side = -1; side <= 1; side += 2)
        {
          const long c    = lround (side * fz[q] / df);
          double     band = 0;
          for (long j = c - half; j < c + half; j++)
            band += avg[(size_t)(j + (long)nfft / 2)];
          if (band > worst)
            worst = band;
        }
      out.level[q] = 10.0 * log10 (worst / peak);
    }
  free (avg);
  free (lin);
  dp_psd_kernel_free (&k);
  return out;
}

/* ── two published masks, over every offset ───────────────────────────────

   ITU-R M.1450-4, figure 1, and ETSI TS 101 475 V1.3.1 (HIPERLAN/2),
   5.8.2.2 and figure 18, draw one shape: straight lines in dB through 0 at
   9 MHz, -20 at 11, -28 at 20 and -40 at 30, and flat past it, relative to
   the highest level measured the same way. They differ in the resolution
   bandwidth: 100 kHz and 1 MHz. Both ask for a 30 kHz video bandwidth,
   which is NOT matched here: a mean of frames' power isn't a video filter,
   and the resolution filter is a rectangle of bins, not an analyzer's. So a
   margin below is this estimator's against a named mask. It is not a pass
   of either document, nor anything about IEEE 802.11.

   Two windows, and they aren't one another. The OFDM window is part of the
   signal (dp_wlan_window_standard()). The ANALYSIS window is Hann, periodic,
   and belongs to the estimator; analysis_checks() shows what it leaks. */
typedef struct
{
  double *p; /* mean power a bin, DC at nfft / 2 */
  size_t  nfft;
  size_t  frames;
  double  df; /* Hz a bin                          */
} spec_t;

static double
public_mask_db (double f)
{
  static const double fx[4] = { 9e6, 11e6, 20e6, 30e6 };
  static const double db[4] = { 0.0, -20.0, -28.0, -40.0 };
  f                         = fabs (f);
  if (f <= fx[0])
    return db[0];
  for (int i = 0; i < 3; i++)
    if (f <= fx[i + 1])
      return db[i] + (db[i + 1] - db[i]) * (f - fx[i]) / (fx[i + 1] - fx[i]);
  return db[3];
}

static int
spec_open_n (spec_t *s, dp_psd_kernel_t *k, unsigned m, int window, size_t n)
{
  if (dp_psd_kernel_init (k, n, window, 0.0f, 8, 1.0) != DP_OK)
    return 0;
  s->nfft   = k->nfft;
  s->frames = 0;
  s->df     = 20e6 * m / (double)k->nfft;
  s->p      = calloc (k->nfft, sizeof *s->p);
  return s->p != NULL;
}

static int
spec_open (spec_t *s, dp_psd_kernel_t *k, unsigned m, int window)
{
  return spec_open_n (s, k, m, window, 512u * m);
}

/* Frames of x[0 .. n), half overlapped, all of them inside it. */
static void
spec_add (spec_t *s, dp_psd_kernel_t *k, const cf *x, size_t n)
{
  float *lin = malloc (s->nfft * sizeof *lin);
  if (!lin)
    exit (2);
  for (size_t a = 0; a + k->n <= n; a += k->n / 2u)
    {
      dp_psd_frame_linear (k, x + a, lin);
      for (size_t i = 0; i < s->nfft; i++)
        s->p[i] += lin[i];
      s->frames++;
    }
  free (lin);
}

/* band[c], the power of bins c - half .. c + half - 1, for every c whose band
   is inside the spectrum; 0 elsewhere. */
static double *
band_sums (const spec_t *s, long half)
{
  double *band = calloc (s->nfft, sizeof *band);
  double  sum  = 0;
  if (!band)
    exit (2);
  for (long i = 0; i < 2 * half; i++)
    sum += s->p[i];
  for (long c = half; c + half <= (long)s->nfft; c++)
    {
      band[c] = sum;
      if (c + half < (long)s->nfft)
        sum += s->p[c + half] - s->p[c - half];
    }
  return band;
}

/* The least margin, in dB, under the mask with a resolution bandwidth of
   `rbw` Hz, at every bin past +-9 MHz whose band is inside the spectrum, on
   both sides; `*at` is where, Hz, and `*to` the highest offset judged.

   The reference is the highest band within +-9 MHz, as the two documents
   have it. A maximum over a noisy estimate reads high, which lowers every
   level and makes a margin look larger. So `by_mean` takes the mean power
   over +-8.125 MHz, the outermost carriers' centers, in the same bandwidth.
   It isn't a maximum that was picked. Neither reference is always the
   higher: a few narrow lines can put the mean above the highest band. A
   PASS needs both, so adding this one can't turn a FAIL or an UNDECIDED into
   a PASS. The dip at DC is in the mean, and can only lower it. */
static double
mask_margin_db (const spec_t *s, double rbw, int by_mean, double *at,
                double *to)
{
  const long half = lround (0.5 * rbw / s->df), mid = (long)s->nfft / 2;
  double    *band = band_sums (s, half);
  double     ref = 0, mean = 0, worst = INFINITY;
  size_t     n_mean = 0;
  for (long c = half; c + half <= (long)s->nfft; c++)
    {
      const double f = fabs ((double)(c - mid) * s->df);
      if (f <= 9e6)
        ref = fmax (ref, band[c]);
      if (f <= 26.0 * 312.5e3)
        {
          mean += s->p[c];
          n_mean++;
        }
    }
  if (by_mean)
    ref = mean / (double)n_mean * (double)(2 * half);
  *at = *to = 0;
  for (long c = half; c + half <= (long)s->nfft; c++)
    {
      const double f = (double)(c - mid) * s->df;
      if (fabs (f) <= 9e6)
        continue;
      *to             = fmax (*to, fabs (f));
      const double lv = band[c] > 0 ? 10.0 * log10 (band[c] / ref) : -999.0;
      if (public_mask_db (f) - lv < worst)
        {
          worst = public_mask_db (f) - lv;
          *at   = f;
        }
    }
  free (band);
  return worst;
}

/* This estimator's comparison with a named mask, and not a pass of the
   document that draws it. Each margin has to clear three standard errors.
   `se` is one band's. The mean's is no larger, however its bins are
   correlated, and whether the two are independent isn't known, so for the
   mean they are added. A failure against the mean alone is UNDECIDED: the
   peak's upward bias may be all that puts the levels under the mask. */
typedef enum
{
  V_PASS,
  V_UNDECIDED,
  V_FAIL
} verdict_t;

static verdict_t
mask_verdict (double peak_db, double mean_db, double se)
{
  if (!(peak_db >= 3.0 * se))
    return V_FAIL;
  return mean_db >= 3.0 * (se + se) ? V_PASS : V_UNDECIDED;
}

/* The mask's lowest value over the judged bands that hold bin `b`. */
static double
line_limit_db (const spec_t *s, long half, long b)
{
  const long mid = (long)s->nfft / 2;
  double     lim = 0;
  for (long c = b - half + 1; c <= b + half; c++)
    if (fabs ((double)c * s->df) > 9e6 && c + mid >= half
        && c + mid + half <= (long)s->nfft)
      lim = fmin (lim, public_mask_db ((double)c * s->df));
  return lim;
}

/* How many of the judged offsets read above 10 dB under the mask, relative
   to the highest band: the rule for what one tone may leak. `thr[c]` is that
   level as a power ratio, and 0 where nothing is judged. */
static size_t
leak_over (const spec_t *s, long half, const double *thr)
{
  double *band = band_sums (s, half), top = 0;
  size_t  over = 0;
  for (size_t c = 0; c < s->nfft; c++)
    top = fmax (top, band[c]);
  for (size_t c = 0; c < s->nfft; c++)
    over += thr[c] > 0 && band[c] > thr[c] * top;
  free (band);
  return over;
}

/* The bandwidth that holds 99% of the power (EN 300 328 V2.2.2, 4.3.2.7.2),
   by leaving half a percent out on each side, which is our choice. */
static double
occupied_hz (const spec_t *s)
{
  double total = 0, run = 0;
  size_t lo = 0, hi = s->nfft - 1;
  for (size_t i = 0; i < s->nfft; i++)
    total += s->p[i];
  for (; run + s->p[lo] <= 0.005 * total; lo++)
    run += s->p[lo];
  for (run = 0; run + s->p[hi] <= 0.005 * total; hi--)
    run += s->p[hi];
  return (double)(hi - lo + 1) * s->df;
}

/* TS 101 475 V1.3.1, 5.8.2.3, HIPERLAN/2's: each of lines +-17 .. 26 within
   +2 and -4 dB of the mean of lines +-1 .. 16. `pw` is each line's power,
   index k + 26. */
static int
flat_ok (const double *pw)
{
  double mean = 0;
  for (int k = 1; k <= 16; k++)
    mean += (pw[26 + k] + pw[26 - k]) / 32.0;
  for (int k = 17; k <= 26; k++)
    for (int side = -1; side <= 1; side += 2)
      {
        const double d = 10.0 * log10 (pw[26 + side * k] / mean);
        if (!(d <= 2.0 && d >= -4.0))
          return 0;
      }
  return 1;
}

/* How wide a band of `rbw` Hz reads, at half power: a tone at DC, through
   Hann frames of `n` samples, and how far the band's center moves before it
   reads half. `*to` is the rectangle's realized width. */
static double
response_hz (unsigned m, size_t n, double rbw, double *to)
{
  spec_t          s;
  dp_psd_kernel_t k;
  cf             *one = malloc (2u * n * sizeof *one);
  if (!one || !spec_open_n (&s, &k, m, DP_PSD_WINDOW_HANN, n))
    exit (2);
  for (size_t i = 0; i < 2u * n; i++)
    one[i] = 1.0f;
  spec_add (&s, &k, one, 2u * n);
  const long half = lround (0.5 * rbw / s.df), mid = (long)s.nfft / 2;
  double     top = 0, wide = 0;
  for (int pass = 0; pass < 2; pass++)
    for (long c = -mid + half; c + half <= mid; c++)
      {
        double band = 0;
        for (long j = c - half; j < c + half; j++)
          band += s.p[j + mid];
        if (pass)
          wide += band >= 0.5 * top ? s.df : 0.0;
        else
          top = fmax (top, band);
      }
  *to = 2.0 * (double)half * s.df;
  free (s.p);
  free (one);
  dp_psd_kernel_free (&k);
  return wide;
}

/* The instrument, before any PPDU. Spectra made here, whose answers are
   known, and a tone through the same frames. None of it is a WLAN signal. */
static void
analysis_checks (int every)
{
  static const double rbws[2] = { 100e3, 1e6 };
  const unsigned      m       = 4;
  for (int r = 0; r < 2; r++)
    {
      /* A band's width is its RBW only while the window's main lobe is
         narrower than the rectangle: then half power falls on its edges. 5%
         is our own limit. CONTROL: frames so short that the lobe is wider
         than the RBW. */
      const size_t short_n = r ? 16u * m : 128u * m;
      double       set;
      for (int c = 0; c < 2; c++)
        {
          const size_t len   = c ? short_n : 512u * m;
          const double width = response_hz (m, len, rbws[r], &set);
          if (emit_csv)
            printf ("%s%zu,%.0f,%.0f\n",
                    r || c ? "" : "# response\nframe,rbw_hz,half_hz\n", len,
                    set, width);
          else
            printf ("  analysis frames of %5zu, RBW %4.0f kHz: half power "
                    "over %.1f kHz\n",
                    len, set / 1e3, width / 1e3);
          DP_CHECK_MSG ((fabs (width / set - 1.0) <= 0.05) == (c == 0),
                        "a band's half-power width is its RBW, and not with "
                        "frames too short for it");
        }
    }
  for (int r = 0; r < 2; r++)
    {
      spec_t          s;
      dp_psd_kernel_t k;
      double          at, to;
      if (!spec_open (&s, &k, m, DP_PSD_WINDOW_HANN))
        exit (2);
      const long mid  = (long)s.nfft / 2;
      const long half = lround (0.5 * rbws[r] / s.df);

      /* Flat in band, and one narrow line at an offset either side, on the
         points and between them. Every band that holds it is judged at its
         own center, so the line's limit is the lowest of theirs. 0.1 dB
         under it is under, and 0.1 dB over it isn't. */
      static const double fs_at[]
          = { 9.8e6, 11e6, 15.5e6, 20e6, 25.2e6, 30e6, 36e6 };
      for (size_t q = 0; q < sizeof fs_at / sizeof *fs_at; q++)
        for (int side = -1; side <= 1; side += 2)
          for (int over = 0; over <= 1; over++)
            {
              const long b   = side * lround (fs_at[q] / s.df);
              double     lim = 0;
              lim            = line_limit_db (&s, half, b);
              /* in band to 8.3 MHz, so no band past 9.0 + 0.5 MHz has any
                 of it but the first ones, whose limit is near 0 */
              for (long c = -mid; c < mid; c++)
                s.p[c + mid] = fabs ((double)c * s.df) < 8.3e6 ? 1.0 : 0.0;
              s.p[b + mid] = (double)(2 * half)
                             * pow (10.0, (lim + (over ? 0.1 : -0.1)) / 10.0);
              const double got = mask_margin_db (&s, rbws[r], 0, &at, &to);
              DP_CHECK_MSG ((got < 0.0) == over,
                            "a line just over the mask fails, and one just "
                            "under doesn't");
              DP_CHECK_MSG (!over || fabs (fabs (at) - fs_at[q]) <= rbws[r],
                            "and it is found where it is");
            }
      DP_CHECK_MSG (to > 39e6 && to < 40e6, "M = 4 is judged to 40 MHz");

      /* The verdict. A line 2 dB over the mask fails. One high bin in band
         then lifts the highest band by 4 dB, which hides the line from the
         peak reference and not from the mean: UNDECIDED. The bin moves the
         mean by less than 0.5 dB, so it can't change that check's result. */
      for (int side = -1; side <= 1; side += 2)
        {
          const long   b   = side * lround (15.5e6 / s.df);
          const double lim = line_limit_db (&s, half, b);
          double       pk[2], mn[2];
          for (long c = -mid; c < mid; c++)
            s.p[c + mid] = fabs ((double)c * s.df) < 8.3e6 ? 1.0 : 0.0;
          s.p[b + mid] = (double)(2 * half) * pow (10.0, (lim + 2.0) / 10.0);
          for (int bin = 0; bin <= 1; bin++)
            {
              if (bin)
                s.p[lround (3e6 / s.df) + mid]
                    += (pow (10.0, 0.4) - 1.0) * (double)(2 * half);
              pk[bin] = mask_margin_db (&s, rbws[r], 0, &at, &to);
              mn[bin] = mask_margin_db (&s, rbws[r], 1, &at, &to);
            }
          DP_CHECK_MSG (mask_verdict (pk[0], mn[0], 0.1) == V_FAIL,
                        "a line over the mask fails");
          DP_CHECK_MSG (pk[1] >= 0.3
                            && mask_verdict (pk[1], mn[1], 0.1) == V_UNDECIDED,
                        "one high bin in band passes the peak reference, and "
                        "the verdict is undecided");
          DP_CHECK_MSG (mn[0] < 0.0 && mn[1] < 0.0 && mn[1] - mn[0] < 0.5,
                        "and that bin doesn't move the mean enough to matter");
        }

      /* The analysis window: a tone at the top carrier, half a bin off, has
         to read 10 dB under the lowest limit at every offset from 11 MHz,
         CONTROL: no window (RECT) doesn't. It also has to read 10 dB
         under the mask at every offset judged. That rule's wrong cases are
         made here: one line 9 dB under the mask fails it, and one 11 dB
         under doesn't. They test the comparison, and not that it refuses a
         bad window. It is one tone, and not a bound on 52 together. */
      double *thr = calloc (s.nfft, sizeof *thr);
      if (!thr)
        exit (2);
      for (long c = -mid + half; c + half <= mid; c++)
        if (fabs ((double)c * s.df) > 9e6)
          thr[c + mid]
              = pow (10.0, (public_mask_db ((double)c * s.df) - 10.0) / 10.0);
      size_t wrong = 0, tried = 0;
      for (long c = -mid; c < mid; c++)
        s.p[c + mid] = 0.0;
      s.p[lround (26.0 * 312.5e3 / s.df) + mid] = 1.0;
      for (long b = -mid + half; b + half <= mid; b += every ? 1 : 64)
        {
          if (fabs ((double)b * s.df) <= 9e6)
            continue;
          const double lim = line_limit_db (&s, half, b);
          for (int under = 9; under <= 11; under += 2)
            {
              s.p[b + mid] = pow (10.0, (lim - under) / 10.0);
              wrong += (leak_over (&s, half, thr) > 0) != (under == 9);
              tried++;
            }
          s.p[b + mid] = 0.0;
        }
      if (!emit_csv)
        printf ("  leakage rule: %zu made lines, %zu judged wrongly\n", tried,
                wrong);
      DP_CHECK_MSG (tried > 100 && wrong == 0,
                    "a line 9 dB under the mask fails the leakage rule, and "
                    "one 11 dB under doesn't");
      static const int windows[2] = { DP_PSD_WINDOW_HANN, DP_PSD_WINDOW_RECT };
      const size_t     n          = 4096u * m;
      cf              *tone       = malloc (n * sizeof *tone);
      if (!tone)
        exit (2);
      for (int w = 0; w < 2; w++)
        {
          spec_t          t;
          dp_psd_kernel_t kt;
          if (!spec_open (&t, &kt, m, windows[w]))
            exit (2);
          const double f = (26.0 * 312.5e3 + 0.5 * 20e6 / 512.0) / (20e6 * m);
          for (size_t i = 0; i < n; i++)
            tone[i] = (cf)cexp (2.0 * M_PI * f * (double)i * I);
          spec_add (&t, &kt, tone, n);
          double peak = 0, leak = 0, room = INFINITY;
          for (long c = -mid + half; c + half <= mid; c++)
            {
              double band = 0;
              for (long j = c - half; j < c + half; j++)
                band += t.p[j + mid];
              peak = fmax (peak, band);
              if (fabs ((double)c * t.df) >= 11e6)
                leak = fmax (leak, band);
            }
          for (long c = -mid + half; c + half <= mid; c++)
            {
              const double f_c  = (double)c * t.df;
              double       band = 0;
              if (fabs (f_c) <= 9e6)
                continue;
              for (long j = c - half; j < c + half; j++)
                band += t.p[j + mid];
              room = fmin (room,
                           public_mask_db (f_c) - 10.0 * log10 (band / peak));
            }
          const double db = 10.0 * log10 (leak / peak);
          if (emit_csv)
            printf ("%s%s,%.0f,%.1f,%.1f\n",
                    r || w ? "" : "# leakage\nwindow,rbw_hz,leak_db,room_db\n",
                    w ? "rect" : "hann", rbws[r], db, room);
          else
            printf ("  analysis window %s, RBW %.0f kHz: a tone leaks "
                    "%.1f dB at most from 11 MHz, and is %.1f dB or more "
                    "under the mask past 9\n",
                    w ? "RECT" : "HANN", rbws[r] / 1e3, db, room);
          DP_CHECK_MSG ((db <= -50.0) == (w == 0),
                        "Hann leaks 10 dB less than the lowest limit, and no "
                        "window doesn't");
          /* No window meets this rule too, so it isn't the rule's wrong
             case: only the -50 dB above refuses it, from 11 MHz. */
          DP_CHECK_MSG (w || leak_over (&t, half, thr) == 0,
                        "a tone through Hann reads 10 dB under the mask "
                        "wherever it is judged");
          free (t.p);
          dp_psd_kernel_free (&kt);
        }
      free (tone);
      free (thr);

      /* the 99% bandwidth of a flat band of 1000 bins is 990 of them */
      for (long c = -mid; c < mid; c++)
        s.p[c + mid] = c >= -500 && c < 500 ? 1.0 : 0.0;
      DP_CHECK_MSG (fabs (occupied_hz (&s) / s.df - 990.0) <= 2.0,
                    "99% of a flat band");
      for (long c = -mid; c < mid; c++)
        s.p[c + mid] = c >= -600 && c < 600 ? 1.0 : 0.0;
      DP_CHECK_MSG (fabs (occupied_hz (&s) / s.df - 990.0) > 2.0,
                    "control: a wider band is wider");
      free (s.p);
      dp_psd_kernel_free (&k);
    }

  /* flatness: each edge of +2 and -4 dB, on the first and last outer line of
     each side, and an inner line isn't judged */
  static const double edge[4] = { 1.9, 2.1, -3.9, -4.1 };
  static const int    line[4] = { -26, -17, 17, 26 };
  for (int e = 0; e < 4; e++)
    for (int q = 0; q < 4; q++)
      {
        double pw[53];
        for (int i = 0; i < 53; i++)
          pw[i] = 1.0;
        DP_CHECK (flat_ok (pw));
        pw[26 + line[q]] = pow (10.0, edge[e] / 10.0);
        DP_CHECK_MSG (flat_ok (pw) == (e % 2 == 0),
                      "flatness just inside passes and just outside fails");
      }

  /* the verdict, either side of its 3 se for the peak and 6 se for the mean:
     each case has only one margin near its limit, or both just over */
  static const double ses[2] = { 0.05, 0.5 };
  for (int q = 0; q < 2; q++)
    {
      const double se = ses[q];
      DP_CHECK_MSG (mask_verdict (2.9 * se, 60.0 * se, se) == V_FAIL,
                    "a peak margin just under 3 standard errors fails");
      DP_CHECK_MSG (mask_verdict (3.1 * se, 5.9 * se, se) == V_UNDECIDED,
                    "a mean margin just under 6 is undecided");
      DP_CHECK_MSG (mask_verdict (3.1 * se, 6.1 * se, se) == V_PASS,
                    "margins just over both pass");
    }
}

/* What of each PPDU is measured. DATA is the claimed one: SIGNAL and Data,
   as they were rendered, every overlap in place, and neither of the burst's
   ends, so it says nothing about how a burst turns on or off, or about the
   preamble. BURST is all of it with silence either side, a comparison.
   CUT is the bad case: DATA with each symbol's overlap taken out and the
   rest joined, whose steps aren't in the signal. */
enum
{
  SPAN_DATA,
  SPAN_BURST,
  SPAN_CUT,
  N_SPANS
};

static void
spec_ppdus (spec_t *s, dp_psd_kernel_t *k, const dp_wlan_rate_t *r, unsigned m,
            unsigned w, unsigned ppdus, int span)
{
  for (unsigned p = 0; p < ppdus; p++)
    {
      size_t       len, n_sym;
      cf          *x = ppdu (r, w, m, 1000u + p, &len, &n_sym);
      const size_t a = (size_t)m * 320u, sym = (size_t)m * 80u;
      if (span == SPAN_DATA)
        spec_add (s, k, x + a, sym * (1u + n_sym));
      else if (span == SPAN_BURST)
        {
          cf *y = calloc (len + 2u * k->n, sizeof *y);
          if (!y)
            exit (2);
          memcpy (y + k->n, x, len * sizeof *x);
          spec_add (s, k, y, len + 2u * k->n);
          free (y);
        }
      else
        {
          const size_t keep = sym - dp_wlan_window_standard (m);
          cf          *y    = malloc (keep * (1u + n_sym) * sizeof *y);
          if (!y)
            exit (2);
          for (size_t q = 0; q <= n_sym; q++)
            memcpy (y + keep * q, x + a + sym * q + (sym - keep),
                    keep * sizeof *y);
          spec_add (s, k, y, keep * (1u + n_sym));
          free (y);
        }
      free (x);
    }
}

static void
public_masks (int check, unsigned ppdus)
{
  static const char *const span_name[N_SPANS] = { "data", "burst", "cut" };
  static const unsigned    ms[4]              = { 4, 1, 2, 8 };
  static const double      rbws[2]            = { 100e3, 1e6 };
  static const char *const named[2] = { "ITU-R M.1450-4", "TS 101 475" };
  if (emit_csv)
    printf ("# public_mask\nmbps,m,window_m,span,source,rbw_hz,frames,se_db,"
            "margin_db,mean_margin_db,verdict,at_hz,to_hz,occupied_hz\n");
  for (size_t i = 0; i < 8; i++)
    for (int im = 0; im < 4; im++)
      for (int iw = 0; iw < 2; iw++)
        for (int span = 0; span < N_SPANS; span++)
          {
            const dp_wlan_signal_rate_t *t
                = &dp_wlan_tables_standard ()->signal_rates[i];
            const unsigned m  = ms[im];
            const int      is = t->mbps == 54;
            /* 54 Mb/s: every M. The others: M = 4, claimed case alone. The
               cut is of the default window's overlaps, so it needs them. */
            if ((im && !is) || (!is && (iw || span != SPAN_DATA))
                || (check && (!is || im || iw || span == SPAN_BURST))
                || (span == SPAN_CUT && iw))
              continue;
            const unsigned  w = iw ? 0 : dp_wlan_window_standard (m);
            spec_t          s;
            dp_psd_kernel_t k;
            if (!spec_open (&s, &k, m, DP_PSD_WINDOW_HANN))
              exit (2);
            spec_ppdus (&s, &k, &t->rate, m, w, ppdus, span);
            const double se = 10.0 / log (10.0)
                              * sqrt ((1.0 + 2.0 / 36.0) / (double)s.frames);
            for (int r = 0; r < 2; r++)
              {
                static const char *const said[]
                    = { "PASS", "UNDECIDED", "FAIL" };
                double       at, to, at_m, to_m;
                const double margin
                    = mask_margin_db (&s, rbws[r], 0, &at, &to);
                const double by_mean
                    = mask_margin_db (&s, rbws[r], 1, &at_m, &to_m);
                /* A verdict needs all of the mask, so M >= 4, and it is
                   of the claimed case alone. */
                const char *verdict
                    = m >= 4 && !iw && span == SPAN_DATA
                          ? said[mask_verdict (margin, by_mean, se)]
                          : "none";
                const double realized
                    = 2.0 * (double)lround (0.5 * rbws[r] / s.df) * s.df;
                if (emit_csv)
                  printf ("%u,%u,%u,%s,%s,%.0f,%zu,%.3f,%.2f,%.2f,%s,%.0f,"
                          "%.0f,%.0f\n",
                          t->mbps, m, w / m, span_name[span], named[r],
                          realized, s.frames, se, margin, by_mean, verdict, at,
                          to, occupied_hz (&s));
                else
                  printf ("  %2u Mb/s M=%u w=%uM %-5s %-14s RBW %4.0f kHz: "
                          "margin %6.2f dB at %+6.2f MHz, to %5.2f MHz "
                          "(se %.2f), %6.2f by the mean: %s; 99%% in %.2f "
                          "MHz\n",
                          t->mbps, m, w / m, span_name[span], named[r],
                          realized / 1e3, margin, at / 1e6, to / 1e6, se,
                          by_mean, verdict, occupied_hz (&s) / 1e6);
                /* A regression limit on this estimator's margin, and not a
                   pass of the source's mask. */
                if (is && m == 4 && !iw && span == SPAN_DATA)
                  DP_CHECK_MSG (margin >= 3.0 * se,
                                "the default window's margin under a named "
                                "mask is at least three standard errors");
                if (m >= 4 && span == SPAN_CUT)
                  DP_CHECK_MSG (margin < 0.0,
                                "control: with the overlaps cut out, the "
                                "same span is over the mask");
              }
            free (s.p);
            dp_psd_kernel_free (&k);
          }
}

/* ── the EVM a window adds ──────────────────────────────────────────────── */

/* ── constellation error: the generator's share ───────────────────────────

   From Keysight 5988-3762, an application note with 802.11a's values and not
   IEEE's text: the limits (table 3.3.1, p. 36), an equalizer trained on the
   long training symbol (p. 36), and the average power of the ideal points
   actually sent (p. 35). A clean digital signal meets those limits easily.
   So this is the generator's share of a transmitter's error, and no check
   of a transmitter or of IEEE 802.11.

   OURS, and from no source: two PPDUs of 4,095 octets (one with --check),
   and every Data symbol. The points are known, from dp_wlan_ref_test.h's
   chain, and never the nearest. The equalizer is one gain a line, from both
   64 M blocks of the L-LTF at the Data's own FFT start. Nothing else is
   corrected: no timing, frequency, phase or gain, and no pilot tracking,
   because a correction can hide an error. Pilots have their own error.

   One wrong point in thousands can't move an average to a limit. So every
   SIGNAL and Data point must also be within a quarter of its constellation's
   smallest spacing of its known point, and every pilot within a quarter of
   the distance between +1 and -1. */
static const double EVM_LIMIT_DB[8] = { -5, -8, -10, -13, -16, -19, -22, -25 };

typedef struct
{
  size_t           n_pts, n_pil;
  double _Complex *eq, *raw; /* 48 points a symbol, SIGNAL first */
  double _Complex *pil;      /* 4 a symbol, equalized            */
} rx_t;

static int
is_pilot_line (int k)
{
  for (int i = 0; i < 4; i++)
    if (REF_PILOTS.k[i] == k)
      return 1;
  return 0;
}

/* The PPDU's points and pilots, each FFT `start` M samples into its symbol
   and the training's `eq_start` M (the same, but for the timing control). */
static rx_t
receive (const cf *x, unsigned m, size_t n_sym, unsigned start,
         unsigned eq_start)
{
  const size_t    nt = 64u * m, syms = 1u + n_sym;
  const double    scale = sqrt (52.0) / (double)nt;
  dp_fft_state_t *f     = dp_fft_create (nt, -1, 1);
  cf             *X     = malloc (nt * sizeof *X);
  double _Complex h[53] = { 0 };
  rx_t q                = { 48u * syms, 4u * syms, NULL, NULL, NULL };
  q.eq                  = malloc (q.n_pts * sizeof *q.eq);
  q.raw                 = malloc (q.n_pts * sizeof *q.raw);
  q.pil                 = malloc (q.n_pil * sizeof *q.pil);
  if (!f || !X || !q.eq || !q.raw || !q.pil)
    exit (2);
  for (size_t half = 0; half < 2; half++)
    {
      dp_fft_execute_cf32 (f, x + m * (176u + eq_start + 64u * half), nt, X,
                           nt);
      for (int k = -26; k <= 26; k++)
        if (k)
          h[k + 26] += 0.5
                       * (double _Complex)X[(size_t)((k + (int)nt) % (int)nt)]
                       / ETSI_SC[k + 26];
    }
  for (size_t s = 0; s < syms; s++)
    {
      size_t d = 0, np = 0;
      dp_fft_execute_cf32 (f, x + m * (320u + 80u * s + start), nt, X, nt);
      for (int k = -26; k <= 26; k++)
        if (k)
          {
            const double _Complex v
                = (double _Complex)X[(size_t)((k + (int)nt) % (int)nt)];
            if (is_pilot_line (k))
              q.pil[4u * s + np++] = v / h[k + 26];
            else
              {
                q.eq[48u * s + d]    = v / h[k + 26];
                q.raw[48u * s + d++] = v * scale;
              }
          }
    }
  free (X);
  dp_fft_destroy (f);
  return q;
}

static void
rx_free (rx_t *q)
{
  free (q->eq);
  free (q->raw);
  free (q->pil);
}

/* The error's power and the sent points' power, over n points. */
typedef struct
{
  double e, p;
} err_t;

static void
err_add (err_t *a, const double _Complex *y, const double _Complex *want,
         size_t n)
{
  for (size_t i = 0; i < n; i++)
    {
      const double _Complex d = y[i] - want[i];
      a->e += creal (d * conj (d));
      a->p += creal (want[i] * conj (want[i]));
    }
}

static double
err_db (const err_t *a)
{
  return a->e > 0 ? 10.0 * log10 (a->e / a->p) : -999.0;
}

/* How many of n are further than `tol` from their known value. */
static size_t
n_far (const double _Complex *y, const double _Complex *want, size_t n,
       double tol)
{
  size_t bad = 0;
  for (size_t i = 0; i < n; i++)
    bad += !(cabs (y[i] - want[i]) <= tol);
  return bad;
}

/* The smallest spacing of a constellation of `bpsc` bits: 2 K_MOD. */
static double
spacing (unsigned bpsc)
{
  return 2.0
         / sqrt (bpsc == 1   ? 1.0
                 : bpsc == 2 ? 2.0
                 : bpsc == 4 ? 10.0
                             : 42.0);
}

/* SIGNAL's points are BPSK, and the Data's are the rate's. */
static size_t
points_far (const double _Complex *y, const double _Complex *want, size_t n,
            unsigned bpsc)
{
  return n_far (y, want, 48, spacing (1) / 4.0)
         + n_far (y + 48, want + 48, n - 48, spacing (bpsc) / 4.0);
}

/* Every pilot's known value, in the order receive() keeps them. */
static double _Complex *
known_pilots (size_t syms)
{
  double _Complex *v = malloc (4u * syms * sizeof *v);
  if (!v)
    exit (2);
  for (size_t s = 0; s < syms; s++)
    for (int i = 0; i < 4; i++)
      v[4u * s + (size_t)i]
          = REF_PILOTS.v[i]
            * (ETSI_PN[(REF_PILOTS.first + s) % REF_PILOTS.period] == '-'
                   ? -1.0
                   : 1.0);
  return v;
}

/* The wrong cases, for one PPDU, scored by the same functions. */
static void
constellation_controls (const ref_rate_t *R, double limit, const rx_t *q,
                        const cf *x, unsigned m, size_t n_sym,
                        const double _Complex *known, double _Complex *pilots)
{
  const size_t     n = q->n_pts;
  double _Complex *y = malloc (n * sizeof *y);
  double _Complex *k = malloc (n * sizeof *k);
  if (!y || !k)
    exit (2);

  /* an error of one size and a random phase, 0.1 dB over the limit or under
     it, as a share of the power sent */
  for (int over = 0; over <= 1; over++)
    {
      err_t    sent = { 0, 0 }, a = { 0, 0 };
      uint32_t seed = 4242u + R->mbps;
      err_add (&sent, known + 48, known + 48, n - 48);
      const double size
          = sqrt (pow (10.0, (limit + (over ? 0.1 : -0.1)) / 10.0) * sent.p
                  / (double)(n - 48));
      for (size_t i = 0; i < n; i++)
        y[i] = q->eq[i]
               + size
                     * cexp (2.0 * M_PI * (double)dp_xs32 (&seed)
                             / 4294967296.0 * I);
      err_add (&a, y + 48, known + 48, n - 48);
      DP_CHECK_MSG ((err_db (&a) <= limit) == !over,
                    "an error just under the limit passes, and one just "
                    "over fails");
    }

  /* a receiver 8 M samples early, whose equalizer was trained on time */
  rx_t  late = receive (x, m, n_sym, 8, 16);
  err_t a    = { 0, 0 };
  err_add (&a, late.eq + 48, known + 48, n - 48);
  DP_CHECK_MSG (err_db (&a) > limit, "an uncorrected timing error fails");
  rx_free (&late);

  /* one known point replaced by its nearest neighbor, and one known pilot's
     sign flipped, each in the last symbol */
  memcpy (k, known, n * sizeof *k);
  k[n - 1] += creal (k[n - 1]) > 0 ? -spacing (R->bpsc) : spacing (R->bpsc);
  DP_CHECK_MSG (points_far (q->eq, k, n, R->bpsc) == 1,
                "one wrong point is found");
  pilots[q->n_pil - 1] = -pilots[q->n_pil - 1];
  DP_CHECK_MSG (n_far (q->pil, pilots, q->n_pil, 0.5) == 1,
                "one wrong pilot is found");
  pilots[q->n_pil - 1] = -pilots[q->n_pil - 1];
  free (y);
  free (k);
}

/* Is `x`, the last ppdu(), the PPDU of the object a caller makes from a rate
   and M alone, byte for byte? `Wlan (mbps=N, oversample=M)` makes the same
   one. CONTROL, with `state` another scrambler state: it isn't. This is the
   library against itself, so it holds nothing to a standard. */
static int
object_renders (const ref_rate_t *R, unsigned m, const cf *x, size_t len,
                unsigned state)
{
  dp_wlan_state_t *w = dp_wlan_create (DP_WLAN_CONSTELLATION_AUTO, DP_WLAN_CODE_AUTO,
                                       R->mbps, DP_WLAN_WINDOW_STANDARD, m);
  cf              *y = malloc (len * sizeof *y);
  if (!w || !y || dp_wlan_ppdu_max_out (w, PSDU_LEN) != len
      || dp_wlan_ppdu_why (w, last_psdu, PSDU_LEN, state, y, len, NULL)
             != (int64_t)len)
    exit (2);
  const int same = memcmp (x, y, len * sizeof *x) == 0;
  free (y);
  dp_wlan_destroy (w);
  return same;
}

static void
constellation_errors (int check)
{
  static const unsigned ms[4]     = { 4, 1, 2, 8 };
  static const unsigned starts[2] = { 16, 8 };
  if (emit_csv)
    printf ("# constellation\nmbps,m,start_m,points,limit_db,data_db,"
            "unequalized_db,pilot_db,window_share,far_points,far_pilots\n");
  for (int i = 0; i < 8; i++)
    for (int im = 0; im < (check ? 1 : 4); im++)
      for (int is = 0; is < (check ? 1 : 2); is++)
        {
          const ref_rate_t    *R = &REF_RATES[i];
          const dp_wlan_rate_t r = { R->bpsc, R->code };
          const unsigned       m = ms[im], start = starts[is];
          const double         limit = EVM_LIMIT_DB[i];
          err_t                data = { 0, 0 }, raw = { 0, 0 }, pil = { 0, 0 };
          err_t                share   = { 0, 0 };
          size_t               far_pts = 0, far_pil = 0, points = 0;
          for (unsigned p = 0; p < (check ? 1u : 2u); p++)
            {
              size_t len, n_sym, len0, n0;
              cf    *x0 = ppdu (&r, 0, m, 4000u + p, &len0, &n0);
              cf    *x  = ppdu (&r, dp_wlan_window_standard (m), m, 4000u + p,
                                &len, &n_sym);
              ref_ppdu_t f = ref_ppdu (R, last_psdu, PSDU_LEN, last_state);
              REF_NEED (f.n_sym == n_sym && n0 == n_sym);
              if (is == 0)
                {
                  DP_CHECK_MSG (object_renders (R, m, x, len, last_state),
                                "the object renders the PPDU that is "
                                "measured, exactly");
                  DP_CHECK_MSG (
                      !object_renders (R, m, x, len, last_state % 127u + 1u),
                      "and with another scrambler state it "
                      "doesn't");
                }
              rx_t             q  = receive (x, m, n_sym, start, start);
              rx_t             q0 = receive (x0, m, n_sym, start, start);
              double _Complex *v  = known_pilots (1u + n_sym);
              err_add (&data, q.eq + 48, f.pts + 48, q.n_pts - 48);
              err_add (&raw, q.raw + 48, f.pts + 48, q.n_pts - 48);
              err_add (&pil, q.pil, v, q.n_pil);
              err_add (&share, q.raw + 48, q0.raw + 48, q.n_pts - 48);
              far_pts += points_far (q.eq, f.pts, q.n_pts, R->bpsc);
              far_pil += n_far (q.pil, v, q.n_pil, 0.5);
              points += q.n_pts - 48;
              if (m == 4 && start == 16 && p == 0)
                constellation_controls (R, limit, &q, x, m, n_sym, f.pts, v);
              free (v);
              rx_free (&q);
              rx_free (&q0);
              ref_free (&f);
              free (x);
              free (x0);
            }
          DP_CHECK_MSG (err_db (&data) <= limit,
                        "the generator's error is under the named limit");
          DP_CHECK_MSG (far_pts == 0, "every point is near its known point");
          DP_CHECK_MSG (far_pil == 0, "every pilot is near its known value");
          const double w = share.e / share.p;
          if (emit_csv)
            printf ("%u,%u,%u,%zu,%.0f,%.2f,%.2f,%.2f,%.3g,%zu,%zu\n", R->mbps,
                    m, start, points, limit, err_db (&data), err_db (&raw),
                    err_db (&pil), w, far_pts, far_pil);
          else
            printf ("  error %2u Mb/s M=%u start=%2uM, %6zu points: %7.2f dB "
                    "(limit %3.0f), %7.2f unequalized%s, pilots %7.2f; the "
                    "window's share %.3g\n",
                    R->mbps, m, start, points, err_db (&data), limit,
                    err_db (&raw),
                    start == 16 ? "" : " (its delay is uncorrected)",
                    err_db (&pil), w);
        }
}

/* ── flatness of the long training symbol ─────────────────────────────────

   TS 101 475 V1.3.1, 5.8.2.3, is HIPERLAN/2's rule, and Keysight 5988-3762
   (p. 32) says to measure flatness on the long training symbol but gives no
   limit. So this is that rule on that symbol, and nothing about IEEE. Both
   64 M blocks of the L-LTF, from 192 M, each line's power averaged over the
   two. The 2 M window is in the samples and reaches neither block. */
static void
ltf_power (const cf *x, unsigned m, double *pw)
{
  const size_t    nt = 64u * m;
  dp_fft_state_t *f  = dp_fft_create (nt, -1, 1);
  cf             *X  = malloc (nt * sizeof *X);
  if (!f || !X)
    exit (2);
  for (int i = 0; i < 53; i++)
    pw[i] = 0;
  for (size_t half = 0; half < 2; half++)
    {
      dp_fft_execute_cf32 (f, x + (size_t)m * (192u + 64u * half), nt, X, nt);
      for (int k = -26; k <= 26; k++)
        if (k)
          {
            const cf v = X[(size_t)((k + (int)nt) % (int)nt)];
            pw[k + 26]
                += 0.5 * (crealf (v) * crealf (v) + cimagf (v) * cimagf (v));
          }
    }
  free (X);
  dp_fft_destroy (f);
}

/* The PPDU's samples with line `k` of both blocks `db` higher: a tone is
   added to them, sized from that line's own transform. */
static void
ltf_scale_line (cf *x, unsigned m, int k, double db)
{
  const size_t nt = 64u * m, a = (size_t)m * 192u;
  double _Complex v = 0;
  for (size_t i = 0; i < nt; i++)
    v += x[a + i] * cexp (-2.0 * M_PI * k * (double)i / (double)nt * I);
  v *= (pow (10.0, db / 20.0) - 1.0) / (double)nt;
  for (size_t i = 0; i < 2u * nt; i++)
    x[a + i] += (cf)(v * cexp (2.0 * M_PI * k * (double)i / (double)nt * I));
}

static void
training_flatness (int check)
{
  static const unsigned ms[4]   = { 4, 1, 2, 8 };
  static const int      line[4] = { -26, -17, 17, 26 };
  static const double   edge[4] = { 1.9, 2.1, -3.9, -4.1 };
  const dp_wlan_rate_t  r       = { 6, DP_WLAN_CODE_3_4 };
  if (emit_csv)
    printf ("# training_flatness\nm,window_m,worst_db\n");
  for (int im = 0; im < (check ? 1 : 4); im++)
    {
      const unsigned m = ms[im], w = dp_wlan_window_standard (m);
      size_t         len, n_sym;
      double         pw[53], mean = 0, worst = 0;
      cf            *x = ppdu (&r, w, m, 3000u, &len, &n_sym);
      ltf_power (x, m, pw);
      for (int k = 1; k <= 16; k++)
        mean += (pw[26 + k] + pw[26 - k]) / 32.0;
      for (int k = -26; k <= 26; k++)
        if (k)
          worst = fmax (worst, fabs (10.0 * log10 (pw[26 + k] / mean)));
      if (emit_csv)
        printf ("%u,%u,%.6f\n", m, w / m, worst);
      else
        printf ("  L-LTF M=%u w=%uM: a line is %.6f dB at most from the "
                "mean of lines 1 to 16\n",
                m, w / m, worst);
      DP_CHECK_MSG (flat_ok (pw),
                    "the long training symbol is flat, by 5.8.2.3's rule");

      /* CONTROLS, on the samples: one outer line just outside each edge
         isn't flat, and just inside is. */
      for (int q = 0; q < 4; q++)
        for (int e = 0; e < 4; e++)
          {
            cf *y = malloc (len * sizeof *y);
            if (!y)
              exit (2);
            memcpy (y, x, len * sizeof *y);
            ltf_scale_line (y, m, line[q], edge[e]);
            ltf_power (y, m, pw);
            DP_CHECK_MSG (flat_ok (pw) == (e % 2 == 0),
                          "a line just inside the edge is flat, and one just "
                          "outside isn't");
            free (y);
          }
      free (x);
    }
}

typedef struct
{
  double evm_db;      /* measured, occupied subcarriers */
  double parseval_db; /* the time-domain bound it must not exceed */
  double expect_db;   /* the expectation, independent unit-power symbols */
  int    exact;       /* 1 if the error is exactly zero */
} evm_t;

static double
fall_sum (unsigned w, unsigned start)
{
  double s = 0;
  for (unsigned j = start; j < w; j++)
    {
      const double r = sin (M_PI * (j + 0.5) / (2.0 * w));
      s += (1.0 - r * r) * (1.0 - r * r);
    }
  return s;
}

static evm_t
evm (const dp_wlan_rate_t *r, unsigned m, unsigned w, unsigned start,
     unsigned ppdus)
{
  const size_t    nt = 64u * m;
  dp_fft_state_t *f  = dp_fft_create (nt, -1, 1);
  cf             *a = malloc (nt * sizeof *a), *b = malloc (nt * sizeof *b);
  double          e_occ = 0, s_occ = 0, e_time = 0, s_time = 0;
  int             exact = 1;
  for (unsigned p = 0; p < ppdus; p++)
    {
      size_t len0, lenw, n_sym;
      cf    *x0 = ppdu (r, 0, m, 2000u + p, &len0, &n_sym);
      cf    *xw = ppdu (r, w, m, 2000u + p, &lenw, &n_sym);
      for (size_t s = 0; s < 1 + n_sym; s++)
        {
          const size_t at = (size_t)m * (320u + 80u * s) + start;
          for (size_t i = 0; i < nt; i++)
            {
              const cf d = xw[at + i] - x0[at + i];
              exact &= d == 0.0f;
              e_time += crealf (d) * crealf (d) + cimagf (d) * cimagf (d);
              s_time += crealf (x0[at + i]) * crealf (x0[at + i])
                        + cimagf (x0[at + i]) * cimagf (x0[at + i]);
            }
          dp_fft_execute_cf32 (f, x0 + at, nt, a, nt);
          dp_fft_execute_cf32 (f, xw + at, nt, b, nt);
          for (int k = -26; k <= 26; k++)
            {
              if (k == 0)
                continue;
              const size_t i = (size_t)((k + (int)nt) % (int)nt);
              const cf     d = b[i] - a[i];
              e_occ += crealf (d) * crealf (d) + cimagf (d) * cimagf (d);
              s_occ += crealf (a[i]) * crealf (a[i])
                       + cimagf (a[i]) * cimagf (a[i]);
            }
        }
      free (x0);
      free (xw);
    }
  free (a);
  free (b);
  dp_fft_destroy (f);
  evm_t out;
  out.exact         = exact;
  out.evm_db        = 10.0 * log10 (e_occ / s_occ);
  out.parseval_db   = 10.0 * log10 (e_time / s_time);
  const double fsum = fall_sum (w, start);
  out.expect_db     = 10.0 * log10 (2.0 * fsum / (64.0 * m));
  return out;
}

/* ── flatness and PAPR ──────────────────────────────────────────────────── */

static double
ltf_flatness_db (unsigned m, unsigned w)
{
  const dp_wlan_rate_t r = { 6, DP_WLAN_CODE_3_4 };
  size_t               len, n_sym;
  cf                  *x  = ppdu (&r, w, m, 3000u, &len, &n_sym);
  const size_t         nt = 64u * m;
  dp_fft_state_t      *f  = dp_fft_create (nt, -1, 1);
  cf                  *X  = malloc (nt * sizeof *X);
  dp_fft_execute_cf32 (f, x + (size_t)m * (160u + 32u + 64u), nt, X, nt);
  double p[53], mean = 0;
  int    n = 0;
  for (int k = -26; k <= 26; k++)
    if (k)
      {
        const cf v = X[(size_t)((k + (int)nt) % (int)nt)];
        p[n]       = crealf (v) * crealf (v) + cimagf (v) * cimagf (v);
        mean += p[n++];
      }
  mean /= n;
  double worst = 0;
  for (int i = 0; i < n; i++)
    worst = fmax (worst, fabs (10.0 * log10 (p[i] / mean)));
  free (X);
  free (x);
  dp_fft_destroy (f);
  return worst;
}

static void
papr (const dp_wlan_rate_t *r, unsigned m, unsigned w, unsigned ppdus,
      const char *rate)
{
  static const double g_db[4] = { 6, 8, 10, 12 };
  size_t              over[4] = { 0, 0, 0, 0 }, total = 0;
  for (unsigned p = 0; p < ppdus; p++)
    {
      size_t len, n_sym;
      cf    *x = ppdu (r, w, m, 4000u + p, &len, &n_sym);
      for (size_t s = 0; s < n_sym; s++)
        {
          const cf *body = x + (size_t)m * (400u + 80u * s + 16u);
          double    pk = 0, mean = 0;
          for (size_t i = 0; i < 64u * m; i++)
            {
              const double v = crealf (body[i]) * crealf (body[i])
                               + cimagf (body[i]) * cimagf (body[i]);
              pk             = fmax (pk, v);
              mean += v;
            }
          mean /= 64.0 * m;
          const double db = 10.0 * log10 (pk / mean);
          for (int q = 0; q < 4; q++)
            over[q] += db > g_db[q];
          total++;
        }
      free (x);
    }
  for (int q = 0; q < 4; q++)
    {
      double lo, hi;
      dp_wilson ((double)over[q], (double)total, &lo, &hi);
      /* the cited model, P(PAPR > g) = 1 - (1 - e^-g)^(2.8 * 52) */
      const double g    = pow (10.0, g_db[q] / 10.0);
      const double pred = 1.0 - pow (1.0 - exp (-g), 2.8 * 52.0);
      if (emit_csv)
        printf ("%s,%u,%u,%.0f,%zu,%zu,%.4e,%.4e,%.4e,%.4e\n", rate, m, w,
                g_db[q], over[q], total, (double)over[q] / (double)total, lo,
                hi, pred);
      else
        printf ("  %s M=%u w=%3u  PAPR > %2.0f dB: %5zu / %zu = %.4f "
                "[%.4f, %.4f]  model %.4f\n",
                rate, m, w, g_db[q], over[q], total,
                (double)over[q] / (double)total, lo, hi, pred);
    }
}

int
main (int argc, char **argv)
{
  int check = 0, instrument = 0;
  for (int i = 1; i < argc; i++)
    {
      instrument |= strcmp (argv[i], "--instrument") == 0;
      check |= strcmp (argv[i], "--check") == 0;
      emit_csv |= strcmp (argv[i], "--emit") == 0;
    }
  if (instrument)
    {
      analysis_checks (1);
      DP_TEST_END ("wlan_tx_quality --instrument");
    }
  const dp_wlan_rate_t r54   = { 6, DP_WLAN_CODE_3_4 };
  const unsigned       ppdus = check ? 2u : 8u;

  /* EVM: the window, at two receiver timings, against the exact checks */
  {
    static const unsigned wm[] = { 0, 2, 8, 9, 12, 16, 17, 20, 24, 32, 80 };
    static const unsigned wc[] = { 0, 8, 16, 32 };
    const unsigned       *ws   = check ? wc : wm;
    const size_t          nw   = check ? 4u : sizeof wm / sizeof *wm;
    const unsigned        m    = 4;
    if (emit_csv)
      printf (
          "# evm\nm,window_m,start_m,evm_db,parseval_db,expect_db,exact\n");
    for (unsigned st = 8; st <= 16; st += 8)
      for (size_t i = 0; i < nw; i++)
        {
          const evm_t e = evm (&r54, m, ws[i] * m, st * m, check ? 1u : 2u);
          if (emit_csv)
            printf ("%u,%u,%u,%.3f,%.3f,%.3f,%d\n", m, ws[i], st, e.evm_db,
                    e.parseval_db, e.expect_db, e.exact);
          else
            printf ("  EVM M=%u w=%2uM start=%2uM: %8.2f dB (Parseval %8.2f, "
                    "expect %8.2f)%s\n",
                    m, ws[i], st, e.evm_db, e.parseval_db, e.expect_db,
                    e.exact ? " exact" : "");
          DP_CHECK_MSG (e.exact == (ws[i] <= st),
                        "the body is untouched exactly when w <= start");
          if (!e.exact)
            /* The margin is the float transforms' own error: at 64 M = 256
             * points their derived bound (ofdm_fft_error.c) is 1.2e-5 of
             * the amplitude, under 1e-3 dB on a power ratio. */
            DP_CHECK_MSG (e.evm_db <= e.parseval_db + 1e-3,
                          "the occupied-subcarrier error is within Parseval");
        }
  }

  /* the levels at 11, 20 and 30 MHz */
  {
    static const unsigned mm[] = { 4, 8 };
    static const unsigned wm[] = { 0, 1, 2, 4 }; /* times M */
    if (emit_csv)
      printf ("# mask\nm,window_m,span,frames,se_db,rbw_hz,"
              "peak_over_mean_db,dbr_11,dbr_20,dbr_30\n");
    for (size_t im = 0; im < (check ? 1u : 2u); im++)
      for (size_t iw = 0; iw < 4; iw++)
        for (int whole = 0; whole <= 1; whole++)
          {
            if (check && (iw == 1 || iw == 3 || whole))
              continue;
            const unsigned m = mm[im], w = wm[iw] * m;
            const mask_t   q  = mask_levels (&r54, m, w, ppdus, whole);
            const double   se = 10.0 / log (10.0)
                                * sqrt ((1.0 + 2.0 / 36.0) / (double)q.frames);
            /* The fast pin, chosen from the sweep's margins: unwindowed
             * is above the -40 dBr reference at 30 MHz, and the default 2 M
             * window is under all three, each by at least three standard
             * errors of the level (se above). They are unchecked reference
             * levels at three frequencies: no mask's pass. */
            static const double mask_db[3] = { -20.0, -28.0, -40.0 };
            if (!whole && wm[iw] == 0)
              DP_CHECK_MSG (
                  q.level[2] - mask_db[2] >= 3.0 * se,
                  "unwindowed: above the -40 dBr reference at 30 MHz "
                  "by 3 se");
            if (!whole && wm[iw] == 2)
              for (int p = 0; p < 3; p++)
                DP_CHECK_MSG (
                    mask_db[p] - q.level[p] >= 3.0 * se,
                    "window 2 M: under all three reference levels by "
                    "3 se");
            if (emit_csv)
              printf ("%u,%u,%s,%zu,%.3f,%.0f,%.3f,%.2f,%.2f,%.2f\n", m,
                      wm[iw], whole ? "ppdu" : "data", q.frames, se, q.rbw_hz,
                      q.peak_over_mean_db, q.level[0], q.level[1], q.level[2]);
            else
              printf ("  level M=%u w=%uM %s K=%zu se=%.2f dB pk/mean=%.2f: "
                      "%.1f / %.1f / %.1f dBr (references -20 / -28 / -40)\n",
                      m, wm[iw], whole ? "ppdu" : "data", q.frames, se,
                      q.peak_over_mean_db, q.level[0], q.level[1], q.level[2]);
          }
  }

  analysis_checks (!check);
  public_masks (check, ppdus);
  training_flatness (check);
  constellation_errors (check);

  if (!check)
    {
      if (emit_csv)
        printf ("# flatness\nm,window_m,worst_db\n");
      for (unsigned w = 0; w <= 32; w += 8)
        {
          const double fl = ltf_flatness_db (4, w * 4);
          if (emit_csv)
            printf ("4,%u,%.4f\n", w, fl);
          else
            printf ("  L-LTF flatness M=4 w=%2uM: worst %.4f dB\n", w, fl);
        }
      if (emit_csv)
        printf ("# papr\nrate,m,window,gamma_db,over,symbols,rate_hat,lo,hi,"
                "model\n");
      const dp_wlan_rate_t r36 = { 4, DP_WLAN_CODE_3_4 };
      papr (&r54, 4, 8, 8, "54");
      papr (&r36, 4, 8, 8, "36");
    }

  if (emit_csv)
    DP_TEST_EMIT_END ("wlan_tx_quality");
  DP_TEST_END (check ? "wlan_tx_quality --check" : "wlan_tx_quality");
}

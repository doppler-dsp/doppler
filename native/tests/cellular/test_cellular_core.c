/**
 * @file test_cellular_core.c
 * @brief Unit tests for the cellular module.
 *
 * Sections:
 *   1. Gold3gpp: c(n) against the printed recurrence, reset, the c_init
 *      bound, and the state blob at a zero and a non-zero x2
 *   2. The reference sequence r(m) over c(n)
 *   3. The modulation mapper: printed rows, unit power, Gray neighbors
 *   4. Downlink's refusals, each by its reason, and its defaults
 *   5. The layout's counts, derived from the standards' tables
 *   6. A rendered frame run backwards through a DFT written here: every
 *      pilot and sync value where the standard puts it, LTE's DC empty and
 *      NR's occupied, and every payload element equal to points(), in order
 *
 * The references are written here from the clauses, over plain arrays and
 * a direct DFT: c(n) by its recurrence (36.211 7.2, 38.211 5.2.1), the NR
 * PSS m-sequence by its own (38.211 7.4.2.2.1), and each pilot's c_init by
 * the clause's formula. They share no code with the object they check
 * beyond dp_cellular_rs_sequence(), which section 2 pins first, and
 * dp_wfm_zadoff_chu(), which test_wfm_core.c pins.
 */
#include "doppler/cellular/cellular_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_state.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/wfm/wfm_dsp.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum
{
  REF_MAX = 1600 + 4000 + 31 /* Nc + the longest run + one register */
};

/* c(0 .. n-1) for c_init after discarding nc outputs, by the printed
   recurrence; nc + n + 31 is at most REF_MAX. */
static void
ref_c (uint32_t c_init, size_t nc, size_t n, uint8_t *c)
{
  static uint8_t x1[REF_MAX], x2[REF_MAX];
  const size_t   len = nc + n + 31;
  memset (x1, 0, sizeof x1);
  memset (x2, 0, sizeof x2);
  x1[0] = 1;
  for (size_t i = 0; i < 31; i++)
    x2[i] = (uint8_t)((c_init >> i) & 1u);
  for (size_t k = 0; k + 31 < len; k++)
    {
      x1[k + 31] = (uint8_t)((x1[k + 3] + x1[k]) & 1u);
      x2[k + 31] = (uint8_t)((x2[k + 3] + x2[k + 2] + x2[k + 1] + x2[k]) & 1u);
    }
  for (size_t k = 0; k < n; k++)
    c[k] = (uint8_t)((x1[k + nc] + x2[k + nc]) & 1u);
}

/* The larger error, with NaN sticky: fmax() drops a NaN, so a frame that
   renders NaN (an out-of-range read poisons a whole symbol's transform)
   would pass every "worst < tol" below. */
static double
worse (double w, double e)
{
  if (isnan (w) || isnan (e))
    return NAN;
  return e > w ? e : w;
}

/* The payload's second word is register B (gold_core.c's get_state). */
static void
blob_set_reg_b (uint8_t *blob, uint64_t b)
{
  memcpy (blob + sizeof (dp_state_hdr_t) + sizeof (uint64_t), &b, sizeof b);
}

/* ── 1. Gold3gpp ──────────────────────────────────────────────────────── */
static int
test_gold3gpp (void)
{
  enum
  {
    N = 4000
  };
  static uint8_t got[N], want[N], early[N];
  /* #3590's four, a CRS c_init among them (36.211 6.10.1.1 at n_s' = 3,
     l = 0, N_ID = 5, normal prefix), and 0: x2 all zero (NR PBCH
     scrambling at cell id 0). */
  const uint32_t c_inits[] = {
    1u,          0x1234567u,
    0x7FFFFFFFu, (1u << 10) * (7u * 3u + 1u) * (2u * 5u + 1u) + 2u * 5u + 1u,
    0u,
  };
  for (size_t t = 0; t < sizeof c_inits / sizeof c_inits[0]; t++)
    {
      dp_gold_state_t *g = dp_cellular_gold_create (c_inits[t]);
      DP_REQUIRE (g != NULL);
      DP_CHECK (dp_gold_generate (g, N, got, N) == N);
      ref_c (c_inits[t], DP_CELLULAR_GOLD_NC, N, want);
      DP_CHECK (memcmp (got, want, N) == 0);
      /* Control: the reference one output short of Nc is another
         sequence, so the comparison above can fail. */
      ref_c (c_inits[t], DP_CELLULAR_GOLD_NC - 1u, N, early);
      DP_CHECK (memcmp (got, early, N) != 0);
      /* reset() returns to c(0), not to x(0). */
      dp_gold_reset (g);
      DP_CHECK (dp_gold_generate (g, N, got, N) == N);
      DP_CHECK (memcmp (got, want, N) == 0);
      dp_gold_destroy (g);
    }

  /* The bound: 31 bits, and the largest is accepted. */
  DP_CHECK (dp_cellular_gold_create (1u << 31) == NULL);
  DP_CHECK (dp_cellular_gold_create (UINT32_MAX) == NULL);
  dp_gold_state_t *top = dp_cellular_gold_create ((1u << 31) - 1u);
  DP_CHECK (top != NULL);
  dp_gold_destroy (top);

  /* The blob: a split mid-stream resumes bit for bit, at a zero x2 (which
     gold's set_state once refused at a top-stage tap) and a non-zero one,
     and each refuses the other's register B. */
  const uint32_t split[] = { 0u, 1u };
  for (size_t t = 0; t < 2; t++)
    {
      dp_gold_state_t *a = dp_cellular_gold_create (split[t]);
      dp_gold_state_t *b = dp_cellular_gold_create (split[t]);
      DP_REQUIRE (a && b);
      ref_c (split[t], DP_CELLULAR_GOLD_NC, N, want);
      DP_CHECK (dp_gold_generate (a, 1234, got, 1234) == 1234);
      const size_t nb   = dp_gold_state_bytes (a);
      uint8_t     *blob = malloc (nb);
      DP_REQUIRE (blob != NULL);
      dp_gold_get_state (a, blob);
      DP_CHECK (dp_gold_set_state (b, blob) == DP_OK);
      DP_CHECK (dp_gold_generate (b, N - 1234, got + 1234, N - 1234)
                == N - 1234);
      DP_CHECK (memcmp (got, want, N) == 0);
      /* At c_init = 0 register B is zero for good, so a non-zero one is
         refused; at c_init = 1 it never is, so a zero one is. */
      blob_set_reg_b (blob, split[t] == 0u ? 1u : 0u);
      DP_CHECK (dp_gold_set_state (b, blob) == DP_ERR_INVALID);
      free (blob);
      dp_gold_destroy (a);
      dp_gold_destroy (b);
    }
  return 0;
}

/* ── 2. r(m) ──────────────────────────────────────────────────────────── */
static int
test_rs_sequence (void)
{
  enum
  {
    M = 300
  };
  static uint8_t c[2 * M];
  static float _Complex r[M];
  const uint32_t c_init = 0x1234567u;
  DP_CHECK (dp_cellular_rs_sequence (c_init, r, M) == M);
  ref_c (c_init, DP_CELLULAR_GOLD_NC, 2 * M, c);
  const float a     = 1.0f / sqrtf (2.0f);
  double      worst = 0.0, swapped = 0.0;
  for (size_t m = 0; m < M; m++)
    {
      const float _Complex want
          = (c[2 * m] ? -a : a) + (c[2 * m + 1] ? -a : a) * I;
      /* Control: I and Q taken in the other order. */
      const float _Complex swap
          = (c[2 * m + 1] ? -a : a) + (c[2 * m] ? -a : a) * I;
      worst   = worse (worst, cabsf (r[m] - want));
      swapped = worse (swapped, cabsf (r[m] - swap));
    }
  DP_CHECK (worst < 1e-6);
  DP_CHECK (swapped > 1.0);
  DP_CHECK (dp_cellular_rs_sequence (1u << 31, r, M) == 0);
  return 0;
}

/* ── 3. The modulation mapper ─────────────────────────────────────────── */

/* The index of the first payload element of d, and the payload bit it
   starts at, so a test can place one group of bits on it. */
static int
first_data (const dp_cellular_state_t *d, size_t *point, size_t *bit)
{
  size_t p = 0, b = 0;
  for (size_t at = 0; at < (size_t)DP_CELLULAR_N_SYM * d->n_occ; at++)
    {
      if (d->kind[at] == DP_CELLULAR_RE_DATA)
        {
          *point = p;
          *bit   = b;
          return 1;
        }
      if (d->kind[at] == DP_CELLULAR_RE_STANDIN)
        {
          p++;
          b += 2;
        }
    }
  return 0;
}

/* The point that bits (b0 first, as a string) map to at a constellation. */
static float _Complex mapped (int constellation, const char *b)
{
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 0u, constellation, 0u, 0u, 0u, NULL);
  size_t p = 0, at = 0;
  if (!d || !first_data (d, &p, &at))
    return NAN;
  uint8_t        *bits = calloc (d->data_bits, 1);
  float _Complex *pts  = malloc (d->n_points * sizeof *pts);
  for (size_t j = 0; b[j]; j++)
    bits[at + j] = (uint8_t)(b[j] - '0');
  float _Complex v = NAN;
  if (dp_cellular_points (d, bits, d->data_bits, pts, d->n_points, NULL)
      == (int64_t)d->n_points)
    v = pts[p];
  free (bits);
  free (pts);
  dp_cellular_destroy (d);
  return v;
}

static int
test_mapper (void)
{
  /* Rows worked by hand from 38.211 5.1.3 to 5.1.6's equations (36.211
     Tables 7.1.2-1 to 7.1.5-1 print them as cells), b0 first: I from b0 b2
     .., Q from b1 b3 ... The printed cells are embedded objects in the
     archive's files and were not read here; certifying against them is
     #3615. */
  const struct
  {
    int         c;
    const char *b;
    float       i, q, scale;
  } rows[] = {
    { DP_CELLULAR_QPSK, "00", 1, 1, 2 },
    { DP_CELLULAR_QPSK, "01", 1, -1, 2 },
    { DP_CELLULAR_QPSK, "10", -1, 1, 2 },
    { DP_CELLULAR_QAM16, "0000", 1, 1, 10 },
    { DP_CELLULAR_QAM16, "0001", 1, 3, 10 },
    { DP_CELLULAR_QAM16, "0010", 3, 1, 10 },
    { DP_CELLULAR_QAM16, "1101", -1, -3, 10 },
    { DP_CELLULAR_QAM64, "000000", 3, 3, 42 },
    { DP_CELLULAR_QAM64, "001010", 7, 3, 42 },
    { DP_CELLULAR_QAM64, "101111", -7, 7, 42 },
    { DP_CELLULAR_QAM256, "00000000", 5, 5, 170 },
    { DP_CELLULAR_QAM256, "00101010", 15, 5, 170 },
    { DP_CELLULAR_QAM256, "10111111", -15, 15, 170 },
  };
  for (size_t t = 0; t < sizeof rows / sizeof rows[0]; t++)
    {
      const float _Complex want
          = (rows[t].i + rows[t].q * I) / sqrtf (rows[t].scale);
      DP_CHECK (cabsf (mapped (rows[t].c, rows[t].b) - want) < 1e-6f);
    }
  /* Control: the library's QAM mapper labels 16-QAM 0001 elsewhere, so a
     Downlink that called it would fail the row above. */
  const uint16_t lab = 8u; /* b3 set, LSB-first */
  float _Complex lib;
  dp_qam_map (&lab, 1, &lib, 16);
  DP_CHECK (cabsf (lib - (1.0f + 3.0f * I) / sqrtf (10.0f)) > 0.1f);

  /* Every label: unit average power, and the nearest neighbors on an axis
     differ in one bit (Gray), at 256-QAM. */
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 0u, DP_CELLULAR_QAM256, 0u, 0u, 0u, NULL);
  DP_REQUIRE (d != NULL);
  size_t p = 0, at = 0;
  DP_REQUIRE (first_data (d, &p, &at));
  uint8_t        *bits = calloc (d->data_bits, 1);
  float _Complex *pts  = malloc (d->n_points * sizeof *pts);
  DP_REQUIRE (bits && pts);
  static float _Complex pt[256];
  double power = 0.0;
  for (unsigned v = 0; v < 256u; v++)
    {
      for (unsigned j = 0; j < 8u; j++)
        bits[at + j] = (uint8_t)((v >> j) & 1u);
      DP_CHECK (
          dp_cellular_points (d, bits, d->data_bits, pts, d->n_points, NULL)
          == (int64_t)d->n_points);
      pt[v] = pts[p];
      power += (double)(cabsf (pt[v]) * cabsf (pt[v]));
    }
  DP_CHECK (fabs (power / 256.0 - 1.0) < 1e-5);
  const float step  = 2.0f / sqrtf (170.0f);
  unsigned    pairs = 0, gray = 0;
  for (unsigned u = 0; u < 256u; u++)
    for (unsigned v = u + 1u; v < 256u; v++)
      if (cabsf (pt[u] - pt[v]) < step * 1.01f)
        {
          pairs++;
          gray += __builtin_popcount (u ^ v) == 1;
        }
  DP_CHECK (pairs
            == 2u * 16u * 15u); /* 15 neighbors a row, 16 rows, I and Q */
  DP_CHECK (gray == pairs);
  free (bits);
  free (pts);
  dp_cellular_destroy (d);
  return 0;
}

/* ── 4. Refusals and defaults ─────────────────────────────────────────── */
static int
refused (int standard, uint32_t n_rb, uint32_t cell_id, int constellation,
         uint32_t n_fft, uint32_t cs, uint32_t window, const char *word)
{
  const char          *why = NULL;
  dp_cellular_state_t *d   = dp_cellular_create (
      standard, n_rb, cell_id, constellation, n_fft, cs, window, &why);
  const int ok = d == NULL && why && strstr (why, word);
  dp_cellular_destroy (d);
  return ok;
}

static int
test_refusals (void)
{
  DP_CHECK (refused (2, 0, 0, 0, 0, 0, 0, "standard"));
  DP_CHECK (refused (DP_CELLULAR_LTE, 5, 0, 0, 0, 0, 0, "6 to 110"));
  DP_CHECK (refused (DP_CELLULAR_LTE, 111, 0, 0, 0, 0, 0, "6 to 110"));
  DP_CHECK (refused (DP_CELLULAR_NR, 19, 0, 0, 0, 0, 0, "20 to 270"));
  DP_CHECK (refused (DP_CELLULAR_NR, 271, 0, 0, 0, 0, 0, "20 to 270"));
  DP_CHECK (refused (DP_CELLULAR_LTE, 6, 504, 0, 0, 0, 0, "cell_id"));
  DP_CHECK (refused (DP_CELLULAR_NR, 20, 1008, 0, 0, 0, 0, "cell_id"));
  DP_CHECK (refused (DP_CELLULAR_LTE, 6, 0, 4, 0, 0, 0, "constellation"));
  DP_CHECK (refused (DP_CELLULAR_LTE, 6, 0, 0, 0, 5, 0, "control_symbols"));
  DP_CHECK (refused (DP_CELLULAR_LTE, 6, 0, 0, 200, 0, 0, "n_fft"));
  /* LTE's top subcarrier is +6 n_rb, so 12 n_rb exactly does not hold it;
     NR's is 6 n_rb - 1, so it does. */
  DP_CHECK (refused (DP_CELLULAR_LTE, 32, 0, 0, 384, 0, 0, "n_fft"));
  dp_cellular_state_t *ok
      = dp_cellular_create (DP_CELLULAR_NR, 32, 0, 0, 384, 0, 0, NULL);
  DP_CHECK (ok != NULL);
  dp_cellular_destroy (ok);
  DP_CHECK (refused (DP_CELLULAR_LTE, 6, 0, 0, 0, 0, 10, "window"));
  /* The edges accepted: the largest cell ids and window, 1536 at 75 RB. */
  const uint32_t edge[][7] = {
    { DP_CELLULAR_LTE, 110, 503, 3, 0, 3, 9 },
    { DP_CELLULAR_NR, 270, 1007, 3, 0, 3, 288 },
    { DP_CELLULAR_LTE, 75, 0, 0, 1536, 1, 108 },
  };
  for (size_t t = 0; t < 3; t++)
    {
      dp_cellular_state_t *d = dp_cellular_create (
          (int)edge[t][0], edge[t][1], edge[t][2], (int)edge[t][3], edge[t][4],
          edge[t][5], edge[t][6], NULL);
      DP_CHECK (d != NULL);
      dp_cellular_destroy (d);
    }
  /* Defaults: 20 MHz at 30.72 MHz, and each control region's. */
  dp_cellular_state_t *lte
      = dp_cellular_create (DP_CELLULAR_LTE, 0, 0, 0, 0, 0, 0, NULL);
  dp_cellular_state_t *nr
      = dp_cellular_create (DP_CELLULAR_NR, 0, 0, 0, 0, 0, 0, NULL);
  DP_REQUIRE (lte && nr);
  DP_CHECK (lte->n_rb == 100u && nr->n_rb == 106u);
  DP_CHECK (lte->n_fft == 2048u && nr->n_fft == 2048u);
  DP_CHECK (lte->fs == 30.72e6 && lte->frame_len == 307200u);
  DP_CHECK (lte->control_symbols == 2u && nr->control_symbols == 1u);
  dp_cellular_destroy (lte);
  dp_cellular_destroy (nr);
  /* 6 RB: the d6est power of two that holds 73 subcarriers' span. */
  dp_cellular_state_t *d6
      = dp_cellular_create (DP_CELLULAR_LTE, 6, 0, 0, 0, 0, 0, NULL);
  DP_REQUIRE (d6 != NULL);
  DP_CHECK (d6->n_fft == 128u && d6->frame_len == 19200u);
  dp_cellular_destroy (d6);
  return 0;
}

/* ── 5. Counts ────────────────────────────────────────────────────────── */
static int
counts (const dp_cellular_state_t *d, size_t want_fixed, size_t want_standin)
{
  size_t n[3] = { 0, 0, 0 };
  for (size_t at = 0; at < (size_t)DP_CELLULAR_N_SYM * d->n_occ; at++)
    n[d->kind[at]]++;
  DP_CHECK (n[DP_CELLULAR_RE_FIXED] == want_fixed);
  DP_CHECK (n[DP_CELLULAR_RE_STANDIN] == want_standin);
  DP_CHECK (d->n_points == n[DP_CELLULAR_RE_DATA] + n[DP_CELLULAR_RE_STANDIN]);
  DP_CHECK (d->data_bits
            == d->bits * n[DP_CELLULAR_RE_DATA]
                   + 2u * n[DP_CELLULAR_RE_STANDIN]);
  /* The modulator agrees: it takes exactly n_points. */
  dp_ofdm_reset (d->ofdm);
  DP_CHECK (dp_ofdm_points_remaining (d->ofdm) == d->n_points);
  return 0;
}

static int
test_counts (void)
{
  /* LTE, N RB, cs control symbols, from the section 4 table:
     fixed  = CRS 80 N (2 symbols x 20 slots x 2 N) + port 1's control
              zeros 20 N (2 N at 10 subframe starts) + PBCH's zeros 36
              (24 at slot 1 symbol 1, 12 beside port 0 at symbol 0) + SSS's
              20 + PSS's 144 (62 and 10 zeros, twice) = 100 N + 200;
     stand-in = control 10 (12 N cs - 4 N) + PBCH 288 - 48 + SSS 124. */
  const uint32_t lte_cases[][3] = { { 6, 7, 2 }, { 25, 1, 3 }, { 100, 5, 1 } };
  for (size_t t = 0; t < 3; t++)
    {
      const size_t         n = lte_cases[t][0], cs = lte_cases[t][2];
      dp_cellular_state_t *d
          = dp_cellular_create (DP_CELLULAR_LTE, (uint32_t)n, lte_cases[t][1],
                                DP_CELLULAR_QAM64, 0, (uint32_t)cs, 0, NULL);
      DP_REQUIRE (d != NULL);
      if (counts (d, 100 * n + 200, 10 * (12 * n * cs - 4 * n) + 240 + 124))
        return 1;
      dp_cellular_destroy (d);
    }
  /* NR, N RB, one control symbol:
     fixed  = DM-RS 60 N (6 N even subcarriers x 10 slots) + the block's
              first symbol, 240 in place of the 120 DM-RS there + its third
              symbol's 17 zeros = 60 N + 137;
     stand-in = CORESET 120 N + the block's 240 + 223 + 240. */
  const uint32_t nr_cases[][2] = { { 20, 0 }, { 106, 1007 } };
  for (size_t t = 0; t < 2; t++)
    {
      const size_t         n = nr_cases[t][0];
      dp_cellular_state_t *d
          = dp_cellular_create (DP_CELLULAR_NR, (uint32_t)n, nr_cases[t][1],
                                DP_CELLULAR_QAM16, 0, 1, 0, NULL);
      DP_REQUIRE (d != NULL);
      if (counts (d, 60 * n + 137, 120 * n + 703))
        return 1;
      dp_cellular_destroy (d);
    }
  return 0;
}

/* ── 6. A frame, run backwards ────────────────────────────────────────── */

/* The grid of symbol l (subcarriers -n_fft/2 .. n_fft/2 - 1, at index
   k + n_fft/2), by a direct DFT of its body, unscaled. */
static void
demod (const dp_cellular_state_t *d, const float _Complex *x, uint32_t l,
       double _Complex *grid)
{
  const uint32_t n = d->n_fft, cl = 5u * n / 64u, cs = 9u * n / 128u;
  size_t         at = 0;
  for (uint32_t j = 0; j < l; j++)
    at += (j % 7u ? cs : cl) + n;
  at += l % 7u ? cs : cl;
  const double scale = 1.0 / sqrt ((double)d->n_occ);
  static double _Complex tw[65536];
  for (uint32_t j = 0; j < n; j++)
    tw[j] = cexp (-2.0 * I * M_PI * (double)j / (double)n);
  for (uint32_t b = 0; b < n; b++)
    {
      /* k mod n, as an index into the twiddles */
      const uint32_t kk = (b + n / 2u) % n;
      double _Complex s = 0.0;
      for (uint32_t m = 0; m < n; m++)
        s += (double _Complex)x[at + m] * tw[((uint64_t)kk * m) % n];
      grid[b] = s / (scale * (double)n);
    }
}

/* The Ofdm subcarrier of occupied index i, written from the clauses. */
static int32_t
k_of (const dp_cellular_state_t *d, uint32_t i)
{
  const int32_t k = (int32_t)i - (int32_t)(d->n_occ / 2u);
  return d->standard == DP_CELLULAR_LTE && k >= 0 ? k + 1 : k;
}

static int
test_frame (int standard)
{
  const int lte = standard == DP_CELLULAR_LTE;
  /* LTE cell 7: v_shift 1, PSS root 29; NR cell 500: N_ID2 2. */
  const uint32_t       cell = lte ? 7u : 500u, n_rb = lte ? 6u : 24u;
  dp_cellular_state_t *d = dp_cellular_create (
      standard, n_rb, cell, lte ? DP_CELLULAR_QAM16 : DP_CELLULAR_QAM64, 0, 0,
      0, NULL);
  DP_REQUIRE (d != NULL);
  uint8_t         *bits = malloc (d->data_bits);
  float _Complex  *pts  = malloc (d->n_points * sizeof *pts);
  float _Complex  *x    = malloc (d->frame_len * sizeof *x);
  double _Complex *grid = malloc (d->n_fft * sizeof *grid);
  DP_REQUIRE (bits && pts && x && grid);
  uint32_t rng = 0xACE1u;
  for (size_t j = 0; j < d->data_bits; j++)
    bits[j] = (uint8_t)(dp_xs32 (&rng) & 1u);
  DP_CHECK (dp_cellular_points (d, bits, d->data_bits, pts, d->n_points, NULL)
            == (int64_t)d->n_points);
  DP_CHECK (dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len, NULL)
            == (int64_t)d->frame_len);

  /* The standard's values, from the clauses. */
  float _Complex zc[63];
  uint8_t xm[127 + 7] = { 0, 1, 1, 0, 1, 1, 1 };
  for (uint32_t i = 0; i < 127u; i++)
    xm[i + 7] = (uint8_t)((xm[i + 4] + xm[i]) & 1u);
  static const uint32_t root[3] = { 25u, 29u, 34u };
  DP_REQUIRE (dp_wfm_zadoff_chu (root[cell % 3u], 63u, zc, 63u, NULL) == 63);
  static float _Complex r[1024];
  const uint32_t half = d->n_occ / 2u, nfh = d->n_fft / 2u;

  double worst_pilot = 0.0, worst_sync = 0.0, worst_data = 0.0,
         worst_null = 0.0, dc = 0.0;
  size_t pilots = 0, syncs = 0, p = 0;
  for (uint32_t l = 0; l < DP_CELLULAR_N_SYM; l++)
    {
      demod (d, x, l, grid);
      const uint32_t ns = lte ? l / 7u : l / 14u, ls = lte ? l % 7u : l % 14u;
      const int      rs_sym = lte ? (ls == 0u || ls == 4u) : ls == 2u;
      if (rs_sym)
        {
          const uint64_t c_init
              = lte ? (1u << 10) * (uint64_t)(7u * (ns + 1u) + ls + 1u)
                              * (2u * cell + 1u)
                          + 2u * cell + 1u
                    : ((1ull << 17) * (14u * ns + ls + 1u) * (2u * cell + 1u)
                       + 2u * cell)
                          % (1ull << 31);
          DP_REQUIRE (dp_cellular_rs_sequence ((uint32_t)c_init, r, 1024)
                      == 1024);
        }
      for (uint32_t i = 0; i < d->n_occ; i++)
        {
          const double _Complex got = grid[nfh + k_of (d, i)];
          const int in_ssb = !lte && l >= 2u && l <= 5u && i >= half - 120u
                             && i < half + 120u;
          if (rs_sym && !in_ssb)
            {
              /* CRS port 0: k = 6m + (v + v_shift) mod 6, r(m + 110 - N);
                 DM-RS: the even k, r(k / 2). */
              const uint32_t v = ls == 4u ? 3u : 0u;
              if (lte && i % 6u == (v + cell % 6u) % 6u)
                {
                  worst_pilot = worse (worst_pilot,
                                       cabs (got - r[i / 6u + 110u - n_rb]));
                  pilots++;
                }
              else if (!lte && i % 2u == 0u)
                {
                  worst_pilot = worse (worst_pilot, cabs (got - r[i / 2u]));
                  pilots++;
                }
            }
          if (lte && (l == 6u || l == 76u) && i + 31u >= half
              && i < half + 31u)
            {
              const int32_t n = (int32_t)i - (int32_t)half + 31;
              worst_sync
                  = worse (worst_sync, cabs (got - zc[n < 31 ? n : n + 1]));
              syncs++;
            }
          if (!lte && l == 2u && i >= half - 64u && i <= half + 62u)
            {
              const uint32_t n = i - (half - 64u); /* block's 56 + n */
              worst_sync       = worse (
                  worst_sync,
                  cabs (got
                        - (xm[(n + 43u * (cell % 3u)) % 127u] ? -1.0 : 1.0)));
              syncs++;
            }
          const size_t at = (size_t)l * d->n_occ + i;
          if (d->kind[at] != DP_CELLULAR_RE_FIXED)
            worst_data = worse (worst_data, cabs (got - pts[p++]));
        }
      /* Outside the occupied band, nothing; LTE's DC, nothing. */
      for (uint32_t b = 0; b < d->n_fft; b++)
        {
          const int32_t k = (int32_t)b - (int32_t)nfh;
          if (lte ? (k < -(int32_t)half || k > (int32_t)half)
                  : (k < -(int32_t)half || k >= (int32_t)half))
            worst_null = worse (worst_null, cabs (grid[b]));
        }
      dc = worse (dc, cabs (grid[nfh]));
    }
  DP_CHECK (p == d->n_points);
  /* NR: the block's 240 subcarriers of symbol 2 hold its PSS, not 120 of
     slot 0's DM-RS. */
  DP_CHECK (pilots == (lte ? 80u * n_rb : 60u * n_rb - 120u));
  DP_CHECK (syncs == (lte ? 124u : 127u));
  DP_CHECK (worst_pilot < 1e-4);
  DP_CHECK (worst_sync < 1e-4);
  DP_CHECK (worst_data < 1e-4);
  DP_CHECK (worst_null < 1e-4);
  /* LTE leaves DC empty; NR puts payload there. */
  DP_CHECK (lte ? dc < 1e-4 : dc > 0.3);

  /* Control: a frame from other bits moves the payload and not the
     pilots, so the payload comparison above can fail. */
  bits[d->data_bits / 2] ^= 1u;
  DP_CHECK (dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len, NULL)
            == (int64_t)d->frame_len);
  double moved = 0.0;
  p            = 0;
  for (uint32_t l = 0; l < DP_CELLULAR_N_SYM; l++)
    {
      demod (d, x, l, grid);
      for (uint32_t i = 0; i < d->n_occ; i++)
        if (d->kind[(size_t)l * d->n_occ + i] != DP_CELLULAR_RE_FIXED)
          moved = worse (moved, cabs (grid[nfh + k_of (d, i)] - pts[p++]));
    }
  DP_CHECK (moved > 0.1);

  /* The payload's refusals. */
  const char *why = NULL;
  DP_CHECK (
      dp_cellular_points (d, bits, d->data_bits - 1, pts, d->n_points, &why)
          == -1
      && why && strstr (why, "data_bits"));
  bits[0] = 2u;
  why     = NULL;
  DP_CHECK (dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len, &why)
                == -1
            && why && strstr (why, "0 or 1"));
  why = NULL;
  DP_CHECK (
      dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len - 1, &why)
          == -1
      && why && strstr (why, "frame_len"));
  free (bits);
  free (pts);
  free (x);
  free (grid);
  dp_cellular_destroy (d);
  return 0;
}

/* ── 7. Frames back to back: the tail carried over the seam ─────────── */
static int
test_frame_tail (int standard)
{
  const uint32_t       w = 6u;
  dp_cellular_state_t *a = dp_cellular_create (
      standard, 24u, 3u, DP_CELLULAR_QAM16, 0u, 0u, w, NULL);
  dp_cellular_state_t *two = dp_cellular_create (
      standard, 24u, 3u, DP_CELLULAR_QAM16, 0u, 0u, w, NULL);
  DP_REQUIRE (a && two);
  const size_t fl = a->frame_len, np = a->n_points;
  /* The reference: one Ofdm over two radio frames, the second's runs added
     as the core adds the first's (a long prefix, then six short, per 7
     symbols), so both frames are modulated in one pass with the window
     overlap-added at the seam as at any symbol boundary. */
  const uint32_t cp_long = 5u * a->n_fft / 64u;
  for (uint32_t l = 0; l < DP_CELLULAR_N_SYM; l += 7u)
    {
      /* add_run returns the run's index */
      DP_REQUIRE (dp_ofdm_add_run (two->ofdm, 0u, 1u, cp_long, 0u, l) >= 0);
      DP_REQUIRE (
          dp_ofdm_add_run (two->ofdm, 0u, 6u, DP_OFDM_CP_DEFAULT, 0u, l + 1u)
          >= 0);
    }
  uint8_t        *bits = malloc (2 * a->data_bits);
  float _Complex *pts  = malloc (2 * np * sizeof *pts);
  float _Complex *ref  = malloc ((2 * fl + w) * sizeof *ref);
  float _Complex *fa   = malloc ((fl + w) * sizeof *fa);
  float _Complex *fb   = malloc ((fl + w) * sizeof *fb);
  DP_REQUIRE (bits && pts && ref && fa && fb);
  uint32_t rng = 0x1234u;
  for (size_t j = 0; j < 2 * a->data_bits; j++)
    bits[j] = (uint8_t)(dp_xs32 (&rng) & 1u);
  for (int f = 0; f < 2; f++)
    DP_REQUIRE (dp_cellular_points (a, bits + f * a->data_bits, a->data_bits,
                                    pts + f * np, np, NULL)
                == (int64_t)np);
  dp_ofdm_reset (two->ofdm);
  DP_REQUIRE (dp_ofdm_modulate (two->ofdm, pts, 2 * np, ref, 2 * fl)
              == 2 * fl);
  DP_REQUIRE (dp_ofdm_finish (two->ofdm, w, ref + 2 * fl, w) == w);

  DP_CHECK (dp_cellular_frame_tail (a, bits, a->data_bits, fa, fl + w, NULL)
            == (int64_t)(fl + w));
  DP_CHECK (dp_cellular_frame_tail (a, bits + a->data_bits, a->data_bits, fb,
                                    fl + w, NULL)
            == (int64_t)(fl + w));
  /* frame B with A's tail added onto its start, B's own tail after it */
  double seam = 0.0, alone = 0.0, body = 0.0, tail = 0.0;
  for (size_t k = 0; k < fl; k++)
    {
      body                   = worse (body, cabsf (fa[k] - ref[k]));
      const float _Complex b = fb[k] + (k < w ? fa[fl + k] : 0.0f);
      seam                   = worse (seam, cabsf (b - ref[fl + k]));
      /* Control: B without A's tail misses the reference at the seam. */
      if (k < w)
        alone = worse (alone, cabsf (fb[k] - ref[fl + k]));
    }
  for (size_t k = 0; k < w; k++)
    tail = worse (tail, cabsf (fb[fl + k] - ref[2 * fl + k]));
  DP_CHECK (body < 1e-5);
  DP_CHECK (seam < 1e-5);
  DP_CHECK (tail < 1e-5);
  DP_CHECK (alone > 1e-3);
  /* dp_cellular_frame is the same frame, its tail dropped */
  DP_CHECK (dp_cellular_frame (a, bits, a->data_bits, fb, fl, NULL)
            == (int64_t)fl);
  DP_CHECK (memcmp (fa, fb, fl * sizeof *fa) == 0);
  /* the capacity names the tail */
  const char *why = NULL;
  DP_CHECK (
      dp_cellular_frame_tail (a, bits, a->data_bits, fa, fl + w - 1u, &why)
          == -1
      && why && strstr (why, "window"));
  free (bits);
  free (pts);
  free (ref);
  free (fa);
  free (fb);
  dp_cellular_destroy (a);
  dp_cellular_destroy (two);
  return 0;
}

/* Every row of both bandwidth tables, as the TS prints it, and the
   bandwidths neither holds:
   - LTE: TS 36.101 V20.1.0 (~/refs/3gpp/36101-k10), Table 5.6-1,
     N_RB 6/15/25/50/75/100 at 1.4/3/5/10/15/20 MHz.
   - NR: TS 38.101-1 V20.1.0 (~/refs/3gpp/38101-1-k10), Table 5.3.2-1, the
     15 kHz row, 25/35/52/79/106/133/160/188/216/242/270 at
     5/7/10/15/20/25/30/35/40/45/50 MHz. Its 3 MHz entry (15) is read as
     not held: 15 blocks cannot carry the 20-block SS/PBCH block. Above
     50 MHz the row is N/A.
   The default transform beside each is the smallest power of two, at least
   128, above 12 n_rb (LTE, DC empty) or at 12 n_rb (NR). */
static void
test_the_bandwidth_tables (void)
{
  static const struct
  {
    int      std;
    double   bw;
    uint32_t n_rb, n_fft;
  } row[] = {
    { DP_CELLULAR_LTE, 1.4e6, 6u, 128u },
    { DP_CELLULAR_LTE, 3e6, 15u, 256u },
    { DP_CELLULAR_LTE, 5e6, 25u, 512u },
    { DP_CELLULAR_LTE, 10e6, 50u, 1024u },
    { DP_CELLULAR_LTE, 15e6, 75u, 1024u },
    { DP_CELLULAR_LTE, 20e6, 100u, 2048u },
    { DP_CELLULAR_NR, 5e6, 25u, 512u },
    { DP_CELLULAR_NR, 7e6, 35u, 512u },
    { DP_CELLULAR_NR, 10e6, 52u, 1024u },
    { DP_CELLULAR_NR, 15e6, 79u, 1024u },
    { DP_CELLULAR_NR, 20e6, 106u, 2048u },
    { DP_CELLULAR_NR, 25e6, 133u, 2048u },
    { DP_CELLULAR_NR, 30e6, 160u, 2048u },
    { DP_CELLULAR_NR, 35e6, 188u, 4096u },
    { DP_CELLULAR_NR, 40e6, 216u, 4096u },
    { DP_CELLULAR_NR, 45e6, 242u, 4096u },
    { DP_CELLULAR_NR, 50e6, 270u, 4096u },
  };
  for (size_t k = 0; k < sizeof row / sizeof *row; k++)
    {
      const uint32_t n_rb
          = dp_cellular_n_rb_for_bandwidth (row[k].std, row[k].bw);
      if (n_rb != row[k].n_rb)
        DP_TEST_ERR ("std %d at %g Hz: n_rb %u, want %u", row[k].std,
                     row[k].bw, n_rb, row[k].n_rb);
      DP_CHECK (n_rb == row[k].n_rb);
      const uint32_t n_fft = dp_cellular_n_fft_default (row[k].std, n_rb);
      if (n_fft != row[k].n_fft)
        DP_TEST_ERR ("std %d at %u RB: n_fft %u, want %u", row[k].std, n_rb,
                     n_fft, row[k].n_fft);
      DP_CHECK (n_fft == row[k].n_fft);
    }
  /* bandwidths neither table holds: another standard's, between rows, past
     the last, NR's 3 MHz and 60 MHz, none, negative, and a standard that is
     neither */
  static const struct
  {
    int    std;
    double bw;
  } off[] = {
    { DP_CELLULAR_LTE, 7e6 },
    { DP_CELLULAR_LTE, 2e6 },
    { DP_CELLULAR_LTE, 25e6 },
    { DP_CELLULAR_LTE, 0.0 },
    { DP_CELLULAR_LTE, -5e6 },
    { DP_CELLULAR_NR, 1.4e6 },
    { DP_CELLULAR_NR, 3e6 },
    { DP_CELLULAR_NR, 12e6 },
    { DP_CELLULAR_NR, 60e6 },
    { DP_CELLULAR_NR, 0.0 },
    { 2, 20e6 },
    { -1, 20e6 },
  };
  for (size_t k = 0; k < sizeof off / sizeof *off; k++)
    {
      const uint32_t n_rb
          = dp_cellular_n_rb_for_bandwidth (off[k].std, off[k].bw);
      if (n_rb != 0u)
        DP_TEST_ERR ("std %d at %g Hz: n_rb %u, want 0", off[k].std, off[k].bw,
                     n_rb);
      DP_CHECK (n_rb == 0u);
    }
}

/* A block count no 32-bit power of two holds returns 0 rather than doubling
   past 2^31 to 0 and looping; the largest one that fits is 2^31. */
static void
test_the_default_transform_is_bounded (void)
{
  DP_CHECK (dp_cellular_n_fft_default (DP_CELLULAR_NR, 178956970u)
            == 2147483648u);
  DP_CHECK (dp_cellular_n_fft_default (DP_CELLULAR_NR, 178956971u) == 0u);
  DP_CHECK (dp_cellular_n_fft_default (DP_CELLULAR_LTE, UINT32_MAX) == 0u);
}

/* The control region's range is TS 36.211 V19.3.0 Table 6.7-1's "All other
   cases" row for LTE (an FDD, non-MBSFN subframe without positioning
   reference signals): 1 to 3 symbols when N_RB^DL > 10, 2 to 4 when
   N_RB^DL <= 10. NR's CORESET is 1 to 3 (TS 38.211 7.3.2.2). The edges,
   both sides of N_RB = 10, and the frame built at each accepted value. */
static void
test_the_control_region_follows_table_6_7_1 (void)
{
  static const struct
  {
    int      std;
    uint32_t n_rb, cs;
    int      ok;
  } row[] = {
    { DP_CELLULAR_LTE, 6u, 1u, 0 },  { DP_CELLULAR_LTE, 6u, 2u, 1 },
    { DP_CELLULAR_LTE, 6u, 4u, 1 },  { DP_CELLULAR_LTE, 6u, 5u, 0 },
    { DP_CELLULAR_LTE, 10u, 1u, 0 }, { DP_CELLULAR_LTE, 10u, 4u, 1 },
    { DP_CELLULAR_LTE, 11u, 1u, 1 }, { DP_CELLULAR_LTE, 11u, 4u, 0 },
    { DP_CELLULAR_LTE, 15u, 1u, 1 }, { DP_CELLULAR_LTE, 15u, 3u, 1 },
    { DP_CELLULAR_LTE, 15u, 4u, 0 }, { DP_CELLULAR_NR, 24u, 1u, 1 },
    { DP_CELLULAR_NR, 24u, 3u, 1 },  { DP_CELLULAR_NR, 24u, 4u, 0 },
  };
  for (size_t k = 0; k < sizeof row / sizeof row[0]; k++)
    {
      const char          *why = NULL;
      dp_cellular_state_t *c
          = dp_cellular_create (row[k].std, row[k].n_rb, 1u, DP_CELLULAR_QPSK,
                                0u, row[k].cs, 0u, &why);
      if ((c != NULL) != row[k].ok)
        DP_TEST_ERR ("std %d n_rb %u control_symbols %u: %s", row[k].std,
                     row[k].n_rb, row[k].cs, c ? "accepted" : why);
      DP_CHECK ((c != NULL) == row[k].ok);
      if (!c)
        DP_CHECK (why && strstr (why, "Table 6.7-1") != NULL);
      dp_cellular_destroy (c);
    }
}

/* The header's reserved zeros render as zero: on each subframe's first
   control symbol and on PBCH's symbols 0 and 1 of slot 1 (the central 72),
   every subcarrier with i mod 3 = v_shift mod 3 that is not port 0's pilot.
   At three cells, v_shift 0, 1 and 2, so the class moves; control: the
   other two classes on the control symbol carry stand-ins, and are not
   zero. And the stand-ins are QPSK at a 64-QAM payload: every stand-in
   point has |re| = |im| at one magnitude, where the payload's take more
   than three. */
static int
test_reserved_zeros_and_stand_ins (void)
{
  for (uint32_t cell = 0; cell < 3u; cell++)
    {
      dp_cellular_state_t *d = dp_cellular_create (
          DP_CELLULAR_LTE, 6u, cell, DP_CELLULAR_QAM64, 0, 0, 0, NULL);
      DP_REQUIRE (d != NULL);
      uint8_t         *bits = malloc (d->data_bits);
      float _Complex  *pts  = malloc (d->n_points * sizeof *pts);
      float _Complex  *x    = malloc (d->frame_len * sizeof *x);
      double _Complex *grid = malloc (d->n_fft * sizeof *grid);
      DP_REQUIRE (bits && pts && x && grid);
      uint32_t rng = 0x5EEDu + cell;
      for (size_t j = 0; j < d->data_bits; j++)
        bits[j] = (uint8_t)(dp_xs32 (&rng) & 1u);
      DP_REQUIRE (
          dp_cellular_points (d, bits, d->data_bits, pts, d->n_points, NULL)
          == (int64_t)d->n_points);
      DP_REQUIRE (
          dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len, NULL)
          == (int64_t)d->frame_len);
      const uint32_t half = d->n_occ / 2u, nfh = d->n_fft / 2u;
      double         worst_zero = 0.0, least_other = 1e9;
      size_t         zeros  = 0;
      const uint32_t syms[] = { 0u, 14u, 70u, 7u, 8u };
      for (size_t q = 0; q < sizeof syms / sizeof syms[0]; q++)
        {
          const uint32_t l = syms[q];
          demod (d, x, l, grid);
          for (uint32_t i = 0; i < d->n_occ; i++)
            {
              const int pbch = l == 7u || l == 8u;
              if (pbch && (i < half - 36u || i >= half + 36u))
                continue;
              const double mag   = cabs (grid[nfh + k_of (d, i)]);
              const int    pilot = l % 7u == 0u && i % 6u == cell % 6u;
              if (i % 3u == cell % 3u && !pilot)
                {
                  worst_zero = worse (worst_zero, mag);
                  zeros++;
                }
              else if (!pbch && !pilot && mag < least_other)
                least_other = mag;
            }
        }
      if (worst_zero >= 1e-4)
        DP_TEST_ERR ("cell %u: a reserved zero at %g", cell, worst_zero);
      DP_CHECK (worst_zero < 1e-4);
      DP_CHECK (zeros > 0u);
      DP_CHECK (least_other > 0.1); /* control */

      double standin_mag = -1.0, worst_qpsk = 0.0;
      double mags[8];
      size_t n_mags = 0, p = 0;
      for (size_t at = 0; at < (size_t)DP_CELLULAR_N_SYM * d->n_occ; at++)
        {
          if (d->kind[at] == DP_CELLULAR_RE_FIXED)
            continue;
          const float _Complex v = pts[p++];
          const double m         = cabs (v);
          if (d->kind[at] == DP_CELLULAR_RE_STANDIN)
            {
              if (standin_mag < 0.0)
                standin_mag = m;
              worst_qpsk = worse (worst_qpsk,
                                  fabs (fabs (crealf (v)) - fabs (cimagf (v)))
                                      + fabs (m - standin_mag));
            }
          else
            {
              int seen = 0;
              for (size_t k = 0; k < n_mags; k++)
                seen |= fabs (mags[k] - m) < 1e-4;
              if (!seen && n_mags < 8u)
                mags[n_mags++] = m;
            }
        }
      DP_CHECK (p == d->n_points);
      DP_CHECK (standin_mag > 0.0);
      DP_CHECK (worst_qpsk < 1e-5);
      DP_CHECK (n_mags > 3u); /* control: the payload is not QPSK */
      free (bits);
      free (pts);
      free (x);
      free (grid);
      dp_cellular_destroy (d);
    }
  return 0;
}

/* points() and frame_tail()'s documented edges: a capacity one short of
   n_points is refused with its reason and writes nothing; frame_tail at a
   window of 0 is the frame alone, frame_len samples equal to frame()'s. */
static int
test_points_capacity_and_tail_at_window_0 (void)
{
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_NR, 24u, 3u, DP_CELLULAR_QPSK, 0, 0, 0, NULL);
  DP_REQUIRE (d != NULL);
  uint8_t        *bits = calloc (d->data_bits, 1);
  float _Complex *pts  = malloc (d->n_points * sizeof *pts);
  float _Complex *x    = malloc (d->frame_len * sizeof *x);
  float _Complex *y    = malloc ((d->frame_len + 1u) * sizeof *y);
  DP_REQUIRE (bits && pts && x && y);
  for (size_t k = 0; k < d->n_points; k++)
    pts[k] = 7.0f;
  const char *why = NULL;
  DP_CHECK (
      dp_cellular_points (d, bits, d->data_bits, pts, d->n_points - 1u, &why)
      == -1);
  DP_CHECK (why && strstr (why, "smaller than n_points"));
  DP_CHECK (pts[0] == 7.0f);
  DP_CHECK (dp_cellular_points (d, bits, d->data_bits, pts, d->n_points, NULL)
            == (int64_t)d->n_points); /* control: the exact capacity */
  y[d->frame_len] = 7.0f;
  DP_CHECK (dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len, NULL)
            == (int64_t)d->frame_len);
  DP_CHECK (
      dp_cellular_frame_tail (d, bits, d->data_bits, y, d->frame_len, NULL)
      == (int64_t)d->frame_len);
  DP_CHECK (memcmp (x, y, d->frame_len * sizeof *x) == 0);
  DP_CHECK (y[d->frame_len] == 7.0f);
  free (bits);
  free (pts);
  free (x);
  free (y);
  dp_cellular_destroy (d);
  return 0;
}

int
main (void)
{
  test_the_bandwidth_tables ();
  test_the_control_region_follows_table_6_7_1 ();
  test_reserved_zeros_and_stand_ins ();
  test_points_capacity_and_tail_at_window_0 ();
  test_the_default_transform_is_bounded ();
  test_gold3gpp ();
  test_rs_sequence ();
  test_mapper ();
  test_refusals ();
  test_counts ();
  test_frame (DP_CELLULAR_LTE);
  test_frame (DP_CELLULAR_NR);
  test_frame_tail (DP_CELLULAR_LTE);
  test_frame_tail (DP_CELLULAR_NR);
  DP_TEST_END ("test_cellular_core");
}

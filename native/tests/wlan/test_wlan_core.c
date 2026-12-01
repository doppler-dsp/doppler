/**
 * @file test_wlan_core.c
 * @brief Unit tests for the 802.11 non-HT builders.
 *
 * What this file claims, and what it does not. The standard's literal tables
 * (the RATE bits, the L-STF and L-LTF values and their scales, the
 * constellation labels where they differ from the library's, and the second
 * interleaver permutation) are dp_wlan_tables_standard(), and section 9 holds
 * the RATE bits, both training sequences, the constellation encodings and the
 * 2/3 and 3/4 puncture masks against their printed form (docs/design/wlan.md
 * section 9), and the second permutation by its worked 16-QAM example and by a
 * re-derivation of the printed equation. The tests of
 * the machinery run on a SYNTHETIC table built here, so what they pin does not
 * depend on a transcription; they claim no conformance with any 802.11 text.
 * What they pin is what is derivable: the counts and lengths from the
 * checked numbers, the field offsets of the layout, the chain's own
 * inverses, the CRC by its catalogue check value, the scrambler by its
 * recurrence, the BCC by its generators' impulse response, and the pilot
 * polarity by the 127 values ETSI TS 101 475 V1.3.1 prints, with a shift
 * register written here as a second check. That SIGNAL takes the first of
 * them is not checked. Section 13 compares all eight rates with a
 * chain written in this file: the bits, the points, and the samples of the
 * L-STF, L-LTF, SIGNAL and Data at M = 1 and 2, with no window. The comment
 * above ref_rate_t says which source prints each of its rules, and which of
 * them none does.
 *
 * Sections:
 *   1. Rates: the counts the checked numbers give, and the symbol count
 *   2. The BCC: generators, the impulse response, the puncture patterns
 *   3. The scrambler: the recurrence, the two spellings, the 127 states
 *   4. The minimal MAC and the FCS
 *   5. The SIGNAL and Data bits
 *   6. Interleaving and mapping
 *   7. The points, and the refusals that change nothing
 *   8. The PPDU: lengths, periodicity, prefixes, pilots, the data tones
 *   9. The standard's tables against their printed form
 *   10. Power, scale, oversampling, the window, the object and its refusals
 *   11. The scrambler's seed, for all 127 states
 *   12. The stages on the object, their refusals, and rate resolution
 *   13. All eight rates against a chain written here: the bits, the points,
 *       and the samples of every field at M = 1 and 2 with no window
 */
#include "doppler/dp_interleave.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/wlan/wlan_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "wlan_ppdu_m1_oracle.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWOPI 6.283185307179586

/* Eq. (17-16) and (17-17) as posted on #3109, written here with no code of
 * the library's: the second interleaver permutation,
 *   s = max (N_BPSC / 2, 1)
 *   j = s * floor (i / s) + (i + N_CBPS - floor (16 i / N_CBPS)) mod s.
 * A RE-DERIVATION from the printed equation, not a printed table: a misread
 * equation would be shared with the table under test. `flip` is the control,
 * the same formula with the sign of the floor term reversed (the slip an
 * audit named), which must disagree with the table somewhere. */
static size_t
ref_perm2 (size_t i, size_t n_cbps, size_t n_bpsc, int flip)
{
  const size_t s = n_bpsc / 2 > 1 ? n_bpsc / 2 : 1;
  const size_t f = 16 * i / n_cbps;
  const size_t t = flip ? i + n_cbps + f : i + n_cbps - f;
  return s * (i / s) + t % s;
}

/* Figure 17-9 as posted on #3109: the bits SENT from each period of the
 * encoder's outputs A0 B0 A1 B1 (A2 B2), as printed ("A0" is the first
 * encoder's output for source bit 0). The mask a builder carries has bit
 * 2 * i + (B ? 1 : 0) set for each one sent. */
static uint32_t
mask_from_sent (const char *const *sent, size_t n)
{
  uint32_t m = 0;
  for (size_t q = 0; q < n; q++)
    m |= 1u << (2u * (unsigned)(sent[q][1] - '0') + (sent[q][0] == 'B'));
  return m;
}

/* ── The reference chain ─────────────────────────────────────────────────
 * A PSDU to the 53 subcarriers of SIGNAL and of every Data symbol, written
 * here from the rules, with none of the library's WLAN, scrambler,
 * convolutional-code, interleaver or mapper code. Where each step comes from:
 *
 *   - printed in ETSI TS 101 475 V1.3.1 (HIPERLAN/2's physical layer):
 *     x^7 + x^4 + 1 and a worked example (5.2); 133 then 171 from a zero
 *     register, with six zero tail bits that aren't scrambled (5.3.1.1);
 *     what 3/4 sends (5.3.2); both interleaver steps (5.4); the encodings
 *     and K_MOD (5.5); the carriers each point goes on, the pilots' carriers
 *     and signs, the 64 + 16 samples and the 127 p_n (5.6); the training
 *     sequences (5.7.1). Its 9/16 rate, P1 puncturing and bursts aren't
 *     802.11's and aren't used.
 *   - printed in Keysight 5988-3762, table 3.1.1 (p. 26), an application
 *     note that gives 802.11a's values, so it isn't independent of IEEE: each
 * 20 MHz rate's modulation, code rate, N_BPSC, N_CBPS and N_DBPS.
 *   - NOT INDEPENDENT OF IEEE: the next two repeat or describe its values.
 *     ES 202 663 takes its rates from IEEE 802.11:2007. EN 302 663's annex
 *     C is informative and describes IEEE 802.11-2016.
 *   - printed in ETSI ES 202 663 V1.1.0 (a FINAL DRAFT), table 3: the RATE
 *     bits, modulation, code rate and the rates at 20 and 10 MHz.
 *   - printed in ETSI EN 302 663 V1.3.1, annex C: the modulation, code rate,
 *     N_CBPS and N_DBPS at 10 MHz (table C.1), and the fields' order and
 *     sizes (figure C.1). 2/3 is only a code rate in all three: none says
 *     which bit isn't sent.
 *   - checked by hand against IEEE Std 802.11 (posted on #3109): the SIGNAL
 *     field's bit order, and what 2/3 sends, which no source above prints.
 *   - NOT CHECKED, our own reading: SERVICE is zeros, each octet goes least
 *     significant bit first, SERVICE and the pad are scrambled with the
 *     PSDU, and SIGNAL takes p_0. TS 101 475 gives one p_n to each payload
 *     symbol and has no SIGNAL field, so it can't show where SIGNAL is.
 *
 * A match with another document supports a rule. It doesn't show that this
 * library meets IEEE 802.11.
 * Nor can this chain see a rule that it and the library misread alike. */
typedef struct
{
  unsigned       bpsc;
  dp_wlan_code_t code;
  unsigned       dbps;
  const char    *rate;    /* R1 R2 R3 R4, Table 17-6                    */
  size_t         len2;    /* the first PSDU length that pads by 2 bits  */
  size_t         pad_max; /* the most any length pads, found by a
                             search over 1 to 4095 in section 13        */
  int      modulation;    /* 0 BPSK, 1 QPSK, 2 16-QAM, 3 64-QAM         */
  unsigned cbps;          /* Keysight 5988-3762, table 3.1.1           */
  unsigned mbps, kbps10;  /* ES 202 663, table 3, at 20 and 10 MHz      */
} ref_rate_t;

static const ref_rate_t REF_RATES[8] = {
  { 1, WLAN_CODE_1_2, 24, "1101", 3, 18, 0, 48, 6, 3000 },
  { 1, WLAN_CODE_3_4, 36, "1111", 6, 34, 0, 48, 9, 4500 },
  { 2, WLAN_CODE_1_2, 48, "0101", 3, 42, 1, 96, 12, 6000 },
  { 2, WLAN_CODE_3_4, 72, "0111", 6, 66, 1, 96, 18, 9000 },
  { 4, WLAN_CODE_1_2, 96, "1001", 9, 90, 2, 192, 24, 12000 },
  { 4, WLAN_CODE_3_4, 144, "1011", 15, 138, 2, 192, 36, 18000 },
  { 6, WLAN_CODE_2_3, 192, "0001", 21, 186, 3, 288, 48, 24000 },
  { 6, WLAN_CODE_3_4, 216, "0011", 24, 210, 3, 288, 54, 27000 },
};

/* p_0 .. p_126 as TS 101 475 V1.3.1, 5.6, prints them: + is 1, - is -1. */
static const char ETSI_PN[]
    = "++++---+----++-+--++-++-++++++-+++-++--+++-+---+-+--+--+++++--++"
      "--+-+-++---++----+--+-++++-+-+-+-----+-++-+-+++--+---+++-------";

/* The columns of `row` that aren't the library's for row `i` of its rate
 * table, one bit each. Keysight 5988-3762, table 3.1.1 (p. 26), prints all
 * but the last two at 20 MHz. EN 302 663, table C.1, prints the same
 * modulation, code rate, N_CBPS and N_DBPS at 10 MHz. ES 202 663, table 3,
 * prints the modulation, code rate, RATE bits and both rates. The rate at 10
 * MHz is N_DBPS over the 8 us symbol of EN 302 663, annex C. */
enum
{
  COL_MBPS,
  COL_MODULATION,
  COL_CODE,
  COL_BPSC,
  COL_CBPS,
  COL_DBPS,
  COL_RATE_BITS,
  COL_KBPS10,
  N_COLS
};

static unsigned
rate_row_wrong (const ref_rate_t *row, size_t i)
{
  const dp_wlan_signal_rate_t *t
      = &dp_wlan_tables_standard ()->signal_rates[i];
  const dp_wlan_rate_t *r = &t->rate;
  uint8_t               sig[WLAN_SIG_BITS];
  unsigned              mbps = 0, bad = 0;
  if (dp_wlan_signal_bits (dp_wlan_tables_standard (), r, 100, sig)
      != WLAN_SIG_BITS)
    return (1u << N_COLS) - 1u;
  dp_wlan_mbps (dp_wlan_tables_standard (), r, &mbps);
  bad |= (unsigned)(mbps != row->mbps) << COL_MBPS;
  bad |= (unsigned)(dp_wlan_n_bpsc (row->modulation) != r->n_bpsc)
         << COL_MODULATION;
  bad |= (unsigned)(r->code != row->code) << COL_CODE;
  bad |= (unsigned)(r->n_bpsc != row->bpsc) << COL_BPSC;
  bad |= (unsigned)(dp_wlan_n_cbps (r) != row->cbps) << COL_CBPS;
  bad |= (unsigned)(dp_wlan_n_dbps (r) != row->dbps) << COL_DBPS;
  for (int b = 0; b < 4; b++)
    if (sig[b] != (uint8_t)(row->rate[b] - '0'))
      bad |= 1u << COL_RATE_BITS;
  bad |= (unsigned)(dp_wlan_n_dbps (r) * 1000u != 8u * row->kbps10)
         << COL_KBPS10;
  return bad;
}

/* The register x1 .. x7 of x^7 + x^4 + 1, `state` with x1 its most
 * significant bit: the output is x7 xor x4, and goes back in at x1. */
static void
ref_scramble (unsigned state, size_t n, uint8_t *out)
{
  uint8_t x[8];
  for (int i = 1; i <= 7; i++)
    x[i] = (uint8_t)((state >> (7 - i)) & 1u);
  for (size_t k = 0; k < n; k++)
    {
      out[k] = x[7] ^ x[4];
      for (int i = 7; i > 1; i--)
        x[i] = x[i - 1];
      x[1] = out[k];
    }
}

/* The symbols a PSDU needs, by counting up. */
static size_t
ref_n_sym (const ref_rate_t *r, size_t len)
{
  size_t n = 1;
  while (n * r->dbps < 16 + 8 * len + 6)
    n++;
  return n;
}

/* The Data field's n_sym * N_DBPS bits. */
static void
ref_data_bits (const ref_rate_t *r, const uint8_t *psdu, size_t len,
               unsigned state, size_t n_sym, uint8_t *out)
{
  const size_t n = n_sym * r->dbps;
  ref_scramble (state, n, out);
  for (size_t i = 0; i < len; i++)
    for (unsigned b = 0; b < 8; b++)
      out[16 + 8 * i + b] ^= (uint8_t)((psdu[i] >> b) & 1u);
  for (size_t i = 0; i < 6; i++)
    out[16 + 8 * len + i] = 0;
}

/* One group's point, from the printed levels. B0 is bits[0]. */
static double _Complex ref_point (unsigned bpsc, const uint8_t *b)
{
  static const int l16[4] = { -3, -1, 3, 1 }; /* 00 01 10 11 */
  static const int l64[8] = { -7, -5, -1, -3, 7, 5, 1, 3 };
  switch (bpsc)
    {
    case 1:
      return b[0] ? 1 : -1;
    case 2:
      return ((b[0] ? 1 : -1) + (b[1] ? 1 : -1) * I) / sqrt (2.0);
    case 4:
      return (l16[2 * b[0] + b[1]] + l16[2 * b[2] + b[3]] * I) / sqrt (10.0);
    default:
      return (l64[4 * b[0] + 2 * b[1] + b[2]]
              + l64[4 * b[3] + 2 * b[4] + b[5]] * I)
             / sqrt (42.0);
    }
}

/* A field's bits to its points: 133 and 171 over the newest bit and the six
 * before it, the sent list, both permutations and the encoding. Returns the
 * points written. */
static size_t
ref_points (unsigned bpsc, dp_wlan_code_t code, const uint8_t *in, size_t n,
            double _Complex *out)
{
  /* which of A0 B0 A1 B1 A2 B2 is sent, and how many source bits repeat */
  const char  *sent = code == WLAN_CODE_1_2   ? "11"
                      : code == WLAN_CODE_2_3 ? "1110"
                                              : "111001";
  const size_t per = strlen (sent), cbps = 48u * bpsc;
  uint8_t      sym[288], d[7]            = { 0 };
  size_t       at = 0, got = 0;
  for (size_t k = 0; k < n; k++)
    {
      for (int i = 6; i > 0; i--)
        d[i] = d[i - 1];
      d[0]                = in[k];
      const uint8_t ab[2] = { d[0] ^ d[2] ^ d[3] ^ d[5] ^ d[6],
                              d[0] ^ d[1] ^ d[2] ^ d[3] ^ d[6] };
      for (size_t j = 0; j < 2; j++)
        {
          if (sent[(2 * k + j) % per] == '0')
            continue;
          const size_t i = (cbps / 16) * (at % 16) + at / 16;
          sym[ref_perm2 (i, cbps, bpsc, 0)] = ab[j];
          if (++at < cbps)
            continue;
          at = 0;
          for (size_t q = 0; q < 48; q++)
            out[got++] = ref_point (bpsc, sym + q * bpsc);
        }
    }
  return got;
}

/* Everything a PPDU's SIGNAL (symbol 0) and Data symbols carry. */
typedef struct
{
  size_t           n_sym; /* Data symbols                      */
  uint8_t         *bits;  /* the Data field's                  */
  double _Complex *pts;   /* 48 of SIGNAL, then 48 a Data one  */
} ref_ppdu_t;

/* A fixture that cannot be built stops the test (DP_REQUIRE returns int). */
#define NEED(c)                                                               \
  do                                                                          \
    {                                                                         \
      if (!(c))                                                               \
        {                                                                     \
          DP_TEST_ERR ("FAIL fixture: %s\n", #c);                             \
          exit (1);                                                           \
        }                                                                     \
    }                                                                         \
  while (0)

static ref_ppdu_t
ref_ppdu (const ref_rate_t *r, const uint8_t *psdu, size_t len, unsigned state)
{
  ref_ppdu_t f;
  uint8_t    sig[24] = { 0 };
  f.n_sym            = ref_n_sym (r, len);
  f.bits             = malloc (f.n_sym * r->dbps);
  f.pts              = malloc (48 * (1 + f.n_sym) * sizeof *f.pts);
  NEED (f.bits && f.pts);
  for (int i = 0; i < 4; i++)
    sig[i] = (uint8_t)(r->rate[i] - '0');
  for (int i = 0; i < 12; i++)
    sig[5 + i] = (uint8_t)((len >> i) & 1u);
  for (int i = 0; i < 17; i++)
    sig[17] ^= sig[i];
  NEED (ref_points (1, WLAN_CODE_1_2, sig, 24, f.pts) == 48);
  ref_data_bits (r, psdu, len, state, f.n_sym, f.bits);
  NEED (ref_points (r->bpsc, r->code, f.bits, f.n_sym * r->dbps, f.pts + 48)
        == 48 * f.n_sym);
  return f;
}

static void
ref_free (ref_ppdu_t *f)
{
  free (f->bits);
  free (f->pts);
}

/* The pilots a grid is compared with: their subcarriers and values, and the
 * polarity's period and SIGNAL's place in it. */
typedef struct
{
  int    k[4];
  double v[4];
  size_t period, first;
} ref_pilots_t;

static const ref_pilots_t REF_PILOTS
    = { { -21, -7, 7, 21 }, { 1, 1, 1, -1 }, 127, 0 };

/* S_B and S_C, k = -26 .. 26, as TS 101 475 V1.3.1, 5.7.1, prints them: S_B
 * is this sign times (1 + j) sqrt (13/6), S_C is this. They are the L-STF's
 * and the L-LTF's values (Eq. (17-6) and (17-8), checked by hand, #3109). */
static const int ETSI_SB[53]
    = { 0,  0, 1, 0, 0, 0, -1, 0, 0, 0, 1, 0, 0,  0, -1, 0, 0,  0,
        -1, 0, 0, 0, 1, 0, 0,  0, 0, 0, 0, 0, -1, 0, 0,  0, -1, 0,
        0,  0, 1, 0, 0, 0, 1,  0, 0, 0, 1, 0, 0,  0, 1,  0, 0 };
static const int ETSI_SC[53]
    = { 1,  1,  -1, -1, 1,  1, -1, 1,  -1, 1, 1,  1,  1,  1, 1,  -1, -1, 1,
        1,  -1, 1,  -1, 1,  1, 1,  1,  0,  1, -1, -1, 1,  1, -1, 1,  -1, 1,
        -1, -1, -1, -1, -1, 1, 1,  -1, -1, 1, -1, 1,  -1, 1, 1,  1,  1 };

/* The most a subcarrier read from 64 M samples by bins_out() can be out by,
 * as a share of the l2 norm of everything in the symbol. A symbol's render
 * is within this share of the exact sum in relative l2, and by Parseval no
 * one subcarrier is out by more than the whole error. With L = log2 (64 M)
 * and u = 2^-24:
 *   L eta / (1 - L eta)  the float32 transform (test_ofdm_core.c, section
 *                        11, which derives eta)
 *   + u                  the multiply by the scale
 *   + u                  the scale, 1 / sqrt (52), made a float
 *   + 2 u                a point's, or the L-STF value's, own rounding
 * That is 9.41e-6 at M = 1 and 1.09e-5 at M = 2. The limits, set before they
 * were first used, are 1e-5 and 1.2e-5. Two 64-QAM points are 0.31 apart,
 * and the largest norm makes either limit at most 1.3e-4. */
static double
grid_bound (unsigned m)
{
  const double u = ldexp (1.0, -24), mu = 20.0 * u;
  const double g4  = 4.0 * u / (1.0 - 4.0 * u);
  const double eta = mu + g4 * (sqrt (2.0) + mu);
  const double el  = log2 (64.0 * m) * eta;
  return el / (1.0 - el) + 4.0 * u;
}

static double
grid_limit (unsigned m)
{
  return m == 1 ? 1e-5 : 1.2e-5;
}

/* All 64 M subcarriers of `body`, by a naive DFT in double over its 64 M
 * samples, against `want` (index k + 32 M), at the scale 1 / sqrt (52) that
 * holds at every M. `out[i]` is 1 for each that isn't; returns how many.
 * M is 1 or 2. */
enum
{
  GRID_MAX = 128
};

static size_t
bins_out (const float _Complex *body, unsigned m, const double _Complex *want,
          uint8_t *out)
{
  static double _Complex w[2][GRID_MAX];
  static int made;
  const int  n    = 64 * (int)m;
  double     norm = 0;
  size_t     bad  = 0;
  if (!made)
    for (int q = 0; q < 2; q++)
      for (int i = 0; i < 64 << q; i++)
        w[q][i] = cexp (-TWOPI * i / (double)(64 << q) * I);
  made = 1;
  for (int i = 0; i < n; i++)
    norm += creal (want[i] * conj (want[i]));
  for (int k = -n / 2; k < n / 2; k++)
    {
      double _Complex acc = 0;
      for (int i = 0; i < n; i++)
        acc += (double _Complex)body[i]
               * w[m - 1][(unsigned)(k * i) & (unsigned)(n - 1)];
      acc *= sqrt (52.0) / (double)n;
      out[k + n / 2]
          = cabs (acc - want[k + n / 2]) > grid_limit (m) * sqrt (norm);
      bad += out[k + n / 2];
    }
  return bad;
}

/* Where subcarrier k's value is looked for: bin k, or bin 64 M + k when k is
 * negative. `alias` is the wrong case, bin 64 + k whatever M is. Both give
 * the same samples at every M-th instant, so only all 64 M samples tell
 * them apart. */
static int
grid_at (int k, unsigned m, int alias)
{
  return (alias && k < 0 ? 64 + k : k) + 32 * (int)m;
}

/* The subcarriers of SIGNAL and every Data symbol of `x`, a PPDU at M with
 * no window, that aren't the reference's: pilots in `*bad_p`, and data and
 * null ones in the return. */
static size_t
grid_errors (const float _Complex *x, unsigned m, const ref_ppdu_t *f,
             const ref_pilots_t *pl, int alias, size_t *bad_p)
{
  size_t bad = 0;
  *bad_p     = 0;
  for (size_t s = 0; s <= f->n_sym; s++)
    {
      const double p = ETSI_PN[(pl->first + s) % pl->period] == '-' ? -1 : 1;
      double _Complex want[GRID_MAX] = { 0 };
      uint8_t is_pilot[GRID_MAX]     = { 0 }, out[GRID_MAX];
      size_t  d                      = 0;
      for (int i = 0; i < 4; i++)
        {
          is_pilot[grid_at (pl->k[i], m, alias)] = 1;
          want[grid_at (pl->k[i], m, alias)]     = pl->v[i] * p;
        }
      for (int k = -26; k <= 26; k++)
        if (k && !is_pilot[grid_at (k, m, alias)])
          want[grid_at (k, m, alias)] = f->pts[48 * s + d++];
      bins_out (x + (size_t)m * (320 + 80 * s + 16), m, want, out);
      for (unsigned i = 0; i < 64u * m; i++)
        if (out[i] && is_pilot[i])
          ++*bad_p;
        else
          bad += out[i];
    }
  return bad;
}

/* What a training field could be in place of its printed sequence. */
enum
{
  TRAIN_PRINTED,
  TRAIN_MIRRORED, /* k and -k exchanged           */
  TRAIN_SCALED,   /* 1% over                      */
  TRAIN_ALIAS     /* negative k at 64 + k (M > 1) */
};

/* The subcarriers of both 64 M-sample periods of the finished L-STF, or of
 * the L-LTF's two long symbols (`ltf`), that aren't the printed sequence's. */
static size_t
training_errors (const float _Complex *x, unsigned m, int ltf, int how)
{
  size_t bad = 0;
  for (size_t half = 0; half < 2; half++)
    {
      double _Complex want[GRID_MAX] = { 0 };
      uint8_t out[GRID_MAX];
      for (int k = -26; k <= 26; k++)
        {
          const int i = how == TRAIN_MIRRORED ? 26 - k : 26 + k;
          const double _Complex v
              = ltf ? ETSI_SC[i] : ETSI_SB[i] * sqrt (13.0 / 6.0) * (1 + I);
          if (v != 0)
            want[grid_at (k, m, how == TRAIN_ALIAS)]
                = v * (how == TRAIN_SCALED ? 1.01 : 1.0);
        }
      bad += bins_out (x + (size_t)m * ((ltf ? 192 : 0) + 64 * half), m, want,
                       out);
    }
  return bad;
}

/* A PPDU of `len` octets with no window, from its points to its samples,
 * against the reference. Each failure names its check and prints the rate,
 * length and M it was at. */
static void
check_samples (const ref_rate_t *R, const uint8_t *psdu, size_t len,
               unsigned m)
{
  const dp_wlan_tables_t *T   = dp_wlan_tables_standard ();
  const dp_wlan_rate_t    r   = { R->bpsc, R->code };
  ref_ppdu_t              f   = ref_ppdu (R, psdu, len, 93);
  const size_t            np  = 48 * (1 + f.n_sym);
  const size_t            n   = m * (400 + 80 * f.n_sym);
  float _Complex         *pts = calloc (np, sizeof *pts);
  float _Complex         *x   = calloc (n, sizeof *x);
  size_t                  bad_p;
  int                     ok     = 1;
  const int               before = dp_test_fails_;
  NEED (pts && x);
  DP_CHECK_MSG (dp_wlan_points (T, &r, psdu, len, 93, pts, np) == np,
                "the points are made");
  for (size_t i = 0; i < np; i++)
    ok &= cabs ((double _Complex)pts[i] - f.pts[i]) < 1e-5;
  DP_CHECK_MSG (ok, "every point of SIGNAL and Data");
  DP_CHECK_MSG (dp_wlan_ppdu (T, &r, psdu, len, 93, 0, m, x, n) == n,
                "the samples are made");
  const size_t bad = grid_errors (x, m, &f, &REF_PILOTS, 0, &bad_p);
  if (m == 1)
    {
      DP_CHECK_MSG (bad == 0, "every data and null subcarrier of the "
                              "samples");
      DP_CHECK_MSG (bad_p == 0, "every pilot of the samples");
    }
  else
    DP_CHECK_MSG (bad + bad_p == 0,
                  "all 128 bins of SIGNAL and Data at M = 2");
  DP_CHECK_MSG (training_errors (x, m, 0, TRAIN_PRINTED) == 0,
                "the finished L-STF against TS 101 475's S_B");
  DP_CHECK_MSG (training_errors (x, m, 1, TRAIN_PRINTED) == 0,
                "the finished L-LTF against TS 101 475's S_C");
  if (dp_test_fails_ != before)
    printf ("  at %u Mb/s, %zu octets, M = %u\n", R->mbps, len, m);
  free (pts);
  free (x);
  ref_free (&f);
}

/* The standard's printed tables against `t`, each 1 when all of it agrees,
 * so a table with one wrong value is the check's own control. */
static int
rate_bits_ok (const dp_wlan_tables_t *t)
{
  int ok = 1;
  for (int i = 0; i < 8; i++)
    {
      const dp_wlan_rate_t r = { REF_RATES[i].bpsc, REF_RATES[i].code };
      uint8_t              sig[WLAN_SIG_BITS];
      ok &= dp_wlan_signal_bits (t, &r, 100, sig) == WLAN_SIG_BITS;
      for (int b = 0; ok && b < 4; b++)
        ok &= sig[b] == (uint8_t)(REF_RATES[i].rate[b] - '0');
    }
  return ok;
}

/* `t`'s two sequences against ETSI_SB and ETSI_SC. */
static int
training_ok (const dp_wlan_tables_t *t)
{
  const double sq = sqrt (13.0 / 6.0);
  int          ok = 1;
  for (int i = 0; i < 53; i++)
    ok &= fabs (crealf (t->stf[i]) - ETSI_SB[i] * sq) < 1e-6
          && fabs (cimagf (t->stf[i]) - ETSI_SB[i] * sq) < 1e-6
          && crealf (t->ltf[i]) == (float)ETSI_SC[i]
          && cimagf (t->ltf[i]) == 0.0f;
  return ok;
}

/* Figure 17-10, Tables 17-14 to 17-18: every group of `nb` bits. */
static int
encoding_ok (const dp_wlan_tables_t *t, unsigned nb)
{
  int ok = 1;
  for (unsigned v = 0; v < 1u << nb; v++)
    {
      uint8_t bits[6];
      float _Complex pt = 0;
      for (unsigned b = 0; b < nb; b++)
        bits[b] = (uint8_t)((v >> b) & 1u); /* B0 first */
      ok &= dp_wlan_map (t, nb, bits, nb, &pt) == 1
            && cabs ((double _Complex)pt - ref_point (nb, bits)) < 1e-5;
    }
  return ok;
}

/* ── Synthetic tables: NOT the standard's ────────────────────────────── */

static float _Complex g_stf[53], g_ltf[53];
static dp_wlan_signal_rate_t g_rates[16];
static uint16_t              g_relabel_rev[64];

/* A permutation of one symbol that is not the standard's: rotate within
 * groups of s = max(n_bpsc/2, 1) positions. */
static size_t
synth_perm2 (size_t i, size_t n_cbps, size_t n_bpsc)
{
  (void)n_cbps;
  const size_t s = n_bpsc / 2 > 1 ? n_bpsc / 2 : 1;
  return s * (i / s) + (i + 1) % s;
}

/* Not a permutation: every input to position 0. */
static size_t
bad_perm2 (size_t i, size_t n_cbps, size_t n_bpsc)
{
  (void)i;
  (void)n_cbps;
  (void)n_bpsc;
  return 0;
}

static dp_wlan_tables_t
synth_tables (void)
{
  for (int k = -26; k <= 26; k++)
    {
      g_stf[k + 26] = 0.0f;
      g_ltf[k + 26] = 0.0f;
      /* twelve tones at multiples of 4, so the time signal has a period of
       * 16 samples: derivable, whatever the values are */
      if (k != 0 && k % 4 == 0 && abs (k) <= 24)
        g_stf[k + 26] = (float)(1 + (k > 0)) + (float)(1 - (k < 0)) * I;
      if (k != 0)
        g_ltf[k + 26] = (k & 1) ? 1.0f : -1.0f;
    }
  /* an entry per rate combination, bits 0..15 in order: synthetic */
  static const unsigned bpsc[4] = { 1, 2, 4, 6 };
  int                   n       = 0;
  for (int c = 0; c < 4; c++)
    for (int m = 0; m < 4; m++)
      {
        g_rates[n].rate.n_bpsc = bpsc[m];
        g_rates[n].rate.code   = (dp_wlan_code_t)c;
        g_rates[n].bits        = (uint8_t)n;
        n++;
      }
  dp_wlan_tables_t t;
  memset (&t, 0, sizeof t);
  t.stf            = g_stf;
  t.ltf            = g_ltf;
  t.scale_stf      = 1.0 / sqrt (12.0);
  t.scale_ltf      = 1.0 / sqrt (52.0);
  t.scale_data     = 1.0 / sqrt (52.0);
  t.signal_rates   = g_rates;
  t.n_signal_rates = 16;
  t.perm2          = synth_perm2;
  return t;
}

/* The scrambling sequence by the polynomial's recurrence, an independent
 * formulation from the shift register: s[n] = s[n-7] xor s[n-4], seeded with
 * the first seven bits. */
static void
recurrence (unsigned seq7, size_t n, uint8_t *out)
{
  for (int i = 0; i < 7 && (size_t)i < n; i++)
    out[i] = (uint8_t)((seq7 >> (6 - i)) & 1u);
  for (size_t i = 7; i < n; i++)
    out[i] = out[i - 7] ^ out[i - 4];
}

static int
close_c (float _Complex a, float _Complex b, double tol)
{
  return cabsf (a - b) <= tol;
}

/* Worst |a[i] - gain * b[i]| over [first, first + len), relative to the
   largest |a| in that range. */
static double
worst_rel (const float _Complex *a, const float _Complex *b, double gain,
           size_t first, size_t len)
{
  double worst = 0, peak = 0;
  for (size_t i = first; i < first + len; i++)
    {
      const double _Complex d
          = (double _Complex)a[i] - gain * (double _Complex)b[i];
      worst = fmax (worst, cabs (d));
      peak  = fmax (peak, cabs ((double _Complex)a[i]));
    }
  return worst / peak;
}

/* Render a PPDU of 'len' octets psdu[i] = i * 37 + 11 at the given rate,
 * window and oversampling; returns the samples (caller frees) and their
 * count in *n, or NULL. */
static float _Complex *
render_ppdu (const dp_wlan_rate_t *r, size_t len, uint8_t state,
             unsigned window, unsigned m, size_t *n)
{
  uint8_t psdu[128];
  for (size_t i = 0; i < len; i++)
    psdu[i] = (uint8_t)(i * 37 + 11);
  const size_t n_sym = dp_wlan_rate_n_sym (r, len);
  *n                 = dp_wlan_ppdu_len (n_sym, window, m);
  float _Complex *x  = malloc (*n * sizeof *x);
  if (!x)
    return NULL;
  if (dp_wlan_ppdu (dp_wlan_tables_standard (), r, psdu, len, state, window, m,
                    x, *n)
      != *n)
    {
      free (x);
      return NULL;
    }
  return x;
}

/* The relative l2 error of x against an oracle of interleaved real and
 * imaginary parts given as IEEE-754 bit patterns. */
static double
oracle_l2 (const float _Complex *x, size_t n, const uint32_t *oracle)
{
  double num = 0, den = 0;
  for (size_t i = 0; i < n; i++)
    {
      float re, im;
      memcpy (&re, &oracle[2 * i], 4);
      memcpy (&im, &oracle[2 * i + 1], 4);
      const double dr = (double)crealf (x[i]) - re;
      const double di = (double)cimagf (x[i]) - im;
      num += dr * dr + di * di;
      den += (double)re * re + (double)im * im;
    }
  return sqrt (num / den);
}

/* The tolerance of every decimation and cross-build comparison below, set by
 * the error those checks must catch. A layout error (a length, a prefix, a
 * scale, a grid offset) moves samples by O(1): the controls below are at least
 * 1e-2. The tolerance only has to sit above float32 rounding, and its source
 * is the accuracy the FFT's own test pins: test_fft_core.c accepts the
 * library's float32 transform against a double reference to TOL32 = 5e-4
 * ABSOLUTE in each of the real and imaginary parts, on inputs of unit scale.
 * A complex sample therefore differs by at most sqrt (2) * 5e-4; the two
 * PPDUs compared come from two transforms, so 2 * sqrt (2) * 5e-4 = 1.41e-3
 * per sample at unit rms, and a relative l2 (a root mean of per-sample
 * squares) cannot exceed it: 1.5e-3. The expected size of the rounding is far
 * smaller, a small multiple of u log2 N with u = 2^-24 (Higham, Accuracy and
 * Stability of Numerical Algorithms, the FFT section), about 1e-6; that is an
 * expectation, not what is asserted. */
#define WLAN_FFT_TOL 1.5e-3

/* Mean power of x[first .. first + len). */
static double
mean_power (const float _Complex *x, size_t first, size_t len)
{
  double p = 0;
  for (size_t i = 0; i < len; i++)
    p += (double)(crealf (x[first + i]) * crealf (x[first + i])
                  + cimagf (x[first + i]) * cimagf (x[first + i]));
  return p / (double)len;
}

/* The relative l2 error of the decimated PPDU against the M = 1 one:
 * sqrt (sum |x[M i] - y[i]|^2 / sum |y[i]|^2) over i < n_cmp, skipping the
 * samples i in [b, b + w) of each boundary b in bounds. */
static double
decimation_error (const float _Complex *xm, unsigned m,
                  const float _Complex *y, size_t n_cmp, const size_t *bounds,
                  size_t n_bounds, size_t w)
{
  double num = 0, den = 0;
  for (size_t i = 0; i < n_cmp; i++)
    {
      int skip = 0;
      for (size_t k = 0; k < n_bounds; k++)
        if (i >= bounds[k] && i < bounds[k] + w)
          skip = 1;
      if (skip)
        continue;
      const double d = cabs ((double _Complex)xm[(size_t)m * i] - y[i]);
      num += d * d;
      den += (double)(crealf (y[i]) * crealf (y[i])
                      + cimagf (y[i]) * cimagf (y[i]));
    }
  return sqrt (num / den);
}

/* ── The layout as it was before dp_wlan_layout took an oversample argument ──
 * A copy of the 20 MHz construction (64-point transform, literal lengths; it
 * equals c86bfb247's dp_wlan_layout), kept so the M = 1 output of the new code
 * is compared with the old construction in the SAME build, bit for bit: a
 * committed float is bound to the compiler and the FFT dispatch that wrote it,
 * an in-build oracle is not. This copy is a second layout in the test, and the
 * first commit of the next PR in the stack removes it: the proof is in the
 * history and in that PR's CI, and no copy stays on main to be mirrored. */
static int
pre_oversample_layout (dp_ofdm_state_t *o, const dp_wlan_tables_t *t,
                       size_t n_sym, unsigned window)
{
  if (!t || !t->stf || !t->ltf || t->scale_stf <= 0.0 || t->scale_ltf <= 0.0
      || t->scale_data <= 0.0 || n_sym == 0 || n_sym > WLAN_N_SYM_MAX)
    return -1;
  uint8_t null_map[WLAN_N_FFT];
  uint8_t data_map[WLAN_N_FFT];
  memset (null_map, 0, sizeof null_map);
  memset (data_map, 0, sizeof data_map);
  static const int32_t pk[4] = WLAN_PILOT_K;
  /* every subcarrier but DC may carry data; the four pilots, added below as
   * fixed entries, displace data on their subcarriers, leaving 48 */
  for (int32_t k = -26; k <= 26; k++)
    if (k != 0)
      data_map[(size_t)(k + (int32_t)WLAN_N_FFT / 2)] = 1;
  /* L-STF: ten short periods read as 160 samples of the 64-point transform,
   * no prefix; L-LTF: 128 samples (two long periods) behind a 32-sample
   * prefix; SIGNAL and Data share one class so the pilot polarity runs on. */
  const int stf = dp_ofdm_add_class (o, WLAN_N_FFT, null_map, WLAN_N_FFT,
                                     WLAN_STF_LEN, 0, window, t->scale_stf, 1);
  const int ltf = dp_ofdm_add_class (o, WLAN_N_FFT, null_map, WLAN_N_FFT, 128,
                                     32, window, t->scale_ltf, 1);
  const int sym
      = dp_ofdm_add_class (o, WLAN_N_FFT, data_map, WLAN_N_FFT, WLAN_N_FFT,
                           WLAN_GI, window, t->scale_data, 1);
  if (stf < 0 || ltf < 0 || sym < 0)
    return -1;
  for (int32_t k = -26; k <= 26; k++)
    {
      const float _Complex vs = t->stf[k + 26], vl = t->ltf[k + 26];
      if (vs != 0.0f
          && dp_ofdm_add_fixed (o, (uint32_t)stf, OFDM_ALL_PHASES, k, vs) != 0)
        return -1;
      if (vl != 0.0f
          && dp_ofdm_add_fixed (o, (uint32_t)ltf, OFDM_ALL_PHASES, k, vl) != 0)
        return -1;
    }
  static const double pv[4] = WLAN_PILOT_V;
  for (int i = 0; i < 4; i++)
    if (dp_ofdm_add_fixed (o, (uint32_t)sym, OFDM_ALL_PHASES, pk[i], pv[i])
        != 0)
      return -1;
  /* the pilot polarity: the scrambler's sequence from the all-ones state,
   * with 0 read as +1 and 1 as -1 */
  uint8_t seq[WLAN_POLARITY_LEN];
  float _Complex pol[WLAN_POLARITY_LEN];
  dp_wlan_scrambler_sequence (127, WLAN_POLARITY_LEN, seq);
  for (size_t i = 0; i < WLAN_POLARITY_LEN; i++)
    pol[i] = seq[i] ? -1.0f : 1.0f;
  if (dp_ofdm_add_polarity (o, (uint32_t)sym, pol, WLAN_POLARITY_LEN) != 0)
    return -1;
  if (dp_ofdm_add_run (o, (uint32_t)stf, 1, OFDM_CP_DEFAULT, 0, 0) < 0
      || dp_ofdm_add_run (o, (uint32_t)ltf, 1, OFDM_CP_DEFAULT, 0, 0) < 0
      || dp_ofdm_add_run (o, (uint32_t)sym, 1, OFDM_CP_DEFAULT, 0, 0) < 0
      || dp_ofdm_add_run (o, (uint32_t)sym, (uint32_t)n_sym, OFDM_CP_DEFAULT,
                          1, 0)
             < 0)
    return -1;
  return dp_ofdm_check (o);
}

/* A PPDU through pre_oversample_layout(), as dp_wlan_ppdu() built it. */
static float _Complex *
render_pre (const dp_wlan_rate_t *r, size_t len, uint8_t state,
            unsigned window, size_t *n)
{
  uint8_t psdu[128];
  for (size_t i = 0; i < len; i++)
    psdu[i] = (uint8_t)(i * 37 + 11);
  const dp_wlan_tables_t *t     = dp_wlan_tables_standard ();
  const size_t            n_sym = dp_wlan_rate_n_sym (r, len);
  const size_t            n_pts = WLAN_N_SD + (size_t)WLAN_N_SD * n_sym;
  *n                            = 160 + 160 + 80 + 80 * n_sym + window;
  float _Complex *pts           = malloc (n_pts * sizeof *pts);
  float _Complex *x             = malloc (*n * sizeof *x);
  NEED (pts != NULL && x != NULL);
  NEED (dp_wlan_points (t, r, psdu, len, state, pts, n_pts) == n_pts);
  dp_ofdm_state_t *o = dp_ofdm_create ();
  NEED (pre_oversample_layout (o, t, n_sym, window) == 0);
  const size_t a = dp_ofdm_modulate (o, pts, n_pts, x, *n);
  NEED (a > 0);
  NEED (a + dp_ofdm_finish (o, o->tail_len, x + a, *n - a) == *n);
  dp_ofdm_destroy (o);
  free (pts);
  return x;
}

int
main (void)
{
  /* 1 ── Rates ──────────────────────────────────────────────────────────── */
  {
    static const struct
    {
      unsigned       bpsc;
      dp_wlan_code_t code;
      unsigned       cbps, dbps;
    } rates[] = {
      { 1, WLAN_CODE_1_2, 48, 24 },   { 1, WLAN_CODE_3_4, 48, 36 },
      { 2, WLAN_CODE_1_2, 96, 48 },   { 2, WLAN_CODE_3_4, 96, 72 },
      { 4, WLAN_CODE_1_2, 192, 96 },  { 4, WLAN_CODE_3_4, 192, 144 },
      { 6, WLAN_CODE_2_3, 288, 192 }, { 6, WLAN_CODE_3_4, 288, 216 },
    };
    for (size_t i = 0; i < sizeof rates / sizeof *rates; i++)
      {
        const dp_wlan_rate_t r = { rates[i].bpsc, rates[i].code };
        DP_CHECK (dp_wlan_rate_ok (&r));
        DP_CHECK (dp_wlan_n_cbps (&r) == rates[i].cbps);
        DP_CHECK (dp_wlan_n_dbps (&r) == rates[i].dbps);
      }
    const dp_wlan_rate_t bad1 = { 3, WLAN_CODE_1_2 }, bad2 = { 1, 7 };
    DP_CHECK (!dp_wlan_rate_ok (&bad1) && !dp_wlan_rate_ok (&bad2));
    DP_CHECK (!dp_wlan_rate_ok (NULL));
    DP_CHECK (dp_wlan_n_cbps (&bad1) == 0 && dp_wlan_n_dbps (&bad2) == 0);

    /* The old refusal "data bits per symbol not a whole number" cannot fire:
     * 48 * n_bpsc * num / den is whole for all sixteen (constellation, code
     * rate) pairs, so every one is built. The fractions are typed here, and
     * the divisibility is the test's own arithmetic. */
    {
      static const unsigned frac[4][2]
          = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 5, 6 } };
      static const unsigned nb[4] = { 1, 2, 4, 6 };
      for (int c = 0; c < 4; c++)
        for (int b = 0; b < 4; b++)
          {
            const dp_wlan_rate_t r = { nb[b], (dp_wlan_code_t)c };
            DP_CHECK ((48u * nb[b] * frac[c][0]) % frac[c][1] == 0);
            DP_CHECK (dp_wlan_rate_ok (&r));
            DP_CHECK (dp_wlan_n_dbps (&r) * frac[c][1]
                      == dp_wlan_n_cbps (&r) * frac[c][0]);
          }
      /* control: the same remainder test does fail for a code rate that
       * would not divide (a 1/5 code on 48 BPSK carriers is 9.6 bits) */
      DP_CHECK ((48u * 1u * 1u) % 5u != 0);
    }

    /* WLAN_N_SYM_MAX is the largest PSDU at the slowest rate:
     * ceil ((16 + 8 * 4095 + 6) / 24) = 1366, and the layout takes it and
     * refuses one more. */
    {
      const dp_wlan_rate_t slow = { 1, WLAN_CODE_1_2 };
      DP_CHECK (dp_wlan_rate_n_sym (&slow, WLAN_PSDU_MAX) == WLAN_N_SYM_MAX);
      DP_CHECK (WLAN_N_SYM_MAX == (16u + 8u * 4095u + 6u + 23u) / 24u);
      dp_ofdm_state_t *lo = dp_ofdm_create (), *hi = dp_ofdm_create ();
      DP_CHECK (
          dp_wlan_layout (lo, dp_wlan_tables_standard (), WLAN_N_SYM_MAX, 0, 1)
          == 0);
      DP_CHECK (dp_wlan_layout (hi, dp_wlan_tables_standard (),
                                WLAN_N_SYM_MAX + 1, 0, 1)
                == -1);
      dp_ofdm_destroy (lo);
      dp_ofdm_destroy (hi);
    }

    /* 100 octets at 16-QAM 3/4: (16 + 800 + 6) / 144 = 5.7 -> 6 symbols */
    const dp_wlan_rate_t r36 = { 4, WLAN_CODE_3_4 };
    DP_CHECK (dp_wlan_rate_n_sym (&r36, 100) == 6);
    DP_CHECK (dp_wlan_rate_n_sym (&r36, 1) == 1); /* 30 bits in 144 */
    DP_CHECK (dp_wlan_rate_n_sym (&r36, 0) == 0);
    DP_CHECK (dp_wlan_rate_n_sym (&r36, WLAN_PSDU_MAX) > 0);
    DP_CHECK (dp_wlan_rate_n_sym (&r36, WLAN_PSDU_MAX + 1) == 0);
    /* the symbol count is exactly enough, and one fewer is not */
    for (size_t len = 1; len < 400; len += 7)
      {
        const size_t n = dp_wlan_rate_n_sym (&r36, len);
        DP_CHECK (n * 144 >= 22 + 8 * len);
        DP_CHECK ((n - 1) * 144 < 22 + 8 * len);
      }
    DP_CHECK (dp_wlan_ppdu_len (6, 0, 1) == 160 + 160 + 80 + 480);
    DP_CHECK (dp_wlan_ppdu_len (6, 2, 1) == 160 + 160 + 80 + 480 + 2);

    /* The data rate, Table 17-6's first column. The expected values are
     * typed from the printed table; the arithmetic N_DBPS / 4 (the 4 us
     * symbol) is a second, independent statement that must agree. */
    {
      static const struct
      {
        unsigned       bpsc;
        dp_wlan_code_t code;
        unsigned       mbps;
      } printed[] = {
        { 1, WLAN_CODE_1_2, 6 },  { 1, WLAN_CODE_3_4, 9 },
        { 2, WLAN_CODE_1_2, 12 }, { 2, WLAN_CODE_3_4, 18 },
        { 4, WLAN_CODE_1_2, 24 }, { 4, WLAN_CODE_3_4, 36 },
        { 6, WLAN_CODE_2_3, 48 }, { 6, WLAN_CODE_3_4, 54 },
      };
      const dp_wlan_tables_t *std = dp_wlan_tables_standard ();
      unsigned                seen[8];
      for (size_t i = 0; i < 8; i++)
        {
          const dp_wlan_rate_t r = { printed[i].bpsc, printed[i].code };
          unsigned             m = 777;
          DP_CHECK (dp_wlan_mbps (std, &r, &m) == 1);
          DP_CHECK (m == printed[i].mbps);
          DP_CHECK (m * 4u == dp_wlan_n_dbps (&r));
          seen[i] = m;
          /* the inverse returns the pair */
          dp_wlan_rate_t back = { 0, 0 };
          DP_CHECK (dp_wlan_rate_from_mbps (std, m, &back) == 1);
          DP_CHECK (back.n_bpsc == r.n_bpsc && back.code == r.code);
        }
      for (size_t i = 0; i < 8; i++) /* eight rates, eight distinct values */
        for (size_t j = i + 1; j < 8; j++)
          DP_CHECK (seen[i] != seen[j]);

      /* all sixteen pairs: exactly eight have a row, the rest refuse and
       * leave the output as the caller set it */
      static const unsigned nb[4] = { 1, 2, 4, 6 };
      int                   rows  = 0;
      for (int c = 0; c < 4; c++)
        for (int b = 0; b < 4; b++)
          {
            const dp_wlan_rate_t r  = { nb[b], (dp_wlan_code_t)c };
            unsigned             m  = 777;
            const int            ok = dp_wlan_mbps (std, &r, &m);
            rows += ok;
            DP_CHECK (ok ? m != 777 : m == 777);
          }
      DP_CHECK (rows == 8);

      /* refusals: a rate with no row, zero, and the neighbours of each
       * printed value; the pair is left as set */
      static const unsigned none[] = { 0, 1, 5, 7, 8, 10, 35, 37, 55, 1000 };
      for (size_t i = 0; i < sizeof none / sizeof *none; i++)
        {
          dp_wlan_rate_t r = { 99, 99 };
          DP_CHECK (dp_wlan_rate_from_mbps (std, none[i], &r) == 0);
          DP_CHECK (r.n_bpsc == 99 && r.code == 99);
        }

      /* an empty table, and a table with no rates given (the synthetic one) */
      const dp_wlan_tables_t syn = synth_tables ();
      const dp_wlan_rate_t   r36 = { 4, WLAN_CODE_3_4 };
      unsigned               m   = 777;
      dp_wlan_rate_t         rr  = { 99, 99 };
      DP_CHECK (dp_wlan_mbps (dp_wlan_tables_empty (), &r36, &m) == 0);
      DP_CHECK (dp_wlan_mbps (&syn, &r36, &m) == 0);
      DP_CHECK (m == 777);
      DP_CHECK (dp_wlan_rate_from_mbps (dp_wlan_tables_empty (), 36, &rr)
                == 0);
      DP_CHECK (dp_wlan_rate_from_mbps (&syn, 36, &rr) == 0);
      /* 0 is "not given" in a row, never a rate that matches it */
      DP_CHECK (dp_wlan_rate_from_mbps (&syn, 0, &rr) == 0);
      DP_CHECK (rr.n_bpsc == 99 && rr.code == 99);

      /* negative control: the cross-check against N_DBPS / 4 is red for a
       * table whose 36 Mb/s row says 37 */
      dp_wlan_signal_rate_t wrong[8];
      memcpy (wrong, std->signal_rates, sizeof wrong);
      wrong[5].mbps        = 37;
      dp_wlan_tables_t bad = *std;
      bad.signal_rates     = wrong;
      int agrees           = 1;
      for (size_t i = 0; i < 8; i++)
        {
          unsigned got = 0;
          if (!dp_wlan_mbps (&bad, &wrong[i].rate, &got)
              || got * 4u != dp_wlan_n_dbps (&wrong[i].rate))
            agrees = 0;
        }
      DP_CHECK (agrees == 0);
    }

    /* the object */
    dp_wlan_state_t *w = dp_wlan_create (2, 2, 0u, 0, 1);
    DP_REQUIRE (w != NULL);
    DP_CHECK (w->n_bpsc == 4 && w->n_cbps == 192 && w->n_dbps == 144);
    DP_CHECK (w->rate_mbps == 36);
    DP_CHECK (dp_wlan_n_sym (w, 100) == 6);
    dp_wlan_reset (w);
    dp_wlan_destroy (w);
    dp_wlan_destroy (NULL);
    {
      dp_wlan_state_t *x
          = dp_wlan_create (0, 1, 0u, 0, 1); /* BPSK 2/3: no row */
      DP_REQUIRE (x != NULL);
      DP_CHECK (x->rate_mbps == 0);
      dp_wlan_destroy (x);
    }
    DP_CHECK (dp_wlan_create (-1, 0, 0u, 0, 1) == NULL);
    DP_CHECK (dp_wlan_create (5, 0, 0u, 0, 1) == NULL);
    DP_CHECK (dp_wlan_create (0, 5, 0u, 0, 1) == NULL);
    /* every constellation at every rate that gives whole bits: all do here */
    for (int m = 0; m < 4; m++)
      for (int c = 0; c < 4; c++)
        {
          dp_wlan_state_t *x = dp_wlan_create (m, c, 0u, 0, 1);
          DP_CHECK (x != NULL);
          /* the state holds the bits per subcarrier dp_wlan_n_bpsc names */
          DP_CHECK (x && x->n_bpsc == dp_wlan_n_bpsc (m));
          dp_wlan_destroy (x);
        }
    /* dp_wlan_n_bpsc: the four constellations' bits per subcarrier, all
       distinct (so an index mapped to a neighbour's value is caught), and
       0 for an index outside 0 to 3, which no constellation has */
    DP_CHECK (dp_wlan_n_bpsc (0) == 1 && dp_wlan_n_bpsc (1) == 2
              && dp_wlan_n_bpsc (2) == 4 && dp_wlan_n_bpsc (3) == 6);
    DP_CHECK (dp_wlan_n_bpsc (-1) == 0 && dp_wlan_n_bpsc (4) == 0
              && dp_wlan_n_bpsc (1 << 20) == 0);
  }

  /* 2 ── The BCC ────────────────────────────────────────────────────────── */
  {
    conv_code_t c;
    DP_CHECK (dp_wlan_bcc (WLAN_CODE_1_2, &c));
    DP_CHECK (c.k == 7 && c.n == 2 && c.poly[0] == 0133 && c.poly[1] == 0171
              && c.invert == 0 && c.punct_period == 0);
    DP_CHECK (!dp_wlan_bcc ((dp_wlan_code_t)9, &c));

    /* the impulse response of the generators, newest input at the left of the
     * polynomial: a one then zeros gives each output the polynomial's bits in
     * order, here interleaved A B: (1,1)(0,1)(1,1)(1,1)(0,0)(1,0)(1,1) */
    uint8_t       in[16]   = { 1 }, out[64];
    const uint8_t want[14] = { 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 1, 0, 1, 1 };
    DP_CHECK (dp_wlan_encode (WLAN_CODE_1_2, in, 16, out, sizeof out) == 32);
    DP_CHECK (memcmp (out, want, sizeof want) == 0);
    for (int i = 14; i < 32; i++)
      DP_CHECK (out[i] == 0); /* then the register is empty */
    {
      /* CONTROL: 171 sent before 133 is not this response */
      uint8_t swapped[14];
      for (int i = 0; i < 14; i++)
        swapped[i] = want[i ^ 1];
      DP_CHECK (memcmp (out, swapped, sizeof swapped) != 0);
    }

    /* the punctured stream is the unpunctured one with the deleted positions
     * removed: lengths, and the pattern, from the masks' meaning */
    uint8_t  bits[120], full[240], p[240];
    uint32_t rng = 12345u;
    for (int i = 0; i < 120; i++)
      {
        (void)dp_xs32 (&rng);
        bits[i] = (uint8_t)((rng >> 16) & 1u);
      }
    DP_CHECK (dp_wlan_encode (WLAN_CODE_1_2, bits, 120, full, sizeof full)
              == 240);
    static const struct
    {
      dp_wlan_code_t code;
      size_t         period, kept;
      uint32_t       mask;
    } pat[] = { { WLAN_CODE_2_3, 2, 3, 0x7 },
                { WLAN_CODE_3_4, 3, 4, 0x27 },
                { WLAN_CODE_5_6, 5, 6, 0x267 } };
    for (size_t q = 0; q < 3; q++)
      {
        const size_t n = dp_wlan_encode (pat[q].code, bits, 120, p, sizeof p);
        DP_CHECK (n == 120 / pat[q].period * pat[q].kept);
        size_t m  = 0;
        int    ok = 1;
        for (size_t i = 0; i < 120; i++)
          for (int j = 0; j < 2; j++)
            if ((pat[q].mask >> ((i % pat[q].period) * 2 + (size_t)j)) & 1u)
              ok &= (m < n && p[m++] == full[2 * i + (size_t)j]);
        DP_CHECK (ok && m == n);
      }
    DP_CHECK (dp_wlan_encode (WLAN_CODE_1_2, bits, 120, out, 10) == 0);

    /* The masks against Figure 17-9 as printed (posted on #3109): r = 2/3
     * sends A0 B0 A1 of A0 B0 A1 B1; r = 3/4 sends A0 B0 A1 B2 of A0 B0 A1
     * B1 A2 B2. 5/6 is Clause 19's and is not held. */
    static const char *const sent23[]  = { "A0", "B0", "A1" };
    static const char *const sent34[]  = { "A0", "B0", "A1", "B2" };
    static const char *const wrong34[] = { "A0", "B0", "A1", "B1" };
    conv_code_t              c23, c34;
    DP_CHECK (dp_wlan_bcc (WLAN_CODE_2_3, &c23) == 1);
    DP_CHECK (dp_wlan_bcc (WLAN_CODE_3_4, &c34) == 1);
    DP_CHECK (c23.punct_period == 2 && c34.punct_period == 3);
    DP_CHECK (c23.punct_mask == mask_from_sent (sent23, 3));
    DP_CHECK (c34.punct_mask == mask_from_sent (sent34, 4));
    /* CONTROL: a pattern that is not the printed one is not the mask */
    static const char *const wrong23[] = { "A0", "B0", "B1" };
    DP_CHECK (c34.punct_mask != mask_from_sent (wrong34, 4));
    DP_CHECK (c23.punct_mask != mask_from_sent (wrong23, 3));
  }

  /* 3 ── The scrambler ──────────────────────────────────────────────────── */
  {
    /* Annex I's start, two spellings: the sequence 0110110 is 54, and the
     * register state that produces it is 1011101 */
    DP_CHECK (dp_wlan_scrambler_state_from_sequence (54) == 93);
    uint8_t seq[300], ref[300];
    DP_CHECK (dp_wlan_scrambler_sequence (93, 300, seq) == 300);
    recurrence (54, 300, ref);
    DP_CHECK (memcmp (seq, ref, 300) == 0);
    static const uint8_t first[11] = { 0, 1, 1, 0, 1, 1, 0, 0, 0, 0, 0 };
    DP_CHECK (memcmp (seq, first, 11) == 0); /* 0110110 0000... */

    /* every state matches the recurrence seeded with its own first seven
     * bits, has period 127, and the 127 prefixes are distinct */
    int seen[128] = { 0 };
    for (unsigned s = 1; s < 128; s++)
      {
        uint8_t a[260], b[260];
        DP_CHECK (dp_wlan_scrambler_sequence ((uint8_t)s, 260, a) == 260);
        unsigned v = 0;
        for (int i = 0; i < 7; i++)
          v = (v << 1) | a[i];
        recurrence (v, 260, b);
        DP_CHECK (memcmp (a, b, 260) == 0);
        DP_CHECK (memcmp (a, a + 127, 127) == 0); /* period 127 */
        DP_CHECK (!seen[v]);
        seen[v] = 1;
        DP_CHECK (dp_wlan_scrambler_state_from_sequence ((uint8_t)v)
                  == (uint8_t)s);
      }
    /* the sequence is the library's `pn`: for every state some seed of the
     * Galois register with polynomial 0x48 (x^7 + x^4 + 1) reproduces it */
    for (unsigned s = 1; s < 128; s++)
      {
        uint8_t a[254], b[254];
        DP_CHECK (dp_wlan_scrambler_sequence ((uint8_t)s, 254, a) == 254);
        int found = 0;
        for (uint64_t seed = 1; seed < 128 && !found; seed++)
          {
            dp_pn_state_t *p = dp_pn_create (0x48, seed, 7, PN_GALOIS);
            DP_REQUIRE (p != NULL);
            dp_pn_generate (p, 254, b, 254);
            dp_pn_destroy (p);
            found = (memcmp (a, b, 254) == 0);
          }
        DP_CHECK (found);
      }
    /* every state, both ways, against the register written above, which
     * shares nothing with the library's: the checks above hold each sequence
     * to its own first seven bits, so two states exchanged pass them.
     * CONTROL: the next state's sequence is another one. */
    for (unsigned s = 1; s < 128; s++)
      {
        uint8_t  a[260], b[260];
        unsigned v = 0;
        DP_CHECK (dp_wlan_scrambler_sequence ((uint8_t)s, 260, a) == 260);
        ref_scramble (s, 260, b);
        DP_CHECK_MSG (memcmp (a, b, 260) == 0, "a state's own sequence");
        for (int i = 0; i < 7; i++)
          v = (v << 1) | b[i];
        DP_CHECK_MSG (dp_wlan_scrambler_state_from_sequence ((uint8_t)v) == s,
                      "a sequence's own state");
        ref_scramble (s % 127u + 1u, 260, b);
        DP_CHECK (memcmp (a, b, 260) != 0);
      }
    /* TS 101 475 V1.3.1, 5.2's worked example. It writes the state X7 first,
     * 1110100, so ours, X1 first, is 0010111: 23. CONTROL: read the other
     * way it is 116, which doesn't give the printed output. */
    {
      static const char in[] = "10011101000", want[] = "00111110011";
      for (int right = 0; right < 2; right++)
        {
          int same = 1;
          DP_CHECK (dp_wlan_scrambler_sequence (right ? 23 : 116, 11, seq)
                    == 11);
          for (int i = 0; i < 11; i++)
            same &= ((in[i] - '0') ^ seq[i]) == want[i] - '0';
          DP_CHECK_MSG (same == right, "TS 101 475's scrambler example");
        }
    }
    /* Its 127 p_n (5.6) are the all-ones state's sequence, 0 as +1, from the
     * library and from the register above. CONTROL: another state's isn't. */
    {
      uint8_t a[127], b[127];
      int     lib = 1, ref = 1, other = 1;
      DP_CHECK (sizeof ETSI_PN == 127 + 1);
      DP_CHECK (dp_wlan_scrambler_sequence (127, 127, a) == 127);
      ref_scramble (127, 127, b);
      for (int i = 0; i < 127; i++)
        {
          lib &= a[i] == (ETSI_PN[i] == '-');
          ref &= b[i] == (ETSI_PN[i] == '-');
        }
      DP_CHECK_MSG (lib && ref, "the 127 printed p_n");
      DP_CHECK (dp_wlan_scrambler_sequence (126, 127, a) == 127);
      for (int i = 0; i < 127; i++)
        other &= a[i] == (ETSI_PN[i] == '-');
      DP_CHECK (!other);
    }
    /* CONTROL: Annex I's prefix isn't the next state's */
    DP_CHECK (dp_wlan_scrambler_sequence (94, 11, seq) == 11);
    DP_CHECK (memcmp (seq, first, 11) != 0);
    unsigned ones = 0;
    uint8_t  one[127];
    dp_wlan_scrambler_sequence (127, 127, one);
    for (int i = 0; i < 127; i++)
      ones += one[i];
    DP_CHECK (ones == 64); /* a maximal-length sequence */
    DP_CHECK (dp_wlan_scrambler_sequence (0, 4, seq) == 0);
    DP_CHECK (dp_wlan_scrambler_sequence (128, 4, seq) == 0);
    DP_CHECK (dp_wlan_scrambler_state_from_sequence (0) == 0);
    DP_CHECK (dp_wlan_scrambler_state_from_sequence (128) == 0);
  }

  /* 4 ── The minimal MAC and the FCS ────────────────────────────────────── */
  {
    DP_CHECK (dp_wlan_mpdu_len (WLAN_MAC_NONE, 0, 100) == 100);
    DP_CHECK (dp_wlan_mpdu_len (WLAN_MAC_FCS, 0, 100) == 104);
    DP_CHECK (dp_wlan_mpdu_len (WLAN_MAC_DATA, 24, 100) == 128);
    DP_CHECK (dp_wlan_mpdu_len (WLAN_MAC_NONE, 0, 0) == 0);
    DP_CHECK (dp_wlan_mpdu_len (WLAN_MAC_FCS, 0, WLAN_PSDU_MAX - 3) == 0);
    DP_CHECK (dp_wlan_mpdu_len (WLAN_MAC_FCS, 0, WLAN_PSDU_MAX - 4)
              == WLAN_PSDU_MAX);
    DP_CHECK (dp_wlan_mpdu_len ((dp_wlan_mac_t)7, 0, 10) == 0);

    /* the FCS is CRC-32/ISO-HDLC, whose catalogue check value over the nine
     * ASCII digits is CBF43926, least significant octet first */
    const uint8_t digits[9] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
    uint8_t       out[64];
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_FCS, NULL, 0, digits, 9, out, sizeof out)
              == 13);
    DP_CHECK (memcmp (out, digits, 9) == 0);
    DP_CHECK (out[9] == 0x26 && out[10] == 0x39 && out[11] == 0xF4
              && out[12] == 0xCB);

    /* appended that way, the CRC over the whole frame is one constant,
     * whatever the frame: the property the wire order exists to give */
    const dp_crc_t model = DP_CRC_32_ISO_HDLC;
    uint8_t        f1[40], f2[40];
    uint32_t       rng = 99u;
    for (int i = 0; i < 20; i++)
      {
        (void)dp_xs32 (&rng);
        f1[i] = (uint8_t)(rng >> 24);
        (void)dp_xs32 (&rng);
        f2[i] = (uint8_t)(rng >> 24);
      }
    uint8_t m1[32], m2[32];
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_FCS, NULL, 0, f2, 20, m2, sizeof m2)
              == 24);
    for (int i = 0; i < 20; i++)
      {
        (void)dp_xs32 (&rng);
        f1[i] = (uint8_t)(rng >> 24);
      }
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_FCS, NULL, 0, f1, 20, m1, sizeof m1)
              == 24);
    DP_CHECK (dp_crc_bytes (&model, m1, 24) == dp_crc_bytes (&model, m2, 24));

    /* DATA mode is the header then the body then the FCS: the FCS mode of the
     * concatenation */
    uint8_t hdr[24], body[50], cat[74], d1[80], d2[80];
    for (int i = 0; i < 24; i++)
      hdr[i] = (uint8_t)(i * 7 + 1);
    for (int i = 0; i < 50; i++)
      body[i] = (uint8_t)(i * 3 + 2);
    memcpy (cat, hdr, 24);
    memcpy (cat + 24, body, 50);
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_DATA, hdr, 24, body, 50, d1, sizeof d1)
              == 78);
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_FCS, NULL, 0, cat, 74, d2, sizeof d2)
              == 78);
    DP_CHECK (memcmp (d1, d2, 78) == 0);
    /* NONE is the caller's octets, untouched */
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_NONE, NULL, 0, body, 50, d1, sizeof d1)
              == 50);
    DP_CHECK (memcmp (d1, body, 50) == 0);
    /* a refusal leaves the buffer alone */
    memset (d1, 0xAB, sizeof d1);
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_DATA, hdr, 24, body, 50, d1, 77) == 0);
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_NONE, NULL, 0, body, 0, d1, 80) == 0);
    for (int i = 0; i < 80; i++)
      DP_CHECK (d1[i] == 0xAB);
  }

  /* 5 ── The SIGNAL and Data bits ───────────────────────────────────────── */
  {
    const dp_wlan_tables_t t = synth_tables ();
    const dp_wlan_rate_t   r = { 4, WLAN_CODE_3_4 };
    uint8_t                sig[WLAN_SIG_BITS];
    for (size_t len = 1; len <= WLAN_PSDU_MAX; len += 311)
      {
        DP_CHECK (dp_wlan_signal_bits (&t, &r, len, sig) == WLAN_SIG_BITS);
        unsigned rate_bits = 0, length = 0, parity = 0;
        for (int i = 0; i < 4; i++)
          rate_bits = (rate_bits << 1) | sig[i];
        for (int i = 0; i < 12; i++)
          length |= (unsigned)sig[5 + i] << i;
        for (int i = 0; i < 18; i++)
          parity ^= sig[i];
        /* the entry of this rate in the synthetic table: 2*4 + 2 */
        DP_CHECK (rate_bits == 10u);
        DP_CHECK (sig[4] == 0);   /* reserved */
        DP_CHECK (length == len); /* LENGTH, least significant first */
        DP_CHECK (parity == 0);   /* even parity over the first 17 */
        for (int i = 18; i < 24; i++)
          DP_CHECK (sig[i] == 0); /* tail */
        /* CONTROL: LENGTH read most significant bit first is another length
         * (none of these is its own reverse) */
        unsigned msb = 0;
        for (int i = 0; i < 12; i++)
          msb = (msb << 1) | sig[5 + i];
        DP_CHECK (msb != len);
      }
    DP_CHECK (dp_wlan_signal_bits (&t, &r, 0, sig) == 0);
    DP_CHECK (dp_wlan_signal_bits (&t, &r, WLAN_PSDU_MAX + 1, sig) == 0);
    DP_CHECK (dp_wlan_signal_bits (dp_wlan_tables_empty (), &r, 10, sig) == 0);
    dp_wlan_tables_t none = t;
    none.n_signal_rates   = 0;
    DP_CHECK (dp_wlan_signal_bits (&none, &r, 10, sig) == 0);

    /* the Data bits: unscramble, and SERVICE is zero, the PSDU is back, the
     * tail was reset, the pad is zero */
    uint8_t psdu[100];
    for (int i = 0; i < 100; i++)
      psdu[i] = (uint8_t)(i * 37 + 11);
    const size_t n_sym = 6, total = n_sym * 144;
    uint8_t      bits[6 * 144], seq[6 * 144];
    DP_CHECK (dp_wlan_data_bits (&r, psdu, 100, 93, bits, sizeof bits)
              == total);
    dp_wlan_scrambler_sequence (93, total, seq);
    for (size_t i = 0; i < 16; i++)
      DP_CHECK ((bits[i] ^ seq[i]) == 0); /* SERVICE */
    for (size_t i = 0; i < 100; i++)
      for (int b = 0; b < 8; b++)
        DP_CHECK ((bits[16 + 8 * i + (size_t)b] ^ seq[16 + 8 * i + (size_t)b])
                  == ((psdu[i] >> b) & 1)); /* each octet LSB first */
    for (size_t i = 16 + 800; i < 16 + 800 + 6; i++)
      DP_CHECK (bits[i] == 0); /* the tail, after scrambling */
    for (size_t i = 16 + 806; i < total; i++)
      DP_CHECK ((bits[i] ^ seq[i]) == 0); /* the pad */
    DP_CHECK (dp_wlan_data_bits (&r, psdu, 100, 93, bits, total - 1) == 0);
    DP_CHECK (dp_wlan_data_bits (&r, psdu, 100, 0, bits, sizeof bits) == 0);
    DP_CHECK (dp_wlan_data_bits (&r, psdu, 0, 93, bits, sizeof bits) == 0);
    /* a different state gives different scrambled bits */
    uint8_t bits2[6 * 144];
    DP_CHECK (dp_wlan_data_bits (&r, psdu, 100, 5, bits2, sizeof bits2)
              == total);
    DP_CHECK (memcmp (bits, bits2, total) != 0);
  }

  /* 6 ── Interleaving and mapping ───────────────────────────────────────── */
  {
    dp_wlan_tables_t      t       = synth_tables ();
    static const unsigned bpsc[4] = { 1, 2, 4, 6 };
    for (int m = 0; m < 4; m++)
      {
        const unsigned nb = bpsc[m];
        const size_t   nc = 48u * nb, n = 3 * nc;
        uint8_t        in[3 * 288], mid[3 * 288], back[3 * 288];
        for (size_t i = 0; i < n; i++)
          in[i] = (uint8_t)((i * 2654435761u >> 7) & 1u);
        DP_CHECK (dp_wlan_interleave (&t, nb, in, n, mid) == n);
        /* the permutation is the first one then the second, checked bit by
         * bit against the library's index functions */
        int ok = 1;
        for (size_t s = 0; s < 3; s++)
          for (size_t k = 0; k < nc; k++)
            {
              const size_t i = (k % 16) * (nc / 16) + k / 16;
              const size_t j = synth_perm2 (i, nc, nb);
              ok &= (mid[s * nc + j] == in[s * nc + k]);
            }
        DP_CHECK (ok);
        /* and it inverts: undo the second then the first */
        for (size_t s = 0; s < 3; s++)
          for (size_t k = 0; k < nc; k++)
            {
              const size_t i   = (k % 16) * (nc / 16) + k / 16;
              const size_t j   = synth_perm2 (i, nc, nb);
              back[s * nc + k] = mid[s * nc + j];
            }
        DP_CHECK (memcmp (back, in, n) == 0);
        DP_CHECK (dp_wlan_interleave (&t, nb, in, n - 1, mid) == 0);
        DP_CHECK (dp_wlan_interleave (&t, nb, in, 0, mid) == 0);
      }
    DP_CHECK (
        dp_wlan_interleave (&t, 3, (uint8_t[48]){ 0 }, 48, (uint8_t[48]){ 0 })
        == 0);
    DP_CHECK (dp_wlan_interleave (dp_wlan_tables_empty (), 1,
                                  (uint8_t[48]){ 0 }, 48, (uint8_t[48]){ 0 })
              == 0);     /* no second permutation: refused */
    t.perm2 = bad_perm2; /* not a permutation: refused, out untouched */
    uint8_t in48[48] = { 1 }, out48[48];
    memset (out48, 0x5A, sizeof out48);
    DP_CHECK (dp_wlan_interleave (&t, 1, in48, 48, out48) == 0);
    for (int i = 0; i < 48; i++)
      DP_CHECK (out48[i] == 0x5A);
    t.perm2 = synth_perm2;

    /* the mapper: every label gives a point; the points have unit average
     * power; the first bit is bit 0 of the label */
    for (int m = 0; m < 4; m++)
      {
        const unsigned nb   = bpsc[m];
        const size_t   nlab = (size_t)1 << nb;
        uint8_t        bits[6 * 64];
        float _Complex pts[64];
        for (size_t v = 0; v < nlab; v++)
          for (unsigned b = 0; b < nb; b++)
            bits[v * nb + b] = (uint8_t)((v >> b) & 1u);
        DP_CHECK (dp_wlan_map (&t, nb, bits, nlab * nb, pts) == nlab);
        double power = 0.0;
        for (size_t v = 0; v < nlab; v++)
          power += (double)crealf (pts[v]) * crealf (pts[v])
                   + (double)cimagf (pts[v]) * cimagf (pts[v]);
        DP_CHECK_NEAR (power / (double)nlab, 1.0, 1e-5);
        /* a relabeling table permutes the points the labels give */
        for (size_t v = 0; v < nlab; v++)
          g_relabel_rev[v] = (uint16_t)(nlab - 1 - v);
        dp_wlan_tables_t tr = t;
        tr.relabel[nb]      = g_relabel_rev;
        float _Complex rp[64];
        DP_CHECK (dp_wlan_map (&tr, nb, bits, nlab * nb, rp) == nlab);
        int ok = 1;
        for (size_t v = 0; v < nlab; v++)
          ok &= close_c (rp[v], pts[nlab - 1 - v], 1e-6);
        DP_CHECK (ok);
      }
    /* the first bit is bit 0 of the library's label: the bits (1, 0) are
     * label 1 and (0, 1) label 2; in 16-QAM (1,0,0,0) is 1 and (0,0,1,0) is
     * 4 */
    {
      float _Complex got[1], lib[1];
      const uint8_t q10[2] = { 1, 0 }, q01[2] = { 0, 1 };
      const uint8_t l1 = 1, l2 = 2;
      DP_CHECK (dp_wlan_map (&t, 2, q10, 2, got) == 1);
      dp_mpsk_map (&l1, 1, lib, 4);
      DP_CHECK (close_c (got[0], lib[0], 1e-6));
      DP_CHECK (dp_wlan_map (&t, 2, q01, 2, got) == 1);
      dp_mpsk_map (&l2, 1, lib, 4);
      DP_CHECK (close_c (got[0], lib[0], 1e-6));
      const uint8_t  b1000[4] = { 1, 0, 0, 0 }, b0010[4] = { 0, 0, 1, 0 };
      const uint16_t s1 = 1, s4 = 4;
      DP_CHECK (dp_wlan_map (&t, 4, b1000, 4, got) == 1);
      dp_qam_map (&s1, 1, lib, 16);
      DP_CHECK (close_c (got[0], lib[0], 1e-6));
      DP_CHECK (dp_wlan_map (&t, 4, b0010, 4, got) == 1);
      dp_qam_map (&s4, 1, lib, 16);
      DP_CHECK (close_c (got[0], lib[0], 1e-6));
    }
    uint8_t one_bit[2] = { 0, 1 };
    float _Complex two[2];
    DP_CHECK (dp_wlan_map (&t, 1, one_bit, 2, two) == 2);
    DP_CHECK (close_c (two[0], -two[1], 1e-6));           /* BPSK: antipodal */
    DP_CHECK (dp_wlan_map (&t, 4, one_bit, 2, two) == 0); /* a partial group */
    DP_CHECK (dp_wlan_map (&t, 5, one_bit, 2, two) == 0);
    DP_CHECK (dp_wlan_map (&t, 1, one_bit, 0, two) == 0);
  }

  /* 7 ── The points, and refusals that change nothing ───────────────────── */
  {
    const dp_wlan_tables_t t = synth_tables ();
    uint8_t                psdu[100];
    for (int i = 0; i < 100; i++)
      psdu[i] = (uint8_t)(i * 29 + 3);
    static const dp_wlan_rate_t rs[] = { { 1, WLAN_CODE_1_2 },
                                         { 2, WLAN_CODE_3_4 },
                                         { 4, WLAN_CODE_3_4 },
                                         { 6, WLAN_CODE_2_3 } };
    for (size_t q = 0; q < 4; q++)
      {
        const size_t n_sym = dp_wlan_rate_n_sym (&rs[q], 100);
        const size_t n_pts = 48 + 48 * n_sym;
        float _Complex pts[48 + 48 * 400];
        DP_CHECK (dp_wlan_points (&t, &rs[q], psdu, 100, 93, pts, n_pts)
                  == n_pts);
        /* the SIGNAL field's 48: the stages composed here, by hand */
        uint8_t sig[WLAN_SIG_BITS], coded[48], inter[48];
        float _Complex hand[48];
        DP_CHECK (dp_wlan_signal_bits (&t, &rs[q], 100, sig) == 24);
        DP_CHECK (dp_wlan_encode (WLAN_CODE_1_2, sig, 24, coded, 48) == 48);
        DP_CHECK (dp_wlan_interleave (&t, 1, coded, 48, inter) == 48);
        DP_CHECK (dp_wlan_map (&t, 1, inter, 48, hand) == 48);
        int ok = 1;
        for (int i = 0; i < 48; i++)
          ok &= close_c (pts[i], hand[i], 1e-6);
        DP_CHECK (ok);
        /* the SIGNAL field is BPSK: every point real, unit magnitude */
        for (int i = 0; i < 48; i++)
          DP_CHECK (fabsf (cimagf (pts[i])) < 1e-6
                    && fabsf (cabsf (pts[i]) - 1.0f) < 1e-6);
        /* a smaller capacity is refused */
        DP_CHECK (dp_wlan_points (&t, &rs[q], psdu, 100, 93, pts, n_pts - 1)
                  == 0);
      }
    /* an empty table refuses and writes nothing */
    float _Complex poison[600];
    for (int i = 0; i < 600; i++)
      poison[i] = 7.0f + 7.0f * I;
    const dp_wlan_rate_t r = { 4, WLAN_CODE_3_4 };
    DP_CHECK (dp_wlan_points (dp_wlan_tables_empty (), &r, psdu, 100, 93,
                              poison, 600)
              == 0);
    DP_CHECK (dp_wlan_ppdu (dp_wlan_tables_empty (), &r, psdu, 100, 93, 0, 1,
                            poison, 600)
              == 0);
    for (int i = 0; i < 48; i++)
      DP_CHECK (poison[i] == 7.0f + 7.0f * I);
    dp_ofdm_state_t *o = dp_ofdm_create ();
    DP_CHECK (dp_wlan_layout (o, dp_wlan_tables_empty (), 6, 0, 1) == -1);
    dp_ofdm_destroy (o);
  }

  /* 8 ── The PPDU ───────────────────────────────────────────────────────── */
  {
    const dp_wlan_tables_t t = synth_tables ();
    const dp_wlan_rate_t   r = { 4, WLAN_CODE_3_4 };
    uint8_t                psdu[100];
    for (int i = 0; i < 100; i++)
      psdu[i] = (uint8_t)(i * 41 + 7);
    const size_t    n_sym = dp_wlan_rate_n_sym (&r, 100); /* 6 */
    const size_t    n     = dp_wlan_ppdu_len (n_sym, 0, 1);
    float _Complex *x     = malloc (n * sizeof *x);
    DP_REQUIRE (x != NULL);
    DP_CHECK (dp_wlan_ppdu (&t, &r, psdu, 100, 93, 0, 1, x, n) == n);
    DP_CHECK (n == 160 + 160 + 80 + 480);
    DP_CHECK (dp_wlan_ppdu (&t, &r, psdu, 100, 93, 0, 1, x, n - 1) == 0);

    /* L-STF: tones at multiples of four give a period of 16 samples */
    for (size_t i = 0; i + 16 < 160; i++)
      DP_CHECK (close_c (x[i], x[i + 16], 1e-5));
    DP_CHECK (cabsf (x[0]) > 0.0f);
    /* L-LTF: a 32-sample prefix that is the last 32 of the body, two equal
     * 64-sample periods */
    for (int i = 0; i < 32; i++)
      DP_CHECK (close_c (x[160 + i], x[160 + 32 + 96 + i], 1e-6));
    for (int i = 0; i < 64; i++)
      DP_CHECK (close_c (x[192 + i], x[192 + 64 + i], 1e-6));
    /* every later OFDM symbol: a 16-sample prefix copied from the end */
    for (size_t s = 0; s < 1 + n_sym; s++)
      {
        const size_t b = 320 + 80 * s;
        for (int i = 0; i < 16; i++)
          DP_CHECK (
              close_c (x[b + (size_t)i], x[b + 16 + 48 + (size_t)i], 1e-6));
      }

    /* the Data symbols, demodulated by a naive DFT: the pilots are the
     * checked values times TS 101 475's printed p_n, SIGNAL's being p_0 by
     * our own reading, and the data tones are the points the builder
     * returns. Section 13 holds those points and the p_n past 127. */
    float _Complex pts[48 + 48 * 6];
    DP_REQUIRE (dp_wlan_points (&t, &r, psdu, 100, 93, pts, 48 + 48 * 6)
                == 48 + 48 * 6);
    /* the checked pilots, as literals and not the header's macros: -21, -7
     * and 7 carry +1 and 21 carries -1 (17.3.5.9, 17.3.5.10) */
    static const int    pk[4]     = { -21, -7, 7, 21 };
    static const double pv[4]     = { 1.0, 1.0, 1.0, -1.0 };
    int                 pilots_ok = 1, tones_ok = 1;
    for (size_t s = 0; s < 1 + n_sym; s++)
      {
        const float _Complex *body = x + 320 + 80 * s + 16;
        const double          pol  = ETSI_PN[s] == '-' ? -1.0 : 1.0;
        size_t                di   = 0;
        for (int k = -26; k <= 26; k++)
          {
            float _Complex acc = 0.0f;
            for (int m = 0; m < 64; m++)
              acc += body[m] * cexpf ((float)(-TWOPI * k * m / 64.0) * I);
            acc /= (float)(64.0 * t.scale_data);
            int ip = -1;
            for (int i = 0; i < 4; i++)
              if (k == pk[i])
                ip = i;
            if (ip >= 0)
              pilots_ok &= close_c (acc, (float)(pv[ip] * pol), 1e-4);
            else if (k == 0)
              pilots_ok &= (cabsf (acc) < 1e-4); /* DC carries nothing */
            else
              tones_ok &= close_c (acc, pts[48 * s + di++], 1e-4);
          }
        tones_ok &= (di == 48);
      }
    DP_CHECK (pilots_ok);
    DP_CHECK (tones_ok);

    /* a window adds its tail and leaves the interior alone */
    float _Complex *xw = malloc ((n + 4) * sizeof *xw);
    DP_REQUIRE (xw != NULL);
    DP_CHECK (dp_wlan_ppdu (&t, &r, psdu, 100, 93, 4, 1, xw, n + 4) == n + 4);
    for (size_t i = 200; i < n - 200; i++)
      if (i % 80 > 8 && i % 80 < 72)
        DP_CHECK (close_c (xw[i], x[i], 1e-4));
    free (xw);
    free (x);
  }

  /* ── 9. The standard's tables, each against its printed form ──────────
   * Every expectation below is typed here in the form the standard prints
   * it (IEEE Std 802.11-2024, as transcribed on #3109), not derived from
   * the table under test. */
  {
    const dp_wlan_tables_t *T = dp_wlan_tables_standard ();

    /* Table 17-6: the RATE bits R1 R2 R3 R4 for each (N_BPSC, code).
     * CONTROL: each rate's bits changed by one, alone */
    DP_CHECK (rate_bits_ok (T));
    for (int i = 0; i < 8; i++)
      {
        dp_wlan_signal_rate_t rows[8];
        dp_wlan_tables_t      bad = *T;
        NEED (T->n_signal_rates == 8);
        memcpy (rows, T->signal_rates, sizeof rows);
        rows[i].bits ^= 1u;
        bad.signal_rates = rows;
        DP_CHECK (!rate_bits_ok (&bad));
      }
    /* A pair Clause 17 has no RATE for is refused, not guessed. */
    {
      dp_wlan_rate_t r56 = { 6, WLAN_CODE_5_6 }, odd = { 1, WLAN_CODE_2_3 };
      uint8_t        sig[WLAN_SIG_BITS];
      DP_CHECK (dp_wlan_signal_bits (T, &r56, 100, sig) == 0);
      DP_CHECK (dp_wlan_signal_bits (T, &odd, 100, sig) == 0);
    }

    /* Eq. (17-6) and (17-8). CONTROL: each tone that isn't zero negated,
     * alone, in each field */
    DP_CHECK (training_ok (T));
    for (int i = 0; i < 53; i++)
      for (int ltf = 0; ltf < 2; ltf++)
        {
          const float _Complex *from = ltf ? T->ltf : T->stf;
          float _Complex v[53];
          dp_wlan_tables_t bad = *T;
          memcpy (v, from, sizeof v);
          if (v[i] == 0.0f)
            continue;
          v[i] = -v[i];
          if (ltf)
            bad.ltf = v;
          else
            bad.stf = v;
          DP_CHECK (!training_ok (&bad));
        }
    DP_CHECK (T->stf[26] == 0.0f && T->ltf[26] == 0.0f); /* DC */
    /* One scale for every field, this library's convention (unit mean power
       over the 52 occupied tones, #3148); not the standard's printed 1/64. */
    DP_CHECK (T->scale_stf == T->scale_ltf && T->scale_ltf == T->scale_data);
    DP_CHECK (fabs (T->scale_data - 1.0 / sqrt (52.0)) < 1e-15);

    /* The first permutation, as TS 101 475 V1.3.1, 5.4, prints it, for every
     * index of all four symbol lengths. CONTROL: rows and columns exchanged
     * is another permutation. */
    for (int nb = 1; nb <= 6; nb += nb == 1 ? 1 : 2)
      {
        const size_t n  = 48u * (size_t)nb;
        int          ok = 1, swapped = 1;
        for (size_t k = 0; k < n; k++)
          {
            const size_t i = (n / 16) * (k % 16) + k / 16;
            ok &= dp_interleave_index (k, n / 16, 16) == i;
            swapped &= dp_interleave_index (k, 16, n / 16) == i;
          }
        DP_CHECK_MSG (ok, "the first permutation");
        DP_CHECK (!swapped);
      }

    /* Eq. (17-16), (17-17): bijective on every Clause 17 (N_CBPS, N_BPSC),
     * the identity for BPSK (s = 1), and the standard's own worked example
     * (Annex I.1.6.2: k = 17 goes to i = 13, then j = 12, at 192 / 4). */
    static const unsigned pairs[4][2]
        = { { 48, 1 }, { 96, 2 }, { 192, 4 }, { 288, 6 } };
    for (int p = 0; p < 4; p++)
      {
        const size_t n = pairs[p][0], b = pairs[p][1];
        uint8_t     *seen = calloc (n, 1);
        for (size_t i = 0; i < n; i++)
          {
            const size_t j = T->perm2 (i, n, b);
            DP_REQUIRE (j < n);
            DP_CHECK (!seen[j]);
            seen[j] = 1;
            if (b == 1)
              DP_CHECK (j == i);
          }
        free (seen);
      }
    {
      /* the library's own first permutation (not arithmetic written here),
       * then the table's second */
      const size_t i1 = dp_interleave_index (17, 192 / 16, 16);
      DP_CHECK (i1 == 13);
      DP_CHECK (T->perm2 (i1, 192, 4) == 12);
    }
    /* The table against Eq. (17-16), (17-17) re-derived above, for EVERY
     * index of all four Clause 17 pairs (so 64-QAM's s = 3, where bijectivity
     * cannot tell a sign slip from the equation). */
    for (int p = 0; p < 4; p++)
      for (size_t i = 0; i < pairs[p][0]; i++)
        DP_CHECK (T->perm2 (i, pairs[p][0], pairs[p][1])
                  == ref_perm2 (i, pairs[p][0], pairs[p][1], 0));
    /* CONTROL: the sign-flipped formula disagrees with the table at 64-QAM
     * (it cannot at s = 1 or 2, where -x and x are the same mod s) */
    {
      size_t differ = 0;
      for (size_t i = 0; i < 288; i++)
        differ += T->perm2 (i, 288, 6) != ref_perm2 (i, 288, 6, 1);
      DP_CHECK (differ > 0);
    }

    /* Figure 17-10, Tables 17-14 to 17-18: every group's point.
     * CONTROL: the library's own labels, which aren't the standard's */
    static const unsigned nbs[4] = { 1, 2, 4, 6 };
    for (int ni = 0; ni < 4; ni++)
      {
        dp_wlan_tables_t own = *T;
        own.relabel[nbs[ni]] = NULL;
        DP_CHECK (encoding_ok (T, nbs[ni]));
        DP_CHECK (!encoding_ok (&own, nbs[ni]));
      }
  }

  /* ── 10. Each field's average power is 1 ─────────────────────────────────
   * This library's convention, the owner's ruling on #3148: every field leaves
   * the modulator at unit average power over its useful samples, whose scale
   * is 1/sqrt(52) (design page, goal 5). It is a convention, not the
   * standard's: Annex I prints the same math with the transform's own 1/64
   * (section 10b). Pinned here so a change to the modulator's transform
   * normalization cannot move it silently. No window, so the fields do not
   * overlap. */
  {
    const dp_wlan_tables_t *T = dp_wlan_tables_standard ();
    static uint8_t          psdu[1000];
    uint32_t                seed = 4242;
    for (int i = 0; i < 1000; i++)
      psdu[i] = (uint8_t)dp_xs32 (&seed);
    static const dp_wlan_rate_t rates[4] = { { 1, WLAN_CODE_1_2 },
                                             { 2, WLAN_CODE_1_2 },
                                             { 4, WLAN_CODE_3_4 },
                                             { 6, WLAN_CODE_3_4 } };
    for (int ri = 0; ri < 4; ri++)
      {
        const size_t    n_sym = dp_wlan_rate_n_sym (&rates[ri], 1000);
        const size_t    n     = 400 + 80 * n_sym;
        float _Complex *x     = malloc (n * sizeof *x);
        DP_REQUIRE (x != NULL);
        DP_CHECK (dp_wlan_ppdu (T, &rates[ri], psdu, 1000, 93, 0, 1, x, n)
                  == n);
        /* L-STF: 160 samples, no prefix; L-LTF: 128 useful after a 32
         * prefix; SIGNAL and Data: 64 useful after a 16 prefix. */
        const struct
        {
          size_t first, len;
        } f[3] = { { 0, 160 }, { 192, 128 }, { 336, 64 } };
        for (int k = 0; k < 3; k++)
          {
            double pw = 0;
            for (size_t m = 0; m < f[k].len; m++)
              pw += (double)(crealf (x[f[k].first + m])
                                 * crealf (x[f[k].first + m])
                             + cimagf (x[f[k].first + m])
                                   * cimagf (x[f[k].first + m]));
            pw /= (double)f[k].len;
            /* training and SIGNAL: exact in real arithmetic over whole
             * periods, so only float rounding remains. A sample's relative
             * error is at most the transform's bound (test_ofdm_core.c,
             * section 11: 9.2e-6 at 64 points), which moves a mean power by
             * at most twice that, 1.8e-5; 1e-4 sits above it. The error it
             * must catch is a field at another scale: the Annex I 1/64 reads
             * 52 / 64^2 = 0.0127. */
            DP_CHECK (fabs (pw - 1.0) < 1e-4);
          }
        /* Data: BPSK and QPSK points all have unit power, so each symbol is
         * exact; 16- and 64-QAM average to 1 over symbols, not per symbol. */
        double total = 0;
        for (size_t s = 0; s < n_sym; s++)
          {
            double       pw   = 0;
            const size_t base = 400 + 80 * s + 16;
            for (size_t m = 0; m < 64; m++)
              pw += (double)(crealf (x[base + m]) * crealf (x[base + m])
                             + cimagf (x[base + m]) * cimagf (x[base + m]));
            pw /= 64.0;
            total += pw;
            if (rates[ri].n_bpsc <= 2)
              DP_CHECK (fabs (pw - 1.0) < 1e-4);
          }
        /* The QAM mean is statistical, so its tolerance is derived from
         * the rate's own symbol count. A symbol's body power is
         * (sum of 48 |d|^2 + 4 pilots) / 52, the points independent
         * (scrambled, coded, interleaved) with E|d|^2 = 1, so its variance
         * is 48 Var|d|^2 / 52^2. Var|d|^2 is 0.32 for 16-QAM ({2, 10, 18}/10
         * with weights 1/4, 1/2, 1/4) and 2 * 336 / 42^2 for 64-QAM
         * (E a^2 = 21, Var a^2 = 336 on {1, 3, 5, 7}). The mean over n_sym
         * symbols is held to 4 sigma: a false failure under a reseed is
         * 6e-5. The error it must catch is a field at another scale, the
         * Annex I 1/64, which reads 52 / 64^2 = 0.0127, against which the
         * tolerance (0.040 at 36 Mb/s, 0.053 at 54) is far too small. */
        if (rates[ri].n_bpsc >= 4)
          {
            const double var_d
                = rates[ri].n_bpsc == 4 ? 0.32 : 2.0 * 336.0 / (42.0 * 42.0);
            const double sigma
                = sqrt (48.0 * var_d / (52.0 * 52.0) / (double)n_sym);
            DP_CHECK (fabs (total / (double)n_sym - 1.0) < 4.0 * sigma);
            DP_CHECK (fabs (52.0 / 4096.0 - 1.0) > 4.0 * sigma);
          }
        free (x);
      }
  }

  /* ── 10c. Oversampling: fs = M x 20 MHz by a larger transform ─────────── */
  {
    const dp_wlan_rate_t r36 = { 4, WLAN_CODE_3_4 }, r6 = { 1, WLAN_CODE_1_2 };
    size_t               n1;

    /* M = 1 is bit-identical to the construction before the argument
     * existed, compared in this build against the test's own copy of it
     * (pre_oversample_layout): the same compiler and FFT dispatch rendered
     * both. */
    {
      float _Complex *a = render_ppdu (&r36, 100, 93, 4, 1, &n1);
      float _Complex *p = render_pre (&r36, 100, 93, 4, &n1);
      DP_REQUIRE (a != NULL && n1 == 884);
      DP_CHECK (memcmp (a, p, n1 * sizeof *a) == 0);
      /* control: one bit of one sample is a difference the check sees */
      a[7] = nextafterf (crealf (a[7]), 1e9f) + I * cimagf (a[7]);
      DP_CHECK (memcmp (a, p, n1 * sizeof *a) != 0);
      free (a);
      free (p);
      a = render_ppdu (&r6, 10, 5, 0, 1, &n1);
      p = render_pre (&r6, 10, 5, 0, &n1);
      DP_REQUIRE (a != NULL && n1 == 800);
      DP_CHECK (memcmp (a, p, n1 * sizeof *a) == 0);
      free (a);
      free (p);
    }
    /* And to the committed bytes of wlan_ppdu_m1_oracle.h, produced by gcc at
     * c25c061d5, to WLAN_FFT_TOL: a different compiler's rounding is not
     * bit-equal (the clang build differs), and the same tolerance and source
     * as the decimation checks apply. */
    {
      float _Complex *a = render_ppdu (&r36, 100, 93, 4, 1, &n1);
      DP_REQUIRE (a != NULL);
      DP_CHECK (oracle_l2 (a, n1, ORACLE_36_W4) < WLAN_FFT_TOL);
      free (a);
      a = render_ppdu (&r6, 10, 5, 0, 1, &n1);
      DP_REQUIRE (a != NULL);
      DP_CHECK (oracle_l2 (a, n1, ORACLE_6_W0) < WLAN_FFT_TOL);
      /* control: a 5% change of 100 samples (l2 1.8e-2) is seen */
      for (size_t i = 100; i < 200; i++)
        a[i] *= 1.05f;
      DP_CHECK (oracle_l2 (a, n1, ORACLE_6_W0) > WLAN_FFT_TOL);
      free (a);
    }

    /* lengths are M times the 20 MHz value, the window is not scaled */
    DP_CHECK (dp_wlan_ppdu_len (6, 0, 4) == 4 * (160 + 160 + 80 + 480));
    DP_CHECK (dp_wlan_ppdu_len (6, 3, 4) == 4 * (160 + 160 + 80 + 480) + 3);
    /* the range: 1 to 128, and nothing is built outside it */
    DP_CHECK (dp_wlan_ppdu_len (6, 0, 0) == 0);
    /* and n_sym has dp_wlan_layout's range, 1 to WLAN_N_SYM_MAX */
    DP_CHECK (dp_wlan_ppdu_len (0, 0, 1) == 0);
    DP_CHECK (dp_wlan_ppdu_len (WLAN_N_SYM_MAX, 0, 1) > 0);
    DP_CHECK (dp_wlan_ppdu_len (WLAN_N_SYM_MAX + 1, 0, 1) == 0);
    DP_CHECK (dp_wlan_ppdu_len (6, 0, WLAN_OVERSAMPLE_MAX) > 0);
    DP_CHECK (dp_wlan_ppdu_len (6, 0, WLAN_OVERSAMPLE_MAX + 1) == 0);
    {
      dp_ofdm_state_t *o0 = dp_ofdm_create (), *o1 = dp_ofdm_create ();
      DP_CHECK (dp_wlan_layout (o0, dp_wlan_tables_standard (), 6, 0, 0)
                == -1);
      DP_CHECK (dp_wlan_layout (o1, dp_wlan_tables_standard (), 6, 0,
                                WLAN_OVERSAMPLE_MAX + 1)
                == -1);
      dp_ofdm_destroy (o0);
      dp_ofdm_destroy (o1);
      uint8_t psdu[10] = { 0 };
      float _Complex poison[16];
      for (int i = 0; i < 16; i++)
        poison[i] = 123.0f;
      DP_CHECK (dp_wlan_ppdu (dp_wlan_tables_standard (), &r6, psdu, 10, 5, 0,
                              0, poison, 16)
                == 0);
      DP_CHECK (dp_wlan_ppdu (dp_wlan_tables_standard (), &r6, psdu, 10, 5, 0,
                              WLAN_OVERSAMPLE_MAX + 1, poison, 16)
                == 0);
      for (int i = 0; i < 16; i++)
        DP_CHECK (crealf (poison[i]) == 123.0f);
    }

    /* The check, predicted from the arithmetic: with window 0 the M-times
     * PPDU decimated by M equals the M = 1 PPDU, because it is one equation
     * on a finer grid; the difference is float32 rounding in two transforms,
     * and WLAN_FFT_TOL (above) is asserted at every M tested, powers of two or
     * not. The controls are O(1). */
    static const unsigned ms[] = { 2, 3, 5, 11, 16, 128 };
    for (size_t k = 0; k < sizeof ms / sizeof *ms; k++)
      {
        const unsigned m = ms[k];
        /* the largest M on the short PPDU, the others on the 36 Mb/s one */
        const dp_wlan_rate_t *r   = m == 128 ? &r6 : &r36;
        const size_t          len = m == 128 ? 10 : 100;
        size_t                n_m;
        float _Complex       *y  = render_ppdu (r, len, 93, 0, 1, &n1);
        float _Complex       *xm = render_ppdu (r, len, 93, 0, m, &n_m);
        DP_REQUIRE (y != NULL && xm != NULL);
        DP_CHECK (n_m == (size_t)m * n1);
        DP_CHECK (decimation_error (xm, m, y, n1, NULL, 0, 0) < WLAN_FFT_TOL);
        /* control: a shift of the fine grid by half a coarse sample is far
         * over it */
        DP_CHECK (decimation_error (xm + m / 2, m, y, n1 - 1, NULL, 0, 0)
                  > 1e-2);
        free (y);
        free (xm);
      }

    /* With a window the two PPDUs compared are M x with window M w and
     * M = 1 with window w. Inside a transition they differ (the raised
     * cosine is sampled at (M j + 1/2) / (2 M w) against (j + 1/2) / (2 w),
     * times pi: a grid offset of (M - 1) / 2 fine samples), so
     * the equality is asserted outside the w samples that rise from each
     * boundary, counted on the M = 1 grid: the start of the L-STF, the
     * L-LTF, SIGNAL and each of the six Data symbols. */
    {
      const unsigned      w = 4, m = 4;
      static const size_t bounds[9]
          = { 0, 160, 320, 400, 480, 560, 640, 720, 800 };
      size_t          n_m;
      float _Complex *y  = render_ppdu (&r36, 100, 93, w, 1, &n1);
      float _Complex *xm = render_ppdu (&r36, 100, 93, m * w, m, &n_m);
      DP_REQUIRE (y != NULL && xm != NULL && n1 == 884);
      DP_CHECK (n_m == (size_t)m * 880 + m * w);
      DP_CHECK (decimation_error (xm, m, y, 880, bounds, 9, w) < WLAN_FFT_TOL);
      /* controls: without skipping the transitions the two differ, and so
       * they do when the skip is one sample short of the transition, so the
       * excluded span is tight */
      DP_CHECK (decimation_error (xm, m, y, 880, NULL, 0, 0) > 1e-2);
      DP_CHECK (decimation_error (xm, m, y, 880, bounds, 9, w - 1)
                > WLAN_FFT_TOL);
      free (y);
      free (xm);
    }

    /* The convention holds at every M tested: the L-STF and the L-LTF's long
     * symbols and the SIGNAL body have mean power one, and the first Data
     * symbol's body has the power it has at M = 1 (the same waveform). */
    {
      float _Complex *y = render_ppdu (&r36, 100, 93, 0, 1, &n1);
      DP_REQUIRE (y != NULL);
      const double p_data1 = mean_power (y, (400 + 16), 64);
      free (y);
      for (size_t k = 0; k < sizeof ms / sizeof *ms; k++)
        {
          const unsigned  m = ms[k];
          size_t          n_m;
          float _Complex *xm = render_ppdu (&r36, 100, 93, 0, m, &n_m);
          DP_REQUIRE (xm != NULL);
          DP_CHECK (fabs (mean_power (xm, 0, 160 * m) - 1.0) < 1e-4);
          DP_CHECK (fabs (mean_power (xm, 192 * m, 128 * m) - 1.0) < 1e-4);
          DP_CHECK (fabs (mean_power (xm, (320 + 16) * m, 64 * m) - 1.0)
                    < 1e-4);
          DP_CHECK (
              fabs (mean_power (xm, (400 + 16) * m, 64 * m) / p_data1 - 1.0)
              < 1e-4);
          free (xm);
        }
    }

    /* The spectrum of an oversampled PPDU: the 52 occupied subcarriers lie
     * within +-26/(64 M) of fs (0.1016 at M = 4), and outside them only the
     * symbol boundaries' skirts remain. A window shortens them: the power
     * at four out-of-band frequencies is lower with a window than without,
     * and without one it is not zero. */
    {
      const unsigned      m        = 4;
      static const double f_oob[4] = { 0.15, 0.2, 0.3, 0.4 };
      double              oob[2];
      for (int wi = 0; wi < 2; wi++)
        {
          size_t          n_m;
          float _Complex *xm
              = render_ppdu (&r36, 100, 93, wi ? m * 4 : 0, m, &n_m);
          DP_REQUIRE (xm != NULL);
          double acc = 0;
          for (int q = 0; q < 4; q++)
            {
              double re = 0, im = 0;
              for (size_t i = 0; i < n_m; i++)
                {
                  const double ph = -2.0 * M_PI * f_oob[q] * (double)i;
                  re += crealf (xm[i]) * cos (ph) - cimagf (xm[i]) * sin (ph);
                  im += crealf (xm[i]) * sin (ph) + cimagf (xm[i]) * cos (ph);
                }
              acc += (re * re + im * im) / (double)n_m;
            }
          oob[wi] = acc;
          free (xm);
        }
      DP_CHECK (oob[0] > 0.0);
      DP_CHECK (oob[1] < oob[0]);
    }
  }

  /* ── 10d. The object renders a PPDU: window and oversample are its
   * configuration, ppdu_why() is dp_wlan_ppdu() with a reason ───────────── */
  {
    /* the constructor's ranges: window 0 to 80 M, M 1 to 128 */
    static const struct
    {
      uint32_t window, m;
      int      ok;
    } cr[]
        = { { 0, 1, 1 },       { 80, 1, 1 },     { 81, 1, 0 },  { 160, 2, 1 },
            { 161, 2, 0 },     { 0, 0, 0 },      { 0, 128, 1 }, { 0, 129, 0 },
            { 10240, 128, 1 }, { 10241, 128, 0 } };
    for (size_t i = 0; i < sizeof cr / sizeof *cr; i++)
      {
        dp_wlan_state_t *x = dp_wlan_create (2, 2, 0u, cr[i].window, cr[i].m);
        DP_CHECK ((x != NULL) == cr[i].ok);
        if (x)
          {
            DP_CHECK (x->window == cr[i].window && x->oversample == cr[i].m);
            dp_wlan_destroy (x);
          }
      }
    /* the largest window the constructor accepts is one the modulator takes:
     * 80 M samples at each boundary */
    {
      const dp_wlan_rate_t r36 = { 4, WLAN_CODE_3_4 };
      size_t               n;
      float _Complex      *x = render_ppdu (&r36, 100, 93, 80, 1, &n);
      DP_CHECK (x != NULL);
      free (x);
      x = render_ppdu (&r36, 100, 93, 160, 2, &n);
      DP_CHECK (x != NULL);
      free (x);
    }

    /* each refusal names the argument that failed, and the predicate and the
       constructor agree; a row has one argument bad, the others good */
    {
      static const struct
      {
        int         c, r;
        uint32_t    w, m;
        const char *why;
      } why[] = {
        { 5, 0, 0, 1, "constellation must be 0 to 3" },
        { -1, 0, 0, 1, "constellation must be 0 to 3" },
        { 0, 5, 0, 1, "code_rate must be 0 to 3" },
        { 0, 0, 0, 0, "oversample must be 1 to 128" },
        { 0, 0, 0, 129, "oversample must be 1 to 128" },
        { 0, 0, 81, 1, "window must be 0 to 80 * oversample" },
        { 0, 0, 161, 2, "window must be 0 to 80 * oversample" },
        { 0, 0, 20000, 129, "oversample must be 1 to 128" }, /* both bad */
      };
      for (size_t i = 0; i < sizeof why / sizeof *why; i++)
        {
          const char *p = dp_wlan_params_why (why[i].c, why[i].r, 0u, why[i].w,
                                              why[i].m);
          DP_CHECK (p != NULL && strcmp (p, why[i].why) == 0);
          const char *got = NULL;
          DP_CHECK (dp_wlan_create_why (why[i].c, why[i].r, 0u, why[i].w,
                                        why[i].m, &got)
                    == NULL);
          DP_CHECK (got != NULL && strcmp (got, why[i].why) == 0);
        }
      /* the minimal pairs: accepted, no reason, and why left as it was */
      const char      *sentinel = "untouched";
      const char      *got      = sentinel;
      dp_wlan_state_t *ok       = dp_wlan_create_why (0, 0, 0u, 80, 1, &got);
      DP_CHECK (ok != NULL && got == sentinel);
      DP_CHECK (dp_wlan_params_why (0, 0, 0u, 80, 1) == NULL);
      dp_wlan_destroy (ok);
    }

    /* a pair with no SIGNAL RATE bits cannot be sent: capacity 0 and the rate
       is named, whatever else is wrong */
    {
      dp_wlan_state_t *x = dp_wlan_create (0, 1, 0u, 0, 1); /* BPSK 2/3 */
      DP_REQUIRE (x != NULL && x->rate_mbps == 0);
      DP_CHECK (dp_wlan_ppdu_max_out (x, 100) == 0);
      uint8_t octets[4]     = { 0 };
      float _Complex out[1] = { 0 };
      const char *why       = NULL;
      DP_CHECK (dp_wlan_ppdu_why (x, octets, 4, 93, out, 1, &why) == -1);
      DP_CHECK (why != NULL && strstr (why, "no SIGNAL RATE bits") != NULL);
      why = NULL;
      DP_CHECK (dp_wlan_ppdu_why (x, octets, 4, 0, out, 1, &why) == -1);
      DP_CHECK (why != NULL && strstr (why, "no SIGNAL RATE bits") != NULL);
      dp_wlan_destroy (x);
    }

    /* the PSDU length edges at M = 1: 1 octet, and 4095 at 6 Mb/s, which is
       WLAN_N_SYM_MAX symbols, the layout's largest PPDU */
    {
      dp_wlan_state_t *x = dp_wlan_create (0, 0, 0u, 0, 1); /* BPSK 1/2 */
      DP_REQUIRE (x != NULL);
      static const size_t edges[] = { 1, 4095 };
      for (size_t i = 0; i < 2; i++)
        {
          const size_t    n_sym = dp_wlan_n_sym (x, edges[i]);
          const size_t    cap   = dp_wlan_ppdu_max_out (x, edges[i]);
          uint8_t        *oct   = calloc (edges[i], 1);
          float _Complex *out   = malloc (cap * sizeof *out);
          DP_REQUIRE (oct && out);
          DP_CHECK (n_sym == (i ? WLAN_N_SYM_MAX : 2)); /* 30 bits over 24 */
          DP_CHECK (cap == 160 + 160 + 80 + 80 * n_sym);
          DP_CHECK (dp_wlan_ppdu_why (x, oct, edges[i], 93, out, cap, NULL)
                    == (int64_t)cap);
          free (oct);
          free (out);
        }
      dp_wlan_destroy (x);
    }

    uint8_t psdu[100];
    for (size_t i = 0; i < 100; i++)
      psdu[i] = (uint8_t)(i * 37 + 11);
    for (uint32_t m = 1; m <= 2; m++)
      {
        dp_wlan_state_t *w = dp_wlan_create (2, 2, 0u, 4 * m, m);
        DP_REQUIRE (w != NULL);
        const dp_wlan_rate_t r   = { 4, WLAN_CODE_3_4 };
        const size_t         cap = dp_wlan_ppdu_max_out (w, 100);
        DP_CHECK (cap == dp_wlan_ppdu_len (6, 4 * m, m));
        float _Complex *a = malloc (cap * sizeof *a);
        float _Complex *b = malloc (cap * sizeof *b);
        DP_REQUIRE (a != NULL && b != NULL);
        const char *why = "untouched";
        DP_CHECK (dp_wlan_ppdu_why (w, psdu, 100, 93, a, cap, &why)
                  == (int64_t)cap);
        DP_CHECK (strcmp (why, "untouched") == 0); /* set only on refusal */
        DP_CHECK (dp_wlan_ppdu (dp_wlan_tables_standard (), &r, psdu, 100, 93,
                                4 * m, m, b, cap)
                  == cap);
        DP_CHECK (memcmp (a, b, cap * sizeof *a) == 0);
        /* refusals: -1, a sentence, the output untouched */
        static const struct
        {
          size_t      n_psdu;
          uint32_t    st;
          size_t      room;
          const char *why;
        } refuse[] = {
          { 0, 93, 0, "the PSDU is 1 to 4095 octets" },
          { 4096, 93, 0, "the PSDU is 1 to 4095 octets" },
          { 100, 0, 0, "the scrambler state is 1 to 127" },
          { 100, 128, 0, "the scrambler state is 1 to 127" },
          { 100, 93, 1, "the output buffer is shorter than the PPDU" },
        };
        for (size_t i = 0; i < sizeof refuse / sizeof *refuse; i++)
          {
            for (size_t k = 0; k < cap; k++)
              a[k] = 123.0f;
            why               = NULL;
            const size_t room = refuse[i].room ? cap - 1 : cap;
            DP_CHECK (dp_wlan_ppdu_why (w, psdu, refuse[i].n_psdu,
                                        refuse[i].st, a, room, &why)
                      == -1);
            DP_CHECK (why != NULL && strcmp (why, refuse[i].why) == 0);
            int untouched = 1;
            for (size_t k = 0; k < cap; k++)
              untouched &= (crealf (a[k]) == 123.0f);
            DP_CHECK (untouched);
          }
        DP_CHECK (dp_wlan_ppdu_max_out (w, 0) == 0);
        DP_CHECK (dp_wlan_ppdu_max_out (w, 4096) == 0);
        free (a);
        free (b);
        dp_wlan_destroy (w);
      }
  }

  /* ── 10b. The scale is a configuration, and one gain covers every field ──
   * Annex I's printed time-domain samples are the unnormalized inverse
   * transform with the 1/64 convention; the library's are that transform times
   * 1/sqrt(52), so the printed samples equal the library's times
   * sqrt(52)/64. Held without any printed value: the same PPDU rendered with
   * a table whose three scales are 1/64 equals the standard-table render
   * times sqrt(52)/64, field by field. The control: a table with ONE scale
   * left at 1/sqrt(52) fails exactly that field, so the check can fail. */
  {
    const dp_wlan_tables_t *T   = dp_wlan_tables_standard ();
    dp_wlan_tables_t        t64 = *T, one_off = *T;
    t64.scale_stf = t64.scale_ltf = t64.scale_data = 1.0 / 64.0;
    one_off.scale_stf = one_off.scale_data = 1.0 / 64.0; /* ltf stays */
    static uint8_t psdu[200];
    uint32_t       seed = 777;
    for (int i = 0; i < 200; i++)
      psdu[i] = (uint8_t)dp_xs32 (&seed);
    const dp_wlan_rate_t rate  = { 4, WLAN_CODE_3_4 };
    const size_t         n_sym = dp_wlan_rate_n_sym (&rate, 200);
    const size_t         n     = 400 + 80 * n_sym;
    float _Complex      *std   = malloc (n * sizeof *std);
    float _Complex      *ann   = malloc (n * sizeof *ann);
    float _Complex      *off   = malloc (n * sizeof *off);
    DP_REQUIRE (std && ann && off);
    DP_CHECK (dp_wlan_ppdu (T, &rate, psdu, 200, 93, 0, 1, std, n) == n);
    DP_CHECK (dp_wlan_ppdu (&t64, &rate, psdu, 200, 93, 0, 1, ann, n) == n);
    DP_CHECK (dp_wlan_ppdu (&one_off, &rate, psdu, 200, 93, 0, 1, off, n)
              == n);
    const double g = sqrt (52.0) / 64.0;
    const struct
    {
      const char *name;
      size_t      first, len;
    } fld[4] = { { "L-STF", 0, 160 },
                 { "L-LTF", 160, 160 },
                 { "SIGNAL", 320, 80 },
                 { "Data", 400, 80 * n_sym } };
    for (int k = 0; k < 4; k++)
      {
        DP_CHECK_MSG (worst_rel (ann, std, g, fld[k].first, fld[k].len) < 1e-5,
                      fld[k].name);
        /* the control: only the L-LTF's scale differs, and only it fails */
        const int differs
            = worst_rel (off, std, g, fld[k].first, fld[k].len) > 1e-3;
        DP_CHECK_MSG (differs == (k == 1),
                      "a table with one scale changed fails that field alone");
      }
    free (std);
    free (ann);
    free (off);
  }

  /* ── 10d'. The default window: WLAN_WINDOW_STANDARD ────────────────────
   * The header (WLAN_WINDOW_STANDARD, dp_wlan_window_resolve): the sentinel
   * is the 100 ns default, `2 * M` samples; any other value is
   * returned as it came, so 0 stays the rectangular choice; the free
   * functions take counts and refuse the sentinel as out of range. */
  {
    static const uint32_t ms[] = { 1, 2, 4, 16, 128 };
    for (size_t i = 0; i < sizeof ms / sizeof *ms; i++)
      {
        const uint32_t m = ms[i];
        DP_CHECK (dp_wlan_window_resolve (WLAN_WINDOW_STANDARD, m) == 2u * m);
        DP_CHECK (dp_wlan_window_resolve (0, m) == 0);
        DP_CHECK (dp_wlan_window_resolve (3, m) == 3);
        dp_wlan_state_t *d
            = dp_wlan_create (2, 2, 0u, WLAN_WINDOW_STANDARD, m);
        dp_wlan_state_t *r = dp_wlan_create (2, 2, 0u, 0, m);
        DP_REQUIRE (d != NULL && r != NULL);
        /* the state holds the count, never the sentinel */
        DP_CHECK (d->window == 2u * m && r->window == 0);
        /* the PPDU is longer by the window: ppdu_max_out reads it */
        DP_CHECK (dp_wlan_ppdu_max_out (d, 100)
                  == dp_wlan_ppdu_max_out (r, 100) + 2u * m);
        dp_wlan_destroy (d);
        dp_wlan_destroy (r);
      }
    /* the oversampling is still named first, and a refusal about the window
       never quotes the sentinel */
    DP_CHECK (strstr (dp_wlan_params_why (0, 0, 0u, WLAN_WINDOW_STANDARD, 0),
                      "oversample")
              != NULL);
    DP_CHECK (dp_wlan_params_why (0, 0, 0u, WLAN_WINDOW_STANDARD, 4) == NULL);
    DP_CHECK (strstr (dp_wlan_params_why (0, 0, 0u, 81, 1), "0 to 80")
              != NULL);
    /* the free functions refuse the sentinel, leaving the modulator alone */
    {
      dp_ofdm_state_t *o = dp_ofdm_create ();
      DP_CHECK (dp_wlan_layout (o, dp_wlan_tables_standard (), 1,
                                WLAN_WINDOW_STANDARD, 1)
                == -1);
      DP_CHECK (o->n_cls == 0 && o->n_runs == 0 && !o->sealed);
      dp_ofdm_destroy (o);
      const dp_wlan_rate_t rate    = { 4, WLAN_CODE_3_4 };
      uint8_t              psdu[8] = { 0 };
      static float _Complex out[4096];
      DP_CHECK (dp_wlan_ppdu (dp_wlan_tables_standard (), &rate, psdu, 8, 93,
                              WLAN_WINDOW_STANDARD, 1, out, 4096)
                == 0);
    }
  }

  /* ── 10e. The window reaches a symbol body only above the guard interval ─
   * The header (dp_wlan_create): "Above the 16 * M guard interval the
   * cross-fade reaches into the symbol body." The modulator weights only a
   * symbol's first `window` samples (ofdm_core.h, "The window"), and a
   * receiver's transform takes the last 64 M samples of each SIGNAL and Data
   * symbol, so at window <= 16 M every body is bit for bit the unwindowed
   * one. At M = 2 the minimal pair is 32 against 33: at 33 the first body
   * sample of each symbol moves and the other 127 do not. */
  {
    const dp_wlan_rate_t r36 = { 4, WLAN_CODE_3_4 };
    const unsigned       m   = 2;
    const size_t         mz  = m;
    size_t               n0, n32, n33;
    float _Complex      *x0  = render_ppdu (&r36, 100, 93, 0, m, &n0);
    float _Complex      *x32 = render_ppdu (&r36, 100, 93, 16 * m, m, &n32);
    float _Complex *x33 = render_ppdu (&r36, 100, 93, 16 * m + 1, m, &n33);
    DP_REQUIRE (x0 && x32 && x33);
    const size_t n_sym  = dp_wlan_rate_n_sym (&r36, 100);
    int          same32 = 1, first33 = 1, rest33 = 1;
    for (size_t s = 0; s < 1 + n_sym; s++)
      {
        const size_t body = mz * (320 + 80 * s + 16);
        same32 &= memcmp (x0 + body, x32 + body, 64 * mz * sizeof *x0) == 0;
        first33 &= x0[body] != x33[body];
        rest33 &= memcmp (x0 + body + 1, x33 + body + 1,
                          (64 * mz - 1) * sizeof *x0)
                  == 0;
      }
    DP_CHECK_MSG (same32, "a window of 16 M leaves every body bit for bit");
    DP_CHECK_MSG (first33, "at 16 M + 1 each body's first sample moves");
    DP_CHECK_MSG (rest33, "and only the first");
    free (x0);
    free (x32);
    free (x33);
  }

  /* ── 10f. A layout refused by its arguments leaves the modulator untouched
   * dp_wlan_layout's @note: every argument is decided before the first add
   * to `o`, so a refusal by one leaves no class, no run and no seal, and the
   * same object then takes a valid layout exactly as a fresh one does. One
   * row per argument, the others good; the control is the good call itself.
   * The window row is the one the modulator would otherwise refuse after
   * adding the L-STF and L-LTF classes (80 M < window <= 160 M). */
  {
    const dp_wlan_tables_t *std = dp_wlan_tables_standard ();
    static const struct
    {
      const char *what;
      int         null_tables;
      size_t      n_sym;
      unsigned    window, m;
    } bad[] = {
      { "n_sym 0", 0, 0, 0, 1 },
      { "n_sym WLAN_N_SYM_MAX + 1", 0, WLAN_N_SYM_MAX + 1, 0, 1 },
      { "oversample 0", 0, 1, 0, 0 },
      { "oversample WLAN_OVERSAMPLE_MAX + 1", 0, 1, 0,
        WLAN_OVERSAMPLE_MAX + 1 },
      { "window 80 M + 1", 0, 1, 81, 1 },
      { "NULL tables", 1, 1, 0, 1 },
    };
    dp_ofdm_state_t *fresh = dp_ofdm_create ();
    NEED (dp_wlan_layout (fresh, std, 1, 0, 1) == 0);
    const size_t    n_pts = dp_ofdm_points_remaining (fresh);
    const size_t    n_out = dp_ofdm_modulate_max_out (fresh, n_pts);
    float _Complex *pts   = malloc (n_pts * sizeof *pts);
    float _Complex *want  = malloc (n_out * sizeof *want);
    float _Complex *got   = malloc (n_out * sizeof *got);
    NEED (pts && want && got && n_out > 0);
    for (size_t i = 0; i < n_pts; i++)
      pts[i] = (i & 1) ? 1.0f : -1.0f;
    NEED (dp_ofdm_modulate (fresh, pts, n_pts, want, n_out) == n_out);
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
      {
        dp_ofdm_state_t *o = dp_ofdm_create ();
        DP_CHECK_MSG (dp_wlan_layout (o, bad[i].null_tables ? NULL : std,
                                      bad[i].n_sym, bad[i].window, bad[i].m)
                          == -1,
                      bad[i].what);
        DP_CHECK_MSG (o->n_cls == 0 && o->n_runs == 0 && !o->sealed,
                      "an argument refusal leaves the modulator untouched");
        DP_CHECK_MSG (dp_wlan_layout (o, std, 1, 0, 1) == 0
                          && dp_ofdm_points_remaining (o) == n_pts
                          && dp_ofdm_modulate (o, pts, n_pts, got, n_out)
                                 == n_out
                          && memcmp (got, want, n_out * sizeof *got) == 0,
                      "and then takes a valid layout as a fresh one does");
        dp_ofdm_destroy (o);
      }
    free (pts);
    free (want);
    free (got);
    dp_ofdm_destroy (fresh);
  }

  /* ── 11. The scrambler seed is a linear map of the prefix ───────────────
   * dp_wlan_scrambler_sequence() reaches the pn seed by XORing seven
   * literals. Pinned for all 127 states against the search it replaced:
   * the seed whose first seven chips are the state's prefix. */
  for (unsigned st = 1; st < 128; st++)
    {
      uint8_t got[70], want[70];
      DP_CHECK (dp_wlan_scrambler_sequence ((uint8_t)st, 70, got) == 70);
      int found = 0;
      for (uint64_t sd = 1; sd < 128 && !found; sd++)
        {
          dp_pn_state_t *p = dp_pn_create (0x48u, sd, 7, PN_GALOIS);
          dp_pn_generate (p, 70, want, 70);
          dp_pn_destroy (p);
          found = memcmp (got, want, 70) == 0;
        }
      DP_CHECK (found);
      /* the 127 states give 127 distinct prefixes: the map is a bijection */
      for (unsigned o = 1; o < st; o++)
        {
          uint8_t other[7];
          dp_wlan_scrambler_sequence ((uint8_t)o, 7, other);
          DP_CHECK (memcmp (got, other, 7) != 0);
        }
    }

  /* ── 12. The stages on the rate holder are the free functions ───────────
   * dp_wlan_signal_bits_why, _data_bits_why, _map_why, _points_why,
   * _mpdu_why call the free functions over this
   * object's rate and the standard tables, and say why they refuse. */
  {
    const dp_wlan_tables_t *t = dp_wlan_tables_standard ();
    const dp_wlan_rate_t    r = { 4, WLAN_CODE_3_4 };
    dp_wlan_state_t        *w = dp_wlan_create (2, 2, 0u, 0, 1);
    DP_REQUIRE (w != NULL);
    uint8_t psdu[100];
    for (size_t i = 0; i < 100; i++)
      psdu[i] = (uint8_t)(i * 29 + 5);
    const char *why = NULL;

    uint8_t a[WLAN_PSDU_MAX * 8], b[WLAN_PSDU_MAX * 8];
    DP_CHECK (dp_wlan_signal_bits_max_out (w) == WLAN_SIG_BITS);
    DP_CHECK (dp_wlan_signal_bits_why (w, 100, a, WLAN_SIG_BITS, &why)
              == WLAN_SIG_BITS);
    DP_CHECK (dp_wlan_signal_bits (t, &r, 100, b) == WLAN_SIG_BITS);
    DP_CHECK (memcmp (a, b, WLAN_SIG_BITS) == 0);
    DP_CHECK (dp_wlan_signal_bits_why (w, 0, a, WLAN_SIG_BITS, &why) == -1);
    DP_CHECK (strcmp (why, "the PSDU is 1 to 4095 octets") == 0);

    const size_t nb = dp_wlan_data_bits_max_out (w, 100);
    DP_CHECK (nb == 6 * 144);
    DP_CHECK (dp_wlan_data_bits_why (w, psdu, 100, 93, a, nb, &why)
              == (int64_t)nb);
    DP_CHECK (dp_wlan_data_bits (&r, psdu, 100, 93, b, nb) == nb);
    DP_CHECK (memcmp (a, b, nb) == 0);
    DP_CHECK (dp_wlan_data_bits_why (w, psdu, 100, 0, a, nb, &why) == -1);
    DP_CHECK (strcmp (why, "the scrambler state is 1 to 127") == 0);
    DP_CHECK (dp_wlan_data_bits_why (w, psdu, 100, 93, a, nb - 1, &why) == -1);
    DP_CHECK (strcmp (why, "the output buffer is shorter than the Data field")
              == 0);

    float _Complex pa[48 + 48 * 6], pb[48 + 48 * 6];
    DP_CHECK (dp_wlan_points_max_out (w, 100) == 48 + 48 * 6);
    DP_CHECK (dp_wlan_points_why (w, psdu, 100, 93, pa, 48 + 48 * 6, &why)
              == 48 + 48 * 6);
    DP_CHECK (dp_wlan_points (t, &r, psdu, 100, 93, pb, 48 + 48 * 6)
              == 48 + 48 * 6);
    DP_CHECK (memcmp (pa, pb, sizeof pa) == 0);
    DP_CHECK (dp_wlan_points_why (w, psdu, 0, 93, pa, 48 + 48 * 6, &why)
              == -1);
    DP_CHECK (strcmp (why, "the PSDU is 1 to 4095 octets") == 0);

    /* Each remaining refusal says why and leaves the output alone; the
     * accepted call that differs in that one argument is above, or below for
     * the mapper. The capacities are 0 for a length no PSDU has. */
    {
      const size_t np = 48 + 48 * 6;
      uint8_t      kept[6 * 144];
      float _Complex keptp[48 + 48 * 6];
      const uint8_t four[4] = { 0, 1, 1, 0 };
      static const struct
      {
        int         call; /* 0 signal, 1 data, 2 map, 3 points */
        size_t      n_in, room;
        const char *why;
        const char *name; /* what a failure prints */
      } no[] = {
        { 0, 100, 23, "the output buffer is shorter than the SIGNAL field",
          "signal_bits_why refuses a short buffer" },
        { 1, 0, 864, "the PSDU is 1 to 4095 octets",
          "data_bits_why refuses 0 octets" },
        { 1, 4096, 864, "the PSDU is 1 to 4095 octets",
          "data_bits_why refuses 4096 octets" },
        { 2, 4, 0, "the output buffer is shorter than the points",
          "map_why refuses a short buffer" },
        { 3, 100, 335, "the output buffer is shorter than the points",
          "points_why refuses a short buffer" },
      };
      for (size_t i = 0; i < sizeof no / sizeof *no; i++)
        {
          int64_t got = 0;
          int     ok  = 1;
          memset (kept, 0xAB, sizeof kept);
          for (size_t k = 0; k < np; k++)
            keptp[k] = 123.0f;
          why = NULL;
          if (no[i].call == 0)
            got = dp_wlan_signal_bits_why (w, no[i].n_in, kept, no[i].room,
                                           &why);
          else if (no[i].call == 1)
            got = dp_wlan_data_bits_why (w, psdu, no[i].n_in, 93, kept,
                                         no[i].room, &why);
          else if (no[i].call == 2)
            got = dp_wlan_map_why (w, four, no[i].n_in, keptp, no[i].room,
                                   &why);
          else
            got = dp_wlan_points_why (w, psdu, no[i].n_in, 93, keptp,
                                      no[i].room, &why);
          DP_CHECK_MSG (got == -1 && why && strcmp (why, no[i].why) == 0,
                        no[i].name);
          for (size_t k = 0; k < sizeof kept; k++)
            ok &= kept[k] == 0xAB;
          for (size_t k = 0; k < np; k++)
            ok &= crealf (keptp[k]) == 123.0f && cimagf (keptp[k]) == 0.0f;
          if (!ok)
            printf ("  %s, but changes its output\n", no[i].name);
          DP_CHECK_MSG (ok, "a refusal leaves the output alone");
        }
      DP_CHECK (dp_wlan_map_why (w, four, 4, keptp, 1, &why) == 1);
      DP_CHECK (dp_wlan_data_bits_max_out (w, 0) == 0
                && dp_wlan_data_bits_max_out (w, 4096) == 0
                && dp_wlan_data_bits_max_out (w, 4095) > 0);
      DP_CHECK (dp_wlan_points_max_out (w, 0) == 0
                && dp_wlan_points_max_out (w, 4096) == 0
                && dp_wlan_points_max_out (w, 4095) > 0);
    }

    uint8_t bits[16];
    for (size_t i = 0; i < 16; i++)
      bits[i] = (uint8_t)((i * 5 + 1) & 1);
    float _Complex ma[4], mb[4];
    DP_CHECK (dp_wlan_map_max_out (w, 16) == 4);
    DP_CHECK (dp_wlan_map_why (w, bits, 16, ma, 4, &why) == 4);
    DP_CHECK (dp_wlan_map (t, 4, bits, 16, mb) == 4);
    DP_CHECK (memcmp (ma, mb, sizeof ma) == 0);
    DP_CHECK (dp_wlan_map_why (w, bits, 15, ma, 4, &why) == -1);
    DP_CHECK (strcmp (why, "the bits are a whole number of groups of n_bpsc")
              == 0);

    /* mpdu: a header is the data wrap, none is the FCS wrap, an empty one
       is the same octets as none */
    DP_CHECK (dp_wlan_mpdu_max_out (w, 24) == WLAN_PSDU_MAX);
    DP_CHECK (
        dp_wlan_mpdu_why (w, psdu + 24, 10, psdu, 24, a, WLAN_PSDU_MAX, &why)
        == 38);
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_DATA, psdu, 24, psdu + 24, 10, b, 38)
              == 38);
    DP_CHECK (memcmp (a, b, 38) == 0);
    DP_CHECK (dp_wlan_mpdu_why (w, psdu, 34, NULL, 0, a, WLAN_PSDU_MAX, &why)
              == 38);
    DP_CHECK (dp_wlan_mpdu (WLAN_MAC_FCS, NULL, 0, psdu, 34, b, 38) == 38);
    DP_CHECK (memcmp (a, b, 38) == 0);
    uint8_t c[WLAN_PSDU_MAX];
    DP_CHECK (dp_wlan_mpdu_why (w, psdu, 34, psdu, 0, c, WLAN_PSDU_MAX, &why)
              == 38);
    DP_CHECK (memcmp (a, c, 38) == 0); /* an empty header is no header */
    DP_CHECK (dp_wlan_mpdu_why (w, psdu + 24, 10, psdu, 24, a, 37, &why)
              == -1);
    DP_CHECK (strcmp (why, "the output buffer is shorter than the MPDU") == 0);
    dp_wlan_destroy (w);
  }

  /* dp_wlan_rate_resolve: every row of its table, the pair always read
     from the table, and the outputs untouched on a refusal */
  {
    const dp_wlan_tables_t *std = dp_wlan_tables_standard ();
    int                     c, r;
    /* both auto, no rate: the default's pair, which the table names */
    c = WLAN_CONSTELLATION_AUTO;
    r = WLAN_CODE_AUTO;
    DP_CHECK (dp_wlan_rate_resolve (std, &c, &r, 0) == NULL);
    dp_wlan_rate_t want;
    DP_REQUIRE (dp_wlan_rate_from_mbps (std, WLAN_MBPS_DEFAULT, &want));
    DP_CHECK (dp_wlan_n_bpsc (c) == want.n_bpsc && r == (int)want.code);
    DP_CHECK (c == 2 && r == WLAN_CODE_3_4); /* 36 is 16-QAM at 3/4 */
    /* both auto with a rate: each of the eight, read from the table */
    for (size_t i = 0; i < std->n_signal_rates; i++)
      {
        const unsigned m = std->signal_rates[i].mbps;
        c                = WLAN_CONSTELLATION_AUTO;
        r                = WLAN_CODE_AUTO;
        DP_CHECK (dp_wlan_rate_resolve (std, &c, &r, m) == NULL);
        DP_CHECK (dp_wlan_n_bpsc (c) == std->signal_rates[i].rate.n_bpsc);
        DP_CHECK (r == (int)std->signal_rates[i].rate.code);
        /* and dp_wlan_create agrees: mbps N is the pair's object */
        dp_wlan_state_t *a = dp_wlan_create (WLAN_CONSTELLATION_AUTO,
                                             WLAN_CODE_AUTO, m, 0, 1);
        dp_wlan_state_t *b = dp_wlan_create (c, r, 0u, 0, 1);
        DP_REQUIRE (a && b);
        DP_CHECK (a->rate_mbps == m && b->rate_mbps == m);
        DP_CHECK (a->n_bpsc == b->n_bpsc && a->code == b->code);
        dp_wlan_destroy (a);
        dp_wlan_destroy (b);
      }
    /* both given: unchanged, even a pair with no row (params_why's job) */
    c = 0;
    r = WLAN_CODE_2_3;
    DP_CHECK (dp_wlan_rate_resolve (std, &c, &r, 0) == NULL);
    DP_CHECK (c == 0 && r == WLAN_CODE_2_3);
    /* refusals leave the outputs as they were */
    static const struct
    {
      int         c, r;
      unsigned    mbps;
      const char *why;
    } bad[] = {
      { 2, WLAN_CODE_AUTO, 0, "are one rate: give both" },
      { WLAN_CONSTELLATION_AUTO, 0, 0, "are one rate: give both" },
      { 2, WLAN_CODE_3_4, 36, "is a spelling of constellation" },
      { 2, WLAN_CODE_AUTO, 36, "is a spelling of constellation" },
      { WLAN_CONSTELLATION_AUTO, 0, 36, "is a spelling of constellation" },
      { WLAN_CONSTELLATION_AUTO, WLAN_CODE_AUTO, 37, "one of 6, 9, 12" },
      { WLAN_CONSTELLATION_AUTO, WLAN_CODE_AUTO, 5, "one of 6, 9, 12" },
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
      {
        c             = bad[i].c;
        r             = bad[i].r;
        const char *w = dp_wlan_rate_resolve (std, &c, &r, bad[i].mbps);
        DP_CHECK (w && strstr (w, bad[i].why));
        DP_CHECK (c == bad[i].c && r == bad[i].r);
        /* the constructor refuses in the same words */
        const char *got = NULL;
        DP_CHECK (
            dp_wlan_create_why (bad[i].c, bad[i].r, bad[i].mbps, 0, 1, &got)
            == NULL);
        DP_CHECK (got && w && strcmp (got, w) == 0);
      }
    /* an empty table names no default: refused, not a guess */
    c = WLAN_CONSTELLATION_AUTO;
    r = WLAN_CODE_AUTO;
    DP_CHECK (dp_wlan_rate_resolve (dp_wlan_tables_empty (), &c, &r, 0)
              != NULL);
    DP_CHECK (c == WLAN_CONSTELLATION_AUTO && r == WLAN_CODE_AUTO);
    /* the MAC: auto is the FCS, every other mode as given */
    DP_CHECK (dp_wlan_mac_resolve (WLAN_MAC_AUTO) == WLAN_MAC_FCS);
    DP_CHECK (dp_wlan_mac_resolve (WLAN_MAC_NONE) == WLAN_MAC_NONE);
    DP_CHECK (dp_wlan_mac_resolve (WLAN_MAC_DATA) == WLAN_MAC_DATA);
  }

  /* ── 13. All eight rates against the reference chain ────────────────────
   * What the reference is, and which of its rules aren't checked, is above
   * ref_rate_t. It isn't a check against a printed PPDU. There is no window
   * anywhere here, so no sample is a mix of two symbols, every 64 M samples
   * read are one symbol's plain transform, and a window is sections 8, 10c
   * and 10e's. */
  DP_CHECK (grid_bound (1) < grid_limit (1)
            && grid_bound (2) < grid_limit (2));
  for (int q = 0; q < 8; q++)
    {
      const ref_rate_t       *R = &REF_RATES[q];
      const dp_wlan_rate_t    r = { R->bpsc, R->code };
      const dp_wlan_tables_t *T = dp_wlan_tables_standard ();
      static uint8_t          psdu[WLAN_PSDU_MAX];
      uint32_t                seed = 1700u + (uint32_t)q;
      for (size_t i = 0; i < WLAN_PSDU_MAX; i++)
        psdu[i] = (uint8_t)(dp_xs32 (&seed) >> 24);

      /* its row of the printed tables. CONTROL: a wrong value in each
       * column is seen in that column, and in no other */
      DP_CHECK_MSG (rate_row_wrong (R, (size_t)q) == 0,
                    "every column of its row in the printed rate tables");
      for (int col = 0; col < N_COLS; col++)
        {
          ref_rate_t row = *R;
          switch (col)
            {
            case COL_MBPS:
              row.mbps++;
              break;
            case COL_MODULATION:
              row.modulation = (row.modulation + 1) % 4;
              break;
            case COL_CODE:
              row.code = WLAN_CODE_5_6;
              break;
            case COL_BPSC:
              row.bpsc++;
              break;
            case COL_CBPS:
              row.cbps++;
              break;
            case COL_DBPS:
              row.dbps++;
              break;
            case COL_RATE_BITS:
              row.rate = R->rate[0] == '1' ? "0000" : "1000";
              break;
            default:
              row.kbps10++;
            }
          DP_CHECK_MSG (rate_row_wrong (&row, (size_t)q) == 1u << col,
                        "a wrong value is seen in its own column");
        }

      /* the least and the most any length pads, and where: the typed edges
       * are the ones there are. Nothing pads by 0: 22 + 8 L isn't a multiple
       * of any N_DBPS */
      size_t lo = SIZE_MAX, hi = 0, at_lo = 0, at_hi = 0;
      for (size_t len = 1; len <= WLAN_PSDU_MAX; len++)
        {
          const size_t pad = (R->dbps - (22 + 8 * len) % R->dbps) % R->dbps;
          if (pad < lo)
            {
              lo    = pad;
              at_lo = len;
            }
          if (pad > hi)
            {
              hi    = pad;
              at_hi = len;
            }
        }
      DP_CHECK (lo == 2 && at_lo == R->len2 && hi == R->pad_max);

      /* every bit at one octet, the least pad, an octet past it, the most
       * pad, and the longest PSDU, its octets recovered by undoing the
       * register. CONTROLS: one symbol fewer doesn't hold the field, another
       * state's bits differ, and so do those of a PSDU with its last octet
       * changed. */
      const size_t lens[5] = { 1, R->len2, R->len2 + 1, at_hi, WLAN_PSDU_MAX };
      for (int e = 0; e < 5; e++)
        {
          const size_t len = lens[e], ns = ref_n_sym (R, len);
          const size_t n    = ns * R->dbps;
          uint8_t     *got  = malloc (n);
          uint8_t     *want = malloc (n);
          uint8_t     *seq  = malloc (n);
          int          ok   = 1;
          NEED (got && want && seq);
          DP_CHECK_MSG (dp_wlan_rate_n_sym (&r, len) == ns,
                        "the symbol count at a padding edge");
          DP_CHECK ((ns - 1) * R->dbps < 22 + 8 * len);
          if (dp_wlan_data_bits (&r, psdu, len, 93, got, n) != n)
            DP_RECORD_FAIL ();
          else
            {
              ref_data_bits (R, psdu, len, 93, ns, want);
              DP_CHECK_MSG (memcmp (got, want, n) == 0,
                            "every bit of the Data field");
              ref_scramble (93, n, seq);
              for (size_t i = 0; i < len; i++)
                {
                  unsigned o = 0;
                  for (size_t b = 0; b < 8; b++)
                    o |= (unsigned)(got[16 + 8 * i + b] ^ seq[16 + 8 * i + b])
                         << b;
                  ok &= o == psdu[i];
                }
              DP_CHECK_MSG (ok, "every octet of the PSDU comes back");
              ref_data_bits (R, psdu, len, 94, ns, want);
              DP_CHECK (memcmp (got, want, n) != 0);
              psdu[len - 1] ^= 0x80u;
              ref_data_bits (R, psdu, len, 93, ns, want);
              DP_CHECK (memcmp (got, want, n) != 0);
              psdu[len - 1] ^= 0x80u;
            }
          free (got);
          free (want);
          free (seq);
          /* and the points and the samples of every field, at M = 1 */
          check_samples (R, psdu, len, 1);
        }

      /* At M = 2 every one of the 128 bins, the ones that carry nothing
       * included: at every other sample a value at 64 + k is the same as one
       * at 128 + k, so M = 1 and the decimated PPDU of section 10c can't
       * tell them apart. */
      check_samples (R, psdu, 100, 2);

      /* One more length, whose samples the CONTROLS are made from. 6 Mb/s
       * takes a PSDU long enough for the polarity to repeat twice. */
      const size_t    len = q ? 100 : 800;
      ref_ppdu_t      f   = ref_ppdu (R, psdu, len, 93);
      const size_t    np  = 48 * (1 + f.n_sym);
      const size_t    n   = 400 + 80 * f.n_sym;
      float _Complex *pts = malloc (np * sizeof *pts);
      float _Complex *x   = malloc (n * sizeof *x);
      NEED (pts && x);
      DP_CHECK (q || f.n_sym > 2 * 127);
      DP_CHECK (dp_wlan_points (T, &r, psdu, len, 93, pts, np) == np);
      DP_CHECK (dp_wlan_ppdu (T, &r, psdu, len, 93, 0, 1, x, n) == n);
      int ok = 1;
      for (size_t i = 0; i < np; i++)
        ok &= cabs ((double _Complex)pts[i] - f.pts[i]) < 1e-5;
      DP_CHECK_MSG (ok, "every point of SIGNAL and Data");
      size_t bad_p;
      DP_CHECK_MSG (grid_errors (x, 1, &f, &REF_PILOTS, 0, &bad_p) == 0,
                    "every data and null subcarrier of the samples");
      DP_CHECK_MSG (bad_p == 0, "every pilot of the samples");

      /* every symbol is 80 samples, the first 16 a copy of its last 16
       * (TS 101 475, 5.6). CONTROL: the 8-sample prefix it also allows would
       * end the copy half way, and these aren't that. */
      int cp16 = 1, cp8 = 1;
      for (size_t sy = 0; sy <= f.n_sym; sy++)
        {
          const float _Complex *b = x + 320 + 80 * sy;
          cp16 &= memcmp (b, b + 64, 16 * sizeof *b) == 0;
          cp8 &= memcmp (b, b + 72, 8 * sizeof *b) == 0;
        }
      DP_CHECK_MSG (cp16, "a 16-sample cyclic prefix");
      DP_CHECK (!cp8);

      /* The training fields, at M = 1 and 2. CONTROLS for the comparison
       * with the printed sequences: each field mirrored, 1% over its scale,
       * and at M = 2 with its negative subcarriers at 64 + k; and that
       * alias for SIGNAL and Data. */
      for (unsigned m = 1; m <= 2; m++)
        {
          const size_t    nm = m * n, sm = m;
          float _Complex *y = malloc (nm * sizeof *y);
          NEED (y);
          DP_CHECK (dp_wlan_ppdu (T, &r, psdu, len, 93, 0, m, y, nm) == nm);
          DP_CHECK_MSG (training_errors (y, m, 0, TRAIN_PRINTED) == 0,
                        "the finished L-STF against TS 101 475's S_B");
          DP_CHECK_MSG (training_errors (y, m, 1, TRAIN_PRINTED) == 0,
                        "the finished L-LTF against TS 101 475's S_C");
          for (int ltf = 0; ltf < 2; ltf++)
            for (int how = TRAIN_MIRRORED; how <= TRAIN_ALIAS; how++)
              if (how != TRAIN_ALIAS || m > 1)
                DP_CHECK_MSG (training_errors (y, m, ltf, how) > 0,
                              "a wrong training sequence isn't accepted");
          if (m > 1)
            DP_CHECK_MSG (grid_errors (y, m, &f, &REF_PILOTS, 1, &bad_p) > 0
                              && bad_p > 0,
                          "an aliased subcarrier isn't accepted");

          /* TS 101 475, 5.7.1: the L-LTF's prefix is the last 32 samples of
           * a C, so the body's last quarter. CONTROL: its first isn't. */
          const float _Complex *c = y + sm * 192;
          DP_CHECK_MSG (memcmp (y + sm * 160, c + sm * 96, sm * 32 * sizeof *y)
                            == 0,
                        "the L-LTF's prefix is its body's last quarter");
          DP_CHECK (memcmp (y + sm * 160, c, sm * 32 * sizeof *y) != 0);

          /* OUR OWN RULE, which no source here prints: the L-STF is ten
           * equal periods. TS 101 475's burst inverts its last short symbol,
           * so it can't show this. Two samples are each within the bound of
           * their own sum. CONTROL: that inverted last period. */
          const double tol   = 2.0 * grid_limit (m) * sqrt (64.0 * sm);
          int          equal = 1, inverted = 1;
          for (size_t i = 0; i < sm * 144; i++)
            equal &= close_c (y[i], y[i + sm * 16], tol);
          for (size_t i = sm * 128; i < sm * 144; i++)
            inverted &= close_c (-y[i], y[i + sm * 16], tol);
          DP_CHECK_MSG (equal, "the L-STF's ten equal periods (our rule)");
          DP_CHECK (!inverted);
          free (y);
        }

      /* CONTROLS, each the same comparison with one thing wrong. The
       * polarity from SIGNAL's neighbor, and of period 126, which only a
       * PPDU longer than that shows; the last pilot's sign; a pilot one
       * subcarrier over; and one data point, the last */
      ref_pilots_t pl = REF_PILOTS;
      pl.first        = 1;
      DP_CHECK (grid_errors (x, 1, &f, &pl, 0, &bad_p) == 0 && bad_p > 0);
      pl        = REF_PILOTS;
      pl.period = 126;
      DP_CHECK (grid_errors (x, 1, &f, &pl, 0, &bad_p) == 0);
      DP_CHECK (q ? bad_p == 0 : bad_p > 0);
      pl      = REF_PILOTS;
      pl.v[3] = 1.0;
      DP_CHECK (grid_errors (x, 1, &f, &pl, 0, &bad_p) == 0
                && bad_p == 1 + f.n_sym);
      pl      = REF_PILOTS;
      pl.k[3] = 22;
      DP_CHECK (grid_errors (x, 1, &f, &pl, 0, &bad_p) > 0);
      f.pts[np - 1] = -f.pts[np - 1];
      DP_CHECK (grid_errors (x, 1, &f, &REF_PILOTS, 0, &bad_p) == 1
                && bad_p == 0);
      free (pts);
      free (x);
      ref_free (&f);
    }

  DP_TEST_END ("test_wlan_core");
}

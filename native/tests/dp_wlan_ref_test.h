/**
 * @file dp_wlan_ref_test.h
 * @brief An 802.11 non-HT PPDU from its PSDU to its subcarriers, and the
 *        comparison of rendered samples with it, for wlan's and wfmgen's
 *        tests.
 *
 * One chain, so `dp_wlan_ppdu()` (test_wlan_core.c, section 13) and wfmgen's
 * presets (test_wfm_ofdm_bridge.c) are held to the same reference. What each
 * step comes from, and what isn't checked, is above `ref_rate_t`. The
 * comparison's wrong cases are the controls in those two tests.
 */
#ifndef DP_WLAN_REF_TEST_H
#define DP_WLAN_REF_TEST_H

#include "doppler/dp_complex.h"
#include "doppler/wlan/wlan_core.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REF_TWOPI 6.283185307179586

/* Eq. (17-16) and (17-17) as posted on #3109, written here with no code of
 * the library's: the second interleaver permutation,
 *   s = max (N_BPSC / 2, 1)
 *   j = s * floor (i / s) + (i + N_CBPS - floor (16 i / N_CBPS)) mod s.
 * A RE-DERIVATION from the printed equation, not a printed table: a misread
 * equation would be shared with the table under test. `flip` is the control,
 * the same formula with the sign of the floor term reversed (the slip an
 * audit named), which must disagree with the table somewhere. */
static inline size_t
ref_perm2 (size_t i, size_t n_cbps, size_t n_bpsc, int flip)
{
  const size_t s = n_bpsc / 2 > 1 ? n_bpsc / 2 : 1;
  const size_t f = 16 * i / n_cbps;
  const size_t t = flip ? i + n_cbps + f : i + n_cbps - f;
  return s * (i / s) + t % s;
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
 *     20 MHz rate's modulation, code rate, N_BPSC, N_CBPS and N_DBPS.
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
  { 1, DP_WLAN_CODE_1_2, 24, "1101", 3, 18, 0, 48, 6, 3000 },
  { 1, DP_WLAN_CODE_3_4, 36, "1111", 6, 34, 0, 48, 9, 4500 },
  { 2, DP_WLAN_CODE_1_2, 48, "0101", 3, 42, 1, 96, 12, 6000 },
  { 2, DP_WLAN_CODE_3_4, 72, "0111", 6, 66, 1, 96, 18, 9000 },
  { 4, DP_WLAN_CODE_1_2, 96, "1001", 9, 90, 2, 192, 24, 12000 },
  { 4, DP_WLAN_CODE_3_4, 144, "1011", 15, 138, 2, 192, 36, 18000 },
  { 6, DP_WLAN_CODE_2_3, 192, "0001", 21, 186, 3, 288, 48, 24000 },
  { 6, DP_WLAN_CODE_3_4, 216, "0011", 24, 210, 3, 288, 54, 27000 },
};

/* p_0 .. p_126 as TS 101 475 V1.3.1, 5.6, prints them: + is 1, - is -1. */
static const char ETSI_PN[]
    = "++++---+----++-+--++-++-++++++-+++-++--+++-+---+-+--+--+++++--++"
      "--+-+-++---++----+--+-++++-+-+-+-----+-++-+-+++--+---+++-------";

/* The register x1 .. x7 of x^7 + x^4 + 1, `state` with x1 its most
 * significant bit: the output is x7 xor x4, and goes back in at x1. */
static inline void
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
static inline size_t
ref_n_sym (const ref_rate_t *r, size_t len)
{
  size_t n = 1;
  while (n * r->dbps < 16 + 8 * len + 6)
    n++;
  return n;
}

/* The Data field's n_sym * N_DBPS bits. */
static inline void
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
static inline double _Complex ref_point (unsigned bpsc, const uint8_t *b)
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
static inline size_t
ref_points (unsigned bpsc, dp_wlan_code_t code, const uint8_t *in, size_t n,
            double _Complex *out)
{
  /* which of A0 B0 A1 B1 A2 B2 is sent, and how many source bits repeat */
  const char  *sent = code == DP_WLAN_CODE_1_2   ? "11"
                      : code == DP_WLAN_CODE_2_3 ? "1110"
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
#define REF_NEED(c)                                                           \
  do                                                                          \
    {                                                                         \
      if (!(c))                                                               \
        {                                                                     \
          DP_TEST_ERR ("FAIL fixture: %s\n", #c);                             \
          exit (1);                                                           \
        }                                                                     \
    }                                                                         \
  while (0)

static inline ref_ppdu_t
ref_ppdu (const ref_rate_t *r, const uint8_t *psdu, size_t len, unsigned state)
{
  ref_ppdu_t f;
  uint8_t    sig[24] = { 0 };
  f.n_sym            = ref_n_sym (r, len);
  f.bits             = malloc (f.n_sym * r->dbps);
  f.pts              = malloc (48 * (1 + f.n_sym) * sizeof *f.pts);
  REF_NEED (f.bits && f.pts);
  for (int i = 0; i < 4; i++)
    sig[i] = (uint8_t)(r->rate[i] - '0');
  for (int i = 0; i < 12; i++)
    sig[5 + i] = (uint8_t)((len >> i) & 1u);
  for (int i = 0; i < 17; i++)
    sig[17] ^= sig[i];
  REF_NEED (ref_points (1, DP_WLAN_CODE_1_2, sig, 24, f.pts) == 48);
  ref_data_bits (r, psdu, len, state, f.n_sym, f.bits);
  REF_NEED (
      ref_points (r->bpsc, r->code, f.bits, f.n_sym * r->dbps, f.pts + 48)
      == 48 * f.n_sym);
  return f;
}

static inline void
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
static inline double
grid_bound (unsigned m)
{
  const double u = ldexp (1.0, -24), mu = 20.0 * u;
  const double g4  = 4.0 * u / (1.0 - 4.0 * u);
  const double eta = mu + g4 * (sqrt (2.0) + mu);
  const double el  = log2 (64.0 * m) * eta;
  return el / (1.0 - el) + 4.0 * u;
}

static inline double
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

static inline size_t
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
        w[q][i] = cexp (-REF_TWOPI * i / (double)(64 << q) * I);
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
static inline int
grid_at (int k, unsigned m, int alias)
{
  return (alias && k < 0 ? 64 + k : k) + 32 * (int)m;
}

/* The subcarriers of SIGNAL and every Data symbol of `x`, a PPDU at M with
 * no window, that aren't the reference's: pilots in `*bad_p`, and data and
 * null ones in the return. */
static inline size_t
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

/* The subcarriers of two 64 M-sample stretches of the finished L-STF, or of
 * the L-LTF's two long symbols (`ltf`), that aren't the printed sequence's.
 * The L-STF's start `lead` M samples in, 0 to 32 and a multiple of 16: its
 * tones repeat every 16 M samples, so that moves no phase, and a window's
 * ramp up at the start of the PPDU is left out when `lead` is past it. */
static inline size_t
training_errors (const float _Complex *x, unsigned m, int ltf, int how,
                 size_t lead)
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
      bad += bins_out (x + (size_t)m * ((ltf ? 192 : lead) + 64 * half), m,
                       want, out);
    }
  return bad;
}

/* CRC-32/ISO-HDLC, a bit at a time: the FCS of `n` octets, sent least
 * significant octet first. Math, checked by its catalogue value. */
static inline uint32_t
ref_fcs (const uint8_t *p, size_t n)
{
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++)
    {
      c ^= p[i];
      for (int b = 0; b < 8; b++)
        c = (c >> 1) ^ ((c & 1u) ? 0xEDB88320u : 0u);
    }
  return ~c;
}

#endif /* DP_WLAN_REF_TEST_H */

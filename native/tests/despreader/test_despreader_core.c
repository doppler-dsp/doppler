/**
 * @file test_despreader_core.c
 * @brief Unit tests for the continuous DSSS despreader (Costas + DLL).
 *
 * Tests:
 *   1. Lifecycle / NULL-code guard / init==create parity
 *   2. Full receiver — small residual: carrier + code lock, zero BER (steps)
 *   3. FLL assist — a residual the bare PLL misses is locked
 *   4. Hard bits (periods_per_bit = 1) match the data, up to a global flip
 *   5. Bit-sync (periods_per_bit > 1) recovers data bits + detects the
 * boundary
 *   6. Reset reproducibility
 *   7. Bit polarity at a KNOWN carrier phase: bit b is sent as 1 - 2b
 *      (mpsk_core.h), so bits() returns the sent bits raw at phase 0 and
 *      every one complemented at pi -- both bit paths (doppler#2654)
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/despreader/despreader_core.h"
#include "doppler/dp_complex.h"
#include "doppler/mpsk/mpsk_core.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
make_code (uint8_t *code, size_t sf, uint32_t seed)
{
  uint32_t st = seed;
  for (size_t i = 0; i < sf; i++)
    code[i] = dp_bit (&st) > 0 ? 0u : 1u;
}

/* Build a continuous DSSS-BPSK signal: PN code x BPSK data (one data bit every
 * periods_per_bit code periods) x carrier exp(j 2pi f0 n), optional AWGN
 * sigma. Fills `data` with the +-1 bit per data symbol.  Returns sample count.
 */
static size_t
make_signal (float _Complex *rx, int *data, const uint8_t *code, size_t sf,
             size_t sps, size_t nper, size_t periods_per_bit, double f0,
             float sigma, uint32_t seed)
{
  uint32_t dst = seed ^ 0x5bd1e995u, nst = seed;
  size_t   k     = 0;
  double   cph   = 0.0;
  double   phase = 0.0, w = f0 * 2.0 * M_PI;
  int      bit = dp_bit (&dst);
  for (size_t p = 0; p < nper; p++)
    {
      if (p % periods_per_bit == 0) /* new data bit at the bit boundary */
        bit = dp_bit (&dst);
      data[p / periods_per_bit] = bit;
      for (size_t i = 0; i < sf * sps; i++, k++)
        {
          size_t idx       = (size_t)fmod (cph, (double)sf);
          float  csgn      = (code[idx] & 1u) ? -1.0f : 1.0f;
          float _Complex s = (float)bit * csgn * cexpf ((float)phase * I);
          if (sigma > 0.0f)
            {
              float gr = 0, gi = 0;
              for (int j = 0; j < 4; j++)
                gr += (float)dp_bit (&nst);
              for (int j = 0; j < 4; j++)
                gi += (float)dp_bit (&nst);
              s += CMPLXF (sigma * gr * 0.5f, sigma * gi * 0.5f);
            }
          rx[k] = s;
          cph += 1.0 / (double)sps;
          phase += w;
        }
    }
  return k;
}

/* Ambiguity-tolerant bit-error count of decisions vs truth over [lo,hi).
 * Only for the tests whose loop pulls in from an UNSEEDED offset, where the
 * pull-in alone picks the 0 or pi lock point. Polarity itself is test 7,
 * at a carrier phase the test chooses, and it counts errors raw. */
static int
amb_errors (const int *dec, const int *truth, size_t lo, size_t hi)
{
  int err = 0, n = (int)(hi - lo);
  for (size_t i = lo; i < hi; i++)
    if (dec[i] != truth[i])
      err++;
  return err < n - err ? err : n - err;
}

/* Spread nbits known bits, sent as 1 - 2b through dp_mpsk_constellation() (the
 * polarity's home), at zero frequency and carrier phase `phase`; run bits()
 * on a seeded despreader and count the decisions that differ from the sent
 * bits, RAW -- no min(e, 1 - e). The bit-sync path emits data bit i as its
 * i-th output (the boundary is at epoch 0 and the leading partial bit is
 * empty), so the comparison is index for index. */
static void
polarity_run (size_t sf, size_t sps, size_t ppb, float phase, size_t *n_bits,
              size_t *errs)
{
  const size_t nbits = 64, tsamps = sf * sps, n = nbits * ppb * tsamps;
  uint8_t     *code = malloc (sf), *tx = malloc (nbits), *rx = malloc (nbits);
  float _Complex *x  = malloc (n * sizeof (*x));
  uint32_t        st = 0x2654u;
  make_code (code, sf, 31u);
  const float _Complex rot = cexpf (phase * I);
  size_t k                 = 0;
  for (size_t b = 0; b < nbits; b++)
    {
      tx[b]         = dp_bit (&st) < 0 ? 1u : 0u;
      const float s = crealf (dp_mpsk_constellation (tx[b], 2)); /* 1 - 2b */
      for (size_t p = 0; p < ppb; p++)
        for (size_t i = 0; i < tsamps; i++, k++)
          x[k] = s * ((code[i / sps] & 1u) ? -1.0f : 1.0f) * rot;
    }
  dp_despreader_state_t *c = dp_despreader_create (
      code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, ppb);
  *n_bits = dp_despreader_bits (c, x, n, rx, nbits);
  *errs   = 0;
  for (size_t i = 0; i < *n_bits; i++)
    *errs += (rx[i] != tx[i]);
  dp_despreader_destroy (c);
  free (code);
  free (tx);
  free (rx);
  free (x);
}

DP_TLM_PLACE_OPS (dp_despreader, dp_despreader_state_t)

/* bits() has a loop of its own. */
static void
place_bits (void *o, const float _Complex *x, size_t n)
{
  uint8_t *b = malloc (n + 1);
  if (b)
    (void)dp_despreader_bits (o, x, n, b, n);
  free (b);
}

int
main (void)
{
  const size_t sf = 127, sps = 8, tsamps = sf * sps;

  /* 1. Lifecycle / guard / parity */
  {
    DP_CHECK (dp_despreader_create (NULL, 0, sps, 0.0, 0.0, 0.05, 0.005, 0.0,
                                    0.707, 0.5, 1)
              == NULL);
    uint8_t code[127];
    make_code (code, sf, 1u);
    dp_despreader_state_t *c = dp_despreader_create (
        code, sf, sps, 0.001, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    DP_CHECK (c != NULL);
    if (!c)
      return 1;
    /* The code loop's own domain, refused at create and by its setter: a NaN
       spacing read code[2^62] on the first sample, and a NaN bn gave gains
       that never recover (doppler#2103). */
    DP_CHECK (dp_despreader_create (code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0,
                                    0.707, NAN, 1)
              == NULL);
    DP_CHECK (dp_despreader_create (code, sf, sps, 0.0, NAN, 0.05, 0.005, 0.0,
                                    0.707, 0.5, 1)
              == NULL);
    DP_CHECK (dp_despreader_create (code, sf, sps, 0.0, 0.0, 0.05, NAN, 0.0,
                                    0.707, 0.5, 1)
              == NULL);
    DP_CHECK (dp_despreader_set_bn_code (c, NAN) == DP_ERR_INVALID);
    DP_CHECK (dp_despreader_get_bn_code (c) == 0.005);
    /* And the carrier loop's, embedded by value through dp_costas_init(),
       which trusts its arguments: a NaN bn_carrier gave NaN gains
       (doppler#2112). */
    DP_CHECK (dp_despreader_create (code, sf, sps, 0.0, 0.0, NAN, 0.005, 0.0,
                                    0.707, 0.5, 1)
              == NULL);
    DP_CHECK (dp_despreader_create (code, sf, sps, 0.0, 0.0, 1e200, 0.005, 0.0,
                                    0.707, 0.5, 1)
              == NULL);
    DP_CHECK (dp_despreader_set_bn_carrier (c, NAN) == DP_ERR_INVALID);
    DP_CHECK (dp_despreader_get_bn_carrier (c) == 0.05);
    /* And its FLL assist, through the predicate Costas and CarrierMpsk use
       (doppler#2112, #2646): negative, NaN and infinite are refused, a
       positive finite one builds. */
    {
      const double bad_fll[] = { -1.0, NAN, INFINITY };
      for (size_t k = 0; k < sizeof bad_fll / sizeof bad_fll[0]; k++)
        DP_CHECK (dp_despreader_create (code, sf, sps, 0.0, 0.0, 0.05, 0.005,
                                        bad_fll[k], 0.707, 0.5, 1)
                  == NULL);
      dp_despreader_state_t *f = dp_despreader_create (
          code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.01, 0.707, 0.5, 1);
      DP_CHECK (f != NULL);
      dp_despreader_destroy (f);
    }
    DP_CHECK (fabs (dp_despreader_get_norm_freq (c) - 0.001)
              < 1e-9); /* seeded */
    DP_CHECK (dp_despreader_get_code_rate (c) == 1.0);
    dp_despreader_state_t v;
    DP_CHECK (dp_despreader_init (&v, code, sf, sps, 0.001, 0.0, 0.05, 0.005,
                                  0.0, 0.707, 0.5, 1)
              == DP_OK);
    DP_CHECK (v.car.lf.kp == c->car.lf.kp);
    DP_CHECK (v.code.sf == sf && v.code.owns_code == 0);
    free (v.flip_hist);
    /* The by-value door refuses as create does, writing nothing: a NaN
       spacing (the Dll's), a NaN carrier bandwidth (the filter's). */
    static const double bad_sp[] = { NAN, 0.5 }, bad_bn[] = { 0.05, NAN };
    for (size_t k = 0; k < 2; k++)
      {
        dp_despreader_state_t w;
        memset (&w, 0x5a, sizeof w);
        const int rc
            = dp_despreader_init (&w, code, sf, sps, 0.001, 0.0, bad_bn[k],
                                  0.005, 0.0, 0.707, bad_sp[k], 1);
        const unsigned char *b         = (const unsigned char *)&w;
        int                  untouched = 1;
        for (size_t i = 0; i < sizeof w; i++)
          untouched &= b[i] == 0x5a;
        DP_CHECK (rc == DP_ERR_INVALID && untouched);
      }
    dp_despreader_destroy (c);
  }

  /* 2. Full receiver — small residual locks, zero BER on the tail */
  {
    const size_t nper = 500;
    uint8_t     *code = malloc (sf);
    make_code (code, sf, 7u);
    float _Complex *rx   = malloc (tsamps * nper * sizeof (*rx));
    int            *data = malloc (nper * sizeof (*data));
    size_t n = make_signal (rx, data, code, sf, sps, nper, 1, 5e-5, 0.0f, 3u);

    dp_despreader_state_t *c = dp_despreader_create (
        code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    float _Complex *sym = malloc (nper * sizeof (*sym));
    size_t          k   = dp_despreader_steps (c, rx, n, sym, nper);
    DP_CHECK (fabs (dp_despreader_get_norm_freq (c) - 5e-5) < 1e-5);
    DP_CHECK (dp_despreader_get_lock_metric (c) > 0.9);
    /* both embedded lock detectors are live in composition: the carrier
     * decision (verify-counted on the Costas metric EMA) and the code
     * decision (the DLL's always-on CFAR detector, fed by the offset
     * noise tap the composition path now accumulates). */
    DP_CHECK (dp_despreader_get_carrier_locked (c) == 1);
    DP_CHECK (dp_despreader_get_code_locked (c) == 1);
    DP_CHECK (c->code.lock_stat > 0.0 && c->code.noise_ema > 0.0);
    int *dec = malloc (k * sizeof (int));
    for (size_t i = 0; i < k; i++)
      dec[i] = (crealf (sym[i]) >= 0.0f) ? 1 : -1;
    DP_CHECK (amb_errors (dec, data, k / 2, k) == 0);
    dp_despreader_destroy (c);
    free (rx);
    free (data);
    free (sym);
    free (dec);
    free (code);
  }

  /* 3. FLL assist — a 0.2 cyc/epoch residual the bare PLL misses */
  {
    const size_t nper = 700;
    double       f0   = 0.2 / (double)tsamps; /* 0.2 cycles per code period */
    uint8_t     *code = malloc (sf);
    make_code (code, sf, 9u);
    float _Complex *rx   = malloc (tsamps * nper * sizeof (*rx));
    int            *data = malloc (nper * sizeof (*data));
    size_t n = make_signal (rx, data, code, sf, sps, nper, 1, f0, 0.0f, 11u);

    dp_despreader_state_t *pll = dp_despreader_create (
        code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    float _Complex *sym = malloc (nper * sizeof (*sym));
    dp_despreader_steps (pll, rx, n, sym, nper);
    DP_CHECK (dp_despreader_get_lock_metric (pll)
              < 0.8); /* bare PLL misses it */
    DP_CHECK (dp_despreader_get_carrier_locked (pll)
              == 0); /* decision agrees */
    dp_despreader_destroy (pll);

    dp_despreader_state_t *fll = dp_despreader_create (
        code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.03, 0.707, 0.5, 1);
    size_t k = dp_despreader_steps (fll, rx, n, sym, nper);
    DP_CHECK (fabs (dp_despreader_get_norm_freq (fll) - f0) < 2e-5);
    DP_CHECK (dp_despreader_get_lock_metric (fll) > 0.9);
    int *dec = malloc (k * sizeof (int));
    for (size_t i = 0; i < k; i++)
      dec[i] = (crealf (sym[i]) >= 0.0f) ? 1 : -1;
    DP_CHECK (amb_errors (dec, data, k / 2, k) == 0);
    dp_despreader_destroy (fll);
    free (rx);
    free (data);
    free (sym);
    free (dec);
    free (code);
  }

  /* 4. Hard bits (periods_per_bit = 1) match the data */
  {
    const size_t nper = 400;
    uint8_t     *code = malloc (sf);
    make_code (code, sf, 13u);
    float _Complex *rx   = malloc (tsamps * nper * sizeof (*rx));
    int            *data = malloc (nper * sizeof (*data));
    size_t n = make_signal (rx, data, code, sf, sps, nper, 1, 4e-5, 0.0f, 17u);

    dp_despreader_state_t *c = dp_despreader_create (
        code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    uint8_t *bits = malloc (nper);
    size_t   k    = dp_despreader_bits (c, rx, n, bits, nper);
    int     *dec  = malloc (k * sizeof (int));
    for (size_t i = 0; i < k; i++)
      dec[i] = bits[i] ? -1 : 1; /* 1 - 2b: bit 1 is -1 (mpsk_core.h) */
    DP_CHECK (amb_errors (dec, data, k / 2, k) == 0);
    dp_despreader_destroy (c);
    free (rx);
    free (data);
    free (bits);
    free (dec);
    free (code);
  }

  /* 5. Bit-sync (periods_per_bit = 20) recovers data bits + detects the
   * boundary */
  {
    const size_t N = 20, nbits = 120, nper = N * nbits;
    uint8_t     *code = malloc (sf);
    make_code (code, sf, 19u);
    float _Complex *rx   = malloc (tsamps * nper * sizeof (*rx));
    int            *data = malloc (nbits * sizeof (*data));
    size_t n = make_signal (rx, data, code, sf, sps, nper, N, 3e-5, 0.0f, 23u);

    dp_despreader_state_t *c = dp_despreader_create (
        code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, N);
    uint8_t *bits = malloc (nbits);
    size_t   k    = dp_despreader_bits (c, rx, n, bits, nbits);
    DP_CHECK (k >= nbits - 3); /* ~one bit per periods_per_bit periods */
    DP_CHECK (dp_despreader_get_bit_phase (c) == 0); /* boundary at epoch 0 */
    int *dec = malloc (k * sizeof (int));
    for (size_t i = 0; i < k; i++)
      dec[i] = bits[i] ? -1 : 1; /* 1 - 2b: bit 1 is -1 (mpsk_core.h) */
    /* tail: after bit-sync settles, recovered bits match the data */
    DP_CHECK (amb_errors (dec, data, k / 3, k) == 0);
    dp_despreader_destroy (c);
    free (rx);
    free (data);
    free (bits);
    free (dec);
    free (code);
  }

  /* 6. Reset reproducibility */
  {
    const size_t nper = 300;
    uint8_t     *code = malloc (sf);
    make_code (code, sf, 21u);
    float _Complex *rx   = malloc (tsamps * nper * sizeof (*rx));
    int            *data = malloc (nper * sizeof (*data));
    size_t n = make_signal (rx, data, code, sf, sps, nper, 1, 5e-5, 0.0f, 5u);

    dp_despreader_state_t *c = dp_despreader_create (
        code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    float _Complex *sym = malloc (nper * sizeof (*sym));
    dp_despreader_steps (c, rx, n, sym, nper);
    double f1 = dp_despreader_get_norm_freq (c),
           l1 = dp_despreader_get_lock_metric (c);
    dp_despreader_reset (c);
    dp_despreader_steps (c, rx, n, sym, nper);
    DP_CHECK (f1 == dp_despreader_get_norm_freq (c));
    DP_CHECK (l1 == dp_despreader_get_lock_metric (c));
    dp_despreader_destroy (c);
    free (rx);
    free (data);
    free (sym);
    free (code);
  }

  /* 7. Bit polarity at a known carrier phase (doppler#2654). */
  {
    const size_t ppbs[] = { 1, 4 }; /* the per-period AND bit-sync paths */
    for (size_t q = 0; q < 2; q++)
      for (int flip = 0; flip < 2; flip++)
        {
          size_t n_bits = 0, errs = 0;
          polarity_run (sf, sps, ppbs[q], flip ? (float)M_PI : 0.0f, &n_bits,
                        &errs);
          DP_CHECK (n_bits >= 60);
          /* phase 0: every bit raw; phase pi: every bit complemented */
          DP_CHECK_MSG (errs == (flip ? n_bits : 0),
                        "bits() at a known phase disagrees with 1 - 2b");
        }
  }

  /* 8. Where a stream is split moves only the last bits of a prompt, by a
     bound derived from the mix: dp_lo_mix_down() puts each sample within one
     step of the phase table, 2 pi / 65536 of its magnitude, of the product
     with the exact phasor, so two splits are within two. The loops are held
     open (zero bandwidths), so every split meets the same NCO phases and the
     bound holds for every prompt, not the first alone. */
  {
    const size_t shapes[][2] = { { 7, 1 }, { 31, 2 }, { 127, 8 } };
    const size_t pieces[]    = { 1, 5, 100, 333, 1500 };
    for (size_t q = 0; q < sizeof shapes / sizeof *shapes; q++)
      {
        const size_t    s_f = shapes[q][0], s_ps = shapes[q][1];
        const size_t    nper = 40, T = s_f * s_ps;
        uint8_t        *code = malloc (s_f);
        float _Complex *rx   = malloc (T * nper * sizeof (*rx));
        int            *data = malloc (nper * sizeof (*data));
        float _Complex *one  = malloc (nper * sizeof (*one));
        float _Complex *cut  = malloc (nper * sizeof (*cut));
        DP_REQUIRE (code && rx && data && one && cut);
        make_code (code, s_f, 13u);
        const size_t n
            = make_signal (rx, data, code, s_f, s_ps, nper, 1, 3e-3, 0.0f, 9u);
        /* Every sample has magnitude 1: two steps, and the rounding of two
           float sums of T terms. */
        const double step  = 2.0 * M_PI / 65536.0;
        const double bound = 2.0 * step + 2.0 * (double)T * 0x1p-24;

        dp_despreader_state_t *a = dp_despreader_create (
            code, s_f, s_ps, 3e-3, 0.0, 0.0, 0.0, 0.0, 0.707, 0.5, 1);
        DP_REQUIRE (a != NULL);
        const size_t na    = dp_despreader_steps (a, rx, n, one, nper);
        size_t       moved = 0;
        DP_CHECK (na >= nper - 1);
        for (size_t p = 0; p < sizeof pieces / sizeof *pieces; p++)
          {
            dp_despreader_state_t *b = dp_despreader_create (
                code, s_f, s_ps, 3e-3, 0.0, 0.0, 0.0, 0.0, 0.707, 0.5, 1);
            DP_REQUIRE (b != NULL);
            size_t nb = 0;
            for (size_t i = 0; i < n; i += pieces[p])
              nb += dp_despreader_steps (b, rx + i,
                                         n - i < pieces[p] ? n - i : pieces[p],
                                         cut + nb, nper - nb);
            DP_CHECK (nb == na);
            double worst = 0.0;
            for (size_t i = 0; i < na && i < nb; i++)
              {
                worst = fmax (worst, (double)cabsf (one[i] - cut[i]));
                moved += memcmp (&one[i], &cut[i], sizeof *one) != 0;
              }
            DP_CHECK_MSG (worst <= bound,
                          "a split moves a prompt past two table steps");
            dp_despreader_destroy (b);
          }
        /* The bits do move, so the bound is not held by an equality. */
        DP_CHECK (moved > 0);

        /* The bound rejects: the same stream mixed eight table steps off. */
        dp_despreader_reset (a);
        a->car.nco.phase += 8u << 16;
        const size_t nc  = dp_despreader_steps (a, rx, n, cut, nper);
        double       off = 0.0;
        for (size_t i = 0; i < na && i < nc; i++)
          off = fmax (off, (double)cabsf (one[i] - cut[i]));
        DP_CHECK_MSG (off > bound, "eight steps of phase pass the bound");
        dp_despreader_destroy (a);
        free (code);
        free (rx);
        free (data);
        free (one);
        free (cut);
      }
  }

  /* 9. A run ends on the sample that closes the code period. The input is 1
     and so is every chip, at zero frequency with the loops held open, so a
     prompt times the period's nominal length IS the number of samples summed
     into it. One call takes runs; the reference is fed one sample a call,
     where a run cannot be too long or too short. */
  {
    const size_t shapes[][2] = { { 7, 1 }, { 31, 2 }, { 1023, 2 } };
    enum
    {
      LEN = 40000
    };
    float _Complex *ones = malloc (LEN * sizeof (*ones));
    float _Complex *sym  = malloc (LEN * sizeof (*sym));
    uint8_t        *flat = calloc (1023, 1);
    DP_REQUIRE (ones && sym && flat);
    for (size_t i = 0; i < LEN; i++)
      ones[i] = 1.0f;
    for (size_t q = 0; q < sizeof shapes / sizeof *shapes; q++)
      {
        const size_t           s_f = shapes[q][0], s_ps = shapes[q][1];
        dp_despreader_state_t *a = dp_despreader_create (
            flat, s_f, s_ps, 0.0, 2.6, 0.0, 0.0, 0.0, 0.707, 0.5, 1);
        dp_despreader_state_t *b = dp_despreader_create (
            flat, s_f, s_ps, 0.0, 2.6, 0.0, 0.0, 0.0, 0.707, 0.5, 1);
        DP_REQUIRE (a && b);
        /* An offset rate, so periods differ in length by a sample. */
        dp_dll_set_rate_aid (&a->code, -2.1e-3);
        dp_dll_set_rate_aid (&b->code, -2.1e-3);
        const size_t na = dp_despreader_steps (a, ones, LEN, sym, LEN);
        size_t       nb = 0, since = 0, wrong = 0, shortest = LEN, longest = 0;
        for (size_t i = 0; i < LEN; i++)
          {
            float _Complex one;
            since++;
            if (!dp_despreader_steps (b, &ones[i], 1, &one, 1))
              continue;
            if (nb < na)
              wrong += (size_t)lround ((double)crealf (sym[nb])
                                       * (double)(s_f * s_ps))
                       != since;
            if (nb > 0) /* the first starts part way in */
              {
                shortest = since < shortest ? since : shortest;
                longest  = since > longest ? since : longest;
              }
            nb++;
            since = 0;
          }
        DP_CHECK (na == nb && na > 10);
        DP_CHECK_MSG (wrong == 0, "a run closed a period on another sample");
        DP_CHECK (longest == shortest + 1); /* the lengths do vary */
        dp_despreader_destroy (a);
        dp_despreader_destroy (b);
      }
    free (ones);
    free (sym);
    free (flat);
  }

  /* 10. The same calls give the same bytes across get_state / set_state, with
     the cut inside a code period, at its close, and longer than one run of
     the mix: prompts and the final blob, loops closed. */
  {
    const size_t nper = 30, T = sf * sps;
    uint8_t     *code = malloc (sf);
    make_code (code, sf, 21u);
    float _Complex *rx   = malloc (T * nper * sizeof (*rx));
    int            *data = malloc (nper * sizeof (*data));
    float _Complex *s1   = malloc (nper * sizeof (*s1));
    float _Complex *s2   = malloc (nper * sizeof (*s2));
    DP_REQUIRE (code && rx && data && s1 && s2);
    const size_t n
        = make_signal (rx, data, code, sf, sps, nper, 1, 5e-5, 0.5f, 5u);
    const size_t cuts[] = { 1, T / 3, 4 * T + 17, 7 * T, 9 * T - 1 };
    for (size_t q = 0; q < sizeof cuts / sizeof *cuts; q++)
      {
        dp_despreader_state_t *r = dp_despreader_create (
            code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
        dp_despreader_state_t *a = dp_despreader_create (
            code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
        dp_despreader_state_t *b = dp_despreader_create (
            code, sf, sps, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
        DP_REQUIRE (r && a && b);
        const size_t   len = dp_despreader_state_bytes (r);
        unsigned char *b1 = malloc (len), *b2 = malloc (len);
        DP_REQUIRE (b1 && b2);
        size_t k1 = dp_despreader_steps (r, rx, cuts[q], s1, nper);
        k1 += dp_despreader_steps (r, rx + cuts[q], n - cuts[q], s1 + k1,
                                   nper - k1);
        size_t k2 = dp_despreader_steps (a, rx, cuts[q], s2, nper);
        dp_despreader_get_state (a, b1);
        DP_CHECK (dp_despreader_set_state (b, b1) == DP_OK);
        k2 += dp_despreader_steps (b, rx + cuts[q], n - cuts[q], s2 + k2,
                                   nper - k2);
        DP_CHECK (k1 == k2 && k1 >= nper - 1);
        DP_CHECK_MSG (memcmp (s1, s2, k1 * sizeof *s1) == 0,
                      "a resumed stream's prompts differ");
        dp_despreader_get_state (r, b1);
        dp_despreader_get_state (b, b2);
        DP_CHECK_MSG (memcmp (b1, b2, len) == 0,
                      "a resumed stream's state differs");
        free (b1);
        free (b2);
        dp_despreader_destroy (r);
        dp_despreader_destroy (a);
        dp_despreader_destroy (b);
      }
    free (code);
    free (rx);
    free (data);
    free (s1);
    free (s2);
  }

  /* serializable state — costas + dll children resume; dll borrows this
   * despreader's own code copy after restore.
   * (Moved above the final _fails check: this block used to sit after it,
   * so its own failures could never fail the test.) */
  {
    uint8_t code[31];
    for (int i = 0; i < 31; i++)
      code[i] = (uint8_t)(i & 1);
    float _Complex rx[256], sym[16];
    for (int i = 0; i < 256; i++)
      rx[i] = (float)(i % 5) - 2.0f + 0.2f * I;
    dp_despreader_state_t *a = dp_despreader_create (
        code, 31, 2, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    dp_despreader_state_t *b = dp_despreader_create (
        code, 31, 2, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    DP_CHECK (a != NULL && b != NULL);
    (void)dp_despreader_steps (a, rx, 256, sym, 16);
    DP_STATE_ROUNDTRIP_TEST (dp_despreader, a, b);
    DP_CHECK (b->epoch_count == a->epoch_count);
    DP_CHECK (b->car.acc == a->car.acc);       /* costas child */
    DP_CHECK (b->code.acc_p == a->code.acc_p); /* dll child */
    DP_CHECK (b->code_copy != NULL && b->code.code == b->code_copy);

    /* A blob from before Costas held its third-order filter is refused,
       and the despreader's own version did not move for it: a composition
       sums its children's sizes, so a child's migration reaches the parent
       as a size (docs/design/state-serialization.md), and the old blob is
       refused by it. The pre-change blob is rebuilt exactly: Costas v3 is
       the v4 struct without `sf`, `order` and its pad, which sit together
       at its end, and every enclosing header is that much smaller. (Its
       telemetry attachment has grown since, #4164: today's is kept here, as
       the refusal is by the size and the size is wrong either way.) */
    {
      const size_t H    = sizeof (dp_state_hdr_t);
      const size_t cut  = offsetof (dp_costas_state_t, sf);
      const size_t gone = sizeof (dp_state_filter_state_t)
                          + 2 * sizeof (int32_t); /* sf, order, pad */
      DP_CHECK (DP_DESPREADER_STATE_VERSION == 7u
                && DP_COSTAS_STATE_VERSION == 7u);
      const size_t   n   = dp_despreader_state_bytes (a);
      unsigned char *now = malloc (n), *old = malloc (n - gone);
      DP_REQUIRE (now != NULL && old != NULL);
      dp_despreader_get_state (a, now);
      /* [despreader hdr][costas hdr][costas struct][dll child][rest] */
      const size_t costas = H + H; /* the costas payload starts here */
      memcpy (old, now, costas + cut);
      memcpy (old + costas + cut, now + costas + cut + gone,
              n - (costas + cut + gone));
      dp_state_hdr_t h;
      memcpy (&h, old, sizeof h); /* the despreader's header */
      h.bytes -= (uint32_t)gone;
      memcpy (old, &h, sizeof h);
      memcpy (&h, old + H, sizeof h); /* the costas child's header */
      DP_CHECK (h.magic == DP_COSTAS_STATE_MAGIC
                && h.version == DP_COSTAS_STATE_VERSION);
      h.version = 3u;
      h.bytes -= (uint32_t)gone;
      memcpy (old + H, &h, sizeof h);
      unsigned char *pre = malloc (n), *pos = malloc (n);
      DP_REQUIRE (pre != NULL && pos != NULL);
      dp_despreader_get_state (b, pre);
      DP_CHECK_MSG (dp_despreader_set_state (b, old) == DP_ERR_INVALID,
                    "a despreader blob from before Costas v4 is refused");
      dp_despreader_get_state (b, pos);
      DP_CHECK (memcmp (pre, pos, n) == 0); /* and nothing changed */
      /* The size alone refuses it: the same blob with the costas child's
         version left current is refused too, so "larger, same version" is
         held by the parent's size and not only by the child's version. */
      h.version = DP_COSTAS_STATE_VERSION;
      memcpy (old + H, &h, sizeof h);
      DP_CHECK_MSG (dp_despreader_set_state (b, old) == DP_ERR_INVALID,
                    "a despreader blob one Costas v3 smaller is refused by "
                    "its size");
      free (now);
      free (old);
      free (pre);
      free (pos);
    }
    dp_despreader_destroy (a);
    dp_despreader_destroy (b);
  }

  /* telemetry attach — a pure forward to both embedded loops: seven
   * records per code period from steps(), the guarded flush from bits();
   * detach and partial-failure unwind cascade through both children. */
  {
    uint8_t code[31];
    for (int i = 0; i < 31; i++)
      code[i] = (uint8_t)(i & 1);
    enum
    {
      EP  = 62,
      NEP = 20,
      L   = EP * NEP
    };
    float _Complex rx[L], sym[64];
    dp_tlm_rec_t recs[512];
    for (int i = 0; i < L; i++)
      rx[i] = (code[(size_t)(i / 2) % 31] & 1u) ? -1.0f : 1.0f;
    dp_tlm_t              *tlm = dp_tlm_create (4096);
    dp_despreader_state_t *ch  = dp_despreader_create (
        code, 31, 2, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
    DP_CHECK (tlm != NULL && ch != NULL);
    DP_CHECK (dp_despreader_set_telemetry (ch, tlm, "ch0", 1) == DP_OK);
    dp_tlm_every_event (tlm);
    DP_CHECK (dp_tlm_probe_id (tlm, "ch0.car.lock") == ch->car.tlm.id_lock);
    DP_CHECK (dp_tlm_probe_id (tlm, "ch0.code.e") == ch->code.tlm.id_e);
    DP_CHECK (ch->tlm_ctx == tlm && ch->car.tlm.ctx == tlm
              && ch->code.tlm.ctx == tlm);

    size_t k     = dp_despreader_steps (ch, rx, L, sym, 64);
    size_t n_rec = dp_tlm_read (tlm, 512, recs, 512);
    DP_CHECK (k > 0 && n_rec == 16 * k); /* both loops flush per period */

    /* bits() flushes telemetry too (the guarded in-loop path). */
    uint8_t bit_out[64];
    (void)dp_despreader_bits (ch, rx, L, bit_out, 64);
    DP_CHECK (dp_tlm_read (tlm, 512, recs, 512) > 0);

    /* Detach cascades to both children. */
    DP_CHECK (dp_despreader_set_telemetry (ch, NULL, "ch0", 1) == DP_OK);
    DP_CHECK (ch->tlm_ctx == NULL && ch->car.tlm.ctx == NULL
              && ch->code.tlm.ctx == NULL);
    (void)dp_despreader_steps (ch, rx, L, sym, 64);
    DP_CHECK (dp_tlm_read (tlm, 512, recs, 512) == 0);

    /* Whole or nothing: leave exactly five free slots -- room for the
     * carrier's probes but not the code loop's as well. The dry run on a
     * scratch registry (dp_tlm_has_room_for) refuses before either
     * registers, so the table is left as it was and both loops detached.
     * It used to attach the carrier, fail on the code loop and unwind,
     * leaving the carrier's names behind as dead slots. */
    char pname[DP_TLM_NAME_MAX];
    for (size_t i = 0;
         dp_tlm_probe_count (tlm) < (size_t)(DP_TLM_MAX_PROBES - 5); i++)
      {
        (void)snprintf (pname, sizeof (pname), "fill%zu", i);
        (void)dp_tlm_probe (tlm, pname, 1);
      }
    DP_CHECK (dp_despreader_set_telemetry (ch, tlm, "nope", 1)
              == DP_ERR_INVALID);
    /* Nothing of either loop registered: the free slots are still free. */
    DP_CHECK (dp_tlm_probe_id (tlm, "nope.car.nco") < 0);
    DP_CHECK (dp_tlm_probe_id (tlm, "nope.code.e") < 0);
    DP_CHECK (dp_tlm_probe_count (tlm) == (size_t)(DP_TLM_MAX_PROBES - 5));
    DP_CHECK (ch->tlm_ctx == NULL && ch->car.tlm.ctx == NULL
              && ch->code.tlm.ctx == NULL);
    dp_despreader_destroy (ch);
    dp_tlm_destroy (tlm);
  }

  /* Both loops' records are on the sample that closed their code period. */
  {
    enum
    {
      L = 9000 /* 145 periods */
    };
    uint8_t code[31];
    for (int i = 0; i < 31; i++)
      code[i] = (uint8_t)((0x2C6F1D35u >> i) & 1u);
    float _Complex *x = malloc (L * sizeof *x);
    DP_REQUIRE (x != NULL);
    dp_awgn_state_t *g = dp_awgn_create (5u, 0.3f);
    DP_REQUIRE (g != NULL && dp_awgn_generate (g, L, x, L) == L);
    dp_awgn_destroy (g);
    for (int i = 0; i < L; i++)
      x[i] += code[(i / 2) % 31] ? -1.0f : 1.0f;
    for (int bits = 0; bits < 2; bits++)
      {
        dp_despreader_state_t *ch = dp_despreader_create (
            code, 31, 2, 1e-4, 3.25, 0.05, 0.005, 0.0, 0.707, 0.5, 1);
        DP_REQUIRE (ch != NULL);
        dp_tlm_place_ops_t ops = dp_despreader_place;
        ops.tol = 1e-3f; /* where a stream is cut moves the last bits of the
                             carrier's mix (dp_lo_mix_down()) */
        if (bits)
          ops.steps = place_bits;
        const char *why = dp_tlm_place_broken (&ops, ch, x, L);
        DP_CHECK_MSG (why == NULL, why ? why : "");
        dp_despreader_destroy (ch);
      }
    free (x);
  }

  DP_TEST_END ("test_despreader_core");
}

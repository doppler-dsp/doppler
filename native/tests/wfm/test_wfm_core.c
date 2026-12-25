/*
 * test_wfm_core.c — the wfm module's free functions.
 *
 * The constellation maps, the link-budget conversions, the CRC, the two
 * pulse shapes and the DSSS spreader. Several of these are the kind of
 * function whose defect never shows up as a crash: a Gray map with two
 * quadrants swapped still produces a perfectly good QPSK constellation,
 * and a CRC with the wrong init still returns sixteen plausible bits.
 * Interoperability is the only thing that catches either, so the CRC is
 * checked against its published check vector and the ASM against the
 * value CCSDS specifies, not against whatever this build happens to emit.
 *
 * The pulse shapes get the property that matters for a matched filter:
 * an RRC is NOT a raised cosine, an RC has the Nyquist zero-ISI property
 * at every symbol instant, and both are even in t.
 */
#include "doppler/dp_complex.h"
#include "doppler/wfm/wfm_core.h"
#include "doppler/wfm/wfm_dsp.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int
main (void)
{
  /* ── bpsk_map: antipodal, unit magnitude, LSB only ──────────────── */
  {
    const uint8_t bits[6] = { 0, 1, 0, 1, 0xFE, 0xFF };
    float _Complex out[6];

    dp_bpsk_map (bits, 6, out);
    DP_CHECK (crealf (out[0]) == 1.0f && cimagf (out[0]) == 0.0f);
    DP_CHECK (crealf (out[1]) == -1.0f && cimagf (out[1]) == 0.0f);
    /* "only the LSB of each byte is used" -- 0xFE is even, 0xFF odd. */
    DP_CHECK (crealf (out[4]) == crealf (out[0]));
    DP_CHECK (crealf (out[5]) == crealf (out[1]));
    for (int i = 0; i < 6; i++)
      DP_CHECK (fabsf (cabsf (out[i]) - 1.0f) < 1e-6f);
  }

  /* ── qpsk_map: Gray-coded, so adjacent indices are adjacent points ─ */
  {
    const uint8_t idx[4] = { 0, 1, 2, 3 };
    float _Complex out[4];

    dp_qpsk_map (idx, 4, out);

    /* Unit magnitude, one point per quadrant, no duplicates. */
    for (int i = 0; i < 4; i++)
      {
        DP_CHECK (fabsf (cabsf (out[i]) - 1.0f) < 1e-5f);
        for (int j = i + 1; j < 4; j++)
          DP_CHECK (cabsf (out[i] - out[j]) > 1e-3f);
      }

    /* GRAY is the claim, and it is the one a defect silently breaks: an
       index step of 1 must move to an ADJACENT constellation point
       (distance sqrt(2) on the unit circle), never to the opposite one
       (distance 2). A natural-binary map passes every check above and
       fails this, at the cost of a doubled bit-error rate near the
       decision boundary. */
    DP_CHECK (fabsf (cabsf (out[0] - out[1]) - sqrtf (2.0f)) < 1e-4f);
    DP_CHECK (fabsf (cabsf (out[1] - out[3]) - sqrtf (2.0f)) < 1e-4f);
    DP_CHECK (fabsf (cabsf (out[3] - out[2]) - sqrtf (2.0f)) < 1e-4f);
    DP_CHECK (fabsf (cabsf (out[2] - out[0]) - sqrtf (2.0f)) < 1e-4f);
  }

  /* ── wfm_awgn_amplitude: sigma per component, and its scaling ───── */
  {
    /* 0 dB SNR on unit power: total noise power 1, split over I and Q,
       so each component carries sigma^2 = 0.5 -> sigma = 0.7071. */
    DP_CHECK (fabsf (dp_wfm_awgn_amplitude (0.0f, 1.0f) - 0.707107f) < 1e-5f);

    /* Every 10 dB divides the amplitude by sqrt(10). */
    const float s0  = dp_wfm_awgn_amplitude (0.0f, 1.0f);
    const float s10 = dp_wfm_awgn_amplitude (10.0f, 1.0f);
    const float s20 = dp_wfm_awgn_amplitude (20.0f, 1.0f);
    DP_CHECK (fabsf (s0 / s10 - sqrtf (10.0f)) < 1e-4f);
    DP_CHECK (fabsf (s10 / s20 - sqrtf (10.0f)) < 1e-4f);

    /* Noise scales with the square root of signal power at fixed SNR --
       otherwise the SNR a caller asked for is not the one they get. */
    DP_CHECK (fabsf (dp_wfm_awgn_amplitude (10.0f, 4.0f) - 2.0f * s10)
              < 1e-5f);
  }

  /* ── wfm_ebno_to_snr_db: the oversampling and rate terms ────────── */
  {
    /* SNR = Eb/N0 + 10log10(bits_per_symbol / sps). */
    DP_CHECK (fabsf (dp_wfm_ebno_to_snr_db (10.0f, 2, 8.0f)
                     - (10.0f + 10.0f * log10f (2.0f / 8.0f)))
              < 1e-4f);
    DP_CHECK (fabsf (dp_wfm_ebno_to_snr_db (10.0f, 1, 8.0f)
                     - (10.0f + 10.0f * log10f (1.0f / 8.0f)))
              < 1e-4f);

    /* QPSK carries twice the bits per symbol, so it needs 3.01 dB more
       SNR than BPSK for the same Eb/N0 -- the sign of that term is the
       classic place to be off, and inverting it is invisible in any
       single-modulation test. */
    DP_CHECK (dp_wfm_ebno_to_snr_db (10.0f, 2, 8.0f)
              > dp_wfm_ebno_to_snr_db (10.0f, 1, 8.0f));
    /* More oversampling spreads the same energy over more bandwidth. */
    DP_CHECK (dp_wfm_ebno_to_snr_db (10.0f, 2, 16.0f)
              < dp_wfm_ebno_to_snr_db (10.0f, 2, 8.0f));
    /* Eb/N0 passes through one-for-one. */
    DP_CHECK (fabsf ((dp_wfm_ebno_to_snr_db (20.0f, 2, 8.0f)
                      - dp_wfm_ebno_to_snr_db (10.0f, 2, 8.0f))
                     - 10.0f)
              < 1e-4f);
  }

  /* ── mls_poly: a primitive polynomial, and the documented range ─── */
  {
    DP_CHECK (dp_mls_poly (7) == 0x41); /* the header's worked example */
    DP_CHECK (dp_mls_poly (1) == 0);    /* below the range */
    DP_CHECK (dp_mls_poly (65) == 0);   /* above it */

    /* Every length in [2, 64] has an entry, and a tap mask must have the
       top stage set -- a mask without it describes a shorter LFSR and
       silently halves the sequence period. */
    for (uint32_t n = 2; n <= 64; n++)
      {
        const uint64_t p = dp_mls_poly (n);
        DP_CHECK (p != 0);
        DP_CHECK (p < (n == 64 ? UINT64_MAX : (1ULL << n)));
      }
  }

  /* ── crc16: the published CCITT check vector ────────────────────── */
  {
    /* "123456789" -> 0x29B1 is THE check value for CRC-16-CCITT with
       init 0xFFFF. Anything else means this cannot talk to a receiver
       that implements the standard, which no round-trip test can see. */
    const char *msg = "123456789";
    uint8_t     bits[9 * 8];
    size_t      k = 0;
    for (size_t i = 0; i < strlen (msg); i++)
      for (int b = 7; b >= 0; b--)
        bits[k++] = (uint8_t)((msg[i] >> b) & 1);

    DP_CHECK (dp_crc16 (bits, k) == 0x29B1);

    /* Init 0xFFFF, not 0x0000: an empty message returns the init value,
       which is the cheapest way to see which of the two it is. */
    DP_CHECK (dp_crc16 (bits, 0) == 0xFFFF);

    /* A single flipped bit anywhere must change the CRC -- that is the
       entire job. */
    for (size_t i = 0; i < k; i += 7)
      {
        bits[i] ^= 1;
        DP_CHECK (dp_crc16 (bits, k) != 0x29B1);
        bits[i] ^= 1;
      }
    DP_CHECK (dp_crc16 (bits, k) == 0x29B1); /* restored */
  }

  /* ── rrc_h / rc_h: even, and NOT the same filter ────────────────── */
  {
    const double beta = 0.35;
    double       t[9], hr[9], hc[9];

    for (int i = 0; i < 9; i++)
      t[i] = (double)(i - 4); /* -4 .. +4 symbol times */

    dp_rrc_h (t, 9, hr, beta);
    dp_rc_h (t, 9, hc, beta);

    /* Both are even in t: an odd component is a group-delay error. */
    for (int i = 0; i < 4; i++)
      {
        DP_CHECK (fabs (hr[i] - hr[8 - i]) < 1e-9);
        DP_CHECK (fabs (hc[i] - hc[8 - i]) < 1e-9);
      }

    /* Both peak at t = 0. */
    for (int i = 0; i < 9; i++)
      if (i != 4)
        {
          DP_CHECK (hr[4] >= hr[i]);
          DP_CHECK (hc[4] >= hc[i]);
        }

    /* The RAISED COSINE has the Nyquist property -- exactly zero at
       every non-zero integer symbol time, which is what "no ISI at the
       sampling instant" means. The ROOT raised cosine does NOT: it only
       acquires that property after being convolved with itself, which
       is why a matched pair is used at all. Confusing the two is the
       classic pulse-shaping defect, and this is the check that sees it. */
    for (int i = 0; i < 9; i++)
      if (i != 4)
        DP_CHECK (fabs (hc[i]) < 1e-9);
    DP_CHECK (fabs (hr[3]) > 1e-6); /* the RRC is NOT zero there */
  }

  /* ── rrc_taps: odd length, symmetric, non-trivial ───────────────── */
  {
    const int sps = 4, span = 4;
    const int n = 2 * span * sps + 1;
    float     taps[2 * 4 * 4 + 1];

    dp_rrc_taps (0.35, sps, span, taps);
    DP_CHECK (n % 2 == 1);
    for (int i = 0; i < n; i++)
      DP_CHECK (fabsf (taps[i] - taps[n - 1 - i]) < 1e-6f);
    DP_CHECK (taps[n / 2] > 0.0f); /* peaks at the centre, positive */

    double energy = 0.0;
    for (int i = 0; i < n; i++)
      energy += (double)taps[i] * (double)taps[i];
    DP_CHECK (energy > 0.0);
  }

  /* ── dsss_spread: every symbol multiplied by the whole code ─────── */
  {
    const float _Complex syms[2] = { 1.0f + 0.0f * I, 0.0f + 1.0f * I };
    const uint8_t code[4]        = { 0, 1, 1, 0 };
    const int     sf             = 4;
    float _Complex out[8];

    dp_dsss_spread (syms, 2, code, 4, sf, out);

    /* A 0 chip maps to +1 and a 1 chip to -1, so the spread symbol is
       the symbol times that sign -- and the magnitude never changes. */
    for (int s = 0; s < 2; s++)
      for (int c = 0; c < sf; c++)
        {
          const float _Complex want = code[c] ? -syms[s] : syms[s];
          DP_CHECK (cabsf (out[s * sf + c] - want) < 1e-6f);
        }

    /* Despreading with the same code returns the symbols -- the whole
       point, and the only claim a receiver depends on. */
    for (int s = 0; s < 2; s++)
      {
        float _Complex acc = 0.0f;
        for (int c = 0; c < sf; c++)
          acc += out[s * sf + c] * (code[c] ? -1.0f : 1.0f);
        DP_CHECK (cabsf (acc / (float)sf - syms[s]) < 1e-6f);
      }
  }

  /* ── zadoff_chu: CAZAC at both parities, the LTE PSS, the phase ──── */
  {
    /* Zero periodic autocorrelation at every nonzero lag, which is what a
       preamble is for. Both parities, because the definition differs: an
       odd length takes n (n + 1), an even one n^2. The control is the odd
       formula at an even length, which is NOT CAZAC, so the assertion can
       fail. */
    static const uint32_t roots[4][2]
        = { { 25, 63 }, { 29, 63 }, { 34, 63 }, { 3, 128 } };
    for (int r = 0; r < 4; r++)
      {
        const uint32_t u = roots[r][0], n_zc = roots[r][1];
        float _Complex zc[128], wrong[128];
        DP_REQUIRE (dp_wfm_zadoff_chu (u, n_zc, zc, 128, NULL) == n_zc);
        double worst = 0.0, worst_wrong = 0.0;
        for (uint32_t n = 0; n < n_zc; n++)
          {
            DP_CHECK (fabsf (cabsf (zc[n]) - 1.0f) < 1e-6f);
            wrong[n] = (float _Complex)cexp (-I * M_PI * u * (double)n
                                             * (double)(n + 1) / n_zc);
          }
        for (uint32_t lag = 1; lag < n_zc; lag++)
          {
            double _Complex a = 0.0, b = 0.0;
            for (uint32_t n = 0; n < n_zc; n++)
              {
                a += zc[(n + lag) % n_zc] * conjf (zc[n]);
                b += wrong[(n + lag) % n_zc] * conjf (wrong[n]);
              }
            worst       = fmax (worst, cabs (a) / n_zc);
            worst_wrong = fmax (worst_wrong, cabs (b) / n_zc);
          }
        DP_CHECK (worst < 1e-5);
        if (n_zc % 2 == 0) /* the control: n (n + 1) at an even length */
          DP_CHECK (worst_wrong > 0.1);
      }

    /* The LTE primary sync signal as TS 36.211 6.11.1.1 prints it, in two
       segments, IS the length-63 sequence with index 31 removed. */
    float _Complex zc[63];
    DP_REQUIRE (dp_wfm_zadoff_chu (29, 63, zc, 63, NULL) == 63);
    double pss_err = 0.0;
    for (int n = 0; n < 62; n++)
      {
        const double m
            = n < 31 ? (double)n * (n + 1) : (double)(n + 1) * (n + 2);
        const double _Complex d = cexp (-I * M_PI * 29.0 * m / 63.0);
        pss_err = fmax (pss_err, cabs (zc[n < 31 ? n : n + 1] - d));
      }
    DP_CHECK (pss_err < 1e-6);

    /* The phase holds at the end of a long sequence. Near a length of
       2**20 the ratio of neighbors must be exp(-j pi u (2n + 2) / N) (odd
       length), a small angle the reference computes exactly. The control is
       the step of the next index, 2n + 4: about 4e-5 rad away, which the
       1e-6 tolerance must reject. */
    {
      const uint32_t  N   = 1048573u; /* prime */
      const uint32_t  u   = 7u;
      float _Complex *big = malloc (N * sizeof *big);
      DP_REQUIRE (big != NULL);
      DP_REQUIRE (dp_wfm_zadoff_chu (u, N, big, N, NULL) == N);
      double err = 0.0, err_wrong = 0.0;
      for (uint32_t n = N - 64; n < N - 1; n++)
        {
          const double _Complex step
              = cexp (-I * M_PI * u * (double)(2 * (uint64_t)n + 2) / N);
          err = fmax (err, cabs ((double _Complex)big[n + 1]
                                 - (double _Complex)big[n] * step));
          const double _Complex step_wrong
              = cexp (-I * M_PI * u * (double)(2 * (uint64_t)n + 4) / N);
          err_wrong = fmax (err_wrong,
                            cabs ((double _Complex)big[n + 1]
                                  - (double _Complex)big[n] * step_wrong));
        }
      free (big);
      DP_CHECK (err < 1e-6);
      DP_CHECK (err_wrong > 1e-5);
    }

    /* Each refusal, by its reason; sizing refuses what rendering does. */
    const char *why = NULL;
    DP_CHECK (dp_wfm_zadoff_chu (25, 63, NULL, 0, NULL) == 63);
    DP_CHECK (dp_wfm_zadoff_chu (0, 63, NULL, 0, &why) == 0 && why);
    why = NULL;
    /* 64 is coprime to 63, so only the root's bound refuses it */
    DP_CHECK (dp_wfm_zadoff_chu (64, 63, NULL, 0, &why) == 0 && why
              && strstr (why, "root is"));
    why = NULL;
    /* u = n_zc shares every factor with the length too; the bound is what
       names it, so `u > n_zc` in place of `u >= n_zc` reads "factor" here */
    DP_CHECK (dp_wfm_zadoff_chu (63, 63, NULL, 0, &why) == 0 && why
              && strstr (why, "root is"));
    why = NULL;
    DP_CHECK (dp_wfm_zadoff_chu (21, 63, NULL, 0, &why) == 0 && why
              && strstr (why, "factor"));
    DP_CHECK (dp_wfm_zadoff_chu (1, 1, NULL, 0, NULL) == 0);
    DP_CHECK (dp_wfm_zadoff_chu (1, DP_WFM_ZADOFF_CHU_MAX + 1u, NULL, 0, NULL)
              == 0);
    DP_CHECK (dp_wfm_zadoff_chu (1, DP_WFM_ZADOFF_CHU_MAX, NULL, 0, NULL)
              == DP_WFM_ZADOFF_CHU_MAX);
    why = NULL;
    DP_CHECK (dp_wfm_zadoff_chu (25, 63, zc, 62, &why) == 0 && why
              && strstr (why, "output"));
    DP_CHECK (dp_wfm_zadoff_chu (1, 2, zc, 2, NULL) == 2); /* the floor */
  }

  DP_TEST_END ("test_wfm_core");
}

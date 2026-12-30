/*
 * test_ccsds_415.c -- the 415.1-B-1 point's arithmetic is the same bits on
 * every compiler (doppler/ccsds/ccsds_415.h).
 */
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/gold/gold_core.h"
#include "dp_test.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static int
same_bits (double a, double b)
{
  return memcmp (&a, &b, sizeof a) == 0;
}

/* The chip rate is fc * 31 / (221 * 96) to the bit, at a carrier the
   compiler cannot fold. Rejects the arithmetic under fast math: written
   fc * 31 * (1 / 21216), the 2.8 GHz rate is one ulp off
   (0x1.f36b9f153c9f2p+21 against 0x1.f36b9f153c9f1p+21). */
static int
test_the_chip_rate_is_the_tables_formula (void)
{
  /* volatile: read at run time, as a program reads its carrier */
  static volatile double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  /* fc * 31 / 21216 as IEEE-754 doubles give it (Python's, unfused) */
  static const double want[2] = { 3214555.052790347, 4091251.8853695323 };
  for (size_t i = 0; i < 2; i++)
    {
      const double got = dp_ccsds_415_chip_rate (fcs[i]);
      if (!same_bits (got, want[i]))
        DP_TEST_ERR ("chip rate at %g: %a, want %a", fcs[i], got, want[i]);
      DP_CHECK (same_bits (got, want[i]));
    }
  DP_CHECK (
      fabs (dp_ccsds_415_cn0 (4.0, DP_CCSDS_415_SYM_TEST) - 38.771212547196626)
      < 1e-12);
  return 0;
}

/* The scene's numbers are bit for bit the IEEE values of their definitions,
   the bits the header promises every compiler gives (both twins now read
   the helper itself: the C 415 demo directly, the Python one through
   doppler.ccsds.ccsds415_scene). Rejects the fast-math arithmetic: under
   Clang's -ffast-math, start_ppm at 2.2 GHz is -0.0062500000000000003, not
   -0.0062499999999999995. */
static int
test_the_scene_is_its_ieee_values (void)
{
  static volatile double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double    lit[2][4] = {
    { 3214555.052790347, 1.7109677419354838, -0.0062499999999999995, 0.005 },
    { 4091251.8853695323, 1.344331797235023, -0.004910714285714286,
      0.003928571428571429 },
  };
  for (size_t i = 0; i < 2; i++)
    {
      const dp_ccsds_415_scene_t s
          = dp_ccsds_415_scene (fcs[i], 2.0, -13.75, DP_CCSDS_415_FS);
      const double got[4]
          = { s.chip_rate, s.ratio, s.start_ppm, s.rate_ppm_s };
      static const char *const name[4]
          = { "chip_rate", "ratio", "start_ppm", "rate_ppm_s" };
      for (size_t k = 0; k < 4; k++)
        {
          if (!same_bits (got[k], lit[i][k]))
            DP_TEST_ERR ("%s at %g: %a, expected %a", name[k], fcs[i], got[k],
                         lit[i][k]);
          DP_CHECK (same_bits (got[k], lit[i][k]));
        }
      /* The ratio alone follows the capture rate. */
      const dp_ccsds_415_scene_t t
          = dp_ccsds_415_scene (fcs[i], 2.0, -13.75, 12e6);
      DP_CHECK (same_bits (t.ratio, 12e6 / (2.0 * lit[i][0])));
      DP_CHECK (same_bits (t.chip_rate, s.chip_rate)
                && same_bits (t.start_ppm, s.start_ppm)
                && same_bits (t.rate_ppm_s, s.rate_ppm_s));
    }
  return 0;
}

/* Every field of the point's record is its own number, at both carriers.
   The constants are typed here once more, so one that drifts in the header
   fails; and a field filled from its neighbour fails, code_len (1,023) and
   frame_sym (1,000) swapped among them. The computed ones equal what the
   receiver's table and the scene hold at the same carrier. */
static int
test_the_point_holds_each_number_in_its_own_field (void)
{
  static volatile double fcs[2]   = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double    chip[2]  = { 3214555.052790347, 4091251.8853695323 };
  static const double    rates[2] = { DP_CCSDS_415_FS, 12e6 };
  for (size_t i = 0; i < 2; i++)
    for (size_t r = 0; r < 2; r++)
      {
        const dp_ccsds_415_point_t p
            = dp_ccsds_415_point (fcs[i], rates[r], DP_CCSDS_415_SYM_TEST);
        const struct
        {
          const char *name;
          double      got, want;
        } f[] = {
          { "carrier_freq_hz", p.carrier_freq_hz, i ? 2.8e9 : 2.2e9 },
          { "sample_rate", p.sample_rate, r ? 12e6 : 11e6 },
          { "chip_rate", p.chip_rate, chip[i] },
          { "samples_per_chip", p.samples_per_chip,
            (r ? 12e6 : 11e6) / chip[i] },
          { "symbol_rate", p.symbol_rate, 3000.0 },
          { "doppler_uncertainty", p.doppler_uncertainty, 1500.0 },
          { "doppler_rate", p.doppler_rate, 11.0 },
          { "floor_esn0_db", p.floor_esn0_db, 4.0 },
          { "cn0_dbhz", p.cn0_dbhz, 38.771212547196626 },
          { "code_only_s", p.code_only_s, 275.0 / 3000.0 },
          { "code_len", (double)p.code_len, 1023.0 },
          { "frame_sym", (double)p.frame_sym, 1000.0 },
          { "code_only_sym", (double)p.code_only_sym, 275.0 },
          { "carrier_lo_hz", p.carrier_lo_hz, 2.2e9 },
          { "carrier_hi_hz", p.carrier_hi_hz, 2.8e9 },
        };
        for (size_t k = 0; k < sizeof f / sizeof f[0]; k++)
          DP_CHECK_MSG (fabs (f[k].got - f[k].want) <= 1e-12 * f[k].want,
                        f[k].name);

        dp_ccsds_415_rx_t a;
        const char       *why = NULL;
        const int         built
            = dp_ccsds_415_rx (&a, p.code_len, fcs[i], 0.0, true, rates[r],
                               true, DP_CCSDS_415_SYM_TEST, &why);
        DP_CHECK_MSG (built == 0, why ? why : "the receiver's table builds");
        if (built != 0)
          continue; /* a refusal leaves the table unfilled */
        DP_CHECK (same_bits (p.chip_rate, a.chip_rate));
        DP_CHECK (same_bits (
            p.chip_rate,
            dp_ccsds_415_scene (fcs[i], 2.0, 0.0, rates[r]).chip_rate));
        DP_CHECK (p.sample_rate == a.sample_rate
                  && p.symbol_rate == a.symbol_rate
                  && p.doppler_uncertainty == a.doppler_uncertainty
                  && p.doppler_rate == a.doppler_rate
                  && p.carrier_freq_hz == a.carrier_freq_hz);
        DP_CHECK (fabs (p.cn0_dbhz - a.cn0_dbhz) < 1e-12);
      }
  return 0;
}

/* The record refuses no carrier: outside the band it is the same arithmetic,
   and it says the band beside it. */
static int
test_the_point_outside_the_band (void)
{
  static volatile double     fc = 2.0e9;
  const dp_ccsds_415_point_t p
      = dp_ccsds_415_point (fc, DP_CCSDS_415_FS, DP_CCSDS_415_SYM_TEST);
  DP_CHECK (p.carrier_freq_hz == 2.0e9 && p.carrier_freq_hz < p.carrier_lo_hz);
  DP_CHECK (fabs (p.chip_rate - 2.0e9 * 31.0 / 21216.0) <= 1e-6);
  return 0;
}

/* Another symbol rate moves what depends on it and nothing else, and moves
   the lowest carrier: 2.0 GHz holds a code period in a symbol at 2,000 symbols
   a second and does not at 3,000. */
static int
test_the_point_follows_the_symbol_rate (void)
{
  const double               fc = 2.0e9, fs = DP_CCSDS_415_FS;
  const dp_ccsds_415_point_t p = dp_ccsds_415_point (fc, fs, 2000.0);
  const dp_ccsds_415_point_t q
      = dp_ccsds_415_point (fc, fs, DP_CCSDS_415_SYM_TEST);
  DP_CHECK (p.symbol_rate == 2000.0 && q.symbol_rate == 3000.0);
  DP_CHECK (fabs (q.cn0_dbhz - p.cn0_dbhz - 10.0 * log10 (1.5)) < 1e-12);
  DP_CHECK (fabs (p.code_only_s - 0.1375) < 1e-15); /* 275 symbols */
  DP_CHECK (fabs (q.code_only_s - 275.0 / 3000.0) < 1e-15);
  DP_CHECK (same_bits (p.chip_rate, q.chip_rate));

  dp_ccsds_415_rx_t a;
  const char       *why = NULL;
  DP_CHECK (dp_ccsds_415_rx (&a, DP_CCSDS_415_SF, fc, 0.0, true, fs, true,
                             2000.0, &why)
            == 0);
  DP_CHECK (a.symbol_rate == 2000.0 && same_bits (a.cn0_dbhz, p.cn0_dbhz));
  DP_CHECK (dp_ccsds_415_rx (&a, DP_CCSDS_415_SF, fc, 0.0, true, fs, true,
                             3000.0, &why)
                != 0
            && why && strstr (why, "below DP_CCSDS_415_RX_FC_MIN"));
  static const double bad[] = { 0.0, -1.0, INFINITY, NAN };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
      why = NULL;
      DP_CHECK (dp_ccsds_415_rx (&a, DP_CCSDS_415_SF, 2.2e9, 0.0, true, fs,
                                 true, bad[i], &why)
                    != 0
                && why && strstr (why, "symbol_rate must be finite"));
    }
  return 0;
}

/* The code's names give code number 365 chip for chip. The numbers are typed
   here once more: a name that drifts, or two that swap, fails. */
static int
test_the_names_give_the_test_code (void)
{
  uint8_t          got[DP_CCSDS_415_SF], want[1023];
  dp_gold_state_t *g = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  dp_gold_state_t *w = dp_gold_create (934, 350, 567, 73, 10);
  DP_REQUIRE (g && w);
  DP_CHECK (dp_gold_generate (g, sizeof got, got, sizeof got) == 1023);
  DP_CHECK (dp_gold_generate (w, sizeof want, want, sizeof want) == 1023);
  DP_CHECK (memcmp (got, want, sizeof want) == 0);
  dp_gold_destroy (g);
  dp_gold_destroy (w);
  return 0;
}

int
main (void)
{
  DP_CHECK (test_the_names_give_the_test_code () == 0);
  DP_CHECK (test_the_chip_rate_is_the_tables_formula () == 0);
  DP_CHECK (test_the_scene_is_its_ieee_values () == 0);
  DP_CHECK (test_the_point_holds_each_number_in_its_own_field () == 0);
  DP_CHECK (test_the_point_outside_the_band () == 0);
  DP_CHECK (test_the_point_follows_the_symbol_rate () == 0);
  DP_TEST_END ("test_ccsds_415");
}

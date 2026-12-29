/*
 * test_ccsds_tc.c — the tables of CCSDS 231.0-B-4 against what the standard
 * prints, and what its tail sequence does to its code.
 */
#include "dp_rng_test.h"
#include "dp_test.h"

#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/dp_crc16.h"
#include "doppler/pn/pn_core.h"

#include <string.h>

static void
unpack (uint64_t v, unsigned n, uint8_t *out)
{
  for (unsigned i = 0; i < n; i++)
    out[i] = (uint8_t)((v >> (n - 1u - i)) & 1u);
}

/* 6.2 prints the first 40 bits. PN covers the rest of the period with a
   register of another form. */
static int
test_the_randomizer_is_the_printed_one (void)
{
  uint8_t want[40], got[255] = { 0 }, pn[255];
  unpack (UINT64_C (0xFF399E5A68), 40u, want);
  DP_REQUIRE (dp_ccsds_tm_randomise_with (&dp_CCSDS_TC_RAND, got, sizeof got)
              == DP_OK);
  DP_CHECK (memcmp (got, want, sizeof want) == 0);

  dp_pn_state_t *p = dp_pn_create (0x2Fu, 255u, 8u, 1);
  DP_REQUIRE (p != NULL);
  DP_REQUIRE (dp_pn_generate (p, sizeof pn, pn, sizeof pn) == sizeof pn);
  dp_pn_destroy (p);
  DP_CHECK (memcmp (got, pn, sizeof pn) == 0);

  uint8_t twice[510] = { 0 };
  dp_ccsds_tm_randomise_with (&dp_CCSDS_TC_RAND, twice, sizeof twice);
  DP_CHECK_MSG (
      memcmp (twice, twice + dp_CCSDS_TC_RAND.period, dp_CCSDS_TC_RAND.period)
          == 0,
      "it repeats after 255 bits");

  /* The failing case: the downlink's randomizer of the same length. */
  uint8_t legacy[40] = { 0 };
  dp_ccsds_tm_randomise_with (&dp_CCSDS_TM_RAND_LEGACY, legacy, sizeof legacy);
  DP_CHECK (memcmp (legacy, want, sizeof want) != 0);
  return 0;
}

static int
test_the_code_and_the_start (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &dp_CCSDS_TC_BCH));
  DP_CHECK (b.code.n == 63u && b.k == 56u && b.len == 64u);

  /* 3.3.2 and figure 3-2 by hand: one bit at the end of the information. */
  static const uint8_t want[8] = { 0, 1, 1, 1, 0, 1, 0, 0 };
  uint8_t              w[64]   = { 0 };
  w[55]                        = 1u;
  dp_bch_encode (&b, w, w + 56);
  DP_CHECK (memcmp (w + 56, want, sizeof want) == 0);

  /* 5.2.2.2's sixteen bits. */
  static const uint8_t start[16]
      = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
  uint8_t s[DP_CCSDS_TC_START_BITS];
  unpack (DP_CCSDS_TC_START_SEQ, DP_CCSDS_TC_START_BITS, s);
  DP_CHECK (sizeof s == sizeof start && memcmp (s, start, sizeof s) == 0);
  return 0;
}

/* The tail is refused as sent and with one error. With two, a correcting
   decoder takes it every time: a receiver must not wait for it to fail. */
static int
test_the_tail_with_errors_on_it (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &dp_CCSDS_TC_BCH));
  uint8_t tail[DP_CCSDS_TC_TAIL_BITS], w[DP_CCSDS_TC_TAIL_BITS];
  DP_REQUIRE (sizeof tail == b.len);
  unpack (DP_CCSDS_TC_TAIL_SEQ, DP_CCSDS_TC_TAIL_BITS, tail);

  /* 5.2.4.1's octets, one by one: the syndrome cannot see the last bit,
     which stands where the filler does. */
  static const uint8_t octets[8]
      = { 0xC5, 0xC5, 0xC5, 0xC5, 0xC5, 0xC5, 0xC5, 0x79 };
  for (unsigned i = 0; i < sizeof octets; i++)
    {
      uint8_t bits[8];
      unpack (octets[i], 8u, bits);
      DP_CHECK (memcmp (tail + (size_t)i * 8u, bits, sizeof bits) == 0);
    }
  DP_CHECK (dp_bch_syndrome (&b, tail) == 0x43u);

  unsigned took[2][4] = { { 0 } };
  for (int correct = 0; correct < 2; correct++)
    {
      unsigned *t = took[correct];
      memcpy (w, tail, sizeof w);
      t[0] += dp_bch_decode (&b, w, correct) >= 0;
      for (unsigned i = 0; i < 63u; i++)
        {
          memcpy (w, tail, sizeof w);
          w[i] ^= 1u;
          t[1] += dp_bch_decode (&b, w, correct) >= 0;
          for (unsigned j = i + 1u; j < 63u; j++)
            {
              memcpy (w, tail, sizeof w);
              w[i] ^= 1u;
              w[j] ^= 1u;
              t[2] += dp_bch_decode (&b, w, correct) >= 0;
              for (unsigned l = j + 1u; l < 63u; l++)
                {
                  memcpy (w, tail, sizeof w);
                  w[i] ^= 1u;
                  w[j] ^= 1u;
                  w[l] ^= 1u;
                  t[3] += dp_bch_decode (&b, w, correct) >= 0;
                }
            }
        }
    }
  DP_CHECK (took[0][0] == 0u && took[1][0] == 0u);
  DP_CHECK (took[0][1] == 0u && took[1][1] == 0u);
  DP_CHECK_MSG (took[0][2] == 0u, "detecting only refuses two errors");
  DP_CHECK_MSG (took[1][2] == 1953u, "correcting takes all of them");
  DP_CHECK (took[0][3] == 651u && took[1][3] == 651u);
  return 0;
}

/* A receiver locked half a cycle off sees every bit inverted. No codeword
   survives that, because all ones is not one. */
static int
test_an_inverted_codeword_is_refused (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &dp_CCSDS_TC_BCH));
  uint32_t st  = 5u;
  unsigned bad = 0;
  for (unsigned t = 0; t < 1000u; t++)
    {
      uint8_t w[64];
      for (unsigned i = 0; i < 56u; i++)
        w[i] = (uint8_t)(dp_xs32 (&st) & 1u);
      dp_bch_encode (&b, w, w + 56);
      for (unsigned i = 0; i < 64u; i++)
        w[i] ^= 1u;
      bad += dp_bch_decode (&b, w, 1) != -1;
    }
  DP_CHECK (bad == 0u);
  return 0;
}

/* Put a transmission of `octets` together by hand from the parts, and hold
   the description's bits to it. */
static int
by_hand (unsigned octets, const uint8_t *data, uint8_t *info, uint8_t *want)
{
  dp_bch_t b;
  if (!dp_bch_init (&b, &dp_CCSDS_TC_BCH))
    return -1;
  const unsigned n     = 8u * octets;
  const unsigned words = (n + 16u + 55u) / 56u;
  memcpy (info, data, n);
  unpack (dp_crc16_ccitt (data, n), 16u, info + n);
  for (unsigned i = n + 16u; i < words * 56u; i++)
    info[i] = (uint8_t)((i - n) & 1u); /* n + 16 is even */

  uint8_t coded[56u * 147u];
  memcpy (coded, info, (size_t)words * 56u);
  if (dp_ccsds_tm_randomise_with (&dp_CCSDS_TC_RAND, coded, n + 16u) != DP_OK)
    return -1;
  unpack (DP_CCSDS_TC_START_SEQ, 16u, want);
  for (unsigned w = 0; w < words; w++)
    {
      uint8_t *to = want + 16u + (size_t)w * 64u;
      memcpy (to, coded + (size_t)w * 56u, 56u);
      dp_bch_encode (&b, to, to + 56u);
    }
  unpack (DP_CCSDS_TC_TAIL_SEQ, 64u, want + 16u + (size_t)words * 64u);
  return (int)words;
}

/* The shortest, one with no fill (12 octets and the CRC are 112 bits), one
   between, and the longest: 147 codewords. */
static int
test_a_described_transmission (void)
{
  static const unsigned lengths[] = { 1u, 10u, 12u, 1022u };
  static uint8_t data[8u * 1022u], info[56u * 147u], want[16u + 64u * 148u],
      sent[16u + 64u * 148u], rx[16u + 64u * 148u];
  uint32_t st = 11u;
  for (unsigned i = 0; i < sizeof data; i++)
    data[i] = (uint8_t)(dp_xs32 (&st) & 1u);

  dp_wfm_frame_ops_t ops, detect;
  dp_ccsds_tc_frame_ops (&ops, 1);
  dp_ccsds_tc_frame_ops (&detect, 0);
  for (unsigned c = 0; c < sizeof lengths / sizeof lengths[0]; c++)
    {
      const unsigned n     = 8u * lengths[c];
      const int      words = by_hand (lengths[c], data, info, want);
      DP_REQUIRE (words > 0);
      const size_t               w = (size_t)words;
      dp_wfm_frame_desc_t        d;
      dp_wfm_frame_desc_layout_t l;
      dp_wfm_frame_rx_t          r;
      DP_REQUIRE (dp_ccsds_tc_frame_describe (lengths[c], data, &d) == 0);
      DP_REQUIRE (dp_wfm_frame_desc_layout (&d, &l) == 0);
      const size_t bits = 16u + 64u * w + 64u;
      DP_REQUIRE (l.out_bits == bits);
      DP_CHECK (l.stage[0].first == 16u && l.stage[0].n == n + 16u);
      DP_CHECK (l.stage[1].first == 16u && l.stage[1].n == n + 16u);
      DP_CHECK (l.stage[2].first == 16u && l.stage[2].n == 64u * w);
      DP_REQUIRE (dp_wfm_frame_assemble (&d, &ops, sent, sizeof sent) == bits);
      DP_CHECK (memcmp (sent, want, bits) == 0);

      /* The same frame, its bits given at the call. */
      dp_wfm_frame_desc_t drawn;
      DP_REQUIRE (dp_ccsds_tc_frame_describe (lengths[c], NULL, &drawn) == 0);
      DP_CHECK (dp_wfm_frame_assemble_data (&drawn, &ops, data, rx, sizeof rx)
                    == bits
                && memcmp (rx, want, bits) == 0);

      /* Back: one error in every codeword. The clear fields and the check
         field are as the header says. */
      for (size_t k = 0; k < w; k++)
        sent[16u + 64u * k + (k * 7u) % 63u] ^= 1u;
      memcpy (rx, sent, bits);
      DP_CHECK (dp_wfm_frame_check (&d, &ops, rx, &r) == 1);
      DP_CHECK (r.checked == 3u && r.stage[0].checked && r.stage[1].checked
                && r.stage[2].checked);
      DP_CHECK (r.stage[2].units == w && r.stage[2].ok == w
                && r.stage[2].corrected == w && r.stage[2].symbols == w);
      DP_CHECK (r.stage[2].leading == w && r.stage[0].leading == 1u);
      DP_CHECK (memcmp (rx + 16u, info, 56u * w) == 0);
      unsigned left = 0;
      for (size_t k = 56u * w; k < 64u * w; k++)
        left += rx[16u + k];
      DP_CHECK (left == 0u);
      DP_CHECK (memcmp (rx, want, 16u) == 0
                && memcmp (rx + 16u + 64u * w, want + 16u + 64u * w, 64u)
                       == 0);

      /* Detecting only, every one of those is refused. */
      memcpy (rx, sent, bits);
      DP_CHECK (dp_wfm_frame_check (&d, &detect, rx, &r) == 0);
      DP_CHECK (r.stage[2].units == w && r.stage[2].ok == 0u
                && r.stage[2].corrected == 0u);

      /* A second error in the first codeword: that one is refused. */
      memcpy (rx, sent, bits);
      rx[16u + 30u] ^= 1u;
      DP_CHECK (dp_wfm_frame_check (&d, &ops, rx, &r) == 0);
      DP_CHECK (r.stage[2].ok == w - 1u && r.stage[2].corrected == w - 1u);
      DP_CHECK_MSG (r.checked == 3u
                        && memcmp (rx + 16u + 56u, info + 56u, 56u * (w - 1u))
                               == 0,
                    "the other codewords are corrected and in place");
      DP_CHECK (r.stage[2].leading == 0u);

      /* And in the second: the first comes out right, and says so. */
      if (w > 1u)
        {
          memcpy (rx, sent, bits);
          rx[16u + 64u + 30u] ^= 1u;
          DP_CHECK (dp_wfm_frame_check (&d, &ops, rx, &r) == 0);
          DP_CHECK (r.stage[2].leading == 1u && r.stage[2].ok == w - 1u);
          DP_CHECK (memcmp (rx + 16u, info, 56u) == 0);
        }
    }

  dp_wfm_frame_desc_t d;
  DP_CHECK (dp_ccsds_tc_frame_describe (0u, data, &d) == -1);
  DP_CHECK (dp_ccsds_tc_frame_describe (1023u, data, &d) == -1);

  /* A cover that is not whole codewords is refused, both ways. */
  DP_REQUIRE (dp_ccsds_tc_frame_describe (10u, data, &d) == 0);
  d.field[dp_wfm_frame_field_index (&d, "check")].bits -= 1u;
  DP_CHECK (dp_wfm_frame_assemble (&d, &ops, sent, sizeof sent) == 0u);
  DP_CHECK (dp_wfm_frame_check (&d, &ops, rx, NULL) == -1);

  /* So is a parameter the stage has no use for: none means this code. */
  for (int k = 0; k < 3; k++)
    {
      DP_REQUIRE (dp_ccsds_tc_frame_describe (10u, data, &d) == 0);
      DP_REQUIRE (d.n_stages == 3u && d.stage[2].kind == DP_WFM_STAGE_BCH);
      d.stage[2].depth     = k == 1;
      d.stage[2].unit_bits = k == 2;
      DP_CHECK ((dp_wfm_frame_assemble (&d, &ops, sent, sizeof sent) == 0u)
                == (k != 0));
      memcpy (rx, sent, sizeof rx < sizeof sent ? sizeof rx : sizeof sent);
      DP_CHECK ((dp_wfm_frame_check (&d, &ops, rx, NULL) == -1) == (k != 0));
      DP_CHECK ((dp_wfm_frame_check (&d, &detect, rx, NULL) == -1)
                == (k != 0));
    }
  return 0;
}

/* One table for both links: the downlink's kernels are all there, and its
   randomizers keep their numbers. */
static int
test_the_table_serves_both_links (void)
{
  dp_wfm_frame_ops_t tc, tm;
  dp_ccsds_tc_frame_ops (&tc, 1);
  dp_ccsds_tm_frame_ops (&tm, NULL);
  for (unsigned i = 0; i < tm.n_op; i++)
    {
      unsigned k = 0;
      while (k < tc.n_op && tc.op[k].kind != tm.op[i].kind)
        k++;
      DP_CHECK (k < tc.n_op);
    }

  const dp_wfm_seq_t zeros = { .kind = DP_WFM_SEQ_DATA, .len = 300u };
  for (unsigned depth = 0; depth <= 4u; depth++)
    {
      const uint8_t       in[300] = { 0 };
      uint8_t             got[300], want[300] = { 0 };
      dp_wfm_frame_desc_t d;
      memset (&d, 0, sizeof d);
      dp_wfm_frame_add_field (&d, "x", &zeros, 1);
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE, "x", "x");
      d.stage[0].depth = depth;
      const size_t n
          = dp_wfm_frame_assemble_data (&d, &tc, in, got, sizeof got);
      if (depth == 4u)
        {
          DP_CHECK_MSG (n == 0u, "a depth that names no generator");
          continue;
        }
      dp_ccsds_tm_randomise_with (depth == DP_CCSDS_TC_RAND_DEPTH
                                      ? &dp_CCSDS_TC_RAND
                                      : dp_ccsds_tm_rand_select (depth),
                                  want, sizeof want);
      DP_CHECK (n == sizeof got && memcmp (got, want, sizeof got) == 0);
      /* A randomizer cannot find an error, so alone it checks nothing: a
         frame that passed here would pass on noise. */
      dp_wfm_frame_rx_t r;
      DP_CHECK (dp_wfm_frame_check (&d, &tc, got, &r) == -1);
      DP_CHECK (r.stage[0].checked && r.stage[0].units == 0u);
      DP_CHECK (memcmp (got, in, sizeof got) == 0);
    }
  return 0;
}

int
main (void)
{
  if (test_the_randomizer_is_the_printed_one ()
      || test_the_code_and_the_start () || test_the_tail_with_errors_on_it ()
      || test_an_inverted_codeword_is_refused ()
      || test_a_described_transmission ()
      || test_the_table_serves_both_links ())
    return 1;
  DP_TEST_END ("ccsds_tc");
}

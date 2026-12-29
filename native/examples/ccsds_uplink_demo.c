/**
 * ccsds_uplink_demo.c -- a coded CCSDS uplink transmission, as a description.
 *
 * What CCSDS 231.0-B-4 sends is a start sequence, a transfer frame in BCH
 * codewords of 64 bits, and a tail. dp_ccsds_tc_frame_describe() writes that
 * as six fields and three stages:
 *
 *   start | frame | fecf | fill | check | tail
 *           [ CRC-16    ]
 *           [ randomizer]
 *           [ BCH                      ]
 *
 * Shows:
 *   1. What each stage covers, and the bits that are sent
 *   2. One bit wrong in every codeword, and the frame back
 *   3. Two wrong in one codeword: it is refused
 *   4. Why a frame ends by its length: the tail with two bits wrong is taken
 *      for a codeword
 *
 * Build and run:
 *   make build
 *   ./build/native/examples/ccsds_uplink_demo
 */
#include "doppler/bch_codec/bch_codec_core.h"
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "dp_test.h"

#include <stdio.h>
#include <string.h>

#define OCTETS 21u /* and the CRC's two: four codewords, with fill */
#define WORD 64u

int
main (void)
{
  static const char text[OCTETS + 1u] = "TURN LEFT IN 10 S. GO";
  uint8_t           frame[OCTETS * 8u];
  for (unsigned i = 0; i < sizeof frame; i++)
    frame[i] = (uint8_t)(((unsigned char)text[i / 8u] >> (7u - i % 8u)) & 1u);

  /* 1. Describe it, lay it out, and make its bits. */
  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  dp_wfm_frame_ops_t         ops;
  uint8_t                    sent[512], got[512];
  dp_ccsds_tc_frame_ops (&ops, 1); /* corrects one error in a codeword */
  DP_REQUIRE (dp_ccsds_tc_frame_describe (OCTETS, frame, &d) == 0);
  DP_REQUIRE (dp_wfm_frame_desc_layout (&d, &l) == 0);
  DP_REQUIRE (l.out_bits <= sizeof sent);
  DP_REQUIRE (dp_wfm_frame_assemble (&d, &ops, sent, sizeof sent)
              == l.out_bits);

  const size_t       first    = l.stage[2].first;
  const size_t       words    = l.stage[2].n / WORD;
  static const char *names[3] = { "CRC-16", "randomizer", "BCH" };
  printf ("%u octets, %zu codewords, %zu bits\n", OCTETS, words, l.out_bits);
  for (unsigned s = 0; s < 3u; s++)
    printf ("  %-11s %3zu + %zu\n", names[s], l.stage[s].first, l.stage[s].n);
  DP_CHECK (first == DP_CCSDS_TC_START_BITS);

  /* 2. One error in every codeword. */
  dp_wfm_frame_rx_t rx;
  memcpy (got, sent, l.out_bits);
  for (size_t w = 0; w < words; w++)
    got[first + w * WORD + (w * 11u) % 63u] ^= 1u;
  DP_CHECK (dp_wfm_frame_check (&d, &ops, got, &rx) == 1);
  DP_CHECK (rx.stage[2].corrected == words);
  DP_CHECK (memcmp (got + first, frame, sizeof frame) == 0);
  printf ("one bit wrong in each: %u corrected, the frame is right\n",
          rx.stage[2].corrected);

  /* 3. Two in the second codeword. */
  memcpy (got, sent, l.out_bits);
  got[first + WORD + 3u] ^= 1u;
  got[first + WORD + 40u] ^= 1u;
  DP_CHECK (dp_wfm_frame_check (&d, &ops, got, &rx) == 0);
  printf ("two wrong in one codeword: %u of %u codewords good\n",
          rx.stage[2].ok, rx.stage[2].units);

  /* 4. The tail, given to the decoder alone. */
  dp_bch_codec_state_t *code
      = dp_bch_codec_create (63u, 0xC5u, 0x7Fu, 1u, true);
  DP_REQUIRE (code != NULL);
  uint8_t tail[WORD];
  memcpy (tail, sent + l.out_bits - WORD, WORD);
  const int as_sent = dp_bch_codec_decode (code, tail, WORD);
  tail[10] ^= 1u;
  tail[20] ^= 1u;
  const int two = dp_bch_codec_decode (code, tail, WORD);
  dp_bch_codec_destroy (code);
  DP_CHECK (as_sent == -1 && two == 1);
  printf ("the tail: %d as sent, %d with two bits wrong\n", as_sent, two);
  DP_TEST_END ("ccsds_uplink_demo");
}

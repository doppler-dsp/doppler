/**
 * @file dp_cadu_test.h
 * @brief One CCSDS TM frame coded in the order 131.0-B states, for the tests
 *        that hold a frame description to it.
 *
 * The reference is written from the standard and never calls the frame
 * description or its assembler, so a description that hands a stage the wrong
 * bits disagrees with it. What it holds is the ORDER of the four steps and
 * the SPAN each one gets, and nothing else:
 *
 *   1. Reed-Solomon over the Transfer Frame        4.3, 9.5.1
 *   2. the randomizer over the codeblock           10.3.2, 10.3.4 note 1
 *   3. the sync marker in front, not randomized    9.4.1
 *   4. the convolutional code over all of it       3.2.1, 9.2.1.4
 *
 * The steps themselves are the library's kernels, each held to a value the
 * standard prints by its own test: test_ccsds_tm_rs.c, test_ccsds_tm_rand.c,
 * test_ccsds_tm_asm.c and test_ccsds_tm_conv.c.
 */
#ifndef DP_CADU_TEST_H
#define DP_CADU_TEST_H

#include "doppler/ccsds_tm/ccsds_tm.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/ccsds_tm/ccsds_tm_rs.h"
#include "doppler/conv/conv_core.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** The longest frame block: eight interleaved codewords, in bits. */
#define DP_CADU_BLOCK_MAX ((size_t)DP_CCSDS_TM_RS_N * 8u * 8u)

/** Octets to bits, one a byte, most significant first (figure 9-1). */
static inline void
dp_test_unpack (const uint8_t *octets, size_t n, uint8_t *bits)
{
  for (size_t i = 0; i < n; i++)
    for (unsigned b = 0; b < 8u; b++)
      bits[i * 8u + b] = (uint8_t)((octets[i] >> (7u - b)) & 1u);
}

/**
 * Code one Transfer Frame.
 *
 * @param cfg    Which steps run. It has to be one the library accepts: this
 *               is a reference, and refusing is not its subject.
 * @param conv   The inner encoder carried from frame to frame, or NULL for a
 *               frame on its own.
 * @param frame  @p len packed octets.
 * @param len    Octets, `DP_CCSDS_TM_RS_K * rs_depth` with an outer code.
 * @param out    Receives the bits, or the symbols with an inner code.
 * @param room   Room in @p out.
 * @return What was written, or 0 when it does not fit.
 */
static inline size_t
dp_test_cadu (const dp_ccsds_tm_frame_cfg_t *cfg, dp_conv_enc_t *conv,
              const uint8_t *frame, size_t len, uint8_t *out, size_t room)
{
  uint8_t        cadu[DP_CCSDS_TM_ASM_BITS + DP_CADU_BLOCK_MAX];
  uint8_t        code[DP_CADU_BLOCK_MAX / 8u];
  uint8_t *const block = cadu + (cfg->attach_asm ? DP_CCSDS_TM_ASM_BITS : 0);
  if (len > sizeof code)
    return 0;

  memcpy (code, frame, len);
  if (cfg->rs_depth)
    {
      if (dp_ccsds_tm_rs_encode_block (frame, cfg->rs_depth, code) == 0)
        return 0;
      len = (size_t)DP_CCSDS_TM_RS_N * cfg->rs_depth;
    }
  dp_test_unpack (code, len, block);
  if (cfg->randomise
      && dp_ccsds_tm_randomise_with (
             dp_ccsds_tm_rand_select ((unsigned)cfg->randomise), block,
             len * 8u)
             != DP_OK)
    return 0;
  if (cfg->attach_asm)
    dp_ccsds_tm_asm_bits (cadu);

  const size_t n = (size_t)(block - cadu) + len * 8u;
  if (cfg->convolutional)
    {
      dp_conv_enc_t own;
      dp_conv_enc_init (&own);
      return dp_conv_encode (conv ? conv : &own, &dp_CCSDS_TM_CONV, cadu, n,
                             out, room);
    }
  if (n > room)
    return 0;
  memcpy (out, cadu, n);
  return n;
}

#endif /* DP_CADU_TEST_H */

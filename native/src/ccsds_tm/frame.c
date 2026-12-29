/*
 * frame.c — the shape of a CCSDS frame (131.0-B-3 section 9, table 9-1).
 *
 * Four transforms, three different coverages. The whole of this file is the
 * bookkeeping that keeps them apart: dp_ccsds_tm_frame_layout works out which
 * CADU bits each stage owns, and desc.c describes a frame whose stages own
 * them. See ccsds_tm_frame.h for the table and the citations.
 */
#include "doppler/ccsds_tm/ccsds_tm_frame.h"

/* 4.3.5.1 enumerates the allowed depths. dp_ccsds_tm_rs_encode_block refuses
 * the others too — the check is repeated here because the layout has to be
 * computable without encoding anything, and a caller sizing a buffer from a
 * depth the encoder will later reject should learn that from the sizing
 * call. */
static int
depth_ok (unsigned depth)
{
  return depth == 1 || depth == 2 || depth == 3 || depth == 4 || depth == 5
         || depth == 8;
}

size_t
dp_ccsds_tm_frame_layout (const dp_ccsds_tm_frame_cfg_t *cfg, size_t frame_len,
                          dp_ccsds_tm_frame_layout_t *out)
{
  /* 0 none, 1 10.4.1, 2 10.4.2 -- the stage's own reading of the same
     number (dp_ccsds_tm_rand_select). Anything else is refused rather than
     read as "on": a value this field cannot mean used to build 10.4.1's
     waveform silently (doppler#1609). dp_ccsds_tm_frame_describe asks this
     function, so it refuses what this does. */
  if (frame_len == 0 || cfg->randomise < 0 || cfg->randomise > 2)
    return 0;

  size_t block_bytes;
  if (cfg->rs_depth == 0)
    block_bytes = frame_len;
  else
    {
      if (!depth_ok (cfg->rs_depth))
        return 0;
      /* 4.4.1: a codeblock is a whole number of codewords. Virtual fill
         (4.4.2's shortened codeblock) is not implemented, so a frame of any
         other length is refused rather than padded to fit — padding would
         produce a codeblock that encodes and decodes perfectly here and is
         the wrong length for the receiver it was aimed at. */
      if (frame_len != (size_t)DP_CCSDS_TM_RS_K * cfg->rs_depth)
        return 0;
      block_bytes = (size_t)DP_CCSDS_TM_RS_N * cfg->rs_depth;
    }

  dp_ccsds_tm_frame_layout_t lay;
  lay.block_bits = block_bytes * 8u;

  /* 9.4.1: the marker immediately precedes the codeblock, so it occupies the
     front of the CADU and everything else is measured from behind it. */
  lay.marker.first = 0;
  lay.marker.n     = cfg->attach_asm ? (size_t)DP_CCSDS_TM_ASM_BITS : 0u;
  lay.cadu_bits    = lay.marker.n + lay.block_bits;

  /* 9.5.1: the ASM "shall NOT be a part of the encoded data space of the
     Reed-Solomon codeblock". The outer code produced the block and nothing
     in front of it. */
  lay.outer.n     = cfg->rs_depth != 0 ? lay.block_bits : 0u;
  lay.outer.first = lay.outer.n != 0 ? lay.marker.n : 0u;

  /* 10.3.2: the sequence starts "with the first bit of the codeblock", and
     10.3.4's first NOTE says the ASM "was not randomized". Same span as the
     outer code, and for a different reason — which is why they are two
     fields rather than one. */
  lay.randomised.n     = cfg->randomise ? lay.block_bits : 0u;
  lay.randomised.first = lay.randomised.n != 0 ? lay.marker.n : 0u;

  /* 3.2.1: the marker "shall always be inserted before performing
     convolutional encoding", and 9.2.1.4 requires it to be encoded. This is
     the one span that starts at bit 0. */
  lay.inner.n     = cfg->convolutional ? lay.cadu_bits : 0u;
  lay.inner.first = 0;

  lay.out_bits = cfg->convolutional ? dp_ccsds_tm_conv_max_out (lay.cadu_bits)
                                    : lay.cadu_bits;

  if (out != NULL)
    *out = lay;
  return lay.out_bits;
}

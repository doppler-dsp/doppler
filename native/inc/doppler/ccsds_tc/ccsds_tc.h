/**
 * @file ccsds_tc.h
 * @brief What CCSDS 231.0-B-4 picks for the uplink: its BCH code, its
 * randomizer, and the sequences that start and end a transmission.
 *
 * *TC Synchronization and Channel Coding*, Blue Book, July 2021. These are
 * tables and constants; the arithmetic is in `bch` and `ccsds_tm`. A
 * transmission is the start sequence, codewords of 64 bits, and the tail
 * (5.2). The randomizer goes on the transfer frame before coding and comes
 * off after decoding (6.3).
 *
 * @see docs/design/bch.md
 * @see docs/design/frame-description.md for the fields and stages.
 */
#ifndef DP_CCSDS_TC_H
#define DP_CCSDS_TC_H

#include "doppler/bch/bch_core.h"
#include "doppler/ccsds_tm/ccsds_tm.h"
#include "doppler/wfm/wfm_frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

  /** @brief The start sequence with BCH, sent from its most significant bit
   *  (5.2.2.2). It is not coded. */
#define DP_CCSDS_TC_START_SEQ 0xEB90u

  /** @brief Bits in @ref DP_CCSDS_TC_START_SEQ. */
#define DP_CCSDS_TC_START_BITS 16u

  /**
   * @brief The tail sequence with BCH, sent from its most significant bit
   * (5.2.4.1).
   *
   * As sent, @ref dp_CCSDS_TC_BCH refuses it in both modes. With exactly two
   * bit errors a correcting decoder takes it for a codeword every time, so a
   * receiver ends a frame by its length and lets the tail confirm it.
   */
#define DP_CCSDS_TC_TAIL_SEQ UINT64_C (0xC5C5C5C5C5C5C579)

  /** @brief Bits in @ref DP_CCSDS_TC_TAIL_SEQ. */
#define DP_CCSDS_TC_TAIL_BITS 64u

  /**
   * @brief The (63,56) BCH code, sent as 64 bits (3.2, 3.3).
   *
   * `g(x) = x^7 + x^6 + x^2 + 1`, all seven parity bits inverted, one zero
   * after them.
   */
  extern const dp_bch_code_t dp_CCSDS_TC_BCH;

  /**
   * @brief The randomizer (6.2), for @ref dp_ccsds_tm_randomise_with.
   *
   * `h(x) = x^8 + x^6 + x^4 + x^3 + x^2 + x + 1`, all ones at the start of
   * the transfer frame, 255 bits long. Neither of the downlink's two
   * randomizers makes this sequence.
   */
  extern const dp_ccsds_tm_rand_t dp_CCSDS_TC_RAND;

  /** @brief The @c depth of a `DP_WFM_STAGE_RANDOMISE` that names
   *  @ref dp_CCSDS_TC_RAND. 0 to 2 are the downlink's
   *  (@ref dp_ccsds_tm_rand_select). */
#define DP_CCSDS_TC_RAND_DEPTH 3u

  /** @brief Octets in the longest transfer frame, the CRC's two included:
   *  its length field has 10 bits. */
#define DP_CCSDS_TC_FRAME_MAX 1024u

  /**
   * @brief Describe one coded uplink transmission.
   *
   * Six fields, in the order they are sent: `start`, `frame`, `fecf` (the
   * CRC), `fill` (0, 1, 0, 1... up to a whole codeword; absent when none is
   * needed), `check` (the code's bits) and `tail`. Three stages, in the order
   * they run:
   *
   * | stage                  | covers            |
   * |------------------------|-------------------|
   * | DP_WFM_STAGE_CRC16     | `frame`..`fecf`   |
   * | DP_WFM_STAGE_RANDOMISE | `frame`..`fecf`   |
   * | DP_WFM_STAGE_BCH       | `frame`..`check`  |
   *
   * The start sequence and the tail are in no cover: they are what a receiver
   * looks for. On the wire the BCH stage's fields are codewords of 64 bits,
   * and the frame's header is in the first one as it is.
   *
   * @param frame_len   The transfer frame in octets, without its CRC: 1 to
   *                    1,022.
   * @param frame_bits  Its bits, one per byte, borrowed for as long as @p out
   *                    is used. NULL makes `frame` a data field, whose bits
   *                    come with each @ref dp_wfm_frame_assemble_data.
   * @param out         Receives the description.
   * @return            0, or -1 for a length outside the range.
   *
   * @code
   * dp_wfm_frame_desc_t d;
   * dp_wfm_frame_ops_t  ops;
   * dp_wfm_frame_rx_t   rx;
   * uint8_t             frame[80] = { 1, 0, 1 }, sent[208];
   * dp_ccsds_tc_frame_ops (&ops, 1);
   * if (dp_ccsds_tc_frame_describe (10, frame, &d) != 0
   *     || dp_wfm_frame_assemble (&d, &ops, sent, 208) != 208)
   *   return 1;
   * sent[20] ^= 1u; // one bit wrong in the first codeword
   * if (dp_wfm_frame_check (&d, &ops, sent, &rx) != 1
   *     || rx.stage[2].corrected != 1 || memcmp (sent + 16, frame, 80) != 0)
   *   return 1;
   * @endcode
   */
  int dp_ccsds_tc_frame_describe (size_t frame_len, const uint8_t *frame_bits,
                                  dp_wfm_frame_desc_t *out);

  /**
   * @brief The kernels a described CCSDS frame is made and read with.
   *
   * The uplink's own and @ref dp_ccsds_tm_frame_ops's, so one table does for
   * a frame of either link:
   *
   * - `DP_WFM_STAGE_RANDOMISE` with @ref DP_CCSDS_TC_RAND_DEPTH as its
   *   `depth` is @ref dp_CCSDS_TC_RAND. The downlink's keep their numbers.
   * - `DP_WFM_STAGE_BCH` covers the information and, as its last field, a
   *   derived one for the check bits, 8 for every 56 before it. A cover that
   *   is not whole codewords is refused, and so is a stage with a `depth` or
   *   a `unit_bits`: it has one code and does not interleave.
   * - The outer and the inner code are the downlink's. Each frame starts the
   *   inner code from zero.
   *
   * @ref dp_wfm_frame_check decodes the codewords and puts the information
   * back together where the description has it, with zeros in the check field.
   * Each codeword is a unit: `ok` counts those not refused, `corrected` and
   * `symbols` those with a bit corrected, and `leading` those good before the
   * first refused one. A refused codeword's bits stay as received, and the
   * others are corrected and in place all the same. So a frame's header can
   * be read as soon as `leading` is 1, whatever came after it.
   *
   * @param out      Receives the table.
   * @param correct  Non-zero corrects one error in a BCH codeword, zero only
   *                 detects. It is the receiver's choice, and nothing in the
   *                 frame says it.
   */
  void dp_ccsds_tc_frame_ops (dp_wfm_frame_ops_t *out, int correct);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_TC_H */

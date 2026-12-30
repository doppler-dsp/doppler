/**
 * @file ccsds_415_frame.h
 * @brief One period of the CCSDS 415.1-B-1 point's stimulus as a frame
 *        description: the gap, the acquisition sequence, the start sequence
 *        and one CCSDS TC transfer frame (232.0-B-4), field by field.
 *
 * docs/design/async-dsss-receiver.md §1.4 states the period; this is that
 * table as DATA, a configuration of the general description in
 * `wfm/wfm_frame.h` (which knows nothing about CCSDS), as
 * dp_ccsds_tm_frame_describe() is 131.0-B's. Every field is named, so a
 * caller reads a field's place by name (dp_wfm_frame_field_index(),
 * dp_wfm_frame_desc_layout()) and checks the frame with
 * dp_wfm_frame_desc_crc_ok() or dp_wfm_frame_check().
 *
 * | field      | bits           | content                                      |
 * | ---------- | -------------- | -------------------------------------------- |
 * | `gap`      | `gap_sym`      | zeros: the code alone (415.1-B-1 §6.1)       |
 * | `acq`      | 128            | 1010...: the acquisition sequence (231.0-B-4 §7.2.2), DP_WFM_SEQ_DOTTED |
 * | `start`    | 16             | EB90, bit 0 first (231.0-B-4 §5.2.2.2)       |
 * | `version`  | 2              | `00` (232.0-B-4 §4.1.2.2.2)                  |
 * | `bypass`   | 1              | `1`, Type-B (§4.1.2.3.1)                     |
 * | `ctrl_cmd` | 1              | `0`, Type-D (§4.1.2.3.2)                     |
 * | `spare`    | 2              | `00` (§4.1.2.4.2)                            |
 * | `scid`     | 10             | the spacecraft identifier (§4.1.2.5)         |
 * | `vcid`     | 6              | the virtual channel identifier (§4.1.2.6)    |
 * | `length`   | 10             | the frame's octets minus one (§4.1.2.7.2)    |
 * | `seq`      | 8              | the frame sequence number (§4.1.2.8)         |
 * | `data`     | 8 x octets     | the frame's data source (DP_WFM_SEQ_DATA)       |
 * | `fecf`     | 16             | CRC-16 over `version` .. `data` (§4.1.4)     |
 *
 * The FECF is the description's own CRC stage, DP_WFM_STAGE_CRC16: CRC-16 with
 * G(X) = X^16 + X^12 + X^5 + 1, preset to all ones, no final inversion
 * (dp_crc16_ccitt(), DP_CRC_16_IBM_3740), which is 232.0-B-4 §4.1.4.2's.
 *
 * `version` and `spare` are marked as the same in every frame
 * (dp_wfm_frame_set_fixed()), so a receiver takes a start with other bits
 * there for no frame.
 *
 * **Field 0 is the gap, not the start sequence**, so
 * dp_wfm_frame_desc_rx(), which reads a receiver's sync word from field 0,
 * refuses this description (test_ccsds_415_frame.c pins the refusal). A
 * receiver takes its marker from dp_wfm_frame_desc_marker(): the `start`
 * field's 16 bits.
 *
 * The description BORROWS the bit arrays in its dp_ccsds_415_frame_t, so
 * use it in place: a copy of the struct points into the original.
 *
 * @code
 * #include <doppler/ccsds/ccsds_415_frame.h>
 *
 * dp_ccsds_415_frame_t        f;
 * dp_ccsds_415_frame_cfg_t    cfg = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
 * dp_wfm_frame_desc_layout_t     lay;
 * if (dp_ccsds_415_frame_desc (&f, &cfg, 17, NULL) != 0
 *     || dp_wfm_frame_desc_layout (&f.desc, &lay) != 0)
 *   return 1;
 * // lay.frame_bits == 275 + 128 + 16 + 40 + 17 * 8 + 16
 * @endcode
 */
#ifndef DP_CCSDS_415_FRAME_H
#define DP_CCSDS_415_FRAME_H

#include "doppler/ccsds/ccsds_415.h"
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/wfm/wfm_frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** Bits of the acquisition sequence (231.0-B-4 §7.2.2's preferred
 *  minimum, 16 octets). */
#define DP_CCSDS_415_ACQ_BITS 128u
/** The start sequence, EB90, sent from its most significant bit. */
#define DP_CCSDS_415_START_SEQ DP_CCSDS_TC_START_SEQ
/** Bits of the start sequence. */
#define DP_CCSDS_415_START_BITS DP_CCSDS_TC_START_BITS
/** Bits of the transfer frame's primary header (232.0-B-4 §4.1.2). */
#define DP_CCSDS_415_HEADER_BITS 40u
/** The fewest data octets a frame carries (232.0-B-4 §4.1.3.1.2). */
#define DP_CCSDS_415_DATA_MIN 1u
/** The most data octets a frame carries with its FECF present
 *  (232.0-B-4 §4.1.3.1.2): a 1,024-octet frame. */
#define DP_CCSDS_415_DATA_MAX 1017u

/** The values §1.4 leaves arbitrary (a receiver at the point reads none of
 *  them), and the gap. */
typedef struct
{
  /** Spacecraft identifier, 0 to 1,023. */
  unsigned scid;
  /** Virtual channel identifier, 0 to 63. */
  unsigned vcid;
  /** Frame sequence number, 0 to 255 (0: the value the COP sets on a
   *  Type-B frame). */
  unsigned seq;
  /** Gap symbols ahead of the acquisition sequence: the code alone. 1 to
   *  #DP_WFM_FIELD_MAX_BITS, since the gap is one field of that many bits. */
  size_t gap_sym;
} dp_ccsds_415_frame_cfg_t;

/** §1.4's values: SCID 42, VCID 1, sequence 0, and a gap of the point's
 *  code-only symbols (#DP_CCSDS_415_CODE_ONLY_SYM). */
#define DP_CCSDS_415_FRAME_CFG_DEFAULTS                                       \
  { 42u, 1u, 0u, DP_CCSDS_415_CODE_ONLY_SYM }

/** A frame description and the bits it borrows: use it in place. */
typedef struct
{
  /** The description; its literal fields point into the arrays below. */
  dp_wfm_frame_desc_t desc;
  /** The gap's one bit, a zero, repeated `gap_sym` times. */
  uint8_t zero;
  /** The start sequence, one bit a byte, MSB-first. */
  uint8_t start[DP_CCSDS_415_START_BITS];
  /** The primary header, one bit a byte, MSB-first. The ten bits of
   *  `length` are not used: the description counts them. */
  uint8_t header[DP_CCSDS_415_HEADER_BITS];
} dp_ccsds_415_frame_t;

/**
 * @brief Describe one period of the 415.1-B-1 stimulus with a frame of
 *        @p data_octets data octets.
 *
 * Fills @p f in place (see the file comment for the fields). The data field
 * is a DP_WFM_SEQ_DATA field: its bits come from the caller at assembly
 * (dp_wfm_frame_assemble_data()). The header's `length` is a count of the
 * fields `version` .. `fecf` (dp_wfm_frame_set_count()), so it follows
 * @p data_octets, and a receiver sets the length it reads with
 * dp_wfm_frame_desc_resize(). dp_wfm_frame_desc_layout() gives the frame's
 * length and where each field is.
 *
 * @param f            receives the description and the bits it borrows.
 * @param cfg          the arbitrary values and the gap; NULL takes
 *                     #DP_CCSDS_415_FRAME_CFG_DEFAULTS.
 * @param data_octets  the data field's octets, #DP_CCSDS_415_DATA_MIN to
 *                     #DP_CCSDS_415_DATA_MAX.
 * @param why          on refusal, receives a static sentence naming the
 *                     fix; may be NULL.
 * @return 0, or -1 with @p why set: data octets out of range, a value that
 *         does not fit its field, a gap of zero or more than
 *         #DP_WFM_FIELD_MAX_BITS symbols, or NULL @p f.
 *
 * @code
 * dp_ccsds_415_frame_t f;
 * const char          *why = NULL;
 * if (dp_ccsds_415_frame_desc (&f, NULL, 1018, &why) != 0)
 *   puts (why);   // the data field holds 1 to 1,017 octets ...
 * @endcode
 */
int dp_ccsds_415_frame_desc (dp_ccsds_415_frame_t           *f,
                             const dp_ccsds_415_frame_cfg_t *cfg,
                             size_t data_octets, const char **why);

/**
 * @brief The 415.1-B-1 frame as a receiver needs it: one description, shared
 *        by every caller, of a frame whose length each header gives.
 *
 * It is what dp_ccsds_415_frame_desc() builds with
 * #DP_CCSDS_415_FRAME_CFG_DEFAULTS. It is built on the first call, by
 * whichever thread that is, and stays for the life of the program: there is
 * nothing to free, and it cannot fail.
 *
 * It is for reading frames. A frame reader or a receiver takes the length of
 * each frame from its header, so the #DP_CCSDS_415_DATA_MIN octet this one
 * is built with does not matter. To send a frame, use dp_ccsds_415_period(),
 * or dp_ccsds_415_frame_desc() with your own length.
 *
 * @return The description; never NULL. The bits its fields borrow last as
 *         long as it does.
 *
 * @code
 * #include <doppler/doppler.h>
 * #include <stdio.h>
 *
 * int
 * main (void)
 * {
 *   dp_frame_reader_state_t *reader = dp_frame_reader_create (
 *       dp_ccsds_415_frame_default (), -1, 0, 0.0, NULL);
 *   printf ("%d\n", dp_frame_reader_get_max_errors (reader)); // 1
 *   dp_frame_reader_destroy (reader);
 *   return 0;
 * }
 * @endcode
 */
const dp_wfm_frame_desc_t *dp_ccsds_415_frame_default (void);

/**
 * @brief Assemble one period of the 415.1-B-1 stimulus: the gap, the
 *        acquisition and start sequences and one TC transfer frame whose
 *        data field is @p data.
 *
 * The one place a period becomes bits: dp_ccsds_415_frame_desc() describes
 * it and dp_wfm_frame_assemble_data() assembles it, the FECF computed over
 * the header and @p data. The rpm-consumer example sends its stimulus
 * through this and the specification point's draw certifies against it,
 * so the two cannot send different periods.
 *
 * @param cfg          the arbitrary values and the gap; NULL takes
 *                     #DP_CCSDS_415_FRAME_CFG_DEFAULTS.
 * @param data         the data field, `8 x data_octets` bits, one a byte
 *                     (0 or 1), first bit on the wire first. May be NULL
 *                     only when @p out is NULL.
 * @param data_octets  #DP_CCSDS_415_DATA_MIN to #DP_CCSDS_415_DATA_MAX.
 * @param out          receives the period, one bit a byte; NULL asks for
 *                     its length alone.
 * @param max_out      bits @p out holds.
 * @param data_off     receives the data field's first bit within the
 *                     period; may be NULL.
 * @param why          on refusal, receives a static sentence naming the
 *                     fix; may be NULL.
 * @return the period's length in bits (written to @p out unless it is
 *         NULL), or 0 with @p why set: dp_ccsds_415_frame_desc()'s
 *         refusals, NULL @p data with a non-NULL @p out, or @p max_out
 *         shorter than the period.
 *
 * @code
 * uint8_t      data[8 * 17] = { 0 }, period[1024];
 * size_t       at = 0;
 * const size_t n  = dp_ccsds_415_period (NULL, data, 17, period,
 *                                        sizeof period, &at, NULL);
 * // n == 275 + 128 + 16 + 40 + 17 * 8 + 16, at == 275 + 184
 * @endcode
 */
size_t dp_ccsds_415_period (const dp_ccsds_415_frame_cfg_t *cfg,
                            const uint8_t *data, size_t data_octets,
                            uint8_t *out, size_t max_out, size_t *data_off,
                            const char **why);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_415_FRAME_H */

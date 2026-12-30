/**
 * @file frame_truth.h
 * @brief Received frames compared with what was sent.
 *
 * A part of the frame reader (frame_reader_core.h), which owns the calls a
 * user makes. This part is told what was sent, a list of frames or a PN
 * sequence, and of each start that was found. It says which sent frame a start
 * is, or that this cannot be told, and counts.
 *
 * It knows nothing of markers, codes or streams. Its owner gives it three
 * functions (@ref dp_frame_truth_geometry_t) for that.
 *
 * Why it places frames as it does: docs/design/frame-truth.md.
 */
#ifndef DP_FRAME_TRUTH_H
#define DP_FRAME_TRUTH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief How often random data may pass for a frame that was sent, over all
 *         the places it is compared with. */
#define DP_FRAME_TRUTH_PFA 1e-6

/** @brief A marker that was found, and what its owner made of it. */
typedef struct
{
  uint64_t at;       /**< the marker's first bit                          */
  size_t   data_bits; /**< what its own length field says; 0: no frame
                          has that length                                 */
  int      inverted; /**< the stream was complemented there               */
  int      verdict;  /**< 1: its check passed; 0: failed, or it is no legal
                          frame; -1: it has no check                      */
} dp_frame_truth_start_t;

/** @brief What the part asks of its owner. */
typedef struct
{
  void *ctx; /**< handed back to each function */
  /** Bits from one marker to the next, for this much data; 0: no frame has
   *  it. */
  size_t (*total) (void *ctx, size_t data_bits);
  /** The data of a frame of `total` bits; 0: no frame has it. */
  size_t (*data_in) (void *ctx, size_t total);
  /** The start's data, decoded as a frame with `data_bits` of it, whatever
   *  its length field says. 0 when its bits are not all in. */
  int (*read) (void *ctx, const dp_frame_truth_start_t *s, size_t data_bits,
               uint8_t *out);
  size_t ahead;   /**< of `total`, the bits between two frames            */
  size_t marker;  /**< bits of the marker                                 */
  size_t longest; /**< the most data bits a frame can have                */
} dp_frame_truth_geometry_t;

/** @brief One sent frame, decided. */
typedef struct
{
  uint64_t sent;       /**< its number, from 0. With a PN sequence, from the
                            first frame that was placed                   */
  uint64_t at;         /**< its marker's place in the stream, 0 if missed */
  uint64_t data_bits;  /**< its data, bits                                */
  uint64_t wrong_bits; /**< of those, how many came out wrong; 0 if missed */
  uint8_t  good;       /**< 1: it arrived, with the right data            */
  uint8_t  bad;        /**< 1: it was found, and its check failed         */
  uint8_t  wrong;      /**< 1: its check passed, data or length is wrong   */
  uint8_t  missed;     /**< 1: no start was found for it                  */
} dp_frame_truth_row_t;

/** @brief How the frames came out, and what could not be told. */
typedef struct
{
  size_t good;     /**< arrived, with the right data                      */
  size_t bad;      /**< found, and its check failed                       */
  size_t wrong;    /**< its check passed, and data or length is wrong     */
  size_t missed;   /**< sent, and never found                             */
  size_t unplaced; /**< passed its check, and fits nothing that was sent  */
  size_t gaps;     /**< times the number of missed frames could not be
                        told                                              */
  size_t waiting;  /**< in the list, and not decided yet                  */
} dp_frame_truth_counts_t;

/** @brief Internal. */
typedef struct dp_frame_truth dp_frame_truth_t;

/**
 * @brief Create with nothing to compare with.
 * @param g  what the owner answers; copied, and its `ctx` is not looked into.
 * @return the part; free it with dp_frame_truth_destroy().
 */
dp_frame_truth_t *dp_frame_truth_create (const dp_frame_truth_geometry_t *g);

/**
 * @brief Release it.
 * @param t  the part; may be NULL.
 */
void dp_frame_truth_destroy (dp_frame_truth_t *t);

/**
 * @brief The data of the next frame sent.
 * @param t     the part.
 * @param data  its bits, one per element; copied.
 * @param n     how many.
 * @return NULL, or a static sentence that says why it is refused.
 */
const char *dp_frame_truth_add (dp_frame_truth_t *t, const uint8_t *data,
                                size_t n);

/**
 * @brief The data of all frames is a PN sequence.
 * @param t       the part.
 * @param length  of its register, 2 to 62 bits.
 * @param poly    the polynomial, as dp_pn_create() takes it; 0: the
 *                library's for that length.
 * @return NULL, or a static sentence that says why it is refused.
 */
const char *dp_frame_truth_set_pn (dp_frame_truth_t *t, uint32_t length,
                                   uint64_t poly);

/**
 * @brief A start whose bits are all in. Starts come in stream order.
 * @param t      the part.
 * @param s      the start.
 * @param later  the places of the markers after it that may be frames.
 * @param n      how many.
 */
void dp_frame_truth_start (dp_frame_truth_t             *t,
                           const dp_frame_truth_start_t *s,
                           const uint64_t *later, size_t n);

/**
 * @brief The stream breaks here: what comes next does not follow on.
 * @param t  the part.
 */
void dp_frame_truth_break (dp_frame_truth_t *t);

/**
 * @brief Forget the rows given out so far; the counts stay.
 * @param t  the part.
 */
void dp_frame_truth_clear_rows (dp_frame_truth_t *t);

/**
 * @brief The rows since dp_frame_truth_clear_rows().
 * @param t       the part.
 * @param[out] n  how many.
 * @return the first; valid until the next start or clearing.
 */
const dp_frame_truth_row_t *dp_frame_truth_rows (const dp_frame_truth_t *t,
                                                 size_t                 *n);

/**
 * @brief The counts.
 * @param t  the part.
 * @return how the sent frames came out.
 */
dp_frame_truth_counts_t dp_frame_truth_counts (const dp_frame_truth_t *t);

/**
 * @brief The data bits compared.
 * @param t           the part.
 * @param[out] wrong  how many were wrong.
 * @param[out] bits   how many there were.
 */
void dp_frame_truth_bits (const dp_frame_truth_t *t, uint64_t *wrong,
                          uint64_t *bits);

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_TRUTH_H */

/**
 * @file frame_reader_private.h
 * @brief A frame reader inside a receiver: push a few bits at a time and
 *        gather the frames of a whole call.
 *
 * dp_frame_reader_push() keeps the frames of one push. A receiver demodulates
 * a code period at a time, so it pushes many times in one call of its own and
 * wants the frames of all of them. For the library's receivers only: no
 * caller is promised these.
 */
#ifndef DP_FRAME_READER_PRIVATE_H
#define DP_FRAME_READER_PRIVATE_H

#include "doppler/frame_reader/frame_reader_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief dp_frame_reader_push(), with the rows of earlier pushes kept: its
 *        own come after them.
 * @param state  the reader.
 * @param bits   hard bits, one per element.
 * @param n      how many.
 * @return frames given out by this call.
 */
size_t dp__frame_reader_push_on (dp_frame_reader_state_t *state,
                                 const uint8_t *bits, size_t n);

/**
 * @brief Drop the rows gathered so far, and the bits that go with them.
 * @param state  the reader.
 */
void dp__frame_reader_drop_rows (dp_frame_reader_state_t *state);

/**
 * @brief The signal is lost: dp_frame_reader_end(), with a frame under way
 *        counted as bad. It was sent and did not arrive.
 *
 * Its length has been read, or all frames have one length; and no fixed field
 * that has come in is wrong.
 *
 * @param state  the reader.
 */
void dp__frame_reader_lost (dp_frame_reader_state_t *state);

/** How many failed frames of one push are kept with their bits: the newest. */
#define DP__FRAME_READER_BAD 16u

/** One frame of the last push, as a live view lists it. */
typedef struct
{
  uint64_t number; /**< counted from creation, reset() or set_state(), in the
                        order they were decided, from 1 */
  uint64_t at;     /**< the marker's first bit, as in dp_frame_reader_row_t */
  const uint8_t *bits; /**< the frame in the description's layout, a bit each;
                            NULL for a failed one with 16 newer ones */
  size_t n_bits;       /**< how many. Fewer than the frame has when the signal
                            was lost in it */
  size_t lead;         /**< of them ahead of the marker */
  int    check;        /**< 1 passed, 0 failed, -1 it has none */
} dp__frame_told_t;

/**
 * @brief How many frames dp__frame_reader_told() has numbered so far.
 * @param state  the reader.
 * @return the newest one's number, or 0.
 */
uint64_t dp__frame_reader_told_last (const dp_frame_reader_state_t *state);

/**
 * @brief How often that number has started again from 0.
 *
 * It does with reset() and set_state(). The number alone doesn't show it: by
 * the next look it can be as large as before, or larger.
 *
 * @param state  the reader.
 * @return 0 from creation on, and one more each time.
 */
uint64_t dp__frame_reader_told_starts (const dp_frame_reader_state_t *state);

/**
 * @brief A frame of the last push, a failed one too.
 *
 * dp_frame_reader_frames() has those that passed or have no check. Here are
 * also those that were counted as bad, each at the moment it is counted: when
 * the longest frame from its start on would have ended. So it can come after
 * a frame that started later; `at` has the order on the air.
 *
 * @param state  the reader.
 * @param i      which one, from 0.
 * @param out    receives it; its bits are valid until the next push.
 * @return 1, or 0 when the last push had no such frame.
 */
int dp__frame_reader_told (const dp_frame_reader_state_t *state, size_t i,
                           dp__frame_told_t *out);

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_READER_PRIVATE_H */

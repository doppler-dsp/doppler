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

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_READER_PRIVATE_H */

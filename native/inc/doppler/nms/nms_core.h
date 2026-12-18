/**
 * @file nms_core.h
 * @brief Streaming 1-D non-maximum suppression with a per-sample floor.
 *
 * A sample @c c is a **peak** of a stream when it is above the floor, no NaN
 * lies within @c W samples of it, and it is the first maximum of its
 * neighbourhood: it beats every above-floor sample to its left within @c W
 * and is at least as large as every one to its right. The object emits each
 * peak @c W samples after it arrives, because the right-hand neighbours must
 * be seen before a centre can be confirmed. The full definition, its tie rule
 * and its NaN rule are in docs/design/detection-nms.md, section 2.
 *
 * The implementation keeps a monotonic deque of above-floor samples, so each
 * sample costs amortised O(1) and the state is 12 * (2W+1) bytes, fixed at
 * create time. Output is written into caller buffers; a call whose buffer
 * cannot hold its bound is refused with SIZE_MAX and consumes nothing.
 *
 * Example -- the plateau rule at W = 1 emits the first of two equal maxima:
 *
 * @code{.c}
 * dp_nms_state_t *s = dp_nms_create(1, -INFINITY);
 * float  x[5] = { 5, 7, 7, 7, 3 };
 * uint64_t idx[8];
 * float    val[8];
 * size_t   n = dp_nms_update(s, x, 5, idx, val, 8);
 * n += dp_nms_flush(s, idx + n, val + n, 8 - n);
 * // n == 1, idx[0] == 1, val[0] == 7
 * dp_nms_destroy(s);
 * @endcode
 */
#ifndef DP_NMS_CORE_H
#define DP_NMS_CORE_H

#include <stddef.h>
#include <stdint.h>

#include "doppler/dp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** FourCC tag ("NMS_") stamped in a state blob's header. */
#define NMS_STATE_MAGIC DP_FOURCC ('N', 'M', 'S', '_')
/** Layout version of the NMS state blob; see dp_nms_state_bytes(). */
#define NMS_STATE_VERSION 1u

/** Opaque streaming NMS state. */
typedef struct dp_nms_state dp_nms_state_t;

/**
 * @brief Create an NMS object with half-width @p half_width and @p floor.
 *
 * @param half_width  W, the number of samples on each side of a centre that
 *                    take part in its decision. Zero is valid: every
 *                    above-floor sample is a peak, with no latency.
 * @param floor       Samples at or below this value are never peaks and are
 *                    not compared. Pass @c -INFINITY for pure NMS.
 * @return The object, or @c NULL when the deque would not fit in PTRDIFF_MAX
 *         bytes (12 * (2W+1)), or when storage cannot be allocated.
 */
dp_nms_state_t *dp_nms_create (size_t half_width, float floor);

/** @brief Free an object. A @c NULL argument is a no-op. */
void dp_nms_destroy (dp_nms_state_t *s);

/**
 * @brief Restart the stream at absolute index 0, keeping the floor and W.
 *
 * Clears the window, forgets any NaN, and resets the index counter.
 *
 * Examples
 * --------
 * >>> nms = NMS(half_width=1, floor=4.0)
 * >>> idx, val = nms.update((1.0, 9.0, 1.0))
 * >>> idx.item(0)
 * 1
 * >>> nms.reset()
 * >>> idx, val = nms.update((1.0, 9.0, 1.0))
 * >>> idx.item(0)
 * 1
 */
void dp_nms_reset (dp_nms_state_t *s);

/**
 * @brief Feed @p n samples and emit the peaks they confirm.
 *
 * Each call decides @p n centres (or fewer, while the stream is shorter
 * than W+1), so it emits at most @c ceil(n/(W+1)) peaks. Peaks are written
 * in index order.
 *
 * @param s        The object.
 * @param x        @p n samples; read once.
 * @param n        Number of samples.
 * @param out_idx  Absolute index of each emitted peak.
 * @param out_val  Value of each emitted peak.
 * @param max_out  Capacity of @p out_idx and @p out_val.
 * @return The peaks are written to @p out_idx and @p out_val. The return
 *         value is their count, or @c SIZE_MAX if @p max_out is below
 *         @c ceil(n/(W+1)). A refusal consumes nothing and writes nothing;
 *         retry with a larger buffer and get the same output.
 */
size_t dp_nms_update (dp_nms_state_t *s, const float *x, size_t n,
                          uint64_t *out_idx, float *out_val, size_t max_out);

/**
 * @brief Confirm the trailing centres with no samples to their right.
 *
 * Decides the last W centres (fewer if the stream is shorter), then leaves
 * the object open: the window is empty, the index keeps running, and samples
 * after the flush have no left neighbours, as at stream start. A second
 * flush emits nothing.
 *
 * @param s        The object.
 * @param out_idx  Absolute index of each emitted peak.
 * @param out_val  Value of each emitted peak.
 * @param max_out  Capacity of @p out_idx and @p out_val.
 * @return The peaks are written to @p out_idx and @p out_val, at most one
 *         for W >= 1 and none for W = 0. The return value is their count, or
 *         @c SIZE_MAX if @p max_out is below that bound.
 */
size_t dp_nms_flush (dp_nms_state_t *s, uint64_t *out_idx,
                         float *out_val, size_t max_out);

/**
 * @brief Set the floor, applied to samples that arrive after this call.
 *
 * Samples already consumed keep the decision they were given. This is exact:
 * a centre's status depends only on the floor in force for each sample of
 * its window at the time that sample arrived.
 */
void dp_nms_set_floor (dp_nms_state_t *s, float floor);

/** @brief The current floor. */
float dp_nms_get_floor (const dp_nms_state_t *s);

/** @brief The half-width W the object was created with. */
size_t dp_nms_get_half_width (const dp_nms_state_t *s);

/**
 * @brief The most peaks an @c update of @p n_in samples can emit.
 *
 * Two peaks are at least W+1 apart, so @c ceil(n_in/(W+1)) for this
 * object's W. Size the output buffers with this: a buffer of this length
 * can never be refused.
 */
size_t dp_nms_update_max_out (const dp_nms_state_t *s, size_t n_in);

/**
 * @brief The most peaks a @c flush can emit: one for W >= 1, none for W = 0.
 *
 * Size the flush output buffers with this, as for @c dp_nms_update_max_out.
 */
size_t dp_nms_flush_max_out (const dp_nms_state_t *s);

/**
 * @brief The size of the state blob for this object's current contents.
 *
 * The blob is the standard header, then W and the floor, then the live
 * deque entries front to back (index and value), then the window counters
 * and the NaN record. Its length depends on how many entries the deque
 * holds, so ask again after each call; the ring position is not stored,
 * because a restored deque starts at slot 0.
 *
 * The floor is in the blob because set_floor() changes what the next sample
 * means; W is not restored into a different object, and a blob for another
 * W is refused by dp_nms_set_state().
 */
size_t dp_nms_state_bytes (const dp_nms_state_t *s);

/**
 * @brief Write the object's state into @p blob, which must hold
 *        dp_nms_state_bytes(s) bytes.
 *
 * A stream split anywhere, saved here and restored into a new object with
 * dp_nms_set_state(), emits the same peaks as the unsplit stream.
 */
void dp_nms_get_state (const dp_nms_state_t *s, void *blob);

/**
 * @brief Restore the object from @p blob, a blob from dp_nms_get_state() of
 *        an object with the same W.
 *
 * Every field is checked before any is written: the magic, version and
 * endian, the entry count against the object's capacity and the header's
 * size, the W, the window counters, the entries' order, values and window,
 * and the NaN record. A blob that fails any check returns @c DP_ERR_INVALID
 * and leaves the object as it was.
 *
 * @return @c DP_OK, or @c DP_ERR_INVALID.
 */
int dp_nms_set_state (dp_nms_state_t *s, const void *blob);
#ifdef __cplusplus
}
#endif

#endif /* DP_NMS_CORE_H */

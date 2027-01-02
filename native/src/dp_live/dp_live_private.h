/**
 * @file dp_live_private.h
 * @brief Where a live view's message is: one block of memory, mapped from a
 *        file when one can be had. Shared by the two sources of dp_live and
 *        by its test; nothing here is installed.
 */
#ifndef DP_LIVE_PRIVATE_H
#define DP_LIVE_PRIVATE_H

#include "doppler/dp_live/dp_live_core.h"
#include "doppler/frame_reader/frame_reader_private.h"
#include "doppler/wfm/wfm_frame.h"
#include <stddef.h>
#include <stdint.h>

/** The block: also the size of the file. */
#define DP_LIVE_BLOCK_BYTES (1u << 20)

/** The file's first bytes: "DPLIVE", and two that are zero. */
#define DP_LIVE_MARK 0x000045564C495044ULL
/** How the file is laid out. */
#define DP_LIVE_LAYOUT 1ULL

/** The block's words. Every one is read and written whole (dp_live_core.c),
 *  because another program, or another thread, looks at them meanwhile. */
enum
{
  DP_LIVE_W_MARK   = 0, /* DP_LIVE_MARK, from the file's making on      */
  DP_LIVE_W_LAYOUT = 1, /* DP_LIVE_LAYOUT                                */
  DP_LIVE_W_COUNT  = 2, /* odd while a message is being written          */
  DP_LIVE_W_BYTES  = 3, /* the message's length                          */
  DP_LIVE_W_DATA   = 8  /* the message, from byte 64 on                  */
};

/** One block and what holds it. All zero is "none". */
typedef struct
{
  uint64_t *word;   /**< The block. */
  void     *handle; /**< The mapping's (buffer.h). */
  int       mapped; /**< Whether it is a file's, or else plain memory. */
  char     *path;   /**< The file's path, NULL for plain memory. */
#ifdef _WIN32
  void *lock; /**< The handle that holds the writer's place. */
#else
  int lock; /**< The descriptor that holds the writer's place. */
#endif
  int locked; /**< Whether `lock` does. */
} dp_live_place_t;

/**
 * Open the block at `where`, as a writer or as a viewer.
 *
 * @param p       Receives the place.
 * @param where   As dp_live_create() takes it.
 * @param writer  1 to write, 0 to read.
 * @param say     Receives a sentence when it can't.
 * @param n_say   Its size.
 * @param bad     Then 1 when `where` itself is at fault, and 0 when the file
 *                is.
 * @return 0 and a mapped block, or -1.
 */
int dp__live_place_open (dp_live_place_t *p, const char *where, int writer,
                         char *say, size_t n_say, int *bad);

/**
 * Give the block back, and a writer's place with it.
 *
 * @param p  The place.
 */
void dp__live_place_close (dp_live_place_t *p);

/* What a receiver's own file needs beside the public calls (dp_live_core.c).
 */

/**
 * dp_live_create() that prints nothing.
 *
 * @param where  As dp_live_create() takes it.
 * @param why    On NULL, receives a static sentence; may be NULL.
 *               dp_live_problem() has what is wrong later.
 * @return The live view, or NULL.
 */
dp_live_t *dp__live_create_why (const char *where, const char **why);

/**
 * @brief Whether the next message is due.
 *
 * For values that take time to work out: set them only when this is 1. A
 * message that falls due after this said 0 waits for the next
 * dp_live_send(), so none goes out with values left from the one before.
 *
 * @param live  The live view, or an item. Must be non-NULL.
 * @return 1, or 0: not yet, or a view from dp_live_open().
 */
int dp__live_due (dp_live_t *live);

/**
 * @brief Add a reading to a value that is sent as a mean.
 *
 * A message has the mean of the readings since the message before. A reading
 * that is not finite says there is no value: the mean is `null`, and the
 * next finite one starts it afresh. With no new reading the last mean stays.
 *
 * @param at       The live view, or an item. Must be non-NULL.
 * @param name     Its name, as for dp_live_set().
 * @param reading  The reading.
 * @return As dp_live_set().
 */
int dp__live_set_mean (dp_live_t *at, const char *name, double reading);

/**
 * @brief Set a received frame's fields: `frame.<field>` and `frame.octets`.
 *
 * A field of up to 32 bits is a number, most significant bit first. A longer
 * one is a text in hexadecimal, with zeros put in front where its bits are
 * not a whole number of digits. A field without a name is left out.
 * `frame.octets` is what the frame's length field counts, and the whole
 * frame where it has none.
 *
 * @param at      The live view, or an item. Must be non-NULL.
 * @param frame   The frame's description. Must be non-NULL.
 * @param bits    The frame as received, in the description's layout, a bit
 *                each, such as dp_frame_reader_frame_bits() gives; NULL sets
 *                every one of these values to `null`.
 * @param n_bits  How many.
 * @return DP_OK; DP_ERR_INVALID, with every one of them `null`, when
 *         @p bits is no frame of that description; else as dp_live_set().
 */
int dp__live_set_frame (dp_live_t *at, const dp_wfm_frame_desc_t *frame,
                        const uint8_t *bits, size_t n_bits);

/** How many frames of a receiver are listed: its newest. */
#define DP_LIVE_FRAMES 16u

/** What the lists of all items together may take of a message. With more
 *  receivers, or longer frames, than that holds, each list is shorter, and
 *  has at least its newest frame. */
#define DP_LIVE_FRAMES_BYTES (DP_LIVE_MAX_BYTES / 2u)

/**
 * @brief List the frames of a reader's last push: `frames`.
 *
 * `frames.total` counts them all, and `frames.rows` is the newest
 * @ref DP_LIVE_FRAMES, newest first, in the order they were on the air. A row
 * has `number`, its place among them all from 1; `check`, "ok", "bad" or
 * `null` without one; `seq`, when the frame has a field of that name with up
 * to 32 bits; and `bits`, in hexadecimal from the marker to the frame's end.
 *
 * A failed frame is known later than the good one behind it. It goes in at
 * its own place, and the numbers of those after it go up by one.
 *
 * Calling it again after the same push adds nothing. A reader that was reset
 * starts a new list. A message is no larger for a frame than its row, which
 * is made here, once.
 *
 * @param at      The live view, or an item. Must be non-NULL.
 * @param reader  The receiver's; NULL for one that reads no frames, whose
 *                `frames` is `null`.
 * @return DP_OK; DP_ERR_INVALID when the program has a value named `frames`;
 *         DP_ERR_MEMORY.
 */
int dp__live_list_frames (dp_live_t                     *at,
                          const dp_frame_reader_state_t *reader);

/**
 * dp_live_send() without waiting for its time.
 *
 * @param live  The sender's own view.
 * @return As dp_live_send().
 */
int dp__live_send_now (dp_live_t *live);

/**
 * Put a message in the block. One writer.
 *
 * @param w        The block.
 * @param message  The message, in whole words.
 * @param bytes    Its length.
 */
void dp__live_block_write (uint64_t *w, const uint64_t *message, size_t bytes);

/**
 * Copy the block's message from byte `from` on.
 *
 * @param w     The block.
 * @param from  The first byte wanted.
 * @param out   Receives the bytes.
 * @param room  How many it holds.
 * @return Bytes copied; 0 when there is no message, when it was being written,
 *         or when it is larger than `room`.
 */
size_t dp__live_block_read (const uint64_t *w, size_t from, void *out,
                            size_t room);

#endif /* DP_LIVE_PRIVATE_H */

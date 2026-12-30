/**
 * @file frame_reader_core.h
 * @brief Frames out of a stream of bits, found by a frame description.
 *
 * The receive side of a description (`doppler/wfm/wfm_frame.h`). Push the
 * bits a demodulator or a Viterbi decides, in pieces of any size, and each
 * frame comes out with its last bit: found by its marker in either polarity,
 * its length read from its own length field, its stages undone, its check
 * made.
 *
 * ## What it does with a stream
 *
 * - It looks for the marker at every bit, and follows every start it finds on
 *   its own. A false start holds nothing up, and data may hold the marker as
 *   often as it likes.
 * - A start with a length no frame has, or with a wrong fixed field
 *   (dp_wfm_frame_set_fixed()), is no frame. The marker is left out of that:
 *   the errors it may have are `max_errors`.
 * - A frame whose check fails is not given out. It counts as bad if it starts
 *   in no good frame, and of two that overlap the earlier counts.
 * - A frame that starts inside a good one already given out is dropped. A
 *   whole frame carried in another one's data ends first, so both come out:
 *   look at its identifier before acting on a frame.
 *
 * How the stream is cut into calls changes nothing.
 *
 * ## Where a frame is
 *
 * `at` counts the bits pushed since creation or dp_frame_reader_reset(), and
 * goes on over dp_frame_reader_end() and over a saved state. So for frames
 * that follow each other, `at` less the previous row's `at` plus `n_bits` is
 * 0, and a bit lost or gained on the way shows there.
 *
 * ## Rates
 *
 * The counts are those of one `FrameMeter` inside, and need no truth. A frame
 * whose marker was missed, or whose length was damaged into one no frame has,
 * is not seen and not counted, so dp_frame_reader_fer() reads low on a weak
 * signal.
 *
 * On a test bench say what is sent, with dp_frame_reader_set_truth_pn() or
 * dp_frame_reader_add_truth(). dp_frame_reader_true_fer() and
 * dp_frame_reader_true_ber() then compare each frame with it.
 *
 * dp_frame_reader_ber() needs no truth either: it is the share of wrong bits
 * among those that every frame has ahead of its marker.
 *
 * @see docs/design/async-receiver-frame.md
 */
#ifndef DP_FRAME_READER_CORE_H
#define DP_FRAME_READER_CORE_H

#include "doppler/ber/ber_core.h"
#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/frame_meter/frame_meter_core.h"
#include "doppler/frame_reader/frame_truth.h"
#include "doppler/wfm/wfm_frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Envelope magic ("FRRD") identifying a FrameReader state blob. */
#define DP_FRAME_READER_STATE_MAGIC DP_FOURCC ('F', 'R', 'R', 'D')
/** @brief Layout version of the FrameReader state blob. */
#define DP_FRAME_READER_STATE_VERSION 2u
/** @brief Bits compared at a time by dp_frame_reader_ber(). */
#define DP_FRAME_READER_BER_PIECE 64u
/** @brief How often a piece of random bits passes for one of the known ones,
 *         at most. */
#define DP_FRAME_READER_BER_PFA 1e-6

/** @brief One frame given out by dp_frame_reader_push(). */
typedef struct
{
  uint64_t at;        /**< the marker's first bit, counted from creation
                           or reset()                                    */
  uint64_t n_bits;    /**< bits in the frame as described, the fields ahead
                           of the marker included                        */
  uint64_t data_bits; /**< bits in its data field, 0 without one         */
  uint32_t checked;   /**< stages undone, as FrameCheck has it           */
  uint32_t units;     /**< checks made: one a CRC, one a codeword;
                           0 when nothing in the frame can be checked    */
  uint32_t ok;        /**< checks that came out good                     */
  uint32_t corrected; /**< codewords that needed and received repair     */
  uint32_t symbols;   /**< symbol errors repaired: margin being spent    */
  uint8_t  inverted;  /**< the stream was complemented there             */
  uint8_t  passed;    /**< 1 when its check passed; 0 when it has none   */
} dp_frame_reader_row_t;

/** @brief Internal: one marker found, and what became of it. */
struct dp_frame_reader_start;

/** @brief Frame reader. Allocate with dp_frame_reader_create(). */
typedef struct
{
  dp_wfm_frame_desc_t d;    /**< the frame, without a convolutional stage  */
  dp_wfm_frame_ops_t  ops;  /**< the kernels its stages are undone with    */
  uint8_t            *marker;   /**< config: the marker's bits             */
  size_t              n_marker; /**< config: its length                    */
  int                 max_errors; /**< config: errors allowed in it        */
  int                 count;    /**< config: the length field, or -1       */
  int                 data;     /**< config: the data field, or -1         */
  size_t              lead;     /**< config: bits ahead of the marker      */
  size_t              shortest; /**< config: shortest frame, marker on     */
  size_t              longest;  /**< config: longest frame, marker on      */
  uint8_t            *given;    /**< config: bits ahead of the marker, then
                                     those of the fixed fields             */
  size_t              n_given;  /**< config: how many                      */
  int piece_errors[DP_FRAME_READER_BER_PIECE]; /**< config: errors a piece of
                                     64, 65, ... bits may have             */
  size_t              given_off[DP_WFM_FRAME_MAX_FIELDS]; /**< by field    */

  dp_frame_meter_state_t *meter; /**< running: the counts                  */
  uint64_t since; /**< running: the first bit after the last end()         */
  uint64_t                ber_errors; /**< running: known bits wrong       */
  uint64_t                ber_bits;   /**< running: known bits compared    */
  uint8_t                *store; /**< running: the last bits, 2 x longest
                                      and the lead                         */
  size_t                  held;  /**< running: how many are held           */
  uint64_t                at;    /**< running: bits pushed since reset     */
  uint64_t good_end; /**< running: end of the furthest good frame whose
                          start has left the store                         */
  uint64_t bad_end;  /**< running: the same for a counted bad one          */

  struct dp_frame_reader_start *start;     /**< derived: starts in the store */
  size_t                        n_start;   /**< derived: how many          */
  size_t                        cap_start; /**< allocated                  */
  uint8_t                      *work;      /**< scratch: one frame         */
  dp_frame_truth_t *truth; /**< running: what was sent, NULL when not known;
                                not in the saved state                     */
  int known_missing; /**< running, for `truth`: a good frame has shown that
                          this stream comes without the known bits          */
  dp_frame_reader_row_t        *row;       /**< output: the last push's    */
  size_t                        n_row;     /**< output: how many           */
  size_t                        cap_row;   /**< allocated                  */
  size_t *where; /**< output: a row's bits and its data in `out`, in pairs */
  size_t  cap_where; /**< allocated                                        */
  uint8_t                      *out;       /**< output: their bits         */
  size_t                        n_out;     /**< output: how many           */
  size_t                        cap_out;   /**< allocated                  */
} dp_frame_reader_state_t;

/**
 * @brief Create a reader for one frame description.
 *
 * Push bits, and each frame comes out with its last one: found by its
 * marker in either polarity, cut to the length its own header gives, its
 * stages undone and its check made. No block size to choose, and nothing to
 * line up.
 *
 * The description is the transmitter's own. With a length field
 * (dp_wfm_frame_set_count()) each frame may have another length; without one
 * all have the described length. A description whose last stage is a
 * convolutional code is taken without that stage: undo it first, with a
 * `Viterbi`, and push what comes out. Its last stage is then not counted in
 * `checked`.
 *
 * @param frame          the description; copied, so it need not outlive the
 *                       call.
 * @param max_errors     errors allowed in the marker. -1 works it out: the
 *                       fewest at which the marker is found as surely as
 *                       CCSDS 231.0-B-4's, which may have one error in 16
 *                       bits. It starts at most once in 1,928 bits of random
 *                       data, a longer marker far less often
 *                       (dp_syncword_marker_errors()). The property of the
 *                       same name shows the number used.
 * @param target_errors  bad frames to count before `enough`; 0 takes the
 *                       `FrameMeter` default.
 * @param conf           confidence of the interval; 0 takes its default.
 * @param why            on refusal, receives a static sentence; may be NULL.
 * @return the reader (free it with dp_frame_reader_destroy()), or NULL with
 *         @p why set: a description with no marker
 *         (dp_wfm_frame_desc_marker()), a marker too short or too much like
 *         itself with @p max_errors negative, a @p max_errors of half the
 *         marker or more, a length field behind the data or under a stage
 *         other than a CRC, a longest frame that does not lay out, or
 *         @p conf outside (0, 1).
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> rng = np.random.default_rng(1)
 * >>> data = [rng.integers(0, 2, 8 * k, np.uint8) for k in (3, 40, 7)]
 * >>> sent = [Ccsds415Frame(d.size // 8).bits(d) for d in data]
 * >>> reader = FrameReader(Ccsds415Frame(1))    # it reads every length
 * >>> reader.push(np.concatenate(sent))
 * 3
 * >>> reader.frames()["data_bits"].tolist()
 * [24, 320, 56]
 * >>> bool(np.array_equal(reader.frame_data(1), data[1]))
 * True
 * @endcode
 */
dp_frame_reader_state_t *
dp_frame_reader_create (const dp_wfm_frame_desc_t *frame, int max_errors,
                        size_t target_errors, double conf, const char **why);

/**
 * @brief Release the reader.
 * @param state  the reader; may be NULL.
 */
void dp_frame_reader_destroy (dp_frame_reader_state_t *state);

/**
 * @brief Forget the stream, the counts and what was sent; the description
 * stays.
 * @param state  the reader.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2)
 * >>> reader = FrameReader(sent)
 * >>> reader.push(sent.bits(np.zeros(16, np.uint8)))
 * 1
 * >>> reader.reset()
 * >>> reader.good_frames
 * 0
 * @endcode
 */
void dp_frame_reader_reset (dp_frame_reader_state_t *state);

/**
 * @brief Push the next bits of the stream, any number of them.
 *
 * Every frame whose last bit is among them is ready afterwards:
 * dp_frame_reader_frames() describes them, dp_frame_reader_frame_data() and
 * dp_frame_reader_frame_bits() give their bits.
 *
 * @param state  the reader.
 * @param bits   hard bits, one per element; the lowest bit of each is read.
 * @param n      how many.
 * @return frames given out by this call.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2)
 * >>> bits = sent.bits(np.zeros(16, np.uint8))
 * >>> reader = FrameReader(sent)
 * >>> reader.push(bits[:-1])             # its last bit is not in yet
 * 0
 * >>> reader.push(1 - bits[-1:])         # the wrong one: a bad frame
 * 0
 * >>> reader.push(1 - bits)              # complemented, and good
 * 1
 * >>> reader.frames()["inverted"].tolist()
 * [1]
 * @endcode
 */
size_t dp_frame_reader_push (dp_frame_reader_state_t *state,
                             const uint8_t *bits, size_t n);

/**
 * @brief The stream ends here, or a receiver has let go of it.
 *
 * A frame under way counts as bad, by the same rule as any other: its length
 * has been read, or all frames have one length. What is pushed next is a new
 * stream; `at` goes on counting. The rows of the last push stay.
 *
 * @param state  the reader.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2)
 * >>> reader = FrameReader(sent)
 * >>> reader.push(sent.bits(np.zeros(16, np.uint8))[:-1])
 * 0
 * >>> reader.end()                       # one bit short, for good
 * >>> reader.bad_frames
 * 1
 * @endcode
 */
void dp_frame_reader_end (dp_frame_reader_state_t *state);

/**
 * @brief Rows dp_frame_reader_frames() has ready.
 * @param state  the reader.
 * @return the number of rows.
 */
size_t dp_frame_reader_frames_max_out (const dp_frame_reader_state_t *state);

/**
 * @brief The frames the last push() gave out, one row each, in the order
 * they ended.
 *
 * `corrected` and `symbols` say how much a block code (Reed-Solomon or
 * BCH, which corrects one error a codeword) had to repair. They
 * rise before frames are lost, which `passed` alone does not show.
 *
 * @param state    the reader.
 * @param n        ignored: every row is returned.
 * @param out      receives the rows.
 * @param max_out  capacity of @p out in rows.
 * @return rows written. They are valid until the next push(), reset() or
 *         set_state().
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2)
 * >>> reader = FrameReader(sent)
 * >>> reader.push(np.tile(sent.bits(np.zeros(16, np.uint8)), 3))
 * 3
 * >>> f = reader.frames()
 * >>> f["passed"].tolist()
 * [1, 1, 1]
 * >>> f["at"].tolist()                   # 403 bits stand ahead of a marker
 * [403, 894, 1385]
 * >>> (f["at"][1:] - (f["at"] + f["n_bits"])[:-1]).tolist()    # no slip
 * [0, 0]
 * @endcode
 */
size_t dp_frame_reader_frames (const dp_frame_reader_state_t *state, size_t n,
                               dp_frame_reader_row_t *out, size_t max_out);

/**
 * @brief Room for any frame of the last push, in bits.
 * @param state  the reader.
 * @return the length of the longest.
 */
size_t dp_frame_reader_frame_bits_max_out (const dp_frame_reader_state_t *state);

/**
 * @brief The whole frame, decoded, in the description's own layout.
 *
 * In the described polarity, with its stages undone and its errors repaired,
 * so it is ready for `read_field()` and must not go through `check()` or
 * `deframe()` again. The fields ahead of the marker were not looked at: their
 * bits are the description's, not the stream's.
 *
 * @param state    the reader.
 * @param i        the frame's row in dp_frame_reader_frames().
 * @param out      receives the bits, one per byte.
 * @param max_out  capacity of @p out.
 * @param why      on refusal, receives a static sentence; may be NULL.
 * @return bits written, or 0 with @p why set: the last push gave out no such
 *         frame, or @p out is too short.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2, scid=7)
 * >>> reader = FrameReader(Ccsds415Frame(2))
 * >>> reader.push(sent.bits(np.zeros(16, np.uint8)))
 * 1
 * >>> sent.read_field(reader.frame_bits(0), "scid")
 * 7
 * @endcode
 */
size_t dp_frame_reader_frame_bits (const dp_frame_reader_state_t *state,
                                   size_t i,
                                   uint8_t *out, size_t max_out,
                                   const char **why);

/**
 * @brief Room for the data of any frame of the last push, in bits.
 * @param state  the reader.
 * @return the length of the longest.
 */
size_t dp_frame_reader_frame_data_max_out (const dp_frame_reader_state_t *state);

/**
 * @brief A frame's payload: the bits of its data field, decoded.
 *
 * @param state    the reader.
 * @param i        the frame's row in dp_frame_reader_frames().
 * @param out      receives the bits, one per byte.
 * @param max_out  capacity of @p out.
 * @param why      on refusal, receives a static sentence; may be NULL.
 * @return bits written, or 0 with @p why set: the last push gave out no such
 *         frame, the description has no data field, or @p out is too short.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(1)
 * >>> reader = FrameReader(sent)
 * >>> reader.push(sent.bits(np.array([0, 1, 0, 0, 0, 0, 0, 1], np.uint8)))
 * 1
 * >>> np.packbits(reader.frame_data(0)).tobytes()
 * b'A'
 * @endcode
 */
size_t dp_frame_reader_frame_data (const dp_frame_reader_state_t *state,
                                   size_t i,
                                   uint8_t *out, size_t max_out,
                                   const char **why);

/**
 * @brief Frame error rate of the frames found, with its exact interval.
 *
 * Bad frames over all those counted, without knowing what was sent. A frame
 * whose marker was missed, or whose length was damaged into one no frame has,
 * is not among them, and a damaged length can cover bad frames behind it. So
 * the true rate is higher, most of all for short frames on a weak signal: for
 * CCSDS 415 frames of 8 octets one behind the other this reads 43 % low at an
 * Es/N0 of 4 dB, for 64 octets or more at most 2 %
 * (`native/validation/frame_reader_rates.c`).
 *
 * The interval covers chance alone, not the frames the reader cannot see. For
 * short frames on a weak signal take the rate as a lower bound: there it was
 * 0.32 where 0.56 were lost. A frame with no check is not counted, so with
 * a description that has none the interval stays 0 to 1. If you know how many frames were sent, that
 * number less `good_frames` is the exact count of those lost.
 *
 * @param state  the reader.
 * @return the rate with its interval, as dp_frame_meter_fer() gives it.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2)
 * >>> stream = np.tile(sent.bits(np.zeros(16, np.uint8)), 50)
 * >>> stream[-20] ^= 1                   # one bit wrong in the last frame
 * >>> reader = FrameReader(sent)
 * >>> reader.push(stream)
 * 49
 * >>> reader.end()
 * >>> reader.fer().p_hat
 * 0.02
 * @endcode
 */
dp_rate_interval_t dp_frame_reader_fer (const dp_frame_reader_state_t *state);

/**
 * @brief Bit error rate of the stream, from the bits everyone knows.
 *
 * Each frame that is given out or counted as bad has its known bits compared:
 * those the description puts ahead of the marker. On a CCSDS 415 link they are
 * the gap and the acquisition sequence, 403 a frame. So it needs no truth and
 * works on a live signal, and 100 errors take about 30 frames at an Es/N0 of
 * 4 dB and 1,300 at 8 dB.
 *
 * The bits are compared in pieces of 64, from the marker back. A piece with
 * more errors than random bits have once in a million times (12 of 64) ends
 * the run, and the piece before it is left out too, since the run may begin
 * inside it. Where a good frame ends inside the run or right ahead of it, the
 * run begins with that frame's last bit and nothing is left out. So the bits
 * compared differ from frame to frame: a 415 frame gives 403 behind a good
 * one, and 320 when it is the first or the one ahead of it was lost.
 *
 * - With fewer than 64 known bits ahead of the marker there is no estimate:
 *   `symbols` stays 0 and `p_hat` is NaN, never 0.
 * - It is the rate of the bits pushed. Behind a Viterbi that is the rate after
 *   decoding, whose errors come in bursts, so the interval is too narrow. With
 *   a Reed-Solomon code it is the rate before decoding.
 * - It sees the frames that were found. In a fade those are the better ones,
 *   so it reads low there. It also reads low when more than 1 bit in 20 is
 *   wrong.
 *
 * @param state  the reader.
 * @return the rate with its interval, at the `conf` the reader was made with:
 *         `errors` known bits wrong of `symbols` compared.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(2)
 * >>> stream = np.tile(sent.bits(np.zeros(16, np.uint8)), 50)
 * >>> stream[::97] ^= 1                  # one bit wrong in 97
 * >>> reader = FrameReader(sent)
 * >>> _ = reader.push(stream)
 * >>> reader.end()
 * >>> r = reader.ber()
 * >>> 1 / 110 < r.p_hat < 1 / 90
 * True
 * @endcode
 */
dp_rate_interval_t dp_frame_reader_ber (const dp_frame_reader_state_t *state);

/**
 * @brief Give the data of the next frame that is sent, for the true rates.
 *
 * For a test, where the data is your own. Call it once for each frame, in the
 * order sent and before its last bits are pushed. After the last bits call
 * dp_frame_reader_end(): the newest frames are compared only then.
 *
 * Give each frame shortly before its bits. As long as nothing is placed, each
 * start is compared with every frame that waits, so a long list given ahead of
 * the signal takes time.
 *
 * Give each frame its own data. Frames are told apart by it, and where all
 * have the same, none can be placed any more after a break in the stream.
 * For a PN sequence dp_frame_reader_set_truth_pn() is simpler.
 *
 * dp_frame_reader_reset() forgets it. So does dp_frame_reader_set_state():
 * what was sent is not in the saved state, so give it again from there on.
 *
 * @param state  the reader.
 * @param data   the bits of the frame's data field, one per element.
 * @param n      how many.
 * @param why    on refusal, receives a static sentence; may be NULL.
 * @return DP_OK, or DP_ERR_INVALID with @p why set: no frame has this much
 *         data, or dp_frame_reader_set_truth_pn() has said what is sent.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> rng = np.random.default_rng(1)
 * >>> reader = FrameReader(Ccsds415Frame(1))
 * >>> for i in range(10):
 * ...     data = rng.integers(0, 2, 8 * 20, np.uint8)
 * ...     bits = Ccsds415Frame(20).bits(data)
 * ...     if i == 3:
 * ...         bits[-40] ^= 1             # a wrong data bit: a bad frame
 * ...     if i == 6:
 * ...         bits[:] = 0                # and one that never arrives
 * ...     reader.add_truth(data)
 * ...     _ = reader.push(bits)
 * >>> reader.end()
 * >>> counts = reader.truth_counts()
 * >>> counts.good, counts.bad, counts.missed
 * (8, 1, 1)
 * @endcode
 */
int dp_frame_reader_add_truth (dp_frame_reader_state_t *state,
                               const uint8_t *data, size_t n,
                               const char **why);

/**
 * @brief Say that all the data sent is a PN sequence, for the true rates.
 *
 * For a test signal. The length is all it needs: where the sequence stands,
 * whether it is inverted, and whether it runs on from frame to frame or starts
 * again in each are found from the data, also of a bad frame. Reception may
 * begin anywhere in it.
 *
 * Both forms of `PN` are tried. `"fibonacci"` is the one that test equipment
 * sends (ITU-T O.150).
 *
 * A frame with fewer than about `length + 22` data bits is placed together
 * with the ones right behind it. That does not work if the sequence starts
 * again in each frame, so such short frames stay `unplaced`.
 *
 * A wrong length or polynomial places nothing: all good frames count as
 * `unplaced`, and there is no rate.
 *
 * dp_frame_reader_reset() forgets it. So does dp_frame_reader_set_state():
 * what was sent is not in the saved state, so say it again from there on.
 *
 * @param state   the reader.
 * @param length  of the sequence's register, 2 to 62 bits: 9 for PN9.
 * @param poly    its polynomial, as `PN` takes it; 0 for the library's own of
 *                this length.
 * @param why     on refusal, receives a static sentence; may be NULL.
 * @return DP_OK, or DP_ERR_INVALID with @p why set: no such sequence, or
 *         what is sent was said already.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import PN, Ccsds415Frame, FrameReader
 * >>> pn = PN(seed=1, length=9, lfsr="fibonacci")
 * >>> sent = Ccsds415Frame(20)
 * >>> frames = [sent.bits(pn.generate(160)) for _ in range(50)]
 * >>> stream = np.concatenate(frames)
 * >>> stream[-40] ^= 1                   # a wrong data bit in the last one
 * >>> reader = FrameReader(sent)
 * >>> reader.set_truth_pn(9)
 * >>> _ = reader.push(stream)
 * >>> reader.end()
 * >>> reader.true_fer().p_hat
 * 0.02
 * >>> r = reader.true_ber()
 * >>> r.errors, r.symbols
 * (1, 8000)
 * @endcode
 */
int dp_frame_reader_set_truth_pn (dp_frame_reader_state_t *state,
                                  uint32_t length, uint64_t poly,
                                  const char **why);

/**
 * @brief Rows dp_frame_reader_compared() has ready.
 * @param state  the reader.
 * @return the number of rows.
 */
size_t dp_frame_reader_compared_max_out (const dp_frame_reader_state_t *state);

/**
 * @brief The sent frames that were decided since the last push() began, one
 * row each, in the order sent.
 *
 * `sent` is the frame's number: from 0 in the order of add_truth(), or from
 * the first frame placed when a PN sequence is sent. One of `good`, `bad`,
 * `wrong` and `missed` is 1:
 *
 * - `good`: it arrived, and its data is right.
 * - `bad`: it was found, and its check failed.
 * - `wrong`: its check passed, or it has none, and its data or its length is
 *   wrong. `data_bits` is the length that was sent.
 * - `missed`: no start was found for it, or one that could as well be a false
 *   one: its check failed and its known bits are not ahead of it. `at` and
 *   `wrong_bits` are 0.
 *
 * A frame is decided up to one longest frame after its marker, or by
 * dp_frame_reader_end(). A missed one is decided with the next that is placed.
 *
 * @param state    the reader.
 * @param n        ignored: every row is returned.
 * @param out      receives the rows.
 * @param max_out  capacity of @p out in rows.
 * @return rows written. They are valid until the next push(), reset() or
 *         set_state().
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import PN, Ccsds415Frame, FrameReader
 * >>> pn = PN(seed=1, length=9)
 * >>> sent = Ccsds415Frame(20)
 * >>> frames = [sent.bits(pn.generate(160)) for _ in range(3)]
 * >>> stream = np.concatenate(frames)
 * >>> stream[-40:-37] ^= 1               # three wrong bits in the last one
 * >>> reader = FrameReader(sent)
 * >>> reader.set_truth_pn(9)
 * >>> _ = reader.push(stream)
 * >>> reader.end()
 * >>> rows = reader.compared()
 * >>> rows["good"].tolist(), rows["bad"].tolist()
 * ([1, 1, 0], [0, 0, 1])
 * >>> rows["wrong_bits"].tolist()
 * [0, 0, 3]
 * @endcode
 */
size_t dp_frame_reader_compared (const dp_frame_reader_state_t *state,
                                 size_t n, dp_frame_truth_row_t *out,
                                 size_t max_out);

/**
 * @brief How the sent frames came out, and what could not be told.
 *
 * `good`, `bad`, `wrong` and `missed` are as in dp_frame_reader_compared(),
 * counted since creation or the last reset. The others say what the true
 * rates leave out:
 *
 * - `unplaced`: frames that passed their check and fit nothing that was sent.
 * - `gaps`: how often the number of missed frames could not be told. That
 *   happens only with a PN sequence, after a break in the stream or where
 *   several frames of different lengths are missing.
 * - `waiting`: frames of add_truth() that are not decided yet.
 *
 * @param state  the reader.
 * @return the counts, all 0 before the reader was told what is sent.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import Ccsds415Frame, FrameReader
 * >>> sent = Ccsds415Frame(20)
 * >>> reader = FrameReader(sent)
 * >>> reader.set_truth_pn(9)
 * >>> data = np.random.default_rng(1).integers(0, 2, 160, np.uint8)
 * >>> reader.push(sent.bits(data))       # good, and no PN9
 * 1
 * >>> reader.end()
 * >>> reader.truth_counts().unplaced
 * 1
 * @endcode
 */
dp_frame_truth_counts_t
dp_frame_reader_truth_counts (const dp_frame_reader_state_t *state);

/**
 * @brief The share of data bits that came out wrong, bad frames included.
 *
 * It covers the frames that were found and placed. If `unplaced` or `gaps` of
 * truth_counts() is not 0, there are more that it does not cover. Missed
 * frames are never in it.
 *
 * The bits are those of the data field after decoding, so with a Reed-Solomon or
 * a BCH code this is what a user of the link gets, where dp_frame_reader_ber() is
 * the rate ahead of it.
 *
 * @param state  the reader.
 * @return the rate with its interval, at the `conf` the reader was made with.
 *         With nothing compared yet, or nothing to compare with, `symbols` is
 *         0 and `p_hat` is NaN.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import PN, Ccsds415Frame, FrameReader
 * >>> pn = PN(seed=1, length=9)
 * >>> sent = Ccsds415Frame(20)
 * >>> frames = [sent.bits(pn.generate(160)) for _ in range(50)]
 * >>> stream = np.concatenate(frames)
 * >>> stream[::101] ^= 1                 # one bit wrong in 101
 * >>> reader = FrameReader(sent)
 * >>> reader.set_truth_pn(9)
 * >>> _ = reader.push(stream)
 * >>> reader.end()
 * >>> r = reader.true_ber()
 * >>> r.lo < 1 / 101 < r.hi
 * True
 * @endcode
 */
dp_rate_interval_t
dp_frame_reader_true_ber (const dp_frame_reader_state_t *state);

/**
 * @brief The share of sent frames that were lost, missed ones included.
 *
 * It covers every frame from the first one placed to the last one placed: one
 * in between that was not found, or was left out, counts as lost. If
 * `unplaced` or `gaps` of truth_counts() is not 0, there are more that it does
 * not cover.
 *
 * dp_frame_reader_fer() cannot see a frame whose start was missed, and reads
 * low on a weak signal. This one does not. A frame counts as lost when it was
 * missed, when its check failed, or when its data is wrong.
 *
 * @param state  the reader.
 * @return the rate with its interval, at the `conf` the reader was made with.
 *         With no frame placed yet, or nothing to compare with, `symbols` is 0
 *         and `p_hat` is NaN.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import PN, Ccsds415Frame, FrameReader
 * >>> pn = PN(seed=1, length=9)
 * >>> sent = Ccsds415Frame(20)
 * >>> frames = [sent.bits(pn.generate(160)) for _ in range(50)]
 * >>> frames[20][:] = 0                  # this one never arrives
 * >>> reader = FrameReader(sent)
 * >>> reader.set_truth_pn(9)
 * >>> _ = reader.push(np.concatenate(frames))
 * >>> reader.end()
 * >>> reader.fer().p_hat, reader.true_fer().p_hat
 * (0.0, 0.02)
 * @endcode
 */
dp_rate_interval_t
dp_frame_reader_true_fer (const dp_frame_reader_state_t *state);

/**
 * @brief Frames given out whose check passed.
 * @param state  the reader.
 * @return the count since creation or the last reset.
 */
size_t dp_frame_reader_get_good_frames (const dp_frame_reader_state_t *state);
/**
 * @brief Frames found whose check failed. A bad frame is counted once no
 *        good one can cover its start: at most one longest frame after it.
 * @param state  the reader.
 * @return the count since creation or the last reset.
 */
size_t dp_frame_reader_get_bad_frames (const dp_frame_reader_state_t *state);
/**
 * @brief Non-zero once `target_errors` bad frames have been counted.
 * @param state  the reader.
 * @return 1 or 0.
 */
int dp_frame_reader_get_enough (const dp_frame_reader_state_t *state);
/**
 * @brief Errors allowed in the marker, as given or as worked out.
 * @param state  the reader.
 * @return the number of bits.
 */
int dp_frame_reader_get_max_errors (const dp_frame_reader_state_t *state);

/**
 * @brief Serialized-state byte size, fixed by the description.
 * @param state  the reader.
 * @return the size in bytes.
 */
size_t dp_frame_reader_state_bytes (const dp_frame_reader_state_t *state);
/**
 * @brief Serialize the stream position, the stored bits and the counts.
 *
 * The rows of the last push are not part of it: read them first. Nor is what
 * was sent, or what was counted against it.
 *
 * @param state      the reader.
 * @param[out] blob  dp_frame_reader_state_bytes() bytes.
 */
void dp_frame_reader_get_state (const dp_frame_reader_state_t *state,
                                void *blob);
/**
 * @brief Restore, in the middle of a frame if need be.
 *
 * What this reader was told of the frames sent is dropped: the restored
 * stream's place in it is not known. Until it is told again, the true rates
 * have no value.
 *
 * @param state  a reader of the same description and tolerance.
 * @param blob   from dp_frame_reader_get_state().
 * @return DP_OK, or DP_ERR_INVALID with @p state unchanged: not such a blob,
 *         or one of another description.
 */
int dp_frame_reader_set_state (dp_frame_reader_state_t *state,
                               const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_READER_CORE_H */

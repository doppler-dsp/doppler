/**
 * @file bch_codec_core.h
 * @brief A BCH codec that corrects a single bit error, as an object over
 * `bch`.
 *
 * `bch` owns the code: the description, the encoder, the syndrome and the
 * decoder. This owns one code together with the choice to correct or only
 * detect, checks the lengths a caller hands it, and calls `bch` for all the
 * arithmetic.
 *
 * Bits are unpacked, one per byte. There is no running state: every call
 * stands alone, so there is nothing to reset or to save.
 *
 * Lifecycle: `create -> [encode / decode / syndrome]* -> destroy`.
 *
 * @see bch/bch_core.h for the code description and the arithmetic.
 * @see docs/design/bch.md for what the code does with one, two and three
 *      errors.
 */
#ifndef DP_BCH_CODEC_CORE_H
#define DP_BCH_CODEC_CORE_H

#include "doppler/bch/bch_core.h"
#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"

#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief One code, and whether its decoder corrects.
 *
 * Allocate with dp_bch_codec_create(). Read-only after that.
 */
typedef struct
{
  dp_bch_t bch;     /**< the code and its sizes          */
  bool     correct; /**< correct one error, or only detect */
  /*<<property_struct_fields>>*/
} dp_bch_codec_state_t;

/**
 * @brief A BCH code that corrects a single bit error, or only detects errors.
 *
 * Other BCH codes correct two errors or more. This is not a decoder for
 * those.
 *
 * With no arguments it is the (63,56) code of CCSDS 231.0-B-4, sent as 64
 * bits, and it corrects. The four numbers describe one code together:
 * for another code, give all four.
 *
 * @param n        Bits in a codeword, without the filler.
 * @param poly     The generator `g(x)`: bit `i` is `x**i`, top bit included.
 *                 Its degree is the number of parity bits.
 * @param invert   Bit `i` set: the parity bit of `x**i` is sent inverted.
 * @param filler   Zeros sent after the parity.
 * @param correct  True corrects one error in a codeword. False only detects.
 * @return Heap-allocated state, or NULL if the numbers are not a usable
 *         code: see dp_bch_init().
 * @note Caller must call dp_bch_codec_destroy() when done.
 *
 * @code
 * >>> from doppler.coding import Bch
 * >>> code = Bch()                       # CCSDS 231.0-B-4
 * >>> code.n, code.k, code.length
 * (63, 56, 64)
 * >>> even = Bch(n=15, poly=0x35, invert=0, filler=0)    # Hamming is simpler
 * >>> even.n, even.k, even.length
 * (15, 10, 15)
 * @endcode
 */
dp_bch_codec_state_t *dp_bch_codec_create (uint32_t n, uint32_t poly,
                                           uint32_t invert, uint32_t filler,
                                           bool correct);

/** @brief Fewest parity bits dp_bch_codec_create_hamming() takes. */
#define DP_BCH_CODEC_HAMMING_PARITY_MIN 3u

/** @brief Most parity bits dp_bch_codec_create_hamming() takes: the top bit
 *  of the generator is then the top bit of @ref dp_bch_code_t's `poly`. */
#define DP_BCH_CODEC_HAMMING_PARITY_MAX 31u

/**
 * @brief A Hamming code, from its number of parity bits.
 *
 * With no arguments it is the (7,4) code; 4 parity bits make (15,11). It is
 * dp_bch_codec_create() with a primitive polynomial of degree @p parity
 * (`dp_pn_mls_poly (parity) << 1 | 1`), no inverted bits and no filler.
 *
 * The information bits come first and unchanged, then the parity.
 *
 * It corrects one error. It cannot tell two errors from one: at the full
 * length, two are always corrected to a wrong codeword, and no word is ever
 * refused. With @p correct false it detects both one and two. The default
 * code of dp_bch_codec_create() corrects one and still refuses two.
 *
 * @param parity   Parity bits in a codeword, 3 to 31.
 * @param n        Bits in a codeword. 0 is the full length, `2**parity - 1`;
 *                 fewer is a shortened code, with at least one bit of
 *                 information.
 * @param correct  True corrects one error in a codeword. False only detects.
 * @return Heap-allocated state, or NULL for a number outside its range.
 * @note Caller must call dp_bch_codec_destroy() when done.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.coding import Hamming
 * >>> code = Hamming()
 * >>> code.n, code.k
 * (7, 4)
 * >>> word = code.encode(np.array([1, 0, 1, 1], np.uint8))
 * >>> word[2] ^= 1
 * >>> code.decode(word), word[:4].tolist()
 * (1, [1, 0, 1, 1])
 * >>> Hamming(parity=4).k, Hamming(parity=5, n=21).k      # 21: shortened
 * (11, 16)
 * @endcode
 */
dp_bch_codec_state_t *dp_bch_codec_create_hamming (uint32_t parity,
                                                   uint32_t n, bool correct);

/**
 * @brief Destroy a codec and release all memory.
 * @param state  May be NULL.
 */
void dp_bch_codec_destroy (dp_bch_codec_state_t *state);

/**
 * @brief Bits dp_bch_codec_encode() writes: a whole codeword, `length`.
 *
 * @param state  Must be non-NULL.
 * @param n_in   Ignored: a codeword has one length.
 * @return `length`, in bits.
 */
size_t dp_bch_codec_encode_max_out (dp_bch_codec_state_t *state, size_t n_in);

/**
 * @brief Encode `k` information bits into the `length` bits that are sent.
 *
 * The information bits come first and unchanged, then the parity, then the
 * filler.
 *
 * @param state    The codec.
 * @param in       Exactly `k` bits, one per element, first sent first.
 * @param n_in     Number of bits in @p in.
 * @param out      Receives `length` bits; may be @p in.
 * @param max_out  Capacity of @p out.
 * @return `length`, or 0 if @p n_in is not `k` or @p out is too small.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.coding import Bch
 * >>> code = Bch()
 * >>> bits = np.ones(code.k, np.uint8)
 * >>> word = code.encode(bits)
 * >>> word.size, code.decode(word)
 * (64, 0)
 * @endcode
 */
size_t dp_bch_codec_encode (dp_bch_codec_state_t *state, const uint8_t *in,
                            size_t n_in, uint8_t *out, size_t max_out);

/**
 * @brief Decode one received codeword, IN PLACE.
 *
 * The information is the first `k` bits of the word afterwards. A word with
 * three or more errors can be corrected to a wrong codeword, so check a CRC
 * over the whole message as well.
 *
 * @param state         The codec.
 * @param codeword      `length` bits, as received. Changed only when a bit
 *                      is corrected.
 * @param codeword_len  Number of bits in @p codeword.
 * @return 0 for a codeword, 1 when one bit was corrected, -1 when the word
 *         is refused, -2 when @p codeword_len is not `length`.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.coding import Bch
 * >>> code = Bch()
 * >>> sent = code.encode(np.ones(code.k, np.uint8))
 * >>> word = sent.copy()
 * >>> word[7] ^= 1                       # one error: corrected
 * >>> code.decode(word), bool((word == sent).all())
 * (1, True)
 * >>> word[[7, 30]] ^= 1                 # two: refused, bits left alone
 * >>> code.decode(word)
 * -1
 * >>> word[30] ^= 1
 * >>> Bch(correct=False).decode(word)    # detecting only, one is refused
 * -1
 * @endcode
 */
int dp_bch_codec_decode (dp_bch_codec_state_t *state, uint8_t *codeword,
                         size_t codeword_len);

/**
 * @brief The syndrome of one received codeword: zero for a codeword.
 *
 * @param state         The codec.
 * @param codeword      `length` bits, as received.
 * @param codeword_len  Number of bits in @p codeword.
 * @return The remainder by `g(x)`, bit `i` for `x**i`, or -2 when
 *         @p codeword_len is not `length`.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.coding import Bch
 * >>> code = Bch()
 * >>> word = code.encode(np.zeros(code.k, np.uint8))
 * >>> code.syndrome(word)
 * 0
 * >>> word[code.n - 1] ^= 1              # the parity bit of x**0
 * >>> code.syndrome(word)
 * 1
 * @endcode
 */
int dp_bch_codec_syndrome (dp_bch_codec_state_t *state,
                           const uint8_t *codeword, size_t codeword_len);

/**
 * @brief Bits in a codeword, without the filler.
 * @param state  Must be non-NULL.
 * @return `n`.
 */
size_t dp_bch_codec_get_n (const dp_bch_codec_state_t *state);

/**
 * @brief Information bits in a codeword.
 * @param state  Must be non-NULL.
 * @return `k`, which is `n` less the degree of `g(x)`.
 */
size_t dp_bch_codec_get_k (const dp_bch_codec_state_t *state);

/**
 * @brief Bits sent for one codeword, the filler included.
 * @param state  Must be non-NULL.
 * @return `n + filler`.
 */
size_t dp_bch_codec_get_length (const dp_bch_codec_state_t *state);

/**
 * @brief Whether the decoder corrects one error or only detects.
 * @param state  Must be non-NULL.
 * @return As passed to dp_bch_codec_create().
 */
bool dp_bch_codec_get_correct (const dp_bch_codec_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* DP_BCH_CODEC_CORE_H */

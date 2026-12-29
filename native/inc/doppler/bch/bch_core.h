/**
 * @file bch_core.h
 * @brief A BCH code that corrects one bit error, or only detects errors: the
 * description, the encoder, the syndrome and the decoder.
 *
 * The code is a length, a generator polynomial and two facts about what is
 * sent: which parity bits are inverted, and how many zeros follow them. This
 * file holds that description once, so an encoder and a decoder cannot
 * disagree about what the code is.
 *
 * ## Nothing here is CCSDS
 *
 * The (63,56) code of CCSDS 231.0-B-4 is four numbers: `n` 63, `poly` 0xC5,
 * `invert` 0x7F, `filler` 1. A Hamming code is four others.
 *
 * ## Conventions
 *
 * - **Bits are unpacked**, one per byte in the LSB, as in `conv`. The other
 *   bits of a byte are ignored when read.
 * - **A codeword is `k` information bits, then the parity, then the filler**,
 *   index 0 first on the wire. Index `i` of the first `n` carries
 *   `x^(n-1-i)`.
 *
 * @see docs/design/bch.md for what the 231.0-B-4 code does with one, two and
 * three errors.
 */
#ifndef DP_BCH_CORE_H
#define DP_BCH_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief A single-error-correcting BCH code, and how it is sent.
   *
   * @c invert is part of the code for the reason it is in
   * @c dp_conv_code_t: a decoder that leaves it out agrees with its own
   * encoder and with nobody else's.
   */
  typedef struct
  {
    unsigned n;      /**< bits in a codeword, without the filler        */
    uint32_t poly;   /**< `g(x)`: bit `i` is `x^i`, top bit included    */
    uint32_t invert; /**< bit `i` set: the parity bit of `x^i` is sent
                          inverted                                      */
    unsigned filler; /**< zeros sent after the parity                   */
  } dp_bch_code_t;

  /**
   * @brief A code and the sizes that follow from it.
   *
   * Transparent, allocation-free and read-only once @ref dp_bch_init has
   * filled it: there is no running state.
   */
  typedef struct
  {
    dp_bch_code_t code;   /**< as given to @ref dp_bch_init             */
    unsigned      parity; /**< parity bits: the degree of `g(x)`        */
    unsigned      k;      /**< information bits, `n - parity`           */
    size_t        len;    /**< bits sent for a codeword, `n + filler`   */
  } dp_bch_t;

  /**
   * @brief Check @p c and fill in the sizes that follow from it.
   *
   * Refused: a polynomial with no `x^0` term, a length that leaves no
   * information bit, an @c invert mask wider than the parity, and a code
   * where two single errors have the same syndrome, because a decoder could
   * not tell them apart. The last one happens when `n` is more than the
   * order of `x` modulo `g(x)`. A smaller `n` is a shortened code and is
   * accepted.
   *
   * It takes `n` steps, one for each position.
   *
   * @param bch  Receives the code and its sizes.
   * @param c    The code.
   * @return     Non-zero on success. Zero if @p c is refused, and then
   *             @p bch must not be used.
   *
   * @code
   * dp_bch_t bch;
   * const dp_bch_code_t hamming = { .n = 15, .poly = 0x13 };
   * if (!dp_bch_init (&bch, &hamming) || bch.k != 11)
   *   return 1;
   * @endcode
   */
  int dp_bch_init (dp_bch_t *bch, const dp_bch_code_t *c);

  /**
   * @brief Encode: `k` information bits in, the rest of the codeword out.
   *
   * The parity is the remainder of `info(x) * x^parity` by `g(x)`, highest
   * power first, inverted where the code says so. The filler follows it.
   *
   * @param bch    An initialised code.
   * @param info   `k` information bits, first sent first.
   * @param check  Receives `len - k` bits: the parity, then the filler. It
   *               may be `info + k`.
   */
  void dp_bch_encode (const dp_bch_t *bch, const uint8_t *info,
                      uint8_t *check);

  /**
   * @brief The syndrome of a received codeword: its remainder by `g(x)`.
   *
   * The inverted parity bits are turned back first. Zero is what "is a
   * codeword" means. The filler is not read.
   *
   * @param bch   An initialised code.
   * @param word  `len` bits, as received.
   * @return      The syndrome, bit `i` for `x^i`.
   */
  uint32_t dp_bch_syndrome (const dp_bch_t *bch, const uint8_t *word);

  /**
   * @brief Decode a received codeword, in place.
   *
   * With @p correct, a syndrome that a single error can cause has that bit
   * turned over. Three or more errors can look like one, and then the result
   * is a wrong codeword: that is the code's own limit, and a CRC over the
   * frame is what finds it. Two errors look like one only in a code whose
   * `g(x)` has no factor `x + 1`, as a Hamming code's has none.
   *
   * @param bch      An initialised code.
   * @param word     `len` bits. Changed only when a bit is corrected. The
   *                 filler is neither read nor written.
   * @param correct  Non-zero corrects one error. Zero refuses every word
   *                 that is not a codeword.
   * @return         0 for a codeword, 1 when one bit was corrected, -1 when
   *                 the word is refused.
   */
  int dp_bch_decode (const dp_bch_t *bch, uint8_t *word, int correct);

#ifdef __cplusplus
}
#endif

#endif /* DP_BCH_CORE_H */

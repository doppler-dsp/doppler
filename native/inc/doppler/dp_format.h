/**
 * @file dp_format.h
 * @brief Complex sample formats, named by their BLUE/Platinum codes.
 *
 * One vocabulary for the five interleaved-I/Q encodings doppler moves, used
 * by both containers that carry them: the streaming wire header
 * (`stream/stream.h`) and the BLUE file writer (`wfm_writer`). It lives in
 * neither of those because it belongs to neither — the codes are Midas BLUE
 * 1.1 Table 6's, and a transport that had to be linked in order to name a
 * file's sample format would be the wrong dependency in the wrong
 * direction.
 *
 * There used to be three enumerations of these five types: the stream's
 * `dp_sample_type_t`, `wfm_writer`'s `stype` in "wavegen order", and
 * `wfm_sink.c`'s `WT_*`, plus a `FMTCH[]` table mapping one of them to BLUE
 * and a `BPS[]` table repeating the sizes. They agreed on nothing and were
 * reconciled by hand at every boundary. Naming a format by the code the file
 * format already defines leaves one vocabulary and nothing to translate.
 *
 * Everything here is a `static inline` over a switch, so a consumer needs
 * the header and no link edge.
 *
 * @code
 * // The wire code and the file's HCB bytes 52/53 are the same two chars.
 * char code[2];
 * dp_format_chars (DP_CF64, code);      // code = { 'C', 'D' }
 * size_t n = dp_format_size (DP_CF64);  // 16 bytes per complex sample
 * @endcode
 */
#ifndef DP_FORMAT_H
#define DP_FORMAT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Pack a BLUE two-character format code into a @c uint16_t.
   *
   * Mode in the low byte, element type in the high byte, so a little-endian
   * hex dump of the wire field reads as the two characters in order.
   *
   * Mode @c 'C' is complex — two components per element — and @c 'S' is
   * scalar, one. Both are real formats a capture can be in; @c 'S' is what a
   * real-valued waveform is written as, and dropping it was why doppler could
   * READ a scalar BLUE file and not write one (doppler#1032).
   */
#define DP_FMT(mode, type)                                                    \
  ((uint16_t)((uint16_t)(unsigned char)(mode)                                 \
              | ((uint16_t)(unsigned char)(type) << 8)))

  /**
   * @brief A sample format. The value IS the BLUE code.
   *
   * Ten formats: five element types in each of the two modes. The element
   * type is the same in both — only the component COUNT differs, which is
   * the whole of what the mode means.
   *
   * There is no code for a quad or extended float because BLUE defines
   * none — which is the format agreeing with why doppler retired CF128: its
   * representation differs between x86-64 and aarch64 at identical size, so
   * a frame crossed an architecture boundary and decoded to nonsense.
   */
  typedef enum
  {
    DP_CI8  = DP_FMT ('C', 'B'), /**< int8_t I/Q    (2 bytes/sample).  */
    DP_CI16 = DP_FMT ('C', 'I'), /**< int16_t I/Q   (4 bytes/sample).  */
    DP_CI32 = DP_FMT ('C', 'L'), /**< int32_t I/Q   (8 bytes/sample).  */
    DP_CF32 = DP_FMT ('C', 'F'), /**< float I/Q     (8 bytes/sample).  */
    DP_CF64 = DP_FMT ('C', 'D'), /**< double I/Q    (16 bytes/sample). */
    DP_SI8  = DP_FMT ('S', 'B'), /**< int8_t real   (1 byte/sample).   */
    DP_SI16 = DP_FMT ('S', 'I'), /**< int16_t real  (2 bytes/sample).  */
    DP_SI32 = DP_FMT ('S', 'L'), /**< int32_t real  (4 bytes/sample).  */
    DP_SF32 = DP_FMT ('S', 'F'), /**< float real    (4 bytes/sample).  */
    DP_SF64 = DP_FMT ('S', 'D'), /**< double real   (8 bytes/sample).  */
  } dp_sample_type_t;

  /**
   * @brief Bytes occupied by one SAMPLE of @p type, or 0 if the code is not
   * one doppler sends.
   *
   * A sample is one element: two components in mode @c 'C' and one in mode
   * @c 'S'. It was "bytes per complex sample" until doppler#1032, when the
   * scalar half of the mode axis was instantiated — the rename is the point,
   * because every caller multiplying a sample count by this number is
   * already correct under both and would not be if this returned bytes per
   * COMPONENT.
   *
   * This switch is the single table: validity, element size and the wire
   * layout all derive from it, so a format added here needs no second edit
   * and a code that is not here is not a doppler format anywhere.
   *
   * @param type Sample format.
   * @return Bytes per sample, or 0.
   */
  static inline size_t
  dp_format_size (dp_sample_type_t type)
  {
    switch (type)
      {
      case DP_CI8:
        return 2u * sizeof (int8_t);
      case DP_CI16:
        return 2u * sizeof (int16_t);
      case DP_CI32:
        return 2u * sizeof (int32_t);
      case DP_CF32:
        return 2u * sizeof (float);
      case DP_CF64:
        return 2u * sizeof (double);
      case DP_SI8:
        return sizeof (int8_t);
      case DP_SI16:
        return sizeof (int16_t);
      case DP_SI32:
        return sizeof (int32_t);
      case DP_SF32:
        return sizeof (float);
      case DP_SF64:
        return sizeof (double);
      default:
        return 0u;
      }
  }

  /**
   * @brief Components per sample of @p type — 2 for complex, 1 for scalar.
   *
   * Read off the MODE character rather than switched per format, so a format
   * added to the enum above needs no edit here. A code this build does not
   * know reports 0, which is the same answer `dp_format_size` gives and
   * is distinguishable from both valid counts.
   *
   * @param type Sample format.
   * @return 2, 1, or 0 for an unknown code.
   */
  static inline unsigned
  dp_format_components (dp_sample_type_t type)
  {
    if (dp_format_size (type) == 0u)
      return 0u;
    return ((unsigned)type & 0xFFu) == (unsigned char)'S' ? 1u : 2u;
  }

  /**
   * @brief Full-scale magnitude of one component of @p type — an I, a Q,
   * or a scalar-mode real sample.
   *
   * The divisor that puts an integer format on the same footing as a float
   * one, so a number derived from samples (a power, an RMS, a headroom)
   * means the same thing whatever the wire carried. 1.0 for the float
   * formats, which are already full-scale, and 0 for a code this build does
   * not know.
   *
   * 2^(N-1), not 2^(N-1)-1: the code grid a converter has is 2^N equally
   * spaced steps of 1/2^(N-1), so this is the scale that maps the normalised
   * range onto that grid exactly and lets a dyadic value round-trip with no
   * error. An input of exactly +1.0 lands one past the type's maximum by
   * construction and the converters saturate it, which is what the mapping
   * means rather than a failure of it. It is the same constant every cvt
   * converter defaults to, in both directions — this function and
   * f32_to_i16/i16_to_f32 and their int8/int32 siblings must not disagree,
   * and doppler#1117 is what disagreeing cost.
   *
   * @param type Sample format.
   * @return Full-scale value per component, or 0.
   */
  static inline double
  dp_format_full_scale (dp_sample_type_t type)
  {
    switch (type)
      {
      case DP_CI8:
        return 128.0;
      case DP_CI16:
        return 32768.0;
      case DP_CI32:
        return 2147483648.0;
      case DP_CF32:
      case DP_CF64:
        return 1.0;
      case DP_SI8:
        return 128.0;
      case DP_SI16:
        return 32768.0;
      case DP_SI32:
        return 2147483648.0;
      case DP_SF32:
      case DP_SF64:
        return 1.0;
      default:
        return 0.0;
      }
  }

  /**
   * @brief Non-zero when @p type is a format doppler can send and decode.
   *
   * Derived from dp_format_size(): a format with no size is not a format.
   * Ask this rather than range-testing — the codes are two packed
   * characters, so "between the first and the last" means nothing.
   */
  static inline int
  dp_format_is_valid (dp_sample_type_t type)
  {
    return dp_format_size (type) != 0u;
  }

  /**
   * @brief The two characters BLUE writes for @p type (HCB bytes 52/53).
   *
   * Unpacks rather than translates — the enum value IS the code — so a wire
   * header and a file header cannot disagree about what they carry.
   *
   * @param type Sample format.
   * @param[out] out Two characters, mode then element type. Not
   *                 NUL-terminated.
   */
  static inline void
  dp_format_chars (dp_sample_type_t type, char out[2])
  {
    out[0] = (char)((uint16_t)type & 0xFFu);
    out[1] = (char)(((uint16_t)type >> 8) & 0xFFu);
  }

#ifdef __cplusplus
}
#endif

#endif /* DP_FORMAT_H */

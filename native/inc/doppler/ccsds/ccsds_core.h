/**
 * @file ccsds_core.h
 * @brief CCSDS 131.0-B's published literals, as a Python-facing component.
 *
 * The values one standard picked, kept BESIDE the general layer rather than
 * inside it. `ccsds_tm` (native/inc/doppler/ccsds_tm/ccsds_tm.h) is where those
 * picks are defined and certified; this component is the thin face that
 * carries them to Python, and holds no arithmetic of its own.
 *
 * This is deliberately NOT a binding of `ccsds_tm`'s transforms, and must
 * not become one. The outer code, the randomiser and the inner code are
 * reached by DESCRIBING a CADU through `doppler.wfm.FrameDesc` — the
 * general assembler runs the standard's kernels from an ops table, which is
 * what keeps `wfm/wfm_frame.h` free of CCSDS. See
 * docs/design/frame-description.md.
 */
#ifndef DP_CCSDS_CORE_H
#define DP_CCSDS_CORE_H

#include "doppler/ccsds/ccsds_415.h"
#include "doppler/clib_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Declare module-level functions here. */

/**
 * @brief The CCSDS Attached Sync Marker, 0x1ACFFC1D, as 32 unpacked bits.
 *
 * `out[0]` is the first bit on the wire — figure 9-1 of 131.0-B numbers the
 * marker's bit 0 as the most significant bit of 0x1A. One bit per byte, the
 * convention every frame path here passes around.
 *
 * The thing a Python receiver ACQUIRES on: pair it with
 * `doppler.detection.SyncFinder` to find where a CADU starts in a bit
 * stream, then slice and `Frame.check()` it. The marker is deliberately NOT
 * randomised (10.4's NOTE: "The ASM was not randomized and is not
 * derandomized"), so it reads the same in every frame and in exactly one
 * polarity — which is what makes it the only thing in a CADU that can report
 * a 180-degree carrier ambiguity.
 *
 * A function rather than a constant a caller expands, because an MSB-first
 * expansion written out twice is a transcription that can disagree with
 * itself. This tree's own doctests were the second copy until doppler#900,
 * and this alias exists so the third copy is not a Python one: it delegates
 * to `dp_ccsds_tm_asm_bits`, which is where the expansion is written and where
 * `test_ccsds_tm_asm` holds it to the published pattern.
 *
 * @param out  Receives 32 bits, one per byte.
 * @code
 * >>> from doppler.ccsds import asm_bits
 * >>> b = asm_bits()
 * >>> b.size, b[:8].tolist()          # 0x1A, first bit at the top
 * (32, [0, 0, 0, 1, 1, 0, 1, 0])
 * >>> int("".join(map(str, b.tolist())), 2) == 0x1ACFFC1D
 * True
 * @endcode
 */
void dp_asm_bits(uint8_t *out);

/**
 * @brief Chips a second at carrier @p fc at the CCSDS 415.1-B-1 point:
 *        F_fwd x 31 / (221 x 96), table 4-1. IEEE arithmetic with fast
 *        math off, so every compiler, and the Python face, give the same
 *        bits.
 *
 * An alias over dp_ccsds_415_chip_rate(), which owns the arithmetic; the
 * point's other numbers and the scene helper are doppler/ccsds/ccsds_415.h.
 *
 * @param fc  The carrier, F_fwd, Hz.
 * @return The chip rate, chips/s.
 * @code
 * printf ("%.6f\n", dp_ccsds415_chip_rate (2.8e9));   // 4091251.885370
 * @endcode
 */
double dp_ccsds415_chip_rate(double fc);

/**
 * @brief C/N0, dB-Hz, of an Es/N0 at @p symbol_rate symbols a second:
 *        `esn0_db + 10 log10(symbol_rate)`. An alias over
 *        dp_ccsds_415_cn0().
 *
 * @param esn0_db      Es/N0, dB.
 * @param symbol_rate  Data symbols a second, > 0; Python's default is the
 *                     rate the 415.1-B-1 point is tested at, 3,000.
 * @return C/N0, dB-Hz.
 * @code
 * printf ("%.4f\n", dp_ccsds415_cn0 (4.0, 3000.0));   // 38.7712
 * @endcode
 */
double dp_ccsds415_cn0(double esn0_db, double symbol_rate);


/**
 * @brief The numbers a scene at the 415.1-B-1 point is built from, at
 *        carrier @p fc: the chip rate, the rate converter's ratio to the
 *        capture, and the Doppler's start and rate in ppm of the carrier.
 *        An alias over dp_ccsds_415_scene(), which owns the arithmetic
 *        (fast math off, so the Python face reads the same bits).
 *
 * @param fc           The carrier, F_fwd, Hz.
 * @param spc          The emitter's samples a chip, > 0.
 * @param start_hz     The Doppler at the scene's first sample, Hz.
 * @param sample_rate  The capture rate, samples/s, > 0.
 * @return The scene's numbers, a dp_ccsds_415_scene_t.
 * @code
 * dp_ccsds_415_scene_t s = dp_ccsds415_scene (2.2e9, 2.0, -13.75, 11e6);
 * printf ("%.17g\n", s.ratio);   // 1.7109677419354838
 * @endcode
 */
dp_ccsds_415_scene_t dp_ccsds415_scene(double fc, double spc, double start_hz, double sample_rate);

/**
 * @brief The CCSDS 415.1-B-1 point's numbers at carrier @p fc, for a capture
 *        at @p sample_rate, as one record: its rates, its Doppler limits, its
 *        sensitivity floor, its frame's layout and its band. An alias over
 *        dp_ccsds_415_point(), which owns the arithmetic.
 *
 * @param fc           The carrier, F_fwd, Hz, > 0.
 * @param sample_rate  The capture's rate, complex samples/s, > 0.
 * @param symbol_rate  Data symbols a second, > 0; Python's default is the
 *                     rate the point is tested at, 3,000.
 * @return The point's numbers, a dp_ccsds_415_point_t.
 * @code
 * dp_ccsds_415_point_t p = dp_ccsds415_point (2.8e9, 11e6, 3000.0);
 * printf ("%zu of %zu\n", p.code_only_sym, p.frame_sym);   // 275 of 1000
 * @endcode
 */
dp_ccsds_415_point_t dp_ccsds415_point(double fc, double sample_rate, double symbol_rate);

#ifdef __cplusplus
}
#endif

#endif /* CCSDS_CORE_H */

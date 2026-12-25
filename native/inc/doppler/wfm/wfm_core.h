/**
 * @file wfm_core.h
 * @brief Wfmgen module — public C API.
 */
#ifndef DP_WFM_CORE_H
#define DP_WFM_CORE_H

#include "doppler/clib_common.h"
#include "doppler/wfm/wfm_frame.h" /* dp_wfm_field_bits, field_bits()'s size */
#include "doppler/wfm/wfm_dsp.h" /* dp_wfm_zadoff_chu, zadoff_chu()'s size */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Map binary bits {0, 1} to BPSK constellation symbols (cf32).
 * The mapping is: 0 -> +1 + 0j, 1 -> -1 + 0j.  Output is unit-power
 * (each symbol has magnitude 1).  The imaginary component is always zero.
 * Typically used before a carrier multiply and noise addition to build a
 * BPSK burst without the full Synth engine.
 *
 * @param bits      Array of uint8 values; only the LSB of each byte is used.
 * @param bits_len  Number of elements in ``bits``.
 * @param out       Output buffer of at least ``bits_len`` cf32 elements.
 * @code
 * >>> from doppler.wfm import bpsk_map
 * >>> import numpy as np
 * >>> bits = np.array([0, 1, 0, 1], dtype=np.uint8)
 * >>> bpsk_map(bits).tolist()
 * [(1+0j), (-1+0j), (1+0j), (-1+0j)]
 * @endcode
 */
void dp_bpsk_map(const uint8_t *bits, size_t bits_len, float _Complex *out);

/**
 * @brief Map QPSK symbol indices {0, 1, 2, 3} to Gray-coded symbols (cf32).
 * Gray coding: adjacent indices differ in exactly one bit, minimising
 * BER at low SNR.  Bit 0 (LSB) controls I, bit 1 controls Q:
 *   I = (1 - 2*b_i) / sqrt(2),  Q = (1 - 2*b_q) / sqrt(2).
 * Output is unit-power (|sym| = 1.0 exactly).  The four constellation
 * points lie at the cardinal diagonals of the IQ plane.
 *
 * @param syms      Array of uint8 symbol indices; values must be in {0,1,2,3}.
 *              Bits above position 1 are ignored.
 * @param syms_len  Number of elements in ``syms``.
 * @param out       Output buffer of at least ``syms_len`` cf32 elements.
 * @code
 * >>> from doppler.wfm import qpsk_map
 * >>> import numpy as np
 * >>> idx = np.array([0, 1, 2, 3], dtype=np.uint8)
 * >>> out = qpsk_map(idx)
 * >>> [round(float(v.real), 4) for v in out]
 * [0.7071, -0.7071, 0.7071, -0.7071]
 * >>> [round(float(v.imag), 4) for v in out]
 * [0.7071, 0.7071, -0.7071, -0.7071]
 * @endcode
 */
void dp_qpsk_map(const uint8_t *syms, size_t syms_len, float _Complex *out);

/**
 * @brief Compute the per-component AWGN amplitude for a target SNR.
 * The AWGN engine uses equal-power I and Q noise: complex noise power is
 * 2 * amplitude².  This function inverts that relationship for a given
 * ``signal_power`` and ``snr_db`` (measured over the full sample-rate
 * bandwidth):
 *   amplitude = sqrt(signal_power / (2 * 10^(snr_db / 10))).
 * Pass the result directly to ``dp_awgn_create`` to get the exact noise level
 * that corresponds to the requested SNR.
 *
 * @param snr_db  Target SNR in dB, referenced to the full sample rate.
 * @param signal_power  RMS power of the signal (e.g. 1.0 for unit-power
 *              complex tones or unit-energy BPSK/QPSK symbols).
 * @return Per-component AWGN amplitude (sigma for one I or Q channel).
 * @code
 * >>> from doppler.wfm import wfm_awgn_amplitude
 * >>> round(float(wfm_awgn_amplitude(10.0, 1.0)), 6)
 * 0.223607
 * >>> round(float(wfm_awgn_amplitude(0.0, 1.0)), 6)
 * 0.707107
 * @endcode
 */
float dp_wfm_awgn_amplitude(float snr_db, float signal_power);

/**
 * @brief Convert Eb/No (dB) to SNR (dB) over the full sample-rate band.
 * Digital communication systems are typically specified in Eb/No; doppler
 * uses an fs-band SNR internally.  The conversion is:
 *   SNR_fs = Eb/No + 10 log10(bits_per_symbol) - 10 log10(samples_per_symbol)
 * For BPSK (bits_per_symbol=1, sps=8) at Eb/No=10 dB this gives ~0.97 dB.
 * For QPSK (bits_per_symbol=2, sps=8) at Eb/No=10 dB this gives ~3.98 dB.
 *
 * @param ebno_db  Eb/No in dB (energy per bit over noise spectral density).
 * @param bits_per_symbol  Bits carried per modulation symbol: 1 for BPSK,
 *              2 for QPSK.
 * @param samples_per_symbol  Oversampling ratio (sps), e.g. 8.0.
 * @return SNR in dB measured over the full sample-rate bandwidth.
 * @code
 * >>> from doppler.wfm import wfm_ebno_to_snr_db
 * >>> round(float(wfm_ebno_to_snr_db(10.0, 2, 8.0)), 4)
 * 3.9794
 * >>> round(float(wfm_ebno_to_snr_db(10.0, 1, 8.0)), 4)
 * 0.9691
 * @endcode
 */
float dp_wfm_ebno_to_snr_db(float ebno_db, int bits_per_symbol, float samples_per_symbol);

/**
 * @brief Maximal-length-sequence primitive polynomial for a length-@p n LFSR.
 * Returns the tap mask (in the same bit convention the synth/PN engine uses
 * for `pn_poly = 0`) that drives an @p n-stage Fibonacci LFSR through its full
 * 2^n - 1 state period.  Thin public alias over the synth engine's MLS table;
 * valid for @p n in 2..64 and returns 0 otherwise.
 *
 * @param n  LFSR length in stages (2..64).
 * @return Primitive-polynomial tap mask, or 0 if @p n is out of range.
 * @code
 * >>> from doppler.wfm import mls_poly
 * >>> hex(mls_poly(7))
 * '0x41'
 * @endcode
 */
uint64_t dp_mls_poly(uint32_t n);

/**
 * @brief CRC-16-CCITT (poly 0x1021, init 0xFFFF) over a bit stream,
 * MSB-first. The one frame CRC doppler's DSSS burst convention uses: the
 * `dsss` waveform appends it over the payload bits on transmit and
 * `BurstDemod` validates it as `frame_valid` on receive (both call the same
 * C kernel, dp_crc16.h). Each input byte carries one bit (0/1) in its LSB —
 * an unpacked bit array, not a packed byte-stream CRC. Transmit the result
 * MSB-first.
 *
 * @param bits      Array of 0/1 bit values (one per byte).
 * @param bits_len  Number of bits in @p bits.
 * @return The 16-bit CRC.
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import crc16
 * >>> ascii_bits = np.unpackbits(np.frombuffer(b"123456789", np.uint8))
 * >>> hex(crc16(ascii_bits))   # the standard CCITT check vector
 * '0x29b1'
 * @endcode
 */
uint16_t dp_crc16(const uint8_t *bits, size_t bits_len);
/**
 * @brief Unit-energy root-raised-cosine pulse-shaping taps.
 *
 * The wfm-namespace alias of dp_wfm_rrc_taps(): fills @p out with
 * `2*span*sps + 1` real taps, symmetric about the center tap and scaled so
 * the sum of squares is 1 (cascading TX and RX gives a Nyquist raised
 * cosine). If @p sps or @p span is below 1 the filter is refused and the
 * `2*span*sps + 1` output slots are zeroed instead; no error is raised.
 *
 * @param beta  Roll-off factor, 0 to 1.
 * @param sps   Samples per symbol (>= 1).
 * @param span  One-sided filter span in symbols (>= 1).
 * @param[out] out   `2*span*sps + 1` floats.
 */
void dp_rrc_taps(double beta, int sps, int span, float *out);
/**
 * @brief Direct-sequence spread symbols by a binary chip code.
 *
 * The wfm-namespace alias of dp_wfm_dsss_spread():
 * `out[i*sf + j] = syms[i] * (code[j] ? -1 : +1)`, so each symbol is
 * repeated over @p sf chips with a per-chip sign flip. Only the first @p sf
 * chips of @p code are used. If @p sf < 1 or @p code_len < @p sf the spread
 * is refused and the output is zeroed instead (`syms_len * sf` slots, none
 * when @p sf < 1); no error is raised.
 *
 * @param syms      Complex data symbols.
 * @param syms_len  Number of symbols in @p syms.
 * @param code      Chip code, one chip per byte, 0 or 1.
 * @param code_len  Number of chips in @p code (must be >= @p sf).
 * @param sf        Spreading factor, chips per symbol (>= 1).
 * @param[out] out       `syms_len * sf` chips.
 */
void dp_dsss_spread(const float _Complex *syms, size_t syms_len, const uint8_t *code, size_t code_len, int sf, float _Complex *out);
/**
 * @brief Analytic root-raised-cosine pulse at arbitrary times.
 *
 * Evaluates the header-inline dp_wfm_rrc_h() at each `t[i]`: the
 * unnormalized RRC impulse response (peak `1 - beta + 4*beta/pi` at
 * t = 0), with the t = 0 and t = +-1/(4*beta) singularities replaced by
 * their closed-form limits. Use it when the pulse is needed off the integer
 * sample grid; dp_rrc_taps() remains the call for filter taps. If @p beta
 * is outside 0 to 1 (or NaN) the output is zeroed instead; no error is
 * raised.
 *
 * @param t      Times in symbol periods, relative to the pulse center.
 * @param t_len  Number of entries in @p t (and in @p out).
 * @param[out] out    `t_len` values, `out[i] = h(t[i])`.
 * @param beta   Roll-off factor, 0 to 1.
 */
void dp_rrc_h(const double *t, size_t t_len, double *out, double beta);
/**
 * @brief Analytic raised-cosine (matched RRC pair) pulse at arbitrary
 *        times.
 *
 * Evaluates the header-inline dp_wfm_rc_h() at each `t[i]`: the full raised
 * cosine, normalized to g(0) = 1 and zero at every nonzero integer t, i.e.
 * the matched-filter output a TX/RX RRC pair delivers at timing offset t.
 * The t = +-1/(2*beta) singularity uses its closed-form limit. If @p beta
 * is outside 0 to 1 (or NaN) the output is zeroed instead; no error is
 * raised.
 *
 * @param t      Times in symbol periods, relative to the pulse center.
 * @param t_len  Number of entries in @p t (and in @p out).
 * @param[out] out    `t_len` values, `out[i] = g(t[i])`.
 * @param beta   Roll-off factor, 0 to 1.
 */
void dp_rc_h(const double *t, size_t t_len, double *out, double beta);
/**
 * @brief A Field's bits from its text form -- the one door from text to the
 *        bits every frame object takes.
 *
 * The grammar is docs/design/frame-description.md §F.1, read once by
 * @ref dp_wfm_field_parse and rendered once by @ref dp_wfm_field_render,
 * both inside @ref dp_wfm_field_bits; this is that call with the output
 * sized to fit. `0101` and `0x1ACFFC1D` are literals, `pn:LEN:REG[:SEED
 * [:POLY]][:galois|fibonacci]`, `gold:LEN:REG:TA:SA:TB:SB` and `dotted:LEN`
 * are generated, and any of them takes `*REPS`. Text outside the grammar is
 * refused, never repaired: `pn::10`, `12abc` and `0102` all raise.
 *
 * @param spec  NUL-terminated Field text.
 * @param out   receives the bits, one per byte, 0 or 1; sized by
 *              `dp_wfm_field_bits (spec, NULL, 0, NULL)`.
 * @param why   optional; as @ref dp_wfm_field_bits -- a STATIC sentence
 *              naming the refusal, NULL on success. The binding raises it
 *              as the ValueError's message.
 * @return the bits written, or 0 on refusal (the binding raises).
 *
 * @code
 * >>> from doppler.wfm import field_bits
 * >>> field_bits("0x1A").tolist()          # hex, MSB first
 * [0, 0, 0, 1, 1, 0, 1, 0]
 * >>> field_bits("dotted:4*2").tolist()    # a repeat is the same bits again
 * [1, 0, 1, 0, 1, 0, 1, 0]
 * >>> len(field_bits("pn:1023:10"))        # an m-sequence, 10-bit register
 * 1023
 * >>> field_bits("pn::10")
 * Traceback (most recent call last):
 *     ...
 * ValueError: LEN, the output length in bits, must be a number > 0
 *
 * @endcode
 */
size_t dp_field_bits(const char * spec, uint8_t *out, const char **why);
/**
 * @brief Start and end frequency of the chirp that sweeps about a center.
 *
 * A chirp from `f0` to `f_end` pinned over `n` samples has instantaneous
 * frequency `f_mid + rate*u` Hz at sample `i`, `u = (i - center)/fs`
 * seconds, so it multiplies a block by
 * `exp(j*2*pi*(f_mid*u + rate*u**2/2))` up to one constant phase. This is
 * the single copy of that arithmetic (dp_wfm_synth_sweep_ends());
 * `doppler.wfm.rotate` takes it from here. Private: bound as
 * `doppler.wfm._sweep_ends`. Pure arithmetic: no state, nothing allocated.
 *
 * @param fs      Sample rate, Hz (> 0).
 * @param f_mid   Frequency at the center, Hz.
 * @param rate    Sweep rate, Hz per second.
 * @param n       Samples the sweep spans.
 * @param center  Sample index of the sweep's center (need not be an
 *                integer).
 * @param[out] out     Two doubles: `out[0]` = start frequency f0 (Hz),
 *                `out[1]` = end frequency f_end (Hz).
 *
 * @code
 * >>> from doppler.wfm import _sweep_ends
 * >>> f0, f_end = _sweep_ends(1.0, 0.0, 1e-4, 1001, 500.0)
 * >>> round(float(f0), 6), round(float(f_end), 6)
 * (-0.04995, 0.05015)
 * @endcode
 */
void dp__sweep_ends(double fs, double f_mid, double rate, size_t n, double center, double *out);
/**
 * @brief A Zadoff-Chu sequence of root @p u and length @p n_zc.
 *
 * The wfm-namespace door to @ref dp_wfm_zadoff_chu, with the output sized
 * to fit. Two public names for one function, because jm binds a module
 * function through a symbol of its own name and signature: this one is
 * the binding's, and C callers use the kernel, which takes a capacity.
 * The sequence is `exp(-j pi u n (n + c) / n_zc)`, `c = 1` at an odd
 * length and 0 at an even one. 3GPP defines odd lengths only, with
 * `c = 1` (TS 36.211 6.11.1.1); the even case is the general Zadoff-Chu
 * definition. Unit magnitude, and zero periodic autocorrelation at every
 * nonzero lag when @p u is coprime to @p n_zc.
 *
 * @param u     the root, 1 to `n_zc - 1`, coprime to @p n_zc.
 * @param n_zc  the length, 2 to 2**20.
 * @param out   receives @p n_zc elements; sized by
 *              `dp_wfm_zadoff_chu (u, n_zc, NULL, 0, NULL)`.
 * @param why   optional; the refusal as a static sentence, which the
 *              binding raises as the ValueError's message.
 * @return @p n_zc, or 0 on a refusal (the binding raises).
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import zadoff_chu
 * >>> zc = zadoff_chu(25, 63)                  # LTE PSS root 25
 * >>> zc.dtype, len(zc)
 * (dtype('complex64'), 63)
 * >>> bool(np.allclose(np.abs(zc), 1))
 * True
 * >>> lag1 = np.vdot(zc, np.roll(zc, -1)) / 63  # periodic autocorrelation
 * >>> bool(abs(lag1) < 1e-6)
 * True
 * >>> pss = np.delete(zc, 31)                  # the 62 subcarriers, DC dropped
 * >>> len(pss)
 * 62
 * >>> zadoff_chu(21, 63)
 * Traceback (most recent call last):
 *     ...
 * ValueError: the root shares a factor with the length
 *
 * @endcode
 */
size_t dp_zadoff_chu(uint32_t u, uint32_t n_zc, float _Complex *out, const char **why);
#ifdef __cplusplus
}
#endif

#endif /* WFM_CORE_H */

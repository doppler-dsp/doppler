/**
 * @file cellular_core.h
 * @brief LTE and NR downlink carriers as layouts over the OFDM modulator,
 *        and 3GPP's pseudo-random sequence.
 *
 * A Downlink builds one radio frame (10 ms, 140 OFDM symbols at 15 kHz)
 * of an LTE (TS 36.211) or NR (TS 38.211) downlink carrier onto an
 * @ref dp_ofdm_state_t. The layout says which subcarriers are occupied,
 * which resource elements carry the reference and primary synchronization
 * signals, and each symbol's cyclic prefix. It maps payload bits to the
 * points that layout takes, and renders the frame. Nothing standard-shaped
 * enters ofdm_core: this is a caller of it, as wlan_core is.
 * docs/design/cellular.md is the design: the use cases, the layout table,
 * the declared deviations, and the clause each number was read from.
 *
 * ## The layout
 *
 * One class of `n_fft` (`fs = n_fft * 15 kHz`), its occupied subcarriers
 * `12 n_rb` around DC; LTE leaves DC empty (36.211 6.12), NR occupies it
 * (38.211 5.3.1). The scale is `1 / sqrt(12 n_rb)`, unit power over the
 * occupied band. The cyclic prefix is `160 n_fft / 2048` on symbols 0 and 7
 * of each subframe and `144 n_fft / 2048` on the rest, both standards'
 * normal prefix at 15 kHz.
 *
 * Each resource element is one of three kinds:
 *
 * - **a fixed entry**: a reference or primary sync value, or a zero the
 *   standard reserves; the modulator places it;
 * - **a stand-in**: a channel this object does not model (the control
 *   region, SSS and PBCH), carried as QPSK payload on the resource elements
 *   the standard gives it, so the grid is as loaded as a real carrier's;
 * - **payload**: everything else, at `constellation`.
 *
 * Later kinds take precedence: a pilot overwrites a stand-in, and the sync
 * signal both. In layout order, symbol by symbol and by ascending
 * subcarrier, stand-ins take 2 payload bits and payload elements
 * `log2(M)`, so there is one data path and a receiver that knows the layout
 * recovers every bit.
 *
 * | | LTE | NR |
 * |---|---|---|
 * | reference | CRS port 0, symbols 0 and 4 of each slot (36.211 6.10.1) | DM-RS type 1, CDM group 0, symbol 2 of each slot (38.211 7.4.1.1) |
 * | sync | PSS, symbol 6 of slots 0 and 10, Zadoff-Chu (6.11.1) | SS/PBCH block at symbols 2..5, centered: PSS m-sequence, SSS, PBCH (7.4.2.2, 7.4.3.1) |
 * | stand-ins | control (`control_symbols` of each subframe), SSS (symbol 5 of slots 0 and 10), PBCH (slot 1, symbols 0..3, 72 subcarriers) | CORESET (`control_symbols` of each slot), SSS and PBCH |
 * | reserved zeros | 5 each side of PSS and SSS; `i % 3 == v_shift % 3` on PBCH's first two symbols and each subframe's first control symbol | the block's unused elements |
 *
 * The numbers each standard fixes, and which choices the object makes for
 * higher layers (NR's `dmrs-TypeA-Position = pos2`, one SS/PBCH block a
 * frame), are docs/design/cellular.md's section 4.
 *
 * ## The modulation
 *
 * 3GPP's modulation mapper (TS 38.211 5.1, identical to 36.211 7.1): bits
 * `b0 b1 ...` of a group, `I` from the even-indexed bits and `Q` from the
 * odd, `b0` and `b1` the signs, so 16-QAM is
 * `((1 - 2 b0)(2 - (1 - 2 b2)) + j (1 - 2 b1)(2 - (1 - 2 b3))) / sqrt(10)`.
 * The library's QAM mapper (dp_qam_map) labels its points another way, so
 * the object carries the standard's labels as a table.
 *
 * @code
 * #include <stdlib.h>
 *
 * int
 * main (void)
 * {
 *   // a 1.4 MHz LTE carrier at 1.92 MHz, cell 7
 *   dp_cellular_state_t *d
 *       = dp_cellular_create (DP_CELLULAR_LTE, 6u, 7u, DP_CELLULAR_QAM16, 0u, 0u,
 *                             0u, NULL);
 *   if (!d)
 *     return 1;
 *   // all-zero payload; dp_x* abort on out-of-memory (clib_common.h)
 *   uint8_t        *bits = dp_xcalloc (d->data_bits, 1);
 *   float _Complex *x    = dp_xmallocn (d->frame_len, sizeof *x);
 *   int64_t n = dp_cellular_frame (d, bits, d->data_bits, x, d->frame_len,
 *                                  NULL);
 *   int bad = n != (int64_t)d->frame_len || d->frame_len != 19200u;
 *   free (bits);
 *   free (x);
 *   dp_cellular_destroy (d);
 *   return bad;
 * }
 * @endcode
 */
#ifndef DP_CELLULAR_CORE_H
#define DP_CELLULAR_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/ofdm/ofdm_core.h"
#include "doppler/gold/gold_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/pn/pn_core.h"
#ifdef __cplusplus
extern "C" {
#endif

/** @brief `standard`: LTE, TS 36.211. */
#define DP_CELLULAR_LTE 0
/** @brief `standard`: NR at 15 kHz, normal prefix, TS 38.211. */
#define DP_CELLULAR_NR 1

/** @brief `constellation`: QPSK, 2 bits an element. */
#define DP_CELLULAR_QPSK 0
/** @brief `constellation`: 16-QAM, 4 bits an element. */
#define DP_CELLULAR_QAM16 1
/** @brief `constellation`: 64-QAM, 6 bits an element. */
#define DP_CELLULAR_QAM64 2
/** @brief `constellation`: 256-QAM, 8 bits an element. */
#define DP_CELLULAR_QAM256 3

/** @brief OFDM symbols in a radio frame: 10 ms at 15 kHz, normal prefix.
 *  14 a 1 ms subframe: LTE's 7 a slot (TS 36.211 Table 6.2.3-1, at its
 *  15 kHz), NR's 14 a slot of 1 ms at mu = 0 (TS 38.211 Tables 4.2-1 and
 *  4.3.2-1). */
#define DP_CELLULAR_N_SYM 140u

/** @brief A resource element that takes payload at `constellation`. */
#define DP_CELLULAR_RE_DATA 0u
/** @brief A resource element of a stand-in channel: payload as QPSK. */
#define DP_CELLULAR_RE_STANDIN 1u
/** @brief A resource element the modulator fixes: a pilot, a sync value,
 *  or a reserved zero. */
#define DP_CELLULAR_RE_FIXED 2u

/**
 * @brief Downlink state: the configuration, the layout it built, and what
 *        follows from them. Every field is set by dp_cellular_create() and
 *        read-only after.
 *
 * Allocate with dp_cellular_create().
 */
typedef struct {
    int      standard;        /**< DP_CELLULAR_LTE or DP_CELLULAR_NR */
    uint32_t n_rb;            /**< resource blocks, the default resolved */
    uint32_t cell_id;         /**< N_ID^cell */
    int      constellation;   /**< a DP_CELLULAR_QPSK.. value */
    uint32_t n_fft;           /**< transform length, the default resolved */
    uint32_t control_symbols; /**< control region, the default resolved */
    uint32_t window;          /**< cross-fade, samples */
    uint32_t bits;            /**< payload bits an element: 2, 4, 6 or 8 */
    uint32_t n_occ;           /**< occupied subcarriers, `12 n_rb` */
    uint8_t *kind;            /**< `DP_CELLULAR_N_SYM * n_occ` DP_CELLULAR_RE_*
                                   values, symbol-major, ascending
                                   subcarrier */
    size_t   n_points;        /**< points a frame takes: payload and
                                   stand-in elements */
    float _Complex *pts;      /**< scratch: one frame's points */
    dp_ofdm_state_t *ofdm;    /**< the layout, built at create */

    size_t data_bits;         /**< payload bits a radio frame takes */
    size_t frame_len;         /**< samples in a radio frame, fs * 10 ms */
    double fs;                /**< sample rate in Hz, n_fft * 15 kHz */
} dp_cellular_state_t;

/**
 * @brief Create a Downlink: one radio frame's layout for a standard and a
 *        cell, built onto its own Ofdm.
 *
 * Every argument has a standard default: `standard = DP_CELLULAR_LTE` and the
 * zeros alone give LTE's 20 MHz carrier at 30.72 MHz.
 *
 * @param standard         DP_CELLULAR_LTE or DP_CELLULAR_NR.
 * @param n_rb             Resource blocks: LTE 6 to 110 (36.211 6.2.1); NR
 *                         20 to 270, the 15 kHz row of 38.101-1 Table
 *                         5.3.2-1 from the first carrier its 20-block SS/PBCH
 *                         block fits. 0 is the standard's 20 MHz carrier:
 *                         LTE 100, NR 106.
 * @param cell_id          N_ID^cell: LTE 0 to 503, NR 0 to 1007.
 * @param constellation    DP_CELLULAR_QPSK, DP_CELLULAR_QAM16,
 *                         DP_CELLULAR_QAM64 or DP_CELLULAR_QAM256: the
 *                         payload's, on every resource block.
 * @param n_fft            The transform length, a multiple of 128 up to
 *                         65536 that holds the occupied subcarriers (above
 *                         `12 n_rb` for LTE, whose DC is empty; at least it
 *                         for NR). 0 is the smallest power of two that does,
 *                         at least 128: 2048 (30.72 MHz) at 100 or 106.
 * @param control_symbols  OFDM symbols of control region, 1 to 3, or 2 to
 *                         4 for LTE at 10 resource blocks or fewer (TS
 *                         36.211 Table 6.7-1; NR's CORESET, TS 38.211
 *                         7.3.2.2); 0 is LTE's 2 or NR's 1, legal at every
 *                         n_rb. A choice, not the standard's.
 * @param window           The raised-cosine cross-fade between OFDM symbols
 *                         in samples, no longer than the shorter prefix,
 *                         `144 n_fft / 2048`. 0 is none.
 * @param why              Set to a static reason on refusal; may be NULL.
 * @return The state, or NULL when an argument is refused (@p why names
 *         it).
 * @note Caller must call dp_cellular_destroy() when done.
 *
 * @code
 * >>> from doppler.cellular import Downlink
 * >>> d = Downlink()                      # LTE, 20 MHz
 * >>> d.fs, d.frame_len, d.n_rb
 * (30720000.0, 307200, 100)
 * >>> Downlink(standard="nr").n_rb        # NR's 20 MHz carrier
 * 106
 * >>> Downlink(standard="nr", n_rb=15)
 * Traceback (most recent call last):
 *     ...
 * ValueError: n_rb is 20 to 270 for nr
 * @endcode
 */
dp_cellular_state_t *dp_cellular_create(int standard, uint32_t n_rb, uint32_t cell_id, int constellation, uint32_t n_fft, uint32_t control_symbols, uint32_t window, const char **why);

/**
 * @brief The resource blocks a standard's carrier of @p bandwidth occupies
 *        at 15 kHz, read from the standard's table. C only: the waveform
 *        generator's `ofdm` source picks `n_rb` by it.
 *
 * LTE is TS 36.101 Table 5.6-1: 1.4, 3, 5, 10, 15 and 20 MHz are 6, 15, 25,
 * 50, 75 and 100. NR is the 15 kHz row of TS 38.101-1 Table 5.3.2-1 from
 * 5 MHz: 5, 7, 10, 15, 20, 25, 30, 35, 40, 45 and 50 MHz are 25, 35, 52, 79,
 * 106, 133, 160, 188, 216, 242 and 270. The table's 3 MHz, 15 blocks, is
 * left out: the 20-block SS/PBCH block does not fit it, and
 * dp_cellular_create() refuses it.
 *
 * @param standard   DP_CELLULAR_LTE or DP_CELLULAR_NR.
 * @param bandwidth  The channel bandwidth in Hz, exactly a table's value.
 * @return The resource blocks, or 0 when the table has no such bandwidth
 *         or @p standard is neither.
 *
 * @code
 * #include <doppler/cellular/cellular_core.h>
 *
 * int
 * main (void)
 * {
 *   return dp_cellular_n_rb_for_bandwidth (DP_CELLULAR_LTE, 1.4e6) != 6u
 *          || dp_cellular_n_rb_for_bandwidth (DP_CELLULAR_NR, 20e6) != 106u
 *          || dp_cellular_n_rb_for_bandwidth (DP_CELLULAR_NR, 3e6) != 0u;
 * }
 * @endcode
 */
uint32_t dp_cellular_n_rb_for_bandwidth(int standard, double bandwidth);

/**
 * @brief The transform length dp_cellular_create() takes when given
 *        `n_fft = 0`: the smallest power of two, at least 128, that holds
 *        the occupied subcarriers (above `12 n_rb` for LTE, whose DC is
 *        empty; `12 n_rb` for NR). C only.
 *
 * @param standard  DP_CELLULAR_LTE or DP_CELLULAR_NR; another is read as NR.
 * @param n_rb      Resource blocks, already resolved (not 0).
 * @return The default `n_fft`: 2048 at 100 or 106 blocks, 128 at LTE's 6;
 *         0 when no 32-bit power of two holds them (`n_rb` past
 *         178,956,970).
 */
uint32_t dp_cellular_n_fft_default(int standard, uint32_t n_rb);

/**
 * @brief The control region dp_cellular_create() takes when given
 *        `control_symbols = 0`: LTE's 2 OFDM symbols a subframe, NR's 1 a
 *        slot. C only.
 *
 * @param standard  DP_CELLULAR_LTE or DP_CELLULAR_NR; another is read as NR.
 * @return 2 for LTE, 1 for NR.
 */
uint32_t dp_cellular_control_symbols_default(int standard);

/**
 * @brief Destroy a Downlink and release its layout.
 * @param state  May be NULL.
 */
void dp_cellular_destroy(dp_cellular_state_t *state);

/**
 * @brief Nothing to reset: a Downlink holds no running state. Each
 *        dp_cellular_frame() starts its Ofdm at the frame's first symbol.
 * @param state  Must be non-NULL.
 */
void dp_cellular_reset(dp_cellular_state_t *state);

/**
 * @brief The points dp_cellular_points() writes: `n_points`, whatever
 *        @p n_in is.
 * @param state  Must be non-NULL.
 * @param n_in   Ignored: a frame's point count is the layout's.
 * @return The frame's payload and stand-in elements.
 */
size_t dp_cellular_points_max_out(dp_cellular_state_t *state, size_t n_in);

/**
 * @brief A radio frame's points, in the order the layout takes them.
 *
 * Symbol by symbol, by ascending subcarrier, every element that is not
 * fixed: a payload element maps `bits` payload bits by 3GPP's mapper at
 * `constellation`, a stand-in 2 bits as QPSK. Fixed entries are the
 * modulator's and are not among them. These are exactly the points
 * dp_ofdm_modulate() takes to render the frame through this object's
 * layout.
 *
 * @param state    Must be non-NULL.
 * @param in       `data_bits` payload bits, one an element, each 0 or 1.
 * @param n_in     Must be `data_bits`.
 * @param out      Receives `n_points` points.
 * @param max_out  Capacity of @p out; at least `n_points`.
 * @param why      Set to a static reason on refusal; may be NULL.
 * @return `n_points`, or -1 on a refusal: @p n_in is not `data_bits`, a bit
 *         is not 0 or 1, or @p max_out is short.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.cellular import Downlink
 * >>> d = Downlink(n_rb=6, constellation="qpsk")
 * >>> p = d.points(np.zeros(d.data_bits, np.uint8))
 * >>> len(p) * 2 == d.data_bits          # QPSK and stand-ins: 2 bits each
 * True
 * >>> bool(np.allclose(p, (1 + 1j) / np.sqrt(2)))   # 00 is (1 + j)/sqrt 2
 * True
 * @endcode
 */
int64_t dp_cellular_points(dp_cellular_state_t *state, const uint8_t *in, size_t n_in, float _Complex *out, size_t max_out, const char **why);

/**
 * @brief The samples dp_cellular_frame() writes: `frame_len`, whatever
 *        @p n_in is.
 * @param state  Must be non-NULL.
 * @param n_in   Ignored: a frame's length is the layout's.
 * @return `frame_len`.
 */
size_t dp_cellular_frame_max_out(dp_cellular_state_t *state, size_t n_in);

/**
 * @brief Render one radio frame from its payload bits.
 *
 * Maps the bits as dp_cellular_points() does and modulates them through the
 * layout from its first symbol: `frame_len` samples at `fs`, unit mean
 * power over the occupied band. Each call is one frame on its own, so a
 * window rises from silence at its start and the tail past its end is
 * dropped. dp_cellular_frame_tail() keeps it, for frames played back to
 * back.
 *
 * @param state    Must be non-NULL.
 * @param in       `data_bits` payload bits, one an element, each 0 or 1.
 * @param n_in     Must be `data_bits`.
 * @param out      Receives `frame_len` samples.
 * @param max_out  Capacity of @p out; at least `frame_len`.
 * @param why      Set to a static reason on refusal; may be NULL.
 * @return `frame_len`, or -1 on a refusal, as dp_cellular_points().
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.cellular import Downlink
 * >>> d = Downlink(standard="nr", n_rb=24)
 * >>> rng = np.random.default_rng(1)
 * >>> x = d.frame(rng.integers(0, 2, d.data_bits, dtype=np.uint8))
 * >>> len(x) == d.frame_len == round(d.fs / 100)
 * True
 * >>> round(float(np.mean(np.abs(x) ** 2)), 2)
 * 1.0
 * @endcode
 */
int64_t dp_cellular_frame(dp_cellular_state_t *state, const uint8_t *in, size_t n_in, float _Complex *out, size_t max_out, const char **why);

/**
 * @brief Render one radio frame and the window's tail past its end.
 *
 * As dp_cellular_frame(), then `window` samples more: the last symbol's
 * window continued past the frame. Added onto the first `window` samples of
 * the next frame, which rise from silence, it gives the overlap-add an
 * unbroken carrier has at every symbol boundary, so radio frames rendered
 * one by one and summed at their seams are one continuous downlink. The
 * waveform generator's renderer plays frames this way
 * (dp_wfm_synth_attach_frames_overlap()). C only: a Python caller wanting a
 * continuous carrier uses the waveform generator.
 *
 * @param state    Must be non-NULL.
 * @param in       `data_bits` payload bits, one an element, each 0 or 1.
 * @param n_in     Must be `data_bits`.
 * @param out      Receives `frame_len + window` samples; with a window of 0
 *                 the frame alone.
 * @param max_out  Capacity of @p out; at least `frame_len + window`.
 * @param why      Set to a static reason on refusal; may be NULL.
 * @return `frame_len + window`, or -1 on a refusal.
 *
 * @code
 * #include <doppler/cellular/cellular_core.h>
 * #include <stdlib.h>
 *
 * int
 * main (void)
 * {
 *   // 1.4 MHz LTE with a 4-sample window
 *   dp_cellular_state_t *d = dp_cellular_create (
 *       DP_CELLULAR_LTE, 6u, 0u, DP_CELLULAR_QPSK, 0u, 0u, 4u, NULL);
 *   if (!d)
 *     return 1;
 *   uint8_t        *bits = dp_xcalloc (d->data_bits, 1);
 *   float _Complex *x    = dp_xmallocn (d->frame_len + 4u, sizeof *x);
 *   int64_t n = dp_cellular_frame_tail (d, bits, d->data_bits, x,
 *                                       d->frame_len + 4u, NULL);
 *   // the tail is the window's fall: not silent
 *   int bad = n != (int64_t)(d->frame_len + 4u) || x[d->frame_len] == 0.0f;
 *   free (bits);
 *   free (x);
 *   dp_cellular_destroy (d);
 *   return bad;
 * }
 * @endcode
 */
int64_t dp_cellular_frame_tail(dp_cellular_state_t *state, const uint8_t *in,
                               size_t n_in, float _Complex *out,
                               size_t max_out, const char **why);

/**
 * @brief 3GPP's QPSK reference sequence `r(m)` for a `c_init`.
 *
 * `r(m) = ((1 - 2 c(2m)) + j (1 - 2 c(2m + 1))) / sqrt(2)` over the
 * pseudo-random sequence `c(n)` of dp_cellular_gold_create(): LTE's
 * cell-specific reference signal (36.211 6.10.1.1) and NR's PDSCH DM-RS
 * (38.211 7.4.1.1.1) are this sequence at their own `c_init`.
 *
 * @param c_init  0 to `2^31 - 1`.
 * @param out     Receives @p n values `r(0) .. r(n - 1)`.
 * @param n       The count.
 * @return @p n, or 0 when @p c_init is `2^31` or above.
 *
 * @code
 * #include <math.h>
 *
 * int
 * main (void)
 * {
 *   float _Complex r[4];
 *   // c(0 .. 7) at c_init = 1 is 0 0 0 0 0 0 1 0 (dp_cellular_gold_create)
 *   if (dp_cellular_rs_sequence (1u, r, 4) != 4)
 *     return 1;
 *   const float a = 1.0f / sqrtf (2.0f);
 *   return cabsf (r[0] - (a + a * I)) > 1e-6f
 *          || cabsf (r[3] - (-a + a * I)) > 1e-6f;
 * }
 * @endcode
 */
size_t dp_cellular_rs_sequence(uint32_t c_init, float _Complex *out, size_t n);

/** @brief The outputs 3GPP's pseudo-random sequence discards: `Nc = 1600`
 *  (TS 36.211 7.2, TS 38.211 5.2.1). */
#define DP_CELLULAR_GOLD_NC 1600u

/**
 * @brief 3GPP's pseudo-random sequence `c(n)` as a Gold generator: the
 *        `Gold3gpp` view's constructor.
 *
 * TS 36.211 7.2 and TS 38.211 5.2.1 print the same sequence:
 * `c(n) = (x1(n + Nc) + x2(n + Nc)) mod 2` with `Nc = 1600`,
 * `x1(n + 31) = (x1(n + 3) + x1(n)) mod 2`,
 * `x2(n + 31) = (x2(n + 3) + x2(n + 2) + x2(n + 1) + x2(n)) mod 2`,
 * `x1(0) = 1` and `x1(n) = 0` for `n = 1 .. 30`, and
 * `c_init = sum x2(i) 2^i` for `i = 0 .. 30`.
 *
 * That is a length-31 @ref dp_gold_state_t. A register outputs its top
 * stage and takes the feedback at stage 1, so `x(n)` sits at bit 30 and
 * `x(n + k)` at bit `30 - k`. Register A's taps are bits 30 and 27 and its
 * seed `1 << 30`; register B's taps are bits 30 to 27 and its seed is
 * @p c_init with its 31 bits reversed. The generator is then stepped
 * `Nc` times and the registers become the seeds, so the first chip
 * dp_gold_generate() returns is `c(0)`, and dp_gold_reset() returns to it.
 * gold_core.h names no standard: this constructor is the cellular
 * module's, and the state is the Gold's, freed by dp_gold_destroy().
 *
 * `c_init = 0` is the standard's too (NR's PBCH scrambling at cell id 0):
 * `x2` is then zero throughout and `c(n)` is `x1(n + Nc)`. Gold's own
 * create() refuses a zero seed, so this constructor loads it itself.
 *
 * @param c_init  The standard's `c_init`, 0 to `2^31 - 1`.
 * @return The state, or NULL when @p c_init is `2^31` or above, or on
 *         allocation failure.
 *
 * @code
 * >>> from doppler.cellular import Gold3gpp
 * >>> g = Gold3gpp(c_init=1)
 * >>> g.generate(16).tolist()          # c(0) .. c(15)
 * [0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 1]
 * >>> g.reset()
 * >>> g.generate(4).tolist()           # reset() returns to c(0)
 * [0, 0, 0, 0]
 * >>> Gold3gpp(c_init=2**31)
 * Traceback (most recent call last):
 *     ...
 * ValueError: c_init is 0 to 2**31 - 1
 * @endcode
 */
dp_gold_state_t *dp_cellular_gold_create(uint32_t c_init);
#ifdef __cplusplus
}
#endif

#endif /* DP_CELLULAR_CORE_H */

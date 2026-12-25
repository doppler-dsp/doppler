/**
 * @file specan_core.h
 * @brief Specan — natural-parameter spectrum analyzer (DDC + averaging PSD).
 *
 * A streaming spectrum analyzer that speaks the *instrument* parameters an
 * operator already knows — center frequency, span, resolution bandwidth (RBW),
 * and reference level — instead of the DSP knobs (transform length, Kaiser
 * beta) underneath them.  It is the C-first home for the mapping
 * that ``doppler.specan``'s engine used to hand-roll in Python.
 *
 * It composes the existing library, re-implementing nothing:
 *
 * ```
 * cf32 in (fs_in)  →  Ddc  (mix center→DC, decimate to fs_out = span·1.28)
 *                  →  PSD (Kaiser window → FFT → cg²-normalised power,
 *                            averaged over `navg` segments)
 *                  →  crop to the central ±span/2 display band
 *                  →  dB + ref offset  →  float display spectrum
 * ```
 *
 * - ::dp_ddc_state_t is the tuner/decimator (LO mix + RateConverter cascade);
 *   retuning the center is a cheap, seamless LO phase change.
 * - ::dp_psd_state_t is the one averaging-PSD core shared with the measurement
 *   suite; `navg = 1` gives a responsive single-periodogram frame, larger
 *   `navg` trades update rate for a smoother, lower-variance trace.
 *
 * The display band length and the bin→frequency map are fixed at create time:
 * bin `i` of the returned spectrum maps to
 * ``center + (i − disp_n/2)·fs_out/nfft`` Hz.  Peaks are intentionally NOT
 * computed here — compose ::dp_find_peaks_f32 on the returned trace.
 *
 * Lifecycle: create → (execute / retune / reset)* → destroy.
 *
 * @code
 * // 200 kHz span, 500 Hz RBW around DC of a 2.048 MHz cf32 stream
 * dp_specan_state_t *sa = dp_specan_create(2.048e6, 200e3, 500.0, 0.0, 0.0,
 *                                    0.0, 1.0, 0, 1);
 * float disp[8192];
 * size_t n = dp_specan_execute(sa, iq, 65536, disp, 8192);  // 0 until a frame
 * dp_specan_destroy(sa);
 * @endcode
 */
#ifndef DP_SPECAN_CORE_H
#define DP_SPECAN_CORE_H

#include "doppler/ddc/ddc_core.h"
#include "doppler/psd/psd_core.h"
#include "doppler/dp_state.h"
#include "doppler/dp_complex.h"
#include <stddef.h>
#include "doppler/lo/lo_core.h"
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/fir/fir_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/acc_trace/acc_trace_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/agc/agc_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Specan state.  Allocate with dp_specan_create().
   */
  typedef struct
  {
    dp_ddc_state_t   *ddc;      /**< Tuner + decimator (mix to DC, resample).   */
    dp_psd_state_t *psd;      /**< Averaging PSD at the decimated rate.       */
    float _Complex *scratch;  /**< Ddc output scratch, capacity scratch_cap.  */
    size_t scratch_cap;      /**< Elements allocated in @ref scratch.        */
    float _Complex *pend;     /**< Decimated samples awaiting a frame.        */
    size_t         pend_len; /**< Valid samples in @ref pend.                */
    size_t         pend_cap; /**< Elements allocated in @ref pend.           */
    float         *pwr;   /**< Two-sided linear power scratch, length nfft.*/
    double         fs_in; /**< Input sample rate, Hz.                     */
    double src_center;    /**< Source center frequency, Hz.              */
    double center;        /**< Display center frequency, Hz.             */
    double span;          /**< Display span, Hz (clamped to fs/1.28).    */
    double rbw;           /**< Realised resolution bandwidth, Hz.        */
    double offset_db;     /**< Additive dB offset on the display (dBm cal).*/
    double fs_out;        /**< Decimated rate, Hz (= span·1.28, ≤ fs_in).*/
    double beta;          /**< Kaiser beta realising @ref rbw (>= ~12).  */
    size_t n;             /**< Window length, a power of two >= 16.      */
    size_t nfft;          /**< Transform length, max(n, 512).            */
    size_t navg;          /**< Segments averaged per emitted frame.      */
    size_t disp_n;        /**< Display band length (cropped bins).       */
    size_t disp_lo;       /**< First display bin in the DC-centred array.*/
  } dp_specan_state_t;

  /**
   * @brief Create a natural-parameter spectrum analyzer.
   *
   * Derives the DSP from the instrument parameters (docs/design/specan.md):
   *
   * - `fs_out = 1.28·span`, so ±span/2 lands exactly on bin ±nfft/2.56. A
   *   span the input cannot supply is clamped to `fs/1.28`.
   * - The window `n` is the smallest power of two (at least 16) whose
   *   narrowest RBW, `2·fs_out/n` (a Kaiser ENBW of 2 bins, beta ~12,
   *   sidelobes ~-90 dB), does not exceed `rbw`. The transform is
   *   `nfft = max(n, 512)`: zero-padded only when the window is shorter than
   *   the 512 points the display needs (401 bins).
   * - Kaiser `beta` widens the ENBW, from 2 up to 4 bins, to meet `rbw`. The
   *   widest RBW is 4 bins of the shortest window, `fs_out/4`; wider is
   *   clamped. Auto (`rbw` 0) is `span/100`.
   *
   * dp_specan_state_t::rbw and dp_specan_state_t::span hold what was realised,
   * which a clamp can make differ from the request.
   *
   * @param fs          Input sample rate (Hz).  Must be > 0.
   * @param span        Display span (Hz).  0 = auto, the whole input band
   *                    (fs/1.28); negative is refused.
   * @param rbw         Resolution bandwidth (Hz).  0 = auto (span/100);
   *                    negative is refused.
   * @param src_center  Source center frequency (Hz); the input band is centred
   *                    here, so the analyzer mixes (center − src_center) to
   * DC.
   * @param center      Desired display center frequency (Hz).
   * @param offset_db   Additive dB offset on the display spectrum, applied on
   *                    top of dBFS (e.g. a dBm calibration the application
   *                    computes from a reference level).
   * @param full_scale  Amplitude that reads 0 dBFS (> 0).  Ignored if bits > 0.
   * @param bits        ADC depth: bits>0 sets the 0-dBFS reference to
   *                    2^(bits-1) in the shared PSD core (the single source of
   *                    truth for the dBFS reference).
   * @param navg        Segments averaged per emitted frame (>= 1).
   * @return Heap-allocated state, or NULL on invalid argument or OOM.
   * @note Caller must call dp_specan_destroy() when done.  Argument order keeps
   * the required parameters (fs, span, rbw) first, matching the generated
   *       constructor's hoisting of jm `required` init params.
   *
   * @code
   * >>> from doppler.analyzer import Specan
   * >>> sa = Specan(fs=2.048e6, span=200e3, rbw=500.0)
   * >>> sa.fs_out
   * 256000.0
   * >>> sa.nfft, sa.display_size
   * (1024, 801)
   * >>> round(sa.rbw)
   * 500
   * @endcode
   */
  dp_specan_state_t *dp_specan_create (double fs, double span, double rbw,
                                 double src_center, double center,
                                 double offset_db, double full_scale,
                                 size_t bits, size_t navg);

  /**
   * @brief Destroy a Specan instance and release all memory.
   * @param state  May be NULL (no-op).
   */
  void dp_specan_destroy (dp_specan_state_t *state);

  /**
   * @brief Drop pending samples and the running average; LO/filter history
   * zero.
   * @param state  Must be non-NULL.
   */
  void dp_specan_reset (dp_specan_state_t *state);

  /**
   * @brief Output capacity dp_specan_execute() needs: the display length.
   * @param state  Must be non-NULL.
   * @return dp_specan_state_t::disp_n, fixed at create().
   */
  size_t dp_specan_execute_max_out (dp_specan_state_t *state);

  /**
   * @brief Mix, decimate, average and return one display spectrum, or nothing.
   *
   * Feeds @p x through the Ddc, buffers the decimated output, and once
   * `n·navg` decimated samples are available windows + FFTs + averages them
   * into a fresh frame, crops the central ±span/2 band and writes it in dBFS
   * (+ offset_db). When more than one frame's worth is pending, only the
   * newest complete window is averaged and older samples are dropped, so a
   * display that cannot keep up shows the latest frame. Returns 0 (writing
   * nothing) until a frame is ready — the binding
   * maps that to Python ``None``.
   *
   * @param state    Must be non-NULL.
   * @param x        cf32 input block (C-only; the binding passes it).
   * @param x_len    Number of input samples (C-only).
   * @param out      Display-spectrum buffer, dB (C-only).
   * @param max_out  Capacity of @p out (C-only); >= disp_n is sufficient.
   * @return Display bins written (min(disp_n, @p max_out)), or 0 if no frame
   *         is ready yet.
   *
   * @code
   * >>> from doppler.analyzer import Specan
   * >>> import numpy as np
   * >>> sa = Specan(fs=2.048e6, span=200e3, rbw=500.0, navg=1)
   * >>> sa.execute(np.zeros(64, dtype=np.complex64)) is None  # too few
   * True
   * >>> frame = sa.execute(np.zeros(65536, dtype=np.complex64))
   * >>> frame.shape, frame.dtype
   * ((801,), dtype('float32'))
   *
   * @endcode
   */
  size_t dp_specan_execute (dp_specan_state_t *state, const float _Complex *x,
                         size_t x_len, float *out, size_t max_out);

  /**
   * @brief Retune the display center without rebuilding the chain.
   *
   * Updates the Ddc LO phase increment (seamless across blocks — no resampler
   * or window reset) and drops pending samples so the next frame reflects only
   * the new tuning.  Changing the span or RBW requires a destroy + create (the
   * decimation rate and window length change).
   *
   * @param state   Must be non-NULL.
   * @param center  New display center frequency (Hz).
   */
  void dp_specan_retune (dp_specan_state_t *state, double center);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * ddc + psd children + the pending decimated samples (sized to n*navg);
 * display/rate config restored by create. */
/** @brief State-blob magic ('SPAN'); set_state() rejects any other. */
#define DP_SPECAN_STATE_MAGIC DP_FOURCC ('S','P','A','N')
/** @brief State-blob layout version; set_state() rejects any other. */
#define DP_SPECAN_STATE_VERSION 1u
/**
 * @brief Size in bytes of this analyzer's state blob.
 * @param state  Must be non-NULL.
 * @return Header + the Ddc and PSD child blobs + a u64 pending count + n*navg
 *         complex floats (the pending buffer at its fixed capacity).
 */
size_t dp_specan_state_bytes (const dp_specan_state_t *state);
/**
 * @brief Serialize the Ddc, PSD and pending decimated samples into @p blob.
 *
 * The pending buffer is zero-padded to n*navg samples so the blob size is a
 * fixed function of the configuration.  The display center itself is not
 * stored (see scripts/.mutator-state-exempt, #2079).
 *
 * @param state  Must be non-NULL.
 * @param blob   Destination; at least dp_specan_state_bytes() bytes.
 */
void dp_specan_get_state (const dp_specan_state_t *state, void *blob);
/**
 * @brief Restore an analyzer from a blob made by dp_specan_get_state().
 * @param state  Must be non-NULL, created with the same configuration.
 * @param blob   Source blob of dp_specan_state_bytes() bytes.
 * @return `DP_OK`, or `DP_ERR_INVALID` for a header mismatch (state
 *         untouched), a bad child blob, or a pending count above n*navg.
 *         The last two are detected after the children are read, so the
 *         Ddc/PSD may already be partly restored when they are refused.
 */
int dp_specan_set_state (dp_specan_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* SPECAN_CORE_H */

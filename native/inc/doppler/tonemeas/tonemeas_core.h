/**
 * @file tonemeas_core.h
 * @brief ToneMeasure — single-tone ADC/converter spectral measurement.
 *
 * Owns a window + zero-padded FFT and analyses one time-domain capture (real or
 * complex) into the full single-tone metric bag (::dp_tone_meas_t).  Each
 * component's power is integrated over its window MAIN LOBE and the noise sum
 * excludes the leakage bins around DC, the fundamental and each harmonic — the
 * IEEE Std 1241 method — so a full-scale tone reads ~0 dBFS regardless of where
 * it lands between FFT bins.
 *
 * Lifecycle: create -> `[analyze / analyze_complex / time_stats]*` -> destroy
 *
 * @code
 * // 16-bit ADC: window auto-picked for ~100 dB dynamic range.
 * dp_tonemeas_state_t *m = dp_tonemeas_create(8192, 1.0, 8, 1.0, 16, 0.0, 0);
 * dp_tone_meas_t r = dp_tonemeas_analyze(m, capture, 8192);  // r.enob, r.sfdr_dbc...
 * dp_tonemeas_destroy(m);
 * @endcode
 */
#ifndef DP_TONEMEAS_CORE_H
#define DP_TONEMEAS_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/measure/measure_core.h"
#include "doppler/psd/psd_core.h"
#include "doppler/dp_complex.h"
#include "doppler/fft/fft_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/acc_trace/acc_trace_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief ToneMeasure state: owned window, FFT plan and analysis scratch.
 *
 * Allocate with dp_tonemeas_create().  `nfft = next_pow_two(n * DP_MEASURE_PAD)` is the
 * zero-padded transform length; `enbw` is the window's equivalent-noise
 * bandwidth (bins); `lobe_bins` is the main-lobe half-width L over which a
 * component's power is integrated; `spur_guard_bins` (>= L) is the wider
 * fundamental keep-out used by the worst-spur search so the fundamental's own
 * sidelobes are never reported as a spur.
 */
typedef struct {
    dp_psd_state_t *psd;     /**< Owned averaging PSD core (window, FFT,
                                  frame mean, 0-dBFS reference).         */
    float         *pwr;     /**< Owned power-spectrum scratch, length
                                 nfft; overwritten by every call.      */
    unsigned char *excl;    /**< Owned DC/fundamental/harmonic exclusion
                                 mask scratch, length nfft.            */
    size_t        *hbin;    /**< Owned kept-harmonic bin scratch,
                                 n_harm + 1 slots, from create().      */
    double enbw;            /**< Window equivalent noise bandwidth, bins.    */
    double beta;            /**< Kaiser shape auto-selected at create()
                                 from the dynamic-range target.        */
    size_t lobe_bins;       /**< Window main-lobe half-width L, bins.        */
    size_t spur_guard_bins; /**< Fundamental keep-out half-width for the
                                 worst-spur search, bins (>= L).       */
    size_t n;               /**< Capture / frame length, samples.            */
    size_t nfft;            /**< Zero-padded transform length, bins.         */
    size_t n_harm;          /**< Harmonics tracked (k = 2..n_harm).     */
    double fs;              /**< Sample rate, Hz.                            */
    size_t dc_guard;        /**< Extra bins excluded beyond L around
                                 DC, from create().                    */
} dp_tonemeas_state_t;

/**
 * @brief Create a ToneMeasure analyser (auto Kaiser window).
 *
 * The window is always Kaiser; its shape is chosen automatically so the
 * sidelobes sit below the requested dynamic range (see
 * dp_measure_resolve_dr()), keeping the resolution bandwidth as fine as @p n
 * allows.  The realised RBW is reported back in every result
 * (::dp_tone_meas_t::rbw_hz).
 *
 * @param n                Capture/frame length (>= 2).
 * @param fs               Sample rate (Hz, > 0).
 * @param n_harmonics      Harmonics to track (k = 2..n_harmonics).  Its
 *                         n_harmonics + 1 bin slots are allocated here, so
 *                         a count whose slots do not fit in memory is
 *                         refused here, not at analysis.
 * @param full_scale       Amplitude that equals 0 dBFS (> 0).  Ignored if
 *                         bits > 0.
 * @param bits             ADC depth: bits>0 sets the 0-dBFS reference to
 *                         2^(bits-1) and, unless overridden, the dynamic-range
 *                         target (6.02*bits + 1.76 + headroom).
 * @param dynamic_range_db Explicit sidelobe/dynamic-range target (dB); used
 *                         when > 0, else derived from @p bits (or a deep
 *                         default when both are 0).
 * @param dc_guard         Extra bins excluded beyond L around DC.
 * @return Heap state, or NULL on bad args / allocation failure,
 *         including an @p n_harmonics too large to hold.
 * @note Caller must dp_tonemeas_destroy() when done.
 */
dp_tonemeas_state_t *dp_tonemeas_create(size_t n, double fs, size_t n_harmonics,
                                  double full_scale, size_t bits,
                                  double dynamic_range_db, size_t dc_guard);

/** @brief Destroy a ToneMeasure analyser. @param state May be NULL. */
void dp_tonemeas_destroy(dp_tonemeas_state_t *state);

/**
 * @brief Reset the analyser (a no-op: it holds no state between calls).
 *
 * Every analyze() / analyze_complex() / time_stats() / spectrum_dbfs() call
 * re-windows and re-transforms its own capture from scratch, so there is
 * nothing carried between calls to clear.  The method exists only so
 * ToneMeasure honours the same reset() contract as every other doppler object,
 * letting a generic pipeline reset each stage uniformly.
 *
 * @param state  The analyser (left unchanged).
 *
 * @code
 * >>> from doppler.measure import ToneMeasure
 * >>> m = ToneMeasure(n=4096, fs=1.0)
 * >>> m.reset()            # stateless: provided only for API uniformity
 * >>> m.reset() is None    # returns nothing; safe to call anytime
 * True
 *
 * @endcode
 */
void dp_tonemeas_reset(dp_tonemeas_state_t *state);

/**
 * @brief Analyse a real capture into the single-tone metric bag.
 *
 * The capture is cut into floor(@p n_in / n) non-overlapping frames of n
 * samples (a trailing partial frame is ignored); their windowed power
 * spectra are averaged and folded one-sided over `[0, fs/2]`.  0 dBFS is a
 * sine of peak amplitude full_scale.  The fundamental is the strongest bin
 * outside the DC guard; frequencies are in Hz.
 *
 * @param state  The analyser.  Its scratch is overwritten.
 * @param x      Real time-domain capture, @p n_in samples.
 * @param n_in   Number of samples in @p x; at least n for a result.
 * @return The metric record (by value).  All fields are zero when @p n_in
 *         holds no full frame of n samples.
 *
 * @code
 * >>> from doppler.measure import ToneMeasure
 * >>> import numpy as np
 * >>> n, t = 4096, np.arange(4096)
 * >>> # full-scale tone at 300 cycles + a 2nd harmonic 40 dB down
 * >>> x = (np.cos(2*np.pi*300*t/n)
 * ...      + 0.01*np.cos(2*np.pi*600*t/n)).astype(np.float32)
 * >>> r = ToneMeasure(n=n, fs=1.0).analyze(x)
 * >>> type(r).__name__
 * 'ToneMetrics'
 * >>> abs(r.fund_dbfs) < 0.1, round(r.thd, 1)  # 0 dBFS tone, THD -40
 * (True, -40.0)
 *
 * @endcode
 */
dp_tone_meas_t dp_tonemeas_analyze(dp_tonemeas_state_t *state, const float *x,
                             size_t n_in);

/**
 * @brief Analyse a complex baseband capture (two-sided spectrum).
 *
 * As dp_tonemeas_analyze(), but over the DC-centred two-sided band
 * `[-fs/2, fs/2)`: harmonics wrap rather than reflect, frequencies may be
 * negative, and 0 dBFS is a complex exponential of amplitude full_scale.
 *
 * @param state  The analyser.  Its scratch is overwritten.
 * @param x      Complex baseband capture, @p n_in samples.
 * @param n_in   Number of samples in @p x; at least n for a result.
 * @return The metric record (by value).  All fields are zero when @p n_in
 *         holds no full frame of n samples.
 *
 * @code
 * >>> from doppler.measure import ToneMeasure
 * >>> import numpy as np
 * >>> i = np.arange(4096)
 * >>> x = np.exp(2j*np.pi*137*i/4096).astype(np.complex64)
 * >>> r = ToneMeasure(n=4096, fs=1.0).analyze_complex(x)
 * >>> round(r.fund_freq, 4), abs(r.fund_dbfs) < 0.2
 * (0.0334, True)
 *
 * @endcode
 */
dp_tone_meas_t dp_tonemeas_analyze_complex(dp_tonemeas_state_t *state,
                                     const float _Complex *x, size_t n_in);

/**
 * @brief Time-domain statistics of a real capture.
 *
 * Uses every sample of @p x (no framing).  `rms` includes DC; `peak` and
 * the crest factor are AC-coupled (the mean is removed first), and
 * `papr_db` equals `crest_db`.  `fs_util_pct` is the largest |x| as a
 * percentage of the 0-dBFS amplitude.  Crest is 0 dB for a constant or
 * empty capture.
 *
 * @param state  The analyser (only its full-scale reference is read).
 * @param x      Real capture, @p n_in samples.
 * @param n_in   Number of samples in @p x; 0 gives an all-zero record.
 * @return The statistics record (by value).
 *
 * @code
 * >>> from doppler.measure import ToneMeasure
 * >>> import numpy as np
 * >>> t = np.arange(4096)
 * >>> x = (0.8*np.cos(2*np.pi*50*t/4096)).astype(np.float32)
 * >>> ts = ToneMeasure(n=4096, fs=1.0).time_stats(x)
 * >>> round(ts.crest_db, 2), round(ts.fs_util_pct, 0)  # crest ~3.01 dB
 * (3.01, 80.0)
 *
 * @endcode
 */
dp_time_stats_t dp_tonemeas_time_stats (dp_tonemeas_state_t *state,
                                        const float *x, size_t n_in);

/**
 * @brief Capacity of the dp_tonemeas_spectrum_dbfs() output buffer.
 *
 * @param state  The analyser.
 * @return nfft, the zero-padded transform length (bins).
 */
size_t dp_tonemeas_spectrum_dbfs_max_out(dp_tonemeas_state_t *state);

/**
 * @brief DC-centred dBFS magnitude spectrum of a real capture (length nfft).
 *
 * The windowed, zero-padded magnitude spectrum behind the metrics, laid out
 * DC-centred (fftshifted) and normalised to dBFS so it drops straight under an
 * analyzer trace.  Use it to eyeball where the fundamental, harmonics and
 * spurs that analyze() quantifies actually sit.
 *
 * @param state    The analyser.
 * @param x        Real time-domain capture (length @p x_len).
 * @param x_len    Number of input samples.
 * @param out      Destination buffer (length >= @p max_out).
 * @param max_out  Capacity of @p out (== nfft); output is truncated to it.
 * @return Number of values written, `min(nfft, max_out)`, or 0 when
 *         @p x_len holds no full frame of n samples; from Python, the
 *         DC-centred dBFS magnitude spectrum, one value per FFT bin.
 *
 * @code
 * >>> from doppler.measure import ToneMeasure
 * >>> import numpy as np
 * >>> t = np.arange(4096)
 * >>> x = np.cos(2*np.pi*300*t/4096).astype(np.float32)  # full-scale
 * >>> s = ToneMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
 * >>> s.shape                     # zero-padded to next power of two
 * (8192,)
 * >>> round(float(s.max()), 1)   # two real images, ~6 dB each
 * -6.0
 *
 * @endcode
 */
size_t dp_tonemeas_spectrum_dbfs(dp_tonemeas_state_t *state, const float *x,
                              size_t x_len, float *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* TONEMEAS_CORE_H */

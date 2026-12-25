/**
 * @file nprmeas_core.h
 * @brief NPRMeasure — notched-noise Noise Power Ratio.
 *
 * Drive the system with band-limited noise containing a deep notch; NPR is the
 * ratio of the mean in-band noise PSD to the mean PSD that folds into the notch
 * (distortion + quantisation + intermodulation).  The band/notch geometry is an
 * analyze() argument, so one estimator can sweep several notch placements.
 *
 * Lifecycle: create -> `[analyze]*` -> destroy
 */
#ifndef DP_NPRMEAS_CORE_H
#define DP_NPRMEAS_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/measure/measure_core.h"
#include "doppler/psd/psd_core.h"
#include "doppler/dp_complex.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief NPRMeasure state: owned window, FFT plan and one-sided power scratch. */
typedef struct {
    dp_psd_state_t *psd;     /**< Owned averaging PSD core (Kaiser window,
                                  FFT plan, segment average); also holds
                                  the dBFS reference.  Set at create(). */
    float         *pwr;     /**< Owned scratch, nfft floats: one-sided
                                 power spectrum (first nfft/2 + 1 used),
                                 rewritten by every analyze().           */
    double enbw;            /**< Window equivalent noise bandwidth, bins
                                 (copied from the PSD core at create()).  */
    double beta;            /**< Kaiser beta auto-selected at create() so
                                 sidelobes sit below the dynamic-range
                                 target.                                   */
    size_t spur_guard_bins; /**< Minimum notch keep-out, bins: main lobe
                                 plus sidelobe skirt of the window.  A
                                 smaller guard_hz is raised to this.     */
    size_t n;               /**< Capture / frame length, samples.            */
    size_t nfft;            /**< Zero-padded transform length, bins.         */
    double fs;              /**< Sample rate, Hz.                            */
} dp_nprmeas_state_t;

/**
 * @brief Create an NPRMeasure analyser (auto Kaiser window).
 *
 * The window is always Kaiser; its shape is auto-selected so the sidelobes sit
 * below the requested dynamic range (see dp_measure_resolve_dr()).  The chosen
 * window also sets a minimum notch keep-out so active-band noise cannot leak
 * into the notch average through the window skirt.
 *
 * @param n                Capture/frame length (>= 2).
 * @param fs               Sample rate (Hz, > 0).
 * @param full_scale       Amplitude that equals 0 dBFS (> 0).  Ignored if
 *                         bits > 0.
 * @param bits             ADC depth: bits>0 sets the 0-dBFS reference to
 *                         2^(bits-1) and, unless overridden, the dynamic-range
 *                         target.
 * @param dynamic_range_db Explicit sidelobe/dynamic-range target (dB); used
 *                         when > 0, else derived from @p bits.
 * @return Heap state, or NULL on bad args / allocation failure.
 */
dp_nprmeas_state_t *dp_nprmeas_create(size_t n, double fs, double full_scale,
                                size_t bits, double dynamic_range_db);

/** @brief Destroy an NPRMeasure analyser. @param state May be NULL. */
void dp_nprmeas_destroy(dp_nprmeas_state_t *state);

/**
 * @brief Reset the analyser (a no-op: each analyze() call is independent).
 *
 * Every analyze() / spectrum_dbfs() call re-windows and re-transforms its own
 * capture from scratch, so nothing is carried between calls to clear.  The
 * method exists only so NPRMeasure honours the same reset() contract as every
 * other doppler object, letting a generic pipeline reset each stage uniformly.
 *
 * @param state  The analyser (left unchanged).
 *
 * @code
 * >>> from doppler.measure import NPRMeasure
 * >>> m = NPRMeasure(n=8192, fs=1.0)
 * >>> m.reset()            # stateless: provided only for API uniformity
 * >>> m.reset() is None    # returns nothing; safe to call anytime
 * True
 *
 * @endcode
 */
void dp_nprmeas_reset(dp_nprmeas_state_t *state);

/**
 * @brief NPR of a notched-noise capture.
 * @param state      The analyser.
 * @param x          Real time-domain capture.
 * @param n_in       Number of input samples.
 * @param active_lo  Active noise band lower edge (Hz).
 * @param active_hi  Active noise band upper edge (Hz).
 * @param notch_lo   Notch lower edge (Hz).
 * @param notch_hi   Notch upper edge (Hz).
 * @param guard_hz   Keep-out around the notch edges (Hz).
 * @return The NPR metric record (by value): npr_db, in-band and notch PSD
 *         in dBFS, the bin counts averaged, and rbw_hz.  All fields are 0
 *         when @p n_in holds no full analysis frame.
 *
 * @code
 * >>> from doppler.measure import NPRMeasure
 * >>> import numpy as np
 * >>> rng = np.random.default_rng(0)
 * >>> n = 1 << 15
 * >>> F = np.fft.rfft(rng.standard_normal(n))
 * >>> f = np.fft.rfftfreq(n)
 * >>> F[(f < 0.05) | (f > 0.45)] = 0  # band-limit to [0.05,0.45]
 * >>> F[(f >= 0.20) & (f <= 0.25)] *= 10**(-50/20)   # notch 50 dB deep
 * >>> x = np.fft.irfft(F, n)
 * >>> x = (0.3*x/np.std(x)).astype(np.float32)
 * >>> r = NPRMeasure(n=n, fs=1.0).analyze(
 * ...     x, 0.05, 0.45, 0.20, 0.25, 0.01)
 * >>> 45 < r.npr_db < 55, r.notch_psd_dbfs < r.inband_psd_dbfs
 * (True, True)
 *
 * @endcode
 */
dp_npr_meas_t dp_nprmeas_analyze(dp_nprmeas_state_t *state, const float *x, size_t n_in,
                           double active_lo, double active_hi, double notch_lo,
                           double notch_hi, double guard_hz);

/**
 * @brief Capacity of the spectrum_dbfs() output buffer.
 * @param state  The analyser (non-NULL).
 * @return nfft, the number of floats spectrum_dbfs() writes.
 */
size_t dp_nprmeas_spectrum_dbfs_max_out(dp_nprmeas_state_t *state);

/**
 * @brief DC-centred dBFS magnitude spectrum of a capture (length nfft).
 *
 * The same windowed, zero-padded PSD the NPR metrics are read off, laid out
 * DC-centred (fftshifted) and normalised to dBFS for an analyzer-display
 * backdrop.  Use it to see the notch and the active band that analyze()
 * integrates over.
 *
 * @param state    The analyser.
 * @param x        Real time-domain capture (length @p x_len).
 * @param x_len    Number of input samples.
 * @param out      Destination buffer (length >= @p max_out).
 * @param max_out  Capacity of @p out (== nfft).
 * @return Number of DC-centred dBFS values written to @p out: nfft
 *         (clipped to @p max_out), or 0 when the capture holds no full
 *         frame.  The Python binding returns those values as an array.
 *
 * @code
 * >>> from doppler.measure import NPRMeasure
 * >>> import numpy as np
 * >>> rng = np.random.default_rng(0)
 * >>> x = (0.3*rng.standard_normal(8192)).astype(np.float32)  # noise
 * >>> s = NPRMeasure(n=8192, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
 * >>> s.shape                                          # zero-padded nfft
 * (16384,)
 * >>> round(float(np.median(s)), 0)   # broadband floor, below 0 dBFS
 * -48.0
 *
 * @endcode
 */
size_t dp_nprmeas_spectrum_dbfs(dp_nprmeas_state_t *state, const float *x,
                             size_t x_len, float *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* NPRMEAS_CORE_H */

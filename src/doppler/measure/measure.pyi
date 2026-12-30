# measure/measure.pyi — type stubs for the measure C extension.
from typing import final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class ToneMetrics(tuple[float, float, float, float, float, float, float, float, float, float, float, float, float, float, int, float, float, float, int, int, float, float, float]):
    """Single-tone ADC/converter dynamic metrics (SNR, SINAD, THD, SFDR, ENOB)
    plus the analysis-grid accuracy fields.

    Attributes
    ----------
    snr : float
        SNR = 10log10(P_fund / P_noise) (dB).
    sinad : float
        SINAD = 10log10(fund/(noise+harm)) (dB).
    thd : float
        THD = 10log10(P_harm / P_fund) (dBc).
    thd_pct : float
        THD = 100 sqrt(P_harm / P_fund) (%).
    thd_n : float
        THD+N = 10log10((noise+harm)/fund) = -SINAD.
    sfdr_dbc : float
        SFDR: fundamental - worst spur (dBc).
    sfdr_dbfs : float
        SFDR: full scale - worst spur (dBFS).
    enob : float
        ENOB = (SINAD - 1.76)/6.02.
    enob_fs : float
        Full-scale-corrected ENOB.
    noise_floor_dbfs : float
        Mean per-bin noise power (dBFS).
    fund_freq : float
        Fundamental frequency (Hz).
    fund_dbfs : float
        Fundamental level (dBFS).
    worst_spur_freq : float
        Worst spur frequency (Hz).
    worst_spur_dbc : float
        Worst spur level vs the fundamental (dBc).
    worst_spur_is_harm : int
        1 if the worst spur is a harmonic, else 0.
    rbw_hz : float
        Resolution bandwidth = enbw*fs/n (Hz).
    enbw_hz : float
        Equivalent noise bandwidth (Hz) (= rbw_hz).
    bin_hz : float
        FFT bin spacing = fs/nfft (Hz).
    lobe_bins : int
        Window main-lobe half-width L (bins).
    n_noise_bins : int
        Number of bins counted as noise.
    proc_gain_db : float
        FFT processing gain = 10log10(nfft/2) (dB).
    amp_uncert_db : float
        Amplitude-read uncertainty bound (dB).
    floor_uncert_db : float
        Noise-floor standard error (dB).
    """

    @property
    def snr(self) -> float:
        """SNR = 10log10(P_fund / P_noise) (dB)."""

    @property
    def sinad(self) -> float:
        """SINAD = 10log10(fund/(noise+harm)) (dB)."""

    @property
    def thd(self) -> float:
        """THD = 10log10(P_harm / P_fund) (dBc)."""

    @property
    def thd_pct(self) -> float:
        """THD = 100 sqrt(P_harm / P_fund) (%)."""

    @property
    def thd_n(self) -> float:
        """THD+N = 10log10((noise+harm)/fund) = -SINAD."""

    @property
    def sfdr_dbc(self) -> float:
        """SFDR: fundamental - worst spur (dBc)."""

    @property
    def sfdr_dbfs(self) -> float:
        """SFDR: full scale - worst spur (dBFS)."""

    @property
    def enob(self) -> float:
        """ENOB = (SINAD - 1.76)/6.02."""

    @property
    def enob_fs(self) -> float:
        """Full-scale-corrected ENOB."""

    @property
    def noise_floor_dbfs(self) -> float:
        """Mean per-bin noise power (dBFS)."""

    @property
    def fund_freq(self) -> float:
        """Fundamental frequency (Hz)."""

    @property
    def fund_dbfs(self) -> float:
        """Fundamental level (dBFS)."""

    @property
    def worst_spur_freq(self) -> float:
        """Worst spur frequency (Hz)."""

    @property
    def worst_spur_dbc(self) -> float:
        """Worst spur level vs the fundamental (dBc)."""

    @property
    def worst_spur_is_harm(self) -> int:
        """1 if the worst spur is a harmonic, else 0."""

    @property
    def rbw_hz(self) -> float:
        """Resolution bandwidth = enbw*fs/n (Hz)."""

    @property
    def enbw_hz(self) -> float:
        """Equivalent noise bandwidth (Hz) (= rbw_hz)."""

    @property
    def bin_hz(self) -> float:
        """FFT bin spacing = fs/nfft (Hz)."""

    @property
    def lobe_bins(self) -> int:
        """Window main-lobe half-width L (bins)."""

    @property
    def n_noise_bins(self) -> int:
        """Number of bins counted as noise."""

    @property
    def proc_gain_db(self) -> float:
        """FFT processing gain = 10log10(nfft/2) (dB)."""

    @property
    def amp_uncert_db(self) -> float:
        """Amplitude-read uncertainty bound (dB)."""

    @property
    def floor_uncert_db(self) -> float:
        """Noise-floor standard error (dB)."""

@final
class TimeStats(tuple[float, float, float, float, float, float]):
    """AC-coupled time-domain capture statistics (crest factor / PAPR).

    Attributes
    ----------
    rms : float
        Root-mean-square amplitude (DC included).
    peak : float
        Peak deviation, max|x - DC|.
    crest_db : float
        Crest factor, 20log10(peak_ac / rms_ac) (dB).
    papr_db : float
        Peak-to-average power ratio (= crest) (dB).
    dc_offset : float
        DC offset, mean(x).
    fs_util_pct : float
        Full-scale use, 100*max|x|/full_scale (%).
    """

    @property
    def rms(self) -> float:
        """Root-mean-square amplitude (DC included)."""

    @property
    def peak(self) -> float:
        """Peak deviation, max|x - DC|."""

    @property
    def crest_db(self) -> float:
        """Crest factor, 20log10(peak_ac / rms_ac) (dB)."""

    @property
    def papr_db(self) -> float:
        """Peak-to-average power ratio (= crest) (dB)."""

    @property
    def dc_offset(self) -> float:
        """DC offset, mean(x)."""

    @property
    def fs_util_pct(self) -> float:
        """Full-scale use, 100*max|x|/full_scale (%)."""

@final
class NPRMetrics(tuple[float, float, float, int, int, float]):
    """Noise-power-ratio metrics from a notched-noise-loading test.

    Attributes
    ----------
    npr_db : float
        NPR = 10log10(in-band PSD / notch PSD) (dB).
    inband_psd_dbfs : float
        Mean in-band noise power per bin (dBFS).
    notch_psd_dbfs : float
        Mean power folded into the notch (dBFS).
    n_inband_bins : int
        Bins averaged in the active band.
    n_notch_bins : int
        Bins averaged inside the notch.
    rbw_hz : float
        Resolution bandwidth (Hz).
    """

    @property
    def npr_db(self) -> float:
        """NPR = 10log10(in-band PSD / notch PSD) (dB)."""

    @property
    def inband_psd_dbfs(self) -> float:
        """Mean in-band noise power per bin (dBFS)."""

    @property
    def notch_psd_dbfs(self) -> float:
        """Mean power folded into the notch (dBFS)."""

    @property
    def n_inband_bins(self) -> int:
        """Bins averaged in the active band."""

    @property
    def n_notch_bins(self) -> int:
        """Bins averaged inside the notch."""

    @property
    def rbw_hz(self) -> float:
        """Resolution bandwidth (Hz)."""

@final
class IMDMetrics(tuple[float, float, float, float, float, float, float, float, float, float, float, float]):
    """Two-tone intermodulation metrics (IMD2, IMD3, second/third-order
    intercepts).

    Attributes
    ----------
    f1 : float
        Lower tone frequency (Hz).
    f2 : float
        Upper tone frequency (Hz).
    p1_dbfs : float
        Lower tone level (dBFS).
    p2_dbfs : float
        Upper tone level (dBFS).
    imd2_dbc : float
        2nd-order product (f2-f1) vs mean tone (dBc).
    imd3_dbc : float
        Worst 3rd-order product vs mean tone (dBc).
    imd2_freq : float
        2nd-order product frequency (Hz).
    imd3_lo_freq : float
        3rd-order (2f1-f2) product frequency (Hz).
    imd3_hi_freq : float
        3rd-order (2f2-f1) product frequency (Hz).
    toi_dbfs : float
        Third-order intercept (dBFS).
    soi_dbfs : float
        Second-order intercept (dBFS).
    rbw_hz : float
        Resolution bandwidth (Hz).
    """

    @property
    def f1(self) -> float:
        """Lower tone frequency (Hz)."""

    @property
    def f2(self) -> float:
        """Upper tone frequency (Hz)."""

    @property
    def p1_dbfs(self) -> float:
        """Lower tone level (dBFS)."""

    @property
    def p2_dbfs(self) -> float:
        """Upper tone level (dBFS)."""

    @property
    def imd2_dbc(self) -> float:
        """2nd-order product (f2-f1) vs mean tone (dBc)."""

    @property
    def imd3_dbc(self) -> float:
        """Worst 3rd-order product vs mean tone (dBc)."""

    @property
    def imd2_freq(self) -> float:
        """2nd-order product frequency (Hz)."""

    @property
    def imd3_lo_freq(self) -> float:
        """3rd-order (2f1-f2) product frequency (Hz)."""

    @property
    def imd3_hi_freq(self) -> float:
        """3rd-order (2f2-f1) product frequency (Hz)."""

    @property
    def toi_dbfs(self) -> float:
        """Third-order intercept (dBFS)."""

    @property
    def soi_dbfs(self) -> float:
        """Second-order intercept (dBFS)."""

    @property
    def rbw_hz(self) -> float:
        """Resolution bandwidth (Hz)."""

@final
class ToneMeasure:
    """Create a ToneMeasure analyser (auto Kaiser window).

    The window is always Kaiser; its shape is chosen automatically so the
    sidelobes sit below the requested dynamic range (see
    dp_measure_resolve_dr()), keeping the resolution bandwidth as fine as n
    allows. The realised RBW is reported back in every result
    (::dp_tone_meas_t::rbw_hz).

    Parameters
    ----------
    n : int, default 8192
        Capture/frame length (>= 2).
    fs : float, default 1.0
        Sample rate (Hz, > 0).
    n_harmonics : int, default 8
        Harmonics to track (k = 2..n_harmonics). Its n_harmonics + 1 bin slots
        are allocated here, so a count whose slots do not fit in memory is
        refused here, not at analysis.
    full_scale : float, default 1.0
        Amplitude that equals 0 dBFS (> 0). Ignored if bits > 0.
    bits : int, default 0
        ADC depth: bits>0 sets the 0-dBFS reference to 2^(bits-1) and, unless
        overridden, the dynamic-range target (6.02*bits + 1.76 + headroom).
    dynamic_range_db : float, default 0.0
        Explicit sidelobe/dynamic-range target (dB); used when > 0, else
        derived from bits (or a deep default when both are 0).
    dc_guard : int, default 0
        Extra bins excluded beyond L around DC.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``ToneMeasure: n must
        be at least 2 samples, fs above 0 (leave it at 1.0 to read frequencies
        in cycles a sample), bits at most 64, and full_scale above 0 unless
        bits sets it; fs and full_scale finite, and the sizes small enough to
        fit in memory``.

    Notes
    -----
    Caller must dp_tonemeas_destroy() when done.

    Examples
    --------
    Create with defaults:

    >>> from doppler.measure import ToneMeasure
    >>> obj = ToneMeasure()

    """

    def __init__(
        self,
        n: int = 8192,
        fs: float = 1.0,
        n_harmonics: int = 8,
        full_scale: float = 1.0,
        bits: int = 0,
        dynamic_range_db: float = 0.0,
        dc_guard: int = 0,
    ) -> None: ...
    def reset(self) -> None:
        """Reset the analyser (a no-op: it holds no state between calls).

        Every analyze() / analyze_complex() / time_stats() / spectrum_dbfs()
        call re-windows and re-transforms its own capture from scratch, so
        there is nothing carried between calls to clear. The method exists only
        so ToneMeasure honours the same reset() contract as every other doppler
        object, letting a generic pipeline reset each stage uniformly.

        Examples
        --------
        >>> from doppler.measure import ToneMeasure
        >>> m = ToneMeasure(n=4096, fs=1.0)
        >>> m.reset()            # stateless: provided only for API uniformity
        >>> m.reset() is None    # returns nothing; safe to call anytime
        True

        """

    def analyze(self, x: float, /) -> ToneMetrics:
        """Analyze a real time-domain capture; returns a ToneMetrics result.

        The capture is cut into floor(n_in / n) non-overlapping frames of n
        samples (a trailing partial frame is ignored); their windowed power
        spectra are averaged and folded one-sided over `[0, fs/2]`. 0 dBFS is a
        sine of peak amplitude full_scale. The fundamental is the strongest bin
        outside the DC guard; frequencies are in Hz.

        Parameters
        ----------
        x : float
            Real time-domain capture, n_in samples.

        Returns
        -------
        ToneMetrics
            The metric record (by value). All fields are zero when n_in holds
            no full frame of n samples.

        Examples
        --------
        >>> from doppler.measure import ToneMeasure
        >>> import numpy as np
        >>> n, t = 4096, np.arange(4096)
        >>> # full-scale tone at 300 cycles + a 2nd harmonic 40 dB down
        >>> x = (np.cos(2*np.pi*300*t/n)
        ...      + 0.01*np.cos(2*np.pi*600*t/n)).astype(np.float32)
        >>> r = ToneMeasure(n=n, fs=1.0).analyze(x)
        >>> type(r).__name__
        'ToneMetrics'
        >>> abs(r.fund_dbfs) < 0.1, round(r.thd, 1)  # 0 dBFS tone, THD -40
        (True, -40.0)

        """

    def analyze_complex(self, x: complex, /) -> ToneMetrics:
        """Analyze a complex baseband capture (two-sided spectrum).

        As dp_tonemeas_analyze(), but over the DC-centred two-sided band
        `[-fs/2, fs/2)`: harmonics wrap rather than reflect, frequencies may be
        negative, and 0 dBFS is a complex exponential of amplitude full_scale.

        Parameters
        ----------
        x : complex
            Complex baseband capture, n_in samples.

        Returns
        -------
        ToneMetrics
            The metric record (by value). All fields are zero when n_in holds
            no full frame of n samples.

        Examples
        --------
        >>> from doppler.measure import ToneMeasure
        >>> import numpy as np
        >>> i = np.arange(4096)
        >>> x = np.exp(2j*np.pi*137*i/4096).astype(np.complex64)
        >>> r = ToneMeasure(n=4096, fs=1.0).analyze_complex(x)
        >>> round(r.fund_freq, 4), abs(r.fund_dbfs) < 0.2
        (0.0334, True)

        """

    def time_stats(self, x: float, /) -> TimeStats:
        """Time-domain stats: RMS, peak, crest/PAPR, DC offset, FS utilisation.

        Uses every sample of x (no framing). `rms` includes DC; `peak` and the
        crest factor are AC-coupled (the mean is removed first), and `papr_db`
        equals `crest_db`. `fs_util_pct` is the largest |x| as a percentage of
        the 0-dBFS amplitude. Crest is 0 dB for a constant or empty capture.

        Parameters
        ----------
        x : float
            Real capture, n_in samples.

        Returns
        -------
        TimeStats
            The statistics record (by value).

        Examples
        --------
        >>> from doppler.measure import ToneMeasure
        >>> import numpy as np
        >>> t = np.arange(4096)
        >>> x = (0.8*np.cos(2*np.pi*50*t/4096)).astype(np.float32)
        >>> ts = ToneMeasure(n=4096, fs=1.0).time_stats(x)
        >>> round(ts.crest_db, 2), round(ts.fs_util_pct, 0)  # crest ~3.01 dB
        (3.01, 80.0)

        """

    def spectrum_dbfs(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """DC-centred dBFS magnitude spectrum of a capture (length nfft, for
        plots).

        The windowed, zero-padded magnitude spectrum behind the metrics, laid
        out DC-centred (fftshifted) and normalised to dBFS so it drops straight
        under an analyzer trace. Use it to eyeball where the fundamental,
        harmonics and spurs that analyze() quantifies actually sit.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real time-domain capture (length x_len).
        out : npt.NDArray[np.float32] | None
            Destination buffer (length >= max_out).

        Returns
        -------
        NDArray[np.float32]
            Number of values written, `min(nfft, max_out)`, or 0 when x_len
            holds no full frame of n samples; from Python, the DC-centred dBFS
            magnitude spectrum, one value per FFT bin.

        Examples
        --------
        >>> from doppler.measure import ToneMeasure
        >>> import numpy as np
        >>> t = np.arange(4096)
        >>> x = np.cos(2*np.pi*300*t/4096).astype(np.float32)  # full-scale
        >>> s = ToneMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
        >>> s.shape                     # zero-padded to next power of two
        (8192,)
        >>> round(float(s.max()), 1)   # two real images, ~6 dB each
        -6.0

        """

    def spectrum_dbfs_max_out(self) -> int:
        """Capacity of the dp_tonemeas_spectrum_dbfs() output buffer.

        Returns
        -------
        int
            nfft, the zero-padded transform length (bins).
        """

    @property
    def n(self) -> int:
        """Capture / frame length, samples."""

    @property
    def nfft(self) -> int:
        """Zero-padded transform length, bins."""

    @property
    def fs(self) -> float:
        """Sample rate, Hz."""

    @property
    def enbw(self) -> float:
        """Window equivalent noise bandwidth, bins."""

    @property
    def lobe_bins(self) -> int:
        """Window main-lobe half-width L, bins."""

    @property
    def spur_guard_bins(self) -> int:
        """Fundamental keep-out half-width for the worst-spur search, bins (>=
        L).
        """

    @property
    def beta(self) -> float:
        """Kaiser shape auto-selected at create() from the dynamic-range
        target.
        """

    @property
    def rbw(self) -> float:
        """Rbw."""

    @property
    def bin_hz(self) -> float:
        """FFT bin spacing, fs/nfft (Hz)."""

    @property
    def proc_gain_db(self) -> float:
        """FFT processing gain, 10*log10(nfft/2) (dB)."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "ToneMeasure":
        """Enter a context manager, returning this object.

        Lets a ToneMeasure be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        ToneMeasure
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the ToneMeasure.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
        raised inside the `with` body propagates normally; this never
        suppresses one.

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Ignored.
        tb : object | None
            Traceback object, or None. Ignored.
        """

@final
class NPRMeasure:
    """Create an NPRMeasure analyser (auto Kaiser window).

    The window is always Kaiser; its shape is auto-selected so the sidelobes
    sit below the requested dynamic range (see dp_measure_resolve_dr()). The
    chosen window also sets a minimum notch keep-out so active-band noise
    cannot leak into the notch average through the window skirt.

    Parameters
    ----------
    n : int, default 8192
        Capture/frame length (>= 2).
    fs : float, default 1.0
        Sample rate (Hz, > 0).
    full_scale : float, default 1.0
        Amplitude that equals 0 dBFS (> 0). Ignored if bits > 0.
    bits : int, default 0
        ADC depth: bits>0 sets the 0-dBFS reference to 2^(bits-1) and, unless
        overridden, the dynamic-range target.
    dynamic_range_db : float, default 0.0
        Explicit sidelobe/dynamic-range target (dB); used when > 0, else
        derived from bits.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``NPRMeasure: n must be
        at least 2 samples, fs above 0 (leave it at 1.0 to read frequencies in
        cycles a sample), bits at most 64, and full_scale above 0 unless bits
        sets it; fs and full_scale finite, and the sizes small enough to fit in
        memory``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.measure import NPRMeasure
    >>> obj = NPRMeasure()

    """

    def __init__(
        self,
        n: int = 8192,
        fs: float = 1.0,
        full_scale: float = 1.0,
        bits: int = 0,
        dynamic_range_db: float = 0.0,
    ) -> None: ...
    def reset(self) -> None:
        """Reset the analyser (a no-op: each analyze() call is independent).

        Every analyze() / spectrum_dbfs() call re-windows and re-transforms its
        own capture from scratch, so nothing is carried between calls to clear.
        The method exists only so NPRMeasure honours the same reset() contract
        as every other doppler object, letting a generic pipeline reset each
        stage uniformly.

        Examples
        --------
        >>> from doppler.measure import NPRMeasure
        >>> m = NPRMeasure(n=8192, fs=1.0)
        >>> m.reset()            # stateless: provided only for API uniformity
        >>> m.reset() is None    # returns nothing; safe to call anytime
        True

        """

    def analyze(
        self,
        x: float,
        active_lo: float,
        active_hi: float,
        notch_lo: float,
        notch_hi: float,
        guard_hz: float = 0.0,
    ) -> NPRMetrics:
        """NPR of a notched-noise capture over [active_lo,active_hi] with a
        notch [notch_lo,notch_hi] (Hz) and guard keep-out.

        Parameters
        ----------
        x : float
            Real time-domain capture.
        active_lo : float
            Active noise band lower edge (Hz).
        active_hi : float
            Active noise band upper edge (Hz).
        notch_lo : float
            Notch lower edge (Hz).
        notch_hi : float
            Notch upper edge (Hz).
        guard_hz : float, default 0.0
            Keep-out around the notch edges (Hz).

        Returns
        -------
        NPRMetrics
            The NPR metric record (by value): npr_db, in-band and notch PSD in
            dBFS, the bin counts averaged, and rbw_hz. All fields are 0 when
            n_in holds no full analysis frame.

        Examples
        --------
        >>> from doppler.measure import NPRMeasure
        >>> import numpy as np
        >>> rng = np.random.default_rng(0)
        >>> n = 1 << 15
        >>> F = np.fft.rfft(rng.standard_normal(n))
        >>> f = np.fft.rfftfreq(n)
        >>> F[(f < 0.05) | (f > 0.45)] = 0  # band-limit to [0.05,0.45]
        >>> F[(f >= 0.20) & (f <= 0.25)] *= 10**(-50/20)   # notch 50 dB deep
        >>> x = np.fft.irfft(F, n)
        >>> x = (0.3*x/np.std(x)).astype(np.float32)
        >>> r = NPRMeasure(n=n, fs=1.0).analyze(
        ...     x, 0.05, 0.45, 0.20, 0.25, 0.01)
        >>> 45 < r.npr_db < 55, r.notch_psd_dbfs < r.inband_psd_dbfs
        (True, True)

        """

    def spectrum_dbfs(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """DC-centred dBFS magnitude spectrum of a capture (length nfft, for
        plots).

        The same windowed, zero-padded PSD the NPR metrics are read off, laid
        out DC-centred (fftshifted) and normalised to dBFS for an
        analyzer-display backdrop. Use it to see the notch and the active band
        that analyze() integrates over.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real time-domain capture (length x_len).
        out : npt.NDArray[np.float32] | None
            Destination buffer (length >= max_out).

        Returns
        -------
        NDArray[np.float32]
            Number of DC-centred dBFS values written to out: nfft (clipped to
            max_out), or 0 when the capture holds no full frame. The Python
            binding returns those values as an array.

        Examples
        --------
        >>> from doppler.measure import NPRMeasure
        >>> import numpy as np
        >>> rng = np.random.default_rng(0)
        >>> x = (0.3*rng.standard_normal(8192)).astype(np.float32)  # noise
        >>> s = NPRMeasure(n=8192, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
        >>> s.shape                                          # zero-padded nfft
        (16384,)
        >>> round(float(np.median(s)), 0)   # broadband floor, below 0 dBFS
        -48.0

        """

    def spectrum_dbfs_max_out(self) -> int:
        """Capacity of the spectrum_dbfs() output buffer.

        Returns
        -------
        int
            nfft, the number of floats spectrum_dbfs() writes.
        """

    @property
    def n(self) -> int:
        """Capture / frame length, samples."""

    @property
    def nfft(self) -> int:
        """Zero-padded transform length, bins."""

    @property
    def fs(self) -> float:
        """Sample rate, Hz."""

    @property
    def rbw(self) -> float:
        """Rbw."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "NPRMeasure":
        """Enter a context manager, returning this object.

        Lets a NPRMeasure be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        NPRMeasure
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the NPRMeasure.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
        raised inside the `with` body propagates normally; this never
        suppresses one.

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Ignored.
        tb : object | None
            Traceback object, or None. Ignored.
        """

@final
class IMDMeasure:
    """Create an IMDMeasure analyser (auto Kaiser window).

    The window is always Kaiser; its shape is auto-selected so the sidelobes
    sit below the requested dynamic range (see dp_measure_resolve_dr()),
    keeping the resolution bandwidth as fine as n allows.

    Parameters
    ----------
    n : int, default 8192
        Capture/frame length (>= 2).
    fs : float, default 1.0
        Sample rate (Hz, > 0).
    full_scale : float, default 1.0
        Amplitude that equals 0 dBFS (> 0). Ignored if bits > 0.
    bits : int, default 0
        ADC depth: bits>0 sets the 0-dBFS reference to 2^(bits-1) and, unless
        overridden, the dynamic-range target.
    dynamic_range_db : float, default 0.0
        Explicit sidelobe/dynamic-range target (dB); used when > 0, else
        derived from bits.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``IMDMeasure: n must be
        at least 2 samples, fs above 0 (leave it at 1.0 to read frequencies in
        cycles a sample), bits at most 64, and full_scale above 0 unless bits
        sets it; fs and full_scale finite, and the sizes small enough to fit in
        memory``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.measure import IMDMeasure
    >>> obj = IMDMeasure()

    """

    def __init__(
        self,
        n: int = 8192,
        fs: float = 1.0,
        full_scale: float = 1.0,
        bits: int = 0,
        dynamic_range_db: float = 0.0,
    ) -> None: ...
    def reset(self) -> None:
        """Reset the analyser (a no-op: each analyze() call is independent).

        Every analyze() / spectrum_dbfs() call re-windows and re-transforms its
        own capture from scratch, so nothing is carried between calls to clear.
        The method exists only so IMDMeasure honours the same reset() contract
        as every other doppler object, letting a generic pipeline reset each
        stage uniformly.

        Examples
        --------
        >>> from doppler.measure import IMDMeasure
        >>> m = IMDMeasure(n=4096, fs=1.0)
        >>> m.reset()            # stateless: provided only for API uniformity
        >>> m.reset() is None    # returns nothing; safe to call anytime
        True

        """

    def analyze(self, x: float, /) -> IMDMetrics:
        """Two-tone IMD/TOI of a real capture (finds the two strongest tones).

        Averages the Kaiser-windowed power spectrum over floor(n_in / n) whole
        frames (a trailing partial frame is dropped), takes the two strongest
        bins more than spur_guard_bins from DC and from each other as f1 < f2,
        and integrates each tone and the IM products 2f1-f2, 2f2-f1 and f2-f1
        (folded into `[0, fs/2]`) over +/- lobe_bins. `imd3_dbc` is the worse
        of the two third-order products; both IMD ratios are relative to the
        mean tone power. TOI = P_tone + |IMD3|/2 and SOI = P_tone + |IMD2|
        (dBFS).

        Parameters
        ----------
        x : float
            Real capture (float32), length n_in.

        Returns
        -------
        IMDMetrics
            the IMD metric record (by value; zeroed if no two tones are found
            or n_in < n).

        Examples
        --------
        >>> from doppler.measure import IMDMeasure
        >>> import numpy as np
        >>> t = np.arange(4096)
        >>> # two equal tones at 200 & 250 cycles, plus 3rd-order
        >>> # products 40 dB down
        >>> x = (np.cos(2*np.pi*200*t/4096) + np.cos(2*np.pi*250*t/4096)
        ...      + 0.01*np.cos(2*np.pi*150*t/4096)
        ...      + 0.01*np.cos(2*np.pi*300*t/4096)).astype(np.float32)
        >>> r = IMDMeasure(n=4096, fs=1.0).analyze(x)
        >>> round(r.f1, 4), round(r.f2, 4), round(r.imd3_dbc, 0)
        (0.0488, 0.061, -40.0)

        """

    def spectrum_dbfs(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """DC-centred dBFS magnitude spectrum of a capture (length nfft, for
        plots).

        The same windowed, zero-padded PSD the IMD metrics are read off, laid
        out DC-centred (fftshifted) and normalised to dBFS for an
        analyzer-display backdrop. Use it to see the two fundamentals and the
        intermodulation products that analyze() integrates.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real time-domain capture (length x_len); averaged over its whole
            n-sample frames like analyze().
        out : npt.NDArray[np.float32] | None
            Destination buffer (length >= max_out).

        Returns
        -------
        NDArray[np.float32]
            Number of bins written to out: min(nfft, max_out), or 0 when x_len
            < n (no whole frame to transform).

        Examples
        --------
        >>> from doppler.measure import IMDMeasure
        >>> import numpy as np
        >>> t = np.arange(4096)
        >>> x = (0.5*np.cos(2*np.pi*200*t/4096)
        ...      + 0.5*np.cos(2*np.pi*250*t/4096)).astype(np.float32)
        >>> s = IMDMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
        >>> s.shape
        (8192,)
        >>> round(float(s.max()), 1)   # each tone splits into two images
        -12.0

        """

    def spectrum_dbfs_max_out(self) -> int:
        """Capacity (== nfft) of the spectrum_dbfs output buffer.

        Returns
        -------
        int
            nfft, the zero-padded transform length (bins).
        """

    @property
    def n(self) -> int:
        """Capture / frame length, samples."""

    @property
    def nfft(self) -> int:
        """Zero-padded transform length, bins."""

    @property
    def fs(self) -> float:
        """Sample rate, Hz."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "IMDMeasure":
        """Enter a context manager, returning this object.

        Lets a IMDMeasure be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        IMDMeasure
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the IMDMeasure.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
        raised inside the `with` body propagates normally; this never
        suppresses one.

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Ignored.
        tb : object | None
            Traceback object, or None. Ignored.
        """

def measure_min_samples(
    fs: float,
    target_rbw: float,
    bits: int,
    dynamic_range_db: float,
    complex_input: int,
) -> int:
    """Samples for a target RBW (auto Kaiser from bits/dynamic_range_db;
    target_rbw<=0 -> span/1000).

    Plans a capture for the same auto-Kaiser window the measurement objects
    use: the dynamic-range target (from dynamic_range_db, else bits)
    selects the Kaiser beta, whose ENBW (read from a PSD kernel at a
    reference length, so it is the analysers' own periodic window, #2053)
    sets the bins-per-RBW. RBW = ENBW * fs / n, so n = ceil(ENBW * fs /
    target_rbw).

    Parameters
    ----------
    fs : float
        Sample rate (Hz, > 0).
    target_rbw : float
        Desired resolution bandwidth (Hz). When <= 0 it defaults to
        span/1000, where span = fs/2 for real captures and fs for complex
        (complex_input).
    bits : int
        ADC depth: sets the dynamic-range target when no explicit override
        is given.
    dynamic_range_db : float
        Explicit dynamic-range target (dB); used when > 0.
    complex_input : int
        Non-zero if the capture is complex (span = fs).

    Returns
    -------
    int
        Required capture length, or 0 on bad args.
    """

def measure_rec_nfft(n: int, pad: int) -> int:
    """Recommended zero-padded transform length: next_pow_two(n * pad).

    The same rule the measurement objects apply (with pad =
    ::DP_MEASURE_PAD), exposed so a caller can plan an FFT size before
    building an analyser.

    Parameters
    ----------
    n : int
        Capture length (samples).
    pad : int
        Zero-pad factor; 0 is treated as 1.

    Returns
    -------
    int
        The smallest power of two >= n * pad (1 when n is 0).
    """

def measure_proc_gain(nfft: int) -> float:
    """FFT processing gain in dB: 10*log10(nfft / 2).

    How far a single bin's noise sits below the total noise power for an
    nfft-point transform of a real capture. A transform shorter than two
    bins has no gain to report (nfft = 1 would read -3 dB and nfft = 0
    -inf), so it is refused with NaN, which no caller can mistake for a
    gain.

    Parameters
    ----------
    nfft : int
        Transform length (bins), at least 2.

    Returns
    -------
    float
        Processing gain (dB), or NaN when nfft < 2.
    """

def dp_coherent_freq(fs: float, f_target: float, N: int) -> float:
    """Nearest leakage-free coherent test frequency (J cycles, J coprime N).

    Snaps `f_target` to `J * fs / N` where J is the nearest integer cycle
    count that is coprime with N — an integer number of cycles in the
    capture (no leakage) with J coprime to N (so quantisation-noise
    correlation is minimised).

    J starts at round(f_target * N / fs), is clamped to `[1, N-1]`, then
    moved by the smallest distance that makes it coprime with N; on a tie
    the higher J wins.

    Parameters
    ----------
    fs : float
        Sample rate (Hz, > 0).
    f_target : float
        Desired test frequency (Hz).
    N : int
        Capture length (samples, >= 2).

    Returns
    -------
    float
        The coherent frequency J * fs / N (Hz), or 0 if N < 2 or fs <= 0.
    """

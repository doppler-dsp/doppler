# estimation/estimation.pyi — type stubs for the estimation C extension.
from typing import Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class TimingEstimate(tuple[float, float, float, float, float, int, float]):
    """One feedforward symbol-timing estimate: the eye center's place on the
    estimator's symbol clock, the symbol rate's error against the previous
    block, and how strong the symbol-rate line was.

    Attributes
    ----------
    tau : float
        Where the eye center sits on the estimator's symbol clock, in symbols, in (-1/2, 1/2]: the clock's phase at the instants the stream's power peaks. With a symbol-rate error it is the value at the middle of the block. For a pulse that is not band limited, read at a whole number of samples a symbol, it is off the eye center by where the samples fall in the symbol: up to 0.011 symbols for a rectangle at 4 (the validation report's finding `whole_n_rect_sampling_phase`). 0 when the block has no power.
    rate : float
        How far the eye center moves on the clock each symbol of the clock, in symbols: for symbols that last `sps * (1 + eps)` samples it is `eps / (1 + eps)`. From how far `tau` moved since the previous block, so 0 until `has_rate` is 1, and right only while the timing moves under half a symbol between the two blocks' middles.
    quality : float
        `|c| / sum |x|^2`, in [0, 1]: how much of the block's power is the symbol-rate line. Near 0 with no signal, with no transitions, or with a clock error that turns the line through a full cycle inside the block. 0 when the block has no power.
    power : float
        Mean `|x|^2` over the block.
    symbols : float
        The block's length in symbols of the clock: samples / sps.
    has_rate : int
        1 when a previous block exists to take `rate` against, else 0.
    eye : float
        Where an eye center sits on the INPUT's timeline: the sample index, counted from create or reset and not whole, of the eye center nearest the block's middle. Other eye centers are whole symbols (`sps` samples) either side. On a matched instance the converter's group delay and the lead-in it skipped are taken out, so the index is into the samples the estimate was handed. 0 when the block has no power.
    """

    @property
    def tau(self) -> float:
        """Where the eye center sits on the estimator's symbol clock, in
        symbols, in (-1/2, 1/2]: the clock's phase at the instants the stream's
        power peaks. With a symbol-rate error it is the value at the middle of
        the block. For a pulse that is not band limited, read at a whole number
        of samples a symbol, it is off the eye center by where the samples fall
        in the symbol: up to 0.011 symbols for a rectangle at 4 (the validation
        report's finding `whole_n_rect_sampling_phase`). 0 when the block has
        no power.
        """

    @property
    def rate(self) -> float:
        """How far the eye center moves on the clock each symbol of the clock,
        in symbols: for symbols that last `sps * (1 + eps)` samples it is `eps
        / (1 + eps)`. From how far `tau` moved since the previous block, so 0
        until `has_rate` is 1, and right only while the timing moves under half
        a symbol between the two blocks' middles.
        """

    @property
    def quality(self) -> float:
        """`|c| / sum |x|^2`, in [0, 1]: how much of the block's power is the
        symbol-rate line. Near 0 with no signal, with no transitions, or with a
        clock error that turns the line through a full cycle inside the block.
        0 when the block has no power.
        """

    @property
    def power(self) -> float:
        """Mean `|x|^2` over the block."""

    @property
    def symbols(self) -> float:
        """The block's length in symbols of the clock: samples / sps."""

    @property
    def has_rate(self) -> int:
        """1 when a previous block exists to take `rate` against, else 0."""

    @property
    def eye(self) -> float:
        """Where an eye center sits on the INPUT's timeline: the sample index,
        counted from create or reset and not whole, of the eye center nearest
        the block's middle. Other eye centers are whole symbols (`sps` samples)
        either side. On a matched instance the converter's group delay and the
        lead-in it skipped are taken out, so the index is into the samples the
        estimate was handed. 0 when the block has no power.
        """

@final
class PolynomialPhaseEstimate(tuple[float, float, float]):
    """Polynomial-phase estimate: carrier frequency, chirp rate, and a rough
    SNR confidence.

    Attributes
    ----------
    freq_norm : float
        frequency, cycles/sample, in [-0.5, 0.5).
    rate_norm : float
        chirp rate, cycles/sample^2.
    snr_db : float
        winning-row peak-to-mean (rough confidence). Compare it with the estimator's noise threshold to tell a tone from noise.
    """

    @property
    def freq_norm(self) -> float:
        """frequency, cycles/sample, in [-0.5, 0.5)."""

    @property
    def rate_norm(self) -> float:
        """chirp rate, cycles/sample^2."""

    @property
    def snr_db(self) -> float:
        """winning-row peak-to-mean (rough confidence). Compare it with the
        estimator's noise threshold to tell a tone from noise.
        """

@final
class PolynomialPhasePerformance(tuple[float, float, float, float, float, float]):
    """What one estimate can be expected to do: how often it is wrong or
    refused, and how close it is when right.

    Attributes
    ----------
    p_wrong : float
        the most often noise reads higher somewhere else, so that the frequency returned is wrong: a probability, at most 1.
    p_miss : float
        the most often the right peak's `snr_db` is under the threshold, a probability; for 16 samples or more.
    freq_sd : float
        standard deviation of `freq_norm` when the peak is right, cycles/sample, for a steady tone and no rate search. Too small with either: see dp_ppe_performance().
    threshold_db : float
        the `snr_db` noise alone passes with the probability asked for.
    chirp_loss_db : float
        what a chirp the search does not cover takes off the peak, dB; 0 with a rate search.
    rho : float
        the whole segment's SNR, linear: its length times one sample's, less the chirp loss.
    """

    @property
    def p_wrong(self) -> float:
        """the most often noise reads higher somewhere else, so that the
        frequency returned is wrong: a probability, at most 1.
        """

    @property
    def p_miss(self) -> float:
        """the most often the right peak's `snr_db` is under the threshold, a
        probability; for 16 samples or more.
        """

    @property
    def freq_sd(self) -> float:
        """standard deviation of `freq_norm` when the peak is right,
        cycles/sample, for a steady tone and no rate search. Too small with
        either: see dp_ppe_performance().
        """

    @property
    def threshold_db(self) -> float:
        """the `snr_db` noise alone passes with the probability asked for."""

    @property
    def chirp_loss_db(self) -> float:
        """what a chirp the search does not cover takes off the peak, dB; 0
        with a rate search.
        """

    @property
    def rho(self) -> float:
        """the whole segment's SNR, linear: its length times one sample's, less
        the chirp loss.
        """

@final
class SymbolTimingEstimator:
    """Create an estimator whose symbol clock runs at sps samples a symbol.

    The bound on sps is the line's own: the power is sampled sps times a symbol
    and its symbol-rate line sits at `1 / sps` cycles a sample, which is below
    the Nyquist rate only for `sps > 2`. How close to 2 a given pulse allows is
    a property of the pulse, not of this object.

    Parameters
    ----------
    sps : float, default 4.0
        Samples per symbol of the stream handed to it; finite and above 2
        (default: 4.0).

    Raises
    ------
    ValueError
        If construction fails. The exception message is
        ``SymbolTimingEstimator: invalid parameter (need a finite sps above
        2)``.

    Examples
    --------
    >>> from doppler.estimation import SymbolTimingEstimator
    >>> te = SymbolTimingEstimator(sps=4.0)
    >>> te.sps
    4.0

    """

    def __init__(self, sps: float = 4.0) -> None: ...
    def estimate(self, x: complex, /) -> TimingEstimate:
        """Estimate the symbol timing from one block of samples
        (matched-filtered for SymbolTimingEstimator, as they arrive for
        MatchedSymbolTimingEstimator); returns a TimingEstimate. The block is
        the whole call, so its length sets the estimate's variance; consecutive
        calls stay on one symbol clock, and from the second call on the result
        also carries the symbol rate's error.

        The block is the whole call: its length sets the estimate's variance
        and the time the estimate takes. Consecutive calls stay on one symbol
        clock, and from the second call that had power the result carries the
        symbol rate's error.

        Parameters
        ----------
        x : complex
            Matched-filtered samples, `sps` a symbol.

        Returns
        -------
        TimingEstimate
            The block's estimate.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import SymbolTimingEstimator
        >>> n = np.arange(4 * 256)
        >>> # power peaking a quarter symbol into each symbol, on any carrier
        >>> x = np.sqrt(1.0 + 0.5 * np.cos(2 * np.pi * (n / 4 - 0.25)))
        >>> x = (x * np.exp(1j * 0.3 * n)).astype(np.complex64)
        >>> e = SymbolTimingEstimator(sps=4.0).estimate(x)
        >>> round(e.tau, 3), round(e.quality, 3), e.symbols, e.has_rate
        (0.25, 0.25, 256.0, 0)

        """

    def reset(self) -> None:
        """Return the symbol clock to zero and forget the previous block and
        any block in progress; keep `sps`.

        The next estimate is then the first again: its `tau` is on a clock that
        starts at the next sample, and it carries no `rate`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import SymbolTimingEstimator
        >>> n = np.arange(1024)
        >>> x = np.sqrt(1.0 + 0.5 * np.cos(2 * np.pi * n / 4)).astype(np.complex64)
        >>> te = SymbolTimingEstimator(sps=4.0)
        >>> te.estimate(x).has_rate, te.estimate(x).has_rate
        (0, 1)
        >>> te.reset()
        >>> te.estimate(x).has_rate
        0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the SymbolTimingEstimator has already been
        destroyed.

        Returns
        -------
        int
            Byte length of one serialized state blob.
        """

    def get_state(self) -> bytes:
        """Serialize this object's mutable state to bytes.

        Captures the state that evolves as the object runs, including any value
        a setter changed after construction, so a blob taken now and restored
        later resumes from this point. Construction parameters are not
        restored: restore into an object built the same way. A core may check
        some of them and refuse a blob built differently.

        The blob is opaque and always `state_bytes()` long. Its layout is an
        implementation detail of the C core and is not a stable format across
        builds.

        Raises ``RuntimeError`` if the SymbolTimingEstimator has already been
        destroyed.

        Returns
        -------
        bytes
            Opaque snapshot, `state_bytes()` bytes long.
        """

    def set_state(self, blob: bytes, /) -> None:
        """Restore mutable state from a `get_state()` blob.

        Overwrites the live state in place, including any value a setter
        changed after construction. Construction parameters are not restored:
        restore into an object built the same way. Length is validated against
        `state_bytes()` before the blob is handed to the C core, which may
        reject it too: a core may check some construction parameters and refuse
        a blob built differently.

        Raises ``TypeError`` if *blob* is not bytes, ``ValueError`` if its
        length differs from `state_bytes()` or the core rejects it, and
        ``RuntimeError`` if the SymbolTimingEstimator has already been
        destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def sps(self) -> float:
        """Samples per symbol of the stream handed to estimate."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "SymbolTimingEstimator":
        """Enter a context manager, returning this object.

        Lets a SymbolTimingEstimator be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        SymbolTimingEstimator
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the SymbolTimingEstimator.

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
class MatchedSymbolTimingEstimator:
    """Create an estimator with a matched filter of its own, for a stream of
    sps samples a symbol that nothing has filtered.

    Builds one matched `RateConverter` for the rate `DP_TIMING_EST_MATCHED_SPS
    / sps`, droop compensation on, and runs the symbol clock on its output at
    DP_TIMING_EST_MATCHED_SPS samples a symbol. The converter's terminal stage
    is the matched filter and runs at that fixed rate: nothing steers it.
    dp_timing_est_estimate() then takes the unfiltered samples, and its
    record's `symbols` counts the converter outputs the block gave, so a block
    that ends inside the lead-in reports fewer symbols than it was handed
    (none, while the lead-in lasts).

    Parameters
    ----------
    sps : float, default 8.0
        Samples per symbol of the input, any real number of 4 or more.
    pulse : Literal["iandd", "rrc"], default "rrc"
        The pulse the matched filter is built for.
        One of ``"iandd"``, ``"rrc"``.
    beta : float, default 0.35
        Root-raised-cosine roll-off, 0 to 1; ignored for the rectangle.
    span : int, default 8
        One-sided root-raised-cosine span in symbols, 1 or more; ignored for
        the rectangle.

    Raises
    ------
    ValueError
        If construction fails. The exception message is
        ``MatchedSymbolTimingEstimator: invalid parameter (need a finite sps of
        4 or more, pulse iandd or rrc, 0 <= beta <= 1, span >= 1)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.estimation import MatchedSymbolTimingEstimator
    >>> n = np.arange(4096)
    >>> # +1 -1 +1 ... through a root-raised cosine at 8 samples a symbol,
    >>> # with a symbol instant at sample 3 and every 8 after it
    >>> x = (0.25 * np.cos(np.pi * (n - 3.0) / 8.0)).astype(np.complex64)
    >>> te = MatchedSymbolTimingEstimator(sps=8.0, pulse="rrc")
    >>> e = te.estimate(x)
    >>> bool(abs(e.eye % 8.0 - 3.0) < 0.1), e.symbols
    (True, 490.25)

    """

    def __init__(
        self,
        sps: float = 8.0,
        pulse: Literal["iandd", "rrc"] = "rrc",
        beta: float = 0.35,
        span: int = 8,
    ) -> None: ...
    def estimate(self, x: complex, /) -> TimingEstimate:
        """Estimate the symbol timing from one block of samples
        (matched-filtered for SymbolTimingEstimator, as they arrive for
        MatchedSymbolTimingEstimator); returns a TimingEstimate. The block is
        the whole call, so its length sets the estimate's variance; consecutive
        calls stay on one symbol clock, and from the second call on the result
        also carries the symbol rate's error.

        The block is the whole call: its length sets the estimate's variance
        and the time the estimate takes. Consecutive calls stay on one symbol
        clock, and from the second call that had power the result carries the
        symbol rate's error.

        Parameters
        ----------
        x : complex
            Matched-filtered samples, `sps` a symbol.

        Returns
        -------
        TimingEstimate
            The block's estimate.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import SymbolTimingEstimator
        >>> n = np.arange(4 * 256)
        >>> # power peaking a quarter symbol into each symbol, on any carrier
        >>> x = np.sqrt(1.0 + 0.5 * np.cos(2 * np.pi * (n / 4 - 0.25)))
        >>> x = (x * np.exp(1j * 0.3 * n)).astype(np.complex64)
        >>> e = SymbolTimingEstimator(sps=4.0).estimate(x)
        >>> round(e.tau, 3), round(e.quality, 3), e.symbols, e.has_rate
        (0.25, 0.25, 256.0, 0)

        """

    def reset(self) -> None:
        """Return the symbol clock to zero and forget the previous block and
        any block in progress; keep `sps`.

        The next estimate is then the first again: its `tau` is on a clock that
        starts at the next sample, and it carries no `rate`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import SymbolTimingEstimator
        >>> n = np.arange(1024)
        >>> x = np.sqrt(1.0 + 0.5 * np.cos(2 * np.pi * n / 4)).astype(np.complex64)
        >>> te = SymbolTimingEstimator(sps=4.0)
        >>> te.estimate(x).has_rate, te.estimate(x).has_rate
        (0, 1)
        >>> te.reset()
        >>> te.estimate(x).has_rate
        0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the MatchedSymbolTimingEstimator has already
        been destroyed.

        Returns
        -------
        int
            Byte length of one serialized state blob.
        """

    def get_state(self) -> bytes:
        """Serialize this object's mutable state to bytes.

        Captures the state that evolves as the object runs, including any value
        a setter changed after construction, so a blob taken now and restored
        later resumes from this point. Construction parameters are not
        restored: restore into an object built the same way. A core may check
        some of them and refuse a blob built differently.

        The blob is opaque and always `state_bytes()` long. Its layout is an
        implementation detail of the C core and is not a stable format across
        builds.

        Raises ``RuntimeError`` if the MatchedSymbolTimingEstimator has already
        been destroyed.

        Returns
        -------
        bytes
            Opaque snapshot, `state_bytes()` bytes long.
        """

    def set_state(self, blob: bytes, /) -> None:
        """Restore mutable state from a `get_state()` blob.

        Overwrites the live state in place, including any value a setter
        changed after construction. Construction parameters are not restored:
        restore into an object built the same way. Length is validated against
        `state_bytes()` before the blob is handed to the C core, which may
        reject it too: a core may check some construction parameters and refuse
        a blob built differently.

        Raises ``TypeError`` if *blob* is not bytes, ``ValueError`` if its
        length differs from `state_bytes()` or the core rejects it, and
        ``RuntimeError`` if the MatchedSymbolTimingEstimator has already been
        destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def sps(self) -> float:
        """Samples per symbol of the stream handed to estimate."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "MatchedSymbolTimingEstimator":
        """Enter a context manager, returning this object.

        Lets a MatchedSymbolTimingEstimator be used in a `with` statement so
        its C resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        MatchedSymbolTimingEstimator
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the MatchedSymbolTimingEstimator.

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
class PolynomialPhaseEstimator:
    """Create a polynomial-phase estimator.

    Parameters
    ----------
    max_len : int, default 4096
        Maximum input sequence length (>= 4).
    max_rate : float, default 0.0
        Chirp-rate search half-span (cycles/sample^2); 0 searches frequency
        only (a single FFT — near-static Doppler).

    Raises
    ------
    ValueError
        If construction fails. The exception message is
        ``PolynomialPhaseEstimator: max_len must be at least 4 samples and
        small enough to fit in memory, and max_rate at least 0 (0 searches the
        frequency alone)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.estimation import PolynomialPhaseEstimator
    >>> obj = PolynomialPhaseEstimator()

    """

    def __init__(self, max_len: int = 4096, max_rate: float = 0.0) -> None: ...
    def reset(self) -> None:
        """Do nothing — the estimator keeps no running state between calls.

        A feedforward analyzer computes each estimate purely from the segment
        it is handed, so there is nothing to clear. The method exists only to
        satisfy the common object protocol; calling it is always safe and has
        no effect.

        Examples
        --------
        >>> from doppler.estimation import PolynomialPhaseEstimator
        >>> p = PolynomialPhaseEstimator(max_len=512, max_rate=0.0)
        >>> p.reset()   # no-op: an estimate depends only on the next
        >>> #           segment

        """

    def estimate(self, x: complex, /) -> PolynomialPhaseEstimate:
        """Estimate (freq, chirp-rate) of a complex sequence by dechirp and FFT
        peak search over the chirp-rate hypotheses.

        Runs the full 2-D matched-filter search in one shot: for each
        chirp-rate hypothesis the segment is dechirped and FFT-ed, and the peak
        of the resulting surface — refined sub-bin by parabolic interpolation
        on both axes — gives the estimate. With max_rate = 0 the rate axis
        collapses to a single FFT (pure Doppler) and the returned rate is
        forced to exactly 0.

        A search of more than eight rates is made in two passes. Every rate is
        first transformed at a little over twice the segment's length. They are
        transformed again at `nfft` from the highest first peak down, until one
        is more than 0.25 dB under the highest second peak so far, and so are
        the neighbours of the best. The estimate is read from the second pass
        alone. It can differ from that of a search of every rate at `nfft` only
        where the best rate read more than 0.25 dB low in the first pass. The
        0.25 dB is measured: a bound would be 3 dB, and on noise would
        transform nearly every rate again. `validate_ppe_screen` makes both
        searches. On noise, with and without a tone over the whole segment,
        none of 6,000 estimates differed at the sizes AsyncDsssReceiver's
        hand-over searches, and one of 1,500,000 at 512 samples. With a tone
        there for only a half to a twelfth of the segment it was none of 2,000
        and three of 500,000. One that does differ has a peak lower than the
        best by less than what the best read low by, less 0.25 dB. The first
        pass can be split across threads: dp_ppe_set_threads(). On a segment
        much shorter than max_len the rates are nearly level and most are
        transformed twice, so it gains nothing: build the estimator for the
        length it is given.

        Feed a segment whose modulation has already been stripped (data-aided
        by the known symbols, or non-data-aided by the M-th-power trick —
        remembering that raising to the M-th power scales both returned values
        by M). The result carries freq_norm (cycles/sample), rate_norm
        (cycles/sample^2), and snr_db (a rough peak-to-mean confidence).

        Parameters
        ----------
        x : complex
            Complex segment (modulation already stripped by the caller).

        Returns
        -------
        PolynomialPhaseEstimate
            The estimate; all fields are zeroed if n_in is out of range.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import PolynomialPhaseEstimator
        >>> m = np.arange(512)
        >>> f, r = 0.05, 1e-5               # true Doppler + chirp rate
        >>> x = np.exp(2j*np.pi*(f*m + 0.5*r*m*m)).astype(np.complex64)
        >>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)
        >>> e = p.estimate(x)                        # one-shot coherent search
        >>> round(e.freq_norm, 4), round(e.rate_norm, 7)
        (0.0501, 1e-05)

        """

    def spectrum(
        self,
        x: npt.NDArray[np.complex64],
        rate_norm: float = 0.0,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """The spectrum an estimate reads its peak from, to look at or draw.

        One row of dp_ppe_estimate()'s search: the segment with the chirp
        rate_norm taken out, in the same window and the same transform. In dB
        over the row's own mean, so at the estimate's `rate_norm` the peak
        stands `snr_db` high, to within the interpolation between two points,
        and the noise threshold draws straight onto it.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            The segment, as given to dp_ppe_estimate().
        rate_norm : float, default 0.0
            Chirp rate to take out, cycles/sample^2.
        out : npt.NDArray[np.float32] | None
            `nfft` points: point `k` is at `k / nfft - 0.5` cycles/sample.

        Returns
        -------
        NDArray[np.float32]
            `nfft`, or 0 with nothing written for a length out of range, a rate
            that is not finite, or too little room.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import PolynomialPhaseEstimator
        >>> x = np.exp(2j * np.pi * 0.125 * np.arange(512)).astype(np.complex64)
        >>> p = PolynomialPhaseEstimator(max_len=512)
        >>> db = p.spectrum(x)
        >>> k = int(np.argmax(db))
        >>> k / p.nfft - 0.5                                   # cycles a sample
        0.125
        >>> bool(abs(db[k] - p.estimate(x).snr_db) < 0.1)
        True

        """

    def spectrum_max_out(self) -> int:
        """Points dp_ppe_spectrum() writes: `nfft`.

        Returns
        -------
        int
            `nfft`.
        """

    def noise_threshold_db(self, n: int, pfa: float) -> float:
        """The snr_db that noise alone passes with probability pfa.

        Compare an estimate's snr_db with this to ask whether there was a tone
        at all: on noise it is passed with probability about pfa. It grows with
        the length and with the chirp-rate span, because both give noise more
        places to peak, so ask for it at the length you estimate over.

        How close it is was measured at a pfa of 1e-3 with no rate search
        (docs/design/ppe.md, section 6). On Gaussian noise, at 3,352 and 4,692
        samples, the rate is within 10% of pfa. On squared Gaussian noise, what
        a BPSK caller's squaring leaves, it is under pfa there. A short segment
        passes more often than pfa on Gaussian noise, at 512 samples already:
        snr_db is taken against the mean of the segment's own spectrum, and a
        short one's mean varies. With a rate search the threshold counts the
        rates too, and its accuracy is not certified.

        Parameters
        ----------
        n : int
            Samples in the segment, in `[4, max_len]`.
        pfa : float
            The probability, in (0, 1), and as low as dp_ppe_noise_design()
            asks.

        Returns
        -------
        float
            The threshold in dB, or NaN for an argument out of range.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.estimation import PolynomialPhaseEstimator
        >>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)
        >>> thr = p.noise_threshold_db(4096, 1e-3)
        >>> round(thr, 2)
        14.51
        >>> rng = np.random.default_rng(1)
        >>> w = rng.standard_normal((4096, 2)) @ np.array([1, 1j])
        >>> bool(p.estimate(w.astype(np.complex64)).snr_db > thr)   # noise
        False
        >>> tone = np.exp(2j * np.pi * 0.1 * np.arange(4096))
        >>> x = (w + 0.2 * tone).astype(np.complex64)               # -17 dB
        >>> bool(p.estimate(x).snr_db > thr)
        True

        """

    def performance(
        self,
        n: int,
        snr_db: float,
        rate_norm: float,
        pfa: float,
    ) -> PolynomialPhasePerformance:
        """How often an estimate over n samples is right, and how close: the
        question to ask when choosing a length.

        For a tone in Gaussian noise. An estimate fails in two ways. Noise can
        read higher at some other frequency, and then the frequency returned is
        wrong (`p_wrong`). Or the right peak can sit under the threshold that
        keeps noise out, and a caller who checks it refuses a good estimate
        (`p_miss`). Both are bounds: a checked estimate is lost with a
        probability of at most their sum, and `p_wrong` is well above the real
        rate where it is large. `p_miss` is one from 16 samples up: under that
        a peak can be missed a little more often than it says. When the peak is
        right, `freq_sd` is how far off it is, for a steady tone and no rate
        search.

        With a chirp or a rate search `freq_sd` is too small. By how much, as
        test_ppe_core.c measures it at -11 dB a sample:

        - A chirp nobody searches: 1.5 times at 1 dB of `chirp_loss_db` and 4.6
          times at 3 dB. The frequency found is the one mid-segment, so the
          drift from there to either end comes on top.
        - A rate search, 512 samples: `freq_norm` is the first sample's
          frequency, and the error of the rate is in it: 4.6 times.
          Mid-segment, `freq_norm + rate_norm * (n - 1) / 2`, it is 1.3 times.

        A tone whose frequency changes loses part of its peak when the
        estimator does not search chirp rates. `chirp_loss_db` is that loss,
        and the other numbers include it. With a search it is 0, and the rates
        searched are counted as more places for noise to peak.

        Parameters
        ----------
        n : int
            Samples in the segment, in `[4, max_len]`.
        snr_db : float
            One sample's signal power over its noise power, dB: the input's,
            not the `snr_db` an estimate returns.
        rate_norm : float
            The tone's own chirp rate, cycles/sample^2; 0 for a steady tone.
            With a rate search it must lie inside `max_rate`.
        pfa : float
            The false-alarm probability the threshold is set for, as
            dp_ppe_noise_threshold_db() takes it.

        Returns
        -------
        PolynomialPhasePerformance
            The expectation; every field NaN for an argument out of range.

        Examples
        --------
        >>> from doppler.estimation import PolynomialPhaseEstimator
        >>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)
        >>> for n in (1024, 1280, 1536):       # how long, at -15 dB?
        ...     e = p.performance(n, -15.0, 0.0, 1e-3)
        ...     print(n, round(e.p_wrong + e.p_miss, 3))
        1024 0.146
        1280 0.034
        1536 0.006

        """

    def set_threads(self, n: int) -> None:
        """Set how many threads share the search over the chirp rates.

        One until this is called. The estimate is the same to the bit at any
        count. The threads start at the first estimate after this and wait
        between calls; dp_ppe_destroy() ends them. A search of eight rates or
        fewer has nothing to share and always runs on the caller.

        Parameters
        ----------
        n : int
            Threads, the caller included; 1 for none of its own, 0 or less for
            one a usable processor.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_threads failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.estimation import PolynomialPhaseEstimator
        >>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)
        >>> p.threads
        1
        >>> p.set_threads(2)
        >>> p.threads
        2

        """

    @property
    def threads(self) -> int:
        """Threads the search over the chirp rates is split across, the caller
        included: what dp_ppe_set_threads() asked for, at most one for every
        eight rates.
        """

    @property
    def max_len(self) -> int:
        """max input length (sizes the plan/scratch)."""

    @property
    def nfft(self) -> int:
        """zero-padded transform length: 4 * next_pow_two (max_len). The 4x is
        deliberate -- a finer frequency grid before the parabolic peak
        refinement, which matters because the input is often short (preamble
        partials, symbol streams). It also sizes `buf`, `spec` and `mag`, so
        the footprint is 4x what a bare next-pow2 would suggest.
        """

    @property
    def max_rate(self) -> float:
        """chirp-rate search half-span (cycles/sample^2)."""

    @property
    def n_rate(self) -> int:
        """number of chirp-rate hypotheses (1 if max_rate=0)."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "PolynomialPhaseEstimator":
        """Enter a context manager, returning this object.

        Lets a PolynomialPhaseEstimator be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        PolynomialPhaseEstimator
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the PolynomialPhaseEstimator.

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

def timing_mcrb(
    pulse: int,
    beta: float,
    sps: float,
    esn0_db: float,
    symbols: float,
) -> float:
    """The modified Cramér-Rao bound on symbol timing: the least variance,
    in symbols squared, of any unbiased timing estimate.

    For symbols iid unit-power symbols of a pulse in white noise at Es/N0
    esn0_db, the symbols' cross terms vanish in expectation and

    MCRB(tau / T) = 1 / (8 pi^2 xi L gamma)

    with `gamma` the linear Es/N0, `L` the symbols and `xi` the pulse's
    normalized mean-square bandwidth as the receiver samples it
    (docs/design/timing-estimator.md, 4.5):

    - DP_RC_PULSE_RRC, roll-off beta: `1/12 + beta^2 (1/4 - 2/pi^2)`, the
      raised-cosine spectrum's second moment; sps is not read.
    - DP_RC_PULSE_IANDD, the rectangle averaged over each sample's interval
      at sps samples a symbol: only the two samples a symbol edge falls in
      move with the timing, sps each per symbol, so `2 sps / (4 pi^2)`,
      against the transmitted symbol's unit energy that Es/N0 is referenced
      to; beta is not read.

    A loop of one-sided noise bandwidth `B_L T` (cycles a symbol) sees the
    same bound with symbols `1 / (2 B_L T)`, so symbols is a double.

    Parameters
    ----------
    pulse : int
        DP_RC_PULSE_IANDD (0, the rectangle) or DP_RC_PULSE_RRC (1).
    beta : float
        The RRC's roll-off, from 0 to 1.
    sps : float
        The rectangle's samples a symbol, > 0.
    esn0_db : float
        Es/N0 in dB, finite.
    symbols : float
        The symbols observed, > 0.

    Returns
    -------
    float
        The bound in symbols squared, or NaN for a bad argument.

    Examples
    --------
    >>> from doppler.estimation import timing_mcrb
    >>> round(timing_mcrb(0, 0.0, 4.0, 4.0, 128.0) ** 0.5, 4)  # rectangle
    0.0139
    >>> round(timing_mcrb(1, 0.35, 0.0, 4.0, 128.0) ** 0.5, 4)  # RRC 0.35
    0.021

    """

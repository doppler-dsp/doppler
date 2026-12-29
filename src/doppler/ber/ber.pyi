# ber/ber.pyi — type stubs for the ber C extension.
from typing import Literal, final

import numpy as np
import numpy.typing as npt

@final
class RateInterval(tuple[float, float, float, float, float, int, int]):
    """Error-rate point estimate with a Gamma/chi-square confidence interval.
    Assert on `lo`, never `p_hat`.

    Attributes
    ----------
    p_hat : float
        Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = 1, 0 at r = 0, NAN when N = 0.
    lo : float
        Lower confidence limit.
    hi : float
        Upper confidence limit.
    rel : float
        Relative standard error `1/sqrt(r)`.
    conf : float
        Confidence level used.
    errors : int
        `r`.
    symbols : int
        `N` (or bits, for a BER).
    """

    @property
    def p_hat(self) -> float:
        """Point estimate: unbiased `(r-1)/(N-1)` for r >= 2, `r/N` at r = 1, 0
        at r = 0, NAN when N = 0.
        """

    @property
    def lo(self) -> float:
        """Lower confidence limit."""

    @property
    def hi(self) -> float:
        """Upper confidence limit."""

    @property
    def rel(self) -> float:
        """Relative standard error `1/sqrt(r)`."""

    @property
    def conf(self) -> float:
        """Confidence level used."""

    @property
    def errors(self) -> int:
        """`r`."""

    @property
    def symbols(self) -> int:
        """`N` (or bits, for a BER)."""

@final
class BerReport(tuple[float, float, float, float, float, float, int, int, int, int, float, float, float, float, float, float, float, float, int, int, int, int, int, int, int]):
    """An error rate with what is needed to believe it. `ok` is 1 when
    `BerMeter.verdict` is "ok"; NaN where the Es/N0 was not given or nothing
    was scored.

    Attributes
    ----------
    ser : float
        Symbol error rate.
    ser_lo : float
        Its lower confidence limit.
    ser_hi : float
        Its upper confidence limit.
    ber : float
        Bit error rate, on Gray labels.
    ber_lo : float
        Its lower confidence limit.
    ber_hi : float
        Its upper confidence limit.
    errors : int
        Symbol errors.
    symbols : int
        Symbols scored.
    bit_errors : int
        Bit errors.
    bits : int
        Bits scored.
    evm_db : float
        EVM, the mean over bursts; NaN if none.
    snr_db : float
        Blind Es/N0, likewise.
    esn0_db : float
        The Es/N0 stated, NaN if none.
    theory_ser : float
        The coherent bound there, NaN if none.
    theory_ber : float
        Its Gray-coded bit rate.
    loss_db : float
        dB lost against theory: dp_ber_meter_loss().
    loss_lo : float
        Its lower limit.
    loss_hi : float
        Its upper limit.
    start : int
        The start asked for in the last burst.
    lo : int
        First symbol scored in the last burst.
    hi : int
        One past the last, at most the truth's end.
    least : int
        The fewest symbols that burst needed.
    measured : int
        Bursts scored.
    refused : int
        Bursts refused, which the rates leave out.
    ok : int
        1 when the verdict is DP_BER_VERDICT_OK.
    """

    @property
    def ser(self) -> float:
        """Symbol error rate."""

    @property
    def ser_lo(self) -> float:
        """Its lower confidence limit."""

    @property
    def ser_hi(self) -> float:
        """Its upper confidence limit."""

    @property
    def ber(self) -> float:
        """Bit error rate, on Gray labels."""

    @property
    def ber_lo(self) -> float:
        """Its lower confidence limit."""

    @property
    def ber_hi(self) -> float:
        """Its upper confidence limit."""

    @property
    def errors(self) -> int:
        """Symbol errors."""

    @property
    def symbols(self) -> int:
        """Symbols scored."""

    @property
    def bit_errors(self) -> int:
        """Bit errors."""

    @property
    def bits(self) -> int:
        """Bits scored."""

    @property
    def evm_db(self) -> float:
        """EVM, the mean over bursts; NaN if none."""

    @property
    def snr_db(self) -> float:
        """Blind Es/N0, likewise."""

    @property
    def esn0_db(self) -> float:
        """The Es/N0 stated, NaN if none."""

    @property
    def theory_ser(self) -> float:
        """The coherent bound there, NaN if none."""

    @property
    def theory_ber(self) -> float:
        """Its Gray-coded bit rate."""

    @property
    def loss_db(self) -> float:
        """dB lost against theory: dp_ber_meter_loss()."""

    @property
    def loss_lo(self) -> float:
        """Its lower limit."""

    @property
    def loss_hi(self) -> float:
        """Its upper limit."""

    @property
    def start(self) -> int:
        """The start asked for in the last burst."""

    @property
    def lo(self) -> int:
        """First symbol scored in the last burst."""

    @property
    def hi(self) -> int:
        """One past the last, at most the truth's end."""

    @property
    def least(self) -> int:
        """The fewest symbols that burst needed."""

    @property
    def measured(self) -> int:
        """Bursts scored."""

    @property
    def refused(self) -> int:
        """Bursts refused, which the rates leave out."""

    @property
    def ok(self) -> int:
        """1 when the verdict is DP_BER_VERDICT_OK."""

@final
class BerLoss(tuple[float, float, float]):
    """Es/N0 lost against the coherent bound, in dB, with its interval.
    `loss_db` and `lo` are NaN with no errors counted; `hi` still holds.

    Attributes
    ----------
    loss_db : float
        At the point estimate; NAN with no errors.
    lo : float
        At the rate's lower limit; NAN with no errors.
    hi : float
        At the rate's upper limit: the most lost.
    """

    @property
    def loss_db(self) -> float:
        """At the point estimate; NAN with no errors."""

    @property
    def lo(self) -> float:
        """At the rate's lower limit; NAN with no errors."""

    @property
    def hi(self) -> float:
        """At the rate's upper limit: the most lost."""

@final
class BerLockWindow(tuple[int, int, int, int]):
    """When every lock flag came up and stayed up, and how often one changed
    after that. `at` is -1 when the link did not lock.

    Attributes
    ----------
    at : int
        Index every flag is sustained from, or -1.
    which : int
        The flag that decided at.
    changes : int
        Changes of any flag after at.
    first_change : int
        Index of the first of them, or -1.
    """

    @property
    def at(self) -> int:
        """Index every flag is sustained from, or -1."""

    @property
    def which(self) -> int:
        """The flag that decided at."""

    @property
    def changes(self) -> int:
        """Changes of any flag after at."""

    @property
    def first_change(self) -> int:
        """Index of the first of them, or -1."""

BER_VERDICT: dict[int, str]
"""Names of the ber_verdict values, keyed by code (DP_BER_VERDICT_UNMEASURED ..
DP_BER_VERDICT_FEW_ERRORS).
"""
BER_ALIGN_REFUSAL: dict[int, str]
"""Names of the ber_align_refusal values, keyed by code (DP_BER_REFUSAL_UNTRIED
.. DP_BER_REFUSAL_WRONG_TRUTH).
"""

@final
class BerMeter:
    """Create a meter for constellation m stopping at target_errors.

    Parameters
    ----------
    m : int, default 4
        Constellation order (2, 4, 8).
    target_errors : int, default 200
        Inverse-binomial stop condition; 0 selects 200.
    conf : float, default 0.99
        Two-sided confidence level; 0 selects 0.99.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``m must be 2, 4 or 8
        and conf must lie in (0, 1)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.ber import BerMeter
    >>> obj = BerMeter()

    """

    def __init__(
        self,
        m: int = 4,
        target_errors: int = 200,
        conf: float = 0.99,
    ) -> None: ...
    def reset(self) -> None:
        """Zero the running counters; keep the configuration and the truth.

        Returns the meter to a fresh count while preserving m, the error
        target, the confidence level and the installed truth sequence, so one
        meter can measure independent captures back to back without
        reinstalling truth. The last detected alignment is left untouched; call
        align() again for the next capture before scoring it.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(0)
        >>> truth = rng.integers(0, 4, size=400).astype(np.uint8)
        >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
        >>> rx = np.exp(1j * ang).astype(np.complex64)
        >>> met = BerMeter(m=4)
        >>> met.set_truth(truth)
        >>> met.align(rx, n_marker=64)
        1
        >>> met.score(rx)
        336
        >>> met.symbols
        336
        >>> met.reset()               # reuse the meter for the next capture
        >>> (met.errors, met.symbols)
        (0, 0)

        """

    def set_truth(
        self,
        truth: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    ) -> None:
        """Install the transmitted symbol INDICES (0..m-1, not Gray labels)
        this meter scores against. Copied, so the caller's buffer need not
        outlive the call, and reused across every burst. Raises ValueError if
        any index is outside 0..m-1.

        Copied, so the caller's buffer need not outlive the call, and reused
        across every burst. Values are symbol INDICES in `0..m-1` (not Gray
        labels): the meter Gray-encodes each side itself when it counts bit
        errors, so handing it Gray labels would double-encode and inflate the
        rate.

        After installing a different truth, call align() or measure() before
        score(): an alignment belongs to the truth it came from, and score()
        counts nothing against another. Installing the same one again keeps the
        alignment. They are told apart by length and CRC-32.

        The saved state holds the counts, not the sequence. After set_state()
        on a new meter install it again, and counting goes on from there.

        Parameters
        ----------
        truth : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Transmitted symbol indices, each in `0..m-1`.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_truth failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> met = BerMeter(m=4)
        >>> truth = np.array(
        ...     [0, 3, 1, 2, 2, 0], dtype=np.uint8)  # indices, 0..3
        >>> met.set_truth(truth)
        >>> met.set_truth(np.array([9], dtype=np.uint8))  # 9 is not in 0..3
        Traceback (most recent call last):
        ValueError: set_truth failed (rc=-4)

        """

    def align(
        self,
        rx: npt.NDArray[np.complex64],
        t0: int = 0,
        n_marker: int = 0,
        period: int = 0,
        lag_span: int = 0,
        pfa: float = 0.0,
    ) -> int:
        """Detect where the recovered symbols sit against truth, returning a
        BerAlign. The alignment is DETECTED by correlating a known marker --
        truth[t0 : t0+n_marker], optionally repeating every `period` symbols --
        and gated by a false-alarm probability, NOT searched by minimising the
        error count. That distinction is the whole point: a min-over-(lag,
        rotation) search is an optimisation over the answer, and it both
        false-passes on a lucky alignment and false-floors when the true lag
        falls outside the span. A marker too short to identify an alignment
        returns ok=False rather than a plausible wrong lag. Repeats are
        combined non-coherently, which raises the processing gain and exposes
        cycle slips.

        Correlates the known marker `truth[t0 .. t0 + n_marker)` against rx
        over a span of lags, gates the peak with a false-alarm probability, and
        stores the winning lag, absolute carrier phase and marker geometry on
        the meter so score() later uses exactly this detection — never a lag
        searched to minimise the error count. The peak's phase is the ABSOLUTE
        constellation rotation, so no M-fold ambiguity is left to resolve; a
        marker too short to clear the gate reports failure rather than a
        plausible wrong lag. Read the outcome through align_ok, lag, phase and
        align_margin_db.

        Parameters
        ----------
        rx : npt.NDArray[np.complex64]
            Recovered symbols to align against the truth.
        t0 : int, default 0
            Truth index of the marker's first occurrence.
        n_marker : int, default 0
            Marker length in symbols; 0 selects DP_BER_SYNC_SYMS.
        period : int, default 0
            Repeat period in symbols; 0 for a single occurrence.
        lag_span : int, default 0
            Search half-width in symbols; 0 selects DP_BER_LAG_SPAN.
        pfa : float, default 0.0
            Whole-search false-alarm probability; 0 selects 1e-6.

        Returns
        -------
        int
            1 when the detection passed its false-alarm gate, else 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(0)
        >>> truth = rng.integers(0, 4, size=600).astype(np.uint8)
        >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
        >>> rx = np.exp(1j * ang).astype(np.complex64)
        >>> met = BerMeter(m=4)
        >>> met.set_truth(truth)
        >>> met.align(rx, n_marker=64)     # correlate a 64-symbol marker
        1
        >>> met.lag, met.align_ok          # detected, so score() is valid
        (0, 1)

        """

    def score(
        self,
        rx: npt.NDArray[np.complex64],
        lo: int = 0,
        hi: int = ...,
    ) -> int:
        """Score rx[lo:hi] against the truth and accumulate; returns the
        symbols scored. With no hi, to the end of rx. Uses the supplied
        alignment VERBATIM -- no lag search, no rotation search, no
        minimisation of any kind over the answer. Uses the alignment align()
        last detected, together with the marker geometry that found it, so a
        measurement cannot be handed an alignment belonging to a different
        burst. Symbols covered by a marker occurrence are excluded, as are any
        whose truth index falls outside the installed sequence; both land in
        `skipped`. Before any align(), after one that failed, or with another
        truth than the one it was aligned to, it scores nothing, leaves the
        counters alone and returns 0, rather than scoring at lag 0 and phase 0.

        Demodulates each symbol in the window under the alignment the last
        align() detected — its lag and absolute phase — and tallies symbol and
        Gray-coded bit errors against the installed truth. The alignment is
        used VERBATIM: no lag search, no rotation search, no minimisation of
        any kind over the answer. Symbols covered by a marker occurrence are
        excluded, as are any whose truth index falls outside the installed
        sequence; both land in skipped. The EVM and the blind Es/N0 are read
        over the part of the window that the sequence covers, so what a
        receiver puts out before the first known symbol or after the last one
        does not count against it.

        Parameters
        ----------
        rx : npt.NDArray[np.complex64]
            Recovered symbols to score.
        lo : int, default 0
            First symbol index to score (inclusive).
        hi : int, default SIZE_MAX
            One past the last symbol index to score. Any value past the end
            means the end, which is what Python passes when it is left out; `hi
            = 0` is an empty window.

        Returns
        -------
        int
            Symbols actually scored (window length minus skipped symbols).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(1)
        >>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
        >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
        >>> rx = np.exp(1j * ang).astype(np.complex64)
        >>> met = BerMeter(m=4)
        >>> met.set_truth(truth)
        >>> met.align(rx, n_marker=64)
        1
        >>> met.score(rx)   # the 64 marker symbols are excluded
        736
        >>> met.errors, met.skipped
        (0, 64)

        """

    def ser(self) -> RateInterval:
        """Symbol error rate with its EXACT confidence interval, as a
        RateInterval. Assert on `lo`, never on `p_hat`: comparing the lower
        limit against a spec is the form that cannot flake on counting noise.
        The interval is the Gamma/chi-square one for inverse binomial sampling
        -- no normal approximation anywhere, so it stays honest at the small
        error counts where a Wald interval is worst -- and its quantiles come
        from doppler's own detection primitives rather than a second copy of an
        incomplete-gamma kernel.

        Divides the accumulated symbol-error count by the symbols scored and
        wraps it in the exact Gamma/chi-square interval for inverse binomial
        sampling — no normal approximation anywhere. Assert on lo, never on
        p_hat: comparing the lower limit against a spec is the form that cannot
        flake on counting noise.

        Returns
        -------
        RateInterval
            A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,
            symbols)` — the symbol error rate with its exact two-sided limits.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(1)
        >>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
        >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
        >>> rx = np.exp(1j * ang).astype(np.complex64)
        >>> rx[200:260:5] *= -1            # corrupt 12 symbols (pi rotation)
        >>> met = BerMeter(m=4)
        >>> met.set_truth(truth)
        >>> met.align(rx, n_marker=64)
        1
        >>> _ = met.score(rx)
        >>> r = met.ser()
        >>> r.errors, r.symbols
        (12, 736)
        >>> round(r.lo, 4)                 # assert on lo, never on p_hat
        0.0067

        """

    def ber(self) -> RateInterval:
        """Gray-coded bit error rate with its EXACT confidence interval, as a
        RateInterval. Same statistics as ser(), counted over bits.

        The same exact statistics as ser(), counted over Gray-coded bits rather
        than symbols, so a QPSK/8PSK symbol error contributes as many bit
        errors as its Gray labels differ by. Assert on lo, never on p_hat.

        Returns
        -------
        RateInterval
            A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,
            symbols)` — the bit error rate with its exact two-sided limits
            (`errors` and `symbols` are bit counts here).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(1)
        >>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
        >>> ang = 2 * np.pi * truth / 4 + np.pi / 4
        >>> rx = np.exp(1j * ang).astype(np.complex64)
        >>> rx[200:260:5] *= -1            # corrupt 12 symbols
        >>> met = BerMeter(m=4)
        >>> met.set_truth(truth)
        >>> met.align(rx, n_marker=64)
        1
        >>> _ = met.score(rx)
        >>> r = met.ber()                  # as ser(), but over bits
        >>> r.errors, r.symbols
        (24, 1472)
        >>> round(r.lo, 4)
        0.009

        """

    def measure(
        self,
        rx: npt.NDArray[np.complex64],
        esn0_db: float = ...,
        start: int = 0,
        n_marker: int = 0,
        lag_span: int = 0,
        pfa: float = 0.0,
    ) -> BerReport:
        """Measure one burst: place a marker, align, score, and report.

        The shortest call is `measure(rx)`: the received symbols, and the known
        ones installed by set_truth(). It accumulates, so call it once a burst
        and read the last report.

        The alignment is detected on a marker, a stretch of the truth that is
        then left out of the score, or the burst is refused. It is never scored
        at a guessed lag. A refused burst is counted in `refused`, its symbols
        are in no rate, and the verdict stays "refused" until reset().

        **A receiver's pull-in is scored unless you leave it out.** The symbols
        before its loops settle are worse than the rest, and the call cannot
        tell them from a bad receiver's. Pass as start the later of
        dp_ber_lock_window()'s `at`, where the receiver publishes lock flags,
        and dp_ber_settle_syms() of its loop bandwidths.

        The marker lies a lag span past start and the score begins after it, at
        symbol 456 with the defaults and no lag. A burst that ends sooner is
        refused as "too_short", and `least` is the length it needed.

        Parameters
        ----------
        rx : npt.NDArray[np.complex64]
            Recovered symbols.
        esn0_db : float, default DP_BER_ESN0_NONE
            Matched-filter Es/N0, dB, where it is known: the report then has
            the theory and the loss, and the verdict uses them. Left out (NaN),
            they are NaN.
        start : int, default 0
            First symbol that may be scored.
        n_marker : int, default 0
            Marker length; 0 selects 256.
        lag_span : int, default 0
            Lags searched either side; 0 selects 200.
        pfa : float, default 0.0
            Chance that unrelated symbols align, over the whole search; 0
            selects 1e-6.

        Returns
        -------
        BerReport
            The report on everything accumulated so far.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(0)
        >>> truth = rng.integers(0, 2, size=20000).astype(np.uint8)
        >>> noise = rng.normal(size=(2, truth.size)) * 10 ** (-4 / 20) / 2**0.5
        >>> rx = (1.0 - 2.0 * truth + noise[0] + 1j * noise[1]).astype(
        ...     np.complex64)
        >>> met = BerMeter(m=2)
        >>> met.set_truth(truth)
        >>> rep = met.measure(rx)                 # an ideal receiver at 4 dB
        >>> rep.ok, met.verdict, met.lag
        (1, 'ok', 0)
        >>> rep.ser_lo < 0.0125 < rep.ser_hi      # theory at 4 dB
        True
        >>> met.reset()
        >>> rep = met.measure(rx, esn0_db=4.0)
        >>> rep.loss_lo < 0.0 < rep.loss_hi
        True

        """

    def report(self, esn0_db: float = ...) -> BerReport:
        """The report on what has been accumulated, by measure() or score().

        The verdict is the first of these that holds:

        - `refused`: measure() refused a burst;
        - `no_symbols`: nothing was scored;
        - `evm_too_good`: the EVM is 2 dB or more under what an ideal stream
          reads at esn0_db (dp_ber_evm_ideal_db()), so esn0_db is wrong;
        - `beats_theory`: so few errors that a receiver on the coherent bound
          at esn0_db makes them less than once in a million reports
          (DP_BER_SYNC_PFA). The rate has to be 71 % under the theory with 10
          errors counted, 36 % with 100 and 14 % with 1,000. Errors that come
          in pairs, as from differential decoding, vary more: up to once in
          about 1,000 reports;
        - `snr_off`: the symbols' own Es/N0 (dp_snr_m2m4_db()) is over 3 dB
          from esn0_db: it is wrong, or the receiver loses that much;
        - `scattered`: the EVM is over 2 dB worse than an ideal stream's at the
          symbols' own Es/N0, so the symbols are not where the noise alone
          would put them: a carrier not recovered, for one. Over 30 dB it is
          judged as at 30;
        - `few_errors`: fewer than `target_errors`;
        - `ok`.

        Without esn0_db the three that use it are skipped.

        **`ok` is not proof of a steady constellation at low Es/N0.** Where the
        noise is as wide as a decision sector, a spinning one looks the same as
        a still one: up to about 0 dB at BPSK, 7 at QPSK and 12 at 8PSK. Look
        at the error rate there: a spinning stream's is near chance, `(m - 1) /
        m`, however good the verdict.

        The limits are for 544 scored symbols or more, a 1,000-symbol burst. On
        fewer, the readings scatter more and an ideal stream may be called
        wrong; the ber_meter report says how often. None of the checks sees a
        window that is still settling: that is `start`'s to exclude.

        Parameters
        ----------
        esn0_db : float, default DP_BER_ESN0_NONE
            As in dp_ber_meter_measure().

        Returns
        -------
        BerReport
            The report.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> sent = np.random.default_rng(0).integers(0, 2, 2000, dtype=np.uint8)
        >>> met = BerMeter(m=2)
        >>> met.set_truth(sent)
        >>> _ = met.measure((1.0 - 2.0 * sent).astype(np.complex64))
        >>> rep = met.report()                # the same again, no new burst
        >>> rep.errors, rep.symbols, met.verdict
        (0, 1544, 'few_errors')

        """

    def marker_place(
        self,
        rx: npt.NDArray[np.complex64],
        t0: int = 0,
        n_marker: int = 0,
        lag_span: int = 0,
        pfa: float = 0.0,
    ) -> int:
        """The first stretch of the truth, from t0 on, that can fix an
        alignment: where to put align()'s marker.

        Data that repeats, such as an idle pattern or a preamble of ones, looks
        the same at many lags, so a marker on it is refused at any Es/N0. This
        steps over such stretches. dp_ber_marker_place() on the installed
        truth.

        Parameters
        ----------
        rx : npt.NDArray[np.complex64]
            The burst to be aligned; its own noise is what the marker has to
            stand out of.
        t0 : int, default 0
            The preferred start.
        n_marker : int, default 0
            Marker length; 0 selects 256.
        lag_span : int, default 0
            Lags searched either side; 0 selects 200.
        pfa : float, default 0.0
            False-alarm probability of the search; 0 selects 1e-6.

        Returns
        -------
        int
            The marker start to hand to align() as `t0`, or -1 when no stretch
            from there on can fix an alignment.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(0)
        >>> truth = rng.integers(0, 2, size=4000).astype(np.uint8)
        >>> truth[:1000] = 1                    # an idle pattern first
        >>> rx = (1.0 - 2.0 * truth).astype(np.complex64)
        >>> met = BerMeter(m=2)
        >>> met.set_truth(truth)
        >>> met.align(rx), met.align_refusal    # on the idle pattern
        (0, 'not_detected')
        >>> met.align(rx, t0=met.marker_place(rx)), met.align_refusal
        (1, 'none')

        """

    def interval(self, errors: int, symbols: int) -> RateInterval:
        """The exact confidence interval for error/trial counts gathered
        elsewhere, at this meter's confidence level. Same statistics as ser():
        the Gamma/chi-square interval for inverse binomial sampling, with
        quantiles from doppler's own inverse regularized incomplete gamma
        rather than a normal approximation, so it stays honest at the small
        error counts where a Wald interval is worst. Assert on `lo`, never on
        `p_hat`.

        The pure-function face of the meter's statistics, at this meter's own
        confidence level: hand it any error and trial counts and it returns the
        same exact Gamma/chi-square interval ser() would, with quantiles from
        doppler's own inverse regularized incomplete gamma rather than a normal
        approximation, so it stays honest at the small error counts where a
        Wald interval is worst. Assert on lo, never on p_hat.

        Parameters
        ----------
        errors : int
            Errors counted, `r`.
        symbols : int
            Trials counted, `N` (symbols, or bits for a BER).

        Returns
        -------
        RateInterval
            A RateInterval record — `(p_hat, lo, hi, rel, conf, errors,
            symbols)` — the unbiased rate with its exact two-sided limits.

        Examples
        --------
        >>> from doppler.ber import BerMeter
        >>> met = BerMeter(m=4, conf=0.99)
        >>> ci = met.interval(errors=8, symbols=20000)   # external counts
        >>> round(ci.p_hat, 6), round(ci.lo, 6), round(ci.hi, 6)
        (0.00035, 0.000129, 0.000857)

        """

    def loss(self, esn0_db: float) -> BerLoss:
        """Implementation loss against the coherent bound, with its interval.

        dp_ber_loss_db() of ser(): the rate and both of its limits, each read
        through the theory curve. The interval is at the meter's own
        confidence. With no errors counted there is no loss to state, but `hi`
        still holds: the most the receiver can be losing.

        Parameters
        ----------
        esn0_db : float
            Matched-filter Es/N0 of the measurement, dB.

        Returns
        -------
        BerLoss
            The loss in dB. A field is NAN where its rate is off the curve, as
            dp_ber_esn0_db_for_ser() is.

        Examples
        --------
        >>> import math
        >>> import numpy as np
        >>> from doppler.ber import BerMeter
        >>> rng = np.random.default_rng(0)
        >>> truth = rng.integers(0, 4, size=600).astype(np.uint8)
        >>> rx = np.exp(1j * (np.pi / 2 * truth + np.pi / 4))
        >>> met = BerMeter(m=4)
        >>> met.set_truth(truth)
        >>> met.align(rx.astype(np.complex64), n_marker=64)
        1
        >>> met.score(rx.astype(np.complex64))
        536
        >>> loss = met.loss(esn0_db=12.0)       # no errors in 536 symbols
        >>> math.isnan(loss.loss_db), round(loss.hi, 2)
        (True, 3.61)

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the BerMeter has already been destroyed.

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

        Raises ``RuntimeError`` if the BerMeter has already been destroyed.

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
        ``RuntimeError`` if the BerMeter has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def errors(self) -> int:
        """Symbol errors counted so far."""

    @property
    def symbols(self) -> int:
        """Symbols scored so far."""

    @property
    def bit_errors(self) -> int:
        """Gray-coded bit errors counted so far."""

    @property
    def bits(self) -> int:
        """Bits scored so far."""

    @property
    def skipped(self) -> int:
        """Symbols skipped: covered by a marker occurrence, or with a truth
        index outside the installed sequence. Marker symbols are excluded on
        purpose -- they are known, so scoring them would flatter the rate with
        symbols that had no chance of being wrong.
        """

    @property
    def m(self) -> int:
        """Constellation order."""

    @property
    def target_errors(self) -> int:
        """The inverse-binomial stop condition."""

    @property
    def conf(self) -> float:
        """Two-sided confidence level used by ser() and ber()."""

    @property
    def enough(self) -> int:
        """True once target_errors have been counted. THE stop condition for a
        measurement loop: fix the ERROR count and let the symbol count fall out
        (inverse binomial sampling), so the relative standard error is
        1/sqrt(r) -- a function of the error count alone. Stopping on a fixed
        symbol count instead makes the precision depend on the very rate being
        measured: 20000 symbols at SER 1e-3 gives ~20 errors and ~22% relative
        error, which reads as real seed-to-seed variation in the receiver and
        is not.
        """

    @property
    def lag(self) -> int:
        """Alignment from the last align(): rx[i] carries truth[i + lag]."""

    @property
    def phase(self) -> float:
        """Absolute residual constellation rotation from the last align(),
        radians. The marker resolves this outright, so there is no M-fold
        ambiguity left to search over.
        """

    @property
    def align_stat(self) -> float:
        """Detection statistic at the correlation peak, in threshold units."""

    @property
    def align_margin_db(self) -> float:
        """20*log10(stat/threshold) -- headroom over the false-alarm gate.
        Negative means the alignment was NOT detected.
        """

    @property
    def align_runner_db(self) -> float:
        """Peak over the best runner-up lag, dB. Under ~3 dB the peak is
        ambiguous and the alignment is rejected.
        """

    @property
    def align_occurrences(self) -> int:
        """Marker occurrences combined non-coherently."""

    @property
    def align_slips(self) -> int:
        """Occurrences whose phase disagreed with the peak by more than half a
        decision sector -- cycle slips.
        """

    @property
    def align_saturated(self) -> int:
        """True when the peak sat on an edge of the lag search: lag_span is too
        small and the result is not trustworthy.
        """

    @property
    def align_ok(self) -> int:
        """True when the last align() was detected, unambiguous and
        unsaturated. score() is meaningless unless this is True.
        """

    @property
    def verdict(self) -> Literal["unmeasured", "ok", "refused", "no_symbols", "evm_too_good", "beats_theory", "snr_off", "scattered", "few_errors"]:
        """The first reason not to believe the last report, or "ok": "refused",
        "no_symbols", "evm_too_good", "beats_theory", "snr_off", "scattered" or
        "few_errors", each explained by report(). "unmeasured" before any.
        """

    @property
    def align_refusal(self) -> Literal["untried", "none", "too_short", "not_detected", "at_edge", "ambiguous", "no_marker", "wrong_truth"]:
        """Why the last align() was refused, by name: "none" when it was not,
        "too_short" (a longer record or marker, or a wider lag_span),
        "not_detected" (a longer marker, or more Es/N0), "at_edge" (a wider
        lag_span), "ambiguous" (the marker repeats itself: marker_place() finds
        a better one), "no_marker" (from measure(): no stretch of the truth can
        fix a place), "wrong_truth" (none is installed, or not the one the
        alignment came from: score() counts nothing until set_truth() installs
        it, or align() runs again), or "untried" before any.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "BerMeter":
        """Enter a context manager, returning this object.

        Lets a BerMeter be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        BerMeter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the BerMeter.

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
class FrameMeter:
    """Create an accumulator.

    Parameters
    ----------
    target_errors : int, default 200
        frame errors to accumulate before `enough`; 0 is taken as
        DP_BER_TARGET_ERRORS.
    conf : float, default 0.99
        confidence level in (0, 1); 0 is taken as DP_BER_CONF.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``conf must lie in (0,
        1)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.ber import FrameMeter
    >>> obj = FrameMeter()

    """

    def __init__(
        self,
        target_errors: int = 200,
        conf: float = 0.99,
    ) -> None: ...
    def reset(self) -> None:
        """Clear every counter; the configuration is untouched.

        The target and the confidence level are what the caller asked for, so
        resetting the accumulation must not silently re-negotiate them. Use it
        between records, or to discard a run that turned out to be measuring
        the wrong thing.

        Examples
        --------
        >>> from doppler.ber import FrameMeter
        >>> met = FrameMeter(target_errors=10)
        >>> met.add(1, 0)
        >>> met.frames, met.errors
        (1, 1)
        >>> met.reset()
        >>> met.frames, met.errors
        (0, 0)

        """

    def add(self, sync_ok: int, crc: int) -> None:
        """Record one frame's outcome. `sync_ok` is the DETECTOR's own decision
        (dp_ber_align_t.ok, or burst_demod's frame offset validity) -- never a
        threshold applied afterwards to a statistic. `crc` is
        dp_wfm_frame_desc_crc_ok()'s return passed straight through: 1 pass, 0
        fail, -1 the frame carries no CRC. A frame is an error when its sync
        was not detected, or when it was and the CRC failed; with no CRC
        carried, a detected frame counts as delivered, because counting it as
        an error would measure the frame format rather than the receiver.

        Parameters
        ----------
        sync_ok : int
            non-zero when the frame's sync word was detected. Pass the
            detector's own decision — `dp_ber_align_t::ok`, or `burst_demod`'s
            frame_offset validity — never a threshold applied afterwards to a
            statistic.
        crc : int
            `dp_wfm_frame_desc_crc_ok()`'s return, passed straight through: 1
            pass, 0 fail, -1 the frame carries no CRC. From a
            dp_wfm_frame_check_t: `passed` when `units` is not 0, else -1. A
            frame counts as an error when its sync was not detected, or when it
            was and the CRC failed. With `crc = -1` a detected frame counts as
            delivered, because nothing about it can be checked.

        Examples
        --------
        >>> from doppler.ber import FrameMeter
        >>> met = FrameMeter(target_errors=10)
        >>> met.add(1, 1)    # found, and it checked
        >>> met.add(1, 0)    # found, and the CRC failed
        >>> met.add(0, 0)    # never found: still a frame you did not deliver
        >>> met.add(1, -1)   # found, no CRC: delivered but not CHECKED
        >>> met.frames, met.sync_detected, met.crc_passed, met.errors
        (4, 3, 1, 2)

        """

    def fer(self) -> RateInterval:
        """Frame error rate with its exact interval, as a RateInterval. Assert
        on `lo`, never on `p_hat`: comparing the lower limit against a spec is
        the form that cannot flake on counting noise. A frame that was never
        detected counts as an error -- a frame you did not detect is a frame
        you did not deliver.

        `dp_ber_confidence(errors, frames, conf)` — the same interval
        `ber_meter` reports, which is generic over trials and therefore applies
        to frames unchanged. Assert on `lo`, never on `p_hat`.

        Returns
        -------
        RateInterval
            the rate with its exact interval.

        Examples
        --------
        >>> from doppler.ber import FrameMeter
        >>> met = FrameMeter(target_errors=4)
        >>> for i in range(20):
        ...     met.add(1, 0 if i % 5 == 0 else 1)
        >>> met.enough
        1
        >>> fer = met.fer()
        >>> round(fer.p_hat, 3), fer.lo < fer.p_hat < fer.hi
        (0.158, True)

        """

    def sync_miss(self) -> RateInterval:
        """Sync MISS rate with its exact interval, as a RateInterval. Reported
        as a miss rather than a detection rate so it is an ERROR rate like
        every other number in this module and the same interval applies
        unchanged. This is what turns 'is this sync word long enough at this
        Es/N0' into a measurement rather than a judgement.

        Reported as a miss rate rather than a detection rate so it is an ERROR
        rate like every other number here, and so the same interval applies
        without reinterpretation. **This is what turns "is this sync word long
        enough at this Es/N0" into a measurement** — `dp_ber_align_detect()`
        already returns `margin_db` and `runner_db` per attempt, and
        accumulating the decisions is what answers the question with a number.

        Returns
        -------
        RateInterval
            the miss rate with its exact interval.

        Examples
        --------
        >>> from doppler.ber import FrameMeter
        >>> met = FrameMeter()
        >>> for i in range(50):
        ...     met.add(0 if i % 10 == 0 else 1, 1)
        >>> met.frames, met.sync_detected
        (50, 45)
        >>> miss = met.sync_miss()
        >>> round(miss.p_hat, 3), miss.hi > miss.p_hat
        (0.082, True)

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the FrameMeter has already been destroyed.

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

        Raises ``RuntimeError`` if the FrameMeter has already been destroyed.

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
        ``RuntimeError`` if the FrameMeter has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def frames(self) -> int:
        """Frames attempted."""

    @property
    def sync_detected(self) -> int:
        """Frames whose sync word was detected."""

    @property
    def crc_passed(self) -> int:
        """Frames whose CRC checked."""

    @property
    def errors(self) -> int:
        """Frames not delivered: no sync detected, or a failed CRC."""

    @property
    def enough(self) -> int:
        """True once `target_errors` frame errors have accumulated -- the
        stopping condition, so a caller loops records until the measurement has
        the precision it asked for rather than until a frame count someone
        guessed.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "FrameMeter":
        """Enter a context manager, returning this object.

        Lets a FrameMeter be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        FrameMeter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the FrameMeter.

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

def ber_theory_ser(m: int, esn0: float) -> float:
    """Coherent M-PSK symbol error rate at matched-filter Es/N0 (LINEAR, not
    dB). BPSK Q(sqrt(2 Es/N0)); QPSK 2Q(sqrt(Es/N0)); 8PSK 2Q(sqrt(2 Es/N0)
    sin(pi/8)). This is a COHERENT bound: a differentially-decoded rate is ~2x
    it, so pairing a differential measurement with this curve invents a factor
    of two of implementation loss. An M outside {2, 4, 8} returns NaN: there is
    no closed form for it here, and another M's rate would be a fabricated
    answer.

    `BPSK: Q(sqrt(2 Es/N0))`, `QPSK: 2 Q(sqrt(Es/N0))`, `8PSK: 2 Q(sqrt(2
    Es/N0) sin(pi/8))` — the nearest-neighbour union bound, tight to well
    under a percent at any Es/N0 worth testing at.

    **This is a COHERENT bound.** A differentially-decoded rate is ~2x it,
    because a differential decision fails when either of its two symbols is
    wrong (measured 1.88-2.11 across M and both receiver paths). Pairing a
    differential measurement with this curve invents a factor of two of
    "implementation loss".

    Parameters
    ----------
    m : int
        Constellation order: 2, 4 or 8.
    esn0 : float
        Matched-filter Es/N0 as a LINEAR ratio (not dB). At or below 0 the
        chance rate is returned: 0.5 for BPSK, `1 - 1/M` otherwise.

    Returns
    -------
    float
        The rate, or NAN for an M outside {2, 4, 8}: there is no closed
        form for it here, and another M's rate would be a fabricated
        answer.
    """

def ber_theory_ber(m: int, esn0: float) -> float:
    """Coherent GRAY-coded M-PSK bit error rate at Es/N0 (LINEAR). BPSK and
    Gray QPSK are exactly Q(sqrt(2 Eb/N0)); 8PSK uses SER/log2(M). An M outside
    {2, 4, 8} returns NaN.

    Parameters
    ----------
    m : int
        Constellation order: 2, 4 or 8.
    esn0 : float
        Es/N0 as a LINEAR ratio (not dB), >= 0. A value <= 0 (no signal)
        gives the chance rate 0.5, as dp_ber_theory_ser() gives its own
        chance rate there; a negative ratio no longer reaches `sqrt` and
        returns NaN. 0.5 is a chosen value, not the formulas' limit: BPSK
        and QPSK reach it as esn0 -> 0+, but 8PSK's `SER/log2 M` reaches
        1/3, so its curve steps from 0.5 to 1/3 just above 0.

    Returns
    -------
    float
        The bit error rate, or NAN for an unsupported M.
    """

def ber_esn0_db_for_ser(m: int, ser: float) -> float:
    """Es/N0 (dB) at which the coherent bound equals `ser`. How an
    implementation loss is quoted honestly: convert the MEASURED rate to the
    Es/N0 theory would need to produce it, and subtract. A loss in dB is
    comparable across M and across operating points; a ratio of rates is not.
    Returns NAN when no Es/N0 from -10 to 40 dB produces the rate: ser <= 0,
    ser above the bound at -10 dB, or ser below the bound at 40 dB. Those are
    NOT clamped to -10 or 40 dB, so test with isnan() and write gates as !(loss
    <= limit), since a loss > limit comparison is false for NaN. An M outside
    {2, 4, 8} also returns NaN.

    How an implementation loss is quoted honestly: convert the MEASURED
    rate to the Es/N0 theory would need to produce it, and subtract. A loss
    in dB is comparable across M and across operating points; a ratio of
    rates is not.

    Bisects dp_ber_theory_ser(), which is monotone decreasing, over -10 to
    40 dB. The endpoints are in-bracket: a rate equal to the bound at
    either end returns that end.

    Parameters
    ----------
    m : int
        Constellation order: 2, 4 or 8.
    ser : float
        Measured symbol error rate, in (0, 1).

    Returns
    -------
    float
        The Es/N0 in dB, or NAN when no Es/N0 from -10 to 40 dB produces
        the rate: `ser <= 0` (a zero SER is a perfect link, which no finite
        Es/N0 yields), `ser` above the bound at -10 dB (a rate the link
        cannot reach even at -10 dB), and `ser` below the bound at 40 dB,
        and an M outside {2, 4, 8}. Those are NOT clamped to -10 or 40: a
        bracket value reads like a measurement, so an out-of-range rate
        would fabricate an answer. Test for it with isnan(), and write
        gates as `!(loss <= limit)`: a `loss > limit` comparison is false
        for NaN and passes silently. `dp_ber_esn0_db_for_ser (2, 0.0)` is
        NAN; `dp_ber_esn0_db_for_ser (2, 1e-3)` is 6.79 dB, the BPSK
        SER=1e-3 anchor.
    """

def ber_evm_scatter_floor_db(m: int) -> float:
    """EVM (dB) of an M-PSK constellation at a UNIFORMLY RANDOM rotation -- the
    FLOOR of a self-referenced EVM, i.e. what a completely destroyed
    constellation reads: -1.4 dB at BPSK, -7.0 at QPSK, -12.9 at 8PSK. ANY
    fixed EVM threshold must be stated against this, never against 0 dB:
    'scattered reads ~0 dB' is the BPSK limit only, and at 8PSK a stream with
    no carrier recovery reads the same -12.9 dB a healthy 13 dB link does, so a
    `< -12.0` assertion is satisfied by pure noise. The room between 'on the
    bound at the SER=1e-3 anchor' and 'completely broken' collapses as M grows
    (5.4 / 3.3 / 2.8 dB), so at high M the EVM cannot carry a verdict alone.
    Not to be confused with the NOISE floor -(Es/N0). M < 2 returns NaN.

    The FLOOR of a self-referenced EVM: what a completely destroyed
    constant-modulus constellation reads. Slicing a unit-modulus point at a
    uniformly random phase to its nearest of M neighbours leaves `E|e|^2 =
    2 - 2 sin(pi/M)/(pi/M)`: **-1.4 dB at BPSK, -7.0 at QPSK, -12.9 at
    8PSK**.

    **Any fixed EVM threshold must be stated against this, never against 0
    dB.** "Scattered reads ~0 dB" is the BPSK limit only. At 8PSK a stream
    with no carrier recovery at all reads -12.9 dB — which is also what a
    perfectly healthy 13 dB link reads — so a `< -12.0` assertion is
    satisfied by pure noise. That was live in this repo's own receiver
    tests until 2026-07-27. The room between "on the bound at the SER=1e-3
    anchor" and "completely broken" collapses as M grows: 5.4 dB at BPSK,
    3.3 at QPSK, 2.8 at 8PSK, so at high M the EVM cannot carry a verdict
    by itself.

    Parameters
    ----------
    m : int
        Constellation order; any M >= 2.

    Returns
    -------
    float
        The floor in dB, or NAN for M < 2, which is no constellation.
    """

def ber_evm_ideal_db(esn0_db: float) -> float:
    """What dp_ber_evm_db() reads on an ideal stream at esn0_db.

    The meter's NOISE floor, the counterpart of the scatter floor above: a
    perfectly synchronised stream at Es/N0 with no decision errors. The
    meter scales its window to unit TOTAL power, signal plus noise, so with
    `r = Es/N0` the error against the unit decision is `E|e|^2 = 2 - 2
    sqrt(r/(1+r))`, which is NOT `1/r`: at 20 dB it reads -20.03 dB, at 10
    dB -10.31 dB, at 5 dB -5.91 dB. A receiver's implementation loss is its
    EVM minus this, never its EVM plus Es/N0: against -Es/N0 an ideal
    receiver already reads 0.9 dB better at 5 dB, so that reference hides
    that much loss. Decision errors (below about 5 dB at BPSK) pull a real
    reading under this; it is the noise-only ideal, the same for every M.

    Parameters
    ----------
    esn0_db : float
        Es/N0, dB.

    Returns
    -------
    float
        The ideal reading in dB.

    Examples
    --------
    >>> from doppler.ber import ber_evm_ideal_db
    >>> [round(ber_evm_ideal_db(e), 2) for e in (20.0, 10.0, 5.0)]
    [-20.03, -10.31, -5.91]

    """

def ber_settle_syms(bn_timing: float, bn_carrier: float) -> int:
    """Symbols to discard before a steady-state measurement means anything:
    2*(5/bn_timing + 5/bn_carrier). Three factors, and skipping any produces a
    confident wrong number -- 5/Bn per loop is the standard second-order
    settling time (in SYMBOLS, since both bn are symbol-rate normalised); the
    two budgets ADD because the loops are cascaded (the carrier discriminator
    reads the on-time strobe, so it cannot converge until timing has); and the
    sum DOUBLES for joint tracking. This is a FLOOR, not the answer: take the
    max of it and every lock indicator the receiver publishes. Pass a loop's bn
    as 0 if it is not running.

    `2 * (5/bn_timing + 5/bn_carrier)`. Three factors, and skipping any of
    them produces a confident wrong number: 5/Bn per loop is the standard
    second-order settling time (in symbols, because both `bn` are
    normalised to the SYMBOL rate); the two budgets ADD because the loops
    are CASCADED (the carrier discriminator reads the on-time strobe, so it
    cannot converge until timing has); and the sum DOUBLES for joint
    tracking, where each loop sees the other's transient as a disturbance.

    This is a floor, not the answer — take the max of it and every lock
    indicator the receiver publishes, plus the handover instant again if
    one is enabled. Pass a loop's `bn` as 0 if it is not running.

    Parameters
    ----------
    bn_timing : float
        Timing-loop noise bandwidth, normalized to the symbol rate; <= 0
        drops that loop's term.
    bn_carrier : float
        Carrier-loop noise bandwidth, normalized to the symbol rate; <= 0
        drops that loop's term.

    Returns
    -------
    int
        The budget in symbols, truncated to an integer; 0 when neither loop
        runs.
    """

def ber_lock_symbol(
    flags: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    sustain: int = 200,
    min_frac: float = 0.9,
) -> int:
    """First symbol from which a verify-counted lock flag is SUSTAINED, or -1
    for 'never locked'. Sustained means `sustain` consecutive symbols high AND
    at least `min_frac` of everything after that point high too: the run
    rejects a single lucky decision, the fraction rejects a detector that
    declares early then flaps. Dating the lock by the FINAL contiguous run
    instead is right with no noise and badly wrong with it -- one late dip once
    moved a reported lock from 415 to 2286 and left no measurement window at
    all. The -1 is deliberate: it forces the caller to say 'never locked'
    rather than quietly measure a transient.

    "Sustained" is sustain consecutive symbols high AND at least min_frac
    of everything after that point high too. Both halves carry weight: the
    run rejects a single lucky decision, the fraction rejects a detector
    that declares early then flaps. Dating the lock by the FINAL contiguous
    run instead is right with no noise and badly wrong with it — one late
    dip once moved a reported lock from 415 to 2286 and left no measurement
    window.

    Parameters
    ----------
    flags : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
        Per-symbol lock flags, nonzero = locked; NULL gives -1.
    sustain : int, default 200
        Consecutive locked symbols required; 0 selects 200.
    min_frac : float, default 0.9
        Fraction of the remaining record that must be locked, in (0, 1]; a
        value <= 0 (or NaN) selects 0.9.

    Returns
    -------
    int
        The symbol index, or -1 for "never locked" — the honest answer,
        which forces the caller to say so rather than measure a transient.
        64-bit, so an index past 2^31 symbols is returned whole rather than
        truncated.
    """

def ber_evm_db(
    rx: npt.NDArray[np.complex64],
    lo: int = 0,
    hi: int = 0,
    m: int = 4,
) -> float:
    """Self-referenced EVM (dB) over an EXPLICIT window [lo, hi): each symbol
    against the stream's OWN hard decision, with the constellation rotation
    estimated from the data. References neither the transmitted symbols nor a
    lag, so it cannot be fooled by an alignment search. A locked matched-filter
    output reads near -(Es/N0) -- exactly ber_evm_ideal_db(esn0_db), the window
    being scaled to unit total power (an I/Q-plane quantity -- no factor of
    two; quoting one flatters the result by 3 dB). Read it against
    ber_evm_scatter_floor_db(m), NEVER against 0 dB. The window is explicit
    because BER and EVM must be measured on the SAME one: a convenience
    back-half default scores a different window than the error rate did, and
    the two eventually disagree in a way that reads as a receiver defect rather
    than the harness bug it is. Returns 0.0 for a window under 20 symbols. M <
    2 returns NaN.

    Scores each symbol against the stream's OWN hard decision, with the
    constellation rotation estimated from the data — so it references
    neither the transmitted symbols nor a lag, and cannot be fooled by an
    alignment search. At a matched-filter output the error vector IS the
    complex noise, so a locked stream reads near -(Es/N0) -- exactly, the
    window being scaled to unit total power, dp_ber_evm_ideal_db(). EVM is
    an I/Q-plane quantity: there is no factor of two — that belongs to an
    I-only measurement, and quoting it flatters the result by 3 dB.

    **Pass the real `m`**, and read the result against
    ber_evm_scatter_floor_db(m), never against 0 dB.

    The window is EXPLICIT because BER and EVM must be measured on the SAME
    one. A convenience "back half" default silently scores a different
    window than the error rate did, and the two eventually disagree in a
    way that reads as a receiver defect rather than the harness bug it is.

    Parameters
    ----------
    rx : npt.NDArray[np.complex64]
        Symbol-rate complex samples (matched-filter output). NULL gives
        0.0.
    lo : int, default 0
        First symbol of the window (inclusive).
    hi : int, default 0
        One past the last symbol; clamped to rx_len.
    m : int, default 4
        Constellation order the stream carries (2, 4, 8, ...).

    Returns
    -------
    float
        EVM in dB, 0.0 ("no lock") for a window under 20 symbols, or NAN
        for M < 2, which is no constellation.
    """

def ber_settle_from(
    budget: int,
    timing_lock: int = -1,
    carrier_lock: int = -1,
) -> int:
    """Where a steady-state measurement may start: max(budget, timing lock,
    carrier lock). The analytic budget and the receiver's own indicators are
    both fallible in the SAME direction, so whichever settles last decides.
    There was a fourth term until doppler#877: a receiver that handed the
    carrier from an NDA discriminator to a decision-directed one settled last
    of all, contributing its instant PLUS the budget again (measured on 8PSK:
    handover at symbol 2525 against a 2000-symbol budget, and 5.95x the
    coherent bound if the window started at 2000 rather than 4525). No receiver
    in this library hands over any more, so the term went with the handover
    rather than remaining as an argument that could only be passed -1. Pass -1
    for an indicator the receiver does not publish, which is what
    ber_lock_symbol() returns for 'never locked'. A -1 timing or carrier lock
    means there is NO valid steady-state window -- check that yourself before
    trusting the return.

    The POLICY for where a steady-state window may start, in one place:
    `max(budget, timing lock, carrier lock)`. The analytic budget and the
    receiver's own indicators are both fallible in the SAME direction, so
    whichever settles last decides.

    There was a fourth term until doppler#877. A receiver that handed the
    carrier from an NDA discriminator to a decision-directed one settled
    last of all — the handover fired after every lock indicator and the new
    loop then had its own transient, so it contributed `its instant + the
    budget again` (measured on 8PSK at its SER=1e-3 anchor: handover at
    symbol 2525 against a 2000-symbol budget, and 5.95x the coherent bound
    if the window started at 2000 rather than 4525). No receiver in this
    library hands over any more, so the term went with the handover rather
    than remaining as an argument that could only be passed -1.

    Pass -1 for any indicator the receiver does not publish (which is what
    dp_ber_lock_symbol() returns for "never locked"). **A -1 timing or
    carrier lock means there is NO valid steady-state window** — check that
    yourself before trusting the return.

    Parameters
    ----------
    budget : int
        dp_ber_settle_syms() of the loops in use.
    timing_lock : int, default -1
        dp_ber_lock_symbol() of the timing flag, or -1.
    carrier_lock : int, default -1
        dp_ber_lock_symbol() of the carrier flag, or -1.

    Returns
    -------
    int
        First symbol of the measurement window.
    """

def ber_qfunc(x: float) -> float:
    """Gaussian tail `Q(x) = P(N(0,1) > x)`.

    Parameters
    ----------
    x : float
        Threshold in standard deviations; any real value.

    Returns
    -------
    float
        `0.5 * erfc(x / sqrt(2))`, between 0 and 1.

    Examples
    --------
    >>> from doppler.ber import ber_qfunc
    >>> ber_qfunc(0.0), round(ber_qfunc(1.959964), 4)
    (0.5, 0.025)

    """

def ber_loss_db(m: int, esn0_db: float, ser: float) -> float:
    """Implementation loss: the dB a receiver gives away against theory.

    `esn0_db - dp_ber_esn0_db_for_ser(m, ser)`: how much less Es/N0 the
    coherent bound needs for the rate measured. Positive is a loss. A loss
    in dB is comparable across constellations and operating points; a ratio
    of rates is not. BerMeter.loss() gives the same with its interval.

    Parameters
    ----------
    m : int
        Constellation order: 2, 4 or 8.
    esn0_db : float
        Matched-filter Es/N0 of the measurement, dB.
    ser : float
        Measured SYMBOL error rate. For BPSK it is the bit error rate too.

    Returns
    -------
    float
        The loss in dB, or NAN wherever dp_ber_esn0_db_for_ser() is: a rate
        of 0 is not a loss of 0 dB, it is no measurement of one.

    Examples
    --------
    >>> from doppler.ber import ber_loss_db, ber_theory_ser
    >>> round(ber_loss_db(4, 10.0, ber_theory_ser(4, 10 ** 0.9)), 6)
    1.0
    >>> ber_loss_db(4, 10.0, 0.0)
    nan

    """

def ber_confidence(
    errors: int,
    symbols: int,
    conf: float = 0.99,
) -> RateInterval:
    """Confidence interval for a run stopped on an ERROR count.

    Both quantiles come from doppler's own inverse regularized incomplete
    gamma rather than a second copy of one: `det_threshold_noncoherent(q,
    r)` returns the `b` with `marcum_q(r, 0, b) = q`, and `marcum_q(r, 0,
    b) = Q(r, b^2/2)`, so `chi2_q(2r)/2 = 0.5 *
    det_threshold_noncoherent(1-q, r)^2`. At `r = 1` that reduces to the
    closed form and the interval is `[-ln(1-a/2)/N, -ln(a/2)/N]` — no
    normal approximation anywhere, so it stays honest at the small error
    counts where a Wald interval is worst. Verified bit-identical to
    SciPy's `chi2.ppf` at r = 1, 2, 20, 200 and 1000.

    With `r = 0` there is no point estimate, but the one-sided upper limit
    `-ln(alpha)/N` still holds and is returned — the honest way to report
    "no errors in N symbols".

    The Gamma law is exact as errors become rare. Where they are not, as in
    a handful of frames, the interval is wider than it need be, and its
    upper limit is held at 1, which no rate exceeds (doppler#4120). For a
    rate over a FIXED number of trials use dp_det_rate_interval() instead.

    Parameters
    ----------
    errors : int
        Errors counted, r.
    symbols : int
        Trials counted, N (symbols, or bits for a BER).
    conf : float, default 0.99
        Two-sided confidence level in (0, 1); anything else selects
        #DP_BER_CONF (0.99).

    Returns
    -------
    RateInterval
        The interval. `p_hat` is `(r-1)/(N-1)` for r >= 2 and the naive
        `r/N` at r = 1; at r = 0 it is 0 with `lo` 0 and `hi` the one-sided
        limit; with N = 0 it is NAN, `lo` 0, `hi` 1 and `rel` infinite.
        `rel` is `1/sqrt(r)` (infinite at r = 0). No limit is above 1.

    Examples
    --------
    >>> from doppler.ber import ber_confidence
    >>> r = ber_confidence(200, 100_000)
    >>> round(r.p_hat, 5), round(r.lo, 5), round(r.hi, 5)
    (0.00199, 0.00165, 0.00238)
    >>> ber_confidence(1, 3).hi
    1.0

    """

def ber_lock_window(
    flags: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    n_flags: int,
    limit: int = 0,
    sustain: int = 200,
    min_frac: float = 0.9,
) -> BerLockWindow:
    """When a link locked, and whether it stayed locked, in one call.

    dp_ber_lock_all() over a table of flags, then dp_ber_lock_transitions()
    of each flag from the window's start. Score from at; changes above 0
    means the lock did not hold through the record.

    Parameters
    ----------
    flags : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
        The flags one after another, flags_len / n_flags entries each,
        nonzero = up. In Python, a 2-D array with one row a flag, and its
        row count as n_flags.
    n_flags : int
        How many flags; 0 selects 1.
    limit : int, default 0
        The last index the window may open at; 0 selects the whole record.
    sustain : int, default 200
        Indices up in a row that open a sustained run; 0 selects 200, as
        dp_ber_lock_symbol().
    min_frac : float, default 0.9
        Fraction of the rest that must stay up; <= 0 selects 0.9, as
        dp_ber_lock_symbol().

    Returns
    -------
    BerLockWindow
        The window. When the link did not lock, at is -1, which is the
        first flag that never sustained or was late, and there are no
        changes to count. A length that is not a whole number of flags is
        refused the same way.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.ber import ber_lock_window
    >>> flags = np.zeros((2, 1000), np.uint8)
    >>> flags[0, 100:] = 1                  # timing, up from 100
    >>> flags[1, 300:] = 1                  # carrier, up from 300
    >>> flags[1, 600:610] = 0               # and lost for ten symbols
    >>> w = ber_lock_window(flags, n_flags=2)
    >>> w.at, w.which, w.changes, w.first_change
    (300, 1, 2, 600)
    >>> ber_lock_window(flags, n_flags=2, limit=250).at
    -1

    """

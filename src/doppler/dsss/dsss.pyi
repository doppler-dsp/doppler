# dsss/dsss.pyi — type stubs for the dsss C extension.
from typing import Any, Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

from doppler.ber import RateInterval as RateInterval

@final
class ReceiverStatus(tuple[int, float, float, float, float, int, int, int, int, int, int, float, float, float, float, int, int, int, int, int]):
    """AsyncDsssReceiver's status record: state (0 searching, 1 refining, 2
    tracking, 4 lost), the live estimates, the five lock flags, the two clocks
    in input samples, and whether the symbols' sign is known.

    Attributes
    ----------
    state : int
        DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is.
    doppler_hz : float
        Where the emitter is NOW: the carrier loop's estimate, Hz (the seed while refining, 0 while searching, frozen where it was when lost). Only as good as `locked`: with the carrier unlocked, the loop free-runs and this wanders.
    chip_phase : float
        Code phase, chips, at the sample after the last one fed: the live Dll's, carried over the partial period the chain holds; while refining, the seed's advanced by the clock dilation since (what the hand-over starts from), so a refining receiver's signal can be excluded too.
    code_rate : float
        The Dll's code rate, chips per nominal chip (~1.0 at lock), without the carrier aid; a coasting Dll's is its held rate.
    cn0_dbhz_est : float
        C/N0 estimate, dB-Hz (the seed's).
    code_locked : int
        Presence flag: the Dll's lock detector.
    locked : int
        A guide to how reliable the delivered symbols are. It has latency: those after it rises are deemed reliable, some before it may be as well, and some just before it falls may not be. Tracking, with `code_locked`, `carrier_locked`, `demod_carrier_locked`, `symbol_locked` and `sync_locked` all up. It says so of a signal at or above `cn0_dbhz`; a weaker one can decode with this at 0. With a frame that opens with a gap, take the bits once `polarity_known` is up as well, or take frames(), which needs neither.
    symbol_locked : int
        The symbol detector alone, on `lock_metric`: what the release and the coast act on, with `code_locked`.
    carrier_locked : int
        The pre-despread carrier loop's lock detector (the NDA tracker), dp_carrier_nda_get_locked(). 0 in a coast, where it gets no new look.
    demod_carrier_locked : int
        The demodulator's carrier lock detector: the symbol lock by another name, its own carrier loop being off, dp_mpsk_receiver_get_locked(); 0 with no demodulator built.
    sync_locked : int
        The demodulator's timing (sync) lock detector, dp_mpsk_receiver_get_sync_locked(), once the loop's rate has settled too (dp_ratesync_settle_rule()). Only a symbol that differs from the one before shows the rate, so on a signal that repeats one symbol from the start this stays 0, and `locked` with it. 0 with no demodulator built. With `symbol_locked`, `code_locked`, `carrier_locked` and `demod_carrier_locked`, the five flags the error-rate window opens on, each read as up only while `state` is tracking: the flags of a receiver searching or refining are not its link's (dp_ber_lock_all(); async-dsss-receiver.md, "The error-rate window"). It is the slowest of the five: at the 415.1 point and 4 dB it comes up 408 ms after the hand-over (the median; the longest of 80 draws took 892 ms). When the signal goes it falls with the coast, about 45 ms on, though its detector alone would take about 260 ms: in a coast the loop runs on noise, and the rate has to settle again on the signal that returns. Read `locked` or `symbol_locked` for a loss: about 30 ms, at worst 47 and 59 ms of 160 measured.
    lock_metric : float
        cos(2*phi) over the symbols, drives `symbol_locked`.
    lock_threshold : float
        `symbol_locked` declares strictly above this.
    car_last_error : float
        Pre-despread loop's residual, rad (slope 1).
    mpsk_last_error : float
        Post-despread carrier residual, rad.
    state_samples : int
        Input samples since `state` was entered.
    both_down_samples : int
        Input samples both flags have been down without a break (the release clock); in lost it keeps counting -- samples since the flags dropped. With reacquire, the symbol lock flag's clock alone.
    refused_hits : int
        Hits refused as seeds by the seed domain (a Doppler at or past fs/2), and seeds the refine declined because neither estimator found a signal, since create or reset. The search went on over each one's tail.
    carrier_lock_n_noncoh : int
        The carrier lock's non-coherent count, the updates one decision sums (dp_async_dsss_receiver_get_carrier_lock_n_noncoh()): fixed at create.
    polarity_known : int
        The symbols' sign is known, so they are not inverted: dp_async_dsss_receiver_get_polarity_known(). `locked` does not wait for it. Always 0 with the reference off (dp_async_dsss_receiver_configure_reference()).
    """

    @property
    def state(self) -> int:
        """DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is."""

    @property
    def doppler_hz(self) -> float:
        """Where the emitter is NOW: the carrier loop's estimate, Hz (the seed
        while refining, 0 while searching, frozen where it was when lost). Only
        as good as `locked`: with the carrier unlocked, the loop free-runs and
        this wanders.
        """

    @property
    def chip_phase(self) -> float:
        """Code phase, chips, at the sample after the last one fed: the live
        Dll's, carried over the partial period the chain holds; while refining,
        the seed's advanced by the clock dilation since (what the hand-over
        starts from), so a refining receiver's signal can be excluded too.
        """

    @property
    def code_rate(self) -> float:
        """The Dll's code rate, chips per nominal chip (~1.0 at lock), without
        the carrier aid; a coasting Dll's is its held rate.
        """

    @property
    def cn0_dbhz_est(self) -> float:
        """C/N0 estimate, dB-Hz (the seed's)."""

    @property
    def code_locked(self) -> int:
        """Presence flag: the Dll's lock detector."""

    @property
    def locked(self) -> int:
        """A guide to how reliable the delivered symbols are. It has latency:
        those after it rises are deemed reliable, some before it may be as
        well, and some just before it falls may not be. Tracking, with
        `code_locked`, `carrier_locked`, `demod_carrier_locked`,
        `symbol_locked` and `sync_locked` all up. It says so of a signal at or
        above `cn0_dbhz`; a weaker one can decode with this at 0. With a frame
        that opens with a gap, take the bits once `polarity_known` is up as
        well, or take frames(), which needs neither.
        """

    @property
    def symbol_locked(self) -> int:
        """The symbol detector alone, on `lock_metric`: what the release and
        the coast act on, with `code_locked`.
        """

    @property
    def carrier_locked(self) -> int:
        """The pre-despread carrier loop's lock detector (the NDA tracker),
        dp_carrier_nda_get_locked(). 0 in a coast, where it gets no new
        look.
        """

    @property
    def demod_carrier_locked(self) -> int:
        """The demodulator's carrier lock detector: the symbol lock by another
        name, its own carrier loop being off, dp_mpsk_receiver_get_locked(); 0
        with no demodulator built.
        """

    @property
    def sync_locked(self) -> int:
        """The demodulator's timing (sync) lock detector,
        dp_mpsk_receiver_get_sync_locked(), once the loop's rate has settled
        too (dp_ratesync_settle_rule()). Only a symbol that differs from the
        one before shows the rate, so on a signal that repeats one symbol from
        the start this stays 0, and `locked` with it. 0 with no demodulator
        built. With `symbol_locked`, `code_locked`, `carrier_locked` and
        `demod_carrier_locked`, the five flags the error-rate window opens on,
        each read as up only while `state` is tracking: the flags of a receiver
        searching or refining are not its link's (dp_ber_lock_all();
        async-dsss-receiver.md, "The error-rate window"). It is the slowest of
        the five: at the 415.1 point and 4 dB it comes up 408 ms after the
        hand-over (the median; the longest of 80 draws took 892 ms). When the
        signal goes it falls with the coast, about 45 ms on, though its
        detector alone would take about 260 ms: in a coast the loop runs on
        noise, and the rate has to settle again on the signal that returns.
        Read `locked` or `symbol_locked` for a loss: about 30 ms, at worst 47
        and 59 ms of 160 measured.
        """

    @property
    def lock_metric(self) -> float:
        """cos(2*phi) over the symbols, drives `symbol_locked`."""

    @property
    def lock_threshold(self) -> float:
        """`symbol_locked` declares strictly above this."""

    @property
    def car_last_error(self) -> float:
        """Pre-despread loop's residual, rad (slope 1)."""

    @property
    def mpsk_last_error(self) -> float:
        """Post-despread carrier residual, rad."""

    @property
    def state_samples(self) -> int:
        """Input samples since `state` was entered."""

    @property
    def both_down_samples(self) -> int:
        """Input samples both flags have been down without a break (the release
        clock); in lost it keeps counting -- samples since the flags dropped.
        With reacquire, the symbol lock flag's clock alone.
        """

    @property
    def refused_hits(self) -> int:
        """Hits refused as seeds by the seed domain (a Doppler at or past
        fs/2), and seeds the refine declined because neither estimator found a
        signal, since create or reset. The search went on over each one's
        tail.
        """

    @property
    def carrier_lock_n_noncoh(self) -> int:
        """The carrier lock's non-coherent count, the updates one decision sums
        (dp_async_dsss_receiver_get_carrier_lock_n_noncoh()): fixed at
        create.
        """

    @property
    def polarity_known(self) -> int:
        """The symbols' sign is known, so they are not inverted:
        dp_async_dsss_receiver_get_polarity_known(). `locked` does not wait for
        it. Always 0 with the reference off
        (dp_async_dsss_receiver_configure_reference()).
        """

@final
class PoolReceiverStatus(tuple[int, float, float, float, float, int, int, int, int, int, int, float, float, float, float, int, int, int, int, int]):
    """One AsyncDsssPool receiver's status record, read after the controller's
    step: state (1 refining, 2 tracking, 3 idle, 4 lost; a pooled receiver
    never searches), the live estimates, the five lock flags, the two clocks in
    input samples, and whether the symbols' sign is known.

    Attributes
    ----------
    state : int
        DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is.
    doppler_hz : float
        Where the emitter is NOW: the carrier loop's estimate, Hz (the seed while refining, 0 while searching, frozen where it was when lost). Only as good as `locked`: with the carrier unlocked, the loop free-runs and this wanders.
    chip_phase : float
        Code phase, chips, at the sample after the last one fed: the live Dll's, carried over the partial period the chain holds; while refining, the seed's advanced by the clock dilation since (what the hand-over starts from), so a refining receiver's signal can be excluded too.
    code_rate : float
        The Dll's code rate, chips per nominal chip (~1.0 at lock), without the carrier aid; a coasting Dll's is its held rate.
    cn0_dbhz_est : float
        C/N0 estimate, dB-Hz (the seed's).
    code_locked : int
        Presence flag: the Dll's lock detector.
    locked : int
        A guide to how reliable the delivered symbols are. It has latency: those after it rises are deemed reliable, some before it may be as well, and some just before it falls may not be. Tracking, with `code_locked`, `carrier_locked`, `demod_carrier_locked`, `symbol_locked` and `sync_locked` all up. It says so of a signal at or above `cn0_dbhz`; a weaker one can decode with this at 0. With a frame that opens with a gap, take the bits once `polarity_known` is up as well, or take frames(), which needs neither.
    symbol_locked : int
        The symbol detector alone, on `lock_metric`: what the release and the coast act on, with `code_locked`.
    carrier_locked : int
        The pre-despread carrier loop's lock detector (the NDA tracker), dp_carrier_nda_get_locked(). 0 in a coast, where it gets no new look.
    demod_carrier_locked : int
        The demodulator's carrier lock detector: the symbol lock by another name, its own carrier loop being off, dp_mpsk_receiver_get_locked(); 0 with no demodulator built.
    sync_locked : int
        The demodulator's timing (sync) lock detector, dp_mpsk_receiver_get_sync_locked(), once the loop's rate has settled too (dp_ratesync_settle_rule()). Only a symbol that differs from the one before shows the rate, so on a signal that repeats one symbol from the start this stays 0, and `locked` with it. 0 with no demodulator built. With `symbol_locked`, `code_locked`, `carrier_locked` and `demod_carrier_locked`, the five flags the error-rate window opens on, each read as up only while `state` is tracking: the flags of a receiver searching or refining are not its link's (dp_ber_lock_all(); async-dsss-receiver.md, "The error-rate window"). It is the slowest of the five: at the 415.1 point and 4 dB it comes up 408 ms after the hand-over (the median; the longest of 80 draws took 892 ms). When the signal goes it falls with the coast, about 45 ms on, though its detector alone would take about 260 ms: in a coast the loop runs on noise, and the rate has to settle again on the signal that returns. Read `locked` or `symbol_locked` for a loss: about 30 ms, at worst 47 and 59 ms of 160 measured.
    lock_metric : float
        cos(2*phi) over the symbols, drives `symbol_locked`.
    lock_threshold : float
        `symbol_locked` declares strictly above this.
    car_last_error : float
        Pre-despread loop's residual, rad (slope 1).
    mpsk_last_error : float
        Post-despread carrier residual, rad.
    state_samples : int
        Input samples since `state` was entered.
    both_down_samples : int
        Input samples both flags have been down without a break (the release clock); in lost it keeps counting -- samples since the flags dropped. With reacquire, the symbol lock flag's clock alone.
    refused_hits : int
        Hits refused as seeds by the seed domain (a Doppler at or past fs/2), and seeds the refine declined because neither estimator found a signal, since create or reset. The search went on over each one's tail.
    carrier_lock_n_noncoh : int
        The carrier lock's non-coherent count, the updates one decision sums (dp_async_dsss_receiver_get_carrier_lock_n_noncoh()): fixed at create.
    polarity_known : int
        The symbols' sign is known, so they are not inverted: dp_async_dsss_receiver_get_polarity_known(). `locked` does not wait for it. Always 0 with the reference off (dp_async_dsss_receiver_configure_reference()).
    """

    @property
    def state(self) -> int:
        """DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is."""

    @property
    def doppler_hz(self) -> float:
        """Where the emitter is NOW: the carrier loop's estimate, Hz (the seed
        while refining, 0 while searching, frozen where it was when lost). Only
        as good as `locked`: with the carrier unlocked, the loop free-runs and
        this wanders.
        """

    @property
    def chip_phase(self) -> float:
        """Code phase, chips, at the sample after the last one fed: the live
        Dll's, carried over the partial period the chain holds; while refining,
        the seed's advanced by the clock dilation since (what the hand-over
        starts from), so a refining receiver's signal can be excluded too.
        """

    @property
    def code_rate(self) -> float:
        """The Dll's code rate, chips per nominal chip (~1.0 at lock), without
        the carrier aid; a coasting Dll's is its held rate.
        """

    @property
    def cn0_dbhz_est(self) -> float:
        """C/N0 estimate, dB-Hz (the seed's)."""

    @property
    def code_locked(self) -> int:
        """Presence flag: the Dll's lock detector."""

    @property
    def locked(self) -> int:
        """A guide to how reliable the delivered symbols are. It has latency:
        those after it rises are deemed reliable, some before it may be as
        well, and some just before it falls may not be. Tracking, with
        `code_locked`, `carrier_locked`, `demod_carrier_locked`,
        `symbol_locked` and `sync_locked` all up. It says so of a signal at or
        above `cn0_dbhz`; a weaker one can decode with this at 0. With a frame
        that opens with a gap, take the bits once `polarity_known` is up as
        well, or take frames(), which needs neither.
        """

    @property
    def symbol_locked(self) -> int:
        """The symbol detector alone, on `lock_metric`: what the release and
        the coast act on, with `code_locked`.
        """

    @property
    def carrier_locked(self) -> int:
        """The pre-despread carrier loop's lock detector (the NDA tracker),
        dp_carrier_nda_get_locked(). 0 in a coast, where it gets no new
        look.
        """

    @property
    def demod_carrier_locked(self) -> int:
        """The demodulator's carrier lock detector: the symbol lock by another
        name, its own carrier loop being off, dp_mpsk_receiver_get_locked(); 0
        with no demodulator built.
        """

    @property
    def sync_locked(self) -> int:
        """The demodulator's timing (sync) lock detector,
        dp_mpsk_receiver_get_sync_locked(), once the loop's rate has settled
        too (dp_ratesync_settle_rule()). Only a symbol that differs from the
        one before shows the rate, so on a signal that repeats one symbol from
        the start this stays 0, and `locked` with it. 0 with no demodulator
        built. With `symbol_locked`, `code_locked`, `carrier_locked` and
        `demod_carrier_locked`, the five flags the error-rate window opens on,
        each read as up only while `state` is tracking: the flags of a receiver
        searching or refining are not its link's (dp_ber_lock_all();
        async-dsss-receiver.md, "The error-rate window"). It is the slowest of
        the five: at the 415.1 point and 4 dB it comes up 408 ms after the
        hand-over (the median; the longest of 80 draws took 892 ms). When the
        signal goes it falls with the coast, about 45 ms on, though its
        detector alone would take about 260 ms: in a coast the loop runs on
        noise, and the rate has to settle again on the signal that returns.
        Read `locked` or `symbol_locked` for a loss: about 30 ms, at worst 47
        and 59 ms of 160 measured.
        """

    @property
    def lock_metric(self) -> float:
        """cos(2*phi) over the symbols, drives `symbol_locked`."""

    @property
    def lock_threshold(self) -> float:
        """`symbol_locked` declares strictly above this."""

    @property
    def car_last_error(self) -> float:
        """Pre-despread loop's residual, rad (slope 1)."""

    @property
    def mpsk_last_error(self) -> float:
        """Post-despread carrier residual, rad."""

    @property
    def state_samples(self) -> int:
        """Input samples since `state` was entered."""

    @property
    def both_down_samples(self) -> int:
        """Input samples both flags have been down without a break (the release
        clock); in lost it keeps counting -- samples since the flags dropped.
        With reacquire, the symbol lock flag's clock alone.
        """

    @property
    def refused_hits(self) -> int:
        """Hits refused as seeds by the seed domain (a Doppler at or past
        fs/2), and seeds the refine declined because neither estimator found a
        signal, since create or reset. The search went on over each one's
        tail.
        """

    @property
    def carrier_lock_n_noncoh(self) -> int:
        """The carrier lock's non-coherent count, the updates one decision sums
        (dp_async_dsss_receiver_get_carrier_lock_n_noncoh()): fixed at
        create.
        """

    @property
    def polarity_known(self) -> int:
        """The symbols' sign is known, so they are not inverted:
        dp_async_dsss_receiver_get_polarity_known(). `locked` does not wait for
        it. Always 0 with the reference off
        (dp_async_dsss_receiver_configure_reference()).
        """

ASYNC_DSSS_RX_STATE: dict[int, str]
"""Names of the async_dsss_rx_state values, keyed by code
(DP_ASYNC_DSSS_RX_SEARCHING .. DP_ASYNC_DSSS_RX_LOST).
"""

@final
class Despreader:
    """Create a continuous DSSS despreader (COPIES code).

    A complete tracking despreader for a continuous DSSS-BPSK stream: it
    composes a Costas carrier loop and an early/prompt/late DLL code loop over
    a single shared per-sample integrate-and-dump. Seed it from acquisition
    (the coarse carrier frequency and code phase) and the loops track the
    residual; steps() emits one prompt symbol per code period, and bits()
    bit-syncs those prompts into hard data bits (a data bit spans
    periods_per_bit code periods).

    Parameters
    ----------
    code : NDArray[np.uint8]
        Spreading code (0/1 chips), one period; copied.
    sps : int, default 4
        Samples per chip.
    init_norm_freq : float, default 0.0
        Seed carrier frequency, cycles/sample (the acquisition estimate).
    init_chip : float, default 0.0
        Seed code phase, chips (the acquisition estimate).
    bn_carrier : float, default 0.05
        Carrier loop noise bandwidth, normalized to the code-period (symbol)
        rate.
    bn_code : float, default 0.005
        Code loop noise bandwidth, normalized to the code-period rate. A code
        Doppler is tracked with zero steady-state error whatever its size (the
        integrator holds the rate); only the acquisition transient of an
        unseeded step is bounded: its phase peak near (rate step) / wn, wn = 8
        zeta bn_code / (4 zeta^2 + 1), must stay inside the correlation
        triangle, since the discriminator is not periodic. Measured at the
        default 0.005 (wn 0.0094): held to twice wn, lost from 2.8, where
        `delta * code_len` chips per period is 7e-5 at 127 chips and 9e-6 at
        1023. Past that, seed the rate or widen `bn_code` (see
        dp_dll_create()).
    bn_fll : float, default 0.0
        Carrier FLL-assist bandwidth (0 = pure PLL); set > 0 for FLL-assisted
        carrier pull-in.
    zeta : float, default 0.707
        Damping factor shared by both second-order loops.
    spacing : float, default 0.5
        DLL early/late correlator tap offset, chips.
    periods_per_bit : int, default 1
        Code periods per data bit (1 = one bit per period).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Despreader: invalid
        parameter (need a non-empty code; for the code loop a finite init_chip,
        bn_code >= 0 and zeta > 0 both finite, whose loop gains come out
        finite, and 0 < spacing < len(code)/2; for the carrier loop bn_carrier
        >= 0, finite, whose loop gains come out finite, and bn_fll >= 0 and
        finite)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import Despreader
    >>> rng = np.random.default_rng(3)
    >>> code = rng.integers(0, 2, 31).astype(np.uint8)   # one code period
    >>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1
    >>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit/period
    >>> syms = np.where(bits == 1, -1.0, 1.0)
    >>> rx = np.concatenate(
    ...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
    >>> d = Despreader(code, sps=4)          # seed a fresh tracking loop
    >>> data = d.bits(rx)                        # hard data bits, 1/period
    >>> float(np.mean(data != bits[:data.size]))  # raw: phase 0 is known
    0.0

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        sps: int = 4,
        init_norm_freq: float = 0.0,
        init_chip: float = 0.0,
        bn_carrier: float = 0.05,
        bn_code: float = 0.005,
        bn_fll: float = 0.0,
        zeta: float = 0.707,
        spacing: float = 0.5,
        periods_per_bit: int = 1,
    ) -> None: ...
    # jm:hand
    def steps(
        self,
        x: NDArray[np.complex64],
        out: NDArray[np.complex64] | None = ...,
    ) -> NDArray[np.complex64]:
        """Track carrier + code and despread a cf32 block: per sample wipe the carrier (Costas) and correlate early/prompt/late against the code (DLL), update both loops each code period, and emit one complex prompt symbol per period.

        Without out=, the returned array is a view into a buffer reused on the
        next call (see steps_max_out() to size an out= buffer for an
        independent, alias-free result).

        Parameters
        ----------
        x : NDArray[np.complex64]
            Input.
        out : NDArray[np.complex64], optional
            Caller-provided output buffer, at least max(steps_max_out(),
            len(x)) elements.

        Returns
        -------
        NDArray[np.complex64]
            Output.
        """

    # jm:hand
    def steps_max_out(self) -> int:
        """Max output length steps() can produce for the current state. Use to size the ``out=`` buffer."""

    # jm:hand
    def bits(
        self, x: NDArray[np.complex64], out: NDArray[np.uint8] | None = ...
    ) -> NDArray[np.uint8]:
        """Same tracking kernel as steps(), but bit-sync the per-period prompts into hard data bits: periods_per_bit prompts are coherently summed across each detected bit boundary and one 0/1 bit is emitted per data bit, by the library's one polarity: bit b is sent as 1 - 2b (mpsk_core.h), so a negative summed prompt is a 1.

        Without out=, the returned array is a view into a buffer reused on the
        next call (see bits_max_out() to size an out= buffer for an
        independent, alias-free result).

        Parameters
        ----------
        x : NDArray[np.complex64]
            Input.
        out : NDArray[np.uint8], optional
            Caller-provided output buffer, at least max(bits_max_out(),
            len(x)) elements.

        Returns
        -------
        NDArray[np.uint8]
            Output.
        """

    # jm:hand
    def bits_max_out(self) -> int:
        """Max output length bits() can produce for the current state. Use to size the ``out=`` buffer."""

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across the despreader. Pure
        forwarder — the despreader registers no probes of its own: the carrier
        loop registers "<prefix>.car.lock" / ".e" / ".freq" / ".locked" /
        ".nco" / ".freq_rate" / ".order" and the code loop registers
        "<prefix>.code.e" / ".rate" / ".lock" / ".locked" / ".nco" /
        ".prompt_amp" / ".offset_pwr" / ".early" / ".late" (the ".locked" pair
        are the loops' verify-counted lockdet decisions, 0/1; ".freq" / ".rate"
        the filters' integrators and ".nco" their complete commands, see
        dp_costas_set_telemetry() and dp_dll_set_telemetry()) — sixteen probes,
        all thinned by decim and emitted once per code period (the despreader
        flushes both loops at its per-period update). A record's `n` is the
        input sample whose arrival completed the period, whatever blocks the
        input came in: both loops' probes are on the enable "<prefix>.epoch",
        numbered from the attach, and from a reset or a restored state on.
        Passing NULL detaches both loops. Setup path, never hot; the context is
        borrowed and must outlive the attachment (SPSC rules in
        dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "ch0".
        decim : int, default 1
            Emit every decim-th code period; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import Despreader
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> code = (np.arange(31) % 2).astype(np.uint8)
        >>> ch = Despreader(code=code, sps=4)
        >>> ch.set_telemetry(tlm, "ch0")
        >>> names = sorted(tlm.probe_names)
        >>> names[:7]
        ['ch0.car.e', 'ch0.car.freq', 'ch0.car.freq_rate', 'ch0.car.lock', 'ch0.car.locked', 'ch0.car.nco', 'ch0.car.order']
        >>> names[7:]
        ['ch0.code.e', 'ch0.code.early', 'ch0.code.late', 'ch0.code.lock', 'ch0.code.locked', 'ch0.code.nco', 'ch0.code.offset_pwr', 'ch0.code.prompt_amp', 'ch0.code.rate']
        >>> chips = 1.0 - 2.0 * (np.arange(31) % 2)
        >>> x = np.tile(np.repeat(chips, 4), 40).astype(np.complex64)
        >>> _ = ch.steps(x)
        >>> recs = tlm.read()   # sixteen records per code period
        >>> len(recs) > 0 and len(recs) % 16 == 0
        True

        """

    def configure_carrier_lock(
        self,
        up_thresh: float,
        down_thresh: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune the embedded carrier loop's lock detector directly: forwards
        to the Costas loop's configure_lock (locked flips up after n_up
        consecutive symbols with the lock-metric EMA above up_thresh, and drops
        after n_down consecutive symbols below down_thresh; see
        Costas.configure_lock). Symmetric with the carrier_locked state
        property: state is readable, so config should be writable too, rather
        than forcing a caller who needs this control to drop to raw Dll+Costas
        composition.

        Thin forwarder to dp_costas_configure_lock() on the embedded Costas
        loop — symmetric with dp_despreader_get_carrier_locked() exposing its
        state: state is readable, so config should be writable too, rather than
        forcing a caller who needs this control to drop to raw Dll+Costas
        composition instead of Despreader. See dp_costas_configure_lock() for
        the parameter semantics.

        Parameters
        ----------
        up_thresh : float
            Declare threshold on the lock-metric EMA.
        down_thresh : float
            Drop threshold (<= up_thresh for level hysteresis).
        n_up : int
            Consecutive above-threshold symbols to declare.
        n_down : int
            Consecutive below-threshold symbols to drop.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import Despreader
        >>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)
        >>> d.configure_carrier_lock(0.9, 0.8, 4, 16)  # tighter declare/drop

        """

    def configure_code_lock(
        self,
        pfa: float,
        n_looks: int,
        ref_snr_db: float = 0.0,
    ) -> None:
        """Re-tune the embedded code loop's lock detector: forwards to the
        DLL's configure_lock (see Dll.configure_lock) -- the derived
        (pfa-style) entry point, matching Despreader's role as the easy
        composed API (Dll's raw escape hatch, configure_lock_raw, stays a
        Dll-only control for a caller that composes Dll+Costas directly).
        Raises ValueError for pfa outside (0, 1).

        Thin forwarder to dp_dll_configure_lock() on the embedded DLL — the
        derived (pfa-style) entry point, matching Despreader's role as the
        "easy" composed API (Dll's raw escape hatch,
        dp_dll_configure_lock_raw(), stays a Dll-only control for a caller that
        composes Dll+Costas directly). See dp_dll_configure_lock() for the
        parameter semantics.

        Parameters
        ----------
        pfa : float
            Per-decision false-alarm probability, in (0, 1).
        n_looks : int
            Non-coherent integration depth N (looks); clamped >= 1.
        ref_snr_db : float, default 0.0
            Noise-reference estimator SNR in dB (> 0), or 0 to derive from
            n_looks (see dp_dll_configure_lock()).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_code_lock failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import Despreader
        >>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)
        >>> d.configure_code_lock(1e-3, 20)
        >>> d.code_locked
        False
        >>> d.configure_code_lock(2.0, 20)
        Traceback (most recent call last):
            ...
        ValueError: configure_code_lock failed (rc=-4)

        """

    def reset(self) -> None:
        """Re-seed both loops to the create-time frequency/phase; preserve
        config.

        Restores the carrier NCO to init_norm_freq and the code phase to
        init_chip, zeroes the loop-filter accumulators and the bit-sync
        histogram, and clears the lock detectors — the spreading code and every
        configured bandwidth are preserved. Use it to re-run the same
        despreader over an independent stream and get a fresh instance's
        result.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import Despreader
        >>> rng = np.random.default_rng(3)
        >>> code = rng.integers(0, 2, 31).astype(np.uint8)
        >>> chips = np.where(code & 1, -1.0, 1.0)
        >>> syms = np.where(rng.integers(0, 2, 40) == 1, -1.0, 1.0)
        >>> rx = np.concatenate(
        ...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
        >>> d = Despreader(code=code, sps=4)
        >>> first = d.bits(rx)
        >>> d.reset()                          # re-seed to acquisition
        >>> np.array_equal(first, d.bits(rx))  # same result as a fresh object
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Despreader has already been destroyed.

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

        Raises ``RuntimeError`` if the Despreader has already been destroyed.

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
        ``RuntimeError`` if the Despreader has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def norm_freq(self) -> float:
        """The carrier loop's tracked frequency, cycles/sample."""
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def code_phase(self) -> float:
        """The code loop's current prompt code phase, chips."""

    @property
    def code_rate(self) -> float:
        """Chips the embedded DLL advances per nominal chip: ~1.0, and its
        departure from 1 is the code-rate (clock) offset being tracked.
        """

    @property
    def lock_metric(self) -> float:
        """The embedded Costas loop's lock statistic: the EMA of |Re P|/|P|
        over the prompt correlations, 1 when locked. `carrier_locked` is the
        de-chattered decision made on it.
        """

    @property
    def carrier_locked(self) -> bool:
        """Carrier lock decision: the embedded Costas loop's verify-counted
        detector on its lock-metric EMA (True = locked; see
        Costas.configure_lock).
        """

    @property
    def code_locked(self) -> bool:
        """Code lock decision: the embedded DLL's verify-counted CFAR detector
        (True = locked; see Dll.configure_lock). Live in composition — the
        despreader runs the same always-on detector Dll.steps does.
        """

    @property
    def bit_phase(self) -> int:
        """The detected data-bit boundary, in code periods."""

    @property
    def bn_carrier(self) -> float:
        """Carrier loop noise bandwidth, normalized to the code-period (symbol)
        rate.

        Raises
        ------
        ValueError
            On assignment, if ``dp_despreader_set_bn_carrier`` refuses the
            value by returning non-zero. The exception message is ``Despreader:
            bn_carrier is outside the loop filter's domain (need bn_carrier >=
            0, finite, whose loop gains come out finite)``, with the return
            code appended.
        """
    @bn_carrier.setter
    def bn_carrier(self, value: float) -> None: ...
    @property
    def bn_code(self) -> float:
        """Code loop noise bandwidth, normalized to the code-period rate.

        Raises
        ------
        ValueError
            On assignment, if ``dp_despreader_set_bn_code`` refuses the value
            by returning non-zero. The exception message is ``Despreader:
            bn_code is outside the loop filter's domain (need bn_code >= 0,
            finite, whose loop gains come out finite)``, with the return code
            appended.
        """
    @bn_code.setter
    def bn_code(self, value: float) -> None: ...
    @property
    def code_lock(self) -> Any:
        """The code loop's lock detector, lent to LockCombine.watch(). The
        watch keeps it alive.
        """

    @property
    def carrier_lock(self) -> Any:
        """The carrier loop's lock detector, lent to LockCombine.watch(). The
        watch keeps it alive.
        """

    def destroy(self) -> None:
        """Close the object; the memory goes with its last user.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this, or use the object as a context manager,
        to end its use at a definite point.

        A consumer this object's ``_capsule`` was handed to may still hold its
        pointer, and keeps this object alive while it does: the memory is freed
        when the last of them, and this object, are gone, not here (gh-2346).
        Idempotent: calling it again does nothing. Every other method raises
        ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Despreader":
        """Enter a context manager, returning this object.

        Lets a Despreader be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Despreader
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Despreader.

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
class BurstDespreader:
    """Create a burst despreader instance.

    Parameters
    ----------
    code : NDArray[np.uint8]
        Data spreading code (0/1 chips), length code_len; the first sf chips
        are copied (only bit 0 of each byte is read: 0 -> +1, 1 -> -1).
    sf : int, default 1
        Spreading factor: chips integrated per prompt symbol (default: 1).
    sps : int, default 2
        Samples per chip (default: 2).
    init_norm_freq : float, default 0.0
        Seed carrier frequency, cycles/sample — the acquisition estimate;
        finite (default: 0.0).
    init_chip_phase : float, default 0.0
        Seed code phase, chips; finite (default: 0.0).
    bn_carrier : float, default 0.05
        Carrier (Costas) loop noise bandwidth, normalized to the symbol rate
        (default: 0.05).
    bn_code : float, default 0.01
        Code (DLL) loop noise bandwidth, normalized to the symbol rate
        (default: 0.01).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``BurstDespreader:
        invalid parameter (need a code of at least sf chips, sf >= 1, sps >= 2,
        a finite init_norm_freq and init_chip_phase, and bn_carrier and bn_code
        within the loop filter's domain: each >= 0, finite, whose loop gains
        come out finite)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import BurstDespreader
    >>> from doppler.mpsk import mpsk_demap
    >>> rng = np.random.default_rng(1)
    >>> code = rng.integers(0, 2, 31).astype(np.uint8)  # length-31 code
    >>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1
    >>> bits = rng.integers(0, 2, 30).astype(np.uint8)    # payload bits
    >>> syms = np.where(bits == 1, -1.0, 1.0)             # BPSK symbols
    >>> tx = np.concatenate(
    ...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)
    >>> b = BurstDespreader(code, sf=31, sps=4)           # 31 chips/symbol
    >>> sym = b.steps(tx)                        # one prompt/symbol
    >>> sym.shape
    (30,)
    >>> hard = mpsk_demap(sym, m=2)               # BPSK decision
    >>> float(np.mean(hard != bits))             # payload recovered
    0.0

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        sf: int = 1,
        sps: int = 2,
        init_norm_freq: float = 0.0,
        init_chip_phase: float = 0.0,
        bn_carrier: float = 0.05,
        bn_code: float = 0.01,
    ) -> None: ...
    # jm:hand
    def steps(
        self,
        x: NDArray[np.complex64],
        out: NDArray[np.complex64] | None = ...,
    ) -> NDArray[np.complex64]:
        """Despread a cf32 block; emit one complex prompt symbol per code period.

        Streams: a partial symbol is carried in state across calls. Each emitted
        symbol is the complex prompt integrate-and-dump (carrier-wiped,
        code-stripped) — its sign is the BPSK decision, its phase/magnitude the
        soft information. During a `burst_despreader_set_acq` preamble no symbols are
        emitted (the loops are pulling in); payload symbols follow.

        Without out=, the returned array is a view into a buffer reused on the
        next call (see steps_max_out() to size an out= buffer for an
        independent, alias-free result).

        Parameters
        ----------
        x : NDArray[np.complex64]
            Input CF32 samples, length x_len.
        out : NDArray[np.complex64], optional
            Caller-provided output buffer, at least max(steps_max_out(),
            len(x)) elements.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDespreader
        >>> from doppler.mpsk import mpsk_demap
        >>> rng = np.random.default_rng(1)
        >>> code = rng.integers(0, 2, 31).astype(np.uint8)  # length-31 code
        >>> bits = rng.integers(0, 2, 30).astype(np.uint8)   # payload bits
        >>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1
        >>> syms = np.where(bits == 1, -1.0, 1.0)             # BPSK symbols
        >>> tx = np.concatenate(
        ...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)
        >>> d = BurstDespreader(code, sf=31, sps=4)
        >>> sym = d.steps(tx)                        # one prompt/symbol
        >>> sym.shape
        (30,)
        >>> hard = mpsk_demap(sym, m=2)               # BPSK decision
        >>> float(np.mean(hard != bits))             # payload recovered
        0.0

        """

    # jm:hand
    def steps_max_out(self) -> int:
        """Max output length steps() can produce for the current state. Use to size the ``out=`` buffer."""

    # jm:hand
    def bits(
        self, x: NDArray[np.complex64], out: NDArray[np.uint8] | None = ...
    ) -> NDArray[np.uint8]:
        """Despread a cf32 block; emit one hard BPSK bit per code period, by the library's one polarity: bit b is sent as 1 - 2b (mpsk_core.h), so a negative prompt is a 1.

        Same streaming kernel as burst_despreader_steps(), but emits the hard
        decision instead of the complex symbol: 1 when Re(prompt) is
        negative, 0 when it is zero or positive -- the decision nrz_to_bin()
        makes.

        Without out=, the returned array is a view into a buffer reused on the
        next call (see bits_max_out() to size an out= buffer for an
        independent, alias-free result).

        Parameters
        ----------
        x : NDArray[np.complex64]
            Input CF32 samples, length x_len.
        out : NDArray[np.uint8], optional
            Caller-provided output buffer, at least max(bits_max_out(),
            len(x)) elements.

        Returns
        -------
        NDArray[np.uint8]
            Number of bits written.
        """

    # jm:hand
    def bits_max_out(self) -> int:
        """Max output length bits() can produce for the current state. Use to size the ``out=`` buffer."""

    def set_acq(
        self,
        acq_code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        acq_reps: int,
    ) -> None:
        """Enable preamble-aided pull-in: track acq_reps periods of the
        (distinct) acq_code coherently before despreading the payload with the
        data code. The preamble is a known +1, so it also sets the payload's
        absolute phase: the payload is handed over at the preamble's phase from
        any starting phase, carrier seeded or not. Call before feeding the
        burst; clears when the preamble is consumed.

        Track acq_reps periods of acq_code coherently (the unmodulated,
        repeated acquisition preamble — a full ±pi phase discriminator, so the
        loops pull in even a wide residual) before switching to the data code
        for the payload. Call before feeding the burst; the acq mode clears
        automatically once the preamble is consumed, and re-arms on
        dp_burst_despreader_reset(). The tracked carrier frequency carries
        over: the carrier loop's integrator is rescaled to the symbol period
        now in force (the acq code's, or the data code's when this disables the
        preamble). NB: set_acq re-arms the PREAMBLE only — the cumulative burst
        statistics (lock_metric / snr_est / lock_stat / stat_n) are re-armed by
        dp_burst_despreader_reset(); call it between bursts.

        **The preamble sets the payload's absolute phase.** Every preamble
        symbol is the known +1 (bit 0 under `1 - 2b`), so at the handover the
        NCO is turned to the last preamble prompt's phase, and the payload
        starts there -- from any starting phase and with no carrier seed
        (#2664). Without it, a preamble too short to pull an offset in left the
        payload's Costas detector, which cannot tell 0 from pi, to lock at pi
        and complement every bit. Turning the NCO, not flipping bits, corrects
        the soft symbols and statistics too. The alternative, differential
        encoding, needs no reference but is not free: about twice the bit error
        rate, decoded coherently (docs/design/mpsk.md, "A known reference
        resolves the ambiguity"). A link with no preamble or sync word gets it
        from dp_mpsk_diff_map() / dp_mpsk_diff_demap() (Python: mpsk_diff_map /
        mpsk_diff_demap).

        Parameters
        ----------
        acq_code : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Acquisition code (0/1), length acq_code_len; copied.
        acq_reps : int
            Number of acq-code periods in the preamble. A NULL/empty acq_code
            or `acq_reps == 0` disables the preamble (payload-only) and frees
            any previous acq code.

        Raises
        ------
        MemoryError
            If the C call returns a non-zero status. The exception message is
            ``set_acq: the acquisition code could not be allocated; the
            previous preamble stands``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDespreader
        >>> rng = np.random.default_rng(5)
        >>> acq = rng.integers(0, 2, 128).astype(np.uint8)    # long acq code
        >>> data_code = rng.integers(0, 2, 32).astype(np.uint8)
        >>> pbits = rng.integers(0, 2, 40).astype(np.uint8)
        >>> asig = np.where(acq & 1, -1.0, 1.0)
        >>> dch = np.where(data_code & 1, -1.0, 1.0)
        >>> psyms = np.where(pbits == 1, -1.0, 1.0)
        >>> pre = np.concatenate([np.repeat(asig, 4) for _ in range(4)])
        >>> pay = np.concatenate([np.repeat(s * dch, 4) for s in psyms])
        >>> burst = np.concatenate([pre, pay]).astype(np.complex64)
        >>> t = np.arange(burst.size)
        >>> rx = (burst * np.exp(1j * (np.pi + 2 * np.pi * 4e-5 * t))
        ...       ).astype(np.complex64)  # phase pi, offset NOT seeded
        >>> d = BurstDespreader(data_code, sf=32, sps=4)
        >>> d.set_acq(acq, 4)            # 4 preamble reps, pulls loops in
        >>> out = d.bits(rx)             # preamble emits nothing
        >>> out.shape                    # only the payload symbols come out
        (40,)
        >>> float(np.mean(out != pbits))  # raw: the preamble sets the phase
        0.0

        """

    def reset(self) -> None:
        """Re-seed the loops to the create-time phase/frequency; preserve
        config.

        Restores the carrier NCO to the seed frequency and the code phase to
        the seed chip, zeroes the loop accumulators, and clears the cumulative
        burst read-backs (lock_metric / snr_est / lock_stat / stat_n) — the
        spreading code and bandwidths are kept. Call it between bursts so each
        burst's statistics start clean; a prior dp_burst_despreader_set_acq()
        preamble is also re-armed.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDespreader
        >>> rng = np.random.default_rng(1)
        >>> code = rng.integers(0, 2, 31).astype(np.uint8)
        >>> chips = np.where(code & 1, -1.0, 1.0)
        >>> syms = np.where(rng.integers(0, 2, 30) == 1, -1.0, 1.0)
        >>> tx = np.concatenate(
        ...     [np.repeat(s * chips, 4) for s in syms]).astype(np.complex64)
        >>> d = BurstDespreader(code, sf=31, sps=4)
        >>> first = d.bits(tx)
        >>> d.reset()                          # re-arm for a new burst
        >>> np.array_equal(first, d.bits(tx))  # same as a fresh object
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the BurstDespreader has already been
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

        Raises ``RuntimeError`` if the BurstDespreader has already been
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
        ``RuntimeError`` if the BurstDespreader has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def bn_carrier(self) -> float:
        """Carrier (Costas) loop noise bandwidth, normalized to the symbol
        rate.

        Raises
        ------
        ValueError
            On assignment, if ``dp_burst_despreader_set_bn_carrier`` refuses
            the value by returning non-zero. The exception message is
            ``BurstDespreader: bn_carrier is outside the loop filter's domain
            (need bn_carrier >= 0, finite, whose loop gains come out finite)``,
            with the return code appended.
        """
    @bn_carrier.setter
    def bn_carrier(self, value: float) -> None: ...
    @property
    def bn_code(self) -> float:
        """Code (DLL) loop noise bandwidth, normalized to the symbol rate.

        Raises
        ------
        ValueError
            On assignment, if ``dp_burst_despreader_set_bn_code`` refuses the
            value by returning non-zero. The exception message is
            ``BurstDespreader: bn_code is outside the loop filter's domain
            (need bn_code >= 0, finite, whose loop gains come out finite)``,
            with the return code appended.
        """
    @bn_code.setter
    def bn_code(self, value: float) -> None: ...
    @property
    def norm_freq(self) -> float:
        """Current carrier frequency estimate, cycles/sample."""
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def code_phase(self) -> float:
        """Current tracked code phase within the symbol, chips."""

    @property
    def lock_metric(self) -> float:
        """Lock indicator in [0,1]: the mean of |Re prompt|/|prompt| over every
        prompt of the burst (cumulative, not EMA). ~1 when phase-locked; ~2/pi
        (0.637) with no carrier.
        """

    @property
    def snr_est(self) -> float:
        """Post-despread SNR estimate over the burst, accumulate-then-ratio:
        (sum Re^2 - sum Im^2)/sum Im^2, clamped >= 0. This is the effective
        post-loop SNR (residual tracking jitter included) - the quantity that
        predicts demodulation performance; it converges to the AWGN-only
        A^2/sigma^2 as the loop bandwidths shrink.
        """

    @property
    def lock_stat(self) -> float:
        """Calibrated whole-burst lock statistic R = sqrt(stat_n * sum Re^2 /
        sum Im^2) — the one-shot analog of the tracking loops' verify-counted
        detectors. Because the noise reference is estimated from as many
        samples as the signal sum, the exact H0 law is R^2 = stat_n * F(stat_n,
        stat_n): gate with R > sqrt(stat_n * det_threshold_f(pfa, stat_n)) —
        exact for every stat_n (a chi-square gate would realize tens of times
        the priced pfa). Payload prompts only; reset() re-arms.
        """

    @property
    def stat_n(self) -> int:
        """Number of prompts folded into the burst statistics so far."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "BurstDespreader":
        """Enter a context manager, returning this object.

        Lets a BurstDespreader be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        BurstDespreader
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the BurstDespreader.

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
class BurstDemod:
    """Demodulate one captured burst's frame, feedforward and with no tracking
    loops.

    Give it the data spreading code and the frame description the transmitter
    spread; `demod(x)` then estimates the residual Doppler and Doppler rate
    from the preamble, dechirps the burst, despreads it to soft BPSK symbols,
    finds the frame by the description's first field and returns its bits.
    Whether they are good is the description's to say, with its `check()`. It
    is one-shot per burst, seeded from acquisition. A description or parameter
    it cannot use raises `ValueError` naming the rules. C: this is
    dp_burst_demod_create_desc() without its `why` out-parameter, so a refusal
    is a NULL return; call the `_desc` form to be told why.

    Parameters
    ----------
    data_code : NDArray[np.uint8]
        the data spreading code, 0/1 chips.
    frame : Any
        The frame description the transmitter spread (a Frame or a FrameDesc,
        built or not): its first field is the sync word the receiver correlates
        for, and its layout is the frame's length. Copied at construction, so
        it need not outlive the receiver.
    spc : int, default 4
        samples per chip.
    chip_rate : float, default 1.0e6
        chips per second.
    carrier_hz : float, default 0.0
        the carrier the baseband is offset by, Hz.
    max_rate : float, default 0.0
        the Doppler rate searched, cycles/sample^2.
    est_segments : int, default 10
        partials per acquisition period for the estimate.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``BurstDemod: invalid
        parameter (need a non-empty data_code, spc >= 1, chip_rate > 0,
        max_rate >= 0, est_segments >= 1) or a frame description whose first
        field is not known bits (empty, derived by a stage, a data field,
        covered by a stage, or named "preamble"), or whose stages emit a new
        stream (a convolutional code)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import BurstDemod
    >>> from doppler.wfm import Frame
    >>> spc, acq_sf, reps, data_sf = 4, 500, 5, 50
    >>> sync = np.array([0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0], np.uint8)
    >>> acode = ((np.arange(acq_sf) * 2654435761 >> 13) & 1).astype(
    ...     np.uint8)
    >>> dcode = ((np.arange(data_sf) * 40503 >> 7) & 1).astype(np.uint8)
    >>> payload = ((np.arange(64) * 7 + 3) & 1).astype(np.uint8)
    >>> desc = Frame(sync=sync, payload=payload, crc="crc16")
    >>> frame = desc.bits()    # sync | payload | CRC-16: ONE description
    >>> csign = lambda b: np.where(np.asarray(b) & 1, -1.0, 1.0)
    >>> chips = ([np.tile(csign(acode), reps)]
    ...          + [csign(b) * csign(dcode) for b in frame])
    >>> bb = np.repeat(np.concatenate(chips), spc).astype(np.complex64)
    >>> n = np.arange(len(bb))
    >>> f0 = 0.012
    >>> x = (bb * np.exp(2j * np.pi * f0 * n)).astype(np.complex64)
    >>> d = BurstDemod(dcode, desc, spc=spc, chip_rate=1e6)
    >>> d.set_preamble(acode, reps)   # unmodulated (f0, rate) preamble
    >>> d.set_prior(f0, 0)            # coarse Doppler + preamble start
    >>> bits = d.demod(x)      # estimate -> dechirp -> despread -> slice
    >>> bool(np.array_equal(bits, frame))   # the FRAME, not the payload
    True

    """

    def __init__(
        self,
        data_code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        frame: object,
        spc: int = 4,
        chip_rate: float = 1.0e6,
        carrier_hz: float = 0.0,
        max_rate: float = 0.0,
        est_segments: int = 10,
    ) -> None: ...
    def reset(self) -> None:
        """Clear the per-burst read-backs, leaving the configuration intact.

        Zeros the after-demod fields (frame_offset, n_symbols, and the est_*
        estimates) so a stale result cannot be mistaken for a fresh one. The
        spreading codes, sync word, and prior set up before the first burst are
        preserved, so the object is immediately ready to demodulate the next
        burst.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDemod
        >>> dcode = (np.arange(50) & 1).astype(np.uint8)
        >>> from doppler.wfm import Frame
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, np.uint8),
        ...              crc="crc16")      # 13 + 64 + 16 = 93 symbols
        >>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)
        >>> d.reset()          # clears the estimates, keeps the config
        >>> d.frame_offset
        0

        """

    def set_preamble(
        self,
        acq_code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        reps: int,
    ) -> None:
        """Set the (unmodulated) acquisition preamble code + repetition count
        used for the feedforward (f0, rate) estimate.

        The preamble is the acq spreading code transmitted reps times with no
        data modulation; demod() segment-despreads it into partial correlations
        and feeds those to the polynomial-phase estimator to recover the coarse
        (frequency, chirp-rate). Call once after construction; the code is
        copied.

        Parameters
        ----------
        acq_code : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Acq preamble spreading code, one 0/1 chip per element; copied into
            the object.
        reps : int
            Number of preamble repetitions in the burst.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDemod
        >>> dcode = (np.arange(50) & 1).astype(np.uint8)
        >>> from doppler.wfm import Frame
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, np.uint8),
        ...              crc="crc16")      # 13 + 64 + 16 = 93 symbols
        >>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)
        >>> acode = (np.arange(500) & 1).astype(np.uint8)  # unmodulated
        >>> d.set_preamble(acode, reps=5)  # 5 reps drive the (f0, rate) fit

        """

    def llrs(
        self,
        count: int = 1,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """The soft bits of the last demod() — one LLR per FRAME bit, in
        `mpsk_soft_demap`'s convention: positive means bit 0, so `L < 0`
        reproduces exactly the bits demod() returned. `Re(sym * derot)` IS the
        log-likelihood ratio up to a scale and used to be computed, sliced to
        one bit and freed; a hard decision costs roughly 2 dB of the coding
        gain a soft-input decoder exists to deliver. Spans the whole frame
        rather than the payload alone, because a code covers what its
        description says it covers. Scaled by `est_n0`, the burst's own noise
        estimate, so LLRs from different bursts are comparable — a Viterbi
        would not care, but combining across bursts does.

        `crealf(sym * derot)` IS the log-likelihood ratio up to a scale, and it
        was computed, sliced to one bit and freed on every burst. A hard
        decision throws away roughly 2 dB of the coding gain a soft-input
        decoder exists to deliver (`mpsk_soft_demap`'s own docstring), so this
        is what makes a coded burst worth coding.

        **The convention is not a new one**: `mpsk_soft_demap`'s, which is
        `mpsk_demap`'s decision rule seen a second way. Positive means bit 0,
        so `L < 0` reproduces exactly the bits demod() returned — asserted in
        the tests rather than assumed.

        Spans the WHOLE frame, not just the payload, because a code covers what
        its description says it covers and a decoder needs the bits the code
        protects. The payload's own span is `field_off`/`field_bits` of the
        layout.

        Scaled by est_n0 rather than left raw: a Viterbi is invariant to a
        positive scale, but LLRs from different bursts are not comparable
        without one, and combining across bursts needs them to be.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.float32] | None
            Receives the LLRs, one per frame bit.

        Returns
        -------
        NDArray[np.float32]
            LLRs written — `min(frame bits, max_out)`, or 0 if the last demod()
            produced no frame.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDemod
        >>> dcode = (np.arange(50) & 1).astype(np.uint8)
        >>> from doppler.wfm import Frame
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, np.uint8),
        ...              crc="crc16")      # 13 + 64 + 16 = 93 symbols
        >>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)
        >>> d.llrs_max_out(1)          # one per frame symbol
        93

        """

    def llrs_max_out(self, n: int, /) -> int:
        """Max LLRs dp_burst_demod_llrs() writes: the frame's length in bits.

        Parameters
        ----------
        n : int
            Ignored — the count is the last demod()'s frame.

        Returns
        -------
        int
            frame_syms (fixed at create), or 0 if state is NULL.
        """

    def symbols(
        self,
        count: int = 1,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """The DEROTATED complex symbols of the last demod() — the
        constellation `llrs()` is the real part of. Same span and
        normalisation: the whole frame, scaled to unit mean-|Re|, so
        `symbols.real` is `llrs()` up to `est_n0`. The quadrature is why this
        exists: after derotation the real axis carries the signal and the
        imaginary axis carries noise alone, so a residual phase error — which
        scales Re by `cos(phi)` without adding noise — is indistinguishable
        from a genuine amplitude or SNR loss in mean |LLR|, in LLR spread and
        in BER alike. Measured over 20000 BPSK symbols, a 30° phase error and
        an amplitude loss of `cos(30°)` agreed to three decimals in all three
        and differed only in Q/I energy, 0.386 against 0.077. That is a
        pointing problem against a link-budget one, on a burst this object
        already characterised well enough to know. It was built either way and
        freed unread (doppler#1087).

        Same span and same normalisation as dp_burst_demod_llrs(): the whole
        frame, scaled to unit mean-|Re| by the burst's own estimate, so
        `crealf(symbols[k])` is that bit's LLR up to est_n0.

        The quadrature is why this exists. After derotation the real axis
        carries the signal and the imaginary axis carries noise alone, so Q is
        diagnostic: a residual phase error scales Re by `cos(phi)` WITHOUT
        adding noise, which makes it indistinguishable from a genuine amplitude
        or SNR loss in mean |LLR|, in LLR spread and in BER alike. Measured
        over 20000 BPSK symbols, a 30 degree phase error and an amplitude loss
        of `cos(30 deg)` agreed to three decimals in all three, and differed
        only in Q/I energy — 0.386 against 0.077 (doppler#1087). That is the
        difference between a pointing problem and a link-budget one, on a burst
        this object already characterised well enough to know.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.complex64] | None
            Receives the symbols, one per frame bit.

        Returns
        -------
        NDArray[np.complex64]
            Symbols written — `min(frame bits, max_out)`, or 0 if the last
            demod() produced no frame.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDemod
        >>> dcode = (np.arange(50) & 1).astype(np.uint8)
        >>> from doppler.wfm import Frame
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, np.uint8),
        ...              crc="crc16")      # 13 + 64 + 16 = 93 symbols
        >>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)
        >>> d.symbols_max_out(1)       # one per frame symbol, as llrs()
        93

        """

    def symbols_max_out(self, n: int, /) -> int:
        """Max symbols dp_burst_demod_symbols() writes: the frame's length.

        Parameters
        ----------
        n : int
            Ignored — the count is the last demod()'s frame.

        Returns
        -------
        int
            frame_syms (fixed at create), or 0 if state is NULL.
        """

    def set_prior(self, f0_coarse: float, start: int) -> None:
        """Seed from acquisition: coarse Doppler (cycles/sample at the input
        rate) and the preamble start sample.

        These come from the upstream acquisition stage: f0_coarse centres the
        feedforward frequency search near the true Doppler, and start tells
        demod() where the preamble begins within the burst so it despreads the
        right samples. Call once per burst before demod().

        Parameters
        ----------
        f0_coarse : float
            Coarse Doppler prior (cycles/sample at the input rate).
        start : int
            Preamble start sample index within the burst.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import BurstDemod
        >>> dcode = (np.arange(50) & 1).astype(np.uint8)
        >>> from doppler.wfm import Frame
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(64, np.uint8),
        ...              crc="crc16")      # 13 + 64 + 16 = 93 symbols
        >>> d = BurstDemod(dcode, desc, spc=4, chip_rate=1e6)
        >>> d.set_prior(0.012, start=0)   # coarse Doppler + start, from acq

        """

    # jm:hand
    def demod(
        self, x: NDArray[np.complex64], out: NDArray[np.uint8] | None = ...
    ) -> NDArray[np.uint8]:
        """Demodulate a burst (preamble + frame); return the frame's bits: sync header, payload, then CRC-16 trailer. Read-back properties report the estimates + CRC validity.

        Without out=, the returned array is a view into a buffer reused on
        the next call (see demod_max_out(), or payload_len, to size an out=
        buffer for an independent, alias-free result).

        Parameters
        ----------
        x : NDArray[np.complex64]
            Input.
        out : NDArray[np.uint8], optional
            Caller-provided output buffer, at least max(demod_max_out(),
            len(x)) elements.

        Returns
        -------
        NDArray[np.uint8]
            Number of bits written (0 on failure / too-short burst). The read-back fields (frame_valid, est_*, frame_offset) are updated.
        """

    # jm:hand
    def demod_max_out(self) -> int:
        """Max output length demod() can produce for the current state. Use to size the ``out=`` buffer."""

    @property
    def frame_offset(self) -> int:
        """symbol offset of the sync word."""

    @property
    def n_symbols(self) -> int:
        """despread data symbols produced."""

    @property
    def est_freq_hz(self) -> float:
        """estimated residual Doppler (Hz)."""

    @property
    def est_rate_hz(self) -> float:
        """estimated Doppler rate (Hz/s)."""

    @property
    def est_cn0_dbhz(self) -> float:
        """Carrier-to-noise DENSITY of the last demod(), dB-Hz, referred to the
        CHANNEL. The realized symbol estimate `1/est_n0` lifted to a density by
        the symbol rate (`chip_rate/data_sf`, the identity C/N0 = Es/N0 * Rs)
        and corrected for the despreading loss that `est_timing_chips`
        measures. Sample-rate invariant, so a front-end rate change does not
        move it, and it does not move when the receiver's own start is off by a
        fraction of a chip -- which a realized SNR does, by 4.8 dB at half a
        chip. Zero until a demod() produces a frame. Replaces `est_snr_db`,
        which was never an SNR: it published the preamble estimator's spectral
        prominence, carrying the full coherent processing gain and swinging 33
        dB with alignment at a fixed input (doppler#1304).
        """

    @property
    def est_timing_chips(self) -> float:
        """Burst-start error the last demod() MEASURED, in chips, signed,
        relative to the `start` given to set_prior(). The whole-sample part was
        removed before despreading; only the sub-sample fraction remains a
        loss, and only that fraction is taken out of `est_cn0_dbhz`. The
        symbols keep the loss either way. Acquisition resolves a start to one
        SAMPLE, so a residual of a fraction of a chip is structural rather than
        a caller's error -- which is why the number is published instead of
        assumed to be zero.
        """

    @property
    def frame_syms(self) -> int:
        """symbols the frame occupies, sync word included — the description's
        layout length, read at create. What they MEAN is the frame
        description's business, one layer up.
        """

    @property
    def est_n0(self) -> float:
        """Noise power the LLRs are scaled by, referred to unit symbol
        amplitude — `2·var(Im)/mean|Re|²` over the derotated frame, floored at
        1e-12 so a noiseless capture stays finite. `llrs()` is divided by this,
        so multiplying back recovers the raw projection, and two bursts are
        comparable only because both were scaled by their own estimate. Reading
        it beside `symbols()` is what turns the constellation into an absolute
        measurement rather than a picture.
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

    def __enter__(self) -> "BurstDemod":
        """Enter a context manager, returning this object.

        Lets a BurstDemod be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        BurstDemod
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the BurstDemod.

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
class DsssReceiver:
    """Create a DSSS receiver in the searching state.

    Only `code`/`chip_rate`/`symbol_rate` describe the signal itself —
    everything else is a physically-motivated default a caller can override,
    not a requirement. Internally: the embedded continuous search is built via
    `dp_correlator_create_continuous()` (this receiver is inherently
    continuous/streaming) -- always window-tiles, never coherently combines
    across epochs, sensitivity purely from an internally auto-sized
    non-coherent look count (see `correlator_core.h`'s file doc comment); `Dll`
    always uses `bn=0.002` (this story's own validated stable loop bandwidth
    for a one-update-per-code-epoch geometry, not `dp_dll_create()`'s own
    default of 0.01, which this story found unstable here) and `zeta=0.707`,
    `spacing=0.5`; `MpskReceiver` always uses `pulse=iandd`,
    DP_DSSS_RX_DEMOD_BN_CARRIER, DP_DSSS_RX_DEMOD_BN_TIMING,
    DP_DSSS_RX_DEMOD_ZETA and `lock_thresh=0.3` — this story's own validated
    values throughout. It also passed `acq_to_track=1` and `warmup_syms=30`
    until those were deleted (doppler#877, `1f417e97`); the composed receiver
    now runs its one NDA discriminator here as everywhere else.
    `lock_thresh=0.3` predates the lock statistic becoming a calibrated
    detector and is retained because it is validated here, but it now has a
    derivable reading: the carrier lock EMA's noise-only sd is 0.1132 at every
    M, so 0.3 is **2.65 noise sigmas**, a per-look Pfa of ~4e-3 — looser than
    `MpskReceiver`'s own 0.5 default (4.42 sigma, 5e-6) and still ~6 sigma
    clear of the +0.99 a locked BPSK constellation reads, which is why it
    holds. See `carrier_nda_core.h`. `n` (MpskReceiver's terminal outputs per
    symbol, `m_out`) is derived from `sps` by dp_mpsk_rx_derive_m_out(): the
    even count `2*floor(sps/2)`, capped at 8.

    Parameters
    ----------
    code : NDArray[np.uint8]
        Spreading code, one 0/1 chip per element (0 -> +1, 1 -> -1 BPSK; only
        the low bit is used, so pass 0/1, not +/-1).
    chip_rate : float, default 1000000.0
        Chip rate, Hz. Required.
    symbol_rate : float, default 1000.0
        Data-symbol rate, Hz. Required — passed straight to the embedded
        search's own `symbol_rate` (diagnostic there; see
        `dp_correlator_create_continuous()`).
    sample_rate : float, default 0.0
        Input sample rate, Hz: a whole number of samples a chip (to a part in
        1e9), at least one, or 0 for two a chip (the default). A fractional
        rate is refused: this receiver's code loop and carrier stage run
        whole-sample code periods (AsyncDsssReceiver takes any).
    m : int, default 2
        PSK order: 2 (BPSK). Any other is refused, and why names it: QPSK and
        8PSK are not supported yet (doppler#4159). For those, despread the
        signal and give the result to MpskReceiver, which decodes both.
    cn0_dbhz : float, default 55.0
        Design C/N0 for acquisition sizing, dB-Hz; default 55.0.
    pfa : float, default 1e-3
        Acquisition false-alarm target; default 1e-3.
    pd : float, default 0.9
        Acquisition detection-probability target; default 0.9.
    doppler_uncertainty : float, default 100.0
        One-sided Doppler search half-range, Hz; default 100.0.
    segments : int, default 4
        Dll's partial correlations per code epoch: its despread output rate and
        the grain of its look-back window, independent of `sps` (see the module
        docstring); default 4.
    sps : int, default 8
        MpskReceiver's samples/symbol, reached by an internal RateConverter
        bridging the despreader's own partial rate to this rate; default 8,
        MpskReceiver's own constructor default.
    differential : int, default 0
        MpskReceiver's differential (rotation- invariant) demap; default 0
        (coherent).

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``DsssReceiver: invalid parameter (need a code of
        at least 2 chips, a finite chip_rate > 0, a finite symbol_rate > 0 and
        <= chip_rate, a sample_rate that is a whole number >= 1 of samples a
        chip, m = 2 (BPSK), segments >= 1, sps >= 2 -- sps = 1 cannot carry an
        m_out, whose smallest legal value is 2 and which MpskReceiver requires
        sps to reach; a chain resampling ratio, sps * symbol_rate * code_len /
        (chip_rate * segments), that is a normal double; and for the searcher a
        finite cn0_dbhz, 0 < pfa < 1, 0 < pd < 1, a finite doppler_uncertainty
        >= 0)`` when it gives none.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import DsssReceiver
    >>> from doppler.wfm import Gold
    >>> sf, chip, sym, spc = 1023, 3.0e6, 2100.0, 2
    >>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym
    >>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)
    >>> csign = np.where(code & 1, -1.0, 1.0)
    >>> rng = np.random.default_rng(6)
    >>> n = int(400 * tsym) + 2 * te            # 400 BPSK data symbols
    >>> idx = np.arange(n)
    >>> data = (rng.integers(0, 2, 404) * 2 - 1).astype(float)
    >>> si = np.clip((idx / tsym).astype(int), 0, 403)
    >>> spread = data[si] * csign[(idx // spc) % sf]        # DSSS chips
    >>> sig = spread * np.exp(2j * np.pi * (50.0 / fs) * idx)  # +50 Hz
    >>> pre = 3 * te                     # noise-only lead-in, pre-signal
    >>> sigma = np.sqrt(fs / 10 ** (90.0 / 10))            # ~90 dB-Hz C/N0
    >>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)
    ...          + 1j * rng.standard_normal(pre + n))
    >>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)
    ...      + noise.astype(np.complex64))
    >>> rx = DsssReceiver(code, chip_rate=chip, symbol_rate=sym, sample_rate=fs,
    ...                   cn0_dbhz=55.0, doppler_uncertainty=100.0)
    >>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]
    >>> syms = np.concatenate([s for s in syms if len(s)])
    >>> rx.tracking                  # acquired, now demodulating
    1
    >>> len(syms) > 300              # a few hundred symbols recovered
    True

    Nearly all the energy lands on I, so the BPSK phase is resolved:

    >>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))
    True

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        chip_rate: float = 1000000.0,
        symbol_rate: float = 1000.0,
        sample_rate: float = 0.0,
        m: int = 2,
        cn0_dbhz: float = 55.0,
        pfa: float = 1e-3,
        pd: float = 0.9,
        doppler_uncertainty: float = 100.0,
        segments: int = 4,
        sps: int = 8,
        differential: int = 0,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Stream raw cf32 samples through the receiver. While searching,
        samples feed the embedded continuous search (a Correlator) and nothing
        is emitted (an empty array is normal, not an error). The moment a hit
        fires, Dll/RateConverter/MpskReceiver are built and seeded from it --
        the same phase-inversion hand-off and rate-bridging this project's
        async-DSSS-receiver gallery story validated by hand -- and the
        unconsumed tail of this same call is handed straight to them, so no
        samples are dropped at the transition. While tracking, samples feed Dll
        -> RateConverter -> MpskReceiver in sequence and demodulated symbols
        are returned. Accepts any block size; state carries across calls.

        **No symbol is dropped** while the code loop stays within its rate
        headroom (dp_dll_steps_max_out(): twice nominal); a loop past it, as
        one acquiring can be, drops partials inside the Dll, before they reach
        this receiver. Symbols held by an earlier call are delivered first, in
        order. A call consumes its input only when nothing stays held after
        that and its symbols fit: `P(x_len)` (see
        dp_dsss_receiver_steps_max_out()) is at most the room left in out plus
        the store, which holds what one call of a code period can produce. What
        does not fit in out is held for the next call. A call that cannot
        consume returns what it delivered and takes nothing:
        dp_dsss_receiver_get_consumed() reads 0, and the caller calls again
        with the same x. A C caller that sizes out below
        dp_dsss_receiver_steps_max_out() for a call longer than a code period
        meets this every time, so it must check consumed() or size out from
        that function, as the Python binding does.

        While searching, samples feed the embedded search and nothing is
        emitted (0 return is normal, not an error). The moment a hit fires,
        `Dll`/`RateConverter`/`MpskReceiver` are built and seeded from it, and
        the rest of THIS call from where the hit's frame ended — the hit's own
        `samples_consumed`, so no samples are dropped or double-fed — is handed
        straight to them in the same call. While tracking, samples feed `Dll ->
        RateConverter -> MpskReceiver` in sequence. Accepts any block size;
        state carries across calls (the
        search/`Dll`/`RateConverter`/`MpskReceiver` are all already block-size
        invariant; the only buffering this object adds is the carrier loop's
        partial-code-period carry). While tracking, each call allocates two
        scratch buffers (abort on OOM).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.complex64] | None
            Output symbols; caller provides max_out capacity.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written: held ones first, then this call's; 0
            while searching with nothing held, or while tracking with not yet a
            full symbol's worth of input.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssReceiver
        >>> from doppler.wfm import Gold
        >>> sf, chip, sym, spc = 1023, 3.0e6, 2100.0, 2
        >>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym
        >>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)
        >>> csign = np.where(code & 1, -1.0, 1.0)
        >>> rng = np.random.default_rng(6)
        >>> n = int(400 * tsym) + 2 * te            # 400 BPSK data symbols
        >>> idx = np.arange(n)
        >>> data = (rng.integers(0, 2, 404) * 2 - 1).astype(float)
        >>> si = np.clip((idx / tsym).astype(int), 0, 403)
        >>> spread = data[si] * csign[(idx // spc) % sf]        # DSSS chips
        >>> sig = spread * np.exp(2j * np.pi * (50.0 / fs) * idx)  # +50 Hz
        >>> pre = 3 * te                     # noise-only lead-in, pre-signal
        >>> sigma = np.sqrt(fs / 10 ** (90.0 / 10))            # ~90 dB-Hz C/N0
        >>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)
        ...          + 1j * rng.standard_normal(pre + n))
        >>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)
        ...      + noise.astype(np.complex64))
        >>> rx = DsssReceiver(code, chip_rate=chip, symbol_rate=sym, sample_rate=fs,
        ...                   cn0_dbhz=55.0, doppler_uncertainty=100.0)
        >>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]
        >>> syms = np.concatenate([s for s in syms if len(s)])
        >>> rx.tracking                  # acquired and now demodulating
        1
        >>> len(syms) > 300              # a few hundred symbols recovered
        True

        Nearly all the energy lands on I, so the BPSK phase is resolved:

        >>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))
        True

        """

    def steps_max_out(self, x_len: int, /) -> int:
        """The capacity that lets the next steps() call on x_len samples
        deliver everything it can: the symbols held, plus the most the call can
        produce.

        Sized to this, a call never holds and never refuses its input
        (dp_dsss_receiver_steps()), which is how the Python binding calls it.
        The most a call can produce, `P(x_len)`, is bounded by the chain's
        structure, not by the nominal rate: the call runs at most `x_len +
        tsamps - 1` samples through the tracking chain (the carry); the Dll
        emits at most dp_dll_steps_max_out() of them; the RateConverter at most
        `ceil(ratio x n) + 1` of `n` partials (`ratio` fixed by configuration);
        MpskReceiver at most one symbol per input; and the hand-over a hit
        makes rebuilds the Dll and the RateConverter, one more close and one
        more output. A call holds at most one hand-over: tracking never returns
        to searching except through reset(). So `P(x_len) = ceil(ratio x
        dp_dll_steps_max_out(dll, x_len + tsamps - 1)) + 1 + ceil(segments x
        ratio) + 1`. A symbol may be shorter than a code period here, so a call
        that completes a carried period can make many symbols (#2469's
        127-chip, 250 ksym/s case: 31.75 a period); the bound carries them. A
        Debug build aborts on a call that produces more than it.

        Parameters
        ----------
        x_len : int
            Input samples the call will be given.

        Returns
        -------
        int
            Held symbols plus `P(x_len)`; SIZE_MAX if that overflows.
        """

    def configure_search_raw(self, doppler_bins: int, n_noncoh: int) -> None:
        """Pin the embedded continuous search (a Correlator)'s search grid
        directly, bypassing the symbol_rate-driven auto-sizing -- the escape
        hatch for a power user who wants a specific (doppler_bins, n_noncoh).
        Only meaningful while searching.

        Parameters
        ----------
        doppler_bins : int
            Coherent depth to pin, in `[1, reps]` as
            dp_correlator_configure_search_raw() defines it.
        n_noncoh : int
            Non-coherent looks accumulated per grid cell (1..256); more looks
            buys sensitivity at the cost of dwell, replacing the auto-sized
            count.

        Raises
        ------
        ValueError
            If the C call returns ``DP_ERR_INVALID``. The exception message is
            ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh
            in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks
            (n_noncoh > 1) need rate_hypotheses 1``.
        MemoryError
            If the C call returns ``DP_ERR_MEMORY``. The exception message is
            ``configure_search_raw: rebuilding the engine's grid could not
            allocate; the engine keeps its prior grid``.
        ValueError
            If the C call returns any other non-zero status. The exception
            message is ``configure_search_raw failed``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,
        ...                   sample_rate=6.0e6)
        >>> rx.configure_search_raw(doppler_bins=1, n_noncoh=16)  # pin it
        >>> rx.tracking                # still searching, on the pinned grid
        0

        """

    def configure_lock_raw(
        self,
        up_thresh: float,
        down_thresh: float,
        n_looks: int,
        alpha: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune the embedded Dll's code-lock detector directly. Only
        meaningful once tracking has begun; a no-op while searching.

        Parameters
        ----------
        up_thresh : float
            CFAR-statistic level to declare code lock (hit when the statistic
            exceeds it).
        down_thresh : float
            Level below which a look is a miss; choose <= up_thresh for level
            hysteresis.
        n_looks : int
            Looks per decision — the DLL's non-coherent integration depth
            feeding one statistic.
        alpha : float
            EMA smoothing coefficient on the lock statistic (0..1); smaller is
            smoother/slower.
        n_up : int
            Consecutive hits required to declare lock.
        n_down : int
            Consecutive misses required to drop lock.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,
        ...                   sample_rate=6.0e6)
        >>> rx.configure_lock_raw(up_thresh=0.4, down_thresh=0.2, n_looks=20,
        ...                       alpha=0.1, n_up=5, n_down=3)
        >>> rx.tracking                # a no-op until a hit builds the Dll
        0

        """

    def configure_chain_raw(self, segments: int, sps: int, n: int) -> None:
        """Pin the despread/resample/demod grid directly, bypassing the
        create-time segments/sps defaults -- segments (Dll's tracking
        parameter) and sps/n (MpskReceiver's rate/carrier-arm parameters) stay
        independently overridable here, still bridged by a freshly-sized
        RateConverter, never coupled to each other. Only meaningful once
        tracking; rebuilds the chain with every replacement allocated first, so
        a pin refused on its domain leaves the receiver on its prior grid. A
        grid too large for the chain to allocate still aborts; sizing it out is
        #2112 work.

        The escape hatch for the one composition-specific knob this object adds
        beyond its children's own: `segments` (Dll's tracking parameter) and
        `sps`/`n` (MpskReceiver's samples and terminal outputs per symbol) are
        independently overridable here, still bridged by a freshly-sized
        `RateConverter` -- never coupled to each other (see the module
        docstring). It rebuilds `dll`/`rc`/`rx` at once, allocating every
        replacement before freeing the old ones (the search's
        `dp_correlator_regrid()` discipline), and the pinned grid is the one
        every later chain is built on: the next hit's hand-off and reset() both
        rebuild at it.

        The new grid is checked before anything is rebuilt, and refused with
        the receiver left on its prior grid: segments >= 1, sps >= 2, a symbol
        no faster than a chip and a resampling ratio that is a normal double
        (doppler#2103), and an n MpskReceiver would accept (doppler#2426).
        Still an abort: an allocation failure in the rebuild, which runs under
        dp_xnn (doppler#2112).

        Parameters
        ----------
        segments : int
            Dll tracking segments per code period, >= 1.
        sps : int
            MpskReceiver samples per symbol (the resample target), >= 2.
        n : int
            MpskReceiver's terminal outputs per symbol (`m_out`): inside
            dp_ratesync_m_ok() (even, 2..8) and at most sps --
            dp_mpsk_rx_m_out_ok(), the rule create()'s own derived `n`
            satisfies, so get_n() always re-applies (doppler#2650). It need not
            divide sps.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_chain_raw failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,
        ...                   sample_rate=6.0e6)
        >>> rx.configure_chain_raw(segments=6, sps=8, n=8)  # re-pin the chain
        >>> rx.segments                       # tracking grid updated in place
        6

        """

    def reset(self) -> None:
        """Return to the searching state: resets the embedded continuous search
        (a Correlator) and frees Dll/RateConverter/MpskReceiver (rebuilt from
        scratch on the next hit).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0,
        ...                   sample_rate=6.0e6)
        >>> rx.reset()                 # abort any lock, hunt from scratch
        >>> (rx.tracking, rx.chip_phase)   # back to searching, all cleared
        (0, 0.0)

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the DsssReceiver has already been destroyed.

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

        Raises ``RuntimeError`` if the DsssReceiver has already been destroyed.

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
        ``RuntimeError`` if the DsssReceiver has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def consumed(self) -> int:
        """Inputs the last dp_dsss_receiver_steps() call took: its x_len, or 0
        when it held its input back.
        """

    @property
    def tracking(self) -> int:
        """Routing state: searching or tracking."""

    @property
    def doppler_hz(self) -> float:
        """Doppler estimate from the winning acquisition hit."""

    @property
    def cn0_dbhz_est(self) -> float:
        """C/N0 estimate from the winning acquisition hit."""

    @property
    def segments(self) -> int:
        """Dll partial correlations per code period currently in use."""

    @property
    def sps(self) -> int:
        """MpskReceiver samples per symbol currently in use."""

    @property
    def n(self) -> int:
        """MpskReceiver terminal outputs per symbol (`m_out`) in use."""

    @property
    def chip_phase(self) -> float:
        """Dll's live tracked code phase (chips); 0.0 while searching."""

    @property
    def code_rate(self) -> float:
        """Dll's tracked code rate; 1.0 while searching."""

    @property
    def lock(self) -> float:
        """MpskReceiver's carrier lock EMA; 0.0 while searching."""

    @property
    def norm_freq(self) -> float:
        """MpskReceiver's tracked carrier frequency; 0.0 while searching."""

    @property
    def settle_time(self) -> float:
        """Symbols a track emits before its demodulator has settled: where a
        steady-state measurement of a track's symbols may start.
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

    def __enter__(self) -> "DsssReceiver":
        """Enter a context manager, returning this object.

        Lets a DsssReceiver be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        DsssReceiver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the DsssReceiver.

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
class AsyncDsssReceiver:
    """Receive the CCSDS 415.1-B-1 link and read its frames:
    `AsyncDsssReceiver(code)` is the whole call.

    Every other argument changes something about that link: its rates, its
    carrier and Doppler, its frame, or how the receiver searches and lets go.
    The receiver starts out searching.

    The `refine_*` defaults are sized to close the specification's 4-5 dB, 500
    Hz/s combined scenario as they are; a power user can override each one.

    Three of them, `refine_design_margin_db`, `refine_zero_pad` and
    `refine_sequential`, are CarrierAcquisition's alone, and act only where the
    refine runs it: where the fine estimate is off, which is M other than 2 or
    a design with no dwell under the cap. With the fine estimate on they change
    nothing.

    The call runs the search and the fine estimate once each on zeros, so that
    the first use of their memory is paid here and not by the push that ends
    the first dwell or the one that starts tracking (doppler#4048). At the
    CCSDS 415.1-B-1 point that is about a fifth of the call: 47 ms with it and
    39 without at 2.2 GHz, 56 and 45 at 2.8 GHz, on one x86-64 machine (the
    benchmark's `create[...]` rows). To start over, reset() a receiver rather
    than create another. Where the fine estimate searches chirp rates, its run
    starts its threads (set_threads()); the search's starts none. Nothing a
    caller can read is changed by either.

    Parameters
    ----------
    code : NDArray[np.uint8]
        Spreading code, one 0/1 chip per element (0 -> +1, 1 -> -1 BPSK; only
        the low bit is used, so pass 0/1, not +/-1).
    chip_rate : float, default 0.0
        Chip rate, Hz. 0 takes the CCSDS 415.1-B-1 one, 31/21216 of
        carrier_freq_hz, and is refused without a carrier.
    symbol_rate : float, default DP_CCSDS_415_SYM_TEST
        Data-symbol rate, Hz: finite, > 0, at most `chip_rate`, and at most
        2^20 Dll partials per symbol at `segments`.
    sample_rate : float, default 0.0
        The rate of the samples pushed, Hz: any ratio to chip_rate of at least
        one. 0 is two samples a chip, or DP_CCSDS_415_FS where chip_rate is 0
        too. Refine and tracking run at this rate. The search runs at it too
        when one code period is a whole number of samples
        (dp_correlator_search_period()); a fractional period is resampled, for
        the search alone, to a power of two.
    m : int, default 2
        PSK order: 2 (BPSK). Any other is refused, and why names it: QPSK and
        8PSK are not supported yet (doppler#4159). For those, despread the
        signal and give the result to MpskReceiver, which decodes both.
    cn0_dbhz : float, default 0.0
        Design C/N0, dB-Hz; 0 is an Es/N0 of 4 dB at symbol_rate. It feeds BOTH
        the embedded search's own sizing AND (derated by
        `refine_design_margin_db`) CarrierAcquisition's `design_snr`, AND the
        fine estimate's dwell.
    pfa : float, default 1e-3
        Acquisition false-alarm target; default 1e-3. Also CarrierAcquisition's
        own `pfa`.
    pd : float, default 0.9
        Acquisition detection-probability target; default 0.9. Also
        CarrierAcquisition's own `pd`.
    doppler_uncertainty : float, default DP_CCSDS_415_SPAN_HZ
        One-sided Doppler search half-range, Hz; default 100.0.
    segments : int, default 4
        Live-tracking Dll's own segments; default 4.
    sps : int, default 8
        MpskReceiver's samples/symbol; default 8.
    differential : int, default 0
        MpskReceiver's differential demap; default 0 (coherent). It acts in
        MpskReceiver's bits(), which this object does not offer, so steps()'
        symbols are the same either way (#2471).
    refine_max_error_db : float, default 0.5
        Max tolerable async-lookback correlation-power loss driving the
        refine-stage collection Dll's coherent-I&D window count via
        dp_dll_lookback_segments(). Oversampling the epoch is required for the
        asynchronous data: the residual carrier rides a ~symbol_rate-wide
        data-modulated spectrum, so segments>1 (the default yields 10) samples
        it above Nyquist; segments=1 undersamples and aliases it. Default 0.5.
    refine_samples_per_symbol : int, default 4
        With `refine_n_fft`, the refine's block, its unit of time:
        `refine_n_fft / refine_samples_per_symbol` symbols (16 by default, 5.33
        ms at 3 ksym/s). Also CarrierAcquisition's operating rate, this *
        symbol_rate; default 4.
    refine_design_margin_db : float, default 14.0
        Fine estimate off only: derating of cn0_dbhz before
        CarrierAcquisition's design_snr; default 14.0.
    refine_n_fft : int, default 64
        With `refine_samples_per_symbol`, the refine's block. Also
        CarrierAcquisition's own block size; default 64.
    refine_zero_pad : int, default 8
        Fine estimate off only: CarrierAcquisition's own zero_pad; default 8.
    refine_sequential : bool, default False
        Fine estimate off only: CarrierAcquisition's sequential mode; default
        false -- its early per-block test fires on far too little averaging at
        the specification's Es/N0 floor (as few as 4 blocks, 150-200+ Hz off),
        so false waits the full design_snr-derived dwell.
    refine_max_n_blocks : int, default 100000
        Cap on the dwell, blocks, with either estimator (the fine estimate is
        off where its design needs more), and CarrierAcquisition's give-up cap
        in sequential mode; default 100000.
    carrier_freq_hz : float, default DP_CCSDS_415_FC_LO
        Nominal RF carrier frequency, Hz, enabling carrier->code aiding; 0.0
        (default) = off. When > 0, the coupled code-rate Doppler
        (carrier_offset/carrier_freq) is fed to the tracking Dll via
        dp_dll_set_rate_aid() so the code loop rides a dilated clock the
        discriminator alone can't pull in at low SNR. Set to the receiver's own
        downlink RF frequency for a physically-coupled Doppler capture.
        Coupled, it is above half the sample rate
        (dp_correlator_carrier_freq_ok()).
    fade_hold_s : float, default DP_CCSDS_415_FADE_HOLD_S
        Release rule: both lock flags down, continuously, for longer than this
        many seconds puts the receiver in the lost state (see get_lost()). Size
        it past the longest fade the link must ride. The clock also runs from
        the first tracking sample, when neither flag is up yet, so a hand-off
        that never locks is released too. Until the first lock the interval is
        longer by the symbols the symbol lock needs to declare
        (get_sym_lock_rule()'s run of blocks), so a short one still lets it,
        and a track that never locks is released that much later than this.
        Default 0.0 = never -- the exit is then reset().
    reacquire : bool, default True
        Release on symbol lock alone, and search again by itself. With it set,
        the release clock counts samples of tracking with the SYMBOL lock flag
        down (code lock is not consulted), and when it passes fade_hold_s the
        receiver resets itself to searching instead of entering lost: it never
        waits for reset(). A pool of receivers that are always online uses it.
        The clock runs from the first tracking sample, as above, so a track
        that never locks (a noise false alarm) is released too; size
        fade_hold_s past the loops' pull-in, or a slow lock is released before
        it comes. Requires a fade_hold_s of at least one input sample, since a
        release that never fires would never search again; a blob in the lost
        state is refused by set_state(). Default false: the release rule above.
    frame : Any, default dp_ccsds_415_frame_default ()
        What a frame of the signal looks like, or NULL for symbols only. The
        receiver copies it, and reads the frames out of its own symbols:
        frames(), frame_data() and fer(). The gap a frame opens with is code
        alone, and is used twice. It sets how deep the search goes:
        `code_only_epochs = floor(gap / symbol_rate * chip_rate / code_len) -
        1` (at least 1), and `coherent_bins = D`, at most `(code_only_epochs +
        1)/2`, rounded down to a 7-smooth length
        (dp_correlator_create_continuous()). And it gives the symbols their
        sign, as dp_async_dsss_receiver_configure_reference() does, where it is
        long enough to: they can turn over once, when the sign is decided, so
        read `polarity_known`. NULL, or a frame with no gap: D = 1, and the
        symbols' sign is not known.
    doppler_rate : float, default DP_CCSDS_415_R_ENV_HZ_S
        Doppler rate in Hz/s, >= 0 and finite, that the slow-time depth is
        bounded against: at most `f_epoch / sqrt(2 * doppler_rate)` epochs
        (dp_correlator_create_continuous()). Default 0: the window is the only
        bound. Above 0, with refine, it also makes the carrier loop third
        order, which follows a steady rate with no lag, and the refine searches
        the rate wherever the loop could not start without it. A faster carrier
        than this is outside what the receiver is built for. With no refine to
        start it, the loop is second order, and a rate steeper than
        dp_async_dsss_receiver_max_doppler_rate() is refused.
    refine : bool, default True
        Whether a seed refines its Doppler before tracking. True (the default):
        a seed enters refining, the residual is estimated over the refine's
        dwell, and tracking starts from the refined Doppler (the `refine_*`
        parameters). False: a seed builds the tracking chain at once, at the
        seed's own sample, from the seed's code phase and Doppler; the receiver
        goes from searching (or idle) to tracking and never reads refining, and
        the `refine_*` parameters are unused. The Doppler handed over is the
        search's: the block's mean, within one Doppler row of it, since the
        peak is one of the rows bracketing it and at a near tie noise decides
        which, not always the nearer one; so within a row plus `doppler_rate`
        times half the dwell (`coherent_bins` code periods) of the Doppler at
        the hand-over sample. Past half a row, the carrier loop meets it
        outside its budgeted edge, and its lock time is the pull-in's, not the
        budget's (the design page, §2.3). False is sized on the nearer row: it
        is accepted only while half the search's Doppler row, `chip_rate / (2 *
        code_len * coherent_bins)`, is inside the carrier loop's acquisition
        bound, DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ: that is `coherent_bins >=
        DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS(bn)`, with `bn` the receiver's
        carrier bandwidth (dp_async_dsss_receiver_carrier_bn()): 25 at 0.04, at
        any chip rate. A receiver configured outside it (a one-epoch search, D
        = 1, among them) is refused, and a blob in the refining state is
        refused by set_state(). The name is a placeholder
        (async-dsss-receiver.md §4.4).
    max_errors : int, default -1
        Leave it at -1. Most wrong bits a frame's marker may have and still be
        found; -1 works it out from the frame. dp_frame_reader_create()'s.
    target_errors : int, default DP_BER_TARGET_ERRORS
        Leave it at 0. Bad frames after which `enough` reads true; 0 is
        #DP_BER_TARGET_ERRORS.
    conf : float, default DP_BER_CONF
        Leave it at 0. Confidence of fer()'s interval; 0 is #DP_BER_CONF. With
        frame NULL, a value given for any of these three is refused.

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``AsyncDsssReceiver: refused: either the carrier
        lock cannot be sized at this cn0_dbhz (the design's update SNR, C/N0 x
        T, is too low for any count up to 10^7 updates to reach Pd 0.99 against
        Pfa 1e-3): raise cn0_dbhz; or a parameter is invalid (need a code of at
        least 2 chips, a finite chip_rate > 0, a finite symbol_rate > 0 and <=
        chip_rate, sample_rate >= chip_rate, m = 2 (BPSK), segments >= 1, sps
        >= 2, carrier_freq_hz 0 or finite and above sample_rate / 2,
        fade_hold_s >= 0 (and at least one input sample with reacquire),
        refine_samples_per_symbol >= 1, refine_n_fft >= 1, refine_zero_pad >=
        1, a symbol of at most 2^20 Dll partials, segments * chip_rate /
        (code_len * symbol_rate) <= 1048576; and for the searcher a finite
        cn0_dbhz whose update SNR over a code period is finite and positive
        with a carrier bandwidth the loop filter accepts, 0 < pfa < 1, 0 < pd <
        1, a finite doppler_uncertainty >= 0; refine false needs a search at
        least 1 / bn code periods deep, bn the carrier loop's (about 101 / 135
        at the 415.1-B-1 floor); a symbol of at least a code period; with
        refine, a fine hand-over whose estimate is within
        DP_ASYNC_DSSS_RX_FINE_MAX_POINTS: another sample_rate or a larger
        refine_max_error_db gives it fewer sums a code period)`` when it gives
        none.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import AsyncDsssReceiver
    >>> from doppler.wfm import Gold
    >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
    >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
    ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
    ...                        frame=None)
    >>> (rx.tracking, rx.refining, rx.lost)       # searching
    (0, 0, 0)

    With `refine` false a seed goes straight to tracking; that needs a
    search at least 1 / bn code periods deep (bn the carrier loop's;
    DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS), here from a frame that opens with
    270 symbols, 0.1 s, of code alone:

    >>> from doppler.wfm import Ccsds415Frame
    >>> fast = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
    ...                          sample_rate=6.138e6, doppler_uncertainty=500.0,
    ...                          frame=Ccsds415Frame(gap_sym=270),
    ...                          refine=False)
    >>> fast.coherent_bins
    150
    >>> fast.seed(chip_phase=512.25, doppler_hz_est=-150.0, cn0_dbhz_est=48.0)
    >>> (fast.tracking, fast.refining, fast.doppler_hz)
    (1, 0, -150.0)
    >>> try:                                       # one epoch deep: refused
    ...     AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
    ...                       sample_rate=6.138e6, frame=None, refine=False)
    ... except ValueError:
    ...     print("refused")
    refused

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        chip_rate: float = 0.0,
        symbol_rate: float = ...,
        sample_rate: float = 0.0,
        m: int = 2,
        cn0_dbhz: float = 0.0,
        pfa: float = 1e-3,
        pd: float = 0.9,
        doppler_uncertainty: float = ...,
        segments: int = 4,
        sps: int = 8,
        differential: int = 0,
        refine_max_error_db: float = 0.5,
        refine_samples_per_symbol: int = 4,
        refine_design_margin_db: float = 14.0,
        refine_n_fft: int = 64,
        refine_zero_pad: int = 8,
        refine_sequential: bool = False,
        refine_max_n_blocks: int = 100000,
        carrier_freq_hz: float = ...,
        fade_hold_s: float = ...,
        reacquire: bool = True,
        frame: object | None = ...,
        doppler_rate: float = ...,
        refine: bool = True,
        max_errors: int = -1,
        target_errors: int = ...,
        conf: float = ...,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Stream raw cf32 samples; emit demodulated symbols once tracking.

        **No symbol is dropped** while the code loop stays within its rate
        headroom (dp_dll_steps_max_out(): twice nominal); a loop past it, as
        one acquiring can be, drops partials inside the Dll, before they reach
        this receiver. Symbols held by an earlier call are delivered first, in
        order. A call consumes its input only when nothing stays held after
        that and its symbols fit: `P(x_len)` (see
        dp_async_dsss_receiver_steps_max_out()) is at most the room left in out
        plus the store, which holds what one call of a code period can produce.
        What does not fit in out is held for the next call. A call that cannot
        consume returns what it delivered and takes nothing:
        dp_async_dsss_receiver_get_consumed() reads 0, and the caller calls
        again with the same x. A C caller that sizes out below
        dp_async_dsss_receiver_steps_max_out() for a call longer than a code
        period meets this every time, so it must check consumed() or size out
        from that function, as the Python binding does.

        Drives the state machine. It emits nothing while searching or refining
        (an empty return is normal, not an error): a hit seeds the refine
        chain, which sharpens the coarse Doppler estimate, and only once it has
        decided is the live tracking chain built and demodulation begins. A hit
        inside a call hands the rest of the call straight to the refine chain,
        so no sample is dropped there; at the refine's end, what the refine did
        not consume of the last call goes on to the live chain. Accepts any
        block size; state carries across calls, so a capture can be fed in
        frames of any length with no seam. Lost (after the release rule fires)
        consumes the samples and emit nothing, so the feeding loop is the same
        in every state; while tracking, the release clock runs on the two lock
        flags after every code period, or on the symbol lock flag alone with
        `reacquire` (see `fade_hold_s`). A release inside a call hands the rest
        of the call to the search, so nothing depends on how the input is cut
        into calls. Tracking emits symbols whether or not they are data: a
        noise false alarm can reach tracking and emit until the release rule
        lets it go -- or, at the default fade_hold_s of 0, until reset() -- and
        symbol lock (`symbol_locked`) is what says the symbols are a signal's,
        so read it rather than the count (#2439). Under the specification's
        coupled offset + 500 Hz/s Doppler ramp the pre-despread carrier loop
        removes the full carrier dynamics before the code loop, so the
        recovered constellation lands cleanly on the BPSK real axis.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.complex64] | None
            Output symbols; caller provides max_out capacity.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written: held ones first, then this call's; 0
            while searching, refining or lost with nothing held, or before a
            full symbol's worth of input.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> sf, chip, sym, spc = 1023, 3.069e6, 2700.0, 2
        >>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym
        >>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)
        >>> csign = np.where(code & 1, -1.0, 1.0)
        >>> rng = np.random.default_rng(21)
        >>> n = int(600 * tsym) + 4 * te            # 600 async BPSK symbols
        >>> idx = np.arange(n)
        >>> data = (rng.integers(0, 2, 604) * 2 - 1).astype(float)
        >>> si = np.clip((idx / tsym).astype(int), 0, 603)
        >>> t = idx / fs

        DSSS chips on a carrier sweeping at 500 Hz/s — the ramp the async
        receiver has to track:

        >>> sig = (data[si] * csign[(idx // spc) % sf]
        ...        * np.exp(1j * 2 * np.pi * 0.5 * 500.0 * t * t))
        >>> cn0 = 20.0 + 10 * np.log10(sym)         # Es/N0 = 20 dB
        >>> sigma = np.sqrt(fs / 10 ** (cn0 / 10))
        >>> pre = 5 * te                            # noise-only lead-in
        >>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)
        ...          + 1j * rng.standard_normal(pre + n))
        >>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)
        ...      + noise.astype(np.complex64))
        >>> rx = AsyncDsssReceiver(
        ...     code, chip_rate=chip, symbol_rate=sym, sample_rate=fs,
        ...     cn0_dbhz=cn0, doppler_uncertainty=500.0, frame=None)
        >>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]
        >>> syms = np.concatenate([s for s in syms if len(s)])
        >>> rx.tracking                  # searched, refined, now tracking
        1
        >>> len(syms) > 300              # symbols recovered under the ramp
        True

        Nearly all the energy lands on I, so the BPSK phase is resolved:

        >>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))
        True

        """

    def steps_max_out(self, x_len: int, /) -> int:
        """The capacity that lets the next steps() call on x_len samples
        deliver everything it can: the symbols held, plus the most the call can
        produce.

        Sized to this, a call never holds and never refuses its input
        (dp_async_dsss_receiver_steps()), which is how the Python binding calls
        it. The most a call can produce, `P(x_len)`, is bounded by the chain's
        structure, not by the nominal rate:

        - the call runs at most `x_len + H` samples through the tracking chain,
          `H = max(tsamps - 1, refine_hist_cap, srch_hist_cap)`: the carry, or
          at a hand-over the refine ring's tail or the search history's;
        - the live Dll emits at most dp_dll_steps_max_out() of them, its own
          bound, which carries its rate headroom;
        - the RateConverter emits at most `ceil(ratio x n) + 1` of `n` partials
          (`ratio = sps x symbol_rate / (segments x chip_rate / code_len)`,
          fixed by configuration), and MpskReceiver at most one symbol per
          input;
        - a hand-over restarts the Dll and the RateConverter with fresh phases,
          one more close and one more output: `ceil(segments x ratio) + 1`. A
          call holds at most `N` of them: one, and with `reacquire` one more
          for every `fade_hold_s` the call is long, since a signal handed over
          inside the call is let go only past that.

        So `P(x_len) = ceil(ratio x dp_dll_steps_max_out(dll, x_len + H)) + 1 +
        N x (ceil(segments x ratio) + 1)`. It is 0 in a state that cannot reach
        the chain within a call: a search-only receiver
        (dp_async_dsss_receiver_set_search_only()) reports its hits and never
        seeds, a pooled receiver waits idle for a seed given between calls, and
        lost leaves only through reset(); so such a receiver consumes into any
        out, 0 included. A Debug build holds the bound to the chain: a call
        that produces more than it aborts (#2469).

        So it grows with the call: with its samples, and with `reacquire` by
        one hand-over's few symbols for each `fade_hold_s`. Ask again before a
        longer call; the answer for one length holds for every shorter one.

        Parameters
        ----------
        x_len : int
            Input samples the call will be given.

        Returns
        -------
        int
            Held symbols plus `P(x_len)`; SIZE_MAX if that overflows.
        """

    def frames(
        self,
        count: int = 1,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """The good frames that ended in the last steps() call, one row each.

        The rows are FrameReader's, with one difference: `at` is the input
        sample the frame's marker begins at, counted from the first sample the
        receiver was given. It is counted back from the frame's last symbol and
        is as good as the timing loop: a small part of a symbol, more in a
        frame that arrives while the loop is still pulling in.

        A frame is given out by the call that brings its last symbol, whole and
        checked, whatever the calls were cut into, and also when steps() still
        holds that symbol because out was full. Frames are read from the first
        tracked symbol on: `locked` does not have to be up.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[Any] | None
            Receives the rows.

        Returns
        -------
        NDArray[Any]
            Rows written, 0 for a receiver with no frame. They are valid until
            the next steps(), reset() or set_state().

            One row per `dp_frame_reader_row_t` record, with fields:

            at : int
                the marker's first bit, counted from creation or reset()
            n_bits : int
                bits in the frame as described, the fields ahead of the marker included
            data_bits : int
                bits in its data field, 0 without one
            checked : int
                stages undone, as FrameCheck has it
            units : int
                checks made: one a CRC, one a codeword; 0 when nothing in the frame can be checked
            ok : int
                checks that came out good
            corrected : int
                codewords that needed and received repair
            symbols : int
                symbol errors repaired: margin being spent
            inverted : int
                the stream was complemented there
            passed : int
                1 when its check passed; 0 when it has none

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> f = rx.frames()
        >>> f["data_bits"].tolist()
        [16, 16, 16]
        >>> np.round(np.diff(f["at"]) * 3000 / fs).tolist()    # in symbols
        [491.0, 491.0]

        """

    def frames_max_out(self) -> int:
        """Rows dp_async_dsss_receiver_frames() has ready.

        Returns
        -------
        int
            The number of rows.
        """

    def frame_data(
        self,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """A frame's payload: the bits of its data field, decoded.

        Parameters
        ----------
        i : int
            The frame's row in dp_async_dsss_receiver_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: the last steps() gave out no such
            frame, the receiver has no frame or its frame no data field, or out
            is too short.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_data
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> [np.packbits(rx.frame_data(i)).tobytes() for i in range(3)]
        [b'CD', b'EF', b'GH']

        """

    def frame_data_max_out(self) -> int:
        """Room for the data of any frame of the last steps(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def frame_bits(
        self,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """The whole frame, decoded, in the description's own layout.

        It is ready for the description's `read_field()`, and must not go
        through its `check()` or `deframe()` again. The bits ahead of the
        marker are the description's, not the signal's.

        Parameters
        ----------
        i : int
            The frame's row in dp_async_dsss_receiver_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: the last steps() gave out no such
            frame, the receiver has no frame, or out is too short.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_bits
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> frame.read_field(rx.frame_bits(0), "scid")
        42

        """

    def frame_bits_max_out(self) -> int:
        """Room for any whole frame of the last steps(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def end(self) -> None:
        """The recording is over: bring out what is still inside, and make
        good_frames, bad_frames and fer() final.

        A frame's last symbols are still in the receiver when its last sample
        has gone in. This brings them out, so read frames() once more after it:
        it has the frames that came out, as after steps(). A frame that failed
        its check waits in no count until no good one can cover its start; it
        counts as bad now. One the recording cut short is in no count: nobody
        can say whether it would have been good.

        The receiver then lets go of the signal, as when it is lost: it
        searches again, or with `reacquire` off stays lost until reset(), and
        the counts go on. The last symbols go to the frames only, not to the
        caller, and nothing of this is in the telemetry. When no signal is held
        there is nothing to bring out, and a search starts afresh.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> n = int(4 * frame.nbits / 3000 * fs)     # four frames, no more
        >>> _ = rx.steps(tx.steps(n))
        >>> len(rx.frames())
        2
        >>> rx.end()
        >>> np.packbits(rx.frame_data(0)).tobytes()  # the last one
        b'GH'
        >>> rx.good_frames, rx.bad_frames
        (3, 0)

        """

    def fer(self) -> RateInterval:
        """Frame error rate of the frames found, with its exact interval.

        dp_frame_reader_fer() over everything received since creation or the
        last reset(), across losses of signal. Frames whose marker was missed
        are not in it, so take it as a lower limit. A signal that is lost adds
        to it: the frame under way counts as bad.

        Returns
        -------
        RateInterval
            The rate with its interval; 0 to 1 while no frame was counted.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> r = rx.fer()
        >>> (r.errors, r.symbols)      # none bad of three
        (0, 3)

        """

    def seed(
        self,
        chip_phase: float,
        doppler_hz_est: float,
        cn0_dbhz_est: float,
    ) -> None:
        """Take a detection from outside and start refining from it.

        The hand-off of docs/design/async-dsss-receiver.md §2.2: the three
        numbers a searcher's hit carries that this receiver uses --
        `dp_correlator_handoff_t`'s `chip_phase`, `doppler_hz_est` and
        `cn0_dbhz_est` -- exactly as its own hit would have produced them
        (`steps()` calls this on its own hit). `chip_phase` is the code's
        instantaneous phase in chips, Dll's convention, at the FIRST sample of
        the next `steps()` call; dp_correlator_build_handoff() makes it from a
        hit's lag. The refine chain is restarted from the seed and the state
        becomes refining; the unconsumed tail is the caller's to feed.

        Accepted is not tracked: with the fine hand-over on, a seed that its
        check does not confirm is refused at the refine's decision, counted in
        status().refused_hits, and the receiver goes back to searching (idle,
        in a pool), where seed() is accepted again. A false alarm ends that
        way, and so does a signal that has gone. A real signal can too: the
        fine hand-over is designed to miss at most 1 -
        DP_ASYNC_DSSS_RX_FINE_P_HO of them at the design C/N0, and misses more
        below it. The search restarts at the sample tracking would have started
        from, and its first dwell at the next block boundary
        (dp_async_dsss_receiver_get_coherent_bins()); from there it is the
        search any receiver on that stream runs. What the refine used, and what
        lies before the boundary, is not searched. A caller that seeds from its
        own search watches for that state. An estimator's check can pass on
        noise, each at a rate designed to be the receiver's `pfa`; such a seed
        is tracked until the release rule frees the receiver. With `refine`
        false, or on a receiver with no fine hand-over (`m` other than 2), the
        seed is tracked without being confirmed.

        Refused (`DP_ERR_INVALID`, nothing changes) on a receiver that is not
        waiting for one -- refining, tracking or lost -- because "assigned
        once" is a property of the object, not of the caller's bookkeeping;
        `reset()` releases it. Accepted while searching: an outside hit simply
        beats the receiver's own. Also refused outside the seed domain,
        dp_async_dsss_receiver_seed_ok().

        Parameters
        ----------
        chip_phase : float
            Code phase at the next sample, chips, in `[0, code_len)`.
        doppler_hz_est : float
            Coarse Doppler estimate, Hz (the refine stage sharpens it).
        cn0_dbhz_est : float
            The hit's C/N0 estimate, dB-Hz; reported back by
            get_cn0_dbhz_est(), unchanged until reset().

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``seed refused: the receiver already holds an assignment (refining,
            tracking or lost -- reset() releases it), or chip_phase is outside
            [0, code_len), or doppler_hz_est is not finite and below
            sample_rate / 2 in magnitude``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,
        ...                        symbol_rate=2700.0, sample_rate=6.138e6,
        ...                        frame=None)
        >>> rx.seed(chip_phase=512.25, doppler_hz_est=-1500.0,
        ...         cn0_dbhz_est=48.0)
        >>> (rx.refining, rx.doppler_hz, rx.cn0_dbhz_est)
        (1, -1500.0, 48.0)

        Already assigned -- refused until reset():

        >>> rx.seed(0.0, 0.0, 48.0)      # doctest: +ELLIPSIS
        Traceback (most recent call last):
            ...
        ValueError: seed refused: ...
        >>> rx.reset()

        A chip phase must be inside the code, `[0, code_len)`:

        >>> rx.seed(1023.0, 0.0, 48.0)   # doctest: +ELLIPSIS
        Traceback (most recent call last):
            ...
        ValueError: seed refused: ...

        """

    def status(self) -> ReceiverStatus:
        """Read the status record, by value: the state; where the emitter is
        now (the live carrier), its chip phase, code rate and C/N0; the five
        lock flags with the symbol-lock metric and threshold; both carrier
        residuals; and the two clocks in input samples (since the state was
        entered; both flags down without a break).

        Cheap and allocation-free: every field is a read of live state. The
        one-at-a-time getters report the same fields, `doppler_hz` apart (see
        the record), and the three loop flags past `locked` are published here
        alone; this is the face a controller reads. No timestamp: the clocks
        are in input samples, and the holder, which owns the sample clock,
        stamps the record.

        Returns
        -------
        ReceiverStatus
            The record, by value.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,
        ...                        symbol_rate=2700.0, sample_rate=6.138e6,
        ...                        frame=None)
        >>> st = rx.status()
        >>> (st.state, st.doppler_hz, st.code_locked, st.locked)   # searching
        (0, 0.0, 0, 0)
        >>> (st.carrier_locked, st.demod_carrier_locked, st.sync_locked)
        (0, 0, 0)
        >>> rx.seed(chip_phase=100.0, doppler_hz_est=-250.0, cn0_dbhz_est=50.0)
        >>> st = rx.status()
        >>> (st.state, round(st.doppler_hz, 6), st.cn0_dbhz_est)  # refining
        (1, -250.0, 50.0)
        >>> _ = rx.steps(np.zeros(2046, np.complex64))
        >>> rx.status().state_samples                             # since seed
        2046

        """

    def configure_search_raw(self, doppler_bins: int, n_noncoh: int) -> None:
        """Pin the embedded search's grid directly. Forwards to
        `dp_correlator_configure_search_raw()` -- the escape hatch under this
        object's `symbol_rate`-driven auto-sizing, for a power user who wants a
        specific `(doppler_bins, n_noncoh)`. The pin replaces the whole
        auto-sized grid, the window-tiled search included. Only meaningful
        while searching; the search does not run again until the next
        `reset()`.

        Parameters
        ----------
        doppler_bins : int
            The coherent depth to pin, in `[1, reps]`: 1, as the receiver's
            continuous engine has `reps = 1`.
        n_noncoh : int
            Non-coherent looks accumulated per grid cell (1..256); more looks
            buys sensitivity at the cost of dwell, replacing the auto-sized
            count.

        Raises
        ------
        ValueError
            If the C call returns ``DP_ERR_INVALID``. The exception message is
            ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh
            in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks
            (n_noncoh > 1) need rate_hypotheses 1``.
        MemoryError
            If the C call returns ``DP_ERR_MEMORY``. The exception message is
            ``configure_search_raw: rebuilding the engine's grid could not
            allocate; the engine keeps its prior grid``.
        ValueError
            If the C call returns any other non-zero status. The exception
            message is ``configure_search_raw failed``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_search_raw(doppler_bins=1, n_noncoh=16)  # pin it
        >>> rx.refining                # still searching, on the pinned grid
        0

        """

    def set_refine_min_blocks(self, n_blocks: int) -> None:
        """Floor the refine's dwell at n_blocks, whatever the detection sizing
        asks (docs/design/async-dsss-receiver-measurements.md §12.16, #1265).

        A block is `refine_n_fft / refine_samples_per_symbol` symbols of time
        (16 by default, 5.33 ms at 3 ksym/s).

        With the fine estimate on, the dwell is that estimate's design or this
        floor, whichever is the longer, rounded up to whole code periods. At
        the CCSDS 415.1-B-1 point the design is 41 blocks at 2.2 GHz and 44 at
        2.8 GHz, so the default floor does nothing there. A longer floor waits
        longer; the estimate is still of the latest dwell the design asks for.

        With it off, CarrierAcquisition's dwell is sized for DETECTION at the
        derated C/N0 (`cn0_dbhz - refine_design_margin_db`), so it shortens as
        the C/N0 rises -- two blocks at 45 dB-Hz with the shipped margin --
        while the noise of the estimate it hands the tracking chain does not
        shorten with it: 210 Hz at two blocks against a chain that pulls in
        from a few hundred, so one hand-over in sixty landed outside and
        tracked the code with the carrier never locked. Seven blocks (the
        default and the floor dwell of
        docs/design/async-dsss-receiver-measurements.md §12.10) hold the
        estimate to 77 Hz.

        Applied to the next seed -- a receiver already refining keeps its
        dwell. A mutator's value, so it travels in the state blob (#2022).
        `n_blocks` of 0 removes the floor; the value is clamped by
        `refine_max_n_blocks` where that cap is lower.

        Parameters
        ----------
        n_blocks : int
            The floor, blocks.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_refine_min_blocks failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> rx.refine_min_blocks                     # the default floor
        7
        >>> rx.set_refine_min_blocks(12)
        >>> rx.refine_min_blocks
        12

        """

    def configure_reference(self, window_len: int) -> None:
        """Resolve the 180 degree ambiguity from a known code-only window.

        A frame opens with `window_len` code-only symbols (the code alone, data
        bit 0), whose truth the receiver knows. The carrier can lock at either
        0 or pi, so the demodulated payload may arrive inverted. This finds the
        window in the output: the decisions of the most recent `min(window_len,
        126)` symbols are counted for transitions, and a count below the
        threshold sized by dp_det_transition_threshold() at a decision error of
        0.019 and a 5e-4 target declares a window. The polarity is the sign of
        the summed real parts over that same span, and the receiver's outputs
        from there on are multiplied by it. The window is data bit 0, which the
        library's 1 - 2b map reads +1, so a window that sums negative is an
        inverted lock. It is recomputed at every detection and held in between.
        Until the first one the outputs are unflipped. Losing the symbol lock
        starts the search for a window over
        (dp_async_dsss_receiver_get_polarity_known()).

        A decision is one output of the receiver, which emits one output per
        symbol.

        The bound. The receiver knows only "a data-free window of N symbols",
        so it cannot tell a code window from payload with the same run, and it
        does not try: any run of identical decisions at least `span` long is
        taken as a window. Three cases follow from that.

        - A run of zeros is harmless: it reads as the gap does, so the polarity
          it sets is the one the frame had.
        - A run of ones of at least `span` decisions inverts the output until
          the next window is declared.
        - Random payload has about half its pairs transitioning, far above the
          threshold, and never declares.

        The span is the design choice that sets how long a run it takes, so it
        is measured, not argued. Gating the declaration on the frame position
        was considered and refused: it needs the frame period, which varies
        with the data length and the user's framing, and it would tie the
        receiver to one frame layout.

        Parameters
        ----------
        window_len : int
            Code-only symbols at a frame's start: 0 switches the reference off
            (the default). Otherwise the window is refused when no transition
            count meets the target at its span, min(window_len, 126). Every
            window of 43 or more is taken, and 1 is always refused; the windows
            below 43 are the threshold's answer and are not a contract. The 415
            frame passes DP_CCSDS_415_CODE_ONLY_SYM (275).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_reference failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_reference(window_len=275)  # the 415 frame's window
        >>> rx.configure_reference(window_len=0)    # and off again

        """

    def configure_lock_raw(
        self,
        up_thresh: float,
        down_thresh: float,
        n_looks: int,
        alpha: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune the live-tracking Dll's code-lock detector directly.
        Forwards to `dp_dll_configure_lock_raw()` on the live tracking Dll (the
        one behind `get_code_locked()`), NOT the refine-stage collection Dll.
        It retunes the pass the receiver is in: every start of the chain (a
        seed, the hand-over, reset() or configure_chain_raw()) puts back the
        rule sized for the grid, so call it once tracking. The detector is the
        hysteretic lockdet over the DLL's per-N-look CFAR statistic — the
        levels and verify counts trade declare latency against false-alarm
        rate.

        The rule this replaces is sized when the chain is built, from rates the
        application chooses, by the detection module and not here: the
        non-coherent count by dp_det_n_noncoh() (at the detection and
        false-alarm probabilities, and the design C/N0) and the drop count by
        dp_det_verify_count() (at its miss probability and false-drop budget),
        handed to dp_dll_configure_lock(). The values are set in
        adr_build_track_chain() (async_dsss_receiver_core.c); this header does
        not restate them.

        Parameters
        ----------
        up_thresh : float
            CFAR-statistic level to declare code lock (hit when the statistic
            exceeds it).
        down_thresh : float
            Level below which a look is a miss; choose <= up_thresh for level
            hysteresis.
        n_looks : int
            Looks per decision — the DLL's non-coherent integration depth
            feeding one statistic.
        alpha : float
            EMA smoothing coefficient on the lock statistic (0..1); smaller is
            smoother/slower.
        n_up : int
            Consecutive hits required to declare lock.
        n_down : int
            Consecutive misses required to drop lock.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_lock_raw(up_thresh=0.4, down_thresh=0.2, n_looks=20,
        ...                       alpha=0.1, n_up=5, n_down=3)
        >>> rx.tracking                       # undone at the next hand-over
        0

        """

    def configure_chain_raw(self, segments: int, sps: int, n: int) -> None:
        """Pin the live-tracking despread/resample/demod grid directly. The
        escape hatch for the composition-specific knob: `segments` (the live
        Dll's tracking parameter) and `sps`/`n` (MpskReceiver's samples and
        terminal outputs per symbol) are independently overridable, still
        bridged by a freshly-sized `RateConverter` and never coupled to each
        other. While searching/refining it re-pins the grid used to build the
        next tracking chain; once tracking it rebuilds `dll`/`rc`/`rx` in
        place, allocating every replacement before adopting it, and re-seeds
        the rebuilt chain from the carrier status() reports, so a retune keeps
        the signal it was tracking.

        The new grid is checked as create() checked the first, before anything
        is rebuilt, and refused with the receiver left on its prior grid: the
        Dll's domain at segments, sps >= 2, a symbol period of at most 2^20 Dll
        partials, which the Dll's aid would otherwise refuse mid-build
        (doppler#2103), and an n MpskReceiver would refuse (#2421). Still an
        abort: an allocation failure in the rebuild (doppler#2112).

        Parameters
        ----------
        segments : int
            Live-tracking Dll segments per code period.
        sps : int
            MpskReceiver samples per symbol (the resample target), >= 2.
        n : int
            MpskReceiver's terminal outputs per symbol (`m_out`): inside
            dp_ratesync_m_ok() (even, 2..8) and at most sps --
            dp_mpsk_rx_m_out_ok(), the rule create()'s own derived `n`
            satisfies, so get_n() always re-applies (doppler#2650). It need not
            divide sps.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_chain_raw failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_chain_raw(segments=6, sps=8, n=8)  # re-pin the chain
        >>> rx.segments                       # tracking grid updated in place
        6

        """

    def reset(self) -> None:
        """Return to the searching state. Resets the embedded search and
        restarts the refine-stage chain and the live tracking chain from their
        placeholder seed (phase 0, no Doppler). A receiver that has locked
        cannot be "reset back to tracking the same signal," only back to
        searching -- every object's reset() semantics in this codebase.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.reset()                 # abort any lock, hunt from scratch
        >>> (rx.tracking, rx.refining, rx.chip_phase)   # all cleared
        (0, 0, 0.0)

        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across the receiver's loops,
        and register the receiver's own lifecycle and symbol-lock decision.

        A record's sample is the input sample on which what it reports
        happened, whatever blocks the input came in; dp_tlm_set_now() gives a
        block's first sample its number. What is reported once a call is only
        the AGC of the demodulator, ".demod.agc.*", on the call's first sample.

        The receiver's status, under the prefix, once a code period of its
        nominal length, counted from its first sample, and again at each change
        of state, on the last sample before it. While it searches, a period is
        reported once no hit can reach back to it, so up to a push or two after
        its samples went in, and with its own sample all the same:

        - "<prefix>.state" -- the state on that sample, the DP_ASYNC_DSSS_RX_*
          value: 0 searching, 1 refining, 2 tracking, 3 idle (a pooled receiver
          holding nothing), 4 lost (status().state);
        - "<prefix>.handover_hz" -- the Doppler the chain was built from, Hz
          (dp_async_dsss_receiver_get_doppler_hz()): 0 before a seed, the
          seed's while refining, the refined value from the hand-over on, and 0
          again after a refused hand-over or a reset(), which return the
          receiver to searching (idle in a pool). A record is a float, so it
          resolves about 0.5 Hz near 5 MHz. Not the live carrier:
          status().doppler_hz reads that, and ".car.freq" and ".car.nco" are
          the carrier loop's own view of it, in cycles a sample at the input
          rate, so times chip_rate * spc for Hz;
        - "<prefix>.refused" -- the hits refused as seeds and the seeds the
          refine declined, so far (status().refused_hits);
        - "<prefix>.ho_src" -- which estimate the live chain was built from, a
          DP_ASYNC_DSSS_RX_HO_* value (0 none since the seed, 1 the seed's, 2
          CarrierAcquisition's, 3 the fine estimate's);
        - "<prefix>.ref_fine.hz", ".snr_db", ".thr_db", ".n" -- the fine
          hand-over's estimate (Hz, against the seed), its peak-to-mean, the
          threshold that is checked against and how many sums it was made of,
          once at the refine's decision, whether or not the check passed;
        - "<prefix>.acq.fill" -- how much of the search's current dwell is in,
          0 to 1, while searching: it falls back when a dwell is decided, which
          is when the ".acq" records come;
        - "<prefix>.cn0" -- the C/N0 while tracking, dB-Hz, once per decision
          of the code lock, on the sample that closed the code period it was
          made in. It is "<prefix>.code.lock" in dB-Hz and not a second
          reading: the two rise and fall together. dp_dll_get_sample_snr() is
          the ratio, with its spread, and dp_det_snr_to_cn0() puts it over the
          sample rate. It is the signal as despread, so it goes down with a
          fade and through a coast; an estimate of 1 Hz or less, which noise
          alone gives about half the time, reads 0. The seed's own estimate is
          in status().cn0_dbhz_est;
        - "<prefix>.phase.car" -- the pre-despread carrier NCO's phase on the
          record's sample, cycles in [0, 1), exact: the loop steers only at a
          period's end. Only while tracking;
        - "<prefix>.phase.code" -- the code NCO's prompt phase on the record's
          sample, chips, exact to within a code-loop update inside the period.
          Only while tracking. It is the code NCO's word, the START of a
          sample's dwell; the Dll takes its prompt at the dwell's CENTRE, half
          an increment later (dp_dll_tap_base(), dp_nco_dwell_center(): the
          zero-order-hold rule). So a prompt on the continuous code phase reads
          here half a sample BEFORE it (0.5 chip_rate / fs chips), with no
          correlation lost -- measured in the pull-in captures, -0.186 chip at
          2.69 samples a chip (0.500 sample) and -0.148 at 3.42 (0.505).

        A caller who knows the transmitted carrier and code phase on that
        sample subtracts the two phases for the loops' true errors -- the
        stress the discriminator outputs ".car.e" and ".code.e" only estimate.

        The axis every stage shares is the code epoch:

        - "<prefix>.epoch.n" -- the number of each code period, from the first
        sample after the attach, on the sample that closed it. While the
        receiver searches the count runs on the nominal period; while it
        refines or tracks each close is where the running despreader's code NCO
        wrapped, so the number follows the emitter's code, Doppler and all. A
        number is the distance from the last placed close in nominal periods,
        not one more than the last: where a despreader starts, at a seed and at
        a hand-over, it can skip one, and at a hand-over repeat one. A close
        that cannot be placed (the hand-over moved the code across its wrap)
        takes the next number. The count starts over at an attach, a reset()
        and a set_state(), and is not in the blob. A record is a float, so the
        number is exact to 2^24, over an hour at 4,000 epochs a second.

        Every other record is the same with and without a set_state() in
        between, when the telemetry is attached before it, but for one: a
        reset(), a pool's included, or a seed() of the caller's own is not told
        when the state was taken before the next sample. The next code period's
        status has the new state, and ".polarity_known" goes without its 0. A
        seed a pool gave is told, but not the reset() it may have given the
        same receiver just before.

        A record belongs to the first epoch that closes on its sample or later.
        The code loop's are on the sample that closes one; a symbol,
        asynchronous to the code, is on the sample of the partial sum it came
        out with. That is when the receiver finished it, on the grid of its
        partials, each a code period / `segments` long, and not the sample it
        was sent on: it was sent earlier, by the filters' delay.

        While the receiver refines, once a sum and in order:

        - "<prefix>.ref_fine.i" and ".ref_fine.q" -- the despread sums the fine
          estimate is made from, before they are squared, in units of the
          refine Dll's running output level. An epoch has as many as the fine
          design chose (dp_async_dsss_receiver_fine_t::k), each the mean of an
          equal share of the refine Dll's segments, and the k-th record in the
          epoch's group is sum k: Ccsds415Receiver has 5, each the mean of 2 of
          its 10 segments. A dwell longer than the estimate keeps
          (".ref_fine.n") used its last ones;
        - "<prefix>.ref_fine.fill" -- how much of the refine's dwell is in, 0
          to 1, once an epoch.

        Each loop reports under the prefix, at its own update rate:

        - "<prefix>.car" -- the chip-domain carrier loop
          (dp_carrier_nda_set_telemetry(): ".lock", ".e", ".freq", ".locked",
          ".nco"; ".e" is the raw discriminator, slope 2, so twice the phase
          error in radians near lock, and ".lock" the last block's ratio of
          sums), once per carrier update: once a code period. While it coasts
          nothing is measured, and only ".freq" and ".locked" are reported,
          once a code period, each the value held;
        - "<prefix>.code" -- the code loop (dp_dll_set_telemetry(): ".e",
          ".rate", ".lock", ".locked", ".nco", the lock statistic's two terms
          ".prompt_amp" and ".offset_pwr", and the correlation beside the
          prompt, ".early" and ".late"), once per code period (with the symbol
          aid on, the last steer held);
        - "<prefix>.code.steer" -- the code loop's filter at each steer of the
          symbol aid (dp_dll_set_steer_telemetry(): ".e", ".prop", ".integ",
          ".ctrl", ".aid"), the loop's own cadence;
        - "<prefix>.demod" -- the symbol-domain demodulator
          (dp_mpsk_receiver_set_telemetry(): its lock, the symbols' phase error
          ".demod.car.e" and its flag ".demod.car.locked", its timing loop, the
          symbols, its AGC), once per recovered symbol (the AGC's pair once per
          gain update);
        - "<prefix>.acq" -- the acquisition engine
          (dp_correlator_set_telemetry()), once per decided dwell;
        - "<prefix>.rc" -- the rate converter between the code loop and the
          demodulator (dp_RateConverter_set_telemetry()). It reports only an
          AGC, and this receiver builds it without one, so it registers no
          probes;
        - "<prefix>.sym.lock" and "<prefix>.sym.locked" -- the receiver's own
          symbol-lock metric (dp_async_dsss_receiver_get_lock_metric()) and its
          decision (dp_async_dsss_receiver_get_symbol_locked()), the one its
          users act on, once per emitted symbol; "<prefix>.sym.num" and
          "<prefix>.sym.den", the two sums of the block now filling (0 at a
          block's end, when their ratio becomes ".sym.lock"), on the same
          symbols;
        - "<prefix>.despread.i" and ".despread.q" -- the despread signal while
          tracking, after the carrier is taken off and before the demodulator,
          in units of the code loop's running output level: the sums a code
          period that ".ref_fine.i" and ".q" are while refining, each the mean
          of an equal share of the loop's segments and on the sample that
          closed it; a segment each where the refine makes no such sums. A
          phase jump turns them, a residual carrier spins them, and data flips
          their sign. They go on through a coast;
        - "<prefix>.ref" -- CarrierAcquisition's
          (dp_carrier_acq_set_telemetry(): ".stat", ".thr", ".hz", ".n",
          ".ready"), once per tested block while refining: registered only on a
          receiver whose refine runs it, the fine estimate off.
        - "<prefix>.state", "<prefix>.handover_hz", "<prefix>.refused",
          "<prefix>.ho_src", "<prefix>.phase.car" and "<prefix>.phase.code" --
          the lifecycle (a dp_async_dsss_rx_state_t), the Doppler the chain was
          built from (Hz), the refused hits, the hand-over's source
          (DP_ASYNC_DSSS_RX_HO_*) and, while tracking, the loops' NCO phases
          (cycles, chips), with the status;
        - "<prefix>.had_lock", "<prefix>.coast" and "<prefix>.hold" -- the loop
          control the receiver decides once a code period from the code and
          symbol flags, each 0 or 1: whether both have been up together since
          the seed (from then on the loops coast rather than run free), whether
          this period coasts (both down: the carrier restored to its hold
          point's frequency, running on from the phase it has, the code loop
          dead-reckoning -- one decision drives both loops), and whether this
          period re-marked the code loop's hold point (both up; always 0 with
          carrier_freq_hz set, where the seed's stays; the carrier's moves
          whenever both are up); once per code period while tracking;
        - "<prefix>.polarity_known" -- whether the sign of the symbols is
          known, 0 or 1 (dp_async_dsss_receiver_get_polarity_known()), as each
          period begins; always 0 with the reference off; once per code period
          while tracking, and with the change of state after a reset();
        - "<prefix>.release" -- the release clock: how long both flags have
          been down (the symbol flag alone with reacquire), as a fraction of
          the hold time, so the receiver is released once it passes 1; 0 while
          a flag is up and when there is no release rule. With the status, and
          on the last sample of the code period that released it.

        The carrier and code loops report their filters two ways: ".car.freq"
        and ".code.rate" are the integrators, each loop's frequency memory,
        which a coast holds; ".car.nco" and ".code.nco" are the complete
        commands the NCOs run at, the proportional term (and the code loop's
        carrier aid) included. ".demod.sync.rate" is the timing loop's output,
        and ".e" is each discriminator's input to its filter.

        The attachment is a REQUEST kept on the receiver: a seed restarts the
        loops it holds, attached as they are, and a new grid's loops
        (configure_chain_raw()) are attached again under the same names (so the
        same probe ids). Records are therefore continuous across re-seeds, and
        a reset keeps the attachment too.

        Setup path, never hot; the context is borrowed and must outlive the
        attachment, and the receiver must step on one thread (SPSC rules in
        dp_tlm/dp_tlm_core.h). Passing NULL detaches every loop.

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix; NULL means "rx".
        decim : int, default 1
            Emit every decim-th event on each probe; >= 1.

        Raises
        ------
        MemoryError
            If the C call returns ``DP_ERR_MEMORY``. The exception message is
            ``set_telemetry: the attach could not allocate (its scratch
            context, or a loop's own); the receiver is unchanged``.
        ValueError
            If the C call returns any other non-zero status. The exception
            message is ``set_telemetry failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.telemetry import Telemetry
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> tlm = Telemetry(1 << 12)
        >>> rx.set_telemetry(tlm, "rx")
        >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.car",
        ...                                                    "rx.code")))
        ['rx.car.e', 'rx.car.freq', 'rx.car.freq_rate', 'rx.car.freq_rate_held', 'rx.car.lock', 'rx.car.locked', 'rx.car.nco', 'rx.code.e', 'rx.code.early', 'rx.code.late', 'rx.code.lock', 'rx.code.locked', 'rx.code.nco', 'rx.code.offset_pwr', 'rx.code.prompt_amp', 'rx.code.rate', 'rx.code.steer.aid', 'rx.code.steer.ctrl', 'rx.code.steer.e', 'rx.code.steer.integ', 'rx.code.steer.prop']
        >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.s", "rx.h",
        ...                                                    "rx.refu")))
        ['rx.had_lock', 'rx.handover_hz', 'rx.ho_src', 'rx.hold', 'rx.refused', 'rx.state', 'rx.sym.den', 'rx.sym.lock', 'rx.sym.locked', 'rx.sym.num']
        >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.p", "rx.cn")))
        ['rx.cn0', 'rx.phase.car', 'rx.phase.code', 'rx.polarity_known']
        >>> sorted(p for p in tlm.probe_names if p.startswith("rx.ref"))
        ['rx.ref_fine.fill', 'rx.ref_fine.hz', 'rx.ref_fine.i', 'rx.ref_fine.n', 'rx.ref_fine.q', 'rx.ref_fine.snr_db', 'rx.ref_fine.thr_db', 'rx.refused']
        >>> sorted(p for p in tlm.probe_names if p.startswith("rx.ep"))
        ['rx.epoch.n']
        >>> rx.set_telemetry(None, "rx")      # detach

        """

    def set_threads(self, n: int) -> None:
        """Set the workers the searcher fans its Doppler tiles across.

        Forwards to dp_correlator_set_threads() on the receiver's searcher, and
        at the hand-over to dp_ppe_set_threads() on the fine estimate. Where
        that searches chirp rates, create() has already started it at the
        default count; another count's threads start at the next hand-over.
        Both are bit-identical at every count, so this changes the cost of a
        steps() call and nothing about its output.

        A new receiver asks for four threads (DP_ASYNC_DSSS_RX_SEARCH_THREADS),
        or the online cores when there are fewer, so a searching receiver may
        keep up to four cores awake. The searcher's workers start at the first
        steps() call, so set to 1 before that it never starts any. The fine
        estimate's, where create() started them, stay idle until the next
        hand-over takes the new count. 0 asks for every online core.

        A pool that steps its receivers in parallel sets each one to 1. A
        mutator's value, so it travels in the state blob (#2022), in one place:
        the searcher's own blob, as the request, which
        dp_correlator_set_state() applies through dp_correlator_set_threads().
        A pool's 1 restores as 1 everywhere; a writer's 0 restores as 0, which
        the reader runs on its own online cores. The default travels as the
        count its writer asked for: a 2 from a two-core machine stays 2 on a
        larger one, and a 4 stays 4 on a smaller one, until this is called
        there. Setup path; not while another thread is inside steps().

        Parameters
        ----------
        n : int
            Thread count; 0 = online cores, 1 = serial.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_threads failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> 1 <= rx.threads <= 4     # the default
        True
        >>> rx.set_threads(1)
        >>> rx.threads
        1

        """

    def set_rank(self, rank: int) -> None:
        """Take the rank-th surviving peak of a dwell, not the strongest.

        The searcher reports up to DP_ASYNC_DSSS_RX_MAX_PEAKS peaks per dwell,
        strongest first. The receiver drops every peak within one chip
        (circularly) of a stronger one, so one signal's neighbouring cells hold
        one place; then every peak a stronger signal's own sidelobes could
        explain; then every peak within one chip of an excluded code phase
        (set_exclusions()). The survivors are ranked from 0. A dwell with no
        peak at this rank hands nothing off and the search goes on.

        The sidelobe rule, per cell: a strong signal's list also holds its
        code's Doppler-offset sidelobes, up to dp_correlator_dsl_db() below it
        and hundreds of chips from its phase (design acq-surface.md §8). A peak
        counts as a second signal only if its test_stat exceeds what the
        stronger signals' sidelobes can read AT ITS CELL by more than the
        detector's own gate (dp_correlator_gate_stat()). Each stronger signal
        reads its statistic on its own lag
        (dp_correlator_hit_t::test_stat_peak) times the code's cross-ambiguity
        from it to this cell (dp_correlator_sidelobe_ratio()), which reaches
        dp_correlator_dsl_db() only at the worst cells. The bound is the
        strongest of these; on a deep block (get_coherent_bins() > 1) it is the
        sum over the stronger signals on the peak's own Doppler row, modulo the
        epoch rate, when that is larger, since their fixed sidelobes can stack
        on one cell, and each is floored at dp_correlator_dsl_db() until a
        strong signal's data splatter is modelled (doppler#2730). So the range
        does not narrow with the number of signals on the air (doppler#2554),
        and a sidelobe passes only when the noise on it alone would have
        cleared the gate, the rate the search already runs at. A second signal
        is taken well past dp_correlator_dsl_db() below a stronger one at most
        cells: on a one-epoch search, measured, in every stream to 10 dB below
        and in a fifth of them at 20 dB (design async-dsss-receiver.md §7.2,
        the near-far limit). The model is one clean code period: when a data
        transition falls inside the stronger signal's epoch -- common, 55% of
        epochs at the specification's 1.8 epochs a symbol -- its sidelobes read
        far above it at some cells (20.4 dB at one, measured by
        native/validation/acq_emitter_floor.c), and only the gate stands
        between them and a false second signal. Over the operating range the
        gate held (the near-far sweep, data on both, took no sidelobe); past
        it, or on a one-epoch search of a much stronger signal, it is not
        bounded (doppler#2734). Searchers that share a stream and its block
        grid (get_coherent_bins()) and hold ranks 0..k-1 therefore take k
        different signals in one dwell. Takes effect at the next dwell. A
        mutator's value, so it travels in the state blob (#2022).

        Parameters
        ----------
        rank : int
            0 (the strongest, the default) to DP_ASYNC_DSSS_RX_MAX_PEAKS - 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``rank refused: it must be below DP_ASYNC_DSSS_RX_MAX_PEAKS (16),
            the peaks a dwell reports``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> rx.set_rank(1)
        >>> rx.rank
        1

        """

    def set_exclusions(self, phases: npt.NDArray[np.float64]) -> None:
        """Code phases the search must not take: signals another receiver
        already tracks.

        Replaces the list. A peak within one chip, circularly, of any of them
        is dropped from a dwell's list at any Doppler, before ranking
        (set_rank()). Phases are chips in status().chip_phase's convention, at
        the sample after the last one fed when they are set, and are folded
        into [0, code_len); a dwell decided calls later carries them from that
        sample to its own. An empty list (the default) excludes nothing. A
        tracking receiver is not affected: the list applies to its next search.
        A mutator's value, so it travels in the state blob (#2022).

        Parameters
        ----------
        phases : npt.NDArray[np.float64]
            Code phases, chips; finite. May be NULL when phases_len is 0.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``exclusions refused: every phase must be finite, and at most
            DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS (64) of them``, with the return
            code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> rx.set_exclusions(np.array([2.5, 9.0]))   # 9 folds to 2
        >>> rx.n_exclusions
        2

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the AsyncDsssReceiver has already been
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

        Raises ``RuntimeError`` if the AsyncDsssReceiver has already been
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
        ``RuntimeError`` if the AsyncDsssReceiver has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def good_frames(self) -> int:
        """Frames given out whose check passed."""

    @property
    def bad_frames(self) -> int:
        """Frames found whose check failed. One is counted once no good frame
        can cover its start: at most one longest frame after it.
        """

    @property
    def enough(self) -> int:
        """Non-zero once `target_errors` bad frames have been counted, enough
        for dp_async_dsss_receiver_fer() to be a good estimate.
        """

    @property
    def refine_min_blocks(self) -> int:
        """Floor on the refine's dwell, in blocks (default 7). The refine's
        detection sizing needs fewer blocks the higher the C/N0, but the
        estimate the carrier chain must pull in from does not sharpen with it
        (#1265). Set with set_refine_min_blocks(), which carries the
        measurement.
        """

    @property
    def threads(self) -> int:
        """Workers the searcher runs, the calling thread included; 1 = serial.
        At most four on a new receiver; set with
        dp_async_dsss_receiver_set_threads().
        """

    @property
    def consumed(self) -> int:
        """Inputs the last dp_async_dsss_receiver_steps() call took: its x_len,
        or 0 when it held its input back.
        """

    @property
    def window_len(self) -> int:
        """The code-only reference's window: the `window_len` the last
        dp_async_dsss_receiver_configure_reference() took, 0 when off.
        """

    @property
    def polarity_known(self) -> int:
        """Whether the sign of the outputs is known: a code-only window has
        been read since the symbol lock came up.
        """

    @property
    def polarity(self) -> int:
        """The polarity the outputs are flipped by: +1, or -1 when the window
        summed negative.
        """

    @property
    def rank(self) -> int:
        """Which surviving peak of a dwell the search takes; 0 = the strongest.
        Set with dp_async_dsss_receiver_set_rank().
        """

    @property
    def n_exclusions(self) -> int:
        """Code phases set_exclusions() holds."""

    @property
    def coherent_bins(self) -> int:
        """The searcher's slow-time depth D: epochs per coherent dwell."""

    @property
    def carrier_lock_n_noncoh(self) -> int:
        """The carrier lock's non-coherent count this receiver was built with,
        dp_async_dsss_receiver_carrier_lock_n_noncoh() at its `cn0_dbhz`.
        """

    @property
    def lifecycle(self) -> Literal["searching", "refining", "tracking", "idle", "lost"]:
        """Where the receiver is in its lifecycle, by name: `"searching"`,
        `"refining"`, `"tracking"`, `"idle"` (a pooled receiver with no search
        of its own, waiting for the pool's controller to seed it) or `"lost"`
        (released, waiting for `reset()`). The same state as `status().state`,
        which carries it as the C integer. With `reacquire` a release goes back
        to `"searching"`, or to `"idle"` when pooled, and never reads
        `"lost"`.
        """

    @property
    def tracking(self) -> int:
        """1 once the live tracking chain is built and demodulating; 0 in every
        other state.
        """

    @property
    def refining(self) -> int:
        """1 while refining: the carrier estimate's dwell; 0 in every other
        state.
        """

    @property
    def lost(self) -> int:
        """1 once the release rule has fired: both lock flags were down,
        continuously, for longer than `fade_hold_s` while tracking -- an
        emitter that left, or a seed that never locked. The loops have stopped
        and samples are consumed and discarded; the holder releases the
        assignment and calls reset(). 0 in every other state, and always 0 with
        `fade_hold_s = 0`.
        """

    @property
    def doppler_hz(self) -> float:
        """The HAND-OVER's Doppler, Hz: what the live chain was built from,
        frozen for the track's whole tenure -- the seed's while refining, the
        refine's estimate from the hand-over on. It does not follow the
        carrier: under a 400 Hz/s ramp it is 400 Hz stale a second later. Where
        the emitter is now is status().doppler_hz, a field of the same name
        with the other meaning.
        """

    @property
    def cn0_dbhz_est(self) -> float:
        """The seed's C/N0 estimate, dB-Hz, unchanged until reset()."""

    @property
    def segments(self) -> int:
        """The live-tracking Dll's partial correlations per code period."""

    @property
    def sps(self) -> int:
        """MpskReceiver's samples per symbol."""

    @property
    def n(self) -> int:
        """MpskReceiver's terminal outputs per symbol (even, 2..8)."""

    @property
    def chip_phase(self) -> float:
        """The code phase, chips, at the sample after the last one fed, in the
        Dll's instantaneous convention -- the mirror of
        dp_correlator_hit_t::code_phase's correlation-lag convention
        (dp_correlator_build_handoff()). Tracking, it is the live Dll's phase
        carried over the partial period the chain holds (it runs whole
        periods), so it names the same sample a search's picks are carried to
        at any sample rate (#3063). While refining there is no live Dll: it is
        the seed's phase advanced by the clock dilation since, the phase the
        hand-over starts the live chain from.
        """

    @property
    def code_rate(self) -> float:
        """The Dll's code rate, chips per nominal chip (~1.0 at lock), without
        the carrier aid; a coasting Dll reports its held rate.
        """

    @property
    def lock(self) -> float:
        """The carrier lock statistic of the MpskReceiver this receiver tracks
        with: the EMA of its M-th-power lock signal, near 1 when locked and
        near 0 on noise.
        """

    @property
    def locked(self) -> int:
        """A guide to the reliability of the delivered symbols: tracking, with
        all five lock flags up (code, carrier, demodulator carrier, symbol, and
        timing with its rate settled).
        """

    @property
    def symbol_locked(self) -> int:
        """The symbol lock's flag: get_lock_metric() over get_lock_threshold()
        for a run of blocks, and under it for another to drop
        (dp_async_dsss_receiver_get_sym_lock_rule() has both runs). The flag
        the release rule and a pool's holder act on.
        """

    @property
    def lock_metric(self) -> float:
        """Symbol-lock metric: the last whole block's sum of `I^2 - Q^2` over
        its sum of `I^2 + Q^2`, cos(2*phi) weighted by power (near +1 locked,
        near 0 on noise). Drives `symbol_locked`.
        """

    @property
    def lock_threshold(self) -> float:
        """The lock-metric threshold `symbol_locked` is declared strictly above
        and dropped under: the ratio noise passes once in 1 /
        DP_ASYNC_DSSS_RX_SYM_LOCK_PFA blocks, never over
        DP_ASYNC_DSSS_RX_LOCK_UP.
        """

    @property
    def car_last_error(self) -> float:
        """The pre-despread carrier loop's last phase error (rad): the residual
        carrier phase the loop (which de-rotates before the Dll) is not
        nulling, as its loop filter takes it -- carrier_nda's discriminator
        divided by its slope (dp_carrier_nda_loop_error()), so radians near
        lock. The ".car.e" probe is the raw discriminator, twice this.
        """

    @property
    def car_nco_freq(self) -> float:
        """The pre-despread carrier loop's output = NCO frequency command,
        cycles/sample of the front-end (chip_rate*spc) rate.
        """

    @property
    def mpsk_last_error(self) -> float:
        """The demodulator's carrier phase discriminator (rad): the phase left
        on the last symbol, which the pre-despread loop did not remove. No loop
        acts on it.
        """

    @property
    def code_locked(self) -> int:
        """Binary code-lock flag from the live tracking Dll's own
        verify-counted (pfa-tuned) lock detector — the fundamental DSSS "am I
        despreading" lock, de-chattered by up/down hysteresis.
        """

    @property
    def settle_time(self) -> float:
        """Symbols a track emits before its loops have settled: where a
        steady-state measurement of a track's symbols may start.
        """

    @property
    def chip_rate(self) -> float:
        """Chips a second the receiver was built for; worked out from the
        carrier where 0 was given.
        """

    @property
    def symbol_rate(self) -> float:
        """The constructor's `symbol_rate`."""

    @property
    def sample_rate(self) -> float:
        """Samples a second it is fed; worked out where 0 was given."""

    @property
    def m(self) -> int:
        """The constructor's `m`."""

    @property
    def cn0_dbhz(self) -> float:
        """Design C/N0, dB-Hz; worked out from symbol_rate where 0 was
        given.
        """

    @property
    def pfa(self) -> float:
        """The constructor's `pfa`."""

    @property
    def pd(self) -> float:
        """The constructor's `pd`."""

    @property
    def doppler_uncertainty(self) -> float:
        """The constructor's `doppler_uncertainty`."""

    @property
    def differential(self) -> int:
        """The constructor's `differential`."""

    @property
    def refine_max_error_db(self) -> float:
        """The constructor's `refine_max_error_db`."""

    @property
    def refine_samples_per_symbol(self) -> int:
        """The constructor's `refine_samples_per_symbol`."""

    @property
    def refine_design_margin_db(self) -> float:
        """The constructor's `refine_design_margin_db`."""

    @property
    def refine_n_fft(self) -> int:
        """The constructor's `refine_n_fft`."""

    @property
    def refine_zero_pad(self) -> int:
        """The constructor's `refine_zero_pad`."""

    @property
    def refine_sequential(self) -> bool:
        """The constructor's `refine_sequential`."""

    @property
    def refine_max_n_blocks(self) -> int:
        """The constructor's `refine_max_n_blocks`."""

    @property
    def carrier_freq_hz(self) -> float:
        """The constructor's `carrier_freq_hz`."""

    @property
    def reacquire(self) -> bool:
        """The constructor's `reacquire`."""

    @property
    def doppler_rate(self) -> float:
        """The constructor's `doppler_rate`."""

    @property
    def refine(self) -> bool:
        """The constructor's `refine`."""

    @property
    def fade_hold_s(self) -> float:
        """The hold time in force, seconds: `fade_hold_s`.

        Raises
        ------
        ValueError
            On assignment, if ``dp_async_dsss_receiver_set_fade_hold_s``
            refuses the value by returning non-zero. The exception message is
            ``fade_hold_s must be finite and >= 0, and at least one sample long
            with reacquire on``, with the return code appended.
        """
    @fade_hold_s.setter
    def fade_hold_s(self, value: float) -> None: ...
    @property
    def max_errors(self) -> int:
        """Wrong bits a frame's marker may have and still be found."""

    @property
    def target_errors(self) -> int:
        """Bad frames after which `enough` reads true."""

    @property
    def conf(self) -> float:
        """Confidence of fer()'s interval."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "AsyncDsssReceiver":
        """Enter a context manager, returning this object.

        Lets a AsyncDsssReceiver be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        AsyncDsssReceiver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the AsyncDsssReceiver.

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
class Ccsds415Receiver:
    """Receive the CCSDS 415.1-B-1 link and read its frames, with only the
    settings that link leaves open.

    It is built for the specification point: 3,000 symbols a second by default,
    a +/-1,500 Hz search, Doppler rate R_env, the code-only opening of a frame
    as the gap, and the chip rate the carrier sets. The carrier lock is
    designed at the Es/N0 4 dB floor whatever level the signal arrives at,
    since a receiver is built once, for its weakest signal. From when every
    lock flag is up and the polarity is declared, until a cycle or symbol slip,
    the bit error rate of its data symbols is within 1 dB of the BPSK bound
    Q(sqrt(2 Es/N0)): at 99% confidence at each of 2.2 and 2.8 GHz and Es/N0 4,
    5, 6 and 7 dB, with the carrier moving at R_env, in an 11 or 12 MSa/s
    capture; at another rate it is not measured. The code-only opening of a
    frame, which reads closer to the bound, is not counted. How often and how
    soon it locks, and how often it slips, are no part of that figure. Every
    method is AsyncDsssReceiver's, and the numbers are
    doppler/ccsds/ccsds_415.h's.

    It is the `Ccsds415Receiver` view: dp_async_dsss_receiver_create() with the
    arguments dp_ccsds_415_rx() fills, the one table of them, its chip rate
    dp_ccsds_415_chip_rate() at carrier_freq_hz. It is the receiver the
    harnesses measure at this point
    (docs/design/async-dsss-receiver-measurements.md), the loss by
    `validate_async_dsss_receiver_ber`.

    Parameters
    ----------
    code : NDArray[np.uint8]
        The mission's spreading code, one chip a byte (0/1): 1,023 chips.
    carrier_freq_hz : float, default DP_CCSDS_415_FC_LO
        The carrier, F_fwd, Hz: 2.2e9 to 2.8e9 at the point. It sets the chip
        rate (F_fwd x 31 / 21216). Built from about 2.1004 GHz
        (DP_CCSDS_415_RX_FC_MIN) at 3,000 symbols a second to where the chip
        rate reaches sample_rate, about 7.528 GHz at 11 MSa/s.
    fade_hold_s : float, default DP_CCSDS_415_FADE_HOLD_S
        How long to hold on when the signal disappears, in seconds: 0.3 by
        default. After that the receiver lets go and searches again. 0 never
        lets go.
    refine : bool, default True
        The refine stage on (true) or off.
    sample_rate : float, default DP_CCSDS_415_FS
        The rate of the samples steps() is fed, complex samples a second. The
        error rate is measured at 11 and 12 MSa/s.
    precompensated : bool, default True
        The transmitter takes the pass's Doppler out (true). False builds for
        the whole Doppler of a pass from 350 km up, 25.51 ppm of the carrier
        moving 0.607 ppm a second, with no oscillator error in it.
    symbol_rate : float, default DP_CCSDS_415_SYM_TEST
        Data symbols a second: 3,000, the rate the point is tested at, by
        default. It sets the design C/N0, 4 dB of Es/N0 at this rate. With
        refine on and a pre-compensated signal it takes about 300 to 3,100 at
        2.2 GHz and 350 to 3,950 at 2.8 GHz; without either the least is
        higher.
    frame : Any, default dp_ccsds_415_frame_default ()
        What a frame of the signal looks like, a FrameDesc. The default is
        Ccsds415Frame(), one period of the point. None reads no frames, and
        leaves the symbols' sign unknown.
    max_errors : int, default -1
        Leave it alone. Most wrong bits a frame's marker may have and still be
        found; -1 works it out from the frame.
    target_errors : int, default DP_BER_TARGET_ERRORS
        Leave it alone. Bad frames after which enough reads true.
    conf : float, default DP_BER_CONF
        Leave it alone. Confidence of fer()'s interval.

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``Ccsds415Receiver: refused (dp_ccsds_415_rx
        names the cause)`` when it gives none.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import Ccsds415Receiver
    >>> from doppler.wfm import Gold
    >>> code = np.asarray(Gold().generate(1023), np.uint8)
    >>> rx = Ccsds415Receiver(code, carrier_freq_hz=2.2e9)
    >>> Ccsds415Receiver(code[:511])
    Traceback (most recent call last):
    ...
    ValueError: the code must be 1,023 chips: the point's Gold code ...

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        carrier_freq_hz: float = ...,
        fade_hold_s: float = ...,
        refine: bool = True,
        sample_rate: float = ...,
        precompensated: bool = True,
        symbol_rate: float = ...,
        frame: object | None = ...,
        max_errors: int = -1,
        target_errors: int = ...,
        conf: float = ...,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Stream raw cf32 samples; emit demodulated symbols once tracking.

        **No symbol is dropped** while the code loop stays within its rate
        headroom (dp_dll_steps_max_out(): twice nominal); a loop past it, as
        one acquiring can be, drops partials inside the Dll, before they reach
        this receiver. Symbols held by an earlier call are delivered first, in
        order. A call consumes its input only when nothing stays held after
        that and its symbols fit: `P(x_len)` (see
        dp_async_dsss_receiver_steps_max_out()) is at most the room left in out
        plus the store, which holds what one call of a code period can produce.
        What does not fit in out is held for the next call. A call that cannot
        consume returns what it delivered and takes nothing:
        dp_async_dsss_receiver_get_consumed() reads 0, and the caller calls
        again with the same x. A C caller that sizes out below
        dp_async_dsss_receiver_steps_max_out() for a call longer than a code
        period meets this every time, so it must check consumed() or size out
        from that function, as the Python binding does.

        Drives the state machine. It emits nothing while searching or refining
        (an empty return is normal, not an error): a hit seeds the refine
        chain, which sharpens the coarse Doppler estimate, and only once it has
        decided is the live tracking chain built and demodulation begins. A hit
        inside a call hands the rest of the call straight to the refine chain,
        so no sample is dropped there; at the refine's end, what the refine did
        not consume of the last call goes on to the live chain. Accepts any
        block size; state carries across calls, so a capture can be fed in
        frames of any length with no seam. Lost (after the release rule fires)
        consumes the samples and emit nothing, so the feeding loop is the same
        in every state; while tracking, the release clock runs on the two lock
        flags after every code period, or on the symbol lock flag alone with
        `reacquire` (see `fade_hold_s`). A release inside a call hands the rest
        of the call to the search, so nothing depends on how the input is cut
        into calls. Tracking emits symbols whether or not they are data: a
        noise false alarm can reach tracking and emit until the release rule
        lets it go -- or, at the default fade_hold_s of 0, until reset() -- and
        symbol lock (`symbol_locked`) is what says the symbols are a signal's,
        so read it rather than the count (#2439). Under the specification's
        coupled offset + 500 Hz/s Doppler ramp the pre-despread carrier loop
        removes the full carrier dynamics before the code loop, so the
        recovered constellation lands cleanly on the BPSK real axis.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.complex64] | None
            Output symbols; caller provides max_out capacity.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written: held ones first, then this call's; 0
            while searching, refining or lost with nothing held, or before a
            full symbol's worth of input.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> sf, chip, sym, spc = 1023, 3.069e6, 2700.0, 2
        >>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym
        >>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)
        >>> csign = np.where(code & 1, -1.0, 1.0)
        >>> rng = np.random.default_rng(21)
        >>> n = int(600 * tsym) + 4 * te            # 600 async BPSK symbols
        >>> idx = np.arange(n)
        >>> data = (rng.integers(0, 2, 604) * 2 - 1).astype(float)
        >>> si = np.clip((idx / tsym).astype(int), 0, 603)
        >>> t = idx / fs

        DSSS chips on a carrier sweeping at 500 Hz/s — the ramp the async
        receiver has to track:

        >>> sig = (data[si] * csign[(idx // spc) % sf]
        ...        * np.exp(1j * 2 * np.pi * 0.5 * 500.0 * t * t))
        >>> cn0 = 20.0 + 10 * np.log10(sym)         # Es/N0 = 20 dB
        >>> sigma = np.sqrt(fs / 10 ** (cn0 / 10))
        >>> pre = 5 * te                            # noise-only lead-in
        >>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)
        ...          + 1j * rng.standard_normal(pre + n))
        >>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)
        ...      + noise.astype(np.complex64))
        >>> rx = AsyncDsssReceiver(
        ...     code, chip_rate=chip, symbol_rate=sym, sample_rate=fs,
        ...     cn0_dbhz=cn0, doppler_uncertainty=500.0, frame=None)
        >>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]
        >>> syms = np.concatenate([s for s in syms if len(s)])
        >>> rx.tracking                  # searched, refined, now tracking
        1
        >>> len(syms) > 300              # symbols recovered under the ramp
        True

        Nearly all the energy lands on I, so the BPSK phase is resolved:

        >>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))
        True

        """

    def steps_max_out(self, x_len: int, /) -> int:
        """The capacity that lets the next steps() call on x_len samples
        deliver everything it can: the symbols held, plus the most the call can
        produce.

        Sized to this, a call never holds and never refuses its input
        (dp_async_dsss_receiver_steps()), which is how the Python binding calls
        it. The most a call can produce, `P(x_len)`, is bounded by the chain's
        structure, not by the nominal rate:

        - the call runs at most `x_len + H` samples through the tracking chain,
          `H = max(tsamps - 1, refine_hist_cap, srch_hist_cap)`: the carry, or
          at a hand-over the refine ring's tail or the search history's;
        - the live Dll emits at most dp_dll_steps_max_out() of them, its own
          bound, which carries its rate headroom;
        - the RateConverter emits at most `ceil(ratio x n) + 1` of `n` partials
          (`ratio = sps x symbol_rate / (segments x chip_rate / code_len)`,
          fixed by configuration), and MpskReceiver at most one symbol per
          input;
        - a hand-over restarts the Dll and the RateConverter with fresh phases,
          one more close and one more output: `ceil(segments x ratio) + 1`. A
          call holds at most `N` of them: one, and with `reacquire` one more
          for every `fade_hold_s` the call is long, since a signal handed over
          inside the call is let go only past that.

        So `P(x_len) = ceil(ratio x dp_dll_steps_max_out(dll, x_len + H)) + 1 +
        N x (ceil(segments x ratio) + 1)`. It is 0 in a state that cannot reach
        the chain within a call: a search-only receiver
        (dp_async_dsss_receiver_set_search_only()) reports its hits and never
        seeds, a pooled receiver waits idle for a seed given between calls, and
        lost leaves only through reset(); so such a receiver consumes into any
        out, 0 included. A Debug build holds the bound to the chain: a call
        that produces more than it aborts (#2469).

        So it grows with the call: with its samples, and with `reacquire` by
        one hand-over's few symbols for each `fade_hold_s`. Ask again before a
        longer call; the answer for one length holds for every shorter one.

        Parameters
        ----------
        x_len : int
            Input samples the call will be given.

        Returns
        -------
        int
            Held symbols plus `P(x_len)`; SIZE_MAX if that overflows.
        """

    def frames(
        self,
        count: int = 1,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """The good frames that ended in the last steps() call, one row each.

        The rows are FrameReader's, with one difference: `at` is the input
        sample the frame's marker begins at, counted from the first sample the
        receiver was given. It is counted back from the frame's last symbol and
        is as good as the timing loop: a small part of a symbol, more in a
        frame that arrives while the loop is still pulling in.

        A frame is given out by the call that brings its last symbol, whole and
        checked, whatever the calls were cut into, and also when steps() still
        holds that symbol because out was full. Frames are read from the first
        tracked symbol on: `locked` does not have to be up.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[Any] | None
            Receives the rows.

        Returns
        -------
        NDArray[Any]
            Rows written, 0 for a receiver with no frame. They are valid until
            the next steps(), reset() or set_state().

            One row per `dp_frame_reader_row_t` record, with fields:

            at : int
                the marker's first bit, counted from creation or reset()
            n_bits : int
                bits in the frame as described, the fields ahead of the marker included
            data_bits : int
                bits in its data field, 0 without one
            checked : int
                stages undone, as FrameCheck has it
            units : int
                checks made: one a CRC, one a codeword; 0 when nothing in the frame can be checked
            ok : int
                checks that came out good
            corrected : int
                codewords that needed and received repair
            symbols : int
                symbol errors repaired: margin being spent
            inverted : int
                the stream was complemented there
            passed : int
                1 when its check passed; 0 when it has none

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> f = rx.frames()
        >>> f["data_bits"].tolist()
        [16, 16, 16]
        >>> np.round(np.diff(f["at"]) * 3000 / fs).tolist()    # in symbols
        [491.0, 491.0]

        """

    def frames_max_out(self) -> int:
        """Rows dp_async_dsss_receiver_frames() has ready.

        Returns
        -------
        int
            The number of rows.
        """

    def frame_data(
        self,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """A frame's payload: the bits of its data field, decoded.

        Parameters
        ----------
        i : int
            The frame's row in dp_async_dsss_receiver_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: the last steps() gave out no such
            frame, the receiver has no frame or its frame no data field, or out
            is too short.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_data
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> [np.packbits(rx.frame_data(i)).tobytes() for i in range(3)]
        [b'CD', b'EF', b'GH']

        """

    def frame_data_max_out(self) -> int:
        """Room for the data of any frame of the last steps(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def frame_bits(
        self,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """The whole frame, decoded, in the description's own layout.

        It is ready for the description's `read_field()`, and must not go
        through its `check()` or `deframe()` again. The bits ahead of the
        marker are the description's, not the signal's.

        Parameters
        ----------
        i : int
            The frame's row in dp_async_dsss_receiver_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: the last steps() gave out no such
            frame, the receiver has no frame, or out is too short.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_bits
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> frame.read_field(rx.frame_bits(0), "scid")
        42

        """

    def frame_bits_max_out(self) -> int:
        """Room for any whole frame of the last steps(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def end(self) -> None:
        """The recording is over: bring out what is still inside, and make
        good_frames, bad_frames and fer() final.

        A frame's last symbols are still in the receiver when its last sample
        has gone in. This brings them out, so read frames() once more after it:
        it has the frames that came out, as after steps(). A frame that failed
        its check waits in no count until no good one can cover its start; it
        counts as bad now. One the recording cut short is in no count: nobody
        can say whether it would have been good.

        The receiver then lets go of the signal, as when it is lost: it
        searches again, or with `reacquire` off stays lost until reset(), and
        the counts go on. The last symbols go to the frames only, not to the
        caller, and nothing of this is in the telemetry. When no signal is held
        there is nothing to bring out, and a search starts afresh.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> n = int(4 * frame.nbits / 3000 * fs)     # four frames, no more
        >>> _ = rx.steps(tx.steps(n))
        >>> len(rx.frames())
        2
        >>> rx.end()
        >>> np.packbits(rx.frame_data(0)).tobytes()  # the last one
        b'GH'
        >>> rx.good_frames, rx.bad_frames
        (3, 0)

        """

    def fer(self) -> RateInterval:
        """Frame error rate of the frames found, with its exact interval.

        dp_frame_reader_fer() over everything received since creation or the
        last reset(), across losses of signal. Frames whose marker was missed
        are not in it, so take it as a lower limit. A signal that is lost adds
        to it: the frame under way counts as bad.

        Returns
        -------
        RateInterval
            The rate with its interval; 0 to 1 while no frame was counted.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
        >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
        >>> r = rx.fer()
        >>> (r.errors, r.symbols)      # none bad of three
        (0, 3)

        """

    def seed(
        self,
        chip_phase: float,
        doppler_hz_est: float,
        cn0_dbhz_est: float,
    ) -> None:
        """Take a detection from outside and start refining from it.

        The hand-off of docs/design/async-dsss-receiver.md §2.2: the three
        numbers a searcher's hit carries that this receiver uses --
        `dp_correlator_handoff_t`'s `chip_phase`, `doppler_hz_est` and
        `cn0_dbhz_est` -- exactly as its own hit would have produced them
        (`steps()` calls this on its own hit). `chip_phase` is the code's
        instantaneous phase in chips, Dll's convention, at the FIRST sample of
        the next `steps()` call; dp_correlator_build_handoff() makes it from a
        hit's lag. The refine chain is restarted from the seed and the state
        becomes refining; the unconsumed tail is the caller's to feed.

        Accepted is not tracked: with the fine hand-over on, a seed that its
        check does not confirm is refused at the refine's decision, counted in
        status().refused_hits, and the receiver goes back to searching (idle,
        in a pool), where seed() is accepted again. A false alarm ends that
        way, and so does a signal that has gone. A real signal can too: the
        fine hand-over is designed to miss at most 1 -
        DP_ASYNC_DSSS_RX_FINE_P_HO of them at the design C/N0, and misses more
        below it. The search restarts at the sample tracking would have started
        from, and its first dwell at the next block boundary
        (dp_async_dsss_receiver_get_coherent_bins()); from there it is the
        search any receiver on that stream runs. What the refine used, and what
        lies before the boundary, is not searched. A caller that seeds from its
        own search watches for that state. An estimator's check can pass on
        noise, each at a rate designed to be the receiver's `pfa`; such a seed
        is tracked until the release rule frees the receiver. With `refine`
        false, or on a receiver with no fine hand-over (`m` other than 2), the
        seed is tracked without being confirmed.

        Refused (`DP_ERR_INVALID`, nothing changes) on a receiver that is not
        waiting for one -- refining, tracking or lost -- because "assigned
        once" is a property of the object, not of the caller's bookkeeping;
        `reset()` releases it. Accepted while searching: an outside hit simply
        beats the receiver's own. Also refused outside the seed domain,
        dp_async_dsss_receiver_seed_ok().

        Parameters
        ----------
        chip_phase : float
            Code phase at the next sample, chips, in `[0, code_len)`.
        doppler_hz_est : float
            Coarse Doppler estimate, Hz (the refine stage sharpens it).
        cn0_dbhz_est : float
            The hit's C/N0 estimate, dB-Hz; reported back by
            get_cn0_dbhz_est(), unchanged until reset().

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``seed refused: the receiver already holds an assignment (refining,
            tracking or lost -- reset() releases it), or chip_phase is outside
            [0, code_len), or doppler_hz_est is not finite and below
            sample_rate / 2 in magnitude``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,
        ...                        symbol_rate=2700.0, sample_rate=6.138e6,
        ...                        frame=None)
        >>> rx.seed(chip_phase=512.25, doppler_hz_est=-1500.0,
        ...         cn0_dbhz_est=48.0)
        >>> (rx.refining, rx.doppler_hz, rx.cn0_dbhz_est)
        (1, -1500.0, 48.0)

        Already assigned -- refused until reset():

        >>> rx.seed(0.0, 0.0, 48.0)      # doctest: +ELLIPSIS
        Traceback (most recent call last):
            ...
        ValueError: seed refused: ...
        >>> rx.reset()

        A chip phase must be inside the code, `[0, code_len)`:

        >>> rx.seed(1023.0, 0.0, 48.0)   # doctest: +ELLIPSIS
        Traceback (most recent call last):
            ...
        ValueError: seed refused: ...

        """

    def status(self) -> ReceiverStatus:
        """Read the status record, by value: the state; where the emitter is
        now (the live carrier), its chip phase, code rate and C/N0; the five
        lock flags with the symbol-lock metric and threshold; both carrier
        residuals; and the two clocks in input samples (since the state was
        entered; both flags down without a break).

        Cheap and allocation-free: every field is a read of live state. The
        one-at-a-time getters report the same fields, `doppler_hz` apart (see
        the record), and the three loop flags past `locked` are published here
        alone; this is the face a controller reads. No timestamp: the clocks
        are in input samples, and the holder, which owns the sample clock,
        stamps the record.

        Returns
        -------
        ReceiverStatus
            The record, by value.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,
        ...                        symbol_rate=2700.0, sample_rate=6.138e6,
        ...                        frame=None)
        >>> st = rx.status()
        >>> (st.state, st.doppler_hz, st.code_locked, st.locked)   # searching
        (0, 0.0, 0, 0)
        >>> (st.carrier_locked, st.demod_carrier_locked, st.sync_locked)
        (0, 0, 0)
        >>> rx.seed(chip_phase=100.0, doppler_hz_est=-250.0, cn0_dbhz_est=50.0)
        >>> st = rx.status()
        >>> (st.state, round(st.doppler_hz, 6), st.cn0_dbhz_est)  # refining
        (1, -250.0, 50.0)
        >>> _ = rx.steps(np.zeros(2046, np.complex64))
        >>> rx.status().state_samples                             # since seed
        2046

        """

    def configure_search_raw(self, doppler_bins: int, n_noncoh: int) -> None:
        """Pin the embedded search's grid directly. Forwards to
        `dp_correlator_configure_search_raw()` -- the escape hatch under this
        object's `symbol_rate`-driven auto-sizing, for a power user who wants a
        specific `(doppler_bins, n_noncoh)`. The pin replaces the whole
        auto-sized grid, the window-tiled search included. Only meaningful
        while searching; the search does not run again until the next
        `reset()`.

        Parameters
        ----------
        doppler_bins : int
            The coherent depth to pin, in `[1, reps]`: 1, as the receiver's
            continuous engine has `reps = 1`.
        n_noncoh : int
            Non-coherent looks accumulated per grid cell (1..256); more looks
            buys sensitivity at the cost of dwell, replacing the auto-sized
            count.

        Raises
        ------
        ValueError
            If the C call returns ``DP_ERR_INVALID``. The exception message is
            ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh
            in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks
            (n_noncoh > 1) need rate_hypotheses 1``.
        MemoryError
            If the C call returns ``DP_ERR_MEMORY``. The exception message is
            ``configure_search_raw: rebuilding the engine's grid could not
            allocate; the engine keeps its prior grid``.
        ValueError
            If the C call returns any other non-zero status. The exception
            message is ``configure_search_raw failed``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_search_raw(doppler_bins=1, n_noncoh=16)  # pin it
        >>> rx.refining                # still searching, on the pinned grid
        0

        """

    def set_refine_min_blocks(self, n_blocks: int) -> None:
        """Floor the refine's dwell at n_blocks, whatever the detection sizing
        asks (docs/design/async-dsss-receiver-measurements.md §12.16, #1265).

        A block is `refine_n_fft / refine_samples_per_symbol` symbols of time
        (16 by default, 5.33 ms at 3 ksym/s).

        With the fine estimate on, the dwell is that estimate's design or this
        floor, whichever is the longer, rounded up to whole code periods. At
        the CCSDS 415.1-B-1 point the design is 41 blocks at 2.2 GHz and 44 at
        2.8 GHz, so the default floor does nothing there. A longer floor waits
        longer; the estimate is still of the latest dwell the design asks for.

        With it off, CarrierAcquisition's dwell is sized for DETECTION at the
        derated C/N0 (`cn0_dbhz - refine_design_margin_db`), so it shortens as
        the C/N0 rises -- two blocks at 45 dB-Hz with the shipped margin --
        while the noise of the estimate it hands the tracking chain does not
        shorten with it: 210 Hz at two blocks against a chain that pulls in
        from a few hundred, so one hand-over in sixty landed outside and
        tracked the code with the carrier never locked. Seven blocks (the
        default and the floor dwell of
        docs/design/async-dsss-receiver-measurements.md §12.10) hold the
        estimate to 77 Hz.

        Applied to the next seed -- a receiver already refining keeps its
        dwell. A mutator's value, so it travels in the state blob (#2022).
        `n_blocks` of 0 removes the floor; the value is clamped by
        `refine_max_n_blocks` where that cap is lower.

        Parameters
        ----------
        n_blocks : int
            The floor, blocks.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_refine_min_blocks failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> rx.refine_min_blocks                     # the default floor
        7
        >>> rx.set_refine_min_blocks(12)
        >>> rx.refine_min_blocks
        12

        """

    def configure_reference(self, window_len: int) -> None:
        """Resolve the 180 degree ambiguity from a known code-only window.

        A frame opens with `window_len` code-only symbols (the code alone, data
        bit 0), whose truth the receiver knows. The carrier can lock at either
        0 or pi, so the demodulated payload may arrive inverted. This finds the
        window in the output: the decisions of the most recent `min(window_len,
        126)` symbols are counted for transitions, and a count below the
        threshold sized by dp_det_transition_threshold() at a decision error of
        0.019 and a 5e-4 target declares a window. The polarity is the sign of
        the summed real parts over that same span, and the receiver's outputs
        from there on are multiplied by it. The window is data bit 0, which the
        library's 1 - 2b map reads +1, so a window that sums negative is an
        inverted lock. It is recomputed at every detection and held in between.
        Until the first one the outputs are unflipped. Losing the symbol lock
        starts the search for a window over
        (dp_async_dsss_receiver_get_polarity_known()).

        A decision is one output of the receiver, which emits one output per
        symbol.

        The bound. The receiver knows only "a data-free window of N symbols",
        so it cannot tell a code window from payload with the same run, and it
        does not try: any run of identical decisions at least `span` long is
        taken as a window. Three cases follow from that.

        - A run of zeros is harmless: it reads as the gap does, so the polarity
          it sets is the one the frame had.
        - A run of ones of at least `span` decisions inverts the output until
          the next window is declared.
        - Random payload has about half its pairs transitioning, far above the
          threshold, and never declares.

        The span is the design choice that sets how long a run it takes, so it
        is measured, not argued. Gating the declaration on the frame position
        was considered and refused: it needs the frame period, which varies
        with the data length and the user's framing, and it would tie the
        receiver to one frame layout.

        Parameters
        ----------
        window_len : int
            Code-only symbols at a frame's start: 0 switches the reference off
            (the default). Otherwise the window is refused when no transition
            count meets the target at its span, min(window_len, 126). Every
            window of 43 or more is taken, and 1 is always refused; the windows
            below 43 are the threshold's answer and are not a contract. The 415
            frame passes DP_CCSDS_415_CODE_ONLY_SYM (275).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_reference failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_reference(window_len=275)  # the 415 frame's window
        >>> rx.configure_reference(window_len=0)    # and off again

        """

    def configure_lock_raw(
        self,
        up_thresh: float,
        down_thresh: float,
        n_looks: int,
        alpha: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune the live-tracking Dll's code-lock detector directly.
        Forwards to `dp_dll_configure_lock_raw()` on the live tracking Dll (the
        one behind `get_code_locked()`), NOT the refine-stage collection Dll.
        It retunes the pass the receiver is in: every start of the chain (a
        seed, the hand-over, reset() or configure_chain_raw()) puts back the
        rule sized for the grid, so call it once tracking. The detector is the
        hysteretic lockdet over the DLL's per-N-look CFAR statistic — the
        levels and verify counts trade declare latency against false-alarm
        rate.

        The rule this replaces is sized when the chain is built, from rates the
        application chooses, by the detection module and not here: the
        non-coherent count by dp_det_n_noncoh() (at the detection and
        false-alarm probabilities, and the design C/N0) and the drop count by
        dp_det_verify_count() (at its miss probability and false-drop budget),
        handed to dp_dll_configure_lock(). The values are set in
        adr_build_track_chain() (async_dsss_receiver_core.c); this header does
        not restate them.

        Parameters
        ----------
        up_thresh : float
            CFAR-statistic level to declare code lock (hit when the statistic
            exceeds it).
        down_thresh : float
            Level below which a look is a miss; choose <= up_thresh for level
            hysteresis.
        n_looks : int
            Looks per decision — the DLL's non-coherent integration depth
            feeding one statistic.
        alpha : float
            EMA smoothing coefficient on the lock statistic (0..1); smaller is
            smoother/slower.
        n_up : int
            Consecutive hits required to declare lock.
        n_down : int
            Consecutive misses required to drop lock.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_lock_raw(up_thresh=0.4, down_thresh=0.2, n_looks=20,
        ...                       alpha=0.1, n_up=5, n_down=3)
        >>> rx.tracking                       # undone at the next hand-over
        0

        """

    def configure_chain_raw(self, segments: int, sps: int, n: int) -> None:
        """Pin the live-tracking despread/resample/demod grid directly. The
        escape hatch for the composition-specific knob: `segments` (the live
        Dll's tracking parameter) and `sps`/`n` (MpskReceiver's samples and
        terminal outputs per symbol) are independently overridable, still
        bridged by a freshly-sized `RateConverter` and never coupled to each
        other. While searching/refining it re-pins the grid used to build the
        next tracking chain; once tracking it rebuilds `dll`/`rc`/`rx` in
        place, allocating every replacement before adopting it, and re-seeds
        the rebuilt chain from the carrier status() reports, so a retune keeps
        the signal it was tracking.

        The new grid is checked as create() checked the first, before anything
        is rebuilt, and refused with the receiver left on its prior grid: the
        Dll's domain at segments, sps >= 2, a symbol period of at most 2^20 Dll
        partials, which the Dll's aid would otherwise refuse mid-build
        (doppler#2103), and an n MpskReceiver would refuse (#2421). Still an
        abort: an allocation failure in the rebuild (doppler#2112).

        Parameters
        ----------
        segments : int
            Live-tracking Dll segments per code period.
        sps : int
            MpskReceiver samples per symbol (the resample target), >= 2.
        n : int
            MpskReceiver's terminal outputs per symbol (`m_out`): inside
            dp_ratesync_m_ok() (even, 2..8) and at most sps --
            dp_mpsk_rx_m_out_ok(), the rule create()'s own derived `n`
            satisfies, so get_n() always re-applies (doppler#2650). It need not
            divide sps.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_chain_raw failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.configure_chain_raw(segments=6, sps=8, n=8)  # re-pin the chain
        >>> rx.segments                       # tracking grid updated in place
        6

        """

    def reset(self) -> None:
        """Return to the searching state. Resets the embedded search and
        restarts the refine-stage chain and the live tracking chain from their
        placeholder seed (phase 0, no Doppler). A receiver that has locked
        cannot be "reset back to tracking the same signal," only back to
        searching -- every object's reset() semantics in this codebase.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> rx.reset()                 # abort any lock, hunt from scratch
        >>> (rx.tracking, rx.refining, rx.chip_phase)   # all cleared
        (0, 0, 0.0)

        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across the receiver's loops,
        and register the receiver's own lifecycle and symbol-lock decision.

        A record's sample is the input sample on which what it reports
        happened, whatever blocks the input came in; dp_tlm_set_now() gives a
        block's first sample its number. What is reported once a call is only
        the AGC of the demodulator, ".demod.agc.*", on the call's first sample.

        The receiver's status, under the prefix, once a code period of its
        nominal length, counted from its first sample, and again at each change
        of state, on the last sample before it. While it searches, a period is
        reported once no hit can reach back to it, so up to a push or two after
        its samples went in, and with its own sample all the same:

        - "<prefix>.state" -- the state on that sample, the DP_ASYNC_DSSS_RX_*
          value: 0 searching, 1 refining, 2 tracking, 3 idle (a pooled receiver
          holding nothing), 4 lost (status().state);
        - "<prefix>.handover_hz" -- the Doppler the chain was built from, Hz
          (dp_async_dsss_receiver_get_doppler_hz()): 0 before a seed, the
          seed's while refining, the refined value from the hand-over on, and 0
          again after a refused hand-over or a reset(), which return the
          receiver to searching (idle in a pool). A record is a float, so it
          resolves about 0.5 Hz near 5 MHz. Not the live carrier:
          status().doppler_hz reads that, and ".car.freq" and ".car.nco" are
          the carrier loop's own view of it, in cycles a sample at the input
          rate, so times chip_rate * spc for Hz;
        - "<prefix>.refused" -- the hits refused as seeds and the seeds the
          refine declined, so far (status().refused_hits);
        - "<prefix>.ho_src" -- which estimate the live chain was built from, a
          DP_ASYNC_DSSS_RX_HO_* value (0 none since the seed, 1 the seed's, 2
          CarrierAcquisition's, 3 the fine estimate's);
        - "<prefix>.ref_fine.hz", ".snr_db", ".thr_db", ".n" -- the fine
          hand-over's estimate (Hz, against the seed), its peak-to-mean, the
          threshold that is checked against and how many sums it was made of,
          once at the refine's decision, whether or not the check passed;
        - "<prefix>.acq.fill" -- how much of the search's current dwell is in,
          0 to 1, while searching: it falls back when a dwell is decided, which
          is when the ".acq" records come;
        - "<prefix>.cn0" -- the C/N0 while tracking, dB-Hz, once per decision
          of the code lock, on the sample that closed the code period it was
          made in. It is "<prefix>.code.lock" in dB-Hz and not a second
          reading: the two rise and fall together. dp_dll_get_sample_snr() is
          the ratio, with its spread, and dp_det_snr_to_cn0() puts it over the
          sample rate. It is the signal as despread, so it goes down with a
          fade and through a coast; an estimate of 1 Hz or less, which noise
          alone gives about half the time, reads 0. The seed's own estimate is
          in status().cn0_dbhz_est;
        - "<prefix>.phase.car" -- the pre-despread carrier NCO's phase on the
          record's sample, cycles in [0, 1), exact: the loop steers only at a
          period's end. Only while tracking;
        - "<prefix>.phase.code" -- the code NCO's prompt phase on the record's
          sample, chips, exact to within a code-loop update inside the period.
          Only while tracking. It is the code NCO's word, the START of a
          sample's dwell; the Dll takes its prompt at the dwell's CENTRE, half
          an increment later (dp_dll_tap_base(), dp_nco_dwell_center(): the
          zero-order-hold rule). So a prompt on the continuous code phase reads
          here half a sample BEFORE it (0.5 chip_rate / fs chips), with no
          correlation lost -- measured in the pull-in captures, -0.186 chip at
          2.69 samples a chip (0.500 sample) and -0.148 at 3.42 (0.505).

        A caller who knows the transmitted carrier and code phase on that
        sample subtracts the two phases for the loops' true errors -- the
        stress the discriminator outputs ".car.e" and ".code.e" only estimate.

        The axis every stage shares is the code epoch:

        - "<prefix>.epoch.n" -- the number of each code period, from the first
        sample after the attach, on the sample that closed it. While the
        receiver searches the count runs on the nominal period; while it
        refines or tracks each close is where the running despreader's code NCO
        wrapped, so the number follows the emitter's code, Doppler and all. A
        number is the distance from the last placed close in nominal periods,
        not one more than the last: where a despreader starts, at a seed and at
        a hand-over, it can skip one, and at a hand-over repeat one. A close
        that cannot be placed (the hand-over moved the code across its wrap)
        takes the next number. The count starts over at an attach, a reset()
        and a set_state(), and is not in the blob. A record is a float, so the
        number is exact to 2^24, over an hour at 4,000 epochs a second.

        Every other record is the same with and without a set_state() in
        between, when the telemetry is attached before it, but for one: a
        reset(), a pool's included, or a seed() of the caller's own is not told
        when the state was taken before the next sample. The next code period's
        status has the new state, and ".polarity_known" goes without its 0. A
        seed a pool gave is told, but not the reset() it may have given the
        same receiver just before.

        A record belongs to the first epoch that closes on its sample or later.
        The code loop's are on the sample that closes one; a symbol,
        asynchronous to the code, is on the sample of the partial sum it came
        out with. That is when the receiver finished it, on the grid of its
        partials, each a code period / `segments` long, and not the sample it
        was sent on: it was sent earlier, by the filters' delay.

        While the receiver refines, once a sum and in order:

        - "<prefix>.ref_fine.i" and ".ref_fine.q" -- the despread sums the fine
          estimate is made from, before they are squared, in units of the
          refine Dll's running output level. An epoch has as many as the fine
          design chose (dp_async_dsss_receiver_fine_t::k), each the mean of an
          equal share of the refine Dll's segments, and the k-th record in the
          epoch's group is sum k: Ccsds415Receiver has 5, each the mean of 2 of
          its 10 segments. A dwell longer than the estimate keeps
          (".ref_fine.n") used its last ones;
        - "<prefix>.ref_fine.fill" -- how much of the refine's dwell is in, 0
          to 1, once an epoch.

        Each loop reports under the prefix, at its own update rate:

        - "<prefix>.car" -- the chip-domain carrier loop
          (dp_carrier_nda_set_telemetry(): ".lock", ".e", ".freq", ".locked",
          ".nco"; ".e" is the raw discriminator, slope 2, so twice the phase
          error in radians near lock, and ".lock" the last block's ratio of
          sums), once per carrier update: once a code period. While it coasts
          nothing is measured, and only ".freq" and ".locked" are reported,
          once a code period, each the value held;
        - "<prefix>.code" -- the code loop (dp_dll_set_telemetry(): ".e",
          ".rate", ".lock", ".locked", ".nco", the lock statistic's two terms
          ".prompt_amp" and ".offset_pwr", and the correlation beside the
          prompt, ".early" and ".late"), once per code period (with the symbol
          aid on, the last steer held);
        - "<prefix>.code.steer" -- the code loop's filter at each steer of the
          symbol aid (dp_dll_set_steer_telemetry(): ".e", ".prop", ".integ",
          ".ctrl", ".aid"), the loop's own cadence;
        - "<prefix>.demod" -- the symbol-domain demodulator
          (dp_mpsk_receiver_set_telemetry(): its lock, the symbols' phase error
          ".demod.car.e" and its flag ".demod.car.locked", its timing loop, the
          symbols, its AGC), once per recovered symbol (the AGC's pair once per
          gain update);
        - "<prefix>.acq" -- the acquisition engine
          (dp_correlator_set_telemetry()), once per decided dwell;
        - "<prefix>.rc" -- the rate converter between the code loop and the
          demodulator (dp_RateConverter_set_telemetry()). It reports only an
          AGC, and this receiver builds it without one, so it registers no
          probes;
        - "<prefix>.sym.lock" and "<prefix>.sym.locked" -- the receiver's own
          symbol-lock metric (dp_async_dsss_receiver_get_lock_metric()) and its
          decision (dp_async_dsss_receiver_get_symbol_locked()), the one its
          users act on, once per emitted symbol; "<prefix>.sym.num" and
          "<prefix>.sym.den", the two sums of the block now filling (0 at a
          block's end, when their ratio becomes ".sym.lock"), on the same
          symbols;
        - "<prefix>.despread.i" and ".despread.q" -- the despread signal while
          tracking, after the carrier is taken off and before the demodulator,
          in units of the code loop's running output level: the sums a code
          period that ".ref_fine.i" and ".q" are while refining, each the mean
          of an equal share of the loop's segments and on the sample that
          closed it; a segment each where the refine makes no such sums. A
          phase jump turns them, a residual carrier spins them, and data flips
          their sign. They go on through a coast;
        - "<prefix>.ref" -- CarrierAcquisition's
          (dp_carrier_acq_set_telemetry(): ".stat", ".thr", ".hz", ".n",
          ".ready"), once per tested block while refining: registered only on a
          receiver whose refine runs it, the fine estimate off.
        - "<prefix>.state", "<prefix>.handover_hz", "<prefix>.refused",
          "<prefix>.ho_src", "<prefix>.phase.car" and "<prefix>.phase.code" --
          the lifecycle (a dp_async_dsss_rx_state_t), the Doppler the chain was
          built from (Hz), the refused hits, the hand-over's source
          (DP_ASYNC_DSSS_RX_HO_*) and, while tracking, the loops' NCO phases
          (cycles, chips), with the status;
        - "<prefix>.had_lock", "<prefix>.coast" and "<prefix>.hold" -- the loop
          control the receiver decides once a code period from the code and
          symbol flags, each 0 or 1: whether both have been up together since
          the seed (from then on the loops coast rather than run free), whether
          this period coasts (both down: the carrier restored to its hold
          point's frequency, running on from the phase it has, the code loop
          dead-reckoning -- one decision drives both loops), and whether this
          period re-marked the code loop's hold point (both up; always 0 with
          carrier_freq_hz set, where the seed's stays; the carrier's moves
          whenever both are up); once per code period while tracking;
        - "<prefix>.polarity_known" -- whether the sign of the symbols is
          known, 0 or 1 (dp_async_dsss_receiver_get_polarity_known()), as each
          period begins; always 0 with the reference off; once per code period
          while tracking, and with the change of state after a reset();
        - "<prefix>.release" -- the release clock: how long both flags have
          been down (the symbol flag alone with reacquire), as a fraction of
          the hold time, so the receiver is released once it passes 1; 0 while
          a flag is up and when there is no release rule. With the status, and
          on the last sample of the code period that released it.

        The carrier and code loops report their filters two ways: ".car.freq"
        and ".code.rate" are the integrators, each loop's frequency memory,
        which a coast holds; ".car.nco" and ".code.nco" are the complete
        commands the NCOs run at, the proportional term (and the code loop's
        carrier aid) included. ".demod.sync.rate" is the timing loop's output,
        and ".e" is each discriminator's input to its filter.

        The attachment is a REQUEST kept on the receiver: a seed restarts the
        loops it holds, attached as they are, and a new grid's loops
        (configure_chain_raw()) are attached again under the same names (so the
        same probe ids). Records are therefore continuous across re-seeds, and
        a reset keeps the attachment too.

        Setup path, never hot; the context is borrowed and must outlive the
        attachment, and the receiver must step on one thread (SPSC rules in
        dp_tlm/dp_tlm_core.h). Passing NULL detaches every loop.

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix; NULL means "rx".
        decim : int, default 1
            Emit every decim-th event on each probe; >= 1.

        Raises
        ------
        MemoryError
            If the C call returns ``DP_ERR_MEMORY``. The exception message is
            ``set_telemetry: the attach could not allocate (its scratch
            context, or a loop's own); the receiver is unchanged``.
        ValueError
            If the C call returns any other non-zero status. The exception
            message is ``set_telemetry failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> from doppler.telemetry import Telemetry
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
        ...                        frame=None)
        >>> tlm = Telemetry(1 << 12)
        >>> rx.set_telemetry(tlm, "rx")
        >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.car",
        ...                                                    "rx.code")))
        ['rx.car.e', 'rx.car.freq', 'rx.car.freq_rate', 'rx.car.freq_rate_held', 'rx.car.lock', 'rx.car.locked', 'rx.car.nco', 'rx.code.e', 'rx.code.early', 'rx.code.late', 'rx.code.lock', 'rx.code.locked', 'rx.code.nco', 'rx.code.offset_pwr', 'rx.code.prompt_amp', 'rx.code.rate', 'rx.code.steer.aid', 'rx.code.steer.ctrl', 'rx.code.steer.e', 'rx.code.steer.integ', 'rx.code.steer.prop']
        >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.s", "rx.h",
        ...                                                    "rx.refu")))
        ['rx.had_lock', 'rx.handover_hz', 'rx.ho_src', 'rx.hold', 'rx.refused', 'rx.state', 'rx.sym.den', 'rx.sym.lock', 'rx.sym.locked', 'rx.sym.num']
        >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.p", "rx.cn")))
        ['rx.cn0', 'rx.phase.car', 'rx.phase.code', 'rx.polarity_known']
        >>> sorted(p for p in tlm.probe_names if p.startswith("rx.ref"))
        ['rx.ref_fine.fill', 'rx.ref_fine.hz', 'rx.ref_fine.i', 'rx.ref_fine.n', 'rx.ref_fine.q', 'rx.ref_fine.snr_db', 'rx.ref_fine.thr_db', 'rx.refused']
        >>> sorted(p for p in tlm.probe_names if p.startswith("rx.ep"))
        ['rx.epoch.n']
        >>> rx.set_telemetry(None, "rx")      # detach

        """

    def set_threads(self, n: int) -> None:
        """Set the workers the searcher fans its Doppler tiles across.

        Forwards to dp_correlator_set_threads() on the receiver's searcher, and
        at the hand-over to dp_ppe_set_threads() on the fine estimate. Where
        that searches chirp rates, create() has already started it at the
        default count; another count's threads start at the next hand-over.
        Both are bit-identical at every count, so this changes the cost of a
        steps() call and nothing about its output.

        A new receiver asks for four threads (DP_ASYNC_DSSS_RX_SEARCH_THREADS),
        or the online cores when there are fewer, so a searching receiver may
        keep up to four cores awake. The searcher's workers start at the first
        steps() call, so set to 1 before that it never starts any. The fine
        estimate's, where create() started them, stay idle until the next
        hand-over takes the new count. 0 asks for every online core.

        A pool that steps its receivers in parallel sets each one to 1. A
        mutator's value, so it travels in the state blob (#2022), in one place:
        the searcher's own blob, as the request, which
        dp_correlator_set_state() applies through dp_correlator_set_threads().
        A pool's 1 restores as 1 everywhere; a writer's 0 restores as 0, which
        the reader runs on its own online cores. The default travels as the
        count its writer asked for: a 2 from a two-core machine stays 2 on a
        larger one, and a 4 stays 4 on a smaller one, until this is called
        there. Setup path; not while another thread is inside steps().

        Parameters
        ----------
        n : int
            Thread count; 0 = online cores, 1 = serial.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_threads failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> 1 <= rx.threads <= 4     # the default
        True
        >>> rx.set_threads(1)
        >>> rx.threads
        1

        """

    def set_rank(self, rank: int) -> None:
        """Take the rank-th surviving peak of a dwell, not the strongest.

        The searcher reports up to DP_ASYNC_DSSS_RX_MAX_PEAKS peaks per dwell,
        strongest first. The receiver drops every peak within one chip
        (circularly) of a stronger one, so one signal's neighbouring cells hold
        one place; then every peak a stronger signal's own sidelobes could
        explain; then every peak within one chip of an excluded code phase
        (set_exclusions()). The survivors are ranked from 0. A dwell with no
        peak at this rank hands nothing off and the search goes on.

        The sidelobe rule, per cell: a strong signal's list also holds its
        code's Doppler-offset sidelobes, up to dp_correlator_dsl_db() below it
        and hundreds of chips from its phase (design acq-surface.md §8). A peak
        counts as a second signal only if its test_stat exceeds what the
        stronger signals' sidelobes can read AT ITS CELL by more than the
        detector's own gate (dp_correlator_gate_stat()). Each stronger signal
        reads its statistic on its own lag
        (dp_correlator_hit_t::test_stat_peak) times the code's cross-ambiguity
        from it to this cell (dp_correlator_sidelobe_ratio()), which reaches
        dp_correlator_dsl_db() only at the worst cells. The bound is the
        strongest of these; on a deep block (get_coherent_bins() > 1) it is the
        sum over the stronger signals on the peak's own Doppler row, modulo the
        epoch rate, when that is larger, since their fixed sidelobes can stack
        on one cell, and each is floored at dp_correlator_dsl_db() until a
        strong signal's data splatter is modelled (doppler#2730). So the range
        does not narrow with the number of signals on the air (doppler#2554),
        and a sidelobe passes only when the noise on it alone would have
        cleared the gate, the rate the search already runs at. A second signal
        is taken well past dp_correlator_dsl_db() below a stronger one at most
        cells: on a one-epoch search, measured, in every stream to 10 dB below
        and in a fifth of them at 20 dB (design async-dsss-receiver.md §7.2,
        the near-far limit). The model is one clean code period: when a data
        transition falls inside the stronger signal's epoch -- common, 55% of
        epochs at the specification's 1.8 epochs a symbol -- its sidelobes read
        far above it at some cells (20.4 dB at one, measured by
        native/validation/acq_emitter_floor.c), and only the gate stands
        between them and a false second signal. Over the operating range the
        gate held (the near-far sweep, data on both, took no sidelobe); past
        it, or on a one-epoch search of a much stronger signal, it is not
        bounded (doppler#2734). Searchers that share a stream and its block
        grid (get_coherent_bins()) and hold ranks 0..k-1 therefore take k
        different signals in one dwell. Takes effect at the next dwell. A
        mutator's value, so it travels in the state blob (#2022).

        Parameters
        ----------
        rank : int
            0 (the strongest, the default) to DP_ASYNC_DSSS_RX_MAX_PEAKS - 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``rank refused: it must be below DP_ASYNC_DSSS_RX_MAX_PEAKS (16),
            the peaks a dwell reports``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> rx.set_rank(1)
        >>> rx.rank
        1

        """

    def set_exclusions(self, phases: npt.NDArray[np.float64]) -> None:
        """Code phases the search must not take: signals another receiver
        already tracks.

        Replaces the list. A peak within one chip, circularly, of any of them
        is dropped from a dwell's list at any Doppler, before ranking
        (set_rank()). Phases are chips in status().chip_phase's convention, at
        the sample after the last one fed when they are set, and are folded
        into [0, code_len); a dwell decided calls later carries them from that
        sample to its own. An empty list (the default) excludes nothing. A
        tracking receiver is not affected: the list applies to its next search.
        A mutator's value, so it travels in the state blob (#2022).

        Parameters
        ----------
        phases : npt.NDArray[np.float64]
            Code phases, chips; finite. May be NULL when phases_len is 0.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``exclusions refused: every phase must be finite, and at most
            DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS (64) of them``, with the return
            code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssReceiver
        >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
        ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
        ...                        frame=None)
        >>> rx.set_exclusions(np.array([2.5, 9.0]))   # 9 folds to 2
        >>> rx.n_exclusions
        2

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Ccsds415Receiver has already been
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

        Raises ``RuntimeError`` if the Ccsds415Receiver has already been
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
        ``RuntimeError`` if the Ccsds415Receiver has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def good_frames(self) -> int:
        """Frames given out whose check passed."""

    @property
    def bad_frames(self) -> int:
        """Frames found whose check failed. One is counted once no good frame
        can cover its start: at most one longest frame after it.
        """

    @property
    def enough(self) -> int:
        """Non-zero once `target_errors` bad frames have been counted, enough
        for dp_async_dsss_receiver_fer() to be a good estimate.
        """

    @property
    def refine_min_blocks(self) -> int:
        """Floor on the refine's dwell, in blocks (default 7). The refine's
        detection sizing needs fewer blocks the higher the C/N0, but the
        estimate the carrier chain must pull in from does not sharpen with it
        (#1265). Set with set_refine_min_blocks(), which carries the
        measurement.
        """

    @property
    def threads(self) -> int:
        """Workers the searcher runs, the calling thread included; 1 = serial.
        At most four on a new receiver; set with
        dp_async_dsss_receiver_set_threads().
        """

    @property
    def consumed(self) -> int:
        """Inputs the last dp_async_dsss_receiver_steps() call took: its x_len,
        or 0 when it held its input back.
        """

    @property
    def window_len(self) -> int:
        """The code-only reference's window: the `window_len` the last
        dp_async_dsss_receiver_configure_reference() took, 0 when off.
        """

    @property
    def polarity_known(self) -> int:
        """Whether the sign of the outputs is known: a code-only window has
        been read since the symbol lock came up.
        """

    @property
    def polarity(self) -> int:
        """The polarity the outputs are flipped by: +1, or -1 when the window
        summed negative.
        """

    @property
    def rank(self) -> int:
        """Which surviving peak of a dwell the search takes; 0 = the strongest.
        Set with dp_async_dsss_receiver_set_rank().
        """

    @property
    def n_exclusions(self) -> int:
        """Code phases set_exclusions() holds."""

    @property
    def coherent_bins(self) -> int:
        """The searcher's slow-time depth D: epochs per coherent dwell."""

    @property
    def carrier_lock_n_noncoh(self) -> int:
        """The carrier lock's non-coherent count this receiver was built with,
        dp_async_dsss_receiver_carrier_lock_n_noncoh() at its `cn0_dbhz`.
        """

    @property
    def lifecycle(self) -> Literal["searching", "refining", "tracking", "idle", "lost"]:
        """Where the receiver is in its lifecycle, by name: `"searching"`,
        `"refining"`, `"tracking"`, `"idle"` (a pooled receiver with no search
        of its own, waiting for the pool's controller to seed it) or `"lost"`
        (released, waiting for `reset()`). The same state as `status().state`,
        which carries it as the C integer. With `reacquire` a release goes back
        to `"searching"`, or to `"idle"` when pooled, and never reads
        `"lost"`.
        """

    @property
    def tracking(self) -> int:
        """1 once the live tracking chain is built and demodulating; 0 in every
        other state.
        """

    @property
    def refining(self) -> int:
        """1 while refining: the carrier estimate's dwell; 0 in every other
        state.
        """

    @property
    def lost(self) -> int:
        """1 once the release rule has fired: both lock flags were down,
        continuously, for longer than `fade_hold_s` while tracking -- an
        emitter that left, or a seed that never locked. The loops have stopped
        and samples are consumed and discarded; the holder releases the
        assignment and calls reset(). 0 in every other state, and always 0 with
        `fade_hold_s = 0`.
        """

    @property
    def doppler_hz(self) -> float:
        """The HAND-OVER's Doppler, Hz: what the live chain was built from,
        frozen for the track's whole tenure -- the seed's while refining, the
        refine's estimate from the hand-over on. It does not follow the
        carrier: under a 400 Hz/s ramp it is 400 Hz stale a second later. Where
        the emitter is now is status().doppler_hz, a field of the same name
        with the other meaning.
        """

    @property
    def cn0_dbhz_est(self) -> float:
        """The seed's C/N0 estimate, dB-Hz, unchanged until reset()."""

    @property
    def segments(self) -> int:
        """The live-tracking Dll's partial correlations per code period."""

    @property
    def sps(self) -> int:
        """MpskReceiver's samples per symbol."""

    @property
    def n(self) -> int:
        """MpskReceiver's terminal outputs per symbol (even, 2..8)."""

    @property
    def chip_phase(self) -> float:
        """The code phase, chips, at the sample after the last one fed, in the
        Dll's instantaneous convention -- the mirror of
        dp_correlator_hit_t::code_phase's correlation-lag convention
        (dp_correlator_build_handoff()). Tracking, it is the live Dll's phase
        carried over the partial period the chain holds (it runs whole
        periods), so it names the same sample a search's picks are carried to
        at any sample rate (#3063). While refining there is no live Dll: it is
        the seed's phase advanced by the clock dilation since, the phase the
        hand-over starts the live chain from.
        """

    @property
    def code_rate(self) -> float:
        """The Dll's code rate, chips per nominal chip (~1.0 at lock), without
        the carrier aid; a coasting Dll reports its held rate.
        """

    @property
    def lock(self) -> float:
        """The carrier lock statistic of the MpskReceiver this receiver tracks
        with: the EMA of its M-th-power lock signal, near 1 when locked and
        near 0 on noise.
        """

    @property
    def locked(self) -> int:
        """A guide to the reliability of the delivered symbols: tracking, with
        all five lock flags up (code, carrier, demodulator carrier, symbol, and
        timing with its rate settled).
        """

    @property
    def symbol_locked(self) -> int:
        """The symbol lock's flag: get_lock_metric() over get_lock_threshold()
        for a run of blocks, and under it for another to drop
        (dp_async_dsss_receiver_get_sym_lock_rule() has both runs). The flag
        the release rule and a pool's holder act on.
        """

    @property
    def lock_metric(self) -> float:
        """Symbol-lock metric: the last whole block's sum of `I^2 - Q^2` over
        its sum of `I^2 + Q^2`, cos(2*phi) weighted by power (near +1 locked,
        near 0 on noise). Drives `symbol_locked`.
        """

    @property
    def lock_threshold(self) -> float:
        """The lock-metric threshold `symbol_locked` is declared strictly above
        and dropped under: the ratio noise passes once in 1 /
        DP_ASYNC_DSSS_RX_SYM_LOCK_PFA blocks, never over
        DP_ASYNC_DSSS_RX_LOCK_UP.
        """

    @property
    def car_last_error(self) -> float:
        """The pre-despread carrier loop's last phase error (rad): the residual
        carrier phase the loop (which de-rotates before the Dll) is not
        nulling, as its loop filter takes it -- carrier_nda's discriminator
        divided by its slope (dp_carrier_nda_loop_error()), so radians near
        lock. The ".car.e" probe is the raw discriminator, twice this.
        """

    @property
    def car_nco_freq(self) -> float:
        """The pre-despread carrier loop's output = NCO frequency command,
        cycles/sample of the front-end (chip_rate*spc) rate.
        """

    @property
    def mpsk_last_error(self) -> float:
        """The demodulator's carrier phase discriminator (rad): the phase left
        on the last symbol, which the pre-despread loop did not remove. No loop
        acts on it.
        """

    @property
    def code_locked(self) -> int:
        """Binary code-lock flag from the live tracking Dll's own
        verify-counted (pfa-tuned) lock detector — the fundamental DSSS "am I
        despreading" lock, de-chattered by up/down hysteresis.
        """

    @property
    def settle_time(self) -> float:
        """Symbols a track emits before its loops have settled: where a
        steady-state measurement of a track's symbols may start.
        """

    @property
    def chip_rate(self) -> float:
        """Chips a second the receiver was built for; worked out from the
        carrier where 0 was given.
        """

    @property
    def symbol_rate(self) -> float:
        """The constructor's `symbol_rate`."""

    @property
    def sample_rate(self) -> float:
        """Samples a second it is fed; worked out where 0 was given."""

    @property
    def m(self) -> int:
        """The constructor's `m`."""

    @property
    def cn0_dbhz(self) -> float:
        """Design C/N0, dB-Hz; worked out from symbol_rate where 0 was
        given.
        """

    @property
    def pfa(self) -> float:
        """The constructor's `pfa`."""

    @property
    def pd(self) -> float:
        """The constructor's `pd`."""

    @property
    def doppler_uncertainty(self) -> float:
        """The constructor's `doppler_uncertainty`."""

    @property
    def differential(self) -> int:
        """The constructor's `differential`."""

    @property
    def refine_max_error_db(self) -> float:
        """The constructor's `refine_max_error_db`."""

    @property
    def refine_samples_per_symbol(self) -> int:
        """The constructor's `refine_samples_per_symbol`."""

    @property
    def refine_design_margin_db(self) -> float:
        """The constructor's `refine_design_margin_db`."""

    @property
    def refine_n_fft(self) -> int:
        """The constructor's `refine_n_fft`."""

    @property
    def refine_zero_pad(self) -> int:
        """The constructor's `refine_zero_pad`."""

    @property
    def refine_sequential(self) -> bool:
        """The constructor's `refine_sequential`."""

    @property
    def refine_max_n_blocks(self) -> int:
        """The constructor's `refine_max_n_blocks`."""

    @property
    def carrier_freq_hz(self) -> float:
        """The constructor's `carrier_freq_hz`."""

    @property
    def reacquire(self) -> bool:
        """The constructor's `reacquire`."""

    @property
    def doppler_rate(self) -> float:
        """The constructor's `doppler_rate`."""

    @property
    def refine(self) -> bool:
        """The constructor's `refine`."""

    @property
    def fade_hold_s(self) -> float:
        """The hold time in force, seconds: `fade_hold_s`.

        Raises
        ------
        ValueError
            On assignment, if ``dp_async_dsss_receiver_set_fade_hold_s``
            refuses the value by returning non-zero. The exception message is
            ``fade_hold_s must be finite and >= 0, and at least one sample long
            with reacquire on``, with the return code appended.
        """
    @fade_hold_s.setter
    def fade_hold_s(self, value: float) -> None: ...
    @property
    def max_errors(self) -> int:
        """Wrong bits a frame's marker may have and still be found."""

    @property
    def target_errors(self) -> int:
        """Bad frames after which `enough` reads true."""

    @property
    def conf(self) -> float:
        """Confidence of fer()'s interval."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Ccsds415Receiver":
        """Enter a context manager, returning this object.

        Lets a Ccsds415Receiver be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        Ccsds415Receiver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Ccsds415Receiver.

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
class AsyncDsssPool:
    """Receive several satellites' CCSDS 415.1-B-1 links at once and read their
    frames: `AsyncDsssPool(code)` is the whole call.

    It has n_receivers receivers built alike, one for each satellite it can
    hold. Every other argument changes something about the link.

    Every parameter after n_receivers and before threads is
    dp_async_dsss_receiver_create()'s, passed through to each receiver
    unchanged; see it for each one's meaning, range and default. Each
    receiver's search engine is then set to one thread.

    Parameters
    ----------
    code : NDArray[np.uint8]
        Spreading code, 0/1 chips.
    n_receivers : int, default 3
        Receivers, 1 to DP_ASYNC_DSSS_POOL_MAX_RECEIVERS; the most signals the
        pool holds at once (default 3).
    chip_rate : float, default 0.0
        Chip rate, Hz; 0 takes it from carrier_freq_hz (AsyncDsssReceiver's).
    symbol_rate : float, default DP_CCSDS_415_SYM_TEST
        Symbol rate, Hz.
    sample_rate : float, default 0.0
        The rate of the samples pushed, Hz: any ratio to chip_rate of at least
        one. 0 is two samples a chip, or 11 MSa/s where chip_rate is 0 too.
    m : int, default 2
        PSK order: 2 (BPSK). Any other is refused, and why names it: QPSK and
        8PSK are not supported yet (doppler#4159).
    cn0_dbhz : float, default 0.0
        Design C/N0, dB-Hz; 0 is an Es/N0 of 4 dB at symbol_rate.
    pfa : float, default 1e-3
        Search false-alarm probability.
    pd : float, default 0.9
        Search detection probability.
    doppler_uncertainty : float, default DP_CCSDS_415_SPAN_HZ
        Doppler search half-range, Hz.
    segments : int, default 4
        Dll segments per code period.
    sps : int, default 8
        Demodulator samples per symbol.
    differential : int, default 0
        Differential detection (nonzero) or coherent.
    refine_max_error_db : float, default 0.5
        Refine stage's allowed loss, dB.
    refine_samples_per_symbol : int, default 4
        With refine_n_fft, the refine stage's block (AsyncDsssReceiver's).
    refine_design_margin_db : float, default 14.0
        Refine stage's design margin, dB; acts only with the fine estimate off
        (no design at this configuration).
    refine_n_fft : int, default 64
        With refine_samples_per_symbol, the refine stage's block.
    refine_zero_pad : int, default 8
        Refine stage's zero-pad factor; acts only with the fine estimate off.
    refine_sequential : bool, default False
        Refine stage's sequential mode; acts only with the fine estimate off.
    refine_max_n_blocks : int, default 100000
        Refine stage's block cap.
    carrier_freq_hz : float, default DP_CCSDS_415_FC_LO
        RF carrier for code aiding, Hz; 0 = none.
    fade_hold_s : float, default DP_CCSDS_415_FADE_HOLD_S
        The release rule's hold time, s (default 2.0 here: a pool whose
        receivers never release never frees one). 0 = never lost.
    reacquire : bool, default True
        The receiver's own release-to-search.
    frame : Any, default dp_ccsds_415_frame_default ()
        What a frame of the signals looks like, or NULL for symbols only: every
        receiver reads its own frames, and the gap a frame opens with sets the
        search's depth (AsyncDsssReceiver's).
    doppler_rate : float, default DP_CCSDS_415_R_ENV_HZ_S
        Doppler rate bound, Hz/s. The receivers' carrier loops are second
        order. A rate steeper than dp_async_dsss_receiver_max_doppler_rate() is
        refused, and why gives the most they hold: 67 Hz/s at the 415.1-B-1
        floor and 2.2 GHz, 62 at 2.8 GHz, and half that with refine off. For
        more, pre-compensate the signals or run an AsyncDsssReceiver with
        refine on for each.
    threads : int, default 0
        Workers push() steps the receivers on, the calling thread included: 1 =
        serial, 0 = the online cores (default). Beside the receivers at most
        n_receivers + 1 run (one for one receiver): the controller's search is
        one more task there. Where a dwell of the search ends it runs before
        them instead, on the requested count. A search one epoch deep takes at
        most one worker a Doppler tile; a deeper one fans its once-a-block
        stages (async-dsss-receiver.md §5).
    refine : bool, default True
        The receivers' own refine: false hands a seed straight to tracking, and
        is refused, as the receiver refuses it, when the search's depth is
        under 25 (dp_async_dsss_receiver_create()). Default true.
    max_errors : int, default -1
        Leave them at -1, 0 and 0. Each receiver's frame reader's
        (AsyncDsssReceiver's).
    target_errors : int, default DP_BER_TARGET_ERRORS
        Leave them at -1, 0 and 0. Each receiver's frame reader's
        (AsyncDsssReceiver's).
    conf : float, default DP_BER_CONF
        Leave them at -1, 0 and 0. Each receiver's frame reader's
        (AsyncDsssReceiver's).

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``AsyncDsssPool: refused: either the receivers'
        carrier lock cannot be sized at this cn0_dbhz (no count up to 10^7
        updates detects at Pd 0.99 against Pfa 1e-3): raise cn0_dbhz; or a
        parameter is invalid (need 1 <= n_receivers <= 16, threads >= 0, and
        every parameter AsyncDsssReceiver takes: a code of at least 2 chips, a
        finite chip_rate > 0, a finite symbol_rate > 0 and <= chip_rate,
        sample_rate >= chip_rate, m = 2 (BPSK), segments >= 1, sps >= 2,
        carrier_freq_hz 0 or finite and above sample_rate / 2, fade_hold_s >= 0
        (and at least one input sample with reacquire),
        refine_samples_per_symbol >= 1, refine_n_fft >= 1, refine_zero_pad >=
        1; and for the searcher a finite cn0_dbhz, 0 < pfa < 1, 0 < pd < 1, a
        finite doppler_uncertainty >= 0; refine false needs a search at least 1
        / bn code periods deep, bn the carrier loop's (about 101 / 135 at the
        415.1-B-1 floor); a symbol of at least a code period; with refine, a
        fine hand-over whose estimate is within
        DP_ASYNC_DSSS_RX_FINE_MAX_POINTS: another sample_rate or a larger
        refine_max_error_db gives it fewer sums a code period)`` when it gives
        none.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import AsyncDsssPool
    >>> from doppler.wfm import Gold
    >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
    >>> pool = AsyncDsssPool(code, n_receivers=3, chip_rate=3.069e6,
    ...                      symbol_rate=2700.0, sample_rate=6.138e6,
    ...                      doppler_uncertainty=500.0, threads=1,
    ...                      frame=None)
    >>> (pool.n_receivers, pool.threads, pool.coherent_bins)
    (3, 1, 1)
    >>> # one receiver for each peak of the search, and it gives 16
    >>> AsyncDsssPool(code, n_receivers=17, frame=None)
    Traceback (most recent call last):
        ...
    ValueError: AsyncDsssPool: refused: ...

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        n_receivers: int = 3,
        chip_rate: float = 0.0,
        symbol_rate: float = ...,
        sample_rate: float = 0.0,
        m: int = 2,
        cn0_dbhz: float = 0.0,
        pfa: float = 1e-3,
        pd: float = 0.9,
        doppler_uncertainty: float = ...,
        segments: int = 4,
        sps: int = 8,
        differential: int = 0,
        refine_max_error_db: float = 0.5,
        refine_samples_per_symbol: int = 4,
        refine_design_margin_db: float = 14.0,
        refine_n_fft: int = 64,
        refine_zero_pad: int = 8,
        refine_sequential: bool = False,
        refine_max_n_blocks: int = 100000,
        carrier_freq_hz: float = ...,
        fade_hold_s: float = ...,
        reacquire: bool = True,
        frame: object | None = ...,
        doppler_rate: float = ...,
        threads: int = 0,
        refine: bool = True,
        max_errors: int = -1,
        target_errors: int = ...,
        conf: float = ...,
    ) -> None: ...
    def push(self, x: npt.NDArray[np.complex64]) -> int:
        """Step every receiver on one block, running the controller at every
        group of code periods it completes.

        Hands every whole group of DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN code
        periods it completes to the search and every receiver, one period a
        call (header steps 1 and 2), keeps each one's symbols for symbols(),
        and after each group releases the lost, resolves duplicates, releases
        ghosts, seeds the idle receivers and sets the search's levers (step 3).
        The samples past the last whole group are kept for the next push.
        Accepts any block size, and state carries across calls: the result is a
        function of the stream, not of its blocking.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.

        Returns
        -------
        int
            The receivers holding a signal (refining or tracking) at the end of
            the block.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> pool.push(np.zeros(2046, dtype=np.complex64))
        0

        """

    def status(self, receiver: int) -> PoolReceiverStatus:
        """Receiver receiver's status, now.

        dp_async_dsss_receiver_status() of that receiver, as of the last whole
        code period fed, after the controller's step on it: a receiver the
        controller released reads idle. A receiver past the pool returns a
        zeroed record with `state` DP_ASYNC_DSSS_POOL_NO_RECEIVER.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        PoolReceiverStatus
            The status record.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> (pool.status(0).state, pool.status(2).state)  # 3 idle; 2 is past
        (3, -1)

        """

    def symbols(
        self,
        receiver: int,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """The symbols receiver receiver emitted during the last push().

        Empty for a receiver that was idle, refining or lost throughout the
        push, and for a receiver past the pool. Tracking emits symbols whether
        or not they are a signal's (dp_async_dsss_receiver_steps()): read
        status().locked for that. A push replaces them, and set_state() and
        reset() clear them.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        out : npt.NDArray[np.complex64] | None
            Output symbols.

        Returns
        -------
        NDArray[np.complex64]
            Symbols written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
        >>> pool.symbols(0).size                    # idle: nothing yet
        0

        """

    def symbols_max_out(self) -> int:
        """The most symbols symbols() can return: the largest count any
        receiver emitted during the last push().

        Returns
        -------
        int
            The largest per-receiver symbol count from the last push(); 0
            before the first push and after reset() or set_state().
        """

    def frames(
        self,
        receiver: int,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """The good frames of one receiver that ended in the last push(), one
        row each.

        The rows are dp_async_dsss_receiver_frames()'s: `at` is the input
        sample the frame's marker begins at, counted from the first sample the
        pool was given, and alike for all receivers. A push replaces the rows,
        and set_state() and reset() clear them.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        out : npt.NDArray[Any] | None
            Receives the rows.

        Returns
        -------
        NDArray[Any]
            Rows written; 0 for a receiver past the pool and for a pool with no
            frame.

            One row per `dp_frame_reader_row_t` record, with fields:

            at : int
                the marker's first bit, counted from creation or reset()
            n_bits : int
                bits in the frame as described, the fields ahead of the marker included
            data_bits : int
                bits in its data field, 0 without one
            checked : int
                stages undone, as FrameCheck has it
            units : int
                checks made: one a CRC, one a codeword; 0 when nothing in the frame can be checked
            ok : int
                checks that came out good
            corrected : int
                codewords that needed and received repair
            symbols : int
                symbol errors repaired: margin being spent
            inverted : int
                the stream was complemented there
            passed : int
                1 when its check passed; 0 when it has none

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> f = pool.frames(0)
        >>> f["data_bits"].tolist()
        [16, 16, 16]
        >>> np.round(np.diff(f["at"]) * 3000 / fs).tolist()    # in symbols
        [491.0, 491.0]

        """

    def frames_max_out(self) -> int:
        """The most rows frames() can return: the largest count any receiver
        has for the last push().

        Returns
        -------
        int
            The number of rows.
        """

    def frame_data(
        self,
        receiver: int,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """A frame's payload: the bits of its data field, decoded.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        i : int
            The frame's row in dp_async_dsss_pool_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: no such receiver, or what
            dp_async_dsss_receiver_frame_data() refuses.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_data
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> [np.packbits(pool.frame_data(0, i)).tobytes() for i in range(3)]
        [b'CD', b'EF', b'GH']

        """

    def frame_data_max_out(self) -> int:
        """Room for the data of any frame of the last push(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def frame_bits(
        self,
        receiver: int,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """The whole frame, decoded, as dp_async_dsss_receiver_frame_bits()
        gives it.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        i : int
            The frame's row in dp_async_dsss_pool_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: no such receiver, or what
            dp_async_dsss_receiver_frame_bits() refuses.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_bits
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> frame.read_field(pool.frame_bits(0, 0), "scid")
        42

        """

    def frame_bits_max_out(self) -> int:
        """Room for any whole frame of the last push(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def end(self) -> None:
        """The recording is over: bring out what is still inside, and make
        every receiver's good_frames(), bad_frames() and fer() final.

        dp_async_dsss_receiver_end() on each receiver that holds a signal,
        after the samples push() was still holding back. Read frames() once
        more after it. Every receiver is then free, and the counts go on;
        `released_lost` counts each signal this let go. What is pushed next is
        searched afresh, also when no receiver held a signal yet.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> n = int(4 * frame.nbits / 3000 * fs)      # four frames, no more
        >>> _ = pool.push(tx.steps(n))
        >>> len(pool.frames(0))
        2
        >>> pool.end()
        >>> np.packbits(pool.frame_data(0, 0)).tobytes()  # the last one
        b'GH'
        >>> pool.good_frames(0), pool.bad_frames(0)
        (3, 0)

        """

    def fer(self, receiver: int) -> RateInterval:
        """One receiver's frame error rate, with its exact interval:
        dp_async_dsss_receiver_fer(), a lower limit.

        It runs from creation or the last reset() over every signal the
        receiver has held, through the pool's releases. While two receivers
        hold one signal, until the pool drops one, both count its frames.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        RateInterval
            The rate with its interval; 0 to 1 while no frame was counted, and
            for a receiver past the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> r = pool.fer(0)
        >>> (r.errors, r.symbols)      # none bad of three
        (0, 3)

        """

    def good_frames(self, receiver: int) -> int:
        """Frames one receiver gave out whose check passed.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        int
            The count since creation or the last reset(); 0 for a receiver past
            the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> pool.good_frames(0)
        3

        """

    def bad_frames(self, receiver: int) -> int:
        """Frames one receiver found whose check failed.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        int
            The count since creation or the last reset(); 0 for a receiver past
            the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> pool.bad_frames(0)
        0

        """

    def enough(self, receiver: int) -> int:
        """Non-zero once one receiver has counted `target_errors` bad frames,
        enough for its fer() to be a good estimate.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        int
            0 or 1; 0 for a receiver past the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> pool.enough(0)          # it waits for 200 bad frames
        0

        """

    def reset(self) -> None:
        """Every receiver back to idle and the search to no exclusions; the
        clock, the release counts, the search's period count and the ghost
        history back to 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                      sample_rate=6.138e6, doppler_uncertainty=500.0, threads=1,
        ...                      frame=None)
        >>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
        >>> pool.samples
        2046
        >>> pool.reset()
        >>> pool.samples
        0

        """

    def set_threads(self, n: int) -> None:
        """Set the workers push() steps the receivers on.

        The receivers' results do not change with it (header step 2); only the
        time a push takes does. A mutator's value, so it travels in the state
        blob (#2022).

        Parameters
        ----------
        n : int
            1 = serial, 0 = the online cores. Beside the receivers at most
            n_receivers + 1 run (1 for one receiver); where a dwell of the
            search ends, the search uses the requested count.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``threads refused: it must be >= 0 (0 = the online cores), and 1
            while a telemetry context is attached``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, frame=None)
        >>> pool.set_threads(1)
        >>> pool.threads
        1

        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across every receiver.

        Receiver i reports under "<prefix>.r<i>" exactly as
        dp_async_dsss_receiver_set_telemetry() describes, on the one context. A
        context is single-producer, so this needs one producer: it is refused
        unless push() runs on one worker (get_threads() 1), and while a context
        is attached set_threads() refuses more. Parallel telemetry, one context
        per receiver, is doppler#2547.

        A record is on the pushed sample its event closed on, however the input
        is cut into pushes; dp_tlm_set_now() before a push names its first
        sample. What a push leaves over, less than a group of code periods,
        runs with the next push and keeps its samples: where a caller's numbers
        jump between the two, it counts as lying directly before the new push.

        Whole or nothing: every receiver's names must fit before any registers
        on tlm (they are first attached to a scratch context), and a refusal
        leaves the pool on its previous context, or detached. The attachment is
        a request kept on the pool, so a receiver the controller resets keeps
        reporting under the same names.

        Parameters
        ----------
        tlm : object | None
            Context to attach, or NULL to detach every receiver.
        prefix : str
            Probe-name prefix; NULL means "pool".
        decim : int, default 1
            Emit every decim-th event on each probe; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed: the pool must run on one worker (threads
            1), decim must be >= 1, and every receiver's names must fit the
            prefix and the context's table``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.telemetry import Telemetry
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> tlm = Telemetry(1 << 16)
        >>> pool.set_telemetry(tlm, "pool")
        >>> sorted(p for p in tlm.probe_names if p.endswith(".state"))
        ['pool.r0.state', 'pool.r1.state']

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the AsyncDsssPool has already been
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

        Raises ``RuntimeError`` if the AsyncDsssPool has already been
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
        ``RuntimeError`` if the AsyncDsssPool has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def threads(self) -> int:
        """Workers push() steps the receivers on, the calling thread included:
        what set_threads() asked for, at most n_receivers + 1 (1 for one
        receiver), and the online cores for 0. Where a dwell of the search
        ends, the search uses the requested count instead.
        """

    @property
    def n_receivers(self) -> int:
        """Receivers, fixed at create."""

    @property
    def samples(self) -> int:
        """Input samples pushed since create or reset: the pool's shared
        clock.
        """

    @property
    def released_lost(self) -> int:
        """Tracks that ended by the release rule, or by end()."""

    @property
    def released_duplicate(self) -> int:
        """Duplicate holders it reset."""

    @property
    def released_ghost(self) -> int:
        """Sidelobe ghosts it reset."""

    @property
    def coherent_bins(self) -> int:
        """The receivers' slow-time depth D, epochs per coherent block
        (dp_async_dsss_receiver_get_coherent_bins()); alike for all.
        """

    @property
    def search_periods(self) -> int:
        """Code periods the search was fed since create or reset: what one
        search cost.

        It advances only while a receiver is idle, because the search is fed then; with none idle it holds, so a pool whose receivers all hold a signal reads the same count push after push. It counts whole groups of periods (the controller steps a group at a time), and reset() sets it back to 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import Ccsds415Pool
        >>> from doppler.wfm import Ccsds415Frame, Gold
        >>> pool = Ccsds415Pool(np.asarray(Gold().generate(1023), np.uint8),
        ...                     n_receivers=1, threads=1)
        >>> pool.search_periods
        0

        """

    @property
    def chip_rate(self) -> float:
        """Chips a second the receiver was built for; worked out from the
        carrier where 0 was given.
        """

    @property
    def symbol_rate(self) -> float:
        """The constructor's `symbol_rate`."""

    @property
    def sample_rate(self) -> float:
        """Samples a second it is fed; worked out where 0 was given."""

    @property
    def m(self) -> int:
        """The constructor's `m`."""

    @property
    def cn0_dbhz(self) -> float:
        """Design C/N0, dB-Hz; worked out from symbol_rate where 0 was
        given.
        """

    @property
    def pfa(self) -> float:
        """The constructor's `pfa`."""

    @property
    def pd(self) -> float:
        """The constructor's `pd`."""

    @property
    def doppler_uncertainty(self) -> float:
        """The constructor's `doppler_uncertainty`."""

    @property
    def segments(self) -> int:
        """The constructor's `segments`."""

    @property
    def sps(self) -> int:
        """The constructor's `sps`."""

    @property
    def differential(self) -> int:
        """The constructor's `differential`."""

    @property
    def refine_max_error_db(self) -> float:
        """The constructor's `refine_max_error_db`."""

    @property
    def refine_samples_per_symbol(self) -> int:
        """The constructor's `refine_samples_per_symbol`."""

    @property
    def refine_design_margin_db(self) -> float:
        """The constructor's `refine_design_margin_db`."""

    @property
    def refine_n_fft(self) -> int:
        """The constructor's `refine_n_fft`."""

    @property
    def refine_zero_pad(self) -> int:
        """The constructor's `refine_zero_pad`."""

    @property
    def refine_sequential(self) -> bool:
        """The constructor's `refine_sequential`."""

    @property
    def refine_max_n_blocks(self) -> int:
        """The constructor's `refine_max_n_blocks`."""

    @property
    def carrier_freq_hz(self) -> float:
        """The constructor's `carrier_freq_hz`."""

    @property
    def reacquire(self) -> bool:
        """The constructor's `reacquire`."""

    @property
    def doppler_rate(self) -> float:
        """The constructor's `doppler_rate`."""

    @property
    def refine(self) -> bool:
        """The constructor's `refine`."""

    @property
    def fade_hold_s(self) -> float:
        """The hold time in force, seconds: `fade_hold_s`.

        Raises
        ------
        ValueError
            On assignment, if ``dp_async_dsss_pool_set_fade_hold_s`` refuses
            the value by returning non-zero. The exception message is
            ``fade_hold_s must be finite and >= 0, and at least one sample long
            with reacquire on``, with the return code appended.
        """
    @fade_hold_s.setter
    def fade_hold_s(self, value: float) -> None: ...
    @property
    def max_errors(self) -> int:
        """Wrong bits a frame's marker may have and still be found, the same
        for every receiver.
        """

    @property
    def target_errors(self) -> int:
        """Bad frames after which `enough` reads true."""

    @property
    def conf(self) -> float:
        """Confidence of fer()'s interval."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "AsyncDsssPool":
        """Enter a context manager, returning this object.

        Lets a AsyncDsssPool be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        AsyncDsssPool
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the AsyncDsssPool.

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
class Ccsds415Pool:
    """Receive several satellites' CCSDS 415.1-B-1 links at once and read their
    frames, with only the settings that link leaves open. Each receiver is as
    Ccsds415Receiver builds one; the numbers are doppler/ccsds/ccsds_415.h's.
    Every method is AsyncDsssPool's.

    dp_async_dsss_pool_create() with the arguments dp_ccsds_415_rx() fills, as
    dp_async_dsss_receiver_create_ccsds415() reads them for one receiver, and
    like that receiver each of these finds its bits' sign in the frame's
    code-only window (dp_async_dsss_receiver_configure_reference()).
    status().polarity_known says when; until then its symbols may be inverted.
    A released receiver forgets the sign, so the next signal it takes starts
    without one.

    Parameters
    ----------
    code : NDArray[np.uint8]
        The mission's spreading code, one chip a byte (0/1): 1,023 chips.
    n_receivers : int, default 3
        Receivers in the pool.
    carrier_freq_hz : float, default DP_CCSDS_415_FC_LO
        The carrier, F_fwd, Hz: 2.2e9 to 2.8e9 at the point.
    fade_hold_s : float, default DP_CCSDS_415_FADE_HOLD_S
        How long a receiver holds on when its signal disappears, in seconds:
        0.3 by default. After that it lets go and is free for another signal. 0
        never lets go.
    threads : int, default 0
        Worker threads; 0 is the pool's own choice.
    refine : bool, default True
        The refine stage on (true) or off.
    sample_rate : float, default DP_CCSDS_415_FS
        The rate of the samples push() is fed, complex samples a second. The
        error rate is measured at 11 MSa/s only.
    symbol_rate : float, default DP_CCSDS_415_SYM_TEST
        Data symbols a second: 3,000, the rate the point is tested at, by
        default. It sets the design C/N0, 4 dB of Es/N0 at this rate. With
        refine on it takes about 1,450 to 3,100 at 2.2 GHz and 1,550 to 3,950
        at 2.8 GHz; without it the least is higher.
    frame : Any, default dp_ccsds_415_frame_default ()
        What a frame of the signal looks like, a FrameDesc. The default is
        Ccsds415Frame(), one period of the point. None reads no frames, and
        leaves the symbols' sign unknown.
    max_errors : int, default -1
        Leave it alone. Most wrong bits a frame's marker may have and still be
        found; -1 works it out from the frame.
    target_errors : int, default DP_BER_TARGET_ERRORS
        Leave it alone. Bad frames after which enough reads true.
    conf : float, default DP_BER_CONF
        Leave it alone. Confidence of fer()'s interval.

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``Ccsds415Pool: refused (dp_ccsds_415_rx or the
        pool names the cause)`` when it gives none.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import Ccsds415Pool
    >>> from doppler.wfm import Gold
    >>> code = np.asarray(Gold().generate(1023), np.uint8)
    >>> pool = Ccsds415Pool(code, n_receivers=2, carrier_freq_hz=2.8e9)
    >>> pool.n_receivers
    2

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        n_receivers: int = 3,
        carrier_freq_hz: float = ...,
        fade_hold_s: float = ...,
        threads: int = 0,
        refine: bool = True,
        sample_rate: float = ...,
        symbol_rate: float = ...,
        frame: object | None = ...,
        max_errors: int = -1,
        target_errors: int = ...,
        conf: float = ...,
    ) -> None: ...
    def push(self, x: npt.NDArray[np.complex64]) -> int:
        """Step every receiver on one block, running the controller at every
        group of code periods it completes.

        Hands every whole group of DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN code
        periods it completes to the search and every receiver, one period a
        call (header steps 1 and 2), keeps each one's symbols for symbols(),
        and after each group releases the lost, resolves duplicates, releases
        ghosts, seeds the idle receivers and sets the search's levers (step 3).
        The samples past the last whole group are kept for the next push.
        Accepts any block size, and state carries across calls: the result is a
        function of the stream, not of its blocking.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.

        Returns
        -------
        int
            The receivers holding a signal (refining or tracking) at the end of
            the block.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> pool.push(np.zeros(2046, dtype=np.complex64))
        0

        """

    def status(self, receiver: int) -> PoolReceiverStatus:
        """Receiver receiver's status, now.

        dp_async_dsss_receiver_status() of that receiver, as of the last whole
        code period fed, after the controller's step on it: a receiver the
        controller released reads idle. A receiver past the pool returns a
        zeroed record with `state` DP_ASYNC_DSSS_POOL_NO_RECEIVER.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        PoolReceiverStatus
            The status record.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> (pool.status(0).state, pool.status(2).state)  # 3 idle; 2 is past
        (3, -1)

        """

    def symbols(
        self,
        receiver: int,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """The symbols receiver receiver emitted during the last push().

        Empty for a receiver that was idle, refining or lost throughout the
        push, and for a receiver past the pool. Tracking emits symbols whether
        or not they are a signal's (dp_async_dsss_receiver_steps()): read
        status().locked for that. A push replaces them, and set_state() and
        reset() clear them.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        out : npt.NDArray[np.complex64] | None
            Output symbols.

        Returns
        -------
        NDArray[np.complex64]
            Symbols written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
        >>> pool.symbols(0).size                    # idle: nothing yet
        0

        """

    def symbols_max_out(self) -> int:
        """The most symbols symbols() can return: the largest count any
        receiver emitted during the last push().

        Returns
        -------
        int
            The largest per-receiver symbol count from the last push(); 0
            before the first push and after reset() or set_state().
        """

    def frames(
        self,
        receiver: int,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """The good frames of one receiver that ended in the last push(), one
        row each.

        The rows are dp_async_dsss_receiver_frames()'s: `at` is the input
        sample the frame's marker begins at, counted from the first sample the
        pool was given, and alike for all receivers. A push replaces the rows,
        and set_state() and reset() clear them.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        out : npt.NDArray[Any] | None
            Receives the rows.

        Returns
        -------
        NDArray[Any]
            Rows written; 0 for a receiver past the pool and for a pool with no
            frame.

            One row per `dp_frame_reader_row_t` record, with fields:

            at : int
                the marker's first bit, counted from creation or reset()
            n_bits : int
                bits in the frame as described, the fields ahead of the marker included
            data_bits : int
                bits in its data field, 0 without one
            checked : int
                stages undone, as FrameCheck has it
            units : int
                checks made: one a CRC, one a codeword; 0 when nothing in the frame can be checked
            ok : int
                checks that came out good
            corrected : int
                codewords that needed and received repair
            symbols : int
                symbol errors repaired: margin being spent
            inverted : int
                the stream was complemented there
            passed : int
                1 when its check passed; 0 when it has none

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> f = pool.frames(0)
        >>> f["data_bits"].tolist()
        [16, 16, 16]
        >>> np.round(np.diff(f["at"]) * 3000 / fs).tolist()    # in symbols
        [491.0, 491.0]

        """

    def frames_max_out(self) -> int:
        """The most rows frames() can return: the largest count any receiver
        has for the last push().

        Returns
        -------
        int
            The number of rows.
        """

    def frame_data(
        self,
        receiver: int,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """A frame's payload: the bits of its data field, decoded.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        i : int
            The frame's row in dp_async_dsss_pool_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: no such receiver, or what
            dp_async_dsss_receiver_frame_data() refuses.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_data
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> [np.packbits(pool.frame_data(0, i)).tobytes() for i in range(3)]
        [b'CD', b'EF', b'GH']

        """

    def frame_data_max_out(self) -> int:
        """Room for the data of any frame of the last push(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def frame_bits(
        self,
        receiver: int,
        i: int,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """The whole frame, decoded, as dp_async_dsss_receiver_frame_bits()
        gives it.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.
        i : int
            The frame's row in dp_async_dsss_pool_frames().
        out : npt.NDArray[np.uint8] | None
            Receives the bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, or 0 with why set: no such receiver, or what
            dp_async_dsss_receiver_frame_bits() refuses.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is the reason the C call gives, or ``frame_bits
            failed`` when it gives none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> frame.read_field(pool.frame_bits(0, 0), "scid")
        42

        """

    def frame_bits_max_out(self) -> int:
        """Room for any whole frame of the last push(), in bits.

        Returns
        -------
        int
            The length of the longest.
        """

    def end(self) -> None:
        """The recording is over: bring out what is still inside, and make
        every receiver's good_frames(), bad_frames() and fer() final.

        dp_async_dsss_receiver_end() on each receiver that holds a signal,
        after the samples push() was still holding back. Read frames() once
        more after it. Every receiver is then free, and the counts go on;
        `released_lost` counts each signal this let go. What is pushed next is
        searched afresh, also when no receiver held a signal yet.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> n = int(4 * frame.nbits / 3000 * fs)      # four frames, no more
        >>> _ = pool.push(tx.steps(n))
        >>> len(pool.frames(0))
        2
        >>> pool.end()
        >>> np.packbits(pool.frame_data(0, 0)).tobytes()  # the last one
        b'GH'
        >>> pool.good_frames(0), pool.bad_frames(0)
        (3, 0)

        """

    def fer(self, receiver: int) -> RateInterval:
        """One receiver's frame error rate, with its exact interval:
        dp_async_dsss_receiver_fer(), a lower limit.

        It runs from creation or the last reset() over every signal the
        receiver has held, through the pool's releases. While two receivers
        hold one signal, until the pool drops one, both count its frames.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        RateInterval
            The rate with its interval; 0 to 1 while no frame was counted, and
            for a receiver past the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> r = pool.fer(0)
        >>> (r.errors, r.symbols)      # none bad of three
        (0, 3)

        """

    def good_frames(self, receiver: int) -> int:
        """Frames one receiver gave out whose check passed.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        int
            The count since creation or the last reset(); 0 for a receiver past
            the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> pool.good_frames(0)
        3

        """

    def bad_frames(self, receiver: int) -> int:
        """Frames one receiver found whose check failed.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        int
            The count since creation or the last reset(); 0 for a receiver past
            the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> pool.bad_frames(0)
        0

        """

    def enough(self, receiver: int) -> int:
        """Non-zero once one receiver has counted `target_errors` bad frames,
        enough for its fer() to be a good estimate.

        Parameters
        ----------
        receiver : int
            0 to n_receivers - 1.

        Returns
        -------
        int
            0 or 1; 0 for a receiver past the pool.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.ccsds import ccsds415_chip_rate
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
        >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
        >>> fs = 2 * ccsds415_chip_rate(2.2e9)
        >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
        >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
        ...            data_code=code, frame=frame, data=data)
        >>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
        >>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
        >>> pool.enough(0)          # it waits for 200 bad frames
        0

        """

    def reset(self) -> None:
        """Every receiver back to idle and the search to no exclusions; the
        clock, the release counts, the search's period count and the ghost
        history back to 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, chip_rate=3.069e6, symbol_rate=2700.0,
        ...                      sample_rate=6.138e6, doppler_uncertainty=500.0, threads=1,
        ...                      frame=None)
        >>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
        >>> pool.samples
        2046
        >>> pool.reset()
        >>> pool.samples
        0

        """

    def set_threads(self, n: int) -> None:
        """Set the workers push() steps the receivers on.

        The receivers' results do not change with it (header step 2); only the
        time a push takes does. A mutator's value, so it travels in the state
        blob (#2022).

        Parameters
        ----------
        n : int
            1 = serial, 0 = the online cores. Beside the receivers at most
            n_receivers + 1 run (1 for one receiver); where a dwell of the
            search ends, the search uses the requested count.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``threads refused: it must be >= 0 (0 = the online cores), and 1
            while a telemetry context is attached``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, frame=None)
        >>> pool.set_threads(1)
        >>> pool.threads
        1

        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across every receiver.

        Receiver i reports under "<prefix>.r<i>" exactly as
        dp_async_dsss_receiver_set_telemetry() describes, on the one context. A
        context is single-producer, so this needs one producer: it is refused
        unless push() runs on one worker (get_threads() 1), and while a context
        is attached set_threads() refuses more. Parallel telemetry, one context
        per receiver, is doppler#2547.

        A record is on the pushed sample its event closed on, however the input
        is cut into pushes; dp_tlm_set_now() before a push names its first
        sample. What a push leaves over, less than a group of code periods,
        runs with the next push and keeps its samples: where a caller's numbers
        jump between the two, it counts as lying directly before the new push.

        Whole or nothing: every receiver's names must fit before any registers
        on tlm (they are first attached to a scratch context), and a refusal
        leaves the pool on its previous context, or detached. The attachment is
        a request kept on the pool, so a receiver the controller resets keeps
        reporting under the same names.

        Parameters
        ----------
        tlm : object | None
            Context to attach, or NULL to detach every receiver.
        prefix : str
            Probe-name prefix; NULL means "pool".
        decim : int, default 1
            Emit every decim-th event on each probe; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed: the pool must run on one worker (threads
            1), decim must be >= 1, and every receiver's names must fit the
            prefix and the context's table``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import AsyncDsssPool
        >>> from doppler.telemetry import Telemetry
        >>> from doppler.wfm import Gold
        >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
        >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
        ...                      symbol_rate=2700.0, sample_rate=6.138e6,
        ...                      doppler_uncertainty=500.0, threads=1, frame=None)
        >>> tlm = Telemetry(1 << 16)
        >>> pool.set_telemetry(tlm, "pool")
        >>> sorted(p for p in tlm.probe_names if p.endswith(".state"))
        ['pool.r0.state', 'pool.r1.state']

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Ccsds415Pool has already been destroyed.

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

        Raises ``RuntimeError`` if the Ccsds415Pool has already been destroyed.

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
        ``RuntimeError`` if the Ccsds415Pool has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def threads(self) -> int:
        """Workers push() steps the receivers on, the calling thread included:
        what set_threads() asked for, at most n_receivers + 1 (1 for one
        receiver), and the online cores for 0. Where a dwell of the search
        ends, the search uses the requested count instead.
        """

    @property
    def n_receivers(self) -> int:
        """Receivers, fixed at create."""

    @property
    def samples(self) -> int:
        """Input samples pushed since create or reset: the pool's shared
        clock.
        """

    @property
    def released_lost(self) -> int:
        """Tracks that ended by the release rule, or by end()."""

    @property
    def released_duplicate(self) -> int:
        """Duplicate holders it reset."""

    @property
    def released_ghost(self) -> int:
        """Sidelobe ghosts it reset."""

    @property
    def coherent_bins(self) -> int:
        """The receivers' slow-time depth D, epochs per coherent block
        (dp_async_dsss_receiver_get_coherent_bins()); alike for all.
        """

    @property
    def search_periods(self) -> int:
        """Code periods the search was fed since create or reset: what one
        search cost.

        It advances only while a receiver is idle, because the search is fed then; with none idle it holds, so a pool whose receivers all hold a signal reads the same count push after push. It counts whole groups of periods (the controller steps a group at a time), and reset() sets it back to 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import Ccsds415Pool
        >>> from doppler.wfm import Ccsds415Frame, Gold
        >>> pool = Ccsds415Pool(np.asarray(Gold().generate(1023), np.uint8),
        ...                     n_receivers=1, threads=1)
        >>> pool.search_periods
        0

        """

    @property
    def chip_rate(self) -> float:
        """Chips a second the receiver was built for; worked out from the
        carrier where 0 was given.
        """

    @property
    def symbol_rate(self) -> float:
        """The constructor's `symbol_rate`."""

    @property
    def sample_rate(self) -> float:
        """Samples a second it is fed; worked out where 0 was given."""

    @property
    def m(self) -> int:
        """The constructor's `m`."""

    @property
    def cn0_dbhz(self) -> float:
        """Design C/N0, dB-Hz; worked out from symbol_rate where 0 was
        given.
        """

    @property
    def pfa(self) -> float:
        """The constructor's `pfa`."""

    @property
    def pd(self) -> float:
        """The constructor's `pd`."""

    @property
    def doppler_uncertainty(self) -> float:
        """The constructor's `doppler_uncertainty`."""

    @property
    def segments(self) -> int:
        """The constructor's `segments`."""

    @property
    def sps(self) -> int:
        """The constructor's `sps`."""

    @property
    def differential(self) -> int:
        """The constructor's `differential`."""

    @property
    def refine_max_error_db(self) -> float:
        """The constructor's `refine_max_error_db`."""

    @property
    def refine_samples_per_symbol(self) -> int:
        """The constructor's `refine_samples_per_symbol`."""

    @property
    def refine_design_margin_db(self) -> float:
        """The constructor's `refine_design_margin_db`."""

    @property
    def refine_n_fft(self) -> int:
        """The constructor's `refine_n_fft`."""

    @property
    def refine_zero_pad(self) -> int:
        """The constructor's `refine_zero_pad`."""

    @property
    def refine_sequential(self) -> bool:
        """The constructor's `refine_sequential`."""

    @property
    def refine_max_n_blocks(self) -> int:
        """The constructor's `refine_max_n_blocks`."""

    @property
    def carrier_freq_hz(self) -> float:
        """The constructor's `carrier_freq_hz`."""

    @property
    def reacquire(self) -> bool:
        """The constructor's `reacquire`."""

    @property
    def doppler_rate(self) -> float:
        """The constructor's `doppler_rate`."""

    @property
    def refine(self) -> bool:
        """The constructor's `refine`."""

    @property
    def fade_hold_s(self) -> float:
        """The hold time in force, seconds: `fade_hold_s`.

        Raises
        ------
        ValueError
            On assignment, if ``dp_async_dsss_pool_set_fade_hold_s`` refuses
            the value by returning non-zero. The exception message is
            ``fade_hold_s must be finite and >= 0, and at least one sample long
            with reacquire on``, with the return code appended.
        """
    @fade_hold_s.setter
    def fade_hold_s(self, value: float) -> None: ...
    @property
    def max_errors(self) -> int:
        """Wrong bits a frame's marker may have and still be found, the same
        for every receiver.
        """

    @property
    def target_errors(self) -> int:
        """Bad frames after which `enough` reads true."""

    @property
    def conf(self) -> float:
        """Confidence of fer()'s interval."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Ccsds415Pool":
        """Enter a context manager, returning this object.

        Lets a Ccsds415Pool be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        Ccsds415Pool
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Ccsds415Pool.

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
class DsssBurstReceiver:
    """Find each burst by its preamble, capture it and demodulate its frame,
    all behind one push().

    Give it the preamble and payload spreading codes and the frame description
    the transmitter spread (a `Frame` or `FrameDesc`): the frame's first field
    is the sync word the receiver correlates for and its layout is the frame's
    length, so no length is counted by hand. The description is copied, so it
    need not outlive the receiver. A description the receiver cannot use raises
    `ValueError` naming the rules. C: this is
    dp_dsss_burst_receiver_create_desc() without its `why` out-parameter, so a
    refusal is a NULL return; call the `_desc` form to be told why.

    Parameters
    ----------
    acq_code : NDArray[np.uint8]
        preamble code, 0/1 chips.
    data_code : NDArray[np.uint8]
        payload spreading code, 0/1 chips.
    frame : Any
        The frame description the transmitter spread (a Frame or a FrameDesc,
        built or not): its first field is the sync word the receiver correlates
        for, and its layout is the frame's length. Copied at construction, so
        it need not outlive the receiver.
    reps : int, default 5
        preamble code repetitions.
    spc : int, default 4
        samples per chip.
    chip_rate : float, default 1000000.0
        chips per second.
    cn0_dbhz : float, default DP_CORRELATOR_CN0_NONE
        design C/N0 for the acquisition, dB-Hz (or NaN).
    doppler_uncertainty : float, default 0.0
        Doppler search half-range, Hz (0 = native, half a cycle a code period).
    pfa : float, default 1e-3
        false-alarm probability, in (0, 1).
    pd : float, default 0.9
        detection probability, in (0, 1).
    carrier_hz : float, default 0.0
        the RF carrier, Hz: the chip clock then moves with the Doppler found,
        and the window captured for a burst holds the longest one in the range
        searched. 0 = the clock is taken as nominal. Any other value must be
        above the Doppler range searched, which is doppler_uncertainty and at
        least half a cycle a code period.
    max_rate : float, default 0.0
        the Doppler rate expected, cycles/sample^2.
    est_segments : int, default 10
        partials per acquisition period.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``DsssBurstReceiver:
        invalid parameter (need non-empty acq_code/data_code, reps >= 1, spc >=
        1, chip_rate > 0, cn0_dbhz finite or NaN, 0 < pfa < 1, 0 < pd < 1, and
        carrier_hz 0 or above the Doppler range searched) or a frame
        description whose first field is not known bits (empty, derived by a
        stage, a data field, covered by a stage, or named "preamble"), or whose
        stages emit a new stream (a convolutional code)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dsss import DsssBurstReceiver
    >>> from doppler.wfm import Frame
    >>> rng = np.random.default_rng(0)
    >>> acq = rng.integers(0, 2, 31).astype(np.uint8)
    >>> dat = rng.integers(0, 2, 8).astype(np.uint8)
    >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
    ...              crc="crc16")     # the 32-symbol frame the burst carries
    >>> rx = DsssBurstReceiver(acq, dat, desc, reps=4, spc=4)
    >>> rx.n_bursts
    0

    """

    def __init__(
        self,
        acq_code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        data_code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        frame: object,
        reps: int = 5,
        spc: int = 4,
        chip_rate: float = 1000000.0,
        cn0_dbhz: float = ...,
        doppler_uncertainty: float = 0.0,
        pfa: float = 1e-3,
        pd: float = 0.9,
        carrier_hz: float = 0.0,
        max_rate: float = 0.0,
        est_segments: int = 10,
    ) -> None: ...
    def push(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Stream raw cf32 samples and get back the FRAME BITS of every burst
        that completed. Samples feed the embedded burst search (a Correlator)
        and are retained in a history ring; when a detection fires, the refine
        stage correlates the whole preamble to recover the exact preamble start
        -- the one quantity acquisition structurally cannot report, since its
        code_phase is a lag modulo one code period -- and the burst is
        demodulated the moment its last sample has arrived. Every sample is
        consumed and every burst that completes is returned by the call that
        completed it, with frames concatenated: burst i occupies frame_syms
        bits starting at i*frame_syms, and events() returns the matching record
        for each. The bits are the frame as RECEIVED -- sync word first, every
        symbol after it -- because this object stops at decisions: undoing the
        frame (a CRC, an outer code, a randomiser) needs its description and is
        `wfm.Frame.deframe`'s job. An empty return is normal, not an error: it
        means no burst completed in this call. Accepts any block size -- the
        history ring is a contiguous window over the stream and is never reset
        between bursts, so a payload whose tail falls outside one call is
        completed by a later one.

        Retains x in the history ring and feeds the embedded acquisition. When
        a detection fires, the refine stage correlates the whole preamble to
        recover the exact preamble start -- the quantity acquisition
        structurally cannot report, its code phase being a lag modulo one code
        period -- and the burst is demodulated once its last sample has
        arrived.

        EVERY SAMPLE OF x IS CONSUMED, and every burst that completes is
        returned by the call that completed it. Payloads are concatenated, so
        burst `i` occupies `out` from `i*frame_syms`, and `events()` returns
        the matching record for each. Returning 0 is normal, not an error: it
        means no burst completed in this call.

        This is the contract doppler#1008 broke. push() used to return at most
        one burst per call AND abandon the rest of its input to do it, so a
        block carrying several bursts lost all but the first -- measured at 6/6
        decoded with 333-sample blocks against 1/6 with one large one. The
        history ring is a contiguous window over the stream and is never reset
        between bursts, so a payload whose tail falls outside one call is
        completed by a later one.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input samples (cf32), x_len long.
        out : npt.NDArray[np.uint8] | None
            Payload bits, caller-owned, max_out long.

        Returns
        -------
        NDArray[np.uint8]
            Bits written to out -- `n_bursts_returned * frame_syms`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssBurstReceiver
        >>> from doppler.wfm import Frame
        >>> rng = np.random.default_rng(0)
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
        ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
        >>> rx = DsssBurstReceiver(
        ...     rng.integers(0, 2, 31).astype(np.uint8),
        ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
        >>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
        >>> bits.size            # silence carries no burst
        0

        """

    def push_max_out(self, x_len: int, /) -> int:
        """Max bits push() can write for an input of x_len samples.

        push() returns EVERY burst it completed, so the bound scales with the
        input: distinct bursts cannot overlap, so they are at least one window
        apart, and a push of x_len samples can complete at most
        `x_len/window_len + 1` of them -- plus every detection already queued
        from an earlier call, which is `q_cap`.

        Parameters
        ----------
        x_len : int
            Number of input samples the caller is about to push.

        Returns
        -------
        int
            `(x_len/window_len + 1 + q_cap) * frame_syms`.
        """

    def llrs(
        self,
        count: int = 1,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """The SOFT bits of every burst the last push() returned, concatenated:
        burst i occupies llr[i*frame_syms:(i+1)*frame_syms], in the same order
        as push()'s payloads and events()' rows. `mpsk_soft_demap`'s convention
        — positive means bit 0, so `L < 0` reproduces exactly the bits push()
        returned, which is asserted rather than assumed. Spans the WHOLE frame
        rather than the payload alone, because a code covers what its
        description says it covers and a decoder needs the bits the code
        protects. Scaled by the burst's own noise estimate: a Viterbi is
        invariant to a positive scale, but LLRs from different bursts are not
        comparable without one. Valid until the next push(), reset() or
        set_state().

        `crealf(sym * derot)` IS the log-likelihood ratio up to a scale, and
        the demodulator used to compute it, slice it to one bit and free it. A
        hard decision throws away roughly 2 dB of the coding gain a soft-input
        decoder exists to deliver (`mpsk_soft_demap`'s own docstring), which is
        what makes a coded burst worth coding.

        Concatenated the same way push()'s payloads are, one row of
        `frame_syms` per burst: burst i starts at `i * frame_syms`, in the
        order events() reports. The convention is `mpsk_soft_demap`'s —
        positive means bit 0, so `L < 0` reproduces exactly the bits push()
        returned. Spans the WHOLE frame rather than the payload alone, because
        a code covers what its description says it covers.

        Valid until the next push(), reset() or set_state(); deliberately not
        serialized, for the same reason events() is not: it describes one call.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.float32] | None
            Receives the LLRs.

        Returns
        -------
        NDArray[np.float32]
            LLRs written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssBurstReceiver
        >>> from doppler.wfm import Frame
        >>> rng = np.random.default_rng(0)
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
        ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
        >>> rx = DsssBurstReceiver(
        ...     rng.integers(0, 2, 31).astype(np.uint8),
        ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
        >>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
        >>> len(bits), len(rx.llrs(rx.llrs_max_out(1)))   # nothing decoded
        (0, 0)

        """

    def llrs_max_out(self, n: int, /) -> int:
        """Max LLRs llrs() writes: frame bits x the bursts the last push
        returned.

        Parameters
        ----------
        n : int
            Ignored, as in llrs().

        Returns
        -------
        int
            LLRs the last push() produced (`bursts * frame_syms`); 0 after
            create, reset() or set_state().
        """

    def events(
        self,
        count: int = 1,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """The event record for each burst the last push() returned. Row i
        describes the frame at bits[i*frame_syms ...] of that push. Valid until
        the next push(), reset() or set_state().

        Row `i` describes the payload at `out[i*frame_syms ...]` of that push.
        A single push can complete many bursts and each needs its own event, so
        these are a list rather than the scalar read-backs -- those still exist
        and still describe the LAST burst, but they cannot speak for the
        others.

        `checked`, `units`, `ok`, `corrected` and `symbols` are what the
        frame's own `check()` counts. With an outer code, `symbols` rises
        before frames are lost. The bits push() returned are as received, not
        repaired: `deframe()` gives the repaired ones.

        Valid until the next push(), reset() or set_state(). Deliberately not
        serialized: it describes one call, and keeping it out of the blob is
        what holds state_bytes() to a pure function of configuration.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[Any] | None
            Records, caller-owned, max_out long.

        Returns
        -------
        NDArray[Any]
            Records written to out -- `min(events_max_out(), max_out)`.

            One row per `dp_dsss_br_event_t` record, with fields:

            preamble_start : int
                Refined stream position of the preamble.
            doppler_hz_est : float
                Signed coarse Doppler, Hz.
            doppler_res_hz : float
                Acquisition's native bin width, Hz.
            cn0_dbhz_est : float
                C/N0 estimate from the hit, dB-Hz.
            est_freq_hz : float
                Demod's residual-frequency estimate.
            est_rate_hz : float
                Demod's chirp-rate estimate.
            demod_cn0_dbhz : float
                Demod's C/N0, dB-Hz, channel-referred.
            demod_timing_chips : float
                Start error the demod measured, chips.
            frame_valid : int
                1 when every check in the frame came out good, a repaired codeword included. 0 when one did not, or the frame has none.
            checked : int
                stages undone, as FrameCheck has it
            units : int
                checks made: one a CRC, one a codeword; 0 when nothing in the frame can be checked
            ok : int
                checks that came out good
            corrected : int
                codewords that needed and received repair
            symbols : int
                symbol errors repaired: margin being spent

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssBurstReceiver
        >>> from doppler.wfm import Frame
        >>> rng = np.random.default_rng(0)
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
        ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
        >>> rx = DsssBurstReceiver(
        ...     rng.integers(0, 2, 31).astype(np.uint8),
        ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
        >>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
        >>> len(rx.events()) == bits.size // 32   # one record per payload
        True

        """

    def events_max_out(self) -> int:
        """Max records events() writes: one per burst the last push() returned.

        Returns
        -------
        int
            The number of bursts the most recent push() completed.
        """

    def configure_search_raw(self, doppler_bins: int, n_noncoh: int) -> None:
        """Pin the embedded burst search (a Correlator)'s search grid directly,
        bypassing the auto-sizing -- the escape hatch for a caller who wants a
        specific (doppler_bins, n_noncoh). Forwards to the engine unchanged.

        The escape hatch for a caller who wants a specific (doppler_bins,
        n_noncoh) rather than the grid the cn0_dbhz/pfa/pd sizing chooses.
        Forwards to the embedded engine unchanged.

        Parameters
        ----------
        doppler_bins : int
            Coherent depth to pin, in `[1, reps]`.
        n_noncoh : int
            Non-coherent looks to combine.

        Raises
        ------
        ValueError
            If the C call returns ``DP_ERR_INVALID``. The exception message is
            ``configure_search_raw: doppler_bins must lie in 1..reps, n_noncoh
            in 1..DP_CORRELATOR_N_NONCOH_SAFETY_CEILING, and non-coherent looks
            (n_noncoh > 1) need rate_hypotheses 1; and n_noncoh x doppler_bins
            must not exceed the code periods refine reaches back (k_lo)``.
        MemoryError
            If the C call returns ``DP_ERR_MEMORY``. The exception message is
            ``configure_search_raw: rebuilding the engine's grid could not
            allocate; the engine keeps its prior grid``.
        ValueError
            If the C call returns any other non-zero status. The exception
            message is ``configure_search_raw failed``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssBurstReceiver
        >>> from doppler.wfm import Frame
        >>> rng = np.random.default_rng(0)
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
        ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
        >>> rx = DsssBurstReceiver(
        ...     rng.integers(0, 2, 31).astype(np.uint8),
        ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
        >>> rx.configure_search_raw(doppler_bins=1, n_noncoh=1)

        """

    def reset(self) -> None:
        """Return to the searching state: resets the embedded acquisition,
        drops the history ring's contents and clears every read-back, so a
        fresh stream cannot inherit the previous burst's verdict. Construction
        parameters are untouched.

        Resets the embedded acquisition, discards the retained look-back, and
        clears all the event fields, so a fresh stream cannot inherit the
        previous burst's verdict. The lifetime counters (`n_bursts`, `dropped`)
        deliberately survive -- a reset that zeroed them could hide that this
        receiver had already lost samples. Construction parameters are
        untouched.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dsss import DsssBurstReceiver
        >>> from doppler.wfm import Frame
        >>> rng = np.random.default_rng(0)
        >>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
        ...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
        >>> rx = DsssBurstReceiver(
        ...     rng.integers(0, 2, 31).astype(np.uint8),
        ...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
        >>> _ = rx.push(np.zeros(1024, dtype=np.complex64))
        >>> rx.reset()

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the DsssBurstReceiver has already been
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

        Raises ``RuntimeError`` if the DsssBurstReceiver has already been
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
        ``RuntimeError`` if the DsssBurstReceiver has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def preamble_start(self) -> int:
        """Stream-absolute preamble start of the most recent burst, samples."""

    @property
    def doppler_hz_est(self) -> float:
        """Signed coarse Doppler of the most recent burst, from acquisition."""

    @property
    def doppler_res_hz(self) -> float:
        """Width of the coarse Doppler estimate (acquisition's bin), Hz."""

    @property
    def cn0_dbhz_est(self) -> float:
        """Acquisition's C/N0 estimate for the most recent burst."""

    @property
    def est_freq_hz(self) -> float:
        """The demodulator's residual-frequency estimate, most recent burst."""

    @property
    def est_rate_hz(self) -> float:
        """The demodulator's Doppler-rate estimate, most recent burst."""

    @property
    def demod_cn0_dbhz(self) -> float:
        """The demodulator's C/N0 for the last completed burst, dB-Hz, referred
        to the CHANNEL: measured on the decoded symbols and corrected for the
        sub-chip start error `demod_timing_chips` reports. Distinct from
        `cn0_dbhz_est`, which is ACQUISITION's saturating lower bound from the
        hit; this one is a measurement, and the two are named for their stage
        rather than by word order so they cannot be confused. Replaces
        `est_snr_db`, which was never an SNR (doppler#1304).
        """

    @property
    def demod_timing_chips(self) -> float:
        """Burst-start error the demodulator measured on the last completed
        burst, in chips, signed. Whole samples were removed before despreading;
        the remaining fraction of a sample is what `demod_cn0_dbhz` is
        corrected for. Acquisition resolves a start to one SAMPLE, so a
        non-zero residual here is structural.
        """

    @property
    def frame_valid(self) -> bool:
        """Whether the most recent window's frame passed its check: the verdict
        of the frame's own `check()`, with a randomizer undone and a codeword
        repaired where it can be. The verdict that decides whether the window
        OWNS its span: a failed window is given back to the capture
        (`release`), so a decoy ahead of a real burst cannot swallow it
        (doppler#1181). A frame with nothing to check is never valid: its bits
        are still returned, and every window is released (doppler#1769). Per
        burst, read `events()['frame_valid']`.
        """

    @property
    def min_gap(self) -> int:
        """Dead air to leave BETWEEN bursts, in samples — edge to edge.

        The number a caller placing bursts actually wants, derived by the capture
        rather than left as a rule to apply: `refine_span + reps*code_period -
        burst_len`, floored at zero. With `carrier_hz` set a burst's length moves with
        its Doppler, and the gap grows by the few samples between the longest and the
        shortest burst in the range searched. Bursts spaced by exactly this all decode:
        measured at a 255-chip code, `reps=5`, `spc=2` over 40 lead offsets, every
        burst at its exact sample (doppler#1514). It is a guarantee, not the edge:
        at that geometry bursts an eighth of it apart decode too (doppler#1530).
        """

    @property
    def refine_span(self) -> int:
        """Coalescing window, in samples -- the reach over which two detections
        are ONE preamble.

        Both sides of that test are burst STARTS (resolved code epochs), so this
        bounds start-to-start separation, NOT the dead air between bursts: the two
        differ by a whole burst plus the detection lag. **Read `min_gap` for the
        gap to leave**; it is derived from this reach (doppler#1172). How much the
        reach matters depends on the burst: at a 255-chip code, `reps=5`, `spc=2`
        it is 12240 samples, and 8316-sample bursts with 600 samples of dead air
        between them (against the 3924 `min_gap` asks for) decode 2 of 7; the same
        code with a 2053-symbol frame gives 261228-sample bursts, 21.3x the reach,
        and every spacing down to zero dead air decodes 7 of 7 (doppler#1085).
        """

    @property
    def retain_span(self) -> int:
        """History kept per anchor, in samples -- the MINIMUM TRAILING CONTEXT.

        `refine_span` plus one whole burst, the longest the Doppler search can find
        when `carrier_hz` is set. A burst closer than this to the end of
        what has been pushed is held rather than emitted, because refine cannot yet
        see the samples it needs. Feed at least this many more, or the last burst of
        a capture never comes out. At the geometry above the boundary is sharp: 20500
        trailing samples against a `retain_span` of 20556 loses the burst.
        """

    @property
    def pending(self) -> int:
        """Detections held because their burst window has not fully arrived.

        `push()` emits nothing for these on purpose -- a burst is returned when it
        is complete, not when it is guessed at. Feed more samples and it comes out
        bit-exact, wherever the split fell.

        Read it at the END of a stream. A caller closing a file or a socket while
        this is non-zero is discarding a burst that would have decoded, and nothing
        else distinguishes that from an empty capture: `dropped` counts look-back
        abandoned with a burst, `n_bursts` counts what was demodulated, and a
        truncated burst is neither.
        """

    @property
    def dropped(self) -> int:
        """Samples of look-back the capture discarded while a queued burst
        still needed them -- never refused input, which push() does not do. A
        LOST BURST, not a statistic -- a lifetime count that survives
        reset().
        """

    @property
    def n_bursts(self) -> int:
        """Bursts demodulated over this receiver's lifetime."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "DsssBurstReceiver":
        """Enter a context manager, returning this object.

        Lets a DsssBurstReceiver be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        DsssBurstReceiver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the DsssBurstReceiver.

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

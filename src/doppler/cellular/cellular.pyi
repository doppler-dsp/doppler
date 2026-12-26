# cellular/cellular.pyi — type stubs for the cellular C extension.
from typing import Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class Downlink:
    """Create a Downlink: one radio frame's layout for a standard and a cell,
    built onto its own Ofdm.

    Every argument has a standard default: `standard = DP_CELLULAR_LTE` and the
    zeros alone give LTE's 20 MHz carrier at 30.72 MHz.

    Parameters
    ----------
    standard : Literal["lte", "nr"], default "lte"
        `lte` (TS 36.211) or `nr` (TS 38.211, 15 kHz, normal prefix).
        One of ``"lte"``, ``"nr"``.
    n_rb : int, default 0
        Resource blocks the carrier occupies: LTE 6 to 110; NR 20 to 270, from
        the first carrier its 20-block SS/PBCH block fits. 0 (the default) is
        the standard's 20 MHz carrier, 100 for LTE and 106 for NR.
    cell_id : int, default 0
        N_ID^cell: LTE 0 to 503, NR 0 to 1007. Selects the reference signal's
        sequence and shift and the primary sync signal's root.
    constellation : Literal["qpsk", "qam16", "qam64", "qam256"], default "qam64"
        The payload's constellation, the same on every resource block.
        One of ``"qpsk"``, ``"qam16"``, ``"qam64"``, ``"qam256"``.
    n_fft : int, default 0
        The transform length; the sample rate is `n_fft * 15 kHz`. A multiple
        of 128 holding the occupied subcarriers. 0 (the default) is the
        smallest power of two that holds them: 2048 (30.72 MHz) at 100 or 106
        resource blocks.
    control_symbols : int, default 0
        OFDM symbols of control region at the start of each subframe, carried
        as QPSK stand-ins: 1 to 3, or 2 to 4 for LTE at 10 resource blocks or
        fewer (TS 36.211 Table 6.7-1; NR's CORESET, TS 38.211 7.3.2.2). 0 (the
        default) is LTE's 2 or NR's 1.
    window : int, default 0
        The cross-fade at each OFDM symbol boundary in samples, as `Ofdm`'s; no
        longer than the shortest prefix. 0 (the default) is none.

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``the Downlink is refused`` when it gives none.

    Examples
    --------
    >>> from doppler.cellular import Downlink
    >>> d = Downlink()                      # LTE, 20 MHz
    >>> d.fs, d.frame_len, d.n_rb
    (30720000.0, 307200, 100)
    >>> Downlink(standard="nr").n_rb        # NR's 20 MHz carrier
    106
    >>> Downlink(standard="nr", n_rb=15)
    Traceback (most recent call last):
        ...
    ValueError: n_rb is 20 to 270 for nr

    """

    def __init__(
        self,
        standard: Literal["lte", "nr"] = "lte",
        n_rb: int = 0,
        cell_id: int = 0,
        constellation: Literal["qpsk", "qam16", "qam64", "qam256"] = "qam64",
        n_fft: int = 0,
        control_symbols: int = 0,
        window: int = 0,
    ) -> None: ...
    def reset(self) -> None:
        """Nothing to reset: a Downlink holds no running state. Each
        dp_cellular_frame() starts its Ofdm at the frame's first symbol.
        """

    def points(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """A radio frame's points in the order its layout takes them, symbol by
        symbol and by ascending subcarrier, fixed entries excluded: the points
        `Ofdm` modulates. From `data_bits` payload bits, one an element.
        Refuses with `ValueError` naming why.

        Symbol by symbol, by ascending subcarrier, every element that is not
        fixed: a payload element maps `bits` payload bits by 3GPP's mapper at
        `constellation`, a stand-in 2 bits as QPSK. Fixed entries are the
        modulator's and are not among them. These are exactly the points
        dp_ofdm_modulate() takes to render the frame through this object's
        layout.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            `data_bits` payload bits, one an element, each 0 or 1.
        out : npt.NDArray[np.complex64] | None
            Receives `n_points` points.

        Returns
        -------
        NDArray[np.complex64]
            `n_points`, or -1 on a refusal: n_in is not `data_bits`, a bit is
            not 0 or 1, or max_out is short.

        Raises
        ------
        ValueError
            If the C call returns a negative value. The exception message is
            the reason the C call gives, or ``the payload is not data_bits bits
            of 0 and 1``, with the return code appended (gh-869), when it gives
            none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.cellular import Downlink
        >>> d = Downlink(n_rb=6, constellation="qpsk")
        >>> p = d.points(np.zeros(d.data_bits, np.uint8))
        >>> len(p) * 2 == d.data_bits          # QPSK and stand-ins: 2 bits each
        True
        >>> bool(np.allclose(p, (1 + 1j) / np.sqrt(2)))   # 00 is (1 + j)/sqrt 2
        True

        """

    def points_max_out(self, n_in: int, /) -> int:
        """The points dp_cellular_points() writes: `n_points`, whatever n_in
        is.

        Parameters
        ----------
        n_in : int
            Ignored: a frame's point count is the layout's.

        Returns
        -------
        int
            The frame's payload and stand-in elements.
        """

    def frame(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """A radio frame's samples, `frame_len` complex64 at `fs`, from
        `data_bits` payload bits (one per element). Refuses with `ValueError`
        naming why.

        Maps the bits as dp_cellular_points() does and modulates them through
        the layout from its first symbol: `frame_len` samples at `fs`, unit
        mean power over the occupied band. Each call is one frame on its own,
        so a window rises from silence at its start and the tail past its end
        is dropped. dp_cellular_frame_tail() keeps it, for frames played back
        to back.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            `data_bits` payload bits, one an element, each 0 or 1.
        out : npt.NDArray[np.complex64] | None
            Receives `frame_len` samples.

        Returns
        -------
        NDArray[np.complex64]
            `frame_len`, or -1 on a refusal, as dp_cellular_points().

        Raises
        ------
        ValueError
            If the C call returns a negative value. The exception message is
            the reason the C call gives, or ``the payload is not data_bits bits
            of 0 and 1``, with the return code appended (gh-869), when it gives
            none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.cellular import Downlink
        >>> d = Downlink(standard="nr", n_rb=24)
        >>> rng = np.random.default_rng(1)
        >>> x = d.frame(rng.integers(0, 2, d.data_bits, dtype=np.uint8))
        >>> len(x) == d.frame_len == round(d.fs / 100)
        True
        >>> round(float(np.mean(np.abs(x) ** 2)), 2)
        1.0

        """

    def frame_max_out(self, n_in: int, /) -> int:
        """The samples dp_cellular_frame() writes: `frame_len`, whatever n_in
        is.

        Parameters
        ----------
        n_in : int
            Ignored: a frame's length is the layout's.

        Returns
        -------
        int
            `frame_len`.
        """

    @property
    def data_bits(self) -> int:
        """Payload bits a radio frame takes: every resource element that is not
        a reference or sync signal, at the constellation's bits, and stand-ins
        at QPSK's 2.
        """

    @property
    def frame_len(self) -> int:
        """Samples in a radio frame, `fs * 10 ms`."""

    @property
    def fs(self) -> float:
        """The sample rate in Hz, `n_fft * 15 kHz`."""

    @property
    def n_rb(self) -> int:
        """Resource blocks, the default resolved: 100 for LTE and 106 for NR
        when 0 was given.
        """

    @property
    def n_fft(self) -> int:
        """The transform length, the default resolved: the smallest power of
        two, at least 128, that holds the occupied subcarriers when 0 was
        given.
        """

    @property
    def control_symbols(self) -> int:
        """The control region's OFDM symbols, the default resolved: LTE's 2 or
        NR's 1 when 0 was given.
        """

    @property
    def n_points(self) -> int:
        """Points a radio frame takes, the length `points` returns: the payload
        and stand-in resource elements.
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

    def __enter__(self) -> "Downlink":
        """Enter a context manager, returning this object.

        Lets a Downlink be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Downlink
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Downlink.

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
class Gold3gpp:
    """3GPP's pseudo-random sequence `c(n)` as a Gold generator: the `Gold3gpp`
    view's constructor.

    TS 36.211 7.2 and TS 38.211 5.2.1 print the same sequence: `c(n) = (x1(n +
    Nc) + x2(n + Nc)) mod 2` with `Nc = 1600`, `x1(n + 31) = (x1(n + 3) +
    x1(n)) mod 2`, `x2(n + 31) = (x2(n + 3) + x2(n + 2) + x2(n + 1) + x2(n))
    mod 2`, `x1(0) = 1` and `x1(n) = 0` for `n = 1 .. 30`, and `c_init = sum
    x2(i) 2^i` for `i = 0 .. 30`.

    That is a length-31 dp_gold_state_t. A register outputs its top stage and
    takes the feedback at stage 1, so `x(n)` sits at bit 30 and `x(n + k)` at
    bit `30 - k`. Register A's taps are bits 30 and 27 and its seed `1 << 30`;
    register B's taps are bits 30 to 27 and its seed is c_init with its 31 bits
    reversed. The generator is then stepped `Nc` times and the registers become
    the seeds, so the first chip dp_gold_generate() returns is `c(0)`, and
    dp_gold_reset() returns to it. gold_core.h names no standard: this
    constructor is the cellular module's, and the state is the Gold's, freed by
    dp_gold_destroy().

    `c_init = 0` is the standard's too (NR's PBCH scrambling at cell id 0):
    `x2` is then zero throughout and `c(n)` is `x1(n + Nc)`. Gold's own
    create() refuses a zero seed, so this constructor loads it itself.

    Parameters
    ----------
    c_init : int, default 0
        The standard's c_init, 0 to 2**31 - 1: the second register's initial
        value, x2(i) at 2**i.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``c_init is 0 to 2**31
        - 1``.

    Examples
    --------
    >>> from doppler.cellular import Gold3gpp
    >>> g = Gold3gpp(c_init=1)
    >>> g.generate(16).tolist()          # c(0) .. c(15)
    [0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 1]
    >>> g.reset()
    >>> g.generate(4).tolist()           # reset() returns to c(0)
    [0, 0, 0, 0]
    >>> Gold3gpp(c_init=2**31)
    Traceback (most recent call last):
        ...
    ValueError: c_init is 0 to 2**31 - 1

    """

    def __init__(self, c_init: int = 0) -> None: ...
    def reset(self) -> None:
        """Reset Gold to its post-create state. Reloads both LFSR registers
        from their original seeds so the sequence restarts from chip 0. Useful
        for reproducible captures without re-allocating.

        Examples
        --------
        >>> from doppler.wfm import Gold
        >>> import numpy as np
        >>> g = Gold()
        >>> a = g.generate(8).copy()
        >>> g.reset()
        >>> np.array_equal(a, g.generate(8))
        True

        """

    def generate(
        self,
        count: int = 1,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Generate ``n`` chips into ``out`` and advance both LFSRs by ``n``
        positions. Each element of ``out`` is 0 or 1. Requesting more than one
        period is valid — the sequence simply wraps around. The Python binding
        returns a zero-copy NumPy uint8 view over a pre-allocated buffer; copy
        the result before calling generate again if you need a snapshot.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.uint8] | None
            Output buffer of at least ``n`` uint8 elements; each element
            receives 0 or 1.

        Returns
        -------
        NDArray[np.uint8]
            min(n, max_out) chips.

        Examples
        --------
        >>> from doppler.wfm import Gold
        >>> import numpy as np
        >>> g = Gold()
        >>> chips = g.generate(1023)
        >>> len(chips)
        1023

        """

    def generate_max_out(self) -> int:
        """Output capacity hint for dp_gold_generate(): always 0.

        The chip count is the caller-requested n of dp_gold_generate(), so
        there is no fixed per-call maximum; size the output buffer to n.

        Returns
        -------
        int
            0, meaning "no fixed bound; the output length is n".
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Gold3gpp has already been destroyed.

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

        Raises ``RuntimeError`` if the Gold3gpp has already been destroyed.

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
        ``RuntimeError`` if the Gold3gpp has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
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

    def __enter__(self) -> "Gold3gpp":
        """Enter a context manager, returning this object.

        Lets a Gold3gpp be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Gold3gpp
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Gold3gpp.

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

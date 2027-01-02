# detection/detection.pyi — type stubs for the detection C extension.
from typing import Any, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class SyncHit(tuple[int, int, int, int]):
    """Where a marker was found, and in which polarity. `found` is the verdict:
    the other three fields mean nothing without it, which is why the record
    carries it rather than spelling a miss as a sentinel offset.

    Attributes
    ----------
    found : int
        A marker was found: 1 yes, 0 no.
    offset : int
        Bit index where the marker starts.
    inverted : int
        The stream is complemented — a BPSK carrier recovered through a 180-degree ambiguity delivers every bit inverted, and a marker no randomiser covers is the only thing in a frame that can report it.
    errors : int
        Hamming distance to the marker at that offset, in the polarity reported.
    """

    @property
    def found(self) -> int:
        """A marker was found: 1 yes, 0 no."""

    @property
    def offset(self) -> int:
        """Bit index where the marker starts."""

    @property
    def inverted(self) -> int:
        """The stream is complemented — a BPSK carrier recovered through a
        180-degree ambiguity delivers every bit inverted, and a marker no
        randomiser covers is the only thing in a frame that can report it.
        """

    @property
    def errors(self) -> int:
        """Hamming distance to the marker at that offset, in the polarity
        reported.
        """

@final
class LockReport(tuple[float, float, float, float, float, float]):
    """What the watched flags' verify counts give. The drop figures count only
    time on a good signal and the declare figures only time on noise. The
    declare figures are bounds, however the flags are related. The two times
    assume level thresholds; a gap between them makes the real times longer.

    Attributes
    ----------
    drop_chance : float
        Chance of a false drop in the span.
    drop_gap : float
        Average seconds between false drops.
    declare_chance : float
        At most this chance of a false declare in the span.
    declare_gap : float
        At least this many seconds between false declares, on average.
    loss_time : float
        Average seconds until a vanished signal is reported.
    declare_time : float
        Average seconds for the slowest flag to declare on a good signal.
    """

    @property
    def drop_chance(self) -> float:
        """Chance of a false drop in the span."""

    @property
    def drop_gap(self) -> float:
        """Average seconds between false drops."""

    @property
    def declare_chance(self) -> float:
        """At most this chance of a false declare in the span."""

    @property
    def declare_gap(self) -> float:
        """At least this many seconds between false declares, on average."""

    @property
    def loss_time(self) -> float:
        """Average seconds until a vanished signal is reported."""

    @property
    def declare_time(self) -> float:
        """Average seconds for the slowest flag to declare on a good signal."""

@final
class DetOnmid(tuple[int, float, int, int]):
    """A two-sample on-time and mid lock's sizing, one record per operating
    point. The block is `avgs` looks, each a per-symbol statistic averaged over
    the block; `threshold` is the block mean the lock compares against. A block
    over threshold counts toward a declare and a block under it toward a drop:
    `n_up` consecutive blocks over declare the lock, and `n_down` consecutive
    blocks under drop it. A refused operating point returns avgs == 0 with the
    other fields zero.

    Attributes
    ----------
    avgs : int
        looks (symbols) per block
    threshold : float
        block-mean threshold
    n_up : int
        consecutive blocks over threshold to declare
    n_down : int
        consecutive blocks under threshold to drop
    """

    @property
    def avgs(self) -> int:
        """looks (symbols) per block"""

    @property
    def threshold(self) -> float:
        """block-mean threshold"""

    @property
    def n_up(self) -> int:
        """consecutive blocks over threshold to declare"""

    @property
    def n_down(self) -> int:
        """consecutive blocks under threshold to drop"""

@final
class DetRate(tuple[float, float, float, float, float, float]):
    """A rate from a fixed number of trials, with its two-sided interval. With
    no trials `p_hat` is NaN and the limits are 0 and 1.

    Attributes
    ----------
    p_hat : float
        successes / trials; NAN with no trials
    lo : float
        lower limit, never below 0
    hi : float
        upper limit, never above 1
    conf : float
        two-sided confidence used
    successes : float
        as given
    trials : float
        as given
    """

    @property
    def p_hat(self) -> float:
        """successes / trials; NAN with no trials"""

    @property
    def lo(self) -> float:
        """lower limit, never below 0"""

    @property
    def hi(self) -> float:
        """upper limit, never above 1"""

    @property
    def conf(self) -> float:
        """two-sided confidence used"""

    @property
    def successes(self) -> float:
        """as given"""

    @property
    def trials(self) -> float:
        """as given"""

@final
class LockDet:
    """LockDet component.

    Parameters
    ----------
    up_thresh : float, default 1.0
        up_thresh constructor parameter.
    down_thresh : float, default 1.0
        down_thresh constructor parameter.
    n_up : int, default 1
        n_up constructor parameter.
    n_down : int, default 1
        n_down constructor parameter.

    Examples
    --------
    Create with defaults:

    >>> from doppler.detection import LockDet
    >>> obj = LockDet()

    """

    def __init__(
        self,
        up_thresh: float = 1.0,
        down_thresh: float = 1.0,
        n_up: int = 1,
        n_down: int = 1,
    ) -> None: ...
    def step(self, x: float, /) -> int:
        """Feed one look of the lock metric; return the current decision.

        Unlocked: a hit (`x > up_thresh`) advances the verify run and the
        n_up-th consecutive hit declares lock; any miss resets the run. Locked:
        a miss (`x < down_thresh`) advances the run and the n_down-th
        consecutive miss drops the lock; any hit (`x >= down_thresh`) resets
        it. A metric inside the `[down_thresh, up_thresh]` band is sticky — it
        neither advances a declare nor a drop.

        A **non-finite look is a miss in both states**: it never advances a
        declare, and while locked it advances the drop run like any other miss.
        An unknown lock is not a lock, which is the rule util_core.h states for
        lock statistics generally. So a metric that goes NaN drops the lock
        after n_down looks rather than holding it lit indefinitely.

        Parameters
        ----------
        x : float
            Lock metric for this look. Non-finite counts as a miss.

        Returns
        -------
        int
            Decision after this look (1 = locked, 0 = not).

        Examples
        --------
        >>> from doppler.detection import LockDet
        >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=3)
        >>> [d.step(2.0), d.step(2.0)]     # declared on the 2nd straight hit
        [0, 1]
        >>> d.step(1.3)                    # in the hysteresis band: stays up
        1
        >>> [d.step(1.0), d.step(1.0), d.step(1.0)]  # 3rd straight miss drops
        [1, 1, 0]

        """

    def steps(
        self,
        x: npt.NDArray[np.float64],
        out: npt.NDArray[np.int32] | None = None,
    ) -> NDArray[np.int32]:
        """Run a block of lock-metric looks through the detector. Applies
        dp_lockdet_step() to each look in turn, so the decision flag and the
        in-flight verify run carry across the block exactly as they would look
        by look — a signal can be processed in frames of any size with no seam.

        Parameters
        ----------
        x : npt.NDArray[np.float64]
            Lock-metric looks, one scalar per look (length >= n).

        Returns
        -------
        NDArray[np.int32]
            Output.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.detection import LockDet
        >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)
        >>> x = np.array([2.0, 2.0, 1.0, 2.0])   # declares on the 2nd hit
        >>> d.steps(x).tolist()
        [0, 1, 1, 1]

        """

    def configure(
        self,
        up_thresh: float,
        down_thresh: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune thresholds and verify counts; a live lock survives, the
        in-flight verify run restarts under the new config.

        The current locked flag survives (a live lock is not dropped by a
        re-tune); the in-flight verify counter is cleared so the next run is
        counted entirely under the new config.

        Parameters
        ----------
        up_thresh : float
            Declare threshold (hit when metric > up_thresh).
        down_thresh : float
            Drop threshold (miss when metric < down_thresh).
        n_up : int
            Consecutive hits to declare; clamped to >= 1.
        n_down : int
            Consecutive misses to drop; clamped to >= 1.

        Examples
        --------
        >>> from doppler.detection import LockDet
        >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)
        >>> d.configure(up_thresh=3.0, down_thresh=2.5, n_up=1, n_down=1)
        >>> d.up_thresh          # thresholds re-tuned in place
        3.0
        >>> d.step(4.0)          # a single hit now declares (n_up=1)
        1

        """

    def set_rates(
        self,
        interval: float,
        p_miss: float,
        p_false: float,
    ) -> None:
        """State how often this detector checks, and how often a check is
        wrong.

        A detector sees only numbers, so it cannot know what its thresholds
        were sized for. Whoever sized them says so here, and the verify counts
        can then be sized for a chance over a span of time. The decision itself
        does not read these.

        The interval is in samples into whatever feeds the detector, because an
        object that tracks has no sample rate; whoever sizes the counts
        supplies it (dp_lock_flag_t::rate). A detector stepped by hand may
        count in anything, seconds included.

        Each check must be independent of the last: a statistic smoothed over
        many looks and checked on every one of them repeats itself, and rates
        stated for it promise more than it delivers.

        Every call that moves a threshold clears all three (dp_lockdet_init(),
        dp_lockdet_configure() and the two threshold setters), because they
        belong to the thresholds they were measured at. A change that alters
        the checks without moving a threshold, such as another block length or
        loop bandwidth, makes them stale too: whoever makes it states them
        again.

        Parameters
        ----------
        interval : float
            Time between checks, in samples; finite and > 0.
        p_miss : float
            Chance that one check misses with the signal present, strictly
            between 0 and 1.
        p_false : float
            Chance that one check passes on noise, strictly between 0 and 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_rates: interval must be finite and > 0, and p_miss and
            p_false strictly between 0 and 1``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> from doppler.detection import LockDet
        >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=3)
        >>> d.interval                       # not stated yet
        0.0
        >>> d.set_rates(interval=4000, p_miss=0.01, p_false=1e-3)
        >>> d.p_miss
        0.01
        >>> d.configure(3.0, 2.5, 2, 3)      # new thresholds: state them again
        >>> d.interval
        0.0

        """

    def set_counts(self, n_up: int, n_down: int) -> None:
        """Change the verify counts alone.

        The thresholds, the stated rates and the current decision stay; the
        in-flight verify run restarts, so it is counted wholly under the new
        counts.

        Parameters
        ----------
        n_up : int
            Consecutive hits to declare; clamped to >= 1.
        n_down : int
            Consecutive misses to drop; clamped to >= 1.

        Examples
        --------
        >>> from doppler.detection import LockDet
        >>> d = LockDet(2.0, 1.5)
        >>> d.set_rates(4000, 0.01, 1e-3)
        >>> d.set_counts(3, 5)
        >>> d.n_up, d.n_down, d.p_miss
        (3, 5, 0.01)

        """

    def reset(self) -> None:
        """Drop the lock and clear the verify counter; keep the config.

        Examples
        --------
        >>> from doppler.detection import LockDet
        >>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=1, n_down=1)
        >>> d.step(2.0)          # one hit declares lock (n_up=1)
        1
        >>> d.reset()            # drop it and clear the verify run
        >>> d.locked
        False

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the LockDet has already been destroyed.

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

        Raises ``RuntimeError`` if the LockDet has already been destroyed.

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
        ``RuntimeError`` if the LockDet has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def up_thresh(self) -> float:
        """The declare threshold."""
    @up_thresh.setter
    def up_thresh(self, value: float) -> None: ...
    @property
    def down_thresh(self) -> float:
        """The drop threshold."""
    @down_thresh.setter
    def down_thresh(self, value: float) -> None: ...
    @property
    def n_up(self) -> int:
        """consecutive hits required to declare (>= 1)."""

    @property
    def n_down(self) -> int:
        """consecutive misses required to drop (>= 1)."""

    @property
    def cnt(self) -> int:
        """Running consecutive-look verify counter: hits toward a declare while
        unlocked, misses toward a drop while locked.
        """

    @property
    def locked(self) -> bool:
        """Current decision (True = locked)."""

    @property
    def interval(self) -> float:
        """Samples between checks, as stated by set_rates(); 0 when not
        stated.
        """

    @property
    def p_miss(self) -> float:
        """Chance that one check misses with the signal present; 0 when not
        stated.
        """

    @property
    def p_false(self) -> float:
        """Chance that one check passes on noise; 0 when not stated."""

    @property
    def _capsule(self) -> Any:
        """This object's lock detector, lent to LockCombine.watch(). The watch
        keeps it alive.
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

    def __enter__(self) -> "LockDet":
        """Enter a context manager, returning this object.

        Lets a LockDet be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        LockDet
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the LockDet.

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
class SyncFinder:
    """Create a searcher for marker.

    The marker is COPIED. A searcher outlives the array it was built from,
    which is what lets a caller construct one from a temporary — the CCSDS
    marker arrives from `dp_asm_bits()` as exactly that.

    Parameters
    ----------
    marker : NDArray[np.uint8]
        Unpacked bits, one per byte; only the LSB is used.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``SyncFinder: the
        marker must be a non-empty array of 0/1 bits, one per element``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.detection import SyncFinder
    >>> from doppler.ccsds import asm_bits
    >>> asm = asm_bits()          # 0x1ACFFC1D, no transcription
    >>> f = SyncFinder(asm)
    >>> f.nbits
    32
    >>> rx = np.concatenate([np.zeros(96, np.uint8), asm])
    >>> hit = f.find(rx, max_errors=f.max_errors_for(96, pfa=1e-3))
    >>> hit.found, hit.offset, hit.inverted
    (1, 96, 0)

    """

    def __init__(
        self,
        marker: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    ) -> None: ...
    def find(
        self,
        bits: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        max_errors: int = 0,
        span: int = 0,
    ) -> SyncHit:
        """Find the first marker in bits, either polarity.

        The FIRST offset whose Hamming distance to the marker, or to its
        complement, is at most max_errors. First rather than best, because a
        best-match search has to see the whole stream before it can answer and
        a synchroniser reading a live capture cannot wait for that.

        Choose max_errors with `max_errors_for`, against the window this caller
        actually searches — the marker length is the wrong thing to halve.

        A marker that repeats, such as an alternating run ahead of a start
        word, is within tolerance before its true offset too. Give span the
        length of the part that repeats: the search then compares that many
        offsets after the first acceptable one and reports the one with the
        fewest errors, the earliest on a tie. It never changes whether a marker
        is found, so max_errors is chosen the same way.

        Parameters
        ----------
        bits : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Unpacked bits, one per byte.
        max_errors : int, default 0
            Largest tolerated Hamming distance, in bits.
        span : int, default 0
            Offsets compared after the first acceptable one, for a marker that
            repeats; 0 takes the first.

        Returns
        -------
        SyncHit
            A record whose found says whether the rest of it means anything; a
            miss returns it zeroed.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.detection import SyncFinder
        >>> m = np.array([1, 0, 1, 1, 0, 0, 1, 0], dtype=np.uint8)
        >>> rx = np.concatenate([np.zeros(20, np.uint8), 1 - m])
        >>> hit = SyncFinder(m).find(rx, max_errors=1)
        >>> hit.found, hit.offset, hit.inverted
        (1, 20, 1)
        >>> # an alternating run ahead of a start word comes within 4 errors early
        >>> m = np.array([1, 0] * 8 + [1, 1, 1, 0], dtype=np.uint8)
        >>> rx = np.concatenate([np.zeros(20, np.uint8), m])
        >>> f = SyncFinder(m)
        >>> f.find(rx, max_errors=4).offset, f.find(rx, 4, span=16).offset
        (13, 20)

        """

    def pfa(self, max_errors: int) -> float:
        """Probability that ONE random offset false-hits this marker at a
        tolerance of max_errors.

        `2 * sum_{i <= max_errors} C(n, i) / 2^n`, the factor of two because
        `find` searches the complement too. Measured against the 32-bit CCSDS
        marker, this tracks the observed false-alarm rate to within 20 % at
        every threshold where the count supports a rate
        (`src/doppler/tests/validation/ccsds_tm/results.md` §2.2).

        This is the PER-OFFSET number. What a synchroniser cares about is its
        whole window; `max_errors_for` is this inverted through it.

        Parameters
        ----------
        max_errors : int
            Tolerance in bits.

        Returns
        -------
        float
            Probability in &#91;0, 1&#93;.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.detection import SyncFinder
        >>> from doppler.ccsds import asm_bits
        >>> f = SyncFinder(asm_bits())
        >>> # the marker and its complement, out of 2**32 windows
        >>> round(f.pfa(0) * 2**32)
        2
        >>> # ...plus each one's 32 one-bit neighbours
        >>> round(f.pfa(1) * 2**32)
        66

        """

    def max_errors_for(self, window_bits: int, pfa: float) -> int:
        """The largest tolerance whose false-frame rate over a search window
        still meets pfa.

        The question `find`'s signature cannot ask. Every offset ahead of the
        true marker is an independent chance to win the race, so the
        probability the window produces a false frame is `1 - (1 -
        pfa(t))^window_bits`, which rises with `t`. The largest `t` that still
        holds is the most tolerant threshold a caller can afford — and it falls
        as they search further, which is the whole of doppler#897.

        Parameters
        ----------
        window_bits : int
            Offsets tried AHEAD of the marker: the length of stream searched,
            not the length of the frame.
        pfa : float
            Tolerated probability of a false frame over that window.

        Returns
        -------
        int
            Tolerance in bits, or -1 when even an exact match exceeds pfa over
            that window.

        Examples
        --------
        >>> from doppler.detection import SyncFinder
        >>> from doppler.ccsds import asm_bits
        >>> f = SyncFinder(asm_bits())
        >>> f.max_errors_for(window_bits=96, pfa=1e-3)
        3
        >>> f.max_errors_for(window_bits=100000, pfa=1e-3)   # search further
        0

        """

    @property
    def nbits(self) -> int:
        """Marker length in bits."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "SyncFinder":
        """Enter a context manager, returning this object.

        Lets a SyncFinder be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        SyncFinder
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the SyncFinder.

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
class LockCombine:
    """One lock answer from several lock flags.

    Watch the objects whose locks matter, then read `locked`. That needs no
    numbers. size() is for a promise about the answer: how often it may drop on
    a good signal, and how often a flag may declare on noise.

    Examples
    --------
    >>> from doppler.detection import LockCombine, LockDet
    >>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)
    >>> lock = LockCombine()
    >>> lock.watch(code, timing)
    >>> code.step(5.0), lock.locked, lock.down
    (1, False, 2)
    >>> timing.step(0.9), lock.locked, lock.down
    (1, True, 0)

    """

    def __init__(self, /, *args, **kwargs) -> None: ...
    def watch(
        self,
        a: object,
        b: object | None = None,
        c: object | None = None,
        d: object | None = None,
        e: object | None = None,
        f: object | None = None,
        g: object | None = None,
        h: object | None = None,
    ) -> None:
        """Choose the flags the answer is made of, replacing any before.

        Give a LockDet, or an object with one lock of its own: a Dll, a Costas,
        a CarrierNda, a SymbolSync or a RateSync. A Despreader has two, given
        as `code_lock` and `carrier_lock`. The objects are watched, not copied:
        the answer follows them.

        On a refusal the flags watched before are kept.

        Parameters
        ----------
        a : object
            The first flag: flag 0, bit 0 of `down`.
        b : object | None, default None
            Flag 1.
        c : object | None, default None
            Flag 2.
        d : object | None, default None
            Flag 3.
        e : object | None, default None
            Flag 4.
        f : object | None, default None
            Flag 5.
        g : object | None, default None
            Flag 6.
        h : object | None, default None
            Flag 7.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            the reason the C call gives, or ``watch: the flags were refused``,
            with the return code appended (gh-869), when it gives none.

        Examples
        --------
        >>> from doppler.detection import LockCombine, LockDet
        >>> flag = LockDet(3.0, 3.0)
        >>> LockCombine().watch(flag, flag)
        Traceback (most recent call last):
            ...
        ValueError: flag 1 is flag 0 again; give each flag once

        """

    def set_rates(
        self,
        flag: int,
        interval: float,
        p_miss: float,
        p_false: float,
    ) -> None:
        """State how often one watched flag checks, and how often a check is
        wrong.

        For a flag inside another object, whose detector has no set_rates() to
        call. A SymbolSync has stated its own. The numbers are cleared when the
        object's lock rule changes, and are then stated again.

        Every check must be independent of the last one, so a lock that looks
        at a smoothed value on every symbol has no honest numbers to give.

        Parameters
        ----------
        flag : int
            Which flag, from 0, in the order watch() took them.
        interval : float
            Samples between checks; > 0.
        p_miss : float
            Chance that one check misses on a good signal; in (0, 1).
        p_false : float
            Chance that one check passes on noise; in (0, 1).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            the reason the C call gives, or ``set_rates: the rates were
            refused``, with the return code appended (gh-869), when it gives
            none.

        Examples
        --------
        >>> from doppler.detection import LockCombine, LockDet
        >>> lock = LockCombine()
        >>> lock.watch(LockDet(3.0, 3.0))
        >>> lock.set_rates(0, interval=4000, p_miss=0.01, p_false=1e-3)
        >>> lock.size([1e6])
        >>> lock.report().drop_chance < 1e-3
        True

        """

    def size(
        self,
        rates: npt.NDArray[np.float64],
        span: float = 600.0,
        drop: float = 1e-3,
        declare: float = 1e-2,
    ) -> None:
        """Choose every watched flag's verify counts, so the answer keeps a
        promise.

        On a good signal the answer drops with chance at most `drop` in `span`
        seconds. On noise each flag declares with chance at most `declare` in
        the same time. report() says what the counts chosen give.

        A flag is refused when it has not stated its rates: a guessed rate
        would size a count that means nothing. State them with set_rates().

        Parameters
        ----------
        rates : npt.NDArray[np.float64]
            Samples a second into each flag's object, one a flag; a single one
            is for all of them.
        span : float, default 600.0
            Seconds the two chances are over.
        drop : float, default 1e-3
            Chance the answer drops, on a good signal; in (0, 1).
        declare : float, default 1e-2
            Chance any one flag declares, on noise; in (0, 1).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            the reason the C call gives, or ``size: the flags could not be
            sized``, with the return code appended (gh-869), when it gives
            none.

        Examples
        --------
        >>> from doppler.detection import LockCombine, LockDet
        >>> lock = LockCombine()
        >>> lock.watch(LockDet(3.0, 3.0))
        >>> lock.size([1e6])  # doctest: +ELLIPSIS
        Traceback (most recent call last):
            ...
        ValueError: flag 0 has not stated how often its checks are wrong; ...

        """

    def report(self) -> LockReport:
        """What the watched flags' counts give, over the span last sized for.

        The drop figures count only time on a good signal, and the declare
        figures only time on noise. The declare figures are bounds, however the
        flags are related: the chance is at most `declare_chance` and the
        average gap at least `declare_gap`.

        The two times assume level thresholds (`up_thresh` equal to
        `down_thresh`). With a gap between them the real times are longer.

        Returns
        -------
        LockReport
            The report. Every figure is NaN before a size(), and after a flag
            has lost its stated rates.

        Examples
        --------
        >>> from doppler.detection import LockCombine, LockDet
        >>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)
        >>> code.set_rates(4000, 0.01, 1e-3)
        >>> timing.set_rates(30000, 0.01, 1e-3)
        >>> lock = LockCombine()
        >>> lock.watch(code, timing)
        >>> lock.size([1e6])
        >>> r = lock.report()
        >>> r.drop_chance < 1e-3, r.loss_time < 0.03
        (True, True)

        """

    @property
    def locked(self) -> bool:
        """Is every watched flag locked, now. False while none is watched."""

    @property
    def down(self) -> int:
        """Which watched flags are down: bit i for flag i, in the order watch()
        took them. 0 when none is.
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

    def __enter__(self) -> "LockCombine":
        """Enter a context manager, returning this object.

        Lets a LockCombine be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        LockCombine
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the LockCombine.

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

def marcum_q(m: int, a: float, b: float) -> float:
    """Marcum Q function Q_M(a, b) for integer M >= 1.

    Probability that a Rice(a, sigma=1) random variable exceeds b. For M=1:
    Q_1(a, b) = P(Rice(a,1) > b). General integer M relates to the
    noncentral chi-squared CDF with 2M degrees of freedom.

    Computed via the Poisson-weighted chi-squared series (exact for M=1):

    Q_M(a, b) = sum_{k=0}^inf w_k * Q_{M+k}(0, b)

    where: w_k = exp(-u) * u^k/k! (u = a^2/2) Q_n(0,b) = exp(-v) *
    sum_{j=0}^{n-1} v^j/j! (v = b^2/2)

    Each iteration advances both the Poisson weight and the chi-sum in O(1)
    using the recurrences w_{k+1} = w_k * u/(k+1) and Q_{n+1}(0,b) =
    Q_n(0,b) + exp(-v)*v^n/n!.

    The window is CENTRED on the Poisson mode k ~ u = a^2/2 and its
    half-width scales as 12*sqrt(u+1) + 60 terms, so the term count grows
    with `a` rather than being the fixed ~60 this comment used to claim:
    about 60 terms at a = 0, but ~187 at a = 15. That scaling is the whole
    point -- a Poisson(u) distribution's mass sits at k ~ u with spread
    ~sqrt(u), so a fixed window anchored at k = 0 misses it entirely once
    `a` is large, which is a real bug this code already carries a comment
    about (see marcum_q.c). Total cost: O(sqrt(u) + M).

    Special cases:

    - a = 0:   Q_M(0, b) = exp(-b^2/2) * sum_{j=0}^{M-1} (b^2/2)^j/j!
    - b <= 0:  Q_M(a, b) = 1.0

    Parameters
    ----------
    m : int
        Integration order; must be >= 1.
    a : float
        Non-centrality parameter (signal strength). a = 0 for H0.
    b : float
        Threshold (same units as test_stat).

    Returns
    -------
    float
        Q_M(a, b) in &#91;0, 1&#93;.

    Examples
    --------
    >>> from doppler.detection import marcum_q
    >>> round(marcum_q(m=1, a=0.0, b=1.0), 5)  # P(Rayleigh>1) = exp(-.5)
    0.60653
    >>> round(marcum_q(m=1, a=0.0, b=2.0), 5)   # exp(-2)
    0.13534
    >>> round(marcum_q(m=2, a=0.0, b=2.0), 5)   # 3*exp(-2)
    0.40601
    >>> round(marcum_q(m=1, a=2.0, b=1.0), 5)   # signal present (a=2)
    0.91811

    """

def det_threshold(pfa: float) -> float:
    """Threshold eta for a given false-alarm probability.

    Exact closed-form inversion of Pfa = exp(-eta^2/2):

    eta = sqrt(-2 * ln(pfa))

    The threshold is independent of dwell and SNR; it depends only on the
    desired Pfa.

    Parameters
    ----------
    pfa : float
        Desired false-alarm probability, in (0, 1).

    Returns
    -------
    float
        Threshold eta > 0; NaN for pfa outside (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_threshold
    >>> round(det_threshold(pfa=1e-6), 4)
    5.2565

    """

def det_pd(snr: float, dwell: int, threshold: float) -> float:
    """Detection probability for given per-sample amplitude SNR and dwell.

    Computes Pd = Q_1(a, eta) where a = sqrt(2 * dwell) * snr.

    At snr = 0, det_pd returns Pfa (the false-alarm rate, as expected for a
    noise-only input). As snr or dwell increase, Pd approaches 1.

    Parameters
    ----------
    snr : float
        Per-sample amplitude SNR (signal / noise amplitude, linear). snr =
        0 gives Pd = Pfa.
    dwell : int
        Coherent integration depth; must be >= 1.
    threshold : float
        Test-stat threshold eta, e.g. from dp_det_threshold().

    Returns
    -------
    float
        Detection probability in &#91;0, 1&#93;.

    Examples
    --------
    >>> from doppler.detection import det_pd, det_threshold
    >>> thr = det_threshold(pfa=1e-6)
    >>> round(det_pd(snr=1.613, dwell=8, threshold=thr), 2)  # Pd 0.9
    0.9
    >>> round(det_pd(snr=0.0, dwell=8, threshold=thr), 6)    # Pd = Pfa
    1e-06

    """

def det_dwell(snr: float, pd_min: float, pfa: float, max_dwell: int) -> int:
    """Minimum dwell such that Pd >= pd_min for the given SNR and Pfa.

    Iterates dwell = 1, 2, ..., max_dwell, computing dp_det_pd() at each
    step. Returns the first dwell that satisfies the Pd requirement, or -1
    if none is found within max_dwell iterations.

    Parameters
    ----------
    snr : float
        Per-sample amplitude SNR (linear).
    pd_min : float
        Required detection probability, in (0, 1), e.g. 0.9.
    pfa : float
        False-alarm probability, in (0, 1); used to derive eta.
    max_dwell : int
        Search upper bound; prevents infinite loops for low SNR.

    Returns
    -------
    int
        Minimum dwell >= 1, or -1 if not achievable or if either
        probability is outside (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_dwell
    >>> det_dwell(snr=0.5, pd_min=0.9, pfa=1e-6, max_dwell=256)
    84

    """

def det_snr(dwell: int, pd_min: float, pfa: float) -> float:
    """Minimum per-sample amplitude SNR achieving Pd >= pd_min.

    Binary search over SNR in &#91;0, hi&#93; where hi is doubled from 1.0
    until det_pd(hi, dwell, threshold) >= pd_min. 64 bisection iterations
    yield ~1e-19 relative precision on the final interval.

    Parameters
    ----------
    dwell : int
        Coherent integration depth; must be >= 1.
    pd_min : float
        Required detection probability, in (0, 1).
    pfa : float
        False-alarm probability, in (0, 1); used to derive eta.

    Returns
    -------
    float
        Minimum amplitude SNR >= 0; NaN if either probability is outside
        (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_snr, det_pd, det_threshold
    >>> snr = det_snr(dwell=8, pd_min=0.9, pfa=1e-6)
    >>> round(snr, 3)
    1.613
    >>> pd = det_pd(snr=snr, dwell=8, threshold=det_threshold(pfa=1e-6))
    >>> abs(pd - 0.9) < 1e-9   # det_snr inverts det_pd, to tolerance
    True

    """

def det_threshold_noncoherent(pfa: float, n_noncoh: int) -> float:
    """CFAR threshold eta_nc for a non-coherent detector of n_noncoh looks.

    Solves marcum_q(n_noncoh, 0, eta_nc) = pfa (the order-M central tail,
    monotone decreasing in eta_nc) by bisection. For n_noncoh = 1 this is
    the exact closed form sqrt(-2 ln pfa) (== det_threshold).

    Parameters
    ----------
    pfa : float
        Per-test false-alarm probability in (0, 1).
    n_noncoh : int
        Number of non-coherent looks; must be >= 1.

    Returns
    -------
    float
        Threshold eta_nc on the normalized statistic R; NaN for pfa outside
        (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_threshold_noncoherent
    >>> from doppler.detection import det_threshold
    >>> round(det_threshold_noncoherent(pfa=1e-3, n_noncoh=4), 3)
    5.111
    >>> det_threshold_noncoherent(pfa=1e-6, n_noncoh=1) == det_threshold(
    ...     pfa=1e-6)
    True

    """

def det_q_inv(p: float) -> float:
    """Upper-tail quantile of the standard normal: the eta with Q(eta) = p.

    `Q(eta) = 0.5*erfc(eta/sqrt(2))`, so this is `sqrt(2)*erfcinv(2p)`.
    Everything below is expressed in it, and a caller thresholding its own
    zero-mean Gaussian statistic wants `det_q_inv(pfa) * sd_H0`.

    **Signed, and that matters.** Above the median the quantile is
    negative, which is exactly why dp_det_dwell_gauss()'s `Q_inv(pfa) -
    Q_inv(pd)` is a sum of two tails rather than a difference: every
    caller's `pd` is above 0.5. Clamping it to zero there halves the dwell
    without failing anything.

    Parameters
    ----------
    p : float
        Tail probability in (0, 1).

    Returns
    -------
    float
        Quantile in H0 sigmas -- positive below the median, exactly 0 at
        it, negative above. NaN for p outside (0, 1) -- not 0.0, which is
        the median's quantile.

    Examples
    --------
    >>> from doppler.detection import det_q_inv, det_threshold
    >>> round(det_q_inv(p=5e-6), 4)     # the carrier lock metric's 4.42 sigma
    4.4172
    >>> round(det_q_inv(p=0.5), 4)      # the median
    0.0
    >>> round(det_q_inv(p=0.99), 4)     # above it: NEGATIVE, by design
    -2.3263
    >>> round(det_threshold(pfa=5e-6), 4)   # the OTHER law -- not this one
    4.9409

    """

def det_dwell_gauss(mean: float, var: float, pd: float, pfa: float) -> int:
    """Looks a Gaussian statistic must average to separate H1 from H0.

    The classic sizing: with a per-look H0 variance var and an H1 mean mean
    (H0 mean zero), block-averaging `n` looks shrinks the H0 spread as
    `1/n`, and the smallest `n` whose H0 and H1 tails clear both budgets is

    `n = var * ((Q_inv(pfa) - Q_inv(pd)) / mean)^2`

    `Q_inv(pd)` is negative for `pd > 0.5`, so the difference is the total
    separation both tails must fit inside.

    Parameters
    ----------
    mean : float
        H1 mean of one look, > 0 (H0 mean is taken as zero).
    var : float
        H0 variance of one look, > 0.
    pd : float
        Required detection probability, in (0, 1).
    pfa : float
        Allowed false-alarm probability, in (0, 1) and below pd.

    Returns
    -------
    int
        Looks needed, rounded up and clamped to >= 1; -1 on invalid input.

    Examples
    --------
    >>> from doppler.detection import det_dwell_gauss
    >>> det_dwell_gauss(mean=0.4, var=0.5, pd=0.99, pfa=1e-5)
    136
    >>> det_dwell_gauss(mean=0.8, var=0.5, pd=0.99, pfa=1e-5)   # 2x mean
    34
    >>> det_dwell_gauss(mean=0.0, var=0.5, pd=0.99, pfa=1e-5)   # no signal
    -1

    """

def det_threshold_gauss(mean: float, pd: float, pfa: float) -> float:
    """Declare threshold for a Gaussian statistic sized by det_dwell_gauss.

    The crossover point that meets both budgets at once, in the statistic's
    own units:

    `thresh = Q_inv(pfa) * mean / (Q_inv(pfa) - Q_inv(pd))`

    Independent of the variance and of the look count -- those set how many
    looks are needed to reach this point, not where it is.

    Parameters
    ----------
    mean : float
        H1 mean of one look, > 0.
    pd : float
        Required detection probability, in (0, 1).
    pfa : float
        Allowed false-alarm probability, in (0, 1) and below pd.

    Returns
    -------
    float
        Threshold in the statistic's units; NaN on invalid input.

    Examples
    --------
    >>> from doppler.detection import det_threshold_gauss
    >>> round(det_threshold_gauss(mean=0.4, pd=0.99, pfa=1e-5), 4)
    0.2588
    >>> round(det_threshold_gauss(mean=0.8, pd=0.99, pfa=1e-5), 4)  # scales
    0.5176

    """

def det_ema_alpha(snr_in_db: float, snr_out_db: float) -> float:
    """EMA coefficient for a target estimator SNR (DC level in noise).

    Sizes a first-order EMA `y = (1-alpha)*y + alpha*x` that estimates a DC
    level from noisy i.i.d. measurements x. Per sample the estimator SNR
    (mean^2 / variance) is `snr_in`; the EMA improves it by its variance
    reduction `(2-alpha)/alpha`, so the output SNR is `snr_out = snr_in *
    (2-alpha)/alpha`. Solving for the coefficient:

    alpha = 2 * snr_in / (snr_in + snr_out) (SNRs linear)

    Returns 1.0 (no averaging) when snr_out_db <= snr_in_db. Typical
    inputs: a signal-free power reference |n|^2 is exponential (0 dB per
    sample); a lock signal at known C/N0 has per-look SNR from its coherent
    integration (minus squaring loss), and this picks the smoothing
    bandwidth that makes the lock decision variable meet a chosen decision
    SNR.

    Parameters
    ----------
    snr_in_db : float
        Per-sample estimator SNR, dB (mean^2 / variance).
    snr_out_db : float
        Desired EMA-output estimator SNR, dB.

    Returns
    -------
    float
        EMA coefficient alpha in (0, 1].

    Examples
    --------
    >>> from doppler.detection import det_ema_alpha
    >>> det_ema_alpha(0.0, 0.0)      # no gain requested -> no averaging
    1.0
    >>> round(1 / det_ema_alpha(0.0, 20.0), 1)   # 20 dB gain ~ 50 looks
    50.5
    >>> round(1 / det_ema_alpha(10.0, 30.0), 1)  # same 20 dB gain, shifted
    50.5

    """

def det_verify_count(p_look: float, p_target: float) -> int:
    """Verify count: consecutive looks needed to compound to a budget.

    n consecutive independent looks at per-look probability p compound to
    ~p^n, so the smallest n with `p_look^n <= p_target` is `ceil(ln
    p_target / ln p_look)` (clamped to >= 1).

    That `~` is a BUDGET, and deliberately the conservative side of one: a
    consecutive-run detector's exact declare rate is `p^n (1-p)/(1-p^n)`
    (lockdet_core.h), which is lower, so sizing on p^n over-provisions n
    rather than under. The gap is ~p -- negligible where a detector is
    really sized, 10% at p = 0.1 -- so pick n here and predict what a
    caller will observe with dp_det_verify_delay().

    One function serves both sides of a lock detector (lockdet_core.h): the
    declare count from (per-look pfa, false-declare budget) and the drop
    count from (per-look miss rate 1 - pd, false-drop budget). Degenerate
    inputs resolve naturally: a target already met by one look returns 1;
    p_look >= 1 can never compound below a smaller target and returns
    INT_MAX.

    Parameters
    ----------
    p_look : float
        Per-look probability (pfa or 1 - pd), in &#91;0, 1&#93;.
    p_target : float
        Compound probability budget, in (0, 1).

    Returns
    -------
    int
        Smallest verify count n with p_look^n <= p_target, saturating at
        INT_MAX when n exceeds an int (when 1 - p_look < -ln(p_target) /
        INT_MAX); -1 for a probability outside its range.

    Examples
    --------
    >>> from doppler.detection import det_verify_count
    >>> det_verify_count(1e-3, 1e-6)   # two 1e-3 looks reach 1e-6
    2
    >>> det_verify_count(1e-3, 1e-9)
    3
    >>> det_verify_count(0.5, 1e-3)    # drop side: pd = 0.5 per look
    10
    >>> det_verify_count(1e-3, 0.5)    # budget already met -> 1
    1

    """

def det_verify_delay(p_look: float, n: int) -> float:
    """Expected looks until a run of n consecutive successes completes.

    The mean waiting time of the consecutive-run process a lockdet verify
    counter implements: at per-look success probability p, the first run of
    n straight successes takes on average

    `E[T]` = (1 - p^n) / (p^n * (1 - p)) looks,

    which is the declare latency bought by a verify count of n (multiply by
    the look period for time). Limits are handled exactly: p = 1 gives n
    (the run completes immediately), p = 0 gives infinity.

    Parameters
    ----------
    p_look : float
        Per-look success probability (e.g. pd), in &#91;0, 1&#93;.
    n : int
        Run length (the verify count); clamped to >= 1.

    Returns
    -------
    float
        Expected number of looks to the first length-n run; NaN for p_look
        outside &#91;0, 1&#93;.

    Examples
    --------
    >>> from doppler.detection import det_verify_delay
    >>> det_verify_delay(1.0, 8)             # certain hits: exactly n
    8.0
    >>> round(det_verify_delay(0.5, 2), 6)   # 2 straight coin heads: 6
    6.0
    >>> round(det_verify_delay(0.9, 8), 1)
    13.2

    """

def det_threshold_f(pfa: float, n: int) -> float:
    """Upper quantile of F(n, n) — the exact H0 law for a ratio test whose
    noise reference is estimated from as many samples as the signal sum.

    A chi-square threshold (det_threshold_noncoherent) prices a statistic
    normalised by a KNOWN noise power. When the noise power is instead
    estimated from n same-burst samples (the BurstDespreader lock test: sum
    Re^2 against sum Im^2), the ratio's tail fattens to F(n, n) and the
    chi-square gate realizes tens of times the priced pfa (41x at n = 16,
    pfa = 1e-3). This helper returns the exact gate: P(chi2_n / chi2_n > g)
    = I_{1/(1+g)}(n/2, n/2) = pfa, solved on the regularized incomplete
    beta — valid for every n >= 1, odd included. As n grows the estimate
    hardens and g approaches the known-noise value. Threshold a
    BurstDespreader as `lock_stat > sqrt(stat_n * det_threshold_f(pfa,
    stat_n))`.

    Parameters
    ----------
    pfa : float
        Tail probability budget, in (0, 1).
    n : int
        Degrees of freedom on each side (>= 1).

    Returns
    -------
    float
        The F(n, n) upper-pfa quantile; NaN on invalid input.

    Examples
    --------
    >>> from doppler.detection import det_threshold_f
    >>> round(det_threshold_f(1e-3, 2), 6)  # exact: (1 - pfa)/pfa
    999.0
    >>> round(det_threshold_f(1e-3, 4), 4)
    53.4358
    >>> round(det_threshold_f(1e-3, 64), 4)  # hardens toward known-noise
    2.1931

    """

def det_threshold_f_dof(pfa: float, d1: int, d2: int) -> float:
    """Threshold for a power over a noise floor ESTIMATED from other cells:
    the upper-pfa quantile of F(d1, d2).

    The statistic is a ratio of means: a test power of d1 degrees of
    freedom over a floor averaged from reference cells holding d2 in all. A
    complex cell counts 2, a real one 1. For one complex cell against the
    mean of N others, `d1 = 2` and `d2 = 2 N`; for K of them summed against
    a floor of the same N lags, `d1 = 2 K` and `d2 = 2 K N`, with the test
    sum divided by K. The reference cells must be independent of the test
    cell and of each other, and hold noise alone.

    det_threshold_noncoherent() prices the same power over a KNOWN floor.
    With the floor estimated the tail is heavier, and that gate delivers
    more false alarms than it is asked for: at 1e-6, one real cell against
    26 needs a power ratio of 40.3, not 23.9. As d2 grows the two agree.
    `det_threshold_f(pfa, n)` is `det_threshold_f_dof(pfa, n, n)`.

    Parameters
    ----------
    pfa : float
        Tail probability of ONE test, in (0, 1); for the largest of many
        cells pass det_pfa_cell() of the whole search's.
    d1 : int
        Degrees of freedom of the test power (>= 1).
    d2 : int
        Degrees of freedom of the floor (>= 1).

    Returns
    -------
    float
        The threshold on the ratio of means; NaN on invalid input.

    Examples
    --------
    >>> from doppler.detection import det_threshold_f_dof
    >>> round(det_threshold_f_dof(1e-3, 2, 2), 6)  # exact: (1 - pfa)/pfa
    999.0
    >>> round(det_threshold_f_dof(1e-6, 1, 26), 1)
    40.3
    >>> round(det_threshold_f_dof(1e-6, 1, 1000000), 1)  # the floor known
    23.9

    """

def det_ratio_threshold(pfa: float, n: int) -> float:
    """The threshold on a block's ratio of sums `R = sum(I^2 - Q^2) /
    sum(I^2 + Q^2)` at a false-alarm rate, exact on noise.

    On noise alone (I, Q independent zero-mean Gaussians of one variance)
    `(R + 1)/2` is exactly `Beta(n/2, n/2)`: the block's own total power is
    the noise reference, so no noise estimate enters. `R > r` is `X/Y > (1
    + r)/(1 - r)` with `X = sum(I^2)` and `Y = sum(Q^2)` chi-square on `n`
    degrees each, so `r = (g - 1)/(g + 1)` with `g = det_threshold_f(pfa,
    n)`. It is the lock statistic of an NDA BPSK carrier loop (I and Q of a
    squared-out phase) and of a symbol lock on the same form.

    Parameters
    ----------
    pfa : float
        The false-alarm rate a block, in (0, 1).
    n : int
        Terms in the block (>= 1).

    Returns
    -------
    float
        The threshold on R, in (-1, 1): positive for pfa under 1/2 (the F
        point is above 1), 0 at 1/2, negative above it; NaN on invalid
        input. A lock wants pfa well under 1/2.

    Examples
    --------
    >>> from doppler.detection import det_ratio_threshold
    >>> round(det_ratio_threshold(1e-3, 31), 3)
    0.518
    >>> round(det_ratio_threshold(1e-3, 34), 3)
    0.498

    """

def det_ratio_pd(n: int, pfa: float, gamma: float, phase_var: float) -> float:
    """The probability that a block's ratio of sums exceeds its threshold
    under signal, exact for a Gaussian phase jitter.

    Each term is `z = A d e^{j theta} + noise`, `|d| = 1`, the noise
    complex Gaussian; gamma is `A^2 / E|noise|^2` and phase_var the jitter
    `E[theta^2]`, Gaussian and independent from term to term. With `r` the
    threshold det_ratio_threshold() gives for (n, pfa), `R > r` is `W =
    sum((1 - r) I^2 - (1 + r) Q^2) > 0`, a sum of independent terms. Its
    characteristic function is one term's to the power n, and the
    probability is its inversion (Gil-Pelaez): a quadrature over the jitter
    at +/-8 sigma and Simpson's rule on the frequency axis, in real
    arithmetic. At gamma 0 it is the false-alarm rate, pfa.

    The frequency step is scaled to the integrand's oscillation, `w = |E W|
    / sd(W)` a unit of the scaled axis (about `sqrt(n gamma / 2)`), at 32
    points a period and never under 400 panel pairs. The axis ends at 40,
    or where a bound on what is left is under 1e-16. Two regions:

    - **w up to about 9.8e3** (at most 10^6 panel pairs; at n 2, gamma up
      to about 10^7.95): the quadrature's value, within 5e-9 from n 34 on,
      at a jitter up to 0.5 rad^2. A shorter block's integrand has not died
      away at 40, and jitter makes it longer. Without jitter the value is
      off by up to 1e-10 at n 13, 2e-7 at n 8, 2.3e-5 at n 5, 1e-3 at n 3
      and 0.06 at n 1 (worst at a small pfa); with it, by up to 2.5e-5 at n
      13 and 4.3e-4 at n 8
      ([#4341](https://github.com/doppler-dsp/doppler/issues/4341)). Near
      the top of this region one call takes about 0.13 s, so
      det_ratio_block_len()'s few dozen calls take seconds there, against
      microseconds at a lock's design point.
    - **Past it**: the limit, 1 when `E W > 0` and 0 when it is below, not
      exact but bounded. Chebyshev on W puts the other side's probability
      under `Var W / (E W)^2 = 1 / w^2`; the cap is set where `w` reaches
      about 9.8e3 (32 points a period over the axis's 40 sd at 10^6 panel
      pairs), so the bound is 1.04e-8 at the boundary and smaller beyond,
      and the two regions meet within it (test_detection_core.c). `E W <
      0`, the 0 side, occurs at any gamma once `exp(-2 phase_var) < r (1 +
      1/gamma)` (a term's mean is `A^2 exp(-2 phase_var) - r (A^2 + 2)`).
      Returning 0 there is correct by the same Chebyshev bound: `P(W > 0)
      <= 1 / w^2`, at most 1.04e-8 in this region. (Over n 2 to 10^7, gamma
      10^-3 to 10^12 and phase_var 10^-4 to 30 rad^2 the largest `w` on
      that side is 4.4, searched with this function's own mean and
      variance: `|E W|` is then at most about `r` times the terms' spread,
      and `r` shrinks as `1/sqrt(n)`.)

    A Gaussian for the ratio (the delta method) is optimistic in the lower
    tail, where a detection probability near 1 is read: at `gamma` 2.397
    and 4.40 deg it gives 0.992 at n = 31, where this gives 0.982, and the
    measurement 0.982 (test_detection_core.c's ratio section).

    Parameters
    ----------
    n : int
        Terms in the block (>= 1).
    pfa : float
        The false-alarm rate the threshold is for, in (0, 1).
    gamma : float
        Signal-to-noise ratio a term, linear, >= 0.
    phase_var : float
        Phase jitter, rad^2, >= 0.

    Returns
    -------
    float
        The detection probability; NaN on invalid input.

    Examples
    --------
    >>> import math
    >>> from doppler.detection import det_ratio_pd
    >>> s2 = math.radians(4.40) ** 2
    >>> round(det_ratio_pd(31, 1e-3, 2.397, s2), 3)
    0.982
    >>> round(det_ratio_pd(34, 1e-3, 2.397, s2), 3)
    0.992
    >>> round(det_ratio_pd(31, 1e-3, 0.0, 0.0), 6)  # noise alone: the pfa
    0.001

    """

def det_ratio_block_len(
    gamma: float,
    phase_var: float,
    pfa: float,
    pd: float,
    max_n: int,
) -> int:
    """The least block whose ratio of sums detects with probability pd at
    its exact threshold for pfa.

    Sizes a block lock on R from the operating point: the smallest `n` with
    det_ratio_pd(n, pfa, gamma, phase_var) >= pd, searched by doubling and
    then bisection (the probability rises with `n`). Both sides are exact
    for the model, so the block's decisions have the stated rates, and
    blocks are disjoint, so verify counts on them count independent
    decisions. At the 415.1-B-1 floor's window sums (`gamma` 2.397 and
    1.884) it is 33 at 2.2 GHz and 43 at 2.8 GHz at 1/200 rad^2 (4.05 deg,
    the unit form at the async receiver's rule bn), and 34 and 43 at 4.40
    and 4.50 deg; the receiver sizes at its loop's delivered bandwidth
    (dp_async_dsss_receiver_carrier_phase_var(), 5.295 and 5.219e-3 rad^2),
    34 and 43.

    Parameters
    ----------
    gamma : float
        Signal-to-noise ratio a term, linear, > 0.
    phase_var : float
        Phase jitter, rad^2, >= 0.
    pfa : float
        The false-alarm rate a block, in (0, 1).
    pd : float
        The detection probability a block, in (0, 1).
    max_n : int
        The longest block to consider (>= 2).

    Returns
    -------
    int
        The block length, 2 to max_n; 0 for an argument out of range, or
        when no block that long reaches pd.

    Examples
    --------
    >>> import math
    >>> from doppler.detection import det_ratio_block_len
    >>> det_ratio_block_len(2.397, math.radians(4.40) ** 2, 1e-3, 0.99, 10**7)
    34
    >>> det_ratio_block_len(1.884, math.radians(4.50) ** 2, 1e-3, 0.99, 10**7)
    43

    """

def det_ratio_lock_len(
    gamma: float,
    phase_var: float,
    pfa: float,
    pd: float,
    max_threshold: float,
    max_n: int,
) -> int:
    """The least block that detects with probability pd and whose threshold
    is no higher than max_threshold.

    Sizes a lock that a strong signal must be able to hold. The least block
    that detects, det_ratio_block_len(), is a few terms on a strong signal,
    and a short block needs a high threshold (the first example: 0.935 for
    five terms), which a steady phase error keeps a good signal under for
    ever. The ratio of a signal theta radians off is about `cos(2 theta)`,
    so the threshold you allow says how far off it may sit. A longer block
    has a lower threshold and detects no worse, so both conditions hold
    from the returned length up.

    Parameters
    ----------
    gamma : float
        Signal-to-noise ratio a term, linear, > 0.
    phase_var : float
        Phase jitter, rad^2, >= 0.
    pfa : float
        The false-alarm rate a block, in (0, 1).
    pd : float
        The detection probability a block, in (0, 1).
    max_threshold : float
        The highest threshold allowed, > 0. At 1 or more it asks nothing,
        and this is det_ratio_block_len().
    max_n : int
        The longest block to consider (>= 2).

    Returns
    -------
    int
        The block length, 2 to max_n; 0 for an argument out of range, or
        when no block that long does both.

    Examples
    --------
    >>> from doppler.detection import det_ratio_block_len, det_ratio_lock_len
    >>> from doppler.detection import det_ratio_threshold
    >>> n = det_ratio_block_len(100.0, 1e-3, 1e-3, 0.99, 10**7)
    >>> n, round(det_ratio_threshold(1e-3, n), 3)      # a strong signal
    (5, 0.935)
    >>> n = det_ratio_lock_len(100.0, 1e-3, 1e-3, 0.99, 0.5, 10**7)
    >>> n, round(det_ratio_threshold(1e-3, n), 3)
    (34, 0.498)

    """

def det_pd_noncoherent(
    snr: float,
    n_coh: int,
    n_noncoh: int,
    threshold: float,
) -> float:
    r"""Detection probability for n_noncoh non-coherent looks.

    Computes Pd = Q_{n_noncoh}(a, threshold) with the non-centrality a =
    sqrt(2 * n_coh * n_noncoh) * snr. At n_noncoh = 1 this is exactly
    det_pd(snr, n_coh, threshold); at snr = 0 it returns the per-test Pfa.

    Parameters
    ----------
    snr : float
        Per-sample amplitude SNR (signal / noise amplitude).
    n_coh : int
        Coherent integration length in samples (dwell * N).
    n_noncoh : int
        Number of non-coherent looks; must be >= 1.
    threshold : float
        Threshold eta_nc, e.g. from dp_det_threshold_noncoherent().

    Returns
    -------
    float
        Detection probability in &#91;0, 1&#93;.

    Examples
    --------
    >>> from doppler.detection import det_pd_noncoherent, det_pd
    >>> from doppler.detection import det_threshold_noncoherent
    >>> from doppler.detection import det_threshold
    >>> eta = det_threshold(pfa=1e-6)
    >>> det_pd_noncoherent(snr=0.5, n_coh=8, n_noncoh=1, threshold=eta) \
    ...     == det_pd(snr=0.5, dwell=8, threshold=eta)  # -> coherent
    True
    >>> eta4 = det_threshold_noncoherent(pfa=1e-3, n_noncoh=4)
    >>> round(det_pd_noncoherent(
    ...     snr=0.3, n_coh=16, n_noncoh=4, threshold=eta4), 2)
    0.19

    """

def det_n_noncoh(
    snr: float,
    n_coh: int,
    pd_min: float,
    pfa: float,
    max_n_noncoh: int,
) -> int:
    """Minimum non-coherent looks achieving Pd >= pd_min at fixed n_coh.

    Iterates n_noncoh = 1, 2, ..., max_n_noncoh, recomputing the threshold
    (det_threshold_noncoherent, which grows with the look count) at each
    step. Returns the first look count that meets the Pd requirement, or -1
    if none does within max_n_noncoh. Used by the acquisition engine's (M,
    N_nc) split.

    Parameters
    ----------
    snr : float
        Per-sample amplitude SNR (linear).
    n_coh : int
        Coherent integration length in samples (dwell * N).
    pd_min : float
        Required detection probability, in (0, 1), e.g. 0.9.
    pfa : float
        Per-test false-alarm probability, in (0, 1).
    max_n_noncoh : int
        Search upper bound on the look count.

    Returns
    -------
    int
        Minimum n_noncoh >= 1, or -1 if not achievable or if either
        probability is outside (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_n_noncoh
    >>> det_n_noncoh(
    ...     snr=2.0, n_coh=16, pd_min=0.9, pfa=1e-3, max_n_noncoh=64)
    1

    """

def det_threshold_power(pfa: float) -> float:
    """Power threshold p from Pfa for the power detector.

    Exact closed-form: P(Exponential(1) > p) = exp(-p) = Pfa, so

    p = -ln(Pfa)

    Parameters
    ----------
    pfa : float
        Desired false-alarm probability, in (0, 1).

    Returns
    -------
    float
        Threshold p > 0; NaN for pfa outside (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_threshold_power
    >>> round(det_threshold_power(pfa=1e-6), 3)   # -ln(1e-6) = 6*ln(10)
    13.816

    """

def det_pd_power(
    snr_power: float,
    dwell: int,
    power_threshold: float,
) -> float:
    """Detection probability for the power detector.

    Pd = Q_1(sqrt(2·dwell·snr_power), sqrt(2·power_threshold))

    The result equals dp_det_pd() at the equivalent amplitude SNR: power
    SNR `s` corresponds to amplitude SNR `sqrt(s)`, and the Q_1 arguments
    match.

    Parameters
    ----------
    snr_power : float
        Per-sample power SNR (signal power / noise power at the correlator
        output, linear). 0 gives Pd = Pfa.
    dwell : int
        Coherent integration depth; must be >= 1.
    power_threshold : float
        Threshold p, e.g. from dp_det_threshold_power().

    Returns
    -------
    float
        Detection probability in &#91;0, 1&#93;.

    Examples
    --------
    >>> from doppler.detection import det_pd_power, det_threshold_power
    >>> thr = det_threshold_power(pfa=1e-6)
    >>> round(det_pd_power(
    ...     snr_power=2.6017, dwell=8, power_threshold=thr), 2)
    0.9

    """

def det_dwell_power(
    snr_power: float,
    pd_min: float,
    pfa: float,
    max_dwell: int,
) -> int:
    """Minimum dwell such that Pd >= pd_min for the power detector.

    Parameters
    ----------
    snr_power : float
        Per-sample power SNR (linear).
    pd_min : float
        Required detection probability, in (0, 1).
    pfa : float
        False-alarm probability, in (0, 1); used to derive p.
    max_dwell : int
        Search upper bound.

    Returns
    -------
    int
        Minimum dwell >= 1, or -1 if not achievable or if either
        probability is outside (0, 1).

    Examples
    --------
    >>> from doppler.detection import det_dwell_power
    >>> det_dwell_power(
    ...     snr_power=0.25, pd_min=0.9, pfa=1e-6, max_dwell=256)
    84

    """

def det_snr_power(dwell: int, pd_min: float, pfa: float) -> float:
    """Minimum per-sample power SNR achieving Pd >= pd_min.

    Parameters
    ----------
    dwell : int
        Coherent integration depth; must be >= 1.
    pd_min : float
        Required detection probability, in (0, 1).
    pfa : float
        False-alarm probability, in (0, 1).

    Returns
    -------
    float
        Minimum power SNR >= 0; NaN if either probability is outside (0,
        1).

    Examples
    --------
    >>> from doppler.detection import (det_snr_power, det_pd_power,
    ...                                det_threshold_power)
    >>> sp = det_snr_power(dwell=8, pd_min=0.9, pfa=1e-6)
    >>> round(sp, 4)
    2.6017
    >>> pd = det_pd_power(snr_power=sp, dwell=8,
    ...                   power_threshold=det_threshold_power(pfa=1e-6))
    >>> abs(pd - 0.9) < 1e-9   # det_snr_power inverts det_pd_power
    True

    """

def det_pfa_cell(pfa: float, n_cells: float) -> float:
    """The per-cell false-alarm probability that gives a search of n_cells
    independent cells the false-alarm probability pfa (Sidak).

    The search false-alarms when ANY cell does, so n cells each at pc miss
    together with probability (1 - pc)^n. Solving 1 - (1 - pc)^n = pfa
    gives pc = 1 - (1 - pfa)^(1/n), computed through dp_complement_power()
    because the direct form cancels at the small pfa every search uses.

    Exact for independent cells, and for Gaussian noise an upper bound on
    the search's Pfa at ANY correlation between cells (Sidak's inequality):
    the events |z_i| <= c are symmetric convex sets, whose joint
    probability under a Gaussian is at least their product. Bonferroni's
    pfa/n, the first term of the same series, holds for any noise
    distribution too, at a cost of about pfa/2 relative -- ~1e-4 dB of
    threshold at pfa = 1e-3. A shared CFAR reference makes the cells' test
    sets data-dependent, where the inequality is well motivated rather than
    proven.

    Parameters
    ----------
    pfa : float
        The search's false-alarm probability, in (0, 1).
    n_cells : float
        Independent cells searched, >= 1 (any real count).

    Returns
    -------
    float
        The per-cell pfa to set each threshold from; NaN for pfa outside
        (0, 1) or n_cells below 1.

    Examples
    --------
    >>> from doppler.detection import det_pfa_cell
    >>> det_pfa_cell(pfa=1e-3, n_cells=1.0)          # one cell: pfa itself
    0.001
    >>> round(det_pfa_cell(pfa=1e-3, n_cells=1000.0) * 1e6, 6)
    1.0005

    """

def det_cn0_to_snr(cn0_dbhz: float, fs: float) -> float:
    """The per-sample amplitude SNR this module's functions take, from a
    C/N0 and a sample rate.

    Power SNR per sample is (C/N0)/fs, and snr is its square root: the
    convention of dp_det_pd(), dp_det_dwell() and every coherent function
    here.

    Parameters
    ----------
    cn0_dbhz : float
        Carrier-to-noise density, dB-Hz.
    fs : float
        Sample rate, Hz.

    Returns
    -------
    float
        sqrt(10^(cn0_dbhz/10) / fs).

    Examples
    --------
    >>> from doppler.detection import det_cn0_to_snr, det_snr_to_cn0
    >>> round(det_cn0_to_snr(cn0_dbhz=60.0, fs=1e6), 12)   # 0 dB per sample
    1.0
    >>> round(det_snr_to_cn0(snr=det_cn0_to_snr(45.0, 2e6), fs=2e6), 9)
    45.0

    """

def det_snr_to_cn0(snr: float, fs: float) -> float:
    """The C/N0, dB-Hz, of a per-sample amplitude SNR at a sample rate: the
    inverse of dp_det_cn0_to_snr().

    Parameters
    ----------
    snr : float
        Per-sample amplitude SNR (linear, > 0).
    fs : float
        Sample rate, Hz.

    Returns
    -------
    float
        20 log10(snr) + 10 log10(fs).

    Examples
    --------
    >>> from doppler.detection import det_snr_to_cn0
    >>> round(det_snr_to_cn0(snr=1.0, fs=1e6), 12)
    60.0

    """

def det_pd_cfar(
    snr: float,
    dwell: int,
    threshold: float,
    k: float,
    leak: float,
    leak_cells: float,
) -> float:
    """Pd of a cell-averaging CFAR test: the gate is dp_det_pd()'s
    threshold scaled by a noise reference MEASURED as the mean magnitude of
    k cells, the test cell's own included.

    dp_det_pd() prices the noise as known. A detector that measures it pays
    twice: the reference is noisy, and it contains the signal. With T =
    threshold*sqrt(2/pi) in mean-magnitude units, the test fires when the
    peak R clears T times the mean of the k cells; moving the peak's own
    share to the left, R (1 - T/k) > T (k-1)/k S, so the peak faces T
    (k-1)/(k-T) S, S the mean of the OTHER k-1 cells. S is Gaussian to good
    approximation -- Rayleigh cells of mean sqrt(pi/2) and variance
    (4-pi)/2 -- raised by the signal energy leak that sits in those cells
    (sidelobes, and what a straddle slid out of the peak), spread over
    leak_cells of them: a cell holding non-centrality nu^2 has mean
    magnitude ~ sqrt(pi/2 + nu^2), exact at 0 and for a large one. The
    expectation over S is 2-point Gauss-Hermite (dp_gauss_hermite()),
    within 5e-5 of 6 points.

    k -> infinity is dp_det_pd() at threshold exactly, and a reference too
    small to hold the gate (k <= T + 1) is answered as dp_det_pd().

    Parameters
    ----------
    snr : float
        Per-sample amplitude SNR of the test cell.
    dwell : int
        Coherent integration length M, as in dp_det_pd().
    threshold : float
        The known-noise threshold eta, as dp_det_threshold().
    k : float
        Reference cells, the test cell included.
    leak : float
        Signal non-centrality energy in the other k-1 cells, in the units
        of dp_det_pd()'s a^2 = 2 M snr^2; <= 0 is none.
    leak_cells : float
        Cells that energy is spread over, at most k-1; <= 0 spreads it over
        all of them.

    Returns
    -------
    float
        Detection probability, between 0 and 1.

    Examples
    --------
    >>> from doppler.detection import det_pd, det_pd_cfar, det_threshold
    >>> eta = det_threshold(pfa=1e-3)
    >>> round(det_pd(snr=0.3, dwell=64, threshold=eta), 4)   # noise known
    0.4285
    >>> round(det_pd_cfar(0.3, 64, eta, 128.0, 0.0, 0.0), 4)  # 128-cell ref
    0.4068
    >>> round(det_pd_cfar(0.3, 64, eta, 128.0, 40.0, 4.0), 4)  # signal in it
    0.3299
    >>> round(det_pd_cfar(0.3, 64, eta, 1e12, 0.0, 0.0), 4)   # k -> inf
    0.4285

    """

def det_size_onmid(
    mean: float,
    var: float,
    pfa: float,
    pd: float,
    budget: float,
) -> DetOnmid:
    """Size a two-sample (on-time and mid) block lock.

    Sizes the block with dp_det_dwell_gauss(mean, var, pd, pfa), the
    threshold with dp_det_threshold_gauss(mean, pd, pfa), and the verify
    counts with dp_det_verify_count(pfa, budget) (up) and
    dp_det_verify_count(1 - pd, budget) (down). The caller supplies the
    measured moments of its own statistic; `var` is the H0 long-run
    variance S(0) = Σₖ γₖ, not the per-symbol variance γ0, because the
    block mean's variance is the sum of every lag's covariance. For the
    half-symbol-overlap rectangle only lag 1 is non-zero, so S(0) = γ0 +
    2γ1 there; a pulse with more overlap (RRC has γ2 != 0) needs the full
    sum.

    Parameters
    ----------
    mean : float
        H1 mean of the per-symbol statistic at the operating point.
    var : float
        H0 long-run variance S(0) = Σₖ γₖ of the block mean's sum (the
        per-symbol variance plus twice each lag's covariance). Deviation:
        on strongly anti-correlated terms (RRC 0.35) the sizer understates
        Pfa at small B: 1.39e-3 at B = 33 against 1e-3. The cause is the
        finite-block variance and a tail heavier than Gaussian, and the
        split is not measured here (#3571).
    pfa : float
        Per-block false-alarm target, in (0, 1).
    pd : float
        Per-block detection target, in (pfa, 1).
    budget : float
        Per-decision false-transition budget, in (0, 1).

    Returns
    -------
    DetOnmid
        The sizing. A refusal returns avgs == 0, the same as the other
        sizers: a refused operating point is never given a plausible block.
        Refused for a mean or variance that is not positive, a pfa or pd
        outside its range, a budget outside (0, 1), or a block below one
        look.

    Examples
    --------
    >>> from doppler.detection import det_size_onmid
    >>> z = det_size_onmid(0.462, 0.914, 1e-3, 0.99, 1e-6)
    >>> z.avgs, (z.n_up, z.n_down)
    (126, (2, 3))
    >>> det_size_onmid(0.0, 0.914, 1e-3, 0.99, 1e-6).avgs
    0

    """

def det_transition_tail(B: int, pe: float, k: int, model: int) -> float:
    """Tail of the decision-transition count in a block of `B` decisions.

    The hold counts N_c, the number of adjacent decision pairs (B − 1 of
    them) whose decisions differ. Under DP_DET_TRANS_GAP (constant truth,
    decisions with iid errors of probability `pe`) N_c is computed exactly
    by a two-state dynamic programme over the error state, because the
    flips come in pairs and are not independent: this returns P(N_c >= k),
    the probability that a gap block would be counted as data (the false
    update). Under DP_DET_TRANS_DATA (fair iid data) each adjacent pair
    differs with probability one half independently of the errors, so N_c
    is Binomial(B − 1, 1/2) and this returns P(N_c < k), the probability
    that a data block would be held (the miss).

    Parameters
    ----------
    B : int
        Decisions in the block, 2 to 4096.
    pe : float
        Decision error probability, in from 0 to 1 inclusive.
    k : int
        Transition threshold, in from 0 to B − 1 inclusive.
    model : int
        DP_DET_TRANS_GAP or DP_DET_TRANS_DATA.

    Returns
    -------
    float
        The tail probability in from 0 to 1 inclusive, or -1 for an
        argument out of range.

    Examples
    --------
    >>> from doppler.detection import det_transition_tail
    >>> f"{det_transition_tail(126, 0.019, 19, 0):.2e}"
    '8.46e-05'
    >>> det_transition_tail(126, 0.019, 200, 0)
    -1.0

    """

def det_transition_threshold(
    B: int,
    pe: float,
    target: float,
) -> tuple[int, float]:
    """Smallest transition threshold meeting a false-update target.

    Returns the smallest k with P(N_c >= k) <= target under the gap model
    AND P(N_c < k) <= target under the data model, so a data block is
    almost never held and a gap block almost never updates. If no k meets
    both, the function returns DP_ERR_INVALID and `miss` receives the
    smallest achievable max(gap tail, data miss), so the caller sees the
    shortfall.

    Parameters
    ----------
    B : int
        Decisions in the block, 2 to 4096.
    pe : float
        Decision error probability, in from 0 to 1 inclusive.
    target : float
        Target probability, in (0, 1).

    Returns
    -------
    tuple[int, float]
        DP_OK, or DP_ERR_INVALID.

        A tuple of the out parameters, in order:

        k_out : int
        miss : float

    Examples
    --------
    >>> from doppler.detection import det_transition_threshold
    >>> k, _miss = det_transition_threshold(126, 0.019, 5e-4)
    >>> k
    17

    """

def det_rate_interval(
    successes: float,
    trials: float,
    conf: float = 0.95,
) -> DetRate:
    """The interval on a rate measured over a FIXED number of trials.

    For a detection rate, a false-alarm rate or the share of trials that
    locked: the number of trials was chosen, and the successes were
    counted. It is the Wilson score interval, which stays between 0 and 1
    and does not shrink to a point when every trial succeeds or none does.

    An error rate whose run stopped on an ERROR count is the other
    experiment, with the trials as what was counted: dp_ber_confidence().

    Parameters
    ----------
    successes : float
        Trials that succeeded, 0 to trials. It may be a fraction, for the
        interval about an expected count.
    trials : float
        Trials made.
    conf : float, default 0.95
        Two-sided confidence in (0, 1); anything else selects 0.95.

    Returns
    -------
    DetRate
        The rate and its interval. With no trials nothing is known: `p_hat`
        is NAN and the limits are 0 and 1. A count below 0 or above trials
        is refused, with NAN in all three.

    Examples
    --------
    >>> from doppler.detection import det_rate_interval
    >>> r = det_rate_interval(95, 100)
    >>> round(r.p_hat, 2), round(r.lo, 3), round(r.hi, 3)
    (0.95, 0.888, 0.978)
    >>> r = det_rate_interval(0, 100)       # none seen is not a rate of zero
    >>> r.lo, round(r.hi, 3)
    (0.0, 0.037)

    """

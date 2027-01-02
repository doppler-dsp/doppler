# telemetry/telemetry.pyi — type stubs for the telemetry C extension.
import os
from typing import Any, Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class TelemetryStats(tuple[int, int, int, int]):
    """Context-wide telemetry counters, snapshotted together. Per-probe detail
    is probe_names + emitted(), which stay the SSOT for it.

    Attributes
    ----------
    dropped : int
        Records lost to ring overrun, monotonic over the context's lifetime.
    emitted : int
        Records written, summed over every probe.
    capacity : int
        Ring capacity in records.
    probes : int
        Registered probes.
    """

    @property
    def dropped(self) -> int:
        """Records lost to ring overrun, monotonic over the context's
        lifetime.
        """

    @property
    def emitted(self) -> int:
        """Records written, summed over every probe."""

    @property
    def capacity(self) -> int:
        """Ring capacity in records."""

    @property
    def probes(self) -> int:
        """Registered probes."""

STYPE: tuple[str, ...]
"""Names of the stype values, indexed by value."""
ENDIAN: tuple[str, ...]
"""Names of the endian values, indexed by value."""

@final
class Telemetry:
    """Creates a telemetry context with a ring of ring_records slots.

    Parameters
    ----------
    ring_records : int, default 16384
        Ring capacity in records: any size from 1 up, and dp_tlm_capacity() is
        exactly this number (buffer.h rounds the MAPPING behind it, not the
        capacity).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``ring_records must be
        at least 1, and small enough to map``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.telemetry import Telemetry
    >>> obj = Telemetry()

    """

    def __init__(self, ring_records: int = 16384) -> None: ...
    def read(
        self,
        n: int = 0,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """Drains records into out. Non-blocking.

        Consumer side of the SPSC ring: safe to call from a different thread
        than the producer. Returns immediately with whatever is available
        (possibly 0) — never spins.

        Parameters
        ----------
        n : int, default 0
            Records wanted; 0 means "everything available".
        out : npt.NDArray[Any] | None
            Destination.

        Returns
        -------
        NDArray[Any]
            Number of records copied out.

            One row per `dp_tlm_rec_t` record, with fields:

            n : int
                The event's input sample.
            value : float
                The scalar, narrowed to float.
            probe : int
                Probe id; index into the registry.
            flags : int
                Reserved; always 0.

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> eid = tlm.probe("sync.e")
        >>> for i in range(5):
        ...     tlm.emit(eid, i / 10)
        >>> recs = tlm.read(2)          # take two
        >>> recs.shape, recs.dtype.names
        ((2,), ('n', 'value', 'probe', 'flags'))
        >>> tlm.read().shape            # 0 means "everything left"
        (3,)
        >>> tlm.read().shape            # drained
        (0,)

        """

    def read_max_out(self) -> int:
        """Upper bound on what dp_tlm_read() can return right now.

        Simply the available count: a caller sizing a destination cannot know
        the request will be smaller, and jm's generated binding allocates this
        much, reads, then resizes to what actually came back.

        Returns
        -------
        int
            dp_tlm_avail(): records readable now.
        """

    def probe(self, name: str, decim: int = 1) -> int:
        """Registers (or re-registers) a named probe. Setup path, not hot.

        Idempotent by name: registering an existing name returns its id and
        updates decim (re-attach after a reset keeps ids stable). The
        decimation phase is primed so the FIRST event after registration emits.

        The probe reports on the block enable, for a value nothing places finer
        than its block; dp_tlm_probe_on() registers one on an event. Such a
        probe can report many times in one block, so it is thinned by its own
        reports. It is the only one that is.

        A cadence the name was given (dp_tlm_set_cadence()) stays and goes
        before decim, so an object that attaches its parts again in mid-run
        does not undo what the caller asked for.

        Parameters
        ----------
        name : str
            Probe name, e.g. "agc.gain_db". Must be shorter than
            DP_TLM_NAME_MAX.
        decim : int, default 1
            Emit every decim-th event; >= 1.

        Returns
        -------
        int
            Probe id (>= 0), or DP_ERR_INVALID on NULL/overlong name, decim ==
            0, a full table, or a name a cadence's sampler reports under
            (dp_tlm_set_cadence()).

        Raises
        ------
        ValueError
            If the C call returns a negative value. The exception message is
            ``probe: name is NULL or too long, decim is 0, or the table is
            full``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> tlm.probe("sync.e", decim=4)
        0
        >>> tlm.probe("sync.e")     # same name: same id, decim retuned
        0
        >>> tlm.probe_count
        1

        """

    def probe_id(self, name: str) -> int:
        """Looks up a probe id by name; ::DP_ERR_INVALID if unknown.

        Parameters
        ----------
        name : str
            Probe name as passed to dp_tlm_probe().

        Returns
        -------
        int
            Probe id (>= 0), or ::DP_ERR_INVALID if no such probe.

        Raises
        ------
        KeyError
            If the C call returns a negative value. The exception message is
            ``no probe by that name``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> _ = tlm.probe("agc.gain_db")
        >>> tlm.probe_id("agc.gain_db")
        0
        >>> tlm.probe_id("never.registered")
        Traceback (most recent call last):
        KeyError: 'no probe by that name (rc=-4)'

        """

    def set_decim(self, name: str, decim: int) -> None:
        """Retunes an EXISTING probe's decimation, by name.

        Distinct from dp_tlm_probe(), which registers on a miss: this refuses
        an unknown name rather than quietly creating a probe nothing emits to,
        which is what a typo in a retune call deserves. A cadence on the probe
        (dp_tlm_set_cadence()) ends: a probe is thinned one way or the other.

        Parameters
        ----------
        name : str
            Name of an ALREADY registered probe.
        decim : int
            Emit every decim-th event; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_decim failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> _ = tlm.probe("sync.e", decim=1)
        >>> tlm.set_decim("sync.e", 8)      # retune the existing probe
        >>> tlm.set_decim("typo.e", 8)      # refused, not silently created
        Traceback (most recent call last):
        ValueError: set_decim failed (rc=-4)

        """

    def set_cadence(
        self,
        name: str,
        samples: int,
        sampler: str = "last",
    ) -> None:
        """Puts probes on a cadence in input samples, by name or prefix.

        On a cadence of N every record has a multiple of N as its n, on the
        caller's own index, whatever event the probe is on. So probes of
        different events, one a code period and one a symbol, share their rows.

        What is recorded is the sampler's choice, over the window of the events
        after the multiple before, up to and on this one:

        - **last** (the default): the latest value, as if a register were read
          right after sample n. No record at a multiple means that there was no
          event since, and the register still holds the value before.
        - **min**, **max**, **mean**: over the values of the window's events. A
          window without an event has no record. The mean is over events, not
          over samples; it says nothing of a state, or of a phase that wraps. A
          NaN makes the mean NaN; min and max pass over it.

        Two more stand alone, and are not combined with any other:

        - **next**: the first value at or after the multiple, recorded at the
          multiple. This is the cheap one: an object knows before an event that
          nobody wants it (dp_tlm_event_due()) and works nothing out, where the
          others need every event. Rows are shared as with last. Of several
          multiples with no event between them, the latest has the record.
        - **change**: each value that differs from the one before, on its own
          event's sample; samples is then not used, and need only be >= 1. The
          first value is written, and dp_tlm_flush() writes the last. A state
          or a flag is on it from the start (dp_tlm_probe_state()), and a
          cadence set by prefix leaves it there. An object looks at its states
          for next to nothing; any other probe on change needs every event, as
          last does. A change that finds the ring full is counted as dropped,
          and the probe writes what it is at the next event that finds room, or
          at a flush.

        A row is exact for a probe on an event its object places
        (dp_tlm_probe_on()). A probe on the block (dp_tlm_probe()) reports all
        it has at the block's first sample, so its row holds the last value of
        a whole block, up to a block later than n, and there are no more rows
        than blocks. Shorter blocks give finer rows.

        last keeps the probe's name. Each other sampler asked for gets a probe
        of its own, on the same enable: "rx.code.e.min", ".max", ".mean". If
        last is not asked for, the probe itself writes nothing until its
        cadence ends.

        A window is written at the first event past it, one record for each
        sampler however many multiples went by, and by dp_tlm_flush(). An event
        without a place is left out and moves nothing. An index that goes back,
        as when a recording is played again, drops the window that was open.

        Call it after the attach that registers the probes, from the thread
        that steps them: any object's probes take one, and the object does not
        know. It lasts until dp_tlm_set_decim() or a samples of 0, which puts a
        state back on change, also if the object is attached again. Setting one
        again replaces it and drops an open window.

        Parameters
        ----------
        name : str
            A probe ("rx.code.e"), or a prefix ("rx.code", "rx") for every
            probe registered under it so far.
        samples : int
            Input samples, >= 1; or 0 to go back to the decimation.
        sampler : str, default "last"
            One or more of "last", "min", "max" and "mean", with commas
            between: "min,max"; or "next"; or "change". NULL is "last".

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_cadence failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> tlm.set_cadence("agc", 1000)
        >>> for n in range(0, 3000, 300):
        ...     tlm.set_now(n)
        ...     tlm.emit(pid, float(n))
        >>> [(int(r["n"]), float(r["value"])) for r in tlm.read()]
        [(0, 0.0), (1000, 900.0), (2000, 1800.0)]
        >>> tlm.set_cadence("agc.gain_db", 1000, "min,max")
        >>> list(tlm.probe_names)
        ['agc.gain_db', 'agc.gain_db.min', 'agc.gain_db.max']
        >>> tlm.set_cadence("agc.gain_db", 1000, "next")
        >>> for n in range(3000, 6000, 300):
        ...     tlm.set_now(n)
        ...     tlm.emit(pid, float(n))
        >>> [(int(r["n"]), float(r["value"])) for r in tlm.read()]
        [(3000, 3000.0), (4000, 4200.0), (5000, 5100.0)]
        >>> tlm.set_cadence("typo", 1000)
        Traceback (most recent call last):
        ValueError: set_cadence failed (rc=-4)

        """

    def flush(self) -> None:
        """Writes the windows that are complete but still open, and the value
        each state ends with.

        A probe on a cadence writes a window at the first event past it, so the
        last one of a run is still open when the run ends. This writes each
        whose multiple the input has reached: a sample dp_tlm_set_now() has
        named, or one taken since by the object that places the probe's event,
        or for a probe that none does, by any. A multiple still ahead stays
        open.

        A probe on change gets its present value once more, at the last sample
        any object is known to have taken, so that the records say how long it
        lasted. Nothing is written if its last record is there already.

        Closing a capture does it for you. Call it yourself, between blocks and
        from the thread that steps, before the last read of a bare ring.

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> tlm.set_cadence("agc", 1000)
        >>> tlm.set_now(700)
        >>> tlm.emit(pid, 1.5)
        >>> tlm.set_now(1100)
        >>> len(tlm.read())                # no event past 1000 yet
        0
        >>> tlm.flush()
        >>> tlm.read()["n"].tolist()
        [1000]

        """

    def emit(self, id: int, v: float) -> None:
        """Validating dp_tlm_emit(): refuses an id the registry never issued.

        The out-of-line twin of the inline hot-path emit, for callers whose id
        did not come from dp_tlm_probe() on this context — in practice, a
        language binding, where the id is whatever the caller passed.
        dp_tlm_emit() checks only the ARRAY bound (see its docs: checking
        n_probes there costs ~16% of the decimated path), so an in-range but
        unregistered id reaches it and emits a record against a probe nobody
        registered. Here that is an error.

        C hot loops keep calling dp_tlm_emit() directly and pay nothing for
        this.

        Parameters
        ----------
        id : int
            Probe id from dp_tlm_probe() on THIS context.
        v : float
            The scalar, narrowed to float by the ring record.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``emit failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("rx.snr_db")
        >>> tlm.emit(pid, 12.5)
        >>> float(tlm.read()[0]["value"])
        12.5

        An id the registry never issued is refused, not written:

        >>> tlm.emit(pid + 1, 1.0)
        Traceback (most recent call last):
        ValueError: emit failed (rc=-4)

        """

    def set_now(self, n: int) -> None:
        """Gives the input index of the next block's first sample, and — when a
        capture is open — closes out the block just finished.

        It latches the block enable, so probes registered with dp_tlm_probe()
        report at it, and it is what an object's dp_tlm_event_take() numbers
        the block's samples from.

        Call once per block from whoever owns the pipeline's sample clock
        (`dp_tlm_set_now (tlm, clk->n)`). NULL-safe so pipeline glue can call
        it unconditionally.

        Callers already place this at the top of the block loop, *before*
        stepping, which makes it exactly the boundary a lossless capture needs:
        delegating here drains the PREVIOUS block, leaving the ring empty as
        the next one starts. That is the invariant dp_tlm_block_bound() is
        sized against, so an existing `set_now / steps / read` loop becomes
        lossless by opening a capture and changing nothing else.

        With no capture open it is two stores. The delegation is a cold branch
        on a per-block call, never a per-sample one, so it is nowhere near the
        hot loops dp_tlm_emit() cares about.

        Parameters
        ----------
        n : int
            Input index of the block's first sample.

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> tlm.set_now(1000)           # top of the block, before stepping
        >>> tlm.emit(pid, -3.5)
        >>> rec = tlm.read()[0]
        >>> int(rec["n"]), float(rec["value"])
        (1000, -3.5)

        """

    def emitted(self, id: int) -> int:
        """Records written for probe id (post-decimation, post-drop).

        Reconcile against dp_tlm_dropped() to account for losses: what a probe
        emitted is what reached the ring, not what the call sites offered it.

        Parameters
        ----------
        id : int
            Probe id from dp_tlm_probe().

        Returns
        -------
        int
            Records written for that probe, 0 for an unknown id.

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> eid = tlm.probe("sync.e", decim=2)
        >>> for i in range(4):
        ...     tlm.emit(eid, i / 10)
        >>> tlm.emitted(eid)            # decim=2: half the events
        2
        >>> tlm.dropped
        0

        """

    def stats(self) -> TelemetryStats:
        """Snapshots the context's counters. Zeroed for a NULL context.

        Returns
        -------
        TelemetryStats
            The four counters as one ::dp_tlm_stats_t value.

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> tlm.emit(pid, -3.5)
        >>> tlm.stats()
        doppler.telemetry.TelemetryStats(dropped=0, emitted=1, capacity=4096, probes=1)
        >>> tlm.stats().emitted
        1

        """

    def read_dict(
        self,
        n: int = 0,
        index: bool = False,
        seconds: bool = False,
        fs: float = 0.0,
    ) -> dict[str, NDArray[np.float32] | tuple[NDArray[np.uint64], NDArray[np.float32]] | tuple[NDArray[np.float64], NDArray[np.float32]]]:
        """Drains like read(), but grouped by probe name.

        The same records read() returns, split per probe so a consumer never
        writes the ``recs[recs["probe"] == tlm.probe_id(name)]["value"]``
        filter or the id-to-name inversion by hand. Every REGISTERED probe
        gets a key, including one that emitted nothing this drain, so the key
        set is stable across calls.

        Consuming: this DRAINS the ring, exactly as read() does. Calling both
        in one loop splits the records between them.

        Parameters
        ----------
        n : int, optional
            Records wanted; 0 (the default) means everything available.
        index : bool, optional
            When True each value is ``(n, values)`` — the input sample of each
            event, a whole number. When False (the default) each value is just
            the values array, with every record in it.
        seconds : bool, optional
            When True each value is ``(t, values)``, ``t`` the event's sample over
            `fs`. ``round(t * fs)`` is the sample again.
        fs : float, optional
            The sample rate in Hz, which `seconds` needs: nothing here knows it.

        Returns
        -------
        dict
            ``{probe_name: values}``, or ``{probe_name: (n, values)}`` when
            `index` is True, or ``{probe_name: (t, values)}`` when `seconds` is.

        Raises
        ------
        ValueError
            `seconds` without an `fs` above 0, or with `index`.

        Examples
        --------
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> eid = tlm.probe("sync.e")
        >>> lid = tlm.probe("sync.lock")
        >>> tlm.set_now(7)
        >>> tlm.emit(eid, 0.5)
        >>> tlm.emit(lid, 1.0)
        >>> d = tlm.read_dict()
        >>> sorted(d)
        ['sync.e', 'sync.lock']
        >>> d["sync.e"]
        array([0.5], dtype=float32)
        >>> n, v = tlm.read_dict(index=True)["sync.e"]
        >>> n.size          # drained by the call above
        0

        """

    @property
    def probe_names(self) -> dict[str, int]:
        """Registered probes as `{name: id}`, in registration order. The
        inverse of `probe_id()`, and what a consumer needs to resolve a
        record's `probe` field back to a name.
        """

    @property
    def capacity(self) -> int:
        """Ring capacity in records: exactly the number passed to the
        constructor, on every machine.
        """

    @property
    def dropped(self) -> int:
        """Records lost to ring overrun over this context's lifetime,
        monotonic. Non-zero means a hole; prefer a `Capture`, which makes
        overrun arithmetically impossible rather than merely countable.
        """

    @property
    def probe_count(self) -> int:
        """Number of registered probes."""

    @property
    def avail(self) -> int:
        """Records currently readable, without consuming them. A lower bound
        while a producer is running -- the true count can only grow after the
        snapshot.
        """

    @property
    def _capsule(self) -> Any:
        """capsule."""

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

    def __enter__(self) -> "Telemetry":
        """Enter a context manager, returning this object.

        Lets a Telemetry be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Telemetry
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Telemetry.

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
class MemoryCapture:
    """Opens a capture that accumulates in memory instead of a file.

    Identical to dp_tlm_capture_open() with a NULL path, and exists as its own
    entry point because "no file" is a *different constructor*, not a
    degenerate path string: the two flavours differ in what they can answer
    afterwards. A memory capture can hand back its records
    (dp_tlm_capture_read()); a file capture cannot, because the file IS the
    capture. Splitting the constructors lets each Python flavour carry only the
    methods that mean something for it, rather than one class with an accessor
    that returns nothing half the time.

    Parameters
    ----------
    tlm : Any
        Telemetry context to capture. Must outlive the capture.
    block_samples : int
        The LARGEST number of input samples processed between two boundaries —
        the step of your own block loop, not a buffer size to tune.
        Over-stating it costs only memory; under-stating it is the one way to
        lose a record, and close() reports it.
    clock : Any
        The pipeline's sample clock, borrowed for the sidecar's time base. Read
        at close(), so later track() corrections are picked up. Must outlive
        the capture. Pass None to state that there is no time base: the sidecar
        then omits the rate and epoch keys rather than fabricating them into a
        file that outlives the process. The argument itself is not omittable —
        say None deliberately.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``capture could not be
        opened: attach every probe BEFORE opening (the ring is sized from the
        probe table, so no probes means no bound), pass a non-zero
        block_samples, use a context with no capture already open, and — for
        the file flavour — a writable path``.

    Examples
    --------
    >>> from doppler.telemetry import Telemetry, MemoryCapture
    >>> from doppler.wfm import SampleClock
    >>> tlm = Telemetry(1 << 12)
    >>> pid = tlm.probe("agc.gain_db")   # probes FIRST: they set the bound
    >>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))
    >>> for blk in range(4):
    ...     tlm.set_now(blk * 256)       # drains the block just finished
    ...     tlm.emit(pid, float(blk))
    >>> cap.close()                      # raises if anything was lost
    >>> [float(v) for v in cap.records()["value"]]
    [0.0, 1.0, 2.0, 3.0]
    >>> cap.dropped
    0

    """

    def __init__(
        self,
        tlm: Telemetry,
        block_samples: int,
        clock: object | None,
    ) -> None: ...
    def records(
        self,
        n: int = 0,
        out: npt.NDArray[Any] | None = None,
    ) -> NDArray[Any]:
        """Copies accumulated records out. Memory mode only.

        The copying twin of dp_tlm_capture_records(): same records, same order,
        but into caller memory rather than a borrowed pointer. Both exist
        because they serve opposite callers — a C consumer wants the zero-copy
        view, and a binding must not hand out a pointer the capture can free
        underneath it.

        Deliberately the same shape as dp_tlm_read(), so the two drains bind
        identically and neither needs a second convention invented for it.

        Parameters
        ----------
        n : int, default 0
            Records wanted; 0 means "everything accumulated".
        out : npt.NDArray[Any] | None
            Destination.

        Returns
        -------
        NDArray[Any]
            Number of records copied out.

            One row per `dp_tlm_rec_t` record, with fields:

            n : int
                The event's input sample.
            value : float
                The scalar, narrowed to float.
            probe : int
                Probe id; index into the registry.
            flags : int
                Reserved; always 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.telemetry import Telemetry, MemoryCapture
        >>> from doppler.wfm import SampleClock
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))
        >>> for blk in range(4):
        ...     tlm.set_now(blk * 256)
        ...     tlm.emit(pid, float(blk))
        >>> cap.close()
        >>> [float(v) for v in cap.records()["value"]]
        [0.0, 1.0, 2.0, 3.0]
        >>> cap.records(2).shape             # 0 (the default) means "all"
        (2,)

        """

    def records_max_out(self) -> int:
        """Upper bound on what dp_tlm_capture_read() can return right now.

        The accumulated count: a caller sizing a destination cannot know its
        own request will be smaller, and the generated binding allocates this
        much, reads, then resizes to what actually came back.

        Returns
        -------
        int
            Records accumulated in memory; always 0 for a file capture.
        """

    def block(self) -> None:
        """Block boundary: drains the ring to empty.

        Grows the ring first if probes appeared since the last boundary, which
        is safe precisely here — the ring is about to be emptied and the
        producer is between blocks. Then copies everything available into the
        active staging buffer, handing it to the sink and swapping when it can
        no longer hold another block.

        **May block** in file mode, if the writer still holds the other buffer.
        That wait is the backpressure that keeps the capture lossless; it
        happens at the boundary, never inside the DSP loop.

        Usually reached through dp_tlm_set_now() rather than called directly.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``block failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry, MemoryCapture
        >>> from doppler.wfm import SampleClock
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))
        >>> tlm.emit(pid, 1.5)

        An explicit boundary; set_now() reaches this for you:

        >>> cap.block()
        >>> cap.count
        1

        """

    def close(self) -> None:
        """Final boundary, then flush, join, and write the sidecar.

        Sweeps the tail the last block left behind, writes the complete windows
        of probes on a cadence (dp_tlm_flush()), drains the staging buffers,
        joins the writer thread, closes the file and writes `<path>-meta`.
        Idempotent: a second call is a no-op returning the first call's
        verdict.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``the capture has a hole: records were dropped, which the block
            bound makes impossible unless a step ran longer than block_samples
            or no boundary was reached at all — see Capture.dropped``, with the
            return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry, MemoryCapture
        >>> from doppler.wfm import SampleClock
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))
        >>> for blk in range(4):
        ...     tlm.set_now(blk * 256)
        ...     tlm.emit(pid, float(blk))
        >>> cap.close()          # silent: the block contract was honoured
        >>> cap.close()          # idempotent, same verdict

        Breaking the contract -- here, never reaching a boundary at all -- is the
        one way to lose a record, and it is reported rather than absorbed:

        >>> tlm2 = Telemetry(1 << 12)
        >>> p2 = tlm2.probe("x")
        >>> bad = MemoryCapture(tlm2, 8, SampleClock(1e6))
        >>> for i in range(20000):
        ...     tlm2.emit(p2, float(i))
        >>> bad.close()  # doctest: +ELLIPSIS
        Traceback (most recent call last):
        ValueError: the capture has a hole: ...

        """

    def write_csv(
        self,
        path: str | os.PathLike,
        probes: str | None = None,
        seconds: bool = False,
        fs: float = 0.0,
    ) -> None:
        """Writes a closed capture as CSV: input samples, then the probes.

        The first column is sample, the others are the probes by name. There is
        a row for each n at which some probe written has a record, in rising
        order; so with a cadence shorter than the time between events the
        sample column has gaps. A value reads back to the same float.

        A cell is empty where its probe has no record at that n, with one
        exception: a probe on the sampler last, next or change, as every state
        and flag is, has the value it still has there, from its first record
        on. That is so after a signal is lost and its loops are released, too:
        the value stays and describes nothing any more. Write the object's
        state or lock probe beside it, which is the column that tells.

        A probe that reports twice at one n gets a second row.

        With seconds there is a second column, seconds: the sample over the
        rate. The sample is what was recorded and the time is made from it
        here, so `round (seconds * fs)` is the sample again.

        Parameters
        ----------
        path : str | os.PathLike
            CSV file; truncated if it exists. Not the capture's own file or
            sidecar, which is refused.
        probes : str | None, default None
            Probes or prefixes, with commas between, in the order of the
            columns: "rx.state,rx.code". NULL or "" is every probe.
        seconds : bool, default False
            Write the seconds column too.
        fs : float, default 0.0
            Its rate in Hz; 0 is the capture's own, from its clock.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``write_csv: close the capture first, name only probes it has, and
            give a path that can be written and is not its own file; seconds
            needs a sample rate, the clock's or fs``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import os, tempfile
        >>> from doppler.telemetry import MemoryCapture, Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> a, b = tlm.probe("agc.gain_db"), tlm.probe("agc.p_avg")
        >>> tlm.set_cadence("agc.gain_db", 100)
        >>> with MemoryCapture(tlm, 100, None) as cap:
        ...     for n in range(0, 400, 100):
        ...         tlm.set_now(n)
        ...         if n < 200:
        ...             tlm.emit(a, n / 8)
        ...         tlm.emit(b, 1.0)
        >>> path = os.path.join(tempfile.mkdtemp(), "agc.csv")
        >>> cap.write_csv(path)
        >>> print(open(path).read(), end="")
        sample,agc.gain_db,agc.p_avg
        0,0,1
        100,12.5,1
        200,12.5,1
        300,12.5,1
        >>> cap.write_csv(path, "agc.p_avg", seconds=True, fs=1e6)
        >>> print(open(path).read(), end="")
        sample,seconds,agc.p_avg
        0,0,1
        100,0.0001,1
        200,0.0002,1
        300,0.0003,1

        """

    def read_dict(
        self,
        n: int = 0,
        index: bool = False,
        blocks: list[tuple[int, int | None]] | None = None,
        seconds: bool = False,
        fs: float = 0.0,
        at: str | None = None,
    ) -> dict[str, Any]:
        """The captured records, grouped by probe name.

        records() hands back one structured array carrying every probe
        interleaved; this splits it, so a consumer never writes the
        ``recs[recs["probe"] == id]["value"]`` filter or the id-to-name
        inversion by hand. Every REGISTERED probe gets a key, including one
        that captured nothing, so the key set is stable.

        Like records(), this does NOT consume — call it as often as you like.

        Parameters
        ----------
        n : int, optional
            Records to take from the front; 0 (the default) means all.
        index : bool, optional
            When True each value is ``(n, values)`` — the input sample of each
            event, a whole number.
        blocks : list of (int, int or None), optional
            One ``(index, nanoseconds)`` a block: its first input sample, as given
            to ``set_now()``, and when that sample was taken, or None if nobody
            knows. Each value is then ``(t, values)`` with ``t`` a timestamp,
            ``datetime64[ns]``: NaT for an event that lies before the first row or
            in a block without a time. Every block needs its row, and the indices rise. It needs a sample rate.
        seconds : bool, optional
            When True each value is ``(t, values)``, ``t`` the event's sample over
            the sample rate, from sample 0. ``round(t * fs)`` is the sample again.
        fs : float, optional
            The sample rate in Hz; 0 (the default) is the capture's own, from its
            clock.
        at : str, optional
            A probe's name. Each series then has one value for each record of that
            probe, so that every probe is on its samples: a flag, which is written
            only when it changes, beside its metric. A probe on ``last``, ``next`` or
            ``change``, as every state and flag is, has its latest value there; any
            other has its record on that sample, or NaN. A row is one of
            write_csv()'s. With `index` or `seconds` all share that axis.

        Returns
        -------
        dict
            ``{probe_name: values}``, or ``{probe_name: (n, values)}`` when
            `index` is True, or ``{probe_name: (t, values)}`` with `blocks` or
            `seconds`.

        Raises
        ------
        ValueError
            `blocks` is empty or does not rise; `seconds` or `blocks` has no sample
            rate; or more than one of `index`, `blocks` and `seconds` is asked for
            with `seconds`; or `at` names no probe, or is given with `n` or `blocks`.

        Examples
        --------
        A lock flag over its metric:

        >>> from doppler.telemetry import MemoryCapture, Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> lock, locked = tlm.probe("rx.lock"), tlm.probe("rx.locked")
        >>> tlm.set_cadence("rx.locked", 1, "change")
        >>> with MemoryCapture(tlm, 64, None) as cap:
        ...     for k, metric in enumerate([0.25, 0.5, 1.0, 0.75]):
        ...         tlm.set_now(64 * k)
        ...         tlm.emit(lock, metric)
        ...         tlm.emit(locked, float(metric > 0.5))
        >>> rows = cap.read_dict(at="rx.lock")
        >>> rows["rx.lock"]
        array([0.25, 0.5 , 1.  , 0.75], dtype=float32)
        >>> rows["rx.locked"]
        array([0., 0., 1., 1.], dtype=float32)

        Each probe with its own records:

        >>> from doppler.telemetry import MemoryCapture, Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> eid = tlm.probe("sync.e")
        >>> with MemoryCapture(tlm, 64, None) as cap:
        ...     tlm.set_now(0)
        ...     tlm.emit(eid, 0.25)
        ...     tlm.set_now(64)
        >>> n, v = cap.read_dict(index=True)["sync.e"]
        >>> v
        array([0.25], dtype=float32)
        >>> n
        array([0], dtype=uint64)
        >>> t, v = cap.read_dict(seconds=True, fs=1e6)["sync.e"]
        >>> t
        array([0.])

        """

    def load(self, path: str | os.PathLike, /) -> "MemoryCapture":
        """A filed capture, read back into memory.

        What a `Capture` wrote, closed and with the names from its sidecar, so
        records(), read_dict() and write_csv() work on it as on one made here.

        Parameters
        ----------
        path : str or os.PathLike
            The file `Capture` was given; its ``<path>-meta`` has to lie beside it.

        Returns
        -------
        MemoryCapture
            Closed, with a context of its own.

        Raises
        ------
        OSError
            A file cannot be read.
        ValueError
            It is not a capture, or not all of one.

        Examples
        --------
        >>> import os, tempfile
        >>> from doppler.telemetry import Capture, MemoryCapture, Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> path = os.path.join(tempfile.mkdtemp(), "rx.tlm")
        >>> with Capture(tlm, 256, path, None):
        ...     tlm.set_now(256)
        ...     tlm.emit(pid, 1.5)
        >>> MemoryCapture.load(path).read_dict()
        {'agc.gain_db': array([1.5], dtype=float32)}

        """

    @property
    def count(self) -> int:
        """Records captured so far, across memory and file alike."""

    @property
    def dropped(self) -> int:
        """Records the ring dropped during THIS capture (latched at open
        against the context's monotonic counter). Non-zero means a hole.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.

        Raises
        ------
        ValueError
            If the C destructor reports failure. Raised from an explicit call
            and from ``__exit__`` alike, so a failing teardown propagates out
            of a ``with`` block (gh-541).
        """

    def __enter__(self) -> "MemoryCapture":
        """Enter a context manager, returning this object.

        Lets a MemoryCapture be used in a `with` statement so its C resources
        are finalized deterministically on exit rather than at collection time.

        Returns
        -------
        MemoryCapture
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, finalizing the MemoryCapture.

        Equivalent to calling `close()`. The MemoryCapture is **not** released
        here: it stays usable, which is what makes results gathered during the
        `with` body readable after it. The memory is freed when the object is
        collected.

        Returns ``None``, so an exception raised inside the `with` body
        propagates normally; this never suppresses one.

        If the body raised and closing fails too, the body's exception is the
        one that propagates; the failed close is added to it as a note on
        Python 3.11 and later (gh-3206).

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Given a note if closing fails.
        tb : object | None
            Traceback object, or None. Ignored.

        Raises
        ------
        ValueError
            If ``close()`` reports failure. ``__exit__`` calls it and raises
            what it raises, so a failed finalize propagates out of the ``with``
            block (gh-805 §H).
        """

@final
class Capture:
    """Opens a lossless capture over t and arms the boundary drain.

    Sizes the ring to `dp_tlm_block_bound (t, block_samples)`, so **attach
    every probe first** — an object's `*_set_telemetry` is what registers them.
    A probe registered later is not a disaster: dp_tlm_capture_block()
    re-checks the bound and grows before the larger block can cost a record.

    At most one capture per context; opening a second fails.

    Parameters
    ----------
    tlm : Any
        Telemetry context to capture. Must outlive the capture.
    block_samples : int
        The LARGEST number of input samples processed between two boundaries —
        the step of your own block loop.
    path : str | os.PathLike
        Output file, truncated if it exists. The 16-byte record layout IS the
        file, so np.fromfile reads it directly; a <path>-meta JSON sidecar
        carries the probe table, the counters and the time base.
    clock : Any
        The pipeline's sample clock, borrowed for the sidecar's time base — see
        MemoryCapture. Pass None to state that there is no time base; the
        argument itself is not omittable.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``capture could not be
        opened: attach every probe BEFORE opening (the ring is sized from the
        probe table, so no probes means no bound), pass a non-zero
        block_samples, use a context with no capture already open, and — for
        the file flavour — a writable path``.

    Examples
    --------
    >>> import os, tempfile
    >>> from doppler.telemetry import Telemetry, Capture
    >>> from doppler.wfm import SampleClock
    >>> tlm = Telemetry(1 << 12)
    >>> pid = tlm.probe("agc.gain_db")   # probes FIRST: they set the bound
    >>> path = os.path.join(tempfile.mkdtemp(), "rx.tlm")
    >>> with Capture(tlm, 256, path, SampleClock(1e6)) as cap:
    ...     for blk in range(4):
    ...         tlm.set_now(blk * 256)   # drains the block just finished
    ...         tlm.emit(pid, float(blk))
    >>> os.path.exists(path + "-meta")   # the sidecar, written at close
    True

    The 16-byte record layout IS the file, so nothing doppler-specific is
    needed to read it back:

    >>> import numpy as np
    >>> dt = np.dtype({"names": ["n", "value", "probe", "flags"],
    ...                "formats": ["<u8", "<f4", "<u2", "<u2"],
    ...                "offsets": [0, 8, 12, 14], "itemsize": 16})
    >>> [float(v) for v in np.fromfile(path, dtype=dt)["value"]]
    [0.0, 1.0, 2.0, 3.0]

    """

    def __init__(
        self,
        tlm: Telemetry,
        block_samples: int,
        path: str | os.PathLike,
        clock: object | None,
    ) -> None: ...
    def block(self) -> None:
        """Block boundary: drains the ring to empty.

        Grows the ring first if probes appeared since the last boundary, which
        is safe precisely here — the ring is about to be emptied and the
        producer is between blocks. Then copies everything available into the
        active staging buffer, handing it to the sink and swapping when it can
        no longer hold another block.

        **May block** in file mode, if the writer still holds the other buffer.
        That wait is the backpressure that keeps the capture lossless; it
        happens at the boundary, never inside the DSP loop.

        Usually reached through dp_tlm_set_now() rather than called directly.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``block failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry, MemoryCapture
        >>> from doppler.wfm import SampleClock
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))
        >>> tlm.emit(pid, 1.5)

        An explicit boundary; set_now() reaches this for you:

        >>> cap.block()
        >>> cap.count
        1

        """

    def close(self) -> None:
        """Final boundary, then flush, join, and write the sidecar.

        Sweeps the tail the last block left behind, writes the complete windows
        of probes on a cadence (dp_tlm_flush()), drains the staging buffers,
        joins the writer thread, closes the file and writes `<path>-meta`.
        Idempotent: a second call is a no-op returning the first call's
        verdict.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``the capture has a hole: records were dropped, which the block
            bound makes impossible unless a step ran longer than block_samples
            or no boundary was reached at all — see Capture.dropped``, with the
            return code appended (gh-869).

        Examples
        --------
        >>> from doppler.telemetry import Telemetry, MemoryCapture
        >>> from doppler.wfm import SampleClock
        >>> tlm = Telemetry(1 << 12)
        >>> pid = tlm.probe("agc.gain_db")
        >>> cap = MemoryCapture(tlm, 256, SampleClock(1e6))
        >>> for blk in range(4):
        ...     tlm.set_now(blk * 256)
        ...     tlm.emit(pid, float(blk))
        >>> cap.close()          # silent: the block contract was honoured
        >>> cap.close()          # idempotent, same verdict

        Breaking the contract -- here, never reaching a boundary at all -- is the
        one way to lose a record, and it is reported rather than absorbed:

        >>> tlm2 = Telemetry(1 << 12)
        >>> p2 = tlm2.probe("x")
        >>> bad = MemoryCapture(tlm2, 8, SampleClock(1e6))
        >>> for i in range(20000):
        ...     tlm2.emit(p2, float(i))
        >>> bad.close()  # doctest: +ELLIPSIS
        Traceback (most recent call last):
        ValueError: the capture has a hole: ...

        """

    def write_csv(
        self,
        path: str | os.PathLike,
        probes: str | None = None,
        seconds: bool = False,
        fs: float = 0.0,
    ) -> None:
        """Writes a closed capture as CSV: input samples, then the probes.

        The first column is sample, the others are the probes by name. There is
        a row for each n at which some probe written has a record, in rising
        order; so with a cadence shorter than the time between events the
        sample column has gaps. A value reads back to the same float.

        A cell is empty where its probe has no record at that n, with one
        exception: a probe on the sampler last, next or change, as every state
        and flag is, has the value it still has there, from its first record
        on. That is so after a signal is lost and its loops are released, too:
        the value stays and describes nothing any more. Write the object's
        state or lock probe beside it, which is the column that tells.

        A probe that reports twice at one n gets a second row.

        With seconds there is a second column, seconds: the sample over the
        rate. The sample is what was recorded and the time is made from it
        here, so `round (seconds * fs)` is the sample again.

        Parameters
        ----------
        path : str | os.PathLike
            CSV file; truncated if it exists. Not the capture's own file or
            sidecar, which is refused.
        probes : str | None, default None
            Probes or prefixes, with commas between, in the order of the
            columns: "rx.state,rx.code". NULL or "" is every probe.
        seconds : bool, default False
            Write the seconds column too.
        fs : float, default 0.0
            Its rate in Hz; 0 is the capture's own, from its clock.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``write_csv: close the capture first, name only probes it has, and
            give a path that can be written and is not its own file; seconds
            needs a sample rate, the clock's or fs``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> import os, tempfile
        >>> from doppler.telemetry import MemoryCapture, Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> a, b = tlm.probe("agc.gain_db"), tlm.probe("agc.p_avg")
        >>> tlm.set_cadence("agc.gain_db", 100)
        >>> with MemoryCapture(tlm, 100, None) as cap:
        ...     for n in range(0, 400, 100):
        ...         tlm.set_now(n)
        ...         if n < 200:
        ...             tlm.emit(a, n / 8)
        ...         tlm.emit(b, 1.0)
        >>> path = os.path.join(tempfile.mkdtemp(), "agc.csv")
        >>> cap.write_csv(path)
        >>> print(open(path).read(), end="")
        sample,agc.gain_db,agc.p_avg
        0,0,1
        100,12.5,1
        200,12.5,1
        300,12.5,1
        >>> cap.write_csv(path, "agc.p_avg", seconds=True, fs=1e6)
        >>> print(open(path).read(), end="")
        sample,seconds,agc.p_avg
        0,0,1
        100,0.0001,1
        200,0.0002,1
        300,0.0003,1

        """

    @property
    def count(self) -> int:
        """Records captured so far, across memory and file alike."""

    @property
    def dropped(self) -> int:
        """Records the ring dropped during THIS capture (latched at open
        against the context's monotonic counter). Non-zero means a hole.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.

        Raises
        ------
        ValueError
            If the C destructor reports failure. Raised from an explicit call
            and from ``__exit__`` alike, so a failing teardown propagates out
            of a ``with`` block (gh-541).
        """

    def __enter__(self) -> "Capture":
        """Enter a context manager, returning this object.

        Lets a Capture be used in a `with` statement so its C resources are
        finalized deterministically on exit rather than at collection time.

        Returns
        -------
        Capture
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, finalizing the Capture.

        Equivalent to calling `close()`. The Capture is **not** released here:
        it stays usable, which is what makes results gathered during the `with`
        body readable after it. The memory is freed when the object is
        collected.

        Returns ``None``, so an exception raised inside the `with` body
        propagates normally; this never suppresses one.

        If the body raised and closing fails too, the body's exception is the
        one that propagates; the failed close is added to it as a note on
        Python 3.11 and later (gh-3206).

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Given a note if closing fails.
        tb : object | None
            Traceback object, or None. Ignored.

        Raises
        ------
        ValueError
            If ``close()`` reports failure. ``__exit__`` calls it and raises
            what it raises, so a failed finalize propagates out of the ``with``
            block (gh-805 §H).
        """

@final
class EventLog:
    """Opens (truncating) the flat event file for a run.

    Truncates, like dp_tlm_capture_open(): a log names one run, and appending
    to a previous run's file would merge two runs into one sidecar with no way
    for a reader to tell. To finalize a file this process did not write — the
    log of a run that crashed — use dp_event_log_write_meta(), which needs no
    log object.

    Parameters
    ----------
    path : str | os.PathLike
        Flat event file, truncated if it exists. One JSON object per line,
        flushed per event, so it can be tailed while the run is live and a
        crash costs at most the event being written.
    fc : float, default 0.0
        Channel centre frequency (Hz), or 0.0 when the input does not state one
        — a NATS stream, typically. It decides two things together, which is
        why it is one argument: whether an event can carry absolute
        core:freq_lower_edge/upper_edge keys, and what captures[0] reports as
        core:frequency. Unknown means OMITTED, never guessed.

    Raises
    ------
    OSError
        If construction fails. The exception message is ``event log could not
        be opened: the path must be non-empty and writable (the file is
        truncated if it exists)``.

    Examples
    --------
    >>> import json, os, tempfile
    >>> from doppler.telemetry import EventLog
    >>> d = tempfile.mkdtemp()
    >>> log = EventLog(os.path.join(d, "run.events"), fc=2.4e9)
    >>> log.field("emitter", 3)
    >>> log.field_str("state", "tracking")
    >>> log.append(48000, "seeded", bandwidth_hz=4.0e6)
    >>> log.finalize(os.path.join(d, "run.sigmf-meta"), fs=10e6)
    >>> m = json.load(open(os.path.join(d, "run.sigmf-meta")))
    >>> m["annotations"][0]["core:sample_start"]
    48000
    >>> m["annotations"][0]["doppler:state"]
    'tracking'
    >>> log.close()

    """

    def __init__(self, path: str | os.PathLike, fc: float = 0.0) -> None: ...
    def field(self, name: str, value: float) -> None:
        """Stages a numeric field for the next event.

        Rendered as `doppler:<name>` in the annotation, then cleared. Integral
        values print as integers (`3`, not `3.0`), which is what a reader
        expects of an emitter id.

        Parameters
        ----------
        name : str
            Field name, without the namespace — `"emitter"`, not
            `"doppler:emitter"`. Up to 31 bytes.
        value : float
            The value. A non-finite value is refused rather than written: JSON
            has no NaN, and a sidecar that cannot be parsed is worse than a
            missing field.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``field: the name is empty or longer than 31 bytes, the value is
            not finite (JSON has no NaN), or 16 fields are already staged``,
            with the return code appended (gh-869).

        Examples
        --------
        >>> import os, tempfile
        >>> from doppler.telemetry import EventLog
        >>> d = tempfile.mkdtemp()
        >>> log = EventLog(os.path.join(d, "run.events"))
        >>> log.field("cn0_db_hz", 47.5)
        >>> log.field("emitter", 3)          # integral: renders as 3
        >>> log.append(1024, "tracking")
        >>> log.count
        1
        >>> log.close()

        """

    def field_str(self, name: str, value: str) -> None:
        """Stages a string field for the next event.

        The string face of dp_event_log_field(), for the fields that are names
        rather than numbers — a state, a reason, a code.

        Parameters
        ----------
        name : str
            Field name, without the namespace.
        value : str
            The value; copied, up to 63 bytes.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``field_str: the name is empty or longer than 31 bytes, the value
            is longer than 63 bytes, or 16 fields are already staged``, with
            the return code appended (gh-869).

        Examples
        --------
        >>> import json, os, tempfile
        >>> from doppler.telemetry import EventLog
        >>> d = tempfile.mkdtemp()
        >>> log = EventLog(os.path.join(d, "run.events"))
        >>> log.field_str("state", "tracking")
        >>> log.append(1024, "seeded")
        >>> log.close()
        >>> line = open(os.path.join(d, "run.events")).readline()
        >>> json.loads(line)["doppler:state"]
        'tracking'

        """

    def append(
        self,
        sample_start: int,
        label: str,
        sample_count: int = 0,
        freq_hz: float = 0.0,
        bandwidth_hz: float = 0.0,
    ) -> None:
        """Appends one event and consumes the staged fields.

        Writes one JSON object on one line and flushes it, so a reader tailing
        the file sees the event as it happens and a crash cannot cost an
        earlier one. The staged fields are cleared whether or not the write
        succeeded — an event that failed to reach the disk must not leak its
        fields into the next one.

        Parameters
        ----------
        sample_start : int
            Stream position of the event → `core:sample_start`.
        label : str
            `core:label` — `"seeded"`, `"tracking"`, `"lost"`, `"gap"`,
            whatever the holder calls it. It comes before the span, and has no
            default, because an unlabelled transition is a position with
            nothing said about it: the label is the event.
        sample_count : int, default 0
            Span in samples → `core:sample_count`. 0 means an INSTANT and the
            key is omitted, which is the honest spelling: a transition happens
            at a sample, and a written `0` would claim a measured span of
            nothing.
        freq_hz : float, default 0.0
            Offset from the channel centre (Hz), positive above.
        bandwidth_hz : float, default 0.0
            Occupied width (Hz). <= 0.0 means "no band stated", and then
            neither the edges nor `doppler:freq_hz` appear: an event like a
            stream gap has no frequency, and a 0 Hz offset written for it would
            read as an on-centre emitter.

        Raises
        ------
        OSError
            If the C call returns a non-zero status. The exception message is
            ``append: the event could not be written (the log is closed, the
            write failed, or the event renders to 16 KiB or more)``, with the
            return code appended (gh-869).

        Examples
        --------
        >>> import json, os, tempfile
        >>> from doppler.telemetry import EventLog
        >>> d = tempfile.mkdtemp()
        >>> log = EventLog(os.path.join(d, "run.events"))
        >>> log.append(48000, "seeded")            # an instant
        >>> log.append(96000, "gap", sample_count=1024)   # a span
        >>> log.close()
        >>> rows = [json.loads(x) for x in
        ...         open(os.path.join(d, "run.events"))]
        >>> "core:sample_count" in rows[0], rows[1]["core:sample_count"]
        (False, 1024)

        """

    def finalize(
        self,
        meta_path: str,
        sample_type: Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"] = 'cf32',
        endian: Literal["le", "be"] = 'le',
        fs: float = 0.0,
        t0: float = 0.0,
    ) -> None:
        """Writes the `.sigmf-meta` sidecar for this log's events.

        Flushes the flat file and renders it through dp_event_log_write_meta(),
        with this log's own path and fc. The log stays open and usable
        afterwards: a long run can emit a sidecar per hour and keep going.

        Parameters
        ----------
        meta_path : str
            Sidecar to write, conventionally `<base>.sigmf-meta`.
        sample_type : Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"], default 'cf32'
            The dataset wire type, recorded as SigMF `core:datatype`.
            One of ``"cf32"``, ``"cf64"``, ``"ci32"``, ``"ci16"``, ``"ci8"``,
            ``"f32"``, ``"f64"``, ``"i32"``, ``"i16"``, ``"i8"``.
        endian : Literal["le", "be"], default 'le'
            One of ``"le"``, ``"be"``.
        fs : float, default 0.0
            Sample rate (Hz), or 0.0 to leave `core:sample_rate` unstated. The
            dataset and the telemetry file come from dp_event_log_set_dataset()
            / _set_telemetry().
        t0 : float, default 0.0
            Input.

        Raises
        ------
        OSError
            If the C call returns a non-zero status. The exception message is
            ``finalize: the event file could not be read, is not an event log
            (not a regular file, or a line of 16 KiB or more), or the sidecar
            could not be written``, with the return code appended (gh-869).

        Examples
        --------
        >>> import json, os, tempfile
        >>> from doppler.telemetry import EventLog
        >>> d = tempfile.mkdtemp()
        >>> log = EventLog(os.path.join(d, "run.events"), fc=2.4e9)
        >>> log.append(48000, "seeded", bandwidth_hz=4.0e6)
        >>> meta = os.path.join(d, "run.sigmf-meta")
        >>> log.finalize(meta, fs=1.0e7)
        >>> log.close()
        >>> json.load(open(meta))["captures"][0]["core:frequency"]
        2400000000

        """

    def set_dataset(self, name: str) -> None:
        """Names the sample file these events index.

        A property of the RUN, not of a sidecar, which is why it is set once
        here rather than passed to every dp_event_log_finalize() — a long run
        writes a sidecar an hour and the dataset does not change between them.

        Unset (the default) means there is nothing on disk to point at — a live
        NATS stream that nobody recorded — and the sidecar then says
        `core:metadata_only`, which is SigMF's own word for it rather than an
        absent key a reader has to interpret.

        Parameters
        ----------
        name : str
            Dataset basename, copied. NULL or empty restores "none".

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_dataset failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import json, os, tempfile
        >>> from doppler.telemetry import EventLog
        >>> d = tempfile.mkdtemp()
        >>> log = EventLog(os.path.join(d, "run.events"))
        >>> log.set_dataset("capture.sigmf-data")
        >>> log.append(0, "seeded")
        >>> meta = os.path.join(d, "run.sigmf-meta")
        >>> log.finalize(meta)
        >>> log.close()
        >>> json.load(open(meta))["global"]["core:dataset"]
        'capture.sigmf-data'

        """

    def set_telemetry(self, path: str) -> None:
        """Names the `dp_tlm` record file written for the same run.

        Carried with its record dtype under a `doppler:telemetry` global, so
        one sidecar indexes all three products of a run — the dataset, the
        events, the telemetry — each in the format that suits its rate:
        annotations for transitions at a handful a minute, a flat record file
        for a time series at thousands a second (§8.1).

        Parameters
        ----------
        path : str
            Telemetry record file, copied. NULL or empty restores "none".

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import json, os, tempfile
        >>> from doppler.telemetry import EventLog
        >>> d = tempfile.mkdtemp()
        >>> log = EventLog(os.path.join(d, "run.events"))
        >>> log.set_telemetry("run.tlm")
        >>> log.append(0, "seeded")
        >>> meta = os.path.join(d, "run.sigmf-meta")
        >>> log.finalize(meta)
        >>> log.close()
        >>> json.load(open(meta))["global"]["doppler:telemetry"]["path"]
        'run.tlm'

        """

    def close(self) -> None:
        """Closes the flat file, keeping the object readable.

        Idempotent — a second call is ::DP_OK and does nothing. Separate from
        the destructor because a close can FAIL (the last buffered bytes
        meeting a full disk) and a caller is entitled to hear about it; the
        destructor cannot return.

        Raises
        ------
        OSError
            If the C call returns a non-zero status. The exception message is
            ``close: an event failed to reach the disk during this run (the
            error is sticky — an earlier append reports here)``, with the
            return code appended (gh-869).
        """

    @property
    def count(self) -> int:
        """Events appended so far, counting only the ones that reached the
        disk.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.

        Raises
        ------
        OSError
            If the C destructor reports failure. Raised from an explicit call
            and from ``__exit__`` alike, so a failing teardown propagates out
            of a ``with`` block (gh-541).
        """

    def __enter__(self) -> "EventLog":
        """Enter a context manager, returning this object.

        Lets a EventLog be used in a `with` statement so its C resources are
        finalized deterministically on exit rather than at collection time.

        Returns
        -------
        EventLog
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, finalizing the EventLog.

        Equivalent to calling `close()`. The EventLog is **not** released here:
        it stays usable, which is what makes results gathered during the `with`
        body readable after it. The memory is freed when the object is
        collected.

        Returns ``None``, so an exception raised inside the `with` body
        propagates normally; this never suppresses one.

        If the body raised and closing fails too, the body's exception is the
        one that propagates; the failed close is added to it as a note on
        Python 3.11 and later (gh-3206).

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Given a note if closing fails.
        tb : object | None
            Traceback object, or None. Ignored.

        Raises
        ------
        OSError
            If ``close()`` reports failure. ``__exit__`` calls it and raises
            what it raises, so a failed finalize propagates out of the ``with``
            block (gh-805 §H).
        """

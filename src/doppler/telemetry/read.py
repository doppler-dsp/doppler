"""doppler.telemetry.read — a filed capture, by probe name, in one call."""

from __future__ import annotations

from typing import TYPE_CHECKING, Any

from .telemetry import MemoryCapture

if TYPE_CHECKING:
    import os


def read_capture(
    path: str | os.PathLike,
    index: bool = False,
    blocks: list[tuple[int, int | None]] | None = None,
    seconds: bool = False,
    fs: float = 0.0,
    at: str | None = None,
) -> dict[str, Any]:
    """Read a filed capture back: each probe's series by its name.

    The same as ``MemoryCapture.load(path).read_dict(...)``. Load it yourself
    to write it as a CSV or to look at the raw records.

    Parameters
    ----------
    path : str or os.PathLike
        The file `Capture` was given; its ``<path>-meta`` lies beside it.
    index : bool, optional
        When True each series is ``(n, values)``, ``n`` the input sample of
        each event, a whole number. Probes on different events then share
        one axis.
    blocks : list of (int, int or None), optional
        One ``(index, nanoseconds)`` a block, as the block was given to
        ``set_now()``: its first input sample, and when that sample was
        taken, or None if nobody knows. Then ``t`` is each event's timestamp,
        ``datetime64[ns]``; NaT where there is none.
    seconds : bool, optional
        When True each series is ``(t, values)``, ``t`` the event's sample
        over the sample rate. ``round(t * fs)`` is the sample again.
    fs : float, optional
        The sample rate in Hz; 0 (the default) is the one in the sidecar.
    at : str, optional
        A probe's name. Each series then has one value for each record of
        that probe, so a flag, which is written only when it changes, lies
        over its metric. A probe on ``last``, ``next`` or ``change``, as
        every state and flag is, has its latest value there; any other has
        its record on that sample, or NaN. `index` and `seconds` then give
        the one axis they all share.

    Returns
    -------
    dict
        ``{name: values}``, or ``{name: (n, values)}`` with `index`, or
        ``{name: (t, values)}`` with `blocks` or `seconds`. Every probe has a
        key, also one that recorded nothing.

    Raises
    ------
    ValueError
        `at` names no probe of the capture, or comes with `blocks`;
        `seconds` has no sample rate; or `blocks` does not rise.

    Examples
    --------
    A lock flag over its metric:

    >>> import os, tempfile
    >>> from doppler.telemetry import Capture, Telemetry, read_capture
    >>> tlm = Telemetry(1 << 12)
    >>> lock, locked = tlm.probe("rx.lock"), tlm.probe("rx.locked")
    >>> tlm.set_cadence("rx.locked", 1, "change")
    >>> path = os.path.join(tempfile.mkdtemp(), "lock.tlm")
    >>> with Capture(tlm, 64, path, None):
    ...     for k, metric in enumerate([0.25, 0.5, 1.0, 0.75]):
    ...         tlm.set_now(64 * k)
    ...         tlm.emit(lock, metric)
    ...         tlm.emit(locked, float(metric > 0.5))
    >>> rows = read_capture(path, at="rx.lock")
    >>> rows["rx.lock"].tolist()
    [0.25, 0.5, 1.0, 0.75]
    >>> rows["rx.locked"].tolist()
    [0.0, 0.0, 1.0, 1.0]

    Each probe with its own records:

    >>> from doppler.wfm import SampleClock
    >>> tlm = Telemetry(1 << 12)
    >>> pid = tlm.probe("agc.gain_db")
    >>> path = os.path.join(tempfile.mkdtemp(), "rx.tlm")
    >>> with Capture(tlm, 256, path, SampleClock(1e6)):
    ...     for n in (0, 256):
    ...         tlm.set_now(n)
    ...         tlm.emit(pid, n / 2)
    >>> read_capture(path)["agc.gain_db"].tolist()
    [0.0, 128.0]
    >>> n, _ = read_capture(path, index=True)["agc.gain_db"]
    >>> n.tolist()
    [0, 256]
    >>> t, _ = read_capture(path, seconds=True)["agc.gain_db"]
    >>> t.tolist()
    [0.0, 0.000256]

    With the time each block was stamped with:

    >>> rows = [(0, 1_000_000), (256, 1_256_003)]
    >>> t, _ = read_capture(path, blocks=rows)["agc.gain_db"]
    >>> t.astype("int64").tolist()
    [1000000, 1256003]
    """
    capture = MemoryCapture.load(path)
    return capture.read_dict(
        index=index, blocks=blocks, seconds=seconds, fs=fs, at=at
    )

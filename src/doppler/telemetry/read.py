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
        one time axis, ``n / fs``. Events that could not be placed on the
        input are left out; ``MemoryCapture.load(path).unplaced`` counts
        them.
    blocks : list of (int, int or None), optional
        One ``(index, nanoseconds)`` a block, as the block was given to
        ``set_now()``: its first input sample, and when that sample was
        taken, or None if nobody knows. Then ``t`` is each event's timestamp,
        ``datetime64[ns]``; NaT where there is none. Events that could not
        be placed are left out here, too.

    Returns
    -------
    dict
        ``{name: values}``, or ``{name: (n, values)}`` with `index`, or
        ``{name: (t, values)}`` with `blocks`. Every probe has a
        key, also one that recorded nothing.

    Examples
    --------
    >>> import os, tempfile
    >>> from doppler.telemetry import Capture, Telemetry, read_capture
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

    With the time each block was stamped with:

    >>> rows = [(0, 1_000_000), (256, 1_256_003)]
    >>> t, _ = read_capture(path, blocks=rows)["agc.gain_db"]
    >>> t.astype("int64").tolist()
    [1000000, 1256003]
    """
    capture = MemoryCapture.load(path)
    return capture.read_dict(index=index, blocks=blocks)

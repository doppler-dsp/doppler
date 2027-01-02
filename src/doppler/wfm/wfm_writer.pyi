# wfm/wfm_writer.pyi — type stubs for the wfm_writer C extension.
import os
from collections.abc import Sequence
from typing import Literal, final

import numpy as np
import numpy.typing as npt

@final
class Writer:
    """Open a capture for writing.

    Streams `complex64` blocks to disk in the chosen file type, wire sample
    type and byte order, quantising to full scale (±1.0) for the integer types.
    Finish with close(): a BLUE capture's `data_size` and extended header are
    only written there, so a capture that is never closed is incomplete.

    Parameters
    ----------
    path : str | os.PathLike
        where to write -- a `str` or any `os.PathLike` from Python. For
        `file_type="sigmf"` this MUST end in `.sigmf-data`: a SigMF capture is
        a `<base>.sigmf-data` + `<base>.sigmf-meta` pair found by name, and
        close() writes the sidecar beside it.
    fs : float
        sample rate (Hz), and REQUIRED -- there is no default. BLUE stores it
        as `xdelta = 1/fs`, SigMF and the raw/CSV `sidecar` as
        `core:sample_rate`. Pass 0.0 to say the rate is not known: that writes
        `xdelta = 0` and omits `core:sample_rate`, where a defaulted value
        would have written a rate nobody supplied into a file that outlives the
        process.
    file_type : Literal["raw", "csv", "blue", "sigmf"], default "raw"
        The container: `raw` is headerless interleaved I/Q, `csv` one `I,Q`
        line per sample, `blue` the self-describing X-Midas/REDHAWK type-1000
        file, `sigmf` a SigMF recording. BLUE and SigMF record `fs`/`fc`/`t0`
        in the capture itself; raw and CSV have nowhere to put them and keep
        them in the `sidecar` instead.
        One of ``"raw"``, ``"csv"``, ``"blue"``, ``"sigmf"``.
    sample_type : Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"], default "cf32"
        The wire type. The integer types quantise +/-1.0 to full scale and can
        clip: see track_clipping() and peak_dbfs.
        One of ``"cf32"``, ``"cf64"``, ``"ci32"``, ``"ci16"``, ``"ci8"``,
        ``"f32"``, ``"f64"``, ``"i32"``, ``"i16"``, ``"i8"``.
    endian : Literal["le", "be"], default "le"
        Byte order of the samples on disk; CSV is text and ignores it.
        One of ``"le"``, ``"be"``.
    fc : float, default 0.0
        centre frequency (Hz). BLUE records it as a `FREQ` keyword, SigMF as
        `captures[0]["core:frequency"]`, raw and CSV in the `sidecar`. 0.0
        writes nothing, in every one of them -- absent is how this library says
        "not stated", which is what `Reader.fc_source` reports back.
    total : int, default 0
        expected sample count, for the BLUE header; close() patches the real
        count, so 0 is fine when unknown.
    headroom : float, default 0.0
        dB of output backoff (gain = 10^(-H/20)) applied before quantisation. A
        single scale, so it does not change any power ratio -- only the
        absolute level. 0 is a bit-exact no-op.
    t0 : float, default 0.0
        capture start, seconds since the UNIX epoch. Optional where `fs` is
        required, because a capture with no wall-clock anchor is still readable
        and one with no rate is not. BLUE stores it as a J1950 timecode, SigMF
        as `captures[0]["core:datetime"]`, raw and CSV in the `sidecar`. 0.0
        means unset and stays unset -- it is never written as 1970. `Reader.t0`
        / `Reader.t0_source` read it back.
    sidecar : bool, default True
        write a `<path>.sigmf-meta` JSON beside a `"raw"` or `"csv"` capture,
        recording the `fs`, `fc` and `t0` those containers have nowhere to
        keep. On by default: the caller already supplied the values at
        construction, and dropping them on the floor left a file nobody -- its
        own author included -- could interpret. Only what was actually stated
        is written; nothing is invented. It is SigMF-SHAPED, not a SigMF
        capture: the spec pairs `.sigmf-data`, so the name is APPENDED rather
        than swapped (`cap.raw` -> `cap.raw.sigmf-meta`), which keeps it 1:1
        with its data file and unable to collide with a real capture's
        metadata. Ignored for `"blue"` (its header already carries all three)
        and for `"sigmf"`, where the sidecar is half the capture and cannot be
        turned off. Pass false when an extra file beside the capture would
        break a downstream glob.

    Raises
    ------
    OSError
        If construction fails. The exception message is ``cannot open the
        capture for writing: check the path, the directory, and permissions --
        and note that file_type="sigmf" requires a path ending in .sigmf-data,
        since a SigMF capture is a <base>.sigmf-data + <base>.sigmf-meta pair
        found by name``. When the C call set ``errno``, the exception carries
        it and the file's name, its text ends with the system's reason, and its
        class is the ``OSError`` subclass for that number (gh-3208).

    Examples
    --------
    >>> import pathlib, tempfile
    >>> import numpy as np
    >>> from doppler.wfm import Reader, Writer
    >>> tmp = tempfile.TemporaryDirectory()
    >>> p = pathlib.Path(tmp.name) / "capture.blue"
    >>> x = np.arange(1024, dtype=np.complex64) / 1024.0
    >>> with Writer(p, file_type="blue", sample_type="cf32",
    ...             fs=2.4e6, fc=1.2e9) as w:
    ...     w.write(x)                              # samples in
    ...     w.add_keyword("COMMENT", "A", "demo")   # tag the header
    1024
    >>> p.exists()
    True
    >>> with Reader(p) as r:                    # everything round-trips
    ...     back = r.read(len(x))
    ...     r.fs, r.fc, r.num_samples, r.keywords["COMMENT"]
    (2400000.0, 1200000000.0, 1024, 'demo')
    >>> bool(np.array_equal(back, x))
    True

    A raw capture has nowhere to put `fs`/`fc`, so they go beside it:

    >>> q = pathlib.Path(tmp.name) / "capture.raw"
    >>> with Writer(q, fs=2.4e6, fc=1.2e9) as w:
    ...     w.write(x)
    1024
    >>> (q.parent / "capture.raw.sigmf-meta").exists()
    True
    >>> tmp.cleanup()

    """

    def __init__(
        self,
        path: str | os.PathLike,
        fs: float,
        file_type: Literal["raw", "csv", "blue", "sigmf"] = "raw",
        sample_type: Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"] = "cf32",
        endian: Literal["le", "be"] = "le",
        fc: float = 0.0,
        total: int = 0,
        headroom: float = 0.0,
        t0: float = 0.0,
        sidecar: bool = True,
    ) -> None: ...
    def write(self, x: npt.NDArray[np.complex64]) -> int:
        """Convert and write a block of samples.

        Takes `complex64` at unit scale and emits it in the writer's wire type.
        Call as many times as you like; the capture is the concatenation.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Samples at unit full scale (±1.0 per axis), times the gain set by
            dp_wfm_writer_set_gain() / `headroom`.

        Returns
        -------
        int
            the number of samples the call took: x_len on success. Python
            raises `OSError` when a write failed (a full disk, a quota), with
            the system's reason, the file's name and how many samples the file
            holds; that can be less than the calls took, by what was still in a
            buffer. In C a failed write returns fewer, so the caller has to
            check it: `errno` says why, dp_wfm_writer_error() what there is of
            the capture. The failure is final: no later call takes a sample.

        Raises
        ------
        OSError
            If the C call takes fewer elements than `x` holds. The exception
            message is the reason the C call gives, or ``write failed: took N
            of M`` when it gives none. When the C call set ``errno``, the
            exception carries it and the file's name, its text ends with the
            system's reason, and its class is the ``OSError`` subclass for that
            number (gh-3208).

        Examples
        --------
        >>> import pathlib, tempfile
        >>> from doppler.wfm import Composer, Reader, Segment, Writer
        >>> tmp = tempfile.TemporaryDirectory()
        >>> p = pathlib.Path(tmp.name) / "capture.blue"
        >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
        >>> with Writer(p, file_type="blue", sample_type="ci16",
        ...             fs=2.4e6, fc=1.2e9) as w:
        ...     w.write(x)
        1024
        >>> r = Reader(p)
        >>> r.fs, r.fc, r.num_samples
        (2400000.0, 1200000000.0, 1024)
        >>> r.close()
        >>> tmp.cleanup()   # directory and contents removed

        """

    def flush(self) -> None:
        """Make every sample written so far durable and observable to a
        concurrent reader, without ending the capture. Leaves the file on a
        sample boundary, which is what lets a follower read it without meeting
        a partial sample. Raises OSError if this or any earlier write failed; a
        capture is not finished until close().

        Leaves the file on a sample boundary -- write() emits whole samples, so
        a flush BETWEEN write calls is what lets a follower read the capture
        without meeting a partial one. Raises `OSError` if this or any earlier
        write failed; a capture is not complete until close().

        Raises
        ------
        OSError
            If the C call returns a non-zero status. The exception message is
            ``flush failed``, with the return code appended (gh-869). When the
            C call set ``errno``, the exception carries it and the file's name,
            its text ends with the system's reason, and its class is the
            ``OSError`` subclass for that number (gh-3208).

        Examples
        --------
        >>> import pathlib, tempfile
        >>> import numpy as np
        >>> from doppler.wfm import Reader, Writer
        >>> tmp = tempfile.TemporaryDirectory()
        >>> p = pathlib.Path(tmp.name) / "live.blue"
        >>> w = Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6)
        >>> _ = w.write(np.zeros(16, dtype=np.complex64))
        >>> w.flush()                    # the samples are on disk now
        >>> Reader(p).read_follow(16).size
        16
        >>> w.close()
        >>> tmp.cleanup()

        """

    def annotate(self, scene: object) -> None:
        """Annotate the capture with a scene's sources: the SigMF sidecar
        close() writes gets one annotation per source per instance, from the
        same builder Composer.to_sigmf() and wfmgen use, with this writer's own
        sample_type, fs, fc and t0, so every field has one source. Pass the
        Composer whose samples this capture holds, and write its samples from
        the capture's first sample. The scene is kept alive and read at close,
        so a data source's annotation is final. A second call replaces the
        scene. Raises ValueError where the rows would be dropped: a BLUE writer
        (its header has no annotations) or a raw/CSV writer opened with
        sidecar=False.

        The rows come from the same builder `wfmgen` and `Composer.to_sigmf()`
        use (dp_wfm_sigmf_meta_json()), with this writer's own sample type,
        rate, centre frequency and start, so the sidecar has one source for
        every field: a frequency edge is `fc + freq +- bandwidth/2` with THIS
        writer's `fc`. The scene is read at close, not here, because a data
        source's annotation is final only once it has been rendered. Its sample
        offsets index the scene's own samples, so write the scene's samples
        from the capture's first sample. A second call replaces the scene
        (doppler#2564).

        Parameters
        ----------
        scene : object
            the composer whose samples this capture holds. It is read at close,
            so it must still be alive then: a C caller keeps it alive itself;
            the Python binding keeps a reference for you.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``annotate failed``, with the return code appended (gh-869).
        """

    def track_clipping(self, on: int = 1) -> None:
        """Enable the per-component clip *counter* (off by default; peak is
        always on). Only writes made after enabling are counted.

        Parameters
        ----------
        on : int, default 1
            Non-zero to count clipped components, 0 to stop.
        """

    def add_keyword(
        self,
        tag: str,
        type: str,
        value: str | int | float | Sequence[int] | Sequence[float],
    ) -> None:
        """Attach a BLUE extended-header keyword (BLUE captures only). `type`
        is a single character (B/I/L/X int, F/D float, A string, T deprecated
        int); `value` is a str for A, a single int/float, or a sequence of
        them. Keywords are buffered and written at close(). The read side is
        Reader.keywords.
        """

    @property
    def clip_fraction(self) -> float:
        """Fraction (0..1) of I/Q components that saturated. Always 0.0 unless
        `track_clipping()` was enabled: only components quantised while it is
        on count, in the clips and the denominator alike (one per sample for a
        real type, two for a complex one), so enabling it mid-stream measures
        what follows -- the counter is the one extra per-sample compare, so it
        is opt-in. `peak_dbfs` is always tracked and is enough to tell you
        clipping happened; this tells you how much.
        """

    @property
    def peak_dbfs(self) -> float:
        """Largest per-axis magnitude written so far, in dBFS (full scale = 0
        dBFS, so a value above 0 means an integer capture clipped). Always
        tracked. It is also the remedy: back off by `ceil(peak_dbfs)` dB of
        `headroom` and the capture fits. Float wire types never clip but still
        report a peak. `-inf` before anything is written.
        """

    @property
    def clipped(self) -> bool:
        """True if an integer capture saturated -- `peak_dbfs > 0` and the wire
        type is one of `ci32`/`ci16`/`ci8`. Always False for `cf32`/`cf64`,
        which cannot clip: a float sample above full scale is merely loud.
        """

    def close(self) -> None:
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
            of a ``with`` block (gh-541). When the C call set ``errno``, the
            exception carries it and the file's name, its text ends with the
            system's reason, and its class is the ``OSError`` subclass for that
            number (gh-3208).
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
            of a ``with`` block (gh-541). When the C call set ``errno``, the
            exception carries it and the file's name, its text ends with the
            system's reason, and its class is the ``OSError`` subclass for that
            number (gh-3208).
        """

    def __enter__(self) -> "Writer":
        """Enter a context manager, returning this object.

        Lets a Writer be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Writer
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Writer.

        Equivalent to calling `close()`. Returns ``None``, so an exception
        raised inside the `with` body propagates normally; this never
        suppresses one.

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
            If the C destructor reports failure. Raised from an explicit call
            and from ``__exit__`` alike, so a failing teardown propagates out
            of a ``with`` block (gh-541). When the C call set ``errno``, the
            exception carries it and the file's name, its text ends with the
            system's reason, and its class is the ``OSError`` subclass for that
            number (gh-3208).
        """

def write_blue_header(
    path: str | os.PathLike,
    fs: float,
    sample_type: Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"] = 'cf32',
    endian: Literal["le", "be"] = 'le',
    fc: float = 0.0,
    data_start: float = 0.0,
    total: int = 0,
    detached: int = 1,
    t0: float = 0.0,
) -> None:
    """Write a standalone BLUE type-1000 HCB header (the detached .hdr): 512
    bytes carrying the BLUE magic, byte order, data_size (total x
    bytes-per-sample), the type-1000 tag and xdelta = 1/fs. Pair it with a
    detached .det body of raw interleaved I/Q. Raises on a failed write.

    Opens path for writing (truncating it), writes the HCB through
    dp_wfm_blue_write_hcb(), and closes it. The Python `write_blue_header`
    function raises when this returns non-zero.

    Parameters
    ----------
    path : str | os.PathLike
        Destination file; created or truncated.
    fs : float
        Sample rate (Hz) -> `xdelta = 1/fs`; 0.0 writes `xdelta = 0` (rate
        unknown).
    sample_type : Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"], default 'cf32'
        One of ``"cf32"``, ``"cf64"``, ``"ci32"``, ``"ci16"``, ``"ci8"``,
        ``"f32"``, ``"f64"``, ``"i32"``, ``"i16"``, ``"i8"``.
    endian : Literal["le", "be"], default 'le'
        One of ``"le"``, ``"be"``.
    fc : float, default 0.0
        Center frequency (Hz); non-zero adds a `FREQ` keyword in the HCB
        keyword area.
    data_start : float, default 0.0
        `data_start` field: 512 attached, 0 detached.
    total : int, default 0
        Complex-sample count -> `data_size`.
    detached : int, default 1
        Non-zero sets the HCB `detached` flag.
    t0 : float, default 0.0
        Capture start in UNIX seconds, or ::DP_WFM_TIMECODE_UNSET (0.0) to
        leave the timecode unset.
    """

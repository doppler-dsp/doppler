# wfm/wfm_reader.pyi — type stubs for the wfm_reader C extension.
import os
from typing import Any, Iterator, Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

FOLLOW_END: tuple[str, ...]
"""Names of the follow_end values, indexed by value."""
FTYPE: tuple[str, ...]
"""Names of the ftype values, indexed by value."""
STYPE: tuple[str, ...]
"""Names of the stype values, indexed by value."""
SAMPLE_MODE: tuple[str, ...]
"""Names of the sample_mode values, indexed by value."""
ENDIAN: tuple[str, ...]
"""Names of the endian values, indexed by value."""
FS_SOURCE: tuple[str, ...]
"""Names of the fs_source values, indexed by value."""
T0_SOURCE: tuple[str, ...]
"""Names of the t0_source values, indexed by value."""
FC_SOURCE: tuple[str, ...]
"""Names of the fc_source values, indexed by value."""

@final
class Reader:
    """Open a capture, auto-detecting its file type from its content.

    This is the constructor the Python `Reader` calls: it opens exactly as
    ::dp_wfm_reader_create does, with dp_interrupt_poll() as the stop predicate
    (::dp_wfm_reader_set_stop_fn), so Ctrl-C ends a following read and every
    wait for a pipe. Without a predicate a follow read has no escape at all,
    because the wait defaults to "forever" on purpose. A C consumer that wants
    a different predicate, or none, keeps ::dp_wfm_reader_create. The link cost
    is nil: this object already links `dp_interrupt_guard_core`, and only a
    caller of this function pulls `dp_interrupted` out of an archive.

    Detection order, first match wins: the BLUE magic at byte 0; a first line
    that scans as `I,Q`; otherwise headerless raw. Two suffixes are decided by
    name instead, because neither has content that identifies it — `.det`, a
    detached payload described by its header sibling, and `.sigmf-data`, half
    of a pair whose other half carries the datatype.

    Nothing is refused for looking unfamiliar: an unrecognised file opens as
    raw at the caller's sample_type, because a truncated or partial recording
    is a real thing and a reader that rejects it is useless. What you get
    instead of a refusal is ::dp_wfm_reader_get_trailing_bytes.

    **A pipe.** `-` is standard input, and the path of a named pipe or
    `/dev/stdin` works as well (a file called `-` is `./-`). Raw, CSV and BLUE
    are told apart as in a file; the open waits for the first 512 bytes, or the
    end. ::dp_wfm_reader_read then waits for every sample it was asked for or
    the end, and ::dp_wfm_reader_read_follow gives what has arrived. A BLUE
    stream whose header gives no size is read to the end of the pipe. What
    needs to go back or to know the length is refused: seeking, a reset once
    samples have been read, and the sample count, which is known from a
    finished BLUE file's header or once the end has been read. Two files can't
    come through one pipe, so a detached BLUE header is refused, and no sidecar
    is looked for. BLUE keywords that stand behind the samples are not read,
    not at the end either. Opening from Python holds the interpreter: a sender
    that is a thread of the same program has to have written its first 512
    bytes before, or closed; to have been started is not enough. One reader is
    for one thread at a time.

    Parameters
    ----------
    path : str | os.PathLike
        file to read -- a `str` or any `os.PathLike` from Python. For a
        DETACHED BLUE capture this is normally the HEADER file -- `<base>.tmp`
        or `<base>.prm` per BLUE 3.1.1.4 (this library's own writer emits
        `<base>.hdr`) -- whose HCB `detached` field points at the collocated
        `<base>.det` payload; the extension does not decide, `detached` does.
        Passing the `<base>.det` directly also works (its header sibling is
        resolved). A SigMF `.sigmf-data` file resolves its `.sigmf-meta`
        sidecar the same way.
    sample_type : Literal["auto", "cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"], default "auto"
        The wire sample type, used only as a HINT for the headerless file types
        (raw, CSV); BLUE and SigMF carry their own and ignore it. A real type
        is the only way to say that a headerless file carries one component per
        sample rather than interleaved I/Q. `auto`, the default, names no type:
        a headerless capture takes its type, byte order and rate from the
        `<path>.sigmf-meta` sidecar the writer of this library leaves beside
        it, falling back to cf32/le when there is none. A named type still wins
        over the sidecar, so a stale one can be overridden. A wrong hint does
        not fail, and `trailing_bytes` is NOT the way to notice it.
        One of ``"auto"``, ``"cf32"``, ``"cf64"``, ``"ci32"``, ``"ci16"``,
        ``"ci8"``, ``"f32"``, ``"f64"``, ``"i32"``, ``"i16"``, ``"i8"``.

        - ``"cf32"`` — interleaved float32 I/Q.
        - ``"cf64"`` — interleaved float64 I/Q.
        - ``"ci32"`` — interleaved int32 I/Q.
        - ``"ci16"`` — interleaved int16 I/Q.
        - ``"ci8"`` — interleaved int8 I/Q.
        - ``"f32"`` — real float32.
        - ``"f64"`` — real float64.
        - ``"i32"`` — real int32.
        - ``"i16"`` — real int16.
        - ``"i8"`` — real int8.
    endian : Literal["le", "be"], default "le"
        Byte order, likewise a hint that only headerless raw uses.
        One of ``"le"``, ``"be"``.

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``cannot open capture: no such file, unrecognised
        file type, or an unsupported BLUE format mode (only S and C are
        supported)`` when it gives none.

    Examples
    --------
    >>> import pathlib, tempfile
    >>> from doppler.wfm import Composer, Reader, Segment, Writer
    >>> tmp = tempfile.TemporaryDirectory()
    >>> p = pathlib.Path(tmp.name) / "capture.blue"
    >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
    >>> w = Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6)
    >>> w.add_keyword("NAME", "A", "demo")   # tag the header
    >>> _ = w.write(x)
    >>> w.close()
    >>> r = Reader(p)                         # file type auto-detected
    >>> r.file_type, r.sample_type, r.fs
    ('blue', 'ci16', 2400000.0)
    >>> r.keywords["NAME"]                    # keyword round-trips
    'demo'
    >>> total = 0
    >>> while len(block := r.read(256)):      # read returns 0 at EOF
    ...     total += len(block)
    >>> total == r.num_samples == 1024
    True
    >>> r.close()
    >>> tmp.cleanup()

    """

    def __init__(
        self,
        path: str | os.PathLike,
        sample_type: Literal["auto", "cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"] = "auto",
        endian: Literal["le", "be"] = "le",
    ) -> None: ...
    def read(
        self,
        count: int = 1,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Read up to count samples, returning them as `complex64`.

        Samples come out at unit scale whatever the wire type was: a float type
        is reinterpreted, an integer type is divided by its full scale. Returns
        fewer than asked at the end of the capture, and 0 once it is exhausted,
        so a `while` over the result terminates. Never returns more than the
        file's declared payload — trailing bytes past `data_size` (an extended
        header, X-Midas slack) are not samples.

        From a pipe it waits until it has all n samples or the sender has
        closed. A stop ends that wait with 0: nothing is lost, the next read
        begins with what had come. `ending` then says why a read came back
        empty.

        A pipe that can't be read, and a line of CSV in it that is no sample,
        are not its end: the samples before them come first, and the next call
        refuses. A last line that the end cut off counts as
        ::dp_wfm_reader_get_trailing_bytes.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.complex64] | None
            destination, at least max_out samples.

        Returns
        -------
        NDArray[np.complex64]
            samples written to out, at most min(n, max_out); 0 at the end of
            the capture (or when n or max_out is 0). In C `SIZE_MAX` on a
            refusal.

        Raises
        ------
        ValueError
            If the C call refuses and reports ``DP_ERR_INVALID`` in
            ``*status``. The exception message is the reason the C call gives,
            or ``the pipe brought a line that is no sample`` when it gives
            none.
        OSError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is the reason the C call gives, or
            ``the pipe could not be read`` when it gives none.

        Examples
        --------
        >>> import pathlib, tempfile
        >>> from doppler.wfm import Composer, Reader, Segment, Writer
        >>> tmp = tempfile.TemporaryDirectory()
        >>> p = pathlib.Path(tmp.name) / "capture.blue"
        >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
        >>> with Writer(p, file_type="blue", sample_type="ci16",
        ...             fs=2.4e6, fc=1.2e9) as w:
        ...     _ = w.write(x)
        >>> r = Reader(p)
        >>> r.file_type, r.sample_type, r.endian
        ('blue', 'ci16', 'le')
        >>> r.fs, r.fc, r.fc_source
        (2400000.0, 1200000000.0, 'FREQ')
        >>> total = 0
        >>> while len(block := r.read(256)):
        ...     total += len(block)
        >>> total
        1024
        >>> r.close()
        >>> tmp.cleanup()   # directory and contents removed

        """

    def read_max_out(self, n: int, /) -> int:
        """::dp_wfm_reader_read_max_out, of the checked form.

        Parameters
        ----------
        n : int
            the requested sample count.

        Returns
        -------
        int
            the most samples one ::dp_wfm_reader_read_checked of n gives.
        """

    def reset(self) -> None:
        """Rewind to the first sample of the capture.

        `seek()` at index 0, and nothing else — one implementation of "put the
        read position at sample k" rather than two that can drift. It lands
        where the payload starts (512 bytes into an attached BLUE file, byte 0
        of a `.det` or a raw/SigMF payload), so the capture reads again from
        the top. The file's metadata and decoded keywords are unaffected: they
        came from the header and do not change.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``reset: the capture is a pipe, which can't go back to its first
            sample``, with the return code appended (gh-869).
        """

    def read_follow(
        self,
        count: int = 1,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Read whatever whole samples have arrived in a capture that is still
        being written, blocking until at least one does. Unlike `read()`, a
        short result does not mean end-of-file: the reader waits. By default it
        waits as long as it takes, which is the right answer for a stream with
        no end; `follow_timeout_ms` bounds the wait. An empty result means
        there is no more to wait for; read `ending` for why. Ctrl+C ends the
        wait at once with a KeyboardInterrupt, and `Interrupt.interrupt()` ends
        it with an empty result; both leave `ending` at `"interrupted"`.
        Neither loses a sample: what is in the file is returned first, and the
        next call goes on from there. Never consumes a partial sample, so a
        writer flushing mid-sample cannot desynchronise the stream.

        Blocks until whole samples arrive. A short result does not mean
        end-of-file the way ::dp_wfm_reader_read's does -- the reader waits.
        **Zero means there is no more to wait for**: the call does not come
        back for "not yet". ::dp_wfm_reader_get_ending says why: the writer
        closed, a stop was requested, or a bounded wait ran out.

        Polls the file once per interrupt slice. Data already on disk is
        returned before any stop is honored; in a pipe it stays there for the
        next call. Only whole samples are consumed, so a writer flushing
        mid-sample cannot desynchronize the stream. For a BLUE capture the end
        is the writer patching `data_size` at close; raw, CSV and SigMF carry
        no end marker, so only a stop or a bounded budget ends their wait.

        A CSV capture is followed as ::dp_wfm_reader_read reads it, line by
        line, and gives the same samples (#2658). Its unit is a complete line:
        one the writer has not finished with a newline is left unread until it
        is, and a complete line that does not parse stops the read there, as it
        stops ::dp_wfm_reader_read, so the follow then waits.

        A pipe does say when it ends: when the sender closes, this returns 0
        with ending ::DP_WFM_FOLLOW_EOF, whatever the file type.

        A pipe that can't be read, and a line of CSV in it that is no sample,
        are not its end: the samples before them come first, and the next call
        refuses. A last line that the end cut off counts as
        ::dp_wfm_reader_get_trailing_bytes.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.complex64] | None
            destination, at least max_out samples.

        Returns
        -------
        NDArray[np.complex64]
            samples written (at most min(n, max_out)), or 0 when the capture
            ended -- then ::dp_wfm_reader_get_ending says why. Also 0, with
            ending ::DP_WFM_FOLLOW_NONE, if n or max_out is 0. In C `SIZE_MAX`
            on a refusal.

        Raises
        ------
        ValueError
            If the C call refuses and reports ``DP_ERR_INVALID`` in
            ``*status``. The exception message is the reason the C call gives,
            or ``the pipe brought a line that is no sample`` when it gives
            none.
        OSError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is the reason the C call gives, or
            ``the pipe could not be read`` when it gives none.

        Examples
        --------
        >>> import pathlib, tempfile
        >>> import numpy as np
        >>> from doppler.wfm import Reader, Writer
        >>> tmp = tempfile.TemporaryDirectory()
        >>> p = pathlib.Path(tmp.name) / "capture.blue"
        >>> x = np.zeros(8, dtype=np.complex64)
        >>> with Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6) as w:
        ...     _ = w.write(x)
        >>> r = Reader(p)
        >>> total = 0
        >>> while len(block := r.read_follow(4)):   # 0 only when the capture ends
        ...     total += len(block)
        >>> total, r.ending
        (8, 'eof')
        >>> r.close()
        >>> tmp.cleanup()

        """

    def read_follow_max_out(self, n: int, /) -> int:
        """::dp_wfm_reader_read_follow_max_out, of the checked form.

        Parameters
        ----------
        n : int
            the requested sample count.

        Returns
        -------
        int
            n.
        """

    def seek(self, index: int) -> None:
        """Move the read position to sample index.

        Random access, in the timebase the data owns. The index is **absolute**
        — 0 is the first sample, there is no `whence` — and it is in SAMPLES,
        which is the only unit every container can answer: `fs` is 0.0 on a
        headerless capture, so a time would mean nothing there — see
        `seek_time()`, which refuses rather than pretend.

        Cost follows the container. Raw, BLUE and SigMF are strided, so this is
        one `fseek` to `data_start + index * bytes_per_sample`. **CSV is
        delimited rather than strided** and has no byte arithmetic at all, so
        it is a scan: forward from the current position when seeking forward,
        from the first sample when seeking back. A loop that seeks forward
        monotonically therefore walks the file once, not once per seek.

        Seeking to `num_samples` exactly is legal and lands at the end, where
        `read()` returns 0. Past it is refused, as is a negative index: that is
        a caller's arithmetic gone wrong, and a silent empty read would hide
        it. **A refused seek does not move the read position** — the bound is
        checked before anything moves, and the CSV scan puts the position back
        if it runs out.

        On a capture still being written, the bound is what is on disk right
        now, measured at the call. A BLUE capture whose writer has not closed
        yet still carries the placeholder `data_size` it opened with, so its
        declared length is not used until the writer patches it in;
        `read_follow()` is the read that works on such a capture, and seeking
        does not change that.

        A pipe only goes forward: every index but the current position is
        refused.

        Parameters
        ----------
        index : int
            sample to move to; 0 to `num_samples` inclusive.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``seek: index is negative, or past the end of the capture (0 <=
            index <= num_samples), or the capture is a pipe, which only goes
            forward``, with the return code appended (gh-869).

        Examples
        --------
        >>> import pathlib, tempfile
        >>> import numpy as np
        >>> from doppler.wfm import Composer, Reader, Segment, Writer
        >>> tmp = tempfile.TemporaryDirectory()
        >>> p = pathlib.Path(tmp.name) / "capture.blue"
        >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
        >>> w = Writer(p, file_type="blue", sample_type="cf32", fs=2.4e6)
        >>> _ = w.write(x)
        >>> w.close()
        >>> r = Reader(p)
        >>> r.seek(600)                  # straight there, no decode first
        >>> np.array_equal(r.read(424), x[600:])
        True
        >>> r.position                      # the read left us at the end
        1024
        >>> try:                            # past the end is a refusal...
        ...     r.seek(1025)
        ... except ValueError:
        ...     print("refused")
        refused
        >>> r.position                      # ...that did not move us
        1024
        >>> r.close()
        >>> tmp.cleanup()

        """

    def seek_time(self, seconds: float) -> None:
        """Move the read position to seconds into the capture.

        `seek()` over `index = round(seconds * fs)`, and the rounding is to
        nearest. The conversion is the whole method; the REFUSAL is the point
        of having it.

        A capture that declares no sample rate reports `fs == 0.0`, and that is
        raw and CSV always — neither container has anywhere to record one. A
        caller computing `round(t * r.fs)` for itself gets sample 0 for every
        time, silently. So this refuses when `fs_source` says nothing declared
        a rate, rather than convert through one — the same reason the
        provenance accessors exist at all.

        **Seconds are measured from the FIRST SAMPLE of the capture, never from
        the UNIX epoch.** A capture's absolute start is `t0`, and `t0_source`
        is `none` on every capture written without one — doppler's own writer
        included, unless it is given a `t0` — so an absolute face would be
        unusable by default. Converting is the caller's, and it is
        `r.seek_time(t_unix - r.t0)` once `t0_source` says there is a `t0` to
        subtract.

        Parameters
        ----------
        seconds : float
            offset from the first sample; 0 to `num_samples / fs` inclusive.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``seek_time: the capture declares no sample rate (fs_source is
            'none' -- raw and CSV always), or is a pipe, which only goes
            forward, or the time is negative, not finite, or past the end``,
            with the return code appended (gh-869).

        Examples
        --------
        >>> import pathlib, tempfile
        >>> import numpy as np
        >>> from doppler.wfm import Composer, Reader, Segment, Writer
        >>> tmp = tempfile.TemporaryDirectory()
        >>> p = pathlib.Path(tmp.name) / "capture.blue"
        >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
        >>> w = Writer(p, file_type="blue", sample_type="cf32", fs=1e6)
        >>> _ = w.write(x)
        >>> w.close()
        >>> r = Reader(p)
        >>> r.fs, r.fs_source            # the rate it converts through
        (1000000.0, 'xdelta')
        >>> r.seek_time(250e-6)             # 250 us at 1 MHz is sample 250
        >>> r.position
        250
        >>> np.array_equal(r.read(774), x[250:])
        True
        >>> r.close()
        >>> raw = pathlib.Path(tmp.name) / "capture.raw"
        >>> w = Writer(raw, 0.0, file_type="raw", sample_type="cf32",
        ...            sidecar=False)   # no sidecar: nothing records a rate
        >>> _ = w.write(x)
        >>> w.close()
        >>> h = Reader(raw, sample_type="cf32")
        >>> h.fs, h.fs_source            # headerless: no rate declared
        (0.0, 'none')
        >>> try:                            # so a time cannot mean anything
        ...     h.seek_time(250e-6)
        ... except ValueError:
        ...     print("refused")
        refused
        >>> h.seek(250)                  # ...the sample index still does
        >>> h.position
        250
        >>> h.close()
        >>> tmp.cleanup()

        """

    @property
    def position(self) -> int:
        """How far into the capture the reader is, in samples from the first
        one: 0 at open and after `reset()`, `num_samples` once the capture is
        exhausted, and whatever `seek()` was last given. Every read advances it
        -- `read()` and `read_follow()` alike -- so it is also how a following
        reader reports where the stream it is draining has got to.
        """

    @property
    def follow_timeout_ms(self) -> int:
        """How long `read_follow()` waits for samples to arrive, in
        milliseconds; **0 (the default) waits forever**, which is the right
        answer for a stream with no end -- any finite budget fires during an
        ordinary quiet patch and reports an ending that has not happened. Set
        it only if the caller has its own reason to give up. A bounded wait
        that expires leaves `ending` at `"timeout"`.
        """
    @follow_timeout_ms.setter
    def follow_timeout_ms(self, value: int) -> None: ...
    @property
    def ending(self) -> Literal["none", "eof", "timeout", "interrupted", "error", "malformed"]:
        """Why the last `read_follow()`, or the last `read()` from a pipe, came
        back empty: `"none"` while the capture is still live, `"eof"` once the
        writer closed and said so, or the pipe ended, `"timeout"` when
        `follow_timeout_ms` ran out, `"interrupted"` after a stop, whether
        Ctrl+C or `Interrupt.interrupt()`. After a call that raised it is
        `"error"` where a pipe could not be read, and `"malformed"` where it
        brought a line of CSV that is no sample. The values are doppler's own
        return codes (`DP_OK`, `DP_ERR_EOF`, `DP_ERR_TIMEOUT`,
        `DP_ERR_INTERRUPTED`, `DP_ERR_RECV`, `DP_ERR_INVALID`), so a C caller
        reads the same vocabulary every other transport uses.
        """

    @property
    def file_type(self) -> Literal["raw", "csv", "blue", "sigmf"]:
        """Which file type the capture turned out to be -- `"raw"`, `"csv"`,
        `"blue"` or `"sigmf"`. Detected from the file's CONTENT, not its name,
        so a CSV called `capture.dat` reports `"csv"` and a BLUE file called
        `capture.csv` reports `"blue"`. `"raw"` is also the fallback for a file
        nothing else recognised, so it means "headerless interleaved I/Q at the
        sample_type you passed" rather than a positive identification.
        """

    @property
    def sample_type(self) -> Literal["cf32", "cf64", "ci32", "ci16", "ci8", "f32", "f64", "i32", "i16", "i8"]:
        """The wire sample type the samples are being decoded FROM -- one of
        the complex `"cf32"`, `"cf64"`, `"ci32"`, `"ci16"`, `"ci8"`, or for a
        scalar (real) capture `"f32"`, `"f64"`, `"i32"`, `"i16"`, `"i8"`, so it
        always agrees with `mode`. For BLUE and SigMF this was read from the
        file's metadata and is authoritative; for raw and CSV it is simply the
        hint passed to the constructor, echoed back. `read()` returns
        `complex64` at unit scale regardless.
        """

    @property
    def mode(self) -> Literal["complex", "scalar"]:
        """Components per wire sample: `"complex"` for interleaved I/Q,
        `"scalar"` for a real capture. Only BLUE carries this (its `format`
        field's mode designator, `C` or `S`); every other file type is complex.
        A scalar capture still reads back as `complex64` -- the imaginary part
        is exactly 0, so a real signal lands on the real axis.
        """

    @property
    def endian(self) -> Literal["le", "be"]:
        """Byte order of the samples on the wire, `"le"` or `"be"`. Read from
        the metadata for BLUE (the HCB's `head_rep`) and SigMF (the `_be`/`_le`
        datatype suffix); for raw it is the constructor hint echoed back. CSV
        is text and ignores it.
        """

    @property
    def fs(self) -> float:
        """Sample rate in Hz, or 0.0 when the file type does not carry one.
        BLUE derives it from the header's `xdelta` (fs = 1/xdelta); SigMF reads
        `core:sample_rate`. Raw and CSV have nowhere to record a rate, so they
        always report 0.0 -- whatever rate the capture was taken at has to
        travel with it by other means.
        """

    @property
    def fc(self) -> float:
        """Centre frequency in Hz, or 0.0 when nothing in the capture declares
        one. **0.0 is ambiguous on its own** -- a genuine baseband capture and
        a capture whose frequency could not be found report the same number --
        so read `fc_source` alongside it: `"none"` there is what distinguishes
        them. SigMF takes it from `captures[0]["core:frequency"]`; BLUE from a
        `FREQ` keyword (see `fc_source` for the tags tried), in either the
        ASCII HCB keyword area or the typed extended header. Raw and CSV carry
        no metadata at all.
        """

    @property
    def fs_source(self) -> Literal["none", "xdelta", "core:sample_rate"]:
        """Which metadata `fs` was read from -- `"xdelta"` for BLUE (the
        type-1000 adjunct, as 1/xdelta), `"core:sample_rate"` for SigMF, or
        `"none"` when nothing carried a rate. Raw and CSV always report
        `"none"`: they have nowhere to record one, so whatever rate the capture
        was taken at has to travel with it by other means.
        """

    @property
    def t0(self) -> float:
        """Capture start time in seconds since the UNIX epoch, or 0.0 when the
        capture does not declare one. **0.0 does not mean 1970** -- read
        `t0_source` alongside it, exactly as with `fc`/`fc_source`. This is the
        `t0` of `t = t0 + n/fs`: hand it to a `SampleClock` via `track()` and a
        replayed capture's timeline lands where the samples were taken, not
        where they are being replayed. BLUE carries it as a J1950 `timecode` in
        the header, converted here to the UNIX epoch; SigMF carries it as an
        ISO 8601 `core:datetime` string in `captures[0]`.
        """

    @property
    def t0_source(self) -> Literal["none", "timecode", "sigmf"]:
        """Where `t0` was read from -- `"timecode"` for a BLUE header that
        declares one, `"sigmf"` for a sidecar's `captures[0]."core:datetime"`,
        or `"none"`. **`"none"` is the common answer and the one that
        matters**: a zero BLUE timecode means the field was never set, not
        1950-01-01, and doppler's own writer leaves it zero -- so a caller that
        skips this check dates every doppler-written capture to 1950. A SigMF
        stamp that is malformed, or that carries no timezone, also reads as
        `"none"`: taking a zone-less local time for UTC is wrong by hours and
        looks authoritative, where reporting nothing does not.
        """

    @property
    def num_samples(self) -> int:
        """Total samples in the capture, or 0 when the file type cannot say.
        BLUE takes it from the header's `data_size`; raw and SigMF divide the
        file length by the sample stride. A CSV has to be counted, so the first
        read of this property scans the file once (the scan is exact -- it
        parses rows the same way `read` does -- and leaves the read position
        alone); every later read is free. A pipe says it only in a finished
        BLUE file's header or once its end has been read; before that,
        ValueError.

        Raises
        ------
        ValueError
            On read, if ``dp_wfm_reader_get_num_samples`` returns non-zero
            instead of writing a value. The exception message is ``num_samples:
            the capture is a pipe, and its length is known only once its end
            has been read``, with the return code appended.
        """

    @property
    def fc_source(self) -> Literal["none", "FREQ", "RF_FREQ", "CENTER_FREQ", "F_C", "core:frequency"]:
        """Which piece of metadata `fc` was read from -- the keyword's own tag
        (`"FREQ"`, `"RF_FREQ"`, `"CENTER_FREQ"`, `"F_C"`), `"core:frequency"`
        for SigMF, or `"none"` when nothing carried it. Check this before
        trusting `fc == 0.0`: `"none"` means not found, anything else means the
        capture really does say 0 Hz. BLUE type-1000 has no header field for
        centre frequency, so an RF capture conveys it as a keyword; `FREQ` in
        the HCB keyword area is the X-Midas convention and is tried first.
        """

    @property
    def trailing_bytes(self) -> int:
        """Payload bytes left over after the last whole sample; 0 for a capture
        whose declared sample type and mode match its content, and always 0 for
        CSV. Non-zero means either the `sample_type`/`endian` hint is wrong for
        a headerless file type or the capture is truncated -- the reader cannot
        tell which, and stops at the last complete sample either way. This is
        the only signal available for a raw file: a wrong hint does not fail,
        it returns plausible garbage at the wrong stride. For a pipe it is
        known once the end has been read.
        """

    @property
    def annotations(self) -> list[dict[str, Any]]:
        """The capture's SigMF annotations: the sidecar's `annotations` array,
        one dict per row with the SigMF keys as the file has them
        (`core:sample_start`, `core:sample_count`, `core:freq_lower_edge`,
        `core:label`, ...). Keys and strings are the file's. Numbers are
        re-printed by cJSON at 15 significant digits whenever that is within
        one ulp, so in a sidecar written elsewhere an integer past 2**53 comes
        back rounded, and a float with more than 15 significant digits can move
        by one ulp (and read back as an int if that lands on a whole number). A
        capture this library wrote reads back exactly, since its writer prints
        through the same cJSON: one written from a scene with Writer.annotate()
        gives the rows Composer.to_sigmf() gives for it. An empty list when
        there are none: a BLUE capture, a sidecar without the key, or a raw/CSV
        capture with no sidecar. A raw or CSV capture reads them from the
        sidecar this library's writer leaves beside it.
        """

    @property
    def keywords(self) -> dict[str, str | int | float | list[int] | list[float]]:
        """The BLUE extended header as a {tag: value} dict, in file order;
        empty when the capture carries no extended header. Values follow the
        keyword type: a str for A, an int/float for a single-element numeric
        keyword, a list for a multi-element one. For a detached capture these
        come from the HEADER file. From a pipe they are only those ahead of the
        samples; what stands behind them, where `Writer` puts its own, is not
        read, not at the end either.
        """

    @property
    def header(self) -> dict[str, str | int | float | list[int] | list[float]]:
        """The BLUE header control block as a {field: value} dict, under the
        names the format itself uses -- `version`, `head_rep`, `data_rep`,
        `detached`, `protected`, `pipe`, `ext_start`, `ext_size`, `data_start`,
        `data_size`, `type`, `format`, `flagmask`, `timecode`, `inlet`,
        `outlets`, `outmask`, `pipeloc`, `pipesize`, `in_byte`, `out_byte`,
        `outbytes`, `keylength`, and the type-1000 adjunct `xstart`, `xdelta`,
        `xunits`. Empty for a non-BLUE file type. Nothing is renamed or
        omitted, so what you see is what the file holds; the decoded keywords
        are in `keywords`.
        """

    def stream(
        self,
        block: int = 65536,
        follow: bool = False,
    ) -> Iterator[NDArray[np.complex64]]:
        """Read the capture in chunks, one after another, for a file of any
        length.

        It goes on where the last read stopped, and shares that position with
        `read()`; `reset()` goes back to the start. Every chunk has `block`
        samples, except the last, which holds what is left. Leaving the loop early
        needs nothing, and the next `stream()` goes on from there.

        Parameters
        ----------
        block : int
            Samples in a chunk, 65,536 by default. Below 1 is refused.
        follow : bool
            For a file that is still being written: wait for more at its end. A
            chunk is then what has arrived, at most `block` samples. The loop ends
            when the writer closes a BLUE file, or as `follow_timeout_ms` says;
            `ending` tells which.

        Yields
        ------
        NDArray[np.complex64]
            The next chunk, yours to keep.

        Examples
        --------
        >>> import os, tempfile
        >>> import numpy as np
        >>> from doppler.wfm import Reader, Writer
        >>> path = os.path.join(tempfile.mkdtemp(), "x.cf32")
        >>> with Writer(path, 1e6) as w:
        ...     _ = w.write(np.zeros(100_000, np.complex64))
        >>> with Reader(path) as r:
        ...     [len(x) for x in r.stream()]
        [65536, 34464]

        """

    def __iter__(self) -> Iterator[NDArray[np.complex64]]:
        """Iterate output blocks using the default block size."""

    def close(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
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

    def __enter__(self) -> "Reader":
        """Enter a context manager, returning this object.

        Lets a Reader be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Reader
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Reader.

        Equivalent to calling `close()`. Returns ``None``, so an exception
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

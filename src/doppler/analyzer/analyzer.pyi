# analyzer/analyzer.pyi — type stubs for the analyzer C extension.
from typing import final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class Specan:
    """Create a natural-parameter spectrum analyzer.

    Derives the DSP from the instrument parameters (docs/design/specan.md):

    - `fs_out = 1.28·span`, so ±span/2 lands exactly on bin ±nfft/2.56. A span
      the input cannot supply is clamped to `fs/1.28`.
    - The window `n` is the smallest power of two (at least 16) whose narrowest
      RBW, `2·fs_out/n` (a Kaiser ENBW of 2 bins, beta ~12, sidelobes ~-90 dB),
      does not exceed `rbw`. The transform is `nfft = max(n, 512)`: zero-padded
      only when the window is shorter than the 512 points the display needs
      (401 bins).
    - Kaiser `beta` widens the ENBW, from 2 up to 4 bins, to meet `rbw`. The
      widest RBW is 4 bins of the shortest window, `fs_out/4`; wider is
      clamped. Auto (`rbw` 0) is `span/100`.

    dp_specan_state_t::rbw and dp_specan_state_t::span hold what was realised,
    which a clamp can make differ from the request.

    Parameters
    ----------
    fs : float
        Input sample rate (Hz). Must be > 0.
    span : float
        Display span (Hz). 0 = auto, the whole input band (fs/1.28); negative
        is refused.
    rbw : float
        Resolution bandwidth (Hz). 0 = auto (span/100); negative is refused.
    src_center : float, default 0.0
        Source center frequency (Hz); the input band is centred here, so the
        analyzer mixes (center − src_center) to DC.
    center : float, default 0.0
        Desired display center frequency (Hz).
    offset_db : float, default 0.0
        Additive dB offset on the display spectrum, applied on top of dBFS
        (e.g. a dBm calibration the application computes from a reference
        level).
    full_scale : float, default 1.0
        Amplitude that reads 0 dBFS (> 0). Ignored if bits > 0.
    bits : int, default 0
        ADC depth: bits>0 sets the 0-dBFS reference to 2^(bits-1) in the shared
        PSD core (the single source of truth for the dBFS reference).
    navg : int, default 1
        Segments averaged per emitted frame (>= 1).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Specan: fs must be
        above 0 and finite, span and rbw at least 0 (0 lets the analyzer
        choose), navg at least 1, bits at most 64, and full_scale above 0
        unless bits sets it. A finer rbw takes more memory``.

    Notes
    -----
    Argument order keeps the required parameters (fs, span, rbw) first,
    matching the generated constructor's hoisting of jm `required` init params.

    Examples
    --------
    >>> from doppler.analyzer import Specan
    >>> sa = Specan(fs=2.048e6, span=200e3, rbw=500.0)
    >>> sa.fs_out
    256000.0
    >>> sa.nfft, sa.display_size
    (1024, 801)
    >>> round(sa.rbw)
    500

    """

    def __init__(
        self,
        fs: float,
        span: float,
        rbw: float,
        src_center: float = 0.0,
        center: float = 0.0,
        offset_db: float = 0.0,
        full_scale: float = 1.0,
        bits: int = 0,
        navg: int = 1,
    ) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Mix, decimate, average; return one DC-centred dB display frame, or
        None.

        Feeds x through the Ddc, buffers the decimated output, and once
        `n·navg` decimated samples are available windows + FFTs + averages them
        into a fresh frame, crops the central ±span/2 band and writes it in
        dBFS (+ offset_db). When more than one frame's worth is pending, only
        the newest complete window is averaged and older samples are dropped,
        so a display that cannot keep up shows the latest frame. Returns 0
        (writing nothing) until a frame is ready — the binding maps that to
        Python ``None``.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            cf32 input block (C-only; the binding passes it).
        out : npt.NDArray[np.float32] | None
            Display-spectrum buffer, dB (C-only).

        Returns
        -------
        NDArray[np.float32] | None
            Display bins written (min(disp_n, max_out)), or 0 if no frame is
            ready yet. None when the C call writes no output.

        Examples
        --------
        >>> from doppler.analyzer import Specan
        >>> import numpy as np
        >>> sa = Specan(fs=2.048e6, span=200e3, rbw=500.0, navg=1)
        >>> sa.execute(np.zeros(64, dtype=np.complex64)) is None  # too few
        True
        >>> frame = sa.execute(np.zeros(65536, dtype=np.complex64))
        >>> frame.shape, frame.dtype
        ((801,), dtype('float32'))

        """

    def execute_max_out(self) -> int:
        """Output capacity dp_specan_execute() needs: the display length.

        Returns
        -------
        int
            dp_specan_state_t::disp_n, fixed at create().
        """

    def retune(self, center: float) -> None:
        """Move the display center frequency (seamless LO retune; no rebuild).

        Updates the Ddc LO phase increment (seamless across blocks — no
        resampler or window reset) and drops pending samples so the next frame
        reflects only the new tuning. Changing the span or RBW requires a
        destroy + create (the decimation rate and window length change).

        Parameters
        ----------
        center : float
            New display center frequency (Hz).
        """

    def reset(self) -> None:
        """Drop pending samples and the running average; zero LO/filter
        history.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Specan has already been destroyed.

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

        Raises ``RuntimeError`` if the Specan has already been destroyed.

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
        ``RuntimeError`` if the Specan has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def fs_out(self) -> float:
        """Decimated rate, Hz (= span·1.28, ≤ fs_in)."""

    @property
    def span(self) -> float:
        """Display span, Hz (clamped to fs/1.28)."""

    @property
    def rbw(self) -> float:
        """Realised resolution bandwidth, Hz."""

    @property
    def center(self) -> float:
        """Display center frequency, Hz."""

    @property
    def beta(self) -> float:
        """Kaiser beta realising rbw (>= ~12)."""

    @property
    def n(self) -> int:
        """Window length, a power of two >= 16."""

    @property
    def nfft(self) -> int:
        """Transform length, max(n, 512)."""

    @property
    def navg(self) -> int:
        """Segments averaged per emitted frame."""

    @property
    def display_size(self) -> int:
        """Display size."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Specan":
        """Enter a context manager, returning this object.

        Lets a Specan be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Specan
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Specan.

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

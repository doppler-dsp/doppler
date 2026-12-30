# spectral/spectral.pyi — type stubs for the spectral C extension.
from typing import Any, Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

PSD_WINDOW: dict[int, str]
"""Names of the psd_window values, keyed by code (DP_PSD_WINDOW_HANN ..
DP_PSD_WINDOW_RECT).
"""
SPECTROGRAM_MODE: dict[int, str]
"""Names of the spectrogram_mode values, keyed by code (DP_SPECTROGRAM_POWER ..
DP_SPECTROGRAM_DB).
"""

@final
class FFT:
    """Allocate a reusable 1-D FFT engine for a fixed length and sign. Two
    pocketfft plans are created at construction time — one for CF64 and one for
    CF32 — so execute calls carry no plan-setup overhead. The same instance may
    be called repeatedly for independent input vectors of the same length.

    nthreads workers split dp_fft_execute_many_cf32() / _cf64()'s batch between
    them, whole sequences each; one transform always runs on one thread, so
    nthreads changes nothing for a single execute. The split is by sequence and
    every sequence takes the path (SIMD lanes or one at a time) it takes with
    one worker, so the output is byte-identical for every nthreads. The helpers
    are created here, once, and park between calls.

    nthreads is a switch, not a hint: above 1, every batch of 8 sequences or
    more is split, up to one worker per 4 sequences, whatever its size. Fewer
    than 8 run on the caller. Waking a worker costs the same for little work as
    for much, so a small batch can be slower split; docs/guide/threads.md has
    the measured sizes.

    Threads: the execute calls release the Python GIL, so independent instances
    run in parallel from Python threads. Each instance brings its own nthreads
    workers, so N instances called at once run up to N * nthreads threads. One
    instance is NOT safe to share between threads: two concurrent calls on it
    race on its plans, scratch and workers. Use one instance per thread
    (just-makeit#3073 tracks refusing a concurrent call instead).

    Parameters
    ----------
    n : int, default 1024
        Transform length in samples (power of two recommended).
    sign : int, default -1
        -1 for the forward DFT, +1 for the inverse DFT.
    nthreads : int, default 1
        Workers for a batched call, the caller included: 1 (the default) is
        serial, <= 0 every usable processor. A worker whose plans cannot be
        built is dropped, never a failed create; threads says how many there
        are.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``FFT: n must be at
        least 1 and small enough to fit in memory``.

    Examples
    --------
    >>> from doppler.spectral import FFT
    >>> import numpy as np
    >>> fft = FFT(n=4, sign=-1, nthreads=1)
    >>> fft.n, fft.sign, fft.threads
    (4, -1, 1)
    >>> x = np.array([1, 0, 0, 0], dtype=np.complex64)
    >>> fft.execute_cf32(x).tolist()
    [(1+0j), (1+0j), (1+0j), (1+0j)]

    """

    def __init__(
        self,
        n: int = 1024,
        sign: int = -1,
        nthreads: int = 1,
    ) -> None: ...
    def reset(self) -> None:
        """No-op reset: an FFT keeps no running state between calls.
        """

    def execute_cf64(
        self,
        x: npt.NDArray[np.complex128],
        out: npt.NDArray[np.complex128] | None = None,
    ) -> NDArray[np.complex128]:
        """Compute an out-of-place 1-D DFT on a double-precision complex input.
        The output is written to a fresh caller-supplied buffer; in and out
        must not alias. The transform is unnormalised: the inverse DFT
        (sign=+1) does NOT divide by n. Both buffers must be exactly state->n
        elements long.

        Parameters
        ----------
        x : npt.NDArray[np.complex128]
            Input buffer of length state->n (CF64, row-major).
        out : npt.NDArray[np.complex128] | None
            Output buffer of length >= state->n (CF64, caller-allocated).

        Returns
        -------
        NDArray[np.complex128]
            min(state->n, max_out) bins. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not the plan
            length (FFT.n); execute takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT
        >>> import numpy as np
        >>> fft = FFT(n=4, sign=-1)
        >>> x = np.array([1, 0, 0, 0], dtype=np.complex128)
        >>> fft.execute_cf64(x).tolist()
        [(1+0j), (1+0j), (1+0j), (1+0j)]

        """

    def execute_cf64_max_out(self) -> int:
        """Output capacity for dp_fft_execute_cf64().

        Returns
        -------
        int
            state->n, the number of bins one call writes.
        """

    def execute_cf32(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Compute an out-of-place 1-D DFT on a single-precision complex input.
        Identical to dp_fft_execute_cf64() but operates on float _Complex
        (CF32) buffers, halving memory bandwidth relative to the
        double-precision variant. Output is unnormalised; in and out must not
        alias.

        It runs natively in single precision (PFFFT) when state->n is a
        multiple of 16 with no prime factor above 5; any other length is
        promoted to double, transformed by pocketfft and narrowed back. The
        path is chosen by the method, not the input's dtype: in Python
        `execute_cf32` refuses a complex128 array with TypeError rather than
        narrowing it, while `execute_cf64` accepts complex64 and widens it.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input buffer of length state->n (CF32, row-major).
        out : npt.NDArray[np.complex64] | None
            Output buffer of length >= state->n (CF32, caller-allocated).

        Returns
        -------
        NDArray[np.complex64]
            min(state->n, max_out) bins. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not the plan
            length (FFT.n); execute takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT
        >>> import numpy as np
        >>> fft = FFT(n=4, sign=-1)
        >>> x = np.ones(4, dtype=np.complex64)
        >>> fft.execute_cf32(x).tolist()
        [(4+0j), 0j, 0j, 0j]

        """

    def execute_cf32_max_out(self) -> int:
        """Output capacity for dp_fft_execute_cf32().

        Returns
        -------
        int
            state->n, the number of bins one call writes.
        """

    def execute_inplace_cf64(
        self,
        x: npt.NDArray[np.complex128],
        out: npt.NDArray[np.complex128] | None = None,
    ) -> NDArray[np.complex128]:
        """Copy in into out, then transform out in-place (CF64). The copy step
        lets callers preserve their input while keeping the output buffer hot
        in cache. Semantically identical to dp_fft_execute_cf64() for separate
        in / out pointers; use this variant when the caller already owns out
        and wants the result there without a second allocation.

        Parameters
        ----------
        x : npt.NDArray[np.complex128]
            Source buffer, state->n CF64 samples; not modified.
        out : npt.NDArray[np.complex128] | None
            Destination buffer, length >= state->n; must not alias in.

        Returns
        -------
        NDArray[np.complex128]
            min(state->n, max_out) bins. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not the plan
            length (FFT.n); execute takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT
        >>> import numpy as np
        >>> fft = FFT(n=4, sign=-1)
        >>> x = np.array([1, 0, 0, 0], dtype=np.complex128)
        >>> fft.execute_inplace_cf64(x).tolist()
        [(1+0j), (1+0j), (1+0j), (1+0j)]

        """

    def execute_inplace_cf64_max_out(self) -> int:
        """Output capacity for dp_fft_execute_inplace_cf64().

        Returns
        -------
        int
            state->n, the number of bins one call writes.
        """

    def execute_inplace_cf32(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Copy in into out, then transform out in-place (CF32).
        Single-precision variant of dp_fft_execute_inplace_cf64(). Copies
        state->n CF32 samples from in to out, then transforms out with the CF32
        pocketfft plan. in is left unmodified.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Source buffer, state->n CF32 samples; not modified.
        out : npt.NDArray[np.complex64] | None
            Destination buffer, length >= state->n; must not alias in.

        Returns
        -------
        NDArray[np.complex64]
            min(state->n, max_out) bins. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not the plan
            length (FFT.n); execute takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT
        >>> import numpy as np
        >>> fft = FFT(n=4, sign=-1)
        >>> x = np.array([1, 0, 0, 0], dtype=np.complex64)
        >>> fft.execute_inplace_cf32(x).tolist()
        [(1+0j), (1+0j), (1+0j), (1+0j)]

        """

    def execute_inplace_cf32_max_out(self) -> int:
        """Output capacity for dp_fft_execute_inplace_cf32().

        Returns
        -------
        int
            state->n, the number of bins one call writes.
        """

    def execute_ci16(self, iq: NDArray[np.int16], /) -> NDArray[np.complex64]:
        """Out-of-place 1-D FFT directly on interleaved int16 I/Q (CF32 out).
        The int16->float convert (v/32768, full-scale +/-1.0) is fused into the
        transform, so it is faster than i16_to_f32 then execute_cf32.

        Raises
        ------
        ValueError
            If ``iq`` does not hold exactly ``2 * FFT.n`` values, two to a
            complex sample; an odd count is not whole I/Q pairs and is
            refused too (#1933). The message names the length it got,
            ``execute_ci16 takes exactly one frame: 2 * FFT.n = <2n>
            interleaved I/Q values, got <len>``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import FFT
        >>> obj = FFT(1024, -1, 1)
        >>> y = obj.execute_ci16(np.zeros(2048, dtype=np.int16))
        >>> y.dtype
        dtype('complex64')

        """

    def execute_ci8(self, iq: NDArray[np.int8], /) -> NDArray[np.complex64]:
        """Out-of-place 1-D FFT directly on interleaved int8 I/Q (CF32 out). As
        execute_ci16 but int8 input (v/128, full-scale +/-1.0).

        Raises
        ------
        ValueError
            If ``iq`` does not hold exactly ``2 * FFT.n`` values, two to a
            complex sample; an odd count is not whole I/Q pairs and is
            refused too (#1933). The message names the length it got,
            ``execute_ci8 takes exactly one frame: 2 * FFT.n = <2n>
            interleaved I/Q values, got <len>``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import FFT
        >>> obj = FFT(1024, -1, 1)
        >>> y = obj.execute_ci8(np.zeros(2048, dtype=np.int8))
        >>> y.dtype
        dtype('complex64')

        """

    def execute_many_cf32(
        self,
        x: npt.ArrayLike,
        axis: int = -1,
        weights: npt.ArrayLike | None = None,
        out: NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Transform every row (axis=-1) or column (axis=0) of a 2-D array,
        each zero-padded to n.

        One call runs ``x.shape[axis]``-point sequences through the plan, padded with
        zeros to ``n``; the result has that axis resized to ``n``.  ``x`` is read at
        its own strides, so a slice, a column block or a reversed view is not copied
        (a view whose stride is not a whole number of elements is).

        Accuracy, not bits: each bin is within ``B(n) u sum|x w|`` of the exact DFT
        of the sequence, weighted exactly and padded (``u = 2**-24``), ``B(n)`` from
        the length's factors (``B(1024) = 56``, ``B(2046) = 98``; the formula is in
        ``fft_core.h``). ``B`` is a guarantee, not an estimate: typically 1 to 4
        ``u sum|x w|`` is measured. The last bits may differ between batch sizes,
        platforms and releases, never between thread counts: an instance made with
        ``nthreads`` workers splits the batch by whole sequences and gives the bytes
        one worker gives.

        Parameters
        ----------
        x : array_like
            2-D complex64 samples; other dtypes are converted.
        axis : int, default -1
            The axis each sequence runs along: -1 or 1 for rows, 0 or -2 for
            columns.  Its length is 1 to ``n``.
        weights : array_like, optional
            One complex64 weight per sample along ``axis`` (a window, or a de-chirp
            phase), applied before the transform.
        out : ndarray, optional
            A complex64 array of the result's shape, written in place and returned.
            It must not overlap ``x`` or ``weights``.

        Returns
        -------
        ndarray
            complex64, ``x``'s shape with ``axis`` resized to ``n``.

        Raises
        ------
        ValueError
            ``x`` is not 2-D, ``axis`` is out of range, the axis holds 0 or more
            than ``n`` samples, ``weights`` is not 1-D of that length, or ``out``
            has the wrong dtype, shape or strides, or overlaps an input.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import FFT
        >>> fft = FFT(n=4, sign=-1)
        >>> x = np.array([[1, 1], [2, 0], [0, 1]], dtype=np.complex64)
        >>> fft.execute_many_cf32(x).shape
        (3, 4)
        >>> fft.execute_many_cf32(x)[0].tolist()
        [(2+0j), (1-1j), 0j, (1+1j)]
        >>> np.allclose(fft.execute_many_cf32(x, axis=0),
        ...             np.fft.fft(x, n=4, axis=0))
        True

        """

    def execute_many_cf64(
        self,
        x: npt.ArrayLike,
        axis: int = -1,
        weights: npt.ArrayLike | None = None,
        out: NDArray[np.complex128] | None = None,
    ) -> NDArray[np.complex128]:
        """Double-precision execute_many_cf32: every row or column of a 2-D
        array, each zero-padded to n.

        Every rule of ``execute_many_cf32`` holds, with complex128 samples, weights
        and bins, each sequence's bins equal to ``execute_cf64`` on it.

        Parameters
        ----------
        x : array_like
            2-D complex128 samples; other dtypes are converted.
        axis : int, default -1
            The axis each sequence runs along; its length is 1 to ``n``.
        weights : array_like, optional
            One complex128 weight per sample along ``axis``.
        out : ndarray, optional
            A complex128 array of the result's shape, written in place; must not
            overlap ``x`` or ``weights``.

        Returns
        -------
        ndarray
            complex128, ``x``'s shape with ``axis`` resized to ``n``.

        Raises
        ------
        ValueError
            As ``execute_many_cf32``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import FFT
        >>> fft = FFT(n=8, sign=-1)
        >>> x = np.arange(15, dtype=np.complex128).reshape(5, 3)
        >>> np.allclose(fft.execute_many_cf64(x), np.fft.fft(x, n=8, axis=-1))
        True

        """

    @property
    def n(self) -> int:
        """Transform length (samples)."""

    @property
    def sign(self) -> int:
        """-1 forward, +1 inverse."""

    @property
    def threads(self) -> int:
        """Workers dp_fft_execute_many_cf32() / _cf64() can split a batch
        across, the calling thread included: nthreads as granted at create.
        Fewer than asked only when a worker's plans could not be built; 1 means
        every call runs on the caller.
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

    def __enter__(self) -> "FFT":
        """Enter a context manager, returning this object.

        Lets a FFT be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        FFT
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the FFT.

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
class FFT2D:
    """Allocate a reusable 2-D FFT engine for a fixed ny×nx grid. A length-nx
    and a length-ny 1-D engine (dp_fft_create()) are built at construction
    time; the grid between their passes is allocated by the first execute. All
    execute calls accept and return flat row-major arrays of length ny*nx; the
    Python layer may reshape them with .reshape(ny, nx).

    nthreads workers split each pass: the ny rows, then the nx columns, whole
    rows or columns each, so the output is byte-identical for every nthreads
    (dp_fft_create() states the rule). A pass of 8 or more rows (or columns) is
    split whatever its size, and one of fewer runs on the caller, so a small
    grid can be slower with workers than with one; docs/guide/threads.md has
    the measured sizes.

    Threads: the execute calls release the Python GIL, so independent instances
    run in parallel from Python threads. Each instance brings its own nthreads
    workers per pass, so N instances called at once run up to N * nthreads
    threads. One instance is NOT safe to share between threads: two concurrent
    calls on it race on its plans, scratch and workers. Use one instance per
    thread (just-makeit#3073 tracks refusing a concurrent call instead).

    Parameters
    ----------
    ny : int, default 64
        Number of rows (outer dimension).
    nx : int, default 64
        Number of columns (inner dimension).
    sign : int, default -1
        -1 for the forward DFT, +1 for the inverse DFT.
    nthreads : int, default 1
        Workers per pass, the caller included: 1 (the default) is serial, <= 0
        every usable processor. A worker whose plans cannot be built is
        dropped, never a failed create; threads says how many there are.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``FFT2D: ny and nx must
        each be at least 1, and ny * nx small enough to fit in memory``.

    Examples
    --------
    >>> from doppler.spectral import FFT2D
    >>> import numpy as np
    >>> fft2d = FFT2D(ny=4, nx=4, sign=-1, nthreads=1)
    >>> fft2d.ny, fft2d.nx, fft2d.sign, fft2d.threads
    (4, 4, -1, 1)
    >>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
    >>> out = fft2d.execute_cf32(x)
    >>> out.shape, out.dtype
    ((16,), dtype('complex64'))
    >>> bool(np.allclose(out, 1.0))
    True

    """

    def __init__(
        self,
        ny: int = 64,
        nx: int = 64,
        sign: int = -1,
        nthreads: int = 1,
    ) -> None: ...
    def reset(self) -> None:
        """No-op reset (plans are immutable after creation).
        """

    def execute_cf64(
        self,
        x: npt.NDArray[np.complex128],
        out: npt.NDArray[np.complex128] | None = None,
    ) -> NDArray[np.complex128]:
        """Compute an out-of-place 2-D DFT on a double-precision complex grid.
        in is a flat row-major CF64 array of length ny*nx. The output is
        written to the caller-supplied out buffer (also ny*nx); the two must
        not alias. The transform is unnormalised.

        Accuracy, not bits: each bin is within (B(nx) + B(ny)) u sum |x| of the
        exact 2-D DFT, the sum over the whole grid, u the unit roundoff (2^-24
        for CF32, 2^-53 for CF64) and B the 1-D bound
        dp_fft_execute_many_cf32() states. The rows leave each bin within B(nx)
        u of its row's sum; the columns add B(ny) u of their input's sum and
        carry the row errors through a DFT, whose output is at most the sum of
        its input (docs/design/fft-many-simd.md, first order like B). Underflow
        adds at most (B(nx) + B(ny)) 2 nx ny m, m the smallest normal number,
        as it does there. B(1024) + B(1024) = 112; 90 x 2046 gives 98 + 64 =
        162. The last bits differ from releases before the separable form, and
        between platforms.

        Parameters
        ----------
        x : npt.NDArray[np.complex128]
            Flat row-major CF64 input, length ny*nx.
        out : npt.NDArray[np.complex128] | None
            Flat row-major CF64 output, length >= ny*nx (caller-allocated).

        Returns
        -------
        NDArray[np.complex128]
            min(ny*nx, max_out) samples. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not ny*nx; the
            plan takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT2D
        >>> import numpy as np
        >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
        >>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0
        >>> out = fft2d.execute_cf64(x)
        >>> out.shape, out.dtype
        ((16,), dtype('complex128'))
        >>> bool(np.allclose(out, 1.0))
        True

        """

    def execute_cf64_max_out(self) -> int:
        """Output capacity dp_fft2d_execute_cf64() needs.

        Returns
        -------
        int
            ny * nx samples.
        """

    def execute_cf32(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Compute an out-of-place 2-D DFT on a single-precision complex grid.
        Single-precision variant of dp_fft2d_execute_cf64(). Accepts and
        returns flat row-major CF32 arrays of length ny*nx. Output is
        unnormalised; in and out must not alias.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Flat row-major CF32 input, length ny*nx.
        out : npt.NDArray[np.complex64] | None
            Flat row-major CF32 output, length >= ny*nx (caller-allocated).

        Returns
        -------
        NDArray[np.complex64]
            min(ny*nx, max_out) samples. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not ny*nx; the
            plan takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT2D
        >>> import numpy as np
        >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
        >>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
        >>> out = fft2d.execute_cf32(x)
        >>> out.shape, out.dtype
        ((16,), dtype('complex64'))
        >>> bool(np.allclose(out, 1.0))
        True

        """

    def execute_cf32_max_out(self) -> int:
        """Output capacity dp_fft2d_execute_cf32() needs.

        Returns
        -------
        int
            ny * nx samples.
        """

    def execute_inplace_cf64(
        self,
        x: npt.NDArray[np.complex128],
        out: npt.NDArray[np.complex128] | None = None,
    ) -> NDArray[np.complex128]:
        """2-D DFT of in into out (CF64). out receives the 2-D DFT of the ny*nx
        CF64 samples of in, which is left unmodified: the same result as
        dp_fft2d_execute_cf64(), kept for callers written against the
        copy-then-transform form. Useful when the caller owns out and wants to
        preserve in.

        Parameters
        ----------
        x : npt.NDArray[np.complex128]
            Source, ny*nx CF64 flat row-major; not modified.
        out : npt.NDArray[np.complex128] | None
            Destination, length >= ny*nx; must not alias in.

        Returns
        -------
        NDArray[np.complex128]
            min(ny*nx, max_out) samples. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not ny*nx; the
            plan takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT2D
        >>> import numpy as np
        >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
        >>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0
        >>> out = fft2d.execute_inplace_cf64(x)
        >>> bool(np.allclose(out, 1.0))
        True

        """

    def execute_inplace_cf64_max_out(self) -> int:
        """Output capacity dp_fft2d_execute_inplace_cf64() needs.

        Returns
        -------
        int
            ny * nx samples.
        """

    def execute_inplace_cf32(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """2-D DFT of in into out (CF32). Single-precision variant of
        dp_fft2d_execute_inplace_cf64(): out receives the same result as
        dp_fft2d_execute_cf32().

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Source, ny*nx CF32 flat row-major; not modified.
        out : npt.NDArray[np.complex64] | None
            Destination, length >= ny*nx; must not alias in.

        Returns
        -------
        NDArray[np.complex64]
            min(ny*nx, max_out) samples. If n_in is not the required length the
            call is REFUSED with nothing read, written or counted: SIZE_MAX in
            C, ValueError in Python (#1925).

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``input length is not ny*nx; the
            plan takes exactly one frame``.

        Examples
        --------
        >>> from doppler.spectral import FFT2D
        >>> import numpy as np
        >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
        >>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
        >>> out = fft2d.execute_inplace_cf32(x)
        >>> bool(np.allclose(out, 1.0))
        True

        """

    def execute_inplace_cf32_max_out(self) -> int:
        """Output capacity dp_fft2d_execute_inplace_cf32() needs.

        Returns
        -------
        int
            ny * nx samples.
        """

    @property
    def ny(self) -> int:
        """Row count."""

    @property
    def nx(self) -> int:
        """Column count."""

    @property
    def sign(self) -> int:
        """-1 forward, +1 inverse."""

    @property
    def threads(self) -> int:
        """Workers each pass can split across, the calling thread included:
        nthreads as granted to the smaller of the two 1-D engines. Fewer than
        asked only when a worker's plans could not be built.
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

    def __enter__(self) -> "FFT2D":
        """Enter a context manager, returning this object.

        Lets a FFT2D be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        FFT2D
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the FFT2D.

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
class PSD:
    """Create an averaging PSD estimator whose frames are spaced by a hop.

    Frame k covers stream samples k*hop through k*hop + n - 1. A hop equal to n
    gives non-overlapping frames. A trailing partial frame is carried to the
    next accumulate call, not dropped.

    Parameters
    ----------
    n : int, default 1024
        Window / frame length in samples. Must be >= 2.
    fs : float, default 1.0
        Sample rate in Hz (used for dB/Hz and band frequencies); finite and >
        0.
    window : Literal["hann", "kaiser", "blackman-harris", "rect"], default "hann"
        The window each segment is shaped by. `rect` is no taper: best
        resolution, worst leakage.
        One of ``"hann"``, ``"kaiser"``, ``"blackman-harris"``, ``"rect"``.

        - ``"hann"`` — Hann: the default.
        - ``"kaiser"`` — Kaiser, shaped by `beta`.
        - ``"blackman-harris"`` — 4-term Blackman-Harris.
        - ``"rect"`` — Rectangular: no taper, best resolution, worst leakage.
    beta : float, default 0.0
        Kaiser beta (ignored by every other window). One that makes the window
        non-finite -- NaN, or large enough to overflow it -- is refused.
    pad : int, default 1
        Zero-pad factor (>= 1; 0 is refused); nfft = next_pow_two(n * pad).
    full_scale : float, default 1.0
        Amplitude that reads 0 dBFS in the dB getters; finite and > 0. Ignored
        when bits > 0.
    bits : int, default 0
        ADC depth: when > 0, sets full_scale = 2^(bits-1) (the single
        definition of the dBFS reference); 0 = use full_scale directly. At most
        64.
    mode : Literal["mean", "exp", "maxhold", "minhold"], default "mean"
        How successive traces are reduced: the running mean, an exponential
        average, or a max or min hold.
        One of ``"mean"``, ``"exp"``, ``"maxhold"``, ``"minhold"``.

        - ``"mean"`` — Linear running mean of all frames.
        - ``"exp"`` — Exponential moving average (alpha).
        - ``"maxhold"`` — Per-bin running maximum.
        - ``"minhold"`` — Per-bin running minimum.
    alpha : float, default 0.1
        EMA smoothing factor, exp mode only, where it must lie in (0, 1]: the
        rule is the AccTrace averager's, whose create refuses anything else, so
        this does too. Ignored, and so not checked, in the other modes.
    hop : int, default 0
        Samples between frame starts, 1..n. 0 means n, which gives
        non-overlapping frames; the default. A hop above n would leave samples
        between frames that are never kept, so it is refused.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``PSD: invalid
        parameter (need n >= 2, pad >= 1 with n * pad within the largest FFT,
        finite fs > 0, bits <= 64, hop in 1..n (0 = n), a finite full_scale > 0
        when bits = 0, a window whose taps sum to a finite positive value (not
        a NaN or overflowing kaiser beta), and in exp mode 0 < alpha <= 1)``.

    Examples
    --------
    >>> from doppler.spectral import PSD
    >>> w = PSD(n=1024, fs=1.0e6, window="kaiser", beta=8.0, mode="mean", hop=512)
    >>> w.n, w.fs
    (1024, 1000000.0)
    >>> round(w.rbw / (w.fs / w.n), 3) == round(w.enbw, 3)
    True

    """

    def __init__(
        self,
        n: int = 1024,
        fs: float = 1.0,
        window: Literal["hann", "kaiser", "blackman-harris", "rect"] = "hann",
        beta: float = 0.0,
        pad: int = 1,
        full_scale: float = 1.0,
        bits: int = 0,
        mode: Literal["mean", "exp", "maxhold", "minhold"] = "mean",
        alpha: float = 0.1,
        hop: int = 0,
    ) -> None: ...
    def accumulate(self, x: npt.NDArray[np.complex64]) -> None:
        """Window, FFT and fold every cf32 frame the stream completes into the
        average; a partial frame is carried to the next call.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Complex baseband samples (cf32).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import PSD
        >>> n = 64
        >>> w = PSD(n=n, fs=1.0, window="hann", mode="mean")
        >>> k = 8
        >>> x = np.exp(2j*np.pi*k*np.arange(n)/n).astype(np.complex64)
        >>> for _ in range(4):
        ...     w.accumulate(x)
        >>> psd = w.psd_db()
        >>> psd.shape
        (64,)
        >>> int(np.argmax(psd)) == n // 2 + k
        True
        >>> w.count
        4

        """

    def accumulate_real(self, x: npt.NDArray[np.float32]) -> None:
        """Window, zero-pad, FFT and fold the whole real frames of a block into
        the average, at hop = n. A trailing partial frame is dropped. It
        neither reads nor writes the carry of the complex accumulate, so mixing
        the two on one object mixes two streams.

        This call stays on whole frames at hop = n: it folds floor(n_in / n)
        frames and drops a trailing partial frame. It neither reads nor writes
        the carry of the complex accumulate call, so mixing the two on one
        object mixes two streams, and a hop below n is not used by this call.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real samples (f32).
        """

    def reset(self) -> None:
        """Discard the running average; counters return to zero.
        """

    def psd_db(
        self,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Averaged power spectrum in dB (None before any accumulate).

        Parameters
        ----------
        out : npt.NDArray[np.float32] | None
            Destination, at least nfft float32 elements.

        Returns
        -------
        NDArray[np.float32] | None
            min(nfft, max_out), or 0 if empty. None when the C call writes no
            output.
        """

    def psd_db_max_out(self) -> int:
        """Output capacity hint for dp_psd_psd_db().

        Returns
        -------
        int
            nfft.
        """

    def psd_dbhz(
        self,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Averaged power spectral density in dB/Hz (None before any
        accumulate).

        Parameters
        ----------
        out : npt.NDArray[np.float32] | None
            Destination, at least nfft float32 elements.

        Returns
        -------
        NDArray[np.float32] | None
            min(nfft, max_out), or 0 if empty. None when the C call writes no
            output.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import PSD
        >>> w = PSD(n=32, fs=2.0, window="hann", mode="mean")
        >>> w.accumulate(np.ones(32, dtype=np.complex64))
        >>> a = w.psd_db(); b = w.psd_dbhz()
        >>> bool(np.allclose(a - b, (a - b)[0]))   # offset is a constant
        True

        """

    def psd_dbhz_max_out(self) -> int:
        """Output capacity hint for dp_psd_psd_dbhz().

        Returns
        -------
        int
            nfft.
        """

    def power_twosided(
        self,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Averaged linear power, DC-centred two-sided (length nfft);
        cg^2-normalised.

        Parameters
        ----------
        out : npt.NDArray[np.float32] | None
            Destination, at least nfft float32 elements.

        Returns
        -------
        NDArray[np.float32] | None
            min(nfft, max_out), or 0 if empty. None when the C call writes no
            output.
        """

    def power_twosided_max_out(self) -> int:
        """Output capacity hint for dp_psd_power_twosided().

        Returns
        -------
        int
            nfft, the zero-padded transform length.
        """

    def power_onesided(
        self,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Averaged linear power, one-sided fold (length nfft/2+1);
        cg^2-normalised.

        Parameters
        ----------
        out : npt.NDArray[np.float32] | None
            Destination, at least nfft/2 + 1 float32 elements.

        Returns
        -------
        NDArray[np.float32] | None
            min(nfft/2 + 1, max_out), or 0 if empty. None when the C call
            writes no output.
        """

    def power_onesided_max_out(self) -> int:
        """Output capacity hint for dp_psd_power_onesided().

        Returns
        -------
        int
            nfft/2 + 1.
        """

    def band_power(
        self,
        bands: npt.NDArray[np.float64],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Integrated power per band in dB; bands = [lo0,hi0,lo1,hi1,...] Hz.
        None when there is nothing to report: before any accumulate, or no
        complete lo/hi pair.

        Parameters
        ----------
        bands : npt.NDArray[np.float64]
            Flat `[lo,hi,...]` band edges, Hz.
        out : npt.NDArray[np.float32] | None
            Destination, at least n_bands float32 elements.

        Returns
        -------
        NDArray[np.float32] | None
            The number of bands written, min(n_bands, max_out); 0 (Python None)
            when there is nothing to report. None when the C call writes no
            output.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import PSD
        >>> w = PSD(n=64, fs=1.0, window="hann", mode="mean")
        >>> w.accumulate(np.ones(64, dtype=np.complex64))
        >>> pb = w.band_power(np.array([-0.5, 0.0, 0.0, 0.5]))
        >>> pb.shape
        (2,)

        """

    def band_power_max_out(self) -> int:
        """Output capacity hint for dp_psd_band_power().

        The output length depends on the bands argument, which this cannot see,
        so the binding sizes the buffer from the bands itself.

        Returns
        -------
        int
            Always 0 (the "caller sizes it" sentinel).
        """

    def total_band_power(self, bands: npt.NDArray[np.float64]) -> float:
        """Total integrated power across all bands in dB.

        Parameters
        ----------
        bands : npt.NDArray[np.float64]
            Flat `[lo,hi,...]` band edges, Hz.

        Returns
        -------
        float
            Total band power in dB (dB floor if empty).
        """

    def occupied_bw(self, fraction: float) -> float:
        """Occupied bandwidth in Hz holding the given fraction of total power.

        Calls obw_from_power on the averaged spectrum, so the search and its
        domain are that function's and the two cannot disagree.

        Parameters
        ----------
        fraction : float
            Power fraction in the OPEN interval (0, 1), e.g. 0.99. 1 is
            excluded: all of the power in float is every bin that rounding
            residue reached, which has no stable answer.

        Returns
        -------
        float
            Occupied bandwidth in Hz (0 if empty or no power); NaN when
            fraction is outside (0, 1), before any frame too, rather than a
            silently clamped answer.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.spectral import PSD
        >>> w = PSD(n=64, fs=64.0, window="rect")
        >>> w.accumulate(np.ones(64, dtype=np.complex64))  # all power at DC
        >>> w.occupied_bw(0.99)                            # one bin, fs / 64
        1.0
        >>> w.occupied_bw(1.0)                             # outside (0, 1)
        nan

        """

    def noise_floor(self) -> float:
        """Median of the averaged dB trace (noise-floor estimate).

        Fills the object's internal dB scratch (the psd_db() trace over all
        nfft bins) and takes its median. The median is over the whole band, so
        it is the noise only where the noise is flat: behind an uncompensated
        CIC (a plain DDC with `compensate = 0`) the band slopes, and the median
        reads about 3.5 dB below the noise beside a signal at DC (#1571). Build
        the DDC with `compensate = 1`, or measure the noise in the signal's own
        neighbourhood.

        Returns
        -------
        float
            Median dB level (0 if empty).
        """

    def snr(self, lo_hz: float, hi_hz: float) -> float:
        """Peak-in-band level minus noise floor, in dB.

        The floor is dp_psd_noise_floor()'s band-wide median, so on a sloped
        band (an uncompensated CIC's) this reads high by the slope: about 3.5
        dB for a signal at DC behind a plain DDC with `compensate = 0` (#1571).

        Parameters
        ----------
        lo_hz : float
            Band lower edge, Hz.
        hi_hz : float
            Band upper edge, Hz.

        Returns
        -------
        float
            SNR in dB (0 if empty).
        """

    def sfdr(self, min_db: float) -> float:
        """Spurious-free dynamic range in dB from the top two peaks.

        Parameters
        ----------
        min_db : float
            Minimum peak level considered, dB.

        Returns
        -------
        float
            Carrier-minus-highest-spur level in dB (0 if fewer than two peaks).
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the PSD has already been destroyed.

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

        Raises ``RuntimeError`` if the PSD has already been destroyed.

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
        ``RuntimeError`` if the PSD has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def n(self) -> int:
        """Window / frame length (samples)."""

    @property
    def nfft(self) -> int:
        """Zero-padded transform length."""

    @property
    def fs(self) -> float:
        """Sample rate, Hz."""

    @property
    def full_scale(self) -> float:
        """Amplitude that reads 0 dBFS."""

    @property
    def bits(self) -> int:
        """ADC depth that set full_scale, else 0."""

    @property
    def enbw(self) -> float:
        """Equivalent noise bandwidth, bins (the kernel's, copied at
        create).
        """

    @property
    def rbw(self) -> float:
        """Rbw."""

    @property
    def count(self) -> int:
        """Frames folded into the averaged trace so far."""

    @property
    def mode(self) -> int:
        """Trace reduction mode, as the enum index: 0 mean, 1 exp, 2 maxhold, 3
        minhold.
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

    def __enter__(self) -> "PSD":
        """Enter a context manager, returning this object.

        Lets a PSD be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        PSD
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the PSD.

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
class Spectrogram:
    """A streaming short-time power spectrum: a stream in chunks of any size,
    one row of nfft bins per hop samples, each row the PSD of its frame.

    >>> import numpy as np
    >>> from doppler.spectral import Spectrogram
    >>> sp = Spectrogram(nfft=8, hop=8, window="rect")
    >>> rows = sp.push(np.ones(16, np.complex64))
    >>> rows.shape
    (2, 8)

    Parameters
    ----------
    nfft : int, default 256
        Samples per frame and bins per row, which must be the same number: an
        nfft that would be zero-padded to a longer transform (anything but a
        power of two >= 2) is refused rather than given rows wider than its
        frames.
    hop : int, default 0
        Samples between row starts, 1 to nfft. 0 means nfft, which tiles the
        stream; the default. Less than nfft overlaps the frames. A hop above
        nfft would leave samples no row covers, so it is refused.
    window : Literal["hann", "kaiser", "blackman-harris", "rect"], default "hann"
        The window every frame is shaped by, as PSD takes them. Applied in its
        periodic form, as PSD applies it. A window whose taps do not sum to a
        positive finite number (a NaN or overflowing Kaiser beta) is refused.
        One of ``"hann"``, ``"kaiser"``, ``"blackman-harris"``, ``"rect"``.

        - ``"hann"`` — Hann: the default.
        - ``"kaiser"`` — Kaiser, shaped by `beta`.
        - ``"blackman-harris"`` — 4-term Blackman-Harris.
        - ``"rect"`` — Rectangular: no taper, best resolution, worst leakage.
    beta : float, default 0.0
        Kaiser beta (ignored for the other windows).
    mode : Literal["power", "db"], default "power"
        The row units: `power` is linear against full scale (the default), `db`
        is dBFS.
        One of ``"power"``, ``"db"``.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Spectrogram: invalid
        parameter (need hop in 0..nfft, 0 meaning nfft; nfft within the largest
        transform, a window the PSD accepts, and mode power or db)``.

    Notes
    -----
    Call dp_spectrogram_destroy() when done.

    Examples
    --------
    Create with defaults:

    >>> from doppler.spectral import Spectrogram
    >>> obj = Spectrogram()

    """

    def __init__(
        self,
        nfft: int = 256,
        hop: int = 0,
        window: Literal["hann", "kaiser", "blackman-harris", "rect"] = "hann",
        beta: float = 0.0,
        mode: Literal["power", "db"] = "power",
    ) -> None: ...
    def push(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """Push a chunk of samples, and return the rows it completes.

        The rows come back as a (rows, nfft) float32 matrix, or None when the chunk
        completes none. A partial frame is carried to the next push. Without out=,
        consumed equals the input length: the binding allocates room for every row
        the chunk can complete, so no input is held back.

        An object is not thread-safe: one Spectrogram must not be pushed from two
        threads at once, because the kernel uses the object's scratch. push releases
        the GIL, so other Python threads run meanwhile, but not on this object.

        An out array may be any (k, nfft) float32 matrix, k = 0 included: push
        writes the whole rows that fit and stops before a row it has no room for, so
        consumed can then be less than len(x). Offer x[consumed:] again after
        draining the rows; nothing is lost and the rows resume bit-exact.

        >>> import numpy as np
        >>> from doppler.spectral import Spectrogram
        >>> sp = Spectrogram(nfft=8, hop=8, window="rect")
        >>> rows = sp.push(np.ones(20, np.complex64))
        >>> rows.shape
        (2, 8)
        >>> sp.consumed, sp.pending
        (20, 4)

        Takes the input in order and produces each row as soon as a frame of
        nfft samples is complete, at every hop. A partial frame is carried to
        the next call, so the rows do not depend on how the input was split
        into calls. Input that completes no row is always taken whole.

        Only whole rows are written. A C caller bounds the write with max_out
        and takes the rows that fit; the consumed count reports the input those
        rows used, and the caller offers the rest again. The Python face has no
        short buffer: its binding sizes the output for the whole chunk (see the
        Python method doc).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Complex baseband samples (cf32).
        out : npt.NDArray[np.float32] | None
            Rows, row-major, nfft floats each.

        Returns
        -------
        NDArray[np.float32] | None
            Floats written, a multiple of nfft. From Python, the completed rows
            as a (rows, nfft) matrix, or None when none is completed. None when
            the C call writes no output.
        """

    def push_max_out(self, n_in: int, /) -> int:
        """Floats one push of n_in samples writes when out has room: the
        rows_for(n_in) count times nfft.

        The capacity that makes a push take ALL of its input. Saturates at
        SIZE_MAX rather than wrapping.

        Parameters
        ----------
        n_in : int
            Samples about to be pushed.

        Returns
        -------
        int
            Floats: rows_for(n_in) * nfft, or SIZE_MAX on overflow.
        """

    def flush(
        self,
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32] | None:
        """End the stream: return the row a pending partial frame is owed.

        The row comes back as a (1, nfft) float32 matrix, the shape push returns, or
        None when no row was owed. Either way the stream restarts, as after reset, so
        a second flush returns None.

        An out array, if given, must be a float32 array of shape (1, nfft); any other
        shape raises ValueError, and the owed frame stays owed.

        The example uses hop 4, so the owed row starts on the hop grid, at sample 4:

        >>> import numpy as np
        >>> from doppler.spectral import Spectrogram
        >>> sp = Spectrogram(nfft=8, hop=4, window="rect")
        >>> _ = sp.push(np.ones(11, np.complex64))
        >>> sp.flush().shape
        (1, 8)
        >>> sp.flush() is None
        True

        The row sits on the hop grid: it starts at the next row start k*hop,
        never at the first sample no row covered, so it is the row a one-shot
        push of the input zero-padded to that row's end would have written. It
        is written if and only if the stream holds a sample no earlier row
        covered. Either way the spectrogram then restarts at sample 0, as after
        reset, so a second flush writes nothing.

        Parameters
        ----------
        out : npt.NDArray[np.float32] | None
            Optional pre-allocated output buffer: a writable, C-contiguous 2-D
            array of shape (rows, cols), where cols is this method's fixed row
            width. When given, the result is written into it and the returned
            array is a (rows, cols) view of exactly the rows produced; when
            omitted, a fresh array is allocated.

        Returns
        -------
        NDArray[np.float32] | None
            Floats written: nfft, or 0 if no row was owed; -1 if the row is not
            exactly nfft floats long. From Python, the owed row as a (1, nfft)
            matrix, or None when none was owed. None when the C call writes no
            output.

        Raises
        ------
        ValueError
            If the C call returns a negative value. The exception message is
            ``flush: out must hold exactly nfft floats``, with the return code
            appended (gh-869).
        """

    def flush_max_out(self) -> int:
        """Floats dp_spectrogram_flush() writes: nfft, the one row it can owe.

        Sized by the object alone, since a flush owes at most one row. It is
        also the only row length dp_spectrogram_flush() accepts.

        Returns
        -------
        int
            Floats: nfft.
        """

    def rows_for(self, n_in: int) -> int:
        """How many rows a push of n_in more samples would complete, from the
        current carry.

        Takes no input. Use it to size chunks that bound memory.

        >>> from doppler.spectral import Spectrogram
        >>> sp = Spectrogram(nfft=8, hop=2)
        >>> sp.rows_for(7), sp.rows_for(8), sp.rows_for(100)
        (0, 1, 47)

        The carry plus n_in samples, cut into frames of nfft at the hop. A push
        with room for this many rows writes exactly this many and takes all of
        n_in.

        Parameters
        ----------
        n_in : int
            Samples about to be pushed.

        Returns
        -------
        int
            Rows (not floats) that push would complete.
        """

    def reset(self) -> None:
        """Forget the stream: drop the carry and restart at sample 0.

        The configuration is kept. consumed and pending read 0 afterwards.

        >>> import numpy as np
        >>> from doppler.spectral import Spectrogram
        >>> sp = Spectrogram(nfft=8, hop=8)
        >>> _ = sp.push(np.ones(5, np.complex64))
        >>> sp.pending
        5
        >>> sp.reset()
        >>> sp.pending
        0

        The next row covers samples [0, nfft) of whatever is pushed next. The
        consumed count and the pending count read 0. Configuration is kept.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Spectrogram has already been destroyed.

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

        Raises ``RuntimeError`` if the Spectrogram has already been destroyed.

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
        ``RuntimeError`` if the Spectrogram has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def nfft(self) -> int:
        """Samples per frame, and bins per row: one number, because a frame the
        PSD would zero-pad to a longer transform is refused at construction.
        """

    @property
    def hop(self) -> int:
        """Samples between row starts, 1 to nfft: nfft tiles the stream,
        anything less overlaps the frames. A hop of 0 at construction means
        nfft, and reads back as nfft.
        """

    @property
    def window(self) -> Literal["hann", "kaiser", "blackman-harris", "rect"]:
        """The window every frame is shaped by: "hann", "kaiser",
        "blackman-harris" or "rect".
        """

    @property
    def beta(self) -> float:
        """The Kaiser beta the Spectrogram was made with, as the float32 it
        keeps: 0.1 reads back 0.10000000149011612. It shapes the Kaiser window
        only; under the others it changes no row.
        """

    @property
    def mode(self) -> Literal["power", "db"]:
        """The row units: "power" (linear against full scale, the default) or
        "db" (dBFS).
        """

    @property
    def consumed(self) -> int:
        """Input samples the last push took. From Python it is always the
        chunk's length: the binding sizes its output for every row the chunk
        completes, so no input is held back.
        """

    @property
    def pending(self) -> int:
        """Samples pushed that no row has covered yet: what flush() would turn
        into a row. 0 means the stream is complete as it stands.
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

    def __enter__(self) -> "Spectrogram":
        """Enter a context manager, returning this object.

        Lets a Spectrogram be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Spectrogram
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Spectrogram.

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

def kaiser_enbw(w: npt.NDArray[np.float32]) -> float:
    """Compute the equivalent noise bandwidth of a window in bins. ENBW = N
    * sum(w²) / (sum(w))² quantifies how many noise bins the window smears
    into the main lobe. A rectangular window has ENBW = 1.0; tapered
    windows are > 1.0. Works with any window type, not just Kaiser.

    Parameters
    ----------
    w : npt.NDArray[np.float32]
        Float32 window coefficients array; any length >= 1.

    Returns
    -------
    float
        ENBW in bins (dimensionless).

    Examples
    --------
    >>> from doppler.spectral import kaiser_enbw, hann_window
    >>> import numpy as np
    >>> w = np.zeros(8, dtype=np.float32)
    >>> hann_window(w)
    >>> round(kaiser_enbw(w), 4)
    1.7143

    """

def kaiser_window(w: npt.NDArray[np.float32], beta: float) -> None:
    """Fill w with a Kaiser window of shape parameter beta. I0 is computed
    via the converging power-series expansion. Increasing beta raises
    sidelobe attenuation at the cost of a wider main lobe (beta=0 →
    rectangular, beta≈6 → ~60 dB sidelobe rejection). The output is
    normalised so that `w[0]` = `w[N-1]` = I0(0)/I0(beta).

    Parameters
    ----------
    w : npt.NDArray[np.float32]
        Output buffer modified in-place; must be length >= 1.
    beta : float
        Window shape parameter (float, >= 0).

    Examples
    --------
    >>> from doppler.spectral import kaiser_window
    >>> import numpy as np
    >>> w = np.zeros(8, dtype=np.float32)
    >>> kaiser_window(w, 6.0)
    >>> [round(v, 4) for v in w.tolist()]
    [0.0149, 0.1998, 0.5913, 0.9454, 0.9454, 0.5913, 0.1998, 0.0149]

    """

def kaiser_beta_for_sidelobe(atten_db: float) -> float:
    """Kaiser beta achieving a target *window* peak-sidelobe attenuation.

    Inverts the Kaiser window-design formula (Kaiser 1974) so the window's
    own peak sidelobe sits at -atten_db: A > 60 dB : beta = 0.12438 * (A +
    6.3) 13.26 < A <= 60 dB : beta = 0.76609*(A-13.26)^0.4 +
    0.09834*(A-13.26) A <= 13.26 dB : beta = 0.0 (rectangular, sidelobes ~
    -13.3 dB) Picking the smallest beta meeting a dynamic-range target
    keeps the main lobe (hence ENBW / resolution bandwidth) as narrow as
    the requirement allows — the basis of the measurement suite's
    auto-window selection.

    This differs from doppler.resample.kaiser_beta(), which uses the Kaiser
    *FIR-filter* formula (A there is a filter stopband ripple, not a window
    sidelobe — about 13 dB lower for the same beta).

    Parameters
    ----------
    atten_db : float
        Desired window peak-sidelobe attenuation in dB (positive).

    Returns
    -------
    float
        Kaiser beta (>= 0.0).

    Examples
    --------
    >>> from doppler.spectral import kaiser_beta_for_sidelobe
    >>> round(kaiser_beta_for_sidelobe(90.0), 4)
    11.9778
    >>> kaiser_beta_for_sidelobe(10.0)
    0.0

    """

def hann_window(w: npt.NDArray[np.float32]) -> None:
    """Fill w with a Hann (raised-cosine) window. Computes w(k) = 0.5*(1 -
    cos(2π k/(N-1))) for k = 0..N-1. The window tapers smoothly to zero at
    both endpoints, providing ~31 dB first-sidelobe rejection. Takes no
    shape parameter; use Kaiser for adjustable roll-off. This is the
    symmetric form, which filter design wants; PSD and the objects built on
    it apply the periodic form (the window of N + 1 points, the last
    dropped), see dp_psd_kernel_init().

    Parameters
    ----------
    w : npt.NDArray[np.float32]
        Output buffer modified in-place; must be length >= 1.

    Examples
    --------
    >>> from doppler.spectral import hann_window
    >>> import numpy as np
    >>> w = np.zeros(8, dtype=np.float32)
    >>> hann_window(w)
    >>> [round(v, 4) for v in w.tolist()]
    [0.0, 0.1883, 0.6113, 0.9505, 0.9505, 0.6113, 0.1883, 0.0]

    """

def blackman_harris_window(w: npt.NDArray[np.float32]) -> None:
    """Fill w with a 4-term Blackman-Harris window. Computes the minimum
    4-term Blackman-Harris window: w(k) = 0.35875 - 0.48829*cos(2πk/(N-1))
    + 0.14128*cos(4πk/(N-1)) - 0.01168*cos(6πk/(N-1)) for k = 0..N-1.
    Provides approximately 92 dB first-sidelobe rejection, far deeper than
    Hann (~31 dB) or Kaiser at β=8 (~80 dB). Use for quantization and
    decimation spectra where you need to see low-level artefacts below the
    noise floor.

    Parameters
    ----------
    w : npt.NDArray[np.float32]
        Output buffer modified in-place; must be length >= 1.

    Examples
    --------
    >>> from doppler.spectral import blackman_harris_window
    >>> import numpy as np
    >>> w = np.zeros(8, dtype=np.float32)
    >>> blackman_harris_window(w)
    >>> [round(v, 4) for v in w.tolist()]
    [0.0001, 0.0334, 0.3328, 0.8894, 0.8894, 0.3328, 0.0334, 0.0001]

    """

def magnitude_db_cf32(
    x: npt.NDArray[np.complex64],
    lin_floor: float,
    offset_db: float,
) -> NDArray[np.float32]:
    """Convert a CF32 complex spectrum to F32 dB magnitudes. Computes
    out(k) = 20*log10(max(|x(k)|, lin_floor)) + offset_db for each bin. The
    lin_floor guard prevents log10(0); a value of 1e-12 corresponds to a
    -240 dB noise floor. offset_db shifts the entire output for calibration
    (e.g., normalise to 0 dBFS).

    Parameters
    ----------
    x : npt.NDArray[np.complex64]
        CF32 complex spectrum array, length x_len.
    lin_floor : float
        Linear amplitude floor (must be > 0, e.g. 1e-12).
    offset_db : float
        Calibration offset added to every output bin.

    Returns
    -------
    NDArray[np.float32]
        Output.

    Examples
    --------
    >>> from doppler.spectral import magnitude_db_cf32
    >>> import numpy as np
    >>> x = np.array([1+0j, 0.1+0j, 0+0j], dtype=np.complex64)
    >>> magnitude_db_cf32(x, 1e-12, 0.0).tolist()
    [0.0, -20.0, -240.0]

    """

def magnitude_db_cf64(
    x: npt.NDArray[np.complex128],
    lin_floor: float,
    offset_db: float,
) -> NDArray[np.float32]:
    """Convert a CF64 complex spectrum to F32 dB magnitudes.
    Double-precision variant of dp_magnitude_db_cf32(). Accepts a CF64
    input array and a double lin_floor; output is still F32 because
    downstream display code typically works in single precision. The
    formula and offset_db semantics are identical.

    Parameters
    ----------
    x : npt.NDArray[np.complex128]
        CF64 complex spectrum array, length x_len.
    lin_floor : float
        Linear amplitude floor (double, must be > 0).
    offset_db : float
        Calibration offset added to every output bin.

    Returns
    -------
    NDArray[np.float32]
        Output.

    Examples
    --------
    >>> from doppler.spectral import magnitude_db_cf64
    >>> import numpy as np
    >>> x = np.array([1+0j, 10+0j], dtype=np.complex128)
    >>> magnitude_db_cf64(x, 1e-12, 0.0).tolist()
    [0.0, 20.0]

    """

def find_peaks_f32(
    db: npt.NDArray[np.float32],
    n_peaks: int,
    min_db: float,
) -> Any:
    """Find up to n_peaks local maxima in a DC-centred F32 dB spectrum.
    Three-step algorithm: (1) local-max scan — `db[k]` > `db[k-1]` &&
    `db[k]` >= `db[k+1]` with `db[k]` > min_db; (2) parabolic interpolation
    on each local maximum to produce sub-bin freq_norm accuracy; (3) sort
    descending and return the top n_peaks. freq_norm is DC-centred: bin i
    maps to freq_norm = (i - N/2) / N so DC (bin N/2) → 0.0 and the first
    negative frequency bin → −0.5. The spectrum must have at least 3 bins.

    Parameters
    ----------
    db : npt.NDArray[np.float32]
        F32 dB spectrum, DC-centred, length >= 3.
    n_peaks : int
        Maximum number of peaks to return.
    min_db : float
        Amplitude gate; local maxima below this are discarded.

    Returns
    -------
    Any
        Number of dp_peak_t entries written to result.

    Examples
    --------
    >>> from doppler.spectral import find_peaks_f32
    >>> import numpy as np
    >>> db = np.full(32, -60.0, dtype=np.float32)
    >>> db[7] = -15.0; db[8] = -10.0; db[9] = -15.0
    >>> peaks = find_peaks_f32(db, 2, -30.0)
    >>> peaks
    [(-0.25, -10.0)]

    """

def obw_from_power(
    pwr: npt.NDArray[np.float64],
    fs: float,
    frac: float,
) -> float:
    """Occupied bandwidth: the width of the central interval holding frac
    of the total power, with (1 - frac)/2 excluded at each end.

    A cumulative walk over a DC-centred linear-power spectrum; the span is
    whole bins, inclusive, times fs / pwr_len. Any constant per-bin scale
    cancels, so the power need not be referenced.

    Parameters
    ----------
    pwr : npt.NDArray[np.float64]
        Linear power, DC-centred, non-negative.
    fs : float
        Sample rate, Hz.
    frac : float
        Power fraction in the OPEN interval (0, 1), e.g. 0.99. 1 is
        excluded: all of the power in floating point is every bin rounding
        residue reached, which has no stable answer.

    Returns
    -------
    float
        Occupied bandwidth in Hz; 0 for no bins or no power; NaN when frac
        is outside (0, 1), whatever the data.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.spectral import obw_from_power
    >>> pwr = np.zeros(64)
    >>> pwr[32] = 1.0                    # one bin holds all the power
    >>> obw_from_power(pwr, 64.0, 0.99)  # one bin wide, fs / 64
    1.0
    >>> obw_from_power(pwr, 64.0, 1.0)   # outside (0, 1)
    nan

    """

def noise_floor_db(db: npt.NDArray[np.float32]) -> float:
    """Robust noise-floor estimate: the median of a dB spectrum.

    Tones and spurs occupy few bins and sit well above the median, so the
    median tracks the noise pedestal rather than the signal. The median is
    taken on a sorted heap copy; db is not modified. For an even length it
    is the mean of the two middle values.

    Parameters
    ----------
    db : npt.NDArray[np.float32]
        Spectrum in dB (any reference: dBFS, dBc, ...).

    Returns
    -------
    float
        Median of db, in the same dB units; 0.0 when db_len is 0 or the
        scratch copy cannot be allocated.
    """

def power_to_db_f32(lin: npt.NDArray[np.float32]) -> NDArray[np.float32]:
    """Linear power to dB: 10·log10, with PSD's floor, fast.

    Each value of out is 10·log10 of the matching value of lin when that is
    at or above 1e-20, and exactly -200 below it: 0, a subnormal and a
    negative value all read -200. That is PSD's floor, the one definition,
    so there is no floor argument. A power of two converts exactly, to the
    correctly rounded value (1.0 reads exactly 0 dB), and every other value
    lies within 0.01 dB of double-precision 10·log10. The bound is MEASURED
    over every positive finite float32
    (native/validation/power_to_db_sweep.c, in `make test-sweep`); the
    achieved worst, 3.25e-4 dB, is in the measurement record
    (docs/design/spectrogram-measurements.md, "The fast dB conversion").

    It is the library's dB conversion for power: every dB reading PSD takes
    goes through it, so a PSD or Spectrogram dB value is this function of
    the matching linear value, bit for bit, and a display that converts
    only the power bins it draws gets exactly the dB rows. Branchless, so
    it vectorizes. NaN and Inf in give an unspecified value (PSD produces
    neither from finite input). lin_len 0 writes nothing.

    Parameters
    ----------
    lin : npt.NDArray[np.float32]
        Linear power (a power ratio), float32.

    Returns
    -------
    NDArray[np.float32]
        Output.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.spectral import power_to_db_f32
    >>> x = np.array([1.0, 2.0, 0.5, 0.0, 1e-30], dtype=np.float32)
    >>> power_to_db_f32(x).tolist()     # 2^k exactly; the floor below 1e-20
    [0.0, 3.0102999210357666, -3.0102999210357666, -200.0, -200.0]
    >>> d = power_to_db_f32(np.array([100.0], dtype=np.float32))[0]
    >>> bool(abs(d - 20.0) < 0.01)     # off a power of two: within 0.01 dB
    True

    """

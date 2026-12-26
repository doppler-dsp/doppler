# dft/dft.pyi — type stubs for the dft C extension.
from typing import final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class MatrixDFT:
    """Create with scalar arguments: the Python constructor.

    Unpacks `fc_rows, df_rows, count_rows` into the row axis and the three
    column arguments into the column axis, then calls dp_dft_matrix_create().
    It refuses nothing of its own: every refusal is dp_dft_matrix_create()'s.

    A 4 x 8 section of ones holds one tone at zero frequency. Three row bins
    and five column bins centred there peak at the middle bin, with the sum of
    the 32 samples:

    Parameters
    ----------
    ly : int
        Rows of the input section (slow axis).
    lx : int
        Columns of the input section (fast axis).
    fc_rows : float
        Centre frequency of the row bins, in cycles per sample.
    df_rows : float
        Spacing of the row bins, in cycles per sample.
    count_rows : int
        Number of row bins, R.
    fc_cols : float
        Centre frequency of the column bins, in cycles per sample.
    df_cols : float
        Spacing of the column bins, in cycles per sample.
    count_cols : int
        Number of column bins, C.
    sign : int, default -1
        -1 for the forward transform, +1 for the inverse.
    nthreads : int, default 1
        Accepted, and ignored until the threads step lands. Results do not
        depend on it.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``MatrixDFT: ly, lx and
        both counts must be non-zero, the centres and spacings finite, and sign
        +1 or -1``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.dft import MatrixDFT
    >>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.0, df_rows=0.125, count_rows=3,
    ...               fc_cols=0.0, df_cols=0.0625, count_cols=5)
    >>> y = m.execute(np.ones(32, dtype=np.complex64)).reshape(3, 5)
    >>> [int(i) for i in np.unravel_index(np.abs(y).argmax(), y.shape)]
    [1, 2]
    >>> round(float(y[1, 2].real), 3)
    32.0

    """

    def __init__(
        self,
        ly: int = ...,
        lx: int = ...,
        fc_rows: float = ...,
        df_rows: float = ...,
        count_rows: int = ...,
        fc_cols: float = ...,
        df_cols: float = ...,
        count_cols: int = ...,
        sign: int = -1,
        nthreads: int = 1,
    ) -> None: ...
    def reset(self) -> None:
        """Return the object to its post-create state.

        The centres are the ones given at create. The scratch is not cleared:
        each execute overwrites the scratch it reads, so a reset would only
        spend a memset. Nothing here changes what a blob records.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dft import MatrixDFT
        >>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
        ...               fc_cols=0.2, df_cols=0.25, count_cols=1)
        >>> x = np.arange(8, dtype=np.complex64)
        >>> at_create = m.execute(x)
        >>> m.retune(0.3, 0.4)
        >>> bool((m.execute(x) == at_create).all())  # moved to 0.3 and 0.4
        False
        >>> m.reset()  # back to 0.1 and 0.2; the scratch is left as it is
        >>> bool((m.execute(x) == at_create).all())
        True

        """

    def execute(
        self,
        x: npt.NDArray[np.complex64],
        in_row_stride: int = 0,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Evaluate the R x C bins of one section.

        The input is read at `in[y * in_row_stride + x]` for `y < Ly` and `x <
        Lx`. The output is R x C row-major, `out[r * C + c]`. The stage order
        is the one the cost formula chooses (see the file comment).

        The output is flat, R * C samples, row-major: sample `r * C + c` is bin
        `(r, c)`, with rows the y bins. Reshape it to `(R, C)` to read it that
        way.

        Takes a non-const state because it owns the scratch.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            The input, at least `n_in` samples.
        in_row_stride : int, default 0
            Distance between row starts. 0 selects `Lx`; any other value must
            be at least `Lx`.
        out : npt.NDArray[np.complex64] | None
            Receives R * C samples.

        Returns
        -------
        NDArray[np.complex64]
            R * C on success. `SIZE_MAX` with nothing written when any refusal
            in the file comment holds.

        Raises
        ------
        ValueError
            If the C call returns ``SIZE_MAX``, its refusal value, in place of
            a count. The exception message is ``MatrixDFT.execute refused: the
            input must hold at least (Ly - 1) * in_row_stride + Lx samples;
            in_row_stride must be 0 (contiguous) or at least Lx; the output
            must hold rows * cols samples; and (Ly - 1) * in_row_stride + Lx
            must fit in a size_t``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.dft import MatrixDFT
        >>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.1, df_rows=0.0625,
        ...               count_rows=3, fc_cols=0.2, df_cols=0.125,
        ...               count_cols=5)
        >>> y = m.execute(np.ones(32, dtype=np.complex64), in_row_stride=8)
        >>> y.reshape(3, 5).shape
        (3, 5)

        """

    def execute_max_out(self, n_in: int, /) -> int:
        """The largest output a call can write, R * C.

        Independent of n_in. Use it to size an `out` buffer before execute().

        Parameters
        ----------
        n_in : int
            Ignored. Present so the size query matches execute().

        Returns
        -------
        int
            R * C samples.
        """

    def retune(self, fc_rows: float, fc_cols: float) -> None:
        """Move the two centres and rebuild the phasors.

        The spacings and counts are fixed at create, so the baseband kernels
        are not rebuilt. Only the phasors `a[n]` of both axes are recomputed,
        which is the cost one candidate pays per retune.

        A non-finite centre is refused before anything is written, so the
        object keeps the centres it had. So is a finite centre past the range
        rule of create, `|fc| max(L - 1, 1) <= DBL_MAX / 8` on its axis
        (`1e308` on an axis of any length). The Python method raises ValueError
        on refusal.

        Parameters
        ----------
        fc_rows : float
            New row-axis centre. Refused unless `|fc_rows| max(Ly - 1, 1) <=
            DBL_MAX / 8`.
        fc_cols : float
            New column-axis centre. Refused unless `|fc_cols| max(Lx - 1, 1) <=
            DBL_MAX / 8`.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``MatrixDFT.retune refused: both centres must be finite, with |fc|
            max(L - 1, 1) at most DBL_MAX / 8 on its axis; the object keeps the
            centres it had``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.dft import MatrixDFT
        >>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
        ...               fc_cols=0.2, df_cols=0.25, count_cols=1)
        >>> m.retune(0.3, 0.4)  # moves the centres; the kernels are not rebuilt

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the MatrixDFT has already been destroyed.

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

        Raises ``RuntimeError`` if the MatrixDFT has already been destroyed.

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
        ``RuntimeError`` if the MatrixDFT has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def ly(self) -> int:
        """Input length Ly of the object."""

    @property
    def lx(self) -> int:
        """Input length Lx of the object."""

    @property
    def count_rows(self) -> int:
        """Row-bin count R."""

    @property
    def count_cols(self) -> int:
        """Column-bin count C."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "MatrixDFT":
        """Enter a context manager, returning this object.

        Lets a MatrixDFT be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        MatrixDFT
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the MatrixDFT.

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

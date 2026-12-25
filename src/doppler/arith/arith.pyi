# arith/arith.pyi — type stubs for the arith C extension.
from typing import final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class AccQ15:
    """Allocate and initialise an AccQ15 accumulator. The accumulator starts at
    the supplied initial value and may be driven sample-by-sample (step), in
    bulk (steps), or via multiply-accumulate (madd). The internal register is a
    64-bit signed integer so it will not overflow in any realistic DSP
    workload.

    Parameters
    ----------
    acc : int, default 0
        acc state variable.

    Examples
    --------
    >>> from doppler.arith import AccQ15
    >>> obj = AccQ15(100)
    >>> obj.get_acc()
    100

    """

    def __init__(self, acc: int = 0) -> None: ...
    def reset(self) -> None:
        """Reset the accumulator to zero, mirroring the post-create state. Does
        not re-initialise to the constructor's acc value — always resets to
        zero, matching the default initial state for a clean sweep.

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> obj = AccQ15(0)
        >>> obj.step(42)
        >>> obj.reset()
        >>> obj.get()
        0

        """

    def step(self, x: int, /) -> None:
        """Accumulate one Q15 sample into the running total. The sample is
        sign-extended to 64 bits before addition, ensuring that negative
        samples subtract correctly from the accumulator without wrap.

        Parameters
        ----------
        x : int
            Q15 input sample (int16_t, range `[-32768, 32767]`).

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> obj = AccQ15(0)
        >>> obj.step(100)
        >>> obj.step(200)
        >>> obj.get()
        300

        """

    def steps(self, x: npt.NDArray[np.int16]) -> None:
        """Accumulate a contiguous block of Q15 samples. Equivalent to calling
        step() n times but faster for large arrays because the loop can be
        auto-vectorised by the compiler.

        Parameters
        ----------
        x : npt.NDArray[np.int16]
            Input.

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> import numpy as np
        >>> obj = AccQ15(0)
        >>> obj.steps(np.array([1, 2, 3, 4, 5], dtype=np.int16))
        >>> obj.get()
        15

        """

    def get(self) -> int:
        """Return the current accumulated value without resetting.

        Returns
        -------
        int
            Current accumulator value (int64_t).

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> import numpy as np
        >>> obj = AccQ15(0)
        >>> obj.steps(np.array([10, 20, 30], dtype=np.int16))
        >>> obj.get()
        60

        """

    def dump(self) -> int:
        """Return the accumulated value and reset to zero.

        Returns
        -------
        int
            Accumulator value before the reset (int64_t).

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> import numpy as np
        >>> obj = AccQ15(0)
        >>> obj.steps(np.array([1, 2, 3, 4, 5], dtype=np.int16))
        >>> obj.dump()
        15
        >>> obj.get()
        0

        """

    def madd(self, a: npt.NDArray[np.int16], b: npt.NDArray[np.int16]) -> None:
        """Multiply-accumulate: acc += sum(a[i] * b[i]) for i in [0, len(a)).
        Uses AVX2 when available.

        Parameters
        ----------
        a : npt.NDArray[np.int16]
            First input array (int16_t).
        b : npt.NDArray[np.int16]
            Second input array (int16_t); only the first min(a_len, b_len)
            elements of either array are used.

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> import numpy as np
        >>> obj = AccQ15(0)
        >>> a = np.array([100, 200, 300], dtype=np.int16)
        >>> b = np.array([10, 20, 30], dtype=np.int16)
        >>> obj.madd(a, b)
        >>> obj.get()
        14000

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the AccQ15 has already been destroyed.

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

        Raises ``RuntimeError`` if the AccQ15 has already been destroyed.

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
        ``RuntimeError`` if the AccQ15 has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """
    def get_acc(self) -> int:
        """Read the current accumulator value without modifying it. Use this
        when you need to snapshot the running total mid-stream and continue
        accumulating afterward.

        Returns
        -------
        int
            Current accumulator value (int64_t).

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> obj = AccQ15(0)
        >>> obj.step(100)
        >>> obj.get()
        100
        >>> obj.step(200)
        >>> obj.get()
        300

        """

    def set_acc(self, value: int, /) -> None:
        """Overwrite the accumulator with a new value. Useful for setting a
        bias before a new accumulation window, or for restoring a previously
        checkpointed value.

        Parameters
        ----------
        value : int
            Input.

        Examples
        --------
        >>> from doppler.arith import AccQ15
        >>> obj = AccQ15(0)
        >>> obj.set_acc(1000)
        >>> obj.get_acc()
        1000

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

    def __enter__(self) -> "AccQ15":
        """Enter a context manager, returning this object.

        Lets a AccQ15 be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        AccQ15
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the AccQ15.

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
class AccQ8:
    """Allocate and initialise an AccQ8 accumulator. The accumulator starts at
    the supplied initial value and accepts Q8 (int8_t) samples via step(),
    steps(), or madd(). The 32-bit internal register holds roughly 16 million
    max-magnitude samples; past int32 the signed overflow is undefined, so the
    caller must keep the sum in range.

    Parameters
    ----------
    acc : int, default 0
        acc state variable.

    Examples
    --------
    >>> from doppler.arith import AccQ8
    >>> obj = AccQ8(10)
    >>> obj.get_acc()
    10

    """

    def __init__(self, acc: int = 0) -> None: ...
    def reset(self) -> None:
        """Reset the accumulator to zero, mirroring the post-create state.
        Always resets to zero regardless of the original constructor value, so
        it is safe to call at the start of any new accumulation window.

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> obj = AccQ8(0)
        >>> obj.step(42)
        >>> obj.reset()
        >>> obj.get()
        0

        """

    def step(self, x: int, /) -> None:
        """Accumulate one Q8 sample into the running total. The sample is
        sign-extended to 32 bits before addition so negative samples correctly
        subtract from the accumulator.

        Parameters
        ----------
        x : int
            Q8 input sample (int8_t, range `[-128, 127]`).

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> obj = AccQ8(0)
        >>> obj.step(10)
        >>> obj.step(20)
        >>> obj.get()
        30

        """

    def steps(
        self,
        x: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    ) -> None:
        """Accumulate a contiguous block of Q8 samples. Equivalent to calling
        step() n times; the single loop is more amenable to auto-vectorisation
        than repeated method calls.

        Parameters
        ----------
        x : npt.NDArray[np.int8] | bytes | bytearray | memoryview
            Input.

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> import numpy as np
        >>> obj = AccQ8(0)
        >>> obj.steps(np.array([1, 2, 3, 4, 5], dtype=np.int8))
        >>> obj.get()
        15

        """

    def get(self) -> int:
        """Return the current accumulated value without resetting.

        Returns
        -------
        int
            Current accumulator value (int32_t).

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> import numpy as np
        >>> obj = AccQ8(0)
        >>> obj.steps(np.array([10, 20, 30], dtype=np.int8))
        >>> obj.get()
        60

        """

    def dump(self) -> int:
        """Return the accumulated value and reset to zero.

        Returns
        -------
        int
            Accumulator value before the reset (int32_t).

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> import numpy as np
        >>> obj = AccQ8(0)
        >>> obj.steps(np.array([1, 2, 3, 4, 5], dtype=np.int8))
        >>> obj.dump()
        15
        >>> obj.get()
        0

        """

    def madd(
        self,
        a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
        b: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    ) -> None:
        """Multiply-accumulate: acc += sum(a[i] * b[i]) for i in [0, len(a)).

        Parameters
        ----------
        a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
            First input array (int8_t).
        b : npt.NDArray[np.int8] | bytes | bytearray | memoryview
            Second input array (int8_t), same length as a.

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> import numpy as np
        >>> obj = AccQ8(0)
        >>> a = np.array([10, 20, 30], dtype=np.int8)
        >>> b = np.array([1, 2, 3], dtype=np.int8)
        >>> obj.madd(a, b)
        >>> obj.get()
        140

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the AccQ8 has already been destroyed.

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

        Raises ``RuntimeError`` if the AccQ8 has already been destroyed.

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
        ``RuntimeError`` if the AccQ8 has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """
    def get_acc(self) -> int:
        """Read the current accumulator value without modifying it. Permits
        repeated snapshots of the running sum mid-stream.

        Returns
        -------
        int
            Current accumulator value; the create() value before any step.

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> obj = AccQ8(0)
        >>> obj.step(10)
        >>> obj.get_acc()
        10

        """

    def set_acc(self, value: int, /) -> None:
        """Overwrite the accumulator with a new value. Useful for applying a
        bias before a new accumulation window, or for restoring a checkpointed
        accumulator state.

        Parameters
        ----------
        value : int
            Input.

        Examples
        --------
        >>> from doppler.arith import AccQ8
        >>> obj = AccQ8(0)
        >>> obj.set_acc(50)
        >>> obj.get_acc()
        50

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

    def __enter__(self) -> "AccQ8":
        """Enter a context manager, returning this object.

        Lets a AccQ8 be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        AccQ8
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the AccQ8.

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

def add_q15(
    a: npt.NDArray[np.int16],
    b: npt.NDArray[np.int16],
) -> NDArray[np.int16]:
    """Elementwise saturating two's complement add of two Q15 arrays. The
    shorter input sets the length.

    Parameters
    ----------
    a : npt.NDArray[np.int16]
        First input array (int16_t).
    b : npt.NDArray[np.int16]
        Second input array (int16_t).

    Returns
    -------
    NDArray[np.int16]
        Output.

    Examples
    --------
    >>> from doppler.arith import add_q15
    >>> import numpy as np
    >>> a = np.array([100, 20000, -20000], dtype=np.int16)
    >>> b = np.array([50,  20000, -20000], dtype=np.int16)
    >>> add_q15(a, b).tolist()
    [150, 32767, -32768]

    """

def sub_q15(
    a: npt.NDArray[np.int16],
    b: npt.NDArray[np.int16],
) -> NDArray[np.int16]:
    """Elementwise saturating two's complement subtract of two Q15 arrays. The
    shorter input sets the length.

    Parameters
    ----------
    a : npt.NDArray[np.int16]
        Minuend array (int16_t).
    b : npt.NDArray[np.int16]
        Subtrahend array (int16_t).

    Returns
    -------
    NDArray[np.int16]
        Output.

    Examples
    --------
    >>> from doppler.arith import sub_q15
    >>> import numpy as np
    >>> a = np.array([100,  0, -32768], dtype=np.int16)
    >>> b = np.array([50,   0,     10], dtype=np.int16)
    >>> sub_q15(a, b).tolist()
    [50, 0, -32768]

    """

def mul_q15(
    a: npt.NDArray[np.int16],
    b: npt.NDArray[np.int16],
) -> NDArray[np.int16]:
    """Elementwise Q15 multiply with round-half-up: out[i] =
    dp_sat16((a[i]*b[i] + 16384) >> 15). The shorter input sets the length.

    Parameters
    ----------
    a : npt.NDArray[np.int16]
        First input array (int16_t).
    b : npt.NDArray[np.int16]
        Second input array (int16_t).

    Returns
    -------
    NDArray[np.int16]
        Output.

    Examples
    --------
    >>> from doppler.arith import mul_q15
    >>> import numpy as np
    >>> a = np.array([16384, 16384, 32767], dtype=np.int16)
    >>> b = np.array([16384, -16384, 32767], dtype=np.int16)
    >>> mul_q15(a, b).tolist()
    [8192, -8192, 32766]

    """

def dot_q15(a: npt.NDArray[np.int16], b: npt.NDArray[np.int16]) -> int:
    """Inner product of two Q15 arrays. Returns the raw Q30 accumulation as
    int64_t. Shift right 15 to get a Q15 scalar.

    Parameters
    ----------
    a : npt.NDArray[np.int16]
        First input array (int16_t).
    b : npt.NDArray[np.int16]
        Second input array (int16_t), same length as a.

    Returns
    -------
    int
        Raw Q30 accumulation (int64_t).

    Examples
    --------
    >>> from doppler.arith import dot_q15
    >>> import numpy as np
    >>> a = np.array([100, 200, 300], dtype=np.int16)
    >>> b = np.array([1, 2, 3], dtype=np.int16)
    >>> dot_q15(a, b)
    1400

    """

def shl_q15(a: npt.NDArray[np.int16], n: int) -> NDArray[np.int16]:
    """Elementwise arithmetic left shift of a Q15 array with saturation.
    Equivalent to multiplying by 2^n in fixed-point.

    Parameters
    ----------
    a : npt.NDArray[np.int16]
        Input array (int16_t).
    n : int
        Shift count (non-negative integer).

    Returns
    -------
    NDArray[np.int16]
        Output.

    Examples
    --------
    >>> from doppler.arith import shl_q15
    >>> import numpy as np
    >>> a = np.array([8192, 16384, 20000], dtype=np.int16)
    >>> shl_q15(a, 1).tolist()
    [16384, 32767, 32767]

    """

def shr_q15(a: npt.NDArray[np.int16], n: int) -> NDArray[np.int16]:
    """Elementwise arithmetic right shift of a Q15 array with round-half-up.
    Equivalent to dividing by 2^n.

    Parameters
    ----------
    a : npt.NDArray[np.int16]
        Input array (int16_t).
    n : int
        Shift count (non-negative integer).

    Returns
    -------
    NDArray[np.int16]
        Output.

    Examples
    --------
    >>> from doppler.arith import shr_q15
    >>> import numpy as np
    >>> a = np.array([100, 101, 102, -100], dtype=np.int16)
    >>> shr_q15(a, 2).tolist()
    [25, 25, 26, -25]

    """

def add_q8(
    a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    b: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
) -> NDArray[np.int8]:
    """Elementwise saturating two's complement add of two Q8 arrays. The
    shorter input sets the length.

    Parameters
    ----------
    a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        First input array (int8_t).
    b : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Second input array (int8_t).

    Returns
    -------
    NDArray[np.int8]
        Output.

    Examples
    --------
    >>> from doppler.arith import add_q8
    >>> import numpy as np
    >>> a = np.array([50, 100, -100], dtype=np.int8)
    >>> b = np.array([50,  30,  -50], dtype=np.int8)
    >>> add_q8(a, b).tolist()
    [100, 127, -128]

    """

def sub_q8(
    a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    b: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
) -> NDArray[np.int8]:
    """Elementwise saturating two's complement subtract of two Q8 arrays. The
    shorter input sets the length.

    Parameters
    ----------
    a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Minuend array (int8_t).
    b : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Subtrahend array (int8_t).

    Returns
    -------
    NDArray[np.int8]
        Output.

    Examples
    --------
    >>> from doppler.arith import sub_q8
    >>> import numpy as np
    >>> a = np.array([50,   0, -128], dtype=np.int8)
    >>> b = np.array([30,   0,   10], dtype=np.int8)
    >>> sub_q8(a, b).tolist()
    [20, 0, -128]

    """

def mul_q8(
    a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    b: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
) -> NDArray[np.int8]:
    """Elementwise Q8 multiply with round-half-up: out[i] = dp_sat8((a[i]*b[i]
    + 64) >> 7). The shorter input sets the length.

    Parameters
    ----------
    a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        First input array (int8_t).
    b : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Second input array (int8_t).

    Returns
    -------
    NDArray[np.int8]
        Output.

    Examples
    --------
    >>> from doppler.arith import mul_q8
    >>> import numpy as np
    >>> a = np.array([64,  64, -64], dtype=np.int8)
    >>> b = np.array([64, -64,  64], dtype=np.int8)
    >>> mul_q8(a, b).tolist()
    [32, -32, -32]

    """

def dot_q8(
    a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    b: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
) -> int:
    """Inner product of two Q8 arrays. Returns the raw Q14 accumulation as
    int32_t.

    Parameters
    ----------
    a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        First input array (int8_t).
    b : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Second input array (int8_t), same length as a.

    Returns
    -------
    int
        Raw Q14 accumulation (int32_t).

    Examples
    --------
    >>> from doppler.arith import dot_q8
    >>> import numpy as np
    >>> a = np.array([10, 20, 30], dtype=np.int8)
    >>> b = np.array([1, 2, 3], dtype=np.int8)
    >>> dot_q8(a, b)
    140

    """

def shl_q8(
    a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    n: int,
) -> NDArray[np.int8]:
    """Elementwise arithmetic left shift of a Q8 array with saturation.

    Parameters
    ----------
    a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Input array (int8_t).
    n : int
        Shift count (non-negative integer).

    Returns
    -------
    NDArray[np.int8]
        Output.

    Examples
    --------
    >>> from doppler.arith import shl_q8
    >>> import numpy as np
    >>> a = np.array([10, 50, 64], dtype=np.int8)
    >>> shl_q8(a, 1).tolist()
    [20, 100, 127]

    """

def shr_q8(
    a: npt.NDArray[np.int8] | bytes | bytearray | memoryview,
    n: int,
) -> NDArray[np.int8]:
    """Elementwise arithmetic right shift of a Q8 array with round-half-up.

    Parameters
    ----------
    a : npt.NDArray[np.int8] | bytes | bytearray | memoryview
        Input array (int8_t).
    n : int
        Shift count (non-negative integer).

    Returns
    -------
    NDArray[np.int8]
        Output.

    Examples
    --------
    >>> from doppler.arith import shr_q8
    >>> import numpy as np
    >>> a = np.array([10, 11, 12, -10], dtype=np.int8)
    >>> shr_q8(a, 2).tolist()
    [3, 3, 3, -2]

    """

def shl_i64(a: npt.NDArray[np.int64], n: int) -> NDArray[np.int64]:
    """Elementwise logical left shift of an int64_t array. No saturation
    (caller ensures no overflow).

    Parameters
    ----------
    a : npt.NDArray[np.int64]
        Input array (int64_t).
    n : int
        Shift count (non-negative integer; >= 63 yields 0).

    Returns
    -------
    NDArray[np.int64]
        Output.

    Examples
    --------
    >>> from doppler.arith import shl_i64
    >>> import numpy as np
    >>> a = np.array([100, 200, -200], dtype=np.int64)
    >>> shl_i64(a, 3).tolist()
    [800, 1600, -1600]

    """

def shr_i64(a: npt.NDArray[np.int64], n: int) -> NDArray[np.int64]:
    """Elementwise arithmetic right shift of an int64_t array with
    round-half-up. Useful for normalising dot_q15 Q30 results back to Q15.

    Parameters
    ----------
    a : npt.NDArray[np.int64]
        Input array (int64_t).
    n : int
        Shift count (non-negative integer; >= 63 is clamped to 63).

    Returns
    -------
    NDArray[np.int64]
        Output.

    Examples
    --------
    >>> from doppler.arith import dot_q15, shr_i64
    >>> import numpy as np
    >>> raw = dot_q15(
    ...     np.array([16384, 16384], dtype=np.int16),
    ...     np.array([16384, 16384], dtype=np.int16),
    ... )
    >>> shr_i64(np.array([raw], dtype=np.int64), 15).tolist()
    [16384]

    """

def cmul_cf32(
    a: npt.NDArray[np.complex64],
    b: npt.NDArray[np.complex64],
) -> NDArray[np.complex64]:
    """Elementwise complex multiply, out[i] = a[i] * b[i], bit-identical at any
    length, offset or call site.

    Each element is computed the same way wherever it sits: the real part
    as fma(-ai, bi, ar * br) and the imaginary part as fma(ar, bi, ai * br)
    where fused multiply-add is an instruction (aarch64, or x86 built with
    FMA), and unfused, ar * br - ai * bi and ar * bi + ai * br, where it is
    not. The file is compiled without -ffast-math (cmul_cf32.c), so the
    compiler may vectorize the loop but may not change those operations. So
    splitting an array at any point, or multiplying in place rather than
    into a new buffer, gives the same bytes in one build: a stream's output
    does not depend on how it was chunked
    ([#2805](https://github.com/doppler-dsp/doppler/issues/2805)). Each
    part is within 2 u |a| |b| of the exact product, u the unit roundoff
    (2^-24 for cf32, 2^-53 for cf64): the bound for either form, and 1.94 u
    |a| |b| measured over 2^20 samples, a quarter of them near
    cancellation. A build with fused multiply-add and one without may
    differ in the last bits; no call within one build does. An inline `a[i]
    * b[i]` under this tree's -ffast-math promises neither: a compiler may
    round a vectorised body and its scalar tail differently. The waveform
    synth's carrier mix multiplies through it.

    Against the plain `out[i] = a[i] * b[i]` loop under the tree's flags,
    8192 samples take 1.00x to 1.02x as long, in place or not, cf32 or
    cf64, on aarch64 with GCC 15.2; `bench_arith_core`'s cmul rows print
    the ratios.

    Parameters
    ----------
    a : npt.NDArray[np.complex64]
        First input array.
    b : npt.NDArray[np.complex64]
        Second input array.

    Returns
    -------
    NDArray[np.complex64]
        Output.

    Examples
    --------
    >>> from doppler.arith import cmul_cf32
    >>> import numpy as np
    >>> a = np.array([1 + 1j, 2, 1j], dtype=np.complex64)
    >>> b = np.array([1 - 1j, 1j, 1j], dtype=np.complex64)
    >>> cmul_cf32(a, b).tolist()
    [(2+0j), 2j, (-1+0j)]

    """

def cmul_cf64(
    a: npt.NDArray[np.complex128],
    b: npt.NDArray[np.complex128],
) -> NDArray[np.complex128]:
    """Elementwise complex multiply at double precision, out[i] = a[i] * b[i],
    bit-identical at any length, offset or call site.

    The same operations, the same speed and the same rules as
    dp_cmul_cf32() (cmul_cf64.c): an element's bits do not depend on where
    it sits or which call made it, in one build.

    Parameters
    ----------
    a : npt.NDArray[np.complex128]
        First input array.
    b : npt.NDArray[np.complex128]
        Second input array.

    Returns
    -------
    NDArray[np.complex128]
        Output.

    Examples
    --------
    #include <complex.h>
    #include "doppler/arith/arith_core.h"
    int main(void) {
      double _Complex x[3] = { 1 + 1 * I, 2, 1 * I };
      double _Complex w[3] = { 1 - 1 * I, 1 * I, 1 * I };
      dp_cmul_cf64(x, 3, w, 3, x);   // in place
      return !(creal(x[0]) == 2.0 && cimag(x[1]) == 2.0);
    }
    >>> from doppler.arith import cmul_cf64
    >>> import numpy as np
    >>> a = np.array([1 + 1j, 2, 1j], dtype=np.complex128)
    >>> b = np.array([1 - 1j, 1j, 1j], dtype=np.complex128)
    >>> cmul_cf64(a, b).tolist()
    [(2+0j), 2j, (-1+0j)]

    """

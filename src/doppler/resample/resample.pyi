# resample/resample.pyi — type stubs for the resample C extension.
from typing import Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class Resampler:
    """Create a Resampler over an optional bank and an optional second bank:
    the constructor Python's `Resampler(rate, bank, dbank)` calls, each absent
    array arriving as NULL. Without a bank it reads the built-in Kaiser one,
    which is computed once, by the first Resampler built that way, and shared
    by every later one in the same program, shared library or Python extension
    module: creating another designs no filter, and the first may come from
    several threads at once. A bank passed in is copied, so changing the array
    afterwards changes nothing.

    bank NULL is dp_Resampler_create()'s bank; otherwise it is
    dp_Resampler_create_custom()'s copy. dbank, when given, is attached as the
    second bank (dp_resamp_set_dbank()), read beside the first at the same arm
    by dp_Resampler_execute_ctrl_pair(), so its shape must be the bank's: the
    built-in one's (4096 x 19) when bank is NULL.

    Parameters
    ----------
    rate : float, default 1.0
        As dp_Resampler_create().
    bank : NDArray[np.float32], default None
        Optional polyphase bank: a 2-D float32 array of shape (num_phases,
        num_taps), num_phases a power of two. Omit for the built-in 4096x19
        Kaiser bank.
    dbank : NDArray[np.float32], default None
        Optional second bank, of the bank's shape (the built-in bank's 4096x19
        when bank is omitted): read beside it at the same arm by
        execute_ctrl_pair(). The derivative-bank timing detector's derivative
        arm (docs/design/ratesync-timing.md section 9.1).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Resampler: invalid
        parameter (need rate finite and > 0; a bank of num_phases a power of
        two <= 2^32, num_taps >= 1; a dbank of the bank's shape)``.

    Examples
    --------
    >>> from doppler.resample import Resampler
    >>> import numpy as np
    >>> b = np.ones((4, 3), np.float32)
    >>> Resampler(rate=1.0, bank=b, dbank=2 * b).num_phases
    4

    """

    def __init__(
        self,
        rate: float = 1.0,
        bank: npt.NDArray[np.float32] | None = None,
        dbank: npt.NDArray[np.float32] | None = None,
    ) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Resample a block of CF32 samples at the fixed base rate. Uses the
        dual-mode polyphase engine: output-driven for rate >= 1
        (interpolation), input-driven transposed-form for rate < 1
        (decimation). State carries over between calls, so contiguous blocks
        produce the same result as one large block.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input samples.
        out : npt.NDArray[np.complex64] | None
            Output buffer; dp_Resampler_execute_max_out() samples hold the
            whole block's output.

        Returns
        -------
        NDArray[np.complex64]
            CF32 output array; length is approximately x_len * rate, capped at
            max_out. A full out stops the call with input unread, never
            dropped: dp_Resampler_get_consumed() (Python: `consumed`) says
            where to resume.

        Examples
        --------
        >>> from doppler.resample import Resampler
        >>> import numpy as np
        >>> r = Resampler(rate=2.0)
        >>> y = r.execute(np.zeros(128, dtype=np.complex64))
        >>> y.shape, y.dtype
        ((256,), dtype('complex64'))

        """

    def execute_max_out(self, x_len: int, /) -> int:
        """Samples to allocate for one execute() of x_len inputs.

        With this much room a call takes the whole block. A buffer sized once
        serves every block up to that length, whatever came before it, until
        the rate changes.

        Parameters
        ----------
        x_len : int
            Input samples of the longest block.

        Returns
        -------
        int
            Output capacity in samples, at most one more than a block can
            write; 0 for an empty block.

        Examples
        --------
        >>> from doppler.resample import Resampler
        >>> Resampler(rate=2.0).execute_max_out(1000)
        2000

        """

    def execute_ctrl(
        self,
        x: npt.NDArray[np.complex64],
        ctrl: npt.NDArray[np.float64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Resample with per-sample additive rate deviations. Effective rate
        for sample i is base_rate + `ctrl[i]`. Uses a unified double-precision
        accumulator that handles both interpolation and decimation in a single
        code path — suitable for Doppler-shift simulation and fractional-sample
        timing correction. ctrl and x must have the same length.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input samples.
        ctrl : npt.NDArray[np.float64]
            Real float64 array, same length as x; the per-sample rate addend.
            Anything numpy can safely widen to float64 is accepted (float32, a
            plain list); a complex array is refused rather than truncated.
        out : npt.NDArray[np.complex64] | None
            Output buffer of max_out samples;
            dp_Resampler_execute_ctrl_max_out() holds the block.

        Returns
        -------
        NDArray[np.complex64]
            CF32 output array; length depends on accumulated rate deviations,
            capped at max_out. In C, the count written (>= 0), or
            DP_ERR_INVALID (negative) when ctrl_len is shorter than x_len:
            nothing is written. 0 stays a valid, empty result, so the sign
            alone tells a refusal from it (doppler#1869). A full out stops the
            call with input unread, never dropped: dp_Resampler_get_consumed()
            (Python: `consumed`) says where to resume.

        Raises
        ------
        ValueError
            If the C call returns a negative value. The exception message is
            ``ctrl must be at least as long as x``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> from doppler.resample import Resampler
        >>> import numpy as np
        >>> r = Resampler(rate=1.0)
        >>> x = np.zeros(64, dtype=np.complex64)
        >>> ctrl = np.zeros(64)
        >>> y = r.execute_ctrl(x, ctrl)
        >>> y.shape, y.dtype
        ((64,), dtype('complex64'))

        """

    def execute_ctrl_max_out(
        self,
        x_len: int,
        ctrl: npt.NDArray[np.float64],
    ) -> int:
        """Output samples dp_Resampler_execute_ctrl() needs room for to take
        this block.

        Enough, not the count: it is the room for x_len samples that all have
        the block's largest control. One high control in a block asks for room
        at that rate for the whole of it, and an output buffer has to be that
        long. Ask again for each block.

        Parameters
        ----------
        x_len : int
            Input samples of the block.
        ctrl : npt.NDArray[np.float64]
            The block's rate deviations, one a sample.

        Returns
        -------
        int
            Output capacity in samples; 0 for an empty block.
        """

    def execute_ctrl_pair(
        self,
        x: npt.NDArray[np.complex64],
        ctrl: npt.NDArray[np.float64],
    ) -> tuple[NDArray[np.complex64], NDArray[np.complex64], NDArray[np.uint32]]:
        """dp_Resampler_execute_ctrl(), also returning each output's
        second-bank value and the arm both were read at
        (dp_resamp_execute_ctrl_pair()).

        The output is dp_Resampler_execute_ctrl()'s from the same state and
        input, to a T-tap dot product's rounding (T * FLT_EPSILON * the arm's
        sum of |taps| * max |x|): both run one body, but -O3 with fast math
        reassociates each inlined copy's reduction in its own order (measured
        at 1 float32 ULP). Beside it, the second bank's value at the same arm
        over the same delay line (0 with no second bank), and the arm's index.
        What the derivative-bank timing detector reads
        (docs/design/ratesync-timing.md §9.1).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input CF32 samples.
        ctrl : npt.NDArray[np.float64]
            Rate deviations, parallel to x.

        Returns
        -------
        tuple[NDArray[np.complex64], NDArray[np.complex64], NDArray[np.uint32]]
            The count written, or DP_ERR_INVALID (negative) when ctrl_len is
            shorter than x_len, as dp_Resampler_execute_ctrl().

        Raises
        ------
        ValueError
            If the C call returns a negative value. The exception message is
            ``ctrl must be at least as long as x``, with the return code
            appended (gh-869).

        Examples
        --------
        >>> from doppler.resample import Resampler
        >>> import numpy as np
        >>> r = Resampler(rate=1.0)
        >>> y, dy, arm = r.execute_ctrl_pair(np.ones(64, np.complex64),
        ...                                  np.zeros(64))
        >>> y.shape == dy.shape == arm.shape, float(abs(dy).max())
        (True, 0.0)

        """

    def reset(self) -> None:
        """Zero the delay line and phase accumulator. Rate and polyphase bank
        are preserved so the resampler can be resumed at the same ratio.
        Zeroing state eliminates transient artefacts when starting a new signal
        burst. The control accumulator read by dp_Resampler_get_ctrl_acc()
        returns to 0.0 as well.

        Examples
        --------
        >>> from doppler.resample import Resampler
        >>> import numpy as np
        >>> r = Resampler(rate=2.0)
        >>> _ = r.execute(np.ones(64, dtype=np.complex64))
        >>> r.reset()
        >>> r.rate
        2.0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Resampler has already been destroyed.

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

        Raises ``RuntimeError`` if the Resampler has already been destroyed.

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
        ``RuntimeError`` if the Resampler has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def rate(self) -> float:
        """Get / set the output-to-input sample rate ratio. The setter
        recomputes the phase increment immediately. On the same side of 1.0 the
        delay line and phase accumulator are preserved, so in-stream rate
        changes are glitch-free. Crossing 1.0 switches the engine between its
        interpolation and decimation modes (the doctest below goes 0.5 -> 1.5);
        the mode taking over was never advanced, so the crossing resets the
        state as reset() does, and the output from there on is what a fresh
        Resampler at the new rate gives. A rate that is not finite and > 0
        raises ValueError and leaves the rate as it was.

        Raises
        ------
        ValueError
            On assignment, if ``dp_Resampler_set_rate`` refuses the value by
            returning non-zero. The exception message is ``Resampler: rate must
            be finite and > 0``, with the return code appended.
        """
    @rate.setter
    def rate(self, value: float) -> None: ...
    @property
    def ctrl_acc(self) -> float:
        """The control accumulator's fractional phase, in [0, 1)."""

    @property
    def consumed(self) -> int:
        """Input samples the last execute() or execute_ctrl() took."""

    @property
    def num_phases(self) -> int:
        """Number of polyphase branches in the filter bank. Always a power of
        two. The built-in bank has 4096 phases giving sub-sample timing
        resolution of 1/4096 of an input sample period.
        """

    @property
    def num_taps(self) -> int:
        """Taps per polyphase branch. Total prototype filter length is
        num_phases * num_taps - 1. The built-in bank uses 19 taps per
        branch.
        """

    @property
    def actual_rate(self) -> float:
        """The output-to-input rate execute() really runs at
        (dp_resamp_get_actual_rate()).
        """

    @property
    def delay(self) -> float:
        """Group delay of the interpolator, in input samples: the delay of
        execute_ctrl() at every rate, and of execute() at rate >= 1.
        """

    @property
    def execute_delay(self) -> float:
        """Group delay of execute(), in input samples, on the path its rate
        runs (dp_resamp_get_execute_delay()).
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

    def __enter__(self) -> "Resampler":
        """Enter a context manager, returning this object.

        Lets a Resampler be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Resampler
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Resampler.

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
class HalfbandDecimator:
    """Create a HalfbandDecimator with caller-supplied FIR taps. Implements a
    2:1 polyphase halfband decimator over CF32 IQ. The caller provides the FIR
    branch coefficient array h; use ``doppler.resample.kaiser_num_taps(2,
    atten, pb, sb)`` to size it and scipy or the built-in bank helper to design
    the prototype. Output length is approximately x_len / 2 per execute() call.

    Parameters
    ----------
    h : NDArray[np.float32]
        Float32 FIR branch coefficients (the branch of the halfband prototype
        with more than one nonzero tap, not the whole prototype). Must be
        symmetric, `h[k] == h[h_len-1-k]`: only the first h_len/2 are read, and
        for odd h_len the centre tap is ignored in favor of the fixed 0.5 delay
        branch. Copied and scaled by 0.5; must be non-NULL.

    Examples
    --------
    >>> from doppler.resample import HalfbandDecimator
    >>> import numpy as np
    >>> h = np.array([0.0625, 0.25, 0.375, 0.25, 0.0625],
    ...              dtype=np.float32)
    >>> hb = HalfbandDecimator(h=h)
    >>> hb.num_taps, hb.rate
    (5, 0.5)

    """

    def __init__(self, h: npt.NDArray[np.float32]) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Decimate x by 2 using the polyphase halfband FIR filter. Each (even,
        odd) input pair yields one output: one phase runs through the symmetric
        FIR branch and the other through a pure delay weighted 0.5. State
        persists between calls: a sample left unpaired at the end of a block
        (counting one held from the previous call) is held for the next, so
        contiguous blocks give identical output to one large block.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input array. A sample left unpaired at the end is held for the
            next call.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least (x_len + 1) / 2 samples, which is
            dp_HalfbandDecimator_execute_max_out(). Python refuses a shorter
            `out=`. In C a shorter one drops nothing: the call stops at a pair
            boundary and dp_hbdecim_consumed() says how much input it took.

        Returns
        -------
        NDArray[np.complex64]
            Number of CF32 samples written to out: min((x_len + held) / 2,
            max_out), where held is 1 if a trailing sample was carried in from
            the previous call. 0 if x_len or max_out is 0.

        Examples
        --------
        >>> from doppler.resample import HalfbandDecimator
        >>> import numpy as np
        >>> h = np.array([0.0625, 0.25, 0.375, 0.25, 0.0625],
        ...              dtype=np.float32)
        >>> hb = HalfbandDecimator(h=h)
        >>> y = hb.execute(np.zeros(100, dtype=np.complex64))
        >>> y.shape, y.dtype
        ((50,), dtype('complex64'))

        """

    def execute_max_out(self, x_len: int, /) -> int:
        """The most outputs one dp_HalfbandDecimator_execute() call over x_len
        inputs can write: `(x_len + 1) / 2`.

        A 2:1 decimator emits one output per input pair, and at most one sample
        is held over from the previous call, so `(x_len + held) / 2` never
        exceeds this. It is a true per-call bound, which is what lets the
        binding accept an `out=` of `len(x) // 2 + 1` and allocate no more than
        that when it sizes the output itself (doppler#2644; this used to return
        a fixed 32768, which the binding then demanded of every `out=`).

        Parameters
        ----------
        x_len : int
            Number of inputs the call will be given.

        Returns
        -------
        int
            `(x_len + 1) / 2`; 0 for an empty call.
        """

    def reset(self) -> None:
        """Zero all delay lines. Coefficients and num_taps preserved. Call
        between signal bursts to suppress transient ringing from prior filter
        state. The next execute() after reset produces the same output as a
        freshly created decimator fed the same input. Any sample held for the
        next call is dropped too.

        Examples
        --------
        >>> from doppler.resample import HalfbandDecimator
        >>> import numpy as np
        >>> h = np.array([0.0625, 0.25, 0.375, 0.25, 0.0625],
        ...              dtype=np.float32)
        >>> hb = HalfbandDecimator(h=h)
        >>> _ = hb.execute(np.ones(64, dtype=np.complex64))
        >>> hb.reset()
        >>> hb.num_taps
        5

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the HalfbandDecimator has already been
        destroyed.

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

        Raises ``RuntimeError`` if the HalfbandDecimator has already been
        destroyed.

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
        ``RuntimeError`` if the HalfbandDecimator has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def rate(self) -> float:
        """Fixed decimation rate — always 0.5. The halfband decimator is
        structurally 2:1; this property exists for API parity with Resampler
        and RateConverter.
        """

    @property
    def num_taps(self) -> int:
        """Number of FIR branch taps as passed to create. The pure-delay branch
        has no taps; only the FIR branch has length num_taps (it runs on the
        even-indexed inputs when num_taps is even, the odd-indexed ones when it
        is odd). The total prototype length is 2 * num_taps - 1.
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

    def __enter__(self) -> "HalfbandDecimator":
        """Enter a context manager, returning this object.

        Lets a HalfbandDecimator be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        HalfbandDecimator
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the HalfbandDecimator.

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
class HalfbandDecimatorR2C:
    """Create a real-input halfband decimator with caller-supplied FIR taps.
    Implements a 2:1 polyphase halfband decimator from real F32 at fs to CF32
    at fs/2, with an embedded fs/4 shift: a tone at f_in leaves at f_in - fs/4
    (input-normalised 0.25 lands at DC). The FIR branch is the same one
    HalfbandDecimator takes; size it with ``doppler.resample.kaiser_num_taps(2,
    atten, pb, sb)``.

    Parameters
    ----------
    h : NDArray[np.float32]
        Float32 FIR branch coefficients (the branch of the halfband prototype
        with more than one nonzero tap, not the whole prototype). Copied; must
        be non-NULL.

    Examples
    --------
    >>> from doppler.resample import HalfbandDecimatorR2C
    >>> import numpy as np
    >>> h = np.array([0.0625, 0.25, 0.375, 0.25, 0.0625],
    ...              dtype=np.float32)
    >>> hb = HalfbandDecimatorR2C(h=h)
    >>> hb.num_taps, hb.rate
    (5, 0.5)

    """

    def __init__(self, h: npt.NDArray[np.float32]) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Decimate real x by 2 to CF32, shifting fs/4 to DC. Each (even, odd)
        input pair yields one complex output. State persists between calls: a
        sample left unpaired at the end of a block (counting one held from the
        previous call) is held for the next, so contiguous blocks give
        identical output to one large block.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real F32 input array.
        out : npt.NDArray[np.complex64] | None
            CF32 output buffer; must hold at least (x_len + 1) / 2 samples,
            which is dp_HalfbandDecimatorR2C_execute_max_out(). Python refuses
            a shorter `out=`. In C a shorter one drops nothing: the call stops
            at a pair boundary and dp_hbdecim_r2c_consumed() says how much
            input it took.

        Returns
        -------
        NDArray[np.complex64]
            Number of CF32 samples written to out: min((x_len + held) / 2,
            max_out). 0 if x_len or max_out is 0.

        Examples
        --------
        >>> from doppler.resample import HalfbandDecimatorR2C
        >>> import numpy as np
        >>> h = np.array([0.0625, 0.25, 0.375, 0.25, 0.0625],
        ...              dtype=np.float32)
        >>> hb = HalfbandDecimatorR2C(h=h)
        >>> y = hb.execute(np.zeros(100, dtype=np.float32))
        >>> y.shape, y.dtype
        ((50,), dtype('complex64'))

        """

    def execute_max_out(self, x_len: int, /) -> int:
        """The most outputs one dp_HalfbandDecimatorR2C_execute() call over
        x_len inputs can write: `(x_len + 1) / 2`.

        One output per input pair, and at most one sample held over from the
        previous call, so `(x_len + held) / 2` never exceeds this.

        Parameters
        ----------
        x_len : int
            Number of inputs the call will be given.

        Returns
        -------
        int
            `(x_len + 1) / 2`; 0 for an empty call.
        """

    def reset(self) -> None:
        """Zero the delay lines and the fs/4 phase. Coefficients and num_taps
        preserved. The next execute() after reset produces the same output as a
        freshly created decimator fed the same input. Any sample held for the
        next call is dropped too.

        Examples
        --------
        >>> from doppler.resample import HalfbandDecimatorR2C
        >>> import numpy as np
        >>> h = np.array([0.0625, 0.25, 0.375, 0.25, 0.0625],
        ...              dtype=np.float32)
        >>> hb = HalfbandDecimatorR2C(h=h)
        >>> x = np.ones(64, dtype=np.float32)
        >>> a = hb.execute(x)
        >>> hb.reset()
        >>> bool(np.array_equal(hb.execute(x), a))
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the HalfbandDecimatorR2C has already been
        destroyed.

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

        Raises ``RuntimeError`` if the HalfbandDecimatorR2C has already been
        destroyed.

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
        ``RuntimeError`` if the HalfbandDecimatorR2C has already been
        destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def rate(self) -> float:
        """Fixed decimation rate — always 0.5."""

    @property
    def num_taps(self) -> int:
        """Number of FIR branch taps as passed to create."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "HalfbandDecimatorR2C":
        """Enter a context manager, returning this object.

        Lets a HalfbandDecimatorR2C be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        HalfbandDecimatorR2C
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the HalfbandDecimatorR2C.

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
class CIC:
    """Create a CIC decimation filter of DP_CIC_N stages. Allocates the state
    struct on the heap and pre-computes the normalisation right-shift (DP_CIC_N
    * log2(R) bits). All integrator and comb accumulators are zeroed; the first
    output arrives after R input samples. Returns NULL for invalid R or OOM.
    The filter is built at DP_CIC_PRECISION_DEFAULT with that precision's
    headroom, so its input is bounded at DP_CIC_PAPR_WIDE
    (dp_cic_set_precision(), dp_cic_set_headroom_bits()). A component at or
    beyond it is clipped at the boundary before any filtering; the sample
    stream gives no sign of it, so check the sticky clipped flag. Unlike
    doppler's floating-point blocks this one is not scale-free -- scale the
    input into range first.

    Parameters
    ----------
    R : int, default 16
        Decimation ratio. Must be a power of two from 2 to DP_CIC_R_MAX.
        Returns NULL for R=0, non-power-of-two, or a ratio above that cap.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``CIC: R must be a
        power of two from 2 to 2048; for any other ratio use RateConverter``.

    Examples
    --------
    >>> from doppler.resample import CIC
    >>> cic = CIC(R=16)
    >>> cic.R, cic.shift
    (16, 16)

    """

    def __init__(self, R: int = 16) -> None: ...
    def reset(self) -> None:
        """Zero all integrator and comb accumulators; preserve R and shift. The
        first output sample after reset arrives after R more input samples,
        matching post-create behaviour. Use between signal bursts to eliminate
        transient artefacts caused by residual pipeline state. Also clears the
        sticky clipped flag.

        Examples
        --------
        >>> from doppler.resample import CIC
        >>> cic = CIC(R=16)
        >>> cic.reset()
        >>> cic.R
        16

        """

    def reconfigure(self, R: int) -> None:
        """Change the decimation ratio in place and reset all filter state.
        Recomputes the normalisation shift (DP_CIC_N * log2(R)) and zeros all
        accumulators so the filter behaves exactly like a freshly created one
        with the new R. Silently ignores R values that are not a power-of-two
        in `[2, 2048]` (`DP_CIC_R_MAX`) — the state is left unchanged in that
        case.

        Parameters
        ----------
        R : int
            New decimation ratio. Same constraints as dp_cic_create().

        Examples
        --------
        >>> from doppler.resample import CIC
        >>> cic = CIC(R=4)
        >>> cic.reconfigure(8)
        >>> cic.R, cic.shift
        (8, 12)

        """

    def decimate(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Decimate a block of CF32 samples through the CIC pipeline. Each
        sample is converted to the filter's integer word (dp_cic_get_bits()),
        pushed through DP_CIC_N integrators (unsigned wrapping), and when the
        phase counter reaches R the integrated value is passed through DP_CIC_N
        one-sample combs and converted back to CF32. State persists between
        calls. A fresh or reset filter starts from silence: its first DP_CIC_N
        - 1 outputs are the filter filling with the input, and silence in gives
        exact zeros out from the first one. Feeding blocks that are multiples
        of R gives predictable output counts (exactly n_in/R samples per
        block).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input block, inside the full scale (clipped otherwise).
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least max_out elements.

        Returns
        -------
        NDArray[np.complex64]
            Number of CF32 samples written to out: min(floor((phase + n_in) /
            R), max_out), where phase is the input count carried from the
            previous call.

        Notes
        -----
        **Input amplitude is bounded** by dp_cic_get_full_scale(), 4.0 as
        built: a component scaled past the word's top, or below its bottom, is
        clipped at the boundary before filtering; the sample stream gives no
        sign of it, so check the sticky clipped flag. Scale the input into
        range first; see the file header.

        Examples
        --------
        >>> from doppler.resample import CIC
        >>> import numpy as np
        >>> cic = CIC(R=16)
        >>> y = cic.decimate(np.zeros(64, dtype=np.complex64))
        >>> y.tolist(), y.dtype                 # silence in, zeros from the first
        ([0j, 0j, 0j, 0j], dtype('complex64'))
        >>> ones = cic.decimate(np.ones(96, dtype=np.complex64))
        >>> [round(float(v.real), 3) for v in ones]  # then the filter fills
        [0.059, 0.562, 0.972, 1.0, 1.0, 1.0]

        """

    def decimate_max_out(self) -> int:
        """Upper bound on decimate output — returns 0 (lazy-alloc signal).

        The Python extension allocates n_in elements on the first call. Since
        n_in >= ceil(n_in/R) = n_out for all R >= 1, the buffer is always large
        enough as long as block size stays consistent.

        Returns
        -------
        int
            Always 0, meaning "no fixed cap": size the output to the input
            length.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the CIC has already been destroyed.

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

        Raises ``RuntimeError`` if the CIC has already been destroyed.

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
        ``RuntimeError`` if the CIC has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def R(self) -> int:
        """Decimation ratio, a power of two in `[2, DP_CIC_R_MAX]`; config, set
        by create and dp_cic_reconfigure().
        """

    @property
    def shift(self) -> int:
        """Normalizing right-shift in bits, `DP_CIC_N * log2(R)`; derived from
        R.
        """

    @property
    def precision(self) -> int:
        """The input word the filter is built for: 16 (a 16-bit word, full
        scale 2.0: the filter as it was before it had a precision), 32 (a
        32-bit word, or the widest the register has left past R = 256) or 64
        (the widest the register has left, the default); 32 and 64 start with
        full scale 4.0. Setting it sets that precision's headroom and resets
        the filter. Raises ValueError, changing nothing, for any other value.

        Raises
        ------
        ValueError
            On assignment, if ``dp_cic_set_precision`` refuses the value by
            returning non-zero. The exception message is ``CIC: precision is
            16, 32 or 64``, with the return code appended.
        """
    @precision.setter
    def precision(self, value: int) -> None: ...
    @property
    def headroom_bits(self) -> int:
        """Bits of the input word above unit amplitude: full scale is
        2**headroom_bits. The rest of the word is precision, so each bit of
        headroom doubles `step`. Setting `precision` puts it back to that
        precision's own (1 at 16, 2 at 32 and 64). Setting it resets the
        filter. Raises ValueError, changing nothing, outside 0 to
        DP_CIC_HEADROOM_BITS_MAX.

        Raises
        ------
        ValueError
            On assignment, if ``dp_cic_set_headroom_bits`` refuses the value by
            returning non-zero. The exception message is ``CIC: headroom_bits
            is outside what dp_cic_headroom_bits_ok() accepts (0 to
            DP_CIC_HEADROOM_BITS_MAX)``, with the return code appended.
        """
    @headroom_bits.setter
    def headroom_bits(self, value: int) -> None: ...
    @property
    def bits(self) -> int:
        """The input word's width in bits, sign included: the precision, or 64
        - 4*log2(R) when the register has less than that left.
        """

    @property
    def full_scale(self) -> float:
        """The input bound, 2**headroom_bits: a component at or beyond it is
        clipped.
        """

    @property
    def step(self) -> float:
        """The input's step: a component smaller than this reads zero.
        full_scale / 2**(bits - 1).
        """

    @property
    def clipped(self) -> bool:
        """True if any input component has reached the bound (`full_scale`)
        since the last reset(). Sticky, and free to read: the CIC's boundary
        comparisons run on every sample anyway, so it records something the
        sample stream cannot tell you -- a clipped stream still looks entirely
        plausible (finite, no NaN, merely distorted), so this flag is the only
        reliable check.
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

    def __enter__(self) -> "CIC":
        """Enter a context manager, returning this object.

        Lets a CIC be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        CIC
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the CIC.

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
class RateConverter:
    """Create a rate converter for the given output/input rate ratio. Selects
    the cheapest cascade of CIC, HalfbandDecimator, and/or polyphase Resampler
    stages at construction time (see file header for the selection table).
    Setting compensate=1 appends a closed-form Molnar-Vucic CIC
    droop-compensating FIR after any CIC stage, which improves passband
    flatness at the cost of one extra FIR stage. Threads: execute(),
    execute_ctrl() and execute_ctrl_push() release the Python GIL, so
    independent instances run in parallel from Python threads. One instance is
    NOT safe to share between threads: two concurrent calls on it race on its
    filter state. Use one instance per thread (just-makeit#3073 tracks refusing
    a concurrent call instead).

    Parameters
    ----------
    rate : float, default 1.0
        Output-to-input sample rate ratio: finite and > 0
        (dp_resamp_rate_ok()).
    compensate : int, default 0
        Non-zero to append a CIC passband-droop compensating FIR after any CIC
        stage. Its design band and residual are in dp_ciccompmf().

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``RateConverter:
        invalid parameter (need rate > 0, 0 <= beta <= 1, span >= 1, pulse_sps
        > 0, num_phases a power of two in [2, 2^32])``.

    Examples
    --------
    >>> from doppler.resample import RateConverter
    >>> rc = RateConverter(rate=0.5, compensate=0)
    >>> rc.rate
    0.5

    """

    def __init__(self, rate: float = 1.0, compensate: int = 0) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Convert a block of CF32 samples through the cascade. Passes input
        through each stage in order, ping-ponging between two intermediate
        buffers. State persists between calls, so contiguous calls on
        sequential blocks give the same result as one large call. Output length
        is approximately n_in * rate.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input block.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least max_out samples.

        Returns
        -------
        NDArray[np.complex64]
            CF32 output array; length is approximately n_in * rate.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> import numpy as np
        >>> rc = RateConverter(rate=0.5, compensate=0)
        >>> y = rc.execute(np.zeros(1024, dtype=np.complex64))
        >>> y.shape, y.dtype
        ((512,), dtype('complex64'))

        """

    def execute_max_out(self, x_len: int, /) -> int:
        """Samples to allocate for one execute() of x_len inputs.

        With this much room a call converts the whole block; with less, the
        rest of the block's output is lost. A buffer sized once serves every
        block up to that length until the rate changes. On a matched converter,
        ask again after a steered call: it can leave a sample whose output the
        next block gives. It is counted through the stages the converter runs.

        Parameters
        ----------
        x_len : int
            Input samples of the longest block.

        Returns
        -------
        int
            Output capacity in samples; 0 for an empty block.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> RateConverter(rate=2.0).execute_max_out(1000)
        2000

        """

    def execute_ctrl(
        self,
        x: npt.NDArray[np.complex64],
        ctrl: float,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Convert a block, steering the cascade's fractional stage by ctrl.

        The control-port form of dp_RateConverter_execute(): the fixed integer
        stages (HalfbandDecimator / CIC) run unchanged, and the scalar rate
        deviation ctrl is forwarded to the **terminal polyphase Resampler
        stage's** accumulator (via dp_resamp_execute_ctrl_push) — so its
        effective rate becomes `stage_rate + ctrl` for this call. This exposes
        the fractional tail's control port that dp_RateConverter_execute()
        hides: a timing/rate-tracking loop can decimate a high input rate
        cheaply through the HB/CIC stages and then arbitrary-rate +
        strobe-align in the last stage, updating ctrl per block.

        `ctrl` is referenced to the terminal stage's (post-decimation) rate,
        not the overall rate. It is meaningful only when the cascade actually
        ends in a Resampler stage; a pure integer HB/CIC cascade has no
        fractional stage to steer, so this **falls through to
        dp_RateConverter_execute()** (ctrl ignored).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input block.
        ctrl : float
            Rate deviation added to the terminal Resampler stage's rate.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least max_out samples.

        Returns
        -------
        NDArray[np.complex64]
            CF32 output array; length tracks the accumulated effective rate.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> import numpy as np
        >>> rc = RateConverter(rate=0.8, compensate=0)  # -> Resampler(0.8)
        >>> x = np.ones(1000, dtype=np.complex64)
        >>> rc.execute_ctrl(x, 0.0).shape[0]    # base rate: 1000 -> 800
        800
        >>> rc2 = RateConverter(rate=0.8, compensate=0)
        >>> rc2.execute_ctrl(x, 0.05).shape[0]  # +ctrl speeds the tail up
        851

        """

    def execute_ctrl_max_out(self, x_len: int, ctrl: float) -> int:
        """Output samples dp_RateConverter_execute_ctrl() needs room for to
        take a whole block.

        dp_RateConverter_execute_max_out() for the steered call: it serves
        every block up to x_len at this rate and ctrl. On a matched converter,
        ask again after a call with another control: it can leave a sample
        whose output the next block gives.

        Parameters
        ----------
        x_len : int
            Input samples of the longest block.
        ctrl : float
            The rate deviation the block gets.

        Returns
        -------
        int
            Output capacity in samples; 0 for an empty block.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> RateConverter(rate=2.0).execute_ctrl_max_out(1000, 2.0)
        4000

        """

    def execute_ctrl_push(
        self,
        x: complex,
        ctrl: float,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Push ONE input sample; emit whatever outputs it completes.

        The per-input streaming form of dp_RateConverter_execute_ctrl(), and
        the only form a closed loop can use: a block call must know its whole
        `ctrl` history up front, whereas a timing loop computes each correction
        *from* the outputs already emitted. Feeding a stream one sample at a
        time through this reproduces dp_RateConverter_execute_ctrl() on the
        same block bit-for-bit when ctrl is held constant (the cascade is
        block-boundary invariant), so the cheap block form stays correct for
        open-loop use.

        The integer HB/CIC stages consume the sample and emit at most one
        intermediate sample each; the terminal Resampler stage then emits 0
        outputs (a decimator between strobes — the common case), 1, or several
        (an interpolator). A cascade with no terminal Resampler ignores ctrl.

        Parameters
        ----------
        x : complex
            One CF32 input sample.
        ctrl : float
            Rate deviation added to the terminal stage's rate for this input
            (referenced to the terminal, post-decimation rate).
        out : npt.NDArray[np.complex64] | None
            Output buffer for any emitted samples.

        Returns
        -------
        NDArray[np.complex64]
            CF32 array of the outputs completed by this input (0, 1, or more).

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> import numpy as np
        >>> rc = RateConverter(rate=0.8, compensate=0)  # -> Resampler(0.8)
        >>> x = (np.arange(10, dtype=np.float32) + 1).astype(np.complex64)
        >>> # a decimator emits 0 between strobes, 1 on a strobe:
        >>> [rc.execute_ctrl_push(complex(v), 0.0).shape[0] for v in x]
        [1, 1, 1, 1, 0, 1, 1, 1, 1, 0]

        """

    def execute_ctrl_push_max_out(self, ctrl: float) -> int:
        """Output bound for ONE pushed input.

        Parameters
        ----------
        ctrl : float
            The rate deviation the input gets.

        Returns
        -------
        int
            Output capacity, in samples, for one
            dp_RateConverter_execute_ctrl_push() call.
        """

    def reset(self) -> None:
        """Zero all sub-stage filter memories. Rate, stage count, and stage
        types are preserved. Processing from a reset state produces the same
        output as a freshly created converter fed the same input. Use between
        signal bursts to suppress transient artefacts from prior filter memory.
        An enabled AGC is reset too (back to unity gain with its detector at
        the reference), and the clip flag read by
        dp_RateConverter_get_clipped() is cleared with the CIC stages.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> rc = RateConverter(rate=0.5, compensate=0)
        >>> rc.reset()
        >>> rc.rate
        0.5

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the RateConverter has already been
        destroyed.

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

        Raises ``RuntimeError`` if the RateConverter has already been
        destroyed.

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
        ``RuntimeError`` if the RateConverter has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def rate(self) -> float:
        """Get / set the output-to-input sample rate ratio. The setter rebuilds
        the entire cascade (new stage selection, new sub-objects) and resets
        all filter memories — equivalent to destroying and recreating with the
        new rate. A rate that is not finite and > 0 is refused and leaves the
        converter as it was.
        """
    @rate.setter
    def rate(self, value: float) -> None: ...
    @property
    def group_delay(self) -> float:
        """The converter's group delay, in its input samples: output `k`,
        counted from create or `reset()`, carries input `k / rate -
        group_delay`. The sum of each stage's own delay divided by the rate
        before it, with the droop compensator's centre when one was built. With
        a pulse it is the figure with no control applied.
        """

    @property
    def clipped(self) -> bool:
        """True if any planned CIC stage has clipped its input since the last
        `reset()`. The cascade inherits the CIC's input bound (`full_scale`)
        whenever `stages` names a CIC -- any decimation by 8 or more. The clip
        is invisible in the samples (finite, no NaN, merely distorted), so this
        is the only reliable check, and it is free: the boundary comparisons
        run on every sample regardless. Always False for a cascade with no CIC
        stage -- those plans are scale-free.
        """

    @property
    def cic_precision(self) -> int:
        """The input word every CIC stage this converter plans is given: 16 (a
        16-bit word, full scale 2.0), 32 (a 32-bit word, or the widest the
        stage's registers have left) or 64 (the widest they have left, the
        default); 32 and 64 start at full scale 4.0. It holds across a re-plan,
        and a plan with no CIC keeps it for one that has. Setting it sets that
        precision's headroom and resets the converter. Raises ValueError,
        changing nothing, for any other value.

        Raises
        ------
        ValueError
            On assignment, if ``dp_RateConverter_set_cic_precision`` refuses
            the value by returning non-zero. The exception message is
            ``RateConverter: cic_precision is 16, 32 or 64``, with the return
            code appended.
        """
    @cic_precision.setter
    def cic_precision(self, value: int) -> None: ...
    @property
    def cic_headroom_bits(self) -> int:
        """Bits of the CIC stages' input word above unit amplitude:
        `full_scale` is 2**cic_headroom_bits when the plan has a CIC, and
        `step` doubles with each bit. Setting `cic_precision` puts it back to
        that precision's own. Setting it resets the converter. Raises
        ValueError, changing nothing, outside 0 to DP_CIC_HEADROOM_BITS_MAX.

        Raises
        ------
        ValueError
            On assignment, if ``dp_RateConverter_set_cic_headroom_bits``
            refuses the value by returning non-zero. The exception message is
            ``RateConverter: cic_headroom_bits is outside what
            dp_cic_headroom_bits_ok() accepts (0 to
            DP_CIC_HEADROOM_BITS_MAX)``, with the return code appended.
        """
    @cic_headroom_bits.setter
    def cic_headroom_bits(self, value: int) -> None: ...
    @property
    def full_scale(self) -> float:
        """The input bound of this plan: a component at or beyond it is
        clipped. The CIC stage's full scale, 4.0 as built; `inf` for a plan
        with no CIC stage, which is scale-free.
        """

    @property
    def step(self) -> float:
        """The input step of this plan: a component smaller than it reads zero.
        The CIC stage's step; 0.0 for a plan with no CIC stage.
        """

    @property
    def narrow_pulse(self) -> bool:
        """True when a rectangular pulse was selected with fewer than four
        output samples per symbol, where its matched filter degenerates to a
        2-3 tap sum. Construction also raises a UserWarning; this is the same
        diagnostic to pull rather than catch. Always False for `pulse="rrc"`
        and for a plain converter.
        """

    @property
    def stages(self) -> list[str]:
        """Stage labels for the planned cascade, e.g. `['CIC(8)',
        'Resampler(0.8)']`. A terminal stage carrying a pulse-shaped bank names
        its pulse: `'Resampler(0.923077,rrc)'`.
        """

    @property
    def bank_shape(self) -> list[int]:
        """`[num_phases, num_taps]` of the terminal polyphase stage, or `[]`
        when the cascade ends in an integer decimator and so has no bank to
        describe. `num_taps` is the per-output MAC count and, times
        `num_phases`, the bank's size in floats. With a pulse selected it is
        set by the terminal stage's rate rather than the input rate -- which is
        what keeps a matched filter affordable at a high input
        samples-per-symbol: the same 34 taps per arm at 4 samples/symbol and at
        256, where filtering at the input rate would need 4225.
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

    def __enter__(self) -> "RateConverter":
        """Enter a context manager, returning this object.

        Lets a RateConverter be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        RateConverter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the RateConverter.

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
class MatchedRateConverter:
    """Create a rate converter whose terminal stage IS a matched filter,
    choosing which arms the bank is built from.

    Plans the same cheap cascade as dp_RateConverter_create(), then puts a
    pulse-shaped polyphase bank on the **terminal** stage instead of the
    default Kaiser one. The cascade therefore does rate conversion and matched
    filtering in a single dot product, and that stage's polyphase arm is the
    fractional timing delay — which is what makes
    dp_RateConverter_execute_ctrl() a timing control port rather than just a
    Doppler knob.

    Three things this does that plain create() cannot:

    - **The terminal fractional stage always exists.** The ordinary planner
      drops it for an exact power-of-two decimation, and again when the
      correction lands within 1e-6 of 1.0 — so `rate = 2/64` plans a bare
      `CIC(32)` with nothing steerable at the end. Here the terminal stage is
      simultaneously the matched filter and the timing element, so it is
      appended (at rate 1.0 if there is no rate left to correct).
    - **The bank is sized by the POST-decimation rate.** Matched-filtering at
      the input rate costs taps proportional to the input samples per symbol
      (4225 taps/arm at 256 samples/symbol — 17 MB of bank); after the integer
      stages have done the bulk decimation it is ~`2*span*pulse_sps` taps,
      constant in the input rate.
    - **CIC droop folds into the bank**, exactly rather than approximately: the
      Molnar-Vucic compensator (ciccompmf) runs at the decimated rate, which IS
      the terminal stage's tap grid, so the fold is a per-arm convolution and
      costs no extra stage. `compensate` therefore adds no FIR on this path.

    Measured on RRC-BPSK (beta 0.35, span 8, two outputs per symbol), best-case
    timing phase, noiseless: a halfband cascade reaches -60 dB EVM; a CIC
    cascade reaches **-50 dB with `compensate = 1` and only -22 dB without**,
    so on this path compensation is not a refinement — it is 28 dB, for six
    extra taps per arm and no extra pass over the data. Folded or appended
    agree to within 0.6 dB, i.e. the fold gives up nothing to a separate comp
    FIR.

    Parameters
    ----------
    rate : float, default 1.0
        Output-to-input sample rate ratio (finite and > 0,
        dp_resamp_rate_ok()). Rate-agnostic: this object never learns about
        symbols — a caller wanting `m` samples per symbol asks for `rate =
        m/sps`.
    compensate : int, default 1
        Non-zero to correct CIC passband droop (folded into the bank here, not
        appended as a stage).
    pulse : Literal["iandd", "rrc"], default "rrc"
        The matched-filter pulse. For no matched filter, use the plain
        RateConverter.
        One of ``"iandd"``, ``"rrc"``.
    beta : float, default 0.35
        RRC roll-off in `[0, 1]` (ignored for the rectangle).
    span : int, default 8
        One-sided RRC span in symbols (ignored for the rectangle, whose support
        is always exactly one symbol).
    pulse_sps : float, default 2.0
        The pulse's period measured in **output** samples (2 = two samples per
        symbol out). This is a shape parameter, not a rate-planning one: a
        matched filter has a symbol duration, and the planner still knows
        nothing of symbols.
    num_phases : int, default 1024
        Terminal-stage arms; a power of two from 2 to DP_RESAMP_MAX_PHASES
        (2^32), the most the terminal resampler's 32-bit phase word can
        address. Sets the fractional timing resolution to `1/num_phases` of an
        output period.
    arms : Literal["sampled", "symbol", "unit_noise"], default "sampled"
        Which arms the bank is built from. "sampled" samples the pulse at each
        arm's lag, which is what Gardner and the DTTL read. "symbol" and
        "unit_noise" give the rectangle the optimum arm for each edge position,
        solved from the converter's own response: "symbol" returns a lone
        symbol as 1, and "unit_noise" passes white noise at unit power, so the
        output's power peaks at the true timing. The root-raised cosine keeps
        its sampled arms under all three.
        One of ``"sampled"``, ``"symbol"``, ``"unit_noise"``.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``RateConverter:
        invalid parameter (need rate > 0, 0 <= beta <= 1, span >= 1, pulse_sps
        > 0, num_phases a power of two in [2, 2^32])``.

    Warns
    -----
    UserWarning
        Emitted after construction when ``narrow_pulse`` holds: ``pulse="iandd"
        with pulse_sps < 4: the rectangle is one symbol wide, so its matched
        filter is a 2-3 tap sum here and barely opens the eye (measured on the
        timing loop this feeds: lock statistic -0.34 at 2 samples/symbol
        against +0.95 at 4). Use pulse_sps >= 4, or pulse="rrc".``.

    Notes
    -----
    Keep the INPUT inside dp_RateConverter_get_full_scale() whenever the plan
    contains a CIC stage — see the file header. The clip is silent, and it
    costs 25 dB of the EVM quoted above for reasons that have nothing to do
    with the matched filter.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.resample import MatchedRateConverter
    >>> rng = np.random.default_rng(1)
    >>> b = 2 * rng.integers(0, 2, (2, 1 << 16)) - 1
    >>> x = ((b[0] + 1j * b[1]) / np.sqrt(2)).astype(np.complex64)
    >>> mf = MatchedRateConverter(0.99, compensate=0, pulse="iandd",
    ...                           pulse_sps=4, arms="unit_noise")
    >>> y = mf.execute(x)
    >>> round(float(np.mean(np.abs(y[64:]) ** 2)), 2)
    1.0

    """

    def __init__(
        self,
        rate: float = 1.0,
        compensate: int = 1,
        pulse: Literal["iandd", "rrc"] = "rrc",
        beta: float = 0.35,
        span: int = 8,
        pulse_sps: float = 2.0,
        num_phases: int = 1024,
        arms: Literal["sampled", "symbol", "unit_noise"] = "sampled",
    ) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Convert a block of CF32 samples through the cascade. Passes input
        through each stage in order, ping-ponging between two intermediate
        buffers. State persists between calls, so contiguous calls on
        sequential blocks give the same result as one large call. Output length
        is approximately n_in * rate.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input block.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least max_out samples.

        Returns
        -------
        NDArray[np.complex64]
            CF32 output array; length is approximately n_in * rate.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> import numpy as np
        >>> rc = RateConverter(rate=0.5, compensate=0)
        >>> y = rc.execute(np.zeros(1024, dtype=np.complex64))
        >>> y.shape, y.dtype
        ((512,), dtype('complex64'))

        """

    def execute_max_out(self, x_len: int, /) -> int:
        """Samples to allocate for one execute() of x_len inputs.

        With this much room a call converts the whole block; with less, the
        rest of the block's output is lost. A buffer sized once serves every
        block up to that length until the rate changes. On a matched converter,
        ask again after a steered call: it can leave a sample whose output the
        next block gives. It is counted through the stages the converter runs.

        Parameters
        ----------
        x_len : int
            Input samples of the longest block.

        Returns
        -------
        int
            Output capacity in samples; 0 for an empty block.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> RateConverter(rate=2.0).execute_max_out(1000)
        2000

        """

    def execute_ctrl(
        self,
        x: npt.NDArray[np.complex64],
        ctrl: float,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Convert a block, steering the cascade's fractional stage by ctrl.

        The control-port form of dp_RateConverter_execute(): the fixed integer
        stages (HalfbandDecimator / CIC) run unchanged, and the scalar rate
        deviation ctrl is forwarded to the **terminal polyphase Resampler
        stage's** accumulator (via dp_resamp_execute_ctrl_push) — so its
        effective rate becomes `stage_rate + ctrl` for this call. This exposes
        the fractional tail's control port that dp_RateConverter_execute()
        hides: a timing/rate-tracking loop can decimate a high input rate
        cheaply through the HB/CIC stages and then arbitrary-rate +
        strobe-align in the last stage, updating ctrl per block.

        `ctrl` is referenced to the terminal stage's (post-decimation) rate,
        not the overall rate. It is meaningful only when the cascade actually
        ends in a Resampler stage; a pure integer HB/CIC cascade has no
        fractional stage to steer, so this **falls through to
        dp_RateConverter_execute()** (ctrl ignored).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input block.
        ctrl : float
            Rate deviation added to the terminal Resampler stage's rate.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least max_out samples.

        Returns
        -------
        NDArray[np.complex64]
            CF32 output array; length tracks the accumulated effective rate.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> import numpy as np
        >>> rc = RateConverter(rate=0.8, compensate=0)  # -> Resampler(0.8)
        >>> x = np.ones(1000, dtype=np.complex64)
        >>> rc.execute_ctrl(x, 0.0).shape[0]    # base rate: 1000 -> 800
        800
        >>> rc2 = RateConverter(rate=0.8, compensate=0)
        >>> rc2.execute_ctrl(x, 0.05).shape[0]  # +ctrl speeds the tail up
        851

        """

    def execute_ctrl_max_out(self, x_len: int, ctrl: float) -> int:
        """Output samples dp_RateConverter_execute_ctrl() needs room for to
        take a whole block.

        dp_RateConverter_execute_max_out() for the steered call: it serves
        every block up to x_len at this rate and ctrl. On a matched converter,
        ask again after a call with another control: it can leave a sample
        whose output the next block gives.

        Parameters
        ----------
        x_len : int
            Input samples of the longest block.
        ctrl : float
            The rate deviation the block gets.

        Returns
        -------
        int
            Output capacity in samples; 0 for an empty block.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> RateConverter(rate=2.0).execute_ctrl_max_out(1000, 2.0)
        4000

        """

    def execute_ctrl_push(
        self,
        x: complex,
        ctrl: float,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Push ONE input sample; emit whatever outputs it completes.

        The per-input streaming form of dp_RateConverter_execute_ctrl(), and
        the only form a closed loop can use: a block call must know its whole
        `ctrl` history up front, whereas a timing loop computes each correction
        *from* the outputs already emitted. Feeding a stream one sample at a
        time through this reproduces dp_RateConverter_execute_ctrl() on the
        same block bit-for-bit when ctrl is held constant (the cascade is
        block-boundary invariant), so the cheap block form stays correct for
        open-loop use.

        The integer HB/CIC stages consume the sample and emit at most one
        intermediate sample each; the terminal Resampler stage then emits 0
        outputs (a decimator between strobes — the common case), 1, or several
        (an interpolator). A cascade with no terminal Resampler ignores ctrl.

        Parameters
        ----------
        x : complex
            One CF32 input sample.
        ctrl : float
            Rate deviation added to the terminal stage's rate for this input
            (referenced to the terminal, post-decimation rate).
        out : npt.NDArray[np.complex64] | None
            Output buffer for any emitted samples.

        Returns
        -------
        NDArray[np.complex64]
            CF32 array of the outputs completed by this input (0, 1, or more).

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> import numpy as np
        >>> rc = RateConverter(rate=0.8, compensate=0)  # -> Resampler(0.8)
        >>> x = (np.arange(10, dtype=np.float32) + 1).astype(np.complex64)
        >>> # a decimator emits 0 between strobes, 1 on a strobe:
        >>> [rc.execute_ctrl_push(complex(v), 0.0).shape[0] for v in x]
        [1, 1, 1, 1, 0, 1, 1, 1, 1, 0]

        """

    def execute_ctrl_push_max_out(self, ctrl: float) -> int:
        """Output bound for ONE pushed input.

        Parameters
        ----------
        ctrl : float
            The rate deviation the input gets.

        Returns
        -------
        int
            Output capacity, in samples, for one
            dp_RateConverter_execute_ctrl_push() call.
        """

    def reset(self) -> None:
        """Zero all sub-stage filter memories. Rate, stage count, and stage
        types are preserved. Processing from a reset state produces the same
        output as a freshly created converter fed the same input. Use between
        signal bursts to suppress transient artefacts from prior filter memory.
        An enabled AGC is reset too (back to unity gain with its detector at
        the reference), and the clip flag read by
        dp_RateConverter_get_clipped() is cleared with the CIC stages.

        Examples
        --------
        >>> from doppler.resample import RateConverter
        >>> rc = RateConverter(rate=0.5, compensate=0)
        >>> rc.reset()
        >>> rc.rate
        0.5

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the MatchedRateConverter has already been
        destroyed.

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

        Raises ``RuntimeError`` if the MatchedRateConverter has already been
        destroyed.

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
        ``RuntimeError`` if the MatchedRateConverter has already been
        destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def rate(self) -> float:
        """Get / set the output-to-input sample rate ratio. The setter rebuilds
        the entire cascade (new stage selection, new sub-objects) and resets
        all filter memories — equivalent to destroying and recreating with the
        new rate. A rate that is not finite and > 0 is refused and leaves the
        converter as it was.
        """
    @rate.setter
    def rate(self, value: float) -> None: ...
    @property
    def group_delay(self) -> float:
        """The converter's group delay, in its input samples: output `k`,
        counted from create or `reset()`, carries input `k / rate -
        group_delay`. The sum of each stage's own delay divided by the rate
        before it, with the droop compensator's centre when one was built. With
        a pulse it is the figure with no control applied.
        """

    @property
    def clipped(self) -> bool:
        """True if any planned CIC stage has clipped its input since the last
        `reset()`. The cascade inherits the CIC's input bound (`full_scale`)
        whenever `stages` names a CIC -- any decimation by 8 or more. The clip
        is invisible in the samples (finite, no NaN, merely distorted), so this
        is the only reliable check, and it is free: the boundary comparisons
        run on every sample regardless. Always False for a cascade with no CIC
        stage -- those plans are scale-free.
        """

    @property
    def cic_precision(self) -> int:
        """The input word every CIC stage this converter plans is given: 16 (a
        16-bit word, full scale 2.0), 32 (a 32-bit word, or the widest the
        stage's registers have left) or 64 (the widest they have left, the
        default); 32 and 64 start at full scale 4.0. It holds across a re-plan,
        and a plan with no CIC keeps it for one that has. Setting it sets that
        precision's headroom and resets the converter. Raises ValueError,
        changing nothing, for any other value.

        Raises
        ------
        ValueError
            On assignment, if ``dp_RateConverter_set_cic_precision`` refuses
            the value by returning non-zero. The exception message is
            ``RateConverter: cic_precision is 16, 32 or 64``, with the return
            code appended.
        """
    @cic_precision.setter
    def cic_precision(self, value: int) -> None: ...
    @property
    def cic_headroom_bits(self) -> int:
        """Bits of the CIC stages' input word above unit amplitude:
        `full_scale` is 2**cic_headroom_bits when the plan has a CIC, and
        `step` doubles with each bit. Setting `cic_precision` puts it back to
        that precision's own. Setting it resets the converter. Raises
        ValueError, changing nothing, outside 0 to DP_CIC_HEADROOM_BITS_MAX.

        Raises
        ------
        ValueError
            On assignment, if ``dp_RateConverter_set_cic_headroom_bits``
            refuses the value by returning non-zero. The exception message is
            ``RateConverter: cic_headroom_bits is outside what
            dp_cic_headroom_bits_ok() accepts (0 to
            DP_CIC_HEADROOM_BITS_MAX)``, with the return code appended.
        """
    @cic_headroom_bits.setter
    def cic_headroom_bits(self, value: int) -> None: ...
    @property
    def full_scale(self) -> float:
        """The input bound of this plan: a component at or beyond it is
        clipped. The CIC stage's full scale, 4.0 as built; `inf` for a plan
        with no CIC stage, which is scale-free.
        """

    @property
    def step(self) -> float:
        """The input step of this plan: a component smaller than it reads zero.
        The CIC stage's step; 0.0 for a plan with no CIC stage.
        """

    @property
    def narrow_pulse(self) -> bool:
        """True when a rectangular pulse was selected with fewer than four
        output samples per symbol, where its matched filter degenerates to a
        2-3 tap sum. Construction also raises a UserWarning; this is the same
        diagnostic to pull rather than catch. Always False for `pulse="rrc"`
        and for a plain converter.
        """

    @property
    def stages(self) -> list[str]:
        """Stage labels for the planned cascade, e.g. `['CIC(8)',
        'Resampler(0.8)']`. A terminal stage carrying a pulse-shaped bank names
        its pulse: `'Resampler(0.923077,rrc)'`.
        """

    @property
    def bank_shape(self) -> list[int]:
        """`[num_phases, num_taps]` of the terminal polyphase stage, or `[]`
        when the cascade ends in an integer decimator and so has no bank to
        describe. `num_taps` is the per-output MAC count and, times
        `num_phases`, the bank's size in floats. With a pulse selected it is
        set by the terminal stage's rate rather than the input rate -- which is
        what keeps a matched filter affordable at a high input
        samples-per-symbol: the same 34 taps per arm at 4 samples/symbol and at
        256, where filtering at the input rate would need 4225.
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

    def __enter__(self) -> "MatchedRateConverter":
        """Enter a context manager, returning this object.

        Lets a MatchedRateConverter be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        MatchedRateConverter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the MatchedRateConverter.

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
class Farrow:
    """Create a Farrow interpolator.

    Parameters
    ----------
    order : Literal["linear", "parabolic", "cubic"], default "cubic"
        The polynomial order of the Farrow interpolator.
        One of ``"linear"``, ``"parabolic"``, ``"cubic"``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.resample import Farrow
    >>> obj = Farrow()

    """

    def __init__(
        self,
        order: Literal["linear", "parabolic", "cubic"] = "cubic",
    ) -> None: ...
    def delay(
        self,
        x: npt.NDArray[np.complex64],
        mu: float,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Apply a constant fractional delay of `mu` samples to a cf32 block
        via the Farrow interpolator; output[i] is the input interpolated at i -
        group_delay + mu. The first group_delay samples are filling-transient.

        Pushes each input sample through the delay line and evaluates the
        interpolator at the same fixed offset, so the whole block is delayed by
        a constant, non-integer amount. Output sample i is the input
        interpolated at `i - group_delay + mu`, i.e. the stream shifted later
        by `group_delay - mu` samples; the first group_delay outputs are the
        delay-line filling transient and should be discarded. Because the
        offset is held constant this is the open-loop use of the interpolator —
        a timing loop instead steers mu per sample via
        dp_farrow_push()/dp_farrow_eval().

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            CF32 input samples.
        mu : float
            Fractional delay in samples; the offset in `[0,1)` into the
            interpolation interval (values outside extrapolate).
        out : npt.NDArray[np.complex64] | None
            Output buffer; one output per input sample.

        Returns
        -------
        NDArray[np.complex64]
            Number of samples written to out, `min(x_len, max_out)`; from
            Python, the CF32 output array (same length as x), each sample
            delayed by `group_delay - mu`.

        Examples
        --------
        >>> from doppler.resample import Farrow
        >>> import numpy as np
        >>> f = Farrow(order="cubic")
        >>> x = np.arange(8, dtype=np.complex64)   # a ramp: exact interp
        >>> y = f.delay(x, 0.5)                  # delay group_delay - 0.5
        >>> [round(float(v.real), 4) for v in y]  # first 2 are transient
        [0.0, -0.0625, 0.4375, 1.5, 2.5, 3.5, 4.5, 5.5]

        """

    def delay_max_out(self) -> int:
        """Output capacity hint for dp_farrow_delay().

        delay() emits exactly one output per input sample, so the caller sizes
        out to the input length; this returns the "caller sizes it" sentinel.

        Returns
        -------
        int
            Always 0.
        """

    def reset(self) -> None:
        """Clear the interpolator delay line.

        Zeroes the 4-tap delay line so the next block starts from a filling
        transient again, exactly as a freshly created interpolator would. The
        order (linear / parabolic / cubic) is preserved, so the same object can
        be reused across independent bursts without rebuilding the polynomial.
        Call it between unrelated signal segments to stop the tail of one
        leaking into the head of the next.

        Examples
        --------
        >>> from doppler.resample import Farrow
        >>> import numpy as np
        >>> f = Farrow(order="cubic")
        >>> _ = f.delay(np.ones(8, dtype=np.complex64), 0.25)  # leaves state
        >>> f.reset()                                 # back to pristine
        >>> x = np.arange(8, dtype=np.complex64)
        >>> f.delay(x, 0.5)[3:].real.tolist()   # steady part: ramp - 1.5
        [1.5, 2.5, 3.5, 4.5, 5.5]

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Farrow has already been destroyed.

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

        Raises ``RuntimeError`` if the Farrow has already been destroyed.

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
        ``RuntimeError`` if the Farrow has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def group_delay(self) -> int:
        """Group delay of the interpolator, in samples."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Farrow":
        """Enter a context manager, returning this object.

        Lets a Farrow be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Farrow
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Farrow.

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
class HalfbandDecimatorQ15:
    """Allocate and initialise a fixed-point halfband 2:1 decimator. The FIR
    branch coefficients are supplied as float and converted internally to Q15
    with a x0.5 polyphase rate scaling. The full halfband prototype is sparse
    (every other tap is zero); supply only the non-zero FIR branch taps, not
    the full sparse prototype.

    Parameters
    ----------
    h : NDArray[np.float32]
        Float FIR branch coefficients of length num_taps. Must be symmetric
        (`h[k]` == `h[num_taps-1-k]`): only the first num_taps/2 are read,
        scaled by 0.5 and saturated to Q15.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.resample import HalfbandDecimatorQ15
    >>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
    >>> dec = HalfbandDecimatorQ15(h)
    >>> dec.num_taps
    3
    >>> dec.rate
    0.5

    """

    def __init__(self, h: npt.NDArray[np.float32]) -> None: ...
    def execute(
        self,
        x: npt.NDArray[np.int16],
        out: npt.NDArray[np.int16] | None = None,
    ) -> NDArray[np.int16]:
        """Decimate a block of interleaved IQ int16 samples by 2. Input must be
        interleaved int16_t IQ pairs (I₀ Q₀ I₁ Q₁ …); pass a 1-D array of
        2*n_complex elements. Each pair of complex input samples produces one
        complex output sample, counting an IQ pair held from the previous call
        as the first of the block, so an array of length 2N yields at most (N +
        held) / 2 output pairs. An IQ pair left unpaired at the end is held for
        the next call, so contiguous blocks give the same output as one large
        block.

        Parameters
        ----------
        x : npt.NDArray[np.int16]
            Interleaved int16_t IQ input array of 2*n_in elements (I₀ Q₀ I₁ Q₁
            …).
        out : npt.NDArray[np.int16] | None
            Output buffer; caller must provide space for 2*max_out int16_t
            values (one interleaved I/Q pair per output).

        Returns
        -------
        NDArray[np.int16]
            min(available, max_out) COMPLEX samples -- twice that many int16_t
            values; 0 when n_in or max_out is 0. When max_out stops the loop
            early, the call stops at the pair boundary and drops nothing:
            dp_hbdecim_q15_consumed() says how much input it took, and offering
            the rest again resumes exactly (doppler#2643).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.resample import HalfbandDecimatorQ15
        >>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
        >>> dec = HalfbandDecimatorQ15(h)
        >>> x = np.array([1000, 0, 1000, 0, 1000, 0, 1000, 0], dtype=np.int16)
        >>> y = dec.execute(x)
        >>> y.dtype
        dtype('int16')
        >>> y.shape
        (4,)
        >>> y.tolist()
        [0, 0, 625, 0]

        """

    def execute_max_out(self) -> int:
        """Maximum output samples for a given input length.

        Returns 0 to trigger the lazy-alloc path in the Python glue: the output
        buffer is sized to n_in on first call (always sufficient for 2:1).

        Returns
        -------
        int
            Always 0 (no fixed bound; size the output from n_in).
        """

    def reset(self) -> None:
        """Zero all delay rings and clear the pending-sample flag. After a
        reset the decimator behaves identically to a freshly constructed
        instance: the four dual-write delay rings are zeroed and has_pending is
        cleared, so no partial IQ pair carries over. Call this between
        unrelated signal segments to prevent inter-segment leakage.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.resample import HalfbandDecimatorQ15
        >>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
        >>> dec = HalfbandDecimatorQ15(h)
        >>> x = np.array([1000, 0, 1000, 0, 1000, 0, 1000, 0], dtype=np.int16)
        >>> _ = dec.execute(x)
        >>> dec.reset()
        >>> y = dec.execute(x)
        >>> y.tolist()
        [0, 0, 625, 0]

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the HalfbandDecimatorQ15 has already been
        destroyed.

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

        Raises ``RuntimeError`` if the HalfbandDecimatorQ15 has already been
        destroyed.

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
        ``RuntimeError`` if the HalfbandDecimatorQ15 has already been
        destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def num_taps(self) -> int:
        """FIR branch length as supplied to the constructor. This is the count
        of non-zero symmetric taps in the FIR branch, not the full sparse
        halfband prototype length. Useful for introspection when chaining
        multiple stages with programmatically computed filter banks.
        """

    @property
    def rate(self) -> float:
        """The sample-rate reduction factor; always 0.5 for 2:1 decimation.
        Exposed as a read-only property so pipelines can query the rate of each
        stage programmatically without hard-coding the 2:1 assumption.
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

    def __enter__(self) -> "HalfbandDecimatorQ15":
        """Enter a context manager, returning this object.

        Lets a HalfbandDecimatorQ15 be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        HalfbandDecimatorQ15
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the HalfbandDecimatorQ15.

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

def ciccompmf(N: int, R: int, M: int) -> NDArray[np.float64]:
    """Design a CIC passband-droop compensator FIR filter. Implements the
    closed-form Bernoulli-series maximally-flat-error method from Molnar &
    Vucic (IEEE TCAS-II 58(12):926-930, 2011, DOI
    10.1109/TCSII.2011.2172522). The compensator runs at the *decimated*
    (output) rate and should be applied after the CIC stage. DC gain is
    exactly 1.0. Odd M gives symmetric linear-phase taps; even M gives
    half-sample-shifted linear-phase taps.

    The design is maximally flat at DC and is meant for a band. With the
    planner's order-4 CIC and 7 taps (DP_RC_CIC_ORDER and DP_RC_COMP_NTAPS
    in RateConverter_core.c), |CIC * compensator| is at most 0.20 dB over 0
    .. 0.25 fs_out for every ratio the planner produces (R = 8 .. 2048),
    where the uncompensated droop is 3.59 to 3.65 dB. Beyond the band the
    residual grows: at 0.40 fs_out it is 2.76 to 2.81 dB (uncompensated
    9.54 to 9.68 dB), and at 0.50 fs_out 7.84 to 7.97 dB (uncompensated
    15.47 to 15.69 dB). test_resample_core.c pins these numbers.

    Parameters
    ----------
    N : int
        CIC filter order (number of integrator/comb stages, >= 1).
    R : int
        CIC decimation factor (>= 2).
    M : int
        Number of compensator taps: odd M in `[1, 19]`, even M in `[1,
        18]`. The Bernoulli table is nine entries, so the two parities do
        not reach the same length; anything outside its own range yields
        the all-zero filter above.

    Returns
    -------
    NDArray[np.float64]
        Output.

    Examples
    --------
    >>> from doppler.resample import ciccompmf
    >>> import numpy as np
    >>> h = ciccompmf(4, 16, 5)
    >>> h.shape, h.dtype
    ((5,), dtype('float64'))
    >>> [round(float(v), 4) for v in h]
    [0.029, -0.282, 1.5061, -0.282, 0.029]

    """

def kaiser_beta(atten: float) -> float:
    """Compute the Kaiser window beta parameter from stopband attenuation.
    Uses the standard Kaiser-Hamming formulae: atten > 50 dB: beta = 0.1102
    * (atten - 8.7) 21 <= atten <= 50 dB: beta = 0.5842*(atten-21)^0.4 +
    0.07886*(atten-21) atten < 21 dB: beta = 0.0 (rectangular window)

    Parameters
    ----------
    atten : float
        Desired stopband attenuation in dB (positive value).

    Returns
    -------
    float
        Kaiser beta parameter (>= 0.0).

    Examples
    --------
    >>> from doppler.resample import kaiser_beta
    >>> round(kaiser_beta(60.0), 4)
    5.6533
    >>> kaiser_beta(20.0)
    0.0

    """

def kaiser_num_taps(
    num_phases: int,
    atten: float,
    pb: float,
    sb: float,
) -> int:
    """Estimate the taps-per-phase count for a polyphase Kaiser FIR bank.
    Applies the Kaiser length formula to the per-phase normalised prototype
    (pb/num_phases, sb/num_phases), rounds up to the next odd symmetrical
    length, then divides by num_phases to give taps per branch. The result
    is the minimum num_taps argument to pass to
    dp_Resampler_create_custom().

    Parameters
    ----------
    num_phases : int
        Number of polyphase branches (power of two). A value below 1 is not
        a bank; the function returns 0.
    atten : float
        Desired stopband attenuation in dB. Below 8 dB the Kaiser length
        formula falls under one tap, and the prototype is floored at one.
    pb : float
        Passband edge in cycles per sample at the branch (input) rate, so
        Nyquist is 0.5 (0 < pb < sb < 1).
    sb : float
        Stopband edge, same units as pb.

    Returns
    -------
    int
        Taps per polyphase branch (>= 1).

    Examples
    --------
    >>> from doppler.resample import kaiser_num_taps
    >>> kaiser_num_taps(4096, 60.0, 0.4, 0.6)
    19

    """

# source/source.pyi — type stubs for the source C extension.
from typing import final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class NCO:
    """Create an NCO instance. Allocates and initialises the phase accumulator
    to zero, converts norm_freq to the integer phase_inc =
    floor(frac(norm_freq) × 2^32), and stores nmax for scaled output. The NCO
    is immediately ready to call dp_nco_steps_u32 / dp_nco_steps_u32_scaled /
    dp_nco_steps_u32_ovf.

    Parameters
    ----------
    norm_freq : float, default 0.0
        Normalised frequency in cycles per sample. Any real value; only the
        fractional part matters. Negative values fold correctly (−0.25 →
        3×2^30).
    nmax : int, default 0
        Wrap target for dp_nco_steps_u32_scaled. Pass 0 to return the raw
        32-bit accumulator.

    Examples
    --------
    >>> from doppler.source import NCO
    >>> nco = NCO(norm_freq=0.25, nmax=0)
    >>> nco.phase_inc
    1073741824

    """

    def __init__(self, norm_freq: float = 0.0, nmax: int = 0) -> None: ...
    def reset(self) -> None:
        """Zero the phase accumulator. Sets phase to 0 so the next
        dp_nco_steps_u32 call starts from the beginning of the cycle.
        norm_freq, phase_inc, and nmax are unchanged; the NCO is ready to
        generate samples again immediately.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> nco = NCO(0.25, 0)
        >>> _ = nco.steps_u32(2)
        >>> nco.phase
        2147483648
        >>> nco.reset()
        >>> nco.phase
        0
        >>> nco.norm_freq
        0.25

        """

    def steps_u32(
        self,
        count: int = 1,
        out: npt.NDArray[np.uint32] | None = None,
    ) -> NDArray[np.uint32]:
        """Advance n samples; write raw uint32 accumulator values. Each element
        is the phase value BEFORE the increment fires, so `out[0]` is the phase
        at the moment of the call. The accumulator wraps silently at 2^32,
        giving the full-resolution integer ramp that the scaled and carry
        variants derive from.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.uint32] | None
            Output buffer; must hold at least n uint32_t values.

        Returns
        -------
        NDArray[np.uint32]
            min(n, max_out) samples.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> nco = NCO(0.25, 0)
        >>> out = nco.steps_u32(4)
        >>> out.dtype
        dtype('uint32')
        >>> out.tolist()
        [0, 1073741824, 2147483648, 3221225472]

        """

    def steps_u32_max_out(self) -> int:
        """Pre-allocation hint: the buffer size the binding starts with.

        NOT a limit on the call, and it used to say it was ("requesting more
        samples per call is undefined behaviour"). That was the contract before
        `pass_capacity` (jm gh-138) started telling the kernel the caller's
        capacity: every stepper now clamps to its own max_out argument and
        returns what it actually wrote, and the Python binding grows its buffer
        on demand. Measured: all three faces return 70000 correct samples for a
        70000-sample request. Size an out= buffer with this, or ignore it and
        let the binding allocate.

        Returns
        -------
        int
            65536, for every instance.
        """

    def steps_u32_scaled(
        self,
        count: int = 1,
        out: npt.NDArray[np.uint32] | None = None,
    ) -> NDArray[np.uint32]:
        """Advance n samples; values scaled to `[0, nmax)`. Uses the branchless
        fixed-point identity `out[i]` = (uint64_t)phase * nmax >> 32 to map the
        full accumulator range uniformly onto [0, nmax) without a modulo
        operation. When nmax == 0 falls back to the raw accumulator (identical
        to dp_nco_steps_u32). Useful for polyphase filter bank indexing and
        direct LUT addressing.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.uint32] | None
            Output buffer; must hold at least n uint32_t values.

        Returns
        -------
        NDArray[np.uint32]
            min(n, max_out) samples.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> nco = NCO(0.25, 4)
        >>> out = nco.steps_u32_scaled(4)
        >>> out.dtype
        dtype('uint32')
        >>> out.tolist()
        [0, 1, 2, 3]

        """

    def steps_u32_scaled_max_out(self) -> int:
        """Pre-allocation hint for dp_nco_steps_u32_scaled().

        Same contract as dp_nco_steps_u32_max_out(): a starting buffer size,
        not a per-call limit; the stepper clamps to its own max_out.

        Returns
        -------
        int
            65536, for every instance.
        """

    def steps_u32_ovf(
        self,
        count: int = 1,
        /,
    ) -> tuple[NDArray[np.uint32], NDArray[np.uint8]]:
        """Advance n samples; write raw phase values and per-sample carry.
        Identical to dp_nco_steps_u32 for the phase array, but simultaneously
        fills a parallel uint8 carry buffer: `out1[i]` is 1 if the add that
        produced `out[i]`'s post-increment phase wrapped past 2^32, else 0. The
        carry marks the exact boundary of one input period and is the primitive
        for polyphase sample-clock and rational resampling engines.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer.

        Returns
        -------
        tuple[NDArray[np.uint32], NDArray[np.uint8]]
            min(n, max_out) samples.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> nco = NCO(0.5, 0)
        >>> ph, carry = nco.steps_u32_ovf(4)
        >>> ph.tolist()
        [0, 2147483648, 0, 2147483648]
        >>> carry.tolist()
        [0, 1, 0, 1]
        >>> carry.dtype
        dtype('uint8')

        """

    def steps_u32_ctrl(
        self,
        ctrl: npt.NDArray[np.float64],
        out: npt.NDArray[np.uint32] | None = None,
    ) -> NDArray[np.uint32]:
        """Advance ctrl_len samples; raw phase, with a per-sample control
        offset added on top of the fixed phase_inc (not persisted).

        The NCO **control port** for a tracking loop: ctrl is a per-sample
        frequency control in normalised cycles/sample, added to the centre
        increment phase_inc for that step only. phase_inc / norm_freq are NEVER
        modified by this call -- only the running phase advances, by `phase_inc
        + ctrl_inc` each sample -- so a loop filter can drive the NCO with its
        full per-sample output (integrator + proportional term) without the
        caller ever touching the NCO's own configured rate. Mirrors
        `dp_lo_step_ctrl`/`dp_lo_steps_ctrl` (native/inc/doppler/lo/lo_core.h),
        which does this for the CF32 phasor output; this is the same
        control-port pattern for NCO's raw phase output. With every `ctrl[i] ==
        0` this is bit-identical to dp_nco_steps_u32().

        Python's `out=` keyword writes into a caller-supplied buffer instead of
        allocating a fresh one. This used to claim it was "essential for a hot
        per-epoch tracking loop"; measured, it is worth 0-25% below 8192
        samples and nothing at or above it, so reach for it only if a profile
        says so.

        The buffer must be sized to `steps_u32_ctrl_max_out()`, NOT just
        `len(ctrl)` -- so a 64-sample call still needs a 65536-element buffer,
        which is most of what makes `out=` poor value here. That is this
        header's doing, not the binding's: `*_max_out(state)` takes only the
        state, so it is a bound over ALL calls and cannot say what THIS one
        needs. A generated binding may accept a request-sized buffer only where
        the bound is declared per-call (a `max_out(state, n)` prototype). The
        returned view is correctly sliced to `len(ctrl)` regardless of the
        buffer's size.

        Parameters
        ----------
        ctrl : npt.NDArray[np.float64]
            Per-sample normalised-frequency control offsets in `double`, any
            sign (the fractional cycle is taken, so it wraps correctly).
            `double` because that is the width the conversion works in and
            every scalar steer site already uses; a float32 port quantized the
            request before the fold ever saw it, so the same commanded rate
            landed on a different phase word depending on which face it entered
            by.
        out : npt.NDArray[np.uint32] | None
            Output buffer; must hold at least ctrl_len uint32_t values.

        Returns
        -------
        NDArray[np.uint32]
            min(ctrl_len, max_out) samples.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> import numpy as np
        >>> nco = NCO(norm_freq=0.0, nmax=0)
        >>> ctrl = np.full(4, 0.25, dtype=np.float64)
        >>> out = nco.steps_u32_ctrl(ctrl)
        >>> out.tolist()
        [0, 1073741824, 2147483648, 3221225472]
        >>> nco.norm_freq
        0.0

        """

    def steps_u32_ctrl_max_out(self) -> int:
        """Pre-allocation hint for dp_nco_steps_u32_ctrl().

        Same contract as dp_nco_steps_u32_max_out(): a starting buffer size,
        not a per-call limit; the stepper clamps to its own max_out.

        Returns
        -------
        int
            65536, for every instance.
        """

    def steps_u32_scaled_ctrl(
        self,
        ctrl: npt.NDArray[np.float64],
        out: npt.NDArray[np.uint32] | None = None,
    ) -> NDArray[np.uint32]:
        """Advance ctrl_len samples; values scaled to `[0, nmax)`, with a
        per-sample control offset added on top of phase_inc.

        The dp_nco_steps_u32_scaled output mapping (nmax=0 falls back to the
        raw accumulator) driven by the dp_nco_steps_u32_ctrl control port --
        every stepper has a matching control-input counterpart, so a tracking
        loop can drive LUT-indexed output (nmax = table length) exactly as it
        would raw phase output, without ever touching phase_inc/norm_freq. With
        every `ctrl[i] == 0` this is bit-identical to
        dp_nco_steps_u32_scaled().

        Parameters
        ----------
        ctrl : npt.NDArray[np.float64]
            Per-sample normalised-frequency control offsets in `double`, any
            sign (the fractional cycle is taken, so it wraps correctly).
            `double` because that is the width the conversion works in and
            every scalar steer site already uses; a float32 port quantized the
            request before the fold ever saw it, so the same commanded rate
            landed on a different phase word depending on which face it entered
            by.
        out : npt.NDArray[np.uint32] | None
            Output buffer; must hold at least ctrl_len uint32_t values.

        Returns
        -------
        NDArray[np.uint32]
            min(ctrl_len, max_out) samples.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> import numpy as np
        >>> nco = NCO(norm_freq=0.0, nmax=4)
        >>> ctrl = np.full(4, 0.25, dtype=np.float64)
        >>> out = nco.steps_u32_scaled_ctrl(ctrl)
        >>> out.tolist()
        [0, 1, 2, 3]

        """

    def steps_u32_scaled_ctrl_max_out(self) -> int:
        """Pre-allocation hint for dp_nco_steps_u32_scaled_ctrl().

        Same contract as dp_nco_steps_u32_max_out(): a starting buffer size,
        not a per-call limit; the stepper clamps to its own max_out.

        Returns
        -------
        int
            65536, for every instance.
        """

    def steps_u32_ovf_ctrl(
        self,
        ctrl: npt.NDArray[np.float64],
    ) -> tuple[NDArray[np.uint32], NDArray[np.uint8]]:
        """Advance ctrl_len samples; raw phase + per-sample carry, with a
        per-sample control offset added on top of phase_inc.

        The dp_nco_steps_u32_ovf output mapping (raw phase plus a flag marking
        each sample whose advance crossed a cycle boundary) driven by the
        dp_nco_steps_u32_ctrl control port -- every stepper has a matching
        control-input counterpart. The flag reflects THIS sample's true SIGNED
        advance (`norm_freq + ctrl`, formed in cycles before either term is
        folded into the accumulator), not just phase_inc alone -- needed by any
        consumer (e.g. a coupled carrier/code tracker, or a resampler asking
        "does this input produce an output") that must detect a period boundary
        while the rate is being actively steered. A forward crossing is a carry
        (one EXTRA output/load), a backward one a borrow (one FEWER); see
        dp_nco_step_u32_ovf_ctrl for why the sign cannot be recovered after the
        fold, nor taken from `ctrl` alone. With every `ctrl[i] == 0` and
        `norm_freq` in [0, 1) this is bit-identical to dp_nco_steps_u32_ovf().

        Parameters
        ----------
        ctrl : npt.NDArray[np.float64]
            Per-sample normalised-frequency control offsets in `double`, any
            sign (the fractional cycle is taken, so it wraps correctly).
            `double` because that is the width the conversion works in and
            every scalar steer site already uses; a float32 port quantized the
            request before the fold ever saw it, so the same commanded rate
            landed on a different phase word depending on which face it entered
            by.

        Returns
        -------
        tuple[NDArray[np.uint32], NDArray[np.uint8]]
            min(ctrl_len, max_out) samples.

        Examples
        --------
        >>> from doppler.source import NCO
        >>> import numpy as np
        >>> nco = NCO(norm_freq=0.25, nmax=0)
        >>> ctrl = np.zeros(4, dtype=np.float64)
        >>> ph, carry = nco.steps_u32_ovf_ctrl(ctrl)
        >>> ph.tolist()
        [0, 1073741824, 2147483648, 3221225472]
        >>> carry.tolist()
        [0, 0, 0, 1]

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the NCO has already been destroyed.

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

        Raises ``RuntimeError`` if the NCO has already been destroyed.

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
        ``RuntimeError`` if the NCO has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def norm_freq(self) -> float:
        """Normalised frequency (read/write). Setting norm_freq recomputes
        phase_inc = floor(frac(v) × 2^32) and takes effect on the next
        nco_steps_* call; phase is NOT reset.
        """
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def phase(self) -> int:
        """Current phase accumulator value (read/write). Reading returns the
        current integer phase in `[0, 2^32)`. Writing overrides the accumulator
        directly, allowing arbitrary phase offsets without re-creating the
        NCO.
        """
    @phase.setter
    def phase(self, value: int) -> None: ...
    @property
    def phase_inc(self) -> int:
        """Per-sample phase increment (read-only). Derived from norm_freq as
        floor(frac(norm_freq) × 2^32). Updated automatically whenever norm_freq
        is written. A freq of 0.25 gives phase_inc = 1073741824
        (0x40000000).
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

    def __enter__(self) -> "NCO":
        """Enter a context manager, returning this object.

        Lets a NCO be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        NCO
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the NCO.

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
class LO:
    """Create an LO instance. Allocates state, sets phase to 0, and derives
    phase_inc from norm_freq. Initialises the shared 65536-entry float LUT on
    the first call (single-threaded concern: call dp_lo_create() before
    spawning threads that share LO instances).

    Parameters
    ----------
    norm_freq : float, default 0.0
        Normalised frequency in cycles per sample. Any real value; only the
        fractional part matters.

    Examples
    --------
    >>> from doppler.source import LO
    >>> lo = LO(norm_freq=0.25)
    >>> lo.phase_inc
    1073741824

    """

    def __init__(self, norm_freq: float = 0.0) -> None: ...
    def reset(self) -> None:
        """Zero the phase accumulator. Sets phase to 0 so the next dp_lo_steps
        call starts at angle 0 (1+0j). norm_freq and phase_inc are unchanged.

        Examples
        --------
        >>> from doppler.source import LO
        >>> lo = LO(0.25)
        >>> _ = lo.steps(2)
        >>> lo.phase
        2147483648
        >>> lo.reset()
        >>> lo.phase
        0
        >>> lo.norm_freq
        0.25

        """

    def steps(
        self,
        count: int = 1,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Generate n CF32 phasors at the current norm_freq. Each sample is
        cos(θ) + j·sin(θ) where θ is the phase BEFORE the accumulator is
        advanced, giving a unit-magnitude complex sinusoid via the 65536-entry
        LUT. SFDR is ≥ 90 dBc at any frequency and ~96 dBc at a typical one —
        see the file header for why those are two different numbers. Returns n.

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least n float _Complex values.

        Returns
        -------
        NDArray[np.complex64]
            min(n, max_out) samples.

        Examples
        --------
        >>> from doppler.source import LO
        >>> lo = LO(0.25)
        >>> out = lo.steps(4)
        >>> out.dtype
        dtype('complex64')
        >>> out.shape
        (4,)
        >>> [round(float(abs(c)), 4) for c in out]
        [1.0, 1.0, 1.0, 1.0]

        """

    def steps_max_out(self) -> int:
        """Output buffer size the binding pre-allocates for dp_lo_steps().

        Not a ceiling on a call: dp_lo_steps() clamps to the capacity it is
        given and the binding grows its buffer on demand.

        Returns
        -------
        int
            Always 65536.
        """

    def steps_ctrl(
        self,
        ctrl: npt.NDArray[np.float64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Generate CF32 phasors with per-sample FM deviation. For each sample
        i, `ctrl[i]`'s fractional part is converted to a delta phase-increment
        (delta = floor(frac(`ctrl[i]`) × 2^32)) that is added on top of the
        base phase_inc for that one step only. The base norm_freq and phase_inc
        are NOT modified; the deviation is transient per sample, making this
        the natural API for FM synthesis and frequency-hopping. Output length
        equals ctrl_len. Returns ctrl_len.

        Parameters
        ----------
        ctrl : npt.NDArray[np.float64]
            Per-sample normalised-frequency deviations in `double`. Only the
            fractional part of each element contributes. See
            dp_nco_steps_u32_ctrl() on why the port is `double` and not
            float32.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least ctrl_len float _Complex values.

        Returns
        -------
        NDArray[np.complex64]
            min(ctrl_len, max_out) samples.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.source import LO
        >>> lo = LO(0.25)
        >>> ctrl = np.zeros(4, dtype=np.float64)
        >>> out = lo.steps_ctrl(ctrl)
        >>> out.dtype
        dtype('complex64')
        >>> out.shape
        (4,)
        >>> [round(float(abs(c)), 4) for c in out]
        [1.0, 1.0, 1.0, 1.0]

        """

    def steps_ctrl_max_out(self) -> int:
        """Output buffer size the binding pre-allocates for dp_lo_steps_ctrl();
        as dp_lo_steps_max_out().

        Returns
        -------
        int
            Always 65536.
        """

    def mix_down(
        self,
        x: npt.NDArray[np.complex64],
        ctrl: float = 0.0,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Mix a block down: multiply it by the conjugate of the LO, at one
        frequency control for the whole block. The block form of multiplying
        each sample by the conjugate of the phasor steps() gives, for a carrier
        wipe-off or a loop that steers once a block. The LO ends on the same
        phase word as one that stepped sample by sample, so the two can be
        mixed freely. Each output is within one step of the phase table, 2 pi /
        65536 of the sample's magnitude, of the product with the exact phasor
        at the LO's phase word: the phase error of the per-sample form, so this
        one is no less accurate. The two forms are not bit-identical, and where
        a stream is split into calls moves the last bits of this one.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input samples. May be NULL when x_len is 0.
        ctrl : float, default 0.0
            Frequency control, cycles per sample, added to the LO's own
            frequency for every sample of the block and not kept; 0.0 for none.
        out : npt.NDArray[np.complex64] | None
            Output. Must not overlap x.

        Returns
        -------
        NDArray[np.complex64]
            Samples written, the smaller of x_len and max_out.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.source import LO
        >>> x = LO(0.25).steps(1000)       # a tone at 0.25 cycles a sample
        >>> y = LO(0.25).mix_down(x)       # brought to zero frequency
        >>> bool(np.allclose(y, 1.0, atol=1e-4))
        True

        """

    def mix_down_max_out(self) -> int:
        """Output buffer size the binding pre-allocates for dp_lo_mix_down();
        as dp_lo_steps_max_out().

        Returns
        -------
        int
            Always 65536.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the LO has already been destroyed.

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

        Raises ``RuntimeError`` if the LO has already been destroyed.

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
        ``RuntimeError`` if the LO has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def norm_freq(self) -> float:
        """Normalised frequency (read/write). Setting norm_freq recomputes
        phase_inc = floor(frac(v) × 2^32) and takes effect on the next
        dp_lo_steps call; phase is NOT reset.
        """
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def phase(self) -> int:
        """Current phase accumulator value (read/write). Returns the current
        integer phase in `[0, 2^32)`. Writing overrides the accumulator
        directly for phase-coherent frequency switching.
        """
    @phase.setter
    def phase(self, value: int) -> None: ...
    @property
    def phase_inc(self) -> int:
        """Per-sample phase increment (read-only). Derived from norm_freq as
        floor(frac(norm_freq) × 2^32). A freq of 0.25 gives phase_inc =
        1073741824 (0x40000000).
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

    def __enter__(self) -> "LO":
        """Enter a context manager, returning this object.

        Lets a LO be used in a `with` statement so its C resources are released
        deterministically on exit rather than at collection time.

        Returns
        -------
        LO
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the LO.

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
class AWGN:
    """Create an AWGN generator. Allocates state and seeds the xoshiro256++ RNG
    via SplitMix64. The seed is stored so dp_awgn_reset() can reproduce the
    exact same stream. There is one scalar generation path on every platform
    (no SIMD variant that would draw a different sequence), so a seed is one
    noise sequence everywhere.

    Parameters
    ----------
    seed : int, default 0
        64-bit RNG seed. Two generators with different seeds produce
        statistically independent noise streams.
    amplitude : float, default 1.0
        Per-component (Re, Im) standard deviation. Must be finite and ≥ 0
        (dp_awgn_amplitude_ok()); total complex power = 2 × amplitude².

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``AWGN: invalid
        parameter (need amplitude finite and >= 0)``.

    Examples
    --------
    >>> from doppler.source import AWGN
    >>> gen = AWGN(seed=0, amplitude=1.0)
    >>> gen.amplitude
    1.0

    """

    def __init__(self, seed: int = 0, amplitude: float = 1.0) -> None: ...
    def reset(self) -> None:
        """Reset RNG to the current seed. The current seed is the one create
        took, or the last one dp_awgn_reseed() or a restored blob set. Re-runs
        the SplitMix64 seeding procedure with it, so the next
        dp_awgn_generate() call produces exactly the same samples as the first
        call after that seed was set. amplitude is not changed.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.source import AWGN
        >>> gen = AWGN(seed=0, amplitude=1.0)
        >>> first = gen.generate(4)
        >>> gen.reset()
        >>> second = gen.generate(4)
        >>> bool(np.all(first == second))
        True

        """

    def generate(
        self,
        count: int = 1,
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Generate n complex CF32 AWGN samples. Uses Box-Muller with
        xoshiro256++ to fill `out` with independent complex Gaussians: Re and
        Im each have zero mean and standard deviation `amplitude`. Total
        complex power = 2 × amplitude².

        Parameters
        ----------
        count : int
            How many output samples to ask for. The call may return fewer; size
            an `out=` buffer with the matching `_max_out()` when you need the
            worst case.
        out : npt.NDArray[np.complex64] | None
            Output buffer; must hold at least n float _Complex values.

        Returns
        -------
        NDArray[np.complex64]
            min(n, max_out) samples.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.source import AWGN
        >>> gen = AWGN(seed=0, amplitude=1.0)
        >>> out = gen.generate(1024)
        >>> out.dtype
        dtype('complex64')
        >>> out.shape
        (1024,)
        >>> round(float(np.var(out.real)), 1)
        1.0
        >>> round(float(np.var(out.imag)), 1)
        1.0

        """

    def generate_max_out(self) -> int:
        """Conservative upper bound on generate() output size.

        Returns 65536. The Python extension uses this for the initial buffer
        allocation; the buffer grows on demand if n > 65536.

        Returns
        -------
        int
            65536, always.
        """

    def reseed(self, seed: int) -> None:
        """Reseed the RNG and reset all xoshiro256++ state. Equivalent to
        calling dp_awgn_destroy() and dp_awgn_create(seed, amplitude) but
        reuses the existing allocation. amplitude is unchanged.

        Parameters
        ----------
        seed : int
            New 64-bit RNG seed.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.source import AWGN
        >>> gen = AWGN(seed=0, amplitude=1.0)
        >>> gen.reseed(42)
        >>> out1 = gen.generate(4)
        >>> gen2 = AWGN(seed=42, amplitude=1.0)
        >>> out2 = gen2.generate(4)
        >>> bool(np.all(out1 == out2))
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the AWGN has already been destroyed.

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

        Raises ``RuntimeError`` if the AWGN has already been destroyed.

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
        ``RuntimeError`` if the AWGN has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def amplitude(self) -> float:
        """Per-component standard deviation. Assigning an invalid value (NaN,
        infinite or negative) raises ValueError, and the amplitude keeps its
        old value.

        Raises
        ------
        ValueError
            On assignment, if ``dp_awgn_set_amplitude`` refuses the value by
            returning non-zero. The exception message is ``AWGN: amplitude must
            be finite and >= 0``, with the return code appended.
        """
    @amplitude.setter
    def amplitude(self, value: float) -> None: ...
    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "AWGN":
        """Enter a context manager, returning this object.

        Lets a AWGN be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        AWGN
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the AWGN.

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

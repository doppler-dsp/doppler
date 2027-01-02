# track/track.pyi — type stubs for the track C extension.
from typing import Any, Literal, final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class StateFilterMargins(tuple[float, float, float, float]):
    """StateFilter's margins: the loop gains it is stable between, times
    nominal, the phase margin in degrees and the delay margin in updates.

    Attributes
    ----------
    gain_low : float
        The loop gain, times nominal, at or below which the loop is not stable; 0 if it has no lower edge.
    gain_high : float
        The loop gain, times nominal, at or above which it is not stable.
    phase_deg : float
        Phase margin, degrees: the least phase that, taken off where the open loop's gain is 1, puts a pole on the unit circle. Infinite if it is nowhere 1.
    delay : float
        Delay margin, updates: the transport delay, on top of the one asked about, that does the same.
    """

    @property
    def gain_low(self) -> float:
        """The loop gain, times nominal, at or below which the loop is not
        stable; 0 if it has no lower edge.
        """

    @property
    def gain_high(self) -> float:
        """The loop gain, times nominal, at or above which it is not stable."""

    @property
    def phase_deg(self) -> float:
        """Phase margin, degrees: the least phase that, taken off where the
        open loop's gain is 1, puts a pole on the unit circle. Infinite if it
        is nowhere 1.
        """

    @property
    def delay(self) -> float:
        """Delay margin, updates: the transport delay, on top of the one asked
        about, that does the same.
        """

RATESYNC_LIFECYCLE: dict[int, str]
"""Names of the ratesync_lifecycle values, keyed by code (DP_RATESYNC_ACQUIRING
.. DP_RATESYNC_COASTING).
"""

@final
class LoopFilter:
    """A second-order loop filter whose closed loop has noise bandwidth `bn`,
    for a loop whose rest has unit gain.

    The contract. The closed loop's noise bandwidth is `bn` cycles per
    sample, a fixed function of `kp` and `ki`, provided the rest of the
    loop has unit gain. The filter cannot see the rest of the loop, so each
    of these is the caller's to deliver, and each is checkable:

    1. The error detector's slope at lock is 1 per unit of the filter's
       error input, open loop and noise free. The filter takes the error in
       the unit the control is applied in, per update: the product of the
       detector's slope and the actuator's gain, in the units they are
       given, is 1. A detector that returns radians and an oscillator that
       takes cycles need the factor of 2*pi once, after the filter (as
       Costas converts the control to cycles per sample), never inside the
       loop gain and never twice.
    2. The actuator applies the control with unit gain, once per update,
       `t` samples apart.
    3. The loop is tracking, inside the detector's linear region.
    4. The error reaches the filter and the control reaches the actuator
       within the same update: no extra delay (every update of delay widens
       the loop).

    A loop gain K other than 1 (the detector's slope times the actuator's
    gain) scales the natural frequency and the damping each by the square
    root of K, so the noise bandwidth becomes (4*K*zeta^2 + 1) / (4*zeta^2
    + 1) times `bn`: 5/3 at K = 2 and 3 at K = 4 for zeta = 0.707, and 2/3
    at K = 0.5. A detector whose slope is 2 is an instance:
    doppler#3224. A detector whose slope is not 1, or rides on signal
    level or SNR, is scaled to unit slope before the filter, by dividing by
    its own slope; a slope that rides on level makes the bandwidth ride on
    level.

    Held by native/validation/loop_filter_noise_bw.c (the promise),
    test_loop_filter_contract.py (the gain formula, and these sentences on
    every face) and test_loop_detector_contract.py (the callers' side).

    ### The contract

    The closed loop's noise bandwidth is `bn` cycles per sample, a fixed
    function of `kp` and `ki`, provided the rest of the loop has unit gain. The
    filter cannot see the rest of the loop, so each of these is the caller's to
    deliver, and each is checkable:

    1. The error detector's slope at lock is 1 per unit of the filter's error
       input, open loop and noise free. The filter takes the error in the unit
       the control is applied in, per update: the product of the detector's
       slope and the actuator's gain, in the units they are given, is 1. A
       detector that returns radians and an oscillator that takes cycles need
       the factor of 2*pi once, after the filter (as Costas converts the
       control to cycles per sample), never inside the loop gain and never
       twice.
    2. The actuator applies the control with unit gain, once per update, `t`
       samples apart.
    3. The loop is tracking, inside the detector's linear region.
    4. The error reaches the filter and the control reaches the actuator within
       the same update: no extra delay (every update of delay widens the loop;
       docs/design/loop-filter.md sections 11 and 12).

    A loop gain K other than 1 (the detector's slope times the actuator's gain)
    scales the natural frequency and the damping each by the square root of K,
    so the noise bandwidth becomes `(4*K*zeta^2 + 1) / (4*zeta^2 + 1)` times
    `bn`: 5/3 at K = 2 and 3 at K = 4 for zeta = 0.707, and 2/3 at K = 0.5. A
    detector whose slope is 2 is the first instance found (doppler#3224). A
    detector whose slope is not 1, or rides on signal level or SNR, is scaled
    to unit slope before the filter, by dividing by its own slope; a slope that
    rides on level makes the bandwidth ride on level.

    Held by `native/validation/loop_filter_noise_bw.c` (the promise),
    `test_loop_filter_contract.py` (the gain formula, and these sentences on
    every face) and test_loop_detector_contract.py (the callers' side).

    ### Arguments

    This is the untrusted boundary — the Python constructor passes a caller's
    arbitrary doubles here — so unlike dp_loop_filter_init() it **rejects**
    anything outside the declared domain rather than computing gains from it.
    `bn = 0` is inside the domain and is accepted: it means a deliberately
    frozen loop.

    Parameters
    ----------
    bn : float, default 0.01
        Loop noise bandwidth, normalized cycles/sample, of the closed loop
        given a unit-slope detector (see the contract); >= 0 and finite
        (default 0.01).
    zeta : float, default 0.707
        Damping factor; > 0 and finite (default 0.707).
    t : float, default 1.0
        Update period in samples; > 0 and finite (default 1.0).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``bn must be >= 0, zeta
        > 0 and t > 0, and all three finite, whose loop gains come out
        finite``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import LoopFilter
    >>> obj = LoopFilter()

    """

    def __init__(
        self,
        bn: float = 0.01,
        zeta: float = 0.707,
        t: float = 1.0,
    ) -> None: ...
    def step(self, x: float, /) -> float:
        """Advance the loop one update with error x and return the control
        value the tracker should apply.

        The PI recurrence is `integ += ki*x; control = integ + kp*x`: the
        integrator accumulates the running frequency/rate estimate while the
        proportional term kp*x is the instantaneous phase nudge.

        Fed a constant error with nothing closing the loop, the integrator —
        and therefore the control — **ramps without bound**; measured at 1.84x
        between updates 200 and 400 at `bn = 0.02`. That is the accumulation
        working, not a defect, and it is what pulls a Costas/DLL/timing loop
        into lock once the loop IS closed, because a converging loop is one
        whose error is being driven to zero by the correction. Convergence is a
        property of the closed loop; this function is one term in it.

        Parameters
        ----------
        x : float
            Loop error (discriminator output) for this update.

        Returns
        -------
        float
            Control value integ+kp*x to drive the NCO / interpolator.

        Examples
        --------
        >>> from doppler.track import LoopFilter
        >>> lf = LoopFilter(bn=0.02, zeta=0.707, t=1.0)
        >>> round(lf.step(1.0), 6)   # unit error: control = ki + kp
        0.05331
        >>> round(lf.integ, 6)       # integrator now holds ki
        0.001385

        """

    def steps(
        self,
        x: npt.NDArray[np.float64],
        out: npt.NDArray[np.float64] | None = None,
    ) -> NDArray[np.float64]:
        """Filter a whole block of loop errors, returning the control value for
        each update.

        Equivalent to calling dp_loop_filter_step() once per element of x in
        order, carrying the integrator across the block, so the loop's memory
        and lock state persist from one call to the next. This is the block
        path used to run a captured error sequence through the filter in one
        shot — a plain per-element loop, not a vectorized one: the recurrence
        is sequential, so each update depends on the one before it.

        Parameters
        ----------
        x : npt.NDArray[np.float64]
            Loop-error array, one discriminator sample per update.

        Returns
        -------
        NDArray[np.float64]
            Output.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import LoopFilter
        >>> lf = LoopFilter(bn=0.05, zeta=0.707, t=1.0)
        >>> ctl = lf.steps(np.full(50, 0.1))   # constant error into the loop
        >>> round(float(ctl[0]), 4)            # first control nudge
        0.0133
        >>> round(float(ctl[-1]), 4)           # open loop: ramping
        0.0541

        """

    def configure(self, bn: float, zeta: float, t: float) -> None:
        """Recompute the loop gains for a new (bn, zeta, t); preserves the
        integrator. Raises ValueError, changing nothing, when (bn, zeta, t) is
        outside the loop's domain: bn >= 0, zeta > 0 and t > 0, all finite,
        whose loop gains come out finite.

        Recomputes the proportional and integral gains from the standard
        2nd-order form but leaves integ untouched, so a loop can be widened for
        fast acquisition and then narrowed for steady-state tracking while
        holding its accumulated frequency/rate estimate — the retune preserves
        lock.

        A (bn, zeta, t) outside dp_loop_filter_params_ok() is refused and
        changes nothing: a NaN gave gains that never recover, and a negative bn
        could zero the denominator (doppler#2103).

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalized cycles/sample (>= 0).
        zeta : float
            Damping factor (typically 0.707).
        t : float
            Update period in samples (> 0).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import LoopFilter
        >>> lf = LoopFilter(bn=0.01, zeta=0.707, t=1.0)
        >>> _ = lf.step(1.0)
        >>> before = round(lf.integ, 6)
        >>> lf.configure(0.05, 0.707, 1.0)   # widen the loop, keep lock
        >>> round(lf.integ, 6) == before     # integrator preserved
        True
        >>> round(lf.kp, 6)                  # proportional gain rose
        0.124728

        """

    def reset(self) -> None:
        """Zero the integrator; keep the configured gains.

        Clears the accumulated frequency/rate estimate (integ) back to zero but
        leaves kp / ki as configured, so the loop reacquires from a clean slate
        at its current bandwidth — the right thing when a tracker drops lock
        and must restart, without re-deriving gains.

        Examples
        --------
        >>> from doppler.track import LoopFilter
        >>> lf = LoopFilter(bn=0.02, zeta=0.707, t=1.0)
        >>> for _ in range(10):
        ...     _ = lf.step(1.0)             # ramp the integrator
        >>> round(lf.integ, 6)
        0.013849
        >>> lf.reset()
        >>> lf.integ                          # integrator cleared, gains kept
        0.0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the LoopFilter has already been destroyed.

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

        Raises ``RuntimeError`` if the LoopFilter has already been destroyed.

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
        ``RuntimeError`` if the LoopFilter has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def kp(self) -> float:
        """proportional gain (derived from bn, zeta, t)."""

    @property
    def ki(self) -> float:
        """integral gain (derived from bn, zeta, t)."""

    @property
    def integ(self) -> float:
        """integrator memory = running rate/freq estimate."""
    @integ.setter
    def integ(self, value: float) -> None: ...
    @property
    def bn(self) -> float:
        """loop noise bandwidth, normalized cycles/sample."""

    @property
    def zeta(self) -> float:
        """damping factor (1.0 = critical; 0.707 usual)."""

    @property
    def t(self) -> float:
        """update period in samples."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "LoopFilter":
        """Enter a context manager, returning this object.

        Lets a LoopFilter be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        LoopFilter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the LoopFilter.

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
class StateFilter:
    """A third-order state filter whose closed loop has noise bandwidth `bn`,
    for a loop whose rest has unit gain.

    The contract. The closed loop's noise bandwidth is `bn` cycles per
    sample, a fixed function of `kp`, `ki` and `kr`, provided the rest of
    the loop has unit gain. The filter cannot see the rest of the loop, so
    each of these is the caller's to deliver, and each is checkable:

    1. The error detector's slope at lock is 1 per unit of the filter's
       error input, open loop and noise free, in the unit the control is
       applied in per update; the radians-to-cycles factor, where the
       oscillator takes cycles, is applied once after the filter, never
       inside the loop gain.
    2. The actuator applies the control with unit gain, once per update,
       `t` samples apart.
    3. The loop is tracking, inside the detector's linear region.
    4. The error reaches the filter and the control reaches the actuator
       within the same update: the delivered bandwidth is the one asked for
       at a delay of zero.

    A loop gain K other than 1 changes the delivered bandwidth, and this
    third-order loop is also stable only for K above a lower edge near
    1/(a*b) of nominal and below an upper edge that falls with the delay
    (docs/design/loop-filter.md section 12), so a detector slope below that
    edge breaks the loop with no error reported. The second-order closed
    form (4*K*zeta^2 + 1) / (4*zeta^2 + 1) does not apply to it. A detector
    whose slope is not 1, or rides on signal level or SNR, is scaled to
    unit slope before the filter; a slope that rides on level makes the
    bandwidth ride on level.

    Held by the state filter's own tests for the promise,
    test_loop_filter_contract.py for these sentences on every face, and the
    test_loop_detector_contract.py for the callers' side.

    ### The contract

    The closed loop's noise bandwidth is `bn` cycles per sample, a fixed
    function of `kp`, `ki` and `kr`, provided the rest of the loop has unit
    gain. The filter cannot see the rest of the loop, so each of these is the
    caller's to deliver, and each is checkable:

    1. The error detector's slope at lock is 1 per unit of the filter's error
       input, open loop and noise free, in the unit the control is applied in
       per update; the radians-to-cycles factor, where the oscillator takes
       cycles, is applied once after the filter, never inside the loop gain.
    2. The actuator applies the control with unit gain, once per update, `t`
       samples apart.
    3. The loop is tracking, inside the detector's linear region.
    4. The error reaches the filter and the control the actuator within the
       same update: the delivered bandwidth is the one asked for at a delay of
       zero.

    A loop gain K other than 1 changes the delivered bandwidth, and this
    third-order loop is also stable only for K above a lower edge near
    `1/(a*b)` of nominal and below an upper edge that falls with the delay
    (docs/design/loop-filter.md section 12), so a detector slope below that
    edge breaks the loop with no error reported. The second-order closed form
    `(4*K*zeta^2 + 1) / (4*zeta^2 + 1)` does not apply to it. A detector whose
    slope is not 1, or rides on signal level or SNR, is scaled to unit slope
    before the filter; a slope that rides on level makes the bandwidth ride on
    level.

    Held by the state filter's own tests for the promise,
    `test_loop_filter_contract.py` for these sentences on every face, and the
    test_loop_detector_contract.py for the callers' side.

    ### Arguments

    Parameters
    ----------
    bn : float, default 0.01
        Loop noise bandwidth, normalized cycles/sample, of the closed loop
        given a unit-slope detector (see the contract); >= 0 (default 0.01).
        `bn = 0` is a deliberately frozen loop.
    t : float, default 1.0
        Update period in samples; > 0 (default 1.0).

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``bn must be >= 0 and t > 0, both finite, with
        bn*t inside the domain`` when it gives none.

    Examples
    --------
    >>> from doppler.track import StateFilter
    >>> sf = StateFilter(bn=0.01, t=1.0)
    >>> round(sf.kp, 6), round(sf.ki, 6)   # the gains follow from bn and t
    (0.023622, 0.000279)
    >>> sf.integ, sf.rate                  # both estimates start at zero
    (0.0, 0.0)
    >>> StateFilter(bn=0.5)                # bn*t past the stability bound
    Traceback (most recent call last):
        ...
    ValueError: bn*t is above the largest the filter accepts, the bound the third-order loop is stable to

    """

    def __init__(self, bn: float = 0.01, t: float = 1.0) -> None: ...
    def step(self, x: float, /) -> float:
        """Advance the loop one update with error x and return the control
        value the tracker should apply.

        `rate += kr*x; integ += rate + ki*x; control = integ + kp*x`. It also
        averages the rate and advances the mark, neither of which the control
        depends on. Inline, with no test of its input: this is the hot step of
        a tracking loop.

        Parameters
        ----------
        x : float
            Loop error (discriminator output) for this update.

        Returns
        -------
        float
            Control value `integ + kp*x`.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.02, t=1.0)
        >>> round(sf.step(1.0), 6)             # unit error: kr + ki + kp
        0.047602
        >>> round(sf.rate, 8), round(sf.integ, 8)
        (1.257e-05, 0.00109406)

        """

    def steps(
        self,
        x: npt.NDArray[np.float64],
        out: npt.NDArray[np.float64] | None = None,
    ) -> NDArray[np.float64]:
        """Filter a block of loop errors, one control value per update.

        Equivalent to dp_state_filter_step() once per element in order,
        carrying both accumulators across the block.

        Parameters
        ----------
        x : npt.NDArray[np.float64]
            Loop-error array, one discriminator sample per update.

        Returns
        -------
        NDArray[np.float64]
            Output.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.05, t=1.0)
        >>> ctl = sf.steps(np.full(50, 0.1))   # constant error into the loop
        >>> round(float(ctl[0]), 4)            # the first nudge
        0.0117
        >>> round(float(ctl[-1]), 4)           # open loop: ramping
        0.0638

        """

    def configure(self, bn: float, t: float) -> None:
        """Recompute the gains for a new (bn, t); preserves the frequency and
        rate estimates. Raises ValueError, changing nothing, when (bn, t) is
        outside the domain.

        As dp_loop_filter_configure() does for the second-order filter: widen
        to acquire, narrow to track, holding the estimates, the mark and the
        averaging time. A `(bn, t)` outside dp_state_filter_params_ok() is
        refused and changes nothing. The rates are per update: after a change
        of t the owner seeds them again.

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalized cycles/sample.
        t : float
            Update period in samples.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure refused (bn, t): t must be positive and finite, bn
            finite and >= 0, and bn*t inside the domain; nothing changed``,
            with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.01, t=1.0)
        >>> _ = sf.step(1.0)
        >>> before = sf.rate
        >>> sf.configure(0.05, 1.0)            # widen the loop, keep lock
        >>> sf.rate == before                  # the estimates are preserved
        True
        >>> round(sf.kp, 6)                    # the gains rose
        0.111058

        """

    def reset(self) -> None:
        """Zero the frequency and rate estimates and the mark; keep the
        configured gains and averaging time.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.02, t=1.0)
        >>> for _ in range(10):
        ...     _ = sf.step(1.0)               # open loop: both estimates ramp
        >>> round(sf.integ, 6), round(sf.rate, 6)
        (0.011506, 0.000126)
        >>> sf.reset()
        >>> sf.integ, sf.rate                  # cleared, gains kept
        (0.0, 0.0)

        """

    def seed(self, integ: float, rate: float) -> None:
        """Start the filter on a known frequency and rate: sets the estimates
        and the mark, and starts the rate's average over.

        Sets the estimates, the rate's average and the mark, so a coast before
        the first dp_state_filter_mark() runs on the seed. integ is the
        frequency at the last update: the next step or coast adds rate to it.
        Writing integ or rate directly moves the live estimate only.

        The average starts over: rate is what a coast runs on until the first
        step, and no part of the average after it.

        Parameters
        ----------
        integ : float
            Frequency, control units per update.
        rate : float
            Its slope, control units per update per update (R Hz/s at an update
            period of T seconds is `R * T^2`).

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.01, t=1.0)
        >>> sf.seed(0.5, 0.25)
        >>> sf.coast(), sf.coast()             # it runs on the seed
        (0.75, 1.0)

        """

    def set_rate_average(self, t_avg: float) -> None:
        """Set the time, in samples, the rate a coast runs on is averaged over;
        0 is no averaging. Raises ValueError, changing nothing, when it is
        negative or not finite.

        dp_state_filter_mark() holds a first-order average of rate with this
        time constant. The loop's own output does not depend on it. A long
        average lowers the noise of a coast (dp_state_filter_coast_noise()) and
        follows a rate that changes later (dp_state_filter_coast_lag()). The
        average itself is kept across the call; with 0 the mark holds rate as
        it is.

        The average starts at the first step after dp_state_filter_seed(),
        dp_state_filter_reset(), dp_state_filter_init() or no averaging. At
        first it is the plain mean of the rates since, each new one weighed 1,
        1/2, 1/3 and so on, until that weight has fallen to the average's own;
        from there it is the first-order average. So the seeded rate is in it
        only through what the loop still holds of it. The price is paid by a
        seed that was right: before the mean is as long as the average, a coast
        has more noise than one on the seed would have.

        Parameters
        ----------
        t_avg : float
            Averaging time in samples, finite and >= 0; 0 is none.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``t_avg must be finite and >= 0; nothing changed``, with the return
            code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.01, t=1.0)
        >>> sf.t_avg                           # none unless asked for
        0.0
        >>> sf.set_rate_average(900.0)
        >>> sf.t_avg
        900.0

        """

    def mark(self) -> None:
        """Trust the present estimate: a later coast runs on it. Not an update.

        Holds the frequency and the averaged rate, with the weight a new rate
        has in that average. Call it after the step whose estimate is good. It
        is not an update: it does not advance the filter.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.05, t=1.0)
        >>> _ = sf.step(1.0)
        >>> sf.mark()
        >>> (sf.held_integ, sf.held_rate) == (sf.integ, sf.rate)
        True
        >>> _ = sf.step(5.0)                   # noise: never marked
        >>> sf.held_integ == sf.integ
        False

        """

    def step_held(self, x: float, /) -> float:
        """Advance one update with a measurement and the rate held: a
        second-order loop on a known ramp, for pulling in after a coast.

        `integ += rate + ki*x; control = integ + kp*x`: dp_state_filter_step()
        with the rate and its average left as they are. It is a second-order
        loop, of damping 0.707, on a ramp taken as known, so it has no lower
        gain edge and an error it takes in while pulling in does not move the
        rate. It follows a signal whose rate is the one held; on another it has
        the second-order loop's steady error, `dr / ki` for a rate dr off, and
        past the detector's range it does not pull in at all. So its caller
        limits how long it runs.

        Parameters
        ----------
        x : float
            Loop error (discriminator output) for this update.

        Returns
        -------
        float
            Control value `integ + kp*x`.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.05, t=1.0)
        >>> sf.seed(0.0, 0.5)
        >>> _ = sf.step_held(3.0)              # the error moves the frequency
        >>> sf.integ > 0.5, sf.rate            # and not the rate
        (True, 0.5)

        """

    def coast(self) -> float:
        """Advance one update without a measurement, on the marked estimate,
        and return the frequency.

        It is dp_state_filter_step() with an error of zero, taken from the
        marked estimate, so it follows a constant rate exactly. Whatever steps
        ran since the mark are discarded, from the rate's average too, which
        goes on from where the mark left it; and a second coast starts where an
        unbroken one would be. Repeat it for as long as the signal is away; the
        next step ends it and carries on from the frequency it reached.

        Exactly one of step, step_held and coast belongs to each update. The
        filter cannot see a broken count. An update with none leaves the live
        and the marked frequency one rate and one held_rate short. An update
        with both advances the mark twice, so it is one held_rate ahead, and
        the live estimate is what the later of the two calls made of it.

        Returns
        -------
        float
            Control value: the marked frequency at this update.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.05, t=1.0)
        >>> sf.seed(0.0, 0.5)
        >>> sf.coast(), sf.coast()
        (0.5, 1.0)
        >>> _ = sf.step(3.0)                   # an update on noise, not marked
        >>> sf.coast()                         # as if it had coasted throughout
        2.0

        """

    def coast_noise(
        self,
        s: float,
        n: int,
        s_d: float = 0.0,
        d: int = 0,
    ) -> float:
        """Rms frequency error a coast ends with from detector noise: `s` on
        the signal, `n` updates since the mark, and `d` updates at `s_d` on
        noise alone before it. NaN for a frozen loop.

        Exact for this filter in a loop of unit gain and no delay whose
        detector error is white: the covariance of the settled discrete loop,
        carried through the updates given. The loop has run on a signal long
        enough for itself and the average to settle, then d updates on noise
        alone before the mark (a lock flag falls after the signal does), then n
        updates after it. It costs one Lyapunov solve and a loop over d: a
        sizing call, not one for every update.

        Parameters
        ----------
        s : float
            Rms of the detector's error an update, on the signal.
        n : int
            Updates since the mark.
        s_d : float, default 0.0
            Rms of the detector's error an update, on noise alone.
        d : int, default 0
            Updates on noise alone before the mark; 0 for none.

        Returns
        -------
        float
            Rms error of the frequency, control units per update, or NaN where
            the settled loop has none (a frozen loop).

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.01, t=1.0)
        >>> raw = sf.coast_noise(0.1, 900)
        >>> sf.set_rate_average(900.0)
        >>> sf.coast_noise(0.1, 900) < raw / 4 # averaging the rate pays
        True

        """

    def coast_lag(self, j: float, n: int) -> float:
        """Frequency error a coast ends with, `n` updates since the mark, when
        the rate itself changes by `j` every update.

        A rate that changes by j every update leaves the settled estimate
        behind by a fixed amount, and the coast adds what the held rate misses:
        `j * (kp/kr + n*(ki/kr + (1-g)/g) + n*(n+1)/2)`, with `g` the average's
        weight. It is exact, and 0 on a constant rate.

        Parameters
        ----------
        j : float
            Change of the rate per update.
        n : int
            Updates since the mark.

        Returns
        -------
        float
            The frequency the input has while the control is applied, less the
            control, in control units per update; infinite, with the sign of j,
            for a frozen loop.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.01, t=1.0)
        >>> sf.coast_lag(0.0, 900)             # a constant rate is followed
        0.0

        """

    def bandwidth(self, delay: float = 0.0, gain: float = 1.0) -> float:
        """Exact delivered noise bandwidth of this loop, in cycles per update,
        for a detector delay of `delay` updates and a loop gain of `gain` times
        nominal. NaN when the loop is not stable there.

        Parameters
        ----------
        delay : float, default 0.0
            Detector delay in updates.
        gain : float, default 1.0
            Loop gain as a multiple of nominal.

        Returns
        -------
        float
            Cycles per update, or NaN if not stable there.

        See Also
        --------
        dp_state_filter_loop_bandwidth()

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.03, t=1.0)
        >>> round(sf.bandwidth(), 6)           # delay 0: the bandwidth asked for
        0.03
        >>> round(sf.bandwidth(delay=1.0), 6)  # one update of detector delay
        0.032646
        >>> sf.bandwidth(gain=0.05)            # unstable: no bandwidth
        nan

        """

    def stable(self, delay: float = 0.0, gain: float = 1.0) -> bool:
        """Whether this loop is stable for a detector delay of `delay` updates
        and a loop gain of `gain` times nominal.

        Parameters
        ----------
        delay : float, default 0.0
            Detector delay in updates.
        gain : float, default 1.0
            Loop gain as a multiple of nominal.

        Returns
        -------
        bool
            true if stable, false if not.

        See Also
        --------
        dp_state_filter_loop_stable()

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.12, t=1.0)   # the bound itself
        >>> sf.stable(delay=2.0, gain=2.0)     # worst corner of the rectangle
        True
        >>> sf.stable(delay=2.0, gain=400.0)   # a detector slope far too high
        False
        >>> sf.stable(gain=0.05)               # ...and far too low
        False

        """

    def margins(self, delay: float = 0.0) -> StateFilterMargins:
        """The loop gains, as multiples of nominal, between which this loop is
        stable at a detector delay of `delay` updates, with its phase margin in
        degrees and its delay margin in updates. NaN in every field when it is
        not stable there.

        Parameters
        ----------
        delay : float, default 0.0
            Detector delay in updates, from 0 to DP_STATE_FILTER_DELAY_LIMIT.

        Returns
        -------
        StateFilterMargins
            The margins, or NaN in every field if the loop is not stable there.

        See Also
        --------
        dp_state_filter_loop_margins()

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> sf = StateFilter(bn=0.01, t=1.0)
        >>> m = sf.margins(delay=0.5)          # averaged over an update
        >>> round(m.gain_low, 3), round(m.gain_high, 1)
        (0.25, 83.7)
        >>> round(m.phase_deg, 1), round(m.delay, 1)
        (59.3, 43.2)

        """

    def settle_time(self, delay: float = 0.0, eps: float = 0.02) -> float:
        """Samples until the phase error of a phase step stays at or under
        `eps` of it, for a detector delay of `delay` updates. Infinity for a
        loop that does not settle.

        dp_state_filter_loop_settle_time() times the update period. `t_avg` is
        not in it: the averaged rate is what a coast runs on and feeds no
        detector while the loop tracks.

        Parameters
        ----------
        delay : float, default 0.0
            Detector delay in updates, >= 0.
        eps : float, default 0.02
            The error called settled, as a fraction of the step, > 0.

        Returns
        -------
        float
            The samples; infinity for a loop that does not settle.

        Examples
        --------
        >>> from doppler.track import StateFilter
        >>> StateFilter(bn=0.01, t=1.0).settle_time()
        566.0
        >>> StateFilter(bn=0.0001, t=100.0).settle_time(delay=2.25)
        55800.0
        >>> StateFilter(bn=0.0).settle_time()      # a frozen loop
        inf

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the StateFilter has already been destroyed.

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

        Raises ``RuntimeError`` if the StateFilter has already been destroyed.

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
        ``RuntimeError`` if the StateFilter has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def kp(self) -> float:
        """proportional gain (from bn, t)."""

    @property
    def ki(self) -> float:
        """frequency-path gain (from bn, t)."""

    @property
    def kr(self) -> float:
        """rate-path gain (from bn, t)."""

    @property
    def integ(self) -> float:
        """frequency estimate, control units per update."""
    @integ.setter
    def integ(self, value: float) -> None: ...
    @property
    def rate(self) -> float:
        """slope of the frequency estimate: control units per update per update
        (a Doppler rate R in Hz/s at an update period T in seconds is R * T^2
        cycles per update per update).
        """
    @rate.setter
    def rate(self, value: float) -> None: ...
    @property
    def bn(self) -> float:
        """loop noise bandwidth, normalized cycles/sample."""

    @property
    def t(self) -> float:
        """update period in samples."""

    @property
    def t_avg(self) -> float:
        """averaging time in samples; 0 is no averaging."""

    @property
    def rate_avg(self) -> float:
        """running average of rate, what mark() holds."""

    @property
    def held_integ(self) -> float:
        """the mark's frequency, brought up to this update."""

    @property
    def held_rate(self) -> float:
        """the mark's rate."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "StateFilter":
        """Enter a context manager, returning this object.

        Lets a StateFilter be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        StateFilter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the StateFilter.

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
class KalmanStateFilter:
    """The third-order loop filter whose gains come from a Kalman covariance
    recursion instead of being held: the loop of `StateFilter`, sized from the
    signal. Give the rms detector error when the loop is locked (`sigma_e`) and
    the rms change of the rate per update (`sigma_a`), in the loop's own units,
    or a bandwidth alone (`bn`); the steady-state bandwidth follows from their
    ratio. An optional initial frequency uncertainty (`sigma_f0`) gives a
    high-gain start that settles a frequency step about 1.7 times as fast,
    within a cap the constructor enforces. `step` and `steps` take loop errors
    and return control values; `kp`, `ki`, `kr` are the gains in force now.

    The figures form is sigma_e and sigma_a both > 0 with bn 0; the automatic
    form is bn > 0 with sigma_e, sigma_a and sigma_f0 all 0. Both or neither is
    refused.

    Parameters
    ----------
    sigma_e : float, default 0.0
        RMS detector error when the loop is locked, in the loop's error units
        per update. With `sigma_a`: the figures form. Leave 0 for the automatic
        case (`bn`).
    sigma_a : float, default 0.0
        RMS change of the rate per update, in the same units per update per
        update. With `sigma_e`: the figures form.
    t : float, default 1.0
        Update period in samples.
    sigma_f0 : float, default 0.0
        Initial frequency uncertainty (figures form), 0 for the steady state:
        at least the steady state's own frequency deviation and at most the
        largest start whose gains stay inside the stability rectangle (5 times
        it up to bn*t 0.04, less above).
    bn : float, default 0.0
        The automatic case: the noise bandwidth in cycles per sample, with `t`,
        and no `sigma_e`, `sigma_a` or `sigma_f0`. The steady-state gains of
        the optimal filter with that exact bandwidth, from the first update.

    Raises
    ------
    ValueError
        If construction fails. The exception message is the reason the
        constructor gives, or ``give sigma_e and sigma_a, or bn alone, in
        range`` when it gives none.

    Examples
    --------
    >>> from doppler.track import KalmanStateFilter
    >>> k = KalmanStateFilter(bn=0.01)             # the automatic case
    >>> round(k.bandwidth(), 6)
    0.01
    >>> k.stable()
    True
    >>> f = KalmanStateFilter(sigma_e=1.0, sigma_a=1e-3)   # the two figures
    >>> round(f.bandwidth(), 4)
    0.0904
    >>> KalmanStateFilter()                        # neither form
    Traceback (most recent call last):
        ...
    ValueError: give sigma_e and sigma_a, or bn alone

    """

    def __init__(
        self,
        sigma_e: float = 0.0,
        sigma_a: float = 0.0,
        t: float = 1.0,
        sigma_f0: float = 0.0,
        bn: float = 0.0,
    ) -> None: ...
    def reset(self) -> None:
        """Return to the start: the estimates zero and the covariance back to
        the one the filter began with. The noise figures are kept.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import KalmanStateFilter
        >>> k = KalmanStateFilter(bn=0.01)
        >>> _ = k.steps(np.full(50, 0.1))
        >>> round(k.integ, 4)
        0.0016
        >>> k.reset()
        >>> k.integ
        0.0

        """

    def step(self, x: float, /) -> float:
        """One update, the call to use: the loop's three lines on the gains in
        force, then the covariance advanced and the gains refreshed. Inline,
        over dp_state_filter_kalman_update().

        Parameters
        ----------
        x : float
            Input.

        Returns
        -------
        float
            The control value `integ + kp*e`.

        Examples
        --------
        >>> from doppler.track import KalmanStateFilter
        >>> k = KalmanStateFilter(bn=0.01)
        >>> round(k.step(0.1), 4)             # the first nudge
        0.0024

        """

    def steps(
        self,
        x: npt.NDArray[np.float64],
        out: npt.NDArray[np.float64] | None = None,
    ) -> NDArray[np.float64]:
        """A block of updates, equivalent to dp_state_filter_kalman_step() once
        per element.

        Parameters
        ----------
        x : npt.NDArray[np.float64]
            Loop errors.

        Returns
        -------
        NDArray[np.float64]
            Output.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import KalmanStateFilter
        >>> k = KalmanStateFilter(bn=0.01)
        >>> y = k.steps(np.full(50, 0.1))     # constant error: open loop, ramping
        >>> round(float(y[0]), 4), round(float(y[-1]), 4)
        (0.0024, 0.004)

        """

    def configure(
        self,
        sigma_e: float = 0.0,
        sigma_a: float = 0.0,
        t: float = 0.0,
        sigma_f0: float = 0.0,
        bn: float = 0.0,
    ) -> None:
        """Change the figures (or `bn` alone), keeping the frequency and rate
        estimates; the covariance restarts from the new steady state, so a
        retune restarts the gain schedule while the estimates carry. An
        argument of 0 keeps its current value (`sigma_f0` 0 is the steady
        state), so a call names only what changes. A filter built from `bn`
        holds the figures that bandwidth implies (`sigma_e` 1), a call with
        `bn` replaces the stored figures by those it implies, and `bn` may not
        be mixed with the figures. With no arguments the gains go to the steady
        state at once and the estimates carry (this ends a high-gain start
        early); `configure(sigma_f0=x)` alone re-opens the gains with the same
        figures. Raises ValueError, changing nothing, outside the domain.

        A retune restarts the gain schedule; the estimates carry: the
        covariance restarts from the new steady state (scaled by the start
        sigma_f0 means), the gains follow it, and `integ` and `rate` are
        untouched. An argument of 0 keeps its current value (sigma_f0 0 is the
        steady state), so a call names only what changes. bn alone is the
        automatic case and may not be mixed with the figures. A call outside
        the domain (dp_state_filter_kalman_params_ok()) changes nothing.

        Three behaviors, all in the blob (q, r and t are reject keys, the start
        is P0):

        - The automatic case holds the figures its bandwidth implies, with
          `sigma_e` 1 (the detector's rms as the unit) and `sigma_a` the square
          root of the noise ratio that bandwidth selects; a figures-form call
          that names one figure keeps the other at that implied value.
        - A call with bn replaces the stored figures by those the bandwidth
          implies: a figures-form call that follows keeps the implied `r` and
          `q`, not the ones the filter was built with.
        - A call with every argument 0 puts the gains at the steady state at
          once and keeps the estimates: it ends a high-gain start early, once
          the loop has pulled in, without changing the design. `configure (k,
          0, 0, 0, f, 0)` with a frequency uncertainty f alone does the
          opposite and re-opens the gains with the same figures, as after a
          loss of lock.

        Parameters
        ----------
        sigma_e : float, default 0.0
            RMS detector error when locked, 0 to keep.
        sigma_a : float, default 0.0
            RMS change of the rate per update, 0 to keep.
        t : float, default 0.0
            Update period in samples, 0 to keep.
        sigma_f0 : float, default 0.0
            Frequency uncertainty, 0 for the steady state.
        bn : float, default 0.0
            Noise bandwidth in cycles per sample (automatic form), 0 for the
            figures form.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure refused: name sigma_e and sigma_a (and optionally
            sigma_f0), or bn alone, with t positive and finite and the result
            inside the domain; nothing changed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import KalmanStateFilter
        >>> k = KalmanStateFilter(bn=0.01)
        >>> _ = k.steps(np.full(50, 0.1))
        >>> k.configure(bn=0.02)               # widen the loop, keep lock
        >>> round(k.integ, 4), round(k.bn, 4)
        (0.0016, 0.02)

        """

    def bandwidth(self, delay: float = 0.0, gain: float = 1.0) -> float:
        """Exact delivered noise bandwidth of this loop AT THE GAINS IN FORCE
        NOW, in cycles per update, for a detector delay of `delay` updates and
        a loop gain of `gain` times nominal; the loop it would be if the gains
        stopped changing. NaN when that loop is not stable there.

        Parameters
        ----------
        delay : float, default 0.0
            Detector delay in updates.
        gain : float, default 1.0
            Loop gain as a multiple of nominal.

        Returns
        -------
        float
            Cycles per update, NaN where the frozen loop is not stable.

        Examples
        --------
        >>> from doppler.track import KalmanStateFilter
        >>> k = KalmanStateFilter(bn=0.01)
        >>> round(k.bandwidth(delay=1.0), 4)   # a detector delay of one update
        0.0103

        """

    def stable(self, delay: float = 0.0, gain: float = 1.0) -> bool:
        """Whether the loop at the gains in force now is stable for a detector
        delay of `delay` updates and a loop gain of `gain` times nominal. A
        statement about frozen gains, not about the converging loop.

        Parameters
        ----------
        delay : float, default 0.0
            Detector delay in updates.
        gain : float, default 1.0
            Loop gain as a multiple of nominal.

        Returns
        -------
        bool
            true where the frozen loop is stable.

        Examples
        --------
        >>> from doppler.track import KalmanStateFilter
        >>> KalmanStateFilter(bn=0.01).stable(delay=2.0)
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the KalmanStateFilter has already been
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

        Raises ``RuntimeError`` if the KalmanStateFilter has already been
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
        ``RuntimeError`` if the KalmanStateFilter has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def kp(self) -> float:
        """Proportional gain in force now (rewritten each update)."""

    @property
    def ki(self) -> float:
        """Integral gain in force now."""

    @property
    def kr(self) -> float:
        """Rate gain in force now."""

    @property
    def integ(self) -> float:
        """The frequency estimate."""

    @property
    def rate(self) -> float:
        """The rate estimate."""

    @property
    def bn(self) -> float:
        """The steady-state noise bandwidth in cycles per sample."""

    @property
    def t(self) -> float:
        """The update period in samples."""

    @property
    def sigma_f(self) -> float:
        """The steady state's frequency deviation for these figures, in the
        loop's units: the lowest `sigma_f0` accepted; the highest is 5 times it
        up to bn*t 0.04 and less above (see the validation report).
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

    def __enter__(self) -> "KalmanStateFilter":
        """Enter a context manager, returning this object.

        Lets a KalmanStateFilter be used in a `with` statement so its C
        resources are released deterministically on exit rather than at
        collection time.

        Returns
        -------
        KalmanStateFilter
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the KalmanStateFilter.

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
class Costas:
    """Costas component.

    Parameters
    ----------
    bn : float, default 0.05
        Loop noise bandwidth, of the closed loop given a unit-slope detector
        (see LoopFilter). The detector's slope is 1 per radian at every signal
        level and falls below 1 as the SNR per symbol falls (about 0.6 at 0 dB
        for BPSK), so the delivered loop is narrower at low SNR.
    zeta : float, default 0.707
        zeta constructor parameter.
    init_norm_freq : float, default 0.0
        init_norm_freq constructor parameter.
    tsamps : int, default 64
        tsamps constructor parameter.
    bn_fll : float, default 0.0
        bn_fll constructor parameter.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Costas: invalid
        parameter (need bn >= 0 and zeta > 0, both finite, whose loop gains
        come out finite, and bn_fll >= 0 and finite)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import Costas
    >>> obj = Costas()

    """

    def __init__(
        self,
        bn: float = 0.05,
        zeta: float = 0.707,
        init_norm_freq: float = 0.0,
        tsamps: int = 64,
        bn_fll: float = 0.0,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """De-rotate a cf32 block with the integer-NCO carrier, coherently
        integrate over each tsamps-sample symbol, run the decision-directed
        Costas discriminator, and emit one complex prompt symbol per symbol.

        The streaming Python face of the loop. For every input sample it wipes
        the (tracked) carrier off x with the integer-phase NCO, sums the result
        into the coherent integrate-and-dump accumulator, and on each symbol
        boundary (one every tsamps samples) dumps the accumulator as the
        prompt, runs the BPSK Costas discriminator to steer the NCO frequency
        and phase, and appends the mean-scaled prompt to the output. Loop state
        carries across calls, so a long capture can be fed block by block;
        exactly one prompt symbol comes out per tsamps input samples.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input samples, one complex baseband sample each.
        out : npt.NDArray[np.complex64] | None
            Prompt-symbol output buffer.

        Returns
        -------
        NDArray[np.complex64]
            Number of prompt symbols written to out (one per tsamps input
            samples). On the Python face this is the recovered-symbol array.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Costas
        >>> tsamps = 16
        >>> rng = np.random.default_rng(1)
        >>> bits = rng.integers(0, 2, 4000) * 2 - 1
        >>> sig = np.repeat(bits.astype(np.complex64), tsamps)
        >>> k = np.arange(len(sig))
        >>> rx = (sig * np.exp(2j * np.pi * 0.003 * k)).astype(np.complex64)
        >>> c = Costas(bn=0.05, zeta=0.707, tsamps=tsamps)
        >>> sym = c.steps(rx)             # one prompt per tsamps samples
        >>> sym.shape
        (4000,)
        >>> round(c.norm_freq, 4)         # pulled onto the 0.003 residual
        0.003
        >>> c.lock_metric > 0.9
        True

        """

    def steps_max_out(self) -> int:
        """Output capacity hint for dp_costas_steps(): always 0.

        The output is one prompt per tsamps inputs, so it never exceeds the
        input length; size out to the input length. A partial symbol carries
        across calls, so a block of `n` samples emits `(acc_n + n) / tsamps`
        prompts (integer division), up to one more than `n / tsamps`; a prompt
        past max_out still steers the loop but is dropped.

        Returns
        -------
        int
            0 (no state-derived bound).
        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context and register the carrier
        loop's probes on it. Registers seven probes, emitted once per dumped
        symbol and further thinned by decim: "<prefix>.lock" (the |Re P|/|P|
        lock-metric EMA, 1 = phase-locked), "<prefix>.e" (the PLL discriminator
        output — the loop stress), "<prefix>.freq" (the NCO's frequency
        register, which holds the loop filter's integrator: the loop's
        frequency memory, cycles/sample), "<prefix>.locked" (the verify-counted
        lock decision, 0/1 — see dp_costas_configure_lock) and "<prefix>.nco"
        (the complete loop-filter output, the integrator plus the proportional
        term, cycles/sample — dp_costas_get_nco_freq(); its mean rides a
        frequency ramp with no lag, where ".freq" lags by the loop's ramp
        error), "<prefix>.freq_rate" (the norm_rate property: the third-order
        filter's rate, cycles/sample^2 — dp_costas_get_norm_rate(); a loop's
        complete output includes every integrator) and "<prefix>.order" (the
        order property, 2 or 3, so a capture shows when a switch happened).
        Both are registered and emitted at either order, ".freq_rate" reading
        exactly 0 at order 2, which holds no rate: the order can change on a
        live, attached loop (dp_costas_set_order()), so a probe present only at
        order 3 would make the probe table depend on when the attach happened.
        Passing NULL detaches.

        A record's `n` is the input sample whose arrival completed the symbol,
        whatever blocks the input came in: the probes are on the enable
        "<prefix>.symbol", numbered from the attach, and from a reset or a
        restored state on. "<prefix>.locked" is a flag and is recorded when it
        changes, not at every symbol (dp_tlm_probe_state()). Setup path, never
        hot: call before the producer thread starts stepping; the context is
        borrowed and must outlive the attachment (SPSC rules in
        dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "car" or "ch0.car"; at most 21 characters,
            since "<prefix>.freq_rate" must fit the 31-character probe name.
        decim : int, default 1
            Emit every decim-th symbol; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Costas
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> c = Costas(bn=0.05, zeta=0.707, tsamps=64)
        >>> c.set_telemetry(tlm, "car")
        >>> sorted(tlm.probe_names)
        ['car.e', 'car.freq', 'car.freq_rate', 'car.lock', 'car.locked', 'car.nco', 'car.order']
        >>> x = np.ones(64 * 100, dtype=np.complex64)
        >>> _ = c.steps(x)
        >>> recs = tlm.read_dict()   # of a value, one per dumped symbol
        >>> len(recs["car.e"]), len(recs["car.order"])
        (100, 100)
        >>> len(recs["car.locked"])   # of a flag, its first and each change
        2

        """

    def configure(self, bn: float, zeta: float) -> None:
        """Recompute the loop gains for a new (bn, zeta); preserves the
        frequency/phase estimate. Raises ValueError, changing nothing, when
        (bn, zeta) is outside the loop filter's domain: bn >= 0 and zeta > 0,
        both finite, with finite gains.

        Re-derives the PI coefficients from the loop bandwidth and damping and
        installs them live. The NCO frequency, phase and loop integrator are
        left untouched, so a converged loop keeps tracking straight through the
        re-tune — narrow the bandwidth once pulled in for lower phase jitter,
        or widen it to chase a faster-moving residual.

        At order 3 both filters are retuned and both keep their estimates
        (frequency, and the third-order filter's rate); zeta reaches only the
        second-order filter, which has the damping argument.

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalised to the symbol rate.
        zeta : float
            Damping factor (1.0 = critical; 0.707 usual).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import Costas
        >>> c = Costas(bn=0.05, zeta=0.707, init_norm_freq=0.01, tsamps=16)
        >>> c.configure(0.02, 1.0)              # narrow the loop, over-damp
        >>> (round(c.bn, 3), round(c.norm_freq, 3))  # new gains, est kept
        (0.02, 0.01)

        """

    def configure_lock(
        self,
        up_thresh: float,
        down_thresh: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune the carrier lock detector: locked flips up after n_up
        consecutive dumped symbols with the lock-metric EMA above up_thresh,
        and drops after n_down consecutive symbols below down_thresh (level +
        time hysteresis; see detection.LockDet). The defaults (0.85/0.78, 8 up
        / 32 down) derive from the metric's no-carrier statistics: |Re P|/|P|
        averages 2/pi (~0.64) under H0 with an EMA-smoothed std of ~0.07, so
        the declare threshold sits ~3 sigma above the no-carrier mean. A live
        lock survives the re-tune; the in-flight verify run restarts.

        The always-on lock decision steps a verify-counted detector
        (lockdet_core.h) on the |Re P|/|P| lock-metric EMA once per dumped
        symbol: `locked` flips up after n_up consecutive symbols with the
        metric above up_thresh and drops after n_down consecutive symbols below
        down_thresh. The defaults derive from the metric's own H0 statistics —
        with no carrier, |Re P|/|P| = |cos(theta)| for a uniform theta, whose
        mean is 2/pi (~0.637) and per-symbol std ~0.31; the
        DP_COSTAS_LOCK_ALPHA = 0.1 EMA reduces that to ~0.071, so the default
        declare threshold 0.85 sits ~3 sigma above the no-carrier mean, with
        the drop threshold at 0.78 for level hysteresis and 8-up/32-down verify
        counts for time hysteresis (declare fast, drop reluctantly — the EMA
        already correlates adjacent looks, so the counts guard against
        band-edge dwell rather than compounding i.i.d. probabilities). A live
        lock survives the re-tune; the in-flight verify run restarts.

        Parameters
        ----------
        up_thresh : float
            Declare threshold on the lock-metric EMA.
        down_thresh : float
            Drop threshold (<= up_thresh for level hysteresis).
        n_up : int
            Consecutive above-threshold symbols to declare; clamped to >= 1.
        n_down : int
            Consecutive below-threshold symbols to drop; clamped to >= 1.

        Examples
        --------
        >>> from doppler.track import Costas
        >>> c = Costas(bn=0.05, zeta=0.707, tsamps=64)
        >>> c.locked
        False
        >>> c.configure_lock(0.9, 0.8, 4, 16)   # tighter declare, faster drop

        """

    def set_order(self, order: int, bn: float) -> None:
        """Select the active loop filter on a live loop: order 2 (the PI loop
        every Costas starts on) or order 3 (StateFilter, which also tracks the
        carrier's rate), at loop bandwidth bn. The frequency estimate carries
        across; a new order-3 rate starts at 0 (norm_rate seeds one). Raises
        ValueError, changing nothing, for an order other than 2 or 3, a bn
        outside the loop's domain (bn >= 0 and finite at either order, and at
        most 0.12 at order 3), or order 3 while bn_fll > 0.

        What carries across (docs/design/costas.md section 3.2):

        - 2 to 3: the third-order filter is initialised at bn and takes the
          frequency estimate `lf.integ`; its rate starts at 0
          (dp_costas_set_norm_rate() seeds one).
        - 3 to 2: the PI loop takes the third-order filter's frequency
          estimate; the rate is dropped.
        - Either way, and to the same order: `lf` is retuned to (bn, the
          retained zeta), keeping its estimate; the NCO's phase and frequency,
          the lock metric and decision, the FLL's previous prompt and the
          integrate-and-dump are untouched, so the NCO frequency is continuous.

        Costas never chooses the order; the embedder does.

        Parameters
        ----------
        order : int
            2 or 3.
        bn : float
            Loop noise bandwidth per update: in dp_loop_filter_params_ok() at
            the retained zeta, and at order 3 also in
            dp_state_filter_params_ok() at `t = 1`, which bounds it at 0.12.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``Costas.set_order: order must be 2 or 3, bn >= 0 and finite (at
            most 0.12 at order 3), and bn_fll must be 0 for order 3``, with the
            return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import Costas
        >>> c = Costas(bn=0.05, zeta=0.707, init_norm_freq=0.01, tsamps=16)
        >>> c.set_order(3, 0.02)
        >>> c.order, round(c.norm_freq, 6), c.bn  # the estimate carries across
        (3, 0.01, 0.02)
        >>> c.norm_rate = 1e-9                    # seed the carrier's rate
        >>> round(c.norm_rate * 1e9, 9)
        1.0
        >>> c.set_order(2, 0.05)                  # back to the PI loop
        >>> c.order, c.norm_rate                  # the rate is dropped
        (2, 0.0)

        """

    def reset(self) -> None:
        """Re-seed the loop to the create-time frequency/phase, keeping the
        configuration and the loop order; at order 3 the rate is zeroed.

        Drops the lock and rewinds the NCO, loop integrator and
        integrate-and-dump accumulators to the create-time seed frequency,
        while retaining the configured loop bandwidth, damping, lock-detector
        thresholds and loop order. At order 3 the rate is zeroed as well.
        Reprocess the same input after a reset and the output is bit-identical.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Costas
        >>> tsamps = 16
        >>> rng = np.random.default_rng(3)
        >>> bits = rng.integers(0, 2, 1500) * 2 - 1
        >>> sig = np.repeat(bits.astype(np.complex64), tsamps)
        >>> k = np.arange(len(sig))
        >>> rx = (sig * np.exp(2j * np.pi * 0.002 * k)).astype(np.complex64)
        >>> c = Costas(bn=0.05, zeta=0.707, tsamps=tsamps)
        >>> _ = c.steps(rx)
        >>> round(c.norm_freq, 4) != 0.0     # loop pulled onto the residual
        True
        >>> c.reset()
        >>> c.norm_freq                       # back to the create-time seed
        0.0
        >>> c.lock_metric
        0.0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Costas has already been destroyed.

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

        Raises ``RuntimeError`` if the Costas has already been destroyed.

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
        ``RuntimeError`` if the Costas has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def bn(self) -> float:
        """PLL loop noise bandwidth currently in use.

        Raises
        ------
        ValueError
            On assignment, if ``dp_costas_set_bn`` refuses the value by
            returning non-zero. The exception message is ``Costas: bn is
            outside the loop filter's domain (need bn >= 0, finite, whose loop
            gains come out finite)``, with the return code appended.
        """
    @bn.setter
    def bn(self, value: float) -> None: ...
    @property
    def norm_freq(self) -> float:
        """Tracked carrier frequency: the NCO frequency register."""
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def lock_metric(self) -> float:
        """Lock-metric EMA: |Re P|/|P| smoothed by DP_COSTAS_LOCK_ALPHA."""

    @property
    def locked(self) -> bool:
        """Current carrier lock decision: True after the verify count of
        consecutive above-threshold symbols, False again after the drop count
        of consecutive below-threshold ones (see configure_lock).
        """

    @property
    def last_error(self) -> float:
        """Last PLL discriminator output, the loop stress."""

    @property
    def bn_fll(self) -> float:
        """FLL-assist bandwidth.

        Raises
        ------
        ValueError
            On assignment, if ``dp_costas_set_bn_fll`` refuses the value by
            returning non-zero. The exception message is ``Costas: bn_fll must
            be >= 0 and finite (0 = pure PLL), and 0 at order 3``, with the
            return code appended.
        """
    @bn_fll.setter
    def bn_fll(self, value: float) -> None: ...
    @property
    def order(self) -> int:
        """The active loop filter's order: 2 (the PI loop) or 3 (StateFilter);
        set with set_order().
        """

    @property
    def norm_rate(self) -> float:
        """The carrier's rate the third-order filter holds, in cycles per
        sample per sample (R / fs**2 for R Hz/s at sample rate fs); 0 at order
        2. Writable at order 3 only: it seeds the rate, as norm_freq seeds the
        frequency.

        Raises
        ------
        ValueError
            On assignment, if ``dp_costas_set_norm_rate`` refuses the value by
            returning non-zero. The exception message is ``Costas: norm_rate is
            held only at order 3 (set_order(3, bn) first)``, with the return
            code appended.
        """
    @norm_rate.setter
    def norm_rate(self, value: float) -> None: ...
    @property
    def _capsule(self) -> Any:
        """This object's lock detector, lent to LockCombine.watch(). The watch
        keeps it alive.
        """

    def destroy(self) -> None:
        """Close the object; the memory goes with its last user.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this, or use the object as a context manager,
        to end its use at a definite point.

        A consumer this object's ``_capsule`` was handed to may still hold its
        pointer, and keeps this object alive while it does: the memory is freed
        when the last of them, and this object, are gone, not here (gh-2346).
        Idempotent: calling it again does nothing. Every other method raises
        ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Costas":
        """Enter a context manager, returning this object.

        Lets a Costas be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Costas
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Costas.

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
class Dll:
    """Create a code/timing delay-locked loop over a spreading code.

    An early/prompt/late DLL that tracks the code phase of a repeating
    spreading sequence (PN / Gold) on a carrier-wiped sample stream. Each code
    period it correlates the input against three replica taps — early
    (`+spacing` chips), prompt, late (`-spacing` chips) — runs the power-domain
    early-minus-late discriminator, filters it through a 2nd-order loop, and
    steers a fixed-point code-phase NCO. With `segments == 1` it emits one
    prompt symbol per period (a coherent full-epoch integrate-and-dump); with
    `segments > 1` it splits each epoch into that many partial correlations,
    emits them, and steers on the one-period window its look-back finds free of
    a data transition, summed coherently: robust to an asynchronous data-symbol
    clock. An always-on CFAR lock detector (see dp_dll_configure_lock) reports
    whether the loop is tracking; carrier-aiding (dp_dll_set_rate_aid) lets the
    code NCO ride a physically-coupled Doppler the discriminator alone cannot
    pull in at low SNR.

    Parameters
    ----------
    code : NDArray[np.uint8]
        Spreading code (0/1 chips), one period; copied internally.
    sps : float, default 2.0
        Samples per chip (default 2), finite and >= 1: the partials close on
        the code NCO's phase, so a code period need not be a whole number of
        samples (11 MSa/s over 5 Mcps is 2.2).
    init_chip : float, default 0.0
        Seed code phase, chips (default 0.0).
    bn : float, default 0.01
        Loop noise bandwidth (default 0.01), of the closed loop given a
        unit-slope detector (see LoopFilter). At `segments` 1 and spacing 0.5
        the delivered bandwidth is `bn` times (4 zeta^2 Kd + 1) / (4 zeta^2 +
        1), whatever the code length, where Kd is the discriminator's slope per
        chip: 1.31 at 4 samples per chip (1.02 at 2). The slope is 0 at a
        spacing of one chip or more. TRACKING: the perfect integrator holds the
        code rate, so a constant code-rate offset is followed with zero
        steady-state error; the offset tracked is not bounded by `bn` or the
        natural frequency wn = 8 zeta bn / (4 zeta^2 + 1). ACQUISITION: what is
        bounded is the transient of an unseeded loop handed a rate step. The
        phase error peaks near (rate step) / wn before the integrator has
        wound, and the discriminator is not periodic (a carrier loop's is), so
        once the peak leaves the correlation triangle there is no slip to
        recover through. An offset `delta` is a ramp of `delta * sf` chips per
        period; measured at bn 0.005 (wn 0.0094, so a ramp of 7e-5 at 127 chips
        and 9e-6 at 1023 is 1 wn) the unseeded step is held to twice wn,
        erratic from 2.2 to 2.6 times it and lost from 2.8
        (examples/dll_demo.py, dsss/tests/test_despreader.py). Past that, seed
        the rate (the rate aid, dp_dll_set_rate_aid()) or widen `bn` for
        acquisition.
    zeta : float, default 0.707
        Damping factor (default 0.707).
    spacing : float, default 0.5
        Early/late tap offset, chips (default 0.5).
    segments : int, default 1
        Partial correlations per code epoch (default 1). 1 = a coherent
        full-epoch integrate-and-dump (one prompt/period). >1 splits each epoch
        into that many sub-epoch partials: it emits that many partial
        prompts/period and steers on the transition-free one-period window its
        look-back finds among them (robust to an asynchronous data-symbol
        clock). segments/epoch ~ samples/symbol at a downstream SymbolSync when
        the symbol rate is near the code rate, so choose >= 2 for symbol-timing
        recovery.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Dll: invalid
        parameter (need a non-empty code, a finite sps >= 1, segments >= 1, a
        finite init_chip, bn >= 0 and zeta > 0 both finite, whose loop gains
        come out finite, and 0 < spacing < len(code)/2)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.track import Dll
    >>> rng = np.random.default_rng(1)
    >>> code = rng.integers(0, 2, 31).astype(np.uint8)  # a 31-chip PN code
    >>> chip = np.where(code & 1, -1.0, 1.0)    # BPSK spreading code
    >>> one = np.repeat(chip, 2)                # one period: 31 chips x 2
    >>> x = np.concatenate([np.tile(one, 60), one[:31]])  # 60.5 periods
    >>> d = Dll(code=code, sps=2)               # 2 samples/chip loop
    >>> sym = d.steps(x.astype(np.complex64))   # one prompt per period
    >>> len(sym)                                # the half period ends mid-period
    60
    >>> round(float(np.mean(sym.real[-10:])), 1)  # despread to a clean +1
    1.0
    >>> round(d.code_rate, 3)                   # code NCO at nominal rate
    1.0

    """

    def __init__(
        self,
        code: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        sps: float = 2.0,
        init_chip: float = 0.0,
        bn: float = 0.01,
        zeta: float = 0.707,
        spacing: float = 0.5,
        segments: int = 1,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Correlate a carrier-wiped cf32 block against the local code with
        early/prompt/late taps and steer the code NCO on the power
        discriminator 0.5*(|E|^2-|L|^2)/|P|^2. With segments=1 (default) this
        is a coherent full-epoch integrate-and-dump: one prompt symbol per
        period. With segments>1 each epoch is split into that many sub-epoch
        partial correlations: it emits that many partial prompts per period (a
        stream at ~segments samples/symbol when the symbol rate is near the
        code rate) and steers on coherent sums over the one-period window its
        look-back finds free of a data transition, so a data flip cannot
        collapse it (robust to an asynchronous data-symbol clock). segments>1
        is the streaming despreader: it removes the PN code and outputs
        samples. The sums are coherent and the discriminator takes their
        powers, so the loop is blind to the carrier's phase but not to its
        frequency: wipe the carrier first, and recover symbol timing
        (SymbolSync) downstream, from the partial output. Returned blocks are
        safe to keep across calls (block-size invariant): a block whose array
        is still referenced is never overwritten by a later call (jm gh-437).

        The Python face of the loop. Each code period the early/prompt/late
        correlators dump, the power-domain early-minus-late discriminator runs,
        and the fixed-point code-phase NCO is re-steered; the prompt correlator
        value is emitted as one output symbol per period (or `segments` partial
        prompts per period when `segments > 1`). At `segments > 1` each emitted
        partial is its window's prompt sum over the samples it spans, divided
        by a slowly tracked level -- a running mean of the period's look-back
        magnitude over DP_DLL_OUT_LEVEL_PERIODS (32) periods -- so the output
        sits near unit amplitude at any input gain, which the timing detectors
        downstream assume. Never by the period's own magnitude: that divisor
        carries the period's own noise, and it made the despread error
        non-circular and cost the error rate (doppler#2495). The level settles
        to 1% 146 periods after a step in the input's level or a put of the
        code phase, and the output's scale follows the step until then; over
        the first periods after create or reset the level is their plain mean,
        so it is not yet slow. The discriminator's early, late and prompt are
        coherent sums over its window -- one code period, or with
        dp_dll_set_symbol_period() the transition-free window of a symbol --
        and it takes their powers. So the loop is blind to the carrier's phase
        but not to its frequency: a residual `df` costs a window of `T` seconds
        `sinc^2(df * T)` of its power, and a whole `1/T` cycle nulls it. Wipe
        the carrier before this call: AsyncDsssReceiver runs its carrier loop
        upstream of its Dll and hands the same estimate to
        dp_dll_set_rate_aid(). Symbol-timing recovery runs downstream, on this
        output. Returned blocks are block-size invariant and safe to keep
        across calls (a block still referenced is never overwritten, jm
        gh-437).

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Carrier-wiped input samples (one contiguous block).
        out : npt.NDArray[np.complex64] | None
            Output buffer for the emitted prompt symbols.

        Returns
        -------
        NDArray[np.complex64]
            Number of prompt symbols written — one per completed code period
            (`segments` per period when `segments > 1`) — up to max_out.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(1)
        >>> code = rng.integers(0, 2, 31).astype(np.uint8)
        >>> chip = np.where(code & 1, -1.0, 1.0)    # BPSK spreading code
        >>> one = np.repeat(chip, 2)                # one period: 31 chips x 2
        >>> x = np.concatenate([np.tile(one, 40), one[:31]])  # 40.5 periods
        >>> d = Dll(code=code, sps=2)
        >>> sym = d.steps(x.astype(np.complex64))   # one prompt per period
        >>> len(sym)                                # the half period ends mid-period
        40
        >>> sym.dtype
        dtype('complex64')
        >>> round(float(np.mean(sym.real[-10:])), 1)  # despread to a clean +1
        1.0
        >>> round(d.code_rate, 3)                   # locked at nominal rate
        1.0

        """

    def steps_max_out(self, x_len: int, /) -> int:
        """The most partials one dp_dll_steps() call on x_len samples can emit:
        the capacity to size its out from.

        `segments x min(x_len, floor(2 x_len / P) + 1)`, with `P = sf x sps`
        the code period in samples (a real number: a period need not be a whole
        number of samples). A code period closes when the code NCO's phase
        wraps forward, and a close emits the period's `segments` partials
        together (one prompt at `segments` 1). The terms:

        - `floor(2 x_len / P) + 1` closes: a call that begins just before a
          wrap closes a period at its first sample, then one every `P / 2`
          samples at most. The 2 is headroom for a loop that is tracking, or
          pulling in near nominal (a locked loop sits within 1e-4 of it); it is
          not a limit the Dll enforces, which has no rate clamp, and it is not
          a tracking-free guarantee: a loop that is acquiring or re-acquiring
          can change its rate wildly and slip cycles, so no rate is assumed to
          hold there. It needs no carried phase: the +1 is the worst carried
          phase.
        - `min(x_len, ...)`: one wrap a sample at most, because the increment
          is a 32-bit word. A call of 0 samples emits nothing.

        The hard ceiling, which holds at any rate and in any loop state: an
        epoch closes at most once per input sample, so `segments x x_len`
        partials are never exceeded. A caller that must not lose a partial
        under any loop state sizes to that, and pays for it in memory: a call
        of 1e6 samples at 127 chips, 2 samples per chip and 8 segments is
        8,000,000 partials (64 MB of complex64) against this bound's 63,000
        (0.5 MB), 127 times as much.

        Sizing max_out from this keeps a tracking loop's call from ever having
        to stop. A call that must emit more than its max_out -- a capacity
        below the bound, or a loop past the headroom -- stops there without
        writing out of range and drops the rest: with the bound it is the
        caller's error, and past the headroom it is the price of a rate the
        bound does not assume. A Debug build (no `NDEBUG`) tells the two apart:
        an emission refused when max_out is at least this bound and the loop's
        code rate has stayed within twice nominal all call means the bound
        itself is wrong, and aborts (#3282). A Release build compiles the check
        away.

        Held by test_dll_core.c: a one-sample call that completes a carried
        period at `segments` 4 emits all four partials, random call lengths at
        `segments` 1, 4 and 8 and at 2, 2.2 and 3.4219 samples per chip never
        exceed it, and a code rate of 1.9 times nominal does not either.

        Parameters
        ----------
        x_len : int
            Number of input samples the call will be given.

        Returns
        -------
        int
            The bound, in partials; 0 for x_len 0.
        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context and register the code loop's
        probes on it. Registers nine probes, emitted once per code epoch
        (period) and further thinned by decim: "<prefix>.e" (the
        early-minus-late envelope discriminator — the loop stress),
        "<prefix>.rate" (the tracked code rate, chips advanced per nominal
        chip, ~1.0 at lock — dp_dll_get_code_rate(), the loop's own rate,
        without the carrier aid; a held loop reports its held integrator's),
        "<prefix>.lock" (the CFAR lock statistic R; compare against the
        configured threshold), "<prefix>.locked" (the verify-counted lock
        decision, 0/1 — the lockdet output, so a consumer sees where the
        declare/drop rule fired without re-deriving it from the statistic) and
        "<prefix>.nco" (what the code NCO is commanded: the complete
        loop-filter output, the integrator, the proportional term and the
        carrier aid, as chips per nominal chip, at the NCO's resolution of one
        phase-increment step; a held loop's held command), and the two terms
        the lock statistic is formed from, for its decomposition (#3134):
        "<prefix>.prompt_amp" (the epoch's last look's prompt magnitude |P|,
        the signal term) and "<prefix>.offset_pwr" (that look's offset (noise)
        tap power |O|^2, the noise reference's input, of which R's denominator
        E|O|^2 is the running mean). Both are in the units the statistic is
        formed in -- the look's normalized correlation. They are ONE look's
        terms -- the epoch's last look -- not the epoch's sum: with segments >
        1 an epoch holds several looks, and R sums |P|^2 over n_looks of them,
        so R = sqrt(2 sum |P|^2 / E|O|^2) is rebuilt from these only as their
        moments (n_looks E|P|^2 over E|O|^2), never from one epoch's pair. The
        last two are the correlation beside the prompt: "<prefix>.early" and
        "<prefix>.late", the magnitudes of the early and the late tap over the
        prompt's, all three summed over the window the last ".e" was formed on,
        so that `e = (early^2 - late^2) / 2` where it is not clamped. On a
        clean signal at lock both read `4 (1 + s) / (7 + s)` at a `spacing` of
        half a chip, `s` the code's own correlation one chip apart: 0.57 for a
        code that has none, 0.54 for the CCSDS 415.1-B-1 Gold code, whose is
        -65 / 1023. The replica changes sign over half a chip, which rounds the
        correlation's peak to 7/8. The loop holds the two equal, so an echo
        within a chip shows as both above that, and as one against the other
        while the loop is held. Noise adds to both. Passing NULL detaches.

        A record's `n` is the input sample whose arrival closed the code
        period, whatever blocks the input came in: the probes are on the enable
        "<prefix>.epoch", numbered from the attach, and from a reset or a
        restored state on. `decim` keeps the periods whose number it divides.
        "<prefix>.locked" is a flag and is recorded when it changes, not at
        every period (dp_tlm_probe_state()). Setup path, never hot: call before
        the producer thread starts stepping; the context is borrowed and must
        outlive the attachment (SPSC rules in dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "code" or "ch0.code".
        decim : int, default 1
            Emit every decim-th epoch; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> code = np.zeros(31, dtype=np.uint8)
        >>> d = Dll(code=code, sps=2)
        >>> d.set_telemetry(tlm, "code")
        >>> sorted(tlm.probe_names)
        ['code.e', 'code.early', 'code.late', 'code.lock', 'code.locked', 'code.nco', 'code.offset_pwr', 'code.prompt_amp', 'code.rate']
        >>> x = np.ones(31 * 2 * 50 + 31, dtype=np.complex64)  # 50.5 periods
        >>> _ = d.steps(x)
        >>> recs = tlm.read_dict()   # of a value, one per code epoch
        >>> len(recs["code.e"]), len(recs["code.lock"])
        (50, 50)
        >>> len(recs["code.locked"])   # of a flag, its first and each change
        1

        """

    def set_steer_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) the per-steer telemetry set: the loop filter's
        outputs at each steer of the symbol-period aid.

        dp_dll_set_telemetry()'s probes flush once a code epoch, but with the
        symbol-period aid on (dp_dll_set_symbol_period()) the loop steers once
        a symbol window, so those probes hold the last steer. This set is
        emitted at the steer itself, in aid_look(): "<prefix>.e" (the
        discriminator), ".prop" (kp * e), ".integ" (the filter's integrator),
        ".ctrl" (what the steer adds to the nominal code rate, code periods a
        sample, the rate aid excluded) and ".aid" (the rate aid,
        dp_dll_set_rate_aid()). A held loop (dp_dll_set_coast()) still emits:
        its discriminator reads, and its filter outputs are the held ones. With
        the aid off nothing is emitted: the steer is the epoch's, and the epoch
        set shows it. Its own context, so a composer that does not ask for it
        (the despreader) registers and emits nothing more. Observation only: no
        decision reads it. A record's `n` is the input sample whose arrival
        closed the window the loop steered on (enable "<prefix>.steer").

        Parameters
        ----------
        tlm : object | None
            Telemetry context, or NULL to detach this set.
        prefix : str
            Probe-name prefix, e.g. "rx.code.steer".
        decim : int, default 1
            Emit every decim-th steer; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_steer_telemetry failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> from doppler.telemetry import Telemetry
        >>> code = np.random.default_rng(1).integers(0, 2, 31).astype(np.uint8)
        >>> tlm = Telemetry(1 << 12)
        >>> d = Dll(code=code, sps=2)
        >>> d.set_steer_telemetry(tlm, "code.steer")
        >>> sorted(n.split(".")[-1] for n in tlm.probe_names)
        ['aid', 'ctrl', 'e', 'integ', 'prop']

        """

    def configure(self, bn: float, zeta: float) -> None:
        """Recompute the loop gains for a new (bn, zeta); preserves the code
        phase/rate. Raises ValueError, changing nothing, when (bn, zeta) is
        outside the loop filter's domain: bn >= 0 and zeta > 0, both finite,
        whose loop gains come out finite.

        Re-derives the 2nd-order loop filter's proportional and integral gains
        for a new noise bandwidth and damping, leaving the tracked code phase,
        code rate and correlator accumulators untouched — retune the loop
        mid-run (e.g. narrow the bandwidth once pulled in) without dropping
        lock.

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalised to the code-period rate.
        zeta : float
            Damping factor (1.0 = critical; 0.707 usual).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(1)
        >>> code = rng.integers(0, 2, 31).astype(np.uint8)
        >>> d = Dll(code=code, sps=2, bn=0.01)
        >>> d.configure(bn=0.02, zeta=0.707)   # widen the bandwidth mid-run
        >>> round(d.bn, 3)
        0.02

        """

    def set_rate_aid(self, rate_aid: float) -> None:
        """Set the carrier-aiding code-rate deviation (ratio; 0 = off): a fixed
        fractional rate bias summed into the code NCO's phase_inc every epoch,
        on top of the loop's own control. For physically-coupled Doppler, pass
        carrier_offset_hz / carrier_freq_hz so the code NCO rides the code-rate
        dilation the discriminator alone can't pull in at low SNR. Applied
        continuously across the epoch (not a phase pulse). The call only stores
        the aid: it reaches phase_inc at the next steer (a period boundary),
        and until then the NCO runs the increment it already has (the last
        steer's, or the nominal one on a fresh or seeded loop). code_rate stays
        the loop's own observable and is unaffected.

        A fixed fractional rate bias summed into the sample-and-hold
        `phase_inc` on top of the loop's own control every epoch -- for
        physically-coupled Doppler, `carrier_offset_hz / carrier_freq_hz`, so
        the code NCO rides the code-rate dilation the discriminator alone can't
        pull in at low SNR. Applied continuously across the epoch (via
        `phase_inc`), not as a phase pulse. The call only stores the aid: it
        reaches `phase_inc` at the next steer (a period boundary), and until
        then the NCO runs the increment it already has -- the last steer's on a
        loop that has been running, the nominal `1 / (sf * sps)` on a fresh or
        seeded one. Calling it every period, as a carrier-aided receiver does,
        therefore leads the NCO by one update. `code_rate` stays the loop's own
        observable and is unaffected. A HELD loop (dp_dll_set_coast()) takes
        the new aid at its next period boundary, where the held rate is
        converted with the aid in it: a holder that refreshes the Doppler it
        holds (a searcher-timed receiver's fold) sees the code rate follow, and
        refreshing it any number of times within a period changes nothing a
        conversion carries.

        Parameters
        ----------
        rate_aid : float
            Fractional code-rate deviation (e.g. 8e-6). 0 disables.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(11)
        >>> code = rng.integers(0, 2, 63).astype(np.uint8)
        >>> delta = 5e-4                                   # code-rate Doppler
        >>> idx = (np.arange(63 * 4 * 300) * (1 + delta) / 4).astype(
        ...     np.int64) % 63
        >>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
        >>> plain = Dll(code, sps=4, bn=0.05)  # wn 0.09 per period: a ramp of
        >>> _ = plain.steps(x)                 # 0.03 chip/period stays in range
        >>> round(plain.code_rate, 4)      # loop had to pull the whole Doppler
        1.0005
        >>> aided = Dll(code, sps=4, bn=0.05)
        >>> aided.set_rate_aid(delta)      # feed the Doppler forward instead
        >>> _ = aided.steps(x)
        >>> round(aided.code_rate, 4)      # loop integrator stays at nominal
        1.0

        """

    def take_error_mean(self) -> float:
        """dp_dll_take_error() as one number: the mean of the steers taken, or
        NaN when none were -- the Python face of the primitive.

        The block-mean discriminator a holder corrects a coasting loop on
        (dp_dll_set_code_phase()), read once per interval; each read starts the
        next interval's sum from zero.

        Returns
        -------
        float
            The mean of the steers since the last take; NaN when there were
            none.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(3)
        >>> code = rng.integers(0, 2, 63).astype(np.uint8)
        >>> idx = (np.arange(63 * 4 * 200 + 126) // 4) % 63
        >>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
        >>> d = Dll(code, sps=4, init_chip=0.15, bn=0.005)   # 0.15 chip off
        >>> _ = d.steps(x)                        # 200.5 periods: the loop pulls in
        >>> m = d.take_error_mean()               # the 200 steers' mean
        >>> 0.0 < abs(m) < 0.5                    # the pull-in's transient
        True
        >>> import math
        >>> math.isnan(d.take_error_mean())       # taken: nothing left
        True

        """

    def set_code_phase(self, chips: float) -> None:
        """Set the prompt code phase, in chips: the correction a holder applies
        to a coasting loop.

        Moves the code NCO to chips (modulo the code length): the loop filter,
        the rate aid, the lock detector and the symbol-period aid keep their
        state. Within a period the accumulators of the period in progress
        finish on the new phase. Across the period wrap -- where a holder fed
        whole periods sits -- the move is taken the short way round and the
        epoch follows it: a put forward across the wrap closes the epoch in
        progress on the next sample (the wrap it was waiting for has happened),
        and a put back across it closes nothing until the next wrap (those
        samples are the tail of an epoch already closed) and starts the epoch
        there. Either way a put never emits a burst of short partials and never
        folds a second period into one epoch. This is the other half of
        dp_dll_set_coast(): a coasting loop advances at its held rate, which
        its 32-bit NCO quantises to a few parts in 10^7 -- about 0.06 chip per
        31 ms block at 5 Mcps (design §12.22) -- so whoever holds it on another
        clock (a searcher's cell, a carrier aid) puts it back where that clock
        says, once per block, and reads the discriminator between. Nominally at
        a period boundary; called mid-period it costs that one period's read.

        Parameters
        ----------
        chips : float
            The prompt's code phase, chips; folded into [0, code_len).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(3)
        >>> code = rng.integers(0, 2, 63).astype(np.uint8)
        >>> d = Dll(code, sps=4, init_chip=0.0, bn=0.01)
        >>> d.set_code_phase(5.25)
        >>> round(d.code_phase, 2)
        5.25
        >>> d.set_code_phase(63.0 + 1.5)      # folded into the period
        >>> round(d.code_phase, 2)
        1.5

        """

    def set_symbol_period(self, partials_per_symbol: float) -> None:
        """Give the code-lock detector the data-symbol period in partials
        (segments * chip_rate / (sf * symbol_rate); 0 = off), so its looks are
        coherent over a symbol instead of a quarter-epoch partial. The
        per-epoch max-power look-back lifted to the symbol scale: ceil(period)
        boundary-phase hypotheses each own a transition-free window of L =
        min(floor(period) - 1, 4 * segments) partials per symbol, the
        hypothesis whose windows carry the most power (an EMA over ~32 symbols)
        is the symbol timing, and its windows become the detector's looks --
        7.8 dB more per look at 1.8 epochs per symbol and four partials per
        epoch, and never across a transition. Size n_looks with
        detection.det_n_noncoh over L * (sf * sps / segments) samples. The
        discriminator steers once per symbol on the same winning window, its
        filter re-timed so bn keeps its per-epoch meaning; the emitted partial
        stream is untouched. Raises ValueError when segments <= 1, or the
        period is not finite, is negative, is in (0, 2) or is past 2^20
        partials, or when the bandwidth's loop gains would overflow at the
        period's interval or at t = 1 (the bandwidth domain). Exactly 0 turns
        the aid off; a negative period is refused, not taken as 0.

        In `segments > 1` mode every partial is a look for the code-lock
        detector (dp_dll_configure_lock()) and the discriminator sees one epoch
        through the per-epoch look-back: the smallest integrations the
        asynchronous data allows when nothing is known about where its
        transitions fall, and therefore the weakest. This is the same max-power
        search the per-epoch look-back already runs, lifted to the symbol scale
        once the symbol PERIOD is known: with `P = partials_per_symbol` the
        transitions recur every `P` partials, so `ceil(P)` boundary-phase
        hypotheses each define a transition-free window of `L = min(floor(P) -
        1, 4 * segments)` partials per symbol. Each hypothesis accumulates the
        power of its coherently summed windows (an EMA over the last ~32
        symbols); the one with the most power IS the symbol timing, and its
        windows become the detector's looks and the discriminator's windows. A
        look then integrates `L` partials coherently -- at 1.81 epochs per
        symbol (1,023 chips at 5 Mcps, 2,700 sym/s) and four partials per
        epoch, six partials instead of one, 7.8 dB more per look; at the
        specification's 1.11 epochs, three and 4.8 dB -- and never straddles a
        transition. Size `n_looks` for it with detection.det_n_noncoh() over `L
        * (sf * sps / segments)` samples.

        The code loop steers once per symbol, on the early/prompt/late sums
        over the winning window, instead of once per epoch on the look-back's:
        the same discriminator on a window half again as long and never across
        a transition. The loop filter is re-timed to the symbol interval, so
        `bn` keeps its per-epoch meaning and the tracked rate is continuous
        across the switch either way -- a loop that has pulled in a code
        Doppler keeps it when the aid is turned on or off. Measured against the
        per-epoch loop at the operating point
        (docs/design/async-dsss-receiver-measurements.md §12.5,
        `validate_dll_aid_jitter`): pull-in about 20% faster, and a code jitter
        0.8x the per-epoch loop's above 45 dB-Hz -- where the look-back's own
        handling of the data transitions sets it -- and 1.2-1.4x at the 40
        dB-Hz floor, where the noise sets it and the window's unused partials
        cost more than its coherence buys; hundredths of a chip either way. The
        emitted partial stream is untouched by the aid. The search is blind to
        WHICH hypothesis is right on any one symbol -- it needs no decision and
        no external timing -- so it costs nothing at cold start and follows a
        slowly drifting symbol clock by itself. `L` is capped at four epochs of
        partials so a long symbol (a low data rate) does not ask for coherence
        across more carrier than the wipe-off holds.

        Parameters
        ----------
        partials_per_symbol : float
            Data-symbol period in emitted partials, `segments * chip_rate / (sf
            * symbol_rate)`; >= 2. 0 disables (per-partial looks again).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_symbol_period failed``, with the return code appended
            (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> code = (np.arange(63) * 7 % 2).astype(np.uint8)
        >>> d = Dll(code, sps=2, segments=4)
        >>> d.set_symbol_period(7.24)      # 1.81 epochs per symbol, 4 partials/epoch
        >>> d.symbol_window                # coherent partials per look
        6
        >>> d.set_symbol_period(0.0)       # back to per-partial looks
        >>> d.symbol_window
        0

        """

    def set_lock_verify(self, n_up: int, n_down: int) -> None:
        """Set the lock detector's verify counts, keeping its thresholds and
        noise reference: n_up consecutive above-threshold decisions to declare,
        n_down consecutive below-threshold decisions to drop. configure_lock
        derives n_up from pfa and fixes n_down at 2; a caller that sized
        n_looks for a target Pd knows the per-decision miss probability 1 - pd,
        and detection.det_verify_count(1 - pd, budget) is the drop count that
        holds the false-drop rate under a budget (3 for pd = 0.99 at 1e-6 per
        decision). The running verify counter and the flag restart. Raises
        ValueError when either count is 0.

        dp_dll_configure_lock() derives the declare count from `pfa` and fixes
        the drop count at 2. A caller that has sized `n_looks` for a target Pd
        knows the per-decision miss probability `1 - pd`, and
        det_verify_count(1 - pd, budget) is the drop count that holds the
        false-drop rate under a budget -- three consecutive misses for pd =
        0.99 at 1e-6 per decision. This sets both counts without touching the
        thresholds or the noise reference; the running verify counter and the
        flag restart.

        Parameters
        ----------
        n_up : int
            Consecutive above-threshold decisions to declare (>= 1).
        n_down : int
            Consecutive below-threshold decisions to drop (>= 1).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_lock_verify failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> from doppler.detection import det_verify_count
        >>> d = Dll(np.zeros(31, dtype=np.uint8), sps=2, segments=4)
        >>> d.set_lock_verify(2, det_verify_count(0.01, 1e-6))
        >>> d.locked
        False

        """

    def configure_lock(
        self,
        pfa: float,
        n_looks: int,
        ref_snr_db: float = 0.0,
    ) -> None:
        """Tune the always-on code-lock detector to a target (pfa, n_looks).
        The detector reuses acquisition's non-coherent statistic R =
        sqrt(2*sum|P|^2 / E|O|^2), where the prompt powers of n_looks
        consecutive looks are summed and E|O|^2 is an EMA of a random off-peak
        (noise) correlation re-drawn each epoch; a decision compares R against
        det_threshold_noncoherent(pfa, n_looks). Size n_looks with
        detection.det_n_noncoh(snr, ...) for your operating C/N0. The EMA
        bandwidth is sized probabilistically (detection.det_ema_alpha):
        ref_snr_db sets the noise reference's estimator SNR (mean^2/variance of
        the EMA output); the default 0.0 derives it from n_looks so the
        reference's std stays an eighth of the statistic's intrinsic H0 spread,
        floored at ~33 dB. Decisions feed a verify-counted lock detector rather
        than a single-comparison latch: locked flips up only after
        det_verify_count(pfa, pfa*1e-3) consecutive above-threshold decisions
        (2 for the default pfa=1e-3, compounding the false-declare rate three
        decades under pfa) and drops only after 2 consecutive below-threshold
        decisions, so a statistic grazing the threshold cannot chatter the
        flag. The default config is pfa=1e-3 over 20 looks. Raises ValueError
        for pfa outside (0, 1). Read the result from the locked / lock_stat /
        noise_est properties.

        The DLL carries a lock detector that reuses acquisition's non-coherent
        test statistic. Every emitted look (a partial in segments mode, or the
        full-epoch prompt when segments == 1) is also correlated at a *random
        off-peak* code phase — re-drawn each epoch and kept `noise_guard` chips
        clear of the prompt/early/late lobe — to give a signal-free CFAR noise
        sample (valid for a low-sidelobe code, e.g. Gold). The offset power
        feeds an EMA reference `E|O|^2`; the prompt powers of n_looks
        consecutive looks are summed into `S = sum|P_k|^2`, and the detector
        declares lock when

        R = sqrt(2 * S / E|O|^2) > det_threshold_noncoherent(pfa, n_looks)

        which under H0 has `P(R > eta) = marcum_q(n_looks, 0, eta)`. Size
        n_looks with det_n_noncoh(snr, ...) for the operating C/N0.

        The noise-reference EMA bandwidth is sized probabilistically via
        dp_det_ema_alpha(): the signal-free `|O|^2` samples are exponential (0
        dB estimator SNR per sample — a DC level in fluctuation of equal
        power), and ref_snr_db chooses the EMA output's estimator SNR
        (mean^2/variance). Passing 0 derives it from n_looks: the reference's
        relative std is held to an eighth of the statistic's intrinsic H0
        spread (`1/sqrt(N)`), floored at ~33 dB — which reproduces the classic
        `1/alpha = max(1024, 32*N)` sizing exactly, now as a consequence
        instead of a constant.

        The detector needs an off-peak code phase to sample noise from: with a
        very short code (fewer than ~2*(spacing+2)+1 chips, i.e. sf <= 6 at the
        default spacing) no offset clears the prompt/early/late lobe, the noise
        tap aliases the prompt, and the statistic pins below threshold — locked
        stays 0 (fail-closed) no matter the signal. Use a code of >= 7 chips
        (real spreading codes are far longer) for a meaningful lock decision.

        The decision itself runs through an embedded lock detector
        (lockdet_core.h) rather than a single-comparison latch: `locked` flips
        up only after det_verify_count(pfa, pfa*1e-3) CONSECUTIVE
        above-threshold decisions (the false-declare budget held three decades
        under the per-decision pfa — 2 straight for the default 1e-3), and
        drops only after 2 straight below-threshold decisions, so a statistic
        grazing the threshold cannot chatter the flag. Full control of the
        verify counts and a split declare/drop threshold pair is C-only via
        dp_dll_configure_lock_raw().

        Parameters
        ----------
        pfa : float
            Per-decision false-alarm probability, in (0, 1).
        n_looks : int
            Non-coherent integration depth N (looks); clamped >= 1.
        ref_snr_db : float, default 0.0
            Noise-reference estimator SNR in dB (> 0), or 0 to derive from
            n_looks as above.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_lock failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> d = Dll(code=np.zeros(31, dtype=np.uint8), sps=2)
        >>> d.configure_lock(1e-3, 20)
        >>> d.locked
        False
        >>> d.configure_lock(1e-3, 20, ref_snr_db=20.0)   # ~50-look reference
        >>> d.configure_lock(2.0, 20)
        Traceback (most recent call last):
            ...
        ValueError: configure_lock failed (rc=-4)

        """

    def configure_lock_raw(
        self,
        up_thresh: float,
        down_thresh: float,
        n_looks: int,
        alpha: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Escape hatch under configure_lock() for direct control of the lock
        detector's geometry: a split declare/drop threshold pair on the
        statistic R (level hysteresis), the noise-EMA coefficient alpha, and
        both verify counts n_up/n_down (time hysteresis) independently --
        configure_lock() only ever derives a symmetric threshold (up_thresh ==
        down_thresh) and a fixed n_down=2. Re-tuning clears the in-flight
        statistic and drops the lock so the next decision uses only looks
        gathered under the new config. Size up_thresh/down_thresh with
        detection.det_threshold_noncoherent(pfa, n_looks), alpha with
        detection.det_ema_alpha, and n_up/n_down with
        detection.det_verify_count. Read the result from the locked / lock_stat
        / noise_est properties.

        The escape hatch under dp_dll_configure_lock() for a composing C caller
        that derives its own threshold/EMA/hysteresis geometry — the full
        lockdet decision rule is exposed: a split declare/drop threshold pair
        (level hysteresis) and both verify counts (time hysteresis; size them
        with dp_det_verify_count()). Re-tuning clears the in-flight statistic
        and drops the lock so the next decision uses only looks gathered under
        the new config.

        Parameters
        ----------
        up_thresh : float
            Declare threshold on the statistic R (e.g. the CFAR eta from
            dp_det_threshold_noncoherent()).
        down_thresh : float
            Drop threshold on R; choose <= up_thresh for level hysteresis.
        n_looks : int
            Non-coherent integration depth N (looks); clamped >= 1.
        alpha : float
            EMA coefficient for the noise reference, in (0, 1].
        n_up : int
            Consecutive above-threshold decisions to declare lock; clamped to
            >= 1.
        n_down : int
            Consecutive below-threshold decisions to drop it; clamped to >= 1.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(1)
        >>> # >= 7 chips gives a usable lock statistic
        >>> code = rng.integers(0, 2, 63).astype(np.uint8)
        >>> chip = np.where(code & 1, -1.0, 1.0)
        >>> one = np.repeat(chip, 4)                # one period: 63 chips x 4
        >>> x = np.concatenate([np.tile(one, 400), one[:126]])  # 400.5 periods
        >>> x = x.astype(np.complex64)
        >>> d = Dll(code, sps=4, bn=0.005)
        >>> # raw geometry: declare at R>3, drop at R<2.5, 8-look,
        >>> # 2-of-2 hysteresis
        >>> d.configure_lock_raw(3.0, 2.5, 8, 1.0 / 1024, 2, 2)
        >>> _ = d.steps(x)
        >>> d.locked                       # cleared the declare threshold
        True
        >>> bool(d.lock_stat > 3.0)
        True

        """

    def reset(self) -> None:
        """Re-seed the loop to the create-time code phase; preserve config.

        Restores the code phase, loop filter, correlator accumulators and lock
        detector to their post-construction state while preserving the tuned
        configuration (bn/zeta, spacing, segments, lock geometry). Re-running
        the same input after a reset therefore reproduces the same tracked
        state bit-for-bit — the basis of a deterministic replay.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import Dll
        >>> rng = np.random.default_rng(21)
        >>> code = rng.integers(0, 2, 63).astype(np.uint8)
        >>> idx = (np.arange(63 * 4 * 300) * (1 + 3e-4) / 4).astype(
        ...     np.int64) % 63
        >>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
        >>> d = Dll(code, sps=4, bn=0.005)
        >>> _ = d.steps(x)
        >>> first = round(d.code_rate, 6)
        >>> d.reset()                     # back to the create-time code phase
        >>> _ = d.steps(x)                # same input -> same tracked rate
        >>> round(d.code_rate, 6) == first
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Dll has already been destroyed.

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

        Raises ``RuntimeError`` if the Dll has already been destroyed.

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
        ``RuntimeError`` if the Dll has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def bn(self) -> float:
        """Loop noise bandwidth currently in use.

        Raises
        ------
        ValueError
            On assignment, if ``dp_dll_set_bn`` refuses the value by returning
            non-zero. The exception message is ``Dll: bn is outside the loop
            filter's domain (need bn >= 0, finite, whose loop gains come out
            finite)``, with the return code appended.
        """
    @bn.setter
    def bn(self, value: float) -> None: ...
    @property
    def code_phase(self) -> float:
        """Current prompt code phase."""

    @property
    def code_rate(self) -> float:
        """The loop's own code rate, without the carrier rate aid."""

    @property
    def last_error(self) -> float:
        """Last discriminator output, the loop stress."""

    @property
    def segments(self) -> int:
        """Partial correlations per code period."""

    @property
    def symbol_window(self) -> int:
        """The lock detector's coherent window in partials when
        set_symbol_period is on (0 = off) -- size n_looks from it.
        """

    @property
    def locked(self) -> bool:
        """Current lock decision: True after the verify count of consecutive
        above-threshold N-look decisions, False again after the drop count of
        consecutive below-threshold ones (see configure_lock).
        """

    @property
    def lock_stat(self) -> float:
        """Last code-lock test statistic R = sqrt(2*sum|P|^2 / E|O|^2); compare
        against det_threshold_noncoherent(pfa, n_looks).
        """

    @property
    def lock_interval(self) -> float:
        """Samples between two decisions of the code lock."""

    @property
    def noise_est(self) -> float:
        """Current CFAR noise-power estimate E|O|^2 from the off-peak (noise)
        tap EMA.
        """

    @property
    def _capsule(self) -> Any:
        """This object's lock detector, lent to LockCombine.watch(). The watch
        keeps it alive.
        """

    def destroy(self) -> None:
        """Close the object; the memory goes with its last user.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this, or use the object as a context manager,
        to end its use at a definite point.

        A consumer this object's ``_capsule`` was handed to may still hold its
        pointer, and keeps this object alive while it does: the memory is freed
        when the last of them, and this object, are gone, not here (gh-2346).
        Idempotent: calling it again does nothing. Every other method raises
        ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Dll":
        """Enter a context manager, returning this object.

        Lets a Dll be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Dll
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Dll.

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
class SymbolSync:
    """Create a symbol-timing recovery loop on the heap.

    Validates (bn, zeta), allocates, then runs dp_symsync_init().

    Parameters
    ----------
    sps : int, default 4
        Nominal input samples per symbol (default: 4).
    bn : float, default 0.01
        Loop noise bandwidth, normalized to the symbol rate (default: 0.01), of
        the closed loop given a unit-slope detector (see LoopFilter). The
        detector is divided by a running power average, not by its own slope,
        so the delivered bandwidth is 0.54 times `bn` at roll-off 0.1 and 1.99
        times at 0.9 for Gardner (doppler#3238), and DTTL's slope goes as the
        inverse of the amplitude.
    zeta : float, default 0.707
        Loop damping factor (default: 0.707).
    order : Literal["linear", "parabolic", "cubic"], default "cubic"
        The polynomial order of the Farrow interpolator.
        One of ``"linear"``, ``"parabolic"``, ``"cubic"``.
    ted : Literal["gardner", "dttl"], default "gardner"
        Timing-error detector: "gardner" (blind, works for any constellation)
        or "dttl" (decision-directed sign-sign Data Transition Tracking Loop;
        lower self-noise near lock but degrades faster at low SNR. BPSK/QPSK
        only -- invalid for 8PSK/QAM).
        One of ``"gardner"``, ``"dttl"``.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``SymbolSync: invalid
        parameter (need bn >= 0 and zeta > 0, both finite, whose loop gains
        come out finite)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import SymbolSync
    >>> obj = SymbolSync()

    """

    def __init__(
        self,
        sps: int = 4,
        bn: float = 0.01,
        zeta: float = 0.707,
        order: Literal["linear", "parabolic", "cubic"] = "cubic",
        ted: Literal["gardner", "dttl"] = "gardner",
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Recover symbol timing from an oversampled cf32 baseband block: a
        timing-error detector (Gardner or DTTL, see the `ted` param) drives an
        integer timing NCO whose post-wrap value gives the interpolation
        fraction for free, and a Farrow interpolator emits one symbol-rate
        sample per recovered symbol instant.

        dp_symsync_step() in a loop, with the TED specialised per detector.
        Each input sample feeds the Farrow interpolator and advances the
        integer timing NCO; on a mid-symbol crossing the transition-gate
        interpolant is stored, and on a wrap the on-time interpolant is formed,
        the selected TED (Gardner or DTTL) measures the timing error, the PI
        loop steers the NCO rate, and one symbol-rate sample is emitted at the
        recovered instant. State carries across calls, so contiguous blocks
        give the same symbols as one large block.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Oversampled input samples (~sps samples per symbol).
        out : npt.NDArray[np.complex64] | None
            Recovered symbol-rate samples.

        Returns
        -------
        NDArray[np.complex64]
            Number of recovered symbols written to out.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import SymbolSync
        >>> ss = SymbolSync(sps=4, bn=0.02, zeta=0.707)
        >>> x = np.repeat([1.0, -1.0, 1.0, -1.0], 4 * 32).astype(np.complex64)
        >>> y = ss.steps(x)             # oversampled -> one sample/symbol
        >>> y.shape[0]
        127
        >>> sorted(set(np.where(y.real >= 0, 1, -1).tolist()))  # got +/-1
        [-1, 1]
        >>> round(ss.rate, 1)              # tracked samples/symbol
        4.0

        """

    def steps_max_out(self) -> int:
        """Minimum output capacity dp_symsync_steps() asks for beyond the input
        length.

        Returns
        -------
        int
            Always 0: at least one input sample per recovered symbol, so an out
            as long as the input always suffices.
        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context and register the timing
        loop's probes on it. Registers five probes, emitted once per recovered
        symbol and further thinned by decim: "<prefix>.e" (the normalised TED
        error — the loop stress), "<prefix>.freq" (the loop-filter control
        steering the timing NCO, fractional rate offset), "<prefix>.rate" (the
        smoothed tracked samples/symbol), "<prefix>.lock" (the last
        block-averaged lock_signal, held between avgs-look updates) and
        "<prefix>.locked" (the verify-counted lockdet decision, 0/1). Passing
        NULL detaches.

        A record's `n` is the input sample whose arrival completed the symbol,
        whatever blocks the input came in: the probes are on the enable
        "<prefix>.symbol", numbered from the attach, and from a reset or a
        restored state on. "<prefix>.locked" is a flag and is recorded when it
        changes, not at every symbol (dp_tlm_probe_state()). Setup path, never
        hot: call before the producer thread starts stepping; the context is
        borrowed and must outlive the attachment (SPSC rules in
        dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "sync" or "rx.sync".
        decim : int, default 1
            Emit every decim-th symbol; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import SymbolSync
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 12)
        >>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
        >>> ss.set_telemetry(tlm, "sync")
        >>> sorted(tlm.probe_names)
        ['sync.e', 'sync.freq', 'sync.lock', 'sync.locked', 'sync.rate']
        >>> x = np.repeat([1 + 1j, -1 - 1j], 4 * 64).astype(np.complex64)
        >>> _ = ss.steps(x)
        >>> recs = tlm.read_dict()   # of a value, one per recovered symbol
        >>> len(recs["sync.e"]), len(recs["sync.lock"])
        (127, 127)
        >>> len(recs["sync.locked"])   # of a flag, its first and each change
        1

        """

    def configure(self, bn: float, zeta: float) -> None:
        """Recompute the loop gains for a new (bn, zeta); preserve the timing
        estimate. Raises ValueError, changing nothing, when (bn, zeta) is
        outside the loop filter's domain: bn >= 0 and zeta > 0, both finite,
        with finite gains.

        Retunes the PI timing loop in place: the proportional/integral gains
        are recomputed from the new noise bandwidth and damping, while the NCO
        phase, tracked rate and loop-filter integrator carry over — so a locked
        loop is re-bandwidthed (e.g. narrowed after acquisition) without losing
        lock.

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalised to the symbol rate (>= 0).
        zeta : float
            Damping factor (1.0 = critical; 0.707 usual).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import SymbolSync
        >>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
        >>> ss.configure(bn=0.05, zeta=1.0)   # widen + over-damp, to acquire
        >>> round(ss.bn, 3)
        0.05

        """

    def configure_lock(
        self,
        rolloff: float,
        esno_min_db: float,
        pfa: float,
        pd: float,
    ) -> None:
        """Tune the always-on timing-lock detector to a target (pfa, pd) at a
        given link operating point. The statistic is a Gardner-style
        eye-opening ratio, lock_signal =
        2*(|on-time|^2-|mid-symbol|^2)/(|on-time|^2+|mid-symbol|^2),
        non-coherently block-averaged over avgs looks before each decision
        (mirroring Dll's tumbling-window CFAR pattern). avgs and the declare
        threshold are sized from a Gaussian approximation: a per-look mean is
        estimated from rolloff and esno_min_db, then the classic N =
        variance*((Q^-1(pfa)-Q^-1(pd))/mean)^2 / threshold =
        Q^-1(pfa)*mean/(Q^-1(pfa)-Q^-1(pd)) derivation gives (avgs, threshold).
        No level hysteresis by default (up=down=threshold, matching
        Dll.configure_lock's shape). The verify counts derive from the same
        (pfa, pd) and a per-decision false-transition budget of 1e-6: n_up =
        det_verify_count(pfa, 1e-6) and n_down = det_verify_count(1 - pd,
        1e-6), 2 and 6 at pfa=1e-3, pd=0.9. Raises ValueError if pfa/pd are
        outside (0, 1) or pd does not exceed pfa. Read the result from the
        locked / lock_stat properties.

        Sizes the non-coherent block size (avgs) and declare threshold from a
        Gaussian sizing of the eye-opening statistic lock_signal =
        2*(|on-time|^2-|mid|^2)/(|on-time|^2+|mid|^2): a per-look mean
        (mean_lock_detect, from rolloff and the minimum operating Es/N0) drives
        the classic N = variance*((Q^-1(pfa)-Q^-1(pd))/mean)^2 / threshold =
        Q^-1(pfa)*mean/(Q^-1(pfa)-Q^-1(pd)) derivation, computed by the
        detection module (dp_det_dwell_gauss() for avgs,
        dp_det_threshold_gauss() for the threshold) from a formula supplied by
        a doppler user (not re-derived against a primary source), with
        "variance" set from a direct measurement of lock_signal's real per-look
        variance under noise (~1.343, 5,000,000-sample Monte Carlo) rather than
        the placeholder "8" this API originally shipped with -- see
        symsync_core.c's SYMSYNC_LOCK_STAT_VARIANCE comment for the full
        derivation (a factor-of-2 correction for the erfcinv-vs-Q^-1 convention
        applies on top of the measured variance; the two hypotheses were
        empirically compared before picking one). Empirically validated at the
        default operating point (avgs=133, threshold=0.311): 429 false declares
        over 500,000 independent noise-only blocks against a nominal pfa=1e-3
        (8.58e-4, correctly sized with safe margin, not accidentally
        oversized); 2000/2000 true declares at the esno_min design SNR against
        a nominal pd=0.9 -- see native/validation/symsync_lock.c for the
        harness. No level hysteresis by default (up = down = threshold,
        matching dp_dll_configure_lock's shape); the raw escape hatch
        (dp_symsync_configure_lock_raw) exposes split thresholds, an explicit
        avgs, and independent n_up/n_down.

        It also states the detector's rates (dp_lockdet_set_rates()): one check
        every avgs x sps samples, missed with chance 1 - pd at esno_min_db and
        passed with chance pfa on noise. They are this sizing's targets, which
        holds no term for the loop's own bandwidth. The raw call clears them.

        Parameters
        ----------
        rolloff : float
            Matched-filter excess bandwidth (e.g. 0.35 for a typical RRC
            system).
        esno_min_db : float
            Minimum operating Es/N0, dB -- the worst-case link point the
            detector must still declare lock at.
        pfa : float
            Target false-alarm probability per decision, in (0, 1).
        pd : float
            Target detection probability per decision, in (0, 1); must exceed
            pfa.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure_lock failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import SymbolSync
        >>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
        >>> ss.configure_lock(rolloff=0.35, esno_min_db=10.0, pfa=1e-3, pd=0.9)
        >>> ss.locked
        False
        >>> ss.configure_lock(rolloff=0.35, esno_min_db=10.0, pfa=0.9, pd=0.9)
        Traceback (most recent call last):
            ...
        ValueError: configure_lock failed (rc=-4)

        """

    def configure_lock_raw(
        self,
        avgs: int,
        up_thresh: float,
        down_thresh: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Escape hatch under configure_lock() for direct control of the lock
        detector's geometry: an explicit non-coherent block size (avgs), a
        split declare/drop threshold pair on lock_stat (level hysteresis), and
        both verify counts (time hysteresis) independently. Re-tuning clears
        the in-flight block sum and drops the lock so the next decision uses
        only looks gathered under the new config.

        The escape hatch under dp_symsync_configure_lock() for a caller that
        derives its own averaging/threshold geometry: the block size (avgs), a
        split declare/drop threshold pair on lock_stat (level hysteresis), and
        both verify counts (time hysteresis). Re-tuning clears the in-flight
        block sum and drops the lock so the next decision uses only looks
        gathered under the new config.

        Parameters
        ----------
        avgs : int
            Non-coherent block size (looks/decision); clamped >= 1.
        up_thresh : float
            Declare threshold on lock_stat.
        down_thresh : float
            Drop threshold; choose <= up_thresh for level hysteresis.
        n_up : int
            Consecutive above-threshold decisions to declare; clamped >= 1.
        n_down : int
            Consecutive below-threshold decisions to drop; clamped >= 1.

        Examples
        --------
        >>> from doppler.track import SymbolSync
        >>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
        >>> ss.configure_lock_raw(64, 0.3, 0.3, 1, 8)   # 64-look block, 8-drop
        >>> ss.locked
        False
        >>> round(ss.lock_stat, 3)
        0.0

        """

    def reset(self) -> None:
        """Re-seed the timing loop to its nominal rate and zero phase.

        Restores the object to its post-create state: the timing NCO is zeroed
        to the nominal one-wrap-per-symbol rate, the Farrow history and TED
        state are cleared, the loop-filter integrator is emptied and the lock
        detector is dropped. The configured (bn, zeta), TED selection and any
        lock geometry are preserved, so the same object can be re-run on a
        fresh stream.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import SymbolSync
        >>> ss = SymbolSync(sps=4, bn=0.02, zeta=0.707)
        >>> _ = ss.steps(np.repeat([1.0, -1.0], 4 * 40).astype(np.complex64))
        >>> ss.reset()
        >>> round(ss.rate, 1)              # back to the nominal sps
        4.0
        >>> round(ss.timing_error, 3)      # loop stress cleared
        0.0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the SymbolSync has already been destroyed.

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

        Raises ``RuntimeError`` if the SymbolSync has already been destroyed.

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
        ``RuntimeError`` if the SymbolSync has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def bn(self) -> float:
        """Loop noise bandwidth the timing loop is running.

        Raises
        ------
        ValueError
            On assignment, if ``dp_symsync_set_bn`` refuses the value by
            returning non-zero. The exception message is ``SymbolSync: bn is
            outside the loop filter's domain (need bn >= 0, finite, whose loop
            gains come out finite)``, with the return code appended.
        """
    @bn.setter
    def bn(self, value: float) -> None: ...
    @property
    def timing_error(self) -> float:
        """Most recent timing-detector output."""

    @property
    def rate(self) -> float:
        """Samples per symbol the loop is currently tracking."""

    @property
    def lock_stat(self) -> float:
        """Last block-averaged lock statistic:
        mean(2*(|on-time|^2-|mid-symbol|^2)/(|on-time|^2+|mid-symbol|^2)) over
        the configured avgs looks; compare against the configured threshold
        (see configure_lock).
        """

    @property
    def locked(self) -> bool:
        """Current timing-lock decision: True after the verify count of
        consecutive above-threshold decisions, False again after the drop count
        of consecutive below-threshold ones (see configure_lock).
        """

    @property
    def _capsule(self) -> Any:
        """This object's lock detector, lent to LockCombine.watch(). The watch
        keeps it alive.
        """

    def destroy(self) -> None:
        """Close the object; the memory goes with its last user.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this, or use the object as a context manager,
        to end its use at a definite point.

        A consumer this object's ``_capsule`` was handed to may still hold its
        pointer, and keeps this object alive while it does: the memory is freed
        when the last of them, and this object, are gone, not here (gh-2346).
        Idempotent: calling it again does nothing. Every other method raises
        ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "SymbolSync":
        """Enter a context manager, returning this object.

        Lets a SymbolSync be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        SymbolSync
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the SymbolSync.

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
class RateSync:
    """Create a RateSync instance.

    Builds a `RateConverter(rate = m/sps, pulse, ..., pulse_sps = m)` with CIC
    droop compensation on — folded into the bank, so it costs six taps per arm
    and no extra stage, and is worth ~28 dB of EVM on any cascade that plans a
    CIC. See dp_RateConverter_create_matched().

    **The level axis is two-sided and it is not monotone**, so "as long as it
    is not clipping" is not a level check. Both ends cost EVM for one reason:
    the Gardner error carries an `A^2` factor, so the input level multiplies
    the loop gain and the level axis IS the `bn` axis — too hot tracks noisily,
    too cold has not settled. Measured, EVM is flat to within a few tenths of a
    dB either side of the contracted level and falls off sharply outside that,
    by well over 15 dB at twice amplitude and again at a quarter of it (report
    §2.6, regenerated every push).

    **Nothing here reports either end reliably.** Over-drive is reported only
    on the subset of plans that happen to contain a CIC:
    dp_ratesync_get_clipped() is a CIC quantiser flag, and whether the plan HAS
    a CIC is the planner's decision, not the caller's — a CIC-free cascade
    (which is what `sps = 8` plans) reads 0 however hard it is driven.
    Under-drive has no flag on any plan at all; that gap is tracked as gh-661.
    And `locked` is not a substitute for either: it answers "is the eye open",
    which even a badly mis-levelled loop eventually manages, so it declares
    lock while demodulating far worse. Judge the input level by measuring it,
    not by reading a flag off this object.

    Parameters
    ----------
    sps : float, default 4.0
        Nominal samples per symbol. Any double >= `m` -- 17.33389 is as valid
        as 4, because the terminal stage's accumulator is a double and the loop
        only has to steer the strobe. That is the real-world case whenever the
        ADC clock is free-running against the symbol clock.
    pulse : Literal["iandd", "rrc"], default "rrc"
        Matched-filter pulse shape: "rrc" (root-raised cosine, roll-off `beta`)
        or "iandd" (unit rectangle one symbol wide -- the matched filter for a
        rectangular symbol, and exactly what an integrate-and-dump computes).
        The rectangle needs far fewer taps, so an NRZ link's matched filter is
        cheaper.
        One of ``"iandd"``, ``"rrc"``.
    beta : float, default 0.35
        RRC roll-off in `[0, 1]` (ignored for the rectangle).
    span : int, default 8
        One-sided RRC span in symbols (ignored for the rectangle, whose support
        is always one symbol).
    m : int, default 2
        Terminal outputs per symbol: even, 2 <= m <= 8. Gardner needs a
        transition gate half a symbol from the on-time strobe, which is why m
        must be even and at least 2. The oversampled stream is a by-product of
        the same dot products, not an extra cost. Both pulses lock at every m.
        With pulse="iandd" a small m costs EVM, not lock: on a noiseless NRZ
        stream at 8 samples a symbol the error vector is largest at m=2,
        smaller at m=4 and gone at m=6 and 8. The RRC reads the same at every
        m.
    num_phases : int, default 1024
        Matched-filter arms; a power of two. Sets the fractional-timing
        resolution to 1/num_phases of an output period.
    bn : float, default 0.01
        Loop noise bandwidth, normalised to the symbol rate, of the closed loop
        given a unit-slope detector (see LoopFilter). The detector is
        normalised by its own slope against the pulse, which makes the slope 1
        at UNIT symbol amplitude only: Gardner's goes as the amplitude squared
        and DTTL's as the amplitude, so a quarter-amplitude stream runs a
        Gardner loop at 1/16 of `bn`.
    zeta : float, default 0.707
        Damping factor (1.0 = critical; 0.707 usual).
    ted : Literal["gardner", "dttl", "dttl_inphase"], default "gardner"
        Timing-error detector: "gardner" (blind, works for any constellation)
        or "dttl" (decision-directed sign-sign Data Transition Tracking Loop;
        lower self-noise near lock but degrades faster at low SNR. BPSK/QPSK
        only -- invalid for 8PSK/QAM) or "dttl_inphase" (the DTTL on the real
        rail alone, for BPSK whose carrier phase is already removed: about half
        the DTTL's noise there, and blind to a signal on the imaginary rail).
        One of ``"gardner"``, ``"dttl"``, ``"dttl_inphase"``.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``RateSync: invalid
        parameter (need sps >= m, 0 <= beta <= 1, span >= 1, m even in [2, 8],
        num_phases a power of two >= 2, bn >= 0 and zeta > 0 both finite, whose
        loop gains come out finite)``.

    Notes
    -----
    The caller owns the input level Present **unit-amplitude symbols**. This
    object carries no AGC, and that is deliberate: a receiver composing it
    already levels in its own front-end cascade (dp_RateConverter_enable_agc(),
    one per receiver), so an AGC here would be a second one integrating against
    the first. The level to hit is not a tuned number — the TED normalises by
    its own construct-time slope, and that slope is computed for the reference
    the bank already defines, `10*log10(bank_e0 / bank_sps)`, which is ~0 dB
    because the bank normalises by its own pulse energy. See
    dp_RateConverter_agc_ref_db(), which is defined for any matched cascade
    whether or not an AGC is enabled.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import RateSync
    >>> obj = RateSync()

    """

    def __init__(
        self,
        sps: float = 4.0,
        pulse: Literal["iandd", "rrc"] = "rrc",
        beta: float = 0.35,
        span: int = 8,
        m: int = 2,
        num_phases: int = 1024,
        bn: float = 0.01,
        zeta: float = 0.707,
        ted: Literal["gardner", "dttl", "dttl_inphase"] = "gardner",
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Recover symbols from an oversampled cf32 baseband block. The owned
        RateConverter's terminal stage IS the matched filter, and the polyphase
        arm its accumulator selects IS the fractional timing delay, so one dot
        product does the rate conversion, the matched filtering and the
        interpolation. Every m-th output is an on-time strobe and the output
        m/2 back is the transition gate; a Gardner or DTTL detector drives a PI
        loop that steers the terminal stage's control port. State carries
        across calls, so contiguous blocks give the same symbols as one large
        block.

        dp_ratesync_step() in a loop, with the TED specialised per detector;
        state carries across calls, so contiguous blocks give the same symbols
        as one large block.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input samples.
        out : npt.NDArray[np.complex64] | None
            Recovered symbols.

        Returns
        -------
        NDArray[np.complex64]
            Symbols written to out.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import RateSync
        >>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,
        ...                 1.0, -1.0)
        >>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)  # 8 samp/sym
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.01)
        >>> y = rs.steps(x)             # one symbol per transmitted symbol
        >>> round(rs.rate, 2)           # tracked samples per symbol
        8.0
        >>> bool(rs.lock_stat > 0.55)   # the timing loop has locked
        True

        """

    def steps_max_out(self) -> int:
        """Output-buffer hint for the generated binding; 0 means "the input
        length is already a safe bound" — with `sps >= m >= 2` a block can
        never yield more symbols than it has samples (mirrors symsync).

        Returns
        -------
        int
            0.
        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context and register the probes.

        Registers eight probes, emitted once per recovered symbol and further
        thinned by decim: "<prefix>.e" (normalised TED error), "<prefix>.ctrl"
        (the per-input control steering the strobe), "<prefix>.rate" (tracked
        samples/symbol), "<prefix>.lock" (last block-averaged lock_signal),
        "<prefix>.locked" (0/1), "<prefix>.mu" (the timing NCO's fractional
        phase — see dp_resamp_get_ctrl_acc()), "<prefix>.prop" (the loop
        filter's proportional term, kp times `e`) and "<prefix>.integ" (its
        integrator). Passing NULL detaches.

        A record's `n` is the input sample whose push brought the symbol out,
        whatever blocks the input came in: when it was observed. Behind a
        decimation by D that is up to D - 1 inputs after the timing NCO
        strobed; the symbol's center is dp_RateConverter_get_group_delay()
        inputs before the strobe. The probes are on the enable
        "<prefix>.symbol", numbered from the attach, and from a reset or a
        restored state on. "<prefix>.locked" is a flag and is recorded when it
        changes, not at every symbol (dp_tlm_probe_state()). Setup path, never
        hot: the context is borrowed and must outlive the attachment (SPSC
        rules in dp_tlm/dp_tlm_core.h).

        The three form one readable picture of the loop: `e` is what the
        detector saw, `ctrl` is what the filter did about it, and `mu` is where
        the sampling instant ended up as a result — the only one of the three
        that is a physical position rather than a correction.

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "sync".
        decim : int, default 1
            Emit every decim-th symbol; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import RateSync
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 14)
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.01)
        >>> rs.set_telemetry(tlm, "sync")   # register the eight timing probes
        >>> tlm.probe_count
        8
        >>> "sync.rate" in tlm.probe_names   # tracked samples/symbol
        True

        """

    def configure(self, bn: float, zeta: float) -> None:
        """Recompute the loop gains for a new (bn, zeta); preserve the timing
        estimate. Raises ValueError, changing nothing, when (bn, zeta) is
        outside the loop filter's domain: bn >= 0 and zeta > 0, both finite,
        with finite gains.

        Only the PI coefficients change; the integrator, and therefore the
        tracked rate and the lock, carries through untouched. Use it to narrow
        the loop after acquisition (a wide bn pulls in fast, a narrow one
        tracks with less jitter) without forcing a re-acquire.

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalised to the symbol rate.
        zeta : float
            Damping factor (1.0 = critical; 0.707 usual).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``RateSync: (bn, zeta) is outside the loop filter's domain (need bn
            >= 0 and zeta > 0, both finite, whose loop gains come out
            finite)``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import RateSync
        >>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,
        ...                 1.0, -1.0)
        >>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)  # 8 samp/sym
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.01)
        >>> _ = rs.steps(x)              # acquire and lock
        >>> rs.locked
        True
        >>> rs.configure(0.002, 0.707)   # narrow the loop; lock is kept
        >>> round(rs.bn, 3)
        0.002
        >>> rs.locked
        True

        """

    def configure_lock_raw(
        self,
        avgs: int,
        up_thresh: float,
        down_thresh: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Direct control of the lock detector's geometry: an explicit
        non-coherent block size (avgs), a split declare/drop threshold pair on
        lock_stat (level hysteresis), and both verify counts (time hysteresis)
        independently. Re-tuning clears the in-flight block sum and drops the
        lock so the next decision uses only looks gathered under the new
        config. The (pfa, pd) sizing entry point symsync exposes is
        deliberately not mirrored here: its constants were calibrated against
        symsync's own geometry by Monte Carlo, and re-exposing the formula for
        a different front end without repeating that validation would assert a
        calibration nobody measured.

        The block size (avgs), a split declare/drop threshold pair on lock_stat
        (level hysteresis) and both verify counts (time hysteresis). Re-tuning
        clears the in-flight block sum and drops the lock, so the next decision
        uses only looks gathered under the new config.

        Parameters
        ----------
        avgs : int
            Looks per decision; clamped >= 1. A look is a symbol, or with
            "dttl_inphase" a symbol whose sign differs from the last one's.
        up_thresh : float
            Declare threshold on lock_stat.
        down_thresh : float
            Drop threshold; <= up_thresh for level hysteresis.
        n_up : int
            Consecutive above-threshold decisions to declare.
        n_down : int
            Consecutive below-threshold decisions to drop.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import RateSync
        >>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,
        ...                 1.0, -1.0)
        >>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.01)
        >>> _ = rs.steps(x)
        >>> rs.locked
        True
        >>> rs.configure_lock_raw(64, 0.5, 0.4, 2, 4)  # drops the lock
        >>> rs.locked
        False
        >>> rs.lock_stat                 # the in-flight block was cleared
        0.0

        """

    def configure_acquisition(self, symbols: int, quality: float) -> None:
        """Turn the built-in acquisition on (symbols > 0) or off (0). On, the
        object estimates the symbol timing feedforward over `symbols` symbols
        on a matched filter of its own, repeats until an estimate's quality is
        `quality` or more, and seeds the loop with it, so the time to a closed
        loop is a count. A declared lock that drops starts it again. Raises
        ValueError, changing nothing, for a quality outside (0, 1) or an sps
        under 4.

        On, the object starts by estimating: a feedforward timing estimate over
        symbols symbols on a matched filter of its own
        (dp_timing_est_create_matched()), repeated until one has a quality of
        quality or more, then handed to the loop as a seed. The loop closes on
        it, so the time to a closed loop is a count: the estimator's lead-in,
        then symbols symbols an attempt. A declared lock that drops starts it
        again (dp_ratesync_set_presence() says from which rate).
        dp_ratesync_get_settle_time() counts one attempt.

        Both figures are the caller's. The block's length sets the estimate's
        error and the threshold its false-alarm probability, and neither has a
        derived default yet: the estimator's validation report
        (`src/doppler/estimation/tests/validation/timing_est/results.md`) gives
        the error and the pass rate against both.

        If the lock is not declared when this is called the loop is put in
        acquiring at once. Off (symbols 0), the loop is in tracking and stays
        there, which is the object as it was built.

        Parameters
        ----------
        symbols : int
            Symbols an attempt estimates over; 0 turns it off.
        quality : float
            The estimate's `quality` at or above which it seeds; over 0 and
            under 1. Ignored when symbols is 0.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``RateSync: acquisition needs sps >= 4 and 0 < quality < 1``, with
            the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import RateSync
        >>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,
        ...                 1.0, -1.0)
        >>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.01)
        >>> rs.configure_acquisition(128, 0.05)
        >>> rs.lifecycle
        'acquiring'
        >>> y = rs.steps(x)
        >>> rs.lifecycle, rs.valid
        ('tracking', True)

        """

    def seed(self, eye: float, rate: float = 0.0) -> None:
        """Seed the loop from a timing the caller already has: `eye` is an eye
        center on the input's timeline, in samples since create or reset (any
        one of them, past or future), and `rate` the symbol clock's offset to
        start from, sps / true_sps - 1. The loop closes on it. Raises
        ValueError, changing nothing, for a non-finite eye or a rate of
        magnitude 0.5 or more.

        eye is an eye center on the input's timeline: the index, counted from
        create or reset and not whole, of a sample instant where a symbol is to
        be read. Other eye centers are whole symbols either side, so any one of
        them will do, past or future. The object finds how far the terminal
        stage's next output is from one (the stage's accumulator and the
        cascade's group delay say where that output reads) and seeds the loop
        with it, dp_ratesync_loop_seed(). The built-in acquisition makes this
        call with its estimate.

        Parameters
        ----------
        eye : float
            An eye center, input samples since create or reset.
        rate : float, default 0.0
            The symbol clock's offset to start the loop's rate state from,
            symbols a symbol: `sps / true_sps - 1`, 0 for the nominal clock.
            Magnitude under 0.5.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``RateSync: seed needs a finite eye and |rate| < 0.5``, with the
            return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import RateSync
        >>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,
        ...                 1.0, -1.0)
        >>> x = np.repeat(syms, 8)[5:].astype(np.complex64)  # edges at 3, 11, ...
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.0)  # does not steer
        >>> rs.seed(6.5)                         # a symbol's center
        >>> v = np.array(rs.steps(x)).real[4:-4]
        >>> bool(np.mean(np.abs(v)) ** 2 / np.mean(v ** 2) > 0.99)  # in the eye
        True

        """

    def reset(self) -> None:
        """Re-seed the timing loop, the cascade's filter memories, the strobe
        ring and the prime countdown.

        Configuration (sps, pulse, bank, bn, zeta, ted, lock geometry) is kept;
        only the running state is cleared, so a re-run of the same stream from
        a reset object reproduces its first-run symbols bit for bit.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import RateSync
        >>> syms = np.where(np.random.default_rng(3).integers(0, 2, 3000) > 0,
        ...                 1.0, -1.0)
        >>> x = (0.25 * np.repeat(syms, 8)).astype(np.complex64)
        >>> rs = RateSync(sps=8.0, pulse="iandd", m=4, bn=0.01)
        >>> first = np.array(rs.steps(x))
        >>> rs.reset()
        >>> rs.ctrl, rs.locked           # back to the post-create state
        (0.0, False)
        >>> bool(np.array_equal(first, np.array(rs.steps(x))))  # reproducible
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the RateSync has already been destroyed.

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

        Raises ``RuntimeError`` if the RateSync has already been destroyed.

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
        ``RuntimeError`` if the RateSync has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def settle_time(self) -> float:
        """Symbols emitted before the timing has settled: where a steady-state
        measurement of the output may start.
        """

    @property
    def bn(self) -> float:
        """Timing-loop noise bandwidth, normalised to the symbol rate. Writing
        it re-derives the loop gains at the damping already in use, exactly as
        configure() does.

        Raises
        ------
        ValueError
            On assignment, if ``dp_ratesync_set_bn`` refuses the value by
            returning non-zero. The exception message is ``RateSync: bn is
            outside the loop filter's domain (need bn >= 0, finite, whose loop
            gains come out finite)``, with the return code appended.
        """
    @bn.setter
    def bn(self, value: float) -> None: ...
    @property
    def timing_error(self) -> float:
        """Last normalised TED error — the loop stress."""

    @property
    def rate(self) -> float:
        """Smoothed tracked samples per symbol. Departs from the nominal `sps`
        by exactly the sample-clock offset being tracked, so it is the
        estimator a rate-disciplining caller reads.
        """

    @property
    def ctrl(self) -> float:
        """Current per-input rate deviation steering the terminal stage's
        accumulator.
        """

    @property
    def lock_stat(self) -> float:
        """Last block-averaged lock statistic:
        mean(2*(|on-time|^2-|mid|^2)/(|on-time|^2+|mid|^2)) over the configured
        avgs looks. This, not an error-vector magnitude, is the honest lock
        indicator -- a single cycle slip during acquisition drags a windowed
        EVM by 20 dB while the eye stays wide open at +0.75.
        """

    @property
    def lock_interval(self) -> float:
        """Input samples between two decisions of the lock."""

    @property
    def locked(self) -> bool:
        """Current timing-lock decision: True after the verify count of
        consecutive above-threshold decisions, False again after the drop count
        of consecutive below-threshold ones.
        """

    @property
    def presence(self) -> int:
        """The presence input: is the signal known to be there by evidence
        other than the symbol lock (a code lock and a carrier lock, in a DSSS
        receiver)? It decides where a lost symbol lock goes: coasting at the
        held rate with it, acquiring from a zero rate without. Lowering it
        during a coast ends the coast in acquiring. Non-zero is present, and it
        reads back as set; 0 after create or reset.
        """
    @presence.setter
    def presence(self, value: int) -> None: ...
    @property
    def valid(self) -> bool:
        """Is the symbol just emitted valid: the loop tracking, no seed in
        progress and the lock declared. With no acquisition configured it is
        `locked`.
        """

    @property
    def lifecycle(self) -> Literal["acquiring", "tracking", "coasting"]:
        """Where the timing loop is, by name: "acquiring" (the loop open, the
        estimator running), "tracking" (the loop closed) or "coasting" (the
        loop held at its rate, the estimator running). Always "tracking" with
        no acquisition configured.
        """

    @property
    def clipped(self) -> bool:
        """True if the cascade's CIC stage has clipped its input since the last
        reset(). A CIC bounds its input to its full scale (4.0 as built) and
        clips silently at and past that, which no timing metric reveals -- an
        overdriven front end degrades EVM by 25 dB with a perfectly healthy
        lock. Always False when the plan contains no CIC stage.
        """

    @property
    def _capsule(self) -> Any:
        """This object's lock detector, lent to LockCombine.watch(). The watch
        keeps it alive.
        """

    def destroy(self) -> None:
        """Close the object; the memory goes with its last user.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this, or use the object as a context manager,
        to end its use at a definite point.

        A consumer this object's ``_capsule`` was handed to may still hold its
        pointer, and keeps this object alive while it does: the memory is freed
        when the last of them, and this object, are gone, not here (gh-2346).
        Idempotent: calling it again does nothing. Every other method raises
        ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "RateSync":
        """Enter a context manager, returning this object.

        Lets a RateSync be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        RateSync
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the RateSync.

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
class CarrierMpsk:
    """Create an M-PSK carrier loop instance.

    Parameters
    ----------
    bn : float, default 0.05
        Loop noise bandwidth (default 0.05), of the closed loop given a
        unit-slope detector (see LoopFilter). The detector's slope is 1 per
        radian at every signal level and falls below 1 as the SNR per symbol
        falls (about 0.6 at 0 dB for BPSK, and near 0 at 6 dB for 8-PSK), so
        the delivered loop is narrower at low SNR.
    zeta : float, default 0.707
        Damping factor (default 0.707).
    init_norm_freq : float, default 0.0
        Seed carrier frequency, cycles/sample (default 0.0).
    tsamps : int, default 64
        Samples per symbol (default 64); 0 is refused.
    bn_fll : float, default 0.0
        FLL-assist bandwidth (default 0.0 = pure PLL).
    m : int, default 4
        Constellation order M, 2/4/8 (default 4 = QPSK).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``CarrierMpsk: invalid
        parameter (need m in {2,4,8}, tsamps >= 1, and bn >= 0 and zeta > 0,
        both finite, whose loop gains come out finite, and bn_fll >= 0 and
        finite)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import CarrierMpsk
    >>> obj = CarrierMpsk()

    """

    def __init__(
        self,
        bn: float = 0.05,
        zeta: float = 0.707,
        init_norm_freq: float = 0.0,
        tsamps: int = 64,
        bn_fll: float = 0.0,
        m: int = 4,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """De-rotate a cf32 block with the integer-NCO carrier, coherently
        integrate over each tsamps-sample symbol, run the decision-directed
        M-PSK discriminator (slice to the nearest constellation point, error
        Im(P*conj(ahat))/|P|), and emit one complex prompt symbol per symbol.
        The loop tracks a small residual carrier (bulk Doppler removed
        upstream); it locks to one of m phases, so resolve the M-fold ambiguity
        downstream (mpsk_diff_demap or a sync word). At m=2 this is exactly the
        BPSK Costas loop.

        The block form of the inline wipeoff/update pair: for each input sample
        it de-rotates by the carrier NCO and accumulates the coherent
        integrate-and-dump; every tsamps samples it dumps the prompt, runs the
        decision-directed M-PSK discriminator (slice to the nearest
        constellation point, error `Im(P conj(ahat))/|P|`, plus the optional
        cross-product FLL assist), filters the error, and steers the NCO
        frequency and phase. Exactly one de-rotated prompt is emitted per
        completed symbol; a trailing partial symbol is carried in the
        accumulator to the next call, so a stream can be fed in blocks of any
        length with no seam.

        The loop locks to one of m carrier phases — an M-fold ambiguity on the
        absolute constellation orientation. Resolve it downstream (differential
        demapping or a sync word); this call only recovers the carrier and
        returns the prompts. At m = 2 it is exactly the BPSK Costas loop.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input block, one complex baseband sample per element.
        out : npt.NDArray[np.complex64] | None
            Prompt output buffer. Each prompt is the I&D sum divided by tsamps
            (the mean de-rotated sample).

        Returns
        -------
        NDArray[np.complex64]
            Number of prompts written: one per completed integrate-and-dump
            period, `(carried + x_len) / tsamps` where `carried` is the partial
            symbol held from the previous call, capped at max_out. From Python,
            the prompt array.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.mpsk import mpsk_map
        >>> from doppler.track import CarrierMpsk
        >>> rng = np.random.default_rng(0)
        >>> sps = 16
        >>> labels = rng.integers(0, 4, 400).astype(np.uint8)
        >>> sig = np.repeat(mpsk_map(labels, 4), sps).astype(np.complex64)
        >>> k = np.arange(len(sig))
        >>> rx = (sig * np.exp(2j * np.pi * 0.002 * k)).astype(np.complex64)
        >>> c = CarrierMpsk(bn=0.04, zeta=0.707, init_norm_freq=0.0,
        ...                 tsamps=sps, bn_fll=0.02, m=4)
        >>> prompts = c.steps(rx)          # one prompt per symbol
        >>> prompts.shape
        (400,)
        >>> round(c.norm_freq, 4)       # tracked the residual carrier 0.002
        0.002
        >>> round(c.lock_metric, 2)        # decision-aligned lock metric -> 1
        1.0

        """

    def steps_max_out(self) -> int:
        """Output capacity hint for dp_carrier_mpsk_steps().

        steps() emits at most one prompt per input sample, so the binding sizes
        the buffer to the input length; this returns the "caller sizes it"
        sentinel.

        Returns
        -------
        int
            Always 0.
        """

    def configure(self, bn: float, zeta: float) -> None:
        """Recompute the loop gains for a new (bn, zeta); preserves the
        frequency/phase estimate. Raises ValueError, changing nothing, when
        (bn, zeta) is outside the loop filter's domain: bn >= 0 and zeta > 0,
        both finite, with finite gains.

        Re-derives the proportional/integral gains of the embedded 2nd-order
        loop filter for the new noise bandwidth and damping, leaving the
        running frequency and phase estimate (the NCO and the loop integrator)
        untouched — a live lock survives a re-tune. Use it to widen the loop
        for fast pull-in and then narrow it for low-jitter tracking,
        mid-stream.

        Parameters
        ----------
        bn : float
            Loop noise bandwidth, normalised to the symbol rate.
        zeta : float
            Damping factor (1.0 = critical; 0.707 usual).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``configure failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import CarrierMpsk
        >>> c = CarrierMpsk(bn=0.02, zeta=0.707, init_norm_freq=0.01,
        ...                 tsamps=16, bn_fll=0.0, m=4)
        >>> round(c.bn, 3)
        0.02
        >>> c.configure(bn=0.05, zeta=1.0)   # widen the loop mid-stream
        >>> round(c.bn, 3)
        0.05
        >>> round(c.norm_freq, 3)            # frequency estimate preserved
        0.01

        """

    def reset(self) -> None:
        """Re-seed the loop to the create-time frequency/phase; preserve
        config.

        Returns the NCO to the seed carrier passed at construction, zeroes the
        integrate-and-dump accumulator, the FLL history, and the lock/error
        diagnostics, and re-primes the loop integrator to the matching
        per-symbol frequency — the exact state a fresh dp_carrier_mpsk_create()
        leaves. The tuning (bn, zeta, bn_fll, tsamps, m) is untouched. Call it
        at a capture boundary so a lock reached on one segment does not bias an
        unrelated next one.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.mpsk import mpsk_map
        >>> from doppler.track import CarrierMpsk
        >>> rng = np.random.default_rng(1)
        >>> sig = np.repeat(
        ...     mpsk_map(rng.integers(0, 4, 100).astype(np.uint8), 4),
        ...                 16).astype(np.complex64)
        >>> rx = (sig * np.exp(2j * np.pi * 0.003 * np.arange(len(sig)))
        ...       ).astype(np.complex64)
        >>> c = CarrierMpsk(bn=0.04, zeta=0.707, init_norm_freq=0.0,
        ...                 tsamps=16, bn_fll=0.02, m=4)
        >>> _ = c.steps(rx)
        >>> round(c.norm_freq, 3)   # loop pulled onto the residual carrier
        0.003
        >>> c.reset()               # back to the create-time seed
        >>> round(c.norm_freq, 3)
        0.0

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the CarrierMpsk has already been destroyed.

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

        Raises ``RuntimeError`` if the CarrierMpsk has already been destroyed.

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
        ``RuntimeError`` if the CarrierMpsk has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def bn(self) -> float:
        """PLL loop noise bandwidth in force, normalised to the symbol rate.

        Raises
        ------
        ValueError
            On assignment, if ``dp_carrier_mpsk_set_bn`` refuses the value by
            returning non-zero. The exception message is ``CarrierMpsk: bn is
            outside the loop filter's domain (need bn >= 0, finite, whose loop
            gains come out finite)``, with the return code appended.
        """
    @bn.setter
    def bn(self, value: float) -> None: ...
    @property
    def norm_freq(self) -> float:
        """Current carrier-NCO frequency estimate, cycles/sample."""
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def lock_metric(self) -> float:
        """Decision-aligned lock metric."""

    @property
    def last_error(self) -> float:
        """Last PLL phase-discriminator output, `Im(P conj(ahat))/|P|`."""

    @property
    def bn_fll(self) -> float:
        """FLL-assist bandwidth (0 = pure PLL).

        Raises
        ------
        ValueError
            On assignment, if ``dp_carrier_mpsk_set_bn_fll`` refuses the value
            by returning non-zero. The exception message is ``CarrierMpsk:
            bn_fll must be >= 0 and finite (0 = pure PLL)``, with the return
            code appended.
        """
    @bn_fll.setter
    def bn_fll(self, value: float) -> None: ...
    @property
    def m(self) -> int:
        """Constellation order M."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "CarrierMpsk":
        """Enter a context manager, returning this object.

        Lets a CarrierMpsk be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        CarrierMpsk
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the CarrierMpsk.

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
class CarrierNda:
    """Create an NDA carrier loop instance.

    Parameters
    ----------
    bn : float, default 0.01
        Loop noise bandwidth (default 0.01), of the closed loop at high SNR; it
        falls with the SNR per arm as the discriminator's gain does.
    zeta : float, default 0.707
        Damping factor (default 0.707).
    init_norm_freq : float, default 0.0
        Seed carrier frequency, cycles/sample (default 0.0).
    sps : int, default 8
        Samples per symbol (default 8).
    n : int, default 4
        MA window divisor: window = sps/n (default 4; sps%n==0).
    m : int, default 4
        Constellation order M, 2/4/8 (default 4 = QPSK).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``CarrierNda: invalid
        parameter (need m in {2,4,8}, sps a whole multiple of n with sps / n <=
        64, and bn >= 0 and zeta > 0, both finite, whose loop gains come out
        finite)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import CarrierNda
    >>> obj = CarrierNda()

    """

    def __init__(
        self,
        bn: float = 0.01,
        zeta: float = 0.707,
        init_norm_freq: float = 0.0,
        sps: int = 8,
        n: int = 4,
        m: int = 4,
    ) -> None: ...
    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """De-rotate a cf32 block with the integer-NCO carrier and return the
        de-rotated samples (one per input sample). Internally the loop runs a
        non-data-aided M-th-power discriminator on an I/Q arm
        integrate-and-dump at n dumps per symbol and steers the NCO, so it
        acquires the carrier with no symbol timing and no data present (it
        strips the M-PSK modulation by raising the arm sample to the Mth
        power). It locks to one of m phases (M-fold ambiguity), resolved
        downstream. Read norm_freq for the tracked carrier and lock for the
        carrier lock metric.

        Runs the non-data-aided carrier loop over the block: each sample is
        wiped off by the integer-phase NCO, the de-rotated sample slides the
        I/Q moving-average arm, and the M-th-power discriminator (which strips
        the M-PSK data modulation) steers the NCO frequency and phase. Because
        the discriminator is data- and timing-independent, this acquires the
        carrier with no symbol timing and no data present — a bare carrier, or
        a modulated carrier before timing lock. It resolves to one of m carrier
        phases (M-fold ambiguity, resolved downstream). Read norm_freq for the
        tracked carrier (cycles/sample) and lock for the carrier lock metric.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input samples (average power at or below unity).
        out : npt.NDArray[np.complex64] | None
            De-rotated samples, one per input.

        Returns
        -------
        NDArray[np.complex64]
            Number of de-rotated samples written to out (equals x_len); 0, with
            nothing written, when an update period other than 1 is set
            (dp_carrier_nda_set_update_period()).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,
        ...                sps=8, n=4, m=4)
        >>> rng = np.random.default_rng(0)
        >>> k = np.arange(40000)
        >>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (
        ...      rng.standard_normal(k.size)
        ...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)
        >>> y = c.steps(x)                 # de-rotated toward DC
        >>> y.shape[0]
        40000
        >>> round(c.norm_freq, 4)          # tracked carrier, cycles/sample
        0.001
        >>> c.lock > 0.5                    # carrier lock metric, ~1 at lock
        True

        """

    def steps_max_out(self) -> int:
        """Output capacity hint for dp_carrier_nda_steps(): always 0.

        The output is one sample per input, so size out to the input length.

        Returns
        -------
        int
            0 (no state-derived bound).
        """

    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context and register the carrier
        loop's probes on it. Registers seven probes, a record of each at every
        update, which is every input sample (use decim to thin the stream):
        "<prefix>.lock" (the lock statistic: the EMA, ~1 when phase-locked, or
        the last block's R), "<prefix>.e" (the M-th-power phase discriminator —
        the loop stress), "<prefix>.freq" (the tracked carrier frequency,
        cycles/sample), "<prefix>.locked" (the verify-counted lockdet decision,
        0/1), "<prefix>.nco" (the full NCO command, cycles/sample),
        "<prefix>.freq_rate" (the rate in use, cycles/sample^2) and
        "<prefix>.freq_rate_held" (the averaged one a mark would take, the same
        unit); the last two are 0 at order 2. Passing NULL detaches.
        "<prefix>.locked" is a flag and is recorded when it changes, not at
        every update (dp_tlm_probe_state()). Setup path, never hot: call before
        the producer thread starts stepping; the context is borrowed and must
        outlive the attachment (SPSC rules in dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "car" or "rx.car".
        decim : int, default 1
            Emit every decim-th update; >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 14)
        >>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)
        >>> c.set_telemetry(tlm, "car", decim=8)
        >>> sorted(tlm.probe_names)
        ['car.e', 'car.freq', 'car.freq_rate', 'car.freq_rate_held', 'car.lock', 'car.locked', 'car.nco']
        >>> x = np.exp(2j * np.pi * 0.005 * np.arange(4096)).astype(
        ...     np.complex64)
        >>> _ = c.steps(x)
        >>> recs = tlm.read()
        >>> len(recs[recs["probe"] == tlm.probe_id("car.e")]) == 4096 // 8
        True

        """

    def configure_lock(
        self,
        up_thresh: float,
        down_thresh: float,
        n_up: int,
        n_down: int,
    ) -> None:
        """Re-tune the carrier lock detector: locked flips up after n_up
        consecutive samples with the lock-signal EMA above up_thresh, and drops
        after n_down consecutive samples below down_thresh (level + time
        hysteresis; see detection.LockDet). Defaults are 0.5/0.4 with 64 up /
        32 down. The THRESHOLDS are Pfa-derived: 0.5 is 4.416 sigma on the
        statistic's H0 spread, a per-look false-alarm rate of 5e-6, and it
        means that at every M because the limited statistic's H0 variance is
        1/2 for all of them. The VERIFY COUNT is not derived that way and must
        not be. Compounding a per-look Pfa over n_up assumes successive looks
        are independent; this detector steps once per sample and its lock EMA
        stays correlated for roughly 39 samples, so a shorter count is counting
        one look several times. Measured against noise-only input, n_up=8 --
        the value MpskReceiver uses on this same statistic -- false-locked 4
        trials in 30, while 64 was the smallest count clean over 300. Raise
        n_up rather than lower it unless you have re-measured. A live lock
        survives the re-tune; the in-flight verify run restarts.

        Full lockdet control, mirroring dp_costas_configure_lock(): a split
        declare/drop threshold pair on the lock-signal EMA (level hysteresis)
        and both verify counts (time hysteresis). Defaults (0.5/0.4, 64 up / 32
        down) start from MpskReceiver's own carrier lock-indicator thresholds,
        but size n_up independently: `lock` is a fast per-sample EMA, so
        consecutive looks are highly autocorrelated and MpskReceiver's own
        n_up=8 does not compound the false-declare rate the way it would for
        independent looks (direct Monte Carlo against a noise-only, no-carrier
        input found real false locks at n_up=8; n_up=64 was the smallest verify
        count that reliably eliminated them -- see carrier_nda_core.c's
        CARRIER_NDA_LOCK_DEFAULT_* comment for the exact trial data). A live
        lock survives the re-tune; the in-flight verify run restarts. It
        re-tunes the EMA's rule: with a block lock set
        (dp_carrier_nda_set_block_lock()), it returns to the EMA first, so
        block_thresh and the rule in force never disagree.

        Parameters
        ----------
        up_thresh : float
            Declare threshold on the lock-signal EMA.
        down_thresh : float
            Drop threshold; choose <= up_thresh for level hysteresis.
        n_up : int
            Consecutive above-threshold samples to declare; clamped >= 1.
        n_down : int
            Consecutive below-threshold samples to drop; clamped >= 1.

        Examples
        --------
        >>> from doppler.track import CarrierNda
        >>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)
        >>> c.locked
        False
        >>> c.configure_lock(0.6, 0.5, 16, 64)   # tighter declare, slower drop

        """

    def set_update_period(self, t_upd: float) -> None:
        """Set the loop's update period: t_upd samples a loop update.

        For a composer that updates the loop once a block
        (dp_carrier_nda_update() once a sum, dp_carrier_nda_wipeoff() once a
        sample). The loop is designed per update: `bn` becomes the noise
        bandwidth times the update period (`B_L * t_upd / fs`), and the
        filter's output, a frequency in cycles an update, is spread over the
        update's samples (dp_carrier_nda_steer()). The frequency readouts
        follow. The configured `bn` and `zeta` are kept. On a running loop the
        integrator, which holds cycles an update, is rescaled by the new period
        over the old, so the tracked frequency (cycles a sample) and the
        command held for the next sample are unchanged by the call; the NCO and
        the lock are not touched.

        dp_carrier_nda_steps() runs the loop once a sample, so it is defined at
        the default 1 only: at any other period it writes nothing and returns
        0.

        Parameters
        ----------
        t_upd : float
            Samples an update, finite and >= 1 (it may be fractional: a code
            period of 2,750.4 samples).

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``CarrierNda: the update period must be finite and >= 1, and is set
            before order 3``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)
        >>> c.set_update_period(3500.0)   # once a code period of 3,500 samples
        >>> len(c.steps(np.ones(8, dtype=np.complex64)))   # steps() is per sample
        0

        """

    def set_denominator(
        self,
        alpha: float = 1.0,
        gamma_d: float = 0.0,
    ) -> None:
        """Choose what divides the phase error: the update's power averaged
        with weight alpha, less the caller's noise power when gamma_d is set.

        One parametrization covers the three forms:

        - `alpha = 1, gamma_d = 0`: one update's own `|z|^2`, the limiter (the
          default; dp_carrier_nda_disc()'s arithmetic, exactly);
        - `alpha < 1, gamma_d = 0`: the average, the averaged form;
        - `gamma_d > 0`: the average less the noise, clamped between the design
          point's signal share, `avg * gamma_d/(gamma_d + 1)`, and the average
          itself, the unit form.

        At update SNR `gamma` the limiter's gain falls with the SNR, the
        averaged form's is `gamma/(gamma + 1)`, and the unit form's is 1 while
        the caller's noise power holds (dp_carrier_nda_update()). The clamp
        keeps the unit form's gain at most the design point's 1, and its sign
        the average's, at boot or when the noise estimate is off.

        Every form but the limiter is derived at M = 2 only and refused at M =
        4 and 8. Setting a form clears the running average; the loop's other
        state is untouched.

        Parameters
        ----------
        alpha : float, default 1.0
            The average's EMA weight an update, in (0, 1]: 1/256 at the
            415.1-B-1 point, 1 for the limiter.
        gamma_d : float, default 0.0
            The design update SNR, linear: > 0 for the unit form, 0 otherwise.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``CarrierNda: the denominator needs alpha in (0, 1] and a finite
            gamma_d >= 0, and any form but the limiter (alpha 1, gamma_d 0)
            needs m = 2``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import CarrierNda
        >>> c = CarrierNda(bn=0.01, sps=8, n=1, m=2)
        >>> c.set_denominator(1.0 / 256.0, 2.4)   # the unit form, gamma_d 3.8 dB
        >>> c.set_denominator(1.0, 0.0)           # back to the limiter

        """

    def set_block_lock(
        self,
        len: int,
        pfa: float = 1e-3,
        n_up: int = 2,
        n_down: int = 3,
    ) -> None:
        """Decide the lock on a block: the ratio of sums over len updates,
        against the exact threshold at pfa.

        `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` over a block of updates, dumped
        once a block. On noise alone `(R + 1)/2` is exactly `Beta(len/2,
        len/2)`: the block's own total power is the noise reference, so the
        threshold needs no noise estimate. It is that law's upper pfa point,
        through dp_det_threshold_f() (`R > r` is `X/Y > (1 + r)/(1 - r)` for
        `X, Y` chi-square on len degrees). The decision takes n_up blocks above
        it to declare and n_down below it to drop (one threshold, time
        hysteresis only). `lock` then reads the last block's R.

        len 0 returns to the per-sample EMA and its default rule
        (dp_carrier_nda_configure_lock()'s). M = 2 only. Either way the lock
        decision restarts unlocked, and the block in progress is cleared.

        Parameters
        ----------
        len : int
            Updates a block, 2 to DP_CARRIER_NDA_BLOCK_MAX_LEN; or 0 for the
            EMA.
        pfa : float, default 1e-3
            The false-alarm rate a block, in (0, 1/2): at 1/2 or more the
            threshold is at or under 0 and the lock declares on noise as often
            as not.
        n_up : int, default 2
            Blocks above the threshold to declare; clamped >= 1.
        n_down : int, default 3
            Blocks below it to drop; clamped >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``CarrierNda: the block lock needs m = 2, len 0 or >= 2 and pfa in
            (0, 1)``, with the return code appended (gh-869).

        Examples
        --------
        >>> from doppler.track import CarrierNda
        >>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)
        >>> c.set_block_lock(31, 1e-3, 2, 3)
        >>> round(c.block_thresh, 3)   # the Beta(15.5, 15.5) upper 1e-3 point
        0.518

        """

    def hold_here(self) -> None:
        """Mark the point a coast returns to: this frequency, and the averages
        and the lock's block as they are.

        Call while the loop is known to be on its signal. The updates between
        the last mark and the loss were made on noise, and set_coast() undoes
        them. A retune of the update period carries the mark with it. A new
        seed, a reset, or a new denominator or lock drops it.

        At order 3 the mark is a frequency and a rate, and it moves on by that
        rate every period, so a coast goes back to where the marked ramp is
        now. Writing `norm_rate` is a new mark too, at the present frequency.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> x = np.exp(2j * np.pi * 0.01 * np.arange(4000)).astype(np.complex64)
        >>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)
        >>> for block in np.split(x, 4):        # as the samples arrive
        ...     _ = loop.steps(block)
        ...     if loop.locked:                 # still on the signal: mark it
        ...         loop.hold_here()
        >>> loop.locked, round(loop.norm_freq, 4)
        (True, 0.01)

        """

    def set_coast(self, coast: bool) -> None:
        """Hold the loop through a dropout, or run it (the default).

        On entry the loop goes back to the last hold_here(), if there is one,
        and the NCO runs at that integrator's frequency from the phase it has
        now: the phase at the mark is old, and going back to it would throw
        away the phase the signal returns on. While held the carrier is still
        wiped off, and no update is made, so the lock has no new evidence: it
        is down, and needs its whole count to declare again.

        At order 3 the frequency goes on along the marked rate, one
        dp_carrier_nda_hold() or dp_carrier_nda_update() a period. When the
        coast ends the loop pulls in with that rate held, until lock is
        declared or for DP_CARRIER_NDA_BACK_BN `/ bn` updates. A second coast
        in the same dropout is the first one continued: what the loop did in
        between is dropped. That holds without a hold_here() too: a coast then
        marks where it starts, and the mark lasts until the loop is back, by
        lock or by that many updates.

        Setting the value it already has changes nothing.

        Parameters
        ----------
        coast : bool
            True to hold, False to run. C: nonzero or 0.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> x = np.exp(2j * np.pi * 0.01 * np.arange(4000)).astype(np.complex64)
        >>> rng = np.random.default_rng(1)
        >>> noise = rng.standard_normal(4000).astype(np.complex64)
        >>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)
        >>> _ = loop.steps(x)
        >>> loop.locked, round(loop.norm_freq, 4)
        (True, 0.01)
        >>> loop.hold_here()                    # on the signal: mark it
        >>> good = loop.norm_freq
        >>> _ = loop.steps(noise)               # it is gone, and the loop walks
        >>> loop.norm_freq == good
        False
        >>> loop.set_coast(True)
        >>> _ = loop.steps(noise)               # held: no walk
        >>> loop.norm_freq == good, loop.locked
        (True, False)
        >>> loop.set_coast(False)               # it is back

        """

    def set_order(self, order: int, bn: float) -> None:
        """Choose the loop's order: 2, the default, or 3.

        On a live loop. The tracked frequency and the hold point's go with it;
        the rate starts at 0 going to order 3 and is dropped going to 2. At the
        order it already has it is a retune to bn. Order 3's bandwidth is bn
        too, and `zeta` does not apply to it.

        Order 3 is unstable when the detector's gain is under about a quarter
        of its nominal one, and nothing refuses that. At `m` of 4 and 8 noise
        alone lowers it so far: the arm sum's SNR has to be above 4.5 dB at 4
        and 10.6 dB at 8, which at the CCSDS 415.1 point is an Es/N0 of 5.8 and
        11.9 dB. At `m` of 2 with a known SNR it is stable at that point's 4
        dB, with 10 dB to spare. `carrier_nda_fade.c need` prints the three.

        The rate starts at 0, and on a steep ramp the loop does not find it by
        itself: give it with dp_carrier_nda_set_norm_rate(), which has the
        figures.

        Parameters
        ----------
        order : int
            2 or 3.
        bn : float
            Loop noise bandwidth, as dp_carrier_nda_set_bn().

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``CarrierNda: the order must be 2 or 3 and bn one its filter takes
            (order 3 has a largest bn, 0.12); nothing changed``, with the
            return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> n = np.arange(20000)
        >>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp
        >>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
        >>> _ = c.steps(x[:4000].astype(np.complex64))
        >>> c.set_order(3, 0.005)
        >>> _ = c.steps(x[4000:].astype(np.complex64))
        >>> c.order, round(c.norm_rate, 9)     # it has found the ramp
        (3, 2e-07)
        >>> abs(c.last_error) < 1e-4           # and follows it with no error
        True

        """

    def set_rate_average(self, t_avg: float) -> None:
        """Average the rate a coast runs on, over t_avg updates.

        dp_state_filter_set_rate_average() on the loop's filter; 0, which is
        where set_order() starts it, averages nothing. A long average has less
        noise and is later on a rate that changes.
        dp_state_filter_coast_noise() and dp_state_filter_coast_lag() on `sf`
        give both, in cycles an update.

        Parameters
        ----------
        t_avg : float
            Updates; finite and >= 0.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``CarrierNda: the rate average needs order 3 and a finite t_avg >=
            0; nothing changed``, with the return code appended (gh-869).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> rng = np.random.default_rng(3)
        >>> n = np.arange(20000)
        >>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp
        >>> x += 0.5 * (rng.normal(size=n.size) + 1j * rng.normal(size=n.size))
        >>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
        >>> c.set_order(3, 0.005)
        >>> c.set_rate_average(4000.0)
        >>> _ = c.steps(x.astype(np.complex64))
        >>> now = c.norm_rate                  # the rate in use, noise and all
        >>> c.set_coast(True)                  # a coast runs on the average
        >>> abs(c.norm_rate - 2e-7) < abs(now - 2e-7) / 2
        True

        """

    def reset(self) -> None:
        """Re-seed the loop to the create-time frequency/phase; preserve
        config.

        Restores the object to its post-create state: the carrier NCO is reset
        to the seed frequency it was constructed with (init_norm_freq) with
        zero phase, the moving-average arm, the loop-filter integrator and the
        lock EMA are cleared, and the lock detector is dropped. The configured
        (bn, zeta), the arm geometry (sps, n) and the constellation order m are
        preserved, so the same object can re-acquire a fresh capture.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import CarrierNda
        >>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,
        ...                sps=8, n=4, m=4)
        >>> rng = np.random.default_rng(0)
        >>> k = np.arange(40000)
        >>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (
        ...      rng.standard_normal(k.size)
        ...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)
        >>> _ = c.steps(x)
        >>> round(c.norm_freq, 4), round(c.lock, 2)   # acquired the carrier
        (0.001, 0.99)
        >>> c.reset()
        >>> round(c.norm_freq, 4), round(c.lock, 2)   # back to seed, unlocked
        (0.0, 0.0)

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the CarrierNda has already been destroyed.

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

        Raises ``RuntimeError`` if the CarrierNda has already been destroyed.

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
        ``RuntimeError`` if the CarrierNda has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def norm_freq(self) -> float:
        """Tracked carrier frequency: the NCO centre plus the loop's integrated
        correction (integrator only, smoothed), spread over the update
        period.
        """
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def lock(self) -> float:
        """Lock-signal EMA: Re((z/|z|)^M) smoothed per sample by
        DP_CARRIER_NDA_LOCK_ALPHA.
        """

    @property
    def locked(self) -> bool:
        """Current lock decision: True after the verify count of consecutive
        above-threshold samples, False again after the drop count of
        consecutive below-threshold ones (see configure_lock).
        """

    @property
    def last_error(self) -> float:
        """Last phase error from the M-th-power discriminator, raw."""

    @property
    def bn(self) -> float:
        """Loop noise bandwidth currently in use.

        Raises
        ------
        ValueError
            On assignment, if ``dp_carrier_nda_set_bn`` refuses the value by
            returning non-zero. The exception message is ``CarrierNda: bn is
            outside the loop filter's domain (need bn >= 0, finite, whose loop
            gains come out finite, and at order 3 at most 0.12)``, with the
            return code appended.
        """
    @bn.setter
    def bn(self, value: float) -> None: ...
    @property
    def order(self) -> int:
        """The loop's order."""

    @property
    def norm_rate(self) -> float:
        """The rate the loop has found, cycles per sample per sample.

        Raises
        ------
        ValueError
            On assignment, if ``dp_carrier_nda_set_norm_rate`` refuses the
            value by returning non-zero. The exception message is ``CarrierNda:
            norm_rate needs order 3 (set_order); the second-order loop has no
            rate``, with the return code appended.
        """
    @norm_rate.setter
    def norm_rate(self, value: float) -> None: ...
    @property
    def block_thresh(self) -> float:
        """The block lock's threshold on R (0 when the EMA decides)."""

    @property
    def lock_interval(self) -> float:
        """Samples between two decisions of the block lock."""

    @property
    def settle_time(self) -> float:
        """Samples until the loop has settled from a phase step."""

    @property
    def m(self) -> int:
        """Constellation order the discriminator strips."""

    @property
    def n(self) -> int:
        """Arm-window divisor: the moving average spans sps / n samples."""

    @property
    def sps(self) -> int:
        """Samples per symbol the arm window is sized from."""

    @property
    def _capsule(self) -> Any:
        """This object's lock detector, lent to LockCombine.watch(). The watch
        keeps it alive.
        """

    def destroy(self) -> None:
        """Close the object; the memory goes with its last user.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this, or use the object as a context manager,
        to end its use at a definite point.

        A consumer this object's ``_capsule`` was handed to may still hold its
        pointer, and keeps this object alive while it does: the memory is freed
        when the last of them, and this object, are gone, not here (gh-2346).
        Idempotent: calling it again does nothing. Every other method raises
        ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "CarrierNda":
        """Enter a context manager, returning this object.

        Lets a CarrierNda be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        CarrierNda
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the CarrierNda.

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
class MpskReceiver:
    """Create an M-PSK receiver.

    Parameters
    ----------
    m : int, default 4
        Constellation order M, 2/4/8 (default 4 = QPSK).
    sps : float, default 8.0
        Samples per symbol. Any double >= `m_out` -- 17.33389 is as valid as 8,
        because the front end plans its own cascade and the terminal stage's
        accumulator is a double. That is the real-world case whenever the ADC
        clock is free-running against the symbol clock.
    m_out : int, default 0
        **0 (the default) derives it** -- see docs/design/mpsk.md §8.1; pass a
        value only to pin one. The rule is the largest even count in 2..8 the
        rate allows, so a caller cannot pair an `sps` and an `m_out` that will
        not work together. Terminal outputs per symbol: even, 2..8. The Gardner
        detector takes every m_out-th output as the on-time strobe and the one
        m_out/2 back as the transition gate, so the oversampled
        matched-filtered stream falls out for free. **The default is 8 because
        that is where the I&D matched filter reaches the coherent bound.** The
        rectangle is one symbol wide, so its matched filter is an m_out-tap sum
        spanning it, and a smaller m_out samples that same integral more
        coarsely. Measured on QPSK at the default sps=8 against the coherent
        bound EVM_dB = -(Es/N0)_dB: at 18 dB Es/N0, m_out=8 is on the bound to
        0.05 dB where m_out=4 is 0.8 dB off it. **Never pair 2 with
        pulse="iandd"**: the matched filter degenerates to a two-tap sum, the
        eye barely opens (measured lock statistic -0.34 at 2 against +0.95 at 4
        on the same NRZ stream) and acquisition itself fails about half the
        time (4/8 seeds locked at 14 dB Es/N0, against 8/8 at both 4 and 8).
        Replaces the old `n` (NDA arm dumps per symbol): the cascade's own
        outputs now feed the carrier discriminator, so there is no separate arm
        to size.
    pulse : Literal["iandd", "rrc"], default "iandd"
        The matched-filter shape.
        One of ``"iandd"``, ``"rrc"``.
    rrc_beta : float, default 0.35
        RRC roll-off in `[0, 1]` (default 0.35; RRC only).
    rrc_span : int, default 8
        RRC one-sided span in symbols (default 8; RRC only).
    bn_carrier : float, default 0.01
        Carrier loop noise bandwidth, normalised to the SYMBOL rate. **0 turns
        the loop off**, for a caller that removes the carrier ahead of this
        receiver: the LO stays where `init_norm_freq` or a `norm_freq` write
        put it, and timing, the AGC and the lock indicator run as before. The
        input then has to arrive with a point on the positive real axis and the
        others at multiples of `2*pi/m`, as `CarrierNda` leaves it. QPSK with
        its points at 45 degrees reads `lock` near -1 and `locked` 0: multiply
        it by `exp(-1j*pi/4)` first.
    zeta : float, default 0.0
        Damping factor for both loops. **0 (the default) derives it** as
        `1/sqrt(2)`, critically damped -- a constant, not a computation, and a
        parameter only because it was once thought to be one
        (docs/design/mpsk.md §8.1).
    bn_timing : float, default 0.01
        Symbol-timing loop noise bandwidth, normalised to the symbol rate
        (default 0.01).
    lock_thresh : float, default 0.0
        Declare threshold for the carrier lock indicator, on the carrier lock
        EMA. **0 (the default) derives it** as `sigma_H0 * eta(Pfa)` = 0.4999
        at `Pfa = 5e-6`; the limited statistic reads ~1.0 at lock for every M,
        so no per-M correction is carried (docs/design/mpsk.md §8.1).
    init_norm_freq : float, default 0.0
        Seed carrier frequency, cycles/sample at the input rate (default 0.0).
        This is the centre the LO is tuned to; the loop tracks the residual
        around it.
    differential : int, default 0
        bits(): differential (rotation-invariant) demap (default 0 = coherent).
    num_phases : int, default 0
        Matched-filter bank arms, a power of two; sets the fractional-timing
        resolution to 1/num_phases of an output period. **0 (the default)
        derives it** as 64, the measured saturation point -- against the 1024
        that shipped, a 16x bank for no measurable gain (docs/design/mpsk.md
        §8.1). Matched-filter bank arms; a power of two. Sets the
        fractional-timing resolution to 1/num_phases of an output period. The
        bank is sized by the POST-decimation rate, so this costs the same at
        sps=8 and sps=256.
    agc : int, default 1
        Level the front-end cascade so the timing detector's construct-time
        slope means what it says. The TED normalises by its OWN slope and
        nothing else, and that slope is computed for a UNIT-amplitude symbol
        stream -- amplitude enters the raw error as A^2 (Gardner) or A^1
        (DTTL), so a 4x level error is a 16x loop-gain error. With this on, an
        AGC sits inside the cascade just before the matched filter and drives
        the average power to the level a unit-amplitude symbol stream would
        have there, derived from the matched filter's own pulse energy rather
        than configured. On by default because the alternative is a receiver
        whose loop gain depends on how loud the input happened to be. Set 0 to
        reproduce the un-levelled behaviour exactly, which is the handle for
        attributing any measurement that moves. This is the receiver's ONLY AGC
        -- the carrier discriminator normalises by its own |z|^M and needs
        none. Read the applied gain back with `agc_gain_db`.
    bn_agc_ratio : float, default 0.0
        **0 (the default) derives it** -- see docs/design/mpsk.md §8.1; pass a
        value only to pin one. The one AGC's noise bandwidth as a fraction of
        the SLOWEST loop it feeds -- min(bn_carrier, bn_timing), not the
        carrier's alone, since the AGC feeds the timing loop directly. A loop
        that is off (a bandwidth of 0) is left out. Must be in (0, 1) and
        construction refuses otherwise, because an AGC at or above the
        bandwidth of a loop it feeds corrects the excursions that loop is
        itself producing and the two integrate against each other; the signal
        LEVEL is a slow property of the channel, not a disturbance to reject at
        loop speed. Exposed rather than fixed because the right separation
        depends on how fast the channel's level moves against how fast its
        phase and timing do, which is a property of the link. The cold start is
        not the loop's job either way -- the AGC seeds its gain from a direct
        measurement -- so slow is cheap here.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``MpskReceiver: invalid
        parameter (need m in {2,4,8}, sps >= m_out -- sps > 2*m_out on the
        real-input MpskReceiverR, whose cascade runs behind a 2:1 halfband,
        m_out even in [2, 8], 0 <= rrc_beta <= 1, rrc_span >= 1, num_phases a
        power of two >= 2, bn >= 0 and zeta > 0 both finite, whose loop gains
        come out finite, 0 < bn_agc_ratio < 1)``.

    Notes
    -----
    **Zero means derive**, for `m_out`, `zeta`, `lock_thresh`, `num_phases` and
    `bn_agc_ratio` (gh-644). Every one of those validators previously REJECTED
    zero, so no working call site can be relying on it, which is what makes the
    derivation additive rather than a break. The derivation runs BEFORE the
    validation, so a derived answer faces the same guards a supplied one does.
    Each is reported back by a getter — without that, `0` would be an
    instruction whose result nobody can see. See docs/design/mpsk.md §8.1.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import MpskReceiver
    >>> obj = MpskReceiver()

    """

    def __init__(
        self,
        m: int = 4,
        sps: float = 8.0,
        m_out: int = 0,
        pulse: Literal["iandd", "rrc"] = "iandd",
        rrc_beta: float = 0.35,
        rrc_span: int = 8,
        bn_carrier: float = 0.01,
        zeta: float = 0.0,
        bn_timing: float = 0.01,
        lock_thresh: float = 0.0,
        init_norm_freq: float = 0.0,
        differential: int = 0,
        num_phases: int = 0,
        agc: int = 1,
        bn_agc_ratio: float = 0.0,
    ) -> None: ...
    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across the receiver.
        Registers the receiver's own "<prefix>.lock" probe (the carrier lock
        EMA), the carrier loop's "<prefix>.car.e" / ".freq" / ".nco" /
        ".locked", the decided symbol's "<prefix>.sym.i" / ".sym.q", and the
        symbol-timing loop's "<prefix>.sync.e" / ".ctrl" / ".rate" / ".lock" /
        ".locked" / ".mu" / ".prop" / ".integ" -- fifteen probes emitted once
        per recovered symbol -- then the front end's AGC under "<prefix>.agc"
        ("<prefix>.agc.gain_db" and "<prefix>.agc.level_db"; see
        dp_agc_set_telemetry()). Seventeen probes total, all thinned by decim.
        Passing NULL detaches everything.

        Instrumenting it matters because it is FIRST in the chain, and a level
        error is the one kind no downstream loop can correct for itself: a TED
        normalises by its own construct-time slope, so it reads a level error
        as a loop-gain error (A^2 Gardner, A DTTL) with no other reference to
        catch it. This receiver also makes the AGC the slowest of its three
        loops by construction -- dp_mpsk_rx_agc_bn() derives its bandwidth as a
        fraction of the slowest loop it feeds, and bn_agc_ratio is validated to
        (0, 1) -- but that is a choice of THIS composition, and slowest does
        not by itself mean longest: settling is set by the bandwidth AND by how
        far the level starts from the reference, which is unknown at
        construction. Which is exactly why it has to be measured rather than
        inferred; the zero-referenced "<prefix>.agc.level_db" is what makes
        that possible.

        With agc = 0 at construction there is no AGC to attach and the two
        probes are simply absent; this still returns DP_OK. With bn_carrier 0
        the carrier loop is off and has no frequency to report, so ".car.freq"
        and ".car.nco" are absent; ".car.e" and ".car.locked" still measure the
        symbols' phase.

        The other records' `n` is the input sample whose push brought the
        symbol out, whatever blocks the input came in, on either face: they are
        on the enable "<prefix>.symbol", numbered from the attach, and from a
        reset or a restored state on. It is when the symbol was observed:
        behind a decimation by D that is up to D - 1 inputs after the timing
        NCO strobed, and the front end's group delay after the symbol's center.

        The two ".locked" flags are recorded when they change, not at every
        symbol (dp_tlm_probe_state()).

        Setup path, never hot; the context is borrowed and must outlive the
        attachment (SPSC rules in dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "rx".
        decim : int, default 1
            Emit every decim-th symbol (every decim-th gain update for the two
            AGC probes); >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Warnings
        --------
        The two AGC probes are NOT at the symbol rate the other fifteen are.
        That AGC sits pre-terminal in the cascade (RateConverter's tap, ahead
        of the stage the timing loop steers) and emits once per gain-update
        event, i.e. every DP_AGC_DECIM_DEFAULT samples of that fixed-rate
        stream -- so it reports on a grid that depends on the planned cascade,
        not on recovered symbols, and a run yields a different number of AGC
        records than carrier records. Compare the two by TIME, never by record
        index. Their time is the block's index (dp_tlm_set_now()), not the gain
        update's own sample: that stream has no enable yet. The cadence is
        deliberate: the AGC's bandwidth is quoted in the pre-terminal stream's
        units precisely so it is not coupled to the loop that is stretching the
        symbol grid (see dp_RateConverter_enable_agc()).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 14)   # 17 probes x ~512 syms + headroom
        >>> rx = MpskReceiver(m=4, sps=4, m_out=2)
        >>> rx.set_telemetry(tlm, "rx")
        >>> len(tlm.probe_names)
        17
        >>> rng = np.random.default_rng(7)
        >>> syms = (1 - 2 * rng.integers(0, 2, 512)).astype(np.complex64)
        >>> x = np.repeat(syms, 4)
        >>> _ = rx.steps(x)
        >>> recs = tlm.read()
        >>> tlm.dropped        # size the ring, or the counts below diverge
        0
        >>> n_sync = len(recs[recs["probe"] == tlm.probe_id("rx.sync.e")])
        >>> n_car = len(recs[recs["probe"] == tlm.probe_id("rx.car.e")])
        >>> n_sync > 0 and n_sync == n_car
        True
        >>> n_agc = len(recs[recs["probe"] == tlm.probe_id("rx.agc.gain_db")])
        >>> n_agc > 0 and n_agc != n_sync   # cascade grid, not symbol grid
        True

        """

    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Demodulate a cf32 block and return the recovered M-PSK symbols (one
        cf32 per recovered symbol period, ~ len(x)/sps outputs). Per sample the
        receiver pushes x through the matched DDC -- LO mix, decimating
        cascade, and a terminal polyphase stage whose bank IS the matched
        filter and whose selected arm IS the fractional symbol-timing delay --
        then folds every output that stage produced into two loops: a Gardner
        symbol-timing loop steering the cascade's rate_ctrl port, and a carrier
        loop steering the LO's freq_ctrl port. The carrier discriminator runs
        on the on-time strobe only -- a non-strobe output straddles two
        symbols, so its M-th power is intersymbol interference rather than
        carrier phase -- and it is the non-data-aided M-th-power error
        throughout, needing no data and no symbol timing: there is one
        discriminator, running from the first symbol to the last. The loop
        locks to one of m phases (M-fold ambiguity); resolve it with
        bits(differential) or a sync word. Read norm_freq for the tracked
        carrier and lock for the carrier lock metric.

        Runs the per-sample loop (mix + cascade + matched filter, then the
        carrier and timing loops) over x and writes one cf32 symbol per
        recovered symbol period — roughly `x_len / sps` outputs. Read norm_freq
        for the tracked carrier and lock for the carrier lock metric.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.complex64] | None
            Output symbols; caller provides max_out capacity.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(0)
        >>> idx = rng.integers(0, 4, 3000)                  # QPSK symbols
        >>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
        >>> tx = tx.astype(np.complex64)                    # 8 samples/symbol
        >>> rx = MpskReceiver(m=4, sps=8, m_out=4, bn_carrier=0.02)
        >>> sym = rx.steps(tx)                              # blind NDA acquire
        >>> sym.size                                        # ~ x_len / sps
        2998
        >>> rx.lock > 0.8                                   # carrier locked
        True

        """

    def steps_max_out(self) -> int:
        """Output-capacity hint for the generated binding's steps().

        Always returns 0, which the binding reads as "the input length is a
        safe bound": `sps >= m_out >= 2`, so a block never yields more symbols
        than it has samples.

        Returns
        -------
        int
            0.
        """

    def bits(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Demodulate a cf32 block and return hard Gray-coded bits (log2(m)
        bytes of 0/1 per recovered symbol, LSB-first). Coherent by default; if
        the receiver was created with differential=1, each symbol's bits come
        from the phase DIFFERENCE between consecutive symbols
        (rotation-invariant — resolves the m-fold carrier ambiguity at ~2x the
        symbol-error rate). Same per-sample carrier/timing recovery as steps().

        Like dp_mpsk_receiver_steps(), but each recovered symbol is sliced to
        its nearest M-PSK point and unpacked to log2(M) hard bits (LSB-first).
        With the differential option set at create time, the Gray label is
        taken from the phase *difference* between consecutive symbols
        (rotation-invariant — it resolves the M-fold carrier ambiguity), else
        from the absolute (coherent) decision.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.uint8] | None
            Output bytes (0/1); caller provides max_out capacity.

        Returns
        -------
        NDArray[np.uint8]
            Number of bits written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(3)
        >>> idx = rng.integers(0, 2, 3000)                  # BPSK payload bits
        >>> tx = np.repeat(np.exp(1j * np.pi * idx), 8).astype(np.complex64)
        >>> rx = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
        >>> b = rx.bits(tx)                                 # 1 hard bit/symbol
        >>> b.size
        2998
        >>> # settled tail matches the payload, up to the BPSK
        >>> # inversion ambiguity and the pipeline's one-symbol lead
        >>> tail = np.mean(b[1001:2001] != idx[1000:2000])
        >>> round(float(min(tail, 1 - tail)), 3)
        0.0

        """

    def bits_max_out(self, x_len: int, /) -> int:
        """Output capacity bits() needs for an x_len-sample block.

        A block yields at most one symbol per input sample, of log2(M) bits
        each, so `x_len * log2(M)` bits always fit. The bound used to be the
        input length alone, which 8PSK at an `sps` below 3 outruns; the bits
        past it were dropped silently (doppler#2643).

        Parameters
        ----------
        x_len : int
            Input samples in the block.

        Returns
        -------
        int
            `x_len * log2(M)`.
        """

    def reset(self) -> None:
        """Re-seed the carrier and symbol-timing loops to their create-time
        state; preserve configuration.

        Clears the cascade's filter memory, the carrier and timing NCOs, the
        loop-filter integrators and the lock detectors, and returns the carrier
        estimate to init_norm_freq. The configuration (order, rate, pulse,
        bandwidths) is untouched, so the same input fed twice around a reset
        reproduces the same output bit-for-bit.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(0)
        >>> idx = rng.integers(0, 4, 300)
        >>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
        >>> tx = tx.astype(np.complex64)
        >>> rx = MpskReceiver(m=4, sps=8, m_out=4)
        >>> first = rx.steps(tx)
        >>> rx.reset()                                # back to the cold state
        >>> np.array_equal(first, rx.steps(tx))       # same input, same output
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the MpskReceiver has already been destroyed.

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

        Raises ``RuntimeError`` if the MpskReceiver has already been destroyed.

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
        ``RuntimeError`` if the MpskReceiver has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def agc_gain_db(self) -> float:
        """Gain the front-end AGC is applying, in dB; 0.0 when `agc=0`. The
        diagnostic for a level problem: a receiver that will not lock with a
        healthy `lock` statistic, or one whose timing loop behaves differently
        at two input levels, is asking about this number. It settles at
        -10*log10(P_in / P_ref), where P_ref is the power a unit-amplitude
        symbol stream has where the AGC sits, so a reading far from 0 dB says
        the input is far from the level the cascade was built for -- which is
        fine, and is what the AGC is for, but is worth knowing. Distinct from
        the cascade's filter response, which stays unity; the two multiply.
        """

    @property
    def norm_freq(self) -> float:
        """Carrier frequency the receiver is tracking, cycles/sample at the
        input rate: the create-time centre plus the loop's own estimate.
        """
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def lock(self) -> float:
        """The raw carrier lock statistic: the EMA of the M-th-power NDA lock
        signal, near 1 when locked and near 0 on noise. It chatters at the
        threshold; `locked` is the de-chattered decision made on it.
        """

    @property
    def zeta(self) -> float:
        """Loop damping actually in use. Reads back the DERIVED `1/sqrt(2)`
        when the constructor was given 0, or whatever was pinned instead.
        Everything derived is reported (docs/design/mpsk.md §8.1), on the same
        argument as `RateConverter.stages`: without the readback, passing 0 is
        an instruction whose result nobody can see.
        """

    @property
    def num_phases(self) -> int:
        """Matched-filter bank arms actually in use. Reads back the DERIVED 64
        -- the measured saturation point, against the 1024 that shipped -- when
        the constructor was given 0. See `zeta` for why every derived value is
        reported.
        """

    @property
    def lock_thresh(self) -> float:
        """Carrier lock-indicator declare threshold actually in use. Reads back
        the DERIVED `sigma_H0 * eta(Pfa)` = 0.4999 at `Pfa = 5e-6` when the
        constructor was given 0. See `zeta` for why every derived value is
        reported.
        """

    @property
    def lock_drop_thresh(self) -> float:
        """Carrier DROP threshold actually in use -- 0.8x `lock_thresh`, the
        level hysteresis the declare/drop pair is stated with. Exposed for the
        same reason as the declare side: anything reading `lock` against its
        decision needs BOTH edges, and computing `0.8 *` at the call site is a
        second copy of a rule this object owns. Both carrier detectors are
        initialised from this pair, so one number describes them both.
        """

    @property
    def sync_lock_thresh(self) -> float:
        """Timing DECLARE threshold on the `sync.lock` statistic. Not the
        carrier's number and not derived the same way: symsync sizes its block
        length and threshold together from (rolloff, esno_min, pfa, pd), so
        this reads back that geometry's answer. A caller plotting `sync.lock`
        needs this rather than `lock_thresh`, which belongs to a different
        statistic on a different clock.
        """

    @property
    def sync_lock_drop_thresh(self) -> float:
        """Timing DROP threshold on `sync.lock`. Equal to `sync_lock_thresh`
        when the timing loop carries no level hysteresis (up = down =
        threshold, the symsync default), so the two reading the same is
        information, not a bug -- the timing decision's hysteresis is in its
        verify COUNTS rather than its levels.
        """

    @property
    def bn_agc_ratio(self) -> float:
        """AGC bandwidth as a fraction of the slowest loop it feeds, actually
        in use. Reads back the DERIVED 0.05 when the constructor was given 0.
        See `zeta` for why every derived value is reported.
        """

    @property
    def locked(self) -> int:
        """Binary carrier-lock flag from the hysteretic (verify-counted)
        detector on `lock` -- de-chattered, unlike the raw metric. It declares
        after 8 consecutive symbols above `lock_thresh` and withdraws after 32
        below `lock_drop_thresh`, so it answers 'is this receiver locked'
        rather than 'was the statistic above the line on this symbol'. **It is
        an INDICATOR and nothing else**: it steers no loop, gates no output,
        and the M-th-power NDA discriminator runs from the first strobe whether
        or not this has declared. So a caller uses it to size a measurement
        window, and a wrong reading costs them that window and costs the
        demodulator nothing. `lock_time` dates its first declaration.
        """

    @property
    def sync_locked(self) -> int:
        """Binary timing (sync) lock flag from the hysteretic (verify-counted)
        detector on `sync.lock`: the decision `sync_lock_thresh` and
        `sync_lock_drop_thresh` describe, beside `locked`, the carrier's. An
        INDICATOR only, like `locked`: it steers no loop and gates no output. 0
        after create and reset.
        """

    @property
    def lock_time(self) -> int:
        """Symbols from reset to the FIRST carrier-lock declaration, or -1 if
        the receiver has not locked yet -- the acquisition time as a number,
        rather than something a caller has to infer by polling `locked` in a
        loop. Dated by the same hysteretic detector `locked` reports, so the
        two cannot disagree. In SYMBOLS, not seconds: `bn_carrier` and
        `bn_timing` are both normalised to the symbol rate, so a settling
        budget quoted in symbols is comparable across every input rate, and a
        caller holding Rs divides once. Only the FIRST declaration is dated --
        a drop and re-acquire does not restamp it, because the question this
        answers is 'how long did this receiver take to lock', not 'when did it
        last hold'. `reset()` clears it to -1.
        """

    @property
    def settle_time(self) -> float:
        """Symbols emitted before both loops have settled: where a steady-state
        measurement of the output may start.
        """

    @property
    def timing_rate(self) -> float:
        """Smoothed tracked samples per symbol — departs from the nominal `sps`
        by exactly the sample-clock offset the timing loop is tracking.
        """

    @property
    def m(self) -> int:
        """Constellation order M (2, 4 or 8), as constructed."""

    @property
    def sps(self) -> float:
        """Nominal samples per symbol at the receiver's input, as constructed;
        `timing_rate` is the tracked value.
        """

    @property
    def m_out(self) -> int:
        """Terminal outputs per symbol (the old `n`, now the cascade's)."""

    @property
    def clipped(self) -> int:
        """Has the cascade's CIC stage clipped its input since the last reset?
        A CIC bounds its input to its full scale (|Re|, |Im| under 4.0 as
        built) and clips silently at and past that -- the output stays finite
        and plausible, merely distorted, at a cost of ~25 dB of EVM that no
        lock metric reveals. Always 0 for a plan with no CIC stage.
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

    def __enter__(self) -> "MpskReceiver":
        """Enter a context manager, returning this object.

        Lets a MpskReceiver be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        MpskReceiver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the MpskReceiver.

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
class BpskReceiver:
    """A BPSK receiver stated in the units a caller actually holds: Hz.

    Same core, same loops, same methods — this differs from
    dp_mpsk_receiver_create() only in what it ASKS FOR, and that is the point.
    A caller with a capture holds a sample rate, a symbol rate and a carrier
    frequency, all in Hz. They do not hold `sps`: that is `fs / Rs`, a ratio
    this library computes for its own use in selecting a cascade and in costing
    it. Requiring it makes the caller derive an internal quantity, and then it
    spreads — because `sps` is in the constructor, `init_norm_freq` has to be
    cycles per SAMPLE, so stating a carrier offset needs `sps` and `fs` both,
    while the loop bandwidth on the next line is normalised to the SYMBOL rate.
    One constructor, two normalisations, and the conversion between them is the
    caller's problem.

    So the conversion happens here, once: `sps = sample_rate_hz /
    symbol_rate_hz` and the LO centre is `carrier_freq_hz / sample_rate_hz`.
    Nothing on this signature is normalised to anything.

    **`m` is absent because the type says it.** That is the cheapest parameter
    to remove and the easiest to miss: a fact carried by the class name is not
    a parameter on that class.

    Every argument this does not take is a derive-request in the delegate below
    — `m_out`, `zeta`, `lock_thresh`, `num_phases`, `bn_agc_ratio` all ask
    create() for the derived answer, and the NDA tap is the one measured to
    work at every battery point. They are absent because nobody has a use for
    them here, not because they are unavailable: `MpskReceiver` still takes
    every one.

    Parameters
    ----------
    sample_rate_hz : float
        ADC sample rate, Hz. One of the two facts a caller reading a capture
        actually holds -- `sps` is `sample_rate_hz / symbol_rate_hz`, a ratio
        this library computes for its own use in selecting a cascade, and
        asking for it would make the caller derive an internal quantity.
    symbol_rate_hz : float
        Symbol rate, Hz. Must leave `sample_rate_hz / symbol_rate_hz` at or
        above the derived `m_out`; a rate that cannot be strobed is refused at
        construction rather than approximated.
    carrier_freq_hz : float, default 0.0
        Carrier centre, Hz. 0 is complex baseband. Stated in Hz like everything
        else here: `MpskReceiver`'s `init_norm_freq` is cycles per SAMPLE,
        which is a unit a caller can only produce by holding `sps` and `fs`
        together, and that coupling is what this face removes.
    pulse : Literal["iandd", "rrc"], default "iandd"
        Matched-filter shape. Same default as `MpskReceiver` deliberately: one
        default across both faces beats a face-specific guess at a link
        property.
        One of ``"iandd"``, ``"rrc"``.
    rrc_beta : float, default 0.35
        RRC roll-off in `[0, 1]`. RRC only.
    rrc_span : int, default 8
        RRC one-sided span in symbols. RRC only.
    bn_carrier : float, default 0.01
        Carrier loop noise bandwidth, normalised to the SYMBOL rate. A design
        axis, and the one the acquisition bound `bn_carrier / m` is stated
        against. 0 turns the loop off.
    bn_timing : float, default 0.01
        Symbol-timing loop noise bandwidth, normalised to the symbol rate. A
        design axis.
    differential : int, default 0
        bits(): differential (rotation-invariant) demap. Left optional and
        coherent by default, matching `MpskReceiver` -- it changes what the
        output bits MEAN and is not derivable from the signal, so it is a link
        property a caller states rather than one this object guesses.
    agc : int, default 1
        Front-end AGC. On by default: it levels the cascade so the timing
        detector's construct-time slope means what it says.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``BpskReceiver:
        sample_rate_hz and symbol_rate_hz must both be > 0, |carrier_freq_hz|
        must be under sample_rate_hz/2, and sample_rate_hz/symbol_rate_hz must
        leave at least the derived m_out samples per symbol``.

    Examples
    --------
    >>> from doppler.track import BpskReceiver
    >>> rx = BpskReceiver(sample_rate_hz=8e6, symbol_rate_hz=1e6)
    >>> rx.m                 # the type says it
    2
    >>> rx.sps               # derived from the two rates, not asked for
    8.0

    """

    def __init__(
        self,
        sample_rate_hz: float,
        symbol_rate_hz: float,
        carrier_freq_hz: float = 0.0,
        pulse: Literal["iandd", "rrc"] = "iandd",
        rrc_beta: float = 0.35,
        rrc_span: int = 8,
        bn_carrier: float = 0.01,
        bn_timing: float = 0.01,
        differential: int = 0,
        agc: int = 1,
    ) -> None: ...
    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across the receiver.
        Registers the receiver's own "<prefix>.lock" probe (the carrier lock
        EMA), the carrier loop's "<prefix>.car.e" / ".freq" / ".nco" /
        ".locked", the decided symbol's "<prefix>.sym.i" / ".sym.q", and the
        symbol-timing loop's "<prefix>.sync.e" / ".ctrl" / ".rate" / ".lock" /
        ".locked" / ".mu" / ".prop" / ".integ" -- fifteen probes emitted once
        per recovered symbol -- then the front end's AGC under "<prefix>.agc"
        ("<prefix>.agc.gain_db" and "<prefix>.agc.level_db"; see
        dp_agc_set_telemetry()). Seventeen probes total, all thinned by decim.
        Passing NULL detaches everything.

        Instrumenting it matters because it is FIRST in the chain, and a level
        error is the one kind no downstream loop can correct for itself: a TED
        normalises by its own construct-time slope, so it reads a level error
        as a loop-gain error (A^2 Gardner, A DTTL) with no other reference to
        catch it. This receiver also makes the AGC the slowest of its three
        loops by construction -- dp_mpsk_rx_agc_bn() derives its bandwidth as a
        fraction of the slowest loop it feeds, and bn_agc_ratio is validated to
        (0, 1) -- but that is a choice of THIS composition, and slowest does
        not by itself mean longest: settling is set by the bandwidth AND by how
        far the level starts from the reference, which is unknown at
        construction. Which is exactly why it has to be measured rather than
        inferred; the zero-referenced "<prefix>.agc.level_db" is what makes
        that possible.

        With agc = 0 at construction there is no AGC to attach and the two
        probes are simply absent; this still returns DP_OK. With bn_carrier 0
        the carrier loop is off and has no frequency to report, so ".car.freq"
        and ".car.nco" are absent; ".car.e" and ".car.locked" still measure the
        symbols' phase.

        The other records' `n` is the input sample whose push brought the
        symbol out, whatever blocks the input came in, on either face: they are
        on the enable "<prefix>.symbol", numbered from the attach, and from a
        reset or a restored state on. It is when the symbol was observed:
        behind a decimation by D that is up to D - 1 inputs after the timing
        NCO strobed, and the front end's group delay after the symbol's center.

        The two ".locked" flags are recorded when they change, not at every
        symbol (dp_tlm_probe_state()).

        Setup path, never hot; the context is borrowed and must outlive the
        attachment (SPSC rules in dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "rx".
        decim : int, default 1
            Emit every decim-th symbol (every decim-th gain update for the two
            AGC probes); >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Warnings
        --------
        The two AGC probes are NOT at the symbol rate the other fifteen are.
        That AGC sits pre-terminal in the cascade (RateConverter's tap, ahead
        of the stage the timing loop steers) and emits once per gain-update
        event, i.e. every DP_AGC_DECIM_DEFAULT samples of that fixed-rate
        stream -- so it reports on a grid that depends on the planned cascade,
        not on recovered symbols, and a run yields a different number of AGC
        records than carrier records. Compare the two by TIME, never by record
        index. Their time is the block's index (dp_tlm_set_now()), not the gain
        update's own sample: that stream has no enable yet. The cadence is
        deliberate: the AGC's bandwidth is quoted in the pre-terminal stream's
        units precisely so it is not coupled to the loop that is stretching the
        symbol grid (see dp_RateConverter_enable_agc()).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 14)   # 17 probes x ~512 syms + headroom
        >>> rx = MpskReceiver(m=4, sps=4, m_out=2)
        >>> rx.set_telemetry(tlm, "rx")
        >>> len(tlm.probe_names)
        17
        >>> rng = np.random.default_rng(7)
        >>> syms = (1 - 2 * rng.integers(0, 2, 512)).astype(np.complex64)
        >>> x = np.repeat(syms, 4)
        >>> _ = rx.steps(x)
        >>> recs = tlm.read()
        >>> tlm.dropped        # size the ring, or the counts below diverge
        0
        >>> n_sync = len(recs[recs["probe"] == tlm.probe_id("rx.sync.e")])
        >>> n_car = len(recs[recs["probe"] == tlm.probe_id("rx.car.e")])
        >>> n_sync > 0 and n_sync == n_car
        True
        >>> n_agc = len(recs[recs["probe"] == tlm.probe_id("rx.agc.gain_db")])
        >>> n_agc > 0 and n_agc != n_sync   # cascade grid, not symbol grid
        True

        """

    def steps(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Demodulate a cf32 block and return the recovered M-PSK symbols (one
        cf32 per recovered symbol period, ~ len(x)/sps outputs). Per sample the
        receiver pushes x through the matched DDC -- LO mix, decimating
        cascade, and a terminal polyphase stage whose bank IS the matched
        filter and whose selected arm IS the fractional symbol-timing delay --
        then folds every output that stage produced into two loops: a Gardner
        symbol-timing loop steering the cascade's rate_ctrl port, and a carrier
        loop steering the LO's freq_ctrl port. The carrier discriminator runs
        on the on-time strobe only -- a non-strobe output straddles two
        symbols, so its M-th power is intersymbol interference rather than
        carrier phase -- and it is the non-data-aided M-th-power error
        throughout, needing no data and no symbol timing: there is one
        discriminator, running from the first symbol to the last. The loop
        locks to one of m phases (M-fold ambiguity); resolve it with
        bits(differential) or a sync word. Read norm_freq for the tracked
        carrier and lock for the carrier lock metric.

        Runs the per-sample loop (mix + cascade + matched filter, then the
        carrier and timing loops) over x and writes one cf32 symbol per
        recovered symbol period — roughly `x_len / sps` outputs. Read norm_freq
        for the tracked carrier and lock for the carrier lock metric.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.complex64] | None
            Output symbols; caller provides max_out capacity.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(0)
        >>> idx = rng.integers(0, 4, 3000)                  # QPSK symbols
        >>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
        >>> tx = tx.astype(np.complex64)                    # 8 samples/symbol
        >>> rx = MpskReceiver(m=4, sps=8, m_out=4, bn_carrier=0.02)
        >>> sym = rx.steps(tx)                              # blind NDA acquire
        >>> sym.size                                        # ~ x_len / sps
        2998
        >>> rx.lock > 0.8                                   # carrier locked
        True

        """

    def steps_max_out(self) -> int:
        """Output-capacity hint for the generated binding's steps().

        Always returns 0, which the binding reads as "the input length is a
        safe bound": `sps >= m_out >= 2`, so a block never yields more symbols
        than it has samples.

        Returns
        -------
        int
            0.
        """

    def bits(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Demodulate a cf32 block and return hard Gray-coded bits (log2(m)
        bytes of 0/1 per recovered symbol, LSB-first). Coherent by default; if
        the receiver was created with differential=1, each symbol's bits come
        from the phase DIFFERENCE between consecutive symbols
        (rotation-invariant — resolves the m-fold carrier ambiguity at ~2x the
        symbol-error rate). Same per-sample carrier/timing recovery as steps().

        Like dp_mpsk_receiver_steps(), but each recovered symbol is sliced to
        its nearest M-PSK point and unpacked to log2(M) hard bits (LSB-first).
        With the differential option set at create time, the Gray label is
        taken from the phase *difference* between consecutive symbols
        (rotation-invariant — it resolves the M-fold carrier ambiguity), else
        from the absolute (coherent) decision.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input cf32 samples.
        out : npt.NDArray[np.uint8] | None
            Output bytes (0/1); caller provides max_out capacity.

        Returns
        -------
        NDArray[np.uint8]
            Number of bits written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(3)
        >>> idx = rng.integers(0, 2, 3000)                  # BPSK payload bits
        >>> tx = np.repeat(np.exp(1j * np.pi * idx), 8).astype(np.complex64)
        >>> rx = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
        >>> b = rx.bits(tx)                                 # 1 hard bit/symbol
        >>> b.size
        2998
        >>> # settled tail matches the payload, up to the BPSK
        >>> # inversion ambiguity and the pipeline's one-symbol lead
        >>> tail = np.mean(b[1001:2001] != idx[1000:2000])
        >>> round(float(min(tail, 1 - tail)), 3)
        0.0

        """

    def bits_max_out(self, x_len: int, /) -> int:
        """Output capacity bits() needs for an x_len-sample block.

        A block yields at most one symbol per input sample, of log2(M) bits
        each, so `x_len * log2(M)` bits always fit. The bound used to be the
        input length alone, which 8PSK at an `sps` below 3 outruns; the bits
        past it were dropped silently (doppler#2643).

        Parameters
        ----------
        x_len : int
            Input samples in the block.

        Returns
        -------
        int
            `x_len * log2(M)`.
        """

    def reset(self) -> None:
        """Re-seed the carrier and symbol-timing loops to their create-time
        state; preserve configuration.

        Clears the cascade's filter memory, the carrier and timing NCOs, the
        loop-filter integrators and the lock detectors, and returns the carrier
        estimate to init_norm_freq. The configuration (order, rate, pulse,
        bandwidths) is untouched, so the same input fed twice around a reset
        reproduces the same output bit-for-bit.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(0)
        >>> idx = rng.integers(0, 4, 300)
        >>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
        >>> tx = tx.astype(np.complex64)
        >>> rx = MpskReceiver(m=4, sps=8, m_out=4)
        >>> first = rx.steps(tx)
        >>> rx.reset()                                # back to the cold state
        >>> np.array_equal(first, rx.steps(tx))       # same input, same output
        True

        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the BpskReceiver has already been destroyed.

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

        Raises ``RuntimeError`` if the BpskReceiver has already been destroyed.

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
        ``RuntimeError`` if the BpskReceiver has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def agc_gain_db(self) -> float:
        """Gain the front-end AGC is applying, in dB; 0.0 when `agc=0`. The
        diagnostic for a level problem: a receiver that will not lock with a
        healthy `lock` statistic, or one whose timing loop behaves differently
        at two input levels, is asking about this number. It settles at
        -10*log10(P_in / P_ref), where P_ref is the power a unit-amplitude
        symbol stream has where the AGC sits, so a reading far from 0 dB says
        the input is far from the level the cascade was built for -- which is
        fine, and is what the AGC is for, but is worth knowing. Distinct from
        the cascade's filter response, which stays unity; the two multiply.
        """

    @property
    def norm_freq(self) -> float:
        """Carrier frequency the receiver is tracking, cycles/sample at the
        input rate: the create-time centre plus the loop's own estimate.
        """
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def lock(self) -> float:
        """The raw carrier lock statistic: the EMA of the M-th-power NDA lock
        signal, near 1 when locked and near 0 on noise. It chatters at the
        threshold; `locked` is the de-chattered decision made on it.
        """

    @property
    def zeta(self) -> float:
        """Loop damping actually in use. Reads back the DERIVED `1/sqrt(2)`
        when the constructor was given 0, or whatever was pinned instead.
        Everything derived is reported (docs/design/mpsk.md §8.1), on the same
        argument as `RateConverter.stages`: without the readback, passing 0 is
        an instruction whose result nobody can see.
        """

    @property
    def num_phases(self) -> int:
        """Matched-filter bank arms actually in use. Reads back the DERIVED 64
        -- the measured saturation point, against the 1024 that shipped -- when
        the constructor was given 0. See `zeta` for why every derived value is
        reported.
        """

    @property
    def lock_thresh(self) -> float:
        """Carrier lock-indicator declare threshold actually in use. Reads back
        the DERIVED `sigma_H0 * eta(Pfa)` = 0.4999 at `Pfa = 5e-6` when the
        constructor was given 0. See `zeta` for why every derived value is
        reported.
        """

    @property
    def lock_drop_thresh(self) -> float:
        """Carrier DROP threshold actually in use -- 0.8x `lock_thresh`, the
        level hysteresis the declare/drop pair is stated with. Exposed for the
        same reason as the declare side: anything reading `lock` against its
        decision needs BOTH edges, and computing `0.8 *` at the call site is a
        second copy of a rule this object owns. Both carrier detectors are
        initialised from this pair, so one number describes them both.
        """

    @property
    def sync_lock_thresh(self) -> float:
        """Timing DECLARE threshold on the `sync.lock` statistic. Not the
        carrier's number and not derived the same way: symsync sizes its block
        length and threshold together from (rolloff, esno_min, pfa, pd), so
        this reads back that geometry's answer. A caller plotting `sync.lock`
        needs this rather than `lock_thresh`, which belongs to a different
        statistic on a different clock.
        """

    @property
    def sync_lock_drop_thresh(self) -> float:
        """Timing DROP threshold on `sync.lock`. Equal to `sync_lock_thresh`
        when the timing loop carries no level hysteresis (up = down =
        threshold, the symsync default), so the two reading the same is
        information, not a bug -- the timing decision's hysteresis is in its
        verify COUNTS rather than its levels.
        """

    @property
    def bn_agc_ratio(self) -> float:
        """AGC bandwidth as a fraction of the slowest loop it feeds, actually
        in use. Reads back the DERIVED 0.05 when the constructor was given 0.
        See `zeta` for why every derived value is reported.
        """

    @property
    def locked(self) -> int:
        """Binary carrier-lock flag from the hysteretic (verify-counted)
        detector on `lock` -- de-chattered, unlike the raw metric. It declares
        after 8 consecutive symbols above `lock_thresh` and withdraws after 32
        below `lock_drop_thresh`, so it answers 'is this receiver locked'
        rather than 'was the statistic above the line on this symbol'. **It is
        an INDICATOR and nothing else**: it steers no loop, gates no output,
        and the M-th-power NDA discriminator runs from the first strobe whether
        or not this has declared. So a caller uses it to size a measurement
        window, and a wrong reading costs them that window and costs the
        demodulator nothing. `lock_time` dates its first declaration.
        """

    @property
    def sync_locked(self) -> int:
        """Binary timing (sync) lock flag from the hysteretic (verify-counted)
        detector on `sync.lock`: the decision `sync_lock_thresh` and
        `sync_lock_drop_thresh` describe, beside `locked`, the carrier's. An
        INDICATOR only, like `locked`: it steers no loop and gates no output. 0
        after create and reset.
        """

    @property
    def lock_time(self) -> int:
        """Symbols from reset to the FIRST carrier-lock declaration, or -1 if
        the receiver has not locked yet -- the acquisition time as a number,
        rather than something a caller has to infer by polling `locked` in a
        loop. Dated by the same hysteretic detector `locked` reports, so the
        two cannot disagree. In SYMBOLS, not seconds: `bn_carrier` and
        `bn_timing` are both normalised to the symbol rate, so a settling
        budget quoted in symbols is comparable across every input rate, and a
        caller holding Rs divides once. Only the FIRST declaration is dated --
        a drop and re-acquire does not restamp it, because the question this
        answers is 'how long did this receiver take to lock', not 'when did it
        last hold'. `reset()` clears it to -1.
        """

    @property
    def settle_time(self) -> float:
        """Symbols emitted before both loops have settled: where a steady-state
        measurement of the output may start.
        """

    @property
    def timing_rate(self) -> float:
        """Smoothed tracked samples per symbol — departs from the nominal `sps`
        by exactly the sample-clock offset the timing loop is tracking.
        """

    @property
    def m(self) -> int:
        """Constellation order M (2, 4 or 8), as constructed."""

    @property
    def sps(self) -> float:
        """Nominal samples per symbol at the receiver's input, as constructed;
        `timing_rate` is the tracked value.
        """

    @property
    def m_out(self) -> int:
        """Terminal outputs per symbol (the old `n`, now the cascade's)."""

    @property
    def clipped(self) -> int:
        """Has the cascade's CIC stage clipped its input since the last reset?
        A CIC bounds its input to its full scale (|Re|, |Im| under 4.0 as
        built) and clips silently at and past that -- the output stays finite
        and plausible, merely distorted, at a cost of ~25 dB of EVM that no
        lock metric reveals. Always 0 for a plan with no CIC stage.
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

    def __enter__(self) -> "BpskReceiver":
        """Enter a context manager, returning this object.

        Lets a BpskReceiver be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        BpskReceiver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the BpskReceiver.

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
class MpskReceiverR:
    """Create the M-PSK receiver behind an R2C halfband: a real IF in. The same
    object as MpskReceiver -- same loops, same demapper, same state -- reached
    through a matched DDCR instead of a matched DDC, so `steps()` and `bits()`
    take float32 and everything else is shared verbatim. A real-valued IF is
    the usual output of a single-ended ADC, so this is the face that takes a
    digitiser's samples directly. Three things follow from the halfband and
    nothing else differs: the LO runs at HALF the input rate (handled
    internally -- every frequency on this class stays in cycles/sample at the
    real input rate), `sps` must exceed `2 * m_out` strictly rather than merely
    reaching `m_out`, and `init_norm_freq` is the real IF CENTRE rather than a
    baseband residual.

    The real-input face. **Every parameter means what it means on
    dp_mpsk_receiver_create()** — same names, same order, same types, same
    derivations, the same "zero means derive" rule — because this is the same
    object and not a twin of it. Only the three rate conventions in this file's
    header block differ, and each is named against the parameter it touches
    below.

    A real-valued IF is the usual output of a single-ended ADC, so this is the
    face that takes a digitiser's samples directly. Everything downstream —
    symbols, bits, telemetry, serialization — is one implementation shared with
    the complex face.

    Parameters
    ----------
    m : int, default 4
        As dp_mpsk_receiver_create().
    sps : float, default 32.0
        Samples per symbol. Any double **strictly greater than `2 * m_out`**
        (the cascade behind the R2C halfband runs at twice the overall rate,
        and Ddcr needs that below 0.5) -- 33.33389 is as valid as 32, because
        the front end plans its own cascade and the terminal stage's
        accumulator is a double. That is the real-world case whenever the ADC
        clock is free-running against the symbol clock. The default is 32
        rather than the complex face's 8 purely to clear that bound: `m_out`
        derives to 8 here, so anything at or below 16 cannot construct.
    m_out : int, default 0
        **0 (the default) derives it** -- see docs/design/mpsk.md 8.1; pass a
        value only to pin one. Terminal outputs per symbol: even, 2..8. The
        Gardner detector takes every m_out-th output as the on-time strobe and
        the one m_out/2 back as the transition gate, so the oversampled
        matched-filtered stream falls out for free. **The default is 8 because
        that is where the I&D matched filter reaches the coherent bound.** The
        rectangle is one symbol wide, so its matched filter is an m_out-tap sum
        spanning it, and a smaller m_out samples that same integral more
        coarsely. Measured on the complex face at its default sps=8 against the
        coherent bound EVM_dB = -(Es/N0)_dB: at 18 dB Es/N0, m_out=8 is on the
        bound to 0.05 dB where m_out=4 is 0.8 dB off it. Because `sps` must
        clear `2 * m_out` here, this default is also what puts the `sps`
        default at 32. **Never pair 2 with pulse="iandd"**: the matched filter
        degenerates to a two-tap sum, the eye barely opens (measured lock
        statistic -0.34 at 2 against +0.95 at 4 on the same NRZ stream) and
        acquisition itself fails about half the time. Replaces the old `n` (NDA
        arm dumps per symbol): the cascade's own outputs now feed the carrier
        discriminator, so there is no separate arm to size.
    pulse : Literal["iandd", "rrc"], default "iandd"
        The matched-filter shape.
        One of ``"iandd"``, ``"rrc"``.
    rrc_beta : float, default 0.35
        As dp_mpsk_receiver_create().
    rrc_span : int, default 8
        As dp_mpsk_receiver_create().
    bn_carrier : float, default 0.01
        As dp_mpsk_receiver_create(). Still normalised to the SYMBOL rate: the
        halfband moves the LO's clock, not the loop's units. **With 0 the phase
        differs from the complex face's.** A carrier at `init_norm_freq` that
        starts at phase 0 comes out turned by the constant
        `-2*pi*D*(init_norm_freq - 0.25)` radians, `D` the input halfband's
        delay, 18 samples (dp_hbdecim_r2c_get_group_delay()), held from 0.1 to
        0.4. So `locked` is 0 at most carriers although the carrier is removed.
        To run without the loop, prefer dp_mpsk_receiver_create() on complex
        input.
    zeta : float, default 0.0
        As dp_mpsk_receiver_create(); 0 derives.
    bn_timing : float, default 0.01
        As dp_mpsk_receiver_create().
    lock_thresh : float, default 0.0
        Declare threshold for the carrier lock indicator, on the carrier lock
        EMA. **0 (the default) derives it** as `sigma_H0 * eta(Pfa)` = 0.4999
        at Pfa = 5e-6; pass a value only to pin one. The metric is
        `Re((z/|z|)^M)` smoothed by an EMA, whose noise-only sd is 0.1132 for
        EVERY M, so 0.4999 is 4.42 noise sigmas; to pin your own, divide your
        Pfa's z-score into 0.1132 rather than picking by feel. The drop
        threshold sits at 0.8x for level hysteresis and both directions are
        verify-counted (8 symbols up / 32 down). Read it back with
        `lock_thresh`.
    init_norm_freq : float, default 0.0
        The real IF **centre**, cycles/sample at the real input rate -- an IF
        at 0.2*fs is 0.2, and the halved value the LO actually uses is this
        object's business, not yours. Unlike the complex face, this one does
        not acquire from a cold zero: a real IF must be tuned near, so this is
        the centre a tap buys pull-in *around* rather than from nothing.
    differential : int, default 0
        As dp_mpsk_receiver_create().
    num_phases : int, default 0
        Matched-filter bank arms; a power of two. Sets the fractional-timing
        resolution to 1/num_phases of an output period. **0 (the default)
        derives it** as 64, the measured saturation point. The bank is sized by
        the POST-decimation rate, so this costs the same at sps=8 and sps=256.
    agc : int, default 1
        Level the front-end cascade so the timing detector's construct-time
        slope means what it says. The TED normalises by its OWN slope and
        nothing else, and that slope is computed for a UNIT-amplitude symbol
        stream -- amplitude enters the raw error as A^2 (Gardner) or A^1
        (DTTL), so a 4x level error is a 16x loop-gain error. With this on, an
        AGC sits inside the cascade just before the matched filter and drives
        the average power to the level a unit-amplitude symbol stream would
        have there, derived from the matched filter's own pulse energy rather
        than configured. On by default because the alternative is a receiver
        whose loop gain depends on how loud the input happened to be. Set 0 to
        reproduce the un-levelled behaviour exactly, which is the handle for
        attributing any measurement that moves. This is the receiver's ONLY AGC
        -- the carrier discriminator normalises by its own |z|^M and needs
        none. Read the applied gain back with `agc_gain_db`. On this face the
        AGC sits behind the R2C halfband, so it levels the analytic signal at
        the intermediate rate rather than the real input.
    bn_agc_ratio : float, default 0.0
        **0 (the default) derives it** as 0.05. The one AGC's noise bandwidth
        as a fraction of the SLOWEST loop it feeds -- min(bn_carrier,
        bn_timing), not the carrier's alone, since the AGC feeds the timing
        loop directly. A loop that is off (a bandwidth of 0) is left out. Must
        be in (0, 1) and construction refuses otherwise, because an AGC at or
        above the bandwidth of a loop it feeds corrects the excursions that
        loop is itself producing and the two integrate against each other; the
        signal LEVEL is a slow property of the channel, not a disturbance to
        reject at loop speed. Exposed rather than fixed because the right
        separation depends on how fast the channel's level moves against how
        fast its phase and timing do, which is a property of the link. The cold
        start is not the loop's job either way -- the AGC seeds its gain from a
        direct measurement -- so slow is cheap here.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``MpskReceiverR:
        invalid parameter (need m in {2,4,8}, sps > 2*m_out, m_out even in [2,
        8], 0 <= rrc_beta <= 1, rrc_span >= 1, num_phases a power of two >= 2,
        bn >= 0 and zeta > 0 both finite, whose loop gains come out finite, 0 <
        bn_agc_ratio < 1)``.

    Examples
    --------
    Create with defaults:

    >>> from doppler.track import MpskReceiverR
    >>> obj = MpskReceiverR()

    """

    def __init__(
        self,
        m: int = 4,
        sps: float = 32.0,
        m_out: int = 0,
        pulse: Literal["iandd", "rrc"] = "iandd",
        rrc_beta: float = 0.35,
        rrc_span: int = 8,
        bn_carrier: float = 0.01,
        zeta: float = 0.0,
        bn_timing: float = 0.01,
        lock_thresh: float = 0.0,
        init_norm_freq: float = 0.0,
        differential: int = 0,
        num_phases: int = 0,
        agc: int = 1,
        bn_agc_ratio: float = 0.0,
    ) -> None: ...
    def set_telemetry(
        self,
        tlm: object | None,
        prefix: str,
        decim: int = 1,
    ) -> None:
        """Attach (or detach) a telemetry context across the receiver.
        Registers the receiver's own "<prefix>.lock" probe (the carrier lock
        EMA), the carrier loop's "<prefix>.car.e" / ".freq" / ".nco" /
        ".locked", the decided symbol's "<prefix>.sym.i" / ".sym.q", and the
        symbol-timing loop's "<prefix>.sync.e" / ".ctrl" / ".rate" / ".lock" /
        ".locked" / ".mu" / ".prop" / ".integ" -- fifteen probes emitted once
        per recovered symbol -- then the front end's AGC under "<prefix>.agc"
        ("<prefix>.agc.gain_db" and "<prefix>.agc.level_db"; see
        dp_agc_set_telemetry()). Seventeen probes total, all thinned by decim.
        Passing NULL detaches everything.

        Instrumenting it matters because it is FIRST in the chain, and a level
        error is the one kind no downstream loop can correct for itself: a TED
        normalises by its own construct-time slope, so it reads a level error
        as a loop-gain error (A^2 Gardner, A DTTL) with no other reference to
        catch it. This receiver also makes the AGC the slowest of its three
        loops by construction -- dp_mpsk_rx_agc_bn() derives its bandwidth as a
        fraction of the slowest loop it feeds, and bn_agc_ratio is validated to
        (0, 1) -- but that is a choice of THIS composition, and slowest does
        not by itself mean longest: settling is set by the bandwidth AND by how
        far the level starts from the reference, which is unknown at
        construction. Which is exactly why it has to be measured rather than
        inferred; the zero-referenced "<prefix>.agc.level_db" is what makes
        that possible.

        With agc = 0 at construction there is no AGC to attach and the two
        probes are simply absent; this still returns DP_OK. With bn_carrier 0
        the carrier loop is off and has no frequency to report, so ".car.freq"
        and ".car.nco" are absent; ".car.e" and ".car.locked" still measure the
        symbols' phase.

        The other records' `n` is the input sample whose push brought the
        symbol out, whatever blocks the input came in, on either face: they are
        on the enable "<prefix>.symbol", numbered from the attach, and from a
        reset or a restored state on. It is when the symbol was observed:
        behind a decimation by D that is up to D - 1 inputs after the timing
        NCO strobed, and the front end's group delay after the symbol's center.

        The two ".locked" flags are recorded when they change, not at every
        symbol (dp_tlm_probe_state()).

        Setup path, never hot; the context is borrowed and must outlive the
        attachment (SPSC rules in dp_tlm/dp_tlm_core.h).

        Parameters
        ----------
        tlm : object | None
            Telemetry context to attach, or NULL to detach.
        prefix : str
            Probe-name prefix, e.g. "rx".
        decim : int, default 1
            Emit every decim-th symbol (every decim-th gain update for the two
            AGC probes); >= 1.

        Raises
        ------
        ValueError
            If the C call returns a non-zero status. The exception message is
            ``set_telemetry failed``, with the return code appended (gh-869).

        Warnings
        --------
        The two AGC probes are NOT at the symbol rate the other fifteen are.
        That AGC sits pre-terminal in the cascade (RateConverter's tap, ahead
        of the stage the timing loop steers) and emits once per gain-update
        event, i.e. every DP_AGC_DECIM_DEFAULT samples of that fixed-rate
        stream -- so it reports on a grid that depends on the planned cascade,
        not on recovered symbols, and a run yields a different number of AGC
        records than carrier records. Compare the two by TIME, never by record
        index. Their time is the block's index (dp_tlm_set_now()), not the gain
        update's own sample: that stream has no enable yet. The cadence is
        deliberate: the AGC's bandwidth is quoted in the pre-terminal stream's
        units precisely so it is not coupled to the loop that is stretching the
        symbol grid (see dp_RateConverter_enable_agc()).

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> from doppler.telemetry import Telemetry
        >>> tlm = Telemetry(1 << 14)   # 17 probes x ~512 syms + headroom
        >>> rx = MpskReceiver(m=4, sps=4, m_out=2)
        >>> rx.set_telemetry(tlm, "rx")
        >>> len(tlm.probe_names)
        17
        >>> rng = np.random.default_rng(7)
        >>> syms = (1 - 2 * rng.integers(0, 2, 512)).astype(np.complex64)
        >>> x = np.repeat(syms, 4)
        >>> _ = rx.steps(x)
        >>> recs = tlm.read()
        >>> tlm.dropped        # size the ring, or the counts below diverge
        0
        >>> n_sync = len(recs[recs["probe"] == tlm.probe_id("rx.sync.e")])
        >>> n_car = len(recs[recs["probe"] == tlm.probe_id("rx.car.e")])
        >>> n_sync > 0 and n_sync == n_car
        True
        >>> n_agc = len(recs[recs["probe"] == tlm.probe_id("rx.agc.gain_db")])
        >>> n_agc > 0 and n_agc != n_sync   # cascade grid, not symbol grid
        True

        """

    def reset(self) -> None:
        """Re-seed the carrier and symbol-timing loops to their create-time
        state; preserve configuration.

        Clears the cascade's filter memory, the carrier and timing NCOs, the
        loop-filter integrators and the lock detectors, and returns the carrier
        estimate to init_norm_freq. The configuration (order, rate, pulse,
        bandwidths) is untouched, so the same input fed twice around a reset
        reproduces the same output bit-for-bit.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiver
        >>> rng = np.random.default_rng(0)
        >>> idx = rng.integers(0, 4, 300)
        >>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
        >>> tx = tx.astype(np.complex64)
        >>> rx = MpskReceiver(m=4, sps=8, m_out=4)
        >>> first = rx.steps(tx)
        >>> rx.reset()                                # back to the cold state
        >>> np.array_equal(first, rx.steps(tx))       # same input, same output
        True

        """

    def steps(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Demodulate a real f32 block and emit the recovered symbols.

        dp_mpsk_receiver_steps() taking real samples: the R2C halfband makes
        them complex before anything else touches them, and the per-sample body
        is the same one. Requires a state built by
        dp_mpsk_receiver_create_real(). One cf32 symbol per recovered symbol
        period, about x_len / sps of them; the carrier loop locks to one of m
        phases.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real f32 input samples.
        out : npt.NDArray[np.complex64] | None
            Output symbols; caller provides max_out capacity.

        Returns
        -------
        NDArray[np.complex64]
            Number of symbols written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiverR
        >>> rng = np.random.default_rng(3)
        >>> idx = rng.integers(0, 4, 2400)                  # QPSK symbols
        >>> bb = np.repeat(np.exp(2j * np.pi * idx / 4), 32)  # 32 sps
        >>> n = np.arange(bb.size)
        >>> x = (0.4 * bb * np.exp(2j * np.pi * 0.25 * n)).real  # IF at fs/4
        >>> x = np.ascontiguousarray(x.astype(np.float32))
        >>> rx = MpskReceiverR(m=4, sps=32, m_out=8, init_norm_freq=0.25)
        >>> sym = rx.steps(x)
        >>> sym.size                                        # ~ x_len / sps
        2398
        >>> rx.lock > 0.8                                   # carrier locked
        True

        """

    def steps_max_out(self) -> int:
        """Output-capacity hint for the generated binding's steps_real().

        Always returns 0, which the binding reads as "the input length is a
        safe bound": `sps > 2 * m_out`, so a block never yields more symbols
        than it has samples.

        Returns
        -------
        int
            0.
        """

    def bits(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Demodulate a real f32 block and emit hard Gray-coded bits.

        dp_mpsk_receiver_bits() taking real samples. Requires a state built by
        dp_mpsk_receiver_create_real(). Hard Gray-coded bits, log2(m) bytes of
        0/1 per recovered symbol, LSB-first: coherent, or from the phase
        difference of consecutive symbols when created with differential = 1.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Real f32 input samples.
        out : npt.NDArray[np.uint8] | None
            Output bytes (0/1); caller provides max_out capacity.

        Returns
        -------
        NDArray[np.uint8]
            Number of bits written.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.track import MpskReceiverR
        >>> rng = np.random.default_rng(3)
        >>> idx = rng.integers(0, 2, 2400)                  # BPSK payload bits
        >>> bb = np.repeat(np.exp(1j * np.pi * idx), 32)
        >>> n = np.arange(bb.size)
        >>> x = (0.4 * bb * np.exp(2j * np.pi * 0.25 * n)).real  # IF at fs/4
        >>> x = np.ascontiguousarray(x.astype(np.float32))
        >>> rx = MpskReceiverR(m=2, sps=32, m_out=8, init_norm_freq=0.25,
        ...                    bn_carrier=0.005)
        >>> b = rx.bits(x)                                  # 1 hard bit/symbol
        >>> b.size
        2398
        >>> # settled tail matches the payload, up to the BPSK
        >>> # inversion ambiguity
        >>> tail = np.mean(b[1500:2300] != idx[1500:2300])
        >>> round(float(min(tail, 1 - tail)), 3)
        0.0

        """

    def bits_max_out(self, x_len: int, /) -> int:
        """Output capacity bits_real() needs for an x_len-sample block.

        The bound of dp_mpsk_receiver_bits_max_out(), `x_len * log2(M)`. The
        input length alone is too little for a call of a few samples: the one
        sample that completes a symbol gives log2(M) bits.

        Parameters
        ----------
        x_len : int
            Input samples in the block.

        Returns
        -------
        int
            `x_len * log2(M)`.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the MpskReceiverR has already been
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

        Raises ``RuntimeError`` if the MpskReceiverR has already been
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
        ``RuntimeError`` if the MpskReceiverR has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    @property
    def agc_gain_db(self) -> float:
        """Gain the front-end AGC is applying, in dB; 0.0 when `agc=0`. The
        diagnostic for a level problem: a receiver that will not lock with a
        healthy `lock` statistic, or one whose timing loop behaves differently
        at two input levels, is asking about this number. It settles at
        -10*log10(P_in / P_ref), where P_ref is the power a unit-amplitude
        symbol stream has where the AGC sits, so a reading far from 0 dB says
        the input is far from the level the cascade was built for -- which is
        fine, and is what the AGC is for, but is worth knowing. Distinct from
        the cascade's filter response, which stays unity; the two multiply.
        """

    @property
    def norm_freq(self) -> float:
        """Carrier frequency the receiver is tracking, cycles/sample at the
        input rate: the create-time centre plus the loop's own estimate.
        """
    @norm_freq.setter
    def norm_freq(self, value: float) -> None: ...
    @property
    def lock(self) -> float:
        """The raw carrier lock statistic: the EMA of the M-th-power NDA lock
        signal, near 1 when locked and near 0 on noise. It chatters at the
        threshold; `locked` is the de-chattered decision made on it.
        """

    @property
    def zeta(self) -> float:
        """Loop damping actually in use. Reads back the DERIVED `1/sqrt(2)`
        when the constructor was given 0, or whatever was pinned instead.
        Everything derived is reported (docs/design/mpsk.md §8.1), on the same
        argument as `RateConverter.stages`: without the readback, passing 0 is
        an instruction whose result nobody can see.
        """

    @property
    def num_phases(self) -> int:
        """Matched-filter bank arms actually in use. Reads back the DERIVED 64
        -- the measured saturation point, against the 1024 that shipped -- when
        the constructor was given 0. See `zeta` for why every derived value is
        reported.
        """

    @property
    def lock_thresh(self) -> float:
        """Carrier lock-indicator declare threshold actually in use. Reads back
        the DERIVED `sigma_H0 * eta(Pfa)` = 0.4999 at `Pfa = 5e-6` when the
        constructor was given 0. See `zeta` for why every derived value is
        reported.
        """

    @property
    def lock_drop_thresh(self) -> float:
        """Carrier DROP threshold actually in use -- 0.8x `lock_thresh`, the
        level hysteresis the declare/drop pair is stated with. Exposed for the
        same reason as the declare side: anything reading `lock` against its
        decision needs BOTH edges, and computing `0.8 *` at the call site is a
        second copy of a rule this object owns. Both carrier detectors are
        initialised from this pair, so one number describes them both.
        """

    @property
    def sync_lock_thresh(self) -> float:
        """Timing DECLARE threshold on the `sync.lock` statistic. Not the
        carrier's number and not derived the same way: symsync sizes its block
        length and threshold together from (rolloff, esno_min, pfa, pd), so
        this reads back that geometry's answer. A caller plotting `sync.lock`
        needs this rather than `lock_thresh`, which belongs to a different
        statistic on a different clock.
        """

    @property
    def sync_lock_drop_thresh(self) -> float:
        """Timing DROP threshold on `sync.lock`. Equal to `sync_lock_thresh`
        when the timing loop carries no level hysteresis (up = down =
        threshold, the symsync default), so the two reading the same is
        information, not a bug -- the timing decision's hysteresis is in its
        verify COUNTS rather than its levels.
        """

    @property
    def bn_agc_ratio(self) -> float:
        """AGC bandwidth as a fraction of the slowest loop it feeds, actually
        in use. Reads back the DERIVED 0.05 when the constructor was given 0.
        See `zeta` for why every derived value is reported.
        """

    @property
    def locked(self) -> int:
        """Binary carrier-lock flag from the hysteretic (verify-counted)
        detector on `lock` -- de-chattered, unlike the raw metric. It declares
        after 8 consecutive symbols above `lock_thresh` and withdraws after 32
        below `lock_drop_thresh`, so it answers 'is this receiver locked'
        rather than 'was the statistic above the line on this symbol'. **It is
        an INDICATOR and nothing else**: it steers no loop, gates no output,
        and the M-th-power NDA discriminator runs from the first strobe whether
        or not this has declared. So a caller uses it to size a measurement
        window, and a wrong reading costs them that window and costs the
        demodulator nothing. `lock_time` dates its first declaration.
        """

    @property
    def sync_locked(self) -> int:
        """Binary timing (sync) lock flag from the hysteretic (verify-counted)
        detector on `sync.lock`: the decision `sync_lock_thresh` and
        `sync_lock_drop_thresh` describe, beside `locked`, the carrier's. An
        INDICATOR only, like `locked`: it steers no loop and gates no output. 0
        after create and reset.
        """

    @property
    def lock_time(self) -> int:
        """Symbols from reset to the FIRST carrier-lock declaration, or -1 if
        the receiver has not locked yet -- the acquisition time as a number,
        rather than something a caller has to infer by polling `locked` in a
        loop. Dated by the same hysteretic detector `locked` reports, so the
        two cannot disagree. In SYMBOLS, not seconds: `bn_carrier` and
        `bn_timing` are both normalised to the symbol rate, so a settling
        budget quoted in symbols is comparable across every input rate, and a
        caller holding Rs divides once. Only the FIRST declaration is dated --
        a drop and re-acquire does not restamp it, because the question this
        answers is 'how long did this receiver take to lock', not 'when did it
        last hold'. `reset()` clears it to -1.
        """

    @property
    def settle_time(self) -> float:
        """Symbols emitted before both loops have settled: where a steady-state
        measurement of the output may start.
        """

    @property
    def timing_rate(self) -> float:
        """Smoothed tracked samples per symbol — departs from the nominal `sps`
        by exactly the sample-clock offset the timing loop is tracking.
        """

    @property
    def m(self) -> int:
        """Constellation order M (2, 4 or 8), as constructed."""

    @property
    def sps(self) -> float:
        """Nominal samples per symbol at the receiver's input, as constructed;
        `timing_rate` is the tracked value.
        """

    @property
    def m_out(self) -> int:
        """Terminal outputs per symbol (the old `n`, now the cascade's)."""

    @property
    def clipped(self) -> int:
        """Has the cascade's CIC stage clipped its input since the last reset?
        A CIC bounds its input to its full scale (|Re|, |Im| under 4.0 as
        built) and clips silently at and past that -- the output stays finite
        and plausible, merely distorted, at a cost of ~25 dB of EVM that no
        lock metric reveals. Always 0 for a plan with no CIC stage.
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

    def __enter__(self) -> "MpskReceiverR":
        """Enter a context manager, returning this object.

        Lets a MpskReceiverR be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        MpskReceiverR
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the MpskReceiverR.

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

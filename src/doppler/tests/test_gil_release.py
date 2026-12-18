"""The executes of FFT, FFT2D and RateConverter release the GIL (#3746).

Each binding declares ``nogil = true`` on its execute methods (FFT's
hand-written ``execute_ci16`` / ``execute_ci8`` are wrapped the same way by
hand), so independent instances run in parallel from Python threads. Three
claims are pinned here, and the C half of the first lives in each object's
C test (``native/tests/dp_thread_test.h``), where ``make test-tsan`` also
runs it as a race check:

1. **Independent instances give the serial answer.** Eight instances on four
   threads, each driven through every released method, return exactly the
   bytes the same work returns on one thread.
2. **The GIL is really released.** Proven by a counter, not by time
   (#3757). The main thread loops, adding one to ``ticks`` and blocking
   briefly; a worker reads ``ticks``, makes one long call, and reads it
   again. With the switch interval raised to 30 s, far above any call, the
   worker gives up the GIL between its two reads ONLY inside the call: no
   preemption, nothing in that window that blocks, and the garbage
   collector off so no finalizer runs there. So the two reads differing
   PROVES the main thread ran Python while the call had the GIL released.
   Nothing about time enters the proof, which matters: the earlier version
   asserted that the main thread's timestamp fell inside the call, and a
   main thread that was runnable but not scheduled for the whole call (a
   loaded Windows runner) failed it exactly as a held GIL would.
   Starvation can still make the main thread miss one call, so the worker
   calls again until the reads differ or ``BUDGET_S`` of calls have
   passed. That delays a pass and can never fake one; a held GIL cannot
   pass at any budget, since ``ticks`` never moves while the worker holds
   it. Running out of budget FAILS, naming both causes it cannot tell
   apart: a held GIL, or a main thread starved for the whole budget.
3. **A teardown waits for a running call.** ``destroy()`` or ``__exit__``
   called from another thread while an execute is in flight must enter
   during the kernel and return only after it (``jm_inflight``, gh-2272),
   never free the handle under it. Flags, not time, again: the worker sets
   ``inside`` just before each call, and the main thread starts the
   teardown only when it holds the GIL and sees ``inside`` set and no
   call finished since. Holding the GIL there means the worker is not
   running Python, and by the premise above it can be nowhere but inside
   the call's released section. The worker sets ``finished`` once that call
   returns, and the main thread asserts it is set when the teardown
   returns.

On a free-threaded build there is no GIL to release, the premise has
nothing to rest on, and the counter would move with or without
``nogil``: claims 2 and 3 skip there, saying so. No such build is in the
test matrix (``make print-python-matrix``).

Sharing ONE instance between threads is not supported: two concurrent calls
race on its plan or filter state (the headers say so; just-makeit#3073
tracks refusing such a call). Nothing here does that.

``RateConverter.execute_ctrl_push`` takes one sample, so its kernel is too
short for claim 2's ordering to be observable; claim 1 covers it.
"""

from __future__ import annotations

import gc
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from typing import TYPE_CHECKING, Any

import numpy as np
import pytest

from doppler.resample import RateConverter
from doppler.spectral import FFT, FFT2D

if TYPE_CHECKING:
    from collections.abc import Callable, Iterator

RATE = 0.0731  # plans CIC + droop FIR + a fractional Resampler
SWITCH_INTERVAL_S = 30.0
BUDGET_S = 5.0  # calls the worker makes before the main thread counts as
# never having run during one; a starved thread only delays a pass
TICK_S = 1e-4  # how long the main thread blocks between ticks
GIL_DISABLED = not getattr(sys, "_is_gil_enabled", lambda: True)()


def _cf(rng: np.random.Generator, n: int, dtype: Any) -> np.ndarray:
    """Seeded complex Gaussian stimulus of ``n`` samples."""
    x = rng.standard_normal(n) + 1j * rng.standard_normal(n)
    return (0.25 * x).astype(dtype)


def _iq(rng: np.random.Generator, n: int, dtype: Any) -> np.ndarray:
    """Seeded interleaved integer I/Q: ``2 * n`` values of ``dtype``."""
    hi = 2000 if dtype == np.int16 else 30
    return rng.integers(-hi, hi, size=2 * n).astype(dtype)


# ── claim 1: independent instances give the serial answer ──────────────


def _fft_work(seed: int) -> list[np.ndarray]:
    """Drive one FFT through all six released executes."""
    n = 1022  # 2 * 7 * 73: pocketfft's generic pass
    rng = np.random.default_rng(seed)
    x64 = _cf(rng, n, np.complex128)
    x32 = _cf(rng, n, np.complex64)
    i16 = _iq(rng, n, np.int16)
    i8 = _iq(rng, n, np.int8)
    f = FFT(n, -1, 1)
    out: list[np.ndarray] = []
    for _ in range(16):
        out += [
            f.execute_cf64(x64),
            f.execute_inplace_cf64(x64),
            f.execute_cf32(x32),
            f.execute_inplace_cf32(x32),
            f.execute_ci16(i16),
            f.execute_ci8(i8),
        ]
    return out


def _fft2d_work(seed: int) -> list[np.ndarray]:
    """Drive one FFT2D on a non-square grid through all four executes."""
    ny, nx = 48, 40
    rng = np.random.default_rng(seed)
    x64 = _cf(rng, ny * nx, np.complex128)
    x32 = _cf(rng, ny * nx, np.complex64)
    f = FFT2D(ny, nx, -1, 1)
    out: list[np.ndarray] = []
    for _ in range(8):
        out += [
            f.execute_cf64(x64),
            f.execute_inplace_cf64(x64),
            f.execute_cf32(x32),
            f.execute_inplace_cf32(x32),
        ]
    return out


def _rc_work(seed: int) -> list[np.ndarray]:
    """Drive one RateConverter through execute, execute_ctrl and the push."""
    rng = np.random.default_rng(seed)
    rc = RateConverter(RATE, 1)
    out: list[np.ndarray] = []
    for _ in range(4):
        out.append(rc.execute(_cf(rng, 4096, np.complex64)))
    for b in range(4):
        x = _cf(rng, 4096, np.complex64)
        out.append(rc.execute_ctrl(x, 1e-4 * (b - 1.5)))
    for v in _cf(rng, 512, np.complex64):
        out.append(rc.execute_ctrl_push(v, 2e-5))
    return out


@pytest.mark.parametrize(
    "work",
    [_fft_work, _fft2d_work, _rc_work],
    ids=["FFT", "FFT2D", "RateConverter"],
)
def test_independent_instances_match_serial(
    work: Callable[[int], list[np.ndarray]],
) -> None:
    """Eight instances on four threads give the one-thread bytes."""
    seeds = list(range(8))
    serial = [work(s) for s in seeds]
    with ThreadPoolExecutor(max_workers=4) as pool:
        threaded = list(pool.map(work, seeds))
    # zip(strict=True) is 3.10+, and the floor is 3.9: the lengths are
    # asserted instead, so a missing result still fails rather than
    # truncating the comparison.
    assert len(serial) == len(threaded)
    for s, t in zip(serial, threaded):
        assert len(s) == len(t)
        for a, b in zip(s, t):
            assert a.dtype == b.dtype
            assert np.array_equal(a, b), "a thread changed another's result"


# ── claims 2 and 3: the ordering harness ───────────────────────────────


@pytest.fixture
def no_preemption() -> Iterator[None]:
    """Raise the switch interval so only a GIL release lets main run."""
    old = sys.getswitchinterval()
    sys.setswitchinterval(SWITCH_INTERVAL_S)
    try:
        yield
    finally:
        sys.setswitchinterval(old)


def _main_runs_during(call: Callable[[], object]) -> int:
    """Calls made until the main thread ran Python inside one; 0 if none.

    The worker reads the main thread's counter, calls, and reads it again,
    calling again until the two reads differ or ``BUDGET_S`` has passed.
    Between the reads it does nothing that could give up the GIL except
    the call itself (module docstring, claim 2), so a difference proves the
    call released it while the main thread ran.
    """
    ticks = [0]
    calls = [0]
    done = threading.Event()
    errors: list[BaseException] = []

    def worker() -> None:
        try:
            deadline = time.perf_counter() + BUDGET_S
            n = 0
            while True:
                n += 1
                c0 = ticks[0]  # the window opens: a plain read
                call()
                c1 = ticks[0]  # and closes
                if c1 != c0:
                    calls[0] = n
                    return
                if time.perf_counter() > deadline:
                    return
        except BaseException as e:
            errors.append(e)
        finally:
            done.set()

    gc_was = gc.isenabled()
    gc.disable()
    try:
        t = threading.Thread(target=worker)
        t.start()
        while not done.is_set():
            ticks[0] += 1
            done.wait(TICK_S)  # blocks, so the worker can take the GIL back
        t.join()
    finally:
        if gc_was:
            gc.enable()
    if errors:
        raise errors[0]
    return calls[0]


def _teardown_mid_call(
    call: Callable[[], object], teardown: Callable[[], object]
) -> tuple[bool, bool]:
    """Start ``teardown`` while the worker is inside ``call``.

    Returns ``(caught, finished)``: whether the main thread caught the
    worker inside a call within ``BUDGET_S``, and whether that call had
    returned by the time ``teardown`` did.
    """
    inside = [False]
    finished = [False]
    torn = [False]
    done = threading.Event()
    errors: list[BaseException] = []

    def worker() -> None:
        try:
            deadline = time.perf_counter() + BUDGET_S
            while not torn[0] and time.perf_counter() <= deadline:
                inside[0] = True
                call()
                inside[0] = False
            finished[0] = torn[0]
        except BaseException as e:
            errors.append(e)
        finally:
            done.set()

    caught = False
    out = False
    gc_was = gc.isenabled()
    gc.disable()
    try:
        t = threading.Thread(target=worker)
        t.start()
        while not done.is_set():
            # Holding the GIL here: the worker is not running Python, so
            # with inside set it is in the call's released section.
            if inside[0]:
                torn[0] = caught = True
                teardown()
                out = finished[0]
                break
            done.wait(TICK_S)
        t.join()
    finally:
        if gc_was:
            gc.enable()
    if errors:
        raise errors[0]
    return caught, out


N1 = 1 << 21  # FFT length of the long calls
NY, NX = 1024, 1024  # FFT2D grid of the long calls
N_RC = 1 << 22  # RateConverter block of the long calls
MANY_N, MANY_ROWS = 4096, 512  # execute_many: rows of a 2-D block


def _stimulus(kind: str) -> np.ndarray:
    """The long call's input, built per test so collection stays cheap."""
    rng = np.random.default_rng(7)
    if kind == "ci16":
        return _iq(rng, N1, np.int16)
    if kind == "ci8":
        return _iq(rng, N1, np.int8)
    if kind.startswith("many"):
        dtype = np.complex128 if kind.endswith("64") else np.complex64
        return _cf(rng, MANY_N * MANY_ROWS, dtype).reshape(MANY_ROWS, MANY_N)
    n = {"fft": N1, "fft2d": NY * NX, "rc": N_RC}[kind.split("/")[0]]
    dtype = np.complex128 if kind.endswith("64") else np.complex64
    return _cf(rng, n, dtype)


def _fft() -> FFT:
    return FFT(N1, -1, 1)


def _fft_many() -> FFT:
    return FFT(MANY_N, -1, 1)


def _fft2d() -> FFT2D:
    return FFT2D(NY, NX, -1, 1)


def _converter() -> RateConverter:
    return RateConverter(RATE, 1)


# (make, method, stimulus kind, extra args): one long call per released
# method, about 0.1 s on a fast core, so the worker is in the kernel when
# the main thread wakes.
LONG_CASES = [
    pytest.param(_fft, "execute_cf64", "fft/64", (), id="FFT.execute_cf64"),
    pytest.param(_fft, "execute_cf32", "fft/32", (), id="FFT.execute_cf32"),
    pytest.param(
        _fft,
        "execute_inplace_cf64",
        "fft/64",
        (),
        id="FFT.execute_inplace_cf64",
    ),
    pytest.param(
        _fft,
        "execute_inplace_cf32",
        "fft/32",
        (),
        id="FFT.execute_inplace_cf32",
    ),
    pytest.param(_fft, "execute_ci16", "ci16", (), id="FFT.execute_ci16"),
    pytest.param(_fft, "execute_ci8", "ci8", (), id="FFT.execute_ci8"),
    pytest.param(
        _fft_many,
        "execute_many_cf64",
        "many/64",
        (),
        id="FFT.execute_many_cf64",
    ),
    pytest.param(
        _fft_many,
        "execute_many_cf32",
        "many/32",
        (),
        id="FFT.execute_many_cf32",
    ),
    pytest.param(
        _fft2d, "execute_cf64", "fft2d/64", (), id="FFT2D.execute_cf64"
    ),
    pytest.param(
        _fft2d, "execute_cf32", "fft2d/32", (), id="FFT2D.execute_cf32"
    ),
    pytest.param(
        _fft2d,
        "execute_inplace_cf64",
        "fft2d/64",
        (),
        id="FFT2D.execute_inplace_cf64",
    ),
    pytest.param(
        _fft2d,
        "execute_inplace_cf32",
        "fft2d/32",
        (),
        id="FFT2D.execute_inplace_cf32",
    ),
    pytest.param(
        _converter, "execute", "rc/32", (), id="RateConverter.execute"
    ),
    pytest.param(
        _converter,
        "execute_ctrl",
        "rc/32",
        (1e-4,),
        id="RateConverter.execute_ctrl",
    ),
]


def _long_call(
    make: Callable[[], Any], method: str, kind: str, extra: tuple[Any, ...]
) -> tuple[Any, Callable[[], object]]:
    """A fresh instance and its long call, warmed once.

    The warm call keeps first-call allocations out of the timed one.
    """
    obj = make()
    x = _stimulus(kind)

    def call() -> object:
        return getattr(obj, method)(x, *extra)

    call()
    return obj, call


_NEVER = (
    "the main thread never ran Python during a call in {budget} s of calls:"
    " either the GIL was held across the kernel, or the main thread was"
    " starved of a core for the whole {budget} s; this test cannot tell"
    " the two apart, and a starved runner that long is itself a problem"
)
_FREE_THREADED = pytest.mark.skipif(
    GIL_DISABLED,
    reason="free-threaded build: no GIL to release, so nothing to prove",
)


@_FREE_THREADED
@pytest.mark.usefixtures("no_preemption")
@pytest.mark.parametrize(("make", "method", "kind", "extra"), LONG_CASES)
def test_main_thread_runs_during_the_kernel(
    make: Callable[[], Any], method: str, kind: str, extra: tuple[Any, ...]
) -> None:
    """With the GIL released the main thread runs while the kernel does."""
    _, call = _long_call(make, method, kind, extra)
    assert _main_runs_during(call) > 0, _NEVER.format(budget=BUDGET_S)


@_FREE_THREADED
@pytest.mark.usefixtures("no_preemption")
@pytest.mark.parametrize("how", ["destroy", "__exit__"])
@pytest.mark.parametrize(("make", "method", "kind", "extra"), LONG_CASES)
def test_teardown_waits_for_a_running_call(
    make: Callable[[], Any],
    method: str,
    kind: str,
    extra: tuple[Any, ...],
    how: str,
) -> None:
    """destroy()/__exit__ mid-call returns only after the call has."""
    obj, call = _long_call(make, method, kind, extra)

    def teardown() -> None:
        if how == "destroy":
            obj.destroy()
        else:
            obj.__exit__(None, None, None)

    caught, finished = _teardown_mid_call(call, teardown)
    assert caught, _NEVER.format(budget=BUDGET_S)
    assert finished, "the teardown returned while the call still ran"
    with pytest.raises(RuntimeError, match="destroyed"):
        call()


# ── the handle is re-checked after the arrays are converted ────────────


class _DestroysOnConversion:
    """An array-like whose conversion destroys the object being called.

    Converting an argument to an ndarray can run Python code, and so
    another thread's ``destroy()``. The binding must check the handle again
    after the conversion, not read through a freed one.
    """

    def __init__(self, victim: Any, arr: np.ndarray) -> None:
        self.victim = victim
        self.arr = arr

    def __array__(
        self, dtype: Any = None, copy: bool | None = None
    ) -> np.ndarray:
        self.victim.destroy()
        return self.arr if dtype is None else self.arr.astype(dtype)


@pytest.mark.parametrize(
    ("make", "method", "arr"),
    [
        (lambda: FFT(8, -1, 1), "execute_cf64", np.zeros(8, np.complex128)),
        (lambda: FFT(8, -1, 1), "execute_cf32", np.zeros(8, np.complex64)),
        (
            lambda: FFT(8, -1, 1),
            "execute_inplace_cf64",
            np.zeros(8, np.complex128),
        ),
        (
            lambda: FFT(8, -1, 1),
            "execute_inplace_cf32",
            np.zeros(8, np.complex64),
        ),
        (lambda: FFT(8, -1, 1), "execute_ci16", np.zeros(16, np.int16)),
        (lambda: FFT(8, -1, 1), "execute_ci8", np.zeros(16, np.int8)),
        (
            lambda: FFT(8, -1, 1),
            "execute_many_cf64",
            np.zeros((3, 8), np.complex128),
        ),
        (
            lambda: FFT(8, -1, 1),
            "execute_many_cf32",
            np.zeros((3, 8), np.complex64),
        ),
        (
            lambda: FFT2D(4, 2, -1, 1),
            "execute_cf32",
            np.zeros(8, np.complex64),
        ),
        (
            lambda: RateConverter(0.5, 0),
            "execute",
            np.zeros(8, np.complex64),
        ),
    ],
)
def test_destroy_during_argument_conversion_is_refused(
    make: Callable[[], Any], method: str, arr: np.ndarray
) -> None:
    """A handle destroyed while the input converts raises, never crashes."""
    obj = make()
    with pytest.raises(RuntimeError, match="destroyed"):
        getattr(obj, method)(_DestroysOnConversion(obj, arr))

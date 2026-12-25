"""The Python face of the interrupt facility.

The C tests (`native/tests/dp_interrupt_guard/test_dp_interrupt_guard_core.c`)
pin the bookkeeping; these pin what the binding delivers of it, which is a
different claim. Both exist because the guard's logic used to live in the
binding, where only this half could reach it.
"""

from __future__ import annotations

import signal
import subprocess
import sys

import numpy as np
import pytest

from doppler.interrupt import Interrupt
from doppler.tests._platform import (
    HARMLESS_SIGNAL,
    WINDOWS,
    own_console,
    posix_only,
)

#: A guard that arms nothing. `np.zeros(1)` -- the scaffold's default -- is
#: signal 0, which cannot be installed, so it raises rather than measuring
#: anything.
NO_SIGNALS = np.array([], dtype=np.int32)


def test_a_guard_that_arms_nothing_is_still_a_handle() -> None:
    it = Interrupt(NO_SIGNALS)
    assert it.interrupted() == 0
    it.interrupt()
    assert it.interrupted() != 0
    it.resume()
    assert it.interrupted() == 0


def test_arming_clears_a_stale_flag() -> None:
    """Or the first wait inside the block that just armed would refuse."""
    first = Interrupt(NO_SIGNALS)
    first.interrupt()
    assert first.interrupted() != 0

    second = Interrupt(NO_SIGNALS)
    assert second.interrupted() == 0


def test_two_guards_observe_one_flag() -> None:
    """Process-wide, and a reader would reasonably assume otherwise."""
    a, b = Interrupt(NO_SIGNALS), Interrupt(NO_SIGNALS)
    try:
        a.interrupt()
        assert b.interrupted() != 0
    finally:
        b.resume()


@posix_only(
    "raises SIGUSR1 at itself and reads the handler back with getsignal; "
    "Windows delivers console events, not raised signals, to the guard "
    "(the C twin is #ifndef _WIN32 too)"
)
def test_context_manager_arms_and_restores() -> None:
    sig = np.array([signal.SIGUSR1], dtype=np.int32)
    before = signal.getsignal(signal.SIGUSR1)

    with Interrupt(sig) as it:
        assert it.interrupted() == 0
        signal.raise_signal(signal.SIGUSR1)
        assert it.interrupted() != 0

    assert signal.getsignal(signal.SIGUSR1) == before
    Interrupt(NO_SIGNALS)  # clears the flag for whatever runs next


#: Arms the guard over Python's own SIGINT handler, presses Ctrl+C on its
#: console twice, and exits 10 * (KeyboardInterrupts) + (the flag).
_PRESS_TWICE = """
import ctypes, signal, sys, time
from doppler.interrupt import Interrupt
raised = 0
with Interrupt([signal.SIGINT]) as it:
    for _ in range(2):
        try:
            ctypes.windll.kernel32.GenerateConsoleCtrlEvent(0, 0)
            time.sleep(10)
        except KeyboardInterrupt:
            raised += 1
    sys.exit(10 * raised + it.interrupted())
"""


@pytest.mark.skipif(not WINDOWS, reason="sends a Windows console event")
def test_a_real_ctrl_c_reaches_python_and_the_flag() -> None:
    """The guard hears it and Python still raises, each time (#4132)."""
    child = subprocess.run(
        [sys.executable, "-c", _PRESS_TWICE], timeout=60, **own_console()
    )
    assert child.returncode == 22


def test_leaving_the_block_does_not_swallow_the_interrupt() -> None:
    """A caller that was interrupted still needs to see it afterwards."""
    outer = Interrupt(NO_SIGNALS)
    with Interrupt(NO_SIGNALS) as it:
        it.interrupt()
    assert outer.interrupted() != 0
    outer.resume()


#: A signal the platform refuses to arm. POSIX: SIGKILL, which cannot be
#: caught. Windows: any signal outside doppler's console-event map
#: (dp_win_sig_map, native/src/dp_interrupt.c) -- SIGABRT is one -- which
#: dp_interrupt_on_signal refuses rather than accepting an install that can
#: never fire.
UNARMABLE = signal.SIGABRT if WINDOWS else signal.SIGKILL  # type: ignore[attr-defined]


def test_an_unarmable_signal_raises() -> None:
    """An unarmable signal is refused, rather than half-armed."""
    with pytest.raises(OSError):
        Interrupt(np.array([UNARMABLE], dtype=np.int32))


def test_more_signals_than_slots_is_refused() -> None:
    too_many = np.full(9, HARMLESS_SIGNAL, dtype=np.int32)
    with pytest.raises(OSError):
        Interrupt(too_many)

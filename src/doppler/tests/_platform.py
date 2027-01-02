"""Where the test suite meets a platform that lacks something.

Every Windows skip in the Python suite comes from here, so the set is one
file to read and one grep to count. There is one kind:

**A test of something the platform does not have** (doppler#1465): a POSIX
signal, a tty, ``resource`` limits, a bash gate script. The code under test is
fine; the TEST's mechanism has no Windows counterpart. Each says which, and
doppler#1465 lists them so the set can only shrink.

There used to be a second kind, "absent by decision" (doppler#1364): the
``wfmgen`` CLI and ``doppler.stream`` were not built on Windows. Both are now
(#1575 and its follow-up), so nothing is absent by decision any more.

Examples
--------
>>> from doppler.tests import _platform
>>> _platform.posix_only("needs a tty").mark.name
'skipif'
"""

from __future__ import annotations

import contextlib
import os
import signal
import subprocess
import sys
import threading
import time
from typing import TYPE_CHECKING, Any

import pytest

if TYPE_CHECKING:
    from pathlib import Path

__all__ = [
    "HARMLESS_SIGNAL",
    "WINDOWS",
    "close_window",
    "ctrl_c",
    "own_console",
    "posix_only",
    "press_ctrl_c",
    "skip_module_posix_only",
    "skip_without_posix_shell",
]

WINDOWS = sys.platform == "win32"

#: A signal a test may arm and raise without side effects. POSIX has
#: SIGUSR1 for exactly this; on Windows doppler maps only SIGINT, SIGBREAK
#: and SIGTERM (dp_win_sig_map, native/src/dp_interrupt.c), and SIGBREAK is
#: the one no runner or developer sends by accident.
HARMLESS_SIGNAL: int = (
    signal.SIGBREAK if WINDOWS else signal.SIGUSR1  # type: ignore[attr-defined]
)


def own_console() -> dict[str, Any]:
    """``Popen`` arguments that give a child a hidden console of its own.

    A console event reaches every process on the console, so a child that
    is to receive a real Ctrl+C must not share the test runner's. Windows
    only.

    Returns
    -------
    dict
        ``creationflags`` and ``startupinfo``, to pass on to ``Popen``.
    """
    if sys.platform != "win32":
        raise RuntimeError("consoles are a Windows mechanism")
    import ctypes

    # "Ignore Ctrl+C" is inherited, and whatever started the tests may have
    # set it: this clears it here, and so in the child.
    ctypes.windll.kernel32.SetConsoleCtrlHandler(None, False)
    hidden = subprocess.STARTUPINFO()
    hidden.dwFlags = subprocess.STARTF_USESHOWWINDOW
    return {
        "creationflags": subprocess.CREATE_NEW_CONSOLE,
        "startupinfo": hidden,
    }


#: Joins the console of the process in argv[1] and presses Ctrl+C there. A
#: process of its own, because joining means leaving the console one has.
_CTRL_C = """
import ctypes, sys
k = ctypes.WinDLL("kernel32", use_last_error=True)
k.FreeConsole()
if not k.AttachConsole(int(sys.argv[1])):
    sys.exit(f"AttachConsole: {ctypes.get_last_error()}")
k.SetConsoleCtrlHandler(None, True)
if not k.GenerateConsoleCtrlEvent(0, 0):
    sys.exit(f"GenerateConsoleCtrlEvent: {ctypes.get_last_error()}")
"""


def ctrl_c(pid: int) -> None:
    """Send a real Ctrl+C to a child started with :func:`own_console`.

    Parameters
    ----------
    pid : int
        The child. Every process on its console receives the event.
    """
    subprocess.run(
        [sys.executable, "-c", _CTRL_C, str(pid)], check=True, timeout=30
    )


#: Seconds that a stop may take before a test fails. A stop takes under one; 10
#: is only there to tell it from a wait without end, however slow the machine.
STOP_LIMIT_S = 10.0

#: Seconds a program gets to start and say that it can be pressed.
START_LIMIT_S = 60.0


def stopped_after(seconds: float) -> None:
    """Report how long a stop took, and fail if that was no stop at all.

    Parameters
    ----------
    seconds : float
        From the stop to the end of what it stopped.
    """
    print(f"stopped after {seconds:.2f} s")
    assert seconds < STOP_LIMIT_S


def press_ctrl_c(
    code: str, *args: str, after: float = 0.5, limit: float = STOP_LIMIT_S + 2
) -> tuple[str, float]:
    """Run ``code`` on a terminal of its own and press Ctrl+C there, once.

    Parameters
    ----------
    code : str
        A program for ``python -c``. It prints a line ``WAITING`` just before
        the call that is to be ended.
    *args : str
        Its ``sys.argv[1:]``.
    after : float, optional
        Seconds from ``WAITING`` to the press.
    limit : float, optional
        Seconds from the press after which the program is killed.

    Returns
    -------
    tuple of (str, float)
        What it printed after ``WAITING``, errors included, and the
        ``time.time()`` of the press. A program that was killed says
        ``still waiting``.
    """
    said, pressed, _ = press_ctrl_c_at(
        [sys.executable, "-c", code, *args],
        "WAITING",
        after=after,
        limit=limit,
    )
    return said, pressed


def press_ctrl_c_at(
    command: list[str],
    prompt: str,
    *,
    after: float = 0.5,
    limit: float = STOP_LIMIT_S + 2,
    start: float = START_LIMIT_S,
    cwd: str | os.PathLike[str] | None = None,
    drop_stdout: bool = False,
    once: Path | None = None,
) -> tuple[str, float, int | None]:
    """Run a command on a terminal of its own and press Ctrl+C there, once.

    The terminal is a pseudo-terminal, or a hidden console on Windows, so the
    press reaches the program the way a user's does, and nothing else.

    Parameters
    ----------
    command : list of str
        The program and its arguments.
    prompt : str
        The line it prints once it can be pressed.
    after : float, optional
        Seconds from ``prompt`` to the press.
    limit : float, optional
        Seconds from the press after which the program is killed.
    start : float, optional
        Seconds to ``prompt``, after which it is killed and the test fails.
    cwd : path-like, optional
        The folder it runs in.
    drop_stdout : bool, optional
        Its output is not text: only what it writes to stderr is read.
    once : Path, optional
        A file it writes, or writes again and again: the press waits until
        that holds more than a megabyte, and less than 128: one that is
        nearly full is over before the press arrives.

    Returns
    -------
    tuple of (str, float, int or None)
        What it printed after ``prompt``, errors included; the ``time.time()``
        of the press; and its exit status. A program that was killed says
        ``still waiting``, and its status is None.

    Raises
    ------
    AssertionError
        It ended or ``start`` passed before ``prompt``, or it ended before
        the press. The message has what it printed.
    """
    master = slave = -1
    how: dict[str, Any] = {}
    if sys.platform == "win32":
        how = own_console()
    else:
        import fcntl
        import pty
        import termios

        master, slave = pty.openpty()
        # No echo: nobody reads the terminal, and on macOS a program cannot
        # finish exiting while its "^C" is still there to be read.
        mode = termios.tcgetattr(slave)
        mode[3] &= ~termios.ECHO
        termios.tcsetattr(slave, termios.TCSANOW, mode)

        def take_the_terminal() -> None:
            os.setsid()
            fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
            # A run in the background of a script ignores it, and so would
            # everything that it starts.
            signal.signal(signal.SIGINT, signal.SIG_DFL)

        how = {"stdin": slave, "preexec_fn": take_the_terminal}
    child = subprocess.Popen(
        command,
        cwd=cwd,
        stdout=subprocess.DEVNULL if drop_stdout else subprocess.PIPE,
        stderr=subprocess.PIPE if drop_stdout else subprocess.STDOUT,
        text=True,
        # Many of these run at once, and none computes anything.
        env={**os.environ, "OPENBLAS_NUM_THREADS": "1"},
        **how,
    )
    pipe = child.stderr if drop_stdout else child.stdout
    assert pipe is not None
    said: list[str] = []
    ready = threading.Event()

    def read() -> None:  # all the time, or a program that prints would stop
        for line in pipe:
            if not ready.is_set() and line == f"{prompt}\n":
                said.clear()
                ready.set()
            else:
                said.append(line)

    reader = threading.Thread(target=read, daemon=True)
    reader.start()
    try:
        give_up = time.monotonic() + start
        while not ready.wait(0.05):
            if not ready.is_set() and (
                not reader.is_alive() or time.monotonic() > give_up
            ):
                raise AssertionError("it never waited: " + "".join(said))
        time.sleep(after)
        while once and child.poll() is None and time.monotonic() < give_up:
            if once.exists() and 1 << 20 < once.stat().st_size < 1 << 27:
                break
            time.sleep(0.001)
        if child.poll() is not None:
            reader.join(limit)
            raise AssertionError("it did not wait: " + "".join(said))
        if sys.platform == "win32":
            ctrl_c(child.pid)
        else:
            os.write(master, b"\x03")
        pressed = time.time()
        try:
            status = child.wait(limit)
        except subprocess.TimeoutExpired:
            return "still waiting", pressed, None
        reader.join(limit)
        return "".join(said), pressed, status
    finally:
        # With all that it started: one that stayed would hold the pipe, and
        # close() would wait for it.
        if sys.platform != "win32":
            with contextlib.suppress(ProcessLookupError, PermissionError):
                os.killpg(child.pid, signal.SIGKILL)
        child.kill()
        child.wait()
        reader.join(limit)
        pipe.close()
        if master >= 0:
            os.close(master)
            os.close(slave)


def type_at_console(
    command: list[str], keys: list[tuple[float, bytes]]
) -> int:
    """Run ``command`` at a Windows pseudo-console, and type.

    What a terminal window does with a key: Ctrl+C typed here ends a console
    read, which the event that ``press_ctrl_c`` sends does not.

    Parameters
    ----------
    command : list of str
        The program and its arguments.
    keys : list of (float, bytes)
        What to type, each after so many seconds.

    Returns
    -------
    int
        The exit status, or -1 when it had to be ended, 8 s after the last key.
    """
    assert sys.platform == "win32"
    import ctypes
    import msvcrt
    from ctypes import wintypes

    k = ctypes.WinDLL("kernel32", use_last_error=True)
    size = ctypes.c_size_t()
    k.InitializeProcThreadAttributeList(None, 1, 0, ctypes.byref(size))
    attributes = ctypes.create_string_buffer(size.value)
    k.InitializeProcThreadAttributeList(attributes, 1, 0, ctypes.byref(size))

    class Startup(ctypes.Structure):  # STARTUPINFOEXW
        _fields_ = (
            ("cb", wintypes.DWORD),
            ("unused", ctypes.c_byte * 100),
            ("attributes", ctypes.c_void_p),
        )

    their_in, type_here = os.pipe()
    screen, their_out = os.pipe()
    console = wintypes.HANDLE()
    started = (wintypes.HANDLE * 3)()  # PROCESS_INFORMATION
    k.CreatePseudoConsole.argtypes = [
        wintypes._COORD,
        wintypes.HANDLE,
        wintypes.HANDLE,
        wintypes.DWORD,
        ctypes.POINTER(wintypes.HANDLE),
    ]
    assert not k.CreatePseudoConsole(
        wintypes._COORD(80, 24),
        msvcrt.get_osfhandle(their_in),
        msvcrt.get_osfhandle(their_out),
        0,
        ctypes.byref(console),
    )
    k.UpdateProcThreadAttribute.argtypes = [
        ctypes.c_void_p,
        wintypes.DWORD,
        ctypes.c_size_t,
        wintypes.HANDLE,
        ctypes.c_size_t,
        ctypes.c_void_p,
        ctypes.c_void_p,
    ]
    PSEUDOCONSOLE = 0x00020016
    assert k.UpdateProcThreadAttribute(
        attributes, 0, PSEUDOCONSOLE, console, 8, None, None
    )
    si = Startup(ctypes.sizeof(Startup))
    # No handle of ours: without this it writes to our standard output.
    USESTDHANDLES = 0x100
    ctypes.c_uint32.from_buffer(si, 60).value = USESTDHANDLES
    si.attributes = ctypes.addressof(attributes)
    EXTENDED_STARTUPINFO_PRESENT = 0x00080000
    # Whether Ctrl+C is ignored is inherited, and a test runner ignores it.
    k.SetConsoleCtrlHandler(None, False)
    assert k.CreateProcessW(
        None,
        ctypes.create_unicode_buffer(subprocess.list2cmdline(command)),
        None,
        None,
        False,
        EXTENDED_STARTUPINFO_PRESENT,
        None,
        None,
        ctypes.byref(si),
        started,
    ), ctypes.get_last_error()
    process = wintypes.HANDLE(started[0])
    # The console stops when nobody reads its screen.
    drain = threading.Thread(target=lambda: _read_all(screen), daemon=True)
    drain.start()
    for wait, key in keys:
        time.sleep(wait)
        os.write(type_here, key)
    status = wintypes.DWORD()
    ended = k.WaitForSingleObject(process, 8000) == 0
    if not ended:
        k.TerminateProcess(process, 1)
    k.GetExitCodeProcess(process, ctypes.byref(status))
    for end in (their_in, their_out, type_here):
        os.close(end)
    k.ClosePseudoConsole(console)
    drain.join(5)
    os.close(screen)
    k.CloseHandle(process)
    k.CloseHandle(wintypes.HANDLE(started[1]))
    return status.value if ended else -1


def _read_all(fd: int) -> None:
    """Read ``fd`` until its writer is gone."""
    with contextlib.suppress(OSError):
        while os.read(fd, 4096):
            pass


#: Closes the console window of the process in argv[1]. It leaves that
#: console before it does, or it would be ended along with it.
_CLOSE_WINDOW = """
import ctypes, sys
from ctypes import wintypes
k = ctypes.WinDLL("kernel32", use_last_error=True)
u = ctypes.WinDLL("user32", use_last_error=True)
k.GetConsoleWindow.restype = wintypes.HWND
u.PostMessageW.argtypes = [
    wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM
]
k.FreeConsole()
if not k.AttachConsole(int(sys.argv[1])):
    sys.exit(f"AttachConsole: {ctypes.get_last_error()}")
window = k.GetConsoleWindow()
k.FreeConsole()
WM_CLOSE = 0x0010
if not window or not u.PostMessageW(window, WM_CLOSE, 0, 0):
    sys.exit(f"window {window}, PostMessage: {ctypes.get_last_error()}")
"""


def close_window(pid: int) -> None:
    """Close the console of a child started with :func:`own_console`.

    It is what the window's X button does: every process on the console gets
    ``CTRL_CLOSE_EVENT``, and a few seconds to end.

    Parameters
    ----------
    pid : int
        The child.
    """
    subprocess.run(
        [sys.executable, "-c", _CLOSE_WINDOW, str(pid)],
        check=True,
        timeout=30,
    )


def posix_only(why: str) -> pytest.MarkDecorator:
    """Skip on Windows because the TEST needs something POSIX-only.

    Parameters
    ----------
    why : str
        The missing mechanism, said plainly (``"raises SIGUSR1"``). It is
        the skip reason a Windows log prints, next to doppler#1465.

    Returns
    -------
    pytest.MarkDecorator
        Usable on a test, a class, or as a module's ``pytestmark``.

    Examples
    --------
    >>> from doppler.tests._platform import posix_only
    >>> "doppler#1465" in posix_only("needs a tty").kwargs["reason"]
    True
    """
    return pytest.mark.skipif(
        WINDOWS, reason=f"POSIX-only: {why} (doppler#1465)"
    )


def skip_without_posix_shell(what: str) -> None:
    """Skip the running test, on Windows, as it is about to exec a shell gate.

    Called from a test module's own run-the-script helper rather than put on
    the module, so the tests in that file that never exec the script -- "does
    `make lint` reach the gate", the Python half of a gate -- still run.

    Why these are carve-outs rather than fixes: the scripts are doppler's lint
    gates, and their execution home is ``make lint`` on Linux CI. On Windows a
    bare ``bash`` resolves to ``C:\\Windows\\System32\\bash.exe``, the WSL
    launcher, ahead of PATH, and a ``.sh`` cannot be exec'd at all.

    Parameters
    ----------
    what : str
        The gate being exec'd, for the skip reason.
    """
    if WINDOWS:
        pytest.skip(
            f"POSIX-only: execs {what}, a bash gate whose home is make lint "
            "on Linux CI (doppler#1465)"
        )


def skip_module_posix_only(why: str) -> None:
    """Skip the calling test MODULE on Windows, for the reason ``why``.

    :func:`posix_only` for a module that IMPORTS what Windows lacks (``pty``,
    ``resource``): the import fails at collection, before any marker applies.
    Call it above that import.

    Parameters
    ----------
    why : str
        The missing mechanism, as for :func:`posix_only`.

    Examples
    --------
    >>> from doppler.tests._platform import skip_module_posix_only
    >>> skip_module_posix_only("needs a pty") if not WINDOWS else None
    """
    if WINDOWS:
        pytest.skip(
            f"POSIX-only: {why} (doppler#1465)", allow_module_level=True
        )

"""The TUI in a Windows pseudo-terminal: the cursor, and every way out.

Usage: windows-tui-terminal.py <ccsds415-tui.exe>

ConPTY passes on what a console window would show, and pyte keeps its state,
the cursor's visibility included. A thread reads, since a read has no time
limit; this one stops waiting 25 s after a start.

Last, the terminal is closed, during the run and on the last screen: the
program must be gone within 2 s. Windows itself ends one that is still there
5 s after the close event, so this goes red only for one that hangs for more
than 2 s.
"""

import ctypes as ct
import os
import queue
import sys
import threading
import time
from ctypes import wintypes as wt

import pyte
from winpty import PtyProcess

EXE = sys.argv[1]


def reader(p, q):
    try:
        while True:
            q.put(p.read(65536))
    except (EOFError, OSError):
        q.put(None)


bad = 0
for how, args, key, at, code, says in (
    ("q", "--seconds 30", "q", 5.0, 0, "stopped by the user at"),
    ("Ctrl-C", "--seconds 30", "\x03", 5.0, 0, "stopped by the user at"),
    ("the end", "--seconds 6 --unpaced", "q", 9.0, 0, "all checks passed"),
    ("an error", "--seconds 6 --out Q:\\no", "", 9.0, 1, "error: "),
):
    screen = pyte.Screen(80, 24)
    stream = pyte.Stream(screen)
    p = PtyProcess.spawn(f"{EXE} --carrier lo {args}", dimensions=(24, 80))
    got = queue.Queue()
    threading.Thread(target=reader, args=(p, got), daemon=True).start()
    t0, sent, text, seen, up = time.time(), False, "", [], []
    ended = 0.0
    while time.time() - t0 < 25 and not (ended and time.time() > ended + 1):
        if key and not sent and time.time() - t0 > at:
            up = list(screen.display)
            p.write(key)
            sent = True
        if not ended and not p.isalive():
            ended = time.time()
        try:
            d = got.get(timeout=0.1)
        except queue.Empty:
            continue
        if d is None:
            break
        if "\x1b[6n" in d:
            p.write("\x1b[1;1R")
        text += d
        stream.feed(d)
        if not sent and any("Signal" in x for x in screen.display):
            seen.append(pyte.modes.DECTCEM in screen.mode)
    alive = p.isalive()
    shown = pyte.modes.DECTCEM in screen.mode
    ok = (
        not alive
        and p.exitstatus == code
        and shown
        and says in text
        and (not key or (len(seen) > 1 and not any(seen[1:])))
    )
    bad += not ok
    print(
        f"{'ok' if ok else 'FAIL'}: {how}: exit {p.exitstatus}, "
        f"{'still running, ' if alive else ''}cursor shown in {sum(seen)} of "
        f"{len(seen)} reads with the display up, and after it: {shown}; "
        f"{'says' if says in text else 'does not say'} {says!r}; "
        f"{len(text)} characters",
        flush=True,
    )
    if how == "q" or not ok:
        print("\n".join(up), repr(text[-600:]), flush=True)

# A Windows Terminal tab closes its program with ClosePseudoConsole, and so
# does this. Asking a console's window to close shows nothing on a CI machine:
# there it is Windows Terminal's stand-in for one, which ignores WM_CLOSE, and
# a program that only sleeps stays up as well.
k = ct.WinDLL("kernel32", use_last_error=True)
k.CreatePseudoConsole.argtypes = [
    wt._COORD,
    wt.HANDLE,
    wt.HANDLE,
    wt.DWORD,
    ct.POINTER(wt.HANDLE),
]
k.ClosePseudoConsole.argtypes = [wt.HANDLE]
k.ClosePseudoConsole.restype = None
PSEUDOCONSOLE = 0x20016  # PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
EXTENDED = 0x80000  # EXTENDED_STARTUPINFO_PRESENT
USE_HANDLES = 0x100  # STARTF_USESTDHANDLES, of none: not this script's own


class StartupInfoEx(ct.Structure):
    """STARTUPINFOEXW."""

    _fields_ = (
        ("cb", wt.DWORD),
        ("names", wt.LPWSTR * 3),
        ("place", wt.DWORD * 7),
        ("flags", wt.DWORD),
        ("show", wt.WORD),
        ("reserved_size", wt.WORD),
        ("reserved", ct.c_void_p),
        ("std", wt.HANDLE * 3),
        ("attributes", ct.c_void_p),
    )


class ProcessInformation(ct.Structure):
    """PROCESS_INFORMATION."""

    _fields_ = (
        ("process", wt.HANDLE),
        ("thread", wt.HANDLE),
        ("ids", wt.DWORD * 2),
    )


def drain(pipe, keys, got):
    """Read the display, and answer the cursor's place when asked for it."""
    data, n = ct.create_string_buffer(65536), wt.DWORD()
    while k.ReadFile(pipe, data, len(data), ct.byref(n), None):
        got.append(data.raw[: n.value])
        if b"\x1b[6n" in got[-1]:
            k.WriteFile(keys, b"\x1b[1;1R", 6, ct.byref(wt.DWORD()), None)


def close_terminal(args, at):
    """Close the terminal ``at`` s after the start; (what is wrong, s)."""
    key_out, key_in, shown_out, shown_in, console = (
        wt.HANDLE() for _ in range(5)
    )
    k.CreatePipe(ct.byref(key_out), ct.byref(key_in), None, 0)
    k.CreatePipe(ct.byref(shown_out), ct.byref(shown_in), None, 0)
    if k.CreatePseudoConsole(
        wt._COORD(80, 24), key_out, shown_in, 0, ct.byref(console)
    ):
        return "no pseudo-console", 0.0
    size = ct.c_size_t()
    k.InitializeProcThreadAttributeList(None, 1, 0, ct.byref(size))
    attributes = ct.create_string_buffer(size.value)
    k.InitializeProcThreadAttributeList(attributes, 1, 0, ct.byref(size))
    k.UpdateProcThreadAttribute(
        attributes,
        0,
        ct.c_size_t(PSEUDOCONSOLE),
        console,
        ct.c_size_t(ct.sizeof(console)),
        None,
        None,
    )
    start, made = StartupInfoEx(), ProcessInformation()
    start.cb, start.flags = ct.sizeof(start), USE_HANDLES
    start.attributes = ct.addressof(attributes)
    if not k.CreateProcessW(
        None,
        ct.create_unicode_buffer(f"{EXE} --carrier lo {args}"),
        None,
        None,
        False,
        EXTENDED,
        None,
        None,
        ct.byref(start),
        ct.byref(made),
    ):
        return f"not started: error {ct.get_last_error()}", 0.0
    k.CloseHandle(key_out)
    k.CloseHandle(shown_in)
    got = []
    threading.Thread(
        target=drain, args=(shown_out, key_in, got), daemon=True
    ).start()
    time.sleep(at)
    if k.WaitForSingleObject(made.process, 0) == 0:
        return "it had ended before", 0.0
    if b"Signal" not in b"".join(got):
        return "its display was not up", 0.0
    t0 = time.time()
    # In a thread, since older Windows waits here for the program's end.
    threading.Thread(
        target=k.ClosePseudoConsole, args=(console,), daemon=True
    ).start()
    stays = k.WaitForSingleObject(made.process, 2000) != 0
    if stays:
        k.TerminateProcess(made.process, 1)
    return "still running" if stays else "", time.time() - t0


for how, args, at in (
    ("closed during the run", "--seconds 30", 5.0),
    ("closed on the last screen", "--seconds 6 --unpaced", 9.0),
):
    wrong, took = close_terminal(args, at)
    bad += bool(wrong)
    print(
        f"{'FAIL' if wrong else 'ok'}: {how}: "
        f"{wrong or 'gone'} after {took:.1f} s",
        flush=True,
    )
os._exit(bool(bad))

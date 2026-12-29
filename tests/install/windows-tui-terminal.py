"""The TUI in a Windows pseudo-terminal: the cursor, and every way out.

Usage: windows-tui-terminal.py <ccsds415-tui.exe>

ConPTY passes on what a console window would show, and pyte keeps its state,
the cursor's visibility included. A thread reads, since a read has no time
limit; this one stops waiting 25 s after a start.

Last, a console window of its own, closed as its X does: the program must not
stay behind.
"""

import os
import queue
import subprocess
import sys
import threading
import time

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
# In a process of its own, since one can be attached to only one console. It
# lets go of the one it has first: a venv's python.exe starts the real one,
# which gets a console although the first was started without.
CLOSE = """
import ctypes, sys
k, u = ctypes.windll.kernel32, ctypes.windll.user32
k.GetConsoleWindow.restype = ctypes.c_void_p
k.FreeConsole()
if not k.AttachConsole(int(sys.argv[1])):
    sys.exit(f"AttachConsole: error {k.GetLastError()}")
w = k.GetConsoleWindow()
k.FreeConsole()
if not w:
    sys.exit("the console has no window")
WM_CLOSE = 0x10
if not u.PostMessageW(ctypes.c_void_p(w), WM_CLOSE, None, None):
    sys.exit(f"PostMessage: error {k.GetLastError()}")
"""
for how, args, at in (
    ("closed during the run", "--seconds 30", 5.0),
    ("closed on the last screen", "--seconds 6 --unpaced", 9.0),
):
    c = subprocess.Popen(
        f"{EXE} --carrier lo {args}",
        creationflags=subprocess.CREATE_NEW_CONSOLE,
    )
    time.sleep(at)
    running = c.poll() is None
    closer = subprocess.run(
        [sys.executable, "-c", CLOSE, str(c.pid)],
        creationflags=subprocess.DETACHED_PROCESS,
        capture_output=True,
        text=True,
    )
    t0 = time.time()
    try:
        c.wait(timeout=15)
        end = f"gone after {time.time() - t0:.1f} s, exit {c.returncode:#x}"
    except subprocess.TimeoutExpired:
        end = "still running after 15 s"
        c.kill()
        bad += 1
    ok = running and closer.returncode == 0
    bad += not ok
    print(
        f"{'ok' if ok and 'gone' in end else 'FAIL'}: {how}: "
        f"{'' if running else 'it was not running; '}{end} "
        f"{closer.stderr.strip()}",
        flush=True,
    )
os._exit(bool(bad))

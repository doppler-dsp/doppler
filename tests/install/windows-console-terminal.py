"""`ccsds415 --console` in a Windows pseudo-terminal: its values and ends.
Then doppler-console, with both carriers.

Usage: windows-console-terminal.py <ccsds415.exe> <doppler-console.exe>

The console itself is tested in native/tests/console, a closed window
included. This asks whether a project built on the release's zip gets one that
works. ConPTY passes on what a console window would show, and pyte keeps its
state. A thread reads, since a read has no time limit; this one stops waiting
25 s after a start.
"""

import ctypes
import os
import queue
import sys
import threading
import time
from pathlib import Path

import pyte
from winpty import PtyProcess

EXE, CONSOLE = sys.argv[1:3]
VIEW = Path(EXE).parent / "carriers.view"

# A parent can have switched Ctrl+C off, as some CI runners do, and every
# program started from there has it off too.
ctypes.windll.kernel32.SetConsoleCtrlHandler(None, False)


def reader(p, q):
    try:
        while True:
            q.put(p.read(65536))
    except (EOFError, OSError):
        q.put(None)


bad = 0
ONE = [EXE, "--console", "--carrier", "lo", "--seconds"]
for how, command, key, at, says in (
    ("the end", [*ONE, "6"], "q", 9.0, "all checks passed"),
    ("q", [*ONE, "30"], "q", 5.0, "Stopped after"),
    ("Ctrl+C", [*ONE, "30"], "\x03", 5.0, "Stopped after"),
    ("both", [CONSOLE, str(VIEW)], "q", 9.0, "2.8GHz has ended."),
):
    screen = pyte.Screen(80, 24)
    stream = pyte.Stream(screen)
    p = PtyProcess.spawn(
        command,
        dimensions=(24, 80),
    )
    got = queue.Queue()
    threading.Thread(target=reader, args=(p, got), daemon=True).start()
    t0, sent, text, up = time.time(), False, "", []
    ended = 0.0
    while time.time() - t0 < 25 and not (ended and time.time() > ended + 1):
        if not sent and time.time() - t0 > at:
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
    alive = p.isalive()
    shown = pyte.modes.DECTCEM in screen.mode
    values = ("● yes", "dB-Hz", "MSa/s", "eb90", " octets")
    missing = [v for v in values if not any(v in row for row in up)]
    if how == "both":
        for name in ("2.2GHz", "2.8GHz"):
            log = (VIEW.parent / f"{name}.log").read_text("utf-8")
            row = any(name in r and "● yes" in r for r in up)
            missing += [] if row and "Stopped after" in log else [name]
    elif how != "the end":  # a whole frame needs the longer run
        missing = [] if any("Signal" in row for row in up) else ["Signal"]
    ok = not alive and p.exitstatus == 0 and shown and says in text
    ok = ok and not missing
    bad += not ok
    print(
        f"{'ok' if ok else 'FAIL'}: {how}: exit {p.exitstatus}, "
        f"{'still running, ' if alive else ''}the cursor is back: {shown}; "
        f"{'says' if says in text else 'does not say'} {says!r}; "
        f"missing on its screen: {missing or 'nothing'}",
        flush=True,
    )
    if how in ("the end", "both") or not ok:
        print("\n".join(up), repr(text[-600:]), flush=True)
os._exit(bool(bad))

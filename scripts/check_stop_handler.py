#!/usr/bin/env python3
r"""Gate: one place installs a handler for Ctrl+C and the other stop signals.

That place is ``native/src/dp_interrupt.c``. A program reaches it through
``dp_interrupt_on_signal()`` in C and C++, and ``Interrupt([...])`` in Python.
A second handler in the same process is wrong in one of two ways: it takes
the signal and a blocked wait never ends, or it is replaced in its turn and
never runs. And what an example does, a user copies.

So this refuses, in what ships or is shown to a user:

- ``signal()``, ``std::signal()`` and ``sigaction()`` for SIGINT, SIGTERM,
  SIGHUP, SIGQUIT, SIGBREAK, or a signal held in a variable;
- ``SetConsoleCtrlHandler()``;
- Python's ``signal.signal()`` and ``loop.add_signal_handler()``, likewise.

Read are the C, C++ and Python under :data:`TREES`, with the ``@code`` and
``>>>`` examples in their comments and docstrings, and the code fences of the
pages. Any other comment does not count. The one file allowed is named here,
and there is no list of exceptions.

Out of scope: tests, which have to install handlers to test against, and
``scripts/`` and ``native/validation/``, which do not ship. ``docs/c-api/``
is generated from the headers, which are read, and ``docs/dev/archive/`` is
a record.

>>> [n for n, _ in c_hits("signal (SIGINT, f); /* signal (SIGTERM, f) */")]
[1]
>>> c_hits('signal (SIGPIPE, SIG_IGN); the_signal (SIGINT); p ("signal (s)");')
[]
>>> [n for n, _ in python_hits("import signal\nsignal.signal(s, f)\n")]
[2]

Usage:  python3 scripts/check_stop_handler.py [--root DIR]
Exit 0 when there is no other handler, 1 when there is.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from _c_source import live_code

ROOT = Path(__file__).resolve().parent.parent

#: The one file that installs a handler.
OWNER = "native/src/dp_interrupt.c"

TREES = (
    "native/src",
    "native/inc",
    "native/examples",
    "src/doppler",
    "example-projects",
    "deploy",
    "docs",
    "README.md",
)
SKIP_TREES = ("docs/c-api/", "docs/dev/archive/")
SKIP_DIRS = {"tests", "build", "vendor", ".venv", "__pycache__"}

C_SUFFIXES = {".c", ".h", ".cc", ".cpp", ".hpp", ".cxx"}
PY_SUFFIXES = {".py", ".pyi"}

STOP = r"SIG(?:INT|TERM|HUP|QUIT|BREAK)\b"
#: A stop signal, or anything that is not another signal's own name.
WHICH = rf"(?:[\w.]*\b{STOP}|(?!\s*(?:\w+\.)*SIG[A-Z0-9]+\b)[^\s,)])"

C_CALL = re.compile(
    r"(?<![\w.>])(?:(?:signal|sigaction)[ \t]*\(\s*"
    # `void signal (int` declares; it calls nothing.
    rf"(?!(?:const\s+)?(?:int|void|struct|unsigned)\b){WHICH}"
    r"|SetConsoleCtrlHandler[ \t]*\()"
)

PY_CALL = re.compile(
    rf"(?:\bsignal\.signal|\.add_signal_handler)\s*\(\s*{WHICH}"
)
PY_BARE = re.compile(rf"(?<![\w.])signal[ \t]*\(\s*{WHICH}")
PY_IMPORTS_BARE = re.compile(
    r"^[ \t>.]*from[ \t]+signal[ \t]+import\b[^\n#]*\bsignal\b",
    re.MULTILINE,
)
# Strings first, so a `#` inside one opens no comment.
PY_LEXEME = re.compile(
    r"\"\"\".*?\"\"\"|'''.*?'''"
    r"|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'|#[^\n]*",
    re.DOTALL,
)
PROMPT = re.compile(r"^\s*(?:\*\s*)?(?:>>>|\.\.\.) ?(.*)$")

CODE = re.compile(r"[@\\]code\b[^\n]*\n(.*?)[@\\]endcode", re.DOTALL)
FENCE = re.compile(
    r"^(?P<in>[ \t]*)(?P<tick>`{3,})[ \t]*(?P<lang>\w+)[^\n]*\n"
    r"(?P<body>.*?)^(?P=in)(?P=tick)[ \t]*$",
    re.MULTILINE | re.DOTALL,
)

Hit = tuple[int, str]


def _blank(m: re.Match[str]) -> str:
    return re.sub(r"[^\n]", " ", m.group(0))


def _line(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def _found(code: str, text: str, *calls: re.Pattern[str]) -> list[Hit]:
    """Each call's line number, with the line as ``text`` has it."""
    lines = text.splitlines()
    out = []
    for call in calls:
        for m in call.finditer(code):
            n = _line(code, m.start())
            out.append((n, lines[n - 1].strip()))
    return out


def c_hits(text: str) -> list[Hit]:
    """The handlers C or C++ code installs, its ``@code`` blocks included."""
    code = live_code(text)
    hits = _found(code, text, C_CALL)
    for block in CODE.finditer(text):
        first = _line(text, block.start(1)) - 1
        body = re.sub(r"(?m)^[ \t]*\*(?!/) ?", "", block.group(1))
        read = python_hits if ">>>" in body else c_hits
        hits += [(first + n, line) for n, line in read(body)]
    return sorted(set(hits))


def python_hits(text: str) -> list[Hit]:
    """The handlers Python code installs, its ``>>>`` examples included."""
    calls = [PY_CALL] + [PY_BARE] * bool(PY_IMPORTS_BARE.search(text))
    hits = _found(PY_LEXEME.sub(_blank, text), text, *calls)
    # The examples, on their own lines: every other line becomes empty.
    shown = "\n".join(
        m[1] if (m := PROMPT.match(line)) else "" for line in text.split("\n")
    )
    hits += _found(PY_LEXEME.sub(_blank, shown), shown, *calls)
    return sorted(set(hits))


def page_hits(text: str) -> list[Hit]:
    """The handlers a page's C, C++ and Python fences install."""
    hits: list[Hit] = []
    for m in FENCE.finditer(text):
        lang, body = m["lang"].lower(), m["body"]
        if lang in {"c", "cpp", "c++", "cc"}:
            found = c_hits(body)
        elif lang in {"python", "py", "pycon"}:
            found = python_hits(body)
        else:
            continue
        first = _line(text, m.start("body")) - 1
        hits += [(first + n, line) for n, line in found]
    return hits


def files(root: Path) -> list[Path]:
    out = []
    for tree in TREES:
        top = root / tree
        for p in [top] if top.is_file() else sorted(top.rglob("*")):
            rel = p.relative_to(root)
            if (
                p.is_file()
                and rel.as_posix() != OWNER
                and not SKIP_DIRS.intersection(rel.parts)
                and not rel.as_posix().startswith(SKIP_TREES)
            ):
                out.append(p)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    root = ap.parse_args().root.resolve()

    n, bad = 0, 0
    for p in files(root):
        if p.suffix in C_SUFFIXES:
            read, use = c_hits, "dp_interrupt_on_signal()"
        elif p.suffix in PY_SUFFIXES:
            read, use = python_hits, "doppler.interrupt.Interrupt([...])"
        elif p.suffix == ".md":
            read = page_hits
            use = "dp_interrupt_on_signal(), or Interrupt([...]) in Python"
        else:
            continue
        n += 1
        for line, code in read(p.read_text(encoding="utf-8")):
            bad += 1
            print(
                f"{p.relative_to(root).as_posix()}:{line}: a stop handler of "
                f"its own: {code}\n"
                f"    call {use}: the one handler is {OWNER}'s"
            )
    if bad:
        print(
            f"stop-handler: {bad} handler(s) besides the one", file=sys.stderr
        )
        return 1
    if n == 0:
        print(f"stop-handler: nothing to read in {root}", file=sys.stderr)
        return 1
    print(f"stop-handler: OK ({n} files, one handler)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
r"""Gate: one place installs a handler for Ctrl+C and the other stop signals.

That place is ``native/src/dp_interrupt.c``. A program reaches it through
``dp_interrupt_on_signal()`` in C and C++, and ``Interrupt([...])`` in Python.
A second handler in the same process is wrong in one of two ways: it takes
the signal and a blocked wait never ends, or it is replaced in its turn and
never runs. And what an example does, a user copies.

So this refuses, in what ships or is shown to a user:

- in C and C++ every call of ``signal()``, ``sigaction()``, ``sigset()`` and
  ``bsd_signal()``, unless its first argument is the name of a signal in
  :data:`NO_STOP`; every call of ``sigwait()`` and its kind, ``signalfd()``
  and ``SetConsoleCtrlHandler()``;
- in Python every use of ``signal.signal``, ``add_signal_handler`` and
  ``sigwait``, by the same rule and under any name it was imported as, and of
  ``SetConsoleCtrlHandler``.

So a signal in a variable, a table or a macro is refused: only a name that
asks for no stop passes.

Read are the sources under :data:`TREES`, with the examples in their comments
and docstrings, and the code fences of the pages. Any other comment does not
count. The one file allowed is named here, and there is no list of exceptions.

What it cannot see: in C, a call through a pointer or a macro. ``signal`` is
also the name of many a sample buffer here, so only its call is refused.

Out of scope: tests, which have to install handlers to test against, and
``scripts/`` and ``native/validation/``, which do not ship. ``docs/c-api/``
is generated from the headers, which are read, and ``docs/dev/archive/`` is
a record.

>>> [n for n, _ in c_hits("signal (S[i], f); /* signal (SIGTERM, f) */")]
[1]
>>> c_hits('signal (SIGPIPE, SIG_IGN); the_signal (SIGINT); p ("signal (s)");')
[]
>>> python_hits("import signal as sg\nsg.signal(S[0], f)\n")
[(2, 'sg.signal(S[0], f)')]
>>> python_hits("import signal\nsignal.signal(signal.SIGCHLD, f)\n")
[]

Usage:  python3 scripts/check_stop_handler.py [--root DIR]
Exit 0 when there is no other handler, 1 when there is.
"""

from __future__ import annotations

import argparse
import ast
import re
import sys
import textwrap
from pathlib import Path

from _c_source import live_code

ROOT = Path(__file__).resolve().parent.parent

#: The one file that installs a handler.
OWNER = "native/src/dp_interrupt.c"

TREES = (
    "native",
    "src",
    "examples",
    "example-projects",
    "deploy",
    "docs",
    "changelog.d",
)
SKIP_TREES = ("docs/c-api/", "docs/dev/archive/", "native/validation/")
SKIP_DIRS = {"tests", "build", "vendor", ".venv", "__pycache__"}

C_SUFFIXES = {".c", ".h", ".cc", ".cpp", ".cxx", ".hh", ".hpp", ".hxx"}
C_SUFFIXES |= {".inc", ".ipp"}
PY_SUFFIXES = {".py", ".pyi"}
C_FENCES = {"c", "cc", "cpp", "cxx", "c++", "h", "hpp"}
PY_FENCES = {"python", "python3", "py", "py3", "pycon", "ipython"}

#: The signals that ask for no stop. Any other first argument is refused.
NO_STOP = {"SIGPIPE", "SIGCHLD", "SIGALRM"}

# `(signal) (` calls it too, and the `(` may be on the next line.
C_CALL = re.compile(
    r"(?<![\w.>])(?:"
    r"(?:signal|sigaction|sigset|bsd_signal)\s*(?:\)\s*)?\(\s*(?P<which>[^,)]*)"
    r"|(?:sigwait|sigwaitinfo|sigtimedwait|signalfd|SetConsoleCtrlHandler)"
    r"\s*(?:\)\s*)?\()"
)
# `void signal (int sig` declares one; `signal (int (SIGINT)` does not.
C_DECLARES = re.compile(
    r"(?:const\s+)?(?:int|void|struct|unsigned)\b(?!\s*\()"
)

PY_BY_NUMBER = {"signal", "add_signal_handler"}
PY_ANY = {"sigwait", "sigwaitinfo", "sigtimedwait", "SetConsoleCtrlHandler"}
# For an example that is no whole program and does not parse.
PY_CALL = re.compile(
    r"\b(?:(?:signal|add_signal_handler)\s*\(\s*(?P<which>[^,)]*)"
    r"|(?:sigwait|sigwaitinfo|sigtimedwait|SetConsoleCtrlHandler)\s*\()"
)
# Strings first, so a `#` inside one opens no comment.
PY_LEXEME = re.compile(
    r"\"\"\".*?\"\"\"|'''.*?'''"
    r"|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'|#[^\n]*",
    re.DOTALL,
)
PROMPT = re.compile(r"^\s*(?:>>>|\.\.\.) ?(.*)$")

#: What opens a line of a comment: ` * `, `/// `, `//! `, `/** `.
GUTTER = re.compile(r"(?m)^[ \t]*(?:///?<?|//!<?|/\*[*!]|\*(?!/))[ \t]?")
CODE = re.compile(
    r"[@\\](code|verbatim)\b(?P<info>[^\n]*)\n(?P<body>.*?)[@\\]end\1",
    re.DOTALL,
)
FENCE = re.compile(
    r"^(?P<in>[ \t]*)(?P<tick>`{3,}|~{3,})(?P<info>[^\n`]*)\n"
    r"(?P<body>.*?)^(?P=in)(?P=tick)[ \t]*$",
    re.MULTILINE | re.DOTALL,
)

Hit = tuple[int, str]


def _blank(m: re.Match[str]) -> str:
    return re.sub(r"[^\n]", " ", m.group(0))


def _line(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def _asks_no_stop(which: str) -> bool:
    return re.split(r"::|\.", which.strip())[-1] in NO_STOP


def _found(call: re.Pattern[str], code: str, text: str) -> list[Hit]:
    """Each refused call's line number, with the line as ``text`` has it."""
    lines = text.splitlines()
    out = []
    for m in call.finditer(code):
        which = m["which"]
        if which is not None and (
            _asks_no_stop(which) or C_DECLARES.match(which)
        ):
            continue
        n = _line(code, m.start())
        out.append((n, lines[n - 1].strip()))
    return out


def c_hits(text: str) -> list[Hit]:
    """The handlers C or C++ code installs, its comments' examples included."""
    hits = _found(C_CALL, live_code(text), text)
    shown = GUTTER.sub("", text)
    if shown != text:
        hits += page_hits(shown)
        for block in CODE.finditer(shown):
            first = _line(shown, block.start("body")) - 1
            py = "py" in block["info"] or ">>>" in block["body"]
            read = python_hits if py else c_hits
            hits += [(first + n, line) for n, line in read(block["body"])]
    return sorted(set(hits))


class _Uses(ast.NodeVisitor):
    """The lines that take a stop signal, whatever name it was given."""

    def __init__(self) -> None:
        self.modules = {"signal"}  # a part of a page may not import it
        self.names: dict[str, str] = {}
        self.lines: set[int] = set()

    def visit_Import(self, node: ast.Import) -> None:
        self.modules |= {
            a.asname or a.name for a in node.names if a.name == "signal"
        }

    def visit_ImportFrom(self, node: ast.ImportFrom) -> None:
        if node.module == "signal":
            for a in node.names:
                every = PY_ANY | PY_BY_NUMBER if a.name == "*" else {a.name}
                self.names |= {a.asname or n: n for n in every}

    def _takes(self, node: ast.expr) -> str:
        if isinstance(node, ast.Name):
            return self.names.get(node.id, "")
        if not isinstance(node, ast.Attribute):
            return ""
        if node.attr == "signal" and not (
            isinstance(node.value, ast.Name) and node.value.id in self.modules
        ):
            return ""  # an object's own `.signal`
        return node.attr

    def visit_Call(self, node: ast.Call) -> None:
        by_number = self._takes(node.func) in PY_BY_NUMBER
        if (
            by_number
            and node.args
            and _asks_no_stop(ast.unparse(node.args[0]))
        ):
            for child in [*node.args, *node.keywords]:
                self.visit(child)
        else:
            self.generic_visit(node)

    def generic_visit(self, node: ast.AST) -> None:
        if isinstance(node, ast.expr) and self._takes(node) in (
            PY_ANY | PY_BY_NUMBER
        ):
            self.lines.add(node.end_lineno or node.lineno)
        super().generic_visit(node)


def _python(code: str) -> list[Hit]:
    try:
        tree = ast.parse(code)
    except SyntaxError:
        return _found(PY_CALL, PY_LEXEME.sub(_blank, code), code)
    uses = _Uses()
    uses.visit(tree)
    lines = code.splitlines()
    return [(n, lines[n - 1].strip()) for n in uses.lines]


def python_hits(text: str) -> list[Hit]:
    """The handlers Python code installs, its docstrings' examples included."""
    # The prompts, on their own lines: every other line becomes empty.
    shown = "\n".join(
        m[1] if (m := PROMPT.match(line)) else "" for line in text.split("\n")
    )
    hits = _python(shown) + page_hits(text)
    if not text.lstrip().startswith(">>>"):
        hits += _python(textwrap.dedent(text))
    return sorted(set(hits))


def page_hits(text: str) -> list[Hit]:
    """The handlers a page's C, C++ and Python fences install."""
    hits: list[Hit] = []
    for m in FENCE.finditer(text):
        lang = re.match(r"[\s{.]*([\w+]*)", m["info"])
        name, body = (lang[1].lower() if lang else ""), m["body"]
        found: list[Hit] = []
        if name in C_FENCES or not name:
            found += c_hits(body)
        if name in PY_FENCES or not name:
            found += python_hits(body)
        first = _line(text, m.start("body")) - 1
        hits += [(first + n, line) for n, line in found]
    return sorted(set(hits))


def files(root: Path) -> list[Path]:
    out = []
    for found in [
        sorted(root.glob("*.md")),
        *(sorted((root / tree).rglob("*")) for tree in TREES),
    ]:
        for p in found:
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

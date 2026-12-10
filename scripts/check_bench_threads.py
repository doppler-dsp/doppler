#!/usr/bin/env python3
"""Gate: a benchmark that can run more than one thread declares it.

A row that runs more than one thread names it in its params,
``threads=<N|all>`` (``push[...,threads=4]``,
``delay_doppler_256x4096[threads=all]``), and no other way. A row that
names none runs one. ``make bench-ab PARALLEL=1`` pins each pass to one
CPU, so a threaded row there times contention rather than the change; it
finds such a row by that spelling alone (#3671). Before this gate,
correlator spelled it ``_t8``, the delay-Doppler map ``_all`` (which in
``batch_64x512_h48_all_1t`` means all frames instead), and the ring
buffer's producer thread not at all.

What is scanned: ``native/benchmarks/**/*.{c,h}`` and
``src/doppler/*/benchmarks/**/*.py``, with comments and string literals
read apart from the code. A C source that records no row (no
``jm_bench_add*`` or ``dp_bench_record`` call; ``bench_stream.c`` prints
its own TSV) has none to declare. A source CAN run threads when its code:

- starts one: ``dp_thread_create``, ``pthread_create``, ``CreateThread``
  or ``_beginthreadex`` in C; ``threading.Thread``, ``Thread`` or a
  ``ThreadPoolExecutor``/``ProcessPoolExecutor`` in Python; or
- names a thread count (an identifier containing ``threads``: a field, a
  variable, a parameter, a keyword or a ``*_set_threads`` call) other than
  as the literal 1 (``set_threads (rx, 1)``, ``nthreads=1``,
  ``.threads = 1``). ``0`` means every core, so it counts.

Such a source must record at least one row spelled ``threads=`` (a string
literal holding it). Every ``threads=`` in such a literal must be the one
param `THREADS_PARAM` reads -- after ``[``, ``,`` or pytest's ``-``, a
count, ``all`` or a format (a printf ``%d`` in C, an f-string field in
Python), then ``]``, ``,`` or ``-`` -- so a
misspelling such as ``[air, threads=4]`` is refused too. bench_ab.py
imports `THREADS_PARAM` from here, so what this gate accepts and what
bench-ab reads are one regex. No allowlist.

What it cannot see: a NEW threaded row added to a source that already
declares one, since the check is per file. That gap is #3672, with a
per-row check from ``dp_thread_create``'s spawn count as its fix.

Usage:  python3 scripts/check_bench_threads.py
Exit 0 when every threaded benchmark declares its rows.
"""

from __future__ import annotations

import ast
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

#: (directory glob under the root, file suffixes) -- the benchmark sources.
SCAN = (
    ("native/benchmarks", (".c", ".h")),
    ("src/doppler/*/benchmarks", (".py",)),
)

#: A call that starts a thread, in C code with comments and strings removed.
C_START = re.compile(
    r"\b(dp_thread_create|pthread_create|CreateThread|_beginthreadex)\s*\("
)

#: A call that records a row: a C source without one writes no rows
#: (bench_stream.c prints its own TSV), so it has none to declare.
C_RECORDS = re.compile(r"\b(jm_bench_add\w*|dp_bench_record)\s*\(")

#: Every identifier that names a thread count.
COUNT_NAME = re.compile(r"\b\w*threads\w*\b")

#: The forms that pass exactly one thread: `set_threads (x, 1)` and
#: `threads = 1` (a field, a variable or a designated initializer).
C_ONE = re.compile(
    r"\b\w*set_threads\s*\([^,()]*,\s*1\s*\)|\b\w*threads\s*=\s*1\b(?!\.)"
)

#: A declaration in a row name, and the values it may take. In C a row's
#: params are the bracketed part of its name, so a printf's "threads=%d" is
#: not one; in Python they are a parametrize ``ids=``/``id=`` string, so a
#: docstring's "(nthreads=0)" is not one.
C_DECLARED = re.compile(r"\[[^\]]*\bthreads=")
DECLARED = re.compile(r"\bthreads=")


def _threads_param(count: str) -> re.Pattern[str]:
    """``threads=<count>`` as one param of a row name's bracketed part."""
    return re.compile(rf"(?<=[\[,-])threads=({count})(?=[\],-])")


#: The one spelling a row declares its thread count in (#3671), as the
#: rendered row name carries it: one param, after ``[`` or ``,`` (or ``-``,
#: which pytest puts between two parametrize ids), then ``]``, ``,`` or
#: ``-``. bench_ab.py reads a row's count with this regex, and the gate
#: holds every declaration to it, so the two cannot disagree.
THREADS_PARAM = _threads_param(r"\d+|all")

#: The same param as a C literal may spell it, the count a printf format.
C_THREADS_PARAM = _threads_param(r"\d+|all|%[a-z]*[dius]")

#: A bare f-string field (``{n}``) as `_py_strings` reads it: a NUL, which
#: no benchmark id holds, so a plain ``"threads={n}"`` (its ``f``
#: forgotten) or ``"threads=%d"`` is never mistaken for one. Those render
#: unformatted, and `THREADS_PARAM` would read the row as one thread. A
#: source literal can hold a NUL (``"threads=\x00"``), and the gate would
#: take it; no benchmark writes one.
F_FIELD = "\x00"

#: A field with a conversion or a format spec (``{n!r}``, ``{n:.1f}``):
#: it can render other than a count (``'all'``, ``4.0``), which
#: `THREADS_PARAM` reads as one thread, so `PY_THREADS_PARAM` refuses it.
F_SPEC = "\x01"

#: The param as a Python id may spell it: a count, ``all``, or the count as
#: a bare f-string field, the one format the gate can see renders a count.
PY_THREADS_PARAM = _threads_param(rf"\d+|all|{F_FIELD}")


def _field(v: ast.FormattedValue) -> str:
    """`F_FIELD` for a bare field, `F_SPEC` for one with a conversion or a
    format spec."""
    bare = v.conversion == -1 and v.format_spec is None
    return F_FIELD if bare else F_SPEC


def _py_strings(node: ast.AST):
    """Every string literal under ``node``, an f-string as one string with
    each field read as `F_FIELD` or `F_SPEC` (see `_field`)."""
    if isinstance(node, ast.JoinedStr):
        yield "".join(
            v.value if isinstance(v, ast.Constant) else _field(v)
            for v in node.values
        )
    elif isinstance(node, ast.Constant) and isinstance(node.value, str):
        yield node.value
    else:
        for child in ast.iter_child_nodes(node):
            yield from _py_strings(child)


#: Python callables that start a thread.
PY_START = {"Thread", "ThreadPoolExecutor", "ProcessPoolExecutor"}


def _split_c(text: str) -> tuple[str, list[str]]:
    """(code with comments and literals blanked, the string literals).

    A character literal is blanked like a string; a string's escapes are
    kept inside it, so ``"a\\"b"`` is one literal.
    """
    code, strings, i, n = [], [], 0, len(text)
    while i < n:
        two = text[i : i + 2]
        if two == "/*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            code.append(" ")
            i = j
        elif two == "//":
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text[i] in "\"'":
            q, j = text[i], i + 1
            while j < n and text[j] != q:
                j += 2 if text[j] == "\\" else 1
            if q == '"':
                strings.append(text[i + 1 : j])
            code.append(" ")
            i = j + 1
        else:
            code.append(text[i])
            i += 1
    return "".join(code), strings


def _c_problem(text: str) -> str | None:
    code, strings = _split_c(text)
    if not C_RECORDS.search(code):
        return None
    starts = bool(C_START.search(code))
    counted = bool(COUNT_NAME.search(C_ONE.sub(" ", code)))
    return _verdict(
        starts or counted,
        [s for s in strings if C_DECLARED.search(s)],
        C_THREADS_PARAM,
        "threads=<N|all> or its count as a printf format",
    )


def _is_one(node: ast.AST) -> bool:
    return isinstance(node, ast.Constant) and node.value == 1


def _py_problem(text: str) -> str | None:
    tree = ast.parse(text)
    ids = [
        text
        for n in ast.walk(tree)
        if isinstance(n, ast.keyword) and n.arg in ("ids", "id")
        for text in _py_strings(n.value)
    ]
    runs = False
    for n in ast.walk(tree):
        if isinstance(n, ast.Call):
            f = n.func
            name = (
                f.attr
                if isinstance(f, ast.Attribute)
                else getattr(f, "id", "")
            )
            if name in PY_START:
                runs = True
            for kw in n.keywords:
                if kw.arg and "threads" in kw.arg and not _is_one(kw.value):
                    runs = True
            if "set_threads" in name and not (
                len(n.args) == 1 and _is_one(n.args[0])
            ):
                runs = True
        elif isinstance(n, ast.arg) and "threads" in n.arg:
            runs = True
        elif isinstance(n, (ast.Name, ast.Attribute)):
            ident = n.id if isinstance(n, ast.Name) else n.attr
            if "threads" in ident and "set_threads" not in ident:
                runs = True
    # pytest renders an id inside the brackets of the test's name, so it is
    # checked as that name would read it.
    return _verdict(
        runs,
        [f"[{s}]" for s in ids if DECLARED.search(s)],
        PY_THREADS_PARAM,
        'threads=<N|all>, or an f-string such as f"threads={n}"',
    )


def _verdict(
    runs: bool, decls: list[str], param: re.Pattern[str], spelling: str
) -> str | None:
    """Why a source fails, or None: it runs threads and declares no row,
    or it spells a declaration other than as ``param`` reads it. ``decls``
    are the row names (or bracketed ids) that hold ``threads=``;
    ``spelling`` is what the refusal tells the author to write."""
    for s in decls:
        for m in DECLARED.finditer(s):
            if not param.match(s, m.start()):
                shown = s.replace(F_FIELD, "{...}").replace(
                    F_SPEC, "{...!/:...}"
                )
                return (
                    f"`{shown}` spells threads= other than as one param: "
                    f"write {spelling}, after [ , or - and before ] , or -"
                )
    if runs and not decls:
        return (
            "can run more than one thread and records no row spelled "
            "threads=<N|all>"
        )
    return None


def find_undeclared_threads(root: str | Path) -> list[str]:
    """Every benchmark source under ``root`` the gate refuses.

    Parameters
    ----------
    root : str or Path
        The top of a doppler tree. Nothing else is read: no git, no
        configuration.

    Returns
    -------
    list of str
        ``"relpath: why"`` per refused source, the path relative to
        ``root`` with ``/`` separators, sorted. Empty when the tree is
        clean.

    Examples
    --------
    >>> import tempfile
    >>> d = Path(tempfile.mkdtemp())
    >>> (d / "native/benchmarks/x").mkdir(parents=True)
    >>> src = d / "native/benchmarks/x/bench_x.c"
    >>> start = "dp_thread_create (&t, f, 0);\\n"
    >>> row = 'jm_bench_add (b, "push[n=4]", t, 5, 1);\\n'
    >>> _ = src.write_text(start + row)
    >>> find_undeclared_threads(d)[0].split(":")[0]
    'native/benchmarks/x/bench_x.c'
    >>> _ = src.write_text(start + row.replace("n=4", "n=4,threads=2"))
    >>> find_undeclared_threads(d)
    []
    """
    root = Path(root)
    found: list[str] = []
    for pattern, suffixes in SCAN:
        for top in sorted(root.glob(pattern)):
            for path in sorted(top.rglob("*")):
                if path.suffix not in suffixes or not path.is_file():
                    continue
                text = path.read_text(encoding="utf-8", errors="replace")
                why = (
                    _py_problem(text)
                    if path.suffix == ".py"
                    else _c_problem(text)
                )
                if why:
                    found.append(f"{path.relative_to(root).as_posix()}: {why}")
    return sorted(found)


def main() -> int:
    found = find_undeclared_threads(ROOT)
    if not found:
        print("bench-threads: every threaded benchmark declares its rows")
        return 0
    print("bench-threads: a benchmark can run threads it does not declare --")
    for where in found:
        print(f"  {where}")
    print(
        "  Name a row that runs more than one thread in its params,\n"
        "  threads=<N|all>, so bench-ab PARALLEL=1 leaves it unpaired; a\n"
        "  renamed row gets its line in benchmarks/renames.toml (#3671)."
    )
    return 1


if __name__ == "__main__":
    sys.exit(main())

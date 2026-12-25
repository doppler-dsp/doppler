"""Find numpy conversions that change nothing, while the code runs.

A doppler call returns an array that already has its type. Wrapping the
result in ``np.asarray(x, dtype)`` or ``.astype(dtype)`` does nothing, and it
tells a reader that the result cannot be used as it is (doppler#4116).

Whether a conversion does nothing depends on the array that reaches it, which
only a run can say. The example gate and the doc-snippet gate already run
every example and every fence, so they run them through here rather than a
second time.

`Conversions.compile` rewrites each ``np.asarray(x, ...)``,
``np.ascontiguousarray(x, ...)`` and ``x.astype(...)`` in a source to a call
that does the same and records what it was given. `Conversions.idle` then
lists the ones where **every** array that came through already had the type
asked for. A conversion that changed the type even once, or was given a
scalar or a list, is a real one and is not listed. Neither is one the run
never reached.

Run as a script, it stands in for ``python EXAMPLE``::

    python _conversions.py EXAMPLE

The example runs as ``__main__``, with its own ``argv`` and import path, and
a failing exit code is kept. When the example ends well and has an idle
conversion, they are printed and the exit code is 1.
"""

from __future__ import annotations

import ast
import sys
import types
from pathlib import Path
from typing import Any

import numpy as np

#: The name a rewritten call goes through, in the namespace that runs it.
HOOK = "__conversion__"

ADVICE = "use the array as it was returned, it already has this type"

_FUNCTIONS = ("asarray", "ascontiguousarray")

#: A call: its file, its line, and the line and column it ends at.
Where = tuple[str, int, int, int]


class _Rewrite(ast.NodeTransformer):
    """``f(x, ...)`` becomes ``HOOK(where, x, f, ...)``.

    ``where`` is the file, the line, and where the call ends. Two calls on
    one line, or in one chain, never end at the same place.
    """

    def __init__(self, source: str, filename: str) -> None:
        self.source = source
        self.filename = filename
        #: Each call's own text, its first line, by ``where``.
        self.calls: dict[Where, str] = {}

    def visit_Call(self, node: ast.Call) -> ast.AST:
        self.generic_visit(node)
        func = node.func
        if not isinstance(func, ast.Attribute):
            return node
        target: ast.expr
        if func.attr in _FUNCTIONS and node.args:
            array, target, rest = node.args[0], func, node.args[1:]
        elif func.attr == "astype":
            array, target, rest = func.value, ast.Constant(None), node.args
        else:
            return node
        end = (node.end_lineno or 0, node.end_col_offset or 0)
        where = (self.filename, node.lineno, *end)
        text = ast.get_source_segment(self.source, node) or ""
        self.calls[where] = text.partition("\n")[0]
        call = ast.Call(
            ast.Name(HOOK, ast.Load()),
            [ast.Constant(where), array, target, *rest],
            node.keywords,
        )
        return ast.fix_missing_locations(ast.copy_location(call, node))


class Conversions:
    """What each conversion in a set of sources was given.

    Put the instance in the namespace the code runs in, under `HOOK`. One
    instance serves a whole page: a function that one fence defines and
    another calls is judged on every call.
    """

    def __init__(self) -> None:
        self._calls: dict[Where, str] = {}
        self._idle: dict[Where, bool] = {}

    def compile(self, source: str, filename: str) -> types.CodeType:
        """`source` compiled with its conversions recorded."""
        rewrite = _Rewrite(source, filename)
        tree = rewrite.visit(ast.parse(source, filename))
        self._calls.update(rewrite.calls)
        code: types.CodeType = compile(
            tree, filename, "exec", dont_inherit=True
        )
        return code

    def __call__(
        self,
        where: Where,
        x: Any,
        func: Any,
        *args: Any,
        **kw: Any,
    ) -> Any:
        out = x.astype(*args, **kw) if func is None else func(x, *args, **kw)
        idle = isinstance(x, np.ndarray) and x.dtype == out.dtype
        if getattr(func, "__name__", "") == "ascontiguousarray":
            idle = idle and x.flags.c_contiguous
        self._idle[where] = self._idle.get(where, True) and idle
        return out

    def idle(self) -> list[str]:
        """The conversions that never changed anything, one text each."""
        return [
            f"{where[0]}:{where[1]}: {self._calls[where]}"
            for where, idle in sorted(self._idle.items())
            if idle
        ]


def _main(script: str) -> int:
    seen = Conversions()
    code = seen.compile(Path(script).read_text(encoding="utf-8"), script)
    # A module of its own, so a name the example forgot to import is not
    # found among this file's.
    main = types.ModuleType("__main__")
    main.__file__ = script
    setattr(main, HOOK, seen)
    sys.modules["__main__"] = main
    sys.argv = [script]
    sys.path[0] = str(Path(script).resolve().parent)
    try:
        exec(code, main.__dict__)
    except SystemExit as end:
        if end.code not in (None, 0):
            raise
    found = seen.idle()
    if found:
        print(f"{ADVICE}:", *found, sep="\n", file=sys.stderr)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(_main(sys.argv[1]))

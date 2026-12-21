#!/usr/bin/env python3
"""Every validation report has its limits asserted by a test.

A report under ``tests/validation/<object>/`` ends in a Limits section:
"Claims a caller may rely on. A failure here is a regression." That is only
true if a test builds the report and asserts them. ``make validate-check``
does not: it compares the committed ``results.md`` with a fresh render, so a
limit that fails in both is up to date. The test is the module's own
``test_validation_limits.py``, written by hand, and nothing required one:
the matrix DFT rendered a report and passed every gate with none (#3798).

For every ``validate.py`` under a ``tests/validation/`` directory, the
``test_validation_limits.py`` in that ``tests/`` directory must

1. exist;
2. list that validator's module in ``OBJECTS``, or build ``OBJECTS`` with a
   function of its own that globs ``validation/*``. A second report added
   beside a tested one is the case a check for the file alone would miss;
3. run all of them: a fixture whose ``params`` is the whole of ``OBJECTS``,
   ``sorted(OBJECTS)`` or ``list(OBJECTS)``, that calls
   ``OBJECTS[...].build(write=False)``;
4. assert them: a ``test_*`` function asserts on the report's
   ``failures()``, directly or through a name assigned from it.

A known limit: an assert through a helper function that calls
``failures()`` (``assert not gaps(report)``) reads as a gap. No limits
test in the tree is written that way.

It reads the source with ``ast`` and imports nothing, so it needs no built
extension and runs in ``make lint``. It therefore proves the test is
written, not that it passes; ``make test-python`` runs it.

Reports are found by walking the tree, so a new one is held the moment its
folder exists, and finding none is a failure: a gate that matches nothing
would otherwise report a clean tree. There is no exemption list. Every
report had its test when this was written, so nothing needs one.

Usage
-----
::

    python3 scripts/check_limits_tests.py           # exit 1 on a gap
    python3 scripts/check_limits_tests.py --root D  # check another tree
"""

from __future__ import annotations

import argparse
import ast
import sys
from pathlib import Path

NAME = "limits-tests-check"
TEST = "test_validation_limits.py"

_FUNCTIONS = (ast.FunctionDef, ast.AsyncFunctionDef)


def validators(root: Path) -> list[Path]:
    """Every ``validate.py`` of a report under ``root``, sorted."""
    return sorted(
        p
        for p in (root / "src").rglob("tests/validation/*/validate.py")
        if p.is_file()
    )


def dotted(path: Path, root: Path) -> str:
    """The module name a validator is imported by."""
    rel = path.relative_to(root / "src").with_suffix("")
    return ".".join(rel.parts)


def _calls(node: ast.AST, method: str) -> list[ast.Call]:
    """Every ``<something>.method(...)`` call inside ``node``."""
    return [
        n
        for n in ast.walk(node)
        if isinstance(n, ast.Call)
        and isinstance(n.func, ast.Attribute)
        and n.func.attr == method
    ]


def _is_objects(node: ast.AST) -> bool:
    return isinstance(node, ast.Name) and node.id == "OBJECTS"


def _objects(tree: ast.Module) -> ast.expr | None:
    """The value the module assigns to ``OBJECTS``, or None."""
    value = None
    for node in tree.body:
        if (
            isinstance(node, ast.Assign)
            and any(_is_objects(t) for t in node.targets)
        ) or (isinstance(node, ast.AnnAssign) and _is_objects(node.target)):
            value = node.value
    return value


def _discovers(tree: ast.Module, value: ast.expr) -> bool:
    """Is ``OBJECTS`` a call of a local function globbing ``validation/*``?"""
    if not (isinstance(value, ast.Call) and isinstance(value.func, ast.Name)):
        return False
    for node in tree.body:
        if isinstance(node, _FUNCTIONS) and node.name == value.func.id:
            return any(
                isinstance(a, ast.Constant)
                and str(a.value).rstrip("/") == "validation/*"
                for c in _calls(node, "glob")
                for a in c.args
            )
    return False


def _listed(tree: ast.Module, value: ast.expr) -> set[str]:
    """The modules a literal ``OBJECTS`` dict holds, by dotted name."""
    names = {
        alias.asname or alias.name: f"{node.module}.{alias.name}"
        for node in tree.body
        if isinstance(node, ast.ImportFrom)
        for alias in node.names
    }
    if not isinstance(value, ast.Dict):
        return set()
    return {
        names[v.id]
        for v in value.values
        if isinstance(v, ast.Name) and v.id in names
    }


def _whole(node: ast.expr) -> bool:
    """``OBJECTS``, ``sorted(OBJECTS)`` or ``list(OBJECTS)``: all of it."""
    if (
        isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
        and node.func.id in ("sorted", "list")
        and len(node.args) == 1
    ):
        node = node.args[0]
    return _is_objects(node)


def _builds(tree: ast.Module) -> bool:
    """Does a fixture over all of ``OBJECTS`` build each, writing nothing?"""
    for node in tree.body:
        if not isinstance(node, _FUNCTIONS):
            continue
        whole = any(
            k.arg == "params" and _whole(k.value)
            for d in node.decorator_list
            if isinstance(d, ast.Call)
            for k in d.keywords
        )
        built = any(
            isinstance(c.func, ast.Attribute)
            and isinstance(c.func.value, ast.Subscript)
            and _is_objects(c.func.value.value)
            and any(
                k.arg == "write"
                and isinstance(k.value, ast.Constant)
                and k.value.value is False
                for k in c.keywords
            )
            for c in _calls(node, "build")
        )
        if whole and built:
            return True
    return False


def _asserts(tree: ast.Module) -> bool:
    """Does a ``test_*`` function assert on ``failures()``?

    Directly, or through a name assigned from it, as every test here does.
    """
    for node in tree.body:
        if not (
            isinstance(node, _FUNCTIONS) and node.name.startswith("test_")
        ):
            continue
        held = {
            t.id
            for n in ast.walk(node)
            if isinstance(n, ast.Assign) and _calls(n.value, "failures")
            for t in n.targets
            if isinstance(t, ast.Name)
        }
        for n in ast.walk(node):
            if isinstance(n, ast.Assert) and (
                _calls(n.test, "failures")
                or any(
                    isinstance(m, ast.Name) and m.id in held
                    for m in ast.walk(n.test)
                )
            ):
                return True
    return False


def check(root: Path) -> tuple[list[str], int, int]:
    """The gaps under ``root``, and how many reports and tests were read."""
    found = validators(root)
    by_test: dict[Path, list[Path]] = {}
    for v in found:
        by_test.setdefault(v.parents[2] / TEST, []).append(v)
    bad: list[str] = []
    for test, reports in sorted(by_test.items()):
        # `/` on every OS: a finding names the same file wherever it ran.
        rel = test.relative_to(root).as_posix()
        if not test.is_file():
            bad += [
                f"{v.relative_to(root).as_posix()}: no test asserts its "
                f"limits; "
                f"write {rel}"
                for v in reports
            ]
            continue
        try:
            tree = ast.parse(test.read_text(encoding="utf-8"))
        except SyntaxError as e:
            bad.append(f"{rel}: cannot be parsed: {e}")
            continue
        value = _objects(tree)
        if value is None:
            bad.append(f"{rel}: assigns no OBJECTS")
            continue
        if not _discovers(tree, value):
            listed = _listed(tree, value)
            bad += [
                f"{v.relative_to(root).as_posix()}: not in the OBJECTS "
                f"of {rel}"
                for v in reports
                if dotted(v, root) not in listed
            ]
        if not _builds(tree):
            bad.append(
                f"{rel}: no fixture with params=sorted(OBJECTS) calls "
                "OBJECTS[...].build(write=False)"
            )
        if not _asserts(tree):
            bad.append(f"{rel}: no test asserts on failures()")
    return bad, len(found), len(by_test)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--root", type=Path, default=Path(__file__).resolve().parent.parent
    )
    root = ap.parse_args().root.resolve()
    bad, reports, tests = check(root)
    if not reports:
        print(f"{NAME}: FAIL -- no tests/validation/*/validate.py found")
        return 1
    if bad:
        print(f"{NAME}: FAIL -- a report's limits are asserted by no test")
        for line in bad:
            print(f"  {line}")
        print("  see docs/dev/contributing/validation.md, The two gates")
        return 1
    print(
        f"{NAME}: OK -- {reports} report(s), each asserted by one of "
        f"{tests} limits test(s)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

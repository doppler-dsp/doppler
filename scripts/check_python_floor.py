#!/usr/bin/env python3
"""Gate: no Python here uses a call argument newer than the Python floor.

``pyproject.toml``'s ``requires-python`` is the floor. ruff's
``target-version`` holds the SYNTAX to it and knows nothing of the standard
library, so ``zip(..., strict=True)``, which is 3.10, passed lint and every
box here, and failed CI's 3.9 legs (PR #4125) with ``TypeError: zip() takes
no keyword arguments``.

``NEWER`` lists the arguments refused and the version that brought each. A
row is dropped by itself once the floor reaches its version. The file is read
as a syntax tree, so ``pytest.mark.xfail(strict=True)`` and a comment about
``zip(strict=True)`` are neither.

Usage:  python3 scripts/check_python_floor.py [--root DIR]
Exit 0 when no tracked file uses one.
"""

from __future__ import annotations

import argparse
import ast
import re
import subprocess
import sys
from pathlib import Path

#: (builtin, argument) -> the Python that brought it, and what to write.
NEWER = {
    ("zip", "strict"): (
        (3, 10),
        "assert the lengths are equal, then zip() without it",
    ),
}


def floor(root: Path) -> tuple[int, int]:
    """The oldest Python the package supports."""
    text = (root / "pyproject.toml").read_text(encoding="utf-8")
    m = re.search(r'^requires-python = ">=(\d+)\.(\d+)"', text, re.M)
    if m is None:
        raise SystemExit("python-floor: no requires-python in pyproject.toml")
    return int(m.group(1)), int(m.group(2))


def uses(source: str, oldest: tuple[int, int]) -> list[tuple[int, str]]:
    """(line, message) of each call in ``source`` newer than ``oldest``.

    >>> uses("zip(a, b, strict=True)", (3, 9))[0][1]
    'zip(strict=) is Python 3.10'
    >>> uses("zip(a, b, strict=True)", (3, 10))
    []
    >>> uses("xfail(strict=True)  # zip(strict=True)", (3, 9))
    []
    """
    return [
        (node.lineno, f"{node.func.id}({kw.arg}=) is Python {v[0]}.{v[1]}")
        for node in ast.walk(ast.parse(source))
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name)
        for kw in node.keywords
        for v, _ in [NEWER.get((node.func.id, kw.arg), ((0, 0), ""))]
        if v > oldest
    ]


def main(argv: list[str] | None = None) -> int:
    """Scan every tracked Python file; return the exit status."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parent.parent,
        help="checkout to scan (default: this one)",
    )
    root = ap.parse_args(argv).root
    oldest = floor(root)
    names = subprocess.run(
        ["git", "ls-files", "-z", "--", "*.py"],
        cwd=root,
        capture_output=True,
        text=True,
        check=True,
    ).stdout.split("\0")
    files = [root / n for n in names if n and (root / n).is_file()]
    if not files:
        print("python-floor: no tracked Python file, so nothing was checked")
        return 1
    found = [
        f"  {path.relative_to(root).as_posix()}:{n}: {what}"
        for path in files
        for n, what in uses(path.read_text(encoding="utf-8"), oldest)
    ]
    low = f"{oldest[0]}.{oldest[1]}"
    if not found:
        print(f"python-floor: {len(files)} files, none newer than {low}")
        return 0
    print(f"python-floor: newer than the floor, Python {low} --")
    print("\n".join(found))
    for (name, arg), (_, instead) in NEWER.items():
        print(f"  Instead of {name}({arg}=): {instead}.")
    return 1


if __name__ == "__main__":
    sys.exit(main())

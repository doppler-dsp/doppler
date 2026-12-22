#!/usr/bin/env python3
"""Gate: no code in the package counts directories up to the repo root.

``Path(__file__).resolve().parents[3]`` is the repo root only in a source
checkout. The coverage job runs a copy of the package in
``build-cov/pkg/doppler``, two levels deeper, so the same count ends inside
``build-cov/`` and everything joined to it is missing. The test passes
locally and fails in that one job (#2711).
``doppler.tests._repo.repo_root()`` walks up to the root and is right in both.

A count that stays in the package moves with the copy and is right. So is one
that ends at the directory holding the package, which is what goes on
``sys.path`` in either tree. One level more is the defect, and is refused.

Each file is parsed, not searched. A path starts at ``__file__`` and goes up
by ``.parent``, ``.parents[N]``, ``os.path.dirname()`` or a joined ``".."``.
What counts is the highest point it reaches: ``HERE / "../../../docs"`` left
the package on its way down to ``docs``. A name stands for what the file
assigns to it, so ``HERE.parents[5]`` counts from where ``HERE`` is. A loop
over ``.parents`` is a walk, not a count.

Not followed: a name imported from another file, another module's
``__file__``, a ``".."`` or an ``N`` held in a variable, an f-string or a
string ``+``, ``list(p.parents)[N]``, a tuple assignment, ``os.path.split``,
and a path that a function returns. Names are the file's, not a scope's, so
one that two functions use for different paths is charged with the higher.

Usage:  python3 scripts/check_repo_root.py [ROOT]

ROOT (default: the repo) lets the gate be sabotaged on a scratch tree.
Exit 0 when no path leaves the directory holding the package.
"""

from __future__ import annotations

import ast
import sys
from pathlib import Path, PurePosixPath

from check_test_registration import project_files

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent.parent
#: Calls that give the path they are given, and methods that give their own.
SAME = {"Path", "PurePath", "str", "abspath", "realpath", "normpath", "fspath"}
SAME_METHOD = {
    "resolve",
    "absolute",
    "as_posix",
    "with_name",
    "with_stem",
    "with_suffix",
}


def _steps(part: ast.expr) -> list[int]:
    """The levels a joined part goes up, one by one: down is -1."""
    if isinstance(part, ast.Attribute) and part.attr == "pardir":
        return [1]
    if not (isinstance(part, ast.Constant) and isinstance(part.value, str)):
        return [-1]
    return [1 if p == ".." else -1 for p in PurePosixPath(part.value).parts]


class Heights:
    """How many levels above the file each path in it is."""

    def __init__(self, tree: ast.AST) -> None:
        self.values: dict[str, list[ast.expr]] = {}
        #: How high each join got on its way, where that is above its end.
        self.peaks: dict[ast.expr, int] = {}
        #: ``P`` is ``Path`` after ``from pathlib import Path as P``.
        self.imported: dict[str, str] = {}
        for node in ast.walk(tree):
            if isinstance(node, ast.ImportFrom):
                self.imported |= {
                    a.asname: a.name for a in node.names if a.asname
                }
            targets: list[ast.expr] = []
            if isinstance(node, ast.Assign):
                targets = node.targets
            elif isinstance(node, (ast.AnnAssign, ast.NamedExpr)):
                targets = [node.target]
            for t in targets:
                if isinstance(t, ast.Name) and node.value is not None:
                    self.values.setdefault(t.id, []).append(node.value)

    def highest(self, node: ast.expr) -> int | None:
        """The highest level *node* reaches; a join may come back down."""
        at = self.of(node)
        return None if at is None else max(at, self.peaks.get(node, at))

    def _join(self, node: ast.expr, at: int, parts: list[ast.expr]) -> int:
        """Where *parts* lead from *at*; the highest point is kept."""
        peak = at
        for step in (s for p in parts for s in _steps(p)):
            at += step
            peak = max(peak, at)
        self.peaks[node] = peak
        return at

    def of(
        self, node: ast.expr, seen: frozenset[str] = frozenset()
    ) -> int | None:
        """Levels above ``__file__``, or None when not a path from it."""
        if isinstance(node, ast.Name):
            if node.id == "__file__":
                return 0
            if node.id in seen:
                return None
            found = [
                self.of(v, seen | {node.id})
                for v in self.values.get(node.id, [])
            ]
            return max((h for h in found if h is not None), default=None)
        if isinstance(node, ast.Attribute) and node.attr == "parent":
            at = self.of(node.value, seen)
            return None if at is None else at + 1
        if isinstance(node, ast.Subscript):
            of = node.value
            if not (isinstance(of, ast.Attribute) and of.attr == "parents"):
                return None
            at = self.of(of.value, seen)
            if at is None:
                return None
            try:
                n = ast.literal_eval(node.slice)
            except ValueError:
                return None
            # A negative index counts from the filesystem's root.
            return at + n + 1 if n >= 0 else sys.maxsize
        if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Div):
            at = self.of(node.left, seen)
            return None if at is None else self._join(node, at, [node.right])
        if isinstance(node, ast.Call):
            return self._call(node, seen)
        return None

    def _name(self, func: ast.expr) -> str:
        """``f`` for a call of ``f``, of ``a.b.f`` or of an alias of it."""
        if isinstance(func, ast.Attribute):
            return func.attr
        if isinstance(func, ast.Name):
            return self.imported.get(func.id, func.id)
        return ""

    def _call(self, node: ast.Call, seen: frozenset[str]) -> int | None:
        name = self._name(node.func)
        if name in SAME_METHOD and isinstance(node.func, ast.Attribute):
            return self.of(node.func.value, seen)
        if name == "joinpath" and isinstance(node.func, ast.Attribute):
            first, rest = node.func.value, node.args
        elif node.args and name in {*SAME, "join", "dirname"}:
            first, rest = node.args[0], node.args[1:]
        else:
            return None
        at = self.of(first, seen)
        if at is None:
            return None
        if name == "dirname":
            return at + 1
        return self._join(node, at, rest)


def counts(text: str, most: int) -> list[tuple[int, str]]:
    """The lines where a path first goes more than ``most`` levels up.

    Examples
    --------
    >>> counts("R = Path(__file__).resolve().parents[3]", 3)
    [(1, 'Path(__file__).resolve().parents[3]')]
    >>> counts("P = Path(__file__).resolve().parents[2]", 3)
    []
    >>> counts("H = Path(__file__).parent\\nD = H.parents[2] / 'docs'", 3)
    [(2, 'H.parents[2]')]
    >>> counts("D = Path(__file__).parent / '../../../docs'", 3)
    [(1, "Path(__file__).parent / '../../../docs'")]
    """
    tree = ast.parse(text)
    heights = Heights(tree)
    out = set()
    for node in ast.walk(tree):
        if not isinstance(
            node, (ast.Attribute, ast.Subscript, ast.BinOp, ast.Call)
        ):
            continue
        at = heights.highest(node)
        if at is None or at <= most:
            continue
        # The step that leaves, not each expression around it.
        inner = [
            heights.highest(c)
            for c in ast.walk(node)
            if c is not node and isinstance(c, ast.expr)
        ]
        if all(h is None or h <= most for h in inner):
            out.add((node.lineno, ast.unparse(node)))
    return sorted(out)


def main() -> int:
    package = ROOT / "src" / "doppler"
    files = [f for f in project_files(package) if f.suffix == ".py"]
    bad = []
    anchored = 0
    for f in files:
        text = f.read_text(encoding="utf-8")
        if "__file__" not in text:
            continue
        anchored += 1
        # Its own directory is 1 up, and the one holding the package is as
        # many as its path below that has parts.
        most = len(f.relative_to(package.parent).parts)
        bad += [
            f"  {f.relative_to(ROOT).as_posix()}:{line}: {what}"
            for line, what in counts(text, most)
        ]
    if not anchored:
        print(
            f"check_repo_root: no file under {package} uses __file__ -- the "
            "discovery is broken, not the tree clean"
        )
        return 1
    if bad:
        print(
            "check_repo_root: FAIL -- a fixed count of directories leaves the "
            "package, and is wrong in the coverage job's copy.\n"
            "  Use doppler.tests._repo.repo_root(__file__), or its "
            "build_dir() and header_root().\n"
            "  A name stands for every value the file gives it: if a line "
            "below is right and only shares a name with such a path, rename "
            "it."
        )
        print("\n".join(bad))
        return 1
    print(
        f"check_repo_root: OK -- {anchored} file(s) use __file__, none counts "
        "its way out of the package"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

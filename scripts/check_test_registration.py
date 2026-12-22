#!/usr/bin/env python3
"""Gate: a test registered under an ``if()`` is registered in every branch.

``wfmgen_flag_matrix`` was registered only ``if(Python3_Interpreter_FOUND)``.
A Windows build handed an interpreter CMake could not run left it out
without a word: ctest reported 204 of 204, and the same tree with a runnable
interpreter reported 205, with that test failing (#3816, #3821). Absent
output is not a pass.

So every configuration registers the same test names. Where a test cannot
run, the branch that leaves it out registers it with
``dp_test_not_here(<name> <reason>)`` (``cmake/dp_test_skip.cmake``), which
ctest reports as ``Not Run (Skipped)`` with the reason. This gate holds it:
for every ``if()`` chain in the project's CMake files, each branch -- the
implicit empty ``else()`` too -- must register exactly the names the chain
registers in any branch. A branch that stops the configure
(``message(FATAL_ERROR ...)``) is exempt: it registers nothing because
nothing is built.

How it reads the CMake:

- Commands are parsed, not grepped: comments (``#`` to the end of the line,
  and ``#[[ ... ]]``), quoted arguments and arguments over several lines are
  handled, so a comment naming ``add_test`` is not a registration.
- A registration is ``add_test(NAME <name> ...)``, ``add_test(<name> ...)``
  or ``dp_test_not_here(<name> ...)``.
- A name is compared as written, together with the ``foreach()``/
  ``while()`` headers around it. ``test_fir_chunk_${_isa}`` inside
  ``foreach(_isa ${DP_FIR_CHUNK_ISAS})`` matches only the same name in a
  loop with the same header, so both branches must iterate the one list --
  the general rule, not a case for variables.
- A conditional ``add_subdirectory()`` or ``include()`` contributes every
  name the file it reaches registers, recursively. One whose path the gate
  cannot resolve is itself a failure: what it registers is unknown.

The files are discovered: every ``CMakeLists.txt`` and ``*.cmake`` under
ROOT outside ``vendor/``, the build trees and hidden directories. The walk
decides at each directory's NAME whether to enter it, so it never lists what
it skips: a scratch build tree another process makes and removes in the root
mid-walk (``build-nats-pin-*``, #3911) is never opened. A directory listed and
then removed before the walk reaches it holds nothing to check any more, so
that one error is not a failure; any other error reading the tree is.

Usage:  python3 scripts/check_test_registration.py [ROOT]

ROOT (default: the repo) lets the gate be sabotaged on a scratch tree.
Exit 0 when every branch of every chain registers the same names.

Examples
--------
>>> import tempfile
>>> d = Path(tempfile.mkdtemp())
>>> _ = (d / "CMakeLists.txt").write_text(
...     "if(HAVE_X)\\n  add_test(NAME t_x COMMAND t_x)\\nendif()\\n"
... )
>>> problems(d)[0][1]
'if(HAVE_X): branch no else() does not register t_x'
>>> _ = (d / "CMakeLists.txt").write_text(
...     "if(HAVE_X)\\n  add_test(NAME t_x COMMAND t_x)\\nelse()\\n"
...     "  dp_test_not_here(t_x \\"HAVE_X is off, so ...\\")\\nendif()\\n")
>>> problems(d)
[]
"""

from __future__ import annotations

import os
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
SKIP = {"vendor", "node_modules"}

#: A command's name and its opening parenthesis.
COMMAND = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)[ \t]*\(")


@dataclass
class Branch:
    """One branch of an ``if()`` chain: its header and what it holds."""

    header: str
    line: int
    keys: set[tuple[tuple[str, ...], str]] = field(default_factory=set)
    fatal: bool = False


@dataclass
class Chain:
    """An ``if() ... elseif() ... else() ... endif()`` chain."""

    header: str
    line: int
    branches: list[Branch] = field(default_factory=list)
    has_else: bool = False


def _strip_comments(text: str) -> str:
    """Blank every comment, keeping line numbers and quoted text.

    >>> _strip_comments('a("#x") # add_test(NAME y)\\n#[[ add_test(z) ]]b()')
    'a("#x")                   \\n                  b()'
    """
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            i += 1
            while i < n and text[i] != '"':
                i += 2 if text[i] == "\\" else 1
            i += 1
        elif c == "#":
            m = re.match(r"#\[(=*)\[", text[i:])
            end = (
                text.find("]" + m.group(1) + "]", i) + len(m.group(1)) + 2
                if m
                else text.find("\n", i)
            )
            end = n if end < i else end
            for j in range(i, end):
                if out[j] != "\n":
                    out[j] = " "
            i = end
        else:
            i += 1
    return "".join(out)


def _args(text: str) -> list[str]:
    """Split a command's argument text into arguments, quotes removed.

    >>> _args('NAME t_${x} COMMAND "a b" c')
    ['NAME', 't_${x}', 'COMMAND', 'a b', 'c']
    """
    return [
        m.group(1) if m.group(1) is not None else m.group(2)
        for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|([^\s"]+)', text, re.S)
    ]


def commands(text: str) -> list[tuple[str, list[str], str, int]]:
    """Every command: (lower-cased name, arguments, argument text, line).

    >>> [c[:2] for c in commands("if(A)\\n add_test(NAME t\\n  COMMAND t)")]
    [('if', ['A']), ('add_test', ['NAME', 't', 'COMMAND', 't'])]
    """
    text = _strip_comments(text)
    found = []
    pos = 0
    while True:
        m = COMMAND.search(text, pos)
        if not m:
            return found
        depth, i = 1, m.end()
        while i < len(text) and depth:
            c = text[i]
            if c == '"':
                i += 1
                while i < len(text) and text[i] != '"':
                    i += 2 if text[i] == "\\" else 1
            elif c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
            i += 1
        body = text[m.end() : i - 1]
        line = text.count("\n", 0, m.start()) + 1
        found.append((m.group(1).lower(), _args(body), body, line))
        pos = i


def _registered(name: str, args: list[str]) -> str | None:
    """The test name a command registers, if it registers one."""
    if name == "add_test" and args:
        if args[0] == "NAME":
            return args[1] if len(args) > 1 else None
        return args[0]
    if name == "dp_test_not_here" and args:
        return args[0]
    return None


def _resolve(raw: str, here: Path, root: Path, sub: bool) -> Path | None:
    """The file an ``add_subdirectory``/``include`` reaches, or None."""
    for var in ("CMAKE_CURRENT_LIST_DIR", "CMAKE_CURRENT_SOURCE_DIR"):
        raw = raw.replace("${" + var + "}", str(here))
    for var in ("CMAKE_SOURCE_DIR", "PROJECT_SOURCE_DIR"):
        raw = raw.replace("${" + var + "}", str(root))
    if "${" in raw:
        return None
    path = Path(raw) if Path(raw).is_absolute() else here / raw
    if sub:
        return path / "CMakeLists.txt"
    if not raw.endswith(".cmake"):
        # A module by name (GNUInstallDirs); the project's are .cmake paths.
        return Path("/nonexistent-module")
    return path if path.is_file() else (root / raw)


class Reader:
    """Parse CMake files into chains; collect the names each file registers."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.chains: dict[Path, list[Chain]] = {}
        self.unresolved: list[tuple[Path, int, str]] = []
        self._names: dict[Path, set[tuple[tuple[str, ...], str]]] = {}

    def names(self, path: Path, seen: frozenset[Path] = frozenset()) -> set:
        """Every (loop context, name) a file registers, in any branch."""
        if path in seen or not path.is_file():
            return set()
        if path not in self._names:
            self._names[path] = set()
            self._names[path] = self._read(path, seen | {path})
        return self._names[path]

    def _read(self, path: Path, seen: frozenset[Path]) -> set:
        here = path.parent
        everything: set = set()
        stack: list[Chain] = []
        loops: list[str] = []
        chains: list[Chain] = []
        text = path.read_text(encoding="utf-8", errors="replace")

        def add(keys: set) -> None:
            everything.update(keys)
            if stack:
                stack[-1].branches[-1].keys.update(keys)

        for name, args, body, line in commands(text):
            header = f"{name}({' '.join(body.split())})"
            if name == "if":
                chain = Chain(header, line)
                chain.branches.append(Branch(header, line))
                stack.append(chain)
            elif name in ("elseif", "else") and stack:
                stack[-1].branches.append(Branch(header, line))
                stack[-1].has_else |= name == "else"
            elif name == "endif" and stack:
                chain = stack.pop()
                if not chain.has_else:
                    chain.branches.append(Branch("no else()", line))
                chains.append(chain)
                if stack:
                    for b in chain.branches:
                        stack[-1].branches[-1].keys.update(b.keys)
            elif name in ("foreach", "while"):
                loops.append(header)
            elif name in ("endforeach", "endwhile") and loops:
                loops.pop()
            elif name == "message" and args[:1] in (
                ["FATAL_ERROR"],
                ["SEND_ERROR"],
            ):
                if stack:
                    stack[-1].branches[-1].fatal = True
            elif (reg := _registered(name, args)) is not None:
                add({(tuple(loops), reg)})
            elif name in ("add_subdirectory", "include") and args:
                target = _resolve(
                    args[0], here, self.root, name == "add_subdirectory"
                )
                if target is None:
                    if stack:
                        self.unresolved.append((path, line, header))
                    continue
                add(
                    {
                        (tuple(loops) + k[0], k[1])
                        for k in self.names(target, seen)
                    }
                )
        self.chains[path] = chains
        return everything


def skipped(name: str) -> bool:
    """Whether the walk stays out of a directory called ``name``.

    Vendored code, every build tree (``build``, ``build-gcc``,
    ``build-nats-pin-*``) and every hidden directory: none of them is the
    project's own source.

    This is also the rule for what a test may create in the checkout root:
    only a name skipped here. Another process may be walking the checkout,
    and a name the walk enters can be gone before it is read (#3924).

    >>> [n for n in ("native", "vendor", "build-x", ".git") if skipped(n)]
    ['vendor', 'build-x', '.git']
    """
    return name in SKIP or name.startswith((".", "build"))


def _gone(err: OSError) -> None:
    """``os.walk``'s error hook: a directory that vanished is not a failure.

    It was listed, then removed before it was read -- another process's
    scratch (#3911). Every other error stops the gate, so a tree it cannot
    read is never a pass.
    """
    if not isinstance(err, FileNotFoundError):
        raise err


def project_files(root: Path) -> list[Path]:
    """Every file outside vendor/, build trees and dot dirs, sorted.

    A directory is pruned by its name before it is listed, not filtered out
    after: ``rglob`` listed a ``build-*`` tree first and decided afterwards,
    so a scratch tree removed in between failed the read (#3911).
    Every gate that walks the whole checkout walks with this, so a build
    tree left lying around is not judged as the project's source (#3924).
    """
    found = []
    for here, dirs, files in os.walk(root, onerror=_gone):
        dirs[:] = [d for d in dirs if not skipped(d)]
        found += [Path(here) / f for f in files]
    return sorted(found)


def cmake_files(root: Path) -> list[Path]:
    """The project's CMake files."""
    return [
        f
        for f in project_files(root)
        if f.name == "CMakeLists.txt" or f.suffix == ".cmake"
    ]


def problems(root: Path) -> list[tuple[str, str]]:
    """Every (``path:line``, problem) in the tree, and nothing else."""
    reader = Reader(root)
    files = cmake_files(root)
    for f in files:
        reader.names(f)
    out = []
    for path, line, header in reader.unresolved:
        rel = path.relative_to(root).as_posix()
        out.append(
            (
                f"{rel}:{line}",
                f"{header} is conditional, and the "
                "gate cannot resolve what it registers",
            )
        )
    for path in files:
        rel = path.relative_to(root).as_posix()
        for chain in reader.chains.get(path, []):
            every = set().union(*(b.keys for b in chain.branches))
            for b in chain.branches:
                if b.fatal:
                    continue
                for loops, name in sorted(every - b.keys):
                    where = f" (inside {' / '.join(loops)})" if loops else ""
                    out.append(
                        (
                            f"{rel}:{b.line}",
                            f"{chain.header}: branch {b.header} does not "
                            f"register {name}{where}",
                        )
                    )
    return out


def counted(root: Path) -> int:
    """How many (chain, name) pairs the gate checked.

    0 means it read nothing, which is not a pass.
    """
    reader = Reader(root)
    for f in cmake_files(root):
        reader.names(f)
    return sum(
        len(set().union(*(b.keys for b in c.branches)))
        for cs in reader.chains.values()
        for c in cs
    )


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent
    found = problems(root)
    for where, what in found:
        print(f"check_test_registration: {where}: {what}")
    if found:
        print(
            f"check_test_registration: {len(found)} problem(s). A test left "
            "out of a branch is dropped without a word on that "
            "configuration: register it there with dp_test_not_here(<name> "
            "<which condition excludes it, and why>), "
            "cmake/dp_test_skip.cmake (#3821)"
        )
        return 1
    n = counted(root)
    if n == 0:
        print(
            "check_test_registration: no conditional test registration "
            "found -- the read is broken, not the tree clean, so this gate "
            "has not passed"
        )
        return 1
    print(
        f"check_test_registration: OK -- {n} conditional registration(s) "
        "checked, each registered in every branch of its if()"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""What a user meets first: a short call, a named number, a short example.

An example shows how little a user has to write. Where it needs more, the
library is missing something (doppler#4255). The seven rules are in
``docs/dev/contributing/doc-examples.md``, "What a user meets first"; this
is the gate for the four that can be read off the tree. The sixth, a
refusal that says why, needs the built library and is
``src/doppler/tests/test_create_messages.py``.

``call``
    A public class needs at most ``MOST_NEEDED`` arguments: the rest have a
    default. Read from the ``.pyi`` stubs, and from the ``.py`` files for a
    class that its package's ``__all__`` names. Key: ``<module>.<Class>``.
``number``
    A value the 415 headers name is not typed again in the code of an
    example, an example project or a guide. The values are read from the
    headers (``NAMED_IN``), so a new name is covered at once, and only those
    with ``DIGITS`` significant digits or more: 10, 350 and 0.5 are many
    other things too, and so are 128 and 1023, a power of two and one less.
    An f-string is text, braces and all: before Python 3.12 it is one token,
    and every version has to count the same. Key:
    ``<file>:<value>``.
``project``
    Every folder with a README under ``example-projects/`` is built by a CI
    job. The workflows are read with the recipes of the make targets and
    the scripts they run. A comment or a ``paths:`` filter builds nothing.
    Key: the folder.
``length``
    An example has at most ``LONGEST`` lines of code: no comment, docstring
    or blank line counts. Key: the file.

What does not hold today is in ``scripts/.user-first-exempt``, one
``<rule> <key> [<lines>]: <why>`` a line. That list only shrinks: against
the merge base no line may be added and no length may grow, and a line that
is no longer needed fails as stale.

Usage
-----
    python scripts/check_user_first.py [--root DIR] [--base REF]
"""

from __future__ import annotations

import argparse
import ast
import io
import re
import sys
import tokenize
from pathlib import Path
from typing import TYPE_CHECKING, NamedTuple

from _c_source import live_code
from _docs_pages import page_text
from _gitbase import BaseUnreadableError, in_git_repo, show_at_base
from check_stimulus_sources import _python as shown_python
from check_stimulus_sources import repo_files, shown_blocks
from gen_example_projects import PROJECTS, SHARED, shared_files

if TYPE_CHECKING:
    from collections.abc import Iterator

ROOT = Path(__file__).resolve().parent.parent
SELF = "scripts/check_user_first.py"
EXEMPT = "scripts/.user-first-exempt"

#: The arguments a call may insist on: what comes in and what it is for.
MOST_NEEDED = 2

#: The headers whose names an example uses instead of the numbers.
NAMED_IN = (
    "native/inc/doppler/ccsds/ccsds_415.h",
    "native/inc/doppler/ccsds/ccsds_415_frame.h",
)
DIGITS = 3

EXAMPLES = ("native/examples", "src/doppler/examples", "example-projects")
CODE = {".py", ".c", ".cpp", ".h", ".hpp"}

#: The shortest of the longest tenth of the examples on 2026-12-29: a new
#: example is not longer than those that are too long already.
LONGEST = 270

NUMBER = re.compile(
    r"(?<![\w.])(0[xX][0-9a-fA-F]+|\d[\d_]*\.?\d*(?:[eE][+-]?\d+)?)"
    r"[uUlLfF]*(?![\w.])"
)
DEFINE = re.compile(
    r"^#define[ \t]+(DP_\w+)[ \t]+\(?" + NUMBER.pattern + r"\)?[ \t]*$", re.M
)
MAKE_RULE = re.compile(
    r"^([\w.\- ]+):(?!=)([^\n]*(?:\\\n[^\n]*)*(?:\n(?:\t|#)[^\n]*)*)", re.M
)
MAKE_VAR = re.compile(r"^(\w+)[ \t]*[:?+]?=((?:[^\n]*\\\n)*[^\n]*)$", re.M)
MAKE_CALL = re.compile(r"\b(?:make|MAKE\))(?: -\S+)* ([\w.\-]+)")
#: The files of the repo a job or a recipe runs, by their path.
SCRIPT = re.compile(r"[\w./-]+\.(?:sh|ps1)\b")
COMMENT = re.compile(r"<#.*?#>|(?:^|(?<=\s))#[^\n]*", re.S | re.M)
#: A workflow's filter: when it runs, not what it does.
PATHS = re.compile(
    r"^( *)paths(?:-ignore)?:[^\n]*(?:\n[ \t]*(?=\n)|\n\1 *- [^\n]*)*", re.M
)
ENTRY = re.compile(r"^(call|number|project|length) (\S+)(?: (\d+))?: \S")


class Fault(NamedTuple):
    """One place a rule does not hold, and what to do about it."""

    rule: str
    key: str
    lines: int
    fix: str


def value(text: str) -> float:
    """The number a literal stands for, in C or in Python."""
    text = text.replace("_", "")
    return float(int(text, 16)) if text[:2] in ("0x", "0X") else float(text)


def digits(text: str) -> int:
    """How many digits a literal needs: 2 for 100e3's 1.0, 7 for 3.069e6."""
    if text[:2] in ("0x", "0X"):
        return len(text[2:].lstrip("0"))
    mantissa = re.split("[eE]", text.replace("_", ""))[0].replace(".", "")
    return len(mantissa.strip("0"))


def common(v: float) -> bool:
    """A power of two or one less: a size or a full scale of anything."""
    n = int(v)
    return n == v and n > 0 and (n & (n - 1) == 0 or n & (n + 1) == 0)


def python_code(text: str) -> str:
    """Python with comments and strings blanked, line for line."""
    lines = [list(x) for x in text.splitlines(keepends=True)]
    starts: list[tuple[int, int]] = []  # of the f-strings open here
    try:
        for tok in tokenize.generate_tokens(io.StringIO(text).readline):
            name = tokenize.tok_name[tok.type]
            if name == "FSTRING_START":
                starts.append(tok.start)
            if name in ("COMMENT", "STRING", "FSTRING_END"):
                (r0, c0), (r1, c1) = tok.start, tok.end
                if name == "FSTRING_END":
                    r0, c0 = starts.pop()
                for r in range(r0, r1 + 1):
                    row = lines[r - 1]
                    a = c0 if r == r0 else 0
                    b = c1 if r == r1 else len(row)
                    row[a:b] = [x if x == "\n" else " " for x in row[a:b]]
    except (tokenize.TokenError, IndentationError):
        pass  # a fence may be a fragment; what was read so far counts
    return "".join("".join(x) for x in lines)


def code_of(root: Path, rel: str) -> str:
    """The code a file shows its reader, each line where it was."""
    text = page_text(root / rel)
    out = ["\n"] * (text.count("\n") + 1)
    for first, block, python in shown_blocks(text, rel):
        if python:
            block = python_code(shown_python(block, stub=False))
        else:
            block = live_code(block)
        for i, line in enumerate(block.splitlines(), first - 1):
            out[i] = line + "\n"
    return "".join(out)


def examples(root: Path) -> list[str]:
    """Every source file a user reads as an example.

    Not the copies an example project has of another's files: the original is
    judged, and ``gen_example_projects.py --check`` keeps the copy equal.
    """
    copies = {
        (lst.parent / Path(original).name).relative_to(root).as_posix()
        for lst in (root / PROJECTS).rglob(SHARED)
        for original in shared_files(
            root, lst.parent.relative_to(root / PROJECTS).as_posix()
        )
    }
    return [
        rel
        for p in repo_files(root, EXAMPLES)
        if p.suffix in CODE
        and (rel := p.relative_to(root).as_posix()) not in copies
    ]


def exported(package: Path) -> set[str]:
    """What the ``__all__`` of a package's ``__init__.py`` names."""
    names: set[str] = set()
    init = package / "__init__.py"
    if init.exists():
        for node in ast.parse(init.read_text(encoding="utf-8")).body:
            if (
                isinstance(node, (ast.Assign, ast.AnnAssign, ast.AugAssign))
                and node.value is not None
                and "__all__" in ast.unparse(node).split("=")[0]
            ):
                names.update(
                    n.value
                    for n in ast.walk(node.value)
                    if isinstance(n, ast.Constant) and isinstance(n.value, str)
                )
    return names


def call_faults(root: Path) -> Iterator[Fault]:
    pkg = root / "src/doppler"
    for path in sorted([*pkg.rglob("*.pyi"), *pkg.rglob("*.py")]):
        module = "doppler." + ".".join(path.relative_to(pkg).parts[:-1])
        public = None if path.suffix == ".pyi" else exported(path.parent)
        if public is not None and not public:
            continue
        for node in ast.parse(path.read_text(encoding="utf-8")).body:
            if not isinstance(node, ast.ClassDef) or node.name[0] == "_":
                continue
            if public is not None and node.name not in public:
                continue
            for f in node.body:
                if isinstance(f, ast.FunctionDef) and f.name == "__init__":
                    a = f.args
                    needed = len(a.posonlyargs + a.args) - 1 - len(a.defaults)
                    needed += sum(d is None for d in a.kw_defaults)
                    if needed > MOST_NEEDED:
                        yield Fault(
                            "call",
                            f"{module}.{node.name}",
                            0,
                            f"needs {needed} arguments, at most "
                            f"{MOST_NEEDED}: give the others a default",
                        )


def named_values(root: Path) -> dict[float, str]:
    """The headers' numbers with enough digits to be told apart."""
    names: dict[float, str] = {}
    for rel in NAMED_IN:
        text = live_code((root / rel).read_text(encoding="utf-8"))
        for m in DEFINE.finditer(text):
            v = value(m[2])
            if digits(m[2]) >= DIGITS and not common(v):
                names.setdefault(v, m[1])
    return names


def number_faults(root: Path) -> Iterator[Fault]:
    names = named_values(root)
    if not names:
        yield Fault("number", "-", 0, f"no named number found in {NAMED_IN}")
    guides = [
        p.relative_to(root).as_posix()
        for p in repo_files(root, ("docs/guide",))
        if p.suffix == ".md"
    ]
    for rel in [*examples(root), *guides]:
        for n, line in enumerate(code_of(root, rel).splitlines(), 1):
            for m in NUMBER.finditer(line):
                name = names.get(value(m[1]))
                if name:
                    yield Fault(
                        "number",
                        f"{rel}:{m[1]}",
                        0,
                        f"line {n}: this is {name}; use the name, or the "
                        "call that already has the value",
                    )


def ci_text(root: Path) -> str:
    """What CI runs: the workflows, and every make recipe and script they
    reach, without the comments."""
    text = "\n".join(
        p.read_text(encoding="utf-8")
        for p in sorted((root / ".github/workflows").glob("*.yml"))
    )
    # One name, one text: a target's prerequisites and recipe, or what a
    # variable holds ("TEST_EXAMPLES_CMD = $(MAKE) test-examples-c").
    known: dict[str, str] = {}
    for name in ("standard.mk", "Makefile"):
        path = root / name
        for m in MAKE_RULE.finditer(
            path.read_text(encoding="utf-8") if path.exists() else ""
        ):
            head = m[2].split("##")[0].split("\n")[0].split()
            called = "".join(f" make {x}" for x in head)
            for key in m[1].split():
                known[key] = known.get(key, "") + "\n" + m[2] + called
        for m in MAKE_VAR.finditer(
            path.read_text(encoding="utf-8") if path.exists() else ""
        ):
            known[f"$({m[1]})"] = m[2]
    seen: set[str] = set()
    todo = [PATHS.sub("", COMMENT.sub("", text))]
    out = []
    while todo:
        out.append(COMMENT.sub("", todo.pop()))
        for rel in set(SCRIPT.findall(out[-1])) - seen:
            if (root / rel).is_file():
                seen.add(rel)
                todo.append((root / rel).read_text(encoding="utf-8"))
        needs = set(MAKE_CALL.findall(out[-1]))
        needs.update(re.findall(r"\$\(\w+\)", out[-1]))
        for key in (needs & known.keys()) - seen:
            seen.add(key)
            todo.append(known[key])
    return "\n".join(out)


def project_faults(root: Path) -> Iterator[Fault]:
    top = root / "example-projects"
    folders = {
        p.parent.relative_to(root).as_posix() for p in top.rglob("README.md")
    } - {top.name}
    built = set()
    for path in re.findall(r"example-projects(?:/[\w.-]+)+", ci_text(root)):
        # A path is about the innermost project it is in, not its parents.
        inside = [f for f in folders if f"{path}/".startswith(f"{f}/")]
        built.add(max(inside, key=len, default=""))
    for folder in sorted(folders - built):
        yield Fault(
            "project",
            folder,
            0,
            "no CI job builds it: add the README's commands to one",
        )


def length_faults(root: Path) -> Iterator[Fault]:
    for rel in examples(root):
        n = sum(1 for x in code_of(root, rel).splitlines() if x.strip())
        if n > LONGEST:
            yield Fault(
                "length",
                rel,
                n,
                f"{n} lines of code, at most {LONGEST}: an example shows "
                "how to use a thing, the certified report proves it",
            )


def parse(text: str) -> tuple[dict[tuple[str, str], int], list[str]]:
    """The exempt list's entries, and the lines that are not one."""
    entries: dict[tuple[str, str], int] = {}
    bad: list[str] = []
    for line in text.splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        m = ENTRY.match(line)
        if m is None or (m[1] == "length") != (m[3] is not None):
            bad.append(line)
        else:
            entries[m[1], m[2]] = int(m[3] or 0)
    return entries, bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--base", default="origin/main")
    a = ap.parse_args()
    root = a.root.resolve()

    path = root / EXEMPT
    text = path.read_text(encoding="utf-8") if path.exists() else ""
    listed, bad = parse(text)
    errors = [f"{EXEMPT}: cannot read this line: {x}" for x in bad]
    seen: set[tuple[str, str]] = set()
    for check in (call_faults, number_faults, project_faults, length_faults):
        for f in check(root):
            known = listed.get((f.rule, f.key))
            seen.add((f.rule, f.key))
            if known is None or f.lines > known:
                errors.append(f"{f.rule} {f.key}: {f.fix}")
            elif f.lines < known:
                errors.append(
                    f"{EXEMPT}: {f.key} has {f.lines} lines of code now; "
                    f"write that instead of {known}"
                )
    errors += [
        f"{EXEMPT}: '{rule} {key}' is no longer needed; delete the line"
        for rule, key in sorted(listed.keys() - seen)
    ]

    if in_git_repo(root):
        try:
            then = show_at_base(root, a.base, EXEMPT)
            new_gate = show_at_base(root, a.base, SELF) is None
        except BaseUnreadableError:
            errors.append(f"cannot read {EXEMPT} at {a.base}")
        else:
            # The branch that brings the gate brings its first list.
            if then is not None or not new_gate:
                before = parse(then or "")[0]
                errors += [
                    f"{EXEMPT}: '{rule} {key}' was added or grew; the list "
                    "only shrinks"
                    for (rule, key), n in sorted(listed.items())
                    if n > before.get((rule, key), -1)
                ]

    if errors:
        print("user-first-check: FAILED", file=sys.stderr)
        for e in errors:
            print(f"  {e}", file=sys.stderr)
        return 1
    print(
        "user-first-check: OK -- short calls, named numbers, projects built "
        f"by CI, short examples; {len(listed)} exception(s) in {EXEMPT}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

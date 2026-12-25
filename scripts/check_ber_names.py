#!/usr/bin/env python3
"""Every error-rate tool in C has a Python name, and the guide says it.

The library held tools for measuring an error rate that nobody could call from
Python, and scripts grew their own copies of them (doppler#4110). This
compares the lists, so that a new function cannot go the same way:

- each public ``dp_ber_*``, ``dp_ber_meter_*`` and ``dp_frame_meter_*``
  function has its name in ``doppler.ber``: ``ber_*``, or a member of
  ``BerMeter`` or ``FrameMeter`` (``get_x`` is the property ``x``);
- each of those Python names, and each field of the records they return, is
  written as code in ``docs/guide/error-rates.md``;
- each value of ``align_refusal`` and ``verdict`` that tells a user something
  is wrong is written there as they read it, in quotes: ``"too_short"``;
- ``scripts/.ber-names-exempt`` holds the exceptions, ``<name>: <reason>``. A
  line without a reason fails, and so does one that is no longer needed.

It reads names. That the guide explains one well is for the reviewer.
"""

from __future__ import annotations

import argparse
import ast
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEADERS = (
    "native/inc/doppler/ber/ber_core.h",
    "native/inc/doppler/ber_meter/ber_meter_core.h",
    "native/inc/doppler/frame_meter/frame_meter_core.h",
)
STUB = "src/doppler/ber/ber.pyi"
GUIDE = "docs/guide/error-rates.md"
EXEMPT = "scripts/.ber-names-exempt"
#: Longest first: ``dp_ber_`` opens the meter's names too.
CLASSES = (("dp_ber_meter_", "BerMeter"), ("dp_frame_meter_", "FrameMeter"))


def c_functions(header: str) -> set[str]:
    """The functions a header declares or defines, comments out.

    >>> sorted(c_functions("/* dp_ber_no (x) */ int dp_ber_yes (int m);"))
    ['dp_ber_yes']
    """
    code = re.sub(r"/\*.*?\*/|//[^\n]*", "", header, flags=re.S)
    return set(re.findall(r"\b(dp_(?:ber|frame_meter)_\w+)\s*\(", code))


def fault_values(header: str) -> set[str]:
    """The refusals and verdicts a header numbers, as Python spells them.

    The ones that report no fault are left out: a user has nothing to do.

    >>> h = "DP_BER_VERDICT_OK = 1, DP_BER_REFUSAL_AT_EDGE   = 4,"
    >>> sorted(fault_values(h))
    ['at_edge']
    """
    names = re.findall(r"\bDP_BER_(?:REFUSAL|VERDICT)_(\w+)\s*=", header)
    return {n.lower() for n in names} - {"untried", "none", "unmeasured", "ok"}


def python_names(stub: str) -> tuple[set[str], dict[str, set[str]]]:
    """The stub's functions, and each class's public members."""
    body = ast.parse(stub).body
    functions = {n.name for n in body if isinstance(n, ast.FunctionDef)}
    classes = {
        n.name: {m.name for m in n.body if isinstance(m, ast.FunctionDef)}
        for n in body
        if isinstance(n, ast.ClassDef)
    }
    return functions, classes


def is_bound(
    name: str, functions: set[str], classes: dict[str, set[str]]
) -> bool:
    """Whether a C function has its Python name."""
    for prefix, cls in CLASSES:
        if name.startswith(prefix):
            member = name.removeprefix(prefix)
            members = classes.get(cls, set())
            return bool({member, member.removeprefix("get_")} & members)
    return name.removeprefix("dp_") in functions


def code_words(page: str) -> set[str]:
    """Every word a page writes as code, in a span or a fenced block.

    >>> sorted(code_words("a word, `met.lag`\\n```py\\nx = ser()\\n```\\n"))
    ['lag', 'met', 'py', 'ser', 'x']
    """
    fence = re.compile(r"^```.*?^```", flags=re.S | re.M)
    code = fence.findall(page) + re.findall(r"`[^`]+`", fence.sub("", page))
    return set(re.findall(r"\w+", " ".join(code)))


def exemptions(text: str) -> tuple[dict[str, str], list[str]]:
    """The list's names with their reasons, and the lines without one."""
    good, bad = {}, []
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        name, _, reason = line.partition(":")
        if reason.strip():
            good[name.strip()] = reason.strip()
        else:
            bad.append(line)
    return good, bad


def problems(root: Path) -> list[str]:
    """What is wrong in the tree at ``root``, one line each."""

    def read(path: str) -> str:
        return (root / path).read_text(encoding="utf-8")

    in_c = set().union(*(c_functions(read(h)) for h in HEADERS))
    functions, classes = python_names(read(STUB))
    if not in_c or not functions or not classes:
        return [f"nothing was read from {HEADERS[0]} or {STUB}"]
    exempt, bad = exemptions(read(EXEMPT))
    guide = read(GUIDE)
    words = code_words(guide)
    values = set().union(*(fault_values(read(h)) for h in HEADERS))
    if not values:
        return ["no refusal or verdict was read from the headers"]
    names = {f: f for f in functions}
    for cls, members in classes.items():
        names[cls] = cls
        names |= {f"{cls}.{m}": m for m in members if not m.startswith("_")}
    unbound = {f for f in in_c if not is_bound(f, functions, classes)}
    unsaid = {full for full, word in names.items() if word not in words}
    out = [f"{EXEMPT}: no reason given: {line}" for line in bad]
    out += [
        f"{f} has no Python name: declare it in objects/, or give the reason "
        f"in {EXEMPT}"
        for f in sorted(unbound - exempt.keys())
    ]
    out += [
        f"doppler.ber.{n} is not in {GUIDE}: say when to use it, or give the "
        f"reason in {EXEMPT}"
        for n in sorted(unsaid - exempt.keys())
    ]
    out += [
        f'"{v}" is not in {GUIDE}: say what it means and what to do'
        for v in sorted(values)
        if f'`"{v}"`' not in guide
    ]
    out += [
        f"{EXEMPT}: {n} needs no exception now: delete its line"
        for n in sorted(exempt.keys() - unbound - unsaid)
    ]
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    found = problems(parser.parse_args().root)
    for line in found:
        print(f"ber-names-check: {line}", file=sys.stderr)
    if not found:
        print("ber-names-check: every tool is bound and in the guide")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())

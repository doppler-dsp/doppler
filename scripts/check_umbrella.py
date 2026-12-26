#!/usr/bin/env python3
r"""``doppler/doppler.h`` reaches every public header, and examples use it.

The umbrella header says it gives "all component APIs", and for a long time
it did not: eight public headers the C examples use were not in it, so an
example that included the umbrella had to know which of them to add (#4136).

Rule 1: every public header is reached or named
-----------------------------------------------
Every ``*.h`` under ``native/inc/doppler/`` is installed, so every one is
public. Each must be one of:

- **reached** from the umbrella, directly or through another header. jm
  writes the umbrella from the manifest: the header of each object and of
  each module that declares functions, then ``[project] umbrella_include``
  in ``just-makeit.toml``. That list is where a missing header goes; a line
  added to the umbrella by hand is lost on the next ``make jm-apply``;
- **not installed**: ``*_private.h``, and the CPython glue the install rule
  excludes;
- **empty**: the header of a module that declares no function, which jm
  scaffolds and which holds nothing to reach. Read from the file, so the
  first declaration in one makes it count;
- **named** in ``LEFT_OUT`` below, with the reason. An entry the umbrella
  reaches, or that names no file, is stale and refused.

A header behind an ``#if`` counts as reached: the question is whether the
umbrella knows the header, not what one platform sees of it.

Rule 2: an example with many includes takes the umbrella
--------------------------------------------------------
A C example that includes ``MANY`` or more doppler headers includes the
umbrella instead. One, two or three show a reader which part they need; more
are a list to copy. An example that does include it adds only headers the
umbrella does not reach, for the same reason.

Usage::

    python3 scripts/check_umbrella.py [--root DIR]

Standard library only: it runs in lint, with no build.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from _c_source import strip_comments

ROOT = Path(__file__).resolve().parent.parent
INC = "native/inc"
PKG = "doppler"
UMBRELLA = f"{PKG}/{PKG}.h"
EXAMPLES = ("native/examples", "examples")

#: How many doppler headers an example may include before the umbrella is
#: the shorter way to say it (#4136).
MANY = 4

#: Excluded by CMakeLists.txt's `install(DIRECTORY native/inc/doppler/ ...)`.
NOT_INSTALLED = {f"{PKG}/pyex_common.h"}
PRIVATE = "_private.h"

_PYTHON = "for a hand-written CPython binding; it needs Python.h"
_SEAM = "jm's seam between a generated binding and the library's own C"
_KERNEL = "SIMD kernels for the library's own sources"
_TABLES = "static tables or helpers the library and wfmgen share"

#: Installed, and deliberately not in the umbrella: header -> why.
LEFT_OUT = {
    f"{PKG}/dp_interrupt_guard/dp_interrupt_guard_procglobal.h": _SEAM,
    f"{PKG}/dp_interrupt_pyadopt.h": _PYTHON,
    f"{PKG}/dp_simd.h": _KERNEL,
    f"{PKG}/dp_state_pyhelp.h": _PYTHON,
    f"{PKG}/q15_mac.h": _KERNEL,
    f"{PKG}/resamp/resamp_impl.h": "for resamp's own implementation files",
    f"{PKG}/wfm/wfm_names.h": _TABLES,
    f"{PKG}/wfm/wfm_path.h": _TABLES,
    f"{PKG}/wfm/wfm_surface.h": _TABLES,
    f"{PKG}/wfm_compose/wfm_compose_bridge.h": _SEAM,
}

_INCLUDE = re.compile(
    rf'^[ \t]*#[ \t]*include[ \t]*[<"]({PKG}/[^">]+)[">]', re.M
)


def includes(text: str) -> list[str]:
    """The doppler headers ``text`` includes, in order, comments ignored.

    >>> includes('#include <doppler/a.h>\\n// #include "doppler/b.h"\\n')
    ['doppler/a.h']
    """
    return _INCLUDE.findall(strip_comments(text))


def is_empty(text: str) -> bool:
    """Whether a header declares nothing: no macro but its guard, no code.

    >>> is_empty('#ifndef A_H\\n#define A_H\\n#include "x.h"\\n#endif\\n')
    True
    >>> is_empty("#ifndef A_H\\n#define A_H\\n#define N 1\\n#endif\\n")
    False
    >>> is_empty("int f (void);")
    False
    """
    code = strip_comments(text)
    if len(re.findall(r"^[ \t]*#[ \t]*define\b", code, re.M)) > 1:
        return False
    rest = re.sub(r"^[ \t]*#(?:[^\n]*\\\n)*[^\n]*", "", code, flags=re.M)
    rest = re.sub(r'extern\s*"C"\s*\{\s*\}', "", rest)
    return not rest.strip()


def reached(headers: dict[str, str]) -> set[str]:
    """The headers the umbrella includes, directly or through another."""
    seen: set[str] = set()
    todo = [UMBRELLA]
    while todo:
        h = todo.pop()
        if h in seen or h not in headers:
            continue
        seen.add(h)
        todo += includes(headers[h])
    return seen


def header_problems(headers: dict[str, str], got: set[str]) -> list[str]:
    """Rule 1 over ``{include spelling: text}``."""
    out = []
    for h, text in sorted(headers.items()):
        if h in got or h in LEFT_OUT or h in NOT_INSTALLED:
            continue
        if h.endswith(PRIVATE) or is_empty(text):
            continue
        out.append(
            f"{INC}/{h}: public, and {UMBRELLA} does not reach it. Add "
            f'"{h.removeprefix(PKG + "/")}" to [project] umbrella_include in '
            "just-makeit.toml and run `make jm-apply`, or name it in "
            "LEFT_OUT in scripts/check_umbrella.py with the reason."
        )
    for h in sorted(LEFT_OUT):
        if h not in headers:
            out.append(f"LEFT_OUT names {h}, which is no header here.")
        elif h in got:
            out.append(f"LEFT_OUT names {h}, which the umbrella reaches.")
    return out


def example_problems(rel: str, text: str, got: set[str]) -> list[str]:
    """Rule 2 over one example."""
    used = list(dict.fromkeys(includes(text)))
    if UMBRELLA not in used:
        if len(used) < MANY:
            return []
        return [
            f"{rel}: includes {len(used)} doppler headers. From {MANY} on, "
            f"include <{UMBRELLA}> instead."
        ]
    return [
        f"{rel}: includes {h}, which <{UMBRELLA}> already gives it."
        for h in used
        if h != UMBRELLA and h in got
    ]


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").splitlines()[0])
    # A gate that can only run against the real tree cannot be sabotaged.
    ap.add_argument("--root", type=Path, default=ROOT)
    root = ap.parse_args(argv).root

    headers = {
        p.relative_to(root / INC).as_posix(): p.read_text(encoding="utf-8")
        for p in sorted((root / INC / PKG).rglob("*.h"))
    }
    examples = {
        p.relative_to(root).as_posix(): p.read_text(encoding="utf-8")
        for d in EXAMPLES
        for ext in ("*.c", "*.h", "*.cpp")
        for p in sorted((root / d).rglob(ext))
    }
    if UMBRELLA not in headers or not examples:
        print(
            f"check_umbrella: no {INC}/{UMBRELLA} or no example under "
            f"{root}: nothing was checked.",
            file=sys.stderr,
        )
        return 1

    got = reached(headers)
    bad = header_problems(headers, got)
    for rel, text in examples.items():
        bad += example_problems(rel, text, got)
    if bad:
        print("\n".join(bad), file=sys.stderr)
        print(f"check_umbrella: FAILED, {len(bad)} problem(s)")
        return 1
    print(
        f"check_umbrella: OK -- {UMBRELLA} reaches {len(got) - 1} headers, "
        f"{len(LEFT_OUT)} are left out by name; {len(examples)} example "
        "files read."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))

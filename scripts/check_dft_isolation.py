#!/usr/bin/env python3
"""The `dft` module carries no FFT: no pocketfft, no pffft, no `dp_fft` symbol.

Why this exists
---------------
`docs/design/matrix-dft.md` states the module's independence as a claim:

    The module's shipped sources include none of their headers, call no
    `dp_pocketfft_*`, `dp_fft_*` or `dp_fft2d_*` symbol, and the second stage
    uses the dot kernel below.

A claim in prose is a wish. The matrix DFT is measured against the FFT, and
the moment its code calls one, the comparison stops measuring the thing it
claims to. This gate turns the sentence into a check.

What it scans
-------------
The shipped code only: the module's own directories (``native/src/dft/**``,
``native/inc/doppler/dft/**``) and each object's directories, which
``modules/dft.toml`` names (``native/src/<obj>/**``,
``native/inc/doppler/<obj>/**``). Tests and benches are outside the scan on
purpose, because the FFT cross-check lives there by design, labelled as a
cross-check in the design page.

What it forbids
---------------
- An ``#include`` whose path names pocketfft, pffft, fft2d, the ``fft/``
  directory, or an ``fft.h``. Matched on the path, so both ``"..."`` and
  ``<...>`` spellings are caught.
- Any identifier beginning ``dp_pocketfft_``, ``dp_fft_``, ``dp_fft2d_`` or
  ``pffft_``, in any position (a call, a forward declaration, a reference).
  An include scan alone misses a forward declaration, which reaches the same
  symbol without a header.

Comments are stripped before the scan, so the design's prose can name the
FFT, as it must.

How the empty state is handled
------------------------------
The module has no source yet, so the scanned directories do not exist. The
gate then has nothing to read, and "read nothing" must not pass silently
(``check_ccsds_isolation.py`` makes the same point). So the rule is keyed to
the module declaration:

- ``modules/dft.toml`` absent: the module is not declared, the directories
  may be empty, and the gate passes **with a notice that says so**. The gate
  is vacuous here, and says it is.
- ``modules/dft.toml`` present: zero scanned files is a failure. The commit
  that declares the module also adds its first source, so the gate is
  fail-closed from the first commit that has code to check.

A file passed on the command line is read whether or not the module is
declared, and a missing one is a failure, named by path.

Usage: check_dft_isolation.py [--root DIR] [FILE...]
         no arguments: scan the module's directories under ``--root``
                       (default: the repository root)
         with files:   check those instead; this is how the gate's own test
                       drives it, over a seeded tree
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

from _layout import HEADER_ROOT, ROOT

#: The manifest that declares the module. Its presence is the switch for the
#: empty state (see the docstring), and its `objects` list names the object
#: directories the scan must cover.
MODULE_MANIFEST = "modules/dft.toml"

#: The module's own directories, relative to the repository root. An object's
#: sources live under `<obj>/` beside these, so they are added from the
#: manifest in `_scan_dirs` rather than listed here, so the declaration and the
#: scan cannot drift.
MODULE_DIRS = ("native/src/dft", f"{HEADER_ROOT}/dft")


def _scan_dirs(root: Path) -> list[str]:
    """The module's directories: its own, and each declared object's.

    The object list is read from `modules/dft.toml` with a regex, as
    `_layout.py` reads `[project]`, so the gate runs on the floor Python.
    """
    dirs = list(MODULE_DIRS)
    manifest = root / MODULE_MANIFEST
    if not manifest.is_file():
        return dirs
    m = re.search(r"^objects\s*=\s*\[([^\]]*)\]", manifest.read_text(), re.M)
    for name in re.findall(r'"([^"]+)"', m[1] if m else ""):
        dirs += [f"native/src/{name}", f"{HEADER_ROOT}/{name}"]
    return dirs


#: An include path that names an FFT. Matched on the path, not the basename,
#: because the FFT headers live in directories (``doppler/fft/fft_core.h``).
FORBIDDEN_INCLUDE = re.compile(
    r"pocketfft|pffft|fft2d|(?:^|/)fft/|(?:^|/)fft\.h$"
)

#: Any mention of an FFT symbol in code. The prefixes are the ones the design
#: names; a name that merely contains ``fft`` (``dp_dft_matrix_*``) is fine.
FORBIDDEN_SYMBOL = re.compile(
    r"\b(?:dp_pocketfft_|dp_fft_|dp_fft2d_|pffft_)\w*"
)

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)


def _code(text: str) -> str:
    """Return the text with C comments removed, so prose can name the FFT."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def scan_files(paths: list[Path]) -> tuple[list[str], int, list[str]]:
    """Return the findings, the number of files read, and the missing paths."""
    findings: list[str] = []
    missing: list[str] = []
    seen = 0
    for path in paths:
        if not path.is_file():
            missing.append(str(path))
            continue
        seen += 1
        code = _code(path.read_text(encoding="utf-8", errors="replace"))
        for m in INCLUDE.finditer(code):
            if FORBIDDEN_INCLUDE.search(m.group(1)):
                findings.append(f"{path}: includes {m.group(1)}")
        for m in FORBIDDEN_SYMBOL.finditer(code):
            findings.append(f"{path}: references {m.group(0)}")
    return findings, seen, missing


def _shipped_files(root: Path) -> list[Path]:
    """Every `.c` and `.h` under the module's scanned directories."""
    out: list[Path] = []
    for rel in _scan_dirs(root):
        d = root / rel
        if d.is_dir():
            out += sorted(p for p in d.rglob("*") if p.suffix in (".c", ".h"))
    return out


def main(argv: list[str]) -> int:
    args = argv[1:]
    root = Path(ROOT)
    if args[:1] == ["--root"]:
        root = Path(args[1])
        args = args[2:]

    paths = [Path(a) for a in args] if args else _shipped_files(root)

    findings, seen, missing = scan_files(paths)
    declared = (root / MODULE_MANIFEST).is_file()

    if missing:
        print("check_dft_isolation: FAIL — the gate cannot vouch for a file")
        print("  it did not read:")
        for m in missing:
            print(f"  {m}: missing")
        return 1

    if seen == 0:
        if declared:
            print("check_dft_isolation: FAIL — read 0 files, but")
            print(f"  {MODULE_MANIFEST} declares the module. A check that")
            print("  looked at nothing has not passed; the sources are gone.")
            return 1
        print("check_dft_isolation: NOTICE — the dft module is not declared")
        print(f"  ({MODULE_MANIFEST} absent) and has no sources yet, so this")
        print("  gate has nothing to read. It passes vacuously here and goes")
        print("  fail-closed with the commit that declares the module.")
        return 0

    if findings:
        print("check_dft_isolation: FAIL")
        print()
        for f in findings:
            print(f"  {f}")
        print()
        print("  The dft module must not use an FFT. Its second stage is the")
        print("  dot kernel in dp_simd.h; the FFT is only a cross-check in")
        print("  tests and benches. See docs/design/matrix-dft.md.")
        return 1

    print(
        f"check_dft_isolation: OK — {seen} file(s), the dft module is free of "
        "FFT includes and symbols"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

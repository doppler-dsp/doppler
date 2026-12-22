#!/usr/bin/env python3
"""Gate: native/ C includes ``doppler/dp_complex.h``, never ``<complex.h>``.

MSVC's ``<complex.h>`` -- which clang-cl uses on Windows -- has no C99
complex library for ``_Complex float``: its ``crealf``, ``cimagf`` and
``cabsf`` take an ``_Fcomplex`` struct. ``doppler/dp_complex.h`` includes
that header first and maps the C99 names onto it, and on Linux and macOS it
is ``<complex.h>`` and changes nothing. A file that includes ``<complex.h>``
and not the mapper compiles everywhere except Windows: a test header added
with the matrix DFT called ``crealf`` that way, every Linux gate was green,
and the clang-cl build, the C package and the wheel failed in CI (#3803).

So nothing under ``native/`` includes ``<complex.h>`` directly except
``dp_complex.h`` itself. There is no allowlist: when the gate landed, all 36
direct includers were converted -- 31 of them built on Windows, each of
whose translation units already reached ``dp_complex.h`` some other way --
and the first new one fails.

A directive is a line whose first non-blank character is ``#``, so a
comment that shows the include (`` * #include <complex.h>``) is not one.

Usage:  python3 scripts/check_complex_include.py [ROOT]

ROOT (default: the repo) lets the gate be sabotaged on a scratch tree.
Exit 0 when no file under native/ but the mapper includes <complex.h>.

Examples
--------
>>> import tempfile
>>> d = Path(tempfile.mkdtemp())
>>> (d / "native" / "tests").mkdir(parents=True)
>>> _ = (d / "native" / "tests" / "t.h").write_text(
...     "/* #include <complex.h> in prose */\\n#include <complex.h>\\n"
... )
>>> includers(d)
['native/tests/t.h:2']
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

#: The one file that includes it, because it is the mapping (#3803).
MAPPER = "native/inc/doppler/dp_complex.h"
SUFFIXES = {".c", ".h", ".cc", ".cpp", ".hpp"}
DIRECTIVE = re.compile(r"^[ \t]*#[ \t]*include[ \t]*<complex\.h>", re.M)


def includers(root: Path) -> list[str]:
    """Every ``path:line`` under native/ that includes ``<complex.h>``."""
    found = []
    for p in sorted((root / "native").rglob("*")):
        rel = p.relative_to(root).as_posix()
        if p.suffix not in SUFFIXES or rel == MAPPER or not p.is_file():
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        for m in DIRECTIVE.finditer(text):
            found.append(f"{rel}:{text.count(chr(10), 0, m.start()) + 1}")
    return found


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent
    mapper = root / MAPPER
    if not mapper.is_file() or not DIRECTIVE.search(
        mapper.read_text(encoding="utf-8")
    ):
        print(
            f"check_complex_include: {MAPPER} does not include <complex.h> "
            "-- the read is broken, not the tree clean, so this gate has "
            "not passed"
        )
        return 1
    found = includers(root)
    for where in found:
        print(f"check_complex_include: {where}: includes <complex.h>")
    if found:
        print(
            f"check_complex_include: {len(found)} direct include(s). Include "
            '"doppler/dp_complex.h" instead: MSVC\'s <complex.h> has no '
            "crealf/cimagf/cabsf for _Complex float, so this compiles "
            "everywhere but the Windows build (#3803)"
        )
        return 1
    print(
        "check_complex_include: OK -- nothing under native/ includes "
        f"<complex.h> but {MAPPER}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

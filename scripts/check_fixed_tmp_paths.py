#!/usr/bin/env python3
"""Gate: no benchmark names a ``/tmp/`` path or picks its own folder.

A benchmark that names its scratch file ``"/tmp/<name>"`` shares that file
with every other copy of itself running on the machine. One copy is fine;
``make bench-ab PARALLEL=1`` runs ten at once across two trees, and
``bench_wfm_reader_core`` -- which wrote and re-read
``/tmp/dp_bench.cf32`` and five siblings -- segfaulted in five of them,
each truncating a capture another was reading (#3640). A per-process path
(``bench_media_path()`` in C, the ``media_dir`` and ``disk_dir`` fixtures
in Python) cannot collide.

What is scanned: ``native/benchmarks/**/*.{c,h}`` and
``src/doppler/*/benchmarks/**/*.py``. What is refused: a string literal
that opens with ``/tmp/`` (``"/tmp/x"`` or ``'/tmp/x'``). A comment that
mentions ``/tmp`` is prose, not a path, and is not a literal. No allowlist:
the one offender was converted when the gate landed.

Refused too: a temporary folder or file the benchmark gets for itself
(`OWN_FOLDER`). Nobody has checked whether it is in memory or on disk, so
its row could not say which it measured (#4129). ``scripts/bench_media.py``
chooses the folders.

Not seen: a bare file name, which writes to the current directory. The event
log's C benchmark did that until #4129.

`find_fixed_tmp_paths` is the one implementation: ``make
lint-fixed-tmp-paths`` calls it on this tree, and bench-ab's parallel mode
calls it on each side's tree before it builds, so a commit that would
crash a parallel run is refused by name instead (#3638).

Usage:  python3 scripts/check_fixed_tmp_paths.py
Exit 0 when no benchmark does either.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

#: (directory glob under the root, file suffixes) -- the benchmark sources.
SCAN = (
    ("native/benchmarks", (".c", ".h")),
    ("src/doppler/*/benchmarks", (".py",)),
)

#: A string literal whose text opens with /tmp/.
FIXED_TMP = re.compile(r"""["']/tmp/""")

#: A temporary folder or file of the benchmark's own: pytest's fixtures and
#: ``tempfile`` in Python, a call of the C library's or the tests' in C.
OWN_FOLDER = re.compile(
    r"\btmp_path|\btmpdir\b|\btempfile\b|"
    r"\b(?:tmpfile|tmpnam|tempnam|mkd?s?temp|dp_test_tmpdir)\s*\("
)


def _find(root: str | Path, what: re.Pattern[str]) -> list[str]:
    """``"relpath:line"`` of every line of the benchmark sources under
    ``root`` that ``what`` matches, sorted."""
    root = Path(root)
    found: list[tuple[str, int]] = []
    for pattern, suffixes in SCAN:
        for top in sorted(root.glob(pattern)):
            for path in sorted(top.rglob("*")):
                if path.suffix not in suffixes or not path.is_file():
                    continue
                rel = path.relative_to(root).as_posix()
                text = path.read_text(encoding="utf-8", errors="replace")
                for i, line in enumerate(text.splitlines(), start=1):
                    if what.search(line):
                        found.append((rel, i))
    return [f"{rel}:{n}" for rel, n in sorted(found)]


def find_own_folders(root: str | Path) -> list[str]:
    """Every benchmark line under ``root`` that gets a temporary folder or
    file of its own, as `find_fixed_tmp_paths` reports them.

    Its own function: bench-ab refuses a parallel run on a fixed path, and an
    older commit's ``tmp_path`` is safe there.
    """
    return _find(root, OWN_FOLDER)


def find_fixed_tmp_paths(root: str | Path) -> list[str]:
    """Every fixed ``/tmp/`` literal in the benchmark sources under ``root``.

    Parameters
    ----------
    root : str or Path
        The top of a doppler tree (a checkout or a worktree). Nothing else
        is read: no git, no configuration.

    Returns
    -------
    list of str
        ``"relpath:line"`` for each line holding a string literal that opens
        with ``/tmp/``, the path relative to ``root`` with ``/`` separators,
        sorted. Empty when the tree is clean.

    Examples
    --------
    >>> import tempfile
    >>> d = Path(tempfile.mkdtemp())
    >>> (d / "native/benchmarks/x").mkdir(parents=True)
    >>> _ = (d / "native/benchmarks/x/bench_x.c").write_text(
    ...     '/* scratch lives in /tmp */\\nfopen ("/tmp/dp_x.bin", "wb");\\n'
    ... )
    >>> find_fixed_tmp_paths(d)
    ['native/benchmarks/x/bench_x.c:2']
    """
    return _find(root, FIXED_TMP)


def main() -> int:
    own = find_own_folders(ROOT)
    if own:
        print("fixed-tmp-paths: a benchmark picks its own folder --")
        for where in own:
            print(f"  {where}")
        print(
            "  Its row could not say whether the file was in memory or on\n"
            "  disk: take bench_media_path() in C, the media_dir or disk_dir\n"
            "  fixture in Python (#4129)."
        )
    found = find_fixed_tmp_paths(ROOT)
    if not found:
        if not own:
            print("fixed-tmp-paths: every benchmark takes its folder")
        return int(bool(own))
    print("fixed-tmp-paths: a benchmark names a fixed /tmp/ path --")
    for where in found:
        print(f"  {where}")
    print(
        "  Two copies running at once share that file (bench-ab PARALLEL=1\n"
        "  runs ten); make it per-process: bench_media_path() in C, the\n"
        "  media_dir or disk_dir fixture in Python (#3640)."
    )
    return 1


if __name__ == "__main__":
    sys.exit(main())

"""The fixed-/tmp gate: a benchmark's scratch file is per-process.

``bench_wfm_reader_core`` wrote ``/tmp/dp_bench.cf32`` and five siblings,
the same names in every process, and bench-ab's parallel mode -- ten copies
of the suite at once -- crashed it in five (#3640). These cases pin
`find_fixed_tmp_paths`, the one function both ``make lint`` and bench-ab
call, on a scratch tree: what it refuses, what it lets through, and the
shipped tree being clean.
"""

from __future__ import annotations

import importlib.util
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
_spec = importlib.util.spec_from_file_location(
    "check_fixed_tmp_paths", REPO / "scripts" / "check_fixed_tmp_paths.py"
)
assert _spec and _spec.loader
gate = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gate)


def _write(root: Path, rel: str, text: str) -> None:
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)


def test_a_fixed_tmp_literal_is_found_in_c_and_python(tmp_path: Path) -> None:
    _write(
        tmp_path,
        "native/benchmarks/x/bench_x_core.c",
        'int a;\nFILE *f = fopen ("/tmp/dp_bench.cf32", "wb");\n',
    )
    _write(
        tmp_path,
        "src/doppler/x/benchmarks/bench_x.py",
        "import os\nP = '/tmp/scratch.bin'\n",
    )
    assert gate.find_fixed_tmp_paths(tmp_path) == [
        "native/benchmarks/x/bench_x_core.c:2",
        "src/doppler/x/benchmarks/bench_x.py:2",
    ]


def test_prose_a_bare_tmp_and_other_dirs_pass(tmp_path: Path) -> None:
    # The negative control's twins: each is near the refused shape and
    # must NOT be refused -- a comment, the directory without a slash (what
    # dp_test_tmpdir returns), and a fixed path outside the benchmarks.
    _write(
        tmp_path,
        "native/benchmarks/x/bench_x_core.c",
        '/* scratch lives in /tmp/ by default */\nconst char *d = "/tmp";\n',
    )
    _write(tmp_path, "native/tests/test_x.c", 'fopen ("/tmp/t.bin", "w");\n')
    assert gate.find_fixed_tmp_paths(tmp_path) == []


def test_the_shipped_tree_is_clean() -> None:
    assert gate.find_fixed_tmp_paths(REPO) == []

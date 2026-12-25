"""The Python-floor gate, exercised over a seeded checkout.

`scripts/check_python_floor.py` refuses `zip(..., strict=)`, which lint and
every development box accepted and CI's Python 3.9 legs did not (PR #4125).
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "check_python_floor.py"


@pytest.mark.parametrize(
    ("floor", "source", "status"),
    [
        ("3.9", "x = list(zip([1], [2], strict=True))\n", 1),
        ("3.9", "x = list(zip([1], [2], strict=False))\n", 1),
        ("3.10", "x = list(zip([1], [2], strict=True))\n", 0),
        ("3.9", "x = list(zip([1], [2]))  # not zip(strict=True)\n", 0),
        ("3.9", "x = xfail(strict=True)\n", 0),
    ],
)
def test_floor(tmp_path: Path, floor: str, source: str, status: int) -> None:
    (tmp_path / "pyproject.toml").write_text(
        f'requires-python = ">={floor}"\n', encoding="utf-8"
    )
    (tmp_path / "a.py").write_text(source, encoding="utf-8")
    for cmd in (["init", "-q"], ["add", "."]):
        subprocess.run(["git", *cmd], cwd=tmp_path, check=True)
    r = subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(tmp_path)],
        capture_output=True,
        text=True,
    )
    assert r.returncode == status, r.stdout + r.stderr
    assert ("a.py:1: zip(strict=) is Python 3.10" in r.stdout) == bool(status)


def test_a_checkout_with_no_python_is_not_a_pass(tmp_path: Path) -> None:
    (tmp_path / "pyproject.toml").write_text(
        'requires-python = ">=3.9"\n', encoding="utf-8"
    )
    subprocess.run(["git", "init", "-q"], cwd=tmp_path, check=True)
    r = subprocess.run([sys.executable, str(SCRIPT), "--root", str(tmp_path)])
    assert r.returncode == 1

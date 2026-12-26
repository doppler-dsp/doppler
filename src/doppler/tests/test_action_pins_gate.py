"""`scripts/check_action_pins.py` over seeded trees (doppler#4152).

An action pinned by a tag or a branch runs whatever that points at on the
day. Each refusal below seeds one workflow and points ``--root`` at it; the
live tree goes through ``make lint-action-pins``, the target CI runs.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_action_pins.py"
SHA = "3d3c42e5aac5ba805825da76410c181273ba90b1"
WORKFLOW = ".github/workflows/w.yml"
COMPOSITE = ".github/actions/a/action.yml"


def _run(
    root: Path, step: str, rel: str = WORKFLOW
) -> subprocess.CompletedProcess[str]:
    """The gate over a tree whose one file holds ``step``."""
    f = root / rel
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(f"jobs:\n  j:\n    steps:\n      - {step}\n")
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root)],
        capture_output=True,
        text=True,
    )


@pytest.mark.parametrize(
    "step",
    [
        f"uses: actions/checkout@{SHA}  # v7.0.1",
        f'uses: "actions/checkout@{SHA}" # v7.0.1',
        f"uses: github/codeql-action/init@{SHA}  # v4.1.0",
        "uses: ./.github/actions/setup-uv",
        f"uses: docker://alpine@sha256:{'0' * 64}",
    ],
)
def test_a_pinned_action_passes(tmp_path: Path, step: str) -> None:
    r = _run(tmp_path, step)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "OK -- 1 `uses:`" in r.stdout


@pytest.mark.parametrize(
    ("step", "said"),
    [
        # A tag, a major tag, and the branch that published to PyPI.
        ("uses: actions/checkout@v7.0.1", "not pinned"),
        ("uses: actions/checkout@v7", "not pinned"),
        ("uses: pypa/gh-action-pypi-publish@release/v1", "not pinned"),
        ("uses: actions/checkout@main  # v7.0.1", "not pinned"),
        # Not a whole commit id, and no ref at all.
        (f"uses: actions/checkout@{SHA[:12]}  # v7.0.1", "not pinned"),
        ("uses: actions/checkout", "not pinned"),
        ("uses: docker://alpine:3.22", "not pinned"),
        # A line pattern would miss these two spellings.
        ("{name: x, uses: actions/checkout@v7}", "not pinned"),
        ("uses:\n          actions/checkout@v7", "not pinned"),
        # A block scalar that ends the file: its end mark is past the text.
        ("uses: >-\n          actions/checkout@v7", "not pinned"),
        (f"uses: >-\n          actions/checkout@{SHA}", "does not end with"),
        # The commit, but no version a reader or dependabot can use.
        (f"uses: actions/checkout@{SHA}", "does not end with its version"),
        (f"uses: actions/checkout@{SHA}  # v7", "does not end with"),
        (f"uses: actions/checkout@{SHA}  # pinned", "does not end with"),
        (f"uses: actions/checkout@{SHA}  # v7.0.1 (node)", "does not end"),
    ],
)
def test_any_other_pin_is_refused(
    tmp_path: Path, step: str, said: str
) -> None:
    r = _run(tmp_path, step)
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"{WORKFLOW}:" in r.stdout
    assert said in r.stdout


def test_a_composite_action_is_read(tmp_path: Path) -> None:
    r = _run(tmp_path, "uses: actions/cache@v6", rel=COMPOSITE)
    assert r.returncode == 1, r.stdout + r.stderr
    assert COMPOSITE in r.stdout


def test_a_script_that_mentions_uses_is_not_an_action(tmp_path: Path) -> None:
    r = _run(
        tmp_path,
        f"uses: actions/checkout@{SHA}  # v7.0.1\n"
        "      # uses: actions/cache@v6\n"
        '      - run: "echo uses: actions/cache@v6"',
    )
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_tree_with_no_uses_checked_nothing(tmp_path: Path) -> None:
    r = _run(tmp_path, "run: make")
    assert r.returncode == 1, r.stdout + r.stderr
    assert "nothing was checked" in r.stdout


def test_the_live_tree_passes_through_make() -> None:
    """The real target, over every workflow, the vendored ones included."""
    r = subprocess.run(
        ["make", "-s", "-C", str(REPO), "lint-action-pins"],
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stdout + r.stderr
    assert "check_action_pins: OK" in r.stdout

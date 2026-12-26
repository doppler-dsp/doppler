"""The noise rule in `scripts/check_tests_ssot.py`, over a planted tree.

A harness or test takes its Gaussian noise from the library's awgn. The
files that drew their own from `dp_rng_test.h` when the rule arrived are on
`scripts/.harness-noise`, which may only shrink (doppler#937).

Each case writes a small tree and points the module at it, because a rule
that can only run against the real one cannot be seen to fail.
"""

from __future__ import annotations

import importlib.util
import subprocess
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

SCRIPT = repo_root(__file__) / "scripts" / "check_tests_ssot.py"
HARNESS = "native/validation/new_ber.c"
TEST = "native/tests/foo/test_foo_core.c"
LIST = "scripts/.harness-noise"


def _gate(
    root: Path, monkeypatch: pytest.MonkeyPatch, files: dict[str, str]
) -> ModuleType:
    """The module, reading `files` written under `root`."""
    for d in ("native/tests", "native/validation", "scripts"):
        (root / d).mkdir(parents=True, exist_ok=True)
    for rel, text in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_text(text, encoding="utf-8")
    monkeypatch.syspath_prepend(str(SCRIPT.parent))
    spec = importlib.util.spec_from_file_location("check_tests_ssot", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    monkeypatch.setattr(mod, "ROOT", root)
    monkeypatch.setattr(mod, "TESTS", root / "native/tests")
    monkeypatch.setattr(
        mod, "RNG_DIRS", (root / "native/tests", root / "native/validation")
    )
    monkeypatch.setattr(mod, "NOISE_LIST", root / LIST)
    return mod


@pytest.mark.parametrize("rel", [HARNESS, TEST])
@pytest.mark.parametrize("draw", ["dp_gauss", "dp_gauss64", "dp_cgauss"])
def test_a_new_file_with_its_own_noise_is_refused(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, rel: str, draw: str
) -> None:
    mod = _gate(tmp_path, monkeypatch, {rel: f"x += s * {draw} (&st);\n"})
    (line,) = mod.harness_noise()
    assert line.startswith(f"{rel}: ")
    assert "dp_awgn_generate" in line


@pytest.mark.parametrize(
    "text",
    [
        "dp_awgn_generate (g, n, x, n);\n",
        "int b = dp_bit (&st);\ndouble u = dp_uni (&st);\n",
        "/* not dp_cgauss (&st), which moves the stream */\n",
    ],
)
def test_awgn_a_bit_and_a_comment_pass(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, text: str
) -> None:
    mod = _gate(tmp_path, monkeypatch, {HARNESS: text})
    assert mod.harness_noise() == []


def test_a_listed_file_passes_and_needs_its_reason(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    files = {
        HARNESS: "x += dp_cgauss (&st);\n",
        LIST: f"{HARNESS} | feeds a report\n",
    }
    mod = _gate(tmp_path, monkeypatch, files)
    assert mod.harness_noise() == []
    (tmp_path / LIST).write_text(f"{HARNESS}\n", encoding="utf-8")
    (line,) = mod.harness_noise()
    assert "has no reason" in line


def test_a_converted_file_must_leave_the_list(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    files = {
        HARNESS: "dp_awgn_generate (g, n, x, n);\n",
        LIST: f"{HARNESS} | feeds a report\n",
    }
    (line,) = _gate(tmp_path, monkeypatch, files).harness_noise()
    assert "stale" in line


def test_the_list_cannot_grow(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    mod = _gate(tmp_path, monkeypatch, {LIST: "a.c | why\n"})
    git = ["git", "-C", str(tmp_path), "-c", "user.name=t"]
    git += ["-c", "user.email=t@t", "-c", "commit.gpgsign=false"]
    for args in (["init", "-q"], ["add", "-A"], ["commit", "-qm", "base"]):
        subprocess.run([*git, *args], check=True, capture_output=True)
    assert mod.ratchet_added(mod.NOISE_LIST, "HEAD") == []
    (tmp_path / LIST).write_text("a.c | why\nb.c | why\n", encoding="utf-8")
    (line,) = mod.ratchet_added(mod.NOISE_LIST, "HEAD")
    assert "'b.c' ADDED" in line

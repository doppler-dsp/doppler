"""A release is measured and stamped on the interpreter the last one used.

The v0.89.0 set was first measured on the system CPython 3.14.10 instead of
the pinned 3.13.13 (#3647), and bench-preflight passed it, because the
preflight compares files and not interpreters (#3648). The gate here is the
one decision both release call sites share, `bench_report.check_interpreter`:
bench_interleaved.py asks it after its two builds and before any pass, and
bench_report.py asks it before it stamps a set. It reads the interpreter the
last published set's machine_info recorded -- the same two fields
pytest-benchmark writes -- and refuses a difference unless the make
override BENCH_PYTHON_CHANGE=1 says the change is intended, in which case the
set records it in doppler_meta.interpreter_changed.

Each test is one decision with its own failing case: the same interpreter
passes, a different version and a different compiler string refuse, the
override passes and is recorded, a first set has nothing to compare with,
and the baseline is the newest OTHER set. The last test drives
bench_interleaved.main itself, to hold that the refusal comes before a
single pass is measured.
"""

from __future__ import annotations

import importlib.util
import json
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

    import pytest

SCRIPTS = repo_root(__file__) / "scripts"
OLD = {"python_version": "3.13.13", "python_compiler": "Clang 22.1.3 "}
SAME = dict(OLD)
OTHER_VERSION = {
    "python_version": "3.14.10",
    "python_compiler": "Clang 22.1.3 ",
}
OTHER_COMPILER = {
    "python_version": "3.13.13",
    "python_compiler": "GCC 16.2.1 ",
}


def _load(name: str) -> ModuleType:
    """Import a script under scripts/ by path (scripts/ is no package)."""
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            name, SCRIPTS / f"{name}.py"
        )
        assert spec and spec.loader
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    finally:
        sys.path.remove(str(SCRIPTS))


def _publish(
    root: Path, version: str, machine: dict | None, files=("native.json",)
):
    """A published set whose python snapshots record ``machine``."""
    dst = root / version
    dst.mkdir(parents=True)
    for name in files:
        body = {"benchmarks": []}
        if machine is not None:
            body["machine_info"] = machine
        (dst / name).write_text(json.dumps(body), encoding="utf-8")


def test_the_same_interpreter_passes(tmp_path: Path) -> None:
    """Nothing changed, so nothing is recorded and nothing refuses."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", OLD)
    assert bench.check_interpreter(SAME, "v1.1.0", False, tmp_path) == (
        None,
        None,
    )


def test_a_different_version_refuses_naming_both_and_the_override(
    tmp_path: Path,
) -> None:
    """The one sentence names both interpreters and the way to proceed."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", OLD)
    change, refusal = bench.check_interpreter(
        OTHER_VERSION, "v1.1.0", False, tmp_path
    )
    assert change is None
    assert refusal is not None
    assert "3.14.10" in refusal and "3.13.13" in refusal
    assert "v1.0.0" in refusal
    assert "BENCH_PYTHON_CHANGE=1" in refusal


def test_a_different_compiler_string_refuses(tmp_path: Path) -> None:
    """Same version on another compiler is a different interpreter."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", OLD)
    change, refusal = bench.check_interpreter(
        OTHER_COMPILER, "v1.1.0", False, tmp_path
    )
    assert change is None
    assert refusal is not None and "GCC 16.2.1" in refusal


def test_the_override_passes_and_is_recorded(tmp_path: Path) -> None:
    """With the override the change passes and names both sides, and the
    set's doppler_meta carries it."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", OLD)
    change, refusal = bench.check_interpreter(
        OTHER_VERSION, "v1.1.0", True, tmp_path
    )
    assert refusal is None
    assert change == {
        "from": OLD,
        "to": OTHER_VERSION,
        "since": "v1.0.0",
    }
    meta = bench.collect_meta(
        {}, "cc", "", "abc", "", interpreter_changed=change
    )
    assert meta["interpreter_changed"] == change


def test_the_first_set_ever_passes(tmp_path: Path) -> None:
    """No earlier set, so there is nothing to change from."""
    bench = _load("bench_report")
    assert bench.check_interpreter(
        OTHER_VERSION, "v1.0.0", False, tmp_path
    ) == (
        None,
        None,
    )
    assert bench.check_interpreter(
        OTHER_VERSION, "v1.0.0", False, tmp_path / "absent"
    ) == (None, None)


def test_the_set_being_published_is_not_its_own_baseline(
    tmp_path: Path,
) -> None:
    """Re-publishing v1.0.0 compares with the sets before it, not with
    the copy it is about to overwrite."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", OTHER_VERSION)
    assert bench.check_interpreter(OLD, "v1.0.0", False, tmp_path) == (
        None,
        None,
    )


def test_the_newest_other_set_is_the_baseline(tmp_path: Path) -> None:
    """Versions compare as numbers, so v0.10.0 is newer than v0.9.0, and
    a set measured on a different interpreter earlier does not count."""
    bench = _load("bench_report")
    _publish(tmp_path, "v0.9.0", OTHER_VERSION)
    _publish(tmp_path, "v0.10.0", OLD)
    assert bench.last_published_interpreter("v0.11.0", tmp_path) == {
        **OLD,
        "since": "v0.10.0",
    }


def test_a_set_with_no_python_snapshot_is_no_baseline(tmp_path: Path) -> None:
    """A C-only set records no interpreter, so it cannot be compared."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", None, files=("native-c.json",))
    assert bench.last_published_interpreter("v1.1.0", tmp_path) is None


def test_bench_interleaved_refuses_before_any_pass(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    """The refusal comes after the builds and before the first pass: a
    different interpreter costs the builds, never the hour of measuring."""
    bench = _load("bench_report")
    inter = _load("bench_interleaved")
    published = tmp_path / "published"
    _publish(published, "v1.0.0", OLD)
    monkeypatch.setattr(bench, "PUBLISHED", str(published))
    monkeypatch.setattr(inter, "PUBLISHED", str(published))
    # The launcher's interpreter gate reads its own imported check_interpreters
    # and defaults to the checkout's benchmarks/published; pin it to this root.
    real_check = inter.check_interpreters
    monkeypatch.setattr(
        inter,
        "check_interpreters",
        lambda ids, ver, ov, root=None: real_check(
            ids, ver, ov, root=str(published)
        ),
    )

    repo = tmp_path / "repo"
    repo.mkdir()
    for args in (
        ["init", "-q"],
        [
            "-c",
            "user.email=t@t",
            "-c",
            "user.name=t",
            "commit",
            "-q",
            "--allow-empty",
            "-m",
            "x",
        ],
    ):
        subprocess.run(["git", *args], cwd=repo, check=True)
    monkeypatch.setattr(inter, "REPO", str(repo))
    monkeypatch.setattr(inter, "clear_published_copies", lambda base: 0)
    monkeypatch.setattr(inter, "machine_not_ready", lambda: [])
    monkeypatch.setattr(inter.bench_media, "problems", lambda: [])
    monkeypatch.setattr(inter, "_provenance", lambda commit, base: "ok")
    monkeypatch.setattr(
        inter,
        "setup_worktree",
        lambda build, commit: str(tmp_path / build),
    )
    monkeypatch.setattr(inter, "_remove_worktrees", lambda wts: None)
    monkeypatch.setattr(inter, "python_identity", lambda python: OTHER_VERSION)

    def no_pass(*args, **kwargs):
        raise AssertionError("a pass ran past the interpreter refusal")

    monkeypatch.setattr(inter, "bench_once", no_pass)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "1.1.0"])
    assert inter.main() == 2
    out = capsys.readouterr().out
    assert "3.14.10" in out and "BENCH_PYTHON_CHANGE=1" in out


def test_publish_refuses_a_snapshot_measured_on_another_interpreter(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    """The publish path asks the same gate: a snapshot whose machine_info
    names another interpreter than the last set is not stamped, and nothing
    is written for it."""
    bench = _load("bench_report")
    published = tmp_path / "published"
    _publish(published, "v1.0.0", OLD)
    local = tmp_path / "local"
    local.mkdir()
    snapshot = {"machine_info": OTHER_VERSION, "benchmarks": []}
    (local / "tag.json").write_text(json.dumps(snapshot), encoding="utf-8")
    (local / "tag-c.json").write_text(
        json.dumps({"benchmarks": []}), encoding="utf-8"
    )
    monkeypatch.setattr(bench, "LOCAL", str(local))
    monkeypatch.setattr(bench, "PUBLISHED", str(published))
    monkeypatch.setattr(bench, "missing_components", lambda c: [])
    monkeypatch.setattr(bench, "build_info", lambda: ("cc", ""))
    monkeypatch.setattr(bench, "_git_short_sha", lambda: "abc")

    assert bench.cmd_publish("1.1.0", "portable") == 1
    assert "BENCH_PYTHON_CHANGE=1" in capsys.readouterr().out
    assert not (published / "v1.1.0").exists()

    assert bench.cmd_publish("1.1.0", "portable", python_change=True) == 0
    stamped = json.loads(
        (published / "v1.1.0" / "portable.json").read_text(encoding="utf-8")
    )
    assert stamped["doppler_meta"]["interpreter_changed"]["from"] == OLD


def test_each_build_is_checked_and_the_two_must_agree(
    tmp_path: Path,
) -> None:
    """Each build's own venv is checked against the last set, and the two
    builds must agree. A patch version apart refuses (3.13.13 against
    3.13.14), naming the build whose venv differs. Two builds that match the
    baseline but differ from each other refuse too, even with the override."""
    bench = _load("bench_report")
    _publish(tmp_path, "v1.0.0", OLD)
    patch = {"python_version": "3.13.14", "python_compiler": "Clang 22.1.3 "}

    change, refusal = bench.check_interpreters(
        {"portable": OLD, "native": patch}, "v1.1.0", False, tmp_path
    )
    assert change is None
    assert refusal is not None
    assert refusal.startswith("the native build's .venv:")
    assert "3.13.14" in refusal and "3.13.13" in refusal

    change, refusal = bench.check_interpreters(
        {"portable": OLD, "native": OLD}, "v1.1.0", False, tmp_path
    )
    assert refusal is None and change is None

    change, refusal = bench.check_interpreters(
        {"portable": patch, "native": OLD}, "v1.1.0", True, tmp_path
    )
    assert change is None
    assert refusal is not None and "different interpreters" in refusal

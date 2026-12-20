"""`make bench-interleaved` leaves its exit code where a watcher can wait.

The release bench run takes most of an hour and is launched in the
background over ssh. Its only outward signal used to be the process, and a
remote ``pgrep -f`` always matches the ssh shell that carries the pattern,
so a watcher read "running" after the run had already FAILED -- v0.77.0's
run sat unnoticed for hours that way (#2681, #2675).

The target now writes ``<VERSION>.log`` and, last, ``<VERSION>.rc`` under
``BENCH_RUN_DIR``. These tests drive the real recipe with ``UV`` swapped for
a stub, so nothing is built or measured: they hold that the file holds the
run's exact code on failure and on success, that make's own exit agrees,
and that a previous run's file is gone before the new run starts.
"""

from __future__ import annotations

import os
import re
import stat
import subprocess
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._python_patch import off_patch
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

# The recipe is POSIX sh and UV is swapped for a `#!/bin/sh` stub, which
# make on Windows cannot exec; bench-interleaved itself runs only on a POSIX
# bench box (cpufreq, git worktrees).
pytestmark = posix_only("execs a #!/bin/sh stub through a POSIX-sh recipe")

REPO = repo_root(__file__)
VERSION = "9.9.9"

#: Stands in for uv: says whether a stale .rc is visible while the run is
#: in progress, then exits with $CODE.
STUB = """#!/bin/sh
[ -e "$RC" ] && echo "stale-rc-visible"
echo "stub ran: $*"
exit "$CODE"
"""


def _read(path: Path) -> str:
    return path.read_text(encoding="utf-8").strip()


def _declared_bench_python() -> str:
    """The `[bench] python` the repo declares, read from its one home."""
    text = (REPO / "benchmarks" / "machines.toml").read_text(encoding="utf-8")
    m = re.search(r'^python = "(3\.\d+\.\d+)"', text, re.MULTILINE)
    assert m, "benchmarks/machines.toml declares no [bench] python"
    return m.group(1)


def _stub_venv(tmp_path: Path, version: str) -> Path:
    """A venv whose python reports ``version``: what bench-interpreter reads.

    The target's prerequisite asks the venv's own interpreter for its patch
    (python_versions.venv_patch), so the stand-in answers that question and
    nothing else; the rest of the recipe runs the stub uv.
    """
    venv = tmp_path / "venv"
    (venv / "bin").mkdir(parents=True)
    py = venv / "bin" / "python"
    py.write_text(f"#!/bin/sh\necho {version}\n", encoding="utf-8")
    py.chmod(py.stat().st_mode | stat.S_IXUSR)
    return venv


def _run(
    tmp_path: Path,
    code: int,
    venv_version: str | None = None,
    bench_uv_bin: Path | None = None,
) -> subprocess.CompletedProcess[str]:
    """Run the real `make bench-interleaved` with uv stubbed.

    The venv is on the declared interpreter unless ``venv_version`` says
    otherwise, so the bench-interpreter check is the real one and passes or
    refuses on the venv's own answer. BENCH_UV_BIN is the directory holding
    the uv stub, so the pin check passes unless ``bench_uv_bin`` names an
    empty directory: the launch proceeds only when a pin is there, as it
    must on a box that ran bench-ready.
    """
    stub = tmp_path / "uv"
    stub.write_text(STUB, encoding="utf-8")
    stub.chmod(stub.stat().st_mode | stat.S_IXUSR)
    runs = tmp_path / "runs"
    venv = _stub_venv(tmp_path, venv_version or _declared_bench_python())
    env = {
        **os.environ,
        "RC": str(runs / f"{VERSION}.rc"),
        "CODE": str(code),
        "UV_PROJECT_ENVIRONMENT": str(venv),
        "BENCH_UV_BIN": str(bench_uv_bin or tmp_path),
    }
    env.pop("MAKEFLAGS", None)
    return subprocess.run(
        [
            "make",
            "-s",
            "bench-interleaved",
            f"VERSION={VERSION}",
            f"UV={stub}",
            # The stub is no answer to "which interpreter", and the recipe's
            # own check runs on that answer (PY3).
            "PYTHON_EXECUTABLE=python3",
            f"BENCH_RUN_DIR={runs}",
        ],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )


@pytest.mark.parametrize("code", [0, 3])
def test_the_rc_file_holds_the_runs_exit_code(
    tmp_path: Path, code: int
) -> None:
    r = _run(tmp_path, code)
    runs = tmp_path / "runs"
    assert _read(runs / f"{VERSION}.rc") == str(code)
    assert (r.returncode == 0) == (code == 0), r.stderr
    log = _read(runs / f"{VERSION}.log")
    assert f"run python scripts/bench_interleaved.py {VERSION}" in log
    assert not (runs / f"{VERSION}.rc.tmp").exists()


def test_a_previous_runs_rc_is_gone_before_the_run_starts(
    tmp_path: Path,
) -> None:
    runs = tmp_path / "runs"
    runs.mkdir()
    (runs / f"{VERSION}.rc").write_text("0\n", encoding="utf-8")
    _run(tmp_path, 3)
    log = _read(runs / f"{VERSION}.log")
    assert "stale-rc-visible" not in log
    assert _read(runs / f"{VERSION}.rc") == "3"


@pytest.mark.skipif(
    not os.path.exists("/proc/loadavg"),
    reason="the launch load is read from /proc, which only Linux has",
)
def test_the_log_opens_with_the_load_and_processes_at_launch(
    tmp_path: Path,
) -> None:
    """The run records what was running when it launched (#3668 follow-up).

    Failing case: a log that starts at the stub's own output would not say
    what a box was doing, so the load question has no answer next time.
    Sabotage: drop the two `echo` lines from the recipe and this goes red.
    """
    _run(tmp_path, 0)
    log = _read(tmp_path / "runs" / f"{VERSION}.log")
    assert log.startswith("launch load (1/5/15 min): "), log[:200]
    assert "launch processes (by CPU):" in log


def test_a_refused_launch_writes_its_exit_code_and_its_reason(
    tmp_path: Path,
) -> None:
    """A refused bench-interleaved launch leaves its exit code and its reason.

    The release launches this target in the background and polls for the .rc,
    then reads the log. A refusal that wrote neither would leave the poll
    waiting, so the refusal runs inside the block that writes both.

    Failing case: a venv one patch past the declared interpreter. The .rc must
    hold the nonzero exit, and the log must name the refusal. Sabotage: make
    bench-interleaved depend on bench-interpreter, so the check runs before
    the recipe; neither file is written and this goes red.
    """
    off = off_patch(_declared_bench_python())
    result = _run(tmp_path, 0, venv_version=off)
    assert result.returncode != 0
    runs = tmp_path / "runs"
    rc = _read(runs / f"{VERSION}.rc")
    assert rc != "0" and rc.isdigit(), rc
    log = _read(runs / f"{VERSION}.log")
    assert f"runs {off}" in log, log


def test_a_launch_with_no_pin_refuses_through_the_rc_path(
    tmp_path: Path,
) -> None:
    """No pinned uv at BENCH_UV_BIN: the launch is refused the same way as any
    other refusal. The .rc holds the nonzero exit and the log names the
    missing pin and `make bench-ready`.

    Failing case: a box that never ran bench-ready. Sabotage: move the pin
    test back to a prerequisite of bench-interleaved; neither file is written
    and this goes red, as the interpreter-check refusal test does.
    """
    empty = tmp_path / "no-pin"
    empty.mkdir()
    result = _run(tmp_path, 0, bench_uv_bin=empty)
    assert result.returncode != 0
    runs = tmp_path / "runs"
    rc = _read(runs / f"{VERSION}.rc")
    assert rc != "0" and rc.isdigit(), rc
    log = _read(runs / f"{VERSION}.log")
    assert "bench-pin-check: no pinned uv at" in log, log
    assert "make bench-ready" in log, log
    assert "run python scripts/bench_interleaved.py" not in log, log


def test_a_stale_rc_does_not_survive_a_refused_launch(tmp_path: Path) -> None:
    """A refused launch leaves its own .rc, not a 0 from an earlier run.

    This pins the compound case: the `rm -f` of the old .rc removed and the
    check moved to a prerequisite, so the refusal writes nothing and an earlier
    run's 0 survives to be read as this run's result. Removing the `rm` alone
    is not caught here, since the refusal overwrites the stale file itself;
    test_a_previous_runs_rc_is_gone_before_the_run_starts catches that.
    """
    off = off_patch(_declared_bench_python())
    runs = tmp_path / "runs"
    runs.mkdir()
    (runs / f"{VERSION}.rc").write_text("0\n", encoding="utf-8")
    _run(tmp_path, 0, venv_version=off)
    assert _read(runs / f"{VERSION}.rc") != "0"

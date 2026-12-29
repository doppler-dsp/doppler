"""``scripts/windows-nats-suite.ps1`` is red when a nats:// test did not run.

The four C tests that need a NATS broker skip without one, and ctest counts
a skip as a pass, so the Windows jobs were green with none of them run
(#3907). The script runs the suite with ``bootstrap.toml``'s broker up and
reads ctest's lines for the four. Here it runs as a CI step runs it, with
``nats-server`` and ``make`` replaced by functions, so the test needs
PowerShell 7 and not Windows.
"""

from __future__ import annotations

import re
import shutil
import subprocess
from typing import TYPE_CHECKING

import pytest
import yaml

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

ROOT = repo_root(__file__)
SCRIPT = "scripts/windows-nats-suite.ps1"
WORKFLOWS = sorted((ROOT / ".github" / "workflows").glob("*.y*ml"))
NEED = (
    "test_wfm_sink",
    "test_stream_nats_core",
    "test_stream_nats_close",
    "test_tlm_sink",
)

#: A box on which the script passes: each ``$box`` value is what one of the
#: replaced programs answers, and each case below spoils one.
BOX = r"""
$boxHas = $true
$boxVersion = '@PIN@'
$boxUp = 0
$boxTest = 0
$boxSkip = ''
function Get-Command {
    param([string]$Name, $CommandType, $ErrorAction)
    if ($boxHas) { [pscustomobject]@{ Source = 'Invoke-Nats' } }
}
function Invoke-Nats { "nats-server: v$boxVersion" }
function make {
    Write-Output "make $args, require=$env:NATS_STREAMS_REQUIRE."
    $global:LASTEXITCODE = 0
    if ("$args" -eq 'nats-up') { $global:LASTEXITCODE = $boxUp }
    if ("$args" -eq 'test') {
        $i = 0
        foreach ($n in @NEED@) {
            $i++
            $how = if ($n -eq $boxSkip) { '***Skipped' } else { '   Passed' }
            "$i/4 Test  #${i}: $n ......$how    0.01 sec"
        }
        $global:LASTEXITCODE = $boxTest
    }
}
"""

#: What spoils the box, the start of the message, and whether the suite ran.
CASES = {
    "no-program": ("$boxHas = $false", "no nats-server", False),
    "other-version": (
        "$boxVersion = '2.10.2'",
        "nats-server is 'nats-server: v2.10.2'",
        False,
    ),
    "no-broker": ("$boxUp = 3", "make nats-up exited 3", False),
    "suite-fails": ("$boxTest = 2", "make test exited 2", True),
    **{
        f"skipped-{name}": (
            f"$boxSkip = '{name}'",
            f"did not run, with a broker up: {name}",
            True,
        )
        for name in NEED
    },
}


def _pin() -> str:
    """The version the Linux command of the same group installs."""
    text = (ROOT / "bootstrap.toml").read_text(encoding="utf-8")
    pins = set(re.findall(r'"v=([0-9.]+); d=\$\{NATS_BIN_DIR', text))
    assert len(pins) == 1, pins
    return pins.pop()


def _step(tmp: Path, spoil: str) -> subprocess.CompletedProcess[str]:
    """Run the script in a step, as GitHub runs ``shell: pwsh``."""
    exe = shutil.which("pwsh")
    if exe is None:
        pytest.skip("no pwsh (PowerShell 7) on PATH")
    names = "@(" + ", ".join(f"'{n}'" for n in NEED) + ")"
    box = BOX.replace("@PIN@", _pin()).replace("@NEED@", names)
    step = tmp / "step.ps1"
    step.write_text(
        "$ErrorActionPreference = 'stop'\n"
        f"{box}\n{spoil}\n./{SCRIPT} -Log '{tmp / 'make-test.log'}'\n"
        "$rc = $LASTEXITCODE\n"
        'Write-Output "after, require=$env:NATS_STREAMS_REQUIRE."\n'
        "exit $rc\n",
        encoding="utf-8",
    )
    return subprocess.run(
        [exe, "-command", f". '{step}'"],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )


def test_the_four_ran_and_the_step_is_green(tmp_path: Path) -> None:
    """The control: with nothing spoiled, the script passes."""
    run = _step(tmp_path, "")
    assert run.returncode == 0, run.stdout + run.stderr
    assert "::error::" not in run.stdout
    assert f"ran with the broker: {', '.join(NEED)}" in run.stdout
    assert "make nats-down" in run.stdout


def test_the_broker_is_required_for_the_suite_only(tmp_path: Path) -> None:
    """``make test`` must find a broker; what the caller runs next need not.

    Left set, the variable refused the ``make test-python`` that follows in
    the ``bootstrap-winget`` job, whose broker is stopped by then.
    """
    run = _step(tmp_path, "$env:NATS_STREAMS_REQUIRE = $null")
    assert "make test, require=1." in run.stdout, run.stdout + run.stderr
    assert "after, require=." in run.stdout


@pytest.mark.parametrize("case", CASES)
def test_a_fault_is_named_and_red(tmp_path: Path, case: str) -> None:
    """Each fault is red under its own name, and the broker is stopped."""
    spoil, says, ran = CASES[case]
    run = _step(tmp_path, spoil)
    assert f"::error::{says}" in run.stdout, run.stdout + run.stderr
    assert run.returncode == 1
    assert ("make test, " in run.stdout) == ran
    assert ("make nats-down" in run.stdout) == ran


def bare_suites(text: str) -> list[str]:
    """The Windows jobs of a workflow that run ``make test`` by itself."""
    jobs = (yaml.safe_load(text) or {}).get("jobs", {})
    return [
        name
        for name, job in jobs.items()
        if "windows" in str(job.get("runs-on", ""))
        and any(
            re.search(r"(?m)^\s*make test(?=\s|$)", str(s.get("run", "")))
            for s in job.get("steps", [])
        )
    ]


def test_every_windows_suite_has_the_broker() -> None:
    """No Windows job runs the C suite around the script."""
    texts = [w.read_text(encoding="utf-8") for w in WORKFLOWS]
    assert sum(t.count(SCRIPT) for t in texts) >= 3
    assert [j for t in texts for j in bare_suites(t)] == []


@pytest.mark.parametrize(
    ("runner", "run", "seen"),
    [
        ("windows-latest", "make test", ["j"]),
        ("windows-11-arm", "make build\n  make test 2>&1", ["j"]),
        ("windows-latest", "make test-python", []),
        ("ubuntu-latest", "make test", []),
    ],
)
def test_a_bare_suite_is_seen(runner: str, run: str, seen: list[str]) -> None:
    """The reader sees ``make test`` on Windows, and nothing else."""
    job = {"runs-on": runner, "steps": [{"run": run}]}
    assert bare_suites(yaml.safe_dump({"jobs": {"j": job}})) == seen

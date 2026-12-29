"""Each Path guard of ``scripts/windows-plain-shell.ps1`` ends the CI step.

The Windows jobs dot-source that script to give a runner the PATH of a
provisioned box, and its guards stop a run that would prove nothing. They
stopped with ``exit 1``, which in a dot-sourced script leaves only that
script: the ``::error::`` line was printed, the step went on and passed
(#3917).

So the script is run here as a job runs it: a step file with the two lines
GitHub adds to a ``shell: pwsh`` step, started by GitHub's own command line,
with the one line that starts the Path phase. Every workflow step that starts
it is held to that line, so what is run here is what runs there: started any
other way, the phase changes a scope of its own and the step keeps the
runner's PATH. What each guard looks at is
replaced by a function of the same name in the step, which PowerShell finds
before the real command, so the test needs PowerShell 7 and not Windows.

Two more rules are held here, since they read the same workflows:
``MSVC_ARCH`` is set per job, and just-runit is one commit in every job,
Windows or not.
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
SCRIPT = ROOT / "scripts" / "windows-plain-shell.ps1"
WORKFLOWS = sorted((ROOT / ".github" / "workflows").glob("*.y*ml"))
JUST_RUNIT = "just-buildit/just-runit"
#: The one way a step starts the Path phase: dot-sourced.
DOT = ". ./scripts/windows-plain-shell.ps1 -Phase Path"
WENT_ON = "the step went on"

#: A box on which every Path guard holds. ``$boxHas`` is what is on PATH,
#: ``$boxPy3`` what python3 prints and ``$boxCsc`` how the compiler of the
#: stand-in exits; each case below spoils one of them. The names start with
#: ``box`` because a dot-sourced script writes its own variables over the
#: step's.
BOX = r"""
$boxHas = @('make', 'uv', 'git', 'python3')
$boxPy3 = ''
$boxCsc = 0
function Get-Command {
    param([string[]]$Name, [switch]$All, $ErrorAction)
    $Name | Where-Object { $_ -in $boxHas } |
        ForEach-Object { [pscustomobject]@{ Name = $_; Source = "x\$_" } }
}
function python3 { $boxPy3 }
function uv { }
function Invoke-Csc {
    Set-Content "$env:RUNNER_TEMP/store-stub/python3.exe" 'stand-in'
    $global:LASTEXITCODE = $boxCsc
}
$env:WINDIR = 'W:\none'
Set-Alias "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" Invoke-Csc
"""

#: What spoils the box, and the start of the guard's own message.
GUARDS = {
    "sh": ("$boxHas += 'sh'", "sh is on PATH"),
    "clang-cl": ("$boxHas += 'clang-cl'", "a clang-cl is still on PATH"),
    "stand-in": ("$boxCsc = 1", "csc could not build the stand-in"),
    "no-python3": (
        "$boxHas = $boxHas -ne 'python3'",
        "no python3 on PATH, not even the stand-in",
    ),
    "python3-runs": ("$boxPy3 = '1'", "python3 runs ("),
}


def _pwsh() -> str:
    """PowerShell 7 or later; the test skips on a machine without it."""
    exe = shutil.which("pwsh")
    if exe is None:
        pytest.skip("no pwsh (PowerShell 7) on PATH")
    return exe


def _step(tmp: Path, spoil: str) -> subprocess.CompletedProcess[str]:
    """Run the Path phase in a step, as GitHub runs ``shell: pwsh``."""
    # The last command of a real step succeeds, so nothing but the guard
    # itself can turn the step red.
    body = (
        f"$env:RUNNER_TEMP = '{tmp}'\n{BOX}\n{spoil}\n{DOT}\n"
        f"Write-Output '{WENT_ON}'\n$global:LASTEXITCODE = 0\n"
    )
    step = tmp / "step.ps1"
    step.write_text(
        "$ErrorActionPreference = 'stop'\n"
        + body
        + "if ((Test-Path -LiteralPath variable:\\LASTEXITCODE)) "
        "{ exit $LASTEXITCODE }\n",
        encoding="utf-8",
    )
    return subprocess.run(
        [_pwsh(), "-command", f". '{step}'"],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )


def test_a_provisioned_box_passes_and_the_step_goes_on(tmp_path: Path) -> None:
    """The control: with nothing spoiled, no guard fires."""
    run = _step(tmp_path, "")
    assert run.returncode == 0, run.stdout + run.stderr
    assert "::error::" not in run.stdout
    assert WENT_ON in run.stdout


@pytest.mark.parametrize("guard", GUARDS)
def test_a_guard_ends_the_step(tmp_path: Path, guard: str) -> None:
    """The guard names itself, the step stops there, and it is red."""
    spoil, says = GUARDS[guard]
    run = _step(tmp_path, spoil)
    assert f"::error::{says}" in run.stdout, run.stdout + run.stderr
    assert WENT_ON not in run.stdout
    assert run.returncode != 0


def test_every_path_guard_has_a_case() -> None:
    """A guard added to the Path phase needs its case in ``GUARDS``."""
    text = SCRIPT.read_text(encoding="utf-8")
    start = text.index("if ($Phase -eq 'Path') {")
    path = text[start : text.index("\n}\n", start)]
    said = re.findall(r"Stop-Plain ['\"]([^'\"]+)", path)
    assert len(said) == path.count("Stop-Plain") == len(GUARDS)
    for _, says in GUARDS.values():
        assert sum(s.startswith(says) for s in said) == 1, says


def path_starts(text: str) -> list[str]:
    """Every line of a workflow's ``run:`` steps that starts the Path phase.

    A line that runs the script and names neither other phase counts, so a
    start spelled some new way is still one, and is compared with ``DOT``.
    """
    jobs = (yaml.safe_load(text) or {}).get("jobs") or {}
    return [
        line.strip()
        for job in jobs.values()
        for step in job.get("steps") or []
        for line in str(step.get("run", "")).splitlines()
        if "windows-plain-shell.ps1" in line
        and not line.strip().startswith("#")
        and not re.search(r"-Phase\s+(Compiler|Venv)\b", line)
    ]


def test_every_workflow_starts_the_path_phase_the_tested_way() -> None:
    starts = {
        w.name: path_starts(w.read_text(encoding="utf-8")) for w in WORKFLOWS
    }
    assert sum(map(len, starts.values())), "no workflow runs the Path phase"
    other = [(w, s) for w, found in starts.items() for s in found if s != DOT]
    assert not other, f"not `{DOT}`: {other}"


@pytest.mark.parametrize(
    "line",
    [
        "./scripts/windows-plain-shell.ps1 -Phase Path",
        "pwsh -File scripts/windows-plain-shell.ps1 -Phase Path",
        "& ./scripts/windows-plain-shell.ps1 Path",
    ],
)
def test_a_start_that_is_not_dot_sourced_is_seen(line: str) -> None:
    """The case the rule above refuses: these leave the step's PATH alone."""
    step = f"jobs: {{j: {{steps: [{{run: '{line}'}}]}}}}"
    assert path_starts(step) == [line] != [DOT]


def test_no_workflow_sets_msvc_arch_for_all_its_jobs() -> None:
    """``MSVC_ARCH`` belongs to the job that builds for it.

    In the workflow's own ``env`` it reaches every Windows job in the file,
    and an x64 job then builds for ARM64 under its old name.
    """
    wide = [
        w.name
        for w in WORKFLOWS
        if "MSVC_ARCH"
        in (
            (yaml.safe_load(w.read_text(encoding="utf-8")) or {}).get("env")
            or {}
        )
    ]
    assert not wide, f"set MSVC_ARCH in the job's env, not in {wide}'s"


def just_runit_refs(text: str) -> list[str]:
    """The ref of every checkout of just-runit in a workflow, "" for none.

    A ``run:`` that names the repository gives "" as well: a clone there is
    at whatever its main branch is, and a commit in it is not data this can
    read. The isotime parity steps did that (#3938).
    """
    jobs = (yaml.safe_load(text) or {}).get("jobs") or {}
    refs = []
    for job in jobs.values():
        for step in job.get("steps") or []:
            with_ = step.get("with") or {}
            if with_.get("repository") == JUST_RUNIT:
                refs.append(str(with_.get("ref", "")))
            if JUST_RUNIT in str(step.get("run", "")):
                refs.append("")
    return refs


def test_every_job_checks_out_the_same_just_runit() -> None:
    """One commit, so an installer change reaches every job together, and a
    push to its main reaches none. docs/dev/ci.md says how it is bumped."""
    refs = [
        ref
        for w in WORKFLOWS
        for ref in just_runit_refs(w.read_text(encoding="utf-8"))
    ]
    assert refs, "no workflow checks out just-runit"
    assert "" not in refs, "just-runit without a ref, or cloned in a run:"
    assert len(set(refs)) == 1, f"several commits: {sorted(set(refs))}"
    assert re.fullmatch(r"[0-9a-f]{40}", refs[0]), f"not a commit: {refs[0]}"
    # The Windows 415 project runs the same installer on users' machines.
    project = (
        repo_root(__file__)
        / "example-projects/windows-consumer/ccsds-415/install-deps.ps1"
    ).read_text(encoding="utf-8")
    pin = re.search(r"^\$justRunit = '(\w+)'", project, re.MULTILINE)
    assert pin and pin[1] == refs[0], f"{pin and pin[1]} is not {refs[0]}"


@pytest.mark.parametrize(
    ("step", "refs"),
    [
        (f"with: {{repository: {JUST_RUNIT}, ref: abc}}", ["abc"]),
        (f"with: {{repository: {JUST_RUNIT}}}", [""]),
        (f"run: git clone https://github.com/{JUST_RUNIT}.git x", [""]),
        ("run: pwsh -File just-runit/src/just_runit/install-deps.ps1", []),
    ],
    ids=["ref", "no-ref", "clone", "use"],
)
def test_a_just_runit_without_a_commit_is_seen(
    step: str, refs: list[str]
) -> None:
    assert just_runit_refs(f"jobs: {{j: {{steps: [{{{step}}}]}}}}") == refs

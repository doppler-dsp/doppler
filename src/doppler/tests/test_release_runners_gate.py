"""The release workflow's runners are pinned, and the gate says so.

`scripts/check_release_runners.py` exists because of #3188: v0.84.0's
x86_64 PyPI smoke ran on `ubuntu-latest`, which had rolled to 26.04, where
`actions/setup-python` has no 3.9 -- after the wheels were published. The
cases seed a workflow, so the gate is tested without breaking the real one,
and each asserts it goes RED. The same script holds that ci.yml's
`wheel-smoke-windows` runs on the release's Windows labels; those cases edit
one label in a copy of the real workflow.
"""

from __future__ import annotations

import re
import subprocess
import sys
import textwrap
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_release_runners.py"


def _run(*args: object) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), *map(str, args)],
        capture_output=True,
        text=True,
        check=False,
    )


def _wf(tmp: Path, body: str) -> Path:
    f = tmp / "release.yml"
    f.write_text(textwrap.dedent(body), encoding="utf-8")
    return f


def test_a_pinned_workflow_passes(tmp_path: Path) -> None:
    r = _run(
        _wf(
            tmp_path,
            """
            jobs:
              a:
                runs-on: ubuntu-24.04
              b:
                strategy:
                  matrix:
                    arch:
                      - { tag: x86_64, runner: ubuntu-24.04 }
                      - { tag: win, runner: windows-2025 }
                      - { tag: arm, runner: windows-11-arm }
                runs-on: ${{ matrix.arch.runner }}
            # ubuntu-latest in a comment is prose, not a runner
            """,
        )
    )
    assert r.returncode == 0, r.stdout


def test_a_plain_runs_on_latest_is_refused(tmp_path: Path) -> None:
    r = _run(_wf(tmp_path, "jobs:\n  a:\n    runs-on: ubuntu-latest\n"))
    assert r.returncode == 1
    assert "ubuntu-latest" in r.stdout and "/jobs/a/runs-on" in r.stdout
    assert "early warning" in r.stdout  # the ci.yml asymmetry is stated


def test_a_matrix_entry_latest_is_refused(tmp_path: Path) -> None:
    r = _run(
        _wf(
            tmp_path,
            """
            jobs:
              s:
                strategy:
                  matrix:
                    arch:
                      - { tag: x86_64, runner: ubuntu-latest }
                      - { tag: win, runner: windows-latest }
                runs-on: ${{ matrix.arch.runner }}
            """,
        )
    )
    assert r.returncode == 1
    assert "ubuntu-latest" in r.stdout and "windows-latest" in r.stdout


def test_an_expression_carrying_latest_is_refused(tmp_path: Path) -> None:
    r = _run(
        _wf(
            tmp_path,
            "jobs:\n  a:\n    runs-on: ${{ inputs.x || 'macos-latest' }}\n",
        )
    )
    assert r.returncode == 1 and "macos-latest" in r.stdout


def test_the_real_workflows_pass() -> None:
    r = _run()
    assert r.returncode == 0, r.stdout


WORKFLOWS = REPO / ".github" / "workflows"
RELEASE = (WORKFLOWS / "release.yml").read_text(encoding="utf-8")
LABEL = re.compile(r"(?:runs-on|runner|os): (windows-[\w.-]+)")
SITES = [m.span(1) for m in LABEL.finditer(RELEASE)]


def test_every_windows_label_of_the_release_is_a_case() -> None:
    """The sabotage below is run once for each, so a label that LABEL missed,
    under another key say, would go untried. A Windows image's name goes on
    with a digit, which an archive's (windows-arm64) does not."""
    code = "\n".join(x.split("#")[0] for x in RELEASE.splitlines())
    assert SITES
    assert len(SITES) == len(re.findall(r"\bwindows-\d", code))


@pytest.mark.parametrize("site", range(len(SITES)))
def test_one_release_label_that_differs_is_refused(
    tmp_path: Path, site: int
) -> None:
    """Every place the real release.yml names the label, one at a time."""
    start, end = SITES[site]
    f = tmp_path / "release.yml"
    f.write_text(
        RELEASE[:start] + "windows-2025-vs2026" + RELEASE[end:],
        encoding="utf-8",
    )
    r = _run(f)
    assert r.returncode == 1, r.stdout
    assert "`windows-2025-vs2026`, which ci.yml's" in r.stdout


ROWS = [
    m.span(1)
    for m in re.finditer(
        r"\{ (?:tag|plat): win[\w-]*arm64, runner: (windows-11-arm)", RELEASE
    )
] + [
    m.span(1)
    for m in re.finditer(
        r"- os: (windows-11-arm)\n +plat: windows-arm64\n", RELEASE
    )
]


def test_every_arm64_row_of_the_release_is_a_case() -> None:
    """Every place the label stands is a row, so none goes untried below."""
    code = "\n".join(x.split("#")[0] for x in RELEASE.splitlines())
    assert len(ROWS) == code.count("windows-11-arm") > 0


@pytest.mark.parametrize("row", range(len(ROWS)))
def test_an_arm64_row_on_the_x64_label_is_refused(
    tmp_path: Path, row: int
) -> None:
    """Moved alone, it leaves both sets of labels as they were."""
    start, end = ROWS[row]
    f = tmp_path / "release.yml"
    f.write_text(
        RELEASE[:start] + "windows-2025" + RELEASE[end:], encoding="utf-8"
    )
    r = _run(f)
    assert r.returncode == 1, r.stdout
    assert "arm64 on `windows-2025`, which is another" in r.stdout


def test_a_smoke_label_the_release_dropped_is_refused(tmp_path: Path) -> None:
    f = tmp_path / "release.yml"
    f.write_text(
        RELEASE.replace("windows-11-arm", "windows-2025"), encoding="utf-8"
    )
    r = _run(f)
    assert r.returncode == 1, r.stdout
    assert "`windows-11-arm`, which release.yml does not run on" in r.stdout


def test_a_windows_label_with_no_platform_is_refused(tmp_path: Path) -> None:
    """The label decides the wheel's platform, so the table must know it."""
    release, ci = tmp_path / "release.yml", tmp_path / "ci.yml"
    text = (WORKFLOWS / "ci.yml").read_text(encoding="utf-8")
    for f, body in ((release, RELEASE), (ci, text)):
        f.write_text(
            body.replace("windows-2025", "windows-2031"), encoding="utf-8"
        )
    r = _run(release, "--ci", ci)
    assert r.returncode == 1, r.stdout
    assert "`windows-2031` has no platform in" in r.stdout


@pytest.mark.parametrize(
    ("runs_on", "says"),
    [
        ("windows-latest", "`windows-latest`, which release.yml does not"),
        ("ubuntu-24.04", "`windows-2025`, which ci.yml's wheel-smoke-windows"),
        (None, "ci.yml has no `wheel-smoke-windows` job"),
    ],
)
def test_a_wheel_smoke_off_the_release_label_is_refused(
    tmp_path: Path, runs_on: str | None, says: str
) -> None:
    """The real ci.yml, with only that job's label changed or its name."""
    ci = (WORKFLOWS / "ci.yml").read_text(encoding="utf-8")
    head, job, tail = ci.partition("\n  wheel-smoke-windows:\n")
    assert job
    if runs_on is None:
        job = "\n  wheel-smoke-renamed:\n"
    else:
        tail, n = re.subn(
            r"(?m)^    runs-on: .*$", f"    runs-on: {runs_on}", tail, count=1
        )
        assert n == 1
    f = tmp_path / "ci.yml"
    f.write_text(head + job + tail, encoding="utf-8")
    r = _run("--ci", f)
    assert r.returncode == 1, r.stdout
    assert says in r.stdout


def test_a_release_with_no_windows_job_is_refused(tmp_path: Path) -> None:
    """Nothing to compare is not agreement."""
    r = _run(_wf(tmp_path, "jobs:\n  a:\n    runs-on: ubuntu-24.04\n"))
    assert r.returncode == 1
    assert "runs on no Windows label" in r.stdout

"""The `CI passed` aggregator gate, exercised over seeded workflows.

`scripts/check_ci_aggregator.py` exists because `protect-main` was relaxed on
2026-09-14 to require a single status check, `CI passed`. From then on a job
gates a merge only through that job's `needs` list -- a hand-kept YAML list
that nothing read. Each case below seeds the shape that would make a red job
stop blocking, so it fails if the gate cannot see it.
"""

from __future__ import annotations

import subprocess
import sys
import textwrap
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_ci_aggregator.py"


def _check(tmp_path: Path, body: str):
    f = tmp_path / "ci.yml"
    f.write_text(textwrap.dedent(body), encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), str(f)], capture_output=True, text=True
    )


_SOUND = """
    jobs:
      build:
        runs-on: ubuntu-latest
      test:
        runs-on: ubuntu-latest
      ci-passed:
        name: CI passed
        needs: [build, test]
        if: always()
        runs-on: ubuntu-latest
"""


def test_a_sound_aggregator_passes(tmp_path: Path) -> None:
    r = _check(tmp_path, _SOUND)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "all 2 job(s)" in r.stdout


def test_a_job_missing_from_needs_is_named(tmp_path: Path) -> None:
    """The failure this gate exists for: a new job nobody added to needs."""
    r = _check(
        tmp_path,
        _SOUND.replace(
            "      ci-passed:",
            "      lint:\n        runs-on: ubuntu-latest\n      ci-passed:",
        ),
    )
    assert r.returncode == 1
    assert "`lint` is not in `ci-passed`'s needs" in r.stdout


def test_a_need_that_names_no_job_is_named(tmp_path: Path) -> None:
    r = _check(
        tmp_path, _SOUND.replace("[build, test]", "[build, test, gone]")
    )
    assert r.returncode == 1
    assert "needs `gone`, which is not a job here" in r.stdout


def test_a_renamed_aggregator_is_refused(tmp_path: Path) -> None:
    """The ruleset requires the check by its display NAME."""
    r = _check(tmp_path, _SOUND.replace("name: CI passed", "name: CI green"))
    assert r.returncode == 1
    assert "requires the check 'CI passed'" in r.stdout


def test_an_aggregator_without_always_is_refused(tmp_path: Path) -> None:
    """Without `if: always()` a failed need SKIPS it; a skip does not block."""
    r = _check(tmp_path, _SOUND.replace("        if: always()\n", ""))
    assert r.returncode == 1
    assert "must run `if: always()`" in r.stdout


def test_no_aggregator_is_refused(tmp_path: Path) -> None:
    body = _SOUND.split("      ci-passed:")[0]
    r = _check(tmp_path, body)
    assert r.returncode == 1
    assert "no `ci-passed` job" in r.stdout


def test_the_live_ci_workflow_passes() -> None:
    r = subprocess.run(
        [sys.executable, str(SCRIPT)], capture_output=True, text=True, cwd=REPO
    )
    assert r.returncode == 0, r.stdout + r.stderr


_FAST = """
    jobs:
      changes:
        runs-on: ubuntu-latest
        outputs:
          src: x
      lint:
        runs-on: ubuntu-latest
      matrix:
        needs: {needs}
        if: needs.changes.outputs.src == 'true'
        runs-on: ubuntu-latest
      ci-passed:
        name: CI passed
        needs: [changes, lint, matrix]
        if: always()
        runs-on: ubuntu-latest
        steps:
          - env:
              SKIPPABLE: {skippable}
            run: python3 scripts/ci_passed.py
"""


def test_a_sound_fast_path_passes(tmp_path: Path) -> None:
    r = _check(tmp_path, _FAST.format(needs="changes", skippable="matrix"))
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_gated_job_must_need_changes(tmp_path: Path) -> None:
    # Without it the condition reads an empty output: skipped on every diff.
    r = _check(tmp_path, _FAST.format(needs="lint", skippable="matrix"))
    assert r.returncode == 1
    assert "does not need it" in r.stdout


def test_a_gated_job_missing_from_skippable_is_caught(
    tmp_path: Path,
) -> None:
    r = _check(tmp_path, _FAST.format(needs="changes", skippable="other"))
    assert r.returncode == 1
    assert "not in `ci-passed`'s SKIPPABLE" in r.stdout


def test_a_gated_output_changes_does_not_declare_is_refused(
    tmp_path: Path,
) -> None:
    body = _FAST.format(needs="changes", skippable="matrix").replace(
        "        outputs:\n          src: x\n", ""
    )
    r = _check(tmp_path, body)
    assert r.returncode == 1
    assert "declares no `src` output" in r.stdout


def test_the_tested_tree_skip_is_held_to_its_list(tmp_path: Path) -> None:
    """TREE_TESTED == the jobs gated on `tested`, both directions."""
    body = (
        _FAST.format(needs="changes", skippable="matrix")
        .replace("outputs.src == 'true'", "outputs.tested != 'true'")
        .replace("          src: x", "          tested: x")
        .replace("SKIPPABLE: matrix", "TREE_TESTED: {}")
    )
    r = _check(tmp_path, body.replace("{}", "matrix"))
    assert r.returncode == 0, r.stdout + r.stderr
    r = _check(tmp_path, body.replace("{}", "other"))
    assert r.returncode == 1
    assert "not in `ci-passed`'s TREE_TESTED" in r.stdout
    r = _check(tmp_path, body.replace("{}", "matrix lint"))
    assert r.returncode == 1
    assert "lists `lint`, which is not gated on `tested`" in r.stdout


def test_lint_skips_on_a_push_only() -> None:
    """The jobs ask the event too, not only what `changes` answered."""
    import yaml

    f = REPO / ".github" / "workflows" / "ci.yml"
    jobs = yaml.safe_load(f.read_text(encoding="utf-8"))["jobs"]
    gated = [j for j in jobs.values() if "outputs.tested" in str(j.get("if"))]
    assert len(gated) == 2
    for job in gated:
        assert job["if"].startswith("github.event_name != 'push' || "), job


def test_windows_does_not_run_again_on_main() -> None:
    """A merge is not tested twice: windows.yml has no push trigger."""
    import yaml

    f = REPO / ".github" / "workflows" / "windows.yml"
    doc = yaml.safe_load(f.read_text(encoding="utf-8"))
    assert set(doc[True]) == {"schedule", "pull_request", "workflow_dispatch"}


# The docs-only permission, held the same way: CODE_ONLY == jobs on `code`.
_CODE = """
    jobs:
      changes:
        runs-on: ubuntu-latest
        outputs:
          src: x
          code: x
      lint:
        runs-on: ubuntu-latest
      macos:
        needs: changes
        if: needs.changes.outputs.code == 'true'
        runs-on: ubuntu-latest
      ci-passed:
        name: CI passed
        needs: [changes, lint, macos]
        if: always()
        runs-on: ubuntu-latest
        steps:
          - env:
              CODE_ONLY: {code_only}
            run: python3 scripts/ci_passed.py
"""


def test_a_sound_docs_lane_passes(tmp_path: Path) -> None:
    r = _check(tmp_path, _CODE.format(code_only="macos"))
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_code_job_missing_from_code_only_is_caught(tmp_path: Path) -> None:
    r = _check(tmp_path, _CODE.format(code_only="other"))
    assert r.returncode == 1
    assert "not in `ci-passed`'s CODE_ONLY" in r.stdout


def test_code_only_may_not_name_an_ungated_job(tmp_path: Path) -> None:
    # The dangerous direction: a docs-only PR could skip lint, green.
    r = _check(tmp_path, _CODE.format(code_only="macos lint"))
    assert r.returncode == 1
    assert "CODE_ONLY lists `lint`, which is not gated" in r.stdout


def test_skippable_may_not_name_an_ungated_job(tmp_path: Path) -> None:
    # The dangerous direction: permission to skip a gate that never skips.
    r = _check(
        tmp_path, _FAST.format(needs="changes", skippable="matrix lint")
    )
    assert r.returncode == 1
    assert "lists `lint`, which is not gated" in r.stdout


# The merge queue's pull_request split, retired 2026-10-01: every run is full,
# so each trace of it is a skip permission nothing takes. Each case below
# restores ONE trace onto an otherwise sound workflow.
_RETIRED = """
    jobs:
      changes:
        runs-on: ubuntu-latest
        outputs:
          src: x
          EXTRA_OUTPUT
      lint:
        runs-on: ubuntu-latest
      matrix:
        needs: changes
        if: GATE
        runs-on: ubuntu-latest
      ci-passed:
        name: CI passed
        needs: [changes, lint, matrix]
        if: always()
        runs-on: ubuntu-latest
        steps:
          - env:
              SKIPPABLE: matrix
              EXTRA_ENV
            run: python3 scripts/ci_passed.py
"""


def _retired(
    output: str = "docs: x",
    gate: str = "needs.changes.outputs.src == 'true'",
    env: str = "NEEDS: x",
) -> str:
    return (
        _RETIRED.replace("EXTRA_OUTPUT", output)
        .replace("GATE", gate)
        .replace("EXTRA_ENV", env)
    )


def test_no_split_passes(tmp_path: Path) -> None:
    r = _check(tmp_path, _retired())
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize("key", ["full", "heavy", "primary_full"])
def test_a_retired_output_is_refused(tmp_path: Path, key: str) -> None:
    r = _check(tmp_path, _retired(output=f"{key}: x"))
    assert r.returncode == 1
    assert f"`changes` declares `{key}`" in r.stdout


def test_a_job_gated_on_heavy_is_refused(tmp_path: Path) -> None:
    r = _check(tmp_path, _retired(gate="needs.changes.outputs.heavy == 1"))
    assert r.returncode == 1
    assert "job `matrix` is gated on a retired" in r.stdout


def test_a_heavy_list_is_refused(tmp_path: Path) -> None:
    r = _check(tmp_path, _retired(env="HEAVY: matrix"))
    assert r.returncode == 1
    assert "declares HEAVY" in r.stdout


# A python job whose single-leg steps name their leg by role (doppler#1714).
# The fence step's selector, `pythons`' outputs and how it derives them are
# the seams each case below breaks. `pythons` owns the matrix and its
# primary leg; `changes` is the vendored classifier and says nothing of it.
_LEGS = """
    jobs:
      pythons:
        runs-on: ubuntu-latest
        outputs:
          OUTPUTS
        steps:
          - id: legs
            run: DERIVE
      python:
        needs: pythons
        runs-on: ubuntu-latest
        steps:
          - name: Fences
            if: SELECTOR
            run: make test-snippets
          - name: Test
            if: matrix.python-version != needs.pythons.outputs.primary
            run: make test-python
          - name: Test with coverage
            if: >-
              ${{ matrix.python-version ==
                  needs.pythons.outputs.primary }}
            run: make test-python PYTEST_ARGS=--cov
      ci-passed:
        name: CI passed
        needs: [pythons, python]
        if: always()
        runs-on: ubuntu-latest
"""
_FAST_SEL = "matrix.python-version == needs.pythons.outputs.primary"


def _legs(
    sel: str = _FAST_SEL,
    outputs: str = "primary: x",
    derive: str = "p=$(make -s print-python-primary)",
) -> str:
    return (
        _LEGS.replace("SELECTOR", sel)
        .replace("OUTPUTS", outputs)
        .replace("DERIVE", derive)
    )


def test_steps_named_by_role_pass(tmp_path: Path) -> None:
    r = _check(tmp_path, _legs())
    assert r.returncode == 0, r.stdout + r.stderr
    assert "3 single-leg step(s), named by role" in r.stdout
    assert "primary  make test-snippets" in r.stdout
    assert "rest     make test-python" in r.stdout


def test_a_version_literal_selector_is_refused(tmp_path: Path) -> None:
    """The failure #1714 names: a leg that vanishes with its classifier."""
    r = _check(tmp_path, _legs(sel="matrix.python-version == '3.12'"))
    assert r.returncode == 1
    assert "step `Fences` picks a Python leg" in r.stdout
    assert "a version literal" in r.stdout


def test_a_negated_version_literal_is_refused(tmp_path: Path) -> None:
    r = _check(tmp_path, _legs(sel="matrix.python-version != '3.12'"))
    assert r.returncode == 1
    assert "a version literal" in r.stdout


def test_an_undeclared_selector_is_refused(tmp_path: Path) -> None:
    # Named by role, but in no lane LEG_SELECTORS declares.
    sel = _FAST_SEL + " && github.event_name == 'push'"
    r = _check(tmp_path, _legs(sel=sel))
    assert r.returncode == 1
    assert "an undeclared selector" in r.stdout


def test_a_missing_primary_output_is_refused(tmp_path: Path) -> None:
    r = _check(tmp_path, _legs(outputs="docs: x"))
    assert r.returncode == 1
    assert "declares no `primary` output" in r.stdout


def test_a_primary_written_down_is_refused(tmp_path: Path) -> None:
    # The literal moved out of the selector and into `changes`.
    r = _check(tmp_path, _legs(derive="echo primary=3.9"))
    assert r.returncode == 1
    assert "does not derive the primary leg" in r.stdout


def test_the_script_called_directly_is_a_second_spelling(
    tmp_path: Path,
) -> None:
    """The primary goes through the make target, as the matrix does, so a
    workflow spells it one way."""
    r = _check(
        tmp_path,
        _legs(derive="p=$(python3 scripts/python_versions.py --primary)"),
    )
    assert r.returncode == 1
    assert "make -s print-python-primary" in r.stdout


def test_a_selecting_job_must_need_pythons(tmp_path: Path) -> None:
    body = _legs().replace("        needs: pythons\n", "", 1)
    r = _check(tmp_path, body)
    assert r.returncode == 1
    assert "does not need `pythons`" in r.stdout


_DOC = """\
# CI

<!-- python-legs:start -->

| step | target | lane | cost |
| --- | --- | --- | --- |
| Fences | `make test-snippets` | FENCE_LANE | 1 s |
| Test | `make test-python` | rest | 1 s |
| Test with coverage | `make test-python` | primary | 1 s |
EXTRA
<!-- python-legs:end -->

<!-- ci-jobs:start -->

| job | environment | what it runs |
| --- | --- | --- |
| `pythons`, `ci-passed` | plain runner | the matrix; the aggregator |
| `python` | image | the tests |
JOBS_EXTRA
<!-- ci-jobs:end -->
"""


def _check_doc(tmp_path: Path, doc: str):
    f = tmp_path / "ci.yml"
    f.write_text(textwrap.dedent(_legs()), encoding="utf-8")
    d = tmp_path / "ci.md"
    d.write_text(doc, encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), str(f), "--doc", str(d)],
        capture_output=True,
        text=True,
    )


def _doc(lane: str = "primary", extra: str = "", jobs: str = "") -> str:
    return (
        _DOC.replace("FENCE_LANE", lane)
        .replace("JOBS_EXTRA", jobs)
        .replace("EXTRA", extra)
    )


def test_a_doc_table_that_matches_passes(tmp_path: Path) -> None:
    r = _check_doc(tmp_path, _doc())
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_doc_table_with_the_wrong_lane_is_refused(tmp_path: Path) -> None:
    r = _check_doc(tmp_path, _doc(lane="rest"))
    assert r.returncode == 1
    assert "lacks `Fences` | `make test-snippets` | primary" in r.stdout
    assert "states `Fences` | `make test-snippets` | rest" in r.stdout


def test_a_doc_table_with_a_ghost_row_is_refused(tmp_path: Path) -> None:
    r = _check_doc(
        tmp_path, _doc(extra="| Gone | `make gone` | primary | 1 |")
    )
    assert r.returncode == 1
    assert "states `Gone`" in r.stdout


def test_a_doc_without_the_table_is_refused(tmp_path: Path) -> None:
    r = _check_doc(tmp_path, "# CI\n")
    assert r.returncode == 1
    assert "python-legs:start" in r.stdout


# ── the jobs table (#2599): every ci.yml job named exactly once ────────────


def test_a_jobs_table_with_a_missing_job_is_refused(tmp_path: Path) -> None:
    """The drift #2599 found: a job added to ci.yml and never to the doc."""
    doc = _doc().replace("| `python` | image | the tests |\n", "")
    r = _check_doc(tmp_path, doc)
    assert r.returncode == 1
    assert "the jobs table lacks `python`" in r.stdout


def test_a_jobs_table_naming_a_ghost_job_is_refused(tmp_path: Path) -> None:
    """#2584 removed a `specan-demo` row that named no job."""
    r = _check_doc(tmp_path, _doc(jobs="| `specan-demo` | runner | gone |"))
    assert r.returncode == 1
    assert "names `specan-demo`, which ci.yml has no job called" in r.stdout


def test_a_jobs_table_naming_a_job_twice_is_refused(tmp_path: Path) -> None:
    r = _check_doc(tmp_path, _doc(jobs="| `python` | image | again |"))
    assert r.returncode == 1
    assert "names `python` twice" in r.stdout


def test_a_doc_without_the_jobs_table_is_refused(tmp_path: Path) -> None:
    doc = _doc().split("<!-- ci-jobs:start -->")[0]
    r = _check_doc(tmp_path, doc)
    assert r.returncode == 1
    assert "ci-jobs:start" in r.stdout


_COLLECTS = """
    jobs:
      build-a:
        steps:
          - uses: actions/upload-artifact@v7
            with:
              name: dist-a-${{ matrix.python }}
      build-b:
        steps:
          - uses: actions/upload-artifact@v7
            with:
              name: dist-b
      other:
        steps:
          - uses: actions/upload-artifact@v7
            with:
              name: digests
      publish:
        needs: [build-a, build-b]
        permissions: { id-token: write }
        steps:
          - uses: actions/download-artifact@v8
            with:
              pattern: dist-*
"""


def _collectors(tmp_path: Path, body: str):
    f = tmp_path / "release.yml"
    f.write_text(textwrap.dedent(body), encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--release", str(f)],
        capture_output=True,
        text=True,
    )


def test_a_collector_that_needs_every_uploader_passes(tmp_path: Path) -> None:
    r = _collectors(tmp_path, _COLLECTS)
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize("dropped", ["build-a", "build-b"])
def test_a_collector_missing_an_uploader_is_named(
    tmp_path: Path, dropped: str
) -> None:
    """github-release lacked build-windows (#3820)."""
    kept = {"build-a": "build-b", "build-b": "build-a"}[dropped]
    r = _collectors(
        tmp_path,
        _COLLECTS.replace("[build-a, build-b]", f"[{kept}]"),
    )
    assert r.returncode == 1, r.stdout
    assert f"does not need `{dropped}`" in r.stdout


def test_a_release_that_collects_nothing_fails(tmp_path: Path) -> None:
    """A renamed action must not read as nothing to check."""
    r = _collectors(tmp_path, _COLLECTS.replace("/download-", "/fetch-"))
    assert r.returncode == 1, r.stdout
    assert "no job collects artifacts by pattern" in r.stdout


@pytest.mark.parametrize(
    "name",
    ["${{ format('dist-b-{0}', matrix.p) }}", "${{ matrix.kind }}-b"],
)
def test_an_uploader_named_by_an_expression_is_held(
    tmp_path: Path, name: str
) -> None:
    """Any text may stand there, so it may match, so it must be needed."""
    body = _COLLECTS.replace("name: dist-b", f"name: {name}")
    assert _collectors(tmp_path, body).returncode == 0  # needed: sound
    r = _collectors(tmp_path, body.replace("[build-a, build-b]", "[build-a]"))
    assert r.returncode == 1, r.stdout
    assert "does not need `build-b`" in r.stdout


def test_a_name_that_is_all_expression_is_said_to_be(tmp_path: Path) -> None:
    body = _COLLECTS.replace("name: dist-b", "name: ${{ matrix.kind }}")
    r = _collectors(tmp_path, body.replace("[build-a, build-b]", "[build-a]"))
    assert r.returncode == 1, r.stdout
    assert "a name that can be judged against nothing" in r.stdout


@pytest.mark.parametrize(
    ("old", "new", "says"),
    [
        ("name: dist-b", "path: x", "`build-b` uploads an artifact with no"),
        ("pattern: dist-*", "path: x", "with neither `name` nor `pattern`"),
        ("pattern: dist-*", "pattern: dist-[ab]*", "only `*` can be judged"),
    ],
)
def test_what_cannot_be_judged_is_refused(
    tmp_path: Path, old: str, new: str, says: str
) -> None:
    assert old in _COLLECTS
    r = _collectors(tmp_path, _COLLECTS.replace(old, new))
    assert r.returncode == 1, r.stdout
    assert says in r.stdout


BUILDS = [
    "build-sdist",
    "build-python",
    "build-macos",
    "build-windows",
    "build-c-linux",
    "build-c-macos",
    "build-c-windows",
]


@pytest.mark.parametrize("dropped", BUILDS)
def test_pypi_waits_for_every_build_the_release_carries(
    tmp_path: Path, dropped: str
) -> None:
    """The upload is for good, so a C build that fails must stop it (#3820).

    Each build job is taken out of the real ``publish-python``'s needs."""
    text = (REPO / ".github/workflows/release.yml").read_text(encoding="utf-8")
    head, tail = text.split("\n  publish-python:\n", 1)
    job, rest = tail.split("\n    runs-on:", 1)
    assert f"      - {dropped}\n" in job + "\n"
    job = (job + "\n").replace(f"      - {dropped}\n", "")
    r = _collectors(
        tmp_path,
        f"{head}\n  publish-python:\n{job}    runs-on:{rest}",
    )
    assert r.returncode == 1, r.stdout
    assert f"`github-release` publishes what `{dropped}` uploads" in r.stdout


_AFTER = """
      release:
        needs: [publish, build-extra]
        steps:
          - uses: actions/download-artifact@v8
            with:
              name: extra-sbom
      build-extra:
        steps:
          - uses: actions/upload-artifact@v7
            with:
              name: extra-sbom
"""


@pytest.mark.parametrize(
    "uploaded", ["extra-sbom", "extra-${{ matrix.kind }}"]
)
def test_a_download_by_name_after_pypi_is_held_too(
    tmp_path: Path, uploaded: str
) -> None:
    """A missing name fails by itself, but after PyPI was written."""
    head, job = _AFTER[1:].split("      build-extra:\n", 1)
    job = job.replace("extra-sbom", uploaded)
    body = f"{_COLLECTS}{head}      build-extra:\n{job}"
    r = _collectors(tmp_path, body)
    assert r.returncode == 1, r.stdout
    assert "`release` publishes what `build-extra` uploads" in r.stdout
    r = _collectors(
        tmp_path, body.replace("[build-a,", "[build-extra, build-a,")
    )
    assert r.returncode == 0, r.stdout


def test_a_job_after_pypi_through_another_is_held(tmp_path: Path) -> None:
    body = _COLLECTS + _AFTER[1:].replace("[publish,", "[between,")
    body += "      between:\n        needs: publish\n"
    r = _collectors(tmp_path, body)
    assert r.returncode == 1, r.stdout
    assert "`release` publishes what `build-extra` uploads" in r.stdout


def test_what_is_uploaded_after_pypi_is_not_waited_for(tmp_path: Path) -> None:
    """The image digests: publish-container, then its merge job."""
    body = _COLLECTS + _AFTER[1:].replace(
        "      build-extra:\n",
        "      build-extra:\n        needs: publish\n",
    )
    r = _collectors(tmp_path, body)
    assert r.returncode == 0, r.stdout


@pytest.mark.parametrize(
    ("own", "top", "code"),
    [
        ("permissions: { id-token: write }", "", 0),
        ("permissions: write-all", "", 0),
        ("permissions: { id-token: none }", "", 1),
        ("permissions: { contents: write }", "", 1),
        ("", "", 1),
        ("", "permissions: write-all\n", 1),
        ("", "permissions: { id-token: write }\n", 1),
    ],
)
def test_no_job_that_uploads_to_pypi_is_a_failure(
    tmp_path: Path, own: str, top: str, code: int
) -> None:
    """Failing case: none found, and "PyPI waits for all" printed."""
    body = textwrap.dedent(_COLLECTS).replace(
        "permissions: { id-token: write }", own
    )
    r = _collectors(tmp_path, top + body)
    assert r.returncode == code, r.stdout
    assert ("no job's own permissions have" in r.stdout) is bool(code)


def test_the_repos_own_release_is_held_through_the_images(
    tmp_path: Path,
) -> None:
    """github-release comes after PyPI through the image jobs as well."""
    text = (REPO / ".github/workflows/release.yml").read_text(encoding="utf-8")
    head, tail = text.split("\n  publish-python:\n", 1)
    job, rest = tail.split("\n  github-release:\n", 1)
    assert "      - build-c-windows\n" in job
    assert "      - publish-python\n" in rest
    r = _collectors(
        tmp_path,
        f"{head}\n  publish-python:\n"
        + job.replace("      - build-c-windows\n", "", 1)
        + "\n  github-release:\n"
        + rest.replace("      - publish-python\n", "", 1),
    )
    assert r.returncode == 1, r.stdout
    assert "`github-release` publishes what `build-c-windows`" in r.stdout


def test_the_repos_own_release_is_held(tmp_path: Path) -> None:
    """Dropping build-windows from github-release's needs goes red."""
    text = (REPO / ".github/workflows/release.yml").read_text(encoding="utf-8")
    head, tail = text.split("\n  github-release:\n", 1)
    assert "      - build-windows\n" in tail
    f = tmp_path / "release.yml"
    f.write_text(
        head
        + "\n  github-release:\n"
        + tail.replace("      - build-windows\n", "", 1),
        encoding="utf-8",
    )
    for path, code in ((REPO / ".github/workflows/release.yml", 0), (f, 1)):
        r = subprocess.run(
            [sys.executable, str(SCRIPT), "--release", str(path)],
            capture_output=True,
            text=True,
        )
        assert r.returncode == code, r.stdout
    assert "`github-release` downloads `python-dist-*`" in r.stdout

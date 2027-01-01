#!/usr/bin/env python3
"""Fail when a CI job does not feed the one required check, ``CI passed``.

``protect-main`` requires exactly one status check: ``CI passed``, the
``ci-passed`` job at the bottom of ``ci.yml``. That job is green only when
every job in its ``needs`` succeeded, so its ``needs`` list IS the merge gate.
A job that is not in it can fail on every pull request and block nothing.

That is not hypothetical as a shape. Until 2026-09-14 the ruleset required
four named checks, and a job's name was what made it binding; relaxing it to
the single aggregator moved that responsibility into a hand-kept YAML list
that nothing read. Adding a job and forgetting the list is exactly the kind
of mistake a green PR does not reveal -- the new job still shows red on the
PR page, it just stops mattering.

What is checked
---------------
- the aggregator job exists, is named ``CI passed`` (the string the ruleset
  requires), and runs ``if: always()`` -- without it a failed dependency
  SKIPS the aggregator, and a skipped required check does not block;
- every other job in the workflow is in its ``needs``;
- every entry in its ``needs`` names a job that exists;
- each skip permission agrees with itself (``SKIP_LISTS``): every job
  gated on ``needs.changes.outputs.src`` (or ``.code``, or ``.tested``) needs
  ``changes``, ``changes`` declares that output, and the aggregator's
  ``SKIPPABLE`` (or ``CODE_ONLY``, or ``TREE_TESTED``) is exactly the
  set of gated jobs (see scripts/ci_passed.py).
  ``changes`` is the canonical workflow, vendored (#1809): a job that
  ``uses:`` a local workflow declares the outputs that FILE declares under
  ``on.workflow_call.outputs``, so that is where they are read;
- there is no second skip permission: the aggregator declares no ``HEAVY``
  and ``changes`` no ``full``/``heavy``/``primary_full`` output. Those were
  the merge queue's pull_request split, retired with the queue on
  2026-10-01; one left behind would grant a skip nothing takes;
- a step that runs on one Python leg names the leg by ROLE: its ``if`` is
  exactly one of the ``LEG_SELECTORS`` below, which compare
  ``matrix.python-version`` against the ``pythons`` job's ``primary`` output
  -- never a version literal, which silently matches no leg once that version
  leaves the classifiers (doppler#1714). The job the selectors name
  (``LEG_SOURCE``, read from them) must declare the output and derive it with
  ``make -s print-python-primary``, whose recipe must run
  ``scripts/python_versions.py --primary``, and a selecting job must need it.
  It was ``changes`` until that became the vendored workflow (#1809), which
  knows nothing of doppler's Python matrix;
- docs/dev/ci.md's table of those steps (between the ``python-legs``
  markers) names exactly the steps, targets and lanes the workflow runs;
- docs/dev/ci.md's "What runs where" table (between the ``ci-jobs``
  markers) names every job in the workflow exactly once, and no job it
  lacks, by the backticked job ids in its first column (#2599). A hand-kept
  job list drifted with every workflow edit; one row may group jobs that
  share an environment.

release.yml has the same hand-kept list in the jobs that collect artifacts.
``download-artifact`` with a ``pattern`` takes what exists when it runs and
says nothing of what does not, so a job that downloads by pattern must need,
by name, every job that uploads a matching artifact. ``github-release``
lacked ``build-windows``, and was right only because ``publish-python``, which
it needs, had it. A download by ``name`` fails by itself when it is absent.
A ``${{ }}`` in either name stands for any text, so two match when they can.
The job that uploads to PyPI, the one whose own permissions have ``id-token:
write``, is held to more. That upload cannot be taken back, so whatever a job
after it downloads, by ``pattern`` or by ``name``, it must itself need the job
that uploaded it. After it means through any number of ``needs``. It did not
wait for the C archives, so a C build that failed would have left the wheels
public and no GitHub Release (#3820). A download by ``name`` counts here,
because failing by itself is too late. What a job after it uploads is left
out: it cannot be waited for. Finding no such job is a failure, not a pass.
What cannot be judged is refused: an upload with no ``name``, a download with
neither key, which takes everything, and a pattern of more than ``*``.

Usage
-----
::

    python scripts/check_ci_aggregator.py            # both + docs/dev/ci.md
    python scripts/check_ci_aggregator.py FILE       # a named workflow
    python scripts/check_ci_aggregator.py FILE --doc DOC
    python scripts/check_ci_aggregator.py --release FILE   # the collectors
"""

from __future__ import annotations

import argparse
import functools
import pathlib
import re
import sys

import yaml

ROOT = pathlib.Path(__file__).resolve().parent.parent
WORKFLOW = ROOT / ".github" / "workflows" / "ci.yml"
RELEASE = WORKFLOW.with_name("release.yml")
DOC = ROOT / "docs" / "dev" / "ci.md"
AGGREGATOR = "ci-passed"
REQUIRED_NAME = "CI passed"

#: The ONE declaration of where a single-leg step runs: the only ``if:``
#: forms a step may use to pick a Python leg, each mapped to its lane.
LEG_SELECTORS = {
    "matrix.python-version == needs.pythons.outputs.primary": "primary",
    "matrix.python-version != needs.pythons.outputs.primary": "rest",
}
#: The job whose ``primary`` output the selectors read -- taken from them, so
#: it is declared once, there.
LEG_SOURCE = {
    m.group(1)
    for m in (
        re.search(r"needs\.([\w-]+)\.outputs\.primary", s)
        for s in LEG_SELECTORS
    )
    if m
}.pop()

#: What each lane means, for the messages and docs/dev/ci.md's table.
LANES = {
    "primary": "the primary leg alone",
    "rest": "every leg but the primary",
}
#: What the merge queue's pull_request split declared. None may come back:
#: with every run full, each would be a skip permission nothing takes.
RETIRED_OUTPUTS = ("full", "heavy", "primary_full")
#: A version literal anywhere in a selector, e.g. ``'3.12'``.
_LITERAL = re.compile(r"""['"]\d+\.\d+['"]""")
#: The markers around docs/dev/ci.md's table of single-leg steps.
#: The one spelling of the primary leg in a workflow: this make target,
#: whose recipe runs ``scripts/python_versions.py --primary`` (checked).
PRIMARY_TARGET = "print-python-primary"

DOC_START = "<!-- python-legs:start -->"
DOC_END = "<!-- python-legs:end -->"
#: The markers around docs/dev/ci.md's table of every job.
JOBS_START = "<!-- ci-jobs:start -->"
JOBS_END = "<!-- ci-jobs:end -->"
#: A job id as the jobs table writes it: backticked, in the first column.
_JOB_ID = re.compile(r"`([\w-]+)`")


def check(path: pathlib.Path) -> list[str]:
    """Return every way ``path``'s aggregator fails to gate its jobs.

    Parameters
    ----------
    path : pathlib.Path
        A GitHub Actions workflow file.

    Returns
    -------
    list of str
        One human-readable problem per line; empty when the gate is sound.
    """
    try:
        doc = yaml.safe_load(path.read_text(encoding="utf-8"))
    except yaml.YAMLError as exc:
        return [f"{path}: not valid YAML: {exc}"]
    jobs = (doc or {}).get("jobs") or {}
    agg = jobs.get(AGGREGATOR)
    if agg is None:
        return [
            f"{path}: no `{AGGREGATOR}` job -- `{REQUIRED_NAME}` is the only "
            "check protect-main requires, so without it nothing gates a merge"
        ]

    problems: list[str] = []
    if agg.get("name") != REQUIRED_NAME:
        problems.append(
            f"{path}: `{AGGREGATOR}` is named {agg.get('name')!r}, but the "
            f"ruleset requires the check {REQUIRED_NAME!r} by that string"
        )
    if str(agg.get("if", "")).replace(" ", "") != "always()":
        problems.append(
            f"{path}: `{AGGREGATOR}` must run `if: always()` -- otherwise a "
            "failed dependency skips it, and a skipped check does not block"
        )

    needs = agg.get("needs") or []
    if isinstance(needs, str):
        needs = [needs]
    needs_set = set(needs)
    for job in sorted(set(jobs) - {AGGREGATOR} - needs_set):
        problems.append(
            f"{path}: job `{job}` is not in `{AGGREGATOR}`'s needs, so it "
            "gates no merge however red it goes"
        )
    for job in sorted(needs_set - set(jobs)):
        problems.append(
            f"{path}: `{AGGREGATOR}` needs `{job}`, which is not a job here"
        )
    problems += _check_fast_path(path, jobs, agg)
    problems += _check_retired(path, jobs, agg)
    problems += _check_legs(path, jobs)[0]
    return problems


def _outputs(path: pathlib.Path, jobs: dict, name: str) -> dict:
    """The outputs job ``name`` declares, wherever it declares them.

    A job that ``uses:`` a local reusable workflow (``./.github/...``) has
    no ``outputs`` of its own: they are the called file's
    ``on.workflow_call.outputs``. Reading only the job would report every
    output of the vendored ``changes`` missing.
    """
    job = jobs.get(name) or {}
    uses = str(job.get("uses", ""))
    if not uses.startswith("./"):
        return job.get("outputs") or {}
    called = path.resolve().parents[2] / uses[2:]
    try:
        doc = yaml.safe_load(called.read_text(encoding="utf-8")) or {}
    except (OSError, yaml.YAMLError):
        return {}
    on = doc.get(True, doc.get("on")) or {}
    call = on.get("workflow_call") if isinstance(on, dict) else None
    return (call or {}).get("outputs") or {}


def _needs(job: dict) -> set[str]:
    n = job.get("needs") or []
    return {n} if isinstance(n, str) else set(n)


#: The ONE declaration of the skip permissions: a ``changes`` output, the
#: aggregator env list whose jobs may skip on that output (``false``, or for
#: ``tested`` ``true``), and what a gated job missing from the list does.
#: scripts/ci_passed.py grants exactly these three; any other is
#: refused (_check_retired).
SKIP_LISTS = (
    ("src", "SKIPPABLE", "every version bump goes red"),
    ("code", "CODE_ONLY", "every docs-only PR goes red"),
    ("tested", "TREE_TESTED", "every merge to main goes red"),
)


def _check_fast_path(path: pathlib.Path, jobs: dict, agg: dict) -> list[str]:
    """Each skip permission: the jobs gated on its output equal its list.

    A job whose ``if`` reads ``needs.changes.outputs.src`` (or ``.code``)
    is skipped when that output is false. Three ways that goes wrong, all
    silent:

    - the job does not ``need`` ``changes``: the expression reads an empty
      output, and the job is skipped on EVERY diff, forever;
    - ``changes`` declares no such output: the same, for every job on it;
    - it is gated but missing from the aggregator's list (every such diff
      turns red), or listed there without being gated (the aggregator
      grants a skip the job never takes -- the permission outlives the
      reason, and the next edit to that job inherits it).
    """
    problems: list[str] = []
    outputs = _outputs(path, jobs, "changes")
    for key, env_name, cost in SKIP_LISTS:
        gated = {
            name
            for name, job in jobs.items()
            if f"needs.changes.outputs.{key}" in str(job.get("if", ""))
        }
        problems += [
            f"{path}: job `{name}` is gated on `changes` but does not need "
            "it, so its condition reads nothing and it is skipped on every "
            "diff"
            for name in sorted(gated)
            if "changes" not in _needs(jobs[name])
        ]
        if gated and key not in outputs:
            problems.append(
                f"{path}: jobs are gated on `{key}` but `changes` declares no "
                f"`{key}` output, so they are skipped on every diff"
            )
        declared = _declared(agg, env_name)
        if gated and declared is None:
            problems.append(
                f"{path}: jobs are gated on `{key}` but `{AGGREGATOR}` "
                f"declares no {env_name}, so {cost[6:]}"
            )
            continue
        for name in sorted(gated - (declared or set())):
            problems.append(
                f"{path}: `{name}` is gated on `{key}` but not in "
                f"`{AGGREGATOR}`'s {env_name} -- {cost}"
            )
        for name in sorted((declared or set()) - gated):
            problems.append(
                f"{path}: `{AGGREGATOR}`'s {env_name} lists `{name}`, which "
                f"is not gated on `{key}` -- a skip it should never take "
                "would be green"
            )
    return problems


def _declared(agg: dict, key: str) -> set[str] | None:
    """The space-separated job set a ci-passed step declares in ``key``."""
    out: set[str] | None = None
    for step in agg.get("steps") or []:
        env = step.get("env") or {}
        if key in env:
            out = set(str(env[key]).split())
    return out


def _check_retired(path: pathlib.Path, jobs: dict, agg: dict) -> list[str]:
    """No trace of the merge queue's pull_request split survives.

    Until 2026-10-01 a pull_request ran the fast gates and the merge queue ran
    the rest, so ``changes`` declared ``full``/``heavy``/``primary_full`` and
    the aggregator a ``HEAVY`` list it might skip. With the queue retired every
    run is full; any of those coming back is a second skip permission.
    """
    problems: list[str] = []
    outputs = _outputs(path, jobs, "changes")
    for key in RETIRED_OUTPUTS:
        if key in outputs:
            problems.append(
                f"{path}: `changes` declares `{key}`, the retired merge "
                "queue's pull_request split -- every run is full now"
            )
    if _declared(agg, "HEAVY") is not None:
        problems.append(
            f"{path}: `{AGGREGATOR}` declares HEAVY, a skip permission from "
            "the retired merge queue -- every run is full now"
        )
    for name, job in jobs.items():
        cond = str((job or {}).get("if", ""))
        if any(f"needs.changes.outputs.{k}" in cond for k in RETIRED_OUTPUTS):
            problems.append(
                f"{path}: job `{name}` is gated on a retired `changes` output"
            )
    return problems


def _artifacts(job: dict, action: str) -> list[dict[str, str]]:
    """The ``with`` of every ``actions/<action>`` step, ``${{ }}`` as ``*``."""
    return [
        {
            k: re.sub(r"\$\{\{.*?\}\}", "*", str(v), flags=re.S)
            for k, v in (step.get("with") or {}).items()
        }
        for step in (job or {}).get("steps") or []
        if str(step.get("uses", "")).startswith(f"actions/{action}@")
    ]


@functools.cache
def overlap(a: str, b: str) -> bool:
    """Whether some text matches both globs, where ``*`` is any text.

    Examples
    --------
    >>> overlap("python-dist-*", "python-dist-*-x86_64"), overlap("*", "a-b")
    (True, True)
    >>> overlap("python-dist-*", "c-dist-*")
    False
    """
    if not a or not b:
        return not (a + b).strip("*")
    if a[0] == "*":
        return overlap(a[1:], b) or overlap(a, b[1:])
    if b[0] == "*":
        return overlap(b, a)
    return a[0] == b[0] and overlap(a[1:], b[1:])


def _publishes(job: dict) -> bool:
    """Whether a job's own permissions let it upload to PyPI (OIDC)."""
    own = (job or {}).get("permissions")
    return own == "write-all" or (
        isinstance(own, dict) and own.get("id-token") == "write"
    )


def _after(jobs: dict, first: str) -> list[str]:
    """Every job that needs ``first``, directly or through another.

    Examples
    --------
    >>> _after({"a": {}, "b": {"needs": "a"}, "c": {"needs": ["b"]}}, "a")
    ['b', 'c']
    """
    found: set[str] = set()
    while more := {
        name
        for name, job in jobs.items()
        if name not in found and _needs(job or {}) & (found | {first})
    }:
        found |= more
    return sorted(found)


def _check_upload_is_last(
    path: pathlib.Path, jobs: dict, uploads: dict[str, list[dict[str, str]]]
) -> list[str]:
    """The PyPI job needs all that the jobs after it download."""
    publishers = [name for name, job in jobs.items() if _publishes(job)]
    if not publishers:
        return [
            f"{path}: no job's own permissions have `id-token: write`, so "
            "none is known to upload to PyPI and nothing holds what it "
            "waits for"
        ]
    problems = []
    for first in publishers:
        after = _after(jobs, first)
        for name in after:
            wanted = [
                step.get("name") or step.get("pattern") or "*"
                for step in _artifacts(jobs[name], "download-artifact")
            ]
            problems += [
                f"{path}: `{name}` publishes what `{up}` uploads, after "
                f"`{first}`, which does not need `{up}`: if it fails, "
                f"what `{first}` published is public without it"
                for up, ups in uploads.items()
                if up != first
                and up not in after
                and up not in _needs(jobs[first])
                and any(
                    overlap(want, u["name"])
                    for want in wanted
                    for u in ups
                    if "name" in u
                )
            ]
    return problems


def check_collectors(path: pathlib.Path) -> tuple[list[str], int]:
    """A job downloading by pattern needs every job that uploads a match.

    Returns the problems and how many ``(collector, uploader)`` pairs hold.
    None at all is a problem: the file is release.yml, which collects.
    """
    doc = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    jobs = doc.get("jobs") or {}
    uploads = {
        name: _artifacts(job, "upload-artifact") for name, job in jobs.items()
    }
    problems = [
        f"{path}: job `{name}` uploads an artifact with no `name`, so no "
        "collector can be held to it"
        for name, ups in uploads.items()
        for up in ups
        if "name" not in up
    ]
    held = 0
    for name, job in jobs.items():
        for step in _artifacts(job, "download-artifact"):
            if "name" in step:
                continue
            pattern = step.get("pattern")
            if pattern is None or set(pattern) & set("?[]{}!()+@|"):
                problems.append(
                    f"{path}: job `{name}` downloads "
                    + (
                        "with neither `name` nor `pattern`, which takes "
                        "every artifact there is"
                        if pattern is None
                        else f"`{pattern}`; only `*` can be judged here"
                    )
                )
                continue
            for up in jobs:
                names = [
                    u["name"]
                    for u in uploads[up]
                    if "name" in u and overlap(pattern, u["name"])
                ]
                if not names:
                    continue
                if up in _needs(job):
                    held += 1
                    continue
                problems.append(
                    f"{path}: job `{name}` downloads `{pattern}` but does "
                    f"not need `{up}`, which uploads "
                    + (
                        "one"
                        if any(n.strip("*") for n in names)
                        else "under a name that can be judged against nothing"
                    )
                    + ": its artifact can be missing and nothing says so"
                )
    if not problems and not held:
        problems.append(f"{path}: no job collects artifacts by pattern")
    return problems + _check_upload_is_last(path, jobs, uploads), held


def _norm(expr: str) -> str:
    """An ``if:`` with its ``${{ }}`` wrapper and spacing normalized."""
    e = expr.strip()
    if e.startswith("${{") and e.endswith("}}"):
        e = e[3:-2]
    return " ".join(e.split())


def _target(step: dict) -> str:
    """What a step runs, as docs/dev/ci.md's table names it."""
    m = re.search(r"\bmake\s+([\w-]+)", str(step.get("run", "")))
    if m:
        return f"make {m.group(1)}"
    return str(step.get("uses", "")).split("@")[0]


def _check_legs(
    path: pathlib.Path, jobs: dict
) -> tuple[list[str], list[tuple[str, str, str]]]:
    """Single-leg steps name their leg by role, and in a declared lane.

    Returns the problems and the ``(step, target, lane)`` rows of every
    leg-selecting step, in workflow order, for the docs/dev/ci.md table.
    """
    problems: list[str] = []
    rows: list[tuple[str, str, str]] = []
    used: set[str] = set()
    for jname, job in jobs.items():
        for step in (job or {}).get("steps") or []:
            cond = _norm(str(step.get("if", "")))
            if "matrix.python-version" not in cond:
                continue
            name = step.get("name") or step.get("uses") or "?"
            lane = LEG_SELECTORS.get(cond)
            if lane is None:
                why = (
                    "a version literal, which matches no leg once that "
                    "version leaves the classifiers"
                    if _LITERAL.search(cond)
                    else "an undeclared selector"
                )
                problems.append(
                    f"{path}: job `{jname}` step `{name}` picks a Python leg "
                    f"with `{cond}` -- {why}. Use one of: "
                    + "; ".join(
                        f"`{s}` ({LANES[ln]})"
                        for s, ln in LEG_SELECTORS.items()
                    )
                )
                continue
            if LEG_SOURCE not in _needs(job):
                problems.append(
                    f"{path}: job `{jname}` step `{name}` reads a "
                    f"`{LEG_SOURCE}` output but the job does not need "
                    f"`{LEG_SOURCE}`, so it compares against nothing"
                )
            used.add(cond.rsplit(".", 1)[1])
            rows.append((str(name), _target(step), lane))
    if used:
        source = jobs.get(LEG_SOURCE) or {}
        outputs = _outputs(path, jobs, LEG_SOURCE)
        for key in sorted({"primary"} - set(outputs)):
            problems.append(
                f"{path}: `{LEG_SOURCE}` declares no `{key}` output, so "
                "every step selecting on it matches no leg and skips"
            )
        text = " ".join(
            str(s.get("run", "")) for s in source.get("steps") or []
        )
        if f"make -s {PRIMARY_TARGET}" not in text:
            problems.append(
                f"{path}: `{LEG_SOURCE}` does not derive the primary leg "
                f"with `make -s {PRIMARY_TARGET}`, so the leg is written "
                "down here, or spelled a second way, instead of read from "
                "the classifiers through the one target"
            )
        problems += _primary_target_problems(ROOT / "Makefile")
    return problems, rows


def _primary_target_problems(makefile: pathlib.Path) -> list[str]:
    """The target a workflow derives the primary leg through must run the
    script that reads the classifiers, or the one spelling is a literal
    with extra steps."""
    lines = makefile.read_text(encoding="utf-8").splitlines()
    for i, line in enumerate(lines):
        if line.startswith(f"{PRIMARY_TARGET}:"):
            recipe = []
            for r in lines[i + 1 :]:
                if not r.startswith("\t"):
                    break
                recipe.append(r)
            if any("python_versions.py --primary" in r for r in recipe):
                return []
            return [
                f"{makefile.name}: `{PRIMARY_TARGET}` does not run "
                "`scripts/python_versions.py --primary`"
            ]
    return [f"{makefile.name}: no `{PRIMARY_TARGET}` target"]


def _doc_rows(doc: pathlib.Path) -> list[tuple[str, str, str]] | None:
    """The ``(step, target, lane)`` rows of the doc's python-legs table."""
    text = doc.read_text(encoding="utf-8")
    if DOC_START not in text or DOC_END not in text:
        return None
    body = text.split(DOC_START, 1)[1].split(DOC_END, 1)[0]
    rows = []
    for line in body.splitlines():
        cells = [c.strip().strip("`") for c in line.strip().split("|")[1:-1]]
        if len(cells) < 3 or set(cells[0]) <= set("-: "):
            continue
        rows.append((cells[0], cells[1], cells[2]))
    return rows[1:]  # the header row


def check_doc(path: pathlib.Path, doc: pathlib.Path) -> list[str]:
    """docs/dev/ci.md's table states exactly the workflow's lanes."""
    try:
        jobs = (yaml.safe_load(path.read_text(encoding="utf-8")) or {}).get(
            "jobs"
        ) or {}
    except yaml.YAMLError:
        return []  # check() already reports it
    want = _check_legs(path, jobs)[1]
    have = _doc_rows(doc)
    if have is None:
        return [
            f"{doc}: no `{DOC_START}` ... `{DOC_END}` table of the Python "
            "job's single-leg steps"
        ]
    problems = []
    for row in want:
        if row not in have:
            problems.append(
                f"{doc}: the table lacks `{row[0]}` | `{row[1]}` | {row[2]} "
                f"-- {path.name} runs it in that lane"
            )
    for row in have:
        if row not in want:
            problems.append(
                f"{doc}: the table states `{row[0]}` | `{row[1]}` | {row[2]}"
                f", which {path.name} does not run that way"
            )
    return problems


def _doc_jobs(doc: pathlib.Path) -> list[str] | None:
    """Every backticked job id in the first column of the doc's jobs table,
    in order and with repeats, or None when the table is absent."""
    text = doc.read_text(encoding="utf-8")
    if JOBS_START not in text or JOBS_END not in text:
        return None
    body = text.split(JOBS_START, 1)[1].split(JOBS_END, 1)[0]
    named: list[str] = []
    for line in body.splitlines()[1:]:
        cells = line.strip().split("|")[1:-1]
        if not cells or set(cells[0].strip()) <= set("-: "):
            continue
        named += _JOB_ID.findall(cells[0])
    return named


def check_jobs_doc(path: pathlib.Path, doc: pathlib.Path) -> list[str]:
    """docs/dev/ci.md's jobs table names each workflow job exactly once."""
    try:
        jobs = (yaml.safe_load(path.read_text(encoding="utf-8")) or {}).get(
            "jobs"
        ) or {}
    except yaml.YAMLError:
        return []  # check() already reports it
    named = _doc_jobs(doc)
    if named is None:
        return [
            f"{doc}: no `{JOBS_START}` ... `{JOBS_END}` table of the jobs "
            f"{path.name} runs"
        ]
    problems = []
    for job in jobs:
        if job not in named:
            problems.append(
                f"{doc}: the jobs table lacks `{job}`, which {path.name} runs"
            )
    for job in sorted(set(named)):
        if job not in jobs:
            problems.append(
                f"{doc}: the jobs table names `{job}`, which {path.name} "
                "has no job called"
            )
        elif named.count(job) > 1:
            problems.append(f"{doc}: the jobs table names `{job}` twice")
    return problems


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("paths", nargs="*", type=pathlib.Path)
    ap.add_argument("--doc", type=pathlib.Path)
    ap.add_argument("--release", type=pathlib.Path)
    args = ap.parse_args(argv)
    release = args.release or (None if args.paths else RELEASE)
    apart, held = check_collectors(release) if release else ([], 0)
    for p in apart:
        print(f"ci-aggregator-check: {p}")
    if args.release and not args.paths:
        return 1 if apart else 0
    paths = args.paths or [WORKFLOW]
    doc = args.doc or (None if args.paths else DOC)
    problems = [p for path in paths for p in check(path)]
    if doc is not None:
        problems += check_doc(paths[0], doc)
        problems += check_jobs_doc(paths[0], doc)
    for p in problems:
        print(f"ci-aggregator-check: {p}")
    if problems or apart:
        return 1
    if release:
        print(
            f"ci-aggregator-check: OK -- {release.name}'s collecting jobs "
            f"need every uploader ({held} pairs), and PyPI waits for all"
        )
    doc = yaml.safe_load(paths[0].read_text(encoding="utf-8")) or {}
    jobs = doc.get("jobs") or {}
    gated = len(jobs) - 1  # every job but the aggregator
    legs = _check_legs(paths[0], jobs)[1]
    print(
        f"ci-aggregator-check: OK -- all {gated} job(s) gate `{REQUIRED_NAME}`"
        f" on every run; {len(legs)} single-leg step(s), named by role"
    )
    for name, target, lane in legs:
        print(f"  {lane:7}  {target:28}  {name}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""The supported Python versions, read from pyproject.toml, and their gate.

pyproject.toml states the supported set twice: the ``Programming Language ::
Python :: 3.N`` classifiers list every version, and ``requires-python`` gives
the floor. CI's Python matrix is a third place that could restate it, and did:
``ci.yml`` carried the list as a literal. This script is the one reader, so
the matrix is derived from the classifiers instead of copied from them.

Modes
-----
``--matrix``
    Print every classifier version, sorted by version, as a JSON list. This is
    CI's Python matrix, on every run.
``--primary``
    Print the PRIMARY leg, as a bare version string: the one leg of the
    ``python`` job that runs the steps worth running once rather than on
    every interpreter (the doc-fence gates, the validation-report check, the
    coverage run). CI's ``classify`` step emits it as an output and every
    such step compares ``matrix.python-version`` against that output, so no
    step names a version.
``--dev [--venv DIR]``
    Print the DEVELOPMENT interpreter, as a bare version string, which every
    make target that syncs a venv asks uv for (doppler#3303): the Python of
    the venv at ``DIR`` when that is a supported one, else the newest
    classifier. ``requires-python`` alone lets uv take the newest
    interpreter on the box, which may be one the package does not support
    and the lock has no wheels for (3.15 against pillow 12.2.0, #3049), so a
    fresh checkout or worktree failed to set up. A venv already on a
    supported Python is kept: naming any other version makes uv rebuild it,
    and a ``make`` run with a bare environment (as test_make_env_budget.py's
    is) then replaced a CI leg's venv under the suite still using it. The
    Makefile reads this once and exports it as ``UV_PYTHON`` unless the
    environment already sets one, which is how CI's legs keep their own.
``--first-on PLATFORM --python V``
    Print the first Python ``PLATFORM``'s wheels are built for when ``V`` is
    older, and nothing when it is not. The Makefile stops a native ARM64
    Windows build on such a Python: NumPy has no wheel for it (#3820).
(no argument)
    The gate. Exit 1 unless the lowest classifier equals the
    ``requires-python`` floor and every classifier satisfies every
    ``requires-python`` clause. Either drift means the matrix tests a set the
    package does not declare: a raised floor with the classifiers unchanged
    tests a version pip will refuse to install on, and a classifier below the
    floor advertises one it will not.

    It also holds ``release.yml``'s wheel BUILD lists to the classifiers,
    both ways. The post-release smoke reads the classifiers (doppler#1817),
    but the three build jobs still carry literal ``python`` matrix lists, so
    a classifier with no build entry would be smoked against a wheel that was
    never built, and a build entry with no classifier would ship a wheel
    nothing smokes. The workflow is parsed as YAML, so every job's matrix
    ``python`` list is checked however it is spelled (flow or block); each
    must name exactly the classifier set, as ``cp39`` tags or ``"3.9"``
    strings. A ``python`` that is neither a list nor a ``${{ }}`` expression
    fails, and finding no list is a failure, not a pass. This runs on every
    ``make lint``, not first at release, under ``uv run`` -- the gate alone
    imports PyYAML; ``--matrix`` and ``--primary`` stay stdlib-only.

The primary leg
---------------
The rule is: **the primary is the floor**, the lowest classifier. That is the
reason the single-leg steps were first put on 3.12 -- it was the first leg of
the original ``['3.12', '3.13', '3.14']`` matrix -- kept when the floor moved.
The literal stayed at 3.12 when 3.9 was added below it, and while a
pull_request ran the floor alone, no PR ran those steps (doppler#1714). The
floor is the version the package promises first, so it is the one that
answers for the version-independent checks.

The wheel set
-------------
``WHEEL_PLATFORMS`` is the one table of the platforms a release builds wheels
for, each with its first Python. With the classifiers it gives the whole set
(``wheel_set``), which ``scripts/check_wheel_tags.py --expect`` holds a
release to by name, before publishing and after. The gate holds
``release.yml`` to it as well: a job whose matrix has a ``tag`` list leaves
out exactly the Pythons below each platform's first one (``check_excludes``).

The script imports only what the floor Python has: ``tomllib`` is 3.11, so
3.9 and 3.10 fall back to the ``tomli`` backport. CI's ``classify`` step runs
it on the runner's own ``python3``.

Examples
--------
>>> _version("3.10") > _version("3.9")
True
>>> _satisfies((3, 8), ">=3.9")
False
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

if sys.version_info >= (3, 11):
    import tomllib
else:  # pragma: no cover - the 3.9/3.10 CI matrix jobs
    import tomli as tomllib

ROOT = Path(__file__).resolve().parent.parent

#: A classifier naming one minor version. The bare ``Python :: 3`` and the
#: ``3 :: Only`` forms name no version, so they do not match.
_CLASSIFIER = re.compile(r"^Programming Language :: Python :: (\d+\.\d+)$")

#: One ``requires-python`` clause: an operator and a dotted version.
_CLAUSE = re.compile(r"^\s*(>=|<=|==|!=|>|<)\s*(\d+(?:\.\d+)*)\s*$")

#: One build-list entry, either spelling: ``cp39`` or ``"3.9"``.
_BUILD_ITEM = re.compile(r"^(?:cp(\d)(\d+)|(\d+)\.(\d+))$")

RELEASE_YML = ROOT / ".github" / "workflows" / "release.yml"
#: The hand-owned declarations; `[bench] python` is the bench interpreter.
MACHINES = ROOT / "benchmarks" / "machines.toml"


#: The platforms a release builds a wheel for, by the platform tag the wheel
#: carries, each with the first Python it is built for. ``None`` is the
#: package's own floor. A platform release.yml builds gets its row here, or
#: its wheels stop the release as strays.
WHEEL_PLATFORMS: dict[str, str | None] = {
    "manylinux_2_28_x86_64": None,
    "manylinux_2_28_aarch64": None,
    "macosx_11_0_arm64": None,
    "win_amd64": None,
    # The first Python numpy publishes a win_arm64 wheel for.
    "win_arm64": "3.11",
}


#: The platform a wheel built on a GitHub runner label is for, where the label
#: is what decides it: a Windows wheel is built for the machine it is built
#: on. A manylinux wheel's platform is its image's and a macOS one's is in the
#: job's env (``check_wheel_tags.py --builds`` reads all three).
RUNNER_PLATFORMS: dict[str, str] = {
    "windows-2025": "win_amd64",
    "windows-11-arm": "win_arm64",
}


def _version(text: str) -> tuple[int, ...]:
    """Parse ``"3.10"`` into ``(3, 10)``, so versions sort numerically."""
    return tuple(int(p) for p in text.split("."))


def _satisfies(v: tuple[int, ...], clause: str) -> bool:
    """Whether version ``v`` satisfies one ``requires-python`` clause.

    Both sides are padded to equal length with zeros, so ``3.9`` compared
    against ``>=3.9.0`` is equal rather than shorter.
    """
    m = _CLAUSE.match(clause)
    if m is None:
        raise ValueError(f"unsupported requires-python clause: {clause!r}")
    op, bound = m.group(1), _version(m.group(2))
    n = max(len(v), len(bound))
    a = v + (0,) * (n - len(v))
    b = bound + (0,) * (n - len(bound))
    return {
        ">=": a >= b,
        "<=": a <= b,
        "==": a == b,
        "!=": a != b,
        ">": a > b,
        "<": a < b,
    }[op]


def classifier_versions(project: dict) -> list[str]:
    """The classifier versions, sorted by version (not as strings)."""
    found = []
    for c in project.get("classifiers", []):
        m = _CLASSIFIER.match(c)
        if m:
            found.append(m.group(1))
    return sorted(found, key=_version)


def wheel_set(
    project: dict, platforms: dict[str, str | None] | None = None
) -> set[tuple[str, str]]:
    """Every ``(cpXY, platform)`` a release must hold exactly one wheel for.

    Examples
    --------
    >>> project = {
    ...     "classifiers": [
    ...         "Programming Language :: Python :: 3.9",
    ...         "Programming Language :: Python :: 3.11",
    ...     ]
    ... }
    >>> sorted(wheel_set(project, {"win_amd64": None, "win_new": "3.11"}))
    [('cp311', 'win_amd64'), ('cp311', 'win_new'), ('cp39', 'win_amd64')]
    """
    if platforms is None:
        platforms = WHEEL_PLATFORMS
    return {
        ("cp" + v.replace(".", ""), platform)
        for platform, first in platforms.items()
        for v in classifier_versions(project)
        if first is None or _version(v) >= _version(first)
    }


def first_on(platform: str, python: str) -> str | None:
    """The first Python of ``platform``, when ``python`` is older than it.

    ``python`` is a uv request: a version, with or without its dot, or one
    with an implementation in front. Anything else (a path, a range) is not
    judged.

    Examples
    --------
    >>> first_on("win_arm64", "3.10"), first_on("win_arm64", "cpython-3.9.2")
    ('3.11', '3.11')
    >>> first_on("win_arm64", "3.11.4"), first_on("win_amd64", "3.9")
    (None, None)
    >>> first_on("win_arm64", "310"), first_on("win_arm64", "cp311")
    ('3.11', None)
    >>> first_on("win_arm64", "C:/py/python.exe") is None
    True
    """
    first = WHEEL_PLATFORMS[platform]
    m = re.match(r"(?:[a-z]+[-@]?)?(\d)\.?(\d+)", python)
    if first is None or m is None:
        return None
    if _version(f"{m[1]}.{m[2]}") >= _version(first):
        return None
    return first


def primary(project: dict) -> str | None:
    """The primary leg: the floor, so it is in every matrix (see module doc).

    Returns ``None`` when there is no classifier; the gate reports that case.

    Examples
    --------
    >>> primary(
    ...     {
    ...         "classifiers": [
    ...             "Programming Language :: Python :: 3.12",
    ...             "Programming Language :: Python :: 3.9",
    ...         ]
    ...     }
    ... )
    '3.9'
    """
    versions = classifier_versions(project)
    return versions[0] if versions else None


def venv_version(venv: Path) -> str | None:
    """The ``3.N`` a venv was built on, from its ``pyvenv.cfg``.

    ``None`` when there is no venv there, or its config names no version.

    Examples
    --------
    >>> import tempfile
    >>> with tempfile.TemporaryDirectory() as d:
    ...     _ = (Path(d) / "pyvenv.cfg").write_text("version = 3.12.3\\n")
    ...     venv_version(Path(d))
    '3.12'
    >>> venv_version(Path("/nonexistent")) is None
    True
    """
    try:
        text = (venv / "pyvenv.cfg").read_text(encoding="utf-8")
    except OSError:
        return None
    # uv writes version_info; the stdlib's `python -m venv` writes version.
    m = re.search(r"^version(?:_info)?\s*=\s*(\d+\.\d+)", text, re.M)
    return m.group(1) if m else None


def venv_patch(venv: Path) -> str | None:
    """The exact ``3.N.M`` a venv's own interpreter runs; None without one.

    ``pyvenv.cfg`` cannot answer to the patch: uv writes
    ``version_info = 3.14.4`` for one interpreter and ``version_info = 3.13``
    for another. So the venv's python is asked. A venv whose python does not
    start answers None, and the bench refuses it rather than trusting it.

    >>> venv_patch(Path("/nonexistent")) is None
    True
    """
    try:
        out = subprocess.run(
            [
                str(venv / "bin" / "python"),
                "-c",
                "import sys; print('.'.join(map(str, sys.version_info[:3])))",
            ],
            capture_output=True,
            text=True,
            check=True,
            timeout=60,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    return out.stdout.strip() or None


def bench(machines: Path, venv: Path | None) -> tuple[str | None, str | None]:
    """The interpreter the bench targets run on, and a refusal if any.

    The value is `[bench] python` in benchmarks/machines.toml, the one home
    for it. The gated bench targets (the goals named by BENCH_GOALS in the
    Makefile) derive UV_PYTHON from here; no other target does (`--dev` stays
    the newest supported). The gated targets that run first stop on the
    refusal through the `bench-interpreter` prerequisite; bench-interleaved
    runs the same check inside its recipe. A venv already on another patch is
    REFUSED, and not kept (the --dev rule would keep it): the refusal names the
    declared value, the venv's, and the venv to remove. A venv whose
    interpreter does not start gives no value here, so the Makefile's --dev
    fallback rebuilds it on the newest patch of its minor version before this
    check runs; the refusal then names that rebuilt venv. Returns
    ``(value, refusal)``; exactly one is None.

    Examples
    --------
    >>> import tempfile
    >>> d = Path(tempfile.mkdtemp())
    >>> _ = (d / "machines.toml").write_text('[bench]\\npython = "3.13.13"\\n')
    >>> bench(d / "machines.toml", None)
    ('3.13.13', None)
    >>> bench(d / "absent.toml", None)[0] is None
    True
    """
    try:
        with machines.open("rb") as fh:
            value = tomllib.load(fh).get("bench", {}).get("python")
    except OSError:
        value = None
    if not value or not re.fullmatch(r"3\.\d+\.\d+", str(value)):
        return None, (
            f'{machines.name} has no [bench] python = "3.N.M": the bench '
            "targets need one declared interpreter"
        )
    if venv and venv.exists():
        have = venv_patch(venv)
        if have != value:
            return None, (
                f"the bench venv {venv} runs "
                f"{have or 'no working interpreter'}"
                f", but {machines.name} [bench] python declares {value}: a "
                f"bench run uses the declared interpreter. Remove {venv}, "
                f"then rebuild it with UV_PYTHON={value} set: the --dev probe "
                "in the Makefile otherwise rebuilds it on the dev default. "
                "The run is refused, and the venv is not used"
            )
    return value, None


def dev(project: dict, current: str | None = None) -> str | None:
    """The development interpreter: the venv's own, if supported.

    ``current`` is the ``3.N`` of the venv already there, if any. It is kept
    when it is a classifier, since naming another version makes uv rebuild
    the venv. Otherwise the newest classifier, not the newest interpreter
    installed: a version the classifiers do not list is one the lock may
    have no wheels for. Returns ``None`` when there is no classifier.

    Examples
    --------
    >>> dev(
    ...     {
    ...         "classifiers": [
    ...             "Programming Language :: Python :: 3.14",
    ...             "Programming Language :: Python :: 3.9",
    ...         ]
    ...     }
    ... )
    '3.14'
    >>> dev(
    ...     {"classifiers": ["Programming Language :: Python :: 3.12"]},
    ...     current="3.15",
    ... )
    '3.12'
    """
    versions = classifier_versions(project)
    if current in versions:
        return current
    return versions[-1] if versions else None


def check(project: dict) -> list[str]:
    """Every way the classifiers disagree with ``requires-python``."""
    versions = classifier_versions(project)
    spec = project.get("requires-python")
    if not versions:
        return ["no `Programming Language :: Python :: 3.N` classifier"]
    if not spec:
        return ["no `requires-python`"]
    clauses = [c for c in spec.split(",") if c.strip()]
    floors = [
        _version(m.group(2))
        for m in map(_CLAUSE.match, clauses)
        if m and m.group(1) == ">="
    ]
    errors = []
    if len(floors) != 1:
        errors.append(
            f"requires-python {spec!r} must have exactly one `>=` floor"
        )
    elif _version(versions[0]) != floors[0]:
        errors.append(
            f"lowest classifier {versions[0]} is not the requires-python "
            f"floor {'.'.join(map(str, floors[0]))}"
        )
    for v in versions:
        bad = [c.strip() for c in clauses if not _satisfies(_version(v), c)]
        if bad:
            errors.append(
                f"classifier {v} is outside requires-python ({', '.join(bad)})"
            )
    return errors


def _cp(version: str) -> str:
    """A dotted version in cp-tag form.

    >>> _cp("3.10")
    'cp310'
    """
    return "cp" + version.replace(".", "")


def _matrix_pythons(text: str) -> dict[str, object]:
    """``jobs.<id>.strategy.matrix.python`` of every job that has one."""
    # Only the gate reads YAML: --matrix and --primary run on a runner's bare
    # python3, which need not have PyYAML.
    import yaml

    doc = yaml.safe_load(text) or {}
    found = {}
    for job_id, job in (doc.get("jobs") or {}).items():
        strategy = job.get("strategy") if isinstance(job, dict) else None
        matrix = strategy.get("matrix") if isinstance(strategy, dict) else None
        if isinstance(matrix, dict) and "python" in matrix:
            found[str(job_id)] = matrix["python"]
    return found


def release_build_lists(text: str) -> list[tuple[str, list[str]]]:
    """Every job's matrix ``python`` LIST in a workflow, as dotted versions.

    Read from the parsed YAML, so a block list (``- cp39`` lines) is found
    as surely as a flow one (``[cp39, "3.10"]``): a text scan for one
    spelling passed a build job rewritten in the other. A ``${{ … }}``
    expression is not a list -- that is the derived smoke matrix -- and is
    skipped. An entry in neither spelling, including an unquoted ``3.10``
    that YAML reads as the float 3.1, is kept marked so the comparison
    reports it.

    Examples
    --------
    >>> wf = (
    ...     "jobs:\\n  b:\\n    strategy:\\n      matrix:\\n"
    ...     "        python:\\n          - cp39\\n          - '3.10'\\n"
    ... )
    >>> release_build_lists(wf)
    [('b', ['3.9', '3.10'])]
    """
    found = []
    for job_id, py in _matrix_pythons(text).items():
        if not isinstance(py, list):
            continue
        versions = []
        for item in py:
            m = _BUILD_ITEM.match(item) if isinstance(item, str) else None
            if not m:
                versions.append(f"<{item!r}, neither cp3N nor quoted 3.N>")
            elif m.group(1):
                versions.append(f"{m.group(1)}.{m.group(2)}")
            else:
                versions.append(f"{m.group(3)}.{m.group(4)}")
        found.append((job_id, versions))
    return found


def check_release(versions: list[str], text: str, name: str) -> list[str]:
    """Every way ``name``'s build lists disagree with ``versions``.

    Examples
    --------
    >>> wf = "jobs:\\n  b:\\n    strategy:\\n      matrix:\\n        python: "
    >>> check_release(["3.9", "3.10"], wf + "[cp39, cp310]\\n", "r.yml")
    []
    >>> check_release(["3.9"], wf + "[cp39, cp310]\\n", "r.yml")[0]
    'r.yml job b: builds cp310, which no classifier declares'
    """
    errors = []
    for job, py in _matrix_pythons(text).items():
        if not isinstance(py, list) and not (
            isinstance(py, str) and py.strip().startswith("${{")
        ):
            errors.append(
                f"{name} job {job}: matrix python is {py!r}, neither a list "
                "nor a ${{ }} expression, so nothing can be checked"
            )
    lists = release_build_lists(text)
    if not lists:
        return [
            *errors,
            f"{name}: found no job whose matrix python is a list -- the "
            "check did not run, so it has not passed",
        ]
    want = set(versions)
    for job, built in lists:
        missing = [v for v in versions if v not in built]
        extra = [v for v in built if v not in want]
        dups = sorted({v for v in built if built.count(v) > 1})
        if missing:
            errors.append(
                f"{name} job {job}: builds no "
                f"{', '.join(map(_cp, missing))} wheel, but a classifier "
                "declares it (and the smoke will install it)"
            )
        for v in extra:
            shown = _cp(v) if re.fullmatch(r"\d+\.\d+", v) else v
            errors.append(
                f"{name} job {job}: builds {shown}, which no classifier "
                "declares"
            )
        if dups:
            errors.append(
                f"{name} job {job}: lists {', '.join(map(_cp, dups))} twice"
            )
    return errors


def check_excludes(
    versions: list[str],
    text: str,
    name: str,
    platforms: dict[str, str | None] | None = None,
) -> list[str]:
    """Every way a ``tag`` x ``python`` matrix leaves out the wrong legs.

    A platform's first Python is in ``WHEEL_PLATFORMS`` and, in the workflow,
    in the ``exclude`` rows of the jobs that build and smoke it. One row too
    few asks for a wheel numpy has none for; one too many is a wheel that is
    never built, or never smoked.

    Examples
    --------
    >>> wf = (
    ...     "jobs:\\n  b:\\n    strategy:\\n      matrix:\\n"
    ...     "        tag: [new]\\n        python: ['3.9', '3.11']\\n"
    ... )
    >>> check_excludes(["3.9", "3.11"], wf, "r.yml", {"new": "3.11"})
    ['r.yml job b: new must exclude python 3.9, and excludes none']
    """
    import yaml

    if platforms is None:
        platforms = WHEEL_PLATFORMS
    errors = []
    for job, body in (yaml.safe_load(text).get("jobs") or {}).items():
        matrix = ((body or {}).get("strategy") or {}).get("matrix") or {}
        tags = matrix.get("tag")
        if not isinstance(tags, list) or "python" not in matrix:
            continue
        rows = matrix.get("exclude") or []
        for tag in sorted({*tags, *(str(r.get("tag")) for r in rows)}):
            first = platforms.get(tag)
            want = [
                v
                for v in versions
                if first is not None and _version(v) < _version(first)
            ]
            got = [str(r.get("python")) for r in rows if r.get("tag") == tag]
            if sorted(got) != sorted(want):
                errors.append(
                    f"{name} job {job}: {tag} must exclude python "
                    f"{', '.join(want) or 'none'}, and excludes "
                    f"{', '.join(got) or 'none'}"
                )
    return errors


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--matrix", action="store_true")
    mode.add_argument("--primary", action="store_true")
    mode.add_argument("--dev", action="store_true")
    mode.add_argument("--bench", action="store_true")
    mode.add_argument("--first-on", choices=sorted(WHEEL_PLATFORMS))
    ap.add_argument("--python", default="")
    ap.add_argument("--venv", type=Path, default=None)
    ap.add_argument("--machines", type=Path, default=MACHINES)
    ap.add_argument("--pyproject", type=Path, default=ROOT / "pyproject.toml")
    ap.add_argument("--release", type=Path, default=RELEASE_YML)
    args = ap.parse_args(argv)
    if args.first_on:
        print(first_on(args.first_on, args.python) or "", end="")
        return 0
    project = tomllib.loads(args.pyproject.read_text(encoding="utf-8"))[
        "project"
    ]
    if args.matrix:
        versions = classifier_versions(project)
        print(json.dumps(versions))
        return 0 if versions else 1
    if args.primary:
        lead = primary(project)
        if lead is None:
            return 1
        print(lead)
        return 0
    if args.bench:
        value, refusal = bench(args.machines, args.venv)
        if refusal:
            print(f"python-versions: {refusal}", file=sys.stderr)
            return 1
        print(value)
        return 0
    if args.dev:
        current = venv_version(args.venv) if args.venv else None
        newest = dev(project, current)
        if newest is None:
            return 1
        print(newest)
        return 0
    errors = check(project)
    release = args.release.read_text(encoding="utf-8")
    try:
        name = args.release.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        name = str(args.release)
    if not errors:
        versions = classifier_versions(project)
        errors = check_release(versions, release, name)
        errors += check_excludes(versions, release, name)
    for e in errors:
        print(f"python-versions-check: {e}", file=sys.stderr)
    if errors:
        return 1
    versions = classifier_versions(project)
    print(
        f"python-versions-check: OK -- {len(versions)} classifier(s), "
        f"{versions[0]}..{versions[-1]}, floor matches requires-python, "
        f"primary leg {primary(project)}, release build lists match in "
        + ", ".join(job for job, _ in release_build_lists(release))
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

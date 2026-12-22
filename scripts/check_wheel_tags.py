#!/usr/bin/env python3
"""Refuse a wheel whose filename no CPython installer would ever select.

A wheel's filename IS its install contract: pip parses the
``<python>-<abi>-<platform>`` triple and installs the wheel only when one of
its tags is among the tags the running interpreter supports. A malformed
triple does not fail loudly anywhere -- the upload succeeds, PyPI lists the
file, and pip silently skips it and falls back to building the sdist.

That is exactly what shipped in v0.60.0 and v0.61.0 (doppler#1817)::

    doppler_dsp-0.61.0-cp313-cpwin_amd64-win_amd64.whl
    doppler_dsp-0.61.0-cp314-cpwin_amd64-win_amd64.whl

The ABI tag should be ``cp313``/``cp314``. A Windows user on 3.13 or 3.14
needed a C toolchain to install doppler, and nothing in the release noticed:
the post-release smoke installs only the 3.12 Windows wheel, and
``release-watch`` counted archives without reading a wheel name. The bad tag
comes from just-buildit's ``_abi_tag()`` (just-buildit/just-buildit#68); this
gate is doppler's side -- it cannot fix a name, only refuse to publish one.

How a wheel is judged
---------------------
Each name is parsed with :func:`packaging.utils.parse_wheel_filename` (the
same parser pip vendors), so a name pip cannot parse fails here too. Every
tag must name a CPython interpreter, ``cpXY``; from that tag the wheel's OWN
Python ``(X, Y)`` and platform are taken, and the wheel passes only when at
least one of its tags is in :func:`packaging.tags.cpython_tags` for that
version and platform -- i.e. some real CPython ``X.Y`` on that platform would
install it. Judging a name needs no list of expected ones.

Whether one is missing
----------------------
``--expect VERSION`` also holds every source to the whole set: one wheel of
that version for each Python and platform of ``python_versions.wheel_set``,
which is pyproject.toml's classifiers and the ``WHEEL_PLATFORMS`` table. A
wheel that is absent, or that no row asks for, is named. Without it a
platform whose upload was lost publishes as a shorter, clean-looking list.
The set is this tree's, so an older release is held to today's platforms.
A free-threaded or ``abi3`` wheel is in no row, so it is reported as a stray.

``--builds [WORKFLOW]`` asks the same of ``release.yml`` before there is a
release, on every ``make lint``. Each leg of a job that uploads a wheel is
read for its Python and for what decides its platform: the manylinux image,
whose ``AUDITWHEEL_PLAT`` is the tag auditwheel stamps, or that variable or
``--plat`` where the job sets it; ``_PYTHON_HOST_PLATFORM``, with which
``MACOSX_DEPLOYMENT_TARGET`` must agree; or the runner's label
(``python_versions.RUNNER_PLATFORMS``). Those legs must be the set. A leg
that asks for another architecture than its platform's is refused: a setup
action's ``architecture``, and on Windows ``msvc-env.sh``'s argument or
``MSVC_ARCH``. The workflow's own ``env`` counts where a job does not set the
same variable.

What is in it
-------------
A wheel given as a file is opened, and every extension module in it must be
for the wheel's own Python and platform, as the module's name spells them
(``.cpython-313-x86_64-linux-gnu.so``, ``.cp313-win_arm64.pyd``). Building
one Python after another in a checkout once packed the earlier ones' modules
into the later wheels, and nothing else noticed (#3922). A module whose name
says no Python is refused, and so is a wheel with no module at all. The
libraries a repair tool bundles (``<dist>.libs/``, ``.dylibs/``) are not
modules. A name that is no file here, as PyPI's are, is judged by name alone.

Two limits. A macOS module's suffix is ``darwin`` on every architecture, so
one built for the other is not told apart. A free-threaded wheel (``cp313t``)
and a musllinux one are refused whatever they hold: the release builds
neither, and one that did must teach this check its suffix first.

What it does not judge
----------------------
Whether the PLATFORM tag matches the machine that built it (a mislabelled
``manylinux`` wheel parses and passes) -- the per-platform smoke tests own
that. And a free-threaded ``cp313t`` wheel would be refused, since
``cpython_tags`` derives only the default ABI from a bare version; doppler
builds none, and the refusal is the safe direction.

Where the names come from
-------------------------
Positional arguments are wheel paths or bare filenames (``release.yml`` passes
the built ``dist/*.whl`` before ``publish-python``). ``--pypi DIST VERSION``
adds the filenames PyPI lists for that release and ``--release REPO TAG`` the
GitHub Release's assets (``make release-watch`` passes both, after the
release is verified). Zero wheels in total is a failure, never a pass: a
fetch that returned nothing is not evidence that every wheel is good.

Examples
--------
The two names from the issue, one shipped broken and one correct::

    $ python scripts/check_wheel_tags.py \\
    >     doppler_dsp-0.61.0-cp313-cpwin_amd64-win_amd64.whl
    FAIL doppler_dsp-0.61.0-cp313-cpwin_amd64-win_amd64.whl: no tag ...
    $ echo $?
    1
    $ python scripts/check_wheel_tags.py \\
    >     doppler_dsp-0.61.0-cp313-cp313-win_amd64.whl
    ok   doppler_dsp-0.61.0-cp313-cp313-win_amd64.whl  (cp313-cp313-win_amd64)
    1 wheel(s): 1 installable, 0 refused
"""

from __future__ import annotations

import argparse
import itertools
import json
import re
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path, PurePath

import yaml
from packaging.tags import cpython_tags
from packaging.utils import InvalidWheelFilename, parse_wheel_filename
from packaging.version import Version
from python_versions import (
    RELEASE_YML,
    ROOT,
    RUNNER_PLATFORMS,
    tomllib,
    wheel_set,
)

# `cp3` + minor. The interpreter tag spells the version without a dot, so
# cp313 is 3.13 and cp39 is 3.9 -- the major is always one digit for CPython 3.
_CPYTHON = re.compile(r"^cp(\d)(\d+)$")

# An extension module's suffix: `.cpython-313-x86_64-linux-gnu.so`,
# `.cpython-313-darwin.so` or `.cp313-win_amd64.pyd`.
_MODULE = re.compile(r"\.(?:cpython-|cp)(\d+)-([\w-]+)\.(?:so|pyd)$")


def judge(name: str) -> tuple[bool, str]:
    """Return ``(installable, reason)`` for one wheel filename.

    Parameters
    ----------
    name : str
        A wheel's filename (a path is reduced to its basename by the caller).

    Returns
    -------
    tuple of (bool, str)
        Whether some CPython for the wheel's own version and platform would
        install it, and the accepted tag or the reason it was refused.

    Examples
    --------
    >>> judge("doppler_dsp-0.61.0-cp313-cpwin_amd64-win_amd64.whl")[0]
    False
    >>> judge("doppler_dsp-0.61.0-cp313-cp313-win_amd64.whl")
    (True, 'cp313-cp313-win_amd64')
    >>> judge("doppler_dsp-0.61.0-py3-none-any.whl")
    (False, "tag 'py3-none-any' is not a CPython (cpXY) tag")
    """
    try:
        _, _, _, tags = parse_wheel_filename(name)
    except InvalidWheelFilename as exc:
        return False, f"unparseable: {exc}"
    for tag in sorted(tags, key=str):
        m = _CPYTHON.match(tag.interpreter)
        if m is None:
            return False, f"tag '{tag}' is not a CPython (cpXY) tag"
        version = (int(m.group(1)), int(m.group(2)))
        if tag in set(
            cpython_tags(python_version=version, platforms=[tag.platform])
        ):
            return True, str(tag)
    return False, (
        "no tag is among cpython_tags() for its own Python -- pip would "
        "skip it and build the sdist: " + ", ".join(sorted(map(str, tags)))
    )


def compare(
    names: list[str], version: str, want: set[tuple[str, str]]
) -> list[str]:
    """Every way ``names`` is not exactly the wheels ``want`` asks for.

    A wheel answers for ``(cpXY, platform)`` when one of its tags is that
    pair with the matching ABI, so a manylinux wheel's two platform tags are
    one wheel. A name pip cannot parse answers for nothing.

    Examples
    --------
    >>> want = {("cp313", "win_amd64"), ("cp314", "win_amd64")}
    >>> compare(["d-1.0-cp313-cp313-win_amd64.whl"], "1.0", want)
    ['missing: cp314 win_amd64']
    >>> compare(["d-1.0-cp313-cp313-win32.whl"], "1.0", set())
    ['not in the set: d-1.0-cp313-cp313-win32.whl']

    The version is compared normalized, as a wheel's name spells it:

    >>> compare(["d-1.0rc1-cp313-cp313-win_amd64.whl"], "1.0-rc1", want)
    ['missing: cp314 win_amd64']
    """
    version = str(Version(version))
    found: dict[tuple[str, str], list[str]] = {}
    problems = []
    for name in names:
        try:
            _, built, _, tags = parse_wheel_filename(name)
        except InvalidWheelFilename:
            built, tags = None, frozenset()
        keys = {
            (t.interpreter, t.platform) for t in tags if t.abi == t.interpreter
        } & want
        if not keys or str(built) != version:
            problems.append(f"not in the set: {name}")
            continue
        for key in keys:
            found.setdefault(key, []).append(name)
    for key in sorted(want - set(found)):
        problems.append(f"missing: {' '.join(key)}")
    for key, twice in sorted(found.items()):
        if len(twice) > 1:
            problems.append(f"{' '.join(key)} twice: {', '.join(twice)}")
    return problems


def legs(job: dict) -> list[dict]:
    """The matrix legs GitHub runs for a job, one ``{}`` without a matrix.

    The product of the matrix's lists, less the ``exclude`` rows, with each
    ``include`` row added to the legs it agrees with. A row that agrees with
    none is a leg of its own.

    Examples
    --------
    >>> matrix = {
    ...     "tag": ["a", "b"],
    ...     "python": ["3.9"],
    ...     "exclude": [{"tag": "b", "python": "3.9"}],
    ...     "include": [{"tag": "a", "runner": "x"}],
    ... }
    >>> legs({"strategy": {"matrix": matrix}})
    [{'tag': 'a', 'python': '3.9', 'runner': 'x'}]
    >>> matrix = {"python": ["3.9"], "include": [{"python": "3.9t"}]}
    >>> legs({"strategy": {"matrix": matrix}})
    [{'python': '3.9'}, {'python': '3.9t'}]
    """
    matrix = dict((job.get("strategy") or {}).get("matrix") or {})
    exclude = matrix.pop("exclude", [])
    include = matrix.pop("include", [])
    axes = {k: v for k, v in matrix.items() if isinstance(v, list)}
    product = [
        dict(zip(axes, values)) for values in itertools.product(*axes.values())
    ]
    out = [
        leg
        for leg in product
        if (axes or not include)
        and not any(
            all(leg.get(k) == v for k, v in r.items()) for r in exclude
        )
    ]
    own = []
    for row in include:
        fits = [
            leg
            for leg in out
            if all(leg[k] == v for k, v in row.items() if k in axes)
        ]
        for leg in fits:
            leg.update(row)
        if not fits:
            own.append(dict(row))
    return out + own


def expand(text: str, leg: dict) -> str:
    """``text`` with each ``${{ matrix.a.b }}`` replaced by the leg's value.

    Examples
    --------
    >>> expand("m_${{ matrix.arch.tag }}:x", {"arch": {"tag": "aarch64"}})
    'm_aarch64:x'
    """

    def value(m: re.Match[str]) -> str:
        at: object = leg
        for key in m.group(1).split("."):
            at = at.get(key) if isinstance(at, dict) else None
        return m.group(0) if at is None else str(at)

    return re.sub(r"\$\{\{\s*matrix\.([\w.-]+)\s*\}\}", value, text)


def leg_architectures(job: dict, leg: dict) -> list[tuple[str, str]]:
    """Each place a leg names an architecture, and the one it names."""
    said = []
    for at in (job, *(job.get("steps") or [])):
        for source, value in (
            ("MSVC_ARCH", (at.get("env") or {}).get("MSVC_ARCH")),
            ("architecture", (at.get("with") or {}).get("architecture")),
        ):
            if value is not None:
                said.append((source, expand(str(value), leg)))
        run = expand(str(at.get("run", "")), leg)
        for word in re.findall(r"msvc-env\.sh[ \t]+[\"']?([^\s\"']+)", run):
            said.append(("msvc-env.sh", word))
    return said


def leg_platform(job: dict, leg: dict) -> str:
    """The platform tag a build leg's wheel gets, from what decides it.

    Raises
    ------
    ValueError
        Nothing decides it, or two things disagree.
    """
    script = "\n".join(
        expand(str(s.get("run", "")), leg) for s in job.get("steps") or []
    )
    env = {k: expand(str(v), leg) for k, v in (job.get("env") or {}).items()}
    found = set(re.findall(r"quay\.io/pypa/(manylinux_\d+_\d+_\w+)", script))
    stamped = re.findall(r"(?:AUDITWHEEL_PLAT=|--plat[= ])[\"']?(\w+)", script)
    if "AUDITWHEEL_PLAT" in env:
        stamped.append(env["AUDITWHEEL_PLAT"])
    if stamped:
        found = set(stamped)
    if "_PYTHON_HOST_PLATFORM" in env:
        host = re.sub(r"[-.]", "_", env["_PYTHON_HOST_PLATFORM"])
        least = env.get("MACOSX_DEPLOYMENT_TARGET", "unset")
        if not host.startswith(f"macosx_{least.replace('.', '_')}_"):
            raise ValueError(
                f"_PYTHON_HOST_PLATFORM says {host}, and "
                f"MACOSX_DEPLOYMENT_TARGET is {least}"
            )
        found.add(host)
    label = expand(str(job.get("runs-on", "")), leg)
    if label in RUNNER_PLATFORMS:
        found.add(RUNNER_PLATFORMS[label])
    if len(found) != 1:
        raise ValueError(
            f"its platform on `{label}` cannot be read: "
            + (" and ".join(sorted(found)) or "nothing names one")
        )
    platform = found.pop()
    arm = platform.endswith(("arm64", "aarch64"))
    for source, word in leg_architectures(job, leg):
        if source != "architecture" and not platform.startswith("win"):
            continue  # only the Windows build reads it
        if word.lower() != ("arm64" if arm else "x64"):
            raise ValueError(
                f"it builds {platform} on `{label}`, and {source} asks for "
                f"{word}"
            )
    return platform


def check_builds(text: str, want: set[tuple[str, str]]) -> list[str]:
    """Every way a release workflow's wheel builds are not ``want``."""
    built: dict[tuple[str, str], str] = {}
    problems = []
    doc = yaml.safe_load(text) or {}
    for name, body in (doc.get("jobs") or {}).items():
        env = {**(doc.get("env") or {}), **(body.get("env") or {})}
        job = {**body, "env": env}
        if not any(
            str(s.get("uses", "")).startswith("actions/upload-artifact@")
            and ".whl" in str((s.get("with") or {}).get("path", ""))
            for s in job.get("steps") or []
        ):
            continue
        for leg in legs(job):
            try:
                platform = leg_platform(job, leg)
            except ValueError as exc:
                if f"job {name}: {exc}" not in problems:
                    problems.append(f"job {name}: {exc}")
                continue
            python = re.sub(r"^cp|\.", "", str(leg.get("python")))
            key = (f"cp{python}", platform)
            if key in built:
                problems.append(
                    f"jobs {built[key]} and {name} both build {' '.join(key)}"
                )
            built[key] = name
    problems += [
        f"no job builds {' '.join(k)}, which the set asks for"
        for k in sorted(want - set(built))
    ]
    problems += [
        f"job {built[k]} builds {' '.join(k)}, which the set does not have"
        for k in sorted(set(built) - want)
    ]
    return problems


def judge_modules(wheel: str, files: list[str]) -> tuple[bool, str]:
    """Return ``(sound, reason)`` for the files in a wheel :func:`judge` took.

    Parameters
    ----------
    wheel : str
        The wheel's filename, for the Python and platform it is tagged with.
    files : list of str
        The paths in it.

    Returns
    -------
    tuple of (bool, str)
        Whether every extension module is the wheel's own, and how many there
        are or which are not.

    Examples
    --------
    >>> judge_modules("d-1.0-cp313-cp313-win_arm64.whl",
    ...               ["d/a.cp313-win_arm64.pyd", "d/a.cp311-win_arm64.pyd"])
    (False, '1 of 2 extension module(s) not cp313 win_arm64: \
d/a.cp311-win_arm64.pyd')
    >>> judge_modules("d-1.0-cp313-cp313-manylinux_2_28_aarch64.whl",
    ...               ["d/a.cpython-313-aarch64-linux-gnu.so", "d.libs/b.so"])
    (True, '1 module(s)')
    """
    _, _, _, tags = parse_wheel_filename(wheel)
    own = {(t.interpreter[2:], _module_platform(t.platform)) for t in tags}
    modules = [
        f
        for f in files
        if f.endswith((".so", ".pyd"))
        and not re.search(r"(^|/)(\.dylibs|[^/]+\.libs)/", f)
    ]
    foreign = [
        f
        for f in modules
        if (m := _MODULE.search(f)) is None or m.groups() not in own
    ]
    if not modules:
        return False, "no extension module in it"
    if foreign:
        tag = min(tags, key=str)
        more = f" and {len(foreign) - 3} more" if len(foreign) > 3 else ""
        return False, (
            f"{len(foreign)} of {len(modules)} extension module(s) not "
            f"{tag.interpreter} {tag.platform}: "
            + ", ".join(foreign[:3])
            + more
        )
    return True, f"{len(modules)} module(s)"


def _module_platform(platform: str) -> str:
    """The platform an extension's suffix says, for a wheel's platform tag.

    Examples
    --------
    >>> _module_platform("manylinux_2_28_x86_64")
    'x86_64-linux-gnu'
    >>> _module_platform("macosx_11_0_arm64"), _module_platform("win_amd64")
    ('darwin', 'win_amd64')
    """
    if platform.startswith("macosx_"):
        return "darwin"  # every architecture's, so that is not told apart
    m = re.fullmatch(r"(?:manylinux\w*?_|linux_)(x86_64|aarch64)", platform)
    return f"{m.group(1)}-linux-gnu" if m else platform


def pypi_wheels(dist: str, version: str) -> list[str]:
    """Filenames of the wheels PyPI lists for ``dist==version``."""
    url = f"https://pypi.org/pypi/{dist}/{version}/json"
    with urllib.request.urlopen(url, timeout=30) as resp:
        files = json.load(resp)["urls"]
    return [f["filename"] for f in files if f["filename"].endswith(".whl")]


def release_wheels(repo: str, tag: str) -> list[str]:
    """Filenames of the wheels attached to a GitHub Release."""
    out = subprocess.run(
        [
            "gh",
            "release",
            "view",
            tag,
            "--repo",
            repo,
            "--json",
            "assets",
            "--jq",
            ".assets[].name",
        ],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    return [n for n in out.split() if n.endswith(".whl")]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("wheels", nargs="*", help="wheel paths or filenames")
    ap.add_argument(
        "--pypi",
        nargs=2,
        metavar=("DIST", "VERSION"),
        help="also check the wheels PyPI lists for a release",
    )
    ap.add_argument(
        "--release",
        nargs=2,
        metavar=("REPO", "TAG"),
        help="also check a GitHub Release's wheel assets",
    )
    ap.add_argument(
        "--expect",
        metavar="VERSION",
        help="hold every source to this version's whole set of wheels",
    )
    ap.add_argument(
        "--builds",
        nargs="?",
        type=Path,
        const=RELEASE_YML,
        metavar="WORKFLOW",
        help="hold release.yml's wheel builds to the set, and stop there",
    )
    args = ap.parse_args(argv)
    want: set[tuple[str, str]] = set()
    if args.expect or args.builds:
        with (ROOT / "pyproject.toml").open("rb") as fh:
            want = wheel_set(tomllib.load(fh)["project"])
    if args.builds:
        problems = check_builds(args.builds.read_text("utf-8"), want)
        for line in problems:
            print(f"python-versions-check: {args.builds.name}: {line}")
        if not problems:
            print(
                f"python-versions-check: OK -- {args.builds.name} builds the "
                f"{len(want)} wheels of the set"
            )
        return 1 if problems else 0

    sources: list[tuple[str, list[str]]] = []
    if args.wheels:
        sources.append(("given", args.wheels))
    if args.pypi:
        sources.append(
            (f"PyPI {args.pypi[0]}=={args.pypi[1]}", pypi_wheels(*args.pypi))
        )
    if args.release:
        sources.append(
            (
                f"GitHub Release {args.release[1]}",
                release_wheels(*args.release),
            )
        )

    total = refused = empty = apart = 0
    for label, names in sources:
        if not names:
            print(f"FAIL {label}: no wheels found -- nothing was checked")
            empty += 1
            continue
        for given in names:
            name = PurePath(given).name
            ok, why = judge(name)
            if ok and Path(given).is_file():
                with zipfile.ZipFile(given) as z:
                    ok, inside = judge_modules(name, z.namelist())
                why = f"{why}, {inside}" if ok else inside
            total += 1
            if ok:
                print(f"ok   {name}  ({why})")
            else:
                refused += 1
                print(f"FAIL {name}: {why}")
        if args.expect:
            problems = compare(
                [PurePath(given).name for given in names],
                args.expect,
                want,
            )
            apart += len(problems)
            for line in problems:
                print(f"FAIL {label}: {line}")
            if not problems:
                print(f"ok   {label}: all {len(want)} expected wheels")
    if not sources:
        print("FAIL no wheels given -- nothing was checked")
        return 1
    print(
        f"{total} wheel(s): {total - refused} installable, {refused} refused"
    )
    return 1 if refused or empty or apart else 0


if __name__ == "__main__":
    sys.exit(main())

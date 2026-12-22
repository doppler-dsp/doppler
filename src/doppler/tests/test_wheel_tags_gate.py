"""The wheel-tag gate, driven over the exact names that shipped (doppler#1817).

v0.60.0 and v0.61.0 published Windows wheels for 3.13/3.14 tagged
``cp313-cpwin_amd64-win_amd64``. PyPI accepted them and pip skipped them,
falling back to the sdist, so a Windows user needed a C toolchain. The gate
(``scripts/check_wheel_tags.py``, behind ``make check-wheel-tags`` in
``release.yml`` and ``make release-wheel-tags`` in ``release-watch``) refuses
a wheel none of whose tags is in ``cpython_tags()`` for its own Python.

This is the sabotage that proves it: the published broken names must go red,
and their corrected spellings -- plus every other platform doppler builds --
must stay green. No network: the ``--pypi``/``--release`` faces only fetch
names, and the judging is what is under test here.
"""

from __future__ import annotations

import importlib.util
import os
import subprocess
import sys
import zipfile
from typing import TYPE_CHECKING

import pytest
import yaml

from doppler.tests._repo import nested_make_env, repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "check_wheel_tags.py"

# Verbatim from the v0.61.0 PyPI listing.
SHIPPED_BROKEN = [
    "doppler_dsp-0.61.0-cp313-cpwin_amd64-win_amd64.whl",
    "doppler_dsp-0.61.0-cp314-cpwin_amd64-win_amd64.whl",
]

# One per platform doppler builds, from the same listing, plus the corrected
# spellings of the two above.
INSTALLABLE = [
    "doppler_dsp-0.61.0-cp313-cp313-win_amd64.whl",
    "doppler_dsp-0.61.0-cp314-cp314-win_amd64.whl",
    "doppler_dsp-0.61.0-cp39-cp39-win_amd64.whl",
    "doppler_dsp-0.61.0-cp312-cp312-macosx_11_0_arm64.whl",
    "doppler_dsp-0.61.0-cp310-cp310-"
    "manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl",
    "doppler_dsp-0.61.0-cp314-cp314-"
    "manylinux_2_27_aarch64.manylinux_2_28_aarch64.whl",
]


def _gate(*names: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), *names],
        capture_output=True,
        text=True,
        check=False,
    )


@pytest.mark.parametrize("name", SHIPPED_BROKEN)
def test_refuses_the_names_that_shipped(name: str) -> None:
    r = _gate(name)
    assert r.returncode == 1, r.stdout
    assert f"FAIL {name}" in r.stdout


def test_accepts_every_platform_doppler_builds() -> None:
    r = _gate(*INSTALLABLE)
    assert r.returncode == 0, r.stdout
    assert f"{len(INSTALLABLE)} installable, 0 refused" in r.stdout


def test_one_bad_wheel_fails_the_whole_set() -> None:
    """A release is refused on one bad name among many good ones."""
    r = _gate(*INSTALLABLE, SHIPPED_BROKEN[0])
    assert r.returncode == 1, r.stdout
    assert "1 refused" in r.stdout


def test_a_path_is_judged_by_its_basename() -> None:
    """release.yml passes dist/*.whl paths, not bare names."""
    assert _gate(f"dist/{INSTALLABLE[0]}").returncode == 0
    assert _gate(f"dist/{SHIPPED_BROKEN[0]}").returncode == 1


@pytest.mark.parametrize(
    ("name", "why"),
    [
        ("doppler_dsp-0.61.0-py3-none-any.whl", "not a CPython"),
        ("doppler_dsp-0.61.0-cp313-cp313.whl", "unparseable"),
        # An unmatched shell glob arrives as its literal pattern.
        ("dist/*.whl", "unparseable"),
    ],
)
def test_refuses_what_is_not_a_cpython_wheel(name: str, why: str) -> None:
    r = _gate(name)
    assert r.returncode == 1, r.stdout
    assert why in r.stdout


def test_nothing_to_check_is_not_a_pass() -> None:
    r = _gate()
    assert r.returncode == 1, r.stdout
    assert "nothing was checked" in r.stdout


_spec = importlib.util.spec_from_file_location(
    "python_versions", SCRIPT.with_name("python_versions.py")
)
assert _spec is not None
assert _spec.loader is not None
_pv = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_pv)

#: How release.yml's jobs spell each platform in a wheel's name: auditwheel
#: writes both manylinux tags. A new platform needs its spelling here.
SPELLED = {
    "manylinux_2_28_x86_64": "manylinux_2_27_x86_64.manylinux_2_28_x86_64",
    "manylinux_2_28_aarch64": "manylinux_2_27_aarch64.manylinux_2_28_aarch64",
    "macosx_11_0_arm64": "macosx_11_0_arm64",
    "win_amd64": "win_amd64",
    "win_arm64": "win_arm64",
}


def _release() -> list[str]:
    """Every wheel of a whole release, as the jobs name them."""
    text = (SCRIPT.parents[1] / "pyproject.toml").read_bytes()
    project = _pv.tomllib.loads(text.decode("utf-8"))["project"]
    return [
        f"doppler_dsp-1.2.3-{py}-{py}-{SPELLED[platform]}.whl"
        for py, platform in sorted(_pv.wheel_set(project))
    ]


def test_a_whole_release_passes() -> None:
    names = _release()
    assert len(names) >= len(_pv.WHEEL_PLATFORMS)
    r = _gate("--expect", "1.2.3", *names)
    assert r.returncode == 0, r.stdout + r.stderr
    assert f"all {len(names)} expected wheels" in r.stdout


def test_a_platform_that_uploaded_nothing_is_named() -> None:
    names = _release()
    kept = [n for n in names if "win_amd64" not in n]
    r = _gate("--expect", "1.2.3", *kept)
    assert r.returncode == 1, r.stdout
    assert r.stdout.count("missing: ") == len(names) - len(kept) > 0
    assert r.stdout.count("missing: ") == r.stdout.count(" win_amd64\n")


def test_one_missing_python_is_named() -> None:
    kept = [n for n in _release() if not ("cp313" in n and "macosx" in n)]
    r = _gate("--expect", "1.2.3", *kept)
    assert r.returncode == 1, r.stdout
    assert r.stdout.count("missing: ") == 1
    assert "missing: cp313 macosx_11_0_arm64" in r.stdout


@pytest.mark.parametrize(
    "stray",
    [
        "doppler_dsp-1.2.3-cp313-cp313-win32.whl",
        "doppler_dsp-1.2.3-cp38-cp38-win_amd64.whl",
        "doppler_dsp-1.2.2-cp313-cp313-win_amd64.whl",
    ],
)
def test_a_stray_wheel_is_named(stray: str) -> None:
    """Another platform, another Python, or another version."""
    r = _gate("--expect", "1.2.3", *_release(), stray)
    assert r.returncode == 1, r.stdout
    assert f"not in the set: {stray}" in r.stdout


def test_the_same_wheel_twice_is_named() -> None:
    names = _release()
    twice = "doppler_dsp-1.2.3-cp313-cp313-manylinux_2_28_x86_64.whl"
    r = _gate("--expect", "1.2.3", *names, twice)
    assert r.returncode == 1, r.stdout
    assert "cp313 manylinux_2_28_x86_64 twice" in r.stdout


def test_a_platform_starts_at_its_first_python() -> None:
    project = {
        "classifiers": [
            f"Programming Language :: Python :: {v}" for v in ("3.9", "3.11")
        ]
    }
    got = _pv.wheel_set(project, {"everywhere": None, "late": "3.11"})
    assert got == {
        ("cp39", "everywhere"),
        ("cp311", "everywhere"),
        ("cp311", "late"),
    }


def test_the_release_and_ship_ask_for_the_whole_set() -> None:
    """Without VERSION the target checks names alone, and would pass."""
    root = SCRIPT.parents[1]
    jobs = yaml.safe_load(
        (root / ".github/workflows/release.yml").read_text(encoding="utf-8")
    )["jobs"]
    (step,) = [
        s
        for s in jobs["wheel-tags"]["steps"]
        if "check-wheel-tags" in str(s.get("run", ""))
    ]
    assert step["env"] == {
        "VERSION": "${{ needs.verify-version.outputs.version }}"
    }
    assert 'VERSION="$VERSION"' in step["run"]
    assert "verify-version" in jobs["wheel-tags"]["needs"]
    make = (root / "Makefile").read_text(encoding="utf-8")
    assert "--expect $(VERSION) --pypi doppler-dsp $(VERSION)" in make


def test_the_version_is_compared_normalized() -> None:
    """A tag v1.2.3-rc1 names wheels that spell it 1.2.3rc1."""
    names = [n.replace("-1.2.3-", "-1.2.3rc1-") for n in _release()]
    r = _gate("--expect", "1.2.3-rc1", *names)
    assert r.returncode == 0, r.stdout


RELEASE = SCRIPT.parents[1] / ".github/workflows/release.yml"
#: build-windows' compiler step, the first of its kind in the file.
MSVC = "      - name: MSVC developer environment (${{ matrix.msvc }})\n"
IMAGE = "quay.io/pypa/manylinux_2_28_${{ matrix.arch.tag }} "


@pytest.mark.parametrize(
    ("old", "new", "says"),
    [
        ("", "", "OK -- release.yml builds the"),
        (
            IMAGE,
            IMAGE.replace("2_28", "2_34"),
            "no job builds cp39 manylinux_2_28_x86_64",
        ),
        (
            "          - { tag: aarch64, runner: ubuntu-24.04-arm }\n",
            "",
            "no job builds cp39 manylinux_2_28_aarch64",
        ),
        (
            "docker run --rm ",
            "docker run --rm -e AUDITWHEEL_PLAT=manylinux_2_34_x86_64 ",
            "job build-python builds cp39 manylinux_2_34_x86_64",
        ),
        (
            'MACOSX_DEPLOYMENT_TARGET: "11.0"',
            'MACOSX_DEPLOYMENT_TARGET: "12.0"',
            "says macosx_11_0_arm64, and MACOSX_DEPLOYMENT_TARGET is 12.0",
        ),
        (
            '_PYTHON_HOST_PLATFORM: "macosx-11.0-arm64"',
            '_PYTHON_HOST_PLATFORM: "macosx-11.0-universal2"',
            "job build-macos builds cp39 macosx_11_0_universal2",
        ),
        (
            "{ tag: win_arm64, runner: windows-11-arm,",
            "{ tag: win_arm64, runner: windows-2031,",
            "its platform on `windows-2031` cannot be read: nothing names",
        ),
        (
            "{ tag: win_arm64, runner: windows-11-arm, msvc: arm64 }",
            "{ tag: win_arm64, runner: windows-2025, msvc: x64 }",
            "jobs build-windows and build-windows both build cp311 win_amd64",
        ),
        (
            '          - { tag: win_arm64, python: "3.10" }\n',
            "",
            "job build-windows builds cp310 win_arm64, which the set does not",
        ),
        (
            "          - { tag: aarch64, runner: ubuntu-24.04-arm }\n",
            "          - { tag: aarch64, runner: ubuntu-24.04-arm }\n"
            "        include:\n"
            "          - python: cp314t\n"
            "            arch: { tag: x86_64, runner: ubuntu-24.04 }\n",
            "job build-python builds cp314t manylinux_2_28_x86_64, which the",
        ),
        (
            MSVC,
            "      - uses: actions/setup-python@v7\n"
            "        with: { architecture: x86 }\n" + MSVC,
            "it builds win_amd64 on `windows-2025`, and architecture asks for "
            "x86",
        ),
        (
            "{ tag: win_amd64, runner: windows-2025, msvc: x64 }",
            "{ tag: win_amd64, runner: windows-2025, msvc: arm64 }",
            "win_amd64 on `windows-2025`, and msvc-env.sh asks for arm64",
        ),
        (
            MSVC,
            f"{MSVC}        env: {{ MSVC_ARCH: x86 }}\n",
            "win_amd64 on `windows-2025`, and MSVC_ARCH asks for x86",
        ),
        (
            "\nenv:\n",
            "\nenv:\n  MSVC_ARCH: arm64\n",
            "win_amd64 on `windows-2025`, and MSVC_ARCH asks for arm64",
        ),
    ],
    ids=[
        "as-it-is",
        "image",
        "arch",
        "stamp",
        "target",
        "host",
        "runner",
        "runner-twice",
        "python",
        "include",
        "setup-python",
        "msvc-env",
        "msvc-arch",
        "workflow-env",
    ],
)
def test_the_release_builds_the_set(
    tmp_path: Path, old: str, new: str, says: str
) -> None:
    """Each thing that decides a wheel's platform, on every pull request."""
    text = RELEASE.read_text(encoding="utf-8")
    assert old in text
    wf = tmp_path / "release.yml"
    wf.write_text(text.replace(old, new, 1), encoding="utf-8")
    r = _gate("--builds", str(wf))
    assert says in r.stdout, r.stdout + r.stderr
    assert r.returncode == (1 if old else 0)


@pytest.mark.parametrize("workflow", ["x64", "arm64"])
def test_a_workflow_env_that_changes_no_wheel_passes(
    tmp_path: Path, workflow: str
) -> None:
    """The Linux and macOS legs do not read it, and a job's own wins."""
    text = RELEASE.read_text(encoding="utf-8")
    text = text.replace("\nenv:\n", f"\nenv:\n  MSVC_ARCH: {workflow}\n", 1)
    head = "\n  build-windows:\n"
    assert head in text
    own = "    env: { MSVC_ARCH: '${{ matrix.msvc }}' }\n"
    wf = tmp_path / "release.yml"
    wf.write_text(text.replace(head, head + own), encoding="utf-8")
    r = _gate("--builds", str(wf))
    assert r.returncode == 0, r.stdout + r.stderr


# ── what is in the wheel (#3922) ────────────────────────────────────────────

LINUX = "manylinux_2_27_x86_64.manylinux_2_28_x86_64"


def _wheel(tmp: Path, platform: str, *files: str) -> str:
    """A cp313 wheel on disk holding ``files`` and nothing real."""
    path = tmp / f"doppler_dsp-1.0-cp313-cp313-{platform}.whl"
    with zipfile.ZipFile(path, "w") as z:
        for name in ("doppler/__init__.py", *files):
            z.writestr(name, "")
    return str(path)


@pytest.mark.parametrize(
    ("platform", "own"),
    [
        (LINUX, "x.cpython-313-x86_64-linux-gnu.so"),
        ("linux_aarch64", "x.cpython-313-aarch64-linux-gnu.so"),
        ("macosx_11_0_arm64", "x.cpython-313-darwin.so"),
        ("win_amd64", "x.cp313-win_amd64.pyd"),
        ("win_arm64", "x.cp313-win_arm64.pyd"),
    ],
)
def test_a_module_dropped_in_is_refused(
    tmp_path: Path, platform: str, own: str
) -> None:
    """Its own modules pass, and one of another Python beside them does not."""
    files = [f"doppler/a/{own}", f"doppler/b/{own}"]
    r = _gate(_wheel(tmp_path, platform, *files))
    assert r.returncode == 0, r.stdout
    assert "2 module(s)" in r.stdout
    foreign = f"doppler/a/{own.replace('313', '312')}"
    r = _gate(_wheel(tmp_path, platform, *files, foreign))
    assert r.returncode == 1, r.stdout
    assert "1 of 3 extension module(s) not cp313" in r.stdout
    assert foreign in r.stdout


@pytest.mark.parametrize(
    ("files", "why"),
    [
        (["doppler/x.cpython-313-aarch64-linux-gnu.so"], "1 of 1 extension"),
        (["doppler/x.cpython-313t-x86_64-linux-gnu.so"], "1 of 1 extension"),
        (["doppler/x.so"], "1 of 1 extension"),
        (["doppler_dsp.libs/libz-1.so"], "no extension module in it"),
        ([], "no extension module in it"),
    ],
    ids=["platform", "free-threaded", "untagged", "only-a-library", "none"],
)
def test_a_wheel_without_its_own_modules_is_refused(
    tmp_path: Path, files: list[str], why: str
) -> None:
    r = _gate(_wheel(tmp_path, LINUX, *files))
    assert r.returncode == 1, r.stdout
    assert why in r.stdout


def test_a_bundled_library_is_not_a_module(tmp_path: Path) -> None:
    own = "doppler/x.cpython-313-x86_64-linux-gnu.so"
    r = _gate(_wheel(tmp_path, LINUX, own, "doppler_dsp.libs/libz-1.so"))
    assert r.returncode == 0, r.stdout
    assert "1 module(s)" in r.stdout


def test_a_whole_release_given_as_files_passes(tmp_path: Path) -> None:
    """As release.yml asks: paths in dist/, opened, and held to the set."""
    paths = []
    for name in _release():
        py, _, platform = name.removesuffix(".whl").split("-")[2:]
        end = {
            "manylinux_2_28_x86_64": f"cpython-{py[2:]}-x86_64-linux-gnu.so",
            "manylinux_2_28_aarch64": f"cpython-{py[2:]}-aarch64-linux-gnu.so",
            "macosx_11_0_arm64": f"cpython-{py[2:]}-darwin.so",
            "win_amd64": f"{py}-win_amd64.pyd",
            "win_arm64": f"{py}-win_arm64.pyd",
        }[platform.split(".")[-1]]
        path = tmp_path / "dist" / name
        path.parent.mkdir(exist_ok=True)
        with zipfile.ZipFile(path, "w") as z:
            z.writestr(f"doppler/x.{end}", "")
        paths.append(str(path))
    r = _gate("--expect", "1.2.3", *paths)
    assert r.returncode == 0, r.stdout + r.stderr
    assert r.stdout.count("1 module(s)") == len(paths)
    assert f"all {len(paths)} expected wheels" in r.stdout
    r = _gate("--expect", "1.2.3", *paths[1:])
    assert r.returncode == 1, r.stdout
    assert r.stdout.count("missing: ") == 1
    assert "not in the set" not in r.stdout


def test_a_free_threaded_wheel_is_named_as_one(tmp_path: Path) -> None:
    path = tmp_path / "doppler_dsp-1.0-cp313-cp313t-win_amd64.whl"
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("doppler/x.cp313-win_amd64.pyd", "")
        z.writestr("doppler/x.cp312-win_amd64.pyd", "")
    r = _gate(str(path))
    assert r.returncode == 1, r.stdout
    assert "cp313-cp313t-win_amd64\n" in r.stdout


def _bare(
    tmp: Path, build: str, *args: str
) -> subprocess.CompletedProcess[str]:
    """``make check-wheel-tags`` without WHEELS; ``build`` is the build."""
    script = tmp / "build.py"
    script.write_text(
        "import pathlib, sys, zipfile\n"
        "out = pathlib.Path(sys.argv[sys.argv.index('--out-dir') + 1])\n"
        "def wheel(suffix):\n"
        "    name = 'd-1.0-cp313-cp313-linux_x86_64.whl'\n"
        "    with zipfile.ZipFile(out / name, 'w') as z:\n"
        "        z.writestr('d/x' + suffix, '')\n" + build,
        encoding="utf-8",
    )
    py = sys.executable.replace(os.sep, "/")
    return subprocess.run(
        [
            "make",
            "check-wheel-tags",
            f"WHEEL_CMD={py} {script.as_posix()}",
            f"WHEEL_TAGS={py} {SCRIPT.as_posix()}",
            f"WHEEL_TAGS_DIR={(tmp / 'out').as_posix()}",
            *args,
        ],
        cwd=repo_root(__file__),
        env=nested_make_env(),
        capture_output=True,
        text=True,
    )


OWN = "wheel('.cpython-313-x86_64-linux-gnu.so')\n"


def test_the_bare_check_judges_only_the_wheel_it_built(tmp_path: Path) -> None:
    """The second run does not see the first one's wheel."""
    bad = _bare(tmp_path, "wheel('.cpython-312-x86_64-linux-gnu.so')\n")
    assert bad.returncode != 0
    assert "1 of 1 extension module(s) not cp313" in bad.stdout
    r = _bare(tmp_path, OWN)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "1 wheel(s): 1 installable" in r.stdout


def test_a_failed_repair_still_leaves_a_wheel_to_judge(tmp_path: Path) -> None:
    r = _bare(tmp_path, OWN + "sys.exit(2)\n")
    assert r.returncode == 0, r.stdout + r.stderr
    assert "judging it unrepaired" in r.stdout
    foreign = "wheel('.cpython-312-x86_64-linux-gnu.so')\nsys.exit(2)\n"
    r = _bare(tmp_path, foreign)
    assert r.returncode != 0
    assert "1 of 1 extension module(s) not cp313" in r.stdout


def test_a_build_that_leaves_no_wheel_is_red(tmp_path: Path) -> None:
    r = _bare(tmp_path, "sys.exit(2)\n")
    assert r.returncode != 0
    assert "the build left no wheel" in r.stdout


def test_an_empty_list_of_wheels_is_red(tmp_path: Path) -> None:
    """``WHEELS="$(ls dist/*.whl)"`` where the build uploaded nothing."""
    r = _bare(tmp_path, OWN, "WHEELS=")
    assert r.returncode != 0
    assert "nothing was checked" in r.stdout


def test_a_version_without_wheels_is_refused(tmp_path: Path) -> None:
    """One built wheel is never the whole set."""
    r = _bare(tmp_path, OWN, "VERSION=1.0")
    assert r.returncode != 0
    assert "needs the whole set" in r.stdout


def _just_build(
    tmp: Path, suffix: str, *more: str
) -> tuple[subprocess.CompletedProcess[str], Path, Path]:
    """``make just-build`` on a tree of two Pythons' modules, unbuilt.

    ``-o pyext`` takes the build as done, so the recipe that stages the
    wheel's files is the Makefile's own.
    """
    src, out = tmp / "pkg", tmp / "out"
    (src / "a").mkdir(parents=True)
    for name in (
        "__init__.py",
        "a/x.cp313-win_arm64.pyd",
        "a/x.cp311-win_arm64.pyd",
        "a/x.cpython-312-darwin.so",
        *more,
    ):
        (src / name).write_text("", encoding="utf-8")
    r = subprocess.run(
        [
            "make",
            "-o",
            "pyext",
            "just-build",
            f"PYEXT_DIR={src.as_posix()}",
            f"JUST_BUILDIT_OUTPUT_DIR={out.as_posix()}",
            f"JUST_BUILDIT_EXT_SUFFIX={suffix}",
        ],
        cwd=repo_root(__file__),
        env=nested_make_env(),
        capture_output=True,
        text=True,
    )
    return r, src, out / "doppler"


def _files(root: Path) -> list[str]:
    return sorted(
        os.path.relpath(p, root).replace(os.sep, "/")
        for p in root.rglob("*")
        if p.is_file()
    )


def test_the_wheel_is_staged_with_its_own_modules(tmp_path: Path) -> None:
    r, src, out = _just_build(tmp_path, ".cp313-win_arm64.pyd")
    assert r.returncode == 0, r.stdout + r.stderr
    assert _files(out) == ["__init__.py", "a/x.cp313-win_arm64.pyd"]
    assert len(_files(src)) == 4, "the source tree keeps every Python's"


def test_staging_without_a_suffix_stops(tmp_path: Path) -> None:
    """An empty one matches every module, so it would remove none."""
    r, _, _ = _just_build(tmp_path, "")
    assert r.returncode != 0
    assert "JUST_BUILDIT_EXT_SUFFIX is not set" in r.stdout


@pytest.mark.parametrize(
    "odd", ["a/x.abi3.so", "a/x.so", "libfoo.so", "a/x.pyd"]
)
def test_a_library_of_no_python_stops_the_build(
    tmp_path: Path, odd: str
) -> None:
    """Dropping it silently would ship a wheel without what it needs."""
    r, _, _ = _just_build(tmp_path, ".cp313-win_arm64.pyd", odd)
    assert r.returncode != 0
    assert "not an extension module of any one Python" in r.stdout
    assert odd in r.stdout

"""`make nats-vendor-fresh-check` is safe to run, and reads what it claims.

The gate (`scripts/check_nats_vendor_fresh.py`, #1936/#1981) DELETES its
build directory, which made two hazards worth pinning:

- a directory from the environment (`NATS_FRESH_DIR=.`, `=build`) would
  have wiped the checkout or the main tree;
- a recipe that names `$(MAKE)` runs even under `make -n`, so a dry run of
  `make gates` would have executed it.

It also parses doppler's options out of CMakeLists.txt, and a `-D` spelled
in a way the parser does not know must fail rather than drop out of the
check. Its live behaviour (premise reproduced, then the options kept)
needs cmake and a compiler and runs in CI's Build legs; these cases pin the
guards everywhere.
"""

from __future__ import annotations

import argparse
import importlib.util
import os
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_nats_vendor_fresh.py"

linux_only = pytest.mark.skipif(
    not sys.platform.startswith("linux"),
    reason="the gate skips off Linux before any path check",
)


def _gate(root: Path, build_dir: str, *protect: str) -> str:
    """Run the gate against `root`; it must refuse, and touch nothing."""
    args = [sys.executable, str(SCRIPT), "--root", str(root)]
    args += ["--build-dir", build_dir]
    for p in protect:
        args += ["--protect", p]
    r = subprocess.run(args, capture_output=True, text=True)
    assert r.returncode == 2, r.stdout + r.stderr
    assert "refused, nothing touched" in r.stdout
    return r.stdout


@linux_only
@pytest.mark.parametrize(
    ("build_dir", "why"),
    [
        (".", "not strictly inside"),
        ("..", "not strictly inside"),
        ("/tmp", "not strictly inside"),
        ("build", "protected tree"),
        ("build/sub", "protected tree"),
    ],
    ids=["the-checkout", "its-parent", "outside", "main-tree", "inside-it"],
)
def test_a_dangerous_build_dir_is_refused(
    tmp_path: Path, build_dir: str, why: str
) -> None:
    (tmp_path / "build").mkdir()
    keep = tmp_path / "build" / "precious"
    keep.write_text("x", encoding="utf-8")
    assert why in _gate(tmp_path, build_dir, "build")
    assert keep.read_text(encoding="utf-8") == "x"


@linux_only
def test_an_existing_dir_it_did_not_make_is_refused(tmp_path: Path) -> None:
    other = tmp_path / "somebodys-tree"
    other.mkdir()
    (other / "work").write_text("x", encoding="utf-8")
    assert "was not made by this gate" in _gate(tmp_path, "somebodys-tree")
    assert (other / "work").exists()


@pytest.fixture
def gate(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    monkeypatch.syspath_prepend(str(REPO / "scripts"))
    spec = importlib.util.spec_from_file_location("_t_nvf", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _args(*lines: str) -> str:
    return "set(_NATS_CONFIGURE_ARGS\n" + "\n".join(lines) + ")\n"


def test_the_real_cmakelists_parses_completely(gate: ModuleType) -> None:
    text = (REPO / "CMakeLists.txt").read_text(encoding="utf-8")
    opts = gate.expected_options(text)
    assert opts["NATS_BUILD_STREAMING"] == "OFF"
    assert "CMAKE_C_COMPILER" not in opts  # the parent's, not expected


@pytest.mark.parametrize(
    "line",
    ["    -DNATS_X:BOOL=OFF", "    -D NATS_X=OFF"],
    ids=["typed", "spaced"],
)
def test_an_unknown_d_spelling_is_refused(gate: ModuleType, line: str) -> None:
    text = _args("    -DCMAKE_C_COMPILER=${CC}", "    -DA=OFF", line)
    with pytest.raises(gate.RefusedError, match="drop out of the check"):
        gate.expected_options(text)


def _dry_run(*args: str, **env: str) -> subprocess.CompletedProcess[str]:
    drop = {"MAKEFLAGS", "MFLAGS", "MAKELEVEL"}
    clean = {k: v for k, v in os.environ.items() if k not in drop} | env
    return subprocess.run(
        ["make", "-n", "--no-print-directory", *args],
        capture_output=True,
        text=True,
        cwd=REPO,
        env=clean,
    )


def test_a_dry_run_executes_nothing() -> None:
    """A recipe naming $(MAKE) runs even under -n; this one must not."""
    r = _dry_run("nats-vendor-fresh-check")
    assert r.returncode == 0, r.stderr
    assert "check_nats_vendor_fresh.py" in r.stdout  # printed...
    assert not (REPO / "build-nats-fresh").exists()  # ...not run
    assert "nats-vendor-fresh:" not in r.stdout + r.stderr


def test_the_environment_cannot_aim_the_delete() -> None:
    """NATS_FRESH_DIR is plain `=`: an exported value is ignored."""
    r = _dry_run("nats-vendor-fresh-check", NATS_FRESH_DIR=".")
    assert r.returncode == 0, r.stderr
    assert "--build-dir build-nats-fresh" in r.stdout


@linux_only
def test_a_failed_run_leaves_no_scratch_tree(tmp_path: Path) -> None:
    """#3587: a run that fails leaves build-nats-fresh behind, and make
    coverage then fails on it. A cmake that cannot configure is the failure
    here; the tree must be gone when the gate exits.
    """
    (tmp_path / "vendor").mkdir()
    (tmp_path / "vendor" / "nats.c").write_text("\n")
    (tmp_path / "CMakeLists.txt").write_text(
        (REPO / "CMakeLists.txt").read_text(encoding="utf-8"),
        encoding="utf-8",
    )
    build = tmp_path / "build-nats-fresh"
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--root",
            str(tmp_path),
            "--build-dir",
            "build-nats-fresh",
            "--cmake",
            "/bin/false",
        ],
        capture_output=True,
        text=True,
    )
    assert r.returncode != 0, r.stdout + r.stderr  # the seed did fail...
    assert not build.exists(), "the scratch tree outlived the failed run"


# The two premise branches and the flag (#3587). A cmake that KEEPS the -D
# cannot make the stale state, so the gate must say "premise absent" and,
# in CI, fail. The live cases fake that cmake with a wrapper; the decision
# itself is pinned directly, because a lost option can't be made by
# configuring the vendor, whose cmake is the parent's own.
SENTINEL = "DOPPLER_PREMISE_SENTINEL"  # the gate's own constant, restated
needs_cmake = pytest.mark.skipif(
    shutil.which("cmake") is None, reason="needs cmake and a compiler"
)


def _keeping_cmake(tmp_path: Path) -> Path:
    """The real cmake, but one that keeps the sentinel -D across a reconfigure.

    When asked to configure with the sentinel, it writes the sentinel into
    the cache it leaves and configures cleanly, which is what a cmake that
    keeps a -D does. The real cmake is no help here: on CI's image it drops
    the -D and then fails on the defaults it falls back to (#3603), so the
    keeping cmake must not inherit that exit.
    """
    real = shutil.which("cmake")
    assert real is not None
    wrapper = tmp_path / "keeping-cmake"
    wrapper.write_text(
        f"""#!{sys.executable}
import os
import subprocess
import sys

args = sys.argv[1:]
rc = subprocess.run([{real!r}, *args]).returncode
if any(a.startswith("-D{SENTINEL}=") for a in args):
    cache = os.path.join(args[args.index("-B") + 1], "CMakeCache.txt")
    with open(cache, "a", encoding="utf-8") as f:
        f.write("{SENTINEL}:UNINITIALIZED=1\\n")
    rc = 0
sys.exit(rc)
""",
        encoding="utf-8",
    )
    wrapper.chmod(0o755)
    return wrapper


def _live(
    cmake: str, scratch: str, *extra: str
) -> subprocess.CompletedProcess[str]:
    """The gate on the real tree, in a scratch dir it removes itself.

    `scratch` is unique per test: xdist runs these in parallel, and two
    gates sharing one directory delete each other's configure.

    It is in the checkout, not under `tmp_path`, because the gate's step 3
    runs the checkout's own `make build` with it as BUILD_DIR, and the gate
    refuses a build dir outside its root (the #1936 delete guard). So its
    name starts with `build`: every walk of the tree skips a directory by
    that name before opening it, and one that walks into it races this
    test's removal (#3911).
    """
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--build-dir",
            scratch,
            "--cmake",
            cmake,
            *extra,
        ],
        capture_output=True,
        text=True,
        cwd=REPO,
    )


@linux_only
@needs_cmake
def test_premise_absent_with_intact_options_passes(tmp_path: Path) -> None:
    scratch = f"build-nats-pin-{tmp_path.name}"
    r = _live(str(_keeping_cmake(tmp_path)), scratch)
    out = r.stdout + r.stderr
    assert r.returncode == 0, out
    assert "premise absent" in out
    assert "kept all" in out
    assert "was given its target" in out
    assert not (REPO / scratch).exists()


@linux_only
@needs_cmake
def test_premise_absent_under_require_premise_fails(tmp_path: Path) -> None:
    scratch = f"build-nats-pin-{tmp_path.name}"
    r = _live(str(_keeping_cmake(tmp_path)), scratch, "--require-premise")
    out = r.stdout + r.stderr
    assert r.returncode == 1, out
    assert "premise absent" in out
    assert "--require-premise: failing" in out
    assert not (REPO / scratch).exists()


def test_a_lost_option_fails_whatever_the_premise(gate: ModuleType) -> None:
    wrong = {"NATS_BUILD_STREAMING": ("OFF", "(absent)")}
    assert gate.gate_result(0, wrong) == 1  # the options check decides
    assert gate.gate_result(1, {}) == 1  # a failed build never passes
    assert gate.gate_result(0, {}) == 0


@linux_only
@pytest.mark.parametrize(
    ("given", "code"),
    [("arm64-pc-windows-msvc", 0), ("x86_64-pc-windows-msvc", 1), (None, 1)],
)
def test_a_vendor_not_given_its_target_fails(
    gate: ModuleType,
    monkeypatch: pytest.MonkeyPatch,
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
    given: str | None,
    code: int,
) -> None:
    """A green build whose vendor cache lacks doppler's target is red.

    Nothing is configured or built: `run` stands in for cmake and make and
    writes the cache each would leave.
    """
    cc = tmp_path / "cc"
    cc.touch()
    build = tmp_path / "build"
    (build / "alias").mkdir(parents=True)

    def run(cmd: list[str], **_: object) -> subprocess.CompletedProcess[str]:
        made = cmd[0] == "make"
        lines = [f"CMAKE_C_COMPILER:FILEPATH={cc}"]
        if made:
            lines.append("NATS_BUILD_STREAMING:BOOL=OFF")
            if given:
                lines.append(f"{gate.TARGET}:STRING={given}")
        into = build / ("libnats-vendor" if made else "control")
        into.mkdir(exist_ok=True)
        (into / "CMakeCache.txt").write_text(
            "\n".join(lines) + "\n", encoding="utf-8"
        )
        return subprocess.CompletedProcess(cmd, 0, "", "")

    monkeypatch.setattr(gate.subprocess, "run", run)
    args = argparse.Namespace(root=REPO, cmake="cmake", require_premise=False)
    want = {
        "NATS_BUILD_STREAMING": "OFF",
        gate.TARGET: "arm64-pc-windows-msvc",
    }
    assert gate._check(args, build, cc, want) == code
    out = capsys.readouterr().out
    assert ("must pass doppler's own on" in out) == (code == 1)


def test_make_passes_the_flag_only_when_asked() -> None:
    cmd = ["nats-vendor-fresh-check"]
    assert "--require-premise" not in _dry_run(*cmd).stdout
    flagged = _dry_run(*cmd, NATS_REQUIRE_PREMISE="1").stdout
    assert "--require-premise" in flagged


def test_ci_runs_the_gate_with_the_flag() -> None:
    """The execution home: CI's step is the one that must fail on absence."""
    ci = (REPO / ".github" / "workflows" / "ci.yml").read_text(
        encoding="utf-8"
    )
    assert "make nats-vendor-fresh-check NATS_REQUIRE_PREMISE=1" in ci


def _fake_cmake(tmp_path: Path, name: str, body: str) -> Path:
    """A cmake wrapper whose control call (the one with the sentinel) runs
    `body`; every other call is the real cmake, untouched.

    `body` is Python run in place of the control configure's result. It sees
    `real`, `args` and `rc` (the real cmake's exit, when it was run).
    """
    real = shutil.which("cmake")
    assert real is not None
    wrapper = tmp_path / name
    wrapper.write_text(
        f"""#!{sys.executable}
import os
import subprocess
import sys

real = {real!r}
args = sys.argv[1:]
control = any(a.startswith("-D{SENTINEL}=") for a in args)
if not control:
    sys.exit(subprocess.run([real, *args]).returncode)
{body}
""",
        encoding="utf-8",
    )
    wrapper.chmod(0o755)
    return wrapper


@linux_only
@needs_cmake
def test_a_control_that_drops_the_sentinel_and_exits_1_is_reproduced(
    tmp_path: Path,
) -> None:
    """#3603's CI case, made on any cmake: the control configure exits 1
    after the compiler change, its cache names the new compiler and has no
    sentinel. That is the stale state (#1936), so the gate must say so and
    go on to check the options, not call the premise unknown.
    """
    cmake = _fake_cmake(
        tmp_path,
        "dropping-cmake",
        f"""
rc = subprocess.run([real, *args]).returncode
cache = os.path.join(args[args.index("-B") + 1], "CMakeCache.txt")
with open(cache, encoding="utf-8") as f:
    kept = [ln for ln in f if not ln.startswith("{SENTINEL}")]
with open(cache, "w", encoding="utf-8") as f:
    f.writelines(kept)
sys.exit(1)
""",
    )
    scratch = f"build-nats-pin-{tmp_path.name}"
    r = _live(str(cmake), scratch)
    out = r.stdout + r.stderr
    assert r.returncode == 0, out
    assert "premise reproduced" in out
    assert "(control exit 1)" in out
    assert "kept all" in out  # the options check ran after it
    assert not (REPO / scratch).exists()


@linux_only
@needs_cmake
def test_a_control_that_never_reached_the_change_is_unknown(
    tmp_path: Path,
) -> None:
    """A control that fails before the compiler change leaves the seed's
    cache, which names the alias. That is not the premise, so it is unknown
    and the gate fails.
    """
    cmake = _fake_cmake(tmp_path, "broken-cmake", "sys.exit(1)")
    scratch = f"build-nats-pin-{tmp_path.name}"
    r = _live(str(cmake), scratch)
    out = r.stdout + r.stderr
    assert r.returncode == 1, out
    assert "never reached the" in out
    assert "premise is unknown" in out
    assert not (REPO / scratch).exists()

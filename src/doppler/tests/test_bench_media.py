"""A file benchmark is recorded under the medium it was measured on (#4129).

`scripts/bench_media.py` chooses the two folders, and refuses one that is not
what its label says. Each test hands it, or a benchmark behind it, a folder
under the wrong label and requires that no row comes out.
"""

from __future__ import annotations

import doctest
import importlib.util
import json
import os
import shutil
import subprocess
import sys

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
SCRIPT = ROOT / "scripts" / "bench_media.py"
VARS = {
    "memory": "DOPPLER_BENCH_MEMORY_DIR",
    "disk": "DOPPLER_BENCH_DISK_DIR",
}

if not SCRIPT.exists():
    pytest.skip("needs the source tree", allow_module_level=True)

# Registered, and under a name of its own: doctest looks a function's module up
# by name, and finds no example once another test has imported the script.
_spec = importlib.util.spec_from_file_location("_bench_media_here", SCRIPT)
assert _spec and _spec.loader
bm = importlib.util.module_from_spec(_spec)
sys.modules[_spec.name] = bm
_spec.loader.exec_module(bm)

#: A tmpfs folder this system has, to pass off as a disk.
TMPFS = "/dev/shm"
needs_tmpfs = pytest.mark.skipif(
    bm.mount_type(TMPFS, bm._mountinfo()) != "tmpfs",
    reason="no tmpfs at /dev/shm: only Linux says what a folder is on",
)
#: A mount table names POSIX paths, so no line of one holds a Windows folder.
posix_paths = posix_only("hands a Linux mount table to a POSIX folder")


@posix_paths
def test_the_examples_in_the_script_hold():
    done = doctest.testmod(bm)
    assert done.attempted and not done.failed


def info(kind: str) -> str:
    return f"1 0 0:1 / / rw - {kind} none rw\n"


@posix_paths
@pytest.mark.parametrize(
    ("medium", "kind", "said"),
    [
        ("memory", "tmpfs", None),
        ("memory", "ext4", "is on ext4, which is not memory"),
        ("memory", "overlay", "is on overlay, which is not memory"),
        ("disk", "btrfs", None),
        ("disk", "overlay", None),
        ("disk", "tmpfs", "is on tmpfs, which is not disk"),
        # Nothing here knows whether these are a disk, so they are refused.
        ("disk", "9p", "is on 9p, which is not disk"),
        ("disk", "nfs4", "is on nfs4, which is not disk"),
    ],
)
def test_a_folder_on_the_wrong_filesystem_is_refused(
    tmp_path, medium, kind, said
):
    why = bm.refusal(medium, str(tmp_path), info(kind), need=0)
    assert why is None if said is None else said in why


def test_a_folder_that_cannot_be_measured_in_is_refused(tmp_path):
    here = str(tmp_path)
    assert "does not exist" in bm.refusal("disk", here + "/no", info("ext4"))
    # A system with no mount table, as Windows and macOS: the label cannot
    # be checked.
    assert "cannot be checked" in bm.refusal("disk", here, "")


@posix_paths
def test_a_folder_without_room_is_refused(tmp_path):
    why = bm.refusal("disk", str(tmp_path), info("ext4"), need=1 << 62)
    assert "MB free" in why


def script(env, *args):
    return subprocess.run(
        [sys.executable, str(SCRIPT), *args],
        capture_output=True,
        encoding="utf-8",
        env={**os.environ, **env},
        check=False,
    )


@needs_tmpfs
def test_a_refused_folder_reaches_no_benchmark():
    """The caller's own value is replaced by nothing, not passed on."""
    wrong = {VARS["disk"]: TMPFS}
    done = script(wrong, "--env")
    assert f"export {VARS['disk']}=''" in done.stdout
    assert "is on tmpfs, which is not disk" in done.stderr
    assert script(wrong).returncode == 1


@needs_tmpfs
def test_a_release_run_stops_before_it_builds(monkeypatch, capsys):
    """Otherwise its row counts would fail it, but only after a pass."""
    monkeypatch.syspath_prepend(str(SCRIPT.parent))
    import bench_interleaved as inter

    def too_late(*args, **kwargs):
        raise AssertionError("the run went on to its first command")

    monkeypatch.setattr(inter, "clear_published_copies", lambda base: 0)
    monkeypatch.setattr(inter, "bench_args_set", lambda: "")
    monkeypatch.setattr(inter, "machine_not_ready", lambda: [])
    monkeypatch.setattr(inter, "_run", too_late)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    monkeypatch.setenv(VARS["disk"], TMPFS)
    assert inter.main() == 2
    assert "is on tmpfs, which is not disk" in capsys.readouterr().out


@needs_tmpfs
def test_a_timed_python_run_records_no_row_under_a_wrong_label(tmp_path):
    """The real benchmark, timed, with a memory folder passed off as disk:
    the disk row is skipped and says why. Its memory row is recorded, which
    shows the run did time something."""
    out = tmp_path / "rows.json"
    bench = "src/doppler/wfm/benchmarks/bench_wfm_writer.py"
    env = {**os.environ, VARS["disk"]: TMPFS, VARS["memory"]: TMPFS}
    env.pop("PYTEST_XDIST_WORKER", None)
    env.pop("PYTEST_ADDOPTS", None)
    if bm.refusal("memory", TMPFS):
        pytest.skip("no room in /dev/shm for a memory row")
    done = subprocess.run(
        [
            *(sys.executable, "-m", "pytest", str(ROOT / bench)),
            *("-q", "-rs", "-p", "no:cacheprovider", "-p", "no:xdist"),
            *("-k", "cf32", "--benchmark-only", "--benchmark-max-time=0.01"),
            *("--benchmark-min-rounds=1", f"--benchmark-json={out}"),
        ],
        capture_output=True,
        encoding="utf-8",
        env=env,
        cwd=ROOT,
        check=False,
    )
    assert done.returncode == 0, done.stdout + done.stderr
    assert "is on tmpfs, which is not disk" in done.stdout
    rows = [
        b["name"]
        for b in json.loads(out.read_text(encoding="utf-8"))["benchmarks"]
    ]
    assert rows == ["test_write_64k[cf32-medium=memory]"]


@pytest.mark.skipif(
    shutil.which("cc") is None or sys.platform == "win32", reason="needs cc"
)
def test_a_c_benchmark_without_a_folder_leaves_the_row_out(tmp_path):
    """`bench_media.h` with one folder given, and the other refused."""
    src = tmp_path / "m.c"
    src.write_text(
        f'#include "{ROOT}/native/benchmarks/bench_media.h"\n'
        "int main (void)\n{\n  char p[512];\n"
        "  for (int m = 0; m < BENCH_MEDIA_N; m++)\n"
        '    if (bench_media_path (p, sizeof p, bench_media[m], "x"))\n'
        '      printf ("%s %s\\n", bench_media[m], p);\n'
        "  return 0;\n}\n",
        encoding="utf-8",
    )
    exe = tmp_path / "m"
    subprocess.run(["cc", "-Wall", "-Werror", src, "-o", exe], check=True)
    env = {**os.environ, VARS["memory"]: "/some/where", VARS["disk"]: ""}
    done = subprocess.run(
        [exe], capture_output=True, encoding="utf-8", env=env, check=True
    )
    (row,) = done.stdout.splitlines()
    assert row.startswith("memory /some/where/dp_bench_")
    assert row.endswith(".x")
    assert "no disk folder" in done.stderr


def test_the_next_release_finds_a_split_rows_previous_number(
    monkeypatch, tmp_path
):
    """A release compares each row with the last published one, and re-runs a
    row that moved over 5 %. A split row was published under its old name; if
    that name were not resolved by release, the row would have no previous
    number and a slowdown of it would not be reported."""
    monkeypatch.syspath_prepend(str(SCRIPT.parent))
    import bench_interleaved as inter

    table = {
        "py:a::t": [
            {"to": "py:a::t[medium=memory]", "until": "v0.89.0"},
            {"to": "py:a::t[medium=disk]", "from": "v0.90.0"},
        ]
    }
    for release, mean in (("v0.89.0", 1.0), ("v0.93.0", 3.0)):
        rows = [{"name": "bench_a::t", "stats": {"mean": mean}}]
        (tmp_path / release).mkdir()
        (tmp_path / release / "portable.json").write_text(
            json.dumps({"benchmarks": rows})
        )

    def previous(version):
        return inter.previous_numbers(
            "portable", version, renames=table, root=str(tmp_path)
        )[2]

    assert previous("v0.94.0") == {"py:a::t[medium=disk]": 3.0}
    assert previous("v0.90.0") == {"py:a::t[medium=memory]": 1.0}

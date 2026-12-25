"""The group fragment writer names its group and interpreter, and never a host.

`bench_interleaved.write_fragment` is the one path a group's four files take
to disk (`make bench-interleaved GROUP=`). Each test reads back the
files that path wrote, so a regression in the writer shows in what a box
actually produces, not in a fixture the writer never saw. Every failing case
below was sabotaged red before it was accepted (see the commit message).
"""

import importlib.util
import json
import sys
from types import SimpleNamespace

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root() / "scripts"
FILES = ("portable.json", "portable-c.json", "native.json", "native-c.json")
HOST = "example-host-0000"
TOOLCHAIN = {"compiler": "gcc 16.2.1", "python": "3.13.13"}


@pytest.fixture(scope="module")
def bi():
    spec = importlib.util.spec_from_file_location(
        "bench_interleaved_test", SCRIPTS / "bench_interleaved.py"
    )
    mod = importlib.util.module_from_spec(spec)
    sys.modules["bench_interleaved_test"] = mod
    spec.loader.exec_module(mod)
    yield mod
    sys.modules.pop("bench_interleaved_test", None)


@pytest.fixture(scope="module")
def ba():
    spec = importlib.util.spec_from_file_location(
        "bench_assemble_writer_test", SCRIPTS / "bench_assemble.py"
    )
    mod = importlib.util.module_from_spec(spec)
    sys.modules["bench_assemble_writer_test"] = mod
    spec.loader.exec_module(mod)
    yield mod
    sys.modules.pop("bench_assemble_writer_test", None)


def merged_files():
    """Four merged snapshots as `main` holds them before writing: the
    `machine_info` a box really records, hostname included, and the
    `collect_meta` record `main` attaches."""
    machine = {"node": HOST, "cpu": {"brand_raw": "AMD Ryzen AI 9 465"}}
    meta = {"commit": "abc1234", "measured_at": "2026-12-10T09:00:00"}
    return {
        name: {
            "machine_info": machine,
            "benchmarks": [{"name": "fir::step"}],
            "doppler_meta": dict(meta),
        }
        for name in FILES
    }


def test_a_fragment_names_its_group_machine_commit_and_toolchain(bi, tmp_path):
    """Every file the writer produced carries the keys the assembler reads.

    Failing case: a file missing any of the four keys is not a fragment.
    Sabotage: drop `fragment_meta` from `write_fragment` and this goes red.
    """
    dst = tmp_path / "v0.90.0" / "box-a"
    bi.write_fragment(str(dst), merged_files(), "box-a", "abc1234", TOOLCHAIN)
    for name in FILES:
        meta = json.loads((dst / name).read_text(encoding="utf-8"))[
            "doppler_meta"
        ]
        assert meta["group"] == "box-a", name
        assert meta["machine"] == "box-a", name
        assert meta["commit"] == "abc1234", name
        assert meta["toolchain"] == TOOLCHAIN, name
        assert meta["measured_at"] == "2026-12-10T09:00:00", name


def test_a_fragment_never_carries_the_hostname(bi, tmp_path):
    """The hostname is in no file the writer produced, at any depth.

    Failing case: the box's `machine_info.node` is the hostname the public
    set must not name. Sabotage: skip `publishable` in `write_fragment` and
    the `node` key and the host string both reach disk, so this goes red.
    """
    dst = tmp_path / "v0.90.0" / "box-a"
    bi.write_fragment(str(dst), merged_files(), "box-a", "abc1234", TOOLCHAIN)
    for name in FILES:
        text = (dst / name).read_text(encoding="utf-8")
        assert HOST not in text, name
        assert "node" not in json.loads(text)["machine_info"], name
        # The rest of machine_info is kept: publishable strips one key only.
        assert json.loads(text)["machine_info"]["cpu"], name


def test_the_assembler_reads_what_the_writer_wrote(bi, ba, tmp_path):
    """The writer's output is a fragment the assembler accepts as read.

    Failing case: a writer that drops a key leaves the assembler with a
    named `not a fragment` refusal instead of a set.
    """
    dst = tmp_path / "v0.90.0" / "box-a"
    bi.write_fragment(str(dst), merged_files(), "box-a", "abc1234", TOOLCHAIN)
    files, problems = ba.read_fragment(dst)
    assert problems == [], problems
    assert files is not None and set(files) == set(FILES)


def test_builds_with_two_interpreters_name_no_fragment(bi):
    """A fragment has one interpreter: two builds on two of them are refused.

    Failing case: a portable pass on 3.13.13 and a native pass on 3.14.10
    would otherwise be written as one fragment that names only one of them.
    Sabotage: drop the `pys` check in `fragment_toolchain` and this goes red.
    """
    info = {"portable": ("gcc 16.2.1", ""), "native": ("gcc 16.2.1", "")}
    ids = {
        "portable": {"python_version": "3.13.13"},
        "native": {"python_version": "3.14.10"},
    }
    toolchain, refusal = bi.fragment_toolchain(info, ids)
    assert toolchain is None
    assert "one interpreter" in refusal and "3.14.10" in refusal


def test_builds_with_two_compilers_name_no_fragment(bi):
    """The same refusal for a compiler: one toolchain per fragment.

    Failing case: two compilers under one fragment name only the first.
    Sabotage: drop the `compilers` check and this goes red.
    """
    info = {"portable": ("gcc 16.2.1", ""), "native": ("clang 22.1.3", "")}
    ids = {b: {"python_version": "3.13.13"} for b in info}
    toolchain, refusal = bi.fragment_toolchain(info, ids)
    assert toolchain is None
    assert "different compilers" in refusal


def test_one_toolchain_for_both_builds_is_named(bi):
    """Agreeing builds name their one compiler and one interpreter.

    The passing case beside the two refusals: without it, a refusal that
    fired on every input would pass them all.
    """
    info = {"portable": ("gcc 16.2.1", ""), "native": ("gcc 16.2.1", "")}
    ids = {b: {"python_version": "3.13.13"} for b in info}
    assert bi.fragment_toolchain(info, ids) == (TOOLCHAIN, None)


def test_a_failed_rerun_leaves_no_earlier_fragment(bi, tmp_path):
    """A fragment from an earlier run is gone before a new run starts.

    Failing case: a rerun that fails writes nothing, so the earlier run's
    four files would stand in the directory where the assembler reads this
    group's fragment. Sabotage: make `clear_fragment` a no-op and the
    leftover file survives, so this goes red.
    """
    dst = tmp_path / "v0.90.0" / "box-a"
    bi.write_fragment(str(dst), merged_files(), "box-a", "abc1234", TOOLCHAIN)
    assert len(list(dst.glob("*.json"))) == 4
    bi.clear_fragment(str(dst))
    assert list(dst.glob("*.json")) == []


class _StopError(Exception):
    """Raised by a stub where the run would go on past the point under test."""


def _fake_groups(bi, monkeypatch, c=("fir",), py=()):
    """Replace groups.toml with one group, so the tests do not depend on it.

    Without this, a rebalance of the real file would change what these
    tests mean. ``c`` and ``py`` set whether the group selects any rows.
    """
    doc = {
        "group": {
            "box-c": {
                "machine": "box-c",
                "exclusive": False,
                "c": list(c),
                "py": list(py),
                "rows": 1,
            }
        }
    }
    monkeypatch.setattr(bi.bg, "load", lambda: doc)


def _launch(bi, monkeypatch, tmp_path, extra_argv, c=("fir",), py=()):
    """Drive the real `main()` for a group, with the repo root in tmp_path.

    The refusals and the clear are the real code; only what happens after
    the clear is stubbed, so the run stops there with `_StopError`. Every
    call that would reach the machine or git is stubbed, so no test here
    reads the real load gate or the real repository.
    """
    _fake_groups(bi, monkeypatch, c=c, py=py)
    monkeypatch.setattr(bi, "REPO", str(tmp_path))
    monkeypatch.setattr(bi, "PUBLISHED", str(tmp_path / "published"))
    monkeypatch.setattr(bi, "machine_not_ready", lambda: [])
    monkeypatch.setattr(bi.bench_media, "problems", lambda: [])
    monkeypatch.setattr(bi, "_provenance", lambda commit, base: "prov")
    monkeypatch.setattr(
        bi, "_run", lambda *a, **k: SimpleNamespace(stdout="abc1234\n")
    )

    def stop(*a, **k):
        raise _StopError

    monkeypatch.setattr(bi, "setup_worktree", stop)
    monkeypatch.setattr(
        sys, "argv", ["bench-interleaved", "9.9.9", *extra_argv]
    )
    return bi.main()


def _through_the_builds(
    bi, monkeypatch, tmp_path, extra_argv, toolchain_refusal=None
):
    """Drive `main()` past the builds, to the committed point or a refusal.

    With no ``toolchain_refusal``, it stops at `fastest_cpus`, which runs
    after the fragment is cleared and before the first pass. With one, the
    toolchain check refuses and `main` returns 2 before the clear.
    """
    _fake_groups(bi, monkeypatch)
    monkeypatch.setattr(bi, "REPO", str(tmp_path))
    monkeypatch.setattr(bi, "PUBLISHED", str(tmp_path / "published"))
    monkeypatch.setattr(bi, "machine_not_ready", lambda: [])
    monkeypatch.setattr(bi.bench_media, "problems", lambda: [])
    monkeypatch.setattr(bi, "_provenance", lambda commit, base: "prov")
    monkeypatch.setattr(
        bi, "_run", lambda *a, **k: SimpleNamespace(stdout="abc1234\n")
    )
    monkeypatch.setattr(bi, "setup_worktree", lambda *a, **k: str(tmp_path))
    monkeypatch.setattr(
        bi, "python_identity", lambda path: {"python": "3.13.13"}
    )
    monkeypatch.setattr(
        bi, "check_interpreters", lambda ids, ver, change: (False, None)
    )
    monkeypatch.setattr(
        bi, "build_info", lambda wt, build_dir=None: ("cc 1.0", "-O2")
    )
    monkeypatch.setattr(
        bi,
        "fragment_toolchain",
        lambda info, ids: (
            (None, toolchain_refusal)
            if toolchain_refusal
            else ({"compiler": "gcc 16", "python": "3.13.13"}, None)
        ),
    )
    monkeypatch.setattr(bi, "_remove_worktrees", lambda wts: None)

    def stop():
        raise _StopError

    monkeypatch.setattr(bi, "fastest_cpus", stop)
    monkeypatch.setattr(
        sys, "argv", ["bench-interleaved", "9.9.9", *extra_argv]
    )
    return bi.main()


def _seed_fragment(tmp_path, group):
    """A group's earlier fragment: the four files a run writes, as FILES."""
    dst = tmp_path / "build" / "bench-runs" / "v9.9.9" / group
    dst.mkdir(parents=True)
    for name in FILES:
        (dst / name).write_text("{}", encoding="utf-8")
    return dst


def test_a_refused_launch_leaves_the_earlier_fragment(
    bi, tmp_path, monkeypatch
):
    """A launch refused before the run keeps the earlier group fragment.

    Failing case: a relaunch on a box at a 1-minute load of 1.2 (or any
    refusal) exits 2 in seconds; if the clear ran first, the good hour-long
    fragment is gone for nothing. Here the refusal is BENCH_ARGS being set.
    Sabotage: move the clear above the BENCH_ARGS refusal and the files are
    gone, so this goes red.
    """
    dst = _seed_fragment(tmp_path, "box-c")
    monkeypatch.setenv("BENCH_ARGS", "-k something")
    assert _launch(bi, monkeypatch, tmp_path, ["--group", "box-c"]) == 2
    assert len(list(dst.glob("*.json"))) == 4


def test_a_toolchain_refusal_leaves_the_earlier_fragment(
    bi, tmp_path, monkeypatch
):
    """A refusal after both builds, at the last check, keeps the fragment.

    Failing case: the two builds named different compilers, so the run is
    refused with the fragment still on disk. The clear sits after every
    refusal, so the old four files must survive. Sabotage: move the clear
    above the toolchain check and the files are gone, so this goes red.
    """
    dst = _seed_fragment(tmp_path, "box-c")
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    rc = _through_the_builds(
        bi,
        monkeypatch,
        tmp_path,
        ["--group", "box-c"],
        toolchain_refusal="the two builds used different compilers",
    )
    assert rc == 2
    assert len(list(dst.glob("*.json"))) == 4


def test_a_toolchain_refusal_leaves_the_earlier_raw_copy(
    bi, tmp_path, monkeypatch
):
    """A refusal after both builds keeps the group's earlier raw copy.

    Failing case: the two builds named different compilers, so the run is
    refused before any pass. The raw clear sits after every refusal, so the
    earlier pass1.json must survive. Sabotage: move the raw clear to just
    after the launch refusals, ahead of the builds, and the file is gone, so
    this goes red.
    """
    raw = tmp_path / "build" / "bench-runs" / "v9.9.9" / "box-c" / "raw"
    (raw / "portable").mkdir(parents=True)
    (raw / "portable" / "pass1.json").write_text("old", encoding="utf-8")
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    rc = _through_the_builds(
        bi,
        monkeypatch,
        tmp_path,
        ["--group", "box-c"],
        toolchain_refusal="the two builds used different compilers",
    )
    assert rc == 2
    assert (raw / "portable" / "pass1.json").read_text(
        encoding="utf-8"
    ) == "old"


def test_a_committed_run_clears_the_earlier_fragment(
    bi, tmp_path, monkeypatch
):
    """A run that commits to measuring clears the earlier group fragment.

    Failing case: with the call deleted from `main`, a run that then fails
    leaves the old four files for the assembler to read as this run's.
    Sabotage: remove the `clear_fragment` call in `main` and the files
    survive the stub's stop, so this goes red.
    """
    dst = _seed_fragment(tmp_path, "box-c")
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    with pytest.raises(_StopError):
        _through_the_builds(bi, monkeypatch, tmp_path, ["--group", "box-c"])
    assert list(dst.glob("*.json")) == []


def test_an_empty_group_is_refused_before_any_build(
    bi, tmp_path, monkeypatch, capsys
):
    """An empty group is refused before any build.

    Pinned: the refusal exits 2 and names the empty selection, and no worktree
    is made. Sabotage: drop the empty-selection check and the run reaches
    `setup_worktree`, which is stubbed to raise `_StopError`, so this test
    goes red. Only the build is pinned; the load gate and the git read are
    stubbed to pass and are not part of this claim.
    """
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    assert (
        _launch(bi, monkeypatch, tmp_path, ["--group", "box-c"], c=(), py=())
        == 2
    )
    assert "selects no rows" in capsys.readouterr().out


def test_an_unknown_group_is_named_by_bench_interleaved(
    bi, tmp_path, monkeypatch, capsys
):
    """An unknown group is refused with this command's own prefix.

    Failing case: the refusal comes from bench_select and reads
    "bench-select:", so a launch of bench-interleaved names the wrong tool.
    Sabotage: drop the
    up-front membership check and selection prints its own message, so this
    goes red.
    """
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    _fake_groups(bi, monkeypatch)
    monkeypatch.setattr(bi, "REPO", str(tmp_path))
    monkeypatch.setattr(bi, "PUBLISHED", str(tmp_path / "published"))
    monkeypatch.setattr(
        sys, "argv", ["bench-interleaved", "9.9.9", "--group", "nope"]
    )
    assert bi.main() == 2
    out = capsys.readouterr().out
    assert "bench-interleaved: no group 'nope'" in out
    assert "bench-select" not in out

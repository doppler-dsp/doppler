"""The group fragment writer names its group and interpreter, and never a host.

`bench_interleaved.write_fragment` is the one path a group's four files take
to disk (`make bench-interleaved GROUP= MACHINE=`). Each test reads back the
files that path wrote, so a regression in the writer shows in what a box
actually produces, not in a fixture the writer never saw. Every failing case
below was sabotaged red before it was accepted (see the commit message).
"""

import importlib.util
import json
import sys

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root() / "scripts"
FILES = ("portable.json", "portable-c.json", "native.json", "native-c.json")
HOST = "swiftgo-host-7731"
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

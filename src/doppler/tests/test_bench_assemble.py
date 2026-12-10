"""The assembler refuses a set that could not be one release (#3668).

Each refusal has a failing case here, built from synthetic fragments, so a
check that never fires goes red. The clean case assembles, and the lint
check reads a method-2 set against its own groups record.
"""

import doctest
import importlib.util
import json
import sys

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root() / "scripts"
GROUPS = {
    "group": {
        "box-a": {"c": ["wfm_reader"], "py": []},
        "box-b": {"c": ["interleaver"], "py": []},
    }
}
TOOL = {"compiler": "gcc 16.2.1", "glibc": "2.44", "kernel": "7.3.8"}


@pytest.fixture(scope="module")
def ba():
    spec = importlib.util.spec_from_file_location(
        "bench_assemble_test", SCRIPTS / "bench_assemble.py"
    )
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    yield mod
    sys.modules.pop("bench_assemble_test", None)


OWNED = {"box-a": ("c:wfm_reader::x",), "box-b": ("c:interleaver::bit",)}


def _frag(group, commit="8a72c5f92", toolchain=TOOL, rows=None):
    """One group's four files; the C file holds `rows` (default: owned)."""
    rows = OWNED.get(group, ()) if rows is None else rows
    meta = {
        "group": group,
        "machine": group,
        "commit": commit,
        "toolchain": dict(toolchain),
    }
    out = {}
    for name in (
        "portable.json",
        "portable-c.json",
        "native.json",
        "native-c.json",
    ):
        bench = []
        if name.endswith("-c.json"):
            bench = [{"name": r.split(":", 1)[1]} for r in rows]
        out[name] = {"benchmarks": bench, "doppler_meta": meta}
    return out


def test_doctests_run(ba):
    res = doctest.testmod(ba, verbose=False)
    assert res.attempted > 0 and res.failed == 0


def test_clean_set_assembles_in_group_order(ba):
    frags = {
        "box-b": _frag("box-b"),
        "box-a": _frag("box-a"),
    }
    assert ba.check(frags, GROUPS, {}) == []
    docs = ba.assemble(frags, GROUPS)
    rows = [r["name"] for r in docs["portable-c.json"]["benchmarks"]]
    assert rows == ["wfm_reader::x", "interleaver::bit"]
    meta = docs["portable-c.json"]["doppler_meta"]
    assert meta["method"] == 2
    assert set(meta["groups"]) == {"box-a", "box-b"}
    assert "group" not in meta and "toolchain" not in meta


def test_mixed_commit_is_refused(ba):
    frags = {
        "box-a": _frag("box-a"),
        "box-b": _frag("box-b", commit="4af845907"),
    }
    problems = ba.check(frags, GROUPS, {})
    assert any("one release set measures one commit" in p for p in problems)


def test_missing_group_is_refused(ba):
    problems = ba.check({"box-a": _frag("box-a")}, GROUPS, {})
    assert problems == [
        "group box-b has no fragment in build/bench-runs/<ver>/; "
        "groups.toml lists box-a, box-b"
    ]


def test_doubled_group_is_refused(ba):
    frags = {
        "box-a": _frag("box-a"),
        "box-a-2": _frag("box-a"),
        "box-b": _frag("box-b"),
    }
    problems = ba.check(frags, GROUPS, {})
    assert any(
        p == "group box-a is in two fragments (box-a, box-a-2): one "
        "measurement per group"
        for p in problems
    )


def test_undeclared_toolchain_difference_is_refused(ba):
    other = dict(TOOL, compiler="gcc 15.2.0")
    frags = {"box-a": _frag("box-a"), "box-b": _frag("box-b", toolchain=other)}
    problems = ba.check(frags, GROUPS, {})
    assert (
        "box-a compiler gcc 16.2.1 differs from box-b compiler gcc 15.2.0; "
        "declare compiler in benchmarks/machines.toml with a reason, or "
        "re-measure"
    ) in problems


def test_declared_toolchain_difference_passes(ba):
    other = dict(TOOL, kernel="7.3.7")
    frags = {"box-a": _frag("box-a"), "box-b": _frag("box-b", toolchain=other)}
    assert ba.check(frags, GROUPS, {"kernel": "M2 agrees"}) == []


def test_declared_without_reason_is_refused(ba, tmp_path):
    p = tmp_path / "machines.toml"
    p.write_text('[toolchain.kernel]\nreason = ""\n', encoding="utf-8")
    declared, problems = ba.load_declared(p)
    assert declared == {}
    assert any("declares no reason" in x for x in problems)


def test_foreign_row_is_refused(ba):
    # box-a owns wfm_reader; a fragment that carries interleaver rows is
    # measuring another group's work.
    frags = {
        "box-a": _frag("box-a", rows=("c:interleaver::bit",)),
        "box-b": _frag("box-b"),
    }
    problems = ba.check(frags, GROUPS, {})
    assert any("does not own" in p for p in problems)


def test_published_check_names_a_row_no_group_owns(ba, tmp_path):
    # A method-2 set whose one row belongs to no group in its record.
    import subprocess

    subprocess.run(["git", "init", "-q", str(tmp_path)], check=True)
    (tmp_path / "benchmarks").mkdir()
    (tmp_path / "benchmarks" / "groups.toml").write_text(
        '[group.box-a]\nc = ["wfm_reader"]\npy = []\nrows = 1\n',
        encoding="utf-8",
    )
    subprocess.run(["git", "-C", str(tmp_path), "add", "-A"], check=True)
    subprocess.run(
        [
            "git",
            "-C",
            str(tmp_path),
            "-c",
            "user.name=t",
            "-c",
            "user.email=t@t",
            "commit",
            "-q",
            "-m",
            "g",
        ],
        check=True,
    )
    sha = subprocess.run(
        ["git", "-C", str(tmp_path), "rev-parse", "HEAD"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()
    pub = tmp_path / "benchmarks" / "published" / "v0.90.0"
    pub.mkdir(parents=True)
    meta = {
        "method": 2,
        "commit": sha,
        "groups": {
            "box-a": {"machine": "box-a", "commit": sha, "toolchain": TOOL}
        },
    }
    (pub / "portable.json").write_text(
        json.dumps(
            {"benchmarks": [{"name": "nothing::here"}], "doppler_meta": meta}
        )
    )
    (pub / "portable-c.json").write_text(json.dumps({"benchmarks": []}))
    problems = ba.check_published(tmp_path)
    assert any("owned by no group" in p for p in problems)


def test_unknown_group_is_refused(ba):
    # A fragment for a group groups.toml does not list: nothing says which
    # rows it may hold, so it cannot be assembled.
    frags = {
        "box-a": _frag("box-a"),
        "box-b": _frag("box-b"),
        "box-z": _frag("box-z"),
    }
    problems = ba.check(frags, GROUPS, {})
    assert any(
        p
        == "fragment box-z claims group box-z, which groups.toml does not list"
        for p in problems
    )

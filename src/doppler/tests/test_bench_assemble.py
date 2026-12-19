"""The assembler refuses a set that could not be one release (#3668).

Every row in these fixtures is a REAL unit name from the committed
`benchmarks/groups.toml`: a C component for a C row, a bench file for a
Python row, so the canonical `bench_report.row_id` and `bench_select.owns`
are exercised as a group run exercises them. Each refusal has a failing
case, and each was sabotaged red before it was accepted.
"""

import doctest
import importlib.util
import json
import socket
import subprocess
import sys
from pathlib import Path

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root() / "scripts"
FILES = ("portable.json", "portable-c.json", "native.json", "native-c.json")
TOOL = {
    "compiler": "gcc 16.2.1",
    "glibc": "2.44",
    "kernel": "7.3.8",
    "python": "3.13.13",
}
MI = {"cpu": {"brand_raw": "AMD Ryzen AI 9 465"}, "release": "7.3.8"}
VER = "v0.90.0"
GROUPS = ("box-a", "box-b", "box-c")


@pytest.fixture(scope="module")
def ba():
    spec = importlib.util.spec_from_file_location(
        "bench_assemble_test", SCRIPTS / "bench_assemble.py"
    )
    mod = importlib.util.module_from_spec(spec)
    sys.modules["bench_assemble_test"] = mod
    spec.loader.exec_module(mod)
    yield mod
    sys.modules.pop("bench_assemble_test", None)


@pytest.fixture(scope="module")
def real_groups(ba):
    """The committed groups.toml, parsed by the same loader the gate uses."""
    return ba.bg.load()


def c_row(real_groups, g, row="row_x"):
    """A C row name as jm_bench writes it: `component::row`, the first C
    component of group `g` in the committed groups.toml."""
    return {"name": f"{real_groups['group'][g]['c'][0]}::{row}"}


def py_row(real_groups, g, test="test_x"):
    """A Python row name as pytest writes it: `bench_<stem>::test`, the bench
    file of group `g` in the committed groups.toml."""
    stem = Path(real_groups["group"][g]["py"][0]).stem
    return {"name": f"{stem}::{test}"}


def write_fragment(
    runs,
    real_groups,
    g,
    *,
    d=None,
    commit="8a72c5f92",
    toolchain=TOOL,
    c_rows=None,
    py_rows=None,
    mi=MI,
):
    """One group's four files under runs/VER/<d or g>/, with its real rows."""
    base = runs / VER / (d or g)
    base.mkdir(parents=True, exist_ok=True)
    meta = {"group": g, "machine": g, "commit": commit, "toolchain": toolchain}
    if c_rows is None:
        c_rows = [c_row(real_groups, g)]
    if py_rows is None:
        py_rows = [py_row(real_groups, g)]
    for name in FILES:
        rows = c_rows if name.endswith("-c.json") else py_rows
        doc = {
            "machine_info": mi,
            "benchmarks": [dict(r) for r in rows],
            "doppler_meta": dict(meta),
        }
        (base / name).write_text(json.dumps(doc), encoding="utf-8")
    return base


def _clean(tmp_path, real_groups):
    runs = tmp_path / "runs"
    for g in GROUPS:
        write_fragment(runs, real_groups, g)
    return runs


def _read(ba, runs):
    frags, problems = ba.read_fragments(runs, VER)
    assert problems == []
    return frags


def test_doctests_run(ba):
    res = doctest.testmod(ba, verbose=False)
    assert res.attempted > 0 and res.failed == 0


def test_clean_set_assembles_in_group_order(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    frags = _read(ba, runs)
    assert ba.check(frags, real_groups, {}, {}, "box-7") == []
    docs = ba.assemble(frags, real_groups)
    assert set(docs) == set(FILES)
    names = [r["name"] for r in docs["portable-c.json"]["benchmarks"]]
    assert names == [c_row(real_groups, g)["name"] for g in GROUPS]
    meta = docs["portable.json"]["doppler_meta"]
    assert meta["method"] == 2
    assert set(meta["groups"]) == set(GROUPS)
    assert meta["groups"]["box-b"]["machine_info"] == MI
    assert "group" not in meta and "toolchain" not in meta


def test_assembled_set_keeps_its_commit_at_the_top_level(
    ba, real_groups, tmp_path
):
    """Failing case (#3693): an assembled set has no top-level commit, so
    `check_published` and the commit gate read nothing. The set keeps the
    commit its groups agree on at the top level. Sabotage: drop the
    `meta["commit"]` assignment in `assemble` and this goes red."""
    runs = _clean(tmp_path, real_groups)
    frags = _read(ba, runs)
    commit = ba._meta(next(iter(frags.values())))["commit"]
    docs = ba.assemble(frags, real_groups)
    for name in FILES:
        assert docs[name]["doppler_meta"]["commit"] == commit


def test_published_group_at_another_commit_is_refused(
    ba, real_groups, tmp_path
):
    """Failing case: a published set whose group says it measured another
    commit than the set's top-level commit is refused. Sabotage: delete the
    group-commit loop in `check_published` and this goes red."""
    root, pub = _published_repo(tmp_path, real_groups)
    doc = json.loads((pub / "portable.json").read_text(encoding="utf-8"))
    doc["doppler_meta"]["groups"]["box-b"]["commit"] = "deadbeef"
    (pub / "portable.json").write_text(json.dumps(doc))
    problems = ba.check_published(root)
    assert any("group box-b measured deadbeef" in p for p in problems)


def test_renamed_rows_are_owned_by_their_group(ba, real_groups):
    """A row under an old name is owned by the group that owns its new one.

    `canon` renames a row after its family, so a row published as
    ``c:corr::...`` (family renamed to ``c:correlator``) and one published as
    ``c:correlator::op5M_U50k_t8_nc254`` (row renamed to a ``threads=8``
    spelling) both reach box-c, which holds correlator, and not box-b.
    """
    renames = ba.br.read_renames(str(repo_root()))
    assert renames["c:correlator::op5M_U50k_t8_nc254"] == (
        "c:correlator::op5M_U50k_nc254[threads=8]"
    )
    family = {"name": "corr::op5M_nc1"}
    old_row = {"name": "correlator::op5M_U50k_t8_nc254"}
    new_row = {"name": "correlator::op5M_U50k_nc254[threads=8]"}
    for row in (family, old_row, new_row):
        assert ba._owned("c", row, "box-c", real_groups, renames), row
        assert not ba._owned("c", row, "box-b", real_groups, renames), row


def test_real_python_row_is_owned_by_its_group(ba, real_groups, tmp_path):
    # Before the fix the assembler built `py:bench_<stem>::...`, which no
    # bench file owns, and refused every real Python row. This pins the
    # canonical spelling: the clean set (which holds one Python row per
    # group) passes only if that spelling is right.
    runs = _clean(tmp_path, real_groups)
    frags = _read(ba, runs)
    assert ba.check(frags, real_groups, {}, {}, "box-7") == []
    assert ba._owned(
        "python", py_row(real_groups, "box-b"), "box-b", real_groups, {}
    )


def test_foreign_python_row_is_refused(ba, real_groups, tmp_path):
    runs = tmp_path / "runs"
    write_fragment(
        runs,
        real_groups,
        "box-a",
        py_rows=[py_row(real_groups, "box-b")],
    )
    write_fragment(runs, real_groups, "box-b")
    write_fragment(runs, real_groups, "box-c")
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert any(
        "portable.json holds row" in p and "does not own" in p
        for p in problems
    )


def test_foreign_c_row_is_refused(ba, real_groups, tmp_path):
    runs = tmp_path / "runs"
    write_fragment(
        runs,
        real_groups,
        "box-a",
        c_rows=[c_row(real_groups, "box-b")],
    )
    write_fragment(runs, real_groups, "box-b")
    write_fragment(runs, real_groups, "box-c")
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert any("portable-c.json holds row" in p for p in problems)


def test_mixed_commit_is_refused(ba, real_groups, tmp_path):
    runs = tmp_path / "runs"
    write_fragment(runs, real_groups, "box-a")
    write_fragment(runs, real_groups, "box-b", commit="4af845907")
    write_fragment(runs, real_groups, "box-c")
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert any("one release set measures one commit" in p for p in problems)


def test_missing_group_is_refused(ba, real_groups, tmp_path):
    runs = tmp_path / "runs"
    write_fragment(runs, real_groups, "box-a")
    write_fragment(runs, real_groups, "box-b")
    assert ba.check(_read(ba, runs), real_groups, {}, {}, "box-7") == [
        "group box-c has no fragment in build/bench-runs/v<ver>/; "
        "groups.toml lists box-a, box-b, box-c"
    ]


def test_doubled_group_is_refused(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    write_fragment(runs, real_groups, "box-a", d="box-a-2")
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert (
        "group box-a is in two fragments (box-a, box-a-2): one measurement "
        "per group" in problems
    )


def test_unknown_group_is_refused(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    write_fragment(runs, real_groups, "box-z", c_rows=[], py_rows=[])
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert (
        "fragment box-z claims group box-z, which groups.toml does not list"
        in problems
    )


def test_files_that_disagree_are_refused(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    native = runs / VER / "box-a" / "native.json"
    doc = json.loads(native.read_text(encoding="utf-8"))
    doc["doppler_meta"]["commit"] = "4af845907"
    native.write_text(json.dumps(doc))
    frags, problems = ba.read_fragments(runs, VER)
    assert any(
        "native.json disagrees with portable.json on commit" in p
        for p in problems
    )
    assert "box-a" not in frags


def test_missing_file_is_a_named_refusal(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    (runs / VER / "box-b" / "native-c.json").unlink()
    frags, problems = ba.read_fragments(runs, VER)
    assert "box-b/native-c.json is missing" in " ".join(problems)
    assert "box-b" not in frags


def test_non_fragment_directory_is_a_named_refusal(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    stray = runs / VER / "scratch"
    stray.mkdir()
    for name in FILES:
        (stray / name).write_text(json.dumps({"benchmarks": []}))
    frags, problems = ba.read_fragments(runs, VER)
    assert any(
        "scratch/portable.json has no doppler_meta: not a fragment" in p
        for p in problems
    )
    assert "scratch" not in frags


def test_undeclared_toolchain_difference_is_refused(ba, real_groups, tmp_path):
    runs = tmp_path / "runs"
    write_fragment(runs, real_groups, "box-a")
    write_fragment(
        runs,
        real_groups,
        "box-b",
        toolchain=dict(TOOL, compiler="gcc 15.2.0"),
    )
    write_fragment(runs, real_groups, "box-c")
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert any(
        "toolchain compiler differs between groups" in p
        and "declare compiler in benchmarks/machines.toml" in p
        for p in problems
    )


def test_declared_values_pass_and_an_outside_value_is_refused(
    ba, real_groups, tmp_path
):
    declared = {
        "kernel": {"values": ["7.3.7", "7.3.8"], "reason": "M2 agrees"}
    }
    runs = tmp_path / "runs"
    write_fragment(
        runs, real_groups, "box-a", toolchain=dict(TOOL, kernel="7.3.8")
    )
    write_fragment(
        runs, real_groups, "box-b", toolchain=dict(TOOL, kernel="7.3.7")
    )
    write_fragment(
        runs, real_groups, "box-c", toolchain=dict(TOOL, kernel="7.3.8")
    )
    assert ba.check(_read(ba, runs), real_groups, declared, {}, "box-7") == []

    write_fragment(
        runs, real_groups, "box-c", toolchain=dict(TOOL, kernel="7.3.9")
    )
    problems = ba.check(_read(ba, runs), real_groups, declared, {}, "box-7")
    assert any(
        "box-c kernel 7.3.9 is outside the values" in p for p in problems
    )


def test_declaration_without_values_or_reason_is_refused(ba, tmp_path):
    p = tmp_path / "machines.toml"
    p.write_text('[toolchain.kernel]\nreason = "x"\n', encoding="utf-8")
    declared, problems = ba.load_declared(p)
    assert declared == {}
    assert any("lists no values" in x for x in problems)
    p.write_text('[toolchain.kernel]\nvalues = ["7.3.8"]\nreason = ""\n')
    declared, problems = ba.load_declared(p)
    assert declared == {}
    assert any("declares no reason" in x for x in problems)


def test_existing_published_set_is_refused(ba, tmp_path):
    out = tmp_path / "published"
    (out / VER).mkdir(parents=True)
    (out / VER / "portable.json").write_text("{}")
    assert ba.refuse_existing(out, VER) != []
    assert ba.refuse_existing(tmp_path / "empty", VER) == []


def test_hostname_in_a_fragment_is_refused(ba, real_groups, tmp_path):
    runs = _clean(tmp_path, real_groups)
    frags = _read(ba, runs)
    frags["box-a"]["portable.json"]["uname"] = "Linux box-7 6.18.58 x86_64"
    problems = ba.check(frags, real_groups, {}, {}, "box-7")
    assert any(
        "portable.json" in p and "names a machine this checkout knows" in p
        for p in problems
    )


def _published_repo(tmp_path, real_groups, rows=2):
    """A git repo whose groups.toml holds each group's REAL units and the
    per-build row count the set holds: `rows` in each suite, so `2 * rows`
    per build, and a method-2 set committed beside it."""
    root = tmp_path / "repo"
    (root / "benchmarks").mkdir(parents=True)
    lines = []
    for g in GROUPS:
        spec = real_groups["group"][g]
        lines += [
            f"[group.{g}]",
            f"c = {json.dumps(spec['c'])}",
            f"py = {json.dumps(spec['py'])}",
            f"rows = {2 * rows}",
            "",
        ]
    (root / "benchmarks" / "groups.toml").write_text("\n".join(lines))
    git = ["git", "-C", str(root)]
    subprocess.run(["git", "init", "-q", str(root)], check=True)
    subprocess.run([*git, "add", "-A"], check=True)
    subprocess.run(
        [
            *git,
            "-c",
            "user.name=t",
            "-c",
            "user.email=t@t",
            "commit",
            "-q",
            "-m",
            "groups",
        ],
        check=True,
    )
    sha = subprocess.run(
        [*git, "rev-parse", "HEAD"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()
    meta = {
        "method": 2,
        "commit": sha,
        "groups": {
            g: {
                "machine": g,
                "commit": sha,
                "toolchain": TOOL,
                "machine_info": MI,
            }
            for g in GROUPS
        },
    }
    pub = root / "benchmarks" / "published" / VER
    pub.mkdir(parents=True)
    for build in ("portable", "native"):
        for suffix, is_c in (("", False), ("-c", True)):
            rows_out = []
            for g in GROUPS:
                for i in range(rows):
                    rows_out.append(
                        c_row(real_groups, g, f"r{i}")
                        if is_c
                        else py_row(real_groups, g, f"t{i}")
                    )
            doc = {
                "machine_info": MI,
                "benchmarks": rows_out,
                "doppler_meta": meta,
            }
            (pub / f"{build}{suffix}.json").write_text(json.dumps(doc))
    return root, pub


def test_published_method2_set_that_holds_its_groups_is_clean(
    ba, real_groups, tmp_path
):
    root, _ = _published_repo(tmp_path, real_groups)
    assert ba.check_published(root) == []


def test_a_restamped_grouped_set_still_passes_the_published_check(
    ba, real_groups, tmp_path
):
    """#3693: a grouped set restamped onto main must still pass the
    assembler's own published-set check, which reads each group's commit.

    The set's commit lands on main as a squash: a new commit with the SAME
    tree and no parent, so the measured sha is off main. Restamping moves
    the top-level stamp and each group's together; restamping only the top
    level would leave check_published refusing the set. Red before the fix:
    the restamp refused a grouped set outright.
    """
    root, _ = _published_repo(tmp_path, real_groups)
    git = ["git", "-C", str(root), "-c", "user.name=t", "-c", "user.email=t@t"]

    def run(*args: str) -> str:
        return subprocess.run(
            [*git, *args], capture_output=True, text=True, check=True
        ).stdout.strip()

    side = run("rev-parse", "HEAD")
    tree = run("rev-parse", f"{side}^{{tree}}")
    landed = run("commit-tree", tree, "-m", "squash")
    run("update-ref", "refs/heads/main", landed)

    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPTS / "bench_restamp.py"),
            VER.removeprefix("v"),
            "--root",
            str(root),
            "--base",
            "main",
        ],
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stdout + r.stderr
    meta = json.loads(
        (root / "benchmarks" / "published" / VER / "portable.json").read_text(
            encoding="utf-8"
        )
    )["doppler_meta"]
    assert meta["commit"] == landed
    stamps = {g: m["commit"] for g, m in meta["groups"].items()}
    assert stamps == dict.fromkeys(meta["groups"], landed)
    assert ba.check_published(root) == []


def test_published_native_row_outside_its_groups_is_refused(
    ba, real_groups, tmp_path
):
    root, pub = _published_repo(tmp_path, real_groups)
    doc = json.loads((pub / "native-c.json").read_text(encoding="utf-8"))
    doc["benchmarks"][0] = {"name": "no_such_component::row"}
    (pub / "native-c.json").write_text(json.dumps(doc))
    problems = ba.check_published(root)
    assert any(
        "native-c.json: row no_such_component::row is owned by no group" in p
        for p in problems
    )


def test_published_native_count_is_checked(ba, real_groups, tmp_path):
    root, pub = _published_repo(tmp_path, real_groups)
    doc = json.loads((pub / "native-c.json").read_text(encoding="utf-8"))
    doc["benchmarks"] = doc["benchmarks"][:-1]
    (pub / "native-c.json").write_text(json.dumps(doc))
    problems = ba.check_published(root)
    assert any(
        "native group box-c holds 3 rows; groups.toml at" in p
        for p in problems
    )


def test_published_hostname_key_is_refused(ba, real_groups, tmp_path):
    # The lint runs the key test at any depth; a `node` key is a hostname.
    root, pub = _published_repo(tmp_path, real_groups)
    doc = json.loads((pub / "portable.json").read_text(encoding="utf-8"))
    doc["doppler_meta"]["nested"] = {"node": "lab-host"}
    (pub / "portable.json").write_text(json.dumps(doc))
    problems = ba.check_published(root)
    assert any('key "node" records a hostname' in p for p in problems)


def test_published_value_is_not_the_lints_call(
    ba, real_groups, tmp_path, monkeypatch
):
    # A string equal to a made-up hostname: the lint runs the key test only,
    # so it does not depend on the machine that runs it. The value test is
    # the assembler's `check()` at assemble time, and refuses the same set.
    monkeypatch.setattr(socket, "gethostname", lambda: "box-7")
    root, pub = _published_repo(tmp_path, real_groups)
    doc = json.loads((pub / "portable.json").read_text(encoding="utf-8"))
    doc["doppler_meta"]["note"] = "box-7"
    (pub / "portable.json").write_text(json.dumps(doc))
    assert ba.check_published(root) == []

    frags = {
        "box-a": {
            f: {
                "doppler_meta": {
                    "group": "box-a",
                    "machine": "box-a",
                    "commit": "c",
                    "toolchain": TOOL,
                },
                "benchmarks": [],
                "machine_info": MI,
            }
            for f in FILES
        }
    }
    frags["box-a"]["portable.json"]["doppler_meta"]["note"] = "box-7"
    problems = ba.check(frags, real_groups, {}, {}, "box-7")
    assert any("names a machine this checkout knows" in p for p in problems)


def test_meta_without_toolchain_is_a_named_refusal(ba, real_groups, tmp_path):
    # Present meta, but missing a key a fragment must carry: the directory is
    # not a fragment, and the refusal names the key.
    runs = _clean(tmp_path, real_groups)
    stray = runs / VER / "half"
    stray.mkdir()
    for name in FILES:
        meta = {"group": "box-a", "machine": "box-a", "commit": "8a72c5f92"}
        (stray / name).write_text(
            json.dumps(
                {"machine_info": MI, "benchmarks": [], "doppler_meta": meta}
            )
        )
    frags, problems = ba.read_fragments(runs, VER)
    assert any(
        "half/portable.json doppler_meta has no toolchain: not a fragment" in p
        for p in problems
    )
    assert "half" not in frags


def test_an_interpreter_mix_is_refused_even_when_declared(
    ba, real_groups, tmp_path
):
    """The interpreter is one per set: a declaration cannot waive a mix.

    The same mix with one interpreter passes, so the refusal is the mix and
    not the key's presence. The declared values are the two interpreters
    themselves, so only NEVER_DECLARED stands between them and a pass.
    """
    declared = {
        "python": {"values": ["3.13.13", "3.14.10"], "reason": "a mix"}
    }
    runs = tmp_path / "runs"
    write_fragment(
        runs, real_groups, "box-a", toolchain=dict(TOOL, python="3.13.13")
    )
    write_fragment(
        runs, real_groups, "box-b", toolchain=dict(TOOL, python="3.14.10")
    )
    write_fragment(
        runs, real_groups, "box-c", toolchain=dict(TOOL, python="3.13.13")
    )
    problems = ba.check(_read(ba, runs), real_groups, declared, {}, "box-7")
    assert any(
        "toolchain python differs between groups" in p
        and "cannot be declared away" in p
        for p in problems
    ), problems

    write_fragment(
        runs, real_groups, "box-b", toolchain=dict(TOOL, python="3.13.13")
    )
    assert ba.check(_read(ba, runs), real_groups, declared, {}, "box-7") == []


def test_a_fragment_without_its_interpreter_is_refused(
    ba, real_groups, tmp_path
):
    """One fragment that names no interpreter is refused by name.

    The other two name one, so the refusal is the missing key and not a
    mix. The producer, `bench_interleaved.write_fragment`, always writes
    the key; this is the case a fragment from anywhere else would earn.
    """
    runs = tmp_path / "runs"
    bare = {k: v for k, v in TOOL.items() if k != "python"}
    for g in GROUPS:
        write_fragment(
            runs, real_groups, g, toolchain=bare if g == "box-b" else TOOL
        )
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    assert (
        "box-b toolchain has no python: a fragment names the python it "
        "measured with" in problems
    ), problems


def test_no_fragment_naming_its_interpreter_is_refused(
    ba, real_groups, tmp_path
):
    """A set where no fragment names its interpreter is refused too.

    Every fragment lacks the key, so no two disagree and the mix refusal
    would stay silent: the missing-key refusal is what catches it.
    """
    runs = tmp_path / "runs"
    bare = {k: v for k, v in TOOL.items() if k != "python"}
    for g in GROUPS:
        write_fragment(runs, real_groups, g, toolchain=bare)
    problems = ba.check(_read(ba, runs), real_groups, {}, {}, "box-7")
    for g in GROUPS:
        assert f"{g} toolchain has no python" in " ".join(problems), problems

"""bench-interleaved re-runs only what moved (#3685).

Pass 1 runs the whole group; a later pass re-runs the units that own a row
more than `bench_levels.GAP` slower or faster than its previous published
number, or with none (#3708). Each test names the case it rejects; each
sabotage is noted in its docstring.
"""

from __future__ import annotations

import importlib.util
import json
import os
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._bench_fake import fake_interleaved as _fake_interleaved
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPTS = repo_root() / "scripts"


def _load(name: str):
    """Import `scripts/<name>.py` by path (scripts/ is not a package)."""
    sys.path.insert(0, str(SCRIPTS))
    spec = importlib.util.spec_from_file_location(
        f"{name}_rerun", SCRIPTS / f"{name}.py"
    )
    mod = importlib.util.module_from_spec(spec)
    sys.modules[f"{name}_rerun"] = mod
    spec.loader.exec_module(mod)
    return mod


inter = _load("bench_interleaved")


def _c(name: str, mean: float) -> dict:
    return {"name": name, "stats": {"mean": mean}}


# ── the trigger ──────────────────────────────────────────────────────────────


def test_a_row_past_the_threshold_slower_moves():
    """Failing case: one step past GAP, slower than the previous number, so
    the row moves. Sabotage: flip `>` to `<` in `moved`, and this goes red."""
    assert inter.moved(1.0 * (1 + inter.GAP + 0.01), 1.0)


def test_a_row_inside_the_threshold_does_not_move():
    """Failing case: one step inside GAP, so the row stays. Sabotage: drop
    the threshold (compare with 1.0), and this goes red."""
    assert not inter.moved(1.0 * (1 + inter.GAP - 0.01), 1.0)


def test_exactly_at_the_threshold_does_not_move():
    """The boundary: a row exactly GAP slower is not more than GAP, so it
    stays. Sabotage: `>` to `>=`, and this goes red."""
    assert not inter.moved(1.0 * (1 + inter.GAP), 1.0)


def test_a_row_far_faster_than_its_previous_number_moves():
    """Failing case (#3708): a row more than 5% faster than its previous
    number (0.94, and 0.5) is re-run, so one slow launch no longer settles
    its number alone. Sabotage: restore the slower-only comparison in `moved`
    and this goes red."""
    assert inter.moved(1.0 * (1 - inter.GAP - 0.01), 1.0)
    assert inter.moved(0.5, 1.0)


def test_a_row_inside_the_threshold_on_the_fast_side_does_not_move():
    """Failing case: 2% faster than its previous number is inside GAP on the
    fast side, so it does not move, and exactly at 5% faster does not
    either. Sabotage: the fast bound `<` to `<=` and this goes red."""
    assert not inter.moved(1.0 * (1 - inter.GAP + 0.01), 1.0)
    assert not inter.moved(1.0 * (1 - inter.GAP), 1.0)
    assert not inter.moved(0.98, 1.0)


def test_a_faster_row_unit_is_triggered_and_a_slower_row_still_is():
    """The trigger's unit set: a row far faster and a row far slower both name
    their unit; a row inside the band on either side names none.
    Sabotage: slower-only `moved` and the fast row's unit is missing."""
    prev = {"c:fir::x": 1.0, "c:rs::x": 1.0, "c:iir::x": 1.0}
    merged = {
        "c": {
            "benchmarks": [
                _c("fir::x", 0.5),
                _c("rs::x", 1.2),
                _c("iir::x", 0.97),
            ]
        }
    }
    got = inter.triggered_units(merged, prev, {}, {"fir", "rs", "iir"}, set())
    assert got == {"fir", "rs"}


def test_a_row_with_no_previous_number_moves():
    """Failing case: no previous number, so the row triggers. Sabotage:
    return False when previous is None, and this goes red."""
    assert inter.moved(1.0, None)


def test_a_renamed_row_finds_its_old_number():
    """Failing case: the run measures `old::t` (`c:old`, renamed to `c:new`),
    and its previous number is keyed `c:new::t`. The renamed row is 2x slower
    than that number, so it moves, and its owner `new` is re-run. Sabotage:
    drop `canon` from `rows_values`, the row keeps its old id, owns nothing,
    and the result is the empty set, so this goes red."""
    renames = {"c:old": "c:new"}
    snap = {"benchmarks": [_c("old::t", 2.0)]}
    got = inter.triggered_units(
        {"c": snap}, {"c:new::t": 1.0}, renames, {"new"}, set()
    )
    assert got == {"new"}


def test_the_previous_set_is_read_under_the_run_s_names(tmp_path):
    """Failing case: a previous set holds `c:old::t` on disk, the run names it
    `c:new::t`. The previous number must come back under `c:new::t`. Sabotage:
    stop passing `renames` to rows_values in previous_numbers, and the key is
    `c:old::t`, so this goes red."""
    root = tmp_path / "published"
    _write_set(root, "v0.1.0", {}, [_c("old::t", 1.0)])
    _, _, values = inter.previous_numbers(
        "portable", "v0.2.0", root=root, renames={"c:old": "c:new"}
    )
    assert values == {"c:new::t": 1.0}


def test_a_renamed_row_inside_the_threshold_is_not_re_run(tmp_path):
    """Failing case: the run measures `c:new::t` at its previous number, found
    through the rename. It is inside GAP, so nothing re-runs. Without the
    rename, the row has no previous number and every unit re-runs: so the
    assertion is the empty set. Sabotage: stop passing `renames` to
    rows_values in previous_numbers; the row then has no previous number, so
    `new` re-runs and the assertion goes red."""
    renames = {"c:old": "c:new"}
    root = tmp_path / "published"
    _write_set(root, "v0.1.0", {}, [_c("old::t", 1.0)])
    _, _, prev = inter.previous_numbers(
        "portable", "v0.2.0", root=root, renames=renames
    )
    snap = {"benchmarks": [_c("new::t", 1.0)]}
    got = inter.triggered_units({"c": snap}, prev, renames, {"new"}, set())
    assert got == set()


def test_a_renamed_row_that_got_slower_triggers_its_unit():
    """Failing case: the renamed row is well past GAP slower, so its owner
    (`new`) is re-run. Sabotage: owner lookup returns None, and this goes
    red."""
    renames = {"c:old": "c:new"}
    snap = {"benchmarks": [_c("old::t", 1.0 * (1 + inter.GAP + 0.1))]}
    got = inter.triggered_units(
        {"c": snap}, {"c:new::t": 1.0}, renames, {"new"}, set()
    )
    assert got == {"new"}


# ── the subset launch ────────────────────────────────────────────────────────


class _LaunchedError(Exception):
    """Raised by the fake launcher, which records the argv and stops."""


@pytest.mark.parametrize("which", ["c", "py", "mixed"])
def test_a_subset_launch_names_its_units_and_no_group(monkeypatch, which):
    """Failing case: a re-run of a C unit, a Python file, or both must launch
    `make bench` with BENCH_ARGS built by jm_args, GROUP= and ROW= empty.
    Sabotage: drop the `units` branch, so argv has no BENCH_ARGS, and this
    goes red."""
    c_unit = inter.bg.c_units()[0]
    py_unit = inter.bg.python_units()[0]
    units = {"c": {c_unit}, "py": {py_unit}, "mixed": {c_unit, py_unit}}[which]
    seen: list[list[str]] = []

    def fake_timed(argv, wt, cpus, on_start=None):
        seen.append(list(argv))
        raise _LaunchedError

    monkeypatch.setattr(inter, "_timed_make_bench", fake_timed)
    with pytest.raises(_LaunchedError):
        inter.bench_once(".", group="box-a", units=units)
    (argv,) = seen
    assert "GROUP=" in argv and "GROUP=box-a" not in argv
    bench_args = next(a for a in argv if a.startswith("BENCH_ARGS="))
    if which == "c":
        assert bench_args == f"BENCH_ARGS=--c-only {c_unit}"
    elif which == "py":
        assert bench_args == f"BENCH_ARGS={py_unit}"
    else:
        assert bench_args == f"BENCH_ARGS={c_unit} {py_unit}"


def test_a_subset_with_no_unit_the_tree_has_is_refused(monkeypatch):
    """Failing case: a re-run names no unit the tree has. Running it would
    run the whole suite. Sabotage: drop the empty check, and the launch
    goes through, so this goes red."""
    monkeypatch.setattr(
        inter, "_timed_make_bench", lambda *a, **k: pytest.fail("launched")
    )
    with pytest.raises(SystemExit, match="refusing to run the whole suite"):
        inter.bench_once(".", units={"no_such_unit"})


# ── the merge over ragged passes ─────────────────────────────────────────────


def test_a_later_partial_pass_does_not_replace_the_full_pass_meta():
    """Failing case: pass 1 is full, pass 2 holds one row. The top-level
    machine_info must come from pass 1, and the row only pass 2 measured
    must still be kept. Sabotage: take `snaps[-1]`, and the machine_info is
    the partial pass's, so this goes red."""
    full = {
        "machine_info": {"cpu": "full"},
        "benchmarks": [_c("a::t", 2.0), _c("b::t", 3.0)],
    }
    partial = {
        "machine_info": {"cpu": "partial"},
        "benchmarks": [_c("a::t", 1.5)],
    }
    merged = inter._merge_best([full, partial])
    assert merged["machine_info"] == {"cpu": "full"}
    means = {b["name"]: b["stats"]["mean"] for b in merged["benchmarks"]}
    assert means == {"a::t": 1.5, "b::t": 3.0}


# ── the cost average over a partial pass ─────────────────────────────────────


def test_costs_average_a_unit_over_the_passes_that_timed_it():
    """Failing case: `fir` is timed in passes 1 and 3 (2.0 and 4.0), not in
    pass 2 (a partial pass of another unit). Its mean is 3.0. Dividing by
    all three passes gives 2.0. Sabotage: divide by `len(passes)`, and this
    goes red."""
    bg = _load("balance_bench_groups")
    record = {
        "passes": [
            {"c_binaries_s": {"bench_fir_core": 2.0}, "py_files_s": {}},
            {"c_binaries_s": {"bench_rs_core": 9.0}, "py_files_s": {}},
            {"c_binaries_s": {"bench_fir_core": 4.0}, "py_files_s": {}},
        ]
    }
    got = bg.costs(record, {"fir", "rs"}, set())
    assert got["fir"] == pytest.approx(3.0)
    assert got["rs"] == pytest.approx(9.0)


# ── the cap and the stop ─────────────────────────────────────────────────────


def _run_main(monkeypatch, tmp_path, previous, calls):
    """Drive `main()` with two C components whose rows are all 1.0 s, and
    `previous` as the previous numbers. `calls` collects each bench_once."""
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir", "rs"])
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    monkeypatch.setattr(
        inter,
        "previous_numbers",
        lambda *a, **k: ("v0.1.0", {}, previous),
    )

    def fake_once(wt, cpus=None, tag=None, timing=None, group="", units=None):
        calls.append(units)
        rows = [_c("fir::x", 1.0), _c("rs::x", 1.0)]
        return {"benchmarks": []}, {"benchmarks": rows}

    monkeypatch.setattr(inter, "bench_once", fake_once)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    return inter.main()


def test_the_cap_bounds_the_passes(monkeypatch, tmp_path):
    """Failing case: a row that keeps moving runs every pass up to the cap
    (3), per build: 3 passes x 2 builds. Passes 2 and 3 re-run only `rs`.
    Sabotage: raise the loop bound past the cap, and the call count is no
    longer 6, so this goes red."""
    calls: list = []
    # fir is inside GAP of its previous number, so only rs moves: passes 2
    # and 3 re-run {rs} alone, which is what the cap test has to prove.
    previous = {"c:fir::x": 1.0, "c:rs::x": 0.5}
    _run_main(monkeypatch, tmp_path, previous, calls)
    assert len(calls) == 6
    assert calls[0] is None and calls[1] is None  # pass 1, both builds
    assert calls[2:] == [{"rs"}] * 4


def test_a_pass_with_nothing_to_re_run_ends_the_run(monkeypatch, tmp_path):
    """Failing case: every row is inside GAP of its previous number, so pass
    1 alone runs (2 calls, one per build). Sabotage: ignore the empty
    trigger and keep running, and the call count exceeds 2, so this goes
    red."""
    calls: list = []
    previous = {"c:fir::x": 1.0, "c:rs::x": 1.0}
    _run_main(monkeypatch, tmp_path, previous, calls)
    assert len(calls) == 2
    assert calls == [None, None]


# ── the previous number ──────────────────────────────────────────────────────


def _write_set(
    root: Path, version: str, meta: dict, rows: list, py_rows=()
) -> None:
    """Write one published set's portable build: C rows in `-c`, Python rows
    in the main file, as a real set holds them. A test that reads one side
    passes the other as empty, and says so."""
    d = root / version
    d.mkdir(parents=True)
    doc = {"doppler_meta": meta, "benchmarks": list(py_rows)}
    (d / "portable.json").write_text(json.dumps(doc))
    (d / "portable-c.json").write_text(json.dumps({"benchmarks": rows}))


def test_the_newest_earlier_set_is_the_previous_one(
    tmp_path,
):
    """Failing case: v0.1.0 and v0.2.0 are published; the scratch version
    v0.3.0 is the one being measured and not yet a set. The previous number
    is v0.2.0's, and a grouped set's meta is returned. Sabotage: stop
    reading the newest set (take the first), and the value is v0.1.0's, so
    this goes red."""
    root = tmp_path / "published"
    _write_set(root, "v0.1.0", {}, [_c("fir::x", 1.0)])
    _write_set(
        root,
        "v0.2.0",
        {"groups": {"box-a": {"machine": "box-a"}}},
        [_c("fir::x", 2.0)],
    )
    version, meta, values = inter.previous_numbers(
        "portable", "v0.3.0", root=root
    )
    assert version == "v0.2.0"
    assert "groups" in meta
    assert values == {"c:fir::x": 2.0}


def test_a_set_is_never_its_own_previous(tmp_path):
    """Failing case: the set being measured already exists under its own
    version (a re-measure). It must not be its own previous number. The skip
    is `_precedes`, which is strict. Sabotage: change its `<` to `<=`, and the
    set returns itself as its previous, so this goes red."""
    root = tmp_path / "published"
    _write_set(root, "v0.1.0", {}, [_c("fir::x", 1.0)])
    version, _, _ = inter.previous_numbers("portable", "v0.1.0", root=root)
    assert version is None


def test_write_fragment_carries_the_rerun_record(tmp_path):
    """Failing case: a fragment written with a re-run record must carry it
    as doppler_meta.rerun, the one key the assembler reads beyond the four
    fragment keys. Sabotage: drop the `rerun` assignment in write_fragment,
    and the key is missing, so this goes red."""
    rec = {"rule": {"cap": 3}, "passes": {"c:fir::x": 2}}
    files = {"portable.json": {"benchmarks": [], "doppler_meta": {}}}
    inter.write_fragment(
        str(tmp_path),
        files,
        "box-a",
        "abc1234",
        {"compiler": "cc", "python": "3.13.13"},
        rerun={"portable.json": rec},
    )
    doc = json.loads((tmp_path / "portable.json").read_text(encoding="utf-8"))
    assert doc["doppler_meta"]["rerun"] == rec
    assert doc["doppler_meta"]["group"] == "box-a"


def test_a_build_with_nothing_to_re_run_is_not_run_in_that_pass(
    monkeypatch, tmp_path
):
    """Failing case: portable has a row that moved, native has none. Pass 2
    re-runs portable's unit and does not run native at all; native's
    passes stop with pass 1. Sabotage: drop the `continue` for a build
    outside `todo`, and native runs the whole group in pass 2, so this
    goes red."""
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir", "rs"])
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    previous = {
        "portable": {"c:fir::x": 1.0, "c:rs::x": 0.5},  # rs moved
        "native": {"c:fir::x": 1.0, "c:rs::x": 1.0},  # nothing moved
    }
    monkeypatch.setattr(
        inter,
        "previous_numbers",
        lambda build, ver, **k: ("v0.1.0", {}, previous[build]),
    )
    calls: list = []

    def fake_once(wt, cpus=None, tag=None, timing=None, group="", units=None):
        calls.append((wt, units))
        rows = [_c("fir::x", 1.0), _c("rs::x", 1.0)]
        return {"benchmarks": []}, {"benchmarks": rows}

    monkeypatch.setattr(inter, "bench_once", fake_once)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    assert inter.main() == 0
    native = [u for wt, u in calls if wt.endswith("native")]
    assert native == [None]  # pass 1 only
    portable = [u for wt, u in calls if wt.endswith("portable")]
    assert portable[0] is None and portable[1] == {"rs"}


def test_the_assembled_set_keeps_each_groups_rerun_record_under_its_group():
    """Failing case: two groups, each file of each group with its own rerun
    record. The set's top-level meta must not carry any record, and each file
    carries only its own group's record for that file, under
    `groups.<g>.rerun`. Sabotage: give every file the first file's record
    (the map or the wrong file), and the native-c check goes red."""
    asm = _load("bench_assemble")
    files = (
        "portable.json",
        "portable-c.json",
        "native.json",
        "native-c.json",
    )

    def frag(group):
        meta = {
            "group": group,
            "machine": group,
            "commit": "abc1234",
            "toolchain": {"compiler": "cc", "python": "3.13.13"},
        }
        return {
            n: {
                # A record distinct per group and per file, so a file that
                # takes another file's record cannot pass.
                "doppler_meta": {**meta, "rerun": {"group": group, "file": n}},
                "machine_info": {"cpu": group},
                "benchmarks": [],
            }
            for n in files
        }

    frags = {"box-a": frag("box-a"), "box-b": frag("box-b")}
    groups = {
        "group": {"box-a": {"c": [], "py": []}, "box-b": {"c": [], "py": []}}
    }
    out = asm.assemble(frags, groups)
    for name in files:
        meta = out[name]["doppler_meta"]
        assert "rerun" not in meta
        for g in ("box-a", "box-b"):
            assert meta["groups"][g]["rerun"] == {"group": g, "file": name}


# ── the trigger on the minimum so far ────────────────────────────────────────


def _pass_of(tag: str) -> int:
    return int(tag.removeprefix("pass"))


def _per_pass_fake(monkeypatch, tmp_path, values, calls):
    """Drive `main()` where each row's mean is `values[row][pass]`, so the
    minimum and the trigger can be told apart pass by pass."""
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir", "rs"])
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    monkeypatch.setattr(
        inter,
        "previous_numbers",
        lambda *a, **k: ("v0.1.0", {}, {"c:fir::x": 1.0, "c:rs::x": 1.0}),
    )

    def fake_once(wt, cpus=None, tag=None, timing=None, group="", units=None):
        calls.append((_pass_of(tag), units))
        rows = [_c(f"{row}::x", values[row][_pass_of(tag)]) for row in values]
        return {"benchmarks": []}, {"benchmarks": rows}

    monkeypatch.setattr(inter, "bench_once", fake_once)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    return inter.main()


def test_a_row_that_recovers_in_pass_2_stops_the_run_before_the_cap(
    monkeypatch, tmp_path
):
    """Failing case: rs is slow in pass 1 (triggering pass 2) and at its
    fast value in pass 2, so its minimum is inside GAP and nothing moves:
    the run stops after pass 2 with 4 calls, never reaching pass 3. A
    trigger read from pass 1 alone would run pass 3 too. Sabotage: decide
    on pass 1's snapshot only, and the call count is 6, so this goes red."""
    calls: list = []
    values = {"fir": {1: 1.0, 2: 1.0, 3: 1.0}, "rs": {1: 2.0, 2: 1.0, 3: 1.0}}
    assert _per_pass_fake(monkeypatch, tmp_path, values, calls) == 0
    assert [p for p, _ in calls] == [1, 1, 2, 2]


def test_a_row_slow_in_pass_2_but_fast_in_pass_1_does_not_trigger(
    monkeypatch, tmp_path
):
    """Failing case: fir keeps moving, so pass 3 runs. rs was fast in pass
    1 (its minimum is its pass-1 value) and slow in pass 2, so it must not
    be in pass 3's units. Sabotage: decide on the most recent pass instead
    of the minimum, and rs triggers in pass 3, so this goes red."""
    calls: list = []
    values = {"fir": {1: 2.0, 2: 2.0, 3: 2.0}, "rs": {1: 1.0, 2: 3.0, 3: 3.0}}
    assert _per_pass_fake(monkeypatch, tmp_path, values, calls) == 0
    pass3 = [u for p, u in calls if p == 3]
    assert pass3 and all(u == {"fir"} for u in pass3)


# ── the previous number's version order ─────────────────────────────────────


def test_the_previous_set_is_the_highest_version_below_this_one(tmp_path):
    """Failing case: versions 0.9.0, 0.89.0 and 0.100.0 are published, with
    0.102.0 above the one being measured (0.101.0). The previous set is
    0.100.0, by version and not by string, and a later set is ignored.
    Sabotage: order the sets as strings, and 0.9.0 comes last, so this
    goes red."""
    root = tmp_path / "published"
    for v, val in (
        ("v0.9.0", 1.0),
        ("v0.89.0", 2.0),
        ("v0.100.0", 3.0),
        ("v0.102.0", 4.0),
    ):
        _write_set(root, v, {}, [_c("fir::x", val)])
    version, _, values = inter.previous_numbers(
        "portable", "v0.101.0", root=root
    )
    assert version == "v0.100.0"
    assert values == {"c:fir::x": 3.0}


# ── a C-only re-run reads its own snapshot  ───────────────────


def test_a_c_only_re_run_reads_its_own_snapshot_not_an_older_python_one(
    monkeypatch, tmp_path
):
    """Failing case: pass 1 wrote a Python and a C snapshot a moment ago, so
    both are inside the one-second slack. Pass 2 is C-only and writes only
    its own C snapshot. Pass 2 must return its own C snapshot and no Python
    one, not pass 1's. Sabotage: read untagged (`fresh_snapshots` by mtime),
    and pass 1's files are taken, so this goes red."""
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir"])
    monkeypatch.setattr(inter.bg, "python_units", lambda *a, **k: [])
    wt = tmp_path / "wt"
    hist = wt / "benchmarks" / "history"
    hist.mkdir(parents=True)
    (hist / "pass1.json").write_text(
        json.dumps({"benchmarks": [_c("py::t", 1.0)]})
    )
    (hist / "pass1-c.json").write_text(
        json.dumps({"benchmarks": [_c("fir::x", 1.0)]})
    )

    def fake_timed(argv, where, cpus, on_start=None):
        (hist / "pass2-c.json").write_text(
            json.dumps({"benchmarks": [_c("fir::x", 9.0)]})
        )
        return 0, "", []

    monkeypatch.setattr(inter, "_timed_make_bench", fake_timed)
    py, c = inter.bench_once(str(wt), tag="pass2", units={"fir"})
    assert py == {"benchmarks": []}
    assert [b["stats"]["mean"] for b in c["benchmarks"]] == [9.0]


# ── the group a previous set's row came from  ─────────────────


def _grouped_previous_set(tmp_path):
    """A real repo whose history moves `fir` from box-a to box-b, and a set
    assembled by `assemble()` (the assembler strips the fragment's top-level
    commit and keeps it per group). Returns (repo, meta of the set): the set
    was measured at the commit where box-a owned `fir`."""
    asm = _load("bench_assemble")
    repo = tmp_path / "repo"
    (repo / "benchmarks").mkdir(parents=True)
    git = ["git", "-C", str(repo), "-c", "user.email=t@t", "-c", "user.name=t"]

    def commit(owner: str) -> str:
        (repo / "benchmarks" / "groups.toml").write_text(
            f'[group.{owner}]\nc = ["fir"]\npy = []\n', encoding="utf-8"
        )
        subprocess.run([*git, "init", "-q"], check=False)
        subprocess.run([*git, "add", "-A"], check=True)
        subprocess.run([*git, "commit", "-q", "-m", owner], check=True)
        out = subprocess.run(
            ["git", "-C", str(repo), "rev-parse", "HEAD"],
            check=True,
            capture_output=True,
            text=True,
        )
        return out.stdout.strip()

    sha_a = commit("box-a")
    commit("box-b")  # HEAD now says box-b; the set must still say box-a
    files = (
        "portable.json",
        "portable-c.json",
        "native.json",
        "native-c.json",
    )

    def frag(group):
        meta = {
            "group": group,
            "machine": group,
            "commit": sha_a,
            "toolchain": {"compiler": "cc", "python": "3.13.13"},
        }
        return {
            n: {
                "doppler_meta": dict(meta),
                "machine_info": {"cpu": group},
                "benchmarks": [_c("fir::x", 2.0)]
                if n == "portable-c.json"
                else [],
            }
            for n in files
        }

    groups = {"group": {"box-a": {"c": ["fir"], "py": []}}}
    out = asm.assemble({"box-a": frag("box-a")}, groups)
    return repo, out["portable.json"]["doppler_meta"]


def test_the_machine_label_reads_the_commit_the_assembler_kept(tmp_path):
    """Failing case: the previous set was measured when box-a owned `fir`;
    today's groups.toml says box-b. The assembled set's top-level meta has no
    commit (the assembler strips it), and the commit lives per group, so
    previous_group_of must read box-a at that commit. Sabotage: read the
    commit from the top level, get "", and read the index or HEAD, which
    says box-b, so this goes red."""
    repo, meta = _grouped_previous_set(tmp_path)
    assert "commit" not in meta
    assert inter.previous_group_of(meta, root=repo) == {"fir": ["box-a"]}


def test_a_grouped_set_without_a_commit_has_no_readable_grouping(tmp_path):
    """Failing case: a grouped set whose groups carry no commit cannot say
    which groups.toml measured it; the answer is None, not the index or HEAD.
    Sabotage: fall back to reading the index for a blank commit, and this
    returns a grouping, so it goes red."""
    repo, meta = _grouped_previous_set(tmp_path)
    for g in meta["groups"].values():
        g["commit"] = ""
    assert inter.previous_group_of(meta, root=repo) is None


def test_the_summary_names_the_group_the_previous_set_measured_under(
    tmp_path, capsys
):
    """Failing case: the previous set measured `fir` on box-a; HEAD's
    groups.toml says box-b. The summary must say box-a, read from the set's
    own commit (see the test above). Sabotage: read today's grouping instead,
    and the grouping is {fir: [box-b]} rather than {fir: [box-a]}, so this
    goes red."""
    repo, meta = _grouped_previous_set(tmp_path)
    prev_groups = inter.previous_group_of(meta, root=repo)
    prev = {b: ("v0.90.0", meta, {"c:fir::x": 1.0}) for b in inter.BUILD_ARGS}
    groups = dict.fromkeys(inter.BUILD_ARGS, prev_groups)
    timing = {"passes": [], "run_wall_s": 1.0}

    def merged_of(b):
        return {
            "python": {"benchmarks": []},
            "c": {"benchmarks": [_c("fir::x", 2.0)]},
        }

    inter.print_summary(timing, merged_of, prev, {}, {"fir"}, set(), groups)
    out = capsys.readouterr().out
    assert "[box-a (v0.90.0)]" in out
    assert "box-b" not in out
    row = timing["candidates"]["portable"][0]
    assert row["row"] == "c:fir::x" and row["unit"] == "fir"
    assert row["previous_source"] == "box-a (v0.90.0)"


def test_a_single_box_previous_set_says_so_with_its_version(capsys):
    """Failing case: the previous set has no groups, so its candidates are
    labeled with the set's version, not a machine. Sabotage: label every
    candidate as unknown, and the version is missing, so this goes red."""
    meta = {}
    prev = {b: ("v0.89.0", meta, {"c:fir::x": 1.0}) for b in inter.BUILD_ARGS}
    groups = {b: {} for b in inter.BUILD_ARGS}
    timing = {
        "passes": [{"pass": 1, "build": "portable", "units": None}],
        "run_wall_s": 1.0,
    }

    def merged_of(b):
        return {
            "python": {"benchmarks": []},
            "c": {"benchmarks": [_c("fir::x", 2.0)]},
        }

    inter.print_summary(timing, merged_of, prev, {}, {"fir"}, set(), groups)
    out = capsys.readouterr().out
    assert "[single-box set v0.89.0]" in out
    assert "pass 1 [portable]: all units" in out
    assert "1 rows more than 5% slower than their previous number" in out


# ── the record a run writes  ──────────────────────────────────


def test_a_whole_suite_set_carries_its_rerun_record(monkeypatch, tmp_path):
    """Failing case: a whole-suite run (no GROUP) publishes its set. Each
    file it writes must carry doppler_meta.rerun with the rule. Sabotage:
    drop the rerun assignment on the whole-suite path, and the key is
    missing, so this goes red."""
    calls: list = []
    _run_main(monkeypatch, tmp_path, {"c:fir::x": 1.0, "c:rs::x": 1.0}, calls)
    doc = json.loads(
        (tmp_path / "published" / "v9.9.9" / "portable-c.json").read_text(
            encoding="utf-8"
        )
    )
    rule = doc["doppler_meta"]["rerun"]["rule"]
    assert rule["cap"] == 3 and rule["one_sided"] is False


def test_a_string_comparison_would_skip_the_older_sets(tmp_path):
    """Failing case: only 0.9.0 and 0.89.0 are published, below 0.101.0. As
    strings, "v0.9.0" and "v0.89.0" sort above "v0.101.0", so a string
    comparison skips both and finds nothing. The previous set is 0.89.0.
    Sabotage: compare versions as strings, and this goes red."""
    root = tmp_path / "published"
    _write_set(root, "v0.9.0", {}, [_c("fir::x", 1.0)])
    _write_set(root, "v0.89.0", {}, [_c("fir::x", 2.0)])
    version, _, values = inter.previous_numbers(
        "portable", "v0.101.0", root=root
    )
    assert version == "v0.89.0"
    assert values == {"c:fir::x": 2.0}


def test_a_group_run_passes_its_rerun_record_to_the_fragment(
    monkeypatch, tmp_path
):
    """Failing case: a GROUP run's fragment must carry the record main()
    builds: `fir` is measured in pass 1 only (inside GAP), `rs` in all three
    passes. The record says rs ran 3 times and fir once, so only rs is in
    the passes map. Sabotage: build the record from pass 1 only, and rs
    reads 1, so this goes red."""
    doc = {
        "meta": {},
        "group": {"box-a": {"c": ["fir", "rs"], "py": [], "rows": 2}},
    }
    monkeypatch.setattr(inter.bg, "load", lambda *a, **k: doc)
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir", "rs"])
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    monkeypatch.setattr(
        inter,
        "previous_numbers",
        lambda *a, **k: ("v0.1.0", {}, {"c:fir::x": 1.0, "c:rs::x": 0.5}),
    )

    def fake_once(wt, cpus=None, tag=None, timing=None, group="", units=None):
        wanted = ["fir", "rs"] if units is None else sorted(units)
        rows = [_c(f"{u}::x", 1.0) for u in wanted]
        return {"benchmarks": []}, {"benchmarks": rows}

    monkeypatch.setattr(inter, "bench_once", fake_once)
    written = {}

    def fake_fragment(dst, files, group, commit, toolchain, rerun=None):
        written["rerun"] = rerun

    monkeypatch.setattr(inter, "write_fragment", fake_fragment)
    monkeypatch.setattr(
        sys, "argv", ["bench_interleaved.py", "9.9.9", "--group", "box-a"]
    )
    assert inter.main() == 0
    rec = written["rerun"]["portable-c.json"]
    assert rec["rule"]["cap"] == 3
    assert rec["passes"] == {"c:rs::x": 3}


# ── the scratch version name ───────────────────────────────


def test_a_scratch_version_name_reads_the_newest_release_and_does_not_raise(
    tmp_path,
):
    """Failing case: the run is named `vgroups-record-scratch`, which is not
    X.Y.Z. Every release precedes it, so the newest release (v0.89.0)
    is the previous set. Sabotage: compare the raw keys, and this raises
    TypeError, so it goes red."""
    root = tmp_path / "published"
    _write_set(root, "v0.88.0", {}, [_c("fir::x", 1.0)])
    _write_set(root, "v0.89.0", {}, [_c("fir::x", 2.0)])
    version, _, values = inter.previous_numbers(
        "portable", "vgroups-record-scratch", root=root
    )
    assert version == "v0.89.0"
    assert values == {"c:fir::x": 2.0}


def test_a_scratch_name_with_a_suffix_is_handled_the_same(tmp_path):
    """Failing case: `0.66.0-a4` (a design-page name) is not X.Y.Z either and
    must not raise. Sabotage: as above, and this goes red."""
    root = tmp_path / "published"
    _write_set(root, "v0.89.0", {}, [_c("fir::x", 2.0)])
    version, _, _ = inter.previous_numbers("portable", "v0.66.0-a4", root=root)
    assert version == "v0.89.0"


# ── previous_numbers reads the Python side too ──────────────


def test_the_previous_number_includes_the_python_rows(tmp_path):
    """Failing case: a Python row in the previous set must have its own
    previous number. The fixture puts the row only in the main file. Sabotage:
    read only the C file in previous_numbers, and the Python key is missing,
    so this goes red."""
    root = tmp_path / "published"
    py = {
        "name": "test_bench_x",
        "fullname": "src/x/bench_x.py::test_bench_x",
        "stats": {"mean": 3.0},
    }
    _write_set(root, "v0.1.0", {}, [], py_rows=[py])
    _, _, values = inter.previous_numbers("portable", "v0.2.0", root=root)
    assert 3.0 in values.values()
    assert len(values) == 1


# ── a Python row triggers its file ─────────────────────────


PY_FILE = "src/doppler/x/benchmarks/bench_x.py"


def _py_bench(mean: float) -> dict:
    return {
        "name": "bench_x::test_bench_x",
        "fullname": f"{PY_FILE}::test_bench_x",
        "stats": {"mean": mean},
    }


def test_a_slower_python_row_triggers_its_file(tmp_path):
    """Failing case: a Python row two steps slower than its previous number
    triggers the bench file that owns it. The Python side is read only by
    the `python` suite; a triggered_units that skipped it returns nothing.
    Sabotage: drop the python suite in triggered_units, and the set is empty,
    so this goes red."""
    bench = _py_bench(2.0)
    rid = inter.row_id("python", bench)
    merged = {"python": {"benchmarks": [bench]}, "c": {"benchmarks": []}}
    got = inter.triggered_units(merged, {rid: 1.0}, {}, set(), {PY_FILE})
    assert got == {PY_FILE}


def test_a_python_row_inside_the_threshold_triggers_nothing():
    """Failing case: the same row inside GAP of its previous number moves
    nothing. Sabotage: trigger on every row with a previous number, and the
    set is non-empty, so this goes red."""
    bench = _py_bench(1.0)
    rid = inter.row_id("python", bench)
    merged = {"python": {"benchmarks": [bench]}, "c": {"benchmarks": []}}
    got = inter.triggered_units(merged, {rid: 1.0}, {}, set(), {PY_FILE})
    assert got == set()


# ── the timing record main() writes ─────────────────────────


def test_the_timing_record_names_each_pass_its_units_and_its_candidates(
    monkeypatch, tmp_path
):
    """Failing case: a re-run pass writes the record the summary and the docs
    cite: each pass's units (null for pass 1), `run_wall_s`, and the
    regression candidates. Sabotage: drop `units` from a pass entry, or
    `run_wall_s`, and the assertion goes red."""
    calls: list = []
    previous = {"c:fir::x": 1.0, "c:rs::x": 0.5}
    _run_main(monkeypatch, tmp_path, previous, calls)
    rec = json.loads(
        (tmp_path / "bench-runs" / "v9.9.9-timing.json").read_text(
            encoding="utf-8"
        )
    )
    passes = rec["passes"]
    assert passes[0]["units"] is None
    assert any(p["units"] == ["rs"] for p in passes[1:])
    assert rec["run_wall_s"] >= 0
    assert "candidates" in rec


def test_the_rerun_rule_names_its_reference_and_threshold(
    monkeypatch, tmp_path
):
    """Failing case: the fragment's rerun record states its reference version
    and threshold, so a reader of a published set knows what re-ran it.
    Sabotage: drop `reference` from rerun_record, and this goes red."""
    calls: list = []
    _run_main(monkeypatch, tmp_path, {"c:fir::x": 1.0, "c:rs::x": 1.0}, calls)
    doc = json.loads(
        (tmp_path / "published" / "v9.9.9" / "portable-c.json").read_text(
            encoding="utf-8"
        )
    )
    rule = doc["doppler_meta"]["rerun"]["rule"]
    assert rule["threshold"] == inter.GAP
    assert rule["reference"] == "v0.1.0"


# ── the make argv a pass launches ───────────────────────────


def _pass_argv(monkeypatch, tmp_path, units, group, tag):
    """Run one bench_once with `_timed_make_bench` captured; return the make
    argv and the history directory its snapshot was read from."""
    monkeypatch.setenv("BENCH_ARGS", "")
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir"])
    monkeypatch.setattr(inter.bg, "python_units", lambda *a, **k: [])
    wt = tmp_path / "wt"
    hist = wt / "benchmarks" / "history"
    hist.mkdir(parents=True)
    seen: dict = {}

    def fake_timed(argv, where, cpus, on_start=None):
        seen["argv"] = argv
        (hist / f"{tag}-c.json").write_text(
            json.dumps({"benchmarks": [_c("fir::x", 1.0)]})
        )
        return 0, "", []

    monkeypatch.setattr(inter, "_timed_make_bench", fake_timed)
    inter.bench_once(str(wt), tag=tag, group=group, units=units)
    return seen["argv"]


def test_a_subset_pass_carries_its_tag_in_bench_args(monkeypatch, tmp_path):
    """Failing case: a re-run pass names its tag in BENCH_ARGS, so jm writes
    the snapshot under the name bench_once reads, and it names no GROUP.
    Sabotage: drop the `--tag` append for a subset, and BENCH_ARGS does not
    end in `--tag pass2`, so this goes red."""
    argv = _pass_argv(monkeypatch, tmp_path, {"fir"}, "box-a", "pass2")
    (bench_args,) = [a for a in argv if a.startswith("BENCH_ARGS=")]
    assert bench_args.endswith(" --tag pass2")
    assert "GROUP=" in argv and "GROUP=box-a" not in argv


def test_a_group_pass_carries_its_group_and_tag(monkeypatch, tmp_path):
    """Failing case: pass 1 of a GROUP run names the group and its tag:
    GROUP=box-a, and BENCH_ARGS ends in `--tag pass1`. Sabotage: stop adding
    the tag in the non-subset branch, and this goes red."""
    argv = _pass_argv(monkeypatch, tmp_path, None, "box-a", "pass1")
    assert "GROUP=box-a" in argv
    (bench_args,) = [a for a in argv if a.startswith("BENCH_ARGS=")]
    assert bench_args.endswith("--tag pass1")


# ── main() reads the previous number under the run's names ──────────────────


def test_main_finds_a_renamed_rows_previous_number(monkeypatch, tmp_path):
    """Failing case: the previous published set holds `old::x` on disk, the
    rename table says `c:old` became `c:new`, and the run measures `new::x`
    at its previous value. main()'s own previous_numbers call must read the
    rename, so the row is inside GAP and nothing re-runs past pass 1: two
    build calls, no pass 2. Sabotage: drop `renames` from main's
    previous_numbers call, the row has no previous number, every build
    re-runs in every pass, six calls, so this goes red."""
    orig_previous = inter.previous_numbers
    calls: list = []
    monkeypatch.setattr(
        inter.bg, "c_units", lambda *a, **k: ["fir", "new", "rs"]
    )
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    monkeypatch.setattr(inter, "previous_numbers", orig_previous)
    published = tmp_path / "published"
    prev_rows = [_c("old::x", 1.0), _c("fir::x", 1.0), _c("rs::x", 1.0)]
    _write_set(published, "v0.1.0", {}, prev_rows)
    (published / "v0.1.0" / "native-c.json").write_text(
        json.dumps({"benchmarks": prev_rows}), encoding="utf-8"
    )
    (published / "v0.1.0" / "native.json").write_text(
        json.dumps({"doppler_meta": {}, "benchmarks": []}), encoding="utf-8"
    )
    run_rows = [_c("new::x", 1.0), _c("fir::x", 1.0), _c("rs::x", 1.0)]
    (tmp_path / "benchmarks").mkdir()
    (tmp_path / "benchmarks" / "renames.toml").write_text(
        '"c:old" = "c:new"\n', encoding="utf-8"
    )

    def recording(wt, cpus=None, tag=None, **k):
        calls.append(tag)
        return {"benchmarks": []}, {"benchmarks": run_rows}

    monkeypatch.setattr(inter, "bench_once", recording)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    assert inter.main() == 0
    assert sorted(calls) == ["pass1", "pass1"]


def test_build_order_alternates_by_pass(monkeypatch, tmp_path):
    """Failing case: with no previous numbers every row re-runs each pass, so
    all three passes run both builds, and the order is what the loop states:
    portable then native in pass 1 and pass 3, native then portable in pass 2.
    Sabotage: drop the `[::-1]` reversal, and pass 2 runs portable first, so
    the sequence differs and this goes red."""
    seen: list = []
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    real_once = inter.bench_once

    def recording(wt, cpus=None, tag=None, **k):
        seen.append((tag, os.path.basename(str(wt))))
        return real_once(wt, cpus=cpus, tag=tag, **k)

    monkeypatch.setattr(inter, "bench_once", recording)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    assert inter.main() == 0
    assert seen == [
        ("pass1", "portable"),
        ("pass1", "native"),
        ("pass2", "native"),
        ("pass2", "portable"),
        ("pass3", "portable"),
        ("pass3", "native"),
    ]


def test_a_candidate_is_a_row_past_gap_not_any_slower_row():
    """Failing case: a row 2% slower than its previous number is inside GAP,
    so it is not a regression candidate; a row 10% slower is one. The
    candidates use `slower`, the trigger's slower half, so a faster row is
    never listed. Sabotage: compare
    with a bare `value > old`, and the 2% row is listed, so this goes red."""
    prev = {"c:fir::x": 1.0, "c:rs::x": 1.0}
    inside = {"c": {"benchmarks": [_c("fir::x", 1.02)]}}
    past = {"c": {"benchmarks": [_c("rs::x", 1.10)]}}
    assert inter.regression_candidates(inside, prev, {}, {"fir"}, set()) == []
    got = inter.regression_candidates(past, prev, {}, {"rs"}, set())
    assert [r[0] for r in got] == ["c:rs::x"]


def test_a_faster_row_is_never_a_regression_candidate():
    """Failing case (#3708): a row 10% faster than its previous number is
    re-run by the trigger but is not a regression candidate: the candidate
    list stays slower-only. Sabotage: use `moved` in regression_candidates
    and the faster row is listed, so this goes red."""
    prev = {"c:rs::x": 1.0}
    fast = {"c": {"benchmarks": [_c("rs::x", 0.9)]}}
    assert inter.regression_candidates(fast, prev, {}, {"rs"}, set()) == []


def test_a_python_only_re_run_reads_no_c_snapshot(monkeypatch, tmp_path):
    """Failing case: a re-run of one Python-only unit writes its tagged
    Python snapshot and no C one, because jm runs no C side for file
    arguments. bench_once must read it as Python-only: read as a C-bearing
    pass, it refuses the missing C snapshot. Sabotage: pass `python_only`
    as False for a subset (the branch that reads `is_python_only(subset)`),
    and bench_once raises, so this goes red."""
    wt = tmp_path / "wt"
    hist = wt / "benchmarks" / "history"
    hist.mkdir(parents=True)
    (hist / "pass2.json").write_text(
        json.dumps({"benchmarks": [_c("bench_x::t", 1.0)]}), encoding="utf-8"
    )
    monkeypatch.setattr(
        inter,
        "_timed_make_bench",
        lambda argv, wt, cpus, on_start=None: (0, "", []),
    )
    monkeypatch.setattr(
        inter, "split_units", lambda units, c, py: (set(), set(units))
    )
    monkeypatch.setattr(
        inter, "jm_args", lambda c, p: ["src/doppler/x/benchmarks/bench_x.py"]
    )
    py, c = inter.bench_once(str(wt), tag="pass2", units={"x"})
    assert py["benchmarks"][0]["name"] == "bench_x::t"
    assert c == {"benchmarks": []}


def test_a_row_with_no_previous_number_is_not_a_candidate():
    """Failing case: a row with no previous number is re-run every pass, but
    it is not a regression: it has nothing to be slower than. The candidate
    list is for rows still past GAP of a number they had. Sabotage: drop
    `old is not None and` from regression_candidates, and the row is listed
    with previous None, so this goes red."""
    merged = {"c": {"benchmarks": [_c("fir::x", 2.0)]}}
    assert inter.regression_candidates(merged, {}, {}, {"fir"}, set()) == []


def _raw_main(monkeypatch, tmp_path, previous, bench, argv=None):
    """Drive `main()` through the shared fake, with worktree removal that
    really deletes each worktree directory, and `bench` as the pass writer."""
    monkeypatch.setattr(inter.bg, "c_units", lambda *a, **k: ["fir", "rs"])
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    monkeypatch.setattr(
        inter, "previous_numbers", lambda *a, **k: ("v0.1.0", {}, previous)
    )

    def remove(wts, own_session=False):
        for wt in wts.values():
            shutil.rmtree(wt, ignore_errors=True)
        return [wt for wt in wts.values() if os.path.exists(wt)]

    monkeypatch.setattr(inter, "_remove_worktrees", remove)
    monkeypatch.setattr(inter, "bench_once", bench)
    monkeypatch.setattr(
        sys, "argv", ["bench_interleaved.py", "9.9.9", *(argv or [])]
    )
    return inter.main()


def _writes_like_jm(calls):
    """A pass writer that writes the snapshots jm writes for that pass: a
    full pass both, a C-only pass only the C file, and a Python-only pass only
    the Python file. Each file's content names its worktree."""

    def bench(wt, cpus=None, tag=None, timing=None, group="", units=None):
        calls.append((tag, units))
        hist = os.path.join(wt, "benchmarks", "history")
        os.makedirs(hist, exist_ok=True)
        py_run = units is None or any("/" in u for u in units)
        c_run = units is None or any("/" not in u for u in units)
        names = ([f"{tag}.json"] if py_run else []) + (
            [f"{tag}-c.json"] if c_run else []
        )
        for name in names:
            with open(os.path.join(hist, name), "w", encoding="utf-8") as fh:
                fh.write(os.path.basename(str(wt)))
        rows = [_c("fir::x", 1.0), _c("rs::x", 1.0)]
        return {"benchmarks": []}, {"benchmarks": rows}

    return bench


def test_every_pass_keeps_its_raw_snapshots(monkeypatch, tmp_path):
    """Failing case: the cap run writes a full pass 1 and C-only passes 2 and
    3 on each build. Each pass's files must be copied to build/bench-runs/
    v9.9.9-raw/<build>/ before the worktrees are removed at the end of the
    run, so the final native pass, the last write, survives. The removal
    really deletes the worktree directories. Pass 1 keeps both files; passes
    2 and 3 keep only the C file, because a C-only pass writes no Python file.
    Sabotage: copy after the worktree removal at the end of main, and the
    copies are absent, so this goes red."""
    calls: list = []
    previous = {"c:fir::x": 1.0, "c:rs::x": 0.5}
    assert (
        _raw_main(monkeypatch, tmp_path, previous, _writes_like_jm(calls)) == 0
    )
    raw = tmp_path / "build" / "bench-runs" / "v9.9.9-raw"
    for build in ("portable", "native"):
        assert (raw / build / "pass1.json").read_text(
            encoding="utf-8"
        ) == build
        assert (raw / build / "pass1-c.json").exists()
        for n in (2, 3):
            assert not (raw / build / f"pass{n}.json").exists()
            kept = raw / build / f"pass{n}-c.json"
            assert kept.read_text(encoding="utf-8") == build
    assert not (tmp_path / "portable").exists()


def test_a_python_only_pass_keeps_only_its_python_file(tmp_path):
    """Failing case: a Python-only re-run writes its Python snapshot and no C
    snapshot. The copy keeps the Python file and does not invent a C one.
    Sabotage: drop the existence check, so the copy of the missing `-c` file
    raises FileNotFoundError from copy2 and this goes red: the copy fails the
    pass rather than keeping a name it never had."""
    wt = tmp_path / "wt"
    hist = wt / "benchmarks" / "history"
    hist.mkdir(parents=True)
    (hist / "pass3.json").write_text("py", encoding="utf-8")
    dst = tmp_path / "raw" / "native"
    assert inter.keep_pass_raw(str(wt), "pass3", str(dst)) == ["pass3.json"]
    assert (dst / "pass3.json").read_text(encoding="utf-8") == "py"
    assert not (dst / "pass3-c.json").exists()


def test_a_new_run_clears_a_stale_raw_copy(monkeypatch, tmp_path):
    """Failing case: an earlier run left pass3.json under this VERSION's raw.
    A shorter run writes only pass 1, so the stale pass3 must be gone when
    the run ends, not standing in for a pass that did not run. Sabotage:
    drop the clear at the start of main, and the stale file remains, so this
    goes red."""
    stale = tmp_path / "build" / "bench-runs" / "v9.9.9-raw" / "portable"
    stale.mkdir(parents=True)
    (stale / "pass3.json").write_text("old", encoding="utf-8")
    calls: list = []
    previous = {"c:fir::x": 1.0, "c:rs::x": 1.0}
    assert (
        _raw_main(monkeypatch, tmp_path, previous, _writes_like_jm(calls)) == 0
    )
    assert not (stale / "pass3.json").exists()
    assert (stale / "pass1.json").exists()


def test_a_refused_launch_leaves_the_old_raw_alone(monkeypatch, tmp_path):
    """Failing case: a launch refused before any build leaves the earlier
    raw copy in place, because the clear runs only after the refusals. The
    refusal here is a leaked BENCH_ARGS. Sabotage: move the clear above the
    refusal checks, and the old copy is removed, so this goes red."""
    stale = tmp_path / "build" / "bench-runs" / "v9.9.9-raw" / "portable"
    stale.mkdir(parents=True)
    (stale / "pass1.json").write_text("old", encoding="utf-8")
    _fake_interleaved(inter, monkeypatch, tmp_path, ("fir", "rs"))
    # The fake clears MAKEFLAGS, so the leak is set after it.
    monkeypatch.setenv("MAKEFLAGS", " -- VERSION=9.9.9 BENCH_ARGS=--c-only")
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    monkeypatch.setattr(
        inter,
        "setup_worktree",
        lambda *a, **k: (_ for _ in ()).throw(AssertionError("built")),
    )
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    assert inter.main() == 2
    assert (stale / "pass1.json").read_text(encoding="utf-8") == "old"


def test_a_failed_copy_keeps_the_pass_in_the_timing_record(
    monkeypatch, tmp_path
):
    """Failing case: the copy of a pass fails with an OSError. The pass has
    already run, so its entry must be in the timing record that the run
    leaves behind, written before the copy. Sabotage: copy before the timing
    write, and the record has no entry for the pass, so this goes red."""

    def refuse(*a, **k):
        raise OSError("disk full")

    monkeypatch.setattr(inter, "keep_pass_raw", refuse)
    calls: list = []
    with pytest.raises(OSError):
        _raw_main(
            monkeypatch,
            tmp_path,
            {"c:fir::x": 1.0, "c:rs::x": 1.0},
            _writes_like_jm(calls),
        )
    record = json.loads(
        (tmp_path / "bench-runs" / "v9.9.9-timing.json").read_text(
            encoding="utf-8"
        )
    )
    assert [(p["pass"], p["build"]) for p in record["passes"]] == [
        (1, "portable")
    ]


def test_a_grouped_run_keeps_its_raw_under_its_own_group(tmp_path):
    """Failing case: two groups share one VERSION. Each group's raw sits
    under that group, so a run of box-b cannot take box-a's raw with it, and
    an ungrouped run's raw is a sibling of the version directory. Sabotage:
    key raw_dir by the version alone, and the two groups' paths coincide, so
    this goes red."""
    a = inter.raw_dir("v1.2.3", "box-a")
    b = inter.raw_dir("v1.2.3", "box-b")
    assert a != b
    assert os.path.join("v1.2.3", "box-a", "raw") in a
    assert os.path.join("v1.2.3", "box-b", "raw") in b
    solo = inter.raw_dir("v1.2.3", "")
    assert os.path.basename(solo) == "v1.2.3-raw"
    assert os.path.basename(os.path.dirname(solo)) == "bench-runs"


def _two_groups():
    """A groups document with box-a and box-c, both selecting the two C units,
    so a grouped run of either validates against it."""
    row = {"c": ["fir", "rs"], "py": [], "rows": 1, "exclusive": False}
    return {
        "group": {
            "box-a": {"machine": "box-a", **row},
            "box-c": {"machine": "box-c", **row},
        }
    }


def _seed_group(tmp_path, group):
    """Another group's earlier fragment and raw under this VERSION."""
    base = tmp_path / "build" / "bench-runs" / "v9.9.9" / group
    base.mkdir(parents=True)
    for name in (
        "portable.json",
        "portable-c.json",
        "native.json",
        "native-c.json",
    ):
        (base / name).write_text("{}", encoding="utf-8")
    raw = base / "raw" / "portable"
    raw.mkdir(parents=True)
    (raw / "pass1.json").write_text("other", encoding="utf-8")
    return base


def test_a_grouped_run_clears_only_its_own_raw(monkeypatch, tmp_path):
    """Failing case: box-a and box-c share VERSION 9.9.9. box-c's run writes
    its raw under v9.9.9/box-c/raw/<build>/ and clears only that directory;
    box-a's fragment and raw survive it. Sabotage: key the raw ungrouped, so
    it lands in v9.9.9-raw and the assertion on box-c's path goes red; or
    rmtree the version directory, or clear box-a's raw, and box-a's files are
    gone, so this goes red."""
    monkeypatch.setattr(inter.bg, "load", _two_groups)
    other = _seed_group(tmp_path, "box-a")
    # box-c's own stale raw, so the guarded clear runs for this group.
    stale = tmp_path / "build" / "bench-runs" / "v9.9.9" / "box-c" / "raw"
    (stale / "native").mkdir(parents=True)
    (stale / "native" / "pass3.json").write_text("old", encoding="utf-8")
    calls: list = []
    assert (
        _raw_main(
            monkeypatch,
            tmp_path,
            {"c:fir::x": 1.0, "c:rs::x": 1.0},
            _writes_like_jm(calls),
            argv=["--group", "box-c"],
        )
        == 0
    )
    raw = tmp_path / "build" / "bench-runs" / "v9.9.9" / "box-c" / "raw"
    for build in ("portable", "native"):
        assert (raw / build / "pass1.json").read_text(
            encoding="utf-8"
        ) == build
    assert not (tmp_path / "build" / "bench-runs" / "v9.9.9-raw").exists()
    assert (other / "portable.json").exists()
    assert (other / "raw" / "portable" / "pass1.json").exists()


def test_a_raw_directory_that_is_a_file_stops_the_run_before_any_pass(
    monkeypatch, tmp_path
):
    """Failing case: a regular file sits where the raw directory should be, so
    the clear cannot remove it. That failure must stop the run before the first
    pass, not be swallowed. Sabotage: revert the clear to
    rmtree(raw_root, ignore_errors=True), and pass 1 runs before its copy
    fails, so `calls` is not empty and this goes red."""
    raw_root = tmp_path / "build" / "bench-runs" / "v9.9.9-raw"
    raw_root.parent.mkdir(parents=True)
    raw_root.write_text("stray", encoding="utf-8")
    calls: list = []
    with pytest.raises(OSError):
        _raw_main(
            monkeypatch,
            tmp_path,
            {"c:fir::x": 1.0, "c:rs::x": 1.0},
            _writes_like_jm(calls),
        )
    assert calls == []


def test_a_pass_completed_before_a_later_failure_is_already_kept(
    monkeypatch, tmp_path
):
    """Failing case: pass 2 raises inside its bench run, after pass 1 has
    completed. Pass 1's raw must already be copied out, because a failure
    before the end of the run would otherwise lose it. Sabotage: defer every
    copy to just before the final worktree removal, and pass 1's copy never
    happens, so the assertion on it goes red."""
    calls: list = []
    writer = _writes_like_jm(calls)

    def bench(wt, cpus=None, tag=None, timing=None, group="", units=None):
        if tag == "pass2":
            raise RuntimeError("pass 2 died")
        return writer(
            wt, cpus=cpus, tag=tag, timing=timing, group=group, units=units
        )

    # The rows measure 1.0 against a previous 0.5, so pass 2 is triggered and
    # the failure is inside it.
    with pytest.raises(RuntimeError):
        _raw_main(
            monkeypatch,
            tmp_path,
            {"c:fir::x": 0.5, "c:rs::x": 0.5},
            bench,
        )
    raw = tmp_path / "build" / "bench-runs" / "v9.9.9-raw"
    for build in ("portable", "native"):
        assert (raw / build / "pass1.json").read_text(
            encoding="utf-8"
        ) == build

"""bench-interleaved re-runs only what moved (#3685).

Pass 1 runs the whole group; a later pass re-runs the units that own a row
more than `bench_levels.GAP` slower than its previous published number, or
with none. Each test names the case it rejects; each sabotage is noted in
its docstring.
"""

from __future__ import annotations

import importlib.util
import json
import sys
from pathlib import Path

import pytest

SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"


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


def _fake_interleaved(inter, monkeypatch, tmp_path, c_names):
    """Stub every slow or machine-bound step; the C passes record c_names."""
    bench = tmp_path / "native" / "benchmarks"
    bench.mkdir(parents=True)
    # The mirrored layout the tree uses: native/benchmarks/<x>/bench_<x>_core.c
    for x in ("fir", "rs"):
        (bench / x).mkdir()
        (bench / x / f"bench_{x}_core.c").write_text("")
    published = tmp_path / "published"
    monkeypatch.setattr(inter, "BENCH_SRC", str(bench))
    monkeypatch.setattr(inter, "PUBLISHED", str(published))
    # No previous set: every row has no previous number, so each pass
    # re-runs. The stub keeps the test off the real benchmarks/published.
    monkeypatch.setattr(
        inter, "previous_numbers", lambda *a, **k: (None, {}, {})
    )
    monkeypatch.delenv("MAKEFLAGS", raising=False)
    monkeypatch.delenv("BENCH_ARGS", raising=False)
    monkeypatch.setattr(inter, "machine_not_ready", lambda: [])
    # The preflight fetches and reads the real clone (test_bench_preflight
    # covers it); these tests are about what the measurement publishes.
    monkeypatch.setattr(inter, "clear_published_copies", lambda base: 0)
    monkeypatch.setattr(
        inter, "setup_worktree", lambda b, commit: str(tmp_path / b)
    )
    # The provenance line asks the real repository about the stamp (#1976);
    # these tests are about the completeness refusal, so it is held fixed.
    monkeypatch.setattr(
        inter, "_provenance", lambda commit, base: f"measuring {commit}"
    )
    monkeypatch.setattr(inter, "_build_info", lambda wt: ("cc 1.0", "-O2"))
    # The fake worktrees have no .venv to ask; both builds report one
    # interpreter, so the interpreter gate passes (test_bench_interpreter).
    monkeypatch.setattr(
        inter,
        "python_identity",
        lambda python: {
            "python_version": "3.13.13",
            "python_compiler": "Clang 22.1.3 ",
        },
    )
    monkeypatch.setattr(inter, "fastest_cpus", lambda: None)
    monkeypatch.setattr(inter, "collect_meta", lambda *a, **k: {})

    class _Done:
        stdout = "abc1234\n"
        returncode = 0

    monkeypatch.setattr(inter, "_run", lambda *a, **k: _Done())
    rows = [{"name": f"{n}::x", "stats": {"mean": 1.0}} for n in c_names]
    monkeypatch.setattr(
        inter,
        "bench_once",
        lambda wt, cpus=None, timing=None, group="", units=None: (
            {"benchmarks": []},
            {"benchmarks": rows},
        ),
    )
    monkeypatch.setattr(
        sys, "argv", ["bench_interleaved.py", "9.9.9", "-k", "1"]
    )
    return published


def _c(name: str, mean: float) -> dict:
    return {"name": name, "stats": {"mean": mean}}


# ── the trigger ──────────────────────────────────────────────────────────────


def test_a_row_past_the_threshold_slower_moves():
    """Failing case: 1.06 against 1.0 is 6% slower, past the 5% GAP, so it
    moves. Sabotage: flip `>` to `<` in `moved`, and this goes red."""
    assert inter.moved(1.06, 1.0)


def test_a_row_inside_the_threshold_does_not_move():
    """Failing case: 1.04 against 1.0 is 4% slower, inside GAP, so it stays.
    Sabotage: use `>=` with a zero threshold, and this goes red."""
    assert not inter.moved(1.04, 1.0)


def test_a_faster_row_is_kept_not_re_run():
    """One-sided: 0.5 against 1.0 is far faster and does not move. Sabotage:
    compare the absolute difference, and this goes red."""
    assert not inter.moved(0.5, 1.0)


def test_a_row_with_no_previous_number_moves():
    """Failing case: no previous number, so the row triggers. Sabotage:
    return False when previous is None, and this goes red."""
    assert inter.moved(1.0, None)


def test_a_renamed_row_finds_its_old_number(tmp_path):
    """Failing case: the row is measured as `old::t`, renamed to `new::t`,
    and its previous number is keyed `c:new::t`. Under the rename it stays
    (1.02 is inside GAP). Sabotage: drop `canon` from `rows_values`, the row
    looks new, triggers, and this goes red."""
    renames = {"c:old": "c:new"}
    snap = {"benchmarks": [_c("old::t", 1.02)]}
    got = inter.triggered_units(
        {"c": snap}, {"c:new::t": 1.0}, renames, {"new"}, set()
    )
    assert got == set()


def test_a_renamed_row_that_got_slower_triggers_its_unit():
    """Failing case: the renamed row is 20% slower, so its owner (`new`) is
    re-run. Sabotage: owner lookup returns None, and this goes red."""
    renames = {"c:old": "c:new"}
    snap = {"benchmarks": [_c("old::t", 1.2)]}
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

    def fake_once(wt, cpus=None, timing=None, group="", units=None):
        calls.append(units)
        rows = [_c("fir::x", 1.0), _c("rs::x", 1.0)]
        return {"benchmarks": []}, {"benchmarks": rows}

    monkeypatch.setattr(inter, "bench_once", fake_once)
    monkeypatch.setattr(sys, "argv", ["bench_interleaved.py", "9.9.9"])
    return inter.main()


def test_the_cap_bounds_the_passes(monkeypatch, tmp_path):
    """Failing case: a row that keeps moving runs every pass up to the cap
    (3), per build: 3 passes x 2 builds. Pass 2 and 3 re-run only `rs`, the
    unit that moved. Sabotage: raise the loop bound past the cap, and the
    call count is no longer 6, so this goes red."""
    calls: list = []
    previous = {"c:rs::x": 0.5}  # fir has no previous (moves), rs is slower
    _run_main(monkeypatch, tmp_path, previous, calls)
    assert len(calls) == 6
    assert calls[0] is None and calls[1] is None  # pass 1, both builds
    assert all(u == {"rs"} or u == {"fir", "rs"} for u in calls[2:])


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


def _write_set(root: Path, version: str, meta: dict, rows: list) -> None:
    d = root / version
    d.mkdir(parents=True)
    # The Python file is empty here; the rows are the C side's.
    doc = {"doppler_meta": meta, "benchmarks": []}
    (d / "portable.json").write_text(json.dumps(doc))
    (d / "portable-c.json").write_text(json.dumps({"benchmarks": rows}))


def test_the_previous_number_is_the_last_set_and_the_current_one_is_skipped(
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


def test_the_scratch_version_is_never_its_own_previous(tmp_path):
    """Failing case: the set being measured already exists under its own
    version (a re-measure). It must not be its own previous number.
    Sabotage: drop the `version == ver` skip, and the version returned is
    the one named, so this goes red."""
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

    def fake_once(wt, cpus=None, timing=None, group="", units=None):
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
    """Failing case: two groups, each with its own rerun record. The set's
    top-level meta must not carry the first group's record, and each group
    keeps its own under `groups.<g>.rerun`. Sabotage: drop the exclusion of
    `rerun` from the top-level meta, and the first group's record leaks to
    the set, so this goes red."""
    asm = _load("bench_assemble")
    files = (
        "portable.json",
        "portable-c.json",
        "native.json",
        "native-c.json",
    )

    def frag(group, rec):
        meta = {
            "group": group,
            "machine": group,
            "commit": "abc1234",
            "toolchain": {"compiler": "cc", "python": "3.13.13"},
        }
        return {
            n: {
                "doppler_meta": {**meta, "rerun": rec},
                "machine_info": {"cpu": group},
                "benchmarks": [],
            }
            for n in files
        }

    frags = {
        "box-a": frag("box-a", {"rule": "a"}),
        "box-b": frag("box-b", {"rule": "b"}),
    }
    groups = {
        "group": {"box-a": {"c": [], "py": []}, "box-b": {"c": [], "py": []}}
    }
    out = asm.assemble(frags, groups)
    meta = out["portable.json"]["doppler_meta"]
    assert "rerun" not in meta
    assert meta["groups"]["box-a"]["rerun"]["portable.json"] == {"rule": "a"}
    assert meta["groups"]["box-b"]["rerun"]["portable.json"] == {"rule": "b"}

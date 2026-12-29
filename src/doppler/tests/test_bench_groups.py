"""The benchmark groups: membership gate, balancing rule, and selection.

Each gate failure is a case here that the gate must refuse, with the message
that names the command to fix it; the sabotage run against the committed
`benchmarks/groups.toml` is the same cases applied to the real file. The
gate and the balancer are imported by path (`scripts/` is not a package),
and the gate's functions are pure so a doctored tree is a dict, not an edit.
"""

from __future__ import annotations

import argparse
import copy
import importlib.util
import json
import sys
from pathlib import Path

if sys.version_info >= (3, 11):
    import tomllib
else:  # pragma: no cover - Python 3.10 only
    import tomli as tomllib

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root(__file__) / "scripts"


def _load(name: str):
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            name, SCRIPTS / f"{name}.py"
        )
        assert spec and spec.loader
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    finally:
        sys.path.remove(str(SCRIPTS))


bg = _load("bench_groups")
gate = _load("check_bench_groups")
bal = _load("balance_bench_groups")
sel = _load("bench_select")

C = {"arith", "wfm_reader", "correlator"}
PY = {
    "src/doppler/wfm/benchmarks/bench_wfm_reader.py",
    "src/doppler/x/benchmarks/bench_x.py",
}


def _doc(groups: dict) -> dict:
    return {"meta": {}, "group": groups}


def _good() -> dict:
    return _doc(
        {
            "box-a": {
                "machine": "box-a",
                "c": ["arith", "wfm_reader"],
                "py": ["src/doppler/wfm/benchmarks/bench_wfm_reader.py"],
            },
            "box-b": {
                "machine": "box-b",
                "c": ["correlator"],
                "py": ["src/doppler/x/benchmarks/bench_x.py"],
            },
        }
    )


def test_a_partition_passes_the_gate() -> None:
    assert gate.problems(_good(), C, PY) == []


def test_a_unit_in_no_group_is_refused_with_the_assign_command() -> None:
    doc = _good()
    doc["group"]["box-a"]["c"].remove("arith")
    out = gate.problems(doc, C, PY)
    assert out == [
        "bench 'arith' is in no group. Assign it: "
        "make bench-groups-assign UNIT=arith GROUP=<group>"
    ]


def test_a_unit_in_two_groups_is_refused_and_the_command_keeps_one() -> None:
    doc = _good()
    doc["group"]["box-b"]["c"].append("arith")
    out = gate.problems(doc, C, PY)
    assert out == [
        "bench 'arith' is in groups box-a, box-b. Keep one: "
        "make bench-groups-assign UNIT=arith GROUP=box-a"
    ]


def test_a_python_file_in_two_groups_is_refused() -> None:
    doc = _good()
    doc["group"]["box-b"]["py"].append(
        "src/doppler/wfm/benchmarks/bench_wfm_reader.py"
    )
    out = gate.problems(doc, C, PY)
    assert len(out) == 1 and "is in groups box-a, box-b" in out[0]


def test_a_stale_entry_is_refused_as_not_in_the_tree() -> None:
    doc = _good()
    doc["group"]["box-b"]["c"].append("gone_component")
    out = gate.problems(doc, C, PY)
    assert len(out) == 1
    assert "groups.toml lists 'gone_component', which is not a bench" in out[0]
    assert "make bench-groups RECORD=" in out[0]


def test_a_group_without_a_machine_label_is_refused() -> None:
    doc = _good()
    doc["group"]["box-b"]["machine"] = "  "
    out = gate.problems(doc, C, PY)
    assert out == [
        "group 'box-b' has no machine label. Regenerate: "
        "make bench-groups RECORD=build/bench-runs/v<ver>-timing.json"
    ]


def test_rows_and_wall_s_are_not_part_of_membership() -> None:
    # The counts have their own check, below; wall_s is a measured value.
    doc = _good()
    doc["group"]["box-a"]["rows"] = 999_999
    doc["group"]["box-a"]["wall_s"] = 1.0e9
    assert gate.problems(doc, C, PY) == []


def test_two_branches_that_raise_one_count_alike_are_caught() -> None:
    """Each adds two rows to one group and writes 3 -> 5. Git merges the two
    equal lines without a conflict; the merged tree has 7."""

    def tree(count: int, *added: str) -> list[str]:
        doc = _good()
        doc["group"]["box-a"] |= {"rows": count + 1, "rows_c": count}
        doc["group"]["box-b"] |= {"rows": 0, "rows_c": 0}
        rows = ["c:arith::a", "c:arith::b", "c:wfm_reader::a", *added]
        return gate.label_counts(doc, [*rows, "py:wfm_reader::t"])

    one = ["c:arith::c", "c:arith::d"]
    two = ["c:wfm_reader::b", "c:wfm_reader::c"]
    assert tree(3) == tree(5, *one) == tree(5, *two) == []
    (bad,) = tree(5, *one, *two)
    assert "box-a holds 7 c rows; groups.toml says 5" in bad
    assert "make bench-groups-rows" in bad
    assert tree(7, *one, *two) == []


def test_a_retired_rows_label_is_not_counted() -> None:
    labels = {"c:arith::a": {}, "c:arith::old": {"retired": True}}
    assert gate.labelled_rows(labels, ["c:arith::b"]) == [
        "c:arith::a",
        "c:arith::b",
    ]


def test_the_rows_count_check_names_the_regenerate_command() -> None:
    doc = _doc({"box-a": {"machine": "box-a", "c": [], "py": [], "rows": 3}})
    assert sel.rows_problem(doc, "box-a", 3) is None
    msg = sel.rows_problem(doc, "box-a", 5)
    assert msg is not None
    assert "produced 5 rows; groups.toml says 3" in msg
    assert "make bench-groups RECORD=" in msg


def test_a_group_with_no_rows_count_is_refused() -> None:
    doc = _doc({"box-a": {"machine": "box-a", "c": [], "py": []}})
    msg = sel.rows_problem(doc, "box-a", 0)
    assert msg is not None and "has no rows count" in msg


def test_dumps_round_trips_through_tomllib() -> None:
    doc = {
        "meta": {"source_record": "build/x.json", "source_commit": "8a72c5f"},
        "group": {
            "box-a": {
                "machine": "box-a",
                "exclusive": False,
                "c": ["arith"],
                "py": ["src/doppler/x/benchmarks/bench_x.py"],
                "rows": 4,
                "wall_s": 12.5,
            }
        },
    }
    assert tomllib.loads(bg.dumps(doc)) == doc


def test_a_pin_without_a_reason_is_refused(tmp_path: Path) -> None:
    pins = tmp_path / "pins.toml"
    pins.write_text(
        '[[pin]]\nunit = "arith"\nmachine = "box-a"\nreason = " "\n',
        encoding="utf-8",
    )
    with pytest.raises(SystemExit, match="a pin has no reason"):
        bal.load_pins(pins)


def test_a_pin_is_placed_and_an_exclusive_machine_takes_only_its_pins() -> (
    None
):
    cost = {"big": 9.0, "a": 4.0, "b": 2.0}
    placed = bal.pack(cost, ["m1", "m2"], {"big": "m2"}, {"m2"})
    assert placed == {"m1": ["a", "b"], "m2": ["big"]}


def test_lpt_balances_the_free_units_by_cost() -> None:
    cost = {"a": 5.0, "b": 3.0, "c": 3.0, "d": 1.0}
    placed = bal.pack(cost, ["m1", "m2"], {}, set())
    load = {m: sum(cost[u] for u in us) for m, us in placed.items()}
    assert sorted(load.values()) == [6.0, 6.0]


def test_a_unit_the_record_never_timed_refuses_the_balance(
    tmp_path: Path,
) -> None:
    record = tmp_path / "x-timing.json"
    record.write_text(
        json.dumps({"passes": [{"c_binaries_s": {}}]}), encoding="utf-8"
    )
    with pytest.raises(SystemExit, match="no measured time in the record"):
        bal.build(record, tmp_path, tmp_path / "none.toml", ["box-a"])


def test_costs_charge_a_c_binary_to_its_component() -> None:
    record = {
        "passes": [
            {
                "c_binaries_s": {"bench_arith_core": 2.0},
                "py_files_s": {"bench_x.py": 3.0},
            },
            {
                "c_binaries_s": {"bench_arith_core": 4.0},
                "py_files_s": {"bench_x.py": 5.0},
            },
        ]
    }
    got = bal.costs(record, {"arith"}, {"src/a/benchmarks/bench_x.py"})
    assert got == {"arith": 3.0, "src/a/benchmarks/bench_x.py": 4.0}


def test_assign_moves_a_unit_out_of_every_other_group() -> None:
    doc = _good()
    out = bal.assign(doc, "arith", "box-b")
    assert "arith" not in out["group"]["box-a"]["c"]
    assert "arith" in out["group"]["box-b"]["c"]
    assert bg.membership(out)["arith"] == ["box-b"]


def test_row_units_route_a_c_row_and_a_python_row() -> None:
    assert sel.row_units("c:wfm_reader::blue seek", C, PY) == (
        ["wfm_reader"],
        [],
    )
    assert sel.row_units("py:x::test_go", C, PY) == (
        [],
        ["src/doppler/x/benchmarks/bench_x.py"],
    )
    assert sel.row_units("c:nope::row", C, PY) == ([], [])


def test_python_units_are_the_bench_files_jm_collects() -> None:
    """The gate's Python list is jm's rule: every bench_*.py that calls the
    fixture, and no test_*.py that does. Checked against the tree, not a
    hard-coded count, so a new bench file is in the list the day it lands."""
    units = set(bg.python_units())
    globbed = {
        p.relative_to(repo_root(__file__)).as_posix()
        for p in (repo_root(__file__) / "src").rglob("bench_*.py")
    }
    assert units == globbed
    assert all(Path(u).name.startswith("bench_") for u in units)


def test_jm_bench_pattern_is_read_and_matches_a_known_bench() -> None:
    """`_PYTHON_BENCH_FILES` is a private jm name. A rename fails this module
    at import (loud), and a changed pattern that stops matching a known bench
    file goes red here, not as an empty Python inventory."""
    import fnmatch

    pats = bg._jm_python_patterns()
    assert pats, "jm's bench-file pattern is empty"
    assert any(fnmatch.fnmatch("bench_wfm_reader.py", q) for q in pats)


def test_the_non_core_c_targets_are_exactly_the_declared_exclusions() -> None:
    """A bench target that is not `bench_<c>_core` is either the stream
    target (declared in NOT_IN_FULL_PASS, with its reason) or a new target the
    inventory does not know: that one must fail here, not vanish."""
    from doppler.tests._repo import repo_root as rr

    sys.path.insert(0, str(SCRIPTS))
    try:
        import check_bench_coverage as cbc
    finally:
        sys.path.pop(0)
    others = {
        t[len("bench_") :]
        for t in cbc.cmake_targets()
        if t.startswith("bench_") and not t.endswith("_core")
    }
    assert others == set(bg.NOT_IN_FULL_PASS)
    assert rr(__file__).exists()


def test_a_recorded_row_no_unit_owns_is_reported_unowned(
    tmp_path: Path,
) -> None:
    snap = tmp_path / "snap"
    snap.mkdir()
    (snap / "portable.json").write_text(
        json.dumps({"benchmarks": [{"name": "bench_nope::test_x"}]}),
        encoding="utf-8",
    )
    counts, total, unowned = bal.row_counts(snap, set(), set())
    assert (counts, total, unowned) == ({}, 1, ["py:nope::test_x"])


# -- #3766: each suite's share of a group, counted without a timing record --


def _counted() -> dict:
    doc = _good()
    doc["group"]["box-a"].update(rows=5, rows_c=3)
    doc["group"]["box-b"].update(rows=2, rows_c=1)
    return doc


ROWS_C = ["c:arith::a", "c:arith::b", "c:wfm_reader::r", "c:correlator::x"]
ROWS_PY = ["py:wfm_reader::t1", "py:wfm_reader::t2", "py:x::t"]


def test_each_suites_share_of_a_group_is_held_alone() -> None:
    """rows_c is a group's C rows and rows - rows_c its Python rows, so the
    C leg and the Python leg of a pull request each check their own."""
    doc = _counted()
    assert bg.count_problems(doc, "c", ROWS_C) == []
    assert bg.count_problems(doc, "python", ROWS_PY) == []
    bad = bg.count_problems(doc, "c", [*ROWS_C, "c:arith::new"])
    assert bad == [
        "group box-a holds 4 c rows; groups.toml says 3. Rewrite the "
        f"counts: {bg.ROWS_FIX}"
    ]
    bad = bg.count_problems(doc, "python", ROWS_PY[:-1])
    assert len(bad) == 1 and "group box-b holds 0 python rows" in bad[0]


def test_a_row_recorded_twice_counts_twice_as_the_balancer_counts_it() -> None:
    doc = _counted()
    doc["group"]["box-a"].update(rows=6, rows_c=4)
    assert bg.count_problems(doc, "c", [*ROWS_C, "c:arith::a"]) == []


def test_a_listing_rewrites_rows_and_rows_c_and_keeps_wall_s(
    tmp_path: Path,
) -> None:
    """The counts come from the two suites' untimed rows files, so a pull
    request that adds rows rewrites them itself (#3766)."""
    c_file = tmp_path / "c.json"
    py_file = tmp_path / "py.json"
    c_file.write_text(
        json.dumps(
            {
                "suite": "c",
                "benches": [
                    dict(zip(("component", "name"), r[2:].split("::")))
                    for r in ROWS_C
                ],
            }
        ),
        "utf-8",
    )
    py_file.write_text(
        json.dumps(
            {
                "suite": "python",
                "benches": [
                    {
                        "name": r.split("::")[1],
                        "fullname": f"src/bench_{r[3:].split('::')[0]}.py::t",
                    }
                    for r in ROWS_PY
                ],
            }
        ),
        "utf-8",
    )
    doc = _good()
    for g in doc["group"].values():
        g["wall_s"] = 7.0
    rows, total, unowned = bal.listed_counts([c_file, py_file], C, PY)
    out = bal.recount(doc, rows, total, unowned)
    assert out["group"]["box-a"]["rows"] == 5
    assert out["group"]["box-a"]["rows_c"] == 3
    assert out["group"]["box-b"]["rows"] == 2
    assert out["group"]["box-b"]["rows_c"] == 1
    assert out["group"]["box-a"]["wall_s"] == 7.0
    assert bg.count_problems(out, "c", ROWS_C) == []
    assert bg.count_problems(out, "python", ROWS_PY) == []
    with pytest.raises(SystemExit, match="no python rows file"):
        bal.listed_counts([c_file], C, PY)


def test_a_narrowed_listing_is_refused() -> None:
    """A rows file from a narrowed run (TEST_PATHS=) names only some units;
    counting it would rewrite every group short at exit 0, so a grouped
    unit with no listed row refuses the rewrite and names it."""
    doc = _good()
    rows = {u: 1 for g in doc["group"].values() for u in g["c"] + g["py"]}
    dropped = sorted(rows)[0]
    del rows[dropped]
    with pytest.raises(SystemExit, match=f"first: {dropped}.*not a full one"):
        bal.recount(doc, rows, sum(rows.values()), [])
    rows[dropped] = 1
    out = bal.recount(doc, rows, sum(rows.values()), [])
    assert "rows_listed_at" not in out["meta"]


def test_the_committed_groups_carry_both_counts() -> None:
    """Every group in benchmarks/groups.toml has rows and rows_c, so both
    pull request legs have a count to hold."""
    doc = bg.load()
    assert doc["group"]
    for name, g in doc["group"].items():
        assert bg.suite_count(g, "c") is not None, name
        assert 0 <= g["rows_c"] <= g["rows"], name


STUB = """\
import json, os, sys
argv = sys.argv[2:]  # after the script and the `bench` word
with open(os.environ["STUB_ARGV"], "a") as f:
    f.write(json.dumps(argv) + "\\n")
# jm keeps the last --tag it is given, so the stub does too.
tag = argv[max(i for i, t in enumerate(argv[:-1]) if t == "--tag") + 1]
rows = json.load(open(os.environ["STUB_ROWS"], encoding="utf-8"))
hist = os.environ["STUB_HISTORY"]
c = [{"name": r["name"], "stats": {"min": 1e-6}}
     for r in rows if r["suite"] == "c"]
py = [{"name": r["name"], "stats": {"min": 1e-6}}
      for r in rows if r["suite"] == "py"]
if c:
    out = os.path.join(hist, tag + "-c.json")
    json.dump({"benchmarks": c}, open(out, "w"))
if py:
    out = os.path.join(hist, tag + ".json")
    json.dump({"benchmarks": py}, open(out, "w"))
"""


@pytest.fixture
def stub(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    """A fake `jm bench`: records each call's argv, writes the rows given.

    The stub is a Python file run by this interpreter, so it works on every
    platform the suite runs on (a sh stub would not run on Windows, #3659).
    """
    hist = tmp_path / "history"
    hist.mkdir()
    script = tmp_path / "stub_jm.py"
    script.write_text(STUB, encoding="utf-8")
    calls = tmp_path / "calls.jsonl"
    rows_file = tmp_path / "rows.json"
    monkeypatch.setattr(sel, "HISTORY", hist)
    monkeypatch.setattr(sel.bg, "c_units", lambda *a, **k: sorted(C))
    monkeypatch.setattr(sel.bg, "python_units", lambda *a, **k: sorted(PY))
    monkeypatch.setenv("BENCH_JM", f"{sys.executable} {script}")
    monkeypatch.setenv("STUB_HISTORY", str(hist))
    monkeypatch.setenv("STUB_ARGV", str(calls))
    monkeypatch.setenv("STUB_ROWS", str(rows_file))

    def arrange(rows: list[dict], doc: dict) -> None:
        rows_file.write_text(json.dumps(rows), encoding="utf-8")
        monkeypatch.setattr(sel.bg, "load", lambda *a, **k: doc)

    def seen() -> list[list[str]]:
        if not calls.exists():
            return []
        return [
            json.loads(x)
            for x in calls.read_text(encoding="utf-8").splitlines()
        ]

    return arrange, seen


def _gdoc(rows: int, c=(), py=()) -> dict:
    return {
        "group": {
            "g": {
                "machine": "box-a",
                "exclusive": False,
                "c": list(c),
                "py": list(py),
                "rows": rows,
            }
        }
    }


WFM = [
    {"suite": "c", "name": "wfm_reader::a"},
    {"suite": "c", "name": "wfm_reader::b"},
    {"suite": "c", "name": "arith::z"},
]


def test_a_c_only_group_is_one_jm_call_and_reports_its_rows(
    stub, capsys: pytest.CaptureFixture
) -> None:
    arrange, seen = stub
    arrange(WFM, _gdoc(2, c=["wfm_reader"]))
    assert sel.main(["--group", "g"]) == 0
    calls = seen()
    assert len(calls) == 1
    assert calls[0][:2] == ["--c-only", "wfm_reader"]
    assert "2 rows reported for GROUP=g" in capsys.readouterr().out


def test_a_mixed_group_is_one_jm_call_with_positional_components(
    stub, capsys: pytest.CaptureFixture
) -> None:
    arrange, seen = stub
    rows = [*WFM[:2], {"suite": "py", "name": "bench_x::t"}]
    arrange(
        rows,
        _gdoc(3, c=["wfm_reader"], py=["src/doppler/x/benchmarks/bench_x.py"]),
    )
    assert sel.main(["--group", "g"]) == 0
    calls = seen()
    assert len(calls) == 1, "a mixed selection is one jm run, not two"
    assert calls[0][0] == "wfm_reader"
    assert "--python-only" not in calls[0]
    assert "3 rows reported for GROUP=g" in capsys.readouterr().out


def test_a_count_mismatch_exits_1_and_names_the_regenerate_command(
    stub, capsys: pytest.CaptureFixture
) -> None:
    arrange, _seen = stub
    arrange(WFM, _gdoc(5, c=["wfm_reader"]))
    assert sel.main(["--group", "g"]) == 1
    out = capsys.readouterr().out
    assert "produced 2 rows; groups.toml says 5" in out
    assert "Regenerate: make bench-groups" in out


def test_a_row_reports_exactly_one_row(
    stub, capsys: pytest.CaptureFixture
) -> None:
    arrange, _seen = stub
    arrange(WFM, {"group": {}})
    assert sel.main(["--row", "c:wfm_reader::a"]) == 0
    assert "1 rows reported for ROW=c:wfm_reader::a" in (
        capsys.readouterr().out
    )


def test_a_row_that_produces_none_exits_1(
    stub, capsys: pytest.CaptureFixture
) -> None:
    arrange, _seen = stub
    arrange(WFM, {"group": {}})
    assert sel.main(["--row", "c:wfm_reader::missing"]) == 1
    assert "produced 0 rows, expected exactly 1" in capsys.readouterr().out


def test_an_empty_group_runs_nothing_and_exits_2(
    stub, capsys: pytest.CaptureFixture
) -> None:
    """A group that selects no rows never reaches jm.

    Failing case: with no positional filter jm runs the whole suite, and
    that exits 0 as a measurement of one group. Sabotage: drop the guard in
    `run` and the stub records a jm call and the exit is 0, so this goes red.
    """
    arrange, seen = stub
    arrange(WFM, _gdoc(0))
    assert sel.main(["--group", "g"]) == 2
    assert seen() == []
    assert "selects no rows" in capsys.readouterr().out


def test_an_unknown_group_exits_2_and_lists_the_groups(
    stub, capsys: pytest.CaptureFixture
) -> None:
    arrange, seen = stub
    arrange(WFM, _gdoc(2, c=["wfm_reader"]))
    assert sel.main(["--group", "nope"]) == 2
    assert "no group 'nope'. Groups: g" in capsys.readouterr().out
    assert seen() == []


def test_jm_args_one_argv_per_kind() -> None:
    assert sel.jm_args(["wfm_reader"], []) == ["--c-only", "wfm_reader"]
    assert sel.jm_args([], ["src/x/bench_y.py"]) == ["src/x/bench_y.py"]
    assert sel.jm_args(["wfm_reader"], ["src/x/bench_y.py"]) == [
        "wfm_reader",
        "src/x/bench_y.py",
    ]


def test_a_python_selection_never_passes_the_whole_pass_flag() -> None:
    """The file filter replaces the whole pass: no selection passes
    `--python-only`, so a Python group cannot silently run the suite."""
    assert "--python-only" not in sel.jm_args([], ["src/x/bench_y.py"])
    assert "--python-only" not in sel.jm_args(["c1"], ["src/x/bench_y.py"])


def test_is_python_only_reads_files_and_skips_value_flags() -> None:
    assert sel.is_python_only(["--python-only"])
    assert sel.is_python_only(["src/x/bench_y.py"])
    assert sel.is_python_only(["--tag", "wfm_reader", "src/x/bench_y.py"])
    assert not sel.is_python_only(["wfm_reader", "src/x/bench_y.py"])
    assert not sel.is_python_only(["--c-only", "src/x/bench_y.py"])
    assert not sel.is_python_only(["wfm_reader"])
    assert not sel.is_python_only([])


def test_every_committed_group_yields_bench_args_for_bench_ab() -> None:
    doc = bg.load()
    assert doc["group"], "groups.toml has no groups to check"
    for name, g in doc["group"].items():
        got = sel.jm_args_for(argparse.Namespace(group=name, row=""))
        assert got, f"group {name} yields no BENCH_ARGS: bench-ab refuses it"
        c, py = list(g.get("c", [])), list(g.get("py", []))
        if c and py:
            want = [*c, *py]
        elif c:
            want = ["--c-only", *c]
        else:
            want = py
        assert got == want, f"group {name} argv is wrong"


def test_a_duplicate_bench_basename_is_refused_by_name(tmp_path: Path) -> None:
    body = "def test_bench_x(benchmark):\n    benchmark(len, [])\n"
    for pkg in ("a", "b"):
        d = tmp_path / "src" / pkg / "benchmarks"
        d.mkdir(parents=True)
        (d / "bench_dup.py").write_text(body, encoding="utf-8")
    with pytest.raises(SystemExit) as exc:
        bg.python_units(tmp_path)
    assert "bench_dup.py" in str(exc.value)
    assert "rename one" in str(exc.value)


def test_a_unique_bench_basename_passes(tmp_path: Path) -> None:
    d = tmp_path / "src" / "a" / "benchmarks"
    d.mkdir(parents=True)
    (d / "bench_dup.py").write_text(
        "def test_bench_x(benchmark):\n    benchmark(len, [])\n",
        encoding="utf-8",
    )
    assert bg.python_units(tmp_path) == ["src/a/benchmarks/bench_dup.py"]


def test_assign_refuses_a_pinned_unit_and_leaves_the_file(
    tmp_path: Path, capsys: pytest.CaptureFixture
) -> None:
    copy = tmp_path / "groups.toml"
    copy.write_bytes(bg.GROUPS.read_bytes())
    assert (
        bal.main(["--assign", "wfm_reader", "box-b", "--out", str(copy)]) == 2
    )
    assert "pinned to box-a" in capsys.readouterr().out
    assert copy.read_bytes() == bg.GROUPS.read_bytes()


def test_assign_keeps_the_pin_reasons_as_comments(tmp_path: Path) -> None:
    copy = tmp_path / "groups.toml"
    copy.write_bytes(bg.GROUPS.read_bytes())
    assert bal.main(["--assign", "arith", "box-b", "--out", str(copy)]) == 0
    text = copy.read_text(encoding="utf-8")
    assert "# Pinned by benchmarks/group_pins.toml:" in text
    assert "#   wfm_reader:" in text
    assert "arith" in tomllib.loads(text)["group"]["box-b"]["c"]


def test_a_group_run_writes_under_the_tag_its_caller_passed(
    stub, capsys: pytest.CaptureFixture
) -> None:
    """Failing case: bench-interleaved names each pass (`--tag pass1`) and
    the GROUP run reads the snapshot under that name. The caller's tag is the
    only one bench_select gives jm, so jm writes the snapshot under pass1 and
    bench_select reads pass1. Sabotage: make bench_select read the generated
    `select-*` tag, while jm still gets the caller's `--tag` last. jm writes
    pass1, the run reads select-*, which finds nothing, so rc is 1 with
    "produced 0 rows", and this goes red."""
    arrange, seen = stub
    arrange(WFM, _gdoc(2, c=["wfm_reader"]))
    assert sel.main(["--group", "g", "--", "--tag", "pass1"]) == 0
    (argv,) = seen()
    assert argv.count("--tag") == 1
    assert argv[argv.index("--tag") + 1] == "pass1"
    assert "produced 0 rows" not in capsys.readouterr().out


def test_a_caller_tag_is_not_doubled_with_a_generated_one(stub) -> None:
    """Failing case: the caller's `--tag` is the only one jm receives; a
    second generated `select-*` tag would mean jm writes under a name the
    launcher never reads. Sabotage: append the generated tag after the
    caller's, and the count of `--tag` is 2, so this goes red."""
    arrange, seen = stub
    arrange(WFM, _gdoc(2, c=["wfm_reader"]))
    sel.main(["--group", "g", "--", "--tag", "pass2"])
    (argv,) = seen()
    assert [t for t in argv if t.startswith("select-")] == []


def test_a_tag_given_twice_is_read_as_jm_reads_it(
    stub, capsys: pytest.CaptureFixture
) -> None:
    """Failing case: the caller passes `--tag first --tag pass2`. jm keeps the
    last `--tag` (the stub does too), so the snapshot is under pass2, and
    bench_select must read pass2 too. Sabotage: make caller_tag keep the first
    value, and bench_select reads `first`, finds nothing, rc is 1, so this
    goes red."""
    arrange, _seen = stub
    arrange(WFM, _gdoc(2, c=["wfm_reader"]))
    assert (
        sel.main(["--group", "g", "--", "--tag", "first", "--tag", "pass2"])
        == 0
    )
    assert "produced 0 rows" not in capsys.readouterr().out


# --- the refresh mode: KEEP=1 keeps membership and recomputes the generated
# fields (rows, wall_s, [meta]). Each refusal below is its own failing case;
# sabotage is noted on the test that proves it.

PY_WFM = "src/doppler/wfm/benchmarks/bench_wfm_reader.py"
PY_X = "src/doppler/x/benchmarks/bench_x.py"


def _timed(secs: dict[str, float]) -> dict:
    """A one-pass timing record: a unit's seconds, keyed as the record keys
    them (`bench_<comp>_core` for C, the file's basename for Python)."""
    c_bins = {f"bench_{u}_core": v for u, v in secs.items() if u in C}
    py_files = {Path(u).name: v for u, v in secs.items() if u in PY}
    return {
        "commit": "913fd8037",
        "passes": [{"c_binaries_s": c_bins, "py_files_s": py_files}],
    }


ROWS = {"arith": 2, "wfm_reader": 3, "correlator": 5, PY_WFM: 1, PY_X: 1}
COST = {
    "arith": 1.0,
    "wfm_reader": 1.0,
    "correlator": 500.0,
    PY_WFM: 1.0,
    PY_X: 1.0,
}


def test_keep_keeps_membership_under_very_different_costs() -> None:
    """Membership is the committed one whatever the costs say. Sabotage: make
    refresh re-pack with bal.pack (LPT) instead of keeping the groups, and
    the membership assertions go red; the regenerate check below shows LPT
    would move units under these same costs."""
    doc = _good()
    before = copy.deepcopy(doc["group"])
    regen = bal.pack(COST, ["box-a", "box-b"], {}, set())
    assert regen != {
        m: sorted(g.get("c", []) + g.get("py", [])) for m, g in before.items()
    }, "the costs must be ones a regenerate would move, or the test is idle"
    out = bal.refresh(
        doc, _timed(COST), C, PY, ROWS, 12, [], {"source_commit": "913fd8037"}
    )
    for name, g in before.items():
        assert out["group"][name]["c"] == g["c"], name
        assert out["group"][name]["py"] == g["py"], name
    assert out["group"]["box-b"]["rows"] == 6
    assert out["group"]["box-b"]["wall_s"] == 501.0
    assert out["group"]["box-a"]["rows"] == 6
    assert out["meta"]["source_commit"] == "913fd8037"


def test_keep_refuses_a_tree_unit_in_no_group_naming_the_assign_command() -> (
    None
):
    """Failing case: `correlator` is in the tree and in no group. Sabotage:
    drop the `absent` check and the refresh writes rows for the rest and
    passes, so this goes red. The refusal also changes nothing: `rows` is
    never written to the document."""
    doc = _good()
    doc["group"]["box-b"]["c"] = []
    with pytest.raises(SystemExit, match="in no group") as e:
        bal.refresh(doc, _timed(COST), C, PY, ROWS, 12, [], {})
    assert "make bench-groups-assign UNIT=correlator" in str(e.value)
    assert "rows" not in doc["group"]["box-a"]


def test_keep_refuses_a_listed_unit_the_tree_no_longer_has() -> None:
    """Failing case: a group lists `ghost`, which the tree does not have.
    Sabotage: drop the `stale` check and the refresh passes with a unit
    that counts toward nothing, so this goes red."""
    doc = _good()
    doc["group"]["box-a"]["c"].append("ghost")
    with pytest.raises(SystemExit, match="no longer has"):
        bal.refresh(doc, _timed(COST), C, PY, ROWS, 12, [], {})


def test_keep_refuses_a_recorded_row_no_unit_owns() -> None:
    """Failing case: the snapshots hold a row `row_x` no unit owns. Sabotage:
    drop the `unowned` check and the refresh writes counts that leave the
    row out of the published set, so this goes red."""
    with pytest.raises(SystemExit, match="no owning unit"):
        bal.refresh(_good(), _timed(COST), C, PY, ROWS, 13, ["row_x"], {})


def test_keep_refuses_a_unit_the_record_never_timed() -> None:
    """Failing case: the record has no time for `correlator`. Sabotage: drop
    the `missing` check and the refresh writes a wall_s with the unit left
    out, so this goes red."""
    rec = _timed({u: v for u, v in COST.items() if u != "correlator"})
    with pytest.raises(SystemExit, match="no measured time in the record"):
        bal.refresh(_good(), rec, C, PY, ROWS, 12, [], {})


def test_keep_refuses_a_unit_in_two_groups() -> None:
    """Failing case: `correlator` is in both box-a and box-b. Sabotage: drop
    the `twice` check and no refusal is raised, so this goes red."""
    doc = _good()
    doc["group"]["box-a"]["c"].append("correlator")
    with pytest.raises(SystemExit, match="two groups"):
        bal.refresh(doc, _timed(COST), C, PY, ROWS, 12, [], {})


def test_keep_refuses_rows_that_leave_a_row_out() -> None:
    """Failing case: the groups hold 11 rows and the full pass recorded 12.
    Sabotage: drop the total check and the refresh passes, so this goes
    red."""
    with pytest.raises(SystemExit, match="would leave the published set"):
        bal.refresh(_good(), _timed(COST), C, PY, ROWS, 13, [], {})

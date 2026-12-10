"""bench-ab judges only the rows of its GROUP= or ROW= selection (#3663).

A group's Python pass runs whole files: jm's file filter
(just-buildit/just-makeit#3047) selects files, not rows, so the passes can
return rows the group does not own.
Before #3663 bench-ab compared all of them and printed the rows the group does
not own. These tests hold the cut to the selection, and refuse the two ways a
selection could read as a pass: CONFIRM= from a different selection, and a
selection that judged no row.
"""

from __future__ import annotations

import importlib.util
import sys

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


ab = _load("bench_ab")

C_ALL = {"wfm_reader", "arith"}
PY_FILE = "src/doppler/x/benchmarks/bench_x.py"
PY_ALL = {PY_FILE}
GROUP = {"wfm_reader", PY_FILE}


def _snap(*rows: tuple[str, float]) -> dict:
    return {
        "benchmarks": [
            {"name": name, "stats": {"min": value}} for name, value in rows
        ]
    }


def _samples() -> dict:
    """Three passes per side. A measures `arith::z`; B does not, so it is a
    MISSING row when judged. Both sides measure the group's own rows.
    """
    c_a = [_snap(("wfm_reader::a", 1.0), ("arith::z", 2.0)) for _ in range(3)]
    c_b = [_snap(("wfm_reader::a", 1.0)) for _ in range(3)]
    py = [
        _snap(("bench_x::t", 3.0), ("bench_other::u", 4.0)) for _ in range(3)
    ]
    return {"A": {"c": c_a, "py": py}, "B": {"c": c_b, "py": py}}


def test_a_mixed_group_pass_is_judged_on_its_own_rows_only() -> None:
    """The failing case: without the cut, A's `arith::z` is judged and fails
    as MISSING from B, and `bench_other::u` is judged too; with the cut
    neither is, and the group's own rows still are."""
    samples = _samples()
    whole, _ = ab.judge(samples, {})
    assert "c:arith::z" in ab.failures(whole)
    assert "py:other::u" in whole

    cut = ab.select_samples(samples, GROUP, {}, C_ALL, PY_ALL)
    judged, problems = ab.judge(cut, {})
    assert problems == []
    assert "c:arith::z" not in judged
    assert "py:other::u" not in judged
    assert {"c:wfm_reader::a", "py:x::t"} <= set(judged)
    assert ab.failures(judged) == []


def test_a_selection_that_judges_no_row_is_an_error() -> None:
    """An empty selection after the cut must not read as a pass with zero
    rows: `empty_selection` names the selection and refuses."""
    samples = _samples()
    cut = ab.select_samples(samples, {"nowhere"}, {}, C_ALL, PY_ALL)
    judged, _ = ab.judge(cut, {})
    assert len(judged) == 0
    message = ab.empty_selection("GROUP=nowhere", len(judged))
    assert message is not None
    assert "GROUP=nowhere judged no row" in message


def test_confirm_refuses_a_first_run_of_another_selection() -> None:
    """The failing case: a first run of GROUP=box-c is not evidence about
    GROUP=box-a, even at the same commits and build."""
    prior = {
        "a": "x",
        "b": "y",
        "build": "portable",
        "selection": {"group": "box-c", "row": ""},
    }
    box_a = ("x", "y", "portable", {"group": "box-a", "row": ""}, "sequential")
    box_c = ("x", "y", "portable", {"group": "box-c", "row": ""}, "sequential")
    assert not ab.same_run(prior, box_a)
    assert ab.same_run(prior, box_c)


def test_confirm_refuses_a_whole_suite_first_run_for_a_selection() -> None:
    """A JSON written before selections existed was a whole-suite run; it
    cannot confirm a row of a group."""
    prior = {"a": "x", "b": "y", "build": "portable"}
    assert ab.same_run(
        prior, ("x", "y", "portable", {"group": "", "row": ""}, "sequential")
    )
    assert not ab.same_run(
        prior,
        ("x", "y", "portable", {"group": "box-c", "row": ""}, "sequential"),
    )


def test_confirm_refuses_a_first_run_of_the_other_mode() -> None:
    """The failing case: a sequential first run is not evidence about a
    parallel rerun of the same pair, build and selection (a min over passes
    against a median of paired ratios). Mode is part of the one key."""
    sel = {"group": "box-c", "row": ""}
    prior = {
        "a": "x",
        "b": "y",
        "build": "portable",
        "selection": sel,
        "mode": "sequential",
    }
    assert not ab.same_run(prior, ("x", "y", "portable", sel, "parallel"))
    assert ab.same_run(prior, ("x", "y", "portable", sel, "sequential"))
    # A JSON from before the mode existed was a sequential run.
    del prior["mode"]
    assert not ab.same_run(prior, ("x", "y", "portable", sel, "parallel"))
    assert ab.same_run(prior, ("x", "y", "portable", sel, "sequential"))


def test_the_selection_is_read_from_the_group_table() -> None:
    """bench-ab reads the same units as `make bench`: `bench_select`'s
    `selection_keep`, not a second reading of groups.toml."""
    sel = _load("bench_select")
    doc = {
        "group": {
            "g": {"c": ["wfm_reader"], "py": [PY_FILE], "machine": "box-a"}
        }
    }
    keep, label = sel.selection_keep("g", "", doc)
    assert keep == {"wfm_reader", PY_FILE}
    assert label == "GROUP=g"


def test_a_row_selection_judges_its_row_not_the_sibling_of_its_unit() -> None:
    """The failing case: `wfm_reader` runs both rows, and only `blue seek` is
    named. The sibling `csv seek` is MISSING on B, so judged it fails the
    run; the ROW selection must judge `blue seek` alone and pass."""
    a = [
        _snap(("wfm_reader::blue seek", 1.0), ("wfm_reader::csv seek", 2.0))
        for _ in range(3)
    ]
    b = [_snap(("wfm_reader::blue seek", 1.0)) for _ in range(3)]
    samples = {"A": {"c": a, "py": []}, "B": {"c": b, "py": []}}
    whole, _ = ab.judge(samples, {})
    assert "c:wfm_reader::csv seek" in ab.failures(whole)

    cut = ab.select_samples(
        samples,
        {"wfm_reader"},
        {},
        {"wfm_reader"},
        set(),
        row="c:wfm_reader::blue seek",
    )
    judged, problems = ab.judge(cut, {})
    assert problems == []
    assert set(judged) == {"c:wfm_reader::blue seek"}
    assert ab.failures(judged) == []


def test_a_row_under_a_renamed_family_matches_its_new_name() -> None:
    """A row A measured under the old family matches the row the table names
    now: the predicate reads canonical ids on both sides."""
    sel = _load("bench_select")
    renames = {"c:old": "c:wfm_reader"}
    assert sel.owns(
        "c:old::a",
        {"wfm_reader"},
        "c:wfm_reader::a",
        {"wfm_reader"},
        set(),
        renames,
    )
    assert not sel.owns(
        "c:old::b",
        {"wfm_reader"},
        "c:wfm_reader::a",
        {"wfm_reader"},
        set(),
        renames,
    )

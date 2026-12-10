"""`make bench-levels` names the rows whose per-start minimums split in two.

A row flagged on a fixed sample of starts is the failing case of the report,
and each case here is one decision the report makes: a level is a cluster
sorted and split on a gap above 5 percent; a level counts only with two or
more starts in it, so one interrupted start is an outlier that flags nothing;
two levels of two or more starts flag the row, and a row on one level does
not. The sample is fixed, so nothing is measured: the test holds the
clustering, and the binary run path is covered by the report itself.
"""

from __future__ import annotations

import doctest
import importlib.util
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

SCRIPTS = repo_root(__file__) / "scripts"


def _load() -> ModuleType:
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            "bench_levels", SCRIPTS / "bench_levels.py"
        )
        assert spec and spec.loader
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    finally:
        sys.path.remove(str(SCRIPTS))


def test_starts_on_one_level_are_one_level() -> None:
    """Jitter well inside the 5 percent gap is one level, not two."""
    lv = _load()
    values = [1.000 + 0.001 * (i % 7) for i in range(30)]
    assert lv.levels(values) == [30]
    assert lv.flagged({"row": values}) == {}


def test_two_levels_of_two_or_more_flag_the_row() -> None:
    """Fifteen starts at one floor and fifteen at another, 20 percent up: the
    row answers at two levels and is flagged with both sizes."""
    lv = _load()
    values = [1.0] * 15 + [1.2] * 15
    assert lv.levels(values) == [15, 15]
    assert lv.flagged({"row": values}) == {"row": [15, 15]}


def test_one_interrupted_start_is_an_outlier_not_a_level() -> None:
    """A single start far above the others is a cluster of one: it does not
    count, and the row is not flagged."""
    lv = _load()
    values = [1.0] * 29 + [1.5]
    assert lv.levels(values) == [29]
    assert lv.flagged({"row": values}) == {}


def test_two_starts_each_side_is_enough_to_flag() -> None:
    """The threshold is two, not three: the smaller level must hold two
    starts, so the smallest split that flags is 2 and 2."""
    lv = _load()
    assert lv.levels([1.0, 1.0, 2.0, 2.0]) == [2, 2]
    assert lv.flagged({"row": [1.0, 1.0, 2.0, 2.0]}) == {"row": [2, 2]}


def test_a_single_start_on_each_side_does_not_flag() -> None:
    """One start at each floor is two clusters of one: neither is a level, so
    two starts that disagree alone flag nothing."""
    lv = _load()
    assert lv.flagged({"row": [1.0, 2.0]}) == {}


def test_a_gap_of_four_percent_is_one_level() -> None:
    """Just under the 5 percent gap does not split a row."""
    lv = _load()
    values = [1.0] * 10 + [1.04] * 10
    assert lv.levels(values) == [20]


def test_a_gap_of_six_percent_is_two_levels() -> None:
    """Just over the gap splits it."""
    lv = _load()
    values = [1.0] * 10 + [1.06] * 10
    assert lv.levels(values) == [10, 10]


def test_zero_and_missing_minimums_are_not_starts() -> None:
    """A non-positive minimum is no measurement and cannot form a level."""
    lv = _load()
    assert lv.levels([0.0, 0.0, 1.0, 1.0]) == [2]
    assert lv.levels([]) == []


def test_a_row_under_a_microsecond_is_split_into_its_own_table() -> None:
    """A row whose lowest start minimum is below a microsecond is reported
    apart from the rest: at that scale the gap is inside the run-to-run
    noise, so the same split reads differently. Both are flagged, and only
    the placement differs."""
    lv = _load()
    fast = [0.27e-6] * 10 + [0.31e-6] * 10
    slow = [9.78e-6] * 10 + [12.99e-6] * 10
    values = {"fast_row": fast, "slow_row": slow}
    hits = sorted(lv.flagged(values))
    assert hits == ["fast_row", "slow_row"]
    assert lv.split_fast(hits, values) == (["slow_row"], ["fast_row"])


def test_the_report_gives_each_level_its_range_and_count() -> None:
    """The line for a flagged row reads as the level values, in microseconds,
    so it can be set against a published number: two levels, each with its
    span and its start count."""
    lv = _load()
    values = {"interleaver::bit-1x8k": [9.78e-6] * 2 + [12.99e-6] * 3}
    text = lv.render(values, starts=5)
    assert "9.78-9.78 x2 | 13.0-13.0 x3" in text
    assert "Flagged rows at a microsecond or more (1):" in text
    assert "Flagged rows under a microsecond (0)" in text


def test_reprint_reads_the_saved_values_and_measures_nothing(
    tmp_path,
    capsys,
) -> None:
    """A run's raw values are kept, so a change to how the tables are printed
    is a reprint, not another hours-long run: `--reprint` takes the JSON and
    prints the same tables, and never reaches the machine check."""
    import json

    lv = _load()
    raw = {
        "meta": {"variant": "portable", "starts": 5},
        "values": {"row": [9.78e-6] * 2 + [12.99e-6] * 3},
    }
    path = tmp_path / "levels.json"
    path.write_text(json.dumps(raw), encoding="utf-8")
    assert lv.main(["--reprint", str(path)]) == 0
    assert "9.78-9.78 x2 | 13.0-13.0 x3" in capsys.readouterr().out


def test_two_sub_microsecond_levels_stay_distinct_in_the_report() -> None:
    """Under a microsecond the two levels can differ only past the second
    decimal of a microsecond (21 ns and 24 ns, as the v0.87.0 rows sit at
    10 and 20 ns). Printed to two decimals both would read 0.02, so each bound
    keeps three significant figures."""
    lv = _load()
    values = {"specan::retune": [21e-9] * 15 + [24e-9] * 15}
    text = lv.render(values, starts=30)
    assert "0.0210-0.0210 x15 | 0.0240-0.0240 x15" in text
    assert "0.02-0.02" not in text


def test_the_doctests_in_bench_levels(monkeypatch) -> None:
    """Every `>>>` example in bench_levels runs and passes.

    The by-path copy is registered as `sys.modules["bench_levels"]` for the
    run only: doctest keeps a function only when `inspect.getmodule` finds
    the module under test by name, so another copy already under that name
    would make the run report `attempted=0` and pass. The floor is the 11
    examples the module has today; a dropped docstring fails it.
    """
    lv = _load()
    monkeypatch.setitem(sys.modules, "bench_levels", lv)
    result = doctest.testmod(lv)
    assert result.attempted >= 11
    assert result.failed == 0


# ── The committed table and its gate (`make lint`, bench-coverage-check) ──
#
# The raw files are the record and levels.toml is their regeneration. These
# tests read the record and never measure; the sabotage cases copy the tree
# to a scratch directory and damage one thing, so each failure is shown.


def _committed():
    lv = _load()
    return lv, lv.RAW_DIR, lv.TOML_PATH


def test_the_committed_table_is_the_regeneration_of_its_record() -> None:
    """The gate on the tree as committed: the raw files name their commits and
    levels.toml is byte-for-byte their regeneration."""
    lv, raw, toml = _committed()
    assert lv.check(raw, toml) == []


def test_the_migrated_counts_are_20_of_672_and_26_of_672() -> None:
    """The counts #3649 printed are asserted on the migrated record, so the
    move into the tree cannot change the answer: the portable build flags 20
    of its 672 rows and the native build 26. The failing case is a count that
    drifts, which this test would report."""
    lv, raw, _ = _committed()
    docs = lv.load_raw(raw)
    for variant, want in (("portable", 20), ("native", 26)):
        values = docs[variant][0]["values"]
        assert len(values) == 672
        assert len(lv.flagged(values)) == want


def _copy_tree(tmp_path):
    """A scratch copy of the raw directory and levels.toml to damage."""
    import shutil

    lv, raw, toml = _committed()
    raw_dst = tmp_path / "raw"
    shutil.copytree(raw, raw_dst)
    toml_dst = tmp_path / "levels.toml"
    shutil.copy(toml, toml_dst)
    return lv, raw_dst, toml_dst


def test_an_edited_value_fails_the_gate(tmp_path) -> None:
    """Sabotage: one start's minimum is changed in a raw file and levels.toml
    is left as it was. The regeneration no longer matches the file, and the
    gate names levels.toml."""
    import json

    lv, raw_dst, toml_dst = _copy_tree(tmp_path)
    path = raw_dst / "portable.json"
    doc = json.loads(path.read_text(encoding="utf-8"))
    name = next(iter(doc["values"]))
    doc["values"][name][0] *= 1.5
    path.write_text(json.dumps(doc, indent=1), encoding="utf-8")
    problems = lv.check(str(raw_dst), str(toml_dst))
    assert problems, "an edited value must fail the gate"
    assert any("levels.toml" in p for p in problems)


def test_a_deleted_commit_fails_the_gate(tmp_path) -> None:
    """Sabotage: the meta commit is removed from one raw file. Nothing names
    the commit measured, so the gate fails on that file by name."""
    import json

    lv, raw_dst, toml_dst = _copy_tree(tmp_path)
    path = raw_dst / "native.json"
    doc = json.loads(path.read_text(encoding="utf-8"))
    del doc["meta"]["commit"]
    path.write_text(json.dumps(doc, indent=1), encoding="utf-8")
    problems = lv.check(str(raw_dst), str(toml_dst))
    assert any("native.json: meta.commit" in p for p in problems)


def test_a_file_named_for_the_wrong_variant_fails(tmp_path) -> None:
    """Sabotage: portable.json holds the native record. The file is the
    variant's name, so a mismatch is a failure, not a silent swap."""
    import json

    lv, raw_dst, toml_dst = _copy_tree(tmp_path)
    path = raw_dst / "portable.json"
    doc = json.loads(path.read_text(encoding="utf-8"))
    doc["meta"]["variant"] = "native"
    path.write_text(json.dumps(doc, indent=1), encoding="utf-8")
    problems = lv.check(str(raw_dst), str(toml_dst))
    assert any("meta.variant" in p and "portable" in p for p in problems)


def test_the_build_cache_decides_the_variant(tmp_path) -> None:
    """A build configured with DOPPLER_NATIVE=ON is a native build; OFF or a
    build with no cache is not. The run refuses a --variant that disagrees,
    so the record cannot name a variant the build was not configured for."""
    lv = _load()
    (tmp_path / "CMakeCache.txt").write_text(
        "DOPPLER_NATIVE:BOOL=ON\n", encoding="utf-8"
    )
    assert lv.build_variant(str(tmp_path)) == "native"
    (tmp_path / "CMakeCache.txt").write_text(
        "DOPPLER_NATIVE:BOOL=OFF\n", encoding="utf-8"
    )
    assert lv.build_variant(str(tmp_path)) == "portable"
    assert lv.build_variant(str(tmp_path / "absent")) is None


def test_the_table_names_no_host(tmp_path) -> None:
    """The record identifies the machine by its CPU model and pinned cpus,
    never by hostname: the committed table must not carry one."""
    import pathlib

    _lv, _, toml = _committed()
    text = pathlib.Path(toml).read_text(encoding="utf-8")
    assert "hostname" not in text
    assert "host =" not in text


# ── What a run may write, and what its dirty check ignores ───────────────


def test_a_narrowed_or_failed_run_does_not_replace_the_record() -> None:
    """The failing cases of the rule: a run narrowed to some binaries, and a
    run that dropped starts, are partial and must not replace the committed
    raw file. Only a run with every binary and every start kept may. Without
    this, `make bench-levels VARIANT=native N=10 COMPONENTS="fir nco"` would
    overwrite the 672-row record with a two-binary one."""
    lv = _load()
    assert lv.replaces_record(["fir", "nco"], {}) is False
    assert lv.replaces_record([], {"fir": 2}) is False
    assert lv.replaces_record(["fir"], {"fir": 1}) is False
    assert lv.replaces_record([], {}) is True


def test_the_dirty_check_ignores_exactly_the_tools_own_outputs() -> None:
    """Both directions. The tool's own writes (each raw file and levels.toml)
    do not refuse the next run, which is how the second variant gets in. Any
    other tracked change still refuses it, including a raw file for a
    variant the tool does not write, and a file whose name only starts like
    an output."""
    lv = _load()
    own = (
        " M benchmarks/levels.toml\n"
        " M benchmarks/levels/raw/portable.json\n"
        " M benchmarks/levels/raw/native.json\n"
    )
    assert lv.foreign_changes(own) == []
    other = (
        " M benchmarks/levels/raw/other.json\n"
        " M benchmarks/levels.toml.bak\n"
        " M scripts/bench_levels.py\n"
        " M Makefile\n"
    )
    assert lv.foreign_changes(other) == [
        " M benchmarks/levels/raw/other.json",
        " M benchmarks/levels.toml.bak",
        " M scripts/bench_levels.py",
        " M Makefile",
    ]

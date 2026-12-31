"""The small Arm board's page is drawn from its committed measurements (#4274).

`scripts/bench_board.py page` writes a table of rates from two files: the one
the board measured and the newest published desktop set. These cases seed both
with a few made-up rows and check the arithmetic, a row the desktop set does
not have, and that ``--check`` fails for each way page and files can differ.

A 2 ms round of 1,000 samples is 0.5 MSa/s.
"""

from __future__ import annotations

import importlib.util
import json
import re
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

ROOT = repo_root()
SCRIPTS = ROOT / "scripts"
PAGE = "example-projects/board/README.md"


def _load():
    """Import `scripts/bench_board.py` by path (scripts/ is no package)."""
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            "bench_board", SCRIPTS / "bench_board.py"
        )
        assert spec and spec.loader
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    finally:
        sys.path.remove(str(SCRIPTS))


def _bench(name: str, seconds: float, unit: str = "sample") -> dict:
    return {
        "name": name,
        "stats": {"mean": seconds, "min": seconds, "iterations": 1000},
        "extra_info": {"unit": unit},
    }


def _write(path: Path, benches: list, **meta: object) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    doc = {"benchmarks": benches, "doppler_meta": meta}
    path.write_text(json.dumps(doc), encoding="utf-8")


@pytest.fixture
def board(tmp_path, monkeypatch):
    """The script, and a tree with two board rows, one of them published."""
    mod = _load()
    monkeypatch.setattr(
        mod,
        "ROWS",
        (("Filter", [("short", "fir::a"), ("new", "fir::b")]),),
    )
    _write(
        tmp_path / mod.BOARD / "portable.json",
        [_bench("fir::a", 2e-3), _bench("fir::b", 1e-4)],
        version="9.9.9",
        commit="abcdef123",
        measured_at="2030-01-02T03:04:05Z",
        compiler="cc 1",
        cpu_governor="schedutil",
        rounds=3,
    )
    for version, seconds in (("v9.9.8", 1.0), ("v9.9.10", 1e-6)):
        at = tmp_path / mod.PUBLISHED / version
        _write(at / "portable-c.json", [_bench("fir::a", seconds)])
        _write(at / "portable.json", [])
    page = tmp_path / PAGE
    page.parent.mkdir(parents=True)
    page.write_text(f"before\n\n{mod.START}\n{mod.END}\n\nafter\n", "utf-8")
    labels = tmp_path / "benchmarks" / "labels.toml"
    labels.write_text(
        '["c:fir::a"]\nname = "Short filter"\nunit = "sample"\n'
        'definition = "One."\nsamples = 1\n',
        encoding="utf-8",
    )
    return mod, tmp_path


def _cells(text: str, first: str) -> list[str]:
    line = next(x for x in text.splitlines() if x.startswith(f"| {first} "))
    return [c.strip() for c in line.strip("|").split("|")]


def test_the_table_is_the_two_files(board):
    mod, root = board
    assert mod.cmd_page(False, root) == 0
    page = (root / PAGE).read_text("utf-8")
    assert page.startswith("before\n") and page.endswith("after\n")
    # the newest release by version, not by spelling: v9.9.10
    assert _cells(page, "MSa/s") == [
        "MSa/s",
        "UNO Q, v9.9.9",
        "desktop, v9.9.10",
    ]
    assert _cells(page, "short") == ["short", "0.50", "1,000"]
    # measured here, in no published set yet
    assert _cells(page, "new") == ["new", "10.0", "\u2014"]
    # the day of the run, from the measurement: nobody types it
    assert "\nMeasured on the board on 2030-01-02:\n" in page
    every = (root / mod.BOARD / "README.md").read_text("utf-8")
    assert _cells(every, "`fir::a`")[-1] == "Short filter"
    assert "`abcdef123`" in every
    assert mod.cmd_page(True, root) == 0


def _new_measurement(mod, root):
    _write(
        root / mod.BOARD / "portable.json",
        [_bench("fir::a", 1e-3), _bench("fir::b", 1e-4)],
        version="9.9.9",
        commit="abcdef123",
        measured_at="2030-01-02T03:04:05Z",
        compiler="cc 1",
        rounds=3,
    )


def _new_release(mod, root):
    at = root / mod.PUBLISHED / "v9.9.11"
    _write(at / "portable-c.json", [_bench("fir::a", 2e-6)])


def _typed_number(mod, root):
    page = root / PAGE
    text = page.read_text("utf-8")
    assert "0.50" in text
    page.write_text(text.replace("0.50", "0.60"), encoding="utf-8")


@pytest.mark.parametrize(
    "change", [_new_measurement, _new_release, _typed_number]
)
def test_the_check_fails_when_page_and_files_differ(board, capsys, change):
    mod, root = board
    assert mod.cmd_page(False, root) == 0
    change(mod, root)
    assert mod.cmd_page(True, root) == 1
    assert "run `make bench-board-docs`" in capsys.readouterr().out
    assert mod.cmd_page(False, root) == 0
    assert mod.cmd_page(True, root) == 0


def test_a_page_without_its_markers_is_refused(board, capsys):
    mod, root = board
    (root / PAGE).write_text("no table here\n", encoding="utf-8")
    assert mod.cmd_page(False, root) == 1
    assert mod.START in capsys.readouterr().out


def test_a_row_the_board_did_not_measure_is_refused(board, monkeypatch):
    mod, root = board
    monkeypatch.setattr(mod, "ROWS", (("Filter", [("x", "fir::gone")]),))
    with pytest.raises(SystemExit, match="fir::gone"):
        mod.cmd_page(False, root)


def test_a_row_that_counts_something_else_is_refused(board):
    """The table says MSa/s once, for every row."""
    mod, root = board
    _write(
        root / mod.BOARD / "portable.json",
        [_bench("fir::a", 1e-3), _bench("fir::b", 1e-4, "bit")],
        version="9.9.9",
        commit="abcdef123",
        measured_at="2030-01-02T03:04:05Z",
        compiler="cc 1",
        rounds=3,
    )
    with pytest.raises(SystemExit, match="fir::b counts"):
        mod.cmd_page(False, root)


def _measure(mod, monkeypatch, tmp_path, machine):
    """`measure` with the build and the runs replaced by one made-up row."""
    monkeypatch.setattr(mod.platform, "machine", lambda: machine)
    monkeypatch.setattr(mod, "REPO", tmp_path)
    monkeypatch.setattr(
        mod, "_git", lambda *a: "" if a[0] == "status" else "abcdef123"
    )
    monkeypatch.setattr(mod, "build", lambda *_: {"fir": tmp_path})
    monkeypatch.setattr(mod, "COMPONENTS", ("fir",))
    monkeypatch.setattr(mod, "build_info", lambda *_: ("cc 1", "-O3"))
    times = iter((3e-3, 2e-3, 4e-3))
    monkeypatch.setattr(
        mod,
        "run_one",
        lambda *_: {"benchmarks": [_bench("fir::a", next(times))]},
    )
    root = tmp_path / "build" / "bench-board"
    root.mkdir(parents=True)
    return mod.cmd_measure("9.9.9", 3, 1, root), root


def test_measure_keeps_the_fastest_round_outside_the_tracked_tree(
    tmp_path, monkeypatch
):
    mod = _load()
    code, root = _measure(mod, monkeypatch, tmp_path, "aarch64")
    assert code == 0
    doc = json.loads((root / "portable.json").read_text("utf-8"))
    assert mod.rates(doc["benchmarks"], {}) == {"fir::a": (0.5, "Sa")}
    assert doc["doppler_meta"]["commit"] == "abcdef123"
    assert not (tmp_path / "benchmarks").exists()


def test_measure_refuses_a_machine_that_is_not_the_board(
    tmp_path, monkeypatch
):
    mod = _load()
    with pytest.raises(SystemExit, match="x86_64"):
        _measure(mod, monkeypatch, tmp_path, "x86_64")


def test_every_row_of_the_page_is_a_row_the_command_measures():
    """A renamed or retired row fails here, not on the board at a release."""
    mod = _load()
    known = set(mod.read_labels(str(ROOT)))
    exempt = (ROOT / "benchmarks" / ".labels-exempt").read_text("utf-8")
    known |= set(re.findall(r"^c:.*$", exempt, re.MULTILINE))
    ids = [rid for _, rows in mod.ROWS for _, rid in rows]
    assert len(ids) == len(set(ids))
    assert [r for r in ids if "c:" + r not in known] == []
    assert {r.split("::")[0] for r in ids} <= set(mod.COMPONENTS)
    for c in mod.COMPONENTS:
        source = ROOT / "native" / "benchmarks" / c / f"bench_{c}_core.c"
        assert source.is_file(), source


def test_a_release_takes_what_the_page_command_writes():
    """The project's page changes with every published set, so the release's
    commands commit it, and the preflight clears it before the next run."""
    mod = _load()
    release = (ROOT / "docs" / "dev" / "release.md").read_text("utf-8")
    lines = re.findall(r"^git add (benchmarks/.*)$", release, re.MULTILINE)
    assert len(lines) == 1
    text = (SCRIPTS / "bench_interleaved.py").read_text("utf-8")
    block = re.search(r"^BENCH_OUTPUTS = \((.*?)^\)", text, re.M | re.S)
    assert block is not None
    for taken in (lines[0].split(), re.findall(r'"(.+?)"', block[1])):
        roots = [t.rstrip("/") + "/" for t in taken]
        for written in (mod.PAGES, mod.BOARD + "/portable.json"):
            assert any(written.startswith(r) for r in roots), written

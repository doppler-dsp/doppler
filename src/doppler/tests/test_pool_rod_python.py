"""`scripts/pool_rod_python.py` measures an executor by the C rod's rules.

Nothing here asserts a time. What is held is what would make a number
meaningless: an item that keeps the GIL, a run that drops an item, a
break-even taken below a share that loses, and a shape that uses more threads
than it says. Each test names the case it rejects.
"""

from __future__ import annotations

import doctest
import importlib.util
import json
import threading
from concurrent.futures import ThreadPoolExecutor
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

SCRIPT = repo_root(__file__) / "scripts" / "pool_rod_python.py"


def _load() -> ModuleType:
    spec = importlib.util.spec_from_file_location("pool_rod_python", SCRIPT)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _cell(work: float, speedup: float, n: int = 2) -> dict:
    return {
        "primitive": "p",
        "threads": 2,
        "n": n,
        "gap_us": 0,
        "work_us": work,
        "speedup": speedup,
    }


def test_the_docstring_examples_run() -> None:
    result = doctest.testmod(_load())
    assert result.attempted > 0
    assert result.failed == 0


def test_a_share_is_judged_by_its_worst_cell() -> None:
    """Two cells with 20 us a share, one of them slow: 20 us does not
    qualify. Judged by its best cell, it would."""
    cells = [_cell(20, 1.5), _cell(10, 1.1, n=4), _cell(40, 1.6)]
    assert _load().break_even(cells, "p", 2, 0)["share_us"] == 40


def test_break_even_speaks_the_c_rods_keys() -> None:
    """One reader serves both documents, so the names must be the C rod's:
    a key renamed on either side is missing from the other's source."""
    out = _load().break_even([_cell(10, 0.5), _cell(40, 1.6)], "p", 2, 0)
    assert (out["below_share_us"], out["speedup_below"]) == (10, 0.5)
    source = repo_root(__file__) / "native/validation/dp_parallel_rod.c"
    text = source.read_text(encoding="utf-8")
    assert [k for k in out if f'\\"{k}\\"' not in text] == []


def test_fewer_items_than_threads_decide_nothing() -> None:
    """One item on two threads is the serial loop; it is no evidence."""
    cells = [_cell(10, 9.0, n=1), _cell(40, 1.6)]
    assert _load().break_even(cells, "p", 2, 0)["share_us"] == 40


def test_no_qualifying_share_is_none_not_the_largest() -> None:
    cells = [_cell(10, 0.5), _cell(40, 1.19)]
    assert _load().break_even(cells, "p", 2, 0)["share_us"] is None


def test_a_dropped_item_raises() -> None:
    """A runner that skips an item is fast and wrong; it must not become a
    cell."""
    rod = _load()

    def drops_one(_ex, n, fn):
        return [fn() for _ in range(n - 1)]

    with pytest.raises(RuntimeError, match="every item"):
        rod.measure(drops_one, None, 3, rod.noop, 0, (1, 1, 0.0))


@pytest.mark.parametrize(
    ("shape", "workers", "caller_works"),
    [("run_all_submitted", 3, False), ("run_caller_runs_one", 2, True)],
)
def test_each_shape_works_on_three_threads(
    shape: str, workers: int, caller_works: bool
) -> None:
    """Three items that each wait for the other two finish only if three
    threads run them, and the caller is one of them in one shape only."""
    rod = _load()
    meet = threading.Barrier(3, timeout=30)
    seen: set[int] = set()

    def item() -> bytes:
        meet.wait()
        seen.add(threading.get_ident())
        return b""

    with ThreadPoolExecutor(max_workers=workers) as ex:
        assert getattr(rod, shape)(ex, 3, item) == [b""] * 3
    assert len(seen) == 3
    assert (threading.get_ident() in seen) is caller_works


def test_check_emits_every_cell_and_no_hostname(capsys) -> None:
    """The quick grid end to end: 2 works by 5 rows, less any work this
    machine hashes too fast to release the GIL. The five are the serial loop
    and all_submitted at 2 and 8 items, and caller_runs_one at 2 only: with 8
    its one worker would hold seven."""
    rod = _load()
    assert rod.main(["--check", "--emit"]) == 0
    doc = json.loads(capsys.readouterr().out)
    works = 2 - len(doc["skipped_work_us"])
    assert len(doc["cells"]) == 5 * works
    ones = [c for c in doc["cells"] if c["primitive"] == "caller_runs_one"]
    assert [c["n"] for c in ones] == [2] * works
    assert {b["primitive"] for b in doc["break_even"]} == set(rod.SHAPES)
    assert set(doc["host"]) == {
        "machine",
        "logical_cores",
        "python",
        "hash_bytes_per_us",
    }

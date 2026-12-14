"""The threads= gate: a benchmark that can run threads declares its rows.

``make bench-ab PARALLEL=1`` pins each pass to one CPU and leaves a row
unpaired only when its name says ``threads=<N|all>`` (#3671). These cases
pin `find_undeclared_threads`, which ``make lint`` runs as
``lint-bench-threads``, on scratch trees: the shipped tree is clean, a
deleted declaration and a new undeclared threaded bench are refused, and
the one-thread forms (``set_threads (rx, 1)``, ``nthreads=1``) are not.
"""

from __future__ import annotations

import importlib.util
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
_spec = importlib.util.spec_from_file_location(
    "check_bench_threads", REPO / "scripts" / "check_bench_threads.py"
)
assert _spec and _spec.loader
gate = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gate)

BUFFER = "native/benchmarks/buffer/bench_buffer_core.c"
CORRELATOR = "native/benchmarks/correlator/bench_correlator_core.c"
DELAY_DOPPLER = "src/doppler/correlation/benchmarks/bench_delay_doppler.py"
RECEIVER = (
    "native/benchmarks/async_dsss_receiver/bench_async_dsss_receiver_core.c"
)

#: A C bench that records one row: the gate reads no source that records none.
C_ROW = 'jm_bench_add (b, "push[n=4]", t, 5, 1);\n'


def _write(root: Path, rel: str, text: str) -> None:
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text, encoding="utf-8")


def _copy(root: Path, rel: str, old: str = "", new: str = "") -> None:
    """The shipped `rel` under `root`, with `old` replaced once by `new`."""
    text = (REPO / rel).read_text(encoding="utf-8")
    if old:
        assert text.count(old) == 1, (rel, old)
        text = text.replace(old, new)
    _write(root, rel, text)


def test_the_shipped_tree_is_clean() -> None:
    assert gate.find_undeclared_threads(REPO) == []


@pytest.mark.parametrize(
    ("rel", "old", "new"),
    [
        # the ring buffer's producer thread, its declaration deleted
        (BUFFER, ",threads=2]", "]"),
        # the delay-Doppler map on every core, its parametrize id deleted
        (DELAY_DOPPLER, 'ids=["threads=all"]', 'ids=["every_core"]'),
    ],
)
def test_a_deleted_declaration_is_refused(
    tmp_path: Path, rel: str, old: str, new: str
) -> None:
    _copy(tmp_path, rel)
    assert gate.find_undeclared_threads(tmp_path) == []
    _copy(tmp_path, rel, old, new)
    bad = gate.find_undeclared_threads(tmp_path)
    assert len(bad) == 1 and bad[0].startswith(rel + ":"), bad


@pytest.mark.parametrize(
    ("rel", "text"),
    [
        ("native/benchmarks/x/bench_x.c", "dp_thread_create (&t, f, 0);\n"),
        ("native/benchmarks/x/bench_x.c", "pthread_create (&t, 0, f, 0);\n"),
        ("native/benchmarks/x/bench_x.c", "dp_x_set_threads (x, 4);\n"),
        ("native/benchmarks/x/bench_x.c", "cfg_t c = { .nthreads = 0 };\n"),
        (
            "src/doppler/x/benchmarks/bench_x.py",
            "def test_x(benchmark):\n    X(nthreads=0)\n",
        ),
        (
            "src/doppler/x/benchmarks/bench_x.py",
            "import threading\n\ndef test_x(benchmark):\n"
            "    threading.Thread(target=f).start()\n",
        ),
    ],
)
def test_a_new_threaded_bench_with_no_declaration_is_refused(
    tmp_path: Path, rel: str, text: str
) -> None:
    body = text + (C_ROW if rel.endswith(".c") else "")
    _write(tmp_path, rel, body)
    bad = gate.find_undeclared_threads(tmp_path)
    assert len(bad) == 1 and bad[0].startswith(rel + ": "), bad
    assert "threads=<N|all>" in bad[0]


@pytest.mark.parametrize(
    ("rel", "text"),
    [
        # one thread, every spelling of it
        ("native/benchmarks/x/bench_x.c", "dp_x_set_threads (rx, 1);\n"),
        ("native/benchmarks/x/bench_x.c", "cfg_t c = { .threads = 1 };\n"),
        (
            "src/doppler/x/benchmarks/bench_x.py",
            "def test_x(benchmark):\n    X(nthreads=1)\n",
        ),
        # the words in prose or in a printf are not code
        (
            "native/benchmarks/x/bench_x.c",
            '/* nthreads = 8 */ printf ("threads=%d", 1);\n',
        ),
        (
            "src/doppler/x/benchmarks/bench_x.py",
            'def test_x(benchmark):\n    """On nthreads=0 cores."""\n',
        ),
        # a C source that records no row (bench_stream.c's TSV)
        ("native/benchmarks/bench_y.c", "dp_thread_create (&t, f, 0);\n"),
    ],
)
def test_one_thread_or_no_row_needs_no_declaration(
    tmp_path: Path, rel: str, text: str
) -> None:
    body = text + (
        C_ROW if rel.endswith(".c") and "bench_y" not in rel else ""
    )
    _write(tmp_path, rel, body)
    assert gate.find_undeclared_threads(tmp_path) == []


#: The receiver bench's one threaded row: its search runs on the
#: continuous searcher's default, every online core (3 measured on a
#: 20-CPU box), with no set_threads call to name.
#: The one count the receiver rows write, in spec_rx (the rows
#: share it). Deleting it leaves the rows at the constructor default.
RECEIVER_ONE_THREAD = "(void)dp_async_dsss_receiver_set_threads (rx, 1);\n"


def test_the_receiver_bench_at_one_thread_stays_green(tmp_path: Path) -> None:
    # The shipped receiver rows write one count, set_threads (rx, 1) in
    # spec_rx: they run one thread, and the gate is green on the real source.
    shipped = (REPO / RECEIVER).read_text("utf-8")
    assert "_set_threads (rx, 1)" in shipped
    _copy(tmp_path, RECEIVER)
    assert gate.find_undeclared_threads(tmp_path) == []
    # ...and the same call at 2 makes a threaded bench that declares none
    _write(
        tmp_path,
        RECEIVER,
        shipped.replace("_set_threads (rx, 1)", "_set_threads (rx, 2)"),
    )
    assert len(gate.find_undeclared_threads(tmp_path)) == 1


def test_a_constructor_default_is_the_known_gap(tmp_path: Path) -> None:
    """A row threaded by its constructor's default passes undeclared (#3672).

    The receiver's rows write their one count in spec_rx (set_threads (rx,
    1)); with that call deleted they name no count, and the continuous
    searcher defaults to every online core. A static scan sees only counts
    written in the source, so the row passes undeclared. The spawn counter
    #3672 proposes sees the threads the row actually ran; when it lands this
    assert flips and is rewritten as a refusal.
    """
    _copy(tmp_path, RECEIVER, RECEIVER_ONE_THREAD, "")
    assert gate.find_undeclared_threads(tmp_path) == []


def test_a_misspelled_declaration_is_refused(tmp_path: Path) -> None:
    rel = "native/benchmarks/x/bench_x.c"
    _write(
        tmp_path,
        rel,
        'dp_thread_create (&t, f, 0);\njm_bench_add (b, "push[threads=two]", '
        "t, 5, 1);\n",
    )
    bad = gate.find_undeclared_threads(tmp_path)
    assert len(bad) == 1 and "other than as one param" in bad[0], bad
    _write(
        tmp_path,
        rel,
        'dp_thread_create (&t, f, 0);\njm_bench_add (b, "push[threads=all]", '
        "t, 5, 1);\n",
    )
    assert gate.find_undeclared_threads(tmp_path) == []


def test_one_undeclared_row_in_a_declaring_file_is_the_known_gap(
    tmp_path: Path,
) -> None:
    """The gate is per file (#3672): correlator's fanned searches back on
    the _t<n> spelling pass, because the file's [threads=all] rows still
    declare. When #3672's per-row check lands, this flips."""
    _copy(
        tmp_path,
        CORRELATOR,
        '"%s_nc%zu[threads=%d]"',
        '"%s_t%d_nc%zu"',
    )
    assert gate.find_undeclared_threads(tmp_path) == []

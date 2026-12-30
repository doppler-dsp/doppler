"""The pull request half of the bench label gate (doppler#2390).

`bench_report.py --check-labels` holds the rows the newest RELEASE
measured, so a row a pull request adds is invisible to it until the
release after it merges. v0.83.0 is the case: #3029 added five
HalfbandDecimatorR2C rows with no label, and they surfaced only at
`make bench-docs` on release day (labelled late, in #3035).

The pull request half reads the rows the PR's own CI run measured -- C rows
from ``check_bench_runs.py --rows``, Python rows from the
``scripts/pytest_bench_rows.py`` pytest plugin -- and holds them with
``bench_report.py --check-pr-rows``. Every case here runs the REAL
producer into the REAL checker, so a broken producer fails here too:

- an unlabelled C row (the #3029 replay) is refused, and labelling it
  passes;
- an unlabelled Python row is refused, including a row a bench renames
  itself, across xdist workers;
- a C row whose recorded unit contradicts its label is refused, and so is a
  unit word the page cannot read;
- an empty rows file is refused, not passed;
- the plugin writes nothing unless asked;
- a Python with no TOML parser fails the checker loudly, never skips it.
"""

from __future__ import annotations

import json
import os
import stat
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root
from doppler.tests.test_bench_page import _load

if TYPE_CHECKING:
    from pathlib import Path

SCRIPTS = repo_root() / "scripts"

#: The C cases run a fake ``bench_<comp>_core`` that is a ``#!/bin/sh``
#: script. The producer they hold, bench-run-check, runs on the Linux CI
#: legs only (ci.yml's container build legs), never on Windows.
SH_BENCH = posix_only("runs a #!/bin/sh fake benchmark")

#: The label #3035 gave one of #3029's rows, trimmed to what the gate reads.
R2C = "c:HalfbandDecimatorR2C::execute[block=1024]"
R2C_LABEL = f"""\
["{R2C}"]
name = "Half-band decimator, real in, complex out, 1,024-sample blocks"
unit = "sample"
definition = "One block of 1,024 real float samples decimated by two."
samples = 1
"""


def _fake_bench(build: Path, comp: str, rows: list) -> None:
    """A ``bench_<comp>_core`` that writes jm_bench's JSON for ``rows``.

    ``rows`` is ``[(row name, unit)]``. jm_bench writes the bare row name
    and the unit under ``extra_info``, into the working directory, and
    exits 0; this does exactly that, so `check_bench_runs.py` reads it the
    way it reads a real one.
    """
    data = {
        "benchmarks": [
            {
                "name": name,
                "fullname": f"bench_{comp}_core::{name}",
                "extra_info": {"unit": unit},
                "stats": {"mean": 1e-6, "iterations": 1},
            }
            for name, unit in rows
        ]
    }
    exe = build / f"bench_{comp}_core"
    exe.write_text(
        "#!/bin/sh\n"
        f"cat > bench_{comp}_core.json <<'JSON'\n{json.dumps(data)}\nJSON\n",
        encoding="utf-8",
    )
    exe.chmod(exe.stat().st_mode | stat.S_IXUSR)


def _c_rows(tmp_path: Path, rows: list, comp: str = "HalfbandDecimatorR2C"):
    """Run the real `check_bench_runs.py --rows` over one fake bench."""
    build = tmp_path / "build"
    build.mkdir()
    _fake_bench(build, comp, rows)
    out = tmp_path / "c-rows.json"
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPTS / "check_bench_runs.py"),
            str(build),
            "--rows",
            str(out),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    return out


def _tables(root: Path, labels: str = "", exempt=()) -> Path:
    (root / "benchmarks").mkdir(parents=True, exist_ok=True)
    (root / "benchmarks" / "labels.toml").write_text(labels, "utf-8")
    (root / "benchmarks" / ".labels-exempt").write_text(
        "".join(f"{e}\n" for e in exempt), "utf-8"
    )
    return root


def _gate(root: Path, *rows_files: Path) -> list:
    bad, _ = _load().pr_row_problems(str(root), [str(f) for f in rows_files])
    return bad


@SH_BENCH
def test_an_unlabelled_c_row_is_refused_as_3029s_were(tmp_path: Path) -> None:
    rows = _c_rows(tmp_path, [("execute[block=1024]", "sample")])
    bad = _gate(_tables(tmp_path / "tree"), rows)
    assert any(f"`{R2C}` has no label" in b for b in bad), bad
    assert _gate(_tables(tmp_path / "ok", R2C_LABEL), rows) == []


@SH_BENCH
def test_a_new_row_cannot_hide_behind_an_old_exempt_line(
    tmp_path: Path,
) -> None:
    """Only the exact row is exempt: a sibling the PR adds is not."""
    rows = _c_rows(
        tmp_path,
        [("execute[block=1024]", "sample"), ("execute[block=8]", "sample")],
    )
    bad = _gate(_tables(tmp_path / "tree", exempt=[R2C]), rows)
    assert bad == [
        "`c:HalfbandDecimatorR2C::execute[block=8]` has no label: this pull "
        "request measures it, so label it here -- a name, unit, definition "
        "and count (`samples`, or `domain` and `count`) in "
        "benchmarks/labels.toml"
    ]


@SH_BENCH
def test_a_c_unit_that_contradicts_its_label_is_refused(
    tmp_path: Path,
) -> None:
    rows = _c_rows(tmp_path, [("execute[block=1024]", "bin")])
    bad = _gate(_tables(tmp_path / "tree", R2C_LABEL), rows)
    assert any(
        "labelled unit `sample` but this run recorded `bin`" in b for b in bad
    ), bad


@SH_BENCH
def test_a_unit_word_the_page_cannot_read_is_refused(tmp_path: Path) -> None:
    rows = _c_rows(tmp_path, [("execute[block=1024]", "widget")])
    bad = _gate(_tables(tmp_path / "tree", exempt=[R2C]), rows)
    assert any(
        "this run recorded unit `widget`, which the page" in b for b in bad
    ), bad


def test_an_empty_rows_file_is_refused_not_passed(tmp_path: Path) -> None:
    empty = tmp_path / "rows.json"
    empty.write_text(json.dumps({"suite": "c", "benches": []}), "utf-8")
    bad = _gate(_tables(tmp_path / "tree"), empty)
    assert any("a check of nothing is not a pass" in b for b in bad), bad


BENCH_PY = """\
import pytest


def test_bench_steps_64k(benchmark):
    benchmark(sum, range(8))


@pytest.mark.parametrize("R", [4, 8])
def test_bench_params(benchmark, R):
    benchmark.name = f"decimate_R{R}"
    benchmark(sum, range(R))
"""


def _py_rows(
    tmp_path: Path, *extra: str, bench: str = BENCH_PY, rc: int = 0
) -> Path:
    """Run the real plugin over one bench file, as `make test-python` does."""
    proj = tmp_path / "proj"
    bdir = proj / "src" / "doppler" / "track" / "benchmarks"
    bdir.mkdir(parents=True)
    (bdir / "bench_costas.py").write_text(bench, "utf-8")
    out = tmp_path / "py-rows.json"
    env = {
        **os.environ,
        "PYTHONDONTWRITEBYTECODE": "1",
        "PYTHONPATH": os.pathsep.join(
            [str(SCRIPTS), os.environ.get("PYTHONPATH", "")]
        ),
    }
    r = subprocess.run(
        [
            sys.executable,
            "-m",
            "pytest",
            "-p",
            "pytest_bench_rows",
            "-p",
            "no:cacheprovider",
            "--benchmark-disable",
            "-q",
            "--rootdir",
            str(proj),
            "-c",
            os.devnull,
            *extra,
            "src/doppler/track/benchmarks/bench_costas.py",
        ],
        cwd=proj,
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )
    assert r.returncode == rc, r.stdout + r.stderr
    return out


ROWS_PY = (
    "py:costas::decimate_R4",
    "py:costas::decimate_R8",
    "py:costas::test_bench_steps_64k",
)


@pytest.mark.parametrize("workers", [[], ["-n", "2"]], ids=["serial", "xdist"])
def test_an_unlabelled_python_row_is_refused(
    tmp_path: Path, workers: list
) -> None:
    """Every row, its self-renamed ones included, reaches the gate."""
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}", *workers)
    bad = _gate(_tables(tmp_path / "tree"), out)
    for rid in ROWS_PY:
        assert any(f"`{rid}` has no label" in b for b in bad), bad
    assert len(bad) == len(ROWS_PY), bad
    assert _gate(_tables(tmp_path / "ok", exempt=ROWS_PY), out) == []


def test_the_plugin_writes_nothing_unless_asked(tmp_path: Path) -> None:
    _py_rows(tmp_path)
    assert not list(tmp_path.rglob("*rows*.json"))


@SH_BENCH
def test_a_python_with_no_toml_parser_fails_loudly(tmp_path: Path) -> None:
    """The C leg runs on the image's system Python: if a future image has
    no tomllib, the gate must go red with the reason, never skip."""
    rows = _c_rows(tmp_path, [("execute[block=1024]", "sample")])
    code = (
        "import runpy, sys\n"
        "sys.modules['tomllib'] = None\n"
        "sys.modules['tomli'] = None\n"
        f"sys.argv = ['bench_report.py', '--check-pr-rows', {str(rows)!r}]\n"
        f"runpy.run_path({str(SCRIPTS / 'bench_report.py')!r}, "
        "run_name='__main__')\n"
    )
    r = subprocess.run(
        [sys.executable, "-c", code],
        cwd=_tables(tmp_path / "tree", R2C_LABEL),
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode != 0
    assert "tomli" in r.stderr, r.stderr


def _cli(root: Path, rows: Path) -> subprocess.CompletedProcess:
    """`bench_report.py --check-pr-rows` as CI runs it, by its exit code."""
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPTS / "bench_report.py"),
            "--check-pr-rows",
            str(rows),
        ],
        cwd=root,
        capture_output=True,
        text=True,
        check=False,
    )


@SH_BENCH
def test_the_gate_exits_nonzero_on_a_refusal_and_zero_on_a_pass(
    tmp_path: Path,
) -> None:
    """CI reads the exit code, not the messages: hold both."""
    rows = _c_rows(tmp_path, [("execute[block=1024]", "sample")])
    red = _cli(_tables(tmp_path / "red"), rows)
    assert red.returncode == 1, red.stdout + red.stderr
    assert f"`{R2C}` has no label" in red.stdout
    green = _cli(_tables(tmp_path / "green", R2C_LABEL), rows)
    assert green.returncode == 0, green.stdout + green.stderr
    assert "all 1 row(s) this run measured" in green.stdout
    gone = _cli(_tables(tmp_path / "gone"), tmp_path / "missing.json")
    assert gone.returncode != 0
    assert "no rows file" in gone.stderr


@SH_BENCH
def test_a_bench_that_exits_0_and_records_nothing_fails(
    tmp_path: Path,
) -> None:
    """Its rows would reach no gate, so bench-run-check refuses it, and
    leaves no rows file behind: not even last run's."""
    build = tmp_path / "build"
    build.mkdir()
    exe = build / "bench_silent_core"
    exe.write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
    exe.chmod(exe.stat().st_mode | stat.S_IXUSR)
    out = tmp_path / "c-rows.json"
    out.write_text('{"suite": "c", "benches": [{"stale": 1}]}', "utf-8")
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPTS / "check_bench_runs.py"),
            str(build),
            "--rows",
            str(out),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 1
    assert "exit 0, but wrote no bench_silent_core.json" in r.stderr
    assert not out.exists()


def test_a_run_that_dies_leaves_no_stale_rows_file(tmp_path: Path) -> None:
    """A run killed before its session ends writes no rows, and must not
    leave last run's file for the gate to read as this run's."""
    out = tmp_path / "py-rows.json"
    out.write_text('{"suite": "python", "benches": [{"stale": 1}]}', "utf-8")
    dies = "import os\n\n\ndef test_bench_dies(benchmark):\n    os._exit(3)\n"
    _py_rows(tmp_path, f"--bench-rows={out}", bench=dies, rc=3)
    assert not out.exists()


@SH_BENCH
def test_another_projects_benches_are_not_this_projects_rows(
    tmp_path: Path,
) -> None:
    """A separate CMake project built inside the build directory (the
    downstream jm example in ``build/downstream-jm-py``) is not measured:
    its rows are not doppler's, and reached the label gate as unlabelled
    ones until discovery stopped at its ``CMakeCache.txt``."""
    build = tmp_path / "build"
    nested = build / "downstream-jm-py" / "native" / "src" / "capture"
    nested.mkdir(parents=True)
    (build / "CMakeCache.txt").write_text("", "utf-8")
    (build / "downstream-jm-py" / "CMakeCache.txt").write_text("", "utf-8")
    _fake_bench(
        build, "HalfbandDecimatorR2C", [("execute[block=1024]", "sample")]
    )
    _fake_bench(nested, "capture", [("read", "call")])
    out = tmp_path / "c-rows.json"
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPTS / "check_bench_runs.py"),
            str(build),
            "--rows",
            str(out),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    comps = {
        b["component"] for b in json.loads(out.read_text("utf-8"))["benches"]
    }
    assert comps == {"HalfbandDecimatorR2C"}


# -- #3807 and #3766: what the PR rows also hold -----------------------------


def _label(rid: str, unit: str) -> str:
    """A label for one row, its count in the shape its unit needs."""
    count = 'domain = "call"\ncount = 1' if unit == "call" else "samples = 1"
    return (
        f'["{rid}"]\nname = "r"\nunit = "{unit}"\n'
        f'definition = "One {unit}."\n{count}\n'
    )


def _labels(unit: str, rows=ROWS_PY) -> str:
    return "".join(_label(r, unit) for r in rows)


def test_a_python_rows_unit_is_read_from_its_source(tmp_path: Path) -> None:
    """The untimed run records no rate key, so the label's unit is held to
    the source's: v0.91.0 published 38 rows whose label named another unit
    (#3807). The bench writes no key, so its rows count calls."""
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}")
    proj = tmp_path / "proj"
    bad = _gate(_tables(proj, _labels("sample")), out)
    for rid in ROWS_PY:
        assert any(
            f"{rid}: labelled unit `sample`" in b
            and "its source (" in b
            and "writes `call`" in b
            for b in bad
        ), bad
    assert _gate(_tables(proj, _labels("call")), out) == []


def test_a_labelled_python_row_whose_source_is_gone_is_refused(
    tmp_path: Path,
) -> None:
    """Fail closed: a unit the gate cannot read is not a unit that agrees."""
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}")
    bad = _gate(_tables(tmp_path / "elsewhere", _labels("call")), out)
    assert sum("its unit cannot be read" in b for b in bad) == len(ROWS_PY)


def test_a_label_for_a_row_the_run_no_longer_emits_is_refused(
    tmp_path: Path,
) -> None:
    """A label in the measured suite with no row names a bench that is
    gone (#3807: 29 such labels at v0.91.0). The other suite's labels are
    not this run's to judge."""
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}")
    proj = tmp_path / "proj"
    gone = "py:costas::test_bench_removed"
    other = "c:costas::steps"
    labels = _labels("call") + _label(gone, "call") + _label(other, "sample")
    bad = _gate(_tables(proj, labels), out)
    assert bad == [
        f"{_load().LABELS}: `{gone}` is no row this run measured -- "
        "remove the label, or correct its ID"
    ], bad


def test_a_retired_label_is_for_a_row_the_run_does_not_emit(
    tmp_path: Path,
) -> None:
    """A branch that removes a row marks its label ``retired = true``, and
    the label stays until a release is published without the row. So the
    mark excuses a row that is gone, and is refused on one that is not."""
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}")
    mark = "retired = true\n\n"
    gone = _label("py:costas::test_bench_removed", "call").rstrip() + "\n"
    proj = tmp_path / "proj"
    assert _gate(_tables(proj, _labels("call") + gone + mark), out) == []
    bad = _gate(_tables(proj, _labels("call").rstrip() + "\n" + mark), out)
    assert len(bad) == 1 and "is marked retired" in bad[0], bad


BENCH_PY_GROUPS = """\
[group.box-a]
c = ["HalfbandDecimatorR2C"]
py = ["src/doppler/track/benchmarks/bench_costas.py"]
rows = {rows}
rows_c = {rows_c}
"""


def _groups(root: Path, rows: int, rows_c: int) -> Path:
    (root / "benchmarks" / "groups.toml").write_text(
        BENCH_PY_GROUPS.format(rows=rows, rows_c=rows_c), "utf-8"
    )
    return root


def test_a_groups_python_count_is_held_by_the_python_leg(
    tmp_path: Path,
) -> None:
    """Each CI leg checks its own suite's share of a group (#3766): three
    Python rows, so rows - rows_c must be 3. A stale count used to surface
    only after a group run had measured a whole pass."""
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}")
    proj = _tables(tmp_path / "proj", _labels("call"))
    assert _gate(_groups(proj, rows=4, rows_c=1), out) == []
    bad = _gate(_groups(proj, rows=5, rows_c=1), out)
    assert len(bad) == 1, bad
    assert "group box-a holds 3 python rows; groups.toml says 4" in bad[0]
    assert "make bench-groups-rows" in bad[0]


@SH_BENCH
def test_a_groups_c_count_is_held_by_the_c_leg(tmp_path: Path) -> None:
    rows = _c_rows(tmp_path, [("execute[block=1024]", "sample")])
    tree = _tables(tmp_path / "tree", R2C_LABEL)
    assert _gate(_groups(tree, rows=4, rows_c=1), rows) == []
    bad = _gate(_groups(tree, rows=4, rows_c=2), rows)
    assert len(bad) == 1, bad
    assert "group box-a holds 1 c rows; groups.toml says 2" in bad[0]


def test_a_group_with_no_suite_count_is_refused(tmp_path: Path) -> None:
    out = tmp_path / "py-rows.json"
    _py_rows(tmp_path, f"--bench-rows={out}")
    proj = _tables(tmp_path / "proj", _labels("call"))
    (proj / "benchmarks" / "groups.toml").write_text(
        BENCH_PY_GROUPS.replace("rows_c = {rows_c}\n", "").format(rows=3),
        "utf-8",
    )
    bad = _gate(proj, out)
    assert len(bad) == 1 and "no rows/rows_c count" in bad[0], bad


def _src(root: Path, rel: str, text: str) -> None:
    f = root / rel
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(text, "utf-8")


BENCH_RATES = """\
from doppler.track._stim import stamp


def _rate(benchmark, n):
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = n / benchmark.stats["mean"] / 1e6


def test_direct(benchmark):
    benchmark(sum, range(8))
    if benchmark.stats:
        benchmark.extra_info["Msym_s"] = 1.0


def test_via_helper(benchmark):
    benchmark(sum, range(8))
    _rate(benchmark, 8)


def test_via_import(benchmark):
    benchmark(sum, range(8))
    stamp(benchmark)


def test_bits_win(benchmark):
    benchmark(sum, range(8))
    _rate(benchmark, 8)
    benchmark.extra_info["Mbit_s"] = 1.0


def test_none(benchmark):
    benchmark(sum, range(8))
"""

STIM = """\
def stamp(benchmark):
    benchmark.extra_info["Mchip_s"] = 1.0
"""


@pytest.mark.parametrize(
    ("node", "unit"),
    [
        ("test_direct", "symbol"),
        ("test_via_helper", "sample"),
        ("test_via_import", "chip"),
        ("test_bits_win[4]", "bit"),
        ("test_none", "call"),
        ("test_absent", None),
    ],
)
def test_py_source_unit_follows_the_bench_to_its_rate_key(
    tmp_path: Path, node: str, unit
) -> None:
    """The key in the test, in a function it calls in its own file, or in
    one it imports from a ``doppler.*`` module; PY_RATE_KEYS' order when
    there are two; ``call`` when there is none; None when the function is
    not there to read."""
    rel = "src/doppler/track/benchmarks/bench_x.py"
    _src(tmp_path, rel, BENCH_RATES)
    _src(tmp_path, "src/doppler/track/_stim.py", STIM)
    got = _load().py_source_unit(str(tmp_path), f"{rel}::{node}")
    assert got == unit


def test_every_python_bench_in_the_tree_has_a_readable_unit() -> None:
    """Fail closed holds only if the reader reads the real benches: every
    ``test_*`` function of every Python bench file resolves."""
    br = _load()
    root = repo_root()
    cache: dict = {}
    misses = []
    for path in sorted((root / "src" / "doppler").rglob("bench_*.py")):
        rel = path.relative_to(root).as_posix()
        for fn in br._py_functions(path, cache):
            node = f"{rel}::{fn}"
            if (
                fn.startswith("test_")
                and br.py_source_unit(str(root), node, cache) is None
            ):
                misses.append(node)
    assert misses == []


def test_every_bench_unit_in_the_tree_has_a_page_family(monkeypatch) -> None:
    """The page refused v0.91.0's set for 26 rows of two C units with no
    family (#3807); lint now holds every unit, measured or not. Taking one
    module's family away is refused, naming the unit."""
    pytest.importorskip("just_makeit")
    br = _load()
    root = str(repo_root())
    assert br.unit_family_problems(root) == []
    fam = dict(br.MODULE_FAMILY)
    mod = br.module_of("c", "fft", *br.read_manifest(root))
    del fam[mod]
    monkeypatch.setattr(br, "MODULE_FAMILY", fam)
    bad = br.unit_family_problems(root)
    assert any(b.startswith("c:fft: module `") for b in bad), bad

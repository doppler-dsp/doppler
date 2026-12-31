#!/usr/bin/env python3
"""The small Arm board's benchmarks: measure them, and draw the page's table.

The UNO Q page, an example project's README, says what doppler's
building blocks do on a board with four Cortex-A53-class cores. Its numbers
are the library's own C benchmarks, run on the board by one command and
committed; its table is made from that file, never typed.

``measure`` runs **on the board**, from a checkout of the commit to measure::

    make bench-board VERSION=X.Y.Z

It builds the benchmarks of :data:`COMPONENTS` as a release ships them and
runs them all, :data:`ROUNDS` times over, keeping each row's fastest round as
a release's own set does. It needs a C compiler, CMake and Python, not the
project's Python environment. The file it writes,
``build/bench-board/portable.json``, records the version, the commit, the
compiler and the clock's governor, and not the machine's name. It is written
outside the tracked tree, so a second run and the next release's checkout
find nothing in their way. Commit it as
``benchmarks/boards/cortex-a53/portable.json``.

``page`` runs anywhere::

    make bench-board-docs        # part of make bench-docs

It writes the table between the page's markers, and every measured row to
``benchmarks/boards/cortex-a53/README.md``. The desktop column is the newest
release under ``benchmarks/published``. ``--check`` (part of
``make docs-check``) fails when either file is not what the measurements say.
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bench_interleaved import _merge_best
from bench_report import (
    PUBLISHED,
    _raw_releases,
    build_info,
    collect_meta,
    jm_qualified,
    publishable,
    rate_of,
    read_labels,
    row_id,
    seconds_per_unit,
)

REPO = Path(__file__).resolve().parent.parent
#: The committed measurements, and every row of them as a table.
BOARD = "benchmarks/boards/cortex-a53"
#: The page is the one of these that holds the two markers.
PAGES = "example-projects/*/README.md"
START = "<!-- board-table:start -->"
END = "<!-- board-table:end -->"

#: The benchmarks to run, up to ``RateConverter``: converters, oscillators,
#: filters, FFTs and resamplers. The one list of them.
COMPONENTS = (
    *("cvt", "adc", "u8_to_f32", "i8_to_f32", "i16_to_f32", "i32_to_f32"),
    *("f32_to_i8", "f32_to_i16", "f32_to_i32", "nco", "lo", "fir", "boxcar"),
    *("cic", "HalfbandDecimator", "HalfbandDecimatorR2C", "hbdecim_q15"),
    *("fft", "fft2d", "farrow", "resamp", "Resampler", "RateConverter"),
)

#: The one build measured, and its file's name: what a release ships.
KIND = "portable"
ROUNDS = 3

#: The page's table: (group, [(what the reader is choosing, row id), ...]).
ROWS = (
    (
        "Converters",
        [
            ("`U8ToF32`, `shift`", "u8_to_f32::steps[shift]"),
            ("`I16ToF32`", "i16_to_f32::steps"),
        ],
    ),
    (
        "Oscillator and mixer",
        [
            ("`LO`", "lo::steps"),
            ("`LO`, mixing a block down", "lo::mix_down[n=3500]"),
        ],
    ),
    (
        "FIR filter",
        [
            ("15 real taps", "fir::execute[taps=15,real]"),
            ("15 complex taps", "fir::execute[taps=15,complex]"),
            ("63 real taps", "fir::execute[taps=63,real]"),
            ("63 complex taps", "fir::execute[taps=63,complex]"),
            ("255 real taps", "fir::execute[taps=255,real]"),
            ("255 complex taps", "fir::execute[taps=255,complex]"),
        ],
    ),
    (
        "Rate change, `RateConverter`",
        [
            ("to 1/2", "RateConverter::HB(0.5)"),
            ("to 1/4", "RateConverter::HB2(0.25)"),
            ("to 1/8", "RateConverter::CIC(0.125)"),
            ("to 1/8, `compensate=True`", "RateConverter::CIC+FIR(0.125)"),
            ("to 1/10", "RateConverter::CIC+Rs(0.1)"),
            ("to 1/10, `compensate=True`", "RateConverter::CIC+FIR+Rs(0.1)"),
            ("to 1/3", "RateConverter::Resamp(1/3)"),
            ("to 2x", "RateConverter::Interp(2.0)"),
        ],
    ),
    (
        "`FFT`",
        [
            ("256 points", "fft::execute_cf32[n=256]"),
            ("1,024 points", "fft::execute_cf32[n=1024]"),
            ("4,096 points", "fft::execute_cf32[n=4096]"),
            ("16,384 points", "fft::execute_cf32[n=16384]"),
            ("65,536 points", "fft::execute_cf32[n=65536]"),
        ],
    ),
    (
        "`FFT2D`",
        [
            ("64 x 64", "fft2d::execute_cf32[64x64]"),
            ("64 x 128", "fft2d::execute_cf32[64x128]"),
            ("256 x 256", "fft2d::execute_cf32[256x256]"),
            ("512 x 512", "fft2d::execute_cf32[512x512]"),
        ],
    ),
    (
        "4,096 columns of a 256 x 4,096 grid",
        [
            ("a loop, one column a call", "fft::many_cols_loop[256x4096]"),
            ("one batched call", "fft::many_cols[256x4096]"),
            (
                "one batched call, 2 threads",
                "fft::many_cols[256x4096,threads=2]",
            ),
            (
                "one batched call, 4 threads",
                "fft::many_cols[256x4096,threads=4]",
            ),
        ],
    ),
    (
        "4 new rows a call, 64 x 64",
        [
            ("the 4 rows alone", "fft2d::new_rows[4 of 64x64]"),
            (
                "the 4 rows, then all columns",
                "fft2d::new_rows_cols[4 of 64x64]",
            ),
            ("the whole grid again", "fft2d::new_rows_grid[4 of 64x64]"),
        ],
    ),
    (
        "4 new rows a call, 64 x 128",
        [
            ("the 4 rows alone", "fft2d::new_rows[4 of 64x128]"),
            (
                "the 4 rows, then all columns",
                "fft2d::new_rows_cols[4 of 64x128]",
            ),
            ("the whole grid again", "fft2d::new_rows_grid[4 of 64x128]"),
        ],
    ),
)


def _say(text: str) -> None:
    print(text, flush=True)


def _git(*args: str) -> str:
    return subprocess.run(
        ["git", *args], cwd=REPO, check=True, capture_output=True, text=True
    ).stdout.strip()


def build(tree: Path, jobs: int) -> dict:
    """Build the benchmarks in ``tree``; ``{component: binary}``."""
    targets = [f"bench_{c}_core" for c in COMPONENTS]
    _say(f"building {len(targets)} benchmarks in {tree}")
    subprocess.run(
        [
            "cmake",
            "-S",
            str(REPO),
            "-B",
            str(tree),
            "-DCMAKE_BUILD_TYPE=Release",
            "-DBUILD_PYTHON=OFF",
            "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
        ],
        check=True,
        stdout=subprocess.DEVNULL,
    )
    subprocess.run(
        [
            "cmake",
            "--build",
            str(tree),
            "--parallel",
            str(jobs),
            "--target",
            *targets,
        ],
        check=True,
        stdout=subprocess.DEVNULL,
    )
    found = {}
    for c, t in zip(COMPONENTS, targets):
        hits = [p for p in tree.rglob(t) if p.is_file()]
        if len(hits) != 1:
            raise SystemExit(f"bench-board: {len(hits)} binaries named {t}")
        found[c] = hits[0]
    return found


def run_one(component: str, binary: Path) -> dict:
    """Run one benchmark in a directory of its own; the JSON it writes, its
    rows named as a published set names them."""
    with tempfile.TemporaryDirectory() as d:
        r = subprocess.run(
            [str(binary)], cwd=d, capture_output=True, text=True
        )
        if r.returncode:
            raise SystemExit(
                f"bench-board: {binary.name} exited {r.returncode}\n"
                f"{r.stdout[-2000:]}{r.stderr[-2000:]}"
            )
        snap = json.loads((Path(d) / f"{binary.name}.json").read_text())
    snap["benchmarks"] = [
        {k: v for k, v in named.items() if k != "component"}
        for b in snap["benchmarks"]
        for named in [jm_qualified("c", {**b, "component": component})]
    ]
    return snap


def cmd_measure(version: str, rounds: int, jobs: int, root: Path) -> int:
    """Build, run every round, write the file."""
    if platform.machine().lower() not in ("aarch64", "arm64"):
        raise SystemExit(
            f"bench-board: this machine is {platform.machine()}, and the "
            "page calls these numbers a Cortex-A53 board's. Run it there."
        )
    if _git("status", "--porcelain", "--untracked-files=no"):
        raise SystemExit(
            "bench-board: this checkout has edits to tracked files, so the "
            "commit it records would not be what was measured. Commit or "
            "undo them first."
        )
    commit = _git("rev-parse", "--short=9", "HEAD")
    at = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    bins = build(root / KIND, jobs)
    snaps = []
    t0 = time.monotonic()
    for r in range(rounds):
        got = []
        for i, c in enumerate(COMPONENTS, 1):
            t1 = time.monotonic()
            got.append(run_one(c, bins[c]))
            now = time.monotonic()
            _say(
                f"round {r + 1}/{rounds}  {i:2d}/{len(COMPONENTS)}  "
                f"{c:22s} {now - t1:6.1f} s   {(now - t0) / 60:5.1f} min"
            )
        whole = dict(got[0])
        whole["benchmarks"] = [b for g in got for b in g["benchmarks"]]
        snaps.append(whole)
    snap = _merge_best(snaps)
    compiler, flags = build_info(str(root), KIND)
    machine = snap.get("machine_info") or {}
    meta = collect_meta(machine, compiler, flags, commit, at)
    # a C benchmark uses neither python nor numpy
    unused = ("python", "numpy")
    meta = {n: v for n, v in meta.items() if v is not None and n not in unused}
    snap["doppler_meta"] = {**meta, "version": version, "rounds": rounds}
    text = json.dumps(publishable(snap), indent=1, sort_keys=True)
    out = root / f"{KIND}.json"
    out.write_text(text + "\n", encoding="utf-8")
    _say(f"wrote {out}, {len(snap['benchmarks'])} rows")
    _say(f"commit it as {BOARD}/{KIND}.json")
    _say(f"measured in {(time.monotonic() - t0) / 60:.1f} min")
    return 0


def rates(benches: list, labels: dict) -> dict:
    """``{row id: millions of samples (or its own unit) a second}``.

    The conversion is the benchmark page's own: seconds per recorded unit,
    times the samples one unit is.

    >>> b = {
    ...     "name": "fir::x",
    ...     "stats": {"mean": 2e-3, "iterations": 1000},
    ...     "extra_info": {"unit": "sample"},
    ... }
    >>> rates([b], {})
    {'fir::x': (0.5, 'Sa')}
    """
    out = {}
    for b in benches:
        rid = row_id("c", b)
        spu = seconds_per_unit("c", b)
        if spu is None:
            continue
        unit = (b.get("extra_info") or {}).get("unit")
        n, dom, _ = rate_of(rid, unit, labels.get(rid))
        if dom:
            out[rid[2:]] = (n / spu[0] / 1e6, dom)
    return out


def fmt(v) -> str:
    """Three digits, whatever the size.

    >>> [fmt(x) for x in (0.8213, 26.51, 670.4, 13977.0, None)]
    ['0.82', '26.5', '670', '13,977', '—']
    """
    if v is None:
        return "—"
    return f"{v:.2f}" if v < 1 else f"{v:.1f}" if v < 100 else f"{v:,.0f}"


def table(head: list, rows: list, numbers: int) -> list:
    """A padded Markdown table as the repo's formatter leaves one: the first
    column reads left, the next ``numbers`` right, any after them left.

    >>> table(["a", "b", "c"], [["x", "10", "y"]], 1)
    ['| a   |   b | c   |', '| --- | --: | --- |', '| x   |  10 | y   |']
    """
    w = [max(3, *(len(r[i]) for r in [head, *rows])) for i in range(len(head))]
    right = [1 <= i <= numbers for i in range(len(head))]
    rule = ["-" * (n - 1) + (":" if r else "-") for n, r in zip(w, right)]
    return [
        "| "
        + " | ".join(
            c.rjust(n) if r else c.ljust(n) for c, n, r in zip(cs, w, right)
        )
        + " |"
        for cs in [head, rule, *rows]
    ]


def load(root: Path) -> dict:
    """The committed board file and the newest release's desktop rows."""
    labels = read_labels(str(root))
    snap = json.loads((root / BOARD / f"{KIND}.json").read_text("utf-8"))
    version, builds, _ = _raw_releases(str(root / PUBLISHED))[-1]
    return {
        "board": rates(snap["benchmarks"], labels),
        "meta": snap["doppler_meta"],
        "version": version,
        "desk": rates(builds[KIND]["c"], labels),
        "labels": labels,
    }


def heads(d: dict) -> list:
    """The two number columns' headings, each with its version."""
    return [f"UNO Q, v{d['meta']['version']}", f"desktop, {d['version']}"]


def cells(d: dict, rid: str) -> list:
    """One row's two rates."""
    cols = (d["board"], d["desk"])
    return [fmt(c[rid][0] if rid in c else None) for c in cols]


def render_table(d: dict) -> str:
    """What stands between the page's markers: the day of the run, the table.

    The day comes from the measurement, so no release has to type it.
    """
    rows = []
    for group, members in ROWS:
        rows.append([f"**{group}**", "", ""])
        for what, rid in members:
            if rid not in d["board"]:
                raise SystemExit(f"bench-board: no measured row {rid}")
            if d["board"][rid][1] != "Sa":
                raise SystemExit(
                    f"bench-board: {rid} counts {d['board'][rid][1]}, and "
                    "the page's table is in MSa/s"
                )
            rows.append([what, *cells(d, rid)])
    day = d["meta"]["measured_at"][:10]
    lines = table(["MSa/s", *heads(d)], rows, 2)
    return "\n".join([f"Measured on the board on {day}:", "", *lines])


def render_all(d: dict) -> str:
    """Every row measured on the board, by its benchmark's name."""
    m = d["meta"]
    names = {"Sa": "MSa/s"}
    rows = []
    for rid, (_, dom) in sorted(d["board"].items()):
        unit = names.get(dom, f"M{dom}/s")
        label = d["labels"].get("c:" + rid, {}).get("name", "")
        rows.append([f"`{rid}`", *cells(d, rid), unit, label])
    head = ["row", *heads(d), "unit", "what"]
    lines = table(head, rows, 2)
    return "\n".join(
        [
            "<!-- generated by `make bench-board-docs`"
            " (scripts/bench_board.py); don't hand-edit -->",
            "",
            "# Every row measured on the Arduino UNO Q",
            "",
            f"doppler {m['version']} at `{m['commit']}`, measured"
            f" {m['measured_at'][:10]}: {m['compiler']}, clock governor"
            f" `{m.get('cpu_governor', '?')}`, the fastest of"
            f" {m['rounds']} rounds.",
            "",
            *lines,
            "",
        ]
    )


def cmd_page(check: bool, root: Path = REPO) -> int:
    """Write the page's table and the full list, or compare both."""
    d = load(root)
    texts = {p: p.read_text(encoding="utf-8") for p in root.glob(PAGES)}
    pages = [p for p, t in texts.items() if START in t or END in t]
    if len(pages) != 1 or any(
        texts[pages[0]].count(mark) != 1 for mark in (START, END)
    ):
        print(
            f"bench-board: {len(pages)} of {PAGES} hold a table's markers; "
            f"it takes one page, with one {START} and one {END}"
        )
        return 1
    page = pages[0]
    old = texts[page]
    a, rest = old.split(START)
    b = rest.split(END)[1]
    want = {
        page: f"{a}{START}\n\n{render_table(d)}\n\n{END}{b}",
        root / BOARD / "README.md": render_all(d),
    }
    bad = 0
    for path, text in want.items():
        have = path.read_text(encoding="utf-8") if path.exists() else None
        name = path.relative_to(root)
        if have == text:
            print(f"bench-board: {name} matches the measurements")
        elif check:
            bad = 1
            print(
                f"bench-board: {name} is not what {BOARD}/{KIND}.json and the "
                "newest release say -- run `make bench-board-docs`"
            )
        else:
            path.write_text(text, encoding="utf-8")
            print(f"wrote {name}")
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("measure", help="build and run, on the board")
    m.add_argument("version", help="the release this is measured for, X.Y.Z")
    m.add_argument("--rounds", type=int, default=ROUNDS)
    m.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    m.add_argument("--build-root", default="build/bench-board")
    g = sub.add_parser("page", help="draw the table from the committed files")
    g.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.cmd == "page":
        return cmd_page(a.check)
    root = (REPO / a.build_root).resolve()
    return cmd_measure(a.version.removeprefix("v"), a.rounds, a.jobs, root)


if __name__ == "__main__":
    sys.exit(main())

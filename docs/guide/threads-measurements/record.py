"""Render the threads guide's tables from the pool rod's runs, one a machine.

``docs/guide/threads.md`` quotes ``native/validation/dp_parallel_rod.c``
(what a fan-out costs and from how much work it pays) and
``scripts/pool_rod_python.py`` (the same question of a Python executor).
``<machine>.json`` beside this file keeps one machine's run of both:

- ``stamp``: when, on which processor, from which commit and with which
  toolchain (``_record_blocks.run_stamp``);
- ``rod`` and ``python``: each run's document without its cells, which are
  megabytes and which no table reads. How many cells a run had, and how many
  it could not hold to their work, are kept.

The machines are ``MACHINES``. The first is the one measured for every
release: ``scripts/check_release_freshness.py`` reads its stamp. Every table
is this file's output, held between ``<!-- threads:<block>:start -->`` and
``:end`` markers, so a cell cannot be edited by hand. Data from a dirty tree
is refused.

Usage::

    python record.py measure MACHINE              # run both rods (an hour)
    python record.py keep MACHINE ROD PY --tree D # or keep a finished run
    python record.py                              # print the blocks
    python record.py --write                      # rewrite them in the page
    python record.py --check                      # fail when they differ

    python record.py example NAME                 # the two-pass example

``example`` runs ``native/validation/threads_two_pass.c`` ``RUNS`` times in
a row on this machine and keeps every run in ``two-pass-<name>.json``. The
machines are ``EXAMPLES``: each is one machine in one session, because two
of the same processor did not agree.

``keep`` is for a run taken by hand in the checkout ``D`` the binary was
built in: its stamp is ``D``'s, and a run that names another commit, or a
tree with edits, is refused.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "design"))
import _record_blocks as blocks
from _record_blocks import table

DATA = Path(__file__).resolve().parent
ROOT = DATA.parents[2]
PAGE = DATA.parent / "threads.md"
SCRIPT = "docs/guide/threads-measurements/record.py"
SOURCE = Path("native/validation/dp_parallel_rod.c")
VALIDATOR = Path("build/native/validation/validate_dp_parallel_rod")
PYTHON_ROD = Path("scripts/pool_rod_python.py")

#: The machines a reader is shown, by file name. The first is the release's.
MACHINES = {
    "native-x86": "x86, Linux",
    "wsl2-x86": "x86, WSL2",
    "arm-board": "four-core ARM board, Linux",
    "wsl2-arm": "18-core ARM laptop, WSL2",
}
#: The two-pass example's machines, one file each. A letter and no more: the
#: processor, its CPUs and WSL2 come from the run's stamp, so no name can
#: disagree with them.
EXAMPLES = ("a", "b", "c", "d")
EXAMPLE_SOURCE = Path("native/validation/threads_two_pass.c")
EXAMPLE = Path("build/native/validation/validate_threads_two_pass")
#: Processes a machine runs, one after the other: the ranges are over these.
RUNS = 6
#: The idle gaps shown: back to back, and the two a frame rate leaves.
GAPS_US = {
    0: "back to back",
    1000: "after 1 ms idle",
    10000: "after 10 ms idle",
}

Doc = dict[str, Any]


def trim(doc: Doc) -> Doc:
    """A rod's document without its cells, and what they came to."""
    out = {k: v for k, v in doc.items() if k not in ("cells", "structure")}
    out["cells"] = len(doc["cells"])
    out["cells_unheld"] = sum(not c.get("held", True) for c in doc["cells"])
    return out


def keep(machine: str, rod: Doc, python: Doc, stamp: Doc) -> None:
    """Write one machine's file, refusing a run that is not its stamp's."""
    if rod["build"]["mode"] != "full" or rod["build"]["passes"] < 3:
        raise SystemExit("the record is a --full run of 3 passes or more")
    if rod["build"]["commit"] != stamp["commit"]:
        raise SystemExit(
            f"the rod ran at {rod['build']['commit']} and the tree is at "
            f"{stamp['commit']}: measure again, or name the tree it ran in"
        )
    if stamp["dirty"]:
        raise SystemExit("a run from a dirty tree is refused")
    wrong = [
        s
        for s in rod["structure"]
        if s["calls_wrong"] or s["bytes_wrong"] or s["late"]
    ]
    if wrong:
        raise SystemExit(f"the rod broke the contract it measures: {wrong}")
    doc = {"stamp": stamp, "rod": trim(rod), "python": trim(python)}
    path = DATA / f"{machine}.json"
    path.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    print(f"{path.name}: {doc['rod']['cells']} cells, at {stamp['commit']}")


def _out(argv: list[str]) -> bytes:
    """A command's stdout; its stderr, the rod's table, goes to ours."""
    return subprocess.run(argv, stdout=subprocess.PIPE, check=True).stdout


def measure(machine: str) -> None:
    """Run both rods on this machine, one after the other, and keep them."""
    stamp = blocks.run_stamp(ROOT, ROOT / VALIDATOR, ROOT / SOURCE)
    if stamp["dirty"]:
        raise SystemExit("commit first: a run from a dirty tree is refused")
    binary, commit = str(ROOT / VALIDATOR), stamp["commit"]
    runs = [
        [binary, "--full", "--emit", "--commit", commit],
        [sys.executable, str(ROOT / PYTHON_ROD), "--emit"],
    ]
    rod, python = (json.loads(_out(r)) for r in runs)
    stamp["load_after"] = blocks.load_avg()
    keep(machine, rod, python, stamp)


def on_wsl2() -> bool:
    """Whether this kernel is WSL2's, which names Microsoft."""
    version = Path("/proc/version")
    return (
        version.exists()
        and "microsoft" in version.read_text(encoding="utf-8").lower()
    )


def example(name: str) -> None:
    """Run the two-pass example ``RUNS`` times here, and keep every run."""
    stamp = blocks.run_stamp(ROOT, ROOT / EXAMPLE, ROOT / EXAMPLE_SOURCE)
    if stamp["dirty"]:
        raise SystemExit("commit first: a run from a dirty tree is refused")
    stamp["wsl2"] = on_wsl2()
    # The harness by content: a rebase renames the commit and not this.
    stamp["harness"] = blocks.git(
        ROOT, "rev-parse", "--short=9", f"HEAD:{EXAMPLE_SOURCE.as_posix()}"
    )
    argv = [str(ROOT / EXAMPLE), "--emit"]
    runs = [json.loads(_out(argv)) for _ in range(RUNS)]
    stamp["load_after"] = blocks.load_avg()
    path = DATA / f"two-pass-{name}.json"
    doc = {"stamp": stamp, "runs": runs}
    path.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    print(f"{path.name}: {len(runs)} runs, at {stamp['commit']}")


def load() -> dict[str, Doc]:
    """Each machine's run, held to a clean tree and a full toolchain."""
    return _load({name: f"{name}.json" for name in MACHINES})


def load_examples() -> dict[str, Doc]:
    """Each machine's two-pass runs, held to the harness as it is now.

    By content, comments included: the check cannot tell which edit moves a
    time, so any edit to the harness asks for all of ``EXAMPLES`` again.
    """
    runs = _load({name: f"two-pass-{name}.json" for name in EXAMPLES})
    now = blocks.git(ROOT, "hash-object", str(ROOT / EXAMPLE_SOURCE))
    old = [n for n, d in runs.items() if not now.startswith(_harness(d))]
    if old:
        raise SystemExit(
            f"{EXAMPLE_SOURCE.as_posix()} is {now[:9]} and the two-pass "
            f"records of {', '.join(old)} ran another version of it: on each "
            "of those machines run `make threads-example-record MACHINE=...`"
            ", or undo the edit"
        )
    return runs


def _harness(doc: Doc) -> str:
    """The harness a run names; one that names none matches nothing."""
    return str(doc["stamp"].get("harness") or "none")


def _load(files: dict[str, str]) -> dict[str, Doc]:
    out = {}
    for name, file in files.items():
        path = DATA / file
        doc = json.loads(path.read_text(encoding="utf-8"))
        blocks.require_toolchain(path.name, doc["stamp"])
        if doc["stamp"]["dirty"]:
            raise SystemExit(f"{path.name}: a dirty tree's run is refused")
        out[name] = doc
    return out


def _us(v: float | None) -> str:
    """A time to two figures, which is what the grid's steps support."""
    if v is None:
        return "—"
    return f"{v:.2g}" if v < 10 else f"{float(f'{v:.2g}'):,.0f}"


def _share(b: Doc) -> str:
    """The upper step of a break-even, and its range over the passes."""
    if b["share_us"] is None:
        return "never"
    got = [v for v in b.get("share_us_by_pass", []) if v is not None]
    lo, hi = _us(min(got, default=b["share_us"])), _us(b["share_us"])
    return hi if lo == hi else f"{lo} to {hi}"


def _break_even(run: Doc, primitive: str, gaps: list[int]) -> list[list[str]]:
    by = {
        (b["threads"], b["gap_us"]): b
        for b in run["break_even"]
        if b["primitive"] == primitive
    }
    return [
        [str(t), *(_share(by[t, g]) if (t, g) in by else "—" for g in gaps)]
        for t in sorted({t for t, _ in by})
    ]


def pays(primitive: str, part: str) -> Any:
    """The table of one way to fan out, every machine in it."""

    def render(docs: dict[str, Doc]) -> str:
        # Only the gaps this program measured: the Python one has no 10 ms.
        timed = {
            b["gap_us"]
            for doc in docs.values()
            for b in doc[part]["break_even"]
            if b["primitive"] == primitive
        }
        gaps = [g for g in GAPS_US if g in timed]
        rows = [
            [MACHINES[name], *row]
            for name, doc in docs.items()
            for row in _break_even(doc[part], primitive, gaps)
        ]
        heads = [GAPS_US[g] for g in gaps]
        return table(["machine", "threads", *heads], rows)

    return render


def life(docs: dict[str, Doc]) -> str:
    """What the threads themselves cost, per helper."""
    rows = [
        [
            MACHINES[name],
            str(r["threads"]),
            _us(r["pool_create_per_helper_us"]),
            _us(r["pool_destroy_per_helper_us"]),
            _us(r["parallel_for_per_helper_us"]),
        ]
        for name, doc in docs.items()
        for r in doc["rod"]["lifecycle"]
    ]
    return table(
        [
            "machine",
            "threads",
            "make a pool",
            "destroy it",
            "`dp_parallel_for`, every call",
        ],
        rows,
    )


def stamps(docs: dict[str, Doc]) -> str:
    """Where each run was taken, and what it could not hold."""
    rows = []
    for name, doc in docs.items():
        s, r = doc["stamp"], doc["rod"]
        rows.append(
            [
                MACHINES[name],
                f"{s['cpu_model']}, {s['cpu_threads']} threads",
                f"{s['date_utc']} UTC",
                f"`{s['commit']}`",
                blocks.tc_cell(s),
                f"{r['cells_unheld']} of {r['cells']:,}",
            ]
        )
    return table(
        [
            "machine",
            "processor",
            "when",
            "commit",
            "toolchain",
            "cells left out",
        ],
        rows,
    )


def _over_runs(values: list[float]) -> str:
    """The least and the most of one figure over a machine's runs."""
    lo, hi = f"{min(values):.0f}", f"{max(values):.0f}"
    return lo if lo == hi else f"{lo} to {hi}"


def verdict(a: list[float], b: list[float]) -> str:
    """What ``a`` is beside ``b``, over their runs; ranges that meet are level.

    >>> verdict([80, 90], [100, 110]), verdict([80, 100], [100, 110])
    ('faster', 'level')
    >>> verdict([120, 130], [100, 110])
    'slower'
    """
    if max(a) < min(b):
        return "faster"
    return "slower" if min(a) > max(b) else "level"


def _calls(doc: Doc, key: str) -> dict[tuple[int, bool], list[float]]:
    """One figure of every run, by thread count and whether the band split."""
    got: dict[tuple[int, bool], list[float]] = {}
    for run in doc["runs"]:
        for c in run["call"]:
            at = (c["threads"], c["band_threads"] > 1)
            got.setdefault(at, []).append(c[key])
    return got


def example_calls(docs: dict[str, Doc]) -> str:
    """The whole call: one thread, both passes split, the rows only."""
    rows = []
    for name, doc in docs.items():
        mid, best = _calls(doc, "median_us"), _calls(doc, "least_us")
        one = mid[1, False]
        rows.append([name.upper(), "1", _over_runs(one), "", "", ""])
        rows[-1][-1] = _over_runs(best[1, False])
        for t in sorted({t for t, _ in mid} - {1}):
            both, only = mid[t, True], mid[t, False]
            rows.append(
                [
                    name.upper(),
                    str(t),
                    f"{_over_runs(both)}, {verdict(both, one)}",
                    f"{_over_runs(only)}, {verdict(only, one)}",
                    verdict(only, both),
                    _over_runs(best[t, True]),
                ]
            )
    heads = ["both passes split", "rows only", "rows only against both"]
    return table(["machine", "threads", *heads, "best call, both split"], rows)


def example_tally(docs: dict[str, Doc]) -> str:
    """How many rows of the table above say each word.

    The guide says in words that from 4 threads up the rows alone were never
    slower than splitting both, so a record that says otherwise is refused.
    """
    rows = []
    for label, few in (("2", True), ("4 or more", False)):
        for against in ("both passes split", "one thread"):
            words = []
            for doc in docs.values():
                mid = _calls(doc, "median_us")
                for t in {t for t, _ in mid} - {1}:
                    if (t == 2) == few:
                        other = (t, True) if "both" in against else (1, False)
                        words.append(verdict(mid[t, False], mid[other]))
            tally = [words.count(w) for w in ("faster", "level", "slower")]
            if not few and "both" in against and tally[2]:
                raise SystemExit(
                    "the guide says that from 4 threads up the rows alone "
                    "were never slower than both passes split, and "
                    f"{tally[2]} row(s) say they were: reword it"
                )
            rows.append([label, against, *map(str, tally)])
    heads = ["threads", "rows only, against", "faster", "level", "slower"]
    return table(heads, rows)


def example_modes(docs: dict[str, Doc]) -> str:
    """Each run's median with the rows alone split in two, in run order."""
    rows = [
        [
            name.upper(),
            _over_runs(mid[1, False]),
            ", ".join(f"{v:.0f}" for v in mid[2, False]),
        ]
        for name, doc in docs.items()
        for mid in (_calls(doc, "median_us"),)
    ]
    return table(["machine", "one thread", "rows only at 2, each run"], rows)


def example_wake(docs: dict[str, Doc]) -> str:
    """The same work twice after a wake, by a helper and by the caller."""
    rows = [
        [
            name.upper(),
            *(
                _over_runs([r["wake"][who][k] for r in doc["runs"]])
                for who in ("helper", "caller")
                for k in ("first_us", "second_us")
            ),
        ]
        for name, doc in docs.items()
    ]
    heads = ["helper, first", "helper, second", "caller, first"]
    return table(["machine", *heads, "caller, second"], rows)


def example_stamps(docs: dict[str, Doc]) -> str:
    """Which machine each letter is, and the session it was run in."""
    rows = [
        [
            name.upper(),
            f"{s['cpu_model']}, {s['cpu_threads']} CPUs"
            + (", WSL2" if s["wsl2"] else ""),
            f"{s['date_utc']} UTC",
            f"`{s['harness']}`",
            str(len(doc["runs"])),
            f"{s['load_before'][0]:.2f}, {s['load_after'][0]:.2f}",
        ]
        for name, doc in docs.items()
        for s in (doc["stamp"],)
    ]
    heads = ["machine", "processor", "when", "harness", "runs"]
    return table([*heads, "load before, after"], rows)


BLOCKS = {
    "pool": pays("pool", "rod"),
    "parallel-for": pays("parallel_for", "rod"),
    "executor": pays("caller_runs_one", "python"),
    "lifecycle": life,
    "stamp": stamps,
}
EXAMPLE_BLOCKS = {
    "two-pass-machines": example_stamps,
    "two-pass": example_calls,
    "two-pass-tally": example_tally,
    "two-pass-modes": example_modes,
    "two-pass-wake": example_wake,
}


def render() -> dict[str, str]:
    docs = load()
    runs = load_examples()
    return {name: f(docs) for name, f in BLOCKS.items()} | {
        name: f(runs) for name, f in EXAMPLE_BLOCKS.items()
    }


def main(argv: list[str]) -> int:
    if not argv or argv[0] not in ("measure", "keep", "example"):
        return blocks.main(
            PAGE, "threads", "threads guide", SCRIPT, render, __doc__ or ""
        )
    ap = argparse.ArgumentParser(prog="record.py")
    ap.add_argument("what")
    names = EXAMPLES if argv[0] == "example" else MACHINES
    ap.add_argument("machine", choices=names)
    if argv[0] == "keep":
        ap.add_argument("rod", type=Path)
        ap.add_argument("python", type=Path)
        ap.add_argument("--tree", type=Path, default=ROOT)
    a = ap.parse_args(argv)
    if a.what == "measure":
        measure(a.machine)
        return 0
    if a.what == "example":
        example(a.machine)
        return 0
    tree = a.tree.resolve()
    stamp = blocks.run_stamp(tree, tree / VALIDATOR, tree / SOURCE)
    rod, python = (
        json.loads(p.read_text(encoding="utf-8")) for p in (a.rod, a.python)
    )
    keep(a.machine, rod, python, stamp)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

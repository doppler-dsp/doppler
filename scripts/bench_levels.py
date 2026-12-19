#!/usr/bin/env python3
"""Which C benchmark rows answer at more than one level (`make bench-levels`).

The same binary on one machine can read a different floor per process: one
start's minimum for a row lands at one level, and a fresh start may land at
another. #3653 measured this: an interleaver row whose run-time-sized memcpy
call reads one of two levels, depending on the process. A release keeps the
minimum over the passes it measured a row in (up to K, and fewer for a row
that did not move), so its published number depends on which levels those
passes happened to draw. This report finds the rows where that happens.

It runs every C bench binary of the current build ``N`` times (default 30),
each start a fresh process pinned to the fastest core class, as a release
pins (`bench_report.fastest_cpus`). For each row it takes each start's
minimum, sorts those, and splits them into clusters: a new cluster begins
wherever a value is more than ``GAP`` (5 percent) above the one before it. A
cluster of ``MIN_SIZE`` (2) or more starts is a level. A row with two or more
levels is flagged, and the table gives each level's range and start count.

Rows whose lowest start minimum is under 1 microsecond go in their own table.
At that scale a 5 percent gap is inside run-to-run noise: #3653's M3 runs read
fft n=256 at 0.27, 0.29 and 0.31 us, so a split there says less about the code.

The raw per-start values are the record, and they are committed. A run
replaces ``benchmarks/levels/raw/<variant>.json`` (one file per build variant,
``portable`` or ``native``), which carries its own metadata: the commit
measured, the CPU model, the pinned cpus, the starts and the date. No hostname
is written. The committed ``benchmarks/levels.toml`` is generated from those
files, and ``--check`` (run by ``make lint``) regenerates it and fails on any
difference, and on a raw file that names no commit. So the table can be read
without measuring, and an edited value cannot survive lint.

This is a report, not a gate on performance: a run exits 0 whenever it
measured. It refuses (exit 2, nothing written) on a machine the release would
refuse, on a build whose variant disagrees with ``--variant``, on a tree with
tracked changes (the commit it records would not be what it measured), and
when the build has no C benchmark binary.

Usage::

    make bench-levels VARIANT=portable      # N=30, every C bench binary
    make bench-levels VARIANT=native N=10 COMPONENTS="fir nco"
    python scripts/bench_levels.py --reprint FILE  # FILE: a raw file
    python scripts/bench_levels.py --check  # the lint gate
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bench_report import (
    cmake_cache_value,
    fastest_cpus,
    machine_not_ready,
    run_root,
)

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
#: The committed raw values, one file per variant, and the table generated
#: from them.
RAW_DIR = os.path.join(REPO, "benchmarks", "levels", "raw")
TOML_PATH = os.path.join(REPO, "benchmarks", "levels.toml")
VARIANTS = ("portable", "native")
#: A gap above this fraction between neighbours separates two levels.
GAP = 0.05
#: The fewest starts a level must hold to count, so one start cannot flag.
MIN_SIZE = 2
#: Below this, a row's lowest minimum is in the noise band of the gap, so the
#: row is reported in its own table.
FAST_S = 1e-6
_SHA = re.compile(r"[0-9a-f]{40}")


def _clusters(values, gap: float = GAP, min_size: int = MIN_SIZE):
    """The sorted values, split into clusters that are big enough to count.

    >>> _clusters([1.0, 1.0, 2.0])
    [[1.0, 1.0]]
    """
    vals = sorted(v for v in values if v > 0)
    if not vals:
        return []
    groups = [[vals[0]]]
    for prev, v in zip(vals, vals[1:]):
        if v > prev * (1 + gap):
            groups.append([v])
        else:
            groups[-1].append(v)
    return [g for g in groups if len(g) >= min_size]


def levels(values, gap: float = GAP, min_size: int = MIN_SIZE) -> list[int]:
    """Sizes of the clusters ``values`` split into, if big enough to count.

    Sorted, the values split wherever the next is more than ``gap`` above the
    previous. Only clusters of ``min_size`` or more count as levels, so a
    single outlier start is not a level and does not flag a row.

    >>> levels([1.0] * 10 + [1.2] * 10)
    [10, 10]
    >>> levels([1.0] * 29 + [1.5])  # one interrupted start
    [29]
    >>> levels([1.0] * 9 + [1.01] * 9)  # 1 percent apart: one level
    [18]
    >>> levels([1.0, 1.0, 2.0, 2.0])  # two starts each side: two levels
    [2, 2]
    >>> levels([])
    []
    """
    return [len(g) for g in _clusters(values, gap, min_size)]


def spans(values, gap: float = GAP, min_size: int = MIN_SIZE):
    """Each level as ``(lowest, highest, count)``, in seconds.

    >>> spans([1.0] * 10 + [1.2] * 10)
    [(1.0, 1.0, 10), (1.2, 1.2, 10)]
    """
    return [(g[0], g[-1], len(g)) for g in _clusters(values, gap, min_size)]


def flagged(rows: dict[str, list[float]]) -> dict[str, list[int]]:
    """Each row whose per-start minimums hold more than one level, with the
    sizes of those levels.

    >>> flagged({"a": [1.0] * 10, "b": [1.0] * 10 + [1.2] * 10})
    {'b': [10, 10]}
    """
    out = {}
    for name, values in rows.items():
        sizes = levels(values)
        if len(sizes) > 1:
            out[name] = sizes
    return out


def split_fast(hits: list[str], values: dict[str, list[float]]):
    """Separate flagged rows into ``(a microsecond or more, under one)``.

    A row is under a microsecond when its lowest start minimum is below
    `FAST_S`.

    >>> values = {"a": [2e-6, 3e-6, 3e-6], "b": [2e-7, 3e-7, 3e-7]}
    >>> split_fast(["a", "b"], values)
    (['a'], ['b'])
    """
    slow, fast = [], []
    for name in hits:
        lowest = min(v for v in values[name] if v > 0)
        (fast if lowest < FAST_S else slow).append(name)
    return slow, fast


def find_binaries(build: str, components=None) -> dict[str, Path]:
    """The built C bench binaries under ``build``, by component name.

    The build tree mirrors the source tree, so the binary sits wherever cmake
    put it. A recursive scan finds it wherever that is (jm's own fallback),
    skipping cmake's scratch tree and anything not executable.

    >>> find_binaries("/nonexistent")
    {}
    """
    found = {}
    root = Path(build)
    if not root.is_dir():
        return found
    for p in sorted(root.rglob("bench_*_core")):
        if not p.is_file() or "CMakeFiles" in p.parts:
            continue
        if not os.access(p, os.X_OK):
            continue
        comp = p.name[len("bench_") : -len("_core")]
        if components and comp not in components:
            continue
        found.setdefault(comp, p)
    return found


def run_start(binary: Path, comp: str, cpus) -> dict[str, float] | None:
    """One fresh process of ``binary``; its per-row minimum in seconds.

    The binary writes ``bench_<comp>_core.json`` into its working directory,
    so each start runs in a new temporary one. Returns None when the process
    exits non-zero or writes no JSON: that start is dropped, not counted.
    """
    with tempfile.TemporaryDirectory() as tmp:
        r = subprocess.run(
            [str(binary.resolve())],
            cwd=tmp,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            preexec_fn=(lambda: os.sched_setaffinity(0, cpus))
            if cpus
            else None,
        )
        out = Path(tmp) / f"bench_{comp}_core.json"
        if r.returncode != 0 or not out.exists():
            return None
        data = json.loads(out.read_text(encoding="utf-8"))
    return {
        b["name"]: b["stats"]["min"]
        for b in data.get("benchmarks", [])
        if isinstance(b.get("stats", {}).get("min"), (int, float))
    }


def _row_line(name: str, values: list[float]) -> str:
    """One table row: the row, its level count, and each level's range in
    microseconds with its start count."""
    found = spans(values)
    # Three significant figures, trailing zeros kept: a level at 0.021 us and
    # one at 0.024 us must not both read 0.02.
    parts = [f"{lo * 1e6:#.3g}-{hi * 1e6:#.3g} x{n}" for lo, hi, n in found]
    return f"{name:<56} {len(found):>6}  " + " | ".join(parts)


def render(values: dict[str, list[float]], starts: int) -> str:
    """The two tables and the summary line, as the report prints them."""
    hits = sorted(flagged(values))
    slow, fast = split_fast(hits, values)
    header = f"{'row':<56} {'levels':>6}  level: range (us) x starts"
    out = [f"Flagged rows at a microsecond or more ({len(slow)}):", header]
    out += [_row_line(n, values[n]) for n in slow]
    out += [
        "",
        f"Flagged rows under a microsecond ({len(fast)}); a 5 percent gap "
        "is inside run-to-run noise here, so read these as a weaker signal:",
        header,
    ]
    out += [_row_line(n, values[n]) for n in fast]
    out.append(
        f"\n{len(hits)} of {len(values)} rows flagged across {starts} starts "
        f"(gap > {GAP:.0%}, levels of >= {MIN_SIZE})"
    )
    return "\n".join(out)


def _git(*args: str) -> str:
    """The stdout of one git command in the repository, stripped."""
    return subprocess.run(
        ["git", *args],
        cwd=REPO,
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()


#: The only tracked files a run writes: each variant's raw file and the table
#: generated from them. A run's second variant finds the first's writes here,
#: and must not be refused for them; any other tracked change still is.
OWN_OUTPUTS = frozenset(
    ["benchmarks/levels.toml"]
    + [f"benchmarks/levels/raw/{v}.json" for v in VARIANTS]
)


def foreign_changes(status: str) -> list[str]:
    """The lines of ``git status --porcelain`` that name a tracked file this
    tool does not write. Only those make the tree unfit to measure.

    >>> foreign_changes(" M benchmarks/levels.toml\\n M Makefile")
    [' M Makefile']
    """
    out = []
    for line in status.splitlines():
        path = line[3:]
        if path not in OWN_OUTPUTS:
            out.append(line)
    return out


def tracked_changes() -> list[str]:
    """Tracked files that differ from HEAD, other than the files this tool
    writes. Untracked files are not counted: a new file the build does not
    read cannot change what was measured."""
    status = _git("status", "--porcelain", "--untracked-files=no")
    return foreign_changes(status)


def replaces_record(components, failed: dict) -> bool:
    """Whether this run may replace the committed raw file.

    Only a full run may: every C bench binary, and every start kept. A run
    narrowed to some binaries, or one that dropped starts, is a partial record
    and would otherwise overwrite the whole table with less evidence.

    >>> replaces_record([], {})
    True
    >>> replaces_record(["fir"], {})
    False
    >>> replaces_record([], {"fir": 2})
    False
    """
    return not components and not failed


def _cpuinfo_model(text: str) -> str | None:
    """The first ``model name`` line of a /proc/cpuinfo text, if any."""
    for line in text.splitlines():
        if line.startswith("model name"):
            value = line.split(":", 1)[1].strip()
            if value:
                return value
    return None


def _lscpu_model(runner=subprocess.run) -> str | None:
    """lscpu's ``Model name``, read with LC_ALL=C so the label is English.

    An absent lscpu, a failing one, or a value lscpu leaves as ``-`` all
    contribute nothing, so the caller falls through to the next source.

    *runner* is the process runner, injected so a test can stand in for
    lscpu without a fake executable on PATH, which Windows cannot run.

    >>> isinstance(_lscpu_model(), (str, type(None)))
    True
    """
    try:
        run = runner(
            ["lscpu"],
            capture_output=True,
            text=True,
            env={**os.environ, "LC_ALL": "C"},
            timeout=10,
            check=False,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    if run.returncode != 0:
        return None
    for line in run.stdout.splitlines():
        if line.startswith("Model name:"):
            value = line.split(":", 1)[1].strip()
            if value not in ("", "-"):
                return value
    return None


def _raw_identifiers(text: str) -> str | None:
    """``implementer 0x.. part 0x..`` from the cpuinfo text, or None.

    The distinct implementers and parts found across all processors are
    joined with commas, so a big.LITTLE part reports both parts. No table
    decodes an identifier to a core name: this list is not maintained here,
    and the raw values say what the kernel reported.
    """
    impls: set[str] = set()
    parts: set[str] = set()
    for line in text.splitlines():
        key, sep, value = line.partition(":")
        if not sep:
            continue
        key, value = key.strip(), value.strip()
        if key == "CPU implementer" and value:
            impls.add(value)
        elif key == "CPU part" and value:
            parts.add(value)
    if not impls or not parts:
        return None
    return (
        f"implementer {','.join(sorted(impls))} part {','.join(sorted(parts))}"
    )


def _describes_host(cpuinfo: str | Path) -> bool:
    """Whether *cpuinfo* is the host's own /proc/cpuinfo.

    lscpu describes the host it runs on. A caller that passes some other
    cpuinfo file is describing a CPU that may not be this one, so the host's
    lscpu must not answer for it.

    >>> _describes_host("/proc/cpuinfo")
    True
    >>> _describes_host("/tmp/other-cpuinfo")
    False
    """
    return Path(cpuinfo) == Path("/proc/cpuinfo")


def cpu_model(
    cpuinfo: str | Path = "/proc/cpuinfo", *, lscpu=_lscpu_model
) -> str:
    """The CPU's identity string, from the first source that has one.

    The order is the one the record stamp and the benchmark labels both use,
    so they agree on one machine:

    1. the ``model name`` line of *cpuinfo*;
    2. lscpu's ``Model name``, with LC_ALL=C, when lscpu is on PATH and
       *cpuinfo* is the host's own /proc/cpuinfo (see :func:`_describes_host`);
       a caller's other file is not described by the host's lscpu;
    3. the raw ``CPU implementer`` and ``CPU part`` identifiers, which ARM
       kernels report in place of a name;
    4. ``"unknown"``.

    A CPU model string is not a hostname, so it is published as it stands.
    Nothing compares two runs by this value: it is written into the record
    and rendered, and a changed source changes the text, not any result.

    >>> isinstance(cpu_model("/nonexistent/cpuinfo"), str)
    True
    """
    try:
        text = Path(cpuinfo).read_text(encoding="utf-8")
    except OSError:
        text = ""
    return _identity(text, host=_describes_host(cpuinfo), lscpu=lscpu)


def _identity(text: str, *, host: bool, lscpu=_lscpu_model) -> str:
    """The identity of the cpuinfo *text*, given whether it is the host's.

    Split out of :func:`cpu_model` so the source order is testable on a
    string, without a file or a PATH. *host* says whether lscpu may answer.

    >>> _identity("model name: X", host=False)
    'X'
    >>> _identity("", host=False)
    'unknown'
    """
    return (
        _cpuinfo_model(text)
        or (lscpu() if host else None)
        or _raw_identifiers(text)
        or "unknown"
    )


def build_variant(build: str) -> str | None:
    """``"native"`` or ``"portable"``, as the build's CMake cache says, or
    None when the build is not configured.

    The cache is the record of what the build was configured for, so a run
    whose ``--variant`` disagrees with it is refused before anything runs.

    >>> build_variant("/nonexistent") is None
    True
    """
    value = cmake_cache_value(build, "DOPPLER_NATIVE")
    if value is None:
        return None
    return "native" if value == "ON" else "portable"


def _toml_str(text: str) -> str:
    """A TOML basic string. JSON's escapes are a subset of TOML's, so the
    row names (which hold quotes, colons and parentheses) come out valid.

    >>> _toml_str('c:x::"y"')
    '"c:x::\\\\"y\\\\""'
    """
    return json.dumps(text, ensure_ascii=True)


def render_toml(docs: dict[str, tuple[dict, str]]) -> str:
    """The committed table, generated from the raw documents.

    ``docs`` maps a variant to ``(document, sha256 of its file bytes)``. The
    digest is in the table, so an edit to any value of a raw file changes the
    regeneration even when the flagged rows and their levels do not move. The
    output is a pure function of the files: variants by name, rows by name,
    floats as their shortest round-trip repr, so the gate compares bytes.

    >>> doc = {
    ...     "meta": {
    ...         "commit": "0" * 40,
    ...         "date": "d",
    ...         "starts": 4,
    ...         "cpu_model": "m",
    ...         "pinned_cpus": [0],
    ...     },
    ...     "values": {"r": [1.0, 1.0, 2.0, 2.0]},
    ... }
    >>> print(render_toml({"portable": (doc, "ab")}).splitlines()[13])
    flagged = 1
    """
    out = [
        "# Generated by scripts/bench_levels.py from benchmarks/levels/raw/.",
        "# Do not edit: `make lint` regenerates it and fails on any change.",
        "# Times are seconds. A level is [lowest, highest, starts].",
        "",
    ]
    for variant in sorted(docs):
        doc, digest = docs[variant]
        # A malformed record must still render, so the gate can name the
        # field that is wrong rather than crash on it.
        meta = doc.get("meta", {})
        values = doc.get("values", {})
        hits = sorted(flagged(values))
        pinned = ", ".join(str(c) for c in meta.get("pinned_cpus", []))
        out += [
            f"[variant.{variant}]",
            f"raw_sha256 = {_toml_str(digest)}",
            f"commit = {_toml_str(str(meta.get('commit', '')))}",
            f"date = {_toml_str(str(meta.get('date', '')))}",
            f"cpu_model = {_toml_str(str(meta.get('cpu_model', '')))}",
            f"pinned_cpus = [{pinned}]",
            f"starts = {meta.get('starts', 0)}",
            f"migrated = {'true' if 'migration' in meta else 'false'}",
            f"rows = {len(values)}",
            f"flagged = {len(hits)}",
            "",
        ]
        for name in hits:
            levels_s = ", ".join(
                f"[{lo!r}, {hi!r}, {n}]" for lo, hi, n in spans(values[name])
            )
            out += [
                f"[[variant.{variant}.row]]",
                f"name = {_toml_str(name)}",
                f"levels = [{levels_s}]",
                "",
            ]
    return "\n".join(out).rstrip("\n") + "\n"


def load_raw(raw_dir: str = RAW_DIR) -> dict[str, tuple[dict, str]]:
    """Every raw document under ``raw_dir``, keyed by variant (the file's
    stem), each with the sha256 of its bytes. Raises on an unreadable file:
    the gate reports it, and a run never writes over it."""
    out = {}
    for p in sorted(Path(raw_dir).glob("*.json")):
        data = p.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        out[p.stem] = (json.loads(data.decode("utf-8")), digest)
    return out


def write_toml(raw_dir: str = RAW_DIR, toml_path: str = TOML_PATH) -> None:
    """Regenerate ``benchmarks/levels.toml`` from the raw documents."""
    Path(toml_path).write_bytes(render_toml(load_raw(raw_dir)).encode("utf-8"))


def check(raw_dir: str = RAW_DIR, toml_path: str = TOML_PATH) -> list[str]:
    """Every way the committed levels table disagrees with its record.

    Three failures, each named with the line that explains it: a raw file
    whose name and ``meta.variant`` disagree, a raw file that names no commit
    (40 hex digits), and a ``levels.toml`` whose bytes differ from its
    regeneration. The values are not re-measured here: the gate reads the
    record and nothing else.

    >>> check("/nonexistent/raw", "/nonexistent/levels.toml")
    ['no raw files under /nonexistent/raw']
    """
    try:
        docs = load_raw(raw_dir)
    except (OSError, ValueError) as exc:
        return [f"cannot read the raw files under {raw_dir}: {exc}"]
    problems: list[str] = []
    if not docs:
        problems.append(f"no raw files under {raw_dir}")
    for variant, (doc, _) in sorted(docs.items()):
        meta = doc.get("meta", {})
        if meta.get("variant") != variant:
            problems.append(
                f"{variant}.json: meta.variant is {meta.get('variant')!r}, "
                f"but the file is named for {variant!r}"
            )
        commit = meta.get("commit", "")
        if not isinstance(commit, str) or not _SHA.fullmatch(commit):
            problems.append(
                f"{variant}.json: meta.commit must name the commit measured "
                f"(40 hex digits), but it is {commit!r}"
            )
    if docs:
        want = render_toml(docs).encode("utf-8")
        path = Path(toml_path)
        have = path.read_bytes() if path.is_file() else b""
        if want != have:
            problems.append(
                f"{toml_path} is not the regeneration of the raw files: "
                "it was edited, or a raw file changed without it. Regenerate "
                "it with `make bench-levels-table`, do not edit it"
            )
    return problems


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--variant",
        choices=VARIANTS,
        help="the build variant measured; names the raw file it replaces",
    )
    ap.add_argument(
        "--starts",
        "-n",
        type=int,
        default=30,
        help="fresh process starts per binary (default 30)",
    )
    ap.add_argument(
        "--build",
        default=os.path.join(REPO, "build"),
        help="the build tree whose C bench binaries are run",
    )
    ap.add_argument(
        "--out",
        default=None,
        help="write the raw values here instead of the committed file; "
        "levels.toml is then left alone",
    )
    ap.add_argument(
        "--reprint",
        metavar="JSON",
        help="print the tables from a raw file; measures nothing",
    )
    ap.add_argument(
        "--check",
        action="store_true",
        help="the lint gate: fail unless levels.toml is the regeneration of "
        "the committed raw files, and each names its commit",
    )
    ap.add_argument(
        "--write-toml",
        action="store_true",
        help="regenerate levels.toml from the committed raw files; measures "
        "nothing",
    )
    ap.add_argument(
        "components",
        nargs="*",
        help="component names to run (default: every C bench binary)",
    )
    a = ap.parse_args(argv)

    if a.check:
        problems = check()
        for p in problems:
            print(f"bench-levels: {p}")
        return 1 if problems else 0
    if a.write_toml:
        write_toml()
        print(f"bench-levels: wrote {TOML_PATH}")
        return 0
    if a.reprint:
        raw = json.loads(Path(a.reprint).read_text(encoding="utf-8"))
        print(render(raw["values"], raw["meta"]["starts"]))
        return 0

    if not a.variant:
        print(
            "bench-levels: --variant portable|native is required; the raw "
            "file is named for it"
        )
        return 2
    dirty = tracked_changes()
    if dirty:
        print(
            "bench-levels: tracked files differ from HEAD, so HEAD is not "
            "what would be measured. Commit or stash them first:"
        )
        for line in dirty:
            print(f"  {line}")
        return 2
    built = build_variant(a.build)
    if built != a.variant:
        print(
            f"bench-levels: {a.build} is a {built or 'unconfigured'} build, "
            f"but --variant is {a.variant}. Configure it with "
            f"-DDOPPLER_NATIVE={'ON' if a.variant == 'native' else 'OFF'}"
        )
        return 2
    problems = machine_not_ready()
    if problems:
        print("bench-levels: this machine is not ready to measure:")
        for p in problems:
            print(f"  - {p}")
        return 2
    binaries = find_binaries(a.build, a.components or None)
    if not binaries:
        print(f"bench-levels: no C bench binary under {a.build}")
        return 2

    cpus = fastest_cpus()
    print(
        f"bench-levels: {len(binaries)} binaries x {a.starts} starts on cpus "
        f"{cpus if cpus else 'unpinned'}",
        flush=True,
    )
    values: dict[str, list[float]] = {}
    failed: dict[str, int] = {}
    for comp, binary in binaries.items():
        print(f"  {comp}", flush=True)
        for _ in range(a.starts):
            mins = run_start(binary, comp, cpus)
            if mins is None:
                failed[comp] = failed.get(comp, 0) + 1
                continue
            for name, m in mins.items():
                values.setdefault(f"{comp}::{name}", []).append(m)
    if failed:
        print(
            "bench-levels: starts dropped (non-zero exit or no JSON): "
            + ", ".join(f"{c} x{n}" for c, n in sorted(failed.items()))
        )

    # The record is written before anything is printed, so a run that takes
    # hours is never run again for a change to how it is printed.
    now = datetime.datetime.now(datetime.timezone.utc)
    full = replaces_record(a.components, failed)
    command = f"bench_levels.py --variant {a.variant} --starts {a.starts}"
    if a.components:
        command += " " + " ".join(a.components)
    doc = {
        "meta": {
            "variant": a.variant,
            "commit": _git("rev-parse", "HEAD"),
            "date": now.strftime("%Y-%m-%dT%H:%M:%SZ"),
            "starts": a.starts,
            "cpu_model": cpu_model(),
            "pinned_cpus": cpus or [],
            "command": command,
        },
        "binaries": sorted(binaries),
        "failed": failed,
        "values": values,
    }
    if a.out:
        out = a.out
    elif full:
        out = os.path.join(RAW_DIR, f"{a.variant}.json")
    else:
        # A partial run is kept beside the build, under its own name, so it
        # cannot take the committed record's place by accident.
        out = os.path.join(
            run_root(REPO),
            f"levels-{a.variant}-{now.strftime('%Y%m%dT%H%M%SZ')}.json",
        )
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as fh:
        json.dump(doc, fh, indent=1)
        fh.write("\n")
    if a.out is None and full:
        write_toml()
        print(
            f"bench-levels: full run; replaced {out} and regenerated "
            f"{TOML_PATH}. Commit both."
        )
    elif a.out is None:
        print(
            "bench-levels: partial run (components named, or starts dropped): "
            f"the committed record and {TOML_PATH} are unchanged. The raw "
            f"values are at {out}"
        )
    print(f"raw values: {out}\n")
    print(render(values, a.starts))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

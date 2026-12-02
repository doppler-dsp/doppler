"""RateSync's lock time under a clock-rate offset, over many independent draws.

**What it answers.** How long the timing loop takes to settle from a clock
rate offset of 0, 0.1, 0.25 and 0.5 times the loop bandwidth `bn` (both
signs), from a start offset drawn uniformly over one symbol, for both
detectors, noiseless and at Es/N0 4 dB. It states a distribution (median,
quantiles, the survival of the lock time in units of 1/`bn`), not a limit:
no limit, no CI check and no budget row exist until someone picks one from
these numbers. Random data only; unchanging symbols are an open limit.

**Who decides.** The C program (`native/validation/ratesync_locktime.c`)
has every definition, written there before any run: the centered smoothing
window of 1/`bn` symbols, the record of 12/`bn`, the steady state, the band
and the 'last exit'. This script starts it in pieces and holds what the
stages need to be true. It holds no limit on a lock time.

**The stages, in order, none repeated.**

1. `steady`: the noiseless locked mean of each detector and pulse.
2. `S1`: 200,000 locked records at df 0 per setting. The band `b` of a 4 dB
   setting is the largest peak any of them reached; the band of a noiseless
   setting is `max(5 x rms, 0.001)` symbol.
3. `S2`: 50,000 independent records per setting, held to `b`. At most one
   may leave it (4.74 / 50,000 = 9.5e-5, under 1e-4). If a setting fails,
   the run is recorded and STOPS: `b` is never picked again on `S2`.
4. `draws`: 10,000 draws for each of the 56 rectangle rows, 1,000 for each
   of the 2 RRC rows (its data is one 15-bit sequence, so its draws overlap
   and are not independent).

A failed record, a child that did not exit 0 or a missing line stops the run
too. Nothing is rerun, replaced or left out.

**What is kept.** A new folder under `sweeps/`, named by the commit and a
number: each stage's lines in `raw/`, `bands.csv`, `draws.csv`, and
`build.json` (commit, the machine's architecture, start and end, workers).
The working tree must be clean, so the commit is what ran.

Run it with `make validate-ratesync-locktime`; `--development` makes a small
folder of the same kind under `development/sweeps/`.
"""

from __future__ import annotations

import csv
import hashlib
import json
import math
import os
import platform
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from datetime import UTC, datetime
from pathlib import Path

from doppler.tests._repo import repo_root

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
SWEEPS = HERE / "sweeps"
DEVELOPMENT_SWEEPS = HERE / "development" / "sweeps"
HARNESS = (
    ROOT / "build" / "native" / "validation" / "validate_ratesync_locktime"
)

#: The settings and rows, as the C program's tables.
SETS = (
    "rect-gardner-clean",
    "rect-gardner-4dB",
    "rect-deriv-clean",
    "rect-deriv-4dB",
    "rrc-gardner-clean",
    "rrc-deriv-clean",
)
ROWS = 58
#: Which settings are noiseless (their band is max(5 x rms, FLOOR)).
CLEAN = (0, 2, 4, 5)
FLOOR = 0.001
RMS_K = 5.0
BN = 0.005
#: The record, in symbols, and the line past which a draw is censored.
RECORD = 2400
CENSOR_AT = 2000
WINDOW = 200
#: Records a stage makes.
STEADY_N = 50
S1_N = 200_000
S2_N = 50_000
S2_MAX_EXITS = 1
DRAWS_PER_ROW = 10_000
DRAWS_RRC = 1_000
CHUNK = 1_000
WORKERS = 3
#: The C program's seed bases, held equal to its source by the twin test.
SEED_BASES = {
    "LT_DRAW0": 2_000_000_000,
    "LT_STEADY0": 3_000_000_000,
    "LT_S1_0": 5_000_000_000,
    "LT_S2_0": 6_000_000_000,
}
PER_SET = 300_000
RESERVED = (1_730_600_001, 1_730_600_400)
#: Scored points of a band record: R + W/2 .. 2R - W/2, inclusive.
BAND_POINTS = RECORD - WINDOW + 1


def rows_of(text: str, kind: str) -> list[list[str]]:
    """Return the comma-split lines of `text` that start with `kind`."""
    return [
        line.split(",")
        for line in text.splitlines()
        if line.startswith(kind + ",")
    ]


def band_of(setting: int, s1: list[list[str]]) -> float:
    """Return the band of `setting` from its S1 lines.

    A line is `band,name,1,k,ran,peak,sumsq`.

    A noiseless setting's is `max(RMS_K x rms, FLOOR)` over every scored
    point; a 4 dB setting's is the largest peak. A failed record has no
    peak and stops the stage.
    """
    peaks, sumsq = [], 0.0
    for r in s1:
        if r[4] != "1":
            raise ValueError(f"a record failed: {','.join(r)}")
        peaks.append(float(r[5]))
        sumsq += float(r[6])
    if not peaks:
        raise ValueError("no S1 records")
    if setting in CLEAN:
        rms = math.sqrt(sumsq / (len(peaks) * BAND_POINTS))
        return max(RMS_K * rms, FLOOR)
    return max(peaks)


def exits_of(band: float, s2: list[list[str]]) -> int:
    """Return how many S2 records left `band` (a failed record raises)."""
    out = 0
    for r in s2:
        if r[4] != "1":
            raise ValueError(f"a record failed: {','.join(r)}")
        out += float(r[5]) > band
    return out


def seed_ranges() -> list[tuple[int, int]]:
    """Return each stage's seed span [first, last], for the disjoint check."""
    spans = [
        (
            SEED_BASES["LT_DRAW0"],
            SEED_BASES["LT_DRAW0"] + 3 * (ROWS * DRAWS_PER_ROW + 2),
        ),
        (
            SEED_BASES["LT_STEADY0"],
            SEED_BASES["LT_STEADY0"] + 3 * (len(SETS) * 1000 + STEADY_N),
        ),
    ]
    for key, n in (("LT_S1_0", S1_N), ("LT_S2_0", S2_N)):
        base = SEED_BASES[key]
        spans.append((base, base + 3 * (len(SETS) * PER_SET + n + 2)))
    return spans


def seeds_apart() -> bool:
    """Whether the stages' seeds are disjoint and clear of the reserved."""
    spans = sorted([*seed_ranges(), RESERVED])
    return all(a[1] < b[0] for a, b in zip(spans, spans[1:], strict=False))


def jobs(stage: str, arg: object = None) -> list[list[str]]:
    """Return the harness arguments of every piece of a stage."""
    if stage == "steady":
        return [["--steady", str(s), str(STEADY_N)] for s in (0, 2, 4, 5)]
    raise ValueError(stage)


def run_piece(args: list[str]) -> tuple[int, str]:
    """Run one piece of the harness under `nice`; return (status, stdout)."""
    p = subprocess.run(
        [str(HARNESS), *args],
        capture_output=True,
        text=True,
        check=False,
        preexec_fn=lambda: os.nice(10),
    )
    return p.returncode, p.stdout


def run_all(pieces: list[list[str]]) -> tuple[list[str], list[str]]:
    """Run `pieces` on WORKERS processes: (stdouts in order, failures)."""
    with ThreadPoolExecutor(WORKERS) as pool:
        results = list(pool.map(run_piece, pieces))
    outs = [text for _, text in results]
    bad = [
        f"{' '.join(args)} exited {status}"
        for args, (status, _) in zip(pieces, results, strict=True)
        if status != 0
    ]
    return outs, bad


def git(*args: str) -> str:
    """Return a git command's output in this checkout."""
    return subprocess.run(
        ["git", "-C", str(ROOT), *args],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()


def new_folder(commit: str, root: Path = SWEEPS) -> Path:
    """Make and return this commit's next folder; it never reuses one."""
    n = 1
    while True:
        folder = root / f"{commit[:12]}-{n}"
        try:
            (folder / "raw").mkdir(parents=True)
        except FileExistsError:
            n += 1
        else:
            return folder


def now() -> str:
    """Return the time, UTC, to the second."""
    return datetime.now(UTC).strftime("%Y-%m-%dT%H:%M:%SZ")


def chunks(first: int, total: int, size: int) -> list[tuple[int, int]]:
    """Split `total` records from `first` into (first, count) pieces."""
    return [(first + i, min(size, total - i)) for i in range(0, total, size)]


def sweep(development: bool = False) -> int:
    """Run every stage and return 0 only when all of it holds."""
    scale = 0.001 if development else 1.0
    s1_n, s2_n = int(S1_N * scale), int(S2_N * scale)
    per_row = int(DRAWS_PER_ROW * scale) if development else DRAWS_PER_ROW
    per_rrc = int(DRAWS_RRC * scale) if development else DRAWS_RRC
    if not HARNESS.exists():
        print(f"{HARNESS} is not built -- run `make build` first")
        return 2
    if git("status", "--porcelain"):
        print("the working tree isn't clean: nothing was run")
        return 2
    if not seeds_apart():
        print("the stages' seeds are not apart: nothing was run")
        return 2
    commit = git("rev-parse", "HEAD")
    folder = new_folder(commit, DEVELOPMENT_SWEEPS if development else SWEEPS)
    raw = folder / "raw"
    record: dict[str, object] = {
        "commit": commit,
        "arch": platform.machine(),
        "development": development,
        "started": now(),
        "workers": WORKERS,
        "harness_sha256": hashlib.sha256(HARNESS.read_bytes()).hexdigest(),
        "s1": s1_n,
        "s2": s2_n,
        "draws": per_row,
        "draws_rrc": per_rrc,
    }

    def finish(code: int, why: str) -> int:
        record["ended"] = now()
        record["stopped"] = why
        (folder / "build.json").write_text(
            json.dumps(record, indent=2) + "\n", encoding="utf-8"
        )
        print(f"{folder.relative_to(ROOT)}: {why or 'complete'}")
        return code

    # 1. the steady state
    outs, bad = run_all(jobs("steady"))
    if bad:
        return finish(1, "; ".join(bad))
    (raw / "steady.csv").write_text("".join(outs), encoding="utf-8")
    steady = {
        SETS.index(r[1]): float(r[3]) for r in rows_of("".join(outs), "steady")
    }
    steady[1], steady[3] = steady[0], steady[2]
    record["steady"] = {SETS[k]: v for k, v in sorted(steady.items())}

    # 2. S1, then the bands
    pieces = [
        ["--band", str(s), "1", str(a), str(n), repr(steady[s])]
        for s in range(len(SETS))
        for a, n in chunks(0, s1_n, CHUNK * 20)
    ]
    outs, bad = run_all(pieces)
    if bad:
        return finish(1, "; ".join(bad))
    (raw / "band_s1.csv").write_text("".join(outs), encoding="utf-8")
    bands: dict[int, float] = {}
    try:
        for s in range(len(SETS)):
            lines = [
                r for r in rows_of("".join(outs), "band") if r[1] == SETS[s]
            ]
            bands[s] = band_of(s, lines)
    except ValueError as err:
        return finish(1, str(err))
    record["bands"] = {SETS[k]: v for k, v in sorted(bands.items())}

    # 3. S2 holds each band
    pieces = [
        ["--band", str(s), "2", str(a), str(n), repr(steady[s])]
        for s in range(len(SETS))
        for a, n in chunks(0, s2_n, CHUNK * 25)
    ]
    outs, bad = run_all(pieces)
    if bad:
        return finish(1, "; ".join(bad))
    (raw / "band_s2.csv").write_text("".join(outs), encoding="utf-8")
    exits: dict[str, int] = {}
    try:
        for s in range(len(SETS)):
            lines = [
                r for r in rows_of("".join(outs), "band") if r[1] == SETS[s]
            ]
            exits[SETS[s]] = exits_of(bands[s], lines)
    except ValueError as err:
        return finish(1, str(err))
    record["s2_exits"] = exits
    with (folder / "bands.csv").open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["setting", "steady", "band", "s2_records", "s2_exits"])
        for s in range(len(SETS)):
            w.writerow(
                [
                    SETS[s],
                    repr(steady[s]),
                    repr(bands[s]),
                    s2_n,
                    exits[SETS[s]],
                ]
            )
    failed = [k for k, v in exits.items() if v > S2_MAX_EXITS]
    if failed:
        return finish(1, f"S2 failed for {', '.join(failed)}: stop")

    # 4. the draws
    pieces = []
    for row in range(ROWS):
        n = per_row if row < 56 else per_rrc
        s = row // 14 if row < 56 else 4 + (row - 56)
        pieces += [
            [
                "--draws",
                str(row),
                str(a),
                str(c),
                repr(steady[s]),
                repr(bands[s]),
            ]
            for a, c in chunks(0, n, CHUNK)
        ]
    outs, bad = run_all(pieces)
    if bad:
        return finish(1, "; ".join(bad))
    header = run_piece(["--header"])[1]
    (folder / "draws.csv").write_text(header + "".join(outs), encoding="utf-8")
    return finish(0, "")


if __name__ == "__main__":
    if sys.argv[1:] == ["--development"]:
        sys.exit(sweep(development=True))
    sys.exit(sweep() if not sys.argv[1:] else 2)

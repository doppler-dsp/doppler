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
2. `S1`: 200,000 locked records at df 0 per setting (seeded at the eye, 2 R
   long, the first R = 12/`bn` = 2,400 symbols discarded). The band `b` of
   every setting is `max(the largest peak any of them reached, 0.001)`
   symbol. (The first counted run, folder `b95d9ce7103e-1`, took 5 x rms for
   a noiseless setting; that failed S2 for rect-deriv-clean, 2 exits in
   50,000. Plan v3.3 re-registers one rule for all six; `--reuse` copies that
   folder's steady and S1 files and proves them the same bytes.)
3. `S2`: 50,000 fresh records per setting on new seeds (base 7e9), the same
   population as S1 (df 0, seeded at the eye, the same 12/`bn` burn-in),
   held to `b`. At most one may leave it. A failure is recorded and the
   draws run anyway with that `b`: the row carries its exit count and the
   declared false-late bound. Nothing is picked again. S2 does NOT start on
   the draws' grid or draw df: such records measure slips and hang-ups, not
   the band's width (a diagnostic of 700 records a setting found 5% to 26%
   leaving `b` that way), so every draw row declares "false-late rate
   verified at df 0, eye start only".
4. `draws`: 10,000 draws for each of the 56 rectangle rows, 1,000 for each
   of the 2 RRC rows (its data is one 15-bit sequence, so its draws overlap
   and are not independent).

A failed record, a child that did not exit 0 or a missing line stops the run
too. Nothing is rerun, replaced or left out.

**What is kept.** A new folder under `sweeps/`, named by the commit and a
number: each stage's lines in `raw/`, `bands.csv`, `draws.csv`, and
`build.json` (commit, the machine's architecture, start and end, workers).
The working tree must be clean, so the commit is what ran.

Run it with `make validate-ratesync-locktime` (`RATESYNC_LOCKTIME_ARGS="--reuse
<folder>"` for the re-registered run); `--development` makes a small
folder of the same kind under `development/sweeps/`.
"""

from __future__ import annotations

import csv
import hashlib
import json
import os
import platform
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
SWEEPS = HERE / "sweeps"
DEVELOPMENT_SWEEPS = HERE / "development" / "sweeps"
HARNESS = exe(
    build_dir(__file__)
    / "native"
    / "validation"
    / "validate_ratesync_locktime"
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
#: Which settings are noiseless.
CLEAN = (0, 2, 4, 5)
#: A band is max(the S1 maximum, FLOOR), the same rule for every setting
#: (plan v3.3; the first run's 5 x rms rule for a noiseless setting failed S2).
FLOOR = 0.001
#: Records of each setting's S1 the reuse re-runs and compares byte for byte.
REUSE_CHECK = 400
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
    "LT_S2B_0": 7_000_000_000,
    "LT_PROBE_0": 7_006_300_000,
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


def band_of(s1: list[list[str]]) -> tuple[float, str]:
    """Return a setting's band and what set it, from its S1 lines.

    A line is `band,name,1,k,ran,peak,sumsq`. The band is
    `max(the largest S1 peak, FLOOR)` for every setting; the second value is
    "S1 max" or "floor", whichever it was. A failed record has no peak and
    stops the stage.
    """
    peaks = []
    for r in s1:
        if r[4] != "1":
            raise ValueError(f"a record failed: {','.join(r)}")
        peaks.append(float(r[5]))
    if not peaks:
        raise ValueError("no S1 records")
    top = max(peaks)
    return (top, "S1 max") if top >= FLOOR else (FLOOR, "floor")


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
    for key, n in (
        ("LT_S1_0", S1_N),
        ("LT_S2_0", S2_N),
        ("LT_S2B_0", S2_N),
    ):
        base = SEED_BASES[key]
        spans.append((base, base + 3 * (len(SETS) * PER_SET + n + 2)))
    # --probe (development): up to row 57 of stride 1e6 and 1e6 draws a row
    probe = SEED_BASES["LT_PROBE_0"]
    spans.append((probe, probe + 3 * (58 * 1_000_000 + 2)))
    return spans


def seeds_apart() -> bool:
    """Whether the stages' seeds are disjoint and clear of the reserved."""
    spans = sorted([*seed_ranges(), RESERVED])
    return all(a[1] < b[0] for a, b in zip(spans, spans[1:]))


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
        for args, (status, _) in zip(pieces, results)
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
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def chunks(first: int, total: int, size: int) -> list[tuple[int, int]]:
    """Split `total` records from `first` into (first, count) pieces."""
    return [(first + i, min(size, total - i)) for i in range(0, total, size)]


def reuse_stage(
    src: Path, raw: Path, steady_now: list[str], record: dict[str, object]
) -> tuple[str, str, str]:
    """Copy `src`'s steady and S1 files, proving they are what `src` holds.

    Returns (steady text, S1 text, "") when the copies match the source's
    bytes, the new program re-runs every steady line and the first
    REUSE_CHECK S1 records of each setting to the byte; otherwise the third
    value says what differed. `steady_now` is the new program's steady lines
    (run by the caller, one string per setting).
    """
    # the two files, named through the folder that holds them
    src_raw = src / "raw"
    names = ("steady", "band_s1")
    old = {n: (src_raw / f"{n}.csv").read_bytes() for n in names}
    for n in names:
        (raw / f"{n}.csv").write_bytes(old[n])
    shas = {n: hashlib.sha256(old[n]).hexdigest() for n in names}
    if any(
        hashlib.sha256((raw / f"{n}.csv").read_bytes()).hexdigest() != shas[n]
        for n in names
    ):
        return "", "", "a copy differs from the source file"
    meta = json.loads((src / "build.json").read_text(encoding="utf-8"))
    record["reused"] = {
        "from": src.name,
        "commit": meta["commit"],
        "steady_sha256": shas["steady"],
        "band_s1_sha256": shas["band_s1"],
        "rerun_records_per_setting": REUSE_CHECK,
    }
    steady_text, s1_text = (old[n].decode("utf-8") for n in names)
    if "".join(steady_now) != steady_text:
        return "", "", "the steady lines differ on a re-run"
    steady = {
        SETS.index(r[1]): float(r[3]) for r in rows_of(steady_text, "steady")
    }
    steady[1], steady[3] = steady[0], steady[2]
    pieces = [
        ["--band", str(k), "1", "0", str(REUSE_CHECK), repr(steady[k])]
        for k in range(len(SETS))
    ]
    outs, bad = run_all(pieces)
    if bad:
        return "", "", "; ".join(bad)
    stored = [
        line
        for k in range(len(SETS))
        for line in s1_text.splitlines()
        if line.startswith(f"band,{SETS[k]},1,")
        and int(line.split(",")[3]) < REUSE_CHECK
    ]
    if "".join(outs).splitlines() != stored:
        return "", "", "the S1 re-run differs from the stored lines"
    return steady_text, s1_text, ""


def sweep(development: bool = False, reuse: Path | None = None) -> int:
    """Run every stage and return 0 only when all of it holds.

    With `reuse` (a stopped or finished folder), steady and S1 are copied
    from it, proved the same bytes, instead of run again; S2 and the draws
    are always fresh.
    """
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
    if reuse is not None and (development or not (reuse / "raw").is_dir()):
        print("--reuse needs a counted folder with raw/: nothing was run")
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
        "band_rule": "max(S1 maximum, 0.001)",
    }

    def finish(code: int, why: str) -> int:
        record["ended"] = now()
        record["stopped"] = why
        (folder / "build.json").write_text(
            json.dumps(record, indent=2) + "\n", encoding="utf-8"
        )
        print(f"{folder.relative_to(ROOT)}: {why or 'complete'}")
        return code

    # 1. the steady state (re-run, or proved against the reused folder's)
    outs, bad = run_all(jobs("steady"))
    if bad:
        return finish(1, "; ".join(bad))
    if reuse is None:
        steady_text = "".join(outs)
        (raw / "steady.csv").write_text(steady_text, encoding="utf-8")
    else:
        steady_text, s1_text, why = reuse_stage(reuse, raw, outs, record)
        if why:
            return finish(1, f"reuse refused: {why}")
    steady = {
        SETS.index(r[1]): float(r[3]) for r in rows_of(steady_text, "steady")
    }
    steady[1], steady[3] = steady[0], steady[2]
    record["steady"] = {SETS[k]: v for k, v in sorted(steady.items())}

    # 2. S1, then the bands: max(S1 maximum, FLOOR) for every setting
    if reuse is None:
        pieces = [
            ["--band", str(s), "1", str(a), str(n), repr(steady[s])]
            for s in range(len(SETS))
            for a, n in chunks(0, s1_n, CHUNK * 20)
        ]
        outs, bad = run_all(pieces)
        if bad:
            return finish(1, "; ".join(bad))
        s1_text = "".join(outs)
        (raw / "band_s1.csv").write_text(s1_text, encoding="utf-8")
    bands: dict[int, float] = {}
    set_by: dict[int, str] = {}
    try:
        for s in range(len(SETS)):
            lines = [r for r in rows_of(s1_text, "band") if r[1] == SETS[s]]
            bands[s], set_by[s] = band_of(lines)
    except ValueError as err:
        return finish(1, str(err))
    record["bands"] = {SETS[k]: v for k, v in sorted(bands.items())}
    record["band_set_by"] = {SETS[k]: v for k, v in sorted(set_by.items())}

    # 3. S2 holds each band: records that start on the draws' grid, with df
    # and acquisition drawn like a draw's. A failure is recorded and the
    # draws are run anyway with this band (plan v3.3: one re-registration).
    pieces = [
        ["--band", str(s), "3", str(a), str(n), repr(steady[s])]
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
    failed = [k for k, v in exits.items() if v > S2_MAX_EXITS]
    record["s2_failed"] = failed
    with (folder / "bands.csv").open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(
            [
                "setting",
                "steady",
                "band",
                "set_by",
                "s2_records",
                "s2_exits",
                "s2_passed",
            ]
        )
        for s in range(len(SETS)):
            w.writerow(
                [
                    SETS[s],
                    repr(steady[s]),
                    repr(bands[s]),
                    set_by[s],
                    s2_n,
                    exits[SETS[s]],
                    int(SETS[s] not in failed),
                ]
            )
    if failed:
        print(f"S2 failed for {', '.join(failed)}: declared, draws run")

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
    args = sys.argv[1:]
    if args == ["--development"]:
        sys.exit(sweep(development=True))
    if len(args) == 2 and args[0] == "--reuse":
        sys.exit(sweep(reuse=Path(args[1]).resolve()))
    sys.exit(sweep() if not args else 2)

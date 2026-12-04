"""RateSync's timing at Es/N0 4 dB: 300 new signals of 60 s, both detectors.

**What is run.** `runs.csv` is the committed list, in order: each signal
once with the derivative detector, which is what is judged, and once with
Gardner, at the same loop bandwidth setting and started the same way, for
comparison. Each signal has its own data, noise, clock error (uniform in
+-1 ppm) and starting position. `plan()` derives the list, and the fast
twin holds the committed file to it.

**Who decides.** The C harness (`native/validation/timing_loop_noise.c`,
"The 4 dB runs") has every setting, limit and assertion. `--planned` makes
and judges one run, and `--planned-verdict` judges the timing error over
them. This script starts them and checks that every one is there. It holds
no limit on a result.

**How a run is made.** One process a run, one at a time, in the list's
order, each under `scripts/mem-guard.sh` with its own memory ceiling and
coreutils' `timeout`. A run the ceiling kills is recorded as 137 or 124
(`guarded()`), and fails either way. Before any run the ceiling itself is
proved by `prove_ceiling()`, and a run whose ceiling wasn't put on fails. A
failed, missing, incomplete or extra run fails the sweep, which still goes
on to the end of the list. Nothing is rerun, replaced or left out. The front
end's truth (`test_dp_front --full`) is checked first, and without it there
is no timing verdict.

**What is kept.** A new folder under `sweeps/`, named by the commit and a
number, never an old one: each run's output and error text in `raw/`,
`runs.csv` (every row, in the list's order), `status.csv` (every run's exit
status and whether it counts), `front.txt`, `verdict.csv` and `build.json`.
The working tree must be clean, so the commit is what ran.

**What it doesn't cover.** +-1 ppm held at its limits, 5, 7 and 10 dB, a
rectangle with a fractional samples a symbol, lock loss, and starts on
noise alone: not run yet. Symbols that don't change, for long stretches,
are not in the data, which is random.

A run also fails if its level isn't 4 dB or its errors weren't counted.
`check_sweep()` holds a saved folder to all of the above, and `report.py`
renders one only if it does.

`--bpsk` writes the simple case (`bpsk.py`): the loop's telemetry, symbol by
symbol, on wfmgen's `bpsk`, into a new folder under `development/sweeps/`.
It has no limit and is no part of the result.

`--development` makes the same kind of folder from 8 short signals with
their own seeds, under `development/sweeps/`. It is for the report's code,
and is no part of the result.

Run it with `make validate-ratesync-4db-sweep`. It refuses to start without
the estimator's 128-symbol threshold in the harness.
"""

from __future__ import annotations

import csv
import hashlib
import io
import json
import os
import platform
import subprocess
import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
RUNS = HERE / "runs.csv"
SWEEPS = HERE / "sweeps"
# $DOPPLER_BUILD_DIR when set (the coverage job builds only build-cov),
# else <repo>/build.
BUILD = build_dir(__file__)
HARNESS = exe(BUILD / "native" / "validation" / "validate_timing_loop_noise")
FRONT = exe(BUILD / "test_dp_front")
GUARD = ROOT / "scripts" / "mem-guard.sh"

#: 60 s at 3,000 symbols a second.
NSYM = 180_000
SIGNALS = 300
#: What `--development` runs: its seeds' label, signals and length.
DEVELOPMENT = ("development", 8, 20_000)
DEVELOPMENT_SWEEPS = HERE / "development" / "sweeps"
DETECTORS = ("derivative", "gardner")

#: One run's limits, from a development run's cost (0.13 s and 24 MB), not
#: from any result.
TIME_LIMIT_S = 60
MEMORY_LIMIT = "256M"

#: `dp_awgn` adds this to its seed for each word of its state, so two seeds
#: up to three of it apart share a word (`rs_seeds_overlap()`).
SPLITMIX = 0x9E3779B97F4A7C15
MASK = (1 << 64) - 1

#: The columns of `runs.csv`, which are also `--planned`'s arguments.
PLAN_COLUMNS = (
    "id",
    "detector",
    "data_seed",
    "noise_seed",
    "ppm",
    "pad",
    "front_o",
    "nsym",
    "start",
)


def draw(test: str, signal: int, what: str) -> int:
    """Return 64 bits for one thing of one signal of one test.

    They are SHA-256 of a label, so each test has its own seeds and a test
    added later can't move the ones before it.

    Parameters
    ----------
    test : str
        The test's name, such as ``"main"``.
    signal : int
        The signal's number in it.
    what : str
        What is drawn, such as ``"data"``.

    Returns
    -------
    int
        The draw, from 0 to 2**64 - 1.

    Examples
    --------
    >>> draw("main", 0, "data") == draw("main", 0, "noise")
    False
    """
    label = f"ratesync-4db/{test}/{signal}/{what}"
    return int.from_bytes(hashlib.sha256(label.encode()).digest()[:8], "big")


def plan(
    test: str = "main", signals: int = SIGNALS, nsym: int = NSYM
) -> list[dict[str, str]]:
    """Return a test's runs, in order, as `runs.csv` has them.

    Parameters
    ----------
    test : str, optional
        The test whose seeds to draw.
    signals : int, optional
        How many signals; each has one run a detector.
    nsym : int, optional
        Each signal's length in symbols.

    Returns
    -------
    list of dict
        One dict a run, keyed by `PLAN_COLUMNS`.
    """
    rows = []
    for s in range(signals):
        for det in DETECTORS:
            values = (
                f"{test}-{s:03d}-{det}",
                det,
                draw(test, s, "data"),
                draw(test, s, "noise"),
                f"{2.0 * draw(test, s, 'ppm') / MASK - 1.0:.9f}",
                draw(test, s, "pad") % 8,
                draw(test, s, "front_o") % 8,
                nsym,
                "estimator",
            )
            rows.append(dict(zip(PLAN_COLUMNS, map(str, values))))
    return rows


def read_csv(path: Path) -> list[dict[str, str]]:
    """Return a CSV file's rows, as text."""
    with path.open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def csv_text(rows: list[dict[str, str]]) -> str:
    """Return rows as CSV text, with one set of columns, the first row's."""
    f = io.StringIO()
    w = csv.DictWriter(f, list(rows[0]), lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
    return f.getvalue()


def write_csv(path: Path, rows: list[dict[str, str]]) -> None:
    """Write `csv_text()`'s rows to a file."""
    # open(), not write_text(): its `newline` is Python 3.10 and later, and
    # the floor is 3.9.
    with path.open("w", encoding="utf-8", newline="") as f:
        f.write(csv_text(rows))


def seed_words(seed: int) -> set[int]:
    """Return the four values `dp_awgn` makes its state's words from."""
    return {(seed + k * SPLITMIX) & MASK for k in range(1, 5)}


def seeds_apart(seeds: list[int]) -> bool:
    """Say whether no two of the seeds give generators that share a word."""
    words = [w for s in seeds for w in seed_words(s)]
    return len(set(words)) == len(words)


def guarded(
    command: list[str], memory: str, seconds: int, wrap: bool = True
) -> tuple[int, str, str]:
    """Run a command under its own memory ceiling and a time limit.

    Returns
    -------
    tuple
        Its exit status, its output and its error text. A death by signal
        is 128 plus the signal, as a shell has it, so a kill, which is what
        the memory ceiling does, is 137. With `wrap`, `timeout` holds the
        time limit and makes the status 124 when the command ran out of it.
        A command the ceiling kills under `timeout` can ALSO come back 124:
        systemd stops the scope after an out-of-memory kill, and `timeout`
        may be signalled before it has reported its child. Without `wrap`
        the command is the scope's own process, so a kill is 137 every
        time, and the time limit is held from outside.
    """
    limit = ["timeout", "-k", "5", str(seconds)] if wrap else []
    p = subprocess.run(
        [str(GUARD), *limit, *command],
        env={**os.environ, "MEM_GUARD": "1", "MEM_GUARD_MAX": memory},
        capture_output=True,
        text=True,
        check=False,
        timeout=None if wrap else seconds,
    )
    status = p.returncode if p.returncode >= 0 else 128 - p.returncode
    return status, p.stdout, p.stderr


def ceiling_on(stderr: str, memory: str) -> bool:
    """Say whether `mem-guard.sh` put the command under its own ceiling."""
    return (
        f"capped at the lower of {memory} and" in stderr
        and "unguarded" not in stderr
        and "falling back" not in stderr
    )


def prove_ceiling() -> str:
    """Prove that a command's own ceiling kills it; return "" or why not.

    `mem-guard.sh` proves the ceiling every guarded command shares, not one
    command's own. So a job touching 64 MiB is run under its own 32 MiB,
    where it must be killed, and under a run's own limit, where it must
    finish; and one touching half as much again as a run's limit must be
    killed under it. The jobs run without `timeout`, so a kill reads 137
    (`guarded()`).
    """
    over = int(MEMORY_LIMIT.removesuffix("M")) * 3 // 2
    for touched, memory, want in (
        (64, "32M", 137),
        (64, MEMORY_LIMIT, 0),
        (over, MEMORY_LIMIT, 137),
    ):
        job = [sys.executable, "-c", f"bytearray(b'x') * ({touched} << 20)"]
        status, _, err = guarded(job, memory, TIME_LIMIT_S, wrap=False)
        if not ceiling_on(err, memory):
            return f"no {memory} ceiling was put on: {err.strip()}"
        if status != want:
            return (
                f"under {memory} a {touched} MiB job exited {status}, "
                f"not {want}"
            )
    return ""


def check_output(
    run: dict[str, str], status: int, out: str, err: str
) -> tuple[str, dict[str, str] | None]:
    """Hold one run's output to the list: "" or why it fails, and its row.

    The harness judged the run: an exit status of 0 says it was held, or,
    for Gardner, that it was made. Here the output must be whole and be
    that run's.
    """
    rows = list(csv.DictReader(io.StringIO(out)))
    row = rows[0] if len(rows) == 1 else None
    if row is not None and (None in row or None in row.values()):
        row = None
    if not ceiling_on(err, MEMORY_LIMIT):
        return "no memory ceiling", row
    if status not in (0, 1):
        return f"exit status {status}", row
    if row is None or not out.endswith("\n"):
        return "not one whole row", None
    if any(row.get(c) != run[c] for c in PLAN_COLUMNS):
        return "not this run's settings", row
    if row["ran"] != "1":
        return "incomplete", row
    if row.get("at_4db") != "1":
        return "its level isn't 4 dB", row
    if not row.get("ber_symbols", "0").isdigit() or row["ber_symbols"] == "0":
        return "its errors weren't counted", row
    if run["detector"] == "derivative" and (status != 0 or row["held"] != "1"):
        return "not held", row
    if status != 0:
        return f"exit status {status}", row
    return "", row


def complete(
    planned: list[dict[str, str]],
    rows: list[dict[str, str]],
    status: list[dict[str, str]],
) -> str:
    """Say why a sweep's records aren't the list's, or ""."""
    ids = [r["id"] for r in planned]
    if [r["id"] for r in status] != ids:
        return "status.csv isn't one line a run, in the list's order"
    if [r["id"] for r in rows] != ids:
        return "runs.csv isn't one row a run, in the list's order"
    for run, row in zip(planned, rows):
        if any(row.get(c) != run[c] for c in PLAN_COLUMNS):
            return f"{run['id']}: not the list's settings"
    return ""


def verdict(
    rows: list[dict[str, str]], signals: int = SIGNALS
) -> tuple[int, str]:
    """Return the harness's timing verdict over the derivative's runs.

    Returns
    -------
    tuple
        The harness's exit status (0 only for a pass) and its CSV.
    """
    judged = [r for r in rows if r["detector"] == "derivative"]
    p = subprocess.run(
        [str(HARNESS), "--planned-verdict", str(signals)],
        input="".join(f"{r['rms']} {r['unknown']}\n" for r in judged),
        capture_output=True,
        text=True,
        check=False,
    )
    return p.returncode, p.stdout


def git(*args: str) -> str:
    """Return a git command's output in this checkout."""
    return subprocess.run(
        ["git", "-C", str(ROOT), *args],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()


def check_sweep(folder: Path) -> list[str]:
    """Hold a saved sweep folder to its own list; return what doesn't hold.

    It reads only the folder, but for the timing verdict, which the built
    harness makes again from the saved rows. A run the sweep recorded as
    failed is not a problem here; a record that doesn't say what the raw
    output says is.

    Parameters
    ----------
    folder : Path
        A folder `sweep()` made.

    Returns
    -------
    list of str
        Empty when the saved records agree.
    """
    try:
        build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
        planned = plan(build["test"], build["signals"], build["nsym"])
        status = read_csv(folder / "status.csv")
        rows = read_csv(folder / "runs.csv")
        front = (folder / "front.txt").read_text(encoding="utf-8")
    except (OSError, KeyError, ValueError) as e:
        return [f"not a whole sweep folder: {e}"]
    bad = []
    if build["test"] == "main" and planned != read_csv(RUNS):
        bad.append("its list isn't the committed one")
    digest = hashlib.sha256(csv_text(planned).encode()).hexdigest()
    if build["runs_sha256"] != digest:
        bad.append("build.json's list isn't the one planned")
    why = complete(planned, rows, status)
    if why:
        return [*bad, why]
    raw = {p.name for p in (folder / "raw").iterdir()}
    if raw != {f"{r['id']}.{e}" for r in planned for e in ("out", "err")}:
        bad.append("raw/ isn't one output and one error file a run")
    for run, line, row in zip(planned, status, rows):
        try:
            out = (folder / "raw" / f"{run['id']}.out").read_text(
                encoding="utf-8"
            )
            err = (folder / "raw" / f"{run['id']}.err").read_text(
                encoding="utf-8"
            )
        except OSError:
            continue  # said above
        why, raw_row = check_output(run, int(line["exit_status"]), out, err)
        if why != line["failure"]:
            bad.append(f"{run['id']}: status.csv doesn't say what raw/ does")
        if raw_row != row:
            bad.append(f"{run['id']}: runs.csv's row isn't raw/'s")
    if not front.endswith("exit status 0\n"):
        return [*bad, "the front end's truth didn't hold"]
    _, text = verdict(rows, build["signals"])
    saved = folder / "verdict.csv"
    if not saved.exists() or saved.read_text(encoding="utf-8") != text:
        bad.append("verdict.csv isn't the harness's verdict over runs.csv")
    return bad


def build_record(
    commit: str, test: str, planned: list[dict[str, str]]
) -> dict[str, object]:
    """Return what was built and how, with no machine's name or model."""
    keep = (
        "CMAKE_BUILD_TYPE",
        "CMAKE_C_FLAGS",
        "CMAKE_C_FLAGS_RELEASE",
        "CMAKE_C_COMPILER",
    )
    cache = {}
    for line in (
        (BUILD / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    ):
        name, _, value = line.partition("=")
        if name.partition(":")[0] in keep:
            cache[name.partition(":")[0]] = value
    compiler = subprocess.run(
        [cache["CMAKE_C_COMPILER"], "--version"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.splitlines()[0]
    cache["CMAKE_C_COMPILER"] = Path(cache["CMAKE_C_COMPILER"]).name
    cpu = Path("/proc/cpuinfo")
    return {
        "commit": commit,
        "test": test,
        "signals": len(planned) // len(DETECTORS),
        "nsym": int(planned[0]["nsym"]),
        "machine": platform.machine(),
        "avx512": cpu.exists()
        and "avx512f" in cpu.read_text(encoding="utf-8"),
        "compiler": compiler,
        "cmake": cache,
        "python": platform.python_version(),
        "harness_sha256": hashlib.sha256(HARNESS.read_bytes()).hexdigest(),
        "runs_sha256": hashlib.sha256(csv_text(planned).encode()).hexdigest(),
        "time_limit_s": TIME_LIMIT_S,
        "memory_limit": MEMORY_LIMIT,
    }


def threshold_set() -> bool:
    """Say whether the harness has the estimator's threshold.

    It is asked for a run too short to be made, so nothing is run: without
    the threshold, that is what it says first.
    """
    short = {**plan("none", 1)[0], "nsym": "1"}
    p = subprocess.run(
        [str(HARNESS), "--planned", *(short[c] for c in PLAN_COLUMNS)],
        capture_output=True,
        text=True,
        check=False,
    )
    return p.returncode == 2 and "threshold isn't set" not in p.stderr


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


def bpsk_case(root: Path = DEVELOPMENT_SWEEPS) -> int:
    """Write the simple BPSK case's CSVs into a new folder of `root`."""
    # imported here: the sweep itself needs none of what it draws on
    from doppler.track.tests.characterization.ratesync_4db import bpsk

    n = 1
    while (folder := root / f"bpsk-{n}").exists():
        n += 1
    folder.mkdir(parents=True)
    bpsk.write(folder)
    print(folder)
    return 0


def sweep(development: bool = False) -> int:
    """Make every run of the list and return 0 only when all of it holds."""
    test, signals, nsym = (
        DEVELOPMENT if development else ("main", SIGNALS, NSYM)
    )
    root = DEVELOPMENT_SWEEPS if development else SWEEPS
    planned = plan(test, signals, nsym) if development else read_csv(RUNS)
    if not development and planned != plan():
        print("runs.csv isn't the planned list: nothing was run")
        return 2
    for binary in (HARNESS, FRONT):
        if not binary.exists():
            print(f"{binary} is not built -- run `make build` first")
            return 2
    if git("status", "--porcelain"):
        print("the working tree isn't clean: nothing was run")
        return 2
    if not threshold_set():
        print("the 128-symbol threshold isn't set: nothing was run")
        return 2
    why = prove_ceiling()
    if why:
        print(f"a run's own memory ceiling isn't proved: {why}")
        return 2
    commit = git("rev-parse", "HEAD")
    folder = new_folder(commit, root)
    (folder / "build.json").write_text(
        json.dumps(build_record(commit, test, planned), indent=2) + "\n"
    )
    failures = []
    front = subprocess.run(
        [str(FRONT), "--full"], capture_output=True, text=True, check=False
    )
    (folder / "front.txt").write_text(
        f"{front.stdout}{front.stderr}exit status {front.returncode}\n"
    )
    if front.returncode:
        failures.append("the front end's truth")
    rows, status = [], []
    for run in planned:
        code, out, err = guarded(
            [str(HARNESS), "--planned", *(run[c] for c in PLAN_COLUMNS)],
            MEMORY_LIMIT,
            TIME_LIMIT_S,
        )
        (folder / "raw" / f"{run['id']}.out").write_text(out)
        (folder / "raw" / f"{run['id']}.err").write_text(err)
        why, row = check_output(run, code, out, err)
        status.append(
            {"id": run["id"], "exit_status": str(code), "failure": why}
        )
        if row is not None:
            rows.append(row)
        if why:
            failures.append(f"{run['id']}: {why}")
    write_csv(folder / "status.csv", status)
    if rows:
        write_csv(folder / "runs.csv", rows)
    why = complete(planned, rows, status)
    if why:
        failures.append(why)
    elif front.returncode == 0:
        code, text = verdict(rows, signals)
        (folder / "verdict.csv").write_text(text)
        if code:
            failures.append("the timing error doesn't pass")
    print(f"{folder.relative_to(ROOT)}: {len(failures)} failure(s)")
    for f in failures:
        print(f"  {f}")
    return 1 if failures else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--write-list"]:
        write_csv(RUNS, plan())
        sys.exit(0)
    if sys.argv[1:] == ["--bpsk"]:
        sys.exit(bpsk_case())
    if sys.argv[1:] == ["--development"]:
        sys.exit(sweep(development=True))
    sys.exit(sweep() if not sys.argv[1:] else 2)

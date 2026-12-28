#!/usr/bin/env python3
"""Every validator's --check SPOT CHECK states about how long it takes.

A `sweep`-labelled validator runs twice in this repo: its full sweep, on
demand (`make validate-c`), and a downselected `--check` spot check, on every
push. Three validators once arrived in six days with spot checks of 87.0 s,
58.7 s and 53.5 s, 60% of the whole C suite, because nothing put a number in
front of a reviewer. `scripts/.validation-time-budget` is that number, a row
for each check.

THE SECONDS ARE A READER'S ESTIMATE, NOT A LIMIT. They depend on the machine:
its speed, its cores and its vector units. CI's runners change without
notice, and a check that uses every core is slower on a runner with fewer of
them, whatever the code does. So no measured time fails this gate, on any
machine. What a check costs, in work and not in seconds, is a property of the
source, and gating that is https://github.com/doppler-dsp/doppler/issues/1328.

What fails depends on no clock:

  * a spot check with no row: a new one has to state its time, and the row to
    add is printed;
  * a row that does not read as `<test> <seconds>  # <where from>`;
  * a log with no timings in it, or a build with no `sweep` tests. Absent
    output is not a pass.

What is reported, with the row to paste: a check that took more than
REPORT_OVER times its row, and one that took less than REPORT_UNDER of it. In
CI the first is also a warning on the run's page. A time under REPORT_FROM_S is
not read as longer, nor a row under it as shorter.

Each row is read against the run: a run's speed is the median, over every row,
of measured / recorded, so a runner that is slower at everything names no row.
A printed row is brought to the table's scale by that speed.

Usage:
    python3 scripts/check_validation_times.py --ctest-log <file>
    python3 scripts/check_validation_times.py --ctest-log <file> --update
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUDGET = Path(__file__).parent / ".validation-time-budget"

# ctest's per-test line: "  1/175 Test  #3: name .......   Passed    1.23 sec"
TIMED = re.compile(
    r"Test\s+#\d+:\s+(\S+)\s+\.+\s+\**(?:Passed|Failed|Timeout)\**\s+"
    r"([0-9.]+)\s+sec"
)

# What is worth a line in the report, against the run's own speed. Not a
# limit: nothing fails on it.
REPORT_OVER = 2.0
REPORT_UNDER = 0.4
REPORT_FROM_S = 2.0  # a shorter time, or row, is too short to read
# Fewest recorded rows for their median ratio to read the runner rather
# than a handful of tests; below it the run's speed is taken as 1.
SPEED_MIN_ROWS = 10


def run_speed(
    ran: dict[str, float], budget: dict[str, tuple[float, str]]
) -> float:
    """The run's speed against the table: median measured / recorded.

    >>> b = {f"t{i}": (1.0, "") for i in range(10)}
    >>> run_speed({t: 1.3 for t in b}, b)
    1.3
    >>> run_speed({"t0": 9.0}, b)  # too few rows to read a runner
    1.0
    """
    ratios = sorted(ran[t] / budget[t][0] for t in ran if t in budget)
    if len(ratios) < SPEED_MIN_ROWS:
        return 1.0
    mid = len(ratios) // 2
    if len(ratios) % 2:
        return ratios[mid]
    return (ratios[mid - 1] + ratios[mid]) / 2


def compare(
    ran: dict[str, float], budget: dict[str, tuple[float, str]]
) -> tuple[list[str], list[str], float]:
    """(over, under, speed): the checks far from their rows, for the report.

    >>> b = {f"t{i}": (3.0, "") for i in range(10)}
    >>> compare({**{t: 3.0 for t in b}, "t0": 30.0, "t1": 0.3}, b)
    (['t0'], ['t1'], 1.0)
    """
    speed = run_speed(ran, budget)
    rel = {
        t: ran[t] / budget[t][0] / speed for t in sorted(ran) if t in budget
    }
    over = [
        t
        for t, x in rel.items()
        if ran[t] >= REPORT_FROM_S and x > REPORT_OVER
    ]
    under = [
        t
        for t, x in rel.items()
        if budget[t][0] >= REPORT_FROM_S and x < REPORT_UNDER
    ]
    return over, under, speed


def entry_for(test: str, seconds: float, speed: float) -> str:
    """The table line for a check, at the table's own scale.

    >>> entry_for("payload_new", 3.7, 0.5)
    'payload_new  7.4  # MEASURED: 3.70 s in a run at x0.50 of this table'
    """
    return (
        f"{test}  {max(seconds / speed, 0.1):.1f}  "
        f"# MEASURED: {seconds:.2f} s in a run at x{speed:.2f} of this table"
    )


def parse_budget(text: str) -> tuple[dict[str, tuple[float, str]], list[str]]:
    """The table's rows, {test: (seconds, reason)}, and those that are none.

    >>> parse_budget("a  1.5  # why\\nb  fast\\nc  0.0\\n")
    ({'a': (1.5, 'why')}, ['b  fast', 'c  0.0'])
    """
    out: dict[str, tuple[float, str]] = {}
    bad: list[str] = []
    for raw in text.splitlines():
        if not raw.strip() or raw.lstrip().startswith("#"):
            continue
        body, _, reason = raw.partition("#")
        row = re.fullmatch(r"(\S+)\s+(\d+(?:\.\d+)?)\s*", body)
        if row and float(row[2]) > 0.0 and row[1] not in out:
            out[row[1]] = (float(row[2]), reason.strip())
        else:
            bad.append(raw)
    return out, bad


def parse_ctest(text: str) -> dict[str, float]:
    """Per-test wall seconds from a ctest run's output."""
    return {m.group(1): float(m.group(2)) for m in TIMED.finditer(text)}


def sweep_tests(build: Path) -> set[str]:
    """The `sweep`-labelled test names, asked of ctest rather than listed.

    Enumerated the same way native/validation/CMakeLists.txt labels them, so
    a validator added there is in scope here without a second edit.
    """
    r = subprocess.run(
        ["ctest", "--test-dir", str(build), "-L", "sweep", "-N"],
        capture_output=True,
        text=True,
    )
    if r.returncode != 0:
        return set()
    return {m.group(1) for m in re.finditer(r"Test\s+#\d+:\s+(\S+)", r.stdout)}


def render(budget: dict[str, tuple[float, str]]) -> str:
    """Rewrite the table, preserving the header and every reason."""
    header = []
    for raw in BUDGET.read_text().splitlines():
        if raw.strip() and not raw.lstrip().startswith("#"):
            break
        header.append(raw)
    width = max((len(k) for k in budget), default=0) + 2
    rows = [
        f"{k:<{width}}{v:>5.1f}" + (f"  # {r}" if r else "")
        for k, (v, r) in sorted(
            budget.items(), key=lambda kv: (-kv[1][0], kv[0])
        )
    ]
    return "\n".join(header + rows) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ctest-log", required=True, type=Path)
    ap.add_argument("--build", default="build", type=Path)
    ap.add_argument(
        "--update",
        action="store_true",
        help="re-record the table from this run",
    )
    a = ap.parse_args()

    if not a.ctest_log.exists():
        print(f"validation-times: no ctest log at {a.ctest_log}")
        return 1
    measured = parse_ctest(a.ctest_log.read_text(errors="replace"))
    if not measured:
        # Absent output is not a pass.
        print(
            f"validation-times: {a.ctest_log} has no per-test timings in it.\n"
            "  ctest prints them only when it actually ran tests -- an empty\n"
            "  selection would otherwise read as a clean sweep."
        )
        return 1

    budget, malformed = parse_budget(BUDGET.read_text())
    sweep = sweep_tests(ROOT / a.build)
    if not sweep:
        print(
            "validation-times: ctest reported no `sweep` tests. Either the\n"
            "  build directory is stale or the label is gone -- both mean\n"
            "  this gate is measuring nothing, so it fails rather than pass."
        )
        return 1

    # Before --update, which would otherwise drop the row and its reason.
    for raw in malformed:
        print(
            f"  NOT A ROW     {BUDGET.name}: {raw[:70]!r} is not "
            "`<test> <seconds>  # <where from>`, one row a test"
        )
    if malformed:
        print(f"validation-times: FAILED, {len(malformed)} malformed row(s)")
        return 1

    ran = {t: s for t, s in measured.items() if t in sweep}
    if a.update:
        keep = {
            t: (round(max(s, 0.1), 1), budget.get(t, (0.0, ""))[1])
            for t, s in ran.items()
        }
        BUDGET.write_text(render(keep))
        print(f"validation-times: re-recorded {len(keep)} entries")
        return 0

    missing = sorted(t for t in ran if t not in budget)
    over, under, speed = compare(ran, budget)
    for t in missing:
        print(
            f"  NOT RECORDED  {t}: no row in {BUDGET.name}. Add:\n"
            f"    {entry_for(t, ran[t], speed)}"
        )
    for what, tests in (("LONGER", over), ("SHORTER", under)):
        for t in tests:
            says = (
                f"{t}: {ran[t]:.2f} s, and its row says {budget[t][0]:.1f} "
                f"(this run is at x{speed:.2f} of the table)"
            )
            print(f"  {what:<14}{says}. The row to paste:")
            print(f"    {entry_for(t, ran[t], speed)}")
            if tests is over and os.environ.get("GITHUB_ACTIONS") == "true":
                print(f"::warning title=A spot check takes longer::{says}")
    print(
        f"validation-times: {len(ran)} sweep spot check(s), "
        f"{sum(ran.values()):.1f} s in all, at x{speed:.2f} of the table; "
        f"{len(over)} longer and {len(under)} shorter than their rows, which "
        "fails nothing; "
        + (f"FAILED, {len(missing)} with no row" if missing else "OK")
    )
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())

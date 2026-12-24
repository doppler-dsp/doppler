"""lock_combine -- certification evidence.

Run directly to regenerate ``results.md`` and the CSVs:

    uv run python src/doppler/detection/tests/validation/lock_combine/\
validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/detection/tests/test_validation_limits.py``.

C measures and Python renders: ``native/validation/lock_combine_verify.c``
steps real detectors tick by tick and counts, which Python is too slow for.
Section 2.5 alone is measured here, through the binding.
"""

from __future__ import annotations

import csv
import sys
from pathlib import Path

import numpy as np

from doppler.detection import LockCombine, LockDet, det_q_inv
from doppler.source import AWGN
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_lock_combine_verify"
)
SETS = [
    "one flag",
    "three unlike flags",
    "five flags",
    "two unrelated flags",
    "one flag twice",
]

R = Report()


def _inside(row, key):
    return row["lo"] <= row[key] <= row["hi"]


def _gap_loss(down: float, trials: int = 400) -> tuple[float, float]:
    """Checks to report a loss, counted and said, for one drop threshold."""
    up = det_q_inv(1e-3)
    flag = LockDet(up, down, 1, 5)
    flag.set_rates(1.0, 0.01, 1e-3)
    lock = LockCombine()
    lock.watch(flag)
    lock.size([1.0], span=1e4)
    noise = AWGN(seed=4046, amplitude=1.0)
    total = 0
    for _ in range(trials):
        while not flag.locked:
            flag.step(1e9)
        got = flag.steps(noise.generate(400).real.astype(np.float64))
        assert not got[-1], "400 checks of noise are enough to drop"
        total += int(np.argmin(got)) + 1
    return total / trials, lock.report().loss_time


def characterise(d) -> dict:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "The promise a user gets, one drop in 1,000 spans of 600 s, cannot be "
        "counted. So these flags are wrong often, 20 to 30 % of their checks, "
        "and their counts are 2 or 3. A flag's value is one Gaussian draw. "
        "Time is in ticks, and flags check every 4 to 16 of them. Intervals "
        "are 99.9 %."
    )
    R.md()
    R.md("### 2.1 False drops on a good signal")
    R.md()
    R.table(
        [
            "flags",
            "counted a tick",
            "interval",
            "predicted",
            "counts one short",
            "one flag's alone",
        ],
        [
            [
                SETS[int(r["set"])],
                f"{r['counted'] / r['ticks']:.3e}",
                f"{r['lo']:.3e} to {r['hi']:.3e}",
                f"{r['predicted']:.3e}",
                f"{r['short_by_one']:.3e}",
                f"{r['one_flag']:.3e}",
            ]
            for r in d["drops"]
        ],
    )
    R.md(
        "The prediction is for independent flags and is counted there. The "
        "last row is one flag given as two: they drop together, half as often "
        "as said. The last two columns are wrong predictions, to show the "
        "count can tell."
    )
    R.md()
    R.md("### 2.2 False declares on noise")
    R.md()
    R.table(
        ["flags", "counted a tick", "interval", "at most"],
        [
            [
                SETS[int(r["set"])],
                f"{r['counted'] / r['ticks']:.3e}",
                f"{r['lo']:.3e} to {r['hi']:.3e}",
                f"{r['bound']:.3e}",
            ]
            for r in d["declares"]
        ],
    )
    R.md(
        "The figure is a bound: the answer rises falsely only when every flag "
        "is up at once. For one flag it is the rate itself."
    )
    R.md()
    R.md("### 2.3 Time to report a loss, and to declare")
    R.md()
    R.table(
        ["flags", "loss, ticks", "said", "declare, ticks", "said"],
        [
            [
                SETS[int(r["set"])],
                f"{r['loss']:.1f}",
                f"{r['loss_said']:.1f}",
                f"{r['declare']:.1f}",
                f"{r['declare_said']:.1f}",
            ]
            for r in d["times"]
        ],
    )
    R.md(
        "Said is the fastest flag's average for a loss and the slowest's for "
        "a declare. The first of several to fall is sooner than any one's "
        "average, and the last to rise is later."
    )
    R.md()
    R.md("### 2.4 The promise, at a budget loose enough to count")
    R.md()
    R.table(
        ["budget", "spans", "dropped", "interval", "said"],
        [
            [
                f"{r['budget']:.2f}",
                f"{int(r['spans'])}",
                f"{r['dropped'] / r['spans']:.3f}",
                f"{r['lo']:.3f} to {r['hi']:.3f}",
                f"{r['said']:.3f}",
            ]
            for r in d["promise"]
        ],
    )
    R.md("### 2.5 Thresholds with a gap between them")
    R.md()
    level, gap = _gap_loss(det_q_inv(1e-3)), _gap_loss(0.5)
    R.table(
        ["drop threshold", "loss, checks", "said"],
        [
            ["equal to the declare one", f"{level[0]:.1f}", f"{level[1]:.1f}"],
            ["lower", f"{gap[0]:.1f}", f"{gap[1]:.1f}"],
        ],
    )
    R.md(
        "The report assumes the two thresholds are equal. With the drop "
        "threshold lower, noise between the two counts as neither, and the "
        "loss is reported later than the report says."
    )
    R.md()
    return {"level": level, "gap": gap}


def review() -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "times_assume_level_thresholds",
        "BY DESIGN",
        "**The report's two times are too short for a flag whose thresholds "
        "differ** (§2.5). A detector does not state how often a check lands "
        "between them. The header and the guide say so.",
    )
    R.find(
        "related_flags_are_safer",
        "BY DESIGN",
        "Flags that move together drop the answer less often than the report "
        "says (§2.1, last row), so nothing asks how they are related.",
    )
    R.find(
        "independence_is_not_checked",
        "BY DESIGN",
        "Every figure here needs each check to be independent of the last. "
        "`lock_combine` cannot see whether it is. A lock on a smoothed value, "
        "as `Costas` has, must not be given rates.",
    )


def limits(d, m) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    for r in d["drops"]:
        name = SETS[int(r["set"])]
        if r["same"]:
            R.limit(r["hi"] < r["predicted"], f"{name}: drops less than said")
            R.limit(_inside(r, "one_flag"), f"{name}: drops as one flag does")
            continue
        R.limit(_inside(r, "predicted"), f"{name}: drops as often as said")
        R.limit(
            not _inside(r, "short_by_one") and not _inside(r, "no_interval"),
            f"{name}: a count one short, or an ignored interval, is seen",
        )
    for r in d["declares"]:
        R.limit(
            r["counted"] > 0 and r["lo"] < r["bound"],
            f"{SETS[int(r['set'])]}: false declares stay within the bound",
        )
    for r in d["times"]:
        R.limit(
            r["loss"] < 1.03 * r["loss_said"],
            f"{SETS[int(r['set'])]}: a loss is reported no later than the "
            "time said (3 % for the count)",
        )
    for r in d["promise"]:
        R.limit(
            _inside(r, "said") and r["said"] <= r["budget"],
            f"a budget of {r['budget']:g} is kept, and dropped as said",
        )
    R.limit(
        m["gap"][0] > 1.5 * m["gap"][1],
        "with a gap between the thresholds a loss takes longer than said",
    )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "lock_combine", ROOT, ("--check", "--emit"))
    R.md("# lock_combine — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "One lock answer from several lock flags, with verify counts sized "
        "from one budget. Design and API, not restated here:"
    )
    R.md()
    R.md(
        "- `native/inc/doppler/lock_combine/lock_combine_core.h` — every "
        "claim below\n"
        "- `native/tests/lock_combine/test_lock_combine_core.c` — the C "
        "tests\n"
        "- [One lock answer from several flags]"
        "(../../../../../../docs/design/lock-combine.md) — why it is sized "
        "this way\n"
        "- `native/validation/lock_combine_verify.c` — the counts below"
    )
    R.md()
    R.table(
        ["#", "claim in the header", "held by"],
        [
            ["C1", "the answer drops as often as the report says", "§2.1"],
            ["C2", "related flags drop it no more often", "§2.1"],
            ["C3", "the declare figures are bounds", "§2.2"],
            ["C4", "the times to report a loss and to declare", "§2.3"],
            ["C5", "`size()` keeps the budget it was given", "§2.4, C test"],
            ["C6", "the times assume level thresholds", "§2.5"],
            ["C7", "a refusal names the flag and changes no count", "C test"],
            ["C8", "bit i of `down` is flag i", "C test"],
            [
                "C9",
                "a watched object lives as long as it is watched",
                "`test_lock_combine.py`",
            ],
        ],
    )
    m = characterise(d)
    if write:
        (HERE / "data").mkdir(exist_ok=True)
        for name, rows in d.items():
            with (HERE / "data" / f"{name}.csv").open("w", newline="") as fh:
                w = csv.DictWriter(fh, fieldnames=list(rows[0]))
                w.writeheader()
                w.writerows(rows)
    review()
    limits(d, m)
    R.executive(
        "lock_combine",
        source=(
            "Generated by `validate.py` in this folder. The counts are "
            "`native/validation/lock_combine_verify.c`'s, on real detectors; "
            "§2.5 is measured through the binding."
        ),
        takeaways=[
            "**The answer drops as often as the report says**, for "
            "independent flags, and less often for related ones (§2.1).",
            "**A budget given to `size()` is kept** (§2.4). It was counted at "
            "0.3 and 0.1, not at the default 0.001, which would take years.",
            "**The report's times assume equal thresholds** (§2.5, "
            f"{R.ref('times_assume_level_thresholds')}). If a flag's differ, "
            "the real times are longer.",
        ],
    )
    R.summary(
        "\n- Counts: `data/drops.csv`, `data/declares.csv`, "
        "`data/times.csv`, `data/promise.csv`"
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))

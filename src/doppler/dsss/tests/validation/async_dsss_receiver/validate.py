"""Certify `async_dsss_receiver` -- one continuous asynchronous DSSS receiver.

Run:  make validate-py VALIDATORS=<this file>   (this report)
      make validate-async-receiver-sweep        (re-run the full sweeps into
                                                 data/, then this)
      make validate-async-receiver-ber          (re-run the error-rate sweep
                                                 alone, then this)
      make validate          (regenerates every report)
      make validate-check    (fails if the committed report is stale)

**C measures; Python renders and asserts.** Every number here is one of four C
harnesses': `async_dsss_receiver_lock.c` (symbol lock through a dropout, at the
415.1-B-1 point, `native/tests/dp_s415_test.h`), `async_dsss_receiver_ber.c`
(the error rate against the BPSK bound, at the same point) and
`async_dsss_receiver_loss.c` (where that loss goes, stage by stage), which
still runs at the retired 3.069 Mcps point
(`native/validation/async_dsss_receiver_common.h`) until it moves; the fourth,
`async_dsss_receiver_refine.c`, runs the receiver on noise alone (section 2.4).
The first three drive the shipped continuous-DSSS synth (`wfm_synth`) with the
harness's own data bits, the shipped `awgn` sized from C/N0, the receiver in
the specification configuration. This file parses their CSV blocks,
characterises, reviews and asserts the limits through the same `Report` every
other certified object uses -- the `conv` shape.

**Two runs, two roles.** The limits are asserted on each harness's regression
subset, `--check --emit`, re-run on every push (seconds each), so the
evidence and the gate are one run and cannot disagree. The full
sweeps are committed and rendered: `data/sweep.txt` -- twenty settled dropout
draws a carrier at 10 and 4 dB -- in section 2.5, `data/ber_sweep.txt` -- the
error rate at both carriers, 4 to 7 dB, 4,000 errors on data symbols a point --
in section 2.6,
`data/noise_search.txt` -- hours of noise through the receiver's own
search, on either link -- and `data/noise_track.txt` -- noise tracked, and its
control -- in section 2.4, `data/loss_sweep.txt` -- the loss by stage at 5
and 8 dB -- in section 2.7, and `data/pullin_windows.txt` -- the errors in the
demodulator's timing pull-in after each hand-over -- in section 2.8, and
`data/speed_*.json` -- the C benchmark's times, which `make bench-levels`
records and no sweep refreshes -- in section 2.9. `data/hold.txt` -- one-second
dropouts at the 4 dB floor -- is section 2.11's, and `make
validate-async-receiver-hold` alone refreshes it. `data/leaves.txt` -- the
signal goes, and another or the same one comes -- is section 2.14's, and `make
validate-async-receiver-leaves` alone refreshes it. `data/events.txt` --
signals that come and go at random -- is section 2.16's, by `make
validate-async-receiver-events`. The loss
harness asserts its own gates in ctest (`--check`); this report renders its
sweep and asserts nothing on it. The findings and the executive summary quote
them, computed from those files, never typed. `make
validate-async-receiver-sweep` refreshes them all on purpose, and `make
validate-async-receiver-noise` the noise alone.

**Scope: BPSK**, the one order the receiver takes (doppler#4159).

**Three kinds of row.** A claim with a source (a header sentence, a bound,
a specification row) is asserted. A claim with a source the receiver does
not meet is a gap, with its issue. A measurement whose requirement nobody
has set yet is printed with its interval, citing the decision it waits on
(doppler#3157), and not asserted: no threshold is fitted to the run it would
gate.
"""

from __future__ import annotations

import csv
import functools
import hashlib
import json
import math
import os
import random
import re
import statistics
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any, Union

import numpy as np

from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    Ccsds415Receiver,
    DsssReceiver,
)
from doppler.dsss.tests._frames import CLAIMS as CLAIMS_FRAMES
from doppler.dsss.tests._frames import cn0_now
from doppler.dsss.tests._frames import face as frames_face
from doppler.telemetry import read_capture
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import (
    Report,
    cli,
    parse_blocks,
    run_stamp,
    wilson,
)
from doppler.wfm import Gold

HERE = Path(__file__).resolve().parent
DATA = HERE / "data"
SWEEP = DATA / "sweep.txt"
BER_SWEEP = DATA / "ber_sweep.txt"
BER_PROVENANCE = DATA / "ber_sweep_provenance.txt"
#: The error-rate sweep's points at the other certified capture rates, MSa/s.
#: The harness prints the rate of each row (`fs_msps`).
BER_RATES = DATA / "ber_rates.txt"
BER_RATES_PROVENANCE = DATA / "ber_rates_provenance.txt"
OTHER_FS = ("12",)
#: The same points on the link without pre-compensation, at every rate.
BER_RAW = DATA / "ber_raw.txt"
#: Section 2.15's runs: the points on the release named by BASE, draw for
#: draw, and the short starts of both; and where and on what they ran.
RELEASE = DATA / "release.txt"
RELEASE_PROVENANCE = DATA / "release_provenance.txt"
#: Standard deviations at the ends of a 99% interval.
Z99 = statistics.NormalDist().inv_cdf(0.995)
#: Doppler rates the raw setting is run at beside a release without it, Hz/s,
#: and the bursts a cell there. The first the two-loop receiver follows; at the
#: second it settles few.
RELEASE_RATES = ("29.4", "100")
RELEASE_BURSTS = 20
#: Short starts a cell, and how long each runs, s.
RELEASE_STARTS = 200
RELEASE_START_S = 3
LOSS_SWEEP = DATA / "loss_sweep.txt"
# Where and on what the full sweeps ran: `--sweep` writes it, the report
# names it, so a regenerated report carries its machine and commit.
SWEEP_PROVENANCE = DATA / "sweep_provenance.txt"
PULLIN_WINDOWS = DATA / "pullin_windows.txt"
ROOT = repo_root(__file__)
#: Every run's own output, by a hash of its command, which is its first line.
RUNS = build_dir(__file__) / "validation-runs"
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_lock"
)
BER_HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_ber"
)
LOSS_HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_loss"
)
PULLIN_HARNESS = exe(
    build_dir(__file__)
    / "native/validation/validate_async_dsss_receiver_pullin"
)
REFINE_HARNESS = exe(
    build_dir(__file__)
    / "native/validation/validate_async_dsss_receiver_refine"
)
RATE_HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_rate"
)
RELEASE_HARNESS = exe(
    build_dir(__file__)
    / "native/validation/validate_async_dsss_receiver_release"
)
#: Section 2.4's gated run: false seeds given by hand, one after another.
NOISE_ARGS = ["--check", "--noise-only", "--emit"]
#: And its other side: a real signal at the 4 dB floor, given by hand.
SIGNAL_ARGS = ["--check", "--signal-rates", "--emit"]
#: Section 2.4's committed runs, and the machine and commit they ran on.
NOISE_DWELLS = 96_000
NOISE_RATES = DATA / "noise_rates.txt"
NOISE_SEARCH = DATA / "noise_search.txt"
#: The noise the receiver tracks, and the real signals that show the count
#: sees `locked`: seeds a carrier and link. The search on the raw link runs
#: at about a tenth the speed, so on fewer streams.
NOISE_TRACK = DATA / "noise_track.txt"
TRACK_SEEDS = 50_000
TRACK_SIGNALS = 200
RAW_STREAMS = 4
#: The fewest tests a carrier at which 1.8 times the pfa would be rejected
#: with room: the committed run makes about 117,000 (#4042).
SEARCH_TESTS = 100_000
SIGNAL_DWELLS = 4_000
#: The code-only window's share of a frame: DP_CCSDS_415_CODE_ONLY_SYM over
#: DP_CCSDS_415_FRAME_SYM.
CODE_ONLY_SHARE = 275 / 1000
SIGNAL_RATES = DATA / "signal_rates.txt"
#: What the fine hand-over is designed to miss of real signals:
#: 1 - DP_ASYNC_DSSS_RX_FINE_P_HO (async_dsss_receiver_core.h). The harness
#: holds the run to the header's own constant; this only prints it.
FINE_MISS = 0.01
#: What the fine check is designed to pass of noise, and the search to
#: declare a test: the 415.1-B-1 receiver's
#: pfa (ccsds_415.c). The harness holds the run to the receiver's own.
FINE_PFA = 1e-3
#: The fine estimate on the search's own hits (#4006), and the
#: machine, commit and dwells a cell of the run.
HITS = DATA / "refine_hits.txt"
HITS_PROVENANCE = DATA / "refine_hits_provenance.txt"
HITS_DWELLS = 2_000
#: The cells that inform and do not decide: weaker, or seeds given by hand.
HITS_CHAR_DWELLS = 200
NOISE_PROVENANCE = DATA / "noise_search_provenance.txt"
#: Section 2.11's run: one-second dropouts at the 4 dB floor, and the
#: machine and commit they ran on.
HOLD = DATA / "hold.txt"
HOLD_PROVENANCE = DATA / "hold_provenance.txt"
HOLD_DRAWS = 100
#: Section 2.14's run, a line a cell, and the machine and commit it ran on.
LEAVES = DATA / "leaves.txt"
LEAVES_PROVENANCE = DATA / "leaves_provenance.txt"
#: The harness's cases, and the draws a carrier, Es/N0 and link of each.
LEAVES_DRAWS = {
    "other": 40, "same": 20, "held-phase": 20, "code": 2, "steady": 1,
}  # fmt: skip
#: The draws a cell run a second time, in calls of a second.
LEAVES_TWIN = {"other": 2, "same": 2, "code": 1}
#: The fewest draws a row's limit is asserted on.
LEAVES_LEAST = {"other": 300, "same": 150, "code": 8, "steady": 4}
#: The random events' draws, their control's, and the fewest stretches: a draw
#: has seven, one after each event and the first.
EVENTS_DRAWS = 112
EVENTS_CONTROL = 28
EVENTS_LEAST = 7 * EVENTS_DRAWS
#: Section 2.16's run, a line an event and Es/N0, and the machine and commit.
EVENTS = DATA / "events.txt"
EVENTS_PROVENANCE = DATA / "events_provenance.txt"
#: The harness's LV_RUN: its inverted runs are of this many symbols.
EVENTS_RUN = 32
#: Section 2.13's runs at the steepest rate a second-order loop is given: the
#: starts a carrier, and the machine and commit they ran on.
RATE = DATA / "rate.txt"
RATE_PROVENANCE = DATA / "rate_provenance.txt"
RATE_DRAWS = 600
#: Starts a carrier from the receiver's own search, and past either limit.
RATE_SEARCH_DRAWS = 1200
RATE_PAST_DRAWS = 200
#: A minute over the peak of the raw link's steepest pass: draws a cell, and
#: with the loop's rate taken away.
PASS_DRAWS = 60
PASS_NO_RATE_DRAWS = 10
#: The harness's START_S: a start has its flags up this long after the
#: hand-over.
RATE_START_S = 2.0
#: DP_ASYNC_DSSS_RX_CAR_SLOPE (async_dsss_receiver_core.h); the harness's
#: --check holds the run to the header's own.
RATE_SLOPE = 0.8
#: The scenes, a cut this long after the hand-over each: plain, the point's
#: ramp (11 Hz/s) and the most the chip rate may be off the carrier's ratio
#: (415.1-B-1 table 4-2, 0.01 chips/s), either sign.
HOLD_AFTER_S = 5.0
HOLD_SCENES = [
    [],
    ["--ramp", "11"],
    ["--ramp", "-11"],
    ["--chip-off", "0.01"],
    ["--chip-off", "-0.01"],
]
#: The harness's `hold` column: what the code loop held.
HOLD_AID, HOLD_LOOP = 0, 1
#: The share of dropouts that come back, at least, a carrier at 95%
#: confidence: the header's claim, over the 500 draws a carrier.
HOLD_BACK = 0.99
#: Section 2.8's run, one per carrier: 16 static draws of 3 s at 10 dB, the
#: symbol errors in each 25-symbol window from the hand-over.
PULLIN_ARGS = [
    "--esn0", "10", "--rate", "0", "--draws", "16", "--secs", "3",
    "--windows", "25",
]  # fmt: skip

#: Section 2.9's rows: the C benchmark's, by state and carrier, with the
#: input samples of one timed round (a dwell searching, a block tracking),
#: as the benchmark prints them. The counts belong to the committed records.
SPEED_ROWS = {
    ("searching", "2.2"): ("steps[search,415.1,2.2GHz]", 504_092),
    ("searching", "2.8"): ("steps[search,415.1,2.8GHz]", 495_091),
    ("tracking", "2.2"): ("steps[track,415.1,2.2GHz]", 65_536),
    ("tracking", "2.8"): ("steps[track,415.1,2.8GHz]", 65_536),
}

#: The allowed loss of the data symbols from the BPSK bound, dB, on the upper
#: end of the 99% interval: LOSS_LIMIT_DB in async_dsss_receiver_ber.c, which
#: asserts it, and the fewest data errors it is asserted at (LOSS_ERRORS).
LOSS_LIMIT_DB = 1.0
LOSS_ERRORS = 3000
#: The committed error-rate sweep: errors on data symbols a point, and its
#: eight points. At 4 dB a burst holds about 220, so this is 18 bursts, enough
#: for the per-burst histogram to have a shape.
BER_ERRORS = 4000
BER_POINTS = [(fc, es) for fc in ("2.2", "2.8") for es in "4567"]

R = Report()

#: Spelled with Union, not `|`: a module-level alias is evaluated at import,
#: and the floor Python (3.9) has no `|` between types.
Rows = list[dict[str, Union[float, str]]]
Blocks = dict[str, Rows]

#: Columns kept as text: the dropout's per-length hold profile is a bit
#: string, which float() would read as a 60-digit number.
_TEXT = {"held", "start"}


def _run(
    args: list[str], harness: Path = HARNESS, passing: bool = True
) -> str:
    """Run a harness; its stdout, or a hard failure that says why.

    A missing binary, or a run whose own assertions failed, is a failure
    rather than a skip: this report has no measurement of its own, and a
    skipped or half-run one is indistinguishable from a passing one in a
    log. `make build` builds both. A trial at too few errors to show the
    loss's limit fails that limit, and is read all the same: `passing` False.
    """
    if not harness.exists():
        raise SystemExit(
            f"async_dsss_receiver: {harness.relative_to(ROOT)} is not built "
            f"-- run `make build` first. Every number in this report is the "
            f"C harnesses'."
        )
    cmd = [str(harness), *args]
    run = subprocess.run(cmd, capture_output=True, text=True, check=False)
    # One failure stops a sweep that ran for an hour: what each run printed
    # is kept, whatever it says.
    RUNS.mkdir(exist_ok=True)
    name = hashlib.sha256(" ".join(cmd).encode()).hexdigest()[:16]
    (RUNS / f"{name}.txt").write_text(
        f"$ {' '.join(cmd)}\n# exit {run.returncode}\n{run.stdout}"
        f"# stderr\n{run.stderr}",
        encoding="utf-8",
    )
    if run.returncode != 0 and (passing or not run.stdout):
        raise SystemExit(
            f"async_dsss_receiver: `{harness.name} {' '.join(args)}` failed "
            f"(exit {run.returncode}):\n{run.stderr[-2000:]}"
        )
    return run.stdout


def _blocks(
    out: str,
    source: str,
    names: tuple[str, ...] = ("dropout",),
) -> Blocks:
    # The shared strict reader (#3801): a row whose field count differs from
    # its header is refused rather than zipped into a misnamed row, as the
    # lock harness's failing-case line once was, into data/ramp.csv. Read
    # as text, then typed here, so `held` stays a bit string.
    blocks = {
        name: [{k: _num(k, v) for k, v in row.items()} for row in rows]
        for name, rows in parse_blocks(out, source, numeric=False).items()
    }
    for name in names:
        if not blocks.get(name):
            raise SystemExit(
                f"async_dsss_receiver: {source} has no `# {name}` block"
            )
    return blocks


#: The error-rate harness's blocks: one row an Es/N0 over every symbol, one a
#: kind of symbol, one a burst.
BER_BLOCKS = ("ber", "split", "burst")


def _with_kinds(blocks: Blocks) -> Rows:
    """The `# ber` rows, each with its point's `# split` rows beside it.

    A kind's columns take its name in front: `data_loss_db` is the loss on
    data symbols, `opening_loss_db` the code-only opening's.
    """
    out: Rows = []
    for r in blocks["ber"]:
        row = dict(r)
        for kind in ("data", "opening"):
            at = [
                s
                for s in blocks["split"]
                if s["kind"] == kind
                and all(s[k] == r[k] for k in ("fc_ghz", "esn0_db", "fs_msps"))
            ]
            if len(at) != 1:
                raise SystemExit(
                    f"async_dsss_receiver: {len(at)} `# split` rows of kind "
                    f"{kind} for one `# ber` row"
                )
            for k in (
                "symbols",
                "errors",
                "ser",
                "loss_db",
                "loss_lo_db",
                "loss_hi_db",
            ):
                row[f"{kind}_{k}"] = at[0][k]
        out.append(row)
    return out


def _loss(r: dict[str, float | str], kind: str) -> str:
    """A kind's loss and its interval, for a table's cell."""
    return (
        f"{float(r[f'{kind}_loss_db']):.2f} dB "
        f"({float(r[f'{kind}_loss_lo_db']):.2f} to "
        f"{float(r[f'{kind}_loss_hi_db']):.2f})"
    )


def _data_ber(r: dict[str, float | str]) -> tuple[float, float]:
    """The data symbols' error rate at the two ends of its interval: the
    bound's rate at the Es/N0 each end's loss leaves."""
    from doppler.ber import ber_theory_ber

    es = float(r["esn0_db"])
    lo, hi = (
        ber_theory_ber(2, 10.0 ** ((es - float(r[k])) / 10.0))
        for k in ("data_loss_lo_db", "data_loss_hi_db")
    )
    return lo, hi


def _num(k: str, v: str) -> float | str:
    if k in _TEXT:
        return v
    try:
        return float(v)
    except ValueError:
        return v


def _sweep() -> Blocks:
    if not SWEEP.exists():
        raise SystemExit(
            "async_dsss_receiver: data/sweep.txt is missing -- run this "
            "validator with --sweep"
        )
    return _blocks(SWEEP.read_text(encoding="utf-8"), "data/sweep.txt")


def _ber_sweep() -> Blocks:
    if not BER_SWEEP.exists():
        raise SystemExit(
            "async_dsss_receiver: data/ber_sweep.txt is missing -- run this "
            "validator with --sweep"
        )
    blocks = _blocks(
        BER_SWEEP.read_text(encoding="utf-8"),
        "data/ber_sweep.txt",
        BER_BLOCKS,
    )
    blocks["ber"] = _with_kinds(blocks)
    return blocks


def _ber_rates(path: Path = BER_RATES) -> Rows:
    if not path.exists():
        raise SystemExit(
            f"async_dsss_receiver: data/{path.name} is missing -- run "
            "`make validate-async-receiver-certify`"
        )
    return _with_kinds(
        _blocks(
            path.read_text(encoding="utf-8"),
            f"data/{path.name}",
            ("ber", "split"),
        )
    )


def _loss_sweep() -> Blocks:
    if not LOSS_SWEEP.exists():
        raise SystemExit(
            "async_dsss_receiver: data/loss_sweep.txt is missing -- run this "
            "validator with --sweep"
        )
    return _blocks(
        LOSS_SWEEP.read_text(encoding="utf-8"),
        "data/loss_sweep.txt",
        ("loss",),
    )


def _noise_data(path: Path, block: str, target: str = "noise") -> Rows:
    name = f"data/{path.name}"
    if not path.exists():
        raise SystemExit(
            f"async_dsss_receiver: {name} is missing -- run "
            f"`make validate-async-receiver-{target}`"
        )
    return _blocks(path.read_text(encoding="utf-8"), name, (block,))[block]


def _false_alarms(rows: Rows) -> tuple[int, int]:
    """The search's tests on noise, and how many of them it declared on.

    A detection still refining when its stream ends is one it declared.
    """
    return (
        sum(int(r["tests"]) for r in rows),
        sum(int(r["seeds"]) for r in rows),
    )


def _rate_span(k: int, n: int) -> str:
    lo, hi = wilson(k, n)
    return f"{lo:.3%} to {hi:.3%}"


def _link(r: dict[str, float | str]) -> str:
    """A noise row's carrier and link, for a table's cell or a limit."""
    raw = ", not pre-compensated" if float(r["raw"]) else ""
    return f"{float(r['fc_ghz']):.1f} GHz{raw}"


def _none_in(n: float) -> float:
    """The most a rate can be, 95%, when `n` of something showed none."""
    return -math.log(0.05) / n


def _tracked(rows: Rows, signal: int) -> Rows:
    return [r for r in rows if int(float(r["signal"])) == signal]


def _section_track(ns: Rows, tr: Rows) -> None:
    """Section 2.4's last part: does `locked` come up on noise?"""
    R.md("#### 2.4.1 `locked` on noise")
    R.md()
    R.md(
        "`locked` must not come up on noise, ever (#3143). It can only "
        "while the receiver tracks, and the fine check lets so few "
        "false seeds through that the search alone gives next to no time on "
        "noise. So a third run lets nearly every false seed through: the "
        "check's "
        "false-alarm rate is raised to all but one in a million once the "
        "receiver is built, where nothing but that decision reads it, and "
        "all else is the receiver a user gets, its 0.3 s hold time and its "
        "new search included. Each seed has a drawn code phase, a Doppler "
        "drawn over the whole searched range and noise of its own, and is "
        "followed until the receiver lets go by itself. The flags are read "
        "every 0.19 ms, less than a code period. The control is the same loop "
        "and count "
        "with a real signal at the 4 dB floor under each seed, in runs of "
        "its own, so none of its time is in the noise's "
        "(`validate_async_dsss_receiver_refine --track-noise`, "
        "`data/noise_track.txt`):"
    )
    R.md()
    flags = ("code", "carrier", "timing", "symbol", "demod")
    R.table(
        [
            "receiver",
            "seeds",
            "refused still",
            "tracked",
            "a track",
            *[f"`{f}` came up" for f in flags],
            "most tests up at once",
            "`locked` came up",
        ],
        [
            [
                _link(r) + (", a real signal" if signal else ""),
                f"{int(r['seeds']):,}",
                f"{int(r['refused']):,}",
                f"{float(r['tracked_s']):,.0f} s",
                f"{float(r['shortest_s']):.2f} to "
                f"{float(r['longest_s']):.2f} s",
                *[f"{int(r[f'{f}_rises']):,}" for f in flags],
                f"{int(r['most_up'])} of 4",
                f"**{int(r['locked_rises']):,}**",
            ]
            for signal in (0, 1)
            for r in _tracked(tr, signal)
        ],
    )
    R.md()
    noise = _tracked(tr, 0)
    secs = sum(float(r["tracked_s"]) for r in noise)
    least = min(float(r["tracked_s"]) for r in noise)
    rose = sum(int(r["locked_rises"]) for r in noise)
    code = sum(int(r["code_rises"]) for r in noise)
    tracks = sum(int(r["tracks"]) for r in noise)
    R.md(
        f"`locked` came up {rose} times in {secs:,.0f} s of tracked noise. "
        + (
            f"None in that long shows at most {600 * _none_in(secs):.3f} in "
            "600 s of tracking noise (95%, all four cases together), and "
            f"{600 * _none_in(least):.1f} for one case alone. "
            if rose == 0
            else ""
        )
        + "With and without pre-compensation, a carrier's runs draw the "
        "same noise and code phases, and only the Doppler differs. "
        "`symbol` and `demod` are one test under two names."
    )
    R.md()
    R.md(
        f"The `code` flag alone came up {code} times, {600 * code / secs:.1f} "
        "in 600 s of tracked noise. That is above the limit for a flag "
        "alone, a 1 in 100 chance in 600 s, and is open in "
        "[doppler#3143](https://github.com/doppler-dsp/doppler/issues/3143)."
    )
    R.md()
    R.md(
        "How often the receiver tracks noise by itself is the search's to say:"
    )
    R.md()
    cells = sorted({(float(r["raw"]), float(r["fc_ghz"])) for r in ns})
    table = []
    for raw, fc in cells:
        rs = [
            r for r in ns if (float(r["raw"]), float(r["fc_ghz"])) == (raw, fc)
        ]
        t = sum(float(r["secs"]) for r in rs)
        n = sum(int(r["seeds"]) - int(r["open"]) for r in rs)
        k = sum(int(r["fine"]) for r in rs)
        most = 600 * n / t * wilson(k, n)[1]
        table.append(
            [
                _link(rs[0]),
                f"{t:,.0f} s",
                f"{n}",
                f"{k}",
                f"{sum(float(r['tracked_s']) for r in rs):.1f} s",
                f"{most:.2f}",
                f"**{sum(int(r['locked_rises']) for r in rs)}**",
                f"{most * _none_in(tracks):.1e}" if rose == 0 else "",
            ]
        )
    R.table(
        [
            "receiver",
            "noise searched",
            "false seeds",
            "passed the check",
            "tracked",
            "tracks in 600 s, at most",
            "`locked` came up",
            "`locked` in 600 s of noise, at most",
        ],
        table,
    )
    R.md()
    R.md(
        "This second table's own tracked time is too short to say anything "
        "of `locked` alone. Its last column is the most tracks 600 s of "
        "noise can give, times the most a track can give by the first table "
        "(each at 95%)."
    )
    R.md()


def section_noise(ns: Rows, nr: Rows, sr: Rows, tr: Rows) -> None:
    """Section 2.4: what a false detection does to the receiver."""
    every, ns = ns, [r for r in ns if not float(r["raw"])]
    R.md("### 2.4 False detections: noise alone")
    R.md()
    R.md(
        "The search declares on noise now and then. Each false detection is "
        "a seed: the refine works on it for one dwell and, when its "
        "fine check does not pass, refuses it, and the receiver "
        "searches again (#3791). Two runs on noise alone, at the design "
        "C/N0's reference. The first is the receiver's own search, so it "
        "says how often a false detection comes, by the clock and a test: a "
        "test is one decided dwell, by the search's own count "
        "(`validate_async_dsss_receiver_refine --search-noise`, "
        "`data/noise_search.txt`):"
    )
    R.md()

    def row(tag: str, rs: Rows) -> list[str]:
        t = sum(float(r["secs"]) for r in rs)
        n = int(sum(float(r["seeds"]) - float(r["open"]) for r in rs))
        tests, declared = _false_alarms(rs)
        no = int(sum(float(r["refused"]) for r in rs))
        k = n - no
        return [
            tag,
            f"{t:,.0f} s",
            f"{tests:,}",
            f"{n}",
            f"one in {t / n:.0f} s" if n else "none",
            f"{declared / tests:.3%} ({_rate_span(declared, tests)})",
            f"{no}",
            f"{k}",
            f"{wilson(k, n)[1]:.2%}" if n else "",
        ]

    R.table(
        [
            "carrier",
            "noise",
            "tests",
            "false seeds",
            "how often",
            "a test",
            "refused",
            "reached tracking",
            "at most (95%)",
        ],
        [
            row(f"{fc:.1f} GHz", [r for r in ns if float(r["fc_ghz"]) == fc])
            for fc in sorted({float(r["fc_ghz"]) for r in ns})
        ]
        + [row("both", ns)],
    )
    R.md()
    R.md(
        "The second gives the receiver false seeds one after another, at "
        "drawn code phases and Dopplers, so it can measure how often one "
        f"gets through (`--noise-only --rates --dwells {NOISE_DWELLS}`, "
        "`data/noise_rates.txt`):"
    )
    R.md()

    def rate(k: float, n: float) -> str:
        lo, hi = wilson(int(k), int(n))
        return f"{int(k)}: {k / n:.3%} ({lo:.3%} to {hi:.3%})"

    R.table(
        [
            "carrier",
            "false seeds",
            "refused",
            "handed over by the fine check",
            "mean dwell",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{int(r['dwells']):,}",
                f"{int(r['refused']):,}",
                rate(float(r["fine"]), float(r["dwells"])),
                f"{float(r['mean_s']):.3f} s",
            ]
            for r in nr
        ],
    )
    R.md()
    R.md(
        "The same check can refuse a real signal. The third run seeds the "
        "receiver on an emitter at the design point, 4 dB, with the seed's "
        "Doppler error drawn across one search row, static and on the "
        "Doppler ramp the receiver is built for "
        f"(`--signal-rates --dwells {SIGNAL_DWELLS}`, "
        "`data/signal_rates.txt`). Each stream starts at a drawn point of a "
        "symbol. The dwells that can show a refusal of a good seed by a "
        "data transition (doppler#4044) are those with a symbol edge in the "
        "middle half of the refine's first code period where the sign turns, "
        "so they are counted:"
    )
    R.md()
    R.table(
        [
            "carrier",
            "ramp",
            "real seeds",
            "sign turned in mid first period",
            "handed over by the fine check",
            "refused",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                "static"
                if float(r["rate_hz_s"]) == 0
                else f"±{float(r['rate_hz_s']):.0f} Hz/s",
                f"{int(r['dwells']):,}",
                f"{int(r['turn_mid']):,}",
                f"{int(r['fine']):,}",
                rate(float(r["refused"]), float(r["dwells"])),
            ]
            for r in sr
        ],
    )
    R.md()
    sk = sum(int(r["refused"]) for r in sr)
    sn = sum(int(r["dwells"]) for r in sr)
    st = sum(int(r["turn_mid"]) for r in sr)
    R.md(
        "**What this settles.** A false detection costs the receiver the "
        "refine's dwell and the wait for the next block boundary, unless the "
        "fine check passes on noise. One that passes is tracked until "
        "the release rule lets it go. The check is designed to pass noise "
        "on 0.100% of false seeds. "
        "That its rate is not shown to exceed it is asserted in section 4. "
        "This run cannot show more than that: the bound it reached is the "
        "upper end of each interval above. That the fine check's threshold "
        "holds noise under 0.100% is shown on the estimator alone, over "
        "millions of dwells, in [its own report](../../../../estimation/"
        "tests/validation/ppe/results.md) (section 2.9). "
        f"Of {sn:,} real signals at the design C/N0, {sk} were "
        f"refused: at most {wilson(sk, sn)[1]:.2%} (95%), against the "
        f"{FINE_MISS:.0%} the fine hand-over is designed to miss (section "
        "4). One that is refused waits for the search to find it again. "
        f"The sign turned in the middle of the first period on {st:,} of "
        "them; were every refusal one of those, that is at most "
        f"{wilson(min(sk, st), st)[1]:.2%} of the times it happens."
    )
    R.md()
    R.md(
        "**What it does not.** How often a signal weaker than the design "
        "C/N0 is refused is not measured. A receiver built with `refine` "
        "false, or at a configuration with no fine hand-over, tracks its "
        "seed unconfirmed. And this noise is white: a self-jammer or another "
        "code's sidelobe is not in it."
    )
    R.md()
    _section_track(every, tr)


#: The loss harness's stages, in the order they compose, and what each adds.
LOSS_STAGES = (
    ("S0", "the ideal despread: exact carrier, code and symbol edges"),
    ("S1", "ideal sums over the receiver's K partials a code period"),
    ("S1d", "the shipped Dll at K, held at truth"),
    ("S2", "+ the shipped RateConverter, at oracle timing"),
    ("S3", "+ the shipped MpskReceiver, the receiver's parameters"),
    ("S4", "the whole receiver: its search, refine and hand-over"),
)


def section_rates(rows: Rows, raw: Rows) -> None:
    """Section 2.6's points again: the other capture rate, the raw link."""
    R.md("#### At the other capture rate (`data/ber_rates.txt`)")
    R.md()
    R.md(
        "The same points and error count, on data symbols, in a capture of "
        f"{' and '.join(OTHER_FS)} MSa/s in place of 11. The capture loss is "
        "what sampling the shaped signal at that rate costs, derived, and it "
        "is inside the loss beside it. Held to the same limit (section 4)."
    )
    R.md()
    _rates_table(rows)
    R.md("#### Without pre-compensation (`data/ber_raw.txt`)")
    R.md()
    R.md(
        "The same points and error count on the raw link's receiver, at both "
        "capture rates: the offset uniform over what the link has at its "
        "carrier, on its way to zero as fast as an overhead pass's moves. "
        "Held to the same limit."
    )
    R.md()
    _rates_table(raw)


def _rates_table(rows: Rows) -> None:
    R.table(
        [
            "capture",
            "carrier",
            "Es/N0",
            "slipped",
            "BER, data symbols",
            f"loss, data ({100.0 * float(rows[0]['conf']):.0f}% interval)",
            "of which capture",
            "loss, opening",
            "bursts settled",
        ],
        [
            [
                f"{float(r['fs_msps']):.0f} MSa/s",
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{float(r['esn0_db']):.0f} dB",
                f"{int(r['slipped'])}",
                f"{float(r['data_ser']):.2e}",
                _loss(r, "data"),
                f"{float(r['capture_loss_db']):.2f} dB",
                _loss(r, "opening"),
                f"{int(r['bursts']) - int(r['unsettled'])} of "
                f"{int(r['bursts'])}",
            ]
            for r in rows
        ],
    )
    R.md()


def section_loss(lsw: Blocks) -> None:
    rows = lsw["loss"]
    k_rx = int(next(r["k"] for r in rows if r["stage"] == "S1d"))
    es_pts = sorted({float(r["esn0_db"]) for r in rows})

    def at(es: float, stage: str, k: int | None = None) -> dict:
        for r in rows:
            if (
                float(r["esn0_db"]) == es
                and r["stage"] == stage
                and (k is None or int(r["k"]) == k)
            ):
                return r
        raise SystemExit(f"async_dsss_receiver: no {stage} row at {es} dB")

    R.md("### 2.7 Where the loss goes (`data/loss_sweep.txt`)")
    R.md()
    R.md(
        "`native/validation/async_dsss_receiver_loss.c`, at the retired "
        "3.069 Mcps point (two samples a chip, 2,700 sym/s) and not at "
        "415.1-B-1, whose split is not measured yet (doppler#3156). The "
        "stimulus is at known truth (the synth's carrier, its chips from "
        "sample 0, its symbol edges), so its start is fixed, not drawn: it "
        "explains the loss and certifies nothing. More and more of the "
        "shipped chain, "
        "each stage scored as a BER-equivalent loss, the Es/N0 the bound "
        "needs for the stage's rate subtracted from the Es/N0 applied. "
        "Every stage but S4 is scored on the same symbols and noise, so a "
        "step between stages carries less counting noise than either loss. "
        "S4 is the whole receiver on the same bursts, scored over its own "
        "settled window. Every loss here is over every symbol: this stimulus "
        "sends data in all of them, with no code-only opening to leave out."
    )
    R.md()
    head = ["stage"]
    for es in es_pts:
        head += [f"loss at {es:.0f} dB", "step"]
    body = []
    for stage, what in LOSS_STAGES:
        line = [f"{stage}: {what}"]
        for es in es_pts:
            r = at(es, stage, k_rx if stage == "S1" else None)
            prev = {
                "S0": None,
                "S1": "S0",
                "S1d": "S1",
                "S2": "S1d",
                "S3": "S2",
                "S4": "S3",
            }[stage]
            loss = float(r["loss_db"])
            if prev is None:
                step = ""
            else:
                p = at(es, prev, k_rx if prev == "S1" else None)
                step = f"{loss - float(p['loss_db']):+.2f} dB"
            n_bad = int(r["unsettled"])
            line += [
                f"{loss:.2f} dB ({int(r['errors']):,} errors)"
                + (f", {n_bad} burst(s) not settled" if n_bad else ""),
                step,
            ]
        body.append(line)
    R.table(head, body)
    R.md()
    ks = sorted({int(r["k"]) for r in rows if r["stage"] == "S1"})
    R.md(
        "The cut alone, against K: ideal sums at known timing, the same "
        "bursts. A partial that straddles a symbol edge carries both symbols, "
        f"and the receiver runs at K = {k_rx}."
    )
    R.md()
    R.table(
        ["K a code period"] + [f"S1 loss at {es:.0f} dB" for es in es_pts],
        [
            [f"{k}" + (" (the receiver)" if k == k_rx else "")]
            + [f"{float(at(es, 'S1', k)['loss_db']):.2f} dB" for es in es_pts]
            for k in ks
        ],
    )
    R.md()


def _pullin_windows() -> dict[str, dict[str, list[list[int]]]]:
    """The `# windows` rows of `data/pullin_windows.txt`, by bank and carrier.

    `--sweep` writes it: one `# bank <name>: <the command, commit and
    box>` line, then one row per draw of
    `validate_async_dsss_receiver_pullin --windows` at both carriers:
    `# windows fc <GHz> ... w <W>: e0 e1 ...`, the symbol errors in
    consecutive windows of W symbols from the hand-over.
    Returns ``{bank: {carrier: [draw's window counts, ...]}}``.
    """
    if not PULLIN_WINDOWS.exists():
        raise SystemExit(
            "async_dsss_receiver: data/pullin_windows.txt is missing -- "
            "see section 2.8 for the command that writes it"
        )
    out: dict[str, dict[str, list[list[int]]]] = {}
    bank = ""
    for line in PULLIN_WINDOWS.read_text(encoding="utf-8").splitlines():
        if line.startswith("# bank "):
            bank = line[len("# bank ") :].split(":", 1)[0]
            out[bank] = {}
        elif line.startswith("# windows "):
            head, counts = line.split(":", 1)
            fc = head.split()[3]
            out[bank].setdefault(fc, []).append(
                [int(c) for c in counts.split()]
            )
    return out


def section_pullin(pw: dict[str, dict[str, list[list[int]]]]) -> None:
    W = 25  # the run's --windows
    R.md(
        "### 2.8 Errors while the timing pulls in (`data/pullin_windows.txt`)"
    )
    R.md()
    R.md(
        "`native/validation/async_dsss_receiver_pullin.c --windows 25` at "
        "10 dB, static, 16 draws of 3 s a carrier: the demodulator's symbol "
        f"errors in each window of {W} symbols from the hand-over, summed "
        "over the draws that aligned. Sections 2.5 and 2.6 score from the "
        "settled point, hundreds of symbols later, so these errors are in "
        "neither."
    )
    R.md()
    rows = []
    for _bank, by_fc in pw.items():
        for fc, draws in sorted(by_fc.items()):
            n = max(len(d) for d in draws)
            tot = [sum(d[k] for d in draws if k < len(d)) for k in range(n)]
            last = max((k for k in range(n) if tot[k]), default=-1)
            rows.append(
                [
                    f"{fc} GHz",
                    f"{len(draws)}",
                    " ".join(str(t) for t in tot[: last + 2]),
                    f"{sum(tot)}",
                    f"{(last + 1) * W}",
                ]
            )
    R.table(
        [
            "carrier",
            "draws",
            f"errors a {W}-symbol window, summed",
            "errors",
            "last error by symbol",
        ],
        rows,
    )
    R.md()
    R.md(
        "The demodulator pulls its timing in after every hand-over, and the "
        "errors it makes doing so are not in the pooled rate: "
        + " and ".join(
            f"{r[3]} over {r[1]} draws at {r[0]}, the last by symbol {r[4]}"
            for r in rows
        )
        + ". A feedforward timing estimate at the hand-over is the design "
        "meant to remove the transient (`docs/design/ratesync-timing.md` "
        "section 9.3)."
    )
    R.md()


def _hits_sum(rows: Rows, *keys: str) -> list[int]:
    return [sum(int(r[k]) for r in rows) for k in keys]


def section_hits(rows: Rows) -> None:
    """Section 2.10: the fine estimate on the search's own hits."""
    R.md("### 2.10 The refine's estimate (`data/refine_hits.txt`)")
    R.md()
    R.md(
        "The refine measures the carrier once a seed, with the fine "
        "estimate, and hands it over when its check passes; else the seed "
        "is refused. `validate_async_dsss_receiver_refine --hits` compares "
        "what was handed over with the channel's own offset (#4006). Right "
        "is within `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`, the error inside "
        "which the carrier loop locks in its normal time; a larger one "
        "takes longer and is not lost for it. Until #4006 a refused seed "
        "could still be handed over with `CarrierAcquisition`'s estimate; "
        "[the run that compared the two](https://github.com/doppler-dsp/"
        "doppler/blob/c636da502/docs/design/"
        "async-dsss-receiver-measurements/estimators-c833269b0/"
        "refine_both.txt) is why it no longer is. Run on "
        + HITS_PROVENANCE.read_text(encoding="utf-8").strip()
        + "."
    )
    R.md()
    R.md(
        "**What the receiver's own search produces.** Each dwell's seed is "
        "the search's first hit on the emitter. A hit more than a chip off "
        "in code phase is a false one: it is passed over, counted in the "
        "last column, and not followed through the refine, so this run does "
        "not say what becomes of it. 4 dB is the requirement, 3 dB its "
        "margin. The "
        "interval is Wilson's, 95%, on the dwells where the estimate "
        "was wrong or refused. The signal's sign turning in the "
        "middle half of the refine's first code period is what could refuse "
        "a good hit (doppler#4044), so the dwells where it did are counted. "
        "They are few: the search finds most of its hits inside the "
        "code-only window, where nothing turns."
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "ramp",
            "dwells",
            "in the code-only window",
            "sign turned in mid first period",
            "wrong",
            "refused",
            "either, at most",
            "worst seed error",
            "false hits passed over",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{float(r['esn0_db']):.0f} dB",
                f"{float(r['rate_hz_s']):.0f} Hz/s",
                f"{int(r['dwells']):,}",
                f"{int(r['in_window']) / int(r['dwells']):.0%}",
                f"{int(r['turn_mid']):,}",
                f"{int(r['wrong'])}",
                f"{int(r['refused'])}",
                f"{1 - float(r['right_lo']):.2%}",
                f"{float(r['worst_seed_err_hz']):,.0f} Hz",
                f"{int(r['passed_over'])}",
            ]
            for r in rows
            if r["range"] == "search" and float(r["esn0_db"]) >= 3
        ],
    )
    R.md()
    sel = [
        r for r in rows if r["range"] == "search" and float(r["esn0_db"]) >= 3
    ]
    n, turned, refused, window = _hits_sum(
        sel, "dwells", "turn_mid", "refused", "in_window"
    )
    R.md(
        f"**Where the search finds the signal.** {window / n:.0%} of these "
        f"hits lie in the code-only window, {CODE_ONLY_SHARE:.1%} of a frame: "
        "with no data in it, the search's coherent sum is whole there. "
        f"So the sign turned in the middle of the first period on only "
        f"{turned:,} of {n:,}, and {refused} refused says little about that "
        f"case: at most {wilson(min(refused, turned), turned)[1]:.1%} of the "
        "times it happens (95%). Section 2.4's seeds given by hand meet it "
        "far more often, and they are what shows that a data transition no "
        "longer refuses a good seed."
    )
    R.md()
    R.md(
        f"**Characterization, {HITS_CHAR_DWELLS} dwells a cell, both "
        "carriers and both ramps added.** Weaker signals, and seeds given by "
        "hand with an error drawn evenly: `row` within one search row, "
        "`bound` across +/-3,000 Hz, `past` from there to one alias of the "
        "fine estimate. These inform; they decide nothing."
    )
    R.md()
    out = []
    for rng in ("search", "row", "bound", "past"):
        for es in (4, 3, 2, 1, 0):
            if rng == "search" and es >= 3:
                continue
            sel = [
                r
                for r in rows
                if r["range"] == rng and float(r["esn0_db"]) == es
            ]
            sums = _hits_sum(sel, "dwells", "right", "wrong", "refused")
            out.append([f"`{rng}`", f"{es} dB"] + [f"{v:,}" for v in sums])
    R.table(
        ["seeds", "Es/N0", "dwells", "right", "wrong", "refused"],
        out,
    )
    R.md()


def _hold_pick(rows: Rows, hold: int, after: float, fc: str) -> Rows:
    """The settled draws of one rule, cut and carrier."""
    return [
        r
        for r in rows
        if int(r["hold"]) == hold
        and float(r["after_s"]) == after
        and f"{float(r['fc_ghz']):.1f}" == fc
        and int(r["settled"])
    ]


def _hold_back(rows: Rows) -> int:
    """How many came back: tracking, both flags up, on the emitter."""
    return sum(int(r["outcome"]) == 0 for r in rows)


def section_hold(rows: Rows) -> None:
    """Section 2.11: a one-second dropout, and what the code loop holds."""
    R.md("### 2.11 A signal that drops out for a second (`data/hold.txt`)")
    R.md()
    R.md(
        "The receiver tracks at 4 dB Es/N0, the lowest it is designed for, "
        "and the signal is cut for 1 s with the noise on "
        "(`validate_async_dsss_receiver_lock --longdrop`). It is back when, "
        "1 s after the return, the receiver still tracks with both lock "
        "flags up and its code within half a chip of the emitter's. Cut "
        f"{HOLD_AFTER_S:.0f} s after the hand-over, the draws are split "
        "evenly over five scenes: plain, a carrier ramp of 11 Hz/s and a "
        "chip rate 0.01 chips/s off the carrier's ratio, either sign. The "
        "receiver holds the carrier's aid and no rate of the code loop's "
        "own (#4086). The other rows are the control, the same draws with "
        "the last rate the loop had with both flags up held instead, which "
        "is what the receiver did before #4055. The interval is Wilson's, "
        "95%. Run on "
        + HOLD_PROVENANCE.read_text(encoding="utf-8").strip()
        + "."
    )
    R.md()
    names = {
        HOLD_AID: "the aid alone, as shipped",
        HOLD_LOOP: "control: the loop's rate too",
    }
    table = []
    for after in sorted({float(r["after_s"]) for r in rows}):
        for hold in (HOLD_AID, HOLD_LOOP):
            for fc in ("2.2", "2.8"):
                got = _hold_pick(rows, hold, after, fc)
                if not got:
                    continue
                k = _hold_back(got)
                lo, hi = wilson(k, len(got))
                drift = [float(r["drift_chip"]) for r in got]
                rms = math.sqrt(sum(d * d for d in drift) / len(drift))
                table.append(
                    [
                        f"{fc} GHz",
                        f"{after:g} s",
                        names[hold],
                        f"{k} of {len(got)}",
                        f"{lo:.1%} to {hi:.1%}",
                        f"{rms:.3f}",
                        f"{max(abs(d) for d in drift):.2f}",
                    ]
                )
    R.table(
        [
            "carrier",
            "cut after",
            "the code loop holds",
            "back",
            "interval",
            "code drift, chips rms",
            "worst",
        ],
        table,
    )
    R.md(
        "Not covered: a dropout longer than 1 s, a signal below the design "
        "C/N0, and a receiver with no carrier frequency to aid it, which "
        "holds its loop's rate because nothing else knows its clock. A "
        "second dropout soon after a return is the C test's "
        "(`_test_what_a_hold_keeps`, row `second`)."
    )
    R.md()


#: Section 2.14's rows, as the harness names them.
LEAVES_WHAT = {
    "other": "another signal, {} after the first",
    "same": "the same signal, back after {}",
    "code": "no data for {}, after data",
    "code-first": "no data for {}, from the arrival",
    "steady": "a steady signal for {}",
    "held-phase": "another signal at once, on the held code phase and half "
    "the symbol rate off",
}


def _ms(t: float) -> str:
    return "none" if not math.isfinite(t) else f"{t:,.0f} ms"


#: Section 2.16's rows, as the harness names them. `-out` is the stretch
#: outside the range, before the first signal is back.
EVENTS_WHAT = {
    "start": "the first signal",
    "fade": "gone for 5 ms to 1.5 s, and back",
    "partial": "2 to 20 dB weaker for up to 2 s",
    "flicker": "on and off for 2 s, every 10 to 400 ms",
    "swap": "another signal, at once or up to 0.6 s later",
    "pull-in": "back for up to 1.2 s and gone again",
    "twice": "two short losses close together",
    "far-out": "another signal, outside the range",
    "far": "the first one again, after that",
}


def section_events(rows: Rows, total: dict[str, float | str]) -> None:
    """Section 2.16: what a user sees as signals come and go at random."""
    R.md("### 2.16 Signals that come and go at random (`data/events.txt`)")
    R.md()
    R.md(
        f"{int(total['draws'])} draws of six events each, in random order and "
        "at random lengths, each followed by 4 s of steady signal. Two "
        "emitters, each with its own code phase, Doppler, rate and data; "
        "2.2 and 2.8 GHz pre-compensated at 4, 10 and 18 dB, and 2.8 GHz at "
        "10 dB without. A signal never steps in frequency: carrier and code "
        "change together, because it is another one, or the same one back. "
        "Run on "
        + EVENTS_PROVENANCE.read_text(encoding="utf-8").strip()
        + ", by `make validate-async-receiver-events`."
    )
    R.md()

    def three(r: dict[str, float | str], k: str) -> str:
        return ", ".join(
            _ms(float(r[f"{k}_{q}"])) for q in ("med", "p95", "max")
        )

    R.table(
        [
            "what happens", "Es/N0", "times",
            "`locked` for good after: median, 95%, longest", "not by the end",
            "`locked` up with no signal: median, 95%, longest",
            "up off the signal there, longest",
            "went up or down with none; with one",
            "the last, after its end; its start",
            "with an inverted run", "until", "too few symbols to see one",
        ],
        [
            [
                EVENTS_WHAT[str(r["event"])],
                f"{float(r['esn0_db']):.0f} dB",
                f"{int(r['n'])}",
                three(r, "back_ms") if int(r["never"]) < int(r["n"]) else "",
                f"{int(r['never'])}",
                three(r, "quiet_ms") if int(r["quiets"]) else "",
                _ms(float(r["other_ms_max"])),
                f"{int(r['quiet_turns'])}; {int(r['turns'])}",
                f"{_ms(float(r['quiet_last_ms']))}; {_ms(float(r['last_ms']))}",  # noqa: E501
                f"{int(r['inverted'])}",
                _ms(float(r["inverted_ms_max"])) if int(r["inverted"]) else "",
                f"{int(r['few_sym'])}",
            ]
            for r in rows
        ],
    )  # fmt: skip
    R.md()
    R.md(
        "These are what to expect, and nothing is asserted on them. The "
        "times count from the start of the steady signal, or of the signal "
        "outside the range. `locked` goes down once after a signal ends and "
        "up once after one starts, and more than that is it going up and "
        "down on the way. An inverted run is 32 symbols of which 16 or more "
        "are wrong, with `locked` and `polarity_known` both up, in the "
        "steady signal. It counts the symbols of a `locked` that is still "
        "up from the signal before, which are not the new one's data; "
        "section 2.14 counts only those with `locked` on the signal there. "
        f"In {int(total['quiets']):,} stretches with no signal the receiver "
        f"let go in {int(total['released'])}, at most "
        f"{_ms(float(total['release_ms']))} after the signal's end, and the "
        "longest it held on to is "
        f"{_ms(float(total['kept_ms']))} long. After it let go it was "
        f"watched on noise for {float(total['noise_s']):.0f} s in all. A "
        "silence that begins while the receiver is searching is not in those: "
        "[section 2.4.1](#241-locked-on-noise) counts the locks on noise "
        "during the search."
    )
    R.md()


def section_leaves(rows: Rows, cuts: Rows) -> None:
    """Section 2.14: the signal goes, and another or the same one comes."""
    R.md("### 2.14 The signal leaves (`data/leaves.txt`)")
    R.md()
    R.md(
        "`Ccsds415Receiver` as it comes: it holds on for 0.3 s and then "
        "searches again. Both carriers and both links, with and without "
        "pre-compensation, each at its steepest Doppler rate where the run "
        "is short enough to stay in range, and the code always moves with "
        "the carrier. Another signal is drawn afresh in code phase, Doppler, "
        "symbol phase and data. `locked` means on the signal that is there: "
        "carrier within 100 Hz and code within a chip, kept for 0.2 s, and "
        "the times count from the arrival, or from the data's return. "
        "Inverted means a run of 32 symbols with 16 or more of them wrong. "
        "Run on " + LEAVES_PROVENANCE.read_text(encoding="utf-8").strip() + "."
    )
    R.md()
    R.table(
        [
            "what happens", "Es/N0", "draws", "ends `locked`",
            "`locked` after, median", "worst", "longest false `locked`",
            "let go",
            "inverted, `locked`", "and `polarity_known`",
            "`locked` up with no signal: median, longest",
            "went up or down with none; with one", "the last, after",
            "seconds on noise", "`locked` on noise",
        ],
        [
            [
                LEAVES_WHAT[str(r["case"])].format(f"{float(r['t_s']):g} s"),
                f"{float(r['esn0_db']):.0f} dB",
                f"{int(r['draws'])}",
                f"{int(r['ends_on'])}",
                _ms(float(r["median_ms"])),
                _ms(float(r["worst_ms"])),
                _ms(float(r["false_ms"])),
                f"{int(r['let_go'])}",
                f"{int(r['inverted_locked'])}",
                f"{int(r['inverted_known'])}",
                f"{_ms(float(r['quiet_med_ms']))}, "
                f"{_ms(float(r['quiet_max_ms']))}"
                if int(r["quiets"])
                else "",
                f"{int(r['quiet_turns'])}; {int(r['turns'])}",
                _ms(float(r["last_ms"])),
                f"{float(r['noise_s']):.0f}" if int(r["quiets"]) else "",
                f"{int(r['noise_locks'])}" if int(r["released"]) else "",
            ]
            for r in rows
        ],
    )  # fmt: skip
    R.md(
        "`Let go` and the two inverted columns count draws. The next two say "
        "what `locked` did while the signal went and the next one came: for "
        "how long it stayed up with nothing there, and how often it went up "
        "or down in all the draws, where one time each way is normal. The "
        "last two are the time watched after the receiver let go and before "
        "a signal came, and how often `locked` came up in it, which fails. "
        "The symbols right after a loss "
        "can be inverted under `locked`, and `polarity_known` says so: it is "
        "0 until a code-only window has been read since the symbol lock came "
        "back. The last rows are the known limit, and nothing is claimed of "
        "them: the new signal has to land within a chip of the held code "
        "phase, before the old one is let go. The symbol lock flag can then "
        "come up again and again on the wrong carrier, and each time the "
        "release clock starts from 0. These rows are watched for 30 s and "
        "the others for 5 s; a `worst` of none is a draw that was not "
        "`locked` on the new signal by then. The worst is the longest of "
        "these draws, not a bound."
    )
    R.md()
    R.md(
        f"{int(cuts[0]['draws'])} of the draws gave a second receiver the "
        "same input in calls of a second and not of 4,096 samples. "
        f"{int(cuts[0]['same'])} of them gave the same symbols, byte for "
        "byte, and ended in the same state at the same sample."
    )
    R.md()


#: The point's capture rate, samples a second.
FS_IN = 11.0e6
#: The lock harness's stories: each one's carrier, Hz.
EPOCH_STORIES = {
    "lifecycle-10db": 2.8e9,
    "lifecycle-4db": 2.8e9,
    "lifecycle-10db-lo": 2.2e9,
    "lifecycle-4db-lo": 2.2e9,
}
#: The code NCO's phase is on its sample to a hundredth of a chip, the count of
#: epochs to one.
EPOCH_CHIP = 0.01
EPOCH_COUNT = 1.0


def code_phases(path: Path, fc: float, moved: float = 0.0) -> dict:
    """How far one capture's code phases are from where they should be.

    ``rx.phase.code`` is the receiver's own code NCO on the record's input
    sample, once a code period while it tracks. The emitter's code phase on
    that sample is its truth at the block's start run on at its chip rate; what
    the receiver's own error (``err.code_chip``) does not account for is the
    record's misplacing: a sample is 0.28 of a chip. The receiver's code reads
    half an input sample low (the header, ``<prefix>.phase.code``). ``moved``
    puts every record that many chips late: the case the limit rejects.
    """
    cap = read_capture(path, index=True)
    chip = fc * 31.0 / (221.0 * 96.0)
    closed, number = cap["rx.epoch.n"]
    at, own = cap["rx.phase.code"]
    at = at.astype(np.float64)
    block, code = cap["truth.code"]
    k = np.clip(np.searchsorted(block, at, "right") - 1, 0, None)
    rate = chip * (1.0 + cap["truth.hz"][1][k] / fc)
    truth = code[k] + (at - block[k]) / FS_IN * rate - 0.5 * chip / FS_IN
    err_at, err = cap["err.code_chip"]
    off = own + moved - truth - np.interp(at, err_at, err)
    off = (off + 511.5) % 1023.0 - 511.5
    # Between two blocks that both have an error: the loops ran in between.
    j = np.searchsorted(err_at, at, "right")
    inside = (j > 0) & (j < len(err_at))
    j = np.clip(j, 1, len(err_at) - 1)
    live = inside & (err_at[j] - err_at[j - 1] <= np.diff(block).max())
    return {
        "tracked": int(live.sum()),
        "placed": int((live & np.isfinite(off)).sum()),
        "worst": float(np.max(np.abs(off[live]))),
        "last": float(number[-1]),
        "elapsed": float(closed[-1] / FS_IN * chip / 1023.0),
        "steps": sorted({int(x) for x in np.diff(number)}),
    }


def epoch_rows() -> Rows:
    """The four stories' phases, and the first one's moved half a chip."""
    with tempfile.TemporaryDirectory() as tmp:
        _run(["--telemetry", tmp, "--emit"])
        rows = [
            {"story": s, "moved": 0.0}
            | code_phases(Path(tmp) / f"{s}.tlm", fc)
            for s, fc in EPOCH_STORIES.items()
        ]
        s, fc = next(iter(EPOCH_STORIES.items()))
        rows.append(
            {"story": s, "moved": 0.5}
            | code_phases(Path(tmp) / f"{s}.tlm", fc, moved=0.5)
        )
    return rows


def section_epoch(rows: Rows) -> None:
    """Section 2.12: the telemetry's code epochs against the emitter's."""
    R.md("### 2.12 The code epoch the telemetry counts")
    R.md()
    R.md(
        "Four captures of one emitter's life, noise, arrival, three fades "
        "and departure (`validate_async_dsss_receiver_lock --telemetry DIR "
        "--emit`, 2.6 s each). While the receiver tracks, `.phase.code` is "
        "its code NCO's phase on the record's own input sample, once a code "
        "period. The table compares that with the emitter's code phase on "
        "the same sample, less the code error the receiver has there. A "
        "record one sample off would read 0.28 of a chip or more. The count "
        "is `.epoch.n` at the end, "
        "against the time gone by in nominal code periods. The last row is "
        "the first capture with every phase moved half a chip. What each "
        "probe shows is drawn in the "
        "[measurements](../../../../../../docs/design/"
        "async-dsss-receiver-measurements.md"
        "#1235-what-was-measured-2026-12-24-a-signals-life-on-the-code-epoch)."
    )
    R.md()
    R.table(
        [
            "story",
            "phases while tracking",
            "placed",
            "furthest off, chips",
            "last number",
            "elapsed, periods",
            "steps",
        ],
        [
            [
                str(r["story"])
                + (f", moved {r['moved']:g} chip" if r["moved"] else ""),
                f"{r['tracked']:,}",
                f"{r['placed']:,}",
                f"{r['worst']:.4f}",
                f"{r['last']:.0f}",
                f"{r['elapsed']:.2f}",
                ", ".join(str(x) for x in r["steps"]),
            ]
            for r in rows
        ],
    )
    R.md()


def _release_text() -> str:
    if not RELEASE.exists():
        raise SystemExit(
            "async_dsss_receiver: data/release.txt is missing -- run `make "
            "validate-async-receiver-certify`"
        )
    return RELEASE.read_text(encoding="utf-8")


def _more(r: dict[str, float | str]) -> tuple[float, float, float]:
    """How many times the release's errors a symbol, and the 99% interval.

    Over the symbols each scored, which differ by under a percent.
    Two counts of rare errors, taken as independent. The draws are the same,
    so where the errors are the noise's own the interval is too wide.
    """
    new, old = float(r["new_errors"]), float(r["old_errors"])
    if not (new and old):
        return math.nan, math.nan, math.nan
    ratio = (new / float(r["new_scored"])) / (old / float(r["old_scored"]))
    half = math.exp(Z99 * math.sqrt(1.0 / new + 1.0 / old))
    return ratio, ratio / half, ratio * half


@functools.cache
def _lock_s() -> float:
    """The time `locked` is due in, s: the point's, as the harness says."""
    out = _run(["limits", "--emit"], RATE_HARNESS)
    rows = _blocks(out, "the rate harness's `limits`", ("limits",))["limits"]
    return float(rows[0]["lock_s"])


def _later_ms(b: Blocks) -> dict[float, float]:
    """The most a start may be later than the release's, ms, by carrier."""
    return {float(r["fc_ghz"]): float(r["later_ms"]) for r in b["later"]}


def _later_block(name: str) -> str:
    """How much later than the release's this receiver's loops settle.

    The release's demodulator has a carrier loop that this tree's has not:
    its bandwidth and damping are read from the release's own header, and the
    rate harness works out the rest from the loops as they are built.
    """
    path = "native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h"
    header = subprocess.run(
        ["git", "show", f"{name}:{path}"],
        capture_output=True, text=True, check=True, cwd=ROOT,
    ).stdout  # fmt: skip
    loop = []
    for key in ("BN_CARRIER", "ZETA"):
        full = f"DP_ASYNC_DSSS_RX_DEMOD_{key}"
        got = re.findall(rf"^#define {full} (\S+)$", header, re.M)
        if len(got) != 1:
            raise SystemExit(
                f"async_dsss_receiver: {name} has no `#define {full}`, so "
                "how much later a start may lock is not known"
            )
        loop += got
    out = _run(["later", *loop, "--emit"], RATE_HARNESS)
    return "# later\n" + "\n".join(_join([out])["later"]) + "\n"


def section_release(b: Blocks) -> None:
    """Section 2.15: the points and the starts on a release as well."""
    said = RELEASE_PROVENANCE.read_text(encoding="utf-8").strip()
    name = said.rsplit(" ", 1)[1]
    R.md(f"### 2.15 Against {name} (`data/release.txt`)")
    R.md()
    R.md(
        f"The error-rate harness and the pull-in harness as {name} had them, "
        "built from its tag, beside this tree's. A seed is the same signal "
        "and noise on both. Errors are counted over the bursts that settled "
        "and did not slip on either, every symbol of them, and compared a "
        "symbol scored. Run on "
        f"{said}, by `make validate-async-receiver-certify`."
    )
    R.md()
    R.md(
        f"{name} has one receiver for both links, so the raw rows compare it "
        "with the raw setting, whose offsets are drawn over the raw span: "
        "the noise is the same, the offset is not. These rows are measured "
        "and nothing is asserted on them."
    )
    R.md()

    def both(r: dict[str, float | str], k: str) -> str:
        return f"{int(r['new_' + k])}, {int(r['old_' + k])}"

    R.table(
        [
            "link",
            "Doppler rate",
            "capture",
            "carrier",
            "Es/N0",
            "bursts",
            f"settled: now, {name}",
            "slipped",
            "errors",
            "times as many (99% interval)",
        ],
        [
            [
                str(r["link"]),
                f"{float(r['rate_hz_s']):g} Hz/s",
                f"{float(r['fs_msps']):.0f} MSa/s",
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{float(r['esn0_db']):.0f} dB",
                f"{int(r['bursts'])}",
                both(r, "settled"),
                both(r, "slipped"),
                both(r, "errors"),
                "{:.3f} ({:.3f} to {:.3f})".format(*_more(r))
                if min(float(r["new_errors"]), float(r["old_errors"])) >= 100
                else "too few",
            ]
            for r in b["bursts"]
        ],
    )
    R.md()
    R.md(
        f"**Time to `locked`**, {RELEASE_STARTS} starts a cell of "
        f"{RELEASE_START_S} s, from the signal's first sample. `later by` is "
        "the one to read: each start is compared with itself on the other "
        "receiver, and this is the median of those differences, with its 99% "
        "interval (bootstrap). The last two columns are each receiver's own "
        "median and 95%. They can lie tens of milliseconds apart where "
        "`later by` is 0: the starts are spread widely, and some "
        "come a little sooner and some a little later, so another start is in "
        "the middle. A start not locked in its run counts as the latest."
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "Doppler rate",
            f"locked: now, {name}",
            "later by, start by start",
            "median, 95%: now",
            name,
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{float(r['esn0_db']):.0f} dB",
                f"{float(r['rate_hz_s']):g} Hz/s",
                f"{both(r, 'locked')} of {int(r['starts'])}",
                f"{float(r['diff_ms']):.0f} ms "
                f"({float(r['diff_lo']):.0f} to {float(r['diff_hi']):.0f})",
                f"{float(r['new_med_ms']):.0f}, "
                f"{float(r['new_p95_ms']):.0f} ms",
                f"{float(r['old_med_ms']):.0f}, "
                f"{float(r['old_p95_ms']):.0f} ms",
            ]
            for r in b["starts"]
        ],
    )
    R.md()
    R.md(
        "A start may be later by what this receiver's loops take to settle "
        f"beyond {name}'s: "
        + " and ".join(
            f"{v:.1f} ms at {fc:g} GHz" for fc, v in _later_ms(b).items()
        )
        + ". This limit was computed after these starts had been read, and is "
        "tighter than the 100 ms the run was started with."
    )
    R.md()
    R.md(
        "The comparison's failing case is this tree at 4 dB against "
        f"{name} at 10 dB, the same starts: "
        + ", ".join(
            f"{float(r['diff_ms']):.0f} ms later ({float(r['fc_ghz']):.1f} "
            f"GHz, {float(r['rate_hz_s']):g} Hz/s)"
            for r in b["control"]
        )
        + "."
    )
    R.md()


def section_speed() -> None:
    """Section 2.9: the receiver's recorded speed, before and after.

    Characterisation, not a limit: a time belongs to a machine. The records
    are ``bench_levels.py``'s own output, committed as it wrote them, so
    each names its commit, CPU, build and starts.
    """
    R.md("### 2.9 Speed, recorded (`data/speed_*.json`)")
    R.md()
    R.md(
        "Input samples a second on one thread, in MSa/s, at the 415.1-B-1 "
        "point and 11 MSa/s in: the samples of one timed round over the "
        "median, across fresh starts, of the fastest round. Searching is on "
        "noise alone, a dwell a round, so each round carries its decision; "
        "tracking is 65,536 samples a round with both locks up. A receiver "
        "keeps up with its input when its rate is above 11. The pushes "
        "that do more work than the rest, a hand-over among them, are not "
        "in these rates. Nothing here is gated."
    )
    R.md()
    R.md(
        "The gain is that of every change since v0.92.0, not of one. The "
        "`after` commit is the one that adds `dp_lo_mix_down()`, the "
        "receiver's block carrier wipe-off, under the hash it had before a "
        "rebase that changed no file the benchmark builds."
    )
    R.md()
    for arch in ("x86_64", "aarch64"):
        old, new = (
            json.loads(
                (DATA / f"speed_{arch}_{w}.json").read_text(encoding="utf-8")
            )
            for w in ("before", "after")
        )
        m0, m1 = old["meta"], new["meta"]
        R.md(
            f"**{arch}**: {m1['cpu_model']}, the {m1['variant']} build, "
            f"{m1['starts']} starts; before is {m0['commit'][:9]} (v0.92.0), "
            f"after {m1['commit'][:9]}, each by `make bench-levels "
            f"VARIANT={m1['variant']} N={m1['starts']} "
            f"COMPONENTS=async_dsss_receiver`."
        )
        R.md()
        rows = []
        for (state, fc), (name, samples) in SPEED_ROWS.items():
            t0, t1 = (
                statistics.median(d["values"][f"async_dsss_receiver::{name}"])
                for d in (old, new)
            )
            rows.append(
                [
                    state,
                    f"{fc} GHz",
                    f"{samples / t0 / 1e6:.0f}",
                    f"{samples / t1 / 1e6:.0f}",
                    f"{t1 / samples * 1e9:.2f} ns",
                    f"{t0 / t1:.2f}",
                ]
            )
        R.table(
            [
                "state",
                "carrier",
                "before (MSa/s in)",
                "after (MSa/s in)",
                "after, a sample",
                "after / before",
            ],
            rows,
        )
        R.md()


def _write_csv(d: Blocks) -> None:
    DATA.mkdir(exist_ok=True)
    for name, rows in d.items():
        if not rows:
            continue
        with (DATA / f"{name}.csv").open("w", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0]))
            w.writeheader()
            w.writerows(rows)


def _plot_ber(rows: Rows) -> None:
    """The committed sweep's error rate on data symbols, with its 99%
    interval, against the BPSK bound -- the bound drawn by the library's own
    `ber_theory_ber`."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    from doppler.ber import ber_theory_ber

    es_all = [float(r["esn0_db"]) for r in rows]
    grid = np.linspace(min(es_all) - 0.5, max(es_all) + 0.5, 81)
    fig, ax = plt.subplots(figsize=(6.0, 4.0))
    ax.semilogy(
        grid,
        [ber_theory_ber(2, 10.0 ** (g / 10.0)) for g in grid],
        "k--",
        lw=1,
        label="BPSK bound, Q(sqrt(2 Es/N0))",
    )
    for fc in sorted({r["fc_ghz"] for r in rows}):
        at = [r for r in rows if r["fc_ghz"] == fc]
        es = np.array([float(r["esn0_db"]) for r in at])
        p = np.array([float(r["data_ser"]) for r in at])
        lo, hi = np.array([_data_ber(r) for r in at]).T
        ax.errorbar(
            es,
            p,
            yerr=[p - lo, hi - p],
            fmt="o-",
            capsize=3,
            label=f"{float(fc):.1f} GHz, 99% interval",
        )
    ax.set_xlabel("Es/N0 (dB)")
    ax.set_ylabel("bit error rate, data symbols")
    ax.set_title("AsyncDsssReceiver error rate against the bound, 415.1-B-1")
    ax.grid(alpha=0.3, which="both")
    ax.legend()
    fig.tight_layout()
    fig.savefig(HERE / "ber.png", dpi=110)
    plt.close(fig)


def _scored(bursts: Rows) -> list[tuple[float, float, int, int]]:
    """(carrier, Es/N0, errors, symbols) of each burst the loss is over."""
    return [
        (
            float(b["fc_ghz"]),
            float(b["esn0_db"]),
            int(b["errors"]),
            int(b["scored"]),
        )
        for b in bursts
        if int(b["settled"]) and not int(b["slipped"]) and int(b["scored"])
    ]


def _dispersion(
    bursts: Rows,
) -> list[tuple[float, float, int, float, float]]:
    """How the errors scatter from burst to burst, against counting alone.

    The interval on a point's loss takes its errors as independent. If they
    came in bad bursts, the counts would scatter more than binomial counts
    at the point's own rate do, and the interval would be too narrow. The
    index is Pearson's chi-square over its degrees of freedom: 1 for
    independent errors, with a standard deviation of sqrt(2 / dof).

    Returns
    -------
    list of tuple
        (carrier, Es/N0, bursts, index, its standard deviation) a point.

    Examples
    --------
    Counts that scatter as a binomial's do read near 1; one bad burst
    does not:

    >>> def b(e):
    ...     return dict(
    ...         fc_ghz=2.2,
    ...         esn0_db=4.0,
    ...         settled=1,
    ...         slipped=0,
    ...         errors=e,
    ...         scored=10_000,
    ...     )
    >>> even = [b(e) for e in (186, 214, 200, 186, 214)]
    >>> round(_dispersion(even)[0][3], 2)
    1.0
    >>> round(_dispersion([*even[:4], b(400)])[0][3], 1)
    36.3
    """
    rows = _scored(bursts)
    out = []
    for fc, es in sorted({r[:2] for r in rows}):
        at = [r[2:] for r in rows if r[:2] == (fc, es)]
        if len(at) < 2:
            continue
        p = sum(k for k, _ in at) / sum(n for _, n in at)
        x2 = sum((k - n * p) ** 2 / (n * p * (1.0 - p)) for k, n in at)
        dof = len(at) - 1
        out.append((fc, es, len(at), x2 / dof, math.sqrt(2.0 / dof)))
    return out


def _burst_loss(es: float, k: int, n: int) -> float:
    """One burst's loss from the BPSK bound, dB: `k` errors in `n`."""
    from doppler.ber import ber_esn0_db_for_ser

    return es - ber_esn0_db_for_ser(2, k / n) if k else -math.inf


def _plot_loss(bursts: Rows) -> None:
    """The loss of every burst, a panel an Es/N0, over what counting gives.

    Over every symbol of the burst, the code-only opening's included: the
    figure is about scatter, and the limit is not on this count.

    The line is no fit: it is the binomial spread of each burst's error
    count at its carrier's pooled rate, carried to dB.
    """
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    ink, ink2, grid, blue = "#191919", "#666666", "#e1e0d9", "#257de0"
    box = {"fc": "white", "ec": "none", "pad": 1.5}
    rows = _scored(bursts)
    width = 0.1
    seen = [_burst_loss(es, k, n) for _, es, k, n in rows]
    # Whole bins that hold every burst.
    first = math.floor(min(0.0, *seen) / width) - 1
    last = math.ceil(max(1.4, *seen) / width) + 1
    edges = np.arange(first, last + 1) * width
    mid = (edges[:-1] + edges[1:]) / 2
    levels = sorted({r[1] for r in rows})
    fig, axs = plt.subplots(
        len(levels), 1, figsize=(7, 1.9 * len(levels)), sharex=True
    )
    for ax, es in zip(axs, levels):
        at = [(fc, k, n) for fc, e, k, n in rows if e == es]
        got, _ = np.histogram([_burst_loss(es, k, n) for _, k, n in at], edges)
        want = np.zeros(len(mid))
        for fc in {a[0] for a in at}:
            mine = [(k, n) for f, k, n in at if f == fc]
            p = sum(k for k, _ in mine) / sum(n for _, n in mine)
            for _, n in mine:
                m, sd = n * p, math.sqrt(n * p)
                for k in range(max(1, int(m - 7 * sd)), int(m + 7 * sd) + 2):
                    pk = math.exp(
                        math.lgamma(n + 1)
                        - math.lgamma(k + 1)
                        - math.lgamma(n - k + 1)
                        + k * math.log(p)
                        + (n - k) * math.log1p(-p)
                    )
                    j = np.searchsorted(edges, _burst_loss(es, k, n), "right")
                    if 0 < j <= len(want):
                        want[j - 1] += pk
        pooled = _burst_loss(es, sum(a[1] for a in at), sum(a[2] for a in at))
        ax.bar(mid, got, width * 0.92, color=blue, label="bursts measured")
        ax.plot(
            mid,
            want,
            "-o",
            color=ink,
            lw=1.5,
            ms=4,
            mfc="white",
            label="expected from counting errors alone",
        )
        top = max(got.max(), want.max()) * 1.22
        ax.set_ylim(0, top)
        ax.text(
            edges[0] + 0.02,
            top * 0.93,
            f"Es/N0 {es:.0f} dB\n{len(at)} bursts\n"
            f"pooled loss {pooled:.2f} dB",
            va="top",
            color=ink2,
            fontsize=9,
            bbox=box,
        )
        ax.set_ylabel("bursts", color=ink2, fontsize=9)
        ax.grid(axis="y", color=grid, lw=0.8)
        ax.set_axisbelow(True)
        ax.yaxis.set_major_locator(plt.MaxNLocator(4, integer=True))
        for side in ("top", "right", "left"):
            ax.spines[side].set_visible(False)
        ax.tick_params(colors=ink2, labelsize=9, length=0)
    axs[-1].set_xlim(edges[0], edges[-1])
    axs[-1].set_xlabel(
        "one burst's loss from the BPSK bound, every symbol (dB)"
    )
    fig.suptitle(
        "AsyncDsssReceiver loss per burst, 2.2 and 2.8 GHz, 415.1-B-1",
        x=0.02,
        ha="left",
        fontsize=12,
    )
    fig.legend(
        *axs[0].get_legend_handles_labels(),
        loc="upper left",
        bbox_to_anchor=(0.01, 0.965),
        ncol=2,
        frameon=False,
        fontsize=9,
    )
    fig.tight_layout(rect=(0, 0, 1, 0.945))
    fig.savefig(HERE / "loss_hist.png", dpi=110)
    plt.close(fig)


# -- summaries of the committed sweep, the numbers the prose quotes ------


def _slip_issue(r: dict[str, float | str], bursts: Rows) -> str:
    """The issue a cell's slips cite, by the kind the harness classified
    each slipped burst as (`slip_kind`): 1, the lag moved, a timing slip,
    is #3132's mechanism; 2, the phase flipped, and 3, no alignment at the
    end, are the carrier's pi slip, #3178."""
    kinds = {
        int(b["slip_kind"])
        for b in bursts
        if float(b["fc_ghz"]) == float(r["fc_ghz"])
        and float(b["esn0_db"]) == float(r["esn0_db"])
        and int(b["slipped"])
    }
    issues = []
    if 1 in kinds:
        issues.append("#3132 (timing)")
    if kinds & {2, 3}:
        issues.append("#3178 (carrier pi)")
    return ", ".join(issues) or "unclassified"


def _es(rows: Rows) -> list[float]:
    return sorted({float(r["esn0_db"]) for r in rows}, reverse=True)


def _at(rows: Rows, es: float) -> Rows:
    return [r for r in rows if float(r["esn0_db"]) == es]


def _span(xs: list[float], unit: str = "dB") -> str:
    return f"{min(xs):+.2f} to {max(xs):+.2f} {unit}"


def section_object() -> None:
    R.md("## 1. The object — one continuous asynchronous DSSS receiver")
    R.md()
    R.md(
        "The design is [`docs/design/async-dsss-receiver.md`]"
        "(../../../../../../docs/design/async-dsss-receiver.md); the "
        "contract is the header, `native/inc/doppler/async_dsss_receiver/"
        "async_dsss_receiver_core.h`. The parallel design it serves is "
        "[`docs/design/async-dsss-receiver.md`]"
        "(../../../../../../docs/design/async-dsss-receiver.md)."
    )
    R.md()
    R.md(
        "**Operating point: the 415.1-B-1 point** "
        "(`native/tests/dp_s415_test.h`, the design page's "
        "specification): a 1,023-chip Gold code at F_fwd x 31/(221 x 96) "
        "chips a second over 2.2 to 2.8 GHz, 3,000 sym/s with a 275-symbol "
        "code-only window opening every 1,000-symbol frame, 11 MSa/s, "
        "+/-1,500 Hz, a 4 dB Es/N0 floor; the receiver as built, its design "
        "C/N0 the true one. The dropout (section 2.3) and the error rate "
        "(section 2.6) run there. The loss harness (section 2.7) still runs "
        "at the retired 3.069 Mcps point, two samples a chip and 2,700 "
        "sym/s, until it moves. **BPSK only**: the receiver refuses every "
        "other order (doppler#4159)."
    )
    R.md()
    R.md(
        "The header's lock and lifecycle claims, each pinned in "
        "`native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c` "
        "and each seen to "
        "fail under a sabotage of the code it guards, the order "
        "`docs/dev/contributing/validation.md` requires:"
    )
    R.md()
    R.table(
        ["claim (header)", "C test"],
        [
            [
                "symbol lock: an EMA of cos 2phi over 30 symbols; 30 above "
                "0.5 declare, 15 below 0.3 drop",
                "`_test_symbol_lock_detector_symbol_by_symbol`",
            ],
            [
                "both flags down for longer than `fade_hold_s` -> lost; "
                "not a sample early, not a call late",
                "`_test_lost_after_switch_off`",
            ],
            [
                "the plain clock restarts when a flag comes back",
                "`_test_plain_clock_restarts_on_a_flag`",
            ],
            [
                "one flag down is a degrade, not a release",
                "`_test_one_flag_down_is_a_degrade`",
            ],
            [
                "with the fine hand-over on, a seed neither estimator "
                "confirms is refused, not tracked, and counted in "
                "`refused_hits` (section 4)",
                "`_test_fine_hands_over`, "
                "`_test_a_false_seed_leaves_the_receiver_free`",
            ],
            [
                "a real signal at the design C/N0 is refused no more often "
                "than 1 - `DP_ASYNC_DSSS_RX_FINE_P_HO`",
                "the design: `_test_fine_design`; the receiver: "
                "`validate_async_dsss_receiver_refine --signal-rates` "
                "(section 4)",
            ],
            [
                "at the 415.1-B-1 point, from when every lock flag is up and "
                "the polarity is declared, on a tenure with no slip, the bit "
                "error rate of the data symbols is within 1 dB of the BPSK "
                "bound: at 99% "
                "confidence at each of 2.2 and 2.8 GHz and Es/N0 4, 5, 6 and "
                "7 dB, the carrier moving at R_env, in an 11 or 12 MSa/s "
                "capture "
                "(`dp_async_dsss_receiver_create_ccsds415`)",
                "`validate_async_dsss_receiver_ber --check` at 4 dB on both "
                "carriers, with its failing case: 1 dB "
                "taken from the signal reads 1 dB more (section 4); the sweep "
                "at all eight "
                "points at each rate (section 2.6)",
            ],
            [
                "it leaves the receiver searching, where the next detection "
                "or seed is taken",
                "`_test_a_false_seed_leaves_the_receiver_free`",
            ],
            [
                "the search restarts at the sample tracking would have "
                "started at, its first dwell at the next block boundary, and "
                "from there it is the search any receiver on that stream runs",
                "`_test_a_declined_seed_searches_as_new` (against a receiver "
                "created at that boundary, bit for bit), "
                "`_test_a_declined_seed_is_chunk_invariant`",
            ],
            [
                "a user on the air beside the false seed, or later, is found "
                "by that search",
                "`_test_a_false_seed_leaves_the_receiver_free`: at 2.2 GHz "
                "and 4 dB Es/N0, on the air from the start or from 0.3 s, "
                "one draw each, both locks up within 1.2 s of 0.3 s",
            ],
            [
                "with no fine hand-over (a seed error past what the "
                "refine covers) the seed is "
                "tracked without being confirmed",
                "`_test_fine_hands_over` (its row with no fine estimate)",
            ],
            [
                "a hand-off that never locks is released, on time",
                "`_test_a_handoff_that_never_locks_is_released`",
            ],
            [
                "`reacquire` releases on symbol lock alone, back to searching",
                "`_test_reacquire_is_symbol_lock_alone`, "
                "`_test_reacquire_after_switch_off`",
            ],
            [
                "`Ccsds415Receiver` holds on for 0.3 s and searches again; "
                "at 0 it never lets go, and the pool keeps its own rule",
                "`_test_the_ccsds415_view_is_the_point`, "
                "`test_the_default_lets_go_and_zero_does_not`",
            ],
            [
                "a lost symbol lock takes `polarity_known` down, and only a "
                "window wholly after the lock's return brings it back",
                "`_test_reference_a_loss_takes_the_sign_down`",
            ],
            [
                "a refined Doppler at or past fs/2 is refused at the "
                "hand-over, and not left readable",
                "`_test_handover_holds_the_refined_doppler_to_the_domain`",
            ],
            [
                "steps() never writes past `max_out`; what does not fit is "
                "held and delivered by the next call, in order: a starved "
                "caller's stream is a sized caller's, symbol for symbol",
                "`_test_output_capacity`",
            ],
            [
                "a call takes its input only when nothing stays held and its "
                "symbols fit; held, a call of no room takes nothing "
                "(`consumed` 0) and keeps the hold",
                "`_test_output_capacity`",
            ],
            [
                "held symbols ride the blob at one size per object, and a "
                "held count past the store is refused",
                "`_test_held_symbols_round_trip`",
            ],
            [
                "decodes at the Es/N0 floor (the 3.069 Mcps point's claim: "
                "BER under 5% at 4, 5, 6, 8 and 10 dB, no Doppler)",
                "`_test_awgn_esn0_floor`",
            ],
            [
                "at 5 dB on a 500 Hz/s ramp, the same point, it reaches "
                "tracking with a finite Doppler (whether it decodes there is "
                "not asserted)",
                "`_test_spec_combined_scenario_at_spec_floor`",
            ],
            [
                "a state saved by an earlier version is refused, and nothing "
                "in the receiver changes",
                "`_test_an_older_state_is_refused_whole`",
            ],
            [
                "`differential` acts in a demap this object does not offer: "
                "steps()' symbols are the same either way (`@param "
                "differential`, #2471)",
                "`_test_differential_does_not_change_the_symbols`",
            ],
            [
                "`cn0_dbhz_now` is the C/N0 the code lock measures, with or "
                "without telemetry, and 0 when it does not track",
                "`test_dp_live_async_dsss.c`; through the binding, section 4",
            ],
            [
                "telemetry's `.epoch.n` numbers each code period on the "
                "sample that closed it: on the nominal period while it "
                "searches, on the despreader's own code after",
                "`_test_tlm_epoch_axis`; against the emitter's truth, "
                "section 2.12",
            ],
            [
                "a telemetry record is on the input sample of its event, the "
                "same however the input is cut into blocks",
                "`_test_tlm_part_places`, `_test_tlm_life_places`, "
                "`_test_tlm_refine_places`; against the emitter's truth, "
                "section 2.12",
            ],
            [
                "and that place does not drift: ten minutes of tracking on, "
                "each record is on the same sample",
                "`_test_tlm_places_do_not_drift`",
            ],
            [
                "a probe attached changes no symbol, no flag and no state, "
                "through a search, a refine, tracking, a coast and a "
                "release, nor does attaching or detaching in mid-track",
                "`_test_telemetry_moves_no_output`",
            ],
            [
                "a new receiver's search asks for four threads "
                "(`DP_ASYNC_DSSS_RX_SEARCH_THREADS`), or the online cores "
                "when "
                "there are fewer, and starts none before its first steps() "
                "call; the symbols are the same at any count (section 4)",
                "`_test_search_threads_default`, "
                "`_test_threads_change_nothing_but_cost`",
            ],
            [
                "the hand-over's fine estimate, where it searches chirp "
                "rates, runs on the count `set_threads()` asked for, and the "
                "symbols are the same",
                "`_test_fine_estimate_takes_the_threads`; the estimator's "
                "own report, section 2.12, for the search",
            ],
        ],
    )
    R.md()


def characterise(
    d: Blocks,
    sw: Blocks,
    bsw: Blocks,
    ns: Rows,
    nr: Rows,
    sr: Rows,
    tr: Rows,
) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Section 2.3 is the `--check` run; 2.4 to 2.7 are the committed "
        "full sweeps. 2.1 and 2.2 say where the 3.069 Mcps rows went."
    )
    R.md()

    R.md("### 2.1 Arrival: measured at the use case's cells")
    R.md()
    R.md(
        "How soon a new signal is acquired is measured where the use case "
        "is: the pull-in validator's cells "
        "(`native/validation/async_dsss_receiver_pullin.c`), at the "
        "415.1-B-1 point with the ruled dynamics. 415.1-B-1 section 7.4.1's "
        "acquisition requirement -- PN lock, the receiver's code lock, at "
        "probability 0.9 within 20 s -- is asserted there in every cell of "
        "the receiver as built. This harness's 3.069 Mcps arrival rows "
        "retired with that point. How soon the receiver must be DECODING "
        "after arrival is a requirement nobody has set (doppler#3157)."
    )
    R.md()

    R.md("### 2.2 Quality: retired with the 3.069 Mcps point")
    R.md()
    R.md(
        "The EVM rows, and the band they were held to, retired with the "
        "3.069 Mcps point: the band was two lines fitted to the full "
        "sweep's own draws, a threshold derived from the run it gated. Its "
        "successor, an error rate on data symbols within 1 dB of the BPSK "
        "bound, is section 2.6's, asserted in section 4."
    )
    R.md()

    R.md("### 2.3 Dropout: symbol lock when the signal goes (415.1-B-1)")
    R.md()
    R.md(
        "A draw settled in tracking with symbol lock held at the 415.1-B-1 "
        "point, then cut at a random sample, mid-data (the symbols either "
        "side are data, none in a frame's code-only window); the noise runs "
        "on. `held` is the longest dropout lock rode out; the re-lock times "
        "are from the signal's return. **Printed, not asserted**: how soon a "
        "receiver must drop symbol lock once its signal is gone has no "
        "specification row, and waits on the owner (doppler#3157)."
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "lock falls, gone for good",
            "longest dropout held",
            "back after 50 ms out",
            "back after 200 ms out",
        ],
        [
            [
                f"{r['fc_ghz']:.1f} GHz",
                f"{r['esn0_db']:.0f} dB",
                f"{r['drop_ms']:.1f} ms",
                f"{r['hold_ms']:.1f} ms",
                f"{r['back_50_ms']:.1f} ms",
                f"{r['back_200_ms']:.1f} ms",
            ]
            for r in d["dropout"]
            if r["settled"]
        ],
    )
    R.md()

    section_noise(ns, nr, sr, tr)

    R.md("### 2.5 The full sweep (`data/sweep.txt`)")
    R.md()
    R.md(
        "The dropout over more draws, committed and rendered, never re-run "
        "on a push: up to twenty settled draws a carrier and Es/N0, at 10 "
        "and 4 dB, from at most forty tried. One draw's return varies by "
        "tens of milliseconds, so read section 2.3's against the last two "
        "columns, whose times are from the signal's return. Printed, not "
        "asserted (doppler#3157). These values, the loss of S3 and S4 in "
        "section 2.7 and the errors in section 2.8 are taken again for "
        "v0.96.0, for the first time since before v0.95.0. They differ from "
        "the record before, and v0.95.0 gives the same as v0.96.0."
    )
    R.md()
    rows = []
    for fc in sorted({float(r["fc_ghz"]) for r in sw["dropout"]}):
        for es in _es(sw["dropout"]):
            dr = [
                r for r in _at(sw["dropout"], es) if float(r["fc_ghz"]) == fc
            ]
            ok = [r for r in dr if r["settled"]]
            drops = [float(r["drop_ms"]) for r in ok if r["drop_ms"] >= 0]
            backs = [
                [float(r[f"back_{ms}_ms"]) for r in ok if r[f"fell_{ms}"]]
                for ms in (50, 200)
            ]
            rows.append(
                [
                    f"{fc:.1f} GHz",
                    f"{es:.0f} dB",
                    f"{len(ok)} of {len(dr)}",
                    (
                        f"{statistics.median(drops):.1f} / {max(drops):.1f} ms"
                        if drops
                        else "--"
                    ),
                    f"{sum(1 for r in ok if r['drop_ms'] < 0)}",
                    *(
                        f"{statistics.fmean(b):.1f} / {max(b):.1f} ms"
                        if b and min(b) >= 0
                        else "--"
                        for b in backs
                    ),
                ]
            )
    R.table(
        [
            "carrier",
            "Es/N0",
            "draws settled",
            "lock falls after a loss, median / worst",
            "held through the watch",
            "back after 50 ms out, mean / worst",
            "back after 200 ms out, mean / worst",
        ],
        rows,
    )
    R.md()

    ber = bsw["ber"]
    bursts = bsw["burst"]
    conf = 100.0 * float(ber[0]["conf"])
    R.md("### 2.6 Error rate against the BPSK bound (`data/ber_sweep.txt`)")
    R.md()
    R.md(
        "`native/validation/async_dsss_receiver_ber.c`, at 415.1-B-1: the "
        "point's receiver on the 415.1 scene, one emitter at 2.2 or 2.8 GHz, "
        "bursts of 6 s from the signal's first sample, the carrier offset "
        "uniform over +/-1,500 Hz and moving at the point's Doppler rate, "
        "11 Hz/s, up and down in turn, the harness's own i.i.d. bits in the "
        "1,000-symbol frame with its code-only window. Every symbol "
        "the receiver emits is kept. The measurement is "
        "`native/tests/dp_ber_test.h`'s. The window starts at the latest of "
        "the receiver's five lock flags' sustained symbols (symbol, code, "
        "carrier, demodulator carrier and sync, from its status record; "
        "`dp_ber_lock_all()`), inside the lock allocation: the design page's "
        "section 4.12, 'The error-rate window'. One `--check` burst, the "
        "pin for #3629, opens it without the timing flag: it stands for a "
        "caller who keeps symbols from the symbol lock on. The "
        "demodulator's analytic "
        "settle budget is a check only, on hand-overs inside the carrier "
        "loop's no-slip edge (`early_lock`). The lag and the BPSK phase "
        "are detected against a marker of truth past that, and a second "
        "detection at the burst's end must agree (a burst that slipped is "
        "counted, never folded in). **The error rate and the loss are the "
        "data symbols'.** A frame opens with 275 symbols of 1,000 that carry "
        "the code alone. They have no transition, so neither the timing nor "
        "the symbol's shape costs them anything, and they read close to the "
        "bound: their loss stands beside, and is in no figure for the data. "
        f"Bursts run until {BER_ERRORS:,} errors on data symbols (inverse "
        f"binomial sampling), so the {conf:.0f}% interval is exact. The "
        "**loss** is the Es/N0 the bound needs for the measured rate, "
        "subtracted from the Es/N0 applied, **over the bursts that settled**: "
        "a burst with no settled window is not scored, and is counted on its "
        "own (below). A burst whose end alignment differs from its start's "
        "SLIPPED: it is counted, and kept out of the rate, so **every BER "
        "below is over the bursts that did not slip**, and the slip rate it "
        "excludes sits beside it with its interval. A link works only with "
        "no slip and its end in sync (the owner's rule), so a cell that "
        "slipped is a gap, not a verdict, whatever its rate reads. The bound "
        "is asserted: no rate's interval lies wholly below it. The data's "
        "loss is "
        f"held to {LOSS_LIMIT_DB:.0f} dB, on the upper end of its interval "
        "(section 4). Of it, the Dll replica's correlation loss rho^2/kappa "
        "is derived from the code's transitions (the design page, section "
        "3.6; #3134); the "
        "remainder is unattributed until the stage split runs at this point "
        "(doppler#3156)."
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "slipped (interval)",
            "BER, data symbols",
            f"{conf:.0f}% interval",
            "bound",
            f"loss, data ({conf:.0f}% interval)",
            "of which derived",
            "loss, opening",
            "bursts settled",
            "data symbols",
            "EVM loss, every symbol",
            "M2M4, every symbol",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{float(r['esn0_db']):.0f} dB",
                f"{int(r['slipped'])} of "
                f"{int(r['bursts']) - int(r['unsettled'])} "
                f"({float(r['slip_lo']):.2f} to {float(r['slip_hi']):.2f})"
                + (
                    f" — GAP, {_slip_issue(r, bursts)}"
                    if int(r["slipped"])
                    else ""
                ),
                f"{float(r['data_ser']):.2e}",
                "{:.2e} to {:.2e}".format(*_data_ber(r)),
                f"{float(r['theory']):.2e}",
                _loss(r, "data"),
                f"{float(r['replica_loss_db']):.2f} dB (replica), "
                "remainder unattributed",
                _loss(r, "opening"),
                f"{int(r['bursts']) - int(r['unsettled'])} of "
                f"{int(r['bursts'])}",
                f"{int(r['data_symbols']):,}",
                f"{float(r['evm_db']) - float(r['evm_ideal_db']):+.2f} dB",
                f"{float(r['m2m4_db']):.2f} dB",
            ]
            for r in ber
        ],
    )
    R.md()
    R.md("![BER against the bound](ber.png)")
    R.md()
    disp = _dispersion(bursts)
    worst = max(disp, key=lambda t: abs(t[3] - 1.0) / t[4])
    R.md(
        "**From burst to burst**, over every symbol of a burst, the "
        "opening's included. The interval takes a point's errors as "
        "independent. If a few bad bursts carried them, the counts would "
        "scatter more than counting alone makes them, and the interval would "
        "be too narrow. The index is that scatter against a binomial's at "
        "the point's own rate: 1 for independent errors, give or take the "
        "standard deviation beside it. The farthest from 1 is "
        f"{worst[3]:.2f}, at {worst[0]:.1f} GHz and {worst[1]:.0f} dB, "
        f"{abs(worst[3] - 1.0) / worst[4]:.1f} standard deviations; it is "
        f"the largest of {len(disp)}, and one of that many passes 2 now and "
        "then by chance. Printed, not asserted. No two points share a draw: "
        "each has its own seeds."
    )
    R.md()
    R.table(
        ["carrier", "Es/N0", "bursts", "scatter index", "one std. dev."],
        [
            [f"{fc:.1f} GHz", f"{es:.0f} dB", f"{n}", f"{x:.2f}", f"{sd:.2f}"]
            for fc, es, n, x, sd in disp
        ],
    )
    R.md()
    R.md("![Loss per burst](loss_hist.png)")
    R.md()
    left_out = len(bursts) - len(_scored(bursts))
    R.md(
        "One bar a 0.1 dB step, both carriers together. The line is what "
        "counting errors alone would give at each carrier's pooled rate, not "
        "a fit. The bars are over every symbol, so they sit below the data's "
        "loss in the table, and the limit is not drawn: it is on the data "
        "symbols' pooled loss. "
        f"{left_out} of the {len(bursts)} bursts had no scored window or "
        "slipped, and are not in the bars."
    )
    R.md()
    n_unset = sum(1 for r in bursts if not r["settled"])
    # A burst that never tracked has no hand-over (NaN): the harness's floor
    # fails it, so none reaches this list.
    unset = [
        abs(float(r["handover_err_hz"]))
        for r in bursts
        if not r["settled"] and r["handover_err_hz"] == r["handover_err_hz"]
    ]
    kept = [abs(float(r["handover_err_hz"])) for r in bursts if r["settled"]]
    slips = sum(int(r["slipped"]) for r in ber)
    pullin = float(ber[0]["pullin_hz"])
    past = [e for e in kept if e > pullin]
    far = [e for e in kept if unset and e >= min(unset)]
    counts = ", ".join(
        f"{int(r['unsettled'])} at {float(r['fc_ghz']):.1f} GHz "
        f"{float(r['esn0_db']):.0f} dB"
        for r in ber
        if int(r["unsettled"])
    )
    R.md(
        f"The loss is over {len(kept)} of the {len(bursts)} bursts: the ones "
        f"that settled. "
        + (
            "None slipped."
            if slips == 0
            else f"{slips} slipped: printed, not yet classified."
        )
        + f" {n_unset} had no settled window and are not scored: symbol lock "
        f"was not sustained, or came too late in the burst to leave one "
        f"({R.ref('handoff_can_miss_the_carrier')})"
        + (f": {counts}." if counts else ".")
        + " The 3.069 Mcps point's ratchet on that count retired with it; a "
        "415.1 one is set from a committed sweep, never from the run it "
        "would gate, so the count is printed."
        + (
            f" Each was handed over {min(unset):.0f} to {max(unset):.0f} Hz "
            f"off its carrier (the refine's carrier against the truth), but "
            f"no line in Hz separates them from the bursts that settled: "
            f"{len(past)} of the {len(kept)} that settled were handed over "
            f"past {pullin:.0f} Hz and {len(far)} past {min(unset):.0f} Hz, "
            f"up to {max(kept):.0f} Hz. Where the searching path's pull-in "
            f"ends is #2409's question. The harness keeps one floor: inside "
            f"{pullin:.0f} Hz, the pre-despread loop's reliable pull-in "
            f"(twice `DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`), the hand-over "
            f"cannot "
            f"be why "
            f"a burst did not settle, and none did "
            f"({sum(int(r['unsettled_inside']) for r in ber)})."
            if unset
            else ""
        )
        + " The EVM is `dp_ber_report()`'s cross-check over the same windows, "
        "and its loss is over that meter's ideal (`dp_ber_evm_ideal_db()`). "
        "The blind M2M4 reads "
        + _span([float(r["m2m4_db"]) - float(r["esn0_db"]) for r in ber])
        + f" from the applied Es/N0 ({R.ref('evm_agrees_with_error_rate')})."
    )
    R.md()


def review(sw: Blocks, bsw: Blocks) -> None:
    R.md("## 3. Review — findings, with verdicts")
    R.md()
    R.find(
        "steps_max_out_not_a_bound",
        "FIXED",
        "`steps_max_out(x_len)` is the call's bound: the symbols held plus "
        "the most a call of `x_len` samples can produce, by the chain's "
        "structure (the code loop's own bound, the converter's fixed rate, "
        "one symbol per demodulator input, one hand-over a call). What does "
        "not fit `out` is held and delivered first by the next call, and a "
        "call takes its input only when its symbols fit (#2469). Until "
        "then `steps_max_out()` returned 0, and a call that completed a "
        "carried code period at more than one symbol a period dropped what "
        "did not fit `out` silently.",
    )
    R.find(
        "differential_is_inert",
        "GAP",
        "`differential` is inert here: it reaches MpskReceiver's `bits()` "
        "demap, and this object returns soft symbols only "
        "(`_test_differential_does_not_change_the_symbols`). Remove it or "
        "add `bits()`: #2471.",
    )
    unset = sum(1 for r in bsw["burst"] if not r["settled"])
    R.find(
        "handoff_can_miss_the_carrier",
        "CONFIRMED",
        f"A first hand-off can land off the carrier and never pull in. With "
        f"`reacquire` off (the binding's default, and the error-rate "
        f"harness's), {unset} of the {len(bsw['burst'])} bursts of the "
        f"415.1 error-rate sweep never settled (section 2.6): the "
        f"refine handed over outside the carrier loops' pull-in, code lock "
        f"came up and symbol lock never did. `reacquire` recovers a missed "
        f"hand-off by searching again. The hand-off accuracy is #2409; "
        f"`reacquire` as the default is #3092.",
    )
    R.find(
        "carrier_lock_flag_toggles",
        "FIXED",
        "The pre-despread carrier loop's lock flag toggled in the data at "
        "415.1-B-1, 2.8 GHz and 4 dB, with the loop on frequency: its rule "
        "was sized against noise only (#3176). It now decides on blocks sized "
        "at `cn0_dbhz`, and its verify counts come from the miss rate counted "
        "there and the budget `locked` has for false drops (#4040).",
    )
    R.find(
        "lock_and_release_c_only",
        "C-ONLY",
        "The lock detector's hysteresis, the release clock's edges and the "
        "hand-over domain are certified symbol by symbol and sample by "
        "sample in the C tests of section 1; the binding exposes only the "
        "flags, which section 2 reads.",
    )
    ber = bsw["ber"]
    loss = [float(r["data_loss_db"]) for r in ber]
    gap = [float(r["m2m4_db"]) - float(r["esn0_db"]) for r in ber]
    evm = [float(r["evm_db"]) - float(r["evm_ideal_db"]) for r in ber]
    agree = float(ber[0]["m2m4_agree_db"])
    bursts = bsw["burst"]
    n_set = sum(1 for r in bursts if r["settled"])
    R.find(
        "evm_agrees_with_error_rate",
        "FIXED",
        f"Over the {n_set} of {len(bursts)} bursts that settled, the data "
        f"symbols' error rate sits {min(loss):.2f} to {max(loss):.2f} dB "
        f"from the BPSK bound (section 2.6), and the EVM over every symbol "
        f"of the same windows reads "
        f"{min(evm):+.2f} to {max(evm):+.2f} dB over its ideal. Until "
        f"#2495 the two disagreed: the Dll divided each code period's "
        f"partials by that period's own signal-plus-noise magnitude, which "
        f"compressed the in-phase error, so the EVM read near its ideal and "
        f"the blind M2M4 2.4 to 2.8 dB above the applied Es/N0 while the "
        f"error rate sat 0.9 dB from the bound. The Dll divides by a slowly "
        f"tracked level now, its error circular, and the blind M2M4 reads "
        f"{min(gap):+.2f} to {max(gap):+.2f} dB from the applied Es/N0, "
        f"inside `dp_ber_report()`'s {agree:.1f} dB "
        f"(`DP_BER_M2M4_AGREE_DB`) at every point. Where the loss goes, "
        f"stage by stage, is section 2.7: the cut into four partials a code "
        f"period, the demodulator's loops and the front end's tracking.",
    )


def limits(
    d: Blocks,
    ber: Rows,
    noise: Rows,
    signal: Rows,
    rates: Rows,
    hits: Rows,
    search: Rows,
    track: Rows,
    hold: Rows,
    leaves: Rows,
    cuts: Rows,
    other: Rows,
    epochs: Rows,
    rate: Blocks,
    raw: Rows,
    against: Blocks,
    total: dict[str, float | str],
) -> None:
    R.md("## 4. Limits — claims a caller may rely on")
    R.md()
    R.md(
        "The 3.069 Mcps point's arrival, EVM, dropout and false-lock limits "
        "retired with it (the owner's ruling). Their successors: "
        "acquisition is asserted on the pull-in validator's cells "
        "(415.1-B-1 section 7.4.1); the dropout time and "
        "the decoding time wait on the owner, and their rows are printed "
        "(doppler#3157); what a false detection does is asserted below, and "
        "so is that `locked` never comes up on noise (doppler#3143). "
        "The error rate below is at 415.1-B-1, held to the BPSK bound and "
        "to within 1 dB of it, on the data symbols. The run on every push "
        "holds the 4 dB floor at both carriers to it; at 7 dB and 2.8 GHz it "
        "has too few errors to show it, and holds that the interval is not "
        "wholly past it. The committed sweep holds all "
        "eight points. The harness shows on every run that the limit can be "
        "missed: with 1 dB taken from the signal, the loss's whole interval "
        "lies above it, and it reads 1 dB more than with the signal whole. "
        "The confidence is each point's own, not all of them together."
    )
    R.md()
    R.limit(
        all(_takes_only_bpsk(c) for c in _BPSK_ONLY),
        "[BPSK only] `AsyncDsssReceiver` and `DsssReceiver` build at m = 2, "
        "and refuse m = 4 and m = 8 with a ValueError that names the value",
    )
    R.limit(
        _names_what_is_wrong(AsyncDsssReceiver)
        and _names_what_is_wrong(AsyncDsssPool),
        f"[refusals] `AsyncDsssReceiver` and `AsyncDsssPool` open with the "
        f"argument and the value given, for {len(_WRONG)} wrong ones, and the "
        f"C/N0 a refusal names builds",
    )
    # Nine frames of 40 octets at 13 dB, one behind the other, read through
    # the binding: every one but those the receiver locks in and the last.
    for key, held in frames_face(pool=False).items():
        claim = CLAIMS_FRAMES[key].format("AsyncDsssReceiver")
        R.limit(held, f"[frames] {claim}")
    before, apart, off = cn0_now()
    R.limit(
        before == 0.0 and apart < 1e-4 and abs(off) < 1.0,
        "[C/N0 now, 13 dB] `cn0_dbhz_now` is 0 until the receiver tracks, "
        "then the number the `cn0` probe reports, and its mean is within "
        "1 dB of the signal's C/N0",
    )
    # Noise alone: false seeds given one after another, so the gate has
    # hundreds of them in seconds where the search makes one a minute.
    refused = [r for r in noise if int(r["ho_src"]) == 0]
    n = len(noise)
    R.limit(
        n >= 300
        and len(refused) > 0
        and all(int(r["ho_src"]) != 1 for r in noise),
        f"[2.8 GHz, noise alone] of {n} false seeds none is tracked on the "
        f"seed alone: the fine estimate hands it over or it is refused",
    )
    # The committed run's deciding cells. Its row range at 0 dB fails this:
    # the check can be missed.
    top = [r for r in hits if r["range"] == "search" and r["esn0_db"] == 4]
    miss = max((1 - float(r["right_lo"]) for r in top), default=1.0)
    R.limit(
        len(top) == 4
        and all(int(r["dwells"]) >= HITS_DWELLS for r in top)
        and miss <= FINE_MISS,
        f"[4 dB, both carriers, static and on the ramp] of "
        f"{_hits_sum(top, 'dwells')[0]:,} hits the receiver's own search "
        f"made, the fine estimate is right on "
        f"{_hits_sum(top, 'right')[0]:,}: in no cell more than "
        f"{miss:.2%} missed (95%; section 2.10)",
    )
    # The harness holds the same test to the receiver's own pfa, and shows
    # that it rejects 1.8 times it on as many tests.
    for link, fc in sorted({(r["raw"], r["fc_ghz"]) for r in search}):
        cell = [r for r in search if (r["raw"], r["fc_ghz"]) == (link, fc)]
        m, k = _false_alarms(cell)
        R.limit(
            m >= SEARCH_TESTS and wilson(k, m)[0] <= FINE_PFA,
            f"[{_link(cell[0])}, noise alone] the search declares on {k} of "
            f"{m:,} tests: not shown to exceed the {FINE_PFA:.1%} it is "
            f"configured for ({_rate_span(k, m)}, 95%; section 2.4)",
        )
        rose = sum(int(r["locked_rises"]) for r in cell)
        secs = sum(float(r["secs"]) for r in cell)
        R.limit(
            rose == 0,
            f"[{_link(cell[0])}, noise alone] `locked` came up {rose} times "
            f"in {secs:,.0f} s of the receiver's own search on noise "
            "(section 2.4)",
        )
    # `locked` on noise: zero, and no other number (#3143). The same count
    # has to see it on a signal, and a single flag on noise, or it watched
    # nothing.
    for r in _tracked(track, 0):
        seeds, secs = int(r["seeds"]), float(r["tracked_s"])
        rose, held = int(r["locked_rises"]), int(r["held"])
        R.limit(
            seeds == TRACK_SEEDS
            and int(r["tracks"]) + int(r["refused"]) == seeds
            and rose == held == 0
            and int(r["code_rises"]) > 0,
            f"[{_link(r)}, tracking noise] `locked` came up {rose} times in "
            f"{secs:,.0f} s over {int(r['tracks']):,} false seeds it "
            f"tracked, and the receiver let all but {held} go (section 2.4)",
        )
    for r in _tracked(track, 1):
        seeds, seen = int(r["seeds"]), int(r["with_lock"])
        R.limit(
            seeds == TRACK_SIGNALS and seen > 0,
            f"[{_link(r)}, the control] the same count sees `locked` come up "
            f"on {seen} of {seeds} real signals (section 2.4)",
        )
    # A regression check, named for what it is: the committed run is not
    # shown to exceed the design. One cell a sum, the count before #3293,
    # gave 185 and 164 where 115 is the most this lets through.
    for r in rates:
        k, m = int(r["fine"]), int(r["dwells"])
        R.limit(
            m >= NOISE_DWELLS and wilson(k, m)[0] <= FINE_PFA,
            f"[{float(r['fc_ghz']):.1f} GHz, noise alone] the fine check "
            f"passes {k} of {m:,} false seeds: not shown to exceed the "
            f"{FINE_PFA:.1%} it is designed to (at most "
            f"{wilson(k, m)[1]:.3%}, 95%; section 2.4)",
        )
    for r in signal:
        k, m = int(r["refused"]), int(r["dwells"])
        R.limit(
            m >= 300 and wilson(k, m)[0] <= FINE_MISS,
            f"[{float(r['fc_ghz']):.1f} GHz {float(r['esn0_db']):.0f} dB] of "
            f"{m} seeds on a real signal {k} are refused: not shown to "
            f"exceed the {FINE_MISS:.0%} the fine hand-over is designed to "
            f"miss (at most {wilson(k, m)[1]:.2%}, 95%; section 2.4 has the "
            f"larger run)",
        )
    # The search's default count at the same point, against the core count
    # the receiver itself reads: 0 asks for them all, and the point's search
    # is deep enough that its tiles do not cap the count.
    rx = Ccsds415Receiver(
        np.asarray(Gold().generate(1023), np.uint8),
        carrier_freq_hz=2.8e9,
    )
    default = rx.threads
    rx.set_threads(0)
    R.limit(
        rx.coherent_bins > 1 and default == min(4, rx.threads),
        "a receiver nobody set a count on searches on four threads, or on "
        "every core of a machine with fewer (#4037)",
    )
    # The third order: built by default, its start inside the loop's budget
    # wherever the refine leaves the rate out.
    left = [r for r in d["refine"] if r["rates"] == 1]
    R.limit(
        len(left) == 3
        and all(r["order"] == 3 and r["sum"] <= 1.0 for r in d["refine"])
        and all(r["rates"] > 1 for r in d["refine"] if r not in left),
        f"the carrier loop is third order in all {len(d['refine'])} designs "
        "of `data/refine.csv`, and where the refine leaves the rate out, "
        f"{len(left)} of them, what it leaves is at most "
        f"{max(r['sum'] for r in left):.2f} of what the loop can start from "
        "(#4130)",
    )
    whole = Ccsds415Receiver(
        np.asarray(Gold().generate(1023), np.uint8),
        carrier_freq_hz=2.8e9,
        precompensated=False,
    )
    R.limit(
        whole.coherent_bins < rx.coherent_bins,
        "precompensated=False builds for the whole Doppler of a pass: its "
        f"search sums {whole.coherent_bins} code periods coherently, against "
        f"{rx.coherent_bins}",
    )

    # The symbol rates the help gives: both ends build, 100 past is refused.
    def builds(fc: float, rate: float) -> bool:
        try:
            Ccsds415Receiver(
                np.asarray(Gold().generate(1023), np.uint8),
                carrier_freq_hz=fc,
                symbol_rate=rate,
            )
        except ValueError:
            return False
        return True

    R.limit(
        all(
            builds(fc, least)
            and builds(fc, most)
            and not builds(fc, least - 100.0)
            and not builds(fc, most + 100.0)
            for fc, least, most in (
                (2.2e9, 300.0, 3100.0),
                (2.8e9, 350.0, 3950.0),
            )
        ),
        "`Ccsds415Receiver` builds at 300 and 3,100 symbols a second at "
        "2.2 GHz, and at 350 and 3,950 at 2.8 GHz, and refuses 100 past each",
    )
    # The steepest rate a second-order loop is given: it starts and holds
    # there, the slope the limit counts on is there, and past it create()
    # says what to do.
    for start, most, how in (
        ("pool", RATE_DRAWS, "with a refine"),
        ("search", RATE_SEARCH_DRAWS, "with none, from the search alone"),
    ):
        got = [r for r in rate["hold"] if r["start"] == start]
        n, *bad = _rate_sum(
            got, "draws", "starts_lost", "slipped", "flag_down"
        )
        kept = min(float(r["shortest_hold_s"]) for r in got)
        R.limit(
            n >= 2 * most and bad == [0, 0, 0],
            f"at the steepest `doppler_rate` a second-order carrier loop is "
            f"given {how}, at the 4 dB floor, {n} starts all lock, slip "
            f"nowhere and "
            f"keep every flag for {kept:.0f} s (at most "
            f"{1 - 0.05 ** (1 / n):.2%} of such runs would not, 95%; "
            "section 2.13)",
        )
    least = min(float(r["slope"]) for r in rate["slope"])
    R.limit(
        least >= RATE_SLOPE,
        f"the carrier detector's slope is {least:.2f} of the loop's design "
        f"or more, and that limit counts on {RATE_SLOPE:g}",
    )
    n, lost = _rate_sum(rate["third"], "draws", "starts_lost")
    R.limit(
        n >= 900 and lost == 0,
        f"a third-order start on the steepest rate the refine leaves out "
        f"locks: none of {n} lost, with up to "
        f"{max(float(r['start_share']) for r in rate['third']):.2f} of the "
        "loop's start budget used",
    )
    cells = _pass_cells(rate["pass"])
    good = {c: at for c, at in cells.items() if c[0] == "refine"}
    n, *bad = _rate_sum(
        [r for at in good.values() for r in at],
        "draws",
        "late",
        "slipped",
        "flag_down",
    )
    # A row of the control is one draw, and each has to have failed.
    ctl = [r for c, at in cells.items() if c[0] != "refine" for r in at]
    R.limit(
        len(good) == 4
        and all(
            _rate_sum(at, "draws")[0] >= PASS_DRAWS for at in good.values()
        )
        and bad == [0, 0, 0]
        and len(ctl) == 4 * PASS_NO_RATE_DRAWS
        and all(
            int(r["draws"]) == 1
            and int(r["late"]) + int(r["slipped"]) + int(r["flag_down"]) > 0
            for r in ctl
        ),
        f"without pre-compensation, over the peak of the steepest pass, "
        f"{n} runs of a minute at 4 and 10 dB are all `locked` within "
        f"{_lock_s():g} s and stay so to the end with no slip, "
        f"{PASS_DRAWS} a cell; with the loop's rate taken away none of "
        f"{len(ctl)} is",
    )
    try:
        AsyncDsssReceiver(
            np.asarray(Gold().generate(1023), np.uint8),
            refine=False,
            doppler_uncertainty=whole.doppler_uncertainty,
            doppler_rate=whole.doppler_rate,
        )
        said = ""
    except ValueError as e:
        said = str(e)
    R.limit(
        "turn refine on" in said,
        "an `AsyncDsssReceiver` for the Doppler of a whole pass with refine "
        "off is refused, and the error says to turn refine on",
    )
    # The error rate at 415.1: what the harness asserts, read from the row
    # it asserted -- valid, not below the bound, and no burst handed over
    # inside the reliable pull-in left unsettled.
    for r in d["ber"]:
        tag = f"[{float(r['fc_ghz']):.1f} GHz {float(r['esn0_db']):.0f} dB]"
        R.limit(
            bool(r["ok"]),
            f"{tag} the error rate is a result: settled, aligned, "
            f"{int(r['errors'])} errors, and its EVM, M2M4 and theory "
            f"cross-checks agree",
        )
        R.limit(
            float(r["data_loss_hi_db"]) >= 0.0
            and float(r["ber_hi"]) >= float(r["theory"]),
            f"{tag} the error rate is not below the BPSK bound (the upper "
            f"limit of its interval, {_data_ber(r)[1]:.2e} on data symbols, "
            f"reaches {float(r['theory']):.2e})",
        )
        if int(r["data_errors"]) >= LOSS_ERRORS:
            R.limit(
                float(r["data_loss_hi_db"]) <= LOSS_LIMIT_DB,
                f"{tag} on data symbols the receiver is within "
                f"{LOSS_LIMIT_DB:.0f} dB of the BPSK bound: "
                f"{float(r['data_loss_db']):.2f} dB, at most "
                f"{float(r['data_loss_hi_db']):.2f} dB at "
                f"{float(r['conf']):.0%} confidence",
            )
        else:
            R.limit(
                float(r["data_loss_lo_db"]) <= LOSS_LIMIT_DB,
                f"{tag} on data symbols the loss is not shown to pass "
                f"{LOSS_LIMIT_DB:.0f} dB: {_loss(r, 'data')} on "
                f"{int(r['data_errors'])} errors",
            )
        R.limit(
            int(r["slipped"]) == 0,
            f"{tag} no burst slipped: each ends aligned as it started (a "
            f"link works only with no slip and its end in sync, the owner's "
            f"rule)",
        )
        R.limit(
            int(r["handed_inside"]) == int(r["bursts"])
            and int(r["unsettled_inside"]) == 0,
            f"{tag} every one of {int(r['bursts'])} bursts is handed over "
            f"inside the carrier loop's reliable pull-in, "
            f"{float(r['pullin_hz']):.0f} Hz, and none fails to settle",
        )

    # The header's claim on a one-second dropout, from the committed run; and
    # the case it rejects, the same draws with the loop's rate held.
    for fc in ("2.2", "2.8"):
        got = _hold_pick(hold, HOLD_AID, HOLD_AFTER_S, fc)
        k = _hold_back(got)
        R.limit(
            len(got) >= HOLD_DRAWS * len(HOLD_SCENES) * 0.95
            and wilson(k, len(got))[0] >= HOLD_BACK,
            f"[{fc} GHz 4 dB] {k} of {len(got)} one-second dropouts come "
            f"back, at least {HOLD_BACK:.0%} at 95% confidence",
        )
    ctl = _hold_pick(hold, HOLD_LOOP, HOLD_AFTER_S, "2.8")
    k = _hold_back(ctl)
    R.limit(
        wilson(k, len(ctl))[1] < HOLD_BACK,
        f"[2.8 GHz 4 dB] and the limit rejects a held loop rate: {k} of "
        f"{len(ctl)} (#4086)",
    )

    # The signal goes: from the committed run.
    for case, what in (
        ("other", "another signal arrives, and every draw ends `locked` on"),
        ("same", "the same signal returns, and every draw ends `locked` on"),
    ):
        got = [r for r in leaves if r["case"] == case]
        n = sum(int(r["draws"]) for r in got)
        R.limit(
            all(int(r["draws"]) >= LEAVES_LEAST[case] // 2 for r in got)
            and n > 0
            and n == sum(int(r["ends_on"]) for r in got),
            f"[415.1-B-1, 4 and 10 dB, both links] {what} it: {n} draws",
        )
    for case, what in (
        ("code", "a stretch with no data, up to 60 s, is never let go"),
        ("steady", "a steady signal is never let go in 600 s, at 4 dB"),
    ):
        got = [r for r in leaves if str(r["case"]).startswith(case)]
        n = sum(int(r["draws"]) for r in got)
        R.limit(
            n >= LEAVES_LEAST[case]
            and n == sum(int(r["ends_on"]) for r in got)
            and not any(int(r["let_go"]) for r in got),
            f"[415.1-B-1, both links] {what}: {n} draws",
        )
    # On noise alone: after the receiver let go, before a signal came.
    n = sum(int(r["released"]) for r in leaves)
    R.limit(
        n > 0 and not any(int(r["noise_locks"]) for r in leaves),
        "[415.1-B-1] once the receiver has let go and nothing is there, "
        f"`locked` does not come up: {n} times, "
        f"{sum(float(r['noise_s']) for r in leaves):.0f} s",
    )
    # The count sees an inverted run when there is one: under `locked` alone
    # there are some.
    known, seen = (
        sum(int(r[k]) for r in leaves if r["case"] != "held-phase")
        for k in ("inverted_known", "inverted_locked")
    )
    R.limit(
        known == 0 and seen > 0,
        "[415.1-B-1] no run of symbols is inverted while `locked` and "
        f"`polarity_known` are both up ({seen} draws have one under `locked` "
        "alone)",
    )

    n, same = int(cuts[0]["draws"]), int(cuts[0]["same"])
    R.limit(
        n >= 100 and same == n,
        "[415.1-B-1] a signal that leaves, returns or carries no data gives "
        f"the same symbols and the same release in calls of a second: {same} "
        f"of {n} draws, byte for byte",
    )

    # The telemetry's code epochs, against the emitter's truth.
    good, bad = epochs[:-1], epochs[-1]
    R.limit(
        len(good) == len(EPOCH_STORIES)
        and all(
            r["placed"] == r["tracked"] > 0 and r["worst"] <= EPOCH_CHIP
            for r in good
        ),
        f"[415.1-B-1, 4 and 10 dB, both carriers] the code phase on "
        f"every telemetry record while tracking is within {EPOCH_CHIP:g} chip "
        f"of the receiver's code against the emitter's",
    )
    R.limit(
        bad["worst"] > EPOCH_CHIP,
        f"[2.8 GHz 10 dB] and the limit rejects phases {bad['moved']:g} "
        f"chip off",
    )
    R.limit(
        all(abs(r["last"] - r["elapsed"]) <= EPOCH_COUNT for r in good),
        "[415.1-B-1, 4 and 10 dB, both carriers] over a story the epoch "
        "count stays within one of the time gone by",
    )

    # all() of `<=`, never a max(): a NaN compares false and fails, where
    # max() could step over it. The errors: a short sweep is no record.
    top = max(ber, key=lambda r: float(r["data_loss_hi_db"]))
    R.limit(
        len(ber) == len(BER_POINTS)
        and all(
            r["ok"]
            and int(r["data_errors"]) >= BER_ERRORS
            and float(r["data_loss_hi_db"]) <= LOSS_LIMIT_DB
            for r in ber
        ),
        f"[the committed sweep, {len(ber)} points] on data symbols the "
        f"receiver is within {LOSS_LIMIT_DB:.0f} dB of the BPSK bound at "
        f"every point: at most {float(top['data_loss_hi_db']):.2f} dB, at "
        f"{float(top['fc_ghz']):.1f} GHz and {float(top['esn0_db']):.0f} dB",
    )
    # The other capture rates and the raw link, held to every condition the
    # 11 MSa/s points are, and to being all there.
    for where, fs, rows in [
        (f"in a {fs} MSa/s capture", fs, other) for fs in OTHER_FS
    ] + [
        (f"without pre-compensation in a {fs} MSa/s capture", fs, raw)
        for fs in ("11", *OTHER_FS)
    ]:
        at = [r for r in rows if float(r["fs_msps"]) == float(fs)]
        want = {(float(fc), float(es)) for fc, es in BER_POINTS}
        high = max((float(r["data_loss_hi_db"]) for r in at), default=math.nan)
        R.limit(
            len(at) == len(want)
            and {(r["fc_ghz"], r["esn0_db"]) for r in at} == want
            and all(
                r["ok"]
                and int(r["data_errors"]) >= BER_ERRORS
                and int(r["slipped"]) == 0
                and int(r["unsettled"]) == 0
                and float(r["data_loss_hi_db"]) <= LOSS_LIMIT_DB
                for r in at
            ),
            f"[the committed sweep {where}, {len(at)} points] "
            f"on data symbols the receiver is within {LOSS_LIMIT_DB:.0f} dB "
            f"of the BPSK bound at every point, at most {high:.2f} dB "
            f"at 99% confidence, and "
            "every burst settles and ends aligned",
        )
    name = RELEASE_PROVENANCE.read_text(encoding="utf-8").split()[-1]
    at = [r for r in against["bursts"] if r["link"] != "raw"]
    most = max((_more(r)[0] for r in at), default=math.nan)
    R.limit(
        len(at) == len(BER_POINTS) * (1 + len(OTHER_FS))
        and all(
            _more(r)[1] <= 1.0
            and float(r["old_errors"]) >= LOSS_ERRORS
            and int(r["new_settled"]) == int(r["bursts"])
            and int(r["new_slipped"]) == 0
            for r in at
        ),
        f"[{len(at)} points, the same draws as {name}] no more errors a "
        f"symbol than {name} at any point, at 99% confidence: {most:.3f} "
        "times as many at the most, where "
        f"{math.exp(Z99 * math.sqrt(2 / BER_ERRORS)):.3f} would be seen at "
        f"{BER_ERRORS:,} errors on each, with every burst settled and none "
        "slipped",
    )
    late = max(
        (float(r["diff_ms"]) for r in against["starts"]), default=math.nan
    )
    most_ms = _later_ms(against)
    over = min(
        (float(r["diff_lo"]) for r in against["control"]), default=math.nan
    )
    R.limit(
        len(against["starts"]) == 8
        and all(
            int(r["starts"]) >= RELEASE_STARTS
            and float(r["diff_hi"]) <= most_ms[float(r["fc_ghz"])]
            for r in against["starts"]
        )
        and len(against["control"]) == 4
        and all(
            float(r["diff_lo"]) > most_ms[float(r["fc_ghz"])]
            for r in against["control"]
        ),
        f"[{len(against['starts'])} cells of {RELEASE_STARTS} starts, the "
        f"same draws as {name}] the median start has `locked` at most "
        + " and ".join(f"{v:.1f} ms ({fc:g} GHz)" for fc, v in most_ms.items())
        + f" later than on {name}, at 99% confidence, what this receiver's "
        "loops take to settle beyond that one's: "
        f"{late:.0f} ms at the most. With 6 dB less signal than {name} is "
        "given it is over that in every cell, at least "
        f"{over:.0f} ms",
    )
    R.limit(
        int(total["draws"]) >= EVENTS_DRAWS
        and int(total["stretches"]) >= EVENTS_LEAST
        and int(total["failed"]) == int(total["noise_locks"]) == 0
        and float(total["noise_s"]) > 0.0
        and int(total["control_failed"]) > 0,
        f"[415.1-B-1, 4 to 18 dB] signals that come and go at random: all "
        f"{int(total['stretches'])} steady stretches of "
        f"{int(total['draws'])} draws end `locked` on the signal that is "
        "there, or not `locked` where it is outside the range, and once let "
        "go `locked` does not come up on noise. With nothing let go "
        f"{int(total['control_failed'])} of {int(total['control'])} do not",
    )


def _rate_cells(rows: Rows) -> dict[tuple[str, int], Rows]:
    """The shards' rows of `data/rate.txt`, by carrier and Es/N0."""
    cells: dict[tuple[str, int], Rows] = {}
    for r in rows:
        key = f"{float(r['fc_ghz']):.1f}", int(r["esn0_db"])
        cells.setdefault(key, []).append(r)
    return cells


def _rate_sum(rows: Rows, *keys: str) -> list[int]:
    return [sum(int(r[k]) for r in rows) for k in keys]


def section_rate(hold: Rows, past: Rows, slope: Rows, third: Rows) -> None:
    """Section 2.13: the steepest rate, for either order of the loop."""
    R.md("### 2.13 The steepest Doppler rate (`data/rate.txt`)")
    R.md()
    R.md(
        "`validate_async_dsss_receiver_rate` runs the 415.1-B-1 receiver on "
        "an emitter that keeps moving: seeded at the truth and through its "
        "own refine, or with no refine, from its own search on a carrier "
        "anywhere in the span. The search's Doppler is older and coarser, so "
        "that limit is half the other. "
        "A receiver of a pool, or one with no refine, has a second-order "
        "carrier loop, and create() refuses it a rate over "
        "`dp_async_dsss_receiver_max_doppler_rate()`. These runs are at that "
        "limit, at the 4 dB floor, and past it, where a flag gives first with "
        "a refine and the start without one. A start has all five flags up "
        "within "
        f"{RATE_START_S:g} s; a slip is a half turn of the carrier after "
        "that. `locked` includes that the timing's rate has settled closely "
        "enough to carry over the frame's gap, as for a 415 user. Data from "
        "before 5a95484cc were taken without a gap and lock earlier. Run on "
        + RATE_PROVENANCE.read_text(encoding="utf-8").strip()
        + "."
    )
    R.md()
    names = {"pool": "the refine", "search": "the search alone"}
    runs: dict[tuple[str, float], Rows] = {}
    for r in hold + past:
        key = str(r["start"]), float(r["of_limit"])
        runs.setdefault(key, []).append(r)
    table = []
    for (start, of), (fc, es), rows in (
        (key, *cell)
        for key in sorted(runs)
        for cell in _rate_cells(runs[key]).items()
    ):
        n, lost, slip, flag = _rate_sum(
            rows, "draws", "starts_lost", "slipped", "flag_down"
        )
        table.append(
            [
                names[start],
                f"{fc} GHz",
                f"{es} dB",
                f"{float(rows[0]['rate_hz_s']):.1f} Hz/s",
                f"{of:.1f}",
                f"{lost} of {n}",
                f"{slip}",
                f"{flag}",
                f"{max(float(r['latest_lock_s']) for r in rows):.2f} s",
                f"{min(float(r['shortest_hold_s']) for r in rows):.1f} s",
            ]
        )
    R.table(
        [
            "started by",
            "carrier",
            "Es/N0",
            "rate",
            "of its limit",
            "starts lost",
            "slipped",
            "a flag down",
            "latest lock",
            "held at least",
        ],
        table,
    )
    R.md(
        "The limit counts on a detector slope of 0.8 of the one the loop is "
        "designed for. The slope read from the angle the loop rests at:"
    )
    R.md()
    R.table(
        ["carrier", "Es/N0", "runs", "slope, least and most of the means"],
        [
            [
                f"{fc} GHz",
                f"{es} dB",
                f"{_rate_sum(rows, 'draws')[0]}",
                f"{min(float(r['slope']) for r in rows):.3f} to "
                f"{max(float(r['slope']) for r in rows):.3f}",
            ]
            for (fc, es), rows in _rate_cells(slope).items()
        ],
    )
    R.md(
        "With a refine the loop is third order and has no such limit. What "
        "it can fail on is its start, where the refine leaves the rate out. "
        "These starts are at the steepest rate for which it does:"
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "rate",
            "of the start budget",
            "starts lost",
            "latest lock",
        ],
        [
            [
                f"{fc} GHz",
                f"{es} dB",
                f"{float(rows[0]['rate_hz_s']):.1f} Hz/s",
                f"{float(rows[0]['start_share']):.2f}",
                "{1} of {0}".format(*_rate_sum(rows, "draws", "starts_lost")),
                f"{max(float(r['latest_lock_s']) for r in rows):.2f} s",
            ]
            for (fc, es), rows in _rate_cells(third).items()
        ],
    )


def _pass_cells(rows: Rows) -> dict[tuple[str, int, float], Rows]:
    """A pass's rows by where the loop's rate is from, Es/N0 and carrier."""
    cells: dict[tuple[str, int, float], Rows] = {}
    for r in rows:
        key = str(r["rate_from"]), int(r["esn0_db"]), float(r["fc_ghz"])
        cells.setdefault(key, []).append(r)
    return dict(sorted(cells.items(), key=lambda c: (c[0][0] == "none", c[0])))


def section_pass(rows: Rows) -> None:
    """The rest of section 2.13: the raw link on its steepest pass."""
    R.md("#### Over the peak of a pass, without pre-compensation")
    R.md()
    R.md(
        "The receiver the raw link gets, `Ccsds415Receiver` with "
        "`precompensated=False`, from its own search, on the pass model's "
        "steepest pass: the lowest altitude, overhead, with the Earth's "
        "rotation against it. It hears a minute, the largest rate in the "
        "middle. The code phase and the frame's start are drawn. In the last "
        "rows the rate the refine measured is taken from the carrier loop at "
        "every hand-over. 11 MSa/s."
    )
    R.md()
    table = []
    for (given, es, fc), at in _pass_cells(rows).items():
        n, late, slip, down = _rate_sum(
            at, "draws", "late", "slipped", "flag_down"
        )
        some = n > late
        table.append(
            [
                "the refine's" if given == "refine" else "taken away",
                f"{fc:.1f} GHz",
                f"{es} dB",
                f"{float(at[0]['peak_hz_s']):,.0f} Hz/s",
                f"{n}",
                f"{late}",
                f"{slip}",
                f"{down}",
                f"{max(float(r['latest_lock_s']) for r in at):.2f} s"
                if some
                else "none",
            ]
        )
    R.table(
        [
            "the loop's rate",
            "carrier",
            "Es/N0",
            "largest rate",
            "draws",
            f"not `locked` in {_lock_s():g} s",
            "slipped",
            "a flag down after",
            "latest lock",
        ],
        table,
    )


def _takeaways(sw: Blocks, bsw: Blocks) -> list[str]:
    loss = [float(r["data_loss_db"]) for r in bsw["ber"]]
    es = [float(r["esn0_db"]) for r in bsw["ber"]]
    replica = float(bsw["ber"][0]["replica_loss_db"])
    bursts = bsw["burst"]
    n_set = sum(1 for r in bursts if r["settled"])
    dr = [r for r in sw["dropout"] if r["settled"]]
    drops = [float(r["drop_ms"]) for r in dr if r["drop_ms"] >= 0]
    return [
        f"**On data symbols the error rate sits {min(loss):.2f} to "
        f"{max(loss):.2f} dB from the BPSK bound at 415.1-B-1, once "
        f"settled** ({min(es):.0f} to "
        f"{max(es):.0f} dB, both carriers, {n_set} of {len(bursts)} bursts "
        f"settled; 2.6). {replica:.2f} dB of it is the Dll replica's "
        f"correlation loss, derived (#3134). The limit is "
        f"{LOSS_LIMIT_DB:.0f} dB at 99% confidence, and every point holds "
        f"it (4). "
        + (
            f"The other {len(bursts) - n_set} never settled "
            f"({R.ref('handoff_can_miss_the_carrier')})."
            if n_set < len(bursts)
            else "Every burst settled."
        ),
        f"**Turn `reacquire` on.** A first hand-off can miss the carrier "
        f"and, without it, never recover "
        f"({R.ref('handoff_can_miss_the_carrier')}, #2409, #3092).",
        f"**A signal that leaves drops symbol lock in "
        f"{statistics.median(drops):.0f} ms** at the 415.1-B-1 point "
        f"(median of {len(drops)} settled draws, worst {max(drops):.0f} ms; "
        f"2.5). Printed, not asserted: the requirement is not set "
        f"(doppler#3157).",
    ]


_BPSK_ONLY = (DsssReceiver, AsyncDsssReceiver)


def _takes_only_bpsk(cls: Any) -> bool:
    """Whether `cls` builds at m = 2 and names 4 and 8 as it refuses them.

    The m = 2 build is the control: without it a point the class refuses for
    another reason would pass.
    """
    code = np.asarray(Gold().generate(1023)).astype(np.uint8)
    point = {
        "chip_rate": 3.069e6,
        "symbol_rate": 2700.0,
        "sample_rate": 6.138e6,
    }
    if cls is AsyncDsssReceiver:
        point["frame"] = None
    cls(code, m=2, **point)
    for m in (4, 8):
        try:
            cls(code, m=m, **point)
        except ValueError as e:
            if not str(e).startswith(f"m = {m} is not supported yet"):
                return False
        else:
            return False
    return True


_WRONG = (
    ("chip_rate", -1.0),
    ("symbol_rate", 6000.0),
    ("sample_rate", 1.0),
    ("cn0_dbhz", 12.0),
    ("pfa", 1.0),
    ("pd", 0.0),
    ("fade_hold_s", -1.0),
    ("carrier_freq_hz", 1.0),
)


def _names_what_is_wrong(cls: Any) -> bool:
    """Whether `cls` opens each refusal with the argument and its value.

    The whole table, an argument at a time, is `test_async_dsss_refusals.py`;
    the build with nothing wrong is the control.
    """
    code = np.asarray(Gold().generate(1023)).astype(np.uint8)
    point: dict[str, Any] = {
        "chip_rate": 3.069e6,
        "symbol_rate": 2700.0,
        "sample_rate": 6.138e6,
        "frame": None,
    }
    if cls is AsyncDsssPool:
        point["n_receivers"] = 2
    cls(code, **point)
    for name, value in _WRONG:
        try:
            cls(code, **{**point, name: value})
        except ValueError as e:
            if not str(e).startswith(f"{name} is {value:g} "):
                return False
            works = re.search(r"([\d.]+) works", str(e))
            if name == "cn0_dbhz":
                if not works:
                    return False
                cls(code, **{**point, name: float(works[1])})
        else:
            return False
    return True


def build(write: bool = True) -> Report:
    global R
    R = Report(write=write)
    R.md("# AsyncDsssReceiver — validation report")
    R.md()
    section_object()
    d = _blocks(_run(["--check", "--emit"]), "the --check run")
    d.update(
        _blocks(
            _run(["--check", "--emit"], BER_HARNESS),
            "the error-rate --check run",
            BER_BLOCKS,
        )
    )
    noise = _blocks(
        _run(NOISE_ARGS, REFINE_HARNESS), "the noise run", ("noise",)
    )["noise"]
    ns = _noise_data(NOISE_SEARCH, "search_noise")
    nr = _noise_data(NOISE_RATES, "noise_rates")
    tr = _noise_data(NOISE_TRACK, "track_noise")
    sr = _noise_data(SIGNAL_RATES, "signal_rates")
    signal = _blocks(
        _run(SIGNAL_ARGS, REFINE_HARNESS), "the signal run", ("signal_rates",)
    )["signal_rates"]
    # The designs alone: no draw, so no time.
    d.update(
        _blocks(
            _run(["--refine", "--draws", "0", "--emit"], PULLIN_HARNESS),
            "the refine's designs",
            ("refine",),
        )
    )
    sw = _sweep()
    bsw = _ber_sweep()
    lsw = _loss_sweep()
    rates, raw = _ber_rates(), _ber_rates(BER_RAW)
    if write:
        _write_csv(d)
    d["ber"] = _with_kinds(d)
    if write:
        _plot_ber(bsw["ber"])
        _plot_loss(bsw["burst"])
    characterise(d, sw, bsw, ns, nr, sr, tr)
    section_rates(rates, raw)
    section_loss(lsw)
    section_pullin(_pullin_windows())
    section_speed()
    hits = _noise_data(HITS, "hits", "hits")
    section_hits(hits)
    hold = _noise_data(HOLD, "longdrop", "hold")
    section_hold(hold)
    leaves = _noise_data(LEAVES, "leaves", "leaves")
    cuts = _noise_data(LEAVES, "cuts", "leaves")
    epochs = epoch_rows()
    section_epoch(epochs)
    rate = {
        name: _noise_data(RATE, name, "rate")
        for name in ("hold", "past", "slope", "third", "pass")
    }
    section_rate(rate["hold"], rate["past"], rate["slope"], rate["third"])
    section_pass(rate["pass"])
    section_leaves(leaves, cuts)
    against = _blocks(
        _release_text(),
        "data/release.txt",
        ("bursts", "starts", "control", "later"),
    )
    section_release(against)
    events = _noise_data(EVENTS, "events", "events")
    total = _noise_data(EVENTS, "total", "events")[0]
    section_events(events, total)
    review(sw, bsw)
    limits(
        d,
        bsw["ber"],
        noise,
        signal,
        nr,
        hits,
        ns,
        tr,
        hold,
        leaves,
        cuts,
        rates,
        epochs,
        rate,
        raw,
        against,
        total,
    )
    R.executive("AsyncDsssReceiver", _takeaways(sw, bsw))
    R.summary(
        "\n- Raw run: `data/dropout.csv`, `data/ramp.csv`, "
        "`data/code_lock.csv` and `data/code_lock_terms.csv` (the lock "
        "harness; the last two are the code lock's statistic against the "
        "detection model and its signal and noise terms, #3134), "
        "`data/ber.csv`, `data/split.csv`, `data/burst.csv` and "
        "`data/spec.csv` (the pool's rows, whose losses are over every "
        "symbol, as the `# spec` rows of `data/ber_sweep.txt` are) "
        "(the error-rate harness) -- the two harnesses' `--check --emit` "
        "blocks; "
        "`data/sweep.txt`, `data/ber_sweep.txt` and `data/loss_sweep.txt` "
        "-- the three harnesses' full sweeps; `data/window_comparison.txt` "
        "-- the error-rate harness's `--window-comparison`, both carrier "
        "windows paired at the 4 dB floor, the measurement the owner's "
        "decision on the code-period window rests on (measured with the "
        "Gardner timing detector, before DTTL); "
        "`data/pullin_windows.txt` -- the pull-in harness's `--windows 25` "
        "on the bank as built; "
        "`data/hold.txt` -- the lock harness's `--longdrop`; "
        "`data/leaves.txt` and `data/events.txt` -- the release harness's "
        "`--leaves` and `--events`, a line a cell; "
        "`data/rate.txt` -- the rate harness's `hold`, `search`, `past`, "
        "`slope` and `third`; "
        "`data/speed_*.json` -- `make bench-levels`' records of the C "
        "benchmark; "
        "`data/noise_search.txt`, `data/noise_track.txt`, "
        "`data/noise_rates.txt` and `data/signal_rates.txt` -- the refine "
        "harness's `--search-noise`, `--track-noise`, `--noise-only "
        "--rates` and `--signal-rates`, run on "
        + NOISE_PROVENANCE.read_text(encoding="utf-8").strip()
        + ". The searches and the rates ran before the tracking did, and "
        "only the tracking part of the harness was changed in between. "
        + (
            "The full sweeps ran on "
            + SWEEP_PROVENANCE.read_text(encoding="utf-8").strip()
            + " (`data/sweep_provenance.txt`), and the error-rate sweep on "
            + BER_PROVENANCE.read_text(encoding="utf-8").strip()
            + " (`data/ber_sweep_provenance.txt`). `data/ber_rates.txt` -- "
            "its points in a "
            + " and ".join(OTHER_FS)
            + " MSa/s capture, on "
            + BER_RATES_PROVENANCE.read_text(encoding="utf-8").strip()
            + ", with `data/ber_raw.txt`."
            if SWEEP_PROVENANCE.exists()
            else ""
        )
    )
    R.emit(HERE / "results.md")
    return R


def _one_block(outs: list[str]) -> str:
    """Runs of one block, each with its two head lines, as one block."""
    return outs[0] + "".join(
        "".join(o.splitlines(keepends=True)[2:]) for o in outs[1:]
    )


def _track_cell(outs: list[str]) -> dict[str, float]:
    """The shards of one carrier and link, as one row."""
    rows = [
        r
        for o in outs
        for r in _blocks(o, "a shard of --track-noise", ("track_noise",))[
            "track_noise"
        ]
    ]
    how = {
        **dict.fromkeys(("fc_ghz", "raw", "signal", "longest_s"), max),
        "most_up": max,
        "shortest_s": min,
    }
    return {
        k: round(how.get(k, sum)(float(r[k]) for r in rows), 4)
        for k in rows[0]
    }


def _sweep_track(run: Any) -> str:
    """Noise tracked, and the control, a process a shard on every core."""
    n = 2 * (os.cpu_count() or 1)
    cells = []
    for extra, seeds in ((), TRACK_SEEDS), (("--signal",), TRACK_SIGNALS):
        for raw in (), ("--raw",):
            for fc in "2.2", "2.8":
                one = ["--track-noise", "--emit", *extra, *raw, "--fc", fc]
                one += ["--seeds", str(seeds), "--shard"]
                cells.append(
                    _track_cell(run([[*one, f"{i}/{n}"] for i in range(n)]))
                )
    rows = [",".join(f"{v:.12g}" for v in c.values()) for c in cells]
    return "\n".join(["# track_noise", ",".join(cells[0]), *rows]) + "\n"


def _sweep_noise() -> None:
    # Eight runs side by side, then the shards; the carriers' and the links'
    # rows are one block.
    both = ("2.2", "2.8")
    find = ["--search-noise", "--emit"]
    wide = [*find, "--raw", "--streams", str(RAW_STREAMS)]
    rates = ["--noise-only", "--rates", "--emit", "--dwells"]
    sig = ["--signal-rates", "--emit", "--dwells", str(SIGNAL_DWELLS)]
    kinds = (find, wide, [*rates, str(NOISE_DWELLS)], sig)
    with ThreadPoolExecutor(os.cpu_count() or 1) as pool:

        def run(jobs: list[list[str]]) -> list[str]:
            return list(pool.map(lambda a: _run(a, REFINE_HARNESS), jobs))

        outs = run([[*kind, "--fc", fc] for kind in kinds for fc in both])
        track = _sweep_track(run)
    NOISE_SEARCH.write_text(_one_block(outs[:4]), encoding="utf-8")
    NOISE_RATES.write_text(_one_block(outs[4:6]), encoding="utf-8")
    SIGNAL_RATES.write_text(_one_block(outs[6:]), encoding="utf-8")
    NOISE_TRACK.write_text(track, encoding="utf-8")
    NOISE_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _sweep_hits(dwells: int) -> None:
    # The deciding cells, the search's own hits at the floor and 1 dB under
    # it, take `dwells`; every other cell is characterization. A process an
    # Es/N0, carrier and range, the longest first, as many side by side as
    # there are cores; the rows are one block.
    jobs = [
        [
            "--hits",
            "--emit",
            "--dwells",
            str(n),
            "--fc",
            fc,
            "--esn0",
            es,
            "--range",
            rng,
        ]
        for n, ess, rngs in (
            (dwells, "43", ("search",)),
            (HITS_CHAR_DWELLS, "210", ("search",)),
            (HITS_CHAR_DWELLS, "43210", ("row", "bound", "past")),
        )
        for rng in rngs
        for es in ess
        for fc in ("2.2", "2.8")
    ]
    with ThreadPoolExecutor(min(len(jobs), os.cpu_count() or 1)) as pool:
        out = list(pool.map(lambda a: _run(a, REFINE_HARNESS), jobs))
    HITS.write_text(
        out[0]
        + "".join(
            line
            for text in out[1:]
            for line in text.splitlines(keepends=True)[2:]
        ),
        encoding="utf-8",
    )
    HITS_PROVENANCE.write_text(
        f"{run_stamp(ROOT)}, {dwells} dwells a deciding cell\n",
        encoding="utf-8",
    )


def _sweep_hold() -> None:
    """Section 2.11's dropouts into data/, a process a shard."""
    late = f"{HOLD_AFTER_S:g}"
    runs = [
        (late, scene, ctl)
        for ctl in ([], ["--hold-loop"])
        for scene in HOLD_SCENES
    ] + [("0.3", [], ctl) for ctl in ([], ["--hold-loop"])]
    n = 10
    common = ["--longdrop", "--emit", "--esn0", "4", "--drop", "1"]
    common += ["--trials", str(HOLD_DRAWS)]
    jobs = [
        [*common, "--after", after, *scene, *ctl, "--shard", f"{i}/{n}"]
        for after, scene, ctl in runs
        for i in range(n)
    ]
    with ThreadPoolExecutor(os.cpu_count() or 1) as pool:
        outs = [t.splitlines() for t in pool.map(_run, jobs)]
    # One block, each run's draws in order whatever the shards.
    head = outs[0][:2]
    seed = head[1].split(",").index("seed")
    body = [
        line
        for at in range(0, len(outs), n)
        for line in sorted(
            (x for o in outs[at : at + n] for x in o[2:] if x),
            key=lambda x: (x.split(",")[0], int(x.split(",")[seed])),
        )
    ]
    HOLD.write_text("\n".join(head + body) + "\n", encoding="utf-8")
    HOLD_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _sweep_rate() -> None:
    """Section 2.13's starts and holds into data/, a process a shard."""
    n = 60
    each = RATE_DRAWS // n
    jobs = [["hold", str(each), str(1 + i * each), "--emit"] for i in range(n)]
    jobs += [
        ["search", "10", str(1 + i), "--emit"]
        for i in range(0, RATE_SEARCH_DRAWS, 10)
    ]
    jobs += [
        ["past", "10", str(1 + i), "--emit"]
        for i in range(0, RATE_PAST_DRAWS, 10)
    ]
    jobs += [["third", "30", str(1 + i * 30), "--emit"] for i in range(5)]
    jobs += [["slope", "4", str(1 + 4 * i), "--emit"] for i in range(2)]
    jobs += [
        [what, "1", str(1 + i), "--emit"]
        for what, draws in (
            ("pass", PASS_DRAWS),
            ("pass-norate", PASS_NO_RATE_DRAWS),
        )
        for i in range(draws)
    ]
    with ThreadPoolExecutor(os.cpu_count() or 1) as pool:
        outs = list(pool.map(lambda a: _run(a, RATE_HARNESS), jobs))
    RATE.write_text(
        "".join(
            "\n".join([f"# {name}", *lines]) + "\n"
            for name, lines in _join(outs).items()
        ),
        encoding="utf-8",
    )
    RATE_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _sweep_ber() -> None:
    """The error-rate sweep into data/: one process a point, and the pool's.

    The points share nothing, so splitting them changes no number. The
    longest is minutes at BER_ERRORS. The blocks are joined under one
    header each, in the order one process prints them.
    """
    jobs = [
        ["--errors", str(BER_ERRORS), "--point", fc, es, "--emit"]
        for fc, es in BER_POINTS
    ] + [["--spec-only", "--emit"]]
    with ThreadPoolExecutor(len(jobs)) as pool:
        outs = list(pool.map(lambda a: _run(a, BER_HARNESS), jobs))
    BER_SWEEP.write_text(
        "".join(
            "\n".join([f"# {name}", *lines]) + "\n"
            for name, lines in _join(outs).items()
        ),
        encoding="utf-8",
    )
    BER_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _sweep_ber_rates() -> None:
    """The error-rate points at OTHER_FS into data/: one process a point."""
    jobs = [
        ["--errors", str(BER_ERRORS), "--point", fc, es, "--fs", fs, "--emit"]
        for fs in OTHER_FS
        for fc, es in BER_POINTS
    ]
    with ThreadPoolExecutor(min(len(jobs), os.cpu_count() or 1)) as pool:
        outs = list(pool.map(lambda a: _run(a, BER_HARNESS), jobs))
    BER_RATES.write_text(join_rates(outs), encoding="utf-8")
    BER_RATES_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _sweep_leaves() -> None:
    """Section 2.14's run into data/, a line a cell of the draws."""
    cores = os.cpu_count() or 1
    jobs = [
        ["--leaves", case, str(n), f"{i}/{shards}"]
        for case, n in LEAVES_DRAWS.items()
        for shards in [4 if case == "steady" else 2 * cores]
        for i in range(shards)
    ]
    # The harness itself fails when the calls of a second differ.
    twins = [
        ["--leaves", case, str(n), f"{i}/{cores}", "twin"]
        for case, n in LEAVES_TWIN.items()
        for i in range(cores)
    ]
    with ThreadPoolExecutor(cores) as pool:
        outs = list(pool.map(lambda a: _run(a, RELEASE_HARNESS), jobs))
        cut = list(pool.map(lambda a: _run(a, RELEASE_HARNESS), twins))
    n_cut = sum(
        x.startswith(tuple(LEAVES_TWIN)) and "," in x
        for out in cut
        for x in out.splitlines()
    )
    cells: dict[tuple[str, float, float], list[dict[str, str]]] = {}
    for out in outs:
        head, *rows = [x.split(",") for x in out.splitlines() if "," in x]
        for row in rows:
            r = dict(zip(head, row))
            key = (r["case"], float(r["t_s"]), float(r["esn0_db"]))
            cells.setdefault(key, []).append(r)
    lines = [
        "# leaves",
        "case,t_s,esn0_db,draws,ends_on,median_ms,worst_ms,false_ms,let_go,"
        "inverted_locked,inverted_known,known_sym,known_wrong,"
        "quiets,released,quiet_med_ms,quiet_max_ms,quiet_turns,turns,last_ms,"
        "noise_s,noise_locks",
    ]
    order = ["other", "same", "code", "code-first", "steady", "held-phase"]
    for (case, t, es), rs in sorted(
        cells.items(), key=lambda c: (order.index(c[0][0]), c[0][1:])
    ):
        back = sorted(float(r["back_ms"]) for r in rs)
        n = [
            sum(int(r[k]) > 0 for r in rs)
            for k in ("left", "locked_runs", "known_runs")
        ] + [
            sum(int(r[k]) for r in rs)
            for k in ("known_sym", "known_wrong", "quiets", "released")
        ]
        quiet = [float(r["quiet_ms"]) for r in rs]
        lines.append(
            f"{case},{t:g},{es:g},{len(rs)},"
            f"{sum(int(r['ends_on']) for r in rs)},"
            f"{back[len(back) // 2]:.1f},{back[-1]:.1f},"
            f"{max(float(r['false_run_ms']) for r in rs):.1f},"
            + ",".join(map(str, n))
            + f",{statistics.median(quiet):.1f},{max(quiet):.1f},"
            f"{sum(int(r['quiet_turns']) for r in rs)},"
            f"{sum(int(r['turns']) for r in rs)},"
            f"{max(float(r['last_ms']) for r in rs):.1f},"
            f"{sum(float(r['noise_s']) for r in rs):.1f},"
            f"{sum(int(r['noise_locks']) for r in rs)}"
        )
    lines += ["# cuts", "draws,same", f"{n_cut},{n_cut}"]
    LEAVES.write_text("\n".join(lines) + "\n", encoding="utf-8")
    LEAVES_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _csv(name: str, rows: list[dict[str, object]]) -> str:
    lines = [",".join(rows[0])]
    lines += [",".join(str(v) for v in r.values()) for r in rows]
    return "\n".join([f"# {name}", *lines]) + "\n"


def _release_name(harness: Path, base: Path) -> Path:
    """The same program in the other tree's build."""
    return base / "native/validation" / harness.name


def _burst(args: list[str], harness: Path) -> dict[str, float]:
    """The row of one `--burst`, by the names a sweep of it prints."""
    head = _burst_head(harness)
    row = _run(args, harness).rstrip("\n").split("\n")[-1].split(",")
    if len(row) != len(head):
        raise SystemExit(
            f"async_dsss_receiver: `{harness.name}`: a burst's "
            f"row has {len(row)} fields, its header {len(head)}"
        )
    return {k: float(v) for k, v in zip(head, row)}


@functools.cache
def _burst_head(harness: Path) -> list[str]:
    point = ["--point", "2.8", "7", "--errors", "1", "--emit"]
    lines = _run(point, harness, passing=False).split("\n")
    return lines[lines.index("# burst") + 1].split(",")


def _release_cell(new: Rows, old: Rows) -> dict[str, object]:
    """Bursts of one cell on both versions, over the draws both ran."""
    pair = {float(r["seed"]): r for r in old}
    both = [
        (r, pair[float(r["seed"])]) for r in new if float(r["seed"]) in pair
    ]
    out: dict[str, object] = {"bursts": len(both)}
    for i, name in enumerate(("new", "old")):
        rows = [p[i] for p in both]
        out[f"{name}_settled"] = sum(int(r["settled"]) for r in rows)
        out[f"{name}_slipped"] = sum(int(r["slipped"]) for r in rows)
        # Only where both have a figure, so the two count the same bits.
        rows = [
            p[i]
            for p in both
            if all(int(q["settled"]) and not int(q["slipped"]) for q in p)
        ]
        out[f"{name}_errors"] = sum(int(r["errors"]) for r in rows)
        out[f"{name}_scored"] = sum(int(r["scored"]) for r in rows)
    return out


def _starts_cell(new: Rows, old: Rows) -> dict[str, object]:
    """Short starts of one cell: `locked` when, on both, and the difference.

    A start that has not locked in its run counts as later than any that has.
    """

    def at(r: dict[str, float | str]) -> float:
        t = float(r["t_lock_s"])
        return math.inf if math.isnan(t) else 1e3 * t

    def key(r: dict[str, float | str]) -> float:
        return float(r["seed"])

    a, b = ([at(r) for r in sorted(rows, key=key)] for rows in (new, old))
    if sorted(map(key, new)) != sorted(map(key, old)):
        raise SystemExit("async_dsss_receiver: the two ran different starts")
    diff = [0.0 if x == y else x - y for x, y in zip(a, b)]
    rng = random.Random(1)
    med = sorted(
        statistics.median(rng.choices(diff, k=len(diff))) for _ in range(1000)
    )
    return {
        "starts": len(diff),
        **{
            f"{name}_{k}": v
            for name, t in (("new", sorted(a)), ("old", sorted(b)))
            for k, v in (
                ("locked", sum(x < math.inf for x in t)),
                ("med_ms", f"{statistics.median(t):.1f}"),
                ("p95_ms", f"{t[int(0.95 * len(t))]:.1f}"),
            )
        },
        "diff_ms": f"{statistics.median(diff):.1f}",
        "diff_lo": f"{med[5]:.1f}",
        "diff_hi": f"{med[994]:.1f}",
    }


def _sweep_certify(base: Path, name: str, errors: int) -> None:
    """The error-rate points on both links and rates, and on a release.

    `base` is the release's build tree and `name` what the report calls it.
    A process a point, a process a burst or a shard of starts, on every core.
    """
    n = os.cpu_count() or 1
    size = ["--errors", str(errors), "--emit"]
    old_ber = _release_name(BER_HARNESS, base)
    old_pull = _release_name(PULLIN_HARNESS, base)
    rates = ("11", *OTHER_FS)
    points = [(fs, *pt) for fs in rates for pt in BER_POINTS]
    levels = [(fc, es) for fc in ("2.2", "2.8") for es in ("4", "10")]
    with ThreadPoolExecutor(n) as pool:

        def point(link: list[str], at: tuple[str, ...], h: Path) -> Any:
            fs, fc, es = at
            args = [*size, "--point", fc, es, "--fs", fs, *link]
            return pool.submit(_run, args, h, errors >= LOSS_ERRORS)

        # The longest first, so that none runs on alone at the end.
        spec = pool.submit(_run, ["--spec-only", "--emit"], BER_HARNESS)
        pre, raw, old = {}, {}, {}
        for at in sorted(points, key=lambda p: -float(p[2])):
            pre[at] = point([], at, BER_HARNESS)
            raw[at] = point(["--raw"], at, BER_HARNESS)
            old[at] = point([], at, old_ber)
        moved = {
            (rate, fc, es): [
                [
                    pool.submit(
                        _burst,
                        [*link, "--burst", fc, es, str(k), "--rate",
                         rate if k % 2 else f"-{rate}"],
                        h,
                    )
                    for k in range(1, RELEASE_BURSTS + 1)
                ]
                for link, h in ((["--raw"], BER_HARNESS), ([], old_ber))
            ]
            for rate in RELEASE_RATES
            for fc, es in levels
        }  # fmt: skip
        starts = {
            (fc, es): [
                [
                    pool.submit(
                        _run,
                        ["--dynamics", "pass", "--fc", fc, "--esn0", es,
                         "--draws", str(RELEASE_STARTS), "--secs",
                         str(RELEASE_START_S), "--shard", f"{i}/{n}",
                         "--emit"],
                        h,
                    )
                    for i in range(n)
                ]
                for h in (PULLIN_HARNESS, old_pull)
            ]
            for fc, es in levels
        }  # fmt: skip

    def bursts(run: Any) -> Rows:
        return _blocks(run.result(), "the bursts", ("burst",))["burst"]

    ber: list[dict[str, object]] = [
        {
            "link": "pre-compensated",
            "rate_hz_s": 11,
            **dict(zip(("fs_msps", "fc_ghz", "esn0_db"), at)),
            **_release_cell(bursts(pre[at]), bursts(old[at])),
        }
        for at in points
    ] + [
        {
            "link": "raw",
            "rate_hz_s": rate,
            **dict(zip(("fs_msps", "fc_ghz", "esn0_db"), ("11", fc, es))),
            **_release_cell(*([f.result() for f in runs] for runs in both)),
        }
        for (rate, fc, es), both in moved.items()
    ]
    lock: list[dict[str, object]] = []
    for (fc, es), both in starts.items():
        got = [
            [
                r
                for run in runs
                for r in _blocks(run.result(), "the starts", ())["pullin"]
            ]
            for runs in both
        ]
        # The sign alternates from draw to draw: one cell for both.
        for rate in sorted({abs(float(r["rate_hz_s"])) for r in got[0]}):
            lock.append(
                {
                    "fc_ghz": fc,
                    "esn0_db": es,
                    "rate_hz_s": f"{rate:g}",
                    **_starts_cell(
                        *(
                            [
                                r
                                for r in rows
                                if abs(float(r["rate_hz_s"])) == rate
                            ]
                            for rows in got
                        )
                    ),
                }
            )
    # The lock times' control: this tree with 6 dB less signal than the
    # release is given, start by start.
    control: list[dict[str, object]] = []
    for fc in ("2.2", "2.8"):
        weak, strong = (
            [
                r
                for run in starts[fc, es][i]
                for r in _blocks(run.result(), "the starts", ())["pullin"]
            ]
            for i, es in ((0, "4"), (1, "10"))
        )
        for rate in sorted({abs(float(r["rate_hz_s"])) for r in weak}):
            control.append(
                {
                    "fc_ghz": fc,
                    "rate_hz_s": f"{rate:g}",
                    **_starts_cell(
                        *(
                            [
                                r
                                for r in rows
                                if abs(float(r["rate_hz_s"])) == rate
                            ]
                            for rows in (weak, strong)
                        )
                    ),
                }
            )
    later = _later_block(name)
    # Every result is in: now the files and their stamps.
    stamp = run_stamp(ROOT)
    BER_SWEEP.write_text(
        "".join(
            "\n".join([f"# {block}", *lines]) + "\n"
            for block, lines in _join(
                [pre[("11", *pt)].result() for pt in BER_POINTS]
                + [spec.result()]
            ).items()
        ),
        encoding="utf-8",
    )
    BER_RATES.write_text(
        join_rates([pre[at].result() for at in points if at[0] != "11"]),
        encoding="utf-8",
    )
    BER_RAW.write_text(
        join_rates([raw[at].result() for at in points]), encoding="utf-8"
    )
    RELEASE.write_text(
        _csv("bursts", ber)
        + _csv("starts", lock)
        + _csv("control", control)
        + later,
        encoding="utf-8",
    )
    for path in (BER_PROVENANCE, BER_RATES_PROVENANCE):
        path.write_text(stamp + "\n", encoding="utf-8")
    RELEASE_PROVENANCE.write_text(
        f"{stamp}; the release is {name}\n", encoding="utf-8"
    )


def _events() -> None:
    """Section 2.16's random events, and their control, into data/.

    The harness's `--events` draws run a process a shard, and each fails by
    itself on a stretch that does not end held, or on `locked` coming up on
    noise (the harness's header has the rule). Then the first EVENTS_CONTROL
    draws run again with nothing let go, where some stretch has to fail, or
    the draws could not have shown a receiver that is stuck.

    Raises
    ------
    SystemExit
        On any failing stretch, on fewer than EVENTS_LEAST of them, or on a
        control with none. Nothing is written then; every shard's own output
        is in RUNS.
    """
    cores = os.cpu_count() or 1

    def rows(draws: int, *off: str) -> list[dict[str, str]]:
        n = min(draws, 2 * cores)
        jobs = [["--events", str(draws), f"{i}/{n}", *off] for i in range(n)]
        with ThreadPoolExecutor(cores) as pool:
            outs = list(
                pool.map(lambda a: _run(a, RELEASE_HARNESS, False), jobs)
            )
        got: list[dict[str, str]] = []
        for job, out in zip(jobs, outs):
            table = [x for x in out.splitlines() if "," in x]
            mine = list(csv.DictReader(table))
            # A shard that died is not a shard with nothing to say.
            if len(mine) < 7 * len(range(int(job[2].split("/")[0]), draws, n)):
                raise SystemExit(
                    f"async_dsss_receiver: {' '.join(job)} stopped early"
                )
            got += mine
        return got

    ran = rows(EVENTS_DRAWS)
    bad = [r for r in ran if r["verdict"] == "FAIL"]
    for r in bad:
        print(",".join(r.values()))
    control = rows(EVENTS_CONTROL, "off")
    stuck = sum(r["verdict"] == "FAIL" for r in control)
    total: dict[str, object] = {
        "draws": EVENTS_DRAWS,
        "stretches": len(ran),
        "failed": len(bad),
        "control": len(control),
        "control_failed": stuck,
        **{
            k: sum(int(r[k]) for r in ran)
            for k in ("quiets", "released", "noise_locks", "known_sym")
        },
        "noise_s": f"{sum(float(r['noise_s']) for r in ran):.1f}",
        "kept_ms": max(float(r["kept_ms"]) for r in ran),
        "release_ms": max(float(r["release_ms"]) for r in ran),
    }
    print(", ".join(f"{k} {v}" for k, v in total.items()))
    if bad or not stuck or len(ran) < EVENTS_LEAST:
        raise SystemExit("async_dsss_receiver: the random events FAILED")
    order = list(dict.fromkeys(EVENTS_WHAT))
    cells: dict[tuple[int, float], list[dict[str, str]]] = {}
    for r in ran:
        key = (order.index(r["event"]), float(r["esn0_db"]))
        cells.setdefault(key, []).append(r)
    EVENTS.write_text(
        _csv(
            "events",
            [_events_cell(order[i], es, rs)
             for (i, es), rs in sorted(cells.items())],
        )
        + _csv("total", [total]),
        encoding="utf-8",
    )  # fmt: skip
    EVENTS_PROVENANCE.write_text(run_stamp(ROOT) + "\n", encoding="utf-8")


def _spread(name: str, got: list[float]) -> dict[str, object]:
    """The median, the 95% and the largest of @p got, or blanks of none."""
    got = sorted(got)
    at = [len(got) // 2, math.ceil(0.95 * len(got)) - 1, len(got) - 1]
    return {
        f"{name}_{k}": f"{got[i]:.1f}" if got else "nan"
        for k, i in zip(("med", "p95", "max"), at)
    }


def _events_cell(
    event: str, es: float, rs: list[dict[str, str]]
) -> dict[str, object]:
    """One line of data/events.txt: an event at an Es/N0, over its draws."""
    back = [1e3 * float(r["back_s"]) for r in rs]
    known = [int(r["known_sym"]) for r in rs]
    return {
        "event": event,
        "esn0_db": f"{es:g}",
        "n": len(rs),
        "never": sum(map(math.isinf, back)),
        **_spread("back_ms", [t for t in back if math.isfinite(t)]),
        "quiets": sum(int(r["quiets"]) for r in rs),
        **_spread(
            "quiet_ms",
            [float(r["quiet_ms"]) for r in rs if int(r["quiets"])],
        ),
        "other_ms_max": max(float(r["other_ms"]) for r in rs),
        "quiet_turns": sum(int(r["quiet_turns"]) for r in rs),
        "turns": sum(int(r["turns"]) for r in rs),
        "quiet_last_ms": max(float(r["quiet_last_ms"]) for r in rs),
        "last_ms": max(float(r["last_ms"]) for r in rs),
        "few_sym": sum(k < EVENTS_RUN for k in known),
        "inverted": sum(int(r["inverted_runs"]) > 0 for r in rs),
        "inverted_ms_max": max(float(r["inverted_ms"]) for r in rs),
    }


def join_rates(outs: list[str]) -> str:
    """The runs' blocks under one header each; their bursts are left out."""
    return "".join(
        "\n".join([f"# {name}", *lines]) + "\n"
        for name, lines in _join(outs).items()
        if name != "burst"
    )


def _join(outs: list[str]) -> dict[str, list[str]]:
    """Runs of the harness as one: each block's rows under its one header."""
    joined: dict[str, list[str]] = {}
    for out in outs:
        for part in out.split("# ")[1:]:
            name, head, *rows = part.rstrip("\n").split("\n")
            have = joined.setdefault(name, [head])
            if have[0] != head:
                raise SystemExit(f"async_dsss_receiver: two `# {name}` heads")
            have += rows
    return joined


def _run_sweeps() -> None:
    """Run every harness's full sweep into data/, with its provenance."""
    DATA.mkdir(exist_ok=True)
    # Side by side: each harness is one process, and none reads a clock.
    with ThreadPoolExecutor(2) as pool:
        sweeps = {
            path: pool.submit(_run, ["--emit"], harness)
            for path, harness in (
                (SWEEP, HARNESS),
                (LOSS_SWEEP, LOSS_HARNESS),
            )
        }
        _sweep_noise()
        _sweep_ber()
        _sweep_ber_rates()
    # Every result first, then the files and their stamp: a harness that
    # fails leaves no new sweep under the old provenance. A block that ends
    # in a blank line is cut to one newline, as the lint hook wants it.
    texts = {
        path: sweep.result().rstrip("\n") + "\n"
        for path, sweep in sweeps.items()
    }
    machine, _, sha = run_stamp(ROOT).rpartition(" at ")
    # Section 2.8's file: the harness's `# windows` rows for both
    # carriers, under the one `# bank` line _pullin_windows() keys on.
    rows = [
        line
        for fc in ("2.2", "2.8")
        for line in _run(
            ["--fc", fc, *PULLIN_ARGS], PULLIN_HARNESS
        ).splitlines()
        if line.startswith("# windows ")
    ]
    texts[PULLIN_WINDOWS] = (
        "# bank coverage: validate_async_dsss_receiver_pullin --fc "
        f"{{2.2,2.8}} {' '.join(PULLIN_ARGS)}, at {sha} on "
        f"{machine}\n" + "\n".join(rows) + "\n"
    )
    texts[SWEEP_PROVENANCE] = f"{machine} at {sha}\n"
    for path, text in texts.items():
        path.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    if "--events" in sys.argv:
        sys.argv.remove("--events")
        _events()
    if "--sweep-certify" in sys.argv:
        i = sys.argv.index("--sweep-certify")
        _sweep_certify(
            Path(sys.argv[i + 1]), sys.argv[i + 2], int(sys.argv[i + 3])
        )
        del sys.argv[i : i + 4]
    if "--sweep-rate" in sys.argv:
        sys.argv.remove("--sweep-rate")
        _sweep_rate()
    if "--sweep-hold" in sys.argv:
        sys.argv.remove("--sweep-hold")
        _sweep_hold()
    if "--sweep-leaves" in sys.argv:
        sys.argv.remove("--sweep-leaves")
        _sweep_leaves()
    if "--sweep-noise" in sys.argv:
        sys.argv.remove("--sweep-noise")
        _sweep_noise()
    if "--sweep-hits" in sys.argv:
        i = sys.argv.index("--sweep-hits")
        given = sys.argv[i + 1 : i + 2]
        _sweep_hits(int(given[0]) if given else HITS_DWELLS)
        del sys.argv[i : i + 2]
    if "--sweep-ber" in sys.argv:
        sys.argv.remove("--sweep-ber")
        _sweep_ber()
        _sweep_ber_rates()
    if "--sweep" in sys.argv:
        sys.argv.remove("--sweep")
        _run_sweeps()
    sys.exit(cli(build, HERE))

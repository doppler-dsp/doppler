"""Render one saved lock-time sweep folder: tables, survival and start plots.

    python report.py <sweep folder>

It reads `draws.csv`, `bands.csv`, `build.json` and `raw/band_s1.csv`,
refuses a folder whose records don't agree with the plan (a missing row, a
short row, a failed draw), and writes a new `report/` inside it, never over an
old one. Every number below comes from those files, so the tables and plots
regenerate from the saved data with this one command.

**What each number is.** A draw settles on an EYE: the whole symbol `k` its
error is nearest at the end of the record (plan v3.4). `k` is taken off the
whole record, and the draw's lock time is its last scored output outside the
band of that eye, plus one, in symbols and in units of 1/`bn`. A draw with no
output outside the band settled by the first scored one (a lower bound of
0.5/`bn`, shown as such). Per row, four classes, none dropped:

* record limit: the stimulus' fixed 64-sample slack would be passed, so the
  draw was not run (`last` -3);
* unresolved: it did not run, or its tail mean is farther than the band from
  its eye (a hang-up or a loop that never pulled in; never rounded in);
* censored: resolved, but its last exit is later than 10/`bn`;
* settled: the rest.

The median leads, with its order-statistic interval; quantile intervals are
distribution-free (binomial ranks, printed); survival is read with
Clopper-Pearson only where at least 10 draws exceed (below that the counts
are printed). A maximum is never a bound. A SLIP is `k != 0`. Slips are
normal start-up behavior and are counted for information, among settled
draws: before the first dwell (pull-in), and after it (the finding). The
first dwell is DWELL outputs inside the band of one eye.
"""

from __future__ import annotations

import csv
import hashlib
import json
import math
import sys
from dataclasses import dataclass
from pathlib import Path

from doppler.track.tests.characterization.ratesync_locktime.characterize import (  # noqa: E501
    BN,
    CENSOR_AT,
    DRAWS_PER_ROW,
    ROWS,
    SEED_BASES,
    SETS,
    WINDOW,
)

#: The dwell, outputs, that makes a settle on an eye (the C program's
#: LT_D_SETTLE, plan v3.4).
DWELL = 200
#: The stimulus' fixed output slack, samples, and what a draw needs of it.
SLACK = 64.0
RECORD_SYMBOLS = 2400 + 20 + 40
#: The offsets, in units of bn, by the C program's index.
DF = (0.0, 0.1, -0.1, 0.25, -0.25, 0.5, -0.5)
Z = 1.959964


def row_key(r: int) -> tuple[int, int, int]:
    """Return (setting, acquisition, df index) of row `r`, as the C program."""
    if r < 56:
        return r // 14, (r % 14) // 7, r % 7
    return 4 + (r - 56), 0, 0


def label(r: int) -> str:
    """Return a row's name."""
    s, acq, d = row_key(r)
    a = "" if SETS[s].startswith("rrc") else f" acq {'on' if acq else 'off'}"
    return f"{SETS[s]}{a} df {DF[d]:+.2f} bn"


def binom_cdf(k: int, n: int, p: float) -> float:
    """Return P(Bin(n, p) <= k) by log-gamma sums (exact to rounding)."""
    if k < 0:
        return 0.0
    if k >= n:
        return 1.0
    lp, lq = math.log(p), math.log1p(-p)
    top = [
        math.lgamma(n + 1)
        - math.lgamma(i + 1)
        - math.lgamma(n - i + 1)
        + i * lp
        + (n - i) * lq
        for i in range(k + 1)
    ]
    m = max(top)
    return min(1.0, math.exp(m) * sum(math.exp(t - m) for t in top))


def clopper_pearson(k: int, n: int) -> tuple[float, float]:
    """Return the 95% Clopper-Pearson interval of k of n, by bisection."""

    def solve(target: float, upper: bool) -> float:
        lo, hi = 0.0, 1.0
        for _ in range(80):
            mid = (lo + hi) / 2
            c = binom_cdf(k if upper else k - 1, n, mid)
            # the cdf falls as p rises: too high a cdf means p is too small
            if c > target:
                lo = mid
            else:
                hi = mid
        return (lo + hi) / 2

    low = 0.0 if k == 0 else solve(1 - 0.025, False)
    high = 1.0 if k == n else solve(0.025, True)
    return low, high


def wilson(k: int, n: int) -> tuple[float, float]:
    """Return the 95% Wilson interval of k of n."""
    p = k / n
    d = 1 + Z * Z / n
    c = (p + Z * Z / (2 * n)) / d
    h = Z * math.sqrt(p * (1 - p) / n + Z * Z / (4 * n * n)) / d
    return c - h, c + h


def quantile_ranks(n: int, q: float) -> tuple[int, int, int]:
    """Return (rank of the point, lower rank, upper rank), 1-based.

    The interval is the distribution-free one: the lower and upper ranks are
    the tightest pair whose coverage of the q-quantile is at least 95%.
    """
    point = min(n, max(1, math.ceil(q * n)))
    lo = point
    while lo > 1 and binom_cdf(lo - 1, n, q) > 0.025:
        lo -= 1
    hi = point
    while hi < n and binom_cdf(hi - 1, n, q) < 0.975:
        hi += 1
    return point, lo, hi


@dataclass(frozen=True)
class Draw:
    """One draw's line of `draws.csv`."""

    k: int
    grid: int
    last: int
    eye: int
    first: int
    eye_first: int
    resid: float
    handoff: int


#: The first output's error at each RRC start point (tau = g / 4), measured
#: with `validate_ratesync_locktime --rrc-start` (the same for every data
#: phase and both detectors): tau 0 puts the first strobe at +0.4978, the
#: hang-up point, and tau 0.5 on the eye.
RRC_START = (0.4978, 0.2478, -0.0022, -0.2522)
#: The rectangle's: the first output's error is `RECT_START0 + o / 64 -
#: pad / 8` for grid point g = 8 pad + o, wrapped to [-0.5, 0.5), measured
#: with `--rect-start` (pad moves the stream against the loop, a sample, 1/8
#: symbol, at a time). It is NOT g / 64: the grid is one symbol wide and
#: uniform, but its labels are these.
RECT_START0 = -3 / 128


def start_of(g: int, rrc: bool) -> float:
    """Return a grid point's start offset, symbols, in [-0.5, 0.5).

    The offset is the error of the loop's first output, as measured by the
    C program's development modes (see RRC_START, RECT_START0), not the
    grid index over its size.
    """
    if rrc:
        return RRC_START[g]
    x = RECT_START0 + (g % 8) / 64 - (g // 8) / 8
    return x - math.floor(x + 0.5)


def load(folder: Path) -> dict[int, list[Draw]]:
    """Return each row's draws, in file order."""
    rows: dict[int, list[Draw]] = {}
    with (folder / "draws.csv").open(encoding="utf-8", newline="") as fh:
        for r in csv.DictReader(fh):
            rows.setdefault(int(r["row"]), []).append(
                Draw(
                    int(r["k"]),
                    int(r["grid"]),
                    int(r["last"]),
                    int(r["eye"]),
                    int(r["first"]),
                    int(r["eye_first"]),
                    float(r["resid"]),
                    int(r["handoff"]),
                )
            )
    return rows


def check(folder: Path) -> list[str]:
    """Return what in the folder doesn't agree with the plan."""
    bad: list[str] = []
    build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
    if build.get("stopped"):
        bad.append(f"the run stopped: {build['stopped']}")
    rows = load(folder)
    for r in range(ROWS):
        want = build["draws"] if r < 56 else build["draws_rrc"]
        got = rows.get(r, [])
        ks = [d.k for d in got]
        if len(got) != want or ks != sorted(set(ks)):
            bad.append(f"row {r}: {len(got)} of {want} draws")
    return bad


def settle(last: int) -> int:
    """Return a draw's lock time, symbols (the first scored one if none)."""
    return WINDOW // 2 if last == -1 else last + 1


def classify(d: Draw, band: float) -> str:
    """Return 'limit', 'unresolved', 'censored' or 'settled'."""
    if d.last == -3:
        return "limit"
    if d.last == -2 or math.isnan(d.resid) or d.resid > band:
        return "unresolved"
    return "censored" if settle(d.last) > CENSOR_AT else "settled"


NEVER = 10**9


def time_of(d: Draw, band: float) -> int:
    """Return a draw's lock time, or NEVER when it did not settle at all."""
    c = classify(d, band)
    return NEVER if c in ("limit", "unresolved") else settle(d.last)


def stats(draws: list[Draw], band: float) -> dict[str, object]:
    """Return one set of draws' counts, median, quantiles and 5/bn fraction."""
    n = len(draws)
    cls = [classify(d, band) for d in draws]
    t = sorted(time_of(d, band) for d in draws)
    out: dict[str, object] = {
        "n": n,
        "settled": cls.count("settled"),
        "censored": cls.count("censored"),
        "unresolved": cls.count("unresolved"),
        "limit": cls.count("limit"),
        "t": t,
    }
    if n == 0:
        return out
    m, lo, hi = quantile_ranks(n, 0.5)
    out["median"] = (t[m - 1], t[lo - 1], t[hi - 1], m, lo, hi)
    out["quant"] = {}
    for q in (0.95, 0.99, 0.999):
        p, lo, hi = quantile_ranks(n, q)
        out["quant"][q] = (t[p - 1], t[lo - 1], t[hi - 1], p, lo, hi)  # type: ignore[index]
    within = sum(1 for x in t if x <= 5 / BN)
    out["by5"] = (within, *wilson(within, n))
    out["mean"] = sum(t) / n if cls.count("settled") == n else None
    return out


def slips(draws: list[Draw], band: float) -> dict[str, int]:
    """Return the slip counts among the SETTLED draws.

    `net`: eye != 0. `pull_in`: the first dwell is on an eye other than 0.
    `after`: the first dwell is on an eye other than the final one (the
    finding). `no_dwell`: settled but never dwelt in a band for DWELL
    outputs.
    """
    ok = [d for d in draws if classify(d, band) == "settled"]
    return {
        "settled": len(ok),
        "net": sum(1 for d in ok if d.eye != 0),
        "pull_in": sum(1 for d in ok if d.first >= 0 and d.eye_first != 0),
        "after": sum(1 for d in ok if d.first >= 0 and d.eye_first != d.eye),
        "no_dwell": sum(1 for d in ok if d.first < 0),
    }


def cp_upper(k: int, n: int, alpha: float = 0.05) -> float:
    """Return the one-sided 1 - alpha Clopper-Pearson upper bound of k of n."""
    if k >= n:
        return 1.0
    lo, hi = 0.0, 1.0
    for _ in range(80):
        mid = (lo + hi) / 2
        if binom_cdf(k, n, mid) > alpha:
            lo = mid
        else:
            hi = mid
    return (lo + hi) / 2


def fmt(x: int) -> str:
    """Return a lock time as symbols and units of 1/bn (censored shown)."""
    if x >= NEVER:
        return "not settled"
    if x > CENSOR_AT:
        return f">{CENSOR_AT} (>10.0)"
    return f"{x} ({x * BN:.2f})"


def band_table(
    folder: Path,
) -> tuple[list[str], dict[int, float], dict[int, float]]:
    """Return the bands table lines, the bands and each setting's depth limit.

    The depth limit is 0 for a setting whose S2 passed, else ten times its
    declared false-late bound: its survival is read no deeper than that.
    """
    with (folder / "bands.csv").open(encoding="utf-8", newline="") as fh:
        bands = list(csv.DictReader(fh))
    peaks: dict[str, list[float]] = {}
    for line in (
        (folder / "raw" / "band_s1.csv")
        .read_text(encoding="utf-8")
        .splitlines()
    ):
        r = line.split(",")
        if r[0] == "band" and r[4] == "1":
            peaks.setdefault(r[1], []).append(float(r[5]))
    out = [
        "| setting | steady | band b | b set by | S1 records | S1 max "
        "| S1 99.9% | S2 records | S2 exits | S2 | false-late 95% upper "
        "| read depth |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- "
        "| --- |",
    ]
    band_of: dict[int, float] = {}
    depth: dict[int, float] = {}
    for i, b in enumerate(bands):
        p = sorted(peaks[b["setting"]])
        q999 = p[math.ceil(0.999 * len(p)) - 1]
        n2, k2 = int(b["s2_records"]), int(b["s2_exits"])
        u = cp_upper(k2, n2)
        passed = b["s2_passed"] == "1"
        band_of[i] = float(b["band"])
        depth[i] = 0.0 if passed else 10 * u
        out.append(
            f"| {b['setting']} | {float(b['steady']):.6f} | "
            f"{float(b['band']):.6f} | {b['set_by']} | {len(p)} | "
            f"{p[-1]:.6f} | {q999:.6f} | {n2} | {k2} | "
            f"{'pass' if passed else 'FAIL'} | {u:.2e} | "
            + (
                "to the draws"
                if passed
                else f"survival no deeper than {10 * u:.1e}"
            )
            + " |"
        )
    return out, band_of, depth


def fraction(k: int, n: int, indep: bool = True) -> str:
    """Return k / n with its Wilson 95% interval (none if not independent)."""
    if n == 0:
        return "n/a"
    if not indep:
        return f"{k}/{n} = {k / n:.4f} (no interval: shared sequence)"
    a, b = wilson(k, n)
    return f"{k}/{n} = {k / n:.4f} [{a:.4f}, {b:.4f}]"


#: The RRC rows' data is ONE 15-bit sequence (32,767 symbols, cyclic): draw k
#: of row r reads a window of RRC_WINDOW symbols that starts at symbol
#: 1 + (seed mod 32766), seed = 2e9 + 3 (10,000 r + k) (the C program's
#: lt_cfg). Draws are therefore not independent.
RRC_PERIOD = 32767
RRC_WINDOW = 2400 + 20 + 40


def overlap_sentence(row: int, n: int) -> str:
    """Return one RRC row's overlap, in words (consecutive draws start 3
    symbols apart in the sequence, so a thousand of them span only 3,000)."""
    o = mls_overlap(row, n)
    return (
        f"Row {row} ({SETS[row_key(row)[0]]}): {o['distinct']:.0f} distinct "
        f"starts of {o['draws']:.0f} draws, consecutive draws 3 symbols "
        f"apart; {100 * o['overlapping_pairs']:.1f}% of draw pairs overlap "
        f"and {100 * o['mean_shared']:.1f}% of a window is shared on average "
        "over all pairs."
    )


def mls_overlap(row: int, n: int) -> dict[str, float]:
    """Return how far the RRC row's draws overlap in the one sequence.

    Each draw reads RRC_WINDOW consecutive symbols of the cyclic sequence
    from its own start; two draws overlap when their starts are closer than
    that (circularly). Returns the draws, the distinct starts, the share of
    draw pairs that overlap, the mean shared fraction of a window over all
    pairs and the largest start-to-start step to the nearest other draw.
    """
    starts = sorted(
        1 + (2_000_000_000 + 3 * (row * 10_000 + k)) % 32766 for k in range(n)
    )
    pairs = n * (n - 1) // 2
    over, shared = 0, 0.0
    for i, a in enumerate(starts):
        for b in starts[i + 1 :]:
            d = min((b - a) % RRC_PERIOD, (a - b) % RRC_PERIOD)
            if d < RRC_WINDOW:
                over += 1
                shared += 1 - d / RRC_WINDOW
    return {
        "draws": n,
        "distinct": len(set(starts)),
        "overlapping_pairs": over / pairs,
        "mean_shared": shared / pairs,
    }


def table(
    rows: dict[int, list[Draw]],
    band_of: dict[int, float],
    depth: dict[int, float],
) -> list[str]:
    """Return the report's per-row table, as markdown lines."""
    out = [
        "| row | n | settled | censored | unresolved | record limit "
        "| median, symbols (1/bn) [95% order-stat interval] | 95% | 99% "
        "| 99.9% | settled by 5/bn [Wilson 95%] |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for r in range(ROWS):
        st = row_key(r)[0]
        s = stats(rows[r], band_of[st])
        med = s["median"]
        q = s["quant"]
        w, a, b = s["by5"]  # type: ignore[misc]

        def quant(x: float, q: dict = q, st: int = st) -> str:  # type: ignore[type-arg]
            if 1 - x < depth[st]:
                return "not read (S2 failed)"
            return f"{fmt(q[x][0])} (ranks {q[x][4]}-{q[x][5]})"

        if r >= 56:
            # one data sequence: empirical figures and counts, no interval
            out.append(
                f"| {label(r)}{'†' if depth[st] else ''} (draws share one "
                f"data sequence; no intervals) | {s['n']} | {s['settled']} | "
                f"{s['censored']} | {s['unresolved']} | {s['limit']} | "
                f"{fmt(med[0])} | "  # type: ignore[index]
                + " | ".join(
                    fmt(q[x][0])
                    for x in (0.95, 0.99, 0.999)  # type: ignore[index]
                )
                + f" | {w / s['n']:.4f} |"  # type: ignore[operator]
            )
            continue
        out.append(
            f"| {label(r)}{'†' if depth[st] else ''} | {s['n']} | "
            f"{s['settled']} | {s['censored']} | {s['unresolved']} | "
            f"{s['limit']} | {fmt(med[0])} "  # type: ignore[index]
            f"[{fmt(med[1])}, {fmt(med[2])}] | "  # type: ignore[index]
            + " | ".join(quant(x) for x in (0.95, 0.99, 0.999))
            + f" | {w / s['n']:.4f} [{a:.4f}, {b:.4f}] |"  # type: ignore[operator]
        )
    return out


def slip_table(
    rows: dict[int, list[Draw]], band_of: dict[int, float]
) -> list[str]:
    """Return the per-row slip counts (information, among settled draws)."""
    out = [
        "| row | settled | net slips (k != 0) [Wilson 95%] "
        "| before the first dwell | AFTER the first dwell | no dwell |",
        "| --- | --- | --- | --- | --- | --- |",
    ]
    for r in range(ROWS):
        c = slips(rows[r], band_of[row_key(r)[0]])
        out.append(
            f"| {label(r)} | {c['settled']} | "
            f"{fraction(c['net'], c['settled'], r < 56)} | {c['pull_in']} | "
            f"{c['after']} | {c['no_dwell']} |"
        )
    return out


def octant_table(
    rows: dict[int, list[Draw]], band_of: dict[int, float]
) -> list[str]:
    """Return net slips by start octant, per setting (rows pooled)."""
    out = [
        "| setting | "
        + " | ".join(
            f"[{-0.5 + i / 8:+.3f}, {-0.5 + (i + 1) / 8:+.3f})"
            for i in range(8)
        )
        + " |",
        "| --- |" + " --- |" * 8,
    ]
    for st in range(len(SETS)):
        cnt = [[0, 0] for _ in range(8)]
        for r in range(ROWS):
            if row_key(r)[0] != st:
                continue
            for d in rows[r]:
                if classify(d, band_of[st]) != "settled":
                    continue
                o = min(
                    7, int((start_of(d.grid, "rrc" in SETS[st]) + 0.5) * 8)
                )
                cnt[o][0] += d.eye != 0
                cnt[o][1] += 1
        out.append(
            f"| {SETS[st]} | "
            + " | ".join(f"{a}/{b}" if b else "-" for a, b in cnt)
            + " |"
        )
    return out


def inside_table(
    rows: dict[int, list[Draw]], band_of: dict[int, float]
) -> list[str]:
    """Return the draws that start inside the band, and those outside it.

    A draw starting within the band of eye 0 may never exit: its lock time is
    then not a time to settle. The second figure is the lock time of the
    draws that start OUTSIDE the band (labelled), by row.
    """
    out = [
        "| row | draws starting inside b | outside b: n | settled "
        "| censored | unresolved | median, symbols (1/bn) | 95% "
        "| settled by 5/bn [Wilson 95%] |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for r in range(ROWS):
        st = row_key(r)[0]
        b = band_of[st]
        rrc = "rrc" in SETS[st]
        inside = [d for d in rows[r] if abs(start_of(d.grid, rrc)) < b]
        outside = [d for d in rows[r] if abs(start_of(d.grid, rrc)) >= b]
        s = stats(outside, b)
        med = s["median"]
        q = s["quant"][0.95]  # type: ignore[index]
        w, lo, hi = s["by5"]  # type: ignore[misc]
        ci = f" [{lo:.4f}, {hi:.4f}]" if r < 56 else " (no interval)"
        out.append(
            f"| {label(r)} | {fraction(len(inside), len(rows[r]), r < 56)} | "
            f"{s['n']} | {s['settled']} | {s['censored']} | "
            f"{s['unresolved']} | {fmt(med[0])} | {fmt(q[0])} | "  # type: ignore[index]
            f"{w / s['n']:.4f}{ci} |"  # type: ignore[operator]
        )
    return out


def acquisition_table(rows: dict[int, list[Draw]]) -> list[str]:
    """Return the acquisition-ON rows' handoff output and the slack margin."""
    out = [
        "| row | draws with a handoff | median | 99% | max |",
        "| --- | --- | --- | --- | --- |",
    ]
    for r in range(56):
        if row_key(r)[1] != 1:
            continue
        h = sorted(d.handoff for d in rows[r] if d.handoff >= 0)
        if not h:
            out.append(f"| {label(r)} | 0 | - | - | - |")
            continue
        p99 = h[min(len(h) - 1, math.ceil(0.99 * len(h)) - 1)]
        out.append(
            f"| {label(r)} | {len(h)} of {len(rows[r])} | "
            f"{h[len(h) // 2]} | {p99} | {h[-1]} |"
        )
    return out


def survival_points(t: list[int], n: int) -> list[tuple[float, float, str]]:
    """Return (t in 1/bn, survival, 'cp'|'count') at 0.25/bn steps to 10/bn."""
    pts = []
    for i in range(1, 41):
        x = i * 0.25
        exceed = sum(1 for v in t if v > x / BN)
        pts.append((x, exceed / n, "cp" if exceed >= 10 else "count"))
    return pts


def figures(
    out: Path, rows: dict[int, list[Draw]], band_of: dict[int, float]
) -> None:
    """Draw the survival plots (acquisition off, on) and the start scatter."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    colors = {"gardner": "#1f77b4", "deriv": "#d62728"}
    for acq in (0, 1):
        fig, axes = plt.subplots(2, 4, figsize=(15, 7), sharey=True)
        for di, ax in zip(range(7), axes.flat):
            for r in range(56):
                s, a, d = row_key(r)
                if a != acq or d != di:
                    continue
                n = len(rows[r])
                t = stats(rows[r], band_of[s])["t"]
                pts = survival_points(t, n)  # type: ignore[arg-type]
                det = "gardner" if "gardner" in SETS[s] else "deriv"
                dash = "--" if "4dB" in SETS[s] else "-"
                xs = [p[0] for p in pts if p[1] > 0]
                ys = [p[1] for p in pts if p[1] > 0]
                ax.step(
                    xs,
                    ys,
                    where="post",
                    color=colors[det],
                    ls=dash,
                    label=SETS[s],
                )
            ax.set_yscale("log")
            ax.set_ylim(0.5 / DRAWS_PER_ROW, 1.2)
            ax.axvline(5.0, color="0.6", lw=0.8)
            ax.axvline(0.5, color="0.8", lw=0.8, ls=":")
            ax.set_title(f"df {DF[di]:+.2f} bn", fontsize=9)
            ax.set_xlabel(
                "lock time, units of 1/bn (0.5 = the unscored edge, "
                "not a settle)",
                fontsize=7,
            )
        axes.flat[7].axis("off")
        axes.flat[0].set_ylabel("P(lock time > t)")
        axes.flat[0].legend(fontsize=6, loc="lower left")
        fig.suptitle(
            "RateSync lock-time survival, acquisition "
            f"{'on' if acq else 'off'}"
            " (random data; draws that did not settle count as above every t;"
            " a floor at 1 draw means none exceeded)"
        )
        fig.tight_layout()
        fig.savefig(
            out / f"survival_acq_{'on' if acq else 'off'}.png", dpi=110
        )
        plt.close(fig)
    fig, ax = plt.subplots(figsize=(8, 5))
    for r in range(56):
        s, a, d = row_key(r)
        if a != 0 or DF[d] != 0.25 or "4dB" not in SETS[s]:
            continue
        by: dict[int, list[int]] = {}
        for dr in rows[r]:
            if classify(dr, band_of[s]) == "settled":
                by.setdefault(dr.grid, []).append(settle(dr.last))
        xs = sorted(by)
        med = [sorted(by[g])[len(by[g]) // 2] * BN for g in xs]
        start = [start_of(g, False) for g in xs]
        ax.plot(
            start,
            med,
            "o",
            ms=3,
            label=SETS[s],
            color=colors["gardner" if "gardner" in SETS[s] else "deriv"],
        )
    ax.set_xlabel(
        "start offset (the first output's error), symbols: a 64-point grid"
    )
    ax.set_ylabel("median lock time of the settled draws, units of 1/bn")
    ax.set_title("df +0.25 bn, 4 dB, acquisition off")
    ax.legend()
    fig.tight_layout()
    fig.savefig(out / "start_offset.png", dpi=110)
    plt.close(fig)


#: The first counted run, which stopped at S2 (its folder is not kept): the
#: 5 rms band of a noiseless setting failed rect-deriv-clean. From its saved
#: build.json (commit b95d9ce7103e, 2026-12-02).
STOPPED_RUN = {
    "commit": "b95d9ce7103e",
    "s2_exits": {
        "rect-gardner-clean": 0,
        "rect-gardner-4dB": 1,
        "rect-deriv-clean": 2,
        "rect-deriv-4dB": 0,
        "rrc-gardner-clean": 0,
        "rrc-deriv-clean": 0,
    },
}


def sha256_of(path: Path) -> str:
    """Return the file's sha256, in 1 MiB reads."""
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def reproduce_section(folder: Path, build: dict[str, object]) -> list[str]:
    """Return how to reproduce the data this report is drawn from.

    The data is not kept: it regenerates from the program's seeds. The
    hashes are those of the files this report read, so a rerun can be
    compared with them.
    """
    files = [
        ("draws.csv", folder / "draws.csv"),
        ("raw/steady.csv", folder / "raw" / "steady.csv"),
        ("raw/band_s1.csv", folder / "raw" / "band_s1.csv"),
        ("raw/band_s2.csv", folder / "raw" / "band_s2.csv"),
        ("bands.csv", folder / "bands.csv"),
    ]
    seeds = ", ".join(f"{k} {v:,}" for k, v in SEED_BASES.items())
    reused = build.get("reused", {})
    lines = [
        "## Reproduce",
        "",
        "Only this report is kept. Every number regenerates from the C "
        "program's seeds:",
        "",
        f"- commit `{build['commit']}` ({build['arch']}); "
        f"`make validate-ratesync-locktime` runs steady, S1, S2 and the "
        "draws into a new folder under `sweeps/`. This run reused the "
        f"steady and S1 files of an earlier run (commit "
        f"`{str(reused.get('commit', ''))[:12]}`, whose S1 does not depend "
        "on the band rule); `make validate-ratesync-locktime "
        'RATESYNC_LOCKTIME_ARGS="--reuse <that folder>"` is the command, '
        "and the 400 records per setting it re-runs byte for byte prove the "
        "reuse. Rerunning without `--reuse` regenerates S1 from the same "
        "seeds.",
        f"- seed bases: {seeds}; each stage's seeds step by 3 per record, "
        "and none is in 1,730,600,001 to 1,730,600,400.",
        "- this report: `make report-ratesync-locktime SWEEP=<folder>`; the "
        "loop filter output plots: `make envelope-ratesync-locktime "
        'SWEEP=<folder>` (and `SWEEP="<folder> --lifecycle"`), which '
        "re-run the same draws and refuse unless every draw line equals "
        "`draws.csv` byte for byte; one draw's telemetry: "
        "`trace.py <folder> <row> <draw>`.",
        "- sha256 of the data this report was drawn from:",
        "",
    ]
    for name, path in files:
        if path.exists():
            lines.append(f"    - `{name}` `{sha256_of(path)}`")
    lines += [
        "",
        f"The first run (commit `{STOPPED_RUN['commit']}`) took `5 x rms` for "
        "a noiseless setting's band and STOPPED at S2: rect-deriv-clean had "
        f"{STOPPED_RUN['s2_exits']['rect-deriv-clean']} exits in 50,000 "  # type: ignore[index]
        "records (limit 1); the other settings had "
        + ", ".join(
            f"{k} {v}"
            for k, v in STOPPED_RUN["s2_exits"].items()  # type: ignore[attr-defined]
            if k != "rect-deriv-clean"
        )
        + ". No draws were run. Its folder is not kept; it is the reason "
        "for the band rule used here.",
        "",
    ]
    return lines


def load_envelope(folder: Path) -> dict[str, object] | None:
    """Return the saved envelope pass (envelope.py), or None if not run."""
    p = folder / "envelope" / "envelope.json"
    if not p.exists():
        return None
    return json.loads(p.read_text(encoding="utf-8"))  # type: ignore[no-any-return]


def row_curves(
    env: dict[str, object], row: int
) -> dict[str, list[float] | int | None]:
    """Return a row's count, mean, min and max over ALL draws and the means
    of its two groups (settled, every other draw), per output."""
    rows = env["rows"]  # type: ignore[index]
    g = [rows.get(f"{row}/{i}") for i in (0, 1)]  # type: ignore[attr-defined]
    n = [x["count"] if x else 0 for x in g]
    tot = sum(n)
    out: dict[str, list[float] | int | None] = {"n": tot}
    pts = len(next(x["sum"] for x in g if x and x["count"]))
    out["mean"] = [
        sum(x["sum"][i] for x in g if x and x["count"]) / tot
        for i in range(pts)
    ]
    out["min"] = [
        min(x["min"][i] for x in g if x and x["count"]) for i in range(pts)
    ]
    out["max"] = [
        max(x["max"][i] for x in g if x and x["count"]) for i in range(pts)
    ]
    for i in (0, 1):
        x = g[i]
        out[f"mean{i}"] = (
            [v / x["count"] for v in x["sum"]] if x and x["count"] else None
        )
        out[f"n{i}"] = n[i]
    return out


def envelope_figures(
    out: Path, env: dict[str, object]
) -> list[tuple[str, float, float, float, int]]:
    """Draw the loop filter output means and extremes (acquisition off, on).

    Two figures per acquisition state, because a draw's per-symbol output
    scatters over tens of thousands of ppm (the data pattern, and the noise
    at 4 dB) while the loop's own mean is a few thousand: the MEANS figure is
    zoomed on the clock offset, the EXTREMES figure shows the full range.

    Returns, per row, the plateau check as (label, the mean of the last 400
    outputs in ppm, the clock offset in ppm, 0.0, the draws).
    """
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    colors = {
        "rect-gardner-clean": "#1f77b4",
        "rect-gardner-4dB": "#6baed6",
        "rect-deriv-clean": "#d62728",
        "rect-deriv-4dB": "#fb9a99",
    }
    plateau: list[tuple[str, float, float, float, int]] = []
    ylab = (
        "loop filter output (proportional + integral),\nppm of the symbol rate"
    )
    for acq in (0, 1):
        for mode in ("means", "extremes"):
            fig, axes = plt.subplots(2, 4, figsize=(16, 7.5), sharex=True)
            for di, ax in zip(range(7), axes.flat):
                dfp = DF[di] * BN * 1e6
                for r in range(56):
                    s, a, d = row_key(r)
                    if a != acq or d != di:
                        continue
                    c = row_curves(env, r)
                    if not c["n"]:
                        continue
                    xs = list(range(len(c["mean"])))  # type: ignore[arg-type]
                    col = colors[SETS[s]]
                    if mode == "extremes":
                        ax.fill_between(
                            xs,
                            c["min"],  # type: ignore[arg-type]
                            c["max"],  # type: ignore[arg-type]
                            color=col,
                            alpha=0.25,
                            lw=0,
                            label=SETS[s],
                        )
                    else:
                        ax.plot(
                            xs,
                            c["mean"],  # type: ignore[arg-type]
                            color=col,
                            lw=1.2,
                            label=SETS[s],
                        )
                        if abs(DF[d]) >= 0.25:
                            for i, ls in ((0, "--"), (1, ":")):
                                m = c[f"mean{i}"]
                                if m is not None and c[f"n{i}"] >= 100:  # type: ignore[operator]
                                    ax.plot(
                                        xs,
                                        m,  # type: ignore[arg-type]
                                        color=col,
                                        lw=0.8,
                                        ls=ls,
                                    )
                    if mode == "means":
                        late = c["mean"][-400:]  # type: ignore[index]
                        plateau.append(
                            (
                                label(r),
                                sum(late) / len(late),
                                dfp,
                                0.0,
                                int(c["n"]),  # type: ignore[arg-type]
                            )
                        )
                ax.axhline(dfp, color="k", lw=0.7, ls="-.")
                if mode == "means":
                    half = max(2500.0, 2.5 * abs(dfp))
                    ax.set_ylim(dfp - half, dfp + half)
                ax.set_title(
                    f"df {DF[di]:+.2f} bn = {dfp:+.0f} ppm", fontsize=9
                )
                ax.set_xlabel("symbols from the first input", fontsize=8)
                sec = ax.secondary_xaxis(
                    "top", functions=(lambda x: x * BN, lambda x: x / BN)
                )
                sec.set_xlabel("units of 1/bn", fontsize=7)
            axes.flat[7].axis("off")
            axes.flat[0].set_ylabel(ylab)
            axes.flat[0].legend(fontsize=6, loc="best")
            what = (
                "mean over the draws (line); at |df| >= 0.25 bn, dashed: "
                "mean of the settled draws, dotted: of the other draws "
                "(drawn when at least 100)"
                if mode == "means"
                else "min and max of the draws at each output (the "
                "extremes of 10,000 draws: they widen with n and are not "
                "bounds)"
            )
            fig.suptitle(
                "RateSync loop filter output, acquisition "
                f"{'on' if acq else 'off'}: {what}. Chain-dotted: the clock "
                "offset.",
                fontsize=8,
            )
            fig.tight_layout()
            kind = "output" if mode == "means" else "extremes"
            fig.savefig(
                out / f"loop_filter_{kind}_acq_{'on' if acq else 'off'}.png",
                dpi=110,
            )
            plt.close(fig)
    return plateau


def load_lifecycle(folder: Path) -> dict[str, object] | None:
    """Return the lifecycle pass (envelope.py --lifecycle), or None."""
    p = folder / "envelope" / "lifecycle.json"
    if not p.exists():
        return None
    return json.loads(p.read_text(encoding="utf-8"))  # type: ignore[no-any-return]


def lifecycle_table(life: dict[str, object]) -> list[str]:
    """Return per acquisition-on row: the fallback counts and the false lock.

    A fallback is a TRACKING -> ACQUIRING transition (the lifecycle's own
    loss-of-lock fallback, then a second handoff). A FALSE LOCK is the lock
    flag up at the record's end on a draw that did not settle (unresolved or
    censored): the lock detector reporting a lock the timing error does not
    have.
    """
    out = [
        "| row | draws | fallbacks: 0 | 1 | 2 | 3 or more | did not settle "
        "| false lock, of all draws [Wilson 95%] "
        "| false lock, of the unsettled |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    rows = life["rows"]  # type: ignore[index]
    for r in sorted(int(k) for k in rows):  # type: ignore[attr-defined]
        e = rows[str(r)]  # type: ignore[index]
        h = e["hist"]
        n = int(e["n"])
        more = sum(v for k, v in h.items() if int(k) >= 3)
        un, fl = int(e["unsettled"]), int(e["false_lock"])
        out.append(
            f"| {label(r)} | {n} | {h.get('0', 0)} | {h.get('1', 0)} | "
            f"{h.get('2', 0)} | {more} | {un} | {fraction(fl, n)} | "
            f"{fraction(fl, un) if un else 'n/a'} |"
        )
    return out


def plateau_table(
    plateau: list[tuple[str, float, float, float, int]],
) -> list[str]:
    """Return the plateau check: the late mean against the clock offset."""
    out = [
        "| row | draws | mean of the last 400 outputs, ppm | clock offset "
        "df, ppm | difference, ppm |",
        "| --- | --- | --- | --- | --- |",
    ]
    for lab, late, df, _, n in plateau:
        out.append(
            f"| {lab} | {n} | {late:+.1f} | {df:+.0f} | {late - df:+.1f} |"
        )
    return out


def text(
    folder: Path,
    rows: dict[int, list[Draw]],
    plateau: list[tuple[str, float, float, float, int]] | None = None,
    env: dict[str, object] | None = None,
    life: dict[str, object] | None = None,
) -> str:
    """Return the report's markdown."""
    build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
    btable, band_of, depth = band_table(folder)
    with (folder / "bands.csv").open(encoding="utf-8", newline="") as fh:
        bands_rows = list(csv.DictReader(fh))
    spread = max(float(b["band"]) for b in bands_rows) / min(
        float(b["band"]) for b in bands_rows
    )
    reused = build.get("reused", {})
    extra = RECORD_SYMBOLS * 8 * 0.0025 / 0.99
    lines = [
        "# RateSync lock time under a clock-rate offset",
        "",
        f"Commit `{build['commit'][:12]}`, {build['arch']}, "
        f"{build['started']} to {build['ended']}, {build['workers']} workers "
        "at nice 10. Random data only; unchanging symbols are an open limit. "
        "No limit is stated or implied: this is a characterization.",
        "",
        "**What a lock time is.** The loop settles on an EYE, a whole symbol "
        "(`k`, the one its error is nearest at the end of the record), and "
        "the draw is scored with `k` taken off the whole record: the lock "
        "time is the last output of the 1/bn-centered smoothed error outside "
        "the band `b` of that eye, plus one, counted from the first input "
        "sample (acquisition rows include the attempt), on a record of "
        "12/bn = 2400 outputs; later than 10/bn is censored. A draw whose "
        "tail is farther than `b` from its eye is unresolved (a hang-up, or "
        "a loop that never pulled in), never rounded in. Counted, never "
        "dropped: settled, censored, unresolved, record limit.",
        "",
        "**Slips are normal start-up behavior** and are reported for "
        "information, not as failed draws: a slip is `k != 0`, eye 0 being "
        "the one the start offset in [-0.5, 0.5) is measured from. Only a "
        "slip AFTER a draw has settled would be a finding: the first dwell "
        f"is {DWELL} outputs (1/bn) within `b` of one eye, and a draw whose "
        "final eye is not that one slipped after settling.",
        "",
        "**Start offset** is the error of the loop's first output, on a "
        "64-point grid one symbol wide (4 points of 1/4 for the RRC): a grid "
        "and not continuous. The grid index is NOT the offset. Rectangle: "
        "`-3/128 + o/64 - pad/8` for grid point 8 pad + o (pad moves the "
        "stream a sample, 1/8 symbol, the other way), wrapped to [-0.5, "
        "0.5); RRC: +0.4978, +0.2478, -0.0022, -0.2522 for tau 0, 1/4, 1/2, "
        "3/4, so tau 0 starts at the hang-up point and tau 1/2 on the eye. "
        "Both measured by the C program's development modes "
        "(`--rect-start`, `--rrc-start`) after the run: the draws were run "
        "and counted by grid point, and only this report's labels changed. "
        "That is why every rrc-deriv-clean draw at tau 0 settles one symbol "
        "away (it starts at +0.4978): a start at the hang-up point, not a "
        "slip of a loop started on the eye. The derivative's pair check "
        "holds at +-1250 ppm only; it does not pull in at +-2500 ppm "
        "(df 0.5 bn).",
        "",
        "**What is verified.** The false-late rate of each band is verified "
        "at df 0, eye start only (S2 below): its records start at the eye, "
        "locked. A start from the draws' grid with a rate offset measures "
        "slips and hang-ups, not the band's width.",
        "",
        "**The two RRC rows' draws are NOT independent.** Their data is one "
        "15-bit sequence (32,767 symbols, cyclic), and a draw is a window of "
        f"{RRC_WINDOW} consecutive symbols of it, starting at symbol "
        "`1 + (seed mod 32766)`, seed `2e9 + 3 (10,000 row + k)`. Two draws "
        "overlap when their starts are closer than the window, and then "
        "share that stretch of data symbol for symbol. "
        + " ".join(overlap_sentence(r, build["draws_rrc"]) for r in (56, 57))
        + " Every interval assumes independent draws, so those two rows "
        "carry counts and empirical figures only: no order-statistic, "
        "Clopper-Pearson or Wilson interval is given for them, and none "
        "would be valid as stated.",
        "",
        "## Bands and their check",
        "",
        f"A band is `max(S1 maximum, 0.001)` for every setting, its source "
        f"printed. The first counted run (`{reused.get('from', 'n/a')}`, "
        f"commit `{str(reused.get('commit', ''))[:12]}`) took 5 rms for a "
        "noiseless setting and stopped at S2 (rect-deriv-clean, 2 exits in "
        "50,000): noiseless derivative records wander more than 5 rms "
        "predicts. Its steady and S1 files are this run's, proved the same "
        f"bytes (sha256 `{str(reused.get('band_s1_sha256', ''))[:16]}`, and "
        f"{reused.get('rerun_records_per_setting', 'n/a')} records per "
        "setting re-run byte for byte). S2 is fresh. A setting whose S2 "
        "failed (more than 1 exit in 50,000) carries its measured exit "
        "count and the Clopper-Pearson 95% upper bound as its false-late "
        "rate; its rows are marked † and its survival is read no deeper "
        "than ten times that bound.",
        "",
        *btable,
        "",
        "The two RRC settings' S1 and S2 records draw their data from the "
        "same one 15-bit sequence, their seeds 3 apart (a record is 4,860 "
        "symbols long, so neighbours share almost all of it): their exit "
        "counts, including the S2 failure of rrc-gardner-clean, come from "
        "overlapping data, not independent records, and no interval is "
        "claimed for them.",
        "",
        "## Lock time by row",
        "",
        "**Lock times are measured to each setting's own band: "
        + ", ".join(
            f"{b['setting']} to {float(b['band']):.4g} symbol"
            for b in bands_rows
        )
        + f". The tolerances differ by up to {spread:.0f}x, so no row is "
        "a comparison of one detector with another.** "
        "A lock time of 100 symbols (0.50/bn) is the centered window's "
        "unscored edge (W/2), not a measured settle: a draw with no exit "
        "settled by the first scored output. The median leads; its "
        "interval and the quantile ranks are distribution-free. The mean "
        "is not given where anything did not settle. Everything that did "
        "not settle is counted, none dropped; a maximum is never a bound. "
        "Rows of a setting whose band failed S2 are marked †.",
        "",
        *table(rows, band_of, depth),
        "",
        "![acquisition off](survival_acq_off.png)",
        "",
        "![acquisition on](survival_acq_on.png)",
        "",
        "![start offset](start_offset.png)",
        "",
        "## Slips (information)",
        "",
        "Among the SETTLED draws of each row. The first column of counts is "
        "the net slips (`k != 0`) with a Wilson 95% interval; 'before the "
        "first dwell' is slips during pull-in; 'AFTER the first dwell' is "
        "the finding category.",
        "",
        *slip_table(rows, band_of),
        "",
        "Net slips by start octant of the start offset (settled draws, rows "
        "pooled per setting):",
        "",
        *octant_table(rows, band_of),
        "",
        "## Draws that start inside the band",
        "",
        "A draw whose start offset is already within `b` of eye 0 may never "
        "exit, so its lock time is not a time to settle. The 4 dB bands are "
        "wide (S1 maxima against a start uniform on [-0.5, 0.5)), so the "
        "lock time of the draws that start OUTSIDE `b` is given as its own "
        "(labelled) figure:",
        "",
        *inside_table(rows, band_of),
        "",
        "## Acquisition-on rows",
        "",
        "The output index of the handoff to closed-loop tracking, from the "
        "first input sample, and the record limit: the stimulus' output "
        f"buffer has {SLACK:.0f} samples of slack; a draw of "
        f"{RECORD_SYMBOLS} symbols at -0.5 bn uses {extra:.1f}. A draw that "
        "would pass it is not run and is counted as 'record limit'.",
        "",
        *acquisition_table(rows),
        "",
    ]
    if env and plateau:
        lines += [
            "## Loop filter output",
            "",
            "The loop filter output (proportional + integral), `loop.ctrl / "
            "term_rate`, in ppm of the symbol rate, at each emitted symbol, "
            f"for the {env['same_draws']} rectangle draws re-run by "  # type: ignore[index]
            "`envelope.py`: the SAME draws (seeds, code path), proved the "
            "same because every re-run draw line equals `draws.csv` byte "
            "for byte. The line is the mean over all draws at that output, "
            "the band the minimum and maximum: **the extremes of "
            f"{DRAWS_PER_ROW} draws, which widen with n and are not "
            "bounds.** The plateau of the output equals the clock offset "
            "(chain-dotted line): once the loop has settled, its integrator "
            "carries the rate offset. At |df| >= 0.25 bn the dashed line is "
            "the mean over the settled draws and the dotted line over every "
            "other draw (censored or unresolved), so a mean that hides two "
            "populations (slipped against not, a derivative that never "
            "pulls in) shows. A mean of a single realization per draw is "
            "not the loop's response to anything but its own start.",
            "",
            "![loop filter output, acquisition off]"
            "(loop_filter_output_acq_off.png)",
            "",
            "![loop filter output, acquisition on]"
            "(loop_filter_output_acq_on.png)",
            "",
            "The same draws' per-symbol extremes, full scale (the data "
            "pattern and, at 4 dB, the noise scatter the output over tens "
            "of thousands of ppm; the means above are a few thousand):",
            "",
            "![extremes, acquisition off](loop_filter_extremes_acq_off.png)",
            "",
            "![extremes, acquisition on](loop_filter_extremes_acq_on.png)",
            "",
            "Plateau check: the mean of the loop filter output over the last "
            "400 outputs against the clock offset, per row (4 dB rows carry "
            "the noise's own scatter; the mean of a diverged draw is "
            "included).",
            "",
            *plateau_table(plateau),
            "",
        ]
    if life:
        lines += [
            "## Lifecycle: fallbacks and false lock",
            "",
            "Per acquisition-on row (the lifecycle only falls back there), "
            f"from the same {life['same_draws']} draws re-run by "  # type: ignore[index]
            "`envelope.py --lifecycle` and proved equal to `draws.csv` byte "
            "for byte. A fallback is the loop leaving TRACKING for "
            "ACQUIRING and handing off again. A false lock is the lock "
            "flag up at the end of the record on a draw that did not "
            "settle: a finding about the lock detector, not about the "
            "draws' timing.",
            "",
            *lifecycle_table(life),
            "",
        ]
    lines += reproduce_section(folder, build)
    return "\n".join(lines)


def report(folder: Path) -> int:
    """Check a folder and write its report; 2 when it can't be made."""
    bad = check(folder)
    if bad:
        print(f"{folder}: the saved records don't agree, no report")
        for b in bad[:20]:
            print(f"  {b}")
        return 2
    out = folder / "report"
    try:
        out.mkdir()
    except FileExistsError:
        print(f"{out} exists: a report is never written over")
        return 2
    rows = load(folder)
    _, band_of, _ = band_table(folder)
    figures(out, rows, band_of)
    env = load_envelope(folder)
    plateau = envelope_figures(out, env) if env else []
    (out / "report.md").write_text(
        text(folder, rows, plateau, env, load_lifecycle(folder)),
        encoding="utf-8",
    )
    print(out / "report.md")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("usage: report.py <sweep folder>")
        sys.exit(2)
    sys.exit(report(Path(sys.argv[1]).resolve()))

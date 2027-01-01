"""Plot what ``ccsds415`` captured: one figure per carrier.

Usage::

    python3 plot.py OUT_DIR [--save]

Reads every ``OUT_DIR/*.tlm`` with its ``*.tlm-meta`` sidecar and plots, per
carrier:

- how it locks: the receiver's steps, each loop's lock, and the moment all of
  them hold, which ``make run`` prints as "Locked after";
- the Doppler it measures against the true one, a straight line, and the
  difference;
- the recovered symbols from the lock on;
- the signal's strength as the receiver measures it, against the true one and
  the weakest it is designed for.

The capture holds more readings than these: its sidecar lists them.

It only plots. It needs numpy and matplotlib, not the doppler wheel, which
an RPM consumer does not have. The format is read from the sidecar, never
restated here: the record layout is the sidecar's ``dtype`` (the 16-byte
``dp_tlm_rec_t`` of ``doppler/dp_tlm/dp_tlm_core.h``), the probe names are
its ``probes`` table, and a record's time is ``n / fs`` with ``fs`` the
sidecar's sample clock.

The sidecar is written when a carrier's run ends, with the number of records.
A run that was killed leaves none, or an earlier run's beside its own records,
or the start of one: none of them is plotted.

With ``--save``, or where there is no display, it writes ``<capture>.png``
beside each capture and shows nothing.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import TYPE_CHECKING

import numpy as np

if TYPE_CHECKING:
    from matplotlib.figure import Figure

BLUE, PALE, ORANGE, GRAY = "#2a78d6", "#a9c8ee", "#d9541e", "#6b6b6b"
STYLE = {
    "axes.spines.top": False,
    "axes.spines.right": False,
    "axes.edgecolor": "#a0a0a0",
    "axes.titlelocation": "left",
    "axes.titleweight": "bold",
    "axes.grid": True,
    "axes.axisbelow": True,
    "grid.color": "#ececec",
    "legend.frameon": False,
}
THIN = 0.6  # line width of a trace with many points
AVERAGE_S = 0.5  # the strength's bold line

STEPS = ("search", "refine", "track")  # rx.state is 0, 1 or 2
LOCKS = {
    "code": "rx.code.locked",
    "carrier": "rx.car.locked",
    "symbol phase": "rx.sym.locked",
    "symbol timing": "rx.demod.sync.locked",
}


def complete(path: Path) -> bool:
    """Whether a capture has a sidecar, and as many records as it says."""
    sidecar = Path(f"{path}-meta")
    if not sidecar.exists():
        return False
    try:
        meta = json.loads(sidecar.read_text(encoding="utf-8"))
    except ValueError:  # cut short: not JSON, or half a UTF-8 character
        return False
    size = np.dtype([(name, fmt) for name, fmt in meta["dtype"]]).itemsize
    return path.stat().st_size == meta["records"] * size


def load(path: Path) -> tuple[dict[str, np.ndarray], dict]:
    """A capture's records, split by probe name: ``{name: records}``."""
    meta = json.loads(Path(f"{path}-meta").read_text(encoding="utf-8"))
    dtype = np.dtype([(name, fmt) for name, fmt in meta["dtype"]])
    recs = np.fromfile(path, dtype=dtype)
    by_name = {
        name: recs[recs["probe"] == pid]
        for name, pid in meta["probes"].items()
    }
    return by_name, meta


def spans(t: np.ndarray, on: np.ndarray, end: float) -> list:
    """``(start, length)`` of every stretch of time in which ``on`` holds."""
    edges = np.flatnonzero(np.diff(np.r_[0, on.astype(int), 0]))
    t = np.r_[t, end]
    return [(t[a], t[b] - t[a]) for a, b in edges.reshape(-1, 2)]


def figure(path: Path) -> Figure:
    """One carrier's figure."""
    import matplotlib.pyplot as plt

    p, meta = load(path)
    fs = float(meta["fs"])

    def once(name: str) -> float:
        """A reading the program records once; NaN when it never did."""
        value = p[f"app.{name}"]["value"]
        return float(value[0]) if value.size else float("nan")

    def t(name: str) -> np.ndarray:
        """A reading's times, in seconds since the signal arrived."""
        return p[name]["n"] / fs - once("arrival_s")

    def v(name: str) -> np.ndarray:
        return p[name]["value"]

    end, lock = t("rx.state")[-1], once("lock_s")
    locked = not np.isnan(lock)
    plt.rcParams.update(STYLE)
    fig = plt.figure(figsize=(12, 8.5), constrained_layout=True)
    grid = fig.add_gridspec(2, 1)
    top = grid[0].subgridspec(2, 2, height_ratios=(3, 1))
    low = grid[1].subgridspec(1, 2)
    fig.suptitle(
        f"CCSDS 415 receiver at {path.stem.split('-')[-1][:-3]} GHz:  "
        + (f"locked after {lock:.2f} s" if locked else "never locked"),
        fontsize=15,
    )
    since = "time since the signal arrived (s)"

    a = fig.add_subplot(top[:, 0])
    rows = {
        name: spans(t("rx.state"), v("rx.state") == k, end)
        for k, name in enumerate(STEPS)
    }
    rows |= {k: spans(t(q), v(q) > 0, end) for k, q in LOCKS.items()}
    for y, (name, s) in enumerate(rows.items()):
        a.broken_barh(s, (y - 0.3, 0.6), color=BLUE if name in LOCKS else GRAY)
    a.set_yticks(range(len(rows)))
    a.set_yticklabels([k + " locked" * (k in LOCKS) for k in rows])
    a.invert_yaxis()
    a.set_xlim(0, min(1.5 * lock, end) if locked else end)
    if locked:
        a.axvline(lock, color=ORANGE, lw=2, label="all locked, and settled")
        a.legend(loc="lower left")
    a.grid(visible=False, axis="y")
    a.set_title("How it locks")
    a.set_xlabel(since)

    # The true Doppler is y = m x + b, x from the scene's first sample on.
    a, b = fig.add_subplot(top[0, 1]), fig.add_subplot(top[1, 1])
    x = t("rx.car.freq")
    true = once("doppler_start_hz") + once("doppler_rate_hz_s") * (
        x + once("arrival_s")
    )
    measured = v("rx.car.freq") * fs
    a.plot(x, measured, BLUE, lw=3, label="measured")
    a.plot(x, true, ORANGE, lw=1.5, ls="--", label="true")
    a.set_xlim(0, end)
    a.tick_params(labelbottom=False)
    a.set_title("Doppler")
    a.set_ylabel("Hz")
    a.legend()
    b.plot(x, measured - true, BLUE, lw=THIN)
    b.set_xlim(0, end)
    b.set_ylim(-2, 2)
    b.set_ylabel("error (Hz)")
    b.set_xlabel(since)

    a = fig.add_subplot(low[0])
    on = t("rx.demod.sym.i") >= (lock if locked else end)
    i, q = v("rx.demod.sym.i")[on], v("rx.demod.sym.q")[on]
    a.plot(i, q, ".", color=BLUE, ms=3, alpha=0.2, mew=0)
    a.axvline(0, color=GRAY, lw=1)
    a.set_aspect("equal")
    a.set(xlim=(-2, 2), ylim=(-1.25, 1.25))
    a.set_title("Symbols, once locked: the side is the bit")
    a.set_xlabel("I")
    a.set_ylabel("Q")

    a = fig.add_subplot(low[1])
    x = t("rx.cn0")
    esn0 = v("rx.cn0") - 10 * np.log10(once("symbol_rate"))
    a.plot(x, esn0, PALE, lw=THIN)
    n = int(np.searchsorted(x, x[0] + AVERAGE_S)) if x.size else 0
    if 0 < n < x.size:
        mean = np.convolve(esn0, np.ones(n) / n, "valid")
        a.plot(x[n - 1 :], mean, BLUE, lw=3, label=f"measured, {AVERAGE_S} s")
    a.axhline(once("esn0_db"), color=ORANGE, lw=1.5, ls="--", label="true")
    weakest = once("weakest_esn0_db")
    a.axhline(weakest, color=GRAY, ls=":", label="weakest by design")
    a.set_xlim(0, end)
    a.set_ylim(min(0, once("esn0_db") - 3), max(once("esn0_db"), weakest) + 5)
    a.set_title("Signal strength")
    a.set_ylabel("Es/N0 (dB)")
    a.set_xlabel(since)
    a.legend(loc="upper center", ncol=3)
    return fig


def main(argv: list[str]) -> int:
    args = [a for a in argv if not a.startswith("--")]
    save = "--save" in argv
    if len(args) != 1:
        print(__doc__)
        return 2
    import matplotlib

    if save:
        matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    # With no display there is no window to show: write the files instead.
    shown = not save and plt.get_backend().lower() != "agg"
    captures = sorted(Path(args[0]).glob("*.tlm"))
    if not captures:
        print(f"no captures in {args[0]}: run `make run` first")
        return 1
    for path in captures:
        if not complete(path):
            print(
                f"{path} is incomplete, the run was stopped before its end: "
                "run `make run` again"
            )
            return 1
    for path in captures:
        fig = figure(path)
        if not shown:
            fig.savefig(path.with_suffix(".png"), dpi=100)
    names = ", ".join(p.with_suffix(".png").name for p in captures)
    if shown:
        print(f"Showing {len(captures)} plots, one a carrier")
        plt.show()
    else:
        print(f"Plots in {args[0]}: {names}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

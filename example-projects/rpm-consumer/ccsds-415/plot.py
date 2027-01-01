"""Plot what ``ccsds415`` captured: one figure per carrier.

Usage::

    python3 plot.py OUT_DIR [--save]

Reads every ``OUT_DIR/*.tlm`` with its ``*.tlm-meta`` sidecar and plots, per
carrier:

- how it locks: the receiver's steps, and the five locks it reports;
- the Doppler it measures (``rx.car.freq``), and the one the signal really has
  (a straight line, from ``app.doppler_start_hz`` and ``_rate_hz_s``);
- the recovered symbols from the lock on (``rx.demod.sym.i``, ``.q``);
- the signal's strength as the receiver measures it (``rx.cn0``).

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

BLUE, ORANGE, GRAY = "#2a78d6", "#eb6834", "#6b6b6b"
STYLE = {
    "axes.spines.top": False,
    "axes.spines.right": False,
    "axes.titlelocation": "left",
    "axes.titleweight": "bold",
}

SYMBOL_RATE = 3000.0  # DP_CCSDS_415_SYM_TEST, which the example runs at
WEAKEST_DB = 4.0  # DP_CCSDS_415_FLOOR_ESN0_DB, which it is designed for

STEPS = ("Search", "Refine", "Track")  # rx.state is 0, 1 or 2
LOCKS = {
    "Code locked": "rx.code.locked",
    "Carrier locked": "rx.car.locked",
    "Symbol timing locked": "rx.demod.sync.locked",
    "Symbol carrier locked": "rx.demod.car.locked",
    "Symbols locked": "rx.sym.locked",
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

    def t(name: str) -> np.ndarray:
        return p[name]["n"] / fs

    def v(name: str) -> np.ndarray:
        return p[name]["value"]

    end = t("rx.state")[-1]
    plt.rcParams.update(STYLE)
    fig, ax = plt.subplots(2, 2, figsize=(12, 8.5), constrained_layout=True)
    fig.suptitle(f"CCSDS 415 receiver, {path.stem.split('-')[-1]}")

    a = ax[0, 0]
    steps = {
        name: spans(t("rx.state"), v("rx.state") == k, end)
        for k, name in enumerate(STEPS)
    }
    locks = {k: spans(t(q), v(q) > 0, end) for k, q in LOCKS.items()}
    for y, (name, s) in enumerate({**steps, **locks}.items()):
        a.broken_barh(s, (y - 0.3, 0.6), color=BLUE if name in locks else GRAY)
    a.set_yticks(range(len(steps | locks)))
    a.set_yticklabels([*steps, *locks])
    a.invert_yaxis()
    # The first second or so, where it happens; all of it when one is missing.
    last = max(s[0][0] if s else end for s in locks.values())
    a.set_xlim(0, min(2 * last, end))
    a.set_title("How does it lock?")
    a.set_xlabel("time (s)")

    a = ax[0, 1]
    a.plot(
        t("rx.car.freq"), v("rx.car.freq") * fs, BLUE, lw=3, label="measured"
    )
    # The true one: y = m x + b.
    m, b = v("app.doppler_rate_hz_s")[0], v("app.doppler_start_hz")[0]
    x = np.array([0, end])
    a.plot(x, m * x + b, ORANGE, ls="--", label="true")
    a.set_title("Does it follow the Doppler?")
    a.set_xlabel("time (s)")
    a.set_ylabel("Doppler (Hz)")
    a.legend(frameon=False)

    a = ax[1, 0]
    on = v("rx.sym.locked") > 0
    i, q = v("rx.demod.sym.i")[on], v("rx.demod.sym.q")[on]
    a.plot(i, q, ".", color=BLUE, ms=2, alpha=0.25)
    a.axvline(0, color=GRAY, ls="--")
    top = a.get_xaxis_transform()
    a.text(0, 1, " bit decided here", color=GRAY, va="top", transform=top)
    a.set_aspect("equal", adjustable="datalim")
    a.set_title("Are the symbols clean?")
    a.set_xlabel("I")
    a.set_ylabel("Q")

    a = ax[1, 1]
    esn0_db = v("rx.cn0") - 10 * np.log10(SYMBOL_RATE)
    a.plot(t("rx.cn0"), esn0_db, BLUE, lw=1, label="measured")
    a.axhline(
        WEAKEST_DB, color=GRAY, ls="--", label="weakest it is designed for"
    )
    a.set_ylim(bottom=0)
    a.set_title("How strong is the signal?")
    a.set_xlabel("time (s)")
    a.set_ylabel("Es/N0 (dB)")
    a.legend(frameon=False, loc="lower right")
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

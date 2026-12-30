"""Plot what ``ccsds415`` captured: one figure per carrier.

Usage::

    python3 plot.py OUT_DIR [--save]

Reads every ``OUT_DIR/*.tlm`` with its ``*.tlm-meta`` sidecar and plots, per
carrier:

- the lifecycle and the lock flags (``rx.state``, ``rx.car.locked``,
  ``rx.code.locked``, ``rx.sym.locked``);
- the Doppler the tracking chain was built from (``rx.handover_hz``) and the
  carrier loop's frequency memory (``rx.car.freq``, as the receiver reports
  it);
- the loop discriminators (``rx.car.e``, ``rx.code.e``, ``rx.demod.car.e``,
  ``rx.demod.sync.e``);
- the recovered symbols, I against Q (``rx.demod.sym.i``, ``.q``);
- each chunk's processing time per sample (``app.proc_ns``) against the
  sample period.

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

FLAG_STEP = 1.1  # a flag is 0 or 1: each is drawn clear of the one below
THIN = 0.6  # line width of a trace with many points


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


def figure(path: Path) -> Figure:
    """One carrier's figure."""
    import matplotlib.pyplot as plt

    p, meta = load(path)
    fs = float(meta["fs"])

    def t(name: str) -> np.ndarray:
        return p[name]["n"] / fs

    def v(name: str) -> np.ndarray:
        return p[name]["value"]

    fig, ax = plt.subplots(3, 2, figsize=(12, 10))
    fig.suptitle(path.stem)

    a = ax[0, 0]
    a.step(t("rx.state"), v("rx.state"), where="post", label="state")
    for k, name in enumerate(
        ("rx.car.locked", "rx.code.locked", "rx.sym.locked")
    ):
        a.step(
            t(name),
            v(name) + FLAG_STEP * (k + 1),
            where="post",
            label=name.removeprefix("rx."),
        )
    a.set_title("lifecycle and lock flags (offset for clarity)")
    a.set_xlabel("time (s)")
    a.legend(loc="lower right", fontsize="small")

    a = ax[0, 1]
    a.plot(t("rx.handover_hz"), v("rx.handover_hz"), ".", label="hand-over")
    a.set_title("Doppler the chain was built from (Hz)")
    a.set_xlabel("time (s)")
    b = a.twinx()
    b.plot(t("rx.car.freq"), v("rx.car.freq"), "C1", lw=THIN)
    b.set_ylabel("rx.car.freq (as reported)", color="C1")

    a = ax[1, 0]
    for name in ("rx.car.e", "rx.code.e"):
        a.plot(t(name), v(name), lw=THIN, label=name)
    a.set_title("chip-domain loop discriminators")
    a.set_xlabel("time (s)")
    a.legend(fontsize="small")

    a = ax[1, 1]
    for name in ("rx.demod.car.e", "rx.demod.sync.e"):
        a.plot(t(name), v(name), lw=THIN, label=name)
    a.set_title("symbol-domain loop discriminators")
    a.set_xlabel("time (s)")
    a.legend(fontsize="small")

    a = ax[2, 0]
    a.plot(v("rx.demod.sym.i"), v("rx.demod.sym.q"), ".", ms=1, alpha=0.3)
    a.set_title("recovered symbols")
    a.set_xlabel("I")
    a.set_ylabel("Q")
    a.set_aspect("equal", adjustable="datalim")

    a = ax[2, 1]
    a.plot(
        t("app.proc_ns"),
        v("app.proc_ns"),
        lw=THIN,
        label="processing time per sample",
    )
    a.axhline(1e9 / fs, color="C3", ls="--", label="sample period")
    a.set_yscale("log")
    a.set_title("cost per chunk (ns)")
    a.set_xlabel("time (s)")
    a.legend(fontsize="small")

    fig.tight_layout()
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

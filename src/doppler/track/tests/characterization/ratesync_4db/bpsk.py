"""The simple case, step by step: wfmgen's `bpsk`, no clock error.

A few short runs of `RateSync` that show what the loop does, symbol by
symbol, from its own telemetry. Nothing here has a limit, and nothing here
is in the 300 signals' result.

The signal is `Synth(type="bpsk")`: rectangular, 8 samples a symbol, its
edges on samples, clean or with wfmgen's own noise at Es/N0 4 dB. Each
detector runs on the same samples, at the main test's settings (m 8, bn
0.005). The loop is started `START` of a symbol late (`RateSync.seed`), not
from the estimator, so the plots show it pull in.
"""

from __future__ import annotations

import csv
from typing import TYPE_CHECKING

import numpy as np

from doppler.examples.ratesync_ted_demo import PROBES, SPS, recover
from doppler.wfm import Synth

if TYPE_CHECKING:
    from pathlib import Path

NSYM = 1200
#: How late the loop starts, in symbols.
START = 0.1
#: Symbol 0's center: it is held on samples 0 to 7.
EYE = (SPS - 1) / 2
#: (Es/N0 in dB, seed); 100 is wfmgen's "no noise".
SIGNALS = ((100.0, 401), (4.0, 401), (4.0, 402))
DETECTORS = ("derivative", "gardner")


def signal(esn0_db: float, seed: int) -> np.ndarray:
    """Return one signal's samples, from wfmgen's generator."""
    return np.asarray(
        Synth(
            type="bpsk", snr=esn0_db, snr_mode="esno", seed=seed, sps=SPS
        ).steps(NSYM * SPS)
    )


def loop(x: np.ndarray, detector: str) -> dict[str, np.ndarray]:
    """Run the loop over a signal; one value a symbol of each probe.

    The loop and its telemetry are the gallery example's `recover()`, which
    has the main test's settings and refuses telemetry that isn't one record
    a symbol. `soft` is the recovered symbol's real part, which the probes
    don't have.
    """
    y, probes, _ = recover(x, detector, start=EYE + START * SPS)
    return {"soft": y.real, **probes}


def write(folder: Path) -> None:
    """Make the runs and write `bpsk_loop.csv` and `bpsk_input.csv`."""
    with (folder / "bpsk_loop.csv").open("w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["esn0_db", "seed", "detector", "symbol", "soft", *PROBES])
        for esn0_db, seed in SIGNALS:
            x = signal(esn0_db, seed)
            for det in DETECTORS:
                got = loop(x, det)
                for k, row in enumerate(zip(*got.values())):
                    w.writerow(
                        [esn0_db, seed, det, k, *(f"{v:.6g}" for v in row)]
                    )
    with (folder / "bpsk_input.csv").open("w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["esn0_db", "seed", "sample", "re", "im"])
        for esn0_db, seed in SIGNALS:
            for i, v in enumerate(signal(esn0_db, seed)[: 12 * SPS]):
                w.writerow(
                    [esn0_db, seed, i, f"{v.real:.6g}", f"{v.imag:.6g}"]
                )

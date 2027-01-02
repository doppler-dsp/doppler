"""mpsk_lock_noise_demo.py — the M-PSK carrier lock statistic on noise alone.

`MpskReceiver`'s carrier lock statistic is ``Re((z/|z|)^M)``: the M-th power
of a limited sample, smoothed by an EMA. With no carrier the phase is
uniform, so the statistic has mean 0 and the same variance at every M,
``sigma_H0 = sqrt(alpha / (2 (2 - alpha)))`` for the EMA's ``alpha``. That
is what lets one threshold be one false-alarm probability at every order:
the receiver derives ``lock_thresh`` from it (0.4999 at ``Pfa = 5e-6`` per
look), and the ``locked`` flag also needs a verify count of consecutive
looks above it.

This measures both on complex Gaussian noise, with the receiver's own
telemetry probes (``rx.lock``, ``rx.car.locked``) and its defaults at
4 samples per symbol:

  * **The statistic.** 200 trials of 4,000 symbols at each of M = 2, 4, 8:
    its mean, its spread against ``sigma_H0``, the largest value seen, and
    how many trials ever read above ``lock_thresh``. Single looks over the
    threshold are expected: 760,000 looks at 5e-6 each.
  * **The flag.** 100 runs of 20,000 symbols at each M: how many ever
    declared ``locked``, and the highest statistic seen.

It asserts the mean is zero, the spread is ``sigma_H0`` within 1.5%, and the
flag never goes high on noise. The numbers it prints are the ones the
M-PSK receiver's gallery page quotes.

Run:  python -m doppler.examples.mpsk_lock_noise_demo
"""

from __future__ import annotations

import numpy as np

from doppler.telemetry import MemoryCapture, Telemetry
from doppler.track import MpskReceiver
from doppler.wfm import SampleClock

SPS = 4
BLOCK = 4096
#: Symbols left out at the start, while the EMA fills from zero.
SKIP = 200
#: The carrier lock EMA's coefficient: DP_CARRIER_NDA_LOCK_ALPHA in
#: carrier_nda_core.h, which is det_ema_alpha(0.0, 15.9) = 0.0501 rounded.
#: The constant has no Python binding, so it is restated here; the
#: spread assert fails if the C value moves.
ALPHA = 0.05
SIGMA_H0 = np.sqrt(ALPHA / (2.0 * (2.0 - ALPHA)))


def lock_series(m: int, nsym: int, seed: int):
    """The receiver's per-symbol lock statistic and locked flag on noise."""
    rng = np.random.default_rng(seed)
    n = nsym * SPS
    x = (rng.standard_normal(n) + 1j * rng.standard_normal(n)) / np.sqrt(2)
    x = x.astype(np.complex64)
    rx = MpskReceiver(m=m, sps=SPS)
    tlm = Telemetry()
    rx.set_telemetry(tlm, "rx", 1)  # every symbol; the flag, its changes
    with MemoryCapture(tlm, BLOCK, SampleClock(1.0)) as cap:
        for i in range(0, n, BLOCK):
            tlm.set_now(i)
            rx.steps(x[i : i + BLOCK])
    s = cap.read_dict(index=True)
    return s["rx.lock"][1][SKIP:], s["rx.car.locked"][1], rx.lock_thresh


def main() -> None:
    print(f"sigma_H0 = {SIGMA_H0:.4f} (alpha = {ALPHA})")
    print("noise only, 200 trials x 4000 symbols:")
    print("  M  mean    sigma   max     over lock_thresh")
    for m in (2, 4, 8):
        vals, over = [], 0
        for t in range(200):
            lk, _, thr = lock_series(m, 4000, 1000 * m + t)
            vals.append(lk)
            over += int(lk.max() > thr)
        v = np.concatenate(vals)
        print(
            f"  {m}  {v.mean():+.3f}  {v.std():.4f}  {v.max():+.3f}  "
            f"{over}/200 (lock_thresh {thr:.4f})"
        )
        assert abs(v.mean()) < 0.01, f"M={m}: noise mean {v.mean():+.4f}"
        # 1.5% is three times the estimate's own sampling error (760,000
        # looks, about 19,500 independent at N_eff = 39): a 5% change in
        # the EMA's alpha moves sigma 2.5% and fails here.
        assert abs(v.std() / SIGMA_H0 - 1) < 0.015, (
            f"M={m}: noise sigma {v.std():.4f} against {SIGMA_H0:.4f}"
        )

    print("noise only, 100 runs x 20000 symbols:")
    for m in (2, 4, 8):
        went, peak = 0, -1.0
        for t in range(100):
            lk, locked, _ = lock_series(m, 20000, 50000 + 1000 * m + t)
            went += int(locked.max() > 0)
            peak = max(peak, float(lk.max()))
        print(f"  M={m}: locked {went}/100, peak lock {peak:.3f}")
        assert went == 0, f"M={m}: declared lock on noise {went}/100 times"


if __name__ == "__main__":
    main()

"""The aggregator's rules, on a hand-written record set (reviewer item 1).

The 400-record provisional sweep exercised none of the undelivered-bit
paths: no no_output frame, no partially mapped frame, no never-synced trial.
This fixture holds one of each and asserts the exact headline, so dropping
the (n_payload_bits - n_mapped) term, the no_output branch or the NaN path
turns it red.
"""

from __future__ import annotations

import importlib.util
import math
import os
import sys
import tempfile
from statistics import NormalDist

import pytest

from doppler.tests._repo import repo_root

_SCRIPT = (
    repo_root()
    / "native"
    / "validation"
    / "lock_trials"
    / "summarize_payload_ber.py"
)
_spec = importlib.util.spec_from_file_location(
    "summarize_payload_ber", _SCRIPT
)
assert _spec is not None and _spec.loader is not None
spb = importlib.util.module_from_spec(_spec)
sys.modules["summarize_payload_ber"] = spb
_spec.loader.exec_module(spb)

HDR = (
    "frame,t_start_s,scored,reason,n_payload_bits,n_errors,n_err_complement,"
    "longest_error_run,floor_n_mapped_pb,sync_flag_frac,lag_frame,lag_flag,"
    "n_mapped,n_first_bits,n_first_errors,n_first_mapped,octets,period_len,"
    "n_acq_bits,n_acq_errors,n_acq_mapped,n_slips,slip_net,gap_drift\n"
)


def meta(seed: int, db: int, t_sync: str, has_lag: int) -> str:
    return (
        f'# harness=H build=B host=x argv="a b" fc_ghz=2.2 esn0_db={db}.0 '
        f"seed={seed} t0_s=1.333333 secs=5.0 lag_lock=0 has_lag={has_lag} "
        f"t_sync_s={t_sync}\n"
    )


def row(
    k: int,
    reason: str,
    ne: int,
    nc: int,
    nm: int,
    first: tuple[int, int, int] = (0, 0, 0),
    acq: tuple[int, int, int] = (0, 0, 0),
    slips: int = 0,
    drift: float = 0.0,
) -> str:
    """One frame; `first` and `acq` are (bits, errors, mapped) of its first
    N and of its acquisition sequence, `slips` its strobe trace's slips."""
    scored = int(reason == "scored")
    fb, fe, fm = first
    ab, ae, am = acq
    return (
        f"{k},0,{scored},{reason},725,{ne},{nc},0,1.0,1,0,0,{nm},"
        f"{fb},{fe},{fm},68,1144,{ab},{ae},{am},{slips},{slips},{drift}\n"
    )


# seed 1: upright. One clean scored frame; one scored frame with 25
#   unmapped symbols and 10 delivered errors; one no_output frame.
#   errors = 0 + (10 + 25) + 725 = 760 of 2175 bits.
# seed 2: never synced. Two no_output frames, all 1450 bits errors.
# seed 3: inverted. One scored frame, 700 errors (25 complemented).
# seed 4: ambiguous, BER 0.4 on delivered bits; must stay out of `inv`.
TRIALS = {
    1: (
        meta(1, 4, "0.5", 1),
        [
            row(0, "pre-T0", 3, 722, 725),
            row(4, "scored", 0, 725, 725, (59, 0, 59), (128, 1, 128), 0, 0.3),
            row(5, "scored", 10, 690, 700, (59, 8, 50), (128, 2, 120), 2),
            row(6, "no_output", 0, 0, 0, (59, 0, 0), (128, 0, 0)),
            row(7, "truncated", 0, 0, 0),
        ],
    ),
    2: (
        meta(2, 4, "-nan", 0),
        [row(4, "no_output", 0, 0, 0, (59, 0, 0), (128, 0, 0))] * 2,
    ),
    3: (
        meta(3, 4, "0.4", 1),
        [
            row(0, "pre-T0", 720, 5, 725, slips=1, drift=-0.9),
            row(4, "scored", 700, 25, 725, (59, 57, 59), (128, 126, 128)),
        ],
    ),
    4: (
        meta(4, 4, "0.6", 1),
        [row(4, "scored", 290, 435, 725, (59, 20, 59), (128, 30, 128))],
    ),
}


def write(d: str, trials: dict) -> None:
    for seed, (m, rows) in trials.items():
        with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
            f.write(m + HDR + "".join(rows))


def test_headline_counts_every_undelivered_bit() -> None:
    with tempfile.TemporaryDirectory() as d:
        write(d, TRIALS)
        r = spb.summarize([d])[4]
    assert r["bits"] == 2175 + 1450 + 725 + 725
    assert r["errors"] == 760 + 1450 + 700 + 290
    # rev 2's reading: delivered errors over delivered bits, scored frames.
    assert r["ber_delivered"] == (10 + 700 + 290) / (725 + 700 + 725 + 725)
    assert r["no_out"] == 3
    assert r["never"] == 1
    assert (r["inv"], r["amb"]) == (1, 2)
    # ber_noninv keeps the ambiguous and never-synced trials.
    assert r["ber_noninv"] == (760 + 1450 + 290) / (2175 + 1450 + 725)
    # The inverted trial complemented: 25 errors, nothing undelivered.
    assert r["ber_inv_c"] == 25 / 725
    # pre-T0 is complemented only on inverted trials: seed 1 (upright)
    # gives its 3 delivered errors, seed 3 (inverted) its 5 complemented.
    assert (r["pre_err"], r["pre_bits"]) == (3 + 5, 1450)
    # first N, each trial in its own orientation, undelivered bits errors:
    # seed 1: 0 + (8 + 9) + 59; seed 2: 2 x 59; seed 3 (inverted): 59 - 57;
    # seed 4: 20. The rest is each trial's oriented total minus its first.
    first_err = 76 + 118 + 2 + 20
    first_bits = 3 * 59 + 2 * 59 + 59 + 59
    assert r["first"] == first_err / first_bits
    assert r["rest"] == (760 + 1450 + 25 + 290 - first_err) / (
        5075 - first_bits
    )
    # The acquisition sequence, read the same way: seed 1: 1 + (2 + 8) +
    # 128; seed 2: 2 x 128; seed 3 (inverted): 128 - 126; seed 4: 30.
    assert r["acq"] == (139 + 256 + 2 + 30) / (3 * 128 + 2 * 128 + 128 + 128)
    # Slipped trials: seed 1 slips in a scored frame; seed 3's slip is in
    # its pre-T0 frame, acquisition, and does not count.
    assert r["slipped"] == "1"
    # Gap drift over scored gaps only: 0.3 on one of 4, zero on the rest;
    # seed 3's -0.9 is in its pre-T0 frame and stays out.
    assert r["gap_drift"] == "0.15 / 0.3"


def test_a_record_before_the_builder_frame_has_no_acq() -> None:
    old = HDR.split(",octets")[0] + "\n"
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "s1_e4.csv"), "w") as f:
            f.write(meta(1, 4, "0.5", 1) + old)
            f.write("4,0,1,scored,725,0,725,0,1.0,1,0,0,725,59,0,59\n")
        r = spb.summarize([d])[4]
    assert math.isnan(r["acq"]) and r["first"] == 0.0
    assert r["slipped"] == "-"
    assert r["gap_drift"] == "-"


def test_refuses_mixed_provenance_and_duplicates() -> None:
    with (
        tempfile.TemporaryDirectory() as a,
        tempfile.TemporaryDirectory() as b,
    ):
        write(a, {1: TRIALS[1]})
        write(b, {1: TRIALS[1]})
        with pytest.raises(spb.RefusedError, match="appears twice"):
            spb.summarize([a, b])
        m, rows = TRIALS[2]
        write(b, {9: (m.replace("build=B", "build=C"), rows)})
        os.remove(os.path.join(b, "s1_e4.csv"))
        with pytest.raises(spb.RefusedError, match="differs"):
            spb.summarize([a, b])


def test_loss_is_the_theory_curves_distance() -> None:
    """Theory Pb at 3 dB, read as a run at 4 dB, is 1.00 dB of loss."""
    pb_3db = NormalDist().cdf(-math.sqrt(2.0 * 10.0**0.3))
    assert spb.loss_db(4.0, pb_3db) == pytest.approx(1.0, abs=1e-9)
    assert math.isnan(spb.loss_db(4.0, 0.0))
    assert math.isnan(spb.loss_db(4.0, 0.5))


def test_interval_is_over_trials() -> None:
    """Identical trials give a zero-width interval at the ratio of sums;
    one heavy trial among light ones widens it to cover both."""
    assert spb.ratio_ci([2] * 5, [100] * 5, 0) == pytest.approx(
        (0.02, 0.02, 0.02)
    )
    ber, lo, hi = spb.ratio_ci([0] * 9 + [100], [100] * 10, 0)
    assert ber == pytest.approx(0.1)
    assert lo == 0.0
    assert hi > 0.2

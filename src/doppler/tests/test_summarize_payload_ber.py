"""The aggregator's rules, on a hand-written record set (reviewer item 1).

The 400-record provisional sweep exercised none of the undelivered-bit
paths: no no_output frame, no partially mapped frame, no never-synced trial.
This fixture holds one of each and asserts the exact headline, so dropping
the (n_payload_bits - n_mapped) term, the no_output branch or the NaN path
turns it red.
"""

from __future__ import annotations

import importlib.util
import os
import sys
import tempfile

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
    "n_mapped\n"
)


def meta(seed: int, db: int, t_sync: str, has_lag: int) -> str:
    return (
        f'# harness=H build=B host=x argv="a b" fc_ghz=2.2 esn0_db={db}.0 '
        f"seed={seed} t0_s=1.333333 secs=5.0 lag_lock=0 has_lag={has_lag} "
        f"t_sync_s={t_sync}\n"
    )


def row(k: int, reason: str, ne: int, nc: int, nm: int) -> str:
    scored = int(reason == "scored")
    return f"{k},0,{scored},{reason},725,{ne},{nc},0,1.0,1,0,0,{nm}\n"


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
            row(4, "scored", 0, 725, 725),
            row(5, "scored", 10, 690, 700),
            row(6, "no_output", 0, 0, 0),
            row(7, "truncated", 0, 0, 0),
        ],
    ),
    2: (meta(2, 4, "-nan", 0), [row(4, "no_output", 0, 0, 0)] * 2),
    3: (meta(3, 4, "0.4", 1), [row(4, "scored", 700, 25, 725)]),
    4: (meta(4, 4, "0.6", 1), [row(4, "scored", 290, 435, 725)]),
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
    assert r["no_out"] == 3
    assert r["never"] == 1
    assert (r["inv"], r["amb"]) == (1, 2)
    # ber_noninv keeps the ambiguous and never-synced trials.
    assert r["ber_noninv"] == (760 + 1450 + 290) / (2175 + 1450 + 725)
    # The inverted trial complemented: 25 errors, nothing undelivered.
    assert r["ber_inv_c"] == 25 / 725
    # pre-T0 is complemented only on inverted trials (seed 1 is upright).
    assert (r["pre_err"], r["pre_bits"]) == (3, 725)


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

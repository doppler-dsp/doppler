"""The aggregator's rules, on a hand-written record set (reviewer item 1).

The 400-record provisional sweep exercised none of the undelivered-bit
paths: no no_output frame, no partially mapped frame, no never-synced trial.
This fixture holds one of each and asserts the exact headline, so dropping
the (n_payload_bits - n_mapped) term, the no_output branch or the NaN path
turns it red.
"""

from __future__ import annotations

import csv
import importlib.util
import math
import os
import sys
import tempfile
from statistics import NormalDist

import pytest

from doppler.ber import ber_esn0_db_for_ser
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
    "n_acq_bits,n_acq_errors,n_acq_mapped,n_slips,slip_net,gap_drift,"
    "delivered,payload_errors,start_errors\n"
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
    deliv: tuple[int, int, int] = (0, 0, 0),
    t_start: float = 0.0,
) -> str:
    """One frame; `first` and `acq` are (bits, errors, mapped) of its first
    N and of its acquisition sequence, `slips` its strobe trace's slips,
    `deliv` (delivered, payload errors, start-sequence errors), `t_start`
    its start time in seconds."""
    scored = int(reason == "scored")
    fb, fe, fm = first
    ab, ae, am = acq
    dv, pe, se = deliv
    return (
        f"{k},{t_start},{scored},{reason},725,{ne},{nc},0,1.0,1,0,0,{nm},"
        f"{fb},{fe},{fm},68,1144,{ab},{ae},{am},{slips},{slips},{drift},"
        f"{dv},{pe},{se}\n"
    )


# seed 1: upright. One clean scored frame; one scored frame with 25
#   unmapped symbols and 10 delivered errors; one no_output frame.
#   errors = 0 + (10 + 25) + 725 = 760 of 2175 bits.
# seed 2: never synced. Two no_output frames, all 1450 bits errors.
# seed 3: its one scored frame reads inverted: 700 errors (25
#   complemented), delivered in the record (a pre-declaration frame).
# seed 4: BER 0.4 on delivered bits, not delivered.
# The records carry no declaration (the form before it was recorded), so
# its columns are absent; test_polarity_counts covers them.
TRIALS = {
    1: (
        meta(1, 4, "0.5", 1),
        [
            row(0, "pre-T0", 3, 722, 725),
            row(
                4,
                "scored",
                0,
                725,
                725,
                (59, 0, 59),
                (128, 1, 128),
                0,
                0.3,
                (1, 0, 0),
            ),
            row(
                5,
                "scored",
                10,
                690,
                700,
                (59, 8, 50),
                (128, 2, 120),
                2,
                0.0,
                (0, 35, 3),
            ),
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
            row(
                4,
                "scored",
                700,
                25,
                725,
                (59, 57, 59),
                (128, 126, 128),
                deliv=(1, 25, 2),
            ),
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
    assert not r["decl_ok"]
    # pre-T0, each frame in either polarity: seed 1's frame its 3 errors,
    # seed 3's its 5 complemented.
    assert (r["pre_err"], r["pre_bits"]) == (3 + 5, 1450)
    # first N, as delivered, undelivered bits errors: seed 1: 0 + (8 + 9) +
    # 59; seed 2: 2 x 59; seed 3: 57; seed 4: 20. The rest is each trial's
    # total minus its first.
    first_err = 76 + 118 + 57 + 20
    first_bits = 3 * 59 + 2 * 59 + 59 + 59
    assert r["first"] == first_err / first_bits
    assert r["rest"] == (760 + 1450 + 700 + 290 - first_err) / (
        5075 - first_bits
    )
    # The acquisition sequence, read the same way: seed 1: 1 + (2 + 8) +
    # 128; seed 2: 2 x 128; seed 3: 126; seed 4: 30.
    assert r["acq"] == (139 + 256 + 126 + 30) / (3 * 128 + 2 * 128 + 128 + 128)
    # Slipped trials: seed 1 slips in a scored frame; seed 3's slip is in
    # its pre-T0 frame, acquisition, and does not count.
    assert r["slipped"] == "1"
    # Gap drift over scored gaps only: 0.3 on one of 4, zero on the rest;
    # seed 3's -0.9 is in its pre-T0 frame and stays out.
    assert r["gap_drift"] == "0.15 / 0.3"
    # Frames: the four scored frames are sent (a no_output frame is not);
    # seed 1's second is lost. Delivered: seed 1's first (0 of 725) and
    # seed 3's (25 of 725, as its record reads it). Seed 4's is not.
    assert (r["sent"], r["deliv"]) == (4, 2)
    assert r["ber_deliv"] == 25 / (725 + 725)
    # Start sequence, over the trials with a delivered frame (seeds 1, 3):
    # errors 0, 3 and 2 -> exact 1, within 2 two. Seed 4's exact read is
    # left out with its expectation.
    assert (r["st0"], r["st2"]) == (1, 2)
    # Expectation at each trial's own delivered rate: seed 1 at 0 for its
    # two frames; seed 3 at 25/725 for one; seed 4 has none delivered and
    # is left out of the expectation.
    p = 25 / 725
    assert math.isclose(r["st0_exp"], 2 + (1 - p) ** 16)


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
    assert not r["deliv_ok"]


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


def test_carrier_keeps_one_carriers_trials() -> None:
    """Each carrier's table is what its own trials alone give, the two add
    up to the pooled one, and a carrier no record has is refused."""
    m, rows = TRIALS[3]
    other = {3: (m.replace("fc_ghz=2.2", "fc_ghz=2.8"), rows)}
    with (
        tempfile.TemporaryDirectory() as a,
        tempfile.TemporaryDirectory() as b,
    ):
        write(a, {1: TRIALS[1]})
        write(b, other)
        lo = spb.summarize([a, b], 2.2)[4]
        hi = spb.summarize([a, b], 2.8)[4]
        both = spb.summarize([a, b])[4]
        assert lo["trials"] == hi["trials"] == 1
        assert lo["errors"] == spb.summarize([a])[4]["errors"]
        assert hi["errors"] == spb.summarize([b])[4]["errors"]
        assert lo["errors"] != hi["errors"]
        assert lo["errors"] + hi["errors"] == both["errors"]
        with pytest.raises(spb.RefusedError, match=r"no record at 2\.5 GHz"):
            spb.summarize([a, b], 2.5)


def test_main_takes_its_options_in_any_order(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """``--carrier`` holds wherever it stands, the output names what the
    tables cover, and what cannot be read as asked is refused: never a
    folder that matches nothing, which would pool both carriers."""
    m, rows = TRIALS[3]
    with tempfile.TemporaryDirectory() as d:
        write(d, {1: TRIALS[1]})
        write(d, {3: (m.replace("fc_ghz=2.2", "fc_ghz=2.8"), rows)})
        per = os.path.join(d, "per.csv")
        seen = []
        for args in (
            ["--carrier", "2.2", "--per-trial", per, d],
            ["--per-trial", per, "--carrier", "2.2", d],
            [d, "--per-trial", per, "--carrier", "2.2"],
        ):
            spb.main(args)
            with open(per) as f:
                seen.append((capsys.readouterr().out, f.read()))
        assert seen[0] == seen[1] == seen[2]
        assert seen[0][0].startswith("Carrier: 2.2 GHz\n")
        assert "| 4 | 1 |" in seen[0][0]
        spb.main([d])
        out = capsys.readouterr().out
        assert out.startswith("Carrier: 2.2 GHz, 2.8 GHz (pooled)\n")
        assert "| 4 | 2 |" in out
        with pytest.raises(spb.RefusedError, match="not a directory"):
            spb.main([d, "2.2"])
        with (
            tempfile.TemporaryDirectory() as empty,
            pytest.raises(spb.RefusedError, match="no record in it"),
        ):
            spb.main([d, empty])
        spb.main(["--judge", per])
        assert capsys.readouterr().out.startswith("Carrier: 2.2 GHz\n")
        with pytest.raises(spb.RefusedError, match="not a file"):
            spb.main(["--judge", per + ".gone"])
        for args in (
            [],
            ["--carrier"],
            ["--carrier", "abc", d],
            ["--carrier", "2.2", "--judge", per],
        ):
            with pytest.raises(SystemExit) as e:
                spb.main(args)
            assert e.value.code == 2


def test_loss_is_the_theory_curves_distance() -> None:
    """Theory Pb at 3 dB, read as a run at 4 dB, is 1.00 dB of loss."""
    pb_3db = NormalDist().cdf(-math.sqrt(2.0 * 10.0**0.3))
    assert spb.loss_db(4.0, pb_3db) == pytest.approx(1.0, abs=1e-9)
    # The library's own inverse of the same curve, over the rates a run
    # reads. The summarizer keeps its form so that it needs numpy alone.
    for ser in (0.3, 0.1, 0.02, 1e-3, 1e-6):
        assert spb.loss_db(4.0, ser) == pytest.approx(
            4.0 - ber_esn0_db_for_ser(2, ser), abs=1e-6
        )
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


def test_per_trial_writes_one_row_a_trial() -> None:
    with tempfile.TemporaryDirectory() as d:
        write(d, TRIALS)
        out = os.path.join(d, "trials.csv")
        spb.write_per_trial(out, [d])
        with open(out) as f:
            rows = list(csv.DictReader(f))
    assert [r["seed"] for r in rows] == ["1", "2", "3", "4"]
    one = rows[0]
    assert (one["frames"], one["delivered"], one["start_exact"]) == (
        "2",
        "1",
        "1",
    )
    assert one["start_exact_expect"] == "2.00"


def test_polarity_counts() -> None:
    """The declaration's columns: a frame inverted after it, a trial that
    never declares, a pre-declaration frame and the latest declaration."""
    hdr = HDR.rstrip("\n") + ",pre_decl,inverted\n"

    def m(seed: int, t_decl: str) -> str:
        return meta(seed, 4, "0.5", 1).rstrip("\n") + f" t_decl_s={t_decl}\n"

    def fr(k: int, ne: int, nc: int, deliv: int, pre: int, inv: int) -> str:
        return (
            row(k, "scored", ne, nc, 725, deliv=(deliv, ne, 0)).rstrip("\n")
            + f",{pre},{inv}\n"
        )

    trials = {
        1: (m(1, "0.9"), [fr(4, 0, 725, 1, 0, 0)]),  # upright, delivered
        2: (m(2, "1.5"), [fr(4, 725, 0, 1, 1, 0)]),  # pre-decl, inverted
        3: (m(3, "0.9"), [fr(4, 725, 0, 0, 0, 1)]),  # inverted after decl
        4: (m(4, "-nan"), [fr(4, 0, 725, 1, 1, 0)]),  # never declares
    }
    with tempfile.TemporaryDirectory() as d:
        for seed, (mm, rows) in trials.items():
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(mm + hdr + "".join(rows))
        r = spb.summarize([d])[4]
        out = os.path.join(d, "trials.csv")
        spb.write_per_trial(out, [d])
        with open(out) as f:
            per = list(csv.DictReader(f))
    assert r["decl_ok"]
    assert (r["inv_after"], r["undeclared"]) == (1, 1)
    assert (r["pre_decl_deliv"], r["pre_decl"]) == (2, 2)
    assert r["t_decl_max"] == 1.5
    assert [p["inverted_after_decl"] for p in per] == ["0", "0", "1", "0"]
    assert [p["pre_decl"] for p in per] == ["0", "1", "0", "1"]


def test_sync_split(capsys: pytest.CaptureFixture[str]) -> None:
    """Lost frames split at each trial's own sync: one lost before sync,
    one after, with sync and declaration counted against T0."""
    hdr = HDR.rstrip("\n") + ",pre_decl,inverted\n"

    def m(seed: int, t_sync: str, t_decl: str) -> str:
        return meta(seed, 4, t_sync, 1).rstrip("\n") + f" t_decl_s={t_decl}\n"

    def fr(k: int, deliv: int, t_start: float) -> str:
        ne = 0 if deliv else 300
        return (
            row(k, "scored", ne, 725 - ne, 725, deliv=(deliv, ne, 0),
                t_start=t_start).rstrip("\n")
            + ",0,0\n"
        )  # fmt: skip

    trials = {
        # syncs after T0; its first scored frame starts before sync
        1: (m(1, "2.0", "2.2"), [fr(4, 0, 1.7), fr(5, 1, 2.5)]),
        # synced early; a frame lost well after sync
        2: (m(2, "0.5", "0.9"), [fr(4, 1, 1.5), fr(5, 0, 3.0)]),
        3: (m(3, "0.4", "0.9"), [fr(4, 1, 1.4)]),
    }
    with tempfile.TemporaryDirectory() as d:
        for seed, (mm, rows) in trials.items():
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(mm + hdr + "".join(rows))
        r = spb.summarize([d])[4]
        spb.main([d])
    assert int(r["sent"] - r["deliv"]) == 2
    assert (r["lost_pre_sync"], r["pre_sync_seeds"]) == (1, [1])
    assert (r["sync_after_t0"], r["decl_after_t0"]) == (1, 1)
    assert r["t_sync_max"] == 2.0
    # linear interpolation at (3 - 1) * 0.95 = 1.9: 0.5 + 0.9 * 1.5
    assert r["t_sync_p95"] == pytest.approx(1.85)
    out = capsys.readouterr().out
    assert (
        "| 4 | 2 | 0 | 1 | 1 | 1 | 0 | 0.500 / 1.850 / 2.000 | 1 | 1 | 0 | 0 "
        "| FAIL: lost after sync 1 |" in out
    )


def _judge(
    trials: dict, capsys: pytest.CaptureFixture[str]
) -> tuple[int, str, list[dict[str, str]]]:
    """Write `trials` (seed -> (t_sync, t_decl, has_lag, frames)) as
    declared records, run the summary, and return its exit status, its
    output and the per-trial CSV. Each frame is (reason, delivered,
    t_start)."""
    hdr = HDR.rstrip("\n") + ",pre_decl,inverted\n"
    with tempfile.TemporaryDirectory() as d:
        for seed, (t_sync, t_decl, has_lag, frames) in trials.items():
            body = "".join(
                row(k, reason, 0 if dv else 300, 725, 725 if reason ==
                    "scored" else 0, deliv=(dv, 0 if dv else 300, 0),
                    t_start=ts).rstrip("\n") + ",0,0\n"
                for k, (reason, dv, ts) in enumerate(frames, 4)
            )  # fmt: skip
            head = meta(seed, 4, t_sync, has_lag).rstrip("\n")
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(head + f" t_decl_s={t_decl}\n" + hdr + body)
        per = os.path.join(d, "trials.csv")
        status = spb.main(["--per-trial", per, d])
        with open(per) as f:
            rows = list(csv.DictReader(f))
    return status, capsys.readouterr().out, rows


# A trial that syncs at 2.0 s, after T0, and delivers every frame after.
LATE = ("2.0", "2.2", 1, [("scored", 1, 2.5), ("scored", 1, 2.8)])


def test_verdict_passes_a_frame_lost_before_sync(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """Owner, 12-07: scoring opens at max(T0, the trial's sync). A frame
    starting at 1.7 s, after T0 and before the 2.0 s sync, is lost under T0
    and does not fail the verdict. Failing case: count it, and this is
    red (test_verdict_fails_a_frame_lost_after_sync is the other side)."""
    t_sync, t_decl, has_lag, frames = LATE
    status, out, rows = _judge(
        {1: (t_sync, t_decl, has_lag, [("scored", 0, 1.7), *frames])},
        capsys,
    )
    assert "| 4 | 1 | 0 | 1 | 1 | 0 |" in out  # lost 1, all of it before sync
    assert out.rstrip().endswith("verdict: PASS")
    assert status == 0
    assert rows[0]["lost_before_sync"] == "1"
    assert rows[0]["t0_s"] == "1.333333"


def test_verdict_fails_a_frame_lost_after_sync(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """The same trial, its frame lost at 3.0 s, after its sync: FAIL, one
    line naming it, exit 1."""
    t_sync, t_decl, has_lag, frames = LATE
    status, out, rows = _judge(
        {1: (t_sync, t_decl, has_lag, [*frames, ("scored", 0, 3.0)])},
        capsys,
    )
    assert "FAIL 4 dB: lost after sync 1\n" in out
    assert out.rstrip().endswith("verdict: FAIL")
    assert status == 1
    assert rows[0]["lost_before_sync"] == "0"


def test_an_unaligned_frame_is_lost_and_in_no_error_rate(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A refused alignment after sync fails the verdict and has its own
    count; one before sync does not fail it. Neither adds a bit to an error
    rate: the set reads the bits of the two delivered frames alone. The
    per-trial file carries the count, and one written before the column
    existed reads "-"."""
    t_sync, t_decl, has_lag, frames = LATE
    early, late = ("unaligned", 0, 1.7), ("unaligned", 0, 3.0)
    status, out, rows = _judge(
        {1: (t_sync, t_decl, has_lag, [early, *frames])}, capsys
    )
    assert status == 0
    assert "| 4 | 1 | 1 | 1 | 1 | 0 |" in out
    assert "| 1450 | 0 |" in out
    status, out, rows = _judge(
        {1: (t_sync, t_decl, has_lag, [early, *frames, late])}, capsys
    )
    assert status == 1
    assert "FAIL 4 dB: lost after sync 1\n" in out
    assert rows[0]["unaligned"] == "2"
    with tempfile.TemporaryDirectory() as d:
        per = os.path.join(d, "old.csv")
        del rows[0]["unaligned"]
        with open(per, "w", newline="") as f:
            w = csv.DictWriter(f, list(rows[0]))
            w.writeheader()
            w.writerows(rows)
        assert spb.main(["--judge", per]) == 1
    assert "| 4 | 2 | - | 1 | 1 | 1 |" in capsys.readouterr().out


def test_verdict_fails_a_trial_that_syncs_then_goes_silent(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A no_output frame is not scored, so it is not lost: a trial that
    syncs and then delivers nothing shows lost after sync 0. It fails on
    its no_output frame after sync, and one before sync does not count."""
    t_sync, t_decl, has_lag, frames = LATE
    status, out, rows = _judge(
        {
            1: (
                t_sync,
                t_decl,
                has_lag,
                [("no_output", 0, 1.7), *frames, ("no_output", 0, 3.0)],
            )
        },
        capsys,
    )
    assert "FAIL 4 dB: no output after sync 1\n" in out
    assert "lost after sync" not in out.split("verdict:")[0].split("FAIL 4")[1]
    assert status == 1
    assert (rows[0]["no_output"], rows[0]["no_output_after_sync"]) == (
        "2",
        "1",
    )


def test_verdict_fails_a_trial_that_never_synced(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A trial that never syncs has no scoring window, so it scores no
    frame at all: zero lost, zero no_output. It must fail as never
    synced, not pass on zero frames. Beside it, one sound trial, so the
    level has frames to read."""
    status, out, _ = _judge(
        {1: LATE, 2: ("-nan", "-nan", 0, [("truncated", 0, 4.9)])},
        capsys,
    )
    assert "FAIL 4 dB: never synced 1\n" in out
    assert "FAIL 4 dB: lost after sync" not in out
    assert "FAIL 4 dB: no output after sync" not in out
    assert out.rstrip().endswith("verdict: FAIL")
    assert status == 1


def test_judge_reads_the_verdict_back_from_the_per_trial_csv(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """--judge on the per-trial CSV prints the same second table and
    verdict as the per-frame records it was written from: the committed
    file alone reproduces the acceptance. The set covers each verdict
    term: a frame lost before sync, one after, a no_output frame after
    sync and a trial that never synced."""
    t_sync, t_decl, has_lag, frames = LATE
    trials = {
        1: (t_sync, t_decl, has_lag, [("scored", 0, 1.7), *frames]),
        2: ("0.5", "0.9", 1, [("scored", 0, 3.0), ("no_output", 0, 3.3)]),
        3: ("-nan", "-nan", 0, [("truncated", 0, 4.9)]),
    }
    status, out, _ = _judge(trials, capsys)
    hdr = HDR.rstrip("\n") + ",pre_decl,inverted\n"
    with tempfile.TemporaryDirectory() as d:
        per = os.path.join(d, "trials.csv")
        for seed, (ts, td, hl, frs) in trials.items():
            body = "".join(
                row(k, reason, 0 if dv else 300, 725, 725 if reason ==
                    "scored" else 0, deliv=(dv, 0 if dv else 300, 0),
                    t_start=t).rstrip("\n") + ",0,0\n"
                for k, (reason, dv, t) in enumerate(frs, 4)
            )  # fmt: skip
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(
                    meta(seed, 4, ts, hl).rstrip("\n")
                    + f" t_decl_s={td}\n"
                    + hdr
                    + body
                )
        spb.write_per_trial(per, [d])
        assert spb.main(["--judge", per]) == status == 1
    back = capsys.readouterr().out
    head = out[: out.index("\n\n") + 2]
    assert head == "Carrier: 2.2 GHz\n\n"
    assert back == head + out[out.index("| Es/N0 dB | lost | unaligned |") :]
    assert "FAIL: lost after sync 1; no output after sync 1; never " in back


def test_genie_table(capsys: pytest.CaptureFixture[str]) -> None:
    """The genie's rows: its BER over every complete frame from T0, the
    receiver against it on the delivered frames' bits alone. Counting the
    genie on delivered frames only (22 of 1450), or setting the receiver's
    headline against it (with the no_output frame's 725 bits as errors),
    gives other numbers."""
    hdr = HDR.rstrip("\n") + ",genie_errors\n"

    def fr(k: int, reason: str, deliv: int, rx: int, genie: int) -> str:
        nm = 725 if reason == "scored" else 0
        return (
            row(k, reason, rx, nm - rx, nm, deliv=(deliv, rx, 0)).rstrip("\n")
            + f",{genie}\n"
        )

    trials = {
        1: [fr(4, "scored", 1, 20, 10), fr(5, "no_output", 0, 0, 9)],
        2: [fr(4, "scored", 1, 30, 12), fr(5, "truncated", 0, 0, 99)],
    }
    with tempfile.TemporaryDirectory() as d:
        for seed, rows in trials.items():
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(meta(seed, 4, "0.5", 1) + hdr + "".join(rows))
        r = spb.summarize([d])[4]
        spb.print_genie_table({4: r})
        out = os.path.join(d, "trials.csv")
        spb.write_per_trial(out, [d])
        with open(out) as f:
            per = list(csv.DictReader(f))
    assert r["genie_ok"]
    assert r["genie"] == pytest.approx(31 / 2175)
    assert r["genie_loss"] == pytest.approx(spb.loss_db(4, 31 / 2175))
    assert (r["rx_on_dl"], r["genie_on_dl"]) == (50 / 1450, 22 / 1450)
    assert r["gap"] == pytest.approx(
        spb.loss_db(4, 50 / 1450) - spb.loss_db(4, 22 / 1450)
    )
    assert r["gap_lo"] <= r["gap"] <= r["gap_hi"]
    assert [
        (p["genie_bits"], p["genie_errors"], p["genie_delivered_errors"])
        for p in per
    ] == [("1450", "19", "10"), ("725", "12", "12")]
    assert f"| 4 | {31 / 2175:.3g} [" in capsys.readouterr().out


def test_genie_table_without_the_column(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A record set from before the genie prints "-", never a zero."""
    with tempfile.TemporaryDirectory() as d:
        write(d, TRIALS)
        r = spb.summarize([d])[4]
    assert not r["genie_ok"]
    spb.print_genie_table({4: r})
    assert "| 4 | - | - | - | - | - |" in capsys.readouterr().out


def test_timing_table(capsys: pytest.CaptureFixture[str]) -> None:
    """The meter's rows: the spread about each trial's own mean, pooled
    over strobes, from scored frames only. Pooling about zero reads
    sqrt(0.2 / 6), counting the no_output frame's strobes reads another
    number, and a trial with no strobes is not a trial of the table."""
    hdr = HDR.rstrip("\n") + ",genie_errors,tau_n,tau_sum,tau_ss\n"

    def fr(k: int, reason: str, n: int, s1: float, s2: float) -> str:
        nm = 725 if reason == "scored" else 0
        return row(k, reason, 0, nm, nm).rstrip("\n") + f",0,{n},{s1},{s2}\n"

    trials = {
        1: [fr(4, "scored", 4, 0.2, 0.1)],
        2: [fr(4, "scored", 2, -0.2, 0.1), fr(5, "no_output", 50, 5, 9)],
        3: [fr(4, "scored", 0, 0, 0)],
    }
    with tempfile.TemporaryDirectory() as d:
        for seed, rows in trials.items():
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(meta(seed, 4, "0.5", 1) + hdr + "".join(rows))
        r = spb.summarize([d])[4]
        out = os.path.join(d, "trials.csv")
        spb.write_per_trial(out, [d])
        with open(out) as f:
            per = list(csv.DictReader(f))
    assert r["tau_ok"]
    assert (r["tau_trials"], r["tau_n"]) == (2, 6)
    assert r["tau_sd"] == pytest.approx(math.sqrt(0.17 / 6))
    assert (r["tau_bias_lo"], r["tau_bias_hi"]) == pytest.approx((-0.1, 0.05))
    assert [p["tau_n"] for p in per] == ["4", "2", "0"]
    spb.print_timing_table({4: r})
    assert "| 4 | 2 | 6 | 0.1683 | -0.1000 / +0.0500 |" in (
        capsys.readouterr().out
    )


def test_timing_table_without_the_columns(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A record set from before the meter prints "-", never a zero."""
    with tempfile.TemporaryDirectory() as d:
        write(d, TRIALS)
        r = spb.summarize([d])[4]
    assert not r["tau_ok"]
    spb.print_timing_table({4: r})
    assert "| 4 | - | - | - | - |" in capsys.readouterr().out


def test_finder_table(capsys: pytest.CaptureFixture[str]) -> None:
    """The finder's rows: each outcome in its own column, and the frame
    error rate over all of them. A frame whose opening came before the lock
    is in none, and a misplaced frame counts once even where its check
    passed. Counting only the found frames would read 1 / 4. A frame read
    where the finder put it has its own line, and is not a neighbors' one."""
    hdr = HDR.rstrip("\n") + (
        ",loss_bound,aligned,findable,found,found_lag,found_right,fecf\n"
    )

    def fr(k: int, tail: str) -> str:
        return row(k, "scored", 0, 725, 725).rstrip("\n") + f",9,{tail}\n"

    trials = {
        1: [
            fr(4, "1,1,1,0,1,1"),  # found, and it checks
            fr(5, "1,1,1,0,1,0"),  # found, the check failed
            fr(6, "1,1,0,0,0,0"),  # missed
            fr(7, "1,1,1,9,0,1"),  # misplaced
            fr(8, "1,0,0,0,0,0"),  # its opening came before the lock
        ],
        2: [
            fr(4, "2,1,1,0,1,1"),  # at its neighbors' lag, 0
            fr(5, "2,1,1,3,0,0"),  # and not
            fr(6, "3,1,1,5,1,1"),  # no other lag: read at the finder's
        ],
    }
    with tempfile.TemporaryDirectory() as d:
        for seed, rows in trials.items():
            head = meta(seed, 4, "0.5", 1).rstrip("\n")
            with open(os.path.join(d, f"s{seed}_e4.csv"), "w") as f:
                f.write(f"{head} find_false={seed}\n" + hdr + "".join(rows))
        r = spb.summarize([d])[4]
        out = os.path.join(d, "trials.csv")
        spb.write_per_trial(out, [d])
        with open(out) as f:
            per = list(csv.DictReader(f))
    spb.print_find_table({4: r})
    said = capsys.readouterr().out
    assert (
        "| 4 | 7 | 4 | 1 | 2 | 0 | 3 | 1 | 0.571 [0.333, 0.75] | 1 of 2 |"
        in said
    )
    assert "Read where the finder put them: 1 at 4 dB\n" in said
    assert [p["find_read"] for p in per] == ["0", "1"]
    assert [p["find_misplaced"] for p in per] == ["1", "1"]


def test_frame_error_rate_interval() -> None:
    """The interval is over trials, and never without width: where no frame
    failed it is the exact one for that many trials, 0 to 3.0 in 10, and not
    in their 100 frames. Where every frame failed it is the same, mirrored."""

    def t(bad: int) -> dict[str, float]:
        return {"w_n": 10, "w_miss": bad, "w_off": 0, "w_fecf": 0}

    none_scored = {"w_n": 0, "w_miss": 0, "w_off": 0, "w_fecf": 0}
    fer, lo, hi = spb.fer_ci([t(0)] * 9 + [t(10)], 0)
    assert fer == pytest.approx(0.1)
    assert lo == 0.0
    assert hi >= 0.3
    limit = -math.log(0.05) / 10
    fer, lo, hi = spb.fer_ci([t(0)] * 10 + [none_scored], 0)
    assert (fer, lo) == (0.0, 0.0)
    assert hi == pytest.approx(limit, rel=1e-3)
    fer, lo, hi = spb.fer_ci([t(10)] * 10, 0)
    assert (fer, hi) == (1.0, 1.0)
    assert lo == pytest.approx(1 - limit, rel=1e-3)
    # Too few trials to say anything: the whole range, never past it.
    assert spb.fer_ci([t(0)], 0) == (0.0, 0.0, 1.0)
    assert spb.fer_ci([t(10)], 0) == (1.0, 0.0, 1.0)


def test_finder_table_without_the_columns(
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A record set from before the finder prints "-", never a zero."""
    with tempfile.TemporaryDirectory() as d:
        write(d, TRIALS)
        r = spb.summarize([d])[4]
    spb.print_find_table({4: r})
    assert (
        "| 4 | - | - | - | - | - | - | - | - | - |" in capsys.readouterr().out
    )


@pytest.mark.parametrize(
    ("p_miss", "missed", "status"),
    [(2.2e-10, 0, 0), (2.2e-10, 1, 1), (0.1, 3, 0), (0.1, 9, 1)],
)
def test_verdict_judges_the_finders_misses(
    p_miss: float,
    missed: int,
    status: int,
    capsys: pytest.CaptureFixture[str],
) -> None:
    """A frame the finder cannot place is lost, though its bits read clean,
    and the verdict allows as many as the predicted rate gives. At 2.2e-10 a
    frame one in 40 fails; at 0.1, three of 40 pass and nine fail. It is a
    miss and never "lost after sync", and the per-trial file judges alike."""
    hdr = HDR.rstrip("\n") + (
        ",pre_decl,inverted,loss_bound,aligned,findable,found,found_lag,"
        "found_right,fecf\n"
    )
    body = "".join(
        row(
            k,
            "scored",
            0,
            725,
            725,
            deliv=(int(k >= missed), 0, 0),
            t_start=3.0,
        ).rstrip("\n")
        + (",0,0,9,1,1,1,0,1,1\n" if k >= missed else ",0,0,9,1,1,0,0,0,0\n")
        for k in range(40)
    )
    head = meta(1, 4, "0.5", 1).rstrip("\n")
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "s1_e4.csv"), "w") as f:
            f.write(
                f"{head} t_decl_s=0.6 find_false=0 find_p_miss={p_miss}\n"
                + hdr
                + body
            )
        per = os.path.join(d, "trials.csv")
        assert spb.main(["--per-trial", per, d]) == status
        out = capsys.readouterr().out
        assert spb.main(["--judge", per]) == status
        assert out.endswith(capsys.readouterr().out.split("\n\n", 1)[1])
    # Every miss is a lost frame, in the finder's column and no other.
    assert f"| 4 | {missed} | 0 | 0 | - | 0 | {missed} |" in out
    assert "lost after sync " not in out.split("verdict |")[-1]
    assert ("finder misses" in out) == bool(status)


@pytest.mark.parametrize("false", [0, 1])
def test_verdict_fails_a_false_frame(
    false: int, capsys: pytest.CaptureFixture[str]
) -> None:
    """One place that holds no frame fails, though every frame sent was
    delivered; with none the same record passes."""
    hdr = HDR.rstrip("\n") + (
        ",pre_decl,inverted,loss_bound,aligned,findable,found,found_lag,"
        "found_right,fecf\n"
    )
    body = row(4, "scored", 0, 725, 725, deliv=(1, 0, 0), t_start=3.0)
    head = meta(1, 4, "0.5", 1).rstrip("\n")
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "s1_e4.csv"), "w") as f:
            f.write(
                f"{head} t_decl_s=0.6 find_false={false} find_p_miss=1e-9\n"
                + hdr
                + body.rstrip("\n")
                + ",0,0,9,1,1,1,0,1,1\n"
            )
        assert spb.main([d]) == false
    assert ("FAIL 4 dB: false frames 1" in capsys.readouterr().out) == false


def test_misses_allowed_returns_for_a_large_count() -> None:
    """Where exp(-expected) is 0 in a double, the limit is still the
    normal's: 1.645 standard deviations above the mean, within one."""
    assert math.exp(-800.0) < 1e-300
    assert spb.misses_allowed(800.0) == pytest.approx(
        800 + 1.645 * math.sqrt(800), abs=1.5
    )
    assert spb.misses_allowed(0.0) == 0


def test_misses_allowed_is_the_poisson_limit() -> None:
    """P(X >= k) is at least 5 % at the limit and under it one above."""
    for lam in (1e-9, 0.04, 0.06, 1.0, 7.5):
        k = spb.misses_allowed(lam)

        def tail(n: int, lam: float = lam) -> float:
            return 1 - sum(
                math.exp(-lam) * lam**i / math.factorial(i) for i in range(n)
            )

        assert tail(k) >= 0.05 > tail(k + 1)

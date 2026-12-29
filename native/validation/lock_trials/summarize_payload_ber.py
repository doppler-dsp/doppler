"""Summarize the payload-BER sweep: one table row per SNR (plan §7).

usage: summarize_payload_ber.py [--carrier GHZ] [--per-trial FILE]
                                DIR [DIR ...]
       summarize_payload_ber.py --judge FILE

Exits 0 when the run passes the acceptance (below, "The verdict"), 1 when
it fails, and 2 when the arguments or the records are refused. The options
may come in any order.

``--per-trial FILE`` also writes one CSV row per trial (seed, SNR, carrier
and that trial's columns below), the form the run's records are committed
in. It carries every count the verdict reads, so the verdict is
reproducible from the committed file alone: ``--judge FILE`` reads one
back and prints the second table and the verdict from it.

``--carrier GHZ`` keeps the trials at one carrier (the record's
``fc_ghz``), so every table and the verdict are that carrier's alone. The
channel's band loss differs by carrier, 0.38 dB at 2.2 GHz and 0.73 at 2.8,
so a pooled loss is the mean of two different ones. A carrier no record has
is refused, never an empty table. The first line printed names the carriers
the tables cover.

Reads every ``s<seed>_e<dB>.csv`` per-frame record that
``validate_payload_ber_trial`` wrote (one per trial and SNR) and prints one
row per SNR. It refuses records that mix harness, build, T0 or trial length,
and a (seed, dB) pair that appears twice: summing those would be silent.

The headline (plan §3, amendment D)
-----------------------------------
The scored set is every COMPLETE frame whose truth start is at or after T0
(frames ``scored`` or ``no_output`` in the record). Within it, every payload
bit counts. A bit the receiver delivered is scored as delivered (raw, no
sign correction, per the #2664 ruling). A bit it did NOT deliver counts as
an error: in a whole ``no_output`` frame, and in any symbol of a scored
frame that had no output mapped to it. So a trial that never syncs
contributes all of its post-T0 payload bits as errors. A lost frame is the
worst payload outcome and the headline must show it, not drop it.

A frame whose alignment was refused (``unaligned``, #3978) is lost, and it
fails the verdict as any lost frame after sync does. Nothing says where its
bits are, so it is in no error rate: the ``unaligned`` column is what shows
it. A record written before the reason existed has none.

Pre-T0 frames are acquisition, not tracking: they stay out of the headline.

The polarity
------------
The receiver resolves its own polarity (the code-only reference), and the
trial records when (``t_decl_s``, the record's header). A scored frame that
starts after the declaration is read as delivered: inverted, it is lost,
and the record's ``inverted`` column says so. One that starts before it is
read in either polarity, as a deframer searching for its marker in both
would (``pre_decl``). Both counts below are part of the verdict ("The
verdict").

* ``inv after decl``: scored frames after the declaration that read
  inverted. The receiver's fault; must be 0.
* ``undeclared``: trials whose receiver never declared its polarity
  (including one that never synced). Must be 0.
* ``pre-decl``: scored frames read before the declaration, delivered of
  sent. All zeros when every declaration precedes T0.
* ``t_decl max``: the latest declaration over the declared trials, against
  the record's T0.

Records written before the declaration was recorded print "-" in these.

Sync
----
A second table sets the lost frames beside the receiver's sync time. T0
opens the scoring for every trial alike; it does not bound sync on the
415.1 period, where a 4 dB trial can sync after it. So the lost frames are
split by the trial's own ``t_sync_s``:

* ``lost``: scored frames not delivered, the rule as coded (T0).
* ``unaligned``: of those, frames whose alignment was refused. "-" when a
  per-trial file was written before the column existed.
* ``lost before sync``: of those, frames that start before the trial's
  ``t_sync_s``, with their seeds.
  A frame that opens before the lock is one of them, even when its bits read
  right: a receiver finds a frame by its opening, so it could not deliver it.
* ``lost to the finder``: of those, frames lost only because the receiver's
  own search did not place them ("The finder"), whenever they start.
* ``lost after sync``: the rest.
* ``t_sync p50 / p95 / max``: over the synced trials, percentiles by linear
  interpolation; ``synced after T0`` counts the trials whose sync is later
  than the record's T0.
* ``declared after T0``: trials whose declaration is later than T0.

The verdict
-----------
The acceptance (owner decision, 12-07) opens each trial's scoring at
max(T0, that trial's ``t_sync_s``): a frame that starts before the
receiver has synced is acquisition, not a lost frame. ``lost`` is kept
beside it, the count under T0 alone. A level PASSES when every one of
these is 0, and the second table's ``verdict`` column names the ones that
are not:

* ``lost after sync``: scored frames not delivered that start at or after
  the trial's sync.
* ``no output after sync``: ``no_output`` frames that start at or after
  the trial's sync. A no_output frame is not ``scored``, so it is neither
  sent nor lost in the frames count: a trial that syncs and then goes
  silent shows here, not in ``lost after sync``.
* ``never synced``: trials that never synced. Such a trial has no scoring
  window at all, so it scores no frame; it fails here rather than passing
  on zero frames.
* ``undeclared`` and ``inv after decl``, as above.
* ``finder misses``: frames the receiver's own search did not place ("The
  finder"), when there are more than its predicted miss rate allows for that
  many frames at 95 % (``allowed``). They are in ``lost``; those lost for
  nothing else are judged here and not under ``lost after sync``.
* ``false frames``: places the search declared that hold no frame. Its
  false-alarm rate makes one in a run a fault, so any fails.

A record set without the delivered or declaration columns cannot be judged
and fails. The last line, ``verdict: PASS`` or ``verdict: FAIL``, is over
every level, and the exit status follows it.

Diagnostics beside the headline, all read as delivered:

* ``loss``: the implementation loss the headline implies (dB of Es/N0 the
  theory curve needs to reach that BER, subtracted from the run's Es/N0),
  with its interval. Not the receiver's citable loss: that needs the
  channel's calibration (#3586).
* ``pre_T0``: the acquisition frames' delivered errors, each frame read in
  either polarity: it may precede the declaration, and the column shows
  acquisition, not polarity.
* ``ber_delivered``: plan rev 2's reading, delivered bits in scored frames
  only, as delivered. It equals the headline while nothing is undelivered.
* ``no_out``, ``never``: counts of post-T0 no-output frames and of
  never-synced trials.
* ``first_N``, ``rest``: the error rate of the first N payload symbols
  after each frame's code-only gap (N in the record's header, one decay
  time of the timing loop) and of the rest of the frame, each with its
  interval. Every trial counts, read as delivered, undelivered bits still
  errors. Matt's recovery
  criterion is that the first is no worse than the rest.
* ``acq``: the error rate over each scored frame's acquisition sequence,
  the 128 dot-pattern symbols before its start sequence, read the same
  way. Its truth is known and it is where the timing re-converges after the
  gap, so it shows the pull-back itself. Empty (nan) for records written
  before the builder frame, which had no acquisition sequence.
* ``slipped``: the trials with a whole-symbol slip in a scored frame, from
  the record's ``n_slips`` column (the strobe trace: a symbol the receiver
  emitted twice or skipped). A slip misaligns every later symbol, so it
  shows in the BER too, but this says which trials. "-" for records
  written before the column existed.
* ``gap_drift``: rms and largest magnitude, in symbols, of how far the
  strobe moved across each scored period's code-only gap (the record's
  ``gap_drift`` column): what the timing loop carries across a stretch
  with no transitions. "-" for records written before the column existed.
* ``frames``, ``delivered``, ``ber_deliv``: the owner's "sync word found,
  payload extracted" (plan §3). Each scored frame is read at its own lag,
  detected or refused by the trial; it is delivered when its payload, read
  as above with undelivered bits as errors, holds at most its own bound
  k(n), the record's ``loss_bound`` (the trial's
  PBT_FALSE_LOSS says how it is set). ``ber_deliv`` is over delivered
  frames, with its interval; frames less delivered are the lost frames.
* ``start =0``, ``start <=2``: the 16-bit start sequence read at each scored
  frame's lag, exact and within 2 bit errors, observed against the
  binomial's expectation at each trial's own ``ber_deliv``. Finding a
  16-bit marker at the floor is the marker's rate, not the receiver's; a
  shortfall against the expectation is the receiver's.
* ``theory``: uncoded BPSK Pb at the trial's Es/N0, from the record's own
  ``floor_n_mapped_pb`` column (dp_ber_theory_ser).

The genie
---------
A third table reads the genie (docs/design/payload-ber-genie.md): the
trial's own received samples despread on the truth's chip and carrier,
summed over the truth's symbols and decided, with nothing estimated. The
record's ``genie_errors`` column is its errors over each frame's TC bits,
delivered or not.

* ``genie BER``: over the headline's set (every complete frame from T0),
  with its interval. The channel as the receiver gets it: the band and the
  noise, with no loop, lag or polarity.
* ``genie loss``: that BER against the theory curve, the channel's
  calibration. Expected near the band's own loss, 0.38 dB at 2.2 GHz and
  0.73 at 2.8 (the trial's band pins).
* ``rx / genie``: the BER of each on the DELIVERED frames' bits, the same
  bits read by both.
* ``rx - genie``: the receiver's loss against the genie's on those bits, in
  dB, with its interval from one bootstrap over trials for both. This is
  the receiver's own loss, with the channel common to both. It covers
  delivered frames only; a lost frame is in the verdict, not here.

Records written before the column existed print "-".

The timing error
----------------
A fourth table reads the timing-error meter
(docs/design/payload-ber-genie.md, section 3): each strobe's place in its
transmitted symbol less one half, in the TC and acquisition symbols of the
scored frames that start after the trial's sync (the record's ``tau_n``,
``tau_sum`` and ``tau_ss``).

* ``strobes``: the strobes read, over the trials that have any.
* ``sd within trials``: the spread about each trial's own mean, pooled
  over strobes. This is what the loop's ``2 bn S_e(0) / Kd^2`` predicts.
* ``bias``: the trials' means, least and greatest. A 5 s trial's mean
  carries the loop's slow wander, so they scatter about zero.

Records written before the columns existed print "-".

The finder
----------
A fifth table asks whether a receiver finds its own frames. From the lock
on, dp_s415_find_frame() (native/tests/dp_s415_test.h) reads the decisions
alone; the truth only judges the place it gives.

* ``frames``: scored frames whose opening comes after the lock.
* ``in place``: found where the truth has them.
* ``missed``, ``misplaced``: not found, and found elsewhere. Both are lost
  frames. ``allowed``: the most of the two that the predicted miss rate (the
  record's ``find_p_miss``) gives with a chance of 5 % or more over these
  frames; the verdict fails on one more. ``false``: a frame found where none
  was sent.
* ``FECF failed``: found in place, with a bit error the check caught.
* ``frame error rate``: missed, misplaced and FECF failed, over ``frames``,
  with its interval over trials.
* ``neighbors' lag``: of the frames too short for their lag to be detected,
  read at the lag their neighbors share, how many the finder put at that
  same lag.

A line under the table counts the frames ``read where the finder put them``:
neither their own symbols nor their neighbors gave a lag, and the finder
placed them by the known bits alone. They are in the error rates, at that
place. A frame the finder did not place either stays ``unaligned``.

Records written before the columns existed print "-".

The interval
------------
Errors cluster inside a trial (a lost frame is a block of errors, a slip
is a burst), so a binomial or Wilson interval over bits is far too narrow. The
95% interval is a cluster bootstrap over TRIALS: resample the trials with
replacement and take the ratio of summed errors to summed bits, 10000
times, then the 2.5th and 97.5th percentiles. The generator is seeded, so
the table is reproducible. A loss interval is the BER interval mapped
through the theory curve.

Where no frame failed, or every one did, each resample gives the same rate
and the bootstrap's interval has no width. The frame error rate's is then
the exact one (`BerMeter.interval`) for that many TRIALS with no failure in
them: 0 to the one-sided 95% limit, or the same mirrored. Frames of one trial
share a lock and can fail together, so counting them would claim too much. The
trials have seeds of their own, and with about the same number of frames in
each, the rate of failed frames is not above the rate of trials with one.
The interval also has no width where every trial has the same rate between 0
and 1, such as a single trial with 1 of 10 frames failed. That one is printed
as it is: read it as no interval, not as a certain rate.
"""

from __future__ import annotations

import argparse
import csv
import glob
import math
import os
import re
import sys
from collections import defaultdict

import numpy as np

from doppler.ber import BerMeter, ber_loss_db

NAME = re.compile(r"s(\d+)_e(\d+)\.csv$")
B = 10000
# Keys of the provenance line that must agree across every record.
SAME = ("harness", "build", "t0_s", "secs")


class RefusedError(ValueError):
    """The record set cannot be summed into one table."""


START_BITS = 16  # DP_CCSDS_415_START_BITS, the start sequence's length


def read_trial(path: str) -> tuple[dict[str, str], dict[str, float]] | None:
    """Return one trial's provenance and totals, or None if empty/refused."""
    with open(path) as f:
        head = f.readline()
        if not head.startswith("#"):
            return None
        meta = dict(re.findall(r'(\w+)=("[^"]*"|\S+)', head))
        reader = csv.DictReader(f)
        rows = list(reader)
    t: dict[str, float] = defaultdict(float)
    t["has_slips"] = "n_slips" in (reader.fieldnames or [])
    t["has_deliv"] = "delivered" in (reader.fieldnames or [])
    t["has_decl"] = (
        "pre_decl" in (reader.fieldnames or []) and "t_decl_s" in meta
    )
    t["t_decl"] = float(meta.get("t_decl_s", "nan"))
    t["seed"] = int(meta.get("seed", "-1"))
    t["fc"] = float(meta.get("fc_ghz", "nan"))
    t["t_sync"] = float(meta.get("t_sync_s", "nan"))
    t["has_lag"] = int(meta.get("has_lag", "0"))
    t["t0"] = float(meta.get("t0_s", "nan"))
    t["has_genie"] = "genie_errors" in (reader.fieldnames or [])
    t["has_tau"] = "tau_n" in (reader.fieldnames or [])
    t["has_find"] = "findable" in (reader.fieldnames or [])
    t["w_false"] = int(meta.get("find_false", "0"))
    p_miss = float(meta.get("find_p_miss", "0"))
    for r in rows:
        nb, ne = int(r["n_payload_bits"]), int(r["n_errors"])
        nm, nc = int(r["n_mapped"]), int(r["n_err_complement"])
        reason = r["reason"]
        if t["has_find"] and r["findable"] == "1":
            found, right = r["found"] == "1", r["found_right"] == "1"
            t["w_n"] += 1
            t["w_exp"] += p_miss
            t["w_right"] += right
            t["w_miss"] += not found
            t["w_off"] += found and not right
            t["w_fecf"] += right and r["fecf"] != "1"
            if r["aligned"] == "2":
                t["w_btw"] += 1
                t["w_btw_same"] += found and r["found_lag"] == r["lag_frame"]
            t["w_read"] += r["aligned"] == "3"
        # The first N payload symbols after the gap (plan amendment D);
        # absent from records written before the column existed.
        fb = int(r.get("n_first_bits") or 0)
        fe = int(r.get("n_first_errors") or 0)
        fm = int(r.get("n_first_mapped") or 0)
        ab = int(r.get("n_acq_bits") or 0)
        ae = int(r.get("n_acq_errors") or 0)
        am = int(r.get("n_acq_mapped") or 0)
        if reason in ("scored", "no_output"):
            if t["has_genie"]:
                t["g_bits"] += nb
                t["g_err"] += int(r["genie_errors"])
            t["bits"] += nb
            t["undelivered"] += nb - nm
            t["no_out"] += reason == "no_output"
            # A NaN t_sync (never synced) compares false, so every frame
            # of such a trial falls after sync: the side that fails.
            t["no_out_after_sync"] += reason == "no_output" and not (
                float(r["t_start_s"]) < t["t_sync"]
            )
            t["f_bits"] += fb
            t["f_undelivered"] += fb - fm
            t["f_err"] += fe
            t["a_bits"] += ab
            t["a_undelivered"] += ab - am
            t["a_err"] += ae
        if reason == "unaligned":
            t["sent"] += 1
            t["unaligned"] += 1
            t["lost_pre_sync"] += float(r["t_start_s"]) < t["t_sync"]
        if reason == "scored" and t["has_deliv"]:
            t["sent"] += 1
            se = int(r["start_errors"])
            t["st0"] += se == 0
            t["st2"] += se <= 2
            if t["has_decl"]:
                pre = r["pre_decl"] == "1"
                t["pre_decl"] += pre
                t["pre_decl_deliv"] += pre and r["delivered"] == "1"
                t["inv_after"] += r["inverted"] == "1"
            # Same NaN rule: a never-synced trial's lost frames are all
            # after sync.
            # A frame lost only because the finder did not place it is judged
            # as a miss, whenever it starts.
            unplaced = (
                t["has_find"]
                and r["findable"] == "1"
                and r["found_right"] != "1"
                and int(r["payload_errors"]) <= int(r["loss_bound"])
            )
            t["w_lost"] += unplaced
            if (
                r["delivered"] != "1"
                and not unplaced
                and float(r["t_start_s"]) < t["t_sync"]
            ):
                t["lost_pre_sync"] += 1
            if r["delivered"] == "1":
                t["deliv"] += 1
                t["dl_bits"] += nb
                t["dl_err"] += int(r["payload_errors"])
                if t["has_genie"]:
                    t["dg_err"] += int(r["genie_errors"])
        if reason == "scored":
            if t["has_tau"]:
                t["tau_n"] += int(r["tau_n"])
                t["tau_s1"] += float(r["tau_sum"])
                t["tau_s2"] += float(r["tau_ss"])
            t["slips"] += int(r.get("n_slips") or 0)
            gd = float(r.get("gap_drift") or "nan")
            if not math.isnan(gd):
                t["gd_n"] += 1
                t["gd_ss"] += gd * gd
                t["gd_max"] = max(t["gd_max"], abs(gd))
            t["d_bits"] += nm
            t["d_err"] += ne
            t["pb_n"] += float(r["floor_n_mapped_pb"])
        if reason == "pre-T0":
            t["pre_bits"] += nm
            t["pre_err"] += min(ne, nc)
    t["err"] = t["d_err"] + t["undelivered"]
    # The start sequence's expectation at this trial's own delivered error
    # rate: P(at most k of its 16 bits wrong), times the frames sent.
    p = t["dl_err"] / t["dl_bits"] if t["dl_bits"] else math.nan
    terms = [
        math.comb(START_BITS, k) * p**k * (1 - p) ** (START_BITS - k)
        for k in range(3)
    ]
    t["st0_exp"] = t["sent"] * terms[0]
    t["st2_exp"] = t["sent"] * sum(terms)
    return meta, t


def ratio_ci(err: list[float], bits: list[float], seed: int) -> tuple:
    """Ratio of sums and its 95% cluster-bootstrap interval over trials."""
    e, b = np.asarray(err, float), np.asarray(bits, float)
    if len(e) == 0 or b.sum() == 0:
        return math.nan, math.nan, math.nan
    rng = np.random.default_rng(seed)
    idx = rng.integers(0, len(e), size=(B, len(e)))
    r = e[idx].sum(1) / np.maximum(b[idx].sum(1), 1)
    return (
        float(e.sum() / b.sum()),
        float(np.percentile(r, 2.5)),
        float(np.percentile(r, 97.5)),
    )


def loss_db(esn0_db: float, ber: float) -> float:
    """Es/N0 (dB) lost against uncoded BPSK theory at this BER."""
    return ber_loss_db(2, esn0_db, float(ber))


def loss_gap_ci(
    e_rx: list[float],
    e_g: list[float],
    bits: list[float],
    esn0_db: float,
    seed: int,
) -> tuple:
    """Receiver's loss less the genie's on the same bits, and its 95%
    interval: one cluster bootstrap over trials resamples both, so the
    channel they share cancels in each draw."""
    a, g, b = (np.asarray(v, float) for v in (e_rx, e_g, bits))
    if len(b) == 0 or b.sum() == 0:
        return math.nan, math.nan, math.nan
    rng = np.random.default_rng(seed)
    idx = rng.integers(0, len(b), size=(B, len(b)))
    nb = np.maximum(b[idx].sum(1), 1)
    gap = [
        loss_db(esn0_db, x) - loss_db(esn0_db, y)
        for x, y in zip(a[idx].sum(1) / nb, g[idx].sum(1) / nb)
    ]
    return (
        loss_db(esn0_db, a.sum() / b.sum())
        - loss_db(esn0_db, g.sum() / b.sum()),
        float(np.nanpercentile(gap, 2.5)),
        float(np.nanpercentile(gap, 97.5)),
    )


def genie_fields(db: int, ts: list[dict[str, float]]) -> dict[str, object]:
    """The third table's fields over one level's trials."""
    if not all(t["has_genie"] for t in ts):
        return {"genie_ok": False}
    g, g_lo, g_hi = ratio_ci(
        [t["g_err"] for t in ts], [t["g_bits"] for t in ts], db + 7000
    )
    gap, gap_lo, gap_hi = loss_gap_ci(
        [t["dl_err"] for t in ts],
        [t["dg_err"] for t in ts],
        [t["dl_bits"] for t in ts],
        db,
        db + 8000,
    )
    dl_bits = sum(t["dl_bits"] for t in ts)
    return {
        "genie_ok": True,
        "genie": g,
        "genie_lo": g_lo,
        "genie_hi": g_hi,
        "genie_loss": loss_db(db, g),
        "genie_loss_lo": loss_db(db, g_lo),
        "genie_loss_hi": loss_db(db, g_hi),
        "dl_bits_all": dl_bits,
        "rx_on_dl": sum(t["dl_err"] for t in ts) / dl_bits
        if dl_bits
        else math.nan,
        "genie_on_dl": sum(t["dg_err"] for t in ts) / dl_bits
        if dl_bits
        else math.nan,
        "gap": gap,
        "gap_lo": gap_lo,
        "gap_hi": gap_hi,
    }


def timing_fields(ts: list[dict[str, float]]) -> dict[str, object]:
    """The fourth table's fields over one level's trials."""
    if not all(t["has_tau"] for t in ts):
        return {"tau_ok": False}
    rd = [t for t in ts if t["tau_n"]]
    n = sum(t["tau_n"] for t in rd)
    # each trial's spread about its own mean, as a sum of squares
    within = sum(t["tau_s2"] - t["tau_s1"] ** 2 / t["tau_n"] for t in rd)
    bias = [t["tau_s1"] / t["tau_n"] for t in rd]
    return {
        "tau_ok": True,
        "tau_n": n,
        "tau_trials": len(rd),
        "tau_sd": math.sqrt(within / n) if n else math.nan,
        "tau_bias_lo": min(bias) if bias else math.nan,
        "tau_bias_hi": max(bias) if bias else math.nan,
    }


FIND = (
    "w_n", "w_right", "w_miss", "w_off", "w_false", "w_fecf", "w_btw",
    "w_btw_same", "w_lost", "w_exp", "w_read",
)  # fmt: skip
#: Their columns in the per-trial file, in the same order.
FIND_COLS = (
    "find_frames", "find_in_place", "find_missed", "find_misplaced",
    "find_false", "find_fecf_failed", "find_neighbors", "find_neighbors_same",
    "find_lost", "find_expected_misses", "find_read",
)  # fmt: skip
# zip(strict=True) is 3.10+; the floor is 3.9, so check by hand.
assert len(FIND) == len(FIND_COLS)
MISS_CONF = 0.95


def misses_allowed(expected: float) -> int:
    """The most misses a predicted count gives with a chance of 5 % or more.

    The frames are many and each one's chance is small, so their number is
    Poisson: the largest ``k`` with ``P(X >= k) >= 1 - MISS_CONF``."""
    if expected <= 0:
        return 0
    k, tail = 0, 1.0
    while True:
        # In logs: exp(-expected) alone is 0 past about 745.
        log_p = k * math.log(expected) - expected - math.lgamma(k + 1)
        tail -= math.exp(log_p)
        if tail < 1 - MISS_CONF:
            return k
        k += 1


def fer_ci(ts: list[dict[str, float]], seed: int) -> tuple:
    """The frame error rate and its 95 % interval ("The interval")."""
    bad = [t["w_miss"] + t["w_off"] + t["w_fecf"] for t in ts]
    n = [t["w_n"] for t in ts]
    fer, lo, hi = ratio_ci(bad, n, seed)
    if fer in (0.0, 1.0):  # over trials, not frames: "The interval"
        trials = sum(k > 0 for k in n)
        limit = min(BerMeter(conf=0.95).interval(0, trials).hi, 1.0)
        lo, hi = (0.0, limit) if fer == 0.0 else (1.0 - limit, 1.0)
    return fer, lo, hi


def find_fields(ts: list[dict[str, float]], db: int) -> dict[str, object]:
    """The fifth table's fields over the trials of the level ``db``."""
    if not all(t["has_find"] for t in ts):
        return {"find_ok": False}
    r = {k: sum(t[k] for t in ts) for k in FIND}
    fer, lo, hi = fer_ci(ts, db + 5000)
    return r | {
        "find_ok": True,
        "w_allowed": misses_allowed(r["w_exp"]),
        "w_fer": fer,
        "w_fer_lo": lo,
        "w_fer_hi": hi,
    }


def print_find_table(rows: dict[int, dict]) -> None:
    """Print the finder's table (module docstring, "The finder")."""
    print(
        "| Es/N0 dB | frames | in place | missed | misplaced | allowed "
        "| false | FECF failed | frame error rate [95% CI] | neighbors' lag |"
    )
    print("|" + "---|" * 10)
    for db, r in rows.items():
        if not r["find_ok"]:
            print(f"| {db} " + "| - " * 9 + "|")
            continue
        fer = (
            f"{r['w_fer']:.3g} [{r['w_fer_lo']:.3g}, {r['w_fer_hi']:.3g}]"
            if r["w_n"]
            else "-"
        )
        print(
            f"| {db} | "
            + " | ".join(str(int(r[k])) for k in FIND[:4])
            + f" | {r['w_allowed']} | {int(r['w_false'])} | {int(r['w_fecf'])}"
            + f" | {fer} | {int(r['w_btw_same'])} of {int(r['w_btw'])} |"
        )
    read = [
        f"{int(r['w_read'])} at {db} dB"
        for db, r in rows.items()
        if r["find_ok"]
    ]
    if read:
        print("\nRead where the finder put them: " + ", ".join(read))
    print()


def print_timing_table(rows: dict[int, dict]) -> None:
    """Print the meter's table (module docstring, "The timing error")."""
    print(
        "| Es/N0 dB | trials | strobes | sd within trials "
        "| bias, least / most |"
    )
    print("|" + "---|" * 5)
    for db, r in rows.items():
        if not r["tau_ok"]:
            print(f"| {db} | - | - | - | - |")
            continue
        print(
            f"| {db} | {r['tau_trials']} | {int(r['tau_n'])} "
            f"| {r['tau_sd']:.4f} "
            f"| {r['tau_bias_lo']:+.4f} / {r['tau_bias_hi']:+.4f} |"
        )
    print()


def print_genie_table(rows: dict[int, dict]) -> None:
    """Print the genie's table (module docstring, "The genie")."""
    print(
        "| Es/N0 dB | genie BER [95% CI] | genie loss dB [CI] "
        "| delivered bits | rx / genie BER on them | rx - genie dB [CI] |"
    )
    print("|" + "---|" * 6)
    for db, r in rows.items():
        if not r["genie_ok"]:
            print(f"| {db} | - | - | - | - | - |")
            continue
        print(
            f"| {db} | {r['genie']:.3g} [{r['genie_lo']:.3g}, "
            f"{r['genie_hi']:.3g}] "
            f"| {r['genie_loss']:.2f} [{r['genie_loss_lo']:.2f}, "
            f"{r['genie_loss_hi']:.2f}] "
            f"| {int(r['dl_bits_all'])} "
            f"| {r['rx_on_dl']:.3g} / {r['genie_on_dl']:.3g} "
            f"| {r['gap']:.2f} [{r['gap_lo']:.2f}, {r['gap_hi']:.2f}] |"
        )
    print()


def load(
    dirs: list[str], carrier: float | None = None
) -> dict[int, list[dict[str, float]]]:
    """Read every record under DIRs, refusing a set that cannot be summed.

    With ``carrier`` (GHz), keep that carrier's trials only. The records
    left out are still read and held to one build and no duplicate."""
    by_snr: dict[int, list[dict[str, float]]] = defaultdict(list)
    seen: set[tuple[int, int]] = set()
    ref: dict[str, str] | None = None
    for d in dirs:
        for p in sorted(glob.glob(os.path.join(d, "s*_e*.csv"))):
            m = NAME.search(p)
            if not m:
                continue
            key = (int(m.group(1)), int(m.group(2)))
            if key in seen:
                raise RefusedError(
                    f"seed {key[0]} at {key[1]} dB appears twice"
                )
            seen.add(key)
            got = read_trial(p)
            if got is None:
                raise RefusedError(f"{p}: empty or refused; read its .err")
            meta, t = got
            sub = {k: meta.get(k, "") for k in SAME}
            if ref is None:
                ref = sub
            elif sub != ref:
                raise RefusedError(f"{p}: {sub} differs from {ref}")
            if carrier is None or math.isclose(t["fc"], carrier, abs_tol=1e-6):
                by_snr[key[1]].append(t)
    if carrier is not None and not by_snr:
        raise RefusedError(f"no record at {carrier:g} GHz")
    return by_snr


def summarize(
    dirs: list[str], carrier: float | None = None
) -> dict[int, dict[str, float]]:
    """One dict of table fields per SNR (dB), at one carrier if given."""
    out = {}
    for db, ts in sorted(load(dirs, carrier).items()):
        ber, lo, hi = ratio_ci(
            [t["err"] for t in ts], [t["bits"] for t in ts], db
        )
        fe, fb, re_, rb = [], [], [], []
        for t in ts:
            e_all = t["d_err"] + t["undelivered"]
            e_f = t["f_err"] + t["f_undelivered"]
            fe.append(e_f)
            fb.append(t["f_bits"])
            re_.append(e_all - e_f)
            rb.append(t["bits"] - t["f_bits"])
        f, f_lo, f_hi = ratio_ci(fe, fb, db + 3000)
        a, a_lo, a_hi = ratio_ci(
            [t["a_err"] + t["a_undelivered"] for t in ts],
            [t["a_bits"] for t in ts],
            db + 5000,
        )
        rr, r_lo, r_hi = ratio_ci(re_, rb, db + 4000)
        bd, bd_lo, bd_hi = ratio_ci(
            [t["dl_err"] for t in ts], [t["dl_bits"] for t in ts], db + 6000
        )
        d_bits = sum(t["d_bits"] for t in ts)
        decl = [t["t_decl"] for t in ts if not math.isnan(t["t_decl"])]
        out[db] = (
            {
                "trials": len(ts),
                "bits": sum(t["bits"] for t in ts),
                "errors": sum(t["err"] for t in ts),
                "ber": ber,
                "ci_lo": lo,
                "ci_hi": hi,
                "theory": sum(t["pb_n"] for t in ts) / d_bits
                if d_bits
                else math.nan,
                "no_out": sum(t["no_out"] for t in ts),
                "slipped": (
                    str(sum(t["slips"] > 0 for t in ts))
                    if all(t["has_slips"] for t in ts)
                    else "-"
                ),
                "gap_drift": (
                    f"{math.sqrt(sum(t['gd_ss'] for t in ts) / gd_n):.3g}"
                    f" / {max(t['gd_max'] for t in ts):.3g}"
                    if (gd_n := sum(t["gd_n"] for t in ts))
                    else "-"
                ),
                "deliv_ok": all(t["has_deliv"] for t in ts),
                "ber_deliv": bd,
                "bd_lo": bd_lo,
                "bd_hi": bd_hi,
                # Observed and expected over the same trials: those with a
                # delivered frame, the ones a delivered error rate exists for.
                "st0": sum(t["st0"] for t in ts if t["dl_bits"]),
                "st0_exp": sum(t["st0_exp"] for t in ts if t["dl_bits"]),
                "st2": sum(t["st2"] for t in ts if t["dl_bits"]),
                "st2_exp": sum(t["st2_exp"] for t in ts if t["dl_bits"]),
                "decl_ok": all(t["has_decl"] for t in ts),
                "pre_decl": sum(t["pre_decl"] for t in ts),
                "pre_decl_deliv": sum(t["pre_decl_deliv"] for t in ts),
                "t_decl_max": max(decl) if decl else math.nan,
                "loss": loss_db(db, ber),
                "loss_lo": loss_db(db, lo),
                "loss_hi": loss_db(db, hi),
                "pre_err": sum(t["pre_err"] for t in ts),
                "pre_bits": sum(t["pre_bits"] for t in ts),
                "ber_delivered": (
                    sum(t["d_err"] for t in ts) / d_bits
                    if d_bits
                    else math.nan
                ),
                "first": f,
                "first_lo": f_lo,
                "first_hi": f_hi,
                "rest": rr,
                "rest_lo": r_lo,
                "rest_hi": r_hi,
                "acq": a,
                "acq_lo": a_lo,
                "acq_hi": a_hi,
            }
            | sync_fields(ts)
            | genie_fields(db, ts)
            | timing_fields(ts)
            | find_fields(ts, db)
        )
    for r in out.values():
        r["fails"] = verdict(r)
    return out


def verdict(r: dict) -> list[str]:
    """The acceptance's nonzero counts at one level; empty means PASS.

    Scoring opens at max(T0, the trial's sync), so a frame lost before sync
    does not count; a trial that never synced always does."""
    if not (r["deliv_ok"] and r["decl_ok"]):
        return ["record cannot be judged"]
    lost = r["sent"] - r["deliv"] - r["lost_pre_sync"]
    misses, allowed = 0.0, 0
    if r["find_ok"]:
        lost -= r["w_lost"]
        misses, allowed = r["w_miss"] + r["w_off"], r["w_allowed"]
    counts = {
        "lost after sync": lost,
        "no output after sync": r["no_out_after_sync"],
        "never synced": r["never"],
        "undeclared": r["undeclared"],
        "inv after decl": r["inv_after"],
    }
    fails = [f"{k} {int(v)}" for k, v in counts.items() if v]
    if r["find_ok"] and r["w_false"]:
        fails.append(f"false frames {int(r['w_false'])}")
    if misses > allowed:
        fails.append(f"finder misses {int(misses)}, allowed {allowed}")
    return fails


def write_per_trial(
    path: str, dirs: list[str], carrier: float | None = None
) -> None:
    """One CSV row per trial: the committed form of a run's records."""
    cols = [
        "seed", "esn0_db", "fc_ghz", "t_sync_s", "t_decl_s", "frames",
        "delivered", "delivered_bits", "delivered_errors", "start_exact",
        "start_exact_expect", "start_within2", "start_within2_expect",
        "slips", "gap_drift_rms", "pre_decl", "inverted_after_decl",
        "t0_s", "lost_before_sync", "no_output", "no_output_after_sync",
        "has_lag", "genie_bits", "genie_errors", "genie_delivered_errors",
        "tau_n", "tau_sum", "tau_ss", "unaligned", *FIND_COLS,
    ]  # fmt: skip
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(cols)
        for db, ts in sorted(load(dirs, carrier).items()):
            for t in sorted(ts, key=lambda t: t["seed"]):
                gd = (
                    math.sqrt(t["gd_ss"] / t["gd_n"])
                    if t["gd_n"]
                    else math.nan
                )
                w.writerow(
                    [
                        int(t["seed"]),
                        db,
                        t["fc"],
                        t["t_sync"],
                        t["t_decl"],
                        int(t["sent"]),
                        int(t["deliv"]),
                        int(t["dl_bits"]),
                        int(t["dl_err"]),
                        int(t["st0"]),
                        f"{t['st0_exp']:.2f}",
                        int(t["st2"]),
                        f"{t['st2_exp']:.2f}",
                        int(t["slips"]),
                        f"{gd:.4f}",
                        int(t["pre_decl"]),
                        int(t["inv_after"]),
                        t["t0"],
                        int(t["lost_pre_sync"]),
                        int(t["no_out"]),
                        int(t["no_out_after_sync"]),
                        int(t["has_lag"]),
                        *(
                            [
                                int(t["g_bits"]),
                                int(t["g_err"]),
                                int(t["dg_err"]),
                            ]
                            if t["has_genie"]
                            else ["", "", ""]
                        ),
                        *(
                            [
                                int(t["tau_n"]),
                                f"{t['tau_s1']:.9g}",
                                f"{t['tau_s2']:.9g}",
                            ]
                            if t["has_tau"]
                            else ["", "", ""]
                        ),
                        int(t["unaligned"]),
                        *(
                            f"{t[k]:.6g}" if t["has_find"] else ""
                            for k in FIND
                        ),
                    ]
                )


def sync_fields(ts: list[dict[str, float]]) -> dict[str, object]:
    """The second table's fields over one level's trials.

    Each trial is a dict with ``seed``, ``t_sync``, ``t_decl``, ``t0``,
    ``has_lag``, ``sent``, ``deliv``, ``lost_pre_sync``,
    ``no_out_after_sync``, ``inv_after`` and ``unaligned`` (NaN when the
    record does not say): read_trial's form, or one per-trial row read back
    by judge."""
    ok = [t["t_sync"] for t in ts if not math.isnan(t["t_sync"])]
    return {
        "sent": sum(t["sent"] for t in ts),
        "deliv": sum(t["deliv"] for t in ts),
        "unaligned": sum(t["unaligned"] for t in ts),
        "never": sum(not t["has_lag"] or math.isnan(t["t_sync"]) for t in ts),
        "undeclared": sum(math.isnan(t["t_decl"]) for t in ts),
        "inv_after": sum(t["inv_after"] for t in ts),
        "t_sync_med": float(np.median(ok)) if ok else math.nan,
        "t_sync_p95": float(np.percentile(ok, 95)) if ok else math.nan,
        "t_sync_max": max(ok) if ok else math.nan,
        "sync_after_t0": sum(t["t_sync"] > t["t0"] for t in ts),
        "decl_after_t0": sum(t["t_decl"] > t["t0"] for t in ts),
        "lost_pre_sync": sum(t["lost_pre_sync"] for t in ts),
        "no_out_after_sync": sum(t["no_out_after_sync"] for t in ts),
        "pre_sync_seeds": sorted(
            int(t["seed"]) for t in ts if t["lost_pre_sync"]
        ),
    }


def print_carriers(fcs: set[float]) -> None:
    """Name the carriers the tables below cover."""
    names = ", ".join(f"{fc:g} GHz" for fc in sorted(fcs))
    print(f"Carrier: {names}{' (pooled)' if len(fcs) > 1 else ''}\n")


def judge(path: str) -> tuple[dict[int, dict], set[float]]:
    """The second table's fields per level, from a per-trial CSV, and the
    carriers it holds."""
    by_db: dict[int, list[dict[str, float]]] = defaultdict(list)
    fcs = set()
    if not os.path.isfile(path):
        raise RefusedError(f"{path}: not a file")
    with open(path, newline="") as f:
        for c in csv.DictReader(f):
            fcs.add(float(c["fc_ghz"]))
            by_db[int(c["esn0_db"])].append(
                {
                    "seed": int(c["seed"]),
                    "t_sync": float(c["t_sync_s"]),
                    "t_decl": float(c["t_decl_s"]),
                    "t0": float(c["t0_s"]),
                    "has_lag": int(c["has_lag"]),
                    "sent": int(c["frames"]),
                    "deliv": int(c["delivered"]),
                    "lost_pre_sync": int(c["lost_before_sync"]),
                    "no_out_after_sync": int(c["no_output_after_sync"]),
                    "inv_after": int(c["inverted_after_decl"]),
                    "unaligned": float(c.get("unaligned") or "nan"),
                    "has_find": bool(c.get("find_frames")),
                }
                | {
                    k: float(c.get(name) or 0)
                    for k, name in zip(FIND, FIND_COLS)
                }
            )
    out = {}
    for db, ts in sorted(by_db.items()):
        r = sync_fields(ts) | find_fields(ts, db)
        r |= {"deliv_ok": True, "decl_ok": True}
        r["fails"] = verdict(r)
        out[db] = r
    if not out:
        raise RefusedError(f"{path}: no trial in it")
    return out, fcs


def print_sync_table(rows: dict[int, dict]) -> int:
    """Print the second table and the verdict; return the exit status."""
    print(
        "| Es/N0 dB | lost | unaligned | lost before sync | seeds "
        "| lost after sync | lost to the finder "
        "| t_sync p50 / p95 / max s | synced after T0 "
        "| declared after T0 "
        "| no output after sync | never synced | verdict |"
    )
    print("|" + "---|" * 13)
    for db, r in rows.items():
        lost = int(r["sent"] - r["deliv"])
        pre = int(r["lost_pre_sync"])
        by_find = int(r["w_lost"]) if r["find_ok"] else 0
        un = "-" if math.isnan(r["unaligned"]) else int(r["unaligned"])
        seeds = ", ".join(str(s) for s in r["pre_sync_seeds"]) or "-"
        print(
            f"| {db} | {lost} | {un} | {pre} | {seeds} "
            f"| {lost - pre - by_find} | {by_find} "
            f"| {r['t_sync_med']:.3f} / {r['t_sync_p95']:.3f} / "
            f"{r['t_sync_max']:.3f} "
            f"| {int(r['sync_after_t0'])} | {int(r['decl_after_t0'])} "
            f"| {int(r['no_out_after_sync'])} | {r['never']} "
            f"| {'FAIL: ' + '; '.join(r['fails']) if r['fails'] else 'PASS'} |"
        )
    failed = not rows or any(r["fails"] for r in rows.values())
    print()
    for db, r in rows.items():
        for f in r["fails"]:
            print(f"FAIL {db} dB: {f}")
    print(f"verdict: {'FAIL' if failed else 'PASS'}")
    return int(failed)


def main(args: list[str]) -> int:
    """Print both tables and the verdict; return the exit status."""
    ap = argparse.ArgumentParser(
        prog="summarize_payload_ber.py",
        description="Summarize the payload-BER sweep.",
        allow_abbrev=False,
    )
    ap.add_argument("--carrier", type=float, metavar="GHZ")
    ap.add_argument("--per-trial", metavar="FILE")
    ap.add_argument("--judge", metavar="FILE")
    ap.add_argument("dirs", nargs="*", metavar="DIR")
    a = ap.parse_intermixed_args(args)
    if a.judge is not None:
        if a.dirs or a.per_trial is not None or a.carrier is not None:
            ap.error("--judge reads one per-trial file and takes nothing else")
        judged, fcs = judge(a.judge)
        print_carriers(fcs)
        return print_sync_table(judged)
    if not a.dirs:
        ap.error("no DIR given")
    for d in a.dirs:
        if not os.path.isdir(d):
            raise RefusedError(f"{d}: not a directory")
        if not any(map(NAME.search, glob.glob(os.path.join(d, "*")))):
            raise RefusedError(f"{d}: no record in it")
    by_snr = load(a.dirs, a.carrier)
    if a.per_trial is not None:
        write_per_trial(a.per_trial, a.dirs, a.carrier)
    rows = summarize(a.dirs, a.carrier)
    print_carriers({t["fc"] for ts in by_snr.values() for t in ts})
    print(
        "| Es/N0 dB | trials | frames | delivered | ber_deliv [CI] "
        "| start =0 obs/exp | start <=2 obs/exp "
        "| bits | errors | BER [95% CI] | theory "
        "| ber_delivered | no_out | never | slipped | gap_drift rms / max "
        "| inv after decl | undeclared | pre-decl deliv/sent "
        "| t_decl max s | loss dB [CI] "
        "| acq [CI] | first_N [CI] | rest [CI] "
        "| pre-T0 err/bits | t_sync median s |"
    )
    print("|" + "---|" * 26)
    for db, r in rows.items():
        if r["deliv_ok"]:
            fr = (
                f"| {int(r['sent'])} | {int(r['deliv'])} "
                f"| {r['ber_deliv']:.3g} [{r['bd_lo']:.3g}, "
                f"{r['bd_hi']:.3g}] "
                f"| {int(r['st0'])}/{r['st0_exp']:.1f} "
                f"| {int(r['st2'])}/{r['st2_exp']:.1f} "
            )
        else:
            fr = "| - | - | - | - | - "
        if r["decl_ok"]:
            dc = (
                f"| {int(r['inv_after'])} | {int(r['undeclared'])} "
                f"| {int(r['pre_decl_deliv'])}/{int(r['pre_decl'])} "
                f"| {r['t_decl_max']:.3f} "
            )
        else:
            dc = "| - | - | - | - "
        print(
            f"| {db} | {r['trials']} "
            + fr
            + f"| {int(r['bits'])} | {int(r['errors'])} "
            f"| {r['ber']:.3g} [{r['ci_lo']:.3g}, {r['ci_hi']:.3g}] "
            f"| {r['theory']:.3g} | {r['ber_delivered']:.3g} "
            f"| {int(r['no_out'])} | {r['never']} | {r['slipped']} "
            f"| {r['gap_drift']} "
            + dc
            + f"| {r['loss']:.2f} [{r['loss_lo']:.2f}, {r['loss_hi']:.2f}] "
            f"| {r['acq']:.3g} [{r['acq_lo']:.3g}, {r['acq_hi']:.3g}] "
            f"| {r['first']:.3g} [{r['first_lo']:.3g}, {r['first_hi']:.3g}] "
            f"| {r['rest']:.3g} [{r['rest_lo']:.3g}, {r['rest_hi']:.3g}] "
            f"| {int(r['pre_err'])}/{int(r['pre_bits'])} "
            f"| {r['t_sync_med']:.3f} |"
        )
    print()
    print_genie_table(rows)
    print_timing_table(rows)
    print_find_table(rows)
    return print_sync_table(rows)


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except RefusedError as e:
        print(f"refused: {e}", file=sys.stderr)
        sys.exit(2)

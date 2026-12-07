"""Summarize the payload-BER sweep: one table row per SNR (plan §7).

usage: summarize_payload_ber.py [--per-trial FILE] DIR [DIR ...]

``--per-trial FILE`` also writes one CSV row per trial (seed, SNR, carrier
and that trial's columns below), the form the run's records are committed
in.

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

Pre-T0 frames are acquisition, not tracking: they stay out of the headline.

Each trial is classed by its delivered bits in scored frames:

* ``upright``: delivered BER below 0.25.
* ``inverted``: complemented BER below 0.25 (until #3580 the receiver
  makes no polarity decision, so about half the trials land here).
* ``ambiguous``: anything else, including a trial that delivered nothing.
  An ambiguous trial is NOT inverted: a broken trial near BER 0.5 must not
  be able to leave the diagnostic by being called a sign flip.

Diagnostics beside the headline (none of them is "modulo sign"; each says
what is left IF #3580 resolves polarity on every trial):

* ``ber_noninv``: the headline over every trial that is not inverted, with
  its interval, and the implementation loss it implies (dB of Es/N0 the
  theory curve needs to reach that BER, subtracted from the run's Es/N0).
* ``ber_inv_c``: the inverted trials with their delivered bits complemented
  (undelivered bits still errors). Agreement with ``ber_noninv`` is the
  evidence that an inversion is a pure sign and nothing else.
* ``pre_T0``: the acquisition frames' delivered errors, with inverted
  trials complemented, so the column shows acquisition and not polarity.
* ``ber_delivered``: plan rev 2's reading, delivered bits in scored frames
  only, as delivered. It equals the headline while nothing is undelivered.
* ``no_out``, ``never``, ``inv``, ``amb``: counts of post-T0 no-output
  frames, never-synced trials, inverted and ambiguous trials.
* ``first_N``, ``rest``: the error rate of the first N payload symbols
  after each frame's code-only gap (N in the record's header, one decay
  time of the timing loop) and of the rest of the frame, each with its
  interval. Every trial counts, read in its own orientation (an inverted
  trial complemented), undelivered bits still errors. Matt's recovery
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
  tracked from the last placed frame's (a flywheel on the truth, the
  meter's one declared deviation); it is delivered when its payload, read
  in the trial's orientation with undelivered bits as errors, holds at most
  its own bound k(n), the record's ``loss_bound`` (the trial's
  PBT_FALSE_LOSS says how it is set). ``ber_deliv`` is over delivered
  frames, with its interval; frames less delivered are the lost frames.
* ``start =0``, ``start <=2``: the 16-bit start sequence read at each scored
  frame's lag, exact and within 2 bit errors, observed against the
  binomial's expectation at each trial's own ``ber_deliv``. Finding a
  16-bit marker at the floor is the marker's rate, not the receiver's; a
  shortfall against the expectation is the receiver's.
* ``theory``: uncoded BPSK Pb at the trial's Es/N0, from the record's own
  ``floor_n_mapped_pb`` column (dp_ber_theory_ser).

The interval
------------
Errors cluster inside a trial (an inverted trial is ~100% errors, a slip is
a burst), so a binomial or Wilson interval over bits is far too narrow. The
95% interval is a cluster bootstrap over TRIALS: resample the trials with
replacement and take the ratio of summed errors to summed bits, 10000
times, then the 2.5th and 97.5th percentiles. The generator is seeded, so
the table is reproducible. A loss interval is the BER interval mapped
through the theory curve.
"""

from __future__ import annotations

import csv
import glob
import math
import os
import re
import sys
from collections import defaultdict
from statistics import NormalDist

import numpy as np

NAME = re.compile(r"s(\d+)_e(\d+)\.csv$")
B = 10000
CLASS_EDGE = 0.25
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
    t["seed"] = int(meta.get("seed", "-1"))
    t["fc"] = float(meta.get("fc_ghz", "nan"))
    t["t_sync"] = float(meta.get("t_sync_s", "nan"))
    t["has_lag"] = int(meta.get("has_lag", "0"))
    for r in rows:
        nb, ne = int(r["n_payload_bits"]), int(r["n_errors"])
        nm, nc = int(r["n_mapped"]), int(r["n_err_complement"])
        reason = r["reason"]
        # The first N payload symbols after the gap (plan amendment D);
        # absent from records written before the column existed.
        fb = int(r.get("n_first_bits") or 0)
        fe = int(r.get("n_first_errors") or 0)
        fm = int(r.get("n_first_mapped") or 0)
        ab = int(r.get("n_acq_bits") or 0)
        ae = int(r.get("n_acq_errors") or 0)
        am = int(r.get("n_acq_mapped") or 0)
        if reason in ("scored", "no_output"):
            t["bits"] += nb
            t["undelivered"] += nb - nm
            t["no_out"] += reason == "no_output"
            t["f_bits"] += fb
            t["f_undelivered"] += fb - fm
            t["f_err"] += fe
            t["f_comp"] += fm - fe
            t["a_bits"] += ab
            t["a_undelivered"] += ab - am
            t["a_err"] += ae
            t["a_comp"] += am - ae
        if reason == "scored" and t["has_deliv"]:
            t["sent"] += 1
            se = int(r["start_errors"])
            t["st0"] += se == 0
            t["st2"] += se <= 2
            if r["delivered"] == "1":
                t["deliv"] += 1
                t["dl_bits"] += nb
                t["dl_err"] += int(r["payload_errors"])
        if reason == "scored":
            t["slips"] += int(r.get("n_slips") or 0)
            gd = float(r.get("gap_drift") or "nan")
            if not math.isnan(gd):
                t["gd_n"] += 1
                t["gd_ss"] += gd * gd
                t["gd_max"] = max(t["gd_max"], abs(gd))
            t["d_bits"] += nm
            t["d_err"] += ne
            t["d_comp"] += nc
            t["pb_n"] += float(r["floor_n_mapped_pb"])
        if reason == "pre-T0":
            t["pre_bits"] += nm
            t["pre_err"] += ne
            t["pre_comp"] += nc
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


def classify(t: dict[str, float]) -> str:
    """upright, inverted or ambiguous, from the delivered scored bits."""
    if t["d_bits"] == 0:
        return "ambiguous"
    if t["d_err"] / t["d_bits"] < CLASS_EDGE:
        return "upright"
    if t["d_comp"] / t["d_bits"] < CLASS_EDGE:
        return "inverted"
    return "ambiguous"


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
    if not 0.0 < ber < 0.5:
        return math.nan
    q = NormalDist().inv_cdf(1.0 - ber)
    return esn0_db - 10.0 * math.log10(q * q / 2.0)


def load(dirs: list[str]) -> dict[int, list[dict[str, float]]]:
    """Read every record under DIRs, refusing a set that cannot be summed."""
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
            by_snr[key[1]].append(t)
    return by_snr


def summarize(dirs: list[str]) -> dict[int, dict[str, float]]:
    """One dict of table fields per SNR (dB)."""
    out = {}
    for db, ts in sorted(load(dirs).items()):
        cls = [classify(t) for t in ts]
        ni = [t for t, c in zip(ts, cls) if c != "inverted"]
        iv = [t for t, c in zip(ts, cls) if c == "inverted"]
        ber, lo, hi = ratio_ci(
            [t["err"] for t in ts], [t["bits"] for t in ts], db
        )
        n, n_lo, n_hi = ratio_ci(
            [t["err"] for t in ni], [t["bits"] for t in ni], db + 1000
        )
        c, c_lo, c_hi = ratio_ci(
            [t["d_comp"] + t["undelivered"] for t in iv],
            [t["bits"] for t in iv],
            db + 2000,
        )
        fe, fb, re_, rb = [], [], [], []
        for t, k in zip(ts, cls):
            e_all = (t["d_comp"] if k == "inverted" else t["d_err"]) + t[
                "undelivered"
            ]
            e_f = (t["f_comp"] if k == "inverted" else t["f_err"]) + t[
                "f_undelivered"
            ]
            fe.append(e_f)
            fb.append(t["f_bits"])
            re_.append(e_all - e_f)
            rb.append(t["bits"] - t["f_bits"])
        f, f_lo, f_hi = ratio_ci(fe, fb, db + 3000)
        a, a_lo, a_hi = ratio_ci(
            [
                (t["a_comp"] if k == "inverted" else t["a_err"])
                + t["a_undelivered"]
                for t, k in zip(ts, cls)
            ],
            [t["a_bits"] for t in ts],
            db + 5000,
        )
        rr, r_lo, r_hi = ratio_ci(re_, rb, db + 4000)
        bd, bd_lo, bd_hi = ratio_ci(
            [t["dl_err"] for t in ts], [t["dl_bits"] for t in ts], db + 6000
        )
        d_bits = sum(t["d_bits"] for t in ts)
        ok = [t["t_sync"] for t in ts if not math.isnan(t["t_sync"])]
        out[db] = {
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
            "never": sum(
                not t["has_lag"] or math.isnan(t["t_sync"]) for t in ts
            ),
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
            "sent": sum(t["sent"] for t in ts),
            "deliv": sum(t["deliv"] for t in ts),
            "ber_deliv": bd,
            "bd_lo": bd_lo,
            "bd_hi": bd_hi,
            # Observed and expected over the same trials: those with a
            # delivered frame, the ones a delivered error rate exists for.
            "st0": sum(t["st0"] for t in ts if t["dl_bits"]),
            "st0_exp": sum(t["st0_exp"] for t in ts if t["dl_bits"]),
            "st2": sum(t["st2"] for t in ts if t["dl_bits"]),
            "st2_exp": sum(t["st2_exp"] for t in ts if t["dl_bits"]),
            "inv": cls.count("inverted"),
            "amb": cls.count("ambiguous"),
            "ber_noninv": n,
            "noninv_lo": n_lo,
            "noninv_hi": n_hi,
            "loss": loss_db(db, n),
            "loss_lo": loss_db(db, n_lo),
            "loss_hi": loss_db(db, n_hi),
            "ber_inv_c": c,
            "inv_c_lo": c_lo,
            "inv_c_hi": c_hi,
            "pre_err": sum(
                t["pre_comp"] if k == "inverted" else t["pre_err"]
                for t, k in zip(ts, cls)
            ),
            "pre_bits": sum(t["pre_bits"] for t in ts),
            "ber_delivered": (
                sum(t["d_err"] for t in ts) / d_bits if d_bits else math.nan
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
            "t_sync_med": float(np.median(ok)) if ok else math.nan,
        }
    return out


def write_per_trial(path: str, dirs: list[str]) -> None:
    """One CSV row per trial: the committed form of a run's records."""
    cols = [
        "seed", "esn0_db", "fc_ghz", "class", "t_sync_s", "frames",
        "delivered", "delivered_bits", "delivered_errors", "start_exact",
        "start_exact_expect", "start_within2", "start_within2_expect",
        "slips", "gap_drift_rms",
    ]  # fmt: skip
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(cols)
        for db, ts in sorted(load(dirs).items()):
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
                        classify(t),
                        t["t_sync"],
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
                    ]
                )


def main(args: list[str]) -> None:
    dirs = args
    if args[:1] == ["--per-trial"]:
        write_per_trial(args[1], args[2:])
        dirs = args[2:]
    rows = summarize(dirs)
    print(
        "| Es/N0 dB | trials | frames | delivered | ber_deliv [CI] "
        "| start =0 obs/exp | start <=2 obs/exp "
        "| bits | errors | BER [95% CI] | theory "
        "| ber_delivered | no_out | never | slipped | gap_drift rms / max "
        "| inv | amb "
        "| ber_noninv [CI] "
        "| loss dB [CI] "
        "| ber_inv_c [CI] | acq [CI] | first_N [CI] | rest [CI] "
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
        print(
            f"| {db} | {r['trials']} "
            + fr
            + f"| {int(r['bits'])} | {int(r['errors'])} "
            f"| {r['ber']:.3g} [{r['ci_lo']:.3g}, {r['ci_hi']:.3g}] "
            f"| {r['theory']:.3g} | {r['ber_delivered']:.3g} "
            f"| {int(r['no_out'])} | {r['never']} | {r['slipped']} "
            f"| {r['gap_drift']} "
            f"| {r['inv']} | {r['amb']} "
            f"| {r['ber_noninv']:.3g} [{r['noninv_lo']:.3g}, "
            f"{r['noninv_hi']:.3g}] "
            f"| {r['loss']:.2f} [{r['loss_lo']:.2f}, {r['loss_hi']:.2f}] "
            f"| {r['ber_inv_c']:.3g} [{r['inv_c_lo']:.3g}, "
            f"{r['inv_c_hi']:.3g}] "
            f"| {r['acq']:.3g} [{r['acq_lo']:.3g}, {r['acq_hi']:.3g}] "
            f"| {r['first']:.3g} [{r['first_lo']:.3g}, {r['first_hi']:.3g}] "
            f"| {r['rest']:.3g} [{r['rest_lo']:.3g}, {r['rest_hi']:.3g}] "
            f"| {int(r['pre_err'])}/{int(r['pre_bits'])} "
            f"| {r['t_sync_med']:.3f} |"
        )


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except RefusedError as e:
        sys.exit(f"refused: {e}")

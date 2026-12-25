"""dsss_receiver_demo.py -- the four-object continuous async-DSSS chain
``Correlator -> Dll(segments) -> RateConverter -> MpskReceiver``,
composed into one C object, :class:`~doppler.dsss.DsssReceiver`.

A CCSDS Gold-code, continuous-asynchronous-BPSK-data signal at
CN0=97 dB-Hz (SEED=6). Everything a caller would otherwise wire by hand
across four objects (building the tracking chain from an acquisition hit,
the phase-inversion hand-off, the ``RateConverter`` bridge) is one object
and one ``steps()`` call here. Only ``code``/``chip_rate``/``symbol_rate``
are required; ``segments``/``sps`` default to the receiver's own
validated values (4 and 8) and can be overridden, and ``configure_search_raw``/
``configure_lock_raw``/``configure_chain_raw`` are the escape hatches
for a power user who wants to pin the acquisition grid, code-lock
detector, or despread/resample/demod grid directly -- the same "easy
path derives, raw path pins" shape ``Correlator``/``Dll`` already use.

Run:  python -m doppler.examples.dsss_receiver_demo  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:signal]
import numpy as np

from doppler.examples._extra import require
from doppler.wfm import Composer, Gold, Segment

SF = 1023  # 2**10 - 1: the CCSDS 415.0-G-1 command-link Gold code period
CHIP_RATE = 3.0e6  # Hz
SYM_RATE = 2100.0  # Hz -- chips/symbol = 1428.6, non-integer (asynchronous)
SPC = 2  # samples/chip (front-end oversample)
FS = CHIP_RATE * SPC
TE = SF * SPC  # samples per code epoch
TSYM = FS / SYM_RATE  # samples per symbol ~= 1.4 code epochs

DOPPLER_HZ = 50.0
N_SYM = 3500
PRE_SILENCE = TE * 20 + 737  # deliberately not a whole number of epochs

CODE = Gold().generate(SF)


def make_signal(cn0_dbhz: float, seed: int):
    """The continuous async-DSSS test signal, described, not assembled.

    :class:`~doppler.wfm.Synth` in continuous DSSS mode (``symbol_rate > 0``)
    is the transmitter: the Gold code repeats forever and a known random
    payload rides on it at ``SYM_RATE``, with non-integer chips/symbol --
    the asynchronicity this whole chain exists to handle. ``freq`` carries
    the static Doppler. Noise is added here rather than by the source so the
    pre-signal silence carries the same floor as the signal itself (the
    receiver sweeps that silence before the burst arrives).

    Returned with the payload's bits, one a symbol: the truth the decode is
    measured against.
    """
    payload = (
        np.random.default_rng(seed).integers(0, 2, N_SYM + 4).astype(np.uint8)
    )
    capture = Segment(
        type="dsss",
        fs=FS,
        sps=SPC,
        freq=DOPPLER_HZ,  # the static Doppler offset
        # C/N0 in dB-Hz is the link's own figure; referred to the full
        # sample-rate band it is the segment's `snr`. The engine resolves the
        # AWGN amplitude from there -- an invented sigma convention is the
        # single most common way a stimulus goes quietly wrong.
        snr=cn0_dbhz - 10.0 * np.log10(FS),
        snr_mode="fs",
        seed=seed,
        data_code=bytes(CODE.tolist()),
        symbol_rate=SYM_RATE,  # > 0 selects continuous async DSSS
        # one bit per data symbol, and the run ends with the last: its
        # length is the data's, so no num_samples
        data=payload,
        # The pre-signal silence is the segment's own LEADING gap, and
        # `gap_noise="auto"` runs the noise floor through it -- so the
        # receiver sweeps real noise before the signal starts, with no
        # second noise realisation to keep consistent by hand.
        delay_samples=int(PRE_SILENCE),
        gap_noise="auto",
    )
    return Composer([capture]).compose(), payload


# --8<-- [end:signal]

from doppler.ber import BerMeter

SEED = 6
CN0_OPERATING_DBHZ = 97.0


# --8<-- [start:receiver]
import warnings

from doppler.dsss import DsssReceiver


def _new_receiver() -> DsssReceiver:
    """The "just works" call: only the signal's own physical parameters
    are required. segments/sps default to the receiver's own validated
    values (4, 8) -- this page passes them explicitly for clarity, not
    because they're required."""
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", UserWarning)
        return DsssReceiver(
            CODE,
            chip_rate=CHIP_RATE,
            symbol_rate=SYM_RATE,
            sample_rate=FS,
            cn0_dbhz=55.0,
            doppler_uncertainty=100.0,
            segments=4,
            sps=8,
        )


# --8<-- [end:receiver]


# --8<-- [start:stream]
def _stream(rx: DsssReceiver, x: np.ndarray):
    """Feed ``x`` through ``rx`` one code epoch at a time, collecting every
    emitted symbol and a per-epoch ``norm_freq`` trace."""
    syms_parts = []
    nf_trace = []
    for pos in range(0, len(x) - TE, TE):
        out = rx.steps(x[pos : pos + TE])
        if len(out):
            syms_parts.append(out)
        nf_trace.append(rx.norm_freq)
    syms = np.concatenate(syms_parts)
    return syms, nf_trace


# --8<-- [end:stream]


# --8<-- [start:measure]
MARKER = 128  # symbols of the payload the meter detects
WINDOW = 50  # symbols a point of the windowed error rate


def measure(syms: np.ndarray, payload: np.ndarray):
    """Measure the decode with the library's BER meter.

    :class:`~doppler.ber.BerMeter` finds where the symbols lie in the
    payload, and which way round the carrier locked, by detecting a marker, a
    stretch of the payload, against a false-alarm limit. If it is not there
    the meter refuses. So the errors choose neither the place nor the sign.

    One marker is a third of the way in and one near the end. A symbol lost
    or repeated between them would move the second.

    Returns the meter, aligned on the first marker, and where that starts.
    """
    meter = BerMeter(m=2)
    meter.set_truth(payload)
    first, last = len(syms) // 3, len(syms) - 2 * MARKER
    found = []
    for t0 in (last, first):  # the first marker last: score() uses it
        assert meter.align(syms, t0=t0, n_marker=MARKER), (
            "the payload was not found in the symbols"
        )
        found.append((meter.lag, np.cos(meter.phase) > 0))
    assert found[0] == found[1], "a symbol was lost, or the sign changed"
    return meter, first


# --8<-- [end:measure]


def main(out_path: str = "dsss_receiver_demo.png") -> None:
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    x, payload = make_signal(CN0_OPERATING_DBHZ, SEED)
    rx = _new_receiver()
    syms, nf_trace = _stream(rx, x)

    print(
        f"tracking={rx.tracking} segments={rx.segments} sps={rx.sps} "
        f"n={rx.n} cn0_dbhz_est={rx.cn0_dbhz_est:.1f} "
        f"(injected {CN0_OPERATING_DBHZ:.1f}) recovered {len(syms)} symbols"
    )
    assert rx.tracking == 1, "DsssReceiver never locked"

    meter, first = measure(syms, payload)
    lo, hi = first, 2 * len(syms) // 3
    # The settled window, a piece at a time: the count so far and the most
    # the error rate can be, given it.
    at, most = [], []
    for i in range(lo, hi, WINDOW):
        if meter.score(syms, i, min(i + WINDOW, hi)):
            at.append(meter.symbols)
            most.append(meter.ber().hi)
    ber = meter.ber()
    print(
        f"decoded {ber.errors} errors in {ber.symbols} bits, BER at most "
        f"{ber.hi:.1e}, at lag={meter.lag} "
        f"inverted={bool(np.cos(meter.phase) < 0)}"
    )
    assert ber.hi < 0.01, "failed to decode cleanly"

    # The whole run in short windows, the lock-up included. The marker's own
    # symbols are not scored, so its windows are empty.
    wber = np.full(len(syms) // WINDOW, np.nan)
    for i in range(len(wber)):
        meter.reset()
        if meter.score(syms, i * WINDOW, (i + 1) * WINDOW):
            wber[i] = meter.errors / meter.symbols
    assert np.nanmean(wber[-5:]) < 0.05, "expected sustained clean decode"

    # --- plot -----------------------------------------------------------
    fig, ((a, b), (c, d)) = plt.subplots(2, 2, figsize=(11, 8.5))

    a.scatter(
        syms[lo:hi].real, syms[lo:hi].imag, s=8, color="#1f77b4", alpha=0.5
    )
    a.axhline(0, color="k", lw=0.5)
    a.axvline(0, color="k", lw=0.5)
    lim = 1.3 * np.max(np.abs(syms[lo:hi]))
    a.set_xlim(-lim, lim)
    a.set_ylim(-lim, lim)
    a.set_aspect("equal")
    a.set_title(
        "BPSK symbols (settled window)",
        fontsize=9,
    )
    a.set_xlabel("I")
    a.set_ylabel("Q")
    a.grid(alpha=0.25)

    b.plot(at, most, color="#2ca02c", lw=1.1)
    b.set_ylim(0, 0.05)
    b.set_title(
        f"The most the BER can be, 99 % confidence\n"
        f"({ber.errors} errors in {ber.symbols} bits)",
        fontsize=9,
    )
    b.set_xlabel("bits scored (settled window)")
    b.set_ylabel("BER, upper limit")
    b.grid(alpha=0.25)

    c.plot(np.arange(len(wber)) * WINDOW, wber, lw=1.1, color="#1f77b4")
    c.axhline(0.5, color="k", lw=0.8, ls="--", label="chance")
    c.set_ylim(-0.05, 0.65)
    c.set_title(
        "Error rate in 50-symbol windows, full run\n(gap: the marker)",
        fontsize=9,
    )
    c.set_xlabel("symbol index")
    c.set_ylabel("windowed BER")
    c.legend(fontsize=7)
    c.grid(alpha=0.25)

    ep = np.arange(len(nf_trace))
    d.plot(ep, nf_trace, lw=1.1, color="#1f77b4")
    d.set_title("DsssReceiver.norm_freq vs. epoch", fontsize=9)
    d.set_xlabel("epoch")
    d.set_ylabel("norm_freq")
    d.grid(alpha=0.25)

    fig.suptitle(
        f"DsssReceiver -- CCSDS Gold code (SF={SF}), continuous "
        f"asynchronous BPSK data ({SYM_RATE:.0f} sym/s), "
        f"C/N0={CN0_OPERATING_DBHZ:.0f} dB-Hz",
        fontsize=10,
    )
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.subplots_adjust(hspace=0.5, wspace=0.3)
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "dsss_receiver_demo.png")

"""async_dsss_receiver_lifecycle.py -- one
:class:`~doppler.dsss.Ccsds415Receiver` through a signal's life.

The receiver follows one continuous DSSS emitter from the first sample it
searches to the moment the emitter leaves. It searches, refines the carrier
estimate, and tracks the emitter. When the emitter goes, both of its lock
detectors fall. Once they have been down for longer than a confirm
interval, the receiver moves to ``lost``. The caller resets it, and it
acquires the same emitter again when the emitter returns.

The link is the CCSDS 415.1-B-1 forward link at the low end of its band, and
the receiver is :class:`~doppler.dsss.AsyncDsssReceiver` built with that
point's numbers: it is given the code, the carrier and the release interval.

The receiver is fed 4,096 samples a push, with its telemetry attached. It
reports its own state, its code and symbol lock decisions, its lock metric,
the symbols it emits and the Doppler it handed over, and a lossless capture
keeps every record; the checks and the figure read only those records. Four
things about the states show in the run:

- **Searching and refining emit nothing.** The first symbols come once the
  receiver is tracking.
- **Lock-up time and fade survival vary by draw.** This run keeps tracking
  and the symbol lock through a 10 ms fade. The measurement record, under its
  own conditions, says how often a fade is ridden out; this setup is not that
  measurement.
- **The release rule is armed.** ``lost_confirm_s`` is the interval both lock
  detectors must stay down before the receiver gives up on the emitter.
- **Reset returns the receiver to searching.** A receiver that has locked
  cannot be reset onto the same signal; it searches again, and a returning
  emitter is acquired afresh.

When the receiver does not behave as this run does, read its probes in this
order: ``rx.state`` (searching, refining, tracking, lost), then
``rx.code.locked`` (the code loop's detector), then ``rx.sym.locked`` (the
symbol lock), then ``rx.sym.lock``, the metric the lock flag thresholds.
Searching that never ends means no detection at this uncertainty. Refining
that never ends means the carrier estimate has not converged, and
``rx.handover_hz`` says what it settled on. Tracking with ``rx.sym.locked``
low means the symbol lock has not come up yet, and lock-up time varies by
draw.

The design, and the reasons for the release rule, are in
``docs/design/async-dsss-receiver.md``.

Run:  python -m doppler.examples.async_dsss_receiver_lifecycle  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:signal]
import numpy as np

from doppler.ccsds import ccsds415_point, ccsds415_scene
from doppler.examples._extra import require
from doppler.impairment import DopplerChannel
from doppler.resample import RateConverter
from doppler.source import AWGN
from doppler.wfm import PN, Gold, Synth, wfm_awgn_amplitude

# ── Setup: the 415.1-B-1 forward link ──────────────────────────────────────
# The point's numbers are the library's (doppler/ccsds/ccsds_415.h), at the
# low end of the band.
POINT = ccsds415_point()
FS = POINT.sample_rate  # the capture's sample rate
# The demo's own choices.
START_HZ = 1000.0  # the emitter's Doppler at the first sample
ESN0_DB = 10.0  # Es/N0 at the receiver input: 6 dB above the floor
LOST_CONFIRM_S = 0.1  # both lock detectors down this long before LOST
SEED_PAYLOAD = 1  # the payload's PN
SEED_NOISE = 2  # the noise draw
PUSH = 4096  # samples a push into the receiver: any size will do
PUSH_S = PUSH / FS  # seconds of signal per push
TX_SPC = 2  # the emitter's samples per chip
CHUNK = 8192  # emitter samples a pass through the rate converter

#: The scene: the converter's ratio, and the Doppler's start and rate in ppm
#: of the carrier. The rate is the fastest the point's Doppler moves.
SCENE = ccsds415_scene(POINT.carrier_freq_hz, TX_SPC, START_HZ)
GOLD = np.asarray(Gold().generate(POINT.code_len), np.uint8)

#: The timeline, in pushes: ``"on"`` carries the signal, ``"off"`` is noise
#: alone. Written once, read by the signal, the receiver run, the checks and
#: the figure.
TIMELINE = (
    ("off", 500),  # 186 ms of noise: the search decides three times
    ("on", 3000),  # 1.1 s: acquire, refine, track, and let the lock come up
    ("off", 27),  # 10 ms fade
    ("on", 270),  # 100 ms back on the air
    ("off", 800),  # 0.3 s: the emitter leaves, longer than the confirm time
    ("on", 2700),  # a returning emitter, on the air for 1 s
)


def spans():
    """Each :data:`TIMELINE` segment as ``(kind, first_push, end_push)``."""
    out, pos = [], 0
    for kind, n in TIMELINE:
        out.append((kind, pos, pos + n))
        pos += n
    return out


def emitter_hz(t_s):
    """The emitter's Doppler ``t_s`` seconds into the capture."""
    return START_HZ + POINT.doppler_rate * t_s


def payload(n_sym: int) -> np.ndarray:
    """``n_sym`` payload bits: a PN, framed as the link frames it, each frame
    opening with its symbols of code alone, which the receiver's search
    integrates across."""
    bits = np.asarray(PN(seed=SEED_PAYLOAD, length=15).generate(n_sym))
    code_only = np.arange(n_sym) % POINT.frame_sym < POINT.code_only_sym
    return np.where(code_only, 0, bits).astype(np.uint8)


def capture(seed: int = SEED_NOISE):
    """The capture, a push at a time: an emitter switching on and off over
    :data:`TIMELINE`, with noise running throughout.

    :class:`~doppler.wfm.Synth` in continuous DSSS mode spreads the payload,
    clean, at two samples a chip. :class:`~doppler.resample.RateConverter`
    takes it to the capture's rate, and
    :class:`~doppler.impairment.DopplerChannel` applies the motion, which
    shifts the carrier and stretches the code together. The emitter runs on
    through every ``"off"`` span, unheard, so the noise floor and the
    emitter's clocks are the same either side of a cut. The noise is
    :class:`~doppler.source.AWGN`, with the per-component sigma that
    :func:`~doppler.wfm.wfm_awgn_amplitude` gives for the Es/N0.

    Parameters
    ----------
    seed : int, default SEED_NOISE
        The noise draw. Each draw is one realization of the same timeline; the
        lock-up time and whether a dropout holds depend on it. The C twin
        uses the same two seeds, so the default draw is the one it runs.

    Yields
    ------
    x : NDArray[np.complex64]
        The next :data:`PUSH` samples.
    """
    n_push = sum(n for _, n in TIMELINE)
    # The payload outlasts the capture: the synth sends it once.
    n_sym = int(n_push * PUSH_S * POINT.symbol_rate) + 64
    synth = Synth(
        type="dsss",
        fs=TX_SPC * POINT.chip_rate,
        sps=TX_SPC,
        data_code=GOLD.tobytes(),
        symbol_rate=POINT.symbol_rate,
        data=payload(n_sym).tobytes(),
    )
    converter = RateConverter(rate=SCENE.ratio)
    channel = DopplerChannel(
        fs=FS,
        carrier_hz=POINT.carrier_freq_hz,
        doppler_ppm=SCENE.start_ppm,
        doppler_rate_ppm_s=SCENE.rate_ppm_s,
    )
    snr_db = ESN0_DB - 10.0 * np.log10(FS / POINT.symbol_rate)
    noise = AWGN(seed=seed, amplitude=float(wfm_awgn_amplitude(snr_db, 1.0)))
    ready = np.zeros(0, np.complex64)
    for kind, n in TIMELINE:
        for _ in range(n):
            while len(ready) < PUSH:
                clean = synth.steps(CHUNK)
                more = channel.execute(converter.execute(clean))
                ready = np.concatenate((ready, more))
            signal, ready = ready[:PUSH], ready[PUSH:]
            x = noise.generate(PUSH)
            yield x + signal if kind == "on" else x
    # The synth sends the payload once, then silence: had it run dry, the
    # return would be no signal at all.
    assert np.mean(np.abs(clean) ** 2) > 0.5, "the payload ran out"


# --8<-- [end:signal]

from doppler.dsss import Ccsds415Receiver
from doppler.telemetry import MemoryCapture, Telemetry
from doppler.wfm import SampleClock

#: ``rx.state``'s values: the receiver's ``DP_ASYNC_DSSS_RX_*`` lifecycle
#: states. The receiver names its current state as ``lifecycle``; this table
#: decodes the integers its telemetry carries, and
#: :func:`receive` checks it against ``lifecycle`` after every push.
STATES = {0: "searching", 1: "refining", 2: "tracking", 4: "lost"}
SEARCHING, REFINING, TRACKING, LOST = STATES


# --8<-- [start:receiver]
def receive(pushes) -> dict:
    """Feed the receiver a push at a time, with its telemetry attached, and
    return everything it reported.

    :class:`~doppler.dsss.Ccsds415Receiver` takes the code and the carrier;
    the rates, the Doppler search and the detectors' sizes are the point's.
    ``lost_confirm_s`` arms the release rule.

    ``set_telemetry(tlm, "rx")`` registers every probe the receiver and its
    loops publish, under ``rx.``. The memory capture keeps every record, and
    ``set_now()`` stamps each push with its first sample, so every record
    carries the sample index of the push that wrote it.

    When the receiver reports ``lost``, the caller resets it. The receiver
    decides that an emitter has gone; the caller decides what to do about it.

    Returns
    -------
    series : dict
        Each probe's records by name, as ``(sample_index, value)`` arrays.
    """
    rx = Ccsds415Receiver(
        GOLD,
        carrier_freq_hz=POINT.carrier_freq_hz,
        lost_confirm_s=LOST_CONFIRM_S,
    )
    tlm = Telemetry()
    rx.set_telemetry(tlm, "rx")
    emitted = 0
    with MemoryCapture(tlm, PUSH, SampleClock(FS)) as cap:
        for k, x in enumerate(pushes):
            tlm.set_now(k * PUSH)
            emitted += len(rx.steps(x))
            assert STATES[rx.status().state] == rx.lifecycle
            if rx.lost:
                rx.reset()
    series = cap.read_dict(index=True)
    # The lock metric reports once an emitted symbol: its records count them.
    assert len(series["rx.sym.lock"][1]) == emitted
    return series


def per_push(series: dict, name: str, n: int) -> np.ndarray:
    """``name``'s value as each of ``n`` pushes left it.

    Each probe reports at its own rate: the state once a push, the symbol
    lock once a symbol, the code lock once a discriminator update. So the
    value a push left is the probe's last record at or before that push's
    stamp, carried over pushes that wrote none, and 0 before its first.
    """
    at, value = series[name]
    last = np.searchsorted(at, np.arange(n) * PUSH, side="right") - 1
    return np.where(last >= 0, value[np.maximum(last, 0)], 0.0)


def rows_of(series: dict) -> dict[str, np.ndarray]:
    """The receiver's records as one row per push: its state, its two lock
    decisions, its lock metric, the symbols it emitted and the Doppler it
    handed over."""
    n = len(series["rx.state"][1])  # one state record a push
    return {
        "state": per_push(series, "rx.state", n).astype(int),
        "code_locked": per_push(series, "rx.code.locked", n) > 0.5,
        "locked": per_push(series, "rx.sym.locked", n) > 0.5,
        "metric": per_push(series, "rx.sym.lock", n),
        # The metric reports once an emitted symbol, so its records count them.
        "symbols": np.bincount(
            (series["rx.sym.lock"][0] // PUSH).astype(np.int64), minlength=n
        ),
        "handover_hz": per_push(series, "rx.handover_hz", n),
    }


# --8<-- [end:receiver]


# --8<-- [start:validate]
def check(rows: dict[str, np.ndarray]) -> dict[str, float]:
    """Assert the lifecycle the receiver reported, and return the intervals
    and the hand-over it measured.

    The bounds are physical where a bound exists: the receiver cannot release
    an emitter before its confirm interval has passed, and it cannot emit a
    symbol before it tracks. The other bounds are generous windows around this
    run, chosen to hold the order of the events, not to pin a number.
    """
    ms = 1e3 * PUSH_S
    seg = spans()
    on_at = seg[1][1]  # the first arrival
    fade = seg[2][1]  # the short fade
    depart = seg[4][1]  # the departure
    back = seg[5][1]  # the returning emitter
    state = rows["state"]
    assert len(state) == seg[-1][2], "the receiver did not report every push"

    # Noise alone: the receiver searches and emits nothing.
    assert (state[:on_at] == SEARCHING).all(), "left searching before arrival"

    # Arrival: tracking, and symbols only once tracking.
    tracking = state == TRACKING
    assert tracking.any(), "the receiver never reached tracking"
    first = int(np.argmax(tracking))
    acquire_ms = (first - on_at) * ms
    assert 5.0 < acquire_ms < 500.0, f"arrival to tracking {acquire_ms:.0f} ms"
    assert not rows["symbols"][:first].any(), "symbols before tracking"

    # This run's fade and the stretch to the departure: tracking holds, the
    # symbol lock stays up, and nothing is released before the emitter leaves.
    assert rows["locked"][fade - 1], (
        "this run: the lock was not up before the fade"
    )
    assert tracking[first:depart].all(), "left tracking before the departure"
    lost = state == LOST
    assert not lost[first:depart].any(), "LOST before the departure"
    assert rows["locked"][fade:depart].all(), (
        "this run: the lock fell before the departure"
    )

    # The departure: both lock detectors fall, and LOST comes only after the
    # confirm interval, since both must be down for that long first.
    assert lost[depart:back].any(), "the departure never released the emitter"
    released = depart + int(np.argmax(lost[depart:back]))
    assert (released - depart) * PUSH_S >= LOST_CONFIRM_S, (
        "released before the confirm interval"
    )
    # The receiver reads both flags as a push ends, and releases on the push
    # that takes them past the confirm interval: that many pushes, the last
    # of them the release, each ended with both down.
    confirm = int(LOST_CONFIRM_S / PUSH_S) + 1
    down = slice(released + 1 - confirm, released + 1)
    assert not rows["code_locked"][down].any(), (
        "code lock was up during the confirm interval"
    )
    assert not rows["locked"][down].any(), (
        "symbol lock was up during the confirm interval"
    )
    release_ms = (released - depart) * ms

    # The reset: the caller's reset returns the receiver to searching.
    assert (state[released + 1 : back] == SEARCHING).all(), (
        "left searching during the gap after the reset"
    )

    # The return: the reset receiver acquires the new arrival afresh. It emits
    # no symbols until it tracks, and it tracks again within the bound.
    assert tracking[back:].any(), "the returning emitter was never acquired"
    reacquired = back + int(np.argmax(tracking[back:]))
    assert not rows["symbols"][released + 1 : reacquired].any(), (
        "symbols before the returning emitter was tracked"
    )
    return_ms = (reacquired - back) * ms
    assert 5.0 < return_ms < 500.0, (
        f"re-acquired {return_ms:.0f} ms after return"
    )
    symbols_since = int(rows["symbols"][reacquired:].sum())
    assert symbols_since > 0, "no symbols after re-acquiring"

    # The tracker takes the hand-over: the symbol lock comes up and stays.
    # How near the emitter each hand-over must be is the carrier loop's own
    # pull-in bound, which only the C API has; the C twin holds both to it,
    # and prints the same two hand-overs as this script.
    assert rows["locked"][-1], "the return never reached symbol lock"

    lock_up_ms = int(np.argmax(rows["locked"][on_at:])) * ms
    return {
        "noise_ms": on_at * ms,
        "lock_up_ms": lock_up_ms,
        "acquire_ms": acquire_ms,
        "release_ms": release_ms,
        "reacquire_ms": return_ms,
        "symbols_since": symbols_since,
        "handover_hz": float(rows["handover_hz"][first]),
        "true_hz": emitter_hz(first * PUSH_S),
        "return_handover_hz": float(rows["handover_hz"][reacquired]),
        "return_true_hz": emitter_hz(reacquired * PUSH_S),
        "fade_ms": (seg[2][2] - fade) * ms,
    }


# --8<-- [end:validate]


def main(out_path: str = "async_dsss_receiver_lifecycle.png") -> None:
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    series = receive(capture())
    rows = rows_of(series)
    t = check(rows)
    # The C twin prints these five lines from the same draw, and
    # test_c_example_pairs.py requires that the two faces print them alike.
    print(f"§1  noise alone for {t['noise_ms']:.0f} ms: searching, no symbols")
    print(
        f"§2  arrival to tracking: {t['acquire_ms']:.0f} ms, handed over at "
        f"{t['handover_hz']:.0f} Hz (the emitter at {t['true_hz']:.0f} Hz); "
        f"symbol lock up {t['lock_up_ms']:.0f} ms after arrival"
    )
    print(
        f"§3  a {t['fade_ms']:.0f} ms fade: tracking and the symbol lock held"
    )
    print(
        f"§4  departure: released {t['release_ms']:.0f} ms later, after the "
        f"{1e3 * LOST_CONFIRM_S:.0f} ms confirm interval"
    )
    print(
        f"§5  the return: re-acquired {t['reacquire_ms']:.0f} ms after it "
        f"began, handed over at {t['return_handover_hz']:.0f} Hz (the "
        f"emitter at {t['return_true_hz']:.0f} Hz); "
        f"{t['symbols_since']} symbols since"
    )

    t_ms = np.arange(len(rows["state"])) * PUSH_S * 1e3
    # The carrier loop's own view of the carrier: its command, in cycles a
    # sample at the input rate, so times FS in Hz. The whole tracked carrier,
    # status().doppler_hz, also adds what the demodulator's carrier loop has
    # taken up beyond it.
    car_at, car = series["rx.car.nco"]
    # The loop reports only while it runs: break the line where it stopped.
    gap = np.flatnonzero(np.diff(car_at) > 2 * PUSH) + 1
    car_at = np.insert(car_at.astype(float), gap, np.nan)
    car = np.insert(car, gap, np.nan)
    ho_at, ho = series["rx.handover_hz"]
    ho = np.where(ho != 0.0, ho, np.nan)  # 0: no seed yet, nothing to draw

    fig, (top, mid, bot) = plt.subplots(3, 1, figsize=(10, 8), sharex=True)
    for ax in (top, mid, bot):
        for kind, a, b in spans():
            if kind == "off":
                ax.axvspan(
                    a * PUSH_S * 1e3,
                    b * PUSH_S * 1e3,
                    color="0.85",
                    lw=0,
                    label="signal off" if a == spans()[2][1] else None,
                )

    top.step(
        t_ms, rows["state"], where="post", color="k", lw=1.2, label="rx.state"
    )
    top.fill_between(
        t_ms,
        0,
        rows["locked"] * 4,
        step="post",
        color="#2ca02c",
        alpha=0.35,
        label="rx.sym.locked",
    )
    top.set_yticks(list(STATES))
    top.set_yticklabels(list(STATES.values()))
    top.set_ylim(-0.3, 4.6)
    top.set_title("State and symbol lock (grey: signal off)", fontsize=9)
    top.legend(fontsize=7, loc="upper left", ncol=3)
    top.grid(alpha=0.25)

    mid.plot(
        t_ms, rows["metric"], lw=1.0, color="#1f77b4", label="rx.sym.lock"
    )
    mid.set_title("Lock metric, the value the lock flag reads", fontsize=9)
    mid.set_ylabel("lock metric")
    mid.legend(fontsize=7, loc="lower right")
    mid.grid(alpha=0.25)

    bot.plot(
        car_at / FS * 1e3,
        car * FS,
        lw=0.8,
        color="#9467bd",
        label="rx.car.nco x fs",
    )
    bot.step(
        ho_at / FS * 1e3,
        ho,
        where="post",
        color="#ff7f0e",
        lw=1.2,
        label="rx.handover_hz",
    )
    bot.plot(
        t_ms,
        emitter_hz(t_ms / 1e3),
        color="0.4",
        lw=0.8,
        ls=":",
        label="the emitter",
    )
    bot.set_ylim(START_HZ - 40.0, START_HZ + 60.0)
    bot.set_title(
        "Carrier: the hand-over and the loop that pulls it in", fontsize=9
    )
    bot.set_xlabel("time (ms)")
    bot.set_ylabel("Hz")
    bot.legend(fontsize=7, loc="lower right", ncol=3)
    bot.grid(alpha=0.25)

    fig.suptitle(
        f"Ccsds415Receiver at {POINT.carrier_freq_hz / 1e9:.1f} GHz: "
        f"Gold-{POINT.code_len}, {POINT.chip_rate / 1e6:.3f} Mcps, "
        f"{POINT.symbol_rate:.0f} bps, Es/N0={ESN0_DB:.0f} dB",
        fontsize=10,
    )
    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(
        sys.argv[1]
        if len(sys.argv) > 1
        else "async_dsss_receiver_lifecycle.png"
    )

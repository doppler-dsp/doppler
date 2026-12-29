"""async_dsss_pool_demo.py -- a :class:`~doppler.dsss.Ccsds415Pool` holding
several emitters that come and go.

The link is the CCSDS 415.1-B-1 forward link at the low end of its band, and
the pool is :class:`~doppler.dsss.AsyncDsssPool` built with that point's
numbers. Three receivers share one stream. Four emitters on one Gold code reach
it at different times, code phases and carriers: A, B and C arrive one after
another, B leaves, and D arrives after it. The pool's controller runs one
search over the whole carrier range while any receiver is idle. It leaves out
the code phases the receivers hold, so the search never takes a signal already
held, and seeds each idle receiver from its picks, strongest first, so no two
receivers take one signal. When a receiver's emitter leaves, its release rule
fires, the receiver returns to idle, and the search seeds it again.

What the run shows:

- **One receiver per emitter.** While A, B and C are on the air, each is
  held by exactly one receiver, and no two receivers hold one signal.
- **A departure frees a receiver.** After B leaves, its receiver is
  released once its symbol lock has stayed down for
  ``fade_hold_s``, and it returns to idle for the controller's search to
  seed again.
- **The freed receiver takes the newcomer.** D is acquired by the receiver
  that was free, without disturbing the two that track A and C.
- **A weak emitter is taken beside a much stronger one.** D arrives 16 dB
  below A, which stays on the air. The search has to tell D from the
  sidelobes of the signals already held.

The pool works in groups of code periods, and is fed one group per push, so
that every status it reports is the push's end. The checks and the figure read
only what the pool reports: each receiver's ``status()``, after every push.
An emitter is identified by its code phase, which this file knows because it
placed each emitter on the stream.

The design is ``docs/design/async-dsss-receiver.md`` §5-§9.

Run:  python -m doppler.examples.async_dsss_pool_demo  [out.png]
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
from doppler.wfm import (
    PN,
    Ccsds415Frame,
    Gold,
    Synth,
    wfm_awgn_amplitude,
)

# ── Setup: the 415.1-B-1 forward link ──────────────────────────────────────
# The point's numbers are the library's (doppler/ccsds/ccsds_415.h), at the
# low end of the band.
POINT = ccsds415_point()
SF = POINT.code_len  # Gold code period, chips
FS = POINT.sample_rate  # the capture's sample rate
# The demo's own choices.
FADE_HOLD_S = 0.1  # the symbol lock down this long before a release
N_RECEIVERS = 3
DATA_STEP = 3000  # symbols between the starts of two emitters' data
SEED_NOISE = 5
TX_SPC = 2  # an emitter's samples per chip
CHUNK = 8192  # emitter samples a pass through the rate converter

#: The pool feeds its receivers whole code periods, in whole samples, and
#: runs its controller after every sixteen. A push of one such group ends
#: where the status it leaves was read. :func:`run` holds this to the pool.
PERIODS = 16
PUSH = PERIODS * int(SF * POINT.samples_per_chip)
PUSH_S = PUSH / FS  # seconds per push, 5.1 ms

GOLD = Gold().generate(SF)

#: The emitters: name, Doppler on arrival (Hz), offset (samples into its
#: first push, so the code phases sit hundreds of chips apart), and the
#: pushes it is on the air, [first, end).
EMITTERS = (
    ("A", 1000.0, 200, (20, 760)),
    ("B", -1200.0, 2100, (65, 265)),
    ("C", 400.0, 200, (115, 760)),
    ("D", -600.0, 500, (335, 760)),
)
#: Each one's Es/N0 at the input, dB. D is 16 dB below A, and 2 dB above the
#: link's floor.
ESN0_DB = {"A": 22.0, "B": 10.0, "C": 10.0, "D": 6.0}
N_PUSHES = 760  # 3.9 s


class Emitter:
    """One emitter as it arrives, clean, a block at a time.

    :class:`~doppler.wfm.Synth` in continuous DSSS mode spreads its own
    payload on the Gold code at two samples a chip, framed as the link frames
    it: each frame opens with its symbols of code alone.
    :class:`~doppler.resample.RateConverter` takes it to the capture's rate.
    :class:`~doppler.impairment.DopplerChannel` applies its motion, which
    shifts the carrier and stretches the code together.

    Parameters
    ----------
    ppm, ppm_s : float
        The Doppler on arrival and its rate, in ppm of the carrier.
    start : int
        The sample of the stream it arrives at.
    k : int
        Which emitter it is. Each sends its own data, a stretch of one PN
        that starts ``k * DATA_STEP`` symbols in: seeds one apart would give
        them the same bits, shifted by a few symbols.
    n_sym : int
        Symbols of payload, enough to outlast its time on the air.
    """

    def __init__(self, ppm, ppm_s, start, k, n_sym):
        self.ppm, self.ppm_s, self.start = ppm, ppm_s, start
        skip = k * DATA_STEP
        bits = PN(seed=1, length=15).generate(skip + n_sym)[skip:]
        code_only = np.arange(n_sym) % POINT.frame_sym < POINT.code_only_sym
        self.sent = np.where(code_only, 0, bits)
        self.synth = Synth(
            type="dsss",
            fs=TX_SPC * POINT.chip_rate,
            sps=TX_SPC,
            data_code=GOLD.tobytes(),
            symbol_rate=POINT.symbol_rate,
            data=self.sent.tobytes(),
        )
        self.converter = RateConverter(rate=POINT.samples_per_chip / TX_SPC)
        self.channel = DopplerChannel(
            fs=FS,
            carrier_hz=POINT.carrier_freq_hz,
            doppler_ppm=ppm,
            doppler_rate_ppm_s=ppm_s,
        )
        # How late the code comes out of the chain, chips. The converter's
        # delay is in its own input samples.
        self.late = self.converter.group_delay / TX_SPC
        self.late += self.channel.delay_samples / POINT.samples_per_chip
        self.ready = np.zeros(0, np.complex64)

    def take(self, n):
        """Its next ``n`` samples."""
        while len(self.ready) < n:
            clean = self.synth.steps(CHUNK)
            # The synth sends its payload once, then silence.
            assert np.mean(np.abs(clean) ** 2) > 0.5, "the payload ran out"
            more = self.channel.execute(self.converter.execute(clean))
            self.ready = np.concatenate((self.ready, more))
        out, self.ready = self.ready[:n], self.ready[n:]
        return out

    def doppler_hz(self, sample):
        """Its Doppler at stream sample ``sample``."""
        t = (np.asarray(sample) - self.start) / FS
        return POINT.carrier_freq_hz * 1e-6 * (self.ppm + self.ppm_s * t)

    def phase(self, sample):
        """Its code phase at stream sample ``sample``, chips: the chips sent
        since it arrived, those its Doppler has gained included, less the
        chain's delay."""
        t = (np.asarray(sample) - self.start) / FS
        gained = 1e-6 * (self.ppm * t + self.ppm_s * t * t / 2.0)
        return (POINT.chip_rate * (t + gained) - self.late) % SF


def make_emitters():
    """:data:`EMITTERS`, each with its Doppler climbing at the fastest the
    point allows."""
    out = []
    for k, (_, hz, offset, (a, b)) in enumerate(EMITTERS):
        scene = ccsds415_scene(POINT.carrier_freq_hz, TX_SPC, hz)
        n_sym = int((b - a) * PUSH_S * POINT.symbol_rate) + 64
        out.append(
            Emitter(
                scene.start_ppm,
                scene.rate_ppm_s,
                a * PUSH + offset,
                k,
                n_sym,
            )
        )
    return out


def stream(emitters, seed: int = SEED_NOISE):
    """The capture, a push at a time: each emitter while it is on the air,
    at its own Es/N0, plus :class:`~doppler.source.AWGN`."""
    snr_db = -10.0 * np.log10(FS / POINT.symbol_rate)  # Es/N0 of 0 dB
    noise = AWGN(seed=seed, amplitude=float(wfm_awgn_amplitude(snr_db, 1.0)))
    for e in range(N_PUSHES):
        x = np.zeros(PUSH, np.complex64)
        for em, (name, _, _, (a, b)) in zip(emitters, EMITTERS):
            if a <= e < b:
                at = max(em.start - e * PUSH, 0)
                level = np.float32(10 ** (ESN0_DB[name] / 20))
                x[at:] += level * em.take(PUSH - at)
        yield x + noise.generate(PUSH)


# --8<-- [end:signal]

from doppler.dsss import Ccsds415Pool

STATES = {0: "searching", 1: "refining", 2: "tracking", 4: "lost"}


# --8<-- [start:pool]
def run(pushes) -> dict:
    """Push the capture one group at a time and record every receiver's
    status after each push.

    The pool is built like one :class:`~doppler.dsss.Ccsds415Receiver`, plus
    ``n_receivers``: it takes the code and the carrier, and the rest is the
    point's. ``fade_hold_s`` arms each receiver's release rule, which is
    what frees a receiver whose emitter left.

    Returns
    -------
    rec : dict
        ``state``, ``phase``, ``locked`` (symbol lock) and ``usable``
        (``status().locked``, all locks up, and ``polarity_known``, so the
        symbols are not inverted), each ``(pushes, receivers)``;
        ``symbols``, every symbol each receiver emitted, and ``sym_push``,
        the push that emitted each; and the pool's ``released_lost`` and
        ``released_duplicate`` counts.
    """
    pool = Ccsds415Pool(
        GOLD,
        n_receivers=N_RECEIVERS,
        carrier_freq_hz=POINT.carrier_freq_hz,
        fade_hold_s=FADE_HOLD_S,
        frame=Ccsds415Frame(),
    )
    shape = (N_PUSHES, N_RECEIVERS)
    state = np.zeros(shape, int)
    phase = np.zeros(shape)
    locked = np.zeros(shape, int)
    usable = np.zeros(shape, int)
    symbols = [[] for _ in range(N_RECEIVERS)]
    for e, x in enumerate(pushes):
        pool.push(x)
        if e == 0:  # the search is fed whole groups, all of this push
            assert pool.search_periods == PERIODS, "a push is not a group"
        for i in range(N_RECEIVERS):
            st = pool.status(i)
            state[e, i], phase[e, i], locked[e, i] = (
                st.state,
                st.chip_phase,
                st.symbol_locked,
            )
            usable[e, i] = st.locked and st.polarity_known
            symbols[i].append(np.array(pool.symbols(i)))
    return {
        "state": state,
        "phase": phase,
        "locked": locked,
        "usable": usable,
        "symbols": [np.concatenate(s) for s in symbols],
        "sym_push": [
            np.repeat(np.arange(N_PUSHES), [len(p) for p in s])
            for s in symbols
        ],
        "released_lost": pool.released_lost,
        "released_duplicate": pool.released_duplicate,
    }


# --8<-- [end:pool]


# --8<-- [start:validate]
from doppler.ber import BerMeter
from doppler.correlation import correlator_same_code_phase


def holder_of(rec: dict, emitters) -> np.ndarray:
    """Which emitter each receiver holds at each push's end: the index of
    the emitter at the receiver's code phase, or -1 (searching). The
    identity IS the pool's key, ``correlator_same_code_phase``: an emitter
    within ``DP_CORRELATOR_SAME_PHASE_CHIPS``, the width the pool's
    duplicate test and the search's exclusion read, so this counts a
    holder exactly when the pool does (#3401). A receiver still holding an
    emitter that has left -- until its release fires -- reads that
    emitter."""
    out = np.full(rec["state"].shape, -1)
    for e, i in np.argwhere(np.isin(rec["state"], (1, 2))):
        end = (e + 1) * PUSH
        for k, em in enumerate(emitters):
            if end > em.start and correlator_same_code_phase(
                rec["phase"][e, i], float(em.phase(end)), SF
            ):
                out[e, i] = k
    return out


#: The marker the BER meter detects: this many of an emitter's data symbols.
#: At 128 the meter refuses some, where the data resembles itself nearby.
MARKER = 256
#: How far the push a symbol came from may misplace it, in symbols: a push is
#: 15 long, and the receiver's delay is a few more.
SLACK = 32
#: The bit error rate a receiver's data may not be shown to exceed. A wrong
#: sign reads every bit wrong, another emitter's data half of them.
MAX_BER = 0.05


def own_symbols(rec: dict, held: np.ndarray, k: int, end: int):
    """Give emitter ``k``'s symbols, and the push each came from.

    They are those of the first receiver to hold it, from the first push that
    starts with ``status().locked`` up and the sign known until the emitter
    leaves at push ``end``: the push that finds the sign still holds symbols
    from before. Symbol lock comes up sooner, while the timing is still
    settling. From there nothing is left out, even where a flag drops: a
    missing piece would read as lost symbols.
    """
    i = int(np.flatnonzero((held == k).any(axis=0))[0])
    up = rec["usable"][:, i] == 1
    first = int(np.argmax(up & (held[:, i] == k))) + 1
    push = rec["sym_push"][i]
    on = (push >= first) & (push < end)
    return rec["symbols"][i][on], push[on]


def read_data(sym, push, em):
    """Measure an emitter's data with the library's BER meter.

    :class:`~doppler.ber.BerMeter` finds where the symbols lie in what the
    emitter sent by detecting a marker, a stretch of its data, against a
    false-alarm limit, or it refuses. The pushes the symbols came in say
    where to look. The marker's phase says whether the symbols are inverted,
    and the pool has settled that, so an inverted one is refused. The errors
    choose neither the place nor the sign.

    One marker is near the stream's start and one near its end. A symbol lost
    or repeated between them moves the second, so both must give one lag.

    Returns
    -------
    ber : RateInterval
        The bit error rate over the data symbols, the code-only ones left
        out and the first marker too, with its confidence interval.
    """
    frame, only = POINT.frame_sym, POINT.code_only_sym
    # The symbol sent at the middle of the first push and of the last.
    t = ((push[[0, -1]] + 0.5) * PUSH - em.start) / FS
    first, last = (int(x) for x in t * POINT.symbol_rate)
    # The first marker that is all data and surely read, and the last one.
    lo = first + SLACK
    if lo % frame < only:
        lo += only - lo % frame
    elif lo % frame + MARKER > frame:
        lo += frame - lo % frame + only
    hi = last - SLACK - MARKER
    if hi % frame < only:
        hi -= hi % frame + MARKER
    elif hi % frame + MARKER > frame:
        hi -= hi % frame + MARKER - frame
    assert lo + MARKER <= hi, "too short for two markers"
    # The meter looks for a lag near none, so its truth starts near the
    # stream's first symbol.
    base = max(first - SLACK, 0)
    meter = BerMeter(m=2)
    meter.set_truth(em.sent[base:])
    at = []
    for t0 in (hi, lo):  # the first marker last: score() uses the latest
        assert meter.align(
            sym, t0=t0 - base, n_marker=MARKER, lag_span=2 * SLACK
        ), "its data was not found in the symbols"
        assert np.cos(meter.phase) > 0, "its symbols are inverted"
        at.append(meter.lag)
    assert at[0] == at[1], "a symbol was lost or repeated"
    sent = base + at[1]  # the symbol sent, for the first one read
    for f in range(sent // frame * frame, sent + len(sym), frame):
        meter.score(sym, max(f + only - sent, 0), max(f + frame - sent, 0))
    ber = meter.ber()
    assert ber.lo < MAX_BER, f"{ber.errors} of {ber.symbols} bits wrong"
    return ber


def check(rec: dict, held: np.ndarray, emitters) -> dict:
    """The run's claims, asserted from the pool's own reports.

    Settling margins: an emitter is counted from 0.5 s after it arrives,
    and a departed one from ``fade_hold_s`` plus 0.2 s after it leaves.
    """
    settle = int(0.5 / PUSH_S)
    gone = int((FADE_HOLD_S + 0.2) / PUSH_S)
    arrive_ms = {}
    for k, (name, _, _, (a, b)) in enumerate(EMITTERS):
        span = held[a + settle : b]
        n_holders = (span == k).sum(axis=1)
        assert (n_holders == 1).all(), (
            f"{name}: held by {set(n_holders)} receivers while on the air"
        )
        first = np.flatnonzero((held[a:b] == k).any(axis=1))[0]
        # Read at the end of the push it was first held in.
        arrive_ms[name] = (first + 1) * PUSH_S * 1e3
        if b < N_PUSHES:  # left: released within the hold time
            assert not (held[b + gone :] == k).any(), (
                f"{name} still held after it left"
            )
            last = np.flatnonzero((held == k).any(axis=1))[-1]
            release_ms = (last + 1 - b) * PUSH_S * 1e3
    # A departure freed a receiver, and the newcomer took it.
    assert rec["released_lost"] >= 1
    b_rx = int(np.flatnonzero((held == 1).any(axis=0))[0])
    d_rx = int(np.flatnonzero((held == 3).any(axis=0))[0])
    assert b_rx == d_rx, "D was taken by the receiver B freed"
    # Every receiver holding a signal at the end has symbol lock.
    for i in range(N_RECEIVERS):
        assert rec["locked"][-1, i] == 1, f"receiver {i} not symbol-locked"
    # Each emitter's data is its own, and not inverted.
    data = {}
    for k, (name, _, _, (_, b)) in enumerate(EMITTERS):
        try:
            data[name] = read_data(*own_symbols(rec, held, k, b), emitters[k])
        except AssertionError as e:
            raise AssertionError(f"{name}: {e}") from None
    return {
        "arrive_ms": arrive_ms,
        "b_rx": b_rx,
        "release_ms": release_ms,
        "data": data,
    }


# --8<-- [end:validate]


def main(out_path: str = "async_dsss_pool_demo.png") -> None:
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    emitters = make_emitters()
    rec = run(stream(emitters))
    held = holder_of(rec, emitters)
    t = check(rec, held, emitters)
    for name, ms in t["arrive_ms"].items():
        print(f"{name}: held {ms:.0f} ms after it arrived")
    print(
        f"B left; receiver {t['b_rx']} was released "
        f"{t['release_ms']:.0f} ms later "
        f"({rec['released_lost']} release(s), "
        f"{rec['released_duplicate']} duplicate(s)) and took D, "
        f"{ESN0_DB['A'] - ESN0_DB['D']:.0f} dB below A"
    )
    for name, ber in t["data"].items():
        print(
            f"{name}: {ber.errors} of {ber.symbols} data bits wrong, "
            f"a rate of at most {ber.hi:.1e}"
        )

    colors = ["#1f77b4", "#ff7f0e", "#2ca02c", "#d62728"]
    t_s = np.arange(N_PUSHES) * PUSH_S
    fig = plt.figure(figsize=(10, 9.5))
    gs = fig.add_gridspec(3, N_RECEIVERS, height_ratios=[1.3, 0.9, 1])
    top = fig.add_subplot(gs[0, :])
    # The emitters on the air, then what each receiver holds.
    for k, (name, freq, _, (a, b)) in enumerate(EMITTERS):
        top.broken_barh(
            [(a * PUSH_S, (b - a) * PUSH_S)],
            (N_RECEIVERS + 0.6 + 0.5 * k, 0.4),
            color=colors[k],
            alpha=0.5,
        )
        top.text(
            a * PUSH_S + 0.02,
            N_RECEIVERS + 0.8 + 0.5 * k,
            f"{name} ({freq:+.0f} Hz, {ESN0_DB[name]:.0f} dB)",
            fontsize=7,
            va="center",
        )
    for i in range(N_RECEIVERS):
        y = N_RECEIVERS - 1 - i
        for k in range(len(EMITTERS)):
            on = held[:, i] == k
            edges = np.flatnonzero(np.diff(np.r_[0, on, 0]))
            top.broken_barh(
                [
                    (s * PUSH_S, (f - s) * PUSH_S)
                    for s, f in zip(edges[::2], edges[1::2])
                ],
                (y + 0.1, 0.8),
                color=colors[k],
            )
        for k, (_, _, _, (_, end)) in enumerate(EMITTERS):
            late = (held[:, i] == k) & (np.arange(N_PUSHES) >= end)
            if late.any():
                s0, s1 = np.flatnonzero(late)[[0, -1]]
                top.broken_barh(
                    [(s0 * PUSH_S, (s1 + 1 - s0) * PUSH_S)],
                    (y + 0.1, 0.8),
                    facecolor="none",
                    edgecolor="k",
                    hatch="///",
                    lw=0,
                    label="held after it left" if i == 1 else None,
                )
        busy = rec["state"][:, i] == 1
        top.fill_between(
            t_s,
            y + 0.1,
            y + 0.9,
            where=busy,
            step="post",
            color="0.6",
            lw=0,
            label="refining" if i == 0 else None,
        )
    top.set_yticks(
        [y + 0.5 for y in range(N_RECEIVERS)]
        + [N_RECEIVERS + 0.8 + 0.5 * k for k in range(len(EMITTERS))]
    )
    top.set_yticklabels(
        [f"receiver {N_RECEIVERS - 1 - i}" for i in range(N_RECEIVERS)]
        + ["on air"] * len(EMITTERS),
        fontsize=8,
    )
    top.set_xlim(0, N_PUSHES * PUSH_S)
    top.set_xlabel("time (s)")
    top.set_title(
        "What each receiver holds (colour = emitter; gaps = searching)",
        fontsize=9,
    )
    top.legend(fontsize=7, loc="lower left")
    top.grid(alpha=0.25, axis="x")
    # Receiver 1 over time: B's symbols, silence while it is idle after
    # the release, then D's.
    mid = fig.add_subplot(gs[1, :], sharex=top)
    push, sym = rec["sym_push"][1], rec["symbols"][1]
    # Each symbol's place among those its push emitted, spread over it.
    nth = np.arange(len(push)) - np.searchsorted(push, push)
    sym_t = (push + nth / np.bincount(push)[push]) * PUSH_S
    mid.plot(sym_t, sym.real, ".", ms=1.2, color="k", label="I")
    mid.plot(sym_t, sym.imag, ".", ms=1.2, color="0.6", label="Q")
    for k in (1, 3):
        on = held[:, 1] == k
        idx = np.flatnonzero(on)
        if idx.size:
            mid.axvspan(
                idx[0] * PUSH_S,
                (idx[-1] + 1) * PUSH_S,
                color=colors[k],
                alpha=0.12,
                lw=0,
            )
    mid.set_ylim(-2.0, 2.0)
    mid.set_ylabel("symbol")
    # The symbol lock flag, status().symbol_locked, on its own 0/1 axis: what
    # says the symbols are a signal's (it drops when B leaves, before the
    # release, and the receiver emits noise until then).
    lk = mid.twinx()
    lk.step(
        t_s,
        rec["locked"][:, 1],
        where="post",
        color="#9467bd",
        lw=1.4,
        label="symbol lock",
    )
    lk.set_ylim(-0.1, 1.1)
    lk.set_yticks([0, 1])
    lk.set_ylabel("symbol_locked", color="#9467bd")
    # One legend, on the left, holding both axes' entries; drawn on the
    # twin, which sits on top.
    h1, l1 = mid.get_legend_handles_labels()
    h2, l2 = lk.get_legend_handles_labels()
    lk.legend(h1 + h2, l1 + l2, fontsize=7, loc="upper left", markerscale=6)
    mid.set_xlabel("time (s)")
    mid.set_title(
        "Receiver 1's symbols and its symbol lock: B, then "
        "searching, then D (shading = emitter held)",
        fontsize=9,
    )
    mid.grid(alpha=0.25)
    for i in range(N_RECEIVERS):
        ax = fig.add_subplot(gs[2, i])
        s = rec["symbols"][i][-600:]
        k = held[-1, i]
        ax.plot(s.real, s.imag, ".", ms=2, color=colors[k] if k >= 0 else "k")
        ax.set_aspect("equal")
        lim = 1.6 * max(1e-9, np.abs(s).max())
        ax.set_xlim(-lim, lim)
        ax.set_ylim(-lim, lim)
        ax.set_title(
            f"receiver {i}: {EMITTERS[k][0] if k >= 0 else '-'}, "
            "last 600 symbols",
            fontsize=8,
        )
        ax.grid(alpha=0.25)
    fig.suptitle(
        f"Ccsds415Pool at {POINT.carrier_freq_hz / 1e9:.1f} GHz: "
        f"{N_RECEIVERS} receivers, {len(EMITTERS)} emitters on Gold-{SF}, "
        "each at its own Es/N0",
        fontsize=10,
    )
    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "async_dsss_pool_demo.png")

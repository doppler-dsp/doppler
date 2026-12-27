"""async_dsss_pool_scene.py -- ten emitters come and go through one
:class:`~doppler.dsss.Ccsds415Pool`, each on its own moving Doppler.

The link is the CCSDS 415.1-B-1 forward link at the low end of its band. Six
receivers share one stream. Ten emitters on one Gold code reach it over six
seconds, at most six on the air at once, each at its own code phase and level
(within +-8 dB of one another), and each on its own Doppler: a start inside
the link's +-1,500 Hz and a rate inside its 11 Hz/s, applied to the chip
clock as well as the carrier. The pool's controller runs one search over the
whole carrier range while any receiver is idle, seeds idle receivers from its
picks, strongest first, and a receiver returns to idle when its emitter
leaves.

What the run shows:

- **Each emitter is held by one receiver, from soon after it arrives to
  when it leaves.** The receiver's carrier follows the emitter's Doppler,
  its symbol lock stays up, and its symbols are that emitter's data.
- **A departure frees a receiver, and a newcomer takes it.** Ten emitters
  pass through six receivers.
- **A weak emitter is taken beside a much stronger one.** A search that
  skips the signals already held must tell a second signal from the stronger
  ones' sidelobes. F arrives 16 dB below E, inside what the design declares
  for two emitters on different carriers (``async-dsss-receiver.md`` §8.2),
  and is taken and locked while E is still on the air.

The emitter, the way a receiver is matched to one, and the way its data is
read are ``async_dsss_pool_demo.py``'s. The checks and the figure read only
what the pool reports: each receiver's ``status()`` and symbols, after every
push.

Run:  python -m doppler.examples.async_dsss_pool_scene  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:signal]
import numpy as np

from doppler.examples._extra import require
from doppler.examples.async_dsss_pool_demo import (
    FS,
    GOLD,
    POINT,
    PUSH,
    PUSH_S,
    Emitter,
    holder_of,
    own_symbols,
    read_data,
)
from doppler.source import AWGN
from doppler.wfm import wfm_awgn_amplitude

ESN0_REF_DB = 14.0  # Es/N0 of an emitter at level 0 dB; the floor is 4 dB
FADE_HOLD_S = 0.1  # both lock detectors down this long before a release
N_RECEIVERS = 6
SEED_NOISE = 5

#: The emitters: name, level (dB, against ESN0_REF_DB), Doppler at arrival
#: (Hz) and its rate (Hz/s), offset (samples into its first push, so the code
#: phases sit about a hundred chips apart) and the pushes it is on the air,
#: [first, end).
EMITTERS = (
    ("A", +0.0, +1200.0, -11.0, 3500, (6, 786)),
    ("B", -6.0, -1400.0, +11.0, 3500, (39, 393)),
    ("C", +5.0, +300.0, +5.0, 100, (79, 589)),
    ("D", -3.0, -400.0, -8.0, 300, (138, 1180)),
    ("E", +8.0, +900.0, -11.0, 600, (196, 589)),
    ("F", -8.0, -900.0, +7.0, 2600, (432, 982)),
    ("G", +2.0, +700.0, +9.0, 3100, (511, 1180)),
    ("H", -5.0, -1300.0, +11.0, 500, (629, 1080)),
    ("I", +6.0, +0.0, -10.0, 1900, (805, 1180)),
    ("J", -2.0, -650.0, -4.0, 2400, (884, 1180)),
)
N_PUSHES = 1180  # 6 s


def make_emitters() -> list[Emitter]:
    """:data:`EMITTERS`, each with its Doppler in ppm of the carrier."""
    ppm = 1e6 / POINT.carrier_freq_hz
    return [
        Emitter(
            hz * ppm,
            rate * ppm,
            a * PUSH + offset,
            k,  # each emitter its own data
            int((b - a) * PUSH_S * POINT.symbol_rate) + 64,
        )
        for k, (_, _, hz, rate, offset, (a, b)) in enumerate(EMITTERS)
    ]


def stream(emitters, seed: int = SEED_NOISE):
    """The capture, a push at a time: each emitter at its level while it is
    on the air, plus :class:`~doppler.source.AWGN` at the noise a level-0
    emitter sees as ESN0_REF_DB."""
    snr_db = ESN0_REF_DB - 10.0 * np.log10(FS / POINT.symbol_rate)
    noise = AWGN(seed=seed, amplitude=float(wfm_awgn_amplitude(snr_db, 1.0)))
    for e in range(N_PUSHES):
        x = np.zeros(PUSH, np.complex64)
        for em, (_, level, _, _, _, (a, b)) in zip(emitters, EMITTERS):
            if a <= e < b:
                at = max(em.start - e * PUSH, 0)
                x[at:] += np.float32(10.0 ** (level / 20.0)) * em.take(
                    PUSH - at
                )
        yield x + noise.generate(PUSH)


# --8<-- [end:signal]

from doppler.dsss import Ccsds415Pool


# --8<-- [start:pool]
def run(pushes) -> dict:
    """Push the capture one group at a time and record every receiver's
    status after each push.

    The pool is built like one :class:`~doppler.dsss.Ccsds415Receiver`, plus
    ``n_receivers``. The carrier it is given lets each receiver's code loop
    follow the clock stretch its Doppler implies, and ``fade_hold_s`` arms
    the release rule that frees a receiver whose emitter left.

    Returns
    -------
    rec : dict
        ``state``, ``doppler``, ``phase``, ``locked`` (symbol lock) and
        ``usable`` (``status().locked`` and ``polarity_known``), each
        ``(pushes, receivers)``;
        ``symbols``, every symbol each receiver emitted, and ``sym_push``,
        the push that emitted each; and the pool's release counts.
    """
    pool = Ccsds415Pool(
        GOLD,
        n_receivers=N_RECEIVERS,
        carrier_freq_hz=POINT.carrier_freq_hz,
        fade_hold_s=FADE_HOLD_S,
    )
    shape = (N_PUSHES, N_RECEIVERS)
    rec = {
        "state": np.zeros(shape, int),
        "doppler": np.zeros(shape),
        "phase": np.zeros(shape),
        "locked": np.zeros(shape, int),
        "usable": np.zeros(shape, int),
    }
    symbols = [[] for _ in range(N_RECEIVERS)]
    for e, x in enumerate(pushes):
        pool.push(x)
        for i in range(N_RECEIVERS):
            st = pool.status(i)
            rec["state"][e, i] = st.state
            rec["doppler"][e, i] = st.doppler_hz
            rec["phase"][e, i] = st.chip_phase
            rec["locked"][e, i] = st.symbol_locked
            rec["usable"][e, i] = st.locked and st.polarity_known
            symbols[i].append(np.array(pool.symbols(i)))
    rec["symbols"] = [np.concatenate(s) for s in symbols]
    rec["sym_push"] = [
        np.repeat(np.arange(N_PUSHES), [len(p) for p in s]) for s in symbols
    ]
    rec["released"] = {
        "lost": pool.released_lost,
        "duplicate": pool.released_duplicate,
        "ghost": pool.released_ghost,
    }
    return rec


# --8<-- [end:pool]


# --8<-- [start:validate]
SETTLE_S = 0.5  # time allowed from arrival to a hold, and to symbol lock
GONE_S = FADE_HOLD_S + 0.2  # time allowed from departure to release
#: How far a locked carrier may sit from its emitter: what the link's fastest
#: Doppler moves in a second. One that stood still would soon be past it.
FOLLOW_HZ = POINT.doppler_rate * 1.0


def check(rec: dict, held: np.ndarray, emitters) -> dict:
    """The run's claims, asserted from the pool's own reports."""
    settle = int(SETTLE_S / PUSH_S)
    gone = int(GONE_S / PUSH_S)
    pushes = np.arange(N_PUSHES)
    res = {"held_ms": {}, "lock_at": {}, "off_hz": {}, "data": {}}
    # Every receiver that holds a signal holds an emitter, not a sidelobe.
    busy = np.isin(rec["state"], (1, 2))
    assert (held[busy] >= 0).all(), "a receiver holds no emitter's signal"
    for k, (name, _, _, _, _, (a, b)) in enumerate(EMITTERS):
        # Held by one receiver, never two, from soon after it arrives to
        # when it leaves, and released soon after.
        n_holders = (held == k).sum(axis=1)
        assert n_holders.max() == 1, f"{name}: held by {n_holders.max()}"
        first = int(np.flatnonzero(n_holders)[0])
        assert first - a <= settle, f"{name}: taken late"
        assert n_holders[first:b].all(), f"{name}: dropped"
        assert not n_holders[b + gone :].any(), f"{name}: held after"
        i = int(np.flatnonzero(held[first] == k)[0])
        assert (held[first:b, i] == k).all(), f"{name}: changed receiver"
        # Its symbol lock comes up and stays, and its carrier follows.
        on = (held[:, i] == k) & (pushes < b)
        locked = on & (rec["locked"][:, i] == 1)
        assert locked.any(), f"{name}: never symbol-locked"
        up = int(np.flatnonzero(locked)[0])
        assert up - a <= settle, f"{name}: symbol lock late"
        assert locked[up:b].all(), f"{name}: symbol lock dropped"
        off = rec["doppler"][up:b, i] - emitters[k].doppler_hz(
            (pushes[up:b] + 1) * PUSH
        )
        worst = float(np.abs(off).max())
        assert worst <= FOLLOW_HZ, f"{name}: carrier {worst:.0f} Hz off"
        # Its data is what the emitter sent.
        try:
            res["data"][name] = read_data(
                *own_symbols(rec, held, k, b), emitters[k]
            )
        except AssertionError as e:
            raise AssertionError(f"{name}: {e}") from None
        res["held_ms"][name] = (first + 1 - a) * PUSH_S * 1e3
        res["lock_at"][name] = up
        res["off_hz"][name] = worst
    # Ten emitters passed through six receivers, each departure freeing one.
    left = sum(b < N_PUSHES for *_, (_, b) in EMITTERS)
    assert rec["released"] == {"lost": left, "duplicate": 0, "ghost": 0}
    # F was locked while E, 16 dB above it, was still on the air.
    air = {name: span for name, *_, span in EMITTERS}
    assert res["lock_at"]["F"] < air["E"][1], "F: not locked beside E"
    return res


# --8<-- [end:validate]

COLORS = [
    "#1f77b4",
    "#ff7f0e",
    "#2ca02c",
    "#d62728",
    "#9467bd",
    "#8c564b",
    "#e377c2",
    "#7f7f7f",
    "#bcbd22",
    "#17becf",
]


def main(out_path: str = "async_dsss_pool_scene.png") -> None:
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    emitters = make_emitters()
    rec = run(stream(emitters))
    held = holder_of(rec, emitters)
    res = check(rec, held, emitters)
    for name, ms in res["held_ms"].items():
        ber = res["data"][name]
        print(
            f"{name}: held {ms:.0f} ms after it arrived; locked, its carrier "
            f"stays within {res['off_hz'][name]:.1f} Hz; "
            f"{ber.errors} of {ber.symbols} data bits wrong, a "
            f"rate of at most {ber.hi:.1e}"
        )
    r = rec["released"]
    print(
        f"releases: {r['lost']} lost, {r['duplicate']} duplicate, "
        f"{r['ghost']} ghost"
    )

    pushes = np.arange(N_PUSHES)
    t_s = pushes * PUSH_S
    fig, (top, mid, bot) = plt.subplots(
        3,
        1,
        figsize=(10, 11),
        sharex=True,
        gridspec_kw={"height_ratios": [1.6, 1.2, 1]},
    )
    # Doppler against time, and how far each has moved since it arrived:
    # each emitter's truth while on the air, faint and wide, and over it the
    # tracked carrier of the receiver that holds it.
    for k, (name, level, hz, _, _, (a, b)) in enumerate(EMITTERS):
        truth = emitters[k].doppler_hz((pushes + 1) * PUSH)
        for ax, base in ((top, 0.0), (mid, hz)):
            ax.plot(
                t_s[a:b], truth[a:b] - base, color=COLORS[k], lw=7, alpha=0.22
            )
            for i in range(N_RECEIVERS):
                on = (held[:, i] == k) & (rec["locked"][:, i] == 1)
                f = np.where(on, rec["doppler"][:, i] - base, np.nan)
                ax.plot(t_s, f, color=COLORS[k], lw=1.2)
        top.text(
            a * PUSH_S,
            hz + 70,
            f"{name} {level:+.0f} dB",
            color=COLORS[k],
            fontsize=8,
            weight="bold",
        )
        mid.text(
            t_s[b - 1] + 0.03,
            truth[b - 1] - hz,
            name,
            color=COLORS[k],
            fontsize=8,
            weight="bold",
            va="center",
        )
    # F locked beside E, 16 dB stronger and still on the air.
    names = [e[0] for e in EMITTERS]
    lv = {e[0]: e[1] for e in EMITTERS}
    f_k, u = names.index("F"), res["lock_at"]["F"]
    f_u = float(emitters[f_k].doppler_hz((u + 1) * PUSH))
    top.annotate(
        f"F locks {lv['E'] - lv['F']:.0f} dB below E, still on the air",
        xy=(u * PUSH_S, f_u),
        xytext=(u * PUSH_S - 1.9, f_u - 230),
        fontsize=8,
        color=COLORS[f_k],
        arrowprops={"arrowstyle": "->", "color": COLORS[f_k], "lw": 0.8},
    )
    edge = POINT.doppler_uncertainty
    top.set_ylim(-edge, edge)
    top.set_ylabel("Doppler (Hz)")
    top.set_title(
        "Each emitter's Doppler on the air (wide, faint) and, once symbol-"
        "locked, the carrier of the receiver that holds it (thin)",
        fontsize=9,
    )
    top.grid(alpha=0.25)
    mid.set_ylabel("change (Hz)")
    mid.set_title(
        "The same, less each emitter's Doppler on arrival", fontsize=9
    )
    mid.grid(alpha=0.25)
    # Symbol lock per receiver, coloured by the emitter it holds.
    for i in range(N_RECEIVERS):
        y = N_RECEIVERS - 1 - i
        for k in range(len(EMITTERS)):
            on = (held[:, i] == k) & (rec["locked"][:, i] == 1)
            edges = np.flatnonzero(np.diff(np.r_[0, on, 0]))
            bot.broken_barh(
                [
                    (s * PUSH_S, (f - s) * PUSH_S)
                    for s, f in zip(edges[::2], edges[1::2])
                ],
                (y + 0.15, 0.7),
                color=COLORS[k],
            )
        # Not idle (3) and not symbol-locked, in two kinds: ASSIGNED, a
        # seed's pull-in before its first lock, and HELD, after a lock was
        # lost, its loops holding until the release fires
        # (docs/design/async-dsss-receiver.md §10).
        state, locked = rec["state"][:, i], rec["locked"][:, i]
        busy = (state != 3) & (locked == 0)
        locked_since_seed = np.zeros_like(busy)
        seen = False
        for t in range(len(busy)):
            seen = False if state[t] == 3 else (seen or bool(locked[t]))
            locked_since_seed[t] = seen
        # Held is hatched, not a darker grey: a grey emitter's own bar (H)
        # would read the same.
        for hatch, where, label in (
            (None, busy & ~locked_since_seed, "assigned, not yet locked"),
            ("////", busy & locked_since_seed, "held, lock lost"),
        ):
            bot.fill_between(
                t_s,
                y + 0.15,
                y + 0.85,
                where=where,
                step="post",
                facecolor="0.85",
                edgecolor="0.35",
                hatch=hatch,
                lw=0,
                label=label if i == 0 else None,
            )
    bot.set_yticks([y + 0.5 for y in range(N_RECEIVERS)])
    bot.set_yticklabels(
        [f"receiver {N_RECEIVERS - 1 - y}" for y in range(N_RECEIVERS)],
        fontsize=8,
    )
    bot.set_xlim(0, N_PUSHES * PUSH_S)
    bot.set_xlabel("time (s)")
    bot.set_title(
        "Symbol lock, status().symbol_locked "
        "(colour = emitter held; gaps = idle)",
        fontsize=9,
    )
    bot.legend(fontsize=7, loc="lower left")
    bot.grid(alpha=0.25, axis="x")
    fig.suptitle(
        f"Ccsds415Pool at {POINT.carrier_freq_hz / 1e9:.1f} GHz: "
        f"{len(EMITTERS)} emitters through {N_RECEIVERS} receivers on "
        f"Gold-{POINT.code_len}, Es/N0 {ESN0_REF_DB:.0f} dB +- 8 dB",
        fontsize=11,
    )
    fig.tight_layout()
    fig.savefig(out_path, dpi=110)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(*sys.argv[1:2])

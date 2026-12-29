"""async_dsss_pool_scene.py -- five seconds of real sky through one
:class:`~doppler.dsss.Ccsds415Pool`.

The satellites are those in view of one station, on their public orbits,
from a moment drawn at random from those with ten up. All send on one Gold
code, each its own data, at its own code phase, level and Doppler. The pool
starts cold: its one search finds them, and each of ten receivers takes one,
locks, finds the sign of its bits and reads its data.

The emitter and the way its data is read are ``async_dsss_pool_demo.py``'s.
The checks and the figure read only what the pool reports.

Run:  python -m doppler.examples.async_dsss_pool_scene  [out.png]
"""

from __future__ import annotations

import sys
from pathlib import Path

TRACKS = Path(__file__).with_name("async_dsss_pool_scene_tracks.csv")

# --8<-- [start:signal]
import csv

import numpy as np

from doppler.examples._extra import require
from doppler.examples.async_dsss_pool_demo import (
    FS,
    GOLD,
    POINT,
    PUSH,
    PUSH_S,
    SF,
    Emitter,
    holder_of,
    own_symbols,
    read_data,
)
from doppler.source import AWGN
from doppler.wfm import Ccsds415Frame, wfm_awgn_amplitude

FLOOR_DB = 4.0  # Es/N0 where the table has level 0 dB, the link's lowest
SEED_NOISE = 5


def load_tracks(path):
    """The window's pushes, and for each satellite in it when it is up,
    seconds into the window, and its rows, one a second."""
    blocks = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            blocks[line[2:]] = block = []
        else:
            block.append(line)
    (window,) = csv.DictReader(blocks["window"])
    begin, end = float(window["from_s"]), float(window["to_s"])
    rows = {}
    for row in csv.DictReader(blocks["knots"]):
        now = {k: float(v) for k, v in row.items()}
        now["t_s"] -= begin
        rows.setdefault(row["sat"], []).append(now)
    sats = [
        (
            max(float(s["rise_s"]), begin) - begin,
            min(float(s["set_s"]), end) - begin,
            rows[s["sat"]],
        )
        for s in csv.DictReader(blocks["satellites"])
        if len(rows.get(s["sat"], [])) > 1
    ]
    return int((end - begin) / PUSH_S), sats


class Satellite(Emitter):
    """The pool demo's emitter, on the air while its satellite is up.

    In so short a time its Doppler is a straight line. A frame is under way
    when the first push takes it, at the code phase the table gives.
    """

    def __init__(self, k, up_s, down_s, rows):
        self.name, a, b = chr(65 + k), rows[0], rows[-1]
        self.azimuth, self.elevation = a["az_deg"], a["el_deg"]
        self.esn0_db = FLOOR_DB + (a["level_db"] + b["level_db"]) / 2
        self.span = int(np.ceil(up_s / PUSH_S)), int(down_s / PUSH_S)
        ppm = 1e6 / POINT.carrier_freq_hz
        rate = (b["residual_hz"] - a["residual_hz"]) / (b["t_s"] - a["t_s"])
        early = np.random.default_rng(k).uniform() * POINT.frame_sym
        early = 0.01 + early / POINT.symbol_rate  # s into its frames
        super().__init__(
            (a["residual_hz"] - rate * early) * ppm,
            rate * ppm,
            int((a["t_s"] - early) * FS),
            k,
            int((down_s - up_s + 3.0) * POINT.symbol_rate),
        )
        here = self.span[0] * PUSH
        want = a["code_chips"] + POINT.chip_rate * here / FS
        ahead = (float(self.phase(here)) - want) % SF
        self.start += round(ahead / POINT.chip_rate * FS)
        self.take(here - self.start)


def stream(sats, n_pushes, seed: int = SEED_NOISE):
    """The capture, a push at a time: each satellite at its own Es/N0, plus
    :class:`~doppler.source.AWGN`."""
    snr_db = -10.0 * np.log10(FS / POINT.symbol_rate)  # Es/N0 of 0 dB
    noise = AWGN(seed=seed, amplitude=float(wfm_awgn_amplitude(snr_db, 1.0)))
    for e in range(n_pushes):
        x = noise.generate(PUSH)
        for s in sats:
            if s.span[0] <= e < s.span[1]:
                x = x + np.float32(10 ** (s.esn0_db / 20)) * s.take(PUSH)
        yield x


# --8<-- [end:signal]

from doppler.dsss import Ccsds415Pool


# --8<-- [start:pool]
def run(pushes) -> dict:
    """Push the capture; keep every receiver's status and symbols."""
    pool = Ccsds415Pool(
        GOLD,
        n_receivers=10,
        carrier_freq_hz=POINT.carrier_freq_hz,
        frame=Ccsds415Frame(),
    )
    status, symbols = [], [[] for _ in range(pool.n_receivers)]
    for x in pushes:
        pool.push(x)
        now = [pool.status(i) for i in range(pool.n_receivers)]
        status.append(
            [
                (
                    st.state,
                    st.chip_phase,
                    st.doppler_hz,
                    st.locked and st.polarity_known,
                )
                for st in now
            ]
        )
        for i, own in enumerate(symbols):
            own.append(np.array(pool.symbols(i)))
    names = ("state", "phase", "doppler", "usable")
    rec = dict(zip(names, np.moveaxis(np.array(status, float), 2, 0)))
    rec["symbols"] = [np.concatenate(s) for s in symbols]
    rec["sym_push"] = [
        np.repeat(np.arange(len(s)), [len(p) for p in s]) for s in symbols
    ]
    return rec


# --8<-- [end:pool]


# --8<-- [start:validate]
def check(rec, held, sats):
    """The run's claims, asserted from the pool's own reports, for every
    satellite.

    The standard gives a receiver 20 s from a satellite's arrival to lock
    (415.1-B-1 section 7.4.1). Here the window's end is the limit, a quarter
    of that, for a lock and for the sign of the bits.
    """
    busy = np.isin(rec["state"], (1, 2))
    assert (held[busy] >= 0).all(), "a receiver holds no satellite"
    for k, s in enumerate(sats):
        on = held == k
        up = on & (rec["usable"] == 1)
        assert up.any(), f"{s.name}: its bits never usable"
        assert on.sum(axis=1).max() == 1, f"{s.name}: held twice"
        first = int(np.flatnonzero(up.any(axis=1))[0])
        s.ready_s = (first + 1 - s.span[0]) * PUSH_S
        s.ber = read_data(*own_symbols(rec, held, k, s.span[1]), s)


# --8<-- [end:validate]


def main(out_path: str = "async_dsss_pool_scene.png") -> None:
    require("matplotlib")
    n, tracks = load_tracks(TRACKS)
    sats = [Satellite(k, *track) for k, track in enumerate(tracks)]
    rec = run(stream(sats, n))
    held = holder_of(rec, sats)
    check(rec, held, sats)
    for s in sats:
        print(
            f"{s.name}: {s.elevation:.0f} deg up, {s.esn0_db:.1f} dB, "
            f"usable after {s.ready_s:.2f} s, "
            f"{s.ber.errors} of {s.ber.symbols} data bits wrong"
        )
    last = max(s.ready_s for s in sats)
    print(f"the last to be usable took {last:.2f} s")
    draw(rec, held, sats, out_path)
    print(f"wrote {out_path}")


AIR, POOL = "0.72", "#257de0"  # what is on the air, and what the pool does


def draw(rec, held, sats, out_path):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    n, m = held.shape
    t = (np.arange(n) + 1) * PUSH_S
    fig = plt.figure(figsize=(12, 7), layout="constrained")
    grid = fig.add_gridspec(2, 2, width_ratios=[1.1, 1.3])
    sky = fig.add_subplot(grid[:, 0], projection="polar")
    dop, rx = fig.add_subplot(grid[0, 1]), fig.add_subplot(grid[1, 1])
    sky.set_theta_zero_location("N")
    sky.set_theta_direction(-1)
    sky.set_rlim(90, 0)
    sky.set_rlabel_position(135)
    sky.set_rticks([10, 30, 60], ["10°", "30°", "60°"], color="0.5")
    sky.set_xticks(np.radians([0, 90, 180, 270]), ["N", "E", "S", "W"])
    sky.set_title(
        "The sky over the station. The rim is the horizon;\n"
        "below the 10° ring nothing is received"
    )
    ends = np.array([s.doppler_hz(s.span[1] * PUSH) for s in sats])
    # The names, in one column: spread so that none lies on another.
    order = np.argsort(ends)
    rank = np.argsort(order)
    gap = 0.06 * max(np.ptp(ends), 1.0)
    lift = np.maximum.accumulate(ends[order] - gap * np.arange(len(sats)))
    lift = lift + gap * np.arange(len(sats))
    names = (lift + np.median(ends[order] - lift))[rank]
    for k, s in enumerate(sats):
        a, b = s.span
        at = np.radians(s.azimuth), s.elevation
        sky.scatter(*at, s=35 * s.esn0_db, color=AIR)
        sky.annotate(s.name, at, ha="center", va="center", weight="bold")
        truth = s.doppler_hz((np.arange(n) + 1) * PUSH)
        dop.plot(t[a:b], truth[a:b], color=AIR, lw=6, zorder=1)
        dop.annotate(
            s.name, (t[b - 1], truth[b - 1]), (1.05, names[k]),
            textcoords=dop.get_yaxis_transform(), va="center", weight="bold",
            annotation_clip=False,
            arrowprops={"arrowstyle": "-", "color": AIR},
        )  # fmt: skip
        for i in range(m):
            on = held[:, i] == k
            usable = on & (rec["usable"][:, i] == 1)
            f = np.where(usable, rec["doppler"][:, i], np.nan)
            dop.plot(t, f, color=POOL, lw=1.5, zorder=3)
            for where, alpha in ((on & ~usable, 0.3), (usable, 1.0)):
                rx.fill_between(
                    t, i - 0.38, i + 0.38, where=where, step="pre",
                    color=POOL, alpha=alpha, lw=0,
                )  # fmt: skip
            if on.any():
                rx.text(t[on].mean(), i, f"{s.name}, {s.esn0_db:.0f} dB",
                        color="white", weight="bold",
                        ha="center", va="center")  # fmt: skip
    dop.set_title("Doppler (Hz): on the air (grey), its receiver's (blue)")
    rx.set_title("Who holds whom, at its Es/N0: pale until usable")
    rx.set_yticks(range(m), [f"receiver {i}" for i in range(m)])
    rx.set_ylim(m - 0.5, -0.5)
    rx.set_xlabel("time (s)")
    for ax in (dop, rx):
        ax.set_xlim(0, t[-1])
        ax.grid(alpha=0.25)
        ax.set_axisbelow(True)
        ax.spines[["top", "right"]].set_visible(False)
    fig.savefig(out_path, dpi=110)


if __name__ == "__main__":
    main(*sys.argv[1:2])

#!/usr/bin/env python3
"""wlan_presets_demo.py -- the 802.11 presets, one knob at a time.

``wlan=N`` is a preset: one number (the 20 MHz data rate in Mb/s) names a
constellation and a code rate, and everything else has a default. This
script turns each knob on its own, draws what changes, and checks it.

It writes one figure for each knob to the current directory. The guide page
``docs/guide/wlan-presets.md`` shows them, with the code that renders each
signal.

Run it::

    python src/doppler/examples/wlan_presets_demo.py
"""

from __future__ import annotations

import zlib

# --8<-- [start:render]
from itertools import product

import numpy as np

from doppler.spectral import FFT, PSD
from doppler.wfm import Composer, Segment, Synth
from doppler.wlan import Wlan

# The presets: every data rate the library's table has, in Mb/s at 20 MHz
PAIRS = product(
    ("bpsk", "qpsk", "qam16", "qam64"), ("r12", "r23", "r34", "r56")
)
RATES = sorted(
    {Wlan(constellation=c, code_rate=r).rate_mbps for c, r in PAIRS} - {0}
)


def render(**knobs):
    """An 802.11 scene: every default, except the knobs you name."""
    return Composer([Segment(type="ofdm", **knobs)]).compose()


def octets(n):
    """`n` payload octets as the bits a data source takes (a ramp)."""
    return np.unpackbits(np.arange(n, dtype=np.uint8))


x = render(wlan=54)  # a whole PPDU: 100-octet PSDU, 20 MHz, no noise
# --8<-- [end:render]

# --8<-- [start:rate]
frames = {mbps: render(wlan=mbps) for mbps in RATES}
# --8<-- [end:rate]

# --8<-- [start:airtime]
PREAMBLE_US = 20.0  # L-STF 8, L-LTF 8, SIGNAL 4


def data_us(mbps, psdu):
    """The Data field's airtime at 20 MHz: 4 us an OFDM symbol."""
    return 4.0 * Wlan(mbps=mbps).n_sym(psdu)


airtime = {mbps: PREAMBLE_US + data_us(mbps, 1000) for mbps in RATES}
# --8<-- [end:airtime]

# --8<-- [start:mac]
HEADER = bytes.fromhex("08020000ffffffffffff0200000000010200000000020000")
BODY = 96  # octets

payload = {
    "wlan": 36,
    "data": octets(BODY),
    "data_len": 8 * BODY,
    "scrambler_init": 93,
}
as_is = render(mac="none", **payload)  # the payload is the PSDU
with_fcs = render(mac="fcs", **payload)  # payload + FCS: the default
with_header = render(  # header + payload + FCS
    mac="data",
    mac_header=np.unpackbits(np.frombuffer(HEADER, np.uint8)),
    **payload,
)
# --8<-- [end:mac]

# --8<-- [start:scrambler]
zeros = {"data": np.zeros(800, np.uint8), "data_len": 800}


def peak_db(x):
    """Peak over mean power, dB."""
    p = np.abs(x) ** 2
    return 10 * np.log10(p.max() / p.mean())


by_state = {
    state: render(wlan=36, fs=80e6, scrambler_init=state, **zeros)
    for state in range(1, 128)
}
peaks = {state: peak_db(x) for state, x in by_state.items()}
# --8<-- [end:scrambler]

# --8<-- [start:window]
M = 4  # fs over bandwidth
long_psdu = {"data": octets(4000), "data_len": 32000, "scrambler_init": 93}
windowed = {
    w: render(wlan=54, fs=M * 20e6, window=w, **long_psdu)
    for w in (0, 2 * M, 8 * M)  # none, the default, longer
}
# --8<-- [end:window]

# --8<-- [start:fs]
coarse = render(wlan=36, window=0, scrambler_init=93)
fine = render(wlan=36, window=0, scrambler_init=93, fs=8 * 20e6)
# --8<-- [end:fs]

# --8<-- [start:bandwidth]
narrow = {
    bandwidth: render(
        fs=40e6,
        bandwidth=bandwidth,
        constellation="qam16",
        code_rate="3/4",
        **long_psdu,
    )
    for bandwidth in (20e6, 10e6, 5e6)
}
# --8<-- [end:bandwidth]

# --8<-- [start:gap]
GAP = 600  # samples after each PPDU, at fs
burst = render(
    wlan=54,
    data=np.tile(octets(100), 3),  # three frames of 100 octets
    data_len=800,
    gap=GAP,
    snr=15.0,
    seed=1,
)
# --8<-- [end:gap]

# --8<-- [start:snr]
SNRS = (10.0, 20.0, 30.0)  # dB, over the whole sampled band
psdu_2000 = {
    "wlan": 36,
    "data": octets(2000),
    "data_len": 16000,
    "scrambler_init": 93,
}
noisy = {
    snr: render(snr=snr, snr_mode="fs", seed=3, **psdu_2000) for snr in SNRS
}
# --8<-- [end:snr]


# --8<-- [start:channels]
def two_channels(fs):
    """Two channels 30 MHz apart, the second 20 dB lower."""
    return Composer(
        [
            Segment.sum(
                Synth(type="ofdm", fs=fs, freq=-15e6, wlan=54, **long_psdu),
                Synth(
                    type="ofdm",
                    fs=fs,
                    freq=15e6,
                    wlan=54,
                    level=-20.0,  # dB below the first
                    **long_psdu,
                ),
                fs=fs,
            )
        ]
    ).compose()


FS = 160e6  # leaves room for the skirts, not only the channels
channels = two_channels(FS)
# --8<-- [end:channels]


# --8<-- [start:refused]
REFUSED = {
    "not one of the eight rates": {"wlan": 7},
    "a rate given twice": {
        "wlan": 36,
        "constellation": "qam16",
        "code_rate": "3/4",
    },
    "half of a rate": {"constellation": "qam16"},
    "wlan away from 20 MHz": {"wlan": 36, "bandwidth": 10e6},
    "fs is not a multiple of the bandwidth": {"fs": 30e6},
    "a window longer than a symbol": {"window": 81},
    "mac=data with no header": {"mac": "data"},
    "a scrambler state over 7 bits": {"scrambler_init": 128},
    "an SNR per symbol": {"snr": 10.0, "snr_mode": "esno"},
    "data that does not fill its last frame": {
        "data": octets(150),
        "data_len": 800,
    },
}
reasons = {}
for what, knobs in REFUSED.items():
    try:
        render(**knobs)
    except ValueError as err:
        reasons[what] = str(err)  # says what to change
# --8<-- [end:refused]


# --8<-- [start:read]
PILOTS = (-21, -7, 7, 21)
DATA = [k for k in range(-26, 27) if k and k not in PILOTS]


def data_points(x, n_sym, m=1):
    """Each Data symbol's 48 points: a transform of its last 64 m samples.

    The signal here has no channel and no offset, so nothing is corrected.
    A receiver has to find the start, the frequency and the channel first.
    """
    size = 64 * m
    fft = FFT(n=size)
    rows = []
    for s in range(n_sym):
        start = m * (400 + 80 * s + 16)  # preamble + SIGNAL, then the prefix
        body = np.ascontiguousarray(x[start : start + size], np.complex64)
        bins = fft.execute_cf32(body).copy()
        rows.append(bins[DATA] * np.sqrt(52) / size)
    return np.concatenate(rows).astype(np.complex64)


def spectrum(x, fs, n=1024):
    """Frequency in MHz, and averaged density in dB relative to its peak."""
    psd = PSD(n=n, fs=fs, window="blackman-harris", hop=n // 2)
    psd.accumulate(np.ascontiguousarray(x, np.complex64))
    db = np.asarray(psd.psd_db())
    f = (np.arange(len(db)) - len(db) // 2) * fs / len(db)
    return f / 1e6, db - db.max()


# --8<-- [end:read]


def n_sym(mbps, psdu):
    return Wlan(mbps=mbps).n_sym(psdu)


def check(what, ok):
    print(f"{'ok  ' if ok else 'FAIL'} {what}")
    if not ok:
        raise SystemExit(1)


# ---- checks: what each knob did, from the arrays the figures draw --------


def check_rate():
    accepted = []
    for mbps in range(1, 109):
        try:
            render(wlan=mbps)
        except ValueError:
            continue
        accepted.append(mbps)
    check("the presets are every rate wlan accepts", accepted == RATES)
    check("and each has a frame", sorted(frames) == accepted)
    check(
        "wlan=36 is the default",
        np.array_equal(frames[36], render()),
    )
    for mbps, frame in frames.items():
        n = n_sym(mbps, 100)
        check(
            f"{mbps} Mb/s: 400 + 80 x {n} samples and a 2-sample tail",
            len(frame) == 400 + 80 * n + 2,
        )
    check(
        "a faster rate is never longer on the air",
        all(airtime[a] >= airtime[b] for a, b in zip(RATES, RATES[1:])),
    )
    # Each constellation has as many points as its bits allow.
    for mbps, count in ((6, 2), (12, 4), (24, 16), (54, 64)):
        pts = rate_points(mbps)
        distinct = {(round(p.real, 2), round(p.imag, 2)) for p in pts}
        check(f"{mbps} Mb/s uses {count} points", len(distinct) == count)


def with_crc(octets_in):
    """The octets and their FCS, worked out apart from the library."""
    return octets_in + zlib.crc32(octets_in).to_bytes(4, "little")


def is_ppdu(x, psdu, state, m=1):
    """Whether `x` is the PPDU of exactly this PSDU and scrambler state."""
    want = Wlan(mbps=36, oversample=m).ppdu(
        np.frombuffer(psdu, np.uint8), state
    )
    return len(x) == len(want) and np.allclose(x, want, atol=1e-5)


def check_mac():
    body = bytes(range(BODY))
    for name, x, psdu in (
        ("none", as_is, body),
        ("fcs", with_fcs, with_crc(body)),
        ("data", with_header, with_crc(HEADER + body)),
    ):
        check(f"mac={name} sends exactly these octets", is_ppdu(x, psdu, 93))
    for (name, parts), psdu_len in zip(
        mac_parts().items(), (BODY, BODY + 4, len(HEADER) + BODY + 4)
    ):
        check(f"the {name} bar adds up", sum(parts) == psdu_len)


def check_scrambler():
    psdu = with_crc(bytes(100))
    check("every state from 1 to 127", sorted(by_state) == [*range(1, 128)])
    check(
        "each is the PPDU of its own state",
        all(is_ppdu(x, psdu, state, 4) for state, x in by_state.items()),
    )
    check(
        "each point is its own PPDU's peak",
        all(peaks[k] == peak_db(x) for k, x in by_state.items()),
    )
    check(
        "the state changes the peak",
        max(peaks.values()) - min(peaks.values()) > 1.0,
    )
    two = {"data": np.zeros(1600, np.uint8), "data_len": 800}
    a = render(wlan=36, seed=5, **two)
    check(
        "state 0 draws from the seed, so the same seed repeats",
        np.array_equal(a, render(wlan=36, seed=5, **two)),
    )
    half = len(a) // 2
    check(
        "and each PPDU draws its own state",
        not np.allclose(a[:half], a[half:]),
    )


def window_error():
    """The body's rms error against no window, per window length (%)."""
    n = n_sym(54, 4004)
    size = 64 * M
    starts = [M * (400 + 80 * s + 16) for s in range(n)]
    ref = np.concatenate([windowed[0][s : s + size] for s in starts])
    lengths = [0, 2, 4, 8, 12, 16, 20, 24, 32]
    out = []
    for w in lengths:
        y = render(wlan=54, fs=M * 20e6, window=w * M, **long_psdu)
        got = np.concatenate([y[s : s + size] for s in starts])
        out.append(
            100
            * np.sqrt(
                np.mean(np.abs(got - ref) ** 2) / np.mean(np.abs(ref) ** 2)
            )
        )
    return lengths, out


def check_window(curves, lengths, errors):
    check(
        "the default window is 100 ns (2 M samples)",
        np.array_equal(
            windowed[2 * M], render(wlan=54, fs=M * 20e6, **long_psdu)
        ),
    )
    free = [e for w, e in zip(lengths, errors) if w <= 16]
    paid = [e for w, e in zip(lengths, errors) if w > 16]
    check("a window within the guard interval is free", max(free) == 0.0)
    check("a longer one changes the symbol", min(paid) > 0.0)
    far = {}
    for label, (w, f, db) in curves.items():
        _, again = spectrum(
            render(wlan=54, fs=M * 20e6, window=w, **long_psdu), M * 20e6
        )
        check(f"the {label} curve is --window {w}", np.array_equal(db, again))
        far[w] = np.median(db[np.abs(f) > 25])
    check(
        "the curves are 0, 2 M and 8 M",
        [w for w, _, _ in curves.values()] == [0, 2 * M, 8 * M],
    )
    check(
        "each longer window lowers the far skirts by over 10 dB",
        far[0] - far[2 * M] > 10 and far[2 * M] - far[8 * M] > 10,
    )


def check_fs():
    every_8th = fine[::8]
    check(
        "with no window, every 8th sample at 8x is the 20 MHz sample",
        len(every_8th) == len(coarse)
        and np.abs(every_8th - coarse).max() < 1e-4,
    )


def check_bandwidth():
    for bandwidth, x in narrow.items():
        ratio = 20e6 / bandwidth
        m = int(40e6 / bandwidth)
        symbols = n_sym(36, 4004)
        check(
            f"{bandwidth / 1e6:g} MHz takes {ratio:g}x as long",
            len(x) == m * (400 + 80 * symbols + 2),
        )


def mac_parts():
    """Each MAC option's header, payload and FCS octets, as drawn."""
    head = len(HEADER)
    return {
        "none": (0, BODY, 0),
        "fcs (default)": (0, BODY, 4),
        "data": (head, BODY, 4),
    }


def window_curves():
    """The window figure's curves: label -> (window, MHz, dB)."""
    return {
        label: (w, *spectrum(windowed[w], M * 20e6))
        for label, w in (
            ("window 0", 0),
            ("2 M (default)", 2 * M),
            ("8 M", 8 * M),
        )
    }


def ppdu_len(mbps, psdu):
    return 400 + 80 * n_sym(mbps, psdu) + 2


def check_gap():
    one = ppdu_len(54, 104)  # 100 octets and the FCS
    check("three PPDUs and three gaps", len(burst) == 3 * (one + GAP))
    quiet = np.concatenate(
        [
            burst[k * (one + GAP) + one : (k + 1) * (one + GAP)]
            for k in range(3)
        ]
    )
    p = np.mean(np.abs(quiet) ** 2) * 10**1.5
    # the mean of N exponential powers has a relative spread of 1/sqrt(N)
    check(
        "the gaps hold noise 15 dB below unit power",
        abs(p - 1) < 5 / np.sqrt(len(quiet)),
    )


def clouds():
    """The points the SNR figure draws, and their noiseless places."""
    n = n_sym(36, 2004)
    clean = data_points(render(**psdu_2000), n)
    return clean, {snr: data_points(x, n) for snr, x in noisy.items()}


def check_noise(points, clean, snr, m):
    """Each point's noise, against the per-subcarrier SNR rule."""
    got = -10 * np.log10(np.mean(np.abs(points - clean) ** 2))
    want = snr + 10 * np.log10(64 * m / 52)
    slack = 10 * np.log10(1 + 5 / np.sqrt(len(points)))
    check(
        f"M = {m}, snr {snr:g} dB: {got:.2f} dB on a subcarrier "
        f"({want:.2f} expected)",
        abs(got - want) < slack,
    )


def check_snr(clean, drawn):
    check("the figure's SNRs", list(drawn) == [10.0, 20.0, 30.0])
    for snr, points in drawn.items():
        check_noise(points, clean, snr, 1)
    n = n_sym(36, 2004)
    wide = {"fs": M * 20e6, **psdu_2000}
    clean_4x = data_points(render(**wide), n, M)
    for snr in SNRS:
        x = render(snr=snr, snr_mode="fs", seed=3, **wide)
        check_noise(data_points(x, n, M), clean_4x, snr, M)


def check_channels():
    f, db = spectrum(channels, FS, n=2048)
    level = [
        10 * np.log10(np.mean(10 ** (db[np.abs(f - c) < 8] / 10)))
        for c in (-15, 15)
    ]
    check(
        f"the second channel is {level[0] - level[1]:.1f} dB down",
        abs(level[0] - level[1] - 20) < 0.5,
    )
    # The same 78 kHz bins at each rate. 320 MHz has the most room, so it is
    # the reference. At 80 MHz the first channel's skirt wraps to +39 MHz.
    near_39 = {}
    for fs, n in ((80e6, 1024), (FS, 2048), (320e6, 4096)):
        x = channels if fs == FS else two_channels(fs)
        f, db = spectrum(x, fs, n)
        band = db[np.abs(f - 39) < 0.5]
        check(f"fs {fs / 1e6:g} MHz has bins near +39 MHz", len(band) > 5)
        near_39[fs] = np.median(band)
    check(
        f"near +39 MHz, the figure's {near_39[FS]:.1f} dB matches 320 MHz",
        abs(near_39[FS] - near_39[320e6]) < 1,
    )
    check(
        f"and the wrapped 80 MHz scene, at {near_39[80e6]:.1f} dB, doesn't",
        near_39[80e6] - near_39[320e6] > 10,
    )


SAYS = {  # words only that refusal's message has
    "not one of the eight rates": "data rate is one of",
    "a rate given twice": "not both",
    "half of a rate": "give both, or neither",
    "wlan away from 20 MHz": "a bandwidth other than 20 MHz",
    "fs is not a multiple of the bandwidth": "integer multiple of bandwidth",
    "a window longer than a symbol": "window is 0 to 80 times",
    "mac=data with no header": "needs a mac_header",
    "a scrambler state over 7 bits": "7-bit initial state",
    "an SNR per symbol": "snr_mode ebno and esno are refused",
    "data that does not fill its last frame": "no --fill is declared",
}


def check_refused():
    check("every row is refused", reasons.keys() == SAYS.keys())
    for what, words in SAYS.items():
        check(f"refused for its own reason: {what}", words in reasons[what])


def check_fill():
    # 150 octets at 100 a frame: the second frame is half data, half fill
    x = render(
        wlan=36,
        data=octets(150),
        data_len=800,
        fill=np.zeros(8, np.uint8),
        scrambler_init=93,
    )
    half = len(x) // 2
    first = with_crc(bytes(range(100)))
    second = with_crc(bytes(range(100, 150)) + bytes(50))
    check(
        "fill pads the last frame, and only the last",
        is_ppdu(x[:half], first, 93) and is_ppdu(x[half:], second, 93),
    )


def check_short_frame():
    t = data_us(54, 100)
    check(
        f"100 octets at 54 Mb/s: {PREAMBLE_US:g} us, then {t:g} us of Data",
        t == 16.0,
    )


def rate_points(mbps):
    """A 1004-octet PSDU's points: enough to use all 64 of 64-QAM's."""
    x = render(wlan=mbps, data=octets(1000), data_len=8000)
    return data_points(x, n_sym(mbps, 1004))


# ---- figures -------------------------------------------------------------

INK, MUTED, GRID = "#191919", "#666666", "#e7e7e7"
BLUE, ORANGE, AQUA = "#257de0", "#f47230", "#00b894"


def axes(plt, title, xlabel, ylabel, **kw):
    """A figure with the page's plain style."""
    fig, ax = plt.subplots(**{"figsize": (8.6, 3.8), **kw})
    for a in np.atleast_1d(ax):
        a.grid(color=GRID, lw=1)
        a.set_axisbelow(True)
        for side in ("top", "right"):
            a.spines[side].set_visible(False)
        for side in ("left", "bottom"):
            a.spines[side].set_color("#c2c2c2")
        a.tick_params(colors=MUTED)
        a.set_xlabel(xlabel, color=MUTED)
        a.set_ylabel(ylabel, color=MUTED)
    fig.suptitle(title, color=INK, x=0.01, ha="left", fontsize=12)
    return fig, ax


def save(plt, fig, name):
    fig.tight_layout()
    fig.savefig(name, dpi=120, bbox_inches="tight", pad_inches=0.15)
    plt.close(fig)


def plot_frame(plt):
    frame = frames[36]
    us = np.arange(len(frame)) / 20
    fig, ax = axes(
        plt, "One 36 Mb/s PPDU, field by field", "Time (µs)", "Magnitude"
    )
    ax.plot(us, np.abs(frame), color=BLUE, lw=1.2)
    top = 1.18 * np.abs(frame).max()
    for a, b, name in (
        (0, 8, "L-STF"),
        (8, 16, "L-LTF"),
        (16, 20, "SIGNAL"),
        (20, len(frame) / 20, "Data"),
    ):
        ax.axvline(a, color="#c2c2c2", lw=1)
        ax.text((a + b) / 2, top, name, ha="center", va="top", color=INK)
    ax.set_xlim(0, len(frame) / 20)
    ax.set_ylim(0, 1.05 * top)
    save(plt, fig, "wlan_presets_frame.png")


def plot_constellations(plt):
    fig, ax = axes(
        plt,
        "The rate picks the constellation (code rate changes no points)",
        "In-phase (I)",
        "Quadrature (Q)",
        ncols=4,
        figsize=(11, 3.4),
        sharex=True,
        sharey=True,
    )
    for a, mbps, name in zip(
        ax,
        (6, 12, 24, 54),
        (
            "BPSK: 6 and 9",
            "QPSK: 12 and 18",
            "16-QAM: 24 and 36",
            "64-QAM: 48 and 54",
        ),
    ):
        p = rate_points(mbps)
        a.scatter(p.real, p.imag, s=22, color=BLUE, lw=0)
        a.set_title(name + " Mb/s", color=INK, fontsize=10)
        a.set_aspect("equal")
        a.set_xlim(-1.3, 1.3)
        a.set_ylim(-1.3, 1.3)
    for a in ax[1:]:
        a.set_ylabel("")
    save(plt, fig, "wlan_presets_constellations.png")


def plot_airtime(plt):
    fig, ax = axes(
        plt,
        "Airtime of a 1000-octet PSDU at 20 MHz",
        "Airtime (µs)",
        "Preset (Mb/s)",
    )
    y = np.arange(len(RATES))
    data = [airtime[r] - PREAMBLE_US for r in RATES]
    ax.barh(
        y,
        [PREAMBLE_US] * len(y),
        height=0.5,
        color=ORANGE,
        edgecolor="white",
        lw=1.5,
        label="Preamble and SIGNAL: always 20 µs",
    )
    ax.barh(
        y,
        data,
        left=PREAMBLE_US,
        height=0.5,
        color=BLUE,
        edgecolor="white",
        lw=1.5,
        label="Data",
    )
    for i, r in enumerate(RATES):
        ax.text(
            airtime[r] + 12, i, f"{airtime[r]:.0f}", va="center", color=INK
        )
    ax.set_yticks(y, [str(r) for r in RATES])
    ax.invert_yaxis()
    ax.set_xlim(0, 1500)
    ax.grid(axis="y", visible=False)
    ax.legend(frameon=False, loc="lower right", labelcolor=MUTED)
    save(plt, fig, "wlan_presets_airtime.png")


def plot_payload(plt):
    fig, ax = axes(
        plt,
        "Airtime grows in steps: one 4 µs symbol at a time",
        "PSDU length (octets)",
        "Airtime (µs)",
    )
    size = np.arange(1, 301)
    for mbps, color in ((6, BLUE), (24, ORANGE), (54, AQUA)):
        t = [PREAMBLE_US + data_us(mbps, int(n)) for n in size]
        ax.step(size, t, where="post", color=color, lw=2, label=f"{mbps} Mb/s")
        ax.text(304, t[-1], f"{mbps} Mb/s", va="center", color=INK)
    ax.set_xlim(0, 335)
    ax.set_ylim(0, None)
    ax.legend(frameon=False, loc="upper left", labelcolor=MUTED)
    save(plt, fig, "wlan_presets_payload.png")


def plot_mac(plt):
    fig, ax = axes(
        plt,
        "What --mac puts in the PSDU (96-octet payload)",
        "Octets",
        "",
        figsize=(8.6, 2.8),
    )
    rows = mac_parts()
    left = np.zeros(len(rows))
    for k, (name, color) in enumerate(
        (("MAC header", ORANGE), ("Your payload", BLUE), ("FCS", AQUA))
    ):
        width = [parts[k] for parts in rows.values()]
        ax.barh(
            range(len(rows)),
            width,
            left=left,
            height=0.5,
            color=color,
            edgecolor="white",
            lw=1.5,
            label=name,
        )
        left += width
    for i, total in enumerate(left):
        ax.text(total + 1.5, i, f"{total:.0f}", va="center", color=INK)
    ax.set_yticks(range(len(rows)), rows)
    ax.invert_yaxis()
    ax.set_xlim(0, 160)
    ax.grid(axis="y", visible=False)
    ax.legend(frameon=False, loc="center right", labelcolor=MUTED)
    save(plt, fig, "wlan_presets_mac.png")


def plot_scrambler(plt):
    fig, ax = axes(
        plt,
        "Same all-zero payload: the scrambler state moves the peak",
        "scrambler_init",
        "Peak over mean power (dB)",
    )
    ax.scatter(list(peaks), list(peaks.values()), s=24, color=BLUE, lw=0)
    for at, dy in (
        (min(peaks, key=peaks.get), -0.25),
        (max(peaks, key=peaks.get), 0.2),
    ):
        ax.text(
            at,
            peaks[at] + dy,
            f"state {at}: {peaks[at]:.1f} dB",
            ha="right" if at > 100 else "center",
            va="center",
            color=INK,
        )
    ax.set_xlim(0, 130)
    ax.set_ylim(min(peaks.values()) - 0.6, max(peaks.values()) + 0.6)
    save(plt, fig, "wlan_presets_scrambler.png")


def plot_window(plt, curves, lengths, errors):
    fig, ax = axes(
        plt,
        "A longer window lowers the skirts. Past the guard interval, it "
        "changes a symbol's last 64 M samples",
        "",
        "",
        ncols=2,
        figsize=(11, 4),
    )
    for (label, (_, f, db)), color, style in zip(
        curves.items(), (ORANGE, BLUE, AQUA), ("--", "-", "-.")
    ):
        ax[0].plot(f, db, color=color, ls=style, lw=1.8, label=label)
    ax[0].set_xlabel("Frequency (MHz)", color=MUTED)
    ax[0].set_ylabel("Density (dB relative to peak)", color=MUTED)
    ax[0].set_ylim(-110, 22)
    ax[0].set_xlim(-40, 40)
    ax[0].legend(
        frameon=False,
        labelcolor=MUTED,
        loc="upper center",
        ncols=3,
        fontsize=8.5,
        columnspacing=1.2,
    )
    ax[1].plot(lengths, errors, color=BLUE, lw=2, marker="o", ms=6)
    ax[1].axvline(16, color="#c2c2c2", lw=1)
    ax[1].text(15.5, max(errors), "guard interval", ha="right", color=MUTED)
    ax[1].set_xlabel("Window (M samples)", color=MUTED)
    ax[1].set_ylabel("Change to the symbol body (% rms)", color=MUTED)
    save(plt, fig, "wlan_presets_window.png")


def plot_fs(plt):
    fig, ax = axes(
        plt,
        "A higher fs samples the same waveform more finely",
        "Time (µs)",
        "In-phase (I)",
    )
    a, b = 420, 452  # 1.6 us inside the first Data symbol
    t = np.arange(len(fine)) / 160
    ax.plot(
        t[8 * a : 8 * b],
        fine.real[8 * a : 8 * b],
        color=BLUE,
        lw=2,
        label="fs 160 MHz (M = 8)",
    )
    ax.scatter(
        np.arange(a, b) / 20,
        coarse.real[a:b],
        s=44,
        color=ORANGE,
        edgecolor="white",
        lw=1.2,
        zorder=3,
        label="fs 20 MHz (M = 1)",
    )
    ax.legend(frameon=False, labelcolor=MUTED, loc="upper right", ncols=2)
    low, high = ax.get_ylim()
    ax.set_ylim(low, high + 0.25 * (high - low))
    save(plt, fig, "wlan_presets_fs.png")


def plot_bandwidth(plt):
    fig, ax = axes(
        plt,
        "Half the bandwidth: half the width, half the rate, twice the time",
        "Frequency (MHz)",
        "Density (dB relative to peak)",
    )
    for (bandwidth, x), color, rate, style in zip(
        narrow.items(), (BLUE, ORANGE, AQUA), (36, 18, 9), ("-", "--", "-.")
    ):
        # a coarse enough resolution not to show single subcarriers
        f, db = spectrum(x, 40e6, n=256)
        ms = len(x) / 40e3
        ax.plot(
            f,
            db,
            color=color,
            ls=style,
            lw=1.8,
            label=f"{bandwidth / 1e6:g} MHz: {rate} Mb/s, {ms:.2f} ms",
        )
    ax.set_xlim(-20, 20)
    ax.set_ylim(-80, 18)
    ax.legend(frameon=False, labelcolor=MUTED, loc="upper center", ncols=3)
    save(plt, fig, "wlan_presets_bandwidth.png")


def plot_gap(plt):
    fig, ax = axes(
        plt,
        "Three PPDUs with gap=600 and snr=15: the noise fills the gaps",
        "Time (µs)",
        "Magnitude",
    )
    ax.plot(np.arange(len(burst)) / 20, np.abs(burst), color=BLUE, lw=0.9)
    ax.set_xlim(0, len(burst) / 20)
    ax.set_ylim(0, None)
    save(plt, fig, "wlan_presets_gap.png")


def plot_snr(plt, drawn):
    fig, ax = axes(
        plt,
        "SNR moves the points off their places (36 Mb/s, 16-QAM)",
        "In-phase (I)",
        "Quadrature (Q)",
        ncols=3,
        figsize=(10, 3.9),
        sharex=True,
        sharey=True,
    )
    for a, (snr, p) in zip(ax, drawn.items()):
        a.scatter(p.real, p.imag, s=4, color=BLUE, lw=0, alpha=0.5)
        a.set_title(f"snr = {snr:g} dB", color=INK, fontsize=10)
        a.set_aspect("equal")
        a.set_xlim(-1.8, 1.8)
        a.set_ylim(-1.8, 1.8)
    for a in ax[1:]:
        a.set_ylabel("")
    save(plt, fig, "wlan_presets_snr.png")


def plot_channels(plt):
    fig, ax = axes(
        plt,
        "Two 54 Mb/s channels in one scene, the second 20 dB lower",
        "Frequency (MHz)",
        "Density (dB relative to peak)",
    )
    f, db = spectrum(channels, FS, n=2048)
    ax.plot(f, db, color=BLUE, lw=1.8)
    ax.text(-15, 4, "freq −15 MHz, level 0 dB", ha="center", color=INK)
    ax.text(6, -14, "freq +15 MHz, level −20 dB", ha="left", color=INK)
    ax.set_xlim(-80, 80)
    ax.set_ylim(-110, 12)
    save(plt, fig, "wlan_presets_channels.png")


def main():
    check_rate()
    check_mac()
    check_scrambler()
    lengths, errors = window_error()
    curves = window_curves()
    check_window(curves, lengths, errors)
    check_fs()
    check_bandwidth()
    check_gap()
    clean, drawn = clouds()
    check_snr(clean, drawn)
    check_channels()
    check_refused()
    check_fill()
    check_short_frame()

    from doppler.examples._extra import require

    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    plot_frame(plt)
    plot_constellations(plt)
    plot_airtime(plt)
    plot_payload(plt)
    plot_mac(plt)
    plot_scrambler(plt)
    plot_window(plt, curves, lengths, errors)
    plot_fs(plt)
    plot_bandwidth(plt)
    plot_gap(plt)
    plot_snr(plt, drawn)
    plot_channels(plt)


if __name__ == "__main__":
    main()

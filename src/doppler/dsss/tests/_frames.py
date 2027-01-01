"""415.1-B-1 frames sent, and what a receiver or a pool reads of them.

One scene for the tests and for both validation reports: `sent()` is a
continuous DSSS signal of frames whose data is known bit for bit, at the
receiver's own rate. `Got` keeps what was read, over any cut of the input.
`face()` is what both reports hold the receiver and the pool to.
"""

from __future__ import annotations

import functools
from typing import TYPE_CHECKING, NamedTuple

import numpy as np

from doppler.ccsds import ccsds415_chip_rate, ccsds415_cn0, ccsds415_point
from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    Ccsds415Pool,
    Ccsds415Receiver,
)
from doppler.resample import RateConverter
from doppler.telemetry import Telemetry
from doppler.wfm import Ccsds415Frame, Composer, Gold, Segment, Synth

if TYPE_CHECKING:
    from numpy.typing import NDArray

FC = 2.2e9
POINT = ccsds415_point(FC)
OCTETS, FRAMES = 40, 9
#: Es/N0 where none of the few thousand bits is wrong, dB.
ESN0_DB = 13.0
SYMBOL = POINT.sample_rate / POINT.symbol_rate
CODE = np.asarray(Gold().generate(1023), np.uint8)
FRAME = Ccsds415Frame(OCTETS, scid=77)


class Sent(NamedTuple):
    """The samples, each frame's data bits, and its marker's first sample."""

    x: NDArray[np.complex64]
    data: NDArray[np.uint8]
    at: NDArray[np.float64]


@functools.lru_cache(maxsize=1)
def sent() -> Sent:
    """`FRAMES` frames one behind the other, in noise."""
    data = np.random.default_rng(4214).integers(
        0, 2, (FRAMES, 8 * OCTETS), dtype=np.uint8
    )
    fs = 2.0 * POINT.chip_rate
    signal = Synth(
        type="dsss",
        fs=fs,
        sps=2,
        snr=100.0,  # no noise of its own
        symbol_rate=POINT.symbol_rate,
        data_code=CODE,
        frame=FRAME,
        data=data.ravel(),
    )
    noise = Synth(
        type="noise",
        fs=fs,
        level=10 * np.log10(fs / POINT.symbol_rate) - ESN0_DB,
    )
    x = Composer(Segment.sum(signal, noise, fs=fs)).compose()
    to_rx = RateConverter(POINT.sample_rate / fs)
    y = np.concatenate(
        [
            to_rx.execute(x[i : i + 65536]).copy()
            for i in range(0, x.size, 65536)
        ]
    )
    marker = FRAME.field_off(FRAME.field_index("start"))
    first = np.arange(FRAMES) * FRAME.nbits + marker
    return Sent(y, data, first * SYMBOL)


class Got:
    """The frames a receiver, or one receiver of a pool, has given."""

    def __init__(self) -> None:
        self.at: list[int] = []
        self.data: list[NDArray[np.uint8]] = []
        self.scid: list[int] = []

    def take(self, rx, *receiver: int) -> None:
        """Add the last call's rows, their data and one header field."""
        for i, f in enumerate(rx.frames(*receiver)):
            self.at.append(int(f["at"]))
            self.data.append(rx.frame_data(*receiver, i).copy())
            bits = rx.frame_bits(*receiver, i)
            self.scid.append(FRAME.read_field(bits, "scid"))

    def as_sent(self) -> bool:
        """Whether these are the frames sent from the first one read on, but
        for the last, whose end is still inside the receiver: none twice, none
        missing, each with its data and header, its marker within a symbol of
        where it was sent."""
        s = sent()
        n = len(self.at)
        first = FRAMES - 1 - n
        return (
            0 <= first <= 3
            and np.array_equal(self.data, s.data[first:-1])
            and self.scid == [77] * n
            and bool((abs(self.at - s.at[first:-1]) < SYMBOL).all())
        )


def _read(new, x, save_at: int = -1):
    """What `new()` reads of `x`. At sample `save_at` its state goes on in
    another one, which has to be a boundary of the calls."""
    rx, got = new(), Got()
    pool = hasattr(rx, "n_receivers")
    for i in range(0, x.size, 65536):
        if i == save_at:
            blob = rx.get_state()
            rx = new()
            rx.set_state(blob)
        (rx.push if pool else rx.steps)(x[i : i + 65536])
        got.take(rx, *([0] if pool else []))
    return rx, got


def cn0_now() -> tuple[float, float, float]:
    """`cn0_dbhz_now` over `sent()`, a code period a call.

    Its value before the receiver tracks, its largest difference from the
    `cn0` probe while it does, and its mean less the signal's C/N0, in dB.
    """
    rx, tlm = Ccsds415Receiver(CODE, carrier_freq_hz=FC), Telemetry(1 << 17)
    rx.set_telemetry(tlm, "rx")
    before, apart, read = 0.0, 0.0, []
    n = int(np.ceil(1023 * POINT.sample_rate / POINT.chip_rate))
    x = sent().x
    for i in range(0, x.size, n):
        rx.steps(x[i : i + n])
        probe = tlm.read_dict()["rx.cn0"]
        now = rx.cn0_dbhz_now
        if not rx.tracking:
            before = max(before, abs(now))
        elif probe.size:
            apart = max(apart, abs(now - float(probe[-1])))
            read.append(now)
    cn0 = ESN0_DB + 10 * np.log10(POINT.symbol_rate)
    return before, apart, float(np.mean(read) - cn0) if read else np.inf


def _refused(call, *args, **kw) -> bool:
    try:
        call(*args, **kw)
    except ValueError:
        return True
    return False


#: What the reports say of each class, by the key `face()` gives it.
CLAIMS = {
    "reads": "`{0}` gives each whole 415.1-B-1 frame after it locks once, "
    "with its last symbol: its data and header as sent, `at` within a symbol "
    "of its marker, for a signal upright and half a turn round",
    "counts": "`{0}`'s fer() has its bad frames as errors, of good and bad "
    "together; with a 415 frame it allows the marker one wrong bit",
    "resumes": "`{0}` restored in the middle of a frame gives that frame and "
    "those after it; a state is refused by one built with no frame",
    "ends": "`{0}`.end() gives out the last whole frame of a recording that "
    "stops with it, once however often it is called, and leaves one that was "
    "cut short in no count: fer() has 0 errors in the frames that ended",
    "none": "`{0}` with frame=None gives no frames, and refuses max_errors, "
    "target_errors and conf",
    "left_out": "`{0}` built from a code and a frame is the 415 link: the "
    "chip rate of 2.2 GHz, 11 MSa/s, 3,000 symbols a second, sized at 4 dB "
    "of Es/N0; at 2,000 symbols a second its C/N0 is 4 dB of Es/N0 there",
    "hold": "`{0}`'s fade_hold_s can be set while it runs, is carried by its "
    "state, and refuses a value that never lets go while reacquire is on",
}


def face(pool: bool) -> dict[str, bool]:
    """Each of `CLAIMS` driven through the binding, on the receiver or on
    receiver 0 of a pool of one."""
    full = AsyncDsssPool if pool else AsyncDsssReceiver
    view = Ccsds415Pool if pool else Ccsds415Receiver
    one = {"n_receivers": 1} if pool else {}
    who = [0] if pool else []

    def new():
        return view(CODE, carrier_freq_hz=FC, **one)

    out: dict[str, bool] = {}
    x = sent().x
    rx, up = _read(new, x)
    _, turned = _read(new, -x)
    out["reads"] = up.as_sent() and turned.as_sent()
    # The verdict can fail: one bit of one frame's data changed.
    up.data[0][0] ^= 1
    out["reads"] &= not up.as_sent()
    good = rx.good_frames(0) if pool else rx.good_frames
    bad = rx.bad_frames(0) if pool else rx.bad_frames
    r = rx.fer(*who)
    out["counts"] = (
        good == len(up.at)
        and (r.errors, r.symbols) == (bad, good + bad)
        and rx.max_errors == 1
    )
    _, split = _read(new, x, x.size // 2 // 65536 * 65536)
    out["ends"] = True
    for cut_short in (False, True):
        # The recording stops with the last frame, or in its data.
        stop = int(sent().at[-1] + 200 * SYMBOL) if cut_short else x.size
        ended, got = _read(new, x[:stop])
        n = len(got.at)
        ended.end()
        ended.end()  # first, so that the rows below are the last call's
        out["ends"] &= ended.frames(*who).size == 0
        good = ended.good_frames(0) if pool else ended.good_frames
        bad = ended.bad_frames(0) if pool else ended.bad_frames
        out["ends"] &= n >= 1 and (good, bad) == (n + (not cut_short), 0)
        out["ends"] &= ended.fer(*who).errors == 0
    bare = full(CODE, frame=None, **one)
    out["resumes"] = split.as_sent() and _refused(
        bare.set_state, rx.get_state()
    )
    (bare.push if pool else bare.steps)(x[:65536])
    out["none"] = bare.frames(*who).size == 0 and all(
        _refused(full, CODE, frame=None, **one, **kw)
        for kw in ({"max_errors": 1}, {"target_errors": 9}, {"conf": 0.9})
    )
    link = full(CODE, frame=Ccsds415Frame(), **one)
    slow = full(CODE, frame=Ccsds415Frame(), symbol_rate=2000.0, **one)
    out["left_out"] = (
        link.chip_rate,
        link.sample_rate,
        link.symbol_rate,
        link.cn0_dbhz,
        slow.cn0_dbhz,
    ) == (
        ccsds415_chip_rate(2.2e9),
        11e6,
        3000.0,
        ccsds415_cn0(4.0),
        ccsds415_cn0(4.0, 2000.0),
    )
    link.fade_hold_s = 0.7
    slow = full(CODE, frame=Ccsds415Frame(), **one)
    slow.set_state(link.get_state())
    out["hold"] = slow.fade_hold_s == 0.7 and all(
        _refused(setattr, slow, "fade_hold_s", v) for v in (-1.0, np.nan, 0.0)
    )
    return out

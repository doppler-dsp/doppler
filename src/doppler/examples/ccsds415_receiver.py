"""ccsds415_receiver.py -- the async DSSS receiver at the CCSDS 415.1-B-1
point, built in one line.

:class:`~doppler.dsss.Ccsds415Receiver` and
:class:`~doppler.dsss.Ccsds415Pool` are the receiver and the pool with the
numbers of that forward link. Only the code (the mission's) and the carrier
are given, and :func:`~doppler.ccsds.ccsds415_point` reads the rest out.

What the run shows:

- **Both read frames.** The receiver and the pool are given the same few
  frames, and each hands back the data in them.
- **The carrier sets the chip rate.** 2.2 GHz is 3.21 Mcps, 2.8 GHz 4.09.
- **The view IS the full class.** At both ends of the band its state is byte
  for byte that of :class:`~doppler.dsss.AsyncDsssReceiver`, or of
  :class:`~doppler.dsss.AsyncDsssPool`, with the point's numbers spelled out.
- **A code that is not 1,023 chips is refused,** with a message saying so.
"""

from __future__ import annotations

import numpy as np

from doppler.ccsds import ccsds415_point
from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    Ccsds415Pool,
    Ccsds415Receiver,
)
from doppler.wfm import Ccsds415Frame, Gold, Synth

# --8<-- [start:views]
#: The mission's code: here the CCSDS Gold code, 1,023 chips.
CODE = Gold().generate(ccsds415_point().code_len)
#: Four frames' data, two octets each.
DATA = np.random.default_rng().integers(0, 2, 4 * 16, np.uint8)
#: The band's two ends, Hz.
BAND = (ccsds415_point().carrier_lo_hz, ccsds415_point().carrier_hi_hz)

for fc in BAND:
    point = ccsds415_point(fc)
    fs = 2 * point.chip_rate
    sent = Synth(
        type="dsss",
        fs=fs,
        sps=2,
        symbol_rate=point.symbol_rate,
        data_code=CODE,
        frame=Ccsds415Frame(2),
        data=DATA,
    ).steps(int(0.9 * fs))
    rx = Ccsds415Receiver(CODE, carrier_freq_hz=fc, sample_rate=fs)
    pool = Ccsds415Pool(CODE, carrier_freq_hz=fc, sample_rate=fs)
    rx.steps(sent)
    pool.push(sent)
    print(
        f"{fc / 1e9:.1f} GHz: {point.chip_rate / 1e6:.4f} Mcps, "
        f"{rx.good_frames} frames from the receiver, "
        f"{pool.good_frames(0)} from the pool"
    )
    # The first frame passes while the receiver finds the signal.
    for i, data in enumerate(DATA.reshape(4, -1)[1:]):
        assert np.array_equal(rx.frame_data(i), data)
        assert np.array_equal(pool.frame_data(0, i), data)
# --8<-- [end:views]

# --8<-- [start:validate]
# The view is the full receiver with the point's numbers, byte for byte.
# A state holds what the numbers build. The Doppler rate goes into sizes that
# round, so a rate a little off builds the same receiver and is not seen here.
POINT = [
    "chip_rate",
    "symbol_rate",
    "sample_rate",
    "cn0_dbhz",
    "doppler_uncertainty",
    "carrier_freq_hz",
    "doppler_rate",
]
for fc in BAND:
    p = ccsds415_point(fc)
    # 415.1-B-1 table 4-1, typed out here as a check on the library.
    assert abs(p.chip_rate - fc * 31 / 21216) < 1e-3
    point = {name: getattr(p, name) for name in POINT}
    point["frame"] = Ccsds415Frame()
    for view, full in (
        (Ccsds415Receiver, AsyncDsssReceiver),
        (Ccsds415Pool, AsyncDsssPool),
    ):
        short = view(CODE, carrier_freq_hz=fc)
        assert short.get_state() == full(CODE, **point).get_state(), fc

# The point's code is 1,023 chips; any other length is refused.
try:
    Ccsds415Receiver(CODE[:511])
except ValueError as e:
    assert "1,023 chips" in str(e)
else:
    raise AssertionError("a 511-chip code was accepted")
print("OK")
# --8<-- [end:validate]

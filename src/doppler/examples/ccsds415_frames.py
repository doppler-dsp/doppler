"""ccsds415_frames.py -- CCSDS 415.1-B-1 frames sent and read back with one
object.

:class:`~doppler.wfm.Ccsds415Frame` describes one period of the forward
link: the code-only gap, the acquisition and start sequences, and a transfer
frame with its header and error control field. A continuous DSSS source takes
it as ``frame=`` and sends period after period, each over the next octets of
its data. The receive side finds a period and reads it through the same
object, so the two ends cannot disagree about where a field is.

What the run shows:

- **Every frame carries its own data.** Each data field read back is the
  chunk the source sent in that frame.
- **The frame check needs no truth.** ``crc_ok()`` judges each frame from the
  received bits alone.
"""

from __future__ import annotations

import numpy as np

from doppler.ccsds import ccsds415_point
from doppler.detection import SyncFinder
from doppler.dsss import Ccsds415Receiver
from doppler.resample import RateConverter
from doppler.wfm import Ccsds415Frame, Composer, Gold, Segment, Synth

# --8<-- [start:send]
FC = 2.2e9  # the carrier, Hz
OCTETS = 100  # data octets in each frame
FRAMES = 6
ESN0_DB = 12.0  # these frames carry no error-correcting code

code = Gold().generate(1023)
frame = Ccsds415Frame(OCTETS, scid=42)
data = np.random.default_rng(1).integers(
    0, 2, FRAMES * 8 * OCTETS, dtype=np.uint8
)

# Two samples a chip; the converter below takes that to the receiver's rate.
point = ccsds415_point(FC)
fs = 2.0 * point.chip_rate
signal = Synth(
    type="dsss",
    fs=fs,
    sps=2,
    snr=100.0,  # no noise of its own
    symbol_rate=point.symbol_rate,
    data_code=code,
    frame=frame,
    data=data,
)
# The noise is a source of its own, listed last, at a level over the signal's.
noise = Synth(
    type="noise",
    fs=fs,
    level=10 * np.log10(fs / point.symbol_rate) - ESN0_DB,
)
sent = Composer(Segment.sum(signal, noise, fs=fs)).compose()
# --8<-- [end:send]

# --8<-- [start:receive]
rx = Ccsds415Receiver(code, carrier_freq_hz=FC, frame=Ccsds415Frame())
to_rx = RateConverter(point.sample_rate / fs)
# In blocks, as a live capture arrives. `execute` sizes its output for at
# most 65,536 samples in, so a longer block would lose its end.
soft = np.concatenate(
    [
        rx.steps(to_rx.execute(sent[i : i + 65536]))
        for i in range(0, sent.size, 65536)
    ]
)
bits = (soft.real < 0).astype(np.uint8)  # bit b is sent as 1 - 2b
assert rx.polarity_known

# A period starts a gap ahead of its acquisition and start sequences.
ahead = frame.field_off(frame.field_index("acq"))
until = frame.field_off(frame.field_index("version"))
marker = frame.bits(data[: 8 * OCTETS])[ahead:until]
finder = SyncFinder(marker)

passed, at = [], 0
while (hit := finder.find(bits[at:], max_errors=20, span=128)).found:
    start = at + hit.offset - ahead
    period = bits[max(start, 0) :][: frame.nbits]
    at += hit.offset + marker.size
    # crc_ok() is -1, not 1, for a period the capture cuts short.
    if start >= 0 and frame.crc_ok(period) == 1:
        passed.append(frame.read_field_bits(period, "data"))
print(f"{len(passed)} of {FRAMES} frames passed their check")
# --8<-- [end:receive]

# --8<-- [start:validate]
# The first frame passes while the receiver finds the signal, and the last
# one's final symbols are still inside it when the capture ends. Every frame
# between passes, holding the chunk it was sent with.
chunks = data.reshape(FRAMES, -1)
assert np.array_equal(passed, chunks[1:-1])
print("OK")
# --8<-- [end:validate]

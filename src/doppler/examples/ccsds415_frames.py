"""ccsds415_frames.py -- CCSDS 415.1-B-1 frames sent, and read back by the
receiver itself.

:class:`~doppler.wfm.Ccsds415Frame` describes one period of the forward
link: the code-only gap, the acquisition and start sequences, and a transfer
frame with its header and error control field. A continuous DSSS source takes
it as ``frame=`` and sends period after period, each over the next octets of
its data. :class:`~doppler.dsss.Ccsds415Receiver` knows what such a period
looks like, and gives the frames it reads next to the symbols.

What the run shows:

- **Every frame carries its own data.** Each data field read back is the
  chunk the source sent in that frame.
- **Nothing is said about the frames.** The receiver takes their length from
  each header, and their check judges them from the received bits alone.
"""

from __future__ import annotations

import numpy as np

from doppler.ccsds import ccsds415_point
from doppler.dsss import Ccsds415Receiver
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

point = ccsds415_point(FC)
fs = 2 * point.chip_rate
signal = Synth(
    type="dsss",
    fs=fs,
    sps=2,  # samples a chip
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
rx = Ccsds415Receiver(code, carrier_freq_hz=FC, sample_rate=fs)
rx.steps(sent)
read = [rx.frame_data(i) for i in range(len(rx.frames()))]
print(f"{rx.good_frames} of {FRAMES} frames passed their check")
# --8<-- [end:receive]

# --8<-- [start:validate]
# The first frame passes while the receiver finds the signal, and the last
# one's final symbols are still inside it when the capture ends. Every frame
# between passes, holding the chunk it was sent with.
chunks = data.reshape(FRAMES, -1)
assert np.array_equal(read, chunks[1:-1])
print("OK")
# --8<-- [end:validate]

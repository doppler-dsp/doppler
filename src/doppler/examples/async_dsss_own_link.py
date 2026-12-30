"""async_dsss_own_link.py -- the general receiver on a link of your own.

:class:`~doppler.dsss.Ccsds415Receiver` is set up for one link, CCSDS
415.1-B-1. :class:`~doppler.dsss.AsyncDsssReceiver` is the same receiver with
every setting open. This is what another link has to say: its code, its rates,
how weak and how far off the carrier the signal may be, and what a frame looks
like. Everything else is left alone.

The link is made up: a small satellite's S-band downlink, BPSK, with data that
is not lined up with the spreading code.

Run:  python -m doppler.examples.async_dsss_own_link
"""

from __future__ import annotations

# --8<-- [start:link]
import numpy as np

from doppler.dsss import AsyncDsssReceiver
from doppler.wfm import (
    PN,
    STAGE_CRC16,
    Composer,
    FrameDesc,
    Segment,
    field_bits,
)

# The link's own numbers.
CARRIER_HZ = 2.25e9
CODE = PN(length=11).generate(2047)  # one 0 or 1 a chip
CHIP_RATE = 5e6  # chips a second
SYMBOL_RATE = 2000.0  # at most one symbol a code period
SAMPLE_RATE = 10e6  # what your radio gives, at least one sample a chip

# The weakest signal to lock to. Lower finds weaker signals, and takes longer.
WEAKEST_ESN0_DB = 8.0
CN0_DBHZ = WEAKEST_ESN0_DB + 10 * np.log10(SYMBOL_RATE)

# How far the Doppler may be off, either way, and how fast it moves. Wider
# costs time in the search. A satellite pass needs tens of kilohertz, unless
# its orbit is known and taken out first, as here.
DOPPLER_HZ = 5000.0
DOPPLER_RATE_HZ_S = 50.0

# How long a dropout may last before the receiver lets go and searches again.
# Longer rides out more; shorter finds the next signal sooner. The example
# async_dsss_receiver_lifecycle shows it let go and search again.
FADE_HOLD_S = 1.0

# What a frame looks like. The receiver finds the marker, checks the CRC and
# gives out the data. `frame=None` gives symbols alone.
DATA_OCTETS = 64
FRAME = FrameDesc()
FRAME.add_field("gap", np.zeros(200, np.uint8))  # code alone: helps the search
FRAME.add_field("marker", field_bits("0x1ACFFC1D"))
FRAME.add_data("data", 8 * DATA_OCTETS)
FRAME.add_derived("crc", 16)
FRAME.add_stage_over(STAGE_CRC16, "data", "crc")
FRAME.build()
# --8<-- [end:link]

# --8<-- [start:receiver]
rx = AsyncDsssReceiver(
    CODE,
    chip_rate=CHIP_RATE,
    symbol_rate=SYMBOL_RATE,
    sample_rate=SAMPLE_RATE,
    carrier_freq_hz=CARRIER_HZ,  # its Doppler moves the chip rate too
    cn0_dbhz=CN0_DBHZ,
    doppler_uncertainty=DOPPLER_HZ,
    doppler_rate=DOPPLER_RATE_HZ_S,
    fade_hold_s=FADE_HOLD_S,
    frame=FRAME,
)
# --8<-- [end:receiver]

# --8<-- [start:run]
# A signal to try it on, 3 kHz off and moving.
FRAMES = 12
ESN0_DB = 10.0
OFFSET_HZ = 3000.0
CHUNK = 65_536  # samples

data = PN(length=9).generate(FRAMES * 8 * DATA_OCTETS)
scene = Segment(
    "dsss",
    fs=SAMPLE_RATE,
    sps=int(SAMPLE_RATE / CHIP_RATE),
    symbol_rate=SYMBOL_RATE,
    data_code=CODE,
    frame=FRAME,
    data=data,
    snr=ESN0_DB,
    snr_mode="esno",
    carrier_hz=CARRIER_HZ,
    doppler=OFFSET_HZ / CARRIER_HZ * 1e6,  # parts per million
    doppler_rate=DOPPLER_RATE_HZ_S / CARRIER_HZ * 1e6,
)

taken = 0
locked_s = None
received = []
with Composer(scene) as signal:
    for x in signal.stream(CHUNK):
        rx.steps(x)
        taken += len(x)
        if locked_s is None and rx.locked:
            locked_s = taken / SAMPLE_RATE
        received += [rx.frame_data(i) for i in range(len(rx.frames()))]
doppler_hz = rx.status().doppler_hz  # now, at the end of the signal
rx.end()  # nothing more comes: bring out the last frame
received += [rx.frame_data(i) for i in range(len(rx.frames()))]
# --8<-- [end:run]

print("An async DSSS link of your own\n")
print(f"  Carrier        {CARRIER_HZ / 1e9:.2f} GHz")
print(f"  Code           {len(CODE):,} chips at {CHIP_RATE / 1e6:g} Mcps")
print(f"  Symbols        {SYMBOL_RATE:,.0f} a second")
print(f"  Samples        {SAMPLE_RATE / 1e6:g} MS/s")
print(f"  Weakest Es/N0  {WEAKEST_ESN0_DB:g} dB, sent at {ESN0_DB:g} dB")
print(
    f"  Doppler        up to {DOPPLER_HZ:,.0f} Hz, {DOPPLER_RATE_HZ_S:g} Hz/s"
)
print(f"  Frame          {DATA_OCTETS} octets of data, CRC-16\n")
assert locked_s is not None, "the receiver never locked"
print(f"  Locked after   {locked_s:.2f} s")
print(
    f"  Doppler        {doppler_hz:,.0f} Hz at the end, "
    f"{OFFSET_HZ:,.0f} Hz at the start"
)
print(
    f"  Good frames    {rx.good_frames} of {FRAMES} sent, bad {rx.bad_frames}"
)

# --8<-- [start:validate]
# Every frame that passed its check holds the data that was sent in it.
sent = [f.tobytes() for f in data.reshape(-1, 8 * DATA_OCTETS)]
assert received
assert all(f.tobytes() in sent for f in received)
# --8<-- [end:validate]

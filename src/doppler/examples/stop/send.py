import numpy as np

from doppler.stream import CF32, Publisher
from doppler.wfm import SampleClock

block = np.zeros(4096, np.complex64)
clock = SampleClock(1e6)
with Publisher("nats://127.0.0.1:4222/samples", CF32) as out:
    try:
        while True:
            out.send(block, sample_rate=1e6)
            clock.pace(len(block))
    finally:
        out.send_eos()  # tells the receivers that this was all

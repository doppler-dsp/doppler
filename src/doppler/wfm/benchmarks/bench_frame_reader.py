"""Benchmark for FrameReader: a stream of 415 frames, pushed and read.

Run: pytest src/doppler/wfm/benchmarks/bench_frame_reader.py --benchmark-only

One hundred frames of 64 octets with their runs, 96,000 bits in all:

- ``push[1024]``  -- in calls of 1,024 bits, the frames counted.
- ``push[all]``   -- in one call. The gap is the cost of the calls.
- ``read``        -- in one call, and every frame's data taken out.

Every row asserts that all the frames came out, so a reader that stopped
finding them cannot read as a faster one.
"""

import numpy as np
import pytest

from doppler.wfm import Ccsds415Frame, FrameReader

OCTETS, FRAMES = 64, 100


@pytest.fixture(scope="module")
def stream():
    rng = np.random.default_rng(64)
    sent = Ccsds415Frame(OCTETS)
    data = rng.integers(0, 2, (FRAMES, 8 * OCTETS), np.uint8)
    return np.concatenate([sent.bits(d) for d in data])


@pytest.mark.parametrize("call", [1024, None], ids=["1024", "all"])
def test_push(benchmark, stream, call):
    reader = FrameReader(Ccsds415Frame(OCTETS))
    step = call or stream.size

    def run():
        return sum(
            reader.push(stream[i : i + step])
            for i in range(0, stream.size, step)
        )

    assert benchmark(run) == FRAMES


def test_read(benchmark, stream):
    reader = FrameReader(Ccsds415Frame(OCTETS))

    def run():
        n = reader.push(stream)
        return sum(reader.frame_data(i).size for i in range(n))

    assert benchmark(run) == FRAMES * 8 * OCTETS

"""Benchmark for Synth.

Run: pytest src/doppler/wfm/benchmarks/bench_synth.py --benchmark-only
"""

import pytest

from doppler.wfm import Synth

BLOCK_64K = 65_536


@pytest.fixture
def obj():
    return Synth(type="tone", fs=1000000.0, freq=0.0, snr=100.0, seed=1)


def test_bench_step(benchmark, obj):
    benchmark(obj.step)


def test_bench_steps_64k(benchmark, obj):
    benchmark(obj.steps, BLOCK_64K)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )


#: lte and nr ofdm sources at 20 MHz (30.72 MHz, 307,200-sample frames).
CELLULAR = pytest.mark.parametrize("standard", ["lte", "nr"])


@CELLULAR
def test_bench_cellular_frame(benchmark, standard):
    """One radio frame of an lte or nr Synth, from Python.

    A zero-config source sends one radio frame of PN15 data, and the
    harness chooses how many rounds to run, so each round takes a fresh
    Synth (built in the untimed setup) and times exactly that frame: a
    reused one would run dry and time silence.
    """
    n = Synth(type="ofdm", standard=standard, snr=100.0).fs // 100

    def fresh():
        return (Synth(type="ofdm", standard=standard, snr=100.0),), {}

    x = benchmark.pedantic(
        lambda s: s.steps(int(n)), setup=fresh, rounds=20, iterations=1
    )
    assert len(x) == n == 307_200

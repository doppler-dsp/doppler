"""Benchmark for Resampler.

Run: pytest src/doppler/resample/benchmarks/bench_Resampler.py --benchmark-only
"""

import numpy as np
import pytest

from doppler.resample import Resampler

BLOCK_64K = 65_536


@pytest.fixture
def decim():
    return Resampler(0.5)


def test_bench_execute_decim_64k(benchmark, decim):
    x = np.ones(BLOCK_64K, dtype=np.complex64)
    benchmark(decim.execute, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )


def test_bench_execute_ctrl_64k(benchmark):
    x = np.ones(BLOCK_64K, dtype=np.complex64)
    benchmark(Resampler(0.9).execute_ctrl, x, np.zeros(BLOCK_64K))
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )


def test_bench_execute_ctrl_moving_64k(benchmark):
    x = np.ones(BLOCK_64K, dtype=np.complex64)
    ctrl = 1e-4 * np.sin(np.arange(BLOCK_64K) / 500)
    benchmark(Resampler(0.9).execute_ctrl, x, ctrl)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )

"""Benchmark for LO.

Run: pytest src/doppler/source/benchmarks/bench_lo.py --benchmark-only
"""

import numpy as np
import pytest

from doppler.source import LO

BLOCK_64K = 65_536


@pytest.fixture
def obj():
    return LO(0.1)


def test_bench_steps_64k(benchmark, obj):
    benchmark(obj.steps, BLOCK_64K)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )


def test_bench_steps_ctrl_64k(benchmark, obj):
    ctrl = np.zeros(BLOCK_64K, dtype=np.float64)
    benchmark(obj.steps_ctrl, ctrl)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )


def test_bench_mix_down_64k(benchmark, obj):
    x = np.ones(BLOCK_64K, dtype=np.complex64)
    benchmark(obj.mix_down, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            BLOCK_64K / benchmark.stats["mean"] / 1e6
        )

"""Benchmark for LockCombine.

Run, from the project root:  pytest --benchmark-only FILE, where FILE is

    src/doppler/detection/benchmarks/bench_lock_combine.py
"""

import pytest

from doppler.detection import LockCombine, LockDet


@pytest.fixture
def obj():
    flags = [LockDet(1.0, 1.0) for _ in range(5)]
    for i, flag in enumerate(flags):
        flag.set_rates(4000.0 * (i + 1), 0.01, 1e-3)
        flag.step(2.0)
    lock = LockCombine()
    lock.watch(*flags)
    return lock


def test_bench_locked(benchmark, obj):
    assert benchmark(lambda: obj.locked)


def test_bench_size(benchmark, obj):
    benchmark(obj.size, [1e6])

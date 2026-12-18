# jm:generated bench_nms.py
# jm regenerates this file on apply while the line above is here.
# To make it yours, delete that line: jm then never writes it again.
"""Benchmark for NMS.

Run: pytest src/doppler/detection/benchmarks/bench_nms.py --benchmark-only
"""

import pytest

from doppler.detection import NMS

BLOCK_64K = 65_536


@pytest.fixture
def obj():
    return NMS()


def test_bench_create(benchmark):
    benchmark(lambda: NMS())

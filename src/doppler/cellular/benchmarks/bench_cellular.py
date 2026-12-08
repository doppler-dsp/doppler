"""Benchmarks for doppler.cellular: a Downlink radio frame from Python.

The C rows (native/benchmarks/cellular/bench_cellular_core.c) time the
core; these time the binding's path, including its output allocation.

Run: make bench
"""

import numpy as np
import pytest

from doppler.cellular import Downlink, Gold3gpp

CARRIERS = pytest.mark.parametrize(
    ("standard", "n_rb"), [("lte", 100), ("nr", 106)], ids=["lte100", "nr106"]
)


def _carrier(standard, n_rb):
    d = Downlink(standard=standard, n_rb=n_rb)
    bits = np.random.default_rng(0).integers(0, 2, d.data_bits, np.uint8)
    return d, bits


@CARRIERS
def test_bench_frame(benchmark, standard, n_rb):
    d, bits = _carrier(standard, n_rb)
    x = benchmark(d.frame, bits)
    assert len(x) == d.frame_len


@CARRIERS
def test_bench_points(benchmark, standard, n_rb):
    d, bits = _carrier(standard, n_rb)
    p = benchmark(d.points, bits)
    assert len(p) == d.n_points


def test_bench_create(benchmark):
    benchmark(lambda: Downlink(standard="nr"))


def test_bench_gold3gpp_generate(benchmark):
    g = Gold3gpp(c_init=0x1234567)
    benchmark(g.generate, 65_536)

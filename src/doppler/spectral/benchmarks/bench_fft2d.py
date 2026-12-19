"""Benchmark for FFT2D.

Run: pytest src/doppler/spectral/benchmarks/bench_fft2d.py --benchmark-only
"""

import numpy as np
import pytest

from doppler.spectral import FFT2D

NY, NX = 64, 64


@pytest.fixture
def fft2d():
    return FFT2D(NY, NX, -1, 1)


def test_bench_execute_cf64(benchmark, fft2d):
    x = np.ones(NY * NX, dtype=np.complex128)
    benchmark(fft2d.execute_cf64, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = NY * NX / benchmark.stats["mean"] / 1e6


def test_bench_execute_cf32(benchmark, fft2d):
    x = np.ones(NY * NX, dtype=np.complex64)
    benchmark(fft2d.execute_cf32, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = NY * NX / benchmark.stats["mean"] / 1e6


def test_bench_execute_cf32_64x128(benchmark):
    """One grid the size of bench_fft.py's sliding window (#3787)."""
    rng = np.random.default_rng(3787)
    z = rng.standard_normal((64, 128)) + 1j * rng.standard_normal((64, 128))
    x = z.astype(np.complex64)
    out = np.empty_like(x)
    benchmark(FFT2D(64, 128).execute_cf32, x, out=out)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = x.size / benchmark.stats["mean"] / 1e6

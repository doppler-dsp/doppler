"""Benchmark for FFT.

Run: pytest src/doppler/spectral/benchmarks/bench_fft.py --benchmark-only
"""

import numpy as np
import pytest

from doppler.spectral import FFT

N_8K = 8_192


@pytest.fixture
def fft_8k():
    return FFT(N_8K, -1, 1)


def test_bench_execute_cf64_8k(benchmark, fft_8k):
    x = np.ones(N_8K, dtype=np.complex128)
    benchmark(fft_8k.execute_cf64, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = N_8K / benchmark.stats["mean"] / 1e6


def test_bench_execute_cf32_8k(benchmark, fft_8k):
    x = np.ones(N_8K, dtype=np.complex64)
    benchmark(fft_8k.execute_cf32, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = N_8K / benchmark.stats["mean"] / 1e6


# execute_many on #3746's refinement shape: 64 chirps of 800 samples,
# fast time padded to 1024, then a 17-column band down slow time (128).
NS, NF, PF, PS, BAND = 64, 800, 1024, 128, 17


@pytest.fixture
def capture():
    rng = np.random.default_rng(3746)
    z = rng.standard_normal((NS, NF)) + 1j * rng.standard_normal((NS, NF))
    return z.astype(np.complex64)


def test_bench_execute_many_rows_cf32(benchmark, capture):
    fast = FFT(PF)
    benchmark(fast.execute_many_cf32, capture, axis=-1)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = NS * PF / benchmark.stats["mean"] / 1e6


def test_bench_execute_many_band_cf32(benchmark, capture):
    spec = FFT(PF).execute_many_cf32(capture, axis=-1)
    band = spec[:, 400 : 400 + BAND]
    w = np.exp(-1j * np.pi * 0.002 * np.arange(NS) ** 2).astype(np.complex64)
    out = np.empty((PS, BAND), dtype=np.complex64)
    slow = FFT(PS)
    benchmark(slow.execute_many_cf32, band, axis=0, weights=w, out=out)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            PS * BAND / benchmark.stats["mean"] / 1e6
        )

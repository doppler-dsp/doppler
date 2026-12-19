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


# A 64 x 128 window that slides a row at a time (#3787): rows transformed
# once on arrival, the columns redone at each step, so each pass is a row
# here, beside FFT2D's of the same shape (bench_fft2d.py).
WIN = (64, 128)


@pytest.mark.parametrize("axis", [1, 0], ids=["rows", "cols"])
def test_bench_execute_many_window(benchmark, axis):
    rng = np.random.default_rng(3787)
    z = rng.standard_normal(WIN) + 1j * rng.standard_normal(WIN)
    x = z.astype(np.complex64)
    fft = FFT(WIN[axis])
    out = np.empty(WIN, dtype=np.complex64)
    benchmark(fft.execute_many_cf32, x, axis=axis, out=out)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = x.size / benchmark.stats["mean"] / 1e6


# What a Python caller gets from an instance's workers (FFT(n, sign,
# nthreads)): execute_many at one worker and at every usable processor
# ("all", nthreads=0), on a 256 x 4096 grid's rows and columns, and the
# refinement's 17-column band at "all", beside its one-worker row above.
# The scaling at 2 and 4 is the C rows' alone (bench_fft_core.c,
# bench_threads).
THREADS = {"1": 1, "all": 0}
IDS = [f"threads={t}" for t in THREADS]
R, W = 256, 4096


@pytest.fixture
def grid():
    rng = np.random.default_rng(256)
    z = rng.standard_normal((R, W)) + 1j * rng.standard_normal((R, W))
    return z.astype(np.complex64)


@pytest.mark.parametrize("threads", list(THREADS), ids=IDS)
def test_bench_execute_many_rows_threads(benchmark, grid, threads):
    fft = FFT(W, -1, THREADS[threads])
    out = np.empty((R, W), dtype=np.complex64)
    benchmark(fft.execute_many_cf32, grid, axis=-1, out=out)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = R * W / benchmark.stats["mean"] / 1e6


@pytest.mark.parametrize("threads", list(THREADS), ids=IDS)
def test_bench_execute_many_cols_threads(benchmark, grid, threads):
    fft = FFT(R, -1, THREADS[threads])
    out = np.empty((R, W), dtype=np.complex64)
    benchmark(fft.execute_many_cf32, grid, axis=0, out=out)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = R * W / benchmark.stats["mean"] / 1e6


@pytest.mark.parametrize("threads", ["all"], ids=["threads=all"])
def test_bench_execute_many_band_threads(benchmark, capture, threads):
    spec = FFT(PF).execute_many_cf32(capture, axis=-1)
    band = spec[:, 400 : 400 + BAND]
    w = np.exp(-1j * np.pi * 0.002 * np.arange(NS) ** 2).astype(np.complex64)
    out = np.empty((PS, BAND), dtype=np.complex64)
    slow = FFT(PS, -1, THREADS[threads])
    benchmark(slow.execute_many_cf32, band, axis=0, weights=w, out=out)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = (
            PS * BAND / benchmark.stats["mean"] / 1e6
        )

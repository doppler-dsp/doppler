"""Benchmark for Bch.

One 231.0-B-4 codeword a call. `native/benchmarks/bch_codec/` has the same
rows in C; the difference is what the call from Python costs.
"""

import numpy as np
import pytest

from doppler.coding import Bch


@pytest.fixture
def code():
    return Bch()


@pytest.fixture
def word(code):
    return code.encode(np.ones(code.k, np.uint8))


def test_bench_encode(benchmark, code):
    benchmark(code.encode, np.ones(code.k, np.uint8))


def test_bench_decode_clean(benchmark, code, word):
    assert benchmark(code.decode, word) == 0


def test_bench_decode_one_error(benchmark, code, word):
    """The first bit, which is the last position the decoder looks at."""

    def damaged_decode():
        word[0] ^= 1
        return code.decode(word)

    assert benchmark(damaged_decode) == 1

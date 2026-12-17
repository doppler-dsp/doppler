"""cmul_cf32 / cmul_cf64: an elementwise product with position-free bits.

The C test (``native/tests/arith/test_arith_core.c``) pins in-place against
out-of-place and the short-operand rule; this file holds the binding: the
result is numpy's ``a * b`` to rounding, and the same data split at any
points gives the same bytes. The binding always returns a new array, so a
caller cannot hand it an overlapping output.
"""

from __future__ import annotations

import numpy as np
import pytest

from doppler.arith import cmul_cf32, cmul_cf64

N = 1000
CASES = [
    pytest.param(cmul_cf32, np.complex64, 2e-6, id="cf32"),
    pytest.param(cmul_cf64, np.complex128, 1e-14, id="cf64"),
]


def _pair(dtype: type) -> tuple[np.ndarray, np.ndarray]:
    rng = np.random.default_rng(2805)
    z = rng.standard_normal((2, N)) + 1j * rng.standard_normal((2, N))
    return z[0].astype(dtype), z[1].astype(dtype)


@pytest.mark.parametrize(("fn", "dtype", "rtol"), CASES)
def test_it_is_the_elementwise_product(
    fn: object, dtype: type, rtol: float
) -> None:
    a, b = _pair(dtype)
    got = fn(a, b)  # type: ignore[operator]
    assert got.dtype == dtype
    assert got is not a and got is not b
    np.testing.assert_allclose(got, a * b, rtol=rtol, atol=rtol)


@pytest.mark.parametrize(("fn", "dtype", "rtol"), CASES)
@pytest.mark.parametrize(
    "cuts", [(1,), (31, 32, 33), (7, 500, 999), tuple(range(13, N, 97))]
)
def test_a_split_gives_the_whole_arrays_bytes(
    fn: object, dtype: type, rtol: float, cuts: tuple[int, ...]
) -> None:
    a, b = _pair(dtype)
    whole = fn(a, b)  # type: ignore[operator]
    edges = (0, *cuts, N)
    parts = [
        fn(a[lo:hi], b[lo:hi])  # type: ignore[operator]
        for lo, hi in zip(edges, edges[1:])
    ]
    assert np.concatenate(parts).tobytes() == whole.tobytes()


def test_the_shorter_operand_sets_the_length() -> None:
    a, b = _pair(np.complex64)
    assert cmul_cf32(a[:5], b[:3]).shape == (3,)

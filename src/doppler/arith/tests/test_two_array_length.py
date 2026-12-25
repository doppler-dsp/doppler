"""The two-array Q15/Q8 functions return the shorter input's length.

``add``, ``sub`` and ``mul``, each at Q15 and Q8, compute one element per
pair. With unequal lengths the pairs run out at the shorter array, so that is
how many elements come back, whichever argument it is. Sizing the result from
the first array returned elements nobody had computed (doppler#3749).
"""

from __future__ import annotations

from typing import TYPE_CHECKING

import numpy as np
import pytest

from doppler.arith import add_q8, add_q15, mul_q8, mul_q15, sub_q8, sub_q15

if TYPE_CHECKING:
    from collections.abc import Callable

SHORT = 3
LONG = 8

CASES = [
    pytest.param(add_q15, np.int16, id="add_q15"),
    pytest.param(sub_q15, np.int16, id="sub_q15"),
    pytest.param(mul_q15, np.int16, id="mul_q15"),
    pytest.param(add_q8, np.int8, id="add_q8"),
    pytest.param(sub_q8, np.int8, id="sub_q8"),
    pytest.param(mul_q8, np.int8, id="mul_q8"),
]


@pytest.mark.parametrize(("fn", "dtype"), CASES)
@pytest.mark.parametrize(
    ("a_len", "b_len"),
    [
        pytest.param(LONG, SHORT, id="long-first"),
        pytest.param(SHORT, LONG, id="short-first"),
        pytest.param(LONG, 0, id="empty-second"),
        pytest.param(0, LONG, id="empty-first"),
    ],
)
def test_the_shorter_input_sets_the_length(
    fn: Callable[..., np.ndarray], dtype: type, a_len: int, b_len: int
) -> None:
    """Unequal inputs give what the equal-length heads of both give."""
    a = np.arange(40, 40 + LONG, dtype=dtype)
    b = np.arange(90, 90 + LONG, dtype=dtype)
    n = min(a_len, b_len)
    got = fn(a[:a_len], b[:b_len])
    assert got.dtype == dtype
    assert got.shape == (n,)
    np.testing.assert_array_equal(got, fn(a, b)[:n])

"""FFT.execute_many_cf32 / execute_many_cf64: many sequences in one call.

The C kernel's bit-exactness against the per-sequence execute is pinned in
``native/tests/fft/test_fft_core.c``; this file holds the binding: that the
result is numpy's ``fft(x, n=, axis=)``, that a strided view is read as it
lies, and that ``out=`` and the refusals behave as the docstring says.
"""

from __future__ import annotations

import numpy as np
import pytest
from numpy.lib.stride_tricks import as_strided

from doppler.spectral import FFT

N = 48
ROWS, COLS = 40, 33

CASES = [
    pytest.param("execute_many_cf32", np.complex64, 2e-6, id="cf32"),
    pytest.param("execute_many_cf64", np.complex128, 1e-12, id="cf64"),
]


def _grid(dtype: type, rows: int = ROWS, cols: int = COLS) -> np.ndarray:
    rng = np.random.default_rng(3746)
    z = rng.standard_normal((rows, cols)) + 1j * rng.standard_normal(
        (rows, cols)
    )
    return z.astype(dtype)


def _close(got: np.ndarray, want: np.ndarray, rtol: float) -> None:
    scale = np.abs(want).max()
    assert np.abs(got - want).max() <= rtol * scale * 10


@pytest.mark.parametrize(("method", "dtype", "rtol"), CASES)
@pytest.mark.parametrize("axis", [-1, 1, 0, -2])
def test_rows_and_columns_match_numpy(
    method: str, dtype: type, rtol: float, axis: int
) -> None:
    x = _grid(dtype)
    got = getattr(FFT(N, -1, 1), method)(x, axis=axis)
    want = np.fft.fft(x, n=N, axis=axis)
    assert got.dtype == dtype
    assert got.shape == want.shape
    _close(got, want, rtol)


@pytest.mark.parametrize(("method", "dtype", "rtol"), CASES)
def test_a_full_length_axis_is_unpadded(
    method: str, dtype: type, rtol: float
) -> None:
    x = _grid(dtype, cols=N)
    _close(getattr(FFT(N, -1, 1), method)(x), np.fft.fft(x, axis=-1), rtol)


@pytest.mark.parametrize(("method", "dtype", "rtol"), CASES)
@pytest.mark.parametrize(
    "view",
    [
        pytest.param(lambda x: x[::-1], id="reversed-rows"),
        pytest.param(lambda x: x[:, ::-1], id="reversed-samples"),
        pytest.param(lambda x: x[:, ::2], id="every-other-sample"),
        pytest.param(lambda x: x[:, 10:15], id="column-slice"),
        pytest.param(np.asfortranarray, id="fortran-order"),
    ],
)
@pytest.mark.parametrize("axis", [-1, 0])
def test_a_view_is_read_where_it_lies(
    method: str, dtype: type, rtol: float, view: object, axis: int
) -> None:
    v = view(_grid(dtype))  # type: ignore[operator]
    got = getattr(FFT(N, -1, 1), method)(v, axis=axis)
    _close(got, np.fft.fft(v, n=N, axis=axis), rtol)


def test_a_stride_of_part_of_an_element_is_copied_first() -> None:
    # complex64 at a 12-byte stride: aligned (4 B), but not a whole number
    # of 8-byte elements, which the element-strided kernel cannot address.
    # 4 rows of 3 elements, rows 36 B apart: the last element ends at byte
    # 3 * 36 + 2 * 12 + 8 = 140, inside the 64-element buffer.
    buf = np.arange(64, dtype=np.complex64)
    v = as_strided(buf, shape=(4, 3), strides=(36, 12))
    assert v.strides[1] % v.itemsize
    got = FFT(8, -1, 1).execute_many_cf32(v)
    _close(got, np.fft.fft(np.array(v), n=8, axis=-1), 2e-6)


@pytest.mark.parametrize(("method", "dtype", "rtol"), CASES)
def test_weights_multiply_each_sequence_first(
    method: str, dtype: type, rtol: float
) -> None:
    x = _grid(dtype)
    j = np.arange(ROWS)
    w = np.exp(-1j * np.pi * 1e-3 * j * j).astype(dtype)
    got = getattr(FFT(N, -1, 1), method)(x, axis=0, weights=w)
    _close(got, np.fft.fft(x * w[:, None], n=N, axis=0), rtol)


@pytest.mark.parametrize(("method", "dtype", "rtol"), CASES)
def test_out_is_written_in_place_and_returned(
    method: str, dtype: type, rtol: float
) -> None:
    x = _grid(dtype)
    out = np.zeros((N, COLS), dtype)
    got = getattr(FFT(N, -1, 1), method)(x, axis=0, out=out)
    assert got is out
    _close(out, np.fft.fft(x, n=N, axis=0), rtol)


def test_a_strided_out_is_written_where_it_lies() -> None:
    x = _grid(np.complex64)
    big = np.zeros((N, 2 * COLS), np.complex64)
    out = big[:, ::2]
    FFT(N, -1, 1).execute_many_cf32(x, axis=0, out=out)
    _close(out, np.fft.fft(x, n=N, axis=0), 2e-6)
    assert not big[:, 1::2].any(), "a column between the outputs was written"


def test_no_rows_is_an_empty_result() -> None:
    got = FFT(N, -1, 1).execute_many_cf32(np.zeros((0, 5), np.complex64))
    assert got.shape == (0, N)


@pytest.mark.parametrize(
    ("kwargs", "match"),
    [
        pytest.param(
            {"x": np.zeros(8, np.complex64)}, "2-D", id="one-dimensional"
        ),
        pytest.param(
            {"x": np.zeros((2, 3), np.complex64), "axis": 2},
            "axis",
            id="axis-out-of-range",
        ),
        pytest.param(
            {"x": np.zeros((2, N + 1), np.complex64)},
            "1 to",
            id="longer-than-n",
        ),
        pytest.param(
            {"x": np.zeros((2, 0), np.complex64)}, "1 to", id="empty-axis"
        ),
        pytest.param(
            {
                "x": np.zeros((2, 3), np.complex64),
                "weights": np.ones(4, np.complex64),
            },
            "weights",
            id="weights-wrong-length",
        ),
        pytest.param(
            {
                "x": np.zeros((2, 3), np.complex64),
                "out": np.zeros((2, N), np.complex128),
            },
            "out must be",
            id="out-wrong-dtype",
        ),
        pytest.param(
            {
                "x": np.zeros((2, 3), np.complex64),
                "out": np.zeros((3, N), np.complex64),
            },
            "out must be",
            id="out-wrong-shape",
        ),
    ],
)
def test_a_bad_call_is_refused(kwargs: dict[str, object], match: str) -> None:
    with pytest.raises(ValueError, match=match):
        FFT(N, -1, 1).execute_many_cf32(**kwargs)  # type: ignore[arg-type]


def test_an_out_overlapping_the_input_is_refused() -> None:
    x = _grid(np.complex64, cols=N)
    before = x.copy()
    with pytest.raises(ValueError, match="overlap"):
        FFT(N, -1, 1).execute_many_cf32(x, out=x)
    assert np.array_equal(x, before), "a refused call wrote into out"


def test_an_out_overlapping_the_weights_is_refused() -> None:
    buf = np.zeros((2, N), np.complex64)
    with pytest.raises(ValueError, match="overlap"):
        FFT(N, -1, 1).execute_many_cf32(
            np.zeros((2, N), np.complex64), weights=buf[0], out=buf
        )


def test_a_read_only_out_is_refused() -> None:
    out = np.zeros((2, N), np.complex64)
    out.setflags(write=False)
    with pytest.raises(ValueError):
        FFT(N, -1, 1).execute_many_cf32(
            np.zeros((2, 3), np.complex64), out=out
        )


def test_an_out_with_a_zero_stride_is_refused() -> None:
    cell = np.zeros(N, np.complex64)
    out = as_strided(cell, shape=(2, N), strides=(0, cell.strides[0]))
    assert out.flags.writeable
    with pytest.raises(ValueError, match="strides"):
        FFT(N, -1, 1).execute_many_cf32(
            np.zeros((2, 3), np.complex64), out=out
        )


@pytest.mark.parametrize(("method", "dtype", "rtol"), CASES)
@pytest.mark.parametrize("axis", [-1, 0])
@pytest.mark.parametrize("nthreads", [2, 3, 0])
def test_every_thread_count_gives_one_workers_bytes(
    method: str, dtype: type, rtol: float, axis: int, nthreads: int
) -> None:
    """The binding passes nthreads through and reports what it got.

    A batch this size stays on the caller by default (the split's
    threshold), so the C test forces the split; here the call is large
    enough to split at 3 workers, and the bytes must still be one worker's.
    """
    del rtol
    x = _grid(dtype, rows=512, cols=512)
    many = FFT(1024, -1, nthreads)
    assert many.threads == nthreads if nthreads else many.threads >= 1
    want = getattr(FFT(1024), method)(x, axis=axis)
    got = getattr(many, method)(x, axis=axis)
    assert got.tobytes() == want.tobytes()

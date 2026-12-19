"""Pins for ``doppler.dft.MatrixDFT``, checked against a numpy direct sum.

The oracle is ``Y = E_y X E_x^T`` written out with numpy, not an FFT, so the
test measures the contract in ``docs/design/matrix-dft.md`` and not a second
implementation of the same transform. Every claim here has a case it rejects,
and the refusal test is the one that goes red when the error sentinel is
removed from the binding (see the commit's sabotage record).
"""

from __future__ import annotations

import numpy as np
import pytest

from doppler.dft import MatrixDFT

LY, LX = 4, 8
FC_R, DF_R, R = 0.1, 0.0625, 3
FC_C, DF_C, C = 0.2, 0.125, 5


def _input(n: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    return (rng.uniform(-1, 1, n) + 1j * rng.uniform(-1, 1, n)).astype(
        np.complex64
    )


def _oracle(
    x: np.ndarray,
    ly: int,
    lx: int,
    fc_r: float,
    df_r: float,
    nr: int,
    fc_c: float,
    df_c: float,
    nc: int,
    sign: int,
) -> np.ndarray:
    """Direct sum Y = E_y X E_x^T, in double, with centred bin offsets.

    Bin ``m`` of an ``nr``-bin axis sits at ``fc + (m - (nr - 1) / 2) df``,
    and the phasor is ``exp(j sign 2 pi f n)``, as in the design page.
    """
    xm = np.asarray(x, dtype=np.complex128).reshape(ly, lx)
    fy = fc_r + (np.arange(nr) - (nr - 1) / 2) * df_r
    fx = fc_c + (np.arange(nc) - (nc - 1) / 2) * df_c
    ey = np.exp(1j * sign * 2 * np.pi * np.outer(fy, np.arange(ly)))
    ex = np.exp(1j * sign * 2 * np.pi * np.outer(fx, np.arange(lx)))
    return ey @ xm @ ex.T


def _make(sign: int = -1, nr: int = R, nc: int = C, ly=LY, lx=LX) -> MatrixDFT:
    return MatrixDFT(
        ly=ly,
        lx=lx,
        fc_rows=FC_R,
        df_rows=DF_R,
        count_rows=nr,
        fc_cols=FC_C,
        df_cols=DF_C,
        count_cols=nc,
        sign=sign,
    )


@pytest.mark.parametrize("sign", [-1, 1])
@pytest.mark.parametrize(("nr", "nc"), [(1, 1), (2, 3), (3, 5), (4, 9)])
def test_matches_direct_sum(sign: int, nr: int, nc: int) -> None:
    """Every bin agrees with the double-precision sum, odd and even counts."""
    x = _input(LY * LX, seed=nr * 10 + nc)
    got = _make(sign, nr, nc).execute(x, in_row_stride=LX)
    want = _oracle(x, LY, LX, FC_R, DF_R, nr, FC_C, DF_C, nc, sign)
    # A few float roundings per term, times the magnitude of the section.
    tol = 2e-5 * float(np.abs(x).sum())
    assert np.max(np.abs(got.reshape(nr, nc) - want)) <= tol


def test_output_is_flat_row_major() -> None:
    """The output is R * C samples, row-major with rows = the y bins.

    jm gives a flat array, so the caller reshapes it. Writing the result as
    ``out.reshape(R, C)`` gives the bins in the order the design page states.

    >>> import numpy as np
    >>> from doppler.dft import MatrixDFT
    >>> m = MatrixDFT(
    ...     ly=4,
    ...     lx=8,
    ...     fc_rows=0.1,
    ...     df_rows=0.0625,
    ...     count_rows=3,
    ...     fc_cols=0.2,
    ...     df_cols=0.125,
    ...     count_cols=5,
    ... )
    >>> out = m.execute(np.ones(32, dtype=np.complex64), in_row_stride=8)
    >>> out.shape
    (15,)
    >>> out.reshape(3, 5).shape
    (3, 5)
    """
    x = _input(LY * LX, seed=5)
    got = _make().execute(x, in_row_stride=LX)
    assert got.shape == (R * C,)
    want = _oracle(x, LY, LX, FC_R, DF_R, R, FC_C, DF_C, C, -1)
    tol = 2e-5 * float(np.abs(x).sum())
    assert np.max(np.abs(got.reshape(R, C) - want)) <= tol


def test_stride_zero_is_the_contiguous_block() -> None:
    """Stride 0 and stride Lx name the same block, bit for bit."""
    x = _input(LY * LX, seed=6)
    m = _make()
    assert np.array_equal(
        m.execute(x, in_row_stride=0), m.execute(x, in_row_stride=LX)
    )
    assert np.array_equal(m.execute(x), m.execute(x, in_row_stride=0))


def test_window_of_a_wider_array() -> None:
    """A stride reads a Lx-wide window inside a wider array, unchanged."""
    stride = 11
    wide = _input(LY * stride, seed=7)
    packed = np.ascontiguousarray(wide.reshape(LY, stride)[:, :LX]).reshape(-1)
    m = _make()
    assert np.array_equal(
        m.execute(wide, in_row_stride=stride),
        m.execute(packed, in_row_stride=LX),
    )


def test_retune_equals_a_fresh_create() -> None:
    """After a retune the output is that of an object built at the centres."""
    x = _input(LY * LX, seed=8)
    m = MatrixDFT(
        ly=LY,
        lx=LX,
        fc_rows=0.4,
        df_rows=DF_R,
        count_rows=R,
        fc_cols=0.5,
        df_cols=DF_C,
        count_cols=C,
    )
    m.retune(FC_R, FC_C)
    fresh = _make()
    assert np.array_equal(
        m.execute(x, in_row_stride=LX), fresh.execute(x, in_row_stride=LX)
    )


def test_state_round_trip_carries_the_centres() -> None:
    """A blob taken after a retune restores the retuned centres."""
    x = _input(LY * LX, seed=9)
    src = MatrixDFT(
        ly=LY,
        lx=LX,
        fc_rows=0.4,
        df_rows=DF_R,
        count_rows=R,
        fc_cols=0.5,
        df_cols=DF_C,
        count_cols=C,
    )
    src.retune(FC_R, FC_C)
    dst = _make()
    dst.set_state(src.get_state())
    assert np.array_equal(
        dst.execute(x, in_row_stride=LX), src.execute(x, in_row_stride=LX)
    )


def test_state_rejects_another_geometry() -> None:
    """A blob for another Ly is refused, and the object is unchanged."""
    x = _input(LY * LX, seed=10)
    m = _make()
    before = m.execute(x, in_row_stride=LX)
    other = _make(ly=LY + 1)
    with pytest.raises(ValueError):
        m.set_state(other.get_state())
    assert np.array_equal(m.execute(x, in_row_stride=LX), before)


def test_properties_report_the_geometry() -> None:
    m = _make()
    assert (m.ly, m.lx, m.count_rows, m.count_cols) == (LY, LX, R, C)


@pytest.mark.parametrize(
    "kwargs",
    [
        {"ly": 0},
        {"lx": 0},
        {"count_rows": 0},
        {"count_cols": 0},
        {"fc_rows": float("nan")},
        {"df_cols": float("inf")},
        {"sign": 0},
        {"fc_cols": 1e308},
        {"df_cols": 1e308},
    ],
    ids=[
        "ly",
        "lx",
        "rows",
        "cols",
        "nan-centre",
        "inf-spacing",
        "sign",
        "huge-centre",
        "huge-spacing",
    ],
)
def test_create_refuses_a_bad_argument(kwargs: dict) -> None:
    base = {
        "ly": LY,
        "lx": LX,
        "fc_rows": FC_R,
        "df_rows": DF_R,
        "count_rows": R,
        "fc_cols": FC_C,
        "df_cols": DF_C,
        "count_cols": C,
        "sign": -1,
    }
    base.update(kwargs)
    with pytest.raises(ValueError):
        MatrixDFT(**base)


def test_execute_refuses_each_cause_with_value_error() -> None:
    """Each refusal raises ValueError, and the object still works after it.

    The output-too-short cause of the C contract is not reachable here: the
    binding sizes the output itself. So three causes are tested from Python,
    and the fourth is pinned in C (``test_dft_matrix_core.c``).
    """
    m = _make()
    x = _input(LY * LX, seed=11)
    # Input shorter than (Ly - 1) * stride + Lx.
    with pytest.raises(ValueError, match="refused"):
        m.execute(x[:-1], in_row_stride=LX)
    # A stride between 1 and Lx - 1 would overlap rows.
    with pytest.raises(ValueError, match="refused"):
        m.execute(x, in_row_stride=LX - 1)
    # A stride so large that the row extent overflows size_t.
    with pytest.raises(ValueError, match="refused"):
        m.execute(x, in_row_stride=2**63)
    # The object is intact after the refusals.
    assert m.execute(x, in_row_stride=LX).shape == (R * C,)


def test_retune_refuses_a_non_finite_centre_and_keeps_the_old_one() -> None:
    """The failing case for retune: NaN or infinity raises ValueError, and
    the object still gives the output it gave before the refusal."""
    x = _input(LY * LX, seed=12)
    m = _make()
    before = m.execute(x, in_row_stride=LX)
    # 1e308 is finite, but 1e308 times (L - 1) overflows in the phasor.
    for bad in (float("nan"), float("inf"), 1e308):
        with pytest.raises(ValueError, match="must be finite"):
            m.retune(bad, FC_C)
        with pytest.raises(ValueError, match="must be finite"):
            m.retune(FC_R, bad)
    assert np.array_equal(m.execute(x, in_row_stride=LX), before)


def test_nthreads_does_not_change_the_result() -> None:
    """nthreads is accepted and ignored until the threads step lands, so 1,
    4 and 0 give the same bits. 0 is the case most likely to be refused, and
    it must not be."""
    x = _input(LY * LX, seed=13)
    outs = []
    for nt in (1, 4, 0):
        m = MatrixDFT(
            ly=LY,
            lx=LX,
            fc_rows=FC_R,
            df_rows=DF_R,
            count_rows=R,
            fc_cols=FC_C,
            df_cols=DF_C,
            count_cols=C,
            nthreads=nt,
        )
        outs.append(m.execute(x, in_row_stride=LX))
    assert np.array_equal(outs[0], outs[1])
    assert np.array_equal(outs[0], outs[2])

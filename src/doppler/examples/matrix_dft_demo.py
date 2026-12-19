"""matrix_dft_demo.py — a few off-grid DFT bins of a 2-D section, checked.

The matrix DFT evaluates an R x C block of bins of a Ly x Lx section
directly, with no zero padding and no FFT. Its centres need not sit on the
grid of the section, so a caller who knows roughly where a peak is can ask
for bins around it and nowhere else.

This demo does three things, and asserts each one:

1. the output matches an independent direct sum, ``E_y X E_x^T`` written out
   with numpy, to within the error bound in ``docs/design/matrix-dft.md``;
2. a tone placed exactly on one off-grid bin produces its peak at that bin;
3. the same section read as a window of a wider array, through
   ``in_row_stride``, gives the same bins as the contiguous copy.

Exit status 0 means all three held.
"""

import numpy as np

from doppler.dft import MatrixDFT

LY, LX = 4, 8  # the section: 4 rows (slow axis), 8 columns (fast axis)
R, C = 3, 5  # the bins: 3 row bins, 5 column bins
FC_R, DF_R = 0.1, 0.0625  # row centre and spacing, cycles per sample
FC_C, DF_C = 0.2, 0.125  # column centre and spacing


def bin_centres(fc: float, df: float, count: int) -> np.ndarray:
    """Centred bin frequencies, ``fc + (m - (count - 1) / 2) * df``."""
    return fc + (np.arange(count) - (count - 1) / 2) * df


def direct_sum(x: np.ndarray) -> np.ndarray:
    """The oracle: ``Y = E_y X E_x^T`` in double precision, forward sign."""
    xm = np.asarray(x, dtype=np.complex128).reshape(LY, LX)
    ey = np.exp(
        -2j * np.pi * np.outer(bin_centres(FC_R, DF_R, R), np.arange(LY))
    )
    ex = np.exp(
        -2j * np.pi * np.outer(bin_centres(FC_C, DF_C, C), np.arange(LX))
    )
    return ey @ xm @ ex.T


def new_object() -> MatrixDFT:
    return MatrixDFT(
        ly=LY,
        lx=LX,
        fc_rows=FC_R,
        df_rows=DF_R,
        count_rows=R,
        fc_cols=FC_C,
        df_cols=DF_C,
        count_cols=C,
    )


rng = np.random.default_rng(1)
x = (rng.standard_normal(LY * LX) + 1j * rng.standard_normal(LY * LX)).astype(
    np.complex64
)

# 1. Agreement with the direct sum. The bound is a few float32 ulps times the
#    sum of magnitudes, which is what the design page's error bound gives for
#    a section this size.
m = new_object()
y = m.execute(x).reshape(R, C)
ref = direct_sum(x)
bound = 1e-5 * np.abs(x).sum()
err = np.abs(y - ref).max()
assert err < bound, f"direct-sum mismatch: {err:.3e} >= {bound:.3e}"

# 2. A tone on the off-grid bin (row 2, column 4). Its peak must be there.
#    The forward transform puts the energy of exp(+j 2 pi f n) at bin f.
fy = bin_centres(FC_R, DF_R, R)[2]
fx = bin_centres(FC_C, DF_C, C)[4]
tone = np.exp(
    2j * np.pi * (fy * np.arange(LY)[:, None] + fx * np.arange(LX)[None, :])
)
peak = np.unravel_index(
    np.abs(m.execute(tone.astype(np.complex64))).argmax(), (R, C)
)
assert peak == (2, 4), f"peak at {peak}, expected (2, 4)"

# 3. A window of a wider array: rows 11 samples apart, read in place.
WIDE = 11
wide = np.zeros(LY * WIDE, dtype=np.complex64)
for row in range(LY):
    wide[row * WIDE : row * WIDE + LX] = x[row * LX : (row + 1) * LX]
windowed = m.execute(wide, in_row_stride=WIDE)
assert np.array_equal(windowed, m.execute(x)), (
    "strided window differs from its copy"
)

print("matrix_dft_demo: OK")

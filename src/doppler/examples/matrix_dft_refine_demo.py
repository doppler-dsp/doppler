"""matrix_dft_refine_demo.py: coarse FFT detection, then matrix DFT refinement.

A tone sits at an off-grid frequency on a 64 x 64 section. The coarse stage is
a zero-padded 2-D FFT, which finds the bin holding the peak to within one of
its own bins. The refine stage is a small matrix DFT centred on that bin with
a spacing four times finer than the section's own grid, so the bins it needs
are few and cover the coarse error. The demo asserts that the refined peak
lands within half a refine bin of the true frequency, and exits nonzero if it
does not.

Why this split: the FFT computes every bin of its grid, which is wasteful when
only a few bins near the peak are wanted; the matrix DFT computes only the
bins asked for, on any centres. The crossover against the coarse FFT is
stated in docs/guide/matrix-dft.md, and the timings behind it are recorded in
benchmarks/labels.toml, not here.

Exit status 0 means the refined peak held its accuracy.
"""

# --8<-- [start:setup]
import numpy as np

from doppler.dft import MatrixDFT
from doppler.spectral import FFT2D

LY, LX = 64, 64  # the section: rows (slow axis), columns (fast axis)
PAD = 2  # the coarse grid is PAD times the section on each axis
F_R, F_C = 0.1234, -0.2371  # the true tone, cycles per sample: off-grid
REFINE_COUNT = 9  # refine bins per axis, centred on the coarse peak
REFINE_DF = 1.0 / (8 * LY)  # eight times finer than the section's grid


def tone(ly, lx):
    """Return the section ``exp(2 pi i (F_R r + F_C c))`` as a flat array."""
    r = np.arange(ly)[:, None]
    c = np.arange(lx)[None, :]
    return (
        np.exp(2j * np.pi * (F_R * r + F_C * c)).astype(np.complex64).ravel()
    )


def wrapped_frequency(k, n):
    """Bin ``k`` of an ``n``-point FFT, as cycles per sample in (-0.5, 0.5]."""
    return (k if k <= n // 2 else k - n) / n


# --8<-- [end:setup]

# --8<-- [start:pipeline]
# --- coarse: zero-pad the section, transform, take the peak bin -------------
ny, nx = PAD * LY, PAD * LX
padded = np.zeros((ny, nx), dtype=np.complex64)
padded[:LY, :LX] = tone(LY, LX).reshape(LY, LX)
spectrum = FFT2D(ny, nx).execute_cf32(padded.ravel())
peak = int(np.argmax(np.abs(spectrum)))
kr, kc = divmod(peak, nx)
coarse_r = wrapped_frequency(kr, ny)
coarse_c = wrapped_frequency(kc, nx)

# --- refine: a few bins around the coarse peak, on a finer spacing ----------
m = MatrixDFT(
    ly=LY,
    lx=LX,
    fc_rows=coarse_r,
    df_rows=REFINE_DF,
    count_rows=REFINE_COUNT,
    fc_cols=coarse_c,
    df_cols=REFINE_DF,
    count_cols=REFINE_COUNT,
)
bins = m.execute(tone(LY, LX)).reshape(REFINE_COUNT, REFINE_COUNT)
pr, pc = np.unravel_index(int(np.argmax(np.abs(bins))), bins.shape)
refined_r = coarse_r + (pr - (REFINE_COUNT - 1) / 2) * REFINE_DF
refined_c = coarse_c + (pc - (REFINE_COUNT - 1) / 2) * REFINE_DF

# --8<-- [end:pipeline]

err_r = abs(refined_r - F_R)
err_c = abs(refined_c - F_C)
assert bins.shape == (REFINE_COUNT, REFINE_COUNT)
assert err_r <= REFINE_DF / 2 + 1e-9, f"row peak {refined_r:.5f} vs {F_R}"
assert err_c <= REFINE_DF / 2 + 1e-9, f"col peak {refined_c:.5f} vs {F_C}"
assert (
    abs(coarse_r - F_R) <= 1.0 / (2 * ny) + 1e-9
)  # the coarse stage is close

print(
    f"coarse peak   ({coarse_r:+.5f}, {coarse_c:+.5f})  "
    f"true ({F_R:+.5f}, {F_C:+.5f})"
)
print(
    f"refined peak  ({refined_r:+.5f}, {refined_c:+.5f})  "
    f"error ({err_r:.2e}, {err_c:.2e}) <= {REFINE_DF / 2:.2e}"
)
print("matrix_dft_refine_demo: OK")

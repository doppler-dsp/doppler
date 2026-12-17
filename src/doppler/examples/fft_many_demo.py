"""fft_many_demo.py -- many 1-D FFTs along one axis of a 2-D array.

The coarse-to-fine refinement of a dechirp-first detector (doppler#3746):
a capture framed as ``rows`` chirps of ``samples`` each is transformed
along fast time with zero padding, de-rotated by a Doppler-rate
hypothesis, and transformed along slow time only on the narrow band of
columns around a coarse peak. ``FFT.execute_many_cf32`` does each stage in
one call, with the zero padding, the strided columns and the de-rotation
done in C; every stage is checked against numpy.

From docs/guide/fft.md.
"""

import numpy as np

from doppler.spectral import FFT

# --8<-- [start:setup]
rows, samples = 24, 100  # slow time (chirps) x fast time (samples)
n_fast, n_slow = 128, 32  # each axis zero-padded to its FFT length
rng = np.random.default_rng(3746)
grid = (
    rng.standard_normal((rows, samples))
    + 1j * rng.standard_normal((rows, samples))
).astype(np.complex64)
# --8<-- [end:setup]

# --8<-- [start:rows]
# Stage 1: one zero-padded FFT per row, in one call.
fast = FFT(n_fast)
spec = fast.execute_many_cf32(grid, axis=-1)  # (rows, n_fast)
# --8<-- [end:rows]
assert spec.shape == (rows, n_fast) and spec.dtype == np.complex64
assert np.allclose(spec, np.fft.fft(grid, n=n_fast, axis=-1), atol=1e-3)

# --8<-- [start:slice]
# Stage 2: only the columns around the coarse peak, de-rotated by a
# Doppler-rate hypothesis (it depends on slow time alone, so it commutes
# with the fast-time FFT and weights each column the same way).
peak, k = 40, 3
band = spec[:, peak - k : peak + k + 1]  # a view: no copy is made
rate = 0.002
derot = np.exp(-1j * np.pi * rate * np.arange(rows) ** 2).astype(np.complex64)
slow = FFT(n_slow)
surface = slow.execute_many_cf32(band, axis=0, weights=derot)
# --8<-- [end:slice]
assert surface.shape == (n_slow, 2 * k + 1)
want = np.fft.fft(band * derot[:, None], n=n_slow, axis=0)
assert np.allclose(surface, want, atol=1e-3)

# --8<-- [start:out]
# Reuse one output buffer across hypotheses: out= is written in place.
out = np.empty((n_slow, 2 * k + 1), dtype=np.complex64)
for r in (0.0, 0.001, 0.002):
    w = np.exp(-1j * np.pi * r * np.arange(rows) ** 2).astype(np.complex64)
    res = slow.execute_many_cf32(band, axis=0, weights=w, out=out)
    assert res is out
# --8<-- [end:out]
assert np.array_equal(out, surface)

print("fft_many_demo: OK")

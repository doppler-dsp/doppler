"""fft_padded_columns_demo.py -- column FFTs from a grid with padded rows.

``FFT.execute_many_cf32(x, axis=0)`` steps a whole row from one sample of
a column to the next, and at some power-of-two row lengths that step is
slow. Allocating each row a little longer and passing a view of the part
that is wanted changes the step and not the result.

This checks that the bins are the same bytes either way, then prints how
long each way takes on this machine: the table in docs/guide/fft.md. The
times are reported and never asserted, because they depend on the machine.

From docs/guide/fft.md.
"""

import time

import numpy as np

from doppler.spectral import FFT


# --8<-- [start:padded]
def padded(ny, nx, pad=64):
    """An ny x nx grid, a view of rows allocated `pad` samples longer."""
    return np.zeros((ny, nx + pad), dtype=np.complex64)[:, :nx]


# --8<-- [end:padded]

SHAPES = ((256, 4096), (1024, 1024), (1024, 2048), (64, 8192), (512, 512))
RUNS, CALLS = 3, 40  # a run keeps the fastest of its calls, each way


def ratios(ny, nx):
    """Unpadded time over padded time, one number a run."""
    rng = np.random.default_rng(3809)
    z = rng.standard_normal((ny, nx)) + 1j * rng.standard_normal((ny, nx))
    fft = FFT(ny)
    ways = []
    for pad in (0, 64):
        x, out = padded(ny, nx, pad), padded(ny, nx, pad)
        x[:] = z
        ways.append((x, out))
    found = []
    for _ in range(RUNS):
        best = [float("inf"), float("inf")]
        for _ in range(CALLS):
            for k, (x, out) in enumerate(ways):
                start = time.perf_counter()
                fft.execute_many_cf32(x, axis=0, out=out)
                best[k] = min(best[k], time.perf_counter() - start)
        found.append(best[0] / best[1])
    assert np.array_equal(ways[0][1], ways[1][1]), "padding changed a bin"
    want = np.fft.fft(z, axis=0)
    assert np.allclose(ways[1][1], want, atol=1e-5 * np.abs(want).max())
    return found


print("grid         unpadded / padded time, lowest and highest run")
for ny, nx in SHAPES:
    r = ratios(ny, nx)
    print(f"{ny:4d} x {nx:<5d} {min(r):.2f} to {max(r):.2f}")
print("fft_padded_columns_demo: OK")

#!/usr/bin/env python3
"""cellular_downlink_demo.py -- an LTE and an NR downlink radio frame.

``Downlink`` builds a carrier from its standard and its size: the
reference and sync signals sit where TS 36.211 or TS 38.211 puts them, and
the payload bits fill the rest. This script renders one radio frame of each
standard, reads a symbol back out with a forward FFT, and checks it: the
payload symbol against ``points()``, and LTE's cell reference signal
against the 3GPP sequence ``Gold3gpp`` generates.

Run it::

    python src/doppler/examples/cellular_downlink_demo.py
"""

# --8<-- [start:frame]
import numpy as np

from doppler.cellular import Downlink, Gold3gpp

rng = np.random.default_rng(0)
for d in (Downlink(n_rb=25), Downlink(standard="nr", n_rb=24)):
    bits = rng.integers(0, 2, d.data_bits, dtype=np.uint8)
    x = d.frame(bits)  # one radio frame: 10 ms at d.fs
    print(
        f"{d.n_rb} RB at {d.fs / 1e6:.2f} MHz: {len(x)} samples, "
        f"{d.data_bits} bits, power {np.mean(np.abs(x) ** 2):.3f}"
    )
    assert len(x) == d.frame_len == round(d.fs * 0.01)
# --8<-- [end:frame]

# --8<-- [start:symbol]
# A symbol's grid: drop its prefix, transform its body, and undo the scale
# that puts each occupied element at unit power. NR's symbol 1 (after the
# one-symbol control region) is all payload, the second 12 * n_rb points.
d = Downlink(standard="nr", n_rb=24)
bits = rng.integers(0, 2, d.data_bits, dtype=np.uint8)
x, points = d.frame(bits), d.points(bits)
n, occ = d.n_fft, 12 * d.n_rb
first = (5 * n // 64) + n + (9 * n // 128)  # symbol 1's body
grid = np.fft.fftshift(np.fft.fft(x[first : first + n])) * np.sqrt(occ) / n
payload = grid[n // 2 - occ // 2 : n // 2 + occ // 2]  # NR occupies DC
assert np.allclose(payload, points[occ : 2 * occ], atol=1e-4)
# --8<-- [end:symbol]

# --8<-- [start:crs]
# LTE cell 0's reference signal on symbol 0: every sixth subcarrier from the
# band's lowest, the value r(m + 110 - n_rb) of the QPSK sequence over c(n),
# whose c_init the cell id and the slot set (36.211 6.10.1.1).
d = Downlink(n_rb=6, cell_id=0)
x = d.frame(rng.integers(0, 2, d.data_bits, dtype=np.uint8))
n, occ = d.n_fft, 12 * d.n_rb
body = x[5 * n // 64 : 5 * n // 64 + n]
grid = np.fft.fftshift(np.fft.fft(body)) * np.sqrt(occ) / n
k = np.arange(-occ // 2, occ // 2)
k[k >= 0] += 1  # LTE leaves DC empty
crs = grid[n // 2 + k[0::6]]
c_init = 2**10 * (7 * 1 + 0 + 1) * 1 + 1  # slot 0, symbol 0, cell 0
c = np.asarray(Gold3gpp(c_init=c_init).generate(4 * 110), dtype=float)
r = ((1 - 2 * c[0::2]) + 1j * (1 - 2 * c[1::2])) / np.sqrt(2)
assert np.allclose(crs, r[110 - 6 : 110 - 6 + 2 * 6], atol=1e-4)
print(f"LTE cell 0's CRS on symbol 0: {len(crs)} values equal r(m)")
# --8<-- [end:crs]

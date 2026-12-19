---
description: "Evaluate a few off-grid DFT bins of a small 2-D section directly, with no FFT"
---

# Matrix DFT

`MatrixDFT` evaluates an R x C block of DFT bins of a Ly x Lx section, directly,
with no zero padding and no FFT. Its bin centres need not sit on the section's
grid, so when you know roughly where a peak is you ask for bins around it and
nowhere else.

Reach for it when the bins you want are few and off-grid: a peak search that
retunes, or a fine look at a small band. An FFT evaluates the bins of its grid,
and getting an off-grid bin from it means zero-padding. This page does not
claim a speed against that; the bench rows in `benchmarks/labels.toml` record
what the object costs.

## The one call

Create the object once, with the section's shape and each axis's centre, spacing
and bin count. Then execute it on each section:

```python
import numpy as np
from doppler.dft import MatrixDFT

m = MatrixDFT(ly=4, lx=8, fc_rows=0.1, df_rows=0.0625, count_rows=3,
              fc_cols=0.2, df_cols=0.125, count_cols=5)
section = np.ones(32, dtype=np.complex64)
bins = m.execute(section).reshape(3, 5)
print(bins.shape)
```

The output is flat and row-major: bin `(r, c)` is sample `r * C + c`, with the
rows the slow-axis bins. Reshape it to `(R, C)` to read it that way.

## Decisions a caller makes

- **The centres.** Each axis has a centre `fc` and a spacing `df`. Bin `m` sits at
    `fc + (m - (count - 1) / 2) * df`, so an odd count is centred on `fc`. To
    look at a peak, put `fc` on the peak.
- **Retuning.** `retune(fc_rows, fc_cols)` moves the two centres and rebuilds only
    the phasors. The spacings and counts are fixed at create, so the kernels are
    not rebuilt; that is the cost a peak search pays per step. A NaN or infinite
    centre raises `ValueError` and the object keeps the centres it had.
- **A window of a wider array.** `in_row_stride` is the distance between row
    starts in samples. Zero selects the contiguous block. A value from 1 to Lx - 1
    is refused, because the rows would overlap.
- **The sign.** The default `-1` is the forward transform. `+1` is the inverse.

A refused call raises `ValueError` and writes nothing. The three causes are a
short input, a stride that is not 0 or at least Lx, and a row extent that
overflows; the message names all four.

## Where to go next

- The API entry is `doppler.dft.MatrixDFT`.
- The runnable example, which checks the output against a direct sum and a
    tone's peak, is `src/doppler/examples/matrix_dft_demo.py`. Its C twin is
    `native/examples/matrix_dft_demo.c`.
- The contract and its error bound are in the design page,
    [matrix-dft](../design/matrix-dft.md).

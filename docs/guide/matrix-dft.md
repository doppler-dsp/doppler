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
and getting an off-grid bin from it means zero-padding. The speed claim is the
crossover below, with its source.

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
    `fc + (m - (count - 1) / 2) * df`, with real division. An odd count has a
    bin on `fc`. An even count has none: its bins sit at half-odd offsets, so
    count 2 puts them at `fc - df/2` and `fc + df/2`. To look at a peak, put
    `fc` on the peak.
- **Retuning.** `retune(fc_rows, fc_cols)` moves the two centres and rebuilds only
    the phasors. The spacings and counts are fixed at create, so the kernels are
    not rebuilt; that is the cost a peak search pays per step. A NaN or infinite
    centre raises `ValueError` and the object keeps the centres it had.
- **A window of a wider array.** `in_row_stride` is the distance between row
    starts in samples. Zero selects the contiguous block. A value from 1 to Lx - 1
    is refused, because the rows would overlap.
- **The sign.** The default `-1` is the forward transform. `+1` is the inverse.

A refused call raises `ValueError` and writes nothing. From Python there are
three causes: a short input, a stride that is not 0 or at least Lx, and a row
extent that overflows. The message lists the C contract's four conditions; the
fourth, an output too short, cannot happen here because the binding sizes the
output itself.

## Coarse detect, then refine

The usual use is two steps. A coarse FFT finds a peak to within one of its
bins; a small matrix DFT, centred on that bin and at a finer spacing, places it.
The Python example below is the whole pipeline, and its asserts check the refined
peak against the true tone. The setup:

```python
--8<-- "src/doppler/examples/matrix_dft_refine_demo.py:setup"
```

The pipeline:

```python
--8<-- "src/doppler/examples/matrix_dft_refine_demo.py:pipeline"
```

The C twin does the same steps and exits nonzero on the same check:

```c
--8<-- "native/examples/matrix_dft_refine_demo.c"
```

## Crossover

The matrix DFT is the right tool for a few off-grid bins; the FFT is the right
tool for many on-grid ones. Where the line falls, measured:

- **Accuracy** is certified for counts up to 64. A timing above 64 is not
    certified, and this page does not offer one.
- **Against the 17-column band** (the column-subset route at 17 columns), the
    matrix DFT wins up to about 48 a side on a portable build, and up to 64 on a
    native build. Measured on x86 (AMD Ryzen AI 9 465, one pass, 2026-12-19)
    with the timing harness below, at 128 x 256: portable, 128 µs at K = 48 and
    180 µs at K = 64 against the band's 151 µs; native, 118 µs at K = 64
    against 123 µs. At 512 x 512 both builds win at K = 64 (1,236 against
    1,346 µs portable, 765 against 1,072 µs native).
- **Fine spacing costs nothing extra.** The matrix DFT's time does not depend on
    its spacing, so a fine look is as cheap as a coarse one.
- **On aarch64 (native, one pass, 2026-12-19)**, the timing harness
    `native/benchmarks/dft_matrix/bench_refine.c`, which CMake does not build
    and CI does not run: at 128 x 256 the matrix DFT and the 17-column band
    cost 107.7 and 106.2 µs at K = 64; at 512 x 512, 874 and 867 µs. So the crossover
    is at 64 itself. Against the coarse FFT2D at pad 2 the matrix DFT is faster at
    every K from 4 to 64; at 512 x 512, K = 64 it takes 874 µs against 3,345 µs.

## Where to go next

- The API entry is `doppler.dft.MatrixDFT`.
- The runnable example, which checks the output against a direct sum and a
    tone's peak, is `src/doppler/examples/matrix_dft_demo.py`. Its C twin is
    `native/examples/matrix_dft_demo.c`.
- The contract and its error bound are in the design page,
    [matrix-dft](../design/matrix-dft.md).

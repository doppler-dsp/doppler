---
description: "Evaluate a few off-grid DFT bins of a small 2-D section directly, with no FFT"
---

# Matrix DFT

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/matrix-dft/">Read it on the documentation site</a>.
</p>

`MatrixDFT` evaluates an R x C block of DFT bins of a Ly x Lx section, directly,
with no zero padding and no FFT. Its bin centres need not sit on the section's
grid, so when you know roughly where a peak is you ask for bins around it and
nowhere else.

Reach for it when the bins you want are few and off-grid: a peak search that
retunes, or a fine look at a small band. An FFT evaluates the bins of its grid,
and getting an off-grid bin from it means zero-padding. How to choose between
the two is below, with its source.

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

## Choosing between the matrix DFT and the FFT

The choice is yours; the library does not make it. The matrix DFT is the right
tool for a few off-grid bins, and the FFT for many on-grid ones. As general
guidance, from one timing pass per build (2026-12-19):

- **Against a 17-column FFT band** (row FFTs, then the column transform on 17
    columns only), the matrix DFT is the faster choice up to about 48 bins a
    side on a portable x86 build, and up to about 64 on a native x86 build and
    on aarch64. Near those counts the two are within a few percent, so either
    is a sound choice there.
- **Against the full coarse FFT2D** (zero-padded by 2), the matrix DFT was
    faster at every size and count measured, up to 512 x 512 at 64 bins a
    side.
- **Fine spacing costs nothing extra.** The matrix DFT's time does not depend
    on its spacing, so a fine look is as cheap as a coarse one.
- **Accuracy is certified for counts up to 64.** Larger counts work, but are
    outside what the validation report certifies.

The timings come from `native/benchmarks/dft_matrix/bench_refine.c`, a
harness CMake does not build and CI does not run, kept so they can be re-run
on your own machine, which is the measurement that decides.

## Where to go next

- The API entry is `doppler.dft.MatrixDFT`.
- The runnable example, which checks the output against a direct sum and a
    tone's peak, is `src/doppler/examples/matrix_dft_demo.py`. Its C twin is
    `native/examples/matrix_dft_demo.c`.
- The contract and its error bound are in the design page,
    [matrix-dft](../design/matrix-dft.md).

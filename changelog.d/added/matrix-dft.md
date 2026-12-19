- **`doppler.dft.MatrixDFT`** (C: `dp_dft_matrix_*`): a direct DFT of a few
    off-grid bins of a small two-dimensional section, with no zero padding and
    no FFT. Each axis takes a centre, a spacing and a bin count, so a caller
    retunes to a peak by passing the peak as the centre. `retune` rebuilds only
    the phasors, and refuses a NaN or infinite centre with `ValueError`,
    keeping the centres it had. The input can be a window of a wider array
    through `in_row_stride`. `nthreads` is accepted and, for now, ignored: it
    changes neither the output nor the state. The error bound is in
    `docs/design/matrix-dft.md`.

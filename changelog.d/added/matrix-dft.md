- **`doppler.dft.MatrixDFT`** (C: `dp_dft_matrix_*`): a direct DFT of a few
    off-grid bins of a small two-dimensional section, with no zero padding and
    no FFT. Each axis takes a centre, a spacing and a bin count, so a caller
    retunes to a peak by passing the peak as the centre. `retune` rebuilds only
    the phasors, and the input can be a window of a wider array through
    `in_row_stride`. The error bound is in `docs/design/matrix-dft.md`.

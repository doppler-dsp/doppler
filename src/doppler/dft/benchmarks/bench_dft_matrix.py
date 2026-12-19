"""Benchmarks for MatrixDFT: the retune cost and the whole-section execute.

The C bench (`native/benchmarks/dft_matrix/bench_dft_matrix_core.c`) holds the
four rows the labels file records. These two mirror its shapes through the
binding, so a binding-level regression shows up even when the C row does not.

Run: make test-python TEST_PATHS=src/doppler/dft/benchmarks/bench_dft_matrix.py
"""

from __future__ import annotations

import numpy as np

from doppler.dft import MatrixDFT


def _obj(ly: int, lx: int) -> MatrixDFT:
    return MatrixDFT(
        ly=ly,
        lx=lx,
        fc_rows=0.1,
        df_rows=0.0625,
        count_rows=17,
        fc_cols=0.2,
        df_cols=0.125,
        count_cols=17,
    )


def test_bench_retune(benchmark) -> None:
    m = _obj(64, 800)
    benchmark(m.retune, 0.11, 0.21)


def test_bench_execute(benchmark) -> None:
    m = _obj(64, 800)
    x = np.ones(64 * 800, dtype=np.complex64)
    benchmark(m.execute, x, in_row_stride=800)

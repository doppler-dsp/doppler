"""Matrix DFT: direct evaluation of a few off-grid DFT bins of a small
two-dimensional section, with no zero padding and no FFT. The object mixes
each input line by a fixed phasor, applies one baseband kernel built once at
create, and combines the bin pairs of each axis from four shared dot products.
`docs/design/matrix-dft.md` states the contract and its error bound.

>>> import numpy as np
>>> from doppler.dft import MatrixDFT
>>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
...               fc_cols=0.2, df_cols=0.25, count_cols=1)
>>> m.execute(np.ones(8, dtype=np.complex64), in_row_stride=4).shape
(1,)

"""

# dft/__init__.py — re-export all types from the C extension.
import os as _os
import sys as _sys

if _sys.platform == "win32" and hasattr(_os, "add_dll_directory"):
    _os.add_dll_directory(_os.path.dirname(_os.path.abspath(__file__)))
del _os, _sys

from .dft import MatrixDFT  # noqa: E402

__all__ = ["MatrixDFT"]

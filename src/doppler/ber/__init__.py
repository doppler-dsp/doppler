"""Bit-error-rate measurement: a BerMeter that aligns a recovered bit stream to a reference and scores errors.

Examples
--------
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> truth = np.random.default_rng(1).integers(0, 2, 1000, dtype=np.uint8)
>>> rx = (1.0 - 2.0 * truth).astype(np.complex64)
>>> m = BerMeter(m=2)
>>> m.set_truth(truth)
>>> m.align(rx)
1
>>> m.score(rx)  # all but the 256 that fixed the alignment
744
>>> m.errors
0

"""

# ber/__init__.py — re-export all types from the C extension.
import os as _os
import sys as _sys

if _sys.platform == "win32" and hasattr(_os, "add_dll_directory"):
    _os.add_dll_directory(_os.path.dirname(_os.path.abspath(__file__)))
del _os, _sys

from .ber import (  # noqa: E402
    BER_ALIGN_REFUSAL,
    BER_VERDICT,
    BerLockWindow,
    BerLoss,
    BerMeter,
    BerReport,
    FrameMeter,
    RateInterval,
    ber_confidence,
    ber_esn0_db_for_ser,
    ber_evm_db,
    ber_evm_ideal_db,
    ber_evm_scatter_floor_db,
    ber_lock_symbol,
    ber_lock_window,
    ber_loss_db,
    ber_qfunc,
    ber_settle_from,
    ber_settle_syms,
    ber_theory_ber,
    ber_theory_ser,
)

__all__ = [
    "BerMeter",
    "ber_theory_ser",
    "ber_theory_ber",
    "ber_esn0_db_for_ser",
    "ber_evm_scatter_floor_db",
    "ber_settle_syms",
    "ber_lock_symbol",
    "ber_evm_db",
    "ber_settle_from",
    "FrameMeter",
    "RateInterval",
    "ber_evm_ideal_db",
    "BerLockWindow",
    "BerLoss",
    "ber_confidence",
    "ber_lock_window",
    "ber_loss_db",
    "ber_qfunc",
    "BerReport",
    "BER_ALIGN_REFUSAL",
    "BER_VERDICT",
]

"""Detection primitives: a portable lock detector (LockDet) applying level and time hysteresis to any scalar lock metric.

Examples
--------
>>> from doppler.detection import LockDet
>>> d = LockDet(up_thresh=1.5, down_thresh=1.2, n_up=2, n_down=2)
>>> [d.step(2.0), d.step(2.0)]
[0, 1]

"""

# detection/__init__.py — re-export all types from the C extension.
import os as _os
import sys as _sys

if _sys.platform == "win32" and hasattr(_os, "add_dll_directory"):
    _os.add_dll_directory(_os.path.dirname(_os.path.abspath(__file__)))
del _os, _sys

from .detection import (  # noqa: E402
    DetOnmid,
    DetRate,
    LockCombine,
    LockDet,
    LockReport,
    SyncFinder,
    SyncHit,
    det_cn0_to_snr,
    det_dwell,
    det_dwell_gauss,
    det_dwell_power,
    det_ema_alpha,
    det_n_noncoh,
    det_pd,
    det_pd_cfar,
    det_pd_noncoherent,
    det_pd_power,
    det_pfa_cell,
    det_q_inv,
    det_rate_interval,
    det_ratio_block_len,
    det_ratio_lock_len,
    det_ratio_pd,
    det_ratio_threshold,
    det_size_onmid,
    det_snr,
    det_snr_power,
    det_snr_to_cn0,
    det_threshold,
    det_threshold_f,
    det_threshold_f_dof,
    det_threshold_gauss,
    det_threshold_noncoherent,
    det_threshold_power,
    det_transition_tail,
    det_transition_threshold,
    det_verify_count,
    det_verify_delay,
    marcum_q,
)

__all__ = [
    "marcum_q",
    "det_threshold",
    "det_pd",
    "det_dwell",
    "det_snr",
    "det_threshold_power",
    "det_pd_power",
    "det_dwell_power",
    "det_snr_power",
    "det_threshold_noncoherent",
    "det_pd_noncoherent",
    "det_n_noncoh",
    "det_ema_alpha",
    "LockDet",
    "det_verify_count",
    "det_verify_delay",
    "det_threshold_f",
    "det_q_inv",
    "det_dwell_gauss",
    "det_threshold_gauss",
    "SyncFinder",
    "SyncHit",
    "det_pfa_cell",
    "det_cn0_to_snr",
    "det_snr_to_cn0",
    "det_pd_cfar",
    "det_ratio_block_len",
    "det_ratio_pd",
    "det_ratio_threshold",
    "DetOnmid",
    "det_size_onmid",
    "det_transition_tail",
    "det_transition_threshold",
    "LockCombine",
    "LockReport",
    "det_threshold_f_dof",
    "DetRate",
    "det_rate_interval",
    "det_ratio_lock_len",
]

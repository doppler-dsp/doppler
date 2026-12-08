"""LTE and NR downlink carriers as layouts over the OFDM modulator, and the
3GPP pseudo-random sequence their reference signals use.

Examples
--------
>>> from doppler.cellular import Downlink
>>> d = Downlink(standard="lte", n_rb=6)
>>> d.fs
1920000.0

"""

# cellular/__init__.py — re-export all types from the C extension.
import os as _os
import sys as _sys

if _sys.platform == "win32" and hasattr(_os, "add_dll_directory"):
    _os.add_dll_directory(_os.path.dirname(_os.path.abspath(__file__)))
del _os, _sys

from .cellular import Downlink, Gold3gpp  # noqa: E402

__all__ = ["Downlink", "Gold3gpp"]

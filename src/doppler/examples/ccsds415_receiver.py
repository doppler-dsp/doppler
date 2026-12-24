"""ccsds415_receiver.py -- the async DSSS receiver at the CCSDS 415.1-B-1
point, built in one line.

:class:`~doppler.dsss.Ccsds415Receiver` and
:class:`~doppler.dsss.Ccsds415Pool` are the receiver and the pool at the
specification point the receiver is designed for: 3,000 symbols a second
asynchronous to a 1,023-chip code whose chip rate is the carrier times
31/21216, 11 MSa/s, a +/-1,500 Hz search, a Doppler rate of R_env, the
code-only opening of each frame as the search's gap, and a carrier lock
designed at the Es/N0 4 dB floor. The point's numbers are the library's
(``doppler/ccsds/ccsds_415.h``), and :func:`~doppler.ccsds.ccsds415_point`
reads them out at a carrier; only the code (the mission's) and the carrier are
given.

What the run shows:

- **The view IS the full receiver.** At both ends of the band its state is
  byte for byte the :class:`~doppler.dsss.AsyncDsssReceiver` spelled out
  with the numbers :func:`~doppler.ccsds.ccsds415_point` returns.
- **The carrier sets the chip rate.** 2.2 GHz is 3.21 Mcps, 2.8 GHz 4.09.
- **A code that is not 1,023 chips is refused,** with a message saying so.
- **The pool is the full pool at the same point,** byte for byte. Its
  receivers differ from the view in one thing: the view settles the half turn
  of a carrier lock from its own code-only window, and the pool does not
  (#4041), so a pooled receiver's bits can come out inverted.
"""

from __future__ import annotations

import numpy as np

from doppler.ccsds import ccsds415_point
from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    Ccsds415Pool,
    Ccsds415Receiver,
)
from doppler.wfm import Gold

# --8<-- [start:views]
#: The mission's code: here the CCSDS Gold code, 1,023 chips.
CODE = np.asarray(Gold().generate(ccsds415_point().code_len), np.uint8)
#: The band's two ends, Hz.
BAND = (ccsds415_point().carrier_lo_hz, ccsds415_point().carrier_hi_hz)

for fc in BAND:
    point = ccsds415_point(fc)
    rx = Ccsds415Receiver(CODE, carrier_freq_hz=fc)
    pool = Ccsds415Pool(CODE, n_receivers=4, carrier_freq_hz=fc)
    print(
        f"{fc / 1e9:.1f} GHz: {point.chip_rate / 1e6:.4f} Mcps, "
        f"designed at C/N0 {point.cn0_dbhz:.2f} dB-Hz, "
        f"{pool.n_receivers} receivers in the pool"
    )
# --8<-- [end:views]

# --8<-- [start:validate]
# The view is the full receiver with the point's numbers, byte for byte.
# A state holds what the numbers build. The Doppler rate goes into sizes that
# round, so a rate a little off builds the same receiver and is not seen here.
for fc in BAND:
    p = ccsds415_point(fc)
    point = {
        "chip_rate": p.chip_rate,
        "symbol_rate": p.symbol_rate,
        "sample_rate": p.sample_rate,
        "cn0_dbhz": p.cn0_dbhz,
        "doppler_uncertainty": p.doppler_uncertainty,
        "carrier_freq_hz": p.carrier_freq_hz,
        "code_only_s": p.code_only_s,
        "doppler_rate": p.doppler_rate,
    }
    full = AsyncDsssReceiver(CODE, **point)
    view = Ccsds415Receiver(CODE, carrier_freq_hz=fc)
    # The 415 view resolves the pi ambiguity from its own code-only window,
    # on by default; the full receiver takes the same window to be one state.
    assert view.get_state() != full.get_state(), fc
    full.configure_reference(window_len=p.code_only_sym)
    assert view.get_state() == full.get_state(), fc
    # The pool is the full pool as built, with no such window.
    assert Ccsds415Pool(
        CODE, n_receivers=2, carrier_freq_hz=fc, threads=1
    ).get_state() == (
        AsyncDsssPool(CODE, n_receivers=2, threads=1, **point).get_state()
    ), fc

# The carrier sets the chip rate: F_fwd x 31 / 21216 (415.1-B-1 table 4-1).
# Typed out here from the standard's formula, as a check on the library.
for fc in BAND:
    assert abs(ccsds415_point(fc).chip_rate - fc * 31 / 21216) < 1e-3

# The point's code is 1,023 chips; any other length is refused.
try:
    Ccsds415Receiver(CODE[:511])
except ValueError as e:
    assert "1,023 chips" in str(e)
else:
    raise AssertionError("a 511-chip code was accepted")
print("OK")
# --8<-- [end:validate]

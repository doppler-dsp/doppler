"""CarrierNda's third order through its binding.

The loop itself is pinned in C (``test_carrier_nda_core.c`` section 23);
these hold what the binding adds: names, units, refusals as exceptions.
"""

import numpy as np
import pytest

from doppler.telemetry import Telemetry
from doppler.track import CarrierNda


def ramp(n, f0=0.001, r=2e-7):
    """A clean carrier at ``f0``, moving ``r`` cycles a sample squared."""
    k = np.arange(n)
    return np.exp(2j * np.pi * (f0 * k + 0.5 * r * k**2)).astype(np.complex64)


def test_order_3_follows_a_ramp_that_order_2_trails():
    x = ramp(20000)
    left = {}
    for order in (2, 3):
        c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
        c.steps(x[:4000])
        c.set_order(order, 0.005)
        c.steps(x[4000:])
        left[order] = abs(c.last_error)
        assert c.order == order
    assert c.norm_rate == pytest.approx(2e-7, rel=1e-3)
    assert left[3] < left[2] / 100


def test_a_coast_goes_on_along_the_ramp():
    c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
    c.set_order(3, 0.005)
    c.set_rate_average(500.0)
    c.steps(ramp(20000))
    c.hold_here()
    f, r = c.norm_freq, c.norm_rate
    c.set_coast(True)
    c.steps(np.zeros(5000, np.complex64))
    assert c.norm_freq - f == pytest.approx(5000 * r, rel=1e-3)
    # The failing case: at order 2 it stays where it was marked.
    c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
    c.steps(ramp(20000))
    c.hold_here()
    f = c.norm_freq
    c.set_coast(True)
    c.steps(np.zeros(5000, np.complex64))
    assert c.norm_freq == f


def test_what_each_order_refuses():
    c = CarrierNda(bn=0.01, sps=8, n=4, m=2)
    assert (c.order, c.norm_rate) == (2, 0.0)
    for order, bn in ((1, 0.01), (4, 0.01), (3, 0.13), (3, float("nan"))):
        with pytest.raises(ValueError, match="order must be 2 or 3"):
            c.set_order(order, bn)
    with pytest.raises(ValueError, match="needs order 3"):
        c.norm_rate = 1e-8
    with pytest.raises(ValueError, match="needs order 3"):
        c.set_rate_average(100.0)
    assert c.order == 2
    c.set_order(3, 0.01)
    with pytest.raises(ValueError, match="finite rate"):
        c.norm_rate = float("nan")
    with pytest.raises(ValueError, match="before order 3"):
        c.set_update_period(64.0)
    with pytest.raises(ValueError, match=r"0\.12"):
        c.bn = 0.13
    assert (c.order, c.bn) == (3, 0.01)


def test_the_rate_probes():
    tlm = Telemetry(1 << 14)
    c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
    c.set_telemetry(tlm, "car", decim=8)
    c.set_order(3, 0.005)
    c.set_rate_average(200.0)
    c.steps(ramp(8000))
    rec = tlm.read()
    for name in ("car.freq_rate", "car.freq_rate_held"):
        got = rec[rec["probe"] == tlm.probe_id(name)]["value"]
        assert len(got) == 1000
        assert got[-1] == pytest.approx(2e-7, rel=0.02)

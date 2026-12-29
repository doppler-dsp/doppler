"""The receiver and pool at the CCSDS 415.1-B-1 point are the full ones.

``Ccsds415Receiver`` and ``Ccsds415Pool`` are second constructors over the
async DSSS receiver and pool, built from ``dp_ccsds_415_rx()``'s table
(``doppler/ccsds/ccsds_415.h``). The table's arguments outside the point's
numbers equal the binding's defaults, so each view's state blob equals the full
class's built from the point's numbers and the 415 frame. A blob does not carry
every argument (pd and five more are config no blob holds):
the C test (``_test_the_ccsds415_view_is_the_point``) reads each argument back
from the built receiver. Here: the blob, and each refusal's sentence at both
sides of each edge.
"""

from __future__ import annotations

import numpy as np
import pytest

from doppler.ccsds import ccsds415_chip_rate, ccsds415_cn0
from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    Ccsds415Pool,
    Ccsds415Receiver,
)
from doppler.wfm import Ccsds415Frame, Gold

#: The point's numbers as the design page's §1 table states them, typed
#: here once as the test's own expectation of the installed header.
SYM, FS, SPAN, R_ENV, FLOOR = 3000.0, 11e6, 1500.0, 11.0, 4.0
CARRIERS = (2.2e9, 2.8e9)


@pytest.fixture(scope="module")
def code() -> np.ndarray:
    return np.asarray(Gold().generate(1023), np.uint8)


def _point(fc: float, refine: bool, fs: float = FS, sym: float = SYM) -> dict:
    """The full constructor's keywords at the point, the rest defaulted."""
    return {
        "chip_rate": ccsds415_chip_rate(fc),
        "symbol_rate": sym,
        "sample_rate": fs,
        "cn0_dbhz": ccsds415_cn0(FLOOR, sym),
        "doppler_uncertainty": SPAN,
        "carrier_freq_hz": fc,
        "fade_hold_s": 0.4,
        "frame": Ccsds415Frame(),
        "doppler_rate": R_ENV,
        "refine": refine,
    }


@pytest.mark.parametrize("refine", [True, False])
@pytest.mark.parametrize("fc", CARRIERS)
def test_the_receiver_view_is_the_full_receiver_at_the_point(code, fc, refine):
    """Same state, byte for byte: the blob's share of the arguments. Rejects
    a view whose table changes a number the blob carries (a pfa of 1e-2);
    the rest is the C test's."""
    v = Ccsds415Receiver(
        code,
        carrier_freq_hz=fc,
        fade_hold_s=0.4,
        refine=refine,
        frame=Ccsds415Frame(),
    )
    full = AsyncDsssReceiver(code, **_point(fc, refine), reacquire=True)
    assert v.get_state() == full.get_state()


def test_the_default_lets_go_and_zero_does_not(code):
    """On noise after a seed, the receiver as it comes is searching again
    within a second, by the push the same one built with 0.3 s is, and
    `fade_hold_s=0` still tracks. Rejects the old default, which never let
    go."""
    rng = np.random.default_rng(982)
    push = 8192
    left = {}
    for name, kw in {
        "default": {},
        "0.3": {"fade_hold_s": 0.3},
        "0": {"fade_hold_s": 0.0},
    }.items():
        rx = Ccsds415Receiver(code, refine=False, frame=Ccsds415Frame(), **kw)
        rx.seed(0.0, 0.0, ccsds415_cn0(FLOOR))
        for k in range(int(FS) // push):
            x = rng.standard_normal((push, 2), np.float32)
            rx.steps(x.view(np.complex64)[:, 0])
            if rx.lifecycle == "searching":
                left[name] = k
                break
    assert set(left) == {"default", "0.3"}
    assert left["default"] == left["0.3"]


@pytest.mark.parametrize("refine", [True, False])
@pytest.mark.parametrize("fc", CARRIERS)
def test_the_pool_view_is_the_full_pool_at_the_point(code, fc, refine):
    """Same state as the full pool of two on one thread, byte for byte.
    Which arguments each receiver is built from is C's to check, on the
    receivers themselves (_test_the_ccsds415_pool_is_the_point). Rejects a
    view that drops the carrier or the refine, whose state would not change
    with it."""
    v = Ccsds415Pool(
        code,
        n_receivers=2,
        carrier_freq_hz=fc,
        fade_hold_s=0.4,
        threads=1,
        refine=refine,
        frame=Ccsds415Frame(),
    )
    full = AsyncDsssPool(code, n_receivers=2, threads=1, **_point(fc, refine))
    assert v.get_state() == full.get_state()
    for other in (
        {"carrier_freq_hz": sum(CARRIERS) - fc},
        {"refine": not refine},
    ):
        kw = {
            "carrier_freq_hz": fc,
            "refine": refine,
            "frame": Ccsds415Frame(),
            **other,
        }
        w = Ccsds415Pool(code, n_receivers=2, fade_hold_s=0.4, threads=1, **kw)
        assert v.get_state() != w.get_state(), other


@pytest.mark.parametrize("fc", CARRIERS)
def test_the_views_take_the_symbol_rate(code, fc):
    """At 2,000 symbols a second each view is the full class at that rate,
    and not the one the default builds. Rejects a view that takes the
    argument and builds for 3,000."""
    for cls, full, kw, more in (
        (Ccsds415Receiver, AsyncDsssReceiver, {}, {"reacquire": True}),
        (Ccsds415Pool, AsyncDsssPool, {"n_receivers": 2, "threads": 1}, {}),
    ):
        same = {
            "carrier_freq_hz": fc,
            "fade_hold_s": 0.4,
            "frame": Ccsds415Frame(),
            **kw,
        }
        at_2000 = cls(code, symbol_rate=2000.0, **same).get_state()
        want = full(code, **_point(fc, True, sym=2000.0), **kw, **more)
        assert at_2000 == want.get_state()
        assert at_2000 != cls(code, **same).get_state()


@pytest.mark.parametrize(
    ("cls", "fc", "least", "most"),
    [
        (Ccsds415Receiver, 2.2e9, 300.0, 3100.0),
        (Ccsds415Receiver, 2.8e9, 350.0, 3950.0),
        (Ccsds415Pool, 2.2e9, 1450.0, 3100.0),
        (Ccsds415Pool, 2.8e9, 1550.0, 3950.0),
    ],
)
def test_the_symbol_rates_the_help_gives_are_the_ones_taken(
    code, cls, fc, least, most
):
    """``symbol_rate``'s help gives a range: both ends build, and 100 symbols
    a second past either is refused. So is the least one without the refine,
    or without pre-compensation."""
    kw = {"n_receivers": 1, "threads": 1} if cls is Ccsds415Pool else {}
    for rate in (least, most):
        cls(code, carrier_freq_hz=fc, symbol_rate=rate, **kw)
    for rate in (least - 100.0, most + 100.0):
        with pytest.raises(ValueError):
            cls(code, carrier_freq_hz=fc, symbol_rate=rate, **kw)
    without = ["refine"]
    if cls is Ccsds415Receiver:
        without.append("precompensated")
    for name in without:
        with pytest.raises(ValueError):
            cls(
                code,
                carrier_freq_hz=fc,
                symbol_rate=least,
                **{**kw, name: False},
            )


@pytest.mark.parametrize("cls", [Ccsds415Receiver, Ccsds415Pool])
def test_a_code_that_is_not_1023_chips_is_refused(code, cls):
    """The point's code is 1,023 chips; the message says so. Rejects a
    view that takes a 511-chip code and builds some other receiver."""
    with pytest.raises(ValueError, match="the code must be 1,023 chips"):
        cls(code[:511], frame=Ccsds415Frame())


@pytest.mark.parametrize("fs", [12e6])
@pytest.mark.parametrize("fc", CARRIERS)
def test_the_views_take_the_captures_rate(code, fc, fs):
    """At 12 MSa/s each view is the full class at that rate, and not
    the one the default builds. Rejects a view that drops the argument."""
    v = Ccsds415Receiver(
        code,
        carrier_freq_hz=fc,
        fade_hold_s=0.4,
        sample_rate=fs,
        frame=Ccsds415Frame(),
    )
    full = AsyncDsssReceiver(code, **_point(fc, True, fs), reacquire=True)
    assert v.get_state() == full.get_state()
    kw = {"n_receivers": 2, "threads": 1}
    pool = Ccsds415Pool(
        code,
        carrier_freq_hz=fc,
        fade_hold_s=0.4,
        sample_rate=fs,
        frame=Ccsds415Frame(),
        **kw,
    )
    full_pool = AsyncDsssPool(code, **kw, **_point(fc, True, fs))
    assert pool.get_state() == full_pool.get_state()
    default = Ccsds415Receiver(
        code, carrier_freq_hz=fc, fade_hold_s=0.4, frame=Ccsds415Frame()
    )
    assert v.get_state() != default.get_state()
    default_pool = Ccsds415Pool(
        code, carrier_freq_hz=fc, fade_hold_s=0.4, frame=Ccsds415Frame(), **kw
    )
    assert pool.get_state() != default_pool.get_state()


#: The carrier window's low edge as ccsds_415.h derives it: a symbol is one
#: code period there. At the high edge the chip rate is the capture rate.
FC_MIN = 1023.0 * SYM * 21216.0 / 31.0


@pytest.mark.parametrize("fs", [FS, 12e6])
@pytest.mark.parametrize("cls", [Ccsds415Receiver, Ccsds415Pool])
def test_the_carrier_window_refuses_with_its_cause(code, cls, fs):
    """Each edge from both sides: just inside builds, just outside raises
    the sentence naming why. Rejects a refusal that names the wrong cause
    (the old "above 5.5 MHz") or a window shifted off the receiver's."""
    kw = {"n_receivers": 1, "threads": 1} if cls is Ccsds415Pool else {}
    kw["sample_rate"] = fs
    kw["frame"] = Ccsds415Frame()
    fc_max = fs * 21216.0 / 31.0
    cls(code, carrier_freq_hz=FC_MIN * (1 + 1e-9), **kw)
    cls(code, carrier_freq_hz=fc_max * (1 - 1e-9), **kw)
    with pytest.raises(ValueError, match="a symbol is shorter than a code"):
        cls(code, carrier_freq_hz=FC_MIN * (1 - 1e-9), **kw)
    with pytest.raises(ValueError, match="its chip rate passes sample_rate"):
        cls(code, carrier_freq_hz=fc_max * (1 + 1e-9), **kw)
    with pytest.raises(ValueError, match="carrier_freq_hz must be finite"):
        cls(code, carrier_freq_hz=float("nan"), **kw)
    with pytest.raises(ValueError, match="fade_hold_s must be >= 0"):
        cls(code, fade_hold_s=-1.0, **kw)
    for bad in (0.0, -fs, float("nan"), float("inf")):
        with pytest.raises(ValueError, match="sample_rate must be finite"):
            cls(code, **{**kw, "sample_rate": bad})


@pytest.mark.parametrize(
    ("general", "view"),
    [(AsyncDsssReceiver, Ccsds415Receiver), (AsyncDsssPool, Ccsds415Pool)],
)
def test_given_only_a_code_the_general_class_is_the_415_one(
    code, general, view
):
    """Same state, byte for byte, with every argument left out. Rejects a
    pool whose ghost rule reads the chip rate argument, 0 there, instead of
    the rate its receivers took: its window is shorter, so its state is."""
    assert general(code).get_state() == view(code).get_state()


def test_the_pool_refuses_more_receivers_than_peaks(code):
    """1 to 16, one receiver a search peak: 16 builds, 17 and 0 raise the
    sentence that says so. Rejects the old message, which said only >= 1."""
    Ccsds415Pool(code, n_receivers=16, threads=1, frame=Ccsds415Frame())
    for n in (0, 17):
        with pytest.raises(ValueError, match="n_receivers must be 1 to 16"):
            Ccsds415Pool(code, n_receivers=n, threads=1, frame=Ccsds415Frame())


def test_the_chip_rate_is_the_formula_to_the_bit():
    """The Python face reads the C arithmetic: fc * 31 / 21216 as IEEE-754
    doubles give it. Rejects a binding that reimplements it, or C that
    rounds it another way."""
    for fc in CARRIERS:
        assert ccsds415_chip_rate(fc).hex() == (fc * 31.0 / 21216.0).hex()

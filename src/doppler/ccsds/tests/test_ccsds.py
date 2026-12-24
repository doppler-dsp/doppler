"""The Python face of CCSDS 131.0-B's published literals.

The marker lived on ``doppler.wfm`` until doppler#1220 — a standard's name
in the general namespace, beside ``PN`` and ``Gold``, backed by a CCSDS
translation unit compiled into the general ``wfm_core``. It moved here; the
surface check moved with it, out of ``wfm``'s ``test_api_surface.py``.

Every assertion below compares against the **standard**, never against a
second expansion of ``0x1ACFFC1D`` written out here. That is the whole
reason the marker is a call and not a constant: an MSB-first expansion
written out twice is a transcription that can disagree with itself, and a
test that spells it out agrees with a receiver that spells it out the same
wrong way.
"""

from __future__ import annotations

import numpy as np
import pytest

import doppler.ccsds as c


def test_all_is_exactly_the_published_surface() -> None:
    """The module carries the standards' DATA and nothing else.

    A guard rather than a tautology: `ccsds_tm`'s transforms — the outer
    code, the randomiser, the inner code — are reached by describing a CADU
    through `doppler.wfm.FrameDesc`, and this module growing a second door
    to them is exactly what docs/design/frame-description.md rules out. The
    415.1-B-1 point's chip rate, C/N0, scene and point records are its
    numbers, not a transform.
    """
    assert c.__all__ == [
        "asm_bits",
        "ccsds415_chip_rate",
        "ccsds415_cn0",
        "Ccsds415Scene",
        "ccsds415_scene",
        "Ccsds415Point",
        "ccsds415_point",
    ]


def test_ccsds415_scene_is_the_points_arithmetic() -> None:
    """Each field is the C function's, bit for bit, in its own place.

    The expected values are the definitions in ``dp_ccsds_415_scene()``'s
    order of operations (IEEE, fast math off), so a field returned in the
    wrong slot or a conversion that loses a bit fails, at both carriers.
    """
    fs, r_env = 11e6, 11.0  # DP_CCSDS_415_FS, DP_CCSDS_415_R_ENV_HZ_S
    for fc, spc, start_hz in ((2.2e9, 2.0, -13.75), (2.8e9, 4.0, 55.0)):
        s = c.ccsds415_scene(fc, spc, start_hz)
        assert isinstance(s, c.Ccsds415Scene)
        chip = c.ccsds415_chip_rate(fc)
        assert s.chip_rate == chip
        assert s.ratio == fs / (spc * chip)
        assert s.start_ppm == start_hz / fc * 1e6
        assert s.rate_ppm_s == r_env / fc * 1e6
        assert tuple(s) == (s.chip_rate, s.ratio, s.start_ppm, s.rate_ppm_s)
        # The capture rate moves the ratio and nothing else.
        t = c.ccsds415_scene(fc, spc, start_hz, sample_rate=10e6)
        assert tuple(t) == (s.chip_rate, 10e6 / (spc * chip), *tuple(s)[2:])


def test_ccsds415_point_is_the_points_numbers() -> None:
    """Each field is the header's number, in its own place.

    The constants are typed here, so a field returned in another's slot
    fails, ``code_len`` and ``frame_sym`` (1,023 and 1,000) among them, and
    so does a default that is not the header's.
    """
    names = [
        "carrier_freq_hz",
        "sample_rate",
        "chip_rate",
        "samples_per_chip",
        "symbol_rate",
        "doppler_uncertainty",
        "doppler_rate",
        "floor_esn0_db",
        "cn0_dbhz",
        "code_only_s",
        "code_len",
        "frame_sym",
        "code_only_sym",
        "carrier_lo_hz",
        "carrier_hi_hz",
    ]
    for args, fc, fs in (
        ((), 2.2e9, 11e6),
        ((2.8e9,), 2.8e9, 11e6),
        ((2.8e9, 10e6), 2.8e9, 10e6),
    ):
        p = c.ccsds415_point(*args)
        assert isinstance(p, c.Ccsds415Point)
        chip = c.ccsds415_scene(fc, 2.0, 0.0).chip_rate
        want = (
            *(fc, fs, chip, fs / chip, 3000.0, 1500.0, 11.0, 4.0),
            *(c.ccsds415_cn0(4.0), 275 / 3000.0),
            *(1023, 1000, 275, 2.2e9, 2.8e9),
        )
        assert tuple(p) == pytest.approx(want, rel=1e-15)
        assert tuple(getattr(p, n) for n in names) == tuple(p)


def test_asm_bits_is_the_marker() -> None:
    # 0x1ACFFC1D, first transmitted bit at the top of 0x1A (figure 9-1).
    # Compared as an integer rather than re-expanded bit by bit, so this is
    # a check against the standard and not against the code under test.
    b = np.asarray(c.asm_bits())
    assert b.dtype == np.uint8 and b.size == 32
    assert int("".join(map(str, b.tolist())), 2) == 0x1ACFFC1D


def test_asm_bits_returns_a_fresh_array_each_call() -> None:
    """Two calls do not share a buffer.

    `SyncFinder(asm_bits())` passes a temporary, and a caller that keeps one
    result while asking for another must not see it change underneath.
    """
    a, b = c.asm_bits(), c.asm_bits()
    assert a is not b
    assert np.array_equal(a, b)
    a[0] ^= 1
    assert not np.array_equal(a, b)


def test_marker_is_what_the_general_searcher_acquires_on() -> None:
    """The one composition that matters: this module supplies the pattern,
    `detection` supplies the search, and neither knows about the other's
    subject. `SyncFinder` is general — it takes a marker — and CCSDS
    reaches it from here.
    """
    from doppler.detection import SyncFinder

    marker = np.asarray(c.asm_bits())
    rng = np.random.default_rng(1220)
    stream = rng.integers(0, 2, 500, dtype=np.uint8)
    at = 173
    stream[at : at + marker.size] = marker

    hit = SyncFinder(marker).find(stream, max_errors=0)
    assert hit is not None
    assert hit.offset == at

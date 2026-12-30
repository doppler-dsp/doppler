"""A constructor that refuses an argument says what to give instead.

A NULL from a C create function becomes ``MemoryError`` unless the object's
manifest declares ``create_error``. For a bad argument that is the wrong
answer: it sends the caller looking for memory (doppler#4255).
"""

from __future__ import annotations

from typing import Any

import pytest

from doppler.acquire import CarrierAcquisition
from doppler.analyzer import Specan
from doppler.cvt import ADC
from doppler.measure import IMDMeasure, NPRMeasure, ToneMeasure
from doppler.resample import CIC
from doppler.spectral import FFT, FFT2D
from doppler.wfm import PN, Gold

#: Each class, arguments it refuses, and the advice its message has to give.
CASES: list[tuple[Any, dict[str, Any], str]] = [
    (ADC, {"bits": 0}, "bits must be 1 to 64"),
    (ADC, {"bits": 65}, "bits must be 1 to 64"),
    (ToneMeasure, {"n": 1}, "n must be at least 2"),
    (ToneMeasure, {"fs": 0.0}, "fs above 0"),
    (ToneMeasure, {"bits": 65}, "bits at most 64"),
    (ToneMeasure, {"full_scale": 0.0}, "full_scale above 0"),
    (NPRMeasure, {"n": 1}, "n must be at least 2"),
    (NPRMeasure, {"fs": -1.0}, "fs above 0"),
    (IMDMeasure, {"n": 1}, "n must be at least 2"),
    (IMDMeasure, {"fs": -1.0}, "fs above 0"),
    (CIC, {"R": 0}, "a power of two from 2 to 2048"),
    (CIC, {"R": 3}, "a power of two from 2 to 2048"),
    (CIC, {"R": 4096}, "a power of two from 2 to 2048"),
    (FFT, {"n": 0}, "n must be at least 1"),
    (FFT2D, {"ny": 0}, "ny and nx must each be at least 1"),
    (FFT2D, {"nx": 0}, "ny and nx must each be at least 1"),
    (PN, {}, "give length, 1 to 64"),
    (PN, {"length": 65}, "give length, 1 to 64"),
    (PN, {"length": 7, "seed": 0}, "Leave seed out"),
    (PN, {"length": 7, "seed": 128}, "Leave seed out"),
    (Gold, {"seed_b": 0}, "must each have a bit set"),
    (Gold, {"length": 65}, "length must be 1 to 64"),
    (Specan, {"fs": 0.0, "span": 1e3, "rbw": 10.0}, "fs must be above 0"),
    (Specan, {"fs": 1e6, "span": -1.0, "rbw": 10.0}, "at least 0"),
    (
        Specan,
        {"fs": 1e6, "span": 1e3, "rbw": 10.0, "navg": 0},
        "navg at least 1",
    ),
    (
        CarrierAcquisition,
        {"sample_rate_hz": 0.0, "symbol_rate_hz": 1.0},
        "must be above 0",
    ),
    (
        CarrierAcquisition,
        {"sample_rate_hz": 1e4, "symbol_rate_hz": 1e3, "pfa": 1.0},
        "between 0 and 1",
    ),
]


@pytest.mark.parametrize(
    ("cls", "kwargs", "advice"),
    CASES,
    ids=[
        f"{c.__name__}-{'-'.join(k)}-{i}" for i, (c, k, _) in enumerate(CASES)
    ],
)
def test_a_refused_argument_says_what_to_give(
    cls: Any, kwargs: dict[str, Any], advice: str
) -> None:
    with pytest.raises(ValueError) as refused:
        cls(**kwargs)
    assert str(refused.value).startswith(f"{cls.__name__}: ")
    assert advice in str(refused.value)


def test_the_examples_in_the_messages_work() -> None:
    """What a message tells the caller to write has to build."""
    assert PN(length=7).generate(127).sum() == 64
    assert Gold().generate(1023).size == 1023
    ToneMeasure(n=2, fs=1.0)
    CIC(R=2048)
    FFT(n=1)
    Specan(fs=1e6, span=0.0, rbw=0.0)

"""A refused receiver or pool says which argument is wrong, and what to give.

`AsyncDsssReceiver` and `AsyncDsssPool` answered every wrong setting with one
text that listed all the rules (#3275). Each rule has a sentence of its own
now. `WRONG` gives one argument at a time a value its rule refuses; the
arguments are read from the class's stub, so one that is added without a row
fails here. A rule without a sentence raises the class's general text, which
names no argument, and fails too.
"""

from __future__ import annotations

import ast
import re
import time
from pathlib import Path
from typing import Any

import numpy as np
import pytest

import doppler.dsss
from doppler.dsss import AsyncDsssPool, AsyncDsssReceiver
from doppler.wfm import FrameDesc, Gold, field_bits

CODE = np.asarray(Gold().generate(1023), np.uint8)
#: The CCSDS telemetry marker.
MARKER = "0x1ACFFC1D"
NAN, INF = float("nan"), float("inf")

#: A design both classes take.
GOOD: dict[str, Any] = {
    "chip_rate": 3.069e6,
    "symbol_rate": 2700.0,
    "sample_rate": 6.138e6,
    "doppler_uncertainty": 500.0,
    "frame": None,
}
#: One whose estimate costs too much at a tolerance of 0.02 dB (the guide's).
COSTLY = {
    "chip_rate": 3.2e6,
    "symbol_rate": 3000.0,
    "sample_rate": 10e6,
    "cn0_dbhz": 38.77,
    "doppler_uncertainty": 1500.0,
    "doppler_rate": 11.0,
}

#: A strong link whose pool holds 99 Hz/s: more than CCSDS 415 asks for.
FAST = {
    "chip_rate": 10e6,
    "symbol_rate": 8798.0,
    "sample_rate": 20e6,
    "cn0_dbhz": 40.3773,
}


def _frame(marker: str = "") -> FrameDesc:
    """A frame; with no marker there is nothing to find it by."""
    d = FrameDesc()
    if marker:
        d.add_field("sync", field_bits(marker))
    d.add_data("data", 24)
    d.build()
    return d


#: argument -> [(wrong value, the rest of the design, the other arguments the
#: rule joins it to, which its sentence has to name as well)].
WRONG: dict[str, list[tuple[Any, dict[str, Any], set[str]]]] = {
    "code": [(CODE[:0], {}, set()), (CODE[:1], {}, set())],
    "chip_rate": [(v, {}, set()) for v in (-1.0, NAN, INF)]
    + [
        (1e9, {}, {"sample_rate"}),
        (0.0, {"carrier_freq_hz": 0.0}, {"carrier_freq_hz"}),
    ],
    "symbol_rate": [
        (v, {}, set()) for v in (-1.0, 0.0, NAN, INF, 6000.0, 1e-6)
    ]
    + [(v, {}, {"cn0_dbhz"}) for v in (1.0, 50.0, 200.0)],
    "sample_rate": [(v, {}, set()) for v in (-1.0, NAN, INF)]
    + [(1.0, {}, {"chip_rate"})],
    "m": [(4, {}, set())],
    "cn0_dbhz": [
        (v, {}, set()) for v in (-500.0, 1.0, 12.0, 25.0, 5000.0, NAN, INF)
    ],
    "pfa": [(v, {}, set()) for v in (0.0, 1.0, NAN)],
    "pd": [(v, {}, set()) for v in (0.0, 1.0, NAN)],
    "doppler_uncertainty": [(v, {}, set()) for v in (-1.0, INF, 1e300)],
    "segments": [(v, {}, set()) for v in (0, 10**7)],
    "sps": [(v, {}, set()) for v in (0, 1)],
    "refine_max_error_db": [(0.02, COSTLY, set())],
    "refine_samples_per_symbol": [(0, {}, set())],
    "refine_n_fft": [(v, {}, set()) for v in (0, 65536, 1 << 20)],
    "refine_zero_pad": [(0, {}, set())],
    "carrier_freq_hz": [(v, {}, set()) for v in (-1.0, 1.0, INF)]
    + [(v, {"chip_rate": 0.0}, set()) for v in (-1.0, INF)],
    "fade_hold_s": [(v, {}, set()) for v in (-1.0, NAN, 1e300)]
    + [(0.0, {}, {"reacquire"})],
    "reacquire": [(True, {"fade_hold_s": 0.0}, {"fade_hold_s"})],
    "doppler_rate": [(v, {}, set()) for v in (-1.0, INF)],
    "refine": [(False, {}, {"frame", "doppler_rate"})],
    "max_errors": [
        (1, {}, {"target_errors", "conf", "frame"}),
        (1000, {"frame": _frame(MARKER)}, set()),
    ],
    "target_errors": [(5, {}, {"max_errors", "conf", "frame"})],
    "conf": [
        (0.5, {}, {"max_errors", "target_errors", "frame"}),
        (2.0, {"frame": _frame(MARKER)}, set()),
    ],
    "frame": [(_frame(), {}, set())],
    "n_receivers": [(v, {}, set()) for v in (0, 17)],
    "threads": [(-1, {}, set())],
}
#: Arguments no rule refuses a value of.
FREE = {
    "differential",
    "refine_design_margin_db",
    "refine_sequential",
    "refine_max_n_blocks",
}
#: As long as `Ccsds415Receiver`'s, or the BPSK rule's, which is older.
LONGEST = 240


def _arguments(cls: type) -> list[str]:
    """`cls`'s arguments, as its stub declares them."""
    stub = Path(doppler.dsss.__file__).with_name("dsss.pyi")
    for node in ast.parse(stub.read_text(encoding="utf-8")).body:
        if isinstance(node, ast.ClassDef) and node.name == cls.__name__:
            for f in node.body:
                if isinstance(f, ast.FunctionDef) and f.name == "__init__":
                    return [a.arg for a in f.args.args[1:]]
    raise AssertionError(f"{cls.__name__} has no __init__ in the stub")


def _build(cls: type, **kw: Any) -> Any:
    design = {**GOOD, **kw}
    if cls is AsyncDsssPool:
        design = {"n_receivers": 2, "threads": 1, **design}
    return cls(design.pop("code", CODE), **design)


def _sentence(cls: type, **kw: Any) -> str:
    start = time.perf_counter()
    with pytest.raises(ValueError) as e:
        _build(cls, **kw)
    took = time.perf_counter() - start
    print(f"{took * 1e3:7.1f} ms {len(str(e.value)):4d}  {e.value}")
    return str(e.value)


def _named(text: str, arguments: list[str]) -> set[str]:
    """The arguments a sentence names. `code` is an English word in most of
    them ("a code period"), so it counts where the sentence opens with it."""
    return {
        a
        for a in arguments
        if re.search(rf"^{a}\b" if a == "code" else rf"\b{a}\b", text)
    }


CLASSES = [AsyncDsssReceiver, AsyncDsssPool]
CASES = [
    pytest.param(
        cls, name, *row, id=f"{cls.__name__}-{name}-{np.size(row[0])}-{i}"
    )
    for cls in CLASSES
    for name in _arguments(cls)
    for i, row in enumerate(WRONG.get(name, []))
]


@pytest.mark.parametrize("cls", CLASSES)
def test_every_argument_has_a_row(cls):
    _build(cls)  # the design the rows change is a good one
    assert set(_arguments(cls)) <= WRONG.keys() | FREE


@pytest.mark.parametrize(("cls", "name", "value", "rest", "joined"), CASES)
def test_a_refusal_names_its_argument(cls, name, value, rest, joined):
    text = _sentence(cls, **{**rest, name: value})
    assert _named(text, _arguments(cls)) == {name} | joined, text
    assert len(text) <= LONGEST, text


def test_the_check_sees_a_text_that_lists_the_rules():
    """The failing case: what was raised for every cause before."""
    old = "refused: a finite chip_rate > 0, a finite symbol_rate > 0, m = 2"
    assert _named(old, _arguments(AsyncDsssReceiver)) == {
        "chip_rate",
        "symbol_rate",
        "m",
    }
    assert _named("AsyncDsssPool: refused", _arguments(AsyncDsssPool)) == set()


def test_a_pool_too_slow_for_its_own_doppler_rate_says_so():
    """Its doppler_rate is 11 Hz/s unless given: the caller gave only the
    symbol rate, which the sentence opens with."""
    text = _sentence(AsyncDsssPool, symbol_rate=500.0)
    assert text.startswith("symbol_rate is 500 "), text
    assert _named(text, _arguments(AsyncDsssPool)) == {
        "symbol_rate",
        "doppler_rate",
        "cn0_dbhz",
    }


@pytest.mark.parametrize("cls", CLASSES)
@pytest.mark.parametrize(
    ("name", "value", "rest", "number", "past"),
    [
        ("cn0_dbhz", -500.0, {}, r"([\d.]+) works", None),
        ("cn0_dbhz", 25.0, {}, r"([\d.]+) works", None),
        ("cn0_dbhz", 5000.0, {}, r"([\d.]+) works", None),
        ("cn0_dbhz", 1.0, {"symbol_rate": 2000.0}, r"([\d.]+) works", None),
        ("symbol_rate", 6000.0, {}, r"most ([\d.e+]+) with", 1.0),
        ("sample_rate", 1.0, {}, r"chip_rate of ([\d.e+]+)", -1.0),
        ("segments", 10**7, {}, r"at most (\d+)", 1),
        ("fade_hold_s", 1e300, {}, r"to ([\d.e+]+)", 1e7),
        ("n_receivers", 17, {}, r"1 to (\d+)", 1),
        ("refine_max_error_db", 0.02, COSTLY, r"over: ([\d.]+) does", None),
        ("refine_n_fft", 65536, {}, r"hand-over: (\d+) does", None),
        ("refine_n_fft", 1 << 20, {}, r"hand-over: (\d+) does", None),
        ("doppler_rate", 136.5, FAST, r"at most (\d+) Hz/s", 1.0),
        ("doppler_rate", 1e6, {"refine": True}, r"at most (\d+) Hz/s", 1.0),
    ],
)
def test_the_value_it_names_is_accepted(cls, name, value, rest, number, past):
    """Copied out of the sentence, it builds; a step past it does not."""
    if name == "doppler_rate" and cls is AsyncDsssReceiver:
        pytest.skip("a receiver with a fine estimate takes any rate")
    if name == "n_receivers" and cls is AsyncDsssReceiver:
        pytest.skip("the pool's argument")
    text = _sentence(cls, **{**rest, name: value})
    found = re.search(number, text)
    assert found, text
    good = type(value)(found[1])
    _build(cls, **{**rest, name: good})
    if past is not None:
        _sentence(cls, **{**rest, name: good + past})

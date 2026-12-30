"""A constructor that refuses an argument says what to give instead.

A NULL from a C create function becomes ``MemoryError`` unless the object's
manifest declares ``create_error``. For a bad argument that is the wrong
answer: it sends the caller looking for memory (doppler#4255).
"""

from __future__ import annotations

import ast
import importlib
import inspect
from pathlib import Path
from typing import Any

import numpy as np
import pytest

import doppler
from doppler.acquire import CarrierAcquisition
from doppler.analyzer import Specan
from doppler.cvt import ADC
from doppler.estimation import PolynomialPhaseEstimator
from doppler.filter import MovingAverage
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
    (ToneMeasure, {"n": 2**45}, "small enough to fit in memory"),
    (Specan, {"fs": 1e9, "span": 1e8, "rbw": 1e-6}, "takes more memory"),
    (CIC, {"R": 0}, "a power of two from 2 to 2048"),
    (CIC, {"R": 3}, "a power of two from 2 to 2048"),
    (CIC, {"R": 4096}, "a power of two from 2 to 2048"),
    (FFT, {"n": 0}, "n must be at least 1"),
    (MovingAverage, {"len": 65}, "len must be 1 to 64"),
    (PolynomialPhaseEstimator, {"max_len": 3}, "at least 4 samples"),
    (PolynomialPhaseEstimator, {"max_len": 2**45}, "small enough to fit"),
    (PolynomialPhaseEstimator, {"max_rate": -1.0}, "max_rate at least 0"),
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
    MovingAverage(len=64)
    PolynomialPhaseEstimator(max_len=4)
    FFT(n=1)
    Specan(fs=1e6, span=0.0, rbw=0.0)


#: A number given to each argument in turn: none, negative, and too large
#: for a register, a word length or a probability. Larger ones say nothing
#: more, and could ask for real memory.
BAD = (0, -1, 65)
_CODE_415 = Gold().generate(1023)
#: Arguments for the classes that the guessed ones do not build.
_RATES = {"code": _CODE_415, "source_rate": 4e6, "chip_rate": 1e6, "spc": 2}
GIVEN: dict[str, dict[str, Any]] = {
    # one channel: at a chip rate of 65 a wide band is thousands of them
    "Acquirer": {**_RATES, "doppler_uncertainty_hz": 0.0},
    "AsyncDsssPool": {"code": _CODE_415, "n_receivers": 1},
    "AsyncDsssReceiver": {"code": _CODE_415},
    "BpskReceiver": {"sample_rate_hz": 8.0, "symbol_rate_hz": 1.0},
    # a code, since equal samples take minutes to size at a high C/N0
    "BurstCapture": {
        "preamble": (1 - 2.0 * PN(length=7).generate(127)).astype(np.complex64)
    },
    "CoarseChannel": {
        **_RATES,
        "f_hz": 0.0,
        "reps": 4,
        "cn0_dbhz": 50.0,
        "pfa": 1e-3,
        "pd": 0.9,
    },
    "Ccsds415Pool": {"code": _CODE_415, "n_receivers": 1},
    "Ccsds415Receiver": {"code": _CODE_415},
    "ConvEncoder": {"poly": np.array([0o171, 0o133], np.uint32)},
    "Deinterleaver": {"rows": 2, "cols": 2},
    "Interleaver": {"rows": 2, "cols": 2},
    "KalmanStateFilter": {"bn": 0.01},
    "MatrixDFT": {"ly": 2, "lx": 2, "count_rows": 2, "count_cols": 2},
    "PN": {"length": 7},
    "Viterbi": {"poly": np.array([0o171, 0o133], np.uint32)},
}
#: The classes this does not try, each with the reason. It only shrinks: one
#: that builds from the guessed arguments has to come off.
_OBJECT = "it needs another object to build, which this does not make up"
_FILE = "it needs a file or a connection, and a refusal can be the system's"
NOT_TRIED: dict[str, str] = {
    "BurstDemod": _OBJECT,
    "Capture": _OBJECT,
    "DsssBurstReceiver": _OBJECT,
    "EventLog": _FILE,
    "FrameReader": _OBJECT,
    "Interrupt": "it takes over the process's signals",
    "MemoryCapture": _OBJECT,
    "PersistentBurstCapture": _FILE,
    "Publisher": _FILE,
    "Push": _FILE,
    "Replier": _FILE,
    "Requester": _FILE,
    "StreamSink": _FILE,
    "Writer": _FILE,
}


def _constructors() -> dict[str, tuple[Any, dict[str, str], set[str]]]:
    """Every public class with a number to give: its arguments' types, and
    the ones without a default. Read from the stubs, and from the signature
    of a class written in Python, which has none."""
    root = Path(doppler.__file__).parent
    out: dict[str, tuple[Any, dict[str, str], set[str]]] = {}
    for stub in sorted(root.rglob("*.pyi")):
        parts = stub.relative_to(root).parts[:-1]
        module = importlib.import_module(".".join(("doppler", *parts)))
        for node in ast.parse(stub.read_text(encoding="utf-8")).body:
            if not isinstance(node, ast.ClassDef):
                continue
            cls = getattr(module, node.name, None)
            for f in node.body:
                if not isinstance(f, ast.FunctionDef) or cls is None:
                    continue
                if f.name != "__init__":
                    continue
                args = f.args.args[1:]
                types = {
                    a.arg: ast.unparse(a.annotation) if a.annotation else ""
                    for a in args
                }
                needed = args[: len(args) - len(f.args.defaults)]
                if {"int", "float"} & set(types.values()):
                    out[node.name] = cls, types, {a.arg for a in needed}
        for name in getattr(module, "__all__", ()):
            cls = getattr(module, name)
            if (
                name in out
                or not inspect.isclass(cls)
                or not inspect.isfunction(cls.__init__)
            ):
                continue
            given = list(inspect.signature(cls).parameters.values())
            types = {a.name: str(a.annotation) for a in given}
            if {"int", "float"} & set(types.values()):
                bare = {a.name for a in given if a.default is a.empty}
                out[name] = cls, types, bare
    return out


CONSTRUCTORS = _constructors()


def _guess(name: str) -> dict[str, Any]:
    """The smallest arguments of the right types that a class insists on."""
    _, types, needed = CONSTRUCTORS[name]
    given = dict(GIVEN.get(name, {}))
    for arg in needed - given.keys():
        t = types[arg]
        if t == "int":
            given[arg] = 8
        elif t == "float":
            given[arg] = 1.0
        elif "Array" in t:
            dtype = next(
                (d for d in ("uint8", "float32", "complex64") if d in t),
                "float64",
            )
            given[arg] = np.ones(8, dtype)
    return given


def _refusals_without_a_reason(
    cls: Any, types: dict[str, str], given: dict[str, Any]
) -> list[str]:
    """The bad values that a class answers with ``MemoryError``."""
    found = []
    for arg, t in types.items():
        for bad in BAD if t in ("int", "float") else ():
            try:
                cls(**{**given, arg: bad})
            except MemoryError:
                found.append(f"{arg}={bad}")
            except (ArithmeticError, TypeError, ValueError):
                pass
    return found


@pytest.mark.parametrize("name", sorted(CONSTRUCTORS))
def test_no_refusal_is_a_memory_error(name: str) -> None:
    """Give the object's manifest a ``create_error_message`` (``jm error``)
    that says what to do."""
    cls, types, _ = CONSTRUCTORS[name]
    given = _guess(name)
    try:
        cls(**given)
    except (ArithmeticError, MemoryError, TypeError, ValueError) as e:
        assert name in NOT_TRIED, f"add {name} to GIVEN: {given} gives {e!r}"
        pytest.skip(NOT_TRIED[name])
    assert name not in NOT_TRIED, f"{name} can be tried: take it off"
    assert not _refusals_without_a_reason(cls, types, given)


def test_a_memory_error_is_seen() -> None:
    class Silent:
        def __init__(self, n: int = 1) -> None:
            if n < 0:
                raise MemoryError

    assert _refusals_without_a_reason(Silent, {"n": "int"}, {}) == ["n=-1"]

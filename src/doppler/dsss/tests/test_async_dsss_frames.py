"""The frames the async receiver and its pool read, through the binding.

What is a frame, where it starts and what a loss of signal does are the C
tests' (native/tests/async_dsss_receiver/test_adr_frames.c), and what a caller
may rely on is in both validation reports (`face()` in _frames.py). Here: the
receivers of a pool kept apart, the refusals, and every argument read back.
"""

from __future__ import annotations

import ast
from pathlib import Path

import numpy as np
import pytest

import doppler.dsss as dsss
from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    Ccsds415Pool,
    Ccsds415Receiver,
)
from doppler.dsss.tests._frames import CODE, FC, FRAME, SYMBOL, Got, sent
from doppler.wfm import Ccsds415Frame


def test_the_pool_reads_what_was_sent():
    pool = Ccsds415Pool(CODE, n_receivers=2, carrier_freq_hz=FC, threads=1)
    got = [Got(), Got()]
    x = sent().x
    for i in range(0, x.size, 65536):
        pool.push(x[i : i + 65536])
        for k in (0, 1):
            got[k].take(pool, k)
    k = max((0, 1), key=pool.good_frames)
    assert got[k].as_sent()
    assert pool.good_frames(k) == len(got[k].at)
    assert pool.fer(k).errors == pool.bad_frames(k)
    assert not pool.enough(k)
    assert (pool.good_frames(1 - k), len(got[1 - k].at)) == (0, 0)
    assert pool.frames(2).size == 0  # past the pool
    with pytest.raises(ValueError, match="no receiver of that number"):
        pool.frame_data(2, 0)


@pytest.mark.parametrize("cls", [Ccsds415Receiver, Ccsds415Pool])
def test_end_gives_out_the_last_frame(cls):
    s = sent()
    pool = cls is Ccsds415Pool
    one = {"n_receivers": 1} if pool else {}
    who = [0] if pool else []
    rx = cls(CODE, carrier_freq_hz=FC, **one)
    (rx.push if pool else rx.steps)(s.x)
    rx.end()
    (f,) = rx.frames(*who)
    assert np.array_equal(rx.frame_data(*who, 0), s.data[-1])
    assert abs(int(f["at"]) - s.at[-1]) < SYMBOL
    assert rx.fer(*who).errors == 0


def test_no_frame_reads_none_and_refuses_the_settings():
    rx = AsyncDsssReceiver(CODE, frame=None)
    rx.steps(sent().x[:65536])
    assert rx.frames().size == 0
    assert rx.max_errors == -1
    with pytest.raises(ValueError):
        rx.frame_data(0)
    for kw in ({"max_errors": 1}, {"target_errors": 9}, {"conf": 0.9}):
        for cls in (AsyncDsssReceiver, AsyncDsssPool):
            cls(CODE, frame=FRAME, **kw)
            with pytest.raises(ValueError, match="frame"):
                cls(CODE, frame=None, **kw)


@pytest.mark.parametrize(
    ("cls", "full"),
    [
        (AsyncDsssReceiver, AsyncDsssReceiver),
        (AsyncDsssPool, AsyncDsssPool),
        (Ccsds415Receiver, AsyncDsssReceiver),
        (Ccsds415Pool, AsyncDsssPool),
    ],
)
class TestTheCodeAlone:
    """`cls(code)`; `full` takes the settings the 415 classes fill in."""

    def test_one_wrong_bit_in_the_415_marker_unless_told(self, cls, full):
        assert cls(CODE).max_errors == 1
        told = full(CODE, frame=Ccsds415Frame(), max_errors=0)
        assert told.max_errors == 0

    def test_it_is_the_415_link(self, cls, full):
        """It is the 415 frame's receiver: the two take each other's state.
        One with no frame does not."""
        alone, told = cls(CODE), full(CODE, frame=Ccsds415Frame())
        told.set_state(alone.get_state())
        with pytest.raises(ValueError):
            full(CODE, frame=None).set_state(alone.get_state())


#: A value for every argument, none of them its default but m's, which is the
#: one order there is.
GIVEN = {
    "n_receivers": 2,
    "chip_rate": 3.069e6,
    "symbol_rate": 2700.0,
    "sample_rate": 9e6,
    "m": 2,
    "cn0_dbhz": 50.0,
    "pfa": 2e-3,
    "pd": 0.95,
    "doppler_uncertainty": 400.0,
    "segments": 5,
    "sps": 10,
    "differential": 1,
    "refine_max_error_db": 0.6,
    "refine_samples_per_symbol": 5,
    "refine_design_margin_db": 13.0,
    "refine_n_fft": 128,
    "refine_zero_pad": 4,
    "refine_sequential": True,
    "refine_max_n_blocks": 90000,
    "carrier_freq_hz": 2.3e9,
    "fade_hold_s": 0.4,
    "reacquire": False,
    "doppler_rate": 5.0,
    "threads": 2,
    "refine": False,
    "max_errors": 0,
    "target_errors": 50,
    "conf": 0.9,
}


def _arguments(cls) -> list[str]:
    """The constructor's names, from the stub, but for the two that are no
    number: the code and the frame."""
    stub = (
        Path(dsss.__file__).with_name("dsss.pyi").read_text(encoding="utf-8")
    )
    body = next(
        n
        for n in ast.parse(stub).body
        if isinstance(n, ast.ClassDef) and n.name == cls.__name__
    )
    init = next(
        n
        for n in body.body
        if isinstance(n, ast.FunctionDef) and n.name == "__init__"
    )
    names = [a.arg for a in init.args.args + init.args.kwonlyargs]
    return [n for n in names if n not in ("self", "code", "frame")]


@pytest.mark.parametrize("cls", [AsyncDsssReceiver, AsyncDsssPool])
def test_every_argument_reads_back(cls):
    names = _arguments(cls)
    assert set(names) <= set(GIVEN)
    given = {n: GIVEN[n] for n in names}
    rx = cls(CODE, frame=Ccsds415Frame(), **given)
    assert {n: getattr(rx, n) for n in names} == given
    plain = cls(CODE, frame=Ccsds415Frame())
    same = [n for n in names if getattr(plain, n) == given[n]]
    assert same == ["m"]

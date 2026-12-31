"""A steered call returns every sample its rate and control ask for (#2660).

`execute_ctrl()` allocated one place per input sample (`Resampler`: at least
65,536), so a control that lifts the rate above 1 lost the end of the block
with no error. The size call now takes the control.
"""

from __future__ import annotations

import numpy as np
import pytest

from doppler.ddc import DDC, Ddcr, MatchedDDC, MatchedDdcr
from doppler.resample import MatchedRateConverter, RateConverter, Resampler

N = 200_000

#: Class, what comes before the rate, the rate, the control, real input.
#: `rate` counts outputs an input; a Ddcr's control works behind its 2:1
#: halfband, so it counts half there.
CASES = [
    (RateConverter, (), 1.711, 0.0, False),
    (RateConverter, (), 0.3, 2.2, False),
    (RateConverter, (), 2.0, 2.0, False),
    (MatchedRateConverter, (), 1.711, 0.3, False),
    (DDC, (0.1,), 0.9, 0.3, False),
    (DDC, (0.1,), 2.0, 2.0, False),
    (MatchedDDC, (0.1,), 0.9, 0.3, False),
    (Ddcr, (0.1,), 0.49, 1.5, True),
    (MatchedDdcr, (0.1,), 0.49, 1.5, True),
]


def _input(real: bool, n: int = N) -> np.ndarray:
    x = np.random.default_rng(2660).uniform(-1, 1, 2 * n).astype(np.float32)
    return x[:n].copy() if real else x.view(np.complex64)


@pytest.mark.parametrize(("cls", "lead", "rate", "ctrl", "real"), CASES)
def test_one_control(cls, lead, rate, ctrl, real):
    x = _input(real)
    more = (0.0,) if lead else ()  # the down-converters' frequency control
    whole = cls(*lead, rate).execute_ctrl(x, ctrl, *more)
    owed = N * (rate + (ctrl / 2 if real else ctrl))
    assert abs(len(whole) - owed) <= 3
    for size in (777, 65_537):
        o = cls(*lead, rate)
        out = np.empty(o.execute_ctrl_max_out(size, ctrl), np.complex64)
        parts = [
            o.execute_ctrl(x[i : i + size], ctrl, *more, out=out).copy()
            for i in range(0, N, size)
        ]
        np.testing.assert_array_equal(np.concatenate(parts), whole)
    few = 3000
    o = cls(*lead, rate)
    assert o.execute_ctrl_push_max_out(ctrl) >= 1
    pushed = [
        np.array(o.execute_ctrl_push(v.item(), ctrl, *more)) for v in x[:few]
    ]
    start = cls(*lead, rate).execute_ctrl(x[:few], ctrl, *more)
    np.testing.assert_array_equal(np.concatenate(pushed), start)


@pytest.mark.parametrize(("cls", "lead", "rate", "ctrl", "real"), CASES)
def test_too_little_room_is_refused(cls, lead, rate, ctrl, real):
    """One place short raises and takes nothing: the next call, with the
    room asked for, gives what a fresh object gives."""
    x = _input(real, 5000)
    more = (0.0,) if lead else ()
    o = cls(*lead, rate)
    room = o.execute_ctrl_max_out(len(x), ctrl)
    with pytest.raises(ValueError, match="out"):
        o.execute_ctrl(x, ctrl, *more, out=np.empty(room - 1, np.complex64))
    y = o.execute_ctrl(x, ctrl, *more, out=np.empty(room, np.complex64))
    fresh = cls(*lead, rate).execute_ctrl(x, ctrl, *more)
    np.testing.assert_array_equal(y, fresh)


@pytest.mark.parametrize("name", ["execute_ctrl", "execute_ctrl_pair"])
def test_a_control_a_sample(name):
    x = _input(False)
    ctrl = np.linspace(-0.5, 2.0, N)
    r = Resampler(1.711)
    whole = getattr(r, name)(x, ctrl)
    assert r.consumed == N
    whole = whole if isinstance(whole, tuple) else (whole,)
    assert abs(len(whole[0]) - (N * 1.711 + ctrl.sum())) <= 2
    r, parts = Resampler(1.711), []
    for i in range(0, N, 777):
        y = getattr(r, name)(x[i : i + 777], ctrl[i : i + 777])
        parts.append(y if isinstance(y, tuple) else (y,))
    for got, want in zip(zip(*parts), whole):
        np.testing.assert_array_equal(np.concatenate(got), want)
    with pytest.raises(ValueError, match="at least as long"):
        getattr(r, name)(x, ctrl[:-1])


@pytest.mark.parametrize("name", ["execute_ctrl", "execute_ctrl_pair"])
def test_one_high_control_sizes_the_block(name):
    """The room is that of a block at its largest control, so an `out=` has
    to be that long, and what is allocated without one is given back."""
    n = 5000
    x = _input(False, n)
    ctrl = np.zeros(n)
    ctrl[n // 2] = 3.0
    r = Resampler(1.0)
    room = r.execute_ctrl_max_out(n, ctrl)
    assert room == r.execute_ctrl_max_out(n, np.full(n, 3.0)) == 4 * n
    y = getattr(r, name)(x, ctrl)
    y = y[0] if isinstance(y, tuple) else y
    want = Resampler(1.0).execute_ctrl(x, ctrl)
    assert r.consumed == n
    assert n <= len(y) == len(want) <= n + 4
    assert y.base is None
    r.reset()
    with pytest.raises(ValueError, match="out"):
        r.execute_ctrl(x, ctrl, out=np.empty(room - 1, np.complex64))
    got = r.execute_ctrl(x, ctrl, out=np.empty(room, np.complex64))
    np.testing.assert_array_equal(got, want)

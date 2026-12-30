"""Tests for doppler.resample.Resampler."""

import numpy as np
import pytest

from doppler.resample import (
    Resampler,
    _build_bank,
    _kaiser_num_taps,
    _num_phases_for_rejection,
)

# ------------------------------------------------------------------ #
# Helpers                                                              #
# ------------------------------------------------------------------ #


def _ones(n: int) -> np.ndarray:
    return np.ones(n, dtype=np.complex64)


def _ramp(n: int) -> np.ndarray:
    return (
        np.arange(n, dtype=np.float32) + 1j * -np.arange(n, dtype=np.float32)
    ).astype(np.complex64)


# ------------------------------------------------------------------ #
# Construction                                                         #
# ------------------------------------------------------------------ #


class TestConstruction:
    def test_default_properties(self):
        r = Resampler(1.0)
        assert r.rate == 1.0
        assert r.num_phases == 4096
        assert r.num_taps == 19

    def test_rate_stored(self):
        r = Resampler(0.5)
        assert r.rate == 0.5

    def test_rate_setter(self):
        r = Resampler(1.0)
        r.rate = 2.0
        assert r.rate == 2.0

    def test_kaiser_path_changes_properties(self):
        # Build a custom 80 dB bank and pass it explicitly.
        # 80 dB → num_phases >= 10^4 = 10000, round up to 16384
        num_phases = _num_phases_for_rejection(80.0)
        num_taps = _kaiser_num_taps(num_phases, 80.0, 0.4, 0.6)
        bank = _build_bank(num_phases, num_taps, 80.0, 0.4, 0.6)
        r = Resampler(1.0, bank=bank)
        assert r.num_phases == 16384
        assert r.num_taps > 19

    def test_custom_bank_path(self):
        bank = (
            np.random.default_rng(0)
            .standard_normal((256, 11))
            .astype(np.float32)
        )
        r = Resampler(1.0, bank=bank)
        assert r.num_phases == 256
        assert r.num_taps == 11

    def test_custom_bank_must_be_2d(self):
        with pytest.raises(ValueError, match="2-D"):
            Resampler(1.0, bank=np.ones(16, dtype=np.float32))

    def test_direct_construction(self):
        rs = Resampler(0.5)
        assert rs.rate == 0.5

    def test_default_rate_is_unity(self):
        # The default was 0.0, which built an all-zero resampler (#2640).
        r = Resampler()
        assert r.rate == 1.0
        assert np.any(r.execute(_ones(64)) != 0)

    @pytest.mark.parametrize("bad", [0.0, -1.0, float("nan"), float("inf")])
    def test_invalid_rate_refused(self, bad):
        with pytest.raises(ValueError, match="rate"):
            Resampler(bad)
        r = Resampler(0.5)
        with pytest.raises(ValueError, match="rate"):
            r.rate = bad
        assert r.rate == 0.5

    def test_non_power_of_two_bank_refused(self):
        # 48 arms: the branch select would read arms 48-63 past the bank.
        bank = np.ones((48, 4), dtype=np.float32)
        with pytest.raises(ValueError, match="power of two"):
            Resampler(0.37, bank=bank)

    @pytest.mark.parametrize("r0,r1", [(0.5, 2.0), (0.7, 1.0), (2.0, 0.5)])
    def test_rate_crossing_one_is_a_fresh_resampler(self, r0, r1):
        x = _ramp(300)
        r = Resampler(r0)
        r.execute(x)
        r.rate = r1
        np.testing.assert_array_equal(r.execute(x), Resampler(r1).execute(x))


# ------------------------------------------------------------------ #
# Unity-rate pass-through                                             #
# ------------------------------------------------------------------ #


class TestUnityRate:
    def test_output_count(self):
        r = Resampler(1.0)
        x = _ramp(64)
        y = r.execute(x)
        assert len(y) == 64

    def test_unity_is_a_one_arm_all_pass(self):
        """R == 1 filters through one pinned arm; it is not a copy.

        At unity the step is one whole period, which is 0 in a phase word,
        so the accumulator never advances and ONE arm is selected forever.
        Every sample still goes through that arm's filter -- there is no
        short-circuit -- so the invariant is a FLAT magnitude response with
        a constant group delay, not ``out == in``.  ``out == in`` is what
        the deleted memcpy used to provide, and what this test used to
        assert; test_resamp_core.c's R == 1 case is the C twin of this.
        """
        n = 4096
        k = np.arange(n)
        for f in (0.01, 0.05, 0.11, 0.2):
            r = Resampler(1.0)
            x = np.exp(2j * np.pi * f * k).astype(np.complex64)
            y = r.execute(x)
            # Settled portion only: skip the filter's fill.
            mag = np.abs(y[64:])
            assert abs(float(mag.mean()) - 1.0) < 0.02, (
                f"f={f}: mean |y| = {mag.mean():.4f}, expected ~1 (all-pass)"
            )
            # Flat in |H| means the envelope does not wobble either.
            assert float(mag.std()) < 0.02, (
                f"f={f}: |y| std {mag.std():.4f} -- not a flat response"
            )
        # A pure delay, and NOT a copy: the ramp comes out filtered.
        r = Resampler(1.0)
        x = _ramp(64)
        y = r.execute(x)
        assert not np.allclose(y.real, x.real, atol=1e-4), (
            "unity rate returned its input unchanged -- the memcpy "
            "short-circuit is back, and with it the untested filter path"
        )

    def test_output_dtype(self):
        r = Resampler(1.0)
        y = r.execute(_ones(16))
        assert y.dtype == np.complex64


# ------------------------------------------------------------------ #
# Decimation                                                           #
# ------------------------------------------------------------------ #


class TestDecimation:
    def test_2x_output_count(self):
        r = Resampler(0.5)
        y = r.execute(_ones(128))
        assert 56 <= len(y) <= 64

    def test_3x_output_count(self):
        r = Resampler(1.0 / 3.0)
        y = r.execute(_ones(120))
        assert 30 <= len(y) <= 40

    def test_dc_passes(self):
        r = Resampler(0.5)
        x = _ones(512)
        y = r.execute(x)
        # DC (all-ones) input → output magnitude near 1.0 after startup
        np.testing.assert_allclose(np.abs(y[10:]), 1.0, atol=0.05)


# ------------------------------------------------------------------ #
# Interpolation                                                        #
# ------------------------------------------------------------------ #


class TestInterpolation:
    def test_2x_output_count(self):
        r = Resampler(2.0)
        y = r.execute(_ones(64))
        assert 120 <= len(y) <= 132

    def test_3x_output_count(self):
        r = Resampler(3.0)
        y = r.execute(_ones(64))
        assert 176 <= len(y) <= 200


# ------------------------------------------------------------------ #
# State continuity                                                     #
# ------------------------------------------------------------------ #


class TestStateContinuity:
    def test_decimation_across_blocks(self):
        r_full = Resampler(0.5)
        r_blk = Resampler(0.5)
        x = _ones(256)

        y_full = r_full.execute(x)
        y1 = r_blk.execute(x[:128])
        y2 = r_blk.execute(x[128:])
        y_blk = np.concatenate([y1, y2])

        assert abs(len(y_full) - len(y_blk)) <= 1

    def test_reset_zeroes_state(self):
        r = Resampler(0.5)
        y1 = r.execute(_ones(128))
        r.reset()
        y2 = r.execute(_ones(128))
        np.testing.assert_allclose(np.abs(y1), np.abs(y2), atol=1e-5)

    def test_reset_preserves_rate(self):
        r = Resampler(0.5)
        r.reset()
        assert r.rate == 0.5

    def test_rate_change_between_blocks(self):
        r = Resampler(0.5)
        r.execute(_ones(64))
        r.rate = 2.0
        y2 = r.execute(_ones(64))
        assert len(y2) >= 120


# ------------------------------------------------------------------ #
# execute_ctrl                                                         #
# ------------------------------------------------------------------ #


class TestExecuteCtrl:
    def test_unity_rate_zero_ctrl_count(self):
        r = Resampler(1.0)
        x = _ones(64)
        ctrl = np.zeros(64, dtype=np.float64)
        y = r.execute_ctrl(x, ctrl)
        assert len(y) == 64

    def test_ctrl_too_short_raises(self):
        r = Resampler(1.0)
        x = _ones(64)
        ctrl = np.zeros(32, dtype=np.float64)
        with pytest.raises(ValueError):
            r.execute_ctrl(x, ctrl)

    def test_positive_ctrl_increases_output(self):
        r_base = Resampler(1.0)
        r_ctrl = Resampler(1.0)
        x = _ones(128)
        ctrl = np.full(128, 0.5, dtype=np.float64)
        y_base = r_base.execute(x)
        y_ctrl = r_ctrl.execute_ctrl(x, ctrl)
        assert len(y_ctrl) > len(y_base)

    def test_ctrl_accepts_float32(self):
        r = Resampler(1.0)
        x = _ones(64)
        ctrl = np.zeros(64, dtype=np.float32)
        y = r.execute_ctrl(x, ctrl)
        assert len(y) == 64

    def test_decimation_with_ctrl(self):
        r = Resampler(0.5)
        x = _ones(128)
        ctrl = np.zeros(128, dtype=np.float64)
        y = r.execute_ctrl(x, ctrl)
        assert 56 <= len(y) <= 64


class TestOutParam:
    def test_execute_out_writes_into_callers_buffer(self):
        r = Resampler(1.0)
        x = _ones(64)
        out = np.zeros(r.execute_max_out(len(x)), dtype=np.complex64)
        y = r.execute(x, out=out)
        assert np.shares_memory(y, out)

    def test_execute_out_undersized_raises(self):
        r = Resampler(1.0)
        with pytest.raises(ValueError):
            r.execute(_ones(64), out=np.zeros(1, dtype=np.complex64))

    def test_execute_ctrl_out_writes_into_callers_buffer(self):
        r = Resampler(1.0)
        x = _ones(64)
        ctrl = np.zeros(64, dtype=np.float64)
        out = np.zeros(
            max(r.execute_ctrl_max_out(), len(x)), dtype=np.complex64
        )
        y = r.execute_ctrl(x, ctrl, out=out)
        assert np.shares_memory(y, out)

    def test_execute_ctrl_out_undersized_raises(self):
        r = Resampler(1.0)
        x = _ones(64)
        ctrl = np.zeros(64, dtype=np.float64)
        with pytest.raises(ValueError):
            r.execute_ctrl(x, ctrl, out=np.zeros(1, dtype=np.complex64))

    def test_execute_max_out_after_destroy_raises(self):
        r = Resampler(1.0)
        r.destroy()
        with pytest.raises(RuntimeError, match="destroyed"):
            r.execute_max_out(1)

    def test_execute_ctrl_max_out_after_destroy_raises(self):
        r = Resampler(1.0)
        r.destroy()
        with pytest.raises(RuntimeError, match="destroyed"):
            r.execute_ctrl_max_out()

    def test_execute_x_unconvertible_raises(self):
        r = Resampler(1.0)
        with pytest.raises((TypeError, ValueError)):
            r.execute("not an array")

    def test_execute_out_unconvertible_raises(self):
        r = Resampler(1.0)
        with pytest.raises((TypeError, ValueError)):
            r.execute(_ones(64), out="not an array")

    def test_execute_ctrl_ctrl_unconvertible_raises(self):
        r = Resampler(1.0)
        with pytest.raises((TypeError, ValueError)):
            r.execute_ctrl(_ones(64), "not an array")

    def test_execute_ctrl_out_unconvertible_raises(self):
        r = Resampler(1.0)
        x = _ones(64)
        ctrl = np.zeros(64, dtype=np.float64)
        with pytest.raises((TypeError, ValueError)):
            r.execute_ctrl(x, ctrl, out="not an array")


# ------------------------------------------------------------------ #
# Context manager                                                      #
# ------------------------------------------------------------------ #


class TestContextManager:
    def test_with_block(self):
        with Resampler(1.0) as rs:
            x = _ones(16)
            y = rs.execute(x)
            assert len(y) == 16


def test_consumed_says_where_to_resume():
    """doppler#2643: at rate 2 a 50000-sample block owes ~100000 outputs,
    more than execute_ctrl()'s default buffer holds, and the call stops with
    input unread. ``consumed`` says how much it took; re-offering the rest
    gives exactly what one call with room for everything gives."""
    rng = np.random.default_rng(5)
    n = 50000
    x = (rng.standard_normal(n) + 1j * rng.standard_normal(n)).astype(
        np.complex64
    )

    whole = Resampler(rate=2.0)
    big = np.empty(2 * n + 4, dtype=np.complex64)
    ref = np.array(whole.execute_ctrl(x, np.zeros(n), out=big))
    assert whole.consumed == n

    r = Resampler(rate=2.0)
    parts, off = [], 0
    while off < n:
        parts.append(r.execute_ctrl(x[off:], np.zeros(n - off)))
        assert 0 < r.consumed <= n - off
        off += r.consumed
    assert len(parts) > 1  # the default buffer did stop early
    np.testing.assert_array_equal(np.concatenate(parts), ref)


@pytest.mark.parametrize("rate", [0.5, 0.91, 2.0])
def test_execute_delay_is_what_execute_delays(rate):
    """``execute_delay`` is the delay execute() applies, measured from a
    slow tone's phase: output k carries the input at k / rate - delay.
    Below unity execute() runs the decimator, so it is ``8.5 / rate``
    (17.0 at 0.5), not ``delay``'s 10.5, which is execute_ctrl()'s; at
    and above unity the two agree. Measured to 0.007 samples."""
    r = Resampler(rate=rate)
    f = 0.002
    x = np.exp(2j * np.pi * f * np.arange(40000)).astype(np.complex64)
    y = r.execute(x)
    k = np.arange(len(y))
    mid = slice(len(y) // 4, 3 * len(y) // 4)
    ph = np.angle(np.mean(y[mid] / np.exp(2j * np.pi * f * k[mid] / rate)))
    assert abs(-ph / (2 * np.pi * f) - r.execute_delay) < 0.02
    if rate >= 1.0:
        assert r.execute_delay == r.delay


@pytest.mark.parametrize("rate", [0.25, 0.3, 0.91, 1.0, 1.37, 2.0, 3.0])
def test_actual_rate_is_the_rate_cut_to_a_step(rate):
    """The step is cut down to a whole number: a smaller step is a lower
    rate decimating, where it is outputs per input, and a higher one
    interpolating, where it is inputs per output. A power of two loses
    nothing. It follows the rate, and it cannot be written."""
    r = Resampler(rate=rate)
    if rate in (0.25, 1.0, 2.0):
        assert r.actual_rate == rate
    elif rate < 1.0:
        assert 0 < rate - r.actual_rate < 1e-9
    else:
        assert 0 < r.actual_rate - rate < 1e-8
    r.rate = 0.7
    assert r.actual_rate == Resampler(rate=0.7).actual_rate
    with pytest.raises(AttributeError):
        r.actual_rate = 0.5


# -- the second bank and the paired call (#3423) ------------------------------

_P, _T, _N = 8, 5, 600
_I = np.arange(_P * _T)
_BANK = (0.5 + 0.25 * np.sin(0.7 * _I)).astype(np.float32).reshape(_P, _T)
_DBANK = (0.3 * np.cos(1.3 * _I)).astype(np.float32).reshape(_P, _T)
_X = (np.cos(0.21 * np.arange(_N)) + 1j * np.sin(0.13 * np.arange(_N))).astype(
    np.complex64
)
_CTRL = 3e-3 * np.sin(0.011 * np.arange(_N))


def test_the_pair_reads_the_second_bank_at_the_first_banks_arm() -> None:
    """y is execute_ctrl's; dy is the second bank read as the only bank.

    The arm a sample is read at depends on the rate and ctrl, never on the
    taps, so a Resampler built with the second bank as its only bank gives
    dy. Both match to a T-tap dot product's rounding, never to the byte:
    each side is one C body inlined at its own call site, and -O3 with
    fast math reassociates each copy's reduction in its own order.
    """
    y0 = Resampler(rate=0.73, bank=_BANK).execute_ctrl(_X, _CTRL)
    y, dy, arm = Resampler(
        rate=0.73, bank=_BANK, dbank=_DBANK
    ).execute_ctrl_pair(_X, _CTRL)
    yd = Resampler(rate=0.73, bank=_DBANK).execute_ctrl(_X, _CTRL)
    assert len(y) == len(dy) == len(arm) == len(y0) == len(yd) > 100
    assert arm.dtype == np.uint32
    assert int(arm.max()) < _P
    assert np.all(np.abs(y - y0) <= _bound(_BANK, arm))
    assert np.all(np.abs(dy - yd) <= _bound(_DBANK, arm))
    assert np.any(dy != 0)


def _bound(bank: np.ndarray, arm: np.ndarray) -> np.ndarray:
    """T * eps * sum|h[arm]| * max|x|: a T-tap dot product's rounding."""
    t = bank.shape[1]
    return (
        t
        * np.finfo(np.float32).eps
        * np.abs(bank).sum(axis=1)[arm]
        * np.abs(_X).max()
    )


def test_a_second_bank_over_the_built_in_bank() -> None:
    """Bank omitted: the dbank is read at the built-in 4096 x 19's arm."""
    big = (0.2 * np.cos(0.37 * np.arange(4096 * 19))).astype(np.float32)
    big = big.reshape(4096, 19)
    _, dy, arm = Resampler(rate=0.73, dbank=big).execute_ctrl_pair(_X, _CTRL)
    yd = Resampler(rate=0.73, bank=big).execute_ctrl(_X, _CTRL)
    assert len(dy) == len(yd) > 100
    assert np.any(dy != 0)
    assert np.all(np.abs(dy - yd) <= _bound(big, arm))


def test_no_second_bank_reads_as_zero() -> None:
    y, dy, _arm = Resampler(rate=0.73, bank=_BANK).execute_ctrl_pair(_X, _CTRL)
    assert len(dy) == len(y) > 100
    assert not np.any(dy)


@pytest.mark.parametrize(
    ("bank", "dbank"),
    [
        (_BANK, _DBANK[:, :-1]),  # fewer taps
        (_BANK, _DBANK[: _P // 2]),  # fewer arms
        (None, _DBANK),  # not the built-in bank's 4096 x 19
    ],
)
def test_a_second_bank_of_another_shape_is_refused(bank, dbank) -> None:
    kw = {} if bank is None else {"bank": bank}
    with pytest.raises(ValueError, match="a dbank of the bank's shape"):
        Resampler(rate=0.73, dbank=np.ascontiguousarray(dbank), **kw)


def test_the_pair_refuses_a_short_ctrl() -> None:
    r = Resampler(rate=0.73, bank=_BANK, dbank=_DBANK)
    with pytest.raises(ValueError, match="ctrl must be at least as long"):
        r.execute_ctrl_pair(_X, _CTRL[:-1])


class TestLongBlock:
    @pytest.mark.parametrize("rate", [0.1, 0.9, 1.0, 1.711, 2.0, 4.0])
    def test_a_block_of_any_length_returns_everything(self, rate):
        # 300,001 samples whole, and in blocks around the 65,536 the output
        # buffer was once sized for: at 1.711 the whole block and the blocks
        # of 65,536 lost the end of their output (#2660).
        rng = np.random.default_rng(1)
        x = rng.standard_normal(600_002, np.float32).view(np.complex64)

        def in_blocks(n):
            r, y = Resampler(rate), []
            for i in range(0, len(x), n):
                y.append(r.execute(x[i : i + n]))
                assert r.consumed == len(x[i : i + n])
            return np.concatenate(y)

        small = in_blocks(777)
        assert len(small) >= int(len(x) * rate) - 1
        for n in (4096, 65536, len(x)):
            np.testing.assert_array_equal(in_blocks(n), small)

    @pytest.mark.parametrize("rate", [0.1, 0.9, 1.0, 1.711, 2.0])
    def test_one_out_buffer_serves_every_block(self, rate):
        x = _ones(1001)
        r, ref = Resampler(rate), Resampler(rate)
        out = np.zeros(r.execute_max_out(len(x)), dtype=np.complex64)
        for n in (1001, 1, 0, 7, 1000, 1001, 1001):
            y = r.execute(x[:n], out=out)
            assert r.consumed == n
            np.testing.assert_array_equal(y, ref.execute(x[:n]))

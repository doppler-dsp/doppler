"""Tests for the C-backed doppler.resample.RateConverter class."""

import contextlib
import math

import numpy as np
import pytest

from doppler.resample import (
    CIC,
    MatchedRateConverter,
    RateConverter,
    rate_convert,
)
from doppler.wfm import rrc_h


def _dc(n: int) -> np.ndarray:
    return np.ones(n, dtype=np.complex64)


def _csin(n: int, freq: float = 0.0) -> np.ndarray:
    t = np.arange(n, dtype=np.float64)
    return np.exp(1j * 2 * math.pi * freq * t).astype(np.complex64)


# ------------------------------------------------------------------ #
# Construction / teardown                                             #
# ------------------------------------------------------------------ #


def test_create_valid():
    rc = RateConverter(0.5)
    assert rc is not None


def test_invalid_rate_raises():
    with pytest.raises((ValueError, MemoryError)):
        RateConverter(0.0)
    with pytest.raises((ValueError, MemoryError)):
        RateConverter(-1.0)
    with pytest.raises(ValueError):
        RateConverter(float("nan"))


@pytest.mark.parametrize("bad", [0.0, -2.0, float("nan"), float("inf")])
def test_refused_rate_set_leaves_the_converter_unchanged(bad):
    """A refused ``rate`` leaves the stream untouched (#2640).

    NaN used to reach the planner and build a cascade at an undefined rate,
    and a failed rebuild left a zero-stage converter that returned nothing
    forever. The C setter now refuses and changes nothing; the binding does
    not raise yet (the property declares no ``error``: a jm view gap, see
    objects/RateConverter.toml), so the assignment may raise or be ignored,
    and either way the converter must be as it was.
    """
    x = (np.exp(2j * np.pi * 0.01 * np.arange(512))).astype(np.complex64)
    a, b = RateConverter(0.3, compensate=1), RateConverter(0.3, compensate=1)
    a.execute(x)
    b.execute(x)
    stages = a.stages
    with contextlib.suppress(ValueError):
        a.rate = bad
    assert a.rate == 0.3 and a.stages == stages
    np.testing.assert_array_equal(a.execute(x), b.execute(x))


def test_destroy():
    rc = RateConverter(0.5)
    rc.destroy()
    with pytest.raises(RuntimeError, match="destroyed"):
        rc.execute(_dc(4))


def test_context_manager():
    with RateConverter(0.5) as rc:
        y = rc.execute(_dc(64))
    assert len(y) == 32


# ------------------------------------------------------------------ #
# Stage selection                                                     #
# ------------------------------------------------------------------ #


def test_stages_interpolation():
    rc = RateConverter(2.0)
    assert len(rc.stages) == 1
    assert rc.stages[0].startswith("Resampler")


def test_stages_halfband_x1():
    rc = RateConverter(0.5)
    assert rc.stages == ["HalfbandDecimator"]


def test_stages_halfband_x2():
    rc = RateConverter(0.25)
    assert rc.stages == ["HalfbandDecimator", "HalfbandDecimator"]


def test_stages_cic():
    rc = RateConverter(0.125)
    assert rc.stages == ["CIC(8)"]


def test_stages_cic_comp():
    rc = RateConverter(0.125, compensate=1)
    assert rc.stages == ["CIC(8)+FIR"]


def test_stages_cic_resampler():
    rc = RateConverter(1.0 / 12.0)
    assert len(rc.stages) == 2
    assert rc.stages[0].startswith("CIC")
    assert rc.stages[1].startswith("Resampler")


def test_stages_small_non_integer():
    rc = RateConverter(1.0 / 3.0)
    assert len(rc.stages) == 1
    assert rc.stages[0].startswith("Resampler")


# ------------------------------------------------------------------ #
# Output length                                                       #
# ------------------------------------------------------------------ #


def test_execute_output_length_hb():
    rc = RateConverter(0.5)
    assert len(rc.execute(_dc(1024))) == 512


def test_execute_output_length_cic():
    rc = RateConverter(0.125)
    assert len(rc.execute(_dc(1024))) == 128


def test_execute_dtype():
    rc = RateConverter(0.5)
    y = rc.execute(_dc(64))
    assert y.dtype == np.complex64


# ------------------------------------------------------------------ #
# Properties                                                          #
# ------------------------------------------------------------------ #


def test_rate_readable():
    rc = RateConverter(0.25)
    assert rc.rate == pytest.approx(0.25)


def test_rate_set_rebuilds_cascade():
    rc = RateConverter(0.5)
    assert rc.stages == ["HalfbandDecimator"]
    rc.rate = 0.125
    assert rc.stages == ["CIC(8)"]
    assert len(rc.execute(_dc(1024))) == 128


# ------------------------------------------------------------------ #
# Reset                                                               #
# ------------------------------------------------------------------ #


def test_reset_reproducible():
    rc = RateConverter(0.5)
    x = _csin(64, freq=0.05)
    y1 = rc.execute(x)
    rc.reset()
    y2 = rc.execute(x)
    np.testing.assert_array_equal(y1, y2)


# ------------------------------------------------------------------ #
# Functional wrapper                                                  #
# ------------------------------------------------------------------ #


def test_rate_convert_returns_array_and_rc():
    y, rc = rate_convert(_dc(256), 0.5)
    assert isinstance(y, np.ndarray)
    assert isinstance(rc, RateConverter)
    assert len(y) == 128


def test_rate_convert_reuses_rc():
    _, rc1 = rate_convert(_dc(64), 0.5)
    _, rc2 = rate_convert(_dc(64), 0.5, rc1)
    assert rc2 is rc1


# ------------------------------------------------------------------ #
# Signal quality                                                      #
# ------------------------------------------------------------------ #


@pytest.mark.parametrize("rate", [0.5, 0.25, 0.125, 0.0625, 0.1, 2.0])
def test_dc_gain(rate):
    rc = RateConverter(rate)
    n_in = 4096 if rate <= 1.0 else 256
    y = rc.execute(_dc(n_in))
    settled = y[max(1, len(y) // 10) :]
    amp = float(np.mean(np.abs(settled)))
    assert 0.5 < amp < 2.0, f"rate={rate}: DC amplitude {amp:.3f}"


def test_alias_rejection_cic():
    rc = RateConverter(0.125)
    n = 8192
    x = _csin(n, freq=0.45)
    y = rc.execute(x)
    settled = y[len(y) // 4 :]
    in_power = float(np.mean(np.abs(_csin(len(settled), freq=0.45)) ** 2))
    out_power = float(np.mean(np.abs(settled) ** 2))
    rejection_db = 10 * math.log10(in_power / (out_power + 1e-30))
    assert rejection_db >= 20.0, f"alias rejection {rejection_db:.1f} dB"


def test_compensate_reduces_passband_droop():
    rate = 0.0625
    rc_plain = RateConverter(rate, compensate=0)
    rc_comp = RateConverter(rate, compensate=1)
    n = 8192
    f_in = 0.1 * rate
    x = _csin(n, freq=f_in)
    y_plain = rc_plain.execute(x)
    y_comp = rc_comp.execute(x)
    skip = len(y_plain) // 4
    amp_plain = float(np.mean(np.abs(y_plain[skip:])))
    amp_comp = float(np.mean(np.abs(y_comp[skip:])))
    assert abs(amp_comp - 1.0) <= abs(amp_plain - 1.0) + 0.02, (
        f"compensate=1 not flatter: plain={amp_plain:.4f} comp={amp_comp:.4f}"
    )


def test_rateconverter_state_roundtrip_resume():
    """Serializable (elastic) face: serialize the cascade mid-stream, restore
    into a fresh RateConverter at the same rate, and resume — the continuation
    matches an uninterrupted run bit-for-bit; a wrong-size or clobbered blob is
    rejected."""
    rng = np.random.default_rng(11)
    x = (rng.standard_normal(3000) + 1j * rng.standard_normal(3000)).astype(
        np.complex64
    )
    cut = 1100

    ref = RateConverter(0.5)
    ref.execute(x[:cut])
    tail = np.array(ref.execute(x[cut:]))  # copy: execute returns a view

    a = RateConverter(0.5)
    a.execute(x[:cut])
    blob = a.get_state()
    assert isinstance(blob, bytes) and len(blob) == a.state_bytes()

    b = RateConverter(0.5)
    b.set_state(blob)
    assert np.array_equal(np.array(b.execute(x[cut:])), tail)

    with pytest.raises(ValueError):
        b.set_state(blob[:-1])
    with pytest.raises(ValueError):
        b.set_state(bytes([blob[0] ^ 0xFF]) + blob[1:])


@pytest.mark.parametrize(
    ("src_rate", "dst_rate"),
    [(1 / 64, 1 / 128), (1 / 128, 1 / 64), (1 / 32, 1 / 64)],
)
def test_cross_rate_blob_is_refused(src_rate, dst_rate):
    """The rate is a reject key (doppler#2642): these pairs build chains of
    the same blob size that differ only in the CIC's R, and a CIC sub-blob
    restores its R, so an accepted blob ran the source's chain behind the
    target's reported rate. Refused, the target is unchanged and still
    produces what a fresh converter at its own rate does."""
    src, dst = RateConverter(src_rate), RateConverter(dst_rate)
    blob = src.get_state()
    assert len(blob) == dst.state_bytes()  # the size alone cannot tell
    before = dst.get_state()
    with pytest.raises(ValueError):
        dst.set_state(blob)
    assert dst.get_state() == before
    assert dst.rate == dst_rate
    x = np.ones(4096, dtype=np.complex64)
    fresh = RateConverter(dst_rate)
    assert len(dst.execute(x)) == len(fresh.execute(x))
    RateConverter(src_rate).set_state(blob)  # control: its own rate takes it


def test_execute_out_writes_into_callers_buffer():
    rc = RateConverter(0.5)
    x = _dc(256)
    out = np.zeros(rc.execute_max_out(len(x)), dtype=np.complex64)
    y = rc.execute(x, out=out)
    assert np.shares_memory(y, out)
    assert len(y) == 128


def test_execute_out_undersized_raises():
    rc = RateConverter(0.5)
    with pytest.raises(ValueError):
        rc.execute(_dc(256), out=np.zeros(1, dtype=np.complex64))


def test_execute_out_unconvertible_raises():
    rc = RateConverter(0.5)
    with pytest.raises((TypeError, ValueError)):
        rc.execute(_dc(256), out="not an array")


def test_execute_max_out_after_destroy_raises():
    rc = RateConverter(0.5)
    rc.destroy()
    with pytest.raises(RuntimeError, match="destroyed"):
        rc.execute_max_out(1)


def test_execute_returned_view_survives_rate_change():
    # gh-219: set_rate must retire, not free, the execute buffer -- a
    # previously returned view must stay valid (not silently corrupted by
    # a reused allocation) after a rate change invalidates the buffer.
    rc = RateConverter(0.5)
    y1 = rc.execute(_dc(64))  # view into the (about-to-be-invalidated) buffer
    snapshot = np.array(y1)  # copy for comparison, taken while still valid
    rc.rate = 0.25
    # allocator pressure: if the old buffer were freed (not retired), one of
    # these allocations is likely to reuse that memory and corrupt y1.
    junk = [bytearray(256) for _ in range(64)]
    y2 = rc.execute(_dc(64))
    del junk
    assert np.array_equal(y1, snapshot)
    assert len(y2) == 16


# ------------------------------------------------------------------ #
# Matched-filter terminal bank (pulse=)                               #
# ------------------------------------------------------------------ #

_MF_BETA = 0.35
_MF_SPAN = 8
_MF_NSYM = 500


def _rrc_bpsk(sps: float, phi: float, seed: int = 7) -> tuple:
    """RRC-shaped BPSK plus the symbols that made it.

    Amplitude stays well inside ``cic_core``'s Q15 full scale: a CIC stage
    quantizes at its boundary, so overdriving it clips and every measured
    EVM collapses for reasons that have nothing to do with the filter.
    """
    syms = np.where(
        np.random.default_rng(seed).integers(0, 2, _MF_NSYM) > 0, 1.0, -1.0
    )
    n = int(_MF_NSYM * sps) + 64
    idx = np.arange(n, dtype=np.float64)
    x = np.zeros(n, dtype=np.float64)
    for k, a in enumerate(syms):
        t = (idx - (k + _MF_SPAN) * sps) / sps - phi
        near = np.abs(t) <= _MF_SPAN
        x[near] += a * rrc_h(t[near], _MF_BETA)
    return (0.25 * x).astype(np.complex64), syms


def _best_evm_db(y: np.ndarray, syms: np.ndarray) -> float:
    """Min EVM over strobe alignment.

    Open loop the cascade's strobe phase is arbitrary, so minimising over
    alignment isolates the matched filter from the timing loop that does not
    exist yet (that is Layer 2's job, ``track.RateSync``).
    """
    best = np.inf
    ref = syms[40 : _MF_NSYM - 40]
    for par in (0, 1):
        for lag in range(140):
            idx = lag + par + 2 * np.arange(40, _MF_NSYM - 40)
            if idx[-1] >= len(y):
                break
            got = y[idx]
            g = float(np.dot(ref, got.real) / len(ref))
            if g == 0.0:
                continue
            err = got - g * ref
            best = min(
                best,
                float(np.linalg.norm(err) / (abs(g) * math.sqrt(len(ref)))),
            )
    return 20 * math.log10(best)


def _sweep_evm_db(sps: float, compensate: int) -> float:
    return min(
        _best_evm_db(
            MatchedRateConverter(
                rate=2 / sps,
                compensate=compensate,
                pulse="rrc",
                beta=_MF_BETA,
                span=_MF_SPAN,
                pulse_sps=2.0,
            ).execute(x),
            syms,
        )
        for x, syms in (_rrc_bpsk(sps, j / 8.0) for j in range(8))
    )


def test_pulse_forces_a_steerable_terminal_stage():
    # The plain planner drops the fractional stage when the integer stages
    # already land the rate -- leaving nothing for a timing loop to steer.
    assert RateConverter(rate=2 / 64).stages == ["CIC(32)"]
    assert MatchedRateConverter(rate=2 / 64, pulse="rrc").stages == [
        "CIC(32)",
        "Resampler(1,rrc)",
    ]
    # ...and the label names the pulse, so the matched filter is visibly IN
    # the cascade rather than a stage still to be appended.
    for sps in (4, 8, 16, 17.333333333, 64, 256):
        assert (
            MatchedRateConverter(rate=2 / sps, pulse="rrc")
            .stages[-1]
            .endswith(",rrc)")
        )
    assert (
        MatchedRateConverter(rate=2 / 17.3, pulse="iandd")
        .stages[-1]
        .endswith(",iandd)")
    )


@pytest.mark.parametrize("pulse", ["sinc", "RRC", ""])
def test_unknown_pulse_raises(pulse):
    with pytest.raises(ValueError, match="pulse must be"):
        MatchedRateConverter(rate=0.5, pulse=pulse)


@pytest.mark.parametrize(
    "kw",
    [
        {"beta": 2.0},
        {"beta": -0.1},
        {"span": 0},
        {"pulse_sps": 0.0},
        {"num_phases": 1000},  # not a power of two
        {"num_phases": 1},
    ],
)
def test_invalid_matched_params_are_rejected(kw):
    """Every out-of-range parameter is refused with the parent's ValueError.

    A flavor's constructor has strictly MORE parameters than its parent's, so
    strictly more ways to fail on a bad argument — and it now reports them the
    same way. Until jm 0.33.13 a view inherited none of its parent's
    ``create_error`` translation and these surfaced as a blanket MemoryError
    (doppler-filed, jm gh-580).
    """
    with pytest.raises(ValueError):
        MatchedRateConverter(rate=0.5, pulse="rrc", **kw)


def test_plain_ctor_still_translates_its_errors():
    """The parent keeps its create_error, so the gap is the flavor's only."""
    with pytest.raises(ValueError):
        RateConverter(rate=-1.0)


def test_droop_compensation_folds_into_the_bank():
    # No extra stage, and no "+FIR" on the CIC label: the compensator is a
    # per-arm convolution on the terminal bank's own tap grid.
    off = MatchedRateConverter(
        rate=2 / 17.333333333, pulse="rrc", compensate=0
    )
    on = MatchedRateConverter(rate=2 / 17.333333333, pulse="rrc", compensate=1)
    assert len(on.stages) == len(off.stages)
    assert "FIR" not in on.stages[0]
    # And it is worth ~28 dB on a CIC cascade -- not a refinement.
    assert _sweep_evm_db(17.333333333, 1) < -45.0
    assert (
        _sweep_evm_db(17.333333333, 1) < _sweep_evm_db(17.333333333, 0) - 20.0
    )


def test_matched_cascade_recovers_symbols_at_arbitrary_rate():
    # sps is not an integer and not a ratio of small integers: the cascade
    # decimates by 8 in the CIC and takes the 0.923 remainder on the bank.
    assert _sweep_evm_db(17.333333333, 1) < -45.0
    # A halfband cascade has no quantizing stage, so it shows what the bank
    # itself is worth.
    assert _sweep_evm_db(4.0, 0) < -55.0


def test_bank_is_sized_by_the_post_decimation_rate():
    # Matched-filtering at the INPUT rate would cost taps proportional to the
    # input samples per symbol (thousands at sps=256, tens of MB of bank).
    # Sized by the terminal stage's rate it is constant in the input rate.
    # compensate=0 on both so the comparison isolates the sizing: the droop
    # fold adds its taps only on a plan that HAS a CIC (2/256 does, 2/4 does
    # not), which would otherwise show up as a difference here.
    arms4, n4 = MatchedRateConverter(
        rate=2 / 4, pulse="rrc", compensate=0
    ).bank_shape
    arms256, n256 = MatchedRateConverter(
        rate=2 / 256, pulse="rrc", compensate=0
    ).bank_shape
    assert (arms4, n4) == (arms256, n256) == (1024, n256)
    assert n256 < 4 * _MF_SPAN * 2 + 8
    # The fold costs a handful of taps per arm and no extra stage.
    folded = MatchedRateConverter(rate=2 / 256, pulse="rrc").bank_shape[1]
    assert n256 < folded < n256 + 16
    # The rectangle is one symbol wide whatever span says -- smaller still.
    assert (
        MatchedRateConverter(
            rate=2 / 256, pulse="iandd", compensate=0
        ).bank_shape[1]
        < n256
    )
    # An integer-only cascade has no bank at all.
    assert RateConverter(rate=2 / 64).bank_shape == []


@pytest.mark.parametrize("sps", [4.0, 17.333333333, 64.0])
def test_execute_ctrl_push_matches_block_and_execute(sps):
    # The per-input streaming form is the only one a closed loop can use (it
    # computes each correction FROM the outputs already emitted), so it has to
    # agree with the block form -- otherwise open and closed loop would be
    # running different filters.
    x, _ = _rrc_bpsk(sps, 0.3)
    kw = {"rate": 2 / sps, "compensate": 1, "pulse": "rrc"}
    block = np.array(MatchedRateConverter(**kw).execute_ctrl(x, 0.0))
    rc = MatchedRateConverter(**kw)
    push = np.concatenate(
        [rc.execute_ctrl_push(complex(v), 0.0) for v in x]
        + [np.empty(0, np.complex64)]
    )
    assert np.array_equal(block, push)
    # execute() on a matched cascade must be the SAME algorithm: the pulse
    # bank is laid out for the unified accumulator, while resamp's decimating
    # path is transposed-form and indexes arms the other way.
    assert np.array_equal(
        block, np.array(MatchedRateConverter(**kw).execute(x))
    )


def test_plain_execute_ctrl_push_matches_the_block_form():
    """The push form on the BASE class, not just the matched view.

    `test_execute_ctrl_push_matches_block_and_execute` above exercises
    `MatchedRateConverter`, which is a jm *view* -- a separate Python class
    bound in its own `_ext_matchedrateconverter.c`. So the plain
    `RateConverter`'s push binding had no test at all, and the patch-coverage
    gate reported that fragment at 0% the first time the two faces were
    measured apart. A view sharing an algorithm does not share a binding.
    """
    x = (np.arange(40, dtype=np.float32) + 1).astype(np.complex64)
    kw = {"rate": 0.8, "compensate": 0}

    block = np.array(RateConverter(**kw).execute_ctrl(x, 0.0))
    rc = RateConverter(**kw)
    push = np.concatenate(
        [rc.execute_ctrl_push(complex(v), 0.0) for v in x]
        + [np.empty(0, np.complex64)]
    )
    assert np.array_equal(block, push)


def test_plain_execute_ctrl_push_honours_out():
    """The `out=` keyword the stub publishes must be one the binding accepts.

    This is the shape `kwarg-parity-check` guards: the regenerated binding
    grew `out=` to match a stub that already advertised it. An `out=` nobody
    calls is an `out=` nobody has proved writes anything.
    """
    rc = RateConverter(rate=0.8, compensate=0)
    cap = rc.execute_ctrl_push_max_out(0.0)
    assert cap > 0, "the push form has no input block to size from"

    buf = np.zeros(cap, dtype=np.complex64)
    ref = RateConverter(rate=0.8, compensate=0)
    x = (np.arange(20, dtype=np.float32) + 1).astype(np.complex64)
    for v in x:
        got = rc.execute_ctrl_push(complex(v), 0.0, out=buf)
        want = ref.execute_ctrl_push(complex(v), 0.0)
        assert np.array_equal(got, want)
        # The returned view must be backed by the caller's buffer, or `out=`
        # allocated behind the caller's back and the keyword bought nothing.
        if got.size:
            assert np.array_equal(buf[: got.size], want)


def test_plain_push_rejects_a_bad_out_buffer():
    """The three refusals the `out=` path owes a caller.

    Each is a separate branch in the binding and none had a test: the base
    class's push form was never called at all (see
    test_plain_execute_ctrl_push_matches_the_block_form), so its error paths
    were unreached along with everything else.
    """
    rc = RateConverter(rate=2.3, compensate=0)  # more than 1 an input
    need = rc.execute_ctrl_push_max_out(0.0)

    # Not an ndarray at all.
    with pytest.raises(TypeError, match="writable, C-contiguous"):
        rc.execute_ctrl_push(1 + 0j, 0.0, out=[0] * need)

    # Right shape, wrong dtype — the marshal would write into a temp copy
    # rather than the caller's buffer, which is silently not `out=`.
    with pytest.raises(TypeError, match="writable, C-contiguous"):
        rc.execute_ctrl_push(1 + 0j, 0.0, out=np.zeros(need, np.complex128))

    # Right dtype, not C-contiguous.
    with pytest.raises(TypeError, match="writable, C-contiguous"):
        rc.execute_ctrl_push(
            1 + 0j, 0.0, out=np.zeros(need * 2, np.complex64)[::2]
        )

    # Right in every way except size.
    with pytest.raises(ValueError, match="need >="):
        rc.execute_ctrl_push(
            1 + 0j, 0.0, out=np.zeros(max(need - 1, 0), np.complex64)
        )


def test_plain_push_max_out_after_destroy_raises():
    """A destroyed object answers RuntimeError, not a stale number.

    `execute_ctrl_push_max_out` is what a caller sizes its `out=` buffer
    with, so a plausible answer from a freed handle is the worst kind: it
    would be believed.
    """
    rc = RateConverter(rate=0.8, compensate=0)
    rc.destroy()
    with pytest.raises(RuntimeError, match="destroyed"):
        rc.execute_ctrl_push_max_out(0.0)


def test_matched_state_round_trips_mid_stream():
    x, _ = _rrc_bpsk(17.333333333, 0.2)
    kw = {"rate": 2 / 17.333333333, "compensate": 1, "pulse": "rrc"}
    a, b = MatchedRateConverter(**kw), MatchedRateConverter(**kw)
    half = len(x) // 2
    a.execute(x[:half])
    b.set_state(a.get_state())
    assert np.array_equal(
        np.array(a.execute(x[half:])), np.array(b.execute(x[half:]))
    )


def test_set_rate_keeps_the_pulse():
    # The pulse is configuration, not part of the plan, so re-planning must
    # keep it -- including the always-append rule and the fold.
    rc = MatchedRateConverter(rate=2 / 17.333333333, compensate=1, pulse="rrc")
    rc.rate = 2 / 64
    assert rc.stages == ["CIC(32)", "Resampler(1,rrc)"]
    assert "FIR" not in rc.stages[0]


# ------------------------------------------------------------------ #
# Input amplitude bound (inherited from a planned CIC stage)          #
# ------------------------------------------------------------------ #


# The bound a planned CIC brings, as that CIC is built: 4.0.
_CIC_FULL_SCALE = CIC(R=16).full_scale


@pytest.mark.parametrize(
    "rate,has_cic",
    [
        (0.5, False),  # HalfbandDecimator
        (0.25, False),  # two halfbands
        (1 / 3, False),  # plain Resampler
        (2.0, False),  # interpolating Resampler
        (0.125, True),  # CIC(8)
        (0.1, True),  # CIC(8) + Resampler(0.8)
        (1 / 64, True),  # CIC(64)
    ],
)
def test_input_bound_applies_exactly_when_a_cic_is_planned(rate, has_cic):
    # `stages` is the documented way to tell whether this cascade is
    # scale-free, so the docs' rule has to be the code's rule.
    assert any("CIC" in s for s in RateConverter(rate=rate).stages) is has_cic

    # Drive it 4x past the bound and see whether the gain holds.
    y = RateConverter(rate=rate).execute(
        np.full(8192, 4.0 * _CIC_FULL_SCALE, dtype=np.complex64)
    )
    gain = float(y[-1].real) / (4.0 * _CIC_FULL_SCALE)
    if has_cic:
        # Clipped at the boundary, which is the CIC's full scale (4.0 as
        # built, 12 dB above unity) rather than 1.0 -- that headroom is
        # where a signal's peaks go.
        assert float(y[-1].real) == pytest.approx(_CIC_FULL_SCALE, rel=1e-2)
        assert gain == pytest.approx(0.25, rel=1e-2)
    else:
        assert gain == pytest.approx(1.0, rel=1e-2)


def test_input_bound_is_silent_not_an_error():
    # No exception and no NaN -- the failure mode this documents is that the
    # output looks entirely plausible.
    y = RateConverter(rate=0.1).execute(
        np.full(8192, 50.0, dtype=np.complex64)
    )
    assert np.all(np.isfinite(y))
    # Saturates at the CIC's full scale, not at unity.
    assert abs(float(y[-1].real) - _CIC_FULL_SCALE) < 0.01


def test_clipped_reports_the_bound_the_cascade_hides():
    # RateConverter plans a CIC without saying so, so it has to surface the
    # bound that CIC brings with it.
    rc = RateConverter(rate=0.1)
    assert any("CIC" in s for s in rc.stages)
    assert rc.clipped is False
    rc.execute(np.full(4096, 0.5, dtype=np.complex64))
    assert rc.clipped is False
    rc.execute(np.full(4096, 2.0 * _CIC_FULL_SCALE, dtype=np.complex64))
    assert rc.clipped is True
    rc.execute(np.full(4096, 0.5, dtype=np.complex64))
    assert rc.clipped is True  # sticky
    rc.reset()
    assert rc.clipped is False


def test_clipped_is_false_for_a_scale_free_plan():
    # No CIC, no bound -- and False is the honest answer, not a stub.
    rc = RateConverter(rate=0.5)
    assert not any("CIC" in s for s in rc.stages)
    rc.execute(np.full(4096, 1000.0, dtype=np.complex64))
    assert rc.clipped is False


def test_matched_cascade_surfaces_clipping_too():
    # The measured -25 dB EVM detour that motivated all of this: an
    # overdriven matched cascade now says so.
    rc = MatchedRateConverter(rate=2 / 17.333333333, compensate=1, pulse="rrc")
    x, _ = _rrc_bpsk(17.333333333, 0.0)
    rc.execute(x)
    assert rc.clipped is False
    rc.execute((x * 4 * _CIC_FULL_SCALE).astype(np.complex64))
    assert rc.clipped is True


def test_the_cic_word_is_the_converters_to_set():
    # The word reaches the CIC the plan builds and the one a re-plan
    # builds, and a plan with no CIC has no bound and no step. The C test
    # (test_cic_word) holds the stages; this is the binding.
    rc = RateConverter(rate=0.01)
    assert any("CIC" in s for s in rc.stages)
    assert (rc.cic_precision, rc.cic_headroom_bits) == (64, 2)
    assert rc.full_scale == 4.0 and 0.0 < rc.step < 1e-9
    rc.cic_precision = 16
    assert (rc.full_scale, rc.step) == (2.0, 2.0 / 2**15)
    rc.cic_headroom_bits = 4
    assert rc.full_scale == 16.0
    rc.rate = 0.005  # a re-plan builds its CIC the same way
    assert rc.full_scale == 16.0 and rc.cic_precision == 16
    with pytest.raises(ValueError, match="cic_precision is 16, 32 or 64"):
        rc.cic_precision = 24
    with pytest.raises(ValueError, match="cic_headroom_bits is outside"):
        rc.cic_headroom_bits = 15

    free = RateConverter(rate=0.5)
    assert not any("CIC" in s for s in free.stages)
    assert np.isinf(free.full_scale) and free.step == 0.0
    free.cic_precision = 16  # kept for a plan that has a CIC
    free.rate = 0.01
    assert free.full_scale == 2.0


def test_matched_rectangle_survives_a_rate_change():
    """Setting ``rate`` on a matched rectangle on its optimum arms
    (``arms="symbol"``) re-plans it, tables and all: the old arms'
    ``ml_c``/``ml_dh`` are freed once, with the old stages. A re-plan that
    carried them into the rebuild freed them twice, and the interpreter
    aborted ("double free or corruption"). After the change it still
    converts at the new rate: a constant input settles to a steady,
    finite output, one output for each 8 inputs."""
    mf = MatchedRateConverter(
        rate=0.99, pulse="iandd", pulse_sps=3.663, arms="symbol"
    )
    mf.rate = 0.5
    mf.rate = 0.125
    assert mf.rate == 0.125
    y = mf.execute(np.ones(8192, dtype=np.complex64))
    assert len(y) == pytest.approx(8192 / 8, abs=4)
    assert np.all(np.isfinite(y))
    assert np.ptp(np.abs(y[64:])) < 1e-4
    del mf


def test_matched_arms_choose_the_bank():
    """``arms`` picks the bank: leaving it out builds the sampled arms
    (``"sampled"``, the same output byte for byte), ``"symbol"`` builds a
    different bank (the rectangle's optimum arms), and a name that is
    none of the three is refused. Each name reaches its own kind: white
    noise of unit power leaves ``"unit_noise"`` arms at unit power and
    ``"symbol"`` arms at about 1 / 3.7 (1 / (q'q) here), so the two names
    swapped, or mapped to the wrong ``DP_RC_ARM_*`` value, go red. The
    optimum arms' own claims are pinned in C
    (test_RateConverter_core.c)."""
    sps = 3.7
    x = np.zeros(4000, dtype=np.complex64)
    x[1000 : 1000 + 4] = [1.0, 1.0, 1.0, 0.7]  # a lone symbol, 3.7 long
    default = MatchedRateConverter(rate=1 / sps, pulse="iandd", pulse_sps=1)
    sampled = MatchedRateConverter(
        rate=1 / sps, pulse="iandd", pulse_sps=1, arms="sampled"
    )
    symbol = MatchedRateConverter(
        rate=1 / sps, pulse="iandd", pulse_sps=1, arms="symbol"
    )
    yd, ys, yo = (c.execute(x) for c in (default, sampled, symbol))
    assert yd.tobytes() == ys.tobytes()
    assert not np.array_equal(ys, yo)
    rng = np.random.default_rng(3421)
    w = rng.standard_normal(1 << 16) + 1j * rng.standard_normal(1 << 16)
    w = (w / np.sqrt(2)).astype(np.complex64)
    power = {}
    for arms in ("unit_noise", "symbol"):
        c = MatchedRateConverter(
            rate=0.99, compensate=0, pulse="iandd", pulse_sps=4, arms=arms
        )
        power[arms] = float(np.mean(np.abs(c.execute(w)[64:]) ** 2))
    assert power["unit_noise"] == pytest.approx(1.0, abs=0.02)
    assert power["symbol"] < 0.5
    with pytest.raises(ValueError, match="arms must be one of"):
        MatchedRateConverter(pulse="iandd", pulse_sps=4, arms="optimum")


# One block and the same input in small ones: the converter's own rates below
# and above 1, one plan of every kind (halfbands, CIC with a residual stage,
# the resampler alone).
_BLOCK_RATES = [1 / 200, 0.1, 0.125, 0.25, 0.5, 0.9, 1.0, 1.711, 2.0, 4.0]


def _in_blocks(rc, x, n):
    return np.concatenate(
        [rc.execute(x[i : i + n]) for i in range(0, len(x), n)]
    )


def _every_split_agrees(make, rate):
    # 300,001 samples whole, and in blocks around the 65,536 the output
    # buffer was once sized for: at 1.711 the whole block and the blocks of
    # 65,536 lost the end of their output (#2660).
    rng = np.random.default_rng(1)
    x = rng.standard_normal(600_002, np.float32).view(np.complex64)
    small = _in_blocks(make(), x, 777)
    assert len(small) >= int(len(x) * rate) - 1
    for n in (4096, 65536, len(x)):
        np.testing.assert_array_equal(_in_blocks(make(), x, n), small)


@pytest.mark.parametrize("rate", _BLOCK_RATES)
def test_a_block_of_any_length_returns_everything(rate):
    _every_split_agrees(lambda: RateConverter(rate), rate)


@pytest.mark.parametrize("pulse", ["rrc", "iandd"])
@pytest.mark.parametrize("rate", [0.1, 0.5, 1.711])
def test_a_matched_block_of_any_length_returns_everything(pulse, rate):
    _every_split_agrees(
        lambda: MatchedRateConverter(rate, pulse=pulse, pulse_sps=4.0), rate
    )


@pytest.mark.parametrize("rate", _BLOCK_RATES)
def test_one_out_buffer_serves_every_block(rate):
    # Sized once, before the first block; no block may outgrow it.
    x = _dc(1001)
    rc, ref = RateConverter(rate), RateConverter(rate)
    out = np.zeros(rc.execute_max_out(len(x)), dtype=np.complex64)
    for n in (1001, 1, 0, 7, 1000, 1001, 1001):
        y = rc.execute(x[:n], out=out)
        np.testing.assert_array_equal(y, ref.execute(x[:n]))

"""DopplerChannel — clock Doppler as a propagation impairment.

The physics being asserted here, in one line: a Doppler shift rescales the
whole received time base, so the carrier offset and the *clock* rates move
together, from one parameter. Tests that only check the carrier would pass
against an implementation that leaves the code rate untouched — the classic
unphysical shortcut — so the dilation is checked explicitly and separately.

The geometry throughout is the specification's
(``docs/design/async-dsss-receiver.md`` §1): 3.069 Mcps at ``spc=2`` on a
2.5 GHz carrier, with the +/-50 kHz uncertainty written as what it physically
is, 20 ppm of the time base.
"""

from __future__ import annotations

import math

import numpy as np
import pytest

from doppler.impairment import DopplerChannel

FS = 6.138e6  # 3.069 Mcps x spc=2
FC = 2.5e9  # the specification's nominal carrier
PPM = 20.0  # +/-50 kHz at 2.5 GHz
RATE_PPM_S = 0.2  # 500 Hz/s at 2.5 GHz
N = 1 << 16


def _dc(n: int = N) -> np.ndarray:
    """A DC block: any frequency content in the output is the channel's."""
    return np.ones(n, dtype=np.complex64)


def _peak_hz(y: np.ndarray, fs: float) -> float:
    """Dominant frequency of ``y`` by FFT peak."""
    sp = np.abs(np.fft.fft(y))
    f = np.fft.fftfreq(len(y), 1.0 / fs)
    return float(f[int(np.argmax(sp))])


def test_create() -> None:
    obj = DopplerChannel(1000000.0, 0.0, 0.0, 0.0)
    assert obj is not None


def test_context_manager() -> None:
    with DopplerChannel(1000000.0, 0.0, 0.0, 0.0) as obj:
        assert obj.elapsed_s == 0.0


def test_destroy() -> None:
    obj = DopplerChannel(1000000.0, 0.0, 0.0, 0.0)
    obj.destroy()


def test_carrier_offset_is_fc_times_d() -> None:
    """20 ppm on a 2.5 GHz carrier puts the tone at +50 kHz."""
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=PPM)
    y = ch.execute(_dc())
    # One FFT bin is fs/N ~= 94 Hz; allow a couple.
    assert _peak_hz(y, FS) == pytest.approx(50_000.0, abs=250.0)
    assert ch.offset_hz == pytest.approx(50_000.0, abs=1.0)


def test_time_base_dilates() -> None:
    """The whole time base is rescaled: n_out ~= n_in / (1 + d).

    This is the half a carrier-only implementation gets wrong. At 20 ppm a
    65536-sample block loses ~1.3 samples -- small, but it is the same 20 ppm
    that shows up as +61.4 chip/s on a 3.069 Mcps code, which a delay-lock
    loop absolutely must track.
    """
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=PPM)
    y = ch.execute(_dc())
    assert len(y) == pytest.approx(N / (1.0 + PPM * 1e-6), abs=2)


def test_negative_doppler_stretches() -> None:
    """An opening range runs the clocks slow and shifts the carrier down."""
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=-PPM)
    y = ch.execute(_dc())
    assert len(y) == pytest.approx(N / (1.0 - PPM * 1e-6), abs=2)
    assert _peak_hz(y, FS) == pytest.approx(-50_000.0, abs=250.0)
    assert ch.offset_hz == pytest.approx(-50_000.0, abs=1.0)


def test_zero_doppler_is_pass_through() -> None:
    """d = 0 changes neither the rate nor the carrier."""
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=0.0)
    y = ch.execute(_dc())
    assert len(y) == N
    assert ch.offset_hz == 0.0


def test_ramp_is_the_integral_not_t_times_d() -> None:
    """offset(t) == fc*d_dot*t, i.e. the integral of the rate -- not twice it.

    The one case that separates a correct implementation from the natural
    wrong one. Accumulating ``t * d(t)`` instead of ``integral d`` passes every
    static-Doppler assertion above and lands at exactly 2x here.
    """
    ch = DopplerChannel(
        fs=FS, carrier_hz=FC, doppler_ppm=0.0, doppler_rate_ppm_s=RATE_PPM_S
    )
    for _ in range(16):
        ch.execute(_dc())
    t = ch.elapsed_s
    assert t > 0.0
    expect = FC * RATE_PPM_S * 1e-6 * t  # 500 Hz/s * t
    assert ch.offset_hz == pytest.approx(expect, rel=1e-9)
    # Guard the specific failure mode, not just the value.
    assert abs(ch.offset_hz - 2.0 * expect) > 0.1 * expect


def test_carrier_hz_is_load_bearing() -> None:
    """fc scales the offset; it is DSP input here, not SigMF metadata.

    Same ppm, two carriers, two different offsets -- and with fc = 0 the
    clocks still dilate while the carrier stays put (permitted, for isolating
    a code loop under test, but not what a real channel does).
    """
    lo = DopplerChannel(fs=FS, carrier_hz=1.0e9, doppler_ppm=PPM)
    hi = DopplerChannel(fs=FS, carrier_hz=2.0e9, doppler_ppm=PPM)
    lo.execute(_dc())
    hi.execute(_dc())
    assert hi.offset_hz == pytest.approx(2.0 * lo.offset_hz, rel=1e-9)

    none = DopplerChannel(fs=FS, carrier_hz=0.0, doppler_ppm=PPM)
    y = none.execute(_dc())
    assert none.offset_hz == 0.0
    assert len(y) == pytest.approx(N / (1.0 + PPM * 1e-6), abs=2)


def test_block_size_invariant() -> None:
    """Streaming in blocks equals one large call."""
    a = DopplerChannel(
        fs=FS, carrier_hz=FC, doppler_ppm=PPM, doppler_rate_ppm_s=RATE_PPM_S
    )
    b = DopplerChannel(
        fs=FS, carrier_hz=FC, doppler_ppm=PPM, doppler_rate_ppm_s=RATE_PPM_S
    )
    x = _dc()
    ya = a.execute(x)
    yb = np.concatenate(
        [b.execute(x[i : i + 4096]) for i in range(0, len(x), 4096)]
    )
    assert len(ya) == len(yb)
    np.testing.assert_allclose(ya, yb, atol=1e-4)


def test_elapsed_tracks_output_clock() -> None:
    """elapsed_s is receive time produced, and reset() rewinds it."""
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=PPM)
    y = ch.execute(_dc())
    assert ch.elapsed_s == pytest.approx(len(y) / FS, rel=1e-12)
    ch.reset()
    assert ch.elapsed_s == 0.0


def test_state_round_trip_resumes_bit_exact() -> None:
    """A restored channel produces identical samples from the split point."""
    a = DopplerChannel(
        fs=FS, carrier_hz=FC, doppler_ppm=PPM, doppler_rate_ppm_s=RATE_PPM_S
    )
    b = DopplerChannel(
        fs=FS, carrier_hz=FC, doppler_ppm=PPM, doppler_rate_ppm_s=RATE_PPM_S
    )
    x = _dc(8192)
    a.execute(x)
    b.set_state(a.get_state())
    np.testing.assert_array_equal(a.execute(x), b.execute(x))


def test_state_rejects_bad_blobs() -> None:
    """Wrong size, clobbered envelope, and non-bytes are all rejected."""
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=PPM)
    blob = ch.get_state()
    assert len(blob) == ch.state_bytes()
    with pytest.raises(ValueError):
        ch.set_state(blob[:-1])
    with pytest.raises(ValueError):
        ch.set_state(bytes([blob[0] ^ 0xFF]) + blob[1:])
    with pytest.raises(TypeError):
        ch.set_state("not bytes")  # type: ignore[arg-type]


@pytest.mark.parametrize("fs", [0.0, -1.0])
def test_invalid_sample_rate_rejected(fs: float) -> None:
    with pytest.raises(ValueError):
        DopplerChannel(fs=fs, carrier_hz=FC, doppler_ppm=PPM)


def test_time_reversing_doppler_rejected() -> None:
    """d <= -1 (scale <= 0) would stop or reverse time; refuse rather than
    emit garbage. Uses d = -2 (well inside the rejected region), not the
    exact d = -1 boundary: ``1 + (-1e6) * 1e-6`` is not representable as
    exactly 0 and lands at +/-1e-17 depending on the platform's FP
    evaluation, so the exact boundary is non-portable (rejected on x86,
    accepted on arm64/macOS)."""
    with pytest.raises(ValueError):
        DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=-2.0e6)


@pytest.mark.parametrize("ppm", [math.nan, math.inf])
def test_non_finite_doppler_is_refused_not_an_abort(ppm: float) -> None:
    """NaN and +inf pass the scale test (NaN compares false, +inf is > 0),
    and the resampler refuses the NaN or zero ratio they give. create used
    to wrap that in dp_xnn() and abort the interpreter (exit 134,
    doppler#2640); it is a refused configuration, so the create fails."""
    with pytest.raises(ValueError):
        DopplerChannel(fs=FS, carrier_hz=0.0, doppler_ppm=ppm)


@pytest.mark.parametrize(
    ("ppm", "rate"),
    [(1000.0, 0.0), (-1000.0, 0.0), (-20.0, 0.0), (-1e3, 2e4), (1e3, -2e4)],
)
def test_one_long_call_is_the_stream_in_blocks(
    ppm: float, rate: float
) -> None:
    """execute() allocated for 65,536 samples whatever it got (#4271).

    An opening Doppler gives more samples than it takes, so a longer call
    lost its end: 301 of 300,302 at -1,000 ppm. The two ramps cross zero.
    """
    rng = np.random.default_rng(4271)
    x = rng.normal(size=(200_001, 2)).astype(np.float32)
    x = x.view(np.complex64).ravel()
    mk = {
        "fs": 1e6,
        "carrier_hz": 2e8,
        "doppler_ppm": ppm,
        "doppler_rate_ppm_s": rate,
    }

    ch = DopplerChannel(**mk)
    parts = [ch.execute(x[i : i + 1000]) for i in range(0, len(x), 1000)]
    blocks = np.concatenate(parts)

    assert np.array_equal(DopplerChannel(**mk).execute(x), blocks)

    # a buffer of the size named for this call holds it whole
    ch = DopplerChannel(**mk)
    out = np.empty(ch.execute_max_out(len(x)), np.complex64)
    assert np.array_equal(ch.execute(x, out=out), blocks)


# ── the array form: a Doppler PROFILE, one value per waveform sample ──────
#
# The scalar pair (doppler_ppm, doppler_rate_ppm_s) is a straight line, and a
# real pass is not one. execute_profile() takes the Doppler as a sample-rate
# array instead. The properties that carry the design: the stream must not
# depend on how the caller CHUNKED it (the first attempt, doppler#939, did,
# and was reverted), a flat profile must reproduce the scalar route, the
# profile is ABSOLUTE rather than a correction, and the array must express a
# geometry no (d0, d_dot) can.


def _lerp_pass(n: int) -> np.ndarray:
    """A curved pass, +25 -> -25 ppm: no straight line reproduces it."""
    return 25.0 * np.cos(np.pi * np.arange(n) / n)


@pytest.mark.parametrize("block", [1000, 7777, 10000, 50000])
def test_profile_is_independent_of_how_the_stream_was_chunked(
    block: int,
) -> None:
    """The regression that reverted #939: block size moved the carrier.

    The same stream and the same profile, fed whole and fed in blocks, must
    be the same samples -- bit for bit, because nothing here maps a profile
    index to an output index any more: the carrier is read off the
    resampler's own position. The length is more than one pass of the
    channel's inner loop, so the old chord would have been re-cut, and the
    block sizes are not divisors of each other. A test that only varied
    the SPLIT POINT passed against the broken version, because both halves
    fit one internal block.
    """
    n = 200_000
    x = _dc(n)
    prof = _lerp_pass(n)

    whole = DopplerChannel(fs=FS, carrier_hz=FC).execute_profile(x, prof)

    ch = DopplerChannel(fs=FS, carrier_hz=FC)
    parts = [
        ch.execute_profile(x[i : i + block], prof[i : i + block])
        for i in range(0, n, block)
    ]
    joined = np.concatenate(parts)

    assert len(joined) == len(whole)
    assert np.array_equal(joined, whole)


def test_flat_profile_matches_the_scalar_route_to_the_rate_quantum() -> None:
    """A constant profile is the scalar Doppler, by another route.

    Not bit-exact, and the residual is a property to bound rather than hide:
    the resampler steps in a 32-bit fraction of an input interval, so the
    dilation it ACTUALLY performs differs from the ideal by up to ``2**-32``
    of a sample per output. The profile's carrier is read off the resampler
    and so follows what it did; the scalar's closed form is the ideal. They
    differ by a constant frequency of at most ``fc * 2**-32`` (0.58 Hz at
    2.5 GHz), so the phase error is bounded by ``2*pi*that*T`` -- asserted,
    with the amplitude on the same terms.
    """
    n = 200_000
    x = _dc(n)
    scalar = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=PPM).execute(x)
    prof = DopplerChannel(fs=FS, carrier_hz=FC).execute_profile(
        x, np.full(n, PPM)
    )

    assert len(scalar) == len(prof)
    m = len(prof)
    # Skip the resampler's start-up transient: both begin from a zeroed delay
    # line, so the first group-delay's worth is the filter filling, not the
    # carrier.
    d_phase = np.unwrap(
        np.angle(scalar[200:m].astype(complex) * np.conj(prof[200:m]))
    )
    bound = 2.0 * np.pi * FC * 2.0**-32 * (m / FS)
    assert np.abs(d_phase).max() <= bound, (np.abs(d_phase).max(), bound)


def test_profile_ramp_matches_the_scalar_ramp() -> None:
    """The scalar's closed-form ramp, handed over as an array, is the same
    stream to the same bound: the array form adds nothing the scalar form
    could not already say, which is what makes it safe to call it a
    generalisation."""
    n = 200_000
    x = _dc(n)
    d0, dr = 20.0, 0.5
    scalar = DopplerChannel(
        fs=FS, carrier_hz=FC, doppler_ppm=d0, doppler_rate_ppm_s=dr
    ).execute(x)
    prof = DopplerChannel(fs=FS, carrier_hz=FC).execute_profile(
        x, d0 + dr * np.arange(n) / FS
    )

    assert abs(len(scalar) - len(prof)) <= 1
    m = min(len(scalar), len(prof))
    d_phase = np.unwrap(
        np.angle(scalar[200:m].astype(complex) * np.conj(prof[200:m]))
    )
    bound = 2.0 * np.pi * FC * 2.0**-32 * (m / FS)
    assert np.abs(d_phase).max() <= bound, (np.abs(d_phase).max(), bound)


def test_zero_profile_is_a_plain_resample() -> None:
    """No Doppler is no carrier: a DC block comes back DC, with no phase
    ramp and no per-sample multiply paid for it."""
    n = 50_000
    y = DopplerChannel(fs=FS, carrier_hz=FC).execute_profile(
        _dc(n), np.zeros(n)
    )
    assert len(y) == n
    assert np.abs(np.angle(y[100:])).max() == 0.0


def test_profile_is_absolute_not_a_correction() -> None:
    """The create-time scalar cancels: it sets the resampler's base and the
    profile is the deviation from that same base, so the sum is the profile.
    Constructing with a *different* scalar must not move the result."""
    x = _dc()
    prof = np.full(N, PPM)
    a = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=0.0)
    b = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=-13.0)

    ya = a.execute_profile(x, prof)
    yb = b.execute_profile(x, prof)

    assert len(ya) == len(yb)
    worst = np.abs(ya.astype(complex) - yb.astype(complex)).max()
    assert worst < 1e-3, f"the create-time scalar leaked in ({worst:.2e})"


def test_profile_expresses_what_a_ramp_cannot() -> None:
    """A sign change mid-record: no (d0, d_dot) reproduces it.

    This is the reason the array form exists, so it is asserted on the
    physics -- the measured carrier offset in each half -- rather than on the
    array having been accepted.
    """
    x = _dc()
    prof = np.where(np.arange(N) < N // 2, +PPM, -PPM).astype(float)
    ch = DopplerChannel(fs=FS, carrier_hz=FC)
    y = ch.execute_profile(x, prof)

    half = len(y) // 2
    assert _peak_hz(y[:half], FS) == pytest.approx(+50e3, abs=2e3)
    assert _peak_hz(y[half:], FS) == pytest.approx(-50e3, abs=2e3)
    # The diagnostic reports where the profile ENDED, not where a ramp
    # through those points would have gone.
    assert ch.offset_hz == pytest.approx(-50e3, abs=1e3)


def test_profile_resumes_bit_exact_across_a_split() -> None:
    """The carrier is read off the resampler's position, which the blob
    already carries, so a resumed profile has no seam. ``offset_hz`` is the
    one thing the profile adds to the blob, and a blob without it would
    resume reporting the closed form."""
    n = 8192
    x = _dc(n)
    prof = _lerp_pass(n)

    whole = DopplerChannel(fs=FS, carrier_hz=FC).execute_profile(x, prof)

    part = DopplerChannel(fs=FS, carrier_hz=FC)
    first = part.execute_profile(x[: n // 2], prof[: n // 2])
    resumed = DopplerChannel(fs=FS, carrier_hz=FC)
    resumed.set_state(part.get_state())
    # Before another sample is fed: the restored stream must still report the
    # profile's last d, not the closed form (which is 0 Hz for this channel).
    assert resumed.offset_hz == part.offset_hz != 0.0
    second = resumed.execute_profile(x[n // 2 :], prof[n // 2 :])

    joined = np.concatenate([first, second])
    assert len(joined) == len(whole)
    assert np.array_equal(joined, whole)


def test_profile_length_must_match_the_waveform() -> None:
    """One Doppler value per waveform sample is the contract, and it is
    checked rather than trusted -- a short profile is a rejected call, not a
    silent read of whichever array ran out first.

    The rejection raises ``ValueError``: the C call returns a negative code,
    so it cannot be mistaken for an empty result, which is also a VALID one
    (a one-sample call returns it about half the time at +1e6 ppm). The clocks
    did not move either (doppler#1869).
    """
    x = _dc()
    ch = DopplerChannel(fs=FS, carrier_hz=FC)
    with pytest.raises(ValueError, match="same length"):
        ch.execute_profile(x, np.full(N - 1, PPM))
    assert ch.elapsed_s == 0.0


def test_time_reversing_profile_sample_rejected() -> None:
    """create() refuses a scalar at or past -1e6 ppm; the array form must not
    be the way in. Checked over the whole profile before any output, so the
    offending sample being LAST still writes nothing -- a check folded into
    the block loop would have emitted every earlier sample first.

    Same ``ValueError`` as the length mismatch above, and the clocks stay
    put (doppler#1869).
    """
    x = _dc()
    prof = np.full(N, 10.0)
    prof[-1] = -2.0e6
    ch = DopplerChannel(fs=FS, carrier_hz=FC)
    with pytest.raises(ValueError, match="refused"):
        ch.execute_profile(x, prof)
    assert ch.elapsed_s == 0.0


def test_profile_that_would_outgrow_the_output_buffer_is_refused() -> None:
    """The validation and the sizing are one number (PR #1857 review).

    ``execute_profile`` sizes its output for at most a 2x expansion, so a
    scale under 1/2 (below -5e5 ppm) would ask for more samples than it can
    hold. It used to stop short without a word: -9e5 ppm returned 2002 samples
    where 10000 were due. It is refused instead, with nothing written and the
    clocks untouched; just inside the floor every output is produced.
    """
    n = 1000
    x = np.ones(n, dtype=np.complex64)

    ch = DopplerChannel(fs=FS, carrier_hz=0.0)
    y = ch.execute_profile(x, np.full(n, -4.9e5))
    # 1.96x expansion: every output is produced, none lost to the cap.
    assert abs(len(y) - n / 0.51) <= 2

    for ppm in (-5.5e5, -9e5):
        ch = DopplerChannel(fs=FS, carrier_hz=0.0)
        with pytest.raises(ValueError, match="refused"):
            ch.execute_profile(x, np.full(n, ppm))
        assert ch.elapsed_s == 0.0


def test_non_finite_profile_sample_rejected() -> None:
    """NaN failed the old ``> 0`` test by accident; ``+inf`` passed it and
    produced one output with no error. Last sample, so only a whole-profile
    check sees it."""
    n = 1000
    x = np.ones(n, dtype=np.complex64)
    for bad in (np.nan, np.inf, -np.inf):
        prof = np.full(n, 10.0)
        prof[-1] = bad
        ch = DopplerChannel(fs=FS, carrier_hz=0.0)
        with pytest.raises(ValueError, match="refused"):
            ch.execute_profile(x, prof)
        assert ch.elapsed_s == 0.0


def test_scalar_execute_hands_offset_hz_back_to_the_closed_form() -> None:
    """Mixing is allowed, so the diagnostic follows the most recent driver:
    after a profile it is the profile's last value, and after the next scalar
    ``execute`` it is the closed form again rather than a stale profile."""
    n = 4096
    ch = DopplerChannel(fs=FS, carrier_hz=FC, doppler_ppm=PPM)
    ch.execute_profile(_dc(n), np.full(n, -PPM))
    assert ch.offset_hz == pytest.approx(-50e3, abs=1.0)
    ch.execute(_dc(n))
    # The closed form at the stream's own receive time, not the profile's.
    assert ch.offset_hz == pytest.approx(+50e3, abs=1.0)


def test_empty_profile_call_changes_nothing():
    """An empty execute_profile leaves offset_hz on the ramp (#2643).

    It used to mark the stream profiled with no sample behind it, so a
    fresh channel then reported carrier_hz * 0 instead of its create-time
    Doppler.
    """
    ch = DopplerChannel(fs=1e6, carrier_hz=2.5e9, doppler_ppm=20.0)
    before = ch.offset_hz
    y = ch.execute_profile(np.zeros(0, np.complex64), np.zeros(0))
    assert len(y) == 0
    assert ch.offset_hz == before == pytest.approx(50000.0)

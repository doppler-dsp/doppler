"""Integration tests for doppler.track.Dll (code-tracking loop)."""

import numpy as np
import pytest

from doppler.track import Dll

SF, SPS = 63, 4


def _code(seed=1):
    return np.random.default_rng(seed).integers(0, 2, SF).astype(np.uint8)


def _signal(code, delta, nper, seed=9, const_data=False):
    """Carrier-free spread signal at code rate (1+delta), BPSK data/period.

    With ``const_data`` the per-period BPSK symbol is held at +1, isolating
    code tracking from the data-symbol vs code-period timing (a separate
    symbol-sync concern): under a code-rate offset the code period slowly
    slides against the data-symbol clock, so a per-period data flip can split
    a prompt integration across two opposite symbols and cut the despread.
    """
    rng = np.random.default_rng(seed)
    n = SF * SPS * nper
    rx = np.empty(n, np.complex64)
    cph = 0.0
    for p in range(nper):
        data = 1 if const_data else (1 if rng.integers(0, 2) else -1)
        for i in range(SF * SPS):
            idx = int(cph % SF)
            rx[p * SF * SPS + i] = data * (-1.0 if code[idx] & 1 else 1.0)
            cph += (1 + delta) / SPS
    return rx


def test_create_and_guard():
    assert Dll(_code(), SPS, 0.0, 0.01, 0.707, 0.5) is not None


def test_context_manager_and_destroy():
    with Dll(_code(), SPS, 0.0, 0.01, 0.707, 0.5):
        pass
    d = Dll(_code(), SPS, 0.0, 0.01, 0.707, 0.5)
    d.destroy()


def test_properties():
    d = Dll(_code(), SPS, 0.0, bn=0.01, zeta=0.707, spacing=0.5)
    assert d.bn == pytest.approx(0.01)
    assert d.code_rate == pytest.approx(1.0)
    d.bn = 0.005
    assert d.bn == pytest.approx(0.005)


def test_one_prompt_per_period():
    code = _code()
    nper = 100
    rx = _signal(code, 0.0, nper)
    d = Dll(code, SPS, 0.0, 0.005, 0.707, 0.5)
    sym = d.steps(rx)
    assert sym.dtype == np.complex64
    # One prompt per code epoch. The epoch NCO increment truncates toward
    # zero (dp_nco_norm_freq_to_inc, ~0.22 LSB/sample low at
    # norm_freq=1/(SF*SPS)),
    # so for an input landing exactly on the nper-th epoch boundary the
    # final wrap can fall a sub-LSB fraction past the end -> nper-1, not a
    # fixed nper. Assert the rate, not the knife-edge boundary (any
    # fixed-point NCO is off-by-one at an exact-integer boundary; truncate
    # vs round only picks which side).
    assert len(sym) in (nper - 1, nper)


def test_tracks_code_doppler():
    code = _code(11)
    delta = 5e-4
    # const_data isolates code-Doppler tracking from data-symbol/code-period
    # async; the replica speeds up to match the incoming chip rate and the
    # fractional-boundary discriminator holds sub-chip lock (clean despread).
    rx = _signal(code, delta, 1500, seed=9, const_data=True)
    # bn from the requirement: a ramp of delta * SF chips per period must stay
    # inside the discriminator's range (about a chip), and a second-order
    # loop's transient to a rate step is about the rate over wn = 8 zeta bn /
    # (4 zeta^2 + 1), so wn >= 0.03 per period: bn 0.05 has margin.
    d = Dll(code, SPS, 0.0, 0.05, 0.707, 0.5)
    sym = d.steps(rx)
    assert d.code_rate == pytest.approx(1.0 + delta, abs=1e-4)
    # 0.85, not 0.9: the point-sample 2x-oversampled replica (dll_replica)
    # has a small, expected SNR cost versus the old dwell-integrated exact
    # matched filter (measured ~0.865 here; same class of retune as
    # test_dll_core.c's Test 3).
    assert np.mean(np.abs(sym[len(sym) // 2 :].real)) > 0.85


def test_pulls_in_static_offset():
    code = _code(13)
    rx = _signal(code, 0.0, 800, seed=17)
    d = Dll(code, SPS, 0.4, 0.005, 0.707, 0.5)  # 0.4-chip offset
    d.steps(rx[: SF * SPS * 3])
    assert abs(d.last_error) > 0.05  # starts misaligned
    d.steps(rx[SF * SPS * 3 :])
    assert abs(d.last_error) < 0.05  # pulled in


def test_reset_reproducible():
    code = _code(21)
    rx = _signal(code, 3e-4, 300, seed=5)
    d = Dll(code, SPS, 0.0, 0.005, 0.707, 0.5)
    d.steps(rx)
    r1, e1 = d.code_rate, d.last_error
    d.reset()
    d.steps(rx)
    assert (r1, e1) == (d.code_rate, d.last_error)


# --- segments > 1: sub-epoch partial despreading for an async symbol clock ---
TE = SF * SPS


def _async_signal(code, nsym, dsym, phi, seed=0):
    """Carrier-free DSSS, code-aligned, data on an independent clock
    Tsym=TE*(1+dsym), phase phi (samples)."""
    rng = np.random.default_rng(seed)
    csign = np.where(code & 1, -1.0, 1.0)
    chip = np.repeat(csign, SPS)
    tsym = TE * (1.0 + dsym)
    n = int(nsym * tsym) + 2 * TE
    data = (rng.integers(0, 2, nsym + 6) * 2 - 1).astype(float)
    idx = np.arange(n)
    si = np.clip(np.floor((idx - phi) / tsym).astype(int), 0, len(data) - 1)
    return (data[si] * chip[idx % TE]).astype(np.complex64), data, tsym


def test_segments_default_is_one():
    assert Dll(_code(), SPS, 0.0, 0.005, 0.707, 0.5).segments == 1


def test_segments_emits_partials_per_epoch():
    code = _code(11)
    rx, _, _ = _async_signal(code, 400, 0.0, 0.0)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    part = d.steps(rx)
    nep = len(rx) // TE
    assert d.segments == 4
    assert (nep - 1) * 4 <= len(part) <= (nep + 1) * 4


def test_segments_recover_async_data():
    # the partials carry an async symbol clock that a coherent full-epoch
    # despread would collapse; a known-timing symbol despread recovers it
    code = _code(11)
    phi = 0.37 * TE
    rx, data, tsym = _async_signal(code, 2000, 3e-3, phi)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    part = d.steps(rx)
    acc = np.zeros(2000 + 8)
    for pp in range(len(part)):
        s = int(np.floor((TE * (pp + 0.5) / 4 - phi) / tsym))
        if 0 <= s < 2000:
            acc[s] += part[pp].real
    dec = np.where(acc[2:1998] >= 0, 1, -1)
    assert min(np.mean(dec != data[2:1998]), np.mean(dec == data[2:1998])) == 0


# --- carrier-present: the despreader removes only the code. A residual
# carrier small against a code period's 1/T bin costs the loop's coherent
# window sinc^2(f0*T) of its power, so the loop still tracks, and the residual
# rides out on the partials. ---


def _carrier_async_signal(
    code, nsym, dsym, phi, f0, dcode=0.0, const_data=False, seed=0
):
    """Async-data DSSS with a residual CARRIER (``f0`` cyc/sample) on it.

    Models the despreader's realistic input: acquisition has removed the bulk
    Doppler, leaving a small residual carrier (``f0`` ≲ ½ an epoch FFT bin),
    plus a code-rate offset ``dcode`` and a data clock ``Tsym=TE*(1+dsym)`` at
    phase ``phi``.  The residual is left on the samples here: the loop
    tolerates one that is small against a code period's bin.
    """
    rng = np.random.default_rng(seed)
    csign = np.where(code & 1, -1.0, 1.0)
    tsym = TE * (1.0 + dsym)
    n = int(nsym * tsym) + 2 * TE
    idx = np.arange(n)
    if const_data:
        data = np.ones(nsym + 6)
    else:
        data = (rng.integers(0, 2, nsym + 6) * 2 - 1).astype(float)
    si = np.clip(np.floor((idx - phi) / tsym).astype(int), 0, len(data) - 1)
    cph = (idx * (1.0 + dcode) / SPS).astype(int) % SF
    carrier = np.exp(2j * np.pi * f0 * idx)
    rx = (data[si] * csign[cph] * carrier).astype(np.complex64)
    return rx, data, tsym


def test_segments_streaming_block_invariant():
    # a streaming despreader feeds blocks and keeps every result, so steps()
    # must be block-size invariant and return independent arrays. (Regression:
    # the binding returned a view into a reused scratch buffer -> successive
    # blocks aliased and the output depended on the chunking.)
    code = _code(11)
    rx, _, _ = _carrier_async_signal(
        code, 300, 3e-3, 0.37 * TE, f0=2e-3, seed=4
    )
    full = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4).steps(rx)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    blocks = [d.steps(rx[i : i + TE]) for i in range(0, len(rx), TE)]
    chunked = np.concatenate(blocks)
    n = min(len(full), len(chunked))
    assert np.allclose(full[:n], chunked[:n], atol=1e-6)
    assert not np.shares_memory(blocks[0], blocks[1])  # independent arrays


def test_segments_carrier_present_holds_code_lock():
    # the power discriminator is blind to the carrier's phase, and this
    # residual is a quarter of a code period's bin (f0 * TE ~ 0.25), which
    # costs its coherent window under 1 dB, so the loop tracks a code-rate
    # offset with the residual still on the samples (const data isolates
    # code tracking from the async-symbol straddle). 6000 epochs: at bn
    # 0.005 the partial-correlation loop settles slowly.
    #
    # The check is the code phase, not only the rate: at a code Doppler past
    # what this bandwidth pulls in (3e-4), the loop slips off the code and
    # still reads a rate near the Doppler, unlocked. The stimulus puts each
    # chip edge on a whole sample, so once the edges drift between samples
    # the incoming code sits half a sample (1/(2*SPS) chip) late on average.
    code = _code(11)
    dcode = 1e-4
    rx, _, _ = _carrier_async_signal(
        code, 6000, 0.0, 0.0, f0=1e-3, dcode=dcode, const_data=True, seed=7
    )
    d = Dll(code, SPS, 0.0, 0.005, 0.707, 0.5, segments=4)
    d.steps(rx)
    incoming = (len(rx) * (1.0 + dcode) / SPS) % SF
    off = (d.code_phase - incoming + SF / 2) % SF - SF / 2
    assert abs(off) < 0.25, f"the loop is {off:+.3f} chips off the code"
    assert d.locked
    assert d.code_rate == pytest.approx(1.0 + dcode, abs=dcode / 4)


def test_segments_carrier_present_output_recoverable():
    # despread partials carry the async BPSK with the residual carrier still on
    # them; a downstream carrier wipe (genie) + known-timing symbol despread
    # recovers every bit -> the despreader removed the code losslessly.
    code = _code(11)
    phi, f0 = 0.37 * TE, 1e-3
    rx, data, tsym = _carrier_async_signal(
        code, 2000, 3e-3, phi, f0=f0, seed=3
    )
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    part = d.steps(rx)
    acc = np.zeros(2000 + 8, dtype=complex)
    for pp in range(len(part)):
        t = TE * (pp + 0.5) / 4
        s = int(np.floor((t - phi) / tsym))
        if 0 <= s < 2000:
            acc[s] += part[pp] * np.exp(
                -2j * np.pi * f0 * t
            )  # downstream wipe
    # a constant integration phase remains; the data is on the dominant axis
    use = (
        acc.real
        if np.sum(np.abs(acc.real)) >= np.sum(np.abs(acc.imag))
        else acc.imag
    )
    dec = np.where(use[2:1998] >= 0, 1, -1)
    assert min(np.mean(dec != data[2:1998]), np.mean(dec == data[2:1998])) == 0


# --- always-on code-lock detector (reuses acquisition's non-coherent test) ---


def _noise(n, seed):
    rng = np.random.default_rng(seed)
    return (
        (rng.standard_normal(n) + 1j * rng.standard_normal(n)) / np.sqrt(2)
    ).astype(np.complex64)


def test_lock_defaults_unlocked():
    # a fresh loop reports a clean, unlocked detector before any input
    d = Dll(_code(), SPS, 0.0, 0.005, 0.707, 0.5, segments=4)
    assert d.locked is False
    assert d.lock_stat == 0.0
    assert d.noise_est == 0.0


def test_lock_acquires_on_signal():
    # a despread signal (carrier and async data present) drives the
    # non-coherent statistic well above the default CFAR threshold
    code = _code(11)
    rx, _, _ = _carrier_async_signal(
        code, 1500, 3e-3, 0.37 * TE, f0=1e-3, seed=3
    )
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.steps(rx)
    assert d.locked is True
    assert d.lock_stat > 8.5  # > det_threshold_noncoherent(1e-3, 20)


def test_lock_acquires_segments_one():
    # the detector also runs in the coherent full-epoch (segments=1) mode
    code = _code(11)
    rx = _signal(code, 0.0, 1500, const_data=True)
    d = Dll(code, SPS, 0.0, 0.005, 0.707, 0.5)  # segments=1
    d.steps(rx)
    assert d.locked is True


def test_lock_stays_low_on_noise():
    # noise only: prompt power matches the off-peak (noise) reference, so the
    # statistic sits near sqrt(2*N)~6.3 under H0 and stays below threshold
    code = _code(11)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.steps(_noise(1500 * TE, seed=2))
    assert d.locked is False
    assert d.lock_stat < 8.5
    assert d.lock_stat == pytest.approx(np.sqrt(2 * 20), rel=0.4)


def test_configure_lock_changes_only_threshold():
    # configure_lock(pfa, n_looks) sets the decision threshold; the statistic
    # itself is config-independent for a given stream + n_looks, so two pfas
    # yield the same R and decisions consistent with their thresholds.
    # (locked is verify-counted — the final-comparison equivalence below
    # holds because this strong signal makes every decision agree.)
    from doppler.detection import det_threshold_noncoherent

    code = _code(11)
    rx, _, _ = _carrier_async_signal(
        code, 1500, 3e-3, 0.37 * TE, f0=1e-3, seed=3
    )
    a = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    a.configure_lock(1e-3, 20)
    a.steps(rx)
    b = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    b.configure_lock(1e-12, 20)
    b.steps(rx)
    assert b.lock_stat == pytest.approx(a.lock_stat, rel=1e-6)
    assert a.locked == (a.lock_stat > det_threshold_noncoherent(1e-3, 20))
    assert b.locked == (b.lock_stat > det_threshold_noncoherent(1e-12, 20))


def test_configure_lock_rejects_bad_pfa():
    d = Dll(_code(), SPS, 0.0, 0.005, 0.707, 0.5, segments=4)
    with pytest.raises(ValueError):
        d.configure_lock(0.0, 20)
    with pytest.raises(ValueError):
        d.configure_lock(1.0, 20)


def test_lock_reset_clears():
    code = _code(11)
    rx, _, _ = _carrier_async_signal(
        code, 1500, 3e-3, 0.37 * TE, f0=1e-3, seed=3
    )
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.steps(rx)
    assert d.locked is True
    d.reset()
    assert d.locked is False
    assert d.lock_stat == 0.0
    assert d.noise_est == 0.0


def test_configure_lock_raw_sets_geometry_directly():
    # configure_lock() only ever derives a symmetric threshold and fixes
    # n_down=2; configure_lock_raw() is the escape hatch -- an unreachable
    # declare threshold never locks even on a strong signal.
    code = _code(11)
    rx, _, _ = _carrier_async_signal(
        code, 1500, 3e-3, 0.37 * TE, f0=1e-3, seed=3
    )
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.configure_lock_raw(
        up_thresh=1e9,
        down_thresh=1e9,
        n_looks=20,
        alpha=1.0 / 1024.0,
        n_up=1,
        n_down=1,
    )
    d.steps(rx)
    assert d.locked is False


def test_configure_lock_raw_clears_statistic():
    code = _code(11)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.steps(
        _carrier_async_signal(code, 1500, 3e-3, 0.37 * TE, f0=1e-3, seed=3)[0]
    )
    assert d.lock_stat > 0.0
    d.configure_lock_raw(
        up_thresh=3.0,
        down_thresh=2.5,
        n_looks=20,
        alpha=1.0 / 1024.0,
        n_up=2,
        n_down=2,
    )
    assert d.lock_stat == 0.0  # retune clears the in-flight statistic


def test_configure_lock_raw_independent_verify_counts():
    # n_up=1 declares on the very first above-threshold decision; a much
    # larger n_down means the lock survives a single noisy decision that
    # configure_lock()'s fixed n_down=2 would have dropped.
    code = _code(11)
    rx, _, _ = _carrier_async_signal(
        code, 1500, 3e-3, 0.37 * TE, f0=1e-3, seed=3
    )
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.configure_lock_raw(
        up_thresh=3.0,
        down_thresh=2.5,
        n_looks=20,
        alpha=1.0 / 1024.0,
        n_up=1,
        n_down=10,
    )
    d.steps(rx[: TE * 20])  # one n_looks-window's worth: a single decision
    assert d.locked is True


def test_set_symbol_period_binding_faces():
    # The binding delivers what test_dll_core.c §6b proves: the window is
    # floor(period) - 1 partials, off is 0, and the two rejects raise.
    code = _code(11)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    assert d.symbol_window == 0
    d.set_symbol_period(7.24)
    assert d.symbol_window == 6
    d.set_symbol_period(0.0)
    assert d.symbol_window == 0
    with pytest.raises(ValueError):
        d.set_symbol_period(1.5)
    single = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=1)
    with pytest.raises(ValueError):
        single.set_symbol_period(7.24)


def test_set_lock_verify_binding_faces():
    code = _code(11)
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    d.set_lock_verify(2, 3)
    with pytest.raises(ValueError):
        d.set_lock_verify(0, 3)
    with pytest.raises(ValueError):
        d.set_lock_verify(2, 0)


@pytest.mark.parametrize(
    "kw, names",
    [
        ({"spacing": float("nan")}, "0 < spacing < len"),
        ({"spacing": 0.0}, "0 < spacing < len"),
        # half the code: early and late meet
        ({"spacing": SF / 2}, "0 < spacing < len"),
        ({"init_chip": float("inf")}, "a finite init_chip"),
        ({"bn": float("nan")}, "bn >= 0 and zeta > 0 both finite"),
        ({"bn": -0.01}, "bn >= 0 and zeta > 0 both finite"),
        ({"zeta": 0.0}, "bn >= 0 and zeta > 0 both finite"),
    ],
)
def test_create_refuses_a_bad_float(kw, names):
    """A NaN spacing used to index code[2^62] on the first sample, and a
    NaN or out-of-domain loop parameter gave gains that never recover
    (doppler#2103). create() refuses them, and the manifest's create_error
    says it was an argument, not a failed allocation."""
    args = {"code": _code(), "sps": 2, "segments": 4}
    Dll(**args)  # the control: this argument, not another, is refused
    with pytest.raises(ValueError, match=f"Dll: invalid parameter.*{names}"):
        Dll(**args, **kw)


def test_set_symbol_period_refuses_a_period_it_cannot_size():
    """A NaN period passed both guards and reached the ring sizing as 2^63,
    and dp_xcalloc aborted the interpreter (doppler#2103). A non-finite or
    absurd period is refused, and the window already set is kept."""
    d = Dll(code=_code(), sps=2, segments=4)
    d.set_symbol_period(13.5)
    window = d.symbol_window
    for p in (float("nan"), float("inf"), 1.0e30):
        with pytest.raises(ValueError, match="set_symbol_period failed"):
            d.set_symbol_period(p)
        assert d.symbol_window == window


def test_configure_refuses_a_bad_loop_parameter():
    """configure() hands (bn, zeta) to the loop filter, whose gains a NaN
    poisons for good and a negative bn with zeta >= 1 divides by zero
    (doppler#2103). It refuses them, changing nothing.

    zeta is not a property, so "nothing" is checked by behaviour: a retune
    of bn reuses the stored zeta, so a zeta written before the refusal would
    give this loop other gains than a fresh one's after the same retune."""
    d = Dll(code=_code(), sps=2, bn=0.01)
    for bn, zeta in (
        (float("nan"), 0.707),
        (-1.25, 1.0),
        (0.01, float("inf")),
    ):
        with pytest.raises(ValueError, match="configure failed"):
            d.configure(bn, zeta)
        assert d.bn == 0.01
    ref = Dll(code=_code(), sps=2, bn=0.01)
    d.bn = ref.bn = 0.02
    rng = np.random.default_rng(2103)
    x = (rng.standard_normal(40 * 31 * 2) + 1j).astype(np.complex64)
    assert d.steps(x).tobytes() == ref.steps(x).tobytes()
    assert d.get_state() == ref.get_state()


def test_a_nan_bandwidth_raises_and_changes_nothing():
    """The C setter refuses a NaN bandwidth, the assignment raises, and the
    value stays put (#1987)."""
    d = Dll(code=_code(), sps=2, bn=0.01)
    with pytest.raises(ValueError, match="Dll: bn is outside the loop"):
        d.bn = float("nan")
    assert d.bn == 0.01


def test_a_one_sample_call_closing_a_carried_period_keeps_every_partial():
    """A call of one sample can close a carried period, and a close at
    ``segments`` 4 emits four partials: the Python face sized its buffer at
    the call's length, so it kept one and dropped three without a word
    (doppler#3283). The bound is ``dp_dll_steps_max_out``: ``segments x
    min(n, floor(2 n / P) + 1)`` with ``P = sf x sps`` the period in samples.
    """
    p = SF * SPS
    rng = np.random.default_rng(4)
    x = (rng.normal(size=3 * p) + 1j * rng.normal(size=3 * p)).astype(
        np.complex64
    )
    code = _code()
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    ref = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=4)
    assert len(d.steps(x[:p])) == 0  # the wrap is seen a sample later
    last = d.steps(x[p : p + 1])  # the one sample that closes the period
    assert len(last) == 4
    np.testing.assert_array_equal(last, ref.steps(x[: p + 1]))  # bit for bit
    for n in (0, 1, p - 1, p, 10 * p + 3):
        want = 4 * min(n, int(2 * n // p) + 1)
        assert d.steps_max_out(n) == want, n
    with pytest.raises(ValueError, match="need >="):
        d.steps(x[:1], out=np.zeros(1, dtype=np.complex64))

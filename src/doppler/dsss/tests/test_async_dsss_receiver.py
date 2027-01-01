"""AsyncDsssReceiver: search -> hand-off -> CarrierAcquisition refine ->
per-code-period Costas/Dll/RateConverter/MpskReceiver track, one object --
the production C port of the validated Python prototype's own search ->
refine -> track pipeline (validated in the coupled-despreader, freq-refine,
and end-to-end acquisition prototypes). See
`~/.claude/plans/crystalline-knitting-hopper.md` for the design.

Uses the specification's own Gold-1023/3.069Mcps/2700bps geometry and 500
Hz/s Doppler ramp throughout -- the genuinely-async (~1.111 periods/symbol)
data-clock
relationship this whole story's own architecture exists to handle. Like
`DsssReceiver` (a frame/push object, not a simple block-`execute` shape),
the state-serialization round trip is bespoke here rather than in the
generic `test_state_serialization.py` matrix.
"""

import json

import numpy as np
import pytest

from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    ReceiverStatus,
)
from doppler.telemetry import EventLog, MemoryCapture, Telemetry
from doppler.tests._oom import linux_only, run_capped
from doppler.track import MpskReceiver
from doppler.track.tests._mpsk_rx_harness import detect_alignment
from doppler.wfm import Ccsds415Frame, Gold

SF = 1023
CHIP_RATE = 3.069e6
SYM_RATE = 2700.0  # chip_rate/(sf*sym_rate) ~= 1.111 periods/symbol --
# deliberately NOT an integer, the specification's own genuinely-async clock.
# (docs/design/async-dsss-receiver.md)
SPC = 2
FS = CHIP_RATE * SPC
TE = SF * SPC
TSYM = FS / SYM_RATE
RATE_HZ_PER_S = 500.0  # the specification's corrected worst case
PRE_SILENCE = TE * 5 + 3
N_SYM = 2430

CODE = np.asarray(Gold().generate(SF)).astype(np.uint8)
_CSIGN = np.where(CODE & 1, -1.0, 1.0)


def _make_ramp_signal(cn0_dbhz, seed, n_sym=N_SYM):
    rng = np.random.default_rng(seed)
    n = int(n_sym * TSYM) + 4 * TE
    idx = np.arange(n)
    data = (rng.integers(0, 2, n_sym + 4) * 2 - 1).astype(float)
    si = np.clip(np.floor(idx / TSYM).astype(int), 0, len(data) - 1)
    cph = (idx // SPC) % SF
    t = idx / FS
    ph = 2.0 * np.pi * (0.5 * RATE_HZ_PER_S * t * t)
    sig = data[si] * _CSIGN[cph] * np.exp(1j * ph)
    amp_snr = np.sqrt(10.0 ** (cn0_dbhz / 10.0) / FS)
    sigma = 1.0 / amp_snr
    total_n = PRE_SILENCE + n
    noise = (sigma / np.sqrt(2.0)) * (
        rng.standard_normal(total_n) + 1j * rng.standard_normal(total_n)
    )
    x = np.concatenate([np.zeros(PRE_SILENCE), sig]).astype(
        np.complex64
    ) + noise.astype(np.complex64)
    return x, data


#: A scene with no RF carrier, no frame and no rate, whose receiver holds on.
BASEBAND = {
    "carrier_freq_hz": 0.0,
    "fade_hold_s": 0.0,
    "reacquire": False,
    "doppler_rate": 0.0,
    "frame": None,
}


def _ber(syms, data):
    """Bit error rate over the back half, by the shared BER meter.

    NaN when the meter refuses, the data not being in the symbols, and NaN
    is under no limit. The refine consumes symbols before the first one is
    decided -- about 16 per block at this geometry, and the dwell is floored
    at seven blocks (#1265) -- so the lag is detected within 200 symbols.
    """
    lo = len(syms) // 2
    sent = (data < 0).astype(np.uint8)  # +1 is BPSK's symbol 0
    meter = detect_alignment(syms, sent, 2, lo, lag_span=200, n_marker=128)
    if meter is None or not meter.score(syms, lo=lo, hi=len(syms)):
        return float("nan")
    return meter.errors / meter.symbols


def _new_receiver(cn0_dbhz, **kwargs):
    kwargs.setdefault("cn0_dbhz", cn0_dbhz)
    kwargs.setdefault("doppler_uncertainty", 500.0)
    kwargs.setdefault("segments", 4)
    kwargs.setdefault("sps", 8)
    for name, value in BASEBAND.items():
        kwargs.setdefault(name, value)
    return AsyncDsssReceiver(
        CODE,
        chip_rate=CHIP_RATE,
        symbol_rate=SYM_RATE,
        sample_rate=FS,
        **kwargs,
    )


def _feed(rx, x):
    out = [rx.steps(x[pos : pos + TE]) for pos in range(0, len(x) - TE, TE)]
    out = [s for s in out if len(s)]
    return np.concatenate(out) if out else np.zeros(0, np.complex64)


def _noise(n, cn0_dbhz, seed):
    rng = np.random.default_rng(seed)
    sigma = 1.0 / np.sqrt(10.0 ** (cn0_dbhz / 10.0) / FS)
    return (
        (sigma / np.sqrt(2.0))
        * (rng.standard_normal(n) + 1j * rng.standard_normal(n))
    ).astype(np.complex64)


# ── Seeded from outside ──────────────────────────────────────────────────────
# (docs/design/async-dsss-receiver.md §11.1)


@pytest.mark.parametrize("chip_phase", [-0.5, float(SF), float("nan")])
def test_seed_refuses_a_phase_outside_the_code(chip_phase):
    rx = _new_receiver(70.0)
    with pytest.raises(ValueError, match="seed refused"):
        rx.seed(chip_phase, 0.0, 70.0)
    assert rx.lifecycle == "searching"
    rx.seed(float(SF) - 0.5, 0.0, 70.0)  # the last chip is inside
    assert rx.refining == 1


def test_seed_beats_its_own_search():
    x, data = _make_ramp_signal(70.0, seed=21)
    rx = _new_receiver(70.0)
    rx.seed(0.0, 0.0, 70.0)
    assert rx.refining == 1
    syms = _feed(rx, x[PRE_SILENCE:])
    assert rx.tracking == 1
    assert _ber(syms, data) < 0.05
    rx.reset()
    assert rx.lifecycle == "searching"


# ── The release rule ─────────────────────────────────────────────────────────
# (docs/design/async-dsss-receiver.md §11.2)


def _feed_until_lost(rx, x, chunk):
    """Feed in chunks; return (lost, both_down_run) where the run is the
    receiver's own book -- consecutive samples with both flags down -- kept
    from outside, at the moment lost first reads 1 (or at the end)."""
    run = 0
    for pos in range(0, len(x), chunk):
        rx.steps(x[pos : pos + chunk])
        take = min(chunk, len(x) - pos)
        run = 0 if (rx.code_locked or rx.symbol_locked) else run + take
        if rx.lost:
            return True, run
    return False, run


def test_lost_after_switch_off_then_reset_to_searching():
    x, _data = _make_ramp_signal(70.0, seed=21)
    confirm_s = 0.02
    off = _noise(int(0.2 * FS), 70.0, seed=99)

    rx = _new_receiver(70.0, fade_hold_s=confirm_s)
    rx.seed(0.0, 0.0, 70.0)
    _feed(rx, x[PRE_SILENCE:])
    assert (rx.tracking, rx.code_locked, rx.locked, rx.lost) == (1, 1, 1, 0)

    lost, run = _feed_until_lost(rx, off, 4096)
    assert lost
    assert run > confirm_s * FS  # not a sample before the interval
    assert rx.tracking == 0

    # Lost is inert until reset(): samples discarded, seed refused, state in
    # the blob, and reset() hands the object back searching.
    chip_before = rx.chip_phase
    assert len(rx.steps(x[PRE_SILENCE : PRE_SILENCE + 4 * TE])) == 0
    assert rx.lost == 1
    assert rx.chip_phase == chip_before
    with pytest.raises(ValueError, match="seed refused"):
        rx.seed(0.0, 0.0, 70.0)
    rx2 = _new_receiver(70.0, fade_hold_s=confirm_s)
    rx2.set_state(rx.get_state())
    assert rx2.lost == 1
    rx.reset()
    assert (rx.lost, rx.lifecycle) == (0, "searching")
    rx.seed(0.0, 0.0, 70.0)
    assert rx.refining == 1


def test_fade_hold_zero_never_releases():
    x, _data = _make_ramp_signal(70.0, seed=21)
    off = _noise(int(0.2 * FS), 70.0, seed=99)
    rx = _new_receiver(70.0, fade_hold_s=0.0)
    rx.seed(0.0, 0.0, 70.0)
    _feed(rx, x[PRE_SILENCE:])
    assert rx.tracking == 1
    lost, run = _feed_until_lost(rx, off, 4096)
    assert not lost
    assert run > 0.05 * FS  # the flags did drop; the rule was off
    assert (rx.tracking, rx.lost) == (1, 0)


def test_reacquire_needs_a_release_interval():
    # Its release is the only way back to searching: one that never fires
    # is refused, not accepted as a silent no-op.
    msg = "at least one sample long with reacquire on"
    with pytest.raises(ValueError, match=msg):
        _new_receiver(70.0, fade_hold_s=0.0, reacquire=True)
    with pytest.raises(ValueError, match=msg):  # rounds to zero samples
        _new_receiver(70.0, fade_hold_s=1e-9, reacquire=True)
    _new_receiver(70.0, fade_hold_s=0.02, reacquire=True)


def test_an_unsizable_carrier_lock_is_refused():
    # A design C/N0 at which no carrier-lock count up to 10^7 updates
    # detects at Pd 0.99 is refused, in the receiver and in the pool,
    # with the message naming the fix; a sized one reads its count.
    code = np.asarray(Gold().generate(SF)).astype(np.uint8)
    kw = {"chip_rate": CHIP_RATE, "symbol_rate": SYM_RATE, "sample_rate": FS}
    kw["frame"] = None
    msg = "cn0_dbhz is 1 dB-Hz, too low to build this receiver for"
    with pytest.raises(ValueError, match=msg):
        AsyncDsssReceiver(code, cn0_dbhz=1.0, **kw)
    with pytest.raises(ValueError, match=msg):
        AsyncDsssPool(code, n_receivers=2, threads=1, cn0_dbhz=1.0, **kw)
    rx = AsyncDsssReceiver(code, cn0_dbhz=40.0, **kw)
    assert rx.carrier_lock_n_noncoh >= 2
    assert rx.status().carrier_lock_n_noncoh == rx.carrier_lock_n_noncoh


def test_refine_false_needs_a_deep_search():
    # refine=False hands a seed straight to tracking, which holds only on
    # a search at least 1 / bn code periods deep: one epoch deep is
    # refused, in the receiver and in the pool it builds them for.
    code = np.asarray(Gold().generate(SF)).astype(np.uint8)
    kw = {"chip_rate": CHIP_RATE, "symbol_rate": SYM_RATE, "sample_rate": FS}
    msg = "with refine off the search has to be deeper than this design gives"
    with pytest.raises(ValueError, match=msg):
        AsyncDsssReceiver(code, frame=None, refine=False, **kw)
    with pytest.raises(ValueError, match=msg):
        AsyncDsssPool(
            code, n_receivers=2, threads=1, frame=None, refine=False, **kw
        )
    frame = Ccsds415Frame(1, gap_sym=270)  # 0.1 s of code alone
    rx = AsyncDsssReceiver(code, frame=frame, refine=False, **kw)
    assert rx.coherent_bins >= 25
    rx.seed(chip_phase=512.25, doppler_hz_est=-150.0, cn0_dbhz_est=48.0)
    assert (rx.tracking, rx.refining, rx.doppler_hz) == (1, 0, -150.0)
    AsyncDsssPool(
        code, n_receivers=2, threads=1, frame=frame, refine=False, **kw
    )


def test_symbol_of_at_least_a_code_period():
    # The carrier loop forms its error on the code-period window, which is
    # free of data transitions only while a symbol spans a code period: a
    # shorter symbol is refused, in the receiver and the pool.
    code = np.asarray(Gold().generate(SF)).astype(np.uint8)
    kw = {"chip_rate": CHIP_RATE, "sample_rate": FS, "frame": None}
    AsyncDsssReceiver(code, symbol_rate=SYM_RATE, **kw)
    AsyncDsssPool(code, n_receivers=2, threads=1, symbol_rate=SYM_RATE, **kw)
    short = 2.0 * CHIP_RATE / SF  # two symbols a code period
    msg = "a symbol lasts at least one code period"
    with pytest.raises(ValueError, match=msg):
        AsyncDsssReceiver(code, symbol_rate=short, **kw)
    with pytest.raises(ValueError, match=msg):
        AsyncDsssPool(code, n_receivers=2, threads=1, symbol_rate=short, **kw)


def test_lifecycle_walks_every_state():
    # `lifecycle` names each state the receiver passes through, in order:
    # it searches, refines, tracks, and -- with the release rule armed and
    # the emitter gone -- is lost.
    x, _data = _make_ramp_signal(70.0, seed=21)
    off = _noise(int(0.25 * FS), 70.0, seed=99)
    rx = _new_receiver(70.0, fade_hold_s=0.02)
    seen = [rx.lifecycle]
    for block in (x, off):
        for pos in range(0, len(block) - TE, TE):
            rx.steps(block[pos : pos + TE])
            if rx.lifecycle != seen[-1]:
                seen.append(rx.lifecycle)
    assert seen == ["searching", "refining", "tracking", "lost"]


def test_reacquire_returns_to_searching_never_lost():
    # The pool's release (async-dsss-receiver.md section 10): the
    # emitter gone past the interval, the receiver searches again by
    # itself, with no reset(). The behavior's own test is the C one; this
    # is the keyword reaching it.
    x, _data = _make_ramp_signal(70.0, seed=21)
    off = _noise(int(0.25 * FS), 70.0, seed=99)
    rx = _new_receiver(70.0, fade_hold_s=0.02, reacquire=True)
    _feed(rx, x)
    assert rx.tracking == 1
    states = set()
    for pos in range(0, len(off), 4096):
        rx.steps(off[pos : pos + 4096])
        states.add(rx.lifecycle)
    assert "lost" not in states
    assert "searching" in states


# ── The status record ────────────────────────────────────────────────────────
# (docs/design/async-dsss-receiver.md §11.3)


def test_status_record_is_the_getters_other_face():
    x, _data = _make_ramp_signal(70.0, seed=21)
    rx = _new_receiver(70.0, fade_hold_s=0.02)
    st = rx.status()
    assert isinstance(st, ReceiverStatus)
    assert (st.state, st.doppler_hz, st.code_locked, st.locked) == (
        0,
        0.0,
        0,
        0,
    )
    assert (st.state_samples, st.both_down_samples) == (0, 0)

    rx.seed(12.5, -321.0, 48.0)
    st = rx.status()
    assert st.state == 1
    assert st.doppler_hz == pytest.approx(-321.0)
    assert st.cn0_dbhz_est == 48.0
    rx.reset()

    rx.seed(0.0, 0.0, 70.0)
    _feed(rx, x[PRE_SILENCE:])
    st = rx.status()
    assert st.state == 2
    assert (st.code_locked, st.symbol_locked, st.locked) == (1, 1, 1)
    # The signal is a 500 Hz/s ramp: the carrier flag must hold on it too.
    assert (st.carrier_locked, rx.symbol_locked, rx.locked) == (1, 1, 1)
    assert st.chip_phase == rx.chip_phase
    assert st.code_rate == rx.code_rate
    assert st.lock_metric == rx.lock_metric
    assert st.lock_threshold == rx.lock_threshold
    assert st.car_last_error == rx.car_last_error
    assert st.mpsk_last_error == rx.mpsk_last_error
    assert st.state_samples > 0
    assert st.both_down_samples == 0
    # The live estimate follows the ramp: 500 Hz/s for the signal's duration
    # (2430 symbols at 2700 sym/s is ~0.9 s, so ~450 Hz). The seed-time
    # property is the refined seed and stays near 0.
    t_end = (len(x) - PRE_SILENCE) / FS
    assert st.doppler_hz == pytest.approx(RATE_HZ_PER_S * t_end, abs=30.0)
    assert abs(rx.doppler_hz) < 100.0

    off = _noise(int(0.2 * FS), 70.0, seed=99)
    lost, _run = _feed_until_lost(rx, off, 4096)
    assert lost
    st = rx.status()
    assert st.state == 4
    assert st.both_down_samples > 0.02 * FS


@pytest.mark.parametrize("cn0_dbhz", [50.0, 60.0, 70.0, 80.0])
def test_every_lock_flag_holds_on_a_ramp_at_any_level(cn0_dbhz):
    """A strong signal must not be asked for more than the ramp leaves.

    Each lock block is sized at the C/N0 the receiver is told, and a strong
    one needs only a look or two, whose threshold is near 1. The loops' steady
    lag on a 500 Hz/s ramp keeps a statistic under that, so a flag could stay
    down on a signal that decodes. Told and given the same level, all five are
    up on every push of the last quarter. Without the least block length the
    carrier flag is down at 70 dB-Hz.
    """
    x, _data = _make_ramp_signal(cn0_dbhz, seed=21)
    rx = _new_receiver(cn0_dbhz)
    rx.seed(0.0, 0.0, cn0_dbhz)
    x = x[PRE_SILENCE:]
    start = len(x) * 3 // 4 // TE * TE
    for pos in range(0, start, TE):
        rx.steps(x[pos : pos + TE])
    down = set()
    for pos in range(start, len(x) - TE, TE):
        rx.steps(x[pos : pos + TE])
        st = rx.status()
        down |= {
            name
            for name in (
                "code_locked",
                "carrier_locked",
                "demod_carrier_locked",
                "symbol_locked",
                "sync_locked",
                "locked",
            )
            if not getattr(st, name)
        }
    assert down == set()


def test_create_defaults():
    rx = _new_receiver(55.0)
    assert rx.tracking == 0
    assert rx.refining == 0
    assert rx.segments == 4
    assert rx.sps == 8
    # `n` lands in MpskReceiver's `m_out` slot, and the cascade rebuild
    # changed what that means: it is terminal outputs per symbol now, not
    # the retired NDA arm's dumps per symbol, so it is derived as the
    # coherent-bound default (8) rather than the old "largest divisor of
    # sps in {4,2,1}" (which gave 4 here and did not decode at all).
    assert rx.n == 8
    assert rx.chip_phase == 0.0


def test_only_signal_params_required():
    """code/chip_rate/symbol_rate are the only required constructor args --
    everything else defaults (the refine_* tuning defaults to freq_refine.
    refine_seed_carrier_acq()'s own already-validated recipe)."""
    rx = AsyncDsssReceiver(
        CODE, chip_rate=CHIP_RATE, symbol_rate=SYM_RATE, frame=None
    )
    assert rx.tracking == 0
    assert rx.segments == 4
    assert rx.sps == 8


def test_context_manager():
    with _new_receiver(55.0) as rx:
        assert rx.tracking == 0


def _stream(rx, x, chunk=TE):
    syms = []
    for pos in range(0, len(x) - chunk, chunk):
        out = rx.steps(x[pos : pos + chunk])
        if len(out):
            syms.append(out)
    return np.concatenate(syms) if syms else np.zeros(0, dtype=np.complex64)


def test_acquires_refines_and_decodes():
    """A moderately-stressed Es/N0 (NOT the specification's own literal 5dB
    floor -- see
    test_spec_floor_reaches_tracking_but_may_not_decode()'s own docstring
    for why) proves this object's own new machinery -- the refine stage's
    CarrierAcquisition-based frequency estimate and the per-code-period
    (not per-partial) carrier cadence -- correctly closes the loop and
    decodes under a genuine 500 Hz/s Doppler RAMP with async data."""
    esn0_db = 20.0
    cn0_dbhz = esn0_db + 10.0 * np.log10(SYM_RATE)
    x, data = _make_ramp_signal(cn0_dbhz, seed=21)
    rx = _new_receiver(cn0_dbhz)

    syms = _stream(rx, x)

    assert rx.tracking == 1
    assert rx.refining == 0
    assert len(syms) > N_SYM // 2
    assert rx.cn0_dbhz_est > 0.0

    ber = _ber(syms, data)
    assert ber < 0.01, f"expected a clean decode, got ber={ber}"


@pytest.mark.parametrize("db", [-30.0, -15.0, 15.0, 30.0])
def test_absolute_level_invariance(db):
    """Decisions are invariant to the absolute input level.

    Every stage of the receiver keys off a ratio, not an absolute magnitude:
    the acquisition detector is CFAR (test statistic normalised by its own
    measured noise), the code loop's discriminator is
    ``(|E|^2-|L|^2)/(|P|^2+eps)``, the pre-despread Costas is ``|P|``-
    normalised, and the symbol-lock metric is ``(I^2-Q^2)/(I^2+Q^2)``. So
    scaling the whole capture by a constant gain must not move a single
    decoded bit.

    This used to say "an AGC-free front end", and that is no longer true:
    the embedded ``MpskReceiver`` now carries the one cascade AGC (its
    ``agc`` argument is 1 here), because its TIMING detector normalises by a
    slope computed for a unit-amplitude stream. The invariance claim is
    unaffected -- it never rested on the absence of a level loop, only on
    every DECISION being a ratio -- but the reason quoted above is no longer
    the whole reason, and a level loop that is doing its job can only help.
    Stronger still, the output is level-
    *independent*, not merely decision-invariant: the despread symbol is
    normalised, so the recovered constellation comes out at the SAME
    magnitude regardless of input gain (scaling in does NOT scale out).
    (Measured directly, the decode stays invariant from roughly -200 dB to
    +200 dB, where the absolute ``DP_DLL_EPS`` floor and float32 overflow
    eventually bite; +/-30 dB is deep in that flat interior.)

    **What this asserts is invariant DECISIONS and an invariant output
    LEVEL, not a bit-identical constellation** -- it used to assert the
    latter, and the cascade rebuild made that unachievable rather than
    merely untrue. A hysteretic lock decision sits downstream of a float32
    polyphase datapath, and a non-power-of-two gain perturbs that datapath
    in its last bits. Wherever the lock metric passes close to
    ``lock_thresh``, those last bits decide which symbol the decision fires
    on, and the two runs then follow slightly different loop trajectories
    for the rest of the stream. (This described the ``acq_to_track``
    handover when it was written; that is gone, but the DSSS receiver's own
    search-vs-track routing is the same shape and the argument stands.)

    Measured at Es/N0 = 20 dB: the streams agree to ~1e-6 up to a
    divergence symbol (~450 at -30 dB,
    ~2025 at +15 dB, none within the stream at +30 dB -- the timing is
    chaotic, not monotone in gain), and differ by up to ~0.25 of the
    constellation radius after it, while **every** real-part sign still
    matches and the mean magnitude moves by ~1e-3 relative. So the physical
    property holds exactly and only exact reproducibility is gone. Do not
    re-tighten this to ``allclose`` without first making the decision
    itself level-exact."""
    esn0_db = 20.0
    cn0_dbhz = esn0_db + 10.0 * np.log10(SYM_RATE)
    x, _data = _make_ramp_signal(cn0_dbhz, seed=21)
    ref = _stream(_new_receiver(cn0_dbhz), x)
    assert len(ref) > N_SYM // 2  # a real decode to compare against

    g = np.complex64(10.0 ** (db / 20.0))
    scaled = _stream(_new_receiver(cn0_dbhz), (x * g).astype(np.complex64))

    assert len(scaled) == len(ref)  # identical acquisition/refine timing
    # Identical DECODED BITS at any absolute level -- BPSK data rides the
    # real axis, so this is the decision-invariance claim itself, and it
    # holds with zero differences. (The quadrature sign is not asserted: for
    # BPSK it is noise about zero, so its sign is decided by the last bits
    # of a float32 datapath and carries no information.)
    assert np.array_equal(np.sign(scaled.real), np.sign(ref.real))
    # normalised output: the recovered symbols are level-INDEPENDENT (same
    # magnitude in, out), not scaled by the input gain.
    #
    # rtol is 3e-3 because that is where the measurement sits, not because a
    # tighter one failed: at Es/N0 = 20 dB the relative move is 1.454e-4 at
    # -30, -15 and +15 dB (identical to eight digits -- those three converge
    # to the same trajectory) and 1.002e-3 at +30 dB. Not monotone in gain,
    # for the chaotic-divergence reason in the docstring. 3e-3 leaves 3x on
    # the worst case; a real level leak would be ~10^(db/20), five orders up.
    assert np.isclose(np.abs(scaled).mean(), np.abs(ref).mean(), rtol=3e-3), (
        "output level moved with input level -- the despread normalisation"
    )


def test_extreme_high_snr_stays_stable():
    """Noiseless input must not destabilise a receiver designed at 20 dB.

    The fast twin of the `async_dsss_receiver` characterization, which
    sweeps Es/N0 from 20 to 200 dB over several seeds at full length (`make
    characterize`) -- that sweep is a stress test, not a per-push contract,
    and at ~5.5 M samples a trial it was among the slowest tests under
    coverage. This keeps the one point that IS the failure mode, a noise
    estimate collapsing toward zero, on every push: 200 dB (effectively
    noiseless), a third of the capture, still enough to lock and decode.
    """
    from doppler.dsss.tests.characterization.async_dsss_receiver.characterize import (  # noqa: E501
        run_trial,
        stable,
    )

    r = run_trial(200.0, seed=21, n_sym=N_SYM // 3)
    assert r["finite"], "inf/NaN at 200 dB: a denominator collapsed"
    assert stable(r), r


def test_spec_floor_reaches_tracking_but_may_not_decode():
    """The specification's own literal Es/N0=5dB floor. Direct measurement
    while building this object found the ALREADY-SHIPPED, already-validated
    `DsssReceiver` fails to decode (BER~0.43, lock~0.55) at this exact
    Es/N0 even given a trivial STATIC ZERO Doppler offset -- no frequency
    estimation error at all, coarse or refined. So this object cannot be
    expected to decode at the specification's literal floor either (task
    #99's own
    "leading remaining candidate, not yet directly inspected: Acquisition's
    own hit quality" -- not a Doppler-estimation problem this object's
    refine stage could fix). This test checks only what THIS object's own
    refine stage is actually responsible for: the state machine reaches
    tracking (never stalls) and produces a finite Doppler estimate."""
    esn0_db = 5.0
    cn0_dbhz = esn0_db + 10.0 * np.log10(SYM_RATE)
    x, _data = _make_ramp_signal(cn0_dbhz, seed=21)
    rx = _new_receiver(cn0_dbhz)

    _stream(rx, x)

    assert rx.tracking == 1
    assert np.isfinite(rx.doppler_hz)


def test_give_up_cap_never_stalls():
    """CarrierAcquisition cannot possibly reach a detection off a single
    block (refine_max_n_blocks=1, refine_sequential=True so this is
    genuinely the CFAR test's own give-up bound) regardless of signal
    strength -- the refine stage must give up and start tracking with the
    unrefined coarse estimate rather than stall forever."""
    cn0_dbhz = 70.0
    x, _data = _make_ramp_signal(cn0_dbhz, seed=9)
    rx = _new_receiver(
        cn0_dbhz,
        refine_n_fft=16,
        refine_zero_pad=4,
        refine_sequential=True,
        refine_max_n_blocks=1,
    )

    _stream(rx, x)

    assert rx.refining == 0
    assert rx.tracking == 1


@pytest.mark.parametrize("refine_n_fft", [1, 2])
def test_a_refine_block_below_three_does_not_abort(refine_n_fft):
    """refine_n_fft is the carrier estimator's block. At 1 or 2 it floored
    at 2, whose Hann window was then the symmetric [0, 0]: PSD refused that
    window, the estimator's create returned NULL, and this receiver -- which
    builds the estimator under dp_xnn at its first refine -- aborted the
    process (#1959). The block is floored at 3 now (and PSD's periodic Hann
    is [0, 1] at 2, #2053), so the refine runs; capped at a few blocks it
    gives up into tracking with a finite carrier estimate."""
    cn0_dbhz = 70.0
    x, _data = _make_ramp_signal(cn0_dbhz, seed=9)
    rx = _new_receiver(
        cn0_dbhz, refine_n_fft=refine_n_fft, refine_max_n_blocks=64
    )
    saw_refine = False
    for pos in range(0, len(x) - TE, TE):
        rx.steps(x[pos : pos + TE])
        saw_refine |= bool(rx.refining)
    assert saw_refine  # the estimator was built, mid-stream
    assert (rx.refining, rx.tracking) == (0, 1)
    assert np.isfinite(rx.doppler_hz)


@pytest.mark.parametrize("rate", [float("nan"), float("inf")])
def test_a_non_finite_symbol_rate_is_refused(rate):
    """The symbol rate becomes the carrier estimator's sample rate, which
    PSD refuses unless finite; the estimator is built under dp_xnn, where a
    NULL aborts, so the receiver refuses it at create instead (#1959)."""
    msg = r"symbol_rate is .* and must be above 0"
    with pytest.raises(ValueError, match=msg):
        AsyncDsssReceiver(
            CODE,
            chip_rate=CHIP_RATE,
            symbol_rate=rate,
            sample_rate=FS,
            cn0_dbhz=70.0,
            frame=None,
        )


def test_reset_returns_to_searching():
    x, _data = _make_ramp_signal(70.0, seed=21)
    rx = _new_receiver(70.0)
    for pos in range(0, len(x) - TE, TE):
        rx.steps(x[pos : pos + TE])
        if rx.tracking:
            break
    assert rx.tracking == 1

    rx.reset()
    assert rx.tracking == 0
    assert rx.refining == 0
    assert rx.chip_phase == 0.0


def test_state_roundtrip_while_tracking():
    x, _data = _make_ramp_signal(70.0, seed=21)
    rx = _new_receiver(70.0)
    for pos in range(0, len(x) - TE, TE):
        rx.steps(x[pos : pos + TE])
        if rx.tracking:
            break
    assert rx.tracking == 1

    blob = rx.get_state()
    rx2 = _new_receiver(70.0)
    rx2.set_state(blob)
    assert rx2.tracking == 1
    assert rx2.chip_phase == pytest.approx(rx.chip_phase)
    assert rx2.segments == rx.segments
    assert rx2.sps == rx.sps

    with pytest.raises(ValueError):
        rx2.set_state(b"\x00" * len(blob))

    with pytest.raises(TypeError):
        rx2.set_state("not bytes")


def test_state_roundtrip_while_refining():
    x, _data = _make_ramp_signal(70.0, seed=21)
    rx = _new_receiver(70.0)
    for pos in range(0, len(x) - TE, TE):
        rx.steps(x[pos : pos + TE])
        if rx.refining:
            break
    assert rx.refining == 1

    blob = rx.get_state()
    rx2 = _new_receiver(70.0)
    rx2.set_state(blob)
    assert rx2.refining == 1
    assert rx2.tracking == 0


def test_state_roundtrip_while_searching():
    rx = _new_receiver(70.0)
    blob = rx.get_state()
    rx2 = _new_receiver(70.0)
    rx2.set_state(blob)
    assert rx2.tracking == 0
    assert rx2.refining == 0


def test_telemetry_reports_every_loop_and_survives_a_reseed():
    """set_telemetry, through the capsule: every loop's output reports
    under the prefix while tracking, and keeps reporting after reset() and
    a new seed rebuild the chain; None detaches. The search's probes
    register too."""
    tlm = Telemetry(1 << 17)
    x, _data = _make_ramp_signal(70.0, seed=21, n_sym=400)
    rx = _new_receiver(70.0)
    rx.set_telemetry(tlm, "rx")
    outputs = (
        "rx.car.freq",
        "rx.code.rate",
        "rx.demod.car.e",
        "rx.demod.sync.rate",
    )
    assert set(outputs) <= set(tlm.probe_names)
    assert "rx.acq.stat" in tlm.probe_names
    n_probes = tlm.probe_count
    for _ in range(2):  # the second pass runs on a rebuilt chain
        rx.reset()
        rx.seed(0.0, 0.0, 70.0)
        _feed(rx, x[PRE_SILENCE:])
        assert rx.tracking == 1
        got = tlm.read_dict()
        for name in outputs:
            assert len(got[name]) > 0, name
        assert tlm.probe_count == n_probes  # the same names, the same ids

    rx.set_telemetry(None, "rx")
    rx.reset()
    rx.seed(0.0, 0.0, 70.0)
    _feed(rx, x[PRE_SILENCE:])
    got = tlm.read_dict()
    assert all(len(got[name]) == 0 for name in outputs)


def test_cn0_now_is_the_probe_and_the_signals():
    """``cn0_dbhz_now`` is the code lock's newest reading.

    It is 0 before there is a signal to measure, the number the ``cn0`` probe
    reports while tracking, and on average the signal's own C/N0, which the
    search's ``cn0_dbhz_est`` is not held to."""
    rx = _new_receiver(50.0)
    assert rx.cn0_dbhz_now == 0.0
    tlm = Telemetry(1 << 17)
    rx.set_telemetry(tlm, "rx")
    x, _data = _make_ramp_signal(50.0, seed=21, n_sym=1200)
    rx.seed(0.0, 0.0, 47.0)
    read = []
    for start in range(PRE_SILENCE, len(x), TE):
        rx.steps(x[start : start + TE])
        now = rx.cn0_dbhz_now
        probe = tlm.read_dict()["rx.cn0"]
        if not rx.tracking:
            assert now == 0.0
        elif len(probe):
            assert now == pytest.approx(float(probe[-1]), abs=1e-4)
            read.append(now)
    assert len(read) > 50
    assert rx.cn0_dbhz_est == 47.0
    assert np.mean(read) == pytest.approx(50.0, abs=1.0)
    rx.reset()
    assert rx.cn0_dbhz_now == 0.0


def test_an_event_is_on_its_sample_of_the_recording(tmp_path):
    """A SigMF recording of the receiver's input, pushed in uneven blocks: the
    annotation of a change of state is on the sample that brought it about. A
    receiver given the recording up to and with that sample is in the new
    state, and one given it up to that sample is not. Sabotage: the events on
    their block's first sample -> red."""
    x, _data = _make_ramp_signal(70.0, seed=21, n_sym=200)
    x.tofile(tmp_path / "rx.sigmf-data")
    rx = _new_receiver(70.0)
    tlm = Telemetry()
    rx.set_telemetry(tlm, "rx")
    pos = k = 0
    with MemoryCapture(tlm, 30_000, None) as cap:
        while pos < len(x):
            block = x[pos : pos + (k * 7919) % 30_000 + 1]
            tlm.set_now(pos)
            rx.steps(block)
            pos, k = pos + len(block), k + 1
    n, state = cap.read_dict(index=True)["rx.state"]
    names = {1: "refining", 2: "tracking"}
    log = EventLog(tmp_path / "rx.events")
    log.set_dataset("rx.sigmf-data")
    for k in np.flatnonzero(np.diff(state)) + 1:
        log.append(int(n[k]), names[int(state[k])])
    log.finalize(str(tmp_path / "rx.sigmf-meta"), fs=FS)
    log.close()

    meta = json.loads((tmp_path / "rx.sigmf-meta").read_text("utf-8"))
    recording = np.fromfile(
        tmp_path / meta["global"]["core:dataset"], np.complex64
    )
    notes = meta["annotations"]
    assert [a["core:label"] for a in notes] == ["refining", "tracking"]
    for a in notes:
        at = a["core:sample_start"]
        with_it, without = _new_receiver(70.0), _new_receiver(70.0)
        with_it.steps(recording[: at + 1])
        without.steps(recording[:at])
        assert with_it.lifecycle == a["core:label"]
        assert without.lifecycle != a["core:label"]


# set_telemetry first attaches the loops to a scratch context, whose ring
# is a mapping of its own (DP_DECLARE_BUFFER), and the searcher's attach
# builds a scratch of its own. The whole attach needs about 13 to 16 KiB
# (measured: it fails at every cap up to 12 KiB above the process's size and
# succeeds from 16 KiB), so a margin of mebibytes is not possible. A child
# process caps its address space 4 KiB and 8 KiB above its current size,
# where its own scratch fails and where the searcher's does: either way the
# attach must raise MemoryError with the manifest's DP_ERR_MEMORY message,
# not the ValueError of a bad prefix (doppler#2846). The 8 KiB case is the
# one the receiver once read as ValueError, swallowing the searcher's
# DP_ERR_MEMORY. Once the cap is lifted, the context holds no probe of the
# refused attach, and the same attach succeeds.
_TLM_OOM_SETUP = """
import numpy as np
from doppler.dsss import AsyncDsssReceiver
from doppler.telemetry import Telemetry
from doppler.wfm import Gold

code = np.asarray(Gold().generate(1023)).astype(np.uint8)
rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
                       sample_rate=6.138e6, doppler_uncertainty=500.0,
                       frame=None)
tlm = Telemetry(1 << 12)
"""
_TLM_OOM_AFTER = """
print(sum(p.startswith("rx.") for p in tlm.probe_names))
rx.set_telemetry(tlm, "rx")
print(sum(p.startswith("rx.") for p in tlm.probe_names) > 0)
"""


@linux_only
@pytest.mark.parametrize("margin", [4 << 10, 8 << 10])
def test_a_telemetry_attach_that_cannot_allocate_raises_memoryerror(
    margin: int,
) -> None:
    r = run_capped(
        _TLM_OOM_SETUP,
        'rx.set_telemetry(tlm, "rx")',
        headroom=margin,
        after=_TLM_OOM_AFTER,
    )
    assert r.returncode == 0, r.stderr[-2000:]
    assert r.stdout.splitlines() == [
        "MemoryError: set_telemetry: the attach could not allocate (its "
        "scratch context, or a loop's own); the receiver is unchanged",
        "0",
        "True",
    ]


def test_settle_time_is_the_carriers_and_the_timings():
    # The loop ahead of the despreader, then the timing loop's 519 symbols
    # (test_async_dsss_receiver_core.c measures the first), known before a
    # sample is fed. The demodulator's own carrier loop is off.
    rx = _new_receiver(40.0)
    timing = MpskReceiver(
        m=2, sps=8, m_out=4, bn_carrier=0.0, bn_timing=0.005
    ).settle_time
    assert timing == pytest.approx(519, abs=1)
    assert rx.settle_time > timing + 10

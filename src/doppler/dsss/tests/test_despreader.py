"""Integration tests for doppler.dsss.Despreader (Costas + DLL receiver)."""

import numpy as np
import pytest

from doppler.dsss import Despreader
from doppler.track.tests._mpsk_rx_harness import detect_alignment

SF, SPS = 127, 8
TSAMPS = SF * SPS


def _code(seed=1):
    return np.random.default_rng(seed).integers(0, 2, SF).astype(np.uint8)


def _signal(code, nper, periods_per_bit=1, f0=0.0, sigma=0.0, seed=3):
    """Continuous PN-spread BPSK x carrier (+ optional AWGN)."""
    rng = np.random.default_rng(seed)
    nbits = nper // periods_per_bit
    data = rng.integers(0, 2, nbits) * 2 - 1
    n = TSAMPS * nper
    rx = np.empty(n, np.complex64)
    cph = 0.0
    k = 0
    for p in range(nper):
        bit = data[p // periods_per_bit]
        for _ in range(TSAMPS):
            idx = int(cph % SF)
            rx[k] = bit * (-1.0 if code[idx] & 1 else 1.0)
            cph += 1.0 / SPS
            k += 1
    rx = rx * np.exp(2j * np.pi * f0 * np.arange(n))
    if sigma:
        rx = rx + (rng.normal(0, sigma, n) + 1j * rng.normal(0, sigma, n))
    return rx.astype(np.complex64), data


def _amb_ber(dec, truth):
    """Bit error rate up to a global inversion.

    Only for the tests whose loop pulls in from an UNSEEDED offset, where the
    pull-in alone picks the 0 or pi lock point. Polarity at a known phase is
    `test_bits_follow_one_minus_2b_at_a_known_phase`, scored raw.
    """
    err = int(np.sum(dec != truth))
    return min(err, len(dec) - err) / len(dec)


def _errors_at_detected_shift(dec, truth, settle, max_shift=1):
    """Bit errors past ``settle``, at a detected index shift of the bits.

    `bits()`'s very first hard decision comes from the DLL's first
    correlation dump, whose exact timing (code-period 0 vs 1) sits on a
    knife-edge during the loop's initial acquisition transient for some
    seeds -- sub-ULP arithmetic differences (compiler, optimization
    flags, architecture) can legitimately tip it either way, shifting
    every subsequent bit's index by one. That's not a demodulation
    error (values past the shift still line up exactly), so the shift is
    detected, on a marker of the data by the BER meter, and may be up to
    ``max_shift``; a refusal or a larger one fails.
    """
    soft = dec.astype(np.complex64)
    sent = (truth < 0).astype(np.uint8)  # +1 is BPSK's symbol 0
    meter = detect_alignment(soft, sent, 2, settle, lag_span=32, n_marker=64)
    assert meter is not None, "the data was not found in the bits"
    assert abs(meter.lag) <= max_shift
    assert meter.score(soft, lo=settle, hi=soft.size) > 100
    return meter.errors


def test_create_and_guard():
    assert Despreader(_code(), SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)


def test_context_manager_and_destroy():
    with Despreader(_code(), SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1):
        pass
    c = Despreader(_code(), SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    c.destroy()


def test_properties():
    c = Despreader(_code(), SPS, 0.001, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    assert c.norm_freq == pytest.approx(0.001)
    assert c.code_rate == pytest.approx(1.0)
    assert c.bn_carrier == pytest.approx(0.05)
    assert c.bn_code == pytest.approx(0.005)
    c.bn_carrier = 0.03
    c.bn_code = 0.004
    assert c.bn_carrier == pytest.approx(0.03)
    assert c.bn_code == pytest.approx(0.004)


def test_full_receiver_locks_and_despreads():
    code = _code()
    rx, data = _signal(code, 500, f0=5e-5, seed=3)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    sym = c.steps(rx)
    assert c.norm_freq == pytest.approx(5e-5, abs=1e-5)
    assert c.lock_metric > 0.9
    # both embedded verify-counted lock decisions are live in composition
    # (the carrier detector on the Costas metric EMA, and the DLL's
    # always-on CFAR detector fed by the composition-path noise tap)
    assert c.carrier_locked is True
    assert c.code_locked is True
    dec = np.where(sym[len(sym) // 2 :].real >= 0, 1, -1)
    assert _amb_ber(dec, data[len(sym) // 2 : len(sym)]) == 0.0


def test_code_loop_tracks_a_realistic_code_doppler_at_the_default_bandwidth():
    """The default code loop resolves a 20 ppm Doppler and holds the phase.

    The Despreader's code loop is one `Dll` segment at ``bn_code`` 0.005. A
    20 ppm code-rate offset (a good oscillator plus a few km/s of motion, so
    the realistic end of what a receiver sees) is a ramp of ``delta * SF`` =
    0.0025 chip per period at 127 chips, a quarter of the loop's natural
    frequency ``wn = 8 zeta bn / (4 zeta^2 + 1)`` = 0.0094 per period, so the
    loop pulls in unaided and must settle on it. Two things are held, and
    both are the use case rather than a fit to a reading:

    * the rate error is under a tenth of the Doppler itself. The code rate
      is what the loop exists to report, and a rate wrong by more than a
      tenth of the offset is a rate that does not say what the offset is;
      one phase-word step of the increment is ``tsamps * 2**-32`` = 0.012 of
      this Doppler, so the bound is eight steps of the increment's own
      resolution, not a figure read off a run;
    * the chip phase against the truth stays inside the discriminator's
      linear range, 0.25 chip, and the lock flag is up. The rate alone is
      not a lock: a loop can read the rate to a tenth and still walk off the
      code in phase, so the phase is held beside it.

    The failing case is the loop this replaced: its integral path was
    ``sf`` times the filter's contract, so the code loop ran about 58 times
    wider than its ``bn`` and hunted: at this geometry the rate error read
    +13.3, +3.6, -12.5 and +7.3 times the Doppler at 500, 1000, 2000 and
    3000 periods (36 or more times the bound) while the flag said locked.
    """
    from doppler.wfm import PN

    delta, nper = 2e-5, 3000
    code = np.asarray(PN(length=7, seed=1).generate(SF)).astype(np.uint8)
    csign = np.where(code & 1, -1.0, 1.0)
    data = np.asarray(PN(length=13, seed=9).generate(nper)).astype(int) * 2 - 1
    cph = np.arange(TSAMPS * nper) * (1 + delta) / SPS  # running chip phase
    rx = (np.repeat(data, TSAMPS) * csign[(cph % SF).astype(int)]).astype(
        np.complex64
    )
    # the seed is half a chip off the truth; every other argument is default
    c = Despreader(code, sps=SPS, init_norm_freq=0.0, init_chip=0.5)
    c.steps(rx)
    truth = (nper * SF * delta) % SF
    phase_err = ((c.code_phase - truth + SF / 2) % SF) - SF / 2
    assert c.code_locked is True
    assert abs(c.code_rate - (1.0 + delta)) < 0.1 * delta
    assert abs(phase_err) < 0.25


def test_fresh_receiver_is_unlocked():
    c = Despreader(_code(), SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    assert c.carrier_locked is False
    assert c.code_locked is False


def test_configure_carrier_lock_unreachable_threshold_never_locks():
    code = _code()
    rx, _ = _signal(code, 500, f0=5e-5, seed=3)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    c.configure_carrier_lock(up_thresh=2.0, down_thresh=1.9, n_up=1, n_down=1)
    c.steps(rx)
    assert c.carrier_locked is False
    # the code loop's own detector is untouched by the carrier reconfigure
    assert c.code_locked is True


def test_configure_code_lock_rejects_bad_pfa():
    c = Despreader(_code(), SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    with pytest.raises(ValueError):
        c.configure_code_lock(0.0, 20)
    with pytest.raises(ValueError):
        c.configure_code_lock(1.0, 20)


def test_configure_code_lock_tighter_pfa_raises_the_bar():
    # configure_code_lock(pfa, n_looks) forwards straight to the embedded
    # Dll's configure_lock: det_threshold_noncoherent(pfa, n_looks) grows as
    # pfa shrinks, so on a marginal (noisy) signal a much tighter pfa can
    # fail to lock where a looser pfa on the identical stream succeeds.
    code = _code()
    rx, _ = _signal(code, 500, f0=5e-5, sigma=12.0, seed=9)
    tight = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    tight.configure_code_lock(1e-30, 20)
    tight.steps(rx)
    loose = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    loose.configure_code_lock(1e-1, 20)
    loose.steps(rx)
    assert loose.code_locked is True
    assert tight.code_locked is False


def test_fll_assist_widens_pull_in():
    code = _code()
    f0 = 0.2 / TSAMPS  # 0.2 cycles/epoch — beyond the bare PLL
    rx, data = _signal(code, 700, f0=f0, seed=11)

    pll = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    pll.steps(rx)
    assert pll.lock_metric < 0.8
    assert pll.carrier_locked is False  # the decision agrees

    fll = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.03, 0.707, 0.5, 1)
    sym = fll.steps(rx)
    assert fll.norm_freq == pytest.approx(f0, abs=2e-5)
    assert fll.lock_metric > 0.9
    dec = np.where(sym[len(sym) // 2 :].real >= 0, 1, -1)
    assert _amb_ber(dec, data[len(sym) // 2 : len(sym)]) == 0.0


def test_hard_bits_periods_per_bit_1():
    code = _code()
    rx, data = _signal(code, 400, f0=4e-5, seed=17)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    c.steps(rx)  # prompts
    hb = c.bits(_signal(code, 400, f0=4e-5, seed=17)[0])  # fresh run
    assert hb.dtype == np.uint8
    dec = 1 - 2 * hb.astype(int)  # 1 - 2b (mpsk_core.h)
    assert _errors_at_detected_shift(dec, data, len(dec) // 2) == 0


def test_bit_sync_recovers_data_bits():
    code = _code()
    N, nbits = 20, 120
    rx, data = _signal(code, N * nbits, periods_per_bit=N, f0=3e-5, seed=23)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, N)
    bits = c.bits(rx)
    assert len(bits) >= nbits - 3
    assert c.bit_phase == 0  # data boundary at epoch 0
    dec = 1 - 2 * bits.astype(int)  # 1 - 2b (mpsk_core.h)
    tail = len(dec) // 3
    assert _amb_ber(dec[tail:], data[tail : len(dec)]) == 0.0


@pytest.mark.parametrize("periods_per_bit", [1, 4])
def test_bits_follow_one_minus_2b_at_a_known_phase(periods_per_bit):
    """bits() decides by the library's one polarity (doppler#2654).

    Bit b is sent as ``1 - 2b`` through ``bin_to_nrz``, at zero frequency
    and a carrier phase the test chooses. At phase 0 the decisions are the
    sent bits, raw -- no ``min(e, 1 - e)``; at pi every one is complemented,
    which is what makes the first assertion a statement about polarity
    rather than about the loop. Both the per-period and the bit-sync paths.
    """
    from doppler.cvt import bin_to_nrz

    code = _code()
    tx = np.random.default_rng(2654).integers(0, 2, 64).astype(np.uint8)
    sym = np.zeros(tx.size, np.float32)
    bin_to_nrz(tx, sym)
    chips = 1.0 - 2.0 * code.astype(np.float32)
    one = np.repeat(chips, SPS)  # one code period, SPS samples a chip
    base = np.concatenate([np.tile(s * one, periods_per_bit) for s in sym])
    for phase, want in ((0.0, tx), (np.pi, 1 - tx)):
        rx = (base * np.exp(1j * phase)).astype(np.complex64)
        d = Despreader(code, SPS, periods_per_bit=periods_per_bit)
        got = d.bits(rx)
        assert got.size >= 60
        assert np.array_equal(got, want[: got.size]), phase


def test_reset_reproducible():
    code = _code()
    rx, _ = _signal(code, 300, f0=5e-5, seed=5)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    s1 = c.steps(rx)
    f1 = c.norm_freq
    c.reset()
    s2 = c.steps(rx)
    assert np.array_equal(s1, s2)
    assert f1 == c.norm_freq


@pytest.mark.parametrize("bn_fll", [-1.0, float("nan"), float("inf")])
def test_bad_bn_fll_is_refused(bn_fll):
    """The FLL assist meets the predicate Costas and CarrierMpsk use
    (doppler#2112): a negative, NaN or infinite bn_fll is refused."""
    with pytest.raises(ValueError, match="bn_fll"):
        Despreader(_code(), SPS, 0.0, 0.0, 0.05, 0.005, bn_fll, 0.707, 0.5, 1)


def test_steps_out_writes_into_callers_buffer():
    code = _code()
    rx, _ = _signal(code, 50, seed=5)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    out = np.zeros(max(c.steps_max_out(), len(rx)), dtype=np.complex64)
    y = c.steps(rx, out=out)
    assert np.shares_memory(y, out)


def test_steps_out_undersized_raises():
    code = _code()
    rx, _ = _signal(code, 50, seed=5)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    with pytest.raises(ValueError):
        c.steps(rx, out=np.zeros(1, dtype=np.complex64))


def test_bits_out_writes_into_callers_buffer():
    code = _code()
    rx, _ = _signal(code, 50, seed=5)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    out = np.zeros(max(c.bits_max_out(), len(rx)), dtype=np.uint8)
    y = c.bits(rx, out=out)
    assert np.shares_memory(y, out)


def test_bits_out_undersized_raises():
    code = _code()
    rx, _ = _signal(code, 50, seed=5)
    c = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    with pytest.raises(ValueError):
        c.bits(rx, out=np.zeros(1, dtype=np.uint8))


def test_acq_handoff_verify_reject():
    """Bounded-time accept/reject of an acquisition handoff — every
    constant derived, none tuned.

    Acquisition at pfa over many dwells *will* occasionally hand the
    tracker a false (Doppler, code phase) cell. The verify policy: seed a
    Despreader with the handoff and give the DLL's verify-counted CFAR
    detector a decision window sized from detection theory —

        window = k_safety * n_looks * det_verify_delay(pd_dec, n_up)

    periods, where pd_dec is the per-decision detection probability at the
    operating SNR and (n_up, n_looks) are the DLL's defaults (2, 20). A
    true cell declares code lock inside the window (mean latency
    det_verify_delay decisions); a false cell faces a compounded
    false-accept probability of ~(window/n_looks) * pfa_dec^n_up (~1e-5
    here), so timing out is the reject. On reject the channel is torn
    down and the sample budget returns to acquisition.
    """
    from doppler.detection import det_verify_delay

    code = _code()
    n_up, n_looks = 2, 20  # Dll.configure_lock defaults at pfa = 1e-3
    # At this test's clean-signal SNR the per-decision pd is ~1; the
    # closed-form mean declare latency is det_verify_delay(pd, n_up)
    # decisions. k_safety = 4 absorbs pull-in transients.
    window_periods = int(4 * n_looks * det_verify_delay(0.99, n_up))
    assert window_periods >= 2 * n_up * n_looks  # sane: >= 2 declares

    # TRUE handoff: acquisition's (f0, chip) estimates seed the tracker;
    # code lock declares inside the window.
    rx, _ = _signal(code, window_periods, f0=5e-5, sigma=0.4, seed=3)
    ch = Despreader(code, SPS, 5e-5, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    ch.steps(rx)
    assert ch.code_locked is True  # accept

    # FALSE handoff: a false-alarm cell hands over garbage — there is no
    # signal at all. The CFAR statistic has no prompt excess, so the
    # verify-counted detector never declares inside the window: reject.
    rng = np.random.default_rng(11)
    noise = (
        rng.normal(0, 1, TSAMPS * window_periods)
        + 1j * rng.normal(0, 1, TSAMPS * window_periods)
    ).astype(np.complex64)
    bogus = Despreader(code, SPS, 0.0, 0.0, 0.05, 0.005, 0.0, 0.707, 0.5, 1)
    bogus.steps(noise)
    assert bogus.code_locked is False  # reject: tear down, back to acq


@pytest.mark.parametrize(
    "kw, names",
    [
        ({"spacing": float("nan")}, "0 < spacing < len"),
        ({"init_chip": float("nan")}, "a finite init_chip"),
        ({"bn_code": float("nan")}, "bn_code >= 0 and zeta > 0 both finite"),
        # The carrier loop's, embedded through an unguarded Costas init
        # (doppler#2112).
        ({"bn_carrier": float("nan")}, "bn_carrier >= 0, finite"),
        (
            {"bn_carrier": 1e200},
            "bn_carrier >= 0, finite, whose loop gains come out finite",
        ),
    ],
)
def test_create_refuses_a_bad_code_loop_parameter(kw, names):
    """The code loop is a Dll embedded by value, which trusts its arguments:
    Despreader(code, spacing=nan).steps(x) read code[2^62] on x86-64
    (doppler#2103). The Despreader checks them against the Dll's own domain
    at create."""
    Despreader(_code(), SPS)  # the control: this argument is the refused one
    with pytest.raises(
        ValueError, match=f"Despreader: invalid parameter.*{names}"
    ):
        Despreader(_code(), SPS, **kw)


def test_a_nan_code_bandwidth_raises_and_changes_nothing():
    """The C setter refuses a NaN bandwidth, the assignment raises, and the
    value stays put (#1987)."""
    d = Despreader(_code(), SPS)
    before = d.bn_code
    with pytest.raises(ValueError, match="Despreader: bn_code is outside"):
        d.bn_code = float("nan")
    assert d.bn_code == before


def test_a_nan_carrier_bandwidth_raises_and_changes_nothing():
    """The carrier loop refuses a NaN bandwidth exactly as the code loop does
    (doppler#2103): the assignment raises and bn_carrier stays where it was
    (#1987)."""
    d = Despreader(_code(), SPS)
    before = d.bn_carrier
    with pytest.raises(ValueError, match="Despreader: bn_carrier is outside"):
        d.bn_carrier = float("nan")
    assert d.bn_carrier == before

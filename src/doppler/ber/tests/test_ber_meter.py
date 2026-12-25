from doppler.ber import BerMeter


def test_create():
    obj = BerMeter(4, 200, 0.99)
    assert obj is not None


def test_getter_setter():
    pass  # no auto-state; add assertions for your fields


def test_reset():
    pass  # no auto-state; add assertions for your reset


def test_context_manager():
    with BerMeter(4, 200, 0.99):
        pass


def test_destroy():
    obj = BerMeter(4, 200, 0.99)
    obj.destroy()


def test_score_needs_a_successful_alignment():
    """#2651: before any align(), or after a failed one, score() scores
    nothing; it used to count at lag 0 / phase 0."""
    import numpy as np

    rng = np.random.default_rng(1)
    truth = rng.integers(0, 4, size=800).astype(np.uint8)
    rx = np.exp(1j * (2 * np.pi * np.roll(truth, 37) / 4 + 1.0))
    rx = rx.astype(np.complex64)
    met = BerMeter(m=4)
    met.set_truth(truth)
    assert met.score(rx) == 0
    assert (met.symbols, met.errors) == (0, 0)
    assert not met.align(np.zeros_like(rx), n_marker=64)
    assert met.score(rx) == 0
    assert (met.symbols, met.errors) == (0, 0)


def test_theory_ber_is_chance_without_signal():
    """#2651: esn0 <= 0 is a coin flip per bit; a negative one was NaN."""
    from doppler.ber import ber_theory_ber

    for m in (2, 4, 8):
        assert ber_theory_ber(m, -1.0) == 0.5
        assert ber_theory_ber(m, 0.0) == 0.5


def test_align_refusal_names_the_check():
    """The name is the check that refused, "none" when it held, and
    "untried" before any align()."""
    import numpy as np

    rng = np.random.default_rng(2)
    truth = rng.integers(0, 2, size=2000).astype(np.uint8)
    truth[:600] = 1
    rx = (1.0 - 2.0 * truth).astype(np.complex64)
    met = BerMeter(m=2)
    met.set_truth(truth)
    assert met.align_refusal == "untried"
    assert not met.align(rx, t0=1000, lag_span=5)
    assert met.align_refusal == "too_short"
    assert not met.align(np.roll(rx, 8), t0=1000, lag_span=8)
    assert met.align_refusal == "at_edge"
    assert not met.align(rx)  # on the run of ones
    assert met.align_refusal == "not_detected"
    at = met.marker_place(rx)
    assert at > 0
    assert met.align(rx, t0=at)
    assert met.align_refusal == "none"
    assert met.marker_place(rx, t0=1990) == -1


def _bpsk(truth, esn0_db, rng):
    import numpy as np

    s = 10 ** (-esn0_db / 20) / 2**0.5
    w = rng.normal(size=(2, truth.size)) * s
    return (1.0 - 2.0 * truth + w[0] + 1j * w[1]).astype(np.complex64)


def test_measure_needs_only_the_symbols():
    """The shortest call: a rate, its interval and a verdict, and NaN for
    what an Es/N0 would have added."""
    import math

    import numpy as np

    rng = np.random.default_rng(3)
    truth = rng.integers(0, 2, size=20000).astype(np.uint8)
    rx = _bpsk(truth, 4.0, rng)
    met = BerMeter(m=2)
    met.set_truth(truth)
    assert met.verdict == "unmeasured"
    rep = met.measure(rx)
    assert (rep.ok, met.verdict) == (1, "ok")
    assert rep.ser_lo < 0.0125 < rep.ser_hi
    assert math.isnan(rep.loss_db) and math.isnan(rep.theory_ser)
    known = met.report(esn0_db=4.0)
    assert known.ser == rep.ser
    assert known.loss_lo < 0.0 < known.loss_hi


def test_a_refused_burst_stays_in_the_report():
    """Three refusals in ten must not end on a good burst and read ok."""
    import numpy as np

    rng = np.random.default_rng(4)
    truth = rng.integers(0, 2, size=20000).astype(np.uint8)
    met = BerMeter(m=2)
    met.set_truth(truth)
    bad = met.measure(_bpsk(rng.integers(0, 2, size=truth.size), 4.0, rng))
    assert (bad.measured, bad.refused, bad.symbols) == (0, 1, 0)
    rep = met.measure(_bpsk(truth, 4.0, rng))
    assert (rep.measured, rep.refused) == (1, 1)
    assert (rep.ok, met.verdict) == (0, "refused")
    short = met.measure(_bpsk(truth, 4.0, rng)[:400])
    assert met.align_refusal == "too_short"
    assert short.least == 457


def test_an_alignment_is_scored_only_against_its_own_truth():
    """A restored meter with no truth, or another one, counts nothing and
    says why; so does a live one whose truth was replaced (#4110)."""
    import numpy as np

    rng = np.random.default_rng(4110)
    truth = rng.integers(0, 2, size=2000).astype(np.uint8)
    rx = (1.0 - 2.0 * truth).astype(np.complex64)
    other = truth.copy()
    other[-1] ^= 1
    saved = BerMeter(m=2)
    saved.set_truth(truth)
    assert saved.align(rx) == 1
    restored = BerMeter(m=2)
    restored.set_state(saved.get_state())

    def refuses(meter):
        assert meter.score(rx) == 0
        assert (meter.symbols, meter.errors) == (0, 0)
        assert (meter.align_ok, meter.align_refusal) == (0, "wrong_truth")

    refuses(restored)
    for wrong in (truth[:-1], other):
        for meter in (restored, saved):
            meter.set_truth(wrong)
            refuses(meter)
    for meter in (restored, saved):
        meter.set_truth(truth)
        assert (meter.align_ok, meter.align_refusal) == (1, "none")
        assert meter.score(rx) > 0
        assert meter.errors == 0


def test_no_truth_is_a_refusal_with_a_name():
    import numpy as np

    met = BerMeter(m=2)
    assert met.measure(np.ones(2000, np.complex64)).refused == 1
    assert (met.verdict, met.align_refusal) == ("refused", "wrong_truth")


def test_score_without_hi_goes_to_the_end():
    """The shortest call scores what the full window does; hi=0 is still an
    empty window, which a caller that clamps to a stream's end means."""
    import numpy as np

    rng = np.random.default_rng(41101)
    truth = rng.integers(0, 2, size=2000).astype(np.uint8)
    rx = (1.0 - 2.0 * truth).astype(np.complex64)
    rx[-1] *= -1  # one error, on the very last symbol
    met = BerMeter(m=2)
    met.set_truth(truth)
    assert met.align(rx) == 1
    seen = []
    for window in ({}, {"hi": rx.size}, {"lo": 500}):
        met.reset()
        seen.append((met.score(rx, **window), met.errors))
    assert seen == [(1744, 1), (1744, 1), (1500, 1)]
    met.reset()
    assert met.score(rx, hi=0) == 0
    assert (met.symbols, met.skipped) == (0, 0)


def test_noise_after_the_last_known_symbol_is_in_no_reading():
    """A receiver that keeps running when the signal ends: the same report as
    without the tail. It read ``snr_off`` once the tail was long enough."""
    import numpy as np

    rng = np.random.default_rng(11)
    truth = rng.integers(0, 2, size=5000).astype(np.uint8)
    rx = _bpsk(truth, 6.0, rng)
    w = 0.35 * rng.normal(size=(2, 3000))
    tail = (w[0] + 1j * w[1]).astype(np.complex64)
    met = BerMeter(m=2, target_errors=1)
    met.set_truth(truth)
    cut = met.measure(rx, esn0_db=6.0)
    assert met.verdict == "ok"
    met.reset()
    rep = met.measure(np.concatenate([rx, tail]), esn0_db=6.0)
    assert met.verdict == "ok"
    assert (rep.evm_db, rep.snr_db, rep.hi) == (cut.evm_db, cut.snr_db, 5000)


def test_a_table_of_flags_needs_its_number_of_flags():
    """Without it a 2-D table was read as one long flag, up from 100."""
    import numpy as np
    import pytest

    from doppler.ber import ber_lock_window

    flags = np.zeros((2, 1000), np.uint8)
    flags[0, 100:] = 1
    flags[1, 150:] = 1
    with pytest.raises(TypeError, match="n_flags"):
        ber_lock_window(flags)
    assert ber_lock_window(flags, n_flags=2).at == 150

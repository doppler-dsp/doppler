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
    assert met.score(rx, hi=truth.size) == 0
    assert (met.symbols, met.errors) == (0, 0)
    assert not met.align(np.zeros_like(rx), n_marker=64)
    assert met.score(rx, hi=truth.size) == 0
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

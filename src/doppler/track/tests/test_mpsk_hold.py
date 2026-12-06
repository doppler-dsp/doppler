"""The lock hold on MpskReceiver: BPSK only, and fed by the symbol path.

The hold (D9 section 12 row 4) freezes the timing lock on a block whose
decisions have fewer than k transitions. Its sizing is for BPSK sign
transitions, so the receiver refuses a nonzero threshold at any other M
rather than counting one rail's sign as if it were the symbol.

These pins check the refusal, that a BPSK receiver with the hold on still
declares and demodulates a clean stream, and that the threshold round-trips
through the state blob, so a resumed receiver makes the same decisions.
"""

import numpy as np
import pytest

from doppler.track import MpskReceiver


def _bpsk(nsym=3000, sps=8, snr_db=25.0, seed=1):
    """Random BPSK, rectangular pulse, AWGN: a stream with transitions."""
    rng = np.random.default_rng(seed)
    idx = rng.integers(0, 2, nsym)
    syms = np.where(idx == 1, -1.0, 1.0).astype(np.complex64)
    tx = np.repeat(syms, sps)
    sigma = np.sqrt(0.5 / 10 ** (snr_db / 10))
    noise = rng.normal(0, sigma, tx.size) + 1j * rng.normal(0, sigma, tx.size)
    return (tx + noise).astype(np.complex64), idx


def test_hold_refused_above_bpsk():
    """A nonzero hold at M = 4 is refused with ValueError and changes nothing.

    The refusal's text names the reason: BPSK sizing only. Zero is accepted
    at every M, because it turns the hold off.
    """
    rx = MpskReceiver(m=4, sps=8, m_out=4)
    before = rx.get_state()
    with pytest.raises(ValueError, match="BPSK only"):
        rx.configure_hold(19)
    assert rx.get_state() == before
    rx.configure_hold(0)  # off is always accepted


def test_hold_bpsk_still_declares_and_demodulates():
    """With the hold on at BPSK, a clean random stream still locks and decodes.

    Random data has a transition in almost every symbol pair, so a block of
    B decisions carries roughly B/2 transitions and clears a small threshold.
    The hold may freeze a look, but on this stream it must not stop the
    declaration.
    """
    tx, idx = _bpsk()
    rx = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
    rx.configure_hold(1)
    out = rx.steps(tx)
    assert rx.sync_locked == 1
    # Genie SER over the BPSK rotation and a small symbol lag, as the
    # receiver's own tests measure it: the carrier's constant phase and the
    # filter's latency are not what this pin is about.
    lo, hi = out.size // 3, 2 * out.size // 3
    th = np.angle(out) - np.angle(np.exp(0j))
    oi = (np.round(th / np.pi).astype(int)) % 2
    best = 1.0
    for lag in range(-30, 31):
        base = np.arange(lo, hi) + lag
        if base.min() < 0 or base.max() >= idx.size:
            continue
        for r in range(2):
            err = np.mean(((oi[lo:hi] - idx[base] - r) % 2) != 0)
            best = min(best, float(err))
    assert best < 0.02


def test_hold_state_round_trips_and_resumes_bit_exact():
    """A receiver with the hold set resumes bit-for-bit from its blob.

    The threshold and the window are state (#2022), so the blob carries them.
    Split one stream in two, restore the blob into a fresh receiver, and the
    second half must match the uninterrupted run.
    """
    tx, _ = _bpsk(nsym=1200)
    half = tx.size // 2
    whole = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
    whole.configure_hold(3)
    ref = whole.steps(tx)

    first = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
    first.configure_hold(3)
    a = first.steps(tx[:half])
    blob = first.get_state()

    second = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
    second.set_state(blob)
    b = second.steps(tx[half:])
    assert np.array_equal(np.concatenate([a, b]), ref)


def test_hold_freezes_the_lock_through_a_transitionless_run():
    """The symbol path feeds the hold, so a gap does not drop a held lock.

    Random data locks the timing loop; then 2500 symbols of one bit arrive.
    Those looks carry no transitions, so with the hold on at k = 19 they
    freeze and the lock stays declared. With the hold off the same stream
    drops it. This is the pin that proves the decision feed reaches the
    window: with no feed, the window is never full and both runs drop.
    """
    rng = np.random.default_rng(3)
    idx = np.concatenate([rng.integers(0, 2, 2000), np.zeros(2500, dtype=int)])
    syms = np.where(idx == 1, -1.0, 1.0).astype(np.complex64)
    tx = np.repeat(syms, 8)
    noise = rng.normal(0, 0.2, tx.size) + 1j * rng.normal(0, 0.2, tx.size)
    tx = (tx + noise).astype(np.complex64)

    plain = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
    plain.steps(tx)
    held = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
    held.configure_hold(19)
    held.steps(tx)
    assert plain.sync_locked == 0
    assert held.sync_locked == 1

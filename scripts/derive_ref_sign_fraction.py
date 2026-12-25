"""Print the two rates that derive DP_ASYNC_DSSS_RX_REF_SIGN_FRAC.

The code-only reference declares a window when its transition count is
below a threshold AND the summed real parts carry at least SIGN_FRAC of
their total magnitude. This script prints the two rates that justify the
fraction at span 126 and Pe 0.019, from binomial and exact counting only.

Usage::

    python3 scripts/derive_ref_sign_fraction.py

Each decision is the sign of a unit-amplitude real part; amplitude noise is
ignored, which is the approximation the printed figures carry.

Example output (the values quoted in async_dsss_receiver_core.h)::

    true window under SIGN_FRAC:            1.203e-26
    random ring passes transition test:     1.711e-18
    random ring passing it exceeds SIGN:    2.228e-02
    random false declaration per ring:      3.812e-20
"""

from collections import defaultdict
from math import comb

SPAN = 126  # DP_ASYNC_DSSS_RX_REF_SPAN, the span a 275-symbol window uses
PE = 0.019  # DP_ASYNC_DSSS_RX_REF_PE
THRESHOLD = 17  # dp_det_transition_threshold(126, 0.019, 5e-4): pass < 17
SIGN_FRAC = 0.5  # DP_ASYNC_DSSS_RX_REF_SIGN_FRAC


def true_window_under_sign_frac():
    """P(|2K - N| < SIGN_FRAC * N) for K ~ Binomial(N, 1 - PE).

    A true window is all decisions of one sign, each wrong with probability
    PE, so K counts the correct ones. Its sign fraction sits near 1 - 2 PE.
    """
    p = 1.0 - PE
    return sum(
        comb(SPAN, k) * p**k * (1.0 - p) ** (SPAN - k)
        for k in range(SPAN + 1)
        if abs(2 * k - SPAN) < SIGN_FRAC * SPAN
    )


def random_ring_passing():
    """Exact (P(exceeds SIGN | passes), P(passes)) for i.i.d. fair bits.

    Dynamic programme over (last bit, transitions so far, ones so far). A
    ring passes when its transitions stay below THRESHOLD; the sign fraction
    is judged on the ones count. Counts are exact integers.
    """
    counts = defaultdict(int)
    for bit in (0, 1):
        counts[(bit, 0, bit)] = 1
    for _ in range(SPAN - 1):
        nxt = defaultdict(int)
        for (last, trans, ones), c in counts.items():
            for bit in (0, 1):
                t = trans + (bit != last)
                if t < THRESHOLD:
                    nxt[(bit, t, ones + bit)] += c
        counts = nxt
    passed = sum(counts.values())
    exceeds = sum(
        c
        for (_, _, ones), c in counts.items()
        if abs(2 * ones - SPAN) >= SIGN_FRAC * SPAN
    )
    return exceeds / passed, passed / 2**SPAN


def main():
    p_true = true_window_under_sign_frac()
    cond, p_pass = random_ring_passing()
    print(f"true window under SIGN_FRAC:         {p_true:.3e}")
    print(f"random ring passes transition test:  {p_pass:.3e}")
    print(f"random ring passing it exceeds SIGN: {cond:.3e}")
    print(f"random false declaration per ring:   {p_pass * cond:.3e}")


if __name__ == "__main__":
    main()

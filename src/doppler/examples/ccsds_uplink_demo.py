"""ccsds_uplink_demo.py — a coded CCSDS uplink transmission, as a DESCRIPTION.

What CCSDS 231.0-B-4 sends is a start sequence, a transfer frame in BCH
codewords of 64 bits, and a tail. As a frame description it is six fields
and three stages, and what each stage covers is the point:

    stage         covers                          231.0-B-4 section
    CRC-16        the frame and its CRC           (232.0-B-4, 4.1.4)
    randomizer    the frame and its CRC           6.3
    BCH           those, the fill and the check   3.3, 3.4

The start sequence and the tail are in no cover: a receiver looks for them.

Run:
    python src/doppler/examples/ccsds_uplink_demo.py
"""

import numpy as np

# --8<-- [start:describe]
from doppler.coding import Bch
from doppler.wfm import (
    STAGE_BCH,
    STAGE_CRC16,
    STAGE_RANDOMISE,
    FrameDesc,
    field_bits,
)

code = Bch()  # the uplink's code: 56 bits in, 64 sent


def describe_uplink(frame: np.ndarray) -> FrameDesc:
    """One transmission of `frame`, a transfer frame's bits without its CRC."""
    info = frame.size + 16
    words = -(-info // code.k)

    d = FrameDesc()
    d.add_field("start", field_bits("0xEB90"))
    d.add_field("frame", frame)
    d.add_derived("fecf", 16)
    fill = np.arange(words * code.k - info, dtype=np.uint8) % 2  # 0, 1, 0...
    n = 2  # fields the CRC covers
    if fill.size:
        d.add_field("fill", fill)
        n = 3
    d.add_derived("check", words * (code.length - code.k))
    d.add_field("tail", field_bits("0xC5C5C5C5C5C5C579"))

    d.add_stage(STAGE_CRC16, first_field=1, n_fields=2)
    # depth says which randomizer: 3 is the uplink's
    d.add_stage(STAGE_RANDOMISE, first_field=1, n_fields=2, depth=3)
    d.add_stage(STAGE_BCH, first_field=1, n_fields=n + 1)
    d.build()
    return d


# --8<-- [end:describe]


def main() -> None:
    rng = np.random.default_rng()
    frame = rng.integers(0, 2, 8 * int(rng.integers(5, 200)), dtype=np.uint8)
    d = describe_uplink(frame)
    sent = d.bits(1).copy()
    words = d.stage_bits(2) // code.length

    # ── 1. what is sent, and what each stage covers ──────────────────────
    print(f"{frame.size // 8} octets, {words} codewords, {sent.size} bits")
    for i, name in enumerate(("CRC-16", "randomizer", "BCH")):
        print(f"  {name:<11} {d.stage_first(i):>4} + {d.stage_bits(i)}")
    assert (sent[:16] == field_bits("0xEB90")).all(), "the start is not coded"
    assert (sent[-64:] == field_bits("0xC5C5C5C5C5C5C579")).all()
    for w in range(words):
        assert code.syndrome(sent[16 + 64 * w :][:64]) == 0

    # ── 2. one bit wrong in every codeword ───────────────────────────────
    # --8<-- [start:receive]
    hit = 16 + 64 * np.arange(words) + rng.integers(0, code.n, words)
    got = sent.copy()
    got[hit] ^= 1

    r = d.check(got)
    back = d.read_field_bits(d.deframe(got), "frame")
    # --8<-- [end:receive]
    assert r.passed and r.symbols == words
    assert (back == frame).all()
    print(f"one bit wrong in each: {r.symbols} corrected, the frame is right")

    # ── 3. two in one codeword ───────────────────────────────────────────
    a, b = rng.choice(code.n, 2, replace=False)
    got = sent.copy()
    got[[16 + a, 16 + b]] ^= 1
    assert not d.check(got).passed
    print("two wrong in one codeword: refused")

    # ── 4. why a frame ends by its length ────────────────────────────────
    tail = sent[-64:].copy()
    assert code.decode(tail) == -1
    tail[[a, b]] ^= 1
    assert code.decode(tail) == 1
    print("the tail: no codeword as sent, but taken for one with those two")


if __name__ == "__main__":
    main()

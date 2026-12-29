#!/usr/bin/env python3
"""framed_link_demo.py -- a framed BPSK / QPSK link, checked by its frame.

wfmgen sends frames built from ONE ``FrameDesc`` (a sync word, a payload, a
CRC-16); ``MpskReceiver`` recovers the symbols; ``FrameReader``, given the
SAME description, finds and checks every frame. Nothing about the frame is
written twice.

What it shows, in order:

1. Transmit: 200 frames of 48 payload bits at Es/N0 = 14 dB, once as BPSK
   and once as QPSK, with a small carrier offset.
2. Receive: ``MpskReceiver`` locks and hands back matched-filter symbols.
   The carrier loop settles on one of ``M`` equivalent phases. A half turn
   complements the bits, which the reader sees and undoes. A quarter turn
   does not, so QPSK gets two readers, and the one with good frames is right.
3. Check: every frame after the lock transient comes out, one behind the
   other, with exactly the payload that was sent.
4. The check is a real detector: one flipped bit keeps a frame back, and at a
   low Es/N0 most frames fail while none comes out with a wrong payload.

Every claim is an explicit check that exits non-zero on failure.

Run: python src/doppler/examples/framed_link_demo.py
"""

# --8<-- [start:link]
import numpy as np

from doppler.mpsk import mpsk_demap
from doppler.track import MpskReceiver
from doppler.wfm import (
    STAGE_CRC16,
    Composer,
    FrameDesc,
    FrameReader,
    Segment,
    field_bits,
)

SYNC = field_bits("0x1ACFFC1D")  # 32 bits: field 0 of the description
PAYLOAD = 48
SPS = 8
SETTLE = 12  # frames the carrier and timing loops may take to settle

d = FrameDesc()
d.add_field("sync", SYNC)
d.add_data("payload", PAYLOAD)
d.add_derived("crc", 16)
d.add_stage_over(STAGE_CRC16, "payload", "crc")
d.build()


def transmit(kind, esn0_db, frames, seed=4):
    """Frames of random payload -> (truth chunks, complex baseband)."""
    rng = np.random.default_rng(seed)
    data = rng.integers(0, 2, frames * PAYLOAD, dtype=np.uint8)
    seg = Segment(
        type=kind,
        sps=SPS,
        fs=1.0,
        freq=0.0002,  # a carrier offset the receiver must remove
        pulse="rrc",
        level=-6.0,
        snr=esn0_db,
        snr_mode="esno",
        seed=seed,
        frame=d,
        data=data,
    )
    return data.reshape(-1, PAYLOAD), Composer([seg]).compose()


def receive(m, iq):
    """Matched-filter symbols from MpskReceiver."""
    rx = MpskReceiver(
        m=m,
        sps=SPS,
        m_out=SPS,  # one matched-filter output per symbol
        pulse="rrc",
        rrc_beta=0.35,
        rrc_span=8,
        # 0.0002 cycles/sample is 0.0016 a symbol; at QPSK that is u =
        # df*M/bn = 0.32 here, inside the loop's prompt-lock window, so the
        # frequency has settled when lock declares. At the 0.005 this used
        # (u = 1.28, fine while the loop ran 1.67 times wider than
        # bn_carrier said, #3224) lock could declare mid-pull-in.
        bn_carrier=0.02,
        bn_timing=0.01,
        lock_thresh=0.65,
    )
    return rx, rx.steps(iq)


def to_bits(sym, m, k):
    """Symbols -> bits for carrier-phase ambiguity ``k`` (MSB first)."""
    bps = {2: 1, 4: 2}[m]
    rot = (sym * np.exp(-2j * np.pi * k / m)).astype(np.complex64)
    lab = mpsk_demap(rot, m)
    shifts = np.arange(bps - 1, -1, -1)
    return ((lab[:, None] >> shifts) & 1).astype(np.uint8).ravel()


def read(sym, m):
    """The frames in the symbols: one reader for each quarter turn."""
    readers = []
    for k in range(m // 2):
        reader = FrameReader(d)
        reader.push(to_bits(sym, m, k))
        readers.append(reader)
    return max(readers, key=lambda reader: reader.good_frames)


def link(kind, m, esn0_db, frames=200):
    """Returns the receiver, the payloads sent, the reader, and its data."""
    chunks, iq = transmit(kind, esn0_db, frames)
    rx, sym = receive(m, iq)
    reader = read(sym, m)
    got = [reader.frame_data(i) for i in range(reader.good_frames)]
    return rx, chunks, reader, got


# --8<-- [end:link]


def main():
    for kind, m in (("bpsk", 2), ("qpsk", 4)):
        rx, chunks, reader, got = link(kind, m, 14.0)
        assert rx.locked, f"{kind}: receiver did not lock"
        # The loops settle within SETTLE frames (QPSK, with half the symbols
        # per bit, takes longest). After that every frame comes out in turn,
        # but the last, whose end is still in the receiver's filter.
        sent = [c.tobytes() for c in chunks]
        place = [sent.index(g.tobytes()) for g in got]
        settled = [i for i in place if i >= SETTLE]
        assert settled == list(range(SETTLE, len(sent) - 1)), (
            f"{kind}: a frame was lost after lock"
        )
        # Each starts where the one before it ends: not a bit slipped.
        at = reader.frames()["at"][-len(settled) :]
        assert (at[1:] - at[:-1] == d.nbits).all(), f"{kind}: a slip"
        # One flipped payload bit must keep the frame back.
        bad = reader.frame_bits(0)
        bad[d.field_off(d.field_index("payload")) + 4] ^= 1
        assert FrameReader(d).push(bad) == 0, f"{kind}: damage undetected"
        print(
            f"{kind}: {len(got)}/{len(chunks)} frames out, payloads exact, "
            f"corrupted frame kept back"
        )

    # Low Es/N0: damaged frames fail; none comes out with a wrong payload.
    rx, chunks, reader, got = link("bpsk", 2, 4.0)
    assert reader.bad_frames > reader.good_frames, "expected most to fail"
    sent = {c.tobytes() for c in chunks}
    wrong = sum(g.tobytes() not in sent for g in got)
    assert wrong == 0, f"{wrong} damaged frames passed the check"
    print(
        f"bpsk @ 4 dB: {reader.bad_frames} frames failed the check, "
        f"{reader.good_frames} passed, 0 of them wrong"
    )
    print("framed_link_demo: OK")


if __name__ == "__main__":
    main()

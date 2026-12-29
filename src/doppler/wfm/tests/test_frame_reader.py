"""FrameReader from Python: what the binding adds to the C tests.

The rules themselves are held by
``native/tests/frame_reader/test_frame_reader_core.c``.
"""

import numpy as np
import pytest

from doppler.ber import FrameMeter, ber_confidence
from doppler.wfm import (
    STAGE_CRC16,
    Ccsds415Frame,
    Frame,
    FrameDesc,
    FrameReader,
    field_bits,
)

RNG = np.random.default_rng(4214)


def payload(octets):
    return RNG.integers(0, 2, 8 * octets, np.uint8)


def stream(*octets):
    data = [payload(k) for k in octets]
    sent = [Ccsds415Frame(k).bits(d) for k, d in zip(octets, data)]
    return data, np.concatenate(sent)


def small(marker="0xEB90", **fields):
    """A frame of one length: marker, id, 4 octets of data, CRC."""
    d = FrameDesc()
    d.add_field("sync", field_bits(marker))
    d.add_field("id", field_bits(fields.get("id", "0x5A")))
    d.add_field("data", np.zeros(32, np.uint8))
    d.add_derived("crc", 16)
    d.add_stage_over(STAGE_CRC16, "id", "crc")
    return d


def test_one_description_reads_every_length():
    data, bits = stream(1, 1017, 17)
    reader = FrameReader(Ccsds415Frame(1))
    assert reader.push(bits) == 3
    f = reader.frames()
    assert f["data_bits"].tolist() == [8, 8136, 136]
    assert f["passed"].tolist() == [1, 1, 1]
    for i, d in enumerate(data):
        assert np.array_equal(reader.frame_data(i), d)
        assert reader.frame_bits(i).size == f["n_bits"][i]
    assert (reader.good_frames, reader.bad_frames) == (3, 0)


def test_rows_have_no_name_numpy_took():
    reader = FrameReader(Ccsds415Frame(1))
    reader.push(stream(1)[1])
    rows = reader.frames()
    assert rows.dtype.names[:3] == ("at", "n_bits", "data_bits")
    taken = set(dir(np.recarray)) | set(dir(np.record))
    assert not taken & set(rows.dtype.names)


def test_a_push_replaces_the_rows_and_copies_stay():
    data, bits = stream(2, 3)
    reader = FrameReader(Ccsds415Frame(1))
    reader.push(bits)
    first = reader.frame_data(0)
    assert reader.push(np.zeros(0, np.uint8)) == 0
    assert reader.frames().size == 0
    with pytest.raises(ValueError, match="no frame with that index"):
        reader.frame_data(0)
    assert np.array_equal(first, data[0])


def test_no_data_field_is_said():
    frame = small()
    reader = FrameReader(frame)
    frame.build()
    assert reader.push(frame.bits()) == 1
    assert np.array_equal(reader.frame_bits(0), frame.bits())
    with pytest.raises(ValueError, match="no data field"):
        reader.frame_data(0)


def test_takes_a_frame_and_a_description_built_or_not():
    sync, data = field_bits("0xEB90"), payload(4)
    frame = Frame(sync=sync, payload=data, crc="crc16")
    reader = FrameReader(frame)
    assert reader.push(frame.bits()) == 1
    assert reader.max_errors == 1
    assert FrameReader(small()).max_errors == 1


@pytest.mark.parametrize(
    ("marker", "errors"), [("0xFAF320", 2), ("0x1ACFFC1D", 3)]
)
def test_max_errors_is_worked_out_and_shown(marker, errors):
    assert FrameReader(small(marker)).max_errors == errors
    assert FrameReader(small(marker), max_errors=1).max_errors == 1


@pytest.mark.parametrize(
    ("make", "words"),
    [
        (lambda: FrameReader(FrameDesc()), "does not lay out"),
        (lambda: FrameReader(small("0xAAAAAAAA")), "like itself"),
        (lambda: FrameReader(small(), max_errors=8), "half the marker"),
        (lambda: FrameReader(small(), conf=1.0), "conf"),
    ],
)
def test_a_refusal_says_why(make, words):
    with pytest.raises(ValueError, match=words):
        make()


def test_a_fixed_field_keeps_other_frames_out():
    other = small(id="0x5B")
    other.build()
    for fixed, out in ((False, 1), (True, 0)):
        frame = small()
        if fixed:
            frame.set_fixed("id")
        reader = FrameReader(frame)
        assert reader.push(other.bits()) == out
        reader.end()
        assert reader.bad_frames == 0


def test_rate_is_a_frame_meters():
    sent = Ccsds415Frame(4)
    bits = np.tile(sent.bits(payload(4)), 40)
    bits[sent.nbits - 1 :: 8 * sent.nbits] ^= 1  # every eighth frame
    reader = FrameReader(sent, target_errors=5, conf=0.95)
    assert reader.push(bits) == 35
    reader.end()
    meter = FrameMeter(target_errors=5, conf=0.95)
    for i in range(40):
        meter.add(1, i % 8 != 0)
    assert repr(reader.fer()) == repr(meter.fer())
    assert reader.enough
    reader.reset()
    assert (reader.good_frames, reader.bad_frames) == (0, 0)
    assert not reader.enough


def test_a_state_of_another_description_is_refused():
    reader = FrameReader(Ccsds415Frame(1))
    with pytest.raises(ValueError):
        FrameReader(Ccsds415Frame(1), max_errors=0).set_state(
            reader.get_state()
        )


def test_ber_counts_the_known_bits_ahead_of_a_marker():
    sent = Ccsds415Frame(4)
    reader = FrameReader(sent, conf=0.95)
    assert np.isnan(reader.ber().p_hat)
    bits = np.tile(sent.bits(payload(4)), 40)
    bits[sent.nbits + 7 :: sent.nbits] ^= 1  # in every gap but the first
    assert reader.push(bits) == 40
    rate = reader.ber()
    assert (rate.errors, rate.symbols) == (39, 320 + 39 * 403)
    assert repr(rate) == repr(ber_confidence(39, rate.symbols, 0.95))
    other = FrameReader(sent, conf=0.95)
    other.set_state(reader.get_state())
    assert repr(other.ber()) == repr(rate)
    reader.reset()
    assert reader.ber().symbols == 0

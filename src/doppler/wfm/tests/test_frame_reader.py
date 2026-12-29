"""FrameReader from Python: what the binding adds to the C tests.

The rules themselves are held by
``native/tests/frame_reader/test_frame_reader_core.c``.
"""

import numpy as np
import pytest

from doppler.ber import FrameMeter, ber_confidence
from doppler.wfm import (
    PN,
    STAGE_BCH,
    STAGE_CRC16,
    STAGE_RANDOMISE,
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


def pn_frames(count, octets=20, **pn):
    source = PN(seed=1, length=9, **pn)
    sent = Ccsds415Frame(octets)
    return sent, [sent.bits(source.generate(8 * octets)) for _ in range(count)]


def test_a_list_and_a_sequence_give_the_same_rates():
    sent, frames = pn_frames(30)
    first = sent.nbits - 16 - 160  # of a frame's data
    for i, bit in ((4, 0), (4, 159), (9, 80)):
        frames[i][first + bit] ^= 1
    frames[20][:] = 0
    by_pn, by_list = FrameReader(sent, conf=0.9), FrameReader(sent, conf=0.9)
    by_pn.set_truth_pn(9)
    source = PN(seed=1, length=9)
    for f in frames:
        by_list.add_truth(source.generate(160))
        by_list.push(f)
        by_pn.push(f)
    for reader in (by_pn, by_list):
        reader.end()
        counts = reader.truth_counts()
        assert (counts.good, counts.bad, counts.missed) == (27, 2, 1)
        assert (counts.wrong, counts.unplaced, counts.gaps) == (0, 0, 0)
        assert counts.waiting == 0
        assert repr(reader.true_ber()) == repr(ber_confidence(3, 4640, 0.9))
        assert repr(reader.true_fer()) == repr(ber_confidence(3, 30, 0.9))


def test_compared_has_a_row_for_each_frame():
    sent, frames = pn_frames(5)
    frames[1][:] = 0
    frames[3][-20] ^= 1  # in its data
    reader = FrameReader(sent)
    assert len(reader.compared()) == 0
    reader.set_truth_pn(9)
    reader.push(np.concatenate(frames))
    reader.end()
    rows = reader.compared()
    assert rows["sent"].tolist() == [0, 1, 2, 3, 4]
    assert rows["missed"].tolist() == [0, 1, 0, 0, 0]
    assert rows["bad"].tolist() == [0, 0, 0, 1, 0]
    assert rows["good"].tolist() == [1, 0, 1, 0, 1]
    assert rows["wrong"].tolist() == [0] * 5
    assert rows["wrong_bits"].tolist() == [0, 0, 0, 1, 0]
    at = 403 + sent.nbits * np.arange(5)
    assert rows["at"].tolist() == [at[0], 0, at[2], at[3], at[4]]


def test_nothing_to_compare_with_is_no_rate():
    sent, frames = pn_frames(3)
    reader = FrameReader(sent)
    for tell in (None, 11):  # nothing, and another sequence
        if tell:
            reader.set_truth_pn(tell)
        reader.push(np.concatenate(frames))
        reader.end()
        assert reader.true_ber().symbols == 0
        assert np.isnan(reader.true_ber().p_hat)
        assert np.isnan(reader.true_fer().p_hat)
    assert reader.truth_counts().unplaced == 3


def test_the_true_rates_of_a_coded_frame_are_those_after_the_code():
    """A CCSDS uplink frame: 22 octets and their CRC in four BCH codewords,
    randomized. The code repairs one error a codeword."""
    source = PN(seed=1, length=9)

    def describe(data=None):
        d = FrameDesc()
        d.add_field("start", field_bits("0xEB90"))
        if data is None:
            d.add_data("frame", 176)
        else:
            d.add_field("frame", data)
        d.add_derived("fecf", 16)
        d.add_field("fill", np.arange(32, dtype=np.uint8) % 2)
        d.add_derived("check", 32)
        d.add_field("tail", field_bits("0xC5C5C5C5C5C5C579"))
        d.add_stage_over(STAGE_CRC16, "frame", "fecf")
        d.add_stage_over(STAGE_RANDOMISE, "frame", "fecf", depth=3)
        d.add_stage_over(STAGE_BCH, "frame", "check")
        d.build()
        return d

    frames = [describe(source.generate(176)).bits() for _ in range(30)]
    for word in range(4):
        frames[5][16 + 64 * word + 9] ^= 1  # all of it repaired
    frames[9][[16 + 3, 16 + 40]] ^= 1  # two in one codeword: lost
    frames[20][:] = 0
    reader = FrameReader(describe())
    reader.set_truth_pn(9)
    reader.push(np.concatenate(frames))
    reader.end()
    count = reader.truth_counts()
    assert (count.good, count.bad, count.missed) == (28, 1, 1)
    assert (count.unplaced, count.gaps) == (0, 0)
    ber = reader.true_ber()
    assert (ber.errors, ber.symbols) == (2, 29 * 176)
    assert reader.true_fer().errors == 2


def test_what_was_sent_is_refused_with_a_reason():
    sent, _ = pn_frames(1)
    reader = FrameReader(sent)
    with pytest.raises(ValueError, match="this much data"):
        reader.add_truth(np.zeros(7, np.uint8))
    reader.add_truth(payload(20))
    with pytest.raises(ValueError, match=r"add_truth\(\).*reset\(\)"):
        reader.set_truth_pn(9)
    reader.reset()
    with pytest.raises(ValueError, match="2 to 62"):
        reader.set_truth_pn(1)
    with pytest.raises(ValueError, match="highest bit"):
        reader.set_truth_pn(9, poly=1)
    reader.set_truth_pn(9)
    with pytest.raises(ValueError, match=r"set_truth_pn\(\).*reset\(\)"):
        reader.add_truth(payload(20))
    no_data = FrameDesc()
    no_data.add_field("sync", field_bits("0x1ACFFC1D"))
    with pytest.raises(ValueError, match="no data field"):
        FrameReader(no_data).set_truth_pn(9)


def test_a_restored_reader_was_told_nothing():
    sent, frames = pn_frames(6)
    told = FrameReader(sent)
    told.set_truth_pn(9)
    told.push(np.concatenate(frames[:3]))
    told.end()
    assert told.true_fer().symbols == 3
    state = told.get_state()
    other = FrameReader(sent)
    other.set_truth_pn(9)
    other.push(np.concatenate(frames[:2]))
    other.end()
    other.set_state(state)
    assert np.isnan(other.true_fer().p_hat)
    assert tuple(other.truth_counts()) == (0,) * 7
    other.set_truth_pn(9)  # and may be told again
    other.push(np.concatenate(frames[3:]))
    other.end()
    assert other.true_fer().symbols == 3

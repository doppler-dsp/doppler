"""Frames on a continuous dsss stream (doppler#3083), on every face, and the
415.1-B-1 frame a caller gives one (doppler#3312).

A description on a continuous source used to be dropped without a word in C,
Python and a scene, while the CLI refused it. Now each face sends the
description's frames one after another, each over the next chunk of the data
source. The truth here is ``Ccsds415Frame.bits(data)``, sent as plain data
bits on the same stream; that the frames themselves are the C function's
period is ``native/tests/frame/test_frame_core.c``.
"""

from __future__ import annotations

import json
import subprocess

import numpy as np
import pytest

from doppler.wfm import (
    STAGE_BCH,
    STAGE_CRC16,
    Ccsds415Frame,
    Composer,
    FrameDesc,
    FrameReader,
    Segment,
    Synth,
    cli,
    field_bits,
)

FS, SPS = 1e6, 2
#: Not a whole number of chips per symbol, as a real stream's is not.
RATE = FS / SPS / 12.7
CODE = np.random.default_rng(3).integers(0, 2, 31, dtype=np.uint8)
OCTETS = 2
FRAME = Ccsds415Frame(OCTETS)
#: Three frames of data, no two the same.
DATA = np.random.default_rng(5).integers(0, 2, 3 * 8 * OCTETS, dtype=np.uint8)


def _source(**kw):
    return dict(
        type="dsss",
        fs=FS,
        sps=SPS,
        snr=100.0,
        symbol_rate=RATE,
        data_code=CODE,
        **kw,
    )


def _truth() -> np.ndarray:
    """The three periods, sent as one bit per data symbol."""
    return Composer([Segment(**_source(data=FRAME.bits(DATA)))]).compose()


def _text(bits: np.ndarray) -> str:
    return "".join(map(str, bits))


def test_every_face_sends_the_frames(tmp_path) -> None:
    """Python, its scene record, and the CLI's own flags: one waveform."""
    comp = Composer([Segment(**_source(frame=FRAME, data=DATA))])
    want = _truth()
    got = comp.compose()
    assert got.size == want.size > 0
    np.testing.assert_array_equal(got, want)

    scene = comp.to_json()
    np.testing.assert_array_equal(Composer.from_json(scene).compose(), want)

    seg = json.loads(scene)["segments"][0]
    desc = tmp_path / "period.frame.json"
    desc.write_text(json.dumps(seg.get("frame") or seg["sum"][0]["frame"]))
    out = tmp_path / "x.cf32"
    flags = {
        "--type": "dsss",
        "--fs": str(FS),
        "--sps": str(SPS),
        "--symbol-rate": repr(RATE),
        "--data-code": _text(CODE),
        "--frame": str(desc),
        "--data": _text(DATA),
        "-o": str(out),
    }
    args = [a for pair in flags.items() for a in pair]
    subprocess.run([cli._runnable(), *args], check=True)
    np.testing.assert_array_equal(np.fromfile(out, np.complex64), want)


def test_synth_sends_the_frames() -> None:
    want = _truth()
    got = Synth(**_source(frame=FRAME, data=DATA)).steps(want.size)
    np.testing.assert_array_equal(got, want)


def test_a_bch_coded_frame_is_sent_and_read_back() -> None:
    """The stream and the reader run the kernels of both CCSDS links."""

    def describe(payload=None):
        d = FrameDesc()
        d.add_field("start", field_bits("0xEB90"))
        if payload is None:
            d.add_data("frame", 40)
        else:
            d.add_field("frame", payload)
        d.add_derived("fecf", 16)
        d.add_derived("check", 8)
        d.add_stage_over(STAGE_CRC16, "frame", "fecf")
        d.add_stage_over(STAGE_BCH, "frame", "check")
        d.build()
        return d

    d = describe()
    data = np.random.default_rng(7).integers(0, 2, 120, dtype=np.uint8)
    sent = np.concatenate([describe(x).bits() for x in data.reshape(3, 40)])
    want = Composer([Segment(**_source(data=sent))]).compose()
    got = Composer([Segment(**_source(frame=d, data=data))]).compose()
    np.testing.assert_array_equal(got, want)

    sent[[20, 100, 200]] ^= 1  # one wrong bit in each frame's codeword
    reader = FrameReader(d)
    assert reader.push(sent) == 3
    assert reader.frames()["corrected"].tolist() == [1, 1, 1]
    read = np.concatenate([reader.frame_data(i) for i in range(3)])
    np.testing.assert_array_equal(read, data)


def test_a_second_gap_is_refused_and_named() -> None:
    """The period opens with its own gap, so the code-only window beside it
    would send a second one."""
    with pytest.raises(
        ValueError, match=r"opens with zeros.*code_only_symbols"
    ):
        Composer(
            [
                Segment(
                    **_source(
                        frame=FRAME,
                        data=DATA,
                        code_only_symbols=275,
                        frame_symbols=1000,
                    )
                )
            ]
        )


def test_a_frame_beside_code_only_is_refused() -> None:
    fixed = FrameDesc(payload=field_bits("0xA5"))
    fixed.build()
    with pytest.raises(ValueError, match="frame would be ignored"):
        Composer([Segment(**_source(frame=fixed, dsss_code_only=1))])


@pytest.mark.parametrize("octets", [1, 17, 1017])
def test_ccsds415_frame_checks_what_it_sends(octets: int) -> None:
    f = Ccsds415Frame(octets)
    data = np.random.default_rng(octets).integers(
        0, 2, 8 * octets, dtype=np.uint8
    )
    bits = f.bits(data)
    assert bits.size == f.nbits == 275 + 128 + 16 + 40 + 8 * octets + 16
    np.testing.assert_array_equal(f.read_field_bits(bits, "data"), data)
    assert f.read_field(bits, "start") == 0xEB90
    assert f.read_field(bits, "length") == 5 + octets + 2 - 1
    assert f.crc_ok(bits) == 1
    bits[f.field_off(f.field_index("seq"))] ^= 1
    assert f.crc_ok(bits) == 0


@pytest.mark.parametrize(
    ("kw", "why"),
    [
        ({"data_octets": 0}, "1 to 1,017 octets"),
        ({"data_octets": 1018}, "1 to 1,017 octets"),
        ({"data_octets": 17, "scid": 1024}, "scid is 10 bits"),
        ({"data_octets": 17, "vcid": -1}, "vcid is 6 bits"),
        ({"data_octets": 17, "seq": 256}, "seq is 8 bits"),
        ({"data_octets": 17, "gap_sym": 0}, "at least one symbol"),
    ],
)
def test_ccsds415_frame_refuses_in_the_c_functions_words(kw, why) -> None:
    with pytest.raises(ValueError, match=why):
        Ccsds415Frame(**kw)


def test_ccsds415_frame_bits_refuses_part_of_a_data_field() -> None:
    with pytest.raises(ValueError, match="whole number"):
        FRAME.bits(DATA[:-1])

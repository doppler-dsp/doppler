"""An UNSPREAD frame: the same descriptor, across all three wfmgen
interfaces -- Python, the C CLI, and the scene JSON.

``sync`` / ``acq_code`` / ``acq_reps`` / ``crc`` describe a frame's bit
layout, and until this change they reached the samples only through
``type="dsss"``. On every unspread interface they were accepted, stored, and
readable back — and applied nowhere. ``wfmgen --type bpsk --sync … --crc
crc16`` exited 0 and produced a waveform byte-identical to the unframed run;
``Synth(type="bits", sync=…)`` did the same and handed the sync word back
from ``s.sync`` as if it had been used.

What made that survivable is that no test asserted a frame kwarg CHANGES
anything. The DSSS path was covered; the unspread path had nothing to be
wrong about, because nothing looked. So these tests are behavioural
throughout — never "the flag was accepted", always "the samples moved, and
moved to the descriptor's own bits".

The three interfaces are the point. They converge on one construction path
(``dp_wfm_compose_build_synth``), so a frame honoured on one and dropped on
another is the failure this file exists to catch:

- Python kwargs through ``Segment`` / ``Composer``;
- the C CLI's own flags;
- a ``--record`` JSON round-trip through ``--from-file``.

``Synth``-level assertions live in ``test_wfm_synth.py``, which owns that
type. See ``docs/design/rx-test.md`` §7 for the descriptor.
"""

from __future__ import annotations

import json
import subprocess

import numpy as np
import pytest

from doppler.wfm import (
    STAGE_CRC16,
    Composer,
    Frame,
    FrameDesc,
    Segment,
    Synth,
    cli,
    crc16,
    field_bits,
)
from doppler.wfm.wfm import _SynthEngine

SPS = 4
FS = 1e6
SYNC = np.array([1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1], np.uint8)  # Barker13
ACQ = np.array([1, 0] * 4, np.uint8)
REPS = 4
PAYLOAD = np.array([0, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 0, 1, 1, 0], np.uint8)
NBITS = len(ACQ) * REPS + len(SYNC) + len(PAYLOAD) + 16


def _bits(a) -> str:
    return "".join(str(int(b)) for b in a)


def _field(a, reps: int = 1) -> str:
    """The canonical Field text a record writes for bits ``a``: hex when the
    length is a multiple of 4, 0/1 otherwise, and ``*REPS`` above one --
    the rule dp_wfm_field_format states (wfm_frame.h)."""
    if len(a) % 4 == 0:
        text = "0x" + format(int(_bits(a), 2), f"0{len(a) // 4}x")
    else:
        text = _bits(a)
    return text + (f"*{reps}" if reps > 1 else "")


def _framed_desc() -> FrameDesc:
    """``[preamble x reps | sync | data | CRC-16]`` as one description: on
    an unspread type the preamble is the description's first field."""
    d = FrameDesc()
    d.add_field("acq", np.tile(ACQ, REPS))
    d.add_field("sync", SYNC)
    d.add_data("payload", len(PAYLOAD))
    d.add_derived("crc", 16)
    d.add_stage_over(STAGE_CRC16, "payload", "crc")
    return d


def _seg_kwargs(framed: bool) -> dict:
    """The payload as a data source, one frame of it: framed, it is
    ``[preamble x reps | sync | payload | CRC-16]``; unframed, the bits as
    given (no CRC: none is the default). The run is the data's, so no
    num_samples."""
    kw = {
        "type": "bits",
        "fs": FS,
        "sps": SPS,
        "data": PAYLOAD.tobytes(),
        "modulation": "bpsk",
    }
    if framed:
        kw["frame"] = _framed_desc()
    return kw


def _compose(framed: bool) -> np.ndarray:
    return np.asarray(Composer([Segment(**_seg_kwargs(framed))]).compose())


def _cli(args, tmp_path, name="out.dat"):
    out = tmp_path / name
    p = subprocess.run(
        [cli._runnable(), *args, "--output", str(out)],
        capture_output=True,
        text=True,
        timeout=120,
    )
    return p, out


def _cli_frame_args(framed: bool) -> list[str]:
    args = [
        "--type",
        "bits",
        "--modulation",
        "bpsk",
        "--data",
        _bits(PAYLOAD),
        "--fs",
        str(FS),
        "--sps",
        str(SPS),
    ]
    if framed:
        args += [
            "--acq-code",
            f"{_bits(ACQ)}*{REPS}",
            "--sync",
            _bits(SYNC),
            "--crc",
            "crc16",
        ]
    return args


# ── the Python interface ─────────────────────────────────────────────────────


def test_a_frame_changes_the_composed_waveform():
    """The assertion whose absence was the defect, at the documented API."""
    plain, framed = _compose(False), _compose(True)
    assert plain.size == len(PAYLOAD) * SPS and framed.size == NBITS * SPS
    assert not np.array_equal(plain, framed[: plain.size])


def test_the_composed_frame_is_the_descriptors_bits():
    """`[preamble x reps | sync | payload | CRC-16]`, in that order.

    Checked at one sample per symbol so the mapping is direct (BPSK sends
    bit 0 as +1 and bit 1 as -1), and against a CRC computed by the library's
    own ``crc16`` — the same kernel the frame assembler uses, so a wrong
    trailer position or bit order fails here rather than at a receiver.
    """
    kw = _seg_kwargs(True) | {"sps": 1, "fs": 1.0}
    y = np.asarray(Composer([Segment(**kw)]).compose()).real

    crc = crc16(PAYLOAD)
    trailer = np.array([(crc >> (15 - i)) & 1 for i in range(16)], np.uint8)
    want = np.concatenate([np.tile(ACQ, REPS), SYNC, PAYLOAD, trailer])

    assert len(want) == NBITS
    np.testing.assert_allclose(y[:NBITS], 1.0 - 2.0 * want, atol=1e-6)


def test_more_frames_are_more_data():
    """One descriptor, a multi-frame record: each frame is the next
    ``data_len`` chunk of the data, so three chunks are three frames and the
    run is exactly those -- nothing cycled (doppler#1718). Three copies of
    one payload make three identical frames, which is what a frame error
    rate scored over many frames of one description reads."""
    kw = _seg_kwargs(True) | {
        "sps": 1,
        "fs": 1.0,
        "data": np.tile(PAYLOAD, 3).tobytes(),
        "data_len": len(PAYLOAD),
    }
    y = np.asarray(Composer([Segment(**kw)]).compose())

    assert y.size == 3 * NBITS
    np.testing.assert_allclose(y[:NBITS], y[NBITS : 2 * NBITS], atol=1e-6)
    np.testing.assert_allclose(y[:NBITS], y[2 * NBITS :], atol=1e-6)


@pytest.mark.parametrize("wtype", ["bpsk", "qpsk", "pn"])
def test_a_frame_the_type_cannot_carry_is_refused(wtype):
    """Refused at construction, with nothing built.

    These source their symbols from the PN LFSR, so there is no length to
    bound a payload. The composer used to accept them and drop the frame; a
    build-time failure would have become a silent gap, so the check runs in
    ``dp_wfm_compose_create`` before anything exists.
    """
    kw = _seg_kwargs(True) | {"type": wtype}
    kw.pop("data")
    kw.pop("modulation")
    with pytest.raises((ValueError, RuntimeError)):
        Composer([Segment(**kw)]).compose()


# ── the C CLI ────────────────────────────────────────────────────────────────


def test_the_cli_frame_flags_reach_the_samples(tmp_path):
    pf, framed = _cli(_cli_frame_args(True), tmp_path, "f.dat")
    pu, plain = _cli(_cli_frame_args(False), tmp_path, "u.dat")

    assert pf.returncode == 0, pf.stderr
    assert pu.returncode == 0, pu.stderr
    assert framed.read_bytes() != plain.read_bytes()


def test_the_cli_and_the_composer_agree(tmp_path):
    """Same description, same bytes. Two interfaces that disagree are worse
    than one that is wrong, because nothing says which to believe."""
    p, out = _cli(_cli_frame_args(True), tmp_path)
    assert p.returncode == 0, p.stderr

    from_cli = np.frombuffer(out.read_bytes(), np.complex64)
    np.testing.assert_allclose(from_cli, _compose(True), atol=1e-6)


def test_the_cli_frame_is_the_frame_objects_bits(tmp_path):
    """The CLI face of `dp_wfm_frame_fixed`: its wire bits ARE `Frame`'s.

    `wfm_frame.h` says the common frame is the one layout every face reaches
    -- the CLI's `--acq-code`/`--sync`/`--crc`, a scene's keys, the `Frame`
    object. `Frame` pins its own face in C (`test_frame_core.c`); this pins
    the CLI's against it, so two faces are held to one builder rather than
    each to its own expectation. Read at one sample per symbol, where BPSK
    sends bit 0 as +1 and bit 1 as -1.
    """
    from doppler.wfm import Frame

    args = _cli_frame_args(True)
    args[args.index("--sps") + 1] = "1"
    args[args.index("--fs") + 1] = "1"
    p, out = _cli(args, tmp_path)
    assert p.returncode == 0, p.stderr

    y = np.frombuffer(out.read_bytes(), np.complex64).real[:NBITS]
    wire = (y < 0).astype(np.uint8)
    frame = Frame(
        preamble=np.tile(ACQ, REPS), sync=SYNC, payload=PAYLOAD, crc="crc16"
    )
    assert frame.nbits == NBITS
    assert np.array_equal(wire, frame.bits())


def test_the_cli_refuses_with_the_reason(tmp_path):
    """Exit 2 and a message naming the replacement — not exit 0 and silence,
    and not the generic 'could not build the waveform spec' either.

    A framed `--type bpsk` is not refused for its TYPE: a data source is the
    payload every framed type takes, so what is left to refuse is a frame
    with no data source at all -- which is the same thing `--type bits` is
    refused for.
    """
    p, _ = _cli(
        ["--type", "bpsk", "--sync", _bits(SYNC), "--count", "256"], tmp_path
    )
    assert p.returncode == 2
    assert "payload" in p.stderr
    assert "--data" in p.stderr, (
        "the refusal must name the flag that removes it"
    )

    # And with a data source, the same command BUILDS.
    ok, _ = _cli(
        ["--type", "bpsk", "--sync", _bits(SYNC), "--data", "pn:64:7"],
        tmp_path,
    )
    assert ok.returncode == 0, ok.stderr

    # A type with no bit stream at all is still refused, payload or not.
    ch, _ = _cli(
        [
            "--type",
            "chirp",
            "--sync",
            _bits(SYNC),
            "--data",
            "pn:64:15",
        ],
        tmp_path,
    )
    assert ch.returncode == 2
    assert "--type bits/bpsk/qpsk/pn" in ch.stderr

    p2, _ = _cli(
        [
            "--type",
            "bits",
            "--modulation",
            "bpsk",
            "--sync",
            _bits(SYNC),
            "--count",
            "256",
        ],
        tmp_path,
    )
    assert p2.returncode == 2
    assert "--data" in p2.stderr


def test_a_framing_flag_never_writes_an_unframed_waveform(tmp_path):
    """`--sync`/`--crc` build a description, and a description over nothing
    to frame must not be sent as though it were a frame (doppler#1617).

    The flags once framed through the source itself, and a source with no
    data source refused them. Building the description first would have let
    `--type bpsk --sync 1010` exit 0 with a sync-only frame; each of these
    still refuses, naming the fix, with the sentence the bridge uses for the
    same source (one rule, shared through dp_wfm_framing_flags_error).
    """
    bad = {
        # the type's own first refusal wins where it has one
        ("--type", "bits", "--modulation", "bpsk", "--sync", "1010"): (
            "type=bits"
        ),
        # a type that carries a bit stream, but no data source to fill it
        ("--type", "bpsk", "--sync", "1010"): "--data",
        ("--type", "qpsk", "--sync", "1010", "--crc", "crc16"): "--data",
        # a type with no bit stream at all cannot be framed
        ("--type", "tone", "--sync", "1010"): "no bit stream",
    }
    for args, needle in bad.items():
        p, _ = _cli(list(args), tmp_path)
        assert p.returncode == 2, (args, p.stderr)
        assert needle in p.stderr, (args, p.stderr)

    # A dsss burst of preamble and sync alone is a burst, not a refusal.
    ok, _ = _cli(
        [
            "--type",
            "dsss",
            "--acq-code",
            "0x9",
            "--data-code",
            "0xd",
            "--sync",
            "1010",
            "--sps",
            "1",
        ],
        tmp_path,
    )
    assert ok.returncode == 0, ok.stderr


# ── the record round-trip ────────────────────────────────────────────────────


def test_the_record_carries_the_frame_and_rebuilds_it(tmp_path):
    """A record that omits the frame rebuilds a different waveform.

    ``add_dsss_fields`` was type-gated, so a framed ``bits`` record wrote no
    ``acq_code``/``sync``/``crc`` at all — and ``--from-file`` then produced
    an unframed stream from a file that looked complete. Both halves of
    ``wfm_json.c`` are checked here, because either one alone is silent.
    """
    rec = tmp_path / "rec.json"
    p, out = _cli(
        [*_cli_frame_args(True), "--record", str(rec)], tmp_path, "a.dat"
    )
    assert p.returncode == 0, p.stderr

    seg = json.loads(rec.read_text(encoding="utf-8"))["segments"][0]
    # The flat flags are retired from the record: the frame is ONE object,
    # its preamble a first field (repetitions ride in the Field) and its
    # CRC a stage over the payload and its trailer.
    assert not {"acq_code", "acq_reps", "sync", "crc"} & set(seg)
    fields = seg["frame"]["fields"]
    assert [f["name"] for f in fields] == [
        "preamble",
        "sync",
        "payload",
        "crc",
    ]
    assert fields[0]["spec"] == _field(ACQ, REPS)
    assert fields[1]["spec"] == _bits(SYNC)
    assert [s["kind"] for s in seg["frame"]["stages"]] == ["crc16"]

    p2, out2 = _cli(["--from-file", str(rec)], tmp_path, "b.dat")
    assert p2.returncode == 0, p2.stderr
    assert out2.read_bytes() == out.read_bytes()


def test_an_unframed_record_stays_unframed(tmp_path):
    """A run with no preamble or sync word records no frame at all, and
    replays with no CRC trailer: none is the default now, so nothing needs
    to survive in the record for the replay to stay unframed."""
    rec = tmp_path / "rec.json"
    p, out = _cli(
        [*_cli_frame_args(False), "--record", str(rec)], tmp_path, "a.dat"
    )
    assert p.returncode == 0, p.stderr

    seg = json.loads(rec.read_text(encoding="utf-8"))["segments"][0]
    assert not {"acq_code", "sync", "crc", "frame"} & set(seg)

    p2, out2 = _cli(["--from-file", str(rec)], tmp_path, "b.dat")
    assert p2.returncode == 0, p2.stderr
    assert out2.read_bytes() == out.read_bytes()


# ── a frame the CALLER built, reaching Python through the scene JSON ─────────


def _carried(with_frame: bool) -> np.ndarray:
    """The same payload, carried flat or inside a description -- never both,
    because a description is the whole frame (doppler#1683)."""
    seg = {
        "type": "bits",
        "fs": FS,
        "sps": SPS,
        "modulation": "bpsk",
    }
    if not with_frame:
        seg["data"] = _bits(PAYLOAD)  # the payload alone, as given
    else:
        seg["frame"] = {
            "fields": [
                {"name": "sync", "spec": _bits(SYNC)},
                {"name": "payload", "spec": _bits(PAYLOAD)},
            ]
        }
    return np.asarray(
        Composer.from_json(json.dumps({"segments": [seg]})).compose()
    )


def test_python_reaches_a_carried_frame_with_no_new_binding():
    """The whole point of the ``frame`` key, demonstrated end to end.

    ``Composer.from_json`` is the same C code ``wfmgen --from-file`` runs, so
    a description crosses into Python through the scene JSON as well as
    through ``Segment(frame=...)`` (the sugar pinned against it below).

    Behavioural, per this file's own rule — not "the key was accepted" but
    "the samples moved". A carried frame puts the sync word on the wire ahead
    of the payload, which an unframed scene does not.
    """
    flat, carried = _carried(False), _carried(True)
    assert not np.array_equal(flat, carried[: flat.size])


def test_a_carried_frame_survives_the_python_round_trip():
    """It goes back OUT again, so a scene read and re-written keeps its frame.

    The reader and the writer are separate functions in ``wfm_json.c``; a
    description that parsed but did not re-emit would make ``from_json`` ->
    ``to_json`` quietly drop the frame, and the next ``--from-file`` of that
    output would rebuild the derived one.
    """
    seg = {
        "type": "bits",
        "fs": FS,
        "sps": SPS,
        "modulation": "bpsk",
        "frame": {
            "fields": [
                {"name": "sync", "spec": _bits(SYNC)},
                {"name": "payload", "spec": _bits(PAYLOAD)},
            ]
        },
    }
    once = Composer.from_json(json.dumps({"segments": [seg]})).to_json()
    got = json.loads(once)["segments"][0]["frame"]
    assert got["fields"][0]["name"] == "sync"
    assert got["fields"][0]["spec"] == _field(SYNC)
    # And again, so the second pass is a fixed point rather than a decay.
    twice = Composer.from_json(once).to_json()
    assert json.loads(twice)["segments"][0]["frame"] == got


# ── `frame=` on a source (just-makeit#1711) ─────────────────────────────────


def test_segment_takes_a_framedesc_directly():
    """The ergonomic form, and the exact bar its adoption has to clear.

    `FrameDesc` is already generated and `Composer.from_json` already carries
    a description into C, so nothing here is a new capability -- this is
    sugar over the path `test_python_reaches_a_carried_frame_with_no_new_
    binding` pins. That is why the assertion is not "it does not raise" but
    "it renders the SAME bytes as the JSON route": sugar that produces a
    different waveform from the interchange it wraps is worse than no sugar.

    Do not delete the JSON tests when this passes. The scene JSON is the
    interchange -- it is what `wfmgen --from-file` eats and what a recorded
    capture replays through -- and this only spares a caller from spelling
    it. Deleting them would retire the thing being wrapped.
    """
    desc = FrameDesc(np.zeros(0, np.uint8), SYNC, PAYLOAD, crc="none")
    seg = Segment(
        type="bits",
        fs=FS,
        sps=SPS,
        modulation="bpsk",
        frame=desc,
    )
    direct = np.asarray(Composer([seg]).compose())
    assert np.array_equal(direct, _carried(True))


def _desc() -> FrameDesc:
    return FrameDesc(np.zeros(0, np.uint8), SYNC, PAYLOAD, crc="crc16")


def _recorded(src) -> dict | None:
    """A source's frame, read the one way it is read back: the record.

    `frame=` is an input. The composer's JSON (the scene's "frame" key) is
    where a source's frame is read, so every check below goes through it.
    """
    seg = Segment.sum(src)
    return json.loads(Composer(seg).to_json())["segments"][0].get("frame")


def test_the_record_carries_the_description():
    got = _recorded(Synth(type="bits", sps=SPS, frame=_desc()))
    assert [f.get("name") for f in got["fields"]] == ["sync", "payload", "crc"]
    assert got["stages"][0]["kind"] == "crc16"
    # (bpsk: a bits source with no frame has nothing to send at all)
    assert _recorded(Synth(type="bpsk", sps=SPS)) is None
    assert _recorded(Synth(type="bpsk", sps=SPS, frame=None)) is None


def test_a_frame_and_a_framedesc_are_one_description():
    frame = _desc()
    frame.build()
    assert _recorded(Synth(type="bits", sps=SPS, frame=frame)) == _recorded(
        Synth(type="bits", sps=SPS, frame=_desc())
    )


def test_frame_refuses_text_naming_the_object_and_the_scene_key():
    """An object takes a description; JSON text is a scene's "frame" key."""
    text = json.dumps(_recorded(Synth(type="bits", sps=SPS, frame=_desc())))
    with pytest.raises(ValueError, match=r"FrameDesc.*\"frame\" key"):
        Synth(type="bits", frame=text)


def test_frame_is_a_snapshot_not_a_reference():
    """The source copies: a later add_field, or freeing the FrameDesc, does
    not reach it -- which is why `Composer.segments` can hand one back."""
    desc = FrameDesc()
    desc.add_field("sync", SYNC)
    src = Synth(type="bits", sps=SPS, frame=desc)
    before = _recorded(src)
    desc.add_field("payload", PAYLOAD)
    del desc
    assert _recorded(src) == before


def test_a_refused_frame_keeps_the_old_one():
    src = Synth(type="bpsk", sps=SPS, frame=_desc())
    before = _recorded(src)
    with pytest.raises(ValueError, match="FrameDesc"):
        src.frame = '{"fields": []}'
    with pytest.raises(TypeError, match="frame_desc"):
        src.frame = 3
    assert _recorded(src) == before
    src.frame = None
    assert _recorded(src) is None


def test_the_getter_today_returns_the_recorded_json():
    """Pins jm's getter as it is, so dropping it is a deliberate change.

    `frame=` is an input and is read back from the record; the getter
    exists only because jm requires `format_fn` (doppler#1694, pending
    just-makeit#1753). Today it gives the JSON the record carries.
    """
    src = Synth(type="bits", sps=SPS, frame=_desc())
    assert json.loads(src.frame) == _recorded(src)
    assert Synth(type="bits", sps=SPS).frame is None


def test_frame_survives_the_composer_record():
    """to_json writes the description and from_json rebuilds the same
    samples and the same record: `frame=` round-trips through the record."""
    seg = Segment(
        type="bits",
        fs=FS,
        sps=SPS,
        modulation="bpsk",
        frame=_desc(),
    )
    text = Composer([seg]).to_json()
    again = Composer.from_json(text)
    assert again.to_json() == text
    assert np.array_equal(
        np.asarray(again.compose()), np.asarray(Composer([seg]).compose())
    )


# ── a data field from Python: FrameDesc.add_data (doppler#1786) ────────────
#
# `data:LEN` used to reach a description only as text -- a scene's "frame"
# key, the CLI's --frame FILE -- so a Python `frame=` could carry a fixed
# payload and nothing more. add_data is the object door to the same field;
# these hold the two doors to one waveform over a source of several frames.

_DLEN = 24
# 60 bits: two whole 24-bit frames and a third of 12 bits padded with fill.
_DSRC = np.random.default_rng(1786).integers(0, 2, 60, dtype=np.uint8)
_FILL = np.array([1, 0], np.uint8)
_DFRAME = {
    "fields": [
        {"name": "sync", "spec": _bits(SYNC)},
        {"name": "payload", "spec": f"data:{_DLEN}"},
        {"name": "crc", "bits": 16, "derived_by": 1},
    ],
    "stages": [{"kind": "crc16", "first_field": 1, "n_fields": 2}],
}
_DBITS = len(SYNC) + _DLEN + 16


def _data_desc() -> FrameDesc:
    """`[sync | data:24 | crc16]`, described from Python."""
    d = FrameDesc()
    d.add_field("sync", SYNC)
    d.add_data("payload", _DLEN)
    d.add_derived("crc", 16)
    d.add_stage_over(STAGE_CRC16, "payload", "crc")
    return d


def _data_segment(sps: int = SPS, fs: float = FS) -> Segment:
    return Segment(
        type="bits",
        fs=fs,
        sps=sps,
        modulation="bpsk",
        frame=_data_desc(),
        data=_DSRC,
        fill=_FILL,
    )


def test_add_data_is_the_field_data_len_describes():
    """The object door records the field the text door writes."""
    rec = json.loads(Composer([_data_segment()]).to_json())
    got = rec["segments"][0]["frame"]
    assert got["fields"] == _DFRAME["fields"]
    assert got["stages"] == _DFRAME["stages"]


def test_add_data_sends_each_chunk_of_a_multi_frame_source():
    """Three frames, each the next 24-bit chunk under the same sync word,
    the last padded from fill, each with its own CRC-16. Read at one sample
    per symbol: BPSK sends bit 0 as +1 and bit 1 as -1."""
    y = np.asarray(Composer([_data_segment(1, 1.0)]).compose()).real
    assert y.size == 3 * _DBITS
    wire = (y < 0).astype(np.uint8).reshape(3, _DBITS)
    padded = np.concatenate([_DSRC, np.tile(_FILL, 6)])
    for k in range(3):
        chunk = padded[k * _DLEN : (k + 1) * _DLEN]
        crc = crc16(chunk)
        trailer = np.array(
            [(crc >> (15 - i)) & 1 for i in range(16)], np.uint8
        )
        assert np.array_equal(
            wire[k], np.concatenate([SYNC, chunk, trailer])
        ), f"frame {k}"


def test_add_data_matches_the_cli_and_the_scene_byte_for_byte(tmp_path):
    """One description, three faces, one waveform: Python's add_data, the
    CLI's --frame FILE with `data:24`, and a scene's "frame" key."""
    py = np.asarray(Composer([_data_segment()]).compose(), np.complex64)

    frame_file = tmp_path / "frame.json"
    frame_file.write_text(json.dumps(_DFRAME), encoding="utf-8")
    p, out = _cli(
        [
            "--type",
            "bits",
            "--modulation",
            "bpsk",
            "--fs",
            str(FS),
            "--sps",
            str(SPS),
            "--frame",
            str(frame_file),
            "--data",
            _bits(_DSRC),
            "--fill",
            _bits(_FILL),
        ],
        tmp_path,
    )
    assert p.returncode == 0, p.stderr
    assert out.read_bytes() == py.tobytes()

    seg = {
        "type": "bits",
        "fs": FS,
        "sps": SPS,
        "modulation": "bpsk",
        "data": _bits(_DSRC),
        "fill": _bits(_FILL),
        "frame": _DFRAME,
    }
    scene = Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    assert np.asarray(scene.compose(), np.complex64).tobytes() == py.tobytes()


@pytest.mark.parametrize(
    ("name", "n"),
    [("more", 0), ("sync", 8), ("more", 261121)],  # DP_WFM_FIELD_MAX_BITS + 1
    ids=["zero-length", "name-taken", "past-the-field-bound"],
)
def test_add_data_refuses_what_the_field_text_refuses(name, n):
    with pytest.raises(ValueError, match="cannot append a data field"):
        _data_desc().add_data(name, n)


# ── a derived field must name its producer (doppler#1155) ───────────────────


def _derived_scene(derived_by):
    """`[payload | CRC]`, with the CRC field's producer named or not.

    ``derived_by`` is the producing stage's index PLUS ONE, so ``1`` names
    stage 0, and ``0``/absent means "the caller supplies this field" — which,
    for a field with a declared length and no bits, is a description nothing
    can build.
    """
    crc = {"name": "crc", "bits": 16}
    if derived_by is not None:
        crc["derived_by"] = derived_by
    return json.dumps(
        {
            "version": 1,
            "segments": [
                {
                    "type": "bits",
                    "fs": FS,
                    "sps": SPS,
                    "modulation": "bpsk",
                    "frame": {
                        "fields": [
                            {"name": "payload", "spec": _bits(PAYLOAD)},
                            crc,
                        ],
                        "stages": [
                            {
                                "kind": "crc16",
                                "first_field": 0,
                                "n_fields": 2,
                            }
                        ],
                    },
                }
            ],
        }
    )


def test_a_derived_field_with_no_producing_stage_is_refused():
    """The scene is REFUSED, where it used to generate a wrong waveform.

    Behavioural, per this file's rule, and the behaviour pinned is a refusal:
    before doppler#1155 the unclaimed field laid out at zero length, so the
    frame came out short, the CRC stage ran over a cover whose tail no longer
    existed, and a record was produced with no error anywhere. A test
    asserting "it composes" would have passed against that.
    """
    with pytest.raises(ValueError):
        Composer.from_json(_derived_scene(None))


def test_the_same_description_composes_once_its_producer_is_named():
    """And it is the FULL frame, which is what says the refusal was needed.

    Without this, the check above would be satisfied by a reader that refused
    the shape outright — including the correct spelling of it.
    """
    x = np.asarray(Composer.from_json(_derived_scene(1)).compose())
    assert len(x) == (len(PAYLOAD) + 16) * SPS

    # The payload's own bits survive, at the head of the frame. They did not
    # in the unclaimed form: the CRC stage overwrote them.
    got = (x.real[::SPS] < 0).astype(np.uint8)[: len(PAYLOAD)]
    assert np.array_equal(got, PAYLOAD)


# ── a pn_poly wider than its register (doppler#1636) ─────────────────────────


@pytest.mark.parametrize(
    "make",
    [
        lambda poly: Composer(
            [Segment(type="pn", pn_length=5, pn_poly=poly, num_samples=32)]
        ).compose(),
        lambda poly: _SynthEngine("pn", pn_length=5, pn_poly=poly),
        lambda poly: Synth(type="pn", pn_length=5, pn_poly=poly).steps(32),
    ],
    ids=["composer", "synth-engine", "synth"],
)
def test_a_pn_poly_above_its_register_is_refused(make):
    """0x40 has no tap inside a 5-bit register, and the generator masked it
    to a register with no feedback: the seed, then zeros. Both Python doors
    refuse it -- the composer, and the synth bound straight to the builder --
    while the same register's MLS polynomial still builds."""
    with pytest.raises((ValueError, RuntimeError, MemoryError)):
        make(0x40)
    make(0x12)


# ── a dsss source missing a code (doppler#1696) ──────────────────────────────

_ACQ = "pn:31:5"
_DATA = "pn:15:4"
# A dsss frame is a description (the flat `sync` key is retired).
_SYNC_FRAME = {"fields": [{"name": "sync", "spec": "0101"}]}


def _as_kwarg(v):
    """A scene value as the Python kwarg that spells it: code text becomes
    bits, a "frame" dict becomes a FrameDesc."""
    if isinstance(v, dict):
        d = FrameDesc()
        for f in v["fields"]:
            d.add_field(f["name"], field_bits(f["spec"]))
        return d
    return field_bits(v) if isinstance(v, str) else v


def _scene_why(seg: dict) -> str:
    """The reason a scene gives: dp_wfm_compose_from_json_why's sentence."""
    with pytest.raises(ValueError) as scene:
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    return str(scene.value)


@pytest.mark.parametrize(
    ("codes", "field"),
    [
        ({}, "give acq_code"),
        ({"data_code": _DATA}, "give acq_code"),
        ({"acq_code": _ACQ, "frame": _SYNC_FRAME}, "give data_code"),
        ({"frame": _SYNC_FRAME}, "give data_code"),
        ({"symbol_rate": 1e3}, "give data_code"),
    ],
    ids=[
        "nothing",
        "data-code-only",
        "sync-no-data-code",
        "sync-alone",
        "continuous",
    ],
)
def test_a_dsss_source_missing_a_code_names_it(codes, field):
    """Each refusal names the code to give, and the composer, the
    standalone Synth and a scene say the SAME sentence, because all three
    ask dp_wfm_scene_error. The Composer's create carries it through
    create_why (just-makeit gh-1755) instead of "<create> failed"."""
    kw = {k: _as_kwarg(v) for k, v in codes.items()}
    why = _scene_why({"type": "dsss", "sps": 2, "fs": 1e6, **codes})
    assert field in why, why

    with pytest.raises(ValueError) as synth:
        Synth(type="dsss", sps=2, fs=1e6, **kw).steps(8)
    assert str(synth.value) == why

    with pytest.raises(ValueError) as comp:
        Composer([Segment(type="dsss", sps=2, fs=1e6, num_samples=64, **kw)])
    assert str(comp.value) == why


def test_a_preamble_alone_is_a_valid_dsss_burst():
    """The documented edge (waveforms.md, "The burst anatomy"): acq_code with
    no sync and no payload is an acquisition stimulus, reps x the code."""
    acq = field_bits(_ACQ)
    x = Composer(type="dsss", sps=2, acq_code=acq, acq_reps=3).compose()
    assert len(x) == 3 * len(acq) * 2


# ── a continuous dsss chip rate below its symbol rate (doppler#1706) ─────────


def test_a_continuous_dsss_below_one_chip_per_symbol_is_named(tmp_path):
    """At the default fs=1.0, symbol_rate=1000 leaves no chips per symbol.
    The scene, the composer, the standalone Synth and the CLI name the
    rate, one sentence on all four, and the same source at a real fs
    composes."""
    seg = {
        "type": "dsss",
        "sps": 2,
        "symbol_rate": 1000.0,
        "data_code": _DATA,
        "num_samples": 64,
    }
    why = _scene_why(seg)
    assert "chip rate fs / sps is below symbol_rate" in why, why

    code = field_bits(_DATA)
    with pytest.raises(ValueError) as comp:
        Composer(
            [
                Segment(
                    type="dsss",
                    sps=2,
                    symbol_rate=1000.0,
                    data_code=code,
                    num_samples=64,
                )
            ]
        )
    assert str(comp.value) == why
    with pytest.raises(ValueError) as synth:
        Synth(
            type="dsss", sps=2, fs=1.0, symbol_rate=1000.0, data_code=code
        ).steps(8)
    assert str(synth.value) == why

    p, _ = _cli(
        [
            "--type",
            "dsss",
            "--sps",
            "2",
            "--symbol-rate",
            "1000",
            "--data-code",
            _DATA,
            "--count",
            "64",
        ],
        tmp_path,
    )
    assert p.returncode == 2, p.stderr
    assert f"error: --symbol-rate 1000, --fs 1, --sps 2: {why}" in p.stderr

    seg["fs"] = 1e6
    x = Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    assert len(x.compose()) == 64


def test_the_composer_raises_any_scene_reason_verbatim():
    """create_why is the scene validator's channel, not a dsss one: a
    refusal from any rule reaches ValueError word for word -- here the
    pn_poly rule (doppler#1636), the same sentence a scene gives."""
    why = _scene_why({"type": "pn", "pn_length": 5, "pn_poly": 0x40})
    assert why.startswith("pn_poly has a bit at or above bit pn_length"), why
    with pytest.raises(ValueError) as comp:
        Composer([Segment(type="pn", pn_length=5, pn_poly=0x40)])
    assert str(comp.value) == why


def test_the_cli_prefixes_its_flag_to_the_frame_sentence(tmp_path):
    """The sentence names the FIELD on every face; the CLI adds its own
    flag context in front, as it does for the rate refusal."""
    why = _scene_why(
        {"type": "dsss", "sps": 2, "acq_code": _ACQ, "frame": _SYNC_FRAME}
    )
    p, _ = _cli(
        [
            "--type",
            "dsss",
            "--sps",
            "2",
            "--acq-code",
            _ACQ,
            "--sync",
            "0101",
        ],
        tmp_path,
    )
    assert p.returncode == 2, p.stderr
    assert f"error: --data-code: {why}" in p.stderr, p.stderr


# ── a data description is receivable (doppler#1789) ─────────────────────────
#
# A data field has no bits until a source draws them, so build() cannot
# materialise one -- but a receiver needs only the field's LENGTH. build()
# lays the description out; bits() has no single frame to repeat and says so;
# deframe() and check() read the layout.


def _data_rx(chunk: np.ndarray) -> np.ndarray:
    """What a transmitter sends for `chunk`: the same shape, payload given."""
    return np.asarray(
        Frame(sync=SYNC, payload=chunk, crc="crc16").bits(), np.uint8
    )


def test_a_data_description_builds_and_has_no_single_frame():
    d = _data_desc()
    d.build()
    assert d.nbits == _DBITS
    with pytest.raises(ValueError, match="give its data to the source, data="):
        d.bits()  # no frame of its own: nothing fabricated
    assert d.bits(0).size == 0
    with pytest.raises(ValueError, match="need >= "):
        d.bits(out=np.empty(d.nbits - 1, np.uint8))


def test_an_unbuilt_description_says_to_build_it():
    d = FrameDesc(sync=SYNC)
    with pytest.raises(ValueError, match=r"call build\(\) first"):
        d.bits()
    d.build()
    assert np.array_equal(d.bits(2), np.tile(SYNC, 2))


def test_a_data_description_deframes_and_checks_a_received_frame():
    d = _data_desc()
    d.build()
    chunk = _DSRC[:_DLEN]
    rx = _data_rx(chunk)
    got = np.asarray(d.deframe(rx))
    assert len(got) == _DBITS
    off = d.field_off(d.field_index("payload"))
    assert np.array_equal(got[off : off + _DLEN], chunk)
    assert d.check(rx).passed == 1
    bad = rx.copy()
    bad[off + 3] ^= 1
    assert d.check(bad).passed == 0


# ── `sync` and `crc` are retired (doppler#1617) ─────────────────────────────
#
# The frame is ONLY a description. The flat `sync` word and the `crc` name
# were a second statement of what a description already says, so they are
# gone from the source objects and the scene: any value is refused, and the
# refusal names `frame`. (An empty `sync=b""` array is the one exception the
# binding accepts, and is not exercised here.)

_CARRIED = {"fields": [{"name": "payload", "spec": "1010"}]}


@pytest.mark.parametrize("crc", ["crc16", "none"])
def test_a_scene_crc_is_refused_naming_frame(crc):
    """Any value, `none` included: the key itself is retired."""
    why = _scene_why({"type": "bits", "crc": crc, "frame": _CARRIED})
    assert '"crc" is retired' in why and '"frame"' in why, why
    # Beside no description at all it is refused the same way.
    assert '"crc" is retired' in _scene_why({"type": "bits", "crc": crc})


@pytest.mark.parametrize("sync", ["0101", ""])
def test_a_scene_sync_is_refused_naming_frame(sync):
    why = _scene_why({"type": "bits", "sync": sync, "frame": _CARRIED})
    assert '"sync" is retired' in why and '"frame"' in why, why


@pytest.mark.parametrize("crc", ["crc16", "none"])
def test_a_python_crc_is_refused_naming_frame(crc):
    desc = FrameDesc()
    desc.add_field("payload", field_bits("1010"))
    desc.build()
    with pytest.raises(ValueError, match="crc is retired") as err:
        Composer([Segment(type="bits", frame=desc, crc=crc)]).compose()
    assert "frame" in str(err.value)
    with pytest.raises(ValueError) as err:
        Synth(type="bits", crc=crc).steps(8)
    assert "frame" in str(err.value)


def test_a_python_sync_is_refused_naming_frame():
    with pytest.raises(ValueError, match="sync is retired") as err:
        Composer([Segment(type="bits", sync=SYNC.tobytes())]).compose()
    assert "frame" in str(err.value)
    with pytest.raises(ValueError) as err:
        Synth(type="bits", sync=SYNC.tobytes()).steps(8)
    assert "frame" in str(err.value)

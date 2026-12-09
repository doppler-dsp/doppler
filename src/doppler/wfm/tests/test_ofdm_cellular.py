"""The ``ofdm`` source's lte and nr standards on every face.

``standard = "lte"`` or ``"nr"`` sends one radio frame of a
``doppler.cellular.Downlink`` per frame of a data source
(``docs/design/cellular.md``, section 6). The C side -- the seam a window
spills across, the resume, the keys, every range -- is
``native/tests/test_wfm_ofdm_bridge.c``. These tests pin:

- one source renders the same samples from Python keywords, its own JSON
  record and the CLI, and those samples are the Downlink's frame for the
  same bits (the identity, not a second implementation);
- each refusal is one sentence on the scene, a Synth, a Composer and the
  CLI;
- an unset option reads back what it resolved to, never ``auto``.
"""

from __future__ import annotations

import json
import subprocess

import numpy as np
import pytest

from doppler.cellular import Downlink
from doppler.wfm import Composer, Segment, Synth, cli, field_bits

#: The smallest carriers: LTE 1.4 MHz (6 RB, 1.92 MHz, 19,200-sample frames)
#: and NR 5 MHz (25 RB, 7.68 MHz, 76,800-sample frames).
CARRIERS = {
    "lte": ({"standard": "lte", "bandwidth": 1.4e6}, {"n_rb": 6}),
    "nr": ({"standard": "nr", "bandwidth": 5e6}, {"n_rb": 25}),
}


def _cli(args: list[str], tmp_path):
    out = tmp_path / "out.cf32"
    p = subprocess.run(
        [cli._runnable(), *args, "--output", str(out)],
        capture_output=True,
        text=True,
        timeout=120,
    )
    return p, out


def _flags(seg: dict) -> list[str]:
    """A scene segment's keys as wfmgen flags."""
    out: list[str] = []
    for k, v in seg.items():
        out += [
            f"--{k.replace('_', '-')}",
            repr(v) if isinstance(v, float) else str(v),
        ]
    return out


@pytest.mark.parametrize("name", CARRIERS)
def test_the_zero_config_source_is_the_downlinks_frame_on_every_face(
    name, tmp_path
):
    """Keywords == the JSON record == the CLI == Downlink.frame of PN15.

    Nothing but the standard and the bandwidth is given: fs, n_rb, the
    constellation (64-QAM) and the data (one radio frame of the PN15
    m-sequence) are the defaults.
    """
    src, dl = CARRIERS[name]
    d = Downlink(standard=src["standard"], **dl)
    want = d.frame(field_bits(f"pn:{d.data_bits}:15"))

    s = Synth(type="ofdm", snr=100.0, **src)
    assert s.fs == d.fs
    got = s.steps(d.frame_len)
    np.testing.assert_array_equal(got, want)
    # one frame of data, then silence
    assert not np.any(s.steps(64))

    seg = {"type": "ofdm", "snr": 100.0, **src}
    again = Composer.from_json(
        json.dumps({"version": 1, "segments": [seg]})
    ).compose()
    np.testing.assert_array_equal(again[: d.frame_len], want)

    p, out = _cli(_flags(seg), tmp_path)
    assert p.returncode == 0, p.stderr
    np.testing.assert_array_equal(
        np.fromfile(out, np.complex64)[: d.frame_len], want
    )
    # the control: another cell is another frame
    other = Synth(type="ofdm", snr=100.0, cell_id=1, **src).steps(d.frame_len)
    assert not np.array_equal(other, want)


def test_every_field_reaches_the_frame():
    """cell_id, control_symbols, qam256 and a window, given: the first
    frame is the Downlink's with the same arguments (its window rises from
    silence and its tail is the next frame's, which the C test pins)."""
    d = Downlink(
        standard="lte",
        n_rb=6,
        cell_id=7,
        constellation="qam256",
        control_symbols=3,
        window=4,
    )
    bits = field_bits(f"pn:{2 * d.data_bits}:15")
    s = Synth(
        type="ofdm",
        snr=100.0,
        standard="lte",
        bandwidth=1.4e6,
        cell_id=7,
        constellation="qam256",
        control_symbols=3,
        window=4,
        data=bits,
    )
    got = s.steps(d.frame_len)
    np.testing.assert_array_equal(got, d.frame(bits[: d.data_bits]))
    assert s.constellation == "qam256"
    # the control: the same bits at every default make another frame, so
    # the comparison above can fail if a field does not reach it
    plain = Synth(
        type="ofdm",
        snr=100.0,
        standard="lte",
        bandwidth=1.4e6,
        data=field_bits(
            f"pn:{2 * Downlink(standard='lte', n_rb=6).data_bits}:15"
        ),
    ).steps(d.frame_len)
    assert not np.array_equal(plain, got)


def test_an_unset_option_reads_what_it_resolved_to():
    s = Synth(type="ofdm", standard="nr")
    assert s.fs == 30.72e6  # n_fft 2048 at 106 RB, the default 20 MHz
    assert s.constellation == "qam64"
    assert s.window == 0
    # the control region resolved: NR's 1, LTE's 2
    assert s.control_symbols == 1
    assert Synth(type="ofdm", standard="lte").control_symbols == 2
    # no code, no MAC: what was given, auto
    assert s.code_rate == "auto"
    assert s.mac == "auto"
    # an 802.11 source still resolves its own (the control)
    w = Synth(type="ofdm")
    assert (w.constellation, w.code_rate, w.mac) == ("qam16", "3/4", "fcs")


_OK = {"type": "ofdm", "standard": "lte", "bandwidth": 1.4e6}

#: name -> (the scene segment, the words every face's sentence carries).
REFUSALS = {
    "wlan": ({**_OK, "wlan": 36}, "wlan is an 802.11 data rate"),
    "code-rate": ({**_OK, "code_rate": "3/4"}, "are 802.11's"),
    "scrambler-init": ({**_OK, "scrambler_init": 5}, "are 802.11's"),
    "mac": ({**_OK, "mac": "fcs"}, "are 802.11's"),
    "gap": ({**_OK, "gap": 10}, "are 802.11's"),
    "bpsk": ({**_OK, "constellation": "bpsk"}, "(bpsk is 802.11's)"),
    "lte-bandwidth": ({**_OK, "bandwidth": 2e6}, "for lte (TS 36.101"),
    "nr-at-3-mhz": (
        {**_OK, "standard": "nr", "bandwidth": 3e6},
        "cannot hold the SS/PBCH block",
    ),
    "cell-id": ({**_OK, "cell_id": 504}, "cell_id is 0 to 503 for lte"),
    # TS 36.211 V19.3.0 Table 6.7-1: 2 to 4 at 10 resource blocks or fewer
    # (1.4 MHz is 6), 1 to 3 above (3 MHz is 15)
    "control-symbols-at-6-rb": (
        {**_OK, "control_symbols": 1},
        "2 to 4 for lte at 10 resource blocks or fewer",
    ),
    "control-symbols-at-15-rb": (
        {**_OK, "bandwidth": 3e6, "control_symbols": 4},
        "control_symbols is 1 to 3",
    ),
    "data-len": ({**_OK, "data_len": 8}, "one radio frame of data_bits"),
    "fs": ({**_OK, "fs": 2e6}, "fs is n_fft * 15 kHz"),
    "window": ({**_OK, "window": 10}, "no longer than the shorter prefix"),
    "cell-at-802.11": (
        {"type": "ofdm", "cell_id": 1},
        "are an lte or nr carrier's",
    ),
    # qam256 alone, no code rate and no standard: its own sentence, not
    # "one rate" (the half-pair rule would otherwise speak first)
    "qam256-at-802.11": (
        {"type": "ofdm", "constellation": "qam256"},
        "(qam256 is lte's and nr's)",
    ),
    "control-at-802.11": (
        {"type": "ofdm", "control_symbols": 2},
        "are an lte or nr carrier's",
    ),
    "nr-cell-id": (
        {**_OK, "standard": "nr", "bandwidth": 5e6, "cell_id": 1008},
        "cell_id is 0 to 1007 for nr",
    ),
    "fs-not-128": (
        {**_OK, "fs": 130 * 15e3},
        "n_fft is a multiple of 128",
    ),
    # the cellular fields on another type, at that type's own defaults (a
    # tone's bandwidth is unset), so only the field itself is refused
    "standard-on-a-tone": (
        {"type": "tone", "standard": "lte"},
        "are fields of an ofdm source",
    ),
    "cell-id-on-a-tone": (
        {"type": "tone", "cell_id": 1},
        "are fields of an ofdm source",
    ),
    "control-on-a-tone": (
        {"type": "tone", "control_symbols": 2},
        "are fields of an ofdm source",
    ),
}


@pytest.mark.parametrize(
    ("seg", "words"), REFUSALS.values(), ids=REFUSALS.keys()
)
def test_every_face_refuses_with_one_sentence(seg, words, tmp_path):
    with pytest.raises(ValueError) as scene:
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    why = str(scene.value)
    assert words in why, why
    with pytest.raises(ValueError) as synth:
        Synth(**seg).steps(8)
    assert str(synth.value) == why
    with pytest.raises(ValueError) as comp:
        Composer([Segment(**seg)])
    assert str(comp.value) == why
    p, _ = _cli(_flags(seg), tmp_path)
    assert p.returncode == 2, p.stderr
    assert f"error: {why}" in p.stderr, p.stderr


def test_a_cellular_field_on_another_type_is_refused():
    with pytest.raises(ValueError, match="are fields of an ofdm source"):
        Synth(type="tone", standard="lte").steps(8)
    # the control: a tone with neither is a tone
    assert len(Synth(type="tone").steps(8)) == 8


def test_a_standard_set_after_a_constellation_builds():
    """A live ofdm Synth given a constellation fixes its code rate beside it
    (the 802.11 pair stays whole); set to lte, that half returns to auto,
    so the carrier builds with the constellation kept."""
    s = Synth(type="ofdm", snr=100.0, bandwidth=1.4e6)
    s.constellation = "qam16"
    # the control: the setter fixed the code rate, which lte refuses
    assert s.code_rate == "3/4"
    s.standard = "lte"
    assert s.code_rate == "auto"
    assert s.constellation == "qam16"
    d = Downlink(standard="lte", n_rb=6, constellation="qam16")
    got = s.steps(d.frame_len)
    np.testing.assert_array_equal(
        got, d.frame(field_bits(f"pn:{d.data_bits}:15"))
    )


@pytest.mark.parametrize("name", CARRIERS)
def test_a_written_record_replays_sample_for_sample(name, tmp_path):
    """wfmgen's --record of a zero-config carrier, fed back by --from-file,
    renders the same bytes; the record holds the resolved values (the
    control region among them), and an edit to one of them is read (the
    control)."""
    src, _ = CARRIERS[name]
    rec = tmp_path / "rec.json"
    p, first = _cli(
        [*_flags({"type": "ofdm", "snr": 100.0, **src}), "--record", str(rec)],
        tmp_path,
    )
    assert p.returncode == 0, p.stderr
    a = first.read_bytes()
    seg = json.loads(rec.read_text(encoding="utf-8"))["segments"][0]
    assert seg["control_symbols"] == (2 if name == "lte" else 1)
    p, again = _cli(["--from-file", str(rec)], tmp_path)
    assert p.returncode == 0, p.stderr
    assert again.read_bytes() == a
    # the control: another control region is another frame (and another
    # data_bits, so data_len returns to 0, which is that count)
    seg["control_symbols"] = 3
    seg["data_len"] = 0
    edited = tmp_path / "edited.json"
    doc = json.loads(rec.read_text(encoding="utf-8"))
    doc["segments"][0] = seg
    edited.write_text(json.dumps(doc), encoding="utf-8")
    p, other = _cli(["--from-file", str(edited)], tmp_path)
    assert p.returncode == 0, p.stderr
    assert other.read_bytes() != a


@pytest.mark.parametrize("name", CARRIERS)
def test_a_sigmf_capture_names_the_carrier_not_802_11(name, tmp_path):
    """A zero-config carrier's SigMF annotation holds its standard, its
    cell and its resolved control region, and none of 802.11's fields (a
    downlink has no code rate, MAC, scrambler or gap)."""
    src, _ = CARRIERS[name]
    out = tmp_path / "cap"
    p = subprocess.run(
        [
            cli._runnable(),
            *_flags({"type": "ofdm", "snr": 100.0, **src}),
            "--output",
            str(out),
            "--file-type",
            "sigmf",
        ],
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert p.returncode == 0, p.stderr
    meta = json.loads(
        (tmp_path / "cap.sigmf-meta").read_text(encoding="utf-8")
    )
    a = meta["annotations"][0]
    assert a["wfmgen:standard"] == name
    assert a["wfmgen:cell_id"] == 0
    assert a["wfmgen:control_symbols"] == (2 if name == "lte" else 1)
    for key in ("code_rate", "mac", "scrambler_init", "gap", "wlan"):
        assert f"wfmgen:{key}" not in a, key
    # the control: an 802.11 capture does carry them
    w = tmp_path / "w"
    p = subprocess.run(
        [
            cli._runnable(),
            "--type",
            "ofdm",
            "--output",
            str(w),
            "--file-type",
            "sigmf",
        ],
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert p.returncode == 0, p.stderr
    wa = json.loads((tmp_path / "w.sigmf-meta").read_text(encoding="utf-8"))[
        "annotations"
    ][0]
    assert "wfmgen:scrambler_init" in wa and "wfmgen:code_rate" in wa


def test_a_mac_header_beside_a_standard_is_refused_on_every_face(tmp_path):
    """A MAC header is a Field in a scene and on the CLI, and bits in
    Python, so each face gets its own spelling of the same header; each
    refuses it in the one sentence."""
    words = "are 802.11's"
    seg = {**_OK, "mac_header": "pn:192:15"}
    with pytest.raises(ValueError) as scene:
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    why = str(scene.value)
    assert words in why, why
    bits = {**_OK, "mac_header": field_bits("pn:192:15")}
    with pytest.raises(ValueError) as synth:
        Synth(**bits).steps(8)
    assert str(synth.value) == why
    with pytest.raises(ValueError) as comp:
        Composer([Segment(**bits)])
    assert str(comp.value) == why
    p, _ = _cli(_flags(seg), tmp_path)
    assert p.returncode == 2, p.stderr
    assert f"error: {why}" in p.stderr, p.stderr


def test_a_negative_control_region_is_refused():
    """-1 is out of range as the carrier reads it, and refused in the
    range's own sentence on every face that can carry a negative (the
    CLI's parser refuses the sign before the carrier sees it)."""
    seg = {**_OK, "control_symbols": -1}
    with pytest.raises(ValueError) as scene:
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    why = str(scene.value)
    assert "control_symbols is 1 to 3" in why, why
    with pytest.raises(ValueError) as synth:
        Synth(**seg).steps(8)
    assert str(synth.value) == why
    with pytest.raises(ValueError) as comp:
        Composer([Segment(**seg)])
    assert str(comp.value) == why


def test_code_rate_half_and_mac_none_read_as_not_given(tmp_path):
    """code_rate 1/2 and mac none are a zeroed C source's 0s, so beside lte
    they read as not given on every face: the carrier builds, its samples
    are the zero-config ones, and a record omits both. 3/4 and fcs are
    refused (REFUSALS' code-rate and mac rows)."""
    seg = {**_OK, "snr": 100.0, "code_rate": "1/2", "mac": "none"}
    plain = {**_OK, "snr": 100.0}
    d = Downlink(standard="lte", n_rb=6)
    want = Synth(**plain).steps(d.frame_len)
    np.testing.assert_array_equal(Synth(**seg).steps(d.frame_len), want)
    got = Composer([Segment(**seg)]).compose()
    np.testing.assert_array_equal(got[: d.frame_len], want)
    scene = Composer.from_json(
        json.dumps({"version": 1, "segments": [seg]})
    ).compose()
    np.testing.assert_array_equal(scene[: d.frame_len], want)
    rec = tmp_path / "rec.json"
    p, out = _cli([*_flags(seg), "--record", str(rec)], tmp_path)
    assert p.returncode == 0, p.stderr
    np.testing.assert_array_equal(
        np.fromfile(out, np.complex64)[: d.frame_len], want
    )
    written = json.loads(rec.read_text(encoding="utf-8"))["segments"][0]
    assert "code_rate" not in written, written
    assert "mac" not in written, written

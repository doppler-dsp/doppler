"""The ``ofdm`` source type on every face: the refusals, and one source.

``type = "ofdm"`` sends one 802.11 PPDU per frame of a data source (the
bridge is ``wfm_synth_bridge.c``, the design ``docs/design/wlan.md``, section
5).
Every face asks the one validator, ``dp_wfm_source_error`` and, for the
rules that need ``fs``, ``dp_wfm_ofdm_fs_error``, so a refusal is ONE
sentence on the JSON scene, the public ``Synth``, a ``Composer`` and the CLI.
The C side -- the render against ``wlan``, the keys, the range checks -- is
``native/tests/test_wfm_ofdm_bridge.c``.

These tests pin:

- each refusal reaches every face with the same words;
- at each of the eight rates, one source renders the same samples from
  Python keywords, its own JSON record and the CLI, and those samples are
  ``wlan``'s PPDU for the same octets (the identity, not a second
  implementation of it, so it holds nothing to the standard);
- leaving an option out is giving its default.
"""

from __future__ import annotations

import json
import subprocess
import zlib

import numpy as np
import pytest

from doppler.wfm import Composer, Segment, Synth, cli, field_bits
from doppler.wlan import Wlan

FS = 20e6
#: A fixed 100-octet payload, as the 800 bits of a PN Field (the CLI's
#: ``--data pn:800:15``), and the octets those bits are, first bit most
#: significant (the order a data file's bytes and a hex Field unpack in).
BITS = field_bits("pn:800:15")
OCTETS = np.packbits(BITS).ravel()

#: The data rates, read from the table (a pair with no row reads 0).
RATES_MBPS = sorted(
    {
        Wlan(constellation=c, code_rate=r).rate_mbps
        for c in ("bpsk", "qpsk", "qam16", "qam64")
        for r in ("r12", "r23", "r34", "r56")
    }
    - {0}
)

_OK = {
    "type": "ofdm",
    "fs": FS,
    "wlan": 36,
    "data": "pn:800:15",
    "data_len": 800,
}

#: name -> (the scene segment, the CLI flags beside --type ofdm, the words
#: every face's sentence carries).
REFUSALS = {
    "wlan-not-a-rate": (
        {**_OK, "wlan": 7},
        ["--wlan", "7"],
        "the data rate is one of 6, 9",
    ),
    "wlan-with-constellation": (
        {**_OK, "constellation": "qam16"},
        ["--constellation", "qam16"],
        "is a spelling of constellation and code_rate",
    ),
    "wlan-with-code-rate": (
        {**_OK, "code_rate": "3/4"},
        ["--code-rate", "3/4"],
        "is a spelling of constellation and code_rate",
    ),
    "wlan-with-a-whole-pair": (
        {**_OK, "constellation": "qam16", "code_rate": "3/4"},
        ["--constellation", "qam16", "--code-rate", "3/4"],
        "is a spelling of constellation and code_rate",
    ),
    "constellation-alone": (
        {
            **{k: v for k, v in _OK.items() if k != "wlan"},
            "constellation": "qam16",
        },
        ["--constellation", "qam16"],
        "are one rate: give both, or neither",
    ),
    "code-rate-alone": (
        {**{k: v for k, v in _OK.items() if k != "wlan"}, "code_rate": "1/2"},
        ["--code-rate", "1/2"],
        "are one rate: give both, or neither",
    ),
    "wlan-with-another-bandwidth": (
        {**_OK, "bandwidth": 10e6},
        ["--bandwidth", "10e6"],
        "wlan is the data rate at 20 MHz",
    ),
    "pair-without-a-rate-row": (
        {
            **{k: v for k, v in _OK.items() if k != "wlan"},
            "constellation": "bpsk",
            "code_rate": "2/3",
        },
        ["--constellation", "bpsk", "--code-rate", "2/3"],
        "no SIGNAL RATE bits",
    ),
    "esno": (
        {**_OK, "snr_mode": "esno"},
        ["--snr-mode", "esno"],
        "snr_mode ebno and esno",
    ),
    "ebno": (
        {**_OK, "snr_mode": "ebno"},
        ["--snr-mode", "ebno"],
        "snr_mode ebno and esno",
    ),
    "fs-not-a-multiple": (
        {**_OK, "fs": 30e6},
        ["--fs", "30e6"],
        "fs must be an integer multiple",
    ),
    "window-too-long": (
        {**_OK, "window": 81},
        ["--window", "81"],
        "window is 0 to 80 times",
    ),
    "scrambler-out-of-range": (
        {**_OK, "scrambler_init": 128},
        ["--scrambler-init", "128"],
        "scrambler_init is the 7-bit",
    ),
    "mac-data": (
        {**_OK, "mac": "data"},
        ["--mac", "data"],
        "mac data needs a mac_header",
    ),
    "header-too-short": (
        {**_OK, "wlan": 36, "mac": "data", "mac_header": "0x" + "00" * 20},
        ["--mac", "data", "--mac-header", "0x" + "00" * 20],
        "mac_header is a data frame's header",
    ),
    "header-not-whole-octets": (
        {**_OK, "mac": "data", "mac_header": "10101"},
        ["--mac", "data", "--mac-header", "10101"],
        "mac_header is whole octets",
    ),
    "header-with-mac-none": (
        {**_OK, "mac_header": "0x" + "00" * 24},
        ["--mac-header", "0x" + "00" * 24],
        "mac_header is the MAC header",
    ),
    "header-with-mac-fcs": (
        {**_OK, "mac": "fcs", "mac_header": "0x" + "00" * 24},
        ["--mac", "fcs", "--mac-header", "0x" + "00" * 24],
        "mac_header is the MAC header",
    ),
    "data-len-not-octets": (
        {**_OK, "data_len": 12},
        ["--data-len", "12"],
        "data_len must be a multiple of 8",
    ),
}


def _kwargs(seg: dict) -> dict:
    """A scene segment as Python keywords: the data Field becomes bits."""
    return {
        k: field_bits(v) if k in ("data", "mac_header") else v
        for k, v in seg.items()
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


@pytest.mark.parametrize(
    ("seg", "flags", "words"), REFUSALS.values(), ids=REFUSALS.keys()
)
def test_every_face_refuses_with_one_sentence(seg, flags, words, tmp_path):
    with pytest.raises(ValueError) as scene:
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    why = str(scene.value)
    assert words in why, why

    kw = _kwargs(seg)
    with pytest.raises(ValueError) as synth:
        Synth(**kw).steps(8)
    assert str(synth.value) == why
    with pytest.raises(ValueError) as comp:
        Composer([Segment(**kw)])
    assert str(comp.value) == why

    # The CLI: the accepted source's flags, less any the row gives itself.
    given = {f for f in flags if f.startswith("--")}
    base = ["--type", "ofdm", "--fs", repr(seg["fs"])]
    if "--wlan" not in given and "wlan" in seg:
        base += ["--wlan", str(seg["wlan"])]
    base += ["--data", "pn:800:15"]
    if "--data-len" not in given:
        base += ["--data-len", "800"]
    p, _ = _cli([*base, *flags], tmp_path)
    assert p.returncode == 2, p.stderr
    assert f"error: {why}" in p.stderr, p.stderr


def test_an_ofdm_field_on_another_type_is_refused_on_every_face(tmp_path):
    seg = {"type": "bpsk", "fs": FS, "num_samples": 64, "window": 4}
    with pytest.raises(ValueError) as scene:
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    why = str(scene.value)
    assert "are fields of an ofdm source" in why, why
    with pytest.raises(ValueError) as synth:
        Synth(type="bpsk", fs=FS, window=4).steps(8)
    assert str(synth.value) == why
    p, _ = _cli(["--type", "bpsk", "--count", "64", "--window", "4"], tmp_path)
    assert p.returncode == 2, p.stderr
    assert f"error: {why}" in p.stderr, p.stderr


def test_the_engine_face_does_not_offer_the_type():
    """A bare engine has no renderer: it would play silence, no error."""
    from doppler.wfm import _SynthEngine

    with pytest.raises(ValueError, match="type must be one of"):
        _SynthEngine(type="ofdm", fs=FS)


def _ppdu_from_wlan(mbps: int) -> np.ndarray:
    """What ``wlan`` builds from the same octets, by its own Python face:
    the source's default MAC appends the FCS, so its PSDU is ``mpdu``'s."""
    w = Wlan(mbps=mbps)
    return w.ppdu(w.mpdu(OCTETS), 93)


@pytest.mark.parametrize("mbps", RATES_MBPS)
def test_one_source_on_every_face(mbps, tmp_path):
    """Keywords == the JSON record == the CLI, and all are wlan's PPDU.

    This is the library against itself at each rate: every face reaches one
    renderer, so it holds the faces together and nothing to the standard.
    """
    assert len(RATES_MBPS) == 8
    want = _ppdu_from_wlan(mbps)
    seg = {**_OK, "wlan": mbps, "scrambler_init": 93}
    kw = _kwargs(seg)
    got = Synth(**kw).steps(len(want))
    np.testing.assert_allclose(got, want, atol=1e-5)
    # the source renders no more than the one PPDU its data holds
    assert not np.any(Synth(**kw).steps(len(want) + 40)[len(want) :])
    # the control: another rate's PPDU isn't this one, in their first samples
    # after the preamble, where each has its SIGNAL and first Data symbol
    other = _ppdu_from_wlan(54 if mbps != 54 else 6)
    assert not np.allclose(got[320:480], other[320:480], atol=1e-3)

    again = Composer.from_json(
        json.dumps({"version": 1, "segments": [seg]})
    ).compose()
    np.testing.assert_array_equal(again, got)

    p, out = _cli(
        [
            "--type",
            "ofdm",
            "--fs",
            "20e6",
            "--wlan",
            str(mbps),
            "--scrambler-init",
            "93",
            "--data",
            "pn:800:15",
            "--data-len",
            "800",
        ],
        tmp_path,
    )
    assert p.returncode == 0, p.stderr
    np.testing.assert_array_equal(np.fromfile(out, np.complex64), got)


@pytest.mark.parametrize(
    "flags",
    [["--sync", "1011"], ["--crc", "crc16"], ["--acq-code", "0x9"]],
    ids=["sync", "crc", "acq-code"],
)
def test_the_frame_flags_are_refused_for_ofdm(flags, tmp_path):
    """The PHY builds its own fields: a preamble, a sync word or a CRC from
    flags would frame a waveform that carries no bit stream."""
    p, _ = _cli(
        [
            "--type",
            "ofdm",
            "--fs",
            "20e6",
            "--wlan",
            "36",
            "--data",
            "pn:800:15",
            "--data-len",
            "800",
            *flags,
        ],
        tmp_path,
    )
    assert p.returncode == 2, p.stderr
    assert "ofdm renders finished samples" in p.stderr, p.stderr


#: A 24-octet data frame header: Frame Control, Duration, three addresses,
#: Sequence Control.
HEADER = bytes.fromhex("08020000ffffffffffff0200000000010200000000020000")


def test_mac_data_is_header_body_and_fcs_on_every_face(tmp_path):
    """mac data sends the PPDU of header + the frame's octets + the FCS,
    the FCS computed here (zlib's CRC-32, least significant octet first), not
    by the code under test, and the three faces agree."""
    body = bytes(OCTETS)
    psdu = HEADER + body
    psdu += zlib.crc32(psdu).to_bytes(4, "little")
    want = Wlan(constellation="qam16", code_rate="r34").ppdu(
        np.frombuffer(psdu, np.uint8), 93
    )
    seg = {
        **_OK,
        "scrambler_init": 93,
        "mac": "data",
        "mac_header": "0x" + HEADER.hex(),
    }
    kw = _kwargs(seg)
    got = Synth(**kw).steps(len(want))
    np.testing.assert_allclose(got, want, atol=1e-5)
    again = Composer.from_json(
        json.dumps({"version": 1, "segments": [seg]})
    ).compose()
    np.testing.assert_array_equal(again, got)
    p, out = _cli(
        [
            "--type",
            "ofdm",
            "--fs",
            "20e6",
            "--wlan",
            "36",
            "--scrambler-init",
            "93",
            "--mac",
            "data",
            "--mac-header",
            "0x" + HEADER.hex(),
            "--data",
            "pn:800:15",
            "--data-len",
            "800",
        ],
        tmp_path,
    )
    assert p.returncode == 0, p.stderr
    np.testing.assert_array_equal(np.fromfile(out, np.complex64), got)


@pytest.mark.parametrize("bandwidth", [20e6, 10e6, 5e6])
@pytest.mark.parametrize("mbps", RATES_MBPS)
def test_each_clock_has_its_own_rate_and_duration(mbps, bandwidth, tmp_path):
    """With no ``fs``, every face plays at the bandwidth, for the right time.

    The 10 MHz times (32 us of preamble, 8 us of SIGNAL, 8 us a symbol) are
    printed in ETSI EN 302 663 V1.3.1, table C.2, whose annex describes IEEE
    802.11-2016, so it isn't independent of it; 20 and 5 MHz are those
    scaled by the clock. The samples are the same at each clock, so they
    can't show a wrong one. The control is the next clock's time.
    """
    w = Wlan(mbps=mbps)
    by_pair = {
        Wlan(constellation=c, code_rate=r).rate_mbps: (c, r)
        for c in ("bpsk", "qpsk", "qam16", "qam64")
        for r in ("r12", "r23", "r34")
    }
    constellation, code = by_pair[mbps]
    seg = {
        "type": "ofdm",
        "constellation": constellation,
        "code_rate": f"{code[1]}/{code[2]}",
        "bandwidth": bandwidth,
        "window": 0,
        "mac": "none",
        "data": "pn:800:15",
        "data_len": 800,
    }
    microseconds = (32 + 8 + 8 * w.n_sym(100)) * 10e6 / bandwidth
    assert Synth(**_kwargs(seg)).fs == bandwidth
    scene = json.dumps({"version": 1, "segments": [seg]})
    composed = Composer.from_json(scene).compose()

    record = tmp_path / "record.json"
    flags = ["--record", str(record)]
    for k, v in seg.items():
        flags += ["--" + k.replace("_", "-"), str(v)]
    p, out = _cli(flags, tmp_path)
    assert p.returncode == 0, p.stderr
    fs = json.loads(record.read_text(encoding="utf-8"))["segments"][0]["fs"]
    assert fs == bandwidth
    wrong = {20e6: 10e6, 10e6: 5e6, 5e6: 20e6}[bandwidth]
    for x in (composed, np.fromfile(out, np.complex64)):
        assert len(x) / fs * 1e6 == pytest.approx(microseconds)
        assert len(x) / wrong * 1e6 != pytest.approx(microseconds)


#: option -> (what a bare ofdm source has, another value, what both need).
#: With one, the source's other options stay at their defaults.
_DEFAULTS = {
    "wlan": (36, 54, {}),
    "mac": ("fcs", "none", {}),
    "data": ("pn:768:15", "pn:768:14", {"data_len": 768}),
    "fs": (20e6, 40e6, {}),
    "bandwidth": (20e6, 10e6, {"fs": 20e6}),
    "window": (2, 0, {}),
    # two PPDUs: after the last one, a gap is the silence that follows anyway
    "gap": (0, 7, {"data": "pn:1536:15", "data_len": 768}),
    "scrambler_init": (0, 93, {}),
}


def _faces(given: dict, tmp_path) -> list[np.ndarray]:
    """An ofdm source with only ``given`` set, from keywords, JSON and the
    command line, in that order."""
    seg = {"type": "ofdm", **given}
    flags = []
    for k, v in seg.items():
        flags += ["--" + k.replace("_", "-"), str(v)]
    p, out = _cli(flags, tmp_path)
    assert p.returncode == 0, p.stderr
    scene = json.dumps({"version": 1, "segments": [seg]})
    composed = Composer.from_json(scene).compose()
    return [
        Synth(**_kwargs(seg)).steps(len(composed)),
        composed,
        np.fromfile(out, np.complex64),
    ]


@pytest.mark.parametrize("option", _DEFAULTS)
def test_each_default_is_the_same_source_given_explicitly(option, tmp_path):
    """Leaving an option out is giving its default, on every face.

    The library against itself. The control is the same comparison with
    another value of that one option, which is another signal.
    """
    default, other, also = _DEFAULTS[option]

    def faces(given: dict) -> list[np.ndarray]:
        return _faces({"seed": 5, **given}, tmp_path)

    bare = faces(also)
    given = faces({**also, option: default})
    changed = faces({**also, option: other})
    for left_out, explicit, control in zip(bare, given, changed):
        assert len(left_out) >= 480  # the first Data symbol is in it
        np.testing.assert_array_equal(left_out, explicit)
        assert not np.array_equal(left_out, control)


#: each rate's pair, read from the table, in the source's spelling
_PAIRS = {
    w.rate_mbps: (c, f"{r[1]}/{r[2]}")
    for c in ("bpsk", "qpsk", "qam16", "qam64")
    for r in ("r12", "r23", "r34", "r56")
    if (w := Wlan(constellation=c, code_rate=r)).rate_mbps
}


@pytest.mark.parametrize("mbps", RATES_MBPS)
def test_a_preset_is_its_pair_and_every_default(mbps, tmp_path):
    """``--wlan N`` is its pair, and its pair with every default given, on
    every face, and through a record and a live ``wlan``.

    The library against itself. ``test_wfm_ofdm_bridge.c`` compares each
    preset's samples with a reference that isn't the library's. The controls
    are the other rates, none of which is this preset.
    """
    constellation, code_rate = _PAIRS[mbps]
    pair = {"constellation": constellation, "code_rate": code_rate}
    every = {
        **pair,
        "mac": "fcs",
        "data": "pn:768:15",
        "data_len": 768,
        "scrambler_init": 0,
        "seed": 0,
        "bandwidth": 20e6,
        "fs": 20e6,
        "window": 2,
        "gap": 0,
    }
    preset = _faces({"wlan": mbps}, tmp_path)
    same = [_faces(pair, tmp_path), _faces(every, tmp_path)]
    if mbps == 36:
        same.append(_faces({}, tmp_path))  # the bare source
        same.append(_faces({"fs": FS}, tmp_path))
    for faces in [preset, *same]:
        for got in faces:
            np.testing.assert_array_equal(got, preset[0])
    for other in RATES_MBPS:
        if other != mbps:
            control = Synth(type="ofdm", wlan=other).steps(len(preset[0]))
            assert not np.array_equal(control, preset[0])

    # a record holds the preset, and composes to the same samples
    made = Composer([Segment(type="ofdm", wlan=mbps)])
    record = made.to_json()
    assert json.loads(record)["segments"][0]["wlan"] == mbps
    np.testing.assert_array_equal(
        Composer.from_json(record).compose(), preset[0]
    )
    # and a live wlan is the preset, read back as its pair
    live = Synth(type="ofdm")
    live.wlan = mbps
    assert (live.constellation, live.code_rate) == (constellation, code_rate)
    np.testing.assert_array_equal(live.steps(len(preset[0])), preset[0])


@pytest.mark.parametrize("bandwidth", [10e6, 5e6])
@pytest.mark.parametrize("mbps", RATES_MBPS)
def test_a_preset_is_refused_off_20_mhz(mbps, bandwidth, tmp_path):
    """A preset names a rate at 20 MHz, so every face refuses it at 10 and 5
    MHz. The control is its pair there, which every face accepts."""
    seg = {"type": "ofdm", "wlan": mbps, "bandwidth": bandwidth}
    words = "wlan is the data rate at 20 MHz"
    with pytest.raises(ValueError, match=words):
        Synth(**seg).steps(8)
    with pytest.raises(ValueError, match=words):
        Composer([Segment(**seg)])
    with pytest.raises(ValueError, match=words):
        Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    flags = ["--type", "ofdm", "--wlan", str(mbps)]
    p, _ = _cli([*flags, "--bandwidth", str(bandwidth)], tmp_path)
    assert p.returncode == 2 and words in p.stderr, p.stderr
    constellation, code_rate = _PAIRS[mbps]
    for x in _faces(
        {
            "constellation": constellation,
            "code_rate": code_rate,
            "bandwidth": bandwidth,
        },
        tmp_path,
    ):
        assert np.any(x)


# --- the default window (#3190) -------------------------------------------
#
# A source nobody gave a window renders with the 100 ns default,
# ``2 * fs / bandwidth`` samples, as ``Wlan``'s default is at the
# same oversampling. ``window=0`` is the rectangular window, asked for. A
# scene or a record holds the count the source rendered with, never the
# absence, so it renders the same samples under any later default.

_RATES = [(20e6, 1), (40e6, 2), (80e6, 4)]


def _wlan(m: int, **kw) -> Wlan:
    return Wlan(constellation="qam16", code_rate="r34", oversample=m, **kw)


@pytest.mark.parametrize("m", [1, 2, 4, 8])
@pytest.mark.parametrize("mbps", RATES_MBPS)
def test_every_face_is_wlans_ppdu_at_each_oversampling(mbps, m, tmp_path):
    """Keywords, JSON and the CLI == ``Wlan.ppdu``, exactly, with the default
    window.

    The validation report's constellation error is measured on C's PPDU. It
    is read as another face's only where this holds. It is the library
    against itself, so it holds nothing to the standard. The control is
    another rate's PPDU.
    """

    def ppdu(rate: int) -> np.ndarray:
        w = Wlan(mbps=rate, oversample=m)
        return w.ppdu(w.mpdu(OCTETS), 93)

    want = ppdu(mbps)
    other = ppdu(54 if mbps != 54 else 6)
    given = {
        "fs": m * FS,
        "wlan": mbps,
        "scrambler_init": 93,
        "data": "pn:800:15",
        "data_len": 800,
    }
    for got in _faces(given, tmp_path):
        np.testing.assert_array_equal(got[: len(want)], want)
        assert not np.any(got[len(want) :])
        assert not np.array_equal(
            got[320 * m : 480 * m], other[320 * m : 480 * m]
        )


@pytest.mark.parametrize(("fs", "m"), _RATES)
def test_the_default_window_is_the_standards_100_ns(fs, m):
    """Unset is wlan's own default; ``window=0`` is wlan's rectangular PPDU."""
    seg = {**_OK, "fs": fs, "scrambler_init": 93, "mac": "none"}
    want = _wlan(m).ppdu(OCTETS, 93)
    rect = _wlan(m, window=0).ppdu(OCTETS, 93)
    assert len(want) == len(rect) + 2 * m  # the window is 2 M samples
    got = Synth(**_kwargs(seg)).steps(len(want))
    np.testing.assert_allclose(got, want, atol=1e-5)
    # the control: the rectangular PPDU is not the default one
    assert not np.allclose(got[: len(rect)], rect, atol=1e-3)
    zero = Synth(**_kwargs({**seg, "window": 0})).steps(len(rect))
    np.testing.assert_allclose(zero, rect, atol=1e-5)


@pytest.mark.parametrize(("fs", "m"), _RATES)
def test_a_scene_and_a_sigmf_hold_the_window_the_source_rendered_with(fs, m):
    """The record carries ``2 M``, never the absence; an explicit 0 is kept."""
    seg = {**_OK, "fs": fs, "scrambler_init": 93}
    for window, held in ((None, 2 * m), (0, 0), (3, 3)):
        kw = _kwargs(seg if window is None else {**seg, "window": window})
        c = Composer([Segment(**kw)])
        rec = json.loads(c.to_json())["segments"][0]
        assert rec["window"] == held, (window, rec)
        ann = json.loads(c.to_sigmf(fs=fs))["annotations"][0]
        assert ann["wfmgen:window"] == held
        # the record renders the samples the source rendered
        np.testing.assert_array_equal(
            Composer.from_json(c.to_json()).compose(), c.compose()
        )


@pytest.mark.parametrize(("fs", "m"), _RATES)
def test_a_scene_without_the_key_takes_the_default_at_load(fs, m):
    """A hand-written scene with no ``window`` is the unset one."""
    seg = {**_OK, "fs": fs, "scrambler_init": 93}
    bare = Composer.from_json(json.dumps({"version": 1, "segments": [seg]}))
    held = Composer.from_json(
        json.dumps({"version": 1, "segments": [{**seg, "window": 2 * m}]})
    )
    default = bare.compose()  # a finite source: one compose() per scene
    np.testing.assert_array_equal(default, held.compose())
    zero = Composer.from_json(
        json.dumps({"version": 1, "segments": [{**seg, "window": 0}]})
    )
    assert len(zero.compose()) == len(default) - 2 * m


def test_the_cli_default_window_is_the_standards_and_0_is_rectangular(
    tmp_path,
):
    base = [
        "--type", "ofdm", "--fs", "40e6", "--wlan", "36",
        "--scrambler-init", "93", "--data", "pn:800:15", "--data-len", "800",
    ]  # fmt: skip
    p, out = _cli(base, tmp_path)
    assert p.returncode == 0, p.stderr
    default = np.fromfile(out, np.complex64)
    p, out = _cli([*base, "--window", "4"], tmp_path)
    assert p.returncode == 0, p.stderr
    np.testing.assert_array_equal(np.fromfile(out, np.complex64), default)
    p, out = _cli([*base, "--window", "0"], tmp_path)
    assert p.returncode == 0, p.stderr
    rect = np.fromfile(out, np.complex64)
    assert len(rect) == len(default) - 4  # 2 M samples at M = 2
    assert not np.allclose(rect, default[: len(rect)], atol=1e-3)
    # a record of the default run carries the count the source rendered with
    rec = tmp_path / "rec.json"
    p, _ = _cli([*base, "--record", str(rec)], tmp_path)
    assert p.returncode == 0, p.stderr
    assert (
        json.loads(rec.read_text(encoding="utf-8"))["segments"][0]["window"]
        == 4
    )


def test_the_range_sentence_is_for_a_count_and_the_unset_window_is_none():
    """81 M is refused as the range says, without the sentinel in the words;
    the unset window is accepted."""
    with pytest.raises(ValueError, match="window is 0 to 80 times") as e:
        Synth(**_kwargs({**_OK, "window": 81})).steps(8)
    assert "1844" not in str(e.value), "the sentence quotes the sentinel"
    Synth(**_kwargs(_OK)).steps(8)  # unset: accepted at M = 1


def test_a_sigmf_holds_each_segments_own_window_not_the_files():
    """The annotation resolves against the segment's rate: a mixed-rate scene
    (file rate unstated, so 0) and a file rate that differs from the segment's
    both write the count each source rendered with."""
    segs = [
        Segment(**_kwargs({**_OK, "fs": fs, "scrambler_init": 93}))
        for fs in (20e6, 40e6)
    ]
    c = Composer(segs)
    held = [
        a["wfmgen:window"] for a in json.loads(c.to_sigmf())["annotations"]
    ]
    assert held == [2, 4], held
    one = Composer([segs[0]])
    for file_rate in (40e6, 30e6):
        ann = json.loads(one.to_sigmf(fs=file_rate))["annotations"][0]
        assert ann["wfmgen:window"] == 2, (file_rate, ann)


@pytest.mark.parametrize("junk", ["null", '"4"', "true", "[4]"])
def test_a_window_that_is_no_number_is_the_default(junk):
    """As every other count row: a key that is no number is its default."""
    text = json.dumps({**_OK, "scrambler_init": 93})[:-1]
    text += f', "window": {junk}}}'
    held = json.dumps({**_OK, "scrambler_init": 93, "window": 2})
    a = Composer.from_json('{"version": 1, "segments": [' + text + "]}")
    b = Composer.from_json('{"version": 1, "segments": [' + held + "]}")
    np.testing.assert_array_equal(a.compose(), b.compose())


def test_the_help_does_not_print_the_sentinel(tmp_path):
    p = subprocess.run(
        [cli._runnable(), "--help"],
        capture_output=True,
        text=True,
        timeout=60,
    )
    assert p.returncode == 0, p.stderr
    assert "--window" in p.stdout
    assert "DP_WFM_WINDOW_UNSET" not in p.stdout


UNSET = 2**64 - 1  # DP_WFM_WINDOW_UNSET, what the resolver returns


@pytest.mark.parametrize("m", [1, 2, 4])
def test_an_unset_window_reads_the_count_the_source_renders_with(m):
    """``Synth.window`` goes through ``dp_wfm_source_window`` at the
    source's ``fs``: 2 * M, the count the samples use."""
    syn = Synth(**_kwargs({**_OK, "fs": m * 20e6}))
    assert syn.window == 2 * m


def test_a_window_reads_what_was_given_and_follows_fs():
    """An explicit 0 and an explicit count read as given; an unset one
    re-resolves when ``fs`` is set to another rate, and reads the
    unset constant at an ``fs`` with no oversampling."""
    assert Synth(**_kwargs({**_OK, "window": 0})).window == 0
    assert Synth(**_kwargs({**_OK, "window": 6})).window == 6
    syn = Synth(**_kwargs(_OK))
    assert syn.window == 2
    syn.fs = 80e6
    assert syn.window == 8
    syn.fs = 30e6  # 1.5 times the bandwidth: no oversampling
    assert syn.window == UNSET
    syn.window = 6  # a setter round trip stores what it was given
    syn.fs = 40e6
    assert syn.window == 6


def test_a_record_still_holds_the_resolved_count_the_getter_reads():
    """Only the Python read moved: ``to_json`` writes the resolved count
    for an unset window and the given one for an explicit one."""
    c = Composer([Segment(**_kwargs(_OK))])
    assert json.loads(c.to_json())["segments"][0]["window"] == 2
    c = Composer([Segment(**_kwargs({**_OK, "window": 0}))])
    assert json.loads(c.to_json())["segments"][0]["window"] == 0


@pytest.mark.parametrize("fs", [20e6, 40e6, 1e6, 30e6])
def test_a_non_ofdm_source_reads_no_window(fs):
    """Declared: a source that is not ofdm renders with no window, so its
    unset ``window`` reads 0 at any rate."""
    assert Synth(type="tone", fs=fs).window == 0


@pytest.mark.parametrize("m", [1, 2, 4])
def test_a_segments_window_reads_what_a_synth_reads(m):
    """A Segment's flat ``window`` resolves at the segment's ``fs``
    (just-makeit#2717): 2 * M, the count the samples use."""
    assert Segment(**_kwargs({**_OK, "fs": m * 20e6})).window == 2 * m


def test_a_segments_window_reads_what_was_given_and_follows_fs():
    assert Segment(**_kwargs({**_OK, "window": 0})).window == 0
    assert Segment(**_kwargs({**_OK, "window": 6})).window == 6
    seg = Segment(**_kwargs(_OK))
    assert seg.window == 2
    seg.fs = 80e6
    assert seg.window == 8
    seg.fs = 30e6  # 1.5 times the bandwidth: no oversampling
    assert seg.window == UNSET


def test_a_segments_tone_reads_no_window():
    assert Segment(type="tone", fs=40e6).window == 0

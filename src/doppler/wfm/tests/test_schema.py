"""Validate that every ``wfmgen --record`` output conforms to the canonical
wfmgen JSON Schema (``docs/schema/wfmgen.schema.json``).

Two complementary coverage strategies:

* **Live invocations** — run the real C binary with a distinct flag
  combination, capture ``--record`` JSON, and assert it validates.  Catches
  drift between the schema and what the serialiser actually emits across every
  waveform type, SNR mode, pulse shape, and LFSR convention.

* **Static instances** — hand-crafted JSON objects that exercise schema paths
  not reachable from a single terminating invocation (``repeat``/``continuous``
  flags, ``sum`` segments, the ``continuous`` top-level key, deliberate
  invalids).  Confirms the schema accepts or rejects these correctly.
"""

from __future__ import annotations

import json
import os
import subprocess
from typing import TYPE_CHECKING, Any

import pytest

from doppler.tests._repo import repo_root
from doppler.wfm import cli

if TYPE_CHECKING:
    from pathlib import Path

# ---------------------------------------------------------------------------
# Schema fixture
# ---------------------------------------------------------------------------

_SCHEMA_PATH = repo_root(__file__) / "docs/schema/wfmgen.schema.json"


@pytest.fixture(scope="module")
def validator():
    from jsonschema import Draft202012Validator

    return Draft202012Validator(
        json.loads(_SCHEMA_PATH.read_text(encoding="utf-8"))
    )


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _bin() -> str:
    return cli._runnable()


def _record(tmp_path: Path, *flags: str) -> dict[str, Any]:
    """Run wfmgen with *flags* + ``--output os.devnull --record FILE``."""
    rec = tmp_path / "record.json"
    p = subprocess.run(
        [_bin(), *flags, "--output", os.devnull, "--record", str(rec)],
        capture_output=True,
    )
    assert p.returncode == 0, p.stderr.decode()
    return json.loads(rec.read_text(encoding="utf-8"))


# ---------------------------------------------------------------------------
# Live-invocation cases
# One row per flag combination that produces a finite, terminating run.
# repeat/continuous are excluded here — they loop forever; covered statically.
# ---------------------------------------------------------------------------

_LIVE_CASES: list[tuple[str, list[str]]] = [
    # ── tone variants ───────────────────────────────────────────────────────
    ("tone_basic", ["--type", "tone", "--count", "64"]),
    (
        "tone_freq_fs",
        ["--type", "tone", "--freq", "1e5", "--fs", "1e6", "--count", "64"],
    ),
    ("tone_headroom", ["--type", "tone", "--count", "64", "--headroom", "6"]),
    ("tone_level", ["--type", "tone", "--count", "64", "--level", "-6"]),
    ("tone_snr", ["--type", "tone", "--snr", "20", "--count", "64"]),
    # ── clock Doppler: scalar, ranged, and the lifetime ─────────────────────
    (
        "doppler_scalar",
        [
            "--type",
            "tone",
            "--count",
            "64",
            "--doppler",
            "25",
            "--doppler-rate",
            "4",
            "--carrier-hz",
            "2.4e9",
        ],
    ),
    (
        "doppler_ranged_persist",
        [
            "--type",
            "tone",
            "--count",
            "64",
            "--repeats",
            "2",
            "--doppler",
            "2:9",
            "--doppler-rate",
            "0.1:0.5",
            "--carrier-hz",
            "1.5e9",
            "--doppler-lifetime",
            "persist",
        ],
    ),
    # carrier_hz on its own: no channel is built, but the key is still
    # emitted, so `additionalProperties: false` has to know about it.
    (
        "carrier_hz_alone",
        ["--type", "tone", "--count", "64", "--carrier-hz", "2.4e9"],
    ),
    # ── noise ───────────────────────────────────────────────────────────────
    ("noise_basic", ["--type", "noise", "--count", "64"]),
    (
        "noise_snr_fs",
        [
            "--type",
            "noise",
            "--snr",
            "10",
            "--snr-mode",
            "fs",
            "--count",
            "64",
        ],
    ),
    # ── PN sequence ─────────────────────────────────────────────────────────
    ("pn_basic", ["--type", "pn", "--count", "64"]),
    (
        "pn_fibonacci",
        [
            "--type",
            "pn",
            "--lfsr",
            "fibonacci",
            "--pn-length",
            "10",
            "--count",
            "64",
        ],
    ),
    # ── BPSK ────────────────────────────────────────────────────────────────
    ("bpsk_rect", ["--type", "bpsk", "--sps", "4", "--count", "64"]),
    (
        "bpsk_rrc",
        [
            "--type",
            "bpsk",
            "--sps",
            "4",
            "--pulse",
            "rrc",
            "--rrc-beta",
            "0.35",
            "--rrc-span",
            "8",
            "--count",
            "64",
        ],
    ),
    (
        "bpsk_ebno",
        [
            "--type",
            "bpsk",
            "--sps",
            "4",
            "--snr",
            "10",
            "--snr-mode",
            "ebno",
            "--count",
            "64",
        ],
    ),
    # ── QPSK ────────────────────────────────────────────────────────────────
    ("qpsk_rect", ["--type", "qpsk", "--sps", "4", "--count", "64"]),
    (
        "qpsk_esno",
        [
            "--type",
            "qpsk",
            "--sps",
            "4",
            "--snr",
            "12",
            "--snr-mode",
            "esno",
            "--count",
            "64",
        ],
    ),
    # ── chirp ───────────────────────────────────────────────────────────────
    (
        "chirp",
        [
            "--type",
            "chirp",
            "--freq",
            "0",
            "--f-end",
            "4e5",
            "--fs",
            "1e6",
            "--count",
            "64",
        ],
    ),
    # ── bits ────────────────────────────────────────────────────────────────
    (
        "bits_bpsk",
        [
            "--type",
            "bits",
            "--data",
            "10110010",
            "--modulation",
            "bpsk",
            "--sps",
            "4",
        ],
    ),
    (
        "bits_qpsk_rrc",
        [
            "--type",
            "bits",
            "--data",
            "10110010",
            "--modulation",
            "qpsk",
            "--sps",
            "4",
            "--pulse",
            "rrc",
            "--rrc-beta",
            "0.35",
            "--rrc-span",
            "8",
        ],
    ),
    (
        "bits_none",
        [
            "--type",
            "bits",
            "--data",
            "10110010",
            "--modulation",
            "none",
            "--sps",
            "4",
        ],
    ),
    # ── dsss ────────────────────────────────────────────────────────────────
    (
        "dsss_burst",
        [
            "--type",
            "dsss",
            "--acq-code",
            "10110010*3",
            "--data-code",
            "0110",
            "--sync",
            "110",
            "--data",
            "10011",
            "--sps",
            "2",
            "--snr",
            "6",
            "--snr-mode",
            "esno",
            "--off",
            "32",
        ],
    ),
    (
        "dsss_no_crc_no_sync",
        [
            "--type",
            "dsss",
            "--acq-code",
            "0xb2*2",
            "--data-code",
            "0x6",
            "--data",
            "10011",
            "--crc",
            "none",
            "--sps",
            "2",
        ],
    ),
    (
        "dsss_delay_gapnoise",
        [
            "--type",
            "dsss",
            "--acq-code",
            "10110010*3",
            "--data-code",
            "0110",
            "--data",
            "10011",
            "--sps",
            "2",
            "--snr",
            "6",
            "--delay",
            "20:80",
            "--off",
            "16:64",
            "--gap-noise",
            "off",
            "--repeats",
            "3",
        ],
    ),
    (
        "dsss_repeats_train",
        [
            "--type",
            "dsss",
            "--acq-code",
            "10110010*3",
            "--data-code",
            "0110",
            "--data",
            "10011",
            "--sps",
            "2",
            "--off",
            "16:64",
            "--repeats",
            "4",
        ],
    ),
]


@pytest.mark.parametrize(
    "case_id,flags",
    _LIVE_CASES,
    ids=[c[0] for c in _LIVE_CASES],
)
def test_record_validates(case_id: str, flags: list[str], validator, tmp_path):
    spec = _record(tmp_path, *flags)
    validator.validate(spec)


def test_json_template_validates(validator):
    """``wfmgen json-template`` covers tone + bits-with-rrc + sum."""
    p = subprocess.run([_bin(), "json-template"], capture_output=True)
    assert p.returncode == 0
    validator.validate(json.loads(p.stdout))


def test_from_file_record_validates(validator, tmp_path):
    """``--from-file`` round-trip exercises the ``sum`` segment path."""
    tpl = tmp_path / "tpl.json"
    rec = tmp_path / "record.json"
    subprocess.run([_bin(), "json-template", str(tpl)], check=True)
    p = subprocess.run(
        [
            _bin(),
            "--from-file",
            str(tpl),
            "--output",
            os.devnull,
            "--record",
            str(rec),
        ],
        capture_output=True,
    )
    assert p.returncode == 0, p.stderr.decode()
    validator.validate(json.loads(rec.read_text(encoding="utf-8")))


# ---------------------------------------------------------------------------
# Static schema-acceptance tests
# Hand-crafted instances for paths unreachable from a terminating invocation.
# ---------------------------------------------------------------------------

# A minimal valid inline segment reused across cases.
_SEG: dict[str, Any] = {
    "type": "tone",
    "fs": 1e6,
    "freq": 0.0,
    "snr": 100.0,
    "snr_mode": "auto",
    "seed": 1,
    "sps": 8,
    "pn_length": 7,
    "pn_poly": 0,
    "lfsr": "galois",
    "num_samples": 1024,
    "off_samples": 0,
}

_VALID_STATICS: list[tuple[str, dict[str, Any]]] = [
    (
        "repeat_true",
        {
            "version": 1,
            "repeat": True,
            "continuous": False,
            "segments": [_SEG],
        },
    ),
    (
        "continuous_true",
        {
            "version": 1,
            "repeat": False,
            "continuous": True,
            "segments": [_SEG],
        },
    ),
    ("headroom_field", {"version": 1, "headroom": 3.0, "segments": [_SEG]}),
    (
        "sum_segment",
        {
            "version": 1,
            "segments": [
                {
                    "fs": 1e6,
                    "num_samples": 1024,
                    "off_samples": 0,
                    "sum": [
                        {
                            "type": "bpsk",
                            "freq": 0.0,
                            "snr": 20.0,
                            "snr_mode": "auto",
                            "seed": 1,
                            "sps": 8,
                            "pn_length": 7,
                            "pn_poly": 0,
                            "lfsr": "galois",
                        },
                        {
                            "type": "tone",
                            "freq": 1e5,
                            "snr": 10.0,
                            "snr_mode": "auto",
                            "seed": 2,
                            "sps": 8,
                            "pn_length": 7,
                            "pn_poly": 0,
                            "lfsr": "galois",
                            "level": -10.0,
                        },
                    ],
                }
            ],
        },
    ),
    (
        "chirp_f_end",
        {
            "version": 1,
            "segments": [
                {
                    **_SEG,
                    "type": "chirp",
                    "f_end": 4e5,
                }
            ],
        },
    ),
    (
        "lfsr_fibonacci",
        {"version": 1, "segments": [{**_SEG, "lfsr": "fibonacci"}]},
    ),
    (
        "bits_with_data",
        {
            "version": 1,
            "segments": [
                {
                    **_SEG,
                    "type": "bits",
                    "modulation": "qpsk",
                    "data": "10110010",
                    "pulse": "rrc",
                    "rrc_beta": 0.35,
                    "rrc_span": 8,
                }
            ],
        },
    ),
    ("level_nonzero", {"version": 1, "segments": [{**_SEG, "level": -6.0}]}),
    (
        "freq_range",
        {"version": 1, "segments": [{**_SEG, "freq": [11200.0, 12800.0]}]},
    ),
    (
        "snr_range",
        {"version": 1, "segments": [{**_SEG, "snr": [10.0, 20.0]}]},
    ),
    (
        "off_samples_range",
        {"version": 1, "segments": [{**_SEG, "off_samples": [4000, 5600]}]},
    ),
    (
        "level_range",
        {"version": 1, "segments": [{**_SEG, "level": [-12.0, -3.0]}]},
    ),
    # A sequence produced from numbers rather than carried as an array: the
    # METADATA reproduces the capture, so the record says it -- as ONE Field
    # text per field (frame-description.md F.1), `*REPS` on the preamble.
    # The sync word is a field of the frame description (the flat `sync` key
    # is retired), so the generated word lives in the frame's fields.
    (
        "generated_pn_sync",
        {
            "version": 1,
            "segments": [
                {
                    **_SEG,
                    "frame": {
                        "fields": [
                            {"name": "sync", "spec": "pn:1023:10:0x1:0x409"}
                        ]
                    },
                }
            ],
        },
    ),
    (
        "generated_gold_acq_code",
        {
            "version": 1,
            "segments": [
                {**_SEG, "acq_code": "gold:64:10:0x3a6:0x15e:0x237:0x49*2"}
            ],
        },
    ),
    (
        "generated_dotted_data_code",
        {"version": 1, "segments": [{**_SEG, "data_code": "dotted:16"}]},
    ),
    (
        "generated_data",
        {"version": 1, "segments": [{**_SEG, "data": "pn:1024:10"}]},
    ),
    (
        # The writer emits `background` and the reader reads it, but the
        # hand-written schema never listed it, so a record carrying it was
        # refused. Its property is generated from the surface table now.
        "background_source",
        {"version": 1, "segments": [{**_SEG, "background": True}]},
    ),
]

_INVALID_STATICS: list[tuple[str, dict[str, Any]]] = [
    ("missing_version", {"segments": [_SEG]}),
    # A payload is a data source, "data" (#1718): the retired key is not a
    # key of the schema at all.
    (
        "retired_payload_key",
        {"version": 1, "segments": [{**_SEG, "payload": "10110010"}]},
    ),
    # `sync` is a retired key: the frame-sync word is a field of "frame",
    # so the key is not in the schema at all.
    (
        "retired_sync_key",
        {"version": 1, "segments": [{**_SEG, "sync": "0x1acf"}]},
    ),
    ("wrong_version", {"version": 2, "segments": [_SEG]}),
    ("empty_segments", {"version": 1, "segments": []}),
    (
        "type_and_sum_conflict",
        {"version": 1, "segments": [{**_SEG, "sum": [{"type": "noise"}]}]},
    ),
    (
        "unknown_top_level_key",
        {"version": 1, "extra": True, "segments": [_SEG]},
    ),
    (
        "bad_type_enum",
        {"version": 1, "segments": [{**_SEG, "type": "sawtooth"}]},
    ),
    (
        "bad_snr_mode",
        {"version": 1, "segments": [{**_SEG, "snr_mode": "rms"}]},
    ),
    (
        "positive_level",
        {"version": 1, "segments": [{**_SEG, "level": 3.0}]},
    ),  # level must be <= 0
    (
        "positive_level_range",
        {"version": 1, "segments": [{**_SEG, "level": [-3.0, 3.0]}]},
    ),  # ranged level: both bounds must be <= 0
    (
        "freq_range_three",
        {"version": 1, "segments": [{**_SEG, "freq": [1.0, 2.0, 3.0]}]},
    ),  # range pair must be exactly [lo, hi]
    (
        "bad_doppler_lifetime",
        {"version": 1, "segments": [{**_SEG, "doppler_lifetime": "forever"}]},
    ),  # a lifetime this build cannot honour must not validate
    (
        "doppler_range_three",
        {"version": 1, "segments": [{**_SEG, "doppler": [1.0, 2.0, 3.0]}]},
    ),  # doppler is ranged like freq: exactly [lo, hi]
    (
        "doppler_rate_not_a_number",
        {"version": 1, "segments": [{**_SEG, "doppler_rate": "fast"}]},
    ),
    (
        "carrier_hz_not_a_number",
        {"version": 1, "segments": [{**_SEG, "carrier_hz": "S-band"}]},
    ),
    # an lte or nr carrier's ranges: cell_id 0 to 1007 (NR's; LTE's 503 is
    # the build's to refuse, beside the standard), control_symbols 0 to 3
    *[
        (
            f"cellular_{key}_{value}",
            {
                "version": 1,
                "segments": [
                    {
                        "type": "ofdm",
                        "standard": "nr",
                        "bandwidth": 5e6,
                        key: value,
                    }
                ],
            },
        )
        for key, value in (
            ("cell_id", -1),
            ("cell_id", 1008),
            ("control_symbols", -1),
            ("control_symbols", 5),
        )
    ],
    # A Field is TEXT: its grammar is read by one parser, dp_wfm_field_parse
    # (whose C tests pin every malformed form), so the schema asks only that
    # it be a non-empty string -- a regex here would be a second reader.
    (
        "field_not_a_string",
        {"version": 1, "segments": [{**_SEG, "sync": 5}]},
    ),
    (
        "field_empty",
        {"version": 1, "segments": [{**_SEG, "sync": ""}]},
    ),
    # The keys a Field replaced are gone from the schema, so a record still
    # carrying one is refused, as the reader refuses it (#853, F.3).
    *[
        (f"retired_{key}", {"version": 1, "segments": [{**_SEG, key: value}]})
        for key, value in (
            ("pattern", "0101"),
            ("acq_reps", 2),
            ("sync_gen", {"kind": "pn", "len": 31, "reg_bits": 5}),
            ("acq_code_gen", {"kind": "dotted", "len": 8}),
            ("data_code_gen", {"kind": "dotted", "len": 8}),
            ("payload_gen", {"kind": "pn", "len": 64, "reg_bits": 7}),
        )
    ],
]


@pytest.mark.parametrize(
    "case_id,instance",
    _VALID_STATICS,
    ids=[c[0] for c in _VALID_STATICS],
)
def test_static_valid(case_id: str, instance: dict, validator):
    validator.validate(instance)


@pytest.mark.parametrize(
    "case_id,instance",
    _INVALID_STATICS,
    ids=[c[0] for c in _INVALID_STATICS],
)
def test_static_invalid(case_id: str, instance: dict, validator):
    from jsonschema import ValidationError

    with pytest.raises(ValidationError):
        validator.validate(instance)


# ---------------------------------------------------------------------------
# Channel coding — the record has to carry it, or a capture cannot be rebuilt
# ---------------------------------------------------------------------------


def test_coded_record_validates_and_round_trips(validator, tmp_path):
    """A coded capture must be reproducible from its own record.

    The record is what makes a capture reproducible, so a stage the record
    does not carry is a capture nobody can rebuild — and worse, the omission
    reads as a plain uncoded waveform rather than as missing information.
    Checked in both directions: the record validates against the schema, and
    rebuilding from it alone reproduces the samples byte for byte.

    The payload is 223 octets so the outer code has a whole codeword to work
    on; behind the marker, with the outer code, the randomiser and the inner
    code and neither a preamble nor a sync word, this IS a CCSDS CADU --
    a `--frame FILE` description, which the record carries whole.
    """
    frame = {
        "fields": [
            {"name": "asm", "spec": "0x1ACFFC1D"},
            {"name": "payload", "spec": "1" * (223 * 8)},
            {"name": "rs_parity", "bits": 256, "derived_by": 1},
        ],
        "stages": [
            {"kind": "rs", "first_field": 1, "n_fields": 2, "depth": 1},
            {"kind": "randomise", "first_field": 1, "n_fields": 2, "depth": 1},
            {
                "kind": "conv",
                "first_field": 0,
                "n_fields": 3,
                "emit_num": 2,
                "emit_den": 1,
            },
        ],
    }
    frame_path = tmp_path / "cadu.json"
    frame_path.write_text(json.dumps(frame), encoding="utf-8")
    args = [
        "--type",
        "bits",
        "--frame",
        str(frame_path),
        "--sps",
        "1",
    ]  # a fixed frame is one frame, its run derived: no --count
    rec = _record(tmp_path, *args)
    validator.validate(rec)

    seg = rec["segments"][0]
    kinds = [st["kind"] for st in seg["frame"]["stages"]]
    assert kinds == ["rs", "randomise", "conv"], "every stage is recorded"
    assert seg["frame"]["stages"][1]["depth"] == 1, "and WHICH randomiser"
    assert "crc" not in seg, "a carried frame has no common-frame crc key"

    # And the round trip, which is the property the record exists for.
    src = tmp_path / "a.cf32"
    dst = tmp_path / "b.cf32"
    rec_path = tmp_path / "rec.json"
    subprocess.run(
        [_bin(), *args, "--output", str(src), "--record", str(rec_path)],
        capture_output=True,
        check=True,
    )
    subprocess.run(
        [_bin(), "--from-file", str(rec_path), "--output", str(dst)],
        capture_output=True,
        check=True,
    )
    assert src.read_bytes() == dst.read_bytes()
    # (32 + 255*8) * 2 channel symbols, one sample each.
    assert src.stat().st_size == 4144 * 8


def test_an_uncoded_record_carries_no_coding_keys(tmp_path):
    """Absent means off, so an uncoded record carries no description.

    Asserted from the other side because a writer that always emitted a
    frame would satisfy the test above and silently change every record
    that existed before coding did.
    """
    rec = _record(tmp_path, "--type", "bits", "--data", "10110010")
    seg = rec["segments"][0]
    for key in ("frame", "rs_depth", "randomise", "asm", "conv"):
        assert key not in seg

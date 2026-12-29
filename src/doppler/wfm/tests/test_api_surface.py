"""Exhaustive API-surface coverage for ``doppler.wfm`` / ``wfmgen``.

Where :mod:`test_dsp_correctness` validates the *math*, this module
validates the *surface*: every public name in ``doppler.wfm.__all__`` is
importable and exercised, every handle class round-trips its lifecycle
(construct → use → read properties → context-manager →
``close``/``destroy``), the ``Segment`` / ``Timeline`` / ``Composer`` graph
composes and serialises, the live ``StreamSink`` + ``SampleClock`` path
actually moves samples, and the ``wfmgen`` CLI honours its full argument
map with **face parity** (CLI bytes == Python ``Composer`` bytes ==
``--from-file`` JSON replay).

A **completeness gate** (:class:`TestSurfaceCompleteness`) fails loudly if a
new public symbol is added to ``__all__`` without a matching entry in the
coverage registry below — so the surface can't silently grow past its tests.

Bugs uncovered here are ``xfail(strict=True)`` with pointers into
``docs/dev/wfm-validation-findings.md``.
"""

from __future__ import annotations

import json
import shutil
import subprocess

import numpy as np
import pytest

import doppler.wfm as w
from doppler.tests._platform import posix_only

# --------------------------------------------------------------------------- #
# Coverage registry — every name in __all__ must appear here, mapped to the
# test (class or function) that exercises it. The completeness gate enforces
# it.
# --------------------------------------------------------------------------- #
COVERAGE: dict[str, str] = {
    # generators / engine
    "PN": "TestPNLifecycle",
    "Gold": "TestGoldLifecycle",
    "Synth": "TestSynthLifecycle",
    "Segment": "TestComposerGraph",
    "Timeline": "TestComposerGraph",
    "Composer": "TestComposerGraph",
    # a scene's drawn ground truth — dedicated tests in test_compose.py
    "draws": "test_compose.py",
    # a rotation by a swept carrier -- dedicated tests in test_synth_prod.py
    "rotate": "test_synth_prod.py",
    # the Field text form's door -- dedicated tests in test_field_bits.py
    "field_bits": "test_field_bits.py",
    # factories
    "tone": "TestFactories",
    "noise": "TestFactories",
    "pn": "TestFactories",
    "bpsk": "TestFactories",
    "qpsk": "TestFactories",
    "chirp": "TestFactories",
    "bits": "TestFactories",
    # module functions
    "bpsk_map": "TestModuleFunctions",
    "qpsk_map": "TestModuleFunctions",
    "wfm_awgn_amplitude": "TestModuleFunctions",
    "wfm_ebno_to_snr_db": "TestModuleFunctions",
    "mls_poly": "TestModuleFunctions",
    "crc16": "TestModuleFunctions",
    "rrc_taps": "TestModuleFunctions",
    "zadoff_chu": "TestModuleFunctions",
    "rrc_h": "TestModuleFunctions",
    "rc_h": "TestModuleFunctions",
    "dsss_spread": "TestModuleFunctions",
    "write_blue_header": "TestModuleFunctions",
    # stage kinds — generated from the C enum; suite in test_stage_kinds.py
    "STAGE_CRC16": "test_stage_kinds.py",
    "STAGE_RS": "test_stage_kinds.py",
    "STAGE_RANDOMISE": "test_stage_kinds.py",
    "STAGE_CONV": "test_stage_kinds.py",
    "STAGE_BCH": "test_stage_kinds.py",
    "STAGE_INTERLEAVE": "test_stage_kinds.py",
    "STAGE_USER": "test_stage_kinds.py",
    # stimulus engine (component cache) — dedicated suite in test_plan.py
    "Plan": "test_plan.py",
    "prepare": "test_plan.py",
    "PlanFromBlob": "test_plan.py",
    "PlanFromFile": "test_plan.py",
    # the frame descriptor — dedicated suite in test_frame.py
    "Frame": "test_frame.py",
    "FrameDesc": "test_frame.py",
    "Ccsds415Frame": "test_continuous_frame.py",
    # single=true records, module attributes since jm 0.75.3 (jm#1264)
    "FrameCheck": "test_frame.py",
    # frames out of a stream, and the interval its fer() answers with
    "FrameReader": "test_frame_reader.py",
    "RateInterval": "test_frame_reader.py",
    "TruthCounts": "test_frame_reader.py",
    # transport / IO handles
    "Writer": "TestReaderWriter",
    "Reader": "TestReaderWriter",
    "StreamSink": "TestStreamSinkAndClock",
    "SampleClock": "TestStreamSinkAndClock",
    # the C enums' names, published by jm (0.111.2, jm#2376)
    **dict.fromkeys(
        [
            "FTYPE",
            "STYPE",
            "ENDIAN",
            "SAMPLE_MODE",
            "FOLLOW_END",
            "FS_SOURCE",
            "T0_SOURCE",
            "FC_SOURCE",
        ],
        "TestVocabularies",
    ),
}


ENUMS = {
    "type": ["tone", "noise", "pn", "bpsk", "qpsk", "chirp", "bits"],
    "snr_mode": ["auto", "fs", "ebno", "esno"],
    "lfsr": ["galois", "fibonacci"],
    "modulation": ["none", "bpsk", "qpsk"],
    "pulse": ["rect", "rrc"],
    "sample_type": ["cf32", "cf64", "ci32", "ci16", "ci8"],
    "file_type": list(w.FTYPE),
    "endian": ["le", "be"],
}


def _find_wfmgen() -> str | None:
    """Locate the ``wfmgen`` C binary. Prefer the one the package bundles
    (``doppler/wfm/_bin/wfmgen``, resolved + made executable by the console
    shim) so the CLI face-parity tests run from any install — venv, wheel, or
    another machine — not just when ``wfmgen`` happens to be on ``PATH``."""
    from doppler.wfm import cli

    try:
        return cli._runnable()
    except (FileNotFoundError, OSError):
        return shutil.which("wfmgen")


WFMGEN = _find_wfmgen()
needs_cli = pytest.mark.skipif(
    WFMGEN is None,
    reason="wfmgen not found",
)


# --------------------------------------------------------------------------- #
class TestSurfaceCompleteness:
    def test_all_symbols_importable(self) -> None:
        for name in w.__all__:
            assert hasattr(w, name), f"{name} in __all__ but not importable"

    def test_every_symbol_has_coverage(self) -> None:
        missing = sorted(set(w.__all__) - set(COVERAGE))
        assert not missing, (
            f"public symbols added without a coverage-registry entry: "
            f"{missing}"
        )

    def test_no_stale_registry_entries(self) -> None:
        stale = sorted(set(COVERAGE) - set(w.__all__))
        assert not stale, (
            f"coverage registry references dropped symbols: {stale}"
        )


# --------------------------------------------------------------------------- #
class TestPNLifecycle:
    def test_construct_generate_reset_destroy(self) -> None:
        p = w.PN(poly=w.mls_poly(7), seed=1, length=7)
        a = p.generate(16).copy()
        p.reset()
        b = p.generate(16).copy()
        assert np.array_equal(a, b)
        p.destroy()

    @pytest.mark.parametrize("lfsr", ENUMS["lfsr"])
    def test_both_lfsr_forms(self, lfsr: str) -> None:
        chips = w.PN(poly=w.mls_poly(7), seed=1, length=7, lfsr=lfsr).generate(
            127
        )
        assert set(np.unique(chips)).issubset({0, 1})

    def test_context_manager(self) -> None:
        with w.PN(poly=w.mls_poly(5), seed=1, length=5) as p:
            assert p.generate(31).shape == (31,)


class TestGoldLifecycle:
    def test_construct_generate_reset_destroy(self) -> None:
        g = w.Gold()
        a = g.generate(16).copy()
        g.reset()
        b = g.generate(16).copy()
        assert np.array_equal(a, b)
        g.destroy()

    def test_defaults_reproduce_ccsds_worked_example(self) -> None:
        # CCSDS 415.0-G-1 Figure 5-2, PN Code Library Code #365.
        chips = w.Gold().generate(1023)
        assert chips[:15].tolist() == [
            0,
            1,
            0,
            0,
            0,
            1,
            0,
            1,
            1,
            1,
            0,
            1,
            1,
            1,
            1,
        ]

    def test_context_manager(self) -> None:
        with w.Gold() as g:
            assert g.generate(1023).shape == (1023,)


class TestSynthEngineLifecycle:
    def test_getters_setters(self) -> None:
        e = w._SynthEngine(type="tone", fs=1e6, freq=0.0, snr=100.0)
        assert e.get_wtype() == 0
        assert e.get_nsps() == 8
        e.reset()
        assert isinstance(e.step(), complex)
        assert e.steps(8).dtype == np.complex64
        e.destroy()

    def test_context_manager(self) -> None:
        with w._SynthEngine(type="qpsk", sps=4, snr=100.0) as e:
            assert e.steps(16).shape == (16,)

    @pytest.mark.parametrize("wtype", [2, 3, 4])  # PN, BPSK, QPSK
    def test_set_wtype_refuses_a_pn_type_without_a_pn_source(
        self, wtype: int
    ) -> None:
        """A tone engine has no PN source; switching it to a PN type used to
        segfault on the next step (#2095). It is refused instead, and the
        engine keeps its type and still runs."""
        e = w._SynthEngine(type="tone", fs=1e6, freq=1e3, snr=100.0)
        with pytest.raises(ValueError, match="set_wtype failed"):
            e.set_wtype(wtype)
        assert e.get_wtype() == 0
        assert e.steps(64).shape == (64,)

    @pytest.mark.parametrize("wtype", [-1, 9, 99])
    def test_set_wtype_refuses_what_is_not_a_waveform_type(
        self, wtype: int
    ) -> None:
        e = w._SynthEngine(type="qpsk", sps=4, snr=100.0)
        with pytest.raises(ValueError, match="set_wtype failed"):
            e.set_wtype(wtype)
        assert e.get_wtype() == 4

    @pytest.mark.parametrize("wtype", [0, 1, 5, 6, 7, 8])
    def test_set_wtype_accepts_every_type_that_reads_no_pn(
        self, wtype: int
    ) -> None:
        """The accepted side, pinned: a refusal that spread past the PN
        types would turn these red."""
        e = w._SynthEngine(type="tone", fs=1e6, freq=1e3, snr=100.0)
        e.set_wtype(wtype)
        assert e.get_wtype() == wtype

    def test_set_wtype_accepts_pn_on_a_dsss_engine_with_a_pn_source(
        self,
    ) -> None:
        e = w._SynthEngine(type="dsss", fs=1e6, snr=100.0)
        e.set_wtype(2)
        assert e.get_wtype() == 2
        assert e.steps(64).shape == (64,)

    @pytest.mark.parametrize("start", ["tone", "symbols"])
    @pytest.mark.parametrize("wtype", [0, 1, 5])
    def test_set_wtype_refuses_a_type_the_shaper_reads_as_pn(
        self, start: str, wtype: int
    ) -> None:
        """Once set_rrc attaches a shaper, every type but symbols, bits and
        dsss is shaped from the PN source: a tone engine switched to bits,
        or one created as symbols, then shaped, used to segfault after
        switching to tone, noise or chirp."""
        e = w._SynthEngine(type=start, fs=1e6, freq=1e3, snr=100.0, sps=4)
        if start == "tone":
            e.set_wtype(6)  # bits: a symbol carrier the shaper takes
        before = e.get_wtype()
        e.set_rrc(np.array([1.0], dtype=np.float32))
        with pytest.raises(ValueError, match="set_wtype failed"):
            e.set_wtype(wtype)
        assert e.get_wtype() == before
        assert e.steps(64).shape == (64,)


class TestSynthLifecycle:
    @pytest.mark.parametrize("wtype", ENUMS["type"])
    def test_every_type_generates(self, wtype: str) -> None:
        kw: dict = {"type": wtype, "snr": 100.0}
        if wtype == "bits":
            kw["data"] = bytes([1, 0, 1, 1])
        x = w.Synth(**kw).steps(64)
        assert x.shape == (64,)
        assert x.dtype == np.complex64
        assert np.all(np.isfinite(x.view(np.float32)))

    @pytest.mark.parametrize("mode", ENUMS["snr_mode"])
    def test_every_snr_mode(self, mode: str) -> None:
        x = w.Synth(type="bpsk", snr=10.0, snr_mode=mode, sps=4).steps(256)
        assert np.all(np.isfinite(x.view(np.float32)))

    @pytest.mark.parametrize("pulse", ENUMS["pulse"])
    def test_pulse_shapes(self, pulse: str) -> None:
        x = w.Synth(
            type="bpsk",
            pulse=pulse,
            rrc_beta=0.35,
            rrc_span=8,
            sps=4,
            snr=100.0,
        ).steps(256)
        assert x.shape == (256,)

    def test_step_and_reset(self) -> None:
        s = w.Synth(type="tone", fs=1e6, freq=1e5, snr=100.0)
        assert isinstance(s.step(), complex)
        a = s.steps(32).copy()
        s.reset()
        # reset rewinds to post-create; step() above advanced one sample, so
        # compare a fresh instance instead.
        t = w.Synth(type="tone", fs=1e6, freq=1e5, snr=100.0)
        assert np.array_equal(t.steps(33)[1:], a)


class TestFactories:
    def test_all_factories_return_synth(self) -> None:
        facs = {
            "tone": w.tone(fs=1e6, freq=1e5),
            "noise": w.noise(),
            "pn": w.pn(pn_length=7),
            "bpsk": w.bpsk(sps=4),
            "qpsk": w.qpsk(sps=4),
            "chirp": w.chirp(fs=1e6, freq=0.0, f_end=1e5, span=16),
            "bits": w.bits(data=bytes([1, 0, 1])),
        }
        for name, syn in facs.items():
            assert type(syn).__name__ == "Synth", name
            assert syn.steps(16).shape == (16,)


class TestModuleFunctions:
    def test_bpsk_map(self) -> None:
        out = np.asarray(w.bpsk_map(np.array([0, 1, 0, 1], np.uint8)))
        assert np.allclose(out.real, [1, -1, 1, -1])

    def test_qpsk_map(self) -> None:
        out = np.asarray(w.qpsk_map(np.array([0, 1, 2, 3], np.uint8)))
        assert np.allclose(np.abs(out), 1.0, atol=1e-4)
        assert len(np.unique(np.round(out, 4))) == 4

    def test_awgn_amplitude(self) -> None:
        assert w.wfm_awgn_amplitude(0.0, 1.0) == pytest.approx(
            np.sqrt(0.5), rel=1e-5
        )

    def test_ebno_to_snr(self) -> None:
        assert w.wfm_ebno_to_snr_db(10.0, 1, 8.0) == pytest.approx(
            10.0 - 10.0 * np.log10(8.0), abs=1e-4
        )

    def test_crc16(self) -> None:
        # the standard CRC-16-CCITT check vector, "123456789" as MSB-first
        # bits — the same kernel burst_demod validates on receive
        bits = np.unpackbits(np.frombuffer(b"123456789", np.uint8))
        assert w.crc16(bits) == 0x29B1

    @pytest.mark.parametrize("n", [3, 5, 7, 9, 15])
    def test_mls_poly_gives_maximal_sequence(self, n: int) -> None:
        chips = w.PN(poly=w.mls_poly(n), seed=1, length=n).generate(
            (1 << n) - 1
        )
        assert int(chips.sum()) == (1 << (n - 1))

    def test_rrc_taps(self) -> None:
        h = w.rrc_taps(0.35, 8, 8)
        assert len(h) == 2 * 8 * 8 + 1

    @pytest.mark.parametrize("u,n_zc", [(25, 63), (3, 128)])
    def test_zadoff_chu_is_the_definition(self, u: int, n_zc: int) -> None:
        """Both parities against the definition: the odd one n (n + 1),
        3GPP's, and the even one n^2, the general Zadoff-Chu sequence; the
        C tests own the CAZAC and refusal pins."""
        n = np.arange(n_zc)
        c = n_zc % 2
        ref = np.exp(-1j * np.pi * u * n * (n + c) / n_zc)
        zc = w.zadoff_chu(u, n_zc)
        assert zc.dtype == np.complex64 and zc.shape == (n_zc,)
        np.testing.assert_allclose(zc, ref, atol=1e-6)
        # the control: the other parity's formula is not this sequence
        other = np.exp(-1j * np.pi * u * n * (n + 1 - c) / n_zc)
        assert np.max(np.abs(zc - other)) > 0.1

    @pytest.mark.parametrize(
        "u,n_zc,reason",
        [
            (21, 63, "shares a factor"),
            (0, 63, "root is"),
            (64, 63, "root is"),
            (1, 1, "length is"),
        ],
    )
    def test_zadoff_chu_refuses_by_reason(
        self, u: int, n_zc: int, reason: str
    ) -> None:
        with pytest.raises(ValueError, match=reason):
            w.zadoff_chu(u, n_zc)

    def test_rrc_h(self) -> None:
        """Analytic pulse at arbitrary t, checked against closed form.

        The peak of a root raised cosine is `1 - beta + 4*beta/pi`, so this
        pins the value rather than merely the shape. The grid cross-check is
        the identity that matters to callers: `rrc_taps` is unit-ENERGY over
        its own sample grid, so its peak falls as `1/sqrt(sps)` while the
        analytic pulse's does not -- the two agree only after scaling by
        `sqrt(sps)`, and a harness that mixes them without it under-drives
        by ~20 dB.
        """
        beta, sps, span = 0.35, 4, 8
        assert w.rrc_h(np.array([0.0]), beta)[0] == pytest.approx(
            1.0 - beta + 4.0 * beta / np.pi
        )
        taps = w.rrc_taps(beta, sps, span)
        t = (np.arange(len(taps)) - (len(taps) - 1) / 2) / sps
        assert np.allclose(taps * np.sqrt(sps), w.rrc_h(t, beta), atol=1e-4)
        # beta outside [0, 1] is refused, not extrapolated (see rrc_h.c).
        assert w.rrc_h(np.array([0.0]), 2.0)[0] == 0.0

    def test_rc_h(self) -> None:
        """Full raised cosine: unit peak, and Nyquist zeros at every t = k."""
        assert w.rc_h(np.array([0.0]), 0.35)[0] == pytest.approx(1.0)
        zeros = w.rc_h(np.array([1.0, 2.0, 3.0]), 0.35)
        assert np.allclose(zeros, 0.0, atol=1e-12)
        assert w.rc_h(np.array([0.0]), -0.5)[0] == 0.0

    def test_dsss_spread(self) -> None:
        syms = np.array([1, -1, 1], np.complex64)
        code = np.array([1, 0, 1], np.uint8)
        chips = np.asarray(w.dsss_spread(syms, code, 3))
        assert len(chips) == 9

    def test_write_blue_header(self, tmp_path) -> None:
        p = tmp_path / "cap.hdr"
        w.write_blue_header(str(p), sample_type="cf32", fs=1e6, total=512)
        head = p.read_bytes()
        assert head[:4] == b"BLUE"
        assert len(head) == 512


class TestComposerGraph:
    def test_segment_flat_view_and_sum(self) -> None:
        seg = w.Segment(
            "tone", fs=1e6, freq=1e5, num_samples=128, off_samples=16
        )
        assert seg.type == "tone"
        assert seg.num_samples == 128
        assert seg.off_samples == 16
        multi = w.Segment.sum(
            w.tone(freq=1e5), w.tone(freq=-1e5), fs=1e6, num_samples=128
        )
        assert len(multi.sources) == 2

    def test_segment_add_makes_timeline(self) -> None:
        tl = w.Segment("pn", num_samples=64, pn_length=7).add(
            w.Segment("tone", fs=1e6, freq=1e5, num_samples=64)
        )
        assert type(tl).__name__ == "Timeline"
        assert len(tl) == 2
        assert type(tl[0]).__name__ == "Segment"
        assert len(list(tl)) == 2  # __iter__

    def test_timeline_add(self) -> None:
        tl = w.Timeline([w.Segment("tone", fs=1e6, freq=1e5, num_samples=32)])
        tl2 = tl.add(w.Segment("noise", num_samples=32))
        assert len(tl2) == 2

    def test_compose_execute_lengths(self) -> None:
        spec = [
            w.Segment("pn", num_samples=127, pn_length=7),
            w.Segment(
                "tone", fs=1e6, freq=1e5, num_samples=256, off_samples=64
            ),
        ]
        x = w.Composer(spec).compose()
        assert len(x) == 127 + 256 + 64
        # execute(n) is the low-level block API.
        y = w.Composer(spec).execute(100)
        assert len(y) == 100

    def test_stream_blocks(self) -> None:
        c = w.Composer([w.Segment("tone", fs=1e6, freq=1e5, num_samples=256)])
        blocks = list(c.stream(block=64))
        assert sum(len(b) for b in blocks) == 256

    def test_to_dict_and_json_roundtrip(self) -> None:
        # repeat/continuous are timeline flags with no bounded length, so
        # compose() (which materialises the whole stream) must not be called on
        # a repeating spec — it would loop forever (see findings
        # #compose-repeat-unbounded). Here we only assert the flag survives the
        # JSON round-trip; sample equality is checked on the finite spec below.
        c = w.Composer(
            [w.Segment("tone", fs=1e6, freq=1e5, num_samples=128)],
            repeat=True,
        )
        d = c.to_dict()
        assert set(d) >= {"repeat", "continuous", "segments"}
        assert d["repeat"] is True
        assert w.Composer.from_json(c.to_json()).to_dict()["repeat"] is True

        # Finite spec: the JSON round-trip reproduces identical samples.
        fin = w.Composer(
            [w.Segment("tone", fs=1e6, freq=1e5, num_samples=128)]
        )
        assert np.array_equal(
            fin.compose(), w.Composer.from_json(fin.to_json()).compose()
        )

    def test_from_file(self, tmp_path) -> None:
        c = w.Composer([w.Segment("qpsk", sps=4, num_samples=128)])
        p = tmp_path / "spec.json"
        p.write_text(c.to_json())
        c2 = w.Composer.from_file(str(p))
        assert np.array_equal(c.compose(), c2.compose())

    def test_to_sigmf_valid_json(self) -> None:
        # Two segments -> two annotations; documents the sidecar schema in
        # docs/guide/wfmgen.md (#sigmf-sidecar-schema).
        c = w.Composer(
            [
                w.Segment(
                    "qpsk", sps=8, snr=20.0, snr_mode="esno", num_samples=4096
                ),
                w.Segment("tone", fs=1e6, freq=1e5, num_samples=2048),
            ]
        )
        meta = json.loads(c.to_sigmf(sample_type="ci16", fs=1e6, fc=2.4e9))

        g = meta["global"]
        assert g["core:datatype"] == "ci16_le"
        assert g["core:sample_rate"] == 1_000_000
        assert g["core:version"] == "1.0.0"

        # Single capture carries the RF centre.
        assert meta["captures"][0]["core:sample_start"] == 0
        assert meta["captures"][0]["core:frequency"] == 2.4e9

        # One annotation per source, in order, with the wfmgen:* ground truth.
        anns = meta["annotations"]
        assert len(anns) == 2
        assert anns[0]["core:label"] == "qpsk"
        assert anns[1]["core:label"] == "tone"
        assert anns[0]["core:sample_start"] == 0
        assert anns[0]["core:sample_count"] == 4096
        assert anns[1]["core:sample_start"] == 4096
        for a in anns:
            assert a["core:freq_lower_edge"] <= a["core:freq_upper_edge"]
            for k in (
                "wfmgen:snr",
                "wfmgen:snr_mode",
                "wfmgen:sps",
                "wfmgen:seed",
            ):
                assert k in a
        assert anns[0]["wfmgen:snr_mode"] == "esno"

    def test_context_manager_and_close(self) -> None:
        with w.Composer(
            [w.Segment("tone", fs=1e6, freq=1e5, num_samples=64)]
        ) as c:
            assert c.compose().shape == (64,)


class TestVocabularies:
    """Each published tuple names exactly what the Reader reports.

    A tuple lists a C enum's names in C order, and a `Reader` property
    reports one of them. Writing every `STYPE` at every `ENDIAN` to BLUE
    (the type that records both) and reading it back holds the tuples to
    the code: each value read must be the one written, and every property
    must report a member of its own tuple.
    """

    @pytest.mark.parametrize("endian", w.ENDIAN)
    @pytest.mark.parametrize("sample_type", w.STYPE)
    def test_every_value_reported_is_a_member(
        self, tmp_path, sample_type: str, endian: str
    ) -> None:
        real = not sample_type.startswith("c")
        x = (
            np.linspace(-0.5, 0.5, 64, dtype=np.float32)
            if real
            else w.Synth(type="tone", fs=1e6, freq=1e4, snr=100.0).steps(64)
        )
        path = str(tmp_path / "v.blue")
        with w.Writer(
            path,
            file_type="blue",
            sample_type=sample_type,
            endian=endian,
            fs=1e6,
            total=len(x),
        ) as wr:
            wr.write(x)
        with w.Reader(path) as r:
            assert (r.sample_type, r.endian) == (sample_type, endian)
            assert r.mode == ("scalar" if real else "complex")
            for value, names in (
                (r.file_type, w.FTYPE),
                (r.sample_type, w.STYPE),
                (r.endian, w.ENDIAN),
                (r.mode, w.SAMPLE_MODE),
                (r.ending, w.FOLLOW_END),
                (r.fs_source, w.FS_SOURCE),
                (r.t0_source, w.T0_SOURCE),
                (r.fc_source, w.FC_SOURCE),
            ):
                assert value in names, (value, names)


class TestReaderWriter:
    @pytest.mark.parametrize("file_type", ENUMS["file_type"])
    @pytest.mark.parametrize("sample_type", ["cf32", "ci16"])
    def test_write_read_roundtrip(
        self, tmp_path, file_type: str, sample_type: str
    ) -> None:
        x = w.Synth(type="tone", fs=1e6, freq=5e4, snr=100.0).steps(512)
        # SigMF keys off the .sigmf-data extension + a .sigmf-meta sidecar.
        if file_type == "sigmf":
            base = tmp_path / "cap"
            path = str(base) + ".sigmf-data"
            (base.with_suffix(".sigmf-meta")).write_text(
                w.Composer(
                    [w.Segment("tone", fs=1e6, freq=5e4, num_samples=512)]
                ).to_sigmf(sample_type=sample_type, fs=1e6)
            )
        else:
            path = str(tmp_path / f"cap.{file_type}")
        with w.Writer(
            path,
            file_type=file_type,
            sample_type=sample_type,
            fs=1e6,
            total=len(x),
        ) as wr:
            wr.write(x)

        # Raw/CSV are headerless: the reader cannot infer the sample type, so
        # it must be supplied. BLUE/SigMF carry it in the header/sidecar.
        r = (
            w.Reader(path)
            if file_type in ("blue", "sigmf")
            else w.Reader(path, sample_type=sample_type)
        )
        assert r.file_type in (file_type, "raw")  # sigmf-data detects as sigmf
        y = np.asarray(r.read(512))
        r.close()
        assert len(y) == 512
        # Correlation check (integer/CSV quantisation tolerated).
        corr = np.abs(np.vdot(y, x)) / (np.linalg.norm(y) * np.linalg.norm(x))
        assert corr > 0.999

    def test_writer_clip_properties(self, tmp_path) -> None:
        x = 3.0 * w.Synth(type="tone", fs=1e6, freq=1e4, snr=100.0).steps(512)
        p = tmp_path / "clip.iq"
        with w.Writer(
            str(p), fs=1e6, file_type="raw", sample_type="ci16", total=len(x)
        ) as wr:
            wr.track_clipping(1)
            wr.write(x)
            assert wr.clipped is True
            assert 0.0 < wr.clip_fraction <= 1.0
            assert isinstance(wr.peak_dbfs, float)

    def test_reader_metadata(self, tmp_path) -> None:
        x = w.Synth(type="tone", fs=1e6, freq=5e4, snr=100.0).steps(256)
        p = tmp_path / "cap.blue"
        with w.Writer(
            str(p),
            file_type="blue",
            sample_type="cf32",
            fs=2e6,
            fc=1e6,
            total=len(x),
        ) as wr:
            wr.write(x)
        r = w.Reader(p)
        # BLUE carries a header -> metadata recovered.
        assert r.fs == 2e6
        assert r.num_samples == 256
        assert r.sample_type == "cf32"
        r.close()

    @pytest.mark.parametrize(
        "sample_type", ["cf32", "cf64", "ci8", "ci16", "ci32"]
    )
    def test_reader_all_types(self, tmp_path, sample_type: str) -> None:
        x = w.Synth(type="qpsk", sps=2, snr=100.0).steps(1024)
        p = tmp_path / f"c.{sample_type}"
        with w.Writer(
            str(p),
            fs=1e6,
            file_type="raw",
            sample_type=sample_type,
            total=len(x),
        ) as wr:
            wr.write(x)
        with w.Reader(str(p), sample_type=sample_type) as r:
            y = r.read(1024)
        assert len(y) == 1024


def _nats_available() -> bool:
    """True if a nats-server is listening on 127.0.0.1:4222."""
    import socket

    try:
        socket.create_connection(("127.0.0.1", 4222), timeout=0.3).close()
        return True
    except OSError:
        return False


_requires_nats = pytest.mark.skipif(
    not _nats_available(),
    reason="no nats-server on 127.0.0.1:4222 (run `nats-server -js`)",
)


@_requires_nats
class TestStreamSinkAndClock:
    @staticmethod
    def _sink_to_sub(stream, sample_type: str):
        """Bind a ``StreamSink``, connect a ``Subscriber``, and round-trip one
        block over ``nats://``. Returns the received samples (or raises the
        decode error). NATS core PUB/SUB requires the subscription to exist
        before the first publish — warm up, then re-send a few times in case
        the first frame still races it."""
        import random
        import time

        ep = (
            f"nats://127.0.0.1:4222/streamsink-feed-{random.randint(1, 10**9)}"
        )
        sub = stream.Subscriber(ep)
        time.sleep(0.3)
        sink = w.StreamSink(ep, sample_type=sample_type)
        time.sleep(0.1)
        x = w.Synth(type="tone", fs=1e6, freq=1e5, snr=100.0).steps(1024)
        try:
            got = None
            for _ in range(10):
                sink.send(x, 1e6, 2.4e9)
                samples, _hdr = sub.recv(timeout_ms=500)
                if samples is not None and len(samples):
                    got = np.asarray(samples)
                    break
        finally:
            sink.close()
            sub.close()
        return x, got

    def test_streamsink_to_subscriber(self) -> None:
        # Live PUB->SUB over nats:// proves StreamSink moves samples to a
        # doppler.stream Subscriber. cf64 round-trips bit-exactly.
        stream = pytest.importorskip("doppler.stream")
        x, got = self._sink_to_sub(stream, "cf64")
        assert got is not None, "no frame received from StreamSink"
        assert np.allclose(got, x.astype(np.complex128), atol=1e-9)

    def test_streamsink_cf32_decodes_in_stream(self) -> None:
        # cf32 is wfm's DEFAULT sample type + the most common StreamSink
        # path; doppler.stream now decodes all six dp_sample_type_t types
        # (#193).
        stream = pytest.importorskip("doppler.stream")
        x, got = self._sink_to_sub(stream, "cf32")
        assert got is not None, "no cf32 frame received from StreamSink"
        assert np.allclose(got, x, atol=1e-4)

    def test_streamsink_clip_properties(self) -> None:
        import random

        ep = f"nats://127.0.0.1:4222/ssfeed2-{random.randint(1, 10**9)}"
        sink = w.StreamSink(ep, sample_type="ci16")
        sink.track_clipping(1)
        sink.send(3.0 * np.ones(64, np.complex64), 1e6, 0.0)
        assert sink.clipped is True
        assert sink.clip_fraction > 0.0
        sink.close()

    def test_sampleclock_pace(self) -> None:
        import time

        fs = 100_000.0
        sc = w.SampleClock(fs=fs)
        n = 5000
        t0 = time.perf_counter()
        sc.pace(n)
        elapsed = time.perf_counter() - t0
        # Paced wait ~ n/fs = 50 ms; allow generous slack for CI jitter.
        assert elapsed == pytest.approx(n / fs, abs=0.1)
        assert sc.samples >= n
        assert sc.underruns >= 0
        assert isinstance(sc.max_lateness, float)
        sc.reset()
        sc.close()


@needs_cli
class TestCLI:
    def _run(self, args: list[str], tmp_path) -> np.ndarray:
        out = tmp_path / "o.iq"
        subprocess.run(
            [WFMGEN, *args, "--output", str(out)],
            check=True,
            capture_output=True,
        )
        return np.fromfile(out, dtype=np.complex64)

    @pytest.mark.parametrize("wtype", ENUMS["type"])
    def test_every_type(self, tmp_path, wtype: str) -> None:
        args = [
            "--type",
            wtype,
            "--count",
            "128",
            "--snr",
            "100",
            "--sample-type",
            "cf32",
        ]
        if wtype == "bits":
            # a data source sets its own run: 128 bits, sent as given
            args = [a for a in args if a not in ("--count", "128")]
            args += ["--data", "pn:128:7", "--crc", "none"]
        x = self._run(args, tmp_path)
        assert len(x) == 128

    @pytest.mark.parametrize("stype", ENUMS["sample_type"])
    def test_every_sample_type(self, tmp_path, stype: str) -> None:
        out = tmp_path / "o.bin"
        subprocess.run(
            [
                WFMGEN,
                "--type",
                "tone",
                "--fs",
                "1e6",
                "--freq",
                "5e4",
                "--count",
                "256",
                "--snr",
                "100",
                "--sample-type",
                stype,
                "--output",
                str(out),
            ],
            check=True,
            capture_output=True,
        )
        with w.Reader(str(out), sample_type=stype) as r:
            y = r.read(256)
        assert len(y) == 256

    def test_face_parity_cli_vs_composer(self, tmp_path) -> None:
        cli = self._run(
            [
                "--type",
                "tone",
                "--freq",
                "100000",
                "--fs",
                "1000000",
                "--count",
                "256",
                "--snr",
                "100",
                "--sample-type",
                "cf32",
            ],
            tmp_path,
        )
        py = w.Composer(
            [w.Segment("tone", freq=1e5, fs=1e6, num_samples=256, snr=100.0)]
        ).compose()
        assert np.array_equal(cli, py)

    def test_face_parity_from_file_replay(self, tmp_path) -> None:
        spec = w.Composer([w.Segment("qpsk", sps=4, num_samples=256, seed=3)])
        spec_path = tmp_path / "spec.json"
        spec_path.write_text(spec.to_json())
        out = tmp_path / "o.iq"
        subprocess.run(
            [
                WFMGEN,
                "--from-file",
                str(spec_path),
                "--sample-type",
                "cf32",
                "--output",
                str(out),
            ],
            check=True,
            capture_output=True,
        )
        cli = np.fromfile(out, dtype=np.complex64)
        assert np.array_equal(cli, spec.compose())

    def test_bits_hex_equals_binary(self, tmp_path) -> None:
        h = self._run(
            [
                "--type",
                "bits",
                "--data",
                "0xA5",
                "--crc",
                "none",
                "--modulation",
                "bpsk",
                "--sps",
                "1",
                "--snr",
                "100",
                "--sample-type",
                "cf32",
            ],
            tmp_path,
        )
        b = self._run(
            [
                "--type",
                "bits",
                "--data",
                "10100101",
                "--crc",
                "none",
                "--modulation",
                "bpsk",
                "--sps",
                "1",
                "--snr",
                "100",
                "--sample-type",
                "cf32",
            ],
            tmp_path,
        )
        assert np.array_equal(h, b)

    @pytest.mark.parametrize(
        "spec", ["pn:4000000000:5", "pn:18446744073709551615:5"]
    )
    def test_a_field_past_the_bound_is_refused_naming_it(
        self, spec, tmp_path
    ) -> None:
        # doppler#1622: this used to parse, then allocate the caller's
        # length -- SIGABRT (134) where the memory was not there.
        r = subprocess.run(
            [
                WFMGEN,
                "--type",
                "bits",
                "--data",
                spec,
                "-o",
                str(tmp_path / "x.cf32"),
            ],
            capture_output=True,
            text=True,
            timeout=30,
        )
        assert r.returncode == 2, r.stderr
        assert "261120" in r.stderr

    def test_a_pn_poly_above_its_register_is_refused_naming_both(
        self, tmp_path
    ) -> None:
        # doppler#1636: masked to no feedback, a constant waveform at exit 0.
        r = subprocess.run(
            [
                WFMGEN,
                "--type",
                "pn",
                "--pn-length",
                "5",
                "--pn-poly",
                "0x40",
                "--count",
                "32",
                "-o",
                str(tmp_path / "x.cf32"),
            ],
            capture_output=True,
            text=True,
            timeout=30,
        )
        assert r.returncode == 2, r.stderr
        assert "--pn-poly 0x40" in r.stderr
        assert "--pn-length 5" in r.stderr

    def test_a_seed_that_masks_to_zero_starts_at_one(self, tmp_path) -> None:
        # doppler#1640: 128 on a 7-bit register used to BE the all-zero
        # register -- a constant stream at exit 0. It starts at 1, as seed 0
        # does, so its waveform is seed 1's, and it varies.
        def run(seed: int) -> np.ndarray:
            out = tmp_path / f"s{seed}.cf32"
            subprocess.run(
                [
                    WFMGEN,
                    "--type",
                    "pn",
                    "--pn-length",
                    "7",
                    "--seed",
                    str(seed),
                    "--sps",
                    "1",
                    "--snr",
                    "100",
                    "--count",
                    "64",
                    "--sample-type",
                    "cf32",
                    "-o",
                    str(out),
                ],
                check=True,
                capture_output=True,
                timeout=30,
            )
            return np.fromfile(out, dtype=np.complex64)

        s128, s1 = run(128), run(1)
        assert np.array_equal(s128, s1)
        assert len(np.unique(np.sign(s128.real))) == 2

    def test_json_template_subcommand(self, tmp_path) -> None:
        r = subprocess.run(
            [WFMGEN, "json-template"], check=True, capture_output=True
        )
        # Emits an editable spec that parses as JSON.
        spec = json.loads(r.stdout.decode())
        assert "segments" in spec

    def test_record_resolved_spec(self, tmp_path) -> None:
        rec = tmp_path / "rec.json"
        subprocess.run(
            [
                WFMGEN,
                "--type",
                "tone",
                "--fs",
                "1e6",
                "--freq",
                "5e4",
                "--count",
                "64",
                "--snr",
                "100",
                "--sample-type",
                "cf32",
                "--output",
                str(tmp_path / "o.iq"),
                "--record",
                str(rec),
            ],
            check=True,
            capture_output=True,
        )
        assert json.loads(
            rec.read_text(encoding="utf-8")
        )  # a resolved spec record

    def test_output_dash_is_stdout(self, tmp_path) -> None:
        # Docs (guide/wfmgen.md) say '-' prints to stdout (#192).
        r = subprocess.run(
            [
                WFMGEN,
                "--type",
                "tone",
                "--count",
                "256",
                "--sample-type",
                "cf32",
                "--output",
                "-",
            ],
            check=True,
            capture_output=True,
            cwd=str(tmp_path),
        )
        assert len(r.stdout) == 256 * 8  # 256 cf32 samples on stdout
        assert not (tmp_path / "-").exists()

    @posix_only("drives a pseudo-terminal (os.openpty)")
    def test_output_dash_to_tty_refused(self, tmp_path) -> None:
        # The explicit '-' form must trip the same "refuse binary IQ to a
        # terminal" guard as omitting --output. Give wfmgen a pty as stdout so
        # isatty() is true; it should exit non-zero and write nothing.
        import os

        master, slave = os.openpty()
        try:
            r = subprocess.run(
                [
                    WFMGEN,
                    "--type",
                    "tone",
                    "--count",
                    "64",
                    "--sample-type",
                    "cf32",
                    "--output",
                    "-",
                ],
                stdout=slave,
                stderr=subprocess.PIPE,
                cwd=str(tmp_path),
            )
        finally:
            os.close(slave)
            os.close(master)
        assert r.returncode != 0, "writing binary IQ to a tty must be refused"
        assert b"terminal" in r.stderr.lower()
        # CSV is human-readable, so '-' to a tty is allowed.
        m2, s2 = os.openpty()
        try:
            r2 = subprocess.run(
                [
                    WFMGEN,
                    "--type",
                    "tone",
                    "--count",
                    "8",
                    "--file-type",
                    "csv",
                    "--output",
                    "-",
                ],
                stdout=s2,
                stderr=subprocess.PIPE,
                cwd=str(tmp_path),
            )
        finally:
            os.close(s2)
            os.close(m2)
        assert r2.returncode == 0, "CSV to a tty should be allowed"

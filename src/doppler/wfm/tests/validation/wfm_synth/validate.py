"""Synth — certification evidence, measured through the binding.

Run directly to regenerate `results.md`, the plots and the CSVs:

    uv run python src/doppler/wfm/tests/validation/wfm_synth/validate.py

`--check` re-renders in memory and diffs against the committed bytes;
`make validate` writes, `make validate-check` checks. Every limit this
records is asserted by
`src/doppler/wfm/tests/test_validation_limits.py`, which runs this same
`build(write=False)`.

The order is the campaign's, not this file's:
`native/inc/doppler/wfm_synth/wfm_synth_core.h` is the SSOT and
`native/tests/wfm_synth/test_wfm_synth_core.c` certifies it in C. This file
measures the same properties through `doppler.wfm._SynthEngine` — the
raw engine the `Synth`/`Segment`/`Composer` ladder is built on — to show
the binding delivers them.

**Why the truths here are numpy's and not doppler's.** The object under
test generates the signals every other doppler object is measured with,
so measuring it with doppler would be the consistency trap
`docs/dev/contributing/validation.md` warns about one level up: a shared
defect between the generator and the analyzer cancels, and both look
right. So a tone's frequency is read off an unwrapped numpy phase, a
PN's quality from its own periodic autocorrelation (an m-sequence's is
exactly -1/L at every non-zero lag, which is arithmetic and not an
opinion), and a shaped spectrum from numpy's FFT. None of it owes
anything to doppler.
"""

from __future__ import annotations

import csv
import sys
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks
from doppler.wfm import Frame, _SynthEngine, rrc_taps

HERE = Path(__file__).resolve().parent
DATA = HERE / "data"
ROOT = repo_root(__file__)
# The ofdm source's noise, measured in C (§2.10): the frames type is reached
# only through the bridge, never by _SynthEngine.
OFDM_HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_wfm_synth_ofdm_noise"
)

R = Report()

FS = 1.0e6
SEED = 5

# Every waveform type the binding's create() accepts, in enum order. Kept as
# a list so a new one cannot be added without a deliberate answer in each
# sweep -- the same reason the C test asserts dp_wfm_synth_bps over the whole
# enum. The enum's tenth, DP_WFM_SYNTH_FRAMES, is not among them: it renders
# only with a frame renderer installed, which the ofdm source's bridge does
# and _SynthEngine cannot, so it is measured through that source (§2.10).
TYPES = [
    "tone",
    "noise",
    "pn",
    "bpsk",
    "qpsk",
    "chirp",
    "bits",
    "symbols",
    "dsss",
]

# A short pattern and a short symbol stream, attached to the two types that
# need one. Deliberately not a power of two long, so a cycling bug that
# happened to align with the block size would still show.
BIT_PATTERN = np.array([1, 0, 1, 1, 0, 0], np.uint8)
SYMBOL_STREAM = np.array([1 + 0j, 1j, -1 + 0j, 0.5 - 0.5j], np.complex64)
DSSS_CODE = np.array([1, 0, 0, 1, 1, 0, 1], np.uint8)

# A pattern (and a dsss chip burst) is sent ONCE, then silence
# (doppler#1718). Every sweep below reads at most 4096 samples, so the
# sources are tiled to 4096 symbols -- one per sample, enough at any sps --
# and a sweep measures the waveform, never the silence after it. Their
# PERIOD is still the short pattern's, which is what the cycle-alignment
# point above is about. §2.8 asks for the bare pattern to show the once.
RUN_SYMBOLS = 4096

# The types whose constellation is unit-modulus -- and so unit power over
# a run the waveform fills -- which §2.1's prose and limit claim.
UNIT_POWER_TYPES = ["tone", "pn", "bpsk", "qpsk", "chirp", "bits", "dsss"]

# The SNR sweep §2.4 runs. 9 dB is the compose test's operating point, and
# the rest spread far enough that a missing 10log10(span) term (the whole
# failure mode) cannot hide inside the Monte-Carlo error.
SNR_SWEEP = [0.0, 3.0, 6.0, 9.0, 12.0, 15.0]
SNR_N = 400_000

# Roll-offs for the pulse-shaping sweep, and the sps values that take each
# of set_rrc's two branches: 2/4/8 are powers of two (the polyphase
# shaper), 3/5 are not (the dense FIR fallback).
BETAS = [0.2, 0.35, 0.5, 0.9]
SPS_POW2 = [2, 4, 8]
SPS_DENSE = [3, 5]


def _csv(path: Path, header: str, rows: list[list[float]]) -> None:
    if not R.write:
        return
    DATA.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as fh:
        fh.write(header + "\n")
        for r in rows:
            fh.write(",".join(f"{v:.10g}" for v in r) + "\n")


def synth(
    wtype: str,
    span: int = 4096,
    once: bool = False,
    modulation: int = 1,
    symbols: int = RUN_SYMBOLS,
    **kw,
) -> _SynthEngine:
    """One engine, with the attachments its type needs.

    Parameters
    ----------
    wtype : str
        A member of `TYPES`.
    span : int, default 4096
        A chirp's sweep length, pinned through `set_chirp_span()` before
        any read. 0 leaves it unpinned. Ignored by the other types.
    once : bool, default False
        Give `bits` the bare `BIT_PATTERN`, sent once and then silent,
        instead of the pattern tiled to `RUN_SYMBOLS`. Ignored by the other
        types.
    modulation : int, default 1
        Bits per symbol of the `bits` pattern. Ignored by the other types.
    symbols : int, default `RUN_SYMBOLS`
        Symbols the `bits` pattern is tiled to. Ignored by the other types.
    **kw
        Overrides for the create arguments.

    Returns
    -------
    _SynthEngine
        Ready to `step()`/`steps()`.
    """
    args = {
        "fs": FS,
        "freq": 0.0,
        "snr": 100.0,
        "sps": 4,
        "pn_length": 9,
        "seed": SEED,
        "f_end": 0.0,
    }
    args.update(kw)
    if wtype == "chirp" and args["f_end"] == 0.0:
        args["f_end"] = 2.0e5
    s = _SynthEngine(type=wtype, **args)
    if wtype == "chirp":
        s.set_chirp_span(span)
    elif wtype == "bits":
        s.set_bits(
            BIT_PATTERN
            if once
            else np.resize(BIT_PATTERN, symbols * modulation),
            modulation,
        )
    elif wtype == "symbols":
        s.set_symbols(SYMBOL_STREAM)
    elif wtype == "dsss":
        # Three unspread preamble periods, then a Frame's bits -- sync 11010,
        # payload 10, CRC-16 -- each spread by the same code; the burst
        # tiled to RUN_SYMBOLS chips, since it is sent once.
        frame = Frame(
            sync=np.array([1, 1, 0, 1, 0], np.uint8),
            payload=np.array([1, 0], np.uint8),
            crc="crc16",
        )
        bits = np.asarray(frame.bits())
        burst = np.concatenate(
            [np.tile(DSSS_CODE, 3), (bits[:, None] ^ DSSS_CODE).ravel()]
        )
        s.set_dsss_chips(np.resize(burst, RUN_SYMBOLS))
    return s


def ifreq(y: np.ndarray, fs: float = FS) -> np.ndarray:
    """Instantaneous frequency in Hz, from the unwrapped phase.

    The external truth §2.6 scores the chirp against: one numpy unwrap and
    one difference, owing nothing to doppler.
    """
    ph = np.unwrap(np.angle(np.asarray(y).astype(np.complex128)))
    return np.diff(ph) / (2.0 * np.pi) * fs


def power(y: np.ndarray) -> float:
    """Mean power, accumulated in double.

    In float32 this is not a detail: a 400k-sample mean of |y|^2 over a
    unit-power signal loses enough precision to move the measured noise
    power by 0.5%, which is ten times the Monte-Carlo error and would have
    been read as a real offset in §2.4.
    """
    z = np.asarray(y).astype(np.complex128)
    return float(np.mean(np.abs(z) ** 2))


@dataclass
class Data:
    """Everything measured, so review/limits read data rather than re-run."""

    type_rows: list[list[str]] = field(default_factory=list)
    unit_power_worst: float = 0.0
    pn_rows: list[list[float]] = field(default_factory=list)
    pn_ideal_exact: bool = False
    qpsk_points: int = 0
    qpsk_unit: float = 0.0
    gray_adjacent: bool = False
    gray_rows: list[list[str]] = field(default_factory=list)
    snr_rows: list[list[float]] = field(default_factory=list)
    snr_worst_rel: float = 0.0
    clean_bytes: int = 0
    noisy_bytes: int = 0
    clean_exact: bool = False
    rrc_power_rows: list[list[float]] = field(default_factory=list)
    rrc_power_worst: float = 0.0
    rrc_oob_rows: list[list[float]] = field(default_factory=list)
    rrc_oob_worst: float = 0.0
    rect_oob: float = 0.0
    chirp_rows: list[list[float]] = field(default_factory=list)
    chirp_worst_dev: float = 0.0
    chirp_envelope: float = 0.0
    chirp_step_swept: float = 0.0
    chirp_steps_swept: float = 0.0
    chirp_step_gap: float = 0.0
    chirp_block_gap: float = 0.0
    chirp_unpinned_swept: float = 0.0
    chirp_unpinned_gap: float = 0.0
    face_rows: list[list[str]] = field(default_factory=list)
    face_identical: list[str] = field(default_factory=list)
    face_differs: list[str] = field(default_factory=list)
    chunk_identical: list[str] = field(default_factory=list)
    chunk_differs: list[str] = field(default_factory=list)
    reset_all: bool = False
    state_rows: list[list[str]] = field(default_factory=list)
    state_all_exact: bool = False
    once_bits: bool = False
    cycle_symbols: bool = False
    unreachable: list[str] = field(default_factory=list)
    accessors_ok: bool = False
    ofdm_rows: list[dict] = field(default_factory=list)
    ofdm_check: list[dict] = field(default_factory=list)


# ── 1. the object ────────────────────────────────────────────────────
def section_object() -> None:
    R.md("## 1. The object")
    R.md()
    R.md(
        "`Synth` is the bottom of the wfmgen ladder: one streaming source "
        "that combines a symbol generator, a carrier and additive noise, "
        "and that every `Segment`, `Timeline` and `Composer` above it is "
        "built out of. The design is "
        "[docs/design/wfmgen.md](../../../../../../docs/design/wfmgen.md); "
        "the API is "
        "`native/inc/doppler/wfm_synth/wfm_synth_core.h`, certified in C by "
        "`native/tests/wfm_synth/test_wfm_synth_core.c`. Neither is restated "
        "here."
    )
    R.md()
    R.md(
        "Measured through `doppler.wfm._SynthEngine`, the raw engine. The "
        "public `Synth` is a thin declarative wrapper over the same core, "
        "so a property proven here holds for the ladder above it. The "
        "wrapper adds one rule of its own: a standalone sweeping chirp must "
        "declare its `span`, because it has no segment to lend one "
        f"({R.ref('step_chirp_emitted_flat_cw')})."
    )
    R.md()


# ── 2. characterisation ──────────────────────────────────────────────
def measure_types(d: Data) -> None:
    R.md("### 2.1 The nine waveform types (C §create)")
    R.md()
    R.md(
        "What each type emits, and the truth it is scored against. Nothing "
        "here is a verdict -- the numbers are in the sections that follow."
    )
    R.md()
    for t in TYPES:
        y = synth(t).steps(4096)
        z = y.astype(np.complex128)
        finite = bool(np.all(np.isfinite(z)))
        if t in UNIT_POWER_TYPES:
            d.unit_power_worst = max(d.unit_power_worst, abs(power(y) - 1.0))
        d.type_rows.append(
            [
                t,
                f"{power(y):.4f}",
                f"{np.max(np.abs(z)):.4f}",
                "yes" if finite else "**no**",
            ]
        )
    R.table(["type", "mean power", "peak |y|", "all finite"], d.type_rows)
    R.md(
        "Every type produces finite samples at a sane level. `noise` sits "
        "at unit power by construction (the amplitude is 1/sqrt(2) per "
        "component); `tone` is exactly 1; the modulated types are 1 "
        "because their constellations are unit-modulus, which is what "
        "makes the SNR reference in §2.4 mean what it says."
    )
    R.md()


def measure_pn(d: Data) -> None:
    R.md("### 2.2 The PN is a maximal-length sequence (C §create)")
    R.md()
    R.md(
        "The header says `pn_length` gives period 2^n - 1 and that poly 0 "
        "looks up the canonical MLS polynomial. The check is the defining "
        "property of an m-sequence rather than a comparison against "
        "another doppler component: its periodic autocorrelation is "
        "exactly `-1/L` at EVERY non-zero lag. A sequence that is merely "
        "pseudo-random would not be, and a wrong tap polynomial gives a "
        "shorter period whose autocorrelation shows a second peak."
    )
    R.md()
    rows = []
    exact = True
    for n in (7, 9, 11):
        L = 2**n - 1
        c = np.real(
            synth("pn", sps=1, pn_length=n).steps(L).astype(np.complex128)
        )
        ac = np.array([float(np.dot(c, np.roll(c, k)) / L) for k in range(L)])
        off = ac[1:]
        ideal = -1.0 / L
        ok = bool(np.allclose(off, ideal, atol=1e-9))
        exact = exact and ok
        rows.append([n, L, ac[0], off.max(), off.min(), ideal])
        d.pn_rows.append([float(n), float(L), float(off.max()), ideal])
    d.pn_ideal_exact = exact
    R.table(
        ["n", "L = 2^n-1", "peak", "off-peak max", "off-peak min", "ideal"],
        [[str(r[0]), str(r[1])] + [f"{v:+.6f}" for v in r[2:]] for r in rows],
    )
    R.md(
        "Every off-peak lag equals `-1/L` to 1e-9, at all three register "
        "lengths -- the sequence is maximal-length, not approximately so."
    )
    R.md()
    _csv(
        DATA / "pn_autocorr.csv",
        "n,L,off_peak_max,ideal",
        d.pn_rows,
    )


def measure_constellation(d: Data) -> None:
    R.md("### 2.3 The constellation, and the Gray label (C §bits map)")
    R.md()
    y = synth("qpsk", sps=1).steps(4000).astype(np.complex128)
    pts = np.unique(np.round(y, 6))
    d.qpsk_points = len(pts)
    d.qpsk_unit = float(np.max(np.abs(np.abs(pts) - 1.0)))
    R.md(
        f"QPSK emits exactly {d.qpsk_points} distinct points, every one of "
        f"unit modulus to {d.qpsk_unit:.2e} -- so the Es/No reference in "
        "§2.4 is referred to a genuinely unit-power symbol."
    )
    R.md()
    R.md(
        "The header is emphatic that one bits->symbol map serves every "
        "order, because a private QPSK copy once put b0 on the I sign and "
        "b1 on the Q sign: the same four points, two labels exchanged, "
        "which scores about half the bits wrong on a working receiver and "
        "produces no visibly odd waveform. `dp_mpsk_constellation` is not "
        "bound in Python, so the identity is certified in C. What Python "
        "can check is the property that makes the map worth having, and it "
        "needs no reference implementation: **adjacent labels differ in "
        "exactly one bit.**"
    )
    R.md()
    pat = np.array([0, 0, 0, 1, 1, 0, 1, 1], np.uint8)
    s = _SynthEngine(type="bits", fs=FS, freq=0.0, snr=100.0, sps=1, seed=1)
    s.set_bits(pat, 2)
    sym = s.steps(4).astype(np.complex128)
    order = [0, 1, 3, 2]  # 00, 01, 11, 10 -- Gray order around the circle
    ang = [float(np.angle(sym[i])) for i in order]
    steps = np.diff(np.unwrap([*ang, ang[0] + 2 * np.pi]))
    d.gray_adjacent = bool(np.allclose(np.abs(steps), np.pi / 2, atol=1e-5))
    for g, z in zip((0, 1, 2, 3), sym):
        d.gray_rows.append([f"{g:02b}", f"{z.real:+.4f}", f"{z.imag:+.4f}"])
    R.table(["bits (MSB first)", "I", "Q"], d.gray_rows)
    R.md(
        "Walking the labels in Gray order -- 00, 01, 11, 10 -- steps a "
        "quarter turn each time"
        + (
            ", so a symbol error between neighbours costs one bit, not two."
            if d.gray_adjacent
            else " **-- it does not, and that is a defect.**"
        )
    )
    R.md()


def measure_snr(d: Data) -> None:
    R.md("### 2.4 The SNR contract (C §A, §B)")
    R.md()
    R.md(
        "The one piece of arithmetic in this object whose failure is "
        "silent: get it wrong and the waveform is still a waveform, at an "
        "SNR nobody asked for. Three references -- `fs`, `esno`, `ebno` -- "
        "and the conversion to noise power over the full rate is "
        "`snr_fs = snr [+ 10log10(bps)] - 10log10(span)`."
    )
    R.md()
    R.md(
        "Scored against that formula evaluated in numpy, never against the "
        "library's own converter. The signal is unit power in every case, "
        "so the expected total is `1 + 10^(-snr_fs/10)` and the residual "
        "is the noise placement alone."
    )
    R.md()
    rows = []
    worst = 0.0
    cases = [
        ("tone", "fs", 8, 1),
        ("bpsk", "fs", 8, 1),
        ("bpsk", "esno", 8, 1),
        ("bpsk", "ebno", 8, 1),
        ("qpsk", "esno", 4, 2),
        ("qpsk", "ebno", 4, 2),
        ("qpsk", "esno", 8, 2),
        ("bits", "esno", 8, 2),
        ("bits", "ebno", 8, 1),
        ("bits", "ebno", 8, 2),
        ("bits", "ebno", 8, 3),
    ]
    for t, mode, sps, bps in cases:
        for snr in SNR_SWEEP:
            y = synth(
                t,
                modulation=bps,
                symbols=SNR_N // sps,
                snr=snr,
                snr_mode=mode,
                sps=sps,
                pn_length=11,
            ).steps(SNR_N)
            got = power(y)
            fsdb = snr - 10 * np.log10(sps)
            if mode == "ebno":
                fsdb += 10 * np.log10(bps)
            elif mode == "fs":
                fsdb = snr
            want = 1.0 + 10 ** (-fsdb / 10.0)
            rel = abs(got - want) / want
            worst = max(worst, rel)
            name = f"bits, {bps} a symbol" if t == "bits" else t
            rows.append([name, mode, sps, snr, got, want, rel])
            d.snr_rows.append([float(sps), snr, got, want, rel])
    d.snr_worst_rel = float(worst)
    R.table(
        ["type", "mode", "sps", "snr dB", "measured P", "expected P", "rel"],
        [
            [
                r[0],
                r[1],
                str(r[2]),
                f"{r[3]:.1f}",
                f"{r[4]:.4f}",
                f"{r[5]:.4f}",
                f"{r[6] * 100:.3f}%",
            ]
            for r in rows
        ],
    )
    R.md(
        f"Worst deviation across all {len(rows)} cases is "
        f"{worst * 100:.2f}%, which is the Monte-Carlo error of a "
        f"{SNR_N}-sample power estimate and not an offset: the standard "
        "error of a noise-power mean is P/sqrt(N), about 0.16% here."
    )
    R.md()
    _csv(
        DATA / "snr_contract.csv",
        "sps,snr_db,measured_power,expected_power,rel_error",
        d.snr_rows,
    )

    R.md("#### The 100 dB clean cutoff")
    R.md()
    R.md(
        "`snr >= 100` skips AWGN entirely, so a clean waveform pays no "
        "noise cost. That boundary is invisible in the samples -- at 99.9 "
        "dB the noise is 1e-10 of the signal, far below float32 resolution "
        "-- so it is measured where it is actually observable: the "
        "serialized state, whose children are presence-flagged."
    )
    R.md()
    d.clean_bytes = int(synth("tone", snr=100.0, sps=8).state_bytes())
    d.noisy_bytes = int(synth("tone", snr=99.9, sps=8).state_bytes())
    clean = synth("tone", snr=100.0, sps=8).steps(4096).astype(np.complex128)
    d.clean_exact = bool(np.all(clean == 1.0 + 0.0j))
    R.table(
        ["snr", "state bytes", "AWGN child"],
        [
            ["100.0 (clean)", str(d.clean_bytes), "absent"],
            ["99.9", str(d.noisy_bytes), "present"],
        ],
    )
    R.md(
        f"The cutoff is a structural switch, not a numerical one: "
        f"{d.noisy_bytes - d.clean_bytes} bytes of AWGN state appear the "
        "moment the requested SNR drops below 100 dB, while the samples on "
        "either side of the boundary are indistinguishable in float32. A "
        "clean tone is exactly `1+0j` at every sample."
    )
    R.md()
    R.md("![Realized noise power against each reference](snr.png)")
    R.md()


def measure_shaping(d: Data) -> None:
    R.md("### 2.5 Pulse shaping: unit power, and the occupied band (C §G)")
    R.md()
    R.md(
        "`set_rrc` scales the caller's taps by sqrt(sps) internally so the "
        "symbol-rate impulse train -- one impulse every sps samples, mean "
        "power 1/sps -- comes back out at unit power. That scaling is what "
        "makes the SNR reference in §2.4 survive shaping, so it is "
        "measured across both of set_rrc's branches: a power-of-two sps "
        "takes the polyphase shaper, anything else the dense FIR."
    )
    R.md()
    rows = []
    worst = 0.0
    for sps in SPS_POW2 + SPS_DENSE:
        branch = "polyphase" if (sps & (sps - 1)) == 0 else "dense FIR"
        for beta in BETAS:
            s = synth("bpsk", sps=sps, pn_length=11)
            s.set_rrc(np.asarray(rrc_taps(beta, sps, 12), np.float32))
            p = power(s.steps(200_000))
            worst = max(worst, abs(p - 1.0))
            rows.append([sps, branch, beta, p])
            d.rrc_power_rows.append([float(sps), beta, p])
    d.rrc_power_worst = float(worst)
    R.table(
        ["sps", "branch", "beta", "mean power"],
        [[str(r[0]), r[1], str(r[2]), f"{r[3]:.4f}"] for r in rows],
    )
    R.md(
        f"Unit power to within {worst * 100:.2f}% everywhere, and the two "
        "branches agree with each other -- the caller passes raw "
        "`rrc_taps()` output and does not scale anything."
    )
    R.md()

    R.md("#### The band the shaping buys")
    R.md()
    R.md(
        "An RRC with roll-off beta occupies `(1+beta) * Rs`. Measured as "
        "the fraction of power outside that edge, from numpy's FFT, with "
        "the unshaped rectangular hold as the control -- without one, a "
        "containment number proves nothing, because any signal contains "
        "most of its power somewhere."
    )
    R.md()
    fs, sps = FS, 8
    rs = fs / sps
    rows = []
    worst_oob = 0.0
    for beta in BETAS:
        s = synth("bpsk", sps=sps, pn_length=11)
        s.set_rrc(np.asarray(rrc_taps(beta, sps, 12), np.float32))
        oob = _oob(s.steps(1 << 16), (1 + beta) * rs / 2, fs)
        worst_oob = max(worst_oob, oob)
        rows.append([beta, (1 + beta) * rs / 2 / 1e3, oob * 100])
        d.rrc_oob_rows.append([beta, oob])
    d.rrc_oob_worst = float(worst_oob)
    d.rect_oob = float(
        _oob(
            synth("bpsk", sps=sps, pn_length=11).steps(1 << 16),
            (1 + 0.35) * rs / 2,
            fs,
        )
    )
    R.table(
        ["beta", "edge (1+b)Rs/2 kHz", "power beyond the edge"],
        [[str(r[0]), f"{r[1]:.2f}", f"{r[2]:.4f}%"] for r in rows]
        + [
            [
                "rect (control)",
                f"{(1 + 0.35) * rs / 2 / 1e3:.2f}",
                f"{d.rect_oob * 100:.4f}%",
            ]
        ],
    )
    R.md(
        f"Shaping confines all but {worst_oob * 100:.4f}% of the power "
        f"inside `(1+beta)*Rs`. The same BPSK stream unshaped leaks "
        f"{d.rect_oob * 100:.1f}% past the same edge -- a rectangular hold "
        "is a sinc in frequency and never stops. That ratio, about "
        f"{d.rect_oob / max(worst_oob, 1e-12):.0f}x, is what the filter is "
        "for."
    )
    R.md()
    R.md("![Shaped spectra against the rectangular control](spectrum.png)")
    R.md()
    _csv(
        DATA / "rrc_containment.csv",
        "beta,out_of_band_fraction",
        d.rrc_oob_rows,
    )


def _oob(y: np.ndarray, edge: float, fs: float) -> float:
    """Fraction of power beyond +/- `edge`, from numpy's FFT."""
    z = np.asarray(y).astype(np.complex128)
    n = len(z)
    p = np.abs(np.fft.fftshift(np.fft.fft(z * np.hanning(n)))) ** 2
    f = np.fft.fftshift(np.fft.fftfreq(n, 1.0 / fs))
    return float(p[np.abs(f) > edge].sum() / p.sum())


def measure_chirp(d: Data) -> None:
    R.md("### 2.6 The chirp sweeps linearly -- when its span is pinned")
    R.md()
    R.md(
        "A linear FM sweep's slope is `(f_end - f_start)/span`, so the "
        "span has to be known before generation. Scored against a "
        "straight-line fit to the instantaneous frequency, which is one "
        "numpy unwrap and one difference."
    )
    R.md()
    rows = []
    worst_dev = 0.0
    env = 0.0
    n = 4096
    for f0, f1 in [(0.0, 2.0e5), (2.0e5, -1.0e5), (-1.5e5, 1.5e5)]:
        y = synth("chirp", span=n, freq=f0, f_end=f1).steps(n)
        y = y.astype(np.complex128)
        inst = ifreq(y)
        x = np.arange(len(inst))
        slope, icept = np.polyfit(x, inst, 1)
        dev = float(np.max(np.abs(inst - (icept + slope * x))))
        worst_dev = max(worst_dev, dev)
        env = max(env, float(np.std(np.abs(y))))
        rows.append([f0 / 1e3, f1 / 1e3, slope, (f1 - f0) / n, dev])
        d.chirp_rows.append([f0, f1, float(slope), (f1 - f0) / n, dev])
    d.chirp_worst_dev = worst_dev
    d.chirp_envelope = env
    R.table(
        ["f_start kHz", "f_end kHz", "slope Hz/sa", "ideal", "max dev Hz"],
        [
            [
                f"{r[0]:+.1f}",
                f"{r[1]:+.1f}",
                f"{r[2]:.4f}",
                f"{r[3]:.4f}",
                f"{r[4]:.2f}",
            ]
            for r in rows
        ],
    )
    R.md(
        f"The slope matches the ideal to four decimals in all three cases, "
        f"up-chirp and down, with at most {worst_dev:.2f} Hz of deviation "
        f"from the straight line across a 200 kHz sweep and an envelope "
        f"standard deviation of {env:.1e} -- a pure FM tone, constant "
        "modulus, as it should be."
    )
    R.md()

    R.md("#### Read three ways, it is one waveform")
    R.md()
    R.md(
        "The span above is pinned by `set_chirp_span()` before the first "
        "read. It used to be taken from the first `steps()` call instead, "
        "and `step()` never took one at all, so the same chirp was three "
        "different waveforms depending on how it was read "
        f"(**{R.ref('step_chirp_emitted_flat_cw')}**, "
        "gh-1115, now fixed). Read the same pinned chirp three ways:"
    )
    R.md()
    kw = {"freq": 0.0, "f_end": 2.0e5}
    one = synth("chirp", span=n, **kw).steps(n)
    e = synth("chirp", span=n, **kw)
    stepd = np.array([e.step() for _ in range(n)], np.complex64)
    e = synth("chirp", span=n, **kw)
    blocks = np.concatenate([e.steps(64) for _ in range(n // 64)])
    sw = lambda y: float(ifreq(y).max() - ifreq(y).min())  # noqa: E731
    d.chirp_steps_swept = sw(one)
    d.chirp_step_swept = sw(stepd)
    d.chirp_step_gap = float(np.max(np.abs(one - stepd)))
    d.chirp_block_gap = float(np.max(np.abs(one - blocks)))
    # and an engine nobody pins: it must not sweep on EITHER path, or the
    # read pattern would be back in charge of the waveform
    ua = synth("chirp", span=0, **kw).steps(n)
    e = synth("chirp", span=0, **kw)
    ub = np.array([e.step() for _ in range(n)], np.complex64)
    d.chirp_unpinned_swept = max(sw(ua), sw(ub))
    d.chirp_unpinned_gap = float(np.max(np.abs(ua - ub)))
    R.table(
        [
            "how the same chirp was read",
            "frequency swept",
            "max diff vs one call",
        ],
        [
            [
                f"`steps({n})`, one call",
                f"{d.chirp_steps_swept / 1e3:.1f} kHz",
                "--",
            ],
            [
                f"`step()` x {n}",
                f"{d.chirp_step_swept / 1e3:.1f} kHz",
                f"{d.chirp_step_gap:.3f}",
            ],
            [
                f"`steps(64)` x {n // 64}",
                f"{sw(blocks) / 1e3:.1f} kHz",
                f"{d.chirp_block_gap:.3f}",
            ],
        ],
    )
    R.md(
        f"All three sweep {d.chirp_steps_swept / 1e3:.1f} kHz and differ "
        f"by at most {max(d.chirp_step_gap, d.chirp_block_gap):.3g} -- bit "
        "for bit. An engine nobody pins does not sweep at all: it holds "
        f"`f_start` on `step()` and `steps()` alike "
        f"({d.chirp_unpinned_swept:.3g} Hz swept, the two reads differing "
        f"by {d.chirp_unpinned_gap:.3g}), so no read pattern can change "
        "it. The public `Synth` refuses that case outright rather than "
        "emit a tone nobody asked for: a sweeping standalone chirp must "
        "declare `span`, and raises on first generation without one."
    )
    R.md()
    R.md("![One chirp, three read patterns](chirp.png)")
    R.md()


def measure_faces(d: Data) -> None:
    R.md("### 2.7 One waveform, two faces (C §steps)")
    R.md()
    R.md(
        "`step()` and `steps()` must be the same waveform, and a block "
        "read must not depend on the block size -- both are what let a "
        "caller swap a streaming loop for a bulk render, and what the "
        "composer relies on when it renders a segment in chunks."
    )
    R.md()
    rows = []
    for t in TYPES:
        a = synth(t).steps(64)
        s = synth(t)
        b = np.array([s.step() for _ in range(64)], np.complex64)
        same_face = bool(np.array_equal(a, b))
        s = synth(t)
        c = np.concatenate([s.steps(16) for _ in range(4)])
        same_chunk = bool(np.array_equal(a, c))
        (d.face_identical if same_face else d.face_differs).append(t)
        (d.chunk_identical if same_chunk else d.chunk_differs).append(t)
        rows.append(
            [
                t,
                "identical" if same_face else "**DIFFERS**",
                "identical" if same_chunk else "**DIFFERS**",
            ]
        )
    d.face_rows = rows
    R.table(["type", "step() vs steps()", "steps(64) vs 4 x steps(16)"], rows)
    R.md(
        f"Bit-for-bit on {len(d.face_identical)} of {len(TYPES)} types, "
        f"both ways -- `chirp` included, now that its span is pinned "
        "before the first read instead of taken from it (§2.6, "
        f"{R.ref('step_chirp_emitted_flat_cw')})."
    )
    R.md()


def measure_state(d: Data) -> None:
    R.md("### 2.8 Reset, and the serialized state")
    R.md()
    ok_reset = True
    for t in TYPES:
        s = synth(t, snr=6.0, snr_mode="fs")
        a = s.steps(128).copy()
        s.reset()
        ok_reset = ok_reset and bool(np.array_equal(a, s.steps(128)))
    d.reset_all = ok_reset
    R.md(
        "`reset()` rewinds every child -- LO phase, AWGN stream, PN "
        "register, shaper delay line -- so the sequence repeats from "
        "sample 0"
        + (
            f". True for all {len(TYPES)} types, with noise on."
            if ok_reset
            else " **-- and it does not.**"
        )
    )
    R.md()
    R.md(
        "The state triplet is the elastic-resume face: a mid-stream "
        "hand-off must resume bit-for-bit into a fresh instance. Split at "
        "200 of 600 samples, with noise on so the RNG has to carry too."
    )
    R.md()
    rows = []
    all_exact = True
    for t in TYPES:
        kw = {"snr": 6.0, "snr_mode": "fs", "freq": 1.0e5}
        ref = synth(t, **kw).steps(600)
        a = synth(t, **kw)
        b = synth(t, **kw)
        part = a.steps(200)
        blob = a.get_state()
        b.steps(200)
        b.set_state(blob)
        cont = b.steps(400)
        exact = bool(np.array_equal(np.concatenate([part, cont]), ref))
        all_exact = all_exact and exact
        rows.append(
            [t, str(len(blob)), "bit-exact" if exact else "**DIVERGED**"]
        )
    d.state_rows = rows
    d.state_all_exact = all_exact
    R.table(["type", "blob bytes", "resume"], rows)
    R.md()
    s = synth("bits", sps=3, once=True)
    y = s.steps(36).astype(np.complex128)
    d.once_bits = bool(np.all(np.abs(y[:18]) > 0.5) and not np.any(y[18:]))
    s = synth("symbols", sps=2)
    y = s.steps(16).astype(np.complex128)
    d.cycle_symbols = bool(np.array_equal(y[:8], y[8:]))
    R.md(
        "A user bit pattern is sent ONCE -- a 6-bit pattern at sps 3 is 18 "
        "samples and then silence, never cycled (doppler#1718) "
        f"({'confirmed' if d.once_bits else '**it is not**'}) -- while a "
        "user symbol stream cycles at exactly `n * sps` samples, a "
        f"4-symbol stream at sps 2 every 8 "
        f"({'confirmed' if d.cycle_symbols else '**it does not**'})."
    )
    R.md()


def measure_accessors(d: Data) -> None:
    R.md("### 2.9 The accessors, and what Python cannot reach")
    R.md()
    e = synth("qpsk", sps=4)
    ok = e.get_wtype() == 4 and e.get_nsps() == 4
    e.set_nsps(2)
    ok = ok and e.get_nsps() == 2
    e.set_nsps(4)
    e.reset()
    ok = ok and e.get_sym_pos() == 0
    for k in range(1, 10):
        e.step()
        ok = ok and e.get_sym_pos() == k % 4
    e.reset()
    e.step()
    ok = ok and abs(abs(e.get_cur_re()) - 0.70710678) < 1e-6
    e.set_cur_re(0.25)
    ok = ok and abs(e.get_cur_re() - 0.25) < 1e-9
    d.accessors_ok = bool(ok)
    R.md(
        "All ten get/set accessors are bound and behave: `sym_pos` counts "
        "0..nsps-1 and wraps, the held symbol reads back as the QPSK leg "
        "+-1/sqrt(2), and an injected value survives the round trip"
        + (". " if ok else " **-- one of these fails.** ")
        + "They had no C coverage at all before this certification "
        f"({R.ref('four_public_entry_points_ten')})."
    )
    R.md()
    d.unreachable = [
        (
            "`dp_wfm_synth_set_dsss_chips` -- installs a pre-assembled burst, "
            "and is bound as `_SynthEngine.set_dsss_chips`."
        ),
        (
            "`dp_wfm_synth_reseed_noise` -- fresh noise per segment repeat, "
            "used by the composer in C."
        ),
        (
            "`dp_wfm_synth_noise_steps` -- renders a segment's off-time gap, "
            "used by the composer in C."
        ),
        (
            "`dp_wfm_synth_snr_over_fs` / `dp_wfm_synth_bps` -- header "
            "inlines; "
            "the conversion they perform is measured end-to-end in §2.4."
        ),
    ]
    R.md(
        "**C-ONLY.** Five entry points the header declares are not on the "
        "Python face. Each is certified in C instead -- the new §C, §D, "
        "§E and §A of `test_wfm_synth_core.c` -- and none is a gap in the "
        "binding except the first:"
    )
    R.md()
    for u in d.unreachable:
        R.md(f"- {u}")
    R.md()


def _ofdm_sweep() -> list[dict]:
    """The C sweep: run and saved when writing, read back otherwise."""
    if R.write:
        rows = harness_blocks(OFDM_HARNESS, "wfm_synth", ROOT)["ofdm_noise"]
        DATA.mkdir(parents=True, exist_ok=True)
        with (DATA / "ofdm_noise.csv").open(
            "w", newline="", encoding="utf-8"
        ) as f:
            w = csv.DictWriter(
                f, fieldnames=list(rows[0]), lineterminator="\n"
            )
            w.writeheader()
            w.writerows(rows)
        return rows
    with (DATA / "ofdm_noise.csv").open(encoding="utf-8") as f:
        return [{k: float(v) for k, v in r.items()} for r in csv.DictReader(f)]


def _ofdm_ok(r: dict) -> bool:
    return (
        abs(r["ppdu_ratio"] - 1.0) < r["tol"]
        and abs(r["gap_ratio"] - 1.0) < r["tol"]
        and r["auto_is_fs"] == 1
    )


def measure_ofdm(d: Data) -> None:
    R.md("### 2.10 The frames type, through the ofdm source")
    R.md()
    R.md(
        "`DP_WFM_SYNTH_FRAMES` plays finished frames from a renderer the "
        "bridge installs; the wfmgen `ofdm` type is its one renderer, an "
        "802.11 PPDU built by `wlan` per frame, then an idle gap. Its frame "
        "and its state are pinned in C (`test_wfm_synth_frames.c`, "
        "`test_wfm_ofdm_bridge.c`): the render is the PPDU `wlan` builds, "
        "each field at unit power over its useful samples, a resume "
        "mid-PPDU byte for byte. What is measured here is its noise: the "
        "contract is AWGN of variance 10^(-snr/10) per complex sample, "
        "referred to the full sampled band and a unit-power frame, in the "
        "PPDU and the gap alike, with `auto` meaning `fs`."
    )
    R.md()
    R.md(
        "**Method, and the prediction it was held to before the first "
        "run.** The harness `native/validation/wfm_synth_ofdm_noise.c` "
        "renders one source twice from one seed, clean and at the cell's "
        "snr; the difference is the noise alone. Its mean power per "
        "complex sample is read by the measure module's "
        "`dp_tonemeas_time_stats()` (2 rms^2 over the interleaved I and Q). "
        "|n|^2 / sigma^2 is exponential with unit mean and variance, so N "
        "samples estimate sigma^2 to a relative standard error of "
        "1/sqrt(N), and a cell passes within 5/sqrt(N). Each part (PPDU, "
        "gap) holds N = 64 frames x 880 M samples: 56320 at M = 1 (2.1 %) "
        "to 450560 at M = 8 (0.74 %). The references it must refuse are "
        "far outside that: in-band (64 M / 52, 2.46 at M = 2), the 20 MHz "
        "channel (M), an Es/N0 per subcarrier (52/64, -19 %). The window "
        "is 0, stated: the default is changing (#3190)."
    )
    R.md()
    d.ofdm_rows = _ofdm_sweep()
    d.ofdm_check = [
        {k: float(v) if k != "auto_is_fs" else int(v) for k, v in r.items()}
        for r in harness_blocks(
            OFDM_HARNESS, "wfm_synth", ROOT, ("--check", "--emit")
        )["ofdm_noise"]
    ]
    R.table(
        [
            "M",
            "snr dB",
            "N per part",
            "PPDU var / sigma^2",
            "gap var / sigma^2",
            "5/sqrt(N)",
            "frame power",
            "SNR over fs, dB",
            "auto = fs",
        ],
        [
            [
                f"{r['m']:.0f}",
                f"{r['snr_db']:.0f}",
                f"{r['n']:.0f}",
                f"{r['ppdu_ratio']:.4f}",
                f"{r['gap_ratio']:.4f}",
                f"{r['tol']:.4f}",
                f"{r['frame_power']:.4f}",
                f"{r['snr_full_band_db']:.2f}",
                "yes" if r["auto_is_fs"] == 1 else "no",
            ]
            for r in d.ofdm_rows
        ],
    )
    worst = max(
        max(abs(r["ppdu_ratio"] - 1), abs(r["gap_ratio"] - 1)) / r["tol"] * 5
        for r in d.ofdm_rows
    )
    R.md(
        f"Every cell is inside its tolerance; the worst is {worst:.1f} "
        "standard errors from 1. The frame power column is the clean "
        "PPDU's mean power with its prefixes and guard interval, and is "
        "information, not a check: the unit-power convention is over each "
        "field's useful samples (pinned at 1e-4 in "
        "`test_wfm_ofdm_bridge.c`), and a prefix copies part of a symbol, "
        "whose power over that part is not the symbol's. The noise is "
        "referred to 1, not to this. The SNR column is what a full-band "
        "meter reads; inside "
        "the occupied 52 of 64 M subcarriers it is 10log10(64 M / 52) "
        "higher. Raw: `data/ofdm_noise.csv`."
    )
    R.md()


def characterise() -> Data:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Measured behaviour, no verdicts. Each heading names the C section "
        "it tracks where there is one; the numbering is this report's own."
    )
    R.md()
    d = Data()
    measure_types(d)
    measure_pn(d)
    measure_constellation(d)
    measure_snr(d)
    measure_shaping(d)
    measure_chirp(d)
    measure_faces(d)
    measure_state(d)
    measure_accessors(d)
    measure_ofdm(d)
    return d


# ── 3. review ────────────────────────────────────────────────────────
def review(d: Data) -> None:
    R.md("## 3. Review -- findings, with verdicts")
    R.md()
    R.find(
        "header_arithmetic_untested",
        "FIXED",
        "**The arithmetic the header calls 'the one place this lives' was "
        "tested by nothing.** `dp_wfm_synth_snr_over_fs` and "
        "`dp_wfm_synth_bps` had zero mentions in every C test in the tree, "
        "and the header's own comment says the failure mode is silent -- "
        "the waveform is still a waveform, at an SNR nobody asked for. "
        "The only thing pinning either was `test_wfm_compose.c`'s "
        "noise-power table, which reaches them one layer up through "
        "`dp_wfm_snr_over_fs` and only for the seven segment-level cases it "
        "lists; the span guard and the whole `bps` enum were outside it. "
        "Closed by §A of `test_wfm_synth_core.c`, against literals derived "
        "by hand from the doc comment -- never by calling the function, "
        "which is the mistake the compose test already had to unlearn. "
        "Sabotage: dropping the `10log10(bps)` term from the Eb/No branch "
        "goes red; so does removing the non-positive span guard.",
    )
    R.find(
        "step_chirp_emitted_flat_cw",
        "FIXED",
        "**`step()` on a chirp emitted a flat CW tone, and an unpinned "
        "chirp's sweep depended on how the caller chunked its reads** "
        "(gh-1115). `dp_wfm_synth_steps()` self-pinned the span to its first "
        "block and `dp_wfm_synth_step()` never pinned, so one configuration "
        "was three waveforms 2.0 apart -- the largest two unit-modulus "
        "signals can differ by -- and a mid-sweep state resume re-pinned "
        "to whatever the resumed instance read first, since the span is "
        "configuration the blob does not carry. The C test missed it "
        "because all three of its chirp cases pinned first. Fixed by "
        "making the span DECLARED: the self-pin is gone, so an unpinned "
        "engine holds `f_start` on both paths; `set_chirp_span` is bound "
        "on `_SynthEngine`; the public `Synth`/`chirp()` take `span=` and "
        "refuse a sweeping standalone chirp without one; a `Segment` "
        "still defaults it to `num_samples`. Now: the three read patterns "
        f"differ by {max(d.chirp_step_gap, d.chirp_block_gap):.3g} (§2.6), "
        "chirp joins the step()/steps() and resume tables (§2.7, §2.8). "
        "Sabotage: restoring the self-pin in `dp_wfm_synth_steps()` turns the "
        "C unpinned-parity case and the §2.6 limit red.",
    )
    R.find(
        "four_public_entry_points_ten",
        "FIXED",
        "**Four public entry points and all ten accessors had zero C "
        "coverage.** `dp_wfm_synth_set_dsss_chips`, "
        "`dp_wfm_synth_reseed_noise` "
        "and the five get/set pairs were mentioned in no C test anywhere "
        "in the tree; `dp_wfm_synth_noise_steps` was reachable only through "
        "`test_wfm_compose.c`, so the object's own claims about it -- "
        "seamless continuation, exact zeros for a clean synth -- were "
        "certified only as a side effect of testing the composition. "
        "Closed by §C, §D, §E and §F. Each was proven by sabotage: "
        "`set_dsss_chips` borrowing instead of copying, `reseed_noise` "
        "doing nothing, `set_sym_pos` doing nothing -- all now red.",
    )
    R.find(
        "auto_resolved_twice",
        "BY DESIGN",
        "**`create()` and the composer resolve `auto` differently for "
        "dsss, and they must.** `dp_wfm_synth_create` resolves an `auto` SNR "
        "mode to fs for a DSSS source while `dp_wfm_snr_over_fs` resolves the "
        "same source to Es/No. That reads as drift and is not: the codes "
        "that set the spreading factor attach AFTER create(), so the "
        "generator cannot refer a data-symbol Es/N0 to fs and the composer "
        "can. Both files document it; nothing asserted it, so the two "
        "silently agreeing would have moved every bundled DSSS source's "
        "noise by 10log10(sf*sps) with no test objecting. Now pinned by "
        "§B, which measures a codeless dsss synth's noise power (its "
        "output IS the noise term) against the fs answer and against the "
        "Es/No one it must not give.",
    )
    R.find(
        "noise_steps_defends_dead_path",
        "GAP",
        "**`noise_steps` matches `steps()`'s AWGN chunking to defend "
        "against a code path that no longer exists, and nothing would "
        "catch its return** (gh-1114). The chunk size is justified in "
        "comment by the vectorized AWGN generator not being "
        "block-boundary invariant -- but that generator was removed in "
        "gh-690, leaving a scalar per-sample loop that is invariant by "
        "construction. Measured: sabotaging `CH` from 2048 to 1024 and "
        "rebuilding leaves §E green, on a 3000-sample gap chosen to cross "
        "the boundary. It was the only sabotage in the pass that did not "
        "go red. The chunking is correct and should stay -- `awgn_core.c` "
        "argues the vectorised path is worth restoring -- but if it "
        "returns, this property becomes load-bearing and is ungated, and "
        "gh-690's own post-mortem records that the last time these two "
        "paths disagreed 'nothing noticed'.",
    )
    R.find(
        "bits_symbol_map_identity_library",
        "C-ONLY",
        "**The bits->symbol map's identity with the library's is certified "
        "in C.** `dp_mpsk_constellation` is not bound in Python, so the claim "
        "that Synth's mapping IS the library's -- the one "
        "`dp_ber_score()` inverts -- cannot be asked from here. It matters "
        "because the failure is invisible: a private QPSK copy put b0 on "
        "the I sign and b1 on the Q, which is the same four points with "
        "two labels exchanged and scores about half the bits wrong on a "
        "working receiver. Certified by the 'bits->symbol map is the "
        "LIBRARY's, at every order' section of `test_wfm_synth_core.c`. "
        "§2.3 measures the property that survives the language boundary: "
        "adjacent labels differ in one bit.",
    )
    R.find(
        "wfm_ofdm_inventory_pins_added",
        "FIXED",
        "**The ofdm source's ranges were held only on their refused "
        "side, and two of its claims by nothing.** Reading "
        "`wfm_compose.h` and `wfm_synth_core.h` against "
        "`test_wfm_ofdm_bridge.c` and `test_wfm_synth_frames.c`: the "
        "window's 80 M cap, scrambler_init's 1 to 127 and M's 128 each "
        "had a row one past the edge and none at it, so a window cap that "
        "forgot the M passed every row; `dp_wfm_ofdm_fs_error`'s answer "
        "for another type was never asked; and the renderer's unit-power "
        "contract was assumed by the gap test, not measured. Closed in "
        "`test_wfm_ofdm_bridge.c` (window 160 builds and 161 is refused "
        "at M = 2; 1 and 127; M = 128 builds; the fs rule on another type "
        "and on a refused source; each field at unit power over its "
        "useful samples to 1e-4). Sabotage of `wfm_synth_bridge.c`, each "
        "red: the cap without M and off by one, 1 and 127 refused, 128 "
        "refused, the fs rule skipping its type or its own rules, the "
        "frame scaled by 1.0001.",
    )
    R.find(
        "ofdm_fs_rules_header_short",
        "FIXED",
        "**The header's sample-rate rules for an ofdm source named three "
        "of four.** `dp_wfm_ofdm_fs_error`'s brief and the `bandwidth` "
        "doc said fs is an integer multiple of the bandwidth; the code "
        "also refuses a multiple above 128 (`DP_WLAN_OVERSAMPLE_MAX`), and "
        "takes a bandwidth of 0 as 20 MHz, the default. Both docs state "
        "the two. A NaN bandwidth is garbage in, garbage out, and is "
        "neither documented nor pinned (the owner's ruling).",
    )
    R.find(
        "bit_field_bytes_not_bits",
        "CONFIRMED",
        "**A `bytes` value on a source bit field is stored byte for byte, "
        "so a byte above 1 is not a bit.** The binding's generated "
        "`_attach_bytes` copies a `bytes` object as it is, while a list "
        "or an array maps each element to `v != 0`. Measured on this "
        "build: `data`, `fill`, `acq_code`, `data_code` and `mac_header` "
        "each store `bytes([8, 0, 8, 8])` as `[8, 0, 8, 8]`; on "
        "type=bits that data renders as all zeros, a silently wrong "
        "waveform; a `mac_header` given as `bytes.fromhex(...)` is "
        "accepted at construction and refused only at render, by its "
        "length (24 octets arrive as 24 bits). The coercer is jm's, so "
        "the fix is upstream: just-makeit#2696, tracked here as #3194.",
    )
    R.find(
        "frames_type_not_on_synth_engine",
        "BY DESIGN",
        "**`DP_WFM_SYNTH_FRAMES`, the enum's tenth type, is not on "
        "`_SynthEngine`, and the public faces cover it.** The type plays "
        "only with a frame renderer installed, which the bridge does for "
        "an ofdm source and the raw engine cannot; `_SynthEngine` is "
        "private (not in `doppler.wfm.__all__`), and this report measures "
        "through it, so its per-type sweeps (§2.1 to §2.9) cover the nine "
        'it accepts. The public `Synth` and `Composer` take `type="ofdm"`, '
        "and `src/doppler/wfm/tests/test_ofdm_source.py` holds what they "
        "render to `Wlan.ppdu` on every face (Synth, Composer, the CLI). "
        "The type itself is certified in C (`test_wfm_synth_frames.c`: its "
        "state, refusals and resume) and its noise measured in §2.10.",
    )


# ── 4. limits ────────────────────────────────────────────────────────
def limits(d: Data) -> None:
    R.md("## 4. Limits -- the certified envelope")
    R.md()
    R.md(
        "Claims a caller may rely on. A failure here is a regression, not "
        "a new finding. Every one is asserted by "
        "`src/doppler/wfm/tests/test_validation_limits.py`."
    )
    R.md()
    R.limit(
        all(r[3] == "yes" for r in d.type_rows),
        "every one of the nine waveform types produces finite samples",
    )
    R.limit(
        d.unit_power_worst < 1e-3,
        "the unit-modulus types ("
        + ", ".join(UNIT_POWER_TYPES)
        + f") deliver unit power over the whole run, to "
        f"{d.unit_power_worst:.1e} -- a source that ran dry reads low",
    )
    R.limit(
        d.pn_ideal_exact,
        "the PN is maximal-length: its periodic autocorrelation is -1/L at "
        "every non-zero lag, to 1e-9, at register lengths 7, 9 and 11",
    )
    R.limit(
        d.qpsk_points == 4 and d.qpsk_unit < 1e-6,
        "QPSK emits exactly four points, all of unit modulus",
    )
    R.limit(
        d.gray_adjacent,
        "the bit->symbol map is Gray: adjacent labels are a quarter turn "
        "apart, so a neighbour error costs one bit",
    )
    R.limit(
        d.snr_worst_rel < 0.01,
        f"realized noise power matches snr [+10log10(bps)] -10log10(span) "
        f"to {d.snr_worst_rel * 100:.2f}% across all three references, "
        "every sps and a 15 dB sweep",
    )
    R.limit(
        d.clean_exact and d.noisy_bytes > d.clean_bytes,
        "snr >= 100 dB builds no AWGN child at all and a clean tone is "
        "exactly 1+0j; one tenth of a dB below, the child is there",
    )
    R.limit(
        d.rrc_power_worst < 0.01,
        f"RRC shaping delivers unit transmit power to "
        f"{d.rrc_power_worst * 100:.2f}%, on BOTH branches -- the caller "
        "passes raw rrc_taps() and scales nothing",
    )
    R.limit(
        d.rrc_oob_worst < 0.001,
        f"shaping confines all but {d.rrc_oob_worst * 100:.4f}% of the "
        "power inside (1+beta)*Rs",
    )
    R.limit(
        d.rect_oob > 0.05,
        f"the unshaped rectangular hold leaks {d.rect_oob * 100:.1f}% past "
        "the same edge -- the containment above is a property of the "
        "filter, not of any signal (the control)",
    )
    R.limit(
        d.chirp_worst_dev < 1.0,
        f"a pinned chirp's instantaneous frequency is linear to "
        f"{d.chirp_worst_dev:.2f} Hz across a 200 kHz sweep, up and down",
    )
    R.limit(
        d.chirp_envelope < 1e-6,
        "and it holds a constant envelope -- a pure FM tone",
    )
    R.limit(
        d.chirp_step_gap == 0.0 and d.chirp_block_gap == 0.0,
        "a pinned chirp read by one steps(), by step() and in 64-sample "
        "blocks is one waveform, bit for bit "
        f"({R.ref('step_chirp_emitted_flat_cw')})",
    )
    R.limit(
        d.chirp_unpinned_gap == 0.0 and d.chirp_unpinned_swept < 1.0,
        "an unpinned chirp does not sweep on either read path, so the read "
        "pattern cannot choose its span",
    )
    R.limit(
        not d.face_differs,
        "step() and steps() are bit-for-bit identical on every type",
    )
    R.limit(
        not d.chunk_differs,
        "and a block read is independent of the block size on every type",
    )
    R.limit(
        d.reset_all,
        "reset() rewinds every child, so all nine types repeat from sample "
        "0 with noise on",
    )
    R.limit(
        d.state_all_exact,
        "a mid-stream state hand-off resumes bit-for-bit in a fresh "
        "instance, for every type that has one",
    )
    R.limit(
        d.once_bits and d.cycle_symbols,
        "a user bit pattern is sent once (n * sps samples, then silence); a "
        "user symbol stream cycles at exactly n * sps samples",
    )
    R.limit(
        d.accessors_ok,
        "all ten accessors are bound and behave: sym_pos counts and wraps, "
        "the held symbol reads back, an injected value survives",
    )
    R.limit(
        bool(d.ofdm_rows)
        and all(_ofdm_ok(r) for r in d.ofdm_rows)
        and all(_ofdm_ok(r) for r in d.ofdm_check),
        "an ofdm source's noise is 10^(-snr/10) per sample over the full "
        "band, within 5/sqrt(N), in the PPDU and the gap, at M = 1 to 8 "
        "and 0 to 30 dB, and auto renders as fs",
        by="validate_wfm_synth_ofdm_noise --check (ctest); §2.10",
        control="the in-band reference reads 52 / (64 M), 0.41 at M = 2",
        red="snr referred to the 20 MHz channel: 0.498; per subcarrier: "
        "0.809; auto not forced to fs: DIFF",
    )
    R.limit(
        len(d.unreachable) == 4,
        "four header entry points are not on the Python face and are "
        "certified in C instead -- counted, so one quietly appearing or "
        "vanishing is a change",
    )


# ── plots ────────────────────────────────────────────────────────────
def plots(d: Data) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    # 1. the SNR contract
    fig, ax = plt.subplots(figsize=(7, 4))
    for sps, mode, bps, style in [
        (8, "fs", 1, "o-"),
        (8, "esno", 1, "s-"),
        (4, "ebno", 2, "^-"),
    ]:
        got, want = [], []
        for snr in SNR_SWEEP:
            t = "qpsk" if bps == 2 else "bpsk"
            y = synth(t, snr=snr, snr_mode=mode, sps=sps, pn_length=11).steps(
                SNR_N
            )
            got.append(power(y) - 1.0)
            fsdb = snr if mode == "fs" else snr - 10 * np.log10(sps)
            if mode == "ebno":
                fsdb += 10 * np.log10(bps)
            want.append(10 ** (-fsdb / 10.0))
        ax.plot(
            SNR_SWEEP,
            10 * np.log10(got),
            style,
            label=f"{mode}, sps={sps} (measured)",
        )
        ax.plot(SNR_SWEEP, 10 * np.log10(want), "k:", lw=1)
    ax.set_xlabel("requested SNR (dB)")
    ax.set_ylabel("realized noise power (dB)")
    ax.set_title("Every SNR reference lands where its formula says")
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "snr.png", dpi=110)
    plt.close(fig)

    # 2. the shaped spectrum, with the rect control
    fig, ax = plt.subplots(figsize=(7, 4))
    sps = 8
    rs = FS / sps
    n = 1 << 16
    f = np.fft.fftshift(np.fft.fftfreq(n, 1.0 / FS)) / 1e3
    for beta in BETAS:
        s = synth("bpsk", sps=sps, pn_length=11)
        s.set_rrc(np.asarray(rrc_taps(beta, sps, 12), np.float32))
        z = s.steps(n).astype(np.complex128)
        p = np.abs(np.fft.fftshift(np.fft.fft(z * np.hanning(n)))) ** 2
        ax.plot(f, 10 * np.log10(p / p.max()), lw=1, label=f"beta={beta}")
        ax.axvline((1 + beta) * rs / 2 / 1e3, color="k", ls=":", lw=0.6)
    z = synth("bpsk", sps=sps, pn_length=11).steps(n).astype(np.complex128)
    p = np.abs(np.fft.fftshift(np.fft.fft(z * np.hanning(n)))) ** 2
    ax.plot(f, 10 * np.log10(p / p.max()), "k--", lw=1, label="rect (control)")
    ax.set_xlim(-250, 250)
    ax.set_ylim(-100, 5)
    ax.set_xlabel("frequency (kHz)")
    ax.set_ylabel("PSD (dB, normalised)")
    ax.set_title("RRC confines the band; a rectangular hold does not")
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "spectrum.png", dpi=110)
    plt.close(fig)

    # 3. the chirp, read three ways
    fig, ax = plt.subplots(figsize=(7, 4))
    n = 4096
    kw = {"freq": 0.0, "f_end": 2.0e5}
    one = synth("chirp", span=n, **kw).steps(n)
    e = synth("chirp", span=n, **kw)
    stepd = np.array([e.step() for _ in range(n)], np.complex64)
    e = synth("chirp", span=n, **kw)
    blocks = np.concatenate([e.steps(64) for _ in range(n // 64)])
    # identical curves, so each is drawn thinner than the last to stay visible
    for y, lab, style in [
        (one, f"steps({n}) -- one call", {"lw": 5, "alpha": 0.4}),
        (blocks, f"steps(64) x {n // 64}", {"lw": 2.5}),
        (stepd, f"step() x {n}", {"lw": 1, "ls": "--", "color": "k"}),
    ]:
        ax.plot(ifreq(y) / 1e3, label=lab, **style)
    ax.set_xlabel("sample")
    ax.set_ylabel("instantaneous frequency (kHz)")
    ax.set_title(
        "One pinned chirp, three read patterns, one waveform "
        f"({R.number('step_chirp_emitted_flat_cw')})"
    )
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "chirp.png", dpi=110)
    plt.close(fig)


# ── build ────────────────────────────────────────────────────────────
def build(write: bool = True) -> Report:
    """Measure everything and render the report.

    `write=False` is the pytest path: every measurement still runs, so
    every limit is genuinely exercised, but nothing is written into the
    repo.
    """
    global R
    R = Report(write=write)
    if write:
        DATA.mkdir(parents=True, exist_ok=True)
    section_object()
    d = characterise()
    review(d)
    limits(d)
    R.executive(
        "Synth",
        source=(
            "Generated by `validate.py` in this folder. Sections 2.1 to 2.9 "
            "are measured from the C implementation through its binding, "
            "`doppler.wfm._SynthEngine`; section 2.10 is measured in C by "
            "`native/validation/wfm_synth_ofdm_noise.c`, because the frames "
            "type is not on that binding. Nothing is modelled. Re-run to "
            "regenerate."
        ),
        takeaways=[
            "**A chirp's span is declared, never read off the caller.** "
            "Pinned, it is one waveform however it is read -- one call, "
            "step() or 64-sample blocks, bit for bit. A standalone `Synth` "
            "that sweeps must say `span=` and raises without it; a "
            "`Segment` lends its `num_samples` (§2.6, "
            f"{R.ref('step_chirp_emitted_flat_cw')}, gh-1115).",
            "**The SNR you ask for is the SNR you get, in all three "
            "references.** Realized noise power tracks "
            "`snr [+10log10(bps)] -10log10(span)` to "
            f"{d.snr_worst_rel * 100:.2f}% across a 15 dB sweep -- but "
            "`esno` and `ebno` differ by 10log10(bps), so on QPSK they are "
            "3.01 dB apart. Name the reference (§2.4).",
            "**`snr >= 100` is a cost switch, not an accuracy one.** It "
            "builds no AWGN child at all; one tenth of a dB below, it "
            "does. The samples on either side are indistinguishable in "
            f"float32, so the boundary shows up as {d.noisy_bytes} vs "
            f"{d.clean_bytes} bytes of state, not as visible noise (§2.4).",
            "**Pass `rrc_taps()` output raw.** The sqrt(sps) scaling is "
            f"internal and delivers unit power to "
            f"{d.rrc_power_worst * 100:.2f}% on both shaping branches, so "
            "an SNR set before shaping still means what it said. The "
            f"filter confines all but {d.rrc_oob_worst * 100:.4f}% of the "
            f"power to (1+beta)*Rs, against {d.rect_oob * 100:.1f}% "
            "leaking past the same edge unshaped (§2.5).",
            "**Every type is safe to chunk.** step() equals steps(), a "
            "block read is independent of block size and a mid-stream "
            "state hand-off resumes bit-for-bit on all nine -- which is "
            "what lets a render be split across calls, threads or "
            "processes (§2.7, §2.8).",
            "**An ofdm source's snr is per sample over the full band.** "
            "Its noise variance is 10^(-snr/10) at every oversampling, in "
            "the PPDU and the gap, so the SNR inside the occupied "
            "subcarriers is 10log10(64 M / 52) higher; `auto` is `fs` "
            "(§2.10).",
            "**The evidence is younger than the object.** The SNR "
            "conversion the header calls its single source of truth, four "
            "more public entry points and all ten accessors were tested by "
            "nothing until this certification; the chirp defect had been "
            "reachable from the public API the whole time "
            f"({R.ref('header_arithmetic_untested')}, "
            f"{R.ref('step_chirp_emitted_flat_cw')}, "
            f"{R.ref('four_public_entry_points_ten')}).",
        ],
    )
    if write:
        plots(d)
    R.summary(
        "\n- Raw sweeps: `data/snr_contract.csv`, "
        "`data/rrc_containment.csv`, `data/pn_autocorr.csv`, "
        "`data/ofdm_noise.csv`"
    )
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))

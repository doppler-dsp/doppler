"""Frame — certification evidence, measured through the binding.

Run directly to regenerate `results.md` and the CSVs:

    uv run python src/doppler/wfm/tests/validation/wfm_frame/validate.py

`--check` re-renders in memory and diffs against the committed bytes;
`make validate` writes, `make validate-check` checks. Every limit this
records is asserted by
`src/doppler/wfm/tests/test_validation_limits.py`.

The order is the campaign's: `native/inc/doppler/wfm/wfm_frame.h` is the SSOT
and `native/tests/test_wfm_frame.c` certifies it in C. This file
measures the same properties through `doppler.wfm.FrameDesc`.

**The question this object exists to answer is whether it is generic**,
and the header stakes the design on it: a stage's kind is an open
`uint32_t` so that "a mission that is not CCSDS" is a configuration
rather than a pull request against the header. That is a claim, and §2.1
and §2.2 measure it: arbitrary frames that contain nothing CCSDS at all
build and self-check, and a CCSDS CADU is then shown to be one
configuration of the same machinery rather than its shape. §2.4 measures
where the claim stops.

**`bits(count)` counts FRAMES, not bits.** Passing a bit count asks for
that many copies of the frame; every call here asks for exactly one. The
PN limit is what caught it -- a 31-bit m-sequence materialised 31 times
has 496 ones rather than 16, and §2.1 and §2.3 were quietly measuring
multi-frame buffers until the arithmetic disagreed.

Truths here are arithmetic and structure -- a frame's length is the sum
of its fields, an m-sequence over a full period has exactly `2^(n-1)`
ones -- not another doppler path that could share the same mistake.
"""

from __future__ import annotations

import binascii
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import numpy as np

from doppler.ccsds import asm_bits
from doppler.examples.ccsds_uplink_demo import describe_uplink
from doppler.tests._repo import repo_root
from doppler.tests._validation_common import Report, cli
from doppler.wfm import (
    STAGE_CONV,
    STAGE_CRC16,
    STAGE_INTERLEAVE,
    STAGE_RANDOMISE,
    STAGE_RS,
    STAGE_USER,
    Ccsds415Frame,
    Composer,
    FrameDesc,
    Gold,
    Segment,
    field_bits,
)

HERE = Path(__file__).resolve().parent
DATA = HERE / "data"
ROOT = repo_root(__file__)

R = Report()

CRC_BITS = 16


def _csv(path: Path, header: str, rows: list[list[float]]) -> None:
    if not R.write:
        return
    DATA.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as fh:
        fh.write(header + "\n")
        for r in rows:
            fh.write(",".join(f"{v:.10g}" for v in r) + "\n")


def octets(n: int) -> np.ndarray:
    """`n` octets of deterministic payload, as unpacked bits."""
    return np.unpackbits(
        np.array([(i * 29 + 5) & 0xFF for i in range(n)], np.uint8)
    ).astype(np.uint8)


def plain_frame(sync: list[int], payload_octets: int, crc: bool = True):
    """sync | payload | CRC — a frame with nothing CCSDS in it."""
    d = FrameDesc()
    d.add_field("sync", np.array(sync, np.uint8))
    d.add_field("payload", octets(payload_octets))
    if crc:
        d.add_derived("crc", CRC_BITS)
        d.add_stage(STAGE_CRC16, first_field=1, n_fields=2)
    d.build()
    return d


@dataclass
class Data:
    """Everything measured, so review/limits read data rather than re-run."""

    plain_rows: list[list[str]] = field(default_factory=list)
    plain_all_build: bool = False
    plain_len_exact: bool = False
    cover_excludes_sync: bool = False
    cadu_bits: int = 0
    cadu_asm_bits: int = 0
    cadu_stage_starts: list[int] = field(default_factory=list)
    cadu_skips_marker: bool = False
    uplink_spans: list[tuple[int, int]] = field(default_factory=list)
    uplink_ends_clear: bool = False
    uplink_singles: int = 0
    uplink_doubles_taken: int = -1
    flip_rows: list[list[str]] = field(default_factory=list)
    flips_all_caught: bool = False
    no_crc_is_minus_one: bool = False
    noise_never_passes: bool = False
    seq_rows: list[list[str]] = field(default_factory=list)
    dotted_starts_high: bool = False
    pn_is_maximal: bool = False
    gold_uses_both: bool = False
    user_kind_accepted: bool = False
    user_kind_unbuildable: bool = False
    user_above_builtins: bool = False
    tiles_exactly: bool = False
    all_bits_binary: bool = False
    code_last_right: bool = False
    after_code_refused: bool = False
    rate_needs_code: bool = False
    rate_by_name: bool = False
    counts_right: bool = False
    count_under_crc: bool = False
    count_refused: bool = False
    unreachable: list[str] = field(default_factory=list)
    period_matches: bool = False
    period_checks: bool = False
    stream_matches: bool = False
    read_unbuilt: bool = False
    bits_refused: bool = False


# ── 1. the object ────────────────────────────────────────────────────
def section_object() -> None:
    R.md("## 1. The object")
    R.md()
    R.md(
        "`FrameDesc` is a frame as a DESCRIPTION -- an ordered list of "
        "fields, and a list of transforms each of which declares the span "
        "of fields it covers. The design is "
        "[docs/design/frame-description.md]"
        "(../../../../../../docs/design/frame-description.md); "
        "the API is `native/inc/doppler/wfm/wfm_frame.h`, certified in C by "
        "`native/tests/test_wfm_frame.c`. Neither is restated here."
    )
    R.md()


# ── 2. characterisation ──────────────────────────────────────────────
def measure_generic(d: Data) -> None:
    R.md("### 2.1 The representation is generic, and that is measurable")
    R.md()
    R.md(
        "The header stakes the design on this: a stage's kind is an open "
        '`uint32_t` so that *"a mission that is not CCSDS" is a '
        "configuration rather than a pull request against this header*. "
        "The first half of the claim is that an ordinary frame -- an "
        "arbitrary sync word, an arbitrary payload, a check -- needs "
        "nothing from CCSDS to exist. Six of them, across three sync "
        "lengths that are not any standard's:"
    )
    R.md()
    ok, exact, cover = True, True, True
    for sync in ([1, 0, 1, 1, 0, 0, 1, 0], [1, 1, 1, 1], [0, 1] * 12):
        for n_oct in (4, 16):
            f = plain_frame(sync, n_oct)
            bits = np.asarray(f.bits(1))  # ONE frame
            want = len(sync) + n_oct * 8 + CRC_BITS
            good = f.crc_ok(bits) == 1
            ok = ok and good
            exact = exact and f.nbits == want
            # the CRC's cover starts AFTER the sync -- declared, not
            # inherited from whatever ran before it
            cover = cover and f.stage_first(0) == len(sync)
            d.plain_rows.append(
                [
                    f"{len(sync)}",
                    f"{n_oct * 8}",
                    str(int(f.nbits)),
                    str(want),
                    f"{f.stage_first(0)}.."
                    f"{f.stage_first(0) + f.stage_bits(0)}",
                    "1" if good else "**0**",
                ]
            )
    d.plain_all_build, d.plain_len_exact = ok, exact
    d.cover_excludes_sync = cover
    # `bits(count)` counts FRAMES: n frames is exactly n copies of one, and
    # every emitted bit is 0/1. Pinned because getting it wrong is silent --
    # a bit count passed here materialises that many frames and the result
    # still looks like a bit array (it is what this validator did first).
    f = plain_frame([1, 0, 1, 1, 0, 0, 1, 0], 4)
    one = np.asarray(f.bits(1))
    three = np.asarray(f.bits(3))
    d.tiles_exactly = bool(
        one.size == f.nbits
        and three.size == 3 * f.nbits
        and np.array_equal(three, np.tile(one, 3))
    )
    d.all_bits_binary = bool(np.all((three == 0) | (three == 1)))
    R.table(
        [
            "sync bits",
            "payload bits",
            "nbits",
            "expected",
            "CRC covers",
            "crc_ok",
        ],
        d.plain_rows,
    )
    R.md(
        "Every one builds, is exactly `sync + payload + 16` bits long, and "
        "passes its own check. The cover column is the load-bearing part: "
        "the CRC starts at the sync's end because the description SAYS so, "
        "not because it inherited what ran before it."
    )
    R.md()


def measure_cadu(d: Data) -> None:
    R.md("### 2.2 CCSDS is one configuration of it, not its shape")
    R.md()
    R.md(
        "The other half of the claim. The same three calls that made a "
        "plain frame make a CADU -- an attached sync marker, a "
        "Reed-Solomon outer code and a randomiser -- by declaring "
        "different covers."
    )
    R.md()
    asm = asm_bits()
    f = FrameDesc()
    f.add_field("asm", asm)
    f.add_field("data", octets(223))
    f.add_derived("parity", 32 * 8)
    f.add_stage(STAGE_RS, first_field=1, n_fields=2, depth=1)
    f.add_stage(STAGE_RANDOMISE, first_field=1, n_fields=2)
    f.build()
    n_st = f.n_stages()
    d.cadu_bits = int(f.nbits)
    d.cadu_asm_bits = len(asm)
    d.cadu_stage_starts = [int(f.stage_first(s)) for s in range(n_st)]
    d.cadu_skips_marker = all(
        s == d.cadu_asm_bits for s in d.cadu_stage_starts
    )
    R.table(
        ["stage", "kind", "first bit", "bits covered"],
        [
            [
                str(s),
                ["crc16", "rs", "randomise"][[STAGE_RS, STAGE_RANDOMISE][s]],
                str(f.stage_first(s)),
                str(f.stage_bits(s)),
            ]
            for s in range(n_st)
        ],
    )
    R.md(
        f"{d.cadu_bits} bits: a {d.cadu_asm_bits}-bit marker followed by "
        f"{d.cadu_bits - d.cadu_asm_bits} bits of coded, randomised frame. "
        "**Both stages start at the marker's end**, which is the property "
        "the whole representation exists for: in a CADU the marker is "
        "covered by the inner code and by neither the outer code nor the "
        'randomiser, and a stage that inherited "everything before me" '
        'could not say that. A chain of optional transforms over "the '
        'frame" is right at three boundaries and wrong at the fourth -- '
        "wrong in the direction that still encodes, still decodes against "
        "itself, and syncs to nothing."
    )
    R.md()


def measure_uplink(d: Data) -> None:
    R.md(
        "**The coded uplink frame** of CCSDS 231.0-B-4 is another: a start "
        "sequence, a frame with its CRC, the fill, the BCH code's bits and a "
        "tail. This is the description of "
        "`src/doppler/examples/ccsds_uplink_demo.py`, for 21 octets."
    )
    R.md()
    frame = octets(21)
    f = describe_uplink(frame)
    names = ["CRC-16", "randomiser, `depth=3`", "BCH"]
    spans = [(int(f.stage_first(s)), int(f.stage_bits(s))) for s in range(3)]
    R.table(
        ["stage", "first bit", "bits covered"],
        [[names[i], str(a), str(b)] for i, (a, b) in enumerate(spans)],
    )
    sent = f.bits(1).copy()
    start, words = spans[2][0], spans[2][1] // 64
    d.uplink_spans = spans
    d.uplink_ends_clear = (
        np.packbits(sent[:start]).tobytes().hex() == "eb90"
        and np.packbits(sent[start + 64 * words :]).tobytes().hex()
        == "c5c5c5c5c5c5c579"
    )
    right = 0
    for i in range(63):  # each position, in every codeword at once
        got = sent.copy()
        got[start + 64 * np.arange(words) + i] ^= 1
        r = f.check(got)
        back = f.deframe(got)[start : start + frame.size]
        right += (
            bool(r.passed)
            and r.symbols == words
            and bool((back == frame).all())
        )
    d.uplink_singles = right
    taken = 0
    for w in range(words):
        for i in range(62):
            got = sent.copy()
            got[[start + 64 * w + i, start + 64 * w + 62]] ^= 1
            taken += f.check(got).passed == 1
    d.uplink_doubles_taken = taken
    R.md(
        f"The start sequence and the tail are in no cover. With one error in "
        f"each of the {words} codewords the frame comes back at {right} of 63 "
        f"positions, and with two in one codeword {taken} of {62 * words} "
        "frames pass. The code by itself has "
        "[its own report](../../../../coding/tests/validation/bch_codec/"
        "results.md)."
    )
    R.md()


def measure_check(d: Data) -> None:
    R.md("### 2.3 The check needs no payload truth")
    R.md()
    R.md(
        "What makes a frame error rate measurable on a real capture: the "
        "check reads the description and the received bits and nothing "
        "else. So it works where no truth exists, and unlike a "
        "self-referenced EVM it still catches a false lock, because a "
        "rotated constellation fails rather than looking clean."
    )
    R.md()
    f = plain_frame([1, 0, 1, 1, 0, 0, 1, 0], 16)
    clean = np.asarray(f.bits(1)).copy()
    caught = True
    for pos in (8, 40, 100, int(f.nbits) - 1):
        bad = clean.copy()
        bad[pos] ^= 1
        got = f.crc_ok(bad)
        caught = caught and got == 0
        d.flip_rows.append(
            [
                str(pos),
                "payload" if pos < f.nbits - CRC_BITS else "CRC",
                str(got),
                "caught" if got == 0 else "**MISSED**",
            ]
        )
    d.flips_all_caught = caught
    R.table(["bit flipped", "in", "crc_ok", ""], d.flip_rows)
    R.md(
        "The clean frame returns 1. A frame carrying NO check returns "
        "**-1**, and the three values are distinct on purpose: a frame "
        'error rate that read "carries no check" as "the check failed" '
        "would count every unprotected frame as an error."
    )
    R.md()
    plain = plain_frame([1, 0, 1, 0], 4, crc=False)
    d.no_crc_is_minus_one = plain.crc_ok(np.asarray(plain.bits(1))) == -1
    R.md(
        "A stage that only masks or rearranges bits verifies nothing: "
        "`check` undoes it and counts no units. Random bits, checked "
        "against three descriptions of one frame:"
    )
    R.md()
    trials = 200
    rng = np.random.default_rng(4223)
    rows, clean_run = [], True
    for name, kind, depth in (
        ("randomizer only", STAGE_RANDOMISE, 1),
        ("interleaver only", STAGE_INTERLEAVE, 4),
        ("CRC", STAGE_CRC16, 1),
    ):
        g = FrameDesc()
        g.add_field("sync", np.ones(16, np.uint8))
        g.add_field("data", np.zeros(256, np.uint8))
        if kind == STAGE_CRC16:
            g.add_derived("crc", CRC_BITS)
            g.add_stage_over(kind, "data", "crc")
        else:
            g.add_stage(kind, first_field=1, n_fields=1, depth=depth)
        g.build()
        noise = rng.integers(0, 2, (trials, int(g.nbits)), dtype=np.uint8)
        seen = [g.check(row) for row in noise]
        passed = sum(v.passed for v in seen)
        units = seen[0].units
        clean_run = clean_run and passed == 0
        clean_run = clean_run and units == (1 if kind == STAGE_CRC16 else 0)
        rows.append([name, str(units), f"{passed} of {trials}"])
    d.noise_never_passes = clean_run
    R.table(["stages", "units", "random frames passed"], rows)


def measure_sequences(d: Data) -> None:
    R.md("### 2.4 The generated field kinds (C §seq_bits)")
    R.md()
    R.md(
        "A field's bits come from a literal or from a generator, and "
        "`field_bits` -- the Field text form's door -- reaches all four "
        'kinds. `dp_wfm_seq_bits` -- "the one place a `dp_wfm_seq_t` becomes '
        'bits" -- had no C coverage at all before this certification '
        f"({R.ref('seq_to_bits_untested')}); "
        "these are the same properties, asked through the binding."
    )
    R.md()
    # DOTTED starts high, so a one-bit field is not silently zeros
    d.dotted_starts_high = int(field_bits("dotted:1")[0]) == 1
    dbits = field_bits("dotted:9")
    alternates = bool(np.array_equal(dbits, (np.arange(9) & 1) ^ 1))
    # PN with poly 0 must be maximal-length, not a feedback-free register
    pn_ok = True
    for n in (5, 7, 9):
        period = (1 << n) - 1
        # No POLY and no SEED: the defaults, so poly resolves to 0 -> MLS.
        ones = int(field_bits(f"pn:{period}:{n}").sum())
        good = ones == (1 << (n - 1))
        pn_ok = pn_ok and good
        d.seq_rows.append(
            [
                f"pn n={n}",
                str(period),
                str(ones),
                str(1 << (n - 1)),
                "maximal" if good else "**NOT maximal**",
            ]
        )
    d.pn_is_maximal = pn_ok

    # GOLD must use BOTH registers
    def gold(seed_b: int) -> np.ndarray:
        # gold:LEN:REG:TAPS_A:SEED_A:TAPS_B:SEED_B
        return field_bits(f"gold:255:8:0:1:0:{seed_b}")

    d.gold_uses_both = not np.array_equal(gold(1), gold(2))
    R.table(["kind", "period", "ones", "2^(n-1)", ""], d.seq_rows)
    R.md(
        "A PN field asked for `poly = 0` gets the maximal-length "
        "polynomial for its register, not a literal zero -- which would be "
        "a register with no feedback, emitting the seed and then zeros: a "
        "constant field that still looks like a field. Counting ones over "
        "a full period is what separates the two, and it is arithmetic "
        "about m-sequences rather than a second doppler opinion."
    )
    R.md()
    R.md(
        "The dotted pattern alternates"
        + ("" if alternates else " **-- except it does not**")
        + " and starts HIGH"
        + (
            ", so a one-bit dotted field is a 1 rather than being silently "
            "identical to an absent one."
            if d.dotted_starts_high
            else " **-- except it does not.**"
        )
        + " A Gold field changes when only the SECOND register's seed "
        "changes"
        + (
            ", so it is not a plain m-sequence under a Gold label."
            if d.gold_uses_both
            else " **-- except it does not.**"
        )
    )
    R.md()


def measure_extension(d: Data) -> None:
    R.md(
        "### 2.5 Where the openness stops: the kernel is C-only "
        f"({R.ref('openness_design_staked')})"
    )
    R.md()
    R.md(
        "The claim's mechanism is that a caller allocates a kind from "
        "`DP_WFM_STAGE_USER` (0x1000) up and supplies the kernel through a "
        "`dp_wfm_frame_ops_t` table. In C that works and is proven: "
        "`test_wfm_frame.c` allocates `DP_WFM_STAGE_USER + 1`, assembles with "
        "its own table, and REVERSES through the same open lookup. From "
        "Python there is no ops-table argument anywhere, so a caller kind "
        "can be declared and never built."
    )
    R.md()
    f = FrameDesc()
    f.add_field("hdr", np.array([1, 0, 1, 0], np.uint8))
    f.add_field("payload", octets(4))
    idx = f.add_stage(STAGE_USER + 1, first_field=0, n_fields=2)
    d.user_kind_accepted = idx >= 0
    try:
        f.build()
        d.user_kind_unbuildable = False
        outcome = "**built** -- unexpected"
    except ValueError as exc:
        d.user_kind_unbuildable = True
        outcome = f"refused: `{exc}`"
    d.user_above_builtins = STAGE_USER > STAGE_RANDOMISE
    R.table(
        ["step", "result"],
        [
            ["`add_stage(0x1001, ...)`", f"accepted, index {idx}"],
            ["`build()`", outcome],
        ],
    )
    R.md(
        "The refusal is the designed behaviour -- no kernel, no frame, "
        "never a silent skip -- and it is the same answer a "
        "declared-but-unsupplied built-in gets. What is missing is the "
        "other half: nothing on the Python face can supply one. So the "
        "six built-in kinds are the whole reachable menu from Python, "
        'which is the "fixed menu" the header argues against. Filed as '
        "gh-1125; the representation itself is unaffected (§2.1, §2.2)."
    )
    R.md()


def measure_reach(d: Data) -> None:
    R.md("### 2.6 What the Python face does not reach")
    R.md()
    d.unreachable = [
        (
            "`dp_wfm_frame_ops_t` -- the caller's kernel table, and with it "
            "any stage kind doppler does not implement (§2.5, gh-1125)."
        ),
        (
            "`dp_wfm_seq_bits` directly -- Python reaches all four kinds "
            "through `field_bits`, which is the same function one layer up "
            "(§2.4)."
        ),
        (
            "`dp_wfm_frame_dsss_nchips` -- the burst chip count, used by "
            "`wfm_synth` when it builds a DSSS burst rather than by a "
            "caller."
        ),
        "`dp_wfm_frame_desc_resize` -- the length a receiver read.",
        "`dp_wfm_frame_desc_max_bits` -- the longest frame it can meet.",
        "`dp_wfm_frame_desc_marker` -- the bits it finds a frame by.",
        "`dp_wfm_frame_desc_gap` -- the zeros a frame opens with.",
        "`dp_wfm_frame_desc_data_field` -- where a data source's bits go.",
    ]
    for u in d.unreachable:
        R.md(f"- {u}")
    R.md()


MARK = "10110010"
PAY = "1101001110100101"
#: The expected streams, bit by bit: the CCSDS rate-1/2 code over the frame,
#: alone and over the frame whose payload 131.0-B's sequence randomized.
CODED = "101101110000101011000011111111111000100100110000"
RAND_CODED = "101101110000101011000000100101110001010010111001"


def _stream(*stages: tuple[int, dict[str, Any]]) -> str:
    """The frame's bits as text, or "refused"."""
    f = FrameDesc()
    f.add_field("marker", field_bits(MARK))
    f.add_field("payload", field_bits(PAY))
    for kind, args in stages:
        if "first" in args:
            f.add_stage_over(kind, **args)
        else:
            f.add_stage(kind, **args)
    try:
        f.build()
    except ValueError:
        return "refused"
    return "".join(str(int(b)) for b in f.bits(1))


CONV = (
    STAGE_CONV,
    {"first_field": 0, "n_fields": 2, "emit_num": 2, "emit_den": 1},
)
RAND = (STAGE_RANDOMISE, {"first_field": 1, "n_fields": 1, "depth": 1})


def measure_emitting(d: Data) -> None:
    R.md("### 2.7 The stage that emits a new stream")
    R.md()
    R.md(
        "The convolutional code writes its stream over the buffer the "
        "frame was built in, so nothing can work on the frame after it. An "
        "8-bit marker and a 16-bit payload, with the code over both and "
        "the randomizer over the payload:"
    )
    R.md()
    alone = _stream(CONV)
    last = _stream(RAND, CONV)
    after = _stream(CONV, RAND)
    d.code_last_right = alone == CODED and last == RAND_CODED
    d.after_code_refused = after == "refused"
    rate = {"emit_num": 2, "emit_den": 1}
    rated = _stream(
        (STAGE_RANDOMISE, {"first_field": 0, "n_fields": 2, **rate})
    )
    bare = _stream((STAGE_CONV, {"first_field": 0, "n_fields": 2}))
    d.rate_needs_code = rated == bare == "refused"
    over = {"first": "marker", "last": "payload"}
    named = _stream((STAGE_CONV, {**over, **rate}))
    named_bare = _stream((STAGE_CONV, over))
    d.rate_by_name = named == CODED and named_bare == "refused"
    R.table(
        ["stages", "result"],
        [
            ["code", f"`{alone}`"],
            ["randomizer, code", f"`{last}`"],
            ["code, randomizer", after],
            ["randomizer with the code's rate", rated],
            ["code without a rate", bare],
            ["code, by field name", f"`{named}`"],
            ["code, by field name, without a rate", named_bare],
        ],
    )
    R.md(
        "A rate on the randomizer, or none on the code, is refused: the rate "
        "says how long the output is and the stage's kind says what writes "
        "it, so the two have to agree, however the fields are named."
    )
    R.md()


def counted_frame(data_octets: int, build: bool = True) -> FrameDesc:
    """The CCSDS 232.0-B-4 transfer frame, whose header says its length."""
    f = FrameDesc()
    f.add_field("head", field_bits("0010000000101010000001"))
    f.add_derived("length", 10)
    f.add_field("seq", np.zeros(8, np.uint8))
    f.add_field("data", octets(data_octets))
    f.add_derived("fecf", CRC_BITS)
    f.add_stage_over(STAGE_CRC16, "head", "fecf")
    f.set_count("length", "head", "fecf", unit_bits=8, offset=-1)
    if build:
        f.build()
    return f


def measure_count(d: Data) -> None:
    R.md("### 2.8 A length in the frame itself")
    R.md()
    R.md(
        "`set_count` makes a field the count of others. The frame is "
        "232.0-B-4's: a 5-octet header with a 10-bit length, the data and a "
        "CRC. The length is the frame's octets minus one."
    )
    R.md()
    right, under_crc, longest = 0, 0, 1017
    rows = []
    for n in range(1, longest + 1):
        f = counted_frame(n)
        bits = np.asarray(f.bits(1))
        got = f.read_field(bits, "length")
        want = 5 + n + 2 - 1
        right += got == want
        bad = bits.copy()
        bad[31] ^= 1  # the length's last bit
        under_crc += f.crc_ok(bits) == 1 and f.crc_ok(bad) == 0
        if n in (1, 17, 249, longest):
            rows.append([str(n), str(want), str(got)])
    d.counts_right = right == longest
    d.count_under_crc = under_crc == longest
    try:
        counted_frame(longest + 1)
        over = "**built**"
    except ValueError:
        d.count_refused = True
        over = "refused"
    rows.append([str(longest + 1), str(5 + longest + 1 + 2 - 1), over])
    R.table(["data octets", "octets minus one", "length read back"], rows)
    R.md(
        f"{right} of {longest} lengths read back right, and in "
        f"{under_crc} the CRC passes and fails with one bit of the length "
        "flipped: the length is filled before the CRC covers it. One octet "
        "more does not fit ten bits."
    )
    R.md()


def period_by_hand(data: np.ndarray) -> np.ndarray:
    """One 415.1-B-1 period from the standards' numbers alone.

    Built without doppler's frame layer: the fields from 231.0-B-4 and
    232.0-B-4 as text, the FECF from Python's own CRC-CCITT.
    """
    octets_ = data.size // 8
    # version 00, bypass 1, ctrl_cmd 0, spare 00, scid 42, vcid 1,
    # length (the frame's octets minus one), seq 0
    text = f"001000{42:010b}{1:06b}{5 + octets_ + 2 - 1:010b}{0:08b}"
    head = np.array([int(c) for c in text], np.uint8)
    covered = np.concatenate([head, data])
    fecf = binascii.crc_hqx(np.packbits(covered).tobytes(), 0xFFFF)
    return np.concatenate(
        [
            np.zeros(275, np.uint8),
            np.tile(np.array([1, 0], np.uint8), 64),
            np.unpackbits(np.array([0xEB, 0x90], np.uint8)),
            covered,
            np.unpackbits(np.array([fecf >> 8, fecf & 0xFF], np.uint8)),
        ]
    )


def measure_period(d: Data) -> None:
    R.md("### 2.9 One CCSDS 415.1-B-1 period, and a stream of them")
    R.md()
    R.md(
        "`Ccsds415Frame` is one period of the forward link's stimulus "
        "(docs/design/async-dsss-receiver.md), described. The truth is "
        "built here from the standards' numbers with no doppler frame "
        "code: the FECF is Python's `binascii.crc_hqx` preset to all ones. "
        "Every bit from the header to the FECF is then flipped in turn, "
        "and the check asked."
    )
    R.md()
    rows = []
    matches = checks = True
    for n in (1, 17, 1017):
        f = Ccsds415Frame(n)
        data = octets(n)
        sent = np.array(f.bits(data))
        same = bool(np.array_equal(sent, period_by_hand(data)))
        start = f.field_off(f.field_index("version"))
        caught = 0
        for i in range(start, f.nbits):
            sent[i] ^= 1
            caught += f.crc_ok(sent) == 0
            sent[i] ^= 1
        whole = caught == f.nbits - start and f.crc_ok(sent) == 1
        matches = matches and same
        checks = checks and whole
        rows.append(
            [
                str(n),
                str(f.nbits),
                "yes" if same else "NO",
                f"{caught} of {f.nbits - start}",
            ]
        )
    d.period_matches = matches
    d.period_checks = checks
    R.table(
        ["data octets", "bits", "equals the period by hand", "flips caught"],
        rows,
    )
    # Two samples a chip, 12.7 chips a symbol: not a whole number, as a
    # real stream's is not. Three periods, each with its own data.
    n = 17
    f = Ccsds415Frame(n)
    data = octets(3 * n)
    src = {
        "type": "dsss",
        "fs": 1e6,
        "sps": 2,
        "snr": 100.0,
        "symbol_rate": 1e6 / 2 / 12.7,
        "data_code": np.array(Gold().generate(31), np.uint8),
    }
    framed = Composer([Segment(frame=f, data=data, **src)]).compose()
    bits = np.concatenate([period_by_hand(c) for c in data.reshape(3, -1)])
    plain = Composer([Segment(data=bits, **src)]).compose()
    d.stream_matches = bool(framed.size and np.array_equal(framed, plain))
    R.md(
        "A continuous DSSS source carrying the description sends the "
        "periods one after another, each over the next chunk of its data "
        "source. Against the same stream sent the hand-built periods as "
        f"plain data bits, {framed.size} samples over three periods are "
        f"{'equal' if d.stream_matches else 'NOT equal'}, sample for sample."
    )
    R.md()


def measure_unbuilt(d: Data) -> None:
    R.md("### 2.10 Before `build()`, and with an open data field")
    R.md()
    f, built = counted_frame(17, build=False), counted_frame(17)
    rx = built.bits()
    names = ("head", "length", "seq", "data", "fecf")
    d.read_unbuilt = all(
        np.array_equal(f.read_field_bits(rx, n), built.read_field_bits(rx, n))
        for n in names
    )
    R.md(
        "A receiver may read a field from a description it has not built. "
        f"Against the same description built, the {len(names)} fields of "
        f"§2.8's frame are {'equal' if d.read_unbuilt else 'NOT equal'}."
    )
    R.md()
    R.md("Its own bits it does not have yet, and `bits()` says why:")
    R.md()
    open_data = FrameDesc()
    open_data.add_field("marker", field_bits(MARK))
    open_data.add_data("data", 8)
    open_data.build()
    rows = []
    for name, g, want in (
        ("not built", f, "call build()"),
        ("an open data field", open_data, "data to the source"),
    ):
        try:
            said = f"{g.bits().size} bits"
        except ValueError as exc:
            said = str(exc)
        rows.append([name, said])
        d.bits_refused = want in said and (d.bits_refused or len(rows) == 1)
    R.table(["description", "`bits()`"], rows)


def characterise() -> Data:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Measured behaviour, no verdicts. Each heading names the C section "
        "it tracks where there is one; the numbering is this report's own."
    )
    R.md()
    d = Data()
    measure_generic(d)
    measure_cadu(d)
    measure_uplink(d)
    measure_check(d)
    measure_sequences(d)
    measure_extension(d)
    measure_reach(d)
    measure_emitting(d)
    measure_count(d)
    measure_period(d)
    measure_unbuilt(d)
    return d


# ── 3. review ────────────────────────────────────────────────────────
def review(d: Data) -> None:
    R.md("## 3. Review -- findings, with verdicts")
    R.md()
    R.find(
        "seq_to_bits_untested",
        "FIXED",
        '**"The one place a `dp_wfm_seq_t` becomes bits" was tested by '
        "nothing.** `dp_wfm_seq_bits` had zero mentions in any C test in the "
        "tree, while a descriptor materialises every generated field "
        "through it and the DSSS chip builder expands a sequence through "
        "it. The hazard it guards is stated in the header and was "
        'unasserted: `poly = 0` must mean "the maximal-length polynomial '
        'for this register", because a literal 0 reaching `dp_pn_create()` '
        "is a register with NO FEEDBACK -- it emits the seed and then "
        "zeros, a constant field that still looks like a field. Closed by "
        "a section that counts ones over a full period (an m-sequence of "
        "period 2^n-1 has exactly 2^(n-1)), plus the mask-to-0/1 on "
        "LITERAL, DOTTED starting high, GOLD using its second register, "
        "and every refusal. Five sabotages, five red -- including passing "
        "`poly` and `seed` straight through.",
    )
    R.find(
        "openness_design_staked",
        "GAP",
        "**The openness the design is staked on is C-only** (gh-1125). "
        "The header's argument is that an open `uint32_t` kind makes \"a "
        'mission that is not CCSDS" a configuration rather than a pull '
        "request. In C it holds and is proven -- a `DP_WFM_STAGE_USER + 1` "
        "kind with a caller's ops table assembles and reverses. From "
        "Python `add_stage` accepts the kind and `build()` then refuses "
        "it, because the kernel must arrive through a `dp_wfm_frame_ops_t` "
        "table that has no Python parameter (§2.5). The refusal is "
        "correct; the missing half is any way to supply the kernel, which "
        "leaves the six built-in kinds as the whole reachable menu from "
        "Python -- the fixed menu the header argues against.",
    )
    R.find(
        "frame_carries_no_check_answers",
        "BY DESIGN",
        "**A frame that carries no check answers -1, not 0.** Three "
        "distinct values -- 1 pass, 0 fail, -1 no check -- and the "
        "distinction is the difference between a frame error rate that "
        "means something and one that counts every unprotected frame as "
        "an error. Measured in §2.3 rather than assumed, because a "
        "two-valued reading of this is the kind of thing that looks right "
        "in every test where a CRC happens to be present.",
    )
    R.find(
        "dsss_nchips_via_synth",
        "C-ONLY",
        "**`dp_wfm_frame_dsss_nchips` belongs to this layer and was tested "
        "only through the synthesiser.** The chip count a DSSS burst "
        "occupies is frame geometry, and until this certification it was "
        "exercised only where `wfm_synth` builds a burst -- so it was "
        "certified as a side effect of testing something else. Now "
        "checked in `test_wfm_frame.c` against the arithmetic the header "
        "states, including that a CRC costs exactly `DP_WFM_FRAME_CRC_BITS` "
        "spread symbols and that frame bits with no data code are "
        "unbuildable. Not on the Python face, so it stays C-certified.",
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
        d.plain_all_build,
        "a frame with an arbitrary sync word, an arbitrary payload and a "
        "CRC builds and passes its own check -- nothing CCSDS is required "
        "to describe a frame",
    )
    R.limit(
        d.plain_len_exact,
        "and its length is exactly sync + payload + 16 bits, at every "
        "geometry measured",
    )
    R.limit(
        d.cover_excludes_sync,
        "the CRC's cover starts at the sync's end because the description "
        "declares it, not because it inherited what ran before",
    )
    R.limit(
        d.cadu_bits == 2072 and d.cadu_asm_bits == 32,
        f"a CCSDS CADU is one configuration of the same machinery: "
        f"{d.cadu_bits} bits behind a {d.cadu_asm_bits}-bit marker",
    )
    R.limit(
        d.cadu_skips_marker,
        "and BOTH its stages start at the marker's end -- the property a "
        "stage that inherited 'everything before me' could not express",
    )
    R.limit(
        d.uplink_spans == [(16, 184), (16, 184), (16, 256)],
        "the coded uplink frame is one more: its CRC and randomiser cover "
        "the frame, its BCH stage whole codewords, and all start behind the "
        "start sequence",
    )
    R.limit(
        d.uplink_ends_clear,
        "and the start sequence and the tail go out as the standard prints "
        "them, outside every cover",
    )
    R.limit(
        d.uplink_singles == 63,
        "one error in every codeword is corrected, at each of the 63 "
        "positions, and the frame is right",
    )
    R.limit(
        d.uplink_doubles_taken == 0,
        "two errors in one codeword fail the frame",
    )
    R.limit(
        d.flips_all_caught,
        "a single flipped bit fails the check at every position tried, "
        "with no payload truth supplied",
    )
    R.limit(
        d.no_crc_is_minus_one,
        "a frame carrying no check answers -1, distinct from the 0 that "
        "means the check failed",
    )
    R.limit(
        d.noise_never_passes,
        "a frame whose only stage is a randomizer or an interleaver never "
        "passes `FrameDesc.check`: it counts 0 units, and 200 frames of "
        "random bits pass 0 times",
    )
    R.limit(
        d.pn_is_maximal,
        "a PN field with poly 0 is maximal-length -- exactly 2^(n-1) ones "
        "over its period, at register widths 5, 7 and 9",
    )
    R.limit(
        d.dotted_starts_high,
        "a dotted field starts HIGH, so a one-bit one is not silently the "
        "same as an absent one",
    )
    R.limit(
        d.gold_uses_both,
        "a Gold field changes when only the second register's seed does, "
        "so it is not a plain m-sequence under a Gold label",
    )
    R.limit(
        d.user_kind_accepted,
        "a caller's own stage kind from DP_WFM_STAGE_USER up is accepted by "
        "the description",
    )
    R.limit(
        d.user_kind_unbuildable,
        "and refused at build time from Python, because the kernel has no "
        "way in -- recorded so gh-1125 cannot be closed without this "
        "report moving",
    )
    R.limit(
        d.user_above_builtins,
        "the caller range sits above every kind doppler names, so a kind "
        "chosen today cannot collide with a built-in added later",
    )
    R.limit(
        d.tiles_exactly,
        "bits(n) materialises n FRAMES -- exactly n copies of bits(1) -- so "
        "a stream compared against it lines up with the one transmitted",
    )
    R.limit(
        d.all_bits_binary,
        "and every emitted bit is 0 or 1, one per byte",
    )
    R.limit(
        d.code_last_right,
        "a convolutional code declared last gives the expected 48 bits, "
        "alone and after the randomizer",
    )
    R.limit(
        d.after_code_refused,
        "and a stage that runs after it is refused",
    )
    R.limit(
        d.rate_needs_code,
        "a rate on a stage that works in place is refused, and so is a "
        "convolutional code without one",
    )
    R.limit(
        d.rate_by_name,
        "`FrameDesc.add_stage_over` with a rate of 2 to 1 gives a "
        "convolutional code the stream `add_stage` gives it, and without a "
        "rate is refused",
    )
    R.limit(
        d.counts_right,
        "a length set with `FrameDesc.set_count` reads back as the frame's "
        "octets minus one, from 1 to 1,017 data octets",
    )
    R.limit(
        d.count_under_crc,
        "and the CRC covers it: one flipped bit of the length fails the check",
    )
    R.limit(
        d.count_refused,
        "a length that does not fit its field is refused",
    )
    R.limit(
        len(d.unreachable) == 8,
        "eight header entry points are not on the Python face and are "
        "certified in C instead -- counted, so one appearing or vanishing "
        "is a change",
    )
    R.limit(
        d.period_matches,
        "Ccsds415Frame is the 415.1-B-1 period bit for bit, against one "
        "built from the standards' numbers, at 1, 17 and 1,017 data octets",
    )
    R.limit(
        d.period_checks,
        "and its check passes it and fails it with any one bit flipped, "
        "from the header's first to the FECF's last",
    )
    R.limit(
        d.stream_matches,
        "a continuous DSSS source sends its frame's description one after "
        "another, each over the next chunk of its data, sample for sample "
        "the stream those bits make",
    )
    R.limit(
        d.read_unbuilt,
        "`FrameDesc.read_field_bits` reads every field of a frame the same "
        "before `build()` as after it",
    )
    R.limit(
        d.bits_refused,
        "`FrameDesc.bits` is refused with the reason, never 0 bits, before "
        "`build()` and for a frame with an open data field",
    )


# ── build ────────────────────────────────────────────────────────────
def build(write: bool = True) -> Report:
    """Measure everything and render the report."""
    global R
    R = Report(write=write)
    if write:
        DATA.mkdir(parents=True, exist_ok=True)
    section_object()
    d = characterise()
    review(d)
    limits(d)
    R.executive(
        "Frame",
        [
            "**A frame here is not a CCSDS frame with options.** An "
            "arbitrary sync word, an arbitrary payload and a check build "
            "and self-check with nothing from CCSDS involved, at every "
            "geometry measured; the CADU is then the same three calls "
            "with different covers declared (§2.1, §2.2).",
            "**Declare each stage's cover; never let it inherit.** Both of "
            "a CADU's stages start at the marker's end, which is what "
            "makes a CADU expressible at all -- the marker is covered by "
            "the inner code and by neither the outer code nor the "
            "randomiser. A chain that applied each transform to 'the "
            "frame' is right at three boundaries and wrong at the fourth "
            "(§2.2).",
            "**The check needs no truth, so it works on a real capture.** "
            "A single flipped bit fails at every position tried, and a "
            "frame with no check answers -1 rather than 0 -- so an FER "
            "does not count unprotected frames as errors (§2.3, "
            f"{R.ref('frame_carries_no_check_answers')}).",
            "**A custom stage needs C.** A caller's kind is accepted by "
            "the description and refused at build time from Python, "
            "because the kernel table has no Python parameter. The "
            "representation is open; the extension point is not, on this "
            f"face (§2.5, {R.ref('openness_design_staked')}, gh-1125).",
            "**Ask a generated field for `poly = 0`, not a literal 0.** "
            'Zero means "the maximal-length polynomial for this '
            'register"; a literal zero reaching the LFSR is a register '
            "with no feedback that emits a constant field still shaped "
            "like a field. Nothing tested that until this certification "
            f"(§2.4, {R.ref('seq_to_bits_untested')}).",
        ],
    )
    R.summary()
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))

"""Bch — certification evidence, measured through the binding.

Run directly to regenerate `results.md` and the plot:

    uv run python src/doppler/coding/tests/validation/bch_codec/validate.py

`make validate` writes, `make validate-check` checks, and
`src/doppler/coding/tests/test_validation_limits.py` asserts every limit.

The kernel's claims are in `native/inc/doppler/bch/bch_core.h`, held by
`native/tests/bch/test_bch_core.c`; the object's are in
`native/inc/doppler/bch_codec/bch_codec_core.h`, held by
`native/tests/bch_codec/test_bch_codec_core.c`. The errors are counted here,
not sampled: a code this short has few enough patterns to try them all. The
parity is held against a division written out in Python.
"""

from __future__ import annotations

import math
import sys
from dataclasses import dataclass, field
from itertools import combinations
from pathlib import Path

import numpy as np

from doppler.coding import Bch, Hamming
from doppler.detection import det_rate_interval
from doppler.source import AWGN
from doppler.tests._validation_common import Report, cli
from doppler.wfm import wfm_awgn_amplitude

HERE = Path(__file__).resolve().parent
R = Report()

UPLINK = {"n": 63, "poly": 0xC5, "invert": 0x7F, "filler": 1}
CODES = {
    "231.0-B-4 (63,56)": UPLINK,
    "(15,10)": {"n": 15, "poly": 0x35, "invert": 0, "filler": 0},
    "shortened (40,33)": {"n": 40, "poly": 0xC5, "invert": 0, "filler": 0},
}
WORDS = 4000
LEVELS_DB = (4.0, 6.0)
OCTETS = (8, 64, 1024)
#: Generators of the Hamming codes with 3 to 8 parity bits, written out.
HAMMING = {3: 0xB, 4: 0x13, 5: 0x25, 6: 0x43, 7: 0x83, 8: 0x11D}


def remainder(bits: np.ndarray, poly: int) -> int:
    """`bits(x)` modulo `poly` by long division over GF(2)."""
    v = int("".join(map(str, bits)), 2)
    while v.bit_length() >= poly.bit_length():
        v ^= poly << (v.bit_length() - poly.bit_length())
    return v


def bit_error_rate(es_n0_db: float) -> float:
    """BPSK, hard decisions."""
    return 0.5 * math.erfc(math.sqrt(10 ** (es_n0_db / 10)))


def right_corrected(p: float) -> float:
    return (1 - p) ** 63 + 63 * p * (1 - p) ** 62


def right_clean(p: float) -> float:
    return (1 - p) ** 63


@dataclass
class Data:
    parity_right: dict[str, bool] = field(default_factory=dict)
    singles: dict[str, tuple[int, int]] = field(default_factory=dict)
    # errors -> (patterns, corrected right, corrected wrong, taken detecting)
    patterns: dict[int, tuple[int, int, int, int]] = field(
        default_factory=dict
    )
    odd_left: list[int] = field(default_factory=list)
    inverted_taken: int = 0
    noise: list[tuple[float, int, int]] = field(default_factory=list)
    needed: dict[int, tuple[float, float, float]] = field(default_factory=dict)
    # octets -> dB the bits after each codeword cost, sent bits over message
    extra: dict[int, float] = field(default_factory=dict)
    refused: dict[str, bool] = field(default_factory=dict)
    lengths: tuple[int, int] = (0, 0)
    untouched: bool = False
    # parity bits -> (n, k, same as Bch, singles right, pairs, pairs taken for
    # one error, pairs taken detecting only)
    hamming: dict[int, tuple[int, int, bool, int, int, int, int]] = field(
        default_factory=dict
    )
    hamming_range: tuple[bool, ...] = ()


def gains(d: Data, octets: int) -> tuple[float, float]:
    """What correcting saves over no code, in dB.

    For each sent symbol, and for each information bit.
    """
    best, _, bare = d.needed[octets]
    return bare - best, bare - best - d.extra[octets]


def section_object() -> None:
    R.md("## 1. The object")
    R.md()
    R.md(
        "A cyclic code described by its generator polynomial, as `Bch`, over "
        "the kernel `bch_core`. It corrects one bit error in a codeword or "
        "only detects. With no arguments it is the (63,56) code of "
        "CCSDS 231.0-B-4. Why it is built this way is on "
        "[its design page](../../../../../../docs/design/bch.md)."
    )
    R.md()
    R.table(
        ["claim", "C test", "here"],
        [
            [
                "parity is the remainder, inverted and filled",
                "`test_bch_core.c`",
                "§2.1",
            ],
            ["one error is corrected, for each code", "same", "§2.1"],
            ["what two and three errors do", "same", "§2.2"],
            [
                "codewords lost at a noise level",
                "`bch_codec_codeword_rate.c`",
                "§2.3",
            ],
            [
                "a code that cannot tell two errors apart is refused",
                "`test_bch_core.c`",
                "§2.4",
            ],
            [
                "a Hamming code from its number of parity bits",
                "`test_bch_codec_core.c`",
                "§2.6",
            ],
        ],
    )


def measure_codes(d: Data) -> None:
    R.md("### 2.1 The codeword, for three codes")
    R.md()
    rng = np.random.default_rng(4218)
    rows = []
    for name, kw in CODES.items():
        code = Bch(**kw)
        poly, parity = kw["poly"], kw["n"] - code.k
        ok = True
        for _ in range(100):
            bits = rng.integers(0, 2, code.k, dtype=np.uint8)
            word = code.encode(bits)
            r = kw["invert"] ^ remainder(
                np.append(bits, np.zeros(parity, np.uint8)), poly
            )
            want = [(r >> i) & 1 for i in range(parity - 1, -1, -1)]
            want += [0] * kw["filler"]
            ok &= word.tolist() == bits.tolist() + want
        good = 0
        for i in range(code.n):
            got = word.copy()
            got[i] ^= 1
            good += code.decode(got) == 1 and bool((got == word).all())
        d.parity_right[name] = ok
        d.singles[name] = (good, code.n)
        rows.append(
            [name, "equal" if ok else "DIFFERENT", f"{good} of {code.n}"]
        )
    R.table(
        ["code", "against a division in Python", "one error, corrected"], rows
    )


def measure_patterns(d: Data) -> None:
    R.md("### 2.2 Every pattern of one, two and three errors")
    R.md()
    fix, see = Bch(), Bch(correct=False)
    rng = np.random.default_rng(4219)
    sent = fix.encode(rng.integers(0, 2, fix.k, dtype=np.uint8))
    for n in (1, 2, 3):
        count = right = wrong = taken = 0
        for at in combinations(range(fix.n), n):
            got = sent.copy()
            got[list(at)] ^= 1
            taken += see.decode(got) >= 0
            if fix.decode(got) >= 0:
                same = bool((got == sent).all())
                right += same
                wrong += not same
            count += 1
        d.patterns[n] = (count, right, wrong, taken)
    R.table(
        [
            "errors",
            "patterns",
            "corrected",
            "corrected to a wrong codeword",
            "refused",
            "taken, detecting only",
        ],
        [
            [str(n), str(c), str(r), str(w), str(c - r - w), str(t)]
            for n, (c, r, w, t) in d.patterns.items()
        ],
    )
    singles = set()
    for i in range(fix.n):
        got = sent.copy()
        got[i] ^= 1
        singles.add(fix.syndrome(got))
    odd = {s for s in range(128) if bin(s).count("1") % 2}
    d.odd_left = sorted(odd - singles)
    flipped = sent ^ 1
    d.inverted_taken = int(fix.decode(flipped) >= 0)
    R.md(
        f"The {len(singles)} single errors have {len(singles)} different "
        f"syndromes, all odd. One odd syndrome is left: "
        f"{', '.join(hex(s) for s in d.odd_left)}."
    )
    R.md()


def refuses(**kw) -> bool:
    try:
        Hamming(**kw)
    except ValueError as e:
        return "parity must be 3 to 31" in str(e)
    return False


def measure_hamming(d: Data) -> None:
    R.md("### 2.6 `Hamming`, from its number of parity bits")
    R.md()
    rng = np.random.default_rng(4238)
    for parity, poly in HAMMING.items():
        fix = Hamming(parity=parity)
        see = Hamming(parity=parity, correct=False)
        named = Bch(n=2**parity - 1, poly=poly, invert=0, filler=0)
        same = fix.n == named.n
        for _ in range(100):
            bits = rng.integers(0, 2, fix.k, dtype=np.uint8)
            sent = fix.encode(bits)
            same &= sent.tolist() == named.encode(bits).tolist()
        singles = 0
        for i in range(fix.n):
            got = sent.copy()
            got[i] ^= 1
            singles += fix.decode(got) == 1 and bool((got == sent).all())
        pairs = wrong = taken = 0
        for at in combinations(range(min(fix.n, 63)), 2):
            got = sent.copy()
            got[list(at)] ^= 1
            taken += see.decode(got) >= 0
            wrong += fix.decode(got) == 1 and not bool((got == sent).all())
            pairs += 1
        d.hamming[parity] = (
            fix.n,
            fix.k,
            same,
            singles,
            pairs,
            wrong,
            taken,
        )
    d.hamming_range = (
        refuses(parity=2),
        refuses(parity=32),
        refuses(parity=4, n=4),
        refuses(parity=4, n=16),
        Hamming(parity=31, n=100).k == 69,
        Hamming(parity=4, n=5).k == 1,
    )
    R.table(
        [
            "parity bits",
            "code",
            "bits of `Bch` with the four numbers",
            "one error, corrected",
            "two errors, to a wrong codeword",
            "two errors, taken when detecting only",
        ],
        [
            [
                str(p),
                f"({n},{k})",
                "equal" if same else "DIFFERENT",
                f"{one} of {n}",
                f"{wrong:,} of {pairs:,}",
                f"{taken}",
            ]
            for p, (n, k, same, one, pairs, wrong, taken) in d.hamming.items()
        ],
    )
    R.md(
        "The pairs are every pair among the first 63 bits. The C test has "
        "the same for 3 to 31 parity bits, and that `x` has the full order "
        "`2^parity - 1` modulo each generator."
    )
    R.md()


def measure_noise(d: Data) -> None:
    R.md("### 2.3 Through noise")
    R.md()
    fix, see = Bch(), Bch(correct=False)
    rng = np.random.default_rng(4220)
    rows = []
    for db in LEVELS_DB:
        noise = AWGN(seed=7, amplitude=wfm_awgn_amplitude(db, 1.0))
        right = clean = 0
        for _ in range(WORDS):
            sent = fix.encode(rng.integers(0, 2, fix.k, dtype=np.uint8))
            x = 1.0 - 2.0 * sent + noise.generate(sent.size).real
            got = (x < 0).view(np.uint8)
            clean += see.decode(got) == 0 and bool(
                (got[:56] == sent[:56]).all()
            )
            fix.decode(got)
            right += bool((got[:56] == sent[:56]).all())
        d.noise.append((db, right, clean))
        p = bit_error_rate(db)
        rows.append(
            [
                f"{db:.0f} dB",
                f"{100 * right / WORDS:.1f} %",
                f"{100 * right_corrected(p):.1f} %",
                f"{100 * clean / WORDS:.1f} %",
                f"{100 * right_clean(p):.1f} %",
            ]
        )
    R.md(
        f"BPSK, one symbol a bit, hard decisions, {WORDS} codewords a "
        "level. `p` is the bit error rate: right after correction is "
        "`(1-p)^63 + 63 p (1-p)^62`, right without it `(1-p)^63`."
    )
    R.md()
    R.table(
        [
            "Es/N0",
            "right, correcting",
            "worked out",
            "right, detecting",
            "worked out",
        ],
        rows,
    )

    def level(good) -> float:
        lo, hi = 0.0, 15.0
        for _ in range(50):
            mid = (lo + hi) / 2
            lo, hi = (
                (lo, mid)
                if good(bit_error_rate(mid)) >= 0.99
                else (
                    mid,
                    hi,
                )
            )
        return hi

    rows = []
    for octets in OCTETS:
        words = -(-octets * 8 // 56)
        d.needed[octets] = (
            level(lambda p, w=words: right_corrected(p) ** w),
            level(lambda p, w=words: right_clean(p) ** w),
            level(lambda p, o=octets: (1 - p) ** (8 * o)),
        )
        d.extra[octets] = 10 * math.log10(words * 64 / (octets * 8))
        a_symbol, net = gains(d, octets)
        rows.append(
            [
                str(octets),
                *(f"{v:.2f} dB" for v in d.needed[octets]),
                f"{a_symbol:.1f} dB",
                f"{d.extra[octets]:.1f} dB",
                f"{net:+.1f} dB",
            ]
        )
    R.md(
        "From those rates, the Es/N0 of a sent symbol where 99 % of "
        "messages are good. A code also sends more symbols for the same "
        "message, so the last column takes that energy off: it is the gain "
        "of correcting over no code for each information bit."
    )
    R.md()
    R.table(
        [
            "octets",
            "correcting",
            "detecting only",
            "no code",
            "gain a sent symbol",
            "extra bits cost",
            "net gain",
        ],
        rows,
    )
    R.md("![messages lost against Es/N0](messages_lost.png)")
    R.md()


def measure_refusals(d: Data) -> None:
    R.md("### 2.4 What is refused")
    R.md()
    cases = {
        "`n=64`: positions 0 and 63 have one syndrome": {"n": 64},
        "`poly=0xC4`: no `x^0` term": {"poly": 0xC4},
        "`n=7`: no information bit": {"n": 7},
        "`n=15, poly=0x13`: the default `invert` is too wide": {
            "n": 15,
            "poly": 0x13,
        },
    }
    for name, kw in cases.items():
        try:
            Bch(**kw)
            d.refused[name] = False
        except ValueError:
            d.refused[name] = True
    code = Bch()
    word = np.ones(65, np.uint8)
    d.lengths = (code.decode(word), code.syndrome(word))
    # One error when only detecting, two when correcting.
    d.untouched = True
    for c, at in ((Bch(correct=False), [3]), (code, [3, 40])):
        bad = c.encode(np.zeros(56, np.uint8))
        bad[at] ^= 1
        kept = bad.copy()
        d.untouched &= c.decode(bad) == -1 and bool((bad == kept).all())
    R.table(
        ["code", ""],
        [[k, "refused" if v else "TAKEN"] for k, v in d.refused.items()],
    )


def speed() -> None:
    R.md("### 2.5 Speed")
    R.md()
    R.md(
        "Correcting one codeword takes **0.14 µs** on a fast core of an AMD "
        "Ryzen AI 9 465 and 0.21 µs on one of its compact cores, with the "
        "wrong bit where the decoder looks last. A codeword is 64 symbols: "
        "213 µs at 300,000 symbols a second, 21 ms at 3,000. Printed by "
        "`bench_bch_codec_core` (`make build`), its `decode[e=1]` row, bound "
        "to a core with `taskset -c`. Quoted here, not measured by this "
        "report."
    )
    R.md()


def review(d: Data) -> None:
    R.md("## 3. Review — findings, with verdicts")
    R.md()
    R.find(
        "three_errors_miscorrect",
        "BY DESIGN",
        f"**Three errors usually become a wrong codeword.** "
        f"{d.patterns[3][2]} of {d.patterns[3][0]} do when correcting, and "
        "none when only detecting. The code cannot know; a CRC over the "
        "message does (§2.2).",
    )
    R.find(
        "inversion_unseen_by_round_trip",
        "BY DESIGN",
        "**A wrong `invert` agrees with itself.** Encoder and decoder "
        "still pass every round trip, so only an outside reference shows "
        "it: the division in §2.1, and the codeword worked by hand in the C "
        "test.",
    )


def limits(d: Data) -> None:
    R.md("## 4. Limits — the certified envelope")
    R.md()
    R.md("Claims a caller may rely on. A failure here is a regression.")
    R.md()
    for name in CODES:
        good, n = d.singles[name]
        R.limit(d.parity_right[name], f"{name}: the parity is the remainder")
        R.limit(good == n, f"{name}: every single error is corrected")
    R.limit(
        d.patterns[1] == (63, 63, 0, 0),
        "detecting only refuses every single error",
    )
    R.limit(
        d.patterns[2] == (1953, 0, 0, 0),
        "two errors are refused, all 1,953 patterns, in both modes",
    )
    R.limit(
        d.patterns[3] == (39711, 0, 39060, 0),
        "three errors: 39,060 of 39,711 patterns become a wrong codeword "
        "when correcting, none when detecting",
    )
    R.limit(
        d.odd_left == [0x43],
        "each single error has a syndrome of its own, and `0x43` is the one "
        "odd value left over",
    )
    R.limit(
        d.inverted_taken == 0, "a codeword with every bit inverted is refused"
    )
    for db, right, clean in d.noise:
        p = bit_error_rate(db)
        a = det_rate_interval(right, WORDS, 0.999)
        b = det_rate_interval(clean, WORDS, 0.999)
        R.limit(
            a.lo <= right_corrected(p) <= a.hi
            and not a.lo <= right_clean(p) <= a.hi,
            f"{db:.0f} dB: codewords right when correcting as worked out, "
            "and not as without correction",
        )
        R.limit(
            b.lo <= right_clean(p) <= b.hi,
            f"{db:.0f} dB: codewords right when detecting as worked out",
        )
    for name, ok in d.refused.items():
        R.limit(ok, f"refused with `ValueError`: {name}")
    R.limit(
        d.lengths == (-2, -2),
        "a word that is not `length` bits returns -2, from `decode` and "
        "`syndrome`",
    )
    R.limit(
        all(v[2] for v in d.hamming.values()),
        "`Hamming(parity=...)` sends the bits of `Bch` with the four numbers "
        "written out, 3 to 8 parity bits",
    )
    R.limit(
        all(v[3] == v[0] for v in d.hamming.values()),
        "`Hamming` corrects every single error",
    )
    R.limit(
        all(v[5] == v[4] and v[6] == 0 for v in d.hamming.values()),
        "a full-length `Hamming` takes every two errors for one, and with "
        "`correct=False` refuses them",
    )
    R.limit(
        all(d.hamming_range),
        "`Hamming` takes 3 to 31 parity bits, and `n` from one bit of "
        "information to the full length",
    )
    R.limit(d.untouched, "a refused word is left as it was, in both modes")


def plots(d: Data) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    x = np.linspace(3, 12, 91)
    p = [bit_error_rate(v) for v in x]
    words = -(-1024 * 8 // 56)
    fig, ax = plt.subplots(figsize=(7, 4))
    for name, color, y in (
        ("no code", "#2a78d6", [1 - (1 - q) ** 8192 for q in p]),
        (
            "correcting",
            "#1baf7a",
            [1 - right_corrected(q) ** words for q in p],
        ),
    ):
        ax.semilogy(x, y, lw=2, color=color, label=name)
    ax.axhline(0.01, color="0.6", lw=1)
    ax.text(3.1, 0.0115, "1 message in 100", color="0.35", fontsize=9)
    ax.set_ylim(1e-4, 1.2)
    ax.set_xlabel("Es/N0 of a sent symbol (dB)")
    ax.set_ylabel("messages of 1,024 octets lost")
    a_symbol, net = gains(d, 1024)
    ax.set_title(
        f"Correcting saves {a_symbol:.1f} dB a sent symbol, "
        f"{net:.1f} dB an information bit"
    )
    ax.grid(True, alpha=0.3)
    ax.legend(frameon=False)
    fig.tight_layout()
    fig.savefig(HERE / "messages_lost.png", dpi=110)
    plt.close(fig)


def build(write: bool = True) -> Report:
    """Measure everything and render the report."""
    global R
    R = Report(write=write)
    d = Data()
    section_object()
    R.md("## 2. Characterisation")
    R.md()
    measure_codes(d)
    measure_patterns(d)
    measure_noise(d)
    measure_refusals(d)
    speed()
    measure_hamming(d)
    review(d)
    limits(d)
    best, _, bare = d.needed[1024]
    a_symbol, net = gains(d, 1024)
    R.executive(
        "Bch",
        [
            f"**Correcting one error is worth {net:.1f} dB for each "
            "information bit** at 1,024 octets. For 99 % of messages a sent "
            f"symbol needs {best:.2f} dB (Es/N0), against {bare:.2f} with no "
            f"code: {a_symbol:.1f} dB less, of which the extra bits cost "
            f"{d.extra[1024]:.1f}. **At 8 octets it loses "
            f"{-gains(d, 8)[1]:.1f} dB**: 64 bits fill two codewords, 128 "
            "sent bits (§2.3). Detecting only is worth nothing.",
            "**Check a CRC over the message.** Three errors become a wrong "
            f"codeword in {d.patterns[3][2]} of {d.patterns[3][0]} patterns "
            f"({R.ref('three_errors_miscorrect')}).",
            "**`Hamming` takes two errors for one**, every time at the full "
            "length; the default `Bch()` refuses them (§2.2, §2.6).",
            "**Check a code against an outside reference**: a wrong "
            "`invert` passes every round trip "
            f"({R.ref('inversion_unseen_by_round_trip')}).",
        ],
    )
    if write:
        plots(d)
    R.summary()
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))

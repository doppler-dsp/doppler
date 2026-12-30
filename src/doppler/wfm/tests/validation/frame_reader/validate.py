"""frame_reader -- certification evidence.

Run directly to regenerate ``results.md``:

    uv run python src/doppler/wfm/tests/validation/frame_reader/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/wfm/tests/test_validation_limits.py``.

No receiver is in these streams: frames as bits, with the bit errors an ideal
BPSK decision makes at a known Es/N0, so what should come out is known.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

from doppler.tests._validation_common import Report, cli, wilson
from doppler.wfm import (
    PN,
    STAGE_BCH,
    STAGE_CRC16,
    STAGE_RANDOMISE,
    STAGE_RS,
    Ccsds415Frame,
    FrameDesc,
    FrameReader,
    field_bits,
)

HERE = Path(__file__).resolve().parent
R = Report()

MARKER = field_bits("0xEB90")
#: A 415 frame from its start sequence on: 16, the header's 40, a CRC of 16.
FIXED = 16 + 40 + 16
#: What Ccsds415Frame.bits() puts ahead of the start sequence.
LEAD = Ccsds415Frame(1).nbits - FIXED - 8
#: Markers of 16, 24, 32 and 64 bits, all of them CCSDS's.
LONGER = ("EB90", "FAF320", "1ACFFC1D", "034776C7272895B0")
#: The bit error rate two markers are compared at (DP_SYNCWORD_REF_BER).
WORST = 0.1
#: Markers sent at that rate.
TRIES = 20_000
#: Random bits the false starts are counted in.
NOISE = 20_000_000
#: Octets of DATA: a short one, the length in the standard's test, a longer
#: one. The transfer frame, which the header and the guide count, is 7 more.
OCTETS = (8, 17, 72)
ESN0 = (4.0, 6.0, 8.0, 10.0)
SENT = 3000


def draw(rng, n):
    return rng.integers(0, 2, n, np.uint8)


def frames(rng, octets, runs=0):
    """Frames of the octets given, each behind `runs` bits of the run."""
    octets = np.atleast_1d(octets)
    runs = np.broadcast_to(runs, octets.shape)
    made: dict[int, Ccsds415Frame] = {}
    data, sent = [], []
    for k, run in zip(octets.tolist(), runs.tolist()):
        frame = made.setdefault(k, Ccsds415Frame(k))
        data.append(draw(rng, 8 * k))
        sent.append(frame.bits(data[-1])[LEAD - run :])
    ends = np.cumsum([s.size for s in sent])
    starts = ends - [FIXED + 8 * k for k in octets.tolist()]
    return data, np.concatenate(sent), starts


def bit_error(esn0_db):
    return 0.5 * math.erfc(math.sqrt(10 ** (esn0_db / 10)))


def read(bits, piece=None, rng=None, save=False):
    """Every row and every frame's data, over calls of up to `piece` bits."""
    reader = FrameReader(Ccsds415Frame(1))
    rows, data, i = [], [], 0
    while i < bits.size:
        n = bits.size if piece is None else int(rng.integers(1, piece))
        if save and i:
            blob = reader.get_state()
            reader = FrameReader(Ccsds415Frame(1))
            reader.set_state(blob)
        got = reader.push(bits[i : i + n])
        rows.append(reader.frames().copy())
        data += [reader.frame_data(k) for k in range(got)]
        i += n
    return reader, np.concatenate(rows), data


def every_length():
    """Each legal length once, shuffled, in either sign, after any run."""
    rng = np.random.default_rng(42141)
    octets = rng.permutation(np.arange(1, 1018))
    runs = rng.choice([0, 8, 64, 128], octets.size)
    data, bits, at = frames(rng, octets, runs)
    ends = at + FIXED + 8 * octets
    sign = draw(rng, octets.size)
    bits = bits ^ np.repeat(sign, np.diff(ends, prepend=0)).astype(np.uint8)
    reader, rows, got = read(bits)
    place = {int(a): k for k, a in enumerate(rows["at"])}
    right = 0
    for a, s, d in zip(at.tolist(), sign.tolist(), data):
        k = place.get(a)
        right += (
            k is not None
            and rows["inverted"][k] == s
            and np.array_equal(got[k], d)
        )
    return octets.size, right, len(got), reader.bad_frames


def runs_before():
    """Runs that start with a one and with a zero, of every length to 256."""
    rng = np.random.default_rng(42142)
    out = []
    for first in (0, 1):
        for sign in (0, 1):
            right = 0
            for n in range(257):
                run = (np.arange(n) + first).astype(np.uint8) & 1
                data, bits, _ = frames(rng, 17)
                reader = FrameReader(Ccsds415Frame(1))
                got = reader.push(np.concatenate([run, bits]) ^ np.uint8(sign))
                f = reader.frames()
                right += (
                    got == 1
                    and f["at"][0] == n
                    and f["inverted"][0] == sign
                    and np.array_equal(reader.frame_data(0), data[0])
                )
            out.append((first, sign, right))
    return out


def false_starts():
    """Random bits: starts, and frames that pass their check."""
    rng = np.random.default_rng(42143)
    noise = draw(rng, NOISE)
    bare = FrameDesc()
    bare.add_field("start", MARKER)
    bare.add_data("data", 8)
    reader = FrameReader(bare)
    starts = reader.push(noise)
    full = FrameReader(Ccsds415Frame(1))
    good = full.push(noise)
    full.end()
    return starts, good, full.bad_frames, reader


def rates():
    """Frames out of bits with an ideal receiver's errors."""
    rng = np.random.default_rng(42144)
    rows = []
    for k in OCTETS:
        for es in ESN0:
            p = bit_error(es)
            data, bits, at = frames(rng, np.full(SENT, k))
            wrong = (rng.random(bits.size) < p).astype(np.uint8)
            reader, f, got = read(bits ^ wrong)
            reader.end()
            truth = dict(zip(at.tolist(), data))
            right = sum(
                int(a) in truth and np.array_equal(truth[int(a)], d)
                for a, d in zip(f["at"], got)
            )
            q = 1.0 - p
            start = q**16 + 16 * p * q**15
            want = 1.0 - start * q ** (FIXED - 16 + 8 * k)
            lo, hi = wilson(SENT - right, SENT, 0.999)
            rows.append(
                (k, es, SENT - right, lo, hi, want, reader, len(got) - right)
            )
    return rows


def wrong_passes():
    """Damaged frames that pass their check all the same, at 4 dB."""
    rng = np.random.default_rng(421412)
    k, passes = 17, 200
    _, bits, at = frames(rng, np.full(2000, k))
    p = bit_error(4.0)
    bad = wrong = 0
    reader = FrameReader(Ccsds415Frame(k))
    for _ in range(passes):
        flips = rng.random(bits.size, np.float32) < p
        reader.reset()
        reader.push(bits ^ flips.astype(np.uint8))
        f = reader.frames().copy()
        reader.end()
        bad += reader.bad_frames
        before = np.concatenate([[0], np.cumsum(flips)])
        begin = f["at"].astype(np.int64)
        end = begin + FIXED + f["data_bits"].astype(np.int64)
        # The marker may be wrong in a bit; nothing after it may be.
        hurt = before[end] != before[begin + MARKER.size]
        wrong += int(np.count_nonzero(hurt | ~np.isin(begin, at)))
    return bad, wrong


def marker_in_data():
    """Data that holds the marker every 16 bits."""
    rng = np.random.default_rng(42145)
    frame = Ccsds415Frame(1016)
    data = np.tile(MARKER, 508)
    bits = np.tile(frame.bits(data)[LEAD:], 10)
    reader, _f, got = read(bits, 3000, rng)
    reader.end()
    right = sum(np.array_equal(d, data) for d in got)
    return right, len(got), reader.bad_frames


def wrong_length():
    """A frame right behind one whose length says 512 octets more."""
    rng = np.random.default_rng(42146)
    right = 0
    for _ in range(200):
        data, bits, at = frames(rng, [17, 17])
        bits[at[0] + 38] ^= 1
        reader = FrameReader(Ccsds415Frame(1))
        early = reader.push(bits[:-1])
        right += (
            early == 0
            and reader.push(bits[-1:]) == 1
            and np.array_equal(reader.frame_data(0), data[1])
        )
    return right


def inner():
    """A whole frame in another one's data, and the save between the ends."""
    rng = np.random.default_rng(42147)
    out = []
    for save in (False, True):
        both = 0
        for _ in range(100):
            _, one, _ = frames(rng, 9)
            room = 8 * 60 - one.size
            before = int(rng.integers(0, room))
            data = np.concatenate(
                [draw(rng, before), one, draw(rng, room - before)]
            )
            bits = Ccsds415Frame(60).bits(data)[LEAD:]
            end = 56 + before + one.size
            reader = FrameReader(Ccsds415Frame(1))
            first = reader.push(bits[:end])
            if save:
                blob = reader.get_state()
                reader = FrameReader(Ccsds415Frame(1))
                reader.set_state(blob)
            last = reader.push(bits[end:])
            both += (first, last, reader.good_frames) == (1, 1, 2)
        out.append(both)
    return out


def cuts():
    """One noisy stream, in one call, in pieces, and saved at every call."""
    rng = np.random.default_rng(42148)
    octets = rng.choice([1, 3, 17, 72, 400], 400)
    _, bits, _ = frames(rng, octets, rng.choice([0, 16, 64], octets.size))
    bits = bits ^ (rng.random(bits.size) < 2e-3).astype(np.uint8)
    said = []
    for piece, save in ((None, False), (300, False), (900, True)):
        reader, rows, data = read(bits, piece, rng, save)
        said.append(
            (
                rows.tobytes(),
                np.concatenate(data).tobytes(),
                reader.good_frames,
                reader.bad_frames,
            )
        )
    return said


def slips():
    """`at` against the frames' own lengths, with bits lost and gained."""
    rng = np.random.default_rng(42149)
    out = []
    for slip in (-2, -1, 0, 1, 2):
        _, bits, at = frames(rng, np.full(20, 17), 64)
        cut = int(at[10]) - 40  # in the run ahead of the eleventh
        if slip < 0:
            bits = np.delete(bits, np.arange(cut, cut - slip))
        else:
            bits = np.insert(bits, cut, draw(rng, slip))
        _, f, _ = read(bits)
        n = 64 + FIXED + 8 * 17
        d = np.diff(f["at"].astype(np.int64)) - n
        out.append((slip, f.size, d[d != 0].tolist()))
    return out


def telemetry():
    """The CCSDS telemetry frame: RS(255,223) by 5, randomised."""
    rng = np.random.default_rng(421410)
    info = 8 * 223 * 5
    data = draw(rng, info)

    def describe(payload):
        d = FrameDesc()
        d.add_field("marker", field_bits("0x1ACFFC1D"))
        if payload is None:
            d.add_data("frame", info)
        else:
            d.add_field("frame", payload)
        d.add_derived("parity", 8 * 32 * 5)
        d.add_stage_over(STAGE_RS, "frame", "parity", depth=5)
        d.add_stage_over(STAGE_RANDOMISE, "frame", "parity")
        return d

    sent = describe(data)
    sent.build()
    reader = FrameReader(describe(None))
    out = []
    for burst in (0, 20, 40, 60, 80, 81):
        bits = sent.bits() ^ np.uint8(1)
        bits[[2, 14, 30]] ^= 1  # three errors in the marker
        bits[32 + 8 * 100 : 32 + 8 * (100 + burst)] ^= 1
        got = reader.push(bits)
        f = reader.frames()
        ok = got == 1 and np.array_equal(reader.frame_data(0), data)
        out.append((burst, got, ok, int(f["symbols"][0]) if got else None))
    return reader.max_errors, out


def uplink():
    """The coded CCSDS uplink frame: BCH, a CRC and the randomizer."""
    rng = np.random.default_rng(421811)
    octets, words, sent_a_row = 22, 4, 100
    start = field_bits("0xEB90")

    fill = np.arange(56 * words - 8 * octets - 16, dtype=np.uint8) % 2

    def describe(payload=None):
        d = FrameDesc()
        d.add_field("start", start)
        if payload is None:
            d.add_data("frame", 8 * octets)
        else:
            d.add_field("frame", payload)
        d.add_derived("fecf", 16)
        d.add_field("fill", fill)
        d.add_derived("check", 8 * words)
        d.add_field("tail", field_bits("0xC5C5C5C5C5C5C579"))
        d.add_stage_over(STAGE_CRC16, "frame", "fecf")
        d.add_stage_over(STAGE_RANDOMISE, "frame", "fecf", depth=3)
        d.add_stage_over(STAGE_BCH, "frame", "check")
        d.build()
        return d

    d = describe()
    out = []
    for hit, second in ((0, 0), (1, 0), (2, 0), (4, 0), (4, 1)):
        right = given = 0
        said = set()
        for _ in range(sent_a_row):
            data = draw(rng, 8 * octets)
            bits = describe(data).bits() ^ np.uint8(1)
            for w in rng.permutation(words)[:hit]:
                at = start.size + 64 * w + rng.permutation(63)[: 1 + second]
                bits[at] ^= 1
            reader = FrameReader(d)
            got = reader.push(bits)
            given += got
            if got == 1:
                f = reader.frames()[0]
                said.add((int(f["corrected"]), int(f["units"])))
                right += np.array_equal(reader.frame_data(0), data)
        out.append((hit, second, given, right, said))
    return sent_a_row, words, out


def marker_only(bits):
    d = FrameDesc()
    d.add_field("sync", bits)
    d.add_field("data", np.zeros(32, np.uint8))
    d.add_derived("crc", 16)
    d.add_stage_over(STAGE_CRC16, "data", "crc")
    return d


def tolerances():
    out = []
    for name in ("EB90", "FAF320", "1ACFFC1D", "11 bits", "AAAAAAAA", "FFFF"):
        bits = (
            field_bits("0x7AC")[1:]
            if name == "11 bits"
            else field_bits("0x" + name)
        )
        try:
            said = str(FrameReader(marker_only(bits)).max_errors)
        except ValueError:
            said = "refused"
        out.append((name, said))
    return out


def sensitivity():
    """Each marker with 1 bit in 10 wrong, and in random bits alone."""
    rng = np.random.default_rng(421411)
    noise = draw(rng, NOISE)
    out = []
    for name in LONGER:
        marker = field_bits("0x" + name)
        n = marker.size
        d = FrameDesc()
        d.add_field("sync", marker)
        d.add_data("data", 8)
        reader = FrameReader(d)
        allowed = reader.max_errors
        clean = np.concatenate([marker, np.zeros(8, np.uint8)])
        wrong = (rng.random((TRIES, n + 8)) < WORST).astype(np.uint8)
        missed = 0
        for bits in clean ^ wrong:
            reader.reset()
            missed += reader.push(bits) == 0
        reader.reset()
        out.append((n, allowed, missed, reader.push(noise)))
    return out


def within(n, most, p):
    """The chance of at most `most` wrong bits in `n`."""
    return sum(
        math.comb(n, k) * p**k * (1 - p) ** (n - k) for k in range(most + 1)
    )


def refused(make):
    try:
        make()
    except ValueError as e:
        return str(e)
    return ""


def marks():
    """set_marker() and set_fixed(), and what each keeps out."""
    rng = np.random.default_rng(421411)

    def frame(ident, fixed):
        d = FrameDesc()
        d.add_field("sync", MARKER)
        d.add_field("id", field_bits(ident))
        d.add_field("data", np.zeros(8, np.uint8))
        d.add_derived("crc", 16)
        d.add_stage_over(STAGE_CRC16, "id", "crc")
        if fixed:
            d.set_fixed("id")
        return d

    same = 0
    out = {}
    for fixed in (False, True):
        reader = FrameReader(frame("0x5A", fixed))
        for ident in ("0x5A", "0x5B"):
            sent = frame(ident, fixed)
            sent.build()
            plain = frame(ident, False)
            plain.build()
            same += np.array_equal(sent.bits(), plain.bits())
            out[fixed, ident] = reader.push(sent.bits())
            reader.reset()

    def two(name):
        d = FrameDesc()
        d.add_field("sync", MARKER)
        d.add_field("id", draw(rng, 24))
        d.add_data("data", 8)
        if name:
            d.set_marker(name)
        return FrameReader(d)

    words = refused(lambda: two(None))
    two("sync")
    return out, same, words


def known_bits():
    """`ber()` on 415 frames one behind the other, at a known bit error rate:
    with all of the run ahead of each marker, and with some of it missing."""
    rng = np.random.default_rng(421415)
    out = []
    for es in (4.0, 6.0):
        p = 0.5 * math.erfc(math.sqrt(10 ** (es / 10)))
        for missing in (0, 20, 203):
            sent = [
                Ccsds415Frame(17).bits(draw(rng, 136))[missing:]
                for _ in range(1000)
            ]
            bits = np.concatenate(sent)
            bits = bits ^ (rng.random(bits.size) < p).astype(np.uint8)
            reader = FrameReader(Ccsds415Frame(1), conf=0.999)
            reader.push(bits)
            reader.end()
            out.append((es, missing, p, reader.ber()))
    noise = FrameReader(Ccsds415Frame(1))
    noise.push(draw(rng, 2_000_000))
    noise.end()
    return out, noise


def against_truth():
    """`true_ber()` and `true_fer()` at a known bit error rate, with every
    tenth frame taken out, for a list and for two sequences; and good frames
    against a sequence that they are not."""
    rng = np.random.default_rng(421416)
    p = 0.5 * math.erfc(math.sqrt(10**0.6))
    sent = Ccsds415Frame(17)
    n = 1000
    out = []
    for name in ("list", "PN9", "PN23"):
        reader = FrameReader(sent, conf=0.999)
        length = int(name[2:]) if name != "list" else 0
        if length:
            pn = PN(seed=1, length=length, lfsr="fibonacci")
            reader.set_truth_pn(length)
        good = wrong = found = 0
        for i in range(n):
            data = pn.generate(136) if length else draw(rng, 136)
            if not length:
                reader.add_truth(data)
            bits = sent.bits(data)
            if i % 10 == 5:
                reader.push(np.zeros_like(bits))
                continue
            hit = (rng.random(bits.size) < p).astype(np.uint8)
            reader.push(bits ^ hit)
            # of a frame: marker, 40 bits of header, data, 16 of CRC
            # one error in the marker is allowed, and none behind it
            good += hit[403:419].sum() <= 1 and hit[419:].sum() == 0
            wrong += int(hit[-152:-16].sum())
            found += 1
        reader.end()
        out.append(
            (
                name,
                reader.true_ber(),
                reader.true_fer(),
                reader.truth_counts(),
                (good, wrong, found, n),
            )
        )
    other = FrameReader(sent)
    other.set_truth_pn(11)
    pn = PN(seed=1, length=9)
    for _ in range(100):
        other.push(sent.bits(pn.generate(136)))
    other.end()
    return p, out, other


def against_truth_weak():
    """No good frame at all: 1 bit in 20 wrong anywhere, so in the markers and
    the headers as well."""
    rng = np.random.default_rng(4214161)
    p, n = 0.05, 1000
    sent = Ccsds415Frame(64)
    reader = FrameReader(sent, conf=0.999)
    reader.set_truth_pn(15)
    pn = PN(seed=1, length=15, lfsr="fibonacci")
    for _ in range(n):
        bits = sent.bits(pn.generate(512))
        reader.push(bits ^ (rng.random(bits.size) < p).astype(np.uint8))
    reader.end()
    return p, n, reader.true_ber(), reader.true_fer(), reader.truth_counts()


def characterise() -> dict:
    d = {
        "length": every_length(),
        "runs": runs_before(),
        "false": false_starts(),
        "rates": rates(),
        "passes": wrong_passes(),
        "marker": marker_in_data(),
        "wrong": wrong_length(),
        "inner": inner(),
        "cuts": cuts(),
        "slips": slips(),
        "tm": telemetry(),
        "uplink": uplink(),
        "tolerance": tolerances(),
        "sensitivity": sensitivity(),
        "marks": marks(),
        "known": known_bits(),
        "truth": against_truth(),
        "weak": against_truth_weak(),
    }
    R.md("## 2. Characterisation")
    R.md()
    R.md("### 2.1 Every length, in either sign, after any run")
    R.md()
    n, right, out, bad = d["length"]
    R.table(
        ["", "frames", "right"],
        [
            ["every length, 1 to 1,017 octets, shuffled", f"{n}", f"{right}"],
            *[
                [
                    f"runs of 0 to 256 from a {first}, "
                    + ("complemented" if sign else "as sent"),
                    "257",
                    f"{k}",
                ]
                for first, sign, k in d["runs"]
            ],
        ],
    )
    R.md(
        "Right is the place, the sign and every data bit. One description, "
        "of 1 octet, reads them all. In the first row the frames follow each "
        "other with 0, 8, 64 or 128 bits of run between them, each in a sign "
        f"of its own; {out} came out and {bad} counted as bad."
    )
    R.md()
    R.md("### 2.2 Random bits")
    R.md()
    starts, good, bad, bare = d["false"]
    R.table(
        ["in 20,000,000 random bits", "seen", "worked out"],
        [
            [
                "starts: 16 bits, one may be wrong, either sign",
                f"one in {NOISE / starts:.0f}",
                f"one in {65536 / 34:.0f}",
            ],
            ["good 415 frames", f"{good}", f"{NOISE * 34 / 2**36:.2g}"],
            ["bad 415 frames", f"{bad}", ""],
        ],
    )
    R.md(
        "A good one needs a start, the version and the spare bits (16 times "
        "fewer) and a CRC of 16 bits. Noise counts as bad frames, so leave "
        "out of the rate what was pushed with no signal there."
    )
    rate = bare.fer()
    R.md()
    R.md(
        "The starts were found with a description that has no check. Each "
        "came out as a frame, and `fer()` stayed at "
        f"{rate.lo:g} to {rate.hi:g}: what is not checked is not counted."
    )
    R.md()
    R.md("### 2.3 Frames are lost to bit errors, and to nothing else")
    R.md()
    R.table(
        [
            "data octets",
            "Es/N0",
            "lost",
            "rate, 99.9 %",
            "from the bit errors",
            "`fer()`",
        ],
        [
            [
                f"{k}",
                f"{es:.0f} dB",
                f"{lost} of {SENT}",
                f"{lo:.4f} to {hi:.4f}",
                f"{want:.4f}",
                f"{r.fer().p_hat:.4f}",
            ]
            for k, es, lost, lo, hi, want, r, _ in d["rates"]
        ],
    )
    R.md(
        "Frames that follow each other with nothing between. The transfer "
        "frame, which the header and the guide count, has 7 octets more than "
        "its data: 15, 24 and 79. The rate worked "
        "out is a start with at most one error and no error after it. "
        "`fer()` knows only the frames it found, so it reads low: "
        f"{R.ref('fer_reads_low')}."
    )
    R.md()
    bad, wrong = d["passes"]
    _lo, _hi = wilson(wrong, bad, 0.999)
    R.table(
        ["at 4 dB, 17 octets of data", "seen", "a CRC of 16 bits"],
        [
            ["damaged frames refused", f"{bad}", ""],
            [
                "damaged frames given out as good",
                f"{wrong}",
                f"{bad / 65536:.1f}",
            ],
        ],
    )
    R.md(
        "So a passed check is not a proof. On a weak signal look at the "
        "fields as well, or mark those that never change with "
        "`FrameDesc.set_fixed()`."
    )
    R.md()
    R.md("### 2.4 Starts in a frame, and frames in a frame")
    R.md()
    right, out, bad = d["marker"]
    R.table(
        ["", "of", "right"],
        [
            ["data that is the marker over and over", "10", f"{right}"],
            [
                "the frame behind one whose length says 512 octets more",
                "200",
                f"{d['wrong']}",
            ],
            ["a frame in another one's data: both out", "100", d["inner"][0]],
            ["the same, saved between the two ends", "100", d["inner"][1]],
        ],
    )
    R.md("The second row's frame comes out with its own last bit.")
    R.md()
    R.md("### 2.5 Calls, saves and slips change nothing they should not")
    R.md()
    whole, pieces, saved = d["cuts"]
    R.table(
        ["400 frames with 1 bit in 500 wrong", "good", "bad", "same rows"],
        [
            [name, f"{c[2]}", f"{c[3]}", "yes" if c[:2] == whole[:2] else "NO"]
            for name, c in (
                ("in one call", whole),
                ("in calls of 1 to 299 bits", pieces),
                ("saved and restored at every call", saved),
            )
        ],
    )
    R.table(
        ["bits lost or gained", "frames out", "steps in `at` that are off"],
        [
            [f"{s:+d}" if s else "0", f"{n}", f"{x or 'none'}"]
            for s, n, x in d["slips"]
        ],
    )
    R.md(
        "Twenty frames, the bits lost or gained in the run between two. A "
        "step is one row's `at` less the last one's, less the frame's length."
    )
    R.md()
    R.md("### 2.6 The telemetry frame shows its margin")
    R.md()
    _errors, rows = d["tm"]
    R.table(
        ["symbols in error", "frame", "`symbols`"],
        [
            [
                f"{b}",
                "right" if ok else "not given out",
                "" if s is None else f"{s}",
            ]
            for b, _, ok, s in rows
        ],
    )
    R.md(
        "CCSDS 131.0-B's frame: a 32-bit marker, five Reed-Solomon codewords "
        "interleaved and the randomizer, complemented, with three errors in "
        "its marker as well. The code repairs a burst of 80 symbols, and "
        "`symbols` rises all the way there while `passed` stays 1."
    )
    R.md()
    R.md("### 2.7 What a marker allows, and the two marks")
    R.md()
    R.table(
        ["marker", "errors allowed"],
        [[f"`{m}`", e] for m, e in d["tolerance"]],
    )
    R.md(
        "Left alone, `max_errors` is the fewest errors at which a marker is "
        "missed no more often than `EB90` with its one, with 1 bit in 10 "
        f"wrong. {TRIES:,} of each sent like that, and {NOISE:,} random bits:"
    )
    R.md()
    rows = []
    for n, most, missed, starts in d["sensitivity"]:
        hi = wilson(starts, NOISE, 0.999)[1]
        rows.append(
            [
                f"{n} bits",
                most,
                f"{missed / TRIES:.3f}",
                f"{1 - within(n, most, WORST):.3f}",
                f"one in {NOISE / starts:,.0f}"
                if starts
                else f"none, so over one in {1 / hi:,.0f}",
                f"one in {0.5 / within(n, most, 0.5):,.0f}",
            ]
        )
    R.table(
        [
            "marker",
            "errors allowed",
            "missed",
            "worked out",
            "starts in random bits",
            "worked out",
        ],
        rows,
    )
    out, _, words = d["marks"]
    R.table(
        ["frames sent with", "`id` not fixed", "`id` fixed at `5A`"],
        [
            [
                f"`id` {i}",
                "out" if out[False, "0x" + i] else "no frame",
                "out" if out[True, "0x" + i] else "no frame",
            ]
            for i in ("5A", "5B")
        ],
    )
    R.md(
        "Both frames pass their CRC. A description with two fields that "
        "could be the marker is refused until `set_marker()` names one: "
        f'"{words}".'
    )
    R.md()
    R.md("### 2.8 The coded uplink frame")
    R.md()
    sent, words, rows = d["uplink"]
    R.table(
        ["codewords hit", "errors in each", "frames given out", "right"],
        [
            [
                f"{hit} of {words}",
                f"{1 + second}" if hit else "",
                f"{g}",
                f"{k}",
            ]
            for hit, second, g, k, _ in rows
        ],
    )
    R.md(
        f"CCSDS 231.0-B-4's frame, {sent} a row, complemented: the start "
        f"sequence, {words} BCH codewords that hold 22 octets and their CRC, "
        "randomized, and the tail. The code repairs one error a codeword, and "
        "`corrected` says how many needed it."
    )
    R.md()
    R.md("### 2.9 The bits ahead of the marker")
    R.md()
    known, noise = d["known"]
    R.table(
        [
            "Es/N0",
            "missing of 403",
            "known bits compared",
            "`ber()`, 99.9 %",
            "bit error rate",
        ],
        [
            [
                f"{es:.0f} dB",
                f"{missing}",
                f"{b.symbols}",
                f"{b.lo:.2e} to {b.hi:.2e}",
                f"{p:.2e}",
            ]
            for es, missing, p, b in known
        ],
    )
    R.md(
        "1,000 frames of 17 octets a row, damaged at the rate in the last "
        "column. In 2,000,000 random bits the reader counted "
        f"{noise.bad_frames} bad frames and compared {noise.ber().symbols} "
        "bits."
    )
    R.md()
    R.md("### 2.10 Against what was sent")
    R.md()
    p, truth, other = d["truth"]
    R.table(
        [
            "sent as",
            "`true_ber()`, 99.9 %",
            "bit error rate",
            "lost of 1,000",
            "`true_fer()`",
            "missed",
        ],
        [
            [
                name,
                f"{b.lo:.2e} to {b.hi:.2e}",
                f"{p:.2e}",
                f"{n - good}",
                f"{f.p_hat:.3f}",
                f"{c.missed}",
            ]
            for name, b, f, c, (good, _, _, n) in truth
        ],
    )
    R.md(
        "1,000 frames of 17 octets a row at 6 dB, every tenth taken out. "
        "`lost` is counted from the errors put in. 100 good frames of PN9 "
        "against a PN11: "
        f"{other.truth_counts().unplaced} unplaced, and `true_fer()` is "
        f"{other.true_fer().p_hat}. From 4 to 8 dB, and how often a single "
        "frame is placed by its data alone: "
        "`native/validation/frame_reader_rates.c`."
    )
    R.md()
    p, n, b, f, c = d["weak"]
    R.md(
        f"No good frame at all: {n:,} frames of 64 octets of a PN15 with "
        f"1 bit in {1 / p:.0f} wrong, markers and headers included. "
        f"{c.bad} were found and compared, {c.missed} missed, {c.wrong} "
        f"wrong, {c.gaps} gaps. `true_ber()` is {b.lo:.4f} to {b.hi:.4f} "
        f"(99.9 %), and `true_fer()` {f.p_hat:.3f} of {f.symbols} frames."
    )
    R.md()
    return d


def review() -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "fer_reads_low",
        "BY DESIGN",
        "**`fer()` reads low when frames are lost by their start or their "
        "length** (§2.3). It counts without knowing what was sent, so a "
        "frame it never found is not in it, and a damaged length covers the "
        "frames behind it. How low, by length and Es/N0, is what "
        "`native/validation/frame_reader_rates.c` prints. Where the data "
        "sent is known, `true_fer()` is the rate (§2.10).",
    )


def limits(d: dict) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md(
        "Claims a caller may rely on. A failure here is a regression, not a "
        "new finding."
    )
    R.md()
    n, right, out, bad = d["length"]
    R.limit(
        n == right == out == 1017 and bad == 0,
        "`FrameReader` finds a frame of every legal 415 length, 1 to 1,017 "
        "octets, once, in either sign, with every data bit right",
    )
    R.limit(
        all(k == 257 for *_, k in d["runs"]),
        "The run ahead of the marker, of any length to 256 and from a one "
        "or a zero, moves neither the place nor the sign",
    )
    starts, good, _, bare = d["false"]
    lo, hi = wilson(starts, NOISE, 0.999)
    R.limit(
        lo <= 34 / 65536 <= hi,
        "Random bits start a false frame once in 1,928 with the default "
        "tolerance (99.9 % interval)",
    )
    R.limit(good == 0, "20,000,000 random bits give no good 415 frame")
    R.limit(
        starts > 0
        and (bare.good_frames, bare.bad_frames) == (0, 0)
        and (bare.fer().lo, bare.fer().hi) == (0.0, 1.0),
        "Frames without a check are given out and not counted: `fer()` stays "
        "at 0 to 1",
    )
    for k, es, lost, lo, hi, want, reader, wrong in d["rates"]:
        R.limit(
            lo <= want <= hi,
            f"{k} data octets at {es:.0f} dB: frames are lost as often as the "
            "bit errors say (99.9 % interval)",
        )
        R.limit(
            reader.good_frames == SENT - lost + wrong
            and reader.fer().p_hat <= hi,
            f"{k} data octets at {es:.0f} dB: `good_frames` is the frames "
            "given out, and `fer()` is not above the true rate",
        )
    bad, wrong = d["passes"]
    lo, hi = wilson(wrong, bad, 0.999)
    R.limit(
        lo <= 1 / 65536 <= hi,
        "A damaged frame is given out as good as often as a CRC of 16 bits "
        "lets it through, one in 65,536 (99.9 % interval)",
    )
    known, noise = d["known"]
    R.limit(
        all(b.lo <= p <= b.hi and b.errors > 100 for _, _, p, b in known),
        "`ber()` is the bit error rate of the stream at 4 and 6 dB, with the "
        "described run ahead of the marker and with 20 or 203 of its 403 bits "
        "missing (99.9 % interval)",
    )
    R.limit(
        noise.bad_frames > 0
        and noise.ber().symbols == 0
        and math.isnan(noise.ber().p_hat),
        "`ber()` counts nothing in 2,000,000 random bits, though they hold "
        "bad frames, and is then NaN and not 0",
    )
    p, truth, other = d["truth"]
    R.limit(
        all(
            b.lo <= p <= b.hi
            and (f.errors, f.symbols) == (n - good, n)
            and (c.good, c.unplaced, c.gaps) == (good, 0, 0)
            and b.errors <= wrong
            and c.missed + c.bad == n - good
            for _, b, f, c, (good, wrong, _, n) in truth
        ),
        "`true_fer()` is the share of frames lost, the missing ones "
        "included, and `true_ber()` the bit error rate, for a list, a PN9 "
        "and a PN23 at 6 dB (99.9 % interval)",
    )
    p, n, b, f, c = d["weak"]
    R.limit(
        c.good == 0
        and c.gaps == 0
        and b.lo <= p <= b.hi
        and b.symbols > 512 * n / 2
        and f.p_hat == 1.0
        and n - 10 <= f.symbols <= n,
        "With no good frame at all, 1 bit in 20 wrong in markers and headers "
        "too, `true_ber()` is the bit error rate of a PN15 (99.9 % interval), "
        "and `true_fer()` is 1 over all but the few frames at the two ends",
    )
    R.limit(
        other.truth_counts().unplaced == 100
        and other.true_fer().symbols == 0
        and math.isnan(other.true_fer().p_hat),
        "Frames of another sequence give no rate, NaN and not 0, and all "
        "100 of them are `unplaced`",
    )
    R.limit(
        d["marker"] == (10, 10, 0),
        "Data that is the marker over and over costs no frame",
    )
    R.limit(
        d["wrong"] == 200,
        "A frame behind one with a wrong length comes out with its own last "
        "bit",
    )
    R.limit(
        d["inner"] == [100, 100],
        "A frame in another one's data comes out, and so does the outer one, "
        "with a save between the two as well",
    )
    whole, pieces, saved = d["cuts"]
    R.limit(whole == pieces, "How the stream is cut into calls is not seen")
    R.limit(
        whole == saved,
        "A reader saved and restored at every call gives the same rows, data "
        "and counts",
    )
    R.limit(
        all(k == 20 and x == ([s] if s else []) for s, k, x in d["slips"]),
        "`at` counts the bits pushed: bits lost or gained between two frames "
        "show there, and nothing else does",
    )
    errors, rows = d["tm"]
    R.limit(
        errors == 3
        and all(ok and s == b for b, _, ok, s in rows[:-1])
        and rows[-1][1] == 0,
        "The telemetry frame is right with 3 marker errors and up to 80 "
        "symbols repaired, `symbols` says how many, and 81 is refused",
    )
    R.limit(
        d["tolerance"]
        == [
            ("EB90", "1"),
            ("FAF320", "2"),
            ("1ACFFC1D", "3"),
            ("11 bits", "refused"),
            ("AAAAAAAA", "refused"),
            ("FFFF", "refused"),
        ],
        "`max_errors` is worked out from the marker's bits, and a marker "
        "that no tolerance makes safe is refused",
    )
    seen = d["sensitivity"]
    R.limit(
        [r[:2] for r in seen] == [(16, 1), (24, 2), (32, 3), (64, 6)]
        and all(
            lo <= 1 - within(n, most, WORST) <= hi
            and 1 - within(n, most, WORST) <= 1 - within(16, 1, WORST) + 1e-12
            for n, most, missed, _ in seen
            for lo, hi in [wilson(missed, TRIES, 0.999)]
        ),
        "With 1 bit in 10 wrong, a marker of 24, 32 or 64 bits is missed no "
        "more often than `EB90`, and as often as worked out (99.9 % interval)",
    )
    R.limit(
        all(
            lo <= 2 * within(n, most, 0.5) <= hi
            for n, most, _, starts in seen
            for lo, hi in [wilson(starts, NOISE, 0.999)]
        )
        and seen[-1][3] == 0,
        "The longer the marker, the rarer a false start: as often as worked "
        "out for 24 and 32 bits, and none in 20,000,000 random bits for 64",
    )
    sent, words, rows = d["uplink"]
    R.limit(
        all(
            given == right == sent and said == {(hit, words + 1)}
            for hit, second, given, right, said in rows
            if not second
        ),
        "The coded uplink frame is right with one error in every BCH "
        "codeword, and `corrected` says how many codewords needed repair",
    )
    R.limit(
        rows[-1][2] == 0,
        "Two errors in each of its codewords and the frame is not given out",
    )
    out, same, words = d["marks"]
    R.limit(
        list(out.values()) == [1, 1, 1, 0] and same == 4,
        "`FrameDesc.set_fixed()` keeps out a frame with other bits there, "
        "and changes nothing that is sent",
    )
    R.limit(
        "set_marker" in words,
        "Two fields that could be the marker are refused until "
        "`FrameDesc.set_marker()` names one",
    )
    R.md()


def build(write: bool = True) -> Report:
    global R
    R = Report()
    R.md("# FrameReader — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "Frames out of a stream of bits, found by a frame description. "
        "Design and API, not restated here:\n\n"
        "- `native/inc/doppler/frame_reader/frame_reader_core.h` — every "
        "claim below\n"
        "- `native/tests/frame_reader/test_frame_reader_core.c` — the C "
        "tests\n"
        "- [Frames in the receiver]"
        "(../../../../../../docs/design/async-receiver-frame.md) — the rules, "
        "and why\n"
        "- [Reading frames]"
        "(../../../../../../docs/guide/reading-frames.md) — how to use it"
    )
    R.md()
    R.table(
        ["#", "claim in the header", "held by"],
        [
            ["C1", "each frame comes out with its last bit", "§2.4, C test"],
            ["C2", "found in either polarity, at any length", "§2.1"],
            ["C3", "a false start holds nothing up", "§2.4"],
            ["C4", "no frame with a wrong length or fixed field", "§2.7"],
            ["C5", "when a bad frame counts, and which", "C test"],
            ["C6", "a frame that starts in a good one is dropped", "C test"],
            ["C7", "a frame in another one's data comes out", "§2.4"],
            ["C8", "the calls are not seen", "§2.5, C test"],
            ["C9", "`at` counts from creation or reset()", "§2.5, C test"],
            ["C10", "`fer()` reads low on a weak signal", "§2.3"],
            ["C11", "`max_errors` when it is not given", "§2.2, §2.7"],
            ["C12", "a convolutional last stage is left out", "C test"],
            ["C13", "end() counts a frame under way", "C test"],
            ["C14", "`symbols` rises before frames are lost", "§2.6"],
            ["C15", "a refusal says why and changes nothing", "C test"],
            ["C16", "a blob restores the middle of a frame", "§2.5, C test"],
            ["C17", "a frame with no check is not counted", "§2.2, C test"],
            [
                "C18",
                "a BCH code corrects one error a codeword",
                "§2.8, C test",
            ],
            ["C19", "`ber()`, which bits it compares", "§2.9, C test"],
            ["C20", "`true_ber()` and `true_fer()`", "§2.10, C test"],
            ["C21", "`unplaced` and `gaps`: what they leave", "§2.10, C test"],
            ["C22", "what was sent is not in the saved state", "test"],
        ],
    )
    d = characterise()
    review()
    limits(d)
    R.executive(
        "frame_reader",
        source="Generated by `validate.py` in this folder, on streams of "
        "bits.",
        takeaways=[
            "**One description reads every length**, in either sign, with "
            "nothing between the frames (§2.1).",
            "**Frames are lost to bit errors and to nothing else** (§2.3).",
            "**A passed check is not a proof**: a CRC of 16 bits lets one "
            "damaged frame in 65,536 through (§2.3).",
            "**`fer()` needs no truth, and reads low for it** "
            f"(§2.3, {R.ref('fer_reads_low')}).",
            "**`ber()` needs none either**, and is the bit error rate (§2.9).",
            "**Told what is sent, it gives the true rates**, missed frames "
            "included (§2.10).",
            "**An outer code shows its margin**: `symbols` rises long before "
            "a frame is lost (§2.6).",
        ],
    )
    R.summary("")
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))

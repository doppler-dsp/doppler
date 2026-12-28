"""Draw the async DSSS receiver's diagrams, and its pool's.

Each function draws one picture into ``docs/assets/`` with ``svg_diagram``.
Change the picture here and run ``make docs-relink``; ``--check``, which CI
runs, fails when a committed file is not what this script writes.

Usage::

    python scripts/gen_receiver_diagrams.py --write
    python scripts/gen_receiver_diagrams.py --check
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from svg_diagram import (
    BAND,
    BAND_EDGE,
    BLUE_INK,
    GRAY,
    GREEN,
    GREEN_FILL,
    GREEN_INK,
    LINE,
    Diagram,
)

ASSETS = Path(__file__).resolve().parent.parent / "docs" / "assets"


def blocks() -> str:
    """Return the block diagram of the receiver at CCSDS 415.1-B-1."""
    d = Diagram(
        1200,
        1538,
        "AsyncDsssReceiver at CCSDS 415.1-B-1, block diagram",
        "Block diagram: the capture feeds the search, the refine stage "
        "and the tracking stage. The search's hit starts the refine; "
        "the refine hands frequency, code phase and start sample to "
        "tracking, or refuses the hit and the search goes on. Tracking "
        "removes the carrier and the code, then demodulates. Each lock "
        "flag is drawn on the box that makes it, and locked is all of "
        "them up. With the code and symbol flags both down the loops "
        "coast; down for longer than fade_hold_s, the receiver "
        "searches again, by itself with reacquire on, or after the "
        "caller's reset() with it off.",
    )
    d.label(
        20,
        26,
        "AsyncDsssReceiver at CCSDS 415.1-B-1",
        size=18,
        weight=700,
        anchor="start",
    )
    d.label(
        20,
        46,
        "Symbols: <i>italic</i> is set, by the signal, the "
        "capture or an argument; <b>bold</b> is derived "
        "when the receiver is built; <u>underlined</u> is a"
        " constant in the code.",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    d.line("800,22 850,22")
    d.label(860, 27, "samples", size=13, anchor="start")
    d.line("940,22 990,22", control=True)
    d.label(1000, 27, "control", size=13, anchor="start")
    d.box(12, 62, 56, 26, "capture")
    d.label(40, 104, "<i>Fs</i>", size=15)
    d.line("40,126 40,580", head=False)
    d.band(80, 66, 1080, 170)
    d.polygon(
        "279,103 1139,103 1139,231 279,231",
        fill="none",
        stroke="#8a929c",
        width=1.4,
    )
    d.rect(291, 95, 82, 16, fill=BAND, stroke=None)
    d.label(296, 107, "Correlator", size=14, weight=600, anchor="start")
    d.label(
        118, 89, "DELAY-DOPPLER SEARCH", size=16, weight=700, anchor="start"
    )
    d.label(
        352,
        89,
        "detects a signal and estimates its code phase and "
        "Doppler; runs only while none is held",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    d.box(
        118,
        112,
        150,
        86,
        "Resampler",
        (
            "<b>N</b> samples a",
            "nominal epoch",
            "<i>Fs</i> to <b>N</b> / <b>T</b>",
        ),
    )
    d.line("40,155 118,155")
    d.dot(40, 155)
    d.line("268,155 290,155")
    d.line("440,155 462,155")
    d.line("612,155 634,155")
    d.line("784,155 806,155")
    d.line("956,155 978,155")
    d.band(80, 270, 1080, 190)
    d.label(118, 293, "REFINE", size=16, weight=700, anchor="start")
    d.label(
        244,
        293,
        "once a hit, over <b>R</b> blocks of <i>B</i> / <i>V</i> symbols",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    d.mixer(140, 366)
    d.line("40,366 125,366")
    d.dot(40, 366)
    d.box(90, 410, 100, 44)
    d.label(140, 428, "LO", size=14, weight=600)
    d.label(140, 445, "hit's Doppler", fill=GRAY)
    d.line("140,410 140,381", control=True)
    d.box(
        196,
        326,
        164,
        83,
        "Dll",
        (
            "own code loop, rate",
            "aided by the hit;",
            "<b>Q</b> sums a period",
        ),
    )
    d.line("155,366 196,366")
    d.box(
        416,
        326,
        150,
        83,
        "add <b>Q</b> / <b>K</b> at a time",
        (
            "<b>K</b> sums a period,",
            "then square: data",
            "drops out",
        ),
    )
    d.box(600, 326, 190, 83)
    d.label(695, 347, "PolynomialPhaseEstimator", size=13, weight=600)
    d.label(695, 364, "one transform: its", fill=GRAY)
    d.label(695, 381, "peak is twice the", fill=GRAY)
    d.label(695, 398, "frequency left", fill=GRAY)
    d.line("360,366 416,366")
    d.line("566,366 600,366")
    d.polygon("913,300 1001,366 913,432 825,366")
    d.label(913, 355, "hand over?", size=14, weight=600)
    d.label(913, 373, "is the peak over", fill=GRAY)
    d.label(913, 390, "its noise?", fill=GRAY)
    d.line("790,366 825,366", control=True)
    d.line("1053,198 1053,270", control=True)
    d.label(
        1040, 257, "hit: code phase and Doppler", fill=BLUE_INK, anchor="end"
    )
    d.line("1001,366 1184,366 1184,155 1161,155", control=True)
    d.label(1074, 357, "no: refused", fill=BLUE_INK)
    d.label(1074, 384, "search from next block", fill=BLUE_INK)
    d.band(80, 494, 1080, 338)
    d.polygon(
        "166,529 992,529 992,815 432,815 432,716 166,716",
        fill="none",
        stroke="#8a929c",
        width=1.4,
    )
    d.rect(173, 521, 32, 16, fill=BAND, stroke=None)
    d.label(178, 533, "Dll", size=14, weight=600, anchor="start")
    d.label(
        118,
        517,
        "TRACK 1: remove carrier and code",
        size=16,
        weight=700,
        anchor="start",
    )
    d.box(
        212,
        650,
        176,
        60,
        "code loop",
        (
            "early − late, one",
            "update a symbol",
        ),
    )
    d.box(
        212,
        744,
        176,
        60,
        "CarrierNda",
        (
            "carrier loop, squared error",
            "÷ mean signal power",
        ),
    )
    d.box(
        448,
        638,
        170,
        66,
        "⌈<b>P</b>⌉ timing guesses",
        (
            "⌊<b>P</b>⌋ − 1 sums each, over",
            "<u>A</u> symbols: strongest",
        ),
    )
    d.box(
        448,
        738,
        170,
        66,
        "one-period window",
        (
            "the strongest, each",
            "period: no data edge",
        ),
    )
    d.line("560,580 560,638")
    d.line("650,580 650,756 618,756")
    d.dot(560, 580)
    d.dot(650, 580)
    d.line("448,680 388,680")
    d.line("448,774 388,774")
    d.line("212,680 188,680 188,606 212,606", control=True)
    d.line("212,774 140,774 140,595", control=True)
    d.line("300,744 300,710", control=True)
    d.line("618,786 910,786 910,621", control=True)
    d.label(308, 731, "code rate", fill=BLUE_INK, anchor="start")
    d.label(146, 760, "phase", fill=BLUE_INK, anchor="start")
    d.label(196, 640, "code phase", fill=BLUE_INK, anchor="start")
    d.label(770, 780, "|prompt|", fill=BLUE_INK)
    d.label(
        445,
        517,
        "at <i>Fs</i>, in blocks of <i>Fs</i>·<b>T</b> "
        "samples rounded down; sums close on the code "
        "phase, not on blocks",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    d.mixer(140, 580)
    d.line("40,580 125,580")
    d.dot(40, 580)
    d.box(
        212,
        538,
        176,
        83,
        "code correlator",
        (
            "early, prompt, late",
            "and a noise tap;",
            "<i>S</i> sums a code period",
        ),
    )
    d.line("155,580 212,580")
    d.box(
        840,
        538,
        140,
        83,
        "feed-forward AGC",
        (
            "÷ mean |prompt|",
            "over <u>E</u> periods",
        ),
    )
    d.box(
        1010,
        538,
        136,
        83,
        "RateConverter",
        (
            "<i>S</i> sums a period",
            "to <i>U</i>·<i>Rs</i>",
        ),
    )
    d.line("388,580 840,580")
    d.label(735, 574, "prompt sums")
    d.line("980,580 1010,580")
    d.line("913,432 913,494", control=True)
    d.label(
        900,
        481,
        "yes: frequency to the carrier loop, code phase and"
        " first rate to the code loop",
        fill=BLUE_INK,
        anchor="end",
    )
    d.band(80, 866, 1080, 194)
    d.box(212, 904, 356, 66)
    d.label(390, 931, "MpskReceiver", size=14, weight=600)
    d.label(
        390,
        950,
        "the library's demodulator, at <i>U</i> samples a symbol",
        fill=GRAY,
    )
    d.box(720, 896, 190, 82)
    d.label(815, 919, "correct the sign", size=14, weight=600)
    d.label(815, 936, "read in the code-only gap:", fill=GRAY)
    d.label(815, 953, "<u>W</u> decisions, few changes,", fill=GRAY)
    d.label(815, 970, "one sign", fill=GRAY)
    d.line("568,937 720,937")
    d.label(644, 930, "at <i>Rs</i>")
    d.line("910,937 1120,937")
    d.label(1015, 930, "symbols", size=13.5, weight=600)
    d.label(
        118, 889, "TRACK 2: demodulate", size=16, weight=700, anchor="start"
    )
    d.line("1078,621 1078,849 104,849 104,937 212,937")
    d.label(700, 844, "<i>U</i>·<i>Rs</i>")
    d.box(290, 112, 150, 86)
    d.label(365, 128, "stack the epochs", size=14, weight=600)
    d.rect(326, 134, 102, 9, fill="#d9dde2", width=0.8)
    d.rect(326, 143, 102, 9, fill="#d9dde2", width=0.8)
    d.rect(326, 152, 102, 9, fill="#d9dde2", width=0.8)
    d.rect(326, 161, 102, 9, fill="#257de0", width=0.8)
    d.rect(326, 170, 102, 9, fill="none", width=0.8, dash="3 3")
    d.label(312.5, 157, "D", weight=700)
    d.label(365, 193, "<b>N</b> samples a row", size=12, fill=GRAY)
    d.box(
        462,
        112,
        150,
        86,
        "correlate each row",
        (
            "as it arrives: FFT,",
            "× conj(FFT(code)), IFFT:",
            "correlation at each delay",
        ),
    )
    d.box(
        634,
        112,
        150,
        86,
        "FFT each column",
        (
            "the <b>D</b> epochs at",
            "one delay, padded",
            "to 2<b>D</b> bins",
        ),
    )
    d.box(
        806,
        112,
        150,
        86,
        "detect",
        (
            "a peak over the",
            "surface's mean; <i>Pfa</i>",
            "false alarms a block",
        ),
    )
    d.box(
        978,
        112,
        150,
        86,
        "estimate",
        (
            "its place is the code",
            "phase and Doppler;",
            "sidelobes left out",
        ),
    )
    d.line(
        "290,203 290,208 440,208 440,203", head=False, stroke=GRAY, width=1.2
    )
    d.label(365, 224, "epoch × sample", weight=600)
    d.line(
        "462,203 462,208 612,208 612,203", head=False, stroke=GRAY, width=1.2
    )
    d.label(537, 224, "epoch × delay", weight=600)
    d.line(
        "634,203 634,208 784,208 784,203", head=False, stroke=GRAY, width=1.2
    )
    d.label(755, 224, "Doppler × delay", weight=600, anchor="end")
    d.rect(448, 704, 170, 20, fill=GREEN_FILL, stroke=GREEN, width=1.2)
    d.label(533, 718.5, "<f>code flag:</f> over noise tap", size=12, fill=GRAY)
    d.rect(212, 804, 176, 20, fill=GREEN_FILL, stroke=GREEN, width=1.2)
    d.label(
        300, 818.5, "<f>carrier flag:</f> <b>L</b> windows", size=12, fill=GRAY
    )
    d.rect(212, 970, 156, 20, fill=GREEN_FILL, stroke=GREEN, width=1.2)
    d.label(290, 984.5, "<f>symbol flag:</f> symbol phase", size=12, fill=GRAY)
    d.rect(368, 970, 200, 20, fill=GREEN_FILL, stroke=GREEN, width=1.2)
    d.label(
        468,
        984.5,
        "<f>timing flag:</f> centered, rate settled",
        size=12,
        fill=GRAY,
    )
    d.box(780, 988, 350, 64, lock=True)
    d.label(
        955, 1007, "locked: every flag up", size=14, weight=700, fill=GREEN_INK
    )
    d.label(
        955, 1026, "four tests in five fields: symbol_locked and", fill=GRAY
    )
    d.label(955, 1043, "demod_carrier_locked are one flag", fill=GRAY)
    d.band(80, 1090, 1080, 196)
    d.label(118, 1113, "HOLD AND RELEASE", size=16, weight=700, anchor="start")
    d.label(
        300,
        1113,
        "decided from the code and symbol flags, not from <f>locked</f>",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    d.polygon("220,1132 320,1188 220,1244 120,1188")
    d.label(220, 1183.5, "either up?", size=14, weight=600)
    d.label(220, 1200.5, "code or symbol flag", fill=GRAY)
    d.line("120,1188 60,1188 60,698 79,698", control=True)
    d.label(98, 1148, "yes: loops run", fill=BLUE_INK, anchor="start")
    d.line("320,1188 364,1188", control=True)
    d.label(341, 1180, "no", fill=BLUE_INK)
    d.box(364, 1137, 232, 102)
    d.label(480, 1158, "COAST", size=14, weight=600)
    d.label(480, 1175, "CarrierNda and the code loop stop", fill=GRAY)
    d.label(480, 1192, "updating. Carrier: its frequency when", fill=GRAY)
    d.label(480, 1209, "both flags were last up, phase running", fill=GRAY)
    d.label(480, 1226, "on. Code: at the carrier's rate", fill=GRAY)
    d.line("596,1188 634,1188", control=True)
    d.polygon("738,1132 842,1188 738,1244 634,1188")
    d.label(738, 1183.5, "down too long?", size=14, weight=600)
    d.label(738, 1200.5, "over <i>fade_hold_s</i>", fill=GRAY)
    d.line("738,1244 738,1260 220,1260 220,1245", control=True)
    d.label(752, 1260, "no: look again", fill=BLUE_INK, anchor="start")
    d.line("842,1188 892,1188", control=True)
    d.label(875, 1180, "yes", fill=BLUE_INK, anchor="end")
    d.polygon("972,1142 1052,1188 972,1234 892,1188")
    d.label(972, 1183.5, "search again?", size=14, weight=600)
    d.label(972, 1200.5, "<i>reacquire</i>")
    d.line("1052,1188 1184,1188 1184,366", control=True, head=False)
    d.label(1064, 1180, "on: to search", fill=BLUE_INK, anchor="start")
    d.line("972,1234 972,1250", control=True)
    d.label(984, 1246, "off", fill=BLUE_INK, anchor="start")
    d.box(872, 1250, 200, 24)
    d.label(972, 1267, "<s>LOST</s>: waits for reset()", fill=GRAY)
    d.line("1072,1262 1184,1262 1184,1188", control=True, head=False)
    d.label(1084, 1256, "reset()", fill=BLUE_INK, anchor="start")
    d.dot(1184, 1188, control=True)
    d.dot(1184, 366, control=True)
    d.label(
        118,
        1277,
        "with <i>reacquire</i> on, only the symbol flag is "
        "timed, even while the code flag is up",
        fill=GRAY,
        anchor="start",
    )
    d.rect(80, 1310, 1080, 214, stroke=BAND_EDGE, width=1, rx=8)
    d.label(100, 1336, "Set", size=13, weight=700, anchor="start")
    d.label(200, 1336, "<i>Fs</i> capture rate", fill=GRAY, anchor="start")
    d.label(435, 1336, "<i>Rs</i> symbol rate", fill=GRAY, anchor="start")
    d.label(
        665,
        1336,
        "<i>Pfa</i> false alarms a search block",
        fill=GRAY,
        anchor="start",
    )
    d.label(
        915,
        1336,
        "<i>S</i> sums a period, tracking",
        fill=GRAY,
        anchor="start",
    )
    d.label(
        200,
        1360,
        "<i>U</i> samples a symbol, demod.",
        fill=GRAY,
        anchor="start",
    )
    d.label(
        435,
        1360,
        "<i>V</i> samples a symbol, refine",
        fill=GRAY,
        anchor="start",
    )
    d.label(
        665, 1360, "<i>B</i> samples a refine block", fill=GRAY, anchor="start"
    )
    d.label(100, 1384, "Derived", size=13, weight=700, anchor="start")
    d.label(
        200, 1384, "<b>T</b> code period, one epoch", fill=GRAY, anchor="start"
    )
    d.label(
        435,
        1384,
        "<b>N</b> samples an epoch, search",
        fill=GRAY,
        anchor="start",
    )
    d.label(
        665, 1384, "<b>D</b> epochs a search block", fill=GRAY, anchor="start"
    )
    d.label(
        915, 1384, "<b>L</b> periods, carrier lock", fill=GRAY, anchor="start"
    )
    d.label(
        200, 1408, "<b>Q</b> sums a period, refine", fill=GRAY, anchor="start"
    )
    d.label(
        435,
        1408,
        "<b>K</b> sums a period, fine est.",
        fill=GRAY,
        anchor="start",
    )
    d.label(665, 1408, "<b>R</b> blocks a refine", fill=GRAY, anchor="start")
    d.label(
        915,
        1408,
        "<b>P</b> sums a symbol, <i>S</i> / (<i>Rs</i>·<b>T</b>)",
        fill=GRAY,
        anchor="start",
    )
    d.label(100, 1432, "Constant", size=13, weight=700, anchor="start")
    d.label(
        200, 1432, "<u>E</u> periods averaged, AGC", fill=GRAY, anchor="start"
    )
    d.label(
        435,
        1432,
        "<u>A</u> symbols averaged, guess",
        fill=GRAY,
        anchor="start",
    )
    d.label(
        665, 1432, "<u>W</u> decisions read, sign", fill=GRAY, anchor="start"
    )
    d.label(100, 1456, "Names", size=13, weight=700, anchor="start")
    d.label(
        200,
        1456,
        "<s>Correlator</s>, <s>Dll</s> and the like are "
        "library components, on a box or an outline; a "
        "plain-word box outside an outline is the "
        "receiver's own code",
        fill=GRAY,
        anchor="start",
    )
    d.label(100, 1480, "Flags", size=13, weight=700, anchor="start")
    d.rect(200, 1468, 26, 15, fill=GREEN_FILL, stroke=GREEN, width=1.2)
    d.label(
        234,
        1480,
        "a lock flag, on the box that makes it. Before the "
        "code and symbol flags are first up together "
        "nothing coasts: the loops pull in",
        fill=GRAY,
        anchor="start",
    )
    d.label(100, 1504, "Release", size=13, weight=700, anchor="start")
    d.label(
        200,
        1504,
        "<i>fade_hold_s</i> is 0.3 s here; at 0 the receiver "
        "never lets go. Until the first lock the wait also "
        "allows for the symbol flag's own time",
        fill=GRAY,
        anchor="start",
    )
    return d.render()


def states() -> str:
    """Return the receiver's states and what moves it between them."""
    d = Diagram(
        1080,
        452,
        "AsyncDsssReceiver, its states",
        "State diagram: searching, refining, pull in, locked, hold. The code"
        " and symbol flags both down lead from locked to hold, and either"
        " one up leads back. The symbol flag down for longer than"
        " fade_hold_s, or no lock in time, leads back to searching.",
    )
    d.label(
        20,
        28,
        "AsyncDsssReceiver: its states",
        size=18,
        weight=700,
        anchor="start",
    )
    d.label(
        20,
        48,
        "The flags are the code and symbol lock flags; <i>reacquire</i> on.",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    # The way in, along the top, and the ways back to the search under it.
    d.box(50, 84, 150, 58, "Searching", ("no signal held",))
    d.box(300, 84, 150, 58, "Refining", ("measures the carrier",))
    d.box(550, 84, 150, 58, "Pull in", ("both loops settling",))
    d.box(830, 84, 150, 58, "Locked", ("both loops run",), lock=True)
    d.line("200,113 300,113")
    d.label(247, 105, "code found")
    d.line("450,113 550,113")
    d.label(497, 105, "carrier found")
    d.line("700,113 830,113")
    d.label(762, 105, "both flags up")
    d.line("375,142 375,172 160,172 160,142")
    d.label(268, 166, "no good carrier")
    d.line("625,142 625,206 120,206 120,142")
    d.label(498, 200, "no lock in time")
    # A loss.
    d.box(830, 292, 150, 58, "Hold", ("both loops held",))
    d.line("870,142 870,292")
    d.label(862, 226, "both flags", anchor="end")
    d.label(862, 242, "down", anchor="end")
    d.line("940,292 940,142")
    d.label(948, 226, "either flag", anchor="start")
    d.label(948, 242, "back up", anchor="start")
    d.line("830,321 80,321 80,142")
    d.label(
        440,
        314,
        "symbol flag down for <i>fade_hold_s</i>, held or not: let go",
    )
    d.label(
        20,
        410,
        "With <i>reacquire</i> off, letting go takes both flags down and"
        " ends in LOST, which waits for reset().",
        size=13,
        anchor="start",
    )
    d.label(
        20,
        432,
        "A stretch with no data drops neither flag, so it never lets go.",
        size=13,
        fill=GRAY,
        anchor="start",
    )
    return d.render()


def pool_threads() -> str:
    """Return how the pool hands out one group: the steps and the threads."""
    d = Diagram(
        1000,
        744,
        "AsyncDsssPool: one group, its tasks and its threads",
        "A block diagram. For each group of 16 code periods the pool asks"
        " whether a search dwell ends in it. If not, the search is one more"
        " task beside the receivers. If so, the search runs first with its"
        " own helpers, then the receivers. The controller then reads every"
        " receiver on the calling thread. Under it, both kinds of group in"
        " time on four threads.",
    )
    d.label(
        20,
        28,
        "AsyncDsssPool: one group, its tasks and its threads",
        size=18,
        weight=700,
        anchor="start",
    )
    d.label(
        20,
        48,
        "One group is 16 code periods of the capture. The search takes part"
        " while a receiver is idle.",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    d.box(410, 68, 180, 42, "One group")
    d.line("500,110 500,138")
    d.box(
        320,
        138,
        360,
        58,
        "Does a search dwell end in it?",
        ("the search answers before the group runs",),
    )
    d.line("320,167 260,167 260,246")
    d.line("680,167 740,167 740,236")
    d.label(248, 212, "No: most groups", 14, 600, anchor="end")
    d.label(752, 212, "Yes: once a dwell", 14, 600, anchor="start")
    d.rect(80, 246, 360, 112, GREEN_FILL, GREEN, 1.6, 6)
    d.label(260, 274, "Search beside the receivers", 14, 600)
    d.label(260, 298, "eleven tasks: the search, ten receivers", 13, fill=GRAY)
    d.label(260, 317, "one counter hands them to all threads", 13, fill=GRAY)
    d.label(260, 342, "nobody waits for the search", 13, 600, GREEN_INK)
    d.box(560, 236, 360, 56, "Search first", ("with helpers of its own",))
    d.line("740,292 740,314")
    d.box(560, 314, 360, 56, "Receivers", ("ten tasks, one counter",))
    d.line("260,358 260,436 320,436")
    d.line("740,370 740,436 680,436")
    d.box(
        320,
        408,
        360,
        56,
        "Controller",
        ("calling thread: reads each status, seeds, releases",),
    )
    # In time.
    d.label(
        20,
        506,
        "In time, on four threads",
        size=16,
        weight=700,
        anchor="start",
    )
    d.label(
        20,
        526,
        "A sketch: a pool of ten with nine receivers (rx) busy and the search"
        " running.",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    unit, rx, search, surface, pick = 600, 0.11, 0.16, 0.34, 0.09
    top = 566

    def lanes(x: float) -> None:
        for i in range(4):
            d.label(
                x - 10, top + 19 + 32 * i, f"thread {i + 1}", 13, anchor="end"
            )

    def part(x: float, lane: int, w: float, text: str) -> None:
        d.rect(x, top + 32 * lane, w, 27, "#ffffff", LINE, 1.3, 4)
        d.label(x + w / 2, top + 18 + 32 * lane, text, 12.5)

    def receiver(x: float, lane: int, name: int) -> None:
        d.rect(x, top + 32 * lane, unit * rx, 27, BAND, LINE, 1.3, 4)
        d.label(x + unit * rx / 2, top + 18 + 32 * lane, f"rx {name}", 12.5)

    def asleep(x: float, lane: int, w: float) -> None:
        d.rect(x, top + 32 * lane, w, 27, "#ffffff", BAND_EDGE, 1, 4, "4 4")
        d.label(x + w / 2, top + 18 + 32 * lane, "asleep", 12.5, fill=GRAY)

    x = 90.0
    d.label(x, 554, "Most groups", 14, 600, anchor="start")
    lanes(x)
    d.rect(x, top, unit * search, 27, GREEN_FILL, GREEN, 1.6, 4)
    d.label(x + unit * search / 2, top + 18, "search", 12.5, 600)
    receiver(x + unit * search, 0, 7)
    for i, held in enumerate(((1, 4, 8), (2, 5, 9), (3, 6))):
        for k, name in enumerate(held):
            receiver(x + unit * rx * k, i + 1, name)
    x = 440.0
    d.label(x, 554, "A group where a dwell ends", 14, 600, anchor="start")
    lanes(x)
    part(x, 0, unit * search, "search")
    for i in range(1, 4):
        asleep(x, i, unit * search)
    x += unit * search
    for i in range(4):
        part(x, i, unit * surface, "the Doppler surface, shared")
    x += unit * surface
    part(x, 0, unit * pick, "pick")
    for i in range(1, 4):
        asleep(x, i, unit * pick)
    x += unit * pick
    for k in range(9):
        receiver(x + unit * rx * (k // 4), k % 4, k + 1)
    d.label(
        20,
        724,
        "The operating system picks each thread's core; the pool pins none."
        " Asleep, a thread uses no core.",
        size=13.5,
        fill=GRAY,
        anchor="start",
    )
    return d.render()


DIAGRAMS = {
    "async_dsss_receiver_415_blocks.svg": blocks,
    "async_dsss_receiver_states.svg": states,
    "async_dsss_pool_threads.svg": pool_threads,
}


def main() -> int:
    """Write the diagrams, or check the committed ones."""
    ap = argparse.ArgumentParser(description=__doc__)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true", help="write the files")
    mode.add_argument("--check", action="store_true", help="fail on drift")
    args = ap.parse_args()
    bad = []
    for name, draw in DIAGRAMS.items():
        path = ASSETS / name
        svg = draw()
        if args.write:
            with path.open("w", encoding="utf-8", newline="\n") as f:
                f.write(svg)
        elif not path.is_file() or path.read_text(encoding="utf-8") != svg:
            bad.append(name)
    for name in bad:
        print(
            f"docs/assets/{name} is not what scripts/gen_receiver_diagrams.py"
            " writes: edit the script, then run `make docs-relink`",
            file=sys.stderr,
        )
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())

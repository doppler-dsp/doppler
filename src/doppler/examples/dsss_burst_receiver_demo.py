"""dsss_burst_receiver_demo.py — a DSSS burst link, end to end.

One frame DESCRIPTION, the burst train ``wfmgen`` transmits from it, the
receiver that decodes the train, and the frames checked against the same
description. The receiver is :class:`~doppler.dsss.DsssBurstReceiver`,
which composes **search -> refine -> demod** behind a single ``push()``.

What the composition buys is not fewer lines. It is that the *hand-off*
stops being the caller's problem:

- acquisition reports an **end** anchor and a code phase modulo one period,
  and neither of those is a burst start. Refine turns them into one;
- one preamble raises several detections, and coalescing them is the
  object's job, not a loop the caller writes;
- a bin->frequency fold that four call sites once restated three mutually
  inconsistent ways is now inside.

Seven properties are demonstrated, each with an assertion rather than a
claim — exit 0 means measured, not merely run.

**0. One description, three faces, one capture.** The frame is a
:class:`~doppler.wfm.FrameDesc` and, written as JSON, the file
``wfmgen --frame`` reads and a scene's ``"frame"`` key holds. The burst
train is rendered from it by the ``wfmgen`` command line, by a JSON scene
and by Python objects, and the three captures are asserted byte-identical.

**1. Block size does not change the answer.** The same capture is pushed as
one giant call, as 64k blocks, and as blocks far smaller than a burst. All
of them decode the same bursts at the same samples. This is not free: it is
what `dropped == 0` and an internally sliced history ring are for
(doppler#1008 was three separate discard sites that broke exactly this).

**2. A burst split across two calls is held, not lost.** ``pending`` reads
non-zero while the receiver is waiting for the rest of a burst and drops
back to zero when it emits. Read it at the END of a stream: closing a file
while it is set discards a burst that would have decoded, and no other
read-back distinguishes that from an empty capture.

**3. `min_gap` is the dead air the object guarantees.** The capture places
its bursts at exactly `min_gap`, edge to edge, and property 1's assertions
are the guarantee: every burst, at its exact sample, at every block size.
It is a property to read, not a constant, and `refine_span` -- a
start-to-start reach -- is not it (doppler#1514). Below `min_gap` there is
no promise, though at this geometry an eighth of it still decodes every
burst; whether the bound should come down is doppler#1530.

**4. Every read-back is checked against the capture that produced it.**
`events()`'s fields are the object's whole diagnostic surface, and each is
compared here with what the scene says it must be -- the bin width
with `fs / (sf*spc)`, the C/N0 estimate with the Es/N0 the segment was
generated at, the coarse Doppler with its own bin, the refined residual
with a hundredth of it. A read-back nobody checks is a number, not a
measurement.

**5. The frames are checked against the description that sent them.** The
receiver stops at decisions. ``FrameDesc.check`` and ``read_field_bits``, on
the object the transmitter was given, return the verdict and the payload.

**6. The margin shows before it is gone.** The same link with a Reed-Solomon
code at three noise levels: each event says how many symbols were repaired,
and that number rises while every frame is still good.

Four panels
-----------
Top left
    The capture, with every true burst start marked and every decoded start
    overlaid. They coincide, which is the point.

Top right
    Decoded-burst count against push block size, over four decades. A flat
    line is the claim; anything else is doppler#1008 coming back.

Bottom left
    Frequency: what the search grid can promise (half a bin) against what
    refine and demod actually resolve, per burst, on a log axis. The gap is
    three orders of magnitude and it is the reason `est_freq_hz` exists
    alongside `doppler_hz_est`.

Bottom right
    Quality: the C/N0 estimate against the analytic C/N0 of the scene, and
    the estimator's own confidence. Every bar is a probe a caller can read
    at run time.
"""

import json
import subprocess
import tempfile
from pathlib import Path

from doppler.examples._extra import require

require("matplotlib")
import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt

from doppler.dsss import DsssBurstReceiver
from doppler.wfm import (
    STAGE_CRC16,
    STAGE_RS,
    Composer,
    FrameDesc,
    Segment,
    cli,
    field_bits,
)

# ── geometry ────────────────────────────────────────────────────────────────
# 255 chips at 2 samples/chip is 510 = 2*3*5*17 correlation bins. The length
# is chosen on the TRANSFORM as well as the code: `acq` transforms sf*spc
# verbatim (the code axis is a circular correlation, so it cannot be padded),
# and a 127-chip m-sequence at spc=4 gives 508 = 2^2*127, where pocketfft
# falls back to Bluestein and costs 12x. 255 is smooth AND keeps the ideal
# m-sequence autocorrelation. spc >= 2 always.
#
# Every run of bits is a Field: the text the command line, a scene and
# `field_bits` all read with one parser. `pn:LEN:REG:SEED` is LEN bits of
# the REG-bit maximal-length register from SEED: 255 and 31 are one period.
ACQ_SPEC, DATA_SPEC = "pn:255:8:1", "pn:31:5:3"
SYNC_SPEC = "0000011001010"  # Barker-13, inverted
PAYLOAD_SPEC = "pn:96:7:5"  # 96 payload bits from a 7-bit register
REPS, SPC = 5, 2
CHIP_RATE = 1.0e6
FS = CHIP_RATE * SPC
ESN0_DB = 12.0
N_BURSTS = 4
SEED = 1

acq_code, data_code = field_bits(ACQ_SPEC), field_bits(DATA_SPEC)
ACQ_SF, DATA_SF = len(acq_code), len(data_code)

# --8<-- [start:description]
# The frame, as a DESCRIPTION: fields in wire order, and the stage that
# fills the CRC over the span it covers. Written once as JSON -- the file
# `wfmgen --frame` reads and the value a scene's "frame" key holds -- and
# once as the Python object, by the same names. Property 0 below is what
# proves the two are one description: they render byte-identical bursts.
FRAME = {
    "fields": [
        {"name": "sync", "spec": SYNC_SPEC},  # found, not decoded
        {"name": "payload", "spec": PAYLOAD_SPEC},
        {"name": "crc", "bits": 16, "derived_by": 1},  # stage 0 fills it
    ],
    "stages": [{"kind": "crc16", "first_field": 1, "n_fields": 2}],
}

desc = FrameDesc()
desc.add_field("sync", field_bits(SYNC_SPEC))
desc.add_field("payload", field_bits(PAYLOAD_SPEC))
desc.add_derived("crc", 16)
desc.add_stage_over(STAGE_CRC16, "payload", "crc")  # CRC-16 over both
desc.build()

FRAME_SYMS = desc.nbits  # the frame's length is the description's to say
# --8<-- [end:description]

PAYLOAD = desc.field_bits(desc.field_index("payload"))
BURST_LEN = (REPS * ACQ_SF + FRAME_SYMS * DATA_SF) * SPC


# --8<-- [start:receiver]
def receiver():
    return DsssBurstReceiver(
        acq_code=acq_code,
        data_code=data_code,
        frame=desc,  # sync word and frame length, from the description
        reps=REPS,
        spc=SPC,
        chip_rate=CHIP_RATE,
        cn0_dbhz=60.0,
        doppler_uncertainty=0.0,
        pfa=1e-3,
        pd=0.9,
        carrier_hz=0.0,
        max_rate=0.0,
        est_segments=10,
    )


# --8<-- [end:receiver]

# --8<-- [start:spacing]
# The dead air between bursts is READ from the receiver: `min_gap`, edge to
# edge, is the gap it guarantees. The demo places its bursts AT it, with no
# margin, because the guarantee is the thing being shown -- the assertions
# below are what would catch it failing. (`refine_span` is a start-to-start
# reach, not a gap; spacing by it is how this demo used to be wrong.)
probe = receiver()
MIN_GAP, RETAIN_SPAN = probe.min_gap, probe.retain_span
GAP = MIN_GAP
SPACING = BURST_LEN + GAP
# --8<-- [end:spacing]

# ── 0. one description, three faces, one capture ───────────────────────────
print("the burst train, rendered on all three wfmgen faces:")
# --8<-- [start:faces]
# One dsss segment, played N_BURSTS times: the engine tiles the preamble,
# spreads the described frame by the data code, sizes the on-time itself,
# and draws fresh noise per burst. `gap_noise` stays at its default, so the
# floor runs through the gaps, as it does in a real capture.
#
# Python: the description is the FrameDesc object itself.
python_face = Composer(
    [
        Segment(
            type="dsss",
            fs=FS,
            snr=ESN0_DB,
            snr_mode="esno",  # Es/N0 of the DATA_SF-chip data symbol
            seed=SEED,
            sps=SPC,  # samples per CHIP
            acq_code=acq_code,
            acq_reps=REPS,
            data_code=data_code,
            frame=desc,
            repeats=N_BURSTS,
            off_samples=GAP,
        )
    ]
).compose()

# A scene: the same segment as JSON, the description under "frame", every
# code as its Field text. A scene has no `acq_reps`: the repetition rides
# in the preamble's Field, as `*REPS`.
scene = {
    "version": 1,
    "segments": [
        {
            "type": "dsss",
            "fs": FS,
            "snr": ESN0_DB,
            "snr_mode": "esno",
            "seed": SEED,
            "sps": SPC,
            "acq_code": f"{ACQ_SPEC}*{REPS}",
            "data_code": DATA_SPEC,
            "frame": FRAME,
            "repeats": N_BURSTS,
            "off_samples": GAP,
        }
    ],
}
scene_face = Composer.from_json(json.dumps(scene)).compose()

# The command line: the description is a file, and `--frame` reads it.
argv = [
    "wfmgen", "--type", "dsss", "--fs", f"{FS:.0f}",
    "--snr", f"{ESN0_DB:g}", "--snr-mode", "esno",
    "--seed", f"{SEED}", "--sps", f"{SPC}",
    "--acq-code", f"{ACQ_SPEC}*{REPS}", "--data-code", DATA_SPEC,
    "--frame", "spread.json",
    "--repeats", f"{N_BURSTS}", "--off", f"{GAP}",
    "-o", "train.cf32",
]  # fmt: skip
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp, "spread.json").write_text(json.dumps(FRAME, indent=2))
    # `cli._runnable()` is the one locator for the bundled C binary.
    subprocess.run([cli._runnable(), *argv[1:]], cwd=tmp, check=True)
    cli_face = np.fromfile(Path(tmp, "train.cf32"), dtype=np.complex64)

assert np.array_equal(python_face, scene_face), "Python vs scene differ"
assert np.array_equal(cli_face, python_face), "CLI vs Python differ"
capture = python_face
# --8<-- [end:faces]
truth = [k * SPACING for k in range(N_BURSTS)]

print("  " + " ".join(f"'{a}'" if "*" in a else a for a in argv))
print(f"  -> CLI, scene and Python: {capture.size} samples, byte-identical")
print(f"\ncapture: {capture.size} samples at {FS / 1e6:.1f} MHz")
print(f"  burst_len   {BURST_LEN:>7}   spacing {SPACING}")
print(f"  min_gap     {MIN_GAP:>7}   (the gap used, read from the object)")
print(f"  retain_span {RETAIN_SPAN:>7}   (history kept per anchor)")
assert capture.size == N_BURSTS * SPACING, "one burst and one gap, N times"


# --8<-- [start:decode]
def decode(block_size):
    """Push the capture in blocks of `block_size`; return valid starts+bits.

    A frame is kept only when its event says `frame_valid`: the receiver
    stops at decisions, so a false alarm in the noise (at the configured
    pfa) still returns a frame -- and that flag is how a caller tells it
    from a burst.
    """
    rx = receiver()
    starts, bits = [], []
    for off in range(0, capture.size, block_size):
        out = rx.push(capture[off : off + block_size])
        for k, e in enumerate(rx.events()):
            if e["frame_valid"]:
                bits.append(out[k * FRAME_SYMS : (k + 1) * FRAME_SYMS])
                starts.append(int(e["preamble_start"]))
    return (
        starts,
        (np.concatenate(bits) if bits else np.empty(0, np.uint8)),
        rx,
    )


# --8<-- [end:decode]

# ── 1. block size does not change the answer ────────────────────────────────
sizes = [capture.size, 65_536, 8_192, 1_000, 333]
results = {n: decode(n) for n in sizes}

print("\nblock size independence:")
for n, (starts, bits, rx) in results.items():
    label = "whole capture" if n == capture.size else f"{n} samples"
    print(
        f"  {label:>14}: {len(starts)} burst(s), "
        f"{bits.size // FRAME_SYMS} frame(s), dropped={rx.dropped}"
    )

ref_starts, ref_bits, _ = results[capture.size]
for n, (starts, bits, rx) in results.items():
    assert starts == ref_starts, (
        f"block size {n} found {starts}, the whole-capture push found "
        f"{ref_starts} — push() is not block-size independent (doppler#1008)"
    )
    assert np.array_equal(bits, ref_bits), (
        f"block size {n} decoded different bits"
    )
    assert rx.dropped == 0, f"block size {n} dropped {rx.dropped} samples"

# every burst found, at its exact sample, bit-exact, CRC valid
assert len(ref_starts) == N_BURSTS, (
    f"found {len(ref_starts)} of {N_BURSTS} bursts at {ref_starts}, "
    f"expected {truth}"
)
for got, want in zip(ref_starts, truth):
    assert got == want, f"burst start {got} != {want}"
# The description is the truth: N copies of its frame, bit for bit.
assert np.array_equal(ref_bits, desc.bits(N_BURSTS)), (
    "the decoded frames are not the described frame, bit-exact"
)
print(f"  -> {N_BURSTS}/{N_BURSTS} bursts, exact samples, frames bit-exact")

# (3. is the spacing above: the capture sits AT min_gap, and section 1's
# assertions are its guarantee.)

# ── 2. a burst split across two calls is HELD, and pending says so ──────────
print("\nsplit across two push() calls:")
# --8<-- [start:split]
cut = truth[0] + BURST_LEN // 2
rx = receiver()
first = rx.push(capture[:cut])
held = rx.pending
second = rx.push(capture[cut:])
print(
    f"  fed {cut} samples (mid-burst): {first.size // FRAME_SYMS} frame(s), "
    f"pending={held}"
)
print(
    f"  fed the rest:                  {second.size // FRAME_SYMS} frame(s), "
    f"pending={rx.pending}"
)
assert first.size == 0, "a half-arrived burst must not be emitted"
assert held == 1, "pending must report the burst being held"
assert rx.pending == 0, "pending must clear once the burst is emitted"
assert np.array_equal(second[:FRAME_SYMS], desc.bits(1)), (
    "the split burst is not exact"
)
print("  -> held, then returned whole. Read pending before you stop feeding.")
# --8<-- [end:split]

# ── 4. every read-back the object offers, for EVERY burst ──────────────────
# --8<-- [start:probes]
# The scalar properties describe the LAST burst only — one push() can
# complete several and one set of scalars cannot speak for all of them.
# `events()` hands back the same fields per burst, and between them they
# are the whole diagnostic surface: where the burst was, what the
# search grid thought its Doppler was and how wide that grid is, what C/N0
# the hit implies, what the estimator refined the residual frequency and
# chirp rate to and how confident it was, how far the winning preamble beat
# its runner-up, and whether the CRC checked out.
_, _, rx_all = results[capture.size]
events = rx_all.events(rx_all.events_max_out())

# What the scene says each read-back must be. Derived from the geometry
# above, not from a previous run of this script: `acq` transforms sf*spc
# verbatim, so the bin width is fs over that, and a segment generated at
# Es/N0 with a DATA_SF-chip symbol carries C/N0 = Es/N0 + 10log10(Rs).
BIN_HZ = FS / (ACQ_SF * SPC)
CN0_DBHZ_TRUE = ESN0_DB + 10.0 * np.log10(CHIP_RATE / DATA_SF)

print("\nevery read-back, per burst (events(), one row per decoded burst):")
print(
    f"  {'#':>2} {'start':>7} {'dopp_hz':>8} {'res_hz':>8} {'cn0_dBHz':>9} "
    f"{'freq_hz':>8} {'rate_hz':>8} {'conf_dB':>8}"
)
for i, e in enumerate(events):
    print(
        f"  {i:>2} {int(e['preamble_start']):>7} "
        f"{e['doppler_hz_est']:>8.1f} {e['doppler_res_hz']:>8.1f} "
        f"{e['cn0_dbhz_est']:>9.2f} {e['est_freq_hz']:>8.2f} "
        f"{e['est_rate_hz']:>8.2f} {e['demod_cn0_dbhz']:>8.2f}"
    )
print(
    f"  scene: bin {BIN_HZ:.1f} Hz, C/N0 {CN0_DBHZ_TRUE:.2f} dB-Hz "
    f"(Es/N0 {ESN0_DB:.0f} dB at {CHIP_RATE / DATA_SF / 1e3:.1f} ksym/s), "
    "true offset 0 Hz, no chirp"
)

assert events.size == N_BURSTS, "one event per decoded burst, always"
for i, e in enumerate(events):
    where = f"burst {i}"
    # The record must stand on its own: its start is the burst's start.
    assert int(e["preamble_start"]) == truth[i], (
        f"{where}: event says {int(e['preamble_start'])}, burst starts at "
        f"{truth[i]}"
    )
    # The search grid: its width is derived, and its estimate must sit in
    # the bin that contains the truth (0 Hz).
    assert e["doppler_res_hz"] == BIN_HZ, (
        f"{where}: bin width {e['doppler_res_hz']} != fs/(sf*spc) {BIN_HZ}"
    )
    assert abs(e["doppler_hz_est"]) <= BIN_HZ / 2, (
        f"{where}: coarse Doppler {e['doppler_hz_est']:.1f} Hz is outside "
        "the bin containing the true 0 Hz"
    )
    # ...and the whole reason the chain does not stop at acquisition: the
    # refined residual is finer than the grid by orders of magnitude.
    assert abs(e["est_freq_hz"]) < BIN_HZ / 100, (
        f"{where}: refined residual {e['est_freq_hz']:.2f} Hz is no better "
        f"than a hundredth of the {BIN_HZ:.0f} Hz search bin — refine and "
        "demod are not adding anything over the grid"
    )
    # A zero here is a CONFIGURATION fact, not a measurement: max_rate=0
    # switches the chirp axis off. Pass a non-zero max_rate to ask for one.
    assert e["est_rate_hz"] == 0.0, (
        f"{where}: chirp rate {e['est_rate_hz']} Hz/s from a receiver built "
        "with max_rate=0, which does not search that axis"
    )
    # The C/N0 estimate is a LOWER BOUND, so it may not run hot; the scene
    # says what it is bounding.
    assert e["cn0_dbhz_est"] <= CN0_DBHZ_TRUE + 1.5, (
        f"{where}: C/N0 estimate {e['cn0_dbhz_est']:.2f} dB-Hz runs hot "
        f"against the scene's {CN0_DBHZ_TRUE:.2f} dB-Hz — it is documented "
        "as a lower bound, and per-burst estimator spread here is a few "
        "tenths of a dB"
    )
    assert e["cn0_dbhz_est"] >= CN0_DBHZ_TRUE - 3.0, (
        f"{where}: C/N0 estimate {e['cn0_dbhz_est']:.2f} dB-Hz is more than "
        f"3 dB under the scene's {CN0_DBHZ_TRUE:.2f} dB-Hz"
    )
    # `demod_cn0_dbhz` IS the same quantity as the scene's C/N0, measured
    # on the decoded symbols instead of bounded from the acquisition hit, so
    # it is checked against the truth from BOTH sides. Its predecessor
    # `est_snr_db` could only be checked against a bare threshold: it was the
    # preamble estimator's peak-to-mean, carrying the coherent processing
    # gain, and comparing it with a link budget was a category error
    # (doppler#1304).
    assert abs(e["demod_cn0_dbhz"] - CN0_DBHZ_TRUE) < 3.0, (
        f"{where}: demod C/N0 {e['demod_cn0_dbhz']:.2f} dB-Hz is more than "
        f"3 dB off the scene's {CN0_DBHZ_TRUE:.2f} dB-Hz"
    )
    assert abs(e["demod_timing_chips"]) < 0.5, (
        f"{where}: start error {e['demod_timing_chips']:+.3f} chip sits at "
        "the half-chip search bound, so the estimate is a floor"
    )

# The scalars are not a second source: they ARE the last row.
last = events[-1]
COUNTS = ("checked", "units", "ok", "corrected", "symbols")  # rows only
for name in set(events.dtype.names) - set(COUNTS):
    assert getattr(rx_all, name) == last[name], (
        f"scalar {name} disagrees with the last event row — the scalars "
        "describe the most recent burst and nothing else"
    )
print(
    f"  -> all {N_BURSTS} rows check out against the scene; the scalar "
    "read-backs equal row -1, which is all they ever claim to be"
)
# --8<-- [end:probes]

# ── 5. the frames are checked against the description that sent them ─────
# --8<-- [start:deframe]
# `push()` handed back the frame's bits as received (doppler#1022). Reading
# a field out of them needs the frame's description -- and it is the SAME
# object the transmitter was given. `check()` gives the verdict the event
# has, and `read_field_bits()` reads a field by its name. Each burst is one
# whole frame, so nothing has to be found: that is `FrameReader`, for a
# stream.
deframed_ok, payloads = [], []
for frame in ref_bits.reshape(N_BURSTS, FRAME_SYMS):
    deframed_ok.append(desc.check(frame).passed == 1)
    payloads.append(desc.read_field_bits(frame, "payload"))

sent = field_bits(PAYLOAD_SPEC)
exact = sum(int(np.array_equal(p, sent)) for p in payloads)
print("\nchecked against the description:")
print(
    f"  {sum(deframed_ok)}/{N_BURSTS} frames check out, "
    f"{exact}/{N_BURSTS} payloads bit-exact"
)
assert all(deframed_ok), "every frame's CRC must check out"
assert all(events["frame_valid"]), "and each event says the same"
for k, got in enumerate(payloads):
    assert np.array_equal(got, sent), f"burst {k} payload is not exact"

# ...and a check that cannot fail is not a check: one flipped payload bit
# turns the verdict over.
bad = ref_bits[:FRAME_SYMS].copy()
bad[desc.field_off(desc.field_index("payload"))] ^= 1
assert desc.check(bad).passed == 0, "a corrupted frame must fail its CRC"
print("  -> one description: transmitted from, decided on, checked against.")
# --8<-- [end:deframe]

# ── 6. the margin shows before it is gone ───────────────────────────────────
# --8<-- [start:margin]
# A frame with an outer code: 223 octets of data and 32 of parity, one
# codeword, which repairs up to 16 wrong octets.
coded = FrameDesc()
coded.add_field("sync", field_bits(SYNC_SPEC))
coded.add_field("payload", field_bits("pn:1784:11:1"))
coded.add_derived("parity", 32 * 8)
coded.add_stage_over(STAGE_RS, "payload", "parity", depth=1)
coded.build()

print("\none coded frame at three noise levels:")
seen = {}
for esn0_db in (12.0, 6.0, 3.0):
    x = Composer(
        [
            Segment(
                type="dsss",
                fs=FS,
                snr=esn0_db,
                snr_mode="esno",
                seed=SEED,
                sps=SPC,
                acq_code=acq_code,
                acq_reps=REPS,
                data_code=data_code,
                frame=coded,
                off_samples=RETAIN_SPAN,
            )
        ]
    ).compose()
    rx = DsssBurstReceiver(acq_code, data_code, coded, reps=REPS, spc=SPC)
    rx.push(x)
    e = rx.events()[0]
    seen[esn0_db] = e
    print(
        f"  Es/N0 {esn0_db:4.0f} dB   valid {e['frame_valid']}   "
        f"{e['ok']}/{e['units']} codewords good   {e['symbols']:2d} repaired"
    )
# --8<-- [end:margin]
assert seen[12.0]["frame_valid"] and seen[12.0]["symbols"] == 0
assert seen[6.0]["frame_valid"] and 0 < seen[6.0]["symbols"] <= 16
assert not seen[3.0]["frame_valid"] and seen[3.0]["ok"] < seen[3.0]["units"]

# ── figure ──────────────────────────────────────────────────────────────────
fig, ((ax0, ax1), (ax2, ax3)) = plt.subplots(2, 2, figsize=(12, 8.4))

t_ms = np.arange(capture.size) / FS * 1e3
ax0.plot(t_ms, np.abs(capture), lw=0.4, color="0.6")
for i, s in enumerate(truth):
    ax0.axvline(
        s / FS * 1e3,
        color="tab:blue",
        lw=1.1,
        ls="--",
        label="true start" if i == 0 else None,
    )
for i, s in enumerate(ref_starts):
    ax0.axvline(
        s / FS * 1e3,
        color="tab:red",
        lw=1.1,
        ls=":",
        label="decoded start" if i == 0 else None,
    )
ax0.set_xlabel("time (ms)")
ax0.set_ylabel("|x|")
ax0.set_title(
    f"{N_BURSTS} bursts, one push() — every start exact, every CRC valid",
    fontsize=9,
)
ax0.legend(fontsize=8)
ax0.grid(alpha=0.3)

counts = [len(results[n][0]) for n in sizes]
ax1.semilogx(sizes, counts, "o-", color="tab:green")
ax1.axhline(N_BURSTS, color="k", lw=0.8, ls="--", alpha=0.6)
ax1.set_ylim(0, N_BURSTS + 1)
ax1.set_xlabel("push() block size (samples)")
ax1.set_ylabel("bursts decoded")
ax1.set_title(
    "Block size does not change the answer\n"
    f"(smallest block {min(sizes)} is {BURST_LEN / min(sizes):.0f}x shorter "
    "than one burst)",
    fontsize=9,
)
ax1.grid(alpha=0.3, which="both")

# ── the read-backs, plotted ────────────────────────────────────────────────
# Frequency, on a log axis because that is the only way the two live on one
# plot: the search grid can promise half a bin and the estimator resolves
# three orders finer. Absolute values, since the sign carries no information
# once the truth is 0 Hz.
idx = np.arange(N_BURSTS)
resid = np.abs(events["est_freq_hz"])
ax2.axhline(
    BIN_HZ / 2,
    color="0.45",
    lw=1.2,
    ls="--",
    label=f"search grid: half a bin ({BIN_HZ / 2:.0f} Hz)",
)
ax2.bar(
    idx,
    resid,
    width=0.45,
    color="tab:purple",
    label="|est_freq_hz| after refine + demod",
)
for i, v in enumerate(resid):
    ax2.annotate(
        f"{v:.2f} Hz",
        (i, v),
        textcoords="offset points",
        xytext=(0, 4),
        ha="center",
        fontsize=7,
    )
ax2.set_yscale("log")
ax2.set_xticks(idx)
ax2.set_xlabel("burst")
ax2.set_ylabel("|frequency error| (Hz)")
ax2.set_title(
    "What the grid promises vs what the chain resolves\n"
    f"(median {np.median(resid):.2f} Hz — "
    f"{BIN_HZ / 2 / max(np.median(resid), 1e-9):.0f}x inside one bin)",
    fontsize=9,
)
ax2.set_ylim(min(resid.min(), 0.1) / 3, BIN_HZ * 4)
ax2.legend(fontsize=8, loc="upper right")
ax2.grid(alpha=0.3, which="both", axis="y")

# Quality: two dB quantities, and the CRC flag as the marker that says the
# row is worth reading at all.
w = 0.35
ax3.bar(
    idx - w / 2,
    events["cn0_dbhz_est"],
    width=w,
    color="tab:blue",
    label="cn0_dbhz_est (lower bound)",
)
ax3.bar(
    idx + w / 2,
    events["demod_cn0_dbhz"],
    width=w,
    color="tab:orange",
    label="demod_cn0_dbhz (measured)",
)
ax3.axhline(
    CN0_DBHZ_TRUE,
    color="tab:blue",
    lw=1.0,
    ls="--",
    alpha=0.8,
    label=f"scene C/N0 = {CN0_DBHZ_TRUE:.1f} dB-Hz",
)
ax3.set_xticks(idx)
ax3.set_xlabel("burst")
ax3.set_ylabel("dB / dB-Hz")
ax3.set_ylim(0, CN0_DBHZ_TRUE * 1.45)
ax3.grid(alpha=0.3, axis="y")

for i in range(len(events)):
    ax3.annotate(
        "CRC ok" if deframed_ok[i] else "CRC BAD",
        (i, 2.0),
        ha="center",
        fontsize=7,
        color="0.25",
    )
ax3.legend(fontsize=7, loc="upper center", ncol=2)
ax3.set_title(
    "Every quality read-back, checked against the scene\n"
    "(C/N0 is a lower bound; confidence is peak-to-mean, not a link SNR)",
    fontsize=9,
)

fig.tight_layout()
fig.savefig("dsss_burst_receiver_demo.png", dpi=110)
print("\nwrote dsss_burst_receiver_demo.png")

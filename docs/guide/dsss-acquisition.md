---
description: "acquiring a spread-spectrum preamble's code phase and Doppler with the burst search, Correlator(framing=\"burst\"), and continuous signals with the continuous search"
---

# DSSS Burst Acquisition

The burst search, `doppler.correlation.Correlator` built with
`framing="burst"`, acquires a direct-sequence spread-spectrum burst — a run of
repeated, BPSK-modulated PN-code segments — arriving with an **unknown
code phase** and an **unknown carrier-frequency (Doppler) offset**, buried in
noise. It owns the whole receive-side acquisition pipeline:

```
raw cf32  →  ring  →  reframe (doppler_bins, code_bins)  →  slow-time Doppler FFT
          →  code correlation (corr2d)  →  CFAR gate  →  (Doppler, code-phase) hits
```

Construction is **physics-only**: you state the waveform (for the burst search
the preamble's samples and their rate `sample_rate`; for the continuous search
the code's chips, `chip_rate` and the `sample_rate` it is fed at), the sensitivity (`cn0_dbhz`), and a target
**(Pfa, Pd)**.
The engine sizes its own search grid — the coherent depth and the threshold
(and, on the continuous search, the non-coherent looks) — from the [detection theory](detection.md) and streams
detections. You never pick a bin count or a threshold.

!!! note "Two framings, one engine"

    The burst search (this page) is for exactly the case above — an
    isolated, data-free run of repeated code (a preamble). For a
    **continuous**, data-modulated signal instead — a beacon/telemetry
    stream where the code repeats forever with async data riding on top
    — build the continuous search instead,
    `Correlator(chips, framing="continuous", ...)`; see
    [Continuous, data-modulated signals](#continuous-data-modulated-signals-the-asynchronous-symbol-clock-case)
    below. Both are flavors of one class over the same C engine and share
    the same `push`/streaming/property surface — they differ only in how the
    Doppler axis is searched and which construction parameters make sense.
    The [Correlator guide](correlator.md) shows how the knobs pick a flavor.

This is the usage walk-through. For the matched-filter surface it builds on, see
[2-D Acquisition](../gallery/detection2d.md) (the 2-D detector flavor); for
what happens
*after* acquisition, see the [DSSS BurstDespreader](dsss-receivers.md).

!!! tip "The 30-second version"

    ```python
    import numpy as np
    from doppler.cvt import bin_to_nrz
    from doppler.correlation import Correlator
    from doppler.wfm import PN, mls_poly

    code = PN(poly=mls_poly(5), seed=1, length=5).generate(31)  # 31-chip PN

    # The engine takes the preamble as its SAMPLES, one period. A PN code
    # becomes one by the library's chip rule (bin_to_nrz: 0 -> +1, 1 -> -1),
    # each chip held for the samples per chip -- here 4.
    nrz = np.zeros(code.size, np.float32)
    bin_to_nrz(code, nrz)
    preamble = np.repeat(nrz, 4).astype(np.complex64)   # 124 samples

    acq = Correlator(
        preamble,              # one period of the preamble's samples
        framing="burst",       # a burst search over a stream
        reps=16,               # up to 16 coherent repetitions
        sample_rate=1.023e6 * 4,  # Hz: chip_rate · samples/chip
        cn0_dbhz=54,           # sensitivity (carrier-to-noise density, dB-Hz)
        pfa=1e-3, pd=0.9,      # target false-alarm / detection rates
    )
    # The engine sized the grid: 4 Doppler bins of 8250 Hz, 124 code bins.
    assert (acq.doppler_bins, acq.code_bins) == (4, 124)
    assert round(acq.doppler_res_hz) == 8250
    # Sizing is honest: pd_burst is the Pd of the whole BURST -- every dwell
    # its preamble spans, at an alignment it does not choose -- AVERAGED over
    # the straddle priors (random Doppler / code phase across the grid), not
    # the on-grid best case.
    assert acq.pd_burst >= acq.pd              # confirm it can meet the target

    # demo capture: a real 31-chip DSSS burst in light noise, split into
    # cf32 blocks (any block size works — the engine reframes internally).
    capture = np.tile(preamble, 36) * 8.0
    capture += (0.1 * (np.random.standard_normal(capture.size)
                + 1j * np.random.standard_normal(capture.size))
                ).astype(np.complex64)
    iq_stream = np.array_split(capture, 8)

    for chunk in iq_stream:                          # any cf32 block size
        for h in acq.push(chunk):            # one record per hit
            print(f"hit: Doppler bin {h['row']}, code phase {h['col']} "
                  f"samples, C/N0≈{h['cn0_dbhz_est']:.1f} dB-Hz")
    ```

______________________________________________________________________

## The acquisition problem

A spread-spectrum transmitter sends the same PN segment over and over (the
acquisition preamble). By the time it reaches you it has an unknown **code
phase** (propagation delay, a circular shift of the code) and an unknown
**carrier offset** (Doppler), and it is well below the noise floor. Acquisition
is the 2-D search that recovers both at once:

- **code phase** — *where* in the code period the signal sits (the matched-filter
    lag), and
- **Doppler bin** — *how far* the carrier has shifted.

The burst search evaluates the entire (Doppler × code-phase) grid per frame and
reports the cells whose detection statistic crosses an automatically set CFAR
gate.

______________________________________________________________________

## How it works — slow-time / fast-time

Acquisition is a delay–Doppler search, and the burst search factors it into two
FFTs over the repeated-segment structure. It frames the stream into a
`(doppler_bins, code_bins)` matrix where **each row is one PN segment — one code
repetition** — and there are `doppler_bins` of them:

- **fast-time** — *within* one segment (`code_bins = len(preamble)` samples). A
    circular correlation against the known preamble → the **code-phase** (delay)
    axis, in samples.
- **slow-time** — *across* the `doppler_bins` segments. An FFT along that axis
    resolves the per-segment carrier phase ramp → the **Doppler** axis.

```
            fast-time  (code_bins = len(preamble) samples, one segment)
          ┌─────────────────────────────────────────────┐
slow-time │ rep 0   · · · · · · · · · · · · · · · · · · │
(rows =   │ rep 1   · · · · · · · · · · · · · · · · · · │   FFT down ──► Doppler
 code     │  ...                                        │   columns
 reps)    │ rep d-1 · · · · · · · · · · · · · · · · · · │
          └─────────────────────────────────────────────┘
                      │ circular code correlation
                      ▼  along each row → code phase
```

The coherent depth `doppler_bins` is **chosen by the engine** — the smallest
number of repetitions in `[1, reps]` that meets `pd` at your `cn0_dbhz` (more on
that below). Internally the fast-time correlation is the FFT-domain
[2-D map](../gallery/detection2d.md) engine against a **single-row reference**
(the code in row 0, zeros elsewhere); the slow-time FFT is applied to the data
*before* that correlation. Because the engine ingests **raw** samples and does
the slow-time FFT itself, you never pre-transform anything — just `push` IQ.

!!! note "Doppler resolution and range (in Hz)"

    Two independent quantities, both reported as read-only properties:

    - **resolution** `doppler_res_hz = fs / (n · doppler_bins)` — set by how
        many repetitions the engine integrates (deeper → finer bins); `n` is the
        preamble's length in samples. (When the search is widened past the
        span by window tiles, the depth `D` is chosen inside every tile,
        `doppler_bins` counts tiles times `D`, and the resolution is
        `fs / (n · D)`.)
    - **span** `doppler_span_hz = ±fs / (2·n)` — the slow-time Nyquist, set by
        the *repetition period* `n/fs` alone, independent of `doppler_bins`.

    With a 31-chip code at 1.023 Mcps held 4 samples a chip (`n = 124`,
    `fs = 4.092 MHz`) and `doppler_bins=8`: bins are ≈4125 Hz apart, spanning
    ±16.5 kHz. To search *wider* than the native span, pass a wider
    `doppler_uncertainty` (the engine tiles it) or sweep a coarse Doppler grid
    in front — see [Widening the Doppler search](#widening-the-doppler-search).

______________________________________________________________________

## Auto-configuration from the physics

You do not pick a threshold, a coherent depth, or a bin count — you state the
operating point and the engine derives the grid with the
[detection functions](detection.md).

First it converts your sensitivity to the per-sample amplitude SNR the detection
math uses (noise power = `N0·fs` over the sampled bandwidth):

```
snr  = sqrt( 10**(cn0_dbhz/10) / fs )      # per-sample amplitude SNR
```

Then it picks the **smallest** coherent depth `D ∈ [1, reps]` whose **burst** Pd
meets `pd` — least latency for a strong signal:

```
for D in 1 .. reps:
    cells     = searched_bins(D) · code_bins      # Bonferroni population
    pfa_cell  = 1 - (1 - pfa)**(1/cells)
    eta       = det_threshold(pfa_cell)           # √(-2 ln pfa_cell)
    if burst_pd(snr, D, reps, eta) ≥ pd: break
doppler_bins = D     # none met: the D with the most burst Pd, underpowered
threshold    = eta · √(2/π)                        # eta in mean-CFAR units
```

`burst_pd` is what a caller actually gets from a burst. The engine searches
non-overlapping dwells of `D` repetitions aligned to the stream, not to the
burst, so a preamble of `reps` repetitions lands at a uniform offset and spans
about `reps/D` dwells, some of them only partly. The burst is detected when any
one of them is. A shallow `D` gets several chances; a deep one straddles the
preamble's edge at most alignments and loses more than its coherence gains, so
the sizer does not simply run to `reps` on a weak signal (doppler#1498). Each
dwell's Pd is AVERAGED over the straddle priors (quadrature), not taken
on-grid, with one Doppler and one code delay shared by every dwell of a burst,
and against the noise reference the gate actually divides by: the mean
magnitude of the whole surface, which the preamble's own correlation energy off
its peak inflates. A short code, or one with high sidelobes, therefore needs
more depth than its raw coherent gain suggests (doppler#1501).

The chosen grid is exposed as **read-only** properties:

```python
acq = Correlator(preamble, framing="burst", reps=16, sample_rate=1.023e6 * 4,
                 cn0_dbhz=56, pfa=1e-3, pd=0.9)

acq.doppler_bins, acq.code_bins   # 2, 124    — the grid the engine chose
acq.doppler_span_hz, acq.doppler_res_hz   # ±16500 Hz, 16500 Hz
acq.sample_rate                   # 4.092e6   — the rate given
acq.pfa_cell                      # per-cell false-alarm prob (Šidák)
acq.eta                           # raw Rayleigh threshold √(-2 ln pfa_cell)
acq.threshold                     # the CFAR gate actually applied (eta·√(2/π))
acq.n_noncoh                      # non-coherent looks (1 = pure coherent)
acq.pd_burst, acq.underpowered    # the burst's Pd, and whether it fell short
acq.pd_predicted                  # one dwell wholly inside the preamble
```

### Check `underpowered` after construction

When the operating point is infeasible — no coherent depth up to `reps` gives
the burst `pd` — auto-config does **not** raise; it builds a best-effort grid
at the depth with the most burst Pd, with `pd_burst < pd`, sets
`acq.underpowered = True`, and emits a `UserWarning`. It does not add
non-coherent looks: a burst has one frame of preamble, so a second look adds
noise and moves the hit a frame late (doppler#1181). Guard against shipping an
under-powered acquirer:

```python
assert acq.pd_burst >= acq.pd, f"under-powered: {acq.pd_burst:.2f}"
```

The levers that close a shortfall are a higher `cn0_dbhz` (if the signal really
is stronger), more `reps` (a longer preamble), or a tighter
`doppler_uncertainty`.

`cn0_dbhz` is the universal sensitivity spec — carrier-to-noise **density** in
dB-Hz, independent of sample rate. A stronger `cn0_dbhz` lets the engine reach
`pd` with fewer repetitions (lower latency, coarser Doppler):

Depths are sized at the **average Pd over the straddle priors** (random
Doppler and code phase across the grid — see `acq.straddle_loss` for the
mean amplitude derating), so the engine buys enough integration to meet
`pd` in operation, not just on-grid:

```pycon
>>> for cn0 in (58, 56, 54):
...     a = Correlator(preamble, framing="burst", reps=16,
...                    sample_rate=1.023e6 * 4, cn0_dbhz=cn0, pfa=1e-3, pd=0.9)
...     print(f"{cn0} dB-Hz: doppler_bins {a.doppler_bins}, "
...           f"pd_burst {a.pd_burst:.2f}, pd_predicted {a.pd_predicted:.2f}")
58 dB-Hz: doppler_bins 1, pd_burst 0.93, pd_predicted 0.40
56 dB-Hz: doppler_bins 2, pd_burst 0.93, pd_predicted 0.55
54 dB-Hz: doppler_bins 4, pd_burst 0.94, pd_predicted 0.75

```

`pd_predicted` (one dwell wholly inside the preamble) falls as `cn0_dbhz`
rises, because it is evaluated at the chosen depth, and a stronger signal is
given less of it.

`noise_mode` selects the CFAR estimator (`"mean"` by default, which is what the
analytic `threshold` assumes; `"median"` is more robust but is not analytically
calibrated).

______________________________________________________________________

## Streaming and reading hits

`push` accepts any-length cf32 blocks, buffers them in a ring, and emits one
detection per coherent **frame** (or, on the non-coherent path, per `n_noncoh`
accumulated frames) whose statistic clears the gate. `push` returns the hits
as a NumPy structured array, one record per hit, read by field name.

Pushes do not all cost the same. Each repetition is transformed at the push
that completes it, and the push that ends a dwell also runs the Doppler
transform and the decision over the whole dwell. More threads
(`set_threads`) shorten that push, and any push that brings much of a dwell
at once; a short push runs on the calling thread. The hits are the same
however the stream is cut and at any thread count:

```python
hits = acq.push(chunk)
for h in hits:
    dop, phase = int(h["row"]), int(h["col"])
    cn0, chip_phase = h["cn0_dbhz_est"], h["chip_phase"]
```

| field               | meaning                                                                                                                                  |
| ------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| `row`               | peak row — slow-time Doppler bin (`0 … doppler_bins-1`)                                                                                  |
| `col`               | peak column (`0 … lag_bins-1`); a column is `code_bins / lag_bins` samples of code phase, and `surface_chip_phase()` gives each in chips |
| `peak_mag`          | peak correlation magnitude over the surface                                                                                              |
| `noise_est`         | CFAR noise estimate                                                                                                                      |
| `test_stat`         | `peak_mag / noise_est` (compared against `threshold`)                                                                                    |
| `cn0_dbhz_est`      | estimated carrier-to-noise density (dB-Hz), comparable to `cn0_dbhz`                                                                     |
| `samples_consumed`  | raw sample offset (since this engine's own stream start) this hit's epoch ended at                                                       |
| `chip_phase`        | the `Dll` seed: the code's own phase at the hand-off, in chips (Dll's convention), advanced by the dwell's drift when a carrier is set   |
| `doppler_rate_hz_s` | the winning Doppler-rate hypothesis (Hz/s); 0 without `rate_hypotheses`                                                                  |
| `test_stat_peak`    | `test_stat` with the straddle loss of a delay between two lag columns put back                                                           |

Map the integer bins back to physical units:

```python
from doppler.acquire import bin_to_signed

def doppler_hz(dop, acq):
    """Doppler bin → Hz (the library's fold: numpy's fftfreq convention)."""
    return bin_to_signed(dop, acq.doppler_bins) * acq.doppler_res_hz

# a burst engine reads whole samples (a column is a sample); the continuous
# search's padded grid is code_bins / lag_bins samples a column
delay_chips = phase / 4                # code phase in samples ÷ samples/chip
```

`reset()` drains the ring and the coherent accumulator (use it between
independent captures).

!!! note "Code phase tracks the stream offset"

    The code phase is measured against the frame grid, which is anchored at sample
    0\. Inserting `Δ` extra samples of lead-in (silence) before the burst shifts
    every reported code phase by `Δ mod code_bins` samples (the column moves by
    that times `lag_bins / code_bins`) — that offset *is* extra
    propagation delay. Frame the same burst at a different stream position and the
    Doppler bin is unchanged but the code phase rotates accordingly.

______________________________________________________________________

## How many hits to expect

Acquisition fires once per coherent frame while the burst fills the search
window. The engine frames on a fixed grid anchored at stream sample 0, so a frame
produces full processing gain only when its whole `n = doppler_bins·code_bins`
window lies inside the burst. For a burst of `R` segments (`R·code_bins` samples)
after `L` lead-in samples, the count of full-gain frames is

```
F = (L + R·code_bins) // n  -  ceil(L / n)
```

On the pure-coherent path each full frame yields one hit. A **frame-aligned**
lead-in (`L` a multiple of `n`) gives exactly `F` hits at one cell; a non-aligned
lead-in gives `F` to `F+2` (boundary frames that straddle the burst edge may also
fire) and rotates the code phase by `L mod code_bins`. On the non-coherent path
(`n_noncoh > 1`) a hit arrives once per `n_noncoh` accumulated frames. A payload
that follows the preamble on a **different** code decorrelates from the matched
filter and does not produce burst-cell hits.

______________________________________________________________________

## Choosing parameters

### The minimum you must supply

Construction is physics-only, and only four arguments have no meaningful
default. The smallest robust call is:

```python
acq = Correlator(
    preamble,             # one period of the preamble's samples
    framing="burst",
    sample_rate=1.023e6 * 4,  # their sample rate (Hz)
    cn0_dbhz=68,          # your link-budget sensitivity (dB-Hz)
)
assert acq.pd_burst >= acq.pd       # confirm the search can meet the target
```

`reps` defaults to 1: a preamble of one period, which almost always lands
across two dwells and gives each only part of it. That costs about 3 dB here
— at 61 dB-Hz one aligned dwell would predict 0.81, the burst gets 0.47 — so
state the repetitions your preamble really has.

The tiers:

- **Required — no meaningful default:** the preamble (one period of its
    samples: for a PN code, `bin_to_nrz` held for the samples per chip), its
    `sample_rate` (Hz; `1.0` for normalized units — 0 is refused), and
    `cn0_dbhz`
    (the sensitivity; without one the engine integrates the whole preamble
    with no target to size against).
- **Set for your front end:** `reps` (how many coherent repetitions you can
    afford — the coherence ceiling and your latency budget; default 1).
- **Safe defaults — leave unless you have a reason:** `pfa=1e-3`, `pd=0.9`,
    `noise_mode="mean"`, `doppler_uncertainty=0` (full native span).
- **No non-coherent looks to opt into:** a burst engine never adds them
    (`n_noncoh` stays 1). A burst has one preamble, so a second look only adds
    noise and arrives late; when no depth up to `reps` meets `pd`, the engine
    reports `underpowered` instead.

The period is **not** a parameter — it is `len(preamble)`, so the engine and
your replica can never disagree.

### Waveform vs. operator knobs

Some inputs describe the **transmitted waveform** — the receiver must match them,
they are not knobs:

- **the preamble** (`ref`) — one period of the transmitted preamble, as samples at your
    front end's rate. For a PN code: its chips by `bin_to_nrz`, each held for the
    samples per chip (`sample_rate / chip_rate`; *not* samples per *symbol* —
    that is `sps`). Its length is the period `n`.
- **`sample_rate`** — the rate (Hz) those samples are at. It sets the Doppler
    **span** `±sample_rate/(2n)`. You only move it by resampling the front end.
- (The continuous search takes the code's chips as NRZ (`±1`), `chip_rate`
    and `sample_rate`, and builds the samples itself. One code period is then
    `sample_rate · len(code) / chip_rate` samples, which must be a whole
    number; a power of two, such as 2,048 for a 1,023-chip code, makes the
    search fastest.)

The genuine receiver / operator knobs:

| Goal                                 | Lever                                                        |
| ------------------------------------ | ------------------------------------------------------------ |
| Tighter false-alarm rate             | smaller **`pfa`** (raises `threshold`)                       |
| Hold `pd` at lower C/N0              | larger **`reps`** (deeper coherent integration)              |
| More sensitive within a known offset | tighter **`doppler_uncertainty`** (fewer cells → lower gate) |
| Robust noise estimate (uncalibrated) | **`noise_mode="median"`**                                    |

`reps` is the preamble's length and the coherent ceiling; the engine uses the
*smallest* depth whose burst Pd meets `pd`, so a strong signal resolves in a few
repetitions. A longer preamble helps twice over: deeper dwells are possible, and
every depth gets more dwells to detect in. A burst engine never adds
non-coherent looks (`n_noncoh` stays 1), and there's no `max_noncoh` to raise.

!!! warning "`reps` assumes a data-free coherent window"

    Deeper coherent integration (a larger `reps`/`doppler_bins`) is only safe for
    the classic **preamble** case this section describes — a data-free code
    repeated back to back. Raising it on a **continuous, data-modulated**
    signal doesn't just cost some gain, it can produce a deterministic
    **mislock** onto the wrong Doppler bin. See
    [Continuous, data-modulated signals](#continuous-data-modulated-signals-the-asynchronous-symbol-clock-case)
    below before reaching for `reps` on that kind of signal.

### Narrowing the Doppler search

If you already know the carrier offset lies within `±Δf`, pass
`doppler_uncertainty=Δf` (Hz). Within the native span, the engine then scans only
the Doppler bins inside that band, so the CFAR threshold pays a Bonferroni penalty
over **fewer** cells — a lower gate at the same system `pfa`, i.e. more
sensitivity for free. A value beyond the native span is accepted: the engine
tiles the range with frequency windows one native span wide, and chooses the
coherent depth inside every tile (see
[Widening the Doppler search](#widening-the-doppler-search) for that and for the
coarse-mix bank).

______________________________________________________________________

## Continuous, data-modulated signals — the asynchronous-symbol-clock case

Everything above assumes the classic **preamble** case: an isolated run of the
*same*, data-free code repeated back to back, so any coherent depth up to
`reps` sums honestly. That assumption breaks for a **continuous** carrier —
e.g. a beacon or telemetry stream where the spreading code repeats forever and
BPSK data rides on top continuously, with a symbol clock that is *not* an
integer multiple of the code-epoch clock (`chip_rate / symbol_rate` not a
whole number — the common case in real hardware, where the two clocks derive
from independent budgets). The burst search is the wrong tool for this case
full stop, not just a tuning risk — reach for the continuous search,
`Correlator(chips, framing="continuous", ...)`, instead (below).

### Why this changes the sizing decision

A data-bit transition landing *inside* one coherent epoch splits that epoch's
contribution into two oppositely-signed halves. This does more than cost some
correlation gain at the true code phase — it can produce a genuine,
deterministic **mislock**: the code's off-peak correlation has no bound over
an unequal-length partial window the way it does over a full period, so at
some *other* candidate phase the two mis-signed partial sums can happen to add
constructively and beat the (weakened) true-phase peak. This is not a noise
event: a bad epoch replayed with all injected noise removed reproduces the
identical mislock, bit for bit.

The failure only shows up once your coherent window spans more than a small
fraction of a symbol — which is exactly what a naive
`Correlator(preamble, framing="burst", reps=16, ...)` call risks on a signal
like this: its
whole reason for existing is to greedily grow the coherent depth
(`doppler_bins`) up to `reps` to meet `pd`, with no notion that a
data-modulated symbol clock might be present at all — the burst search only
ever sees the preamble's samples and their rate. There is no parameter that
makes that flavor safe here; the fix is to use the other framing.

### The robust default: the continuous search, not the burst search

The continuous search closes this footgun structurally rather than
pricing it as a tunable trade-off: it **always** window-tiles the Doppler
search (rolling one epoch's own FFT spectrum across parallel frequency-window
hypotheses — the same mechanism as [Widening the Doppler
search](#widening-the-doppler-search) below, but built in). It combines
coherently across epochs only inside a tile, and only across epochs you
declare free of data (`code_only_epochs`, default 1, so by default it never
does): `coherent_bins` is derived from that and capped by `doppler_rate`.
There is no `reps`-like ceiling to raise by mistake. The rest of the
sensitivity margin comes from `n_noncoh`, auto-selected to meet `pd` up to an
internal 256-look safety valve — never a caller-tuned cap.

Given the high-level inputs a typical caller actually has — the `code`, the
`chip_rate`, a Doppler uncertainty, and a `cn0_dbhz` sensitivity — construction
looks just like the burst search's, minus `reps`, with the chips as NRZ
(`0 -> +1`, `1 -> -1`; anything not exactly `±1` is refused):

```python
from doppler.correlation import Correlator

chip_rate = 1.023e6            # Hz, the waveform (matches the code above)
symbol_rate = 2400.0           # Hz -- present and asynchronous to chip_rate
doppler_uncertainty = 5000.0   # Hz, your link's Doppler budget

chips = np.where(code & 1, -1, 1).astype(np.complex64)   # chips as NRZ
acq = Correlator(
    chips, framing="continuous", chip_rate=chip_rate, cn0_dbhz=52,
    sample_rate=4 * chip_rate, doppler_uncertainty=doppler_uncertainty,
    symbol_rate=symbol_rate,  # diagnostic only -- see below
    pfa=1e-3, pd=0.9,
)
assert acq.pd_predicted >= acq.pd    # a higher cn0_dbhz or tighter
                                      # doppler_uncertainty closes a shortfall
                                      # (there is no reps/max_noncoh to raise)
assert acq.doppler_bins == 1         # doppler_uncertainty (5 kHz) is inside
                                      # the native span here, so one window
                                      # covers it -- widening it further would
                                      # just tile more single-epoch windows,
                                      # never a coherent depth
```

`symbol_rate` (and the derived read-only `epochs_per_symbol`) are
**diagnostic only** on this flavor — they don't feed sizing at all, because
sizing never had a coherent-depth axis to protect from the data clock in the
first place. Pass it if you want `epochs_per_symbol` for your own logging;
omit it and nothing about the search changes.

This is the robust default for a second, independent reason beyond the
mislock: **it doesn't require phase coherency across the integration window.**
A coherent stack over several epochs (the burst search's `doppler_bins > 1`)
is a single-frequency-hypothesis slow-time FFT — it implicitly assumes the
carrier's phase evolves predictably across the *entire* window. Any unmodeled
dynamics inside that window (residual acceleration, oscillator phase noise, a
Doppler rate finer than the bin grid resolves) bleeds coherent gain away as
the window lengthens, on top of whatever the data-transition mechanism costs.
The continuous search's non-coherent combining is blind to phase between looks by
construction, so it is immune to that failure mode too — a real channel has
these drift sources even when a controlled simulation does not model them.
The one thing you give up is the classic non-coherent combining loss (roughly
1–3 dB versus the same total energy combined ideally coherently, for small
`N`) — a fair price for robustness on a continuous, data-modulated link.

!!! info "`doppler_resolution` was removed, not left as a knob"

    An earlier iteration of the continuous search had `doppler_resolution` (floor a
    minimum Doppler-bin resolution), to serve a genuine, separate need —
    handing a finer Doppler estimate to a downstream tracking loop — but it
    worked by **forcing the coherent depth up**, exactly the mislock risk
    this section describes. Confirmed directly on this
    project's own continuous receiver: forcing `doppler_bins` up via
    `doppler_resolution` to shrink a downstream carrier-loop's pull-in range
    caused *frequent, gross* mislocks (the wrong Doppler bin winning
    outright, not just reduced accuracy) — the data modulation's own
    baseband spectrum, sampled at close to one sample per symbol, is
    broadband enough to alias real energy across the *entire* Doppler-bin
    axis once the coherent window spans more than a handful of symbols.
    Rather than leave a foot-gun knob on the constructor with a "use with care"
    caveat, it was removed entirely. The only coherent depth the continuous
    search takes now is the one you declare safe (`code_only_epochs`),
    and `doppler_rate` exists only to CAP it — it can lower the depth, never
    raise it. A
    finer Doppler estimate downstream is still a real need; it belongs to a
    resolution mechanism that doesn't grow real coherent depth (zero-padding
    the Doppler FFT, not yet shipped), not a parameter on this constructor.

### When the burst search is still the right call

If there is no continuous data modulation to speak of — a genuine data-free
preamble, the classic case the rest of this guide describes — none of this
applies: use the burst search and get the coherent sizing (the smallest
depth up to `reps` whose burst Pd meets `pd`, with no non-coherent looks),
which pays no combining-loss penalty. Reach for the continuous search only when the code
carries
continuous data modulation during acquisition itself.

### Advanced: pinning the grid directly

Both search flavors' auto-config are convenience layers over the same underlying
knob: `doppler_bins` and `n_noncoh`. If you already know the grid you want —
from a prior characterization run, or because you want to A/B two specific
configurations without reconstructing the object — `configure_search_raw`
pins it directly, bypassing auto-sizing:

```python
acq.configure_search_raw(doppler_bins=1, n_noncoh=8)
```

It resizes every buffer/plan the grid touches (the slow-time FFT, the code
correlator, every per-frame scratch buffer) and re-derives the threshold
ladder for that exact grid, clearing any in-flight accumulation — call it
between `push()` calls, never a substitute for one. Bounds are still
enforced (`doppler_bins ∈ [1, reps]` — on the continuous search, `reps`
is internally pinned to `1`, so this collapses to `doppler_bins == 1` there;
`n_noncoh ∈ [1, 256]`, the same internal safety-valve ceiling as auto-config);
an out-of-range pin raises `ValueError` and leaves the engine at its prior
grid.

!!! warning "Pinning a large `doppler_bins` on the burst search bypasses the mislock protection too"

    `configure_search_raw` is a direct pin — it doesn't know or care whether
    your signal is continuous and data-modulated. Pinning a large
    `doppler_bins` on the burst search reintroduces exactly the mislock risk
    described in
    [Continuous, data-modulated signals](#continuous-data-modulated-signals-the-asynchronous-symbol-clock-case)
    above, with no honest Pd pricing to warn you. Only pin a coherent depth
    beyond a handful of epochs when you know the window is genuinely
    data-free (a preamble) for its whole span — on a continuous signal, pin
    the continuous search's `n_noncoh` instead (its `doppler_bins` bound collapses to
    `1`, so there's no coherent depth to accidentally pin up). Note that a pin
    also drops window tiling back to one native window, so a pinned
    continuous search no longer covers a `doppler_uncertainty` wider than the
    span.

______________________________________________________________________

## Widening the Doppler search

The native search spans only `±sample_rate/(2n)` (`±chip_rate/(2·sf)` for a code) — one
slow-time Nyquist, set by the code period. Past that, the engine can tile the
range itself: pass the wider `doppler_uncertainty`, and it searches frequency
windows one native span wide, with the coherent depth chosen inside every
tile. For a range many times the span, tile it with a sequence of **coarse
Doppler hypotheses** instead: mix the raw stream down by each
`f_coarse` and run the burst search on the result. The engine's fine FFT then
resolves the residual within the native span, and the absolute Doppler is
`f_coarse +` the fine bin.

```python
import numpy as np

chip_rate = 1.0e6
fs = chip_rate * 2                         # spc = 2
# Half this code's native window (chip_rate / sf), per the step rule below.
coarse_step = chip_rate / (2 * len(nrz))
coarse = np.arange(-100e3, 100e3, coarse_step)   # coarse grid (Hz)
pre2 = np.repeat(nrz, 2).astype(np.complex64)   # the code at 2 samples/chip
bank = [Correlator(pre2, framing="burst", reps=10, sample_rate=fs,
                   cn0_dbhz=60, pfa=1e-3, pd=0.9)
        for _ in coarse]                   # one engine per channel (own state)

n0 = 0
for chunk in iq_stream:                                  # any cf32 block
    n = n0 + np.arange(len(chunk))
    for f_coarse, acq in zip(coarse, bank):
        mixed = (chunk * np.exp(-2j * np.pi * f_coarse / fs * n)).astype(np.complex64)
        for h in acq.push(mixed):
            dop, phase = int(h["row"]), int(h["col"])
            k = bin_to_signed(dop, acq.doppler_bins)
            doppler_hz = f_coarse + k * acq.doppler_res_hz
            print(f"hit: {doppler_hz:+.0f} Hz, code phase {phase}")
    n0 += len(chunk)
```

- **Coarse step.** Within-segment carrier rotation (`residual · code-period`
    cycles) sinc-rolls the code correlation, so keep the residual under ~0.25 cycle
    for \<1 dB loss. Stepping by the **full** native window (`chip_rate/sf`) abuts
    the tiles but leaves a half-window residual at each edge — 0.5 cycle, ~4 dB
    down. Halving the step (50% overlap) drops the residual to 0.25 cycle (\<1 dB)
    at twice the channel count.
- **Relation to the roll method.** Mixing the input is the continuous-frequency
    dual of rolling `conj(FFT(code))` by integer bins (each bin = one native
    window); mixing just lets you choose a finer, half-window step.
- **Cost** scales linearly with the number of coarse channels; the inner fine
    search is unchanged.

### Worked example — 1 Mcps, length-1000 code, ±100 kHz

| quantity              | value                                          |
| --------------------- | ---------------------------------------------- |
| chip rate `chip_rate` | 1 Mcps                                         |
| code length `sf`      | 1000 chips                                     |
| code period           | `sf/chip_rate` = 1 ms                          |
| repetitions `reps`    | 10 → up to 10 ms coherent integration          |
| samples/chip `spc`    | 2 → `fs` = 2 Msps, `code_bins = sf·spc` = 2000 |

**Fine (native) search** — the Doppler figures depend only on the waveform, not
`spc` (it cancels):

- resolution = `chip_rate / (sf · doppler_bins)` = `1/(10 ms)` = **100 Hz** at the
    full `doppler_bins = 10`
- span = `±chip_rate / (2·sf)` = **±500 Hz** (10 bins)
- code-phase bins = `code_bins` = **2000** (half-chip, because `spc = 2`)

**Reaching ±100 kHz** — that is 200× the native ±500 Hz window, so sweep a coarse
grid (`200 kHz` total to cover):

- abutting tiles: step = native window = `chip_rate/sf` = **1 kHz** →
    `200 kHz / 1 kHz` = **200 channels**, but the `±500 Hz` edge residual costs
    ~4 dB.
- low-loss (50% overlap): step = `chip_rate/(2·sf)` = **500 Hz** →
    `200 kHz / 500 Hz` = **400 channels**, residual `±250 Hz` (≤ 0.25 cycle, \<1 dB)
    — the same rule the snippet above applies to its own 31-chip code, where
    it gives a 16 kHz step and 13 channels.
- each channel searches up to a `10 × 2000` (Doppler × code-phase) surface at the
    native **100 Hz** resolution, with up to 10 ms of coherent gain. The engine
    uses the smallest depth that meets `pd`, so a strong link searches fewer
    rows at a coarser resolution.

So acquisition is **200–400 fine searches**, one per coarse mix —
The burst search runs the inner search and CFAR; your loop sweeps `f_coarse`.
Halving the requirement
(e.g. ±50 kHz) halves the channel count; a shorter code (smaller `sf`) widens the
native window and cuts the coarse sweep proportionally.

______________________________________________________________________

## The DSSS receive chain

The burst search is the front of a two-stage receiver: **acquire**, then
**track**. Once it reports a `(Doppler bin, code phase)`, hand the coarse
estimate to the [`BurstDespreader`][doppler.dsss.BurstDespreader], which closes a
DLL + Costas loop to track code phase and carrier and recover the payload
bits. The search lives in `doppler.correlation`, the despreaders in
`doppler.dsss`:

```python
from doppler.correlation import Correlator
from doppler.dsss import BurstDespreader
```

`DsssBurstReceiver` composes the whole chain in C — acquisition, a
[`BurstCapture`][doppler.acquire.BurstCapture] that turns detections into
windows, and the despreader — so most links never wire these by hand.

______________________________________________________________________

## See also

- [Correlator guide](correlator.md) — the one class, and how its knobs pick
    a flavor
- [Python: Correlation API][doppler.correlation] — the full
    `Correlator` reference
- [Python: Acquire API][doppler.acquire] — `BurstCapture` and
    `bin_to_signed`
- [Python: DSSS API](dsss-receivers.md) — `BurstDespreader` and the composed receivers
- [Python: Detection Statistics](detection.md) — `det_threshold` / `det_pd` / `det_dwell`
- [Gallery: 2-D Acquisition](../gallery/detection2d.md) — the 2-D detector's
    matched-filter surface
- [Design: pure-functional acquisition kernel](../design/acq-fn.md) — the
    elastic `(ddc_fn, acq_fn)` pipeline design, for pod fan-out and
    checkpoint/resume

---
description: "Despread, track and demodulate direct-sequence spread spectrum: the despreaders, the burst demodulator, the composed continuous and burst receivers, the async receiver and its pool."
---

# DSSS Receivers

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/dsss-receivers/">Read it on the documentation site</a>.
</p>

The `doppler.dsss` module provides a full DSSS receiver: two despreaders
that track and despread once a signal is acquired — **`Despreader`**, the
continuous DLL+Costas receiver (GPS-like, always tracking), and
**`BurstDespreader`**, the preamble-aware payload tracker for latency-bound
bursts — and the receivers that compose them. The searches that find the
code phase and Doppler in the first place are the searches of
[`Correlator`][doppler.correlation.Correlator] (`framing="continuous"` and
`framing="burst"`) and the [acquire API][doppler.acquire]'s
`BurstCapture`.

Source:
[`src/doppler/dsss/__init__.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/dsss/__init__.py)

## `PolynomialPhaseEstimator` — feedforward frequency + chirp-rate estimator

`PolynomialPhaseEstimator` recovers the **frequency** and **chirp rate** (Doppler and
Doppler rate) of a complex sequence in one shot — no tracking loop — via a
**coherent (chirp-rate × frequency) matched-filter surface**: for each rate
hypothesis it dechirps the sequence and FFTs it, and the surface's global peak
(parabola-interpolated in both axes) gives `(r, f)`. Being fully coherent it is
the matched-filter-optimal estimator, so it holds at low SNR. The single
`max_rate` knob spans both regimes: **`max_rate = 0`** collapses to one FFT —
pure Doppler, near-static — while **`max_rate > 0`** searches a `±max_rate`
dechirp bank for a severe LEO chirp (cost scales with the rate span).
`set_threads(n)` splits a long search across `n` threads; it starts at one, and
the estimate is the same at any count. The caller
strips modulation first (data-aided wipe, or square an M-PSK stream for the
non-data-aided case). `estimate(x)` returns a
`PolynomialPhaseEstimate(freq_norm, rate_norm, snr_db)` record in normalized units
(cycles/sample and cycles/sample²); scale by the sequence's sample rate for Hz.
It is the feedforward front-end for chirping-burst demodulation.

**Was there a tone at all?** `estimate()` always returns a peak, and noise has
one too. `noise_threshold_db(n, pfa)` is the `snr_db` that noise alone passes
with probability about `pfa`, for a segment of `n` samples. Compare against it
before you use the frequency:

```python
import numpy as np
from doppler.estimation import PolynomialPhaseEstimator

n = 4096
p = PolynomialPhaseEstimator(max_len=n, max_rate=0.0)
threshold = p.noise_threshold_db(n, 1e-3)

rng = np.random.default_rng(1)
noise = rng.standard_normal((n, 2)) @ np.array([1, 1j])
tone = 0.2 * np.exp(2j * np.pi * 0.1 * np.arange(n))

assert p.estimate(noise.astype(np.complex64)).snr_db < threshold
found = p.estimate((noise + tone).astype(np.complex64))
assert found.snr_db > threshold
assert abs(found.freq_norm - 0.1) < 1e-4
```

To see why an estimate came out as it did, draw `p.spectrum(x)`: `p.nfft` points
in dB over their mean, from -0.5 to 0.5 cycles a sample, on the same scale as
`snr_db` and the threshold. Pass `rate_norm` to take a chirp out first.

Ask for the threshold at the length you estimate over: a longer segment, or a
wider `max_rate`, gives noise more places to peak and needs a higher bar. How close
the delivered rate is, and where it was measured, is on the
[design page](../design/ppe.md).

**How long a segment do you need?** `performance(n, snr_db, rate_norm, pfa)`
answers before you have any samples. Give it the length, one sample's SNR, the
tone's chirp rate and the false-alarm probability you check against. `p_wrong`
is the most often noise reads higher at another frequency, and `p_miss` the
most often the right peak falls under the threshold. An estimate you check is
lost at most as often as the two together:

```python
from doppler.estimation import PolynomialPhaseEstimator

p = PolynomialPhaseEstimator(max_len=1 << 16, max_rate=0.0)
n = 64
while True:
    e = p.performance(n, snr_db=-15.0, rate_norm=0.0, pfa=1e-3)
    if e.p_wrong + e.p_miss <= 0.01:  # right 99 times in 100
        break
    n *= 2

assert n == 2048
assert e.freq_sd < 1 / n  # and then well inside one FFT bin
```

`freq_sd` is the frequency error to expect of a steady tone, in cycles a
sample. If the tone chirps and `max_rate` is 0, `chirp_loss_db` is what that
costs the peak, and both probabilities include it: a longer segment then stops
helping, which is when to turn the rate search on.

## `BurstDemod` — feedforward DSSS frame demodulator

`BurstDemod` is the whole post-acquisition payload chain, in C, with **no
tracking loops**: it estimates the residual Doppler *and* Doppler rate
feedforward (composing `PolynomialPhaseEstimator` over the unmodulated preamble),
dechirps the burst at sample rate, despreads the short data code to soft BPSK
symbols and finds the frame by its sync word. The one
`max_rate` knob spans both operating points: **near-static Doppler** (`0`, a
single-FFT estimate) and a **severe LEO chirp** (`> 0`, the coherent rate
search). It is one-shot per burst — seed it from acquisition and call `demod`.

`demod(x)` returns the whole frame's bits, sync word first, and does not say
whether they are good: `check()` and `read_field_bits()` on the description the
transmitter used do that. It is one frame at a known place, so nothing has to
be found; for a stream of bits there is [`FrameReader`](reading-frames.md). The
read-back properties report `est_freq_hz`, `est_rate_hz`, `frame_offset`, and
`n_symbols`.

```python
import numpy as np
from doppler.dsss import BurstDemod

# Build a burst: 5x acquisition preamble, then a spread frame
# [Barker-13 sync | payload | CRC-16]. A real receiver takes (f0, code
# phase) from the burst `Correlator`/`BurstCapture`; here we seed a known
# prior so the block runs.
acq_code = ((np.arange(500) * 2654435761 >> 13) & 1).astype(np.uint8)
data_code = ((np.arange(50) * 40503 >> 7) & 1).astype(np.uint8)
sync_word = np.array([0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0], np.uint8)
payload = ((np.arange(64) * 7 + 3) & 1).astype(np.uint8)

def _sign(b):                              # 0/1 chips -> +1/-1 BPSK
    return np.where(np.asarray(b) & 1, -1.0, 1.0)

# ONE description of the frame: the transmitter spreads it, the receiver is
# told it (its sync word and its length), and nobody sums field lengths.
from doppler.wfm import Frame
desc = Frame(sync=sync_word, payload=payload, crc="crc16")
frame = desc.bits()                        # sync | payload | CRC-16
chips = [np.tile(_sign(acq_code), 5)]      # unmodulated preamble
chips += [_sign(b) * _sign(data_code) for b in frame]
f0, preamble_start = 0.012, 0              # cyc/sample; from acquisition
bb = np.repeat(np.concatenate(chips), 4).astype(np.complex64)
nn = np.arange(len(bb))
rx = (bb * np.exp(2j * np.pi * f0 * nn)).astype(np.complex64)

d = BurstDemod(data_code, desc, spc=4, chip_rate=1e6, carrier_hz=0.0,
               max_rate=0.0, est_segments=10)
d.set_preamble(acq_code, reps=5)
d.set_prior(f0, preamble_start)
frame = d.demod(rx)                 # the FRAME's bits, sync word first
# The demodulator stops at decisions; the description checks the frame.
assert desc.check(frame).passed
assert np.array_equal(desc.read_field_bits(frame, "payload"), payload)
```

## `Despreader` — continuous tracking receiver

A complete continuous DSSS-BPSK receiver in one object: `Despreader` composes
a carrier loop (`Costas`, FLL-assisted) and a code loop (`Dll`) on a single
shared integrate-and-dump. It wipes the carrier (integer-NCO) a run at a time,
up to the end of the code period, and feeds each de-rotated sample to the DLL's
early/prompt/late correlators; per code period it dumps the prompt and updates both loops — the
code loop on the early/late envelopes, the carrier loop on the same prompt.
`steps()` emits one despread prompt symbol per code period; `bits()` turns the
prompts into hard data bits. Where you split a stream into calls moves the last
bits of the prompts; the same calls always give the same prompts.

`bn_fll > 0` enables FLL-assisted carrier pull-in. When a data bit spans
`periods_per_bit` code periods (GPS C/A: 20), `bits()` **bit-syncs** — it
histograms the prompt sign-flip positions to find the bit boundary
(`bit_phase`), then coherently sums `periods_per_bit` prompts per bit. Each
bit follows the library's one polarity, the one `mpsk_core.h` defines: bit
`b` is sent as `1 - 2b`, so a negative prompt sum is a 1, exactly as
`doppler.cvt.nrz_to_bin` decides. The despreader is seeded by acquisition (coarse carrier frequency + code phase)
and tracks the residual.

```python
import numpy as np
from doppler.dsss import Despreader
from doppler.wfm import Synth

code = np.random.default_rng(1).integers(0, 2, 127).astype(np.uint8)
rx = Synth(type="pn", pn_length=7, sps=8).steps(127 * 8 * 4)  # PN-spread IQ

d = Despreader(code, sps=8, init_norm_freq=0.0, init_chip=0.0,
               bn_carrier=0.05, bn_code=0.005, bn_fll=0.03,
               zeta=0.707, spacing=0.5, periods_per_bit=1)
symbols = d.steps(rx)   # one despread prompt per code period
bits    = d.bits(rx)    # hard data bits (bit-synced when periods_per_bit > 1)
```

## `BurstDespreader` — tracking receiver

Seeded with a coarse frequency and code-phase estimate (from the
2-D detector or the burst search, both flavors of `Correlator`), the
`BurstDespreader` locks
the signal with a code-tracking **delay-locked loop** and a carrier-tracking
**Costas loop**, despreads the payload, and emits symbols.

## How it works

Every dimension is a run-time parameter — spreading code, spreading factor
(`sf`), samples-per-chip (`sps`), loop bandwidths. Per input sample the
despreader wipes the carrier (an inline NCO driven by the Costas loop), then
correlates against early / prompt / late replicas of the code. Once per code
period it dumps the three accumulators:

- the **prompt** accumulator is the despread symbol — its sign is the BPSK
    decision, its phase/magnitude the soft information;
- the **non-coherent early-minus-late** envelope drives the DLL
    (`track.LoopFilter`) → code phase/rate;
- the **decision-directed** product drives the Costas loop → carrier
    frequency/phase.

**Seeding from acquisition.** `init_norm_freq` is the carrier frequency in
cycles/sample and `init_chip_phase` the code phase in chips; the caller converts
the detector's `(Doppler bin, code-phase chip)` into those units (the bin→Hz map
depends on the search grid, so it stays application-side).

**Distinct acquisition vs data codes.** Real bursts use a long acquisition code
for the preamble and a different (often shorter) data code for the payload.
`set_acq(acq_code, acq_reps)` enables **preamble-aided pull-in** — track the
unmodulated, repeated acquisition preamble coherently (a full ±π discriminator,
so even a wide residual pulls in), then switch to the data code at the payload.
Omit it for payload-only operation (seeded from acquisition).

Tracking state is readable: `norm_freq` (carrier estimate), `code_phase`,
`lock_metric` (0–1), `snr_est`. The cf32 symbol output chains over the `stream`
module's `dp_header_t` framing like any other DSP block.

### Despread a payload seeded from acquisition

```python
import numpy as np
from doppler.dsss import BurstDespreader

# data_code: 0/1 spreading chips; seed from the acquisition peak.
# rx is the received capture (reuse the burst built above).
data_code = ((np.arange(32) * 40503 >> 7) & 1).astype(np.uint8)
acq_freq, acq_chip = 0.012, 0.0
d = BurstDespreader(data_code, sf=32, sps=2,
               init_norm_freq=acq_freq, init_chip_phase=acq_chip)
symbols = d.steps(rx)        # complex64 prompt symbols
bits    = d.bits(rx)         # or hard BPSK bits (0/1)
round(d.lock_metric, 2)      # ~1.0 once locked
```

### Preamble-aided pull-in with a distinct acquisition code

```python
burst = rx                        # a received capture (from above)
d = BurstDespreader(data_code, sf=32, sps=2)
d.set_acq(acq_code, acq_reps=5)   # 5-rep preamble pulls the loops in
symbols = d.steps(burst)          # preamble emits nothing; payload follows
```

## `DsssReceiver` — the composed continuous receiver

The single-object form of `Correlator -> Dll(segments) -> RateConverter -> MpskReceiver`: only `code`/`chip_rate`/`symbol_rate` are required,
everything else defaults to this project's own validated values, with
`configure_search_raw`/`configure_lock_raw`/`configure_chain_raw` as the
power-user escape hatches. See the
[DsssReceiver gallery page](../gallery/dsss-receiver.md) for the full
story this composes.

**BPSK only.** `m` other than 2 is a `ValueError` that names it: QPSK and 8PSK
are not supported yet ([#4159](https://github.com/doppler-dsp/doppler/issues/4159)).
For those, despread the signal and give the result to
[`MpskReceiver`](tracking-loops.md), which decodes both. The same holds for
`AsyncDsssReceiver` and `AsyncDsssPool`.

> [!WARNING]
> **Not for low signal levels, and a false detection is not given up.**
>
> With the gallery page's signal and settings, `DsssReceiver` may not hold
> below about 48 dB-Hz, 15 dB Es/N0: the carrier turns by half a turn during a
> run and the data changes sign ([#4058](https://github.com/doppler-dsp/doppler/issues/4058)). At any level, a detection on noise is
> not given up, even when a signal then arrives ([#4059](https://github.com/doppler-dsp/doppler/issues/4059)).
> `lock` can read high all the while, so look for something known in the
> data, such as a frame marker, and call `reset()` if it does not come.
>
> For low signal levels use
> [`AsyncDsssReceiver`](#asyncdsssreceiver-the-packaged-continuous-async-receiver),
> and set `cn0_dbhz` to the weakest signal you want to decode.
> [At the CCSDS 415.1-B-1 point](#at-the-ccsds-4151-b-1-point-ccsds415receiver-and-ccsds415pool) its
> bit error rate is measured, from when its locks are up and the polarity is declared, until a slip: on
> data symbols, within 1 dB of the BPSK bound from 4 to 7 dB Es/N0.

> [!WARNING]
> **`configure_search_raw` bypasses the mislock-avoiding auto-sizer.**
>
> See the gallery page's own warning before pinning a large `doppler_bins`
> directly — `DsssReceiver` always has `symbol_rate` set, so the default
> auto-sizing exists specifically to avoid a confirmed mislock failure
> mode that a raw pin bypasses.

```python
import numpy as np
from doppler.dsss import DsssReceiver

code = np.random.default_rng(1).integers(0, 2, 127).astype(np.uint8)
rx = DsssReceiver(code, chip_rate=3.0e6, symbol_rate=2100.0, sample_rate=6.0e6)
x = np.zeros(1024, dtype=np.complex64)   # no real signal here -- just show the call
syms = rx.steps(x)   # empty while searching; every symbol once tracking
rx.tracking          # 0 = searching, 1 = tracking and demodulating
```

## `DsssBurstReceiver` — the composed burst chain

`DsssBurstReceiver` is the burst-mode counterpart of `DsssReceiver`: it
acquires a burst's preamble, captures it and demodulates the frame in one
object, built from the frame description the transmitter spread. See
[its gallery page](../gallery/dsss-burst-receiver.md) for a run, and
[`BurstCapture`][doppler.acquire.BurstCapture] if you want the burst's samples without
the demodulation.

Two choices decide whether a moving emitter's frames arrive:

- **Give `carrier_hz` when the emitter moves.** The chip clock runs with the
    carrier, so a long frame slides off its code without it. The receiver then
    also keeps enough samples for the longest burst in the Doppler range it
    searches, and `min_gap` grows to match. `carrier_hz` has to be above that
    range.
- **Use 3 or more samples a chip if you can.** A burst seldom starts exactly
    on a sample. At 2 samples a chip, starting halfway between two of them
    costs about 3.5 dB
    ([#4228](https://github.com/doppler-dsp/doppler/issues/4228)).

After a `push()`, `events()` has a row for each burst. `frame_valid` is 1 when
every check in the frame came out good: a CRC, also under a randomizer, or
each codeword of an outer code, repaired ones included. A frame that nothing
checks is never valid. The row also has what the check counted, with the names
[`FrameDesc.check()`][doppler.wfm.FrameDesc] uses:

| what the row says                | what it means                                   |
| -------------------------------- | ----------------------------------------------- |
| `ok == units`, `symbols == 0`    | a clean frame                                   |
| `ok == units`, `symbols` above 0 | a good frame that needed repair: watch it climb |
| `ok < units`                     | a check failed, and `frame_valid` is 0          |
| `units == 0`                     | nothing in this frame can be checked            |

`symbols` rises before frames are lost, so it is the number to put on a
dashboard. [One frame at three noise levels](../gallery/dsss-burst-receiver.md#the-margin-shows-before-it-is-gone)
shows a clean one, one that spent part of its margin, and a lost one. The bits
`push()` returns are as received; `deframe()` gives the repaired ones.

## `AsyncDsssReceiver` — the packaged continuous async receiver

`AsyncDsssReceiver` wraps the whole acquire → carrier-refine → track chain
behind one `steps()` call for the continuous *asynchronous* waveform
(non-integer chips/symbol). One carrier loop, ahead of the despreader, tracks
the carrier and its Doppler and leaves the symbols on the real axis; the
demodulator behind it only finds the timing and decides. The carrier loop also
aids the code loop, for coupled clock Doppler, and a binary flag says when the
symbols are locked. [A link of your own](../gallery/async-dsss-own-link.md)
sets it up step by step for a link that is not CCSDS 415.

The receiver reports one consistent picture by value through `status()`.
It carries no timestamp: the caller owns the sample clock and stamps it.

**You get every symbol, from the start of tracking, and choose which to use.**
`locked` is a guide to how reliable they are. It is up when the code, the
carrier, the symbols and the timing are all locked, and it has latency:

- **After it rises**, symbols are deemed reliable.
- **Before it rises**, some may be as well. The timing locks last, 0.4 s after
    tracking starts at 4 dB, and 0.9 s at the longest. Most symbols in between
    are good, and an early few may be a symbol out of place.
- **Just before it falls**, some may already be bad. Each lock needs a run of
    failed checks to drop, so the flag falls about 30 ms after a signal goes (3,000 symbols
    a second, 4 and 10 dB).

It says nothing of the sign. With a frame that opens with a gap, take the bits once
`polarity_known` is up as well: until then they may all be inverted, and they can turn
over once, when the receiver decides the sign. `frames()` needs neither flag.

The delays are measured at the CCSDS 415.1-B-1 point, in
[one answer from the five](../design/async-dsss-receiver.md#locked-one-answer-from-the-five).
A framed link can use every symbol and let each frame's check decide.

Tell the receiver the weakest signal to decode (`cn0_dbhz`), because `locked`
is a promise at or above it: a weaker signal can decode while `locked` reads 0.
`symbol_locked` comes up sooner, while the timing is still settling, and the
receiver's own release rule acts on it.

**Set `cn0_dbhz` to the weakest signal you want to decode.** The search, the
carrier loop and its lock are designed for it, so a signal weaker than that may
not hold. Left out, it is 4 dB of Es/N0 at your `symbol_rate`.

**`refine`** decides what a detection hands to tracking. True, the default,
refines the search's Doppler first. False hands the search's own Doppler
straight to tracking, with no refining state, which takes a search at
least 25 code periods deep: give it a `frame` whose gap is long enough (and
a `doppler_rate`) for `coherent_bins` to reach 25, or the receiver refuses to
build. The pool
takes the same flag for all its receivers. The name is a placeholder
([async-dsss-receiver](../design/async-dsss-receiver.md) §4.4).

**A false detection costs the refine's dwell.** The search declares on
noise now and then. With `refine` on, each detection has to be confirmed before
it is tracked: when the refine's estimate fails its check, the receiver refuses it at the refine's
decision, adds one to `status().refused_hits` and searches again, from the next
block boundary of the stream. What the refine listened to is not searched. You
do nothing; a count that climbs while nothing is tracked is a search looking at
noise. The check is not perfect. It can refuse a real signal, seldom at the
C/N0 you designed for and more often below it; the search then looks for it
again. And noise passes it now and then: that detection is tracked until the
receiver has gone `fade_hold_s` without a lock, 0.3 s by default. How long the dwell is, how often a false detection happens and how often
one gets through are measured in
[section 2.4 of the validation report](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md#24-false-detections-noise-alone). With
`refine=False` nothing confirms a detection: every one is tracked, until the
release rule lets go of it.

**When the signal goes, the receiver lets go and searches again.** One signal
leaves, another arrives, and `Ccsds415Receiver` finds it by itself: once the
symbols have been bad for `fade_hold_s`, 0.3 s by default, it drops what it had
and searches. You call nothing. Watch `status().locked` to see when the next
signal is good. Take its bits once `polarity_known` is up as well, or take `frames()`,
which needs neither.

- **`fade_hold_s` is how long it waits.** A shorter time finds the next signal
    sooner. A longer one rides out longer dropouts on the same signal.
- **Set it on the receiver**, at any time: `rx.fade_hold_s = 0.1`.
- **To never let go,** build an `AsyncDsssReceiver` with `fade_hold_s=0` and
    `reacquire=False`. It then stays on what it had until you call `reset()`.
- **A stretch with no data is not a loss.** The receiver stays on the signal.
- **On `AsyncDsssReceiver`** `reacquire=False` with a `fade_hold_s` above 0 stops
    the receiver in the `lost` state, where it waits for `reset()`.

**A short dropout does not lose the signal.** While both lock flags are down the
receiver keeps its place in the code and picks the signal up when it returns
within `fade_hold_s`. With that at 0, a receiver at the 415 point got all of 1,000
one-second dropouts back at the lowest C/N0 it is designed for, 4 dB Es/N0.
There is nothing to call, but two things decide whether a dropout is ridden
out:

- **Pass `carrier_freq_hz`.** The receiver then works the code rate out from
    the carrier's Doppler, and it does not matter how soon after the lock the
    fade starts. `Ccsds415Receiver` always has it. Without it the receiver has
    to learn the code rate from the signal, and a fade in the first half
    second after a lock, or after a return, often does not come back. If you
    know the carrier, give it.
- **How long it lasts, and how weak the signal is.** Fades of 1 s are what
    was measured. The place in the code gets less certain with every second.
    Longer fades, and signals below the C/N0 you designed for, were not
    measured.

The counts are in
[section 12.34 of the measurements](../design/async-dsss-receiver-measurements.md#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds)
and [section 12.3](../design/async-dsss-receiver-measurements.md#123-what-was-measured-2026-09-02-step-6-the-release).

**The search uses up to four threads**, and so does the rate search at a
hand-over. That is the default here and on
`Ccsds415Receiver`, or your online cores when there are fewer. The symbols
are the same at any count. `rx.set_threads(1)` keeps everything on the
calling thread, which is what you want with a thread a receiver;
`rx.set_threads(0)` asks for every core. A checkpoint carries the count, so
call it again after restoring on a different machine.
[`AsyncDsssPool`](#asyncdssspool-n-receivers-one-search) runs each of its
receivers on one thread and spreads them over its own workers.

**Create a receiver before the stream starts, and `reset()` it to start
over.** Creating one at the CCSDS 415.1-B-1 point takes about 50 ms, a fifth
of it a trial run of the search that keeps the first dwell as quick as the
later ones.

**If you call `seed()` yourself, accepted is not tracked.** `seed()` returns
as soon as the receiver starts refining. Watch the state after each
`steps()`: tracking means the seed was confirmed, and searching (idle, for a
pooled receiver) means it was refused and the receiver will take another.
Do not wait for a lock that a refused seed will never bring:

```python
import numpy as np
from doppler.dsss import ASYNC_DSSS_RX_STATE, AsyncDsssReceiver
from doppler.wfm import Gold

code = Gold().generate(1023)
rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
                       sample_rate=6.138e6, frame=None)
rng = np.random.default_rng(1)

rx.seed(chip_phase=512.25, doppler_hz_est=0.0, cn0_dbhz_est=48.0)
while ASYNC_DSSS_RX_STATE[rx.status().state] == "refining":
    n = rng.standard_normal((4096, 2)) @ [1, 1j]   # noise, and no signal
    rx.steps(n.astype(np.complex64))
print(ASYNC_DSSS_RX_STATE[rx.status().state], rx.status().refused_hits)
# searching 1: refused, so the receiver will take another seed
```

The carrier loop ahead of the code loop measures its error, once a code
period, over one coherent sum: the code-period window the code loop's
look-back picks, the window a data transition does not split. So a symbol
must be at least a code period, or the receiver refuses to build
([async-dsss-receiver](../design/async-dsss-receiver.md) §4.4).

### Looking inside: the telemetry and its code epoch

When a receiver does not do what you expect, record what it saw. Attach
telemetry, keep a capture, and draw it. Every stage reports: the search, the
refine, the loops, the locks and the symbols.

```python
import numpy as np

from doppler.dsss import Ccsds415Receiver
from doppler.source import AWGN
from doppler.telemetry import MemoryCapture, Telemetry
from doppler.wfm import Gold, SampleClock

code = Gold().generate(1023)
rx = Ccsds415Receiver(code, carrier_freq_hz=2.2e9)
tlm = Telemetry()
rx.set_telemetry(tlm, "rx")
noise = AWGN(1, 1.0)
push = 4096
with MemoryCapture(tlm, push, SampleClock(11e6)) as cap:  # your input rate
    for k in range(20):
        tlm.set_now(k * push)  # the number of this push's first sample
        rx.steps(noise.generate(push))
records = cap.records()
ids = tlm.probe_names
epochs = records["value"][records["probe"] == ids["rx.epoch.n"]]
assert epochs[0] == 1.0 and epochs[-1] == len(epochs)
```

**Every record is on its input sample.** A record's `n` is the sample on which
what it reports happened, so records of different stages line up by it. The
size of your pushes does not matter, and the place does not drift, however long
the receiver runs. A symbol's sample is where the receiver finished it, on the grid
of its partial sums, each a code period divided by `rx.segments` long. It was sent
earlier, by the filters' delay, so do not read one symbol's record as its transmit
time to a sample.

**Or use the code epoch as the axis.** `rx.epoch.n` numbers the code periods from
when you attached, each on the sample that closed it.

**What went wrong shows in one probe or two.** All are free until you attach:

| look at                          | and it shows                                                      |
| -------------------------------- | ----------------------------------------------------------------- |
| `rx.cn0`                         | how strong the despread signal is now, through a fade and a coast |
| `rx.code.early`, `rx.code.late`  | an echo: both above 0.54, where a clean signal has them           |
| `rx.despread.i`, `rx.despread.q` | a phase jump, a carrier left over, code without data              |
| `rx.coast`, `rx.hold`            | when the loops coast, and when the hold point moves               |
| `rx.polarity_known`              | when the sign of the bits is known, and each loss that ends it    |

**Does the code move with the carrier?** Motion shifts both by the same share,
so the two loops can be held against each other. `rx.code.nco` is the code's rate
over its nominal one, and `rx.car.freq` is in cycles a sample. Here the signal is
5 ppm fast:

```python
import numpy as np

from doppler.dsss import AsyncDsssReceiver
from doppler.impairment import DopplerChannel
from doppler.source import AWGN
from doppler.telemetry import MemoryCapture, Telemetry
from doppler.wfm import PN, Gold, Synth

fs, fc = 6.138e6, 2.2e9
code = Gold().generate(1023)
sent = Synth(
    type="dsss",
    fs=fs,
    sps=2,
    data_code=code.tobytes(),
    symbol_rate=2700.0,
    data=PN(length=15).generate(2000).tobytes(),
).steps(4_000_000)
heard = DopplerChannel(fs=fs, carrier_hz=fc, doppler_ppm=5.0).execute(sent)
heard = heard + AWGN(seed=2, amplitude=1.0).generate(len(heard))

rx = AsyncDsssReceiver(
    code,
    chip_rate=fs / 2,
    symbol_rate=2700.0,
    sample_rate=fs,
    doppler_uncertainty=12_000.0,
    carrier_freq_hz=fc,
    frame=None,
)
tlm = Telemetry()
rx.set_telemetry(tlm, "rx")
with MemoryCapture(tlm, 10_000, None) as cap:
    for i in range(0, len(heard), 10_000):
        rx.steps(heard[i : i + 10_000])
got = cap.read_dict()
code_ppm = (got["rx.code.nco"][-500:].mean() - 1) * 1e6
carrier_ppm = got["rx.car.freq"][-500:].mean() * fs / fc * 1e6
assert abs(carrier_ppm - 5.0) < 0.1
assert abs(code_ppm - carrier_ppm) < 0.5
```

If they differ and stay so, one of the two is not on the signal: a carrier locked
on a wrong line, a code loop on an echo, or the wrong `carrier_freq_hz`.

To see it all, write a file with `Capture` instead of `MemoryCapture` and draw
it with the repository's `scripts/plot_capture.py --epoch`. The commands are on
the [lifecycle example](../gallery/async-dsss-receiver-lifecycle.md), which
reads the probes in the order that finds a fault. A signal's whole life with
every probe drawn is in the
[measurements](../design/async-dsss-receiver-measurements.md#1235-what-was-measured-2026-12-24-a-signals-life-on-the-code-epoch).

### A carrier that keeps moving: `doppler_rate` and `precompensated`

A satellite that passes overhead sweeps its Doppler the whole time. Give
`AsyncDsssReceiver` the fastest it can move as `doppler_rate`, in Hz a second.
The search then stops integrating before the carrier has left its bin, the
hand-over measures the rate where the carrier loop needs it to start, and the
loop follows a steady rate with no lag. At the default of 0 the receiver
expects a carrier that stands still.

`Ccsds415Receiver` asks one question instead: does the transmitter take the
pass's Doppler out? By default it does, and at most 1,500 Hz moving 11 Hz a
second is left. If nobody corrects the link, say so:

```python
from doppler.dsss import Ccsds415Receiver
from doppler.wfm import Gold

code = Gold().generate(1023)
rx = Ccsds415Receiver(code, carrier_freq_hz=2.2e9, precompensated=False)
```

That receiver searches the whole Doppler of a pass from 350 km up: 25.51 ppm
of the carrier, moving 0.607 ppm of it a second. No oscillator error is in
those numbers. If either end has one worth counting, build an
`AsyncDsssReceiver` and add it to `doppler_uncertainty`.

Without `refine` there is nothing to measure the rate with, and the loop holds
only a slow one. The receivers of a pool are the same: at the 415.1-B-1 floor
they hold 67 Hz/s at 2.2 GHz and 62 at 2.8 GHz. With `refine=False` it is half
that, since the search alone starts the loop further off. Both refuse a steeper
`doppler_rate`, and the error says how much they can hold.

### Inverted bits: resolving the half turn with `configure_reference`

A BPSK carrier loop can lock half a turn out, and nothing in the loop can
tell: the constellation looks the same and every bit is inverted. The
receiver can resolve it when each frame opens with a **code-only window**, a
known run of symbols that carry data bit 0. A `frame` that opens with such a
gap says how many, and there is nothing more to set. With no `frame`,
`configure_reference(window_len)` says it. The receiver then finds that run in its own output, reads its
sign, and multiplies what follows by it:

- `polarity_known` is 0 until the first window after the symbol lock came up,
    and 0 again when that lock is lost, since the signal can come back half a
    turn round. While it is 0 the symbols go on coming with the last sign, so
    they may be inverted. They are not revised later.
- `polarity` is the sign applied: +1, or -1 for an inverted lock.

The probe `rx.polarity_known` says on which input sample it rose.

It is on wherever the `frame` has a gap long enough, in the receiver and in
the pool, and off with `frame=None`. The pool shows it as
`status(i).polarity_known`. Here the same signal arrives half a turn round,
with the reference on and off:

```python
import numpy as np
from doppler.ccsds import ccsds415_point
from doppler.dsss import Ccsds415Receiver
from doppler.mpsk import mpsk_demap
from doppler.wfm import Ccsds415Frame, FrameReader, Gold, Synth

point = ccsds415_point()
code, frame = Gold().generate(point.code_len), Ccsds415Frame(2)
fs = 2 * point.chip_rate

# Five frames of 16 bits. The minus sign is the half turn.
data = np.random.default_rng().integers(0, 2, 5 * 16, np.uint8)
n = int(5 * frame.nbits / point.symbol_rate * fs)
x = -Synth(type="dsss", fs=fs, sps=2, symbol_rate=point.symbol_rate,
           data_code=code, frame=frame, data=data).steps(n)

for window in (point.code_only_sym, 0):             # on, then off
    rx = Ccsds415Receiver(code, sample_rate=fs)
    rx.configure_reference(window_len=window)
    reader = FrameReader(frame)
    reader.push(mpsk_demap(rx.steps(x), m=2))
    last = reader.frames()[-1]
    print(window, rx.polarity_known, rx.polarity, last["inverted"])
    assert last["inverted"] == (window == 0)
```

```text
275 1 -1 0
0 0 1 1
```

With the reference on, the symbols come the right way up; without it, the reader
finds the last frame complemented. `FrameReader` reads a frame either way up and
turns its data round, and so does the reader inside the receiver, so `frames()`
is right in both cases. The reference is for those who use the symbols
themselves.

The receiver knows only that a window is a long run of equal decisions. It
searches the last 126 symbols, or the window if that is shorter, so a payload
that sends that many ones in a row is read as a window and inverts the output
until the next one. Scramble the payload if it can hold such a run. A window
of 43 symbols or more is always accepted; one too short to tell from data
raises `ValueError`.

### `refine_max_error_db`: how finely the refine cuts a code period

While it refines the Doppler, the receiver sums each code period in several
parts, because a data transition can fall anywhere in it. The part that holds
the transition is lost. `refine_max_error_db` is the most correlation power
you accept losing that way, 0.5 dB by default, which takes ten parts. A
smaller value takes more parts, and the hand-over estimate can cost more.

That estimate runs inside one `steps()` call, so a design whose estimate
would take more than `DP_ASYNC_DSSS_RX_FINE_MAX_POINTS` transform points is
refused when the receiver is built, rather than stalling it later:

```python
from doppler.dsss import AsyncDsssReceiver

point = dict(chip_rate=3.2e6, symbol_rate=3000.0, sample_rate=10e6,
             cn0_dbhz=38.77, doppler_uncertainty=1500.0, doppler_rate=11.0)
try:
    AsyncDsssReceiver(code, refine_max_error_db=0.02, **point, frame=None)
    raise AssertionError("0.02 dB was accepted")
except ValueError as e:
    print(e)    # names a value that is accepted
AsyncDsssReceiver(code, refine_max_error_db=0.5, **point, frame=None)    # accepted
```

Use the value the message names, or raise `cn0_dbhz` where it says so. The cost does not fall smoothly: the estimate
groups the parts evenly, so a count with few divisors costs most, and a larger
tolerance can be refused where a smaller one was accepted.

A search over a wide Doppler range shows the steps:

```python
wide = dict(chip_rate=5e6, symbol_rate=3000.0, sample_rate=10e6,
            cn0_dbhz=40.0, doppler_uncertainty=60e3, doppler_rate=500.0)


def accepted(max_error_db):
    try:
        AsyncDsssReceiver(code, refine_max_error_db=max_error_db, **wide,
                          frame=None)
    except ValueError:
        return False
    return True


steps = {db: accepted(db) for db in (0.15, 0.2, 0.25)}
print(steps)    # {0.15: True, 0.2: False, 0.25: True}
assert steps == {0.15: True, 0.2: False, 0.25: True}
```

`AsyncDsssPool` takes the same option for all its receivers.

### At the CCSDS 415.1-B-1 point: `Ccsds415Receiver` and `Ccsds415Pool`

The receiver and the pool at the specification point the receiver is
designed for take only the mission's code (1,023 chips), the carrier, and
your capture's `sample_rate` when it is not 11 MSa/s.
Every other number is the point's, stated once in
`doppler/ccsds/ccsds_415.h`: 3,000 symbols a second
(`DP_CCSDS_415_SYM_TEST`, the rate it is tested at), a
+/-1,500 Hz search, a Doppler rate of R_env (11 Hz/s), the code-only
opening of each frame as the search's gap, and a carrier lock designed at
the Es/N0 4 dB floor. The chip rate follows the carrier. A code of any other length is refused,
and so is a carrier whose chip rate passes `sample_rate`.

**What to expect of the bits.** From when every lock flag is up and the
polarity is declared (this receiver is built with
[its reference on](#inverted-bits-resolving-the-half-turn-with-configure_reference)),
and until a slip, the bit error rate of the data symbols is within 1 dB of
the BPSK bound: at 99% confidence at each of Es/N0 4, 5, 6 and 7 dB, at 2.2
and 2.8 GHz, with the carrier moving at R_env, in an 11 or 12 MSa/s
capture. At another rate it is not measured. So at the 4 dB floor, in such a
capture, expect no more errors in your data than ideal BPSK makes at 3 dB. The
code-only symbols that open a frame do better, and are not in the figure. That says nothing about how soon the receiver locks. The
measurement is in its
[validation report](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md).

```python
import numpy as np
from doppler.dsss import Ccsds415Pool, Ccsds415Receiver
from doppler.wfm import Gold

code = Gold().generate(1023)
rx = Ccsds415Receiver(code, carrier_freq_hz=2.8e9)
pool = Ccsds415Pool(code, n_receivers=4, carrier_freq_hz=2.8e9)

# A capture at another rate says so.
rx_12 = Ccsds415Receiver(code, carrier_freq_hz=2.8e9, sample_rate=12e6)
```

**Both are designed for the weakest signal to decode**, 4 dB Es/N0 at this point.

**They ask only for what varies on this link:** the code, the carrier, the capture's rate,
the symbol rate, for the receiver whether the transmitter is pre-compensated, and for the pool
how many receivers and threads. The rest is filled in: the hold time of 0.3 s, the refine stage
on, and the 415 frame. For another frame, or any other setting, build an
`AsyncDsssReceiver` or an `AsyncDsssPool`: given only the code, it is the same receiver, and it
takes them all.

**The defaults are what is certified.** Any other value works, but nobody has certified it:

| setting           | certified at                             |
| ----------------- | ---------------------------------------- |
| `carrier_freq_hz` | 2.2 and 2.8 GHz                          |
| `sample_rate`     | 11 MSa/s; the error rate at 12 MSa/s too |
| `precompensated`  | both: set it to match the transmitter    |
| `fade_hold_s`     | 0.3 s; set it on the receiver            |

The `configure_..._raw` methods are outside it. What was run, how often, and what each run has to
show is in [the certification's table](../design/async-dsss-receiver.md#415-the-certification-of-the-two-links).

The pool is an example: it tests how robust the 415 standard is with several satellites
in view, using readily accessible, public-domain information, and models no particular
mission. Its receivers behave as `Ccsds415Receiver` does. Each has the reference on, so
read its bits once `status(i).locked` and `status(i).polarity_known` are both 1. And
each lets go when its symbols have been bad for `fade_hold_s`, 0.3 s by default. It
is then free for the next signal the pool's search finds. The
[pool demo](../gallery/async-dsss-pool-demo.md) shows both.

On rare occasions, when two emitters cross, a receiver can stay on the wrong carrier with
`symbol_locked` up and `carrier_locked` and `locked` down: see
[the known limit](../design/async-dsss-receiver.md#10-the-release-the-lock-flags-decide-gone).

Each is the full class with the point's numbers, byte for byte:
`src/doppler/examples/ccsds415_receiver.py` shows it and checks it.

**To send frames to it, and read them back,** describe one period with
`Ccsds415Frame`: the code-only gap, the acquisition and start sequences, and
a transfer frame of `data_octets` octets. A continuous DSSS source takes it as
its `frame=` and sends period after period, each with the next octets of its
`data=`. The receiver finds the frames in what it tracks, checks them and hands
you their data:

```python
from doppler.ccsds import ccsds415_chip_rate
from doppler.wfm import Ccsds415Frame, Synth

fs = 2 * ccsds415_chip_rate(2.2e9)
data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
           data_code=code, frame=Ccsds415Frame(2), data=data)

rx = Ccsds415Receiver(code, sample_rate=fs)
rx.steps(tx.steps(int(0.9 * fs)))       # the first frame passes unseen
for i in range(len(rx.frames())):
    print(np.packbits(rx.frame_data(i)).tobytes())
print(rx.good_frames, "good,", rx.bad_frames, "bad")
```

```text
b'CD'
b'EF'
b'GH'
3 good, 0 bad
```

What each row says, the same calls on the pool, and what the counts leave out
are in [Reading frames](reading-frames.md#frames-straight-from-a-receiver).

`src/doppler/examples/ccsds415_frames.py` sends six frames in noise and reads
back the four that arrive whole after the receiver has locked.

To build a signal at the point, or to size something else for it, read the
numbers rather than typing them.
[`ccsds415_point()`][doppler.ccsds.ccsds415_point] returns them at a carrier
and a capture rate as one record:

```python
from doppler.ccsds import ccsds415_point

p = ccsds415_point(2.8e9)
print(f"{p.chip_rate / 1e6:.4f} Mcps, {p.samples_per_chip:.3f} samples a chip")
print(f"{p.code_only_sym} of a frame's {p.frame_sym} symbols are code alone")
```

```text
4.0913 Mcps, 2.689 samples a chip
275 of a frame's 1000 symbols are code alone
```

## `AsyncDsssPool` — N receivers, one search

`AsyncDsssPool` runs N `AsyncDsssReceiver`s on one stream under a controller
that owns the one search (design
[async-dsss-receiver](../design/async-dsss-receiver.md) §5, §8). A pooled
receiver has no search of its own: it is idle until the controller seeds
it. `push()` cuts the stream into code periods; in each, the search runs
while any receiver is idle, then every receiver steps, in parallel when two
or more hold a signal. At each code period the controller releases the
lost, resets the later of two receivers on one code phase, seeds the idle
receivers from the search's picks, and gives the search the phases already
held, so N receivers hold N different signals. A receiver whose refine
declines its seed is idle again by itself, and that phase is seeded again
only if a later dwell finds it. The result depends neither
on how the stream is blocked nor on the thread count.

`status(i)` is receiver `i`'s record, the same fields as `ReceiverStatus`.

**A second receiver on a strong signal stays until that signal ends.** A
receiver can settle on a sidelobe of a strong signal's code, on the same
carrier: a ghost. The pool cannot tell it from a weak signal beside a strong
one, so it keeps it while it has symbol lock, and frees it `fade_hold_s` after the
strong signal goes. Seeded by hand on a sidelobe, a receiver was held in nearly every run;
left to its own search, a pool took one in 0 of 120
([section 8.2 of the design](../design/async-dsss-receiver.md#82-the-near-far-limit-declared)).
If you expect one signal far stronger than the rest, give the pool a receiver
to spare, and leave its `fade_hold_s` above 0: at 0 a receiver is never freed. A rule
that finds these ghosts is
[#3263](https://github.com/doppler-dsp/doppler/issues/3263).

**A satellite near the link's floor can take some seconds to be held.** Several strong
signals at nearly the same Doppler can together hide it, and the search takes it once they
have drifted apart. This is how long a pool of ten took, over the satellites of the
[Starlink scene](../design/pool-constellation-scene.md) as the 415 links see them:

<!-- pool-wait:held:start -->

| Es/N0       | held within 1 s                    | held within 5 s                      | held within 20 s                 |
| ----------- | ---------------------------------- | ------------------------------------ | -------------------------------- |
| 4 to 4.5 dB | 82.3% (77.5 to 86.2), 390 of 474   | 97.7% (95.3 to 98.9), 385 of 394     | 100% (96.8 to 100), 220 of 220   |
| 4.5 to 5 dB | 91.9% (88.3 to 94.5), 340 of 370   | 99.7% (98.5 to 99.95), 366 of 367    | 100% (97.3 to 100), 249 of 249   |
| 5 dB and up | 99.5% (99.2 to 99.7), 3159 of 3175 | 99.97% (99.8 to 99.99), 3174 of 3175 | 100% (99.8 to 100), 3169 of 3169 |
| all         | 96.8% (95.9 to 97.4), 3889 of 4019 | 99.7% (99.5 to 99.9), 3925 of 3936   | 100% (99.8 to 100), 3638 of 3638 |

300 moments drawn over 100 days, each played 30 s at 2.2 and 2.8 GHz from a pool that holds nothing: 4512 satellites, each counted once a carrier. A column has only those up that long. Left out: 18 past the 1500 Hz the search covers; 275 within 1.5 chips of another in code phase; 181 waiting while every receiver was on another. Of those left out as close and up 20 s, 22 of 257 were not held within 20 s. In brackets, the 95% interval, by moment. `make pool-wait-count`, the library as of `a57376256`.

<!-- pool-wait:held:end -->

So expect a satellite within a second, and allow a weak one some seconds. None in the table
needed more than 20, but a satellite within 1.5 chips of another in code phase can: 22 of 257
did, and 14 of those were never held while up. The scene is an example from public
orbits, not a model of a mission.
`make pool-wait-check` holds a short form of this count. It runs nightly and by hand, not on a
pull request.

<a id="live-values"></a>

## Show a running receiver to another program

For a screen in the program's own terminal, see
[A Screen for a Receiver Program](console.md). It uses the same calls.

A C program can show what its receivers are doing while they run: lock, C/N0,
Doppler, code phase, and the frames with their fields. Any other program on the
machine reads that from a small file. After each push, one call keeps a
receiver's values right and one sends them if it is time to, five times a
second:

<!-- docs-snippet: skip=a part of native/examples/live_view_demo.c, which make test-examples-c builds and runs whole -->

```c
--8<-- "native/examples/live_view_demo.c:publish"
```

For a pool, call `dp_async_dsss_pool_live()` in the same place. It sets the same
values for each receiver, as `rx.0`, `rx.1` and so on. Values of your own go in
with `dp_live_set()` and `dp_live_set_text()`.

The other program asks for the latest message whenever it likes:

<!-- docs-snippet: skip=a part of native/examples/live_view_demo.c, which make test-examples-c builds and runs whole -->

```c
--8<-- "native/examples/live_view_demo.c:read"
```

The message is one JSON object. Shortened, it looks like this:

```json
{"form": 1, "version": "…", "carrier": 2.2, "lock": "yes", "since": 1.73, "cn0": 50.1, "doppler": 399.9, "code_phase": 1022.99, "passed": 11, "failed": 0, "frame": {"start": 60304, "data": 45056, "octets": 9}, "elapsed": 2.0}
```

- **A value there is none of is `null`**, such as the Doppler of a receiver that
    still searches.
- **The file is made for you**, in your own runtime directory, and its name is
    what you give to `dp_live_create()`. `NULL` is the default file. Two programs
    that run at once need two names. The second to take one says so, and goes on
    without a file.
- **The end of the input.** The frame counts and the last frame are right in the
    last message in any case. `dp_live_make_due()` makes the lock and the other
    states right there too. Without it they can be 0.2 s old.
- **The file takes 1 MiB**, all of it from the start. On a full disk the program
    says so and goes on without a file. If you give a path of your own, don't
    put it on btrfs or ZFS: if such a disk fills up while the program runs, the
    next message can end the program. Keep the default there, which on Linux is
    in memory.
- **The receiver never waits for a reader.** For one receiver, setting and
    sending took 0.2 to 1.4 % of a push. The exception was 3.1 %, for pushes of
    one code period (3,501 samples) on a machine with a slow clock. For a pool of
    ten it was 1.0 to 2.7 %, and up to 3.6 % on a Windows machine that was in use.
    [The measurements](../design/live-view.md#measured) have the details.
- **Python has no such call yet.** For one number, the newest C/N0 is
    `cn0_dbhz_now` on `AsyncDsssReceiver` and `Ccsds415Receiver`.

The whole program is `native/examples/live_view_demo.c`, in the source tree. For every internal
step of a loop, recorded without a gap, use [telemetry](telemetry.md).

## From a window to a frame

Older versions took the length of the code-only window, `code_only_s`, and
had other defaults. What to write now:

| before                                        | now                                                        |
| --------------------------------------------- | ---------------------------------------------------------- |
| `code_only_s=275 / 3000`                      | left out: the 415 frame's gap is the window; else `frame=` |
| `configure_reference(275)` after the create   | nothing: the frame's gap does it                           |
| `chip_rate=` 1 MHz, `sample_rate=` 2 MHz      | left out: the CCSDS 415 chip rate, 11 MSa/s                |
| `cn0_dbhz=55`                                 | left out: 4 dB of Es/N0 at your `symbol_rate`              |
| `symbol_rate=1000`, `doppler_uncertainty=100` | defaults 3,000 and 1,500                                   |
| `carrier_freq_hz=0`, `doppler_rate=0`         | defaults 2.2 GHz and 11 Hz/s; give 0 for a baseband scene  |
| `fade_hold_s=0`, `reacquire=False`            | defaults 0.3 s and True: it lets go and searches again     |
| `AsyncDsssPool`: `fade_hold_s=2.0`            | default 0.3 s                                              |
| C: `double code_only_s`                       | `const dp_wfm_frame_desc_t *frame`, NULL for none          |
| C: the last argument                          | `max_errors`, `target_errors`, `conf` more: -1, 0, 0       |
| C: `dp_ccsds_415_cn0 (es)`, `_point (fc, fs)` | `symbol_rate` last                                         |
| C: `DP_CCSDS_415_RX_FC_MIN`                   | `DP_CCSDS_415_RX_FC_MIN (symbol_rate)`                     |

An old call without `code_only_s` still runs, but what it leaves out now
describes a weak link that moves, so a strong signal can lock later than
before. Name your own link's
numbers. This line has all the old defaults (for `AsyncDsssPool`,
`fade_hold_s=2.0`):

```python
from doppler.dsss import AsyncDsssReceiver
from doppler.wfm import PN

code = PN(length=9).generate(511)
rx = AsyncDsssReceiver(
    code, chip_rate=1e6, sample_rate=2e6, symbol_rate=1000, cn0_dbhz=55,
    doppler_uncertainty=100, carrier_freq_hz=0, doppler_rate=0, frame=None,
    fade_hold_s=0, reacquire=False,
)
assert rx.cn0_dbhz == 55 and rx.sample_rate == 2e6
```

`Ccsds415Receiver` and `Ccsds415Pool` ask only for what varies on their link. What they no
longer take they fill in:

| before                                        | now                                                              |
| --------------------------------------------- | ---------------------------------------------------------------- |
| `Ccsds415Receiver(code, fade_hold_s=0.1)`     | `rx = Ccsds415Receiver(code)`, then `rx.fade_hold_s = 0.1`       |
| `fade_hold_s=0`                               | `AsyncDsssReceiver(code, fade_hold_s=0, reacquire=False)`        |
| `refine=False`                                | `AsyncDsssReceiver(code, refine=False)`, or `AsyncDsssPool`      |
| arguments by position after the carrier       | name them: `sample_rate` and `symbol_rate` come next             |
| C: `dp_ccsds_415_rx()`                        | `sample_rate`, `symbol_rate`, `precompensated` after the carrier |
| C: `dp_async_dsss_receiver_create_ccsds415()` | the same                                                         |
| C: `dp_async_dsss_pool_create_ccsds415()`     | `sample_rate`, `symbol_rate`, `threads` after the carrier        |

Every number given at the create reads back as a property, and `fade_hold_s`
can be set while the receiver runs.

## `Acquirer` — a coarse-Doppler bank of burst searches

`Acquirer` covers a Doppler uncertainty wider than one burst search's native
span with a bank of `CoarseChannel` searches, each mixed to its own center;
each hit is a `Detection` in absolute coordinates.
The `coarse_doppler_bank_demo.py` example
finds a burst outside the center channel.

## `ASYNC_DSSS_RX_STATE` — naming a receiver's state

`ReceiverStatus.state` and `PoolReceiverStatus.state` are the C
`dp_async_dsss_rx_state_t` value (`DP_ASYNC_DSSS_RX_SEARCHING` .. `_LOST`), an `int`. `ASYNC_DSSS_RX_STATE` maps each
value to its name, so a log line can say where the receiver is without a
copy of the enum:

```pycon
>>> from doppler.dsss import ASYNC_DSSS_RX_STATE
>>> ASYNC_DSSS_RX_STATE
{0: 'searching', 1: 'refining', 2: 'tracking', 3: 'idle', 4: 'lost'}

```

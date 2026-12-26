---
description: "integrated carrier + timing + bit recovery."
---

# M-PSK Receiver — Pull-in, Lock, and BER

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/mpsk-receiver/">Read it on the documentation site</a>.
</p>

![MpskReceiver constellation pull-in, carrier acquisition, and BER](../assets/mpsk_receiver_demo.png)

[`track.MpskReceiver`][doppler.track.MpskReceiver] is a complete M-PSK modem, and it
owns no filter, no NCO and no interpolator of its own. It is a **matched
down-converter with two loops closed around its two control ports**: a
[`MatchedDDC`](ddc-fn.md) mixes, decimates and matched-filters in the dot
products it was already doing, a carrier loop steers its LO (`freq_ctrl`), and
[RateSync](ratesync.md)'s own timing loop steers its terminal accumulator
(`rate_ctrl`). The terminal polyphase stage's **bank is the matched filter**
(integrate-and-dump by default, or root-raised-cosine for band-limited links) and
the **arm it selects is the fractional symbol-timing delay**. Carrier recovery
follows the project rule, now structurally rather than by convention:
**predetection de-rotation** in the LO at the front of the chain, and
**postdetection discrimination** on the matched-filtered symbols at the end of
it. See the [design note](../design/mpsk.md).

Because the front end plans its own cascade, `sps` is a **double** and an
irrational samples-per-symbol — a free-running ADC clock against the symbol clock
— is no harder than an integer one. The matched filter costs ~34 taps/arm at
`sps = 8` and at `sps = 256` alike, against the ~4225 taps/arm a single-stage
design would need at the top of that range.

[`track.MpskReceiverR`][doppler.track.MpskReceiverR] is the **real-input face**: same
loops, same demapper — literally the same implementation — with a
`MatchedDdcr` front end so it takes a real IF (`f32`) instead of complex
baseband. It is a view over the same core, not a second type: `steps()` takes a
different dtype, which used to force a separate class and no longer does
(just-makeit#1012 lets a view bind its own C symbol under the parent's Python
name).

**Left — Constellation pull-in.** A QPSK signal with a `0.0015` cycles/sample
carrier offset, with the loop seeded at zero. During acquisition (red) the
de-rotated symbols sweep a ring — the residual carrier is still rotating them;
once the non-data-aided loop pulls the LO onto the offset, the symbols (blue)
collapse onto the four QPSK clusters. **No data aiding** is required to acquire —
that is what the M-th-power discriminator buys. Note that the old engine needed no
*symbol timing* either; the rebuilt one does, because its discriminator runs on
the on-time strobe.

**Middle — Carrier acquisition + lock.** The tracked frequency (green) snaps from
zero onto the true offset (black dashed) within tens of symbols, and the lock
metric (purple) rises and holds. The metric is `Re(z^M)` on the de-rotated
symbols, normalised so that **it reads ≈ 1.0 at lock for every M** (measured
1.00 / 1.02 / 1.05) — one threshold means one thing at every order, and
`lock_thresh` is a plain fraction of what a locked constellation reads. It is
an **indicator**: nothing in the receiver reads it, so a wrong reading costs a
caller their measurement window and costs the demodulator nothing.

**Right — BER vs Es/N0.** Bit error rate against the coherent M-PSK bound, on
the M-th-power NDA discriminator throughout, with 99 % intervals; a triangle is
the most the rate can be where no error was seen. BPSK and QPSK track the bound.
**8PSK shows a threshold**: the 8th-power discriminator's phase noise is large at
low SNR. At 4 and 6 dB the loop slips from one of its eight phases to another, and
the rate goes towards chance; at 8 dB it is above the bound, and from 10 dB on it. This is the fundamental
cost of non-data-aided 8PSK acquisition; a known preamble or external frequency
aid removes the threshold.

## One discriminator, from the first strobe

The M-th-power NDA error steers the LO for the whole record. Nothing gates it:
the discriminator runs before any detector has declared, and `lock` / `locked`
are readouts rather than inputs.

There was an opt-in `acq_to_track` switch here until
[#877](https://github.com/doppler-dsp/doppler/issues/877), handing the shared
LO to a lower-jitter decision-directed error once the loop had locked — on the
reasoning that 8PSK's ±π/8 decision margin needs it. Measured before deleting
it, on the same record with the flag on and off: it moved ~99% of the recovered
symbols by up to 0.37, and changed the symbol error rate by a mean factor of
**0.9999** (t = 0.28) across the ten cells where it engaged. At the 8PSK anchor
in `mpsk_receiver_ber.c` it was worth **0.09 dB** against a settling window it
more than doubled. A branch that changes everything and improves nothing is a
divergence source, so it is gone.

```python
--8<-- "src/doppler/examples/mpsk_receiver_demo.py:receiver"
```

## Diagnosing a level problem — read `agc_gain_db`, never `lock`

The receiver publishes two health readouts with **disjoint blind spots**, and
the one most callers reach for first is blind to the level.

`agc_gain_db` is absolute. The front end's AGC applies the exact reciprocal of
the input level, so each 4× step in amplitude moves the reading by exactly
`20·log10(4) = 12.04 dB` — measured 12.04 and 12.04 across a 16× span, and
constant to under 0.01 dB across 32× in the
[validation report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/track/tests/validation/mpsk_receiver/results.md)'s
§2.9. So a reading far from 0 dB means what it says: *the input is this far from
the level the cascade was built for.*

`lock` cannot see a level error **at all**. It is the M-th-power carrier
statistic, and `dp_carrier_nda_disc` divides out its own `|z|^M`, so it is
invariant to amplitude by construction — 0.946 / 0.955 / 0.979 across the same
16× span below, which the example asserts stays within 0.05. That invariance is a feature of the carrier loop (it needs no
AGC in front of it) and a trap for a caller using `lock` as a general health
metric.

```python
--8<-- "src/doppler/examples/mpsk_receiver_demo.py:level"
```

The sweep above measures no error rate at each level, so it makes no claim
about one; what it pins is the pair of readouts — `agc_gain_db` tracks the
level exactly while `lock` stays put. **To find a level problem, read the
level readout.**

## Resolving the M-fold ambiguity — differential bits

The carrier loop locks to one of `m` phases, so the absolute constellation
orientation is ambiguous. `bits(..., differential=1)` decodes each symbol from
the phase **difference** between consecutive symbols, which is invariant to an
unknown constant carrier phase:

```python
import numpy as np
from doppler.track import MpskReceiver
from doppler.wfm import Composer, Segment

# 8PSK via wfmgen's `symbols` source: it takes any constellation stream, which
# is how a modulation the built-in types do not name is still one declaration.
# `level` is dBFS, so the old `* 0.5` amplitude is -6.02 dB.
idx = (np.arange(2000) * 3) % 8      # gcd(3, 8) = 1, so all 8 phases appear
syms = np.exp(2j * np.pi * idx / 8).astype(np.complex64)
iq = Composer([Segment(
    type="symbols", symbols=syms, sps=8, fs=1.0,
    level=-6.0206, num_samples=2000 * 8,
)]).compose()

rx = MpskReceiver(m=8, sps=8, differential=1)
bits = rx.bits(iq)           # rotation-invariant; survives any fixed phase slip
assert len(bits) % 3 == 0                            # log2(8) = 3 bits/symbol
# The cascade eats the first couple of symbols as group delay -- how many
# depends on m_out, so bound it rather than pinning it.
assert 3 * (len(iq) // 8 - 4) <= len(bits) <= 3 * (len(iq) // 8)
```

## A real IF instead of complex baseband

`MpskReceiverR` takes `float32` samples of a real bandpass signal and tunes it
down itself. Its one extra constraint is `sps > 2·m_out`: the cascade behind the
R2C halfband runs at twice the overall rate.

```python
import numpy as np
from doppler.track import MpskReceiverR
from doppler.wfm import Composer, Segment

m, sps, fc = 4, 24.0, 0.10          # QPSK, real IF at 0.10 cycles/sample
# wfmgen carries the QPSK, the IF offset and the level; `.real` is the only
# step left, because taking the real part IS what makes it a real IF.
rf = Composer([Segment(
    type="qpsk", sps=int(sps), fs=1.0, freq=fc,
    level=-6.0206, num_samples=4000 * int(sps), seed=3,
)]).compose().real

rx = MpskReceiverR(m=m, sps=sps, m_out=4, init_norm_freq=fc, bn_carrier=0.002)
out = rx.steps(rf)

print(f"{len(out)} symbols, lock {rx.lock:.2f}")
assert len(out) > 3000            # ~ one symbol per sps input samples
assert rx.lock > 0.4              # normalised: ~1.0 at lock, every M
```

Read `rx.lock`'s **sign** as well as its magnitude: a steady negative lock is the
signature of an inverted carrier error, not a weak one. The magnitude means the
same thing at every M — see how its threshold is derived below.

### Where `lock_thresh` comes from — a Pfa, not a guess

The lock statistic is `Re((z/|z|)^M)`: the M-th power of a **limited** sample,
smoothed by an EMA. The phase error is limited the same way,
`Im((z/|z|)^M)`, so the discriminator divides out its own amplitude law and
needs no AGC of its own ([the design](../design/mpsk.md), §3.2). Limiting the
*lock* signal is what makes it a detector you can put a number on, because
under H0 (no carrier) the phase is uniform and so

```text
Var[Re(e^{jMtheta})] = 1/2   for EVERY M
```

One threshold is therefore one false-alarm probability at every constellation
order. The whole chain is derived, none of it picked:

| quantity  | value  | from                                              |
| --------- | ------ | ------------------------------------------------- |
| `α` (EMA) | 0.05   | `det_ema_alpha(0.0, 15.9)` → `N_eff = 39` looks   |
| `σ_H0`    | 0.1132 | `sqrt(½·α/(2−α))`, analytic — measured **0.1132** |
| `0.5`     | 4.42 σ | per-look Pfa = `Q(4.42)` = **5.0e-6**             |

Measured on noise only, 200 trials × 4000 symbols at each order, against
that analytic `σ_H0`, by `python -m doppler.examples.mpsk_lock_noise_demo`,
which asserts the mean and the spread:

| M    | noise mean | noise σ    | max seen | trials over `lock_thresh` |
| ---- | ---------- | ---------- | -------- | ------------------------- |
| BPSK | +0.001     | **0.1137** | +0.512   | 1 / 200                   |
| QPSK | +0.000     | **0.1131** | +0.497   | 0 / 200                   |
| 8PSK | −0.000     | **0.1132** | +0.523   | 2 / 200                   |

A single look over the threshold is expected: the 200 trials hold 760,000
looks at a per-look Pfa of 5e-6. What the verify count buys is that the
**flag** does not follow one look. Over 100 noise-only runs of 20,000
symbols each, `locked` went high **0/100 times at every order**, with peak
lock 0.481 / 0.503 / 0.512 against the 0.4999 threshold.

> [!NOTE]
> **What the limiter bought.**
>
> Without it the statistic is unbounded and its H0 variance depends on M, so the
> *same* `lock_thresh = 0.5` was 4.4 σ at BPSK, 0.9 σ at QPSK and 0.02 σ at 8PSK
> — one number meaning three different Pfas, one of them meaningless.
> Detectability `d' = (μ_H1 − μ_H0)/σ_H0` at Es/N0 = 10 / 20 dB, raw → limited,
> a dated record: first published on 2026-07-27 in c607a3ec5, when the
> receiver was rebuilt on the polyphase cascade; the run behind it is not
> in the repository. The raw statistic no longer exists, so
> the comparison cannot be re-run:
>
> | M    | raw         | limited         |
> | ---- | ----------- | --------------- |
> | BPSK | 5.70 / 6.21 | 7.95 / 8.75     |
> | QPSK | 1.50 / 1.78 | 5.81 / 8.47     |
> | 8PSK | 0.02 / 0.04 | 1.76 / **7.52** |
>
> The limiter *costs* H1 — it discards the `|z|^M` boost that helps at low SNR —
> and wins anyway at every M and every Es/N0, because it cuts H0's variance by
> far more than it cuts H1. With the raw form only BPSK ever cleared a 1e-3 Pfa,
> so for M ≥ 4 there was no Pfa-derived threshold to be had at all.

> [!NOTE]
> **The reading at lock, on the strobe.**
>
> `σ_H0` fixes the false-alarm side; the value at lock sets the margin. The
> discriminator reads the on-time strobe, and measured there at Es/N0 20 dB,
> `m_out = 8`, with every order decoding at SER 0.0000, the *lock reading* is
>
> | BPSK   | QPSK   | 8PSK   |
> | ------ | ------ | ------ |
> | +0.989 | +0.956 | +0.862 |
>
> — clear of 0.5 at every M. A tap that averaged badly-timed samples read as
> low as +0.209 at 8PSK, decoding perfectly without declaring; it went with
> `nda_tap` ([#832](https://github.com/doppler-dsp/doppler/issues/832)).
> Moving `lock_thresh` leaves the Pfa mapping (`thresh / 0.1132` in σ)
> unchanged; you are only trading margin.

### Pull-in range, and why there is no tap to choose

The carrier discriminator's update rate sets how much frequency error it can
even *see*: an M-th-power detector updating at rate `F` is unambiguous only for
`|Δf| < F/(2M)`. It reads the **on-time strobe**, so `F = Rs` and the range is
`Rs/(2M)` — `Rs/8 = 0.125·Rs` at QPSK.

`nda_tap` used to be a knob offering two wider, timing-independent taps in
exchange for signal quality. It is **gone**
([#832](https://github.com/doppler-dsp/doppler/issues/832)): measured on the
receiver's own waveform the strobe won on every axis, and the wider taps bought
range against a cost — `mf_out` averages the M-th power over *all* `m_out`
matched-filter outputs, badly-timed ones included, which at 8PSK and
`m_out = 4` decoded at chance. The reasoning, the numbers, and the measurement
trap that nearly enshrined the wrong answer are in
[the design](../design/mpsk.md#33-where-the-discriminator-reads-the-strobe-and-why-the-menu-closed).

**If you need more range, do not reach for a node — state the requirement.**
The receiver derives the loop that meets it, or refuses to construct rather
than locking somewhere plausible and wrong. A coarse frequency estimate in
front, handed over as the carrier centre, is the other half of the answer.

## Don't trust one metric — least of all a bit error rate

A bit error rate is truth-referenced: it needs the transmitted symbols *and* where
the received ones lie in them. Do not look for that by the fewest errors: too narrow
a search reports chance on a perfectly good receiver, and a wide one on a short
record can find a lucky place in garbage. [`ber.BerMeter`][doppler.ber.BerMeter]
detects a known marker instead, which gives the lag and the phase the loop locked to,
or refuses:

```python
--8<-- "src/doppler/examples/mpsk_receiver_demo.py:measure"
```

Pair the error rate with two validators that need neither truth nor lag:

- **self-referenced EVM** — each symbol against its *own* hard decision. At lock
    this sits at `−(Es/N0)` dB; EVM is an I/Q-plane quantity, so there is no
    factor of two.
- **blind M2M4 SNR** — [`snr_m2m4_db`][doppler.snr.snr_m2m4_db], moment-based.

Their **disagreement** is what carries the diagnosis. M2M4 uses only `|x|²` and
`|x|⁴`, so it is **rotation-blind**: a constellation that is cleanly shaped but
spinning still reads a healthy M2M4 while EVM collapses. A healthy M2M4 beside a
collapsed EVM therefore says *the amplitudes are fine, the phase is not* — which
no error rate could have told you. At a real lock the two agree, both near
the stream's Es/N0. In Python the EVM is
[`ber_evm_db`][doppler.ber.ber_evm_db]; in C, both helpers are shared in
`native/tests/dp_sym_test.h`.

## DSSS-MPSK — chain after a despreader

A spread-spectrum M-PSK receiver is just a despreader feeding this modem: the
[`Dll(segments)`](async-despread.md) streaming despreader collapses each PN epoch
to one symbol-rate soft chip, and `MpskReceiver` recovers carrier, timing, and
bits on that stream — `Dll(segments) → MpskReceiver`.

## Reproduce

```bash
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.mpsk_receiver_demo   # → mpsk_receiver_demo.png
```

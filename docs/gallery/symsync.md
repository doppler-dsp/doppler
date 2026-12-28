---
description: "timing-error-detector-driven resampling."
---

# Symbol Timing Recovery

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/symsync/">Read it on the documentation site</a>.
</p>

![Symbol timing recovery demo](../assets/symsync_demo.png)

[`track.SymbolSync`][doppler.track.SymbolSync] recovers the symbol clock of an
**asynchronous** data stream — one whose symbol rate is not locked to (and here
runs 0.4 % fast of) the receiver's sample clock. A selectable timing-error
detector (`ted`) closes a PI loop around an **integer timing NCO** and a
[`Farrow`](farrow.md) interpolator: the NCO's post-wrap accumulator value is the
interpolation fraction µ — free, with no floating-point timing phase — so the
timing accumulation stays exact while only the interpolation is floating point.

The signal is an RC-shaped BPSK stream with a static fractional-sample offset, a
0.4 % clock-rate offset, and AWGN at 14 dB.

## What you're seeing

**Top — Recovered symbols.** The interpolated symbol's real part per symbol: a
brief pull-in, then clean ±1 once timing locks — the data is recovered with zero
bit errors (a global inversion is don't-care).

**Middle — Tracked clock.** The recovered samples/symbol converging onto the
true offset rate (dashed). The loop tracks the *asynchronous* clock — a moving
rate, not just a static phase.

**Bottom — Input eye.** The raw oversampled input folded to two symbols: the eye
is open, but with an async clock the optimal sampling instant drifts — which is
exactly why a fixed sampler fails and a tracking interpolator is needed.

## How it works

One per-sample integer-NCO loop produces two interpolants per symbol —
derived from the phase **value** (not a parity counter, so a loop correction
can never desync them) — that both timing-error detectors share:

```text
per sample:  push x[n] into the Farrow; advance the integer timing NCO
             half-scale crossing  -> mid-symbol (transition-gate) interpolant
             full-scale wrap      -> on-time interpolant   (µ from the NCO)
per symbol:  e = TED(mid, on_time, prev_on_time)   # ted="gardner" or "dttl"
             PI loop -> adjust the NCO frequency (slip-free)  # no phase nudge
             emit the on-time interpolant
```

Two detectors are available via `ted`:

- **`"gardner"`** (default) — `e = Re{ conj(mid) * (on_time - prev_on_time) }`.
    Blind (non-data-aided): works for any constellation and at any SNR, at the
    cost of a non-transition-symbol self-noise floor.
- **`"dttl"`** — the sign-sign Data Transition Tracking Loop (M.K. Simon):
    `e` is nonzero only when a hard decision on `on_time` actually flips
    relative to `prev_on_time`, gated by the same transition-gate sample
    Gardner uses. Decision-directed, so it's valid only for **BPSK/QPSK**
    (independent, rectangular I/Q decision boundaries — not 8PSK/QAM), and
    degrades faster than Gardner at low SNR (wrong decisions corrupt the
    gating).

Steering the NCO through its **frequency** (folding the proportional term into
the rate rather than nudging the phase) keeps the strobe count smooth — a direct
phase nudge near a wrap boundary would insert or delete a symbol (a cycle slip).

```python
--8<-- "src/doppler/examples/symsync_demo.py:signal"
```

```python
rx, sent = make_signal()
ss = SymbolSync(sps=SPS, bn=0.01, zeta=0.707, order="cubic")
symbols = ss.steps(rx)  # one timing-corrected symbol per recovered instant
assert abs(ss.rate - SPS * CLOCK_RATE) < 0.01  # recovered the async clock
```

`order` selects the Farrow interpolator (`linear` / `parabolic` / `cubic`);
`ted` selects the timing-error detector (`gardner` / `dttl`); `bn` / `zeta`
set the loop bandwidth and damping. The synchronizer tracks residual clock
offsets up to roughly ±1 % cleanly — it follows acquisition, just as the
carrier loops track the residual after the FFT search.

Source: [`src/doppler/examples/symsync_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.95.0/src/doppler/examples/symsync_demo.py).

---
description: "four RRC channels measured with PSD and AccTrace."
---

# Four WCDMA Carriers — `PSD`, `band_power`, `AccTrace`

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/wcdma-carriers/">Read it on the documentation site</a>.
</p>

![four WCDMA carriers measured with PSD and AccTrace](../assets/wcdma_carriers_demo.png)

A multi-carrier monitoring scene: four WCDMA-like downlink carriers — QPSK at
the 3.84 Mcps chip rate, one per 5 MHz channel — at deliberately different power
levels (0, -3, -6, -10 dBFS), analysed end-to-end with the spectral-measurement
suite. It answers the everyday spectrum-monitor question: *is every carrier at
the right power, and how clean is the channel?*

## What you're seeing

**Top-left — the averaged PSD.** `PSD` (Kaiser window, mean trace, 96 frames)
resolves four flat-topped ~5 MHz channels with the sharp root-raised-cosine
skirts of a real WCDMA signal. Each channel is shaded; the measured per-channel
power and the `noise_floor()` line are annotated.

**Top-right — trace averaging with `AccTrace`.** The same power frames folded
three ways: one raw periodogram (grey, ±10 dB of variance), the `AccTrace` mean
(the variance collapses), and the `AccTrace` max-hold envelope (green). `PSD`
*is* this pipeline — window → FFT → power → `AccTrace` — so the panel is a peek
under its hood.

**Bottom-left — per-channel power.** `PSD.band_power(edges)` recovers the
programmed 0 / -3 / -6 / -10 dB spacing exactly (shown relative to the strongest
carrier); `total_band_power` gives the whole occupied span.

**Bottom-right — the measurements.** Per-channel in-band SNR (`snr`), the global
occupied bandwidth (`occupied_bw`, 99 %), the noise floor, the adjacent-channel
leakage ratio (ACLR, the strongest carrier vs. the empty guard channel beside
it), and the PSD resolution bandwidth.

## Building it

The carriers come from doppler's own waveform generator. WCDMA downlink is
noise-like QPSK with **root-raised-cosine** pulse shaping (β = 0.22, the WCDMA
roll-off), and the generator does exactly that — `qpsk(pulse="rrc")`
([doppler#115](https://github.com/doppler-dsp/doppler/issues/115)) band-limits
the chips in the C engine at unit transmit power, so each carrier is a single
generator call; `freq=` places it at the channel centre:

```python
--8<-- "src/doppler/examples/wcdma_carriers_demo.py:carrier"
```

Sum four of them at 5 MHz spacing over a composed AWGN floor, then measure with
`PSD`:

```python
--8<-- "src/doppler/examples/wcdma_carriers_demo.py:scene"
```

> [!NOTE]
> **Results are yours to keep.**
>
> `psd_db()` and `band_power()` each return a fresh array that owns its
> memory, so a later call to the same method — e.g. the ACLR
> `band_power(guard)` after `band_power(edges)` — leaves an earlier result
> untouched.

## See also

- [PSD / AccTrace API][doppler.spectral.PSD] — the measurement methods.
- [Accumulator API][doppler.accumulator] — `AccTrace` modes.
- [Composing a Scene](wfm-composition.md) — the waveform generator.
- [`src/doppler/examples/wcdma_carriers_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/wcdma_carriers_demo.py) — the script behind this figure.

---
description: "LTE and NR downlink radio frames from a standard and a size, with the reference and sync signals where 3GPP puts them"
---

# LTE and NR downlink carriers

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/cellular/">Read it on the documentation site</a>.
</p>

`Downlink` builds a downlink carrier from its standard and its size. The
reference signal and the primary sync signal sit at the elements and values
TS 36.211 (LTE) or TS 38.211 (NR) gives them. The control region, PBCH and
SSS are QPSK stand-ins that carry payload. Your bits fill everything else
on one constellation, QPSK to 256-QAM. The carrier uses 15 kHz spacing and
the normal prefix, with no channel coding. What has been checked, and what
has not, is on the [design page](../design/cellular.md#7-how-it-is-proven).

The code below comes from the example `cellular_downlink_demo.py`, which
checks each result as it goes.

## A radio frame

`frame(bits)` takes `data_bits` bits and returns one radio frame of
`frame_len` complex64 samples, 10 ms at `fs`. `fs` is `n_fft * 15 kHz`, and
`n_fft` defaults to the smallest power of two that holds the carrier.
`Downlink()` with no arguments is LTE's 20 MHz carrier, 100 resource blocks
at 30.72 MHz.

```python
--8<-- "src/doppler/examples/cellular_downlink_demo.py:frame"
```

## The grid inside a symbol

`points(bits)` returns the constellation points the frame carries, in
layout order: symbol by symbol, by ascending subcarrier, with the reference
and sync signals left out. A forward FFT of one symbol's body returns its
row of them.

```python
--8<-- "src/doppler/examples/cellular_downlink_demo.py:symbol"
```

## The 3GPP sequence

`Gold3gpp(c_init)` is 3GPP's pseudo-random sequence `c(n)` (36.211 7.2,
38.211 5.2.1): a `Gold` generator with the first 1600 outputs discarded.
Every reference signal is built from it. Here it predicts LTE's cell
reference signal on the frame's first symbol:

```python
--8<-- "src/doppler/examples/cellular_downlink_demo.py:crs"
```

## A continuous carrier

`Downlink.frame` renders one radio frame on its own. For frames back to
back, as one carrier with each window's tail carried across the seam, use
the waveform generator's `ofdm` source with `standard="lte"` or `"nr"`:
see [LTE and NR downlinks](wfmgen/waveforms.md#cellular).

## Refusals

A configuration the standard does not allow raises `ValueError` naming the
argument. For example, `Downlink(standard="nr", n_rb=15)` raises
`n_rb is 20 to 270 for nr`, because NR's SS/PBCH block is 20 resource
blocks wide.

---
description: "Correlator -> Dll(segments) -> RateConverter -> MpskReceiver at real chip/symbol rates, collapsed into one DsssReceiver and one steps() call -- the despreader removes the code and an explicit resampler bridges it to a normal demodulator."
---

# DsssReceiver — the Composed Continuous DSSS Receiver

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/dsss-receiver/">Read it on the documentation site</a>.
</p>

![Constellation, the upper limit of the BER, the error rate in short windows, and carrier pull-in](../assets/dsss_receiver_demo.png)

`Correlator -> Dll(segments) -> RateConverter -> MpskReceiver`, the
four-object continuous async-DSSS receive chain, composed into one C
object, [`DsssReceiver`][doppler.dsss.DsssReceiver]. The `Correlator` is the
continuous search, `framing="continuous"`. Everything a caller would
otherwise wire by hand across four objects — building the tracking chain
from an acquisition hit, the phase-inversion hand-off, the
`RateConverter` bridge from the chip clock to the symbol clock — is one
object and one `steps()` call. The signal is a CCSDS Gold-code,
continuous asynchronous BPSK stream at CN0=97 dB-Hz (SEED=6).

That is a high level. With this signal and these settings the receiver
may not hold below about 48 dB-Hz: the carrier turns by half a turn during a run
([#4058](https://github.com/doppler-dsp/doppler/issues/4058)). And at any level a false detection, on noise, is not given up: it needs
`reset()` ([#4059](https://github.com/doppler-dsp/doppler/issues/4059)). For low signal levels use
[`AsyncDsssReceiver`](../guide/dsss-receivers.md#asyncdsssreceiver-the-packaged-continuous-async-receiver).

## A simple API, with escape hatches

Only `code`/`chip_rate`/`symbol_rate` are required — everything else is a
physically-motivated default, the same "easy path derives, raw path pins"
shape the continuous `Correlator` and `Dll` already use:

```python
--8<-- "src/doppler/examples/dsss_receiver_demo.py:receiver"
```

`segments`/`sps` default to the receiver's own validated values (4 and 8);
this page passes them explicitly for clarity, not because they're
required. Three escape hatches cover the power-user surface:

- `configure_search_raw(doppler_bins, n_noncoh)` — pins the embedded
    continuous search's grid directly, forwarding to
    `Correlator.configure_search_raw`.
- `configure_lock_raw(...)` — re-tunes the embedded Dll's code-lock
    detector directly, forwarding to `Dll`'s own raw lock configuration.
- `configure_chain_raw(segments, sps, n)` — pins the despread/resample/
    demod grid directly, bypassing the create-time `segments`/`sps`
    defaults, still bridged by a freshly-sized `RateConverter` — the one
    composition-specific knob this object adds beyond its children's own.

> [!WARNING]
> **`configure_search_raw` replaces the auto-sized grid.**
>
> `DsssReceiver`'s embedded search is the continuous `Correlator`: it
> window-tiles the Doppler search at a coherent depth of one epoch and
> adds non-coherent looks, specifically to avoid a real, confirmed
> mislock failure mode (see
> [Continuous, data-modulated signals](../guide/dsss-acquisition.md#continuous-data-modulated-signals-the-asynchronous-symbol-clock-case)).
> `configure_search_raw` cannot pin a deeper coherent depth on it —
> `doppler_bins` above 1 is refused with `ValueError` — but a pin does
> replace the auto-sized grid: it drops the window tiling back to one
> native window, so the search no longer covers a `doppler_uncertainty`
> wider than the span, and the looks become whatever you pinned.

## How it works

```python
--8<-- "src/doppler/examples/dsss_receiver_demo.py:signal"
```

```python
--8<-- "src/doppler/examples/dsss_receiver_demo.py:stream"
```

`steps()` streams raw samples through whichever child is currently
active: while searching, samples feed the embedded search and
nothing is emitted (an empty array is normal, not an error). The moment a
hit fires, `Dll`/`RateConverter`/`MpskReceiver` are built and seeded from
it — with the phase-inversion hand-off and the rate bridge — and the
**unconsumed tail of that same call** is handed straight to them, so no samples are dropped at the transition.
While tracking, samples feed `Dll -> RateConverter -> MpskReceiver` in
sequence and demodulated symbols come back. `steps()` accepts any block
size; state carries across calls.

## Measuring the decode

[`ber.BerMeter`][doppler.ber.BerMeter] is given the payload and detects where the
symbols lie in it, and which way round the carrier locked, by a marker: 128 symbols of
the payload, found against a false-alarm limit or refused. The errors choose neither.
Trying every place and both signs and keeping the fewest errors always gives an answer,
right or not. A second marker near the end must give the same place, so a symbol lost
between them fails the demo.

```python
--8<-- "src/doppler/examples/dsss_receiver_demo.py:measure"
```

## What you're seeing

Four panels: the BPSK constellation over the settled window; the most the bit error
rate can be there, at 99 % confidence, as bits are scored (no error is seen, so the
limit falls as the count grows); the error rate in 50-symbol windows across the full
run, with a gap where the marker's own symbols are not scored; and
`DsssReceiver.norm_freq` vs. epoch — flat at zero through the searching phase (the placeholder chain's
own untracked value), then pulling in from the search-quantized seed
to the true residual Doppler the moment the receiver locks.

## Also serializable, like every stateful object in this codebase

`DsssReceiver` composes four children's state into one blob
(`state_bytes()`/`get_state()`/`set_state()`), a fixed shape whether
searching or tracking — the layout doesn't change, only the values do,
so a receiver mid-search and one already locked serialize and restore
through the identical interface.

Source: [`src/doppler/examples/dsss_receiver_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/dsss_receiver_demo.py). See also
[AsyncDsssReceiver: the CCSDS 415.1-B-1 forward link](async-dsss-receiver-415.md)
(the same chain packaged for a coupled-Doppler specification waveform).

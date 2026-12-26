---
description: "ten emitters on one Gold code, each on its own Doppler ramp and within ±8 dB of the others, come and go through six receivers at the CCSDS 415.1-B-1 point: each held by one receiver from soon after it arrives, a freed receiver taking the next, and a weak emitter locked beside one 16 dB stronger."
---

# Ccsds415Pool: ten emitters through six receivers

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/async-dsss-pool-scene/">Read it on the documentation site</a>.
</p>

![Each emitter's Doppler on the air with the carrier of the receiver that holds it, how far each has moved since it arrived, and every receiver's symbol lock coloured by the emitter it holds](../assets/async_dsss_pool_scene.png)

One [`dsss.Ccsds415Pool`][doppler.dsss.Ccsds415Pool] runs six receivers on one
stream, at the CCSDS 415.1-B-1 point on a 2.2 GHz carrier. Ten emitters on one Gold
code come and go over six seconds, at most six on the air at once. Each has its own
code phase, its own level (within ±8 dB of the others) and its own Doppler: a start
inside the link's ±1,500 Hz and a rate inside its 11 Hz/s. The Doppler stretches the
chip clock as well as the carrier.

The pool's controller runs one search over the whole carrier range while any
receiver is idle. It leaves out the code phases the receivers hold and seeds
each idle receiver from its picks, strongest first, so two receivers never take
one signal. A receiver whose emitter has left returns to idle.

## What the run shows

- **Each emitter is held by one receiver, from soon after it arrives to when it
    leaves.** All ten are held within 70 ms of arriving, and symbol-locked within
    half a second. From then on the receiver's carrier stays within 2 Hz of the
    emitter's, while the emitters move by up to 44 Hz. Every emitter arrives at a
    frame's opening, whose first 92 ms are code alone, so these times are a best
    case: an arrival in the data may take longer.
- **A departure frees a receiver, and a newcomer takes it.** Ten emitters pass
    through six receivers. Receiver 0 holds A, then J. Receiver 2 holds C, then
    H.
- **A weak emitter is taken beside a much stronger one.** A search that skips the
    signals already held has to tell a second signal from the stronger ones'
    sidelobes. F arrives 16 dB below E and 13 dB below C, and is symbol-locked
    while both are still on the air. That is inside the limit the design declares
    for emitters on different carriers, 17 dB
    ([the design, §8.2](../design/async-dsss-receiver.md#82-the-near-far-limit-declared)).
- **Each receiver gives its emitter's data.** Every emitter sends its own, and each
    is read back from its receiver's symbols.

This is one noise draw, seed 5. The script's checks pass for it, and for every
draw from seeds 1 to 40.

## How it is built

The emitter is the [pool demo's](async-dsss-pool-demo.md#how-it-is-built): a framed
continuous DSSS signal whose carrier and code move together. Here each has its own
level and its own Doppler rate. An emitter at level 0 is at Es/N0 14 dB, so the
weakest, F, is at 6 dB, 2 dB above the link's floor.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:signal"
```

The pool is built like one receiver, plus `n_receivers`. `lost_confirm_s` arms the
release that frees a receiver. The script pushes one group of 16 code periods at a
time, so that every `status()` it reads is the push's end.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:pool"
```

The checks find the emitter each receiver holds from its code phase, and assert the
claims above from the pool's own reports. Each emitter's data is measured with
[`ber.BerMeter`][doppler.ber.BerMeter], as in the
[pool demo](async-dsss-pool-demo.md#how-it-is-built): the meter detects where the
symbols lie in what was sent and which half turn the carrier lock took, which the pool
does not settle ([#4041](https://github.com/doppler-dsp/doppler/issues/4041)). It then
counts the wrong bits.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:validate"
```

## What you're seeing

1. **Doppler against time** (top): each emitter's Doppler while it is on the
    air, wide and faint. Over it, once the receiver that holds it has symbol lock,
    is that receiver's carrier, thin, in the same colour.
1. **How far each has moved** (middle): the same, less the emitter's Doppler on
    arrival. The link's fastest rate moves an emitter 11 Hz in a second, too
    little to see in the top panel. The short hook at the start of a thin line is
    the carrier loop settling.
1. **Symbol lock** (bottom): one row per receiver, coloured by the emitter it
    holds where `status().symbol_locked` is up. Light grey is a receiver assigned a
    signal and not yet symbol-locked: the refine and the pull-in after the
    controller seeds it. Hatched is a receiver that held a signal and lost symbol
    lock: its emitter left. Once code lock drops too, both loops coast: each is
    reset to its state at the last moment both locks were up and runs on at that
    rate, its error read but not applied, while the receiver waits out
    `lost_confirm_s` before the release
    ([the design, §10](../design/async-dsss-receiver.md#10-the-release-the-lock-flags-decide-gone)).
    It does not search. A gap is an idle receiver, waiting for the controller's
    search to seed it.

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.async_dsss_pool_scene out.png
```

The design of
[the pool](../design/async-dsss-receiver.md#5-the-pool-n-receivers-one-search) and
[its controller](../design/async-dsss-receiver.md#8-the-controller).

Source: [`async_dsss_pool_scene.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/async_dsss_pool_scene.py).

---
description: "ten emitters on one Gold code, each on its own Doppler ramp and within ±8 dB of the others, come and go through six receivers: each held by one receiver from soon after it arrives, a freed receiver taking the next, and a weak emitter waiting for the strong one that masks it."
---

# AsyncDsssPool: ten emitters through six receivers

![Each emitter's Doppler ramp on the air with the carrier of the receiver that holds it, and every receiver's symbol lock coloured by the emitter it holds](../assets/async_dsss_pool_scene.png)

One [`dsss.AsyncDsssPool`][doppler.dsss.AsyncDsssPool] runs six receivers on one
stream. Ten emitters on one Gold code come and go over six seconds, at most six
on the air at once. Each has its own code phase, its own level (within ±8 dB of
the others) and its own Doppler: a start and a rate, as from its own motion. The
Doppler stretches the chip clock as well as the carrier.

The pool's controller runs one search over the whole carrier range while any
receiver is idle. It leaves out the code phases the receivers hold and seeds
each idle receiver from its picks, strongest first, so two receivers never take
one signal. A receiver whose emitter has left returns to idle.

## What the run shows

- **Each emitter is held by one receiver, from soon after it arrives to when it
    leaves.** Nine of the ten are held within 50 ms of arriving. The receiver's
    carrier follows the emitter's Doppler ramp the whole time, and its symbol
    lock stays up.
- **A departure frees a receiver, and a newcomer takes it.** Ten emitters pass
    through six receivers. Receiver 0 holds A, then J. Receiver 2 holds C, then
    H.
- **A weak emitter is taken beside a much stronger one, up to a limit.** A
    search that skips the signals already held has to tell a second signal
    from the stronger ones' sidelobes, and it judges each candidate by what
    those sidelobes can reach at its own cell. At the floor, a one-epoch
    search takes a signal 14 dB below a stronger one in 90% of streams and
    16 dB below in 78%
    ([the design, §7.2](../design/async-dsss-receiver.md#72-the-pick)).
    F arrives 16 dB below E and 13 dB below C: it waits for E to leave, and
    is taken while C is still on the air.

## How it is built

Each emitter is [`wfm.Synth`][doppler.wfm.Synth] in continuous DSSS mode,
run through its own [`impairment.DopplerChannel`][doppler.impairment.DopplerChannel]
on a 2.2 GHz carrier, scaled to its level and placed on the stream. The noise is
[`source.AWGN`][doppler.source.AWGN]. The truth the checks use, each emitter's
carrier and code phase over time, comes from the same channel: its Doppler law
and its group delay, `delay_samples`.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:signal"
```

The pool is built like one receiver, plus `n_receivers`. `carrier_freq_hz` lets
each receiver's code loop follow the clock stretch its carrier implies.
`cn0_dbhz` is the design point, the weakest emitter's C/N0. `lost_confirm_s`
arms the release that frees a receiver. The pool is fed one code epoch per push,
and the script reads every receiver's `status()` after each one.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:pool"
```

The checks find the emitter each receiver holds from its carrier and code phase,
and assert the claims above from the pool's own reports.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:validate"
```

## What you're seeing

1. **Doppler against time** (top): each emitter's Doppler while it is on the
    air, wide and faint. Over it is the carrier of the receiver that holds it,
    thin, in the same colour. A thin line that runs a little past its band is a
    receiver still holding an emitter that has just left, until its release
    fires. F's band runs alone from 2.2 s until E has left at 2.5 s, and F is taken at 2.56 s.
1. **Symbol lock** (bottom): one row per receiver, coloured by the emitter it
    holds where `status().locked` is up. Light grey is a receiver assigned a
    signal and not yet symbol-locked: the pull-in after the controller seeds
    it. Hatched is a receiver that held a signal and lost symbol lock: its
    emitter left. Once code lock drops too, both loops coast: each is reset
    to its state at the last moment both locks were up and runs on at that
    rate, its error read but not applied, while the receiver waits out
    `lost_confirm_s` before the release
    ([design §10](../design/async-dsss-receiver.md)). It does not search. A
    gap is an idle receiver, waiting for the controller's search to seed it.

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.async_dsss_pool_scene out.png
```

The design, including the controller and the near-far limit, is in
[the async DSSS design](../design/async-dsss-receiver.md), §5-§9.

Source: [`async_dsss_pool_scene.py`](https://github.com/doppler-dsp/doppler/blob/v0.89.0/src/doppler/examples/async_dsss_pool_scene.py).

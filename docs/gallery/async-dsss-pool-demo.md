---
description: "three receivers, four emitters on one Gold code: each held by one receiver, a departure freeing its receiver, and the newcomer taking it, read from the pool's own status after every push."
---

# Ccsds415Pool: emitters that come and go

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/async-dsss-pool-demo/">Read it on the documentation site</a>.
</p>

![What each receiver holds over time, receiver 1's symbols and symbol lock through a release and a new emitter, and each receiver's last 600 symbols](../assets/async_dsss_pool_demo.png)

One [`dsss.Ccsds415Pool`][doppler.dsss.Ccsds415Pool] runs three receivers on one
stream. It is [`dsss.AsyncDsssPool`][doppler.dsss.AsyncDsssPool] built with the
numbers of the CCSDS 415.1-B-1 forward link, here at 2.2 GHz. Four emitters on one
Gold code reach it at different times, code phases and carriers. A, B and C arrive
one after another, B leaves, and D arrives after it.

The pool's controller runs one search over the whole carrier range while any
receiver is idle. It leaves out the code phases the receivers hold, so the
search never takes a signal already held, and seeds each idle receiver from
its picks, strongest first, so no two receivers take one signal. When a
receiver's emitter leaves, its release rule fires, the receiver returns to
idle, and the search seeds it again.

## What the run shows

- **One receiver per emitter.** While A, B and C are on the air, each is held by
    exactly one receiver, and no two receivers hold one signal. The script prints how
    long after its arrival each was first held. Every emitter arrives at a frame's
    opening, whose first 92 ms are code alone, so these times are a best case: an
    arrival in the data may take longer.
- **A departure frees a receiver.** After B leaves, its receiver is released
    once both of its lock detectors have stayed down for `lost_confirm_s`, and it
    returns to idle for the controller's search to seed again.
- **The freed receiver takes the newcomer.** D is taken by the receiver B freed,
    without disturbing the two that track A and C.
- **Each receiver gives its emitter's data.** Every emitter sends its own, and
    each is read back from the symbols of the receiver that held it.

## How it is built

Each emitter is [`wfm.Synth`][doppler.wfm.Synth] in continuous DSSS mode, sending
its own data framed as the link frames it: each frame opens with symbols of code
alone. [`resample.RateConverter`][doppler.resample.RateConverter] takes it to the
capture's rate, and [`impairment.DopplerChannel`][doppler.impairment.DopplerChannel]
moves its carrier and its code together, climbing at the fastest rate the link
allows. [`source.AWGN`][doppler.source.AWGN] adds the noise. Every emitter is at
Es/N0 10 dB, 6 dB above the link's floor. The point's numbers come from
[`ccsds415_point()`][doppler.ccsds.ccsds415_point].

```python
--8<-- "src/doppler/examples/async_dsss_pool_demo.py:signal"
```

The pool is built like one receiver, plus `n_receivers`. `lost_confirm_s` arms
each receiver's release rule. The pool works in groups of 16 code periods, and a
status is as of the last whole group. The script pushes one group at a time,
5.1 ms, so every `status()` it reads is the push's end.

```python
--8<-- "src/doppler/examples/async_dsss_pool_demo.py:pool"
```

The checks identify the emitter each receiver holds by its code phase, and
assert the claims above from the pool's own reports.

Each emitter's data is measured with [`ber.BerMeter`][doppler.ber.BerMeter]. The meter
is given what the emitter sent, and finds where the received symbols lie in it by
detecting a marker, 128 of the emitter's data symbols, against a false-alarm limit.
If it detects none, it refuses and the demo fails. Two markers, one near each end of
what was received, must give the same place: a symbol lost or repeated between them
would move the second. The meter then counts the wrong bits over the data symbols, and
gives the rate with its confidence interval.

A carrier lock is known only to a half turn, and the pool does not settle which
([#4041](https://github.com/doppler-dsp/doppler/issues/4041)). The marker's phase says
which it is. In this run A, B and C come out at +1, and D at -1. The errors never
choose the sign: trying both and keeping the better would hide a wrong one. The
measurement starts when `status().locked` first comes up. Symbol lock comes up sooner,
while the timing is still settling.

```python
--8<-- "src/doppler/examples/async_dsss_pool_demo.py:validate"
```

## What you're seeing

1. **What each receiver holds** (top): the emitters on the air, then one row
    per receiver, coloured by the emitter it holds. Grey is refining after a
    hand-off. The hatched span is receiver 1 still holding B after B left,
    until its release fires.
1. **Receiver 1 over time** (middle): B's symbols, then the noise it emits
    after B leaves, while its symbol lock is down and before the release, then
    nothing while it is idle, then D's symbols. The symbol lock,
    `status().symbol_locked`, says when the symbols are a signal's. The stretches where
    I keeps one sign are the frames' code-only openings.
1. **Each receiver's last 600 symbols** (bottom): A, D and C, one BPSK
    constellation each.

B's code-only openings are drawn at +1 and D's at -1: the half turn above. A single
[`dsss.Ccsds415Receiver`][doppler.dsss.Ccsds415Receiver] settles the sign from those
openings
([the design, §4.13](../design/async-dsss-receiver.md#413-the-code-only-reference-the-polarity-from-the-window)).

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.async_dsss_pool_demo out.png
```

The design of
[the pool](../design/async-dsss-receiver.md#5-the-pool-n-receivers-one-search),
[its controller](../design/async-dsss-receiver.md#8-the-controller) and
[the release](../design/async-dsss-receiver.md#10-the-release-the-lock-flags-decide-gone).

Source: [`async_dsss_pool_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/async_dsss_pool_demo.py).

---
description: "five seconds of real sky through one pool: a station's satellites on their public orbits, from a random moment with ten up, all on one Gold code. From a cold start the pool finds them, and each is locked and read by one receiver."
---

# Ccsds415Pool: five seconds of real sky

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/async-dsss-pool-scene/">Read it on the documentation site</a>.
</p>

![The sky over the station with each satellite and its level, each satellite's Doppler with the carrier of the receiver that holds it, and which receiver holds which satellite](../assets/async_dsss_pool_scene.png)

One [`dsss.Ccsds415Pool`][doppler.dsss.Ccsds415Pool] of ten receivers listens at a
station for five seconds. The satellites are where their public orbits put them, from a
moment drawn at random from those with ten up. All send on one Gold code, each with its own data,
code phase, level and Doppler. The pool is told none of that: it is given the code and
the carrier, and starts cold.

The orbits are those of Starlink satellites, from public data. Only the orbits are
theirs: the signals are simulated, at the CCSDS 415.1-B-1 point on a 2.2 GHz carrier, and
nothing here describes what those satellites send.

## What the run shows

- **One search finds them all.** The pool searches the whole carrier range while any
    receiver is idle, and gives each signal it finds to one receiver.
- **Each satellite is held by one receiver.** The receiver locks, and the code-only
    opening of the next frame gives it the sign of its bits. From then on its bits can
    be used. The script prints how long each satellite took: in this run, the last of the
    ten 0.85 s.
- **Each receiver gives its satellite's frames.** Every good frame carries its
    satellite's number and the data it sent at that time. The script prints how many
    were read, out of those sent whole once its bits could be used: all from the strong
    ones, and few near the floor, where some bits are wrong and one wrong bit fails a
    frame sent without coding. It fails if more are missing than the noise takes.

The limit on the time comes from the standard: 415.1-B-1 allows 20 s from a signal's
arrival to lock (section 7.4.1). The script allows five, the length of its window, and
asks for the sign of the bits as well.

## The window

The orbits come from [CelesTrak](https://celestrak.org/NORAD/elements/), and the track file
gives their date. The window starts at a moment drawn at random from those with ten
satellites up: the first draw, whose seed the file gives too. Ten at once is not the
average sky. How often it happens is in
[the pool's constellation scene](../design/pool-constellation-scene.md). This command wrote
the file, which ships with the example:

```text
validate_async_dsss_pool_constellation --tracks
```

What the pool does as satellites cross in code phase, over whole passes, is on the same
page.

## How it is built

Each satellite is the [pool demo's](async-dsss-pool-demo.md#how-it-is-built) emitter: a
framed continuous DSSS signal whose carrier and code move together. Its Doppler, code
phase and level come from the track file. The Doppler is what is left after the link's
pre-compensation, and over five seconds it is a straight line. Level 0 in the file is
Es/N0 4 dB, the link's floor.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:signal"
```

The pool takes the code, the number of receivers and the carrier. The rest is the
point's.

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:pool"
```

The checks find the satellite each receiver holds from its code phase, and assert the
claims above from the pool's own reports. The frames are read as in the
[pool demo](async-dsss-pool-demo.md#how-it-is-built).

```python
--8<-- "src/doppler/examples/async_dsss_pool_scene.py:validate"
```

## What you're seeing

1. **The sky** (left): each satellite where it stands over the station, larger the
    stronger it arrives. The rim is the horizon. Below the 10° ring nothing is received.
1. **Doppler** (top right): each satellite's in grey, and over it in blue the carrier of
    the receiver that holds it, from when its bits can be used.
1. **Who holds whom** (bottom right): one row per receiver. Pale is a receiver that has
    been given a satellite and is locking; blue is one whose bits can be used. Each row
    names its satellite and the Es/N0 it arrives at.

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.async_dsss_pool_scene out.png
```

The design of
[the pool](../design/async-dsss-receiver.md#5-the-pool-n-receivers-one-search) and
[its controller](../design/async-dsss-receiver.md#8-the-controller).

Source: [`async_dsss_pool_scene.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/async_dsss_pool_scene.py).

---
description: "the derivative and Gardner timing detectors on one BPSK signal at Es/N0 4 dB, from the loop's telemetry."
---

# Two Timing Detectors at 4 dB

![RateSync's telemetry on one BPSK signal, derivative and Gardner](../assets/ratesync_ted_demo.png)

[`track.RateSync`][doppler.track.RateSync] recovers one BPSK signal twice at
Es/N0 4 dB: with `ted="derivative"`, an opt-in detector that is not
certified, and with `ted="gardner"`, at the same loop bandwidth `bn`.

**The loop starts itself** from the built-in feedforward estimator: 128
symbols an attempt, repeated until an estimate's quality is 0.100306 or more,
which then seeds the loop. That quality is set for this pulse, 8 samples a
symbol, a 128-symbol block and white noise at RateSync's input. It bounds
false starts per block, from a model; it has not been tested on noise.

In the script below this is `recover()` with no `start`.

## The signal

Each random symbol is held for 64 generator samples, a channel runs its clock
0.7 ppm fast, and a front end averages 8 samples and keeps one. RateSync gets
8 samples a symbol, and a symbol edge between two of them shares its sample.

```python
--8<-- "src/doppler/examples/ratesync_ted_demo.py:signal"
```

## Seeing inside the loop

The panels are the loop's own probes, one record a symbol
([`set_telemetry`](../guide/telemetry.md)):

```python
--8<-- "src/doppler/examples/ratesync_ted_demo.py:loop"
```

- **Recovered symbol** (top): two rails, with the noise of 4 dB.
- **Detector output**: both are divided by their own slope, so the vertical
    scale is the same.
- **Clock offset**: from the `rate` probe. The true offset, 0.7 ppm, is the
    black line; each trace wanders by far more than that, so one short record
    does not resolve it.
- **Lock statistic**: one value a decision block.

The two traces differ in spread at the same `bn`. The bandwidth the
derivative loop actually delivers is not measured
([#3525](https://github.com/doppler-dsp/doppler/issues/3525)), so the figure
does not say which detector is better.

## What the script checks

Each detector must end tracking with its output valid, and no stretch of 500
decisions may be more than a quarter wrong. A symbol gained or lost leaves
every later stretch about half wrong.

```python
--8<-- "src/doppler/examples/ratesync_ted_demo.py:check"
```

The check cannot see a slip that is undone within one stretch, or anything in
the first 500 symbols. It is one signal of random data: unchanging symbols
are an open limit.

## From C

The same detector and start from C, on noiseless BPSK
(`native/examples/ratesync_derivative_demo.c`):

```c
--8<-- "native/examples/ratesync_derivative_demo.c"
```

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib, once
python -m doppler.examples.ratesync_ted_demo
```

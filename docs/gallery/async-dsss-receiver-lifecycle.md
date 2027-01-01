---
description: "one packaged receiver through an emitter's life: searched, tracked through a fade, released when it departs, and re-acquired on its return, read from its own state after every push"
---

# AsyncDsssReceiver: a signal's lifecycle

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/async-dsss-receiver-lifecycle/">Read it on the documentation site</a>.
</p>

![State and symbol lock, the lock metric, and the carrier the receiver handed over and tracked, through noise, arrival, a fade, a departure and a return](../assets/async_dsss_receiver_lifecycle.png)

One [`dsss.Ccsds415Receiver`][doppler.dsss.Ccsds415Receiver], which is
[`AsyncDsssReceiver`][doppler.dsss.AsyncDsssReceiver] built with the CCSDS
415.1-B-1 link's numbers, follows one continuous DSSS
emitter from the first sample it searches to the moment the emitter leaves,
and it acquires the emitter again when the emitter returns. The receiver is fed
4,096 samples a push, with its telemetry attached. It reports its own state,
its code and symbol lock decisions, its lock metric, every symbol it emits and the
Doppler it handed over, and a lossless capture keeps every record. It also
hands back every good frame. The checks and
the figure read only those records.

The setup is one emitter on that link at 2.2 GHz: a 1,023-chip Gold code at
3.21 Mcps and asynchronous BPSK at 3,000 symbols a second, captured at
11 MSa/s. It sends one [`Ccsds415Frame`][doppler.wfm.Ccsds415Frame] after
another: 275 symbols of code alone, then the transfer frame with 16 octets of
data, 0.2 s in all. It arrives at 10 dB Es/N0, 6 dB above the link's 4 dB floor.
Its Doppler starts at 1,000 Hz and climbs at 11 Hz/s, the fastest the link
specifies. The receiver searches ±1,500 Hz. The link's numbers are read from
[`ccsds415_point()`][doppler.ccsds.ccsds415_point], and the receiver has them
already: it is given the code, the carrier and the hold time.

The timeline has six parts:

1. **Noise alone.** The receiver searches and emits no symbols. The
    search decides every 46 ms, the first time at 92 ms because it skips the
    block its input resampler starts up in. This part lasts 186 ms, so the search
    makes three decisions on noise.
1. **Arrival.** The emitter comes on. The receiver acquires it, refines the
    carrier estimate and starts tracking. Symbols begin only then.
1. **A short fade.** The emitter drops for 10 ms, and the page checks that the
    lock is up before it.
1. **Back on the air.** The emitter comes back for 100 ms.
1. **Departure.** The emitter leaves for 0.3 s. The symbol lock falls, and
    after the hold time the receiver lets go and searches again. The caller does
    nothing.
1. **Return.** A returning emitter comes on. The receiver, already searching,
    acquires it and tracks it.

## What the receiver does at each stage

- **Searching and refining emit nothing.** The first symbols come once the
    receiver is tracking.
- **Lock-up time and fade survival vary by draw.** This run keeps tracking and
    the symbol lock through a 10 ms fade. Lock-up time varies between noise draws.
    How often a fade is ridden out is measured in
    [the measurement record](../design/async-dsss-receiver-measurements.md#61-symbol-lock-through-a-dropout),
    under that record's own conditions. This setup is not that measurement, and
    this page does not restate its rate.
- **It lets go by itself.** `fade_hold_s` is how long the symbol lock must stay
    down before the receiver gives up on the emitter. The setup sets it to 100 ms;
    the default is 0.3 s. Once it passes, the receiver is searching again, and no
    one calls `reset()`.
- **A returning emitter is acquired afresh.** The receiver keeps nothing of the
    signal it let go, so the one that comes next can be any other.

The script prints one line a stage, with the intervals it measured: the arrival
to tracking, the release after departure, and the re-acquisition after the
return. The last line counts the good frames. Those are this run's numbers. The script asserts the order of these
events and the hold time, so a change that breaks one fails the example.

## How it works

The emitter is one [`wfm.Segment`][doppler.wfm.Segment]: the frames, spread on
the Gold code at two samples a chip, and the motion, which shifts the carrier and
stretches the code together. The receiver relies on that: it aids its code loop
from its carrier estimate.
[`resample.RateConverter`][doppler.resample.RateConverter] takes the signal to
the capture's rate. The emitter runs on unheard through each off span, so the
noise floor is the same before, during and after every cut.
The noise is [`source.AWGN`][doppler.source.AWGN], with the per-component
sigma that [`wfm_awgn_amplitude`][doppler.wfm.wfm_awgn_amplitude] gives for the Es/N0.

```python
--8<-- "src/doppler/examples/async_dsss_receiver_lifecycle.py:signal"
```

`set_telemetry(tlm, "rx")` registers every probe the receiver and its
loops publish, under `rx.`, and a
[`MemoryCapture`][doppler.telemetry.MemoryCapture]
keeps every record. `set_now()` numbers each push's first sample, and a record
carries the input sample on which what it reports happened. Each probe reports
at its own rate, so `per_push()` turns the records into one row a push: a
probe's last value before the push ended, carried over pushes it wrote nothing
in.

```python
--8<-- "src/doppler/examples/async_dsss_receiver_lifecycle.py:receiver"
```

The frames need no setting and no telemetry. `frames()` has the good ones that
ended in the last push, and `frame_data(i)` the data of each.
[Reading Frames](../guide/reading-frames.md#frames-straight-from-a-receiver)
has the rest.

The checks run on those rows. Where a bound is physical, the check asserts it: the
receiver cannot release an emitter before its hold time has passed, and it
cannot emit a symbol before it tracks. The other bounds are
windows around this run, and they hold the order of the events.

How near the emitter a hand-over must be is the carrier loop's own pull-in bound,
`DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`: inside it, the loop pulls in within its normal
lock time. It is 15.6 Hz here. In this run the search's own estimate is inside it
the first time, 1 Hz off, and outside it the second, 1,499 Hz off. That is half the
symbol rate, where a search with data on the signal can find a false peak; the
refine corrects it, and hands over about 1 Hz off both times. The bound is in the C API only, so the C twin
makes that check, on both hand-overs. The script prints the same two hand-overs,
and a test requires the twins to agree.

```python
--8<-- "src/doppler/examples/async_dsss_receiver_lifecycle.py:validate"
```

## Reading it when it does not behave

Read the probes in this order:

1. `rx.state`: searching (0), refining (1) or tracking (2).
1. `rx.code.locked`: the code loop's lock detector.
1. `rx.sym.locked`: the symbol lock.
1. `rx.sym.lock`: the lock metric, the value the symbol lock thresholds.
1. `rx.cn0`: how strong the signal is as despread, while tracking.
1. `rx.polarity_known`: whether the sign of the symbols is known.

Searching that never ends means no detection at this uncertainty. Refining that
never ends means the carrier estimate has not converged, and `rx.handover_hz`
says what the refine settled on when it did. Tracking with `rx.sym.locked` low
means the symbol lock has not come up yet, which is the lock-up time varying by
draw. The receiver's header lists every probe it registers
(`dp_async_dsss_receiver_set_telemetry()`).

The carrier probes are the loop's own view, not Hz: `rx.car.freq` (the loop's
frequency memory) and `rx.car.nco` (its whole command) are cycles a sample at
the input rate, so multiply by the sample rate for Hz. That
is how the figure's bottom panel draws the carrier. The live carrier in Hz is
`status().doppler_hz`.

To keep a run's record and look at it outside the script, open a file capture in
place of the memory one. The file and its JSON sidecar are the whole record:

```python
from itertools import islice

from doppler.dsss import Ccsds415Receiver
from doppler.telemetry import Capture, Telemetry
from doppler.wfm import SampleClock

rx = Ccsds415Receiver(GOLD, carrier_freq_hz=POINT.carrier_freq_hz)
tlm = Telemetry()
rx.set_telemetry(tlm, "rx")
with Capture(tlm, PUSH, "rx.tlm", SampleClock(FS)) as cap:
    # The noise, the arrival and its lock-up.
    for k, x in enumerate(islice(capture(), 1500)):
        tlm.set_now(k * PUSH)
        rx.steps(x)
assert cap.count > 0 and cap.dropped == 0
```

`scripts/plot_capture.py` is in the repository, not the wheel. Clone the
release you installed (skip this if you have one):

<!-- doc-version:start -->

<!-- docs-snippet: no-exec=clones the repository -->

```sh
git clone --branch v0.96.0 https://github.com/doppler-dsp/doppler && cd doppler
```

<!-- doc-version:end -->

Then `scripts/plot_capture.py` draws any capture, one panel
a probe on a shared time axis:

<!-- docs-snippet: no-exec=draws the rx.tlm the Python fence above writes, with the repository's own script -->

```sh
python scripts/plot_capture.py rx.tlm --time \
    rx.state rx.sym.locked rx.sym.lock rx.car.nco
```

A name matches by suffix, so `car.e` alone would draw the demodulator's phase
error, `rx.demod.car.e`, beside the carrier loop's; the full names pick one
each.

With `--epoch` in place of `--time` the axis is the code period, which is the
receiver's own unit of work, and the time is on top. `--flags` puts the lock
decisions on one strip:

<!-- docs-snippet: no-exec=draws the rx.tlm the Python fence above writes, with the repository's own script -->

```sh
python scripts/plot_capture.py rx.tlm --epoch \
    --flags rx.code.locked,rx.car.locked,rx.sym.locked \
    rx.state rx.car.freq rx.sym.lock
```

[A signal's life at 4 dB](../design/async-dsss-receiver-measurements.md#1235-what-was-measured-2026-12-24-a-signals-life-on-the-code-epoch)
is drawn that way, with every probe the receiver has.

In C the same record is `dp_tlm_capture_open (tlm, PUSH, "rx.tlm", &clk)` in place
of `dp_tlm_capture_open_memory()`; the
[C twin](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/examples/async_dsss_receiver_lifecycle.c)
shows the attach, the stamping and the read-back.

## What you're seeing

1. **State and symbol lock** (top). The black line is the state: searching,
    refining or tracking. The green fill is the symbol lock. The grey spans
    mark the signal-off intervals. The lock stays up through the fade and falls once
    the emitter has gone. The state goes back to searching only after the hold
    time, and then the receiver tracks the returning emitter.
1. **The lock metric** (middle). The metric is the SNR-weighted mean of
    cos(2φ) over one block of symbols, held until the next block is in, which is
    why it moves in steps. It is the value the lock flag reads. The panel shows how far
    the metric dipped in each gap, which the binary flag does not.
1. **The carrier** (bottom). The orange step is `rx.handover_hz`. While the
    receiver refines it reads the search's coarse seed, which can sit outside
    this panel's range, as the second one does here, 1,499 Hz low; from the
    hand-over on it reads the refined Doppler the tracker was built from. The
    purple trace is the carrier loop's command in Hz. It starts at the hand-over
    and follows the emitter's carrier, the dotted line, as that climbs.
    `rx.car.nco` is reported once per carrier update, and there is none while
    the loop holds after the departure or while the receiver searches, so the
    trace breaks there. `rx.car.freq` goes on through a hold, at the frequency
    held.

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.async_dsss_receiver_lifecycle out.png
```

The C twin is
[`async_dsss_receiver_lifecycle.c`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/examples/async_dsss_receiver_lifecycle.c).
It runs the same draw, the same seeds into the same sources, and checks the same
physics, so it prints the same six lines as the script; a test runs both and
requires that. It also shows what the binding does for you: the caller-owned
buffers, the telemetry context, and the teardown.

The design, including the state machine and the release rule, is in
[the async DSSS receiver design](../design/async-dsss-receiver.md).

Source: [`async_dsss_receiver_lifecycle.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/async_dsss_receiver_lifecycle.py).

---
description: "A carrier loop that carries a drifting frequency through a fade."
---

# A Carrier Loop Through a Fade

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/state-filter-fade/">Read it on the documentation site</a>.
</p>

![A coast through a fade](../assets/state_filter_fade_demo.png)

A carrier drifts at 1.2 kHz/s and the signal goes away for half a second. The
loop has nothing to measure until it returns.
[`track.StateFilter`][doppler.track.StateFilter] knows how fast the frequency
moves, so it carries it on.

## What you're seeing

**Top.** The carrier, and two ways to bridge the gap. A frequency that is kept
as it was ends 600 Hz off. The coast follows the drift.

**Bottom.** The error of the coast alone. The rate it runs on carries the
loop's noise, and an error in the rate grows with the time away. Averaged over
0.3 s before the fade, the rate is quieter and the error stays much smaller.
The shaded bands are twice the rms error `coast_noise()` gives before anything
is run.

## How it works

`mark()` says the present estimate is good. `coast()` replaces `step()` for an
update without a measurement:

```python
--8<-- "src/doppler/examples/state_filter_fade_demo.py:coast"
```

The averaging time is the caller's choice. A long one lowers the noise, and
follows a rate that changes later: `coast_lag()` gives that side. The
[guide](../guide/tracking-loops.md#when-the-signal-goes-away) has the calls, and
[the design page](../design/loop-filter.md#16-mark-coast-and-seed) the
derivation.

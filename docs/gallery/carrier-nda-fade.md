---
description: "A carrier loop that needs no data, at second and third order, through a dropout."
---

# A Carrier Lost and Found

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/carrier-nda-fade/">Read it on the documentation site</a>.
</p>

![Both orders of CarrierNda through a dropout](../assets/carrier_nda_fade_demo.png)

A BPSK carrier drifts at 100 Hz/s and is gone for half a second. Two
[`track.CarrierNda`][doppler.track.CarrierNda] loops follow it, one at each
order. Both are told when the signal goes and when it is back.

## What you're seeing

**Top.** The carrier, and the frequency each loop holds. The second-order loop
keeps the frequency it had. The third-order loop has found the drift, and goes
on along it.

**Bottom.** The error. The second-order loop is about 50 Hz off when the
signal returns, and does not pull it in before the plot ends. The third-order loop is still on
the carrier.

## How it works

`set_order(3, bn)` switches a live loop. `hold_here()` marks the estimate while
the signal is good, and `set_coast()` holds the loop while it is away:

```python
--8<-- "src/doppler/examples/carrier_nda_fade_demo.py:track"
```

The [guide](../guide/tracking-loops.md#carriernda-non-data-aided-carrier-loop)
has the calls, and [the design page](../design/carrier-nda.md) the reasons.

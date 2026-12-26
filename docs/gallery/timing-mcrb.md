---
description: "SymbolTimingEstimator's timing error against the modified Cramér-Rao bound, rectangle and root-raised cosine."
---

# Symbol Timing against the MCRB

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/timing-mcrb/">Read it on the documentation site</a>.
</p>

![SymbolTimingEstimator's rms timing error against the MCRB](../assets/timing_mcrb_demo.png)

No unbiased estimate of the symbol timing from `L` symbols has a variance
below the **modified Cramér-Rao bound**, `1 / (8 π² ξ L Es/N0)`. `ξ` is the
pulse's normalized mean-square bandwidth as the receiver samples it, and
[`estimation.timing_mcrb`][doppler.estimation.timing_mcrb] gives the bound
for either pulse. [The design page](../design/timing-estimator.md#45-against-the-bound)
derives both closed forms, and a C test checks each from the pulse itself.

The points are [`estimation.SymbolTimingEstimator`][doppler.estimation.SymbolTimingEstimator]
from one block of 128 symbols: the spread of its estimate about its mean
over 200 independent blocks, at each Es/N0. The lines are the bound.

- **The rectangle** is averaged over each sample's own interval at 4.3
    samples a symbol, the condition the estimator and the matched bank are
    designed for. Its `ξ` is finite because the sampling sets the bandwidth,
    and the estimator settles at about **1.5 times** the bound in rms from
    6 dB up.
- **The root-raised cosine** (roll-off 0.35) has 0.4 of the
    rectangle's `ξ` here, so a bound 1.6 times higher. The estimator sits
    at 1.7 times it by 8 dB and rises toward 1.9 at 16 dB, where the term
    of its variance that does not fall with Es/N0 begins to show.

The estimator is not efficient, by design: it reads one line of the
stream's power, at the symbol rate, and needs no carrier and no decisions.
A tracking loop of noise bandwidth `B_L T` sees the same bound with
`L = 1 / (2 B_L T)`.

The script checks every point at or above the bound, since a point below
it would be a measurement defect, and checks the estimator within 2.2
times the bound from 8 dB up. It exits non-zero if either fails.

```python
--8<-- "src/doppler/examples/timing_mcrb_demo.py:measure"
```

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.timing_mcrb_demo
```

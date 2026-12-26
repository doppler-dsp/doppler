- **`CarrierNda` can carry a drifting carrier through a dropout.**
    `set_order(3, bn)` gives the loop a third-order filter: no steady error on
    a drift, and a coast that goes on along it. At the CCSDS 415.1 numbers and
    4 dB Es/N0, half a second without a signal at 1,697 Hz/s loses none of 1,000
    loops at order 3 and all at order 2, which stays the default. New:
    `set_order()`, `set_rate_average()`, `order`, `norm_rate`, and the
    `.freq_rate` and `.freq_rate_held` probes. See
    [the guide](docs/guide/tracking-loops.md#carriernda-non-data-aided-carrier-loop)
    ([#4145](https://github.com/doppler-dsp/doppler/issues/4145)).

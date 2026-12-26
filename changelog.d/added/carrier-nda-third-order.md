- **`CarrierNda` can carry a drifting carrier through a dropout.**
    `set_order(3, bn)` has no steady error on a drift and coasts along it.
    Give it a steep drift's rate through `norm_rate`: told to 10 %, it loses
    none of 1,000 loops to 0.5 s without a signal at 1,697 Hz/s, CCSDS 415.1
    and 4 dB. Told nothing it loses all, as order 2 does, which stays the
    default. New: `set_order()`, `set_rate_average()`, `order`, `norm_rate`,
    and the `.freq_rate` and `.freq_rate_held` probes. See
    [the guide](docs/guide/tracking-loops.md#carriernda-non-data-aided-carrier-loop)
    ([#4145](https://github.com/doppler-dsp/doppler/issues/4145)).

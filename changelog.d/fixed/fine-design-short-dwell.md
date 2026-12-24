- **`AsyncDsssReceiver` hands over a strong signal at a small
    `refine_n_fft`.** The fine estimate's check misread a strong signal over
    a very short refine, so with `m = 2`, a high `cn0_dbhz` and a
    `refine_n_fft` under about 32 it could refuse the signal. The refine is
    now as long as the check needs, still a few milliseconds there, and one
    block (5 ms) longer at the 415.1-B-1 point at 2.2 GHz
    ([guide](docs/guide/dsss-receivers.md),
    [#4006](https://github.com/doppler-dsp/doppler/issues/4006)).

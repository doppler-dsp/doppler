- **An `ofdm` source given `fs=1e6` is refused**
    ([#3592](https://github.com/doppler-dsp/doppler/issues/3592)). It was read as
    "not given" and rendered at the bandwidth, 20e6. Before:
    `Synth(type="ofdm", fs=1e6)`. Now: `Synth(type="ofdm")`, which still runs at
    the bandwidth.

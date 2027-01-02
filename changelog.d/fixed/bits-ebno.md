- `snr_mode="ebno"` on `type="bits"` with `modulation="qpsk"` now means Eb/N0.
    It was applied as Es/N0, so the signal had 3 dB more noise than asked
    for: alone, mixed with other sources, and in a `Plan`. Such scenes now
    have 3 dB less noise. A `Plan` or a recorded scene of several sources
    holds its noise level as a fixed number, so one saved before keeps the
    old noise until it is made again. A `Synth` state saved by 0.96 or
    earlier is refused
    ([#4326](https://github.com/doppler-dsp/doppler/issues/4326)).
